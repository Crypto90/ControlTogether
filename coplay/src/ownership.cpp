// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <coplay/ownership.h>
#include <coplay/crypto.h>

#include <openssl/evp.h>

#include <cstring>
#include <memory>

namespace coplay {

namespace {

struct PkeyDel { void operator()(EVP_PKEY *p) const { EVP_PKEY_free(p); } };
struct MdCtxDel { void operator()(EVP_MD_CTX *c) const { EVP_MD_CTX_free(c); } };
struct PkeyCtxDel { void operator()(EVP_PKEY_CTX *c) const { EVP_PKEY_CTX_free(c); } };
using PkeyPtr = std::unique_ptr<EVP_PKEY, PkeyDel>;

bool Verify(const uint8_t *pub, const uint8_t *data, size_t size, const uint8_t *sig)
{
	PkeyPtr pkey(EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, pub, 32));
	std::unique_ptr<EVP_MD_CTX, MdCtxDel> ctx(EVP_MD_CTX_new());
	return pkey && ctx && EVP_DigestVerifyInit(ctx.get(), nullptr, nullptr, nullptr, pkey.get()) == 1
		&& EVP_DigestVerify(ctx.get(), sig, 64, data, size) == 1;
}

bool Sign(const uint8_t *seed, const uint8_t *data, size_t size, uint8_t *sig)
{
	PkeyPtr pkey(EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr, seed, 32));
	std::unique_ptr<EVP_MD_CTX, MdCtxDel> ctx(EVP_MD_CTX_new());
	size_t sig_size = 64;
	return pkey && ctx && EVP_DigestSignInit(ctx.get(), nullptr, nullptr, nullptr, pkey.get()) == 1
		&& EVP_DigestSign(ctx.get(), sig, &sig_size, data, size) == 1 && sig_size == 64;
}

bool IsIdChar(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
}

bool IsB64UrlChar(char c)
{
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
}

/** Digits of a Unix time as the server writes them: 1 to 12, no leading zero. */
bool ReadNumber(const std::string &p, size_t &at, int64_t &out)
{
	size_t start = at;
	int64_t v = 0;
	while(at < p.size() && p[at] >= '0' && p[at] <= '9' && at - start < 12)
		v = v * 10 + (p[at++] - '0');
	if(at == start || (at - start > 1 && p[start] == '0'))
		return false;
	out = v;
	return true;
}

bool Expect(const std::string &p, size_t &at, const char *text)
{
	const size_t n = std::strlen(text);
	if(p.compare(at, n, text) != 0)
		return false;
	at += n;
	return true;
}

/** Reads exactly the payload the server writes (psrpt_looks_proofs()); anything else is not a proof of this version. */
bool ParsePayload(const std::string &p, OwnershipProof &out)
{
	size_t at = 0;
	if(!Expect(p, at, "{\"v\":1,\"inst\":\""))
		return false;
	if(p.size() < at + 43)
		return false;
	std::string inst = p.substr(at, 43);
	for(char c : inst)
	{
		if(!IsB64UrlChar(c))
			return false;
	}
	at += 43;
	if(!Expect(p, at, "\",\"item\":\""))
		return false;
	std::string kind;
	if(Expect(p, at, "skin:"))
		kind = "skin";
	else if(Expect(p, at, "look:"))
		kind = "look";
	else if(Expect(p, at, "supporter:"))
		kind = "supporter";
	else if(Expect(p, at, "emote:"))
		kind = "emote";
	else if(Expect(p, at, "plate:"))
		kind = "plate";
	else if(Expect(p, at, "entrance:"))
		kind = "entrance";
	else
		return false;
	size_t start = at;
	while(at < p.size() && IsIdChar(p[at]) && at - start < kMaxOwnedId)
		at++;
	if(at == start)
		return false;
	std::string id = p.substr(start, at - start);
	if(kind == "supporter" && id != kSupporterProofId)
		return false;
	int64_t iat = 0, exp = 0;
	if(!Expect(p, at, "\",\"iat\":") || !ReadNumber(p, at, iat) || !Expect(p, at, ",\"exp\":") || !ReadNumber(p, at, exp)
		|| !Expect(p, at, "}") || at != p.size())
		return false;
	InstallationPublicKey key;
	if(!InstallationKeyFromText(inst, key))
		return false;
	out.installation = inst;
	out.kind = kind;
	out.id = id;
	out.issued = iat;
	out.expires = exp;
	return true;
}

std::string Payload(const OwnershipProof &p)
{
	return "{\"v\":1,\"inst\":\"" + p.installation + "\",\"item\":\"" + p.kind + ":" + p.id + "\",\"iat\":"
		+ std::to_string(p.issued) + ",\"exp\":" + std::to_string(p.expires) + "}";
}

} // namespace

OwnershipCheck CheckOwnershipProof(const std::string &text, const OwnershipPublicKey &pub, int64_t now, OwnershipProof *out)
{
	const size_t prefix = sizeof(kOwnershipProofPrefix) - 1;
	if(text.size() > kMaxOwnershipProofText || text.compare(0, prefix, kOwnershipProofPrefix) != 0)
		return OwnershipCheck::Malformed;
	const size_t dot = text.find('.', prefix);
	if(dot == std::string::npos || text.find('.', dot + 1) != std::string::npos)
		return OwnershipCheck::Malformed;
	std::vector<uint8_t> payload, sig;
	if(!Base64UrlDecode(text.substr(prefix, dot - prefix), payload) || !Base64UrlDecode(text.substr(dot + 1), sig) || sig.size() != 64)
		return OwnershipCheck::Malformed;
	OwnershipProof proof;
	if(!ParsePayload(std::string(payload.begin(), payload.end()), proof))
		return OwnershipCheck::Malformed;
	if(!Verify(pub.data(), payload.data(), payload.size(), sig.data()))
		return OwnershipCheck::BadSignature;
	if(out)
		*out = proof;
	if(now >= proof.expires)
		return OwnershipCheck::Expired;
	return OwnershipCheck::Valid;
}

OwnershipCheck CheckOwnershipProof(const std::string &text, const std::string &pub_text, int64_t now, OwnershipProof *out)
{
	std::vector<uint8_t> raw;
	if(pub_text.empty() || !Base64UrlDecode(pub_text, raw) || raw.size() != 32)
		return OwnershipCheck::NoPublicKey;
	OwnershipPublicKey pub;
	std::memcpy(pub.data(), raw.data(), pub.size());
	return CheckOwnershipProof(text, pub, now, out);
}

const char *OwnershipCheckText(OwnershipCheck check)
{
	switch(check)
	{
		case OwnershipCheck::Valid: return "valid";
		case OwnershipCheck::Malformed: return "this is not an ownership proof";
		case OwnershipCheck::BadSignature: return "this proof was not made by the project's server";
		case OwnershipCheck::Expired: return "this proof has run out";
		case OwnershipCheck::NoPublicKey: return "this build knows no ownership proofs";
	}
	return "unknown";
}

bool GenerateInstallationKey(InstallationPrivateKey &priv, InstallationPublicKey &pub)
{
	std::unique_ptr<EVP_PKEY_CTX, PkeyCtxDel> ctx(EVP_PKEY_CTX_new_id(EVP_PKEY_ED25519, nullptr));
	EVP_PKEY *raw = nullptr;
	if(!ctx || EVP_PKEY_keygen_init(ctx.get()) != 1 || EVP_PKEY_keygen(ctx.get(), &raw) != 1)
		return false;
	PkeyPtr pkey(raw);
	size_t priv_size = priv.size(), pub_size = pub.size();
	return EVP_PKEY_get_raw_private_key(pkey.get(), priv.data(), &priv_size) == 1 && priv_size == priv.size()
		&& EVP_PKEY_get_raw_public_key(pkey.get(), pub.data(), &pub_size) == 1 && pub_size == pub.size();
}

bool InstallationPublicFromPrivate(const InstallationPrivateKey &priv, InstallationPublicKey &pub)
{
	PkeyPtr pkey(EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr, priv.data(), priv.size()));
	size_t pub_size = pub.size();
	return pkey && EVP_PKEY_get_raw_public_key(pkey.get(), pub.data(), &pub_size) == 1 && pub_size == pub.size();
}

std::string InstallationKeyToText(const InstallationPublicKey &key)
{
	return Base64UrlEncode(key.data(), key.size());
}

bool InstallationKeyFromText(const std::string &text, InstallationPublicKey &out)
{
	std::vector<uint8_t> raw;
	if(text.size() != 43 || !Base64UrlDecode(text, raw) || raw.size() != out.size())
		return false;
	std::memcpy(out.data(), raw.data(), out.size());
	return true;
}

std::vector<uint8_t> OwnershipChallenge(const std::array<uint8_t, 16> &guest_nonce, const std::array<uint8_t, 8> &skin_hash)
{
	static const char words[] = "psrpt-own1 skin in this hello";
	std::vector<uint8_t> m(words, words + sizeof(words) - 1);
	m.insert(m.end(), guest_nonce.begin(), guest_nonce.end());
	m.insert(m.end(), skin_hash.begin(), skin_hash.end());
	return m;
}

std::vector<uint8_t> SupporterChallenge(const std::array<uint8_t, 16> &guest_nonce)
{
	static const char words[] = "psrpt-own1 supporter in this hello";
	std::vector<uint8_t> m(words, words + sizeof(words) - 1);
	m.insert(m.end(), guest_nonce.begin(), guest_nonce.end());
	return m;
}

bool CheckSupporterProof(const std::string &proof, const InstallationSignature &sig, const std::array<uint8_t, 16> &guest_nonce,
	const std::string &pub_text, int64_t now)
{
	if(proof.empty())
		return false;
	OwnershipProof p;
	return CheckOwnershipProof(proof, pub_text, now, &p) == OwnershipCheck::Valid && p.kind == "supporter"
		&& CheckInstallationSignature(p.installation, SupporterChallenge(guest_nonce), sig);
}

std::vector<uint8_t> EmoteChallenge(const std::array<uint8_t, 16> &guest_nonce, const std::string &pack)
{
	static const char words[] = "psrpt-own1 emote pack in this session";
	std::vector<uint8_t> m(words, words + sizeof(words) - 1);
	m.insert(m.end(), guest_nonce.begin(), guest_nonce.end());
	m.push_back(static_cast<uint8_t>(pack.size()));
	m.insert(m.end(), pack.begin(), pack.end());
	return m;
}

bool CheckEmoteProof(const std::string &proof, const InstallationSignature &sig, const std::array<uint8_t, 16> &guest_nonce,
	const std::string &pack, const std::string &pub_text, int64_t now)
{
	if(proof.empty() || pack.empty())
		return false;
	OwnershipProof p;
	return CheckOwnershipProof(proof, pub_text, now, &p) == OwnershipCheck::Valid && p.kind == "emote" && p.id == pack
		&& CheckInstallationSignature(p.installation, EmoteChallenge(guest_nonce, pack), sig);
}

std::vector<uint8_t> WearChallenge(const std::array<uint8_t, 16> &guest_nonce, const std::string &item)
{
	static const char words[] = "psrpt-own1 worn in this hello";
	std::vector<uint8_t> m(words, words + sizeof(words) - 1);
	m.insert(m.end(), guest_nonce.begin(), guest_nonce.end());
	m.push_back(static_cast<uint8_t>(item.size() > 255 ? 255 : item.size()));
	m.insert(m.end(), item.begin(), item.begin() + static_cast<std::ptrdiff_t>(item.size() > 255 ? 255 : item.size()));
	return m;
}

bool CheckWearProof(const std::string &proof, const InstallationSignature &sig, const std::array<uint8_t, 16> &guest_nonce,
	const std::string &item, const std::string &pub_text, int64_t now)
{
	const size_t colon = item.find(':');
	if(proof.empty() || colon == std::string::npos || colon == 0 || colon + 1 >= item.size())
		return false;
	OwnershipProof p;
	return CheckOwnershipProof(proof, pub_text, now, &p) == OwnershipCheck::Valid && p.kind == item.substr(0, colon)
		&& p.id == item.substr(colon + 1) && p.kind != "supporter"
		&& CheckInstallationSignature(p.installation, WearChallenge(guest_nonce, item), sig);
}

bool SignWithInstallation(const InstallationPrivateKey &priv, const std::vector<uint8_t> &message, InstallationSignature &sig)
{
	return Sign(priv.data(), message.data(), message.size(), sig.data());
}

bool CheckInstallationSignature(const std::string &installation, const std::vector<uint8_t> &message, const InstallationSignature &sig)
{
	InstallationPublicKey pub;
	return InstallationKeyFromText(installation, pub) && Verify(pub.data(), message.data(), message.size(), sig.data());
}

std::string IssueOwnershipProof(const std::array<uint8_t, 32> &seed, const OwnershipProof &proof)
{
	const std::string payload = Payload(proof);
	uint8_t sig[64];
	if(!Sign(seed.data(), reinterpret_cast<const uint8_t *>(payload.data()), payload.size(), sig))
		return std::string();
	return std::string(kOwnershipProofPrefix) + Base64UrlEncode(reinterpret_cast<const uint8_t *>(payload.data()), payload.size())
		+ "." + Base64UrlEncode(sig, sizeof(sig));
}

} // namespace coplay
