// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Inside the core's console part: what ctpsn.cpp (one's own console away from home, through PSN)
// needs of ctconsole.cpp to make a ct_console that connects through PSN first. Only with the
// console library (CTMOBILE_CONSOLE).

#ifndef CTCONSOLE_INTERNAL_H
#define CTCONSOLE_INTERNAL_H

#include "ctmobile.h"

#include <chiaki/log.h>
#include <chiaki/session.h>

#include <functional>
#include <string>

namespace ctconsole {

/** The console library's log (errors and warnings to the system's error output). */
ChiakiLog *Log();

/**
 * A session with one's own console from what it connects with: `info` has the console's address
 * and keys, or its holepunch_session and psn_account_id (the session owns the hole punching from
 * here on, also when this fails). The picture and the rest as ct_console_new() sets them.
 */
ct_console *Make(ChiakiConnectInfo &info, const char *host, int height, int fps, int codec, const ct_callbacks *callbacks,
	char *error, size_t error_size);

/**
 * Through PSN: `connect` runs first in ct_console_start() (blocking; "" once the way to the console
 * is open, else why not), `cancel` makes it give up when ct_console_cancel() or ct_console_free()
 * comes meanwhile (under the console's start lock: it only asks).
 */
void SetConnect(ct_console *console, std::function<std::string()> connect, std::function<void()> cancel);

/** Tells the app something through the console callback (JSON). */
void Event(ct_console *console, const std::string &json);

} // namespace ctconsole

namespace ctpsn {

/** What the app says when a session through PSN ends by itself (ctpsn.cpp): `connected` once it played. */
std::string QuitText(ChiakiQuitReason reason, bool connected);

} // namespace ctpsn

#endif
