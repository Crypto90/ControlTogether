/* SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL */

/*
 * ControlTogether on phones, tablets and TVs: the companion (docs/companion.md), the same for the
 * Android and the iOS app. A phone, a tablet or a second window in a browser shows what this app does
 * and works its switches: who gets in, what each device may do, and what changed since it heard last
 * live here (the desktop's gui/src/companionhost.cpp, without Qt). The app says what is, and does what
 * is pressed.
 *
 * Callbacks come from a thread of the companion's, one at a time, never the app's main thread; texts
 * are valid only during the call. Every call returns at once, but ct_companion_free(), which waits for
 * the last word with the meeting point.
 */

#ifndef CTCOMPANION_H
#define CTCOMPANION_H

#include "ctmobile.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ct_companion ct_companion;

/* What a device may do. */
enum
{
	CT_COMPANION_LOOK = 1,       /* sees, changes nothing */
	CT_COMPANION_STREAM = 2,     /* the stream, its scenes and alerts, the chats and the queue */
	CT_COMPANION_EVERYTHING = 3
};

typedef struct ct_companion_callbacks
{
	void *user;
	/* One POST to the meeting point, as ct_callbacks' http_post; from several threads. */
	int (*http_post)(void *user, void *answer, const char *url, const char *body, uint32_t timeout_ms);
	/*
	 * For the settings page and the question, whenever it changes:
	 * {"on","problem" ("" none, "build", "meet" the meeting point is off, "page" no address of the web page),
	 *  "link" (the QR code's, "" while there is none), "qr" (that code, drawn: SVG text),
	 *  "asking":{"peer","name","kind","another" (the question before was about another device, a moment ago)}
	 *  or null (who waits for ct_companion_allow()),
	 *  "here" (how many are connected),
	 *  "devices":[{"id","name","kind" ("phone", "tablet", "computer"),"rights","here"}]}
	 */
	void (*state)(void *user, const char *json);
	/* To be kept for the next start (ct_companion_new's `kept`): the room's key and the devices. */
	void (*keep)(void *user, const char *kept);
	/*
	 * What devices look at now ("shots scenes", "" for nothing): pictures are wanted only then
	 * (ct_companion_picture).
	 */
	void (*seen)(void *user, const char *what);
	/* A press the device may do: to be done, then ct_companion_done(press). `with` is a JSON object. */
	void (*act)(void *user, uint64_t press, const char *what, const char *with);
	/* May be null. */
	void (*log)(void *user, const char *text);
} ct_companion_callbacks;

/*
 * `kept`: what keep() said last, "" at the first start. `on`: the switch in the settings (devices
 * known here come in by themselves). Null only without memory.
 */
ct_companion *ct_companion_new(const char *kept, int on, const ct_companion_callbacks *callbacks);
void ct_companion_free(ct_companion *companion);

/*
 * Network & invites, as ct_host_set_network() and ct_host_set_servers() take them (after new, and again
 * whenever a setting changes): `use_meet` 0 is no meeting point, `stun` "", "off" or a server,
 * `meet` and `page` one's own, "" for the project's.
 */
void ct_companion_network(ct_companion *companion, int use_meet, const char *stun, const char *meet, const char *page);
void ct_companion_set_on(ct_companion *companion, int on);
/*
 * The QR code is on the screen (a code that works, renewed while it stays), or no longer. It switches
 * the companion on: whoever shows the code wants it (the state's "on" says so, for the app to keep).
 */
void ct_companion_pairing(ct_companion *companion, int on);
/*
 * `peer`, who waits (the state's asking.peer), may come in with these rights (a CT_COMPANION_*), or not (0).
 * Nothing happens for another one than the question is about, nor right after the question before it ended:
 * that was a second press meant for that one.
 */
void ct_companion_allow(ct_companion *companion, const char *peer, int rights);
void ct_companion_set_rights(ct_companion *companion, const char *id, int rights);
void ct_companion_rename(ct_companion *companion, const char *id, const char *name);
void ct_companion_forget(ct_companion *companion, const char *id);

/*
 * A message of the settings page (web/companionsettings.html, web/js/companion/settings.js), which shows the
 * state as it is: {"do":"on","on"}, {"do":"pairing","on"}, {"do":"allow","peer","rights"}, {"do":"rights","id","rights"},
 * {"do":"rename","id","name"}, {"do":"forget","id"}; the same as the calls above.
 */
void ct_companion_page(ct_companion *companion, const char *json);

/*
 * What is, while the state's "here" is not 0: every quarter of a second, and at once after something a
 * person waits for. Only what changed goes out.
 * {"app":{"name","version","device"},"can":[what can be done now],"parts":{name: value or null},
 *  "chat":[the viewers' messages, oldest first, each with its "key"]}
 * In a room also the state the core gave the app last, whole, and the parts "room" and "queue" with what can
 * be done there come from it:
 *  "host" (ct_host's state) or "guest" (ct_session's), "age" (ms since it came), "mutedHere":[slots],
 *  "link" (the invite to pass on), "eachTheirOwn" (the source gives each player their own controller)
 */
void ct_companion_look(ct_companion *companion, const char *json);
/*
 * A picture somebody looks at (seen()): a data URL, "" for none. `see` is the word of seen() it belongs
 * to. Sent when it is another than before and the way is free; a newer one replaces one that waits.
 */
void ct_companion_picture(ct_companion *companion, const char *see, const char *name, const char *data_url);
/* The press is done; `error` "" or what went wrong, in the player's words. */
void ct_companion_done(ct_companion *companion, uint64_t press, const char *error);

/* The least rights an action needs (docs/companion.md): CT_COMPANION_EVERYTHING for one nobody thought of. */
int ct_companion_needs(const char *what);

#ifdef __cplusplus
}
#endif

#endif /* CTCOMPANION_H */
