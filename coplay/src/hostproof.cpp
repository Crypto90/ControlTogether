// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <coplay/hostproof.h>
#include <coplay/relay.h>

#include <openssl/crypto.h>
#include <openssl/ec.h>
#include <openssl/obj_mac.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <memory>

namespace coplay {

/** How much of an invite that names its host comes from the host's key; the rest says that it does. */
static constexpr size_t kNamedSize = 13;
/** u16 length */
static constexpr size_t kLengthSize = 2;

static std::vector<uint8_t> StartStatement(const char *label)
{
	std::vector<uint8_t> out(label, label + std::strlen(label));
	out.push_back(0);
	return out;
}

template<typename T> static void Add(std::vector<uint8_t> &out, const T &part)
{
	out.insert(out.end(), part.begin(), part.end());
}

// ------------------------------------------------------------------ the invite and its host

static void WriteMark(Secret &secret)
{
	const Key mark = HkdfSha256(secret.data(), kNamedSize, nullptr, 0, "psrpt coplay invite names its host");
	std::memcpy(secret.data() + kNamedSize, mark.data(), secret.size() - kNamedSize);
}

Secret SecretOfHost(const HostPub &host)
{
	const Key name = HkdfSha256(host.data(), host.size(), nullptr, 0, "psrpt coplay invite of host");
	Secret secret{};
	std::memcpy(secret.data(), name.data(), kNamedSize);
	WriteMark(secret);
	return secret;
}

bool ProvableSecret(const Secret &secret)
{
	Secret marked = secret;
	WriteMark(marked);
	return CRYPTO_memcmp(marked.data(), secret.data(), secret.size()) == 0;
}

bool RandomInvite(Secret &secret)
{
	do
	{
		if(!RandomBytes(secret.data(), secret.size()))
			return false;
	} while(ProvableSecret(secret));
	return true;
}

HostPub CompressHostPub(const friends::Pub &pub)
{
	HostPub out{};
	out[0] = static_cast<uint8_t>(2 + (pub[64] & 1));
	std::memcpy(out.data() + 1, pub.data() + 1, 32);
	return out;
}

bool ExpandHostPub(const HostPub &host, friends::Pub &pub)
{
	if(host[0] != 2 && host[0] != 3)
		return false;
	std::unique_ptr<EC_GROUP, decltype(&EC_GROUP_free)> group(EC_GROUP_new_by_curve_name(NID_X9_62_prime256v1), EC_GROUP_free);
	if(!group)
		return false;
	std::unique_ptr<EC_POINT, decltype(&EC_POINT_free)> point(EC_POINT_new(group.get()), EC_POINT_free);
	return point && EC_POINT_oct2point(group.get(), point.get(), host.data(), host.size(), nullptr) == 1
		&& EC_POINT_point2oct(group.get(), point.get(), POINT_CONVERSION_UNCOMPRESSED, pub.data(), pub.size(), nullptr) == pub.size();
}

static bool VerifyHost(const HostPub &host, const std::vector<uint8_t> &message, const HostSig &sig)
{
	friends::Pub pub{};
	return ExpandHostPub(host, pub) && friends::Verify(pub, message, sig);
}

bool InviteKey::FromPrivate(const Key &d, InviteKey &out)
{
	InviteKey key;
	if(!friends::KeyPairFromPrivate(d, key.pair))
		return false;
	key.pub = CompressHostPub(key.pair.pub);
	key.secret = SecretOfHost(key.pub);
	key.provable = true;
	// What a guest will do with it: an invite nobody could prove would shut everybody out
	const std::vector<uint8_t> message = StartStatement("psrpt host self-check");
	HostSig sig{};
	if(!ProvableSecret(key.secret) || !key.Sign(message, sig) || !VerifyHost(key.pub, message, sig))
		return false;
	out = key;
	return true;
}

bool InviteKey::Make(InviteKey &out)
{
	friends::KeyPair pair;
	if(friends::GenerateKeyPair(pair) && FromPrivate(pair.d, out))
		return true;
	Secret secret{};
	out = InviteKey();
	if(RandomInvite(secret))
		out = InviteKey(secret);
	return false;
}

bool InviteKey::Sign(const std::vector<uint8_t> &message, HostSig &sig) const
{
	return provable && friends::Sign(pair, message, sig);
}

// ------------------------------------------------------------------ the guest's key in the Hello

static constexpr uint8_t kExchangeTag = 0x01;

bool MakeExchangeKey(ExchangeKey &out)
{
	return MakeRelayKeyPair(out.priv, out.pub);
}

HandshakeNonce NonceOfExchange(const Key &pub)
{
	const friends::Key32 hash = friends::Sha256(pub.data(), pub.size());
	HandshakeNonce nonce{};
	std::memcpy(nonce.data(), hash.data(), nonce.size());
	return nonce;
}

std::string ExchangeField(const Key &pub, size_t fill)
{
	std::string field(1, static_cast<char>(kExchangeTag));
	field.append(reinterpret_cast<const char *>(pub.data()), pub.size());
	field.append(std::min<size_t>(fill, 255 - field.size()), '\0');
	return field;
}

bool ReadExchangeField(const std::string &field, const HandshakeNonce &nonce, Key &pub)
{
	if(field.size() < 1 + pub.size() || static_cast<uint8_t>(field[0]) != kExchangeTag)
		return false;
	Key key{};
	std::memcpy(key.data(), field.data() + 1, key.size());
	if(NonceOfExchange(key) != nonce)
		return false;
	pub = key;
	return true;
}

Key HelloMark(const std::vector<uint8_t> &payload)
{
	return friends::Sha256(payload.data(), payload.size());
}

// ------------------------------------------------------------------ the host's answer

static constexpr uint8_t kWayExchange = 1, kWaySigned = 2;

size_t AnswerOwnPart(PacketType type)
{
	// The guest's nonce; in a Welcome the host's too, and the connection's number
	return type == PacketType::Welcome ? 2 * kHandshakeNonceSize + 4 : kHandshakeNonceSize;
}

static std::vector<uint8_t> Statement(PacketType type, uint8_t way, const Key &hello, const Key *exchange,
	const uint8_t *own, size_t own_size)
{
	std::vector<uint8_t> out = StartStatement("psrpt host answer");
	out.push_back(static_cast<uint8_t>(type));
	out.push_back(way);
	Add(out, hello);
	if(way & kWayExchange)
		Add(out, *exchange);
	Add(out, friends::Sha256(own, own_size));
	return out;
}

std::vector<uint8_t> AnswerStatement(PacketType type, AnswerWay way, const Key &hello, const Key *exchange,
	const uint8_t *own, size_t own_size)
{
	return Statement(type, static_cast<uint8_t>(way), hello, exchange, own, own_size);
}

bool AppendAnswerProof(std::vector<uint8_t> &body, PacketType type, const Key &hello, const Key *exchange, const InviteKey *host)
{
	const bool sign = host && host->Provable();
	const size_t from = AnswerOwnPart(type);
	if((!exchange && !sign) || body.size() < from)
		return false;
	const uint8_t way = static_cast<uint8_t>((exchange ? kWayExchange : 0) | (sign ? kWaySigned : 0));
	HostSig sig{};
	if(sign && !host->Sign(Statement(type, way, hello, exchange, body.data() + from, body.size() - from), sig))
		return false;
	std::vector<uint8_t> block;
	block.push_back(kProofForm);
	block.push_back(way);
	if(exchange)
		Add(block, *exchange);
	if(sign)
	{
		Add(block, host->Public());
		Add(block, sig);
	}
	if(exchange)
		block.insert(block.end(), kConfirmationSize, 0);
	ByteWriter w(body);
	w.U16(static_cast<uint16_t>(block.size()));
	w.Bytes(block.data(), block.size());
	return true;
}

bool DeriveExchangedKeys(const Secret &secret, const ExchangeKey &own, const Key &guest, const Key &host, const Key &hello,
	const HandshakeNonce &guest_nonce, const HandshakeNonce &host_nonce, ExchangedKeys &out)
{
	Key shared{};
	if(!RelayAgree(own.priv, own.pub == guest ? host : guest, shared))
		return false;
	std::vector<uint8_t> in;
	Add(in, secret);
	Add(in, shared);
	Add(in, guest);
	Add(in, host);
	Add(in, hello);
	std::vector<uint8_t> salt;
	Add(salt, guest_nonce);
	Add(salt, host_nonce);
	auto derive = [&](const char *info) { return HkdfSha256(in.data(), in.size(), salt.data(), salt.size(), info); };
	out.session.guest_to_host = derive("psrpt coplay v2 guest to host");
	out.session.host_to_guest = derive("psrpt coplay v2 host to guest");
	out.confirm = derive("psrpt coplay v2 confirmation");
	OPENSSL_cleanse(shared.data(), shared.size());
	OPENSSL_cleanse(in.data(), in.size());
	return true;
}

static std::array<uint8_t, kConfirmationSize> Confirmation(const uint8_t *body, size_t size, const Key &confirm)
{
	const friends::Key32 mac = friends::Hmac(confirm.data(), confirm.size(), body, size);
	std::array<uint8_t, kConfirmationSize> out{};
	std::memcpy(out.data(), mac.data(), out.size());
	return out;
}

bool ConfirmAnswer(std::vector<uint8_t> &body, const Key &confirm)
{
	if(body.size() < kConfirmationSize)
		return false;
	const size_t at = body.size() - kConfirmationSize;
	const auto mac = Confirmation(body.data(), at, confirm);
	std::memcpy(body.data() + at, mac.data(), mac.size());
	return true;
}

AnswerProof ReadAnswerProof(const std::vector<uint8_t> &body, size_t end, PacketType type, const Key &hello, const Secret &secret)
{
	AnswerProof out;
	const size_t from = AnswerOwnPart(type);
	if(end < from || end >= body.size())
		return out;
	out.there = true;
	ByteReader length(body.data() + end, body.size() - end);
	const size_t size = length.U16();
	if(!length.ok() || length.remaining() < size)
		return out;
	ByteReader r(length.cursor(), size);
	const uint8_t form = r.U8();
	const uint8_t way = r.U8();
	if(!r.ok() || form != kProofForm || !(way & (kWayExchange | kWaySigned)))
		return out;
	if(way & kWayExchange)
		r.Bytes(out.exchange.data(), out.exchange.size());
	if(way & kWaySigned)
	{
		HostSig sig{};
		r.Bytes(out.host.data(), out.host.size());
		r.Bytes(sig.data(), sig.size());
		// Only the host the invite names: anybody can sign with a key of their own
		if(!r.ok() || !ProvableSecret(secret) || SecretOfHost(out.host) != secret
			|| !VerifyHost(out.host, Statement(type, way, hello, &out.exchange, body.data() + from, end - from), sig))
			return out;
	}
	if(way & kWayExchange)
	{
		out.confirmation_at = body.size() - length.remaining() + (size - r.remaining());
		r.Skip(kConfirmationSize);
	}
	if(!r.ok())
		return out;
	out.way = static_cast<AnswerWay>(way & (kWayExchange | kWaySigned));
	out.good = true;
	return out;
}

bool AnswerConfirmed(const std::vector<uint8_t> &body, const AnswerProof &proof, const Key &confirm)
{
	if(!proof.HasExchange() || proof.confirmation_at + kConfirmationSize > body.size())
		return false;
	const auto mac = Confirmation(body.data(), proof.confirmation_at, confirm);
	return CRYPTO_memcmp(mac.data(), body.data() + proof.confirmation_at, mac.size()) == 0;
}

const char *HostCheckText(HostCheck check)
{
	switch(check)
	{
		case HostCheck::Checked:
			return "Host checked: it is the one who made your invite.";
		case HostCheck::OlderRelay:
			return "Host checked: it is the one who made your invite. Its relay is older: somebody who has the invite and sits on the way "
				"could listen in or change what arrives.";
		case HostCheck::NotPossible:
			break;
	}
	return "Host not checked: this invite cannot show who made it.";
}

// ------------------------------------------------------------------ notes at the meeting point

uint32_t NoteMinute()
{
	return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::minutes>(std::chrono::system_clock::now().time_since_epoch()).count());
}

static std::vector<uint8_t> NoteStatement(NoteKind kind, uint8_t flags, uint32_t minute, const uint8_t *note, size_t size)
{
	std::vector<uint8_t> out = StartStatement(kind == NoteKind::App ? "psrpt host app note" : "psrpt host browser note");
	ByteWriter w(out);
	w.U8(flags);
	w.U32(minute);
	w.Bytes(note, size);
	return out;
}

bool AppendNoteProof(std::vector<uint8_t> &body, NoteKind kind, const InviteKey &host, uint8_t flags, uint32_t minute)
{
	HostSig sig{};
	if(!host.Sign(NoteStatement(kind, flags, minute, body.data(), body.size()), sig))
		return false;
	std::vector<uint8_t> block;
	ByteWriter b(block);
	b.U8(kProofForm);
	b.U8(flags);
	b.U32(minute);
	if(kind == NoteKind::App)
		Add(block, host.Public());
	else
		Add(block, host.PublicPoint());
	Add(block, sig);
	ByteWriter w(body);
	w.U16(static_cast<uint16_t>(block.size()));
	w.Bytes(block.data(), block.size());
	return true;
}

NoteCheck CheckNoteProof(const std::vector<uint8_t> &body, size_t end, NoteKind kind, const Secret &secret, uint8_t *flags, uint32_t now)
{
	if(end > body.size() || !ProvableSecret(secret))
		return NoteCheck::Unproven;
	ByteReader length(body.data() + end, body.size() - end);
	const size_t size = length.U16();
	if(!length.ok() || length.remaining() < size)
		return NoteCheck::Unproven;
	ByteReader r(length.cursor(), size);
	const uint8_t form = r.U8();
	const uint8_t said = r.U8();
	const uint32_t minute = r.U32();
	HostPub host{};
	if(kind == NoteKind::App)
		r.Bytes(host.data(), host.size());
	else
	{
		friends::Pub point{};
		r.Bytes(point.data(), point.size());
		host = CompressHostPub(point);
		friends::Pub whole{};
		if(!ExpandHostPub(host, whole) || whole != point)
			return NoteCheck::Unproven;
	}
	HostSig sig{};
	r.Bytes(sig.data(), sig.size());
	if(!r.ok() || form != kProofForm || SecretOfHost(host) != secret
		|| !VerifyHost(host, NoteStatement(kind, said, minute, body.data(), end), sig))
		return NoteCheck::Unproven;
	if((now > minute ? now - minute : minute - now) > kNoteCountsMinutes)
		return NoteCheck::OtherDay;
	if(flags)
		*flags = said;
	return NoteCheck::Proven;
}

// ------------------------------------------------------------------ a new invite

std::vector<uint8_t> NewKeyStatement(const Secret &joined, const Secret &next, uint32_t number, const HandshakeNonce &guest_nonce)
{
	std::vector<uint8_t> out = StartStatement("psrpt host new invite");
	ByteWriter w(out);
	w.Bytes(joined.data(), joined.size());
	w.Bytes(next.data(), next.size());
	w.U32(number);
	w.Bytes(guest_nonce.data(), guest_nonce.size());
	return out;
}

/** What stands in front of a NewKey's block: its number and the new invite's 16 bytes. */
static constexpr size_t kNewKeySize = 4 + kSecretSize;

bool AppendNewKeyProof(std::vector<uint8_t> &body, const InviteKey &joined, const Secret &next, uint32_t number,
	const HandshakeNonce &guest_nonce)
{
	HostSig sig{};
	if(body.size() != kNewKeySize || !joined.Sign(NewKeyStatement(joined.Invite(), next, number, guest_nonce), sig))
		return false;
	ByteWriter w(body);
	w.U16(static_cast<uint16_t>(1 + sig.size()));
	w.U8(kProofForm);
	w.Bytes(sig.data(), sig.size());
	return true;
}

bool CheckNewKeyProof(const std::vector<uint8_t> &body, const HostPub &host, const Secret &joined, const Secret &next, uint32_t number,
	const HandshakeNonce &guest_nonce)
{
	if(body.size() < kNewKeySize + kLengthSize)
		return false;
	ByteReader length(body.data() + kNewKeySize, body.size() - kNewKeySize);
	const size_t size = length.U16();
	if(!length.ok() || length.remaining() < size)
		return false;
	ByteReader r(length.cursor(), size);
	const uint8_t form = r.U8();
	HostSig sig{};
	r.Bytes(sig.data(), sig.size());
	return r.ok() && form == kProofForm && VerifyHost(host, NewKeyStatement(joined, next, number, guest_nonce), sig);
}

// ------------------------------------------------------------------ browsers

HandshakeNonce NonceOfBrowser(const std::array<uint8_t, 32> &host_fingerprint, const std::array<uint8_t, 32> &browser_fingerprint)
{
	std::vector<uint8_t> in = StartStatement("psrpt browser nonce");
	Add(in, host_fingerprint);
	Add(in, browser_fingerprint);
	const friends::Key32 hash = friends::Sha256(in);
	HandshakeNonce nonce{};
	std::memcpy(nonce.data(), hash.data(), nonce.size());
	return nonce;
}

// ------------------------------------------------------------------ how much of it a host does

bool ProofBudget::Refill(Bucket &b, uint32_t most, uint32_t each_second, uint64_t now_ms)
{
	if(now_ms > b.at_ms)
	{
		b.left = std::min<double>(most, b.left + static_cast<double>(now_ms - b.at_ms) * each_second / 1000.0);
		b.at_ms = now_ms;
	}
	return b.left >= 1;
}

bool ProofBudget::Left(const std::string &network, uint64_t now_ms)
{
	if(!started)
	{
		started = true;
		total.left = kTotal;
		total.at_ms = now_ms;
	}
	auto it = networks.find(network);
	if(it == networks.end())
	{
		// Full ones say nothing any more
		if(networks.size() >= kMaxNetworks)
		{
			for(auto e = networks.begin(); e != networks.end();)
			{
				Refill(e->second, kPerNetwork, kPerNetworkEachSecond, now_ms);
				e = e->second.left >= kPerNetwork ? networks.erase(e) : std::next(e);
			}
			if(networks.size() >= kMaxNetworks)
				return false;
		}
		Bucket b;
		b.left = kPerNetwork;
		b.at_ms = now_ms;
		it = networks.emplace(network, b).first;
	}
	const bool own = Refill(it->second, kPerNetwork, kPerNetworkEachSecond, now_ms);
	const bool all = Refill(total, kTotal, kTotalEachSecond, now_ms);
	return own && all;
}

bool ProofBudget::Take(const std::string &network, uint64_t now_ms)
{
	if(!Left(network, now_ms))
		return false;
	networks[network].left -= 1;
	total.left -= 1;
	return true;
}

} // namespace coplay
