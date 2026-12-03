// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// controltogether-relay: the relay a ControlTogether host can run on a server of its
// own, for when the upload at home cannot carry the session to every guest
// (coplay/include/coplay/relay.h, docs/relay.md).
//
// On its first start it makes its identity and an access key and prints its
// link; the host pastes that link into the app. It serves many hosts at once.

#include <coplay/invite.h>
#include <coplay/relay.h>
#include <coplay/socket.h>
#include <coplay/stun.h>
#include <coplay/web.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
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
		"controltogether-relay %s: the relay for ControlTogether hosts.\n"
		"\n"
		"A host whose upload cannot carry the session to every guest sends it once to\n"
		"this relay, which serves all guests, in the app and in a web browser alike.\n"
		"It serves many hosts at once, each with a session of its own.\n"
		"\n"
		"Usage: controltogether-relay [options]           run the relay\n"
		"       controltogether-relay key add LABEL [--expires YYYY-MM-DD | --days N]\n"
		"                                                 make an access key, print its link\n"
		"       controltogether-relay key list            the keys: label, expiry, last use, usage\n"
		"       controltogether-relay key revoke LABEL    take back the keys with this label\n"
		"       controltogether-relay key revoke ID       take back the signed supporter key with this id\n"
		"       controltogether-relay link                print the relay's link (without a key)\n"
		"\n"
		"  --port N            UDP port for the hosts and for guests in the app (default %u)\n"
		"  --web-port N        UDP port for guests in a web browser (default: the next one;\n"
		"                      0: no guests in a web browser)\n"
		"  --address NAME      the name or address this relay is reached under, for its links\n"
		"                      (default: this machine's address on the internet, as a STUN\n"
		"                      server sees it)\n"
		"  --data DIR          where its identity, access keys and their usage are kept\n"
		"                      (default: $PSRPT_RELAY_DATA, else %s,\n"
		"                      or %s where a relay from before 0.9.0 keeps them)\n"
		"  --open              every host that has the relay's link, without an access key\n"
		"  --supporter-key KEY also hosts with a signed supporter key of the project: KEY is\n"
		"                      the project's public key (default: $PSRPT_SUPPORTER_PUBKEY)\n"
		"  --max-sessions N    hosts at once (default 32)\n"
		"  --max-guests N      guests at once, of all hosts together (default 64)\n"
		"  --key-month-gb N    a fair-use share: once the sessions of one access key have sent\n"
		"                      N GB to their guests in a calendar month (UTC), it gets no relay\n"
		"                      until the 1st of the next (default 0: no share)\n"
		"  --max-kbps N        asks every host to send at most N kbit/s for each guest; the\n"
		"                      app keeps its picture within it (default 0: no limit)\n"
		"  --new-identity      a new identity: every link made before stops working\n"
		"  --stun LIST         STUN servers, host:port separated by commas, or \"off\"\n"
		"  --version           print the version and stop\n"
		"\n"
		"Access keys are kept in keys.txt as hashes only: a key is shown once, when it is\n"
		"made. Signed supporter keys are made with the project's key tool, not here; the\n"
		"ids of the ones taken back are in revoked.txt, and in revoked-shared.txt when the\n"
		"project's shared list is fetched there. A running relay reads keys.txt and both\n"
		"lists again within seconds.\n"
		"\n"
		"See https://github.com/Crypto90/ControlTogether/blob/main/docs/relay.md\n",
		PSRPT_RELAY_VERSION, static_cast<unsigned>(kDefaultPort),
#ifdef _WIN32
		"%APPDATA%\\controltogether-relay", "%APPDATA%\\psrpt-relay"
#else
		"~/.config/controltogether-relay", "~/.config/psrpt-relay"
#endif
	);
}

/**
 * Where it keeps its identity and keys without --data: $PSRPT_RELAY_DATA, else a folder of its
 * name in the user's configuration folder. Before 0.9.0 the relay was called psrpt-relay, and so
 * was that folder: while there is one of that name and none of the new, that one stays in use,
 * so that a relay of then keeps its identity (every link made with it) and its keys.
 */
static fs::path DefaultDataDir()
{
	if(const char *env = std::getenv("PSRPT_RELAY_DATA"))
	{
		if(*env)
			return fs::path(env);
	}
	fs::path base;
#ifdef _WIN32
	if(const char *appdata = std::getenv("APPDATA"))
		base = fs::path(appdata);
	// Without one: next to where it runs
	const std::string dot;
#else
	if(const char *xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
		base = fs::path(xdg);
	else if(const char *home = std::getenv("HOME"))
		base = fs::path(home) / ".config";
	// Without a home: hidden, next to where it runs
	const std::string dot = base.empty() ? "." : "";
#endif
	const fs::path now = base / (dot + "controltogether-relay");
	const fs::path before = base / (dot + "psrpt-relay");
	std::error_code ec;
	if(!fs::exists(now, ec) && fs::is_directory(before, ec))
		return before;
	return now;
}

/**
 * Writes a file nobody else may read, not even for a moment, and replaces the old one in one
 * step: its identity, and what it knows of its keys.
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

// ------------------------------------------------------------------ dates

/** Days since 1970-01-01 of a date (proleptic Gregorian). */
static int64_t DaysFromCivil(int64_t y, unsigned m, unsigned d)
{
	y -= m <= 2;
	const int64_t era = (y >= 0 ? y : y - 399) / 400;
	const unsigned yoe = static_cast<unsigned>(y - era * 400);
	const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + static_cast<int64_t>(doe) - 719468;
}

static std::string DateText(uint64_t unix_seconds)
{
	if(!unix_seconds)
		return "-";
	const std::time_t t = static_cast<std::time_t>(unix_seconds);
	std::tm tm{};
#ifdef _WIN32
	gmtime_s(&tm, &t);
#else
	gmtime_r(&t, &tm);
#endif
	char buf[16];
	std::strftime(buf, sizeof(buf), "%Y-%m-%d", &tm);
	return buf;
}

/** "2026-12-24" as the last second of that day (UTC); 0 if it is no date. */
static uint64_t ParseDateEnd(const std::string &text)
{
	int y = 0, m = 0, d = 0;
	if(text.size() != 10 || std::sscanf(text.c_str(), "%4d-%2d-%2d", &y, &m, &d) != 3 || m < 1 || m > 12 || d < 1 || d > 31)
		return 0;
	const int64_t days = DaysFromCivil(y, static_cast<unsigned>(m), static_cast<unsigned>(d));
	return days < 0 ? 0 : static_cast<uint64_t>(days) * 86400 + 86399;
}

static uint64_t NowUnix()
{
	return static_cast<uint64_t>(std::time(nullptr));
}

// ------------------------------------------------------------------ keys.txt and usage.txt

/** A line of keys.txt: what the relay knows of one key. */
struct KeptKey
{
	RelayAccessKey key;
	uint64_t added = 0;
};

static const char kKeysHeader[] =
	"# The access keys of this relay, one per line: its hash (the key itself is shown once, when it is\n"
	"# made), when it was added, when it runs out (or -), whom it is for. Made, listed and taken back\n"
	"# with \"controltogether-relay key add/list/revoke\"; a running relay reads this file again within seconds.\n";

/** keys.txt. A line may also hold a key as it is (written by hand): it is kept as its hash. */
static std::vector<KeptKey> ReadKeys(const fs::path &file, std::vector<std::string> *problems = nullptr)
{
	std::vector<KeptKey> keys;
	std::ifstream in(file);
	std::string line;
	int number = 0;
	while(std::getline(in, line))
	{
		number++;
		while(!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
			line.pop_back();
		size_t pos = line.find_first_not_of(" \t");
		if(pos == std::string::npos || line[pos] == '#')
			continue;
		auto next_token = [&]() {
			pos = line.find_first_not_of(" \t", pos);
			if(pos == std::string::npos)
				return std::string();
			const size_t end = line.find_first_of(" \t", pos);
			std::string token = line.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
			pos = end == std::string::npos ? line.size() : end;
			return token;
		};
		KeptKey k;
		const std::string first = next_token();
		if(first.compare(0, 7, "sha256:") == 0 && first.size() == 7 + 43)
			k.key.hash = first.substr(7);
		else if(ValidRelayAccessKey(first) && !IsSupporterKey(first))
			k.key.hash = RelayAccessKeyHash(first);
		else
		{
			if(problems)
				problems->push_back("line " + std::to_string(number) + " of " + file.string() + " holds no access key");
			continue;
		}
		// added=..., expires=..., then the label
		for(;;)
		{
			const size_t before = pos;
			const std::string token = next_token();
			if(token.compare(0, 6, "added=") == 0)
				k.added = ParseDateEnd(token.substr(6)) / 86400 * 86400;
			else if(token.compare(0, 8, "expires=") == 0)
				k.key.expires = token.substr(8) == "-" ? 0 : ParseDateEnd(token.substr(8));
			else
			{
				pos = before;
				break;
			}
		}
		pos = line.find_first_not_of(" \t", pos);
		if(pos != std::string::npos)
			k.key.name = line.substr(pos);
		keys.push_back(k);
	}
	return keys;
}

static bool WriteKeys(const fs::path &file, const std::vector<KeptKey> &keys)
{
	std::string text = kKeysHeader;
	for(const KeptKey &k : keys)
		text += "sha256:" + k.key.hash + " added=" + (k.added ? DateText(k.added) : std::string("-"))
			+ " expires=" + (k.key.expires ? DateText(k.key.expires) : std::string("-"))
			+ (k.key.name.empty() ? std::string() : " " + k.key.name) + "\n";
	return WritePrivateFile(file, text);
}

static std::vector<RelayAccessKey> AccessKeys(const std::vector<KeptKey> &kept)
{
	std::vector<RelayAccessKey> out;
	for(const KeptKey &k : kept)
		out.push_back(k.key);
	return out;
}

/** Whether this is the id of a signed supporter key: 16 hex digits. */
static bool SupporterIdText(const std::string &text)
{
	return text.size() == 16 && text.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos;
}

static std::string Lower(std::string text)
{
	for(char &c : text)
	{
		if(c >= 'A' && c <= 'Z')
			c = static_cast<char>(c - 'A' + 'a');
	}
	return text;
}

/** How an account is written in usage.txt: "sha256:" and a plain key's hash, or "id:" and an id. */
static std::string AccountText(const std::string &account)
{
	return account.compare(0, 3, "id:") == 0 ? account : "sha256:" + account;
}

/** usage.txt: what the sessions of each key used, kept across restarts. */
static std::map<std::string, RelayKeyUsage> ReadUsage(const fs::path &file)
{
	std::map<std::string, RelayKeyUsage> out;
	std::ifstream in(file);
	std::string line;
	while(std::getline(in, line))
	{
		const size_t space = line.find(' ');
		if(space == std::string::npos)
			continue;
		const std::string first = line.substr(0, space);
		RelayKeyUsage u;
		if(first.compare(0, 7, "sha256:") == 0 && first.size() == 7 + 43)
			u.account = first.substr(7);
		else if(first.compare(0, 3, "id:") == 0 && SupporterIdText(first.substr(3)))
			u.account = "id:" + Lower(first.substr(3));
		else
			continue;
		unsigned long long sessions = 0, seconds = 0, from_host = 0, to_guests = 0, last = 0;
		if(std::sscanf(line.c_str() + space, " sessions=%llu seconds=%llu from_host=%llu to_guests=%llu last=%llu",
				&sessions, &seconds, &from_host, &to_guests, &last) != 5)
			continue;
		u.sessions = sessions;
		u.seconds = seconds;
		u.bytes_from_host = from_host;
		u.bytes_to_guests = to_guests;
		u.last_used = last;
		// This month's count, for the share (earlier relays neither wrote nor read it)
		unsigned long long month = 0, month_to_guests = 0;
		const char *month_at = std::strstr(line.c_str() + space, " month=");
		if(month_at && std::sscanf(month_at, " month=%llu month_to_guests=%llu", &month, &month_to_guests) == 2
			&& month <= 999912)
		{
			u.month = static_cast<uint32_t>(month);
			u.month_bytes_to_guests = month_to_guests;
		}
		out[u.account] = u;
	}
	return out;
}

/** The share per key and month that the running relay wrote into usage.txt, in bytes; 0: none. */
static uint64_t ReadShare(const fs::path &file)
{
	std::ifstream in(file);
	std::string line;
	while(std::getline(in, line))
	{
		unsigned long long bytes = 0;
		if(line.compare(0, 6, "share ") == 0 && std::sscanf(line.c_str(), "share month_to_guests=%llu", &bytes) == 1)
			return bytes;
	}
	return 0;
}

/** revoked.txt: the ids of signed supporter keys taken back, one per line. */
static std::vector<std::string> ReadRevokedIds(const fs::path &file, std::vector<std::string> *problems = nullptr)
{
	std::vector<std::string> ids;
	std::ifstream in(file);
	std::string line;
	int number = 0;
	while(std::getline(in, line))
	{
		number++;
		const size_t start = line.find_first_not_of(" \t");
		if(start == std::string::npos || line[start] == '#')
			continue;
		const size_t end = line.find_first_of(" \t\r#", start);
		const std::string id = line.substr(start, end == std::string::npos ? std::string::npos : end - start);
		if(SupporterIdText(id))
			ids.push_back(Lower(id));
		else if(problems)
			problems->push_back("line " + std::to_string(number) + " of " + file.string() + " holds no id of a supporter key");
	}
	return ids;
}

/** The ids in both lists, revoked.txt (this relay's own) and revoked-shared.txt (the project's), once each. */
static std::vector<std::string> AllRevoked(const std::vector<std::string> &own, const std::vector<std::string> &shared)
{
	std::set<std::string> all(own.begin(), own.end());
	all.insert(shared.begin(), shared.end());
	return std::vector<std::string>(all.begin(), all.end());
}

static const char kRevokedHeader[] =
	"# Signed supporter keys taken back, by id (16 hex digits), one per line; anything after the id\n"
	"# is a note. Written by \"controltogether-relay key revoke ID\" or by hand; a running relay reads this file\n"
	"# again within seconds and ends the session that uses one of them.\n";

static bool WriteUsage(const fs::path &file, const std::map<std::string, RelayKeyUsage> &usage, uint64_t share)
{
	std::string text = "# What the sessions of each access key used, written by controltogether-relay while it runs: in all, and\n"
		"# bytes to the guests in the calendar month (UTC) named, which the share per key counts.\n";
	if(share)
		text += "share month_to_guests=" + std::to_string(static_cast<unsigned long long>(share)) + "\n";
	for(const auto &entry : usage)
	{
		const RelayKeyUsage &u = entry.second;
		char line[320];
		std::snprintf(line, sizeof(line), "%s sessions=%llu seconds=%llu from_host=%llu to_guests=%llu last=%llu month=%u month_to_guests=%llu\n",
			AccountText(u.account).c_str(), static_cast<unsigned long long>(u.sessions), static_cast<unsigned long long>(u.seconds),
			static_cast<unsigned long long>(u.bytes_from_host), static_cast<unsigned long long>(u.bytes_to_guests),
			static_cast<unsigned long long>(u.last_used), static_cast<unsigned>(u.month),
			static_cast<unsigned long long>(u.month_bytes_to_guests));
		text += line;
	}
	return WritePrivateFile(file, text);
}

/** What was kept from before plus what this run counted; this month's count is the relay's own (it began with the one before). */
static std::map<std::string, RelayKeyUsage> AddUsage(std::map<std::string, RelayKeyUsage> base, const std::vector<RelayKeyUsage> &now)
{
	for(const RelayKeyUsage &u : now)
	{
		RelayKeyUsage &b = base[u.account];
		b.account = u.account;
		b.sessions += u.sessions;
		b.seconds += u.seconds;
		b.bytes_from_host += u.bytes_from_host;
		b.bytes_to_guests += u.bytes_to_guests;
		b.last_used = std::max(b.last_used, u.last_used);
		if(u.month && u.month >= b.month)
		{
			b.month = u.month;
			b.month_bytes_to_guests = u.month_bytes_to_guests;
		}
	}
	return base;
}

/** What keys.txt (or revoked.txt) looks like right now, to notice that it changed. */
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

static std::string Gb(uint64_t bytes)
{
	char buf[32];
	std::snprintf(buf, sizeof(buf), "%.1f", static_cast<double>(bytes) / 1e9);
	return buf;
}

static std::string Hours(uint64_t seconds)
{
	char buf[32];
	std::snprintf(buf, sizeof(buf), "%.1f", static_cast<double>(seconds) / 3600.0);
	return buf;
}

/** "3 minutes ago", "2 hours ago": how long since something happened. */
static std::string AgoText(int64_t seconds)
{
	if(seconds < 60)
		return "just now";
	if(seconds < 2 * 3600)
		return std::to_string(seconds / 60) + (seconds / 60 == 1 ? " minute ago" : " minutes ago");
	if(seconds < 2 * 86400)
		return std::to_string(seconds / 3600) + " hours ago";
	return std::to_string(seconds / 86400) + " days ago";
}

int main(int argc, char **argv)
{
	uint16_t port = kDefaultPort;
	int web_port = -1; // the next one
	std::string address;
	fs::path data_dir = DefaultDataDir();
	bool new_identity = false;
	bool open = false;
	std::string stun_text;
	size_t max_peers = 64;
	size_t max_sessions = 32;
	// The share per key and month, in bytes to the guests; 0: none
	uint64_t key_month_bytes = 0;
	bool key_month_given = false;
	uint32_t max_kbps = 0;
	bool port_given = false;
	// The project's public key for signed supporter keys (Ed25519, base64url)
	std::string supporter_key_text;
	if(const char *env = std::getenv("PSRPT_SUPPORTER_PUBKEY"))
		supporter_key_text = env;
	// A command instead of running: "key add LABEL", "key list", "key revoke LABEL", "link"
	std::string command;
	std::string command_arg;
	uint64_t expires = 0;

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
		if(a == "--help" || a == "-h" || a == "help")
		{
			Usage();
			return 0;
		}
		else if(a == "--version")
		{
			std::printf("controltogether-relay %s (co-play protocol %u, relay protocol %u)\n", PSRPT_RELAY_VERSION,
				static_cast<unsigned>(kProtocolVersion), static_cast<unsigned>(kRelayVersion));
			return 0;
		}
		else if(a == "key" && command.empty())
		{
			if(!value(v) || (v != "add" && v != "list" && v != "revoke"))
			{
				std::fprintf(stderr, "key add LABEL, key list or key revoke LABEL\n");
				return 2;
			}
			command = "key " + v;
			if(v != "list" && (!value(command_arg) || command_arg.empty()))
				return 2;
		}
		else if(a == "link" && command.empty())
			command = "link";
		// The earlier spellings
		else if(a == "--add-key")
		{
			command = "key add";
			if(!value(command_arg))
				return 2;
		}
		else if(a == "--revoke-key")
		{
			command = "key revoke";
			if(!value(command_arg))
				return 2;
		}
		else if(a == "--keys")
			command = "key list";
		else if(a == "--link" || a == "--print-key")
			command = "link";
		else if(a == "--expires")
		{
			if(!value(v) || !(expires = ParseDateEnd(v)))
			{
				std::fprintf(stderr, "--expires takes a date: YYYY-MM-DD\n");
				return 2;
			}
		}
		else if(a == "--days")
		{
			if(!value(v) || v.empty() || v.find_first_not_of("0123456789") != std::string::npos || std::atoi(v.c_str()) < 1)
			{
				std::fprintf(stderr, "--days takes a number of days\n");
				return 2;
			}
			// To the end of the day that many days from today
			expires = (NowUnix() / 86400 + static_cast<uint64_t>(std::atoi(v.c_str()))) * 86400 + 86399;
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
		else if(a == "--supporter-key")
		{
			if(!value(supporter_key_text))
				return 2;
		}
		else if(a == "--new-identity")
			new_identity = true;
		else if(a == "--stun")
		{
			if(!value(stun_text))
				return 2;
		}
		else if(a == "--key-month-gb")
		{
			if(!value(v) || v.empty() || v.size() > 9 || v.find_first_not_of("0123456789") != std::string::npos)
			{
				std::fprintf(stderr, "--key-month-gb takes a number of GB (0: no share)\n");
				return 2;
			}
			key_month_bytes = static_cast<uint64_t>(std::strtoull(v.c_str(), nullptr, 10)) * 1000000000ULL;
			key_month_given = true;
		}
		else if(a == "--max-kbps")
		{
			if(!value(v) || v.empty() || v.size() > 7 || v.find_first_not_of("0123456789") != std::string::npos)
			{
				std::fprintf(stderr, "--max-kbps takes a number of kbit/s (0: no limit)\n");
				return 2;
			}
			max_kbps = static_cast<uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
		}
		else if(a == "--max-guests" || a == "--max-sessions")
		{
			if(!value(v) || v.find_first_not_of("0123456789") != std::string::npos || v.empty() || std::atoi(v.c_str()) < 1)
			{
				std::fprintf(stderr, "%s takes a number\n", a.c_str());
				return 2;
			}
			(a == "--max-guests" ? max_peers : max_sessions) = static_cast<size_t>(std::atoi(v.c_str()));
		}
		else
		{
			std::fprintf(stderr, "Unknown option %s (see --help)\n", a.c_str());
			return 2;
		}
	}
	Key supporter_public{};
	const bool takes_supporter_keys = !supporter_key_text.empty();
	if(takes_supporter_keys && !RelayKeyFromString(supporter_key_text, supporter_public))
	{
		std::fprintf(stderr, "--supporter-key (or PSRPT_SUPPORTER_PUBKEY) takes the project's public key: 43 characters of base64url\n");
		return 2;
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

	const fs::path keys_file = data_dir / "keys.txt";
	const fs::path usage_file = data_dir / "usage.txt";
	const fs::path link_file = data_dir / "link.txt";
	const fs::path revoked_file = data_dir / "revoked.txt";
	// The project's shared list of withdrawn supporter keys, fetched here by a timer (relay-operator.md)
	const fs::path shared_revoked_file = data_dir / "revoked-shared.txt";
	std::vector<std::string> problems;
	std::vector<KeptKey> kept = ReadKeys(keys_file, &problems);
	std::vector<std::string> revoked_ids = ReadRevokedIds(revoked_file, &problems);
	std::vector<std::string> shared_revoked_ids = ReadRevokedIds(shared_revoked_file, &problems);
	for(const std::string &p : problems)
		std::fprintf(stderr, "note: %s\n", p.c_str());

	if(command == "key revoke")
	{
		std::vector<KeptKey> left;
		size_t taken = 0;
		for(const KeptKey &k : kept)
		{
			// By its label, or by its key (whoever still has it)
			if(k.key.name == command_arg || k.key.hash == RelayAccessKeyHash(command_arg))
				taken++;
			else
				left.push_back(k);
		}
		if(!taken && SupporterIdText(command_arg))
		{
			// The id of a signed supporter key: the key stays valid elsewhere until this relay knows
			const std::string id = Lower(command_arg);
			for(const std::string &r : revoked_ids)
			{
				if(r == id)
				{
					std::printf("The supporter key %s was revoked already.\n", id.c_str());
					return 0;
				}
			}
			std::ifstream in(revoked_file);
			std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
			if(text.empty())
				text = kRevokedHeader;
			if(text.back() != '\n')
				text += "\n";
			text += id + " " + DateText(NowUnix()) + "\n";
			if(!WritePrivateFile(revoked_file, text))
			{
				std::fprintf(stderr, "Cannot write %s.\n", revoked_file.string().c_str());
				return 1;
			}
			std::printf("Revoked the supporter key %s. A relay that runs turns it away within seconds, and ends\n"
				"the session that uses it.\n", id.c_str());
			return 0;
		}
		if(!taken)
		{
			std::fprintf(stderr, "No access key with that label in %s, and no id of a supporter key (16 hex\n"
				"digits; controltogether-relay key list).\n", keys_file.string().c_str());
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
	if(command == "key list")
	{
		// What a running relay counted lags by up to a minute
		const std::map<std::string, RelayKeyUsage> used = ReadUsage(usage_file);
		const std::vector<std::string> all_revoked = AllRevoked(revoked_ids, shared_revoked_ids);
		std::vector<const RelayKeyUsage *> supporters;
		for(const auto &entry : used)
		{
			if(entry.first.compare(0, 3, "id:") == 0)
				supporters.push_back(&entry.second);
		}
		if(kept.empty() && supporters.empty() && all_revoked.empty())
		{
			std::printf("No access keys in %s.\n", keys_file.string().c_str());
			return 0;
		}
		const uint64_t now = NowUnix();
		const uint32_t month = RelayMonthOf(now);
		// The share: as given here, else as the running relay wrote it into usage.txt
		const uint64_t share = key_month_given ? key_month_bytes : ReadShare(usage_file);
		auto this_month = [&](const RelayKeyUsage &x) {
			const uint64_t bytes = x.month == month ? x.month_bytes_to_guests : 0;
			std::string text = Gb(bytes);
			if(share)
			{
				text += " of " + std::to_string(static_cast<unsigned long long>(share / 1000000000ULL));
				if(bytes >= share)
					text += " (used up)";
			}
			return text;
		};
		if(share)
			std::printf("Share per key: %llu GB to the guests a month. This month: %04u-%02u (UTC); it starts over on the 1st.\n\n",
				static_cast<unsigned long long>(share / 1000000000ULL), month / 100, month % 100);
		std::printf("%-28s %-10s %-10s %-10s %8s %8s %10s  %s\n", "LABEL", "ADDED", "EXPIRES", "LAST USED", "SESSIONS", "HOURS",
			"GB GUESTS", "GB THIS MONTH");
		for(const KeptKey &k : kept)
		{
			auto u = used.find(k.key.hash);
			const RelayKeyUsage none;
			const RelayKeyUsage &x = u == used.end() ? none : u->second;
			std::string expiry = k.key.expires ? DateText(k.key.expires) : std::string("never");
			if(k.key.expires && now > k.key.expires)
				expiry += " (ran out)";
			std::printf("%-28s %-10s %-10s %-10s %8llu %8s %10s  %s\n", (k.key.name.empty() ? "(no label)" : k.key.name).c_str(),
				DateText(k.added).c_str(), expiry.c_str(), DateText(x.last_used).c_str(),
				static_cast<unsigned long long>(x.sessions), Hours(x.seconds).c_str(), Gb(x.bytes_to_guests).c_str(),
				this_month(x).c_str());
		}
		// Signed supporter keys that were used here, and the ones revoked: their expiry is in the key
		std::set<std::string> listed;
		auto revoked = [&](const std::string &id) { return std::find(all_revoked.begin(), all_revoked.end(), id) != all_revoked.end(); };
		for(const RelayKeyUsage *x : supporters)
		{
			const std::string id = x->account.substr(3);
			listed.insert(id);
			std::printf("%-28s %-10s %-10s %-10s %8llu %8s %10s  %s\n", ("supporter " + id).c_str(), "-",
				revoked(id) ? "revoked" : "in the key", DateText(x->last_used).c_str(),
				static_cast<unsigned long long>(x->sessions), Hours(x->seconds).c_str(), Gb(x->bytes_to_guests).c_str(),
				this_month(*x).c_str());
		}
		for(const std::string &id : all_revoked)
		{
			if(listed.insert(id).second)
				std::printf("%-28s %-10s %-10s %-10s %8d %8s %10s  %s\n", ("supporter " + id).c_str(), "-", "revoked", "-", 0, "0.0",
					"0.0", "-");
		}
		// Where the revocations come from, and how fresh the project's list is
		std::printf("\nRevoked supporter keys: %zu in %s", revoked_ids.size(), revoked_file.string().c_str());
		std::error_code ec;
		if(fs::exists(shared_revoked_file, ec))
		{
			// The file is written anew after every fetch that worked: its time is the last good one
			const auto written = fs::last_write_time(shared_revoked_file, ec);
			const auto age = ec ? std::chrono::seconds(0)
				: std::chrono::duration_cast<std::chrono::seconds>(fs::file_time_type::clock::now() - written);
			std::printf(", %zu in the project's list (%s, fetched %s)", shared_revoked_ids.size(),
				shared_revoked_file.string().c_str(), ec ? "at an unknown time" : AgoText(static_cast<int64_t>(age.count())).c_str());
		}
		std::printf(".\n");
		return 0;
	}

	// The commands that print links take the address and port the relay ran with last, unless given
	if(!command.empty())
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
		else if(command.empty())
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
		// For the person who pastes it: "controltogether-relay://…", which apps from 0.9.0 read
		return WithNewScheme(EncodeRelayLink(l));
	};

	// A new key: shown here once, kept only as its hash
	std::string first_key;
	auto add_key = [&](const std::string &label, uint64_t until) {
		KeptKey k;
		const std::string key = MakeRelayAccessKey();
		if(key.empty())
			return std::string();
		k.key.hash = RelayAccessKeyHash(key);
		k.key.name = label;
		k.key.expires = until;
		k.added = NowUnix() / 86400 * 86400;
		kept.push_back(k);
		return WriteKeys(keys_file, kept) ? key : std::string();
	};
	if(command == "key add")
	{
		const std::string key = add_key(command_arg, expires);
		if(key.empty())
		{
			std::fprintf(stderr, "Cannot write %s.\n", keys_file.string().c_str());
			return 1;
		}
		std::printf("%s\n", link_with(key).c_str());
		std::fprintf(stderr, "The link for %s%s%s. Give it to them now: only a hash of its key is kept, it cannot be shown again.\n",
			command_arg.c_str(), expires ? ", until " : "", expires ? DateText(expires).c_str() : "");
		return 0;
	}
	if(command == "link")
	{
		std::printf("%s\n", link_with(std::string()).c_str());
		return 0;
	}

	std::error_code ec;
	if(!fs::exists(keys_file, ec) && !open)
	{
		// The first start: one key, so that the relay is not open to strangers from the start
		first_key = add_key("first", 0);
		if(first_key.empty())
		{
			std::fprintf(stderr, "Cannot write %s. Name another folder with --data.\n", keys_file.string().c_str());
			return 1;
		}
	}

	// What each key used: kept across restarts, written now and then and at the end. This month's
	// count goes into the relay, for the share.
	const std::map<std::string, RelayKeyUsage> usage_before = ReadUsage(usage_file);

	RelayConfig config;
	config.port = port;
	config.identity = identity;
	config.open = open;
	config.access_keys = AccessKeys(kept);
	if(takes_supporter_keys)
	{
		config.check_supporter_key = [supporter_public](const std::string &key) {
			return CheckSupporterKey(key, supporter_public, NowUnix());
		};
		config.revoked_supporter_ids = AllRevoked(revoked_ids, shared_revoked_ids);
	}
	config.max_peers = max_peers;
	config.max_sessions = max_sessions;
	config.key_month_bytes = key_month_bytes;
	config.max_kbps = max_kbps;
	for(const auto &entry : usage_before)
		config.month_before.push_back(entry.second);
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
	// For the commands that print links later: where this relay is reached (no key in it)
	WritePrivateFile(link_file, link_with(std::string()) + "\n");

	std::printf("controltogether-relay %s (co-play protocol %u)\n\n", PSRPT_RELAY_VERSION, static_cast<unsigned>(kProtocolVersion));
	if(open)
		std::printf("This relay takes every host that has its link. Paste it into the app\n"
			"(Host a session, Relay, Your own relay):\n\n    %s\n\n", link_with(std::string()).c_str());
	else if(!first_key.empty())
		std::printf("%s Paste its link into the app (Host a session, Relay, Your own relay). Only hosts\n"
			"with an access key get in; this link has the first one, shown only now:\n\n    %s\n\n"
			"More keys: controltogether-relay key add LABEL\n\n", made ? "A new relay." : "This relay.", link_with(first_key).c_str());
	else
		std::printf("This relay takes hosts with one of its %zu access keys (controltogether-relay key list; a new one:\n"
			"controltogether-relay key add LABEL). Its link, without a key:\n\n    %s\n\n", kept.size(), link_with(std::string()).c_str());
	if(takes_supporter_keys && !open)
		std::printf("It also takes hosts with a signed supporter key of the project (%zu revoked: %s,\n"
			"and %s, the project's list where it is fetched).\n\n", config.revoked_supporter_ids.size(),
			revoked_file.string().c_str(), shared_revoked_file.string().c_str());
	if(key_month_bytes && !open)
		std::printf("Each access key may send %llu GB a month (UTC) to its guests; then it gets no relay\n"
			"until the 1st (controltogether-relay key list shows the use).\n\n", static_cast<unsigned long long>(key_month_bytes / 1000000000ULL));
	if(max_kbps)
		std::printf("Hosts are asked to send at most %u kbit/s for each guest (apps from 0.9.5 on keep to it).\n\n",
			static_cast<unsigned>(max_kbps));
	if(guessed)
		std::printf("This machine's address on the internet could not be found out; the link names\n"
			"%s. If hosts and guests reach this relay under another name or address,\n"
			"start it with --address NAME.\n\n", address.c_str());
	if(config.web.enabled)
		std::printf("Open UDP ports %u (the hosts and guests in the app) and %u (guests in a web\n"
			"browser) to this machine, in its firewall and in the router or cloud in front of it.\n\n",
			static_cast<unsigned>(port), static_cast<unsigned>(web_port));
	else
		std::printf("Open UDP port %u to this machine, in its firewall and in the router or cloud in\n"
			"front of it.%s\n\n", static_cast<unsigned>(port),
			WebGuestsSupported() ? "" : " This build takes no guests in a web browser.");
	std::fflush(stdout);

	std::signal(SIGINT, OnSignal);
	std::signal(SIGTERM, OnSignal);

	auto save_usage = [&] { WriteUsage(usage_file, AddUsage(usage_before, relay.Usage()), key_month_bytes); };

	Log("Waiting for hosts");
	RelayStatus last = relay.Status();
	auto last_report = std::chrono::steady_clock::now();
	auto last_keys_check = last_report;
	auto last_usage_save = last_report;
	std::string keys_stamp = KeysStamp(keys_file);
	// Both lists of revoked supporter keys: this relay's own, and the project's fetched next to it
	auto revoked_stamps = [&] { return KeysStamp(revoked_file) + "|" + KeysStamp(shared_revoked_file); };
	std::string revoked_stamp = revoked_stamps();
	std::vector<std::string> all_revoked = config.revoked_supporter_ids;
	uint64_t last_from_host = 0;
	uint64_t last_to_guests = 0;
	while(!g_stop)
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
		const auto now = std::chrono::steady_clock::now();
		// Keys added or revoked while it runs, by hand or with "key add" / "key revoke"
		if(now - last_keys_check >= std::chrono::seconds(2))
		{
			last_keys_check = now;
			const std::string stamp = KeysStamp(keys_file);
			if(stamp != keys_stamp)
			{
				keys_stamp = stamp;
				std::vector<std::string> notes;
				kept = ReadKeys(keys_file, &notes);
				for(const std::string &n : notes)
					Log(n);
				relay.SetAccess(open, AccessKeys(kept));
				Log("Access keys read again: " + std::to_string(kept.size()));
			}
			const std::string stamp_revoked = revoked_stamps();
			if(takes_supporter_keys && stamp_revoked != revoked_stamp)
			{
				revoked_stamp = stamp_revoked;
				std::vector<std::string> notes;
				revoked_ids = ReadRevokedIds(revoked_file, &notes);
				shared_revoked_ids = ReadRevokedIds(shared_revoked_file, &notes);
				for(const std::string &n : notes)
					Log(n);
				// The project's list is written anew after every fetch: said only when it changed
				const std::vector<std::string> now_revoked = AllRevoked(revoked_ids, shared_revoked_ids);
				if(now_revoked != all_revoked)
				{
					all_revoked = now_revoked;
					relay.SetRevokedSupporterIds(all_revoked);
					Log("Revoked supporter keys read again: " + std::to_string(all_revoked.size()));
				}
			}
		}
		if(now - last_usage_save >= std::chrono::seconds(60))
		{
			last_usage_save = now;
			save_usage();
		}
		RelayStatus s = relay.Status();
		const double seconds = std::chrono::duration<double>(now - last_report).count();
		if(s.guests != last.guests || s.sessions != last.sessions || (s.host && seconds >= 60))
		{
			if(seconds >= 60 || s.guests != last.guests || s.sessions != last.sessions)
			{
				// How many, and how much: nothing about who the hosts are
				std::string line = std::to_string(s.sessions) + (s.sessions == 1 ? " session, " : " sessions, ")
					+ std::to_string(s.guests) + (s.guests == 1 ? " guest" : " guests");
				if(s.browsers)
					line += " (" + std::to_string(s.browsers) + " in a web browser)";
				if(seconds >= 1)
					line += ", " + Mbit(s.bytes_from_host - last_from_host, seconds) + " Mbit/s from the hosts, "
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
	save_usage();
	return 0;
}
