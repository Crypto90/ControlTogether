// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "ctmobile.h"
#include "ctinternal.h"
#include "ctroom_internal.h"
#include "ctclip_internal.h"
#include "ctlive_internal.h"
#include "ctguest_internal.h"
#include "ctemotes.h"
#include "ctnight_internal.h"
#include "ctqueue_internal.h"

#include <coplay/client.h>
#include <coplay/invite.h>
#include <coplay/meet.h>
#include <coplay/entrances.h>
#include <coplay/nameplates.h>
#include <coplay/ownership.h>
#include <coplay/roomcode.h>
#include <coplay/skin.h>
#include <coplay/emotepack.h>
#include <coplay/nameplateart.h>
#include <coplay/stun.h>
#include <coplay/supporter.h>

#include <opus.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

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
	// What the host lets us do (from 1.4.1): the webcam off and the chat closed where not; from a streamer's viewer queue
	j += ",\"rights\":{\"camera\":" + std::string(Bool(!(s.rights & kRightNoCamera))) + ",\"chat\":" + Bool(!(s.rights & kRightNoChat))
		+ ",\"queue\":" + Bool(s.rights & kRightFromQueue) + "}";
	// Who runs the host's viewer queue for their stream (from 1.4.2 hosts), 0 the host itself (ctroom.h)
	j += ",\"queueManager\":" + std::to_string(s.queue_manager);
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
		// May put the console to rest when leaving (from 0.8.1 the last one out)
		// What the media says, in words: live right now, muted by the host, left out of streams
		j += ",\"live\":" + std::string(Bool(p.media & kMediaLive));
		j += ",\"silenced\":" + std::string(Bool(p.media & kMediaSilenced));
		j += ",\"noStreams\":" + std::string(Bool(p.media & kMediaNoStreams));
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
		// Their nameplate, as the host checked it ("" for none), and the entrance they arrive in ("" for Pop in)
		j += ",\"plate\":" + Quote(WornOf(p.wears, "plate"));
		j += ",\"entrance\":" + Quote(WornOf(p.wears, "entrance"));
		// Runs the host's viewer queue for their stream
		j += ",\"runsQueue\":" + std::string(Bool(p.slot != 0 && p.slot == s.queue_manager));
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
	/** Emotes: the proof of each pack bought (ct_session_set_emote_proofs), the controller's wheel. */
	std::mutex emote_mutex;
	std::map<std::string, std::string> emote_proofs;
	ctemotes::Combo emote_combo;
	std::string emote_packs = "free";
	std::string emote_pack = "free";
	bool emote_wheel = true;
	/**
	 * The connection now: made by ct_session_connect() (so that what is set before, our picture,
	 * goes into its Hello), and again by joining again after a drop. Every one made is kept until
	 * ct_session_free(), so that a pointer to an older one (the room's extras ask for it now and
	 * then) never points at nothing; only the newest one is live.
	 */
	std::atomic<Client *> live{nullptr};
	std::mutex clients_mutex;
	std::vector<std::unique_ptr<Client>> clients;
	std::atomic<bool> cancelled{false};
	bool started = false;
	PictureState picture;
	bool has_picture = false;

	Client *C() const { return live.load(); }

	std::mutex mutex; // what follows
	SessionState state;
	bool has_state = false;
	uint16_t rumble_seq = 0;
	bool rumble_seen = false;
	/** The console's effects as last handed on (the triggers, light, player lights, strengths). */
	Feedback feedback_applied;
	uint16_t motion_reset_seq = 0;
	OpusDecoder *opus = nullptr;
	int opus_channels = 0;
	int opus_rate = 0;
	std::vector<int16_t> pcm;
	OpusDecoder *music = nullptr;
	std::map<uint8_t, OpusDecoder *> voices;
	/** What the session heard and saw for the game night (ct_night_step_session): voices, the own one, buttons. */
	ctnight::Ears ears;
	// The room's music while someone talks: its gain now, and until when each player was heard
	float music_gain = 1.0f;
	std::map<uint8_t, uint64_t> heard_until;

	// Our choices (ctguest.h), with choice_mutex: what we want from the host, what we say about ourselves
	std::mutex choice_mutex;
	bool picture_sound = true;
	bool voice = true;
	bool music_on = true;
	bool cams = true;
	bool inputs = false;
	/** Your game night notes everybody's presses (ct_session_night_inputs): the inputs come, the callback only for `inputs`. */
	bool night_inputs = false;
	std::atomic<bool> inputs_to_app{false};
	uint8_t media = 0;
	std::atomic<bool> voices_heard{true};
	std::atomic<bool> duck{true};
	std::set<uint8_t> muted; // with choice_mutex
	std::atomic<int> controller_kind{0};
	std::atomic<uint8_t> battery{kBatteryUnknown};

	// Our controller: what was pressed, the touchpad's fingers and the motion, and whether it is off (with pad_mutex)
	std::mutex pad_mutex;
	PadState pad;
	ctguest::Touches touches;
	ctguest::Motion motion;
	bool controller_off = false;

	// Our microphone: samples at 48 kHz waiting for a whole frame, and its encoder
	std::mutex mic_mutex;
	OpusEncoder *mic_encoder = nullptr;
	std::vector<int16_t> mic;
	double mic_phase = 0;
	bool mic_open = false;
	bool mic_muted = false;
	/** The voice chat's gate, as the desktop's: sent from a frame loud enough on, until a moment after the last. */
	ctguest::VoiceGate mic_gate;

	// Statistics between two calls of ct_session_stats_json
	uint64_t stats_at = 0;
	uint64_t frames_at = 0;
	uint64_t bytes_at = 0;
	uint64_t dropped_at = 0;
	uint64_t fragments_at = 0;
	uint64_t nack_at = 0;
	uint64_t parity_at = 0;
	// "Weak connection" (coplay/weaknote.h), a look each call
	coplay::WeakNote weak;

	// Joining again after a drop (ctguest.h ct_session_set_rejoin), with rejoin_mutex
	std::atomic<bool> rejoin_on{true};
	std::atomic<bool> rejoining{false};
	std::atomic<bool> leave_rest{false};
	std::mutex rejoin_mutex;
	std::condition_variable rejoin_changed;
	std::thread rejoin_thread;
	bool rejoin_cancel = false;
	bool freeing = false;
	Client *attempt = nullptr;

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

	/** What we want from the host, from our choices (with choice_mutex). */
	uint8_t WantLocked() const
	{
		uint32_t want = 0;
		if(picture_sound)
			want |= kWantVideo | kWantAudio;
		if(cb.haptics)
			want |= kWantHaptics; // the DualSense's haptics, where the app plays them; with the controller only too
		if(voice)
			want |= kWantVoice;
		// No music without the picture and sound either, as the desktop's
		if(music_on && picture_sound)
			want |= kWantMusic;
		if(cams)
			want |= kWantCams;
		if(inputs || night_inputs || clip_inputs)
			want |= kWantInputs;
		return static_cast<uint8_t>(want);
	}

	/** Our choices to the host now, or into the Hello before joining. */
	void ApplyWant()
	{
		uint8_t want;
		{
			std::lock_guard<std::mutex> lock(choice_mutex);
			want = WantLocked();
			config.want = want;
		}
		Client *c = C();
		if(c && c->IsConnected())
			c->SetWant(want);
	}

	void ApplyMedia()
	{
		uint8_t m;
		{
			std::lock_guard<std::mutex> lock(choice_mutex);
			m = media;
			config.media = m;
		}
		if(Client *c = C())
			c->SetMedia(m);
	}

	/** Our controller as it is now to the live connection: idle while it is off. */
	void SendPad()
	{
		Client *c = C();
		if(!c)
			return;
		PadState p;
		{
			std::lock_guard<std::mutex> lock(pad_mutex);
			if(!controller_off)
			{
				p = pad;
				touches.Apply(p);
				motion.Apply(p);
			}
		}
		c->SetInput(p);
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
			const uint64_t now = SteadyMs();
			if(stream >= CT_STREAM_VOICE)
			{
				// Somebody talks: heard from a little above silence on, as the desktop's voice chat
				// marks a speaker, and for a moment after
				if(ctguest::LevelOf(out.data(), out.size()) > 12)
					heard_until[static_cast<uint8_t>(stream - CT_STREAM_VOICE)] = now + 450;
				// How loud, for the game night (only voices heard here come this far)
				ears.Voice(static_cast<uint8_t>(stream - CT_STREAM_VOICE), out.data(), out.size());
			}
			else if(stream == CT_STREAM_MUSIC)
			{
				// Lower the music while someone talks: to 30 %, down within 150 ms, up within 500 ms
				bool talking = false;
				if(duck && voices_heard)
					for(const auto &h : heard_until)
						talking = talking || h.second > now;
				const float target = talking ? 0.3f : 1.0f;
				const float down = 1.0f / (48000.0f * 0.15f), up = 1.0f / (48000.0f * 0.5f);
				for(size_t i = 0; i < out.size(); i += static_cast<size_t>(channels))
				{
					if(music_gain > target)
						music_gain = std::max(target, music_gain - down);
					else if(music_gain < target)
						music_gain = std::min(target, music_gain + up);
					if(music_gain < 0.999f)
						for(int c = 0; c < channels; c++)
							out[i + static_cast<size_t>(c)] = static_cast<int16_t>(static_cast<float>(out[i + static_cast<size_t>(c)]) * music_gain);
				}
			}
		}
		ctlive::Sound(stream == CT_STREAM_MUSIC ? CT_LIVE_ROOM_MUSIC : CT_LIVE_VOICE, stream - CT_STREAM_VOICE, out.data(), out.size() / channels, channels, 48000);
		cb.audio(cb.user, stream, out.data(), out.size() / channels, channels, 48000);
	}

	void OnVoice(uint8_t slot, const uint8_t *data, size_t size)
	{
		// Voices off, or muted just for us: not handed on (nor counted as talking)
		if(!voices_heard)
			return;
		{
			std::lock_guard<std::mutex> lock(choice_mutex);
			if(muted.count(slot))
				return;
		}
		// Only the receiving thread decodes voices: a new speaker gets a decoder of their own
		OpusDecoder *&decoder = voices[slot];
		Decode(decoder, 1, CT_STREAM_VOICE + slot, data, size);
	}

	/** Who is here, for clips (ctclip_internal.h). */
	void ClipPeople()
	{
		std::vector<ctclip::Who> people;
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(!has_state)
				return;
			for(const Participant &p : state.participants)
			{
				ctclip::Who w;
				w.person.slot = p.slot;
				w.person.name = p.name;
				w.person.self = p.slot == state.your_slot;
				w.person.left_out = !w.person.self && (p.media & kMediaNoStreams) != 0;
				w.camera = (p.media & kMediaCamera) != 0;
				w.avatar = p.avatar;
				w.controller = p.controller;
				w.look = p.look;
				w.wears = p.wears;
				people.push_back(std::move(w));
			}
		}
		ctclip::People(people, [this](const BlobRef &ref) { return C()->Avatar(ref.hash); });
		// Clips show what everybody presses: asked for while they are kept
		if(clip_inputs.exchange(ctclip::On()) != ctclip::On())
			ApplyWant();
	}
	std::atomic<bool> clip_inputs{false};

	void OnState(const SessionState &s)
	{
		std::string json;
		int left = -1, right = -1;
		bool reset_motion = false;
		std::vector<std::string> effects;
		std::string notice;
		bool runs_queue = false;
		{
			std::lock_guard<std::mutex> lock(mutex);
			state = s;
			has_state = true;
			// The host lets us run its viewer queue for our stream (from 1.4.2 hosts), or no longer: said once, as the desktop's
			const bool managing = s.queue_manager != 0 && s.queue_manager == s.your_slot;
			if(managing != queue_managing)
			{
				queue_managing = managing;
				runs_queue = managing;
				queue_host.clear();
				for(const Participant &p : s.participants)
				{
					if(p.flags & kParticipantHost)
						queue_host = p.name;
				}
				const std::string host = queue_host.empty() ? "The host" : queue_host;
				notice = managing ? host + " lets you run the viewer queue: open it in the room panel. Your stream gets its card."
					: host + " runs the viewer queue again.";
				queue_now = QueueNow();
				queue_now_at = 0;
				queue_state.clear();
			}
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
			// The game asks for the motion to start anew (it calibrates): as the desktop's
			if(s.feedback.motion_reset_seq != motion_reset_seq)
			{
				reset_motion = motion_reset_seq != 0;
				motion_reset_seq = s.feedback.motion_reset_seq;
			}
			json = StateNowLocked();
		}
		ClipPeople();
		if(reset_motion)
		{
			{
				std::lock_guard<std::mutex> lock(pad_mutex);
				motion.Reset();
			}
			SendPad();
		}
		if(cb.state)
			cb.state(cb.user, json.c_str());
		if(left >= 0 && cb.rumble)
			cb.rumble(cb.user, left, right);
		for(const std::string &e : effects)
			if(cb.console)
				cb.console(cb.user, e.c_str());
		if(!notice.empty())
			Event("{\"event\":\"notice\",\"text\":" + Quote(notice) + "}");
		if(runs_queue)
			SendQueueChat();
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
			const StreamInfo &info = has_state ? state.stream : C()->Welcome().stream;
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
		const ChatMarks m = C()->GetChatMarks();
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
		if(!chat_image)
			ClipPeople();
		if(!cb.blob)
			return;
		BlobData data = chat_image ? C()->ChatImage(ref.hash) : C()->Avatar(ref.hash);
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
		BlobData data = C()->Avatar(ref.hash);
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

	// The host lets us run its viewer queue (ctroom.h ct_session_queue_*), with mutex: whether it does, the host's
	// name, how the queue is (QueueNow) and when that came, and its state as the host made it (QueueStateJson)
	bool queue_managing = false;
	std::string queue_host;
	QueueNow queue_now;
	uint64_t queue_now_at = 0;
	std::string queue_state;
	/** One of our stream's chats is read here, and our Twitch channel (ct_session_queue_chat). */
	std::string queue_twitch;
	bool queue_chat = false;

	/** The host whose queue we run hears whether a chat is read for "!join", and our channel. */
	void SendQueueChat()
	{
		QueueControl c;
		c.action = QueueAction::Chat;
		{
			std::lock_guard<std::mutex> lock(mutex);
			c.on = queue_chat;
			c.entry = queue_twitch;
		}
		QueuePress(c);
	}

	/** The state as the app gets it, now: with the host's queue while we run it, its clocks counted on to now (with mutex). */
	std::string StateNowLocked() const
	{
		std::string j = StateJson(state, has_picture ? &picture : nullptr);
		if(const Client *client = C())
			j.insert(j.size() - 1, ",\"hostCheck\":\"" + std::string(HostCheckText(client->HostChecked())) + "\"");
		if(queue_managing)
		{
			const uint64_t now = SteadyMs();
			const uint64_t age = queue_now.age_ms + (queue_now_at && now > queue_now_at ? now - queue_now_at : 0);
			j.insert(j.size() - 1, ",\"queue\":" + ctqueue::RemoteJson(queue_state, queue_now.on, queue_now.allowed, age, queue_host));
		}
		return j;
	}

	/** A press of the host's queue, while it lets us run it (nothing otherwise); true when sent. */
	bool QueuePress(const QueueControl &c)
	{
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(!queue_managing)
				return false;
		}
		Client *client = C();
		if(!client)
			return false;
		client->SendQueueControl(c);
		return true;
	}

	/** How the host's queue is (every second): the state again when more than its clocks changed (the app counts those on). */
	void OnQueueNow(const QueueNow &q)
	{
		std::string json;
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(!queue_managing)
				return;
			const bool news = q.on != queue_now.on || q.allowed != queue_now.allowed || q.state.hash != queue_now.state.hash
				|| q.state.size != queue_now.state.size || !queue_now_at;
			queue_now = q;
			queue_now_at = SteadyMs();
			if(!news || !has_state)
				return;
			json = StateNowLocked();
		}
		if(cb.state)
			cb.state(cb.user, json.c_str());
	}

	/** The host's queue's state arrived (QueueNow::state, QueueStateJson): the state again, with it. */
	void OnQueueState(const BlobRef &ref)
	{
		Client *c = C();
		const BlobData data = c ? c->Avatar(ref.hash) : BlobData();
		if(!data)
			return;
		std::string json;
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(!queue_managing)
				return;
			queue_state.assign(data->begin(), data->end());
			if(!has_state)
				return;
			json = StateNowLocked();
		}
		if(cb.state)
			cb.state(cb.user, json.c_str());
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
			json = StateNowLocked();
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

	void Event(const std::string &json)
	{
		if(cb.console)
			cb.console(cb.user, json.c_str());
	}

	/** The callbacks of a connection: the first one's, and the same again for one that replaces it. */
	ClientCallbacks Callbacks();

	/** On a lost connection's receiving thread: joining again in a thread of its own, or the end. */
	void OnDisconnected(Client *from, DisconnectReason reason);
	/** The thread that joins again: until the host is back, given up, or ct_session_free(). */
	void Rejoin(Client *old, bool host_back);
};

ClientCallbacks ct_session::Callbacks()
{
	ct_session *s = this;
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
	cb.on_emote = [s](const Emote &e) {
		// Your game night counts it (coplay/highlights.h: the same feeling from two or more is a moment)
		s->ears.Emote(e.slot, EmoteNightName(e.pack, e.index));
		ctclip::Emote(e);
		if(!s->cb.emote)
			return;
		Client *c = s->C();
		const bool mine = c && e.slot == c->Welcome().slot;
		const std::string j = "{\"slot\":" + std::to_string(e.slot) + ",\"id\":" + std::to_string(e.id) + ",\"pack\":\"" + e.pack
			+ "\",\"index\":" + std::to_string(e.index) + ",\"mine\":" + (mine ? "true" : "false") + "}";
		s->cb.emote(s->cb.user, j.c_str());
	};
	// Somebody else saved a clip: the display says so
	cb.on_clip = [s](const ClipNews &c) {
		if(s->cb.emote)
			s->cb.emote(s->cb.user, ctclip::NewsJson(c).c_str());
	};
	// The host made a new invite and handed it to us: joining again goes by it, and the app keeps it
	cb.on_new_invite = [s](const Invite &invite) {
		{
			std::lock_guard<std::mutex> lock(s->choice_mutex);
			s->config.invite.secret = invite.secret;
		}
		s->Event("{\"event\":\"invite\",\"invite\":" + Quote(WithNewScheme(EncodeInvite(invite))) + "}");
	};
	cb.on_avatar = [s](const BlobRef &b) { s->OnBlob(b, false); };
	cb.on_skin = [s](const BlobRef &b) { s->OnBlob(b, false); };
	cb.on_inputs = [s](const InputsSnapshot &in) {
		// The buttons each player pressed, for the game night
		for(const PlayerInput &p : in.players)
			s->ears.Buttons(p.slot, p.buttons);
		ctclip::Pads(in);
		// Asked for by the night only: nothing for the display
		if(!s->cb.inputs || !s->inputs_to_app)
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
		ctclip::Cam(slot, jpeg.data(), jpeg.size());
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
	// The host's viewer queue, while it lets us run it
	cb.on_queue_now = [s](const QueueNow &q) { s->OnQueueNow(q); };
	cb.on_queue_state = [s](const BlobRef &b) { s->OnQueueState(b); };
	cb.on_music = [s](const uint8_t *d, size_t n) { s->Decode(s->music, 2, CT_STREAM_MUSIC, d, n); };
	cb.on_voice = [s](uint8_t slot, const uint8_t *d, size_t n) { s->OnVoice(slot, d, n); };
	// Which connection it was: one that was replaced already says nothing more
	Client *from = C();
	cb.on_disconnected = [s, from](DisconnectReason reason) { s->OnDisconnected(from, reason); };
	return cb;
}

void ct_session::OnDisconnected(Client *from, DisconnectReason reason)
{
	if(from != C())
		return;
	const bool lost = reason == DisconnectReason::Timeout || reason == DisconnectReason::HostReconnecting;
	if(lost && rejoin_on)
	{
		std::thread before;
		{
			std::lock_guard<std::mutex> lock(rejoin_mutex);
			if(freeing)
				return;
			before = std::move(rejoin_thread); // the one that brought this connection: done, or about to be
			rejoin_cancel = false;
			rejoining = true;
			rejoin_thread = std::thread([this, from, reason] { Rejoin(from, reason == DisconnectReason::HostReconnecting); });
		}
		if(before.joinable())
			before.join();
		return;
	}
	if(!cb.ended)
		return;
	int r = CT_END_HOST_ENDED;
	switch(reason)
	{
		case DisconnectReason::HostEnded: r = CT_END_HOST_ENDED; break;
		case DisconnectReason::Kicked: r = CT_END_REMOVED; break;
		case DisconnectReason::Timeout: r = CT_END_LOST; break;
		case DisconnectReason::HostReconnecting: r = CT_END_HOST_RECONNECTING; break;
		// From a streamer's viewer queue: the turn is over, nothing went wrong (never joined again by itself)
		case DisconnectReason::TurnOver: r = CT_END_TURN_OVER; break;
	}
	cb.ended(cb.user, r);
}

/** One try to find the host again; a guest that could not join again after kRejoinMs gives up (as the desktop's). */
static const uint32_t kRejoinAttemptMs = 2000;
static const uint64_t kRejoinMs = 90 * 1000;
/** A host that is getting its console back needs a moment to take its old session apart. */
static const uint32_t kRejoinHostBackDelayMs = 1500;

void ct_session::Rejoin(Client *old, bool host_back)
{
	Event(std::string("{\"event\":\"rejoin\",\"state\":\"") + (host_back ? "host" : "lost") + "\"}");
	// Its receiving thread ends by itself after a loss; once it has, nothing of it comes any more
	old->Stop();
	std::unique_ptr<Client> joined;
	{
		std::unique_lock<std::mutex> lock(rejoin_mutex);
		if(host_back)
			rejoin_changed.wait_for(lock, std::chrono::milliseconds(kRejoinHostBackDelayMs), [this] { return rejoin_cancel; });
		const uint64_t started_ms = SteadyMs();
		while(!rejoin_cancel)
		{
			const auto attempt_started = std::chrono::steady_clock::now();
			ClientConfig c;
			{
				std::lock_guard<std::mutex> choices(choice_mutex);
				c = config; // our choices are kept in it as they change
			}
			// The app shows that it looks for the way back: these two are about joining
			c.on_waiting = nullptr;
			c.on_looking = nullptr;
			c.controller = ControllerKindFromWire(static_cast<uint8_t>(std::max(0, controller_kind.load())));
			c.battery = battery;
			c.picture = old->PictureWanted();
			c.connect_timeout_ms = kRejoinAttemptMs;
			auto client = std::make_unique<Client>(c);
			attempt = client.get();
			lock.unlock();
			std::string error;
			const bool ok = client->Connect(&error);
			lock.lock();
			attempt = nullptr;
			if(rejoin_cancel)
			{
				if(ok)
					client->Stop(); // got through all the same: it says goodbye
				break;
			}
			if(ok)
			{
				joined = std::move(client);
				break;
			}
			if(SteadyMs() - started_ms >= kRejoinMs)
				break;
			// An error that came at once (no network) must not make this a busy loop
			rejoin_changed.wait_until(lock, attempt_started + std::chrono::milliseconds(kRejoinAttemptMs), [this] { return rejoin_cancel; });
		}
		if(rejoin_cancel)
		{
			rejoining = false;
			return;
		}
	}
	rejoining = false;
	if(!joined)
	{
		if(cb.ended)
			cb.ended(cb.user, CT_END_LOST);
		return;
	}
	// Another video codec (the host shares something else now, the room stayed): the app's decoder is made
	// anew for it from the next parameter sets (OnVideoConfig says the codec), as for a change while playing;
	// until the new state comes, the new Welcome is what is shared
	const bool other_codec = joined->Welcome().stream.codec != old->Welcome().stream.codec;
	// What was switched while we were away went to the old connection
	joined->SetPicture(old->PictureWanted());
	{
		std::lock_guard<std::mutex> lock(choice_mutex);
		joined->SetWant(WantLocked());
		joined->SetMedia(media);
	}
	joined->SetController(ControllerKindFromWire(static_cast<uint8_t>(std::max(0, controller_kind.load()))));
	joined->SetBattery(battery);
	Client *now = joined.get();
	{
		std::lock_guard<std::mutex> lock(clients_mutex);
		clients.push_back(std::move(joined));
	}
	{
		// Whatever the host says about the controller once we are back is news; the numbers start anew
		std::lock_guard<std::mutex> lock(mutex);
		feedback_applied = Feedback();
		rumble_seen = false;
		stats_at = 0;
		if(other_codec)
			has_state = false;
	}
	live = now;
	{
		std::lock_guard<std::mutex> lock(rejoin_mutex);
		if(rejoin_cancel)
			return; // ct_session_free() stops it
	}
	now->Start(Callbacks());
	SendPad();
	Event("{\"event\":\"rejoin\",\"state\":\"back\"}");
}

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
	s->controller_kind = std::max(0, controller);
	c.want = s->WantLocked();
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
	c.on_looking = [s] {
		if(s->cb.looking)
			s->cb.looking(s->cb.user);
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
	Client *c = s->C();
	if(!c)
	{
		ClientConfig config;
		{
			std::lock_guard<std::mutex> lock(s->choice_mutex);
			config = s->config;
		}
		auto made = std::make_unique<Client>(config);
		c = made.get();
		{
			std::lock_guard<std::mutex> lock(s->clients_mutex);
			s->clients.push_back(std::move(made));
		}
		s->live = c;
	}
	if(s->cancelled)
		c->CancelConnect();
	std::string why;
	if(!c->Connect(&why))
	{
		Copy(why.empty() ? "The host could not be reached." : why, error, error_size);
		return 0;
	}
	// What was chosen while it joined
	s->ApplyWant();
	s->ApplyMedia();
	return 1;
}

void ct_session_cancel(ct_session *s)
{
	if(s)
	{
		s->cancelled = true;
		if(Client *c = s->C())
			c->CancelConnect();
	}
}

void ct_session_start(ct_session *s)
{
	Client *c = s ? s->C() : nullptr;
	if(!s || s->started || !c || !c->IsConnected())
		return;
	s->started = true;
	c->Start(s->Callbacks());
	s->SendPad();
}

void ct_session_set_pad(ct_session *s, const ct_pad *in)
{
	if(!s || !in)
		return;
	// Create held in the session: the emote wheel (ct_emote_pad); it and what goes down with it stay ours
	ct_pad wheel_pad = *in;
	const ct_pad *pad = &wheel_pad;
	{
		std::string packs, pack;
		bool wheel;
		{
			std::lock_guard<std::mutex> lock(s->emote_mutex);
			packs = s->emote_packs;
			pack = s->emote_pack;
			wheel = s->emote_wheel;
		}
		char chosen[40] = "";
		ct_emote_pad(s, nullptr, &wheel_pad, wheel && s->C() != nullptr, packs.c_str(), pack.c_str(), chosen, sizeof(chosen));
		if(chosen[0])
		{
			{
				std::lock_guard<std::mutex> lock(s->emote_mutex);
				s->emote_pack = chosen;
			}
			if(s->cb.emote)
				s->cb.emote(s->cb.user, (std::string("{\"chosen\":\"") + chosen + "\"}").c_str());
		}
	}
	{
		std::lock_guard<std::mutex> lock(s->pad_mutex);
		s->pad.buttons = pad->buttons;
		s->pad.l2 = pad->l2;
		s->pad.r2 = pad->r2;
		s->pad.left_x = pad->left_x;
		s->pad.left_y = pad->left_y;
		s->pad.right_x = pad->right_x;
		s->pad.right_y = pad->right_y;
	}
	s->SendPad();
}

void ct_session_set_touches(ct_session *s, const ct_touch touches[2])
{
	if(!s)
		return;
	{
		std::lock_guard<std::mutex> lock(s->pad_mutex);
		s->touches.Set(touches);
	}
	s->SendPad();
}

void ct_session_set_motion(ct_session *s, const ct_motion *motion)
{
	if(!s)
		return;
	{
		std::lock_guard<std::mutex> lock(s->pad_mutex);
		s->motion.Set(motion);
	}
	s->SendPad();
}

void ct_session_set_controller_off(ct_session *s, int off)
{
	if(!s)
		return;
	{
		std::lock_guard<std::mutex> lock(s->pad_mutex);
		if(s->controller_off == (off != 0))
			return;
		s->controller_off = off != 0;
	}
	// Nobody sees a controller of ours while it is off; the one in hand again once it is back
	const ControllerKind kind = off ? ControllerKind::None
		: ControllerKindFromWire(static_cast<uint8_t>(std::max(0, s->controller_kind.load())));
	{
		std::lock_guard<std::mutex> lock(s->choice_mutex);
		s->config.controller = kind;
	}
	if(Client *c = s->C())
		c->SetController(kind);
	s->SendPad();
}

void ct_session_set_mic(ct_session *s, int open, int muted)
{
	if(!s)
		return;
	{
		std::lock_guard<std::mutex> lock(s->mic_mutex);
		s->mic_open = open != 0;
		s->mic_muted = muted != 0;
		s->mic.clear();
	}
	{
		std::lock_guard<std::mutex> lock(s->choice_mutex);
		s->media = static_cast<uint8_t>(s->media & ~(kMediaVoice | kMediaMuted));
		if(open)
			s->media = static_cast<uint8_t>(s->media | kMediaVoice | (muted ? kMediaMuted : 0));
	}
	s->ApplyMedia();
}

void ct_session_mic(ct_session *s, const int16_t *pcm, size_t frames, int rate)
{
	Client *c = s ? s->C() : nullptr;
	if(!s || !pcm || !frames || rate <= 0 || !c)
		return;
	std::lock_guard<std::mutex> lock(s->mic_mutex);
	if(!s->mic_open || s->mic_muted || !c->IsConnected())
		return;
	ctlive::Sound(CT_LIVE_MIC, 0, pcm, frames, 1, rate);
	// The own voice, for the game night: only while the microphone is open and not muted
	s->ears.Self(pcm, frames);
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
	// Whole 20 ms frames go out: from one loud enough to be a voice on, until a moment after the last
	// (the desktop's gate), so that the room never hears a quiet hiss
	size_t at = 0;
	uint8_t packet[1500];
	while(s->mic.size() - at >= 960)
	{
		if(s->mic_gate.Pass(s->mic.data() + at, 960))
		{
			const int n = opus_encode(s->mic_encoder, s->mic.data() + at, 960, packet, sizeof(packet));
			if(n > 2) // Opus' own way of saying "silence" is not worth sending
				c->SendVoice(packet, static_cast<size_t>(n));
		}
		at += 960;
	}
	s->mic.erase(s->mic.begin(), s->mic.begin() + static_cast<std::ptrdiff_t>(at));
}

void ct_session_set_controller(ct_session *s, int controller)
{
	if(!s)
		return;
	s->controller_kind = std::max(0, controller);
	bool off;
	{
		std::lock_guard<std::mutex> lock(s->pad_mutex);
		off = s->controller_off;
	}
	const ControllerKind kind = off ? ControllerKind::None : ControllerKindFromWire(static_cast<uint8_t>(std::max(0, controller)));
	{
		std::lock_guard<std::mutex> lock(s->choice_mutex);
		s->config.controller = kind;
	}
	if(Client *c = s->C())
		c->SetController(kind);
}

void ct_session_set_battery(ct_session *s, int battery)
{
	if(!s)
		return;
	uint8_t b = kBatteryUnknown;
	if(battery == 200)
		b = kBatteryWired;
	else if(battery >= 0 && battery <= 100)
		b = static_cast<uint8_t>(battery);
	s->battery = b;
	if(Client *c = s->C())
		c->SetBattery(b);
}

uint32_t ct_session_chat(ct_session *s, const char *text)
{
	Client *c = s ? s->C() : nullptr;
	if(!c || !text || !*text)
		return 0;
	return c->SendChat(text, ChatEmbed{}, {});
}

void ct_session_chat_read(ct_session *s, uint32_t seq)
{
	if(Client *c = s ? s->C() : nullptr)
		c->SetChatRead(seq);
}

int ct_session_set_network(ct_session *s, int meet, const char *stun)
{
	if(!s || s->C())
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

void ct_session_set_ticket(ct_session *s, const char *ticket)
{
	if(!s || s->C())
		return; // only before joining: it goes in the Hello
	std::string t = ticket ? ticket : "";
	if(t.size() > kMaxTicketLength)
		t.clear(); // none of a queue's: the host would refuse it anyway
	std::lock_guard<std::mutex> lock(s->choice_mutex);
	s->config.ticket = t;
}

// ------------------------------------------------------------------ the host lets us run its viewer queue (ctroom.h)

void ct_session_queue_on(ct_session *s, int on)
{
	QueueControl c;
	c.action = QueueAction::Switch;
	c.on = on != 0;
	if(s)
		s->QueuePress(c);
}

void ct_session_queue_set(ct_session *s, const char *json)
{
	if(!s || !json)
		return;
	// Every setting at once: what the window shows, changed by these choices (as the desktop's coplayQueueSet)
	std::string now;
	{
		std::lock_guard<std::mutex> lock(s->mutex);
		now = s->queue_state;
	}
	const QueueControl c = ctqueue::SettingsControl(now, json);
	if(!s->QueuePress(c))
		return;
	// Shown at once, and what the next press starts from: the host's answer takes a moment (its state replaces this),
	// and a second switch pressed meanwhile would send the first one's old value back
	std::string state;
	{
		std::lock_guard<std::mutex> lock(s->mutex);
		if(!s->queue_managing)
			return;
		s->queue_state = ctqueue::WithSettings(s->queue_state, c);
		if(s->has_state)
			state = s->StateNowLocked();
	}
	if(!state.empty() && s->cb.state)
		s->cb.state(s->cb.user, state.c_str());
}

void ct_session_queue_round_over(ct_session *s)
{
	QueueControl c;
	c.action = QueueAction::RoundOver;
	if(s)
		s->QueuePress(c);
}

void ct_session_queue_keep_round(ct_session *s)
{
	QueueControl c;
	c.action = QueueAction::KeepRound;
	if(s)
		s->QueuePress(c);
}

void ct_session_queue_remove(ct_session *s, const char *entry)
{
	if(!entry)
		return;
	QueueControl c;
	c.action = QueueAction::Remove;
	c.entry = std::string(entry).substr(0, 32);
	if(s)
		s->QueuePress(c);
}

void ct_session_queue_own(ct_session *s, const char *entry, int which, int on)
{
	if(!entry || which < 0 || which > 2)
		return;
	QueueControl c;
	c.action = QueueAction::Own;
	c.entry = std::string(entry).substr(0, 32);
	c.which = static_cast<uint8_t>(which);
	c.on = on != 0;
	if(s)
		s->QueuePress(c);
}

void ct_session_queue_chat(ct_session *s, const char *twitch_login, int reads)
{
	if(!s)
		return;
	const std::string login = twitch_login && ctlive::TwitchLogin(twitch_login) ? twitch_login : std::string();
	{
		std::lock_guard<std::mutex> lock(s->mutex);
		if(s->queue_twitch == login && s->queue_chat == (reads != 0))
			return;
		s->queue_twitch = login;
		s->queue_chat = reads != 0;
	}
	s->SendQueueChat();
}

void ct_session_queue_join(ct_session *s, const char *json)
{
	QueueControl c;
	if(s && json && ctqueue::JoinControl(json, c))
		s->QueuePress(c);
}

void ct_session_set_controller_only(ct_session *s, int on)
{
	// As the desktop's "With my controller only" (qmlbackend_coplay.cpp): no picture, sound or music;
	// the haptics stay where the app plays them, the voices and webcams as chosen (ctguest.h)
	ct_session_set_picture_and_sound(s, on ? 0 : 1);
}

void ct_session_set_avatar(ct_session *s, const uint8_t *data, size_t size)
{
	if(!s || s->C())
		return; // only before joining: it goes in the Hello
	if(data && size && size <= kMaxAvatarSize)
		s->config.avatar.assign(data, data + size);
	else
		s->config.avatar.clear();
}

void ct_session_set_picture(ct_session *s, int choice)
{
	Client *c = s ? s->C() : nullptr;
	if(!c)
		return;
	PictureRequest r = c->PictureWanted();
	r.choice = choice == 1 ? PictureChoice::Original : choice == 2 ? PictureChoice::Smaller : PictureChoice::Auto;
	c->SetPicture(r);
}

void ct_session_pass_control(ct_session *s, int slot)
{
	Client *c = s ? s->C() : nullptr;
	if(c && slot >= 0 && slot < 255)
		c->PassControl(static_cast<uint8_t>(slot));
}

void ct_session_end_turn(ct_session *s)
{
	if(Client *c = s ? s->C() : nullptr)
		c->EndTurn();
}

void ct_session_switch_mode(ct_session *s, int mode)
{
	Client *c = s ? s->C() : nullptr;
	if(c && (mode == 1 || mode == 2))
		c->RequestModeSwitch(static_cast<uint8_t>(mode));
}

uint32_t ct_session_chat_reply(ct_session *s, const char *text, uint32_t reply_seq)
{
	Client *c = s ? s->C() : nullptr;
	if(!c || !text || !*text)
		return 0;
	return c->SendChat(text, ChatEmbed{}, {}, reply_seq);
}

void ct_session_react(ct_session *s, uint32_t seq, const char *emoji, int on)
{
	Client *c = s ? s->C() : nullptr;
	if(c && emoji && ValidReaction(emoji))
		c->React(seq, emoji, on != 0);
}

void ct_session_chat_delete(ct_session *s, uint32_t seq)
{
	if(Client *c = s ? s->C() : nullptr)
		c->DeleteChat(seq);
}

void ct_session_set_camera(ct_session *s, int on)
{
	if(!s)
		return;
	{
		std::lock_guard<std::mutex> lock(s->choice_mutex);
		s->media = static_cast<uint8_t>(on ? (s->media | kMediaCamera) : (s->media & ~kMediaCamera));
	}
	if(!on)
		ctclip::OwnCam(nullptr, 0);
	s->ApplyMedia();
}

void ct_session_cam(ct_session *s, const uint8_t *jpeg, size_t size)
{
	Client *c = s ? s->C() : nullptr;
	if(c && jpeg && size && (c->Media() & kMediaCamera))
	{
		ctclip::OwnCam(jpeg, size);
		c->SendCamFrame(jpeg, size);
	}
}

void ct_session_music(ct_session *s, int action, uint32_t track, uint32_t position_ms)
{
	Client *c = s ? s->C() : nullptr;
	if(!c || action < 1 || action > 7)
		return;
	if(action == kMusicPlayIndex || action == kMusicPlayNext)
	{
		// A song of the host's list: named by the list's name and the song's place in it (from 0)
		uint32_t list = 0;
		{
			std::lock_guard<std::mutex> lock(s->mutex);
			list = s->music_list_id;
		}
		c->SendMusicControl(static_cast<uint8_t>(action), list, track);
		return;
	}
	c->SendMusicControl(static_cast<uint8_t>(action), track, position_ms);
}

void ct_session_request_keyframe(ct_session *s)
{
	if(Client *c = s ? s->C() : nullptr)
		c->RequestKeyframe();
}

void ct_session_wake(ct_session *s)
{
	if(Client *c = s ? s->C() : nullptr)
		c->RequestWake();
}

size_t ct_session_state_json(ct_session *s, char *out, size_t size)
{
	if(!s)
		return CopyOut("{}", out, size);
	std::lock_guard<std::mutex> lock(s->mutex);
	return CopyOut(s->has_state ? s->StateNowLocked() : std::string("{}"), out, size);
}

size_t ct_session_stats_json(ct_session *s, char *out, size_t size)
{
	Client *c = s ? s->C() : nullptr;
	if(!c)
		return CopyOut("{}", out, size);
	const ClientStats st = c->Stats();
	const uint64_t now = SteadyMs();
	double fps = 0, kbps = 0;
	uint64_t lost = 0;
	bool fresh = false;
	{
		std::lock_guard<std::mutex> lock(s->mutex);
		// A new connection (joined again) counts from 0: the first call after it only takes the numbers
		fresh = !s->stats_at;
		const uint64_t dt = s->stats_at ? now - s->stats_at : 0;
		if(dt > 0 && st.video.frames_delivered >= s->frames_at && st.bytes_received >= s->bytes_at
			&& st.video.frames_dropped >= s->dropped_at)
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
		const bool ok = !fresh && st.video.nack_fragments >= s->nack_at && st.video.parity_recovered >= s->parity_at
			&& st.video.fragments >= s->fragments_at;
		if(ok)
		{
			const uint64_t missed = (st.video.nack_fragments - s->nack_at) + (st.video.parity_recovered - s->parity_at);
			const uint64_t came = st.video.fragments - s->fragments_at;
			if(came + missed > 0 && s->fragments_at)
				loss = 100.0 * static_cast<double>(missed) / static_cast<double>(came + missed);
		}
		s->nack_at = st.video.nack_fragments;
		s->parity_at = st.video.parity_recovered;
		s->fragments_at = st.video.fragments;
	}
	bool weak;
	{
		std::lock_guard<std::mutex> lock(s->mutex);
		weak = ctinternal::WeakLook(s->weak, loss, st.video.frames_dropped);
	}
	char buf[340];
	std::snprintf(buf, sizeof(buf), "{\"rtt\":%u,\"fps\":%.1f,\"kbps\":%.0f,\"lost\":%llu,\"recovered\":%llu,\"loss\":%.2f,\"weak\":%s}",
		st.rtt_ms, fps, kbps, static_cast<unsigned long long>(lost),
		static_cast<unsigned long long>(st.video.parity_recovered), loss, weak ? "true" : "false");
	return CopyOut(buf, out, size);
}

void ct_session_free(ct_session *s)
{
	if(!s)
		return;
	ctlive::SourceGone(s);
	ctclip::PeopleGone();
	// Nothing joins again from here on; a join under way gives up
	std::thread rejoin;
	{
		std::lock_guard<std::mutex> lock(s->rejoin_mutex);
		s->freeing = true;
		s->rejoin_cancel = true;
		if(s->attempt)
			s->attempt->CancelConnect();
		rejoin = std::move(s->rejoin_thread);
	}
	s->rejoin_changed.notify_all();
	if(rejoin.joinable())
		rejoin.join();
	if(Client *c = s->C())
	{
		// Leaving with the console put to rest, where the host lets us (the last one out)
		bool may_sleep = false;
		{
			std::lock_guard<std::mutex> lock(s->mutex);
			if(s->has_state)
				for(const Participant &p : s->state.participants)
					if(p.slot == s->state.your_slot)
						may_sleep = (p.flags & kParticipantMaySleep) != 0;
		}
		c->CancelConnect();
		c->Stop(s->leave_rest && may_sleep);
	}
	{
		std::lock_guard<std::mutex> lock(s->clients_mutex);
		s->live = nullptr;
		s->clients.clear();
	}
	ctlive::SourceFreed(s);
	delete s;
}

void ct_session_set_picture_and_sound(ct_session *s, int on)
{
	if(!s)
		return;
	{
		std::lock_guard<std::mutex> lock(s->choice_mutex);
		s->picture_sound = on != 0;
	}
	s->ApplyWant();
}

void ct_session_set_voice(ct_session *s, int on)
{
	if(!s)
		return;
	{
		std::lock_guard<std::mutex> lock(s->choice_mutex);
		s->voice = on != 0;
	}
	s->ApplyWant();
}

void ct_session_set_voices_heard(ct_session *s, int on)
{
	if(s)
		s->voices_heard = on != 0;
}

void ct_session_set_music_on(ct_session *s, int on)
{
	if(!s)
		return;
	{
		std::lock_guard<std::mutex> lock(s->choice_mutex);
		s->music_on = on != 0;
	}
	s->ApplyWant();
}

void ct_session_set_music_duck(ct_session *s, int on)
{
	if(s)
		s->duck = on != 0;
}

void ct_session_mute_player(ct_session *s, int slot, int muted)
{
	if(!s || slot < 0 || slot > 255)
		return;
	std::lock_guard<std::mutex> lock(s->choice_mutex);
	if(muted)
		s->muted.insert(static_cast<uint8_t>(slot));
	else
		s->muted.erase(static_cast<uint8_t>(slot));
}

void ct_session_set_cams(ct_session *s, int on)
{
	if(!s)
		return;
	{
		std::lock_guard<std::mutex> lock(s->choice_mutex);
		s->cams = on != 0;
	}
	s->ApplyWant();
}

void ct_session_set_no_streams(ct_session *s, int on)
{
	if(!s)
		return;
	{
		std::lock_guard<std::mutex> lock(s->choice_mutex);
		s->media = static_cast<uint8_t>(on ? (s->media | kMediaNoStreams) : (s->media & ~kMediaNoStreams));
	}
	s->ApplyMedia();
}

void ct_session_set_rejoin(ct_session *s, int on)
{
	if(s)
		s->rejoin_on = on != 0;
}

int ct_session_rejoining(ct_session *s)
{
	return s && s->rejoining ? 1 : 0;
}

void ct_session_set_leave_rest(ct_session *s, int on)
{
	if(s)
		s->leave_rest = on != 0;
}

void ct_session_set_shown_stats(ct_session *s, double shown_fps, double decode_ms, int64_t dropped)
{
	if(Client *c = s ? s->C() : nullptr)
		c->SetShownStats(shown_fps, decode_ms, dropped);
}

/** The digits of a room code as somebody typed it, without what stands between them. */
static std::string RoomCodeDigits(const char *typed)
{
	std::string clean;
	for(const char *p = typed; *p; p++)
		if(*p >= '0' && *p <= '9')
			clean += *p;
	return clean;
}

int ct_room_code_alias(const char *digits, char *id_hex, size_t id_size, uint8_t alias[64])
{
	if(!digits || !alias)
		return 0;
	const std::string clean = RoomCodeDigits(digits);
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

int ct_room_code_open(const char *digits, const uint8_t alias[64], const char *sealed, char *invite, size_t invite_size)
{
	if(!digits || !alias || !sealed)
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
	// All of it or nothing: a part of an invite is another one than the one looked at here
	if(!RoomCodeFits(RoomCodeDigits(digits), app, web) || app.size() >= invite_size)
		return CT_ROOM_CODE_OTHER;
	Copy(app, invite, invite_size);
	return 1;
}

void ct_session_key_mouse(ct_session *s, int buttons, int move_x, int move_y, int wheel_y, int wheel_x,
	const uint8_t *keys, size_t key_count, int absolute, int x, int y)
{
	Client *c = s ? s->C() : nullptr;
	if(!c || !c->IsConnected())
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
	c->SetKeyMouse(k);
}

int ct_session_set_look(ct_session *s, int kind, const char *colour, const char *colour_ds4, const char *colour_xb,
	const uint8_t *skin, size_t skin_size)
{
	if(!s || s->C())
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

void ct_session_set_ownership(ct_session *s, const char *proof, const uint8_t installation_key[32])
{
	if(!s || s->C())
		return;
	s->config.ownership_proof = proof ? proof : "";
	if(installation_key != nullptr && !s->config.ownership_proof.empty())
	{
		std::copy(installation_key, installation_key + 32, s->config.installation_key.begin());
		s->config.has_installation_key = true;
	}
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

namespace {

/** Each line of `text`, trimmed, that is not empty. */
std::vector<std::string> ProofLines(const char *text)
{
	std::vector<std::string> lines;
	const std::string all = text ? text : "";
	size_t at = 0;
	while(at <= all.size())
	{
		size_t end = all.find('\n', at);
		if(end == std::string::npos)
			end = all.size();
		std::string line = all.substr(at, end - at);
		while(!line.empty() && (line.back() == '\r' || line.back() == ' '))
			line.pop_back();
		if(!line.empty())
			lines.push_back(line);
		at = end + 1;
	}
	return lines;
}

bool SupporterProofNow(const std::string &line, OwnershipProof *proof = nullptr)
{
	OwnershipProof p;
	if(CheckOwnershipProof(line, CTMOBILE_PROOF_PUBKEY, UnixNow(), &p) != OwnershipCheck::Valid || p.kind != "supporter")
		return false;
	if(proof)
		*proof = p;
	return true;
}

} // namespace

const char *ct_nameplate_ids(void)
{
	static const std::string ids = [] {
		std::string out;
		for(const char *id : kNameplateIds)
			out += (out.empty() ? "" : ",") + std::string(id);
		return out;
	}();
	return ids.c_str();
}

namespace {

/** Of the proofs (one per line), the one for `kind:id` valid now for this installation; "" for none. */
std::string WearProof(const char *kind, const char *id, const char *proofs, const uint8_t seed[32])
{
	char mine[64] = "";
	if(!id || !seed || !ct_installation_public(seed, mine, sizeof(mine)))
		return std::string();
	const int64_t now = UnixNow();
	for(const std::string &line : ProofLines(proofs))
	{
		OwnershipProof proof;
		if(CheckOwnershipProof(line, CTMOBILE_PROOF_PUBKEY, now, &proof) == OwnershipCheck::Valid && proof.installation == mine
			&& proof.kind == kind && proof.id == id)
			return line;
	}
	return std::string();
}

/** Of the proofs (one per line), the one for nameplate `id` valid now for this installation; "" for none. */
std::string PlateProof(const char *id, const char *proofs, const uint8_t seed[32])
{
	return id && NameplateIdForm(id) ? WearProof("plate", id, proofs, seed) : std::string();
}

/** Of the proofs (one per line), the one for entrance `id` valid now for this installation; "" for none. */
std::string EntranceProof(const char *id, const char *proofs, const uint8_t seed[32])
{
	return id && EntranceIdForm(id) ? WearProof("entrance", id, proofs, seed) : std::string();
}

/**
 * What a session wears of `kind` ("plate", "entrance") from now on: the one before taken off, `id` put on
 * with its proof (or as a supporter's, whose proof covers it; never one not sold). The nameplate first:
 * what does not fit the Hello goes, the last first (ClientConfig::wears). 1 if it is worn.
 */
int SetWear(ct_session *s, const char *kind, const std::string &id, std::string proof, bool sold, const uint8_t seed[32])
{
	auto &wears = s->config.wears;
	const std::string prefix = std::string(kind) + ":";
	wears.erase(std::remove_if(wears.begin(), wears.end(), [&](const Wear &w) { return w.item.compare(0, prefix.size(), prefix) == 0; }),
		wears.end());
	// A supporter's needs no proof: the supporter's proof covers it (not one never sold: Kindred)
	if(id.empty() || (proof.empty() && (s->config.supporter_proof.empty() || !sold)))
		return 0;
	if(!proof.empty())
	{
		std::copy(seed, seed + 32, s->config.installation_key.begin());
		s->config.has_installation_key = true;
	}
	Wear wear;
	wear.item = prefix + id;
	wear.proof = std::move(proof);
	if(prefix == "plate:")
		wears.insert(wears.begin(), std::move(wear));
	else
		wears.push_back(std::move(wear));
	return 1;
}

} // namespace

int ct_vouch_sign(const uint8_t seed[32], const char *r, char *inst, size_t inst_size, char *sig, size_t sig_size)
{
	// Only an invite code: 10 of 2-9 and a-z without i, l, o (never anything else signed with this key)
	const std::string code = r ? r : "";
	static const std::string letters = "23456789abcdefghjkmnpqrstuvwxyz";
	if(!seed || code.size() != 10 || code.find_first_not_of(letters) != std::string::npos)
		return 0;
	InstallationPrivateKey priv;
	std::copy(seed, seed + 32, priv.begin());
	InstallationPublicKey pub;
	InstallationSignature signature;
	const std::string words = "psrpt-vouch1 " + code;
	if(!InstallationPublicFromPrivate(priv, pub)
		|| !SignWithInstallation(priv, std::vector<uint8_t>(words.begin(), words.end()), signature))
		return 0;
	Copy(InstallationKeyToText(pub), inst, inst_size);
	Copy(Base64UrlEncode(signature.data(), signature.size()), sig, sig_size);
	return 1;
}

int ct_plate_owned(const char *id, const char *proofs, const uint8_t seed[32])
{
	return PlateProof(id, proofs, seed).empty() ? 0 : 1;
}

int ct_session_set_plate(ct_session *s, const char *id, const char *proofs, const uint8_t seed[32])
{
	if(!s || s->C())
		return 0;
	const std::string plate = id && NameplateIdForm(id) ? id : "";
	return SetWear(s, "plate", plate, PlateProof(id, proofs, seed), NameplateSold(plate), seed);
}

int ct_entrance_owned(const char *id, const char *proofs, const uint8_t seed[32])
{
	return EntranceProof(id, proofs, seed).empty() ? 0 : 1;
}

int ct_session_set_entrance(ct_session *s, const char *id, const char *proofs, const uint8_t seed[32])
{
	if(!s || s->C())
		return 0;
	const std::string entrance = id && EntranceIdForm(id) ? id : "";
	return SetWear(s, "entrance", entrance, EntranceProof(id, proofs, seed), EntranceSold(entrance), seed);
}

int ct_session_set_supporter_proof(ct_session *s, const char *proofs, const uint8_t seed[32])
{
	if(!s || s->C() || !seed)
		return 0;
	s->config.supporter_proof.clear();
	char mine[64] = "";
	if(!ct_installation_public(seed, mine, sizeof(mine)))
		return 0;
	for(const std::string &line : ProofLines(proofs))
	{
		OwnershipProof proof;
		if(SupporterProofNow(line, &proof) && proof.installation == mine)
		{
			s->config.supporter_proof = line;
			std::copy(seed, seed + 32, s->config.installation_key.begin());
			s->config.has_installation_key = true;
			return 1;
		}
	}
	return 0;
}

size_t ct_emote_packs(const char *proofs, const uint8_t seed[32], char *out, size_t size)
{
	char mine[64] = "";
	const bool inst = seed && ct_installation_public(seed, mine, sizeof(mine));
	bool supporter = false;
	std::set<std::string> owned;
	for(const std::string &line : ProofLines(proofs))
	{
		OwnershipProof p;
		if(!inst || CheckOwnershipProof(line, CTMOBILE_PROOF_PUBKEY, UnixNow(), &p) != OwnershipCheck::Valid || p.installation != mine)
			continue;
		if(p.kind == "supporter")
			supporter = true;
		else if(p.kind == "emote")
			owned.insert(p.id);
	}
	std::string json = "[";
	// The free pack (coplay::kEmotePacks, as web/js/emotemotion.js has it), then the packs whose files the app
	// has handed over (ct_emote_pack_data)
	for(const std::string &pack : EmotePackIds())
	{
		// A supporter has every pack but an earned one (Kindred), which needs its proof like anybody's
		if(pack == coplay::kFreeEmotePack || (supporter && !coplay::EmotePackEarned(pack)) || owned.count(pack))
			json += std::string(json.size() > 1 ? "," : "") + "\"" + pack + "\"";
	}
	json += "]";
	if(out && size > 0)
		Copy(json, out, size);
	return json.size();
}

void ct_session_set_emote_proofs(ct_session *s, const char *proofs, const uint8_t seed[32])
{
	if(!s || !seed)
		return;
	char mine[64] = "";
	if(!ct_installation_public(seed, mine, sizeof(mine)))
		return;
	std::lock_guard<std::mutex> lock(s->emote_mutex);
	s->emote_proofs.clear();
	for(const std::string &line : ProofLines(proofs))
	{
		OwnershipProof p;
		if(CheckOwnershipProof(line, CTMOBILE_PROOF_PUBKEY, UnixNow(), &p) == OwnershipCheck::Valid && p.kind == "emote"
			&& p.installation == mine)
			s->emote_proofs[p.id] = line;
	}
	// Signs an emote of a pack bought for the session (before the connection is made, as the Hello's proofs)
	if(!s->emote_proofs.empty() && !s->C())
	{
		std::copy(seed, seed + 32, s->config.installation_key.begin());
		s->config.has_installation_key = true;
	}
}

void ct_session_set_emotes(ct_session *s, const char *packs, const char *pack, int wheel)
{
	if(!s)
		return;
	std::lock_guard<std::mutex> lock(s->emote_mutex);
	s->emote_packs = packs ? packs : "free";
	s->emote_pack = pack && *pack ? pack : "free";
	s->emote_wheel = wheel != 0;
}

void ct_session_tell_clip(ct_session *s, int seconds)
{
	if(Client *c = s ? s->C() : nullptr)
		c->TellClip(static_cast<uint8_t>(std::clamp(seconds, 1, 255)));
}

int ct_session_emote(ct_session *s, const char *pack, int index)
{
	Client *c = s ? s->C() : nullptr;
	if(!c || !pack || index < 0 || index >= coplay::kEmotesPerPack)
		return 0;
	std::string proof;
	{
		std::lock_guard<std::mutex> lock(s->emote_mutex);
		const auto at = s->emote_proofs.find(pack);
		if(at != s->emote_proofs.end())
			proof = at->second;
	}
	return c->SendEmote(pack, static_cast<uint8_t>(index), proof) ? 1 : 0;
}

void ct_emote_pad(ct_session *s, ct_host *h, ct_pad *pad, int active, const char *packs, const char *pack, char *chosen, size_t chosen_size)
{
	if(chosen && chosen_size)
		chosen[0] = '\0';
	if(!pad || (!s && !h))
		return;
	ctemotes::Combo *combo = s ? &s->emote_combo : ctinternal::HostEmoteCombo(h);
	const ct_callbacks &cb = s ? s->cb : ctinternal::HostCallbacks(h);
	if(!combo)
		return;
	const std::vector<std::string> list = ctemotes::Packs(packs);
	std::string picked;
	const uint64_t now = SteadyMs();
	combo->Apply(pad->buttons, now, active != 0, list, pack ? pack : "free",
		[s, h](const std::string &p, int i) { return (s ? ct_session_emote(s, p.c_str(), i) : ct_host_emote(h, p.c_str(), i)) != 0; },
		&picked);
	if(chosen && chosen_size && !picked.empty())
		Copy(picked, chosen, chosen_size);
	if(combo->keep)
	{
		combo->keep = false;
		if(cb.emote)
			cb.emote(cb.user, "{\"keep\":true}");
	}
	// The display hears of the wheel when it changes, and while it plays an emote
	const std::string wheel = combo->WheelJson(now, list.size());
	if(cb.emote && (wheel != combo->told || combo->lit >= 0))
	{
		combo->told = wheel;
		cb.emote(cb.user, wheel.c_str());
	}
}

int ct_proofs_merge(const char *kept, const char *fresh, char *out, size_t out_size)
{
	std::vector<std::string> keep = ProofLines(fresh);
	if(std::none_of(keep.begin(), keep.end(), [](const std::string &l) { return SupporterProofNow(l); }))
	{
		for(const std::string &line : ProofLines(kept))
		{
			if(SupporterProofNow(line))
				keep.push_back(line);
		}
	}
	std::string all;
	for(const std::string &line : keep)
		all += (all.empty() ? "" : "\n") + line;
	if(!out || all.size() + 1 > out_size)
		return 0;
	Copy(all, out, out_size);
	return 1;
}

int ct_skin_check(const uint8_t *data, size_t size)
{
	if(!data || !size || size > kMaxSkinSize)
		return 0;
	const std::vector<uint8_t> file(data, data + size);
	return CheckSkinFile(file, CTMOBILE_SKIN_PUBKEY) == SkinCheck::Valid ? 1 : 0;
}

int ct_emote_pack_check(const uint8_t *data, size_t size)
{
	if(!data || !size || size > kMaxEmotePackSize)
		return 0;
	const std::vector<uint8_t> file(data, data + size);
	return CheckEmotePackFile(file, CTMOBILE_SKIN_PUBKEY) == EmotePackCheck::Valid ? 1 : 0;
}

int ct_plate_art_check(const uint8_t *data, size_t size)
{
	if(!data || !size || size > kMaxPlateArtSize)
		return 0;
	const std::vector<uint8_t> file(data, data + size);
	return CheckPlateArtFile(file, CTMOBILE_SKIN_PUBKEY) == PlateArtCheck::Valid ? 1 : 0;
}

int ct_emote_pack_data(const char *pack, const char *emotes, const char *feelings)
{
	if(!pack || !emotes || !feelings)
		return 0;
	auto split = [](const char *text) {
		std::vector<std::string> out(1);
		for(const char *c = text; *c; c++)
		{
			if(*c == ',')
				out.emplace_back();
			else
				out.back() += *c;
		}
		return out;
	};
	return SetEmotePackData(pack, split(emotes), split(feelings)) ? 1 : 0;
}

int ct_entrance_check(const uint8_t *data, size_t size)
{
	if(!data || !size || size > kMaxEntranceFileSize)
		return 0;
	const std::vector<uint8_t> file(data, data + size);
	return CheckEntranceFile(file, CTMOBILE_SKIN_PUBKEY) == EmotePackCheck::Valid ? 1 : 0;
}

void ct_session_want_inputs(ct_session *s, int on)
{
	if(!s)
		return;
	{
		std::lock_guard<std::mutex> lock(s->choice_mutex);
		s->inputs = on != 0;
		s->inputs_to_app = on != 0;
	}
	s->ApplyWant();
}

void ct_session_night_inputs(ct_session *s, int on)
{
	if(!s)
		return;
	{
		std::lock_guard<std::mutex> lock(s->choice_mutex);
		s->night_inputs = on != 0;
	}
	s->ApplyWant();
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

Client *SessionClient(ct_session *s) { return s ? s->C() : nullptr; }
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

namespace {
// Settings › Sound & Wi-Fi › "Warn about weak Wi-Fi" (ct_set_weak_warning), the desktop's default
std::atomic<int> weak_warning_percent{3};
}

double WeakWarningPercent() { return weak_warning_percent.load(); }

bool WeakLook(coplay::WeakNote &note, double loss_percent, uint64_t frames_lost_total)
{
	return note.Sample(SteadyMs(), loss_percent, frames_lost_total, WeakWarningPercent());
}

} // namespace ctinternal

void ct_set_weak_warning(int percent)
{
	ctinternal::weak_warning_percent = std::max(0, std::min(100, percent));
}

// ------------------------------------------------------------------ going live (ctlive.h)

extern "C" {

void ct_session_set_live(ct_session *s, int live, int leave_me_out)
{
	if(!s)
		return;
	{
		// With the guest's other choices, so that joining again keeps them (ApplyMedia, Rejoin)
		std::lock_guard<std::mutex> lock(s->choice_mutex);
		uint8_t m = static_cast<uint8_t>(s->media & ~(kMediaLive | kMediaNoStreams));
		if(live)
			m = static_cast<uint8_t>(m | kMediaLive);
		if(leave_me_out)
			m = static_cast<uint8_t>(m | kMediaNoStreams);
		s->media = m;
	}
	s->ApplyMedia();
}

void ct_session_set_twitch(ct_session *s, const char *login)
{
	if(!s)
		return;
	if(Client *c = s->C())
		c->SetTwitch(login && ctlive::TwitchLogin(login) ? login : "");
}

} // extern "C"

uint32_t ct_night_step_session(ct_night *night, ct_session *s, uint32_t *lead_ms)
{
	if(lead_ms)
		*lead_ms = 0;
	if(!night || !s)
		return 0;
	// Who is there, as the session lists them now: a player with a controller who may play counts for "all hands"
	std::vector<ctnight::Who> who;
	uint8_t you = 0;
	{
		std::lock_guard<std::mutex> lock(s->mutex);
		if(!s->has_state)
			return 0;
		you = s->state.your_slot;
		for(const Participant &p : s->state.participants)
			who.push_back({ p.slot, p.name, p.controller != ControllerKind::None && (p.flags & kParticipantCanControl) != 0 });
	}
	return night->Step(who, you, s->ears, lead_ms);
}
