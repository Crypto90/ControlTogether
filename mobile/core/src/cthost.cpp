// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Sharing from the phone or tablet (ctmobile.h, "hosting"): coplay's Host as the desktop app runs
// it while sharing, fed by one's own console (ct_console), game computer (ct_gc) or this device's
// own screen (ct_host_share_device), with what the desktop's Host page offers around it: the
// meeting point, friends in a web browser, a relay, the list of public rooms and the room code
// (gui/src/coplayrooms.cpp does the same two with Qt), and the host's own voice chat.

#include "ctmobile.h"
#include "ctinternal.h"
#include "ctguest_internal.h"
#include "ctroom_internal.h"
#include "ctclip_internal.h"
#include "ctlive_internal.h"
#include "ctemotes.h"
#include "ctnight_internal.h"
#include "ctqueue_internal.h"

#include <coplay/desktop.h>
#include <coplay/friends_crypto.h>
#include <coplay/host.h>
#include <coplay/entrances.h>
#include <coplay/nameplates.h>
#include <coplay/invite.h>
#include <coplay/meet.h>
#include <coplay/ownership.h>
#include <coplay/reachhelp.h>
#include <coplay/relay.h>
#include <coplay/roomcode.h>
#include <coplay/stun.h>
#include <coplay/supporter.h>
#include <coplay/web.h>

#include <opus.h>

#if CTMOBILE_CONSOLE
#include "coplayupnp.h" // the desktop's port forwarding through the router (miniupnpc, built for the console library)
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#ifndef CTMOBILE_RELAY_ADDRESS
#define CTMOBILE_RELAY_ADDRESS ""
#endif
#ifndef CTMOBILE_RELAY_IDENTITY
#define CTMOBILE_RELAY_IDENTITY ""
#endif
#ifndef CTMOBILE_SUPPORTER_PUBKEY
#define CTMOBILE_SUPPORTER_PUBKEY ""
#endif

using namespace coplay;

namespace {

/** Friends in a room without a relay: eight with the host (16 with a relay: kRoomGuests). */
constexpr size_t kDirectGuests = 7;

void Out(const std::string &text, char *out, size_t size)
{
	if(!out || !size)
		return;
	const size_t n = std::min(text.size(), size - 1);
	std::memcpy(out, text.data(), n);
	out[n] = '\0';
}

std::string Js(const std::string &s)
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
	s.reserve(n * 2);
	for(size_t i = 0; i < n; i++)
	{
		s += digits[d[i] >> 4];
		s += digits[d[i] & 15];
	}
	return s;
}

std::string RandomHex(size_t bytes)
{
	std::vector<uint8_t> raw(bytes);
	RandomBytes(raw.data(), raw.size());
	return Hex(raw.data(), raw.size());
}

std::string BlobHex(const BlobRef &b) { return b.Valid() ? Hex(b.hash.data(), b.hash.size()) : std::string(); }

/** A value in a form (application/x-www-form-urlencoded): everything but the unreserved characters escaped. */
std::string FormValue(const std::string &s)
{
	std::string out;
	for(unsigned char c : s)
	{
		if((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~')
			out += static_cast<char>(c);
		else
		{
			char b[4];
			std::snprintf(b, sizeof(b), "%%%02X", c);
			out += b;
		}
	}
	return out;
}

std::string Form(const std::vector<std::pair<std::string, std::string>> &fields)
{
	std::string body;
	for(const auto &f : fields)
		body += (body.empty() ? "" : "&") + f.first + "=" + FormValue(f.second);
	return body;
}

// What the list answers is a small JSON object; these read one field of it at its top level, which is all it needs.
size_t JsonField(const std::string &body, const std::string &key)
{
	const std::string quoted = "\"" + key + "\"";
	size_t at = 0;
	while((at = body.find(quoted, at)) != std::string::npos)
	{
		size_t p = at + quoted.size();
		while(p < body.size() && (body[p] == ' ' || body[p] == '\t' || body[p] == '\n' || body[p] == '\r'))
			p++;
		if(p < body.size() && body[p] == ':')
		{
			p++;
			while(p < body.size() && (body[p] == ' ' || body[p] == '\t' || body[p] == '\n' || body[p] == '\r'))
				p++;
			return p;
		}
		at = p;
	}
	return std::string::npos;
}

bool JsonBool(const std::string &body, const std::string &key)
{
	const size_t p = JsonField(body, key);
	return p != std::string::npos && body.compare(p, 4, "true") == 0;
}

int JsonInt(const std::string &body, const std::string &key, int fallback)
{
	const size_t p = JsonField(body, key);
	if(p == std::string::npos || p >= body.size() || !(body[p] == '-' || (body[p] >= '0' && body[p] <= '9')))
		return fallback;
	return std::atoi(body.c_str() + p);
}

std::string JsonText(const std::string &body, const std::string &key)
{
	size_t p = JsonField(body, key);
	if(p == std::string::npos || p >= body.size() || body[p] != '"')
		return std::string();
	std::string out;
	for(p++; p < body.size() && body[p] != '"'; p++)
	{
		if(body[p] == '\\' && p + 1 < body.size())
		{
			p++;
			const char e = body[p];
			if(e == 'n')
				out += '\n';
			else if(e == 't')
				out += '\t';
			else if(e == 'u' && p + 4 < body.size())
			{
				const unsigned v = static_cast<unsigned>(std::strtoul(body.substr(p + 1, 4).c_str(), nullptr, 16));
				p += 4;
				if(v < 0x80)
					out += static_cast<char>(v);
				else if(v < 0x800)
				{
					out += static_cast<char>(0xc0 | (v >> 6));
					out += static_cast<char>(0x80 | (v & 0x3f));
				}
				else
				{
					out += static_cast<char>(0xe0 | (v >> 12));
					out += static_cast<char>(0x80 | ((v >> 6) & 0x3f));
					out += static_cast<char>(0x80 | (v & 0x3f));
				}
			}
			else
				out += e;
		}
		else
			out += body[p];
	}
	return out;
}

const char *ModeOf(MixMode m)
{
	switch(m)
	{
		case MixMode::Together: return "together";
		case MixMode::LastActive: return "turns";
		case MixMode::HostOnly: return "host";
		default: return "each";
	}
}

/** How the list of public rooms names who controls (gui/src/streamsession_coplay.cpp, ControlName). */
const char *ControlOf(MixMode m)
{
	switch(m)
	{
		case MixMode::LastActive: return "turns";
		case MixMode::HostOnly: return "host";
		case MixMode::EachOwn: return "each";
		default: return "all";
	}
}

const char *PolicyOf(JoinPolicy p)
{
	switch(p)
	{
		case JoinPolicy::WatchFirst: return "watch";
		case JoinPolicy::Ask: return "ask";
		default: return "open";
	}
}

/** The first letter of a name, as the list shows players (only initials, never names); "?" for none. */
std::string Initial(const std::string &name)
{
	size_t i = 0;
	while(i < name.size() && (name[i] == ' ' || name[i] == '\t'))
		i++;
	if(i >= name.size())
		return "?";
	const unsigned char c = static_cast<unsigned char>(name[i]);
	if(c < 0x80)
	{
		if((c >= 'a' && c <= 'z'))
			return std::string(1, static_cast<char>(c - 'a' + 'A'));
		if((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
			return std::string(1, static_cast<char>(c));
		return "?";
	}
	// A letter beyond ASCII: kept as it is, the whole of it
	size_t n = (c >= 0xf0) ? 4 : (c >= 0xe0) ? 3 : (c >= 0xc0) ? 2 : 1;
	return name.substr(i, std::min(n, name.size() - i));
}

bool TitleId(const std::string &id)
{
	if(id.size() != 9)
		return false;
	for(size_t i = 0; i < 9; i++)
	{
		const char c = id[i];
		if(i < 4 ? !(c >= 'A' && c <= 'Z') : !(c >= '0' && c <= '9'))
			return false;
	}
	return true;
}

uint64_t SteadyMs()
{
	return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count());
}

/** The list of public rooms next to a meeting point (psrpt_meet.php → psrpt_rooms.php). */
std::string RoomsUrlFor(const std::string &meet_url)
{
	const std::string meet = "psrpt_meet.php";
	if(meet_url.size() > meet.size() && meet_url.compare(meet_url.size() - meet.size(), meet.size(), meet) == 0)
		return meet_url.substr(0, meet_url.size() - meet.size()) + "psrpt_rooms.php";
	return std::string();
}

bool ProjectRelay(RelayLink &link)
{
	const std::string address = CTMOBILE_RELAY_ADDRESS;
	const std::string identity = CTMOBILE_RELAY_IDENTITY;
	if(address.empty() || identity.empty())
		return false;
	return DecodeRelayLink("psrpt-relay://" + address + "/" + identity, link, nullptr);
}

struct RoomText
{
	bool listed = false;
	std::string title;
	std::string game;
	std::string lang;
	std::string console;
	std::string title_id;
	bool gc = false;
	std::string cover;
};

/** A picture of the game on Sony's image server, as the list shows one (CoPlayRooms::IsCover). */
bool IsCover(const std::string &url)
{
	const std::string at = "https://image.api.playstation.com/";
	return url.size() > at.size() && url.size() < 512 && url.compare(0, at.size(), at) == 0
		&& url.find_first_of("\"'<> \\") == std::string::npos;
}

/** Gathers 16-bit samples of any rate into 48 kHz stereo Opus frames of 10 ms, as a console sends its sound. */
class GamePacker
{
	public:
		~GamePacker()
		{
			if(encoder)
				opus_encoder_destroy(encoder);
		}

		template<typename Out>
		void Push(const int16_t *pcm, size_t frames, int channels, int rate, Out out)
		{
			if(!pcm || !frames || channels < 1 || rate < 8000)
				return;
			if(!encoder)
			{
				int err = 0;
				encoder = opus_encoder_create(48000, 2, OPUS_APPLICATION_RESTRICTED_LOWDELAY, &err);
				if(err != OPUS_OK)
				{
					encoder = nullptr;
					return;
				}
				opus_encoder_ctl(encoder, OPUS_SET_BITRATE(160000)); // as the desktop's This computer
				opus_encoder_ctl(encoder, OPUS_SET_COMPLEXITY(3));
			}
			// Stereo, continuing from the last frame of the call before (no seam between calls)
			std::vector<int16_t> work;
			work.reserve((frames + 1) * 2);
			if(have_tail)
				work.insert(work.end(), tail, tail + 2);
			for(size_t i = 0; i < frames; i++)
			{
				const int16_t l = pcm[i * channels];
				const int16_t r = channels > 1 ? pcm[i * channels + 1] : l;
				work.push_back(l);
				work.push_back(r);
			}
			const size_t n = work.size() / 2;
			if(rate == 48000)
				out_pcm.insert(out_pcm.end(), work.begin() + (have_tail ? 2 : 0), work.end());
			else if(n >= 2)
			{
				const double step = static_cast<double>(rate) / 48000.0;
				for(; phase < static_cast<double>(n - 1); phase += step)
				{
					const size_t i = static_cast<size_t>(phase);
					const double f = phase - static_cast<double>(i);
					out_pcm.push_back(static_cast<int16_t>(work[i * 2] * (1 - f) + work[(i + 1) * 2] * f));
					out_pcm.push_back(static_cast<int16_t>(work[i * 2 + 1] * (1 - f) + work[(i + 1) * 2 + 1] * f));
				}
				phase -= static_cast<double>(n - 1);
			}
			tail[0] = work[(n - 1) * 2];
			tail[1] = work[(n - 1) * 2 + 1];
			have_tail = rate != 48000; // at 48 kHz nothing is interpolated
			size_t at = 0;
			uint8_t packet[1500];
			while(out_pcm.size() - at >= 480 * 2)
			{
				const int bytes = opus_encode(encoder, out_pcm.data() + at, 480, packet, sizeof(packet));
				if(bytes > 0)
					out(packet, static_cast<size_t>(bytes));
				at += 480 * 2;
			}
			out_pcm.erase(out_pcm.begin(), out_pcm.begin() + static_cast<std::ptrdiff_t>(at));
		}

	private:
		OpusEncoder *encoder = nullptr;
		std::vector<int16_t> out_pcm;
		int16_t tail[2] = {0, 0};
		bool have_tail = false;
		double phase = 0;
};

} // namespace

// Turns, each their own controller, a game computer's modes, the chat's marks, the room link: the
// section "turns, each their own, chat" at the end
struct HostExtras;
std::shared_ptr<HostExtras> NewHostExtras();
std::string ExtrasState(ct_host *h);
bool ExtrasPads(ct_host *h);
void ExtrasHook(ct_host *h, coplay::HostCallbacks &hcb);
void ExtrasGc(ct_host *h);
void ExtrasStop(ct_host *h);
/** What the host's app is told once (the state's "notice"). */
void ExtrasNotice(ct_host *h, const std::string &text);
// A guest runs the viewer queue (ct_host_queue_manager): that guest left, and its presses
void QueueManagerCheck(ct_host *h);
void QueueControlled(ct_host *h, uint8_t slot, const coplay::QueueControl &c);

struct ct_host
{
	HostConfig config;
	std::unique_ptr<Host> host;
	ct_callbacks cb{};
	std::string name;
	std::mutex mutex;
	ct_console *console = nullptr;
	ct_gc *gc = nullptr;
	bool device = false;
	/** Who controlled before This device was shared (it makes it Only me): back to it when a console or game computer comes instead. */
	MixMode mix_before_device = MixMode::Together;
	/** No game at all (ct_host_share_talk): the players only talk, see each other and write. */
	bool talk = false;
	/** The controller's emote wheel (ct_emote_pad, ct_host_set_emotes), and how many friends are in the room. */
	ctemotes::Combo emote_combo;
	std::mutex emote_mutex;
	std::string emote_packs = "free";
	std::string emote_pack = "free";
	bool emote_wheel = true;
	std::atomic<int> guest_count{0};
	std::string twitch; // ct_host_set_twitch: ours for the room list, first in it
	std::shared_ptr<HostExtras> extras = NewHostExtras();
	/** A streamer's viewer queue (ctqueue.cpp): off until ct_host_queue_on. */
	std::shared_ptr<ctqueue::Queue> queue = ctqueue::NewQueue(this);
	/**
	 * A guest runs it (ct_host_queue_manager), with mutex: the slot as last seen (to notice that guest leaving),
	 * and the Twitch login whose chat that guest reads for "!join" ("" none; QueueAction::Chat).
	 */
	uint8_t queue_manager_seen = 0;
	std::string queue_manager_twitch;
	bool queue_manager_chat = false;
	/** The names of those removed or blocked, with mutex: the stream's last scene does not list them (js/live/scenes.js). */
	std::vector<std::string> removed;
	/** One of the stream's chats is read here, and its Twitch channel (ct_host_queue_chat). */
	std::string queue_twitch;
	bool queue_chat = false;

	// What friends get to join, made at the start (and again when the relay falls back)
	std::string address;
	std::string invite;
	std::string web_link;
	std::string meet_invite; // Invite::meet: "" for the default meeting point
	std::string stun_text;
	/** The page for friends without the app (ct_host_set_servers). */
	std::string web_page = kDefaultWebUrl;
	bool meet_on = true;
	bool web_wanted = true;
	bool relay_project = false;
	/** The project's relay is gone, friends join this device: no more strangers from here on (OnReach()). */
	bool fell_back = false;
	/** RelayGone() has begun. */
	bool relay_going = false;
	/** One new key at a time (the app's threads, the host's own); a new key may bring on RelayGone() with another one. */
	std::recursive_mutex key_mutex;
	uint64_t keys_made = 0;
	/** The room was public then: it stays off the list, whatever the app says of the room. With room_mutex. */
	bool made_private = false;
	/** Guests of this room get to this host (the meeting point has its note, a relay chosen serves it): only then it is listed. The room thread's. */
	ListedRoom list_place;

	// The room, as the list shows it and the room code leads to it
	std::mutex room_mutex;
	std::condition_variable room_wake;
	std::thread room_thread;
	bool room_stop = false;
	bool room_changed = true;
	/** Something new to send (a picture), without the room itself having changed. */
	bool room_poke = false;
	RoomText room;
	std::string supporter_key;
	/** The host's own nameplate (ct_host_set_plate), "" for none, and its entrance (ct_host_set_entrance), "" for Pop in. */
	std::string plate;
	std::string entrance;
	/**
	 * The host's controller as the list shows it (ct_host_set_pad): its JSON ("" for none), and for a
	 * bought skin its id, its ownership proof and this installation's key, which signs it for the room.
	 */
	std::string pad_json;
	std::string pad_skin;
	std::string pad_proof;
	InstallationPrivateKey pad_seed{};
	bool pad_signs = false;
	std::string rooms_url;
	// The list's side of the room (only the room thread changes these, under room_mutex)
	std::string room_id = RandomHex(8);
	std::string room_token = RandomHex(16);
	bool room_announced = false;
	std::string list_problem;
	std::string announced_form;
	uint64_t next_announce = 0;
	// The room code
	std::string code_shown;
	bool code_kept = false;
	bool code_refused = false;
	bool code_sent = false;
	std::string code_problem;
	std::string code_alias_id;
	friends::CodeAlias code_alias;
	std::string code_token = RandomHex(16);
	std::string code_invite;
	// The room's pictures for the list (ct_host_room_picture, ct_host_room_faces), and how often it takes them
	std::vector<uint8_t> picture;
	bool picture_new = false;
	uint64_t next_picture = 0;
	int picture_ms = 0;
	std::vector<std::vector<uint8_t>> faces;
	bool faces_sent = true;
	bool faces_ever = false;
	/** What the code was last sent to lead to: sent again at once when that changes. */
	std::string code_for;
	uint64_t next_code = 0;

	// This device's sound, and the host's own voice
	std::mutex audio_mutex;
	GamePacker game;
	bool mic_open = false;
	bool mic_muted = false;
	ctguest::VoiceGate mic_gate; // quiet stretches left out, as the desktop's voice chat
	OpusEncoder *mic_encoder = nullptr;
	std::vector<int16_t> mic;
	double mic_phase = 0;
	std::mutex voice_mutex;
	std::map<uint8_t, OpusDecoder *> voices;
	/** What sharing heard and saw for the game night (ct_night_step_host): friends' voices, the own one, everybody's buttons. */
	ctnight::Ears ears;

	~ct_host()
	{
		if(mic_encoder)
			opus_encoder_destroy(mic_encoder);
		for(auto &v : voices)
			opus_decoder_destroy(v.second);
	}

	/** Who is here, for clips (ctclip_internal.h). */
	void ClipPeople(const std::vector<GuestInfo> &guests)
	{
		std::vector<ctclip::Who> people(1);
		people[0].person.name = name;
		people[0].person.self = true;
		people[0].camera = (host->LocalMedia() & kMediaCamera) != 0;
		people[0].avatar = host->OwnAvatar();
		people[0].controller = host->OwnController();
		people[0].look = host->OwnLook();
		people[0].wears = host->OwnWears();
		for(const GuestInfo &g : guests)
		{
			ctclip::Who w;
			w.person.slot = g.slot;
			w.person.name = g.name;
			w.person.left_out = (g.media & kMediaNoStreams) != 0;
			w.camera = (g.media & kMediaCamera) != 0;
			w.avatar = g.avatar;
			w.controller = g.controller;
			w.look = g.look;
			w.wears = g.wears;
			people.push_back(std::move(w));
		}
		ctclip::People(people, [this](const BlobRef &ref) { return host->Avatar(ref.hash); });
	}

	/** Who is here, as a guest's state has them (the host first, slot 0), for the app's lists. */
	void SendState()
	{
		if(!host)
			return;
		ClipPeople(host->Guests());
		// The viewer queue as it is now; to the guest that runs it, when one does
		const ctqueue::Room queue_room = ctinternal::HostQueueRoom(this);
		ctqueue::Share(*queue, queue_room);
		if(!cb.state)
			return;
		const std::vector<GuestInfo> guests = host->Guests();
		if(!guests.empty())
			had_friend = true;
		std::string own_plate, own_entrance;
		{
			std::lock_guard<std::mutex> lock(room_mutex);
			own_plate = plate;
			own_entrance = entrance;
		}
		std::string j = "{\"you\":0,\"mode\":\"" + std::string(ModeOf(host->GetMixMode())) + "\"";
		j += ",\"locked\":" + std::string(host->Locked() ? "true" : "false");
		j += ",\"players\":[{\"slot\":0,\"name\":" + Js(name) + ",\"host\":true,\"canControl\":true,\"inControl\":"
			+ (host->HostInControl() ? "true" : "false") + ",\"avatar\":\"" + BlobHex(host->OwnAvatar()) + "\""
			+ ",\"media\":" + std::to_string(host->LocalMedia()) + ",\"plate\":" + Js(own_plate) + ",\"entrance\":" + Js(own_entrance) + "}";
		for(const GuestInfo &g : guests)
		{
			j += ",{\"slot\":" + std::to_string(g.slot) + ",\"name\":" + Js(g.name) + ",\"host\":false";
			j += ",\"canControl\":" + std::string(g.can_control ? "true" : "false");
			j += ",\"inControl\":" + std::string(g.in_control ? "true" : "false");
			j += ",\"controller\":" + std::to_string(static_cast<int>(g.controller));
			j += ",\"battery\":" + std::to_string(g.battery) + ",\"media\":" + std::to_string(g.media);
			j += ",\"rtt\":" + std::to_string(g.rtt_ms) + ",\"web\":" + std::string(g.web ? "true" : "false");
			j += ",\"supporter\":" + std::string(g.supporter ? "true" : "false");
			j += ",\"desktop\":" + std::string(g.desktop ? "true" : "false") + PlayerJson(g);
			// Runs the viewer queue for their stream (ct_host_queue_manager)
			j += ",\"runsQueue\":" + std::string(g.slot != 0 && g.slot == queue_room.manager ? "true" : "false");
			j += ",\"plate\":" + Js(WornOf(g.wears, "plate"));
			// The entrance they arrive in, as the host checked it ("" for Pop in)
			j += ",\"entrance\":" + Js(WornOf(g.wears, "entrance"));
			j += ",\"avatar\":\"" + BlobHex(g.avatar) + "\"}";
		}
		j += "],\"removed\":[";
		{
			std::lock_guard<std::mutex> lock(mutex);
			for(size_t i = 0; i < removed.size(); i++)
				j += (i ? "," : "") + Js(removed[i]);
		}
		j += "],\"pending\":[";
		bool first = true;
		for(const PendingGuest &p : host->Pending())
		{
			j += std::string(first ? "" : ",") + "{\"id\":\"" + std::to_string(p.id) + "\",\"name\":" + Js(p.name)
				+ ",\"web\":" + (p.web ? "true" : "false") + "}";
			first = false;
		}
		const HostReach r = host->Reach();
		j += "],\"meet\":" + std::to_string(static_cast<int>(r.meet)) + ",\"meetTaken\":" + Bool(r.meet_taken) + ",\"publicAddress\":" + Js(r.public_address)
			+ ",\"mapping\":" + std::to_string(static_cast<int>(r.mapping)) + ",\"stunSilent\":" + Bool(r.stun_silent && r.public_address.empty());
		{
			std::lock_guard<std::mutex> lock(mutex);
			j += ",\"invite\":" + Js(invite) + ",\"web\":" + Js(web_link);
			j += ",\"source\":\"" + std::string(console || asleep ? "console" : gc ? "gc" : device ? "device" : talk ? "talk" : "") + "\"";
		}
		{
			std::lock_guard<std::mutex> lock(room_mutex);
			j += ",\"code\":" + Js(code_kept ? code_shown : std::string()) + ",\"codeProblem\":" + Js(code_problem);
			j += ",\"listed\":" + std::string(room_announced && list_problem.empty() ? "true" : "false");
			j += ",\"listProblem\":" + Js(room.listed ? list_problem : std::string());
			j += ",\"madePrivate\":" + std::string(made_private ? "true" : "false");
			j += ",\"previewMs\":" + std::to_string(room.listed && room_announced && preview_on ? picture_ms : 0);
		}
		j += RoomJson(r);
		j += ",\"relay\":" + std::to_string(static_cast<int>(r.relay)) + ",\"relayError\":" + Js(r.relay_error);
		j += ",\"relayFallback\":" + std::string(r.relay_fallback ? "true" : "false");
		// A friend tried and could not get in through the two routers: how often, what helps, and what to send them
		j += ",\"unreached\":" + std::to_string(friend_unreached.load()) + ",\"hadFriend\":" + Bool(had_friend || !guests.empty());
		if(friend_unreached)
		{
			const std::string link = [this] { std::lock_guard<std::mutex> lock(mutex); return web_link.empty() ? invite : web_link; }();
			j += ",\"helpSteps\":" + StepsJson(FriendUnreachedSteps(Facts(host->Port(), config.web.enabled ? config.web.port : 0)))
				+ ",\"helpMessage\":" + Js(FriendUnreachedMessage(link));
		}
		j += ExtrasState(this);
		// The viewer queue: how it works, who plays, who waits, who runs it (ctroom.h)
		j += ctqueue::StateJson(*queue, queue_room) + "}";
		cb.state(cb.user, j.c_str());
	}

	/** The app removes or blocks a player: noted for the stream before the state says that they left. */
	void Remove(int slot, bool block)
	{
		for(const GuestInfo &g : host->Guests())
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(g.slot == slot && std::find(removed.begin(), removed.end(), g.name) == removed.end())
				removed.push_back(g.name);
		}
		host->KickGuest(static_cast<uint8_t>(slot), block);
	}

	void Mixed()
	{
		if(ExtrasPads(this))
			return; // a game computer: every player's controller
		const PadState p = host->MixedInput();
		if(console)
			ctinternal::ConsoleMixed(console, p);
		else if(gc)
			ctinternal::GcMixed(gc, p);
	}

	/** The invite friends use, and the link for web browsers, as they are now. Under mutex. */
	void MakeInvites()
	{
		Invite inv;
		inv.port = host->Port();
		inv.secret = config.secret;
		if(meet_on)
			inv.meet = meet_invite;
		const bool relay = config.relay.Valid() && !fell_back;
		if(relay)
		{
			// Every invite names the relay: this device's own port lets nobody in then
			inv.host = config.relay.host;
			inv.port = config.relay.port;
		}
		else
			inv.host = own_address.empty() ? address : own_address; // the address written down leads here from anywhere
		invite = (inv.host.empty() && !meet_on) ? std::string() : EncodeInvite(inv);
		// What the list and the room code give: an invite that names no address (the meeting point finds the host)
		Invite anywhere = inv;
		anywhere.host.clear();
		code_invite = meet_on ? EncodeInvite(anywhere) : invite;
		web_link.clear();
		if(host->WebGuestsOn() || (relay && config.web.enabled))
		{
			const std::string console_kind = console ? (ctinternal::ConsoleStream(console).ps5 ? "ps5" : "ps4") : gc ? "pc" : "";
			web_link = WebInviteLink(web_page, config.secret, meet_invite, WebStunForLink(stun_text), name, console_kind);
		}
	}

	void OnReach()
	{
		const HostReach r = host->Reach();
		bool gone = false;
		{
			std::lock_guard<std::mutex> lock(mutex);
			// Once: the new key below says so again, on this thread
			gone = r.relay_fallback && !relay_going;
			relay_going = relay_going || gone;
		}
		if(gone)
			RelayGone(r);
		SendState();
		// The list, the code and the room link wait for the meeting point and the relay. After the state: what
		// the room thread says of the list next is the last word
		if(!gone)
			RoomChanged();
	}

	/** The project's relay turned the key away: friends join this device directly now (the desktop's CoPlayCheckRelayGone). */
	void RelayGone(const HostReach &r);
	/** A relay is chosen and does not serve this session right now. */
	bool WaitsForRelay()
	{
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(!config.relay.Valid() || fell_back)
				return false;
		}
		return host->Reach().relay != RelayState::Ok;
	}

	void RoomChanged()
	{
		{
			std::lock_guard<std::mutex> lock(room_mutex);
			room_changed = true;
		}
		room_wake.notify_all();
	}

	// ------------------------------------------------------------------ the list of public rooms and the room code

	/** One request to the list, on the room thread; the answer's body, or nothing when none came. */
	bool Ask(const std::string &body, std::string &answer)
	{
		if(!cb.http_post || rooms_url.empty())
			return false;
		HttpResponse response;
		if(!cb.http_post(cb.user, &response, rooms_url.c_str(), body.c_str(), 10000))
			return false;
		answer = response.body;
		return true;
	}

	std::string OwnTwitch()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return twitch;
	}

	/** The room as the list takes it (gui/src/coplayrooms.cpp, CoPlayRoomAnnouncer::Announce). */
	/**
	 * The host's controller for the list (docs/public-rooms.md "The host's controller"): its JSON, and for
	 * a bought skin its proof with this installation's signature over the room and the skin (the list
	 * checks both; a supporter's room needs neither). `fields` gets them; nothing for none.
	 */
	void PadFields(std::vector<std::pair<std::string, std::string>> &f, const std::string &json, const std::string &skin,
		const std::string &proof, const InstallationPrivateKey &seed, bool signs)
	{
		if(json.empty())
			return;
		f.push_back({"pad", json});
		if(skin.empty() || proof.empty() || !signs)
			return;
		const std::string words = "psrpt-own1 skin in this room" + room_id + skin;
		InstallationSignature sig{};
		if(!SignWithInstallation(seed, std::vector<uint8_t>(words.begin(), words.end()), sig))
			return;
		f.push_back({"pad_proof", proof});
		f.push_back({"pad_sig", Base64UrlEncode(sig.data(), sig.size())});
	}

	std::string AnnounceForm(const RoomText &r, const std::string &code_inv, const std::string &web, const std::string &supporter)
	{
		const std::vector<GuestInfo> guests = host->Guests();
		std::string initials = Initial(name);
		for(const GuestInfo &g : guests)
			initials += Initial(g.name);
		std::string key;
		if(!supporter.empty())
		{
			// Only while valid, and the list is the project's own (no other list exists for these apps)
			if(CheckSupporterKey(supporter, CTMOBILE_SUPPORTER_PUBKEY, static_cast<int64_t>(std::time(nullptr)), {}) == SupporterCheck::Valid)
				key = supporter;
		}
		std::vector<std::pair<std::string, std::string>> f = {
			{"v", "1"}, {"action", "announce"}, {"id", room_id}, {"token", room_token},
			{"title", r.title.empty() ? name + "'s room" : r.title}, {"lang", r.lang}, {"game", r.game}, {"host", name},
			{"players", std::to_string(1 + guests.size())}, {"max", std::to_string(host->MaxGuests() + 1)},
			{"policy", PolicyOf(host->GetJoinPolicy())}, {"control", ControlOf(host->GetMixMode())},
			{"web", web.empty() ? "0" : "1"}, {"invite", code_inv}, {"proto", std::to_string(kProtocolVersion)},
			{"title_id", TitleId(r.title_id) ? r.title_id : std::string()}, {"console", r.console}, {"cover", IsCover(r.cover) ? r.cover : std::string()},
			{"initials", initials}, {"twitch", ctlive::RoomTwitch(OwnTwitch(), guests)}};
		if(r.gc)
			f.push_back({"gc", "1"});
		if(!key.empty())
			f.push_back({"supporter", key});
		{
			std::lock_guard<std::mutex> lock(room_mutex);
			PadFields(f, pad_json, pad_skin, pad_proof, pad_seed, pad_signs);
		}
		return Form(f);
	}

	/** The players' pictures to the list, on the room thread with `lock` held (let go while asking). */
	void SendFaces(std::unique_lock<std::mutex> &lock)
	{
		std::string parts;
		bool any = false;
		for(size_t i = 0; i < faces.size(); i++)
		{
			const std::vector<uint8_t> &f = faces[i];
			const bool ok = !f.empty() && f.size() <= 8 * 1024;
			parts += (i ? "," : "") + (ok ? Base64UrlEncode(f.data(), f.size()) : std::string());
			any = any || ok;
		}
		faces_sent = true;
		// Nobody with a picture: nothing to send, the list shows initials
		if(!any && !faces_ever)
			return;
		faces_ever = faces_ever || any;
		const std::string form = Form({{"v", "1"}, {"action", "faces"}, {"id", room_id}, {"token", room_token}, {"faces", parts}});
		lock.unlock();
		std::string answer;
		const bool got = Ask(form, answer);
		lock.lock();
		// Not taken (the room was not there yet, for one): again with the next announcement
		if(!got || !JsonBool(answer, "ok"))
			faces_sent = false;
	}

	void RoomLoop()
	{
		std::unique_lock<std::mutex> lock(room_mutex);
		while(!room_stop)
		{
			RoomLoopExtras(lock);
			const uint64_t now = SteadyMs();
			const bool changed = room_changed;
			room_changed = false;
			room_poke = false;
			RoomText r = room;
			const std::string supporter = supporter_key;
			// Nothing of the host's or the invites' while holding the room's lock: they call back
			lock.unlock();
			std::string code_inv, web;
			Secret key;
			{
				std::lock_guard<std::mutex> l(mutex);
				code_inv = code_invite;
				web = web_link;
				key = config.secret; // before what is heard of its room: NewKey() has told the host then
			}
			const bool locked = host->Locked();
			const HostReach reach = host->Reach();
			const bool no_relay = WaitsForRelay();
			lock.lock();
			// Off the list since (the relay went): what was read above is the new invite, which is not for it
			r.listed = r.listed && room.listed;
			const bool can_list = meet_on && !rooms_url.empty() && !code_inv.empty();
			// Listed only once the room is this host's at the meeting point
			const bool list_ready = list_place.Look(key, reach.meet, reach.meet_taken, !no_relay);

			// The list of public rooms
			if(r.listed && can_list && list_ready && !locked)
			{
				lock.unlock();
				const std::string form = AnnounceForm(r, code_inv, web, supporter);
				lock.lock();
				if(changed || form != announced_form || now >= next_announce)
				{
					lock.unlock();
					std::string answer;
					const bool got = Ask(form, answer);
					lock.lock();
					const bool on_now = !room_announced;
					room_announced = true;
					announced_form = form;
					std::string problem;
					int poll = 15000;
					if(!got)
						problem = "The list of public rooms did not answer.";
					else if(!JsonBool(answer, "ok"))
					{
						problem = JsonText(answer, "error");
						if(problem.empty())
							problem = "The list of public rooms did not take the room.";
					}
					else
					{
						poll = JsonInt(answer, "poll", 15000);
						// A list that says nothing about pictures does not know them
						const int was = picture_ms;
						picture_ms = JsonInt(answer, "preview", 0);
						if(picture_ms > 0 && was <= 0)
							next_picture = SteadyMs() + 1500; // the first one soon, so that the room does not wait without one
						if(answer.find("\"preview\"") != std::string::npos && !faces_sent)
							SendFaces(lock);
						if(picture_ms != was)
						{
							lock.unlock();
							SendState();
							lock.lock();
						}
					}
					next_announce = SteadyMs() + static_cast<uint64_t>(std::max(5000, std::min(60000, poll)));
					if(problem != list_problem || on_now)
					{
						list_problem = problem;
						lock.unlock();
						SendState();
						lock.lock();
					}
				}
				// A picture of the game, as often as the list takes one
				if(room_announced && picture_ms > 0 && picture_new && preview_on && SteadyMs() >= next_picture)
				{
					const std::string form = Form({{"v", "1"}, {"action", "preview"}, {"id", room_id}, {"token", room_token},
						{"image", Base64UrlEncode(picture.data(), picture.size())}});
					picture_new = false;
					next_picture = SteadyMs() + static_cast<uint64_t>(std::max(15000, std::min(600000, picture_ms)));
					lock.unlock();
					std::string answer;
					Ask(form, answer); // one that did not arrive is simply missing until the next
					lock.lock();
				}
				if(room_announced && !faces_sent)
					SendFaces(lock);
			}
			else if(room_announced)
			{
				// Off the list: not public any more, closed to newcomers, or its invite leads to another host (or not
				// here yet, a new one); the list forgets its pictures with it
				room_announced = false;
				room_poke = true; // and then why, below
				announced_form.clear();
				list_problem.clear();
				picture_ms = 0;
				faces_sent = false;
				lock.unlock();
				std::string answer;
				Ask(Form({{"v", "1"}, {"action", "remove"}, {"id", room_id}, {"token", room_token}}), answer);
				SendState();
				lock.lock();
			}
			else if(r.listed)
			{
				// Public, but not on the list now: without the meeting point it cannot be; closed, it is not meant to
				const std::string problem = !can_list ? "A public room needs the meeting point (Settings › Network)."
					: list_ready ? ""
					: reach.meet_taken ? "Another session already uses this room's invite: make a new invite, then the room is listed."
					: reach.meet == MeetState::Failed ? "The meeting point does not answer, so nobody could join: the room is listed once it does." : "";
				const bool tell = can_list && list_place.TellTaken();
				if(problem != list_problem || tell)
				{
					list_problem = problem;
					lock.unlock();
					if(tell)
						ExtrasNotice(this, RoomTakenText());
					SendState();
					lock.lock();
				}
			}

			// The room code: for every session, listed or not, while the meeting point is on
			if(can_list && !code_refused && (code_inv + "\n" + web != code_for || now >= next_code))
			{
				code_for = code_inv + "\n" + web;
				if(code_alias_id.empty())
				{
					// PBKDF2: a fraction of a second, off every other thread
					const std::string digits = RoomCode(config.secret);
					lock.unlock();
					const friends::CodeAlias alias = RoomCodeAlias(digits);
					lock.lock();
					code_alias = alias;
					code_alias_id = Hex(alias.id.data(), alias.id.size());
					code_shown = friends::FormatFriendCode(digits);
				}
				friends::Bytes sealed;
				std::string problem;
				bool kept = code_kept;
				uint64_t again = 60000;
				if(!SealRoomCode(code_alias, code_inv, web, sealed))
				{
					problem = "This session's invite is too long for a room code.";
					kept = false;
					code_refused = true;
				}
				else
				{
					const std::string form = Form({{"v", "1"}, {"action", "code"}, {"alias", code_alias_id}, {"token", code_token},
						{"data", Base64UrlEncode(sealed.data(), sealed.size())}});
					lock.unlock();
					std::string answer;
					const bool got = Ask(form, answer);
					lock.lock();
					code_sent = true;
					if(got && JsonBool(answer, "ok"))
					{
						kept = true;
						again = static_cast<uint64_t>(std::max(15000, std::min(300000, JsonInt(answer, "refresh", 60000))));
					}
					else
					{
						const std::string error = got ? JsonText(answer, "error") : std::string();
						if(error == "this code belongs to somebody else")
						{
							code_refused = true;
							kept = false;
							problem = "Another session has the same room code right now.";
						}
						else
						{
							// The list may be back in a moment; a code it kept stays good for a few minutes meanwhile
							problem = !got ? "The list of rooms did not answer." : error.empty() ? "The list of rooms did not take the room code." : error;
							again = 30000;
						}
					}
				}
				next_code = SteadyMs() + again;
				if(kept != code_kept || problem != code_problem)
				{
					code_kept = kept;
					code_problem = problem;
					lock.unlock();
					SendState();
					lock.lock();
				}
			}

			if(room_stop || room_changed || room_poke)
				continue;
			uint64_t until = SteadyMs() + 60000;
			if(room_announced || (r.listed && can_list && list_ready))
				until = std::min(until, std::max(next_announce, SteadyMs() + 400));
			if(room_announced && picture_ms > 0 && picture_new)
				until = std::min(until, std::max(next_picture, SteadyMs() + 400));
			if(can_list && !code_refused)
				until = std::min(until, std::max(next_code, SteadyMs() + 400));
			const uint64_t wait = until > SteadyMs() ? until - SteadyMs() : 0;
			room_wake.wait_for(lock, std::chrono::milliseconds(wait), [this] { return room_stop || room_changed || room_poke; });
		}
		// The end: off the list, and the code leads nowhere any more
		const bool was_listed = room_announced;
		const bool had_code = code_sent && !code_alias_id.empty();
		room_announced = false;
		lock.unlock();
		std::string answer;
		if(was_listed)
			Ask(Form({{"v", "1"}, {"action", "remove"}, {"id", room_id}, {"token", room_token}}), answer);
		if(had_code)
			Ask(Form({{"v", "1"}, {"action", "uncode"}, {"alias", code_alias_id}, {"token", code_token}}), answer);
	}

	// ------------------------------------------------------------------ friends' voices

	void OnVoice(uint8_t slot, const uint8_t *data, size_t size)
	{
		if(!cb.audio)
			return;
		std::vector<int16_t> out(5760);
		int frames = 0;
		{
			std::lock_guard<std::mutex> lock(voice_mutex);
			OpusDecoder *&d = voices[slot];
			if(!d)
			{
				int err = 0;
				d = opus_decoder_create(48000, 1, &err);
				if(err != OPUS_OK)
				{
					d = nullptr;
					return;
				}
			}
			frames = opus_decode(d, data, static_cast<opus_int32>(size), out.data(), 5760, 0);
		}
		if(frames > 0)
			ctlive::Sound(CT_LIVE_VOICE, slot, out.data(), static_cast<size_t>(frames), 1, 48000);
		// How loud, for the game night
		if(frames > 0)
			ears.Voice(slot, out.data(), static_cast<size_t>(frames));
		if(frames > 0)
			cb.audio(cb.user, CT_STREAM_VOICE + slot, out.data(), static_cast<size_t>(frames), 1, 48000);
	}

	std::set<std::string> blobs_sent;

	/** Players' pictures and skins the app has not had yet, by their hash. */
	void SendBlobs()
	{
		if(!cb.blob || !host)
			return;
		std::vector<BlobRef> refs;
		for(const GuestInfo &g : host->Guests())
		{
			if(g.avatar.Valid())
				refs.push_back(g.avatar);
			// Their skin's file, for their controller in the app (the app tells it from a picture by checking it)
			if(g.look.kind == LookKind::Skin && g.look.skin.Valid())
				refs.push_back(g.look.skin);
		}
		const BlobRef own = host->OwnAvatar();
		if(own.Valid())
			refs.push_back(own);
		for(const BlobRef &ref : refs)
		{
			const std::string hex = BlobHex(ref);
			{
				std::lock_guard<std::mutex> lock(mutex);
				if(blobs_sent.count(hex))
					continue;
			}
			BlobData data = host->Avatar(ref.hash);
			if(!data || data->empty())
				continue;
			{
				std::lock_guard<std::mutex> lock(mutex);
				blobs_sent.insert(hex);
			}
			cb.blob(cb.user, hex.c_str(), data->data(), data->size());
		}
	}

	// ------------------------------------------------------------------ room controls (defined at the end)

	/** The room's part of the state, and a player's (", ..." to add); no lock held. */
	std::string RoomJson(const HostReach &reach);
	static std::string PlayerJson(const GuestInfo &g);
	/** The address of "203.0.113.7:9410" or "[2001:db8::1]:9410", as a STUN server saw this device. */
	static std::string AddressPart(const std::string &seen);
	static const char *Bool(bool b);
	/** What is set up before the Host is made, and what is applied once it runs. */
	void RoomHooks(HostCallbacks &hcb, HostConfig &c);
	void RoomStarted();
	/** On the room thread, with its lock held (let go meanwhile): old room codes to forget, the router's news. */
	void RoomLoopExtras(std::unique_lock<std::mutex> &lock);
	void Event(const std::string &json);
	void KeyMouse(const KeyMouseUpdate &u);
	/** @param relay_gone the project's relay went: the invites lead to this device from now on, and only its friends get them */
	void NewKey(bool start_over, bool relay_gone = false);
	size_t GuestLimit();

	// Under mutex
	bool asleep = false;
	StreamInfo last_console;
	std::string own_address;
	std::string ipv6_address;
	// Before the Host runs, and as they stand (each applied to it once it runs)
	bool may_wake = false;
	bool may_sleep = false;
	bool system_buttons = true;
	bool key_mouse_newcomers = false;
	int web_port_wanted = 0;
	bool upnp_wanted = false;
	std::atomic<bool> preview_on{true};
	/** How often a friend found this session at the meeting point and never got in (on_friend_unreached): "unreached" in the state. */
	std::atomic<int> friend_unreached{0};
	/** Somebody was in this room: "hadFriend" in the state. */
	std::atomic<bool> had_friend{false};
	/** What is known about the way to the internet, for what helps then (coplay/reachhelp.h). */
	ReachFacts Facts(uint16_t port, uint16_t web_port);
	static std::string StepsJson(const std::vector<HelpStep> &steps);
	// Under room_mutex: room codes of an earlier invite, to be taken off the list (alias id, token)
	std::vector<std::pair<std::string, std::string>> codes_dropped;
	// A shared game computer's one pointer (mouse and keyboard, remote desktop), under pointer_mutex
	std::mutex pointer_mutex;
	DesktopPointer pointer;
	int pointer_x = 32768;
	int pointer_y = 32768;
	std::atomic<bool> upnp_changed{false};
#if CTMOBILE_CONSOLE
	/** Last: gone first (no news from the router after it). */
	std::unique_ptr<CoPlayPortMapping> ports;
#endif
};

namespace {
/** The host that shares now (one at a time in an app): its wheel for the console's and the game computer's pads. */
std::mutex g_emote_host_mutex;
ct_host *g_emote_host = nullptr;
} // namespace

namespace ctinternal {

ctemotes::Combo *HostEmoteCombo(ct_host *h)
{
	return h ? &h->emote_combo : nullptr;
}

void HostEmotePad(ct_pad &pad)
{
	std::lock_guard<std::mutex> hold(g_emote_host_mutex);
	ct_host *h = g_emote_host;
	if(!h)
		return;
	std::string packs, pack;
	bool wheel;
	{
		std::lock_guard<std::mutex> lock(h->emote_mutex);
		packs = h->emote_packs;
		pack = h->emote_pack;
		wheel = h->emote_wheel;
	}
	char chosen[40] = "";
	ct_emote_pad(nullptr, h, &pad, wheel && h->host && h->guest_count.load() > 0, packs.c_str(), pack.c_str(), chosen, sizeof(chosen));
	if(chosen[0])
	{
		{
			std::lock_guard<std::mutex> lock(h->emote_mutex);
			h->emote_pack = chosen;
		}
		if(h->cb.emote)
			h->cb.emote(h->cb.user, (std::string("{\"chosen\":\"") + chosen + "\"}").c_str());
	}
}

const ct_callbacks &HostCallbacks(ct_host *h)
{
	return h->cb;
}

} // namespace ctinternal


extern "C" {

ct_host *ct_host_new(const char *name, const uint8_t *avatar, size_t avatar_size, int max_guests, int policy,
	const ct_callbacks *callbacks, char *error, size_t error_size)
{
	auto h = std::make_unique<ct_host>();
	if(callbacks)
		h->cb = *callbacks;
	h->name = name && *name ? name : "Host";
	HostConfig &c = h->config;
	c.port = 0; // any free one
	c.name = h->name;
	if(avatar && avatar_size && avatar_size <= kMaxAvatarSize)
		c.avatar.assign(avatar, avatar + avatar_size);
	c.secret = GenerateSecret();
	c.max_guests = static_cast<size_t>(std::max(1, std::min(static_cast<int>(kRoomGuests), max_guests)));
	c.join_policy = policy == 2 ? JoinPolicy::Ask : policy == 1 ? JoinPolicy::WatchFirst : JoinPolicy::Open;
	c.controller = ControllerKind::DualSense;
	c.supporter_public_key = CTMOBILE_SUPPORTER_PUBKEY;
	// Guests prove that they support the project with the looks server's proof, not with their key
	c.proof_public_key = CTMOBILE_PROOF_PUBKEY;
	// The meeting point: friends elsewhere get in without a forwarded port
	if(h->cb.http_post)
	{
		c.meet.url = MeetUrlFromInvite("");
		ct_callbacks cb = h->cb;
		c.meet.post = [cb](const HttpRequest &request, HttpResponse &response, std::string *err) {
			const int got = cb.http_post(cb.user, &response, request.url.c_str(), request.body.c_str(), request.timeout_ms);
			if(!got && err)
				*err = "The meeting point did not answer.";
			return got != 0;
		};
		c.meet.stun_servers = DefaultStunServers();
		h->rooms_url = RoomsUrlFor(c.meet.url);
	}
	else
		h->meet_on = false;
	(void)error;
	(void)error_size;
	return h.release();
}

int ct_host_set_network(ct_host *h, int meet, const char *stun)
{
	if(!h || h->host)
		return 0;
	if(!meet)
	{
		h->config.meet = MeetConfig{};
		h->meet_on = false;
		h->rooms_url.clear();
		return 1;
	}
	if(!h->config.meet.Enabled())
		return h->cb.http_post ? 0 : 1; // switched off before: the URL is gone
	const std::string text = stun ? stun : "";
	if(text.empty())
		h->config.meet.stun_servers = DefaultStunServers();
	else if(text == "off")
		h->config.meet.stun_servers.clear();
	else
	{
		StunServer server;
		if(!ParseStunServer(text, server) || server.host.empty())
			return 0;
		h->config.meet.stun_servers = { server };
	}
	h->stun_text = text;
	return 1;
}

int ct_host_set_servers(ct_host *h, const char *meet, const char *rooms, const char *page)
{
	if(!h || h->host)
		return 0;
	int ok = 1;
	char url[512];
	// One's own meeting point and list (as the settings name them): only while the meeting point is on
	if(h->config.meet.Enabled())
	{
		if(meet && *meet)
		{
			if(ct_server_url(CT_SERVER_MEET, meet, url, sizeof(url)) && url[0])
				h->config.meet.url = url;
			else
				ok = 0;
		}
		if(ct_server_url(CT_SERVER_ROOMS, rooms ? rooms : "", url, sizeof(url)))
			h->rooms_url = url; // "" when switched off
		else
			ok = 0;
	}
	if(ct_server_url(CT_SERVER_PAGE, page ? page : "", url, sizeof(url)))
		h->web_page = url;
	else
		ok = 0;
	return ok;
}

int ct_host_set_web(ct_host *h, int on)
{
	if(!h || h->host)
		return 0;
	h->web_wanted = on != 0;
	return on ? (WebGuestsSupported() ? 1 : 0) : 1;
}

int ct_relay_offered(void)
{
	RelayLink link;
	return ProjectRelay(link) ? 1 : 0;
}

int ct_host_set_relay(ct_host *h, int mode, const char *key, char *error, size_t error_size)
{
	if(!h || h->host)
		return 0;
	h->config.relay = RelayLink();
	h->relay_project = false;
	h->config.relay_fallback = false;
	if(mode == 0)
		return 1;
	const std::string text = key ? key : "";
	std::string trimmed = text;
	while(!trimmed.empty() && (trimmed.back() == ' ' || trimmed.back() == '\n' || trimmed.back() == '\r' || trimmed.back() == '\t'))
		trimmed.pop_back();
	while(!trimmed.empty() && (trimmed.front() == ' ' || trimmed.front() == '\n' || trimmed.front() == '\t'))
		trimmed.erase(trimmed.begin());
	if(mode == 1)
	{
		RelayLink link;
		if(!ProjectRelay(link))
		{
			Out("This app does not know the project's relay.", error, error_size);
			return 0;
		}
		// The key, or a whole link with it pasted in its place
		std::string access = trimmed;
		RelayLink pasted;
		if(DecodeRelayLink(access, pasted, nullptr))
			access = pasted.access;
		if(access.empty() || !ValidRelayAccessKey(access))
		{
			Out(access.empty() ? "The relay needs your supporter key." : "That is not a key for the relay.", error, error_size);
			return 0;
		}
		link.access = access;
		h->config.relay = link;
		h->relay_project = true;
		// The project's relay may turn a key away: the session goes on without it then
		h->config.relay_fallback = true;
		return 1;
	}
	RelayLink link;
	std::string why;
	if(trimmed.empty() || !DecodeRelayLink(trimmed, link, &why))
	{
		Out(trimmed.empty() ? "Paste your relay's link." : why.empty() ? "That is not a relay link." : why, error, error_size);
		return 0;
	}
	h->config.relay = link;
	return 1;
}

void ct_host_set_room(ct_host *h, const char *json)
{
	if(!h || !json)
		return;
	const std::string j = json;
	RoomText r;
	r.listed = JsonBool(j, "public");
	r.title = JsonText(j, "title");
	r.game = JsonText(j, "game");
	r.lang = JsonText(j, "lang");
	r.console = JsonText(j, "console");
	if(r.console != "ps5" && r.console != "ps4" && r.console != "pc" && r.console != "xbox")
		r.console.clear();
	r.title_id = JsonText(j, "titleId");
	r.gc = JsonBool(j, "gc");
	r.cover = JsonText(j, "cover");
	if(r.title.size() > 80)
		r.title.resize(80);
	if(r.game.size() > 80)
		r.game.resize(80);
	// Strangers read its invite on the list: said before it goes there
	if(r.listed && h->host)
	{
		Secret secret;
		{
			std::lock_guard<std::mutex> lock(h->mutex);
			secret = h->config.secret;
		}
		h->host->KeyWentToStrangers(secret);
	}
	{
		std::lock_guard<std::mutex> lock(h->room_mutex);
		r.listed = r.listed && !h->made_private;
		h->room = r;
		h->room_changed = true;
	}
	h->room_wake.notify_all();
}

void ct_host_set_supporter(ct_host *h, const char *key)
{
	if(!h)
		return;
	const std::string k = key ? key : "";
	{
		std::lock_guard<std::mutex> lock(h->room_mutex);
		h->supporter_key = k;
		h->room_changed = true;
	}
	if(h->host)
		h->host->SetOwnSupporterKey(k);
	else
		h->config.own_supporter_key = k;
	h->room_wake.notify_all();
}

namespace {

/** What the host wears, told to everybody: its nameplate and its entrance as the app set them. */
void WearOwn(ct_host *h)
{
	std::vector<std::string> wears;
	{
		std::lock_guard<std::mutex> lock(h->room_mutex);
		if(!h->plate.empty())
			wears.push_back("plate:" + h->plate);
		if(!h->entrance.empty())
			wears.push_back("entrance:" + h->entrance);
	}
	if(h->host)
		h->host->SetOwnWears(wears);
	else
		h->config.own_wears = wears;
}

} // namespace

void ct_host_set_plate(ct_host *h, const char *id)
{
	if(!h)
		return;
	{
		std::lock_guard<std::mutex> lock(h->room_mutex);
		h->plate = id && NameplateIdForm(id) ? id : "";
	}
	WearOwn(h);
}

void ct_host_set_entrance(ct_host *h, const char *id)
{
	if(!h)
		return;
	{
		std::lock_guard<std::mutex> lock(h->room_mutex);
		// Pop in is everybody's and never worn
		h->entrance = id && EntranceIdForm(id) ? id : "";
	}
	WearOwn(h);
}

namespace {

/** A skin's id as the looks server writes them. */
bool PadSkinId(const std::string &id)
{
	if(id.empty() || id.size() > 40 || id[0] == '-')
		return false;
	for(char c : id)
		if(!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'))
			return false;
	return true;
}

} // namespace

void ct_host_set_pad(ct_host *h, int kind, const char *what, const char *own, const char *shape, const char *proof, const uint8_t *seed)
{
	if(!h)
		return;
	std::string sh = shape ? shape : "";
	if(sh != "ds4" && sh != "xb")
		sh = "ds";
	std::string json, skin, kept_proof;
	if(kind == 2 && what && PadSkinId(what))
	{
		skin = what;
		json = "{\"kind\":\"skin\",\"id\":" + Js(skin) + ",\"shape\":" + Js(sh) + "}";
		kept_proof = proof && std::strlen(proof) <= 600 ? proof : "";
	}
	else if(kind == 1 && what)
	{
		const std::string colour = CleanLookColour(what);
		const std::string mine = sh == "ds" ? std::string() : CleanLookColour(own ? own : "");
		if(!colour.empty())
			json = "{\"kind\":\"colour\",\"colour\":" + Js(colour) + (mine.empty() ? std::string() : ",\"own\":" + Js(mine))
				+ ",\"shape\":" + Js(sh) + "}";
	}
	{
		std::lock_guard<std::mutex> lock(h->room_mutex);
		h->pad_json = json;
		h->pad_skin = skin;
		h->pad_proof = kept_proof;
		h->pad_signs = seed && !kept_proof.empty();
		if(h->pad_signs)
			std::memcpy(h->pad_seed.data(), seed, h->pad_seed.size());
		else
			h->pad_seed.fill(0);
		h->room_changed = true;
	}
	h->room_wake.notify_all();
}

void ct_host_room_picture(ct_host *h, const uint8_t *jpeg, size_t size)
{
	if(!h || !jpeg || !size || size > 48 * 1024)
		return;
	{
		std::lock_guard<std::mutex> lock(h->room_mutex);
		h->picture.assign(jpeg, jpeg + size);
		h->picture_new = true;
		h->room_poke = true;
	}
	h->room_wake.notify_all();
}

void ct_host_room_faces(ct_host *h, const uint8_t *const *jpegs, const size_t *sizes, size_t count)
{
	if(!h)
		return;
	std::vector<std::vector<uint8_t>> list;
	for(size_t i = 0; i < count && i < kRoomSize; i++)
	{
		if(jpegs && sizes && jpegs[i] && sizes[i] && sizes[i] <= 8 * 1024)
			list.emplace_back(jpegs[i], jpegs[i] + sizes[i]);
		else
			list.emplace_back();
	}
	{
		std::lock_guard<std::mutex> lock(h->room_mutex);
		if(list == h->faces)
			return;
		h->faces = std::move(list);
		h->faces_sent = false;
		h->room_poke = true;
	}
	h->room_wake.notify_all();
}

int ct_host_start(ct_host *h, const char *address, char *invite, size_t invite_size, char *error, size_t error_size)
{
	if(!h || h->host)
		return 0;
	ct_host *self = h;
	HostConfig &c = h->config;
	// The room's size: eight with the host, sixteen with a relay
	c.max_guests = std::min(c.max_guests, c.relay.Valid() ? static_cast<size_t>(kRoomGuests) : kDirectGuests);
	h->meet_on = c.meet.Enabled();
	h->meet_invite = h->meet_on ? MeetUrlToInvite(c.meet.url) : std::string();
	// Friends without the app: through the meeting point to this device's WebRTC side, or to the relay's
	if(h->web_wanted && h->meet_on && (WebGuestsSupported() || c.relay.Valid()))
	{
		c.web.enabled = true;
		c.web.stun_servers = c.meet.stun_servers;
		c.web.port = 0;
	}
	HostCallbacks hcb;
	hcb.on_input_changed = [self] {
		// Each player's buttons, for the game night (each newly pressed one counts once)
		const InputsSnapshot inputs = self->host->Inputs();
		for(const PlayerInput &p : inputs.players)
			self->ears.Buttons(p.slot, p.buttons);
		ctclip::Pads(inputs);
		self->Mixed();
	};
	hcb.on_keyframe_needed = [self] {
		if(self->console)
			ctinternal::ConsoleKeyframe(self->console);
		else if(self->gc)
			ctinternal::GcKeyframe(self->gc);
		else if(self->device && self->cb.keyframe)
			self->cb.keyframe(self->cb.user);
	};
	hcb.on_guests_changed = [self] {
		if(self->host)
			self->guest_count = static_cast<int>(self->host->Guests().size());
		// The guest that ran the viewer queue may have left: the host runs it again
		QueueManagerCheck(self);
		self->SendBlobs();
		self->SendState();
		self->RoomChanged();
		// Who of the viewer queue came in, or left (its thread looks)
		ctqueue::GuestsChanged(*self->queue);
	};
	hcb.on_pending_changed = [self] { self->SendState(); };
	hcb.on_knock = [self](const PendingGuest &who, size_t more) {
		self->Event("{\"event\":\"knock\",\"id\":\"" + std::to_string(who.id) + "\",\"name\":" + Js(who.name)
			+ ",\"web\":" + ct_host::Bool(who.web) + ",\"more\":" + std::to_string(more) + "}");
	};
	hcb.on_reach_changed = [self] { self->OnReach(); };
	hcb.on_friend_unreached = [self] {
		self->friend_unreached++;
		self->SendState();
	};
	hcb.on_voice = [self](uint8_t slot, const uint8_t *data, size_t size) { self->OnVoice(slot, data, size); };
	// Friends' webcams, each picture whole
	hcb.on_cam_frame = [self](uint8_t slot, const std::vector<uint8_t> &jpeg) {
		ctclip::Cam(slot, jpeg.data(), jpeg.size());
		if(self->cb.cam && !jpeg.empty())
			self->cb.cam(self->cb.user, slot, jpeg.data(), jpeg.size());
	};
	// A friend's pointer over this device's screen, where the host lets them; a friend's mouse and keyboard on a game computer
	hcb.on_key_mouse = [self](const KeyMouseUpdate &u) { self->KeyMouse(u); };
	hcb.on_chat = [self](const ChatMessage &m) {
		if(!self->cb.chat)
			return;
		const std::string j = "{\"seq\":" + std::to_string(m.seq) + ",\"slot\":" + std::to_string(m.slot) + ",\"name\":" + Js(m.name)
			+ ",\"text\":" + Js(m.text) + ",\"own\":" + (m.slot == 0 ? "true" : "false") + "}";
		self->cb.chat(self->cb.user, j.c_str());
	};
	// A guest saved a clip: the display says so
	hcb.on_clip = [self](const ClipNews &c) {
		if(self->cb.emote)
			self->cb.emote(self->cb.user, ctclip::NewsJson(c).c_str());
	};
	// Everybody's emotes, ours too: to the display
	hcb.on_emote = [self](const Emote &e) {
		// Your game night counts it (coplay/highlights.h: the same feeling from two or more is a moment)
		self->ears.Emote(e.slot, EmoteNightName(e.pack, e.index));
		ctclip::Emote(e);
		if(!self->cb.emote)
			return;
		const std::string j = "{\"slot\":" + std::to_string(e.slot) + ",\"id\":" + std::to_string(e.id) + ",\"pack\":" + Js(e.pack)
			+ ",\"index\":" + std::to_string(e.index) + ",\"mine\":" + (e.slot == 0 ? "true" : "false") + "}";
		self->cb.emote(self->cb.user, j.c_str());
	};
	// The guest that runs the viewer queue pressed something (only that guest's presses come, each once)
	hcb.on_queue_control = [self](uint8_t slot, const std::string &, const QueueControl &control) { QueueControlled(self, slot, control); };
	// The room's extras: friends' presses of our music, a friend's music, the chat with its previews
	ctinternal::HostRoomHooks(self, hcb);
	h->RoomHooks(hcb, c);
	ExtrasHook(self, hcb);
	h->host = std::make_unique<Host>(c, hcb);
	{
		std::lock_guard<std::mutex> lock(h->room_mutex);
		if(h->room.listed)
			h->host->KeyWentToStrangers(c.secret);
	}
	std::string why;
	if(!h->host->Start(&why))
	{
		Out(why.empty() ? "Sharing could not start here." : why, error, error_size);
		h->host.reset();
		return 0;
	}
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		h->address = address ? address : "";
		h->MakeInvites();
		Out(h->invite, invite, invite_size);
	}
	h->RoomStarted();
	h->room_thread = std::thread([self] { self->RoomLoop(); });
	h->SendBlobs();
	h->SendState();
	return 1;
}

/**
 * Another source while the room stays (a switch): the one shared before stops feeding this host, so
 * that two never push pictures into it. With h->mutex held.
 */
static void LetGoOfSource(ct_host *h, ct_console *keep_console, ct_gc *keep_gc)
{
	if(h->console && h->console != keep_console)
		ctinternal::ConsoleShare(h->console, nullptr);
	if(h->gc && h->gc != keep_gc)
		ctinternal::GcShare(h->gc, nullptr);
}

void ct_host_share_console(ct_host *h, ct_console *console)
{
	if(!h || !h->host)
		return;
	bool was_device;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		LetGoOfSource(h, console, nullptr);
		was_device = h->device;
		h->gc = nullptr;
		h->device = false;
		h->talk = false;
		h->console = console;
		h->asleep = false; // awake again (ct_host_set_console_asleep)
		h->last_console = ctinternal::ConsoleStream(console);
		h->host->SetStreamInfo(ctinternal::ConsoleStream(console));
		ctinternal::ConsoleShare(console, h->host.get());
		h->MakeInvites(); // the console's kind for the link
	}
	// From This device (Only me) back to a console: who controlled before (outside the lock: it calls back at once)
	if(was_device)
		h->host->SetMixMode(h->mix_before_device);
	h->SendState();
}

void ct_host_share_gc(ct_host *h, ct_gc *gc)
{
	if(!h || !h->host)
		return;
	bool was_device;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		LetGoOfSource(h, nullptr, gc);
		was_device = h->device;
		h->console = nullptr;
		h->device = false;
		h->talk = false;
		h->gc = gc;
		h->host->SetStreamInfo(ctinternal::GcStream(gc));
		ctinternal::GcShare(gc, h->host.get());
		h->MakeInvites();
	}
	if(was_device)
		h->host->SetMixMode(h->mix_before_device);
	ExtrasGc(h);
	h->SendState();
}

void ct_host_share_device(ct_host *h, int width, int height, int fps)
{
	if(!h || !h->host)
		return;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		LetGoOfSource(h, nullptr, nullptr);
		if(!h->device)
			h->mix_before_device = h->host->GetMixMode();
		h->console = nullptr;
		h->gc = nullptr;
		h->device = true;
		h->talk = false;
		// H.264 from the device's encoder, as the desktop's This computer: no DualSense features
		StreamInfo info;
		info.codec = VideoCodec::H264;
		info.width = static_cast<uint16_t>(std::max(16, std::min(3840, width)));
		info.height = static_cast<uint16_t>(std::max(16, std::min(2160, height)));
		info.fps = static_cast<uint8_t>(std::max(1, std::min(120, fps)));
		info.ps5 = true;
		info.dualsense = false;
		info.source = GameSource::Computer;
		ctlive::DeviceSize(h, info.width, info.height);
		h->host->SetStreamInfo(info);
		AudioHeader audio;
		audio.valid = true;
		audio.channels = 2;
		audio.bits = 16;
		audio.rate = 48000;
		audio.frame_size = 480;
		h->host->SetAudioHeader(audio);
		h->MakeInvites();
	}
	// Nobody can press in another app on a phone: the friends watch (outside the lock: it calls back at once)
	h->host->SetMixMode(MixMode::HostOnly);
	h->SendState();
	h->RoomChanged();
}

void ct_host_device_video(ct_host *h, const uint8_t *data, size_t size)
{
	if(h && h->host && h->device && data && size)
		ctlive::DeviceVideo(h, [](void *p) { auto *self = static_cast<ct_host *>(p); if(self->cb.keyframe) self->cb.keyframe(self->cb.user); }, data, size);
	if(h && h->host && h->device && data && size)
		h->host->PushVideo(data, size, 0, false);
}

void ct_host_device_audio(ct_host *h, const int16_t *pcm, size_t frames, int channels, int rate)
{
	if(!h || !h->host || !h->device)
		return;
	ctlive::Sound(CT_LIVE_GAME, 0, pcm, frames, channels, rate);
	Host *host = h->host.get();
	std::lock_guard<std::mutex> lock(h->audio_mutex);
	h->game.Push(pcm, frames, channels, rate, [host](const uint8_t *packet, size_t size) { host->PushAudio(packet, size); });
}

void ct_host_share_talk(ct_host *h)
{
	if(!h || !h->host)
		return;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		if(h->console)
			ctinternal::ConsoleShare(h->console, nullptr);
		if(h->gc)
			ctinternal::GcShare(h->gc, nullptr);
		h->console = nullptr;
		h->gc = nullptr;
		h->device = false;
		h->asleep = false;
		h->talk = true;
		// As the desktop's Just talk (StreamInfo::TalkOnly()): a computer as the source, no picture size,
		// no game sound; what older apps read as a computer that sends no picture yet
		StreamInfo info;
		info.source = GameSource::Computer;
		h->host->SetStreamInfo(info);
		h->MakeInvites();
	}
	h->SendState();
	h->RoomChanged();
}

void ct_host_set_mic(ct_host *h, int open, int muted)
{
	if(!h || !h->host)
		return;
	{
		std::lock_guard<std::mutex> lock(h->audio_mutex);
		h->mic_open = open != 0;
		h->mic_muted = muted != 0;
		h->mic.clear();
	}
	uint8_t media = h->host->LocalMedia() & ~static_cast<uint8_t>(kMediaVoice | kMediaMuted);
	if(open)
		media |= kMediaVoice | (muted ? kMediaMuted : 0);
	h->host->SetLocalMedia(media);
	h->SendState();
}

void ct_host_mic(ct_host *h, const int16_t *pcm, size_t frames, int rate)
{
	if(!h || !h->host || !pcm || !frames || rate <= 0)
		return;
	std::lock_guard<std::mutex> lock(h->audio_mutex);
	if(!h->mic_open || h->mic_muted)
		return;
	ctlive::Sound(CT_LIVE_MIC, 0, pcm, frames, 1, rate);
	// The own voice, for the game night: only while the microphone is open and not muted
	h->ears.Self(pcm, frames);
	if(!h->mic_encoder)
	{
		int err = 0;
		h->mic_encoder = opus_encoder_create(48000, 1, OPUS_APPLICATION_VOIP, &err);
		if(err != OPUS_OK)
		{
			h->mic_encoder = nullptr;
			return;
		}
		opus_encoder_ctl(h->mic_encoder, OPUS_SET_BITRATE(32000)); // as the desktop app's voice chat
	}
	if(rate == 48000)
		h->mic.insert(h->mic.end(), pcm, pcm + frames);
	else if(frames >= 2)
	{
		const double step = static_cast<double>(rate) / 48000.0;
		for(; h->mic_phase < static_cast<double>(frames - 1); h->mic_phase += step)
		{
			const size_t i = static_cast<size_t>(h->mic_phase);
			const double f = h->mic_phase - static_cast<double>(i);
			h->mic.push_back(static_cast<int16_t>(pcm[i] * (1 - f) + pcm[i + 1] * f));
		}
		h->mic_phase -= static_cast<double>(frames - 1);
	}
	size_t at = 0;
	uint8_t packet[1500];
	while(h->mic.size() - at >= 960)
	{
		if(h->mic_gate.Pass(h->mic.data() + at, 960))
		{
			const int n = opus_encode(h->mic_encoder, h->mic.data() + at, 960, packet, sizeof(packet));
			if(n > 2) // more than Opus' own way of saying "silence"
				h->host->PushVoice(packet, static_cast<size_t>(n));
		}
		at += 960;
	}
	h->mic.erase(h->mic.begin(), h->mic.begin() + static_cast<std::ptrdiff_t>(at));
}

void ct_host_set_camera(ct_host *h, int on)
{
	if(!h || !h->host)
		return;
	uint8_t media = h->host->LocalMedia() & ~static_cast<uint8_t>(kMediaCamera);
	if(on)
		media |= kMediaCamera;
	h->host->SetLocalMedia(media);
	h->SendState();
}

void ct_host_cam(ct_host *h, const uint8_t *jpeg, size_t size)
{
	if(h && h->host && jpeg && size && (h->host->LocalMedia() & kMediaCamera))
	{
		ctclip::OwnCam(jpeg, size);
		h->host->PushCamFrame(jpeg, size);
	}
}

void ct_host_set_desktop(ct_host *h, int slot, int allowed)
{
	if(!h || !h->host || slot <= 0)
		return;
	h->host->SetGuestDesktop(static_cast<uint8_t>(slot), allowed != 0);
	h->SendState();
}

void ct_host_set_mode(ct_host *h, int mode)
{
	if(!h || !h->host)
		return;
	if(h->device)
		mode = 2; // only the host can play on a phone
	else if(mode == 3 && !h->gc)
		mode = 0; // each their own controller: a console takes one
	h->host->SetMixMode(mode == 1 ? MixMode::LastActive : mode == 2 ? MixMode::HostOnly : mode == 3 ? MixMode::EachOwn : MixMode::Together);
	h->SendState();
	h->RoomChanged();
}

void ct_host_admit(ct_host *h, const char *pending_id, int allow)
{
	if(h && h->host && pending_id)
		h->host->Admit(std::strtoull(pending_id, nullptr, 10), allow != 0);
}

void ct_host_kick(ct_host *h, int slot)
{
	if(h && h->host && slot > 0 && slot <= 255)
		h->Remove(slot, false);
}

void ct_host_lock(ct_host *h, int locked)
{
	if(h && h->host)
	{
		h->host->SetLocked(locked != 0);
		h->SendState();
		h->RoomChanged(); // a closed room leaves the list
	}
}

int ct_host_chat(ct_host *h, const char *text)
{
	if(!h || !h->host || !text || !*text)
		return 0;
	const ChatMessage m = h->host->SendChat(text, ChatEmbed{}, {});
	if(h->cb.chat)
	{
		const std::string j = "{\"seq\":" + std::to_string(m.seq) + ",\"slot\":0,\"name\":" + Js(h->name) + ",\"text\":" + Js(text)
			+ ",\"own\":true}";
		h->cb.chat(h->cb.user, j.c_str());
	}
	return static_cast<int>(m.seq);
}

void ct_host_free(ct_host *h)
{
	if(!h)
		return;
	{
		std::lock_guard<std::mutex> hold(g_emote_host_mutex);
		if(g_emote_host == h)
			g_emote_host = nullptr;
	}
	// Everybody from the viewer queue leaves while the room is still there, and the queue server forgets it
	ctqueue::Stop(*h->queue);
	ctlive::SourceGone(h);
	ctclip::PeopleGone();
	ExtrasStop(h);
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		if(h->console)
			ctinternal::ConsoleShare(h->console, nullptr);
		if(h->gc)
			ctinternal::GcShare(h->gc, nullptr);
		h->console = nullptr;
		h->gc = nullptr;
		h->device = false;
		h->talk = false;
	}
	if(h->room_thread.joinable())
	{
		{
			std::lock_guard<std::mutex> lock(h->room_mutex);
			h->room_stop = true;
		}
		h->room_wake.notify_all();
		h->room_thread.join();
	}
	if(h->host)
		h->host->Stop();
	ctlive::SourceFreed(h);
	delete h;
}

// ---- room controls: the desktop's player menu (Let them play, Mute for everybody, Remove and block,
// mouse and keyboard, the game computer for a friend), its room panel (Room size, New invite, End for
// everyone, PS and Share, the console asleep), its invites and the Network page's ports, address and UPnP

std::string ct_host::AddressPart(const std::string &seen)
{
	if(seen.empty())
		return std::string();
	if(seen.front() == '[')
	{
		const size_t close = seen.find(']');
		return close == std::string::npos ? std::string() : seen.substr(1, close - 1);
	}
	const size_t colon = seen.rfind(':');
	return colon == std::string::npos ? seen : seen.substr(0, colon);
}

const char *ct_host::Bool(bool b) { return b ? "true" : "false"; }

std::string ct_host::PlayerJson(const GuestInfo &g)
{
	// How their controller looks, as a guest's state has it (ctmobile.cpp): a free colour, or a skin
	// once its file is here and checked (it comes as a blob, SendBlobs)
	const PlayerLook &look = g.look;
	return std::string(",\"silenced\":") + Bool((g.media & kMediaSilenced) != 0) + ",\"keyMouse\":" + Bool(g.key_mouse)
		// The player menu's webcam and chat (in every room), and whether it came from the viewer queue
		+ ",\"camBlocked\":" + Bool(g.cam_blocked) + ",\"chatBlocked\":" + Bool(g.chat_blocked) + ",\"fromQueue\":" + Bool(!g.ticket.empty())
		+ ",\"look\":{\"kind\":" + std::to_string(static_cast<int>(look.kind)) + ",\"colour\":" + Js(look.colour)
		+ ",\"colourDs4\":" + Js(look.colour_ds4) + ",\"colourXb\":" + Js(look.colour_xb)
		+ ",\"skin\":\"" + (look.kind == LookKind::Skin ? BlobHex(look.skin) : std::string()) + "\"}";
}

ReachFacts ct_host::Facts(uint16_t port, uint16_t web_port)
{
	ReachFacts facts;
	facts.device = true;
	facts.port = port;
	facts.web_port = web_port;
	facts.supporter = !config.own_supporter_key.empty();
#if CTMOBILE_CONSOLE
	if(ports)
	{
		const CoPlayPortMapping::Status s = ports->GetStatus();
		facts.no_public_address = s.problem == CoPlayPortMapping::Problem::NoPublicAddress;
		facts.router_did_not = s.state == CoPlayPortMapping::State::Done && !facts.no_public_address
			&& (s.problem == CoPlayPortMapping::Problem::NoRouter || std::any_of(s.ports.begin(), s.ports.end(), [](const CoPlayPortMapping::PortResult &p) {
				return p.outcome == CoPlayPortMapping::Outcome::Refused || p.outcome == CoPlayPortMapping::Outcome::Taken;
			}));
	}
#endif
	return facts;
}

std::string ct_host::StepsJson(const std::vector<HelpStep> &steps)
{
	std::string j = "[";
	for(size_t i = 0; i < steps.size(); i++)
		j += std::string(i ? "," : "") + "{\"title\":" + Js(steps[i].title) + ",\"text\":" + Js(steps[i].text) + "}";
	return j + "]";
}

size_t ct_host::GuestLimit()
{
	return config.relay.Valid() && !fell_back ? static_cast<size_t>(kRoomGuests) : kDirectGuests;
}

std::string ct_host::RoomJson(const HostReach &reach)
{
	if(!host)
		return std::string();
	std::string external;
	std::string upnp = "{\"state\":0}";
#if CTMOBILE_CONSOLE
	if(ports)
	{
		const CoPlayPortMapping::Status st = ports->GetStatus();
		upnp = "{\"state\":" + std::to_string(static_cast<int>(st.state)) + ",\"problem\":" + std::to_string(static_cast<int>(st.problem))
			+ ",\"external\":" + Js(st.external_address) + ",\"ports\":[";
		for(size_t i = 0; i < st.ports.size(); i++)
			upnp += std::string(i ? "," : "") + "{\"port\":" + std::to_string(st.ports[i].port) + ",\"outcome\":"
				+ std::to_string(static_cast<int>(st.ports[i].outcome)) + "}";
		upnp += "]}";
		// While it forwards the port, the router's own address leads here
		if(!st.external_address.empty() && !CoPlayPortMapping::IsPrivateAddress(st.external_address))
			external = st.external_address;
	}
#endif
	std::string lan, internet, ipv6, web;
	std::string j;
	{
		std::lock_guard<std::mutex> lock(mutex);
		Invite base;
		base.port = host->Port();
		base.secret = config.secret;
		if(meet_on)
			base.meet = meet_invite;
		if(config.relay.Valid() && !fell_back)
		{
			// Every invite leads to the relay, at home or elsewhere
			base.host = config.relay.host;
			base.port = config.relay.port;
			lan = internet = EncodeInvite(base);
		}
		else
		{
			Invite i = base;
			if(!address.empty())
			{
				i.host = address;
				lan = EncodeInvite(i);
			}
			// The address written down, else the one a STUN server saw, else the router's; none: the meeting point alone
			i.host = !own_address.empty() ? own_address : !AddressPart(reach.public_address).empty() ? AddressPart(reach.public_address) : external;
			if(!i.host.empty() || meet_on)
				internet = EncodeInvite(i);
			if(!ipv6_address.empty())
			{
				i.host = ipv6_address;
				ipv6 = EncodeInvite(i);
			}
		}
		web = web_link;
		j += ",\"asleep\":" + std::string(Bool(asleep)) + ",\"guestsMayWake\":" + Bool(may_wake) + ",\"guestsMaySleep\":" + Bool(may_sleep);
		j += ",\"systemButtons\":" + std::string(Bool(system_buttons)) + ",\"keyMouseNewcomers\":" + Bool(key_mouse_newcomers);
		j += ",\"maxGuestsLimit\":" + std::to_string(GuestLimit());
		j += ",\"webPort\":" + std::to_string(config.web.enabled ? config.web.port : 0);
	}
	const JoinPolicy policy = host->GetJoinPolicy();
	j += ",\"policy\":" + std::to_string(policy == JoinPolicy::Ask ? 2 : policy == JoinPolicy::WatchFirst ? 1 : 0);
	j += ",\"maxGuests\":" + std::to_string(host->MaxGuests()) + ",\"port\":" + std::to_string(host->Port());
	j += ",\"preview\":" + std::string(Bool(preview_on));
	j += ",\"invites\":{\"lan\":" + Js(lan) + ",\"internet\":" + Js(internet) + ",\"ipv6\":" + Js(ipv6) + ",\"web\":" + Js(web) + "}";
	j += ",\"upnp\":" + upnp;
	return j;
}

void ct_host::Event(const std::string &json)
{
	if(cb.host_event)
		cb.host_event(cb.user, json.c_str());
}

void ct_host::RoomHooks(HostCallbacks &hcb, HostConfig &c)
{
	c.guests_may_wake = may_wake;
	c.guests_may_sleep = may_sleep;
	// The port for friends in a web browser: the one asked for, else the next after a fixed one
	if(c.web.enabled)
		c.web.port = static_cast<uint16_t>(web_port_wanted > 0 ? web_port_wanted : c.port > 0 && c.port < 65535 ? c.port + 1 : 0);
	// A friend asks to wake the sleeping console: the app wakes it and shares it again
	hcb.on_wake_requested = [this](uint8_t slot, const std::string &name) {
		Event("{\"event\":\"wake\",\"slot\":" + std::to_string(slot) + ",\"name\":" + Js(name) + "}");
	};
	// The last friend out puts it to rest, where the host lets them
	hcb.on_sleep_requested = [this](uint8_t slot, const std::string &name) {
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(console)
				ct_console_sleep(console);
			else if(gc)
				ct_gc_power(gc, 1);
		}
		Event("{\"event\":\"sleep\",\"slot\":" + std::to_string(slot) + ",\"name\":" + Js(name) + "}");
	};
	// A game computer's one pointer: whoever uses it keeps it (coplay/desktop.h)
	DesktopPointer::Out out;
	out.apply = [this](const KeyMouseState &s, int wheel_y, int wheel_x) {
		std::lock_guard<std::mutex> lock(mutex);
		if(gc)
			ct_gc_desktop(gc, s.buttons, s.x, s.y, wheel_y, wheel_x, s.keys.data(), s.keys.size(), 0);
	};
	out.let_go = [this]() {
		std::lock_guard<std::mutex> lock(mutex);
		if(gc)
			ct_gc_desktop(gc, 0, pointer_x, pointer_y, 0, 0, nullptr, 0, 1);
	};
	pointer.SetOut(out);
#if CTMOBILE_CONSOLE
	// The router forwards the ports while sharing, where it lets the app ask (not with a relay: nobody comes
	// here). Made before the Host runs, so that the state never reads it while it is being made
	if(upnp_wanted && !c.relay.Valid())
	{
		ports = std::make_unique<CoPlayPortMapping>([this] {
			// On the router's thread, which waits meanwhile: only news for the room thread
			upnp_changed = true;
			{
				std::lock_guard<std::mutex> lock(room_mutex);
				room_poke = true;
			}
			room_wake.notify_all();
		});
	}
#endif
}

void ct_host::RoomStarted()
{
	{
		std::lock_guard<std::mutex> lock(mutex);
		ipv6_address = GuessGlobalIPv6Address();
	}
	host->SetGuestSystemButtons(system_buttons);
	host->SetKeyMouseOn(key_mouse_newcomers);
#if CTMOBILE_CONSOLE
	if(ports)
	{
		std::vector<uint16_t> open = { host->Port() };
		if(config.web.enabled && config.web.port > 0 && WebGuestsSupported())
			open.push_back(config.web.port);
		ports->Open(open);
	}
#endif
}

void ct_host::RoomLoopExtras(std::unique_lock<std::mutex> &lock)
{
	if(!codes_dropped.empty())
	{
		// An earlier invite's room code leads nowhere any more
		std::vector<std::pair<std::string, std::string>> drop;
		drop.swap(codes_dropped);
		lock.unlock();
		for(const auto &d : drop)
		{
			std::string answer;
			Ask(Form({{"v", "1"}, {"action", "uncode"}, {"alias", d.first}, {"token", d.second}}), answer);
		}
		lock.lock();
	}
	if(upnp_changed.exchange(false))
	{
		lock.unlock();
		SendState();
		lock.lock();
	}
}

void ct_host::KeyMouse(const KeyMouseUpdate &u)
{
	if(device)
	{
		// This device's screen: only the pointer, where the host lets them (a phone takes no keys from outside)
		if(!cb.pointer)
			return;
		if(u.gone)
			cb.pointer(cb.user, u.slot, 0, 0, 0, 0, 1);
		else if(u.desktop && u.state.absolute)
			cb.pointer(cb.user, u.slot, u.state.buttons, u.state.x, u.state.y, u.wheel_y, 0);
		return;
	}
	int width = 1280, height = 720;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(!gc)
			return;
		const StreamInfo s = ctinternal::GcStream(gc);
		if(s.width)
			width = s.width;
		if(s.height)
			height = s.height;
	}
	std::lock_guard<std::mutex> lock(pointer_mutex);
	if(u.gone)
	{
		pointer.Leave(u.slot);
		return;
	}
	KeyMouseState s = u.state;
	if(u.desktop && s.absolute)
	{
		pointer_x = s.x;
		pointer_y = s.y;
	}
	else
	{
		// Mouse and keyboard for the game: the mouse moves the one pointer, a picture's pixel a step
		pointer_x = std::max(0, std::min(65535, pointer_x + static_cast<int>(static_cast<int64_t>(u.dx) * 65535 / width)));
		pointer_y = std::max(0, std::min(65535, pointer_y + static_cast<int>(static_cast<int64_t>(u.dy) * 65535 / height)));
		s.absolute = true;
		s.x = static_cast<uint16_t>(pointer_x);
		s.y = static_cast<uint16_t>(pointer_y);
	}
	pointer.Update(u.slot, s, u.wheel_y, u.wheel_x, SteadyMs());
}

void ct_host::NewKey(bool start_over, bool relay_gone)
{
	if(!host)
		return;
	std::lock_guard<std::recursive_mutex> one(key_mutex);
	const uint64_t turn = ++keys_made;
	const Secret secret = GenerateSecret();
	if(start_over)
		host->StartOver(secret);
	else
		host->SetSecret(secret, relay_gone ? NewKeyFor::Nobody : NewKeyFor::GuestsInside);
	if(turn != keys_made)
		return; // the relay was gone: RelayGone() made another one meanwhile
	{
		std::lock_guard<std::mutex> lock(mutex);
		std::lock_guard<std::mutex> room_lock(room_mutex);
		config.secret = secret;
		if(room.listed && !relay_gone)
		{
			host->KeyWentToStrangers(secret); // the list gets this one, too
			relay_gone = host->Reach().relay_fallback && !fell_back; // unless the relay went this moment
		}
		if(relay_gone)
		{
			fell_back = true;
			made_private = made_private || room.listed;
			room.listed = false;
		}
		MakeInvites();
		// A new room code with it; the old one is taken off the list
		if(code_sent && !code_alias_id.empty())
			codes_dropped.emplace_back(code_alias_id, code_token);
		code_alias_id.clear();
		code_alias = friends::CodeAlias();
		code_shown.clear();
		code_kept = code_refused = code_sent = false;
		code_problem.clear();
		code_for.clear();
		next_code = 0;
		code_token = RandomHex(16);
		room_changed = true;
	}
	room_wake.notify_all();
	SendState();
}

void ct_host::RelayGone(const HostReach &r)
{
	coplay::RelayGone gone;
	gone.device = true;
	gone.refusal = r.relay_refusal;
	gone.error = r.relay_error;
	// The queue ends, the room leaves the list and the room link leads here no more: each of them looks at
	// what NewKey() sets together with the new invites, so that none of them hands those out
	gone.queue_ended = !ctqueue::Id(*queue).empty();
	{
		std::lock_guard<std::mutex> lock(room_mutex);
		gone.made_private = room.listed || made_private;
	}
	gone.link_off = ctinternal::HostHasLink(this);
	gone.new_invite = r.needs_new_key || gone.queue_ended || gone.made_private;
	if(gone.queue_ended)
		ct_host_queue_on(this, 0);
	if(gone.new_invite)
		NewKey(false, true);
	else
	{
		std::lock_guard<std::mutex> lock(mutex);
		fell_back = true;
		MakeInvites();
	}
	// This device's upload carries no larger room; who is in stays
	if(host->MaxGuests() > kDirectGuests)
		host->SetMaxGuests(kDirectGuests);
	ExtrasNotice(this, RelayGoneText(gone));
	RoomChanged();
	ctinternal::HostPokeLink(this);
}

void ct_host_set_can_control(ct_host *h, int slot, int allowed)
{
	if(!h || !h->host || slot <= 0 || slot > 255)
		return;
	h->host->SetGuestCanControl(static_cast<uint8_t>(slot), allowed != 0);
	h->SendState();
}

void ct_host_set_silenced(ct_host *h, int slot, int silenced)
{
	if(!h || !h->host || slot <= 0 || slot > 255)
		return;
	h->host->SetGuestSilenced(static_cast<uint8_t>(slot), silenced != 0);
	h->SendState();
}

void ct_host_set_cam_blocked(ct_host *h, int slot, int blocked)
{
	if(!h || !h->host || slot <= 0 || slot > 255)
		return;
	h->host->SetGuestCamBlocked(static_cast<uint8_t>(slot), blocked != 0);
	h->SendState();
}

void ct_host_set_chat_blocked(ct_host *h, int slot, int blocked)
{
	if(!h || !h->host || slot <= 0 || slot > 255)
		return;
	h->host->SetGuestChatBlocked(static_cast<uint8_t>(slot), blocked != 0);
	h->SendState();
}

void ct_host_block(ct_host *h, int slot)
{
	if(h && h->host && slot > 0 && slot <= 255)
		h->Remove(slot, true);
}

void ct_host_set_join_policy(ct_host *h, int policy)
{
	if(!h)
		return;
	const JoinPolicy p = policy == 2 ? JoinPolicy::Ask : policy == 1 ? JoinPolicy::WatchFirst : JoinPolicy::Open;
	if(!h->host)
	{
		h->config.join_policy = p;
		return;
	}
	h->host->SetJoinPolicy(p);
	h->SendState();
	h->RoomChanged(); // the list says how newcomers get in
}

int ct_host_set_max_guests(ct_host *h, int max_guests)
{
	if(!h)
		return 0;
	size_t limit;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		limit = h->GuestLimit();
	}
	const size_t n = static_cast<size_t>(std::max(1, std::min(static_cast<int>(limit), max_guests)));
	if(!h->host)
	{
		h->config.max_guests = n;
		return static_cast<int>(n);
	}
	h->host->SetMaxGuests(n);
	h->SendState();
	h->RoomChanged(); // the list says how many fit
	return static_cast<int>(h->host->MaxGuests());
}

void ct_host_new_invite(ct_host *h)
{
	if(h)
		h->NewKey(false);
}

void ct_host_start_over(ct_host *h)
{
	if(h)
		h->NewKey(true);
}

void ct_host_set_system_buttons(ct_host *h, int allowed)
{
	if(!h)
		return;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		h->system_buttons = allowed != 0;
	}
	if(h->host)
	{
		h->host->SetGuestSystemButtons(allowed != 0);
		h->SendState();
	}
}

void ct_host_set_guests_may_sleep(ct_host *h, int allowed)
{
	if(!h)
		return;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		h->may_sleep = allowed != 0;
	}
	if(h->host)
	{
		h->host->SetGuestsMaySleep(allowed != 0);
		h->SendState();
	}
}

void ct_host_set_guests_may_wake(ct_host *h, int allowed)
{
	if(!h)
		return;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		h->may_wake = allowed != 0;
	}
	if(h->host)
	{
		h->host->SetGuestsMayWake(allowed != 0);
		h->SendState();
	}
}

void ct_host_set_console_asleep(ct_host *h, int asleep)
{
	if(!h || !h->host || h->device || h->talk)
		return;
	StreamInfo info;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		if(h->gc)
			return;
		if(asleep && h->console)
		{
			// The console's session ends: the room keeps its picture's kind, the app may free it
			h->last_console = ctinternal::ConsoleStream(h->console);
			ctinternal::ConsoleShare(h->console, nullptr);
			h->console = nullptr;
		}
		h->asleep = asleep != 0;
		info = h->console ? ctinternal::ConsoleStream(h->console) : h->last_console;
		info.console_asleep = h->asleep;
	}
	h->host->SetStreamInfo(info);
	h->SendState();
	h->RoomChanged();
}

void ct_host_set_key_mouse(ct_host *h, int slot, int allowed)
{
	if(!h || !h->host || slot <= 0 || slot > 255)
		return;
	h->host->SetGuestKeyMouse(static_cast<uint8_t>(slot), allowed != 0);
	h->SendState();
}

void ct_host_set_key_mouse_newcomers(ct_host *h, int allowed)
{
	if(!h)
		return;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		h->key_mouse_newcomers = allowed != 0;
	}
	if(h->host)
	{
		h->host->SetKeyMouseOn(allowed != 0);
		h->SendState();
	}
}

void ct_host_set_room_preview(ct_host *h, int on)
{
	if(!h)
		return;
	h->preview_on = on != 0;
	{
		std::lock_guard<std::mutex> lock(h->room_mutex);
		h->room_poke = true;
	}
	h->room_wake.notify_all();
	if(h->host)
		h->SendState();
}

int ct_host_set_ports(ct_host *h, int port, int web_port)
{
	if(!h || h->host || port < 0 || port > 65535 || web_port < 0 || web_port > 65535)
		return 0;
	h->config.port = static_cast<uint16_t>(port);
	h->web_port_wanted = web_port;
	return 1;
}

void ct_host_set_public_address(ct_host *h, const char *address)
{
	if(!h)
		return;
	std::string a = address ? address : "";
	while(!a.empty() && (a.back() == ' ' || a.back() == '\t' || a.back() == '\n' || a.back() == '\r'))
		a.pop_back();
	while(!a.empty() && (a.front() == ' ' || a.front() == '\t'))
		a.erase(a.begin());
	if(a.size() > 253 || a.find_first_of(" /?#@\"'<>\\") != std::string::npos)
		a.clear();
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		h->own_address = a;
		if(h->host)
			h->MakeInvites();
	}
	if(h->host)
		h->SendState();
}

void ct_host_set_upnp(ct_host *h, int on)
{
	if(h && !h->host)
		h->upnp_wanted = on != 0;
}

// ---- turns, each their own, chat
//
// What the desktop's Who plays and its host's panel offer besides (gui/src/qml/WhoPlays.qml,
// gui/src/streamsession_coplay.cpp, gui/src/streamsession_gc.cpp): one at a time with the host
// deciding or taking turns on a clock, each their own controller on a game computer (players 2 to
// 4 as friends come, each one's motors), a game computer's modes and Steam's own menus with
// friends, the chat's reactions, read marks and deleting, the statistics of each guest, and a
// supporter's room link kept pointing at this session (gui/src/supporterlinks.cpp).

} // extern "C" (opened again below)

struct HostExtras
{
	std::mutex mutex;
	/** Taking turns: the host takes turns too (Host keeps it, but does not say it). */
	bool host_takes_turns = true;
	/** Each their own controller: each friend's player on the game computer (0..2 for players 2 to 4; -1 none: watches). */
	std::map<uint8_t, int> pad_of;
	/** What each friend holds (a GcPadKind), as the room last said. */
	std::map<uint8_t, uint8_t> kind_of;
	/** The game computer whose statuses we hear, its modes (GcMode, GcSwitching) and Steam's menus. */
	ct_gc *hooked_gc = nullptr;
	uint8_t gc_mode = 0, gc_switching = 0;
	bool steam_menu = false;
	/** Mode switch for guests: friends switch its modes and use Steam's menus too. */
	bool guests_switch_modes = false;
	/** A friend asked it to switch (when; 0 none), and whether it began switching since. */
	uint64_t switch_asked_ms = 0;
	bool switch_seen = false;
	/** Its controllers' motors as last heard (left << 8 | right). */
	std::array<uint16_t, kGameComputerMaxPads> rumble{};
	/** What the host's app is told once (a friend switching modes), counted. */
	std::string notice;
	int notice_seq = 0;
	// The room link: its name and spelling, whether it leads here, why not; the thread keeping it
	std::string link_name, link_spelling;
	bool link_live = false;
	std::string link_problem;
	std::string link_for;
	bool link_stop = false;
	bool link_poke = false;
	std::condition_variable link_wake;
	std::thread link_thread;
};

std::shared_ptr<HostExtras> NewHostExtras()
{
	return std::make_shared<HostExtras>();
}

namespace {

ct_gc *GcOf(ct_host *h)
{
	std::lock_guard<std::mutex> lock(h->mutex);
	return h->gc;
}

uint8_t GcKindOf(ControllerKind k)
{
	return k == ControllerKind::DualSense ? kGcPadDualSense : k == ControllerKind::DualShock4 ? kGcPadDualShock4 : kGcPadXbox360;
}

const char *TurnPolicyName(TurnPolicy p)
{
	switch(p)
	{
		case TurnPolicy::HostPicks: return "host";
		case TurnPolicy::Turns: return "turns";
		default: return "pickup";
	}
}

std::string Bool(bool b) { return b ? "true" : "false"; }

/** A number for the statistics: -1 for one not known; whole, or with a decimal. */
std::string Number(double v, int decimals = 1)
{
	if(v < 0)
		return "-1";
	char b[32];
	std::snprintf(b, sizeof(b), "%.*f", decimals, v);
	return b;
}

/** A number of milliseconds as the statistics write it: whole ones, a tenth under ten. */
std::string Milliseconds(double ms)
{
	char b[32];
	if(ms < 9.95)
		std::snprintf(b, sizeof(b), "%.1f", ms);
	else
		std::snprintf(b, sizeof(b), "%ld", std::lround(ms));
	return b;
}

size_t SizedOut(const std::string &text, char *out, size_t size)
{
	Out(text, out, size);
	return text.size() + 1;
}

/** Who read how far, the reactions and the deleted messages, as a guest's marks callback gets them. */
std::string MarksJson(const ChatMarks &m)
{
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
		bool inner = true;
		for(const auto &e : msg.second)
		{
			j += std::string(inner ? "" : ",") + Js(e.first) + ":[";
			inner = false;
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
	return j + "]}";
}

/** Each their own controller: friends get the lowest free player of 2 to 4 as they come; gone ones' are free again. */
void AssignPlayers(ct_host *h)
{
	Host *host = h->host.get();
	if(!host)
		return;
	const std::vector<GuestInfo> guests = host->Guests();
	const bool each = host->GetMixMode() == MixMode::EachOwn && GcOf(h);
	HostExtras &x = *h->extras;
	std::map<uint8_t, int> players;
	{
		std::lock_guard<std::mutex> lock(x.mutex);
		x.kind_of.clear();
		for(const GuestInfo &g : guests)
			x.kind_of[g.slot] = GcKindOf(g.controller);
		for(auto it = x.pad_of.begin(); it != x.pad_of.end();)
		{
			const bool here = std::any_of(guests.begin(), guests.end(), [&](const GuestInfo &g) { return g.slot == it->first; });
			it = here ? std::next(it) : x.pad_of.erase(it);
		}
		if(!each)
			return;
		const int pads = static_cast<int>(kGameComputerMaxPads) - 1;
		for(const GuestInfo &g : guests)
		{
			if(x.pad_of.count(g.slot))
				continue;
			int free_pad = -1;
			for(int pad = 0; pad < pads && free_pad < 0; pad++)
			{
				const bool taken = std::any_of(x.pad_of.begin(), x.pad_of.end(), [pad](const std::pair<const uint8_t, int> &e) { return e.second == pad; });
				if(!taken)
					free_pad = pad;
			}
			x.pad_of[g.slot] = free_pad;
		}
		players = x.pad_of;
	}
	// Their controller's lights and everybody's list say which player they are (0 is player 1, the host)
	for(const auto &e : players)
		host->SetGuestPlayerIndex(e.first, e.second >= 0 ? static_cast<uint8_t>(e.second + 1) : Host::kNoPlayer);
}

/** A game computer's picture with its modes, as the guests are told (GcSyncRoomModes). */
void SyncStream(ct_host *h)
{
	ct_gc *gc = GcOf(h);
	if(!gc || !h->host)
		return;
	StreamInfo info = ctinternal::GcStream(gc);
	{
		std::lock_guard<std::mutex> lock(h->extras->mutex);
		info.gc_switching = h->extras->gc_switching;
		info.gc_mode_for_guests = h->extras->guests_switch_modes ? h->extras->gc_mode : 0;
	}
	h->host->SetStreamInfo(info);
}

/** What the game computer says of itself, on its network thread: every player's motors, its modes, Steam's menus. */
void OnGcStatus(ct_host *h, ct_gc *gc, const GcStatus &s)
{
	Host *host = h->host.get();
	if(!host || GcOf(h) != gc)
		return;
	HostExtras &x = *h->extras;
	const bool each = host->GetMixMode() == MixMode::EachOwn;
	bool first_rumble = false;
	std::vector<std::tuple<uint8_t, uint8_t, uint8_t>> guest_rumble;
	bool pads_again = false, stream_again = false, told = false;
	{
		std::lock_guard<std::mutex> lock(x.mutex);
		for(size_t i = 0; i < kGameComputerMaxPads; i++)
		{
			const uint16_t now = static_cast<uint16_t>(s.rumble_left[i] << 8 | s.rumble_right[i]);
			if(now == x.rumble[i])
				continue;
			x.rumble[i] = now;
			// Player 1's are the host's own, and the friends' who share its controller; the others a friend's own
			if(i == 0)
				first_rumble = !each;
			else if(each)
			{
				for(const auto &e : x.pad_of)
				{
					if(e.second == static_cast<int>(i) - 1)
						guest_rumble.emplace_back(e.first, s.rumble_left[i], s.rumble_right[i]);
				}
			}
		}
		if(x.switch_asked_ms && (s.switching == kGcSwitchingToDesktop || s.switching == kGcSwitchingToGameMode))
			x.switch_seen = true;
		if(x.switch_asked_ms && SteadyMs() - x.switch_asked_ms > 8000)
		{
			if(!x.switch_seen)
			{
				x.notice = "The game computer did not switch modes. Its log there says why (journalctl --user -u psrpt-host).";
				x.notice_seq++;
				told = true;
			}
			x.switch_asked_ms = 0;
		}
		// Steam's own menus have the input (or no longer): only the host's controller reaches them, unless friends may too
		if((s.steam_menu != 0) != x.steam_menu)
		{
			x.steam_menu = s.steam_menu != 0;
			pads_again = true;
		}
		if(s.mode != x.gc_mode || s.switching != x.gc_switching)
		{
			x.gc_mode = s.mode;
			x.gc_switching = s.switching;
			stream_again = true;
		}
	}
	if(first_rumble)
		host->SetRumble(s.rumble_left[0], s.rumble_right[0]);
	for(const auto &r : guest_rumble)
		host->SetGuestRumble(std::get<0>(r), std::get<1>(r), std::get<2>(r));
	if(stream_again)
		SyncStream(h);
	if(pads_again)
		ExtrasPads(h);
	if(stream_again || pads_again || told)
		h->SendState();
}

/** A friend asks to switch the game computer's mode (GcGuestSwitchesMode): only where the host lets friends. */
void GuestSwitchesMode(ct_host *h, const std::string &who, uint8_t mode)
{
	ct_gc *gc = GcOf(h);
	if(!gc || (mode != kGcModeGame && mode != kGcModeDesktop))
		return;
	HostExtras &x = *h->extras;
	{
		std::lock_guard<std::mutex> lock(x.mutex);
		if(!x.guests_switch_modes || x.gc_mode == kGcModeNone || (x.switch_asked_ms && SteadyMs() - x.switch_asked_ms < 10000))
			return;
		// Not while it goes from one mode to the other; from the desktop's question on its screen, back to Game Mode
		const bool waits = x.gc_switching == kGcSwitchingWaitsForChoice;
		if((x.gc_switching && !waits) || (!waits && mode == x.gc_mode) || (waits && mode != kGcModeGame))
			return;
		const std::string name = who.empty() ? "A friend" : who;
		x.notice = name + (mode == kGcModeDesktop ? " switches the game computer to Desktop Mode." : " switches the game computer to Game Mode.");
		x.notice_seq++;
		x.switch_asked_ms = SteadyMs();
		x.switch_seen = false;
	}
	ct_gc_switch_mode(gc, mode);
	h->SendState();
}

/** Where the room links are asked: next to the meeting point (psrpt_meet.php → psrpt_links.php). */
std::string LinksUrl()
{
	const std::string meet = kDefaultMeetUrl;
	const std::string file = "psrpt_meet.php";
	if(meet.size() > file.size() && meet.compare(meet.size() - file.size(), file.size(), file) == 0)
		return meet.substr(0, meet.size() - file.size()) + "psrpt_links.php";
	return std::string();
}

bool ValidLinkName(const std::string &name)
{
	if(name.size() < 3 || name.size() > 24 || name.find("--") != std::string::npos)
		return false;
	for(size_t i = 0; i < name.size(); i++)
	{
		const char c = name[i];
		const bool alnum = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
		if(!alnum && !(c == '-' && i > 0 && i + 1 < name.size()))
			return false;
	}
	return true;
}

std::string LinkUrl(const std::string &name)
{
	std::string page = kDefaultWebUrl;
	if(page.empty() || page.back() != '/')
		page += '/';
	return page + "r/" + name;
}

/**
 * What the room link is sent to lead to, to see when it changed: the invite and the link for web browsers,
 * or the viewer queue alone (its invite and web empty then: nobody gets into the room without a ticket).
 */
std::string LinkKey(const std::string &invite, const std::string &web, const std::string &queue)
{
	return queue.empty() ? invite + "\n" + web + "\n" : "\n\n" + queue;
}

/** One request to the room links, on the link's thread. */
bool AskLinks(ct_host *h, const std::string &body, std::string &answer)
{
	const std::string url = LinksUrl();
	if(!h->cb.http_post || url.empty())
		return false;
	HttpResponse response;
	if(!h->cb.http_post(h->cb.user, &response, url.c_str(), body.c_str(), 15000))
		return false;
	answer = response.body;
	return true;
}

/** Keeps the room link pointing at this session while it is shared (CoPlayUpdateRoomLink), and frees it at the end. */
void LinkLoop(ct_host *h)
{
	HostExtras &x = *h->extras;
	std::unique_lock<std::mutex> lock(x.mutex);
	std::string live_name, live_key;
	uint64_t next = 0;
	auto told = [&] {
		lock.unlock();
		h->SendState();
		lock.lock();
	};
	while(!x.link_stop)
	{
		x.link_poke = false;
		std::string name = x.link_name;
		const std::string spelling = x.link_spelling;
		const bool live = x.link_live;
		lock.unlock();
		std::string invite, web, key;
		Secret secret;
		{
			std::lock_guard<std::mutex> l(h->mutex);
			invite = h->code_invite; // through the meeting point when it is on, else with the address
			web = h->web_link;
			secret = h->config.secret;
			// The project's relay is gone: who follows the link would learn this device's address. It leads
			// here no more while this session lasts
			if(h->fell_back)
				name.clear();
		}
		// With a relay chosen, only once it is there: should it turn this session away, nobody has the invite yet
		if(!invite.empty() && !live && h->WaitsForRelay())
			invite.clear();
		// With the viewer queue on, the link leads to the queue: nobody gets the room's invite without a ticket
		const std::string queue = ctqueue::Id(*h->queue);
		if(!queue.empty())
		{
			invite.clear();
			web.clear();
		}
		else if(!name.empty() && !invite.empty())
		{
			// Anybody may have the link. And once more, now that it is said: the relay may have gone meanwhile
			h->host->KeyWentToStrangers(secret);
			if(!live && h->WaitsForRelay())
				invite.clear();
		}
		{
			std::lock_guard<std::mutex> l(h->room_mutex);
			key = h->supporter_key;
		}
		lock.lock();
		// Another name now, or none: the one it led here under leads nowhere any more
		if(!live_name.empty() && live_name != name)
		{
			const std::string form = Form({{"v", "1"}, {"action", "clear"}, {"name", live_name}, {"key", live_key}});
			live_name.clear();
			x.link_live = false;
			x.link_for.clear();
			lock.unlock();
			std::string answer;
			AskLinks(h, form, answer);
			lock.lock();
			told();
		}
		const bool want = !name.empty() && (!invite.empty() || !queue.empty()) && !key.empty();
		if(want && (LinkKey(invite, web, queue) != x.link_for || SteadyMs() >= next))
		{
			x.link_for = LinkKey(invite, web, queue);
			std::vector<std::pair<std::string, std::string>> fields = {{"v", "1"}, {"action", "set"}, {"name", name}, {"key", key},
				{"invite", invite}, {"web", web}, {"spelling", spelling.empty() ? name : spelling}};
			if(!queue.empty())
				fields.push_back({"queue", queue});
			const std::string form = Form(fields);
			lock.unlock();
			std::string answer;
			const bool got = AskLinks(h, form, answer);
			lock.lock();
			const bool was = x.link_live;
			const std::string problem_was = x.link_problem;
			if(got && JsonBool(answer, "ok"))
			{
				live_name = name;
				live_key = key;
				x.link_live = true;
				x.link_problem.clear();
				next = SteadyMs() + static_cast<uint64_t>(std::max(60000, JsonInt(answer, "refresh", 300000)));
			}
			else
			{
				// Sent again in a minute: the server may be back
				x.link_live = false;
				const std::string error = got ? JsonText(answer, "error") : std::string();
				x.link_problem = !got ? "The room links did not answer." : error.empty() ? "The room links did not take it." : error;
				next = SteadyMs() + 60000;
			}
			if(was != x.link_live || problem_was != x.link_problem)
				told();
			continue;
		}
		if(x.link_stop || x.link_poke)
			continue;
		const uint64_t now = SteadyMs();
		const uint64_t wait = want ? (next > now ? next - now : 0) : 60000;
		x.link_wake.wait_for(lock, std::chrono::milliseconds(wait), [&x] { return x.link_stop || x.link_poke; });
	}
	// The end: nobody hosts on it any more
	if(!live_name.empty())
	{
		x.link_live = false;
		const std::string form = Form({{"v", "1"}, {"action", "clear"}, {"name", live_name}, {"key", live_key}});
		lock.unlock();
		std::string answer;
		AskLinks(h, form, answer);
	}
}

/** Health of a guest's connection (StreamStats::GuestHealth): the worst of its numbers; 0 while none is known. */
struct GuestNumbers
{
	double rtt = -1, jitter = -1, fps = -1, shown = -1, frame = -1, worst = -1, mbps = -1, loss = -1, decode = -1;
	long lost = -1, dropped = -1;
	std::vector<double> times;
};

int Health(const GuestStatsInfo &g, const GuestNumbers &v)
{
	int health = 0;
	auto rate = [&health](double value, double wait, double bad) {
		if(value < 0)
			return;
		health = std::max(health, value >= bad ? 3 : value >= wait ? 2 : 1);
	};
	// Over the internet a few dozen milliseconds are normal; past these a player feels the delay
	rate(v.rtt, 80.0, 150.0);
	rate(v.loss, 1.0, 3.0);
	if(g.video)
	{
		rate(v.jitter, 5.0, 12.0);
		// The longest frame of the last seconds against the usual one: a hitch one sees
		if(v.frame > 0 && v.worst >= 0)
			rate(v.worst / v.frame, 4.0, 8.0);
	}
	if(g.fell_behind > 0)
		health = std::max(health, 2);
	return health;
}

const char *RouteWord(GuestRoute r)
{
	switch(r)
	{
		case GuestRoute::Relay: return "relay";
		case GuestRoute::Browser: return "browser";
		case GuestRoute::BrowserRelay: return "browser via relay";
		default: return "direct";
	}
}

/** A guest's line after its name (StreamStats::GuestLine): the chosen items that are known, joined by " · ". */
std::string GuestLine(const GuestStatsInfo &g, const GuestNumbers &v, uint32_t items)
{
	std::vector<std::string> parts;
	if(items & CT_GUEST_ROUTE)
		parts.push_back(RouteWord(g.route));
	if((items & CT_GUEST_ROUND_TRIP) && v.rtt >= 0)
		parts.push_back(Milliseconds(v.rtt) + " ms");
	if(!g.video)
		parts.push_back("controller only"); // no picture, so none of its numbers
	else
	{
		if((items & CT_GUEST_JITTER) && v.jitter >= 0)
			parts.push_back(Milliseconds(v.jitter) + " ms jitter");
		if((items & CT_GUEST_ARRIVING_FPS) && v.fps >= 0)
			parts.push_back(std::to_string(std::lround(v.fps)) + " fps in");
		if((items & CT_GUEST_SHOWN_FPS) && v.shown >= 0)
			parts.push_back(std::to_string(std::lround(v.shown)) + " fps");
		if((items & CT_GUEST_FRAME_TIME) && v.frame >= 0)
		{
			// The longest of the last seconds where it stands out: that is the stutter one feels
			if(v.worst >= 0 && v.worst >= v.frame * 1.5)
				parts.push_back(Milliseconds(v.frame) + " ms frames (" + Milliseconds(v.worst) + " worst)");
			else
				parts.push_back(Milliseconds(v.frame) + " ms frames");
		}
		if((items & CT_GUEST_BITRATE) && v.mbps >= 0)
			parts.push_back((v.mbps < 9.95 ? Number(v.mbps, 1) : std::to_string(std::lround(v.mbps))) + " Mbps");
		if((items & CT_GUEST_LOSS) && v.loss >= 0)
			parts.push_back(Number(v.loss, 1) + " % loss");
		if(items & CT_GUEST_FRAMES)
		{
			if(v.lost >= 0)
				parts.push_back(std::to_string(v.lost) + " lost");
			if(v.dropped > 0)
				parts.push_back(std::to_string(v.dropped) + " dropped");
		}
		if((items & CT_GUEST_DECODE) && v.decode >= 0)
			parts.push_back(Milliseconds(v.decode) + " ms decode");
	}
	std::string line;
	for(size_t i = 0; i < parts.size(); i++)
		line += (i ? " \xC2\xB7 " : "") + parts[i];
	return line;
}

} // namespace

std::string ExtrasState(ct_host *h)
{
	Host *host = h->host.get();
	if(!host)
		return std::string();
	const ControlState c = host->Control();
	const std::vector<GuestInfo> guests = host->Guests();
	ct_gc *gc = GcOf(h);
	HostExtras &x = *h->extras;
	auto slot = [](uint8_t s) { return std::to_string(s == kNoSlot ? -1 : static_cast<int>(s)); };
	std::string j = ",\"control\":{\"policy\":\"" + std::string(TurnPolicyName(c.policy)) + "\"";
	j += ",\"holder\":" + slot(c.holder) + ",\"next\":" + slot(c.next);
	j += ",\"turnMs\":" + std::to_string(c.turn_ms) + ",\"leftMs\":" + std::to_string(c.left_ms);
	j += ",\"paused\":" + Bool(c.flags & kControlPaused) + ",\"mayPass\":" + Bool(c.flags & kControlMayPass);
	j += ",\"skipAbsent\":" + Bool(c.flags & kControlSkipAbsent) + ",\"noSystemButtons\":" + Bool(c.flags & kControlNoSystemButtons);
	std::string invite_now;
	const std::string queue_now = ctqueue::Id(*h->queue);
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		if(!queue_now.empty())
			invite_now = LinkKey(std::string(), std::string(), queue_now);
		else if(!h->code_invite.empty())
			invite_now = LinkKey(h->code_invite, h->web_link, std::string());
		if(h->fell_back)
			invite_now.clear(); // it leads here no more (RelayGone())
	}
	std::lock_guard<std::mutex> lock(x.mutex);
	j += ",\"hostTakesTurns\":" + Bool(x.host_takes_turns) + ",\"order\":[";
	for(size_t i = 0; i < c.order.size(); i++)
		j += (i ? "," : "") + std::to_string(c.order[i]);
	// Who may get control: the host, and every friend who may play
	j += "]},\"playable\":[0";
	for(const GuestInfo &g : guests)
	{
		if(g.can_control)
			j += "," + std::to_string(g.slot);
	}
	j += "],\"eachOwn\":" + Bool(gc != nullptr);
	if(gc && host->GetMixMode() == MixMode::EachOwn)
	{
		j += ",\"playerNumbers\":{";
		bool first = true;
		for(const auto &e : x.pad_of)
		{
			if(e.second < 0)
				continue;
			j += std::string(first ? "" : ",") + "\"" + std::to_string(e.first) + "\":" + std::to_string(e.second + 2);
			first = false;
		}
		j += "}";
	}
	if(gc)
		j += ",\"gc\":{\"mode\":" + std::to_string(x.gc_mode) + ",\"switching\":" + std::to_string(x.gc_switching)
			+ ",\"steamMenu\":" + Bool(x.steam_menu) + ",\"guestsSwitchModes\":" + Bool(x.guests_switch_modes) + "}";
	j += ",\"notice\":" + Js(x.notice) + ",\"noticeSeq\":" + std::to_string(x.notice_seq);
	j += ",\"roomLink\":" + Js(x.link_live && !x.link_name.empty() ? LinkUrl(x.link_name) : std::string());
	j += ",\"roomLinkProblem\":" + Js(x.link_name.empty() ? std::string() : x.link_problem);
	// A new invite (the relay fell back, the link for browsers came): the room link leads to it at once
	if(!x.link_name.empty() && !invite_now.empty() && invite_now != x.link_for && x.link_thread.joinable())
	{
		x.link_poke = true;
		x.link_wake.notify_all();
	}
	return j;
}

bool ExtrasPads(ct_host *h)
{
	ct_gc *gc = GcOf(h);
	Host *host = h->host.get();
	if(!gc || !host)
		return false;
	HostExtras &x = *h->extras;
	const bool each = host->GetMixMode() == MixMode::EachOwn;
	bool held = false;
	std::map<uint8_t, int> players;
	std::map<uint8_t, uint8_t> kinds_of;
	{
		std::lock_guard<std::mutex> lock(x.mutex);
		// Steam's own menus have the input (where the modes switch): only the host's controller reaches them
		held = x.steam_menu && !x.guests_switch_modes;
		if(each)
		{
			players = x.pad_of;
			kinds_of = x.kind_of;
		}
	}
	uint8_t own_kind = kGcPadXbox360;
	const PadState own = ctinternal::GcOwnPad(gc, &own_kind);
	// Player 1: the host's own controller, with the friends' mixed in where they share it
	std::vector<PadState> pads(1, !each && !held ? host->MixedInput() : own);
	std::vector<uint8_t> kinds(1, own_kind);
	if(each)
	{
		// Players 2 to 4: the friends who have them; as many controllers as the last of them needs
		size_t count = 1;
		for(const auto &e : players)
		{
			if(e.second >= 0 && e.second < static_cast<int>(kGameComputerMaxPads) - 1)
				count = std::max(count, static_cast<size_t>(e.second) + 2);
		}
		pads.resize(count);
		kinds.resize(count, kGcPadXbox360);
		for(const auto &e : players)
		{
			if(e.second < 0 || e.second >= static_cast<int>(kGameComputerMaxPads) - 1)
				continue;
			const size_t i = static_cast<size_t>(e.second) + 1;
			if(!held)
				pads[i] = host->GuestInput(e.first);
			const auto k = kinds_of.find(e.first);
			if(k != kinds_of.end())
				kinds[i] = k->second;
		}
	}
	ctinternal::GcPads(gc, pads, kinds);
	return true;
}

void ExtrasHook(ct_host *h, HostCallbacks &hcb)
{
	// Who is here changed (or who plays): each their own players, and the game computer's controllers with them
	auto guests_changed = hcb.on_guests_changed;
	hcb.on_guests_changed = [h, guests_changed] {
		AssignPlayers(h);
		ExtrasPads(h);
		if(guests_changed)
			guests_changed();
	};
	hcb.on_mode_switch_requested = [h](uint8_t, const std::string &name, uint8_t mode) { GuestSwitchesMode(h, name, mode); };
	// Who read how far, reactions, deleted messages: the host's own too
	hcb.on_chat_marks = [h] {
		if(h->cb.marks && h->host)
			h->cb.marks(h->cb.user, MarksJson(h->host->GetChatMarks()).c_str());
	};
}

void ExtrasGc(ct_host *h)
{
	ct_gc *gc = GcOf(h);
	if(!gc)
		return;
	HostExtras &x = *h->extras;
	const GcStatus s = ctinternal::GcLastStatus(gc);
	ct_gc *before = nullptr;
	{
		std::lock_guard<std::mutex> lock(x.mutex);
		before = x.hooked_gc != gc ? x.hooked_gc : nullptr;
		x.hooked_gc = gc;
		x.gc_mode = s.mode;
		x.gc_switching = s.switching;
		x.steam_menu = s.steam_menu != 0;
		for(size_t i = 0; i < kGameComputerMaxPads; i++)
			x.rumble[i] = static_cast<uint16_t>(s.rumble_left[i] << 8 | s.rumble_right[i]);
	}
	if(before)
		ctinternal::GcOnStatus(before, nullptr);
	ctinternal::GcOnStatus(gc, [h, gc](const GcStatus &st) { OnGcStatus(h, gc, st); }, [h, gc] {
		// While Steam's menus hold the friends' controllers, the host's own goes as it is (the mix may not change with it)
		bool held = false;
		{
			std::lock_guard<std::mutex> lock(h->extras->mutex);
			held = h->extras->steam_menu && !h->extras->guests_switch_modes;
		}
		if(held && GcOf(h) == gc)
			ExtrasPads(h);
	});
	SyncStream(h);
	AssignPlayers(h);
	ExtrasPads(h);
}

void ExtrasStop(ct_host *h)
{
	HostExtras &x = *h->extras;
	ct_gc *hooked = nullptr;
	{
		std::lock_guard<std::mutex> lock(x.mutex);
		hooked = x.hooked_gc;
		x.hooked_gc = nullptr;
		x.link_stop = true;
	}
	x.link_wake.notify_all();
	// Once this returns, its statuses no longer come here
	if(hooked)
		ctinternal::GcOnStatus(hooked, nullptr);
	if(x.link_thread.joinable())
		x.link_thread.join();
}

void ExtrasNotice(ct_host *h, const std::string &text)
{
	HostExtras &x = *h->extras;
	std::lock_guard<std::mutex> lock(x.mutex);
	x.notice = text;
	x.notice_seq++;
}

// ------------------------------------------------------------------ a guest runs the viewer queue (ctroom.h ct_host_queue_manager)

void QueueManagerCheck(ct_host *h)
{
	Host *host = h->host.get();
	if(!host)
		return;
	const uint8_t now = host->QueueManager();
	bool left = false;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		if(now == h->queue_manager_seen)
			return;
		left = h->queue_manager_seen != 0 && now == 0;
		h->queue_manager_seen = now;
		h->queue_manager_twitch.clear();
		h->queue_manager_chat = false;
	}
	ctqueue::ManagerChanged(*h->queue, now != 0);
	if(left)
		ExtrasNotice(h, "The guest who ran the viewer queue left: you run it again. Everybody in line keeps their place.");
}

void QueueControlled(ct_host *h, uint8_t slot, const QueueControl &c)
{
	// As the desktop's CoPlayOnQueueControl: as if the host had pressed it, on the queue's thread as its own presses
	Host *host = h->host.get();
	if(!host || slot == 0 || host->QueueManager() != slot)
		return;
	switch(c.action)
	{
		case QueueAction::Switch:
			ct_host_queue_on(h, c.on ? 1 : 0);
			break;
		case QueueAction::Settings:
			ct_host_queue_set(h, ctqueue::SettingsJson(c).c_str());
			break;
		case QueueAction::RoundOver:
			ct_host_queue_round_over(h);
			break;
		case QueueAction::KeepRound:
			ct_host_queue_keep_round(h);
			break;
		case QueueAction::Remove:
			ct_host_queue_remove(h, c.entry.c_str());
			break;
		case QueueAction::Own:
			ct_host_queue_own(h, c.entry.c_str(), c.which, c.on ? 1 : 0);
			break;
		case QueueAction::Proven:
			// A viewer typed "!join CODE" in a chat of that guest's stream
			ctqueue::Proven(*h->queue, c.entry, c.twitch_id, c.login, c.name, c.badges);
			break;
		case QueueAction::Chat: {
			// Whether a chat is read for "!join", and the Twitch login the word names (the queue's thread sends it at once)
			{
				std::lock_guard<std::mutex> lock(h->mutex);
				h->queue_manager_twitch = c.entry.substr(0, 25);
				h->queue_manager_chat = c.on;
			}
			h->SendState();
			break;
		}
	}
}

extern "C" {

void ct_host_queue_chat(ct_host *h, const char *twitch_login, int reads)
{
	if(!h)
		return;
	const std::string login = twitch_login && ctlive::TwitchLogin(twitch_login) ? twitch_login : std::string();
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		if(h->queue_twitch == login && h->queue_chat == (reads != 0))
			return;
		h->queue_twitch = login;
		h->queue_chat = reads != 0;
	}
	// The word follows with the queue's next look at the room
	h->SendState();
}

void ct_host_queue_manager(ct_host *h, int slot)
{
	if(!h || !h->host || slot < 0 || slot > 255)
		return;
	std::string name;
	if(slot != 0)
	{
		// Only a guest of an app that is here, and not a viewer who came from the queue itself
		for(const GuestInfo &g : h->host->Guests())
		{
			if(g.slot == slot && !g.web && g.ticket.empty())
				name = g.name.empty() ? "A guest" : g.name;
		}
		if(name.empty())
			return;
	}
	uint8_t before;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		before = h->queue_manager_seen;
		h->queue_manager_twitch.clear();
		h->queue_manager_chat = false;
		// Seen before the room hears it: handing over and taking back are not "the guest left"
		h->queue_manager_seen = static_cast<uint8_t>(slot);
	}
	h->host->SetQueueManager(static_cast<uint8_t>(slot));
	const uint8_t now = h->host->QueueManager();
	if(now != slot)
	{
		// Refused (no longer here, a web browser): as it was
		std::lock_guard<std::mutex> lock(h->mutex);
		h->queue_manager_seen = now;
		return;
	}
	if(before != now)
		ctqueue::ManagerChanged(*h->queue, now != 0);
	ExtrasNotice(h, slot ? name + " runs the viewer queue now: their app shows it and their stream gets its card. Viewers still come in through your relay."
		: std::string("You run the viewer queue again."));
	// The room hears who runs it, the word names that streamer (the queue's thread), that guest gets how it is
	h->SendState();
}

} // extern "C"

extern "C" {

void ct_host_set_turn_policy(ct_host *h, int policy)
{
	if(h && h->host && policy >= 0 && policy <= static_cast<int>(TurnPolicy::Turns))
		h->host->SetTurnPolicy(static_cast<TurnPolicy>(policy));
}

void ct_host_give_control(ct_host *h, int slot)
{
	if(h && h->host && slot >= 0 && slot <= static_cast<int>(kMaxGuests))
		h->host->GiveControl(static_cast<uint8_t>(slot));
}

void ct_host_set_may_pass(ct_host *h, int allowed)
{
	if(h && h->host)
		h->host->SetMayPass(allowed != 0);
}

void ct_host_set_turn_minutes(ct_host *h, int minutes)
{
	if(h && h->host)
		h->host->SetTurnLength(static_cast<uint32_t>(std::max(0, std::min(240, minutes))) * 60000u);
}

void ct_host_set_host_takes_turns(ct_host *h, int takes)
{
	if(!h || !h->host)
		return;
	{
		std::lock_guard<std::mutex> lock(h->extras->mutex);
		h->extras->host_takes_turns = takes != 0;
	}
	h->host->SetHostTakesTurns(takes != 0);
	h->SendState(); // the switch shows it even where the turns do not change
}

void ct_host_set_skip_absent(ct_host *h, int skip)
{
	if(h && h->host)
		h->host->SetSkipAbsent(skip != 0);
}

void ct_host_pause_turns(ct_host *h, int paused)
{
	if(h && h->host)
		h->host->PauseTurns(paused != 0);
}

void ct_host_next_turn(ct_host *h)
{
	if(h && h->host)
		h->host->NextTurn();
}

void ct_host_extend_turn(ct_host *h, int minutes)
{
	if(h && h->host && minutes > 0 && minutes <= 240)
		h->host->ExtendTurn(static_cast<uint32_t>(minutes) * 60000u);
}

void ct_host_move_in_turns(ct_host *h, int slot, int delta)
{
	if(!h || !h->host || (delta != -1 && delta != 1))
		return;
	std::vector<uint8_t> order = h->host->Control().order;
	const auto it = std::find(order.begin(), order.end(), static_cast<uint8_t>(slot));
	if(it == order.end())
		return;
	const long index = it - order.begin();
	const long to = index + delta;
	if(to < 0 || to >= static_cast<long>(order.size()))
		return;
	std::swap(order[static_cast<size_t>(index)], order[static_cast<size_t>(to)]);
	h->host->SetTurnOrder(order);
}

void ct_host_set_player_number(ct_host *h, int slot, int number)
{
	const int pads = static_cast<int>(kGameComputerMaxPads) - 1;
	if(!h || !h->host || slot < 1 || slot > 255 || number < 2 || number > pads + 1)
		return;
	const int pad = number - 2;
	{
		std::lock_guard<std::mutex> lock(h->extras->mutex);
		auto mine = h->extras->pad_of.find(static_cast<uint8_t>(slot));
		if(mine == h->extras->pad_of.end())
			return;
		// Whoever has that player gets this one's
		const int old = mine->second;
		for(auto &e : h->extras->pad_of)
		{
			if(e.first != slot && e.second == pad)
				e.second = old;
		}
		mine->second = pad;
	}
	AssignPlayers(h);
	ExtrasPads(h);
	h->SendState();
}

void ct_host_set_guests_switch_modes(ct_host *h, int on)
{
	if(!h)
		return;
	{
		std::lock_guard<std::mutex> lock(h->extras->mutex);
		if(h->extras->guests_switch_modes == (on != 0))
			return;
		h->extras->guests_switch_modes = on != 0;
	}
	if(!h->host)
		return;
	SyncStream(h);
	// Steam's menus may be open right now: the friends' controllers reach them, or no longer
	ExtrasPads(h);
	h->SendState();
}

void ct_host_set_emotes(ct_host *h, const char *packs, const char *pack, int wheel)
{
	if(!h)
		return;
	{
		std::lock_guard<std::mutex> lock(h->emote_mutex);
		h->emote_packs = packs ? packs : "free";
		h->emote_pack = pack && *pack ? pack : "free";
		h->emote_wheel = wheel != 0;
	}
	std::lock_guard<std::mutex> hold(g_emote_host_mutex);
	g_emote_host = h;
}

void ct_host_tell_clip(ct_host *h, int seconds)
{
	if(h && h->host)
		h->host->TellClip(static_cast<uint8_t>(std::clamp(seconds, 1, 255)));
}

int ct_host_emote(ct_host *h, const char *pack, int index)
{
	if(!h || !h->host || !pack || index < 0 || index >= kEmotesPerPack)
		return 0;
	return h->host->SendEmote(pack, static_cast<uint8_t>(index)) ? 1 : 0;
}

void ct_host_react(ct_host *h, uint32_t seq, const char *emoji, int on)
{
	if(h && h->host && seq && emoji && *emoji)
		h->host->React(seq, emoji, on != 0);
}

void ct_host_chat_delete(ct_host *h, uint32_t seq)
{
	if(h && h->host && seq)
		h->host->DeleteChat(seq);
}

void ct_host_chat_read(ct_host *h, uint32_t seq)
{
	if(h && h->host && seq)
		h->host->SetChatRead(seq);
}

size_t ct_host_guest_stats_json(ct_host *h, uint32_t items, char *out, size_t size)
{
	if(!h || !h->host)
		return SizedOut("[]", out, size);
	// A report this old says nothing about now any more (the guest froze, or its way up broke)
	constexpr uint64_t kReportStaleMs = 3500;
	// The longest frame time of about the last two seconds
	constexpr size_t kWorstOf = 120;
	std::string j = "[";
	bool first = true;
	for(const GuestStatsInfo &g : h->host->GuestStats())
	{
		GuestNumbers v;
		v.rtt = g.rtt_ms ? static_cast<double>(g.rtt_ms) : -1;
		v.loss = g.loss_permille != kStatUnknown16 ? g.loss_permille / 10.0 : -1;
		const StatsReport &r = g.report;
		if(g.have_report && g.report_age_ms < kReportStaleMs)
		{
			auto tenths = [](uint16_t n) { return n == kStatUnknown16 ? -1.0 : n / 10.0; };
			auto whole = [](uint32_t n) { return n == kStatUnknown32 ? -1L : static_cast<long>(std::min<uint32_t>(n, 2147483647u)); };
			v.fps = tenths(r.fps_x10);
			v.shown = tenths(r.shown_fps_x10);
			v.frame = tenths(r.frame_time_x10);
			v.jitter = tenths(r.jitter_x10);
			v.decode = tenths(r.decode_x10);
			v.mbps = r.kbps == kStatUnknown32 ? -1 : r.kbps / 1000.0;
			v.lost = whole(r.frames_lost);
			v.dropped = whole(r.frames_dropped);
			for(uint8_t t : g.frame_times)
				v.times.push_back(t * (kFrameTimeUnitUs / 1000.0));
			const size_t from = v.times.size() > kWorstOf ? v.times.size() - kWorstOf : 0;
			if(from < v.times.size())
				v.worst = *std::max_element(v.times.begin() + static_cast<std::ptrdiff_t>(from), v.times.end());
		}
		else if(g.loss_permille != kStatUnknown16 && g.have_report)
			v.loss = -1; // the loss came with the stale report: unknown too
		const std::string note = !g.video ? "Controller only: no picture goes there."
			: !g.reports ? "An older app or page: it says its round trip and loss, nothing more."
			: v.fps < 0 ? "Waiting for its numbers\xE2\x80\xA6" : "";
		j += std::string(first ? "" : ",") + "{\"slot\":" + std::to_string(g.slot) + ",\"name\":" + Js(g.name.empty() ? "Guest " + std::to_string(g.slot) : g.name);
		first = false;
		j += ",\"route\":" + std::to_string(static_cast<int>(g.route)) + ",\"routeWord\":" + Js(RouteWord(g.route));
		j += ",\"video\":" + Bool(g.video) + ",\"reports\":" + Bool(g.reports);
		j += ",\"rtt\":" + Number(v.rtt) + ",\"jitter\":" + Number(v.jitter) + ",\"fps\":" + Number(v.fps) + ",\"shown\":" + Number(v.shown);
		j += ",\"frameMs\":" + Number(v.frame) + ",\"worstMs\":" + Number(v.worst) + ",\"mbps\":" + Number(v.mbps, 2);
		j += ",\"loss\":" + Number(v.loss) + ",\"lost\":" + std::to_string(v.lost) + ",\"dropped\":" + std::to_string(v.dropped);
		j += ",\"decode\":" + Number(v.decode) + ",\"fellBehind\":" + std::to_string(g.fell_behind);
		j += ",\"health\":" + std::to_string(Health(g, v)) + ",\"line\":" + Js(GuestLine(g, v, items ? items : CT_GUEST_DEFAULT));
		j += ",\"note\":" + Js(note) + ",\"frameTimes\":[";
		for(size_t i = 0; i < v.times.size(); i++)
			j += (i ? "," : "") + Number(v.times[i]);
		j += "]}";
	}
	return SizedOut(j + "]", out, size);
}

size_t ct_guest_stats_items(char *out, size_t size)
{
	// The desktop's words (Settings › Sound & Wi-Fi › Stream statistics, Each guest's line)
	static const struct { uint32_t bit; const char *title; const char *text; } items[] = {
		{ CT_GUEST_ROUTE, "Route", "Direct, through the relay, or in a web browser." },
		{ CT_GUEST_ROUND_TRIP, "Round trip", "There and back between you and them." },
		{ CT_GUEST_JITTER, "Jitter", "How unevenly the pictures reach them." },
		{ CT_GUEST_ARRIVING_FPS, "Arriving frame rate", "Pictures that reach them a second." },
		{ CT_GUEST_SHOWN_FPS, "Shown frame rate", "Pictures their screen shows a second." },
		{ CT_GUEST_FRAME_TIME, "Frame time", "The time from one picture to the next, and the longest lately." },
		{ CT_GUEST_BITRATE, "Bit rate", "How much reaches them a second." },
		{ CT_GUEST_LOSS, "Loss", "What gets lost on the way to them, before it is repaired." },
		{ CT_GUEST_FRAMES, "Lost and dropped frames", "Pictures lost on the way, and the ones they dropped." },
		{ CT_GUEST_DECODE, "Decode time", "A picture's time in their decoder." },
	};
	std::string j = "[";
	for(size_t i = 0; i < sizeof(items) / sizeof(items[0]); i++)
		j += std::string(i ? "," : "") + "{\"bit\":" + std::to_string(items[i].bit) + ",\"title\":" + Js(items[i].title)
			+ ",\"text\":" + Js(items[i].text) + "}";
	return SizedOut(j + "]", out, size);
}

void ct_host_set_room_link(ct_host *h, const char *name, const char *spelling)
{
	if(!h)
		return;
	std::string n = name ? name : "";
	for(char &c : n)
		c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
	if(!ValidLinkName(n))
		n.clear();
	std::string sp = spelling ? spelling : "";
	std::string lower = sp;
	for(char &c : lower)
		c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
	if(lower != n)
		sp.clear(); // only the name itself, with capitals where its owner likes them
	HostExtras &x = *h->extras;
	{
		std::lock_guard<std::mutex> lock(x.mutex);
		if(x.link_stop || (n == x.link_name && sp == x.link_spelling))
			return;
		x.link_name = n;
		x.link_spelling = sp;
		x.link_problem.clear();
		x.link_for.clear();
		x.link_poke = true;
		if(!x.link_thread.joinable() && !n.empty())
			x.link_thread = std::thread([h] { LinkLoop(h); });
	}
	x.link_wake.notify_all();
	if(h->host)
		h->SendState();
}

size_t ct_room_link_name(const char *text, char *out, size_t size)
{
	// As the page reads one (web/js/roomlinks.js) and the desktop (supporter::NameInLink): "…/r/nico",
	// "/r/nico" or "r/nico" in the address's path only; as links of 0.8.0 and before say it, "…#r=nico"
	std::string t = text ? text : "";
	while(!t.empty() && (t.back() == ' ' || t.back() == '\n' || t.back() == '\r' || t.back() == '\t'))
		t.pop_back();
	size_t start = 0;
	while(start < t.size() && (t[start] == ' ' || t[start] == '\n' || t[start] == '\t'))
		start++;
	t = t.substr(start);
	auto name_char = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-'; };
	std::string found;
	// In the path: up to the first "?" or "#"
	std::string path = t.substr(0, std::min(t.find('?'), t.find('#')));
	if(!path.empty() && path.back() == '/')
		path.pop_back();
	const size_t r = path.rfind("r/");
	if(r != std::string::npos && (r == 0 || path[r - 1] == '/'))
	{
		const std::string candidate = path.substr(r + 2);
		if(candidate.size() >= 3 && candidate.size() <= 24 && std::all_of(candidate.begin(), candidate.end(), name_char))
			found = candidate;
	}
	if(found.empty())
	{
		// "#r=name", "r=name": at the start or after a "#", ending at "&", "?" or the end
		for(size_t at = t.find("r="); at != std::string::npos && found.empty(); at = t.find("r=", at + 1))
		{
			if(at != 0 && t[at - 1] != '#')
				continue;
			size_t end = at + 2;
			while(end < t.size() && name_char(t[end]))
				end++;
			if(end < t.size() && t[end] != '&' && t[end] != '?')
				continue;
			const std::string candidate = t.substr(at + 2, end - at - 2);
			if(candidate.size() >= 3 && candidate.size() <= 24)
				found = candidate;
		}
	}
	// Typed with capitals, the same link
	for(char &c : found)
		c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
	return SizedOut(ValidLinkName(found) ? found : std::string(), out, size);
}

int ct_room_link_valid(const char *name)
{
	return name && ValidLinkName(name) ? 1 : 0;
}

size_t ct_room_link_url(const char *name, char *out, size_t size)
{
	const std::string n = name ? name : "";
	return SizedOut(ValidLinkName(n) ? LinkUrl(n) : std::string(), out, size);
}

size_t ct_room_links_server(char *out, size_t size)
{
	return SizedOut(LinksUrl(), out, size);
}

} // extern "C"

// For the room's extras (ctroom_internal.h)
namespace ctinternal {

Host *HostCore(ct_host *h) { return h ? h->host.get() : nullptr; }
const ct_callbacks &HostAppCallbacks(ct_host *h) { return h->cb; }
std::string HostName(ct_host *h) { return h ? h->name : std::string(); }

// For the viewer queue (ctqueue_internal.h)

void HostQueueOver(ct_host *h)
{
	std::lock_guard<std::recursive_mutex> one(h->key_mutex);
	{
		// The relay went: RelayGone() ended the queue, and makes the new invite itself
		std::lock_guard<std::mutex> lock(h->mutex);
		if(h->fell_back)
			return;
	}
	if(!h->host || h->host->Reach().relay_fallback)
		return;
	h->NewKey(false);
	ExtrasNotice(h, QueueOffText(HostHasLink(h)));
}

bool HostHasLink(ct_host *h)
{
	std::lock_guard<std::mutex> lock(h->extras->mutex);
	return !h->extras->link_name.empty();
}

void HostRelayAsProjects(ct_host *h)
{
	h->relay_project = true;
	h->config.relay_fallback = true;
}

ctqueue::Room HostQueueRoom(ct_host *h)
{
	ctqueue::Room r;
	r.hosting = h->host != nullptr;
	r.host_name = h->name;
	const bool connected = h->host && h->host->Reach().relay == RelayState::Ok;
	// A guest runs it for its stream (ct_host_queue_manager): its name, and whose chat it reads
	if(Host *host = h->host.get())
	{
		r.manager = host->QueueManager();
		if(r.manager != 0)
		{
			for(const GuestInfo &g : host->Guests())
			{
				if(g.slot == r.manager)
					r.manager_name = g.name.empty() ? "A guest" : g.name;
			}
		}
	}
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		if(r.manager != 0)
		{
			r.manager_twitch = h->queue_manager_twitch;
			r.manager_chat = h->queue_manager_chat;
		}
		r.relay_chosen = h->config.relay.Valid() && !h->fell_back;
		r.relay = r.relay_chosen && connected;
		r.twitch = !h->queue_twitch.empty() ? h->queue_twitch : h->twitch;
		r.chat = h->queue_chat;
		// Called viewers join through the relay: the page's link works in the apps too
		r.invite = !h->web_link.empty() ? h->web_link : h->code_invite;
		r.page = h->web_page;
		r.seats_most = static_cast<int>(h->GuestLimit());
	}
	{
		std::lock_guard<std::mutex> lock(h->room_mutex);
		r.title = h->room.game.empty() ? h->room.title : h->room.game;
	}
	{
		std::lock_guard<std::mutex> lock(h->extras->mutex);
		if(h->extras->link_live && !h->extras->link_name.empty())
			r.room_link = LinkUrl(h->extras->link_name);
	}
	return r;
}

ctqueue::Queue &HostQueue(ct_host *h) { return *h->queue; }

void HostSendState(ct_host *h)
{
	if(h)
		h->SendState();
}

void HostPokeLink(ct_host *h)
{
	HostExtras &x = *h->extras;
	{
		std::lock_guard<std::mutex> lock(x.mutex);
		x.link_poke = true;
	}
	x.link_wake.notify_all();
}

} // namespace ctinternal

// ------------------------------------------------------------------ going live (ctlive.h)

extern "C" {

void ct_host_set_live(ct_host *h, int live, int leave_me_out)
{
	if(!h || !h->host)
		return;
	uint8_t media = h->host->LocalMedia() & ~static_cast<uint8_t>(kMediaLive | kMediaNoStreams);
	if(live)
		media |= kMediaLive;
	if(leave_me_out)
		media |= kMediaNoStreams;
	h->host->SetLocalMedia(media);
	h->SendState();
}

void ct_host_set_twitch(ct_host *h, const char *login)
{
	if(!h)
		return;
	const std::string value = login && ctlive::TwitchLogin(login) ? login : std::string();
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		if(h->twitch == value)
			return;
		h->twitch = value;
	}
	h->RoomChanged();
}

} // extern "C"

uint32_t ct_night_step_host(ct_night *night, ct_host *h, uint32_t *lead_ms)
{
	if(lead_ms)
		*lead_ms = 0;
	if(!night || !h || !h->host)
		return 0;
	// Who is there: oneself (the host, slot 0, playing where a console or game computer is shared) and the friends in
	std::vector<ctnight::Who> who;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		who.push_back({ 0, h->name, h->console != nullptr || h->gc != nullptr });
	}
	for(const GuestInfo &g : h->host->Guests())
		who.push_back({ g.slot, g.name, g.controller != ControllerKind::None && g.can_control });
	// One's own buttons are not reported as they change (only the friends' are): looked at each step too
	for(const PlayerInput &p : h->host->Inputs().players)
		h->ears.Buttons(p.slot, p.buttons);
	return night->Step(who, 0, h->ears, lead_ms);
}
