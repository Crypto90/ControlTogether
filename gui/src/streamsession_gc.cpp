// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// A game computer as the session's console (docs/game-computer.md): controltogether-host on another
// computer shares its picture and sound, which go to this computer's screen and speakers and on
// to the guests exactly like a console's. Every player's controller goes back to it: the host's
// own as player 1, the guests' mixed into it or, with each their own controller, as players 2
// to 4. The session is a game on "this computer" (pc_source) whose capture is far away.
//
// From 0.9.10: every controller at the host's side is a player of its own once it is used (couch
// co-op), from the same players 2 to 4 as the guests'; the game computer plugs in what each player
// holds (a DualSense or DualShock 4 where it can), and what its game sets on them comes back to the
// controllers here (PadFeedback). The host alone may make it sleep, restart or shut down, and
// start Big Picture or a Steam game there.

#include "streamsession.h"
#include "pcsource.h"

#include <coplay/gamecomputer.h>
#include <coplay/host.h>
#include <controllermanager.h>

#include <chiaki/audio.h>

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
		case coplay::GcByeReason::Power:
			return StreamSession::tr("%1 was asked to sleep, restart or shut down, and does so now.").arg(name);
		case coplay::GcByeReason::Quit:
		default:
			return text.isEmpty() ? StreamSession::tr("%1 ended the session.").arg(name) : text;
	}
}

/** The kind a game computer plugs in for a controller here (Controller::CoPlayKind(): 1 a DualSense, 4 a DualShock 4). */
uint8_t GcKindOfController(int kind)
{
	return kind == 1 ? coplay::kGcPadDualSense : kind == 4 ? coplay::kGcPadDualShock4 : coplay::kGcPadXbox360;
}

/** ... for a guest's controller. */
uint8_t GcKindOfGuest(coplay::ControllerKind kind)
{
	return kind == coplay::ControllerKind::DualSense ? coplay::kGcPadDualSense
		: kind == coplay::ControllerKind::DualShock4 ? coplay::kGcPadDualShock4 : coplay::kGcPadXbox360;
}

QString GcKindWord(uint8_t kind)
{
	return kind == coplay::kGcPadDualSense ? QStringLiteral("dualsense")
		: kind == coplay::kGcPadDualShock4 ? QStringLiteral("dualshock4") : QStringLiteral("xbox");
}

/** Somebody holds it: a button, a trigger, or a stick well away from its middle (a resting stick drifts). */
bool GcUsed(const ChiakiControllerState &s)
{
	auto far_out = [](int16_t v) { return v > 20000 || v < -20000; };
	return s.buttons || s.l2_state > 60 || s.r2_state > 60 || far_out(s.left_x) || far_out(s.left_y)
		|| far_out(s.right_x) || far_out(s.right_y);
}

/** The player a DualSense's player lights show (PS5's patterns), 0 for another pattern. */
int GcPlayerOfLights(uint8_t lights)
{
	switch(lights & 0x1f)
	{
		case 0x04: return 1;
		case 0x0a: return 2;
		case 0x15: return 3;
		case 0x1b: return 4;
		case 0x1f: return 5;
		default: return 0;
	}
}

} // namespace

void StreamSession::GcStart()
{
	gc_cancel = false;
	gc_own_pad = std::make_unique<coplay::PadState>();
	gc_rumble.fill(0);
	gc_features = 0;
	gc_power_asked = 0;
	gc_power_doing = false;
	gc_feedback.assign(coplay::kGameComputerMaxPads, coplay::GcPadFeedback());
	gc_feedback_seen.fill(false);
	{
		std::lock_guard<std::mutex> lock(pc_players_mutex);
		gc_local_first = -1;
		gc_local_pad_of.clear();
		gc_local_pads.assign(coplay::kGameComputerMaxPads - 1, coplay::PadState());
		gc_local_kind.clear();
		gc_local_name.clear();
	}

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
	// What this app can do with a game computer of 0.9.10 (each used only where it can too): plug
	// in what each player holds, with motion and touchpad, and send back what the game sets on it;
	// sleep, restart, shut down; Steam's Big Picture and games
	hello.features |= coplay::kGcFeaturePadPlayStation | coplay::kGcFeaturePadMotion | coplay::kGcFeaturePadFeedback
		| coplay::kGcFeaturePower | coplay::kGcFeatureLaunch;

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
	callbacks.on_pad_feedback = [this](uint8_t pad, const coplay::GcPadFeedback &feedback) {
		QMetaObject::invokeMethod(this, [this, pad, feedback]() { GcOnPadFeedback(pad, feedback); }, Qt::QueuedConnection);
	};
	callbacks.on_power = [this](uint8_t action, bool doing, const std::string &text) {
		const QString why = QString::fromStdString(text);
		QMetaObject::invokeMethod(this, [this, action, doing, why]() {
			if(doing)
			{
				CHIAKI_LOGI(GetChiakiLog(), "Game computer: %s does it now (%d)", qPrintable(gc_name), static_cast<int>(action));
				gc_power_doing = true;
				return; // the session ends with its Bye
			}
			gc_power_asked = 0;
			CHIAKI_LOGW(GetChiakiLog(), "Game computer: %s cannot (%d): %s", qPrintable(gc_name), static_cast<int>(action), qPrintable(why));
			emit CoPlayNotice(action == coplay::kGcPowerSleep ? tr("%1 cannot go to sleep from here: %2").arg(gc_name, why)
				: action == coplay::kGcPowerRestart ? tr("%1 cannot restart from here: %2").arg(gc_name, why)
				: tr("%1 cannot shut down from here: %2").arg(gc_name, why));
		}, Qt::QueuedConnection);
	};
	callbacks.on_launch = [this](uint8_t op, bool ok, const std::string &text) {
		const QString why = QString::fromStdString(text);
		QMetaObject::invokeMethod(this, [this, op, ok, why]() {
			if(ok)
			{
				emit CoPlayNotice(op == coplay::kGcLaunchBigPicture ? tr("Big Picture opens on %1.").arg(gc_name)
					: tr("Steam starts the game on %1.").arg(gc_name));
				return;
			}
			emit CoPlayNotice(tr("Steam did not start it on %1: %2").arg(gc_name, why));
		}, Qt::QueuedConnection);
	};
	callbacks.on_games = [this](const std::vector<coplay::GcGame> &games, const std::string &problem) {
		QVariantList list;
		for(const coplay::GcGame &g : games)
			list.append(QVariantMap{ { QStringLiteral("appid"), static_cast<qint64>(g.appid) }, { QStringLiteral("name"), QString::fromStdString(g.name) } });
		const QString why = QString::fromStdString(problem);
		QMetaObject::invokeMethod(this, [this, list, why]() {
			gc_games = list;
			gc_games_problem = list.isEmpty() ? (why.isEmpty() ? tr("Steam has no games installed there.") : why) : QString();
			gc_games_loading = false;
			emit GameComputerGamesChanged();
		}, Qt::QueuedConnection);
	};
	callbacks.on_end = [this](coplay::GcEnd end, coplay::GcByeReason bye, const std::string &text) {
		// Asked by the host to go: said as what it does (it wakes from the app, where it can be woken)
		const int asked = gc_power_asked;
		QString why = end == coplay::GcEnd::Timeout
			? tr("%1 does not answer any more.").arg(gc_name)
			: ByeText(bye, gc_name, QString::fromStdString(text));
		// Its Bye said so, or it went quiet after it said it does it
		if((end == coplay::GcEnd::Bye && bye == coplay::GcByeReason::Power) || (end == coplay::GcEnd::Timeout && gc_power_doing))
		{
			why = asked == coplay::kGcPowerSleep
				? (!gc_can_wake ? tr("%1 went to sleep.").arg(gc_name)
					: tr("%1 went to sleep. Play on it again to wake it.").arg(gc_name))
				: asked == coplay::kGcPowerRestart ? tr("%1 restarts. Play on it again in a minute.").arg(gc_name)
				: asked == coplay::kGcPowerShutDown ? tr("%1 shuts down.").arg(gc_name)
				: why;
		}
		const bool unpaired = end == coplay::GcEnd::Bye && bye == coplay::GcByeReason::Unpaired;
		QMetaObject::invokeMethod(this, [this, why, unpaired]() {
			if(unpaired)
				emit GameComputerNotPaired(gc_id);
			PcFinish(CHIAKI_QUIT_REASON_STREAM_CONNECTION_UNKNOWN, why);
		}, Qt::QueuedConnection);
	};
	client->Start(callbacks);
	gc_features = w.status.features;
	emit GameComputerSwitchingChanged();

	// Connected, as a console's session is: the stream shows, the guests may come
	ChiakiEvent connected = {};
	connected.type = CHIAKI_EVENT_CONNECTED;
	Event(&connected);
	PcPlugPads();
	GcOnStatus(w.status);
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
	if(gc_client)
	{
		// Says goodbye: the game computer stops sharing and unplugs the controllers
		gc_client->Stop();
		gc_client.reset();
	}
}

void StreamSession::GcUpdatePads()
{
	if(!gc_client || !gc_own_pad)
		return;
	coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr;
	const bool each = host && host->GetMixMode() == coplay::MixMode::EachOwn;
	// Steam's own menus have the input (where the modes switch): only the host's controllers
	// reach them, the guests' rest as if nothing were pressed
	const bool held = GcHoldsGuests();
	// Player 1: the host's own controller (and keyboard), with the guests' mixed in where they
	// share it (together, one at a time, only the host)
	const coplay::PadState first = host && !each && !held ? host->MixedInput() : *gc_own_pad;
	// Player 1's kind: its controller's, else the one a DualSense wins among the others here
	uint8_t first_kind = coplay::kGcPadXbox360;
	for(auto controller : controllers)
	{
		if(GcSeated(controller))
			continue;
		const uint8_t kind = GcKindOfController(controller->CoPlayKind());
		if(controller->GetDeviceID() == gc_local_first)
		{
			first_kind = kind;
			break;
		}
		if(first_kind == coplay::kGcPadXbox360 || kind == coplay::kGcPadDualSense)
			first_kind = kind;
	}
	std::vector<coplay::PadState> pads(1, first);
	std::vector<uint8_t> kinds(1, first_kind);
	const std::vector<coplay::GuestInfo> guests = each ? host->Guests() : std::vector<coplay::GuestInfo>();
	{
		std::lock_guard<std::mutex> lock(pc_players_mutex);
		// Players 2 to 4: the guests who have them (each their own controller), the controllers here
		// that are players of their own; the last one that has anybody decides how many there are
		size_t count = each ? coplay::kGameComputerMaxPads : 1;
		for(const auto &e : gc_local_pad_of)
		{
			if(e.second >= 0)
				count = std::max(count, static_cast<size_t>(e.second) + 2);
		}
		pads.resize(count);
		kinds.resize(count, coplay::kGcPadXbox360);
		if(each)
		{
			for(const auto &e : pc_pad_of)
			{
				if(e.second < 0 || e.second >= static_cast<int>(coplay::kGameComputerMaxPads) - 1)
					continue;
				const size_t i = static_cast<size_t>(e.second) + 1;
				if(!held)
					pads[i] = host->GuestInput(e.first);
				for(const coplay::GuestInfo &g : guests)
				{
					if(g.slot == e.first)
						kinds[i] = GcKindOfGuest(g.controller);
				}
			}
		}
		for(const auto &e : gc_local_pad_of)
		{
			if(e.second < 0 || static_cast<size_t>(e.second) >= gc_local_pads.size())
				continue;
			const size_t i = static_cast<size_t>(e.second) + 1;
			pads[i] = controller_off ? coplay::PadState() : gc_local_pads[static_cast<size_t>(e.second)];
			auto k = gc_local_kind.find(e.first);
			kinds[i] = k != gc_local_kind.end() ? k->second : coplay::kGcPadXbox360;
		}
	}
	gc_client->SetPads(pads, kinds);
}

void StreamSession::GcDesktop(const coplay::KeyMouseUpdate &u)
{
	if(!gc_client)
		return;
	if(u.gone)
	{
		gc_client->SetDesktop(coplay::KeyMouseState(), true);
		return;
	}
	// The wheel as running totals of its own: whoever moves it, the game computer gets steps
	gc_desktop_wheel_y += u.wheel_y;
	gc_desktop_wheel_x += u.wheel_x;
	coplay::KeyMouseState s = u.state;
	s.absolute = true;
	s.wheel_y = gc_desktop_wheel_y;
	s.wheel_x = gc_desktop_wheel_x;
	gc_client->SetDesktop(s, false);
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
			// Player 1's controllers here (not the ones with a player of their own), and the guests sharing it
			ChiakiEvent rumble = {};
			rumble.type = CHIAKI_EVENT_RUMBLE;
			rumble.rumble.left = left;
			rumble.rumble.right = right;
			Event(&rumble);
			if(host && !each)
				host->SetRumble(left, right);
			continue;
		}
		// A controller here with that player of its own
		for(auto controller : controllers)
		{
			if(GcPlayerOfLocal(controller) == static_cast<int>(i))
				GcRumbleLocal(controller, left, right);
		}
		if(host && each)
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
	if(status.features != gc_features)
	{
		gc_features = status.features;
		emit GameComputerSwitchingChanged();
	}
	// With controllers (from 0.9.10): why a player's PlayStation controller is an Xbox controller there
	const QString kinds_note = status.pads > 0 ? QString::fromStdString(status.pads_problem) : QString();
	if(kinds_note != gc_kinds_note)
	{
		gc_kinds_note = kinds_note;
		if(!kinds_note.isEmpty())
			emit CoPlayNotice(tr("%1 plugs in an Xbox controller for a PlayStation controller: %2").arg(gc_name, kinds_note));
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

// ------------------------------------------------------------------ each controller here its own player

bool StreamSession::GcSeated(Controller *controller) const
{
	if(!gc_remote || !controller)
		return false;
	std::lock_guard<std::mutex> lock(pc_players_mutex);
	auto it = gc_local_pad_of.find(controller->GetDeviceID());
	return it != gc_local_pad_of.end() && it->second >= 0;
}

int StreamSession::GcPlayerOfLocal(Controller *controller) const
{
	if(!gc_remote || !controller)
		return 0;
	std::lock_guard<std::mutex> lock(pc_players_mutex);
	auto it = gc_local_pad_of.find(controller->GetDeviceID());
	return it != gc_local_pad_of.end() && it->second >= 0 ? it->second + 1 : 0;
}

bool StreamSession::GcLocalPlayer(Controller *controller, const ChiakiControllerState &state)
{
	if(!gc_remote || !controller || gc_local_pads.empty())
		return false;
	const int id = controller->GetDeviceID();
	int pad = -1;
	bool now_seated = false, no_seat = false;
	{
		std::lock_guard<std::mutex> lock(pc_players_mutex);
		auto it = gc_local_pad_of.find(id);
		if(it != gc_local_pad_of.end())
			pad = it->second;
		else if(id != gc_local_first && GcUsed(state))
		{
			if(gc_local_first < 0)
				gc_local_first = id; // the first one used: player 1
			else
			{
				// The lowest player that neither a guest nor another controller here has
				const int places = static_cast<int>(coplay::kGameComputerMaxPads) - 1;
				for(int p = 0; p < places && pad < 0; p++)
				{
					bool taken = false;
					for(const auto &e : pc_pad_of)
						taken = taken || e.second == p;
					for(const auto &e : gc_local_pad_of)
						taken = taken || e.second == p;
					if(!taken)
						pad = p;
				}
				gc_local_pad_of[id] = pad;
				gc_local_kind[id] = GcKindOfController(controller->CoPlayKind());
				gc_local_name[id] = controller->GetName();
				now_seated = pad >= 0;
				no_seat = pad < 0;
			}
		}
		if(pad >= 0 && static_cast<size_t>(pad) < gc_local_pads.size())
			gc_local_pads[static_cast<size_t>(pad)] = controller_off ? coplay::PadState() : PadOf(state);
	}
	if(now_seated || no_seat)
	{
		const QString name = controller->GetName();
		CHIAKI_LOGI(GetChiakiLog(), now_seated ? "Game computer: %s plays as player %d" : "Game computer: %s plays as player 1 (no player free)",
			qPrintable(name), pad + 2);
		if(now_seated)
		{
			// Its lights say which player, until the game sets them
			controller->ChangePlayerIndex(static_cast<uint8_t>(pad + 1));
			emit CoPlayNotice(tr("%1 plays as player %2 on %3.").arg(name).arg(pad + 2).arg(gc_name));
		}
		else
			emit CoPlayNotice(tr("All four players on %1 are taken: %2 plays along as player 1.").arg(gc_name, name));
		QMetaObject::invokeMethod(this, [this]() {
			PcAssignPlayers();
			CoPlayUpdatePlayers();
			emit GameComputerPlayersChanged();
		}, Qt::QueuedConnection);
	}
	return pad >= 0;
}

void StreamSession::GcForgetLocal(int id)
{
	if(!gc_remote)
		return;
	bool changed = false;
	{
		std::lock_guard<std::mutex> lock(pc_players_mutex);
		if(gc_local_first == id)
		{
			// Player 1 keeps the keyboard and the others' places: the next one used is player 1's
			gc_local_first = -1;
			changed = true;
		}
		auto it = gc_local_pad_of.find(id);
		if(it != gc_local_pad_of.end())
		{
			if(it->second >= 0 && static_cast<size_t>(it->second) < gc_local_pads.size())
				gc_local_pads[static_cast<size_t>(it->second)] = coplay::PadState();
			gc_local_pad_of.erase(it);
			changed = true;
		}
		gc_local_kind.erase(id);
		gc_local_name.erase(id);
	}
	if(!changed)
		return;
	PcAssignPlayers();
	GcUpdatePads();
	CoPlayUpdatePlayers();
	emit GameComputerPlayersChanged();
}

QVariantList StreamSession::GetGameComputerPlayers() const
{
	QVariantList list;
	if(!gc_remote)
		return list;
	auto kind_there = [this](int player) {
		const size_t i = static_cast<size_t>(player - 1);
		return i < gc_feedback.size() && gc_feedback_seen[i] ? GcKindWord(gc_feedback[i].kind) : QString();
	};
	QString first_name;
	std::map<int, std::pair<int, QString>> seated; // player -> (device, name)
	{
		std::lock_guard<std::mutex> lock(pc_players_mutex);
		auto own = gc_local_name.find(gc_local_first);
		if(own != gc_local_name.end())
			first_name = own->second;
		for(const auto &e : gc_local_pad_of)
		{
			if(e.second >= 0)
			{
				auto n = gc_local_name.find(e.first);
				seated[e.second + 2] = { e.first, n != gc_local_name.end() ? n->second : QString() };
			}
		}
	}
	if(first_name.isEmpty())
	{
		for(auto controller : controllers)
		{
			if(controller->GetDeviceID() == gc_local_first)
				first_name = controller->GetName();
		}
	}
	list.append(QVariantMap{ { QStringLiteral("player"), 1 }, { QStringLiteral("name"), first_name }, { QStringLiteral("kind"), kind_there(1) } });
	for(const auto &e : seated)
		list.append(QVariantMap{ { QStringLiteral("player"), e.first }, { QStringLiteral("name"), e.second.second }, { QStringLiteral("kind"), kind_there(e.first) } });
	return list;
}

void StreamSession::GcRumbleLocal(Controller *controller, uint8_t left, uint8_t right)
{
	if(!controller || ps5_rumble_intensity < 0)
		return;
	if(controller->IsDualSense() || controller->IsDualSenseEdge())
		controller->SetRumble(left, right);
	else
		controller->SetRumble(static_cast<uint8_t>(left * rumble_multiplier), static_cast<uint8_t>(right * rumble_multiplier));
}

void StreamSession::GcOnPadFeedback(uint8_t pad, const coplay::GcPadFeedback &f)
{
	if(!gc_client || pad >= gc_feedback.size())
		return;
	coplay::GcPadFeedback &before = gc_feedback[pad];
	const bool first = !gc_feedback_seen[pad];
	const bool kind_changed = first || before.kind != f.kind;
	auto changed = [&](uint8_t part, bool differs) {
		return (f.set & part) && (first || !(before.set & part) || differs);
	};
	const bool light_bar = changed(coplay::kGcFeedbackLightBar, before.light_bar != f.light_bar);
	const bool player_lights = changed(coplay::kGcFeedbackPlayerLights, before.player_lights != f.player_lights);
	const bool triggers = changed(coplay::kGcFeedbackTriggers, before.trigger_left_mode != f.trigger_left_mode
		|| before.trigger_left != f.trigger_left || before.trigger_right_mode != f.trigger_right_mode || before.trigger_right != f.trigger_right);
	before = f;
	gc_feedback_seen[pad] = true;
	if(kind_changed)
	{
		CHIAKI_LOGI(GetChiakiLog(), "Game computer: player %d has a %s there", pad + 1,
			f.kind == coplay::kGcPadDualSense ? "DualSense" : f.kind == coplay::kGcPadDualShock4 ? "DualShock 4" : "Xbox 360 controller");
		emit GameComputerPlayersChanged();
	}
	if(!light_bar && !player_lights && !triggers)
		return;
	// The controllers here that are this player: player 1's are all but the ones with a player of their own
	for(auto controller : controllers)
	{
		if(GcPlayerOfLocal(controller) != pad)
			continue;
		if(light_bar)
			controller->ChangeLEDColor(f.light_bar.data());
		if(player_lights)
		{
			if(controller->IsDualSense() || controller->IsDualSenseEdge())
				controller->SetPlayerLights(f.player_lights);
			else if(const int number = GcPlayerOfLights(f.player_lights))
				controller->ChangePlayerIndex(static_cast<uint8_t>(number - 1));
		}
		if(triggers && ps5_trigger_intensity >= 0)
			controller->SetTriggerEffects(f.trigger_left_mode, f.trigger_left.data(), f.trigger_right_mode, f.trigger_right.data());
	}
	// Player 1's guests, as from a console, where they share the one controller
	coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr;
	if(host && pad == 0 && host->GetMixMode() != coplay::MixMode::EachOwn)
	{
		if(light_bar)
			host->SetLed(f.light_bar.data());
		if(triggers)
			host->SetTriggerEffects(f.trigger_left_mode, f.trigger_right_mode, f.trigger_left.data(), f.trigger_right.data());
	}
}

bool StreamSession::GetGameComputerCanPower() const
{
	return gc_client && !IsCoPlayGuest() && (gc_features & coplay::kGcFeaturePower);
}

bool StreamSession::GetGameComputerCanLaunch() const
{
	return gc_client && !IsCoPlayGuest() && (gc_features & coplay::kGcFeatureLaunch);
}

void StreamSession::gameComputerPower(int action)
{
	// The host's own: a guest never has the game computer's session
	if(!GetGameComputerCanPower() || action < coplay::kGcPowerSleep || action > coplay::kGcPowerShutDown)
		return;
	CHIAKI_LOGI(GetChiakiLog(), "Game computer: asking %s to %s", qPrintable(gc_name),
		action == coplay::kGcPowerSleep ? "go to sleep" : action == coplay::kGcPowerRestart ? "restart" : "shut down");
	if(gc_client->Power(static_cast<uint8_t>(action)))
		gc_power_asked = action;
	// No answer at all: it never heard (the session goes on)
	QTimer::singleShot(10000, this, [this, action]() {
		if(gc_power_asked != action || !gc_client)
			return;
		gc_power_asked = 0;
		emit CoPlayNotice(tr("%1 did not answer. Its log there says why (journalctl --user -u psrpt-host).").arg(gc_name));
	});
}

void StreamSession::gameComputerListGames()
{
	if(!GetGameComputerCanLaunch())
		return;
	gc_games_loading = gc_client->ListGames();
	gc_games_problem.clear();
	emit GameComputerGamesChanged();
}

void StreamSession::gameComputerLaunch(int appid)
{
	if(!GetGameComputerCanLaunch() || appid < 0)
		return;
	if(appid)
		CHIAKI_LOGI(GetChiakiLog(), "Game computer: starting Steam's game %d on %s", appid, qPrintable(gc_name));
	else
		CHIAKI_LOGI(GetChiakiLog(), "Game computer: starting Big Picture on %s", qPrintable(gc_name));
	gc_client->Launch(appid ? coplay::kGcLaunchGame : coplay::kGcLaunchBigPicture, static_cast<uint32_t>(appid));
}
