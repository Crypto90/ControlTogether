// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// A game computer as the session's console (docs/game-computer.md): controltogether-host on another
// computer shares its picture and sound, which go to this computer's screen and speakers and on
// to the guests exactly like a console's. Every player's controller goes back to it: the host's
// own as player 1, the guests' mixed into it or, with each their own controller, as players 2
// to 4. The session is a game on "this computer" (pc_source) whose capture is far away.
//
// From 1.0.0: every controller at the host's side is a player of its own once it is used (couch
// co-op), from the same players 2 to 4 as the guests'; the game computer plugs in what each player
// holds (a DualSense or DualShock 4 where it can), and what its game sets on them comes back to the
// controllers here (PadFeedback). The host alone may make it sleep, restart or shut down, and
// start Big Picture or a Steam game there.

#include "streamsession.h"
#include "gcdesktop.h"
#include "gcdecodeprobe.h"
#include "pcsource.h"
#include "voicechat.h"

#include <coplay/desktop.h>
#include <coplay/gamecomputer.h>
#include <coplay/host.h>
#include <controllermanager.h>
#include <coplay/video.h>

#include <chiaki/audio.h>
#include <chiaki/time.h>
#include <chiaki/ffmpegdecoder.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libavutil/mastering_display_metadata.h>
}

#include <QMetaObject>
#include <QNetworkInterface>

#include <algorithm>
#include <chrono>
#include <thread>

#ifndef PSRPT_VERSION
#define PSRPT_VERSION "dev"
#endif

namespace {

/**
 * With friends in the room, a game computer sends at most this much (kbit/s), as This computer's
 * Auto does for each friend (PcSource::BitrateFor): each gets a copy of the host's (issue #4).
 * Through a relay, at most what it asks for each guest. Alone, the host's own choice applies.
 */
constexpr uint32_t kGcGuestMaxKbps = 40000;

/** What this app does of the link's features (coplay::GcFeature, from 1.0.0). */
constexpr uint32_t kGcAppFeatures = coplay::kGcFeatureResume | coplay::kGcFeatureParity | coplay::kGcFeatureRate
	| coplay::kGcFeatureStats;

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

/** Whether FFmpeg here decodes AV1: in software (libdav1d), or on the graphics card the decoder uses. */
bool DecodesAv1(ChiakiFfmpegDecoder *decoder)
{
	if(avcodec_find_decoder_by_name("libdav1d"))
		return true;
	const AVCodec *native = avcodec_find_decoder_by_name("av1");
	if(!native || !decoder || !decoder->hw_device_ctx)
		return false;
	const AVHWDeviceType type = reinterpret_cast<AVHWDeviceContext *>(decoder->hw_device_ctx->data)->type;
	for(int i = 0;; i++)
	{
		const AVCodecHWConfig *config = avcodec_get_hw_config(native, i);
		if(!config)
			return false;
		if((config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) && config->device_type == type)
			return true;
	}
}

QString CodecWords(int codec)
{
	switch(static_cast<coplay::VideoCodec>(codec))
	{
		case coplay::VideoCodec::H265:
			return QStringLiteral("HEVC");
		case coplay::VideoCodec::H265Hdr:
			return QStringLiteral("HEVC in HDR10");
		case coplay::VideoCodec::Av1:
			return QStringLiteral("AV1");
		case coplay::VideoCodec::Av1Hdr:
			return QStringLiteral("AV1 in HDR10");
		default:
			return QStringLiteral("H.264");
	}
}

} // namespace

uint32_t StreamSession::GcFeatures()
{
	// The host's microphone: sent while its button is on, where the game computer has a microphone for it
	uint32_t f = coplay::kGcFeatureMic;
	if(gc_match_screen)
		f |= coplay::kGcFeatureDisplayMatch;
#if CHIAKI_LIB_ENABLE_PI_DECODER
	if(pi_decoder)
		return f; // H.264 alone
#endif
	if(!ffmpeg_decoder)
		return f;
	const bool hevc = avcodec_find_decoder(AV_CODEC_ID_HEVC) != nullptr;
	const bool av1 = DecodesAv1(ffmpeg_decoder);
	// Automatic asks for HEVC and AV1 only where they decode on the graphics card, as the stream's
	// decoder would: tried once with a tiny key frame (gcdecodeprobe.h). A card FFmpeg has a decoder
	// for may still refuse it when it starts, and decoding in software costs time and delay (an AMD
	// Radeon R9 M395X with d3d11va and HEVC). Where it refuses, the decoder takes that codec in software
	// from the start, without trying the card again at every key frame
	std::string hevc_why, av1_why;
	const bool hevc_card = hevc && GcDecodeProbe::InHardware(AV_CODEC_ID_HEVC, ffmpeg_decoder->hw_device_ctx, &hevc_why);
	const bool av1_card = av1 && ffmpeg_decoder->hw_device_ctx && GcDecodeProbe::InHardware(AV_CODEC_ID_AV1, ffmpeg_decoder->hw_device_ctx, &av1_why);
	if(ffmpeg_decoder->hw_device_ctx)
	{
		chiaki_ffmpeg_decoder_set_software(ffmpeg_decoder, CHIAKI_CODEC_H265, hevc && !hevc_card);
		chiaki_ffmpeg_decoder_set_software(ffmpeg_decoder, CHIAKI_CODEC_AV1, av1 && !av1_card && !avcodec_find_decoder_by_name("libdav1d"));
	}
	CHIAKI_LOGI(GetChiakiLog(), "Game computer: this computer's graphics card decodes HEVC: %s (%s); AV1: %s (%s)",
		hevc_card ? "yes" : "no", hevc_why.c_str(), av1_card ? "yes" : "no", av1_why.empty() ? "no card's decoder" : av1_why.c_str());
	uint32_t codecs = 0;
	switch(gc_codec_wish)
	{
		case 1: // H.264
			break;
		case 2: // Chosen in Settings: as chosen, also where it decodes in software
			codecs = hevc ? coplay::kGcFeatureHevc : 0;
			break;
		case 3:
			if(!av1)
				CHIAKI_LOGW(GetChiakiLog(), "Game computer: AV1 was chosen, but this computer does not decode it: %s", hevc ? "HEVC instead" : "H.264 instead");
			codecs = av1 ? coplay::kGcFeatureAv1 : hevc ? coplay::kGcFeatureHevc : 0;
			break;
		default: // Automatic: whatever both can on the card; HEVC comes first there. Else H.264
			codecs = (hevc_card ? coplay::kGcFeatureHevc : 0) | (av1_card ? coplay::kGcFeatureAv1 : 0);
			break;
	}
	// AV1 is for the host alone: friends' apps and browsers decode H.264 and HEVC, and get the
	// picture as it comes. With friends, HEVC instead
	if((codecs & coplay::kGcFeatureAv1) && IsCoPlayHosting())
	{
		codecs &= ~static_cast<uint32_t>(coplay::kGcFeatureAv1);
		if(gc_codec_wish == 0 ? hevc_card : hevc)
			codecs |= coplay::kGcFeatureHevc;
		CHIAKI_LOGI(GetChiakiLog(), "Game computer: no AV1 while friends can join (their apps decode H.264 and HEVC)");
	}
	f |= codecs;
	if(gc_hdr_wish && codecs)
		f |= coplay::kGcFeatureHdr;
	return f;
}

void StreamSession::GcStart()
{
	gc_cancel = false;
	gc_own_pad = std::make_unique<coplay::PadState>();
	gc_desktop_own = std::make_unique<coplay::KeyMouseState>();
	gc_desktop_placed = false;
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
	hello.features = kGcAppFeatures;
	// Its bit rate (Settings, Stream quality): Auto adapts to the network between a floor and a
	// ceiling for this picture, starting where This computer's Auto would; a chosen one stays as it is
	// (both lowered while friends are there: GcGuestLimit)
	const bool adaptive = pc_video_kbps <= 0;
	const int base = PcSource::BitrateFor(pc_width, pc_height, pc_fps);
	config.rate.adaptive = adaptive;
	config.rate.max_kbps = static_cast<uint32_t>(adaptive ? PcSource::AutoMaxBitrateFor(pc_width, pc_height, pc_fps)
		: std::clamp(pc_video_kbps, 2000, 100000));
	config.rate.start_kbps = adaptive ? static_cast<uint32_t>(base) : 0;
	config.rate.min_kbps = static_cast<uint32_t>(std::clamp(base / 4, 2000, 6000));
	const uint32_t start = adaptive ? static_cast<uint32_t>(base) : config.rate.max_kbps;
	hello.kbps = start;
	// A game computer before 1.0.0 keeps the rate it starts with, whoever joins: through a relay that
	// asks for less, at most that (a newer one gets the host's own while nobody is there)
	if(relay_max_kbps && start > relay_max_kbps)
	{
		hello.kbps = relay_max_kbps;
		CHIAKI_LOGI(GetChiakiLog(), "Game computer: starting at %u kbit/s instead of %u, the most the relay asks for each guest",
			static_cast<unsigned>(relay_max_kbps), static_cast<unsigned>(start));
	}
	sent_kbps = static_cast<int>(hello.kbps);
	CHIAKI_LOGI(GetChiakiLog(), adaptive ? "Game computer: %d fps, bit rate Auto from %u kbit/s, between %u and %u as the network allows"
		: "Game computer: %d fps, bit rate %u kbit/s (%u to %u)", static_cast<int>(hello.fps), static_cast<unsigned>(start),
		static_cast<unsigned>(config.rate.min_kbps), static_cast<unsigned>(config.rate.max_kbps));
	coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr;
	hello.pads = host && host->GetMixMode() == coplay::MixMode::EachOwn ? 4 : 1;
	// What this app can do with a game computer of 1.0.0 (each used only where it can too): plug
	// in what each player holds, with motion and touchpad, and send back what the game sets on it;
	// sleep, restart, shut down; Steam's Big Picture and games
	hello.features |= coplay::kGcFeaturePadPlayStation | coplay::kGcFeaturePadMotion | coplay::kGcFeaturePadFeedback
		| coplay::kGcFeaturePower | coplay::kGcFeatureLaunch;
	// The picture's codec and HDR it may choose, the microphone, its screen set to the picture
	if(!gc_pads_only)
		hello.features |= GcFeatures();
	else
	{
		// "I play on the TV" without friends: the controllers only, no picture and no sound (a game
		// computer before 1.0.0 starts its smallest picture, which is thrown away)
		coplay::GcAskPadsOnly(hello);
		config.rate.adaptive = false;
		config.rate.start_kbps = 0;
		config.rate.min_kbps = config.rate.max_kbps = hello.kbps;
		sent_kbps = static_cast<int>(hello.kbps);
		CHIAKI_LOGI(GetChiakiLog(), "Game computer: the controllers only (I play on the TV), no picture or sound asked for");
	}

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
				// The game computer's own words may already name it ("Steam Machine's screen is off: ...")
				PcFinish(CHIAKI_QUIT_REASON_STREAM_CONNECTION_UNKNOWN,
					why.startsWith(gc_name) ? why : tr("%1: %2").arg(gc_name, why));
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
	gc_reconnecting = false;
	gc_status_switching = client->Welcome().status.switching;
	if(gc_switching != client->Welcome().status.switching || gc_mode != client->Welcome().status.mode)
	{
		gc_switching = client->Welcome().status.switching;
		gc_mode = client->Welcome().status.mode;
		emit GameComputerSwitchingChanged();
	}
	GcSyncRoomModes();
	const coplay::GcWelcome &w = client->Welcome();
	// Remote desktop there (the host's own, the guests'): from 0.9.8 on. Control the game computer
	// as the host chose it for the mode it is in, else by that mode
	gc_takes_desktop = w.status.takes_desktop;
	GcDesktopFollowMode();
	CHIAKI_LOGI(GetChiakiLog(), "Game computer: %s shares %s, %ux%u at %u fps (%s), %u controller(s)",
		qPrintable(gc_name), w.status.title.c_str(), w.status.width, w.status.height, w.status.fps,
		w.status.encoder.c_str(), w.status.pads);
	const uint32_t both = client->SharedFeatures();
	CHIAKI_LOGI(GetChiakiLog(), "Game computer: %s", (both & kGcAppFeatures) == kGcAppFeatures
		? "comes back after a drop, parity, its own bit rate and stats (1.0.0)"
		: both ? "some of the newer link (an older game computer, or another build)"
		: "a game computer before 1.0.0: no coming back after a drop, a fixed bit rate, no stats");
	if(client->SharedFeatures() & coplay::kGcFeaturePadsOnly)
		CHIAKI_LOGI(GetChiakiLog(), "Game computer: %s plugs in the controllers only, no picture or sound comes", qPrintable(gc_name));
	else if(gc_pads_only)
		CHIAKI_LOGI(GetChiakiLog(), "Game computer: %s is older than 1.0.0 and sends its smallest picture, which is not shown",
			qPrintable(gc_name));
	// None with the controllers only: the size asked for stays
	if(w.status.width && w.status.height)
	{
		pc_width = w.status.width;
		pc_height = w.status.height;
	}
	if(w.status.fps)
		pc_fps = w.status.fps;
	pc_target[QStringLiteral("title")] = QString::fromStdString(w.status.title);
	// The codec it chose from what this app asked for: the decoder follows (it started with H.264)
	gc_codec = static_cast<int>(w.codec);
	gc_features = w.status.features;
	CHIAKI_LOGI(GetChiakiLog(), "Game computer: the picture comes in %s", qPrintable(CodecWords(gc_codec)));
	if(w.codec != coplay::VideoCodec::H264 && ffmpeg_decoder
		&& chiaki_ffmpeg_decoder_set_codec(ffmpeg_decoder, static_cast<ChiakiCodec>(gc_codec)) != CHIAKI_ERR_SUCCESS)
	{
		client->Stop();
		gc_client.reset();
		PcFinish(CHIAKI_QUIT_REASON_STREAM_CONNECTION_UNKNOWN,
			tr("This computer cannot decode %1, which %2 sends. Choose H.264 in the settings (Stream quality, Game computers), then try again.")
				.arg(CodecWords(gc_codec), gc_name));
		return;
	}
	emit GameComputerMediaChanged();

	// The guests' decoders get its picture's size, as for a game on this computer
	if(w.status.width && w.status.height)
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
	callbacks.on_reconnecting = [this](bool on) {
		QMetaObject::invokeMethod(this, [this, on]() { GcReconnecting(on); }, Qt::QueuedConnection);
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
	// HDR10's mastering and light levels, for frames that do not carry them (GcFrameHdr)
	callbacks.on_hdr_meta = [this](const coplay::GcHdrMeta &meta) {
		std::lock_guard<std::mutex> lock(gc_hdr_mutex);
		if(!gc_hdr_meta || *gc_hdr_meta != meta)
			gc_hdr_meta = std::make_shared<const coplay::GcHdrMeta>(meta);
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
	// What it can do (gc_features, from the Welcome): Power and Launch in the stream menu
	emit GameComputerSwitchingChanged();

	// Connected, as a console's session is: the stream shows, the guests may come
	ChiakiEvent connected = {};
	connected.type = CHIAKI_EVENT_CONNECTED;
	Event(&connected);
	PcPlugPads();
	GcOnStatus(w.status);
	// Control the game computer, and the guests' remote desktop there, are possible from now on
	emit CoPlayChanged();
	// Friends may be there already
	gc_guest_limit = 0;
	GcGuestLimit();
}

void StreamSession::GcReconnecting(bool on)
{
	if(!gc_client || on == gc_reconnecting)
		return;
	gc_reconnecting = on;
	if(on)
	{
		CHIAKI_LOGI(GetChiakiLog(), "Game computer: the link to %s dropped; coming back for up to a minute, the session and the room stay",
			qPrintable(gc_name));
		gc_switching = coplay::kGcSwitchingReconnecting;
		// Nothing rumbles on meanwhile; the game computer lets go of every button itself
		coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr;
		for(size_t i = 0; i < gc_rumble.size(); i++)
		{
			if(!gc_rumble[i])
				continue;
			gc_rumble[i] = 0;
			if(i == 0)
			{
				ChiakiEvent rumble = {};
				rumble.type = CHIAKI_EVENT_RUMBLE;
				Event(&rumble);
				if(host)
					host->SetRumble(0, 0);
			}
			else if(host)
			{
				std::lock_guard<std::mutex> lock(pc_players_mutex);
				for(const auto &e : pc_pad_of)
				{
					if(e.second == static_cast<int>(i) - 1)
						host->SetGuestRumble(e.first, 0, 0);
				}
			}
		}
	}
	else
	{
		CHIAKI_LOGI(GetChiakiLog(), "Game computer: back on %s after the drop", qPrintable(gc_name));
		gc_switching = gc_status_switching;
	}
	emit GameComputerSwitchingChanged();
	GcSyncRoomModes();
}

void StreamSession::GcGuestLimit()
{
	if(!gc_client)
		return;
	coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr;
	uint32_t limit = 0;
	if(host && !host->Guests().empty())
		limit = relay_max_kbps ? std::min(kGcGuestMaxKbps, relay_max_kbps) : kGcGuestMaxKbps;
	if(limit == gc_guest_limit)
		return;
	gc_guest_limit = limit;
	gc_client->SetMaxKbps(limit);
	if(!(gc_client->SharedFeatures() & coplay::kGcFeatureRate))
		return;
	if(limit)
		CHIAKI_LOGI(GetChiakiLog(), "Game computer: friends are there, at most %u kbit/s%s", static_cast<unsigned>(limit),
			relay_max_kbps && relay_max_kbps < kGcGuestMaxKbps ? " (the relay's limit for each guest)" : " for each friend");
	else
		CHIAKI_LOGI(GetChiakiLog(), "Game computer: nobody else there, its own bit rate again");
}

void StreamSession::GcUpdateLinkStats()
{
	if(!gc_client)
		return;
	const coplay::GcLinkStats s = gc_client->LinkStats();
	const double mbps = s.received_kbps / 1000.0;
	if(mbps != measured_bitrate)
	{
		measured_bitrate = mbps;
		emit MeasuredBitrateChanged();
	}
	// Lost on the way before repairs: what the Wi-Fi does, also where the parity made up for it
	const double loss = s.loss_permille / 1000.0;
	if(loss != average_packet_loss)
	{
		average_packet_loss = loss;
		emit AveragePacketLossChanged();
	}
	const int32_t lost = static_cast<int32_t>(std::min<uint64_t>(s.frames_dropped, INT32_MAX));
	if(lost != frames_lost)
	{
		frames_lost = lost;
		emit FramesLostChanged();
	}
	UpdateWeakConnection(s.loss_permille / 10.0, s.frames_dropped);
	const int rtt = static_cast<int>(s.rtt_ms);
	const int fps = static_cast<int>(s.fps);
	const int encoder_kbps = s.have_gc ? static_cast<int>(s.gc.target_kbps) : -1;
	const int encode_us = s.have_gc && s.gc.encode_us ? static_cast<int>(s.gc.encode_us) : -1;
	if(rtt != gc_link_rtt_ms || fps != gc_link_fps || encoder_kbps != gc_link_encoder_kbps || encode_us != gc_link_encode_us)
	{
		gc_link_rtt_ms = rtt;
		gc_link_fps = fps;
		gc_link_encoder_kbps = encoder_kbps;
		gc_link_encode_us = encode_us;
		emit LinkStatsChanged();
	}
	// What goes out, and whether the host may choose it while playing (the room panel: coplayBitrate)
	const bool rate_shared = gc_client->SharedFeatures() & coplay::kGcFeatureRate;
	if((s.target_kbps && static_cast<int>(s.target_kbps) != sent_kbps) || rate_shared != gc_rate_shared)
	{
		if(s.target_kbps)
			sent_kbps = static_cast<int>(s.target_kbps);
		gc_rate_shared = rate_shared;
		emit CoPlayBitrateChanged();
	}
	// The bit rate asked for, in the log when it moved a fifth since it was said last
	if(s.target_kbps && (!gc_link_logged_kbps || s.target_kbps * 5 >= gc_link_logged_kbps * 6 || s.target_kbps * 5 <= gc_link_logged_kbps * 4))
	{
		gc_link_logged_kbps = s.target_kbps;
		CHIAKI_LOGI(GetChiakiLog(), "Game computer: %u kbit/s now (%u arrive; %.1f %% lost before repairs, %u ms round trip, %u ms queued, %llu made from parity)",
			static_cast<unsigned>(s.target_kbps), static_cast<unsigned>(s.received_kbps), s.loss_permille / 10.0,
			static_cast<unsigned>(s.rtt_ms), static_cast<unsigned>(s.queue_delay_ms),
			static_cast<unsigned long long>(s.parity_recovered));
	}
}

void StreamSession::GcStop()
{
	GcCloseMic();
	{
		std::lock_guard<std::mutex> lock(gc_hdr_mutex);
		gc_hdr_meta.reset();
	}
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
	gc_reconnecting = false;
	gc_guest_limit = 0;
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
	// Kept for this mode only: switched off on its desktop, Game Mode still goes by its own
	const int choice = on ? GcDesktop::kOn : GcDesktop::kOff;
	if(gc_mode == coplay::kGcModeGame)
		gc_desktop_game_choice = choice;
	else
		gc_desktop_choice = choice;
	emit GameComputerDesktopRemembered(gc_id, gc_mode, choice);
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
		// By the mode again next time (said once more there, until it is updated)
		if(gc_mode == coplay::kGcModeGame)
			gc_desktop_game_choice = GcDesktop::kAutomatic;
		else
			gc_desktop_choice = GcDesktop::kAutomatic;
		emit GameComputerDesktopRemembered(gc_id, gc_mode, GcDesktop::kAutomatic);
	}
	emit CoPlayChanged();
}

void StreamSession::GcDesktopFollowMode()
{
	if(!gc_remote)
		return;
	const GcDesktop::Choice choice = GcDesktop::ForMode(gc_mode, static_cast<GcDesktop::Choice>(gc_desktop_choice),
		static_cast<GcDesktop::Choice>(gc_desktop_game_choice));
	const bool on = GcDesktop::On(gc_mode, static_cast<GcDesktop::Choice>(gc_desktop_choice),
		static_cast<GcDesktop::Choice>(gc_desktop_game_choice));
	// Nothing held there goes over into the other mode
	if(gc_desktop_on)
		GcDesktopLetGo();
	if(on && gc_client && !gc_takes_desktop)
	{
		// A game computer before 0.9.8: said where the host chose it, quietly off where only the mode would have it on
		if(choice == GcDesktop::kOn)
		{
			gc_desktop_on = true;
			GcDesktopTooOld();
		}
		else if(gc_desktop_on)
		{
			gc_desktop_on = false;
			emit CoPlayChanged();
		}
		return;
	}
	if(on == gc_desktop_on)
		return;
	gc_desktop_on = on;
	CHIAKI_LOGI(GetChiakiLog(), "Game computer: %s, Control the game computer is %s%s", gc_mode == coplay::kGcModeGame ? "Game Mode"
		: gc_mode == coplay::kGcModeDesktop ? "Desktop Mode" : "no modes", on ? "on" : "off",
		choice == GcDesktop::kAutomatic ? " (by the mode)" : " (as you chose it there)");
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
	// What it can do: its microphone may go (or come); its screen may not be set in Game Mode
	if(status.features != gc_features)
	{
		gc_features = status.features;
		if(!gc_client->TakesMic() && !muted)
		{
			GcCloseMic();
			muted = true;
			emit MutedChanged();
		}
		emit GameComputerMediaChanged();
		// Power and Launch in the stream menu
		emit GameComputerSwitchingChanged();
	}
	if(gc_match_screen && !gc_display_noted && status.features && !(status.features & coplay::kGcFeatureDisplayMatch))
	{
		gc_display_noted = true;
		emit CoPlayNotice(status.mode == coplay::kGcModeGame
			? tr("%1 keeps its screen as it is: in Steam's Game Mode, Steam sets it (Settings, Display there).").arg(gc_name)
			: tr("%1 keeps its screen as it is: it cannot set its mode here. Its log says why.").arg(gc_name));
	}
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
	// While it comes back after a drop, its screen stays; what the status says counts once it is back
	gc_status_switching = status.switching;
	const int switching = gc_reconnecting ? static_cast<int>(coplay::kGcSwitchingReconnecting) : static_cast<int>(status.switching);
	if(switching != gc_switching || status.mode != gc_mode)
	{
		if(switching != gc_switching && !gc_reconnecting)
			CHIAKI_LOGI(GetChiakiLog(), status.switching ? "Game computer: switching modes (%d), the session stays"
				: "Game computer: the picture is back after switching modes", status.switching);
		const bool mode_changed = status.mode != gc_mode;
		gc_switching = switching;
		gc_mode = status.mode;
		emit GameComputerSwitchingChanged();
		GcSyncRoomModes();
		// Control the game computer follows the mode: the host's choice for it, else on but in Game Mode
		if(mode_changed)
			GcDesktopFollowMode();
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
	// With controllers (from 1.0.0): a player's PlayStation controller became an Xbox controller there
	// (Linux without uhid allowed yet, an older driver on Windows). Said once, short; the whole reason
	// is in the log here and there
	const QString kinds_note = status.pads > 0 ? QString::fromStdString(status.pads_problem) : QString();
	if(kinds_note != gc_kinds_note)
	{
		gc_kinds_note = kinds_note;
		if(!kinds_note.isEmpty())
		{
			CHIAKI_LOGW(GetChiakiLog(), "Game computer: a PlayStation controller became an Xbox controller there: %s", qPrintable(kinds_note));
			if(!gc_kinds_said)
			{
				gc_kinds_said = true;
				emit CoPlayNotice(tr("%1 plays your PlayStation controller as an Xbox controller. \"Set up controllers\" there once changes that.").arg(gc_name));
			}
		}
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

// ------------------------------------------------------------------ its picture and the host's microphone

bool StreamSession::GetGameComputerTakesMic() const
{
	return gc_client && gc_client->TakesMic();
}

QString StreamSession::GetGameComputerPicture() const
{
	return gc_client ? CodecWords(gc_codec) : QString();
}

bool StreamSession::GcToggleMic()
{
	if(!gc_client || !gc_client->TakesMic())
		return false;
	if(!muted)
	{
		// Off: the microphone closes, nothing more goes there
		GcCloseMic();
		muted = true;
		CHIAKI_LOGI(GetChiakiLog(), "Game computer: your microphone is off");
		return true;
	}
	// On: recorded as the voice chat records (quiet stretches left out), Opus to the game computer,
	// which plays it into "ControlTogether microphone" there
	auto mic = std::make_unique<VoiceChat>(GetChiakiLog());
	std::shared_ptr<coplay::GameComputerClient> client = gc_client;
	mic->SetSendCallback([client](const uint8_t *data, size_t size) { client->SendMic(data, size); });
	const uint64_t request = ++gc_mic_request;
	QString error;
	const QString device = audio_in_device_name == QLatin1String("Auto") ? QString() : audio_in_device_name;
	// Opens on the sound device thread: it may wait for the system's question (macOS asks once)
	const bool opening = mic->OpenMicrophone(device, this, [this, request](bool ok, const QString &why) {
		if(request != gc_mic_request || ok)
			return;
		CHIAKI_LOGE(GetChiakiLog(), "Game computer: your microphone could not be opened: %s", qPrintable(why));
		emit CoPlayNotice(tr("Your microphone could not be opened (%1).").arg(why));
		GcCloseMic();
		muted = true;
		emit MutedChanged();
	}, &error);
	if(!opening)
	{
		CHIAKI_LOGE(GetChiakiLog(), "Game computer: your microphone could not be opened: %s", qPrintable(error));
		emit CoPlayNotice(tr("Your microphone could not be opened (%1).").arg(error));
		return false;
	}
	mic->SetMuted(false);
	gc_mic = std::move(mic);
	muted = false;
	CHIAKI_LOGI(GetChiakiLog(), "Game computer: your microphone goes to %s", qPrintable(gc_name));
	return true;
}

void StreamSession::GcCloseMic()
{
	gc_mic_request++;
	if(gc_mic)
	{
		gc_mic->CloseMicrophone();
		gc_mic.reset();
	}
}

void StreamSession::GcFrameHdr(AVFrame *frame)
{
	if(!gc_remote || !frame || frame->color_trc != AVCOL_TRC_SMPTE2084)
		return;
	std::shared_ptr<const coplay::GcHdrMeta> meta;
	{
		std::lock_guard<std::mutex> lock(gc_hdr_mutex);
		meta = gc_hdr_meta;
	}
	if(!meta)
		return;
	// The encoder may have put them into the picture itself (SEI): those stay
	if(!av_frame_get_side_data(frame, AV_FRAME_DATA_MASTERING_DISPLAY_METADATA) && meta->max_luminance)
	{
		if(AVMasteringDisplayMetadata *m = av_mastering_display_metadata_create_side_data(frame))
		{
			for(int i = 0; i < 3; i++)
			{
				m->display_primaries[i][0] = av_make_q(meta->primary_x[static_cast<size_t>(i)], 50000);
				m->display_primaries[i][1] = av_make_q(meta->primary_y[static_cast<size_t>(i)], 50000);
			}
			m->white_point[0] = av_make_q(meta->white_x, 50000);
			m->white_point[1] = av_make_q(meta->white_y, 50000);
			m->max_luminance = av_make_q(static_cast<int>(meta->max_luminance), 10000);
			m->min_luminance = av_make_q(static_cast<int>(meta->min_luminance), 10000);
			m->has_primaries = 1;
			m->has_luminance = 1;
		}
	}
	if((meta->max_cll || meta->max_fall) && !av_frame_get_side_data(frame, AV_FRAME_DATA_CONTENT_LIGHT_LEVEL))
	{
		if(AVContentLightMetadata *c = av_content_light_metadata_create_side_data(frame))
		{
			c->MaxCLL = meta->max_cll;
			c->MaxFALL = meta->max_fall;
		}
	}
}
