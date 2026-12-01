// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// controltogether-pad: the parts of its interface that need no console or game computer
// (docs/pad-helper.md). Reading the command line and the JSON lines on stdin, writing JSON
// lines, turning a line into a controller state for the library, and the filter that only lets
// changes through. Everything here is plain C on top of chiaki/controller.h, so that test/pad.c
// can try it on its own; the game computer's side, in C++, is padgc.h.

#ifndef PAD_PADPROTO_H
#define PAD_PADPROTO_H

#include <chiaki/controller.h>
#include <chiaki/session.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// What a program that starts controltogether-pad can check with --version: raised when a line
// it sends or reads changes in a way that an older program would not understand
#define PAD_PROTOCOL_VERSION 1

// The longest line read from stdin; a longer one is skipped
#define PAD_LINE_MAX 4096

// Exit codes: 0 done, 1 it did not work (an error line says why), 2 the command line or the
// first line on stdin was wrong
#define PAD_EXIT_FAILED 1
#define PAD_EXIT_USAGE 2

// ---- JSON in -------------------------------------------------------------------------------

typedef enum
{
	PAD_JSON_NULL,
	PAD_JSON_BOOL,
	PAD_JSON_NUMBER,
	PAD_JSON_STRING,
	PAD_JSON_ARRAY,
	PAD_JSON_OBJECT
} PadJsonType;

typedef struct
{
	PadJsonType type;
	const char *key; // the member's name when the parent is an object, else NULL
	const char *str; // PAD_JSON_STRING: the decoded text, NUL-terminated
	size_t str_len;
	double num;
	bool boolean;
	int first; // first child of an array or object, -1 for none
	int next; // next sibling, -1 for none
	int count; // number of children
} PadJsonNode;

#define PAD_JSON_NODES_MAX 128
#define PAD_JSON_DEPTH_MAX 8

typedef struct
{
	PadJsonNode nodes[PAD_JSON_NODES_MAX];
	int node_count;
	// Decoded strings and keys: never longer than the line they come from, plus their NULs
	char text[PAD_LINE_MAX * 2 + 16];
	size_t text_used;
} PadJsonDoc;

/**
 * Parses one JSON value (the whole of src, white space around it allowed).
 * @param error set to a plain English reason on failure
 */
bool pad_json_parse(PadJsonDoc *doc, const char *src, size_t len, const char **error);
const PadJsonNode *pad_json_root(const PadJsonDoc *doc);
/** The member of an object by name (the last one when a name comes twice, as in Python), or NULL */
const PadJsonNode *pad_json_member(const PadJsonDoc *doc, const PadJsonNode *object, const char *key);
const PadJsonNode *pad_json_first(const PadJsonDoc *doc, const PadJsonNode *node);
const PadJsonNode *pad_json_next(const PadJsonDoc *doc, const PadJsonNode *node);

// ---- JSON out ------------------------------------------------------------------------------

#define PAD_OUT_MAX 2048

/** One output line, built member by member: {"event":"...",...} */
typedef struct
{
	char buf[PAD_OUT_MAX];
	size_t len;
	bool overflow;
} PadOut;

void pad_out_begin(PadOut *out, const char *event);
/** A string member; anything that is not valid UTF-8 becomes U+FFFD, so the line stays valid JSON */
void pad_out_str(PadOut *out, const char *key, const char *value);
void pad_out_strn(PadOut *out, const char *key, const char *value, size_t len);
void pad_out_int(PadOut *out, const char *key, long long value);
void pad_out_bool(PadOut *out, const char *key, bool value);
void pad_out_bytes(PadOut *out, const char *key, const uint8_t *bytes, size_t len); // [1,2,3]
void pad_out_str_list(PadOut *out, const char *key, const char *const *values, size_t count); // ["a","b"]
/** Closes the object. The line, without its newline; a line that would not fit is an error line instead. */
const char *pad_out_end(PadOut *out);

/**
 * Whether this program says why nothing may have answered (macOS): a Mac keeps the answers of the
 * local network from a program whose app the user has not allowed there (System Settings › Privacy
 * & Security › Local Network), without an error. Sending works all the same.
 */
bool pad_warns_local_network(void);
/**
 * That warning, {"event":"warning","code":"local_network",...}: after a search (`discover`, "then
 * search again") or a `pair` or `play` that nothing answered ("then try again").
 */
void pad_out_local_network_warning(PadOut *out, bool search);

// ---- Values --------------------------------------------------------------------------------

/** Exactly out_size bytes as 2 * out_size hex digits, either case */
bool pad_hex_decode(const char *hex, size_t hex_len, uint8_t *out, size_t out_size);
/** Lower case hex, NUL-terminated: out has room for 2 * len + 1 */
void pad_hex_encode(const uint8_t *in, size_t len, char *out);
/** What the console's wake-up packet carries: the registration key's text read as a hex number */
bool pad_regist_key_credential(const uint8_t regist_key[CHIAKI_SESSION_AUTH_SIZE], uint64_t *credential);
/** A network adapter's address, "aa:bb:cc:dd:ee:ff" (or with "-", either case) */
bool pad_mac_parse(const char *text, uint8_t mac[6]);
/** "aa:bb:cc:dd:ee:ff": out has room for 18 */
void pad_mac_format(const uint8_t mac[6], char *out);

typedef struct
{
	const char *code; // short_snake_code
	char message[320];
} PadError;

void pad_error_set(PadError *err, const char *code, const char *fmt, ...);

// ---- Command line --------------------------------------------------------------------------

typedef enum
{
	PAD_CMD_NONE,
	PAD_CMD_DISCOVER,
	PAD_CMD_REGISTER,
	PAD_CMD_PAIR, // a game computer
	PAD_CMD_WAKE,
	PAD_CMD_PLAY,
	PAD_CMD_VERSION,
	PAD_CMD_HELP
} PadCommand;

// The game computer's UDP port, unless it was set to another (coplay::kGameComputerPort)
#define PAD_GC_PORT_DEFAULT 9413
// A game computer's id, an app's id, a pair key (coplay/gamecomputer.h)
#define PAD_GC_ID_SIZE 16
#define PAD_GC_KEY_SIZE 32
// --mac given for one wake-up
#define PAD_MACS_MAX 8

typedef struct
{
	PadCommand cmd;
	const char *host;
	bool target_set;
	bool ps5;
	bool gc; // --target gc: a game computer (ps5 is false)
	unsigned int timeout_ms; // discover
	unsigned int retry_seconds; // play: how long a first connection is tried again
	bool dualsense;
	bool verbose;
	bool port_set;
	uint16_t port; // a game computer's port (PAD_GC_PORT_DEFAULT unless --port)
	bool app_id_set; // pair --app-id
	uint8_t app_id[PAD_GC_ID_SIZE];
	const char *macs[PAD_MACS_MAX]; // wake --target gc: each --mac, checked
	size_t mac_count;
} PadArgs;

#define PAD_DISCOVER_TIMEOUT_DEFAULT_MS 2000
#define PAD_RETRY_SECONDS_DEFAULT 20

bool pad_args_parse(int argc, char **argv, PadArgs *args, PadError *err);

// ---- The first line on stdin: the secrets --------------------------------------------------

typedef struct
{
	uint32_t pin;
	uint8_t account_id[CHIAKI_PSN_ACCOUNT_ID_SIZE];
} PadRegisterInput;

typedef struct
{
	uint8_t regist_key[CHIAKI_SESSION_AUTH_SIZE];
	uint64_t credential;
} PadWakeInput;

typedef struct
{
	uint8_t regist_key[CHIAKI_SESSION_AUTH_SIZE];
	uint8_t rp_key[0x10];
	bool have_server_mac;
	uint8_t server_mac[6];
	bool have_rp_key_type;
	uint32_t rp_key_type;
} PadPlayInput;

bool pad_parse_register_input(const char *line, size_t len, PadRegisterInput *in, PadError *err);
bool pad_parse_wake_input(const char *line, size_t len, PadWakeInput *in, PadError *err);
bool pad_parse_play_input(const char *line, size_t len, PadPlayInput *in, PadError *err);

/** pair: the PIN the game computer shows, or {"cmd":"stop"} */
typedef struct
{
	char pin[9]; // 8 digits and the NUL
	bool stop;
} PadPinInput;

/** play --target gc: what pair printed */
typedef struct
{
	bool have_id;
	uint8_t id[PAD_GC_ID_SIZE]; // the game computer's, checked when given
	uint8_t app_id[PAD_GC_ID_SIZE];
	uint8_t pair_key[PAD_GC_KEY_SIZE];
} PadGcPlayInput;

bool pad_parse_pin_input(const char *line, size_t len, PadPinInput *in, PadError *err);
bool pad_parse_gc_play_input(const char *line, size_t len, PadGcPlayInput *in, PadError *err);

// ---- Controller lines ----------------------------------------------------------------------

#define PAD_PS4_TOUCH_MAX_X 1919
#define PAD_PS4_TOUCH_MAX_Y 941
#define PAD_PS5_TOUCH_MAX_X 1919
#define PAD_PS5_TOUCH_MAX_Y 1079
#define PAD_BUTTONS_MASK 0xffffu // the 16 ChiakiControllerButton bits; L2 and R2 are l2 and r2

typedef struct
{
	ChiakiControllerState state;
	// The finger id the line gave for each of the library's touch slots, -1 for none
	int64_t finger[CHIAKI_CONTROLLER_TOUCHES_MAX];
	uint16_t touch_max_x;
	uint16_t touch_max_y;
} PadInputState;

typedef enum
{
	PAD_LINE_STATE, // the state may have changed
	PAD_LINE_STOP, // {"cmd":"stop"}
	PAD_LINE_STANDBY, // {"cmd":"standby"}: the console goes to rest mode
	PAD_LINE_LOGIN_PIN, // {"login_pin":"1234"}
	PAD_LINE_TAKE_OVER // {"cmd":"take_over"}: from the app that plays on a game computer now
} PadLineKind;

typedef struct
{
	PadLineKind kind;
	char login_pin[16];
	size_t login_pin_len;
} PadLineResult;

void pad_input_init(PadInputState *s, bool ps5);
/**
 * Applies one stdin line of a session. Members a line leaves out keep their value; numbers
 * outside their range are clamped. On false nothing has changed and err says why.
 */
bool pad_input_apply_line(PadInputState *s, const char *line, size_t len, PadLineResult *res, PadError *err);

/** Lets a state through only when it differs from the one let through last */
typedef struct
{
	ChiakiControllerState last;
	bool have_last;
} PadFilter;

void pad_filter_init(PadFilter *f);
bool pad_filter_changed(PadFilter *f, const ChiakiControllerState *now);

// ---- What the console sends back -----------------------------------------------------------

const char *pad_quit_code(ChiakiQuitReason reason);
const char *pad_quit_text(ChiakiQuitReason reason);
const char *pad_intensity_name(ChiakiDualSenseEffectIntensity intensity);

/**
 * The DualSense's haptics come as 3 kHz stereo sound; this turns each frame into two strengths
 * 0..255 (left, right), as the app does to rumble a controller with them.
 */
typedef struct
{
	uint8_t left;
	uint8_t right;
	uint64_t last_ms;
	bool sent;
} PadHaptics;

#define PAD_HAPTICS_REPEAT_MS 40

void pad_haptics_init(PadHaptics *h);
/** True when a haptics line is due: the strengths changed, or they are not 0 and PAD_HAPTICS_REPEAT_MS passed */
bool pad_haptics_frame(PadHaptics *h, const uint8_t *buf, size_t size, uint64_t now_ms);

#ifdef __cplusplus
}
#endif

#endif // PAD_PADPROTO_H
