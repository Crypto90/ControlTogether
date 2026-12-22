// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion with another WebRTC side than coplay's, for its test (test/ctcompanion_test.cpp).

#ifndef CTCOMPANION_INTERNAL_H
#define CTCOMPANION_INTERNAL_H

#include "ctcompanion.h"

#include <coplay/web.h>

namespace ctcompanion {

ct_companion *New(const char *kept, bool on, const ct_companion_callbacks *callbacks, coplay::WebGatewayFactory factory);

} // namespace ctcompanion

#endif // CTCOMPANION_INTERNAL_H
