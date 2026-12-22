// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion's parts that come from the room's state, and the companion with another WebRTC side than
// coplay's, for its test (test/ctcompanion_test.cpp).

#ifndef CTCOMPANION_INTERNAL_H
#define CTCOMPANION_INTERNAL_H

#include "ctcompanion.h"
#include "ctjson.h"

#include <coplay/web.h>

namespace ctcompanion {

ct_companion *New(const char *kept, bool on, const ct_companion_callbacks *callbacks, coplay::WebGatewayFactory factory);

/**
 * What the app says (ct_companion_look) with "host" or "guest", the state as the core gave it to the app:
 * the parts "room" and "queue" out of it, and what can be done about them (ctcompanion_state.cpp).
 */
void FromState(ctjson::Json &look);

} // namespace ctcompanion

#endif // CTCOMPANION_INTERNAL_H
