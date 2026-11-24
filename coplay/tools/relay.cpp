// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// psrpt-relay: the relay a PSRemotePlayTogether host can run on a server of its
// own, for when the upload at home cannot carry the session to every guest
// (coplay/include/coplay/relay.h, docs/relay.md).
//
// On its first start it makes a key and prints it with the address it is
// reached under; the host pastes that key into the app.

#include <coplay/invite.h>
#include <coplay/relay.h>
#include <coplay/socket.h>
#include <coplay/stun.h>
#include <coplay/web.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#ifndef PSRPT_RELAY_VERSION
#define PSRPT_RELAY_VERSION ""
#endif

using namespace coplay;
namespace fs = std::filesystem;

static std::atomic<bool> g_stop{false};
static std::mutex g_print_mutex;

static void OnSignal(int)
{
	g_stop = true;
}

static std::string Clock()
{
	std::time_t t = std::time(nullptr);
	char buf[32];
	std::tm tm{};
#ifdef _WIN32
	localtime_s(&tm, &t);
#else
	localtime_r(&t, &tm);
#endif
	std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm);
	return buf;
}

static void Log(const std::string &line)
{
	std::lock_guard<std::mutex> lock(g_print_mutex);
	std::printf("%s  %s\n", Clock().c_str(), line.c_str());
	std::fflush(stdout);
}

static void Usage()
{
	std::printf(
		"psrpt-relay %s: the relay for PSRemotePlayTogether hosts.\n"
		"\n"
		"A host whose upload cannot carry the session to every guest sends it once to\n"
		"this relay, which serves all guests, in the app and in a web browser alike.\n"
		"\n"
		"Usage: psrpt-relay [options]\n"
		"\n"
		"  --port N        UDP port for the host and for guests in the app (default %u)\n"
		"  --web-port N    UDP port for guests in a web browser (default: the next one;\n"
		"                  0: no guests in a web browser)\n"
		"  --address NAME  the name or address this relay is reached under, for its key\n"
		"                  (default: this machine's address on the internet, as a STUN\n"
		"                  server sees it)\n"
		"  --data DIR      where the key is kept (default: $PSRPT_RELAY_DATA, else\n"
		"                  %s)\n"
		"  --new-key       make a new key: hosts with the old one cannot use the relay any more\n"
		"  --stun LIST     STUN servers, host:port separated by commas, or \"off\"\n"
		"  --max-guests N  guests at once, on their way in or in (default 64)\n"
		"  --print-key     print the key and stop\n"
		"  --version       print the version and stop\n"
		"\n"
		"See https://github.com/Crypto90/PSRemotePlayTogether/blob/main/docs/relay.md\n",
		PSRPT_RELAY_VERSION, static_cast<unsigned>(kDefaultPort),
#ifdef _WIN32
		"%APPDATA%\\psrpt-relay"
#else
		"~/.config/psrpt-relay"
#endif
	);
}

static fs::path DefaultDataDir()
{
	if(const char *env = std::getenv("PSRPT_RELAY_DATA"))
	{
		if(*env)
			return fs::path(env);
	}
#ifdef _WIN32
	if(const char *appdata = std::getenv("APPDATA"))
		return fs::path(appdata) / "psrpt-relay";
	return fs::path("psrpt-relay");
#else
	if(const char *xdg = std::getenv("XDG_CONFIG_HOME"))
	{
		if(*xdg)
			return fs::path(xdg) / "psrpt-relay";
	}
	if(const char *home = std::getenv("HOME"))
		return fs::path(home) / ".config" / "psrpt-relay";
	return fs::path(".psrpt-relay");
#endif
}

/** The relay's key from its file, or a new one written there. */
static bool LoadOrMakeKey(const fs::path &dir, bool renew, Key &key, bool &made, std::string &error)
{
	const fs::path file = dir / "relay.key";
	made = false;
	std::error_code ec;
	if(!renew && fs::exists(file, ec))
	{
		std::ifstream in(file);
		std::string text;
		std::getline(in, text);
		while(!text.empty() && (text.back() == '\r' || text.back() == ' ' || text.back() == '\n'))
			text.pop_back();
		if(!RelayKeyFromString(text, key))
		{
			error = "The key in " + file.string() + " is damaged. Start with --new-key to make a new one.";
			return false;
		}
		return true;
	}
	fs::create_directories(dir, ec);
	if(!RandomBytes(key.data(), key.size()))
	{
		error = "No random numbers available for a key";
		return false;
	}
	const std::string text = RelayKeyToString(key) + "\n";
	bool written = false;
#ifdef _WIN32
	{
		// %APPDATA% belongs to the user alone
		std::ofstream out(file, std::ios::trunc);
		out << text;
		written = static_cast<bool>(out);
	}
#else
	{
		// Whoever has the key can use the relay: nobody else may read it, not even for a moment
		const int fd = ::open(file.string().c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0600);
		if(fd >= 0)
		{
			written = ::fchmod(fd, 0600) == 0 && ::write(fd, text.data(), text.size()) == static_cast<ssize_t>(text.size());
			written = ::close(fd) == 0 && written;
		}
	}
#endif
	if(!written)
	{
		error = "Cannot write the key to " + file.string() + ". Name another folder with --data.";
		return false;
	}
	made = true;
	return true;
}

static bool ParsePort(const std::string &text, uint16_t &port, bool zero_ok)
{
	if(text.empty() || text.size() > 5 || text.find_first_not_of("0123456789") != std::string::npos)
		return false;
	long v = std::strtol(text.c_str(), nullptr, 10);
	if(v > 65535 || (v == 0 && !zero_ok))
		return false;
	port = static_cast<uint16_t>(v);
	return true;
}

static std::string Mbit(uint64_t bytes, double seconds)
{
	char buf[32];
	std::snprintf(buf, sizeof(buf), "%.1f", seconds > 0 ? static_cast<double>(bytes) * 8.0 / 1e6 / seconds : 0.0);
	return buf;
}

int main(int argc, char **argv)
{
	uint16_t port = kDefaultPort;
	int web_port = -1; // the next one
	std::string address;
	fs::path data_dir = DefaultDataDir();
	bool renew = false;
	bool print_only = false;
	std::string stun_text;
	size_t max_peers = 64;

	for(int i = 1; i < argc; i++)
	{
		std::string a = argv[i];
		auto value = [&](std::string &out) {
			if(i + 1 >= argc)
			{
				std::fprintf(stderr, "%s needs a value\n", a.c_str());
				return false;
			}
			out = argv[++i];
			return true;
		};
		std::string v;
		if(a == "--help" || a == "-h")
		{
			Usage();
			return 0;
		}
		else if(a == "--version")
		{
			std::printf("psrpt-relay %s (co-play protocol %u, relay protocol %u)\n", PSRPT_RELAY_VERSION,
				static_cast<unsigned>(kProtocolVersion), static_cast<unsigned>(kRelayVersion));
			return 0;
		}
		else if(a == "--port")
		{
			if(!value(v) || !ParsePort(v, port, false))
			{
				std::fprintf(stderr, "--port takes a port from 1 to 65535\n");
				return 2;
			}
		}
		else if(a == "--web-port")
		{
			uint16_t p = 0;
			if(!value(v) || !ParsePort(v, p, true))
			{
				std::fprintf(stderr, "--web-port takes a port from 0 to 65535\n");
				return 2;
			}
			web_port = p;
		}
		else if(a == "--address")
		{
			if(!value(address))
				return 2;
		}
		else if(a == "--data")
		{
			if(!value(v))
				return 2;
			data_dir = fs::path(v);
		}
		else if(a == "--new-key")
			renew = true;
		else if(a == "--print-key")
			print_only = true;
		else if(a == "--stun")
		{
			if(!value(stun_text))
				return 2;
		}
		else if(a == "--max-guests")
		{
			if(!value(v) || v.find_first_not_of("0123456789") != std::string::npos || v.empty() || std::atoi(v.c_str()) < 1)
			{
				std::fprintf(stderr, "--max-guests takes a number\n");
				return 2;
			}
			max_peers = static_cast<size_t>(std::atoi(v.c_str()));
		}
		else
		{
			std::fprintf(stderr, "Unknown option %s (see --help)\n", a.c_str());
			return 2;
		}
	}
	if(web_port < 0)
		web_port = port < 65535 ? port + kRelayWebPortOffset : 0;
	if(web_port == port)
	{
		std::fprintf(stderr, "--web-port has to differ from --port\n");
		return 2;
	}

	std::vector<StunServer> stun_servers;
	if(stun_text.empty())
		stun_servers = DefaultStunServers();
	else if(stun_text != "off")
	{
		size_t pos = 0;
		while(pos <= stun_text.size())
		{
			size_t end = stun_text.find(',', pos);
			if(end == std::string::npos)
				end = stun_text.size();
			StunServer s;
			if(ParseStunServer(stun_text.substr(pos, end - pos), s))
				stun_servers.push_back(s);
			else
			{
				std::fprintf(stderr, "Not a STUN server: %s\n", stun_text.substr(pos, end - pos).c_str());
				return 2;
			}
			pos = end + 1;
		}
	}

	Key key{};
	bool made = false;
	std::string error;
	if(!LoadOrMakeKey(data_dir, renew, key, made, error))
	{
		std::fprintf(stderr, "%s\n", error.c_str());
		return 1;
	}

	RelayConfig config;
	config.port = port;
	config.key = key;
	config.max_peers = max_peers;
	config.version = PSRPT_RELAY_VERSION;
	config.web.enabled = web_port != 0 && WebGuestsSupported();
	config.web.port = static_cast<uint16_t>(web_port);
	config.web.stun_servers = stun_servers;
	RelayCallbacks callbacks;
	callbacks.on_log = Log;
	Relay relay(config, callbacks);
	if(!print_only && !relay.Start(&error))
	{
		std::fprintf(stderr, "Cannot open UDP port %u: %s\n", static_cast<unsigned>(port), error.c_str());
		return 1;
	}

	// Where guests and the host reach this relay: as named, or as a STUN server sees this machine.
	// Only the address: the port is the one to open, whatever a router makes of it outgoing.
	bool guessed = false;
	if(address.empty() && !stun_servers.empty())
	{
		std::string seen;
		uint16_t seen_port = 0;
		std::string stun_error;
		if(StunQueryFirst(stun_servers, 2500, seen, &seen_port, &stun_error, StunFamily::IPv4)
			|| StunQueryFirst(stun_servers, 2500, seen, &seen_port, &stun_error, StunFamily::Any))
			address = seen;
		else if(!print_only)
			Log("No STUN server answered (" + stun_error + ")");
	}
	if(address.empty())
	{
		address = GuessLocalAddress();
		if(address.empty())
			address = "127.0.0.1";
		guessed = true;
	}
	RelayKey relay_key;
	relay_key.host = address;
	relay_key.port = port;
	relay_key.key = key;
	const std::string key_text = EncodeRelayKey(relay_key);
	if(print_only)
	{
		std::printf("%s\n", key_text.c_str());
		return 0;
	}

	std::printf("psrpt-relay %s (co-play protocol %u)\n\n", PSRPT_RELAY_VERSION, static_cast<unsigned>(kProtocolVersion));
	std::printf("%s key. Paste it into the app: Host a session, Your own relay.\n\n    %s\n\n",
		made ? "A new" : "This relay's", key_text.c_str());
	if(guessed)
		std::printf("This machine's address on the internet could not be found out; the key names\n"
			"%s. If guests reach this relay under another name or address, start it\n"
			"with --address NAME, or write it into the key in the app.\n\n", address.c_str());
	if(config.web.enabled)
		std::printf("Open UDP ports %u (the host and guests in the app) and %u (guests in a web\n"
			"browser) to this machine, in its firewall and in the router or cloud in front of it.\n\n",
			static_cast<unsigned>(port), static_cast<unsigned>(web_port));
	else
		std::printf("Open UDP port %u to this machine, in its firewall and in the router or cloud in\n"
			"front of it.%s\n\n", static_cast<unsigned>(port),
			WebGuestsSupported() ? "" : " This build takes no guests in a web browser.");
	std::printf("The key is kept in %s. Whoever has it can use this relay.\n\n", (data_dir / "relay.key").string().c_str());
	std::fflush(stdout);

	std::signal(SIGINT, OnSignal);
	std::signal(SIGTERM, OnSignal);

	Log("Waiting for the host");
	RelayStatus last = relay.Status();
	auto last_report = std::chrono::steady_clock::now();
	uint64_t last_from_host = 0;
	uint64_t last_to_guests = 0;
	while(!g_stop)
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
		RelayStatus s = relay.Status();
		const auto now = std::chrono::steady_clock::now();
		const double seconds = std::chrono::duration<double>(now - last_report).count();
		if(s.guests != last.guests || s.browsers != last.browsers || (s.host && seconds >= 60))
		{
			if(seconds >= 60 || s.guests != last.guests)
			{
				std::string line = std::to_string(s.guests) + (s.guests == 1 ? " guest" : " guests");
				if(s.browsers)
					line += " (" + std::to_string(s.browsers) + " in a web browser)";
				if(seconds >= 1)
					line += ", " + Mbit(s.bytes_from_host - last_from_host, seconds) + " Mbit/s from the host, "
						+ Mbit(s.bytes_to_guests - last_to_guests, seconds) + " Mbit/s to the guests";
				Log(line);
			}
			last_report = now;
			last_from_host = s.bytes_from_host;
			last_to_guests = s.bytes_to_guests;
		}
		last = s;
	}
	Log("Stopping");
	relay.Stop();
	return 0;
}
