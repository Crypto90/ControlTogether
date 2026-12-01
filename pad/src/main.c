// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// controltogether-pad: a PS5 or PS4 over Remote Play, or a ControlTogether game computer, with
// the controller only, for a program that starts it and talks to it through stdin and stdout,
// such as CryptoPad. The interface is docs/pad-helper.md. JSON lines go to stdout and nothing
// else does; people read stderr. The game computer's side is padgc.cpp.

#include "padgc.h"
#include "padproto.h"

#include <chiaki/common.h>
#include <chiaki/discovery.h>
#include <chiaki/log.h>
#include <chiaki/regist.h>
#include <chiaki/session.h>
#include <chiaki/thread.h>
#include <chiaki/time.h>

#include <openssl/crypto.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <netdb.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#ifndef PSRPT_PAD_VERSION
#define PSRPT_PAD_VERSION "dev"
#endif

// Exit codes: 0 done, 1 it did not work (an error line says why), 2 the command line or the
// first line on stdin was wrong
#define EXIT_FAILED PAD_EXIT_FAILED
#define EXIT_USAGE PAD_EXIT_USAGE

// ---- Output --------------------------------------------------------------------------------

static FILE *json_out;
static ChiakiMutex out_mutex;
static ChiakiLog pad_log;
static ChiakiMutex log_mutex;
static char last_error[256];

static void emit(PadOut *out)
{
	const char *line = pad_out_end(out);
	chiaki_mutex_lock(&out_mutex);
	fputs(line, json_out);
	fputc('\n', json_out);
	fflush(json_out);
	chiaki_mutex_unlock(&out_mutex);
}

static void emit_simple(const char *event)
{
	PadOut out;
	pad_out_begin(&out, event);
	emit(&out);
}

/** An error line; with_detail adds the last error the library logged (never a secret) */
static int fail(int code, const char *error_code, const char *message, bool with_detail)
{
	PadOut out;
	pad_out_begin(&out, "error");
	pad_out_str(&out, "code", error_code);
	pad_out_str(&out, "message", message);
	if(with_detail)
	{
		chiaki_mutex_lock(&log_mutex);
		if(last_error[0])
			pad_out_str(&out, "detail", last_error);
		chiaki_mutex_unlock(&log_mutex);
	}
	emit(&out);
	return code;
}

static int fail_error(int code, const PadError *err)
{
	return fail(code, err->code, err->message, false);
}

static void log_cb(ChiakiLogLevel level, const char *msg, void *user)
{
	(void)user;
	fprintf(stderr, "[%c] %s\n", chiaki_log_level_char(level), msg);
	if(level == CHIAKI_LOG_ERROR)
	{
		chiaki_mutex_lock(&log_mutex);
		snprintf(last_error, sizeof(last_error), "%s", msg);
		chiaki_mutex_unlock(&log_mutex);
	}
}

/**
 * JSON goes through a copy of stdout of its own, and the process's stdout is pointed at stderr:
 * whatever else prints (the library's default log does) can never break a line of JSON.
 */
static void setup_streams(void)
{
	json_out = NULL;
#ifdef _WIN32
	_setmode(_fileno(stdin), _O_BINARY);
	int fd = _dup(_fileno(stdout));
	if(fd >= 0)
	{
		_setmode(fd, _O_BINARY);
		json_out = _fdopen(fd, "wb");
		if(json_out)
			_dup2(_fileno(stderr), _fileno(stdout));
	}
#else
	// A program that stops reading is gone: writing to it must not end this one before it can
	// close the session (its stdin ends too)
	signal(SIGPIPE, SIG_IGN);
	int fd = dup(STDOUT_FILENO);
	if(fd >= 0)
	{
		json_out = fdopen(fd, "w");
		if(json_out)
			dup2(STDERR_FILENO, STDOUT_FILENO);
	}
#endif
	if(!json_out)
		json_out = stdout;
}

/** Ends the process without waiting for stdin's reader, which may sit in a read */
static void finish(int code)
{
	fflush(json_out);
	fflush(stderr);
	_Exit(code);
}

// ---- stdin ---------------------------------------------------------------------------------

#define LINE_EOF PAD_LINE_EOF
#define LINE_TOO_LONG PAD_LINE_TOO_LONG
#define LINE_BUF_SIZE (PAD_LINE_MAX + 3) // the line, "\r\n" and the NUL

/** One line without its "\n" or "\r\n" */
static long read_line(char *buf, size_t size)
{
	if(!fgets(buf, (int)size, stdin))
		return LINE_EOF;
	size_t n = strlen(buf);
	bool complete = n > 0 && buf[n - 1] == '\n';
	if(!complete && !feof(stdin))
	{
		int c;
		while((c = fgetc(stdin)) != EOF && c != '\n')
			;
		return LINE_TOO_LONG;
	}
	if(complete)
		n--;
	if(n > 0 && buf[n - 1] == '\r')
		n--;
	buf[n] = '\0';
	return (long)n;
}

static bool blank(const char *s, long n)
{
	for(long i = 0; i < n; i++)
	{
		if(s[i] != ' ' && s[i] != '\t')
			return false;
	}
	return true;
}

/** The first line on stdin, where the secrets are (never on the command line, where others can read them) */
static bool read_first_line(char *buf, long *len, PadError *err)
{
	long n;
	do
		n = read_line(buf, LINE_BUF_SIZE);
	while(n >= 0 && blank(buf, n));
	if(n == LINE_EOF)
	{
		pad_error_set(err, "bad_input", "stdin ended before its first line, a JSON object with the keys.");
		return false;
	}
	if(n == LINE_TOO_LONG)
	{
		pad_error_set(err, "bad_input", "The first line on stdin is longer than 4096 bytes.");
		return false;
	}
	*len = n;
	return true;
}

static void wipe(void *p, size_t n)
{
	volatile unsigned char *v = p;
	while(n--)
		*v++ = 0;
}

// What the game computer's commands (padgc.cpp) write and read through
static bool verbose_log;

static void io_emit(PadOut *out, void *user)
{
	(void)user;
	emit(out);
}

static long io_read_line(char *buf, size_t size, void *user)
{
	(void)user;
	return read_line(buf, size);
}

static void io_log(char level, const char *text, void *user)
{
	(void)user;
	if(level == 'V' && !verbose_log)
		return;
	fprintf(stderr, "[%c] %s\n", level, text);
}

static const PadIo pad_io = { io_emit, io_read_line, io_log, NULL };

// ---- discover ------------------------------------------------------------------------------

#define DISCOVER_SEEN_MAX 64
#define DISCOVER_RESEND_MS 500

typedef struct
{
	ChiakiMutex mutex;
	ChiakiCond cond;
	char seen[DISCOVER_SEEN_MAX][96];
	size_t seen_count;
	bool answered;
} DiscoverCtx;

/** A game computer answered (padgc.cpp's search, on its own thread) */
static void discover_gc_answered(void *user)
{
	DiscoverCtx *ctx = user;
	chiaki_mutex_lock(&ctx->mutex);
	ctx->answered = true;
	chiaki_cond_signal(&ctx->cond);
	chiaki_mutex_unlock(&ctx->mutex);
}

static const char *host_state_name(ChiakiDiscoveryHostState state)
{
	switch(state)
	{
		case CHIAKI_DISCOVERY_HOST_STATE_READY: return "ready";
		case CHIAKI_DISCOVERY_HOST_STATE_STANDBY: return "standby";
		default: return "unknown";
	}
}

static void discover_cb(ChiakiDiscoveryHost *host, void *user)
{
	DiscoverCtx *ctx = user;
	const char *addr = host->host_addr ? host->host_addr : "";
	char key[96];
	snprintf(key, sizeof(key), "%s|%s", addr, host->host_id ? host->host_id : "");

	chiaki_mutex_lock(&ctx->mutex);
	bool seen = false;
	for(size_t i = 0; i < ctx->seen_count; i++)
	{
		if(strcmp(ctx->seen[i], key) == 0)
			seen = true;
	}
	if(!seen && ctx->seen_count < DISCOVER_SEEN_MAX)
		snprintf(ctx->seen[ctx->seen_count++], sizeof(ctx->seen[0]), "%s", key);
	ctx->answered = true;
	chiaki_cond_signal(&ctx->cond);
	chiaki_mutex_unlock(&ctx->mutex);
	if(seen)
		return;

	PadOut out;
	pad_out_begin(&out, "console");
	pad_out_str(&out, "host", addr);
	pad_out_str(&out, "name", host->host_name ? host->host_name : "");
	pad_out_str(&out, "target", chiaki_discovery_host_is_ps5(host) ? "ps5" : "ps4");
	pad_out_str(&out, "state", host_state_name(host->state));
	pad_out_str(&out, "id", host->host_id ? host->host_id : "");
	if(host->system_version)
		pad_out_str(&out, "system_version", host->system_version);
	if(host->running_app_name)
		pad_out_str(&out, "app_name", host->running_app_name);
	if(host->running_app_titleid)
		pad_out_str(&out, "app_id", host->running_app_titleid);
	emit(&out);
}

static bool resolve(const char *host, int socktype, struct sockaddr_storage *addr, socklen_t *addr_len)
{
	struct addrinfo hints;
	memset(&hints, 0, sizeof(hints));
	hints.ai_socktype = socktype;
	hints.ai_family = strchr(host, ':') ? AF_INET6 : AF_INET;
	struct addrinfo *ais = NULL;
	if(getaddrinfo(host, NULL, &hints, &ais) != 0 || !ais)
		return false;
	bool ok = false;
	for(struct addrinfo *ai = ais; ai; ai = ai->ai_next)
	{
		if((ai->ai_family != AF_INET && ai->ai_family != AF_INET6) || ai->ai_addrlen > sizeof(*addr))
			continue;
		memcpy(addr, ai->ai_addr, ai->ai_addrlen);
		*addr_len = (socklen_t)ai->ai_addrlen;
		ok = true;
		break;
	}
	freeaddrinfo(ais);
	return ok;
}

static void set_port(struct sockaddr_storage *addr, uint16_t port)
{
	if(addr->ss_family == AF_INET)
		((struct sockaddr_in *)addr)->sin_port = htons(port);
	else
		((struct sockaddr_in6 *)addr)->sin6_port = htons(port);
}

static int cmd_discover(const PadArgs *args)
{
	// Without --host: everybody in this network (the limited broadcast address)
	const char *target = args->host ? args->host : "255.255.255.255";
	struct sockaddr_storage addr;
	socklen_t addr_len = 0;
	if(!resolve(target, SOCK_DGRAM, &addr, &addr_len))
		return fail(EXIT_FAILED, "bad_host", "Could not find the address given with --host.", false);

	DiscoverCtx ctx;
	memset(&ctx, 0, sizeof(ctx));
	chiaki_mutex_init(&ctx.mutex, false);
	chiaki_cond_init(&ctx.cond);

	ChiakiDiscovery discovery;
	if(chiaki_discovery_init(&discovery, &pad_log, (sa_family_t)addr.ss_family) != CHIAKI_ERR_SUCCESS)
		return fail(EXIT_FAILED, "network", "Could not open a network socket to look for consoles.", true);
	ChiakiDiscoveryThread thread;
	if(chiaki_discovery_thread_start(&thread, &discovery, discover_cb, &ctx) != CHIAKI_ERR_SUCCESS)
	{
		chiaki_discovery_fini(&discovery);
		return fail(EXIT_FAILED, "internal", "Could not start looking for consoles.", true);
	}
	// And ControlTogether's game computers, on their own port, at the same time
	PadGcSearch *gc_search = pad_gc_search_start(args->host, args->port, &pad_io, discover_gc_answered, &ctx);

	// Asked again every half second: a console may miss one packet, and one in rest mode
	// answers slowly. An answer only wakes this loop (for --host); it never sends sooner.
	uint64_t deadline = chiaki_time_now_monotonic_ms() + args->timeout_ms;
	uint64_t next_send = 0;
	bool sent = false;
	while(true)
	{
		uint64_t now = chiaki_time_now_monotonic_ms();
		if(now >= next_send)
		{
			ChiakiDiscoveryPacket packet;
			memset(&packet, 0, sizeof(packet));
			packet.cmd = CHIAKI_DISCOVERY_CMD_SRCH;
			packet.protocol_version = (char *)CHIAKI_DISCOVERY_PROTOCOL_VERSION_PS4;
			set_port(&addr, CHIAKI_DISCOVERY_PORT_PS4);
			if(chiaki_discovery_send(&discovery, &packet, (struct sockaddr *)&addr, addr_len) == CHIAKI_ERR_SUCCESS)
				sent = true;
			packet.protocol_version = (char *)CHIAKI_DISCOVERY_PROTOCOL_VERSION_PS5;
			set_port(&addr, CHIAKI_DISCOVERY_PORT_PS5);
			if(chiaki_discovery_send(&discovery, &packet, (struct sockaddr *)&addr, addr_len) == CHIAKI_ERR_SUCCESS)
				sent = true;
			if(!sent)
				break;
			next_send = now + DISCOVER_RESEND_MS;
		}
		if(now >= deadline)
			break;
		uint64_t until = next_send < deadline ? next_send : deadline;
		chiaki_mutex_lock(&ctx.mutex);
		// One console asked by its address: done as soon as it answered
		bool done = args->host && ctx.answered;
		if(!done)
			chiaki_cond_timedwait(&ctx.cond, &ctx.mutex, until - now);
		done = args->host && ctx.answered;
		chiaki_mutex_unlock(&ctx.mutex);
		if(done)
			break;
	}

	pad_gc_search_stop(gc_search);
	chiaki_discovery_thread_stop(&thread);
	chiaki_discovery_fini(&discovery);
	if(!sent)
		return fail(EXIT_FAILED, "network", "Could not send to the network. Check that this computer is connected, and allowed to use the local network.", true);
	// Not a single answer: on a Mac, most likely its question about the local network (the answers
	// are kept from a program it does not allow, without an error)
	if(!ctx.answered && pad_warns_local_network())
	{
		PadOut out;
		pad_out_local_network_warning(&out, true);
		emit(&out);
	}
	emit_simple("done");
	return 0;
}

// ---- register ------------------------------------------------------------------------------

typedef struct
{
	ChiakiMutex mutex;
	ChiakiCond cond;
	bool done;
	bool ok;
	ChiakiRegisteredHost host;
} RegistCtx;

static void regist_cb(ChiakiRegistEvent *event, void *user)
{
	RegistCtx *ctx = user;
	chiaki_mutex_lock(&ctx->mutex);
	if(event->type == CHIAKI_REGIST_EVENT_TYPE_FINISHED_SUCCESS && event->registered_host)
	{
		ctx->host = *event->registered_host;
		ctx->ok = true;
	}
	ctx->done = true;
	chiaki_cond_signal(&ctx->cond);
	chiaki_mutex_unlock(&ctx->mutex);
}

#define REGIST_TIMEOUT_MS 60000

static int cmd_register(const PadArgs *args)
{
	char line[LINE_BUF_SIZE];
	long len;
	PadError err;
	PadRegisterInput in;
	if(!read_first_line(line, &len, &err))
		return fail_error(EXIT_USAGE, &err);
	bool parsed = pad_parse_register_input(line, (size_t)len, &in, &err);
	wipe(line, sizeof(line));
	if(!parsed)
		return fail_error(EXIT_USAGE, &err);

	ChiakiRegistInfo info;
	memset(&info, 0, sizeof(info));
	// PS4: system software 8.0 or newer, as every PS4 has had since 2020
	info.target = args->ps5 ? CHIAKI_TARGET_PS5_1 : CHIAKI_TARGET_PS4_10;
	info.host = args->host;
	info.broadcast = false;
	info.psn_online_id = NULL;
	memcpy(info.psn_account_id, in.account_id, sizeof(info.psn_account_id));
	info.pin = in.pin;
	info.console_pin = 0;
	info.holepunch_info = NULL;
	info.rudp = NULL;
	wipe(&in, sizeof(in));

	RegistCtx ctx;
	memset(&ctx, 0, sizeof(ctx));
	chiaki_mutex_init(&ctx.mutex, false);
	chiaki_cond_init(&ctx.cond);
	ChiakiRegist regist;
	ChiakiErrorCode r = chiaki_regist_start(&regist, &pad_log, &info, regist_cb, &ctx);
	wipe(&info, sizeof(info));
	if(r != CHIAKI_ERR_SUCCESS)
		return fail(EXIT_FAILED, "internal", "Could not start the registration.", true);

	uint64_t deadline = chiaki_time_now_monotonic_ms() + REGIST_TIMEOUT_MS;
	chiaki_mutex_lock(&ctx.mutex);
	while(!ctx.done)
	{
		uint64_t now = chiaki_time_now_monotonic_ms();
		if(now >= deadline)
		{
			// Ends with a "canceled" event
			chiaki_mutex_unlock(&ctx.mutex);
			chiaki_regist_stop(&regist);
			chiaki_mutex_lock(&ctx.mutex);
			deadline = UINT64_MAX;
			continue;
		}
		chiaki_cond_timedwait(&ctx.cond, &ctx.mutex, deadline - now);
	}
	chiaki_mutex_unlock(&ctx.mutex);
	chiaki_regist_fini(&regist);

	if(!ctx.ok)
		return fail(EXIT_FAILED, "register_failed",
			"The console did not register this computer. Keep its Link Device (PS5) or Add Device (PS4) screen open, "
			"check the PIN and that account_id is that of the PSN account signed in on the console, then try again.", true);

	char mac[2 * sizeof(ctx.host.server_mac) + 1];
	char regist_key[2 * sizeof(ctx.host.rp_regist_key) + 1];
	char rp_key[2 * sizeof(ctx.host.rp_key) + 1];
	pad_hex_encode(ctx.host.server_mac, sizeof(ctx.host.server_mac), mac);
	pad_hex_encode((const uint8_t *)ctx.host.rp_regist_key, sizeof(ctx.host.rp_regist_key), regist_key);
	pad_hex_encode(ctx.host.rp_key, sizeof(ctx.host.rp_key), rp_key);
	size_t nick_len = 0;
	while(nick_len < sizeof(ctx.host.server_nickname) && ctx.host.server_nickname[nick_len])
		nick_len++;

	PadOut out;
	pad_out_begin(&out, "registered");
	pad_out_str(&out, "host", args->host);
	pad_out_str(&out, "target", args->ps5 ? "ps5" : "ps4");
	pad_out_strn(&out, "nickname", ctx.host.server_nickname, nick_len);
	pad_out_str(&out, "server_mac", mac);
	pad_out_str(&out, "regist_key", regist_key);
	pad_out_str(&out, "rp_key", rp_key);
	pad_out_int(&out, "rp_key_type", ctx.host.rp_key_type);
	emit(&out);
	wipe(&out, sizeof(out));
	wipe(&ctx.host, sizeof(ctx.host));
	return 0;
}

// ---- wake ----------------------------------------------------------------------------------

static int cmd_wake(const PadArgs *args)
{
	char line[LINE_BUF_SIZE];
	long len;
	PadError err;
	PadWakeInput in;
	if(!read_first_line(line, &len, &err))
		return fail_error(EXIT_USAGE, &err);
	bool parsed = pad_parse_wake_input(line, (size_t)len, &in, &err);
	wipe(line, sizeof(line));
	if(!parsed)
		return fail_error(EXIT_USAGE, &err);
	ChiakiErrorCode r = chiaki_discovery_wakeup(&pad_log, NULL, args->host, in.credential, args->ps5);
	wipe(&in, sizeof(in));
	if(r != CHIAKI_ERR_SUCCESS)
		return fail(EXIT_FAILED, "wake_failed", "Could not send the wake-up packet to the console. Check its address and the network.", true);
	emit_simple("woken");
	return 0;
}

// ---- play ----------------------------------------------------------------------------------

#define PLAY_RETRY_PAUSE_MS 1000
#define WARNING_INTERVAL_MS 1000

typedef struct
{
	ChiakiSession session;
	bool ps5;
	// Every call into the session from stdin's thread holds this, and only while session_alive
	ChiakiMutex call_mutex;
	bool session_alive;
	// What the session and stdin say happened; never held while calling into the session
	ChiakiMutex state_mutex;
	ChiakiCond state_cond;
	bool quit;
	ChiakiQuitReason quit_reason;
	char quit_detail[256];
	bool connected;
	bool stop_requested;
	PadHaptics haptics;
} PlayCtx;

static void play_event_cb(ChiakiEvent *event, void *user)
{
	PlayCtx *ctx = user;
	PadOut out;
	switch(event->type)
	{
		case CHIAKI_EVENT_CONNECTED:
			chiaki_mutex_lock(&ctx->state_mutex);
			ctx->connected = true;
			chiaki_mutex_unlock(&ctx->state_mutex);
			emit_simple("connected");
			break;
		case CHIAKI_EVENT_QUIT:
			chiaki_mutex_lock(&ctx->state_mutex);
			ctx->quit = true;
			ctx->quit_reason = event->quit.reason;
			snprintf(ctx->quit_detail, sizeof(ctx->quit_detail), "%s", event->quit.reason_str ? event->quit.reason_str : "");
			chiaki_cond_broadcast(&ctx->state_cond);
			chiaki_mutex_unlock(&ctx->state_mutex);
			break;
		case CHIAKI_EVENT_RUMBLE:
			pad_out_begin(&out, "rumble");
			pad_out_int(&out, "left", event->rumble.left);
			pad_out_int(&out, "right", event->rumble.right);
			emit(&out);
			break;
		case CHIAKI_EVENT_TRIGGER_EFFECTS:
			pad_out_begin(&out, "triggers");
			pad_out_int(&out, "left_type", event->trigger_effects.type_left);
			pad_out_bytes(&out, "left", event->trigger_effects.left, sizeof(event->trigger_effects.left));
			pad_out_int(&out, "right_type", event->trigger_effects.type_right);
			pad_out_bytes(&out, "right", event->trigger_effects.right, sizeof(event->trigger_effects.right));
			emit(&out);
			break;
		case CHIAKI_EVENT_LED_COLOR:
			pad_out_begin(&out, "led");
			pad_out_int(&out, "r", event->led_state[0]);
			pad_out_int(&out, "g", event->led_state[1]);
			pad_out_int(&out, "b", event->led_state[2]);
			emit(&out);
			break;
		case CHIAKI_EVENT_PLAYER_INDEX:
			pad_out_begin(&out, "player_index");
			pad_out_int(&out, "index", event->player_index);
			emit(&out);
			break;
		case CHIAKI_EVENT_HAPTIC_INTENSITY:
			pad_out_begin(&out, "haptic_intensity");
			pad_out_str(&out, "level", pad_intensity_name(event->intensity));
			emit(&out);
			break;
		case CHIAKI_EVENT_TRIGGER_INTENSITY:
			pad_out_begin(&out, "trigger_intensity");
			pad_out_str(&out, "level", pad_intensity_name(event->intensity));
			emit(&out);
			break;
		case CHIAKI_EVENT_NICKNAME_RECEIVED:
		{
			size_t n = 0;
			while(n < sizeof(event->server_nickname) && event->server_nickname[n])
				n++;
			pad_out_begin(&out, "nickname");
			pad_out_strn(&out, "nickname", event->server_nickname, n);
			emit(&out);
			break;
		}
		case CHIAKI_EVENT_LOGIN_PIN_REQUEST:
			pad_out_begin(&out, "login_pin_request");
			pad_out_bool(&out, "incorrect", event->login_pin_request.pin_incorrect);
			emit(&out);
			break;
		default:
			break;
	}
}

static void play_haptics_cb(uint8_t *buf, size_t buf_size, void *user)
{
	PlayCtx *ctx = user;
	// Only the session's haptics thread comes here
	if(!pad_haptics_frame(&ctx->haptics, buf, buf_size, chiaki_time_now_monotonic_ms()))
		return;
	PadOut out;
	pad_out_begin(&out, "haptics");
	pad_out_int(&out, "left", ctx->haptics.left);
	pad_out_int(&out, "right", ctx->haptics.right);
	emit(&out);
}

static void play_request_stop(PlayCtx *ctx)
{
	chiaki_mutex_lock(&ctx->state_mutex);
	ctx->stop_requested = true;
	chiaki_cond_broadcast(&ctx->state_cond);
	chiaki_mutex_unlock(&ctx->state_mutex);
	chiaki_mutex_lock(&ctx->call_mutex);
	if(ctx->session_alive)
		chiaki_session_stop(&ctx->session);
	chiaki_mutex_unlock(&ctx->call_mutex);
}

static void play_warning(const PadError *err, uint64_t *last_ms, unsigned int *skipped)
{
	// At most one a second on stdout: a program that sends 250 broken lines a second would
	// otherwise get 250 warnings back
	uint64_t now = chiaki_time_now_monotonic_ms();
	if(*last_ms && now - *last_ms < WARNING_INTERVAL_MS)
	{
		(*skipped)++;
		return;
	}
	if(*skipped)
		fprintf(stderr, "[W] %u more lines on stdin were skipped\n", *skipped);
	*skipped = 0;
	*last_ms = now;
	PadOut out;
	pad_out_begin(&out, "warning");
	pad_out_str(&out, "code", err->code);
	pad_out_str(&out, "message", err->message);
	emit(&out);
}

static void *play_reader(void *user)
{
	PlayCtx *ctx = user;
	PadInputState input;
	PadFilter filter;
	pad_input_init(&input, ctx->ps5);
	pad_filter_init(&filter);
	static char line[LINE_BUF_SIZE];
	uint64_t warned_ms = 0;
	unsigned int skipped = 0;
	while(true)
	{
		long n = read_line(line, sizeof(line));
		if(n == LINE_EOF)
			break;
		PadError err;
		if(n == LINE_TOO_LONG)
		{
			pad_error_set(&err, "bad_input", "A line on stdin was longer than 4096 bytes and was skipped.");
			play_warning(&err, &warned_ms, &skipped);
			continue;
		}
		if(blank(line, n))
			continue;
		PadLineResult res;
		if(!pad_input_apply_line(&input, line, (size_t)n, &res, &err))
		{
			play_warning(&err, &warned_ms, &skipped);
			continue;
		}
		if(res.kind == PAD_LINE_STOP)
			break;
		if(res.kind == PAD_LINE_TAKE_OVER)
		{
			pad_error_set(&err, "unsupported", "\"take_over\" is for a game computer: the line was skipped.");
			play_warning(&err, &warned_ms, &skipped);
			continue;
		}
		chiaki_mutex_lock(&ctx->call_mutex);
		if(ctx->session_alive)
		{
			switch(res.kind)
			{
				case PAD_LINE_STANDBY:
					chiaki_session_goto_bed(&ctx->session);
					break;
				case PAD_LINE_LOGIN_PIN:
					chiaki_session_set_login_pin(&ctx->session, (const uint8_t *)res.login_pin, res.login_pin_len);
					break;
				default:
					if(pad_filter_changed(&filter, &input.state))
						chiaki_session_set_controller_state(&ctx->session, &input.state);
					break;
			}
		}
		chiaki_mutex_unlock(&ctx->call_mutex);
		wipe(res.login_pin, sizeof(res.login_pin));
	}
	// {"cmd":"stop"}, or stdin ended: the program that started this one is done with it, or gone
	play_request_stop(ctx);
	return NULL;
}

static bool play_should_retry(ChiakiQuitReason reason)
{
	// Not for what another try cannot change (as the app)
	return chiaki_quit_reason_is_error(reason)
		&& reason != CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_VERSION_MISMATCH
		&& reason != CHIAKI_QUIT_REASON_PSN_REGIST_FAILED
		&& reason != CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_IN_USE;
}

static int cmd_play(const PadArgs *args)
{
	static PlayCtx ctx;
	memset(&ctx, 0, sizeof(ctx));
	ctx.ps5 = args->ps5;

	char line[LINE_BUF_SIZE];
	long len;
	PadError err;
	PadPlayInput in;
	if(!read_first_line(line, &len, &err))
		return fail_error(EXIT_USAGE, &err);
	bool parsed = pad_parse_play_input(line, (size_t)len, &in, &err);
	wipe(line, sizeof(line));
	if(!parsed)
		return fail_error(EXIT_USAGE, &err);

	ChiakiConnectInfo ci;
	memset(&ci, 0, sizeof(ci));
	ci.ps5 = args->ps5;
	ci.host = args->host;
	memcpy(ci.regist_key, in.regist_key, sizeof(ci.regist_key));
	memcpy(ci.morning, in.rp_key, sizeof(ci.morning));
	wipe(&in, sizeof(in));
	chiaki_connect_video_profile_preset(&ci.video_profile, CHIAKI_VIDEO_RESOLUTION_PRESET_360p, CHIAKI_VIDEO_FPS_PRESET_30);
	ci.video_profile_auto_downgrade = true;
	ci.enable_keyboard = false;
	ci.enable_dualsense = args->dualsense;
	// Controller only, as the app's "I play on the TV": the library asks the console for the
	// smallest picture and throws away the picture and the sound that arrive
	ci.audio_video_disabled = (ChiakiDisableAudioVideo)(CHIAKI_VIDEO_DISABLED | CHIAKI_AUDIO_DISABLED);
	ci.auto_regist = false;
	ci.holepunch_session = NULL;
	ci.rudp_sock = NULL;
	ci.packet_loss_max = 0.05;
	ci.enable_idr_on_fec_failure = false;

	ChiakiErrorCode r = chiaki_session_init(&ctx.session, &ci, &pad_log);
	wipe(&ci, sizeof(ci));
	if(r == CHIAKI_ERR_PARSE_ADDR)
		return fail(EXIT_FAILED, "bad_host", "Could not find the address given with --host.", false);
	if(r != CHIAKI_ERR_SUCCESS)
		return fail(EXIT_FAILED, "internal", "The session could not be set up.", true);

	chiaki_mutex_init(&ctx.call_mutex, false);
	chiaki_mutex_init(&ctx.state_mutex, false);
	chiaki_cond_init(&ctx.state_cond);
	pad_haptics_init(&ctx.haptics);
	chiaki_session_set_event_cb(&ctx.session, play_event_cb, &ctx);
	if(args->dualsense)
	{
		ChiakiAudioSink haptics;
		memset(&haptics, 0, sizeof(haptics));
		haptics.user = &ctx;
		haptics.frame_cb = play_haptics_cb;
		chiaki_session_set_haptics_sink(&ctx.session, &haptics);
	}
	ctx.session_alive = true;

	ChiakiThread reader;
	if(chiaki_thread_create(&reader, play_reader, &ctx) != CHIAKI_ERR_SUCCESS)
		return fail(EXIT_FAILED, "internal", "Could not start reading stdin.", false);
	chiaki_thread_set_name(&reader, "pad stdin");

	emit_simple("connecting");
	uint64_t started = chiaki_time_now_monotonic_ms();
	ChiakiQuitReason reason = CHIAKI_QUIT_REASON_STOPPED;
	char detail[256] = "";
	unsigned int attempt = 0;
	while(true)
	{
		chiaki_mutex_lock(&ctx.state_mutex);
		bool stop = ctx.stop_requested;
		ctx.quit = false;
		chiaki_mutex_unlock(&ctx.state_mutex);
		if(stop)
		{
			reason = CHIAKI_QUIT_REASON_STOPPED;
			detail[0] = '\0';
			break;
		}
		attempt++;
		chiaki_mutex_lock(&ctx.call_mutex);
		r = chiaki_session_start(&ctx.session);
		chiaki_mutex_unlock(&ctx.call_mutex);
		if(r != CHIAKI_ERR_SUCCESS)
		{
			int code = fail(EXIT_FAILED, "internal", "The session could not be started.", true);
			finish(code);
		}
		// A stop that came between the check above and the start
		chiaki_mutex_lock(&ctx.state_mutex);
		stop = ctx.stop_requested;
		chiaki_mutex_unlock(&ctx.state_mutex);
		if(stop)
		{
			chiaki_mutex_lock(&ctx.call_mutex);
			chiaki_session_stop(&ctx.session);
			chiaki_mutex_unlock(&ctx.call_mutex);
		}

		chiaki_mutex_lock(&ctx.state_mutex);
		while(!ctx.quit)
			chiaki_cond_wait(&ctx.state_cond, &ctx.state_mutex);
		reason = ctx.quit_reason;
		snprintf(detail, sizeof(detail), "%s", ctx.quit_detail);
		bool connected = ctx.connected;
		stop = ctx.stop_requested;
		chiaki_mutex_unlock(&ctx.state_mutex);
		chiaki_session_join(&ctx.session);

		// A console that is still waking up refuses the first tries: as the app, a first
		// connection is tried again for a while
		uint64_t elapsed = chiaki_time_now_monotonic_ms() - started;
		if(connected || stop || !play_should_retry(reason) || elapsed + PLAY_RETRY_PAUSE_MS >= (uint64_t)args->retry_seconds * 1000)
			break;
		CHIAKI_LOGI(&pad_log, "Attempt %u did not connect (%s), trying again", attempt, chiaki_quit_reason_string(reason));
		chiaki_mutex_lock(&ctx.state_mutex);
		if(!ctx.stop_requested)
			chiaki_cond_timedwait(&ctx.state_cond, &ctx.state_mutex, PLAY_RETRY_PAUSE_MS);
		chiaki_mutex_unlock(&ctx.state_mutex);
	}

	chiaki_mutex_lock(&ctx.call_mutex);
	ctx.session_alive = false;
	chiaki_mutex_unlock(&ctx.call_mutex);
	chiaki_session_fini(&ctx.session);
	// The console's own words if it gave any, else what the library logged last
	if(!detail[0] && chiaki_quit_reason_is_error(reason))
	{
		chiaki_mutex_lock(&log_mutex);
		snprintf(detail, sizeof(detail), "%s", last_error);
		chiaki_mutex_unlock(&log_mutex);
	}

	PadOut out;
	pad_out_begin(&out, "quit");
	pad_out_str(&out, "reason", pad_quit_code(reason));
	pad_out_str(&out, "text", pad_quit_text(reason));
	if(detail[0])
		pad_out_str(&out, "detail", detail);
	emit(&out);
	if(!chiaki_quit_reason_is_error(reason))
		finish(0);
	// A session that ended by itself, and not by the console going to rest: also an error
	pad_out_begin(&out, "error");
	pad_out_str(&out, "code", pad_quit_code(reason));
	pad_out_str(&out, "message", pad_quit_text(reason));
	if(detail[0])
		pad_out_str(&out, "detail", detail);
	emit(&out);
	finish(EXIT_FAILED);
	return EXIT_FAILED;
}

// ---- main ----------------------------------------------------------------------------------

static const char usage[] =
	"controltogether-pad " PSRPT_PAD_VERSION ": a PS5 or PS4 over Remote Play, or a ControlTogether game\n"
	"computer, with the controller only. JSON lines on stdout, logs on stderr; keys and PINs come on stdin.\n"
	"\n"
	"  controltogether-pad discover [--host IP] [--port 9413] [--timeout-ms 2000]\n"
	"  controltogether-pad register --host IP --target ps5|ps4      stdin: {\"pin\":\"12345678\",\"account_id\":\"<base64>\"}\n"
	"  controltogether-pad pair --host IP [--port 9413] [--app-id HEX]\n"
	"                                     a game computer: stdin {\"pin\":\"12345678\"} once it shows its PIN\n"
	"  controltogether-pad wake --host IP --target ps5|ps4          stdin: {\"regist_key\":\"<hex>\"}\n"
	"  controltogether-pad wake --host IP --target gc --mac aa:bb:cc:dd:ee:ff [--mac ...]\n"
	"  controltogether-pad play --host IP --target ps5|ps4 [--dualsense] [--retry-seconds 20]\n"
	"                                     stdin: {\"regist_key\":\"<hex>\",\"rp_key\":\"<hex>\"}, then controller states\n"
	"  controltogether-pad play --host IP --target gc [--port 9413] [--retry-seconds 20]\n"
	"                                     stdin: {\"app_id\":\"<hex>\",\"pair_key\":\"<hex>\"}, then controller states\n"
	"  controltogether-pad --version\n"
	"\n"
	"Every command also takes --verbose. The interface: docs/pad-helper.md in\n"
	"https://github.com/Crypto90/ControlTogether (AGPL-3.0, as the source of this program).\n";

int main(int argc, char *argv[])
{
	setup_streams();
	chiaki_mutex_init(&out_mutex, false);
	chiaki_mutex_init(&log_mutex, false);

	PadArgs args;
	PadError err;
	if(!pad_args_parse(argc, argv, &args, &err))
	{
		fputs(usage, stderr);
		finish(fail_error(EXIT_USAGE, &err));
	}
	if(args.cmd == PAD_CMD_HELP)
	{
		fputs(usage, stderr);
		finish(0);
	}
	if(args.cmd == PAD_CMD_VERSION)
	{
		PadOut out;
		pad_out_begin(&out, "version");
		pad_out_str(&out, "version", PSRPT_PAD_VERSION);
		pad_out_int(&out, "protocol", PAD_PROTOCOL_VERSION);
		// Linked in: its source belongs to this program's (LICENSE.txt, the additional permission)
		pad_out_str(&out, "openssl", OpenSSL_version(OPENSSL_VERSION));
		// What it can play on: --target ps5, ps4 and gc (a game computer)
		static const char *const targets[] = { "ps5", "ps4", "gc" };
		pad_out_str_list(&out, "targets", targets, sizeof(targets) / sizeof(targets[0]));
		emit(&out);
		finish(0);
	}

	uint32_t mask = args.verbose ? CHIAKI_LOG_ALL : (CHIAKI_LOG_ALL & ~(CHIAKI_LOG_VERBOSE | CHIAKI_LOG_DEBUG));
	chiaki_log_init(&pad_log, mask, log_cb, NULL);

	ChiakiErrorCode r = chiaki_lib_init();
	if(r != CHIAKI_ERR_SUCCESS)
		finish(fail(EXIT_FAILED, "internal", "The Remote Play library did not start.", false));

	verbose_log = args.verbose;
	int code;
	switch(args.cmd)
	{
		case PAD_CMD_DISCOVER: code = cmd_discover(&args); break;
		case PAD_CMD_REGISTER: code = cmd_register(&args); break;
		case PAD_CMD_PAIR: code = pad_gc_pair(&args, &pad_io); break;
		case PAD_CMD_WAKE: code = args.gc ? pad_gc_wake(&args, &pad_io) : cmd_wake(&args); break;
		case PAD_CMD_PLAY: code = args.gc ? pad_gc_play(&args, &pad_io, PSRPT_PAD_VERSION) : cmd_play(&args); break;
		default: code = EXIT_USAGE; break;
	}
	finish(code);
	return code;
}
