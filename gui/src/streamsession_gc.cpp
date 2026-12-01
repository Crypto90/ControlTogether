// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// A game computer as the session's console (docs/game-computer.md): controltogether-host on another
// computer shares its picture and sound, which go to this computer's screen and speakers and on
// to the guests exactly like a console's. Every player's controller goes back to it: the host's
// own as player 1, the guests' mixed into it or, with each their own controller, as players 2
// to 4. The session is a game on "this computer" (pc_source) whose capture is far away.

#include "streamsession.h"
#include "pcsource.h"
#include "voicechat.h"

#include <coplay/gamecomputer.h>
#include <coplay/host.h>
#include <coplay/video.h>

#include <chiaki/audio.h>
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
	uint32_t codecs = 0;
	switch(gc_codec_wish)
	{
		case 1: // H.264
			break;
		case 2:
			codecs = hevc ? coplay::kGcFeatureHevc : 0;
			break;
		case 3:
			if(!av1)
				CHIAKI_LOGW(GetChiakiLog(), "Game computer: AV1 was chosen, but this computer does not decode it: %s", hevc ? "HEVC instead" : "H.264 instead");
			codecs = av1 ? coplay::kGcFeatureAv1 : hevc ? coplay::kGcFeatureHevc : 0;
			break;
		default: // Automatic: whatever both can; HEVC comes first there
			codecs = (hevc ? coplay::kGcFeatureHevc : 0) | (av1 ? coplay::kGcFeatureAv1 : 0);
			break;
	}
	// AV1 is for the host alone: friends' apps and browsers decode H.264 and HEVC, and get the
	// picture as it comes. With friends, HEVC instead
	if((codecs & coplay::kGcFeatureAv1) && IsCoPlayHosting())
	{
		codecs &= ~static_cast<uint32_t>(coplay::kGcFeatureAv1);
		if(hevc)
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
	// The picture's codec and HDR it may choose, the microphone, its screen set to the picture
	hello.features |= GcFeatures();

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
			tr("This computer cannot decode %1, which %2 sends. Choose H.264 in the settings (Game computer), then try again.")
				.arg(CodecWords(gc_codec), gc_name));
		return;
	}
	emit GameComputerMediaChanged();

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
	// HDR10's mastering and light levels, for frames that do not carry them (GcFrameHdr)
	callbacks.on_hdr_meta = [this](const coplay::GcHdrMeta &meta) {
		std::lock_guard<std::mutex> lock(gc_hdr_mutex);
		if(!gc_hdr_meta || *gc_hdr_meta != meta)
			gc_hdr_meta = std::make_shared<const coplay::GcHdrMeta>(meta);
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
