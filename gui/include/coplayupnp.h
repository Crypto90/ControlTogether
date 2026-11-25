// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_COPLAYUPNP_H
#define CHIAKI_COPLAYUPNP_H

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

/**
 * Has the router forward the sharing port and the port for browsers to this computer
 * for as long as a session is shared (UPnP IGD, through miniupnpc), so that friends whose
 * own router is of the difficult kind get in without the host setting up a port
 * forwarding by hand. Many home routers let programs ask for that; on some it is off.
 *
 * Talking to a router takes seconds. All of it happens on one thread that exists for
 * nothing else, one request after the other, so that a forwarding is never taken back
 * after a later session has asked for it again. Each forwarding is asked for with a
 * lease and renewed before it runs out; it is taken back when sharing stops, when this
 * object goes, and when the program ends. A router that dies with the app forgets it by
 * itself once the lease is over.
 *
 * Nothing here touches a forwarding the router already has for another computer, or one
 * the user made by hand for this one.
 *
 * No Qt in here (test/coplayupnp.cpp runs it against a stand-in router).
 */
class CoPlayPortMapping
{
	public:
		enum class State
		{
			Off,     // not asked for, or closed again
			Working, // looking for the router or waiting for its answer
			Done     // the router has answered: see problem and ports
		};

		/** What stands in the way of every port at once. */
		enum class Problem
		{
			None,
			/** Nothing answered the search: the router has UPnP off, or has none. */
			NoRouter,
			/**
			 * The router's own address on the internet side is not one of the internet
			 * (external_address): it is behind the provider's network (carrier-grade NAT,
			 * DS-Lite) or behind another router. Forwarding on it cannot help, so nothing
			 * was asked for.
			 */
			NoPublicAddress
		};

		enum class Outcome
		{
			Waiting,
			/** The router forwards the port to this computer now, because the app asked. */
			Opened,
			/** It already did: forwarded by hand to this computer. Left as it is, never taken back. */
			Forwarded,
			/** The router forwards it to another computer already (other, if it said which). Left alone. */
			Taken,
			/** The router said no; error and detail say why. */
			Refused
		};

		struct PortResult
		{
			uint16_t port = 0;
			Outcome outcome = Outcome::Waiting;
			/** Taken: the address in the own network the router forwards the port to, if it said. */
			std::string other;
			/** Refused: the router's UPnP error code, or miniupnpc's own (negative). */
			int error = 0;
			std::string detail;
			/** Opened: the lease asked for in seconds; 0 the router only takes forwardings without an end. */
			uint32_t lease_s = 0;
		};

		struct Status
		{
			State state = State::Off;
			Problem problem = Problem::None;
			/** Where the router describes itself ("http://192.168.1.1:5000/rootDesc.xml"). */
			std::string router;
			/** This computer's address towards the router: where the ports lead. */
			std::string lan_address;
			/** The router's own address on the internet side, as it says; may be empty. */
			std::string external_address;
			std::vector<PortResult> ports;
			/** How often the leases have been renewed since Open(). */
			uint32_t renewals = 0;
		};

		struct Options
		{
			/** Seconds a forwarding lasts unless renewed. */
			uint32_t lease_s = 3600;
			/** How long routers have to answer the search, at most. */
			int search_ms = 2000;
			/** Search only through this network interface (an address or a name); empty: the system's choice. */
			std::string search_interface;
			/** A router's description to use instead of searching; usually empty. */
			std::string router_url;
			/** Only a router whose description lies under this address is used; empty: any. For tests. */
			std::string router_prefix;
			/** What the router's list of forwardings calls them. */
			std::string description = "PSRemotePlayTogether";
		};

		/**
		 * @param on_change called whenever GetStatus() has something new to say, on the
		 *        worker thread and while this object is busy: hand the news to your own
		 *        thread there and do nothing else, least of all call this object
		 */
		explicit CoPlayPortMapping(std::function<void()> on_change);
		CoPlayPortMapping(std::function<void()> on_change, const Options &options);
		/** Takes the forwardings back like Close(), without waiting for the router. */
		~CoPlayPortMapping();
		CoPlayPortMapping(const CoPlayPortMapping &) = delete;
		CoPlayPortMapping &operator=(const CoPlayPortMapping &) = delete;

		/**
		 * Asks the router to forward these UDP ports (the same number outside and in) to
		 * this computer. Returns at once; the outcome arrives through on_change. Does
		 * nothing while the ports of an earlier call are still wanted.
		 */
		void Open(const std::vector<uint16_t> &ports);
		/** Takes back what was opened. Returns at once. May be called from any thread. */
		void Close();
		Status GetStatus() const;

		// The parts that need no router, for the tests

		/** A dotted IPv4 address, nothing before or after it. */
		static bool ParseIPv4(const std::string &text, uint8_t out[4]);
		/**
		 * Whether a router with this address on its internet side cannot be reached from the
		 * internet: private networks, carrier-grade NAT (100.64/10), DS-Lite (192.0.0/24),
		 * self-assigned, loopback, 0.0.0.0. False for what is no IPv4 address.
		 */
		static bool IsPrivateAddress(const std::string &address);
		/**
		 * Seconds after which a forwarding is renewed: half its lease, the shorter one if the
		 * router says it keeps it for less than asked; 0 for a forwarding without an end.
		 */
		static uint32_t RenewAfterS(uint32_t asked_s, uint32_t router_says_s);
		/** Whether a router that refused a forwarding with a lease may take one without an end. */
		static bool TryWithoutLease(int upnp_error);
		/** Whether a description in the router's list is one of this app's own forwardings. */
		static bool IsOwnDescription(const std::string &description, const std::string &own);

		struct Shared;

	private:
		std::shared_ptr<Shared> shared;
};

#endif // CHIAKI_COPLAYUPNP_H
