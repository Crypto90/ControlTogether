// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <coplay/bytes.h>
#include <coplay/clip.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

namespace coplay {

static const char kClipMagic[8] = { 'C', 'T', 'C', 'L', 'I', 'P', '1', '\n' };
/** No piece of a clip is larger: a key frame of 4K at a high bit rate is a few MB. */
static const uint32_t kMaxClipPiece = 64 * 1024 * 1024;

static std::shared_ptr<const std::vector<uint8_t>> Kept(const uint8_t *data, size_t size)
{
	return std::make_shared<const std::vector<uint8_t>>(data, data + size);
}

static size_t SizeOf(const ClipPiece &p)
{
	return p.data ? p.data->size() : 0;
}

std::vector<uint8_t> WriteClipPeople(const std::vector<ClipPerson> &people)
{
	std::vector<uint8_t> out;
	ByteWriter w(out);
	w.U8(static_cast<uint8_t>(std::min<size_t>(people.size(), 255)));
	for(size_t i = 0; i < people.size() && i < 255; i++)
	{
		w.U8(people[i].slot);
		w.U8(static_cast<uint8_t>((people[i].self ? 1 : 0) | (people[i].left_out ? 2 : 0)));
		w.Str8(people[i].name);
	}
	return out;
}

bool ReadClipPeople(const uint8_t *data, size_t size, std::vector<ClipPerson> &people)
{
	people.clear();
	ByteReader r(data, size);
	const uint8_t count = r.U8();
	for(uint8_t i = 0; i < count && r.ok(); i++)
	{
		ClipPerson p;
		p.slot = r.U8();
		const uint8_t flags = r.U8();
		p.self = (flags & 1) != 0;
		p.left_out = (flags & 2) != 0;
		p.name = r.Str8();
		people.push_back(std::move(p));
	}
	return r.ok();
}

// ------------------------------------------------------------------ a clip

std::vector<ClipPerson> Clip::People() const
{
	// The last word about each slot; whoever asked to be left out at any moment of the clip is
	std::map<uint8_t, ClipPerson> all;
	for(const ClipPiece &p : pieces)
	{
		std::vector<ClipPerson> list;
		if(p.kind != ClipPieceKind::People || !p.data || p.ms > end_ms || !ReadClipPeople(p.data->data(), p.data->size(), list))
			continue;
		for(ClipPerson &person : list)
		{
			const auto was = all.find(person.slot);
			if(was != all.end() && was->second.left_out)
				person.left_out = true;
			all[person.slot] = person;
		}
	}
	std::vector<ClipPerson> out;
	for(auto &entry : all)
		out.push_back(std::move(entry.second));
	// Oneself first, then as they sit in the room
	std::stable_sort(out.begin(), out.end(), [](const ClipPerson &a, const ClipPerson &b) { return a.self && !b.self; });
	return out;
}

std::vector<uint8_t> Clip::Cams() const
{
	std::set<uint8_t> seen;
	for(const ClipPiece &p : pieces)
	{
		if(p.kind == ClipPieceKind::Cam && SizeOf(p) && p.ms <= end_ms)
			seen.insert(p.track);
	}
	std::vector<uint8_t> out;
	for(const ClipPerson &person : People())
	{
		if(!person.left_out && seen.count(person.slot))
			out.push_back(person.slot);
	}
	return out;
}

bool Clip::Write(const std::function<bool(const void *, size_t)> &out) const
{
	std::vector<uint8_t> head;
	ByteWriter w(head);
	w.Bytes(reinterpret_cast<const uint8_t *>(kClipMagic), sizeof(kClipMagic));
	w.Str16(game);
	w.U64(made_ms);
	w.U32(start_ms);
	w.U32(end_ms);
	w.U32(static_cast<uint32_t>(pieces.size()));
	if(!out(head.data(), head.size()))
		return false;
	for(const ClipPiece &p : pieces)
	{
		std::vector<uint8_t> line;
		ByteWriter l(line);
		l.U8(static_cast<uint8_t>(p.kind));
		l.U8(p.track);
		l.U8(p.flags);
		l.U16(p.width);
		l.U16(p.height);
		l.U32(static_cast<uint32_t>(p.ms));
		l.U32(static_cast<uint32_t>(SizeOf(p)));
		if(!out(line.data(), line.size()) || (SizeOf(p) && !out(p.data->data(), p.data->size())))
			return false;
	}
	return true;
}

bool Clip::Read(const uint8_t *data, size_t size, Clip &clip, std::string *error)
{
	const auto fail = [error](const char *why) {
		if(error)
			*error = why;
		return false;
	};
	clip = Clip();
	if(size < sizeof(kClipMagic) || std::memcmp(data, kClipMagic, sizeof(kClipMagic)) != 0)
		return fail("this is no clip");
	ByteReader r(data + sizeof(kClipMagic), size - sizeof(kClipMagic));
	clip.game = r.Str16();
	clip.made_ms = r.U64();
	clip.start_ms = r.U32();
	clip.end_ms = r.U32();
	const uint32_t count = r.U32();
	for(uint32_t i = 0; i < count; i++)
	{
		ClipPiece p;
		const uint8_t kind = r.U8();
		p.kind = static_cast<ClipPieceKind>(kind);
		p.track = r.U8();
		p.flags = r.U8();
		p.width = r.U16();
		p.height = r.U16();
		p.ms = r.U32();
		const uint32_t bytes = r.U32();
		if(!r.ok() || bytes > kMaxClipPiece || bytes > r.remaining())
			return fail("the clip's file is cut off");
		std::vector<uint8_t> body(bytes);
		if(bytes && !r.Bytes(body.data(), bytes))
			return fail("the clip's file is cut off");
		p.data = std::make_shared<const std::vector<uint8_t>>(std::move(body));
		// A kind this version does not know is left out
		if(kind >= static_cast<uint8_t>(ClipPieceKind::Config) && kind <= static_cast<uint8_t>(ClipPieceKind::Face))
			clip.pieces.push_back(std::move(p));
	}
	if(!r.ok() || clip.end_ms <= clip.start_ms)
		return fail("the clip's file is cut off");
	return true;
}

// ------------------------------------------------------------------ the buffer

void ClipBuffer::SetOn(bool value)
{
	std::lock_guard<std::mutex> lock(mutex);
	if(on == value)
		return;
	on = value;
	stretches.clear();
	others.clear();
	other_bytes = 0;
	cams.clear();
	config = people = talk = ClipPiece();
	faces.clear();
}

bool ClipBuffer::On() const
{
	std::lock_guard<std::mutex> lock(mutex);
	return on;
}

void ClipBuffer::Clear()
{
	std::lock_guard<std::mutex> lock(mutex);
	stretches.clear();
	others.clear();
	other_bytes = 0;
	cams.clear();
}

void ClipBuffer::Config(VideoCodec codec, uint16_t width, uint16_t height, const uint8_t *data, size_t size, uint64_t now_ms)
{
	if(!data || !size)
		return;
	ClipPiece p;
	p.kind = ClipPieceKind::Config;
	p.track = static_cast<uint8_t>(codec);
	p.width = width;
	p.height = height;
	p.ms = now_ms;
	p.data = Kept(data, size);
	std::lock_guard<std::mutex> lock(mutex);
	if(!on)
		return;
	// Another picture from here on: what was is of no use for what comes, and a clip has one size
	if(config.data && (config.track != p.track || config.width != p.width || config.height != p.height))
		stretches.clear();
	config = std::move(p);
}

void ClipBuffer::Video(VideoCodec codec, bool key, const uint8_t *data, size_t size, uint64_t now_ms)
{
	if(!data || !size)
		return;
	ClipPiece p;
	p.kind = ClipPieceKind::Video;
	p.track = static_cast<uint8_t>(codec);
	p.flags = key ? kClipKey : 0;
	p.ms = now_ms;
	{
		// Not copied while it is off, and nothing can be shown before the first whole picture
		std::lock_guard<std::mutex> lock(mutex);
		if(!on || (!key && stretches.empty()))
			return;
	}
	p.data = Kept(data, size);
	std::lock_guard<std::mutex> lock(mutex);
	if(!on || (!key && stretches.empty()))
		return;
	if(key)
	{
		if(!stretches.empty() && !stretches.back().pictures.empty() && stretches.back().pictures.back().track != p.track)
			stretches.clear();
		Stretch s;
		s.config = config;
		stretches.push_back(std::move(s));
	}
	stretches.back().bytes += size;
	stretches.back().pictures.push_back(std::move(p));
	Trim(now_ms);
}

void ClipBuffer::Audio(uint8_t track, const int16_t *samples, size_t frames, uint32_t channels, uint32_t rate, uint64_t now_ms)
{
	if(!samples || !frames || channels < 1 || channels > 2 || rate < 8000 || rate > 192000)
		return;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(!on)
			return;
	}
	const size_t out_frames = rate == kClipRate ? frames : static_cast<size_t>(static_cast<uint64_t>(frames) * kClipRate / rate);
	std::vector<uint8_t> bytes(out_frames * channels * 2);
	for(size_t i = 0; i < out_frames; i++)
	{
		const double at = rate == kClipRate ? static_cast<double>(i) : static_cast<double>(i) * rate / kClipRate;
		const size_t a = std::min(static_cast<size_t>(at), frames - 1);
		const size_t b = std::min(a + 1, frames - 1);
		const double part = at - static_cast<double>(a);
		for(uint32_t c = 0; c < channels; c++)
		{
			const double v = samples[a * channels + c] + (samples[b * channels + c] - samples[a * channels + c]) * part;
			const int16_t s = static_cast<int16_t>(std::lround(v));
			bytes[(i * channels + c) * 2] = static_cast<uint8_t>(s & 0xff);
			bytes[(i * channels + c) * 2 + 1] = static_cast<uint8_t>((s >> 8) & 0xff);
		}
	}
	ClipPiece p;
	p.kind = ClipPieceKind::Audio;
	p.track = track;
	p.width = static_cast<uint16_t>(channels);
	p.ms = now_ms;
	p.data = std::make_shared<const std::vector<uint8_t>>(std::move(bytes));
	std::lock_guard<std::mutex> lock(mutex);
	if(!on)
		return;
	other_bytes += SizeOf(p);
	others.push_back(std::move(p));
	Trim(now_ms);
}

void ClipBuffer::Cam(uint8_t slot, const uint8_t *jpeg, size_t size, uint64_t now_ms)
{
	ClipPiece p;
	p.kind = ClipPieceKind::Cam;
	p.track = slot;
	p.ms = now_ms;
	p.data = jpeg && size ? Kept(jpeg, size) : std::make_shared<const std::vector<uint8_t>>();
	std::lock_guard<std::mutex> lock(mutex);
	if(!on)
		return;
	other_bytes += SizeOf(p);
	others.push_back(std::move(p));
	Trim(now_ms);
}

void ClipBuffer::People(const std::vector<ClipPerson> &list, uint64_t now_ms)
{
	ClipPiece p;
	p.kind = ClipPieceKind::People;
	p.ms = now_ms;
	p.data = std::make_shared<const std::vector<uint8_t>>(WriteClipPeople(list));
	std::lock_guard<std::mutex> lock(mutex);
	if(!on)
		return;
	if(people.data)
	{
		const ClipPiece *last = &people;
		for(const ClipPiece &o : others)
		{
			if(o.kind == ClipPieceKind::People)
				last = &o;
		}
		if(*last->data == *p.data)
			return;
		others.push_back(std::move(p));
	}
	else
		people = std::move(p);
}

void ClipBuffer::Talk(uint32_t slots, uint64_t now_ms)
{
	ClipPiece p;
	p.kind = ClipPieceKind::Talk;
	p.ms = now_ms;
	std::vector<uint8_t> body;
	ByteWriter w(body);
	w.U32(slots);
	p.data = std::make_shared<const std::vector<uint8_t>>(std::move(body));
	std::lock_guard<std::mutex> lock(mutex);
	if(!on)
		return;
	others.push_back(std::move(p));
}

void ClipBuffer::Face(uint8_t slot, const uint8_t *picture, size_t size, uint64_t now_ms)
{
	ClipPiece p;
	p.kind = ClipPieceKind::Face;
	p.track = slot;
	p.ms = now_ms;
	std::lock_guard<std::mutex> lock(mutex);
	if(!on)
		return;
	if(!picture || !size)
	{
		faces.erase(slot);
		return;
	}
	p.data = Kept(picture, size);
	faces[slot] = std::move(p);
}

void ClipBuffer::Trim(uint64_t now_ms)
{
	const uint64_t from = now_ms > limits.seconds * 1000ull ? now_ms - limits.seconds * 1000ull : 0;
	// The first stretch goes once the second one reaches back far enough on its own
	while(stretches.size() > 1 && stretches[1].pictures.front().ms <= from)
		stretches.pop_front();
	size_t bytes = other_bytes;
	for(const Stretch &s : stretches)
		bytes += s.bytes;
	while(bytes > limits.max_bytes && !stretches.empty())
	{
		// Too much of it: the oldest goes, and if it is the only one, the pictures begin again at the next key frame
		bytes -= stretches.front().bytes;
		stretches.pop_front();
	}
	while(!others.empty() && others.front().ms < from)
	{
		ClipPiece &o = others.front();
		other_bytes -= SizeOf(o);
		// What still holds when the clip begins
		if(o.kind == ClipPieceKind::People)
			people = std::move(o);
		else if(o.kind == ClipPieceKind::Talk)
			talk = std::move(o);
		else if(o.kind == ClipPieceKind::Cam)
			cams[o.track] = std::move(o);
		others.pop_front();
	}
}

uint32_t ClipBuffer::Ready(uint64_t now_ms) const
{
	std::lock_guard<std::mutex> lock(mutex);
	if(stretches.empty())
		return 0;
	const uint64_t first = stretches.front().pictures.front().ms;
	const uint64_t age = now_ms > first ? now_ms - first : 0;
	return static_cast<uint32_t>(std::min<uint64_t>(age, limits.seconds * 1000ull));
}

uint32_t ClipBuffer::KeyAge(uint64_t now_ms) const
{
	std::lock_guard<std::mutex> lock(mutex);
	if(stretches.empty())
		return 0;
	const uint64_t last = stretches.back().pictures.front().ms;
	return static_cast<uint32_t>(now_ms > last ? now_ms - last : 0);
}

size_t ClipBuffer::Bytes() const
{
	std::lock_guard<std::mutex> lock(mutex);
	size_t bytes = other_bytes;
	for(const Stretch &s : stretches)
		bytes += s.bytes;
	return bytes;
}

std::shared_ptr<Clip> ClipBuffer::Take(const std::string &game, uint64_t made_ms, uint64_t now_ms) const
{
	std::lock_guard<std::mutex> lock(mutex);
	if(stretches.empty())
		return nullptr;
	auto clip = std::make_shared<Clip>();
	clip->game = game;
	clip->made_ms = made_ms;
	const uint64_t zero = stretches.front().pictures.front().ms;
	const uint64_t wanted = now_ms > limits.seconds * 1000ull ? now_ms - limits.seconds * 1000ull : 0;
	const uint64_t start = std::max(zero, wanted);
	if(now_ms <= start)
		return nullptr;
	clip->start_ms = static_cast<uint32_t>(start - zero);
	clip->end_ms = static_cast<uint32_t>(now_ms - zero);
	const auto add = [&](const ClipPiece &p, uint64_t ms) {
		if(!p.data)
			return;
		ClipPiece copy = p;
		copy.ms = ms > zero ? ms - zero : 0;
		clip->pieces.push_back(std::move(copy));
	};
	for(const auto &face : faces)
		add(face.second, start);
	add(people, start);
	add(talk, start);
	for(const auto &cam : cams)
		add(cam.second, start);
	const std::vector<uint8_t> *told = nullptr;
	for(const Stretch &s : stretches)
	{
		// The parameter sets where they are new
		if(s.config.data && s.config.data.get() != told)
		{
			add(s.config, s.pictures.front().ms);
			told = s.config.data.get();
		}
		for(const ClipPiece &p : s.pictures)
		{
			if(p.ms <= now_ms)
				add(p, p.ms);
		}
	}
	for(const ClipPiece &p : others)
	{
		if(p.ms >= start && p.ms <= now_ms)
			add(p, p.ms);
		else if(p.ms < start && p.kind != ClipPieceKind::Audio)
			add(p, start);
	}
	std::stable_sort(clip->pieces.begin(), clip->pieces.end(), [](const ClipPiece &a, const ClipPiece &b) { return a.ms < b.ms; });
	return clip;
}

// ------------------------------------------------------------------ the sound

/** A track that is this far behind what came begins anew there: a pause, or the sound was away. */
static const int64_t kClipGapSamples = kClipRate / 10;
/** What came in a heap after a stall: more than this ahead of its time is left out. */
static const int64_t kClipHeapSamples = kClipRate * 4 / 10;

std::vector<int16_t> MixClip(const Clip &clip, uint32_t from_ms, uint32_t to_ms, const ClipSound &sound)
{
	if(to_ms <= from_ms)
		return {};
	const int64_t frames = static_cast<int64_t>(to_ms - from_ms) * kClipRate / 1000;
	std::vector<int32_t> sum(static_cast<size_t>(frames) * 2, 0);
	std::set<uint8_t> left_out;
	for(const ClipPerson &p : clip.People())
	{
		if(p.left_out)
			left_out.insert(p.slot);
	}
	std::map<uint8_t, int64_t> at;
	for(const ClipPiece &p : clip.pieces)
	{
		if(p.kind != ClipPieceKind::Audio || p.width < 1 || p.width > 2)
			continue;
		if(p.track == kClipGame ? !sound.game : (!sound.voices || p.track < kClipVoice || left_out.count(static_cast<uint8_t>(p.track - kClipVoice))))
			continue;
		const int64_t count = static_cast<int64_t>(SizeOf(p) / 2 / p.width);
		const int64_t came = (static_cast<int64_t>(p.ms) - static_cast<int64_t>(from_ms)) * static_cast<int64_t>(kClipRate) / 1000;
		auto pos = at.find(p.track);
		if(pos == at.end())
			pos = at.emplace(p.track, came).first;
		else if(came > pos->second + kClipGapSamples)
			pos->second = came;
		else if(pos->second > came + kClipHeapSamples)
			continue;
		const uint8_t *bytes = p.data->data();
		for(int64_t i = 0; i < count; i++)
		{
			const int64_t out = pos->second + i;
			if(out < 0 || out >= frames)
				continue;
			for(int c = 0; c < 2; c++)
			{
				const size_t in = static_cast<size_t>(i * p.width + (p.width == 2 ? c : 0)) * 2;
				sum[static_cast<size_t>(out) * 2 + c] += static_cast<int16_t>(bytes[in] | (bytes[in + 1] << 8));
			}
		}
		pos->second += count;
	}
	// Loud together is bent rather than cut: straight up to 80 %, then ever flatter
	std::vector<int16_t> out(sum.size());
	for(size_t i = 0; i < sum.size(); i++)
	{
		const double v = sum[i] / 32768.0;
		const double a = std::fabs(v);
		const double bent = a <= 0.8 ? a : 0.8 + 0.2 * std::tanh((a - 0.8) / 0.2);
		out[i] = static_cast<int16_t>(std::lround((v < 0 ? -bent : bent) * 32767.0));
	}
	return out;
}

// ------------------------------------------------------------------ the picture

/** The largest part of the game with the shape of `w` x `h`, `focus` of the way from one side to the other. */
static ClipRect PartFor(uint32_t game_width, uint32_t game_height, float w, float h, float focus)
{
	ClipRect part;
	part.w = part.h = 1;
	if(!game_width || !game_height || w <= 0 || h <= 0)
		return part;
	const float have = static_cast<float>(game_width) / static_cast<float>(game_height);
	const float want = w / h;
	focus = std::min(1.0f, std::max(0.0f, focus));
	if(want < have)
	{
		part.w = want / have;
		part.x = (1 - part.w) * focus;
	}
	else
	{
		part.h = have / want;
		part.y = (1 - part.h) / 2;
	}
	return part;
}

/** Tiles in rows that fill `at`: one wide, two beside each other, three and four as two rows, and so on. */
static std::vector<ClipTile> Grid(const std::vector<uint8_t> &slots, const ClipRect &at, float gap, float radius, float text, size_t most)
{
	std::vector<ClipTile> out;
	const size_t n = std::min(slots.size(), most);
	if(!n)
		return out;
	const size_t columns = n <= 1 ? 1 : n <= 4 ? 2 : n <= 9 ? 3 : 4;
	const size_t rows = (n + columns - 1) / columns;
	const float h = (at.h - gap * static_cast<float>(rows - 1)) / static_cast<float>(rows);
	for(size_t i = 0; i < n; i++)
	{
		const size_t row = i / columns;
		// The last row's tiles share its whole width
		const size_t in_row = row + 1 == rows ? n - row * columns : columns;
		const float w = (at.w - gap * static_cast<float>(in_row - 1)) / static_cast<float>(in_row);
		ClipTile t;
		t.slot = slots[i];
		t.at.x = at.x + static_cast<float>(i % columns) * (w + gap);
		t.at.y = at.y + static_cast<float>(row) * (h + gap);
		t.at.w = w;
		t.at.h = h;
		t.radius = radius;
		t.text = text;
		out.push_back(t);
	}
	return out;
}

ClipScene LayOutClip(const ClipChoice &choice, uint32_t game_width, uint32_t game_height,
	const std::vector<uint8_t> &all_cams, const std::vector<uint8_t> &people)
{
	ClipScene s;
	const std::vector<uint8_t> cams = choice.cams ? all_cams : std::vector<uint8_t>();
	const float have = game_width && game_height ? static_cast<float>(game_width) / static_cast<float>(game_height) : 16.0f / 9.0f;
	s.game_part.w = s.game_part.h = 1;
	if(choice.format == ClipFormat::Wide)
	{
		s.width = 1920;
		s.height = 1080;
		// All of the game, with bars where its shape is another
		s.game.w = std::min(1920.0f, 1080.0f * have);
		s.game.h = std::min(1080.0f, 1920.0f / have);
		s.game.x = (1920 - s.game.w) / 2;
		s.game.y = (1080 - s.game.h) / 2;
		// The webcams along the top from the right, at most two rows of six
		const size_t n = std::min<size_t>(cams.size(), 12);
		const size_t columns = std::min<size_t>(std::max<size_t>(n <= 6 ? n : (n + 1) / 2, 1), 6);
		const float w = columns <= 4 ? 307 : columns == 5 ? 260 : 228;
		const float h = w * 9 / 16;
		for(size_t i = 0; i < n; i++)
		{
			ClipTile t;
			t.slot = cams[i];
			const size_t row = i / columns;
			const size_t in_row = std::min(columns, n - row * columns);
			t.at.w = w;
			t.at.h = h;
			t.at.x = 1920 - 31 - static_cast<float>(in_row - i % columns) * (w + 19) + 19;
			t.at.y = 28 + static_cast<float>(row) * (h + 19);
			t.radius = 21;
			t.text = choice.names ? 26.0f : 0.0f;
			s.tiles.push_back(t);
		}
		if(choice.names && n == 0 && !people.empty())
		{
			s.names.x = 35;
			s.names.y = 32;
			s.names.w = 1850;
			s.names.h = 62;
		}
		s.mark.x = 35;
		s.mark.h = 50;
		s.mark.y = 1080 - 32 - s.mark.h;
		return s;
	}
	s.width = 1080;
	s.height = 1920;
	s.mark.x = 43;
	s.mark.h = 64;
	ClipLayout layout = choice.layout;
	// The friends: their webcams; where nobody has one on, their own pictures
	const std::vector<uint8_t> &friends = cams.empty() && choice.cams ? people : cams;
	if(layout == ClipLayout::Friends && friends.empty())
		layout = ClipLayout::Game;
	if(layout == ClipLayout::Friends)
	{
		// One or two below each other share less of the picture than a crowd
		const float top = friends.size() <= 2 ? 1280.0f : 1110.0f;
		s.game.w = 1080;
		s.game.h = top;
		s.game_part = PartFor(game_width, game_height, 1080, top, choice.focus);
		ClipRect at;
		at.y = top + 8;
		at.w = 1080;
		at.h = 1920 - at.y;
		s.tiles = Grid(friends, at, 8, 0, choice.names ? 36.0f : 0.0f, 12);
		s.mark.y = top - 34 - s.mark.h;
	}
	else if(layout == ClipLayout::Whole)
	{
		s.backdrop = true;
		s.game.w = 1080;
		s.game.h = std::min(1080.0f / have, 1920.0f);
		s.game.y = (1920 - s.game.h) / 2;
		// Half of the webcams above it, the others below
		const size_t n = std::min<size_t>(cams.size(), 8);
		const std::vector<uint8_t> above(cams.begin(), cams.begin() + static_cast<std::ptrdiff_t>((n + 1) / 2));
		const std::vector<uint8_t> below(cams.begin() + static_cast<std::ptrdiff_t>((n + 1) / 2), cams.begin() + static_cast<std::ptrdiff_t>(n));
		const float room = s.game.y - 150 - 34; // between the mark's line and the game
		const auto band = [&](const std::vector<uint8_t> &slots, bool on_top) {
			if(slots.empty() || room < 120)
				return;
			const float columns = slots.size() == 1 ? 1.0f : 2.0f;
			const float rows = std::ceil(static_cast<float>(slots.size()) / columns);
			const float w = std::min(480.0f, (room - 26 * (rows - 1)) / rows * 1.6f);
			const float h = w / 1.6f;
			for(size_t i = 0; i < slots.size(); i++)
			{
				const float row = std::floor(static_cast<float>(i) / columns);
				const float in_row = std::min(columns, static_cast<float>(slots.size()) - row * columns);
				const float left = (1080 - in_row * w - (in_row - 1) * 32) / 2;
				ClipTile t;
				t.slot = slots[i];
				t.at.w = w;
				t.at.h = h;
				t.at.x = left + (static_cast<float>(i) - row * columns) * (w + 32);
				t.at.y = on_top ? s.game.y - 34 - (rows - row) * h - (rows - 1 - row) * 26 : s.game.y + s.game.h + 34 + row * (h + 26);
				t.radius = 32;
				t.text = choice.names ? 34.0f : 0.0f;
				s.tiles.push_back(t);
			}
		};
		band(above, true);
		band(below, false);
		s.mark.y = 54;
	}
	else
	{
		s.game.w = 1080;
		s.game.h = 1920;
		s.game_part = PartFor(game_width, game_height, 1080, 1920, choice.focus);
		if(choice.names && !people.empty())
		{
			s.names.x = 43;
			s.names.y = 54;
			s.names.w = 994;
			s.names.h = 86;
		}
		s.mark.y = 1920 - 54 - s.mark.h;
	}
	return s;
}

// ------------------------------------------------------------------ the file

std::vector<std::pair<size_t, size_t>> NalUnits(const uint8_t *data, size_t size)
{
	std::vector<std::pair<size_t, size_t>> out;
	size_t begin = 0;
	bool open = false;
	for(size_t i = 0; i + 2 < size;)
	{
		if(data[i + 2] > 1)
			i += 3;
		else if(data[i] == 0 && data[i + 1] == 0 && data[i + 2] == 1)
		{
			if(open)
			{
				size_t end = i;
				while(end > begin && data[end - 1] == 0)
					end--;
				if(end > begin)
					out.emplace_back(begin, end - begin);
			}
			begin = i + 3;
			open = true;
			i += 3;
		}
		else
			i++;
	}
	if(open && size > begin)
	{
		size_t end = size;
		while(end > begin && data[end - 1] == 0)
			end--;
		if(end > begin)
			out.emplace_back(begin, end - begin);
	}
	return out;
}

void Mp4Writer::SetVideo(uint32_t w, uint32_t h, const std::vector<uint8_t> &new_sps, const std::vector<uint8_t> &new_pps)
{
	width = w;
	height = h;
	sps = new_sps;
	pps = new_pps;
}

void Mp4Writer::SetAudio(uint32_t new_rate, uint32_t new_channels, const std::vector<uint8_t> &config, uint32_t new_priming)
{
	rate = new_rate;
	channels = new_channels;
	audio_config = config;
	priming = new_priming;
}

/** The picture track's time scale. */
static const int64_t kMp4VideoScale = 90000;

bool Mp4Writer::AddVideo(const uint8_t *annexb, size_t size, int64_t pts_us, int64_t dts_us, bool key)
{
	Sample s;
	for(const auto &unit : NalUnits(annexb, size))
	{
		const uint8_t *nal = annexb + unit.first;
		const uint8_t type = nal[0] & 0x1f;
		if(type == 7 || type == 8)
		{
			std::vector<uint8_t> &set = type == 7 ? sps : pps;
			// The first picture's own win over what was given before: a driver may write others than the encoder
			// said (AMD's on Linux does), and the pictures only decode with those
			if(set.empty() || video.empty())
				set.assign(nal, nal + unit.second);
			continue;
		}
		// Access unit delimiters, and what only fills the line up to a constant rate
		if(type == 9 || type == 12)
			continue;
		ByteWriter w(s.data);
		w.U32(static_cast<uint32_t>(unit.second));
		w.Bytes(nal, unit.second);
	}
	if(s.data.empty())
		return false;
	s.pts = pts_us * kMp4VideoScale / 1000000;
	s.dts = dts_us * kMp4VideoScale / 1000000;
	// Each is decoded after the one before, whatever the encoder's clock said
	if(!video.empty() && s.dts <= video.back().dts)
		s.dts = video.back().dts + 1;
	s.key = key;
	video.push_back(std::move(s));
	return true;
}

void Mp4Writer::AddAudio(const uint8_t *data, size_t size)
{
	if(!size)
		return;
	Sample s;
	s.data.assign(data, data + size);
	audio.push_back(std::move(s));
}

/** An MP4 box: its size is filled in when it ends. */
struct Box
{
	Box(std::vector<uint8_t> &out, const char *type) : out(out), begin(out.size())
	{
		ByteWriter w(out);
		w.U32(0);
		w.Bytes(reinterpret_cast<const uint8_t *>(type), 4);
	}
	~Box()
	{
		const uint32_t size = static_cast<uint32_t>(out.size() - begin);
		for(int i = 0; i < 4; i++)
			out[begin + static_cast<size_t>(i)] = static_cast<uint8_t>(size >> (24 - 8 * i));
	}
	std::vector<uint8_t> &out;
	size_t begin;
};

static void Matrix(ByteWriter &w)
{
	const uint32_t m[9] = { 0x10000, 0, 0, 0, 0x10000, 0, 0, 0, 0x40000000 };
	for(uint32_t v : m)
		w.U32(v);
}

/** An MPEG-4 descriptor's head, its length in the four byte form. */
static void Descriptor(ByteWriter &w, uint8_t tag, size_t size)
{
	w.U8(tag);
	w.U8(static_cast<uint8_t>(0x80 | ((size >> 21) & 0x7f)));
	w.U8(static_cast<uint8_t>(0x80 | ((size >> 14) & 0x7f)));
	w.U8(static_cast<uint8_t>(0x80 | ((size >> 7) & 0x7f)));
	w.U8(static_cast<uint8_t>(size & 0x7f));
}

std::vector<uint8_t> Mp4Writer::Finish(int64_t end_us)
{
	if(video.empty() || sps.size() < 4 || pps.empty())
		return {};
	const bool sound = !audio.empty() && rate && !audio_config.empty();
	// An encoder that reorders its pictures may count decoding from zero too: then it all is decoded that much
	// earlier, and each picture is shown when it was taken
	int64_t late = 0;
	for(const Sample &s : video)
		late = std::max(late, s.dts - s.pts);
	for(Sample &s : video)
		s.dts -= late;
	const int64_t first = video.front().dts;
	const int64_t end = std::max(end_us * kMp4VideoScale / 1000000, video.back().dts + 1);
	const uint32_t movie_ms = static_cast<uint32_t>((end - first - late) * 1000 / kMp4VideoScale);

	std::vector<uint8_t> file;
	ByteWriter w(file);
	{
		Box ftyp(file, "ftyp");
		w.Bytes(reinterpret_cast<const uint8_t *>("isom"), 4);
		w.U32(0x200);
		w.Bytes(reinterpret_cast<const uint8_t *>("isomiso2avc1mp41"), 16);
	}

	// Half a second of pictures, then of sound, in turn: a player reads both without jumping far. The index
	// and the samples below follow this one order
	struct Chunk { int track; size_t first, count; uint32_t offset; };
	std::vector<Chunk> order;
	{
		uint32_t offset = 0;
		size_t v = 0, a = 0;
		const int64_t frame = sound ? 1024 * kMp4VideoScale / static_cast<int64_t>(rate) : 0;
		for(int64_t until = kMp4VideoScale / 2; v < video.size() || (sound && a < audio.size()); until += kMp4VideoScale / 2)
		{
			Chunk cv{ 0, v, 0, offset };
			for(; v < video.size() && video[v].dts - first < until; v++, cv.count++)
				offset += static_cast<uint32_t>(video[v].data.size());
			if(cv.count)
				order.push_back(cv);
			Chunk ca{ 1, a, 0, offset };
			for(; sound && a < audio.size() && (static_cast<int64_t>(a) * frame < until || v >= video.size()); a++, ca.count++)
				offset += static_cast<uint32_t>(audio[a].data.size());
			if(ca.count)
				order.push_back(ca);
		}
	}

	// The index is written twice: the first time to know how long it is, which says where the samples begin
	std::vector<uint8_t> index;
	uint32_t data_begin = 0;
	for(int round = 0; round < 2; round++)
	{
		index.clear();
		ByteWriter m(index);
		Box moov(index, "moov");
		{
			Box mvhd(index, "mvhd");
			m.U32(0);
			m.U32(0);
			m.U32(0);
			m.U32(1000);
			m.U32(movie_ms);
			m.U32(0x10000);
			m.U16(0x100);
			m.U16(0);
			m.U32(0);
			m.U32(0);
			Matrix(m);
			for(int i = 0; i < 6; i++)
				m.U32(0);
			m.U32(sound ? 3 : 2);
		}
		for(int t = 0; t < (sound ? 2 : 1); t++)
		{
			const bool is_video = t == 0;
			std::vector<Chunk> chunks;
			for(const Chunk &c : order)
			{
				if(c.track == t)
					chunks.push_back(c);
			}
			const std::vector<Sample> &samples = is_video ? video : audio;
			const uint32_t scale = is_video ? static_cast<uint32_t>(kMp4VideoScale) : rate;
			const uint32_t length = is_video ? static_cast<uint32_t>(end - first) : static_cast<uint32_t>(audio.size() * 1024);
			Box trak(index, "trak");
			{
				Box tkhd(index, "tkhd");
				m.U32(3);
				m.U32(0);
				m.U32(0);
				m.U32(static_cast<uint32_t>(t + 1));
				m.U32(0);
				m.U32(movie_ms);
				m.U32(0);
				m.U32(0);
				m.U16(0);
				m.U16(static_cast<uint16_t>(is_video ? 0 : 1));
				m.U16(static_cast<uint16_t>(is_video ? 0 : 0x100));
				m.U16(0);
				Matrix(m);
				m.U32(is_video ? width << 16 : 0);
				m.U32(is_video ? height << 16 : 0);
			}
			// Where it begins: after the encoder's run-up, or after the pictures' first delay
			const uint32_t skip = is_video ? static_cast<uint32_t>(std::max<int64_t>(0, video.front().pts - first)) : priming;
			{
				Box edts(index, "edts");
				Box elst(index, "elst");
				m.U32(0);
				m.U32(1);
				m.U32(movie_ms);
				m.U32(skip);
				m.U32(0x10000);
			}
			Box mdia(index, "mdia");
			{
				Box mdhd(index, "mdhd");
				m.U32(0);
				m.U32(0);
				m.U32(0);
				m.U32(scale);
				m.U32(length);
				m.U16(0x55c4); // no language
				m.U16(0);
			}
			{
				Box hdlr(index, "hdlr");
				m.U32(0);
				m.U32(0);
				m.Bytes(reinterpret_cast<const uint8_t *>(is_video ? "vide" : "soun"), 4);
				m.U32(0);
				m.U32(0);
				m.U32(0);
				m.Bytes(reinterpret_cast<const uint8_t *>("ControlTogether"), 16);
			}
			Box minf(index, "minf");
			if(is_video)
			{
				Box vmhd(index, "vmhd");
				m.U32(1);
				m.U32(0);
				m.U32(0);
			}
			else
			{
				Box smhd(index, "smhd");
				m.U32(0);
				m.U32(0);
			}
			{
				Box dinf(index, "dinf");
				Box dref(index, "dref");
				m.U32(0);
				m.U32(1);
				Box url(index, "url ");
				m.U32(1);
			}
			Box stbl(index, "stbl");
			{
				Box stsd(index, "stsd");
				m.U32(0);
				m.U32(1);
				if(is_video)
				{
					Box avc1(index, "avc1");
					m.U32(0);
					m.U16(0);
					m.U16(1);
					for(int i = 0; i < 4; i++)
						m.U32(0);
					m.U16(static_cast<uint16_t>(width));
					m.U16(static_cast<uint16_t>(height));
					m.U32(0x480000);
					m.U32(0x480000);
					m.U32(0);
					m.U16(1);
					for(int i = 0; i < 8; i++)
						m.U32(0);
					m.U16(24);
					m.U16(0xffff);
					{
						Box avcc(index, "avcC");
						m.U8(1);
						m.U8(sps[1]);
						m.U8(sps[2]);
						m.U8(sps[3]);
						m.U8(0xff); // lengths of four bytes
						m.U8(0xe1);
						m.U16(static_cast<uint16_t>(sps.size()));
						m.Bytes(sps.data(), sps.size());
						m.U8(1);
						m.U16(static_cast<uint16_t>(pps.size()));
						m.Bytes(pps.data(), pps.size());
					}
					{
						// BT.709, as it is drawn
						Box colr(index, "colr");
						m.Bytes(reinterpret_cast<const uint8_t *>("nclx"), 4);
						m.U16(1);
						m.U16(1);
						m.U16(1);
						m.U8(0);
					}
				}
				else
				{
					Box mp4a(index, "mp4a");
					m.U32(0);
					m.U16(0);
					m.U16(1);
					m.U32(0);
					m.U32(0);
					m.U16(static_cast<uint16_t>(channels));
					m.U16(16);
					m.U32(0);
					m.U32(rate << 16);
					Box esds(index, "esds");
					m.U32(0);
					const size_t config = audio_config.size() + 5;
					Descriptor(m, 3, 3 + 5 + 13 + config + 5 + 1);
					m.U16(0);
					m.U8(0);
					Descriptor(m, 4, 13 + config);
					m.U8(0x40);
					m.U8(0x15);
					m.U8(0);
					m.U16(0);
					m.U32(0);
					m.U32(0);
					Descriptor(m, 5, audio_config.size());
					m.Bytes(audio_config.data(), audio_config.size());
					Descriptor(m, 6, 1);
					m.U8(2);
				}
			}
			// How long each sample is shown: runs of the same length
			const auto runs = [&](const char *type, const std::function<uint32_t(size_t)> &value) {
				std::vector<std::pair<uint32_t, uint32_t>> list;
				for(size_t i = 0; i < samples.size(); i++)
				{
					const uint32_t v = value(i);
					if(!list.empty() && list.back().second == v)
						list.back().first++;
					else
						list.emplace_back(1, v);
				}
				Box box(index, type);
				m.U32(0);
				m.U32(static_cast<uint32_t>(list.size()));
				for(const auto &run : list)
				{
					m.U32(run.first);
					m.U32(run.second);
				}
			};
			runs("stts", [&](size_t i) {
				if(!is_video)
					return static_cast<uint32_t>(1024);
				return static_cast<uint32_t>((i + 1 < samples.size() ? samples[i + 1].dts : end) - samples[i].dts);
			});
			if(is_video)
			{
				bool later = false;
				for(const Sample &s : samples)
					later = later || s.pts != s.dts;
				if(later)
					runs("ctts", [&](size_t i) { return static_cast<uint32_t>(samples[i].pts - samples[i].dts); });
				Box stss(index, "stss");
				m.U32(0);
				uint32_t keys = 0;
				for(const Sample &s : samples)
					keys += s.key ? 1 : 0;
				m.U32(keys);
				for(size_t i = 0; i < samples.size(); i++)
				{
					if(samples[i].key)
						m.U32(static_cast<uint32_t>(i + 1));
				}
			}
			{
				Box stsc(index, "stsc");
				m.U32(0);
				std::vector<std::pair<uint32_t, uint32_t>> list;
				for(size_t i = 0; i < chunks.size(); i++)
				{
					if(list.empty() || list.back().second != chunks[i].count)
						list.emplace_back(static_cast<uint32_t>(i + 1), static_cast<uint32_t>(chunks[i].count));
				}
				m.U32(static_cast<uint32_t>(list.size()));
				for(const auto &entry : list)
				{
					m.U32(entry.first);
					m.U32(entry.second);
					m.U32(1);
				}
			}
			{
				Box stsz(index, "stsz");
				m.U32(0);
				m.U32(0);
				m.U32(static_cast<uint32_t>(samples.size()));
				for(const Sample &s : samples)
					m.U32(static_cast<uint32_t>(s.data.size()));
			}
			{
				Box stco(index, "stco");
				m.U32(0);
				m.U32(static_cast<uint32_t>(chunks.size()));
				for(const Chunk &c : chunks)
					m.U32(data_begin + c.offset);
			}
		}
		// The sizes of its boxes are written as they end, but its length is known already
		if(round == 0)
			data_begin = static_cast<uint32_t>(file.size() + index.size() + 8);
	}
	file.insert(file.end(), index.begin(), index.end());
	{
		Box mdat(file, "mdat");
		for(const Chunk &c : order)
		{
			const std::vector<Sample> &samples = c.track ? audio : video;
			for(size_t i = c.first; i < c.first + c.count; i++)
				w.Bytes(samples[i].data.data(), samples[i].data.size());
		}
	}
	return file;
}

} // namespace coplay
