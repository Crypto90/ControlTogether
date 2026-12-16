// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <coplay/nameplateart.h>

#include <openssl/evp.h>

#include <cstring>
#include <memory>

namespace coplay {

namespace {

struct PkeyDel { void operator()(EVP_PKEY *p) const { EVP_PKEY_free(p); } };
struct MdCtxDel { void operator()(EVP_MD_CTX *c) const { EVP_MD_CTX_free(c); } };
using PkeyPtr = std::unique_ptr<EVP_PKEY, PkeyDel>;

/** What is signed: the magic and the format, then the body. */
std::vector<uint8_t> SignedPart(const uint8_t *data, size_t size)
{
	std::vector<uint8_t> out(data, data + 5);
	out.insert(out.end(), data + kPlateArtHeaderSize, data + size);
	return out;
}

bool WellFormed(const uint8_t *data, size_t size)
{
	// A body is at least its length and a little of the zlib stream
	if(!data || size < kPlateArtHeaderSize + 4 + 2 || size > kMaxPlateArtSize)
		return false;
	if(std::memcmp(data, kPlateArtMagic, 4) != 0 || data[4] != kPlateArtFormat)
		return false;
	const uint8_t *body = data + kPlateArtHeaderSize;
	uint32_t unpacked = (static_cast<uint32_t>(body[0]) << 24) | (static_cast<uint32_t>(body[1]) << 16)
		| (static_cast<uint32_t>(body[2]) << 8) | body[3];
	return unpacked > 0 && unpacked <= kMaxPlateArtBodySize;
}

} // namespace

PlateArtCheck CheckPlateArtFile(const uint8_t *data, size_t size, const SkinPublicKey &pub)
{
	if(!WellFormed(data, size))
		return PlateArtCheck::Malformed;
	const std::vector<uint8_t> message = SignedPart(data, size);
	PkeyPtr pkey(EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, pub.data(), pub.size()));
	std::unique_ptr<EVP_MD_CTX, MdCtxDel> ctx(EVP_MD_CTX_new());
	if(!pkey || !ctx || EVP_DigestVerifyInit(ctx.get(), nullptr, nullptr, nullptr, pkey.get()) != 1)
		return PlateArtCheck::BadSignature;
	if(EVP_DigestVerify(ctx.get(), data + 5, kSkinSignatureSize, message.data(), message.size()) != 1)
		return PlateArtCheck::BadSignature;
	return PlateArtCheck::Valid;
}

PlateArtCheck CheckPlateArtFile(const std::vector<uint8_t> &file, const std::string &pub_text)
{
	SkinPublicKey pub;
	if(!SupporterPublicKeyFromText(pub_text, pub))
		return PlateArtCheck::NoPublicKey;
	return CheckPlateArtFile(file.data(), file.size(), pub);
}

const char *PlateArtCheckText(PlateArtCheck check)
{
	switch(check)
	{
		case PlateArtCheck::Valid: return "valid";
		case PlateArtCheck::Malformed: return "this is not a nameplate picture";
		case PlateArtCheck::BadSignature: return "this nameplate picture was not made by the project";
		case PlateArtCheck::NoPublicKey: return "this build knows no nameplate pictures";
	}
	return "unknown";
}

std::vector<uint8_t> PlateArtFileBody(const std::vector<uint8_t> &file)
{
	if(!WellFormed(file.data(), file.size()))
		return {};
	return std::vector<uint8_t>(file.begin() + kPlateArtHeaderSize, file.end());
}

std::vector<uint8_t> SignPlateArtFile(const SkinPrivateKey &priv, const std::vector<uint8_t> &body)
{
	std::vector<uint8_t> file(kPlateArtHeaderSize, 0);
	std::memcpy(file.data(), kPlateArtMagic, 4);
	file[4] = kPlateArtFormat;
	file.insert(file.end(), body.begin(), body.end());
	if(!WellFormed(file.data(), file.size()))
		return {};
	const std::vector<uint8_t> message = SignedPart(file.data(), file.size());
	PkeyPtr pkey(EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr, priv.data(), priv.size()));
	std::unique_ptr<EVP_MD_CTX, MdCtxDel> ctx(EVP_MD_CTX_new());
	size_t sig_size = kSkinSignatureSize;
	if(!pkey || !ctx || EVP_DigestSignInit(ctx.get(), nullptr, nullptr, nullptr, pkey.get()) != 1
		|| EVP_DigestSign(ctx.get(), file.data() + 5, &sig_size, message.data(), message.size()) != 1
		|| sig_size != kSkinSignatureSize)
		return {};
	return file;
}

} // namespace coplay
