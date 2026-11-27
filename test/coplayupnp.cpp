// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Opening the ports on the router while sharing (gui/src/coplayupnp.cpp).
//
// Without arguments: what needs no router (addresses, which ones are not of the internet,
// leases and their renewal, what is one of the app's own forwardings).
//
//   build/gui/coplayupnp-test
//
// With --router: against a stand-in router that test/upnp/fake_igd.py runs on this machine's
// loopback interface, and that script checks what the router was asked. It prints the status
// as lines of key=value. Never against a real router: the search goes out on the given
// interface only, and only a router under the given address is used.
//
//   python3 test/upnp/fake_igd.py build/gui/coplayupnp-test

#include "coplayupnp.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

static int checks = 0;
static int failed = 0;

static void Check(const char *what, bool good)
{
	checks++;
	if(good)
		return;
	failed++;
	std::printf("FAILED: %s\n", what);
}

static void TestAddresses()
{
	uint8_t a[4] = { 0 };
	Check("an address is read", CoPlayPortMapping::ParseIPv4("192.168.1.20", a) && a[0] == 192 && a[1] == 168 && a[2] == 1 && a[3] == 20);
	Check("the lowest and the highest", CoPlayPortMapping::ParseIPv4("0.0.0.0", a) && CoPlayPortMapping::ParseIPv4("255.255.255.255", a) && a[3] == 255);
	const char *bad[] = { "", "1.2.3", "1.2.3.4.5", "256.1.1.1", "1.2.3.4 ", " 1.2.3.4", "1..3.4", "1.2.3.", ".1.2.3",
		"1.2.3.4x", "-1.2.3.4", "+1.2.3.4", "1.2.3.0004", "a.b.c.d", "::1", "2001:db8::1", "1.2.3.4:9410" };
	for(const char *text : bad)
	{
		std::string what = std::string("not an address: \"") + text + "\"";
		Check(what.c_str(), !CoPlayPortMapping::ParseIPv4(text, a));
	}

	const char *inside[] = { "10.0.0.1", "10.255.255.255", "172.16.0.1", "172.31.255.254", "192.168.0.1", "192.168.178.1",
		"100.64.0.1", "100.127.255.254", "192.0.0.2", "169.254.10.10", "127.0.0.1", "0.0.0.0" };
	for(const char *text : inside)
	{
		std::string what = std::string("not of the internet: ") + text;
		Check(what.c_str(), CoPlayPortMapping::IsPrivateAddress(text));
	}
	const char *outside[] = { "1.2.3.4", "8.8.8.8", "172.15.255.255", "172.32.0.1", "192.167.1.1", "192.169.1.1",
		"100.63.255.255", "100.128.0.1", "192.0.1.1", "169.253.1.1", "11.0.0.1", "203.0.113.7", "93.184.216.34" };
	for(const char *text : outside)
	{
		std::string what = std::string("of the internet: ") + text;
		Check(what.c_str(), !CoPlayPortMapping::IsPrivateAddress(text));
	}
	// Nothing known about what is no IPv4 address: the ports are asked for all the same
	Check("empty is not called private", !CoPlayPortMapping::IsPrivateAddress(""));
	Check("IPv6 is not called private", !CoPlayPortMapping::IsPrivateAddress("fd00::1"));
	Check("rubbish is not called private", !CoPlayPortMapping::IsPrivateAddress("10.0.0.1.5"));
}

static void TestLeases()
{
	Check("an hour is renewed after half an hour", CoPlayPortMapping::RenewAfterS(3600, 0) == 1800);
	Check("a router that keeps it as asked", CoPlayPortMapping::RenewAfterS(3600, 3600) == 1800);
	Check("a router that says it keeps it longer", CoPlayPortMapping::RenewAfterS(3600, 7200) == 1800);
	Check("a router that keeps it for ten minutes", CoPlayPortMapping::RenewAfterS(3600, 600) == 300);
	Check("a router that claims a few seconds is not asked every few seconds", CoPlayPortMapping::RenewAfterS(3600, 4) == 30);
	Check("one without an end is never renewed", CoPlayPortMapping::RenewAfterS(0, 0) == 0);
	Check("nor when the router names a lease", CoPlayPortMapping::RenewAfterS(0, 600) == 0);
	Check("a short lease (tests) is renewed at half", CoPlayPortMapping::RenewAfterS(4, 0) == 2);
	Check("the shortest lease still waits a second", CoPlayPortMapping::RenewAfterS(1, 0) == 1);

	Check("725 says only leases without an end", CoPlayPortMapping::TryWithoutLease(725));
	Check("older routers say 402", CoPlayPortMapping::TryWithoutLease(402));
	Check("or 501", CoPlayPortMapping::TryWithoutLease(501));
	Check("a conflict is no reason to try again", !CoPlayPortMapping::TryWithoutLease(718));
	Check("nor not being allowed", !CoPlayPortMapping::TryWithoutLease(606));
	Check("nor no answer at all", !CoPlayPortMapping::TryWithoutLease(-3));
	Check("nor success", !CoPlayPortMapping::TryWithoutLease(0));

	Check("the app's own forwarding", CoPlayPortMapping::IsOwnDescription("ControlTogether", "ControlTogether"));
	Check("the app's own with more after it", CoPlayPortMapping::IsOwnDescription("ControlTogether (browsers)", "ControlTogether"));
	Check("somebody else's", !CoPlayPortMapping::IsOwnDescription("my forward", "ControlTogether"));
	Check("one from before the rename (0.9.0)", CoPlayPortMapping::IsOwnDescription("PSRemotePlayTogether (browsers)", "ControlTogether"));
	Check("a shorter one", !CoPlayPortMapping::IsOwnDescription("Control", "ControlTogether"));
	Check("nothing is own with no description of one's own", !CoPlayPortMapping::IsOwnDescription("", ""));
}

static void TestWithoutRouter()
{
	// Closing what was never opened, and opening nothing, ask no router and say nothing
	int changes = 0;
	{
		CoPlayPortMapping mapping([&changes] { changes++; });
		mapping.Close();
		mapping.Open({});
		mapping.Open({ 0 });
		Check("nothing asked for", mapping.GetStatus().state == CoPlayPortMapping::State::Off);
	}
	Check("and nothing said", changes == 0);
}

static const char *StateName(CoPlayPortMapping::State s)
{
	switch(s)
	{
		case CoPlayPortMapping::State::Off: return "off";
		case CoPlayPortMapping::State::Working: return "working";
		case CoPlayPortMapping::State::Done: return "done";
	}
	return "?";
}

static const char *ProblemName(CoPlayPortMapping::Problem p)
{
	switch(p)
	{
		case CoPlayPortMapping::Problem::None: return "none";
		case CoPlayPortMapping::Problem::NoRouter: return "no-router";
		case CoPlayPortMapping::Problem::NoPublicAddress: return "no-public-address";
	}
	return "?";
}

static const char *OutcomeName(CoPlayPortMapping::Outcome o)
{
	switch(o)
	{
		case CoPlayPortMapping::Outcome::Waiting: return "waiting";
		case CoPlayPortMapping::Outcome::Opened: return "opened";
		case CoPlayPortMapping::Outcome::Forwarded: return "forwarded";
		case CoPlayPortMapping::Outcome::Taken: return "taken";
		case CoPlayPortMapping::Outcome::Refused: return "refused";
	}
	return "?";
}

static void Print(const CoPlayPortMapping::Status &s)
{
	std::printf("state=%s problem=%s lan=%s external=%s router=%s renewals=%u\n", StateName(s.state), ProblemName(s.problem),
		s.lan_address.c_str(), s.external_address.c_str(), s.router.c_str(), static_cast<unsigned>(s.renewals));
	for(const CoPlayPortMapping::PortResult &p : s.ports)
		std::printf("port=%u outcome=%s lease=%u other=%s error=%d\n", static_cast<unsigned>(p.port), OutcomeName(p.outcome),
			static_cast<unsigned>(p.lease_s), p.other.c_str(), p.error);
	std::fflush(stdout);
}

static bool WaitFor(const CoPlayPortMapping &mapping, int timeout_ms, bool (*done)(const CoPlayPortMapping::Status &, unsigned), unsigned arg)
{
	const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
	while(std::chrono::steady_clock::now() < end)
	{
		if(done(mapping.GetStatus(), arg))
			return true;
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
	}
	return done(mapping.GetStatus(), arg);
}

/**
 * --router INTERFACE PREFIX [--lease S] [--renewals N] [--hold S] [--ports A,B] [--leave] [--url URL]
 *   --renewals N  waits until the leases were renewed N times
 *   --hold S      then waits S seconds more
 *   --leave       ends the program without Close(), as an app that quits in the middle of a session
 */
static int RunAgainstRouter(int argc, char **argv)
{
	CoPlayPortMapping::Options options;
	options.search_interface = argv[2];
	options.router_prefix = argv[3];
	options.search_ms = 1000;
	unsigned renewals = 0;
	int hold_s = 0;
	bool leave = false;
	std::vector<uint16_t> ports = { 9410, 9411 };
	for(int i = 4; i < argc; i++)
	{
		const std::string a = argv[i];
		if(a == "--lease" && i + 1 < argc)
			options.lease_s = static_cast<uint32_t>(std::atoi(argv[++i]));
		else if(a == "--renewals" && i + 1 < argc)
			renewals = static_cast<unsigned>(std::atoi(argv[++i]));
		else if(a == "--hold" && i + 1 < argc)
			hold_s = std::atoi(argv[++i]);
		else if(a == "--url" && i + 1 < argc)
			options.router_url = argv[++i];
		else if(a == "--leave")
			leave = true;
		else if(a == "--ports" && i + 1 < argc)
		{
			ports.clear();
			std::string list = argv[++i];
			size_t at = 0;
			while(at <= list.size())
			{
				size_t comma = list.find(',', at);
				if(comma == std::string::npos)
					comma = list.size();
				ports.push_back(static_cast<uint16_t>(std::atoi(list.substr(at, comma - at).c_str())));
				at = comma + 1;
			}
		}
		else
		{
			std::fprintf(stderr, "unknown argument %s\n", a.c_str());
			return 2;
		}
	}
	if(options.router_prefix.empty())
	{
		std::fprintf(stderr, "a router prefix is needed, so that no real router is ever asked\n");
		return 2;
	}

	// Made on the heap: --leave never takes it apart, as a session the app does not end before it quits
	auto *mapping = new CoPlayPortMapping([] {}, options);
	mapping->Open(ports);
	const bool answered = WaitFor(*mapping, 15000, [](const CoPlayPortMapping::Status &s, unsigned) {
		return s.state == CoPlayPortMapping::State::Done;
	}, 0);
	Print(mapping->GetStatus());
	if(!answered)
	{
		std::printf("no answer in time\n");
		return 1;
	}
	if(renewals)
	{
		const int timeout_ms = static_cast<int>((options.lease_s + 2) * renewals * 1000 + 5000);
		const bool renewed = WaitFor(*mapping, timeout_ms, [](const CoPlayPortMapping::Status &s, unsigned n) {
			return s.renewals >= n;
		}, renewals);
		Print(mapping->GetStatus());
		if(!renewed)
		{
			std::printf("not renewed in time\n");
			return 1;
		}
	}
	if(hold_s > 0)
	{
		std::this_thread::sleep_for(std::chrono::seconds(hold_s));
		Print(mapping->GetStatus());
	}
	if(leave)
	{
		// What the program does at its end takes the forwardings back
		std::printf("leaving\n");
		std::fflush(stdout);
		return 0;
	}
	delete mapping; // takes them back
	std::printf("closed\n");
	std::fflush(stdout);
	return 0;
}

int main(int argc, char **argv)
{
	if(argc >= 4 && std::strcmp(argv[1], "--router") == 0)
		return RunAgainstRouter(argc, argv);
	if(argc != 1)
	{
		std::fprintf(stderr, "usage: %s [--router INTERFACE PREFIX [--lease S] [--renewals N] [--hold S] [--ports A,B] [--leave] [--url URL]]\n", argv[0]);
		return 2;
	}
	TestAddresses();
	TestLeases();
	TestWithoutRouter();
	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
