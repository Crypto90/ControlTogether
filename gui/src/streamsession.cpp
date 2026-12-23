// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <streamsession.h>
#include "clippieces.h"
#include <coplay/socket.h>
#include "audiodevices.h"
#include "gcdesktop.h"
#include "voicechat.h"
#include "supporterlinks.h"
#include "liveskins.h"
#include <settings.h>
#include <controllermanager.h>
#include <livestream.h>
#include <pcsource.h>
#include <pcinput.h>
#include <virtualpads.h>
#include <keymouse.h>

#include <coplay/desktop.h>
#include <coplay/gamecomputer.h>

#include <chiaki/base64.h>
#include <chiaki/streamconnection.h>
#include <chiaki/remote/holepunch.h>
#include <chiaki/session.h>
#include <chiaki/time.h>
#include "../../lib/src/utils.h"

#include <QFile>
#include <QKeyEvent>
#include <QMutexLocker>
#include <QScopeGuard>
#include <QtMath>
#include <atomic>

#include <algorithm>

#include <cstring>

#define SETSU_UPDATE_INTERVAL_MS 4
#define STEAMDECK_UPDATE_INTERVAL_MS 4
#define STEAMDECK_HAPTIC_INTERVAL_MS 10 // check every interval
#define STEAMDECK_HAPTIC_CONNECT_DELAY_MS 1100
#define NEW_DPAD_TOUCH_INTERVAL_MS 500
// Keys and the mouse count as a controller this long after they last played (web/js/pad.js PLAYED_MS)
static constexpr int kKeyboardPlayedMs = 30000;
#define DPAD_TOUCH_UPDATE_INTERVAL_MS 10
#define STEAMDECK_HAPTIC_PACKETS_PER_ANALYSIS 4 // send packets every interval * packets per analysis
#define RUMBLE_HAPTICS_PACKETS_PER_RUMBLE 3
#define STEAMDECK_HAPTIC_SAMPLING_RATE 3000
// DualShock4 touchpad is 1920 x 942
#define PS4_TOUCHPAD_MAX_X 1920.0f
#define PS4_TOUCHPAD_MAX_Y 942.0f
// DualSense touchpad is 1919 x 1079
#define PS5_TOUCHPAD_MAX_X 1919.0f
#define PS5_TOUCHPAD_MAX_Y 1079.0f
#define SESSION_RETRY_SECONDS 20
/**
 * The pause before a first connection that failed is tried again. A console that
 * refuses (in use, not ready yet after waking up) answers within milliseconds, so
 * without a real pause it gets asked a hundred times a second.
 */
#define SESSION_RETRY_PAUSE_MS 1000
// A console that is connected but sent no picture for this long counts as lost
#define VIDEO_STALL_MS 8000
#define HAPTIC_RUMBLE_MIN_STRENGTH 100

#define MICROPHONE_SAMPLES 480
#ifdef Q_OS_LINUX
#define DUALSENSE_AUDIO_DEVICE_NEEDLE "DualSense"
#else
#define DUALSENSE_AUDIO_DEVICE_NEEDLE "Wireless Controller"
#endif
#if CHIAKI_GUI_ENABLE_SPEEX
#define ECHO_QUEUE_MAX 40
#endif

#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
class SdeckHapticsWorker : public QObject
{
	public:
		SdeckHapticsWorker(SDeck *sdeck, QMutex *sdeck_mutex, ChiakiLog *log)
			: sdeck(sdeck), sdeck_mutex(sdeck_mutex), log(log)
		{
		}

		~SdeckHapticsWorker() override
		{
			Stop();
		}

		bool Start()
		{
			if(running || !sdeck || !sdeck_mutex)
				return false;

			const int num_channels = 2; // Left and right haptics
			const uint32_t samples_per_packet = 120 * sizeof(uint8_t) / (2.0 * sizeof(int16_t));
			sdeck_queue_segment = samples_per_packet * STEAMDECK_HAPTIC_PACKETS_PER_ANALYSIS;
			{
				QMutexLocker locker(sdeck_mutex);
				if(sdeck_haptic_init(sdeck, sdeck_queue_segment) < 0)
				{
					CHIAKI_LOGE(log, "Steam Deck Haptics Audio could not be connected :(");
					sdeck_haptic_fini(sdeck);
					return false;
				}
			}

			sdeck_haptics_senderl = static_cast<int16_t *>(calloc(sdeck_queue_segment, sizeof(int16_t)));
			if(!sdeck_haptics_senderl)
			{
				CHIAKI_LOGE(log, "Steam Deck Haptics senderl buf could not be allocated :(");
				sdeck_haptic_fini(sdeck);
				return false;
			}
			sdeck_haptics_senderr = static_cast<int16_t *>(calloc(sdeck_queue_segment, sizeof(int16_t)));
			if(!sdeck_haptics_senderr)
			{
				CHIAKI_LOGE(log, "Steam Deck Haptics senderr buf could not be allocated :(");
				sdeck_haptic_fini(sdeck);
				free(sdeck_haptics_senderl);
				sdeck_haptics_senderl = nullptr;
				return false;
			}

			CHIAKI_LOGI(log,
			            "Steam Deck Haptics Audio opened with %d channels @ %d Hz with %u samples per audio analysis.",
			            num_channels,
			            STEAMDECK_HAPTIC_SAMPLING_RATE,
			            sdeck_queue_segment);
			sdeck_hapticl.reserve(20);
			sdeck_hapticr.reserve(20);
			sdeck_last_haptic = chiaki_time_now_monotonic_ms();
			running = true;

			timer = new QTimer(this);
			connect(timer, &QTimer::timeout, this, [this] {
				ProcessQueuedHaptics();
			});
			timer->start(STEAMDECK_HAPTIC_PACKETS_PER_ANALYSIS * STEAMDECK_HAPTIC_INTERVAL_MS);
			return true;
		}

		void Stop()
		{
			running = false;
			if(timer)
			{
				timer->stop();
				delete timer;
				timer = nullptr;
			}
			sdeck_hapticl.clear();
			sdeck_hapticr.clear();
			if(sdeck_haptics_senderl)
			{
				free(sdeck_haptics_senderl);
				sdeck_haptics_senderl = nullptr;
			}
			if(sdeck_haptics_senderr)
			{
				free(sdeck_haptics_senderr);
				sdeck_haptics_senderr = nullptr;
			}
		}

		void EnqueueHaptics(haptic_packet_t packetl, haptic_packet_t packetr)
		{
			if(!running)
				return;
			sdeck_hapticl.enqueue(packetl);
			sdeck_hapticr.enqueue(packetr);
		}

	private:
		void ProcessQueuedHaptics()
		{
			if(!running || !sdeck_haptics_senderl || !sdeck_haptics_senderr)
				return;

			haptic_packet_t haptic_packetl = {}, haptic_packetr = {};
			bool changedl = false, changedr = false;
			for(uint64_t i = 0; i < STEAMDECK_HAPTIC_PACKETS_PER_ANALYSIS; i++)
			{
				uint64_t current_tick = sdeck_last_haptic + i * STEAMDECK_HAPTIC_INTERVAL_MS;
				if(!sdeck_hapticl.isEmpty())
				{
					uint64_t next_timestamp = sdeck_hapticl.head().timestamp;
					if(next_timestamp > (current_tick + STEAMDECK_HAPTIC_INTERVAL_MS))
						memset(sdeck_haptics_senderl + 30 * i, 0, 30 * sizeof(int16_t));
					else
					{
						haptic_packetl = sdeck_hapticl.dequeue();
						memcpy(sdeck_haptics_senderl + 30 * i, haptic_packetl.haptic_packet, 30 * sizeof(int16_t));
						changedl = true;
					}
				}
				else
					memset(sdeck_haptics_senderl + 30 * i, 0, 30 * sizeof(int16_t));

				if(!sdeck_hapticr.isEmpty())
				{
					uint64_t next_timestamp = sdeck_hapticr.head().timestamp;
					if(next_timestamp > (current_tick + STEAMDECK_HAPTIC_INTERVAL_MS))
						memset(sdeck_haptics_senderr + 30 * i, 0, 30 * sizeof(int16_t));
					else
					{
						haptic_packetr = sdeck_hapticr.dequeue();
						memcpy(sdeck_haptics_senderr + 30 * i, haptic_packetr.haptic_packet, 30 * sizeof(int16_t));
						changedr = true;
					}
				}
				else
					memset(sdeck_haptics_senderr + 30 * i, 0, 30 * sizeof(int16_t));
			}

			if(!changedl || sdeck_skipl)
				sdeck_skipl = false;
			else
			{
				int intervals = 0;
				{
					QMutexLocker locker(sdeck_mutex);
					intervals = play_pcm_haptic(sdeck, TRACKPAD_LEFT, sdeck_haptics_senderl, sdeck_queue_segment, STEAMDECK_HAPTIC_SAMPLING_RATE);
				}
				if(intervals < 0)
					CHIAKI_LOGE(log, "Failed to submit haptics audio to SteamDeck");
				else if(intervals == 2)
					sdeck_skipl = true;
			}
			if(!changedr || sdeck_skipr)
				sdeck_skipr = false;
			else
			{
				int intervals = 0;
				{
					QMutexLocker locker(sdeck_mutex);
					intervals = play_pcm_haptic(sdeck, TRACKPAD_RIGHT, sdeck_haptics_senderr, sdeck_queue_segment, STEAMDECK_HAPTIC_SAMPLING_RATE);
				}
				if(intervals < 0)
					CHIAKI_LOGE(log, "Failed to submit haptics audio to SteamDeck");
				else if(intervals == 2)
					sdeck_skipr = true;
			}
			sdeck_last_haptic = chiaki_time_now_monotonic_ms();
		}

		SDeck *sdeck = nullptr;
		QMutex *sdeck_mutex = nullptr;
		ChiakiLog *log = nullptr;
		QTimer *timer = nullptr;
		QQueue<haptic_packet_t> sdeck_hapticl;
		QQueue<haptic_packet_t> sdeck_hapticr;
		int16_t *sdeck_haptics_senderl = nullptr;
		int16_t *sdeck_haptics_senderr = nullptr;
		int sdeck_queue_segment = 0;
		uint64_t sdeck_last_haptic = 0;
		bool sdeck_skipl = false;
		bool sdeck_skipr = false;
		bool running = false;
};
#endif

static bool isLocalAddress(QString host)
{
    if(host.contains("."))
    {
        if(host.startsWith("10."))
            return true;
        else if(host.startsWith("192.168."))
            return true;
        for (int j = 16; j < 32; j++)
        {
            if(host.startsWith(QString("172.") + QString::number(j) + QString(".")))
                return true;
        }
    }
    else if(host.contains(":"))
    {
        if(host.startsWith("FC", Qt::CaseInsensitive))
            return true;
        if(host.startsWith("FD", Qt::CaseInsensitive))
            return true;
    }
    return false;
}

StreamSessionConnectInfo::StreamSessionConnectInfo(
		Settings *settings,
		ChiakiTarget target,
		QString host,
		QString nickname,
		QByteArray regist_key,
		QByteArray morning,
		QString initial_login_pin,
		QString duid,
		bool auto_regist,
		bool fullscreen, 
		bool zoom, 
		bool stretch)
	: settings(settings)
{
	decoder = settings->GetDecoder();
	hw_decoder = settings->GetHardwareDecoder();
	hw_device_ctx = nullptr;
	audio_out_device = settings->GetAudioOutDevice();
	audio_in_device = settings->GetAudioInDevice();
	log_level_mask = settings->GetLogLevelMask();
	log_sanitize = settings->GetLogSanitize();
	audio_volume = settings->GetAudioVolume();
	log_file = CreateLogFilename();
	// local connection
	if(duid.isEmpty() && isLocalAddress(host))
		video_profile = chiaki_target_is_ps5(target) ? settings->GetVideoProfileLocalPS5(): settings->GetVideoProfileLocalPS4();
	// remote connection
	else
		video_profile = chiaki_target_is_ps5(target) ? settings->GetVideoProfileRemotePS5(): settings->GetVideoProfileRemotePS4();
	this->target = target;
	this->nickname = std::move(nickname);
	this->host = std::move(host);
	this->regist_key = std::move(regist_key);
	this->morning = std::move(morning);
	this->initial_login_pin = std::move(initial_login_pin);
	audio_buffer_size = settings->GetAudioBufferSize();
	this->fullscreen = fullscreen;
	this->zoom = zoom;
	this->stretch = stretch;
	const bool keyboard_controller_enabled_setting = settings->GetKeyboardEnabled();
	this->keyboard_controller_enabled = keyboard_controller_enabled_setting;
	this->mouse_touch_enabled = settings->GetMouseTouchEnabled();
	this->enable_keyboard = false;
	this->enable_dualsense = true;
	this->enable_idr_on_fec_failure = settings->GetIDROnFECFailureEnabled();
	this->rumble_haptics_intensity = settings->GetRumbleHapticsIntensity();
	this->buttons_by_pos = settings->GetButtonsByPosition();
	this->start_mic_unmuted = settings->GetStartMicUnmuted();
	this->port_guessing_enabled = settings->GetPortGuessingEnabled();
	this->port_guess_count = settings->GetPortGuessCount();
	this->port_guess_socket_count = settings->GetPortGuessSocketCount();
	this->packet_loss_max = settings->GetPacketLossReportedMax();
	this->audio_video_disabled = settings->GetAudioVideoDisabled();
	this->haptic_override = settings->GetHapticOverride();
#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
	this->enable_steamdeck_haptics = settings->GetSteamDeckHapticsEnabled();
	this->vertical_sdeck = settings->GetVerticalDeckEnabled();
#endif
#if CHIAKI_GUI_ENABLE_SPEEX
	this->speech_processing_enabled = settings->GetSpeechProcessingEnabled();
	this->noise_suppress_level = settings->GetNoiseSuppressLevel();
	this->echo_suppress_level = settings->GetEchoSuppressLevel();
#endif
	this->psn_token = settings->GetPsnAuthToken();
	this->psn_account_id = settings->GetPsnAccountId();
	this->duid = std::move(duid);
	this->auto_regist = auto_regist;
	this->dpad_touch_increment = settings->GetDpadTouchEnabled() ? settings->GetDpadTouchIncrement(): 0;
	this->dpad_touch_shortcut1 = settings->GetDpadTouchShortcut1();
	if(this->dpad_touch_shortcut1 > 0)
		this->dpad_touch_shortcut1 = 1 << (this->dpad_touch_shortcut1 - 1);
	this->dpad_touch_shortcut2 = settings->GetDpadTouchShortcut2();
	if(this->dpad_touch_shortcut2 > 0)
		this->dpad_touch_shortcut2 = 1 << (this->dpad_touch_shortcut2 - 1);
	this->dpad_touch_shortcut3 = settings->GetDpadTouchShortcut3();
	if(this->dpad_touch_shortcut3 > 0)
		this->dpad_touch_shortcut3 = 1 << (this->dpad_touch_shortcut3 - 1);
	this->dpad_touch_shortcut4 = settings->GetDpadTouchShortcut4();
	if(this->dpad_touch_shortcut4 > 0)
		this->dpad_touch_shortcut4 = 1 << (this->dpad_touch_shortcut4 - 1);
	this->coplay_host_enabled = settings->GetCoPlayHostEnabled();
	// A console on a capture card (Host page): the guests get the card's picture, in H.264. The
	// console sends H.264 too, so that the guests can go back to its picture without joining again
	// if the card stops (an app's decoder stays with the codec it joined with).
	if(this->coplay_host_enabled && settings->GetCoPlayCard() && !settings->GetCoPlayCardTarget().isEmpty())
	{
		this->coplay_card = settings->GetCoPlayCardTarget();
		this->video_profile.codec = CHIAKI_CODEC_H264;
	}
	this->coplay_port = settings->GetCoPlayPort();
	this->coplay_secret = settings->GetCoPlaySecret();
	this->coplay_name = settings->GetCoPlayName();
	this->coplay_address = settings->GetCoPlayAddress();
	// The relay that is chosen: the project's (which the session may go on without) or the user's own
	this->coplay_relay = settings->GetCoPlayRelayLink(&this->coplay_relay_project);
	this->coplay_relay_max_kbps = settings->GetCoPlayRelayMaxKbps(this->coplay_relay, this->coplay_relay_project);
	this->coplay_stun_server = settings->GetCoPlayStunServer();
	this->coplay_meet_server = settings->GetCoPlayMeetServer();
	this->coplay_guests_may_sleep = settings->GetCoPlayGuestsMaySleep();
	this->coplay_keep_room_asleep = settings->GetCoPlayKeepRoomAsleep();
	this->coplay_max_guests = settings->GetCoPlayMaxGuests();
	this->coplay_public = this->coplay_host_enabled && settings->GetCoPlayPublic();
	// A public room has a key of its own (QmlBackend::hostConsole makes sure there is one)
	if(this->coplay_public)
		this->coplay_secret = settings->GetCoPlayPublicSecret();
	this->coplay_room_title = settings->GetCoPlayRoomTitle();
	this->coplay_room_lang = settings->GetCoPlayRoomLanguage();
	this->coplay_room_preview = settings->GetCoPlayRoomPreview() && !settings->GetStreamerMode();
	// A private session's door is its own choice: a public room's never changes it
	this->coplay_join_policy = this->coplay_public ? settings->GetCoPlayJoinPolicy() : settings->GetCoPlayPrivateJoinPolicy();
	this->coplay_rooms_server = settings->GetCoPlayRoomsServer();
	this->coplay_web_guests = settings->GetCoPlayWebGuests();
	// On where the graphics card has an encoder, until the host says otherwise
	this->coplay_offer_smaller = settings->GetCoPlayOfferSmaller(!PcSource::HardwareEncoder().empty());
	this->coplay_web_url = settings->GetCoPlayWebUrl();
	this->coplay_web_port = settings->GetCoPlayWebPort();
	this->coplay_upnp = settings->GetCoPlayUpnp();
	this->coplay_mix_mode = settings->GetCoPlayMixMode();
	this->coplay_control = settings->GetCoPlayControl();
	// Only a key that is valid now: the host shows the heart and keeps the room link with it
	if(supporter::Valid(settings->GetSupporterKey()))
		this->coplay_supporter_key = settings->GetSupporterKey().trimmed();
	this->coplay_room_name = settings->GetSupporterRoomName();
	this->coplay_room_spelling = settings->GetSupporterRoomSpelling();
	this->coplay_look = LiveSkins::OwnLook(settings, &this->coplay_look_colour, &this->coplay_skin, &this->coplay_look_colour_ds4, &this->coplay_look_colour_xb);
	this->coplay_shape = LiveSkins::OwnShapeKind(settings);
	this->coplay_pad = LiveSkins::OwnPad(settings, &this->coplay_pad_proof);
	this->coplay_plate = LiveSkins::OwnPlate(settings);
	this->coplay_entrance = LiveSkins::OwnEntrance(settings);
	if(!this->coplay_pad_proof.isEmpty())
		this->coplay_has_installation = !supporter::InstallationKey(settings, &this->coplay_installation).isEmpty();
	QFile avatar_file(settings->GetCoPlayAvatar());
	if(!settings->GetCoPlayAvatar().isEmpty() && avatar_file.open(QIODevice::ReadOnly))
		this->coplay_avatar = avatar_file.read(64 * 1024);
	this->coplay_voice_enabled = settings->GetCoPlayVoiceEnabled();
	this->coplay_voice_start_muted = settings->GetCoPlayVoiceStartMuted();
	this->coplay_leave_out_of_streams = settings->GetValue(QStringLiteral("live/leave_me_out"), false).toBool();
	this->coplay_voice_volume = settings->GetCoPlayVoiceVolume();
	this->coplay_music_volume = settings->GetCoPlayMusicVolume();
	this->coplay_music_muted = settings->GetCoPlayMusicMuted();
	this->coplay_music_duck = settings->GetCoPlayMusicDuck();
	this->coplay_music_in_streams = settings->GetCoPlayMusicInStreams();
	this->coplay_guests_switch_modes = settings->GetCoPlayGuestsSwitchModes();
	this->coplay_camera_device = settings->GetCoPlayCameraDevice();
	this->coplay_camera_quality = settings->GetCoPlayCameraQuality();
	this->coplay_camera_on_start = settings->GetCoPlayCameraOnStart();
	this->coplay_show_cams = settings->GetCoPlayShowCams();
	this->coplay_chat_previews = settings->GetCoPlayChatPreviews();
	this->auto_reconnect = settings->GetCoPlayAutoReconnect();
}

static void AudioSettingsCb(uint32_t channels, uint32_t rate, void *user);
static void AudioFrameCb(int16_t *buf, size_t samples_count, void *user);
static void HapticsFrameCb(uint8_t *buf, size_t buf_size, void *user);
#ifdef Q_OS_MACOS
static void MacMicRequestCb(Authorization authorization, void *user);
#endif
static void CantDisplayCb(void *user, bool cant_display);
static void EventCb(ChiakiEvent *event, void *user);
#if CHIAKI_GUI_ENABLE_SETSU
static void SessionSetsuCb(SetsuEvent *event, void *user);
#endif
#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
static void SessionSDeckCb(SDeckEvent *event, void *user);
#endif
double StreamSession::GetDecodeMs() const
{
	if(!ffmpeg_decoder)
		return -1;
	const double us = chiaki_ffmpeg_decoder_decode_us(ffmpeg_decoder);
	return us > 0 ? us / 1000.0 : -1;
}

static void FfmpegFrameCb(ChiakiFfmpegDecoder *decoder, void *user);

StreamSession::StreamSession(const StreamSessionConnectInfo &connect_info, QObject *parent)
	: QObject(parent),
		log(this, connect_info.log_level_mask, connect_info.log_file, connect_info.log_sanitize),
	ffmpeg_decoder(nullptr),
#if CHIAKI_LIB_ENABLE_PI_DECODER
	pi_decoder(nullptr),
#endif
	audio_out(0),
	audio_in(0),
	haptics_output(0),
	haptics_handheld(0),
	session_started(false),
#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
	sdeck(nullptr),
#endif
#if CHIAKI_GUI_ENABLE_SPEEX
		echo_resampler_buf(nullptr),
		mic_resampler_buf(nullptr),
#endif
	haptics_resampler_buf(nullptr),
	holepunch_session(nullptr),
	rumble_multiplier(1),
	ps5_rumble_intensity(0x00),
	ps5_trigger_intensity(0x00),
	rumble_haptics_connected(false),
	rumble_haptics_on(false)
{
	mic_buf.buf = nullptr;
	// A guest of a shared session never talks to a console: its session object stays unused
	memset(&session, 0, sizeof(session));
	// A game on this computer has no console either: picture, sound and controllers stay here
	pc_source = connect_info.pc_source && !connect_info.coplay_client;
	// Hosting through a relay that asks for at most so much for each guest: all that is sent
	// keeps within it from the start (the console's bitrate, this computer's, a card's)
	if(connect_info.coplay_host_enabled && !connect_info.coplay_client && !connect_info.coplay_relay.isEmpty())
		relay_max_kbps = connect_info.coplay_relay_max_kbps;
	target_ps5 = chiaki_target_is_ps5(connect_info.target);
	nickname = connect_info.nickname;
	if(connect_info.coplay_client)
		coplay_joined_room = connect_info.coplay_joined_room;
	// Just talk is a room without a console like that of a console that sleeps, with nothing to wake
	asleep_room = (connect_info.coplay_asleep || connect_info.coplay_talk) && !connect_info.coplay_client && !pc_source;
	talk_room = asleep_room && connect_info.coplay_talk;
	if(pc_source)
	{
		pc_target = connect_info.pc_target;
		pc_key_mouse = connect_info.settings->GetCoPlayPcKeyMouse();
		pc_frame_keep = connect_info.settings->GetCoPlayPcFrame();
		pc_portal = connect_info.pc_portal;
		pc_portal_fd = connect_info.pc_portal_fd;
		pc_portal_node = connect_info.pc_portal_node;
		// A game computer's own bit rate keeps the relay's limit only while friends are there (GcStart,
		// GcGuestLimit); its 0 is its own Auto
		pc_video_kbps = connect_info.gc_remote ? connect_info.pc_video_kbps : RelayKbps(connect_info.pc_video_kbps);
		if(pc_video_kbps < connect_info.pc_video_kbps)
			CHIAKI_LOGI(GetChiakiLog(), "Play Together: %d kbit/s instead of %d, the most the relay asks for each guest",
				pc_video_kbps, connect_info.pc_video_kbps);
		sent_kbps = pc_video_kbps;
		// Auto or chosen (Host page; a game computer: Stream quality), for the room panel's bit rate
		pc_bitrate_auto = connect_info.gc_remote ? connect_info.pc_video_kbps <= 0 : connect_info.settings->GetCoPlayPcBitrate() <= 0;
		pc_sound_from = connect_info.settings->GetCoPlayPcSound();
		pc_width = static_cast<int>(connect_info.video_profile.width);
		pc_height = static_cast<int>(connect_info.video_profile.height);
		pc_fps = static_cast<int>(connect_info.video_profile.max_fps);
		// A game computer: the game runs there, this computer shows and plays it like a console's
		gc_remote = connect_info.gc_remote;
		if(gc_remote)
		{
			gc_address = connect_info.gc_address;
			gc_port = connect_info.gc_port;
			gc_id = connect_info.gc_id;
			gc_app_id = connect_info.gc_app_id;
			gc_key = connect_info.gc_key;
			gc_name = connect_info.gc_name;
			gc_kind = connect_info.gc_kind;
			gc_wake = connect_info.gc_wake;
			// Control the game computer as the host chose it there, else by its mode (gcdesktop.h): on its
			// desktop, off in Game Mode. Until its mode is known (the Welcome), as on a desktop
			gc_desktop_choice = connect_info.gc_desktop;
			gc_desktop_game_choice = connect_info.gc_desktop_game;
			gc_desktop_on = GcDesktop::On(coplay::kGcModeNone, static_cast<GcDesktop::Choice>(gc_desktop_choice),
				static_cast<GcDesktop::Choice>(gc_desktop_game_choice));
			gc_can_wake = connect_info.gc_can_wake;
			gc_codec_wish = connect_info.gc_codec;
			gc_hdr_wish = connect_info.gc_hdr;
			gc_match_screen = connect_info.gc_match_screen;
			// Mouse and keyboard reach a game on this computer only
			pc_key_mouse = false;
		}
	}
	CoPlayInit(connect_info);
	connected = false;
	muted = true;
	mic_connected = false;
	port_guessing_enabled = connect_info.port_guessing_enabled;
	port_guess_count = connect_info.port_guess_count;
	port_guess_socket_count = connect_info.port_guess_socket_count;
#ifdef Q_OS_MACOS
	mic_authorization = false;
#endif
	allow_unmute = false;
	dpad_regular = true;
	dpad_regular_touch_switched = false;
	rumble_haptics_intensity = RumbleHapticsIntensity::Off;
	input_block = 0;
	player_index = 0;
	memset(led_color, 0, sizeof(led_color));
	packet_loss_max = connect_info.packet_loss_max;
	ChiakiErrorCode err;
#if CHIAKI_LIB_ENABLE_PI_DECODER
	if(connect_info.decoder == Decoder::Pi)
	{
		pi_decoder = CHIAKI_NEW(ChiakiPiDecoder);
		if(chiaki_pi_decoder_init(pi_decoder, log.GetChiakiLog()) != CHIAKI_ERR_SUCCESS)
			throw ChiakiException(tr("The Raspberry Pi video decoder did not start. Choose another decoder in the settings, then try again."));
	}
	else
	{
#endif
		ffmpeg_decoder = new ChiakiFfmpegDecoder;
		ChiakiLogSniffer sniffer;
		chiaki_log_sniffer_init(&sniffer, CHIAKI_LOG_ALL, GetChiakiLog());
		err = chiaki_ffmpeg_decoder_init(ffmpeg_decoder,
				chiaki_log_sniffer_get_log(&sniffer),
				chiaki_target_is_ps5(connect_info.target) ? connect_info.video_profile.codec : CHIAKI_CODEC_H264,
				connect_info.video_profile.max_fps,
				connect_info.hw_decoder.isEmpty() ? NULL : connect_info.hw_decoder.toUtf8().constData(),
				connect_info.hw_device_ctx, FfmpegFrameCb, this);
		if(err != CHIAKI_ERR_SUCCESS && !connect_info.hw_decoder.isEmpty())
		{
			// The hardware decoder cannot be used on this computer (or FFmpeg lacks it): decode in
			// software rather than not stream at all
			CHIAKI_LOGW(GetChiakiLog(), "Hardware decoder \"%s\" cannot be used, decoding in software instead",
				qPrintable(connect_info.hw_decoder));
			err = chiaki_ffmpeg_decoder_init(ffmpeg_decoder,
					chiaki_log_sniffer_get_log(&sniffer),
					chiaki_target_is_ps5(connect_info.target) ? connect_info.video_profile.codec : CHIAKI_CODEC_H264,
					connect_info.video_profile.max_fps, NULL, NULL, FfmpegFrameCb, this);
		}
		if(err != CHIAKI_ERR_SUCCESS)
		{
			QString log = QString::fromUtf8(chiaki_log_sniffer_get_buffer(&sniffer));
			chiaki_log_sniffer_fini(&sniffer);
			throw ChiakiException(tr("The video decoder did not start on this computer. Restart the app, then try again.")
				+ QStringLiteral("\n") + tr("Details: %1").arg(log.trimmed()));
		}
		chiaki_log_sniffer_fini(&sniffer);
		ffmpeg_decoder->log = GetChiakiLog();
#if CHIAKI_LIB_ENABLE_PI_DECODER
	}
#endif
	audio_volume = connect_info.audio_volume;
	start_mic_unmuted = connect_info.start_mic_unmuted;
	audio_out_device_name = connect_info.audio_out_device;
	audio_in_device_name = connect_info.audio_in_device;

	chiaki_opus_decoder_init(&opus_decoder, log.GetChiakiLog());
	chiaki_opus_encoder_init(&opus_encoder, log.GetChiakiLog());
#if CHIAKI_GUI_ENABLE_SPEEX
	speech_processing_enabled = connect_info.speech_processing_enabled;
	if(speech_processing_enabled)
	{
		echo_state = speex_echo_state_init(MICROPHONE_SAMPLES, MICROPHONE_SAMPLES * 10);
		preprocess_state = speex_preprocess_state_init(MICROPHONE_SAMPLES, MICROPHONE_SAMPLES * 100);
		int32_t noise_suppress_level = -1 * connect_info.noise_suppress_level;
		int32_t echo_suppress_level = -1 * connect_info.echo_suppress_level;
		speex_preprocess_ctl(preprocess_state, SPEEX_PREPROCESS_SET_ECHO_STATE, echo_state);
		speex_preprocess_ctl(preprocess_state, SPEEX_PREPROCESS_SET_NOISE_SUPPRESS, &noise_suppress_level);
		speex_preprocess_ctl(preprocess_state, SPEEX_PREPROCESS_GET_NOISE_SUPPRESS, &noise_suppress_level);
		CHIAKI_LOGI(GetChiakiLog(), "Noise suppress level is %i dB", noise_suppress_level);
		speex_preprocess_ctl(preprocess_state, SPEEX_PREPROCESS_SET_ECHO_SUPPRESS, &echo_suppress_level);
		speex_preprocess_ctl(preprocess_state, SPEEX_PREPROCESS_GET_ECHO_SUPPRESS, &echo_suppress_level);
		CHIAKI_LOGI(GetChiakiLog(), "Echo suppress level is %i dB", echo_suppress_level);
		CHIAKI_LOGI(GetChiakiLog(), "Started microphone echo cancellation and noise suppression");
	}
#endif
	audio_buffer_size = connect_info.audio_buffer_size;
	mouse_touch_enabled = connect_info.mouse_touch_enabled;
	keyboard_controller_enabled = connect_info.keyboard_controller_enabled;
	host = connect_info.host;
	QByteArray host_str = connect_info.host.toUtf8();

	ChiakiConnectInfo chiaki_connect_info = {};
	chiaki_connect_info.ps5 = chiaki_target_is_ps5(connect_info.target);
	chiaki_connect_info.host = host_str.constData();
	chiaki_connect_info.video_profile = connect_info.video_profile;
	if(!pc_source && !connect_info.coplay_client)
	{
		// The room panel's Bit rate: Settings' (Auto) or one chosen while playing
		pc_bitrate_auto = !connect_info.console_bitrate_chosen;
		// The console sends what every guest gets through the relay
		const int asked = static_cast<int>(chiaki_connect_info.video_profile.bitrate);
		sent_kbps = RelayKbps(asked);
		if(sent_kbps < asked)
		{
			CHIAKI_LOGI(GetChiakiLog(), "Play Together: asking the console for %d kbit/s instead of %d, the most the relay asks for each guest",
				sent_kbps, asked);
			chiaki_connect_info.video_profile.bitrate = static_cast<unsigned int>(sent_kbps);
		}
	}
	chiaki_connect_info.video_profile_auto_downgrade = true;
	chiaki_connect_info.enable_keyboard = false;
	chiaki_connect_info.enable_idr_on_fec_failure = connect_info.enable_idr_on_fec_failure;
	chiaki_connect_info.enable_dualsense = connect_info.enable_dualsense;
	chiaki_connect_info.packet_loss_max = connect_info.packet_loss_max;
	chiaki_connect_info.auto_regist = connect_info.auto_regist;
	// Controller only, for a host who plays on the TV: no picture and no sound on this computer.
	// The library does that by asking the console for the smallest picture and throwing away
	// what arrives. A session that friends can join has to keep both for them, so there the
	// console sends as usual and this computer just does not decode or play it
	// (CoPlayVideoSampleCb, CoPlayAudioFrameCb).
	if(!connect_info.coplay_client)
	{
		console_video_off = (connect_info.audio_video_disabled & CHIAKI_VIDEO_DISABLED) != 0;
		console_audio_off = (connect_info.audio_video_disabled & CHIAKI_AUDIO_DISABLED) != 0;
	}
	if(connect_info.coplay_host_enabled && !connect_info.coplay_client)
	{
		local_video_off = console_video_off;
		local_audio_off = console_audio_off;
		chiaki_connect_info.audio_video_disabled = CHIAKI_NONE_DISABLED;
	}
	else
		chiaki_connect_info.audio_video_disabled = connect_info.audio_video_disabled;
	// The host hears the game on this computer itself: its sound is for the guests only. A game
	// computer's picture and sound are the host's too, as a console's (unless controller only)
	if(pc_source && !gc_remote)
		local_audio_off = true;
	if(gc_remote)
	{
		local_video_off = console_video_off;
		local_audio_off = console_audio_off;
		// Neither wanted here, and no friends can join to get them: the game computer starts neither
		gc_pads_only = console_video_off && console_audio_off && !connect_info.coplay_host_enabled;
	}

	dpad_touch_shortcut1 = connect_info.dpad_touch_shortcut1;
	dpad_touch_shortcut2 = connect_info.dpad_touch_shortcut2;
	dpad_touch_shortcut3 = connect_info.dpad_touch_shortcut3;
	dpad_touch_shortcut4 = connect_info.dpad_touch_shortcut4;
	haptic_override = connect_info.haptic_override;
#if CHIAKI_LIB_ENABLE_PI_DECODER
	if(connect_info.decoder == Decoder::Pi && chiaki_connect_info.video_profile.codec != CHIAKI_CODEC_H264)
	{
		CHIAKI_LOGW(GetChiakiLog(), "A codec other than H264 was requested for Pi Decoder. Falling back to it.");
		chiaki_connect_info.video_profile.codec = CHIAKI_CODEC_H264;
	}
#endif
	if(connect_info.duid.isEmpty() && HasConsole())
	{
		if(connect_info.regist_key.size() != sizeof(chiaki_connect_info.regist_key))
			throw ChiakiException(tr("The registration of this console is incomplete. Register it again, then try again."));
		memcpy(chiaki_connect_info.regist_key, connect_info.regist_key.constData(), sizeof(chiaki_connect_info.regist_key));

		if(connect_info.morning.size() != sizeof(chiaki_connect_info.morning))
			throw ChiakiException(tr("The registration of this console is incomplete. Register it again, then try again."));
		memcpy(chiaki_connect_info.morning, connect_info.morning.constData(), sizeof(chiaki_connect_info.morning));
	}

	if(chiaki_connect_info.ps5)
	{
		PS_TOUCHPAD_MAX_X = PS5_TOUCHPAD_MAX_X;
		PS_TOUCHPAD_MAX_Y = PS5_TOUCHPAD_MAX_Y;
	}
	else
	{
		PS_TOUCHPAD_MAX_X = PS4_TOUCHPAD_MAX_X;
		PS_TOUCHPAD_MAX_Y = PS4_TOUCHPAD_MAX_Y;
	}

	chiaki_controller_state_set_idle(&keyboard_state);
	chiaki_controller_state_set_idle(&keymouse_state);
	chiaki_controller_state_set_idle(&touch_state);
	chiaki_controller_state_set_idle(&viewer_state);
	touch_tracker=QMap<int, uint8_t>();
	mouse_touch_id=-1;
	dpad_touch_id =-1;
	chiaki_controller_state_set_idle(&dpad_touch_state);
	dpad_touch_value = QPair<uint16_t, uint16_t>(0,0);
	dpad_touch_increment = connect_info.dpad_touch_increment;
	dpad_touch_timer = new QTimer(this);
	connect(dpad_touch_timer, &QTimer::timeout, this, &StreamSession::DpadSendFeedbackState);
	dpad_touch_timer->setInterval(DPAD_TOUCH_UPDATE_INTERVAL_MS);
	dpad_touch_stop_timer = new QTimer(this);
	dpad_touch_stop_timer->setSingleShot(true);
	connect(dpad_touch_stop_timer, &QTimer::timeout, this, [this]{
		if(dpad_touch_id >= 0)
		{
			dpad_touch_timer->stop();
			chiaki_controller_state_stop_touch(&dpad_touch_state, (uint8_t)dpad_touch_id);
			dpad_touch_id = -1;
			SendFeedbackState();
		}
	});
	// If duid isn't empty connect with psn
	chiaki_connect_info.holepunch_session = NULL;
	if(!connect_info.duid.isEmpty() && HasConsole())
	{
		err = InitiatePsnConnection(connect_info.psn_token);
		if (err != CHIAKI_ERR_SUCCESS)
			throw ChiakiException(tr("Connecting over the internet did not work. Check your PSN sign-in, then try again.")
				+ QStringLiteral("\n") + tr("Details: %1").arg(QString::fromLocal8Bit(chiaki_error_string(err))));
		chiaki_connect_info.holepunch_session = holepunch_session;
        QByteArray psn_account_id = QByteArray::fromBase64(connect_info.psn_account_id.toUtf8());
        if (psn_account_id.size() != CHIAKI_PSN_ACCOUNT_ID_SIZE) {
            throw ChiakiException(tr("Your PSN account ID is not right: it has to be %1 bytes written in base64. Log in to PSN again in the settings.").arg(CHIAKI_PSN_ACCOUNT_ID_SIZE));
        }
        memcpy(chiaki_connect_info.psn_account_id, psn_account_id.constData(), CHIAKI_PSN_ACCOUNT_ID_SIZE);
	}
	chiaki_opus_decoder_set_cb(&opus_decoder, AudioSettingsCb, AudioFrameCb, this);
	if(!HasConsole())
	{
		// Video, audio, haptics and events come from the host of the shared session
		// instead of a console (streamsession_coplay.cpp), or from this computer
		// (streamsession_pc.cpp)
		if(!ffmpeg_decoder)
			throw ChiakiException(tr("Joining needs the FFmpeg video decoder. Choose it in the settings, then try again."));
	}
	else
	{
		err = chiaki_session_init(&session, &chiaki_connect_info, GetChiakiLog());
		if(err != CHIAKI_ERR_SUCCESS)
			throw ChiakiException(tr("The connection to the console could not be set up. Try again.")
				+ QStringLiteral("\n") + tr("Details: %1").arg(QString::fromLocal8Bit(chiaki_error_string(err))));
		ChiakiCtrlDisplaySink display_sink;
		display_sink.user = this;
		display_sink.cantdisplay_cb = CantDisplayCb;
		chiaki_session_ctrl_set_display_sink(&session, &display_sink);
		// The Opus decoder sits behind a pass-through that also feeds guests of a shared session
		ChiakiAudioSink audio_sink;
		audio_sink.user = this;
		audio_sink.header_cb = CoPlayAudioHeaderCb;
		audio_sink.frame_cb = CoPlayAudioFrameCb;
		chiaki_session_set_audio_sink(&session, &audio_sink);
		ChiakiAudioHeader audio_header;
		chiaki_audio_header_set(&audio_header, 2, 16, MICROPHONE_SAMPLES * 100, MICROPHONE_SAMPLES);
		chiaki_opus_encoder_header(&audio_header, &opus_encoder, &session);

		if (connect_info.enable_dualsense)
		{
			ChiakiAudioSink haptics_sink;
			haptics_sink.user = this;
			haptics_sink.frame_cb = HapticsFrameCb;
			chiaki_session_set_haptics_sink(&session, &haptics_sink);
		}
		// Same for video: goes to the decoder below and to guests
		chiaki_session_set_video_sample_cb(&session, CoPlayVideoSampleCb, this);

		chiaki_session_set_event_cb(&session, EventCb, this);

		// A session over PSN is set up through Sony's servers before it is started; getting
		// such a one back is not done here
		console_auto_reconnect = connect_info.auto_reconnect && connect_info.duid.isEmpty() && !connect_info.auto_regist;
		// Nothing but the picture tells that a console which stays connected has gone quiet
		if(console_auto_reconnect && !(chiaki_connect_info.audio_video_disabled & CHIAKI_VIDEO_DISABLED))
		{
			auto stall_timer = new QTimer(this);
			stall_timer->setInterval(1000);
			connect(stall_timer, &QTimer::timeout, this, &StreamSession::CheckVideoStalled);
			stall_timer->start();
		}
	}
#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
	if (connect_info.enable_steamdeck_haptics)
		enable_steamdeck_haptics = true;
	else
		enable_steamdeck_haptics = false;
#endif

#if CHIAKI_GUI_ENABLE_SDL_GAMECONTROLLER
	connect(ControllerManager::GetInstance(), &ControllerManager::AvailableControllersUpdated, this, &StreamSession::UpdateGamepads);
	connect(ControllerManager::GetInstance(), &ControllerManager::AudioOutputDeviceAdded, this, [this](const QString &name) {
		// haptics_resampler_buf is only allocated when DualSense features are on
		if(haptics_output > 0 || !haptics_resampler_buf || !name.contains(DUALSENSE_AUDIO_DEVICE_NEEDLE))
			return;
		for(auto controller : controllers)
		{
			if(controller->IsDualSense() || controller->IsDualSenseEdge())
			{
				// Restart the retries rather than trying once: the device may not open for a
				// moment after it appears, and the retries from connecting may have run out
				WaitHaptics();
				return;
			}
		}
	});
	connect(this, &StreamSession::DualSenseIntensityChanged, ControllerManager::GetInstance(), &ControllerManager::SetDualSenseIntensity);
	if(connect_info.buttons_by_pos)
		ControllerManager::GetInstance()->SetButtonsByPos();
#endif
#if CHIAKI_GUI_ENABLE_SETSU
	setsu_motion_device = nullptr;
	chiaki_controller_state_set_idle(&setsu_state);
	chiaki_accel_new_zero_set_inactive(&setsu_accel_zero, false);
	chiaki_accel_new_zero_set_inactive(&setsu_real_accel, true);
	setsu_ids=QMap<QPair<QString, SetsuTrackingId>, uint8_t>();
	orient_dirty = true;
	chiaki_orientation_tracker_init(&orient_tracker);
	setsu = setsu_new();
	auto timer = new QTimer(this);
	connect(timer, &QTimer::timeout, this, [this]{
		setsu_poll(setsu, SessionSetsuCb, this);
		if(orient_dirty)
		{
			chiaki_orientation_tracker_apply_to_controller_state(&orient_tracker, &setsu_state);
			SendFeedbackState();
			orient_dirty = false;
		}
	});
	timer->start(SETSU_UPDATE_INTERVAL_MS);
#endif

#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
	chiaki_controller_state_set_idle(&sdeck_state);
	sdeck = sdeck_new();
	// no concept of hotplug for Steam Deck so turn off if not detected immediately
	if(!sdeck)
		CHIAKI_LOGI(GetChiakiLog(), "Steam Deck not found ... Steam Deck native features disabled\n\n");
	else
	{
		CHIAKI_LOGI(GetChiakiLog(), "Connected Steam Deck ... gyro online\n\n");
		vertical_sdeck = connect_info.vertical_sdeck;
		chiaki_accel_new_zero_set_inactive(&sdeck_accel_zero, false);
		chiaki_accel_new_zero_set_inactive(&sdeck_real_accel, true);
		chiaki_orientation_tracker_init(&sdeck_orient_tracker);
		sdeck_orient_dirty = true;

		auto sdeck_timer = new QTimer(this);
		connect(sdeck_timer, &QTimer::timeout, this, [this]{
			if (!sdeck_mutex.tryLock())
				return;
			{
				sdeck_read(sdeck, SessionSDeckCb, this);
			}
			sdeck_mutex.unlock();
			if(sdeck_orient_dirty)
			{
				chiaki_orientation_tracker_apply_to_controller_state(&sdeck_orient_tracker, &sdeck_state);
				SendFeedbackState();
				sdeck_orient_dirty = false;
			}
		});
		sdeck_timer->start(STEAMDECK_UPDATE_INTERVAL_MS);
	}
#endif
	if (connect_info.enable_dualsense)
	{
		InitHaptics();
#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
		// Connect Steam Deck haptics with a delay to give other potential haptics time to set up
		if(sdeck)
		{
			haptics_handheld++;
			QTimer::singleShot(STEAMDECK_HAPTIC_CONNECT_DELAY_MS, this, &StreamSession::ConnectSdeckHaptics);
		}
#endif
		rumble_haptics_intensity = connect_info.rumble_haptics_intensity;
		ConnectRumbleHaptics();
	}
	UpdateGamepads();
	QTimer *packet_loss_timer = new QTimer(this);
	packet_loss_timer->setInterval(200);
	packet_loss_timer->start();
	app_settings = connect_info.settings;
	// Who hosts, the card, the relay's limit: the bit rate's choice follows them
	connect(this, &StreamSession::CoPlayChanged, this, &StreamSession::CoPlayBitrateChanged);
	connect(this, &StreamSession::CoPlayChanged, this, &StreamSession::CoPlayPcSoundChanged);
	connect(packet_loss_timer, &QTimer::timeout, this, [this]() {
		// A game computer: what its link says (bit rate, loss, round trip, frame rate)
		if(gc_client)
		{
			GcUpdateLinkStats();
			return;
		}
		// A guest at a host: the same from its own link
		if(IsCoPlayGuest())
		{
			CoPlayGuestUpdateLinkStats();
			return;
		}
		// This computer: what its sound capture takes now, for the room panel
		if(pc_capture)
		{
			const QString what = QString::fromStdString(pc_capture->SoundSource());
			if(what != pc_sound_what)
			{
				pc_sound_what = what;
				emit CoPlayPcSoundChanged();
			}
		}
		if(!HasConsole())
			return;
		if(packet_loss_history.size() > 10)
			packet_loss_history.takeFirst();
		packet_loss_history.append(session.stream_connection.congestion_control.packet_loss);
		double packet_loss = 0;
		for(auto v : std::as_const(packet_loss_history))
			packet_loss += v / packet_loss_history.size();
		if(packet_loss != average_packet_loss)
		{
			average_packet_loss = packet_loss;
			emit AveragePacketLossChanged();
		}
		if(session.stream_connection.video_receiver)
		{
			int32_t total = chiaki_video_receiver_get_frames_lost_total(session.stream_connection.video_receiver);
			if(total > pending_frames_lost)
			{
				frames_lost += total - pending_frames_lost;
				emit FramesLostChanged();
			}
			pending_frames_lost = total;
		}
		// The loss of this look (not the average: the note keeps its own ten seconds)
		UpdateWeakConnection(session.stream_connection.congestion_control.packet_loss * 100.0, static_cast<uint64_t>(std::max(0, frames_lost)));
	});

	StartAudioOutDrainThread();
}

StreamSession::~StreamSession()
{
	// The capture of a game on this computer feeds the sharing threads: it ends before them
	PcStop();
	// Ends the sharing threads first: they feed the audio output and decoders that go below
	CoPlayStopThreads();
	ClipLogKeys();
	mic_active.storeRelaxed(false);
	StopAudioOutDrainThread();
	// Closes on the sound device thread; an open still under way closes what it gets
	audio_out_request++;
	AudioDevices::Close(audio_out.exchange(0));
	{
		QMutexLocker locker(&audio_out_ring_mutex);
		audio_out_ring_buf.clear();
		audio_out_ring_read_pos = 0;
		audio_out_ring_write_pos = 0;
		audio_out_ring_fill = 0;
		audio_out_overflow_logged = false;
	}
	if(audio_in)
		SDL_CloseAudioDevice(audio_in);

#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
	StopSdeckHaptics();
#endif

	// Prepare log for shutdown BEFORE joining session threads
	// This prevents crashes from log callbacks during shutdown
	log.PrepareShutdown();

	const bool has_console = HasConsole();

	if(session_started)
	{
		// Quitting the app while streaming (Cmd-Q, for one) deletes the session without Stop()
		// first, and the join then waited forever for a session nothing had told to stop
		chiaki_session_stop(&session);
		chiaki_session_join(&session);
	}
	if(has_console)
		chiaki_session_fini(&session);
	// Only now: until the session's threads are gone they still pass video and audio through it
	CoPlayFini();
	chiaki_opus_decoder_fini(&opus_decoder);
	chiaki_opus_encoder_fini(&opus_encoder);
#if CHIAKI_GUI_ENABLE_SPEEX
	if(speech_processing_enabled)
	{
		speex_echo_state_destroy(echo_state);
		speex_preprocess_state_destroy(preprocess_state);
	}
#endif
#if CHIAKI_GUI_ENABLE_SDL_GAMECONTROLLER
	QMetaObject::invokeMethod(this, [this]() {
		for(auto controller : controllers)
		{
			const uint8_t clear_effect[10] = { 0 };
			controller->SetTriggerEffects(0x05, clear_effect, 0x05, clear_effect);
			controller->SetRumble(0,0);
			controller->Unref();
		}
	});
#endif
#if CHIAKI_GUI_ENABLE_SETSU
	setsu_free(setsu);
#endif
#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
	sdeck_free(sdeck);
#endif
#if CHIAKI_LIB_ENABLE_PI_DECODER
	if(pi_decoder)
	{
		chiaki_pi_decoder_fini(pi_decoder);
		free(pi_decoder);
	}
#endif
	if(ffmpeg_decoder)
	{
		chiaki_ffmpeg_decoder_fini(ffmpeg_decoder);
		delete ffmpeg_decoder;
	}
	if (haptics_output > 0)
	{
		SDL_CloseAudioDevice(haptics_output);
		haptics_output = 0;
	}
	if (haptics_resampler_buf)
	{
		free(haptics_resampler_buf);
		haptics_resampler_buf = nullptr;
	}
	if(mic_buf.buf)
	{
		free(mic_buf.buf);
		mic_buf.buf = nullptr;
	}
#if CHIAKI_GUI_ENABLE_SPEEX
	if(speech_processing_enabled)
	{
		{
			QMutexLocker locker(&echo_to_cancel_mutex);
			echo_to_cancel.clear();
		}
		if(mic_resampler_buf)
		{
			free(mic_resampler_buf);
			mic_resampler_buf = nullptr;
		}
		if(echo_resampler_buf)
		{
			free(echo_resampler_buf);
			echo_resampler_buf = nullptr;
		}
	}
#endif
}

void StreamSession::Start()
{
	if(!connect_timer.isValid())
		connect_timer.start();
	if(IsCoPlayGuest())
	{
		CoPlayStartGuest();
		return;
	}
	if(pc_source)
	{
		PcStart();
		return;
	}
	if(asleep_room)
	{
		AsleepStart();
		return;
	}
	// A console on a capture card: the card's picture goes to the guests from the first one on
	CoPlayStartCard();
	ChiakiErrorCode err = chiaki_session_start(&session);
	if(err != CHIAKI_ERR_SUCCESS)
	{
		throw ChiakiException(tr("The connection to the console did not start. Try again.")
			+ QStringLiteral("\n") + tr("Details: %1").arg(QString::fromLocal8Bit(chiaki_error_string(err))));
	}
	session_started = true;
}

/** Tries a first connection that failed once more. On the session's own thread, after the pause. */
void StreamSession::RetryStart()
{
	// The attempt that failed is over: its thread goes before the next one starts
	if(session_started)
	{
		chiaki_session_join(&session);
		session_started = false;
	}
	if(stop_requested)
	{
		// Cancelled during the pause: nothing runs that could still say that it has quit
		mic_active.storeRelaxed(false);
		emit SessionQuit(CHIAKI_QUIT_REASON_STOPPED, QString());
		return;
	}
	Start();
}

void StreamSession::Stop()
{
	stop_requested = true;
	mic_active.storeRelaxed(false);
	if(IsCoPlayGuest())
	{
		CoPlayStopGuest();
		return;
	}
	if(pc_source)
	{
		PcFinish(CHIAKI_QUIT_REASON_STOPPED, QString());
		return;
	}
	if(asleep_room)
	{
		AsleepFinish(CHIAKI_QUIT_REASON_STOPPED);
		return;
	}
	chiaki_session_stop(&session);
}

bool StreamSession::RestartConsoleStream()
{
	if(!HasConsole() || pc_source || gc_remote || asleep_room || IsCoPlayGuest() || stop_requested)
		return false;
	CHIAKI_LOGI(GetChiakiLog(), "The console's stream starts anew (another bit rate); the room stays");
	restart_requested = true;
	chiaki_session_stop(&session);
	return true;
}

void StreamSession::CheckVideoStalled()
{
	// Once a second, on the session's own thread
	uint64_t now = chiaki_time_now_monotonic_ms();
	if(!connected || cant_display)
	{
		// Not expected to send: the time counts from when it is
		last_video_ms = now;
		return;
	}
	uint64_t last = last_video_ms; // may be a moment ahead of now
	if(video_stalled || stop_requested || last >= now || now - last < VIDEO_STALL_MS)
		return;
	CHIAKI_LOGW(GetChiakiLog(), "No video from the console for %d seconds, treating the connection as lost", VIDEO_STALL_MS / 1000);
	// Ends the session like Stop() does; Event() turns that into a lost connection
	video_stalled = true;
	mic_active.storeRelaxed(false);
	chiaki_session_stop(&session);
}

void StreamSession::GoToBed()
{
	// Whatever ends the session after this, the user wanted it to end
	stop_requested = true;
	if(IsCoPlayGuest())
	{
		// It is the host's console: a guest leaves, and asks for sleep only where the host
		// lets guests do that
		CoPlayStopGuest(true);
		return;
	}
	// The computer does not go to sleep: sharing just ends
	if(pc_source)
	{
		PcFinish(CHIAKI_QUIT_REASON_STOPPED, QString());
		return;
	}
	// The console sleeps already: the room ends
	if(asleep_room)
	{
		AsleepFinish(CHIAKI_QUIT_REASON_STOPPED);
		return;
	}
	chiaki_session_goto_bed(&session);
}

void StreamSession::ToggleMute()
{
	// A game computer: the host's microphone into a microphone there (GcToggleMic)
	if(gc_remote && !IsCoPlayGuest())
	{
		if(GcToggleMic())
			emit MutedChanged();
		return;
	}
	// Guests of a shared session have no microphone channel to the console
	if(!allow_unmute || !HasConsole())
		return;
	if(!mic_connected)
	{
#ifdef Q_OS_MACOS
		if(!mic_authorization)
		{
			macMicPermission(MacMicRequestCb, this);
			return;
		}
#endif
#if CHIAKI_GUI_ENABLE_SPEEX
		if(speech_processing_enabled)
		{
			//Use 1 channel for SPEEX processing and then mix to 2 channels
			InitMic(1, opus_encoder.audio_header.rate);
		}
		else
			InitMic(2, opus_encoder.audio_header.rate);
#else
		InitMic(2, opus_encoder.audio_header.rate);
#endif
			if(!audio_in)
			{
				CHIAKI_LOGE(GetChiakiLog(), "Microphone initialization failed, leaving microphone muted");
				return;
			}
			chiaki_session_connect_microphone(&session);
			mic_connected = true;
		}
	chiaki_session_toggle_microphone(&session, muted);
	if (muted)
		muted = false;
	else
		muted = true;
	QMetaObject::invokeMethod(this, [this]() {
		for(auto controller : controllers)
			controller->SetDualsenseMic(muted);
	});
	if(audio_in)
		SDL_PauseAudioDevice(audio_in, muted);
	emit MutedChanged();
}

void StreamSession::SetLoginPIN(const QString &pin)
{
	if(!HasConsole())
		return;
	QByteArray data = pin.toUtf8();
	chiaki_session_set_login_pin(&session, (const uint8_t *)data.constData(), data.size());
}

void StreamSession::GoHome()
{
	if(!HasConsole())
		return;
	chiaki_session_go_home(&session);
}

void StreamSession::HandleMousePressEvent(QMouseEvent *event)
{
	if(!mouse_touch_enabled)
		return;
	// left button for touchpad gestures, others => touchpad click
	if (event->button() != Qt::MouseButton::LeftButton)
		keyboard_state.buttons |= CHIAKI_CONTROLLER_BUTTON_TOUCHPAD;
	SendFeedbackState();
}

void StreamSession::HandleMouseReleaseEvent(QMouseEvent *event)
{
	if(!mouse_touch_enabled)
		return;
	// left button => end of touchpad gesture
	if (event->button() == Qt::LeftButton)
	{
		if(mouse_touch_id >= 0)
		{
			chiaki_controller_state_stop_touch(&keyboard_state, (uint8_t)mouse_touch_id);
			mouse_touch_id = -1;
		}
	}
	keyboard_state.buttons &= ~CHIAKI_CONTROLLER_BUTTON_TOUCHPAD;
	SendFeedbackState();
}

void StreamSession::HandleMouseMoveEvent(QMouseEvent *event, qreal width, qreal height)
{
	if(!mouse_touch_enabled)
		return;
	// left button with move => touchpad gesture, otherwise ignore
	if (event->buttons() == Qt::LeftButton)
	{
		float x = std::clamp(0.0, event->scenePosition().x(), width);
		float y = std::clamp(0.0, event->scenePosition().y(), height);
		float psx = x * (PS_TOUCHPAD_MAX_X / width);
		float psy = y * (PS_TOUCHPAD_MAX_Y / height);
		// if touch id is set, move, otherwise start
		if(mouse_touch_id >= 0)
			chiaki_controller_state_set_touch_pos(&keyboard_state, (uint8_t)mouse_touch_id, (uint16_t)psx, (uint16_t)psy);
		else
			mouse_touch_id=chiaki_controller_state_start_touch(&keyboard_state, (uint16_t)psx, (uint16_t)psy);	
	}
	SendFeedbackState();
}

void StreamSession::HandleKeyboardEvent(QKeyEvent *event)
{
	// 1 to 8 in a session: an emote, unless the keyboard plays with that key
	if(EmoteKey(event))
		return;
	// Which key is which button is KeyMouse's to know; what comes of it arrives in KeyMouseChanged()
	if(!keyboard_controller_enabled || !key_mouse)
		return;
	key_mouse->KeyEvent(event);
}

void StreamSession::SetKeyMouse(KeyMouse *km)
{
	if(key_mouse)
		disconnect(key_mouse, nullptr, this, nullptr);
	key_mouse = km;
	chiaki_controller_state_set_idle(&keymouse_state);
	if(key_mouse)
		connect(key_mouse, &KeyMouse::stateChanged, this, &StreamSession::KeyMouseChanged);
}

void StreamSession::KeyMouseChanged()
{
	if(!key_mouse || !keyboard_controller_enabled)
		return;
	const keymouse::Pad &pad = key_mouse->State();
	keymouse_state.buttons = pad.buttons;
	keymouse_state.l2_state = pad.l2;
	keymouse_state.r2_state = pad.r2;
	keymouse_state.left_x = pad.left_x;
	keymouse_state.left_y = pad.left_y;
	keymouse_state.right_x = pad.right_x;
	keymouse_state.right_y = pad.right_y;
	if(key_mouse->Used())
	{
		// Every change of what the keys and the mouse hold counts as playing: half a minute more
		if(!keyboard_idle)
		{
			keyboard_idle = new QTimer(this);
			keyboard_idle->setSingleShot(true);
			keyboard_idle->setInterval(kKeyboardPlayedMs);
			connect(keyboard_idle, &QTimer::timeout, this, [this]() {
				const bool held = keymouse_state.buttons || keymouse_state.l2_state || keymouse_state.r2_state
					|| keymouse_state.left_x || keymouse_state.left_y || keymouse_state.right_x || keymouse_state.right_y;
				if(held)
				{
					keyboard_idle->start();
					return;
				}
				// Nothing played for a while: no controller for this player again, on everybody's display
				keyboard_active = false;
				CoPlayUpdateControllerKind();
			});
		}
		keyboard_idle->start();
		if(!keyboard_active)
		{
			keyboard_active = true;
			CoPlayUpdateControllerKind();
		}
	}
	SendFeedbackState();
}

void StreamSession::HandleTouchEvent(QTouchEvent *event, qreal width, qreal height)
{
	//unset touchpad (we will set it if user touches edge of screen)
	touch_state.buttons &= ~CHIAKI_CONTROLLER_BUTTON_TOUCHPAD;

	const QList<QTouchEvent::TouchPoint> touchPoints = event->points();

	for (const QTouchEvent::TouchPoint &touchPoint : touchPoints)
	{
		int id = touchPoint.id();
		switch (touchPoint.state())
		{
			//skip unchanged touchpoints
			case QEventPoint::State::Stationary:
				continue;
			case QEventPoint::State::Pressed:
			case QEventPoint::State::Updated:
			{
				float norm_x = std::clamp(0.0, touchPoint.scenePosition().x() / width, 1.0);
				float norm_y = std::clamp(0.0, touchPoint.scenePosition().y() / height, 1.0);

				// Touching edges of screen is a touchpad click
				if(norm_x <= 0.05 || norm_x >= 0.95 || norm_y <= 0.05 || norm_y >= 0.95)
					touch_state.buttons |= CHIAKI_CONTROLLER_BUTTON_TOUCHPAD;
				else if(touch_tracker.empty()) // Double tap is a touchpad click
				{
					if(double_tap_timer.isValid() && double_tap_timer.elapsed() < 500)
						touch_state.buttons |= CHIAKI_CONTROLLER_BUTTON_TOUCHPAD;
					double_tap_timer.restart();
				}
				// Scale to PS TouchPad since that's what PS Console expects
				float psx = norm_x * PS_TOUCHPAD_MAX_X;
				float psy = norm_y * PS_TOUCHPAD_MAX_Y;
				auto it = touch_tracker.find(id);
				if(it == touch_tracker.end())
				{
					int8_t cid = chiaki_controller_state_start_touch(&touch_state, (uint16_t)psx, (uint16_t)psy);
					// if cid < 0 => already too many multi-touches
					if(cid >= 0)
						touch_tracker[id] = (uint8_t)cid;
					else
						break;
				}
				else
					chiaki_controller_state_set_touch_pos(&touch_state, it.value(), (uint16_t)psx, (uint16_t)psy);
				break;
			}
			case QEventPoint::State::Released:
			{
				for(auto it=touch_tracker.begin(); it!=touch_tracker.end(); it++)
				{
					if(it.key() == id)
					{
						chiaki_controller_state_stop_touch(&touch_state, it.value());
						touch_tracker.erase(it);
						break;
					}
				}
				break;
			}
		}
	}
	SendFeedbackState();
}

void StreamSession::HandleDpadTouchEvent(ChiakiControllerState *state, bool placeholder)
{
	ChiakiControllerState placeholder_touch_state;
	if(!placeholder)
		dpad_touch_timer->start();
	if(state->buttons & CHIAKI_CONTROLLER_BUTTON_DPAD_LEFT)
	{
		state->buttons &= ~CHIAKI_CONTROLLER_BUTTON_DPAD_LEFT;
		if(dpad_touch_id < 0)
		{
			dpad_touch_value = QPair<uint16_t, uint16_t>((uint16_t)(0), (uint16_t)(PS_TOUCHPAD_MAXY / 2));
			dpad_touch_id = chiaki_controller_state_start_touch(&dpad_touch_state, dpad_touch_value.first, dpad_touch_value.second);
			if(dpad_touch_stop_timer->isActive() && !placeholder)
				dpad_touch_stop_timer->stop();
			return;
		}
		if(dpad_touch_stop_timer->isActive() && !placeholder)
			dpad_touch_stop_timer->stop();
		if(dpad_touch_value.first < dpad_touch_increment)
			dpad_touch_value.first = 0;
		else
			dpad_touch_value.first -= dpad_touch_increment;
		chiaki_controller_state_set_touch_pos(&dpad_touch_state, dpad_touch_id, dpad_touch_value.first, dpad_touch_value.second);
		return;
	}
	if(state->buttons & CHIAKI_CONTROLLER_BUTTON_DPAD_RIGHT)
	{
		state->buttons &= ~CHIAKI_CONTROLLER_BUTTON_DPAD_RIGHT;
		// starting new touch
		if(dpad_touch_id < 0)
		{
			dpad_touch_value = QPair<uint16_t, uint16_t>((uint16_t)(PS_TOUCHPAD_MAXX), (uint16_t)(PS_TOUCHPAD_MAXY / 2));
			dpad_touch_id = chiaki_controller_state_start_touch(&dpad_touch_state, dpad_touch_value.first, dpad_touch_value.second);
			if(dpad_touch_stop_timer->isActive() && !placeholder)
				dpad_touch_stop_timer->stop();
			return;
		}
		if(dpad_touch_stop_timer->isActive() && !placeholder)
			dpad_touch_stop_timer->stop();
		if(dpad_touch_value.first > (PS_TOUCHPAD_MAXX - dpad_touch_increment))
			dpad_touch_value.first = PS_TOUCHPAD_MAXX;
		else
			dpad_touch_value.first += dpad_touch_increment;
		chiaki_controller_state_set_touch_pos(&dpad_touch_state, dpad_touch_id, dpad_touch_value.first, dpad_touch_value.second);
		return;
	}
	if(state->buttons & CHIAKI_CONTROLLER_BUTTON_DPAD_DOWN)
	{
		state->buttons &= ~CHIAKI_CONTROLLER_BUTTON_DPAD_DOWN;
		// starting new touch
		if(dpad_touch_id < 0)
		{
			dpad_touch_value = QPair<uint16_t, uint16_t>((uint16_t)(PS_TOUCHPAD_MAXX / 2), (uint16_t)(PS_TOUCHPAD_MAXY));
			dpad_touch_id = chiaki_controller_state_start_touch(&dpad_touch_state, dpad_touch_value.first, dpad_touch_value.second);
			if(dpad_touch_stop_timer->isActive() && !placeholder)
				dpad_touch_stop_timer->stop();
			return;
		}
		if(dpad_touch_stop_timer->isActive() && !placeholder)
			dpad_touch_stop_timer->stop();
		if(dpad_touch_value.second > PS_TOUCHPAD_MAXY - dpad_touch_increment)
			dpad_touch_value.second = PS_TOUCHPAD_MAXY;
		else
			dpad_touch_value.second += dpad_touch_increment;
		chiaki_controller_state_set_touch_pos(&dpad_touch_state, dpad_touch_id, dpad_touch_value.first, dpad_touch_value.second);
		return;
	}
	if(state->buttons & CHIAKI_CONTROLLER_BUTTON_DPAD_UP)
	{
		state->buttons &= ~CHIAKI_CONTROLLER_BUTTON_DPAD_UP;
		// starting new touch
		if(dpad_touch_id < 0)
		{
			dpad_touch_value = QPair<uint16_t, uint16_t>((uint16_t)(PS_TOUCHPAD_MAXX / 2), (uint16_t)(0));
			dpad_touch_id = chiaki_controller_state_start_touch(&dpad_touch_state, dpad_touch_value.first, dpad_touch_value.second);
			if(dpad_touch_stop_timer->isActive() && !placeholder)
				dpad_touch_stop_timer->stop();
			return;
		}
		if(dpad_touch_stop_timer->isActive() && !placeholder)
			dpad_touch_stop_timer->stop();
		if(dpad_touch_value.second < dpad_touch_increment)
			dpad_touch_value.second = 0;
		else
			dpad_touch_value.second -= dpad_touch_increment;
		chiaki_controller_state_set_touch_pos(&dpad_touch_state, dpad_touch_id, dpad_touch_value.first, dpad_touch_value.second);
		return;
	}
	CHIAKI_LOGW(GetChiakiLog(), "Dpad Touch event called without dpad press, ignoring...");
}

void StreamSession::UpdateGamepads()
{
#if CHIAKI_GUI_ENABLE_SDL_GAMECONTROLLER
	for(auto controller_id : controllers.keys())
	{
		auto controller = controllers[controller_id];
		if(!controller->IsConnected())
		{
			CHIAKI_LOGI(log.GetChiakiLog(), "Controller %d disconnected", controller->GetDeviceID());
			controllers.remove(controller_id);
			// A game computer: its player is free again
			GcForgetLocal(controller->GetDeviceID());
			if (controller->IsDualSense() || controller->IsDualSenseEdge())
			{
				DisconnectHaptics();
			}
			if (!controller->IsHandheld() && !controller->IsSteamVirtualUnmasked())
			{
				haptics_handheld++;
			}
			controller->Unref();
		}
	}

	const auto available_controllers = ControllerManager::GetInstance()->GetAvailableControllers();
	for(auto controller_id : available_controllers)
	{
		if(!controllers.contains(controller_id))
		{
			auto controller = ControllerManager::GetInstance()->OpenController(controller_id);
			if(!controller)
			{
				CHIAKI_LOGE(log.GetChiakiLog(), "Failed to open controller %d", controller_id);
				continue;
			}
			CHIAKI_LOGI(log.GetChiakiLog(), "Controller %d opened: \"%s\"", controller_id, controller->GetName().toLocal8Bit().constData());
			connect(controller, &Controller::StateChanged, this, &StreamSession::SendFeedbackState);
			connect(controller, &Controller::MicButtonPush, this, &StreamSession::ToggleMute);
			controllers[controller_id] = controller;
			if(controller->IsHandheld())
			{
#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
				// let sdeck handle haptics bc sdeck works even if Steam is running whereas checking via SDL only works if Steam is not running
				if(!sdeck)
					haptics_handheld++;
#else
				haptics_handheld++;
#endif
			}
			if (!controller->IsHandheld() && !controller->IsSteamVirtualUnmasked())
			{
				haptics_handheld--;
			}
			QTimer::singleShot(1000, this, [this, controller_id] {
				// The controller may have been removed (and released) before this fires
				// (e.g. a quick disconnect), so re-look it up instead of capturing a raw pointer.
				auto controller = controllers.value(controller_id);
				if(!controller)
					return;
				controller->ChangePlayerIndex(player_index);
				controller->ChangeLEDColor(led_color);
			});
			if (controller->IsDualSense() || controller->IsDualSenseEdge())
			{
				uint8_t trigger_intensity = (ps5_trigger_intensity < 0) ? 0xF0 : ps5_trigger_intensity;
				uint8_t rumble_intensity = (ps5_rumble_intensity < 0) ? 0x0F : ps5_rumble_intensity;
				controller->SetDualsenseMic(muted);
				if(this->haptics_output > 0)
					continue;
				// Connect haptics audio device with a delay to give the sound system time to set up
				QTimer::singleShot(1000, this, &StreamSession::WaitHaptics);
			}
		}
	}
	CoPlayUpdateControllerKind();
	SendFeedbackState();
#endif
}

void StreamSession::WaitHaptics()
{
	haptics_retry_attempt = 0;
	RetryHaptics(++haptics_retry_generation);
}

void StreamSession::RetryHaptics(quint64 generation)
{
	if(generation != haptics_retry_generation)
		return;
	ConnectHaptics();
	if(this->haptics_output > 0)
		return;
	// The audio device can take a moment to open after it appears, so keep trying with a growing
	// delay; one that appears later still is picked up when SDL reports it. A DualSense on battery
	// has no audio device to wait for
	bool possibly_wired_dualsense = false;
	for(auto controller : controllers)
	{
		if((controller->IsDualSense() || controller->IsDualSenseEdge()) && !controller->IsWireless())
		{
			possibly_wired_dualsense = true;
			break;
		}
	}
	static const int retry_delays_ms[] = { 500, 1000, 1000, 2000, 2000, 4000, 4000 };
	if(!possibly_wired_dualsense || haptics_retry_attempt >= std::size(retry_delays_ms))
		return;
	QTimer::singleShot(retry_delays_ms[haptics_retry_attempt++], this, [this, generation] { RetryHaptics(generation); });
}

void StreamSession::DpadSendFeedbackState()
{
	ChiakiControllerState state;
	chiaki_controller_state_set_idle(&state);

#if CHIAKI_GUI_ENABLE_SETSU
	// setsu is the one that potentially has gyro/accel/orient so copy that directly first
	state = setsu_state;
#endif

	for(auto controller : controllers)
	{
		auto controller_state = controller->GetState();
		// A game computer: a controller here that is a player of its own is not player 1's
		if(gc_remote && GcLocalPlayer(controller, controller_state))
			continue;
		chiaki_controller_state_or(&state, &state, &controller_state);
	}

#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
	chiaki_controller_state_or(&state, &state, &sdeck_state);
#endif
	chiaki_controller_state_or(&state, &state, &keyboard_state);
	chiaki_controller_state_or(&state, &state, &keymouse_state);
	chiaki_controller_state_or(&state, &state, &touch_state);
	chiaki_controller_state_or(&state, &state, &viewer_state);

	if(input_block)
	{
		// Only unblock input after all buttons were released
		if(input_block == 2 && !state.buttons)
			input_block = 0;
		else
		{
			chiaki_controller_state_set_idle(&state);
			chiaki_controller_state_set_idle(&keyboard_state);
			chiaki_controller_state_set_idle(&keymouse_state);
		}
	}
	if((dpad_touch_shortcut1 || dpad_touch_shortcut2 || dpad_touch_shortcut3 || dpad_touch_shortcut4) && (!dpad_touch_shortcut1 || (state.buttons & dpad_touch_shortcut1)) && (!dpad_touch_shortcut2 || (state.buttons & dpad_touch_shortcut2)) && (!dpad_touch_shortcut3 || (state.buttons & dpad_touch_shortcut3)) && (!dpad_touch_shortcut4 || (state.buttons & dpad_touch_shortcut4)))
	{
		if(!dpad_regular_touch_switched)
		{
			dpad_regular_touch_switched = true;
			dpad_regular = !dpad_regular;
		}
	}
	else
		dpad_regular_touch_switched = false;
	if(dpad_touch_increment && !dpad_regular && (state.buttons & (CHIAKI_CONTROLLER_BUTTON_DPAD_DOWN | CHIAKI_CONTROLLER_BUTTON_DPAD_LEFT | CHIAKI_CONTROLLER_BUTTON_DPAD_RIGHT | CHIAKI_CONTROLLER_BUTTON_DPAD_UP)))
	{
		HandleDpadTouchEvent(&state, true);
	}
	else
	{
		if(dpad_touch_id >= 0 && !dpad_touch_stop_timer->isActive())
			dpad_touch_stop_timer->start(NEW_DPAD_TOUCH_INTERVAL_MS);
	}
	chiaki_controller_state_or(&state, &state, &dpad_touch_state);
	SendControllerState(&state);
}

void StreamSession::SetViewerInput(const ChiakiControllerState &state)
{
	viewer_state = state;
	SendFeedbackState();
}

void StreamSession::SendFeedbackState()
{
	ChiakiControllerState state;
	chiaki_controller_state_set_idle(&state);

#if CHIAKI_GUI_ENABLE_SETSU
	// setsu is the one that potentially has gyro/accel/orient so copy that directly first
	state = setsu_state;
#endif

	for(auto controller : controllers)
	{
		auto controller_state = controller->GetState();
		// A game computer: a controller here that is a player of its own is not player 1's
		if(gc_remote && GcLocalPlayer(controller, controller_state))
			continue;
		chiaki_controller_state_or(&state, &state, &controller_state);
	}

#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
	chiaki_controller_state_or(&state, &state, &sdeck_state);
#endif
	chiaki_controller_state_or(&state, &state, &keyboard_state);
	chiaki_controller_state_or(&state, &state, &keymouse_state);
	chiaki_controller_state_or(&state, &state, &touch_state);
	chiaki_controller_state_or(&state, &state, &viewer_state);

	if(input_block)
	{
		// Only unblock input after all buttons were released
		if(input_block == 2 && !state.buttons)
			input_block = 0;
		else
		{
			chiaki_controller_state_set_idle(&state);
			chiaki_controller_state_set_idle(&keyboard_state);
			chiaki_controller_state_set_idle(&keymouse_state);
		}
	}
	// In a session, Create held is the emote wheel: it and what is pressed with it stay out of the game
	EmoteCombo(&state);
	if((dpad_touch_shortcut1 || dpad_touch_shortcut2 || dpad_touch_shortcut3 || dpad_touch_shortcut4) && (!dpad_touch_shortcut1 || (state.buttons & dpad_touch_shortcut1)) && (!dpad_touch_shortcut2 || (state.buttons & dpad_touch_shortcut2)) && (!dpad_touch_shortcut3 || (state.buttons & dpad_touch_shortcut3)) && (!dpad_touch_shortcut4 || (state.buttons & dpad_touch_shortcut4)))
	{
		if(!dpad_regular_touch_switched)
		{
			dpad_regular_touch_switched = true;
			dpad_regular = !dpad_regular;
		}
	}
	else
		dpad_regular_touch_switched = false;
	if(dpad_touch_increment && !dpad_regular && (state.buttons & (CHIAKI_CONTROLLER_BUTTON_DPAD_DOWN | CHIAKI_CONTROLLER_BUTTON_DPAD_LEFT | CHIAKI_CONTROLLER_BUTTON_DPAD_RIGHT | CHIAKI_CONTROLLER_BUTTON_DPAD_UP)))
	{
		HandleDpadTouchEvent(&state);
	}
	else
	{
		if(dpad_touch_id >= 0 && !dpad_touch_stop_timer->isActive())
			dpad_touch_stop_timer->start(NEW_DPAD_TOUCH_INTERVAL_MS);
	}
	chiaki_controller_state_or(&state, &state, &dpad_touch_state);
	SendControllerState(&state);
}

void StreamSession::InitAudio(unsigned int channels, unsigned int rate)
{
	audio_out_channels = channels;
	audio_out_rate = rate;
	StopAudioOutDrainThread();
	allow_unmute = true;
	if(start_mic_unmuted)
		ToggleMute();
	AudioDevices::Close(audio_out.exchange(0));
	{
		QMutexLocker locker(&audio_out_ring_mutex);
		audio_out_ring_buf.clear();
		audio_out_ring_read_pos = 0;
		audio_out_ring_write_pos = 0;
		audio_out_ring_fill = 0;
		audio_out_overflow_logged = false;
	}

	SDL_AudioSpec spec = {0};
	spec.freq = rate;
	spec.channels = channels;
	spec.format = AUDIO_S16SYS;
	audio_out_sample_size = sizeof(int16_t) * channels;
	spec.samples = audio_buffer_size / audio_out_sample_size;

	// Opens on the sound device thread: while a microphone waits for a permission prompt there,
	// so does every other device (SDL 3 on Windows opens them all on one thread). Until it is
	// open, the game sound is left out.
	const uint64_t request = ++audio_out_request;
	audio_out_opening = true;
	const QString name = audio_out_device_name == QLatin1String("Auto") ? QString() : audio_out_device_name;
	AudioDevices::OpenQueued(name, false, spec, this, [this, request, spec, name](const AudioDevices::Opened &opened) {
		if(request != audio_out_request)
		{
			AudioDevices::Close(opened.device);
			return;
		}
		audio_out_opening = false;
		// A microphone that waited for the game sound opens after this, whatever came of it
		auto settled = qScopeGuard([this]() { CoPlaySoundSettled(); });
		if(!opened.device)
		{
			CHIAKI_LOGE(log.GetChiakiLog(), "Failed to open Audio Output Device '%s': %s", name.isEmpty() ? "default" : qPrintable(name), qPrintable(opened.error));
			return;
		}
		if(opened.fell_back)
		{
			CHIAKI_LOGE(log.GetChiakiLog(), "Failed to open Audio Output Device '%s': %s; took the default one", qPrintable(name), qPrintable(opened.error));
			audio_out_device_name.clear();
		}
		if(audio_out_device_name.isEmpty())
			audio_out_device_name = "Auto";

		const SDL_AudioSpec &obtained = opened.obtained;
		if(obtained.format != spec.format || obtained.channels != spec.channels || obtained.freq != spec.freq)
			CHIAKI_LOGW(log.GetChiakiLog(),
				"Audio output '%s' opened with converted format %#x, %u channels @ %u Hz (requested %#x, %u channels @ %u Hz)",
				qPrintable(audio_out_device_name), obtained.format, obtained.channels, obtained.freq, spec.format, spec.channels, spec.freq);

		{
			QMutexLocker locker(&audio_out_ring_mutex);
			audio_out_ring_buf.resize((int)(audio_buffer_size * 8));
			audio_out_ring_read_pos = 0;
			audio_out_ring_write_pos = 0;
			audio_out_ring_fill = 0;
			audio_out_overflow_logged = false;
		}

		SDL_PauseAudioDevice(opened.device, 0);
		audio_out = opened.device;
		StartAudioOutDrainThread();

		if(opened.ms >= 1000)
			CHIAKI_LOGW(log.GetChiakiLog(), "Opening the audio output took %lld ms", static_cast<long long>(opened.ms));
		CHIAKI_LOGI(log.GetChiakiLog(), "Audio Device '%s' opened with %u channels @ %d Hz, buffer size %u",
					qPrintable(audio_out_device_name), obtained.channels, obtained.freq, obtained.size);
	});
}

void StreamSession::InitMic(unsigned int channels, unsigned int rate)
{
	auto clear_mic_buffers = [this]() {
		if(mic_buf.buf)
		{
			free(mic_buf.buf);
			mic_buf.buf = nullptr;
		}
		{
			QMutexLocker locker(&mic_ring_mutex);
			mic_ring_buf.clear();
			mic_ring_read_pos = 0;
			mic_ring_write_pos = 0;
			mic_ring_fill = 0;
			mic_ring_drain_queued = false;
			mic_ring_overflow_logged = false;
		}
#if CHIAKI_GUI_ENABLE_SPEEX
		if(mic_resampler_buf)
		{
			free(mic_resampler_buf);
			mic_resampler_buf = nullptr;
		}
		if(echo_resampler_buf)
		{
			free(echo_resampler_buf);
			echo_resampler_buf = nullptr;
		}
		{
			QMutexLocker locker(&echo_to_cancel_mutex);
			echo_to_cancel.clear();
		}
#endif
	};

	if(audio_in)
	{
		SDL_CloseAudioDevice(audio_in);
		audio_in = 0;
	}

	clear_mic_buffers();

	mic_buf.current_byte = 0;
	int16_t mic_buf_size = channels * MICROPHONE_SAMPLES;
	mic_buf.size_bytes = mic_buf_size * sizeof(int16_t);
	mic_buf.buf = (int16_t*) calloc(mic_buf_size, sizeof(int16_t));
	if(!mic_buf.buf)
	{
		CHIAKI_LOGE(GetChiakiLog(), "Could not allocate memory for mic buf, aborting mic startup");
		return;
	}
	{
		QMutexLocker locker(&mic_ring_mutex);
		mic_ring_buf.resize((int)(mic_buf.size_bytes * 8));
		mic_ring_read_pos = 0;
		mic_ring_write_pos = 0;
		mic_ring_fill = 0;
		mic_ring_drain_queued = false;
		mic_ring_overflow_logged = false;
	}

#if CHIAKI_GUI_ENABLE_SPEEX
	if(speech_processing_enabled)
	{
		if(SDL_BuildAudioCVT(&mic_speex_cvt, AUDIO_S16SYS, 1, 48000, AUDIO_S16SYS, 2, 48000) < 0)
		{
			CHIAKI_LOGE(GetChiakiLog(), "Failed to build mic audio converter: %s", SDL_GetError());
			clear_mic_buffers();
			return;
		}
		mic_speex_cvt.len = mic_buf.size_bytes;
		mic_resampler_buf = (uint8_t*) calloc(mic_speex_cvt.len * mic_speex_cvt.len_mult, sizeof(uint8_t));
		if(!mic_resampler_buf)
		{
			CHIAKI_LOGE(GetChiakiLog(), "Mic resampler buf could not be created, aborting mic startup");
			clear_mic_buffers();
			return;
		}

		if(SDL_BuildAudioCVT(&echo_speex_cvt, AUDIO_S16SYS, 2, 48000, AUDIO_S16SYS, 1, 48000) < 0)
		{
			CHIAKI_LOGE(GetChiakiLog(), "Failed to build echo audio converter: %s", SDL_GetError());
			clear_mic_buffers();
			return;
		}
		echo_speex_cvt.len = mic_speex_cvt.len * mic_speex_cvt.len_ratio;
		echo_resampler_buf = (uint8_t*) calloc(echo_speex_cvt.len * echo_speex_cvt.len_mult, sizeof(uint8_t));
		if(!echo_resampler_buf)
		{
			CHIAKI_LOGE(GetChiakiLog(), "Echo resampler buf could not be created, aborting mic startup");
			clear_mic_buffers();
			return;
		}
	}
#endif

	SDL_AudioSpec spec = {0};
	spec.freq = rate;
	spec.channels = channels;
	spec.format = AUDIO_S16SYS;
	spec.samples = audio_buffer_size / 4;
	spec.callback = [](void *userdata, Uint8 *stream, int len) {
		auto s = static_cast<StreamSession*>(userdata);
		s->QueueMicData(stream, (size_t)len);
	};
	spec.userdata = this;

	SDL_AudioSpec obtained;
	audio_in = SDL_OpenAudioDevice(audio_in_device_name.isEmpty() ? nullptr : qUtf8Printable(audio_in_device_name), true, &spec, &obtained, false);
	if(!audio_in)
	{
		CHIAKI_LOGE(log.GetChiakiLog(), "Failed to open Microphone '%s': %s", qPrintable(audio_in_device_name), SDL_GetError());
		if(audio_in_device_name.isEmpty())
		{
			clear_mic_buffers();
			return;
		}
		audio_in_device_name.clear();
		audio_in = SDL_OpenAudioDevice(nullptr, true, &spec, &obtained, false);
		if(!audio_in)
		{
			CHIAKI_LOGE(log.GetChiakiLog(), "Failed to open default Microphone: %s", SDL_GetError());
			clear_mic_buffers();
			return;
		}
	}

	if(audio_in_device_name.isEmpty())
		audio_in_device_name = "Auto";

	if(obtained.format != spec.format || obtained.channels != spec.channels || obtained.freq != spec.freq)
		CHIAKI_LOGW(log.GetChiakiLog(),
			"Microphone '%s' opened with converted format %#x, %u channels @ %u Hz (requested %#x, %u channels @ %u Hz)",
			qPrintable(audio_in_device_name), obtained.format, obtained.channels, obtained.freq, spec.format, spec.channels, spec.freq);

	CHIAKI_LOGI(log.GetChiakiLog(), "Microphone '%s' opened with %u channels @ %u Hz, buffer size %u",
			qPrintable(audio_in_device_name), obtained.channels, obtained.freq, obtained.size);
}

void StreamSession::QueueMicData(const uint8_t *micdata, size_t micdata_size)
{
	bool schedule_drain = false;
	if(!mic_active.loadRelaxed())
		return;

	{
		QMutexLocker locker(&mic_ring_mutex);
		size_t capacity = (size_t)mic_ring_buf.size();
		if(capacity == 0 || micdata_size == 0)
			return;

		if(micdata_size >= capacity)
		{
			micdata += micdata_size - capacity;
			micdata_size = capacity;
			mic_ring_read_pos = 0;
			mic_ring_write_pos = 0;
			mic_ring_fill = 0;
		}
		else if(micdata_size > capacity - mic_ring_fill)
		{
			size_t bytes_to_drop = micdata_size - (capacity - mic_ring_fill);
			mic_ring_read_pos = (mic_ring_read_pos + bytes_to_drop) % capacity;
			mic_ring_fill -= bytes_to_drop;
			if(!mic_ring_overflow_logged)
			{
				CHIAKI_LOGW(log.GetChiakiLog(), "Mic ring buffer overflow, dropping stale captured audio");
				mic_ring_overflow_logged = true;
			}
		}

		size_t first_copy = qMin(micdata_size, capacity - mic_ring_write_pos);
		memcpy(mic_ring_buf.data() + mic_ring_write_pos, micdata, first_copy);
		if(micdata_size > first_copy)
			memcpy(mic_ring_buf.data(), micdata + first_copy, micdata_size - first_copy);
		mic_ring_write_pos = (mic_ring_write_pos + micdata_size) % capacity;
		mic_ring_fill += micdata_size;

		if(!mic_ring_drain_queued)
		{
			mic_ring_drain_queued = true;
			schedule_drain = true;
		}
	}

	if(schedule_drain)
	{
		QMetaObject::invokeMethod(this, [this]() {
			DrainMicRingBuffer();
		});
	}
}

void StreamSession::DrainMicRingBuffer()
{
	while(true)
	{
		QByteArray micdata;
		{
			QMutexLocker locker(&mic_ring_mutex);
			if(mic_ring_fill == 0)
			{
				mic_ring_drain_queued = false;
				mic_ring_overflow_logged = false;
				return;
			}

			size_t capacity = (size_t)mic_ring_buf.size();
			size_t chunk_size = qMin(mic_ring_fill, capacity - mic_ring_read_pos);
			micdata = QByteArray(mic_ring_buf.constData() + mic_ring_read_pos, (int)chunk_size);
			mic_ring_read_pos = (mic_ring_read_pos + chunk_size) % capacity;
			mic_ring_fill -= chunk_size;
		}

		if(!mic_active.loadRelaxed())
		{
			QMutexLocker locker(&mic_ring_mutex);
			mic_ring_drain_queued = false;
			mic_ring_buf.clear();
			mic_ring_read_pos = 0;
			mic_ring_write_pos = 0;
			mic_ring_fill = 0;
			mic_ring_overflow_logged = false;
			return;
		}

		ReadMic(micdata);
	}
}

#if CHIAKI_GUI_ENABLE_SPEEX
bool StreamSession::ProcessMicFrame(int16_t *echo_buf)
{
	if(!speech_processing_enabled)
	{
		chiaki_opus_encoder_frame(mic_buf.buf, &opus_encoder);
		return true;
	}

	SDL_AudioCVT cvt = mic_speex_cvt;
	cvt.len = mic_buf.size_bytes;
	cvt.buf = mic_resampler_buf;

	QByteArray echo_data;
	{
		QMutexLocker locker(&echo_to_cancel_mutex);
		if(!echo_to_cancel.isEmpty())
			echo_data = echo_to_cancel.dequeue();
	}

	if(!echo_data.isEmpty())
	{
		auto echo = reinterpret_cast<const int16_t *>(echo_data.constData());
		speex_echo_cancellation(echo_state, mic_buf.buf, echo, echo_buf);
		speex_preprocess_run(preprocess_state, echo_buf);
		memcpy(mic_resampler_buf, echo_buf, mic_buf.size_bytes);
	}
	else
	{
		speex_preprocess_run(preprocess_state, mic_buf.buf);
		memcpy(mic_resampler_buf, mic_buf.buf, mic_buf.size_bytes);
	}

	if(SDL_ConvertAudio(&cvt) != 0)
	{
		CHIAKI_LOGE(log.GetChiakiLog(), "Failed to resample mic audio: %s", SDL_GetError());
		return false;
	}

	chiaki_opus_encoder_frame(reinterpret_cast<int16_t *>(mic_resampler_buf), &opus_encoder);
	return true;
}
#endif

void StreamSession::ReadMic(const QByteArray &micdata)
{
	if(!mic_active.loadRelaxed())
		return;
#if CHIAKI_GUI_ENABLE_SPEEX
	QByteArray echo_buf_storage(mic_buf.size_bytes, 0);
	auto echo_buf = reinterpret_cast<int16_t *>(echo_buf_storage.data());
#endif
	const uint8_t *micdata_ptr = reinterpret_cast<const uint8_t *>(micdata.constData());
	size_t micdata_size = (size_t)micdata.size();
	uint32_t mic_bytes_left = mic_buf.size_bytes - mic_buf.current_byte;
	// Don't send mic data if muted
	if(muted)
		return;
	size_t bytes_read = micdata_size;
	if(bytes_read == 0)
		return;
	if(bytes_read < mic_bytes_left)
	{
		memcpy((uint8_t *)mic_buf.buf + mic_buf.current_byte, micdata_ptr, bytes_read);
		mic_buf.current_byte += bytes_read;
	}
	else
	{
		memcpy((uint8_t *)mic_buf.buf + mic_buf.current_byte, micdata_ptr, mic_bytes_left);
#if CHIAKI_GUI_ENABLE_SPEEX
		if(!ProcessMicFrame(echo_buf))
			return;
#else
	    chiaki_opus_encoder_frame(mic_buf.buf, &opus_encoder);
#endif
		bytes_read -= mic_bytes_left;
		uint32_t frames = bytes_read / mic_buf.size_bytes;
		for (int i = 0; i < frames; i++)
		{
			memcpy((uint8_t *)mic_buf.buf, micdata_ptr + mic_bytes_left + i * mic_buf.size_bytes, mic_buf.size_bytes);
#if CHIAKI_GUI_ENABLE_SPEEX
			if(!ProcessMicFrame(echo_buf))
				return;
#else
	    chiaki_opus_encoder_frame(mic_buf.buf, &opus_encoder);
#endif
		}
		mic_buf.current_byte = bytes_read % mic_buf.size_bytes;
		if(mic_buf.current_byte == 0)
			return;
		memcpy((uint8_t *)mic_buf.buf, micdata_ptr + mic_bytes_left + frames * mic_buf.size_bytes, mic_buf.current_byte);
	}
}
void StreamSession::InitHaptics()
{
	haptics_output = 0;
	haptics_buffer_size = 480; //10ms * number of ms delay configured
	haptics_resampler_buf = nullptr;
#ifdef Q_OS_LINUX
	// Haptics work most reliably with Pipewire, so try to use that if available
	SDL_SetHint("SDL_AUDIODRIVER", "pipewire");
#endif

#ifdef Q_OS_LINUX
	if (!strstr(SDL_GetCurrentAudioDriver(), "pipewire"))
	{
		CHIAKI_LOGW(
			log.GetChiakiLog(),
			"Haptics output is not using Pipewire, this may not work reliably. (was: '%s')",
			SDL_GetCurrentAudioDriver());
	}
#endif

	SDL_AudioCVT cvt;
	if(SDL_BuildAudioCVT(&haptics_cvt, AUDIO_S16SYS, 4, 3000, AUDIO_S16SYS, 4, 48000) < 0)
	{
		CHIAKI_LOGE(log.GetChiakiLog(), "Failed to build haptics audio converter: %s", SDL_GetError());
		return;
	}
	haptics_cvt.len = 240;  // 10 16bit stereo samples
	haptics_resampler_buf = (uint8_t*) calloc(haptics_cvt.len * haptics_cvt.len_mult, sizeof(uint8_t));
	if(!haptics_resampler_buf)
		CHIAKI_LOGE(log.GetChiakiLog(),"Haptics resampler buf could not be allocated");
}

void StreamSession::DisconnectHaptics()
{
	haptics_retry_generation++;
	if (this->haptics_output > 0)
	{
		SDL_CloseAudioDevice(haptics_output);
		this->haptics_output = 0;
	}
}

void StreamSession::ConnectRumbleHaptics()
{
	if(rumble_haptics_connected)
		return;
	rumble_haptics = {};
	rumble_haptics.reserve(20);
	connect(this, &StreamSession::RumbleHapticPushed, this, &StreamSession::QueueRumbleHaptics);
	auto rumble_haptics_interval = RUMBLE_HAPTICS_PACKETS_PER_RUMBLE * 10;
	auto rumble_haptics_timer = new QTimer(this);
	connect(rumble_haptics_timer, &QTimer::timeout, this, [this]{
		bool changed = false;
		uint32_t strength = 0;
		for(size_t i = 0; i < RUMBLE_HAPTICS_PACKETS_PER_RUMBLE; i++)
		{
			if(!rumble_haptics.isEmpty())
				strength += rumble_haptics.dequeue();
		}
		strength /= RUMBLE_HAPTICS_PACKETS_PER_RUMBLE;
		QMetaObject::invokeMethod(this, [this, strength]() {
			for(auto controller : controllers)
			{
#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
				if(haptics_handheld < 1 && (controller->IsHandheld() || (sdeck && controller->IsSteamVirtualUnmasked())))
#else
				if(haptics_handheld < 1 && controller->IsHandheld())
#endif
					continue;

				if(strength > 0 || rumble_haptics_on)
					controller->SetHapticRumble(strength, strength);
			}
		});
		rumble_haptics_on = strength > 0 ? true : false;
	});
	rumble_haptics_timer->start(rumble_haptics_interval);
	rumble_haptics_connected = true;
}

void StreamSession::QueueRumbleHaptics(uint16_t strength)
{
	if(!rumble_haptics_connected)
		return;
	rumble_haptics.enqueue(strength);
}

void StreamSession::ConnectHaptics()
{
	if (this->haptics_output > 0)
	{
		CHIAKI_LOGW(this->log.GetChiakiLog(), "Haptics already connected to an attached DualSense controller, ignoring additional controllers.");
		return;
	}
	if (!haptics_resampler_buf)
	{
		CHIAKI_LOGW(this->log.GetChiakiLog(), "Haptics resampler buf wasn't allocated, can't use haptics.");
		return;
	}
#ifdef Q_OS_MACOS
	CHIAKI_LOGW(this->log.GetChiakiLog(), "If haptics aren't working, please configure your DualSense audio device as quadrophonic in Applications/Utitilities/Audio Midi Setup on your Mac");
#endif
	SDL_AudioSpec want, have;
	SDL_zero(want);
	want.freq = 48000;
	want.format = AUDIO_S16SYS;
	want.channels = 4;
	want.samples = haptics_buffer_size;
	want.callback = NULL;

	const char *device_name = nullptr;
	for (int i=0; i < SDL_GetNumAudioDevices(0); i++)
	{
		device_name = SDL_GetAudioDeviceName(i, 0);
		if (!device_name || !strstr(device_name, DUALSENSE_AUDIO_DEVICE_NEEDLE))
		{
			continue;
		}
		haptics_output = SDL_OpenAudioDevice(device_name, 0, &want, &have, 0);
		if (haptics_output == 0)
		{
			CHIAKI_LOGE(log.GetChiakiLog(), "Could not open SDL Audio Device %s for haptics output: %s", device_name, SDL_GetError());
			continue;
		}
		SDL_PauseAudioDevice(haptics_output, 0);
		CHIAKI_LOGI(log.GetChiakiLog(), "Haptics Audio Device '%s' opened with %d channels @ %d Hz, buffer size %u (driver=%s)", device_name, have.channels, have.freq, have.size, SDL_GetCurrentAudioDriver());
		QMetaObject::invokeMethod(this, [this]() {
			const uint8_t clear_effect[10] = { 0 };
			for(auto controller : controllers)
			{
				if(controller->IsDualSense() || controller->IsDualSenseEdge())
					controller->SetTriggerEffects(0x05, clear_effect, 0x05, clear_effect);
			}
		});
		return;
	}
	CHIAKI_LOGW(log.GetChiakiLog(), "DualSense features were enabled and a DualSense is connected, but could not find the DualSense audio device!");
	return;
}

#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
void StreamSession::ConnectSdeckHaptics()
{
	if(!enable_steamdeck_haptics || !sdeck || sdeck_haptics_thread)
		return;

	qRegisterMetaType<haptic_packet_t>();
	sdeck_haptics_thread = new QThread(this);
	sdeck_haptics_worker = new SdeckHapticsWorker(sdeck, &sdeck_mutex, log.GetChiakiLog());
	sdeck_haptics_worker->moveToThread(sdeck_haptics_thread);
	connect(sdeck_haptics_thread, &QThread::started, sdeck_haptics_worker, [this] {
		if (!sdeck_haptics_worker->Start()) {
			QMetaObject::invokeMethod(this, [this] {
				StopSdeckHaptics();
			}, Qt::QueuedConnection);
		}
	});
	connect(this,
	        &StreamSession::SdeckHapticPushed,
	        sdeck_haptics_worker,
	        [this](haptic_packet_t packetl, haptic_packet_t packetr) {
		        if(sdeck_haptics_worker)
			        sdeck_haptics_worker->EnqueueHaptics(packetl, packetr);
	        },
	        Qt::QueuedConnection);
	sdeck_haptics_thread->start();
}

void StreamSession::StopSdeckHaptics()
{
	if(!sdeck_haptics_thread)
		return;
	QThread *thread = sdeck_haptics_thread;
	SdeckHapticsWorker *worker = sdeck_haptics_worker;
	if (worker) {
		QMetaObject::invokeMethod(worker, [worker, thread] {
			worker->Stop();
			delete worker;
			thread->quit();
		}, Qt::QueuedConnection);
	} else {
		thread->quit();
	}
	thread->wait();
	sdeck_haptics_thread = nullptr;
	sdeck_haptics_worker = nullptr;
	delete thread;
}
#endif

void StreamSession::PushAudioFrame(int16_t *og_buf, size_t samples_count)
{
	// A live stream gets the game sound whatever the volume here
	live::Engine::Get().PushGameAudio(og_buf, samples_count, static_cast<int>(audio_out_channels), static_cast<int>(audio_out_rate));
	ClipPieces().Audio(coplay::kClipGame, og_buf, samples_count, audio_out_channels, audio_out_rate, coplay::NowMs());
	if(!audio_out || !audio_volume)
		return;

	QByteArray buf((int)(samples_count * audio_out_sample_size), 0);

	// qDebug() << "Audio queue" << (SDL_GetQueuedAudioSize(audio_out) / audio_out_sample_size / samples_count) * 10 << "ms";
	// If the SDL queue runs away, drop the stale backlog and resume from the latest frame.
	if(SDL_GetQueuedAudioSize(audio_out) > 3 * audio_buffer_size)
	{
		CHIAKI_LOGW(log.GetChiakiLog(), "Audio queue exceeded latency threshold, clearing queued audio");
		SDL_ClearQueuedAudio(audio_out);
		QMutexLocker locker(&audio_out_ring_mutex);
		audio_out_ring_read_pos = 0;
		audio_out_ring_write_pos = 0;
		audio_out_ring_fill = 0;
		audio_out_overflow_logged = false;
	}
	if(audio_volume < SDL_MIX_MAXVOLUME)
		SDL_MixAudioFormat((uint8_t *)buf.data(), (uint8_t *)og_buf, AUDIO_S16SYS, buf.size(), audio_volume);
	else
		memcpy(buf.data(), og_buf, (size_t)buf.size());
#if CHIAKI_GUI_ENABLE_SPEEX
	// change samples to mono for processing with SPEEX
	if(echo_resampler_buf && speech_processing_enabled && !muted)
	{
		if(buf.size() != (int)(mic_buf.size_bytes * 2))
		{
			CHIAKI_LOGW(log.GetChiakiLog(),
				"Skipping echo reference frame with unexpected size %d, expected %u",
				buf.size(), mic_buf.size_bytes * 2);
			goto queue_audio;
		}
		SDL_AudioCVT cvt = echo_speex_cvt;
		cvt.len = mic_buf.size_bytes * 2;
		cvt.buf = echo_resampler_buf;
		memcpy(echo_resampler_buf, buf.constData(), mic_buf.size_bytes * 2);
		if(SDL_ConvertAudio(&cvt) != 0)
		{
			CHIAKI_LOGE(log.GetChiakiLog(), "Failed to resample echo audio: %s", SDL_GetError());
			return;
		}
		QByteArray echo_frame(reinterpret_cast<const char *>(echo_resampler_buf), cvt.len_cvt);
		QMutexLocker locker(&echo_to_cancel_mutex);
		if(echo_to_cancel.size() >= ECHO_QUEUE_MAX)
			echo_to_cancel.dequeue();
		echo_to_cancel.enqueue(echo_frame);
	}
#endif
queue_audio:
	QueueAudioOutData(buf);
}

void StreamSession::QueueAudioOutData(const QByteArray &audio_data)
{
	{
		QMutexLocker locker(&audio_out_ring_mutex);
		size_t capacity = (size_t)audio_out_ring_buf.size();
		size_t data_size = (size_t)audio_data.size();
		if(capacity == 0 || data_size == 0)
			return;

		const char *data = audio_data.constData();
		if(data_size >= capacity)
		{
			data += data_size - capacity;
			data_size = capacity;
			audio_out_ring_read_pos = 0;
			audio_out_ring_write_pos = 0;
			audio_out_ring_fill = 0;
		}
		else if(data_size > capacity - audio_out_ring_fill)
		{
			size_t bytes_to_drop = data_size - (capacity - audio_out_ring_fill);
			audio_out_ring_read_pos = (audio_out_ring_read_pos + bytes_to_drop) % capacity;
			audio_out_ring_fill -= bytes_to_drop;
			if(!audio_out_overflow_logged)
			{
				CHIAKI_LOGW(log.GetChiakiLog(), "Audio output ring overflow, dropping stale queued audio");
				audio_out_overflow_logged = true;
			}
		}

		size_t first_copy = qMin(data_size, capacity - audio_out_ring_write_pos);
		memcpy(audio_out_ring_buf.data() + audio_out_ring_write_pos, data, first_copy);
		if(data_size > first_copy)
			memcpy(audio_out_ring_buf.data(), data + first_copy, data_size - first_copy);
		audio_out_ring_write_pos = (audio_out_ring_write_pos + data_size) % capacity;
		audio_out_ring_fill += data_size;
	}

	{
		QMutexLocker lock(&audio_out_drain_mutex);
		audio_out_drain_requested = true;
	}
	audio_out_drain_wait.wakeOne();
}

void StreamSession::DrainAudioOutRingBuffer()
{
	const size_t target_queue_size = audio_buffer_size * 2;

	while(audio_out)
	{
		if(SDL_GetQueuedAudioSize(audio_out) > 3 * audio_buffer_size)
		{
			CHIAKI_LOGW(log.GetChiakiLog(), "Audio queue exceeded latency threshold, clearing queued audio");
			SDL_ClearQueuedAudio(audio_out);
			QMutexLocker locker(&audio_out_ring_mutex);
			audio_out_ring_read_pos = 0;
			audio_out_ring_write_pos = 0;
			audio_out_ring_fill = 0;
			audio_out_overflow_logged = false;
		}

		if(SDL_GetQueuedAudioSize(audio_out) >= target_queue_size)
			break;

		QByteArray audio_chunk;
		{
			QMutexLocker locker(&audio_out_ring_mutex);
			if(audio_out_ring_fill == 0)
			{
				audio_out_overflow_logged = false;
				return;
			}

			size_t capacity = (size_t)audio_out_ring_buf.size();
			size_t remaining_target = target_queue_size - SDL_GetQueuedAudioSize(audio_out);
			size_t chunk_size = qMin(audio_out_ring_fill, qMin(remaining_target, capacity - audio_out_ring_read_pos));
			audio_chunk = QByteArray(audio_out_ring_buf.constData() + audio_out_ring_read_pos, (int)chunk_size);
			audio_out_ring_read_pos = (audio_out_ring_read_pos + chunk_size) % capacity;
			audio_out_ring_fill -= chunk_size;
		}

		if(SDL_QueueAudio(audio_out, audio_chunk.constData(), (Uint32)audio_chunk.size()) < 0)
		{
			CHIAKI_LOGE(log.GetChiakiLog(), "Failed to queue audio frame: %s", SDL_GetError());
			SDL_ClearQueuedAudio(audio_out);
			break;
		}
	}
}

void StreamSession::StartAudioOutDrainThread()
{
	QMutexLocker lock(&audio_out_drain_mutex);
	if(audio_out_drain_thread_running)
		return;
	audio_out_drain_thread_running = true;
	audio_out_drain_requested = false;
	audio_out_drain_thread = QThread::create([this]() { AudioOutDrainThreadMain(); });
	audio_out_drain_thread->start();
}

void StreamSession::StopAudioOutDrainThread()
{
	QThread *thread = nullptr;
	{
		QMutexLocker lock(&audio_out_drain_mutex);
		if(!audio_out_drain_thread_running)
			return;
		audio_out_drain_thread_running = false;
		audio_out_drain_requested = true;
		thread = audio_out_drain_thread;
		audio_out_drain_thread = nullptr;
	}
	audio_out_drain_wait.wakeOne();
	if(thread)
	{
		thread->wait();
		delete thread;
	}
}

void StreamSession::AudioOutDrainThreadMain()
{
	audio_out_drain_mutex.lock();
	while(audio_out_drain_thread_running)
	{
		while(audio_out_drain_thread_running && !audio_out_drain_requested)
			audio_out_drain_wait.wait(&audio_out_drain_mutex);
		if(!audio_out_drain_thread_running)
			break;

		audio_out_drain_requested = false;
		audio_out_drain_mutex.unlock();

		while(true)
		{
			DrainAudioOutRingBuffer();

			bool has_pending_audio = false;
			{
				QMutexLocker locker(&audio_out_ring_mutex);
				has_pending_audio = audio_out && audio_out_ring_fill > 0;
			}
			if(!has_pending_audio)
				break;

			audio_out_drain_mutex.lock();
			if(!audio_out_drain_thread_running)
			{
				audio_out_drain_mutex.unlock();
				return;
			}
			audio_out_drain_wait.wait(&audio_out_drain_mutex, 4);
			if(!audio_out_drain_thread_running)
			{
				audio_out_drain_mutex.unlock();
				return;
			}
			audio_out_drain_requested = false;
			audio_out_drain_mutex.unlock();
		}

		audio_out_drain_mutex.lock();
	}
	audio_out_drain_mutex.unlock();
}

#ifdef Q_OS_MACOS
void StreamSession::SetMicAuthorization(Authorization authorization)
{
	switch(authorization)
	{
		case AUTHORIZED:
			mic_authorization = true;
			ToggleMute();
			break;
		case DENIED:
			CHIAKI_LOGE(GetChiakiLog(), "You have denied mic access. Please manually enable mic access in your System Preferences.");
			break;
		case RESTRICTED:
			CHIAKI_LOGE(GetChiakiLog(), "Access to the microphone is restricted. Please change your parental controls to allow enabling mic access if desired.");
			break;
	}
}
#endif

void StreamSession::PushHapticsFrame(uint8_t *buf, size_t buf_size)
{
	CoPlayOnHaptics(buf, buf_size);
	if(buf_size == 0)
	{
		CHIAKI_LOGW(log.GetChiakiLog(), "Received empty haptics frame");
		return;
	}

	if((buf_size % (2 * sizeof(int16_t))) != 0)
	{
		CHIAKI_LOGE(log.GetChiakiLog(), "Haptics audio has invalid size: %zu", buf_size);
		return;
	}

#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
	if(sdeck && haptics_handheld > 0 && enable_steamdeck_haptics)
	{
		if(ps5_rumble_intensity < 0 || haptic_override < 0.01)
			return;
		float intensity = haptic_override * rumble_multiplier;
		if(buf_size != 120)
		{
			CHIAKI_LOGE(log.GetChiakiLog(), "Haptic audio of incompatible size: %zu", buf_size);
			return;
		}
		int16_t amplitudel = 0, amplituder = 0;
		const size_t sample_size = 2 * sizeof(int16_t); // stereo samples
		haptic_packet_t packetl = {0}, packetr = {0};
		uint64_t timestamp = chiaki_time_now_monotonic_ms();
		packetl.timestamp = timestamp;
		packetr.timestamp = timestamp;
		size_t buf_count = buf_size / sample_size;
		for (size_t i = 0; i < buf_count; i++)
		{
			size_t cur = i * sample_size;
			memcpy(&amplitudel, buf + cur, sizeof(int16_t));
			int32_t adjustedl = (int32_t)amplitudel * intensity;
			adjustedl = (adjustedl > INT16_MAX) ? INT16_MAX : adjustedl;
			amplitudel = (adjustedl < INT16_MIN) ? INT16_MIN : adjustedl;
			packetl.haptic_packet[i] = amplitudel;
			memcpy(&amplituder, buf + cur + sizeof(int16_t), sizeof(int16_t));
			int32_t adjustedr = (int32_t)amplituder * intensity;
			adjustedr = (adjustedr > INT16_MAX) ? INT16_MAX : adjustedr;
			amplituder = (adjustedr < INT16_MIN) ? INT16_MIN : adjustedr;
			packetr.haptic_packet[i] = amplituder;
		}
		emit SdeckHapticPushed(packetl, packetr);
		return;
	}
#endif
	if((rumble_haptics_intensity != RumbleHapticsIntensity::Off) && haptics_output == 0)
	{
		int16_t amplitudel = 0, amplituder = 0;
		uint32_t suml = 0, sumr = 0;
		const size_t sample_size = 2 * sizeof(int16_t); // stereo samples

		size_t buf_count = buf_size / sample_size;
		for (size_t i = 0; i < buf_count; i++){
			size_t cur = i * sample_size;

			memcpy(&amplitudel, buf + cur, sizeof(int16_t));
			memcpy(&amplituder, buf + cur + sizeof(int16_t), sizeof(int16_t));
			suml += static_cast<uint32_t>(qFabs(amplitudel)) * 2;
			sumr += static_cast<uint32_t>(qFabs(amplituder)) * 2;
		}
		uint32_t temp_left = (suml / buf_count);
		uint32_t temp_right = (sumr / buf_count);
		uint16_t original_strength = (temp_left > temp_right) ? temp_left : temp_right;
		uint16_t left = 0;
		uint16_t right = 0;
		temp_left = (temp_left > HAPTIC_RUMBLE_MIN_STRENGTH) ? temp_left : 0;
		temp_right = (temp_right > HAPTIC_RUMBLE_MIN_STRENGTH) ? temp_right : 0;
		if(temp_left == 0 && temp_right == 0)
			return;
		switch(rumble_haptics_intensity)
		{
			case RumbleHapticsIntensity::VeryWeak:
				left = temp_left / 5;
				right = temp_right / 5;
				break;
			case RumbleHapticsIntensity::Weak:
				left = temp_left / 2;
				right = temp_right / 2;
				break;
			case RumbleHapticsIntensity::Normal:
				left = temp_left;
				right = temp_right;
				break;
			case RumbleHapticsIntensity::Strong:
				temp_left *= 2;
				temp_right *= 2;
				left = (temp_left > UINT16_MAX) ? UINT16_MAX : temp_left;
				right = (temp_right > UINT16_MAX) ? UINT16_MAX : temp_right;
				break;
			case RumbleHapticsIntensity::VeryStrong:
				temp_left *= 5;
				temp_right *= 5;
				left = (temp_left > UINT16_MAX) ? UINT16_MAX : temp_left;
				right = (temp_right > UINT16_MAX) ? UINT16_MAX : temp_right;
				break;
			default:
				left = temp_left;
				right = temp_right;
				break;
		}
		// Set minimum rumble value if above rumble min for controllers that shift up to 9 bits when rumbling
		left = ((left > 0 && left < (1 << 9)) ? (1 << 9) : left);
		right = ((right > 0 && right < (1 << 9)) ? (1 << 9) : right);
		uint16_t strength = (left > right) ? left : right;
		bool send_rumble_haptics = false;
		for(auto controller : controllers)
		{
#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
			if(haptics_handheld < 1 && (controller->IsHandheld() || (sdeck && controller->IsSteamVirtualUnmasked())))
#else
			if(haptics_handheld < 1 && controller->IsHandheld())
#endif
				continue;
			send_rumble_haptics = true;
		}
		if(send_rumble_haptics)
			emit RumbleHapticPushed(strength);
		return;
	}
	if(haptics_output == 0)
		return;
	if(ps5_rumble_intensity < 0)
		return;
	if(!haptics_resampler_buf)
	{
		CHIAKI_LOGE(log.GetChiakiLog(), "Haptics output is active without a resampler buffer");
		return;
	}
	SDL_AudioCVT cvt = haptics_cvt;
	cvt.len = buf_size * 2;
	cvt.buf = haptics_resampler_buf;
	// Remix to 4 channels
	if(haptic_override > 0.99 && haptic_override < 1.01)
	{
		for (int i=0; i < buf_size; i+=4)
		{
			SDL_memset(haptics_resampler_buf + i * 2, 0, 4);
			SDL_memcpy(haptics_resampler_buf + (i * 2) + 4, buf + i, 4);
		}
	}
	else
	{
		for (int i=0; i < buf_size; i+=4)
		{
			SDL_memset(haptics_resampler_buf + i * 2, 0, 4);
			SDL_memcpy(haptics_resampler_buf + (i * 2) + 4, buf + i, 4);
			int16_t amplitudel = (*reinterpret_cast<int16_t *>(haptics_resampler_buf + (i * 2) + 4));
			int32_t adjustedl = static_cast<int32_t>(amplitudel) * haptic_override;
			adjustedl = (adjustedl > INT16_MAX) ? INT16_MAX : adjustedl;
			amplitudel = (adjustedl < INT16_MIN) ? INT16_MIN : adjustedl;
			(*reinterpret_cast<int16_t *>(haptics_resampler_buf + (i * 2) + 4)) = amplitudel;
			int16_t amplituder = (*reinterpret_cast<int16_t *>(haptics_resampler_buf + (i * 2) + 6));
			int32_t adjustedr = static_cast<int32_t>(amplituder) * haptic_override;
			adjustedr = (adjustedr > INT16_MAX) ? INT16_MAX : adjustedr;
			amplituder = (adjustedr < INT16_MIN) ? INT16_MIN : adjustedr;
			(*reinterpret_cast<int16_t *>(haptics_resampler_buf + (i * 2) + 6)) = amplituder;
		}
	}
	// Resample to 48kHZ
	if (SDL_ConvertAudio(&cvt) != 0)
	{
		CHIAKI_LOGE(log.GetChiakiLog(), "Failed to resample haptics audio: %s", SDL_GetError());
		return;
	}

	// Keep at most 60 ms queued (haptics_buffer_size is 10 ms of 4-channel S16) so haptics
	// don't fall behind the game after a network stall
	const Uint32 haptics_most_queued = static_cast<Uint32>(haptics_buffer_size * 4 * sizeof(int16_t) * 6);
	if (SDL_GetQueuedAudioSize(haptics_output) > haptics_most_queued)
		SDL_ClearQueuedAudio(haptics_output);

	if (SDL_QueueAudio(haptics_output, cvt.buf, cvt.len_cvt) < 0)
	{
		CHIAKI_LOGE(log.GetChiakiLog(), "Failed to submit haptics audio to device: %s", SDL_GetError());
		return;
	}
}

void StreamSession::Event(ChiakiEvent *event)
{
	if(event->type == CHIAKI_EVENT_QUIT)
	{
		// A session that CheckVideoStalled() ended was lost, not stopped
		if(video_stalled && !stop_requested && !chiaki_quit_reason_is_error(event->quit.reason))
		{
			event->quit.reason = CHIAKI_QUIT_REASON_STREAM_CONNECTION_UNKNOWN;
			event->quit.reason_str = "The console stopped sending video";
		}
		// Lost rather than ended: whoever owns the session may get it back (see ReconnectWanted()),
		// and the guests of a shared one are told to wait. A session that never connected is only
		// worth another try if it is itself an attempt to get one back.
		reconnect_wanted = (restart_requested && !stop_requested) || (console_auto_reconnect && !stop_requested
			&& (connected || reconnect_attempt)
			&& chiaki_quit_reason_is_error(event->quit.reason)
			&& event->quit.reason != CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_VERSION_MISMATCH);
	}
	CoPlayOnEvent(event);
	switch(event->type)
	{
		case CHIAKI_EVENT_CONNECTED:
			connect_timer.invalidate();
			last_video_ms = chiaki_time_now_monotonic_ms();
			connected = true;
			emit ConnectedChanged();
			break;
		case CHIAKI_EVENT_QUIT:
			// The session's own retries are for the first connection; an attempt to get a lost
			// session back is repeated by whoever started it
			// Not for what another try cannot change: the console speaks another version (the
			// session has already asked again with that one), or does not know this account.
			if(HasConsole() && !connected && !reconnect_attempt && !holepunch_session && chiaki_quit_reason_is_error(event->quit.reason)
				&& event->quit.reason != CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_VERSION_MISMATCH
				&& event->quit.reason != CHIAKI_QUIT_REASON_PSN_REGIST_FAILED
				&& !stop_requested
				&& connect_timer.elapsed() < SESSION_RETRY_SECONDS * 1000)
			{
				// This runs on the thread of the attempt that failed, which ends right after
				QTimer::singleShot(SESSION_RETRY_PAUSE_MS, this, &StreamSession::RetryStart);
				return;
			}
			// The object may stay around for a while (see QmlBackend), with nothing to send to
			mic_active.storeRelaxed(false);
			connected = false;
			emit ConnectedChanged();
			emit SessionQuit(event->quit.reason, event->quit.reason_str ? QString::fromUtf8(event->quit.reason_str) : QString());
			break;
		case CHIAKI_EVENT_REGIST:
			emit AutoRegistSucceeded(event->host);
			break;
		case CHIAKI_EVENT_LOGIN_PIN_REQUEST:
			emit LoginPINRequested(event->login_pin_request.pin_incorrect);
			break;
		case CHIAKI_EVENT_HOLEPUNCH:
			emit DataHolepunchProgress(event->data_holepunch.finished);
			break;
		case CHIAKI_EVENT_NICKNAME_RECEIVED:
			emit NicknameReceived(event->server_nickname);
			break;
		case CHIAKI_EVENT_RUMBLE: {
			if(ps5_rumble_intensity < 0)
				return;
			uint8_t left = event->rumble.left;
			uint8_t right = event->rumble.right;
			uint8_t left_adj = left * rumble_multiplier;
			uint8_t right_adj = right * rumble_multiplier;
			QMetaObject::invokeMethod(this, [this, left, right, left_adj, right_adj]() {
				for(auto controller : controllers)
				{
					// A game computer: a controller here with a player of its own rumbles as that player
					if(GcSeated(controller))
						continue;
#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
					if(haptics_handheld < 1 && (controller->IsHandheld() || (sdeck && controller->IsSteamVirtualUnmasked())))
#else
					if(haptics_handheld < 1 && controller->IsHandheld())
#endif
						continue;
					if(controller->IsDualSense() || controller->IsDualSenseEdge())
						controller->SetRumble(left, right);
					else
						controller->SetRumble(left_adj, right_adj);
				}
			});
			break;
		}
		case CHIAKI_EVENT_LED_COLOR: {
			memcpy(led_color, event->led_state, 3);
			uint8_t led_state[3];
			memcpy(led_state, led_color, 3);
			QMetaObject::invokeMethod(this, [this, led_state]() {
				for(auto controller : controllers)
					controller->ChangeLEDColor(led_state);
			});
			break;
		}
		case CHIAKI_EVENT_PLAYER_INDEX: {
			player_index = event->player_index;
			QMetaObject::invokeMethod(this, [this]() {
				for(auto controller : controllers)
					controller->ChangePlayerIndex(player_index);
			});
			break;
		}
		case CHIAKI_EVENT_VIDEO_FEC_FAILURE: {
			if(event->video_fec_failure.idr_request_sent)
			{
				CHIAKI_LOGW(log.GetChiakiLog(), "Video FEC failure, waiting for requested IDR");
			}
			else
			{
				CHIAKI_LOGW(log.GetChiakiLog(), "Video FEC failure, retrying IDR request after send failure");
				RequestIDR();
			}
			emit FecFailure();
			break;
		}
		case CHIAKI_EVENT_MOTION_RESET: {
			QMetaObject::invokeMethod(this, [this]() {
				for(auto controller : controllers)
					controller->resetMotionControls();
			});
#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
			if(sdeck)
			{
				chiaki_accel_new_zero_set_active(&sdeck_accel_zero, sdeck_real_accel.accel_x, sdeck_real_accel.accel_y, sdeck_real_accel.accel_z, false);
				chiaki_orientation_tracker_init(&sdeck_orient_tracker);
				chiaki_orientation_tracker_update(
					&sdeck_orient_tracker, sdeck_state.gyro_x, sdeck_state.gyro_y, sdeck_state.gyro_z,
					sdeck_real_accel.accel_x, sdeck_real_accel.accel_y, sdeck_real_accel.accel_z, &sdeck_accel_zero, false, chiaki_time_now_monotonic_us());
				chiaki_orientation_tracker_apply_to_controller_state(&sdeck_orient_tracker, &sdeck_state);
			}
#endif
#if CHIAKI_GUI_ENABLE_SETSU
			chiaki_accel_new_zero_set_active(&setsu_accel_zero, setsu_real_accel.accel_x, setsu_real_accel.accel_y, setsu_real_accel.accel_z, false);
			chiaki_orientation_tracker_init(&orient_tracker);
			chiaki_orientation_tracker_update(
				&orient_tracker, setsu_state.gyro_x, setsu_state.gyro_y, setsu_state.gyro_z,
				setsu_real_accel.accel_x, setsu_real_accel.accel_y, setsu_real_accel.accel_z, &setsu_accel_zero, false, chiaki_time_now_monotonic_us());
			chiaki_orientation_tracker_apply_to_controller_state(&orient_tracker, &setsu_state);
#endif
			break;
		}
		case CHIAKI_EVENT_HAPTIC_INTENSITY: {
			switch(event->intensity)
			{
				case Off: {
					ps5_rumble_intensity = -1;
					rumble_multiplier = 0;
					break;
				}
				case Strong: {
					ps5_rumble_intensity = 0x00;
					rumble_multiplier = 1.0;
					break;
				}
				case Weak: {
					ps5_rumble_intensity = 0x03;
					rumble_multiplier = 0.33;
					break;
				}
				case Medium: {
					ps5_rumble_intensity = 0x02;
					rumble_multiplier = 0.5;
					break;
				}
			}
			uint8_t trigger_intensity = (ps5_trigger_intensity < 0) ? 0xF0 : ps5_trigger_intensity;
			uint8_t rumble_intensity = (ps5_rumble_intensity < 0) ? 0x0F : ps5_rumble_intensity;
			emit DualSenseIntensityChanged(trigger_intensity | rumble_intensity);
			break;
		}
		case CHIAKI_EVENT_TRIGGER_INTENSITY: {
			switch(event->intensity)
			{
				case Off: {
					ps5_trigger_intensity = -1;
					break;
				}
				case Strong: {
					ps5_trigger_intensity = 0x00;
					break;
				}
				case Weak: {
					ps5_trigger_intensity = 0x90;
					break;
				}
				case Medium: {
					ps5_trigger_intensity = 0x60;
					break;
				}
			}
			uint8_t trigger_intensity = (ps5_trigger_intensity < 0) ? 0xF0 : ps5_trigger_intensity;
			uint8_t rumble_intensity = (ps5_rumble_intensity < 0) ? 0x0F : ps5_rumble_intensity;
			emit DualSenseIntensityChanged(trigger_intensity | rumble_intensity);
			break;
		}
		case CHIAKI_EVENT_TRIGGER_EFFECTS: {
			if(ps5_trigger_intensity < 0)
				return;
			uint8_t type_left = event->trigger_effects.type_left;
			uint8_t data_left[10];
			memcpy(data_left, event->trigger_effects.left, 10);
			uint8_t data_right[10];
			memcpy(data_right, event->trigger_effects.right, 10);
			uint8_t type_right = event->trigger_effects.type_right;
			QMetaObject::invokeMethod(this, [this, type_left, data_left, type_right, data_right]() {
				for(auto controller : controllers)
					controller->SetTriggerEffects(type_left, data_left, type_right, data_right);
			});
			break;
		}
		default:
			break;
	}
}

#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
void StreamSession::HandleSDeckEvent(SDeckEvent *event)
{
	if(!sdeck)
	{
		CHIAKI_LOGI(GetChiakiLog(), "Steam Deck was disconnected! Skipping stale events...\n");
		return;
	}
	// right now only one event, use switch here for more in the future
	switch(event->type)
	{
		case SDECK_EVENT_MOTION:
			if(!vertical_sdeck)
			{
				chiaki_accel_new_zero_set_active(&sdeck_real_accel, event->motion.accel_x,
				event->motion.accel_y, event->motion.accel_z, true);
				chiaki_orientation_tracker_update(&sdeck_orient_tracker,
					event->motion.gyro_x, event->motion.gyro_y, event->motion.gyro_z,
					event->motion.accel_x, event->motion.accel_y, event->motion.accel_z,
					&sdeck_accel_zero, false, chiaki_time_now_monotonic_us());
			}
			else // swap y with z axis to use roll instead of yaw
			{
				// use calculated orient
				chiaki_accel_new_zero_set_active(&sdeck_real_accel, event->motion.accel_x,
				-event->motion.accel_z, event->motion.accel_y, true);
				chiaki_orientation_tracker_update(&sdeck_orient_tracker,
					event->motion.gyro_x, -event->motion.gyro_z, event->motion.gyro_y,
					event->motion.accel_x, -event->motion.accel_z, event->motion.accel_y,
					&sdeck_accel_zero, false, chiaki_time_now_monotonic_us());
			}
			sdeck_orient_dirty = true;
			break;
		case SDECK_EVENT_GYRO_ENABLE:
			if(event->enabled)
				CHIAKI_LOGI(GetChiakiLog(), "Gyro enabled for Steam Deck");
			else
				CHIAKI_LOGE(GetChiakiLog(), "Gyro could not be enabled for Steam Deck");
			break;
	}
}
#endif

void StreamSession::CantDisplayMessage(bool cant_display)
{
	this->cant_display = cant_display;
	emit CantDisplayChanged(cant_display);
}

#if CHIAKI_GUI_ENABLE_SETSU
void StreamSession::HandleSetsuEvent(SetsuEvent *event)
{
	if(!setsu)
		return;
	switch(event->type)
	{
		case SETSU_EVENT_DEVICE_ADDED:
			switch(event->dev_type)
			{
				case SETSU_DEVICE_TYPE_TOUCHPAD:
					// connect all the touchpads!
					if(setsu_connect(setsu, event->path, event->dev_type))
						CHIAKI_LOGI(GetChiakiLog(), "Connected Setsu Touchpad Device %s", event->path);
					else
						CHIAKI_LOGE(GetChiakiLog(), "Failed to connect to Setsu Touchpad Device %s", event->path);
					break;
				case SETSU_DEVICE_TYPE_MOTION:
					// connect only one motion since multiple make no sense
					if(setsu_motion_device)
					{
						CHIAKI_LOGI(GetChiakiLog(), "Setsu Motion Device %s detected there is already one connected",
								event->path);
						break;
					}
					setsu_motion_device = setsu_connect(setsu, event->path, event->dev_type);
					if(setsu_motion_device)
						CHIAKI_LOGI(GetChiakiLog(), "Connected Setsu Motion Device %s", event->path);
					else
						CHIAKI_LOGE(GetChiakiLog(), "Failed to connect to Setsu Motion Device %s", event->path);
					break;
			}
			break;
		case SETSU_EVENT_DEVICE_REMOVED:
			switch(event->dev_type)
			{
				case SETSU_DEVICE_TYPE_TOUCHPAD:
					CHIAKI_LOGI(GetChiakiLog(), "Setsu Touchpad Device %s disconnected", event->path);
					for(auto it=setsu_ids.begin(); it!=setsu_ids.end();)
					{
						if(it.key().first == event->path)
						{
							chiaki_controller_state_stop_touch(&setsu_state, it.value());
							setsu_ids.erase(it++);
						}
						else
							it++;
					}
					SendFeedbackState();
					break;
				case SETSU_DEVICE_TYPE_MOTION:
					if(!setsu_motion_device || strcmp(setsu_device_get_path(setsu_motion_device), event->path))
						break;
					CHIAKI_LOGI(GetChiakiLog(), "Setsu Motion Device %s disconnected", event->path);
					setsu_motion_device = nullptr;
					chiaki_orientation_tracker_init(&orient_tracker);
					orient_dirty = true;
					break;
			}
			break;
		case SETSU_EVENT_TOUCH_DOWN:
			break;
		case SETSU_EVENT_TOUCH_UP:
			for(auto it=setsu_ids.begin(); it!=setsu_ids.end(); it++)
			{
				if(it.key().first == setsu_device_get_path(event->dev) && it.key().second == event->touch.tracking_id)
				{
					chiaki_controller_state_stop_touch(&setsu_state, it.value());
					setsu_ids.erase(it);
					break;
				}
			}
			SendFeedbackState();
			break;
		case SETSU_EVENT_TOUCH_POSITION: {
			QPair<QString, SetsuTrackingId> k =  { setsu_device_get_path(event->dev), event->touch.tracking_id };
			auto it = setsu_ids.find(k);
			if(it == setsu_ids.end())
			{
				int8_t cid = chiaki_controller_state_start_touch(&setsu_state, event->touch.x, event->touch.y);
				if(cid >= 0)
					setsu_ids[k] = (uint8_t)cid;
				else
					break;
			}
			else
				chiaki_controller_state_set_touch_pos(&setsu_state, it.value(), event->touch.x, event->touch.y);
			SendFeedbackState();
			break;
		}
		case SETSU_EVENT_BUTTON_DOWN:
			setsu_state.buttons |= CHIAKI_CONTROLLER_BUTTON_TOUCHPAD;
			break;
		case SETSU_EVENT_BUTTON_UP:
			setsu_state.buttons &= ~CHIAKI_CONTROLLER_BUTTON_TOUCHPAD;
			break;
		case SETSU_EVENT_MOTION:
			chiaki_accel_new_zero_set_active(&sdeck_real_accel, event->motion.accel_x,
			event->motion.accel_y, event->motion.accel_z, true);
			chiaki_orientation_tracker_update(&orient_tracker,
					event->motion.gyro_x, event->motion.gyro_y, event->motion.gyro_z,
					event->motion.accel_x, event->motion.accel_y, event->motion.accel_z,
					&setsu_accel_zero, false, event->motion.timestamp);
			orient_dirty = true;
			break;
	}
}
#endif

ChiakiErrorCode StreamSession::InitiatePsnConnection(QString psn_token)
{
	ChiakiLog *log = GetChiakiLog();
	holepunch_session = chiaki_holepunch_session_init(psn_token.toUtf8().constData(), log);
	if(!holepunch_session)
	{
		CHIAKI_LOGE(log, "!! Failed to initialize session");
		return CHIAKI_ERR_MEMORY;
	}
	chiaki_holepunch_session_force_port_guessing(
			holepunch_session,
			port_guessing_enabled);
	chiaki_holepunch_session_set_port_guessing_ports(
				holepunch_session,
				port_guess_count);
	chiaki_holepunch_session_set_port_guessing_socks(
			holepunch_session,
			port_guess_socket_count);
	return CHIAKI_ERR_SUCCESS;
}

ChiakiErrorCode StreamSession::ConnectPsnConnection(QString duid, bool ps5)
{
	ChiakiLog *log = GetChiakiLog();
	if(ps5)
		CHIAKI_LOGI(log, "Duid: %s", duid.toUtf8().constData());
	size_t duid_len = duid.size();
	size_t duid_bytes_len = duid_len / 2;
	size_t duid_bytes_lenr = duid_bytes_len;
	uint8_t duid_bytes[duid_bytes_len];
	memset(duid_bytes, 0, duid_bytes_len);
	parse_hex(duid_bytes, &duid_bytes_lenr, duid.toUtf8().constData(), duid_len);
	if(duid_bytes_len != duid_bytes_lenr)
	{
		CHIAKI_LOGE(log, "Couldn't convert duid string to bytes got size mismatch");
		return CHIAKI_ERR_INVALID_DATA;
	}
	ChiakiHolepunchConsoleType console_type = ps5 ? CHIAKI_HOLEPUNCH_CONSOLE_TYPE_PS5 : CHIAKI_HOLEPUNCH_CONSOLE_TYPE_PS4;
	ChiakiErrorCode err = chiaki_holepunch_upnp_discover(holepunch_session);
	if(err != CHIAKI_ERR_SUCCESS)
	{
		CHIAKI_LOGE(log, "!! Failed to run upnp discover");
		return err;
	}
	err = chiaki_holepunch_session_create(holepunch_session);
	if (err != CHIAKI_ERR_SUCCESS)
	{
		CHIAKI_LOGE(log, "!! Failed to create session");
		return err;
	}
	CHIAKI_LOGI(log, ">> Created session");
	err = holepunch_session_create_offer(holepunch_session);
	if (err != CHIAKI_ERR_SUCCESS)
	{
		CHIAKI_LOGE(log, "!! Failed to create offer msg for ctrl connection");
		return err;
	}
	CHIAKI_LOGI(log, ">> Created offer msg for ctrl connection");
	err = chiaki_holepunch_session_start(holepunch_session, duid_bytes, console_type);
	if (err != CHIAKI_ERR_SUCCESS)
	{
		CHIAKI_LOGE(log, "!! Failed to start session");
		return err;
	}
	CHIAKI_LOGI(log, ">> Started session");

	err = chiaki_holepunch_session_punch_hole(holepunch_session, CHIAKI_HOLEPUNCH_PORT_TYPE_CTRL);
	if (err != CHIAKI_ERR_SUCCESS)
	{
		CHIAKI_LOGE(log, "!! Failed to punch hole for control connection.");
		return err;
	}
	CHIAKI_LOGI(log, ">> Punched hole for control connection!");
	return err;
}

void StreamSession::CancelPsnConnection(bool stop_thread)
{
	chiaki_holepunch_main_thread_cancel(holepunch_session, stop_thread);
}

void StreamSession::TriggerFfmpegFrameAvailable()
{
	emit FfmpegFrameAvailable();
	if(!HasConsole())
		return;
	if(measured_bitrate != session.stream_connection.measured_bitrate)
	{
		measured_bitrate = session.stream_connection.measured_bitrate;
		emit MeasuredBitrateChanged();
	}
}

bool StreamSession::RequestIDR()
{
	if(IsCoPlayGuest())
		return false; // the client asks the host on its own when it needs one
	if(pc_source)
	{
		if(gc_remote)
		{
			if(!gc_client)
				return false;
			gc_client->RequestKeyframe();
			return true;
		}
		if(!pc_capture)
			return false;
		pc_capture->RequestKeyframe();
		return true;
	}
	if(asleep_room)
		return false;
	ChiakiErrorCode err = chiaki_session_request_idr(&session);
	if(err == CHIAKI_ERR_SUCCESS)
	{
		if(session.stream_connection.video_receiver)
			chiaki_video_receiver_set_waiting_for_idr(session.stream_connection.video_receiver, true);
		return true;
	}
	CHIAKI_LOGW(log.GetChiakiLog(), "StreamSession failed to request IDR frame: %s", chiaki_error_string(err));
	return false;
}

class StreamSessionPrivate
{
	public:
		static void InitAudio(StreamSession *session, uint32_t channels, uint32_t rate)
		{
			QMetaObject::invokeMethod(session, "InitAudio", Qt::ConnectionType::BlockingQueuedConnection, Q_ARG(unsigned int, channels), Q_ARG(unsigned int, rate));
		}

		static void InitMic(StreamSession *session, uint32_t channels, uint32_t rate)
		{
			QMetaObject::invokeMethod(session, "InitMic", Qt::ConnectionType::BlockingQueuedConnection, Q_ARG(unsigned int, channels), Q_ARG(unsigned int, rate));
		}

		static void PushAudioFrame(StreamSession *session, int16_t *buf, size_t samples_count)	{ session->PushAudioFrame(buf, samples_count); }
		static void PushHapticsFrame(StreamSession *session, uint8_t *buf, size_t buf_size)	{ session->PushHapticsFrame(buf, buf_size); }
#ifdef Q_OS_MACOS
		static void SetMicAuthorization(StreamSession *session, Authorization authorization)                 { session->SetMicAuthorization(authorization); }
#endif
		static void CantDisplayMessage(StreamSession *session, bool cant_display)	{session->CantDisplayMessage(cant_display); }
		static void Event(StreamSession *session, ChiakiEvent *event)							{ session->Event(event); }
#if CHIAKI_GUI_ENABLE_SETSU
		static void HandleSetsuEvent(StreamSession *session, SetsuEvent *event)					{ session->HandleSetsuEvent(event); }
#endif
#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
		static void HandleSDeckEvent(StreamSession *session, SDeckEvent *event)					{ session->HandleSDeckEvent(event); }
#endif
		static void TriggerFfmpegFrameAvailable(StreamSession *session)							{ session->TriggerFfmpegFrameAvailable(); }
};

static void AudioSettingsCb(uint32_t channels, uint32_t rate, void *user)
{
	auto session = reinterpret_cast<StreamSession *>(user);
	StreamSessionPrivate::InitAudio(session, channels, rate);
}

static void AudioFrameCb(int16_t *buf, size_t samples_count, void *user)
{
	auto session = reinterpret_cast<StreamSession *>(user);
	StreamSessionPrivate::PushAudioFrame(session, buf, samples_count);
}

#ifdef Q_OS_MACOS
static void MacMicRequestCb(Authorization authorization, void *user)
{
	auto session = reinterpret_cast<StreamSession *>(user);
	StreamSessionPrivate::SetMicAuthorization(session, authorization);
}
#endif

static void HapticsFrameCb(uint8_t *buf, size_t buf_size, void *user)
{
	auto session = reinterpret_cast<StreamSession *>(user);
	StreamSessionPrivate::PushHapticsFrame(session, buf, buf_size);
}

static void CantDisplayCb(void *user, bool cant_display)
{
	auto session = reinterpret_cast<StreamSession *>(user);
	StreamSessionPrivate::CantDisplayMessage(session, cant_display);
}

static void EventCb(ChiakiEvent *event, void *user)
{
	auto session = reinterpret_cast<StreamSession *>(user);
	StreamSessionPrivate::Event(session, event);
}

#if CHIAKI_GUI_ENABLE_SETSU
static void SessionSetsuCb(SetsuEvent *event, void *user)
{
	auto session = reinterpret_cast<StreamSession *>(user);
	StreamSessionPrivate::HandleSetsuEvent(session, event);
}
#endif

#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
static void SessionSDeckCb(SDeckEvent *event, void *user)
{
	auto session = reinterpret_cast<StreamSession *>(user);
	StreamSessionPrivate::HandleSDeckEvent(session, event);
}
#endif

static void FfmpegFrameCb(ChiakiFfmpegDecoder *decoder, void *user)
{
	auto session = reinterpret_cast<StreamSession *>(user);
	StreamSessionPrivate::TriggerFfmpegFrameAvailable(session);
}
