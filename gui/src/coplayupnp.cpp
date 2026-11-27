// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "coplayupnp.h"

#include <miniupnpc/miniupnpc.h>
#include <miniupnpc/upnpcommands.h>
#include <miniupnpc/upnperrors.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <thread>

using Clock = std::chrono::steady_clock;
using Mapping = CoPlayPortMapping;

namespace {

/** UPnP's ConflictInMappingEntry: the router forwards that port to another device already. */
constexpr int kUpnpConflict = 718;
/** Never renew more often than this, whatever a router says about its lease. */
constexpr uint32_t kMinRenewS = 30;

/** What it takes to talk to the router again later: to renew, to take back. */
struct Gateway
{
	std::string control_url;
	std::string service_type;
	std::string lan_address;
};

std::string Trim(const char *text)
{
	std::string s = text ? text : "";
	size_t begin = s.find_first_not_of(" \t\r\n");
	if(begin == std::string::npos)
		return std::string();
	size_t end = s.find_last_not_of(" \t\r\n");
	return s.substr(begin, end - begin + 1);
}

std::string PortText(uint16_t port)
{
	return std::to_string(static_cast<unsigned>(port));
}

std::string ErrorText(int error)
{
	const char *text = strupnperror(error);
	return text ? std::string(text) : "error " + std::to_string(error);
}

/**
 * One thread that runs what it is given in the order it was given, and what is due later
 * (the renewals) when it is due. Started with the first job. When the program ends, every
 * forwarding still in place is taken back before it goes.
 */
class Worker
{
	public:
		static Worker &Get()
		{
			static Worker worker;
			return worker;
		}

		/** Set once the worker is gone at the end of the program; nothing is asked for after that. */
		static std::atomic<bool> &Gone()
		{
			static std::atomic<bool> gone{false};
			return gone;
		}

		~Worker();

		void Post(std::function<void()> job)
		{
			std::lock_guard<std::mutex> lock(mutex);
			jobs.push_back(std::move(job));
			StartLocked();
			cond.notify_all();
		}

		void PostAfter(uint32_t seconds, std::function<void()> job)
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(quit)
				return; // renewals end with the program
			later.emplace(Clock::now() + std::chrono::seconds(seconds), std::move(job));
			StartLocked();
			cond.notify_all();
		}

		/** A mapping that may hold forwardings; looked at once more when the program ends. */
		void Register(const std::shared_ptr<Mapping::Shared> &shared)
		{
			std::lock_guard<std::mutex> lock(mutex);
			live.erase(std::remove_if(live.begin(), live.end(),
				[](const std::weak_ptr<Mapping::Shared> &w) { return w.expired(); }), live.end());
			for(const auto &w : live)
			{
				if(w.lock() == shared)
					return;
			}
			live.push_back(shared);
		}

	private:
		Worker() = default;

		void StartLocked()
		{
			if(!thread.joinable())
				thread = std::thread([this] { Run(); });
		}

		void Run()
		{
			std::unique_lock<std::mutex> lock(mutex);
			for(;;)
			{
				std::function<void()> job;
				if(!jobs.empty())
				{
					job = std::move(jobs.front());
					jobs.pop_front();
				}
				else if(quit)
					return;
				else if(!later.empty() && later.begin()->first <= Clock::now())
				{
					job = std::move(later.begin()->second);
					later.erase(later.begin());
				}
				else
				{
					if(later.empty())
						cond.wait(lock);
					else
						cond.wait_until(lock, later.begin()->first);
					continue;
				}
				lock.unlock();
				job();
				lock.lock();
			}
		}

		std::mutex mutex;
		std::condition_variable cond;
		std::deque<std::function<void()>> jobs;
		std::multimap<Clock::time_point, std::function<void()>> later;
		std::vector<std::weak_ptr<Mapping::Shared>> live;
		bool quit = false;
		std::thread thread;
};

// Slow: each of these talks to the router, on the worker thread only

int AddMapping(const Gateway &gateway, uint16_t port, uint32_t lease_s, const std::string &description)
{
	const std::string port_text = PortText(port);
	const std::string lease_text = std::to_string(lease_s);
	return UPNP_AddPortMapping(gateway.control_url.c_str(), gateway.service_type.c_str(), port_text.c_str(),
		port_text.c_str(), gateway.lan_address.c_str(), description.c_str(), "UDP", nullptr, lease_text.c_str());
}

struct Entry
{
	std::string client;
	uint16_t port = 0;
	std::string description;
	uint32_t lease_s = 0;
};

/** What the router has for this UDP port, if it says. */
bool GetEntry(const Gateway &gateway, uint16_t port, Entry &entry)
{
	// Larger than miniupnpc fills them (16, 6, 80, 4 and 16 bytes)
	char client[64] = { 0 };
	char in_port[16] = { 0 };
	char description[96] = { 0 };
	char enabled[16] = { 0 };
	char lease[32] = { 0 };
	const std::string port_text = PortText(port);
	int r = UPNP_GetSpecificPortMappingEntry(gateway.control_url.c_str(), gateway.service_type.c_str(),
		port_text.c_str(), "UDP", nullptr, client, in_port, description, enabled, lease);
	if(r != UPNPCOMMAND_SUCCESS)
		return false; // mostly 714, NoSuchEntryInArray: nothing there
	entry.client = Trim(client);
	if(entry.client.empty())
		return false;
	long p = std::strtol(in_port, nullptr, 10);
	entry.port = p > 0 && p < 65536 ? static_cast<uint16_t>(p) : 0;
	entry.description = Trim(description);
	long l = std::strtol(lease, nullptr, 10);
	entry.lease_s = l > 0 ? static_cast<uint32_t>(l) : 0;
	return true;
}

/** One port: what is there already decides whether it is asked for at all. */
Mapping::PortResult MapPort(const Gateway &gateway, uint16_t port, const Mapping::Options &options, uint32_t &renew_s)
{
	Mapping::PortResult result;
	result.port = port;
	Entry entry;
	if(GetEntry(gateway, port, entry))
	{
		// (A router that does not say the port inside means the same one)
		const bool here = entry.client == gateway.lan_address && (entry.port == port || entry.port == 0);
		const bool own = Mapping::IsOwnDescription(entry.description, options.description);
		if(here && !own)
		{
			// Forwarded by hand to this computer: it stays exactly as the user made it
			result.outcome = Mapping::Outcome::Forwarded;
			return result;
		}
		if(!here)
		{
			// Another computer's (or another program's on this one): never taken over
			result.outcome = Mapping::Outcome::Taken;
			result.other = entry.client;
			if(entry.client == gateway.lan_address && entry.port)
				result.other += ":" + PortText(entry.port);
			return result;
		}
		// Left behind by this app (it ended without taking it back): renewed like a new one
	}

	uint32_t lease_s = options.lease_s;
	int r = AddMapping(gateway, port, lease_s, options.description);
	if(r != UPNPCOMMAND_SUCCESS && lease_s != 0 && Mapping::TryWithoutLease(r))
	{
		// Some routers only keep forwardings without an end; it is taken back when sharing stops
		lease_s = 0;
		r = AddMapping(gateway, port, lease_s, options.description);
	}
	if(r == UPNPCOMMAND_SUCCESS)
	{
		result.outcome = Mapping::Outcome::Opened;
		result.lease_s = lease_s;
		// A router may keep it for less than asked: renewed in time all the same
		uint32_t kept_s = 0;
		Entry kept;
		if(lease_s != 0 && GetEntry(gateway, port, kept) && kept.client == gateway.lan_address)
			kept_s = kept.lease_s;
		uint32_t renew = Mapping::RenewAfterS(lease_s, kept_s);
		if(renew != 0 && (renew_s == 0 || renew < renew_s))
			renew_s = renew;
	}
	else if(r == kUpnpConflict)
		result.outcome = Mapping::Outcome::Taken;
	else
	{
		result.outcome = Mapping::Outcome::Refused;
		result.error = r;
		result.detail = ErrorText(r);
	}
	return result;
}

/** Finds the router, then asks it for every port. Fills gateway when there is one to talk to later. */
Mapping::Status Ask(const Mapping::Options &options, const std::vector<uint16_t> &ports, Gateway &gateway, uint32_t &renew_s)
{
	Mapping::Status status;
	status.state = Mapping::State::Done;
	for(uint16_t port : ports)
	{
		Mapping::PortResult r;
		r.port = port;
		status.ports.push_back(r);
	}
	renew_s = 0;

	struct UPNPUrls urls;
	struct IGDdatas data;
	std::memset(&urls, 0, sizeof(urls));
	std::memset(&data, 0, sizeof(data));
	char lan_address[64] = { 0 };
	bool usable = false;
	if(!options.router_url.empty())
		usable = UPNP_GetIGDFromUrl(options.router_url.c_str(), &urls, &data, lan_address, sizeof(lan_address)) == 1;
	else
	{
		int error = 0;
		const char *where = options.search_interface.empty() ? nullptr : options.search_interface.c_str();
		// Routers answer the first; the second is for the odd one that only says it is a device.
		// Each is given half the time (upnpDiscover() would try four kinds, each for all of it).
		static const char *const kinds[] = { "urn:schemas-upnp-org:device:InternetGatewayDevice:1", "upnp:rootdevice", nullptr };
		struct UPNPDev *devices = upnpDiscoverDevices(kinds, std::max(options.search_ms / 2, 250), where, nullptr,
			UPNP_LOCAL_PORT_ANY, 0, 2, &error, 0);
		if(devices)
		{
#if MINIUPNPC_API_VERSION >= 18
			char wan_address[64] = { 0 };
			// 1 connected, 2 connected with an address that is not of the internet, 3 not connected, 4 no router
			int igd = UPNP_GetValidIGD(devices, &urls, &data, lan_address, sizeof(lan_address), wan_address, sizeof(wan_address));
			usable = igd >= 1 && igd <= 3;
#else
			// 1 connected, 2 not connected, 3 no router
			int igd = UPNP_GetValidIGD(devices, &urls, &data, lan_address, sizeof(lan_address));
			usable = igd == 1 || igd == 2;
#endif
			freeUPNPDevlist(devices);
		}
	}
	if(urls.rootdescURL)
		status.router = urls.rootdescURL;
	status.lan_address = Trim(lan_address);
	const bool allowed = options.router_prefix.empty() || status.router.compare(0, options.router_prefix.size(), options.router_prefix) == 0;
	if(!usable || !allowed || !urls.controlURL || !urls.controlURL[0] || status.lan_address.empty())
	{
		status.problem = Mapping::Problem::NoRouter;
		FreeUPNPUrls(&urls);
		return status;
	}

	char external[64] = { 0 };
	if(UPNP_GetExternalIPAddress(urls.controlURL, data.first.servicetype, external) == UPNPCOMMAND_SUCCESS)
		status.external_address = Trim(external);
	if(Mapping::IsPrivateAddress(status.external_address))
	{
		// Forwarding on this router leads no further than the next one: nothing asked for
		status.problem = Mapping::Problem::NoPublicAddress;
		FreeUPNPUrls(&urls);
		return status;
	}

	gateway.control_url = urls.controlURL;
	gateway.service_type = data.first.servicetype;
	gateway.lan_address = status.lan_address;
	FreeUPNPUrls(&urls);
	for(Mapping::PortResult &r : status.ports)
		r = MapPort(gateway, r.port, options, renew_s);
	return status;
}

void TakeBack(const Gateway &gateway, const std::vector<Mapping::PortResult> &ports)
{
	for(const Mapping::PortResult &r : ports)
	{
		if(r.outcome != Mapping::Outcome::Opened)
			continue;
		const std::string port_text = PortText(r.port);
		UPNP_DeletePortMapping(gateway.control_url.c_str(), gateway.service_type.c_str(), port_text.c_str(), "UDP", nullptr);
	}
}

bool AnyOpened(const std::vector<Mapping::PortResult> &ports)
{
	return std::any_of(ports.begin(), ports.end(), [](const Mapping::PortResult &r) { return r.outcome == Mapping::Outcome::Opened; });
}

void Renew(const std::shared_ptr<Mapping::Shared> &state, uint64_t serial);

} // namespace

struct CoPlayPortMapping::Shared
{
	std::mutex mutex; // everything below
	std::function<void()> on_change; // empty once the owner is gone
	Options options;
	Status status;
	bool wanted = false;  // between Open() and Close()
	uint64_t serial = 0;  // counts Open() and Close(): what the worker brings back belongs to one of them
	std::vector<uint16_t> ports;
	Gateway gateway;      // of the forwardings in status.ports that are Opened
	uint32_t renew_s = 0;

	void ChangedLocked()
	{
		if(on_change)
			on_change();
	}
};

namespace {

/** Asks the router (again) for every port of this Open(). */
void Establish(const std::shared_ptr<Mapping::Shared> &state, uint64_t serial)
{
	Mapping::Options options;
	std::vector<uint16_t> ports;
	{
		std::lock_guard<std::mutex> lock(state->mutex);
		if(!state->wanted || state->serial != serial)
			return;
		options = state->options;
		ports = state->ports;
	}
	Gateway gateway;
	uint32_t renew_s = 0;
	Mapping::Status status = Ask(options, ports, gateway, renew_s);
	{
		std::unique_lock<std::mutex> lock(state->mutex);
		if(!state->wanted || state->serial != serial)
		{
			// Closed while the router was being asked: nobody takes these back but us
			lock.unlock();
			TakeBack(gateway, status.ports);
			return;
		}
		status.renewals = state->status.renewals;
		state->status = status;
		state->gateway = gateway;
		state->renew_s = renew_s;
		state->ChangedLocked();
	}
	if(renew_s != 0)
		Worker::Get().PostAfter(renew_s, [state, serial] { Renew(state, serial); });
}

void Renew(const std::shared_ptr<Mapping::Shared> &state, uint64_t serial)
{
	Mapping::Options options;
	Gateway gateway;
	std::vector<Mapping::PortResult> ports;
	{
		std::lock_guard<std::mutex> lock(state->mutex);
		if(!state->wanted || state->serial != serial)
			return;
		options = state->options;
		gateway = state->gateway;
		ports = state->status.ports;
	}
	bool lost = false;
	for(Mapping::PortResult &r : ports)
	{
		if(r.outcome != Mapping::Outcome::Opened || r.lease_s == 0)
			continue;
		int e = AddMapping(gateway, r.port, r.lease_s, options.description);
		if(e == UPNPCOMMAND_SUCCESS)
			continue;
		if(e < 0)
		{
			// No answer, or not one of UPnP: the router restarted, or this computer has
			// another address now. Found and asked anew.
			lost = true;
			break;
		}
		if(e == kUpnpConflict)
		{
			// Somebody else has it now; it is theirs
			r.outcome = Mapping::Outcome::Taken;
		}
		else
		{
			r.outcome = Mapping::Outcome::Refused;
			r.error = e;
			r.detail = ErrorText(e);
		}
	}
	if(lost)
	{
		{
			std::lock_guard<std::mutex> lock(state->mutex);
			if(!state->wanted || state->serial != serial)
				return;
			state->status.renewals++;
		}
		Establish(state, serial);
		return;
	}
	uint32_t renew_s = 0;
	{
		std::lock_guard<std::mutex> lock(state->mutex);
		if(!state->wanted || state->serial != serial)
			return; // Close() takes back what it found, renewed or not
		state->status.ports = ports;
		state->status.renewals++;
		renew_s = AnyOpened(ports) ? state->renew_s : 0;
		state->ChangedLocked();
	}
	if(renew_s != 0)
		Worker::Get().PostAfter(renew_s, [state, serial] { Renew(state, serial); });
}

Worker::~Worker()
{
	std::vector<std::weak_ptr<Mapping::Shared>> left;
	{
		std::lock_guard<std::mutex> lock(mutex);
		later.clear();
		left.swap(live);
	}
	// The program ends: whatever is still forwarded is taken back now
	for(const auto &w : left)
	{
		std::shared_ptr<Mapping::Shared> state = w.lock();
		if(!state)
			continue;
		Gateway gateway;
		std::vector<Mapping::PortResult> ports;
		{
			std::lock_guard<std::mutex> lock(state->mutex);
			if(!state->wanted)
				continue;
			state->wanted = false;
			state->serial++;
			state->on_change = nullptr;
			gateway = state->gateway;
			ports = state->status.ports;
			state->status = Mapping::Status();
		}
		if(AnyOpened(ports))
			Post([gateway, ports] { TakeBack(gateway, ports); });
	}
	{
		std::lock_guard<std::mutex> lock(mutex);
		quit = true;
	}
	cond.notify_all();
	if(thread.joinable())
		thread.join();
	Gone() = true;
}

} // namespace

bool CoPlayPortMapping::ParseIPv4(const std::string &text, uint8_t out[4])
{
	size_t i = 0;
	for(int part = 0; part < 4; part++)
	{
		if(part > 0)
		{
			if(i >= text.size() || text[i] != '.')
				return false;
			i++;
		}
		unsigned value = 0;
		size_t digits = 0;
		while(i < text.size() && text[i] >= '0' && text[i] <= '9' && digits < 4)
		{
			value = value * 10 + static_cast<unsigned>(text[i] - '0');
			i++;
			digits++;
		}
		if(digits == 0 || digits > 3 || value > 255)
			return false;
		out[part] = static_cast<uint8_t>(value);
	}
	return i == text.size();
}

bool CoPlayPortMapping::IsPrivateAddress(const std::string &address)
{
	uint8_t a[4];
	if(!ParseIPv4(address, a))
		return false; // not an IPv4 address: nothing known about it
	return a[0] == 10                                // private networks
		|| (a[0] == 172 && a[1] >= 16 && a[1] <= 31)
		|| (a[0] == 192 && a[1] == 168)
		|| (a[0] == 100 && a[1] >= 64 && a[1] <= 127) // shared by a provider's customers (RFC 6598)
		|| (a[0] == 192 && a[1] == 0 && a[2] == 0)     // a provider's IPv4 through IPv6 (DS-Lite)
		|| (a[0] == 169 && a[1] == 254)                // self-assigned
		|| a[0] == 127
		|| a[0] == 0;                                  // 0.0.0.0: the router is not connected
}

uint32_t CoPlayPortMapping::RenewAfterS(uint32_t asked_s, uint32_t router_says_s)
{
	if(asked_s == 0)
		return 0; // without an end: nothing to renew
	const uint32_t lease = router_says_s > 0 && router_says_s < asked_s ? router_says_s : asked_s;
	// A router that claims a few seconds does not get asked every few seconds
	const uint32_t floor = std::min(kMinRenewS, asked_s / 2);
	return std::max<uint32_t>(std::max(lease / 2, floor), 1);
}

bool CoPlayPortMapping::TryWithoutLease(int upnp_error)
{
	// 725 OnlyPermanentLeasesSupported says so; older routers say 402 Invalid Args or 501 Action Failed
	return upnp_error == 725 || upnp_error == 402 || upnp_error == 501;
}

bool CoPlayPortMapping::IsOwnDescription(const std::string &description, const std::string &own)
{
	if(own.empty())
		return false;
	// What the app forwarded before 0.9.0 is named after the project's old name
	static const std::string kOld = "PSRemotePlayTogether";
	return description.compare(0, own.size(), own) == 0
		|| (own == "ControlTogether" && description.compare(0, kOld.size(), kOld) == 0);
}

CoPlayPortMapping::CoPlayPortMapping(std::function<void()> on_change)
	: CoPlayPortMapping(std::move(on_change), Options())
{
}

CoPlayPortMapping::CoPlayPortMapping(std::function<void()> on_change, const Options &options)
	: shared(std::make_shared<Shared>())
{
	shared->on_change = std::move(on_change);
	shared->options = options;
}

CoPlayPortMapping::~CoPlayPortMapping()
{
	{
		// Waits for a call of on_change that is under way; none follows
		std::lock_guard<std::mutex> lock(shared->mutex);
		shared->on_change = nullptr;
	}
	Close();
}

CoPlayPortMapping::Status CoPlayPortMapping::GetStatus() const
{
	std::lock_guard<std::mutex> lock(shared->mutex);
	return shared->status;
}

void CoPlayPortMapping::Open(const std::vector<uint16_t> &ports)
{
	if(Worker::Gone())
		return;
	std::vector<uint16_t> wanted_ports;
	for(uint16_t port : ports)
	{
		if(port != 0 && std::find(wanted_ports.begin(), wanted_ports.end(), port) == wanted_ports.end())
			wanted_ports.push_back(port);
	}
	if(wanted_ports.empty())
		return;
	uint64_t serial;
	{
		std::lock_guard<std::mutex> lock(shared->mutex);
		if(shared->wanted)
			return;
		shared->wanted = true;
		serial = ++shared->serial;
		shared->ports = wanted_ports;
		shared->gateway = Gateway();
		shared->renew_s = 0;
		shared->status = Status();
		shared->status.state = State::Working;
		for(uint16_t port : wanted_ports)
		{
			PortResult r;
			r.port = port;
			shared->status.ports.push_back(r);
		}
		shared->ChangedLocked();
	}
	// The worker holds on to the state, not to this object, which may be gone when it is done
	std::shared_ptr<Shared> state = shared;
	Worker::Get().Register(state);
	Worker::Get().Post([state, serial] { Establish(state, serial); });
}

void CoPlayPortMapping::Close()
{
	Gateway gateway;
	std::vector<PortResult> ports;
	{
		std::lock_guard<std::mutex> lock(shared->mutex);
		if(!shared->wanted)
			return;
		shared->wanted = false;
		shared->serial++;
		gateway = shared->gateway;
		ports = shared->status.ports;
		shared->gateway = Gateway();
		shared->status = Status();
		shared->ChangedLocked();
	}
	if(AnyOpened(ports) && !Worker::Gone())
		Worker::Get().Post([gateway, ports] { TakeBack(gateway, ports); });
}
