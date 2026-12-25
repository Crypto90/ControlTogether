// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A game computer of one's own for the phone, tablet and TV apps (ctmobile.h, "a game computer"):
// coplay's GameComputerClient behind the same C calls and callbacks as one's own console, so that
// the apps find, pair, see, hear and play a computer that runs controltogether-host as they do a
// PS5 (docs/game-computer.md).

#include "ctmobile.h"
#include "ctinternal.h"
#include "ctclip_internal.h"
#include "ctlive_internal.h"
#include "ctguest_internal.h"
#include "ctgc_own.h"
#include "ctsearch.h"

#include <coplay/gamecomputer.h>
#include <coplay/protocol.h>
#include <coplay/socket.h>
#include <coplay/video.h>

#include <opus.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

using namespace coplay;

namespace {

void Put(const std::string &text, char *out, size_t size)
{
	if(!out || !size)
		return;
	const size_t n = std::min(text.size(), size - 1);
	std::memcpy(out, text.data(), n);
	out[n] = '\0';
}

std::string Q(const std::string &s)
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

std::string HexOf(const uint8_t *d, size_t n)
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

bool HexTo(const std::string &s, uint8_t *out, size_t n)
{
	if(s.size() != n * 2)
		return false;
	for(size_t i = 0; i < n; i++)
	{
		unsigned v = 0;
		if(std::sscanf(s.c_str() + i * 2, "%2x", &v) != 1)
			return false;
		out[i] = static_cast<uint8_t>(v);
	}
	return true;
}

std::string Field(const std::string &json, const std::string &key)
{
	const std::string k = "\"" + key + "\"";
	size_t at = json.find(k);
	if(at == std::string::npos)
		return "";
	at = json.find(':', at + k.size());
	at = at == std::string::npos ? at : json.find('"', at);
	if(at == std::string::npos)
		return "";
	const size_t end = json.find('"', at + 1);
	return end == std::string::npos ? "" : json.substr(at + 1, end - at - 1);
}

/** An address as typed: "host" or "host:port" (the game computer's port when none is given). */
bool AddressOf(const std::string &text, Address &out)
{
	std::string host = text;
	uint16_t port = kGameComputerPort;
	const size_t colon = text.rfind(':');
	if(colon != std::string::npos && text.find(':') == colon)
	{
		host = text.substr(0, colon);
		port = static_cast<uint16_t>(std::atoi(text.c_str() + colon + 1));
	}
	if(ParseAddress(host, port, out))
		return true;
	std::vector<Address> resolved;
	if(!Resolve(host, port, resolved, nullptr) || resolved.empty())
		return false;
	out = resolved.front();
	return true;
}

/** The addresses of a comma-separated list, as typed. */
void AddressesOf(const char *addresses, std::vector<Address> &to)
{
	const std::string list = addresses ? addresses : "";
	size_t at = 0;
	while(at < list.size())
	{
		size_t end = list.find(',', at);
		if(end == std::string::npos)
			end = list.size();
		const std::string one = list.substr(at, end - at);
		Address a;
		if(!one.empty() && AddressOf(one, a))
			to.push_back(a);
		at = end + 1;
	}
}

std::string InfoJson(const GameComputerInfo &i)
{
	std::string j = "{\"id\":\"" + GameComputerIdToString(i.id) + "\"";
	j += ",\"name\":" + Q(i.name) + ",\"kind\":" + Q(i.kind) + ",\"system\":" + Q(i.system);
	j += ",\"address\":" + Q(i.address) + ",\"port\":" + std::to_string(i.port);
	j += ",\"game\":" + Q(i.game) + ",\"busy\":" + std::string(i.busy ? "true" : "false");
	j += ",\"busyWith\":" + Q(i.busy_with) + ",\"version\":" + Q(i.version);
	j += ",\"openApp\":" + std::string(i.open_app ? "true" : "false");
	// What wakes it from sleep, and whether it updates itself (one's own: ctown.h)
	j += ",\"updates\":" + std::string(i.updates ? "true" : "false") + ",\"wake\":[";
	for(size_t w = 0; w < i.wake.size(); w++)
		j += (w ? "," : "") + Q(i.wake[w]);
	j += "]}";
	return j;
}

int FindInto(const std::vector<Address> &to, uint32_t timeout_ms, uint32_t gap_ms, char *out, size_t out_size)
{
	const std::vector<GameComputerInfo> found = FindGameComputers(to, timeout_ms ? timeout_ms : 800, gap_ms);
	std::string j = "[";
	for(size_t i = 0; i < found.size(); i++)
		j += (i ? "," : "") + InfoJson(found[i]);
	j += "]";
	Put(j, out, out_size);
	return static_cast<int>(found.size());
}

} // namespace

struct ct_gc
{
	GameComputerClientConfig config;
	// "Weak connection" (coplay/weaknote.h), a look each ct_gc_stats_json
	std::mutex weak_mutex;
	coplay::WeakNote weak;
	std::unique_ptr<GameComputerClient> client;
	ct_callbacks cb{};
	std::atomic<bool> ended{false};
	bool started = false;
	VideoCodec codec = VideoCodec::H264;
	int width = 0, height = 0;
	OpusDecoder *opus = nullptr;
	int channels = 2, rate = 48000;
	std::vector<int16_t> pcm;
	std::mutex mutex;
	// Shared with friends from this device (cthost.cpp)
	std::atomic<coplay::Host *> share{nullptr};
	AudioHeader audio;
	int fps = 60;
	// While shared (with `mutex`): the host's own controller alone, what it said of itself last, and
	// who hears its statuses (each their own controller, Steam's menus, its modes: cthost.cpp)
	PadState own_pad;
	uint8_t own_kind = kGcPadXbox360;
	GcStatus last_status;
	// With `hook_mutex`, held while it is called: once GcOnStatus() let it go, it is not called any more
	std::mutex hook_mutex;
	std::function<void(const GcStatus &)> status_hook;
	std::function<void()> own_hook;
	// One's own: the rest of its controls (the section at the end, ctown.h)
	GcOwn own;

	~ct_gc()
	{
		if(opus)
			opus_decoder_destroy(opus);
	}

	void Event(const std::string &json)
	{
		if(cb.console && !ended)
			cb.console(cb.user, json.c_str());
	}
};

extern "C" {

int ct_gc_find(const char *addresses, uint32_t timeout_ms, char *out, size_t out_size)
{
	std::vector<Address> to;
	Address broadcast;
	if(ParseAddress("255.255.255.255", kGameComputerPort, broadcast))
		to.push_back(broadcast);
	AddressesOf(addresses, to);
	return FindInto(to, timeout_ms, 0, out, out_size);
}

int ct_gc_find_each(const char *addresses, int around, uint32_t timeout_ms, char *out, size_t out_size)
{
	std::vector<Address> to;
	AddressesOf(addresses, to);
	Address one;
	for(uint32_t a : around ? ctinternal::AddressesAroundUs() : std::vector<uint32_t>())
	{
		if(ParseAddress(ctinternal::AddressText(a), kGameComputerPort, one))
			to.push_back(one);
	}
	return FindInto(to, timeout_ms, around ? ctinternal::SearchEach::kGapMs : 0, out, out_size);
}

void ct_gc_new_app_id(char *out, size_t out_size)
{
	Put(GameComputerIdToString(RandomGameComputerId()), out, out_size);
}

/** Why there is no answer, as the desktop says it (gui/src/qmlbackend_gc.cpp). */
static std::string SilentText(const Address &to)
{
	const std::string text = "The game computer does not answer. Is controltogether-host running there?";
	return IsHomeAddress(to) ? text
		: text + " From another network it pairs only where that is allowed: controltogether-host set pairing anywhere.";
}

/** A new PIN has to wait, as the desktop says it (gui/src/qmlbackend_gc.cpp). */
static std::string WaitText(uint32_t seconds)
{
	return "Too many tries to pair with it went wrong. It shows a new PIN in " + GcWaitText(seconds) + ". On the computer itself you get one"
		" at once: Show a PIN in its app under Settings › Game computer, or controltogether-host pair.";
}

int ct_gc_ask_pin(const char *address, const char *app_id, const char *app_name, char *error, size_t error_size)
{
	Address to;
	GameComputerId id{};
	if(!address || !AddressOf(address, to) || !app_id || !GameComputerIdFromString(app_id, id))
	{
		Put("That is no address of a game computer.", error, error_size);
		return 0;
	}
	const GcPinAsk ask = AskGameComputerForPin(to, id, app_name ? app_name : "ControlTogether", 3000);
	if(ask.answered && ask.shown)
		return 1;
	Put(!ask.answered ? SilentText(to) : ask.wait_seconds > 0 ? WaitText(ask.wait_seconds)
		: "It shows no PIN on its screen. On the computer: Show a PIN in its app under Settings › Game computer, or controltogether-host pair.",
		error, error_size);
	return 0;
}

int ct_gc_pair(const char *address, const char *app_id, const char *app_name, const char *host_id, const char *pin,
	char *out, size_t out_size, char *error, size_t error_size)
{
	Address to;
	GameComputerId id{}, host{};
	if(!address || !AddressOf(address, to) || !app_id || !GameComputerIdFromString(app_id, id))
	{
		Put("That is no address of a game computer.", error, error_size);
		return 0;
	}
	if(host_id && *host_id)
		GameComputerIdFromString(host_id, host);
	if(!pin || !ValidGameComputerPin(pin))
	{
		Put("Type the PIN the game computer shows.", error, error_size);
		return 0;
	}
	const GcPairOutcome o = PairWithGameComputer(to, id, app_name ? app_name : "ControlTogether", host, pin, 10000);
	switch(o.result)
	{
		case GcPairResult::Paired:
		{
			std::string j = "{\"key\":\"" + HexOf(o.key.data(), o.key.size()) + "\"";
			j += ",\"hostId\":\"" + GameComputerIdToString(o.host_id) + "\"";
			j += ",\"name\":" + Q(o.name) + ",\"kind\":" + Q(o.kind) + "}";
			Put(j, out, out_size);
			return 1;
		}
		case GcPairResult::WrongPin: Put("That is not the PIN it shows. Try again.", error, error_size); break;
		case GcPairResult::NoPin: Put("It shows no PIN now: ask for one first.", error, error_size); break;
		case GcPairResult::NoTriesLeft:
			Put(o.wait_seconds > 0 ? WaitText(o.wait_seconds) : "Too many wrong PINs: ask for a new one.", error, error_size);
			break;
		case GcPairResult::NoAnswer: Put(SilentText(to), error, error_size); break;
		default: Put("Pairing did not work.", error, error_size); break;
	}
	return 0;
}

ct_gc *ct_gc_new(const char *address, const char *app_id, const char *app_name, const char *pairing, int height, int fps,
	const ct_callbacks *callbacks, char *error, size_t error_size)
{
	auto gc = std::make_unique<ct_gc>();
	if(!address || !AddressOf(address, gc->config.address) || !app_id || !GameComputerIdFromString(app_id, gc->config.app_id))
	{
		Put("That is no address of a game computer.", error, error_size);
		return nullptr;
	}
	if(!pairing || !HexTo(Field(pairing, "key"), gc->config.pair_key.data(), gc->config.pair_key.size()))
	{
		Put("This game computer is not paired here yet.", error, error_size);
		return nullptr;
	}
	if(callbacks)
		gc->cb = *callbacks;
	GcHello &hello = gc->config.hello;
	hello.app_name = app_name && *app_name ? app_name : "ControlTogether";
	hello.app_version = ct_version();
	hello.height = static_cast<uint16_t>(std::clamp(height, 360, 2160));
	hello.fps = static_cast<uint8_t>(std::clamp(fps, 15, 120));
	hello.pads = 1;
	// What a phone does with one: come back after a drop, repair, its own bit rate, statistics; what
	// each player holds and what the game sets on it; sleep and restart; Steam's games; H.265
	hello.features = kGcFeatureResume | kGcFeatureParity | kGcFeatureRate | kGcFeatureStats | kGcFeaturePadPlayStation
		| kGcFeaturePadFeedback | kGcFeaturePower | kGcFeatureLaunch | kGcFeatureHevc;
	const uint32_t max = height >= 1080 ? 30000 : height >= 720 ? 15000 : 8000;
	gc->config.rate.adaptive = true;
	gc->config.rate.max_kbps = max;
	gc->config.rate.start_kbps = max / 2;
	gc->config.rate.min_kbps = 2000;
	hello.kbps = max / 2;
	return gc.release();
}

int ct_gc_connect(ct_gc *gc, char *error, size_t error_size)
{
	if(!gc || gc->started)
		return 0;
	std::string why;
	// Woken first where it sleeps (one's own: the section at the end)
	if(!GcOwnConnect(gc, why, [gc](uint8_t waiting) {
			gc->Event("{\"event\":\"waiting\",\"for\":" + std::to_string(waiting) + "}");
		}))
	{
		Put(why.empty() ? "The game computer did not let us in." : why, error, error_size);
		return 0;
	}
	const GcWelcome &w = gc->client->Welcome();
	gc->codec = w.codec;
	gc->width = w.status.width;
	gc->height = w.status.height;
	gc->channels = w.audio.channels ? w.audio.channels : 2;
	gc->rate = w.audio.rate ? static_cast<int>(w.audio.rate) : 48000;
	int err = 0;
	gc->opus = opus_decoder_create(gc->rate, gc->channels, &err);
	if(err != OPUS_OK)
		gc->opus = nullptr;
	gc->pcm.assign(static_cast<size_t>(5760 * gc->channels), 0);
	gc->audio = w.audio;
	gc->fps = w.status.fps ? w.status.fps : 60;
	{
		std::lock_guard<std::mutex> lock(gc->mutex);
		gc->last_status = w.status;
	}

	GameComputerClientCallbacks cb;
	cb.on_video = [gc](const AssembledFrame &f) {
		if(gc->ended)
			return;
		if(coplay::Host *h = gc->share.load())
			h->PushVideo(f.data.data(), f.data.size(), static_cast<int32_t>(f.frames_lost), f.recovered);
		const FrameKind kind = ClassifyFrame(gc->codec, f.data.data(), f.data.size());
		if(kind == FrameKind::Config)
			ctlive::VideoConfig(gc, [](void *p) { ct_gc_request_keyframe(static_cast<ct_gc *>(p)); }, static_cast<int>(gc->codec), gc->width, gc->height, f.data.data(), f.data.size());
		else
			ctlive::VideoFrame(gc, [](void *p) { ct_gc_request_keyframe(static_cast<ct_gc *>(p)); }, f.data.data(), f.data.size(), kind == FrameKind::Key);
		if(kind == FrameKind::Config)
		{
			if(gc->cb.video_config)
				gc->cb.video_config(gc->cb.user, static_cast<int>(gc->codec), gc->width, gc->height, f.data.data(), f.data.size());
		}
		else if(gc->cb.video_frame)
			gc->cb.video_frame(gc->cb.user, f.data.data(), f.data.size(), kind == FrameKind::Key ? 1 : 0, f.frame_seq);
	};
	cb.on_audio = [gc](const uint8_t *d, size_t n) {
		if(coplay::Host *h = gc->share.load())
			h->PushAudio(d, n);
		if(!gc->opus || !gc->cb.audio || gc->ended)
			return;
		const int frames = opus_decode(gc->opus, d, static_cast<opus_int32>(n), gc->pcm.data(), 5760, 0);
		if(frames > 0)
			ctlive::Sound(CT_LIVE_GAME, 0, gc->pcm.data(), static_cast<size_t>(frames), gc->channels, gc->rate);
		if(frames > 0)
			gc->cb.audio(gc->cb.user, CT_STREAM_GAME, gc->pcm.data(), static_cast<size_t>(frames), gc->channels, gc->rate);
	};
	cb.on_status = [gc](const GcStatus &s) {
		{
			std::lock_guard<std::mutex> lock(gc->mutex);
			gc->width = s.width;
			gc->height = s.height;
			gc->last_status = s;
		}
		{
			// Shared: every player's motors go to whom they belong (the hook), else player 1's to everybody
			std::lock_guard<std::mutex> lock(gc->hook_mutex);
			if(gc->status_hook)
				gc->status_hook(s);
			else if(coplay::Host *h = gc->share.load())
				h->SetRumble(s.rumble_left[0], s.rumble_right[0]);
		}
		if(gc->cb.rumble && !gc->ended)
			gc->cb.rumble(gc->cb.user, s.rumble_left[0], s.rumble_right[0]);
		gc->Event("{\"event\":\"status\",\"width\":" + std::to_string(s.width) + ",\"height\":" + std::to_string(s.height)
			+ ",\"fps\":" + std::to_string(s.fps) + ",\"title\":" + Q(s.title) + ",\"game\":" + Q(s.game)
			+ ",\"mode\":" + std::to_string(s.mode) + "}");
	};
	// The DualSense's light bar and adaptive triggers, as one's own console says them
	cb.on_pad_feedback = [gc](uint8_t pad, const GcPadFeedback &f) {
		if(pad != 0)
			return;
		gc->Event("{\"event\":\"led\",\"rgb\":[" + std::to_string(f.light_bar[0]) + "," + std::to_string(f.light_bar[1]) + ","
			+ std::to_string(f.light_bar[2]) + "]}");
		std::string j = "{\"event\":\"triggers\",\"typeLeft\":" + std::to_string(f.trigger_left_mode)
			+ ",\"typeRight\":" + std::to_string(f.trigger_right_mode) + ",\"left\":[";
		for(size_t i = 0; i < 10; i++)
			j += (i ? "," : "") + std::to_string(f.trigger_left[i]);
		j += "],\"right\":[";
		for(size_t i = 0; i < 10; i++)
			j += (i ? "," : "") + std::to_string(f.trigger_right[i]);
		gc->Event(j + "]}");
	};
	cb.on_power = [gc](uint8_t action, bool doing, const std::string &text) {
		gc->Event("{\"event\":\"power\",\"action\":" + std::to_string(action) + ",\"doing\":" + (doing ? "true" : "false")
			+ ",\"text\":" + Q(text) + "}");
	};
	cb.on_reconnecting = [gc](bool on) { gc->Event(std::string("{\"event\":\"reconnecting\",\"on\":") + (on ? "true" : "false") + "}"); };
	cb.on_end = [gc](GcEnd, GcByeReason bye, const std::string &text) {
		gc->Event("{\"event\":\"quit\",\"reason\":" + Q(text.empty() ? "The game computer ended the session." : text)
			+ ",\"error\":" + (bye == GcByeReason::Quit || bye == GcByeReason::Power ? "false" : "true") + "}");
		if(!gc->ended.exchange(true) && gc->cb.ended)
			gc->cb.ended(gc->cb.user, bye == GcByeReason::TakenOver ? CT_END_REMOVED : CT_END_HOST_ENDED);
	};
	GcOwnCallbacks(gc, cb); // Steam's games and starting them, modes and features (the section at the end)
	gc->client->Start(cb);
	gc->started = true;
	gc->Event("{\"event\":\"connected\"}");
	return 1;
}

void ct_gc_set_pad(ct_gc *gc, const ct_pad *p, int kind)
{
	if(gc && p)
		ctguest::Remember(gc, *p, kind); // with the touchpad and motion of ct_gc_set_touches() and the rest
	if(!gc || !p || !gc->started)
		return;
	// Shared, with friends in the room: Create held is the emote wheel, which stays out of the game
	ct_pad wheel = *p;
	if(gc->share.load())
	{
		ctinternal::HostEmotePad(wheel);
		p = &wheel;
	}
	PadState s;
	s.buttons = p->buttons;
	s.l2 = p->l2;
	s.r2 = p->r2;
	s.left_x = p->left_x;
	s.left_y = p->left_y;
	s.right_x = p->right_x;
	s.right_y = p->right_y;
	ctguest::Extras(gc, s);
	const uint8_t k = kind == CT_CONTROLLER_DUALSENSE ? kGcPadDualSense : kind == CT_CONTROLLER_DUALSHOCK4 ? kGcPadDualShock4 : kGcPadXbox360;
	// The host's own alone, also before sharing (what it holds counts from the start of a sharing on)
	bool changed = false;
	{
		std::lock_guard<std::mutex> lock(gc->mutex);
		changed = !(gc->own_pad == s) || gc->own_kind != k;
		gc->own_pad = s;
		gc->own_kind = k;
	}
	if(coplay::Host *h = gc->share.load())
	{
		h->SetLocalInput(s); // mixed with the guests' (ctinternal::GcMixed, GcPads)
		// Where the mix does not say it (Steam's menus hold the guests'), the host's own alone
		if(changed)
		{
			std::lock_guard<std::mutex> lock(gc->hook_mutex);
			if(gc->own_hook)
				gc->own_hook();
		}
		return;
	}
	if(ctclip::On())
	{
		ctclip::OwnPad(s);
	}
	gc->client->SetPads({ s }, { k });
}

void ct_gc_request_keyframe(ct_gc *gc)
{
	if(gc && gc->started)
		gc->client->RequestKeyframe();
}

int ct_gc_power(ct_gc *gc, int action)
{
	return gc && gc->started && gc->client->Power(static_cast<uint8_t>(action)) ? 1 : 0;
}

void ct_gc_switch_mode(ct_gc *gc, int mode)
{
	if(gc && gc->started)
		gc->client->SwitchMode(static_cast<uint8_t>(mode));
}

void ct_gc_desktop(ct_gc *gc, int buttons, int x, int y, int wheel_y, int wheel_x, const uint8_t *keys, size_t key_count, int gone)
{
	if(!gc || !gc->started)
		return;
	if(gone)
	{
		gc->client->LetGoDesktop();
		return;
	}
	KeyMouseState k;
	k.buttons = static_cast<uint8_t>(buttons);
	for(size_t i = 0; keys && i < key_count && i < KeyMouseState::kMaxKeys; i++)
		k.keys.push_back(keys[i]);
	k.absolute = true;
	k.x = static_cast<uint16_t>(std::max(0, std::min(65535, x)));
	k.y = static_cast<uint16_t>(std::max(0, std::min(65535, y)));
	gc->client->MoveDesktop(k, wheel_y, wheel_x);
}

void ct_gc_stats_json(ct_gc *gc, char *out, size_t out_size)
{
	if(!gc || !gc->started)
	{
		Put("{}", out, out_size);
		return;
	}
	const GcLinkStats s = gc->client->LinkStats();
	bool weak;
	{
		std::lock_guard<std::mutex> lock(gc->weak_mutex);
		weak = ctinternal::WeakLook(gc->weak, s.loss_permille / 10.0, s.frames_dropped);
	}
	char text[260];
	// "loss": lost on the way before repairs (per cent); "weak": the "Weak connection" note (ctmobile.h)
	std::snprintf(text, sizeof(text), "{\"rtt\":%u,\"fps\":%u,\"kbps\":%u,\"lost\":%llu,\"recovered\":%llu,\"loss\":%.1f,\"weak\":%s}", s.rtt_ms, s.fps,
		s.received_kbps, static_cast<unsigned long long>(s.frames_dropped), static_cast<unsigned long long>(s.parity_recovered),
		s.loss_permille / 10.0, weak ? "true" : "false");
	Put(text, out, out_size);
}

void ct_gc_cancel(ct_gc *gc)
{
	GcOwnCancel(gc); // also while it is woken (the section at the end)
}

void ct_gc_free(ct_gc *gc)
{
	if(!gc)
		return;
	gc->ended = true;
	ctlive::SourceGone(gc);
	if(gc->client)
		gc->client->Stop();
	ctlive::SourceFreed(gc);
	ctguest::Forget(gc);
	delete gc;
}

} // extern "C"

// ------------------------------------------------------------------ shared from this device

namespace ctinternal {

void GcShare(ct_gc *gc, coplay::Host *host)
{
	if(!gc)
		return;
	gc->share = host;
	if(host && gc->audio.valid)
		host->SetAudioHeader(gc->audio);
}

void GcMixed(ct_gc *gc, const coplay::PadState &p)
{
	if(gc && gc->started)
		gc->client->SetPads({ p });
}

void GcKeyframe(ct_gc *gc)
{
	if(gc && gc->started)
		gc->client->RequestKeyframe();
}

void GcPads(ct_gc *gc, const std::vector<coplay::PadState> &pads, const std::vector<uint8_t> &kinds)
{
	if(gc && gc->started && !pads.empty())
		gc->client->SetPads(pads, kinds);
}

coplay::PadState GcOwnPad(ct_gc *gc, uint8_t *kind)
{
	if(!gc)
		return coplay::PadState();
	std::lock_guard<std::mutex> lock(gc->mutex);
	if(kind)
		*kind = gc->own_kind;
	return gc->own_pad;
}

coplay::GcStatus GcLastStatus(ct_gc *gc)
{
	if(!gc)
		return coplay::GcStatus();
	std::lock_guard<std::mutex> lock(gc->mutex);
	return gc->last_status;
}

void GcOnStatus(ct_gc *gc, std::function<void(const coplay::GcStatus &)> hook, std::function<void()> own_pad)
{
	if(!gc)
		return;
	std::lock_guard<std::mutex> lock(gc->hook_mutex);
	gc->status_hook = std::move(hook);
	gc->own_hook = std::move(own_pad);
}

coplay::StreamInfo GcStream(ct_gc *gc)
{
	coplay::StreamInfo info;
	if(!gc)
		return info;
	std::lock_guard<std::mutex> lock(gc->mutex);
	info.codec = gc->codec;
	info.width = static_cast<uint16_t>(gc->width);
	info.height = static_cast<uint16_t>(gc->height);
	info.fps = static_cast<uint8_t>(gc->fps);
	info.ps5 = false;
	info.source = coplay::GameSource::Computer;
	return info;
}

} // namespace ctinternal

// ------------------------------------------------------------------ one's own: the rest of its controls (ctown.h)
//
// As the desktop's game computer (gui/src/streamsession_gc.cpp, qmlbackend_gc.cpp): its quality,
// what it shares, waking it over the network, its microphone, Steam's Big Picture and games, its
// update, several controllers in hand. Kept here, apart from the rest of the file.

#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include <chrono>
#include <cmath>
#include <thread>

namespace {

/** A string member of a small flat JSON object (escapes read); empty if there is none. */
std::string OwnText(const std::string &json, const std::string &key)
{
	const std::string k = "\"" + key + "\"";
	size_t at = json.find(k);
	if(at == std::string::npos)
		return "";
	at = json.find(':', at + k.size());
	if(at == std::string::npos)
		return "";
	at = json.find_first_not_of(" \t\r\n", at + 1);
	if(at == std::string::npos || json[at] != '"')
		return "";
	std::string out;
	for(size_t i = at + 1; i < json.size(); i++)
	{
		if(json[i] == '\\' && i + 1 < json.size())
		{
			const char e = json[++i];
			if(e == 'n')
				out += '\n';
			else if(e == 't')
				out += '\t';
			else if(e == 'u' && i + 4 < json.size())
			{
				// \u00XX as the core writes them; others as UTF-8
				const unsigned v = static_cast<unsigned>(std::strtoul(json.substr(i + 1, 4).c_str(), nullptr, 16));
				i += 4;
				if(v < 0x80)
					out += static_cast<char>(v);
				else if(v < 0x800)
				{
					out += static_cast<char>(0xC0 | (v >> 6));
					out += static_cast<char>(0x80 | (v & 0x3F));
				}
				else
				{
					out += static_cast<char>(0xE0 | (v >> 12));
					out += static_cast<char>(0x80 | ((v >> 6) & 0x3F));
					out += static_cast<char>(0x80 | (v & 0x3F));
				}
			}
			else
				out += e;
		}
		else if(json[i] == '"')
			break;
		else
			out += json[i];
	}
	return out;
}

long long OwnNumber(const std::string &json, const std::string &key, long long fallback)
{
	const std::string k = "\"" + key + "\"";
	size_t at = json.find(k);
	if(at == std::string::npos)
		return fallback;
	at = json.find(':', at + k.size());
	if(at == std::string::npos)
		return fallback;
	return std::atoll(json.c_str() + at + 1);
}

/** The desktop's bit rates for a game computer's picture (PcSource::BitrateFor, AutoMaxBitrateFor), kbit/s. */
int OwnBitrateFor(int width, int height, int fps)
{
	const double pixels = static_cast<double>(width) * height * std::max(10, fps);
	const double base = 1920.0 * 1080.0 * 60.0;
	return std::clamp(static_cast<int>(std::lround(15000.0 * std::pow(pixels / base, 0.8))), 4000, 40000);
}

int OwnAutoMaxFor(int width, int height, int fps)
{
	const double pixels = static_cast<double>(width) * height * std::max(10, fps);
	const double base = 1920.0 * 1080.0 * 60.0;
	return std::clamp(static_cast<int>(std::lround(30000.0 * std::pow(pixels / base, 0.8))), 10000, 100000);
}

uint8_t OwnKind(int kind)
{
	return kind == CT_CONTROLLER_DUALSENSE ? kGcPadDualSense : kind == CT_CONTROLLER_DUALSHOCK4 ? kGcPadDualShock4 : kGcPadXbox360;
}

/** Where a magic packet goes: every network's broadcast here, everybody, and where it was (port 9). */
std::vector<Address> OwnWakeTargets(const Address &where)
{
	std::vector<Address> to;
	auto add = [&to](const std::string &ip) {
		Address a;
		if(ParseAddress(ip, 9, a))
			to.push_back(a);
	};
	add("255.255.255.255");
	struct ifaddrs *list = nullptr;
	if(getifaddrs(&list) == 0)
	{
		for(struct ifaddrs *i = list; i; i = i->ifa_next)
		{
			if(!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) || (i->ifa_flags & IFF_LOOPBACK)
				|| !(i->ifa_flags & IFF_BROADCAST) || !i->ifa_broadaddr)
				continue;
			char text[INET_ADDRSTRLEN] = "";
			const auto *b = reinterpret_cast<const struct sockaddr_in *>(i->ifa_broadaddr);
			if(inet_ntop(AF_INET, &b->sin_addr, text, sizeof(text)))
				add(text);
		}
		freeifaddrs(list);
	}
	uint8_t bytes[16];
	const size_t n = where.Bytes(bytes);
	if(n)
		to.push_back(Address::FromBytes(bytes, n, 9));
	return to;
}

std::string OwnTargetJson(const GameComputerTarget &t)
{
	std::string j = "{\"kind\":" + Q(t.kind) + ",\"handle\":\"" + std::to_string(t.handle) + "\"";
	j += ",\"title\":" + Q(t.title) + ",\"app\":" + Q(t.app) + ",\"pid\":" + std::to_string(t.pid);
	j += ",\"width\":" + std::to_string(t.width) + ",\"height\":" + std::to_string(t.height);
	j += ",\"game\":" + std::string(t.game ? "true" : "false") + ",\"xbox\":" + std::string(t.xbox ? "true" : "false");
	j += ",\"token\":" + Q(t.token) + "}";
	return j;
}

/** A paired game computer's address, this app's id and the pair key, from what the app keeps. */
bool OwnPaired(const char *address, const char *app_id, const char *pairing, Address &to, GameComputerId &id, Key &key)
{
	return address && AddressOf(address, to) && app_id && GameComputerIdFromString(app_id, id) && pairing
		&& HexTo(Field(pairing, "key"), key.data(), key.size());
}

const char *kNoAnswer = "The game computer does not answer";
/** The most a game computer sends while friends are there, as the desktop's (kGcGuestMaxKbps). */
constexpr uint32_t kOwnGuestMaxKbps = 40000;
const char *kDidNotWake = "It did not wake. It wakes over the network from sleep, not when it is switched off, and only where it was set up for it (controltogether-host wake).";

} // namespace

bool GcOwnConnect(ct_gc *gc, std::string &why, const std::function<void(uint8_t)> &on_waiting)
{
	auto attempt = [gc, &why, &on_waiting]() {
		std::unique_ptr<GameComputerClient> client = std::make_unique<GameComputerClient>(gc->config);
		{
			std::lock_guard<std::mutex> lock(gc->own.connect_mutex);
			if(gc->own.cancelled)
				client->CancelConnect();
			gc->client = std::move(client);
		}
		why.clear();
		return gc->client->Connect(&why, nullptr, on_waiting);
	};
	if(gc->own.wake.empty())
		return attempt();
	// Asleep: the magic packet first, and again each second while it wakes (a minute and a half: a
	// computer that sleeps deeply takes its time, and its network comes last), as the desktop's
	gc->Event("{\"event\":\"waking\"}");
	const std::vector<Address> to = OwnWakeTargets(gc->config.address);
	const auto start = std::chrono::steady_clock::now();
	SendWakeOnLan(gc->own.wake, to);
	bool ok = false, no_answer = false;
	for(;;)
	{
		ok = attempt();
		no_answer = !ok && why.rfind(kNoAnswer, 0) == 0;
		if(ok || !no_answer || gc->own.cancelled || std::chrono::steady_clock::now() - start >= std::chrono::seconds(90))
			break;
		SendWakeOnLan(gc->own.wake, to);
		for(int i = 0; i < 10 && !gc->own.cancelled; i++)
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
	}
	if(ok)
		gc->Event("{\"event\":\"awake\"}");
	else if(no_answer && !gc->own.cancelled)
		why = kDidNotWake;
	return ok;
}

void GcOwnCallbacks(ct_gc *gc, GameComputerClientCallbacks &cb)
{
	// Its mode, a switch under way, and what it can do: told when they change
	auto status = cb.on_status;
	cb.on_status = [gc, status](const GcStatus &s) {
		if(status)
			status(s);
		// Friends there (shared from this device): at most 40 Mbit/s, as each gets a copy (the desktop's GcGuestLimit)
		coplay::Host *host = gc->share.load();
		const uint32_t limit = host && !host->Guests().empty() ? kOwnGuestMaxKbps : 0;
		if(limit != gc->own.guest_limit && gc->client)
		{
			gc->own.guest_limit = limit;
			gc->client->SetMaxKbps(limit);
		}
		const uint32_t features = s.features;
		if(s.switching == gc->own.switching && s.mode == gc->own.mode && features == gc->own.features && s.pads == gc->own.pads
			&& s.pads_problem == gc->own.pads_problem)
			return;
		gc->own.switching = s.switching;
		gc->own.mode = s.mode;
		gc->own.features = features;
		gc->own.pads = s.pads;
		gc->own.pads_problem = s.pads_problem;
		// With the controllers it plugged in, and why there are none or why one is not what it is (the desktop's notices)
		gc->Event("{\"event\":\"modes\",\"mode\":" + std::to_string(s.mode) + ",\"switching\":" + std::to_string(s.switching)
			+ ",\"features\":" + std::to_string(features) + ",\"takesMic\":" + (gc->client && gc->client->TakesMic() ? "true" : "false")
			+ ",\"pads\":" + std::to_string(s.pads) + ",\"padsProblem\":" + Q(s.pads_problem) + "}");
	};
	cb.on_launch = [gc](uint8_t op, bool ok, const std::string &text) {
		gc->Event("{\"event\":\"launch\",\"op\":" + std::to_string(op) + ",\"ok\":" + (ok ? "true" : "false") + ",\"text\":" + Q(text)
			+ "}");
	};
	cb.on_games = [gc](const std::vector<GcGame> &games, const std::string &problem) {
		std::string j = "{\"event\":\"games\",\"games\":[";
		for(size_t i = 0; i < games.size(); i++)
			j += std::string(i ? "," : "") + "{\"appid\":" + std::to_string(games[i].appid) + ",\"name\":" + Q(games[i].name) + "}";
		gc->Event(j + "],\"problem\":" + Q(problem) + "}");
	};
}

void GcOwnCancel(ct_gc *gc)
{
	if(!gc)
		return;
	gc->own.cancelled = true;
	std::lock_guard<std::mutex> lock(gc->own.connect_mutex);
	if(gc->client && !gc->started)
		gc->client->CancelConnect();
}

extern "C" {

void ct_gc_set_quality(ct_gc *gc, int kbps, uint32_t codecs, int hdr, int match_screen)
{
	if(!gc || gc->started)
		return;
	GcHello &hello = gc->config.hello;
	hello.features &= ~static_cast<uint32_t>(kGcFeatureHevc | kGcFeatureAv1 | kGcFeatureHdr | kGcFeatureDisplayMatch);
	const uint32_t asked = codecs & static_cast<uint32_t>(kGcFeatureHevc | kGcFeatureAv1);
	hello.features |= asked | kGcFeatureMic; // the microphone, where it has one, as the desktop asks
	if(hdr && asked)
		hello.features |= kGcFeatureHdr;
	if(match_screen)
		hello.features |= kGcFeatureDisplayMatch;
	// The bit rate as the desktop's: Auto adapts between a floor and a ceiling for this picture,
	// starting where This computer's Auto would; a chosen one stays as it is
	const int h = hello.height;
	const int w = (h * 16 / 9 + 1) & ~1;
	const int fps = hello.fps;
	const int base = OwnBitrateFor(w, h, fps);
	const bool adaptive = kbps <= 0;
	gc->config.rate.adaptive = adaptive;
	gc->config.rate.max_kbps = static_cast<uint32_t>(adaptive ? OwnAutoMaxFor(w, h, fps) : std::clamp(kbps, 2000, 100000));
	gc->config.rate.start_kbps = adaptive ? static_cast<uint32_t>(base) : 0;
	gc->config.rate.min_kbps = static_cast<uint32_t>(std::clamp(base / 4, 2000, 6000));
	hello.kbps = adaptive ? static_cast<uint32_t>(base) : gc->config.rate.max_kbps;
}

int ct_gc_set_bitrate(ct_gc *gc, int kbps)
{
	if(!gc || !gc->started || !gc->client || !(gc->client->SharedFeatures() & kGcFeatureRate))
		return 0;
	const GcHello &hello = gc->config.hello;
	const int h = hello.height;
	const int w = (h * 16 / 9 + 1) & ~1;
	const int fps = hello.fps;
	const int base = OwnBitrateFor(w, h, fps);
	const bool adaptive = kbps <= 0;
	gc->client->SetChosenKbps(adaptive, static_cast<uint32_t>(std::clamp(base / 4, 2000, 6000)),
		static_cast<uint32_t>(adaptive ? OwnAutoMaxFor(w, h, fps) : std::clamp(kbps, 2000, 100000)),
		adaptive ? static_cast<uint32_t>(base) : 0);
	return 1;
}

void ct_gc_set_target(ct_gc *gc, const char *target_json)
{
	if(!gc || gc->started)
		return;
	GameComputerTarget t;
	const std::string j = target_json ? target_json : "";
	t.kind = OwnText(j, "kind");
	if(!t.kind.empty())
	{
		const std::string handle = OwnText(j, "handle");
		t.handle = handle.empty() ? static_cast<uint64_t>(OwnNumber(j, "handle", 0)) : std::strtoull(handle.c_str(), nullptr, 10);
		t.title = OwnText(j, "title");
		t.app = OwnText(j, "app");
		t.pid = static_cast<uint32_t>(OwnNumber(j, "pid", 0));
		t.token = OwnText(j, "token");
	}
	gc->config.hello.target = t; // an empty kind: its whole screen
}

void ct_gc_set_wake(ct_gc *gc, const char *macs)
{
	if(!gc || gc->started)
		return;
	gc->own.wake.clear();
	const std::string list = macs ? macs : "";
	size_t at = 0;
	while(at < list.size() && gc->own.wake.size() < kGameComputerMaxWake)
	{
		size_t end = list.find(',', at);
		if(end == std::string::npos)
			end = list.size();
		const std::string one = list.substr(at, end - at);
		std::array<uint8_t, 6> mac{};
		if(ParseMacAddress(one, mac))
			gc->own.wake.push_back(one);
		at = end + 1;
	}
}

void ct_gc_set_players(ct_gc *gc, int pads)
{
	if(gc && !gc->started)
		gc->config.hello.pads = static_cast<uint8_t>(std::clamp(pads, 1, static_cast<int>(kGameComputerMaxPads)));
}

void ct_gc_set_pads(ct_gc *gc, const ct_pad *pads, const int *kinds, size_t count)
{
	if(!gc || !pads || !count)
		return;
	if(count == 1)
	{
		ct_gc_set_pad(gc, &pads[0], kinds ? kinds[0] : CT_CONTROLLER_XBOX);
		return;
	}
	ctguest::RememberAll(gc, pads, kinds, count); // player 1 with the touchpad and motion of ct_gc_set_touches()
	if(!gc->started)
		return;
	// Shared with friends: the first is the host's own, mixed with the guests' (as ct_gc_set_pad)
	if(gc->share.load())
	{
		ct_gc_set_pad(gc, &pads[0], kinds ? kinds[0] : CT_CONTROLLER_XBOX);
		return;
	}
	std::vector<PadState> list;
	std::vector<uint8_t> kind_list;
	for(size_t i = 0; i < count && i < kGameComputerMaxPads; i++)
	{
		PadState s;
		s.buttons = pads[i].buttons;
		s.l2 = pads[i].l2;
		s.r2 = pads[i].r2;
		s.left_x = pads[i].left_x;
		s.left_y = pads[i].left_y;
		s.right_x = pads[i].right_x;
		s.right_y = pads[i].right_y;
		if(i == 0)
			ctguest::Extras(gc, s);
		list.push_back(s);
		kind_list.push_back(OwnKind(kinds ? kinds[i] : CT_CONTROLLER_XBOX));
	}
	gc->client->SetPads(list, kind_list);
}

uint32_t ct_gc_features(ct_gc *gc)
{
	return gc && gc->started ? gc->client->Features() : 0;
}

int ct_gc_takes_mic(ct_gc *gc)
{
	return gc && gc->started && gc->client->TakesMic() ? 1 : 0;
}

void ct_gc_set_mic(ct_gc *gc, int open, int muted)
{
	if(!gc)
		return;
	std::lock_guard<std::mutex> lock(gc->own.mic_mutex);
	gc->own.mic_open = open != 0;
	gc->own.mic_muted = muted != 0;
	if(!gc->own.mic_open || gc->own.mic_muted)
	{
		gc->own.mic_buf.clear();
		gc->own.mic_phase = 0;
	}
}

void ct_gc_mic(ct_gc *gc, const int16_t *pcm, size_t frames, int rate)
{
	if(!gc || !pcm || !frames || rate <= 0 || !gc->started || gc->ended)
		return;
	std::lock_guard<std::mutex> lock(gc->own.mic_mutex);
	GcOwn &o = gc->own;
	if(!o.mic_open || o.mic_muted || !gc->client->TakesMic())
		return;
	if(!o.mic_encoder)
	{
		// As the voice chat makes them (the desktop's microphone to a game computer): 48 kHz, one channel, 20 ms
		int err = 0;
		o.mic_encoder = opus_encoder_create(48000, 1, OPUS_APPLICATION_VOIP, &err);
		if(err != OPUS_OK)
		{
			o.mic_encoder = nullptr;
			return;
		}
		opus_encoder_ctl(o.mic_encoder, OPUS_SET_BITRATE(32000));
	}
	if(rate == 48000)
		o.mic_buf.insert(o.mic_buf.end(), pcm, pcm + frames);
	else
	{
		const double step = static_cast<double>(rate) / 48000.0;
		for(; o.mic_phase < static_cast<double>(frames - 1); o.mic_phase += step)
		{
			const size_t i = static_cast<size_t>(o.mic_phase);
			const double f = o.mic_phase - static_cast<double>(i);
			o.mic_buf.push_back(static_cast<int16_t>(pcm[i] * (1 - f) + pcm[i + 1] * f));
		}
		o.mic_phase -= static_cast<double>(frames - 1);
	}
	size_t at = 0;
	uint8_t packet[1500];
	while(o.mic_buf.size() - at >= 960)
	{
		const int n = opus_encode(o.mic_encoder, o.mic_buf.data() + at, 960, packet, sizeof(packet));
		if(n > 0)
			gc->client->SendMic(packet, static_cast<size_t>(n));
		at += 960;
	}
	o.mic_buf.erase(o.mic_buf.begin(), o.mic_buf.begin() + static_cast<std::ptrdiff_t>(at));
	if(o.mic_buf.size() > 48000)
		o.mic_buf.clear();
}

int ct_gc_list_games(ct_gc *gc)
{
	return gc && gc->started && gc->client->ListGames() ? 1 : 0;
}

int ct_gc_launch(ct_gc *gc, uint32_t appid)
{
	if(!gc || !gc->started)
		return 0;
	return gc->client->Launch(appid ? kGcLaunchGame : kGcLaunchBigPicture, appid) ? 1 : 0;
}

int ct_gc_targets(const char *address, const char *app_id, const char *pairing, uint32_t timeout_ms, char *out, size_t out_size,
	char *error, size_t error_size)
{
	Put("[]", out, out_size);
	Address to;
	GameComputerId id{};
	Key key{};
	if(!OwnPaired(address, app_id, pairing, to, id, key))
	{
		Put("This game computer is not paired here yet.", error, error_size);
		return 0;
	}
	std::vector<GameComputerTarget> targets;
	std::string why;
	if(!ListGameComputerTargets(to, id, key, targets, timeout_ms ? timeout_ms : 3000, &why))
	{
		Put(why == "not paired" ? "It does not know this app any more: pair it again." : "The game computer does not answer.", error,
			error_size);
		return 0;
	}
	std::string j = "[";
	for(size_t i = 0; i < targets.size(); i++)
		j += (i ? "," : "") + OwnTargetJson(targets[i]);
	j += "]";
	if(j.size() + 1 > out_size)
	{
		Put("The list is too long.", error, error_size);
		return 0;
	}
	Put(j, out, out_size);
	Put("", error, error_size);
	return 1;
}

int ct_gc_update(const char *address, const char *app_id, const char *pairing, char *text, size_t text_size)
{
	Put("", text, text_size);
	Address to;
	GameComputerId id{};
	Key key{};
	if(!OwnPaired(address, app_id, pairing, to, id, key))
		return -1;
	GcUpdateAnswer answer = GcUpdateAnswer::Cannot;
	std::string words, why;
	if(!AskGameComputerToUpdate(to, id, key, answer, words, 3000, &why))
		return why == "not paired" ? -1 : 0;
	Put(words, text, text_size);
	return static_cast<int>(answer);
}

} // extern "C"
