// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_LAUNCHSPEC_H
#define CHIAKI_LAUNCHSPEC_H

#include "common.h"

#include <stdint.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct chiaki_launch_spec_t
{
	ChiakiTarget target;
	unsigned int mtu;
	unsigned int rtt;
	uint8_t *handshake_key;
	unsigned int width;
	unsigned int height;
	unsigned int max_fps;
	ChiakiCodec codec;
	unsigned int bw_kbps_sent;
} ChiakiLaunchSpec;

/**
 * For tests (DualSense speaker sound from a PS5): what the launch spec says the client is, from the
 * environment where set (PSRPT_LAUNCH_MODEL, PSRPT_LAUNCH_PLATFORM, PSRPT_LAUNCH_CONTROLLERS, a JSON
 * array of strings), else what is always sent ("bravia_tv", "android", ["xinput","ds3","ds4"]).
 */
CHIAKI_EXPORT const char *chiaki_launchspec_test_model(void);
CHIAKI_EXPORT const char *chiaki_launchspec_test_platform(void);
CHIAKI_EXPORT const char *chiaki_launchspec_test_controllers(void);

CHIAKI_EXPORT int chiaki_launchspec_format(char *buf, size_t buf_size, ChiakiLaunchSpec *launch_spec);

#ifdef __cplusplus
}
#endif

#endif // CHIAKI_LAUNCHSPEC_H
