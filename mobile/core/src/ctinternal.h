// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Inside the core: what lets one's own console or game computer feed a host on this device
// (cthost.cpp), as the desktop app shares a console: its picture and sound to the guests as
// they come, everybody's controllers mixed back to it.

#ifndef CTINTERNAL_H
#define CTINTERNAL_H

#include "ctmobile.h"

#include <coplay/host.h>

namespace ctinternal {

/** The source gives everything to `host` too, and takes its controller from it (null: not shared). */
void ConsoleShare(ct_console *console, coplay::Host *host);
void GcShare(ct_gc *gc, coplay::Host *host);
/** The mixed controller of everybody, for the source. */
void ConsoleMixed(ct_console *console, const coplay::PadState &pad);
void GcMixed(ct_gc *gc, const coplay::PadState &pad);
void ConsoleKeyframe(ct_console *console);
void GcKeyframe(ct_gc *gc);
/** What the picture is now, for the host's guests. */
coplay::StreamInfo ConsoleStream(ct_console *console);
coplay::StreamInfo GcStream(ct_gc *gc);

} // namespace ctinternal

#endif
