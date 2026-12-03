// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// One's own PS5 or PS4 away from home, through PSN (ctmobile.h, "away from home, through PSN"):
// the console library's hole punching (lib/include/chiaki/remote/holepunch.h) as the desktop app
// uses it, the list of the account's consoles as its updatePsnHostsThread() gets it, and the way
// to the console as its StreamSession::InitiatePsnConnection() and ConnectPsnConnection() open it,
// with the desktop's words when it does not get through (PsnView.qml). The session itself is a
// ct_console as at home (ctconsole.cpp), which takes the account through PSN on the way.

#include "ctmobile.h"
#include "ctconsole_internal.h"

#include <chiaki/base64.h>
#include <chiaki/remote/holepunch.h>
#include <chiaki/session.h>

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>

namespace {

void CopyText(const std::string &text, char *out, size_t size)
{
	if(!out || !size)
		return;
	const size_t n = std::min(text.size(), size - 1);
	std::memcpy(out, text.data(), n);
	out[n] = '\0';
}

std::string Quote(const std::string &s)
{
	std::string out = "\"";
	for(unsigned char c : s)
	{
		if(c == '"' || c == '\\')
		{
			out += '\\';
			out += static_cast<char>(c);
		}
		else if(c < 0x20)
		{
			char b[8];
			std::snprintf(b, sizeof(b), "\\u%04x", c);
			out += b;
		}
		else
			out += static_cast<char>(c);
	}
	return out + "\"";
}

std::string Hex(const uint8_t *d, size_t n)
{
	static const char *digits = "0123456789abcdef";
	std::string s;
	for(size_t i = 0; i < n; i++)
	{
		s += digits[d[i] >> 4];
		s += digits[d[i] & 15];
	}
	return s;
}

bool FromHex(const std::string &s, uint8_t *out, size_t n)
{
	if(s.size() != n * 2)
		return false;
	auto v = [](char c) -> int {
		if(c >= '0' && c <= '9') return c - '0';
		if(c >= 'a' && c <= 'f') return c - 'a' + 10;
		if(c >= 'A' && c <= 'F') return c - 'A' + 10;
		return -1;
	};
	for(size_t i = 0; i < n; i++)
	{
		const int hi = v(s[i * 2]), lo = v(s[i * 2 + 1]);
		if(hi < 0 || lo < 0)
			return false;
		out[i] = static_cast<uint8_t>(hi << 4 | lo);
	}
	return true;
}

const char *kNotSignedIn = "Sign in with PlayStation first: away from home goes through PSN.";
const char *kNoInternet = "PSN could not be reached. Check the internet connection, then try again.";
const char *kNotReached = "PSN could not reach your console. Check that it is on or in rest mode, with Remote Play allowed, and try again.";
const char *kBlocked = "PSN found your console, but the connection to it was blocked on the way. Some networks do that, such as mobile data or a strict router.";

/** Why a step on the way to the console did not work, in the desktop app's words. */
std::string StepFailed(ChiakiErrorCode err)
{
	switch(err)
	{
		case CHIAKI_ERR_CANCELED:
			return "Cancelled.";
		case CHIAKI_ERR_HOST_DOWN:
			return kNotReached;
		case CHIAKI_ERR_HOST_UNREACH:
			return kBlocked;
		case CHIAKI_ERR_NETWORK:
			return kNoInternet;
		case CHIAKI_ERR_HTTP_NONOK:
			return "PSN did not let the connection through. If this stays, sign out of PSN and sign in with PlayStation again.";
		default:
			return std::string("PSN could not set up the connection to your console. Try again in a moment (")
				+ chiaki_error_string(err) + ").";
	}
}

/**
 * The way to the console through PSN, as the desktop's ConnectPsnConnection(): the session on
 * PSN's side, our offer, the console asked to join, the control connection's hole. Then, as the
 * desktop's PSN view tells it, the console is linked (the session takes the account through
 * PSN), and the data connection's hole follows inside the session (CHIAKI_EVENT_HOLEPUNCH).
 */
std::string Connect(ct_console *c, ChiakiHolepunchSession hp, const std::array<uint8_t, 32> &duid, bool ps5,
	const std::shared_ptr<std::atomic<bool>> &cancelled)
{
	// A cancel is taken by the step that sees it; the steps after it look here
	auto stop = [&] { return cancelled->load(); };
	ctconsole::Event(c, "{\"event\":\"psn\",\"step\":\"psn\"}");
	ChiakiErrorCode err = chiaki_holepunch_upnp_discover(hp); // a router that opens ports, looked for meanwhile
	if(err != CHIAKI_ERR_SUCCESS)
		return StepFailed(err);
	if(stop())
		return StepFailed(CHIAKI_ERR_CANCELED);
	err = chiaki_holepunch_session_create(hp);
	if(err != CHIAKI_ERR_SUCCESS)
		return StepFailed(err);
	if(stop())
		return StepFailed(CHIAKI_ERR_CANCELED);
	err = holepunch_session_create_offer(hp);
	if(err != CHIAKI_ERR_SUCCESS)
		return StepFailed(err);
	if(stop())
		return StepFailed(CHIAKI_ERR_CANCELED);
	err = chiaki_holepunch_session_start(hp, duid.data(), ps5 ? CHIAKI_HOLEPUNCH_CONSOLE_TYPE_PS5 : CHIAKI_HOLEPUNCH_CONSOLE_TYPE_PS4);
	if(err != CHIAKI_ERR_SUCCESS)
		return StepFailed(err);
	if(stop())
		return StepFailed(CHIAKI_ERR_CANCELED);
	err = chiaki_holepunch_session_punch_hole(hp, CHIAKI_HOLEPUNCH_PORT_TYPE_CTRL);
	if(err != CHIAKI_ERR_SUCCESS)
		return StepFailed(err);
	if(stop())
		return StepFailed(CHIAKI_ERR_CANCELED);
	ctconsole::Event(c, "{\"event\":\"psn\",\"step\":\"console\"}");
	return "";
}

} // namespace

namespace ctpsn {

std::string QuitText(ChiakiQuitReason reason, bool connected)
{
	if(reason == CHIAKI_QUIT_REASON_PSN_REGIST_FAILED)
		return "Your console did not take this PSN account. Sign in with the account that plays on it, then try again.";
	if(connected || !chiaki_quit_reason_is_error(reason))
		return "";
	switch(reason)
	{
		case CHIAKI_QUIT_REASON_NONE:
		case CHIAKI_QUIT_REASON_SESSION_REQUEST_UNKNOWN:
		case CHIAKI_QUIT_REASON_CTRL_UNKNOWN:
		case CHIAKI_QUIT_REASON_CTRL_CONNECT_FAILED:
		case CHIAKI_QUIT_REASON_STREAM_CONNECTION_UNKNOWN:
			return kBlocked; // the data connection's hole did not open
		default:
			return "";
	}
}

} // namespace ctpsn

extern "C" {

void ct_psn_ca_file(const char *path)
{
	// curl is built to fall back to OpenSSL's defaults (mobile/core/CMakeLists.txt), which read this
	if(path && *path)
		setenv("SSL_CERT_FILE", path, 1);
}

void ct_psn_client_duid(char *out, size_t out_size)
{
	char duid[CHIAKI_DUID_STR_SIZE] = "";
	size_t size = sizeof(duid);
	if(chiaki_holepunch_generate_client_device_uid(duid, &size) != CHIAKI_ERR_SUCCESS)
		duid[0] = '\0';
	CopyText(duid, out, out_size);
}

int ct_psn_consoles(const char *access_token, char *out, size_t out_size, char *error, size_t error_size)
{
	CopyText("[]", out, out_size);
	if(!access_token || !*access_token)
	{
		CopyText(kNotSignedIn, error, error_size);
		return 0;
	}
	ChiakiHolepunchDeviceInfo *devices = nullptr;
	size_t count = 0;
	ChiakiErrorCode err = CHIAKI_ERR_UNKNOWN;
	// Twice, as the desktop app asks (PSN_DEVICES_TRIES)
	for(int i = 0; i < 2; i++)
	{
		err = chiaki_holepunch_list_devices(access_token, CHIAKI_HOLEPUNCH_CONSOLE_TYPE_PS5, &devices, &count, ctconsole::Log());
		if(err == CHIAKI_ERR_SUCCESS)
			break;
		devices = nullptr;
		count = 0;
	}
	if(err != CHIAKI_ERR_SUCCESS)
	{
		CopyText(err == CHIAKI_ERR_HTTP_NONOK ? "PSN did not give the list of your consoles. If this stays, sign in with PlayStation again."
			: kNoInternet, error, error_size);
		return 0;
	}
	std::string j = "[";
	for(size_t i = 0; i < count; i++)
	{
		const ChiakiHolepunchDeviceInfo &d = devices[i];
		if(!d.remoteplay_enabled) // as the desktop app: only those that allow it
			continue;
		if(j.size() > 1)
			j += ",";
		j += "{\"duid\":\"" + Hex(d.device_uid, sizeof(d.device_uid)) + "\"";
		j += ",\"name\":" + Quote(std::string(d.device_name, strnlen(d.device_name, sizeof(d.device_name))));
		j += ",\"ps5\":" + std::string(d.type == CHIAKI_HOLEPUNCH_CONSOLE_TYPE_PS5 ? "true" : "false") + "}";
	}
	j += "]";
	if(devices)
		chiaki_holepunch_free_device_list(&devices);
	if(j.size() + 1 > out_size)
	{
		CopyText("[]", out, out_size);
		CopyText("The list of consoles is too long.", error, error_size);
		return 0;
	}
	CopyText(j, out, out_size);
	CopyText("", error, error_size);
	return 1;
}

} // extern "C"

namespace {

/**
 * A session with one's own console through PSN (ct_console_new_psn); `auto_regist`: it registers the
 * console through PSN and ends (ct_console_register_psn), as the desktop's "Register by itself".
 */
ct_console *MakePsn(const char *access_token, const char *account_id, const char *duid, int ps5, int height, int fps,
	int codec, const ct_callbacks *callbacks, char *error, size_t error_size, bool auto_regist)
{
	if(!access_token || !*access_token)
	{
		CopyText(kNotSignedIn, error, error_size);
		return nullptr;
	}
	ChiakiConnectInfo info = {};
	size_t id_size = sizeof(info.psn_account_id);
	if(!account_id || chiaki_base64_decode(account_id, std::strlen(account_id), info.psn_account_id, &id_size) != CHIAKI_ERR_SUCCESS
		|| id_size != sizeof(info.psn_account_id))
	{
		CopyText("That is no PSN account id (it looks like aBcD1234eFg=). Sign in with PlayStation again.", error, error_size);
		return nullptr;
	}
	std::array<uint8_t, 32> uid{};
	const std::string d = duid ? duid : "";
	if(d.empty() && !ps5)
		uid.fill('A'); // the account's main PS4, as the desktop app reaches it (PSN tells its own id on the way)
	else if(!FromHex(d, uid.data(), uid.size()))
	{
		CopyText("PSN does not know this console. Check that Remote Play is allowed on it.", error, error_size);
		return nullptr;
	}
	ChiakiHolepunchSession hp = chiaki_holepunch_session_init(access_token, ctconsole::Log());
	if(!hp)
	{
		CopyText("Playing through PSN could not start.", error, error_size);
		return nullptr;
	}
	info.ps5 = ps5 != 0;
	info.holepunch_session = hp;
	info.auto_regist = auto_regist;
	// From here the session owns the hole punching (and ends it when it ends)
	ct_console *c = ctconsole::Make(info, "", height, fps, codec, callbacks, error, error_size);
	if(!c)
		return nullptr;
	auto cancelled = std::make_shared<std::atomic<bool>>(false);
	const bool is_ps5 = ps5 != 0;
	ctconsole::SetConnect(c,
		[c, hp, uid, is_ps5, cancelled] { return Connect(c, hp, uid, is_ps5, cancelled); },
		[hp, cancelled] {
			cancelled->store(true);
			chiaki_holepunch_main_thread_cancel(hp, false);
		});
	return c;
}

/** A string member of a small flat JSON object; empty if there is none. */
std::string JsonText(const std::string &json, const std::string &key)
{
	const std::string k = "\"" + key + "\"";
	size_t at = json.find(k);
	if(at == std::string::npos)
		return "";
	at = json.find(':', at + k.size());
	at = at == std::string::npos ? at : json.find('"', at);
	if(at == std::string::npos)
		return "";
	std::string out;
	for(size_t i = at + 1; i < json.size(); i++)
	{
		if(json[i] == '\\' && i + 1 < json.size())
			out += json[++i];
		else if(json[i] == '"')
			break;
		else
			out += json[i];
	}
	return out;
}

} // namespace

extern "C" {

ct_console *ct_console_new_psn(const char *access_token, const char *account_id, const char *duid, int ps5, int height,
	int fps, int codec, const ct_callbacks *callbacks, char *error, size_t error_size)
{
	return MakePsn(access_token, account_id, duid, ps5, height, fps, codec, callbacks, error, error_size, false);
}

int ct_console_register_psn(const char *access_token, const char *account_id, const char *duid, int ps5, const char *name,
	char *out, size_t out_size, char *error, size_t error_size)
{
	CopyText("", out, out_size);
	CopyText("", error, error_size);
	// What the session tells: the registration, or that it ended (its words, when it says why)
	struct Wait
	{
		std::mutex mutex;
		std::condition_variable cv;
		bool done = false, ok = false;
		ChiakiRegisteredHost host = {};
		std::string why;
	} wait;
	ct_callbacks cb{};
	cb.user = &wait;
	cb.console = [](void *user, const char *json) {
		auto *w = static_cast<Wait *>(user);
		const std::string j = json ? json : "";
		if(JsonText(j, "event") != "quit")
			return;
		std::lock_guard<std::mutex> lock(w->mutex);
		w->why = JsonText(j, "reason");
		w->done = true;
		w->cv.notify_all();
	};
	cb.ended = [](void *user, int) {
		auto *w = static_cast<Wait *>(user);
		std::lock_guard<std::mutex> lock(w->mutex);
		w->done = true;
		w->cv.notify_all();
	};
	// The smallest picture: none is asked for, the session ends once the console registered it
	ct_console *c = MakePsn(access_token, account_id, duid, ps5, 360, 30, CT_CODEC_H264, &cb, error, error_size, true);
	if(!c)
		return 0;
	ctconsole::SetRegist(c, [&wait](const ChiakiRegisteredHost &host) {
		std::lock_guard<std::mutex> lock(wait.mutex);
		wait.host = host;
		wait.ok = true;
		wait.done = true;
		wait.cv.notify_all();
	});
	char why[256] = "";
	if(!ct_console_connect(c, why, sizeof(why)))
	{
		ct_console_free(c);
		CopyText(why[0] ? why : "Registering through PSN could not start.", error, error_size);
		return 0;
	}
	{
		std::unique_lock<std::mutex> lock(wait.mutex);
		wait.cv.wait_for(lock, std::chrono::seconds(40), [&wait] { return wait.done; });
	}
	// Joins the session's threads: nothing of it touches `wait` after this
	ct_console_free(c);
	if(!wait.ok)
	{
		CopyText(!wait.why.empty() && wait.why != "Unknown" ? wait.why
			: "Your console did not take this PSN account. Sign in with the account that plays on it, then try again.", error, error_size);
		return 0;
	}
	// PSN reaches a PS4 as the account's main PS4: the one registered has to be this one (the desktop's check)
	const std::string nickname(wait.host.server_nickname, strnlen(wait.host.server_nickname, sizeof(wait.host.server_nickname)));
	if(!ps5 && name && *name && nickname != name)
	{
		CopyText(std::string(name) + " isn’t your main PS4. Registering by itself works only with the main PS4 of your PSN account. "
			"Register it by hand, with the number the console shows.", error, error_size);
		return 0;
	}
	CopyText(ctconsole::RegistrationJson(wait.host, ps5 != 0), out, out_size);
	return 1;
}

} // extern "C"
