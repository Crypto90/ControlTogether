// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <coplay/tryroom.h>

#include <algorithm>
#include <chrono>
#include <cstring>

namespace coplay {

// Made from assets/try.bin by the build (CMakeLists.txt)
extern const unsigned char kTryClipData[];
extern const size_t kTryClipSize;

/** How often the room looks at who is in. */
static const auto kLookEvery = std::chrono::milliseconds(250);
/** A page that does not report its pictures: it gets them, and nothing is wrong, after this long. */
static const uint64_t kSilentPictureMs = 3000;
static const size_t kMaxClipItem = 1024 * 1024;

static uint64_t SteadyMs()
{
	return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count());
}

bool ReadTryClip(const uint8_t *data, size_t size, TryClip &clip)
{
	static const char kMagic[] = "CTTRY1";
	const size_t magic = sizeof(kMagic) - 1;
	if(!data || size < magic + 5 || std::memcmp(data, kMagic, magic) != 0)
		return false;
	TryClip out;
	out.width = static_cast<uint16_t>(data[magic] << 8 | data[magic + 1]);
	out.height = static_cast<uint16_t>(data[magic + 2] << 8 | data[magic + 3]);
	out.fps = data[magic + 4];
	size_t pos = magic + 5;
	while(pos < size)
	{
		if(size - pos < 5)
			return false;
		const uint8_t what = data[pos];
		const size_t length = static_cast<size_t>(data[pos + 1]) << 24 | static_cast<size_t>(data[pos + 2]) << 16
			| static_cast<size_t>(data[pos + 3]) << 8 | data[pos + 4];
		pos += 5;
		if(length > kMaxClipItem || length > size - pos)
			return false;
		std::vector<uint8_t> bytes(data + pos, data + pos + length);
		pos += length;
		if(what == 0)
			out.config = std::move(bytes);
		else if(what == 1 || what == 2)
			out.pictures.push_back({ what == 1, std::move(bytes) });
		else if(what == 3)
			out.sound.push_back(std::move(bytes));
		// Anything else is of a newer version and left out
	}
	if(!out.width || !out.height || !out.fps || out.config.empty() || out.pictures.empty() || !out.pictures.front().key)
		return false;
	clip = std::move(out);
	return true;
}

const TryClip &BuiltInTryClip()
{
	static const TryClip clip = [] {
		TryClip c;
		ReadTryClip(kTryClipData, kTryClipSize, c);
		return c;
	}();
	return clip;
}

/**
 * The address without its port, as bytes: 4 or 16, or 0 for none.
 * @param port whether one follows. A browser's comes from the WebRTC library, which writes an IPv6
 *        address and its port without brackets ("2001:db8::7:50000"): the last part is the port then
 */
static size_t AddressBytes(const std::string &text, bool port, uint8_t out[16])
{
	std::string host = text;
	if(!host.empty() && host.front() == '[')
	{
		const size_t end = host.find(']');
		host = end == std::string::npos ? std::string() : host.substr(1, end - 1);
	}
	else if(port && host.find(':') != std::string::npos)
		host = host.substr(0, host.rfind(':'));
	// "fe80::1%en0": which network card it is does not matter here
	host = host.substr(0, host.find('%'));
	Address address;
	return !host.empty() && ParseAddress(host, 1, address) ? address.Bytes(out) : 0;
}

TryWay TryWayOf(const std::string &address, GuestRoute route, const std::string &own_public, const std::string &own_ipv6)
{
	if(route == GuestRoute::Relay || route == GuestRoute::BrowserRelay)
		return TryWay::Relay;
	uint8_t a[16], own[16];
	const size_t size = AddressBytes(address, true, a);
	if(!size)
		return TryWay::Unknown;
	if(size == 4)
	{
		const bool inside = a[0] == 10 || a[0] == 127 || (a[0] == 172 && a[1] >= 16 && a[1] < 32) || (a[0] == 192 && a[1] == 168)
			|| (a[0] == 169 && a[1] == 254);
		// Out through the own router and in again: still the own network
		if(inside || (AddressBytes(own_public, true, own) == 4 && std::memcmp(a, own, 4) == 0))
			return TryWay::SameNetwork;
		return TryWay::Internet;
	}
	static const uint8_t kLoopback[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };
	if((a[0] == 0xfe && (a[1] & 0xc0) == 0x80) || (a[0] & 0xfe) == 0xfc || std::memcmp(a, kLoopback, 16) == 0)
		return TryWay::SameNetwork;
	// The same network has the same first half
	if(AddressBytes(own_ipv6, false, own) == 16 && std::memcmp(a, own, 8) == 0)
		return TryWay::SameNetwork;
	return TryWay::Internet;
}

TryCard TryCardFor(const TryState &s, const ReachFacts &facts)
{
	const std::string here = facts.device ? "this device" : "this computer";
	// A phone that hosts needs another one, or a computer, to join it
	const std::string who = facts.device ? "Your other device" : "Your phone";
	TryCard card;
	if(s.came)
	{
		card.checks = {
			{ s.way == TryWay::Internet ? "Joined over the internet" : s.way == TryWay::Relay ? "Joined through the relay"
				: s.way == TryWay::SameNetwork ? "Joined through your own network" : "Joined", true },
			{ "Picture and sound arrive", s.picture },
			{ "Its buttons arrive here", s.buttons },
		};
		if(!s.Works())
		{
			card.kind = "here";
			card.title = who + " is in";
			card.text = s.picture ? "Now press any button on its screen." : "The test picture is on its way.";
		}
		else if(s.way == TryWay::SameNetwork)
		{
			card.kind = "home";
			card.title = "It works in your own network";
			card.text = std::string("To try the way a friend comes, switch off Wi-Fi on ") + (facts.device ? "the other phone" : "your phone") + " and open the link again.";
		}
		else
		{
			card.kind = "works";
			card.title = "It works: your friends can get in";
			card.text = who + " saw the test picture, and its buttons arrived here. A friend comes in the same way.";
		}
		return card;
	}
	if(s.unreached)
	{
		ReachFacts own = facts;
		own.own_phone = true;
		card.kind = "failed";
		card.title = who + " could not get in";
		card.text = "It found " + here + ", but could not connect. Mobile networks are the hardest case: a friend at home often gets in "
			"all the same. What helps:";
		card.steps = FriendUnreachedSteps(own);
		return card;
	}
	if(s.offline)
	{
		card.kind = "offline";
		card.title = "The internet does not answer";
		card.text = "The meeting point, through which friends find you, could not be reached. Check the connection of " + here + ".";
		return card;
	}
	card.kind = "scan";
	card.title = "Be your own first friend";
	if(facts.device)
	{
		card.text = "No game and no friend needed. A test picture runs here, and another phone or a computer of yours joins it as a friend would.";
		card.steps = {
			{ "Take another phone and switch off its Wi-Fi", "Then it comes over the internet, like a friend." },
			{ "Scan the code with its camera", "Or open the link on a computer." },
			{ "Press Join, then any button on its screen", "" },
		};
		return card;
	}
	card.text = "No console, no game and no friend needed. A test picture runs here, and your phone joins it as a friend would.";
	card.steps = {
		{ "Switch off Wi-Fi on your phone", "Then it comes over the internet, like a friend." },
		{ "Scan the code with its camera", "" },
		{ "Press Join, then any button on its screen", "" },
	};
	return card;
}

TryRoom::TryRoom(const TryConfig &c, std::function<void()> changed) : config(c), on_changed(std::move(changed))
{
}

TryRoom::~TryRoom()
{
	Stop();
}

bool TryRoom::Start(std::string *error)
{
	if(host)
		return true;
	const TryClip &clip = BuiltInTryClip();
	if(clip.pictures.empty() || !config.meet.Enabled() || config.page_url.empty())
	{
		if(error)
			*error = clip.pictures.empty() ? "The test picture is missing." : "This needs the meeting point, which is switched off.";
		return false;
	}
	secret = GenerateSecret();
	own_ipv6 = GuessGlobalIPv6Address();
	HostConfig c;
	c.secret = secret;
	c.name = config.name.empty() ? "Your test" : config.name;
	// A phone that comes back (Wi-Fi off) may be in again before the first one is gone
	c.max_guests = 2;
	c.meet = config.meet;
	c.meet.trying = true;
	c.relay = config.relay;
	c.relay_fallback = config.relay_fallback;
	c.web.enabled = true;
	c.web.stun_servers = config.meet.stun_servers;
	c.web_factory = config.web_factory;
	HostCallbacks cb;
	cb.on_keyframe_needed = [this] { want_key = true; };
	cb.on_friend_unreached = [this] { unreached = true; };
	cb.on_input_changed = [this] {
		if(pressed || !host)
			return;
		for(const PlayerInput &p : host->Inputs().players)
			if(p.slot && (p.buttons || p.l2 || p.r2))
				pressed = true;
	};
	// The ports a session has; when something else is on them, any free one
	for(const bool own_ports : { true, false })
	{
		c.port = own_ports ? config.port : 0;
		c.web.port = own_ports ? config.web_port : 0;
		host = std::make_unique<Host>(c, cb);
		if(host->Start(error))
		{
			web_port = c.web.port;
			break;
		}
		host.reset();
		if(!config.port && !config.web_port)
			break;
	}
	if(!host)
		return false;
	StreamInfo info;
	info.codec = VideoCodec::H264;
	info.width = clip.width;
	info.height = clip.height;
	info.fps = clip.fps;
	info.ps5 = true;
	info.source = GameSource::Computer;
	host->SetStreamInfo(info);
	AudioHeader audio;
	audio.valid = true;
	audio.channels = 2;
	audio.bits = 16;
	audio.rate = 48000;
	audio.frame_size = 480;
	host->SetAudioHeader(audio);
	stop = false;
	thread = std::thread(&TryRoom::Run, this);
	return true;
}

void TryRoom::Stop()
{
	stop = true;
	if(thread.joinable())
		thread.join();
	if(host)
		host->Stop();
	host.reset();
}

TryState TryRoom::State()
{
	std::lock_guard<std::mutex> lock(mutex);
	return state;
}

uint16_t TryRoom::Port() const
{
	return host ? host->Port() : 0;
}

/** Who is in, and what they get. */
void TryRoom::Look()
{
	TryState now = State();
	if(now.link.empty() && host->WebGuestsOn())
		now.link = WebInviteLink(config.page_url, secret, config.link_meet, config.link_stun, config.name, std::string());
	const HostReach reach = host->Reach();
	now.offline = reach.meet == MeetState::Failed && !now.came;
	const std::vector<GuestInfo> guests = host->Guests();
	if(!guests.empty())
	{
		// The one who came last
		const GuestInfo &g = guests.back();
		if(g.slot != slot || g.address != came_from)
		{
			slot = g.slot;
			came_from = g.address;
			since_ms = SteadyMs();
			pressed = false;
			now.picture = now.buttons = false;
			now.way = TryWay::Unknown;
		}
		now.came = true;
		now.unreached = false;
		unreached = false;
		for(const GuestStatsInfo &s : host->GuestStats())
		{
			if(s.slot != g.slot)
				continue;
			now.way = TryWayOf(g.address, s.route, reach.public_address, own_ipv6);
			const bool shown = s.have_report && ((s.report.shown_fps_x10 != kStatUnknown16 && s.report.shown_fps_x10 > 0)
				|| (s.report.shown_fps_x10 == kStatUnknown16 && s.report.fps_x10 != kStatUnknown16 && s.report.fps_x10 > 0));
			if(shown || (!s.reports && s.video && s.rtt_ms && SteadyMs() - since_ms > kSilentPictureMs))
				now.picture = true;
		}
		now.buttons = now.buttons || pressed;
	}
	else
	{
		slot = 0;
		came_from.clear();
		now.unreached = now.unreached || unreached;
		// A try that failed after one that worked halfway, or only at home (Wi-Fi off now): what helps is the news
		if(now.unreached && (!now.Works() || now.way == TryWay::SameNetwork))
			now.came = false;
	}
	bool news;
	{
		std::lock_guard<std::mutex> lock(mutex);
		news = !(now == state);
		state = now;
	}
	if(news && on_changed)
		on_changed();
}

void TryRoom::Run()
{
	using clock = std::chrono::steady_clock;
	const TryClip &clip = BuiltInTryClip();
	host->PushVideo(clip.config.data(), clip.config.size(), 0, false);
	const auto frame = std::chrono::microseconds(1000000 / clip.fps);
	const auto tone = std::chrono::milliseconds(10);
	auto next_frame = clock::now(), next_tone = next_frame, next_look = next_frame;
	size_t picture = 0, sound = 0;
	while(!stop)
	{
		const auto now = clock::now();
		// After a pause (the computer slept) it goes on from now instead of catching up
		if(now - next_frame > std::chrono::seconds(1))
			next_frame = next_tone = now;
		while(now >= next_frame)
		{
			// Somebody needs a key frame: on from the next one (there is one for each second)
			if(want_key.exchange(false))
			{
				for(size_t i = 0; i < clip.pictures.size() && !clip.pictures[picture].key; i++)
					picture = (picture + 1) % clip.pictures.size();
			}
			const TryClip::Picture &p = clip.pictures[picture];
			host->PushVideo(p.data.data(), p.data.size(), 0, false);
			picture = (picture + 1) % clip.pictures.size();
			next_frame += frame;
		}
		while(!clip.sound.empty() && now >= next_tone)
		{
			const std::vector<uint8_t> &s = clip.sound[sound];
			host->PushAudio(s.data(), s.size());
			sound = (sound + 1) % clip.sound.size();
			next_tone += tone;
		}
		if(now >= next_look)
		{
			Look();
			next_look = now + kLookEvery;
		}
		std::this_thread::sleep_until(std::min({ next_frame, clip.sound.empty() ? next_frame : next_tone, next_look }));
	}
}

} // namespace coplay
