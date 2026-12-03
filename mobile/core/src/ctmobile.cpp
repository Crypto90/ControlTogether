// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "ctmobile.h"
#include "ctinternal.h"
#include "ctplay_internal.h"
#include "ctroom_internal.h"
#include "ctlive_internal.h"

#include <coplay/client.h>
#include <coplay/invite.h>
#include <coplay/meet.h>
#include <coplay/ownership.h>
#include <coplay/roomcode.h>
#include <coplay/skin.h>
#include <coplay/stun.h>
#include <coplay/supporter.h>

#include <opus.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>

#ifndef CTMOBILE_VERSION
#define CTMOBILE_VERSION "dev"
#endif

using namespace coplay;

namespace {

void Copy(const std::string &text, char *out, size_t size)
{
	if(!out || !size)
		return;
	const size_t n = std::min(text.size(), size - 1);
	std::memcpy(out, text.data(), n);
	out[n] = '\0';
}

size_t CopyOut(const std::string &text, char *out, size_t size)
{
	Copy(text, out, size);
	return text.size() + 1;
}

/** A JSON string, with the quotes. */
std::string Quote(const std::string &text)
{
	std::string out;
	out.reserve(text.size() + 2);
	out += '"';
	for(unsigned char c : text)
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
					char buf[8];
					std::snprintf(buf, sizeof(buf), "\\u%04x", c);
					out += buf;
				}
				else
					out += static_cast<char>(c);
		}
	}
	out += '"';
	return out;
}

const char *Bool(bool b) { return b ? "true" : "false"; }

const char *ModeName(MixMode mode)
{
	switch(mode)
	{
		case MixMode::Together: return "together";
		case MixMode::LastActive: return "turns";
		case MixMode::HostOnly: return "host";
		default: return "each";
	}
}

std::string Hex(const uint8_t *d, size_t n)
{
	static const char hex[] = "0123456789abcdef";
	std::string h;
	for(size_t i = 0; i < n; i++)
	{
		h += hex[d[i] >> 4];
		h += hex[d[i] & 15];
	}
	return h;
}

std::string BlobHex(const BlobRef &b) { return b.Valid() ? Hex(b.hash.data(), b.hash.size()) : std::string(); }

const char *PolicyName(TurnPolicy p)
{
	switch(p)
	{
		case TurnPolicy::HostPicks: return "host";
		case TurnPolicy::Turns: return "turns";
		default: return "pickup";
	}
}

std::string FormatJson(const PictureFormat &f)
{
	return "{\"codec\":" + std::to_string(static_cast<int>(f.codec)) + ",\"width\":" + std::to_string(f.width)
		+ ",\"height\":" + std::to_string(f.height) + ",\"fps\":" + std::to_string(f.fps) + "}";
}

std::string StateJson(const SessionState &s, const PictureState *picture)
{
	std::string j = "{";
	j += "\"you\":" + std::to_string(s.your_slot);
	j += ",\"mode\":\"" + std::string(ModeName(s.mix_mode)) + "\"";
	j += ",\"codec\":" + std::to_string(static_cast<int>(s.stream.codec));
	j += ",\"width\":" + std::to_string(s.stream.width);
	j += ",\"height\":" + std::to_string(s.stream.height);
	j += ",\"fps\":" + std::to_string(s.stream.fps);
	j += ",\"ps5\":" + std::string(Bool(s.stream.ps5));
	j += ",\"source\":" + std::to_string(static_cast<int>(s.stream.source));
	j += ",\"asleep\":" + std::string(Bool(s.stream.console_asleep));
	j += ",\"holder\":" + std::to_string(s.has_control ? static_cast<int>(s.control.holder) : -1);
	j += ",\"talkOnly\":" + std::string(Bool(s.stream.TalkOnly()));
	j += ",\"gcSwitching\":" + std::to_string(s.stream.gc_switching);
	j += ",\"gcModeForGuests\":" + std::to_string(s.stream.gc_mode_for_guests);
	j += ",\"desktop\":" + std::string(Bool(s.desktop));
	if(s.has_control)
	{
		const ControlState &c = s.control;
		j += ",\"control\":{\"policy\":\"" + std::string(PolicyName(c.policy)) + "\"";
		j += ",\"holder\":" + std::to_string(c.holder == kNoSlot ? -1 : static_cast<int>(c.holder));
		j += ",\"next\":" + std::to_string(c.next == kNoSlot ? -1 : static_cast<int>(c.next));
		j += ",\"turnMs\":" + std::to_string(c.turn_ms) + ",\"leftMs\":" + std::to_string(c.left_ms);
		j += ",\"mayPass\":" + std::string(Bool(c.flags & kControlMayPass));
		j += ",\"paused\":" + std::string(Bool(c.flags & kControlPaused));
		j += ",\"order\":[";
		for(size_t i = 0; i < c.order.size(); i++)
			j += (i ? "," : "") + std::to_string(c.order[i]);
		j += "]}";
	}
	if(picture)
	{
		j += ",\"picture\":{\"choice\":" + std::to_string(static_cast<int>(picture->choice));
		j += ",\"step\":" + std::to_string(static_cast<int>(picture->step));
		j += ",\"reason\":" + std::to_string(static_cast<int>(picture->reason));
		j += ",\"original\":" + FormatJson(picture->original) + ",\"smaller\":" + FormatJson(picture->smaller) + "}";
	}
	j += ",\"players\":[";
	bool first = true;
	for(const Participant &p : s.participants)
	{
		if(!first)
			j += ',';
		first = false;
		j += "{\"slot\":" + std::to_string(p.slot);
		j += ",\"name\":" + Quote(p.name);
		j += ",\"host\":" + std::string(Bool(p.flags & kParticipantHost));
		j += ",\"canControl\":" + std::string(Bool(p.flags & kParticipantCanControl));
		j += ",\"inControl\":" + std::string(Bool(p.flags & kParticipantInControl));
		j += ",\"mayWake\":" + std::string(Bool(p.flags & kParticipantMayWake));
		j += ",\"maySleep\":" + std::string(Bool(p.flags & kParticipantMaySleep));
		j += ",\"web\":" + std::string(Bool(p.flags & kParticipantWeb));
		j += ",\"supporter\":" + std::string(Bool(p.flags & kParticipantSupporter));
		j += ",\"keyMouse\":" + std::string(Bool(p.flags & kParticipantKeyMouse));
		j += ",\"controller\":" + std::to_string(static_cast<int>(p.controller));
		j += ",\"battery\":" + std::to_string(p.battery);
		j += ",\"player\":" + std::to_string(p.player);
		j += ",\"media\":" + std::to_string(p.media);
		j += ",\"avatar\":\"" + BlobHex(p.avatar) + "\"";
		// How their controller looks: a free colour, or a skin (its file arrives as a blob)
		j += ",\"look\":{\"kind\":" + std::to_string(static_cast<int>(p.look.kind));
		j += ",\"colour\":" + Quote(p.look.colour) + ",\"colourDs4\":" + Quote(p.look.colour_ds4);
		j += ",\"colourXb\":" + Quote(p.look.colour_xb);
		j += ",\"skin\":\"" + (p.look.kind == LookKind::Skin ? BlobHex(p.look.skin) : std::string()) + "\"}";
		j += "}";
	}
	j += "]}";
	return j;
}

uint64_t SteadyMs()
{
	return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count());
}

} // namespace

struct ct_session
{
	ct_callbacks cb{};
	ClientConfig config;
	/** Made by ct_session_connect(), so that what is set before (our picture) goes into its Hello. */
	std::unique_ptr<Client> client;
	std::atomic<bool> cancelled{false};
	bool started = false;
	PictureState picture;
	bool has_picture = false;

	std::mutex mutex; // what follows
	SessionState state;
	bool has_state = false;
	uint16_t rumble_seq = 0;
	bool rumble_seen = false;
	/** The console's effects as last handed on (the triggers, light, player lights, strengths). */
	Feedback feedback_applied;
	OpusDecoder *opus = nullptr;
	int opus_channels = 0;
	int opus_rate = 0;
	std::vector<int16_t> pcm;
	OpusDecoder *music = nullptr;
	std::map<uint8_t, OpusDecoder *> voices;

	// Our microphone: samples at 48 kHz waiting for a whole frame, and its encoder
	std::mutex mic_mutex;
	OpusEncoder *mic_encoder = nullptr;
	std::vector<int16_t> mic;
	double mic_phase = 0;
	bool mic_open = false;
	bool mic_muted = false;
	ctplay::VoiceGate mic_gate; // quiet stretches left out, as the desktop's voice chat

	// Statistics between two calls of ct_session_stats_json
	uint64_t stats_at = 0;
	uint64_t frames_at = 0;
	uint64_t bytes_at = 0;
	uint64_t dropped_at = 0;
	uint64_t fragments_at = 0;
	uint64_t nack_at = 0;
	uint64_t parity_at = 0;

	~ct_session()
	{
		if(opus)
			opus_decoder_destroy(opus);
		if(music)
			opus_decoder_destroy(music);
		for(auto &v : voices)
			opus_decoder_destroy(v.second);
		if(mic_encoder)
			opus_encoder_destroy(mic_encoder);
	}

	/** One Opus frame of music (stereo) or a voice (mono), at 48 kHz, decoded and handed on. */
	void Decode(OpusDecoder *&decoder, int channels, int stream, const uint8_t *data, size_t size)
	{
		if(!cb.audio)
			return;
		std::vector<int16_t> out;
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(!decoder)
			{
				int err = 0;
				decoder = opus_decoder_create(48000, channels, &err);
				if(err != OPUS_OK)
				{
					decoder = nullptr;
					return;
				}
			}
			out.resize(5760 * channels);
			const int frames = opus_decode(decoder, data, static_cast<opus_int32>(size), out.data(), 5760, 0);
			if(frames <= 0)
				return;
			out.resize(static_cast<size_t>(frames) * channels);
		}
		ctlive::Sound(stream == CT_STREAM_MUSIC ? CT_LIVE_ROOM_MUSIC : CT_LIVE_VOICE, stream - CT_STREAM_VOICE, out.data(), out.size() / channels, channels, 48000);
		cb.audio(cb.user, stream, out.data(), out.size() / channels, channels, 48000);
	}


	void OnState(const SessionState &s)
	{
		std::string json;
		int left = -1, right = -1;
		std::vector<std::string> effects;
		{
			std::lock_guard<std::mutex> lock(mutex);
			state = s;
			has_state = true;
			effects = ctinternal::FeedbackEvents(s.feedback, feedback_applied);
			if(!rumble_seen || s.feedback.rumble_seq != rumble_seq)
			{
				if(rumble_seen)
				{
					left = s.feedback.rumble_left;
					right = s.feedback.rumble_right;
				}
				rumble_seen = true;
				rumble_seq = s.feedback.rumble_seq;
			}
			json = StateJson(s, has_picture ? &picture : nullptr);
		}
		if(cb.state)
			cb.state(cb.user, json.c_str());
		if(left >= 0 && cb.rumble)
			cb.rumble(cb.user, left, right);
		for(const std::string &e : effects)
			if(cb.console)
				cb.console(cb.user, e.c_str());
	}

	void OnAudio(const uint8_t *data, size_t size)
	{
		if(!cb.audio)
			return;
		int channels = 2, rate = 48000;
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(has_state && state.audio.valid)
			{
				channels = std::max(1, std::min<int>(2, state.audio.channels));
				rate = state.audio.rate ? static_cast<int>(state.audio.rate) : 48000;
			}
			if(!opus || channels != opus_channels || rate != opus_rate)
			{
				if(opus)
					opus_decoder_destroy(opus);
				int err = 0;
				opus = opus_decoder_create(rate, channels, &err);
				if(err != OPUS_OK)
				{
					opus = nullptr;
					return;
				}
				opus_channels = channels;
				opus_rate = rate;
			}
			pcm.resize(5760 * channels);
			const int frames = opus_decode(opus, data, static_cast<opus_int32>(size), pcm.data(), 5760, 0);
			if(frames <= 0)
				return;
			pcm.resize(static_cast<size_t>(frames) * channels);
		}
		ctlive::Sound(CT_LIVE_GAME, 0, pcm.data(), pcm.size() / channels, channels, rate);
		cb.audio(cb.user, CT_STREAM_GAME, pcm.data(), pcm.size() / channels, channels, rate);
	}

	void OnVideoConfig(const uint8_t *data, size_t size)
	{
		if(!cb.video_config)
			return;
		int codec = 0, width = 0, height = 0;
		{
			std::lock_guard<std::mutex> lock(mutex);
			const StreamInfo &info = has_state ? state.stream : client->Welcome().stream;
			codec = static_cast<int>(info.codec);
			width = info.width;
			height = info.height;
		}
		ctlive::VideoConfig(this, [](void *p) { ct_session_request_keyframe(static_cast<ct_session *>(p)); }, codec, width, height, data, size);
		cb.video_config(cb.user, codec, width, height, data, size);
	}

	void OnMarks()
	{
		if(!cb.marks)
			return;
		const ChatMarks m = client->GetChatMarks();
		std::string j = "{\"read\":{";
		bool first = true;
		for(const auto &r : m.read)
		{
			j += std::string(first ? "" : ",") + "\"" + std::to_string(r.first) + "\":" + std::to_string(r.second);
			first = false;
		}
		j += "},\"reactions\":{";
		first = true;
		for(const auto &msg : m.reactions)
		{
			j += std::string(first ? "" : ",") + "\"" + std::to_string(msg.first) + "\":{";
			first = false;
			bool f2 = true;
			for(const auto &e : msg.second)
			{
				j += std::string(f2 ? "" : ",") + Quote(e.first) + ":[";
				f2 = false;
				for(size_t i = 0; i < e.second.size(); i++)
					j += (i ? "," : "") + std::to_string(e.second[i]);
				j += "]";
			}
			j += "}";
		}
		j += "},\"deleted\":[";
		first = true;
		for(uint32_t seq : m.deleted)
		{
			j += (first ? "" : ",") + std::to_string(seq);
			first = false;
		}
		j += "]}";
		cb.marks(cb.user, j.c_str());
	}

	/** A player's picture or a link preview's picture has arrived. */
	void OnBlob(const BlobRef &ref, bool chat_image)
	{
		if(!cb.blob)
			return;
		BlobData data = chat_image ? client->ChatImage(ref.hash) : client->Avatar(ref.hash);
		if(data && !data->empty())
			cb.blob(cb.user, BlobHex(ref).c_str(), data->data(), data->size());
	}

	MusicNow music_now;
	std::string music_list_json = "[]";
	uint16_t music_list_total = 0;
	uint32_t music_list_id = 0;

	void SendMusic()
	{
		if(!cb.music)
			return;
		std::string j;
		{
			std::lock_guard<std::mutex> lock(mutex);
			const MusicNow &m = music_now;
			j = "{\"kind\":" + std::to_string(m.kind) + ",\"playing\":" + Bool(m.playing);
			j += ",\"track\":" + std::to_string(m.track) + ",\"positionMs\":" + std::to_string(m.position_ms);
			j += ",\"durationMs\":" + std::to_string(m.duration_ms) + ",\"title\":" + Quote(m.title);
			j += ",\"artist\":" + Quote(m.artist) + ",\"album\":" + Quote(m.album);
			j += ",\"cover\":\"" + BlobHex(m.cover) + "\",\"index\":" + std::to_string(m.index) + ",\"count\":" + std::to_string(m.count);
			j += ",\"guestsControl\":" + std::string(Bool(m.guests_control)) + ",\"guestsPlay\":" + Bool(m.guests_play);
			j += ",\"dj\":" + std::to_string(m.dj) + ",\"jam\":" + Quote(m.jam);
			j += ",\"list\":" + music_list_json + ",\"listTotal\":" + std::to_string(music_list_total);
			j += ",\"listId\":" + std::to_string(music_list_id) + "}";
		}
		cb.music(cb.user, j.c_str());
	}

	void OnMusicList(const BlobRef &ref)
	{
		BlobData data = client->Avatar(ref.hash);
		if(!data)
			return;
		std::vector<MusicListEntry> entries;
		uint16_t total = 0;
		if(!ReadMusicList(data->data(), data->size(), entries, total))
			return;
		std::string j = "[";
		for(size_t i = 0; i < entries.size(); i++)
		{
			j += std::string(i ? "," : "") + "{\"title\":" + Quote(entries[i].title) + ",\"artist\":" + Quote(entries[i].artist);
			j += ",\"durationMs\":" + std::to_string(entries[i].duration_ms) + "}";
		}
		j += "]";
		{
			std::lock_guard<std::mutex> lock(mutex);
			music_list_json = j;
			music_list_total = total;
			music_list_id = MusicListId(ref);
		}
		SendMusic();
	}

	void OnPicture(const PictureState &p)
	{
		std::string json;
		{
			std::lock_guard<std::mutex> lock(mutex);
			picture = p;
			has_picture = true;
			if(!has_state)
				return;
			json = StateJson(state, &picture);
		}
		if(cb.state)
			cb.state(cb.user, json.c_str());
	}

	void OnChat(const ChatMessage &m)
	{
		if(!cb.chat)
			return;
		uint8_t you = 0;
		{
			std::lock_guard<std::mutex> lock(mutex);
			you = state.your_slot;
		}
		std::string j = "{\"seq\":" + std::to_string(m.seq);
		j += ",\"up\":" + std::to_string(m.up_id);
		j += ",\"slot\":" + std::to_string(m.slot);
		j += ",\"name\":" + Quote(m.name);
		j += ",\"text\":" + Quote(m.text);
		j += ",\"time\":" + std::to_string(m.time_ms);
		j += ",\"history\":" + std::string(Bool(m.flags & kChatHistory));
		j += ",\"own\":" + std::string(Bool(m.slot == you && m.slot != 0));
		j += ",\"reply\":" + std::to_string(m.reply);
		if(m.embed.Valid())
		{
			j += ",\"embed\":{\"url\":" + Quote(m.embed.url) + ",\"site\":" + Quote(m.embed.site);
			j += ",\"title\":" + Quote(m.embed.title) + ",\"description\":" + Quote(m.embed.description);
			j += ",\"image\":\"" + BlobHex(m.embed.image) + "\"}";
		}
		j += "}";
		cb.chat(cb.user, j.c_str());
	}
};

extern "C" {

void ct_http_answer(void *answer, int status, const char *body, size_t size)
{
	auto *response = static_cast<HttpResponse *>(answer);
	if(!response)
		return;
	response->status = status;
	response->body.assign(body ? body : "", body ? size : 0);
}

int ct_invite_read(const char *text, char *host_name, size_t host_name_size, char *console, size_t console_size)
{
	Invite invite;
	if(!text || !DecodeInvite(text, invite, nullptr))
		return 0;
	Copy(invite.host_name, host_name, host_name_size);
	Copy(invite.console, console, console_size);
	return 1;
}

ct_session *ct_session_new(const char *invite_text, const char *name, uint64_t player_id, int controller,
	const ct_callbacks *callbacks, char *error, size_t error_size)
{
	Invite invite;
	std::string why;
	if(!invite_text || !DecodeInvite(invite_text, invite, &why))
	{
		Copy(why.empty() ? "This is not an invite." : why, error, error_size);
		return nullptr;
	}
	auto *s = new ct_session;
	if(callbacks)
		s->cb = *callbacks;
	ClientConfig &c = s->config;
	c.invite = invite;
	c.name = name && *name ? name : "Guest";
	c.player_id = player_id;
	c.controller = ControllerKindFromWire(static_cast<uint8_t>(std::max(0, controller)));
	c.want = kWantVideo | kWantAudio | kWantVoice | kWantMusic | kWantCams;
	if(s->cb.haptics)
		c.want |= kWantHaptics; // the DualSense's haptics, where the app plays them
	if(s->cb.http_post)
	{
		c.meet.url = MeetUrlFromInvite(invite.meet);
		ct_callbacks cb = s->cb;
		c.meet.post = [cb](const HttpRequest &request, HttpResponse &response, std::string *err) {
			const int got = cb.http_post(cb.user, &response, request.url.c_str(), request.body.c_str(), request.timeout_ms);
			if(!got && err)
				*err = "The meeting point did not answer.";
			return got != 0;
		};
		c.meet.stun_servers = DefaultStunServers();
	}
	c.on_waiting = [s] {
		if(s->cb.waiting)
			s->cb.waiting(s->cb.user);
	};
	return s;
}

int ct_session_connect(ct_session *s, char *error, size_t error_size)
{
	if(!s)
		return 0;
	if(s->cancelled)
	{
		Copy("Cancelled.", error, error_size);
		return 0;
	}
	if(!s->client)
		s->client = std::make_unique<Client>(s->config);
	if(s->cancelled)
		s->client->CancelConnect();
	std::string why;
	if(!s->client->Connect(&why))
	{
		Copy(why.empty() ? "The host could not be reached." : why, error, error_size);
		return 0;
	}
	return 1;
}

void ct_session_cancel(ct_session *s)
{
	if(s)
	{
		s->cancelled = true;
		if(s->client)
			s->client->CancelConnect();
	}
}

void ct_session_start(ct_session *s)
{
	if(!s || s->started || !s->client || !s->client->IsConnected())
		return;
	s->started = true;
	ClientCallbacks cb;
	cb.on_state = [s](const SessionState &state) { s->OnState(state); };
	cb.on_video_config = [s](const uint8_t *d, size_t n) { s->OnVideoConfig(d, n); };
	cb.on_video_frame = [s](const AssembledFrame &f) {
		ctlive::VideoFrame(s, [](void *p) { ct_session_request_keyframe(static_cast<ct_session *>(p)); }, f.data.data(), f.data.size(), f.key);
		if(s->cb.video_frame)
			s->cb.video_frame(s->cb.user, f.data.data(), f.data.size(), f.key ? 1 : 0, f.frame_seq);
	};
	cb.on_audio = [s](const uint8_t *d, size_t n) { s->OnAudio(d, n); };
	cb.on_haptics = [s](const uint8_t *d, size_t n) { ctinternal::HapticsOut(s->cb, d, n); };
	cb.on_chat = [s](const ChatMessage &m) { s->OnChat(m); };
	cb.on_chat_marks = [s] { s->OnMarks(); };
	cb.on_avatar = [s](const BlobRef &b) { s->OnBlob(b, false); };
	cb.on_skin = [s](const BlobRef &b) { s->OnBlob(b, false); };
	cb.on_inputs = [s](const InputsSnapshot &in) {
		if(!s->cb.inputs)
			return;
		auto one = [](const PlayerInput &p) {
			return "\"buttons\":" + std::to_string(p.buttons) + ",\"l2\":" + std::to_string(p.l2) + ",\"r2\":" + std::to_string(p.r2)
				+ ",\"lx\":" + std::to_string(p.left_x) + ",\"ly\":" + std::to_string(p.left_y)
				+ ",\"rx\":" + std::to_string(p.right_x) + ",\"ry\":" + std::to_string(p.right_y);
		};
		std::string j = "{\"combined\":{" + one(in.combined) + "},\"players\":[";
		for(size_t i = 0; i < in.players.size(); i++)
			j += std::string(i ? "," : "") + "{\"slot\":" + std::to_string(in.players[i].slot) + "," + one(in.players[i]) + "}";
		j += "]}";
		s->cb.inputs(s->cb.user, j.c_str());
	};
	cb.on_chat_image = [s](const BlobRef &b) { s->OnBlob(b, true); };
	cb.on_picture = [s](const PictureState &p) { s->OnPicture(p); };
	cb.on_cam_frame = [s](uint8_t slot, const std::vector<uint8_t> &jpeg) {
		if(s->cb.cam)
			s->cb.cam(s->cb.user, slot, jpeg.data(), jpeg.size());
	};
	cb.on_music_now = [s](const MusicNow &m) {
		{
			std::lock_guard<std::mutex> lock(s->mutex);
			s->music_now = m;
		}
		s->SendMusic();
	};
	cb.on_music_cover = [s](const BlobRef &b) { s->OnBlob(b, false); };
	cb.on_music_list = [s](const BlobRef &b) { s->OnMusicList(b); };
	cb.on_music = [s](const uint8_t *d, size_t n) { s->Decode(s->music, 2, CT_STREAM_MUSIC, d, n); };
	cb.on_voice = [s](uint8_t slot, const uint8_t *d, size_t n) {
		OpusDecoder *&decoder = s->voices[slot]; // a new speaker gets a decoder of their own
		s->Decode(decoder, 1, CT_STREAM_VOICE + slot, d, n);
	};
	cb.on_disconnected = [s](DisconnectReason reason) {
		if(!s->cb.ended)
			return;
		int r = CT_END_HOST_ENDED;
		switch(reason)
		{
			case DisconnectReason::HostEnded: r = CT_END_HOST_ENDED; break;
			case DisconnectReason::Kicked: r = CT_END_REMOVED; break;
			case DisconnectReason::Timeout: r = CT_END_LOST; break;
			case DisconnectReason::HostReconnecting: r = CT_END_HOST_RECONNECTING; break;
		}
		s->cb.ended(s->cb.user, r);
	};
	s->client->Start(cb);
}

void ct_session_set_pad(ct_session *s, const ct_pad *pad)
{
	if(!s || !pad || !s->client)
		return;
	s->client->SetInput(ctplay::Pad(*pad)); // the touchpad's fingers too (Touchpad from the D-pad)
}

void ct_session_set_mic(ct_session *s, int open, int muted)
{
	if(!s || !s->client)
		return;
	{
		std::lock_guard<std::mutex> lock(s->mic_mutex);
		s->mic_open = open != 0;
		s->mic_muted = muted != 0;
		s->mic.clear();
	}
	uint8_t media = s->client->Media() & ~static_cast<uint8_t>(kMediaVoice | kMediaMuted);
	if(open)
		media |= kMediaVoice | (muted ? kMediaMuted : 0);
	s->client->SetMedia(media);
}

void ct_session_mic(ct_session *s, const int16_t *pcm, size_t frames, int rate)
{
	if(!s || !pcm || !frames || rate <= 0 || !s->client)
		return;
	std::lock_guard<std::mutex> lock(s->mic_mutex);
	if(!s->mic_open || s->mic_muted || !s->client->IsConnected())
		return;
	ctlive::Sound(CT_LIVE_MIC, 0, pcm, frames, 1, rate);
	if(!s->mic_encoder)
	{
		int err = 0;
		s->mic_encoder = opus_encoder_create(48000, 1, OPUS_APPLICATION_VOIP, &err);
		if(err != OPUS_OK)
		{
			s->mic_encoder = nullptr;
			return;
		}
		opus_encoder_ctl(s->mic_encoder, OPUS_SET_BITRATE(32000)); // as the desktop app's voice chat
	}
	// To 48 kHz (linear: a voice, not music)
	if(rate == 48000)
		s->mic.insert(s->mic.end(), pcm, pcm + frames);
	else
	{
		const double step = static_cast<double>(rate) / 48000.0;
		for(; s->mic_phase < static_cast<double>(frames - 1); s->mic_phase += step)
		{
			const size_t i = static_cast<size_t>(s->mic_phase);
			const double f = s->mic_phase - i;
			s->mic.push_back(static_cast<int16_t>(pcm[i] * (1 - f) + pcm[i + 1] * f));
		}
		s->mic_phase -= static_cast<double>(frames - 1);
	}
	// Whole 20 ms frames go out
	size_t at = 0;
	uint8_t packet[1500];
	while(s->mic.size() - at >= 960)
	{
		if(s->mic_gate.Pass(s->mic.data() + at, 960))
		{
			const int n = opus_encode(s->mic_encoder, s->mic.data() + at, 960, packet, sizeof(packet));
			if(n > 2) // more than Opus' own way of saying "silence"
				s->client->SendVoice(packet, static_cast<size_t>(n));
		}
		at += 960;
	}
	s->mic.erase(s->mic.begin(), s->mic.begin() + static_cast<std::ptrdiff_t>(at));
}

void ct_session_set_controller(ct_session *s, int controller)
{
	if(s && s->client)
		s->client->SetController(ControllerKindFromWire(static_cast<uint8_t>(std::max(0, controller))));
}

void ct_session_set_battery(ct_session *s, int battery)
{
	if(!s || !s->client)
		return;
	uint8_t b = kBatteryUnknown;
	if(battery == 200)
		b = kBatteryWired;
	else if(battery >= 0 && battery <= 100)
		b = static_cast<uint8_t>(battery);
	s->client->SetBattery(b);
}

uint32_t ct_session_chat(ct_session *s, const char *text)
{
	if(!s || !text || !*text || !s->client)
		return 0;
	return s->client->SendChat(text, ChatEmbed{}, {});
}

void ct_session_chat_read(ct_session *s, uint32_t seq)
{
	if(s && s->client)
		s->client->SetChatRead(seq);
}

int ct_session_set_network(ct_session *s, int meet, const char *stun)
{
	if(!s || s->client)
		return 0;
	if(!meet)
	{
		s->config.meet = MeetConfig{}; // the invite's address only
		return 1;
	}
	const std::string text = stun ? stun : "";
	if(text.empty())
		s->config.meet.stun_servers = DefaultStunServers();
	else if(text == "off")
		s->config.meet.stun_servers.clear();
	else
	{
		StunServer server;
		if(!ParseStunServer(text, server) || server.host.empty())
			return 0;
		s->config.meet.stun_servers = { server };
	}
	return 1;
}

void ct_session_set_controller_only(ct_session *s, int on)
{
	if(!s || s->client)
		return;
	// As the desktop's "With my controller only": the haptics stay, where the app plays them
	const uint8_t haptics = s->cb.haptics ? kWantHaptics : 0;
	s->config.want = on ? haptics : static_cast<uint8_t>(kWantVideo | kWantAudio | kWantVoice | kWantMusic | kWantCams | haptics);
}

void ct_session_set_avatar(ct_session *s, const uint8_t *data, size_t size)
{
	if(!s || s->client)
		return; // only before joining: it goes in the Hello
	if(data && size && size <= kMaxAvatarSize)
		s->config.avatar.assign(data, data + size);
	else
		s->config.avatar.clear();
}

void ct_session_set_picture(ct_session *s, int choice)
{
	if(!s || !s->client)
		return;
	PictureRequest r = s->client->PictureWanted();
	r.choice = choice == 1 ? PictureChoice::Original : choice == 2 ? PictureChoice::Smaller : PictureChoice::Auto;
	s->client->SetPicture(r);
}

void ct_session_pass_control(ct_session *s, int slot)
{
	if(s && s->client && slot >= 0 && slot < 255)
		s->client->PassControl(static_cast<uint8_t>(slot));
}

void ct_session_end_turn(ct_session *s)
{
	if(s && s->client)
		s->client->EndTurn();
}

void ct_session_switch_mode(ct_session *s, int mode)
{
	if(s && s->client && (mode == 1 || mode == 2))
		s->client->RequestModeSwitch(static_cast<uint8_t>(mode));
}

uint32_t ct_session_chat_reply(ct_session *s, const char *text, uint32_t reply_seq)
{
	if(!s || !text || !*text || !s->client)
		return 0;
	return s->client->SendChat(text, ChatEmbed{}, {}, reply_seq);
}

void ct_session_react(ct_session *s, uint32_t seq, const char *emoji, int on)
{
	if(s && s->client && emoji && ValidReaction(emoji))
		s->client->React(seq, emoji, on != 0);
}

void ct_session_chat_delete(ct_session *s, uint32_t seq)
{
	if(s && s->client)
		s->client->DeleteChat(seq);
}

void ct_session_set_camera(ct_session *s, int on)
{
	if(!s || !s->client)
		return;
	uint8_t media = s->client->Media() & ~static_cast<uint8_t>(kMediaCamera);
	if(on)
		media |= kMediaCamera;
	s->client->SetMedia(media);
}

void ct_session_cam(ct_session *s, const uint8_t *jpeg, size_t size)
{
	if(s && s->client && jpeg && size && (s->client->Media() & kMediaCamera))
		s->client->SendCamFrame(jpeg, size);
}

void ct_session_music(ct_session *s, int action, uint32_t track, uint32_t position_ms)
{
	if(!s || !s->client || action < 1 || action > 7)
		return;
	if(action == kMusicPlayIndex || action == kMusicPlayNext)
	{
		// A song of the host's list: named by the list's name and the song's place in it (from 0)
		uint32_t list = 0;
		{
			std::lock_guard<std::mutex> lock(s->mutex);
			list = s->music_list_id;
		}
		s->client->SendMusicControl(static_cast<uint8_t>(action), list, track);
		return;
	}
	s->client->SendMusicControl(static_cast<uint8_t>(action), track, position_ms);
}

void ct_session_request_keyframe(ct_session *s)
{
	if(s && s->client)
		s->client->RequestKeyframe();
}

void ct_session_wake(ct_session *s)
{
	if(s && s->client)
		s->client->RequestWake();
}

size_t ct_session_state_json(ct_session *s, char *out, size_t size)
{
	if(!s)
		return CopyOut("{}", out, size);
	std::lock_guard<std::mutex> lock(s->mutex);
	return CopyOut(s->has_state ? StateJson(s->state, s->has_picture ? &s->picture : nullptr) : std::string("{}"), out, size);
}

size_t ct_session_stats_json(ct_session *s, char *out, size_t size)
{
	if(!s || !s->client)
		return CopyOut("{}", out, size);
	const ClientStats st = s->client->Stats();
	const uint64_t now = SteadyMs();
	double fps = 0, kbps = 0;
	uint64_t lost = 0;
	{
		std::lock_guard<std::mutex> lock(s->mutex);
		const uint64_t dt = s->stats_at ? now - s->stats_at : 0;
		if(dt > 0)
		{
			fps = (st.video.frames_delivered - s->frames_at) * 1000.0 / dt;
			kbps = (st.bytes_received - s->bytes_at) * 8.0 / dt;
			lost = st.video.frames_dropped - s->dropped_at;
		}
		s->stats_at = now;
		s->frames_at = st.video.frames_delivered;
		s->bytes_at = st.bytes_received;
		s->dropped_at = st.video.frames_dropped;
	}
	// Loss before repairs (asked for again, or made again from parity), of what came: -1 while nothing came
	double loss = -1;
	{
		std::lock_guard<std::mutex> lock(s->mutex);
		const uint64_t missed = (st.video.nack_fragments - s->nack_at) + (st.video.parity_recovered - s->parity_at);
		const uint64_t came = st.video.fragments - s->fragments_at;
		if(came + missed > 0 && s->fragments_at)
			loss = 100.0 * static_cast<double>(missed) / static_cast<double>(came + missed);
		s->nack_at = st.video.nack_fragments;
		s->parity_at = st.video.parity_recovered;
		s->fragments_at = st.video.fragments;
	}
	char buf[320];
	std::snprintf(buf, sizeof(buf), "{\"rtt\":%u,\"fps\":%.1f,\"kbps\":%.0f,\"lost\":%llu,\"recovered\":%llu,\"loss\":%.2f}",
		st.rtt_ms, fps, kbps, static_cast<unsigned long long>(lost),
		static_cast<unsigned long long>(st.video.parity_recovered), loss);
	return CopyOut(buf, out, size);
}

int ct_session_free_resting(ct_session *s)
{
	if(!s)
		return 0;
	// Only where the host lets this guest: our own player's maySleep in the state
	bool may = false;
	if(s->client && s->client->IsConnected())
	{
		std::lock_guard<std::mutex> lock(s->mutex);
		if(s->has_state)
			for(const Participant &p : s->state.participants)
				if(p.slot == s->state.your_slot)
					may = (p.flags & kParticipantMaySleep) != 0;
	}
	if(may)
	{
		s->client->CancelConnect();
		s->client->Stop(true); // the goodbye asks for rest; ct_session_free's own then sends nothing
	}
	ct_session_free(s);
	return may ? 1 : 0;
}

void ct_session_free(ct_session *s)
{
	if(!s)
		return;
	ctlive::SourceGone(s);
	if(s->client)
	{
		s->client->CancelConnect();
		s->client->Stop();
		s->client.reset();
	}
	ctlive::SourceFreed(s);
	delete s;
}

int ct_room_code_alias(const char *digits, char *id_hex, size_t id_size, uint8_t alias[64])
{
	if(!digits || !alias)
		return 0;
	std::string clean;
	for(const char *p = digits; *p; p++)
		if(*p >= '0' && *p <= '9')
			clean += *p;
	if(clean.size() != 12)
		return 0;
	const friends::CodeAlias a = RoomCodeAlias(clean);
	static const char hex[] = "0123456789abcdef";
	std::string h;
	for(uint8_t b : a.id)
	{
		h += hex[b >> 4];
		h += hex[b & 15];
	}
	Copy(h, id_hex, id_size);
	std::memcpy(alias, a.id.data(), 32);
	std::memcpy(alias + 32, a.key.data(), 32);
	return 1;
}

static bool FromBase64Url(const std::string &in, std::vector<uint8_t> &out)
{
	auto value = [](char c) -> int {
		if(c >= 'A' && c <= 'Z') return c - 'A';
		if(c >= 'a' && c <= 'z') return c - 'a' + 26;
		if(c >= '0' && c <= '9') return c - '0' + 52;
		if(c == '-' || c == '+') return 62;
		if(c == '_' || c == '/') return 63;
		return -1;
	};
	uint32_t acc = 0;
	int bits = 0;
	for(char c : in)
	{
		if(c == '=')
			break;
		const int v = value(c);
		if(v < 0)
			return false;
		acc = (acc << 6) | static_cast<uint32_t>(v);
		bits += 6;
		if(bits >= 8)
		{
			bits -= 8;
			out.push_back(static_cast<uint8_t>((acc >> bits) & 0xff));
		}
	}
	return true;
}

int ct_room_code_open(const uint8_t alias[64], const char *sealed, char *invite, size_t invite_size)
{
	if(!alias || !sealed)
		return 0;
	friends::CodeAlias a;
	std::memcpy(a.id.data(), alias, 32);
	std::memcpy(a.key.data(), alias + 32, 32);
	std::vector<uint8_t> raw;
	if(!FromBase64Url(sealed, raw))
		return 0;
	std::string app, web;
	if(!OpenRoomCode(a, friends::Bytes(raw.begin(), raw.end()), app, web))
		return 0;
	Copy(app, invite, invite_size);
	return 1;
}

void ct_session_key_mouse(ct_session *s, int buttons, int move_x, int move_y, int wheel_y, int wheel_x,
	const uint8_t *keys, size_t key_count, int absolute, int x, int y)
{
	if(!s || !s->client || !s->client->IsConnected())
		return;
	KeyMouseState k;
	k.buttons = static_cast<uint8_t>(buttons);
	k.move_x = move_x;
	k.move_y = move_y;
	k.wheel_y = wheel_y;
	k.wheel_x = wheel_x;
	for(size_t i = 0; keys && i < key_count && i < KeyMouseState::kMaxKeys; i++)
		k.keys.push_back(keys[i]);
	k.absolute = absolute != 0;
	k.x = static_cast<uint16_t>(std::max(0, std::min(65535, x)));
	k.y = static_cast<uint16_t>(std::max(0, std::min(65535, y)));
	s->client->SetKeyMouse(k);
}

int ct_session_set_look(ct_session *s, int kind, const char *colour, const char *colour_ds4, const char *colour_xb,
	const uint8_t *skin, size_t skin_size)
{
	if(!s || s->client)
		return 0;
	PlayerLook look;
	std::vector<uint8_t> file;
	switch(kind)
	{
		case CT_LOOK_NONE:
			break;
		case CT_LOOK_COLOUR:
		case CT_LOOK_COLOURS:
			look.kind = kind == CT_LOOK_COLOUR ? LookKind::Colour : LookKind::Colours;
			look.colour = CleanLookColour(colour ? colour : "");
			if(look.colour.empty())
				return 0;
			if(kind == CT_LOOK_COLOURS)
			{
				look.colour_ds4 = CleanLookColour(colour_ds4 ? colour_ds4 : "");
				look.colour_xb = CleanLookColour(colour_xb ? colour_xb : "");
			}
			break;
		case CT_LOOK_SKIN:
			if(!skin || !skin_size)
				return 0;
			look.kind = LookKind::Skin;
			file.assign(skin, skin + skin_size);
			break;
		default:
			return 0;
	}
	s->config.look = look;
	s->config.skin = std::move(file);
	return 1;
}

void ct_session_set_supporter(ct_session *s, const char *key)
{
	if(s && !s->client)
		s->config.supporter_key = key ? key : "";
}

void ct_session_set_ownership(ct_session *s, const char *proof, const uint8_t installation_key[32])
{
	if(!s || s->client)
		return;
	s->config.ownership_proof = proof ? proof : "";
	s->config.has_installation_key = installation_key != nullptr && s->config.ownership_proof.size() > 0;
	if(s->config.has_installation_key)
		std::copy(installation_key, installation_key + 32, s->config.installation_key.begin());
}

int64_t UnixNow()
{
	return static_cast<int64_t>(std::chrono::duration_cast<std::chrono::seconds>(
		std::chrono::system_clock::now().time_since_epoch()).count());
}

int ct_supporter_check(const char *key, int64_t *until, char *why, size_t why_size)
{
	SupporterKey read;
	const SupporterCheck check = CheckSupporterKey(key ? key : "", CTMOBILE_SUPPORTER_PUBKEY, UnixNow(), {}, &read);
	if(until)
		*until = read.expires;
	Copy(check == SupporterCheck::Valid ? "" : SupporterCheckText(check), why, why_size);
	return check == SupporterCheck::Valid ? 1 : 0;
}

int ct_installation_new(uint8_t seed[32], char *public_text, size_t public_size)
{
	InstallationPrivateKey priv{};
	InstallationPublicKey pub{};
	if(!seed || !GenerateInstallationKey(priv, pub))
		return 0;
	std::copy(priv.begin(), priv.end(), seed);
	Copy(InstallationKeyToText(pub), public_text, public_size);
	return 1;
}

int ct_installation_public(const uint8_t seed[32], char *public_text, size_t public_size)
{
	if(!seed)
		return 0;
	InstallationPrivateKey priv{};
	std::copy(seed, seed + 32, priv.begin());
	InstallationPublicKey pub{};
	if(!InstallationPublicFromPrivate(priv, pub))
		return 0;
	Copy(InstallationKeyToText(pub), public_text, public_size);
	return 1;
}

int ct_proof_pick(const char *proofs, const uint8_t seed[32], const char *skin_id, char *out, size_t out_size)
{
	char mine[64] = "";
	if(!proofs || !skin_id || !ct_installation_public(seed, mine, sizeof(mine)))
		return 0;
	const std::string all = proofs;
	const int64_t now = UnixNow();
	size_t at = 0;
	while(at <= all.size())
	{
		size_t end = all.find('\n', at);
		if(end == std::string::npos)
			end = all.size();
		std::string line = all.substr(at, end - at);
		while(!line.empty() && (line.back() == '\r' || line.back() == ' '))
			line.pop_back();
		OwnershipProof proof;
		if(!line.empty() && CheckOwnershipProof(line, CTMOBILE_PROOF_PUBKEY, now, &proof) == OwnershipCheck::Valid
			&& proof.installation == mine && proof.kind == "skin" && proof.id == skin_id)
		{
			Copy(line, out, out_size);
			return 1;
		}
		at = end + 1;
	}
	return 0;
}

int ct_skin_check(const uint8_t *data, size_t size)
{
	if(!data || !size || size > kMaxSkinSize)
		return 0;
	const std::vector<uint8_t> file(data, data + size);
	return CheckSkinFile(file, CTMOBILE_SKIN_PUBKEY) == SkinCheck::Valid ? 1 : 0;
}

void ct_session_want_inputs(ct_session *s, int on)
{
	if(!s)
		return;
	const uint32_t want = on ? (s->config.want | kWantInputs) : (s->config.want & ~kWantInputs);
	s->config.want = static_cast<uint8_t>(want);
	if(s->client && s->client->IsConnected())
		s->client->SetWant(s->config.want);
}

int ct_stun_check(const char *stun)
{
	const std::string text = stun ? stun : "";
	if(text.empty() || text == "off")
		return 1;
	StunServer server;
	return ParseStunServer(text, server) && !server.host.empty() ? 1 : 0;
}

const char *ct_version(void)
{
	return CTMOBILE_VERSION;
}

} // extern "C"

// For the room's extras (ctroom_internal.h)
namespace ctinternal {

Client *SessionClient(ct_session *s) { return s ? s->client.get() : nullptr; }
const ct_callbacks &SessionAppCallbacks(ct_session *s) { return s->cb; }

MusicNow SessionMusicNow(ct_session *s)
{
	if(!s)
		return MusicNow();
	std::lock_guard<std::mutex> lock(s->mutex);
	return s->music_now;
}

int SessionSlot(ct_session *s)
{
	if(!s)
		return -1;
	std::lock_guard<std::mutex> lock(s->mutex);
	return s->has_state ? static_cast<int>(s->state.your_slot) : -1;
}

} // namespace ctinternal

// ------------------------------------------------------------------ going live (ctlive.h)

extern "C" {

void ct_session_set_live(ct_session *s, int live, int leave_me_out)
{
	if(!s || !s->client)
		return;
	uint8_t media = s->client->Media() & ~static_cast<uint8_t>(kMediaLive | kMediaNoStreams);
	if(live)
		media |= kMediaLive;
	if(leave_me_out)
		media |= kMediaNoStreams;
	s->client->SetMedia(media);
}

void ct_session_set_twitch(ct_session *s, const char *login)
{
	if(s && s->client)
		s->client->SetTwitch(login && ctlive::TwitchLogin(login) ? login : "");
}

} // extern "C"
