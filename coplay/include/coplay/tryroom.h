// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_TRYROOM_H
#define COPLAY_TRYROOM_H

/*
 * "Try it with your phone": the way a friend comes in, tried by the host alone. A
 * small room of its own with a test picture and sound (assets/try.bin: no console, no
 * game, no encoder), joined with one's own phone in a web browser through the same
 * meeting point, ports and relay as a friend would use. It says whether the phone got
 * in and which way, whether the picture arrives there and its buttons here, and if it
 * did not get in, what helps (reachhelp.h).
 *
 * The room has a key of its own: its link leads to no session, and is worth nothing
 * once the room is closed. The meeting point counts it as a try, not as a session.
 */

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "host.h"
#include "invite.h"
#include "reachhelp.h"

namespace coplay {

/** The test picture and sound, as it is sent. */
struct TryClip
{
	uint16_t width = 0;
	uint16_t height = 0;
	uint8_t fps = 0;
	/** The parameter sets, on their own. */
	std::vector<uint8_t> config;
	struct Picture
	{
		bool key = false;
		std::vector<uint8_t> data;
	};
	std::vector<Picture> pictures;
	/** Opus, 48 kHz in stereo, 10 ms each. */
	std::vector<std::vector<uint8_t>> sound;
};

/** Reads assets/try.bin (scripts/tryclip/make.py says how it is built). */
bool ReadTryClip(const uint8_t *data, size_t size, TryClip &clip);
/** The one built in. */
const TryClip &BuiltInTryClip();

/** Which way the phone came. */
enum class TryWay : uint8_t
{
	Unknown = 0,
	/** Through the own network: that says nothing about friends elsewhere. */
	SameNetwork = 1,
	Internet = 2,
	Relay = 3
};

/**
 * @param address the phone's as the host sees it ("203.0.113.7:50000")
 * @param own_public the host's own on the internet ("203.0.113.9:9410"), or empty
 * @param own_ipv6 one of its global IPv6 addresses, or empty
 */
TryWay TryWayOf(const std::string &address, GuestRoute route, const std::string &own_public, const std::string &own_ipv6);

struct TryState
{
	/** The link to open on the phone; empty until the room is open. */
	std::string link;
	/** A phone is in, or was (what it showed stays true). */
	bool came = false;
	TryWay way = TryWay::Unknown;
	bool picture = false;
	bool buttons = false;
	/** It found the room and could not get in. */
	bool unreached = false;
	/** The meeting point cannot be asked: no internet, most likely. */
	bool offline = false;

	bool Works() const { return came && picture && buttons; }
	bool operator==(const TryState &o) const
	{
		return link == o.link && came == o.came && way == o.way && picture == o.picture && buttons == o.buttons
			&& unreached == o.unreached && offline == o.offline;
	}
};

/** What the box says, in the same words in every app. */
struct TryCard
{
	/** "scan", "here", "works", "home", "failed" or "offline": which picture goes with it. */
	std::string kind;
	std::string title;
	std::string text;
	/** To do, one after the other ("scan"), or what helps ("failed"). */
	std::vector<HelpStep> steps;
	/** What has been seen so far ("here", "works", "home"). */
	std::vector<std::pair<std::string, bool>> checks;
};

TryCard TryCardFor(const TryState &state, const ReachFacts &facts);

struct TryConfig
{
	/** Whom the page says the invite is from. */
	std::string name;
	/** As for a session; must be Enabled(). */
	MeetConfig meet;
	/** What the link says about the meeting point and the STUN server (MeetUrlToInvite(), WebStunForLink()). */
	std::string link_meet;
	std::string link_stun;
	/** Where the page is served (WebUrlFromText()). */
	std::string page_url;
	/** The ports a session uses, so that what the router forwards counts; another is taken when one is in use. */
	uint16_t port = 0;
	uint16_t web_port = 0;
	RelayLink relay;
	bool relay_fallback = false;
	/** For tests. */
	WebGatewayFactory web_factory;
};

class TryRoom
{
	public:
		/** @param on_changed State() has news; from a thread of the room's own: hand it over and return */
		TryRoom(const TryConfig &config, std::function<void()> on_changed);
		/** Closes the room. */
		~TryRoom();
		TryRoom(const TryRoom &) = delete;
		TryRoom &operator=(const TryRoom &) = delete;

		bool Start(std::string *error);
		void Stop();
		TryState State();
		/** The port the room got, and the one browsers come in on (0: none fixed), for the router. */
		uint16_t Port() const;
		uint16_t WebPort() const { return web_port; }
		const Secret &Key() const { return secret; }

	private:
		void Run();
		void Look();

		TryConfig config;
		const std::function<void()> on_changed;
		Secret secret{};
		uint16_t web_port = 0;
		std::unique_ptr<Host> host;
		std::thread thread;
		std::atomic<bool> stop{false};
		std::atomic<bool> want_key{false};
		std::atomic<bool> pressed{false};
		std::atomic<bool> unreached{false};
		std::string own_ipv6;
		/** Who is in: another one starts the checks anew. */
		uint8_t slot = 0;
		uint64_t since_ms = 0;
		std::string came_from;

		std::mutex mutex;
		TryState state;
};

} // namespace coplay

#endif // COPLAY_TRYROOM_H
