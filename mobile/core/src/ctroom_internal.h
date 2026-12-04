// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Inside the core: what the room's extras (ctroom.h: one's own music to the room, link previews in
// the chat) need of a session we joined (ctmobile.cpp) and of sharing from this device (cthost.cpp).

#ifndef CTROOM_INTERNAL_H
#define CTROOM_INTERNAL_H

#include "ctroom.h"

#include <coplay/client.h>
#include <coplay/host.h>

#include <string>

namespace ctinternal {

// ---- a session we joined (ctmobile.cpp)

/** The connection to the host; null before ct_session_connect(). */
coplay::Client *SessionClient(ct_session *s);
/** What the room's music is, as the host said last. */
coplay::MusicNow SessionMusicNow(ct_session *s);
/** Our place in the room; -1 before the host said. */
int SessionSlot(ct_session *s);
const ct_callbacks &SessionAppCallbacks(ct_session *s);

// ---- sharing from this device (cthost.cpp)

/** The co-play host; null before ct_host_start(). */
coplay::Host *HostCore(ct_host *h);
const ct_callbacks &HostAppCallbacks(ct_host *h);
std::string HostName(ct_host *h);
/**
 * What the room's extras add to the host's callbacks before it starts (ctroom_music.cpp): friends'
 * presses of our music's controls, a friend's music played to the room, the chat with its previews.
 */
void HostRoomHooks(ct_host *h, coplay::HostCallbacks &callbacks);
/** The chat's part of the above (ctroom_chat.cpp). */
void HostChatHooks(ct_host *h, coplay::HostCallbacks &callbacks);

} // namespace ctinternal

#endif
