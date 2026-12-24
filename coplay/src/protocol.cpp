// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <algorithm>
#include <coplay/protocol.h>
#include <coplay/entrances.h>
#include <coplay/nameplates.h>
#include <coplay/ownership.h>

#include <cmath>
#include <mutex>

namespace coplay {

static bool FloatEq(float a, float b)
{
	return a == b || (std::isnan(a) && std::isnan(b));
}

bool PadState::operator==(const PadState &o) const
{
	if(buttons != o.buttons || l2 != o.l2 || r2 != o.r2 || left_x != o.left_x || left_y != o.left_y
		|| right_x != o.right_x || right_y != o.right_y || touch_id_next != o.touch_id_next)
		return false;
	for(size_t i = 0; i < 2; i++)
	{
		if(!(touches[i] == o.touches[i]))
			return false;
	}
	for(size_t i = 0; i < 3; i++)
	{
		if(!FloatEq(gyro[i], o.gyro[i]) || !FloatEq(accel[i], o.accel[i]))
			return false;
	}
	for(size_t i = 0; i < 4; i++)
	{
		if(!FloatEq(orient[i], o.orient[i]))
			return false;
	}
	return true;
}

bool PadState::HasMotion() const
{
	const float eps = 0.0000001f;
	auto differs = [eps](float v, float def) { return v < def - eps || v > def + eps; };
	return differs(gyro[0], 0.0f) || differs(gyro[1], 0.0f) || differs(gyro[2], 0.0f)
		|| differs(accel[0], 0.0f) || differs(accel[1], 1.0f) || differs(accel[2], 0.0f);
}

enum PadStateWireFlags : uint8_t
{
	kPadHasMotion = 1 << 0
};

void WritePadState(ByteWriter &w, const PadState &s)
{
	// Motion data is only sent when it carries information: most controllers have none
	bool motion = s.HasMotion() || s.orient[0] != 0.0f || s.orient[1] != 0.0f || s.orient[2] != 0.0f || s.orient[3] != 1.0f;
	w.U8(motion ? kPadHasMotion : 0);
	w.U32(s.buttons);
	w.U8(s.l2);
	w.U8(s.r2);
	w.I16(s.left_x);
	w.I16(s.left_y);
	w.I16(s.right_x);
	w.I16(s.right_y);
	w.U8(s.touch_id_next);
	for(size_t i = 0; i < 2; i++)
	{
		w.U16(s.touches[i].x);
		w.U16(s.touches[i].y);
		w.I8(s.touches[i].id);
	}
	if(motion)
	{
		for(size_t i = 0; i < 3; i++)
			w.F32(s.gyro[i]);
		for(size_t i = 0; i < 3; i++)
			w.F32(s.accel[i]);
		for(size_t i = 0; i < 4; i++)
			w.F32(s.orient[i]);
	}
}

bool ReadPadState(ByteReader &r, PadState &s)
{
	s = PadState();
	uint8_t flags = r.U8();
	s.buttons = r.U32();
	s.l2 = r.U8();
	s.r2 = r.U8();
	s.left_x = r.I16();
	s.left_y = r.I16();
	s.right_x = r.I16();
	s.right_y = r.I16();
	s.touch_id_next = r.U8();
	for(size_t i = 0; i < 2; i++)
	{
		s.touches[i].x = r.U16();
		s.touches[i].y = r.U16();
		s.touches[i].id = r.I8();
	}
	if(flags & kPadHasMotion)
	{
		for(size_t i = 0; i < 3; i++)
			s.gyro[i] = r.F32();
		for(size_t i = 0; i < 3; i++)
			s.accel[i] = r.F32();
		for(size_t i = 0; i < 4; i++)
			s.orient[i] = r.F32();
		// A hostile or broken peer must not be able to inject NaN/Inf into the console's motion data
		for(float v : s.gyro)
			if(!std::isfinite(v))
				return false;
		for(float v : s.accel)
			if(!std::isfinite(v))
				return false;
		for(float v : s.orient)
			if(!std::isfinite(v))
				return false;
	}
	if(!r.ok())
		return false;
	for(size_t i = 0; i < 2; i++)
	{
		if(s.touches[i].id < -1)
			return false;
	}
	return true;
}

/**
 * A game computer's modes in three bits (StreamInfo::gc_switching, gc_mode_for_guests): 0 nothing;
 * 1 to the desktop, 2 to Game Mode, 3 its desktop asks on its screen; guests may switch it and it
 * is 4 in Game Mode, 5 in Desktop Mode, 6 its desktop asks on its screen (back to Game Mode). While
 * it goes from one mode to the other, guests switch nothing. From 1.0.0, 7: the host's app comes
 * back to its game computer after a drop (kGcSwitchingReconnecting, 5 in gc_switching); guests
 * before it read 7 as nothing.
 */
static uint8_t GcModeBits(const StreamInfo &s)
{
	if(s.gc_switching == 5)
		return 7;
	if(s.gc_switching == 1 || s.gc_switching == 2)
		return s.gc_switching;
	if(s.gc_switching == 3)
		return s.gc_mode_for_guests ? 6 : 3;
	return s.gc_mode_for_guests == 1 ? 4 : s.gc_mode_for_guests == 2 ? 5 : 0;
}

static void ReadGcModeBits(uint8_t bits, StreamInfo &s)
{
	static const uint8_t switching[8] = { 0, 1, 2, 3, 0, 0, 3, 5 };
	static const uint8_t may[8] = { 0, 0, 0, 0, 1, 2, 2, 0 };
	s.gc_switching = switching[bits & 7];
	s.gc_mode_for_guests = may[bits & 7];
}

static void WriteStreamInfo(ByteWriter &w, const StreamInfo &s)
{
	w.U8(static_cast<uint8_t>(s.codec));
	w.U16(s.width);
	w.U16(s.height);
	w.U8(s.fps);
	w.U8(static_cast<uint8_t>((s.ps5 ? 1 : 0) | (s.dualsense ? 2 : 0) | ((static_cast<uint8_t>(s.source) & 3) << 2)
		| (s.console_asleep ? 0x10 : 0) | (GcModeBits(s) << 5)));
}

static bool ReadStreamInfo(ByteReader &r, StreamInfo &s)
{
	uint8_t codec = r.U8();
	s.width = r.U16();
	s.height = r.U16();
	s.fps = r.U8();
	uint8_t flags = r.U8();
	s.ps5 = (flags & 1) != 0;
	s.dualsense = (flags & 2) != 0;
	s.console_asleep = (flags & 0x10) != 0;
	ReadGcModeBits(static_cast<uint8_t>(flags >> 5), s);
	uint8_t source = (flags >> 2) & 3;
	if(!r.ok() || codec > static_cast<uint8_t>(VideoCodec::H265Hdr) || source > static_cast<uint8_t>(GameSource::XboxApp))
		return false;
	s.source = static_cast<GameSource>(source);
	s.codec = static_cast<VideoCodec>(codec);
	return true;
}

static void WriteAudioHeader(ByteWriter &w, const AudioHeader &a)
{
	w.U8(a.valid ? 1 : 0);
	w.U8(a.channels);
	w.U8(a.bits);
	w.U32(a.rate);
	w.U32(a.frame_size);
	w.U32(a.unknown);
}

static bool ReadAudioHeader(ByteReader &r, AudioHeader &a)
{
	a.valid = r.U8() != 0;
	a.channels = r.U8();
	a.bits = r.U8();
	a.rate = r.U32();
	a.frame_size = r.U32();
	a.unknown = r.U32();
	return r.ok();
}

static void WriteFeedback(ByteWriter &w, const Feedback &f)
{
	w.U16(f.rumble_seq);
	w.U8(f.rumble_left);
	w.U8(f.rumble_right);
	w.U16(f.trigger_seq);
	w.U8(f.trigger_type_left);
	w.U8(f.trigger_type_right);
	w.Bytes(f.trigger_left.data(), f.trigger_left.size());
	w.Bytes(f.trigger_right.data(), f.trigger_right.size());
	w.U16(f.led_seq);
	w.Bytes(f.led.data(), f.led.size());
	w.U16(f.player_index_seq);
	w.U8(f.player_index);
	w.U16(f.haptic_intensity_seq);
	w.U8(f.haptic_intensity);
	w.U16(f.trigger_intensity_seq);
	w.U8(f.trigger_intensity);
	w.U16(f.motion_reset_seq);
}

static bool ReadFeedback(ByteReader &r, Feedback &f)
{
	f.rumble_seq = r.U16();
	f.rumble_left = r.U8();
	f.rumble_right = r.U8();
	f.trigger_seq = r.U16();
	f.trigger_type_left = r.U8();
	f.trigger_type_right = r.U8();
	r.Bytes(f.trigger_left.data(), f.trigger_left.size());
	r.Bytes(f.trigger_right.data(), f.trigger_right.size());
	f.led_seq = r.U16();
	r.Bytes(f.led.data(), f.led.size());
	f.player_index_seq = r.U16();
	f.player_index = r.U8();
	f.haptic_intensity_seq = r.U16();
	f.haptic_intensity = r.U8();
	f.trigger_intensity_seq = r.U16();
	f.trigger_intensity = r.U8();
	f.motion_reset_seq = r.U16();
	return r.ok();
}

static void WriteBlobRef(ByteWriter &w, const BlobRef &b)
{
	w.Bytes(b.hash.data(), b.hash.size());
	w.U16(b.size);
}

static bool ReadBlobRef(ByteReader &r, BlobRef &b)
{
	r.Bytes(b.hash.data(), b.hash.size());
	b.size = r.U16();
	if(!r.ok() || b.size > kMaxAvatarSize)
		return false;
	return true;
}

PlayerInput ToPlayerInput(uint8_t slot, const PadState &state)
{
	PlayerInput p;
	p.slot = slot;
	p.buttons = state.buttons;
	p.l2 = state.l2;
	p.r2 = state.r2;
	p.left_x = state.left_x;
	p.left_y = state.left_y;
	p.right_x = state.right_x;
	p.right_y = state.right_y;
	return p;
}

static void WritePlayerInput(ByteWriter &w, const PlayerInput &p)
{
	w.U8(p.slot);
	w.U32(p.buttons);
	w.U8(p.l2);
	w.U8(p.r2);
	w.I16(p.left_x);
	w.I16(p.left_y);
	w.I16(p.right_x);
	w.I16(p.right_y);
}

static void ReadPlayerInput(ByteReader &r, PlayerInput &p)
{
	p.slot = r.U8();
	p.buttons = r.U32();
	p.l2 = r.U8();
	p.r2 = r.U8();
	p.left_x = r.I16();
	p.left_y = r.I16();
	p.right_x = r.I16();
	p.right_y = r.I16();
}

void WriteInputs(ByteWriter &w, const InputsSnapshot &s)
{
	w.U32(s.seq);
	size_t count = s.players.size() > kMaxGuests + 1 ? kMaxGuests + 1 : s.players.size();
	w.U8(static_cast<uint8_t>(count));
	for(size_t i = 0; i < count; i++)
		WritePlayerInput(w, s.players[i]);
	WritePlayerInput(w, s.combined);
}

bool ReadInputs(ByteReader &r, InputsSnapshot &s)
{
	s = InputsSnapshot();
	s.seq = r.U32();
	size_t count = r.U8();
	if(!r.ok() || count > kMaxGuests + 1)
		return false;
	s.players.resize(count);
	for(size_t i = 0; i < count; i++)
		ReadPlayerInput(r, s.players[i]);
	ReadPlayerInput(r, s.combined);
	return r.ok();
}

void WriteKeyMouseState(ByteWriter &w, const KeyMouseState &s)
{
	w.U8(s.buttons);
	w.U32(static_cast<uint32_t>(s.move_x));
	w.U32(static_cast<uint32_t>(s.move_y));
	w.U32(static_cast<uint32_t>(s.wheel_y));
	w.U32(static_cast<uint32_t>(s.wheel_x));
	const size_t count = s.keys.size() > KeyMouseState::kMaxKeys ? KeyMouseState::kMaxKeys : s.keys.size();
	w.U8(static_cast<uint8_t>(count));
	for(size_t i = 0; i < count; i++)
		w.U8(s.keys[i]);
	if(s.absolute)
	{
		w.U8(1);
		w.U16(s.x);
		w.U16(s.y);
	}
}

bool ReadKeyMouseState(ByteReader &r, KeyMouseState &s)
{
	s = KeyMouseState();
	s.buttons = r.U8();
	s.move_x = static_cast<int32_t>(r.U32());
	s.move_y = static_cast<int32_t>(r.U32());
	s.wheel_y = static_cast<int32_t>(r.U32());
	s.wheel_x = static_cast<int32_t>(r.U32());
	const size_t count = r.U8();
	if(!r.ok() || count > KeyMouseState::kMaxKeys)
		return false;
	for(size_t i = 0; i < count; i++)
		s.keys.push_back(r.U8());
	// The pointer over the shared picture, from guests that control the host's computer
	if(r.ok() && r.remaining() >= 5)
	{
		s.absolute = (r.U8() & 1) != 0;
		s.x = r.U16();
		s.y = r.U16();
	}
	return r.ok();
}

std::string CleanLookColour(const std::string &name)
{
	if(name.empty() || name.size() > kMaxLookColour)
		return std::string();
	for(char c : name)
	{
		if(c < 0x20 || c > 0x7e)
			return std::string();
	}
	return name;
}

void WriteLook(ByteWriter &w, const PlayerLook &look)
{
	switch(look.kind)
	{
		case LookKind::Colours:
		case LookKind::Colour: {
			const std::string name = CleanLookColour(look.colour);
			if(name.empty())
				break;
			const std::string ds4 = look.kind == LookKind::Colours ? CleanLookColour(look.colour_ds4) : std::string();
			const std::string xb = look.kind == LookKind::Colours ? CleanLookColour(look.colour_xb) : std::string();
			// Nothing of the PS4's or the Xbox's own: as every version reads it
			if(ds4.empty() && xb.empty())
			{
				w.U8(static_cast<uint8_t>(LookKind::Colour));
				w.Str8(name);
				return;
			}
			w.U8(static_cast<uint8_t>(LookKind::Colours));
			w.U8(static_cast<uint8_t>(3 + name.size() + ds4.size() + xb.size()));
			w.Str8(name);
			w.Str8(ds4);
			w.Str8(xb);
			return;
		}
		case LookKind::Skin:
			if(!look.skin.Valid())
				break;
			w.U8(static_cast<uint8_t>(LookKind::Skin));
			w.U8(static_cast<uint8_t>(kBlobHashSize + 2));
			WriteBlobRef(w, look.skin);
			return;
		case LookKind::None:
			break;
	}
	w.U8(static_cast<uint8_t>(LookKind::None));
	w.U8(0);
}

bool ReadLook(ByteReader &r, PlayerLook &look)
{
	look = PlayerLook();
	uint8_t kind = r.U8();
	uint8_t len = r.U8();
	if(!r.ok() || r.remaining() < len)
		return false;
	if(kind == static_cast<uint8_t>(LookKind::Colour))
	{
		std::string name(reinterpret_cast<const char *>(r.cursor()), len);
		r.Skip(len);
		look.colour = CleanLookColour(name);
		if(!look.colour.empty())
			look.kind = LookKind::Colour;
		return r.ok();
	}
	if(kind == static_cast<uint8_t>(LookKind::Colours))
	{
		ByteReader inner(r.cursor(), len);
		r.Skip(len);
		const std::string name = CleanLookColour(inner.Str8());
		const std::string ds4 = inner.Str8();
		const std::string xb = inner.Str8();
		if(!inner.ok() || name.empty())
			return r.ok();
		look.colour = name;
		look.colour_ds4 = CleanLookColour(ds4);
		look.colour_xb = CleanLookColour(xb);
		look.kind = look.colour_ds4.empty() && look.colour_xb.empty() ? LookKind::Colour : LookKind::Colours;
		return r.ok();
	}
	if(kind == static_cast<uint8_t>(LookKind::Skin) && len == kBlobHashSize + 2)
	{
		BlobRef ref;
		if(!ReadBlobRef(r, ref))
			return false;
		if(ref.Valid())
		{
			look.kind = LookKind::Skin;
			look.skin = ref;
		}
		return true;
	}
	// A kind of a newer version: skipped
	r.Skip(len);
	return r.ok();
}

namespace {

constexpr char kPlatePrefix[] = "plate:";
constexpr char kEntrancePrefix[] = "entrance:";

bool HasPrefix(const std::string &item, const char *prefix, size_t len)
{
	return item.compare(0, len, prefix) == 0;
}

} // namespace

bool ValidWearItem(const std::string &item)
{
	if(item.size() > kMaxWearItem)
		return false;
	if(HasPrefix(item, kPlatePrefix, sizeof(kPlatePrefix) - 1))
		return NameplateIdForm(item.substr(sizeof(kPlatePrefix) - 1));
	if(HasPrefix(item, kEntrancePrefix, sizeof(kEntrancePrefix) - 1))
		return EntranceIdForm(item.substr(sizeof(kEntrancePrefix) - 1));
	return false;
}

bool WearNeedsProof(const std::string &item)
{
	if(HasPrefix(item, kPlatePrefix, sizeof(kPlatePrefix) - 1))
		return !NameplateSold(item.substr(sizeof(kPlatePrefix) - 1));
	if(HasPrefix(item, kEntrancePrefix, sizeof(kEntrancePrefix) - 1))
		return !EntranceSold(item.substr(sizeof(kEntrancePrefix) - 1));
	return false;
}

std::string WornOf(const std::vector<std::string> &wears, const std::string &kind)
{
	const std::string prefix = kind + ":";
	for(const std::string &item : wears)
	{
		if(item.size() > prefix.size() && item.compare(0, prefix.size(), prefix) == 0 && ValidWearItem(item))
			return item.substr(prefix.size());
	}
	return std::string();
}

namespace {

/** How many of a player's items go on the wire: the known ones, at most kMaxWears. */
size_t WornCount(const Participant &p)
{
	size_t n = 0;
	for(const std::string &item : p.wears)
		n += ValidWearItem(item) ? 1 : 0;
	return n > kMaxWears ? kMaxWears : n;
}

/** The session state's items worn (after the desktop byte); something broken leaves every player's as none. */
void ReadWears(ByteReader &r, std::vector<Participant> &participants)
{
	const size_t players = r.U8();
	if(!r.ok() || players > kMaxGuests + 1)
		return;
	std::vector<std::pair<uint8_t, std::vector<std::string>>> got;
	for(size_t i = 0; i < players; i++)
	{
		const uint8_t slot = r.U8();
		const size_t n = r.U8();
		if(!r.ok() || n > kMaxWears)
			return;
		std::vector<std::string> items;
		for(size_t k = 0; k < n; k++)
		{
			std::string item = r.Str8();
			if(!r.ok())
				return;
			if(ValidWearItem(item))
				items.push_back(std::move(item));
		}
		got.emplace_back(slot, std::move(items));
	}
	for(auto &entry : got)
	{
		for(Participant &p : participants)
		{
			if(p.slot == entry.first)
				p.wears = entry.second;
		}
	}
}

} // namespace

void WriteSessionState(ByteWriter &w, const SessionState &s)
{
	w.U32(s.state_seq);
	WriteStreamInfo(w, s.stream);
	WriteAudioHeader(w, s.audio);
	w.U16(s.video_config_id);
	WriteFeedback(w, s.feedback);
	w.U8(static_cast<uint8_t>(s.mix_mode));
	w.U8(s.your_slot);
	size_t count = s.participants.size() > kMaxGuests + 1 ? kMaxGuests + 1 : s.participants.size();
	w.U8(static_cast<uint8_t>(count));
	for(size_t i = 0; i < count; i++)
	{
		const Participant &p = s.participants[i];
		w.U8(p.slot);
		w.U8(p.flags);
		w.Str8(p.name.substr(0, kMaxNameLength));
		WriteBlobRef(w, p.avatar);
		w.U8(static_cast<uint8_t>(p.controller));
		w.U8(p.media);
		w.U8(p.battery);
		w.U8(p.player);
	}
	// From here on: read only by versions that know it, as far as there are bytes
	if(s.has_control)
	{
		const ControlState &c = s.control;
		w.U8(static_cast<uint8_t>(c.policy));
		w.U8(c.flags);
		w.U8(c.holder);
		w.U8(c.next);
		w.U32(c.turn_ms);
		w.U32(c.left_ms);
		size_t order = c.order.size() > kMaxGuests + 1 ? kMaxGuests + 1 : c.order.size();
		w.U8(static_cast<uint8_t>(order));
		for(size_t i = 0; i < order; i++)
			w.U8(c.order[i]);
		// Then how the players' controllers look, for those with a look (nothing at all when nobody has one)
		size_t looks = 0;
		size_t wearing = 0;
		for(size_t i = 0; i < count; i++)
		{
			looks += s.participants[i].look.kind != LookKind::None ? 1 : 0;
			wearing += WornCount(s.participants[i]) > 0 ? 1 : 0;
		}
		// (from 1.4.2 also who runs the viewer queue, last)
		const bool more = s.rights != 0 || s.queue_manager != 0;
		if(looks == 0 && !s.desktop && wearing == 0 && !more)
			return;
		w.U8(static_cast<uint8_t>(looks));
		for(size_t i = 0; i < count; i++)
		{
			const Participant &p = s.participants[i];
			if(p.look.kind == LookKind::None)
				continue;
			w.U8(p.slot);
			WriteLook(w, p.look);
		}
		// Then whether this guest may control the host's computer (written also when not, if more follows)
		if(s.desktop || wearing > 0 || more)
			w.U8(s.desktop ? 1 : 0);
		// Then what players wear that everybody sees, for those who wear something (from 1.3.0; the
		// count also when nobody does, if the rights follow)
		if(wearing > 0 || more)
		{
			w.U8(static_cast<uint8_t>(wearing));
			for(size_t i = 0; i < count; i++)
			{
				const Participant &p = s.participants[i];
				const size_t n = WornCount(p);
				if(n == 0)
					continue;
				w.U8(p.slot);
				w.U8(static_cast<uint8_t>(n));
				size_t written = 0;
				for(const std::string &item : p.wears)
				{
					if(written < n && ValidWearItem(item))
					{
						w.Str8(item);
						written++;
					}
				}
			}
		}
		// Then what the host does not let this guest do (from 1.4.1), written also when nothing if more follows
		if(more)
			w.U8(s.rights);
		// Then who runs the viewer queue (from 1.4.2)
		if(s.queue_manager != 0)
			w.U8(s.queue_manager);
	}
}

bool ReadSessionState(ByteReader &r, SessionState &s)
{
	s = SessionState();
	s.state_seq = r.U32();
	if(!ReadStreamInfo(r, s.stream) || !ReadAudioHeader(r, s.audio))
		return false;
	s.video_config_id = r.U16();
	if(!ReadFeedback(r, s.feedback))
		return false;
	uint8_t mode = r.U8();
	s.your_slot = r.U8();
	size_t count = r.U8();
	if(!r.ok() || mode > static_cast<uint8_t>(MixMode::EachOwn) || count > kMaxGuests + 1)
		return false;
	s.mix_mode = static_cast<MixMode>(mode);
	for(size_t i = 0; i < count; i++)
	{
		Participant p;
		p.slot = r.U8();
		p.flags = r.U8();
		p.name = r.Str8();
		if(!r.ok() || p.name.size() > kMaxNameLength || !ReadBlobRef(r, p.avatar))
			return false;
		// Plain here as well, whichever host it comes from
		p.name = PlainName(p.name);
		p.controller = ControllerKindFromWire(r.U8());
		p.media = r.U8();
		p.battery = r.U8();
		p.player = r.U8();
		s.participants.push_back(std::move(p));
	}
	if(!r.ok())
		return false;
	// Who plays, from hosts that send it. Something newer than this version knows is
	// read as "whoever picks up", which is how the host's console still behaves for it.
	if(r.remaining() > 0)
	{
		ControlState c;
		uint8_t policy = r.U8();
		c.flags = r.U8();
		c.holder = r.U8();
		c.next = r.U8();
		c.turn_ms = r.U32();
		c.left_ms = r.U32();
		size_t order = r.U8();
		if(!r.ok() || order > kMaxGuests + 1)
			return false;
		for(size_t i = 0; i < order; i++)
			c.order.push_back(r.U8());
		if(!r.ok())
			return false;
		if(policy <= static_cast<uint8_t>(TurnPolicy::Turns))
			c.policy = static_cast<TurnPolicy>(policy);
		else
		{
			c.policy = TurnPolicy::PickUp;
			c.holder = c.next = kNoSlot;
		}
		s.has_control = true;
		s.control = std::move(c);
		// The players' looks, from hosts that send them. Something broken here costs only the looks.
		if(r.remaining() > 0)
		{
			size_t looks = r.U8();
			std::vector<std::pair<uint8_t, PlayerLook>> got;
			bool fine = r.ok() && looks <= kMaxGuests + 1;
			for(size_t i = 0; fine && i < looks; i++)
			{
				uint8_t slot = r.U8();
				PlayerLook look;
				fine = r.ok() && ReadLook(r, look);
				if(fine)
					got.emplace_back(slot, look);
			}
			if(fine)
			{
				s.has_looks = true;
				for(const auto &entry : got)
				{
					for(Participant &p : s.participants)
					{
						if(p.slot == entry.first)
							p.look = entry.second;
					}
				}
				// Whether we may control the host's computer
				if(r.ok() && r.remaining() > 0)
					s.desktop = (r.U8() & 1) != 0;
				// What players wear, from hosts of 1.3.0 on; something broken here costs only that
				if(r.ok() && r.remaining() > 0)
					ReadWears(r, s.participants);
				// What the host does not let us do, from hosts of 1.4.1 on
				if(r.ok() && r.remaining() > 0)
					s.rights = r.U8();
				// Who runs the viewer queue, from hosts of 1.4.2 on
				if(r.ok() && r.remaining() > 0)
					s.queue_manager = r.U8();
			}
		}
	}
	return true;
}

void WriteControlRequest(ByteWriter &w, const ControlRequest &c)
{
	w.U16(c.seq);
	w.U8(static_cast<uint8_t>(c.action));
	w.U8(c.slot);
}

bool ReadControlRequest(ByteReader &r, ControlRequest &c)
{
	c.seq = r.U16();
	uint8_t action = r.U8();
	c.slot = r.U8();
	if(!r.ok() || action < static_cast<uint8_t>(ControlAction::PassTo) || action > static_cast<uint8_t>(ControlAction::EndTurn))
		return false;
	c.action = static_cast<ControlAction>(action);
	return true;
}

void WriteStatsReport(ByteWriter &w, const StatsReport &s)
{
	w.U8(kStatsReportVersion);
	w.U16(s.fps_x10);
	w.U16(s.shown_fps_x10);
	w.U32(s.kbps);
	w.U16(s.loss_permille);
	w.U16(s.frame_time_x10);
	w.U16(s.jitter_x10);
	w.U16(s.decode_x10);
	w.U32(s.frames_lost);
	w.U32(s.frames_dropped);
	const size_t n = std::min(s.frame_times.size(), kMaxReportFrameTimes);
	w.U8(static_cast<uint8_t>(n));
	// The newest ones, where there are more
	w.Bytes(s.frame_times.data() + (s.frame_times.size() - n), n);
}

bool ReadStatsReport(ByteReader &r, StatsReport &s)
{
	const uint8_t version = r.U8();
	if(!r.ok() || version == 0)
		return false;
	s.fps_x10 = r.U16();
	s.shown_fps_x10 = r.U16();
	s.kbps = r.U32();
	s.loss_permille = r.U16();
	s.frame_time_x10 = r.U16();
	s.jitter_x10 = r.U16();
	s.decode_x10 = r.U16();
	s.frames_lost = r.U32();
	s.frames_dropped = r.U32();
	const size_t n = r.U8();
	if(!r.ok() || n > kMaxReportFrameTimes || r.remaining() < n)
		return false;
	s.frame_times.assign(r.cursor(), r.cursor() + n);
	r.Skip(n);
	// A loss beyond everything is no measurement
	if(s.loss_permille != kStatUnknown16 && s.loss_permille > 1000)
		s.loss_permille = kStatUnknown16;
	return r.ok();
}

uint8_t FrameTimeStep(uint64_t us)
{
	const uint64_t step = (us + kFrameTimeUnitUs / 2) / kFrameTimeUnitUs;
	return static_cast<uint8_t>(step > 255 ? 255 : step);
}

void WriteHello(ByteWriter &w, const HelloPayload &h)
{
	w.Bytes(h.guest_nonce.data(), h.guest_nonce.size());
	w.U8(h.want);
	w.U8(static_cast<uint8_t>(h.controller));
	w.Str8(h.name.substr(0, kMaxNameLength));
	WriteBlobRef(w, h.avatar);
	w.U8(h.media);
	w.U8(h.battery);
	w.U64(h.player_id);
	w.U8(h.abilities);
	const bool look = h.look.kind != LookKind::None;
	const bool owned = look && !h.ownership_proof.empty() && h.ownership_proof.size() <= 1024;
	const bool supporter = !h.supporter_proof.empty() && h.supporter_proof.size() <= 1024;
	std::vector<const Wear *> wears;
	for(const Wear &wear : h.wears)
	{
		if(wears.size() < kMaxWears && ValidWearItem(wear.item) && wear.proof.size() <= 1024)
			wears.push_back(&wear);
	}
	const bool wearing = !wears.empty();
	const bool ticketed = !h.ticket.empty() && h.ticket.size() <= kMaxTicketLength;
	// Each part is written when a later one follows, empty if need be
	if(look || supporter || wearing || ticketed || (!h.supporter_key.empty() && h.supporter_key.size() <= 255))
		w.Str8(h.supporter_key.size() <= 255 ? h.supporter_key : std::string());
	// The look after the key: hosts of 0.8.0 stop reading at the key
	if(look || supporter || wearing || ticketed)
		WriteLook(w, h.look);
	// Then the skin's ownership proof: hosts before 0.9.8 stop reading at the look
	if(owned || supporter || wearing || ticketed)
	{
		static const std::array<uint8_t, 64> none{};
		w.Str16(owned ? h.ownership_proof : std::string());
		w.Bytes(owned ? h.ownership_sig.data() : none.data(), none.size());
	}
	// Then the supporter's proof: hosts before 1.2.3 stop reading at the skin's
	if(supporter || wearing || ticketed)
	{
		static const std::array<uint8_t, 64> none{};
		w.Str16(supporter ? h.supporter_proof : std::string());
		w.Bytes(supporter ? h.supporter_sig.data() : none.data(), none.size());
	}
	// Then what the guest wears: hosts before 1.3.0 stop reading at the supporter's proof. A signature
	// only with a proof (a supporter's items have none): the Hello has to fit one packet.
	if(wearing || ticketed)
	{
		w.U8(static_cast<uint8_t>(wears.size()));
		for(const Wear *wear : wears)
		{
			w.Str8(wear->item);
			w.Str16(wear->proof);
			if(!wear->proof.empty())
				w.Bytes(wear->sig.data(), wear->sig.size());
		}
	}
	// Then the viewer queue's ticket: hosts before 1.4.1 stop reading at the wears
	if(ticketed)
		w.Str8(h.ticket);
}

bool ReadHello(ByteReader &r, HelloPayload &h)
{
	r.Bytes(h.guest_nonce.data(), h.guest_nonce.size());
	h.want = r.U8() & kWantMask;
	uint8_t controller = r.U8();
	h.name = r.Str8();
	if(!r.ok() || h.name.size() > kMaxNameLength || !ReadBlobRef(r, h.avatar))
		return false;
	h.media = r.U8() & kMediaOwnMask;
	h.battery = r.U8();
	h.player_id = r.U64();
	if(!r.ok())
		return false;
	// Newer guests say what they can do; older ones end here
	h.abilities = r.remaining() ? r.U8() : 0;
	// Then a supporter key, from versions that send one; a broken one counts as none
	if(r.remaining() > 0)
	{
		std::string key = r.Str8();
		if(r.ok())
			h.supporter_key = std::move(key);
	}
	// Then the look, from versions that send one; a broken one counts as none
	if(r.ok() && r.remaining() > 0)
	{
		PlayerLook look;
		if(ReadLook(r, look))
			h.look = look;
	}
	// Then the skin's ownership proof and its signature; a broken one counts as none
	if(r.ok() && r.remaining() > 2)
	{
		std::string proof = r.Str16();
		std::array<uint8_t, 64> sig{};
		if(r.ok() && proof.size() <= 1024 && r.Bytes(sig.data(), sig.size()))
		{
			h.ownership_proof = std::move(proof);
			h.ownership_sig = sig;
		}
	}
	// Then the supporter's proof and its signature; a broken one counts as none
	if(r.ok() && r.remaining() > 2)
	{
		std::string proof = r.Str16();
		std::array<uint8_t, 64> sig{};
		if(r.ok() && proof.size() <= 1024 && r.Bytes(sig.data(), sig.size()))
		{
			h.supporter_proof = std::move(proof);
			h.supporter_sig = sig;
		}
	}
	// Then what the guest wears; a broken list counts as none, an item this version does not know is left out
	if(r.ok() && r.remaining() > 0)
	{
		const size_t n = r.U8();
		std::vector<Wear> got;
		bool fine = r.ok() && n <= kMaxWears;
		for(size_t i = 0; fine && i < n; i++)
		{
			Wear wear;
			wear.item = r.Str8();
			wear.proof = r.Str16();
			fine = r.ok() && wear.proof.size() <= 1024 && (wear.proof.empty() || r.Bytes(wear.sig.data(), wear.sig.size()));
			if(fine && ValidWearItem(wear.item))
				got.push_back(std::move(wear));
		}
		if(fine)
			h.wears = std::move(got);
		// Then a viewer queue's ticket; a broken one counts as one no host holds
		if(fine && r.remaining() > 0)
		{
			std::string ticket = r.Str8();
			if(r.ok() && !ticket.empty() && ticket.size() <= kMaxTicketLength)
				h.ticket = std::move(ticket);
			else
				h.ticket = "-";
		}
	}
	h.controller = ControllerKindFromWire(controller);
	return true;
}

void WriteWelcome(ByteWriter &w, const WelcomePayload &p)
{
	w.Bytes(p.guest_nonce.data(), p.guest_nonce.size());
	w.Bytes(p.host_nonce.data(), p.host_nonce.size());
	w.U32(p.conn_id);
	w.U8(p.slot);
	w.Str8(p.host_name.substr(0, kMaxNameLength));
	WriteStreamInfo(w, p.stream);
	WriteAudioHeader(w, p.audio);
}

bool ReadWelcome(ByteReader &r, WelcomePayload &p)
{
	r.Bytes(p.guest_nonce.data(), p.guest_nonce.size());
	r.Bytes(p.host_nonce.data(), p.host_nonce.size());
	p.conn_id = r.U32();
	p.slot = r.U8();
	p.host_name = r.Str8();
	if(!r.ok() || p.host_name.size() > kMaxNameLength)
		return false;
	return ReadStreamInfo(r, p.stream) && ReadAudioHeader(r, p.audio);
}

void WriteVideoFragmentHeader(ByteWriter &w, const VideoFragmentHeader &h)
{
	w.U32(h.frame_seq);
	w.U16(h.frag_index);
	w.U16(h.frag_count);
	w.U8(h.flags);
	w.U8(h.frames_lost);
	w.U32(h.total_size);
	w.U32(h.capture_ms);
}

bool ReadVideoFragmentHeader(ByteReader &r, VideoFragmentHeader &h)
{
	h.frame_seq = r.U32();
	h.frag_index = r.U16();
	h.frag_count = r.U16();
	h.flags = r.U8();
	h.frames_lost = r.U8();
	h.total_size = r.U32();
	h.capture_ms = r.U32();
	return r.ok();
}

size_t WriteNack(ByteWriter &w, const std::vector<NackEntry> &entries, size_t first, size_t max_payload)
{
	size_t used = 0;
	size_t written = 0;
	for(size_t i = first; i < entries.size(); i++)
	{
		const NackEntry &e = entries[i];
		size_t need = 6 + e.fragments.size() * 2;
		if(used + need > max_payload)
			break;
		w.U32(e.frame_seq);
		if(e.fragments.empty())
			w.U16(kNackWholeFrame);
		else
		{
			w.U16(static_cast<uint16_t>(e.fragments.size()));
			for(uint16_t f : e.fragments)
				w.U16(f);
		}
		used += need;
		written++;
	}
	return written;
}

bool ReadNack(ByteReader &r, std::vector<NackEntry> &entries)
{
	entries.clear();
	while(r.ok() && r.remaining() > 0)
	{
		NackEntry e;
		e.frame_seq = r.U32();
		uint16_t count = r.U16();
		if(!r.ok())
			return false;
		if(count != kNackWholeFrame)
		{
			if(static_cast<size_t>(count) * 2 > r.remaining())
				return false;
			e.fragments.reserve(count);
			for(uint16_t i = 0; i < count; i++)
				e.fragments.push_back(r.U16());
		}
		entries.push_back(std::move(e));
	}
	return r.ok();
}

void WriteCamFragmentHeader(ByteWriter &w, const CamFragmentHeader &h)
{
	w.U32(h.frame_seq);
	w.U16(h.frag_index);
	w.U16(h.frag_count);
	w.U32(h.total_size);
}

bool ReadCamFragmentHeader(ByteReader &r, CamFragmentHeader &h)
{
	h.frame_seq = r.U32();
	h.frag_index = r.U16();
	h.frag_count = r.U16();
	h.total_size = r.U32();
	if(!r.ok() || h.total_size == 0 || h.total_size > kMaxCamFrameSize)
		return false;
	if(h.frag_count != CamFragmentCount(h.total_size) || h.frag_index >= h.frag_count)
		return false;
	// Every fragment but the last is full, the last one carries the rest
	size_t expected = h.frag_index + 1 == h.frag_count
		? h.total_size - static_cast<size_t>(h.frag_index) * kCamFragmentSize : kCamFragmentSize;
	return r.remaining() == expected;
}

bool ValidTwitchLogin(const std::string &login)
{
	if(login.size() < 3 || login.size() > kMaxTwitchLogin)
		return false;
	for(char c : login)
		if(!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
			return false;
	return true;
}

namespace
{
/** Code points emoji are made of (Unicode's emoji blocks and the few symbols outside them). */
bool EmojiCodePoint(uint32_t c)
{
	return c == 0xa9 || c == 0xae || c == 0x203c || c == 0x2049 || c == 0x2122 || c == 0x2139
		|| (c >= 0x2190 && c <= 0x21ff) || (c >= 0x2300 && c <= 0x23ff) || c == 0x24c2
		|| (c >= 0x25a0 && c <= 0x27bf) || (c >= 0x2900 && c <= 0x297f) || (c >= 0x2b00 && c <= 0x2bff)
		|| c == 0x3030 || c == 0x303d || c == 0x3297 || c == 0x3299 || (c >= 0x1f000 && c <= 0x1faff);
}

/** What joins or changes an emoji: zero width joiner, variation selectors, the keycap. */
bool EmojiJoiner(uint32_t c)
{
	return c == 0x200d || c == 0xfe0e || c == 0xfe0f || c == 0x20e3;
}
}

bool ValidReaction(const std::string &emoji)
{
	if(emoji.empty() || emoji.size() > kMaxReactionSize)
		return false;
	// UTF-8 that decodes to emoji code points and what joins them: no letters of any script, no
	// spaces, controls or invisible marks; a digit, # or * only as a keycap (1️⃣, #️⃣)
	std::vector<uint32_t> points;
	for(size_t i = 0; i < emoji.size();)
	{
		const uint8_t c = static_cast<uint8_t>(emoji[i]);
		const size_t n = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xe ? 3 : (c >> 3) == 0x1e ? 4 : 0;
		if(n == 0 || i + n > emoji.size())
			return false;
		uint32_t point = n == 1 ? c : n == 2 ? (c & 0x1f) : n == 3 ? (c & 0x0f) : (c & 0x07);
		for(size_t k = 1; k < n; k++)
		{
			const uint8_t b = static_cast<uint8_t>(emoji[i + k]);
			if((b & 0xc0) != 0x80)
				return false;
			point = (point << 6) | (b & 0x3f);
		}
		// The shortest form only (no hidden ASCII in long forms)
		const uint32_t least = n == 1 ? 0 : n == 2 ? 0x80 : n == 3 ? 0x800 : 0x10000;
		if(point < least || point > 0x10ffff)
			return false;
		points.push_back(point);
		i += n;
	}
	bool symbol = false;
	for(size_t i = 0; i < points.size(); i++)
	{
		const uint32_t c = points[i];
		if((c >= '0' && c <= '9') || c == '#' || c == '*')
		{
			// A keycap: the character, perhaps the emoji selector, then the keycap mark
			size_t k = i + 1;
			if(k < points.size() && points[k] == 0xfe0f)
				k++;
			if(k >= points.size() || points[k] != 0x20e3)
				return false;
			symbol = true;
			i = k;
		}
		else if(EmojiCodePoint(c))
			symbol = true;
		else if(!EmojiJoiner(c) || c == 0x20e3)
			return false;
	}
	return symbol;
}

void WriteChatReaction(ByteWriter &w, const ChatReaction &r)
{
	w.U32(r.seq);
	w.U8(r.on ? 1 : 0);
	w.Str8(r.emoji.substr(0, kMaxReactionSize));
}

bool ReadChatReaction(ByteReader &r, ChatReaction &out)
{
	out.seq = r.U32();
	out.on = r.U8() != 0;
	out.emoji = r.Str8();
	return r.ok() && out.seq != 0 && ValidReaction(out.emoji);
}

void WriteChatMark(ByteWriter &w, const ChatMark &m)
{
	w.U32(m.mark);
	w.U8(static_cast<uint8_t>(m.kind));
	w.U8(m.slot);
	w.U32(m.seq);
	if(m.kind == ChatMarkKind::Reaction)
	{
		w.U8(m.on ? 1 : 0);
		w.Str8(m.emoji.substr(0, kMaxReactionSize));
	}
}

bool ReadChatMark(ByteReader &r, ChatMark &m)
{
	m.mark = r.U32();
	const uint8_t kind = r.U8();
	m.slot = r.U8();
	m.seq = r.U32();
	if(!r.ok() || m.slot > kMaxGuests)
		return false;
	if(kind == static_cast<uint8_t>(ChatMarkKind::Read))
	{
		m.kind = ChatMarkKind::Read;
		return true;
	}
	if(kind == static_cast<uint8_t>(ChatMarkKind::Deleted))
	{
		m.kind = ChatMarkKind::Deleted;
		return m.seq != 0;
	}
	if(kind != static_cast<uint8_t>(ChatMarkKind::Reaction))
		return false;
	m.kind = ChatMarkKind::Reaction;
	m.on = r.U8() != 0;
	m.emoji = r.Str8();
	return r.ok() && m.seq != 0 && ValidReaction(m.emoji);
}

bool ApplyChatMark(ChatMarks &marks, const ChatMark &m)
{
	if(m.kind == ChatMarkKind::Read)
	{
		if(m.seq == 0)
			return marks.read.erase(m.slot) > 0;
		uint32_t &read = marks.read[m.slot];
		if(read == m.seq)
			return false;
		read = m.seq;
		return true;
	}
	if(m.kind == ChatMarkKind::Deleted)
	{
		// Gone with its reactions
		const bool reacted = marks.reactions.erase(m.seq) > 0;
		return marks.deleted.insert(m.seq).second || reacted;
	}
	auto &kinds = marks.reactions[m.seq];
	auto &slots = kinds[m.emoji];
	const auto at = std::find(slots.begin(), slots.end(), m.slot);
	bool changed = false;
	if(m.on && at == slots.end())
	{
		slots.push_back(m.slot);
		changed = true;
	}
	else if(!m.on && at != slots.end())
	{
		slots.erase(at);
		changed = true;
	}
	if(slots.empty())
		kinds.erase(m.emoji);
	if(kinds.empty())
		marks.reactions.erase(m.seq);
	return changed;
}

void WriteMusicNow(ByteWriter &w, const MusicNow &m)
{
	w.U8(m.kind);
	w.U8(m.playing ? 1 : 0);
	w.U32(m.track);
	w.U32(m.position_ms);
	w.U32(m.duration_ms);
	w.Str8(TruncateUtf8(m.title, kMusicTextMax));
	w.Str8(TruncateUtf8(m.artist, kMusicTextMax));
	w.Str8(TruncateUtf8(m.album, kMusicTextMax));
	WriteBlobRef(w, m.cover);
	w.U16(m.index);
	w.U16(m.count);
	w.U8(static_cast<uint8_t>((m.guests_control ? 1 : 0) | (m.guests_play ? 2 : 0)));
	w.U8(m.dj);
	WriteBlobRef(w, m.list);
	w.Str8(TruncateUtf8(m.jam, 200));
}

std::vector<uint8_t> WriteMusicList(const std::vector<MusicListEntry> &entries)
{
	std::vector<uint8_t> out;
	ByteWriter w(out);
	w.U16(static_cast<uint16_t>(std::min<size_t>(entries.size(), 65535)));
	w.U16(0); // how many follow: filled in below
	uint16_t n = 0;
	for(const MusicListEntry &e : entries)
	{
		const std::string title = TruncateUtf8(e.title, kMusicTextMax);
		const std::string artist = TruncateUtf8(e.artist, kMusicTextMax);
		if(out.size() + 2 + title.size() + artist.size() + 4 > kMusicListMax || n == 65535)
			break;
		w.Str8(title);
		w.Str8(artist);
		w.U32(e.duration_ms);
		n++;
	}
	out[2] = static_cast<uint8_t>(n >> 8);
	out[3] = static_cast<uint8_t>(n);
	return out;
}

bool ReadMusicList(const uint8_t *data, size_t size, std::vector<MusicListEntry> &entries, uint16_t &total)
{
	ByteReader r(data, size);
	total = r.U16();
	const uint16_t n = r.U16();
	entries.clear();
	for(uint16_t i = 0; i < n && r.ok(); i++)
	{
		MusicListEntry e;
		e.title = r.Str8();
		e.artist = r.Str8();
		e.duration_ms = r.U32();
		entries.push_back(std::move(e));
	}
	return r.ok();
}

uint32_t MusicListId(const BlobRef &list)
{
	return static_cast<uint32_t>(list.hash[0]) << 24 | static_cast<uint32_t>(list.hash[1]) << 16
		| static_cast<uint32_t>(list.hash[2]) << 8 | list.hash[3];
}

void WriteMusicControl(ByteWriter &w, const MusicControl &c)
{
	w.U32(c.seq);
	w.U8(c.action);
	w.U32(c.track);
	w.U32(c.position_ms);
}

bool ReadMusicControl(ByteReader &r, MusicControl &c)
{
	c.seq = r.U32();
	c.action = r.U8();
	c.track = r.U32();
	c.position_ms = r.U32();
	return r.ok() && c.action >= kMusicPlay && c.action <= kMusicPlayNext;
}

void WriteQueueNow(ByteWriter &w, const QueueNow &q)
{
	w.U8(static_cast<uint8_t>((q.on ? 1 : 0) | (q.allowed ? 2 : 0)));
	w.U32(q.age_ms);
	WriteBlobRef(w, q.state);
}

bool ReadQueueNow(ByteReader &r, QueueNow &q)
{
	q = QueueNow();
	const uint8_t flags = r.U8();
	q.on = (flags & 1) != 0;
	q.allowed = (flags & 2) != 0;
	q.age_ms = r.U32();
	return r.ok() && ReadBlobRef(r, q.state) && q.state.size <= kQueueStateMax;
}

void WriteQueueControl(ByteWriter &w, const QueueControl &c)
{
	w.U32(c.seq);
	w.U8(static_cast<uint8_t>(c.action));
	switch(c.action)
	{
		case QueueAction::Switch:
			w.U8(c.on ? 1 : 0);
			break;
		case QueueAction::Settings:
			w.U8(c.seats);
			w.U16(c.turn_minutes);
			w.U8(static_cast<uint8_t>((c.subscribers_first ? 1 : 0) | (c.skip_absent ? 2 : 0) | (c.twitch_only ? 4 : 0)
				| (c.open ? 8 : 0) | (c.microphone ? 16 : 0) | (c.camera ? 32 : 0) | (c.chat ? 64 : 0)));
			break;
		case QueueAction::RoundOver:
		case QueueAction::KeepRound:
			break;
		case QueueAction::Remove:
			w.Str8(c.entry);
			break;
		case QueueAction::Own:
			w.Str8(c.entry);
			w.U8(c.which);
			w.U8(c.on ? 1 : 0);
			break;
		case QueueAction::Proven:
			w.Str8(c.entry);
			w.Str8(c.twitch_id);
			w.Str8(c.login);
			w.Str8(c.name);
			w.U8(c.badges);
			break;
		case QueueAction::Chat:
			w.U8(c.on ? 1 : 0);
			w.Str8(c.entry);
			break;
	}
}

bool ReadQueueControl(ByteReader &r, QueueControl &c)
{
	c = QueueControl();
	c.seq = r.U32();
	const uint8_t action = r.U8();
	if(!r.ok() || action < static_cast<uint8_t>(QueueAction::Switch) || action > static_cast<uint8_t>(QueueAction::Chat))
		return false;
	c.action = static_cast<QueueAction>(action);
	switch(c.action)
	{
		case QueueAction::Switch:
			c.on = r.U8() != 0;
			break;
		case QueueAction::Settings: {
			c.seats = r.U8();
			c.turn_minutes = r.U16();
			const uint8_t f = r.U8();
			c.subscribers_first = (f & 1) != 0;
			c.skip_absent = (f & 2) != 0;
			c.twitch_only = (f & 4) != 0;
			c.open = (f & 8) != 0;
			c.microphone = (f & 16) != 0;
			c.camera = (f & 32) != 0;
			c.chat = (f & 64) != 0;
			if(c.seats < 1 || c.seats > kRoomGuests || c.turn_minutes > 240)
				return false;
			break;
		}
		case QueueAction::RoundOver:
		case QueueAction::KeepRound:
			break;
		case QueueAction::Remove:
			c.entry = r.Str8();
			break;
		case QueueAction::Own:
			c.entry = r.Str8();
			c.which = r.U8();
			c.on = r.U8() != 0;
			if(c.which > 2)
				return false;
			break;
		case QueueAction::Proven:
			c.entry = r.Str8();
			c.twitch_id = r.Str8();
			c.login = r.Str8();
			c.name = r.Str8();
			c.badges = r.U8();
			if(c.twitch_id.empty() || c.twitch_id.size() > 25 || c.login.size() > 25 || c.name.size() > kQueueNameMax)
				return false;
			break;
		case QueueAction::Chat:
			c.on = r.U8() != 0;
			c.entry = r.Str8();
			if(c.entry.size() > 25)
				return false;
			break;
	}
	return r.ok() && c.entry.size() <= 32;
}

const EmotePackNames kEmotePacks[] = {
	{ "free", { "gg", "laugh", "fire", "heart", "wow", "thumbs", "clap", "shock" } },
};
const size_t kEmotePackCount = sizeof(kEmotePacks) / sizeof(kEmotePacks[0]);

namespace {

struct DataPack
{
	std::string id;
	std::vector<std::string> emotes;
	std::vector<std::string> feelings;
};

std::mutex data_packs_mutex;
std::vector<DataPack> data_packs;

bool OwnPack(const std::string &pack)
{
	for(size_t i = 0; i < kEmotePackCount; i++)
	{
		if(pack == kEmotePacks[i].id)
			return true;
	}
	return false;
}

} // namespace

std::string EmoteName(const std::string &pack, uint8_t index)
{
	if(index >= kEmotesPerPack)
		return std::string();
	for(size_t i = 0; i < kEmotePackCount; i++)
	{
		if(pack == kEmotePacks[i].id)
			return kEmotePacks[i].emotes[index];
	}
	std::lock_guard<std::mutex> lock(data_packs_mutex);
	for(const DataPack &p : data_packs)
	{
		if(p.id == pack)
			return p.emotes[index];
	}
	return std::string();
}

bool SetEmotePackData(const std::string &pack, const std::vector<std::string> &emotes, const std::vector<std::string> &feelings)
{
	if(!ValidEmotePack(pack) || OwnPack(pack) || emotes.size() != kEmotesPerPack || feelings.size() != kEmotesPerPack)
		return false;
	DataPack p;
	p.id = pack;
	for(size_t i = 0; i < kEmotesPerPack; i++)
	{
		// an emote's id is as a pack's: a-z, 0-9 and -
		if(!ValidEmotePack(emotes[i]))
			return false;
		const std::string &f = feelings[i];
		if(!(f.empty() || f == "gg" || f == "laugh" || f == "cheer" || f == "surprise"))
			return false;
		p.emotes.push_back(emotes[i]);
		p.feelings.push_back(f);
	}
	std::lock_guard<std::mutex> lock(data_packs_mutex);
	for(DataPack &old : data_packs)
	{
		if(old.id == pack)
		{
			old = std::move(p);
			return true;
		}
	}
	data_packs.push_back(std::move(p));
	return true;
}

std::vector<std::string> EmotePackIds()
{
	std::vector<std::string> out;
	for(size_t i = 0; i < kEmotePackCount; i++)
		out.push_back(kEmotePacks[i].id);
	std::lock_guard<std::mutex> lock(data_packs_mutex);
	for(const DataPack &p : data_packs)
		out.push_back(p.id);
	return out;
}

std::string EmoteNightName(const std::string &pack, uint8_t index)
{
	if(index < kEmotesPerPack && !OwnPack(pack))
	{
		std::lock_guard<std::mutex> lock(data_packs_mutex);
		for(const DataPack &p : data_packs)
		{
			if(p.id == pack)
				return p.feelings[index].empty() ? p.emotes[index] : p.feelings[index];
		}
	}
	return EmoteName(pack, index);
}

bool EmotePackEarned(const std::string &pack)
{
	return pack == "kindred";
}

bool ValidEmotePack(const std::string &pack)
{
	if(pack.empty() || pack.size() > kMaxEmotePack)
		return false;
	for(char c : pack)
	{
		if(!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'))
			return false;
	}
	return true;
}

void WriteEmoteUp(ByteWriter &w, const EmoteUp &e)
{
	w.U16(e.id);
	w.Str8(e.pack);
	w.U8(e.index);
	const std::string proof = e.proof.size() <= kMaxOwnershipProofText ? e.proof : std::string();
	w.Str16(proof);
	if(!proof.empty())
		w.Bytes(e.sig.data(), e.sig.size());
}

bool ReadEmoteUp(ByteReader &r, EmoteUp &e)
{
	e.id = r.U16();
	e.pack = r.Str8();
	e.index = r.U8();
	e.proof = r.Str16();
	if(!e.proof.empty() && !r.Bytes(e.sig.data(), e.sig.size()))
		return false;
	return r.ok() && ValidEmotePack(e.pack) && e.index < kEmotesPerPack && e.proof.size() <= kMaxOwnershipProofText;
}

void WriteEmote(ByteWriter &w, const Emote &e)
{
	w.U8(e.slot);
	w.U16(e.id);
	w.Str8(e.pack);
	w.U8(e.index);
}

bool ReadEmote(ByteReader &r, Emote &e)
{
	e.slot = r.U8();
	e.id = r.U16();
	e.pack = r.Str8();
	e.index = r.U8();
	return r.ok() && ValidEmotePack(e.pack) && e.index < kEmotesPerPack;
}

void WriteClipUp(ByteWriter &w, const ClipNews &c)
{
	w.U16(c.id);
	w.U8(c.seconds);
}

bool ReadClipUp(ByteReader &r, ClipNews &c)
{
	c.id = r.U16();
	c.seconds = r.U8();
	return r.ok();
}

void WriteClipNews(ByteWriter &w, const ClipNews &c)
{
	w.U8(c.slot);
	WriteClipUp(w, c);
}

bool ReadClipNews(ByteReader &r, ClipNews &c)
{
	c.slot = r.U8();
	return ReadClipUp(r, c);
}

bool ReadMusicNow(ByteReader &r, MusicNow &m)
{
	m.kind = r.U8();
	m.playing = (r.U8() & 1) != 0;
	m.track = r.U32();
	m.position_ms = r.U32();
	m.duration_ms = r.U32();
	m.title = r.Str8();
	m.artist = r.Str8();
	m.album = r.Str8();
	if(!r.ok() || !ReadBlobRef(r, m.cover))
		return false;
	m.index = r.U16();
	m.count = r.U16();
	const uint8_t flags = r.ok() && r.remaining() > 0 ? r.U8() : 0;
	m.guests_control = (flags & 1) != 0;
	m.guests_play = (flags & 2) != 0;
	m.dj = r.ok() && r.remaining() > 0 ? r.U8() : 0;
	if(r.ok() && r.remaining() >= 10)
	{
		if(!ReadBlobRef(r, m.list))
			return false;
		m.jam = r.ok() && r.remaining() > 0 ? r.Str8() : std::string();
	}
	if(!r.ok() || m.title.size() > kMusicTextMax || m.artist.size() > kMusicTextMax || m.album.size() > kMusicTextMax)
		return false;
	// What a newer host adds after this is read by apps that know it
	if(m.kind > kMusicFiles)
		m.kind = kMusicNone;
	return true;
}

std::string TruncateUtf8(const std::string &s, size_t max)
{
	if(s.size() <= max)
		return s;
	size_t end = max;
	// Back to the first byte of the character that would be cut
	while(end > 0 && (static_cast<uint8_t>(s[end]) & 0xc0) == 0x80)
		end--;
	return s.substr(0, end);
}

std::string PlainName(const std::string &name)
{
	std::string out;
	for(char c : name)
	{
		if(c == '<')
			out += "\xe2\x80\xb9";
		else if(c == '>')
			out += "\xe2\x80\xba";
		else if(static_cast<unsigned char>(c) >= 0x20 && c != 0x7f)
			out.push_back(c);
	}
	return TruncateUtf8(out, kMaxNameLength);
}

void WriteChatMessage(ByteWriter &w, const ChatMessage &m)
{
	w.U32(m.seq);
	w.U32(m.up_id);
	w.U8(m.slot);
	w.U8(m.flags);
	w.U64(m.time_ms);
	w.Str8(TruncateUtf8(m.name, kMaxNameLength));
	w.Str16(TruncateUtf8(m.text, kMaxChatText));
	w.U8(m.embed.Valid() ? 1 : 0);
	if(m.embed.Valid())
	{
		w.Str16(TruncateUtf8(m.embed.url, kMaxChatUrl));
		w.Str8(TruncateUtf8(m.embed.site, kMaxChatSite));
		w.Str8(TruncateUtf8(m.embed.title, kMaxChatTitle));
		w.Str16(TruncateUtf8(m.embed.description, kMaxChatDescription));
		WriteBlobRef(w, m.embed.image);
	}
	// Last, so that versions without replies read the rest as before
	w.U32(m.reply);
}

bool ReadChatMessage(ByteReader &r, ChatMessage &m)
{
	m.seq = r.U32();
	m.up_id = r.U32();
	m.slot = r.U8();
	m.flags = r.U8();
	m.time_ms = r.U64();
	m.name = r.Str8();
	m.text = r.Str16();
	uint8_t has_embed = r.U8();
	if(!r.ok() || m.name.size() > kMaxNameLength || m.text.size() > kMaxChatText)
		return false;
	m.name = PlainName(m.name);
	m.embed = ChatEmbed();
	m.reply = 0;
	if(has_embed)
	{
		m.embed.url = r.Str16();
		m.embed.site = r.Str8();
		m.embed.title = r.Str8();
		m.embed.description = r.Str16();
		if(!r.ok() || !ReadBlobRef(r, m.embed.image))
			return false;
		if(m.embed.url.empty() || m.embed.url.size() > kMaxChatUrl || m.embed.site.size() > kMaxChatSite
				|| m.embed.title.size() > kMaxChatTitle || m.embed.description.size() > kMaxChatDescription
				|| m.embed.image.size > kMaxChatImageSize)
			return false;
	}
	else if(m.text.empty())
		return false;
	// The message it answers, from versions that have replies
	if(r.remaining() >= 4)
		m.reply = r.U32();
	return true;
}

// ------------------------------------------------------------------ pictures

void WritePictureRequest(ByteWriter &w, const PictureRequest &p)
{
	w.U8(static_cast<uint8_t>(p.choice));
	w.U8(p.flags);
}

bool ReadPictureRequest(ByteReader &r, PictureRequest &p)
{
	const uint8_t choice = r.U8();
	const uint8_t flags = r.U8();
	if(!r.ok() || choice > static_cast<uint8_t>(PictureChoice::Smaller))
		return false;
	p.choice = static_cast<PictureChoice>(choice);
	p.flags = flags;
	return true;
}

static void WritePictureFormat(ByteWriter &w, const PictureFormat &f)
{
	w.U8(static_cast<uint8_t>(f.codec));
	w.U16(f.width);
	w.U16(f.height);
	w.U8(f.fps);
	w.U32(f.kbps);
}

static bool ReadPictureFormat(ByteReader &r, PictureFormat &f)
{
	const uint8_t codec = r.U8();
	f.width = r.U16();
	f.height = r.U16();
	f.fps = r.U8();
	f.kbps = r.U32();
	if(!r.ok() || codec > static_cast<uint8_t>(VideoCodec::H265Hdr))
		return false;
	f.codec = static_cast<VideoCodec>(codec);
	return true;
}

void WritePictureState(ByteWriter &w, const PictureState &s)
{
	w.U8(static_cast<uint8_t>(s.choice));
	w.U8(static_cast<uint8_t>(s.step));
	w.U8(static_cast<uint8_t>(s.target));
	w.U8(static_cast<uint8_t>(s.reason));
	w.U8(s.flags);
	w.U32(s.retry_ms);
	WritePictureFormat(w, s.original);
	WritePictureFormat(w, s.smaller);
}

bool ReadPictureState(ByteReader &r, PictureState &s)
{
	const uint8_t choice = r.U8();
	const uint8_t step = r.U8();
	const uint8_t target = r.U8();
	const uint8_t reason = r.U8();
	s.flags = r.U8();
	s.retry_ms = r.U32();
	if(!r.ok() || choice > static_cast<uint8_t>(PictureChoice::Smaller) || step >= kPictureSteps || target >= kPictureSteps)
		return false;
	if(!ReadPictureFormat(r, s.original) || !ReadPictureFormat(r, s.smaller))
		return false;
	s.choice = static_cast<PictureChoice>(choice);
	s.step = static_cast<PictureStep>(step);
	s.target = static_cast<PictureStep>(target);
	// A reason of a later version reads as the one that says least
	s.reason = reason > kPictureReasonLast ? PictureReason::Chosen : static_cast<PictureReason>(reason);
	return true;
}

void WriteNewKey(ByteWriter &w, const NewKey &k)
{
	w.U32(k.number);
	w.Bytes(k.secret.data(), k.secret.size());
}

bool ReadNewKey(ByteReader &r, NewKey &k)
{
	k = NewKey();
	k.number = r.U32();
	r.Bytes(k.secret.data(), k.secret.size());
	return r.ok() && k.number != 0;
}

void SmallerPictureSize(uint16_t width, uint16_t height, uint16_t &out_width, uint16_t &out_height)
{
	if(!width || !height)
	{
		width = 1920;
		height = 1080;
	}
	// 720 lines, or 540 for a picture that has no more than 720 already; never more than it has
	unsigned lines = height > 720 ? 720 : 540;
	lines = std::min<unsigned>(lines, height) & ~1u;
	unsigned columns = static_cast<unsigned>(std::lround(static_cast<double>(lines) * width / height));
	columns = std::max(16u, (columns + 8) & ~15u);
	out_width = static_cast<uint16_t>(std::min<unsigned>(columns, 0xfff0));
	out_height = static_cast<uint16_t>(std::max(16u, lines));
}

uint32_t SmallerPictureKbps(uint16_t width, uint16_t height, uint8_t fps)
{
	const double pixels = static_cast<double>(width) * height * std::max<unsigned>(10, fps ? fps : 60);
	const double base = 1280.0 * 720.0 * 60.0;
	const double kbps = 4500.0 * std::pow(pixels / base, 0.8);
	return static_cast<uint32_t>(std::clamp(std::lround(kbps), 1500L, 6000L));
}

VideoCodec CodecOfConfig(const uint8_t *data, size_t size, VideoCodec fallback)
{
	for(size_t i = 0; data && i + 3 < size; i++)
	{
		if(data[i] != 0 || data[i + 1] != 0 || data[i + 2] != 1)
			continue;
		const uint8_t nal = data[i + 3];
		// The two never meet: an H.265 VPS (0x40) is no H.264 type 7 or 8, an H.264 SPS (0x67) no H.265 32..34
		const unsigned h264 = nal & 0x1f;
		const unsigned h265 = (nal >> 1) & 0x3f;
		if(h264 == 7 || h264 == 8)
			return VideoCodec::H264;
		if(h265 >= 32 && h265 <= 34)
			return fallback == VideoCodec::H265Hdr ? VideoCodec::H265Hdr : VideoCodec::H265;
		return fallback;
	}
	return fallback;
}

bool RoomAtTheDoor(const std::vector<AtTheDoor> &waiting, const std::string &network, uint64_t now_ms, size_t &goes)
{
	goes = waiting.size();
	std::map<std::string, size_t> from;
	size_t most = 0;
	for(const AtTheDoor &w : waiting)
		most = std::max(most, ++from[w.network]);
	const size_t own = from[network];
	const bool own_full = own >= kMaxKnocksPerNetwork;
	if(!own_full && waiting.size() < kMaxKnocks)
		return true;
	// One goes for it: of those from where most come, if that is clearly more than from here, else one
	// that has stopped knocking. Of these, the one not heard of for the longest. Whoever goes on
	// knocking keeps the place otherwise, so that the host can answer; the newcomer asks again soon.
	const bool from_most = !own_full && most >= own + 2;
	for(size_t i = 0; i < waiting.size(); i++)
	{
		const AtTheDoor &w = waiting[i];
		if(own_full ? w.network != network : from_most && from[w.network] != most)
			continue;
		if(!from_most && now_ms < w.last_ms + kKnockQuietMs)
			continue;
		if(goes == waiting.size() || w.last_ms < waiting[goes].last_ms)
			goes = i;
	}
	return goes < waiting.size();
}

} // namespace coplay
