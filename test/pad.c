// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// controltogether-pad (pad/, docs/pad-helper.md): its command line, the lines it reads on stdin
// and writes on stdout, and the filter that lets only changes through, without a console or a
// game computer. Built by pad/CMakeLists.txt as pad-tests (scripts/ci/build-pad.sh runs it), and
// by the project's own build as pad-unit. A game computer's side: test/pad_gc.cpp.

#include <munit.h>

#include "padproto.h"

#include <chiaki/time.h>

#include <stdio.h>
#include <string.h>

#define ARGV(...) ((char *[]){ "controltogether-pad", __VA_ARGS__, NULL })
#define ARGC(argv) ((int)(sizeof(argv) / sizeof(argv[0])) - 1)

static bool parse_args(PadArgs *args, PadError *err, int argc, char **argv)
{
	memset(err, 0, sizeof(*err));
	return pad_args_parse(argc, argv, args, err);
}

#define ARGS_OK(args, ...) do { \
	char **argv_ = ARGV(__VA_ARGS__); \
	int argc_ = 0; while(argv_[argc_]) argc_++; \
	PadError err_; \
	bool ok_ = parse_args(&(args), &err_, argc_, argv_); \
	if(!ok_) munit_errorf("pad_args_parse failed: %s", err_.message); \
} while(0)

#define ARGS_BAD(...) do { \
	char **argv_ = ARGV(__VA_ARGS__); \
	int argc_ = 0; while(argv_[argc_]) argc_++; \
	PadArgs args_; PadError err_; \
	munit_assert_false(parse_args(&args_, &err_, argc_, argv_)); \
	munit_assert_string_equal(err_.code, "bad_arguments"); \
	munit_assert_size(strlen(err_.message), >, 0); \
} while(0)

static MunitResult test_args(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	PadArgs args;

	ARGS_OK(args, "discover");
	munit_assert_int(args.cmd, ==, PAD_CMD_DISCOVER);
	munit_assert_null(args.host);
	munit_assert_uint(args.timeout_ms, ==, 2000);

	ARGS_OK(args, "discover", "--host", "192.168.1.20", "--timeout-ms=500");
	munit_assert_string_equal(args.host, "192.168.1.20");
	munit_assert_uint(args.timeout_ms, ==, 500);

	ARGS_OK(args, "register", "--host=10.0.0.2", "--target", "ps4");
	munit_assert_int(args.cmd, ==, PAD_CMD_REGISTER);
	munit_assert_true(args.target_set);
	munit_assert_false(args.ps5);

	ARGS_OK(args, "wake", "--target", "ps5", "--host", "10.0.0.2", "--verbose");
	munit_assert_int(args.cmd, ==, PAD_CMD_WAKE);
	munit_assert_true(args.ps5);
	munit_assert_true(args.verbose);

	ARGS_OK(args, "play", "--host", "ps5.local", "--target", "ps5", "--dualsense", "--retry-seconds", "0");
	munit_assert_int(args.cmd, ==, PAD_CMD_PLAY);
	munit_assert_true(args.dualsense);
	munit_assert_uint(args.retry_seconds, ==, 0);

	ARGS_OK(args, "play", "--host", "10.0.0.2", "--target", "ps4");
	munit_assert_false(args.dualsense);
	munit_assert_uint(args.retry_seconds, ==, 20);

	munit_assert_false(args.gc);
	munit_assert_false(args.port_set);
	munit_assert_uint(args.port, ==, 9413);

	// A game computer
	ARGS_OK(args, "discover", "--port", "9500");
	munit_assert_true(args.port_set);
	munit_assert_uint(args.port, ==, 9500);
	ARGS_OK(args, "pair", "--host", "192.168.1.30");
	munit_assert_int(args.cmd, ==, PAD_CMD_PAIR);
	munit_assert_true(args.gc);
	munit_assert_false(args.ps5);
	munit_assert_false(args.app_id_set);
	munit_assert_uint(args.port, ==, 9413);
	ARGS_OK(args, "pair", "--host", "192.168.1.30", "--target", "gc", "--port=9414", "--app-id", "00112233445566778899AABBCCDDEEFF");
	munit_assert_true(args.gc);
	munit_assert_uint(args.port, ==, 9414);
	munit_assert_true(args.app_id_set);
	munit_assert_uint8(args.app_id[0], ==, 0x00);
	munit_assert_uint8(args.app_id[15], ==, 0xff);
	ARGS_OK(args, "wake", "--host", "192.168.1.30", "--target", "gc", "--mac", "aa:bb:cc:dd:ee:ff", "--mac=AA-BB-CC-DD-EE-00");
	munit_assert_int(args.cmd, ==, PAD_CMD_WAKE);
	munit_assert_true(args.gc);
	munit_assert_size(args.mac_count, ==, 2);
	munit_assert_string_equal(args.macs[1], "AA-BB-CC-DD-EE-00");
	ARGS_OK(args, "play", "--host", "steamdeck.local", "--target", "gc", "--port", "9413", "--retry-seconds", "90", "--dualsense");
	munit_assert_int(args.cmd, ==, PAD_CMD_PLAY);
	munit_assert_true(args.gc);
	munit_assert_false(args.ps5);
	munit_assert_uint(args.retry_seconds, ==, 90);

	ARGS_OK(args, "--version");
	munit_assert_int(args.cmd, ==, PAD_CMD_VERSION);
	ARGS_OK(args, "--help");
	munit_assert_int(args.cmd, ==, PAD_CMD_HELP);

	PadError err;
	char *none[] = { "controltogether-pad", NULL };
	munit_assert_false(parse_args(&args, &err, 1, none));
	munit_assert_string_equal(err.code, "bad_arguments");

	ARGS_BAD("connect");
	ARGS_BAD("discover", "extra");
	ARGS_BAD("discover", "--bogus");
	ARGS_BAD("discover", "--target", "ps5"); // discover finds both
	ARGS_BAD("discover", "--timeout-ms", "0");
	ARGS_BAD("discover", "--timeout-ms", "-5");
	ARGS_BAD("discover", "--timeout-ms", "2s");
	ARGS_BAD("discover", "--timeout-ms", "9999999");
	ARGS_BAD("discover", "--timeout-ms");
	ARGS_BAD("discover", "--dualsense");
	ARGS_BAD("discover", "--host", "");
	ARGS_BAD("discover", "--host", "a b");
	ARGS_BAD("register", "--target", "ps5");
	ARGS_BAD("register", "--host", "10.0.0.2");
	ARGS_BAD("register", "--host", "10.0.0.2", "--target", "ps3");
	ARGS_BAD("wake", "--host", "10.0.0.2", "--target", "ps5", "--dualsense");
	ARGS_BAD("play", "--host", "10.0.0.2", "--target", "ps5", "--dualsense=yes");
	ARGS_BAD("play", "--host", "10.0.0.2", "--target", "ps5", "--retry-seconds", "601");
	ARGS_BAD("play", "--host", "10.0.0.2", "--target", "ps5", "--timeout-ms", "100");
	ARGS_BAD("--version", "--verbose");
	// A game computer's options only where they mean something
	ARGS_BAD("pair");
	ARGS_BAD("pair", "--host", "10.0.0.2", "--target", "ps5");
	ARGS_BAD("pair", "--host", "10.0.0.2", "--app-id", "0011");
	ARGS_BAD("pair", "--host", "10.0.0.2", "--app-id", "00112233445566778899aabbccddeefg");
	ARGS_BAD("pair", "--host", "10.0.0.2", "--retry-seconds", "5");
	ARGS_BAD("register", "--host", "10.0.0.2", "--target", "gc");
	ARGS_BAD("wake", "--host", "10.0.0.2", "--target", "gc");
	ARGS_BAD("wake", "--host", "10.0.0.2", "--target", "ps5", "--mac", "aa:bb:cc:dd:ee:ff");
	ARGS_BAD("wake", "--host", "10.0.0.2", "--target", "gc", "--mac", "aa:bb:cc:dd:ee");
	ARGS_BAD("wake", "--host", "10.0.0.2", "--target", "gc", "--mac", "aa:bb-cc:dd:ee:ff");
	ARGS_BAD("wake", "--host", "10.0.0.2", "--target", "gc", "--mac", "aa:bb:cc:dd:ee:fg");
	ARGS_BAD("wake", "--host", "10.0.0.2", "--target", "gc", "--mac", "aa:bb:cc:dd:ee:ff", "--port", "9413");
	ARGS_BAD("play", "--host", "10.0.0.2", "--target", "ps5", "--port", "9413");
	ARGS_BAD("play", "--host", "10.0.0.2", "--target", "gc", "--port", "0");
	ARGS_BAD("play", "--host", "10.0.0.2", "--target", "gc", "--port", "65536");
	ARGS_BAD("play", "--host", "10.0.0.2", "--target", "gc", "--mac", "aa:bb:cc:dd:ee:ff");
	ARGS_BAD("play", "--host", "10.0.0.2", "--target", "xbox");
	ARGS_BAD("discover", "--mac", "aa:bb:cc:dd:ee:ff");
	ARGS_BAD("discover", "--app-id", "00112233445566778899aabbccddeeff");
	return MUNIT_OK;
}

static MunitResult test_json_parse(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	static PadJsonDoc doc;
	const char *why;

	const char *line = " {\"a\": 1, \"b\": [true, false, null, -2.5e2], \"c\": {\"d\": \"x\\\"y\\\\z\\u00e9\\ud83c\\udfae\"}, \"a\": 7} ";
	munit_assert_true(pad_json_parse(&doc, line, strlen(line), &why));
	const PadJsonNode *root = pad_json_root(&doc);
	munit_assert_int(root->type, ==, PAD_JSON_OBJECT);
	munit_assert_int(root->count, ==, 4);
	// A name given twice: the last one counts, as in Python
	munit_assert_double(pad_json_member(&doc, root, "a")->num, ==, 7);
	const PadJsonNode *b = pad_json_member(&doc, root, "b");
	munit_assert_int(b->type, ==, PAD_JSON_ARRAY);
	munit_assert_int(b->count, ==, 4);
	const PadJsonNode *e = pad_json_first(&doc, b);
	munit_assert_int(e->type, ==, PAD_JSON_BOOL);
	munit_assert_true(e->boolean);
	e = pad_json_next(&doc, e);
	munit_assert_false(e->boolean);
	e = pad_json_next(&doc, e);
	munit_assert_int(e->type, ==, PAD_JSON_NULL);
	e = pad_json_next(&doc, e);
	munit_assert_double(e->num, ==, -250.0);
	munit_assert_null(pad_json_next(&doc, e));
	const PadJsonNode *d = pad_json_member(&doc, pad_json_member(&doc, root, "c"), "d");
	munit_assert_string_equal(d->str, "x\"y\\z\xc3\xa9\xf0\x9f\x8e\xae");
	munit_assert_size(d->str_len, ==, 11);
	munit_assert_null(pad_json_member(&doc, root, "missing"));

	static const char *bad[] = {
		"",
		"   ",
		"{",
		"{\"a\":1",
		"{\"a\":1,}",
		"{\"a\" 1}",
		"{a:1}",
		"[1,2",
		"[1 2]",
		"{\"a\":1} x",
		"{\"a\":01}",
		"{\"a\":-}",
		"{\"a\":1.}",
		"{\"a\":1e}",
		"{\"a\":.5}",
		"{\"a\":+1}",
		"{\"a\":tru}",
		"{\"a\":\"open}",
		"{\"a\":\"\\q\"}",
		"{\"a\":\"\\u12\"}",
		"{\"a\":\"\\ud83c\"}",
		"{\"a\":\"\\udfae\"}",
		"{\"a\":\"\\u0000\"}",
		"{\"a\":\"tab\there\"}",
		"[[[[[[[[[[1]]]]]]]]]]",
		"'single'",
	};
	for(size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
	{
		why = NULL;
		if(pad_json_parse(&doc, bad[i], strlen(bad[i]), &why))
			munit_errorf("accepted: %s", bad[i]);
		munit_assert_not_null(why);
	}

	// More values than a line may have
	char many[PAD_LINE_MAX];
	size_t n = 0;
	many[n++] = '[';
	for(int i = 0; i < PAD_JSON_NODES_MAX + 4; i++)
		n += (size_t)snprintf(many + n, sizeof(many) - n, i ? ",%d" : "%d", i);
	many[n++] = ']';
	munit_assert_false(pad_json_parse(&doc, many, n, &why));

	// Longer than a line may be
	static char longer[PAD_LINE_MAX + 16];
	memset(longer, ' ', sizeof(longer));
	longer[0] = '1';
	munit_assert_false(pad_json_parse(&doc, longer, sizeof(longer), &why));
	return MUNIT_OK;
}

static const char *out_line(const char *value, size_t len)
{
	static PadOut out;
	pad_out_begin(&out, "e");
	pad_out_strn(&out, "v", value, len);
	return pad_out_end(&out);
}

static MunitResult test_json_out(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	PadOut out;
	pad_out_begin(&out, "console");
	pad_out_str(&out, "host", "192.168.1.20");
	pad_out_int(&out, "n", -42);
	pad_out_bool(&out, "ok", true);
	uint8_t bytes[] = { 0, 7, 255 };
	pad_out_bytes(&out, "b", bytes, sizeof(bytes));
	munit_assert_string_equal(pad_out_end(&out),
		"{\"event\":\"console\",\"host\":\"192.168.1.20\",\"n\":-42,\"ok\":true,\"b\":[0,7,255]}");
	const char *list[] = { "aa:bb:cc:dd:ee:ff", "x\"y" };
	pad_out_begin(&out, "game_computer");
	pad_out_str_list(&out, "wake", list, 2);
	pad_out_str_list(&out, "none", NULL, 0);
	munit_assert_string_equal(pad_out_end(&out),
		"{\"event\":\"game_computer\",\"wake\":[\"aa:bb:cc:dd:ee:ff\",\"x\\\"y\"],\"none\":[]}");

	munit_assert_string_equal(out_line("a\"b\\c/d", 7), "{\"event\":\"e\",\"v\":\"a\\\"b\\\\c/d\"}");
	munit_assert_string_equal(out_line("\n\r\t\b\f\x01\x1f\x7f", 8),
		"{\"event\":\"e\",\"v\":\"\\n\\r\\t\\b\\f\\u0001\\u001f\\u007f\"}");
	// Valid UTF-8 stays as it is
	munit_assert_string_equal(out_line("PS5-\xc3\xa9\xe2\x82\xac\xf0\x9f\x8e\xae", 13),
		"{\"event\":\"e\",\"v\":\"PS5-\xc3\xa9\xe2\x82\xac\xf0\x9f\x8e\xae\"}");
	// What is not becomes U+FFFD, byte by byte: a lone byte, a cut sequence, an overlong form,
	// a surrogate, beyond U+10FFFF
	munit_assert_string_equal(out_line("a\xff" "b", 3), "{\"event\":\"e\",\"v\":\"a\\ufffdb\"}");
	munit_assert_string_equal(out_line("\xe2\x82", 2), "{\"event\":\"e\",\"v\":\"\\ufffd\\ufffd\"}");
	munit_assert_string_equal(out_line("\xc0\xaf", 2), "{\"event\":\"e\",\"v\":\"\\ufffd\\ufffd\"}");
	munit_assert_string_equal(out_line("\xed\xa0\x80", 3), "{\"event\":\"e\",\"v\":\"\\ufffd\\ufffd\\ufffd\"}");
	munit_assert_string_equal(out_line("\xf4\x90\x80\x80", 4), "{\"event\":\"e\",\"v\":\"\\ufffd\\ufffd\\ufffd\\ufffd\"}");
	// A NUL inside a console's name does not end the line early
	munit_assert_string_equal(out_line("a\0b", 3), "{\"event\":\"e\",\"v\":\"a\\u0000b\"}");

	// What is written reads back the same
	static PadJsonDoc doc;
	const char *why;
	const char *text = "q\"\\\n\x01\xc3\xa9 end";
	const char *line = out_line(text, strlen(text));
	munit_assert_true(pad_json_parse(&doc, line, strlen(line), &why));
	munit_assert_string_equal(pad_json_member(&doc, pad_json_root(&doc), "v")->str, text);

	// On a Mac, why nothing answered: valid JSON, the arrows as UTF-8
	pad_out_local_network_warning(&out, true);
	munit_assert_string_equal(pad_out_end(&out), "{\"event\":\"warning\",\"code\":\"local_network\",\"message\":\"Nothing answered. "
		"On a Mac, allow CryptoPad under System Settings \xe2\x80\xba Privacy & Security \xe2\x80\xba Local Network, then search again.\"}");
	pad_out_local_network_warning(&out, false);
	munit_assert_not_null(strstr(pad_out_end(&out), "Local Network, then try again.\"}"));
#ifdef __APPLE__
	munit_assert_true(pad_warns_local_network());
#else
	munit_assert_false(pad_warns_local_network());
#endif

	// A line that does not fit becomes an error line, still one valid JSON object
	static char big[PAD_OUT_MAX];
	memset(big, 'x', sizeof(big));
	line = out_line(big, sizeof(big));
	munit_assert_true(pad_json_parse(&doc, line, strlen(line), &why));
	munit_assert_string_equal(pad_json_member(&doc, pad_json_root(&doc), "event")->str, "error");
	return MUNIT_OK;
}

static MunitResult test_hex(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	uint8_t b[4];
	munit_assert_true(pad_hex_decode("00aBfF10", 8, b, 4));
	munit_assert_uint8(b[0], ==, 0x00);
	munit_assert_uint8(b[1], ==, 0xab);
	munit_assert_uint8(b[2], ==, 0xff);
	munit_assert_uint8(b[3], ==, 0x10);
	munit_assert_false(pad_hex_decode("00ab", 4, b, 4));
	munit_assert_false(pad_hex_decode("00abff1g", 8, b, 4));
	char s[9];
	pad_hex_encode(b, 4, s);
	munit_assert_string_equal(s, "00abff10");

	uint8_t key[16] = { 'a', '1', 'B', '2', 'c', '3', 'd', '4' };
	uint64_t credential = 0;
	munit_assert_true(pad_regist_key_credential(key, &credential));
	munit_assert_uint64(credential, ==, 0xa1b2c3d4);
	uint8_t too_long[16] = { '1', '2', '3', '4', '5', '6', '7', '8', '9' };
	munit_assert_false(pad_regist_key_credential(too_long, &credential));
	uint8_t empty[16] = { 0 };
	munit_assert_false(pad_regist_key_credential(empty, &credential));
	uint8_t not_hex[16] = { 'x', 'y' };
	munit_assert_false(pad_regist_key_credential(not_hex, &credential));

	// A network adapter's address, as a game computer lists it and --mac takes it
	uint8_t mac[6];
	char text[18];
	munit_assert_true(pad_mac_parse("AA-bb-0C-dd-EE-f1", mac));
	pad_mac_format(mac, text);
	munit_assert_string_equal(text, "aa:bb:0c:dd:ee:f1");
	munit_assert_true(pad_mac_parse("00:11:22:33:44:55", mac));
	munit_assert_uint8(mac[5], ==, 0x55);
	munit_assert_false(pad_mac_parse("00:11:22:33:44", mac));
	munit_assert_false(pad_mac_parse("00:11:22:33:44:55:66", mac));
	munit_assert_false(pad_mac_parse("00:11-22:33:44:55", mac));
	munit_assert_false(pad_mac_parse("0011.2233.4455", mac));
	munit_assert_false(pad_mac_parse("00:11:22:33:44:5x", mac));
	munit_assert_false(pad_mac_parse("", mac));
	munit_assert_false(pad_mac_parse(NULL, mac));
	return MUNIT_OK;
}

// The account id 0x0123456789abcdef, little endian, in base64
#define ACCOUNT_B64 "782riWdFIwE="
#define REGIST_KEY_HEX "6131623263336434" "0000000000000000" // "a1b2c3d4"
#define RP_KEY_HEX "00112233445566778899aabbccddeeff"

#define SECRET_OK(fn, in, text) do { \
	PadError err_; \
	const char *t_ = (text); \
	if(!fn(t_, strlen(t_), &(in), &err_)) munit_errorf("%s failed: %s", #fn, err_.message); \
} while(0)

#define SECRET_BAD(fn, in, text, secret) do { \
	PadError err_; \
	const char *t_ = (text); \
	munit_assert_false(fn(t_, strlen(t_), &(in), &err_)); \
	munit_assert_string_equal(err_.code, "bad_input"); \
	/* a message never repeats what was sent */ \
	if((secret)[0]) munit_assert_null(strstr(err_.message, (secret))); \
} while(0)

static MunitResult test_secrets(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	PadRegisterInput reg;
	SECRET_OK(pad_parse_register_input, reg, "{\"pin\":\"01234567\",\"account_id\":\"" ACCOUNT_B64 "\"}");
	munit_assert_uint32(reg.pin, ==, 1234567);
	static const uint8_t account[8] = { 0xef, 0xcd, 0xab, 0x89, 0x67, 0x45, 0x23, 0x01 };
	munit_assert_memory_equal(8, reg.account_id, account);
	SECRET_OK(pad_parse_register_input, reg, "{\"pin\":12345678,\"account_id\":\"782riWdFIwE\"}");
	munit_assert_uint32(reg.pin, ==, 12345678);
	munit_assert_memory_equal(8, reg.account_id, account);
	// The URL alphabet, as some tools write it
	SECRET_OK(pad_parse_register_input, reg, "{\"pin\":\"12345678\",\"account_id\":\"-_-_-_-_-_8=\"}");

	SECRET_BAD(pad_parse_register_input, reg, "", "");
	SECRET_BAD(pad_parse_register_input, reg, "[1]", "");
	SECRET_BAD(pad_parse_register_input, reg, "{\"pin\":\"1234567\",\"account_id\":\"" ACCOUNT_B64 "\"}", "1234567");
	SECRET_BAD(pad_parse_register_input, reg, "{\"pin\":\"123456789\",\"account_id\":\"" ACCOUNT_B64 "\"}", "123456789");
	SECRET_BAD(pad_parse_register_input, reg, "{\"pin\":\"1234567a\",\"account_id\":\"" ACCOUNT_B64 "\"}", "1234567a");
	SECRET_BAD(pad_parse_register_input, reg, "{\"pin\":123456789,\"account_id\":\"" ACCOUNT_B64 "\"}", "123456789");
	SECRET_BAD(pad_parse_register_input, reg, "{\"pin\":1.5,\"account_id\":\"" ACCOUNT_B64 "\"}", "");
	SECRET_BAD(pad_parse_register_input, reg, "{\"account_id\":\"" ACCOUNT_B64 "\"}", "");
	SECRET_BAD(pad_parse_register_input, reg, "{\"pin\":\"12345678\"}", "12345678");
	SECRET_BAD(pad_parse_register_input, reg, "{\"pin\":\"12345678\",\"account_id\":\"782riWdFIwEE\"}", "782riWdFIwEE");
	SECRET_BAD(pad_parse_register_input, reg, "{\"pin\":\"12345678\",\"account_id\":\"782riWdFIw\"}", "782riWdFIw");
	SECRET_BAD(pad_parse_register_input, reg, "{\"pin\":\"12345678\",\"account_id\":\"782riW*FIwE=\"}", "782riW");
	SECRET_BAD(pad_parse_register_input, reg, "{\"pin\":\"12345678\",\"account_id\":\"\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\"}", "");
	SECRET_BAD(pad_parse_register_input, reg, "{\"pin\":\"12345678\",\"account_id\":1234}", "");

	PadWakeInput wake;
	SECRET_OK(pad_parse_wake_input, wake, "{\"regist_key\":\"" REGIST_KEY_HEX "\"}");
	munit_assert_uint64(wake.credential, ==, 0xa1b2c3d4);
	SECRET_BAD(pad_parse_wake_input, wake, "{}", "");
	SECRET_BAD(pad_parse_wake_input, wake, "{\"regist_key\":\"6131623263336434\"}", "6131623263336434");
	SECRET_BAD(pad_parse_wake_input, wake, "{\"regist_key\":\"zz31623263336434" "0000000000000000\"}", "zz316232");
	// 16 bytes, but no key of a console: nine digits
	SECRET_BAD(pad_parse_wake_input, wake, "{\"regist_key\":\"613162326333643435" "00000000000000\"}", "6131623263");

	PadPlayInput play;
	SECRET_OK(pad_parse_play_input, play, "{\"regist_key\":\"" REGIST_KEY_HEX "\",\"rp_key\":\"" RP_KEY_HEX "\"}");
	munit_assert_memory_equal(8, play.regist_key, "a1b2c3d4");
	munit_assert_uint8(play.regist_key[8], ==, 0);
	munit_assert_uint8(play.rp_key[0], ==, 0x00);
	munit_assert_uint8(play.rp_key[15], ==, 0xff);
	munit_assert_false(play.have_server_mac);
	munit_assert_false(play.have_rp_key_type);
	SECRET_OK(pad_parse_play_input, play, "{\"regist_key\":\"" REGIST_KEY_HEX "\",\"rp_key\":\"" RP_KEY_HEX
		"\",\"server_mac\":\"A0B1C2D3E4F5\",\"rp_key_type\":2}");
	munit_assert_true(play.have_server_mac);
	munit_assert_uint8(play.server_mac[0], ==, 0xa0);
	munit_assert_uint8(play.server_mac[5], ==, 0xf5);
	munit_assert_true(play.have_rp_key_type);
	munit_assert_uint32(play.rp_key_type, ==, 2);
	SECRET_BAD(pad_parse_play_input, play, "{\"regist_key\":\"" REGIST_KEY_HEX "\"}", "6131623263336434");
	SECRET_BAD(pad_parse_play_input, play, "{\"rp_key\":\"" RP_KEY_HEX "\"}", RP_KEY_HEX);
	SECRET_BAD(pad_parse_play_input, play, "{\"regist_key\":\"" REGIST_KEY_HEX "\",\"rp_key\":\"0011\"}", "6131623263336434");
	SECRET_BAD(pad_parse_play_input, play, "{\"regist_key\":\"" REGIST_KEY_HEX "\",\"rp_key\":\"" RP_KEY_HEX "\",\"server_mac\":\"a0b1\"}", RP_KEY_HEX);
	SECRET_BAD(pad_parse_play_input, play, "{\"regist_key\":\"" REGIST_KEY_HEX "\",\"rp_key\":\"" RP_KEY_HEX "\",\"rp_key_type\":\"2\"}", RP_KEY_HEX);
	SECRET_BAD(pad_parse_play_input, play, "{\"regist_key\":\"" REGIST_KEY_HEX "\",\"rp_key\":\"" RP_KEY_HEX "\",\"rp_key_type\":-1}", RP_KEY_HEX);

	// A game computer: the PIN it shows, as typed (with a space), as a number (its zeros lost)
	PadPinInput pin;
	SECRET_OK(pad_parse_pin_input, pin, "{\"pin\":\"01234567\"}");
	munit_assert_string_equal(pin.pin, "01234567");
	munit_assert_false(pin.stop);
	SECRET_OK(pad_parse_pin_input, pin, "{\"pin\":\"0123 4567\"}");
	munit_assert_string_equal(pin.pin, "01234567");
	SECRET_OK(pad_parse_pin_input, pin, "{\"pin\":1234567}");
	munit_assert_string_equal(pin.pin, "01234567");
	SECRET_OK(pad_parse_pin_input, pin, "{\"cmd\":\"stop\"}");
	munit_assert_true(pin.stop);
	SECRET_BAD(pad_parse_pin_input, pin, "{\"pin\":\"1234567\"}", "1234567");
	SECRET_BAD(pad_parse_pin_input, pin, "{\"pin\":\"123456789\"}", "123456789");
	SECRET_BAD(pad_parse_pin_input, pin, "{\"pin\":\"1234567a\"}", "1234567a");
	SECRET_BAD(pad_parse_pin_input, pin, "{\"pin\":123456789}", "123456789");
	SECRET_BAD(pad_parse_pin_input, pin, "{\"pin\":-1}", "");
	SECRET_BAD(pad_parse_pin_input, pin, "{}", "");
	SECRET_BAD(pad_parse_pin_input, pin, "12345678", "12345678");
	munit_assert_string_equal(pin.pin, "");

#define GC_ID_HEX "00112233445566778899aabbccddeeff"
#define GC_KEY_HEX "ffeeddccbbaa99887766554433221100" "0123456789abcdef0123456789abcdef"
	PadGcPlayInput gc;
	SECRET_OK(pad_parse_gc_play_input, gc, "{\"app_id\":\"" GC_ID_HEX "\",\"pair_key\":\"" GC_KEY_HEX "\"}");
	munit_assert_false(gc.have_id);
	munit_assert_uint8(gc.app_id[1], ==, 0x11);
	munit_assert_uint8(gc.pair_key[0], ==, 0xff);
	munit_assert_uint8(gc.pair_key[31], ==, 0xef);
	SECRET_OK(pad_parse_gc_play_input, gc, "{\"id\":\"" GC_ID_HEX "\",\"app_id\":\"" GC_ID_HEX "\",\"pair_key\":\"" GC_KEY_HEX "\",\"name\":\"steamdeck\"}");
	munit_assert_true(gc.have_id);
	munit_assert_uint8(gc.id[15], ==, 0xff);
	SECRET_BAD(pad_parse_gc_play_input, gc, "{\"app_id\":\"" GC_ID_HEX "\"}", "");
	SECRET_BAD(pad_parse_gc_play_input, gc, "{\"pair_key\":\"" GC_KEY_HEX "\"}", GC_KEY_HEX);
	SECRET_BAD(pad_parse_gc_play_input, gc, "{\"app_id\":\"" GC_ID_HEX "\",\"pair_key\":\"ffeeddcc\"}", "ffeeddcc");
	SECRET_BAD(pad_parse_gc_play_input, gc, "{\"app_id\":\"0011\",\"pair_key\":\"" GC_KEY_HEX "\"}", GC_KEY_HEX);
	SECRET_BAD(pad_parse_gc_play_input, gc, "{\"id\":\"0011\",\"app_id\":\"" GC_ID_HEX "\",\"pair_key\":\"" GC_KEY_HEX "\"}", GC_KEY_HEX);
	SECRET_BAD(pad_parse_gc_play_input, gc, "{\"regist_key\":\"" REGIST_KEY_HEX "\",\"rp_key\":\"" RP_KEY_HEX "\"}", RP_KEY_HEX);
	munit_assert_uint8(gc.pair_key[0], ==, 0);
	return MUNIT_OK;
}

static bool apply(PadInputState *s, const char *line, PadLineResult *res)
{
	PadError err;
	return pad_input_apply_line(s, line, strlen(line), res, &err);
}

#define APPLY_OK(s, line, res) do { \
	PadError err_; \
	const char *l_ = (line); \
	if(!pad_input_apply_line(&(s), l_, strlen(l_), &(res), &err_)) munit_errorf("line refused: %s", err_.message); \
} while(0)

static MunitResult test_controller_lines(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	PadInputState s;
	PadLineResult res;
	pad_input_init(&s, true);
	munit_assert_uint32(s.state.buttons, ==, 0);
	munit_assert_int(s.state.touches[0].id, ==, -1);

	APPLY_OK(s, "{\"buttons\":513,\"l2\":10,\"r2\":255,\"lx\":-32768,\"ly\":32767,\"rx\":100,\"ry\":-100}", res);
	munit_assert_int(res.kind, ==, PAD_LINE_STATE);
	munit_assert_uint32(s.state.buttons, ==, CHIAKI_CONTROLLER_BUTTON_CROSS | CHIAKI_CONTROLLER_BUTTON_R1);
	munit_assert_uint8(s.state.l2_state, ==, 10);
	munit_assert_uint8(s.state.r2_state, ==, 255);
	munit_assert_int16(s.state.left_x, ==, -32768);
	munit_assert_int16(s.state.left_y, ==, 32767);
	munit_assert_int16(s.state.right_x, ==, 100);
	munit_assert_int16(s.state.right_y, ==, -100);

	// What a line leaves out stays
	APPLY_OK(s, "{\"lx\":5}", res);
	munit_assert_int16(s.state.left_x, ==, 5);
	munit_assert_uint32(s.state.buttons, ==, CHIAKI_CONTROLLER_BUTTON_CROSS | CHIAKI_CONTROLLER_BUTTON_R1);
	munit_assert_uint8(s.state.r2_state, ==, 255);

	// Out of range: clamped; bits above the 16 buttons: dropped; fractions: cut
	APPLY_OK(s, "{\"buttons\":4294967295,\"l2\":300,\"r2\":-4,\"lx\":40000,\"ly\":-40000,\"rx\":12.9}", res);
	munit_assert_uint32(s.state.buttons, ==, 0xffff);
	munit_assert_uint8(s.state.l2_state, ==, 255);
	munit_assert_uint8(s.state.r2_state, ==, 0);
	munit_assert_int16(s.state.left_x, ==, 32767);
	munit_assert_int16(s.state.left_y, ==, -32768);
	munit_assert_int16(s.state.right_x, ==, 12);

	// A line with a mistake changes nothing
	PadInputState before = s;
	munit_assert_false(apply(&s, "{\"buttons\":0,\"lx\":\"left\"}", &res));
	munit_assert_false(apply(&s, "{\"buttons\":-1}", &res));
	munit_assert_false(apply(&s, "{\"buttons\":1.5}", &res));
	munit_assert_false(apply(&s, "{\"buttons\":0,\"touch\":5}", &res));
	munit_assert_false(apply(&s, "{\"buttons\":0,\"touch\":[{\"x\":1}]}", &res));
	munit_assert_false(apply(&s, "not json", &res));
	munit_assert_false(apply(&s, "[0]", &res));
	munit_assert_false(apply(&s, "{\"cmd\":\"restart\"}", &res));
	munit_assert_false(apply(&s, "{\"login_pin\":1234}", &res));
	munit_assert_memory_equal(sizeof(s), &s, &before);

	APPLY_OK(s, "{\"cmd\":\"stop\"}", res);
	munit_assert_int(res.kind, ==, PAD_LINE_STOP);
	APPLY_OK(s, "{\"cmd\":\"standby\"}", res);
	munit_assert_int(res.kind, ==, PAD_LINE_STANDBY);
	APPLY_OK(s, "{\"cmd\":\"take_over\"}", res);
	munit_assert_int(res.kind, ==, PAD_LINE_TAKE_OVER);
	APPLY_OK(s, "{\"login_pin\":\"0420\"}", res);
	munit_assert_int(res.kind, ==, PAD_LINE_LOGIN_PIN);
	munit_assert_size(res.login_pin_len, ==, 4);
	munit_assert_memory_equal(4, res.login_pin, "0420");
	// Unknown names are left alone: a newer program may send more
	APPLY_OK(s, "{\"buttons\":0,\"gyro\":[0,0,0]}", res);
	munit_assert_uint32(s.state.buttons, ==, 0);
	return MUNIT_OK;
}

static int touch_slot(const PadInputState *s, int64_t finger)
{
	for(int i = 0; i < CHIAKI_CONTROLLER_TOUCHES_MAX; i++)
	{
		if(s->finger[i] == finger)
			return i;
	}
	return -1;
}

static MunitResult test_touch(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	PadInputState s;
	PadLineResult res;
	pad_input_init(&s, false); // PS4: y up to 941

	APPLY_OK(s, "{\"touch\":[{\"id\":7,\"x\":100,\"y\":2000}]}", res);
	int a = touch_slot(&s, 7);
	munit_assert_int(a, >=, 0);
	munit_assert_int(s.state.touches[a].id, >=, 0);
	munit_assert_uint16(s.state.touches[a].x, ==, 100);
	munit_assert_uint16(s.state.touches[a].y, ==, PAD_PS4_TOUCH_MAX_Y);
	int8_t first_id = s.state.touches[a].id;

	// Moving keeps the finger's id with the console
	APPLY_OK(s, "{\"touch\":[{\"id\":7,\"x\":5000,\"y\":-3}]}", res);
	munit_assert_int(touch_slot(&s, 7), ==, a);
	munit_assert_int(s.state.touches[a].id, ==, first_id);
	munit_assert_uint16(s.state.touches[a].x, ==, PAD_PS4_TOUCH_MAX_X);
	munit_assert_uint16(s.state.touches[a].y, ==, 0);

	// A second finger, then a third that the touchpad cannot tell apart
	APPLY_OK(s, "{\"touch\":[{\"id\":7,\"x\":1,\"y\":1},{\"id\":9,\"x\":2,\"y\":2},{\"id\":11,\"x\":3,\"y\":3}]}", res);
	int b = touch_slot(&s, 9);
	munit_assert_int(b, >=, 0);
	munit_assert_int(b, !=, a);
	munit_assert_int(touch_slot(&s, 11), ==, -1);
	munit_assert_int(s.state.touches[b].id, !=, first_id);

	// The first is lifted, the second stays where it is
	int8_t second_id = s.state.touches[b].id;
	APPLY_OK(s, "{\"touch\":[{\"id\":9,\"x\":2,\"y\":2}]}", res);
	munit_assert_int(touch_slot(&s, 7), ==, -1);
	munit_assert_int(s.state.touches[a].id, ==, -1);
	munit_assert_int(s.state.touches[b].id, ==, second_id);

	// Without "touch" the fingers stay; an empty list or null lifts them all
	APPLY_OK(s, "{\"buttons\":16384}", res);
	munit_assert_int(s.state.touches[b].id, ==, second_id);
	APPLY_OK(s, "{\"touch\":[]}", res);
	munit_assert_int(s.state.touches[0].id, ==, -1);
	munit_assert_int(s.state.touches[1].id, ==, -1);
	APPLY_OK(s, "{\"touch\":[{\"x\":10,\"y\":10}]}", res); // no id: its place in the list
	munit_assert_int(touch_slot(&s, 0), >=, 0);
	APPLY_OK(s, "{\"touch\":null}", res);
	munit_assert_int(touch_slot(&s, 0), ==, -1);

	// A new finger is a new touch for the console, even in the same place
	APPLY_OK(s, "{\"touch\":[{\"id\":1,\"x\":10,\"y\":10}]}", res);
	int8_t id1 = s.state.touches[touch_slot(&s, 1)].id;
	APPLY_OK(s, "{\"touch\":[]}", res);
	APPLY_OK(s, "{\"touch\":[{\"id\":1,\"x\":10,\"y\":10}]}", res);
	munit_assert_int(s.state.touches[touch_slot(&s, 1)].id, !=, id1);

	pad_input_init(&s, true); // PS5: y up to 1079
	APPLY_OK(s, "{\"touch\":[{\"id\":0,\"x\":1919,\"y\":5000}]}", res);
	munit_assert_uint16(s.state.touches[touch_slot(&s, 0)].y, ==, PAD_PS5_TOUCH_MAX_Y);
	return MUNIT_OK;
}

static MunitResult test_filter(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	PadInputState s;
	PadLineResult res;
	PadFilter f;
	pad_input_init(&s, true);
	pad_filter_init(&f);

	// The first state goes out, the same one again does not
	munit_assert_true(pad_filter_changed(&f, &s.state));
	munit_assert_false(pad_filter_changed(&f, &s.state));
	APPLY_OK(s, "{\"buttons\":0,\"lx\":0}", res);
	munit_assert_false(pad_filter_changed(&f, &s.state));
	APPLY_OK(s, "{\"buttons\":1}", res);
	munit_assert_true(pad_filter_changed(&f, &s.state));
	munit_assert_false(pad_filter_changed(&f, &s.state));
	APPLY_OK(s, "{\"r2\":1}", res);
	munit_assert_true(pad_filter_changed(&f, &s.state));
	APPLY_OK(s, "{\"ry\":-1}", res);
	munit_assert_true(pad_filter_changed(&f, &s.state));
	APPLY_OK(s, "{\"touch\":[{\"id\":3,\"x\":1,\"y\":1}]}", res);
	munit_assert_true(pad_filter_changed(&f, &s.state));
	APPLY_OK(s, "{\"touch\":[{\"id\":3,\"x\":1,\"y\":1}]}", res);
	munit_assert_false(pad_filter_changed(&f, &s.state));
	APPLY_OK(s, "{\"touch\":[{\"id\":3,\"x\":2,\"y\":1}]}", res);
	munit_assert_true(pad_filter_changed(&f, &s.state));
	APPLY_OK(s, "{\"touch\":[]}", res);
	munit_assert_true(pad_filter_changed(&f, &s.state));
	return MUNIT_OK;
}

static MunitResult test_throughput(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	// A controller read 250 times a second, for 40 seconds, worked through: far below a second
	// on any computer (the bound is generous for loaded build machines and Wine)
	PadInputState s;
	PadLineResult res;
	PadFilter f;
	pad_input_init(&s, true);
	pad_filter_init(&f);
	char line[256];
	unsigned int sent = 0;
	uint64_t start = chiaki_time_now_monotonic_ms();
	for(int i = 0; i < 10000; i++)
	{
		snprintf(line, sizeof(line),
			"{\"buttons\":%d,\"l2\":%d,\"r2\":0,\"lx\":%d,\"ly\":-1200,\"rx\":0,\"ry\":0,\"touch\":[{\"id\":0,\"x\":%d,\"y\":300}]}",
			(i / 50) & 0xffff, i % 256, (i * 7) % 65536 - 32768, i % 1920);
		APPLY_OK(s, line, res);
		if(pad_filter_changed(&f, &s.state))
			sent++;
	}
	uint64_t took = chiaki_time_now_monotonic_ms() - start;
	munit_assert_uint(sent, ==, 10000);
	munit_assert_uint64(took, <, 5000);
	return MUNIT_OK;
}

static void haptics_frame(uint8_t *buf, size_t samples, int16_t left, int16_t right)
{
	for(size_t i = 0; i < samples; i++)
	{
		// Alternating sign, as a vibration
		int16_t l = (i & 1) ? (int16_t)-left : left;
		int16_t r = (i & 1) ? (int16_t)-right : right;
		buf[i * 4 + 0] = (uint8_t)((uint16_t)l & 0xff);
		buf[i * 4 + 1] = (uint8_t)((uint16_t)l >> 8);
		buf[i * 4 + 2] = (uint8_t)((uint16_t)r & 0xff);
		buf[i * 4 + 3] = (uint8_t)((uint16_t)r >> 8);
	}
}

static MunitResult test_haptics(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	PadHaptics h;
	pad_haptics_init(&h);
	uint8_t buf[120]; // 30 stereo samples, what a PS5 sends every 10 ms

	haptics_frame(buf, 30, 0, 0);
	munit_assert_false(pad_haptics_frame(&h, buf, sizeof(buf), 1000));
	haptics_frame(buf, 30, 30, 40); // noise
	munit_assert_false(pad_haptics_frame(&h, buf, sizeof(buf), 1010));

	haptics_frame(buf, 30, 16384, 4096);
	munit_assert_true(pad_haptics_frame(&h, buf, sizeof(buf), 1020));
	munit_assert_uint8(h.left, ==, 128); // 16384 * 2 >> 8
	munit_assert_uint8(h.right, ==, 32);
	munit_assert_false(pad_haptics_frame(&h, buf, sizeof(buf), 1030));
	// Still on: said again now and then, so a rumble with a short duration keeps going
	munit_assert_true(pad_haptics_frame(&h, buf, sizeof(buf), 1020 + PAD_HAPTICS_REPEAT_MS));

	haptics_frame(buf, 30, 32767, -32768);
	munit_assert_true(pad_haptics_frame(&h, buf, sizeof(buf), 1100));
	munit_assert_uint8(h.left, ==, 255);
	munit_assert_uint8(h.right, ==, 255);

	haptics_frame(buf, 30, 0, 0);
	munit_assert_true(pad_haptics_frame(&h, buf, sizeof(buf), 1110));
	munit_assert_uint8(h.left, ==, 0);
	munit_assert_uint8(h.right, ==, 0);
	munit_assert_false(pad_haptics_frame(&h, buf, sizeof(buf), 2000));

	munit_assert_false(pad_haptics_frame(&h, buf, 0, 3000));
	munit_assert_false(pad_haptics_frame(&h, buf, 7, 3000));
	return MUNIT_OK;
}

static MunitResult test_quit_words(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	munit_assert_string_equal(pad_quit_code(CHIAKI_QUIT_REASON_STOPPED), "stopped");
	munit_assert_string_equal(pad_quit_code(CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_IN_USE), "in_use");
	munit_assert_string_equal(pad_quit_code(CHIAKI_QUIT_REASON_STREAM_CONNECTION_REMOTE_SHUTDOWN), "console_shutdown");
	munit_assert_string_equal(pad_quit_code(CHIAKI_QUIT_REASON_CTRL_CONNECT_FAILED), "connect_failed");
	for(int r = CHIAKI_QUIT_REASON_NONE; r <= CHIAKI_QUIT_REASON_PSN_REGIST_FAILED; r++)
	{
		const char *code = pad_quit_code((ChiakiQuitReason)r);
		munit_assert_size(strlen(code), >, 0);
		for(const char *c = code; *c; c++)
			munit_assert_true((*c >= 'a' && *c <= 'z') || *c == '_');
		munit_assert_size(strlen(pad_quit_text((ChiakiQuitReason)r)), >, 10);
	}
	munit_assert_string_equal(pad_intensity_name(Strong), "strong");
	munit_assert_string_equal(pad_intensity_name(Off), "off");
	return MUNIT_OK;
}

static MunitTest tests[] = {
	{ "/args", test_args, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ "/json_parse", test_json_parse, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ "/json_out", test_json_out, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ "/hex", test_hex, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ "/secrets", test_secrets, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ "/controller_lines", test_controller_lines, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ "/touch", test_touch, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ "/filter", test_filter, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ "/throughput", test_throughput, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ "/haptics", test_haptics, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ "/quit_words", test_quit_words, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL }
};

static const MunitSuite suite = { "/pad", tests, NULL, 1, MUNIT_SUITE_OPTION_NONE };

int main(int argc, char *argv[])
{
	return munit_suite_main(&suite, NULL, argc, argv);
}
