// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <discoverymanager.h>
#include <exception.h>
#include <settings.h>

#include <coplay/gamecomputer.h>

#include <QDateTime>
#include <QHostAddress>
#include <QNetworkInterface>
#include <QSet>
#include <QPointer>
#include <QSocketNotifier>
#include <QTimer>

#include <algorithm>
#include <map>
#include <thread>

#include <cerrno>
#include <cstring>

#ifdef __APPLE__
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#endif

#ifdef _WIN32
#include <winsock2.h>
#include <iphlpapi.h>
#else
#include <netinet/in.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <net/if.h>
#include <ifaddrs.h>
#endif

#define PING_MS		500
#define HOSTS_MAX	16
#define DROP_PINGS	3

HostMAC DiscoveryHost::GetHostMAC() const
{
	QByteArray data = QByteArray::fromHex(host_id.toUtf8());
	if(data.size() != 6)
	{
		fprintf(stderr, "Invalid mac received %s", host_id.toUtf8().constData());
		return HostMAC();
	}
	return HostMAC((uint8_t *)data.constData());
}

static void DiscoveryServiceHostsCallback(ChiakiDiscoveryHost *hosts, size_t hosts_count, void *user);
static void DiscoveryServiceHostsManualCallback(ChiakiDiscoveryHost *hosts, size_t hosts_count, void *user);

#ifdef __APPLE__
/**
 * What blocking looks like to the sender: macOS without Local Network permission refuses a
 * packet to a single device with EHOSTUNREACH ("No route to host"); a firewall such as LuLu
 * that blocks the app fails every send, broadcasts too, with EPIPE ("Broken pipe") or EPERM.
 */
static bool SendRefused(int error)
{
	return error == EHOSTUNREACH || error == EPIPE || error == EPERM || error == EACCES;
}

/**
 * One search packet, as the broadcast search sends it, from a new socket: straight to a
 * console, or to a subnet's broadcast address. A firewall may also take a packet and drop
 * it: then only the missing answer tells. Returns the socket (non-blocking, for the answer),
 * -2 when refused, -1 otherwise.
 */
static int LocalNetworkProbeSendTo(struct sockaddr_in to, bool ps5, bool broadcast)
{
	to.sin_family = AF_INET;
	to.sin_port = htons(ps5 ? CHIAKI_DISCOVERY_PORT_PS5 : CHIAKI_DISCOVERY_PORT_PS4);
	ChiakiDiscoveryPacket packet = {};
	packet.cmd = CHIAKI_DISCOVERY_CMD_SRCH;
	// Only read by chiaki_discovery_packet_fmt, which the C struct does not say
	packet.protocol_version = const_cast<char *>(ps5 ? CHIAKI_DISCOVERY_PROTOCOL_VERSION_PS5 : CHIAKI_DISCOVERY_PROTOCOL_VERSION_PS4);
	char buf[512];
	int len = chiaki_discovery_packet_fmt(buf, sizeof(buf), &packet);
	if(len < 0 || (size_t)len >= sizeof(buf))
		return -1;
	int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if(s < 0)
		return -1;
	const int on = 1;
	// A firewall that blocks the app answers sends with EPIPE, and with it the signal SIGPIPE,
	// which would end the app: the error is what this wants to see, the signal is not
	setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
	if(broadcast)
		setsockopt(s, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on));
	fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
	ssize_t sent = sendto(s, buf, (size_t)len + 1, 0, (struct sockaddr *)&to, sizeof(to));
	int error = errno;
	if(sent >= 0)
		return s;
	close(s);
	return SendRefused(error) ? -2 : -1;
}

/** Straight to a console's IPv4 address. */
static int LocalNetworkProbeSend(const QString &address, bool ps5)
{
	struct sockaddr_in to = {};
	if(inet_pton(AF_INET, address.toUtf8().constData(), &to.sin_addr) != 1)
		return -1;
	return LocalNetworkProbeSendTo(to, ps5, false);
}

/**
 * While no console is found: is even the search to this computer's own subnets refused? On a
 * socket kept from one check to the next (fd): a firewall such as LuLu lets the first send on
 * a new socket pass and blocks the socket a moment later, so only the following sends tell.
 * 0 refused on every subnet (fd closed, the next check starts anew), 1 sent, -1 nothing to try.
 */
static int LocalNetworkProbeBroadcast(int &fd)
{
	ChiakiDiscoveryPacket packet = {};
	packet.cmd = CHIAKI_DISCOVERY_CMD_SRCH;
	packet.protocol_version = const_cast<char *>(CHIAKI_DISCOVERY_PROTOCOL_VERSION_PS5);
	char buf[512];
	int len = chiaki_discovery_packet_fmt(buf, sizeof(buf), &packet);
	if(len < 0 || (size_t)len >= sizeof(buf))
		return -1;
	if(fd < 0)
	{
		fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
		if(fd < 0)
			return -1;
		const int on = 1;
		setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
		setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on));
		fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
	}
	struct ifaddrs *addrs;
	if(getifaddrs(&addrs) != 0)
		return -1;
	int result = -1;
	for(struct ifaddrs *a = addrs; a; a = a->ifa_next)
	{
		if(!a->ifa_addr || a->ifa_addr->sa_family != AF_INET || !a->ifa_broadaddr)
			continue;
		if((a->ifa_flags & (IFF_UP | IFF_RUNNING | IFF_LOOPBACK | IFF_BROADCAST)) != (IFF_UP | IFF_RUNNING | IFF_BROADCAST))
			continue;
		struct sockaddr_in to = *(struct sockaddr_in *)a->ifa_broadaddr;
		to.sin_family = AF_INET;
		to.sin_port = htons(CHIAKI_DISCOVERY_PORT_PS5);
		if(sendto(fd, buf, (size_t)len + 1, 0, (struct sockaddr *)&to, sizeof(to)) >= 0)
		{
			result = 1;
			break;
		}
		if(SendRefused(errno))
			result = 0;
	}
	freeifaddrs(addrs);
	if(result == 0)
	{
		close(fd);
		fd = -1;
	}
	return result;
}

/** Only whether a send straight to a console is refused outright: 0 refused, 1 sent, -1 something else. */
static int LocalNetworkProbe(const QString &address, bool ps5)
{
	int s = LocalNetworkProbeSend(address, ps5);
	if(s >= 0)
	{
		close(s);
		return 1;
	}
	return s == -2 ? 0 : -1;
}
#endif

DiscoveryManager::DiscoveryManager(QObject *parent) : QObject(parent)
{
	chiaki_log_init(&log, CHIAKI_LOG_ALL & ~CHIAKI_LOG_VERBOSE, chiaki_log_cb_print, nullptr);

	service_active = false;
	service_active_ipv6 = false;

#ifdef __APPLE__
	// Asked again now and then: the user may allow the app in the meantime
	local_network_timer = new QTimer(this);
	local_network_timer->setInterval(10000);
	connect(local_network_timer, &QTimer::timeout, this, &DiscoveryManager::ProbeLocalNetwork);
	probe_timeout = new QTimer(this);
	probe_timeout->setSingleShot(true);
	probe_timeout->setInterval(2500);
	connect(probe_timeout, &QTimer::timeout, this, &DiscoveryManager::ProbeTimedOut);
#endif
}

QString DiscoveryManager::LocalNetworkBlockedText()
{
	return tr("Your Mac does not let ControlTogether reach your console, so it can neither wake nor play it.\n\n"
		"Open System Settings → Privacy & Security → Local Network and switch on ControlTogether. If it is on already, switch it off and on again: macOS asks again after every update. "
		"A firewall such as LuLu or Little Snitch has to allow it as well. Then start the app again.");
}

void DiscoveryManager::SetLocalNetworkBlocked(bool blocked)
{
	local_network_probed = true;
	if(blocked == local_network_blocked)
		return;
	local_network_blocked = blocked;
	if(blocked)
		CHIAKI_LOGW(&log, "A console in this network does not answer what is sent straight to it: Local Network permission or a firewall");
	else
		CHIAKI_LOGI(&log, "A console in this network answers straight again");
	emit LocalNetworkBlockedChanged();
}

void DiscoveryManager::CloseProbe()
{
#ifdef __APPLE__
	if(probe_notifier)
	{
		probe_notifier->setEnabled(false);
		probe_notifier->deleteLater();
		probe_notifier = nullptr;
	}
	if(probe_fd >= 0)
	{
		close(probe_fd);
		probe_fd = -1;
	}
	if(probe_timeout)
		probe_timeout->stop();
#endif
}

void DiscoveryManager::CloseBroadcastProbe()
{
#ifdef __APPLE__
	if(broadcast_probe_fd >= 0)
	{
		close(broadcast_probe_fd);
		broadcast_probe_fd = -1;
	}
	broadcast_probe_ok = 0;
#endif
}

void DiscoveryManager::ProbeLocalNetwork()
{
#ifdef __APPLE__
	if(probe_fd >= 0)
		return; // the last one is still waiting for its answer
	bool console_found = false;
	for(const DiscoveryHost &host : std::as_const(hosts))
		console_found = console_found || !host.host_addr.contains(':');
	if(!console_found)
	{
		// Nothing to ask straight: then at least whether the search itself goes out
		const int result = LocalNetworkProbeBroadcast(broadcast_probe_fd);
		if(result == 0)
		{
			broadcast_probe_ok = 0;
			local_network_all_refused = true;
			SetLocalNetworkBlocked(true);
		}
		// A new socket's first send passes in any case: twice in a row before it counts
		else if(result == 1 && local_network_all_refused && ++broadcast_probe_ok >= 2)
		{
			broadcast_probe_ok = 0;
			local_network_all_refused = false;
			SetLocalNetworkBlocked(false);
		}
		return;
	}
	for(const DiscoveryHost &host : std::as_const(hosts))
	{
		if(host.host_addr.contains(':'))
			continue;
		int s = LocalNetworkProbeSend(host.host_addr, host.ps5);
		if(s == -2)
		{
			// Refused by macOS at once: no need to wait for anything
			local_network_misses = 0;
			SetLocalNetworkBlocked(true);
			return;
		}
		if(s < 0)
			continue;
		probe_fd = s;
		probe_host = host.host_addr;
		probe_notifier = new QSocketNotifier(s, QSocketNotifier::Read, this);
		connect(probe_notifier, &QSocketNotifier::activated, this, &DiscoveryManager::ProbeAnswered);
		probe_timeout->start();
		return;
	}
#endif
}

void DiscoveryManager::ProbeAnswered()
{
#ifdef __APPLE__
	bool from_console = false;
	char buf[1024];
	struct sockaddr_in from = {};
	socklen_t from_len = sizeof(from);
	while(probe_fd >= 0 && recvfrom(probe_fd, buf, sizeof(buf), 0, (struct sockaddr *)&from, &from_len) >= 0)
	{
		char addr[INET_ADDRSTRLEN] = {};
		if(inet_ntop(AF_INET, &from.sin_addr, addr, sizeof(addr)) && probe_host == QString::fromLatin1(addr))
			from_console = true;
		from_len = sizeof(from);
	}
	if(!from_console)
		return;
	CloseProbe();
	local_network_misses = 0;
	local_network_all_refused = false;
	SetLocalNetworkBlocked(false);
#endif
}

void DiscoveryManager::ProbeTimedOut()
{
#ifdef __APPLE__
	CloseProbe();
	// A console found by the broadcast search answers straight at once: twice no answer is not chance
	if(++local_network_misses >= 2)
		SetLocalNetworkBlocked(true);
#endif
}

DiscoveryManager::~DiscoveryManager()
{
	CloseProbe();
	CloseBroadcastProbe();
	if(service_active)
		chiaki_discovery_service_fini(&service);
	if(service_active_ipv6)
		chiaki_discovery_service_fini(&service_ipv6);
	qDeleteAll(manual_services);
}

void DiscoveryManager::SetActive(bool active)
{
	// Game computers have a search of their own, every few seconds (docs/game-computer.md)
	if(!gc_timer)
	{
		gc_timer = new QTimer(this);
		gc_timer->setInterval(3000);
		connect(gc_timer, &QTimer::timeout, this, &DiscoveryManager::SearchGameComputers);
	}
	if(active && !gc_timer->isActive())
	{
		gc_timer->start();
		QTimer::singleShot(0, this, &DiscoveryManager::SearchGameComputers);
	}
	else if(!active && gc_timer->isActive())
	{
		gc_timer->stop();
		if(!game_computers.isEmpty())
		{
			game_computers.clear();
			emit HostsUpdated();
		}
	}

	if(service_active == active && service_active_ipv6 == active)
		return;

	if(active)
	{
		if(!service_active)
		{
			ChiakiDiscoveryServiceOptions options = {};
			options.ping_ms = PING_MS;
			options.hosts_max = HOSTS_MAX;
			options.host_drop_pings = DROP_PINGS;
			options.cb = DiscoveryServiceHostsCallback;
			options.cb_user = this;

			struct sockaddr_in in_addr = {};
			in_addr.sin_family = AF_INET;
			in_addr.sin_addr.s_addr = 0xffffffff; // 255.255.255.255
			struct sockaddr_storage addr;
			memcpy(&addr, &in_addr, sizeof(in_addr));
			options.send_addr = &addr;
			options.send_addr_size = sizeof(in_addr);
			options.send_host = nullptr;
			options.broadcast_addrs = nullptr;
			options.broadcast_num = 0;
			QList<int32_t> broadcast_addresses;
			bool status = false;
#ifdef _WIN32
			uint8_t loc_address[4] = {0};
			uint8_t loc_mask[4] = {0};
			uint8_t loc_broadcast[4] = {0};
			PIP_ADAPTER_INFO pAdapterInfo;
			PIP_ADAPTER_INFO pAdapter = NULL;
#define MALLOC(x) HeapAlloc(GetProcessHeap(), 0, (x))
#define FREE(x) HeapFree(GetProcessHeap(), 0, (x))
			DWORD dwRetVal = 0;
			ULONG ulOutBufLen = sizeof (IP_ADAPTER_INFO);
			pAdapterInfo = (IP_ADAPTER_INFO *) MALLOC(sizeof (IP_ADAPTER_INFO));
			if (pAdapterInfo == NULL) {
				CHIAKI_LOGE(&log, "Error allocating memory needed to call GetAdaptersinfo\n");
				return;
			}
			if (GetAdaptersInfo(pAdapterInfo, &ulOutBufLen) == ERROR_BUFFER_OVERFLOW) {
				FREE(pAdapterInfo);
				pAdapterInfo = (IP_ADAPTER_INFO *) MALLOC(ulOutBufLen);
				if (pAdapterInfo == NULL) {
					CHIAKI_LOGE(&log, "Error allocating memory needed to call GetAdaptersinfo\n");
					return;
				}
			}

			if ((dwRetVal = GetAdaptersInfo(pAdapterInfo, &ulOutBufLen)) == NO_ERROR) {
				pAdapter = pAdapterInfo;
				while (pAdapter) {
					if(pAdapter->Type != IF_TYPE_IEEE80211 && pAdapter->Type != MIB_IF_TYPE_ETHERNET)
					{
						pAdapter = pAdapter->Next;
						continue;
					}
					for(IP_ADDR_STRING *str = &pAdapter->IpAddressList; str != NULL; str = str->Next)
					{
						if(strcmp(str->IpAddress.String, "") == 0)
						{
							continue;
						}
						if(strcmp(str->IpAddress.String, "0.0.0.0") == 0)
						{
							continue;
						}
						inet_pton(AF_INET, str->IpAddress.String, &loc_address);
						inet_pton(AF_INET, str->IpMask.String, &loc_mask);
						for(int i = 0; i < 4; i++)
						{
							loc_broadcast[i] = loc_address[i] | ~loc_mask[i];
						}
						uint32_t final = 0;
						memcpy(&final, &loc_broadcast, 4);
						char address[INET_ADDRSTRLEN];
						inet_ntop(AF_INET, &loc_broadcast, address, INET_ADDRSTRLEN);
						if(!broadcast_addresses.contains(final))
							broadcast_addresses.append(final);
						status = true;
					}
					pAdapter = pAdapter->Next;
				}
			} else {
				CHIAKI_LOGE(&log, "GetAdaptersInfo failed with error: %d\n", dwRetVal);

			}
			if (pAdapterInfo)
				FREE(pAdapterInfo);
#undef MALLOC
#undef FREE
#else
			struct ifaddrs *local_addrs, *current_addr;
			struct sockaddr_in *res4 = NULL;

			struct addrinfo hints;
			memset(&hints, 0, sizeof hints);
			hints.ai_family = AF_INET;
			hints.ai_socktype = SOCK_DGRAM;

			if(getifaddrs(&local_addrs) != 0)
			{
				CHIAKI_LOGE(&log, "Couldn't get local address");
				return;
			}
			for (current_addr = local_addrs; current_addr != NULL; current_addr = current_addr->ifa_next)
			{
				if (current_addr->ifa_addr == NULL)
					continue;
				if ((current_addr->ifa_flags & (IFF_UP|IFF_RUNNING|IFF_LOOPBACK|IFF_BROADCAST)) != (IFF_UP|IFF_RUNNING|IFF_BROADCAST))
					continue;
				switch (current_addr->ifa_addr->sa_family)
				{
					case AF_INET:
						res4 = (struct sockaddr_in *)current_addr->ifa_broadaddr;
						if(!broadcast_addresses.contains(res4->sin_addr.s_addr))
							broadcast_addresses.append(res4->sin_addr.s_addr);
						break;
					default:
						continue;
				}
				status = true;
			}
			freeifaddrs(local_addrs);
#endif
			if(status)
			{
				options.broadcast_addrs = (struct sockaddr_storage *)malloc(broadcast_addresses.size() * sizeof(struct sockaddr_storage));
				if(!options.broadcast_addrs)
				{
					CHIAKI_LOGE(&log, "Error allocating memory for broadcast addresses!");
					return;
				}
				for(int i = 0; i < broadcast_addresses.size(); i++)
				{
					struct sockaddr_in in_addr_broadcast = {};
					in_addr_broadcast.sin_family = AF_INET;
					in_addr_broadcast.sin_addr.s_addr = broadcast_addresses[i];
					memcpy(&options.broadcast_addrs[i], &in_addr_broadcast, sizeof(in_addr_broadcast));
					options.broadcast_num++;
				}
			}
			else
				CHIAKI_LOGW(&log, "No external broadcast addresses found!");
			ChiakiErrorCode err = chiaki_discovery_service_init(&service, &options, &log);
			if(options.broadcast_addrs)
				free(options.broadcast_addrs);
			if(err != CHIAKI_ERR_SUCCESS)
			{
				service_active = false;
				CHIAKI_LOGE(&log, "DiscoveryManager failed to init Discovery Service IPV4");
				return;
			}
			else
			{
				service_active = true;
				if(local_network_timer)
				{
					local_network_timer->start();
					// Soon after the start, before the first ten seconds are over
					QTimer::singleShot(2000, this, &DiscoveryManager::ProbeLocalNetwork);
				}
			}
		}
		if(!service_active_ipv6)
		{
			ChiakiDiscoveryServiceOptions options_ipv6 = {};
			options_ipv6.ping_ms = PING_MS;
			options_ipv6.hosts_max = HOSTS_MAX;
			options_ipv6.host_drop_pings = DROP_PINGS;
			options_ipv6.cb = DiscoveryServiceHostsCallback;
			options_ipv6.cb_user = this;
			struct sockaddr_in6 in_addr_ipv6 = {};
			in_addr_ipv6.sin6_family = AF_INET6;
			inet_pton(AF_INET6, "FF02::1", &in_addr_ipv6.sin6_addr);
			struct sockaddr_storage addr_ipv6;
			memcpy(&addr_ipv6, &in_addr_ipv6, sizeof(in_addr_ipv6));
			options_ipv6.send_addr = &addr_ipv6;
			options_ipv6.send_addr_size = sizeof(in_addr_ipv6);
			options_ipv6.send_host = nullptr;

			ChiakiErrorCode err = chiaki_discovery_service_init(&service_ipv6, &options_ipv6, &log);
			if(err != CHIAKI_ERR_SUCCESS)
			{
				service_active_ipv6 = false;
				CHIAKI_LOGE(&log, "DiscoveryManager failed to init Discovery Service IPV6");
			}
			else
				service_active_ipv6 = true;
		}

		UpdateManualServices();
	}
	else
	{
		if(service_active)
		{
			chiaki_discovery_service_fini(&service);
			service_active = false;
		}
		if(service_active_ipv6)
		{
			chiaki_discovery_service_fini(&service_ipv6);
			service_active_ipv6 = false;
		}
		qDeleteAll(manual_services);
		manual_services.clear();

		hosts = {};
		emit HostsUpdated();

		// Without the search there is no console to try: nothing known about the network
		if(local_network_timer)
			local_network_timer->stop();
		CloseProbe();
		CloseBroadcastProbe();
		local_network_misses = 0;
		local_network_all_refused = false;
		local_network_probed = false;
		if(local_network_blocked)
		{
			local_network_blocked = false;
			emit LocalNetworkBlockedChanged();
		}
	}

}

void DiscoveryManager::SetSettings(Settings *settings)
{
	this->settings = settings;
	chiaki_log_set_level(&log, settings->GetLogLevelMask());
	connect(settings, &Settings::ManualHostsUpdated, this, &DiscoveryManager::UpdateManualServices);
	connect(settings, &Settings::RegisteredHostsUpdated, this, &DiscoveryManager::UpdateManualServices);
	UpdateManualServices();
}

void DiscoveryManager::SendWakeup(const QString &host, const QByteArray &regist_key, bool ps5)
{
	QByteArray key = regist_key;
	for(size_t i=0; i<key.size(); i++)
	{
		if(!key.at(i))
		{
			key.resize(i);
			break;
		}
	}

	bool ok;
	uint64_t credential = (uint64_t)QString::fromUtf8(key).toULongLong(&ok, 16);
	if(key.size() > 8 || !ok)
	{
		CHIAKI_LOGE(&log, "DiscoveryManager got invalid regist key for wakeup");
		throw Exception("Invalid regist key");
	}
	char *ipv6 = strchr(host.toUtf8().data(), ':');
	ChiakiErrorCode err;
	if(ipv6)
		err = chiaki_discovery_wakeup(&log, service_active_ipv6 ? &service_ipv6.discovery : nullptr, host.toUtf8().constData(), credential, ps5);
	else
		err = chiaki_discovery_wakeup(&log, service_active ? &service.discovery : nullptr, host.toUtf8().constData(), credential, ps5);

	if(err != CHIAKI_ERR_SUCCESS)
	{
#ifdef __APPLE__
		// "Network error" alone says nothing: when macOS or a firewall refused it, say what to do
		if(!ipv6 && LocalNetworkProbe(host, ps5) == 0)
		{
			SetLocalNetworkBlocked(true);
			throw Exception(LocalNetworkBlockedText());
		}
#endif
		throw Exception(QString("Failed to send Packet: %1").arg(chiaki_error_string(err)));
	}
}

const QList<DiscoveryHost> DiscoveryManager::GetHosts() const
{
	QList<DiscoveryHost> ret = hosts;
	QSet<QString> discovered_hosts;
	for(const auto &host : std::as_const(ret))
		discovered_hosts.insert(host.host_addr);
	for(auto s : std::as_const(manual_services))
		if(s->discovered && !discovered_hosts.contains(s->discovery_host.host_addr))
			ret.append(s->discovery_host);
	return ret;
}

void DiscoveryManager::DiscoveryServiceHosts(QList<DiscoveryHost> hosts)
{
	this->hosts = std::move(hosts);
	emit HostsUpdated();
	// The first console found: find out at once whether the app may reach it
	if(!local_network_probed)
		ProbeLocalNetwork();
}

void DiscoveryManager::UpdateManualServices()
{
	if(!settings || (!service_active && !service_active_ipv6))
		return;

	QSet<QString> hosts;
	for(const auto &host : settings->GetManualHosts())
		if(settings->GetRegisteredHostRegistered(host.GetMAC()))
			hosts.insert(host.GetHost());

	const auto keys = manual_services.keys();
	for(const auto &key : keys)
		if(!hosts.contains(key))
			delete manual_services.take(key);

	for(const auto &host : std::as_const(hosts))
	{
		if(manual_services.contains(host))
			continue;

		ManualService *s = new ManualService;
		s->manager = this;
		manual_services[host] = s;

		ChiakiDiscoveryServiceOptions options = {};
		options.ping_ms = PING_MS;
		options.ping_initial_ms = PING_MS;
		options.hosts_max = 1;
		options.host_drop_pings = DROP_PINGS;
		options.cb = DiscoveryServiceHostsManualCallback;
		options.cb_user = s;

		QByteArray host_utf8 = host.toUtf8();
		options.send_host = host_utf8.data();
		char *ipv6 = strchr(options.send_host, ':');
		struct sockaddr_storage addr;
		if(ipv6)
		{
			addr.ss_family = AF_INET6;
			options.send_addr = &addr;
			options.send_addr_size = sizeof(struct sockaddr_in6);
		}
		else
		{
			addr.ss_family = AF_INET;
			options.send_addr = &addr;
			options.send_addr_size = sizeof(struct sockaddr_in);
		}
		ChiakiErrorCode err = chiaki_discovery_service_init(&s->service, &options, &log);
		if(err != CHIAKI_ERR_SUCCESS)
		{
			CHIAKI_LOGE(&log, "DiscoveryManager failed to init manual discovery service for host: %s with error %s", qPrintable(host), chiaki_error_string(err));
			manual_services.remove(host);
			continue;
		}
	}
}

class DiscoveryManagerPrivate
{
	public:
		static void DiscoveryServiceHosts(DiscoveryManager *discovery_manager, const QList<DiscoveryHost> &hosts)
		{
			QMetaObject::invokeMethod(discovery_manager, "DiscoveryServiceHosts", Qt::ConnectionType::QueuedConnection, Q_ARG(QList<DiscoveryHost>, hosts));
		}

		static void DiscoveryServiceManualHost(DiscoveryManager *discovery_manager)
		{
			QMetaObject::invokeMethod(discovery_manager, &DiscoveryManager::HostsUpdated);
		}
};

static QList<DiscoveryHost> CreateHostsList(ChiakiDiscoveryHost *hosts, size_t hosts_count)
{
	QList<DiscoveryHost> hosts_list;
	hosts_list.reserve(hosts_count);

	for(size_t i=0; i<hosts_count; i++)
	{
		ChiakiDiscoveryHost *h = hosts + i;
		DiscoveryHost o = {};
		o.ps5 = chiaki_discovery_host_is_ps5(h);
		o.target = chiaki_discovery_host_system_version_target(h);
		o.state = h->state;
		o.host_request_port = h->host_request_port;
#define CONVERT_STRING(name) if(h->name) { o.name = QString::fromLocal8Bit(h->name); }
		CHIAKI_DISCOVERY_HOST_STRING_FOREACH(CONVERT_STRING)
#undef CONVERT_STRING
		hosts_list.append(o);
	}

	return hosts_list;
}

static void DiscoveryServiceHostsCallback(ChiakiDiscoveryHost *hosts, size_t hosts_count, void *user)
{
	DiscoveryManagerPrivate::DiscoveryServiceHosts(reinterpret_cast<DiscoveryManager *>(user), CreateHostsList(hosts, hosts_count));
}

static void DiscoveryServiceHostsManualCallback(ChiakiDiscoveryHost *hosts, size_t hosts_count, void *user)
{
	ManualService *s = reinterpret_cast<ManualService *>(user);
	s->discovered = hosts_count;
	if(s->discovered)
		s->discovery_host = CreateHostsList(hosts, hosts_count).at(0);
	DiscoveryManagerPrivate::DiscoveryServiceManualHost(s->manager);
}

// ------------------------------------------------------------------ game computers

/** A game computer that has not answered for this long is gone from the list. */
static const qint64 kGameComputerGoneMs = 10000;

void DiscoveryManager::SearchGameComputers()
{
	if(gc_searching.exchange(true))
		return;
	// Every network's broadcast address and the general one, and every address known by hand:
	// a computer on another network (a VPN, a second router) answers only there
	QStringList broadcasts;
	for(const QNetworkInterface &iface : QNetworkInterface::allInterfaces())
	{
		const auto flags = iface.flags();
		if(!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning) || (flags & QNetworkInterface::IsLoopBack))
			continue;
		for(const QNetworkAddressEntry &entry : iface.addressEntries())
		{
			if(entry.ip().protocol() == QAbstractSocket::IPv4Protocol && !entry.broadcast().isNull())
				broadcasts.append(entry.broadcast().toString());
		}
	}
	broadcasts.append(QStringLiteral("255.255.255.255"));
	QList<QPair<QString, quint16>> known;
	if(settings)
	{
		for(const QVariant &v : settings->GetGameComputers())
		{
			const QVariantMap m = v.toMap();
			const QString address = m.value(QStringLiteral("address")).toString();
			const int port = m.value(QStringLiteral("port")).toInt();
			if(!address.isEmpty())
				known.append({ address, static_cast<quint16>(port > 0 && port < 65536 ? port : coplay::kGameComputerPort) });
		}
		// A console added by address may as well be a game computer
		for(const ManualHost &h : settings->GetManualHosts())
			known.append({ h.GetHost(), coplay::kGameComputerPort });
	}
	QPointer<DiscoveryManager> self(this);
	std::thread([self, broadcasts, known]() {
		std::vector<coplay::Address> to;
		for(const QString &b : broadcasts)
		{
			coplay::Address a;
			if(coplay::ParseAddress(b.toStdString(), coplay::kGameComputerPort, a))
				to.push_back(a);
		}
		// Which address that was asked for by name an answer came from ("steamdeck.local")
		std::map<std::string, QString> asked;
		for(const auto &k : known)
		{
			std::vector<coplay::Address> resolved;
			if(coplay::Resolve(k.first.toStdString(), k.second, resolved, nullptr))
			{
				for(const coplay::Address &a : resolved)
				{
					if(std::find(to.begin(), to.end(), a) == to.end())
						to.push_back(a);
					std::string ip = a.ToString();
					const size_t colon = ip.rfind(':');
					if(colon != std::string::npos)
						ip = ip.substr(0, colon);
					if(ip.size() > 2 && ip.front() == '[')
						ip = ip.substr(1, ip.size() - 2);
					asked.emplace(ip, k.first);
				}
			}
		}
		const std::vector<coplay::GameComputerInfo> found = coplay::FindGameComputers(to, 800);
		QList<QVariantMap> list;
		const qint64 now = QDateTime::currentMSecsSinceEpoch();
		// This computer itself is no game computer to pair with: its own service, or this app
		// answering, from one of its own addresses
		QSet<QString> own;
		for(const QHostAddress &a : QNetworkInterface::allAddresses())
			own.insert(a.toString());
		for(const coplay::GameComputerInfo &info : found)
		{
			if(own.contains(QString::fromStdString(info.address)))
				continue;
			QVariantMap m;
			m[QStringLiteral("id")] = QString::fromStdString(coplay::GameComputerIdToString(info.id));
			m[QStringLiteral("name")] = QString::fromStdString(info.name);
			m[QStringLiteral("kind")] = QString::fromStdString(info.kind);
			m[QStringLiteral("system")] = QString::fromStdString(info.system);
			m[QStringLiteral("address")] = QString::fromStdString(info.address);
			m[QStringLiteral("port")] = info.port;
			m[QStringLiteral("game")] = QString::fromStdString(info.game);
			m[QStringLiteral("busy")] = info.busy;
			m[QStringLiteral("busyWith")] = QString::fromStdString(info.busy_with);
			m[QStringLiteral("version")] = QString::fromStdString(info.version);
			m[QStringLiteral("updates")] = info.updates;
			// Its adapters that wake it from sleep (0.9.7): kept with the pairing, for when it sleeps
			QStringList wake;
			for(const std::string &mac : info.wake)
				wake.append(QString::fromStdString(mac));
			m[QStringLiteral("wake")] = wake;
			// The app is open there, but it is no game computer (0.8.1)
			m[QStringLiteral("openApp")] = info.open_app;
			m[QStringLiteral("seenMs")] = now;
			const auto by_name = asked.find(info.address);
			if(by_name != asked.end())
				m[QStringLiteral("asked")] = by_name->second;
			list.append(m);
		}
		if(self)
			QMetaObject::invokeMethod(self, [self, list]() {
				if(self)
					self->GameComputersFound(list);
			}, Qt::QueuedConnection);
	}).detach();
}

void DiscoveryManager::GameComputersFound(const QList<QVariantMap> &found)
{
	gc_searching = false;
	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	QList<QVariantMap> next;
	for(const QVariantMap &f : found)
		next.append(f);
	// Not heard this time: kept for a while (a lost answer is no reason to vanish)
	for(const QVariantMap &old : game_computers)
	{
		const QString id = old.value(QStringLiteral("id")).toString();
		const bool again = std::any_of(next.begin(), next.end(), [&](const QVariantMap &n) { return n.value(QStringLiteral("id")) == id; });
		if(!again && now - old.value(QStringLiteral("seenMs")).toLongLong() < kGameComputerGoneMs)
			next.append(old);
	}
	auto same = [](const QList<QVariantMap> &a, const QList<QVariantMap> &b) {
		if(a.size() != b.size())
			return false;
		for(const QVariantMap &x : a)
		{
			const auto it = std::find_if(b.begin(), b.end(), [&](const QVariantMap &y) { return y.value(QStringLiteral("id")) == x.value(QStringLiteral("id")); });
			if(it == b.end())
				return false;
			QVariantMap xs = x, ys = *it;
			xs.remove(QStringLiteral("seenMs"));
			ys.remove(QStringLiteral("seenMs"));
			if(xs != ys)
				return false;
		}
		return true;
	};
	const bool changed = !same(next, game_computers);
	game_computers = next;
	// A paired one keeps where it was found last, its name and its kind, for reaching it again
	if(settings)
	{
		QVariantList stored = settings->GetGameComputers();
		bool updated = false;
		for(QVariant &v : stored)
		{
			QVariantMap m = v.toMap();
			for(const QVariantMap &f : found)
			{
				if(f.value(QStringLiteral("id")) != m.value(QStringLiteral("id")))
					continue;
				for(const char *key : { "address", "port", "name", "kind", "system", "wake" })
				{
					const QString k = QString::fromLatin1(key);
					// One added by hand keeps the address it was given
					if(k == QLatin1String("address") && m.value(QStringLiteral("manual")).toBool())
						continue;
					if(m.value(k) != f.value(k))
					{
						m[k] = f.value(k);
						updated = true;
					}
				}
			}
			v = m;
		}
		if(updated)
			settings->SetGameComputers(stored);
	}
	if(changed)
		emit HostsUpdated();
}
