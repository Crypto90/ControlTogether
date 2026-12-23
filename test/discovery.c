// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <munit.h>

#include <chiaki/discovery.h>

#include <stdio.h>
#include <string.h>

#ifndef _WIN32
#include <netinet/in.h>
#endif

static const char * const response_ps5 =
	"HTTP/1.1 200 Ok\n"
	"host-id:0123456789AB\n"
	"host-type:PS5\n"
	"host-name:PS5-123\n"
	"host-request-port:997\n"
	"device-discovery-protocol-version:00030010\n"
	"system-version:09000000\n";

static const char * const response_ps4_standby =
	"HTTP/1.1 620 Server Standby\n"
	"host-id:0123456789AB\n"
	"host-type:PS4\n"
	"host-name:PS4-123\n"
	"host-request-port:997\n"
	"device-discovery-protocol-version:00020020\n"
	"system-version:07020001\n";

static ChiakiErrorCode parse(ChiakiDiscoveryHost *host, const char *response, char *buf, size_t buf_size)
{
	static char addr_buf[64];
	struct sockaddr_in addr;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	int size = snprintf(buf, buf_size, "%s", response);
	munit_assert_int(size, <, (int)buf_size);
	return chiaki_discovery_srch_response_parse(host, (struct sockaddr *)&addr, addr_buf, sizeof(addr_buf), buf, (size_t)size);
}

static MunitResult test_response(const MunitParameter params[], void *user)
{
	char buf[512];
	ChiakiDiscoveryHost host;

	munit_assert_int(parse(&host, response_ps5, buf, sizeof(buf)), ==, CHIAKI_ERR_SUCCESS);
	munit_assert_int(host.state, ==, CHIAKI_DISCOVERY_HOST_STATE_READY);
	munit_assert_string_equal(host.host_id, "0123456789AB");
	munit_assert_string_equal(host.host_name, "PS5-123");
	munit_assert(chiaki_discovery_host_is_ps5(&host));
	munit_assert_int(chiaki_discovery_host_system_version_target(&host), ==, CHIAKI_TARGET_PS5_1);

	munit_assert_int(parse(&host, response_ps4_standby, buf, sizeof(buf)), ==, CHIAKI_ERR_SUCCESS);
	munit_assert_int(host.state, ==, CHIAKI_DISCOVERY_HOST_STATE_STANDBY);
	munit_assert(!chiaki_discovery_host_is_ps5(&host));
	munit_assert_int(chiaki_discovery_host_system_version_target(&host), ==, CHIAKI_TARGET_PS4_9);

	return MUNIT_OK;
}

// What is no console's answer is turned away
static MunitResult test_response_incomplete(const MunitParameter params[], void *user)
{
	static const char * const incomplete[] = {
		"HTTP/1.1 200 OK\nhost-id:x\n",
		"HTTP/1.1 200 OK\nhost-id:x\nhost-name:y\nsystem-version\n",
		"HTTP/1.1 200 OK\nhost-id:x\nhost-name:y\nsystem-version:\n",
		"HTTP/1.1 200 OK\nhost-id:x\nhost-name:y\nsystem-version:09000000", // cut off
		"HTTP/1.1 200 OK\nhost-id:x\nhost-name:y\n",
		"HTTP/1.1 200 OK\nhost-id:x\nsystem-version:09000000\n",
		"HTTP/1.1 200 OK\nhost-name:y\nsystem-version:09000000\n",
		"HTTP/1.1 200 OK\n",
		"HTTP/1.1 ",
	};
	for(size_t i = 0; i < sizeof(incomplete) / sizeof(*incomplete); i++)
	{
		char buf[512];
		ChiakiDiscoveryHost host;
		munit_assert_int(parse(&host, incomplete[i], buf, sizeof(buf)), !=, CHIAKI_ERR_SUCCESS);
	}
	return MUNIT_OK;
}

static MunitResult test_target_without_version(const MunitParameter params[], void *user)
{
	ChiakiDiscoveryHost host;
	memset(&host, 0, sizeof(host));
	munit_assert(chiaki_target_is_unknown(chiaki_discovery_host_system_version_target(&host)));
	host.device_discovery_protocol_version = CHIAKI_DISCOVERY_PROTOCOL_VERSION_PS5;
	munit_assert(chiaki_target_is_unknown(chiaki_discovery_host_system_version_target(&host)));
	host.system_version = "none";
	munit_assert(chiaki_target_is_unknown(chiaki_discovery_host_system_version_target(&host)));
	return MUNIT_OK;
}

MunitTest tests_discovery[] = {
	{
		"/response",
		test_response,
		NULL,
		NULL,
		MUNIT_TEST_OPTION_NONE,
		NULL
	},
	{
		"/response_incomplete",
		test_response_incomplete,
		NULL,
		NULL,
		MUNIT_TEST_OPTION_NONE,
		NULL
	},
	{
		"/target_without_version",
		test_target_without_version,
		NULL,
		NULL,
		MUNIT_TEST_OPTION_NONE,
		NULL
	},
	{ NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL }
};
