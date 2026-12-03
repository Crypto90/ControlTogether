// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Music of one's own to the room (ctroom.h), as the desktop app's music player
// (gui/src/roommusicfiles.cpp and its part in gui/src/streamsession_coplay.cpp): the list, what
// plays, shuffle and repeat, and the sound in real time, 20 ms at a time, encoded as the room's music
// (Opus, 48 kHz stereo, 128 kbit/s). The app decodes the files (the system's decoders) and reads
// their tags. A guest's goes to the host (Client::SendMusicUp, SendMusicNowUp), which passes it on;
// the host's to everybody (Host::PushMusic, SetMusicNow, SetMusicList), and friends' presses of
// its controls and a friend's music played to the room come back here.

#include "ctroom_internal.h"
#include "ctlive_internal.h"

#include <coplay/blob.h>

#include <opus.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace coplay;

namespace {

constexpr int kRate = 48000;
constexpr size_t kFrame = 960; // 20 ms
constexpr int kBitrate = 128000;
/** As the desktop's: more makes no sense to a room, and a whole disk added by mistake stops here. */
constexpr size_t kMaxTracks = 5000;
/** What the app decodes ahead at most (it plays in real time), and what a song waits for before it starts. */
constexpr size_t kAhead = kRate * 2 / 5;
constexpr size_t kPrime = kRate / 10;
/** Songs added or their tags read in a row: the app and the room hear of them together, this much later. */
constexpr uint64_t kSoonMs = 300;
/** The host's list goes to the room at most this often (each time a blob for everybody). */
constexpr uint64_t kListEveryMs = 1000;

uint64_t PlayerMs()
{
	return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count());
}

std::string Quote(const std::string &text)
{
	std::string out = "\"";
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

const char *Bool(bool b) { return b ? "true" : "false"; }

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

std::string Text(const char *s, size_t max = kMusicTextMax)
{
	return s ? TruncateUtf8(s, max) : std::string();
}

/**
 * Any rate to 48 kHz, stereo: a windowed sinc of sixteen taps (music, not a voice), carried on from
 * one call to the next so that the pieces join without a seam.
 */
class Resampler
{
	public:
		void Reset()
		{
			in.clear();
			rate = 0;
		}

		void Push(const int16_t *pcm, size_t frames, int channels, int r, std::vector<int16_t> &out)
		{
			if(!pcm || !frames || channels < 1 || r < 8000 || r > 384000)
				return;
			auto left = [&](size_t i) { return pcm[i * static_cast<size_t>(channels)]; };
			auto right = [&](size_t i) { return pcm[i * static_cast<size_t>(channels) + (channels > 1 ? 1 : 0)]; };
			if(r == kRate)
			{
				rate = r;
				for(size_t i = 0; i < frames; i++)
				{
					out.push_back(left(i));
					out.push_back(right(i));
				}
				return;
			}
			if(r != rate)
				Start(r);
			for(size_t i = 0; i < frames; i++)
			{
				in.push_back(left(i) / 32768.0f);
				in.push_back(right(i) / 32768.0f);
			}
			const size_t n = in.size() / 2;
			while(pos + kTaps < static_cast<double>(n))
			{
				const size_t i = static_cast<size_t>(pos);
				// The table has a row for a whole step too (kPhases): no sample beyond the last is needed
				const int phase = std::min(kPhases, static_cast<int>(std::lround((pos - static_cast<double>(i)) * kPhases)));
				const float *c = &table[static_cast<size_t>(phase) * 2 * kTaps];
				float l = 0, rr = 0;
				const size_t first = i + 1 - kTaps;
				for(size_t k = 0; k < 2 * kTaps; k++)
				{
					l += in[(first + k) * 2] * c[k];
					rr += in[(first + k) * 2 + 1] * c[k];
				}
				out.push_back(Clip(l));
				out.push_back(Clip(rr));
				pos += step;
			}
			// What no output needs any more goes
			const size_t keep_from = static_cast<size_t>(pos) + 1 - kTaps;
			if(keep_from > 0)
			{
				in.erase(in.begin(), in.begin() + static_cast<std::ptrdiff_t>(keep_from * 2));
				pos -= static_cast<double>(keep_from);
			}
		}

	private:
		static constexpr size_t kTaps = 8; // on each side
		static constexpr int kPhases = 256;

		static int16_t Clip(float v)
		{
			const float s = v * 32768.0f;
			return static_cast<int16_t>(std::max(-32768.0f, std::min(32767.0f, std::round(s))));
		}

		void Start(int r)
		{
			rate = r;
			step = static_cast<double>(r) / kRate;
			// Down from a higher rate: nothing above the new half may stay
			const double cutoff = std::min(1.0, static_cast<double>(kRate) / r) * 0.95;
			table.assign(static_cast<size_t>(kPhases + 1) * 2 * kTaps, 0.0f);
			const double pi = 3.14159265358979323846;
			for(int p = 0; p <= kPhases; p++)
			{
				const double frac = static_cast<double>(p) / kPhases;
				double sum = 0;
				std::vector<double> c(2 * kTaps);
				for(size_t k = 0; k < 2 * kTaps; k++)
				{
					const double x = static_cast<double>(k) - static_cast<double>(kTaps - 1) - frac;
					const double s = x == 0 ? 1.0 : std::sin(pi * cutoff * x) / (pi * cutoff * x);
					const double w = std::abs(x) >= kTaps ? 0.0 : 0.42 + 0.5 * std::cos(pi * x / kTaps) + 0.08 * std::cos(2 * pi * x / kTaps);
					c[k] = s * w;
					sum += c[k];
				}
				for(size_t k = 0; k < 2 * kTaps; k++)
					table[static_cast<size_t>(p) * 2 * kTaps + k] = static_cast<float>(sum != 0 ? c[k] / sum : 0);
			}
			// Silence before the first sample, so that it comes out at once
			in.assign((kTaps - 1) * 2, 0.0f);
			pos = static_cast<double>(kTaps - 1);
		}

		std::vector<float> in;
		std::vector<float> table;
		double pos = 0;
		double step = 1;
		int rate = 0;
};

} // namespace

struct ct_music
{
	ct_music_callbacks cb{};
	ct_session *session = nullptr;
	ct_host *host = nullptr;

	std::mutex mutex;
	std::condition_variable wake;
	std::thread thread;
	bool quit = false;

	struct Track
	{
		uint64_t id = 0;
		std::string uri;
		std::string title;
		std::string artist;
		std::string album;
		uint32_t duration_ms = 0;
		/** Its cover for the room, by the cover's own name (one picture for every song of an album). */
		std::string cover;
	};
	std::vector<Track> tracks;
	uint64_t next_id = 1;
	std::map<std::string, std::vector<uint8_t>> covers;
	int current = -1;
	bool playing = false;
	/** Ours is the room's music (a guest: where the host lets guests). */
	bool on = false;
	bool shuffle = false;
	int repeat = CT_MUSIC_REPEAT_OFF;
	/** Another number for each song started, also the same one again, and each jump (MusicNow::track). */
	uint32_t track_number = 0;
	/** Shuffle: what played in this round, in its order (for Previous). */
	std::vector<uint64_t> played;
	std::mt19937 random{std::random_device{}()};

	// The sound of the song that plays: 48 kHz stereo waiting to go out, and where the song is
	uint32_t gen = 0;
	std::vector<int16_t> buffer;
	Resampler resampler;
	bool fed_end = false;
	bool primed = false;
	bool any_out = false;
	/** Songs in a row that gave nothing (moved, broken): all of them, and it stops. */
	size_t failures = 0;
	uint64_t frames = 0;
	OpusEncoder *encoder = nullptr;

	// The room
	bool guests_control = false;
	bool guests_play = false;
	bool now_dirty = true;
	bool list_dirty = false;
	uint64_t next_now = 0;
	uint64_t next_list = 0;
	/** Songs added or tags read: told together a moment later (Soon). */
	bool soon = false;
	uint64_t soon_at = 0;
	uint32_t list_id = 0;
	/** A guest: the host lets guests play now, and has confirmed that ours plays (the last who starts plays). */
	bool room_may = false;
	bool confirmed = false;
	/** Hosting: a friend's music that plays to the room, whose cover we have handed on. */
	uint8_t dj = 0;
	std::string dj_name;
	MusicNow dj_now;
	OpusDecoder *dj_decoder = nullptr;
	std::set<std::string> dj_covers;
	std::string notice;
	uint32_t notice_seq = 0;

	// For the app, handed over outside the lock (Flush)
	bool state_dirty = true;
	bool open_wanted = false;
	std::string open_uri;
	uint32_t open_ms = 0;
	uint32_t open_gen = 0;
	std::vector<std::pair<std::string, std::vector<uint8_t>>> blobs_out;
	// Another app's sound as the room's music (ct_music_program), instead of the list
	bool program = false;
	std::string program_title;
	std::string program_artist;

	~ct_music()
	{
		if(encoder)
			opus_encoder_destroy(encoder);
		if(dj_decoder)
			opus_decoder_destroy(dj_decoder);
	}

	bool Hosting() const { return host != nullptr; }

	/** Something plays to the room from here: a song of the list, or another app's sound. */
	bool Sounding() const { return on && playing && (current >= 0 || program); }

	uint32_t PositionMs() const { return static_cast<uint32_t>(frames / (kRate / 1000)); }

	/** Whether we may play to the room now: always as the host, a guest where the host lets guests. */
	bool May() const { return Hosting() || room_may; }

	// ------------------------------------------------------------------ the list and what plays (with mutex)

	void Changed()
	{
		state_dirty = true;
		now_dirty = true;
		wake.notify_all();
	}

	void ListChanged()
	{
		list_dirty = true;
		Changed();
	}

	/** The list grew or learnt its tags: the app and the room hear of it a moment later, with what else comes. */
	void Soon()
	{
		list_dirty = true;
		if(!soon)
		{
			soon = true;
			soon_at = PlayerMs() + kSoonMs;
		}
	}

	/** The song at `index` ready to play from `at_ms`: the app is asked to decode it. */
	bool Open(int index, uint32_t at_ms = 0)
	{
		if(index < 0 || index >= static_cast<int>(tracks.size()))
			return false;
		current = index;
		gen++;
		buffer.clear();
		resampler.Reset();
		fed_end = false;
		primed = false;
		any_out = false;
		frames = static_cast<uint64_t>(at_ms) * (kRate / 1000);
		track_number++;
		if(shuffle && std::find(played.begin(), played.end(), tracks[static_cast<size_t>(index)].id) == played.end())
			played.push_back(tracks[static_cast<size_t>(index)].id);
		open_wanted = true;
		open_uri = tracks[static_cast<size_t>(index)].uri;
		open_ms = at_ms;
		open_gen = gen;
		Changed();
		return true;
	}

	/** Nothing to decode any more: what a stale decoder still sends is left out. */
	void Close()
	{
		gen++;
		buffer.clear();
		fed_end = false;
		primed = false;
		open_wanted = false;
	}

	void Play(int index)
	{
		if(index < 0 || index >= static_cast<int>(tracks.size()) || !May())
			return;
		TakeOver();
		program = false;
		playing = true;
		Open(index);
	}

	/** Ours becomes the room's music. */
	void TakeOver()
	{
		if(!on)
		{
			on = true;
			confirmed = false;
			if(Hosting() && dj != 0)
			{
				// Ours takes over from a friend's (the room hears it from SetMusicNow)
				dj = 0;
				dj_name.clear();
				dj_now = MusicNow();
				state_dirty = true;
			}
		}
	}

	void SetPlaying(bool want)
	{
		if(want && !May())
			return;
		if(program)
		{
			if(!want)
				Stop();
			return;
		}
		if(current < 0)
		{
			if(want && !tracks.empty())
			{
				const int first = shuffle ? static_cast<int>(random() % tracks.size()) : 0;
				Play(first);
			}
			return;
		}
		if(want)
			TakeOver();
		if(playing == want)
			return;
		playing = want;
		Changed();
	}

	int Following()
	{
		if(tracks.empty())
			return -1;
		if(shuffle)
		{
			std::vector<int> left;
			for(size_t i = 0; i < tracks.size(); i++)
			{
				if(static_cast<int>(i) != current && std::find(played.begin(), played.end(), tracks[i].id) == played.end())
					left.push_back(static_cast<int>(i));
			}
			if(left.empty())
			{
				if(repeat != CT_MUSIC_REPEAT_ALL || tracks.size() < 2)
					return repeat == CT_MUSIC_REPEAT_ALL ? current : -1;
				for(size_t i = 0; i < tracks.size(); i++)
					if(static_cast<int>(i) != current)
						left.push_back(static_cast<int>(i));
			}
			return left[random() % left.size()];
		}
		const int next = current + 1;
		if(next < static_cast<int>(tracks.size()))
			return next;
		return repeat == CT_MUSIC_REPEAT_ALL ? 0 : -1;
	}

	void Next()
	{
		if(tracks.empty())
			return;
		if(shuffle && played.size() >= tracks.size())
			played.clear();
		int next = Following();
		if(next < 0)
			next = 0; // the end of the list: back to its start
		if(playing)
			Play(next);
		else
			Open(next);
	}

	void Previous()
	{
		if(current < 0)
			return;
		if(PositionMs() > 3000)
		{
			Seek(0);
			return;
		}
		int before = current - 1;
		if(shuffle && played.size() >= 2)
		{
			// The one that played before this one
			played.pop_back();
			const uint64_t id = played.back();
			played.pop_back();
			for(size_t i = 0; i < tracks.size(); i++)
				if(tracks[i].id == id)
					before = static_cast<int>(i);
		}
		if(before < 0)
			before = repeat == CT_MUSIC_REPEAT_ALL ? static_cast<int>(tracks.size()) - 1 : 0;
		if(playing)
			Play(before);
		else
			Open(before);
	}

	void Seek(uint32_t ms)
	{
		if(current < 0)
			return;
		const uint32_t duration = tracks[static_cast<size_t>(current)].duration_ms;
		if(duration > 0)
			ms = std::min(ms, duration);
		// A jump: decoded anew from there, and the room counts on from there
		Open(current, ms);
	}

	/** The song came to its end: the next, as shuffle and repeat say. */
	void Ended()
	{
		failures = any_out ? 0 : failures + 1;
		if(failures >= std::max<size_t>(1, tracks.size()))
		{
			// Nothing here can be played (moved, gone, broken)
			failures = 0;
			playing = false;
			Close();
			Changed();
			return;
		}
		if(!playing)
		{
			Close();
			Changed();
			return;
		}
		if(repeat == CT_MUSIC_REPEAT_ONE && any_out)
		{
			Play(current);
			return;
		}
		if(shuffle && repeat == CT_MUSIC_REPEAT_ALL && played.size() >= tracks.size())
			played.clear();
		const int next = Following();
		if(next >= 0)
		{
			Play(next);
			return;
		}
		// The end of the list: ready at its start, quiet
		playing = false;
		played.clear();
		Open(0);
	}

	void Remove(int index)
	{
		if(index < 0 || index >= static_cast<int>(tracks.size()))
			return;
		const uint64_t id = tracks[static_cast<size_t>(index)].id;
		played.erase(std::remove(played.begin(), played.end(), id), played.end());
		tracks.erase(tracks.begin() + index);
		if(index < current)
			current--;
		else if(index == current)
		{
			// What takes its place plays on, or nothing
			Close();
			current = -1;
			if(playing && index < static_cast<int>(tracks.size()))
				Play(index);
			else
				playing = false;
		}
		ListChanged();
	}

	void Move(int from, int to)
	{
		const int n = static_cast<int>(tracks.size());
		if(from < 0 || from >= n || to < 0 || to >= n || from == to)
			return;
		Track t = tracks[static_cast<size_t>(from)];
		tracks.erase(tracks.begin() + from);
		tracks.insert(tracks.begin() + to, t);
		if(current == from)
			current = to;
		else if(from < current && to >= current)
			current--;
		else if(from > current && to <= current)
			current++;
		ListChanged();
	}

	void Stop()
	{
		if(!on && !playing)
			return;
		if(program)
		{
			program = false;
			Close();
		}
		on = false;
		playing = false;
		confirmed = false;
		Changed();
	}

	// ------------------------------------------------------------------ to the room (with mutex)

	MusicNow Now(std::vector<uint8_t> &cover)
	{
		MusicNow now;
		if(on && program)
		{
			now.kind = kMusicProgram;
			now.playing = playing;
			now.track = track_number;
			now.title = program_title;
			now.artist = program_artist;
			return now;
		}
		if(!on || current < 0 || current >= static_cast<int>(tracks.size()))
			return now;
		const Track &t = tracks[static_cast<size_t>(current)];
		now.kind = kMusicFiles;
		now.playing = playing;
		now.track = track_number;
		now.position_ms = PositionMs();
		now.duration_ms = t.duration_ms;
		now.title = t.title;
		now.artist = t.artist;
		now.album = t.album;
		now.index = static_cast<uint16_t>(std::min(current + 1, 65535));
		now.count = static_cast<uint16_t>(std::min<size_t>(tracks.size(), 65535));
		now.guests_control = Hosting() && guests_control;
		auto it = covers.find(t.cover);
		if(it != covers.end())
			cover = it->second;
		return now;
	}

	/** What plays and the list, as the room should know them: at each change, and again now and then. */
	void Room(uint64_t now_ms)
	{
		if(Hosting())
		{
			Host *h = ctinternal::HostCore(host);
			if(!h)
			{
				now_dirty = list_dirty = false;
				return;
			}
			if(list_dirty && now_ms >= next_list)
			{
				list_dirty = false;
				next_list = now_ms + kListEveryMs;
				std::vector<MusicListEntry> entries;
				for(const Track &t : tracks)
					entries.push_back({ t.title, t.artist, t.duration_ms });
				const std::vector<uint8_t> bytes = entries.empty() ? std::vector<uint8_t>() : WriteMusicList(entries);
				list_id = bytes.empty() ? 0 : MusicListId(MakeBlobRef(bytes));
				h->SetMusicList(bytes);
			}
			// The host counts the position on by itself; again every five seconds against drifting
			if(now_dirty || (on && playing && now_ms >= next_now))
			{
				now_dirty = false;
				next_now = now_ms + 5000;
				std::vector<uint8_t> cover;
				const MusicNow m = Now(cover);
				h->SetMusicNow(m, cover);
			}
			return;
		}
		// A guest's list stays here: the room gets what plays, not the list
		list_dirty = false;
		Client *c = ctinternal::SessionClient(session);
		if(!c)
		{
			now_dirty = false;
			return;
		}
		// What the host says: whether guests may play, and whether ours is the one that plays
		const MusicNow room = ctinternal::SessionMusicNow(session);
		const int slot = ctinternal::SessionSlot(session);
		if(room.guests_play != room_may)
		{
			room_may = room.guests_play;
			state_dirty = true;
		}
		if(on)
		{
			const bool ours = room.dj != 0 && static_cast<int>(room.dj) == slot;
			if(ours)
				confirmed = true;
			else if(!room.guests_play || confirmed)
			{
				on = false;
				playing = false;
				confirmed = false;
				notice = !room.guests_play ? "The host stopped music from guests." : "Somebody else plays music to the room now.";
				notice_seq++;
				state_dirty = true;
				now_dirty = false;
				return;
			}
		}
		// Ours: at each change and every two seconds (the room counts on, and one may get lost);
		// stopped: "nothing" once, so that the host lets the room go
		if(now_dirty || (on && now_ms >= next_now))
		{
			now_dirty = false;
			next_now = now_ms + 2000;
			std::vector<uint8_t> cover;
			MusicNow m = Now(cover);
			if(!cover.empty())
				m.cover = c->SetMusicCover(cover);
			c->SendMusicNowUp(m);
		}
	}

	// ------------------------------------------------------------------ the player's thread

	void Run()
	{
		int err = 0;
		encoder = opus_encoder_create(kRate, 2, OPUS_APPLICATION_AUDIO, &err);
		if(err != OPUS_OK)
			encoder = nullptr;
		if(encoder)
			opus_encoder_ctl(encoder, OPUS_SET_BITRATE(kBitrate));
		std::vector<int16_t> pcm(kFrame * 2);
		std::vector<uint8_t> packet(4000);
		using clock = std::chrono::steady_clock;
		auto next = clock::now();
		std::unique_lock<std::mutex> lock(mutex);
		while(!quit)
		{
			const uint64_t now_ms = PlayerMs();
			if(soon && now_ms >= soon_at)
			{
				soon = false;
				state_dirty = true;
				now_dirty = true;
			}
			bool out = false;
			const bool active = Sounding();
			if(active)
			{
				const size_t waiting = buffer.size() / 2;
				if(!primed && (waiting >= kPrime || fed_end))
					primed = true;
				if(primed && waiting > 0 && (waiting >= kFrame || fed_end))
				{
					const size_t got = std::min(waiting, kFrame);
					std::copy(buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(got * 2), pcm.begin());
					std::fill(pcm.begin() + static_cast<std::ptrdiff_t>(got * 2), pcm.end(), 0);
					buffer.erase(buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(got * 2));
					frames += got;
					any_out = true;
					out = true;
					const int n = encoder ? opus_encode(encoder, pcm.data(), static_cast<int>(kFrame), packet.data(),
						static_cast<opus_int32>(packet.size())) : 0;
					if(n > 0)
					{
						if(Hosting())
						{
							if(Host *h = ctinternal::HostCore(host))
								h->PushMusic(packet.data(), static_cast<size_t>(n));
						}
						else if(Client *c = ctinternal::SessionClient(session))
							c->SendMusicUp(packet.data(), static_cast<size_t>(n));
					}
				}
				else if(fed_end && waiting == 0 && !program)
					Ended();
			}
			Room(now_ms);
			// Another app's sound is heard here from that app already
			const bool hear = out && !program;
			lock.unlock();
			// The stream gets the room's music also when another app plays it here
			if(out)
				ctlive::Sound(CT_LIVE_ROOM_MUSIC, 0, pcm.data(), kFrame, 2, 48000);
			if(hear && cb.audio)
				cb.audio(cb.user, pcm.data(), kFrame);
			Flush();
			lock.lock();
			if(quit)
				break;
			if(Sounding())
			{
				// Every 20 ms; far behind (the device slept): from now on, instead of catching up in a rush
				next += std::chrono::milliseconds(20);
				const auto t = clock::now();
				if(t - next > std::chrono::milliseconds(200))
					next = t;
				wake.wait_until(lock, next, [this] { return quit; });
			}
			else
			{
				// Quiet: the room's news now and then (the list when it is due), or at once when something happens
				wake.wait_for(lock, std::chrono::milliseconds(soon ? 60 : 250), [this] {
					return quit || Sounding() || state_dirty || now_dirty || open_wanted;
				});
				next = clock::now();
			}
		}
	}

	/** What the app should hear of: the state, a file to decode, a friend's cover (without the lock). */
	void Flush()
	{
		std::string state;
		bool open = false;
		std::string uri;
		uint32_t ms = 0, g = 0;
		std::vector<std::pair<std::string, std::vector<uint8_t>>> blobs;
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(state_dirty)
			{
				state_dirty = false;
				state = StateJson();
			}
			if(open_wanted)
			{
				open_wanted = false;
				open = true;
				uri = open_uri;
				ms = open_ms;
				g = open_gen;
			}
			blobs.swap(blobs_out);
		}
		for(const auto &b : blobs)
			if(cb.blob)
				cb.blob(cb.user, b.first.c_str(), b.second.data(), b.second.size());
		if(open && cb.open)
			cb.open(cb.user, uri.c_str(), ms, g);
		if(!state.empty() && cb.state)
			cb.state(cb.user, state.c_str());
	}

	std::string StateJson()
	{
		std::string j = "{\"host\":" + std::string(Bool(Hosting())) + ",\"on\":" + Bool(on) + ",\"playing\":" + Bool(playing);
		j += ",\"current\":" + std::to_string(current) + ",\"track\":" + std::to_string(track_number);
		j += ",\"positionMs\":" + std::to_string(PositionMs());
		j += ",\"durationMs\":" + std::to_string(current >= 0 && current < static_cast<int>(tracks.size())
			? tracks[static_cast<size_t>(current)].duration_ms : 0);
		j += ",\"shuffle\":" + std::string(Bool(shuffle)) + ",\"repeat\":" + std::to_string(repeat);
		j += ",\"list\":[";
		for(size_t i = 0; i < tracks.size(); i++)
		{
			const Track &t = tracks[i];
			j += std::string(i ? "," : "") + "{\"uri\":" + Quote(t.uri) + ",\"title\":" + Quote(t.title) + ",\"artist\":" + Quote(t.artist);
			j += ",\"album\":" + Quote(t.album) + ",\"durationMs\":" + std::to_string(t.duration_ms);
			j += ",\"cover\":" + std::string(Bool(covers.count(t.cover) > 0)) + "}";
		}
		j += "],\"may\":" + std::string(Bool(May())) + ",\"guestsControl\":" + Bool(guests_control);
		j += ",\"guestsPlay\":" + std::string(Bool(Hosting() ? guests_play : room_may));
		j += ",\"dj\":" + std::to_string(dj) + ",\"djName\":" + Quote(dj_name);
		j += ",\"djNow\":{\"title\":" + Quote(dj_now.title) + ",\"artist\":" + Quote(dj_now.artist) + ",\"album\":" + Quote(dj_now.album);
		j += ",\"cover\":\"" + (dj_now.cover.Valid() ? Hex(dj_now.cover.hash.data(), dj_now.cover.hash.size()) : std::string()) + "\"";
		j += ",\"playing\":" + std::string(Bool(dj_now.playing)) + ",\"positionMs\":" + std::to_string(dj_now.position_ms);
		j += ",\"durationMs\":" + std::to_string(dj_now.duration_ms) + "}";
		j += ",\"program\":" + Quote(on && program ? program_title : std::string());
		j += ",\"notice\":" + Quote(notice) + ",\"noticeSeq\":" + std::to_string(notice_seq) + "}";
		return j;
	}

	// ------------------------------------------------------------------ hosting: what friends do (with mutex)

	void OnControl(const MusicControl &control)
	{
		if(!on || !guests_control || current < 0)
			return;
		// Pressed on a song that is not the one any more (somebody was quicker): nothing
		const bool on_this = control.track == track_number;
		switch(control.action)
		{
			case kMusicPlay: SetPlaying(true); break;
			case kMusicPause: SetPlaying(false); break;
			case kMusicNext: if(on_this) Next(); break;
			case kMusicPrevious: if(on_this) Previous(); break;
			case kMusicSeek: if(on_this) Seek(control.position_ms); break;
			case kMusicPlayIndex:
			case kMusicPlayNext:
				// Chosen from the list as it is now (a list changed meanwhile: nothing)
				if(list_id == 0 || control.track != list_id)
					return;
				Choose(static_cast<int>(control.position_ms), control.action == kMusicPlayNext);
				break;
			default:
				break;
		}
	}

	/** A song of the list now, or right after the one that plays. */
	void Choose(int index, bool after)
	{
		if(index < 0 || index >= static_cast<int>(tracks.size()))
			return;
		if(!after || current < 0)
		{
			Play(index);
			return;
		}
		if(index > current + 1)
			Move(index, current + 1);
		else if(index < current)
			Move(index, current);
	}

	void OnDjChanged(uint8_t slot, const std::string &name)
	{
		dj = slot;
		dj_name = name;
		if(slot != 0)
		{
			// Theirs plays: ours rests
			on = false;
			playing = false;
			notice = name + " plays music to the room now.";
			notice_seq++;
		}
		else
			dj_now = MusicNow();
		state_dirty = true;
		wake.notify_all();
	}

	void OnDjNow(const MusicNow &now)
	{
		const bool news = now.title != dj_now.title || now.artist != dj_now.artist || now.playing != dj_now.playing
			|| now.track != dj_now.track || now.cover.hash != dj_now.cover.hash;
		dj_now = now;
		if(now.cover.Valid())
		{
			const std::string hex = Hex(now.cover.hash.data(), now.cover.hash.size());
			Host *h = ctinternal::HostCore(host);
			if(!dj_covers.count(hex) && h)
			{
				BlobData data = h->Avatar(now.cover.hash);
				if(data && !data->empty())
				{
					dj_covers.insert(hex);
					blobs_out.emplace_back(hex, *data);
				}
			}
		}
		if(news)
		{
			state_dirty = true;
			wake.notify_all();
		}
	}

	/** A friend's music, heard here too: decoded for the app. */
	bool OnDjMusic(const uint8_t *data, size_t size, std::vector<int16_t> &pcm)
	{
		if(dj == 0)
			return false;
		if(!dj_decoder)
		{
			int err = 0;
			dj_decoder = opus_decoder_create(kRate, 2, &err);
			if(err != OPUS_OK)
			{
				dj_decoder = nullptr;
				return false;
			}
		}
		pcm.resize(5760 * 2);
		const int n = opus_decode(dj_decoder, data, static_cast<opus_int32>(size), pcm.data(), 5760, 0);
		if(n <= 0)
			return false;
		pcm.resize(static_cast<size_t>(n) * 2);
		return true;
	}
};

namespace {

/** The players there are: a host's callbacks find theirs here, and nothing after it is freed. */
std::mutex registry_mutex;
std::vector<ct_music *> registry;

ct_music *HostPlayer(ct_host *h)
{
	for(ct_music *m : registry)
		if(m->host == h)
			return m;
	return nullptr;
}

ct_music *Make(ct_session *s, ct_host *h, const ct_music_callbacks *callbacks)
{
	auto *m = new ct_music;
	if(callbacks)
		m->cb = *callbacks;
	m->session = s;
	m->host = h;
	{
		std::lock_guard<std::mutex> lock(registry_mutex);
		registry.push_back(m);
	}
	m->thread = std::thread([m] { m->Run(); });
	return m;
}

/**
 * Does something to the player under its lock; its thread tells the app what came of it (never the
 * caller's thread, which may be the app's main thread).
 */
template<typename F>
void With(ct_music *m, F f)
{
	if(!m)
		return;
	{
		std::lock_guard<std::mutex> lock(m->mutex);
		f(*m);
	}
	m->wake.notify_all();
}

} // namespace

namespace ctinternal {

void HostRoomHooks(ct_host *h, HostCallbacks &cb)
{
	cb.on_music_control = [h](uint8_t, const std::string &, const MusicControl &control) {
		std::lock_guard<std::mutex> registry_lock(registry_mutex);
		if(ct_music *m = HostPlayer(h))
			With(m, [&](ct_music &p) { p.OnControl(control); });
	};
	cb.on_dj_changed = [h](uint8_t slot, const std::string &name) {
		std::lock_guard<std::mutex> registry_lock(registry_mutex);
		if(ct_music *m = HostPlayer(h))
			With(m, [&](ct_music &p) { p.OnDjChanged(slot, name); });
	};
	cb.on_dj_now = [h](const MusicNow &now) {
		std::lock_guard<std::mutex> registry_lock(registry_mutex);
		if(ct_music *m = HostPlayer(h))
			With(m, [&](ct_music &p) { p.OnDjNow(now); });
	};
	cb.on_dj_music = [h](const uint8_t *data, size_t size) {
		std::lock_guard<std::mutex> registry_lock(registry_mutex);
		ct_music *m = HostPlayer(h);
		if(!m)
			return;
		std::vector<int16_t> pcm;
		bool got = false;
		{
			std::lock_guard<std::mutex> lock(m->mutex);
			got = m->OnDjMusic(data, size, pcm);
		}
		if(got)
			ctlive::Sound(CT_LIVE_ROOM_MUSIC, 0, pcm.data(), pcm.size() / 2, 2, 48000);
		if(got && m->cb.audio)
			m->cb.audio(m->cb.user, pcm.data(), pcm.size() / 2);
	};
	HostChatHooks(h, cb);
}

} // namespace ctinternal

extern "C" {

ct_music *ct_music_new_guest(ct_session *session, const ct_music_callbacks *callbacks)
{
	if(!session || !ctinternal::SessionClient(session))
		return nullptr;
	return Make(session, nullptr, callbacks);
}

ct_music *ct_music_new_host(ct_host *host, const ct_music_callbacks *callbacks)
{
	if(!host || !ctinternal::HostCore(host))
		return nullptr;
	ct_music *m = Make(nullptr, host, callbacks);
	// Guests do not play their own until the host lets them (Host's own default too)
	return m;
}

void ct_music_free(ct_music *m)
{
	if(!m)
		return;
	{
		std::lock_guard<std::mutex> lock(registry_mutex);
		registry.erase(std::remove(registry.begin(), registry.end(), m), registry.end());
	}
	{
		std::lock_guard<std::mutex> lock(m->mutex);
		m->quit = true;
		// Ours leaves the room with us: the room hears "nothing"
		if(m->on)
		{
			std::vector<uint8_t> none;
			if(m->Hosting())
			{
				if(Host *h = ctinternal::HostCore(m->host))
					h->SetMusicNow(MusicNow(), none);
			}
			else if(Client *c = ctinternal::SessionClient(m->session))
				c->SendMusicNowUp(MusicNow());
		}
		m->Close();
	}
	m->wake.notify_all();
	if(m->thread.joinable())
		m->thread.join();
	delete m;
}

int ct_music_add(ct_music *m, const char *uri, const char *title, const char *artist, const char *album, uint32_t duration_ms)
{
	int index = -1;
	if(!m || !uri || !*uri)
		return -1;
	With(m, [&](ct_music &p) {
		if(p.tracks.size() >= kMaxTracks)
			return;
		ct_music::Track t;
		t.id = p.next_id++;
		t.uri = uri;
		t.title = Text(title);
		t.artist = Text(artist);
		t.album = Text(album);
		t.duration_ms = duration_ms;
		p.tracks.push_back(t);
		index = static_cast<int>(p.tracks.size()) - 1;
		p.Soon();
	});
	return index;
}

void ct_music_tags(ct_music *m, const char *uri, const char *title, const char *artist, const char *album, uint32_t duration_ms,
	const uint8_t *cover, size_t cover_size)
{
	if(!m || !uri)
		return;
	std::string key;
	std::vector<uint8_t> bytes;
	if(cover && cover_size && cover_size <= kMusicCoverMax)
	{
		bytes.assign(cover, cover + cover_size);
		const BlobRef ref = MakeBlobRef(bytes);
		key = Hex(ref.hash.data(), 8);
	}
	With(m, [&](ct_music &p) {
		bool any = false, now = false;
		for(size_t i = 0; i < p.tracks.size(); i++)
		{
			ct_music::Track &t = p.tracks[i];
			if(t.uri != uri)
				continue;
			if(title && *title)
				t.title = Text(title);
			if(artist)
				t.artist = Text(artist);
			if(album)
				t.album = Text(album);
			if(duration_ms)
				t.duration_ms = duration_ms;
			if(!key.empty())
				t.cover = key;
			any = true;
			now = now || static_cast<int>(i) == p.current;
		}
		if(!key.empty() && any)
			p.covers[key] = bytes;
		if(any)
		{
			p.Soon();
			// The tags of the song that plays: the room hears of them at once
			if(now)
			{
				p.state_dirty = true;
				p.now_dirty = true;
			}
		}
	});
}

void ct_music_play(ct_music *m, int index) { With(m, [&](ct_music &p) { p.Play(index); }); }
void ct_music_play_next(ct_music *m, int index) { With(m, [&](ct_music &p) { p.Choose(index, true); }); }
void ct_music_set_playing(ct_music *m, int on) { With(m, [&](ct_music &p) { p.SetPlaying(on != 0); }); }
void ct_music_next(ct_music *m) { With(m, [&](ct_music &p) { p.Next(); }); }
void ct_music_previous(ct_music *m) { With(m, [&](ct_music &p) { p.Previous(); }); }
void ct_music_seek(ct_music *m, uint32_t ms) { With(m, [&](ct_music &p) { p.Seek(ms); }); }
void ct_music_remove(ct_music *m, int index) { With(m, [&](ct_music &p) { p.Remove(index); }); }
void ct_music_move(ct_music *m, int from, int to) { With(m, [&](ct_music &p) { p.Move(from, to); }); }
void ct_music_stop(ct_music *m) { With(m, [&](ct_music &p) { p.Stop(); }); }

void ct_music_clear(ct_music *m)
{
	With(m, [&](ct_music &p) {
		p.Close();
		p.tracks.clear();
		p.played.clear();
		p.covers.clear();
		p.current = -1;
		p.playing = false;
		p.on = false;
		p.ListChanged();
	});
}

void ct_music_set_shuffle(ct_music *m, int on)
{
	With(m, [&](ct_music &p) {
		if(p.shuffle == (on != 0))
			return;
		p.shuffle = on != 0;
		p.played.clear();
		if(p.shuffle && p.current >= 0)
			p.played.push_back(p.tracks[static_cast<size_t>(p.current)].id);
		p.state_dirty = true;
		p.wake.notify_all();
	});
}

void ct_music_set_repeat(ct_music *m, int mode)
{
	With(m, [&](ct_music &p) {
		p.repeat = std::max(0, std::min(2, mode));
		p.state_dirty = true;
		p.wake.notify_all();
	});
}

void ct_music_set_guests(ct_music *m, int control, int play)
{
	With(m, [&](ct_music &p) {
		if(!p.Hosting())
			return;
		p.guests_control = control != 0;
		if(p.guests_play != (play != 0))
		{
			p.guests_play = play != 0;
			if(Host *h = ctinternal::HostCore(p.host))
				h->SetGuestsPlayMusic(p.guests_play);
		}
		p.Changed();
	});
}

int ct_music_feed(ct_music *m, uint32_t gen, const int16_t *pcm, size_t frames, int channels, int rate)
{
	if(!m)
		return 0;
	std::lock_guard<std::mutex> lock(m->mutex);
	if(m->quit || gen != m->gen || m->fed_end)
		return 0;
	if(pcm && frames)
	{
		m->resampler.Push(pcm, frames, channels, rate, m->buffer);
		m->wake.notify_all();
	}
	return m->buffer.size() / 2 >= kAhead ? 2 : 1;
}

void ct_music_feed_end(ct_music *m, uint32_t gen)
{
	if(!m)
		return;
	std::lock_guard<std::mutex> lock(m->mutex);
	if(gen != m->gen)
		return;
	m->fed_end = true;
	m->wake.notify_all();
}

void ct_music_program(ct_music *m, const char *title, const char *artist)
{
	With(m, [&](ct_music &p) {
		if(!p.May())
			return;
		p.TakeOver();
		p.Close(); // a song's decoder stops: what it still sends is stale
		p.program = true;
		p.program_title = Text(title);
		p.program_artist = Text(artist);
		p.playing = true;
		p.resampler.Reset();
		p.frames = 0;
		p.any_out = false;
		p.track_number++;
		p.Changed();
	});
}

void ct_music_program_feed(ct_music *m, const int16_t *pcm, size_t frames, int channels, int rate)
{
	if(!m || !pcm || !frames)
		return;
	std::lock_guard<std::mutex> lock(m->mutex);
	if(m->quit || !m->program || !m->on)
		return;
	m->resampler.Push(pcm, frames, channels, rate, m->buffer);
	// It comes in real time: whatever piles up beyond a moment is dropped, so the room hears it now
	const size_t waiting = m->buffer.size() / 2;
	if(waiting > kAhead)
		m->buffer.erase(m->buffer.begin(), m->buffer.begin() + static_cast<std::ptrdiff_t>((waiting - kPrime) * 2));
	m->wake.notify_all();
}

size_t ct_music_state_json(ct_music *m, char *out, size_t size)
{
	std::string j = "{}";
	if(m)
	{
		std::lock_guard<std::mutex> lock(m->mutex);
		j = m->StateJson();
	}
	if(out && size)
	{
		const size_t n = std::min(j.size(), size - 1);
		std::memcpy(out, j.data(), n);
		out[n] = '\0';
	}
	return j.size() + 1;
}

uint32_t ct_music_position_ms(ct_music *m)
{
	if(!m)
		return 0;
	std::lock_guard<std::mutex> lock(m->mutex);
	return m->PositionMs();
}

} // extern "C"
