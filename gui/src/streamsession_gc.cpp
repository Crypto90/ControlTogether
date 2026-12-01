// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// A game computer as the session's console (docs/game-computer.md): controltogether-host on another
// computer shares its picture and sound, which go to this computer's screen and speakers and on
// to the guests exactly like a console's. Every player's controller goes back to it: the host's
// own as player 1, the guests' mixed into it or, with each their own controller, as players 2
// to 4. The session is a game on "this computer" (pc_source) whose capture is far away.

#include "streamsession.h"
#include "pcsource.h"

#include <coplay/desktop.h>
#include <coplay/gamecomputer.h>
#include <coplay/host.h>

#include <chiaki/audio.h>
#include <chiaki/time.h>

#include <QMetaObject>
#include <QNetworkInterface>

#include <algorithm>
#include <chrono>
#include <thread>

#ifndef PSRPT_VERSION
#define PSRPT_VERSION "dev"
#endif

namespace {

/** The game computer's own words for why it ended the session, in the app's. */
QString ByeText(coplay::GcByeReason bye, const QString &name, const QString &text)
{
	switch(bye)
	{
		case coplay::GcByeReason::Stopped:
			return StreamSession::tr("%1 stopped sharing (controltogether-host ended there).").arg(name);
		case coplay::GcByeReason::SharingEnded:
			return text.isEmpty() ? StreamSession::tr("%1 stopped sharing its picture.").arg(name) : text;
		case coplay::GcByeReason::Unpaired:
			return StreamSession::tr("%1 removed this app from its paired apps. Pair again to play there.").arg(name);
		case coplay::GcByeReason::TakenOver:
			return StreamSession::tr("Another app took over %1.").arg(name);
		case coplay::GcByeReason::Quit:
		default:
			return text.isEmpty() ? StreamSession::tr("%1 ended the session.").arg(name) : text;
	}
}

} // namespace

void StreamSession::GcStart()
{
	gc_cancel = false;
	gc_own_pad = std::make_unique<coplay::PadState>();
	gc_desktop_own = std::make_unique<coplay::KeyMouseState>();
	gc_desktop_placed = false;
	gc_rumble.fill(0);

	coplay::GameComputerClientConfig config;
	if(!coplay::GameComputerIdFromString(gc_app_id.toStdString(), config.app_id) || gc_key.size() != static_cast<int>(config.pair_key.size()))
	{
		PcFinish(CHIAKI_QUIT_REASON_STREAM_CONNECTION_UNKNOWN, tr("%1 is not paired with this app. Pair it first.").arg(gc_name));
		return;
	}
	std::copy(gc_key.constBegin(), gc_key.constEnd(), config.pair_key.begin());
	coplay::GcHello &hello = config.hello;
	const QString own = CoPlayOwnName();
	hello.app_name = (own.isEmpty() ? QStringLiteral("ControlTogether") : own).toStdString();
	hello.app_version = PSRPT_VERSION;
	// What it shares: a window or a screen chosen in the app, else its whole screen
	const QString kind = pc_target.value(QStringLiteral("kind")).toString();
	if(!kind.isEmpty())
	{
		hello.target.kind = kind.toStdString();
		hello.target.handle = pc_target.value(QStringLiteral("handle")).toString().toULongLong();
		hello.target.title = pc_target.value(QStringLiteral("title")).toString().toStdString();
		hello.target.app = pc_target.value(QStringLiteral("app")).toString().toStdString();
		hello.target.pid = pc_target.value(QStringLiteral("pid")).toUInt();
		hello.target.token = pc_target.value(QStringLiteral("token")).toString().toStdString();
	}
	hello.height = static_cast<uint16_t>(std::clamp(pc_height, 360, 2160));
	hello.fps = static_cast<uint8_t>(std::clamp(pc_fps, 15, 120));
	hello.kbps = pc_video_kbps > 0 ? static_cast<uint32_t>(pc_video_kbps) : 0;
	// Through a relay that asks for less than the game computer's Auto would send: at most that
	if(relay_max_kbps)
	{
		const int wanted = pc_video_kbps > 0 ? pc_video_kbps : PcSource::BitrateFor(pc_width, pc_height, pc_fps);
		if(wanted > static_cast<int>(relay_max_kbps))
		{
			hello.kbps = relay_max_kbps;
			CHIAKI_LOGI(GetChiakiLog(), "Game computer: asking for %u kbit/s instead of %d, the most the relay asks for each guest",
				static_cast<unsigned>(relay_max_kbps), wanted);
		}
		sent_kbps = std::min(wanted, static_cast<int>(relay_max_kbps));
	}
	else
		sent_kbps = pc_video_kbps > 0 ? pc_video_kbps : PcSource::BitrateFor(pc_width, pc_height, pc_fps);
	coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr;
	hello.pads = host && host->GetMixMode() == coplay::MixMode::EachOwn ? 4 : 1;

	const std::string address = gc_address.toStdString();
	const uint16_t port = gc_port;
	CHIAKI_LOGI(GetChiakiLog(), "Game computer: connecting to %s (%s:%u)", qPrintable(gc_name), address.c_str(), static_cast<unsigned>(port));
	// Asleep: the magic packet to every network here and to where it was, again while it wakes
	std::vector<std::string> wake;
	std::vector<coplay::Address> wake_to;
	if(!gc_wake.isEmpty())
	{
		for(const QString &mac : gc_wake)
			wake.push_back(mac.toStdString());
		auto add = [&wake_to](const QString &ip) {
			coplay::Address a;
			if(coplay::ParseAddress(ip.toStdString(), 9, a))
				wake_to.push_back(a);
		};
		add(QStringLiteral("255.255.255.255"));
		for(const QNetworkInterface &nic : QNetworkInterface::allInterfaces())
		{
			if(!(nic.flags() & QNetworkInterface::IsUp) || (nic.flags() & QNetworkInterface::IsLoopBack))
				continue;
			for(const QNetworkAddressEntry &e : nic.addressEntries())
			{
				if(e.ip().protocol() == QAbstractSocket::IPv4Protocol && !e.broadcast().isNull())
					add(e.broadcast().toString());
			}
		}
		add(gc_address);
		CHIAKI_LOGI(GetChiakiLog(), "Game computer: %s is asleep, waking it (%d adapter(s))", qPrintable(gc_name),
			static_cast<int>(wake.size()));
		gc_waking = true;
		emit GameComputerSwitchingChanged();
	}
	gc_connect_thread = std::thread([this, config, address, port, wake, wake_to]() mutable {
		std::string error;
		std::vector<coplay::Address> resolved;
		if(!coplay::Resolve(address, port, resolved, &error) || resolved.empty())
		{
			const QString why = tr("%1 cannot be reached at %2: %3").arg(gc_name, QString::fromStdString(address), QString::fromStdString(error));
			QMetaObject::invokeMethod(this, [this, why]() {
				if(!gc_cancel)
					PcFinish(CHIAKI_QUIT_REASON_STREAM_CONNECTION_UNKNOWN, why);
			}, Qt::QueuedConnection);
			return;
		}
		// IPv4 first: a game computer on the local network answers there
		auto v4 = std::find_if(resolved.begin(), resolved.end(), [](const coplay::Address &a) { return !a.IsIPv6(); });
		config.address = v4 != resolved.end() ? *v4 : resolved.front();
		// Asleep: woken, and asked again while it wakes (a minute and a half: a computer that
		// sleeps deeply takes its time, and its network comes last)
		const auto wake_start = std::chrono::steady_clock::now();
		auto wake_left = [&wake_start]() {
			return std::chrono::steady_clock::now() - wake_start < std::chrono::seconds(90);
		};
		if(!wake.empty())
			coplay::SendWakeOnLan(wake, wake_to);
		std::shared_ptr<coplay::GameComputerClient> client;
		coplay::GcRejectReason reason{};
		bool ok = false;
		for(;;)
		{
			client = std::make_shared<coplay::GameComputerClient>(config);
			{
				std::lock_guard<std::mutex> lock(pc_players_mutex);
				gc_client_pending = client;
			}
			if(gc_cancel)
				client->CancelConnect();
			reason = coplay::GcRejectReason{};
			error.clear();
			ok = client->Connect(&error, &reason, [this](uint8_t waiting_for) {
				CHIAKI_LOGI(GetChiakiLog(), waiting_for == coplay::kGcSwitchingWaitsForChoice
					? "Game computer: %s asks on its own screen what to share"
					: "Game computer: %s starts its picture", qPrintable(gc_name));
				// The connecting screen says that somebody there has to choose (as while switching modes)
				QMetaObject::invokeMethod(this, [this, waiting_for]() {
					if(gc_cancel || gc_switching == waiting_for)
						return;
					gc_switching = waiting_for;
					emit GameComputerSwitchingChanged();
				}, Qt::QueuedConnection);
			});
			// It answers, or says no: done. No answer while it wakes: the packet again, and asked again
			const bool no_answer = !ok && error.rfind("The game computer does not answer", 0) == 0;
			if(ok || wake.empty() || !no_answer || gc_cancel || !wake_left())
				break;
			coplay::SendWakeOnLan(wake, wake_to);
			std::this_thread::sleep_for(std::chrono::milliseconds(1000));
		}
		if(!wake.empty())
		{
			CHIAKI_LOGI(GetChiakiLog(), ok ? "Game computer: %s is awake" : "Game computer: %s did not wake", qPrintable(gc_name));
			QMetaObject::invokeMethod(this, [this]() {
				gc_waking = false;
				emit GameComputerSwitchingChanged();
			}, Qt::QueuedConnection);
			if(!ok && error.rfind("The game computer does not answer", 0) == 0)
				error = tr("It did not wake. It wakes over the network from sleep, not when it is switched off, and only where it was set up for it (controltogether-host wake).").toStdString();
		}
		{
			std::lock_guard<std::mutex> lock(pc_players_mutex);
			gc_client_pending.reset();
		}
		const QString why = QString::fromStdString(error);
		const bool not_paired = !ok && reason == coplay::GcRejectReason::NotPaired;
		QMetaObject::invokeMethod(this, [this, client, ok, why, not_paired]() {
			if(gc_cancel)
			{
				client->Stop();
				return;
			}
			if(!ok)
			{
				if(not_paired)
					emit GameComputerNotPaired(gc_id);
				PcFinish(CHIAKI_QUIT_REASON_STREAM_CONNECTION_UNKNOWN, tr("%1: %2").arg(gc_name, why));
				return;
			}
			GcConnected(client);
		}, Qt::QueuedConnection);
	});
}

void StreamSession::gameComputerSwitchMode()
{
	// Not while it switches; but while its desktop waits for a choice on its screen, back to Game Mode
	const bool guest = IsCoPlayGuest();
	if((!gc_client && !guest) || gc_mode == coplay::kGcModeNone || gc_switch_asked
		|| (gc_switching && gc_switching != coplay::kGcSwitchingWaitsForChoice))
		return;
	const uint8_t to = gc_mode == coplay::kGcModeGame ? coplay::kGcModeDesktop : coplay::kGcModeGame;
	CHIAKI_LOGI(GetChiakiLog(), "Game computer: asking %s to switch to %s", guest ? "the host" : qPrintable(gc_name),
		to == coplay::kGcModeDesktop ? "Desktop Mode" : "Game Mode");
	// A friend asks the host, whose app asks its game computer
	if(guest)
		CoPlayRequestModeSwitch(to);
	else
		gc_client->SwitchMode(to);
	gc_switch_asked = true;
	gc_switch_seen = false;
	// It starts switching within a moment (its status says so); else it said no, or never heard
	QTimer::singleShot(guest ? 10000 : 8000, this, [this, guest]() {
		if(!gc_switch_asked)
			return;
		gc_switch_asked = false;
		if(gc_switch_seen)
			return;
		if(guest)
			emit CoPlayNotice(tr("The game computer did not switch modes."));
		else if(gc_client)
			emit CoPlayNotice(tr("%1 did not switch modes. Its log there says why (journalctl --user -u psrpt-host).").arg(gc_name));
	});
}

void StreamSession::SetCoPlayGuestsSwitchModes(bool on)
{
	if(gc_guests_switch_modes == on)
		return;
	gc_guests_switch_modes = on;
	emit GameComputerSwitchingChanged();
	GcSyncRoomModes();
	// Steam's menus may be open right now: the guests' controllers reach them, or no longer
	GcUpdatePads();
}

void StreamSession::GcRoomModes(int switching, int mode_for_guests)
{
	if(gc_switch_asked && (switching == coplay::kGcSwitchingToDesktop || switching == coplay::kGcSwitchingToGameMode))
		gc_switch_seen = true;
	if(switching != gc_switching)
		CHIAKI_LOGI(GetChiakiLog(), switching ? "The host's game computer switches modes (%d), the room stays"
			: "The host's game computer is back after switching modes", switching);
	gc_switching = switching;
	gc_mode = mode_for_guests;
	emit GameComputerSwitchingChanged();
}

void StreamSession::GcGuestSwitchesMode(const QString &who, uint8_t mode)
{
	// As the host's own button: only where the host lets friends, and not while it goes from one
	// mode to the other; from the desktop's question on its screen, back to Game Mode
	if(!gc_guests_switch_modes || !gc_client || gc_mode == coplay::kGcModeNone || gc_switch_asked)
		return;
	const bool waits = gc_switching == coplay::kGcSwitchingWaitsForChoice;
	if((gc_switching && !waits) || (!waits && mode == gc_mode) || (waits && mode != coplay::kGcModeGame))
		return;
	CHIAKI_LOGI(GetChiakiLog(), "Game computer: %s switches %s to %s", qPrintable(who), qPrintable(gc_name),
		mode == coplay::kGcModeDesktop ? "Desktop Mode" : "Game Mode");
	emit CoPlayNotice(mode == coplay::kGcModeDesktop ? tr("%1 switches %2 to Desktop Mode.").arg(who, gc_name)
		: tr("%1 switches %2 to Game Mode.").arg(who, gc_name));
	gc_client->SwitchMode(mode);
	gc_switch_asked = true;
	gc_switch_seen = false;
	QTimer::singleShot(8000, this, [this]() {
		if(!gc_switch_asked)
			return;
		gc_switch_asked = false;
		if(!gc_switch_seen && gc_client)
			emit CoPlayNotice(tr("%1 did not switch modes. Its log there says why (journalctl --user -u psrpt-host).").arg(gc_name));
	});
}

void StreamSession::GcConnected(const std::shared_ptr<coplay::GameComputerClient> &client)
{
	gc_client = client;
	if(gc_switching != client->Welcome().status.switching || gc_mode != client->Welcome().status.mode)
	{
		gc_switching = client->Welcome().status.switching;
		gc_mode = client->Welcome().status.mode;
		emit GameComputerSwitchingChanged();
	}
	GcSyncRoomModes();
	const coplay::GcWelcome &w = client->Welcome();
	// Remote desktop there (the host's own, the guests'): from 0.9.8 on
	gc_takes_desktop = w.status.takes_desktop;
	if(gc_desktop_on && !gc_takes_desktop)
		GcDesktopTooOld();
	CHIAKI_LOGI(GetChiakiLog(), "Game computer: %s shares %s, %ux%u at %u fps (%s), %u controller(s)",
		qPrintable(gc_name), w.status.title.c_str(), w.status.width, w.status.height, w.status.fps,
		w.status.encoder.c_str(), w.status.pads);
	pc_width = w.status.width;
	pc_height = w.status.height;
	if(w.status.fps)
		pc_fps = w.status.fps;
	pc_target[QStringLiteral("title")] = QString::fromStdString(w.status.title);

	// The guests' decoders get its picture's size, as for a game on this computer
	CoPlaySetPictureSize(w.status.width, w.status.height, pc_fps);
	// Its sound as a console's: to this computer's speakers and to the guests. The header goes
	// in with the first frame, on the client's thread: opening the sound output waits for this
	// (the main) thread, as it does for a console's, whose sound arrives on a thread of its own
	ChiakiAudioHeader header;
	chiaki_audio_header_set(&header, w.audio.channels ? w.audio.channels : 2, w.audio.bits ? w.audio.bits : 16,
		w.audio.rate ? w.audio.rate : 48000, w.audio.frame_size ? w.audio.frame_size : 480);
	auto header_sent = std::make_shared<bool>(false);

	coplay::GameComputerClientCallbacks callbacks;
	// On the client's thread
	callbacks.on_video = [this](const coplay::AssembledFrame &frame) {
		CoPlayVideoSampleCb(const_cast<uint8_t *>(frame.data.data()), frame.data.size(), static_cast<int32_t>(frame.frames_lost),
			frame.recovered, this);
	};
	callbacks.on_audio = [this, header, header_sent](const uint8_t *data, size_t size) {
		if(!*header_sent)
		{
			*header_sent = true;
			ChiakiAudioHeader h = header;
			CoPlayAudioHeaderCb(&h, this);
		}
		CoPlayAudioFrameCb(const_cast<uint8_t *>(data), size, this);
	};
	callbacks.on_status = [this](const coplay::GcStatus &status) {
		QMetaObject::invokeMethod(this, [this, status]() { GcOnStatus(status); }, Qt::QueuedConnection);
	};
	callbacks.on_end = [this](coplay::GcEnd end, coplay::GcByeReason bye, const std::string &text) {
		const QString why = end == coplay::GcEnd::Timeout
			? tr("%1 does not answer any more.").arg(gc_name)
			: ByeText(bye, gc_name, QString::fromStdString(text));
		const bool unpaired = end == coplay::GcEnd::Bye && bye == coplay::GcByeReason::Unpaired;
		QMetaObject::invokeMethod(this, [this, why, unpaired]() {
			if(unpaired)
				emit GameComputerNotPaired(gc_id);
			PcFinish(CHIAKI_QUIT_REASON_STREAM_CONNECTION_UNKNOWN, why);
		}, Qt::QueuedConnection);
	};
	client->Start(callbacks);

	// Connected, as a console's session is: the stream shows, the guests may come
	ChiakiEvent connected = {};
	connected.type = CHIAKI_EVENT_CONNECTED;
	Event(&connected);
	PcPlugPads();
	GcOnStatus(w.status);
	// Control the game computer, and the guests' remote desktop there, are possible from now on
	emit CoPlayChanged();
}

void StreamSession::GcStop()
{
	gc_cancel = true;
	{
		std::lock_guard<std::mutex> lock(pc_players_mutex);
		if(gc_client_pending)
			gc_client_pending->CancelConnect();
	}
	if(gc_connect_thread.joinable())
		gc_connect_thread.join();
	if(remote_pointer)
		remote_pointer->Reset();
	if(gc_client)
	{
		// Says goodbye: the game computer stops sharing, unplugs the controllers, lets go of the keys
		gc_client->Stop();
		gc_client.reset();
	}
}

void StreamSession::GcUpdatePads()
{
	if(!gc_client || !gc_own_pad)
		return;
	std::vector<coplay::PadState> pads;
	coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr;
	// Steam's own menus have the input (where the modes switch): only the host's controller
	// reaches them, the guests' rest as if nothing were pressed
	const bool held = GcHoldsGuests();
	if(host && host->GetMixMode() == coplay::MixMode::EachOwn)
	{
		// Player 1 the host, 2 to 4 the guests who have them
		pads.resize(4);
		pads[0] = *gc_own_pad;
		std::lock_guard<std::mutex> lock(pc_players_mutex);
		for(const auto &e : pc_pad_of)
		{
			if(e.second >= 0 && e.second < 3 && !held)
				pads[static_cast<size_t>(e.second) + 1] = host->GuestInput(e.first);
		}
	}
	else if(host && held)
		pads.push_back(*gc_own_pad);
	else if(host)
	{
		// Together, one at a time, or only the host: one controller, as a console has
		pads.push_back(host->MixedInput());
	}
	else
		pads.push_back(*gc_own_pad);
	gc_client->SetPads(pads);
}

void StreamSession::setGameComputerDesktop(bool on)
{
	if(!gc_remote || on == gc_desktop_on)
	{
		emit CoPlayChanged(); // the switch shows what it is
		return;
	}
	// A game computer of before 0.9.8 would take nothing: said, and it stays off
	if(on && gc_client && !gc_takes_desktop)
	{
		GcDesktopTooOld();
		return;
	}
	gc_desktop_on = on;
	CHIAKI_LOGI(GetChiakiLog(), on ? "Game computer: your own mouse and keyboard work on %s over its picture"
		: "Game computer: your own mouse and keyboard no longer work on %s", qPrintable(gc_name));
	if(!on)
		GcDesktopLetGo();
	emit GameComputerDesktopRemembered(gc_id, on);
	emit CoPlayChanged();
}

void StreamSession::GcDesktopTooOld()
{
	CHIAKI_LOGW(GetChiakiLog(), "Game computer: %s is older than 0.9.8 and takes no mouse and keyboard: Control the game computer is off",
		qPrintable(gc_name));
	emit CoPlayNotice(tr("%1 does not take your mouse and keyboard yet: Control the game computer needs ControlTogether 0.9.8 or newer there. Update it from its card on the start page.").arg(gc_name));
	if(gc_desktop_on)
	{
		gc_desktop_on = false;
		emit GameComputerDesktopRemembered(gc_id, false);
	}
	emit CoPlayChanged();
}

bool StreamSession::GcDesktopCapturing() const
{
	return gc_remote && gc_desktop_on && gc_client && gc_takes_desktop;
}

void StreamSession::GcDesktopOwn(int wheel_y, int wheel_x)
{
	// Only from where the pointer is over the picture: never at a place it has not been
	if(!GcDesktopCapturing() || !gc_desktop_own || !gc_desktop_placed)
		return;
	// The host's own takes the pointer at once; a guest gets it back once it rests
	RemotePointer().Update(coplay::kDesktopHost, *gc_desktop_own, wheel_y, wheel_x, chiaki_time_now_monotonic_ms());
}

void StreamSession::GcDesktopLetGo()
{
	if(gc_desktop_own)
	{
		gc_desktop_own->buttons = 0;
		gc_desktop_own->keys.clear();
	}
	// Where it is comes again with the next move over the picture
	gc_desktop_placed = false;
	if(remote_pointer)
		remote_pointer->Leave(coplay::kDesktopHost);
}

void StreamSession::GcOnStatus(const coplay::GcStatus &status)
{
	if(!gc_client)
		return;
	coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr;
	const bool each = host && host->GetMixMode() == coplay::MixMode::EachOwn;
	// The motors of its controllers: player 1's are the host's own, the others the guests'
	for(size_t i = 0; i < gc_rumble.size(); i++)
	{
		const uint16_t now = static_cast<uint16_t>(status.rumble_left[i] << 8 | status.rumble_right[i]);
		if(now == gc_rumble[i])
			continue;
		gc_rumble[i] = now;
		const uint8_t left = status.rumble_left[i], right = status.rumble_right[i];
		if(i == 0)
		{
			ChiakiEvent rumble = {};
			rumble.type = CHIAKI_EVENT_RUMBLE;
			rumble.rumble.left = left;
			rumble.rumble.right = right;
			Event(&rumble);
			if(host && !each)
				host->SetRumble(left, right);
		}
		else if(host && each)
		{
			std::lock_guard<std::mutex> lock(pc_players_mutex);
			for(const auto &e : pc_pad_of)
			{
				if(e.second == static_cast<int>(i) - 1)
					host->SetGuestRumble(e.first, left, right);
			}
		}
	}
	// Switching between Game Mode and Desktop Mode, the session stays: the stream view shows its
	// switching screen until the picture is back
	if(gc_switch_asked && (status.switching == coplay::kGcSwitchingToDesktop || status.switching == coplay::kGcSwitchingToGameMode))
		gc_switch_seen = true;
	if((status.steam_menu != 0) != gc_steam_menu)
	{
		gc_steam_menu = status.steam_menu != 0;
		CHIAKI_LOGI(GetChiakiLog(), gc_steam_menu
			? (gc_guests_switch_modes ? "Game computer: Steam's own screens have the input" : "Game computer: Steam's own screens have the input, only the host's controller reaches them")
			: "Game computer: a game has the input again");
		GcUpdatePads();
	}
	if(status.switching != gc_switching || status.mode != gc_mode)
	{
		if(status.switching != gc_switching)
			CHIAKI_LOGI(GetChiakiLog(), status.switching ? "Game computer: switching modes (%d), the session stays"
				: "Game computer: the picture is back after switching modes", status.switching);
		gc_switching = status.switching;
		gc_mode = status.mode;
		emit GameComputerSwitchingChanged();
		GcSyncRoomModes();
	}
	// The game it runs, for the room and the others
	const QString game = QString::fromStdString(status.game);
	if(game != pc_game)
	{
		pc_game = game;
		if(!pc_game.isEmpty())
			CHIAKI_LOGI(GetChiakiLog(), "Game computer: playing %s", qPrintable(pc_game));
		SetCoPlayRoomGame(pc_game, QString());
		emit PcGameChanged(pc_game);
	}
	// No controllers there: the players watch, and the host is told why once
	const QString problem = status.pads == 0 && !status.pads_problem.empty() ? QString::fromStdString(status.pads_problem) : QString();
	if(problem != gc_pads_note)
	{
		gc_pads_note = problem;
		pc_pads_problem = problem;
		if(!problem.isEmpty())
			emit CoPlayNotice(tr("%1 has no controllers for the players: you and your friends watch there. %2").arg(gc_name, problem));
	}
	// Another picture size (the shared window changed): the guests' decoders follow it
	if(status.width && status.height && (status.width != pc_width || status.height != pc_height))
	{
		pc_width = status.width;
		pc_height = status.height;
		CoPlaySetPictureSize(pc_width, pc_height, pc_fps);
	}
}
