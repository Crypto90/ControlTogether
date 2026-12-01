// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The game computer's pairing (coplay/src/gamecomputer.cpp, CPace on X25519) takes its X25519
// from co-play's relay, whose file (coplay/src/relay.cpp) brings the whole relay along: its
// server, invites, supporter keys, STUN and WebRTC. controltogether-pad leaves that out of its
// build, as it leaves out Remote Play over the internet (lanonly.c), and has the two functions
// here instead, the same calls of OpenSSL as relay.cpp's. The pad's tests pair with co-play's
// own game computer side, which checks that both agree.

#include <coplay/relay.h>

#include <openssl/evp.h>

namespace coplay {

bool MakeRelayKeyPair(Key &private_key, Key &public_key)
{
	EVP_PKEY_CTX *ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_X25519, nullptr);
	if(!ctx)
		return false;
	EVP_PKEY *pkey = nullptr;
	bool ok = EVP_PKEY_keygen_init(ctx) == 1 && EVP_PKEY_keygen(ctx, &pkey) == 1;
	size_t priv_len = private_key.size();
	size_t pub_len = public_key.size();
	ok = ok && EVP_PKEY_get_raw_private_key(pkey, private_key.data(), &priv_len) == 1 && priv_len == kKeySize
		&& EVP_PKEY_get_raw_public_key(pkey, public_key.data(), &pub_len) == 1 && pub_len == kKeySize;
	EVP_PKEY_free(pkey);
	EVP_PKEY_CTX_free(ctx);
	return ok;
}

bool RelayAgree(const Key &own_private, const Key &other_public, Key &shared)
{
	EVP_PKEY *own = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, nullptr, own_private.data(), own_private.size());
	EVP_PKEY *other = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, nullptr, other_public.data(), other_public.size());
	EVP_PKEY_CTX *ctx = own ? EVP_PKEY_CTX_new(own, nullptr) : nullptr;
	size_t len = shared.size();
	bool ok = ctx && other && EVP_PKEY_derive_init(ctx) == 1 && EVP_PKEY_derive_set_peer(ctx, other) == 1
		&& EVP_PKEY_derive(ctx, shared.data(), &len) == 1 && len == kKeySize;
	EVP_PKEY_CTX_free(ctx);
	EVP_PKEY_free(other);
	EVP_PKEY_free(own);
	// A public key of small order gives all zeros: nothing secret about that
	uint8_t any = 0;
	for(uint8_t b : shared)
		any |= b;
	return ok && any != 0;
}

} // namespace coplay
