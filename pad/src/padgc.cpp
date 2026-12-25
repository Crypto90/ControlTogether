// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// controltogether-pad with a game computer (padgc.h): finding, pairing, waking and playing
// with the controller only, with co-play's game computer protocol exactly as the app uses it
// (gui/src/qmlbackend_gc.cpp, gui/src/streamsession_gc.cpp). It asks for the controllers only
// (kGcFeaturePadsOnly): a game computer of 1.0.0 sends no picture and no sound then; the smallest
// picture and the sound that one before it sends all the same are thrown away without being decoded.

#include "padgc.h"

#include <coplay/gamecomputer.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <unistd.h>
#endif

static_assert(PAD_GC_PORT_DEFAULT == coplay::kGameComputerPort, "the game computer's port");
static_assert(PAD_GC_ID_SIZE == coplay::kGameComputerIdSize, "a game computer's id");
static_assert(PAD_GC_KEY_SIZE == coplay::kKeySize, "a pair key");

namespace {

constexpr uint32_t kSearchResendMs = 500;
constexpr uint32_t kAskTimeoutMs = 3000;
constexpr uint32_t kPairTimeoutMs = 6000;
constexpr uint32_t kRetryPauseMs = 1000;
constexpr uint64_t kWarningIntervalMs = 1000;
constexpr uint16_t kWakePort = 9;
constexpr size_t kLineBufSize = PAD_LINE_MAX + 3; // the line, "\r\n" and the NUL

void Emit(const PadIo *io, PadOut &out)
{
	io->emit(&out, io->user);
}

void EmitSimple(const PadIo *io, const char *event)
{
	PadOut out;
	pad_out_begin(&out, event);
	Emit(io, out);
}

void Log(const PadIo *io, char level, const char *fmt, ...)
{
	char text[512];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(text, sizeof(text), fmt, ap);
	va_end(ap);
	if(io->log)
		io->log(level, text, io->user);
}

/** Nothing answered at all: on a Mac, why that may be (pad_warns_local_network) */
void WarnLocalNetwork(const PadIo *io)
{
	if(!pad_warns_local_network())
		return;
	PadOut out;
	pad_out_local_network_warning(&out, false);
	Emit(io, out);
}

/** An error line; returns the exit code */
int Fail(const PadIo *io, int code, const char *error_code, const std::string &message, const std::string &detail = std::string())
{
	PadOut out;
	pad_out_begin(&out, "error");
	pad_out_str(&out, "code", error_code);
	pad_out_str(&out, "message", message.c_str());
	if(!detail.empty())
		pad_out_str(&out, "detail", detail.c_str());
	Emit(io, out);
	return code;
}

void Wipe(void *p, size_t n)
{
	volatile unsigned char *v = static_cast<volatile unsigned char *>(p);
	while(n--)
		*v++ = 0;
}

std::string Hex(const uint8_t *data, size_t size)
{
	std::string s(2 * size + 1, '\0');
	pad_hex_encode(data, size, &s[0]);
	s.resize(2 * size);
	return s;
}

bool Blank(const char *s, long n)
{
	for(long i = 0; i < n; i++)
	{
		if(s[i] != ' ' && s[i] != '\t')
			return false;
	}
	return true;
}

/** The next line that is not blank (PAD_LINE_EOF, PAD_LINE_TOO_LONG or its length) */
long ReadLine(const PadIo *io, char *buf, size_t size)
{
	long n;
	do
		n = io->read_line(buf, size, io->user);
	while(n >= 0 && Blank(buf, n));
	return n;
}

/** Where --host is, on the game computer's port: IPv4 first, as the app (a game computer answers there) */
bool ResolveHost(const char *host, uint16_t port, coplay::Address &out, std::string *error)
{
	std::vector<coplay::Address> list;
	if(!coplay::Resolve(host, port, list, error) || list.empty())
		return false;
	auto v4 = std::find_if(list.begin(), list.end(), [](const coplay::Address &a) { return !a.IsIPv6(); });
	out = v4 != list.end() ? *v4 : list.front();
	return true;
}

/** An answer's address without its port: "1.2.3.4", "::1" */
std::string HostOf(const coplay::Address &from)
{
	std::string address = from.ToString();
	const size_t colon = address.rfind(':');
	if(colon != std::string::npos)
		address = address.substr(0, colon);
	if(address.size() > 2 && address.front() == '[' && address.back() == ']')
		address = address.substr(1, address.size() - 2);
	return address;
}

/** The IPv4 broadcast addresses of this computer's networks that are up (as the app asks them) */
std::vector<std::string> NetworkBroadcasts()
{
	std::vector<std::string> out;
	auto add = [&out](const in_addr &a) {
		char text[INET_ADDRSTRLEN] = {};
		if(inet_ntop(AF_INET, &a, text, sizeof(text)) && std::find(out.begin(), out.end(), text) == out.end())
			out.push_back(text);
	};
#ifdef _WIN32
	ULONG size = 16384;
	std::vector<uint8_t> buf(size);
	const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
	ULONG r = GetAdaptersAddresses(AF_INET, flags, nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buf.data()), &size);
	if(r == ERROR_BUFFER_OVERFLOW)
	{
		buf.resize(size);
		r = GetAdaptersAddresses(AF_INET, flags, nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buf.data()), &size);
	}
	if(r != NO_ERROR)
		return out;
	for(auto *a = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buf.data()); a; a = a->Next)
	{
		if(a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
			continue;
		for(auto *u = a->FirstUnicastAddress; u; u = u->Next)
		{
			const sockaddr *sa = u->Address.lpSockaddr;
			const ULONG prefix = u->OnLinkPrefixLength;
			if(!sa || sa->sa_family != AF_INET || prefix == 0 || prefix >= 31)
				continue;
			const uint32_t ip = ntohl(reinterpret_cast<const sockaddr_in *>(sa)->sin_addr.s_addr);
			in_addr b;
			b.s_addr = htonl(ip | ~(0xffffffffu << (32 - prefix)));
			add(b);
		}
	}
#else
	struct ifaddrs *list = nullptr;
	if(getifaddrs(&list) != 0)
		return out;
	for(struct ifaddrs *i = list; i; i = i->ifa_next)
	{
		if(!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) || (i->ifa_flags & IFF_LOOPBACK)
			|| !(i->ifa_flags & IFF_BROADCAST) || !i->ifa_broadaddr || i->ifa_broadaddr->sa_family != AF_INET)
			continue;
		add(reinterpret_cast<const sockaddr_in *>(i->ifa_broadaddr)->sin_addr);
	}
	freeifaddrs(list);
#endif
	return out;
}

/** Where a search goes: that address alone, or the whole network and each of this computer's */
std::vector<coplay::Address> SearchAddresses(const char *host, uint16_t port, const PadIo *io)
{
	std::vector<coplay::Address> to;
	if(host)
	{
		coplay::Address a;
		std::string error;
		if(ResolveHost(host, port, a, &error))
			to.push_back(a);
		else
			Log(io, 'W', "Game computers: %s cannot be resolved (%s)", host, error.c_str());
		return to;
	}
	std::vector<std::string> list = NetworkBroadcasts();
	list.insert(list.begin(), "255.255.255.255");
	for(const std::string &text : list)
	{
		coplay::Address a;
		if(coplay::ParseAddress(text, port, a))
			to.push_back(a);
	}
	return to;
}

/** Asks for game computers and hands every answer to `answer` until it returns true or `running` ends */
class Searcher
{
	public:
		explicit Searcher(std::vector<coplay::Address> to) : to(std::move(to)) {}

		/** Sends the search to each address; false if it went nowhere */
		bool Send()
		{
			const std::string search = coplay::GameComputerSearchText();
			bool any = false;
			for(const coplay::Address &a : to)
			{
				coplay::UdpSocket &s = a.IsIPv6() ? v6 : v4;
				if(!s.IsOpen())
				{
					if(!s.OpenFor(a, nullptr))
						continue;
					s.EnableBroadcast();
				}
				if(s.SendTo(reinterpret_cast<const uint8_t *>(search.data()), search.size(), a))
					any = true;
			}
			return any;
		}

		/** Waits up to wait_ms for one answer; true with a game computer's (or an open app's) */
		bool Receive(int wait_ms, coplay::GameComputerInfo &info)
		{
			uint8_t buf[2048];
			const bool both = v4.IsOpen() && v6.IsOpen();
			for(coplay::UdpSocket *s : { &v4, &v6 })
			{
				if(!s->IsOpen())
					continue;
				coplay::Address from;
				const int n = s->RecvFrom(buf, sizeof(buf), from, both ? wait_ms / 2 : wait_ms);
				if(n <= 0 || !coplay::ParseGameComputerInfo(buf, static_cast<size_t>(n), info))
					continue;
				info.address = HostOf(from);
				return true;
			}
			if(!v4.IsOpen() && !v6.IsOpen())
				std::this_thread::sleep_for(std::chrono::milliseconds(wait_ms));
			return false;
		}

	private:
		std::vector<coplay::Address> to;
		coplay::UdpSocket v4, v6;
};

/** The game computer at `to`, as it answers a search */
bool AskWho(const coplay::Address &to, uint32_t timeout_ms, coplay::GameComputerInfo &out)
{
	Searcher searcher({ to });
	const uint64_t start = coplay::NowMs();
	uint64_t last_send = 0;
	while(coplay::ElapsedMs(coplay::NowMs(), start) < timeout_ms)
	{
		if(last_send == 0 || coplay::ElapsedMs(coplay::NowMs(), last_send) >= kSearchResendMs)
		{
			searcher.Send();
			last_send = coplay::NowMs();
		}
		coplay::GameComputerInfo info;
		if(searcher.Receive(20, info))
		{
			out = info;
			return true;
		}
	}
	return false;
}

const char *WaitingName(uint8_t waiting_for)
{
	switch(waiting_for)
	{
		case 0: return "picture";
		case coplay::kGcSwitchingWaitsForChoice: return "choice";
		default: return "mode_switch";
	}
}

} // namespace

// ---- What it prints ------------------------------------------------------------------------

coplay::PadState PadGcPadState(const ChiakiControllerState &s)
{
	coplay::PadState p;
	p.buttons = s.buttons;
	p.l2 = s.l2_state;
	p.r2 = s.r2_state;
	p.left_x = s.left_x;
	p.left_y = s.left_y;
	p.right_x = s.right_x;
	p.right_y = s.right_y;
	p.touch_id_next = s.touch_id_next;
	for(size_t i = 0; i < CHIAKI_CONTROLLER_TOUCHES_MAX && i < sizeof(p.touches) / sizeof(p.touches[0]); i++)
	{
		p.touches[i].x = s.touches[i].x;
		p.touches[i].y = s.touches[i].y;
		p.touches[i].id = s.touches[i].id;
	}
	p.gyro[0] = s.gyro_x;
	p.gyro[1] = s.gyro_y;
	p.gyro[2] = s.gyro_z;
	p.accel[0] = s.accel_x;
	p.accel[1] = s.accel_y;
	p.accel[2] = s.accel_z;
	p.orient[0] = s.orient_x;
	p.orient[1] = s.orient_y;
	p.orient[2] = s.orient_z;
	p.orient[3] = s.orient_w;
	return p;
}

void PadGcInfoLine(const coplay::GameComputerInfo &info, PadOut *out)
{
	pad_out_begin(out, "game_computer");
	pad_out_str(out, "host", info.address.c_str());
	pad_out_int(out, "port", info.port);
	pad_out_str(out, "name", info.name.c_str());
	pad_out_str(out, "kind", info.kind.empty() ? "pc" : info.kind.c_str());
	pad_out_str(out, "system", info.system.c_str());
	pad_out_str(out, "id", coplay::GameComputerIdToString(info.id).c_str());
	pad_out_str(out, "version", info.version.c_str());
	// The app is open there, but no controltogether-host runs: nothing to pair or play on
	pad_out_str(out, "state", info.open_app ? "app_only" : info.busy ? "busy" : "ready");
	if(info.busy && !info.open_app)
		pad_out_str(out, "busy_with", info.busy_with.c_str());
	if(!info.game.empty())
		pad_out_str(out, "game", info.game.c_str());
	char macs[coplay::kGameComputerMaxWake][18];
	const char *list[coplay::kGameComputerMaxWake];
	size_t count = 0;
	for(const std::string &text : info.wake)
	{
		uint8_t mac[6];
		if(count >= coplay::kGameComputerMaxWake || !pad_mac_parse(text.c_str(), mac))
			continue;
		pad_mac_format(mac, macs[count]);
		list[count] = macs[count];
		count++;
	}
	pad_out_str_list(out, "wake", list, count);
}

const char *PadGcEndCode(PadGcEnd end)
{
	switch(end)
	{
		case PadGcEnd::Stopped: return "stopped";
		case PadGcEnd::GcStopped: return "gc_stopped";
		case PadGcEnd::GcEnded: return "gc_ended";
		case PadGcEnd::SharingEnded: return "sharing_ended";
		case PadGcEnd::NotPaired: return "not_paired";
		case PadGcEnd::TakenOver: return "taken_over";
		case PadGcEnd::ConnectionLost: return "connection_lost";
		case PadGcEnd::NoAnswer: return "no_answer";
		case PadGcEnd::VersionMismatch: return "version_mismatch";
		case PadGcEnd::CannotShare: return "cannot_share";
		case PadGcEnd::StartTimeout: return "start_timeout";
		case PadGcEnd::ConnectFailed:
		default: return "connect_failed";
	}
}

const char *PadGcEndText(PadGcEnd end)
{
	switch(end)
	{
		case PadGcEnd::Stopped: return "The session was stopped.";
		case PadGcEnd::GcStopped: return "The game computer stopped: its controltogether-host ended, or it went to sleep.";
		case PadGcEnd::GcEnded: return "The game computer ended the session.";
		case PadGcEnd::SharingEnded: return "The game computer's picture stopped for good (a shared window was closed), and the session with it.";
		case PadGcEnd::NotPaired: return "The game computer does not know this computer (any more): pair again.";
		case PadGcEnd::TakenOver: return "Another app took over the game computer.";
		case PadGcEnd::ConnectionLost: return "Nothing came from the game computer for a while: the session broke off.";
		case PadGcEnd::NoAnswer: return "The game computer does not answer. Is controltogether-host running there, and is this its address (and port)?";
		case PadGcEnd::VersionMismatch: return "The game computer speaks another version of the protocol: update ControlTogether there.";
		case PadGcEnd::CannotShare: return "The game computer could not start its picture, which a game computer before ControlTogether 1.0.0 needs for every session.";
		case PadGcEnd::StartTimeout: return "The game computer did not start in time, or nobody chose on its screen what to share.";
		case PadGcEnd::ConnectFailed:
		default: return "The session with the game computer did not come up.";
	}
}

bool PadGcEndIsError(PadGcEnd end)
{
	return end != PadGcEnd::Stopped && end != PadGcEnd::GcStopped;
}

PadGcEnd PadGcEndOfBye(coplay::GcByeReason reason)
{
	switch(reason)
	{
		case coplay::GcByeReason::Stopped: return PadGcEnd::GcStopped;
		case coplay::GcByeReason::SharingEnded: return PadGcEnd::SharingEnded;
		case coplay::GcByeReason::Unpaired: return PadGcEnd::NotPaired;
		case coplay::GcByeReason::TakenOver: return PadGcEnd::TakenOver;
		case coplay::GcByeReason::Quit:
		default: return PadGcEnd::GcEnded;
	}
}

void pad_gc_app_name(char *out, size_t size)
{
	std::string computer;
#ifdef _WIN32
	wchar_t wide[256];
	DWORD n = sizeof(wide) / sizeof(wide[0]);
	if(GetComputerNameExW(ComputerNamePhysicalDnsHostname, wide, &n) && n > 0)
	{
		char utf8[512];
		const int len = WideCharToMultiByte(CP_UTF8, 0, wide, static_cast<int>(n), utf8, sizeof(utf8), nullptr, nullptr);
		if(len > 0)
			computer.assign(utf8, static_cast<size_t>(len));
	}
#else
	char host[256] = {};
	if(gethostname(host, sizeof(host) - 1) == 0)
		computer = host;
#endif
	// As the app names its computer: "MacBook.local" is "MacBook"
	const std::string local = ".local";
	if(computer.size() > local.size() && computer.compare(computer.size() - local.size(), local.size(), local) == 0)
		computer.resize(computer.size() - local.size());
	const std::string name = coplay::TruncateUtf8(computer.empty() ? "CryptoPad" : "CryptoPad on " + computer, coplay::kMaxNameLength);
	snprintf(out, size, "%s", name.c_str());
}

// ---- discover ------------------------------------------------------------------------------

struct PadGcSearch
{
	PadIo io;
	void (*on_answer)(void *user) = nullptr;
	void *answer_user = nullptr;
	std::unique_ptr<Searcher> searcher;
	std::atomic<bool> running{true};
	std::thread thread;
	std::vector<coplay::GameComputerId> seen;

	void Run()
	{
		uint64_t last_send = coplay::NowMs();
		while(running)
		{
			if(coplay::ElapsedMs(coplay::NowMs(), last_send) >= kSearchResendMs)
			{
				searcher->Send();
				last_send = coplay::NowMs();
			}
			coplay::GameComputerInfo info;
			if(!searcher->Receive(20, info))
				continue;
			// Each once, as the app lists them (under the address that answered first)
			if(std::find(seen.begin(), seen.end(), info.id) != seen.end())
				continue;
			seen.push_back(info.id);
			PadOut out;
			PadGcInfoLine(info, &out);
			if(running)
				Emit(&io, out);
			if(on_answer)
				on_answer(answer_user);
		}
	}
};

PadGcSearch *pad_gc_search_start(const char *host, uint16_t port, const PadIo *io, void (*on_answer)(void *user),
	void *answer_user)
{
	std::vector<coplay::Address> to = SearchAddresses(host, port, io);
	if(to.empty())
		return nullptr;
	auto search = std::make_unique<PadGcSearch>();
	search->io = *io;
	search->on_answer = on_answer;
	search->answer_user = answer_user;
	search->searcher = std::make_unique<Searcher>(std::move(to));
	if(!search->searcher->Send())
	{
		Log(io, 'W', "Game computers: the search could not be sent");
		return nullptr;
	}
	PadGcSearch *raw = search.get();
	raw->thread = std::thread([raw]() { raw->Run(); });
	return search.release();
}

void pad_gc_search_stop(PadGcSearch *search)
{
	if(!search)
		return;
	search->running = false;
	if(search->thread.joinable())
		search->thread.join();
	delete search;
}

// ---- pair ----------------------------------------------------------------------------------

/** The next PIN waits after too many tries that went wrong, as the app says it */
static std::string WaitText(uint32_t seconds)
{
	return "Too many tries to pair with it went wrong. It shows a new PIN in " + coplay::GcWaitText(seconds) + ". On the computer itself "
		"you get one at once: Show a PIN in its app under Settings › Game computer, or controltogether-host pair.";
}

int pad_gc_pair(const PadArgs *args, const PadIo *io)
{
	coplay::Address to;
	std::string error;
	if(!ResolveHost(args->host, args->port, to, &error))
		return Fail(io, PAD_EXIT_FAILED, "bad_host", "Could not find the address given with --host.", error);

	// Who answers there: its id is part of the pairing
	coplay::GameComputerInfo info;
	if(!AskWho(to, kAskTimeoutMs, info))
	{
		WarnLocalNetwork(io);
		return Fail(io, PAD_EXIT_FAILED, "no_answer",
			"No game computer answers at that address. Is controltogether-host running there, and is this its address (and --port)?");
	}
	if(info.open_app)
		return Fail(io, PAD_EXIT_FAILED, "app_only",
			"ControlTogether is open on that computer, but it is no game computer: controltogether-host does not run there. "
			"Set it up there first (docs/game-computer.md).");

	coplay::GameComputerId app_id = coplay::RandomGameComputerId();
	if(args->app_id_set)
		std::copy(args->app_id, args->app_id + sizeof(args->app_id), app_id.begin());
	char name[64];
	pad_gc_app_name(name, sizeof(name));
	Log(io, 'I', "Asking \"%s\" (%s) to show a PIN for \"%s\"", info.name.c_str(), HostOf(to).c_str(), name);
	const coplay::GcPinAsk ask = coplay::AskGameComputerForPin(to, app_id, name, kAskTimeoutMs);
	if(!ask.answered)
		return Fail(io, PAD_EXIT_FAILED, "no_answer", coplay::IsHomeAddress(to)
			? "The game computer did not answer when asked to show a PIN."
			: "The game computer did not answer when asked to show a PIN. From another network it pairs only where that is allowed: "
			"controltogether-host set pairing anywhere.");
	if(ask.wait_seconds > 0)
		return Fail(io, PAD_EXIT_FAILED, "too_many_tries", WaitText(ask.wait_seconds));

	PadOut out;
	pad_out_begin(&out, "pin_shown");
	pad_out_str(&out, "name", info.name.c_str());
	// Not on the screen: `controltogether-host pair` there shows it (a computer without a desktop)
	pad_out_bool(&out, "on_screen", ask.shown);
	pad_out_int(&out, "seconds", ask.seconds_left);
	Emit(io, out);

	char line[kLineBufSize];
	const long n = ReadLine(io, line, sizeof(line));
	if(n == PAD_LINE_EOF)
		return Fail(io, PAD_EXIT_FAILED, "cancelled", "stdin ended before the PIN came: nothing was paired.");
	if(n == PAD_LINE_TOO_LONG)
		return Fail(io, PAD_EXIT_USAGE, "bad_input", "The line with the PIN is longer than 4096 bytes.");
	PadPinInput pin;
	PadError err;
	const bool parsed = pad_parse_pin_input(line, static_cast<size_t>(n), &pin, &err);
	Wipe(line, sizeof(line));
	if(!parsed)
		return Fail(io, PAD_EXIT_USAGE, err.code, err.message);
	if(pin.stop)
		return Fail(io, PAD_EXIT_FAILED, "cancelled", "Stopped before the PIN came: nothing was paired.");

	coplay::GcPairOutcome outcome = coplay::PairWithGameComputer(to, app_id, name, info.id, pin.pin, kPairTimeoutMs);
	Wipe(&pin, sizeof(pin));
	switch(outcome.result)
	{
		case coplay::GcPairResult::Paired:
			break;
		case coplay::GcPairResult::WrongPin:
			return Fail(io, PAD_EXIT_FAILED, "wrong_pin",
				"That is not the PIN the game computer shows. Pair again and type it once more: it has a few tries.");
		case coplay::GcPairResult::NoPin:
			return Fail(io, PAD_EXIT_FAILED, "pin_expired",
				"The game computer has no PIN up any more: it ran out after 5 minutes, or was used. Pair again for a new one.");
		case coplay::GcPairResult::NoTriesLeft:
			return Fail(io, PAD_EXIT_FAILED, "too_many_tries", outcome.wait_seconds > 0 ? WaitText(outcome.wait_seconds)
				: "The PIN was typed wrong too often. Pair again for a new one.");
		case coplay::GcPairResult::NoAnswer:
		case coplay::GcPairResult::Failed:
		default:
			return Fail(io, PAD_EXIT_FAILED, "no_answer", "The game computer stopped answering while pairing.");
	}

	pad_out_begin(&out, "paired");
	pad_out_str(&out, "host", args->host);
	pad_out_int(&out, "port", args->port);
	pad_out_str(&out, "id", coplay::GameComputerIdToString(outcome.host_id).c_str());
	pad_out_str(&out, "name", outcome.name.empty() ? info.name.c_str() : outcome.name.c_str());
	pad_out_str(&out, "kind", outcome.kind.empty() ? "pc" : outcome.kind.c_str());
	pad_out_str(&out, "app_id", Hex(app_id.data(), app_id.size()).c_str());
	std::string key = Hex(outcome.key.data(), outcome.key.size());
	pad_out_str(&out, "pair_key", key.c_str());
	Emit(io, out);
	Wipe(&out, sizeof(out));
	Wipe(&key[0], key.size());
	Wipe(outcome.key.data(), outcome.key.size());
	return 0;
}

// ---- wake ----------------------------------------------------------------------------------

int pad_gc_wake(const PadArgs *args, const PadIo *io)
{
	// As the app's Wake up & play: to every network here, and to where it was
	std::vector<coplay::Address> to;
	std::vector<std::string> list = NetworkBroadcasts();
	list.insert(list.begin(), "255.255.255.255");
	for(const std::string &text : list)
	{
		coplay::Address a;
		if(coplay::ParseAddress(text, kWakePort, a))
			to.push_back(a);
	}
	coplay::Address where;
	std::string error;
	if(!ResolveHost(args->host, kWakePort, where, &error))
		return Fail(io, PAD_EXIT_FAILED, "bad_host", "Could not find the address given with --host.", error);
	to.push_back(where);
	const std::vector<std::string> macs(args->macs, args->macs + args->mac_count);
	const size_t sent = coplay::SendWakeOnLan(macs, to);
	Log(io, 'I', "Sent %u magic packet(s) for %u adapter(s) to %u address(es)", static_cast<unsigned>(sent),
		static_cast<unsigned>(macs.size()), static_cast<unsigned>(to.size()));
	if(sent == 0)
		return Fail(io, PAD_EXIT_FAILED, "wake_failed", "Could not send the wake-up packets. Check that this computer is connected.");
	PadOut out;
	pad_out_begin(&out, "woken");
	pad_out_int(&out, "packets", static_cast<long long>(sent));
	Emit(io, out);
	return 0;
}

// ---- play ----------------------------------------------------------------------------------

namespace {

/** What stdin's reader and the session share */
struct GcPlay
{
	PadIo io;
	std::mutex mutex;
	std::condition_variable cond;
	// With mutex
	bool stop = false; // {"cmd":"stop"}, or stdin ended
	bool take_over = false; // {"cmd":"take_over"}
	bool ended = false; // the session ended by itself
	PadGcEnd end = PadGcEnd::Stopped;
	std::string end_detail;
	std::shared_ptr<coplay::GameComputerClient> client; // connecting or playing
	bool playing = false; // SetPads() goes to client
	coplay::PadState pad; // the latest from stdin
	uint8_t rumble_left = 0, rumble_right = 0; // as printed last
	int pads = -1;
	std::string pads_problem;
};

void Warn(GcPlay &play, const char *code, const char *message, uint64_t &last_ms, unsigned int &skipped)
{
	// At most one a second, as for a console
	const uint64_t now = coplay::NowMs();
	if(last_ms && now - last_ms < kWarningIntervalMs)
	{
		skipped++;
		return;
	}
	if(skipped)
		Log(&play.io, 'W', "%u more lines on stdin were skipped", skipped);
	skipped = 0;
	last_ms = now;
	PadOut out;
	pad_out_begin(&out, "warning");
	pad_out_str(&out, "code", code);
	pad_out_str(&out, "message", message);
	Emit(&play.io, out);
}

void ReadStdin(std::shared_ptr<GcPlay> play)
{
	PadInputState input;
	PadFilter filter;
	// The touchpad's numbers of a DualSense; a game computer's controller has none (an Xbox 360 pad)
	pad_input_init(&input, true);
	pad_filter_init(&filter);
	std::vector<char> line(kLineBufSize);
	uint64_t warned_ms = 0;
	unsigned int skipped = 0;
	while(true)
	{
		const long n = play->io.read_line(line.data(), line.size(), play->io.user);
		if(n == PAD_LINE_EOF)
			break;
		if(n == PAD_LINE_TOO_LONG)
		{
			Warn(*play, "bad_input", "A line on stdin was longer than 4096 bytes and was skipped.", warned_ms, skipped);
			continue;
		}
		if(Blank(line.data(), n))
			continue;
		PadLineResult res;
		PadError err;
		if(!pad_input_apply_line(&input, line.data(), static_cast<size_t>(n), &res, &err))
		{
			Warn(*play, err.code, err.message, warned_ms, skipped);
			continue;
		}
		if(res.kind == PAD_LINE_STOP)
			break;
		switch(res.kind)
		{
			case PAD_LINE_TAKE_OVER:
			{
				std::lock_guard<std::mutex> lock(play->mutex);
				play->take_over = true;
				play->cond.notify_all();
				break;
			}
			case PAD_LINE_STANDBY:
				Warn(*play, "unsupported", "A game computer has no rest mode to send it to: the line was skipped.", warned_ms, skipped);
				break;
			case PAD_LINE_LOGIN_PIN:
				Wipe(res.login_pin, sizeof(res.login_pin));
				Warn(*play, "unsupported", "A game computer asks for no passcode: the line was skipped.", warned_ms, skipped);
				break;
			default:
				if(pad_filter_changed(&filter, &input.state))
				{
					// Held while it is sent: the session cannot stop meanwhile, nor an older state overtake it
					std::lock_guard<std::mutex> lock(play->mutex);
					play->pad = PadGcPadState(input.state);
					if(play->playing && play->client)
						play->client->SetPads({ play->pad });
				}
				break;
		}
	}
	// {"cmd":"stop"}, or stdin ended: the program that started this one is done with it, or gone
	std::shared_ptr<coplay::GameComputerClient> client;
	{
		std::lock_guard<std::mutex> lock(play->mutex);
		play->stop = true;
		client = play->client;
		play->cond.notify_all();
	}
	if(client)
		client->CancelConnect();
}

/** The name a Busy answer gives: "\"Alex on MacBook\" plays on the game computer now." */
std::string BusyWith(const std::string &error)
{
	const std::string tail = "\" plays on the game computer now.";
	if(error.size() > tail.size() + 1 && error.front() == '"' && error.compare(error.size() - tail.size(), tail.size(), tail) == 0)
		return error.substr(1, error.size() - tail.size() - 1);
	return std::string();
}

void EmitQuit(const PadIo *io, PadGcEnd end, const std::string &detail)
{
	PadOut out;
	pad_out_begin(&out, "quit");
	pad_out_str(&out, "reason", PadGcEndCode(end));
	pad_out_str(&out, "text", PadGcEndText(end));
	if(!detail.empty())
		pad_out_str(&out, "detail", detail.c_str());
	Emit(io, out);
}

} // namespace

int pad_gc_play(const PadArgs *args, const PadIo *io, const char *version)
{
	char first[kLineBufSize];
	const long len = ReadLine(io, first, sizeof(first));
	if(len == PAD_LINE_EOF)
		return Fail(io, PAD_EXIT_USAGE, "bad_input", "stdin ended before its first line, a JSON object with the keys.");
	if(len == PAD_LINE_TOO_LONG)
		return Fail(io, PAD_EXIT_USAGE, "bad_input", "The first line on stdin is longer than 4096 bytes.");
	PadGcPlayInput in;
	PadError err;
	const bool parsed = pad_parse_gc_play_input(first, static_cast<size_t>(len), &in, &err);
	Wipe(first, sizeof(first));
	if(!parsed)
		return Fail(io, PAD_EXIT_USAGE, err.code, err.message);

	coplay::GameComputerClientConfig config;
	std::string error;
	if(!ResolveHost(args->host, args->port, config.address, &error))
	{
		Wipe(&in, sizeof(in));
		return Fail(io, PAD_EXIT_FAILED, "bad_host", "Could not find the address given with --host.", error);
	}
	std::copy(in.app_id, in.app_id + sizeof(in.app_id), config.app_id.begin());
	std::copy(in.pair_key, in.pair_key + sizeof(in.pair_key), config.pair_key.begin());
	coplay::GameComputerId expected_id{};
	const bool check_id = in.have_id;
	std::copy(in.id, in.id + sizeof(in.id), expected_id.begin());
	Wipe(&in, sizeof(in));
	char name[64];
	pad_gc_app_name(name, sizeof(name));
	coplay::GcHello &hello = config.hello;
	hello.app_name = name;
	hello.app_version = version ? version : "";
	// The controllers only: no picture and no sound from a game computer of 1.0.0; one before it
	// starts its whole screen at the smallest it makes (coplay::kGcSmallestHeight), thrown away
	coplay::GcAskPadsOnly(hello);
	// One controller: player 1 (an Xbox 360 pad there; --dualsense changes nothing yet)
	hello.pads = 1;

	// First: a warning about a line on stdin comes after it
	EmitSimple(io, "connecting");
	auto play = std::make_shared<GcPlay>();
	play->io = *io;
	// Detached: when the session ends by itself it may still wait for a line; the program ends
	// without it (main.c's finish)
	std::thread(ReadStdin, play).detach();

	const uint64_t started = coplay::NowMs();
	unsigned int attempt = 0;
	PadGcEnd end = PadGcEnd::Stopped;
	std::string detail;
	std::shared_ptr<coplay::GameComputerClient> client;
	bool connected = false;
	while(true)
	{
		{
			std::lock_guard<std::mutex> lock(play->mutex);
			if(play->stop)
			{
				end = PadGcEnd::Stopped;
				detail.clear();
				break;
			}
			hello.take_over = play->take_over;
			client = std::make_shared<coplay::GameComputerClient>(config);
			play->client = client;
		}
		attempt++;
		coplay::GcRejectReason reject{};
		bool waited = false;
		error.clear();
		const bool ok = client->Connect(&error, &reject, [&](uint8_t waiting_for) {
			waited = true;
			Log(io, 'I', waiting_for == coplay::kGcSwitchingWaitsForChoice
				? "The game computer asks on its own screen what to share: somebody there has to choose"
				: "The game computer starts its picture");
			PadOut out;
			pad_out_begin(&out, "waiting");
			pad_out_str(&out, "for", WaitingName(waiting_for));
			Emit(io, out);
		});
		bool stop;
		{
			std::lock_guard<std::mutex> lock(play->mutex);
			stop = play->stop;
			if(!ok || stop)
				play->client.reset();
		}
		if(stop)
		{
			// Says goodbye if it had come up meanwhile
			client->Stop();
			end = PadGcEnd::Stopped;
			break;
		}
		if(ok)
		{
			connected = true;
			break;
		}
		Log(io, 'I', "Attempt %u: %s", attempt, error.c_str());
		if(reject == coplay::GcRejectReason::Busy)
		{
			// Another app plays there: it may be taken over ({"cmd":"take_over"}), or the wait ends
			PadOut out;
			pad_out_begin(&out, "busy");
			pad_out_str(&out, "busy_with", BusyWith(error).c_str());
			Emit(io, out);
			std::unique_lock<std::mutex> lock(play->mutex);
			play->cond.wait(lock, [&]() { return play->stop || play->take_over; });
			if(play->stop)
			{
				end = PadGcEnd::Stopped;
				break;
			}
			lock.unlock();
			Log(io, 'I', "Taking over");
			EmitSimple(io, "connecting");
			continue;
		}
		if(reject == coplay::GcRejectReason::NotPaired)
			end = PadGcEnd::NotPaired;
		else if(reject == coplay::GcRejectReason::Version)
			end = PadGcEnd::VersionMismatch;
		else if(reject == coplay::GcRejectReason::CannotShare)
		{
			end = PadGcEnd::CannotShare;
			detail = error;
		}
		else if(!waited && error.rfind("The game computer does not answer", 0) == 0)
		{
			// Not up yet (it wakes, its service starts): tried again for --retry-seconds, as the app
			end = PadGcEnd::NoAnswer;
			const uint64_t elapsed = coplay::ElapsedMs(coplay::NowMs(), started);
			if(elapsed + kRetryPauseMs < static_cast<uint64_t>(args->retry_seconds) * 1000)
			{
				std::unique_lock<std::mutex> lock(play->mutex);
				play->cond.wait_for(lock, std::chrono::milliseconds(kRetryPauseMs), [&]() { return play->stop; });
				continue;
			}
		}
		else if(waited)
		{
			end = PadGcEnd::StartTimeout;
			detail = error;
		}
		else
		{
			end = PadGcEnd::ConnectFailed;
			detail = error;
		}
		break;
	}

	if(connected)
	{
		const coplay::GcWelcome &w = client->Welcome();
		if(check_id && w.id != expected_id)
			Log(io, 'W', "The game computer at this address has another id than the one given: %s",
				coplay::GameComputerIdToString(w.id).c_str());
		Log(io, 'I', "Playing on \"%s\": %u controller(s)%s%s; %s", w.name.c_str(), w.status.pads,
			w.status.pads_problem.empty() ? "" : ": ", w.status.pads_problem.c_str(),
			(client->SharedFeatures() & coplay::kGcFeaturePadsOnly) ? "the controllers only, no picture or sound"
				: "it is older than 1.0.0 and sends its smallest picture and its sound, thrown away");
		PadOut out;
		pad_out_begin(&out, "connected");
		pad_out_str(&out, "name", w.name.c_str());
		pad_out_str(&out, "kind", w.kind.empty() ? "pc" : w.kind.c_str());
		pad_out_int(&out, "pads", w.status.pads);
		if(!w.status.pads_problem.empty())
			pad_out_str(&out, "pads_problem", w.status.pads_problem.c_str());
		if(!w.status.game.empty())
			pad_out_str(&out, "game", w.status.game.c_str());
		Emit(io, out);

		coplay::GameComputerClientCallbacks cb;
		// The picture and the sound: thrown away, not decoded
		cb.on_video = [](const coplay::AssembledFrame &) {};
		cb.on_audio = [](const uint8_t *, size_t) {};
		std::weak_ptr<GcPlay> weak = play;
		cb.on_status = [weak](const coplay::GcStatus &s) {
			auto p = weak.lock();
			if(!p)
				return;
			bool rumble = false, pads = false;
			{
				std::lock_guard<std::mutex> lock(p->mutex);
				// Player 1's motors: this program's controller
				if(s.rumble_left[0] != p->rumble_left || s.rumble_right[0] != p->rumble_right)
				{
					p->rumble_left = s.rumble_left[0];
					p->rumble_right = s.rumble_right[0];
					rumble = true;
				}
				if(s.pads != p->pads || s.pads_problem != p->pads_problem)
				{
					p->pads = s.pads;
					p->pads_problem = s.pads_problem;
					pads = true;
				}
			}
			PadOut out;
			if(rumble)
			{
				pad_out_begin(&out, "rumble");
				pad_out_int(&out, "left", s.rumble_left[0]);
				pad_out_int(&out, "right", s.rumble_right[0]);
				Emit(&p->io, out);
			}
			if(pads)
			{
				pad_out_begin(&out, "pads");
				pad_out_int(&out, "count", s.pads);
				if(!s.pads_problem.empty())
					pad_out_str(&out, "problem", s.pads_problem.c_str());
				Emit(&p->io, out);
			}
		};
		cb.on_end = [weak](coplay::GcEnd how, coplay::GcByeReason bye, const std::string &text) {
			auto p = weak.lock();
			if(!p)
				return;
			std::lock_guard<std::mutex> lock(p->mutex);
			p->ended = true;
			p->end = how == coplay::GcEnd::Timeout ? PadGcEnd::ConnectionLost : PadGcEndOfBye(bye);
			p->end_detail = text;
			p->cond.notify_all();
		};
		{
			std::lock_guard<std::mutex> lock(play->mutex);
			play->pads = w.status.pads;
			play->pads_problem = w.status.pads_problem;
			client->Start(cb);
			play->playing = true;
			client->SetPads({ play->pad });
		}
		{
			std::unique_lock<std::mutex> lock(play->mutex);
			play->cond.wait(lock, [&]() { return play->stop || play->ended; });
			end = play->ended ? play->end : PadGcEnd::Stopped;
			detail = play->ended ? play->end_detail : std::string();
			play->playing = false;
			play->client.reset();
		}
		// Says goodbye: the game computer stops its picture and unplugs the controller
		client->Stop();
	}
	client.reset();

	if(end == PadGcEnd::NoAnswer)
		WarnLocalNetwork(io);
	EmitQuit(io, end, detail);
	if(!PadGcEndIsError(end))
		return 0;
	// A session that ended by itself, or never came up: also an error
	Fail(io, PAD_EXIT_FAILED, PadGcEndCode(end), PadGcEndText(end), detail);
	return PAD_EXIT_FAILED;
}
