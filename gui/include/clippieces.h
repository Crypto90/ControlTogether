// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_CLIPPIECES_H
#define CHIAKI_CLIPPIECES_H

#include <coplay/clip.h>

/**
 * The last seconds of the running session (docs/clips.md): the session's threads put every piece in as it
 * comes. It keeps nothing while clips are off or nothing plays.
 */
coplay::ClipBuffer &ClipPieces();

#endif // CHIAKI_CLIPPIECES_H
