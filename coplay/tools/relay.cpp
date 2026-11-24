// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// psrpt-relay: the relay a PSRemotePlayTogether host can run on a server of its
// own, for when the upload at home cannot carry the session to every guest
// (coplay/include/coplay/relay.h, docs/relay.md).
//
// On its first start it makes its identity and an access key and prints its
// link; the host pastes that link into the app.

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
		"  --port N            UDP port for the host and for guests in the app (default %u)\n"
		"  --web-port N        UDP port for guests in a web browser (default: the next one;\n"
		"                      0: no guests in a web browser)\n"
		"  --address NAME      the name or address this relay is reached under, for its links\n"
		"                      (default: this machine's address on the internet, as a STUN\n"
		"                      server sees it)\n"
		"  --data DIR          where its identity and access keys are kept (default:\n"
		"                      $PSRPT_RELAY_DATA, else %s)\n"
		"\n"
		"Who may use it. Without --open, only hosts with one of its access keys:\n"
		"  --open              every host that has the relay's link, without an access key\n"
		"  --key KEY           also hosts with this access key (any number of times; not kept)\n"
		"  --add-key NAME      make an access key for NAME, keep it, print its link, and stop\n"
		"  --revoke-key WHO    take back the access key of that name (or that key), and stop;\n"
		"                      a relay that runs notices within seconds\n"
		"  --keys              list the access keys with their links, and stop\n"
		"  --link              print the relay's link and stop\n"
		"  --new-identity      a new identity: every link made before stops working\n"
		"\n"
		"  --stun LIST         STUN servers, host:port separated by commas, or \"off\"\n"
		"  --max-guests N      guests at once, on their way in or in (default 64)\n"
		"  --version           print the version and stop\n"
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

/**
 * Writes a file nobody else may read, not even for a moment (its identity and its access keys:
 * whoever has them can use the relay), and replaces the old one in one step.
 */
static bool WritePrivateFile(const fs::path &file, const std::string &text)
{
	std::error_code ec;
	fs::create_directories(file.parent_path(), ec);
	const fs::path temp = file.string() + ".new";
	bool written = false;
#ifdef _WIN32
	{
		// %APPDATA% belongs to the user alone
		std::ofstream out(temp, std::ios::trunc | std::ios::binary);
		out << text;
		written = static_cast<bool>(out);
	}
#else
	{
		const int fd = ::open(temp.string().c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0600);
		if(fd >= 0)
		{
			written = ::fchmod(fd, 0600) == 0 && ::write(fd, text.data(), text.size()) == static_cast<ssize_t>(text.size());
			written = ::close(fd) == 0 && written;
		}
	}
#endif
	if(!written)
		return false;
	fs::rename(temp, file, ec);
	return !ec;
}

static std::string ReadFirstLine(const fs::path &file)
{
	std::ifstream in(file);
	std::string text;
	std::getline(in, text);
	while(!text.empty() && (text.back() == '\r' || text.back() == ' ' || text.back() == '\n'))
		text.pop_back();
	return text;
}

/** The relay's identity from its file, or a new one written there. */
static bool LoadOrMakeIdentity(const fs::path &dir, bool renew, Key &identity, bool &made, std::string &error)
{
	const fs::path file = dir / "identity.key";
	made = false;
	std::error_code ec;
	if(!renew && fs::exists(file, ec))
	{
		Key check{};
		if(!RelayKeyFromString(ReadFirstLine(file), identity) || !RelayPublicKey(identity, check))
		{
			error = "The identity in " + file.string() + " is damaged. Start with --new-identity to make a new one.";
			return false;
		}
		return true;
	}
	Key public_key{};
	if(!MakeRelayKeyPair(identity, public_key))
	{
		error = "Cannot make a key pair";
		return false;
	}
	if(!WritePrivateFile(file, RelayKeyToString(identity) + "\n"))
	{
		error = "Cannot write " + file.string() + ". Name another folder with --data.";
		return false;
	}
	made = true;
	return true;
}

static const char kKeysHeader[] =
	"# Access keys of this relay, one per line: the key, then whom it is for.\n"
	"# A line taken out revokes its key; a running relay notices within seconds.\n";

/** keys.txt: "<key> <name>" per line; "#" starts a comment. */
static std::vector<RelayAccessKey> ReadKeys(const fs::path &file, std::vector<std::string> *problems = nullptr)
{
	std::vector<RelayAccessKey> keys;
	std::ifstream in(file);
	std::string line;
	int number = 0;
	while(std::getline(in, line))
	{
		number++;
		while(!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
			line.pop_back();
		size_t start = line.find_first_not_of(" \t");
		if(start == std::string::npos || line[start] == '#')
			continue;
		line = line.substr(start);
		const size_t space = line.find_first_of(" \t");
		RelayAccessKey k;
		k.key = line.substr(0, space);
		if(space != std::string::npos)
		{
			const size_t name = line.find_first_not_of(" \t", space);
			if(name != std::string::npos)
				k.name = line.substr(name);
		}
		if(!ValidRelayAccessKey(k.key))
		{
			if(problems)
				problems->push_back("line " + std::to_string(number) + " of " + file.string() + " holds no access key");
			continue;
		}
		keys.push_back(k);
	}
	return keys;
}

static bool WriteKeys(const fs::path &file, const std::vector<RelayAccessKey> &keys)
{
	std::string text = kKeysHeader;
	for(const RelayAccessKey &k : keys)
		text += k.key + (k.name.empty() ? std::string() : " " + k.name) + "\n";
	return WritePrivateFile(file, text);
}

/** What keys.txt looks like right now, to notice that it changed. */
static std::string KeysStamp(const fs::path &file)
{
	std::error_code ec;
	if(!fs::exists(file, ec))
		return std::string();
	const auto size = fs::file_size(file, ec);
	// The clock's count may be wider than long long (libc++ uses 128 bits): nanoseconds fit
	const auto time = std::chrono::duration_cast<std::chrono::nanoseconds>(fs::last_write_time(file, ec).time_since_epoch()).count();
	return std::to_string(static_cast<unsigned long long>(size)) + "/" + std::to_string(static_cast<long long>(time));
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
	bool new_identity = false;
	bool open = false;
	std::vector<RelayAccessKey> extra_keys; // --key: not kept
	std::string add_key_for;
	std::string revoke;
	bool list_keys = false;
	bool print_link = false;
	std::string stun_text;
	size_t max_peers = 64;
	bool port_given = false;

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
			port_given = true;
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
		else if(a == "--open")
			open = true;
		else if(a == "--key")
		{
			RelayAccessKey k;
			if(!value(k.key) || !ValidRelayAccessKey(k.key))
			{
				std::fprintf(stderr, "--key takes an access key: 16 to 64 letters, digits, - and _\n");
				return 2;
			}
			k.name = "--key";
			extra_keys.push_back(k);
		}
		else if(a == "--add-key")
		{
			if(!value(add_key_for) || add_key_for.empty())
				return 2;
		}
		else if(a == "--revoke-key")
		{
			if(!value(revoke) || revoke.empty())
				return 2;
		}
		else if(a == "--keys")
			list_keys = true;
		else if(a == "--link" || a == "--print-key")
			print_link = true;
		else if(a == "--new-identity")
			new_identity = true;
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

	Key identity{};
	bool made = false;
	std::string error;
	if(!LoadOrMakeIdentity(data_dir, new_identity, identity, made, error))
	{
		std::fprintf(stderr, "%s\n", error.c_str());
		return 1;
	}
	Key identity_public{};
	RelayPublicKey(identity, identity_public);

	// The access keys: kept in keys.txt, which its owner may also edit by hand
	const fs::path keys_file = data_dir / "keys.txt";
	std::error_code ec;
	if(!fs::exists(keys_file, ec) && !open)
	{
		// The first start: one key, so that the relay is not open to strangers from the start
		RelayAccessKey first;
		first.key = MakeRelayAccessKey();
		first.name = "first";
		if(first.key.empty() || !WriteKeys(keys_file, { first }))
		{
			std::fprintf(stderr, "Cannot write %s. Name another folder with --data.\n", keys_file.string().c_str());
			return 1;
		}
	}
	std::vector<std::string> problems;
	std::vector<RelayAccessKey> kept = ReadKeys(keys_file, &problems);
	for(const std::string &p : problems)
		std::fprintf(stderr, "note: %s\n", p.c_str());

	if(!revoke.empty())
	{
		std::vector<RelayAccessKey> left;
		size_t taken = 0;
		for(const RelayAccessKey &k : kept)
		{
			if(k.key == revoke || k.name == revoke)
				taken++;
			else
				left.push_back(k);
		}
		if(!taken)
		{
			std::fprintf(stderr, "No access key of that name or with that key in %s.\n", keys_file.string().c_str());
			return 1;
		}
		if(!WriteKeys(keys_file, left))
		{
			std::fprintf(stderr, "Cannot write %s.\n", keys_file.string().c_str());
			return 1;
		}
		std::printf("Revoked %zu access key%s. A relay that runs turns it away within seconds, and ends the session\n"
			"that uses it. %zu access key%s left.\n", taken, taken == 1 ? "" : "s", left.size(), left.size() == 1 ? "" : "s");
		return 0;
	}

	// The commands that only print links take the address and port the relay ran with last,
	// unless they are given
	const bool quiet_command = !add_key_for.empty() || list_keys || print_link;
	const fs::path link_file = data_dir / "link.txt";
	if(quiet_command)
	{
		RelayLink last;
		if(DecodeRelayLink(ReadFirstLine(link_file), last, nullptr) && last.identity == identity_public)
		{
			if(address.empty())
				address = last.host;
			if(!port_given)
				port = last.port;
		}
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
		else if(!quiet_command)
			Log("No STUN server answered (" + stun_error + ")");
	}
	if(address.empty())
	{
		address = GuessLocalAddress();
		if(address.empty())
			address = "127.0.0.1";
		guessed = true;
	}
	RelayLink base;
	base.host = address;
	base.port = port;
	base.identity = identity_public;
	auto link_with = [&](const std::string &key) {
		RelayLink l = base;
		l.access = key;
		return EncodeRelayLink(l);
	};

	if(!add_key_for.empty())
	{
		RelayAccessKey k;
		k.key = MakeRelayAccessKey();
		k.name = add_key_for;
		kept.push_back(k);
		if(k.key.empty() || !WriteKeys(keys_file, kept))
		{
			std::fprintf(stderr, "Cannot write %s.\n", keys_file.string().c_str());
			return 1;
		}
		std::printf("%s\n", link_with(k.key).c_str());
		return 0;
	}
	if(list_keys)
	{
		if(kept.empty())
			std::printf("No access keys in %s.\n", keys_file.string().c_str());
		for(const RelayAccessKey &k : kept)
			std::printf("%s\n    %s\n", k.name.empty() ? "(no name)" : k.name.c_str(), link_with(k.key).c_str());
		return 0;
	}
	if(print_link)
	{
		std::printf("%s\n", link_with(!open && kept.size() == 1 && extra_keys.empty() ? kept[0].key : std::string()).c_str());
		return 0;
	}

	std::vector<RelayAccessKey> all = kept;
	all.insert(all.end(), extra_keys.begin(), extra_keys.end());
	RelayConfig config;
	config.port = port;
	config.identity = identity;
	config.open = open;
	config.access_keys = all;
	config.max_peers = max_peers;
	config.version = PSRPT_RELAY_VERSION;
	config.web.enabled = web_port != 0 && WebGuestsSupported();
	config.web.port = static_cast<uint16_t>(web_port);
	config.web.stun_servers = stun_servers;
	RelayCallbacks callbacks;
	callbacks.on_log = Log;
	Relay relay(config, callbacks);
	if(!relay.Start(&error))
	{
		std::fprintf(stderr, "Cannot open UDP port %u: %s\n", static_cast<unsigned>(port), error.c_str());
		return 1;
	}

	// For --add-key, --keys and --link later: where this relay is reached (no key in it)
	WritePrivateFile(link_file, link_with(std::string()) + "\n");

	std::printf("psrpt-relay %s (co-play protocol %u)\n\n", PSRPT_RELAY_VERSION, static_cast<unsigned>(kProtocolVersion));
	if(open)
		std::printf("This relay takes every host that has its link. Paste it into the app\n"
			"(Host a session, Your own relay):\n\n    %s\n\n", link_with(std::string()).c_str());
	else if(all.size() == 1)
		std::printf("%s Paste its link into the app (Host a session, Your own relay).\n"
			"Only hosts with its access key get in:\n\n    %s\n\n", made ? "A new relay." : "This relay.",
			link_with(all[0].key).c_str());
	else if(all.empty())
		std::printf("This relay has no access keys: no host gets in. Make one with --add-key NAME,\n"
			"or start it with --open for every host that has its link.\n\n");
	else
		std::printf("This relay takes hosts with one of its %zu access keys. Their links: psrpt-relay --keys\n"
			"A new one: psrpt-relay --add-key NAME\n\n", all.size());
	if(guessed)
		std::printf("This machine's address on the internet could not be found out; the link names\n"
			"%s. If hosts and guests reach this relay under another name or address,\n"
			"start it with --address NAME.\n\n", address.c_str());
	if(config.web.enabled)
		std::printf("Open UDP ports %u (the host and guests in the app) and %u (guests in a web\n"
			"browser) to this machine, in its firewall and in the router or cloud in front of it.\n\n",
			static_cast<unsigned>(port), static_cast<unsigned>(web_port));
	else
		std::printf("Open UDP port %u to this machine, in its firewall and in the router or cloud in\n"
			"front of it.%s\n\n", static_cast<unsigned>(port),
			WebGuestsSupported() ? "" : " This build takes no guests in a web browser.");
	if(!open)
		std::printf("Its access keys are kept in %s. Whoever has a link with one can use this\n"
			"relay; take a line out to revoke it, or use --revoke-key NAME.\n\n", keys_file.string().c_str());
	std::fflush(stdout);

	std::signal(SIGINT, OnSignal);
	std::signal(SIGTERM, OnSignal);

	Log("Waiting for the host");
	RelayStatus last = relay.Status();
	auto last_report = std::chrono::steady_clock::now();
	auto last_keys_check = last_report;
	std::string keys_stamp = KeysStamp(keys_file);
	uint64_t last_from_host = 0;
	uint64_t last_to_guests = 0;
	while(!g_stop)
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
		const auto now = std::chrono::steady_clock::now();
		// Keys added or revoked while it runs, by hand or with --add-key / --revoke-key
		if(now - last_keys_check >= std::chrono::seconds(2))
		{
			last_keys_check = now;
			const std::string stamp = KeysStamp(keys_file);
			if(stamp != keys_stamp)
			{
				keys_stamp = stamp;
				std::vector<std::string> notes;
				std::vector<RelayAccessKey> now_kept = ReadKeys(keys_file, &notes);
				for(const std::string &n : notes)
					Log(n);
				std::vector<RelayAccessKey> now_all = now_kept;
				now_all.insert(now_all.end(), extra_keys.begin(), extra_keys.end());
				relay.SetAccess(open, now_all);
				Log("Access keys read again: " + std::to_string(now_all.size()));
			}
		}
		RelayStatus s = relay.Status();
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
