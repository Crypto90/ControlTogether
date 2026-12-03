// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_INVITE_H
#define COPLAY_INVITE_H

#include <cstdint>
#include <string>

#include "crypto.h"

namespace coplay {

/**
 * What a guest needs to join: where the host is and the session secret.
 * Written as "psrpt://host:port/secret", for example
 * "psrpt://203.0.113.7:9410/Zm9vYmFyYmF6cXV4MTIzNA" or "psrpt://[2001:db8::1]:9410/...".
 *
 * Two additions for joining through a meeting point (meet.h):
 * "psrpt://-/secret" names no address at all, the host is found through the
 * meeting point alone; and "...?meet=example.org/meet.php" names a meeting
 * point other than the default one.
 */
struct Invite
{
	/** Empty: the invite names no address. */
	std::string host;
	uint16_t port = kDefaultPort;
	Secret secret{};
	/** A meeting point other than the default, without its "https://"; empty for the default. */
	std::string meet;
	/**
	 * What a link for web browsers says about its host, so that a friend sees who invites them
	 * before joining (WebInviteLink): their name (CleanInviteName) and the console kind ("ps5",
	 * "ps4", "pc", "xbox"). Read from a link only, never written into an invite; empty when the
	 * link says nothing. Only words: the host's welcome is what counts once joined.
	 */
	std::string host_name;
	std::string console;
};

/** At most this many characters of a host's name travel in a link. */
constexpr size_t kInviteNameMax = 32;

/**
 * The project's links under the name it has since 0.9.0: "controltogether://…" for "psrpt://…" and
 * "controltogether-relay://…" for "psrpt-relay://…". Versions from 0.9.0 on read both. What goes to
 * servers and to other apps keeps the old schemes until apps before 0.9.0 are gone, which read only
 * those; what a person sees or copies has the new ones (WithNewScheme). Returns `text` with a new
 * scheme where a link starts (at its beginning, or after a space, a quote, a "#", "<" or "(")
 * replaced by the old one, everything else as it was.
 */
std::string WithOldScheme(const std::string &text);

/** The other way: the old schemes where a link starts replaced by the new ones, for people to see. */
std::string WithNewScheme(const std::string &text);

std::string EncodeInvite(const Invite &invite);
/**
 * Reads an invite as the app writes it, and also what the page for web browsers takes
 * (web/js/meet.js parseInvite): its link "https://…/#secret?n=…&c=…&meet=…&stun=…" (what
 * stands behind the last "#", percent-decoded; an invite there counts too), or the secret
 * alone. A link or secret names no address: the host is found through the meeting point.
 * The host's name and console ("n=", "c=") may also follow the key after a "&".
 */
bool DecodeInvite(const std::string &text, Invite &invite, std::string *error);

/**
 * A host's name as a link may carry it: valid UTF-8 only, without control characters or
 * marks that turn the writing direction, spaces run together, trimmed, at most
 * kInviteNameMax characters.
 */
std::string CleanInviteName(const std::string &text);
/** "ps5", "ps4", "pc" or "xbox" as it is; anything else is empty. */
std::string CleanInviteConsole(const std::string &text);

Secret GenerateSecret();
std::string SecretToString(const Secret &secret);
bool SecretFromString(const std::string &text, Secret &secret);

} // namespace coplay

#endif // COPLAY_INVITE_H
