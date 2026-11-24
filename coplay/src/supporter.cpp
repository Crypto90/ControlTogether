// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <coplay/supporter.h>
#include <coplay/crypto.h>

#include <openssl/evp.h>

#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace coplay {

namespace {

struct PkeyDel { void operator()(EVP_PKEY *p) const { EVP_PKEY_free(p); } };
struct MdCtxDel { void operator()(EVP_MD_CTX *c) const { EVP_MD_CTX_free(c); } };
struct PkeyCtxDel { void operator()(EVP_PKEY_CTX *c) const { EVP_PKEY_CTX_free(c); } };
using PkeyPtr = std::unique_ptr<EVP_PKEY, PkeyDel>;

bool IsHexId(const std::string &id)
{
	if(id.size() != 16)
		return false;
	for(char c : id)
	{
		if(!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
			return false;
	}
	return true;
}

std::string Payload(const std::string &id, int64_t expires)
{
	return "{\"v\":1,\"id\":\"" + id + "\",\"exp\":" + std::to_string(expires) + "}";
}

/** Reads exactly the payload Payload() writes; anything else is not a key of this version. */
bool ParsePayload(const std::string &p, SupporterKey &out)
{
	static const char head[] = "{\"v\":1,\"id\":\"";
	const size_t head_size = sizeof(head) - 1;
	if(p.size() < head_size + 16 + 9 || p.compare(0, head_size, head) != 0)
		return false;
	std::string id = p.substr(head_size, 16);
	size_t at = head_size + 16;
	static const char mid[] = "\",\"exp\":";
	const size_t mid_size = sizeof(mid) - 1;
	if(!IsHexId(id) || p.compare(at, mid_size, mid) != 0)
		return false;
	at += mid_size;
	if(p.back() != '}')
		return false;
	std::string digits = p.substr(at, p.size() - 1 - at);
	if(digits.empty() || digits.size() > 12 || (digits.size() > 1 && digits[0] == '0'))
		return false;
	int64_t exp = 0;
	for(char c : digits)
	{
		if(c < '0' || c > '9')
			return false;
		exp = exp * 10 + (c - '0');
	}
	out.id = id;
	out.expires = exp;
	return true;
}

} // namespace

bool SupporterPublicKeyFromText(const std::string &text, SupporterPublicKey &out)
{
	std::vector<uint8_t> raw;
	if(text.empty() || !Base64UrlDecode(text, raw) || raw.size() != out.size())
		return false;
	std::memcpy(out.data(), raw.data(), out.size());
	return true;
}

std::string SupporterPublicKeyToText(const SupporterPublicKey &key)
{
	return Base64UrlEncode(key.data(), key.size());
}

SupporterCheck CheckSupporterKey(const std::string &text, const SupporterPublicKey &pub, int64_t now,
	const std::set<std::string> &revoked, SupporterKey *out)
{
	const size_t prefix = sizeof(kSupporterKeyPrefix) - 1;
	if(text.size() > kMaxSupporterKeyText || text.compare(0, prefix, kSupporterKeyPrefix) != 0)
		return SupporterCheck::Malformed;
	const size_t dot = text.find('.', prefix);
	if(dot == std::string::npos || text.find('.', dot + 1) != std::string::npos)
		return SupporterCheck::Malformed;
	std::vector<uint8_t> payload, sig;
	if(!Base64UrlDecode(text.substr(prefix, dot - prefix), payload) || !Base64UrlDecode(text.substr(dot + 1), sig) || sig.size() != 64)
		return SupporterCheck::Malformed;
	SupporterKey key;
	if(!ParsePayload(std::string(payload.begin(), payload.end()), key))
		return SupporterCheck::Malformed;

	PkeyPtr pkey(EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, pub.data(), pub.size()));
	std::unique_ptr<EVP_MD_CTX, MdCtxDel> ctx(EVP_MD_CTX_new());
	if(!pkey || !ctx || EVP_DigestVerifyInit(ctx.get(), nullptr, nullptr, nullptr, pkey.get()) != 1)
		return SupporterCheck::BadSignature;
	if(EVP_DigestVerify(ctx.get(), sig.data(), sig.size(), payload.data(), payload.size()) != 1)
		return SupporterCheck::BadSignature;
	if(out)
		*out = key;
	if(revoked.count(key.id))
		return SupporterCheck::Revoked;
	if(now >= key.expires)
		return SupporterCheck::Expired;
	return SupporterCheck::Valid;
}

SupporterCheck CheckSupporterKey(const std::string &text, const std::string &pub_text, int64_t now,
	const std::set<std::string> &revoked, SupporterKey *out)
{
	SupporterPublicKey pub;
	if(!SupporterPublicKeyFromText(pub_text, pub))
		return SupporterCheck::NoPublicKey;
	return CheckSupporterKey(text, pub, now, revoked, out);
}

const char *SupporterCheckText(SupporterCheck check)
{
	switch(check)
	{
		case SupporterCheck::Valid: return "valid";
		case SupporterCheck::Malformed: return "this is not a supporter key";
		case SupporterCheck::BadSignature: return "this key was not made by the project";
		case SupporterCheck::Expired: return "this key has run out";
		case SupporterCheck::Revoked: return "this key was withdrawn";
		case SupporterCheck::NoPublicKey: return "this build knows no supporter keys";
	}
	return "unknown";
}

bool GenerateSupporterKeyPair(SupporterPrivateKey &priv, SupporterPublicKey &pub)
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

bool SupporterPublicFromPrivate(const SupporterPrivateKey &priv, SupporterPublicKey &pub)
{
	PkeyPtr pkey(EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr, priv.data(), priv.size()));
	size_t pub_size = pub.size();
	return pkey && EVP_PKEY_get_raw_public_key(pkey.get(), pub.data(), &pub_size) == 1 && pub_size == pub.size();
}

std::string NewSupporterId()
{
	uint8_t raw[8];
	if(!RandomBytes(raw, sizeof(raw)))
		return std::string();
	char out[17];
	for(size_t i = 0; i < sizeof(raw); i++)
		std::snprintf(out + 2 * i, 3, "%02x", raw[i]);
	return std::string(out, 16);
}

std::string IssueSupporterKey(const SupporterPrivateKey &priv, const std::string &id, int64_t expires)
{
	if(!IsHexId(id) || expires <= 0 || expires > 999999999999)
		return std::string();
	const std::string payload = Payload(id, expires);
	PkeyPtr pkey(EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr, priv.data(), priv.size()));
	std::unique_ptr<EVP_MD_CTX, MdCtxDel> ctx(EVP_MD_CTX_new());
	uint8_t sig[64];
	size_t sig_size = sizeof(sig);
	if(!pkey || !ctx || EVP_DigestSignInit(ctx.get(), nullptr, nullptr, nullptr, pkey.get()) != 1
		|| EVP_DigestSign(ctx.get(), sig, &sig_size, reinterpret_cast<const uint8_t *>(payload.data()), payload.size()) != 1
		|| sig_size != sizeof(sig))
		return std::string();
	return std::string(kSupporterKeyPrefix) + Base64UrlEncode(reinterpret_cast<const uint8_t *>(payload.data()), payload.size())
		+ "." + Base64UrlEncode(sig, sizeof(sig));
}

} // namespace coplay
