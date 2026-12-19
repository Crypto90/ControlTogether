// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Writes with coplay's own code (coplay/src/clip.cpp) what the page has in JavaScript (web/js/clip/core.js,
// mp4.js), as JSON: a small clip's file, its sound, an MP4, and where everything goes in each format and layout.
// test/web/clip.test.mjs expects the same from the page. Made again after a change to either side, with coplay built:
//
//   c++ -std=c++17 -Icoplay/include test/web/clip-vectors.cpp build/coplay/libcoplay.a \
//     -L/opt/homebrew/opt/openssl@3/lib -lcrypto -o /tmp/clip-vectors
//   /tmp/clip-vectors > test/web/clip-vectors.json
//
// (See emote-vectors.cpp for macOS.) Not part of the build: the JSON it writes is in the repository.

#include <coplay/clip.h>

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

using namespace coplay;

static std::string Hex(const std::vector<uint8_t> &b)
{
	std::string out;
	char buf[3];
	for(uint8_t c : b)
	{
		std::snprintf(buf, sizeof(buf), "%02x", c);
		out += buf;
	}
	return out;
}

static std::vector<uint8_t> Picture(bool key, uint8_t mark, size_t size)
{
	std::vector<uint8_t> out;
	if(key)
		out = { 0, 0, 0, 1, 0x67, 0x64, 0, 0x28, 0xac, 0, 0, 0, 1, 0x68, 0xee, 0x3c, 0x80 };
	out.insert(out.end(), { 0, 0, 0, 1, static_cast<uint8_t>(key ? 0x65 : 0x41), mark });
	for(size_t i = 0; i < size; i++)
		out.push_back(static_cast<uint8_t>(mark * 7 + i * 13) | 2);
	return out;
}

static std::string Rect(const ClipRect &r)
{
	char buf[120];
	std::snprintf(buf, sizeof(buf), "[%.3f, %.3f, %.4f, %.4f]", r.x, r.y, r.w, r.h);
	return buf;
}

int main()
{
	ClipBuffer::Limits limits;
	limits.seconds = 2;
	ClipBuffer buffer(limits);
	buffer.SetOn(true);
	std::vector<ClipPerson> people(3);
	people[0].slot = 1;
	people[0].name = "Nova";
	people[1].slot = 0;
	people[1].name = "J\xc3\xb6rg";
	people[1].self = true;
	people[2].slot = 2;
	people[2].name = "Leo";
	people[2].left_out = true;
	std::string feed = "[";
	const auto said = [&feed](const std::string &line) { feed += (feed.size() > 1 ? ",\n    " : "\n    ") + line; };
	char buf[4000];
	buffer.People(people, 1000);
	said("[\"people\", 1000]");
	const std::vector<uint8_t> face = { 1, 2, 3 }, jpeg = { 0xff, 0xd8, 9 }, config = { 0, 0, 0, 1, 0x67, 1, 0, 0, 0, 1, 0x68, 2 };
	buffer.Face(1, face.data(), face.size(), 1000);
	said("[\"face\", 1000, 1, \"010203\"]");
	buffer.Config(VideoCodec::H264, 0, 0, config.data(), config.size(), 1000);
	said("[\"config\", 1000, \"" + Hex(config) + "\"]");
	int n = 0;
	for(uint32_t ms = 1000; ms < 5000; ms += 50, n++)
	{
		const auto picture = Picture(n % 25 == 0, static_cast<uint8_t>(n), 4 + static_cast<size_t>(n % 5));
		buffer.Video(VideoCodec::H264, n % 25 == 0, picture.data(), picture.size(), ms);
		std::snprintf(buf, sizeof(buf), "[\"video\", %u, %s, \"%s\"]", ms, n % 25 == 0 ? "true" : "false", Hex(picture).c_str());
		said(buf);
		if(n % 10 == 0)
		{
			std::vector<uint8_t> cam = jpeg;
			cam.push_back(static_cast<uint8_t>(n));
			buffer.Cam(static_cast<uint8_t>(1 + n % 20 / 10), cam.data(), cam.size(), ms);
			buffer.Talk(static_cast<uint32_t>(n % 20 ? 2 : 0), ms);
			std::snprintf(buf, sizeof(buf), "[\"cam\", %u, %d, \"%s\"],\n    [\"talk\", %u, %d]", ms, 1 + n % 20 / 10, Hex(cam).c_str(), ms, n % 20 ? 2 : 0);
			said(buf);
		}
		// Sound in steps of 1/32, which a float holds exactly; a gap, and a loud part
		if(ms < 3000 || ms > 3400)
		{
			const int16_t value = static_cast<int16_t>(1024 * (n % 30));
			const std::vector<int16_t> game(4800, value), voice(2400, static_cast<int16_t>(-512 * (n % 7)));
			buffer.Audio(kClipGame, game.data(), 2400, 2, 48000, ms + static_cast<uint32_t>(n % 3));
			buffer.Audio(static_cast<uint8_t>(kClipVoice + 1 + n % 2), voice.data(), 2400, 1, 48000, ms + static_cast<uint32_t>(n % 3));
			std::snprintf(buf, sizeof(buf), "[\"game\", %u, %d],\n    [\"voice\", %u, %d, %d]", ms + n % 3, value, ms + n % 3, 1 + n % 2, voice[0]);
			said(buf);
		}
	}
	const auto clip = buffer.Take("Hollow Crown", 1790000000123ull, 5000);
	std::vector<uint8_t> file;
	clip->Write([&file](const void *data, size_t size) {
		const uint8_t *p = static_cast<const uint8_t *>(data);
		file.insert(file.end(), p, p + size);
		return true;
	});
	// The file is large with its samples: a checksum of all of it (FNV-1a), and its beginning
	uint32_t sum = 2166136261u;
	for(uint8_t c : file)
		sum = (sum ^ c) * 16777619u;
	std::printf("{\n  \"feed\": %s\n  ],\n", feed.c_str());
	std::printf("  \"clip\": { \"start\": %u, \"end\": %u, \"pieces\": %zu, \"size\": %zu, \"fnv\": %u, \"head\": \"%s\" },\n", clip->start_ms, clip->end_ms,
		clip->pieces.size(), file.size(), sum, Hex(std::vector<uint8_t>(file.begin(), file.begin() + 200)).c_str());
	std::printf("  \"sound\": [");
	for(int which = 0; which < 3; which++)
	{
		ClipSound sound;
		sound.voices = which != 1;
		sound.game = which != 2;
		const auto mix = MixClip(*clip, clip->start_ms, clip->end_ms, sound);
		uint32_t s = 2166136261u;
		for(int16_t v : mix)
			s = (s ^ static_cast<uint16_t>(v)) * 16777619u;
		std::printf("%s{ \"game\": %s, \"voices\": %s, \"samples\": %zu, \"fnv\": %u, \"some\": [", which ? ", " : "", sound.game ? "true" : "false", sound.voices ? "true" : "false", mix.size(), s);
		for(size_t i = 0; i < mix.size(); i += 9601)
			std::printf("%s%d", i ? ", " : "", mix[i]);
		std::printf("] }");
	}
	std::printf("],\n");

	Mp4Writer writer;
	writer.SetVideo(1080, 1920, {}, {});
	writer.SetAudio(48000, 2, { 0x11, 0x90 }, 1024);
	for(int i = 0; i < 40; i++)
	{
		const int64_t us = i * 1000000ll / 30 + (i > 20 ? 700000 : 0);
		const auto picture = Picture(i % 20 == 0, static_cast<uint8_t>(i), 5 + static_cast<size_t>(i % 4));
		writer.AddVideo(picture.data(), picture.size(), us + (i % 3 == 1 ? 33333 : 0), us, i % 20 == 0);
	}
	for(int i = 0; i < 97; i++)
	{
		const std::vector<uint8_t> frame(3 + static_cast<size_t>(i % 4), static_cast<uint8_t>(i + 1));
		writer.AddAudio(frame.data(), frame.size());
	}
	std::printf("  \"mp4\": \"%s\",\n", Hex(writer.Finish(2100000)).c_str());

	std::printf("  \"layouts\": [");
	bool first = true;
	const std::vector<std::pair<uint32_t, uint32_t>> games = { { 1920, 1080 }, { 1280, 800 }, { 3440, 1440 }, { 1440, 1080 }, { 0, 0 } };
	for(int n_cams : { 0, 1, 2, 3, 4, 5, 7, 9, 12, 16 })
	{
		for(int format = 0; format < 2; format++)
		{
			for(int layout = 0; layout < 3; layout++)
			{
				const auto game = games[static_cast<size_t>((n_cams + layout) % 5)];
				ClipChoice choice;
				choice.format = static_cast<ClipFormat>(format);
				choice.layout = static_cast<ClipLayout>(layout);
				choice.cams = n_cams != 9;
				choice.names = n_cams % 5 != 4;
				choice.focus = static_cast<float>(n_cams % 5) / 4;
				std::vector<uint8_t> cams, all;
				for(int i = 0; i < n_cams; i++)
					cams.push_back(static_cast<uint8_t>(i));
				for(int i = 0; i < std::max(n_cams, 2); i++)
					all.push_back(static_cast<uint8_t>(i));
				const ClipScene s = LayOutClip(choice, game.first, game.second, cams, all);
				std::printf("%s\n    { \"choice\": { \"format\": %d, \"layout\": %d, \"cams\": %s, \"names\": %s, \"focus\": %.2f }, \"game\": [%u, %u], \"slots\": %d, \"people\": %zu,\n"
					"      \"size\": [%u, %u], \"at\": %s, \"part\": %s, \"backdrop\": %s, \"names\": %s, \"mark\": %s, \"tiles\": [",
					first ? "" : ",", format, layout, choice.cams ? "true" : "false", choice.names ? "true" : "false", choice.focus, game.first, game.second, n_cams, all.size(),
					s.width, s.height, Rect(s.game).c_str(), Rect(s.game_part).c_str(), s.backdrop ? "true" : "false", Rect(s.names).c_str(), Rect(s.mark).c_str());
				first = false;
				for(size_t i = 0; i < s.tiles.size(); i++)
					std::printf("%s[%d, %s, %.0f, %.0f]", i ? ", " : "", s.tiles[i].slot, Rect(s.tiles[i].at).c_str(), s.tiles[i].radius, s.tiles[i].text);
				std::printf("] }");
			}
		}
	}
	std::printf("\n  ]\n}\n");
	return 0;
}
