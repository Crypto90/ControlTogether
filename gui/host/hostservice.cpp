// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "hostservice.h"
#include "hostdisplay.h"
#include "hostsystem.h"
#include "hostupdate.h"

#include "pcsource.h"
#include "virtualpads.h"
#include "pcinput.h"
#include "appupdatesocket.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QLocalSocket>
#include <QProcess>

#include <algorithm>
#include <cstdio>

#ifndef _WIN32
#include <unistd.h>
#endif

#ifndef PSRPT_VERSION
#define PSRPT_VERSION "dev"
#endif

namespace {

/** How often the game on the shared screen is looked for again. */
constexpr int kGameCheckMs = 15000;
/** Its own download looks for a newer version this long after it starts, and then every few hours. */
constexpr int kFirstUpdateCheckMs = 2 * 60 * 1000;
/** How often it looks whether its program was replaced, and whether a waiting update can go ahead. */
constexpr int kRestartCheckMs = 60 * 1000;
/** Never starts anew sooner than this after it started: a system that starts the old program again would make it go round. */
constexpr qint64 kRestartNotBeforeSecs = 120;

coplay::GameComputerTarget ToGc(const PcSource::Target &t)
{
	coplay::GameComputerTarget g;
	g.kind = t.kind.toStdString();
	g.handle = t.handle;
	g.title = t.title.toStdString();
	g.app = t.app.toStdString();
	g.pid = t.pid;
	g.width = static_cast<uint16_t>(qBound(0, t.width, 65535));
	g.height = static_cast<uint16_t>(qBound(0, t.height, 65535));
	g.game = t.game;
	g.xbox = t.xbox;
	g.token = t.token.toStdString();
	return g;
}

PcSource::Target FromGc(const coplay::GameComputerTarget &g)
{
	QVariantMap m;
	m[QStringLiteral("kind")] = QString::fromStdString(g.kind);
	m[QStringLiteral("handle")] = QString::number(g.handle);
	m[QStringLiteral("title")] = QString::fromStdString(g.title);
	m[QStringLiteral("app")] = QString::fromStdString(g.app);
	m[QStringLiteral("pid")] = g.pid;
	m[QStringLiteral("width")] = g.width;
	m[QStringLiteral("height")] = g.height;
	m[QStringLiteral("game")] = g.game;
	m[QStringLiteral("xbox")] = g.xbox;
	m[QStringLiteral("token")] = QString::fromStdString(g.token);
	return PcSource::Target::FromMap(m);
}

/** The codec on the wire (the Welcome's) of a capture's. */
coplay::VideoCodec WireCodec(PcCapture::Config::Codec codec, bool hdr)
{
	switch(codec)
	{
		case PcCapture::Config::Codec::Hevc:
			return hdr ? coplay::VideoCodec::H265Hdr : coplay::VideoCodec::H265;
		case PcCapture::Config::Codec::Av1:
			return hdr ? coplay::VideoCodec::Av1Hdr : coplay::VideoCodec::Av1;
		default:
			return coplay::VideoCodec::H264;
	}
}

PcCapture::Config::Codec CaptureCodec(coplay::VideoCodec codec)
{
	switch(codec)
	{
		case coplay::VideoCodec::H265:
		case coplay::VideoCodec::H265Hdr:
			return PcCapture::Config::Codec::Hevc;
		case coplay::VideoCodec::Av1:
		case coplay::VideoCodec::Av1Hdr:
			return PcCapture::Config::Codec::Av1;
		default:
			return PcCapture::Config::Codec::H264;
	}
}

const char *CodecText(coplay::VideoCodec codec)
{
	switch(codec)
	{
		case coplay::VideoCodec::H265:
			return "HEVC";
		case coplay::VideoCodec::H265Hdr:
			return "HEVC in HDR10";
		case coplay::VideoCodec::Av1:
			return "AV1";
		case coplay::VideoCodec::Av1Hdr:
			return "AV1 in HDR10";
		default:
			return "H.264";
	}
}

/** What a game computer shares when the app leaves it the choice: like a console, its whole screen. */
PcSource::Target DefaultTarget(const QString &portal_token)
{
	const QList<PcSource::Target> all = PcSource::Targets();
	// Trying it out without a game (PSRPT_PC_SOURCE_TEST): the test picture comes first
	for(const PcSource::Target &t : all)
	{
		if(t.kind == QLatin1String("test"))
			return t;
	}
	for(const PcSource::Target &t : all)
	{
		// Steam Deck's Game Mode
		if(t.kind == QLatin1String("node"))
			return t;
	}
	for(const PcSource::Target &t : all)
	{
		if(t.kind == QLatin1String("screen"))
			return t;
	}
	for(const PcSource::Target &t : all)
	{
		// KDE without any screen (its TV unplugged): a screen of its own
		if(t.kind == QLatin1String("virtual"))
			return t;
	}
	for(const PcSource::Target &t : all)
	{
		if(t.kind == QLatin1String("portal"))
		{
			PcSource::Target p = t;
			p.token = portal_token;
			return p;
		}
	}
	return PcSource::Target();
}

/** A desktop's picture on Linux (its own screen sharing, or the system's), not Steam's Game Mode's. */
bool DesktopKind(const QString &kind)
{
	return kind == QLatin1String("portal") || kind == QLatin1String("screen") || kind == QLatin1String("window")
		|| kind == QLatin1String("virtual");
}

/** Whether two targets are of the same mode (Game Mode's picture, or the desktop's). */
bool SameMode(const QString &a, const QString &b)
{
	return a == b || (DesktopKind(a) && DesktopKind(b));
}

} // namespace

HostService::HostService(HostStore *store, QObject *parent) : QObject(parent), store(store)
{
	follow_timer.setInterval(1000);
	connect(&follow_timer, &QTimer::timeout, this, &HostService::FollowTick);
}

HostService::~HostService()
{
	Stop();
	RestoreDisplay(QStringLiteral("as it stops"));
}

uint32_t HostService::MediaFeatures() const
{
	return own_features | (display_possible ? coplay::kGcFeatureDisplayMatch : 0);
}

void HostService::RestoreDisplay(const QString &when)
{
	if(!display || !display->Changed())
		return;
	QString what;
	if(display->Restore(&what))
	{
		display_restore_said.clear();
		Log(QStringLiteral("Its screen %1: %2").arg(when, what));
		return;
	}
	// Tried again now and then (in Steam's Game Mode, until the desktop is back): said once each
	if(what == display_restore_said)
		return;
	display_restore_said = what;
	Log(QStringLiteral("Its screen could not be put back %1 (it tries again): %2").arg(when, what));
}

void HostService::SendHdrMeta(const PcSource::Target &target)
{
	if(!server)
		return;
	double peak = 0;
	if(!coplay::IsHdr(session_codec) || !PcSource::HdrScreen(target, &peak))
	{
		server->SetHdrMeta(nullptr);
		return;
	}
	// The screens HDR is captured from: a Mac's (Display P3), the test picture's as one; MaxCLL and
	// MaxFALL are not known while a game is played
	coplay::GcHdrMeta meta;
	meta.primary_x = { 34000, 13250, 7500 };
	meta.primary_y = { 16000, 34500, 3000 };
	meta.white_x = 15635;
	meta.white_y = 16450;
	meta.max_luminance = static_cast<uint32_t>((peak > 0 ? peak : 1000) * 10000);
	meta.min_luminance = 50; // 0.005 cd/m²
	server->SetHdrMeta(&meta);
}

void HostService::Log(const QString &line) const
{
	const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
	std::fprintf(stdout, "%s %s\n", qPrintable(stamp), line.toUtf8().constData());
	std::fflush(stdout);
}

bool HostService::Start(QString *error)
{
	settings = store->LoadSettings();
	info.id = settings.id;
	info.name = (settings.name.isEmpty() ? HostSystem::ComputerName() : settings.name).toStdString();
	info.kind = (settings.kind.isEmpty() ? HostSystem::DetectKind() : settings.kind).toStdString();
	info.system = HostSystem::SystemName().toStdString();
	info.version = PSRPT_VERSION;
	info.port = settings.port;
	// Its own download says that it can update itself, and a paired app may ask it to; one that came
	// with the app updates the app (UpdateTheApp)
	own_appimage = HostUpdater::OwnAppImage();
	info.updates = !own_appimage.isEmpty() || HostSystem::CameWithApp();
	// Its adapters that wake it from sleep: the paired apps keep them, to wake it when it sleeps
	wake_said = HostSystem::WakeMacs();
	for(const QString &mac : wake_said)
		info.wake.push_back(mac.toStdString());
	ReloadApps();

	// What its graphics card encodes and its screen captures besides H.264 SDR, and whether it has
	// a microphone for the players (docs/game-computer.md)
	{
		const PcSource::Encoders encoders = PcSource::HardwareEncoders();
		const bool hdr = PcSource::CanCaptureHdr() && (encoders.hevc_10bit || encoders.av1_10bit);
		own_features = (encoders.hevc.empty() ? 0 : coplay::kGcFeatureHevc) | (encoders.av1.empty() ? 0 : coplay::kGcFeatureAv1)
			| (hdr ? coplay::kGcFeatureHdr : 0) | (PcVirtualMic::Unsupported().isEmpty() ? coplay::kGcFeatureMic : 0);
		Log(QStringLiteral("Picture: H.264%1%2, HDR10 %3. Microphone for the players: %4")
			.arg(encoders.hevc.empty() ? QString() : QStringLiteral(", HEVC (%1)").arg(QString::fromStdString(encoders.hevc)))
			.arg(encoders.av1.empty() ? QString() : QStringLiteral(", AV1 (%1)").arg(QString::fromStdString(encoders.av1)))
			.arg(hdr ? QStringLiteral("where its screen shows HDR") : QStringLiteral("not here"))
			.arg(PcVirtualMic::Unsupported().isEmpty() ? QStringLiteral("yes") : PcVirtualMic::Unsupported()));
	}
	// A screen set to an app's picture by a run that ended without putting it back
	display = std::make_unique<HostDisplay::Matcher>(store->Dir() + QStringLiteral("/display-changed.json"));
	RestoreDisplay(QStringLiteral("after the last run"));

	coplay::GameComputerServerConfig config;
	config.port = settings.port;
	config.info = info;
	config.find_app = [this](const coplay::GameComputerId &id, coplay::GcPairedApp &out) {
		std::lock_guard<std::mutex> lock(apps_mutex);
		for(const HostStore::App &a : apps)
		{
			if(a.id == id)
			{
				out.id = a.id;
				out.name = a.name.toStdString();
				out.key = a.key;
				return true;
			}
		}
		return false;
	};
	const bool can_notify = HostSystem::CanNotify();
	config.open_pin = [this, can_notify](const std::string &app, bool &shown, uint32_t &seconds) {
		const HostStore::Pin pin = store->OpenPin(HostStore::kPinSeconds, nullptr);
		const qint64 now = QDateTime::currentSecsSinceEpoch();
		const QString name = QString::fromStdString(app);
		if(!pin.Valid(now))
		{
			// None for a while, after too many tries that went wrong: said once each time, and no card
			const qint64 left = pin.Wait(now);
			if(left <= 0 || now + left == pin_wait_told)
				return;
			pin_wait_told = now + left;
			const QString wait = QString::fromStdString(coplay::GcWaitText(static_cast<uint32_t>(left)));
			QMetaObject::invokeMethod(this, [this, name, wait]() {
				Log(QStringLiteral("\"%1\" asks to pair, after too many tries that went wrong: the next PIN opens in %2, or at once: controltogether-host pair")
					.arg(name, wait));
			}, Qt::QueuedConnection);
			return;
		}
		shown = can_notify;
		seconds = static_cast<uint32_t>(pin.expires - now);
		if(pin.pin == pin_told)
			return;
		pin_told = pin.pin;
		QMetaObject::invokeMethod(this, [this, name]() { ShowPin(name); }, Qt::QueuedConnection);
	};
	config.take_pin_try = [this](const coplay::Address &from, std::string &pin, bool &no_tries) {
		uint8_t bytes[16];
		const QString who = QString::fromStdString(coplay::AddressBytesToString(bytes, from.Bytes(bytes)));
		QString p;
		HostStore::Pin now_up;
		if(!store->TakePinTry(who, p, no_tries, &now_up))
			return false;
		if(now_up.tries <= 0)
			QMetaObject::invokeMethod(this, [this]() { QTimer::singleShot(3000, this, &HostService::PinUsedUp); }, Qt::QueuedConnection);
		pin = p.toStdString();
		return true;
	};
	config.pin_wait = [this]() {
		HostStore::Pin pin;
		store->LoadPin(pin);
		const qint64 now = QDateTime::currentSecsSinceEpoch();
		return pin.Valid(now) ? 0u : static_cast<uint32_t>(pin.Wait(now));
	};
	if(settings.pair_anywhere)
		config.may_pair = [](const coplay::Address &) { return true; };
	config.on_paired = [this](const coplay::GcPairedApp &app) {
		HostStore::App a;
		a.id = app.id;
		a.name = QString::fromStdString(app.name);
		a.key = app.key;
		a.paired = QDateTime::currentDateTimeUtc();
		store->AddApp(a);
		store->ClearPin();
		{
			std::lock_guard<std::mutex> lock(apps_mutex);
			apps.erase(std::remove_if(apps.begin(), apps.end(), [&](const HostStore::App &o) { return o.id == a.id; }), apps.end());
			apps.append(a);
		}
		QMetaObject::invokeMethod(this, [this, a]() {
			Log(QStringLiteral("Paired with \"%1\".").arg(a.name));
			apps_changed = store->AppsChanged();
			CheckPin();
		}, Qt::QueuedConnection);
	};
	config.list_targets = []() {
		std::vector<coplay::GameComputerTarget> list;
		for(const PcSource::Target &t : PcSource::Targets())
			list.push_back(ToGc(t));
		return list;
	};
	config.on_session_request = [this](const coplay::GcPairedApp &app, const coplay::GcHello &hello) {
		QMetaObject::invokeMethod(this, [this, app, hello]() { StartSession(app, hello); }, Qt::QueuedConnection);
	};
	config.on_pads = [this](const std::vector<coplay::PadState> &states) {
		std::lock_guard<std::mutex> lock(pads_mutex);
		// controltogether-host run --verbose: every player's buttons as they change, for finding faults
		if(verbose)
		{
			for(size_t i = 0; i < states.size() && i < logged_buttons.size(); i++)
			{
				if(states[i].buttons != logged_buttons[i])
				{
					logged_buttons[i] = states[i].buttons;
					Log(QStringLiteral("Player %1 presses %2").arg(i + 1).arg(QString::number(states[i].buttons, 16)));
				}
			}
		}
		if(!pads || states.empty())
			return;
		// As many controllers as the app sends (one for each player), each of the kind the player
		// holds where the app says it (from 1.0.0), else Xbox 360 controllers as before
		const int wanted = qBound(1, static_cast<int>(states.size()), VirtualPads::kMaxPads);
		std::vector<uint8_t> kinds = pad_kinds;
		kinds.resize(static_cast<size_t>(wanted), coplay::kGcPadXbox360);
		if(wanted != pad_count || kinds != plugged_for)
		{
			pads->SetKinds(kinds);
			plugged_for = kinds;
			pad_count = pads->Count();
			for(int i = pad_count; i < VirtualPads::kMaxPads; i++)
				server->ClearPadFeedback(static_cast<size_t>(i));
			// What each player got, and why a PlayStation controller became an Xbox one
			QString note;
			QStringList said;
			for(int i = 0; i < pad_count; i++)
			{
				const uint8_t got = pads->Kind(i);
				if(kinds[static_cast<size_t>(i)] != coplay::kGcPadXbox360 && got == coplay::kGcPadXbox360)
					note = pads->KindProblem();
				said << QStringLiteral("player %1 %2").arg(i + 1).arg(got == coplay::kGcPadDualSense ? QStringLiteral("DualSense")
					: got == coplay::kGcPadDualShock4 ? QStringLiteral("DualShock 4") : QStringLiteral("Xbox 360 controller"));
			}
			QMetaObject::invokeMethod(this, [this, note, said]() {
				Log(QStringLiteral("Controllers: %1").arg(said.join(QStringLiteral(", "))));
				if(!note.isEmpty() && note != pads_note)
					Log(QStringLiteral("Note: %1").arg(note));
				pads_note = note;
				if(server && server->InSession())
					server->SetStatus(Status());
			}, Qt::QueuedConnection);
		}
		for(int i = 0; i < pad_count; i++)
			pads->Set(i, states[static_cast<size_t>(i)]);
	};
	// Which controller each player holds (from 1.0.0): the next controllers' packet plugs them in
	config.on_pad_kinds = [this](const std::vector<uint8_t> &kinds) {
		std::lock_guard<std::mutex> lock(pads_mutex);
		pad_kinds = kinds;
	};
	// Sleep, restart, shut down; Steam's games, Big Picture: the app's host only (the session's app)
	config.on_power = [this](uint32_t request, uint8_t action) {
		QMetaObject::invokeMethod(this, [this, request, action]() { Power(request, action); }, Qt::QueuedConnection);
	};
	config.on_launch = [this](uint32_t request, uint8_t op, uint32_t appid) {
		QMetaObject::invokeMethod(this, [this, request, op, appid]() { Launch(request, op, appid); }, Qt::QueuedConnection);
	};
	config.on_keyframe_request = [this]() {
		std::lock_guard<std::mutex> lock(pads_mutex);
		if(capture)
			capture->RequestKeyframe();
	};
	// Remote desktop: the app's host itself (Control the game computer), or a guest it lets
	config.on_desktop = [this](const coplay::KeyMouseState &state, int wheel_y, int wheel_x, bool gone) {
		QMetaObject::invokeMethod(this, [this, state, wheel_y, wheel_x, gone] { Desktop(state, wheel_y, wheel_x, gone); }, Qt::QueuedConnection);
	};
	config.on_mode_switch = [this](uint8_t mode) {
		QMetaObject::invokeMethod(this, [this, mode]() { SwitchMode(mode); }, Qt::QueuedConnection);
	};
	// From 1.0.0: the app asks for another bit rate, as its loss and delay say (docs/game-computer.md,
	// "Wi-Fi"); the encoder takes it without a stream of key frames (PcCapture::SetBitrate)
	config.on_rate = [this](uint32_t kbps, uint16_t loss_permille) {
		{
			// Lower because much of the picture gets lost (the app's own threshold, 6 %): at once
			std::lock_guard<std::mutex> lock(pads_mutex);
			if(capture)
				capture->SetBitrate(static_cast<int>(kbps), loss_permille >= 60);
		}
		QMetaObject::invokeMethod(this, [this, kbps]() {
			// A picture started anew after a switch of modes starts at the rate of now
			session_hello.kbps = kbps;
			if(verbose)
				Log(QStringLiteral("\"%1\" asks for %2 kbit/s").arg(app_name).arg(kbps));
		}, Qt::QueuedConnection);
	};
	// The players' microphone, into "ControlTogether microphone"
	config.on_mic = [this](const uint8_t *data, size_t size) {
		std::lock_guard<std::mutex> lock(mic_mutex);
		if(mic)
			mic->PushOpus(data, size);
	};
	config.on_session_end = [this](const std::string &why) {
		const QString text = QString::fromStdString(why);
		QMetaObject::invokeMethod(this, [this, text]() { EndSession(text); }, Qt::QueuedConnection);
	};
	config.on_log = [this](const std::string &line) { Log(QString::fromStdString(line)); };
	const QString why_not = HostUpdater::WhyNot();
	const bool with_app = HostSystem::CameWithApp();
	config.on_update_request = [this, why_not, with_app](const coplay::GcPairedApp &app, std::string &text) {
		if(own_appimage.isEmpty() && with_app)
		{
			// The app here updates, and this with it
			const QString name = QString::fromStdString(app.name);
			QMetaObject::invokeMethod(this, [this, name]() {
				Log(QStringLiteral("\"%1\" asks for the newest version of the app").arg(name));
				UpdateTheApp();
			}, Qt::QueuedConnection);
			text = "The app there looks for its newest version now and puts it in place once nobody plays there; this game computer comes with it.";
			return coplay::GcUpdateAnswer::WillUpdate;
		}
		if(own_appimage.isEmpty())
		{
			text = why_not.toStdString();
			return coplay::GcUpdateAnswer::WithTheApp;
		}
		const QString name = QString::fromStdString(app.name);
		QMetaObject::invokeMethod(this, [this, name]() {
			if(!updater || updater->Working() || !updated_to.isEmpty())
				return;
			Log(QStringLiteral("\"%1\" asks for the newest version").arg(name));
			CheckUpdate(true);
		}, Qt::QueuedConnection);
		text = "It looks for the newest version now and puts it in place once nobody plays here.";
		return coplay::GcUpdateAnswer::WillUpdate;
	};
	server = std::make_unique<coplay::GameComputerServer>(config);
	std::string err;
	if(!server->Start(&err))
	{
		*error = QStringLiteral("Port %1 (UDP) is not free: %2. Another controltogether-host may run already.")
			.arg(settings.port).arg(QString::fromStdString(err));
		server.reset();
		return false;
	}
	store->WritePid();

	connect(&apps_timer, &QTimer::timeout, this, &HostService::ReloadApps);
	apps_timer.start(2000);
	connect(&game_timer, &QTimer::timeout, this, &HostService::CheckGame);
	// A screen that could not be put back yet (the desktop that was set is not there now)
	connect(&game_timer, &QTimer::timeout, this, [this]() {
		if(display && display->Changed() && server && !server->InSession())
			RestoreDisplay(QStringLiteral("later"));
	});
	game_timer.start(kGameCheckMs);
	// The adapters change (a cable plugged in, waking switched on): asked again each minute
	connect(&wake_timer, &QTimer::timeout, this, [this]() {
		// Not while an app plays: on Windows the question takes a second (PowerShell)
		if(server && server->InSession())
			return;
		const QStringList macs = HostSystem::WakeMacs();
		if(macs == wake_said || !server)
			return;
		wake_said = macs;
		std::vector<std::string> wake;
		for(const QString &mac : macs)
			wake.push_back(mac.toStdString());
		server->SetWake(wake);
		Log(macs.isEmpty() ? QStringLiteral("Waking from afar: no adapter wakes it now")
			: QStringLiteral("Waking from afar: %1").arg(macs.join(QStringLiteral(", "))));
	});
	wake_timer.start(60000);
	connect(&pin_timer, &QTimer::timeout, this, &HostService::CheckPin);
	pin_timer.start(1000);
	// What the encoder does, for the app's stats
	connect(&encoder_timer, &QTimer::timeout, this, [this]() {
		PcCapture::Stats st;
		{
			std::lock_guard<std::mutex> lock(pads_mutex);
			if(!capture)
				return;
			st = capture->GetStats();
		}
		if(server)
			server->SetEncoderStats(static_cast<uint32_t>(std::max(0, st.target_kbps)), static_cast<uint32_t>(std::max(0, st.encode_us)));
	});
	encoder_timer.start(1000);

	// What it was started from, to see when that is replaced
	start_program = HostSystem::OwnProgram();
	start_identity = HostSystem::FileIdentity(start_program);
	started = QDateTime::currentDateTimeUtc();
	connect(&restart_timer, &QTimer::timeout, this, &HostService::CheckRestart);
	restart_timer.start(kRestartCheckMs);
	// The app started for an update (Windows, a Mac): asked until it answers, for a minute at most
	app_update_timer.setInterval(2000);
	connect(&app_update_timer, &QTimer::timeout, this, [this]() {
		if(AskAppToUpdate(true))
		{
			app_update_timer.stop();
			Log(QStringLiteral("Update: the app is asked for its newest version"));
		}
		else if(++app_update_tries >= 30)
		{
			app_update_timer.stop();
			Log(QStringLiteral("Update: the app started for it did not answer; nothing was changed"));
		}
	});
	if(!own_appimage.isEmpty() || !HostUpdater::AppAppImage().isEmpty())
	{
		updater = std::make_unique<HostUpdater>();
		connect(updater.get(), &HostUpdater::finished, this, &HostService::UpdateFinished);
	}
	if(!own_appimage.isEmpty())
	{
		connect(&update_timer, &QTimer::timeout, this, [this]() {
			update_timer.setInterval(HostUpdater::kEveryHours * 3600 * 1000);
			CheckUpdate(false);
		});
		update_timer.start(kFirstUpdateCheckMs);
	}

	Log(QStringLiteral("controltogether-host %1: \"%2\" (%3, %4), UDP port %5, %6 paired app(s). Pair an app: controltogether-host pair")
		.arg(QStringLiteral(PSRPT_VERSION), QString::fromStdString(info.name), QString::fromStdString(info.kind),
			QString::fromStdString(info.system)).arg(server->Port()).arg(apps.size()));
	const QString unsupported = PcSource::Unsupported();
	if(!unsupported.isEmpty())
		Log(QStringLiteral("Note: %1").arg(unsupported));
	Log(own_appimage.isEmpty() ? QStringLiteral("Updates: %1").arg(HostUpdater::WhyNot())
		: settings.updates ? QStringLiteral("Updates: it looks for a newer version every %1 hours and updates itself when nobody plays (controltogether-host set updates off).").arg(HostUpdater::kEveryHours)
		: QStringLiteral("Updates: switched off (controltogether-host set updates on); controltogether-host update, or an app, still updates it."));
#ifdef __APPLE__
	Log(QStringLiteral("Note: no controllers for the players on a Mac (macOS lets programs add game controllers only with a permission Apple gives out itself): they watch."));
#else
	if(const QString problem = VirtualPads::Problem(); !problem.isEmpty())
		Log(QStringLiteral("Note: no controllers for the players: %1").arg(problem));
#endif
	return true;
}

void HostService::Stop()
{
	restart_timer.stop();
	update_timer.stop();
	updater.reset();
	StopCapture();
	if(server)
	{
		server->Stop();
		server.reset();
		store->ClearPid();
	}
	HostSystem::HidePin();
}

void HostService::ReloadApps()
{
	const QDateTime changed = store->AppsChanged();
	if(changed == apps_changed && !apps.isEmpty())
		return;
	apps_changed = changed;
	const QList<HostStore::App> now = store->LoadApps();
	QList<coplay::GameComputerId> gone;
	{
		std::lock_guard<std::mutex> lock(apps_mutex);
		for(const HostStore::App &a : apps)
		{
			if(std::none_of(now.begin(), now.end(), [&](const HostStore::App &n) { return n.id == a.id && n.key == a.key; }))
				gone.append(a.id);
		}
		apps = now;
	}
	// Removed with `controltogether-host apps remove`: one that plays now stops at once
	for(const coplay::GameComputerId &id : gone)
	{
		if(server)
			server->Unpaired(id);
	}
}

void HostService::StartSession(const coplay::GcPairedApp &app, const coplay::GcHello &hello)
{
	StopCapture();
	const int session = ++session_number;
	app_name = QString::fromStdString(hello.app_name.empty() ? app.name : hello.app_name);
	app_id = app.id;
	// The controllers only (controltogether-pad, an app whose host plays on the TV here): no picture
	if(coplay::GcPadsOnly(hello, Status().features))
	{
		StartPadsOnly(hello, session);
		return;
	}
	PcSource::Target target;
	// The system's question on the screen, chosen in the app before KDE's own screen sharing came (or
	// on another desktop): where this desktop shares without asking, its main screen instead. Nobody
	// is at a game computer's screen to answer.
	const bool asks_where_none_needed = hello.target.kind == "portal" && DefaultTarget(QString()).kind != QLatin1String("portal");
	if(hello.target.kind.empty() || asks_where_none_needed)
		target = DefaultTarget(settings.portal_token);
	else
	{
		const PcSource::Target chosen = FromGc(hello.target);
		target = chosen.Valid() ? PcSource::Find(chosen) : PcSource::Target();
		if(!target.Valid())
		{
			server->RejectSession(coplay::GcRejectReason::CannotShare,
				QStringLiteral("\"%1\" is not open on the game computer any more. Choose again what to share.")
					.arg(QString::fromStdString(hello.target.title)).toStdString());
			return;
		}
	}
	if(!target.Valid())
	{
		const QString why = PcSource::Unsupported();
		server->RejectSession(coplay::GcRejectReason::CannotShare,
			CannotShareText(why.isEmpty() ? QStringLiteral("The game computer has nothing to share.") : why));
		return;
	}
	if(target.kind == QLatin1String("virtual"))
	{
		// A screen of its own as large as the picture the app asks for (16:9): nothing to scale
		const int h = std::clamp(static_cast<int>(hello.height > 0 ? hello.height : settings.height), 360, 2160) & ~1;
		target.height = h;
		target.width = ((h * 16 / 9) + 8) & ~15;
	}
	Log(QStringLiteral("\"%1\" wants to play: sharing %2").arg(app_name, target.title));
	if(target.kind == QLatin1String("portal"))
	{
		QString not_yet;
		if(!PcPortal::DesktopReady(&not_yet))
		{
			Log(QStringLiteral("The desktop is still starting (%1): not asked yet").arg(not_yet));
			server->RejectSession(coplay::GcRejectReason::CannotShare,
				"The game computer's desktop is still starting. Try again in a moment.");
			return;
		}
		StartPortal(target, hello, session, false);
		return;
	}
	StartCapture(target, hello, session);
}

void HostService::StartPortal(const PcSource::Target &target, const coplay::GcHello &hello, int session, bool again)
{
	// Its screen is off (a TV switched off, none plugged in): nothing to share, and nobody could
	// choose on it. Said at once, instead of the app waiting for a choice that cannot come
	QString how;
	if(HostDisplay::ScreensNow(&how) == HostDisplay::Screens::Off)
	{
		Log(QStringLiteral("Its screen is off (%1): nothing to share, the app is told so").arg(how));
		server->RejectSession(coplay::GcRejectReason::CannotShare, HostDisplay::ScreenOffText(QString::fromStdString(info.name)).toStdString());
		return;
	}
	// Linux: the system's screen sharing asks on this computer's screen, or shares what it
	// shared last time without asking. The app shows meanwhile that somebody here has to choose.
	auto on_screen = [this]() {
		if(server)
			server->SetWaitingFor(coplay::kGcSwitchingWaitsForChoice);
	};
	if(target.token.isEmpty())
		on_screen();
	const bool asked = AskPortal(target.token, on_screen, [this, target, hello, session](const PcPortal::Stream &stream, const QString &error) {
			if(session != session_number)
			{
#ifndef _WIN32
				if(stream.fd >= 0)
					::close(stream.fd);
#endif
				return;
			}
			if(stream.fd < 0)
			{
				portal.reset();
				// Its screen is off (a TV switched off, none plugged in): nothing to share, and nobody can choose
				server->RejectSession(coplay::GcRejectReason::CannotShare, CannotShareText(error.isEmpty()
					? QStringLiteral("Nobody chose what to share on the game computer's screen.")
					: QStringLiteral("The game computer's screen sharing did not start: %1").arg(error)));
				return;
			}
			portal_fd = stream.fd;
			portal_node = stream.node;
			PcSource::Target shared = target;
			shared.token = stream.token;
			shared.width = stream.width;
			shared.height = stream.height;
			if(!stream.token.isEmpty() && stream.token != settings.portal_token)
			{
				settings.portal_token = stream.token;
				HostStore::Settings saved = store->LoadSettings();
				saved.portal_token = stream.token;
				store->SaveSettings(saved);
			}
			StartCapture(shared, hello, session);
		});
	if(!asked && again)
	{
		server->RejectSession(coplay::GcRejectReason::CannotShare,
			CannotShareText(QStringLiteral("The game computer's screen sharing does not start with its desktop's settings.")));
	}
	else if(!asked)
	{
		// Restarted, as it had another desktop's settings: asked once it is up again
		QTimer::singleShot(2000, this, [this, target, hello, session]() {
			if(session == session_number)
				StartPortal(target, hello, session, true);
		});
	}
}

bool HostService::AskPortal(const QString &token, std::function<void()> on_screen,
	std::function<void(const PcPortal::Stream &stream, const QString &error)> done)
{
	// Before asking: a question to a portal with Game Mode's settings fails and uses up the
	// token, so the next one asks on the screen again
	QString restarted;
	if(PcPortal::RestartIfStale(&restarted))
	{
		Log(restarted);
		return false;
	}
	const int question = ++portal_questions;
	portal_asking = question;
	portal = std::make_shared<PcPortal>();
	portal->Open(token, [this, question, done](const PcPortal::Stream &stream, const QString &error) {
		if(portal_asking == question)
			portal_asking = 0;
		done(stream, error);
	});
	if(!token.isEmpty() && on_screen)
	{
		// Shared again as before, it answers at once; still asking after a while, it asks on
		// the screen (the token was not taken)
		QTimer::singleShot(2500, this, [this, question, on_screen]() {
			if(portal_asking == question)
			{
				Log(QStringLiteral("The system's screen sharing asks on this computer's screen what to share"));
				on_screen();
			}
		});
	}
	return true;
}

void HostService::StartCapture(const PcSource::Target &target, const coplay::GcHello &hello, int session)
{
	if(session != session_number)
		return;
	// "Match its screen to this one": the app's picture height and frame rate, where it asks and
	// this computer can now (not in Steam's Game Mode)
	QString why_not;
	display_possible = HostDisplay::Matcher::Possible(&why_not);
	// (A screen of its own is made at the picture's size already)
	if((hello.features & coplay::kGcFeatureDisplayMatch) && display && target.kind != QLatin1String("virtual"))
	{
		QString what;
		if(!display_possible)
			Log(QStringLiteral("\"%1\" asks to set its screen to %2 lines at %3 fps: not here, %4").arg(app_name).arg(hello.height).arg(hello.fps).arg(why_not));
		else if(display->Match(target, hello.height, hello.fps, &what))
		{
			Log(QStringLiteral("Its screen is set to the picture for \"%1\": %2").arg(app_name, what));
			// The screen takes a moment to show the new mode; then the picture starts, of the
			// target as it is now (a screen's size changed)
			QTimer::singleShot(2000, this, [this, target, hello, session]() {
				if(session != session_number)
					return;
				const PcSource::Target now = PcSource::Find(target);
				OpenPicture(now.Valid() ? now : target, hello, session);
			});
			return;
		}
		else
			Log(QStringLiteral("Its screen stays as it is for \"%1\": %2").arg(app_name, what));
	}
	OpenPicture(target, hello, session);
}

void HostService::OpenPicture(const PcSource::Target &target, const coplay::GcHello &hello, int session)
{
	if(session != session_number)
		return;
	title = target.title;
	shared_target = target.ToMap();
	// The players' controllers; without the driver or uinput they watch
	int count = 0;
	std::unique_ptr<VirtualPads> new_pads = OpenPads(hello, target.kind == QLatin1String("device"), &count);

	std::string error;
	auto new_capture = NewCapture(target, hello, session, &error);
	if(!new_capture)
	{
		Log(QStringLiteral("The picture cannot be shared: %1").arg(QString::fromStdString(error)));
		server->RejectSession(coplay::GcRejectReason::CannotShare,
			CannotShareText(QStringLiteral("The game computer cannot share its picture: %1").arg(QString::fromStdString(error))));
		if(new_pads)
			new_pads->Close();
		StopCapture();
		return;
	}
	session_hello = hello;
	current_target = target;
	session_codec = WireCodec(new_capture->CodecInUse(), new_capture->Hdr());
	{
		std::lock_guard<std::mutex> lock(pads_mutex);
		capture = std::move(new_capture);
		pads = std::move(new_pads);
		pad_count = pads ? count : 0;
		pad_kinds.clear();
		plugged_for.assign(static_cast<size_t>(pad_count), coplay::kGcPadXbox360);
	}
	pads_note.clear();
	SendHdrMeta(target);
	// The player's microphone, where the app sends one: a microphone of this computer's while it plays
	{
		std::lock_guard<std::mutex> lock(mic_mutex);
		mic.reset();
		if((hello.features & coplay::kGcFeatureMic) && (own_features & coplay::kGcFeatureMic))
		{
			auto new_mic = std::make_unique<PcVirtualMic>();
			std::string mic_error;
			if(new_mic->Open(&mic_error))
				mic = std::move(new_mic);
			else
				Log(QStringLiteral("No microphone for the players: %1").arg(QString::fromStdString(mic_error)));
		}
	}
	coplay::AudioHeader audio;
	audio.valid = true;
	audio.channels = PcCapture::kAudioChannels;
	audio.bits = 16;
	audio.rate = PcCapture::kAudioRate;
	audio.frame_size = PcCapture::kAudioFrameSamples;
	CheckGame();
	if(!server->AcceptSession(Status(), audio, session_codec))
	{
		// The app gave up waiting meanwhile
		Log(QStringLiteral("\"%1\" no longer waits: the picture stops again").arg(app_name));
		StopCapture();
		return;
	}
	store->Seen(app_id);
	// Nobody may be at this computer: it stays awake while the app plays
	HostSystem::KeepAwake(true);
	if(info.kind == "steamdeck" && pad_count > 0)
		Log(QStringLiteral("Note: the Deck's own controls are the game's first controller, so the app's player 1 may be player 2 "
			"in the game. Steam can reorder the controllers (Quick Access menu, controller settings)."));
	Log(QStringLiteral("Playing with \"%1\": %2x%3 at %4 fps, %5 (%6), %7 controller(s)%8")
		.arg(app_name).arg(width).arg(height).arg(fps)
		.arg(QLatin1String(CodecText(session_codec)), QString::fromStdString(capture->Encoder())).arg(pad_count)
		.arg(mic ? QStringLiteral(", the player's microphone as \"ControlTogether microphone\"") : QString()));
}

std::unique_ptr<VirtualPads> HostService::OpenPads(const coplay::GcHello &hello, bool for_device, int *count)
{
	pads_problem.clear();
	*count = 0;
	if(hello.pads == 0 || for_device)
		return nullptr;
	auto new_pads = std::make_unique<VirtualPads>();
	std::string error;
	if(!new_pads->Open(&error))
	{
		pads_problem = QString::fromStdString(error);
#ifdef __APPLE__
		// The app's own words are for its host, who plays on the Mac itself; here nobody does
		pads_problem = QStringLiteral("A Mac lets programs add game controllers only with a permission Apple gives out itself. "
			"Somebody at the Mac can play with its own controller or keyboard.");
#endif
		Log(QStringLiteral("No controllers for the players: %1").arg(pads_problem));
		return nullptr;
	}
	new_pads->on_rumble = [this](int index, uint8_t left, uint8_t right) {
		if(server && index >= 0)
			server->SetRumble(static_cast<size_t>(index), left, right);
	};
	// What is plugged in for each player, and what the game sets on a DualSense or DualShock 4
	new_pads->on_feedback = [this](int index, const coplay::GcPadFeedback &feedback) {
		if(server && index >= 0)
			server->SetPadFeedback(static_cast<size_t>(index), feedback);
	};
	// An app that says which controller each player holds: plugged in as its first controllers'
	// packet says, not as Xbox controllers first and then again (from 1.0.0)
	const bool kinds_come = (hello.features & coplay::kGcFeaturePadPlayStation) && VirtualPads::PlayStationBuilt();
	*count = kinds_come ? 0 : qBound(1, static_cast<int>(hello.pads), VirtualPads::kMaxPads);
	new_pads->SetCount(*count);
	return new_pads;
}

void HostService::StartPadsOnly(const coplay::GcHello &hello, int session)
{
	if(session != session_number)
		return;
	// No picture, no sound, no screen sharing asked, its screen left as it is: the controllers alone
	pads_only = true;
	title.clear();
	shared_target.clear();
	current_target = PcSource::Target();
	width = height = fps = 0;
	int count = 0;
	std::unique_ptr<VirtualPads> new_pads = OpenPads(hello, false, &count);
	session_hello = hello;
	session_codec = coplay::VideoCodec::H264;
	{
		std::lock_guard<std::mutex> lock(pads_mutex);
		pads = std::move(new_pads);
		pad_count = pads ? count : 0;
		pad_kinds.clear();
		plugged_for.assign(static_cast<size_t>(pad_count), coplay::kGcPadXbox360);
	}
	pads_note.clear();
	CheckGame();
	// No sound follows: its header says none
	if(!server->AcceptSession(Status(), coplay::AudioHeader(), coplay::VideoCodec::H264))
	{
		Log(QStringLiteral("\"%1\" no longer waits").arg(app_name));
		StopCapture();
		return;
	}
	store->Seen(app_id);
	// Nobody may be at this computer: it stays awake while the app plays
	HostSystem::KeepAwake(true);
	if(info.kind == "steamdeck" && pad_count > 0)
		Log(QStringLiteral("Note: the Deck's own controls are the game's first controller, so the app's player 1 may be player 2 "
			"in the game. Steam can reorder the controllers (Quick Access menu, controller settings)."));
	Log(QStringLiteral("Playing with \"%1\": the controllers only (no picture or sound), %2 controller(s)")
		.arg(app_name).arg(pad_count));
}

std::string HostService::CannotShareText(const QString &text) const
{
	QString how;
	if(HostDisplay::ScreensNow(&how) != HostDisplay::Screens::Off)
		return text.toStdString();
	Log(QStringLiteral("Its screen is off (%1); the app is told so instead of: %2").arg(how, text));
	return HostDisplay::ScreenOffText(QString::fromStdString(info.name)).toStdString();
}

std::unique_ptr<PcCapture> HostService::NewCapture(const PcSource::Target &target, const coplay::GcHello &hello, int session,
	std::string *error, bool restart)
{
	const int wanted_height = hello.height > 0 ? hello.height : settings.height;
	PcSource::PictureSize(target, wanted_height, &width, &height);
	fps = hello.fps > 0 ? hello.fps : settings.fps;
	PcCapture::Config config;
	config.target = target;
	config.width = width;
	config.height = height;
	config.fps = fps;
	config.video_kbps = hello.kbps > 0 ? static_cast<int>(hello.kbps) : PcSource::BitrateFor(width, height, fps);
	config.portal_fd = portal_fd;
	// Its own stream: 0 named none, and PipeWire answered "no target node available"
	config.portal_node = portal_node;
	// The codec both can do (coplay::ChooseGcCodec), HDR10 where its screen shows HDR; after a switch
	// of modes the session's own (the app decodes that), in HDR only where the other mode's screen still is
	const bool hdr_screen = PcSource::HdrScreen(target);
	const coplay::VideoCodec codec = restart ? session_codec : coplay::ChooseGcCodec(hello.features, own_features, hdr_screen);
	config.codec = CaptureCodec(codec);
	config.hdr = coplay::IsHdr(codec) && hdr_screen;
	config.h264_fallback = !restart;
	PcCapture::Callbacks callbacks;
	callbacks.on_video = [this](const uint8_t *data, size_t size) {
		if(server)
			server->PushVideo(data, size);
	};
	callbacks.on_audio = [this](const uint8_t *data, size_t size) {
		if(server)
			server->PushAudio(data, size);
	};
	callbacks.on_error = [this, session](const std::string &why) {
		const QString text = QString::fromStdString(why);
		QMetaObject::invokeMethod(this, [this, text, session]() {
			if(session != session_number)
				return;
			// Game Mode closed, or the desktop's sharing ended by the system: the switch of a
			// mode, which the session lives through
			if(server && server->InSession() && ModeSwitched(text))
			{
				FollowMode(session, text);
				return;
			}
			// Game Mode has just started after a switch: gamescope runs, but does not offer its
			// picture yet. Asked again in a moment, within the switch's minute
			if(server && server->InSession() && current_target.kind == QLatin1String("node")
				&& text.contains(QLatin1String("no target node")) && follow_picture_ms
				&& QDateTime::currentMSecsSinceEpoch() - follow_picture_ms < 10000)
			{
				FollowMode(session, QStringLiteral("Game Mode's picture is not there yet"), true);
				return;
			}
			Log(QStringLiteral("Sharing stopped: %1").arg(text));
			if(server)
				server->EndSession(coplay::GcByeReason::SharingEnded, CannotShareText(QStringLiteral("Sharing stopped on the game computer: %1").arg(text)));
			StopCapture();
		}, Qt::QueuedConnection);
	};
	callbacks.on_log = [this](const std::string &line) { Log(QString::fromStdString(line)); };
	auto new_capture = std::make_unique<PcCapture>(config, callbacks);
	if(!new_capture->Start(error))
		return nullptr;
	return new_capture;
}

// ---------------------------------------------------------------- switching modes

bool HostService::ModeSwitched(const QString &why) const
{
#if defined(__linux__)
	// Game Mode closed (gamescope's node went), or the desktop's screen sharing ended by the
	// system, as its session closes for Game Mode
	if(why.contains(QLatin1String("Game Mode was closed")))
		return true;
	return DesktopKind(current_target.kind) && why.startsWith(QLatin1String("the system stopped the screen sharing"));
#else
	(void)why;
	return false;
#endif
}

void HostService::FollowMode(int session, const QString &why, bool again)
{
	Log(again ? QStringLiteral("%1: asked again in a moment").arg(why)
		: QStringLiteral("%1: the session stays, the picture follows the mode that comes").arg(why));
	// Only the picture stops: the session and the players' controllers stay
	std::unique_ptr<PcCapture> old;
	{
		std::lock_guard<std::mutex> lock(pads_mutex);
		old = std::move(capture);
	}
	if(old)
		old->Stop();
#ifndef _WIN32
	if(portal_fd >= 0)
	{
		::close(portal_fd);
		portal_fd = -1;
		portal_node = 0;
	}
#endif
	portal.reset();
	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	// Again: Game Mode's picture once more, a moment later, in the same minute
	follow_from = again ? QString() : current_target.kind;
	follow_session = session;
	if(!again)
		follow_started_ms = now;
	follow_retry_ms = again ? now + 1000 : 0;
	follow_picture_ms = 0;
	mode_switch_to = 0; // asked for by the app or not: following the mode that comes from here on
	follow_waits_for.clear();
	// What the app shows meanwhile: its switching screen, which way it goes
	title = QStringLiteral("Switching modes: the picture comes back in a moment");
	switching = again ? coplay::kGcSwitchingToGameMode
		: follow_from == QLatin1String("node") ? coplay::kGcSwitchingToDesktop
		: DesktopKind(follow_from) ? coplay::kGcSwitchingToGameMode : coplay::kGcSwitchingModes;
	if(server)
		server->SetStatus(Status());
	follow_timer.start();
}

void HostService::SwitchMode(uint8_t mode)
{
	// The app asks three times; once it is on its way, the rest is the same ask. While the desktop
	// waits for somebody to choose on its screen, back to Game Mode is the way out.
	const bool waits_for_choice = switching == coplay::kGcSwitchingWaitsForChoice;
	if(!server || !server->InSession() || mode_switch_to || (switching != coplay::kGcNotSwitching && !waits_for_choice))
		return;
	const uint8_t now_in = HostSystem::SwitchableMode();
	const QString to = mode == coplay::kGcModeDesktop ? QStringLiteral("Desktop Mode") : QStringLiteral("Game Mode");
	if(now_in == coplay::kGcModeNone || now_in == mode)
	{
		Log(QStringLiteral("\"%1\" asked for %2: %3").arg(app_name, to,
			now_in == mode ? QStringLiteral("it is in it already") : QStringLiteral("this computer cannot switch modes")));
		return;
	}
	const QList<QStringList> commands = HostSystem::ModeSwitchCommands(mode);
	Log(QStringLiteral("\"%1\" switches the game computer to %2").arg(app_name, to));
	// A screen set to the picture goes back while the desktop that set it is still there
	RestoreDisplay(QStringLiteral("before switching modes"));
	// The app shows its switching screen at once, while the mode it leaves closes; the picture
	// follows once it is gone (FollowMode)
	mode_switch_to = mode;
	mode_switch_ms = QDateTime::currentMSecsSinceEpoch();
	title_before_switch = title;
	switching_before_switch = switching;
	if(pads_only)
	{
		// The controllers only: no picture to follow and no switching screen; they stay plugged in,
		// and the status says the mode it is in once the switch has had its time
		const int session = session_number;
		RunModeSwitch(commands, session, {});
		QTimer::singleShot(20000, this, [this, session]() {
			if(session != session_number)
				return;
			mode_switch_to = 0;
			if(server && server->InSession())
				server->SetStatus(Status());
		});
		return;
	}
	if(follow_session == session_number)
	{
		// Following a switch already (its desktop asked on the screen): from here it follows this one
		portal.reset();
		follow_from = mode == coplay::kGcModeDesktop ? QStringLiteral("node") : QStringLiteral("portal");
		follow_started_ms = mode_switch_ms;
		follow_retry_ms = 0;
	}
	switching = mode == coplay::kGcModeDesktop ? coplay::kGcSwitchingToDesktop : coplay::kGcSwitchingToGameMode;
	title = QStringLiteral("Switching modes: the picture comes back in a moment");
	server->SetStatus(Status());
	const int session = session_number;
	RunModeSwitch(commands, session, {});
	// Nothing happened within half a minute (the command worked, the system did not switch):
	// the picture is still the old mode's, and the app says so no more
	QTimer::singleShot(30000, this, [this, session]() {
		if(session != session_number || !mode_switch_to || follow_session)
			return;
		Log(QStringLiteral("The game computer did not switch modes within 30 seconds"));
		mode_switch_to = 0;
		switching = switching_before_switch;
		title = title_before_switch;
		if(server && server->InSession())
			server->SetStatus(Status());
	});
}

void HostService::RunModeSwitch(QList<QStringList> commands, int session, QStringList failed)
{
	if(session != session_number || !mode_switch_to)
		return;
	if(commands.isEmpty())
	{
		Log(QStringLiteral("The game computer could not switch modes: %1").arg(failed.join(QStringLiteral("; "))));
		mode_switch_to = 0;
		switching = switching_before_switch;
		title = title_before_switch;
		if(server && server->InSession())
			server->SetStatus(Status());
		return;
	}
	const QStringList command = commands.takeFirst();
	auto *process = new QProcess(this);
	process->setProcessChannelMode(QProcess::MergedChannels);
	connect(process, &QProcess::finished, this, [this, process, command, commands, session, failed](int code, QProcess::ExitStatus status) {
		process->deleteLater();
		if(status == QProcess::NormalExit && code == 0)
			return; // the mode closes now; FollowMode() takes it from there
		QStringList now_failed = failed;
		const QString said = QString::fromLocal8Bit(process->readAll()).trimmed().section(QLatin1Char('\n'), -1);
		now_failed.append(QStringLiteral("%1 said %2").arg(command.join(QLatin1Char(' ')),
			said.isEmpty() ? QString::number(code) : said));
		RunModeSwitch(commands, session, now_failed);
	});
	connect(process, &QProcess::errorOccurred, this, [this, process, command, commands, session, failed](QProcess::ProcessError e) {
		if(e != QProcess::FailedToStart)
			return;
		process->deleteLater();
		QStringList now_failed = failed;
		now_failed.append(QStringLiteral("%1 did not start").arg(command.first()));
		RunModeSwitch(commands, session, now_failed);
	});
	process->start(command.first(), command.mid(1));
}

void HostService::FollowTick()
{
	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	if(follow_session != session_number || !server || !server->InSession())
	{
		follow_timer.stop();
		return;
	}
	// A minute for the other mode to come; while its desktop asks on the screen what to share,
	// time for somebody to walk over to it
	if(now - follow_started_ms > (switching == coplay::kGcSwitchingWaitsForChoice ? coplay::kGcChoiceWaitMs : 60000))
	{
		follow_timer.stop();
		portal.reset();
		Log(QStringLiteral("No picture after switching modes: the session ends"));
		server->EndSession(coplay::GcByeReason::SharingEnded, CannotShareText(switching == coplay::kGcSwitchingWaitsForChoice
			? QStringLiteral("Nobody chose on the game computer's screen what to share.")
			: QStringLiteral("The game computer changed modes and has no picture to share.")));
		StopCapture();
		return;
	}
	if(now < follow_retry_ms)
		return; // a pause before asking again
	PcSource::Target target = DefaultTarget(settings.portal_token);
	if(!target.Valid())
		return;
	// The mode it was in shuts down first, and may still be listed for a moment
	if(SameMode(target.kind, follow_from) && now - follow_started_ms < 15000)
		return;
	const int session = follow_session;
	if(target.kind != QLatin1String("portal"))
	{
		// Game Mode is there (also while the desktop's question was still open: it went with the desktop)
		portal.reset();
		follow_timer.stop();
		RestartPicture(target, session);
		return;
	}
	if(portal)
		return; // the desktop's screen sharing answers, or asks on the screen
	// The desktop: asked once it has started, else its screen sharing starts with Game Mode's
	// settings and shares nothing for the whole desktop session
	QString not_yet;
	if(!PcPortal::DesktopReady(&not_yet))
	{
		if(not_yet != follow_waits_for)
			Log(QStringLiteral("Waiting for the desktop to start (%1)").arg(not_yet));
		follow_waits_for = not_yet;
		return;
	}
	// The desktop is up now: KDE's own screen sharing may be there by now too, which asks nobody
	target = DefaultTarget(settings.portal_token);
	if(target.Valid() && target.kind != QLatin1String("portal"))
	{
		follow_timer.stop();
		RestartPicture(target, session);
		return;
	}
	// The timer goes on meanwhile, for the minute's limit and to try again.
	// Its screen sharing shares what was chosen before without asking; else it asks
	// on this computer's screen, which the player cannot do from afar
	auto on_screen = [this, session]() {
		if(session != session_number || !server)
			return;
		title = QStringLiteral("Someone at the game computer has to choose what to share, on its screen");
		switching = coplay::kGcSwitchingWaitsForChoice;
		server->SetStatus(Status());
	};
	if(settings.portal_token.isEmpty())
		on_screen();
	const bool asked = AskPortal(target.token, on_screen, [this, target, session](const PcPortal::Stream &stream, const QString &error) {
		if(session != session_number)
		{
#ifndef _WIN32
			if(stream.fd >= 0)
				::close(stream.fd);
#endif
			return;
		}
		if(stream.fd < 0)
		{
			portal.reset();
			if(error.isEmpty())
			{
				// Someone at the game computer said no to sharing: that is the answer
				follow_timer.stop();
				Log(QStringLiteral("Nobody chose what to share after switching modes: the session ends"));
				if(server)
					server->EndSession(coplay::GcByeReason::SharingEnded,
						"Nobody chose what to share on the game computer's screen.");
				StopCapture();
				return;
			}
			// Right after the switch the desktop is still starting and its screen sharing says no:
			// asked again in a moment, until the minute is up
			follow_retry_ms = QDateTime::currentMSecsSinceEpoch() + 3000;
			Log(QStringLiteral("The desktop's screen sharing did not start yet after switching modes (%1): trying again").arg(error));
			return;
		}
		follow_timer.stop();
		portal_fd = stream.fd;
		portal_node = stream.node;
		PcSource::Target shared = target;
		shared.token = stream.token;
		shared.width = stream.width;
		shared.height = stream.height;
		if(!stream.token.isEmpty() && stream.token != settings.portal_token)
		{
			settings.portal_token = stream.token;
			HostStore::Settings saved = store->LoadSettings();
			saved.portal_token = stream.token;
			store->SaveSettings(saved);
		}
		RestartPicture(shared, session);
	});
	if(!asked)
		follow_retry_ms = QDateTime::currentMSecsSinceEpoch() + 2000; // restarted: asked once it is up
}

void HostService::RestartPicture(const PcSource::Target &target, int session)
{
	if(session != session_number || !server || !server->InSession())
		return;
	std::string error;
	auto new_capture = NewCapture(target, session_hello, session, &error, true);
	if(!new_capture)
	{
		Log(QStringLiteral("The picture cannot be shared after switching modes: %1").arg(QString::fromStdString(error)));
		server->EndSession(coplay::GcByeReason::SharingEnded,
			CannotShareText(QStringLiteral("The game computer cannot share its picture after switching modes: %1").arg(QString::fromStdString(error))));
		StopCapture();
		return;
	}
	const bool hdr_now = new_capture->Hdr();
	{
		std::lock_guard<std::mutex> lock(pads_mutex);
		capture = std::move(new_capture);
	}
	// The same codec; SDR where the other mode's screen gives no HDR (the app's decoder takes both)
	if(coplay::IsHdr(session_codec) && !hdr_now)
		Log(QStringLiteral("The picture is SDR after switching modes"));
	SendHdrMeta(target);
	current_target = target;
	title = target.title;
	shared_target = target.ToMap();
	switching = coplay::kGcNotSwitching;
	mode_switch_to = 0;
	follow_picture_ms = QDateTime::currentMSecsSinceEpoch();
	CheckGame();
	server->SetStatus(Status());
	Log(QStringLiteral("The picture is back after switching modes: %1, %2x%3 at %4 fps")
		.arg(target.title).arg(width).arg(height).arg(fps));
}

void HostService::EndSession(const QString &why)
{
	if(capture || pads || portal || pads_only)
		Log(QStringLiteral("The session ended: %1").arg(why));
	StopCapture();
}

void HostService::StopCapture()
{
	follow_timer.stop();
	follow_session = 0;
	switching = coplay::kGcNotSwitching;
	mode_switch_to = 0;
	follow_picture_ms = 0;
	pads_only = false;
	std::unique_ptr<PcCapture> old_capture;
	std::unique_ptr<VirtualPads> old_pads;
	{
		std::lock_guard<std::mutex> lock(pads_mutex);
		old_capture = std::move(capture);
		old_pads = std::move(pads);
		pad_count = 0;
		pad_kinds.clear();
		plugged_for.clear();
	}
	pads_note.clear();
	// Outside the lock: stopping waits for the capture's threads, which send through the server
	if(old_capture)
		old_capture->Stop();
	if(old_pads)
		old_pads->Close();
	{
		std::lock_guard<std::mutex> lock(mic_mutex);
		mic.reset();
	}
	if(server)
		server->SetHdrMeta(nullptr);
	session_codec = coplay::VideoCodec::H264;
	RestoreDisplay(QStringLiteral("after the session"));
#ifndef _WIN32
	if(portal_fd >= 0)
	{
		::close(portal_fd);
		portal_fd = -1;
		portal_node = 0;
	}
#endif
	portal.reset();
	game.clear();
	StopWatchingSteamMenu();
	// Nothing a guest held stays held
	desktop_input.reset();
	if(server)
		server->SetGame(std::string());
	HostSystem::KeepAwake(false);
}

void HostService::WatchSteamMenu()
{
	if(steam_menu_watch)
		return;
	steam_menu_watch = HostSystem::WatchSteamMenu(this);
	if(!steam_menu_watch)
		return;
	QProcess *watch = steam_menu_watch;
	connect(watch, &QProcess::readyRead, this, [this, watch]() {
		bool now = steam_menu;
		while(watch->canReadLine())
		{
			const int said = HostSystem::SteamMenuLine(watch->readLine());
			if(said >= 0)
				now = said == 1;
		}
		if(now == steam_menu)
			return;
		steam_menu = now;
		if(verbose)
			Log(now ? QStringLiteral("Steam's own screens have the input") : QStringLiteral("A game has the input again"));
		if(server)
			server->SetStatus(Status());
	});
	// Game Mode closed (its display went), or xprop failed: nothing is known, nothing held
	connect(watch, &QProcess::finished, this, [this, watch]() {
		if(steam_menu_watch != watch)
			return;
		steam_menu_watch = nullptr;
		watch->deleteLater();
		if(steam_menu)
		{
			steam_menu = false;
			if(server)
				server->SetStatus(Status());
		}
	});
}

void HostService::StopWatchingSteamMenu()
{
	QProcess *watch = steam_menu_watch;
	steam_menu_watch = nullptr;
	steam_menu = false;
	if(watch)
	{
		watch->disconnect(this);
		watch->kill();
		watch->waitForFinished(1000);
		watch->deleteLater();
	}
}

void HostService::Desktop(const coplay::KeyMouseState &state, int wheel_y, int wheel_x, bool gone)
{
	if(gone)
	{
		if(desktop_input)
			desktop_input->ReleaseAll();
		return;
	}
	{
		std::lock_guard<std::mutex> lock(pads_mutex);
		if(!capture)
			return;
	}
	if(!desktop_input)
	{
		// What is shared: its place on the screen (Linux: the whole desktop)
		auto input = std::make_unique<PcInput>(current_target);
		std::string error;
		if(!input->Open(&error))
		{
			Log(QStringLiteral("Remote desktop cannot control this computer: %1").arg(QString::fromStdString(error)));
			return;
		}
		desktop_input = std::move(input);
		Log(QStringLiteral("Remote desktop: the app that plays here controls this computer (its host's own mouse and keyboard, or a guest's)"));
	}
	desktop_input->ApplyDesktop(state.x, state.y, wheel_y, wheel_x, state.buttons, state.keys);
}

void HostService::CheckGame()
{
	{
		std::lock_guard<std::mutex> lock(pads_mutex);
		if(!capture && !pads_only)
			return;
	}
	// Game Mode may have come or gone (a switch): Steam's own screens are watched where it runs
	WatchSteamMenu();
	// The program of a shared window, or the game started last on a whole screen (also with the
	// controllers only: nothing shared)
	const QString found = PcSource::DetectGame(PcSource::Target::FromMap(shared_target)).title;
	if(found == game)
		return;
	game = found;
	if(server)
	{
		server->SetGame(game.toStdString());
		server->SetStatus(Status());
	}
	if(!game.isEmpty())
		Log(QStringLiteral("Playing %1").arg(game));
}

coplay::GcStatus HostService::Status() const
{
	coplay::GcStatus s;
	s.width = static_cast<uint16_t>(qBound(0, width, 65535));
	s.height = static_cast<uint16_t>(qBound(0, height, 65535));
	s.fps = static_cast<uint8_t>(qBound(0, fps, 255));
	s.title = title.toStdString();
	s.game = game.toStdString();
	s.pads = static_cast<uint8_t>(pad_count);
	// With controllers (from 1.0.0): a note, why a player's PlayStation controller is an Xbox one here;
	// apps before it read pads_problem only without controllers
	s.pads_problem = (pads_problem.isEmpty() ? pads_note : pads_problem).toStdString();
	s.switching = switching;
	s.mode = HostSystem::SwitchableMode();
	s.steam_menu = steam_menu ? 1 : 0;
	// Its picture, screen and microphone (MediaFeatures), its controllers, power and Steam's games,
	// and sessions of the controllers only (from 1.0.0)
	s.features = MediaFeatures() | ControllerFeatures() | coplay::kGcFeaturePadsOnly;
	{
		// No microphone after all (PipeWire said no, or the controllers only): the app hides its button
		std::lock_guard<std::mutex> lock(mic_mutex);
		if(!mic && (capture || pads || pads_only))
			s.features &= ~static_cast<uint32_t>(coplay::kGcFeatureMic);
	}
	if(capture)
	{
		s.encoder = capture->Encoder();
		s.sound = capture->SoundSource();
	}
	return s;
}

uint32_t HostService::ControllerFeatures()
{
	// Sleep, restart, shut down, and Steam's games: on every system (each answer says what it cannot)
	uint32_t features = coplay::kGcFeaturePower | coplay::kGcFeatureLaunch;
	// A DualSense (Linux, uhid) or a DualShock 4 (Windows, ViGEmBus) for who holds one, its motion,
	// touchpad and what the game sets on it; a Mac has no controllers for the players at all
	if(VirtualPads::PlayStationBuilt())
		features |= coplay::kGcFeaturePadPlayStation | coplay::kGcFeaturePadMotion | coplay::kGcFeaturePadFeedback;
	return features;
}

void HostService::Power(uint32_t request, uint8_t action)
{
	if(!server || !server->InSession() || powering)
		return;
	const QString words = HostSystem::PowerWords(action);
	Log(QStringLiteral("\"%1\" asks this computer to %2").arg(app_name, words));
	QString why;
	if(!HostSystem::CanPower(action, &why))
	{
		Log(QStringLiteral("It cannot: %1").arg(why));
		server->AnswerPower(request, action, false, why.toStdString());
		return;
	}
	const std::string bye = action == coplay::kGcPowerSleep ? "The game computer goes to sleep."
		: action == coplay::kGcPowerRestart ? "The game computer restarts." : "The game computer shuts down.";
	// The answer and the session's end go out first: the network goes with the computer
	auto end_session = [this, request, action, bye]() {
		server->AnswerPower(request, action, true, std::string());
		server->EndSession(coplay::GcByeReason::Power, bye);
		// The players' controllers out, and the inhibitor that keeps it awake let go
		StopCapture();
	};
	if(!HostSystem::PowerEndsSessionFirst(action))
	{
		// A Mac's restart and shut down: macOS may ask on its screen first; the session ends once it said yes
		if(!HostSystem::Power(action, &why))
		{
			Log(QStringLiteral("It did not: %1").arg(why));
			server->AnswerPower(request, action, false, why.toStdString());
			return;
		}
		end_session();
		return;
	}
	powering = true;
	end_session();
	// A moment for the last words to leave
	QTimer::singleShot(800, this, [this, action]() {
		powering = false;
		QString failed;
		if(!HostSystem::Power(action, &failed))
			Log(QStringLiteral("This computer did not %1: %2").arg(HostSystem::PowerWords(action), failed));
	});
}

void HostService::Launch(uint32_t request, uint8_t op, uint32_t appid)
{
	if(!server || !server->InSession())
		return;
	if(op == coplay::kGcLaunchList)
	{
		QString problem;
		const std::vector<coplay::GcGame> games = HostSystem::SteamGames(&problem);
		Log(QStringLiteral("\"%1\" asks for Steam's games: %2").arg(app_name)
			.arg(games.empty() ? problem : QStringLiteral("%1 installed").arg(games.size())));
		server->SendGames(request, games, games.empty() ? problem.toStdString() : std::string());
		return;
	}
	const QString url = op == coplay::kGcLaunchBigPicture ? QStringLiteral("steam://open/bigpicture")
		: QStringLiteral("steam://rungameid/%1").arg(appid);
	QString why;
	const bool ok = HostSystem::OpenSteam(url, &why);
	Log(ok ? QStringLiteral("\"%1\" starts %2").arg(app_name, url)
		: QStringLiteral("\"%1\" asked for %2, which did not start: %3").arg(app_name, url, why));
	server->AnswerLaunch(request, op, ok, ok ? std::string() : why.toStdString());
}

void HostService::ShowPin(const QString &asking)
{
	HostStore::Pin pin;
	if(!store->LoadPin(pin) || !pin.Valid(QDateTime::currentSecsSinceEpoch()))
		return;
	const int left = static_cast<int>(pin.expires - QDateTime::currentSecsSinceEpoch());
	// The wrong tries before this are for who looks at the screen, too
	const int wrong = pin.taken.size() >= HostStore::kPinTries ? pin.taken.size() : 0;
	HostSystem::ShowPin(pin.pin, asking, left, wrong);
	pin_shown = pin.pin;
	Log(QStringLiteral("\"%1\" asks to pair: the PIN is on the screen (also: controltogether-host pair)").arg(asking));
	if(wrong)
		Log(QStringLiteral("Note: %1 wrong PINs were typed here lately. If that was not you, somebody keeps guessing.").arg(wrong));
}

void HostService::PinUsedUp()
{
	// Gone when the last try was the right one; with tries when `controltogether-host pair` opened the next
	HostStore::Pin pin;
	if(!store->LoadPin(pin) || pin.tries > 0)
		return;
	const qint64 wait = pin.Wait(QDateTime::currentSecsSinceEpoch());
	Log(QStringLiteral("The PIN had all its tries, %1 wrong ones in the last 24 hours. If that was not you, somebody keeps guessing. The next one opens in %2, or at once: controltogether-host pair")
		.arg(pin.taken.size()).arg(QString::fromStdString(coplay::GcWaitText(static_cast<uint32_t>(wait)))));
}

void HostService::CheckPin()
{
	if(pin_shown.isEmpty())
		return;
	HostStore::Pin pin;
	const bool up = store->LoadPin(pin) && pin.pin == pin_shown && pin.Valid(QDateTime::currentSecsSinceEpoch());
	if(!up)
	{
		HostSystem::HidePin();
		pin_shown.clear();
	}
}

bool HostService::Busy() const
{
	return (server && server->InSession()) || !pin_shown.isEmpty();
}

void HostService::CheckUpdate(bool asked)
{
	// Already in place: it starts anew as that version once nobody plays (CheckRestart)
	if(!updater || updater->Working() || !updated_to.isEmpty())
		return;
	// Switched off: only when an app asks (or controltogether-host update, which does it itself)
	if(!asked && !store->LoadSettings().updates)
		return;
	if(Busy())
	{
		// Once nobody plays (CheckRestart looks every minute)
		update_waits = true;
		return;
	}
	update_waits = false;
	updater->Check([this]() { return Busy(); });
}

void HostService::UpdateFinished(int result, const QString &version, const QString &text)
{
	Log(QStringLiteral("Update: %1").arg(text));
	// The app's AppImage (UpdateTheApp) is tried again as that, the own one as before
	if(result == HostUpdater::Busy && own_appimage.isEmpty())
		app_update_waits = true;
	else if(result == HostUpdater::Busy)
		update_waits = true;
	else if(result == HostUpdater::Updated)
	{
		updated_to = version;
		CheckRestart();
	}
}

bool HostService::AskAppToUpdate(bool quit_if_nothing)
{
	QLocalSocket socket;
	socket.connectToServer(AppUpdateSocketName());
	if(!socket.waitForConnected(500))
		return false;
	socket.write(quit_if_nothing ? "update quit\n" : "update\n");
	socket.flush();
	const bool answered = socket.waitForReadyRead(2000) && socket.readLine(16).trimmed() == "ok";
	socket.disconnectFromServer();
	return answered;
}

void HostService::UpdateTheApp()
{
	if(Busy())
	{
		// Once nobody plays (CheckRestart looks every minute)
		app_update_waits = true;
		return;
	}
	app_update_waits = false;
	// The app runs here: it updates itself, as with its own Update button, and this with it
	if(AskAppToUpdate(false))
	{
		Log(QStringLiteral("Update: the app here is asked for its newest version"));
		return;
	}
#if defined(_WIN32) || defined(__APPLE__)
	// Started in the tray for it, then asked; it ends again if there is nothing newer
	const QString app = QCoreApplication::applicationDirPath()
#if defined(_WIN32)
		+ QStringLiteral("/PSRemotePlayTogether.exe");
#else
		+ QStringLiteral("/PSRemotePlayTogether");
#endif
	if(app_update_timer.isActive())
		return;
	if(!QProcess::startDetached(app, { QStringLiteral("--tray") }, QFileInfo(app).absolutePath()))
	{
		Log(QStringLiteral("Update: the app (%1) could not be started for it").arg(app));
		return;
	}
	Log(QStringLiteral("Update: the app is started in the tray for it"));
	app_update_tries = 0;
	app_update_timer.start();
#else
	// Linux and SteamOS: no window is opened for it (in Game Mode one would come up over the
	// game); the app's AppImage itself is replaced, and this starts anew from it
	if(!updater || HostUpdater::AppAppImage().isEmpty())
	{
		Log(QStringLiteral("Update: the app's AppImage cannot be replaced from here; update the app there"));
		return;
	}
	if(updater->Working() || !updated_to.isEmpty())
		return;
	updater->CheckApp([this]() { return Busy(); });
#endif
}

void HostService::CheckRestart()
{
	if(app_update_waits && !Busy())
		UpdateTheApp();
#ifndef _WIN32
	if(update_waits && !Busy())
		CheckUpdate(true);
	if(Busy() || (updater && updater->Working()))
		return;
	QString why;
	const QString installed = HostSystem::InstalledProgram();
#ifndef __APPLE__
	// The service starts another program now (the app's update moved it to its new AppImage).
	// Not on a Mac: launchd keeps the definition it loaded until the next login
	if(!installed.isEmpty() && installed != start_program
		&& QFileInfo(installed).canonicalFilePath() != QFileInfo(start_program).canonicalFilePath()
		&& QFileInfo(installed).isExecutable())
		why = QStringLiteral("the service starts %1 now").arg(installed);
#endif
	// Its program was replaced by a newer one (its own update, or the app's)
	const QString now = HostSystem::FileIdentity(start_program);
	if(why.isEmpty() && !now.isEmpty() && now != start_identity)
		why = QStringLiteral("%1 was replaced by a newer one").arg(start_program);
	if(why.isEmpty())
		return;
	if(!HostSystem::StartedAsService() || installed.isEmpty())
	{
		// Started by hand: nothing would start it again
		if(!told_replaced)
			Log(QStringLiteral("Note: %1. Start controltogether-host again for the new version.").arg(why));
		told_replaced = true;
		return;
	}
	if(started.secsTo(QDateTime::currentDateTimeUtc()) < kRestartNotBeforeSecs)
		return;
	Log(QStringLiteral("Starting anew, nobody plays: %1.").arg(why));
	HostSystem::ReloadServiceDefinition();
	QCoreApplication::exit(HostSystem::kRestartCode);
#endif
}
