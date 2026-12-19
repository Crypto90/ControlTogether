// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Clips in the phone, tablet and TV apps: see ctclip.h. The same buffer, file, mix and MP4 as the desktop app's
// (coplay/clip.h).

#include "ctclip_internal.h"
#include "ctlive.h"

#include <coplay/socket.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>

using namespace coplay;

namespace {

/** A voice this loud is talking (web/js/audio.js GATE_RMS), and for this long after it. */
constexpr double kTalkRms = 0.006 * 32768.0;
constexpr uint64_t kTalkHoldMs = 350;
/** A phone has less memory than a computer; 30 seconds of a PS5 at its best are about 110 MB. */
constexpr size_t kMaxBytes = 120 * 1024 * 1024;

struct Store
{
	ClipBuffer pieces{ClipBuffer::Limits{kClipSeconds, kMaxBytes}};

	std::mutex mutex;
	// What holds whether clips are on or not
	VideoCodec codec = VideoCodec::H264;
	uint16_t width = 0, height = 0;
	std::vector<uint8_t> config;
	std::vector<ClipPerson> people;
	std::map<uint8_t, BlobData> faces;
	int own = -1;
	/** Until when each player counts as talking, and the bits told last. */
	std::array<uint64_t, 32> talk_until{};
	uint32_t talking = 0;
	std::map<uint8_t, bool> cams;

	void Talk(uint64_t now)
	{
		uint32_t bits = 0;
		for(size_t i = 0; i < talk_until.size(); i++)
			bits |= talk_until[i] > now ? 1u << i : 0u;
		if(bits == talking)
			return;
		talking = bits;
		pieces.Talk(bits, now);
	}

	void TellAll(uint64_t now)
	{
		if(!config.empty())
			pieces.Config(codec, width, height, config.data(), config.size(), now);
		pieces.People(people, now);
		for(const auto &f : faces)
		{
			if(f.second)
				pieces.Face(f.first, f.second->data(), f.second->size(), now);
		}
		talking = 0;
	}
};

Store &S()
{
	static Store store;
	return store;
}

/** Written beside it and moved there: never half a file. */
bool WriteFile(const std::string &path, const std::function<bool(const std::function<bool(const void *, size_t)> &)> &write)
{
	const std::string part = path + ".part";
	std::FILE *f = std::fopen(part.c_str(), "wb");
	if(!f)
		return false;
	bool ok = write([f](const void *data, size_t size) { return !size || std::fwrite(data, 1, size, f) == size; });
	ok = std::fclose(f) == 0 && ok;
	if(ok)
		ok = std::rename(part.c_str(), path.c_str()) == 0;
	if(!ok)
		std::remove(part.c_str());
	return ok;
}

bool ReadFile(const char *path, std::vector<uint8_t> &out)
{
	std::FILE *f = path ? std::fopen(path, "rb") : nullptr;
	if(!f)
		return false;
	std::fseek(f, 0, SEEK_END);
	const long size = std::ftell(f);
	std::fseek(f, 0, SEEK_SET);
	bool ok = size > 0;
	if(ok)
	{
		out.resize(static_cast<size_t>(size));
		ok = std::fread(out.data(), 1, out.size(), f) == out.size();
	}
	std::fclose(f);
	return ok;
}

} // namespace

namespace ctclip {

void VideoConfig(int codec, int width, int height, const uint8_t *data, size_t size)
{
	if(!data || !size)
		return;
	Store &s = S();
	std::lock_guard<std::mutex> lock(s.mutex);
	// The parameter sets say which codec they are (the host's smaller picture is H.264 whatever the console's is)
	s.codec = CodecOfConfig(data, size, static_cast<VideoCodec>(codec));
	s.width = static_cast<uint16_t>(std::clamp(width, 0, 65535));
	s.height = static_cast<uint16_t>(std::clamp(height, 0, 65535));
	s.config.assign(data, data + size);
	s.pieces.Config(s.codec, s.width, s.height, data, size, NowMs());
}

void Video(const uint8_t *data, size_t size, bool key)
{
	Store &s = S();
	if(!s.pieces.On())
		return;
	const uint64_t now = NowMs();
	std::lock_guard<std::mutex> lock(s.mutex);
	s.pieces.Video(s.codec, key, data, size, now);
	s.Talk(now);
}

void VideoGone()
{
	Store &s = S();
	std::lock_guard<std::mutex> lock(s.mutex);
	s.config.clear();
}

void Sound(int part, int slot, const int16_t *pcm, size_t frames, int channels, int rate)
{
	Store &s = S();
	if(!pcm || !frames || channels < 1 || rate <= 0 || !s.pieces.On())
		return;
	const uint64_t now = NowMs();
	if(part == CT_LIVE_GAME)
	{
		s.pieces.Audio(kClipGame, pcm, frames, static_cast<uint32_t>(channels), static_cast<uint32_t>(rate), now);
		return;
	}
	std::lock_guard<std::mutex> lock(s.mutex);
	if(part == CT_LIVE_MIC)
		slot = s.own;
	else if(part != CT_LIVE_VOICE)
		return;
	if(slot < 0 || slot >= static_cast<int>(s.talk_until.size()))
		return;
	s.pieces.Audio(static_cast<uint8_t>(kClipVoice + slot), pcm, frames, static_cast<uint32_t>(channels), static_cast<uint32_t>(rate), now);
	double sum = 0;
	const size_t n = frames * static_cast<size_t>(channels);
	for(size_t i = 0; i < n; i++)
		sum += static_cast<double>(pcm[i]) * pcm[i];
	if(std::sqrt(sum / static_cast<double>(n)) >= kTalkRms)
		s.talk_until[static_cast<size_t>(slot)] = now + kTalkHoldMs;
	s.Talk(now);
}

void People(const std::vector<Who> &people, const std::function<BlobData(const BlobRef &)> &face)
{
	// Outside the lock: it asks the session
	std::map<uint8_t, BlobData> faces;
	for(const Who &w : people)
	{
		if(w.avatar.Valid())
			faces[w.person.slot] = face(w.avatar);
	}
	const uint64_t now = NowMs();
	Store &s = S();
	std::lock_guard<std::mutex> lock(s.mutex);
	s.people.clear();
	s.own = -1;
	for(const Who &w : people)
	{
		s.people.push_back(w.person);
		if(w.person.self)
			s.own = w.person.slot;
		// Their webcam went off: from here on their own picture stands there
		bool &cam = s.cams[w.person.slot];
		if(cam && !w.camera)
		{
			cam = false;
			s.pieces.Cam(w.person.slot, nullptr, 0, now);
		}
	}
	s.pieces.People(s.people, now);
	for(const auto &f : faces)
	{
		BlobData &kept = s.faces[f.first];
		if(!f.second || f.second == kept)
			continue;
		kept = f.second;
		s.pieces.Face(f.first, kept->data(), kept->size(), now);
	}
	for(auto it = s.faces.begin(); it != s.faces.end();)
	{
		if(faces.count(it->first))
		{
			++it;
			continue;
		}
		s.pieces.Face(it->first, nullptr, 0, now);
		it = s.faces.erase(it);
	}
}

void PeopleGone()
{
	Store &s = S();
	std::lock_guard<std::mutex> lock(s.mutex);
	s.people.clear();
	s.faces.clear();
	s.cams.clear();
	s.own = -1;
}

void Cam(int slot, const uint8_t *jpeg, size_t size)
{
	Store &s = S();
	if(slot < 0 || slot >= static_cast<int>(s.talk_until.size()) || !s.pieces.On())
		return;
	std::lock_guard<std::mutex> lock(s.mutex);
	s.cams[static_cast<uint8_t>(slot)] = jpeg && size;
	s.pieces.Cam(static_cast<uint8_t>(slot), jpeg, size, NowMs());
}

void OwnCam(const uint8_t *jpeg, size_t size)
{
	int own;
	{
		Store &s = S();
		std::lock_guard<std::mutex> lock(s.mutex);
		own = s.own;
	}
	Cam(own, jpeg, size);
}

std::string NewsJson(const ClipNews &news)
{
	return "{\"clip\":{\"slot\":" + std::to_string(news.slot) + ",\"seconds\":" + std::to_string(news.seconds) + "}}";
}

} // namespace ctclip

// ------------------------------------------------------------------ ctclip.h

struct ct_clip_video
{
	std::vector<int16_t> sound;
	uint32_t width = 0, height = 0;
	Mp4Writer file;
};

extern "C" {

void ct_clip_set_on(int on)
{
	Store &s = S();
	std::lock_guard<std::mutex> lock(s.mutex);
	if(s.pieces.On() == (on != 0))
		return;
	s.pieces.SetOn(on != 0);
	if(on)
		s.TellAll(NowMs());
}

int ct_clip_on(void)
{
	return S().pieces.On() ? 1 : 0;
}

void ct_clip_alone(const char *name, const uint8_t *picture, size_t size)
{
	if(!name)
	{
		ctclip::PeopleGone();
		return;
	}
	ctclip::Who me;
	me.person.name = name;
	me.person.self = true;
	BlobData data;
	if(picture && size)
	{
		data = std::make_shared<std::vector<uint8_t>>(picture, picture + size);
		me.avatar.size = 1; // there is one; its name does not matter here
	}
	ctclip::People({me}, [&data](const BlobRef &) { return data; });
}

int ct_clip_save(const char *path, const char *game, int64_t made_ms)
{
	if(!path || !*path)
		return -1;
	const std::shared_ptr<Clip> clip = S().pieces.Take(game ? game : "", static_cast<uint64_t>(std::max<int64_t>(made_ms, 0)), NowMs());
	if(!clip || clip->Length() < 1000)
		return 0;
	if(!WriteFile(path, [&clip](const std::function<bool(const void *, size_t)> &out) { return clip->Write(out); }))
		return -1;
	return static_cast<int>((clip->Length() + 500) / 1000);
}

ct_clip_video *ct_clip_video_new(const char *path, uint32_t from_ms, uint32_t to_ms, int voices, int width, int height)
{
	std::vector<uint8_t> data;
	Clip clip;
	if(width <= 0 || height <= 0 || !ReadFile(path, data) || !Clip::Read(data.data(), data.size(), clip, nullptr))
		return nullptr;
	from_ms = std::max(from_ms, clip.start_ms);
	to_ms = std::min(to_ms, clip.end_ms);
	if(to_ms <= from_ms)
		return nullptr;
	auto *v = new ct_clip_video;
	ClipSound sound;
	sound.voices = voices != 0;
	v->sound = MixClip(clip, from_ms, to_ms, sound);
	v->width = static_cast<uint32_t>(width);
	v->height = static_cast<uint32_t>(height);
	v->file.SetVideo(v->width, v->height, {}, {});
	return v;
}

int ct_clip_video_picture(ct_clip_video *v, const uint8_t *annexb, size_t size, int64_t time_us, int key)
{
	return v && annexb && size && v->file.AddVideo(annexb, size, time_us, time_us, key != 0) ? 1 : 0;
}

size_t ct_clip_video_sound(ct_clip_video *v, size_t at, int16_t *out, size_t frames)
{
	if(!v)
		return 0;
	const size_t all = v->sound.size() / 2;
	if(!out && !frames)
		return all;
	if(!out || at >= all)
		return 0;
	const size_t n = std::min(frames, all - at);
	std::memcpy(out, v->sound.data() + at * 2, n * 2 * sizeof(int16_t));
	return n;
}

void ct_clip_video_aac_config(ct_clip_video *v, const uint8_t *config, size_t size, int priming)
{
	if(v && config && size)
		v->file.SetAudio(kClipRate, 2, std::vector<uint8_t>(config, config + size), static_cast<uint32_t>(std::max(priming, 0)));
}

void ct_clip_video_aac(ct_clip_video *v, const uint8_t *data, size_t size)
{
	if(v && data && size)
		v->file.AddAudio(data, size);
}

int ct_clip_video_finish(ct_clip_video *v, const char *path, int64_t end_us)
{
	if(!v || !path || !*path)
		return 0;
	const std::vector<uint8_t> mp4 = v->file.Finish(end_us);
	if(mp4.empty())
		return 0;
	return WriteFile(path, [&mp4](const std::function<bool(const void *, size_t)> &out) { return out(mp4.data(), mp4.size()); }) ? 1 : 0;
}

void ct_clip_video_free(ct_clip_video *v)
{
	delete v;
}

} // extern "C"
