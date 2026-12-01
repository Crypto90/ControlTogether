// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <chiaki/launchspec.h>
#include <chiaki/session.h>
#include <chiaki/base64.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char launchspec_fmt[] =
	"{"
		"\"sessionId\":\"sessionId4321\","
		"\"streamResolutions\":["
			"{"
				"\"resolution\":"
				"{"
					"\"width\":%u," // 0
					"\"height\":%u" // 1
				"},"
				"\"maxFps\":%u," // 2
				"\"score\":10"
			"}"
		"],"
		"\"network\":{"
			"\"bwKbpsSent\":%u," // 3
			"\"bwLoss\":0.001000,"
			"\"mtu\":%u," // 4
			"\"rtt\":%u," // 5
			"\"ports\":[53,2053]"
		"},"
		"\"slotId\":1,"
		"\"appSpecification\":{"
			"\"minFps\":30,"
			"\"minBandwidth\":0,"
			"\"extTitleId\":\"ps3\","
			"\"version\":1,"
			"\"timeLimit\":1,"
			"\"startTimeout\":100,"
			"\"afkTimeout\":100,"
			"\"afkTimeoutDisconnect\":100"
		"},"
		"\"konan\":{"
			"\"ps3AccessToken\":\"accessToken\","
			"\"ps3RefreshToken\":\"refreshToken\""
		"},\"requestGameSpecification\":{"
			"\"model\":\"%s\"," // model (PSRPT_LAUNCH_MODEL, a test)
			"\"platform\":\"%s\"," // platform (PSRPT_LAUNCH_PLATFORM, a test)
			"\"audioChannels\":\"5.1\","
			"\"language\":\"sp\","
			"\"acceptButton\":\"X\","
			"\"connectedControllers\":%s," // (PSRPT_LAUNCH_CONTROLLERS, a test)
			"\"yuvCoefficient\":\"bt601\","
			"\"videoEncoderProfile\":\"hw4.1\","
			"\"audioEncoderProfile\":\"audio1\"" // 6
			"%s"
		"},"
		"\"userProfile\":{"
			"\"onlineId\":\"psnId\","
			"\"npId\":\"npId\","
			"\"region\":\"US\","
			"\"languagesUsed\":[\"en\",\"jp\"]"
		"},"
		"%s" // 7
		"%s" // 8
		"\"handshakeKey\":\"%s\"" // 9
	"}";

/**
 * A test's value from the environment, else what is always sent: plain text without quotes, or a JSON
 * array; short enough that the launch spec still fits its buffer (1024 bytes, about 915 as it is).
 */
static const char *launchspec_test_value(const char *name, const char *usual, int list)
{
	const char *v = getenv(name);
	if(!v || !*v || strlen(v) > (list ? 64u : 32u))
		return usual;
	// A list is a JSON array of strings; the others go inside quotes and may not end them
	if(list ? (v[0] != '[' || v[strlen(v) - 1] != ']') : (strchr(v, '"') || strchr(v, '\\')))
		return usual;
	return v;
}

CHIAKI_EXPORT const char *chiaki_launchspec_test_model(void) { return launchspec_test_value("PSRPT_LAUNCH_MODEL", "bravia_tv", 0); }
CHIAKI_EXPORT const char *chiaki_launchspec_test_platform(void) { return launchspec_test_value("PSRPT_LAUNCH_PLATFORM", "android", 0); }
CHIAKI_EXPORT const char *chiaki_launchspec_test_controllers(void) { return launchspec_test_value("PSRPT_LAUNCH_CONTROLLERS", "[\"xinput\",\"ds3\",\"ds4\"]", 1); }

CHIAKI_EXPORT int chiaki_launchspec_format(char *buf, size_t buf_size, ChiakiLaunchSpec *launch_spec)
{
	char handshake_key_b64[CHIAKI_HANDSHAKE_KEY_SIZE * 2];
	ChiakiErrorCode err = chiaki_base64_encode(launch_spec->handshake_key, CHIAKI_HANDSHAKE_KEY_SIZE, handshake_key_b64, sizeof(handshake_key_b64));
	if(err != CHIAKI_ERR_SUCCESS)
		return -1;

	char *extras[3];
	if(chiaki_target_is_ps5(launch_spec->target)) // TODO: probably also for ps4, but only 12
	{
		extras[0] = ",\"adaptiveStreamMode\": \"resize\"";
		extras[1] = chiaki_codec_is_h265(launch_spec->codec)
			? "\"videoCodec\":\"hevc\","
			: "\"videoCodec\":\"avc\",";
		extras[2] = chiaki_codec_is_hdr(launch_spec->codec)
			? "\"dynamicRange\":\"HDR\","
			: "\"dynamicRange\":\"SDR\",";
	}
	else
		extras[0] = extras[1] = extras[2] = "";

	int written = snprintf(buf, buf_size, launchspec_fmt,
			launch_spec->width, launch_spec->height, launch_spec->max_fps,
			launch_spec->bw_kbps_sent, launch_spec->mtu, launch_spec->rtt,
			chiaki_launchspec_test_model(), chiaki_launchspec_test_platform(), chiaki_launchspec_test_controllers(),
			extras[0], extras[1], extras[2], handshake_key_b64);
	if(written < 0 || written >= buf_size)
		return -1;
	return written;
}
