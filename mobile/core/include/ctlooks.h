// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The stream scenes' looks in the phone, tablet and TV apps, as the desktop app keeps them
// (gui/src/scenepacks.cpp, docs/stream-scenes.md "Looks"): a look pack (.psrptpack, JSON with its
// files in base64) is checked as the desktop checks it (fixed file names, sizes, pictures and sounds
// that are what their names say, colours that are colours) and installed into a folder of the app's
// own, <folder>/<id>/, with its meta in pack.json and its files under their fixed names. Nothing of
// a pack ever becomes a path of its own. Which looks may be used (a membership's only with a valid
// supporter key or its proof) is decided by the pages (web/js/live/lookpacks.js) with what the app
// tells them: the ids of this installation's proofs here, the key's check in ctmobile.h.

#ifndef CTLOOKS_H
#define CTLOOKS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The largest pack file the app reads, bytes (scenepacks::kMaxPackFile). */
#define CT_LOOK_MAX_PACK (40 * 1024 * 1024)

/*
 * Checks a pack's bytes; 1 if it is one the app takes, else 0 and why in the desktop's words
 * ("This is not a ControlTogether pack (.psrptpack).", "The pack's file … is too large.", ...).
 */
int ct_look_check(const uint8_t *pack, size_t size, char *error, size_t error_size);

/*
 * Checks a pack and installs it into `folder`/<id>/ (a look of the same id is replaced). 1 and its
 * meta into `meta` (JSON, as ct_looks_installed() lists each look); 0 and why. `expect_id` (or
 * NULL): the look asked for from the looks server; a pack of another id is refused ("The look that
 * came is not the one asked for.") before anything is written.
 */
int ct_look_install(const uint8_t *pack, size_t size, const char *folder, const char *expect_id, char *meta,
	size_t meta_size, char *error, size_t error_size);

/* Removes an installed look ([a-z0-9-] ids only). 1 if it was there. */
int ct_look_remove(const char *folder, const char *id);

/*
 * The looks installed in `folder`, as one JSON object {id: meta}; each meta is
 * {"id","name","author","version","description","colors":{role:"#rrggbb"},"alerts":{…} (as the pack
 * has it, cleaned by the pages), "typeface":{…}, "upright":{"x":0..1,"top":bool} (which part of its
 * picture stands in a live stream's upright one, where the pack says it), "licensee","licence" (kept, never shown),
 * "files":{"<name>":{"size", "w", "h" (pictures)}}}. Returns the length the whole needs; it is
 * written only when it fits (with its terminating zero).
 */
size_t ct_looks_installed(const char *folder, char *out, size_t size);

/*
 * The looks this installation holds a valid ownership proof of (kind "look", docs/controller-skins.md
 * "Ownership"), of the proofs the looks server gave (one per line): their ids, comma separated.
 * Returns the length written.
 */
size_t ct_looks_proven(const char *proofs, const uint8_t seed[32], char *out, size_t size);

/* Whether looks of the project's need their proof (or a supporter key) from now on (supporter::ProofsNeeded). */
int ct_looks_proofs_needed(void);

#ifdef __cplusplus
}
#endif

#endif
