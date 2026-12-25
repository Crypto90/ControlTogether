// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// One's own PS5 or PS4 for the phone, tablet and TV apps (ctmobile.h, "one's own PS5 or PS4"): the
// console library (lib/) as the desktop app uses it, behind the same few C calls and callbacks as
// a session with a friend, so that the apps draw, play and hear a console the way they do a host.

#include "ctmobile.h"
#include "ctinternal.h"
#include "ctconsole_internal.h"
#include "ctclip_internal.h"
#include "ctlive_internal.h"
#include "ctguest_internal.h"
#include "ctsearch.h"

#include <chiaki/audiosender.h>
#include <chiaki/base64.h>
#include <chiaki/controller.h>
#include <chiaki/discovery.h>
#include <chiaki/discoveryservice.h>
#include <chiaki/log.h>
#include <chiaki/regist.h>
#include <chiaki/session.h>

#include <coplay/protocol.h>
#include <coplay/video.h>

#include <opus.h>

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace coplay;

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
		switch(c)
		{
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			default:
				if(c < 0x20)
				{
					char b[8];
					std::snprintf(b, sizeof(b), "\\u%04x", c);
					out += b;
				}
				else
					out += static_cast<char>(c);
		}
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

/** A string member of a small flat JSON object ("key":"value"); empty if there is none. */
std::string JsonText(const std::string &json, const std::string &key)
{
	const std::string k = "\"" + key + "\"";
	size_t at = json.find(k);
	if(at == std::string::npos)
		return "";
	at = json.find(':', at + k.size());
	if(at == std::string::npos)
		return "";
	at = json.find('"', at);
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

int JsonInt(const std::string &json, const std::string &key, int fallback)
{
	const std::string k = "\"" + key + "\"";
	size_t at = json.find(k);
	if(at == std::string::npos)
		return fallback;
	at = json.find(':', at + k.size());
	if(at == std::string::npos)
		return fallback;
	return std::atoi(json.c_str() + at + 1);
}

/** The library's log: errors and warnings to the system's error output, nothing else. */
void LogCb(ChiakiLogLevel level, const char *msg, void *)
{
	if(level == CHIAKI_LOG_ERROR || level == CHIAKI_LOG_WARNING)
		std::fprintf(stderr, "console: %s\n", msg);
}

ChiakiLog *Log()
{
	static ChiakiLog log;
	static std::once_flag once;
	std::call_once(once, [] { chiaki_log_init(&log, CHIAKI_LOG_ERROR | CHIAKI_LOG_WARNING, LogCb, nullptr); });
	return &log;
}

uint64_t SteadyMsNow()
{
	return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count());
}

const char *StateName(ChiakiDiscoveryHostState s)
{
	switch(s)
	{
		case CHIAKI_DISCOVERY_HOST_STATE_READY: return "ready";
		case CHIAKI_DISCOVERY_HOST_STATE_STANDBY: return "standby";
		default: return "unknown";
	}
}

} // namespace

// ------------------------------------------------------------------ finding consoles

struct ct_finder
{
	ChiakiDiscoveryService service;
	void (*found)(void *user, const char *json) = nullptr;
	void *user = nullptr;
	std::mutex mutex;
	std::map<std::string, std::string> seen; // host -> the JSON last told
	std::string send_host;
	// Address by address (ct_finder_new_each) instead of the service: its socket, who hears the answers, who asks
	bool each = false;
	ChiakiDiscovery discovery;
	ChiakiDiscoveryThread answers;
	std::thread asks;
	std::condition_variable stop_cv;
	bool stop = false; // with `mutex`, as `answered`
	std::vector<uint32_t> answered;
	std::atomic<bool> blocked{false};
};

static void FinderHosts(ChiakiDiscoveryHost *hosts, size_t count, void *user)
{
	auto *f = static_cast<ct_finder *>(user);
	for(size_t i = 0; i < count; i++)
	{
		ChiakiDiscoveryHost &h = hosts[i];
		if(!h.host_addr)
			continue;
		const bool ps5 = chiaki_discovery_host_is_ps5(&h);
		std::string j = "{\"host\":" + Quote(h.host_addr);
		j += ",\"name\":" + Quote(h.host_name ? h.host_name : "");
		j += ",\"ps5\":" + std::string(ps5 ? "true" : "false");
		j += ",\"target\":" + std::to_string(static_cast<int>(chiaki_discovery_host_system_version_target(&h)));
		j += ",\"state\":\"" + std::string(StateName(h.state)) + "\"";
		j += ",\"id\":" + Quote(h.host_id ? h.host_id : "");
		j += ",\"firmware\":" + Quote(h.system_version ? h.system_version : "");
		j += ",\"running\":" + Quote(h.running_app_name ? h.running_app_name : "");
		j += ",\"titleId\":" + Quote(h.running_app_titleid ? h.running_app_titleid : "");
		j += "}";
		{
			std::lock_guard<std::mutex> lock(f->mutex);
			std::string &before = f->seen[h.host_addr];
			if(before == j)
				continue;
			before = j;
		}
		if(f->found)
			f->found(f->user, j.c_str());
	}
}

/** One answer to ct_finder_new_each(). */
static void FinderAnswer(ChiakiDiscoveryHost *host, void *user)
{
	auto *f = static_cast<ct_finder *>(user);
	if(host->host_addr)
	{
		std::lock_guard<std::mutex> lock(f->mutex);
		f->answered.push_back(ctinternal::AddressNumber(host->host_addr));
	}
	FinderHosts(host, 1, user);
}

/** Asks one address for a PS4 and a PS5: 0 when it went out, else the errno. */
static int FinderAsk(ct_finder *f, uint32_t address)
{
	int error = 0;
	for(const bool ps5 : { false, true })
	{
		ChiakiDiscoveryPacket packet = {};
		packet.cmd = CHIAKI_DISCOVERY_CMD_SRCH;
		packet.protocol_version = const_cast<char *>(ps5 ? CHIAKI_DISCOVERY_PROTOCOL_VERSION_PS5 : CHIAKI_DISCOVERY_PROTOCOL_VERSION_PS4);
		char buf[512];
		const int len = chiaki_discovery_packet_fmt(buf, sizeof(buf), &packet);
		if(len < 0 || static_cast<size_t>(len) >= sizeof(buf))
			return EINVAL;
		struct sockaddr_in to = {};
		to.sin_family = AF_INET;
		to.sin_addr.s_addr = htonl(address);
		to.sin_port = htons(ps5 ? CHIAKI_DISCOVERY_PORT_PS5 : CHIAKI_DISCOVERY_PORT_PS4);
		if(sendto(f->discovery.socket, buf, static_cast<size_t>(len) + 1, 0, reinterpret_cast<struct sockaddr *>(&to), sizeof(to)) < 0 && !error)
			error = errno;
	}
	return error;
}

/** The thread that asks: `known` as given (addresses and names), then what SearchEach says. */
static void FinderAsks(ct_finder *f, const std::string &known)
{
	std::vector<uint32_t> first;
	for(size_t at = 0; at < known.size();)
	{
		const size_t end = std::min(known.find(',', at), known.size());
		const std::string one = known.substr(at, end - at);
		at = end + 1;
		struct addrinfo hints = {}, *found = nullptr;
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_DGRAM;
		if(one.empty() || getaddrinfo(one.c_str(), nullptr, &hints, &found) != 0)
			continue;
		first.push_back(ntohl(reinterpret_cast<struct sockaddr_in *>(found->ai_addr)->sin_addr.s_addr));
		freeaddrinfo(found);
	}
	ctinternal::SearchEach search(first, ctinternal::AddressesAroundUs, [f](uint32_t address) { return FinderAsk(f, address); });
	std::unique_lock<std::mutex> lock(f->mutex);
	while(!f->stop)
	{
		for(uint32_t a : f->answered)
			search.Answered(a);
		f->answered.clear();
		lock.unlock();
		const uint32_t wait = search.Tick(SteadyMsNow());
		f->blocked = search.Blocked();
		lock.lock();
		f->stop_cv.wait_for(lock, std::chrono::milliseconds(wait), [f] { return f->stop; });
	}
}

extern "C" {

ct_finder *ct_finder_new(const char *address, void (*found)(void *user, const char *json), void *user)
{
	auto *f = new ct_finder;
	f->found = found;
	f->user = user;
	ChiakiDiscoveryServiceOptions options = {};
	options.ping_ms = 500;
	options.ping_initial_ms = 50;
	options.hosts_max = 16;
	options.host_drop_pings = 6;
	options.cb = FinderHosts;
	options.cb_user = f;
	struct sockaddr_in in_addr = {};
	in_addr.sin_family = AF_INET;
	in_addr.sin_addr.s_addr = 0xffffffff; // the whole network
	struct sockaddr_storage addr = {};
	std::memcpy(&addr, &in_addr, sizeof(in_addr));
	options.send_addr = &addr;
	options.send_addr_size = sizeof(in_addr);
	if(address && *address)
	{
		f->send_host = address;
		options.send_host = const_cast<char *>(f->send_host.c_str());
	}
	if(chiaki_discovery_service_init(&f->service, &options, Log()) != CHIAKI_ERR_SUCCESS)
	{
		delete f;
		return nullptr;
	}
	return f;
}

ct_finder *ct_finder_new_each(const char *known, void (*found)(void *user, const char *json), void *user)
{
	auto *f = new ct_finder;
	f->found = found;
	f->user = user;
	f->each = true;
	if(chiaki_discovery_init(&f->discovery, Log(), AF_INET) != CHIAKI_ERR_SUCCESS)
	{
		delete f;
		return nullptr;
	}
	if(chiaki_discovery_thread_start(&f->answers, &f->discovery, FinderAnswer, f) != CHIAKI_ERR_SUCCESS)
	{
		chiaki_discovery_fini(&f->discovery);
		delete f;
		return nullptr;
	}
	f->asks = std::thread(FinderAsks, f, std::string(known ? known : ""));
	return f;
}

int ct_finder_blocked(ct_finder *f)
{
	return f && f->blocked ? 1 : 0;
}

void ct_finder_free(ct_finder *f)
{
	if(!f)
		return;
	if(f->each)
	{
		{
			std::lock_guard<std::mutex> lock(f->mutex);
			f->stop = true;
		}
		f->stop_cv.notify_all();
		f->asks.join();
		chiaki_discovery_thread_stop(&f->answers);
		chiaki_discovery_fini(&f->discovery);
	}
	else
		chiaki_discovery_service_fini(&f->service);
	delete f;
}

// ------------------------------------------------------------------ registering, waking

namespace {

struct RegistWait
{
	std::mutex mutex;
	std::condition_variable cv;
	bool done = false;
	bool ok = false;
	ChiakiRegisteredHost host = {};
};

/** What a registration gave, as the apps keep it ({"key","morning","nickname","mac","target","ps5"}). */
std::string RegistrationJson(const ChiakiRegisteredHost &h, bool ps5)
{
	std::string nickname(h.server_nickname, strnlen(h.server_nickname, sizeof(h.server_nickname)));
	std::string j = "{\"key\":\"" + Hex(reinterpret_cast<const uint8_t *>(h.rp_regist_key), sizeof(h.rp_regist_key)) + "\"";
	j += ",\"morning\":\"" + Hex(h.rp_key, sizeof(h.rp_key)) + "\"";
	j += ",\"nickname\":" + Quote(nickname);
	j += ",\"mac\":\"" + Hex(h.server_mac, sizeof(h.server_mac)) + "\"";
	j += ",\"target\":" + std::to_string(static_cast<int>(h.target));
	j += ",\"ps5\":" + std::string(ps5 ? "true" : "false") + "}";
	return j;
}

void RegistCb(ChiakiRegistEvent *event, void *user)
{
	auto *w = static_cast<RegistWait *>(user);
	std::lock_guard<std::mutex> lock(w->mutex);
	w->done = true;
	w->ok = event->type == CHIAKI_REGIST_EVENT_TYPE_FINISHED_SUCCESS;
	if(w->ok && event->registered_host)
		w->host = *event->registered_host;
	w->cv.notify_all();
}

} // namespace

int ct_console_register(const char *host, int ps5, int target, const char *account_id, const char *pin,
	char *out, size_t out_size, char *error, size_t error_size)
{
	if(!host || !*host || !pin || !account_id)
	{
		CopyText("Something is missing.", error, error_size);
		return 0;
	}
	std::string digits;
	for(const char *p = pin; *p; p++)
		if(*p >= '0' && *p <= '9')
			digits += *p;
	if(digits.size() != 8)
	{
		CopyText("The PIN has eight digits, as the console shows it.", error, error_size);
		return 0;
	}
	ChiakiRegistInfo info = {};
	info.host = host;
	info.broadcast = false;
	info.psn_online_id = nullptr;
	size_t id_size = sizeof(info.psn_account_id);
	if(chiaki_base64_decode(account_id, std::strlen(account_id), info.psn_account_id, &id_size) != CHIAKI_ERR_SUCCESS
		|| id_size != sizeof(info.psn_account_id))
	{
		CopyText("That is no PSN account id (it looks like aBcD1234eFg=).", error, error_size);
		return 0;
	}
	info.pin = static_cast<uint32_t>(std::strtoul(digits.c_str(), nullptr, 10));
	info.console_pin = 0;
	info.target = target > 0 ? static_cast<ChiakiTarget>(target) : (ps5 ? CHIAKI_TARGET_PS5_1 : CHIAKI_TARGET_PS4_10);
	RegistWait wait;
	ChiakiRegist regist;
	if(chiaki_regist_start(&regist, Log(), &info, RegistCb, &wait) != CHIAKI_ERR_SUCCESS)
	{
		CopyText("Registering could not start.", error, error_size);
		return 0;
	}
	{
		std::unique_lock<std::mutex> lock(wait.mutex);
		if(!wait.cv.wait_for(lock, std::chrono::seconds(40), [&] { return wait.done; }))
		{
			lock.unlock();
			chiaki_regist_stop(&regist);
			lock.lock();
			wait.cv.wait_for(lock, std::chrono::seconds(5), [&] { return wait.done; });
		}
	}
	chiaki_regist_fini(&regist);
	if(!wait.ok)
	{
		CopyText("The console did not take it. Check the PIN (it changes) and that this is the account that plays.", error, error_size);
		return 0;
	}
	CopyText(RegistrationJson(wait.host, ps5 != 0), out, out_size);
	return 1;
}

int ct_console_wake(const char *host, int ps5, const char *key)
{
	uint8_t raw[CHIAKI_SESSION_AUTH_SIZE] = {};
	if(!host || !key || !FromHex(key, raw, sizeof(raw)))
		return 0;
	// The registration key is hex digits as text; as a number it wakes the console
	std::string text;
	for(uint8_t c : raw)
	{
		if(!c)
			break;
		text += static_cast<char>(c);
	}
	if(text.empty() || text.size() > 16)
		return 0;
	char *end = nullptr;
	const uint64_t credential = std::strtoull(text.c_str(), &end, 16);
	if(!end || *end)
		return 0;
	return chiaki_discovery_wakeup(Log(), nullptr, host, credential, ps5 != 0) == CHIAKI_ERR_SUCCESS ? 1 : 0;
}

} // extern "C"

// ------------------------------------------------------------------ playing on it

struct ct_console
{
	ChiakiSession session;
	ct_callbacks cb{};
	std::string host;
	bool ps5 = true;
	int codec = 0;
	int width = 0;
	int height = 0;
	std::atomic<bool> started{false};
	std::atomic<bool> ended{false};
	// Through PSN (ctpsn.cpp): the way to the console opened first, in ct_console_start(), which
	// ct_console_cancel() makes give up and ct_console_free() waits for
	std::function<std::string()> connect;
	std::function<void()> cancel;
	bool psn = false;
	std::atomic<bool> connected{false};
	std::mutex start_mutex;
	std::condition_variable start_cv;
	bool starting = false, cancelled = false, tried = false;
	OpusDecoder *opus = nullptr;
	int channels = 2;
	int rate = 48000;
	std::vector<int16_t> pcm;
	ChiakiControllerState pad;
	std::mutex pad_mutex;
	uint32_t frame_seq = 0;
	// Shared with friends from this device (cthost.cpp): everything to the host too
	std::atomic<coplay::Host *> share{nullptr};
	AudioHeader audio_header;
	// Statistics
	std::mutex stats_mutex;
	uint64_t frames = 0, bytes = 0, lost = 0;
	uint64_t stats_at = 0, frames_at = 0, bytes_at = 0;
	// "Weak connection" (coplay/weaknote.h), a look each ct_console_stats_json
	coplay::WeakNote weak;
	// Wake up & play (ct_console_wake_first): its registration's key wakes it before connecting
	bool wake_first = false;
	std::string wake_key;
	// The console's microphone (ct_console_set_mic): as the app wants it, done once the session is up
	std::mutex mic_mutex;
	bool mic_open = false, mic_muted = true;
	bool mic_said = false; // the console was told that a microphone is there
	bool mic_unmuted = false; // what it was told last: on (unmuted) or muted
	OpusEncoder *mic_encoder = nullptr;
	ChiakiAudioSender *mic_sender = nullptr;
	std::vector<int16_t> mic_buf; // stereo, 48 kHz, waiting for a whole frame
	double mic_phase = 0;
	// Registering through PSN (ct_console_register_psn): the registration the console gave
	std::function<void(const ChiakiRegisteredHost &)> on_regist;

	~ct_console()
	{
		if(opus)
			opus_decoder_destroy(opus);
		if(mic_encoder)
			opus_encoder_destroy(mic_encoder);
		chiaki_audio_sender_free(mic_sender);
	}

	void Event(const std::string &json)
	{
		if(cb.console)
			cb.console(cb.user, json.c_str());
	}
};

namespace {

bool VideoSample(uint8_t *buf, size_t size, int32_t frames_lost, bool, void *user)
{
	auto *c = static_cast<ct_console *>(user);
	const VideoCodec codec = static_cast<VideoCodec>(c->codec);
	const FrameKind kind = ClassifyFrame(codec, buf, size);
	{
		std::lock_guard<std::mutex> lock(c->stats_mutex);
		c->bytes += size;
		if(kind != FrameKind::Config)
			c->frames++;
		if(frames_lost > 0)
			c->lost += static_cast<uint64_t>(frames_lost);
	}
	if(coplay::Host *h = c->share.load())
		h->PushVideo(buf, size, frames_lost, false);
	if(kind == FrameKind::Config)
	{
		ctlive::VideoConfig(c, [](void *p) { ct_console_request_keyframe(static_cast<ct_console *>(p)); }, c->codec, c->width, c->height, buf, size);
		if(c->cb.video_config)
			c->cb.video_config(c->cb.user, c->codec, c->width, c->height, buf, size);
		return true;
	}
	ctlive::VideoFrame(c, [](void *p) { ct_console_request_keyframe(static_cast<ct_console *>(p)); }, buf, size, kind == FrameKind::Key);
	if(c->cb.video_frame)
		c->cb.video_frame(c->cb.user, buf, size, kind == FrameKind::Key ? 1 : 0, ++c->frame_seq);
	return true;
}

void AudioHeaderCb(ChiakiAudioHeader *header, void *user)
{
	auto *c = static_cast<ct_console *>(user);
	if(c->opus)
	{
		opus_decoder_destroy(c->opus);
		c->opus = nullptr;
	}
	c->channels = header->channels ? header->channels : 2;
	c->rate = header->rate ? static_cast<int>(header->rate) : 48000;
	c->audio_header.valid = true;
	c->audio_header.channels = header->channels;
	c->audio_header.bits = header->bits;
	c->audio_header.rate = header->rate;
	c->audio_header.frame_size = header->frame_size;
	c->audio_header.unknown = header->unknown;
	if(coplay::Host *h = c->share.load())
		h->SetAudioHeader(c->audio_header);
	int err = 0;
	c->opus = opus_decoder_create(c->rate, c->channels, &err);
	if(err != OPUS_OK)
		c->opus = nullptr;
	c->pcm.assign(static_cast<size_t>(5760 * c->channels), 0);
}

void AudioFrameCb(uint8_t *buf, size_t size, void *user)
{
	auto *c = static_cast<ct_console *>(user);
	if(coplay::Host *h = c->share.load())
		h->PushAudio(buf, size);
	if(!c->opus || !c->cb.audio)
		return;
	const int frames = opus_decode(c->opus, buf, static_cast<opus_int32>(size), c->pcm.data(), 5760, 0);
	if(frames > 0)
		ctlive::Sound(CT_LIVE_GAME, 0, c->pcm.data(), static_cast<size_t>(frames), c->channels, c->rate);
	if(frames > 0)
		c->cb.audio(c->cb.user, CT_STREAM_GAME, c->pcm.data(), static_cast<size_t>(frames), c->channels, c->rate);
}

/** The DualSense's haptics (a PS5's): to the app, and to the friends when shared. */
void HapticsFrameCb(uint8_t *buf, size_t size, void *user)
{
	auto *c = static_cast<ct_console *>(user);
	if(coplay::Host *h = c->share.load())
		h->PushHaptics(buf, size);
	ctinternal::HapticsOut(c->cb, buf, size);
}

int EndOf(ChiakiQuitReason r)
{
	switch(r)
	{
		case CHIAKI_QUIT_REASON_STOPPED:
		case CHIAKI_QUIT_REASON_STREAM_CONNECTION_REMOTE_SHUTDOWN:
			return CT_END_HOST_ENDED;
		case CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_IN_USE:
			return CT_END_REMOVED;
		default:
			return CT_END_LOST;
	}
}

void EventCb(ChiakiEvent *e, void *user)
{
	auto *c = static_cast<ct_console *>(user);
	switch(e->type)
	{
		case CHIAKI_EVENT_CONNECTED:
			c->connected = true;
			c->Event("{\"event\":\"connected\"}");
			break;
		case CHIAKI_EVENT_HOLEPUNCH:
			// Through PSN: the picture's way to the console, the last step ("Connecting to it")
			if(!e->data_holepunch.finished)
				c->Event("{\"event\":\"psn\",\"step\":\"connecting\"}");
			break;
		case CHIAKI_EVENT_REGIST:
			// Registered through PSN (ct_console_register_psn): the session ends by itself after it
			if(c->on_regist)
				c->on_regist(e->host);
			break;
		case CHIAKI_EVENT_LOGIN_PIN_REQUEST:
			c->Event(std::string("{\"event\":\"pin\",\"incorrect\":") + (e->login_pin_request.pin_incorrect ? "true" : "false") + "}");
			break;
		case CHIAKI_EVENT_NICKNAME_RECEIVED:
			c->Event("{\"event\":\"nickname\",\"name\":" + Quote(std::string(e->server_nickname, strnlen(e->server_nickname, sizeof(e->server_nickname)))) + "}");
			break;
		case CHIAKI_EVENT_RUMBLE:
			if(coplay::Host *h = c->share.load())
				h->SetRumble(e->rumble.left, e->rumble.right);
			if(c->cb.rumble)
				c->cb.rumble(c->cb.user, e->rumble.left, e->rumble.right);
			break;
		case CHIAKI_EVENT_LED_COLOR:
			if(coplay::Host *h = c->share.load())
				h->SetLed(e->led_state);
			c->Event("{\"event\":\"led\",\"rgb\":[" + std::to_string(e->led_state[0]) + "," + std::to_string(e->led_state[1]) + "," + std::to_string(e->led_state[2]) + "]}");
			break;
		case CHIAKI_EVENT_PLAYER_INDEX:
			if(coplay::Host *h = c->share.load())
				h->SetPlayerIndex(e->player_index);
			c->Event("{\"event\":\"player\",\"index\":" + std::to_string(e->player_index) + "}");
			break;
		case CHIAKI_EVENT_TRIGGER_EFFECTS:
		{
			if(coplay::Host *h = c->share.load())
				h->SetTriggerEffects(e->trigger_effects.type_left, e->trigger_effects.type_right, e->trigger_effects.left,
					e->trigger_effects.right);
			c->Event(ctinternal::TriggersJson(e->trigger_effects.type_left, e->trigger_effects.type_right, e->trigger_effects.left,
				e->trigger_effects.right));
			break;
		}
		case CHIAKI_EVENT_HAPTIC_INTENSITY:
		case CHIAKI_EVENT_TRIGGER_INTENSITY:
			if(coplay::Host *h = c->share.load())
			{
				if(e->type == CHIAKI_EVENT_HAPTIC_INTENSITY)
					h->SetHapticIntensity(static_cast<uint8_t>(e->intensity));
				else
					h->SetTriggerIntensity(static_cast<uint8_t>(e->intensity));
			}
			c->Event(ctinternal::IntensityJson(e->type == CHIAKI_EVENT_HAPTIC_INTENSITY, static_cast<int>(e->intensity)));
			break;
		case CHIAKI_EVENT_QUIT:
		{
			const ChiakiQuitReason r = e->quit.reason;
			const std::string why = c->psn ? ctpsn::QuitText(r, c->connected) : "";
			c->Event("{\"event\":\"quit\",\"reason\":" + Quote(why.empty() ? chiaki_quit_reason_string(r) : why)
				+ ",\"error\":" + (chiaki_quit_reason_is_error(r) ? "true" : "false") + "}");
			if(!c->ended.exchange(true) && c->cb.ended)
				c->cb.ended(c->cb.user, EndOf(r));
			break;
		}
		default:
			break;
	}
}

} // namespace

extern "C" {

ct_console *ct_console_new(const char *host, int ps5, const char *registration, int height, int fps, int codec,
	const ct_callbacks *callbacks, char *error, size_t error_size)
{
	if(!host || !*host || !registration)
	{
		CopyText("Something is missing.", error, error_size);
		return nullptr;
	}
	const std::string reg = registration;
	ChiakiConnectInfo info = {};
	if(!FromHex(JsonText(reg, "key"), reinterpret_cast<uint8_t *>(info.regist_key), sizeof(info.regist_key))
		|| !FromHex(JsonText(reg, "morning"), info.morning, sizeof(info.morning)))
	{
		CopyText("This console is not registered here yet.", error, error_size);
		return nullptr;
	}
	info.ps5 = ps5 != 0;
	ct_console *c = ctconsole::Make(info, host, height, fps, codec, callbacks, error, error_size);
	if(c)
		c->wake_key = JsonText(reg, "key"); // Wake up & play (ct_console_wake_first)
	return c;
}

int ct_console_start(ct_console *c)
{
	return ct_console_connect(c, nullptr, 0);
}

int ct_console_connect(ct_console *c, char *error, size_t error_size)
{
	if(!c)
	{
		CopyText("Something is missing.", error, error_size);
		return 0;
	}
	{
		std::lock_guard<std::mutex> lock(c->start_mutex);
		if(c->cancelled)
		{
			CopyText("Cancelled.", error, error_size);
			return 0;
		}
		if(c->started || c->starting)
		{
			CopyText("It has started already.", error, error_size);
			return 0;
		}
		// The way through PSN is opened once: a new try is a new ct_console
		if(c->psn && c->tried)
		{
			CopyText("It was tried already.", error, error_size);
			return 0;
		}
		c->starting = true;
		c->tried = true;
	}
	// Wake up & play: woken first, and connected once the network shows it up (ctown.h)
	std::string why = c->wake_first && !c->psn ? ctconsole::WakeAndWait(c) : std::string();
	// Through PSN the way to the console first: blocking, given up by ct_console_cancel()
	if(why.empty() && c->connect)
		why = c->connect();
	bool ok = why.empty();
	std::lock_guard<std::mutex> lock(c->start_mutex);
	if(ok && c->cancelled)
	{
		ok = false;
		why = "Cancelled.";
	}
	if(ok && chiaki_session_start(&c->session) != CHIAKI_ERR_SUCCESS)
	{
		ok = false;
		why = "The session could not start.";
	}
	c->started = ok;
	c->starting = false;
	CopyText(why, error, error_size);
	// Under the lock: ct_console_free() may go on (and free) only once nothing here touches it
	c->start_cv.notify_all();
	return ok ? 1 : 0;
}

void ct_console_cancel(ct_console *c)
{
	if(!c)
		return;
	std::lock_guard<std::mutex> lock(c->start_mutex);
	c->cancelled = true;
	if(c->starting && c->cancel)
		c->cancel();
}

void ct_console_set_pad(ct_console *c, const ct_pad *p)
{
	if(c && p)
		ctguest::Remember(c, *p); // with the touchpad and motion of ct_console_set_touches() and the rest
	if(!c || !p || !c->started)
		return;
	// Shared: the host mixes ours with the guests' and gives the console that (ctinternal::ConsoleMixed)
	if(coplay::Host *h = c->share.load())
	{
		// Create held with friends in the room: the emote wheel, which stays out of the game
		ct_pad wheel = *p;
		ctinternal::HostEmotePad(wheel);
		p = &wheel;
		PadState s;
		s.buttons = p->buttons;
		s.l2 = p->l2;
		s.r2 = p->r2;
		s.left_x = p->left_x;
		s.left_y = p->left_y;
		s.right_x = p->right_x;
		s.right_y = p->right_y;
		ctguest::Extras(c, s);
		h->SetLocalInput(s);
		return;
	}
	if(ctclip::On())
	{
		PadState own;
		own.buttons = p->buttons;
		own.l2 = p->l2;
		own.r2 = p->r2;
		own.left_x = p->left_x;
		own.left_y = p->left_y;
		own.right_x = p->right_x;
		own.right_y = p->right_y;
		ctclip::OwnPad(own);
	}
	std::lock_guard<std::mutex> lock(c->pad_mutex);
	// The same buttons as the console library's (coplay::PadButton follows them)
	c->pad.buttons = p->buttons;
	c->pad.l2_state = p->l2;
	c->pad.r2_state = p->r2;
	c->pad.left_x = p->left_x;
	c->pad.left_y = p->left_y;
	c->pad.right_x = p->right_x;
	c->pad.right_y = p->right_y;
	ctguest::ExtrasInto(c, c->pad);
	chiaki_session_set_controller_state(&c->session, &c->pad);
}

void ct_console_login_pin(ct_console *c, const char *pin)
{
	if(!c || !pin)
		return;
	chiaki_session_set_login_pin(&c->session, reinterpret_cast<const uint8_t *>(pin), std::strlen(pin));
}

void ct_console_request_keyframe(ct_console *c)
{
	if(c && c->started)
		chiaki_session_request_idr(&c->session);
}

void ct_console_sleep(ct_console *c)
{
	if(c && c->started)
		chiaki_session_goto_bed(&c->session);
}

void ct_console_stats_json(ct_console *c, char *out, size_t out_size)
{
	if(!c)
	{
		CopyText("{}", out, out_size);
		return;
	}
	const uint64_t now = SteadyMsNow();
	double fps = 0, kbps = 0;
	uint64_t lost = 0;
	{
		std::lock_guard<std::mutex> lock(c->stats_mutex);
		const uint64_t dt = c->stats_at ? now - c->stats_at : 0;
		if(dt > 0)
		{
			fps = static_cast<double>(c->frames - c->frames_at) * 1000.0 / static_cast<double>(dt);
			kbps = static_cast<double>(c->bytes - c->bytes_at) * 8.0 / static_cast<double>(dt);
		}
		c->stats_at = now;
		c->frames_at = c->frames;
		c->bytes_at = c->bytes;
		lost = c->lost;
	}
	const unsigned rtt = static_cast<unsigned>(c->session.rtt_us / 1000);
	// What the congestion control sees lost now (per cent), for the warning about weak Wi-Fi (ctown.h)
	const double loss = c->started ? c->session.stream_connection.congestion_control.packet_loss * 100.0 : 0.0;
	bool weak;
	{
		std::lock_guard<std::mutex> lock(c->stats_mutex);
		weak = ctinternal::WeakLook(c->weak, c->started ? loss : -1.0, lost);
	}
	char text[220];
	std::snprintf(text, sizeof(text), "{\"rtt\":%u,\"fps\":%.1f,\"kbps\":%.0f,\"lost\":%llu,\"recovered\":0,\"loss\":%.1f,\"weak\":%s}", rtt, fps, kbps,
		static_cast<unsigned long long>(lost), loss, weak ? "true" : "false");
	CopyText(text, out, out_size);
}

void ct_console_free(ct_console *c)
{
	if(!c)
		return;
	c->ended = true; // no more callbacks of ours
	ctlive::SourceGone(c);
	{
		// Nothing more for the console's microphone (a call that sends now is waited for)
		std::lock_guard<std::mutex> lock(c->mic_mutex);
		c->mic_open = false;
	}
	{
		// Still connecting through PSN (on another thread): it gives up, and is waited for
		std::unique_lock<std::mutex> lock(c->start_mutex);
		c->cancelled = true;
		if(c->starting && c->cancel)
			c->cancel();
		c->start_cv.wait(lock, [c] { return !c->starting; });
	}
	if(c->started)
	{
		chiaki_session_stop(&c->session);
		chiaki_session_join(&c->session);
	}
	chiaki_session_fini(&c->session);
	ctlive::SourceFreed(c);
	ctguest::Forget(c);
	delete c;
}

} // extern "C"

// ------------------------------------------------------------------ made here, and through PSN (ctpsn.cpp)

namespace ctconsole {

ChiakiLog *Log()
{
	return ::Log();
}

ct_console *Make(ChiakiConnectInfo &info, const char *host, int height, int fps, int codec, const ct_callbacks *callbacks,
	char *error, size_t error_size)
{
	auto *c = new ct_console;
	if(callbacks)
		c->cb = *callbacks;
	c->host = host ? host : "";
	c->ps5 = info.ps5;
	info.host = c->host.c_str();
	const ChiakiVideoResolutionPreset preset = height >= 1080 ? CHIAKI_VIDEO_RESOLUTION_PRESET_1080p
		: height >= 720 ? CHIAKI_VIDEO_RESOLUTION_PRESET_720p
		: height >= 540 ? CHIAKI_VIDEO_RESOLUTION_PRESET_540p : CHIAKI_VIDEO_RESOLUTION_PRESET_360p;
	chiaki_connect_video_profile_preset(&info.video_profile, preset, fps >= 60 ? CHIAKI_VIDEO_FPS_PRESET_60 : CHIAKI_VIDEO_FPS_PRESET_30);
	// H.265 only from a PS5; a PS4 sends H.264
	info.video_profile.codec = c->ps5 ? static_cast<ChiakiCodec>(codec) : CHIAKI_CODEC_H264;
	info.video_profile_auto_downgrade = true;
	info.enable_keyboard = false;
	info.enable_dualsense = true;
	info.packet_loss_max = 0.05;
	info.enable_idr_on_fec_failure = true;
	c->codec = static_cast<int>(info.video_profile.codec);
	c->width = static_cast<int>(info.video_profile.width);
	c->height = static_cast<int>(info.video_profile.height);
	chiaki_controller_state_set_idle(&c->pad);
	if(chiaki_session_init(&c->session, &info, Log()) != CHIAKI_ERR_SUCCESS)
	{
		CopyText("The session could not be made.", error, error_size);
		delete c;
		return nullptr;
	}
	chiaki_session_set_event_cb(&c->session, EventCb, c);
	chiaki_session_set_video_sample_cb(&c->session, VideoSample, c);
	ChiakiAudioSink sink = {};
	sink.user = c;
	sink.header_cb = AudioHeaderCb;
	sink.frame_cb = AudioFrameCb;
	chiaki_session_set_audio_sink(&c->session, &sink);
	ChiakiAudioSink haptics = {};
	haptics.user = c;
	haptics.frame_cb = HapticsFrameCb;
	chiaki_session_set_haptics_sink(&c->session, &haptics);
	return c;
}

void SetConnect(ct_console *c, std::function<std::string()> connect, std::function<void()> cancel)
{
	c->psn = true;
	c->connect = std::move(connect);
	c->cancel = std::move(cancel);
}

void Event(ct_console *c, const std::string &json)
{
	if(!c->ended)
		c->Event(json);
}

} // namespace ctconsole

// ------------------------------------------------------------------ shared from this device

namespace ctinternal {

void ConsoleShare(ct_console *c, coplay::Host *host)
{
	if(!c)
		return;
	c->share = host;
	if(host && c->audio_header.valid)
		host->SetAudioHeader(c->audio_header);
}

void ConsoleMixed(ct_console *c, const coplay::PadState &p)
{
	if(!c || !c->started)
		return;
	std::lock_guard<std::mutex> lock(c->pad_mutex);
	// The same buttons as the console library's (coplay::PadButton follows them)
	c->pad.buttons = p.buttons;
	c->pad.l2_state = p.l2;
	c->pad.r2_state = p.r2;
	c->pad.left_x = p.left_x;
	c->pad.left_y = p.left_y;
	c->pad.right_x = p.right_x;
	c->pad.right_y = p.right_y;
	ctguest::TouchAndMotionInto(p, p.HasMotion(), c->pad); // the players' touchpads and motion too
	chiaki_session_set_controller_state(&c->session, &c->pad);
}

void ConsoleKeyframe(ct_console *c)
{
	if(c && c->started)
		chiaki_session_request_idr(&c->session);
}

coplay::StreamInfo ConsoleStream(ct_console *c)
{
	coplay::StreamInfo info;
	if(!c)
		return info;
	info.codec = static_cast<VideoCodec>(c->codec);
	info.width = static_cast<uint16_t>(c->width);
	info.height = static_cast<uint16_t>(c->height);
	info.fps = 60;
	info.ps5 = c->ps5;
	info.source = coplay::GameSource::Console;
	return info;
}

} // namespace ctinternal

// ------------------------------------------------------------------ the rest of what the desktop does with it (ctown.h)

namespace {

/** The desktop's words when a console does not wake up (AutoConnectView.qml). */
const char *kDidNotWake = "It did not answer in time. Check that it is in rest mode with Remote Play allowed, and that it is on this network.";

/** What the app wants of the console's microphone, told to it once the session is up (mic_mutex held). */
void MicApply(ct_console *c)
{
	if(!c->connected || c->ended)
		return;
	const bool on = c->mic_open && !c->mic_muted;
	if(c->mic_open && !c->mic_said)
	{
		// Once: a microphone is there (as the desktop's first press of its microphone button)
		if(chiaki_session_connect_microphone(&c->session) != CHIAKI_ERR_SUCCESS)
			return;
		c->mic_said = true;
	}
	if(!c->mic_said || on == c->mic_unmuted)
		return;
	// The library's flag says which way it switches: true unmutes, false mutes
	if(chiaki_session_toggle_microphone(&c->session, on) == CHIAKI_ERR_SUCCESS)
		c->mic_unmuted = on;
}

} // namespace

extern "C" {

void ct_console_set_bitrate(ct_console *c, int kbps)
{
	if(!c || kbps < 0)
		return;
	std::lock_guard<std::mutex> lock(c->start_mutex);
	if(c->started || c->starting)
		return;
	// 0: what the resolution uses by itself (as chiaki_connect_video_profile_preset() has it)
	if(kbps == 0)
	{
		const unsigned h = c->session.connect_info.video_profile.height;
		c->session.connect_info.video_profile.bitrate = h >= 1080 ? 15000 : h >= 720 ? 10000 : h >= 540 ? 6000 : 2000;
		return;
	}
	c->session.connect_info.video_profile.bitrate = static_cast<unsigned>(std::clamp(kbps, 2000, 100000));
}

void ct_console_set_link(ct_console *c, int loss_percent, int fresh_picture)
{
	if(!c)
		return;
	std::lock_guard<std::mutex> lock(c->start_mutex);
	if(c->started || c->starting)
		return;
	// The congestion control takes it when the stream starts
	c->session.stream_connection.packet_loss_max = std::clamp(loss_percent, 0, 100) / 100.0;
	c->session.connect_info.enable_idr_on_fec_failure = fresh_picture != 0;
}

void ct_console_wake_first(ct_console *c)
{
	if(!c || c->psn)
		return;
	std::lock_guard<std::mutex> lock(c->start_mutex);
	if(!c->started && !c->starting)
		c->wake_first = !c->wake_key.empty();
}

void ct_console_set_mic(ct_console *c, int open, int muted)
{
	if(!c)
		return;
	std::lock_guard<std::mutex> lock(c->mic_mutex);
	if(c->ended)
		return;
	c->mic_open = open != 0;
	c->mic_muted = muted != 0;
	if(!c->mic_open || c->mic_muted)
	{
		c->mic_buf.clear();
		c->mic_phase = 0;
	}
	MicApply(c);
}

void ct_console_mic(ct_console *c, const int16_t *pcm, size_t frames, int rate)
{
	if(!c || !pcm || !frames || rate <= 0)
		return;
	std::lock_guard<std::mutex> lock(c->mic_mutex);
	if(c->ended || !c->mic_open || c->mic_muted || !c->connected)
		return;
	MicApply(c);
	if(!c->mic_unmuted)
		return;
	if(!c->mic_encoder)
	{
		// As the desktop's (chiaki's encoder for the microphone): 48 kHz stereo, 10 ms frames at the
		// constant bit rate that fills the console's 40-byte frames exactly
		int err = 0;
		c->mic_encoder = opus_encoder_create(48000, 2, OPUS_APPLICATION_RESTRICTED_LOWDELAY, &err);
		if(err != OPUS_OK)
		{
			c->mic_encoder = nullptr;
			return;
		}
		opus_encoder_ctl(c->mic_encoder, OPUS_SET_BITRATE(40 * 8 * 48000 / 480));
		opus_encoder_ctl(c->mic_encoder, OPUS_SET_VBR(0));
		opus_encoder_ctl(c->mic_encoder, OPUS_SET_SIGNAL(OPUS_SIGNAL_MUSIC));
		opus_encoder_ctl(c->mic_encoder, OPUS_SET_PHASE_INVERSION_DISABLED(1));
	}
	if(!c->mic_sender)
	{
		c->mic_sender = chiaki_audio_sender_new(Log(), &c->session);
		if(!c->mic_sender)
			return;
	}
	// To 48 kHz (linear: a voice), the same on both channels
	if(rate == 48000)
	{
		for(size_t i = 0; i < frames; i++)
		{
			c->mic_buf.push_back(pcm[i]);
			c->mic_buf.push_back(pcm[i]);
		}
	}
	else
	{
		const double step = static_cast<double>(rate) / 48000.0;
		for(; c->mic_phase < static_cast<double>(frames - 1); c->mic_phase += step)
		{
			const size_t i = static_cast<size_t>(c->mic_phase);
			const double f = c->mic_phase - static_cast<double>(i);
			const int16_t v = static_cast<int16_t>(pcm[i] * (1 - f) + pcm[i + 1] * f);
			c->mic_buf.push_back(v);
			c->mic_buf.push_back(v);
		}
		c->mic_phase -= static_cast<double>(frames - 1);
	}
	// Whole 10 ms frames go out; one that does not come out at 40 bytes is left out (the console takes no other)
	constexpr size_t kFrame = 480;
	size_t at = 0;
	uint8_t packet[64];
	while(c->mic_buf.size() - at >= kFrame * 2)
	{
		const int n = opus_encode(c->mic_encoder, c->mic_buf.data() + at, static_cast<int>(kFrame), packet, 40);
		if(n == 40)
			chiaki_audio_sender_opus_data(c->mic_sender, packet, 40);
		at += kFrame * 2;
	}
	c->mic_buf.erase(c->mic_buf.begin(), c->mic_buf.begin() + static_cast<std::ptrdiff_t>(at));
	// Never more than a second waiting (the app's thread fell behind)
	if(c->mic_buf.size() > 48000 * 2)
		c->mic_buf.clear();
}

} // extern "C"

namespace ctconsole {

std::string RegistrationJson(const ChiakiRegisteredHost &host, bool ps5)
{
	return ::RegistrationJson(host, ps5);
}

void SetRegist(ct_console *c, std::function<void(const ChiakiRegisteredHost &)> on_regist)
{
	c->on_regist = std::move(on_regist);
}

std::string WakeAndWait(ct_console *c)
{
	c->Event("{\"event\":\"waking\"}");
	// Up once the network shows it ready (as the desktop's start page sees it)
	struct Seen
	{
		std::mutex mutex;
		std::string host;
		bool ready = false;
	} seen;
	seen.host = c->host;
	ct_finder *finder = ct_finder_new(c->host.c_str(), [](void *user, const char *json) {
		auto *s = static_cast<Seen *>(user);
		const std::string j = json ? json : "";
		std::lock_guard<std::mutex> lock(s->mutex);
		if(JsonText(j, "host") == s->host && JsonText(j, "state") == "ready")
			s->ready = true;
	}, &seen);
	const uint64_t start = SteadyMsNow();
	uint64_t sent = 0;
	std::string why;
	for(;;)
	{
		{
			std::lock_guard<std::mutex> lock(c->start_mutex);
			if(c->cancelled)
			{
				why = "Cancelled.";
				break;
			}
		}
		{
			std::lock_guard<std::mutex> lock(seen.mutex);
			if(seen.ready)
				break;
		}
		const uint64_t now = SteadyMsNow();
		// Without a finder (no network to look on): a while after the first wake, it is tried
		if(!finder && sent && now - start >= 12000)
			break;
		if(now - start >= 25000)
		{
			why = kDidNotWake;
			break;
		}
		// Again each second while it still rests, as the desktop's
		if(!sent || now - sent >= 1000)
		{
			ct_console_wake(c->host.c_str(), c->ps5 ? 1 : 0, c->wake_key.c_str());
			sent = now;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(100));
	}
	ct_finder_free(finder);
	if(why.empty())
		c->Event("{\"event\":\"awake\"}");
	return why;
}

} // namespace ctconsole
