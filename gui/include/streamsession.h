// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_STREAMSESSION_H
#define CHIAKI_STREAMSESSION_H

#include <chiaki/session.h>
#include <chiaki/opusdecoder.h>
#include <chiaki/opusencoder.h>
#include <chiaki/ffmpegdecoder.h>

#if CHIAKI_LIB_ENABLE_PI_DECODER
#include <chiaki/pidecoder.h>
#endif

#if CHIAKI_GUI_ENABLE_SETSU
#include <setsu.h>
#include <chiaki/orientation.h>
#endif

#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
#include <sdeck.h>
#include <chiaki/orientation.h>
#endif

// Using Q_OS_MACOS instead of __APPLE__ doesn't work for the necessary enums to be included
#ifdef __APPLE__
#include <macMicPermission.h>
#endif

#include "exception.h"
#include "sessionlog.h"
#include "controllermanager.h"
#include "settings.h"
#include "streamstats.h"
#include "viewerqueuehost.h"

#include <coplay/weaknote.h>

#include <array>
#include <atomic>
#include <memory>

#include <QObject>

#include <mutex>
#include <thread>

#include <map>
#include <QVariantList>
#include <QJsonArray>
#include <QJsonObject>
#include <QImage>
#include <QMouseEvent>
#include <QMutex>
#include <QTimer>
#include <QQueue>
#include <QElapsedTimer>
#include <QThread>
#include <QWaitCondition>
#include <QAtomicInteger>
#include <QPointer>
#include <QSet>
#if CHIAKI_GUI_ENABLE_SPEEX
#include <QQueue>
#include <speex/speex_echo.h>
#include <speex/speex_preprocess.h>
#endif

class QKeyEvent;
class Settings;
class KeyMouse;
class FriendsClient;

class PcCapture;
class PcInput;
class QEvent;
namespace coplay { enum class VideoCodec : uint8_t; struct ClipNews; struct KeyMouseUpdate; struct KeyMouseState; class DesktopPointer; }
class PcPortal;
class VirtualPads;
namespace coplay { class GameComputerClient; struct GcStatus; struct GcHdrMeta; struct PadState; struct GcPadFeedback; struct GcGame; }
class VoiceChat;
class GameNight;
struct AVFrame;
namespace coplay { class Client; class Host; struct ClientConfig; struct Invite; enum class DisconnectReason; struct ChatMessage; struct ChatEmbed; struct BlobRef; struct ChatMarks; }
namespace coplay { struct HostConfig; struct HostCallbacks; struct ClientCallbacks; struct MusicControl; struct Emote; struct QueueControl; }
struct CoPlayState;
namespace coplay { struct HostMemory; enum class NewKeyFor : uint8_t; }
struct CoPlayChatState;
struct CoPlayRejoin;

class ChiakiException: public Exception
{
	public:
		explicit ChiakiException(const QString &msg) : Exception(msg) {};
};

#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
typedef struct haptic_packet_t
{
   	int16_t haptic_packet[30];
    uint64_t timestamp;
} haptic_packet_t;

class SdeckHapticsWorker;
#endif

	struct StreamSessionConnectInfo
	{
		Settings *settings;
		Decoder decoder;
		QString hw_decoder;
		AVBufferRef *hw_device_ctx;
		QString audio_out_device;
		QString audio_in_device;
		uint32_t log_level_mask;
		bool log_sanitize = true;
		QString log_file;
		ChiakiTarget target;
		QString host;
		QString nickname;
		QByteArray regist_key;
		QByteArray morning;
		QString initial_login_pin;
		ChiakiConnectVideoProfile video_profile;
		double packet_loss_max;
		unsigned int audio_buffer_size;
		int audio_volume;
		bool fullscreen;
		bool zoom;
		bool stretch;
		bool enable_keyboard;
		bool keyboard_controller_enabled;
		bool mouse_touch_enabled;
		bool enable_dualsense;
		bool auto_regist;
		float haptic_override;
		ChiakiDisableAudioVideo audio_video_disabled;
		RumbleHapticsIntensity rumble_haptics_intensity;
		bool buttons_by_pos;
		bool enable_idr_on_fec_failure;
		bool start_mic_unmuted;
		bool port_guessing_enabled;
		int port_guess_count;
		int port_guess_socket_count;
#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
		bool vertical_sdeck;
		bool enable_steamdeck_haptics;
#endif
#if CHIAKI_GUI_ENABLE_SPEEX
		bool speech_processing_enabled;
		int32_t noise_suppress_level;
		int32_t echo_suppress_level;
#endif
		QString duid;
		QString psn_token;
		QString psn_account_id;
		uint16_t dpad_touch_increment;
		uint dpad_touch_shortcut1;
		uint dpad_touch_shortcut2;
		uint dpad_touch_shortcut3;
		uint dpad_touch_shortcut4;

		// Play Together. Sharing our own console session with guests:
		bool coplay_host_enabled = false;
		int coplay_port = 0;
		QString coplay_secret;
		QString coplay_name;
		QString coplay_address;
		/** The relay's link with its access key; empty for none (coplay/relay.h). */
		QString coplay_relay;
		/** It is the project's relay: if it turns the host away, the session goes on without it. */
		bool coplay_relay_project = false;
		/** The most that relay asks to be sent for each guest, in kbit/s (Settings::GetCoPlayRelayMaxKbps()); 0: no limit. */
		uint32_t coplay_relay_max_kbps = 0;
		QString coplay_stun_server;
		QString coplay_meet_server;
		/** Guests may put the console to sleep when they leave. */
		bool coplay_guests_may_sleep = false;
		/** Hosting a console: the room stays while it sleeps, and guests may wake it. */
		bool coplay_keep_room_asleep = false;
		/** How many friends may join at the same time. */
		int coplay_max_guests = 4;
		/** A public room: listed for everybody, with a key of its own (coplay_secret is that one). */
		bool coplay_public = false;
		/** It was one until the project's relay turned it away: private since, with a key that is not the private sessions'. */
		bool coplay_was_public = false;
		QString coplay_room_title;
		QString coplay_room_lang;
		/** Send a small picture of the game to the list now and then (off in streamer mode). */
		bool coplay_room_preview = false;
		/** The game the console runs, as the host's discovery last saw it; may be empty. */
		QString coplay_room_game;
		QString coplay_room_title_id;
		/** Who gets in, for this kind of session (public or private): 0 the host lets each in, 1 everybody watches first, 2 everybody plays. */
		int coplay_join_policy = 0;
		QString coplay_rooms_server;
		/** Let friends in who join from a web browser, and the page they open (empty: the built-in one). */
		bool coplay_web_guests = true;
		/** Guests may get a smaller picture this computer encodes (coplay::HostConfig::offer_smaller). */
		bool coplay_offer_smaller = false;
		QString coplay_web_url;
		/** 0 = the port above the sharing port, -1 = any free one for each browser. */
		int coplay_web_port = 0;
		/** While sharing, ask the router (UPnP) to forward the sharing port and the port for browsers. */
		bool coplay_upnp = true;
		int coplay_mix_mode = 0;
		/**
		 * Another source while the room stays (QmlBackend::switchSource): what the room before remembered
		 * of its players (who was let in or turned away, who plays, their places), and whether it was closed.
		 */
		std::shared_ptr<coplay::HostMemory> coplay_memory;
		bool coplay_locked = false;
		/** A console's bit rate chosen in the room panel (QmlBackend::restartConsoleStream), not Settings' Stream quality. */
		bool console_bitrate_chosen = false;
		/** Who plays when one plays at a time (Settings::GetCoPlayControl()). */
		QVariantMap coplay_control;
		/** The supporter key if it is valid now, and the name of one's room link (docs/supporters.md). */
		QString coplay_supporter_key;
		QString coplay_room_name;
		QString coplay_room_spelling;
		/** How our controller looks to everybody (LiveSkins::OwnLook): kind, a free colour, a skin's file. */
		int coplay_look = 0;
		/** Controller shape as a controller kind (1, 2, 4), 0 for the one held: LiveSkins::OwnShapeKind(). */
		int coplay_shape = 0;
		QString coplay_look_colour;
		/** The PS4's and the Xbox's own free colour (coplay::LookKind::Colours), "" for the nearest of the PS5 one. */
		QString coplay_look_colour_ds4;
		QString coplay_look_colour_xb;
		QByteArray coplay_skin;
		/** One's controller as a public room shows it (LiveSkins::OwnPad), a bought skin's proof, the key that signs for it. */
		QVariantMap coplay_pad;
		QString coplay_pad_proof;
		/** One's nameplate as everybody sees it (LiveSkins::OwnPlate), "" for none. */
		QString coplay_plate;
		/** The entrance one arrives in as everybody sees it (LiveSkins::OwnEntrance), "" for Pop in. */
		QString coplay_entrance;
		std::array<uint8_t, 32> coplay_installation{};
		bool coplay_has_installation = false;
		/** The player's picture as image file bytes; shown to the others and in the overlay. */
		QByteArray coplay_avatar;
		// Talking to and seeing the other players
		bool coplay_voice_enabled = true;
		bool coplay_voice_start_muted = false;
		/** Asks the others to leave us out of their live streams. */
		bool coplay_leave_out_of_streams = false;
		int coplay_voice_volume = 100;
		int coplay_music_volume = 70;
		bool coplay_music_muted = false;
		bool coplay_music_duck = true;
		bool coplay_music_in_streams = false;
		bool coplay_guests_switch_modes = false;
		QString coplay_camera_device;
		int coplay_camera_quality = 1;
		bool coplay_camera_on_start = false;
		bool coplay_show_cams = true;
		/** Text chat: the writer's app looks at a link once and sends a preview along. */
		bool coplay_chat_previews = true;
		// Joining somebody else's session instead of connecting to a console.
		// The client has already completed its handshake with the host.
		std::shared_ptr<coplay::Client> coplay_client;
		/** What the client was made from, for joining again after a connection loss. */
		std::shared_ptr<const coplay::ClientConfig> coplay_client_config;
		/**
		 * A guest: what the app knew of the room before joining, from the list of rooms, a
		 * friend's invite or a recent session: title, game and cover (Sony's image server only).
		 */
		QVariantMap coplay_joined_room;
		/** Get a lost connection back without asking: the console's, or as a guest the host's. */
		bool auto_reconnect = false;
		/**
		 * Hosting a console that sleeps: no console session, the room stays open and the guests
		 * may wake the console (QmlBackend::enterAsleepRoom()).
		 */
		bool coplay_asleep = false;
		/** Hosting no game at all: the players only talk, see each other and write ("Just talk"). */
		bool coplay_talk = false;
		// This computer as the game source instead of a console (pcsource.h, docs/pc-source.md):
		// a window or a screen of it, shared with the guests, who play on virtual controllers
		bool pc_source = false;
		/** What is shared: PcSource::Target::ToMap(). */
		QVariantMap pc_target;
		/** Linux: the system's screen sharing the session keeps, and its PipeWire stream (fd taken over). */
		std::shared_ptr<PcPortal> pc_portal;
		int pc_portal_fd = -1;
		quint32 pc_portal_node = 0;
		int pc_video_kbps = 15000;
		/**
		 * Hosting a console whose HDMI goes through a capture card: the card (PcSource::Target::ToMap())
		 * whose picture and sound the guests get instead of the console's; empty: none.
		 */
		QVariantMap coplay_card;
		/**
		 * A game computer (docs/game-computer.md, coplay/gamecomputer.h): pc_source is set too,
		 * but the game runs on that computer; this one gets its picture and sound and sends every
		 * player's controller there. pc_target is what it shares (an empty kind: its whole screen).
		 */
		bool gc_remote = false;
		QString gc_address;
		quint16 gc_port = 9413;
		/** Its id and this app's, 32 hex each; the pair key, 32 bytes. */
		QString gc_id;
		QString gc_app_id;
		QByteArray gc_key;
		QString gc_name;
		QString gc_kind;
		/** Asleep (not found, but it said which adapters wake it): woken first (magic packet), "aa:bb:…" each. */
		QStringList gc_wake;
		/**
		 * Control the game computer as the host chose it for that game computer: on its desktop (its
		 * entry's "desktop") and in Game Mode ("desktop_game"), a GcDesktop::Choice each; by the mode
		 * where nothing was chosen (gcdesktop.h).
		 */
		int gc_desktop = -1;
		int gc_desktop_game = -1;
		/** It said which adapters wake it (asleep or not): the app wakes it the next time. */
		bool gc_can_wake = false;
		/** Its picture: Settings::GetGameComputerCodec(), HDR10, its screen set to the picture. */
		int gc_codec = 0;
		bool gc_hdr = true;
		bool gc_match_screen = false;

	StreamSessionConnectInfo() {}
	StreamSessionConnectInfo(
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
			bool stretch);
};

struct MicBuf
{
	int16_t *buf;
	uint32_t size_bytes;
	uint32_t current_byte;
};

class StreamSession : public QObject
{
	friend class StreamSessionPrivate;

	Q_OBJECT
	Q_PROPERTY(QString host READ GetHost CONSTANT)
	/** What the connecting screen says (connect/ConnectScene.qml): a PS5 (or a PS4), and its name. */
	Q_PROPERTY(bool ps5 READ IsPS5 CONSTANT)
	/** The console's name; a guest: the host's. Empty if not known (a connection through PSN). */
	Q_PROPERTY(QString nickname READ GetNickname CONSTANT)
	Q_PROPERTY(bool connected READ GetConnected NOTIFY ConnectedChanged)
	Q_PROPERTY(double measuredBitrate READ GetMeasuredBitrate NOTIFY MeasuredBitrateChanged)
	Q_PROPERTY(double averagePacketLoss READ GetAveragePacketLoss NOTIFY AveragePacketLossChanged)
	/**
	 * "Weak connection" over the picture (StreamView.qml): over the last ten seconds more lost on the
	 * way than Settings' "Warn about weak Wi-Fi" and frames lost for it (coplay/weaknote.h, the rule
	 * of every app and the page). The console, a game computer, and a guest at a host alike.
	 */
	Q_PROPERTY(bool weakConnection READ GetWeakConnection NOTIFY WeakConnectionChanged)
	/**
	 * The host's bit rate, changed while playing (the room panel's Sharing): {"kind": "pc" This
	 * computer, "card" a capture card's picture, "gc" a game computer that takes it (1.0.0 or newer),
	 * "console" (fixed as its stream started), "" none (a guest, Just talk); "kbps" what goes out now,
	 * "auto" whether it is Auto, "autoKbps" what Auto is for this picture, "relayKbps" the relay's
	 * most for each friend (0: none)}.
	 */
	Q_PROPERTY(QVariantMap coplayBitrate READ GetCoPlayBitrate NOTIFY CoPlayBitrateChanged)
	/**
	 * This computer's sound while playing (the room panel's Sharing): {"available": This computer is shared
	 * and its sound can be chosen, "from": the choice as Settings keeps it ({} with what is shared, {kind:
	 * "screen"} everything but this app, a program, {kind: "none"}), "what": what the capture takes now (its
	 * log's words, empty while it starts), "window": a window is shared (with what is shared = its program)}.
	 */
	Q_PROPERTY(QVariantMap coplayPcSound READ GetCoPlayPcSound NOTIFY CoPlayPcSoundChanged)
	Q_PROPERTY(bool muted READ GetMuted WRITE SetMuted NOTIFY MutedChanged)
	Q_PROPERTY(bool cantDisplay READ GetCantDisplay NOTIFY CantDisplayChanged)
	Q_PROPERTY(int framesLost READ GetFramesLost NOTIFY FramesLostChanged)
	Q_PROPERTY(bool coplayGuest READ IsCoPlayGuest CONSTANT)
	Q_PROPERTY(bool pcSource READ IsPcSource CONSTANT)
	Q_PROPERTY(bool gameComputer READ IsGameComputer CONSTANT)
	Q_PROPERTY(QString gameComputerName READ GetGameComputerName CONSTANT)
	/** coplay::GcSwitching: the game computer switches between Game Mode and Desktop Mode, the session stays. */
	Q_PROPERTY(int gameComputerSwitching READ GetGameComputerSwitching NOTIFY GameComputerSwitchingChanged)
	/**
	 * coplay::GcMode: the mode the game computer is in, where this app may switch it to the other
	 * one (SteamOS: gameComputerSwitchMode()); 0 where it cannot.
	 */
	Q_PROPERTY(int gameComputerMode READ GetGameComputerMode NOTIFY GameComputerSwitchingChanged)
	/** The game computer was asleep: woken over the network, the session starts once it answers. */
	Q_PROPERTY(bool gameComputerWaking READ GetGameComputerWaking NOTIFY GameComputerSwitchingChanged)
	/**
	 * The game computer takes this app's microphone (coplay::kGcFeatureMic on both sides): the
	 * microphone button sends it there ("ControlTogether microphone" on the game computer).
	 */
	Q_PROPERTY(bool gameComputerTakesMic READ GetGameComputerTakesMic NOTIFY GameComputerMediaChanged)
	/** The picture's codec from the game computer, in words ("HEVC in HDR10"); empty before it plays. */
	Q_PROPERTY(QString gameComputerPicture READ GetGameComputerPicture NOTIFY GameComputerMediaChanged)
	/**
	 * The host of a game computer's room: friends may switch it between Game Mode and Desktop Mode
	 * too (a guest then has gameComputerMode). Set with the setting coplayGuestsSwitchModes.
	 */
	Q_PROPERTY(bool coplayGuestsSwitchModes READ GetCoPlayGuestsSwitchModes WRITE SetCoPlayGuestsSwitchModes NOTIFY GameComputerSwitchingChanged)
	/**
	 * The host of a game computer: Control the game computer. Its own mouse and keyboard work
	 * there, over its picture, while this window is in front (docs/remote-desktop.md); remembered
	 * for that game computer (StreamSessionConnectInfo::gc_desktop).
	 */
	Q_PROPERTY(bool gameComputerDesktop READ GetGameComputerDesktop WRITE setGameComputerDesktop NOTIFY CoPlayChanged)
	/** The host's game computer sleeps, restarts and shuts down when the host asks (coplay::kGcFeaturePower). */
	Q_PROPERTY(bool gameComputerCanPower READ GetGameComputerCanPower NOTIFY GameComputerSwitchingChanged)
	/** The host's game computer starts Big Picture and Steam's games when the host asks (coplay::kGcFeatureLaunch). */
	Q_PROPERTY(bool gameComputerCanLaunch READ GetGameComputerCanLaunch NOTIFY GameComputerSwitchingChanged)
	/** The game computer wakes over the network from the app (it said which adapters do). */
	Q_PROPERTY(bool gameComputerWakes READ GetGameComputerWakes CONSTANT)
	/** Steam's games on the game computer as gameComputerListGames() got them: {appid, name} each, by name. */
	Q_PROPERTY(QVariantList gameComputerGames READ GetGameComputerGames NOTIFY GameComputerGamesChanged)
	/** Why there are none (no Steam there); empty while they come and when there are. */
	Q_PROPERTY(QString gameComputerGamesProblem READ GetGameComputerGamesProblem NOTIFY GameComputerGamesChanged)
	Q_PROPERTY(bool gameComputerGamesLoading READ GetGameComputerGamesLoading NOTIFY GameComputerGamesChanged)
	/**
	 * The host's players on the game computer: {player (1..4), name (the controller's), kind
	 * ("dualsense", "dualshock4", "xbox": what is plugged in there)}, player 1 first; one entry per
	 * controller at the host's side that plays (each its own player once used).
	 */
	Q_PROPERTY(QVariantList gameComputerPlayers READ GetGameComputerPlayers NOTIFY GameComputerPlayersChanged)
	Q_PROPERTY(QString pcSourceName READ GetPcSourceName CONSTANT)
	/** What its picture is: "window", "screen", "device" (a capture card), ... (PcSource::Target). */
	Q_PROPERTY(QString pcSourceKind READ GetPcSourceKind CONSTANT)
	/** Its drawing: steamdeck, steammachine, tower, minipc, laptop, macmini, macbook (docs/game-computer.md). */
	Q_PROPERTY(QString gameComputerKind READ GetGameComputerKind CONSTANT)
	/** A guest: where the host's game comes from, coplay::GameSource (0 a console, 1 a computer, 2 the Xbox app); -1 otherwise. */
	Q_PROPERTY(int coplayHostSource READ GetCoPlayHostSource NOTIFY CoPlayChanged)
	/** A guest: StreamSessionConnectInfo::coplay_joined_room (title, game, cover); empty if nothing was known. */
	Q_PROPERTY(QVariantMap coplayJoinedRoom READ GetCoPlayJoinedRoom CONSTANT)
	Q_PROPERTY(QString pcPadsProblem READ GetPcPadsProblem NOTIFY CoPlayChanged)
	Q_PROPERTY(bool coplayHosting READ IsCoPlayHosting NOTIFY CoPlayChanged)
	/** Guest: the host lets guests put the console to sleep when they leave. */
	Q_PROPERTY(bool coplayMaySleep READ CoPlayGuestMaySleep NOTIFY CoPlayChanged)
	// A public room: listed for everybody; who knocks, and who may come in
	Q_PROPERTY(bool coplayPublic READ GetCoPlayPublic NOTIFY CoPlayChanged)
	Q_PROPERTY(QString coplayRoomTitle READ GetCoPlayRoomTitle NOTIFY CoPlayChanged)
	Q_PROPERTY(QString coplayRoomGame READ GetCoPlayRoomGame NOTIFY CoPlayChanged)
	Q_PROPERTY(QString coplayRoomProblem READ GetCoPlayRoomProblem NOTIFY CoPlayChanged)
	Q_PROPERTY(int coplayJoinPolicy READ GetCoPlayJoinPolicy WRITE SetCoPlayJoinPolicy NOTIFY CoPlayChanged)
	Q_PROPERTY(bool coplayLocked READ GetCoPlayLocked WRITE SetCoPlayLocked NOTIFY CoPlayChanged)
	Q_PROPERTY(QVariantList coplayPending READ GetCoPlayPending NOTIFY CoPlayChanged)
	Q_PROPERTY(QString coplayInvite READ GetCoPlayInviteShown NOTIFY CoPlayChanged)
	Q_PROPERTY(QString coplayInviteLan READ GetCoPlayInviteLanShown NOTIFY CoPlayChanged)
	Q_PROPERTY(QString coplayInvitePublic READ GetCoPlayInvitePublicShown NOTIFY CoPlayChanged)
	Q_PROPERTY(QString coplayInviteIPv6 READ GetCoPlayInviteIPv6Shown NOTIFY CoPlayChanged)
	Q_PROPERTY(QString coplayInviteWeb READ GetCoPlayInviteWeb NOTIFY CoPlayChanged)
	/** What an invite to a friend shows: invite, web, title, host, game, cover, console, policy, control, players, max, talk. */
	Q_PROPERTY(QVariantMap coplayInviteCard READ GetCoPlayInviteCard NOTIFY CoPlayChanged)
	Q_PROPERTY(QString coplayReachText READ GetCoPlayReachText NOTIFY CoPlayChanged)
	/** As a guest: what we know of who the host is (coplay/hostproof.h), in words; empty as the host. */
	Q_PROPERTY(QString coplayHostCheck READ GetCoPlayHostCheck NOTIFY CoPlayChanged)
	Q_PROPERTY(bool coplayReachGood READ GetCoPlayReachGood NOTIFY CoPlayChanged)
	/**
	 * Hosting: a friend was in this room (from then on the note that asks to send the link is gone),
	 * how often one could not get in through the two routers (0: none; FirstFriendCard.qml), what
	 * helps then ([{title, text}], coplay/reachhelp.h), and what to send that friend.
	 */
	Q_PROPERTY(bool coplayHadFriend READ GetCoPlayHadFriend NOTIFY CoPlayChanged)
	Q_PROPERTY(int coplayUnreached READ GetCoPlayUnreached NOTIFY CoPlayChanged)
	Q_PROPERTY(QVariantList coplayHelpSteps READ GetCoPlayHelpSteps NOTIFY CoPlayChanged)
	Q_PROPERTY(QString coplayHelpMessage READ GetCoPlayHelpMessage NOTIFY CoPlayChanged)
	Q_PROPERTY(QVariantList coplayPlayers READ GetCoPlayPlayers NOTIFY CoPlayChanged)
	Q_PROPERTY(int coplayMixMode READ GetCoPlayMixMode WRITE SetCoPlayMixMode NOTIFY CoPlayChanged)
	/**
	 * Who plays when one plays at a time: has (the host says), policy (0 whoever picks up, 1 the
	 * host decides, 2 taking turns), holder and next (slots, -1 none), turnMs, leftMs as of `at`
	 * (ms since the epoch), paused, mayPass, skipAbsent, noSystemButtons, order (slots), you (own
	 * slot), and for the host hostTakesTurns.
	 */
	Q_PROPERTY(QVariantMap coplayControl READ GetCoPlayControl NOTIFY CoPlayChanged)
	/** Supporters: the address of one's room link while it leads to this session; empty otherwise. */
	Q_PROPERTY(QString coplayRoomLink READ GetCoPlayRoomLink NOTIFY CoPlayChanged)
	/** The viewer queue while hosting (docs/viewer-queue.md, ViewerQueueHost::State()), with "allowed" and "why". */
	Q_PROPERTY(QVariantMap coplayQueue READ GetCoPlayQueue NOTIFY CoPlayQueueChanged)
	/** The session's room code, "1234 5678 9012", while the list keeps it (docs/room-codes.md); empty otherwise. */
	Q_PROPERTY(QString coplayRoomCode READ GetCoPlayRoomCode NOTIFY CoPlayChanged)
	/** The host: how many friends may be in at once, changed while the session runs (1 to 8). */
	Q_PROPERTY(int coplayMaxGuests READ GetCoPlayMaxGuests WRITE SetCoPlayMaxGuests NOTIFY CoPlayChanged)
	/** The most coplayMaxGuests may be: more with a relay, whose upload carries them. */
	Q_PROPERTY(int coplayMaxGuestsLimit READ GetCoPlayMaxGuestsLimit NOTIFY CoPlayChanged)
	Q_PROPERTY(bool coplayVideoEnabled READ GetCoPlayVideoEnabled WRITE SetCoPlayVideoEnabled NOTIFY CoPlayChanged)
	/**
	 * This player's controller is disconnected from the game (the stream menu's "My controller"):
	 * the game gets nothing from it or the keyboard, and everybody's display shows no controller for
	 * this player, until it is connected again. The app's own menus still follow it.
	 */
	Q_PROPERTY(bool coplayControllerOff READ GetCoPlayControllerOff WRITE SetCoPlayControllerOff NOTIFY CoPlayChanged)
	/** A guest whom the host lets use mouse and keyboard in the game on its computer. */
	Q_PROPERTY(bool coplayKeyMouseAllowed READ GetCoPlayKeyMouseAllowed NOTIFY CoPlayChanged)
	/** That guest plays with mouse and keyboard now: this window takes them for the game. */
	Q_PROPERTY(bool coplayKeyMouse READ GetCoPlayKeyMouse WRITE SetCoPlayKeyMouse NOTIFY CoPlayChanged)
	/** The console sleeps and the room stays (the host's room, or the one this guest is in). */
	Q_PROPERTY(bool coplayConsoleAsleep READ GetCoPlayConsoleAsleep NOTIFY CoPlayChanged)
	/** This player may wake it: the host always, a guest where the host lets guests. */
	Q_PROPERTY(bool coplayMayWake READ GetCoPlayMayWake NOTIFY CoPlayChanged)
	/** No game is shared: the players only talk (the host's "Just talk"). */
	Q_PROPERTY(bool coplayTalkOnly READ GetCoPlayTalkOnly NOTIFY CoPlayChanged)
	/** Asked to wake it, and waiting for the console. */
	Q_PROPERTY(bool coplayWaking READ GetCoPlayWaking NOTIFY CoPlayChanged)
	// This computer shows no picture / plays no sound of the console in this session: the host plays
	// on the TV (controller only), or a guest joined with the controller only
	Q_PROPERTY(bool pictureOff READ GetPictureOff NOTIFY CoPlayChanged)
	Q_PROPERTY(bool soundOff READ GetSoundOff NOTIFY CoPlayChanged)
	Q_PROPERTY(bool coplayActive READ IsCoPlayActive NOTIFY CoPlayChanged)
	/**
	 * The emote wheel while Create (Share, View) is held on a controller (streamsession_emotes.cpp):
	 * {shown, pack, lit (the emote just sent, -1), litAt (ms), holdName ("Create", "Share", "View"), padKind ("ps", "xbox")}.
	 */
	Q_PROPERTY(QVariantMap coplayEmoteWheel READ CoPlayEmoteWheel NOTIFY coplayEmoteWheelChanged)
	Q_PROPERTY(bool coplayVoiceOn READ GetCoPlayVoiceOn WRITE SetCoPlayVoiceOn NOTIFY CoPlayMediaChanged)
	Q_PROPERTY(bool coplayMicMuted READ GetCoPlayMicMuted WRITE SetCoPlayMicMuted NOTIFY CoPlayMediaChanged)
	Q_PROPERTY(bool coplayDeafened READ GetCoPlayDeafened WRITE SetCoPlayDeafened NOTIFY CoPlayMediaChanged)
	/** The room's music (roommusic.h): hosting, we share a program's sound; as a guest, the host does. */
	Q_PROPERTY(bool coplayMusicShared READ GetCoPlayMusicShared NOTIFY CoPlayMusicChanged)
	/** Hosting: the program whose sound we share. */
	Q_PROPERTY(QString coplayMusicTitle READ GetCoPlayMusicTitle NOTIFY CoPlayMusicChanged)
	/** Hosting: why a program's sound cannot be shared here, or empty. */
	Q_PROPERTY(QString coplayMusicUnsupported READ GetCoPlayMusicUnsupported CONSTANT)
	/**
	 * What the room's music is now, for the host and the guests alike (coplay::MusicNow): kind (0
	 * none, 1 a program's sound, 2 the host's music files), playing, title, artist, album, cover
	 * ("image://musiccover/…" or empty), positionMs and at (Date.now() when it was there: it counts
	 * on while playing), durationMs, index (from 1) and count.
	 */
	Q_PROPERTY(QVariantMap coplayMusicNow READ GetCoPlayMusicNow NOTIFY CoPlayMusicChanged)
	/** Hosting: the music player's list (roommusicfiles.h): title, artist, album, durationMs, cover. */
	Q_PROPERTY(QVariantList coplayMusicTracks READ GetCoPlayMusicTracks NOTIFY CoPlayMusicListChanged)
	/** Hosting: the entry of the list that plays or is paused, -1 for none. */
	Q_PROPERTY(int coplayMusicCurrent READ GetCoPlayMusicCurrent NOTIFY CoPlayMusicChanged)
	Q_PROPERTY(bool coplayMusicShuffle READ GetCoPlayMusicShuffle NOTIFY CoPlayMusicChanged)
	/** 0 off, 1 the whole list, 2 this track. */
	Q_PROPERTY(int coplayMusicRepeat READ GetCoPlayMusicRepeat NOTIFY CoPlayMusicChanged)
	/** Hosting: our own music files are the room's music (playing or paused). */
	Q_PROPERTY(bool coplayMusicFiles READ GetCoPlayMusicFiles NOTIFY CoPlayMusicChanged)
	/** Hosting: remote desktop can be given in this session (a game on this computer or a game computer, private). */
	Q_PROPERTY(bool coplayDesktopPossible READ GetCoPlayDesktopPossible NOTIFY CoPlayChanged)
	/** Hosting: who may control this computer now, by name (the red bar). */
	Q_PROPERTY(QStringList coplayDesktopGuests READ GetCoPlayDesktopGuests NOTIFY CoPlayChanged)
	/** As a guest: the host lets us control its computer. */
	Q_PROPERTY(bool coplayDesktopAllowed READ GetCoPlayDesktopAllowed NOTIFY CoPlayChanged)
	/** As a guest: we control the host's computer right now (the pointer is free over the picture). */
	Q_PROPERTY(bool coplayDesktopOn READ GetCoPlayDesktopOn WRITE coplaySetDesktopOn NOTIFY CoPlayChanged)
	/**
	 * Hosting: Friends may control this computer (or the game computer), for this session: everybody
	 * on the friends list who joins gets remote desktop, proved by their friends identity.
	 */
	Q_PROPERTY(bool coplayFriendsDesktop READ GetCoPlayFriendsDesktop WRITE coplaySetFriendsDesktop NOTIFY CoPlayChanged)
	/** We may play music to the room: hosting, or as a guest where the host lets guests. */
	Q_PROPERTY(bool coplayMusicMayPlay READ GetCoPlayMusicMayPlay NOTIFY CoPlayMusicChanged)
	/**
	 * What comes after the song that plays, from the host's list (ours hosting, the host's as a
	 * guest): index (its place in the list), title, artist, durationMs; at most 50.
	 */
	Q_PROPERTY(QVariantList coplayMusicUpNext READ GetCoPlayMusicUpNext NOTIFY CoPlayMusicChanged)
	/** We may choose songs from the host's list: hosting, or a guest where the host lets guests control it. */
	Q_PROPERTY(bool coplayMusicMayChoose READ GetCoPlayMusicMayChoose NOTIFY CoPlayMusicChanged)
	/** The host's Spotify Jam to listen along (https://open.spotify.com/… or https://spotify.link/…), or empty. */
	Q_PROPERTY(QString coplayMusicJam READ GetCoPlayMusicJam NOTIFY CoPlayMusicChanged)
	Q_PROPERTY(bool coplayCameraOn READ GetCoPlayCameraOn WRITE SetCoPlayCameraOn NOTIFY CoPlayMediaChanged)
	Q_PROPERTY(bool coplayCameraSupported READ GetCoPlayCameraSupported CONSTANT)
	Q_PROPERTY(QVariantMap coplayTalking READ GetCoPlayTalking NOTIFY CoPlayTalkingChanged)
	Q_PROPERTY(int coplayCamSerial READ GetCoPlayCamSerial NOTIFY CoPlayCamChanged)
	Q_PROPERTY(bool coplayReconnecting READ IsCoPlayReconnecting NOTIFY CoPlayReconnectingChanged)
	Q_PROPERTY(QVariantList coplayChat READ GetCoPlayChat NOTIFY CoPlayChatChanged)
	/** read: {slot: seq read up to}, reactions: {seq: [{emoji, slots, mine}]} (players with a version that knows them). */
	Q_PROPERTY(QVariantMap coplayChatMarks READ GetCoPlayChatMarks NOTIFY CoPlayChatChanged)
	Q_PROPERTY(int coplayChatUnread READ GetCoPlayChatUnread NOTIFY CoPlayChatChanged)
	/** An unread message mentions this player ("@" and their name). */
	Q_PROPERTY(bool coplayChatMentioned READ GetCoPlayChatMentioned NOTIFY CoPlayChatChanged)
	/**
	 * Which picture (streamsession_picture.cpp). A guest: what the host said, as the page reads it
	 * (choice, step, target, reason, offered, retryMs, original, smaller); empty from a host without
	 * a choice. A host: offered, running, encoder, guests (on the smaller one), width, height, kbps.
	 */
	Q_PROPERTY(QVariantMap coplayPicture READ GetCoPlayPicture NOTIFY CoPlayChanged)

	private:
		SessionLog log;
		ChiakiSession session;
		ChiakiOpusDecoder opus_decoder;
		ChiakiOpusEncoder opus_encoder;
		bool connected;
		bool muted;
		bool mic_connected;
		bool port_guessing_enabled;
		int port_guess_count;
		int port_guess_socket_count;
#ifdef Q_OS_MACOS
		bool mic_authorization;
#endif
		bool allow_unmute;
		int input_block;
		QString host;
		bool target_ps5 = true;
		QString nickname;
		QVariantMap coplay_joined_room;
		int audio_volume;
		double measured_bitrate = 0;
		double average_packet_loss = 0;
		int32_t frames_lost = 0;
		int32_t pending_frames_lost = 0;
		double packet_loss_max = 0;
		QList<double> packet_loss_history;
		/** The app's Settings, for what changes while playing ("Weak connection"'s share). */
		Settings *app_settings = nullptr;
		/** "Weak connection" (coplay/weaknote.h), and where a guest's counts stood a look ago. */
		coplay::WeakNote weak_note;
		bool weak_connection = false;
		uint64_t guest_link_nack_at = 0;
		uint64_t guest_link_parity_at = 0;
		uint64_t guest_link_fragments_at = 0;
		uint64_t guest_link_bytes_at = 0;
		qint64 guest_link_at = 0;
		QAtomicInteger<quint64> decoder_flush_generation{0};
		bool cant_display = false;
		int haptics_handheld;
		float rumble_multiplier;
		int ps5_rumble_intensity;
		int ps5_trigger_intensity;
		uint8_t led_color[3];
		uint8_t player_index;
		QHash<int, Controller *> controllers;
#if CHIAKI_GUI_ENABLE_SETSU
		Setsu *setsu;
		QMap<QPair<QString, SetsuTrackingId>, uint8_t> setsu_ids;
		ChiakiControllerState setsu_state;
		SetsuDevice *setsu_motion_device;
		ChiakiOrientationTracker orient_tracker;
		ChiakiAccelNewZero setsu_accel_zero, setsu_real_accel;
		bool orient_dirty;
#endif

#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
		SDeck *sdeck;
		QMutex sdeck_mutex;
		QThread *sdeck_haptics_thread = nullptr;
		SdeckHapticsWorker *sdeck_haptics_worker = nullptr;
		ChiakiControllerState sdeck_state;
		bool enable_steamdeck_haptics;
		ChiakiOrientationTracker sdeck_orient_tracker;
		ChiakiAccelNewZero sdeck_accel_zero, sdeck_real_accel;
		bool sdeck_orient_dirty;
		bool vertical_sdeck;
#endif
		QQueue<uint16_t> rumble_haptics;
		bool rumble_haptics_connected;
		bool rumble_haptics_on;
		float PS_TOUCHPAD_MAX_X, PS_TOUCHPAD_MAX_Y;
		ChiakiControllerState keyboard_state;
		/** Mouse and keyboard as a controller (keymouse.h): what is pressed there right now. */
		ChiakiControllerState keymouse_state;
		KeyMouse *key_mouse = nullptr;
		/** Viewer actions (vieweractions.h): a button pressed for a moment, on top of the player's own. */
		ChiakiControllerState viewer_state;
		ChiakiControllerState touch_state;
		QMap<int, uint8_t> touch_tracker;
		int8_t mouse_touch_id;
		ChiakiControllerState dpad_touch_state;
		uint16_t dpad_touch_increment;
		float trigger_override;
		float haptic_override;
		bool keyboard_controller_enabled;
		/**
		 * The keyboard and the mouse play as a controller right now: something held, or played within
		 * kKeyboardPlayedMs. Then this player has one, as far as the others see; after that none again
		 * (a real controller counts while it is connected). The same on the page (web/js/pad.js).
		 */
		bool keyboard_active = false;
		QTimer *keyboard_idle = nullptr;
		/** coplayControllerOff: the game gets an idle controller from this player, and the others see none. */
		bool controller_off = false;
		bool mouse_touch_enabled;
		bool dpad_regular;
		bool dpad_regular_touch_switched;
		uint dpad_touch_shortcut1;
		uint dpad_touch_shortcut2;
		uint dpad_touch_shortcut3;
		uint dpad_touch_shortcut4;
		int8_t dpad_touch_id;
		QPair<uint16_t, uint16_t> dpad_touch_value;
		QTimer *dpad_touch_timer, *dpad_touch_stop_timer;
		QElapsedTimer double_tap_timer;
		RumbleHapticsIntensity rumble_haptics_intensity;
		bool start_mic_unmuted;
		bool session_started;

		// Getting a lost console back is the work of whoever owns the session (see QmlBackend);
		// the session says when that is worth a try
		bool console_auto_reconnect = false;
		bool reconnect_attempt = false;
		std::atomic<bool> reconnect_wanted{false};
		/** RestartConsoleStream(): ended on purpose, to start again at once. */
		std::atomic<bool> restart_requested{false};
		std::atomic<bool> stop_requested{false};
		std::atomic<bool> video_stalled{false};
		std::atomic<uint64_t> last_video_ms{0};
		// What the user switched off for this computer (Settings::GetAudioVideoDisabled()) in a
		// console session. Where friends can join, the console still sends both for them and only
		// this computer leaves them out (local_*_off); otherwise the library does not take them
		// from the console in the first place.
		bool console_video_off = false;
		bool console_audio_off = false;
		std::atomic<bool> local_video_off{false};
		std::atomic<bool> local_audio_off{false};
		void CheckVideoStalled();

		ChiakiFfmpegDecoder *ffmpeg_decoder;
		void TriggerFfmpegFrameAvailable();
#if CHIAKI_LIB_ENABLE_PI_DECODER
		ChiakiPiDecoder *pi_decoder;
#endif

		QString audio_out_device_name;
		QString audio_in_device_name;
		/** The game sound; opens on the sound device thread (audiodevices.h), 0 until it is open. */
		std::atomic<SDL_AudioDeviceID> audio_out;
		/** Counts InitAudio()'s opens: one that comes back after a newer one is closed again. */
		uint64_t audio_out_request = 0;
		/** InitAudio()'s open is under way: a microphone about to open waits for it (CoPlayOpenMicrophone()). */
		bool audio_out_opening = false;
		SDL_AudioDeviceID audio_in;
		size_t audio_out_sample_size;
		unsigned int audio_out_channels = 2;
		unsigned int audio_out_rate = 48000;
		QMutex audio_out_ring_mutex;
		QByteArray audio_out_ring_buf;
		size_t audio_out_ring_read_pos = 0;
		size_t audio_out_ring_write_pos = 0;
		size_t audio_out_ring_fill = 0;
		bool audio_out_overflow_logged = false;
		QMutex audio_out_drain_mutex;
		QWaitCondition audio_out_drain_wait;
		QThread *audio_out_drain_thread = nullptr;
		bool audio_out_drain_thread_running = false;
		bool audio_out_drain_requested = false;
		size_t haptics_buffer_size;
		unsigned int audio_buffer_size;
		ChiakiHolepunchSession holepunch_session;
#if CHIAKI_GUI_ENABLE_SPEEX
		SpeexEchoState *echo_state;
		SpeexPreprocessState *preprocess_state;
		bool speech_processing_enabled;
		SDL_AudioCVT mic_speex_cvt;
		SDL_AudioCVT echo_speex_cvt;
		uint8_t *echo_resampler_buf, *mic_resampler_buf;
		QMutex echo_to_cancel_mutex;
		QQueue<QByteArray> echo_to_cancel;
#endif
		SDL_AudioDeviceID haptics_output;
		// A connected controller restarts the retries; older ones stop
		quint64 haptics_retry_generation = 0;
		size_t haptics_retry_attempt = 0;
		SDL_AudioCVT haptics_cvt;
		uint8_t *haptics_resampler_buf;
		MicBuf mic_buf;
		QMutex mic_ring_mutex;
		QByteArray mic_ring_buf;
		size_t mic_ring_read_pos = 0;
		size_t mic_ring_write_pos = 0;
		size_t mic_ring_fill = 0;
		bool mic_ring_drain_queued = false;
		bool mic_ring_overflow_logged = false;
		QAtomicInteger<bool> mic_active = true;
		QElapsedTimer connect_timer;

		void StartAudioOutDrainThread();
		void StopAudioOutDrainThread();
		void AudioOutDrainThreadMain();
		void QueueAudioOutData(const QByteArray &audio_data);
		void DrainAudioOutRingBuffer();
		void PushAudioFrame(int16_t *buf, size_t samples_count);
		void PushHapticsFrame(uint8_t *buf, size_t buf_size);
		void CantDisplayMessage(bool cant_display);
		ChiakiErrorCode InitiatePsnConnection(QString psn_token);
#ifdef Q_OS_MACOS
		void SetMicAuthorization(Authorization authorization);
#endif
#if CHIAKI_GUI_ENABLE_SETSU
		void HandleSetsuEvent(SetsuEvent *event);
#endif
#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
		void HandleSDeckEvent(SDeckEvent *event);
#endif
		// Play Together, see streamsession_coplay.cpp
		CoPlayState *coplay = nullptr;
		CoPlayChatState *coplay_chat = nullptr;
		// This computer as the game source (streamsession_pc.cpp)
		bool pc_source = false;
		bool asleep_room = false;
		/** The room has no game at all ("Just talk"): an asleep room without a console to wake. */
		bool talk_room = false;
		bool asleep_finished = false;
		bool keep_guests = false;
		void AsleepStart();
		void AsleepFinish(ChiakiQuitReason reason);
		QVariantMap pc_target;
		std::shared_ptr<PcPortal> pc_portal;
		int pc_portal_fd = -1;
		quint32 pc_portal_node = 0;
		int pc_video_kbps = 15000;
		/**
		 * The most the relay asks to be sent for each guest, as it said the time before
		 * (StreamSessionConnectInfo::coplay_relay_max_kbps); 0: no limit, or no relay. With a
		 * relay every guest gets what goes through it, so all that is sent keeps within it.
		 */
		uint32_t relay_max_kbps = 0;
		/** About what the guests get, in kbit/s: the console's, this computer's or the card's bitrate. */
		int sent_kbps = 0;
		/** The host's bit rate is Auto (This computer, a game computer): as it started, then as chosen while playing. */
		bool pc_bitrate_auto = true;
		/** The game computer takes another bit rate while playing (kGcFeatureRate, 1.0.0 or newer). */
		bool gc_rate_shared = false;
		/** This computer's sound as chosen (Settings::GetCoPlayPcSound), and what its capture said it takes last. */
		QVariantMap pc_sound_from;
		QString pc_sound_what;
		/** kbps, or the relay's limit where that is less. */
		int RelayKbps(int kbps) const;
		/** The relay said its limit (on_reach_changed): kept for the next session; the host is told if it is less than what is sent. */
		void CoPlayRelayLimit();
		int pc_width = 1920;
		int pc_height = 1080;
		int pc_fps = 60;
		std::unique_ptr<PcCapture> pc_capture;
		std::unique_ptr<VirtualPads> pc_pads;
		/** Why the guests cannot play (no driver); empty if they can. */
		QString pc_pads_problem;
		/** The game found in what is shared (PcSource::DetectGame()). */
		QString pc_game;
		bool pc_finished = false;
		/**
		 * Each their own controller: which virtual controller each guest drives, by place (0 is
		 * player 2); -1: none, the host made them watch. Guarded by pc_players_mutex: rumble
		 * comes on the driver's thread.
		 */
		std::map<uint8_t, int> pc_pad_of;
		mutable std::mutex pc_players_mutex;
		/** Gives new guests the lowest free player, forgets those who left, lights their controllers. */
		void PcAssignPlayers();
		/** The guests' mouse and keyboard into the game (pcinput.h), when the host allowed it. */
		std::unique_ptr<PcInput> pc_input;
		bool pc_key_mouse = false;
		/** Windows: our frame around what is shared stays (shareframe.h), else it glows as sharing starts. */
		bool pc_frame_keep = false;
		struct PcKeyMouseGuest
		{
			uint8_t buttons = 0;
			std::vector<uint8_t> keys;
		};
		std::map<uint8_t, PcKeyMouseGuest> pc_key_mouse_guests;
		/** Who has the mouse: whoever moved it last, once the one before has let it rest. */
		uint8_t pc_mouse_owner = 0;
		uint64_t pc_mouse_owner_ms = 0;
		void PcKeyMouse(const coplay::KeyMouseUpdate &u);
		/** Remote desktop: the guest that may control this computer (or the game computer) moves, clicks, types. */
		void PcDesktop(const coplay::KeyMouseUpdate &u);
		/**
		 * Remote desktop's one pointer (coplay/desktop.h): the guests who may control this computer or
		 * the game computer, and the host's own on its game computer. Made when first needed.
		 */
		std::unique_ptr<coplay::DesktopPointer> remote_pointer;
		coplay::DesktopPointer &RemotePointer();
		/** When each guest that may control this computer last did something (for the red bar). */
		std::map<uint8_t, uint64_t> pc_desktop_active_ms;
		/** Gives or takes remote desktop for one guest; false if it could not be given (this computer's input did not open). */
		bool CoPlayGiveDesktop(int slot, bool allowed);
		/**
		 * Friends may control this computer: gives it to every guest who proved to be a friend and was
		 * not taken back, and takes it from those it gave it to who are no friends any more.
		 */
		void CoPlayApplyFriendsDesktop();
		QPointer<FriendsClient> friends_list;
		/** Friends may control this computer, on; who got it by it, and who the host took it back from (by fingerprint, or by place before they proved who they are). */
		bool desktop_for_friends = false;
		QMap<int, QString> desktop_by_friends;
		QSet<QString> desktop_kept_from;
		/** Friends the host was told about, by the place they have: this connection gets it only by hand (GuestInfo::line_certain). */
		QMap<int, QString> desktop_told_about;
		QSet<int> desktop_kept_from_slots;
		/** The player a guest is (2..4), 0 if none; 1 for the host. Only in Each their own controller. */
		int PcPlayerOf(uint8_t slot);
		/** A console is at the other end: neither a guest's session nor a game on this computer. */
		bool HasConsole() const;
		void PcStart();
		void PcStop();
		void PcFinish(ChiakiQuitReason reason, const QString &why);
		/** Plugs as many virtual controllers as the way to play needs. */
		void PcPlugPads();
		/** What every virtual controller presses now. */
		void PcUpdatePads();
		void PcOnRumble(int index, uint8_t left, uint8_t right);

		// A game computer (streamsession_gc.cpp): a pc_source whose game runs elsewhere
		bool gc_remote = false;
		/**
		 * "I play on the TV" (picture and sound off here) with no friends to pass them on to: the
		 * controllers only (coplay::kGcFeaturePadsOnly); a game computer before 1.0.0 sends its
		 * smallest picture, which is thrown away.
		 */
		bool gc_pads_only = false;
		QString gc_address;
		quint16 gc_port = 9413;
		QString gc_id;
		QString gc_app_id;
		QByteArray gc_key;
		QString gc_name;
		QString gc_kind;
		std::shared_ptr<coplay::GameComputerClient> gc_client;
		/** The handshake runs on a thread of its own (the computer may first ask what to share). */
		std::thread gc_connect_thread;
		std::atomic<bool> gc_cancel{false};
		/** The host's own controller, player 1 (also without guests). */
		std::unique_ptr<coplay::PadState> gc_own_pad;
		/** What the motors of each of its controllers did last, to pass on only changes. */
		std::array<uint16_t, 4> gc_rumble{};
		int gc_switching = 0;
		int gc_mode = 0;
		QStringList gc_wake;
		bool gc_waking = false;
		/**
		 * The link dropped and the app comes back (coplay kGcFeatureResume, from 1.0.0): gc_switching is
		 * kGcSwitchingReconnecting meanwhile, for this screen and the guests'; what the game computer's
		 * status says is kept for when it is back.
		 */
		bool gc_reconnecting = false;
		int gc_status_switching = 0;
		void GcReconnecting(bool on);
		/** Guests are there: at most what they may get (a relay's limit, 40 Mbit/s each); alone, the host's own choice. */
		void GcGuestLimit();
		uint32_t gc_guest_limit = 0;
		/** LinkStats() into the stats the overlay and the stream menu show (every 200 ms). */
		void GcUpdateLinkStats();
		/** A guest at a host: what came of the picture and what was lost on the way before repairs, as a game computer's link says it. */
		void CoPlayGuestUpdateLinkStats();
		/** One look for "Weak connection": the loss now (per cent, < 0 not known) and the frames lost since the start. */
		void UpdateWeakConnection(double loss_percent, uint64_t frames_lost_total);
		int gc_link_rtt_ms = -1;
		int gc_link_fps = -1;
		int gc_link_encoder_kbps = -1;
		int gc_link_encode_us = -1;
		/** A guest: pictures dropped by the window since it joined, for its report to the host. */
		int64_t shown_dropped_total = 0;
		/** The bit rate asked for, as the log said it last. */
		uint32_t gc_link_logged_kbps = 0;
		/** It said which adapters wake it (the app keeps them): sleeping is no goodbye. */
		bool gc_can_wake = false;
		// Its picture and the host's microphone (docs/game-computer.md)
		int gc_codec_wish = 0;
		bool gc_hdr_wish = true;
		bool gc_match_screen = false;
		/** The codec the Welcome said (coplay::VideoCodec's value). */
		int gc_codec = 0;
		/** What the GcHello said this app can do (coplay::GcFeature). */
		uint32_t GcFeatures();
		bool gc_display_noted = false;
		std::mutex gc_hdr_mutex;
		/** HDR10's metadata of the picture (coplay::GcPacket::HdrMeta); null before any. */
		std::shared_ptr<const coplay::GcHdrMeta> gc_hdr_meta;
		/** The host's microphone for the game computer: recorded and made Opus as the voice chat does. */
		std::unique_ptr<VoiceChat> gc_mic;
		uint64_t gc_mic_request = 0;
		bool GcToggleMic();
		void GcCloseMic();
		/** The room's StreamInfo with the game computer's switching and whether guests may switch it. */
		void GcSyncRoomModes();
		/** A guest asks the host to switch its game computer (a coplay::GcMode). */
		void CoPlayRequestModeSwitch(uint8_t mode);
		/** A guest: the host's game computer, as the room says (StreamInfo::gc_switching, gc_mode_for_guests). */
		void GcRoomModes(int switching, int mode_for_guests);
		/** The host: a friend asks to switch the game computer (where coplay_guests_switch_modes lets them). */
		void GcGuestSwitchesMode(const QString &who, uint8_t mode);
		/** The host lets friends switch the game computer between Game Mode and Desktop Mode. */
		bool gc_guests_switch_modes = false;
		/**
		 * Steam's own screens have the input on the game computer (GcStatus::steam_menu). Unless the
		 * host lets friends switch modes, only the host's controller reaches them meanwhile: Steam's
		 * menus are where the modes switch.
		 */
		bool gc_steam_menu = false;
		bool GcHoldsGuests() const { return gc_steam_menu && !gc_guests_switch_modes; }
		/** gameComputerSwitchMode() asked; whether the game computer has started switching since. */
		bool gc_switch_asked = false;
		bool gc_switch_seen = false;
		QString gc_pads_note;
		/** Why a PlayStation controller became an Xbox one there (GcStatus::pads_problem with controllers). */
		QString gc_kinds_note;
		/** The host was told once in this session that a PlayStation controller became an Xbox one there. */
		bool gc_kinds_said = false;
		/** What the game computer can do (coplay::GcFeature bits), from its status. */
		uint32_t gc_features = 0;
		QVariantList gc_games;
		QString gc_games_problem;
		bool gc_games_loading = false;
		/** Sleep, restart or shut down asked for (a coplay::GcPowerAction), 0 if none: the session ends with it. */
		std::atomic<int> gc_power_asked{0};
		/** The game computer said it does it now. */
		std::atomic<bool> gc_power_doing{false};

		// Each controller at the host's side its own player (from 1.0.0): the first one used is
		// player 1 with the keyboard and everything else; each other one, once used, the lowest player
		// free (the same places as the guests' with each their own controller); none free: player 1
		/** Player 1's controller here (a device id), -1 while none was used yet. */
		int gc_local_first = -1;
		/** The other local controllers used: their place (0..2 for players 2 to 4), -1 none free. With pc_players_mutex. */
		std::map<int, int> gc_local_pad_of;
		/** What each of them presses now, by place (3); with pc_players_mutex. */
		std::vector<coplay::PadState> gc_local_pads;
		/** Their kind (coplay::GcPadKind) and name, by device id; with pc_players_mutex. */
		std::map<int, uint8_t> gc_local_kind;
		std::map<int, QString> gc_local_name;
		/** A controller's state as the protocol has it. */
		static coplay::PadState PadOf(const ChiakiControllerState &state);
		/** A local controller's state, in the loop that combines them: false if it is not a player of its own (combine it). */
		bool GcLocalPlayer(Controller *controller, const ChiakiControllerState &state);
		/** Whether this local controller is a player of its own on the game computer (feedback for player 1 skips it). */
		bool GcSeated(Controller *controller) const;
		/** A local controller went: its player is free again. */
		void GcForgetLocal(int id);
		/** The player (0 is player 1) a local controller is there. */
		int GcPlayerOfLocal(Controller *controller) const;
		/** What the game computer plugged in for each player and what its game set (as last applied), 4. */
		std::vector<coplay::GcPadFeedback> gc_feedback;
		std::array<bool, 4> gc_feedback_seen{};
		void GcOnPadFeedback(uint8_t pad, const coplay::GcPadFeedback &feedback);
		/** Rumble for a local controller, as the stream's rumble strength says. */
		void GcRumbleLocal(Controller *controller, uint8_t left, uint8_t right);
		void GcStart();
		void GcConnected(const std::shared_ptr<coplay::GameComputerClient> &client);
		void GcStop();
		void GcUpdatePads();
		/** Control the game computer is on (gameComputerDesktop). */
		bool gc_desktop_on = false;
		/** What the host chose for its desktop and for Game Mode (GcDesktop::Choice): the switch follows the mode. */
		int gc_desktop_choice = -1;
		int gc_desktop_game_choice = -1;
		/** What the host's own mouse and keys hold there, and where its pointer is over the picture. */
		std::unique_ptr<coplay::KeyMouseState> gc_desktop_own;
		/** The host's pointer has been over the picture since the window caught it: until then nothing goes. */
		bool gc_desktop_placed = false;
		/** The game computer takes Desktop packets (0.9.8 and newer: coplay::GcStatus::takes_desktop). */
		bool gc_takes_desktop = false;
		/** The host's own mouse and keys go to the game computer now: on, connected, and it takes them. */
		bool GcDesktopCapturing() const;
		/** The host's own state to the game computer, with the wheel moved by these steps. */
		void GcDesktopOwn(int wheel_y, int wheel_x);
		/** The host's own lets go of everything there (its menu opened, switched off, the window went). */
		void GcDesktopLetGo();
		/** Control the game computer cannot work with this game computer (older than 0.9.8): said once, and off. */
		void GcDesktopTooOld();
		/**
		 * Control the game computer as the game computer's mode (gc_mode) has it, now that it is known or
		 * changed: the host's choice for that mode, else on but in Game Mode. Lets go of everything first.
		 */
		void GcDesktopFollowMode();
		/** As a guest: the host lets us control its computer, and we do now. */
		bool GuestDesktopCapturing() const;
		void GcOnStatus(const coplay::GcStatus &status);
		/** Cancels a handshake that is still running (GcStop()); guarded by pc_players_mutex. */
		std::shared_ptr<coplay::GameComputerClient> gc_client_pending;
		/** The picture the guests get has another size (a game computer's). */
		void CoPlaySetPictureSize(int width, int height, int fps);

		void CoPlayInit(const StreamSessionConnectInfo &connect_info);
		void CoPlayStopThreads();
		void CoPlayFini();
		void CoPlayStartGuest();
		void CoPlayStopGuest(bool sleep_console = false);
		void CoPlayStopHost();
		void CoPlayStartRoom(const StreamSessionConnectInfo &connect_info, size_t max_guests);
		void CoPlayUpdateRoom();
		void CoPlayCheckRoom();
		void CoPlayFindCover();
		/** Set when the list of public rooms wants a picture of the game; the frame thread takes it. */
		QAtomicInteger<int> room_picture_wanted = 0;
		/** The backend's, which outlives every session (QmlBackend). */
		GameNight *game_night = nullptr;
		/** An encoded picture of the game (any role; the receiving or capturing thread). */
		void ClipVideo(coplay::VideoCodec codec, const uint8_t *data, size_t size);
		void ClipPlayers(const QVariantList &players);
		void ClipTalking(const QVariantMap &talking);
		/** A webcam's picture; empty when it went off. */
		void ClipCam(int slot, const QByteArray &jpeg);
		void ClipToldBy(const coplay::ClipNews &news);
		void ClipLogKeys();
		/** Sixty times a second while clips are kept: what everybody presses. */
		void ClipPresses();
		QTimer clip_presses;
		/** Each player's own picture as the clip has it (a data: address), and how they look (ClipStyle, skin). */
		QHash<int, QString> clip_people;
		QHash<int, QString> clip_styles;
		std::atomic<uint64_t> clip_keys{0};
		uint64_t clip_key_ms = 0;
		uint64_t clip_key_gap_ms = 0;
		/** Every 50 ms of a co-play session: the buttons pressed; every tenth, a half second for the game night. */
		void CoPlayNightTick();
		/** The Twitch channel for the public room list, kept for a room that starts later. */
		QString coplay_room_twitch;
		/** Logged in to Twitch: the login whose chat the viewer queue reads (CoPlayQueueChannel). */
		QString coplay_queue_twitch;
		bool coplay_queue_chat = false;
		void CoPlayUpdatePending();
		void CoPlayGuestLost(coplay::DisconnectReason reason);
		void CoPlayGuestQuit();
		/** The host made a new invite and handed it to us: joining again goes by it (CoPlayInviteReplaced). */
		void CoPlayTakeNewInvite(const coplay::Invite &invite);
		void CoPlayBeginRejoin(coplay::DisconnectReason reason);
		void CoPlayRejoinFinished(const std::shared_ptr<CoPlayRejoin> &job, const std::shared_ptr<coplay::Client> &client, const QString &error);
		void CoPlayCancelRejoin();
		void CoPlayOnEvent(ChiakiEvent *event);
		// Text chat, see streamsession_chat.cpp
		void CoPlayChatInit(bool previews);
		void CoPlayChatFini();
		QVariantMap CoPlayChatEntry(const coplay::ChatMessage &m, bool mine);
		void CoPlayChatAdd(const QVariantMap &entry, bool notify);
		void CoPlayChatSend(const QString &local_key, const QString &text, const coplay::ChatEmbed &embed, const QByteArray &image, uint32_t reply);
		/** The players' names, for mentions in the chat. */
		QStringList CoPlayNames() const;
		/** A message its writer deleted: a stand-in in the list. */
		void CoPlayChatMarkDeleted(QVariantMap &entry) const;
		/** Players (bit = slot) who asked to be left out of streams: their messages never go on the OBS overlay (OverlayChat()). */
		void CoPlayChatLeaveOut(uint32_t mask);
		void CoPlayOnChat(const coplay::ChatMessage &m);
		void CoPlayOnChatImage(const coplay::BlobRef &ref);
		/** The connection to the host, whichever it is right now (see joining again). */
		std::shared_ptr<coplay::Client> CoPlayClient() const;
		// Pictures: the original and the smaller one (streamsession_picture.cpp)
		void CoPlayPictureHost(coplay::HostConfig &config, coplay::HostCallbacks &callbacks, const StreamSessionConnectInfo &connect_info);
		void CoPlaySmallerWanted(bool wanted);
		void CoPlayPictureStop();
		void CoPlayPictureGuest(coplay::ClientCallbacks &callbacks);
		/** A guest: the decoder follows the codec of the parameter sets the host sends. */
		void CoPlayGuestCodecFor(const uint8_t *config, size_t size);
		/** The codec of the picture that comes now, as the decoder has it. */
		coplay::VideoCodec CoPlayGuestCodec() const;
		/** A guest: what the host said of its picture last, as coplayPicture shows it; empty before. */
		QVariantMap coplay_picture;
		/** A guest: the codec the decoder decodes now (ChiakiCodec), and the one of the original picture. */
		std::atomic<int> coplay_decoder_codec{-1};
		std::atomic<int> coplay_original_codec{0};
		/** The sharing side, if we share. */
		coplay::Host *CoPlayHost() const;
		/** The name the others know us by. */
		QString CoPlayOwnName() const;
		void CoPlayOnSharingStarted();
		// The router forwards the sharing port and the browsers' while sharing (coplayupnp.h)
		void CoPlayOpenPorts();
		/** May be called from any thread. */
		void CoPlayClosePorts();
		/** On our own thread: what the router said, into the session log once and to the stream menu. */
		void CoPlayPortsChanged();
		/**
		 * What the stream menu says about the router's ports; empty if nothing. open: every port is
		 * forwarded to this computer; no_public: the router has no internet address of its own.
		 */
		QString CoPlayPortsText(bool *open, bool *no_public) const;
		/** The router's own address on the internet while it forwards the sharing port here, else empty. */
		QString CoPlayRouterAddress() const;
		/** Supporters: tells the room links where one's room link leads now (the current invite). */
		void CoPlayUpdateRoomLink();
		/** Tells the viewer queue about the room: names, the room link, the invite for called viewers. */
		void CoPlayQueueRoom();
		/** Host: how the queue is now, for the guest that runs it (Host::SetQueueState). */
		void CoPlayQueueShare();
		/** Host: the guest that runs the queue pressed something (on_queue_control). */
		void CoPlayOnQueueControl(uint8_t slot, const QString &name, const coplay::QueueControl &control);
		/** Host: who runs the queue may have changed (a guest left): the room and the guests hear it. */
		void CoPlayQueueManagerCheck();
		/** Guest: the host lets us run its queue, or no longer (SessionState::queue_manager). */
		void CoPlayQueueManagingChanged(bool managing);
		/** Guest that runs the host's queue: sends a press (QueueControl). */
		void CoPlayQueueSend(const coplay::QueueControl &control);
		/** Guest that runs the host's queue: the queue as the window shows it, its clocks counted on. */
		QVariantMap CoPlayRemoteQueue() const;
		/** The room code leads to this session's invite (made when sharing starts, new with a new invite). */
		void CoPlayUpdateRoomCode();
		/** The project's relay was given up: the invites lead to this computer again, and the host is told why. */
		void CoPlayCheckRelayGone();
		/** What waited for the meeting point or the relay: the public room's place on the list, the room link, the queue's calls. */
		void CoPlayReachChanged();
		/** A relay is chosen and serves this session right now: only then the viewer queue calls anybody. */
		bool CoPlayRelayUp() const;
		/** The invite is about to go to people the host does not know (coplay::Host::KeyWentToStrangers()). */
		void CoPlayKeyWentToStrangers();
		QString CoPlayInviteFor(const QString &host) const;
		void CoPlayOnHaptics(uint8_t *buf, size_t buf_size);
		// A console on a capture card: the guests get the card's picture and sound
		/** Starts the card, before the console's session; nothing without one. */
		void CoPlayStartCard();
		void CoPlayStopCard();
		/** The card could not start or stopped: the guests get the console's again, the host is told why. */
		void CoPlayCardFailed(const QString &notice);
		void CoPlayUpdatePlayers();
		void CoPlayUpdateControllerKind();
		void CoPlayStartMedia();
		/** Opens the microphone once the game sound is open, see there. */
		void CoPlayOpenMicrophone();
		void CoPlayStartMicrophone();
		/** The game sound opened, or could not be: a microphone that waited for it opens now. */
		void CoPlaySoundSettled();
		void CoPlayUpdateMedia();
		void CoPlaySyncPlayers(const QVariantList &players);
		/** About to be removed or blocked by us, the host (CoPlayRemovedNames()). */
		void CoPlayNoteRemoved(int slot);
		void CoPlayOnVoice(int slot, const uint8_t *data, size_t size);
		void CoPlayOnCamFrame(int slot, const QByteArray &jpeg);
		void CoPlayMediaTick();
		/** As a guest: the music player and the want follow the host's music and our settings. */
		void CoPlaySyncMusic();
		/** Hosting: the music player, made when sharing starts, with the list kept from before. */
		void CoPlayMakeMusicFiles();
		/** Hosting: our files become the room's music (instead of a program's sound). */
		void CoPlayUseMusicFiles();
		/** Hosting: tells the room what plays now (coplay::MusicNow) and plays our own files here too. */
		void CoPlayUpdateMusicNow();
		/** Hosting: whose music plays changed (a friend's, or nobody's: slot 0). */
		void CoPlayOnDjChanged(uint8_t slot, const QString &name);
		/** A friend's music: our own files or program, sent to the host (where it lets us). */
		bool CoPlayOwnMusicOn() const;
		/** We may play music to the room: hosting, or a guest where the host lets guests. */
		bool CoPlayMayPlayMusic() const;
		/** As a guest: tells the host what our own music is now (MusicNowUp). */
		void CoPlaySendMusicNowUp();
		/** Hosting: a friend pressed a control of our music, where we let them. */
		void CoPlayOnMusicControl(const QString &who, const coplay::MusicControl &control);
		int CoPlayOwnSlot() const;
		void SendControllerState(ChiakiControllerState *state);
		static bool CoPlayVideoSampleCb(uint8_t *buf, size_t buf_size, int32_t frames_lost, bool frame_recovered, void *user);
		static void CoPlayAudioHeaderCb(ChiakiAudioHeader *header, void *user);
		static void CoPlayAudioFrameCb(uint8_t *buf, size_t buf_size, void *user);
		static void CoPlayGuestAudioSettingsCb(uint32_t channels, uint32_t rate, void *user);
		static void CoPlayGuestAudioFrameCb(int16_t *buf, size_t samples_count, void *user);

		void AdjustAdaptiveTriggerPacket(uint8_t *buf, uint8_t type);
		void WaitHaptics();
		void RetryHaptics(quint64 generation);

	private slots:
		void InitAudio(unsigned int channels, unsigned int rate);
		void InitMic(unsigned int channels, unsigned int rate);
		void InitHaptics();
		void Event(ChiakiEvent *event);
		/** A first connection that failed is tried again, after a pause. */
		void RetryStart();
		void DisconnectHaptics();
		void ConnectHaptics();
#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
		void ConnectSdeckHaptics();
		void StopSdeckHaptics();
#endif
		void QueueRumbleHaptics(uint16_t strength);
		void ConnectRumbleHaptics();

	public:
		explicit StreamSession(const StreamSessionConnectInfo &connect_info, QObject *parent = nullptr);
		~StreamSession();

		bool IsConnected()	{ return connected; }
		bool IsConnecting()	{ return connect_timer.isValid(); }

		void Start();
		void Stop();
		void GoToBed();
	Q_INVOKABLE bool RequestIDR();
		void ToggleMute();
		void SetLoginPIN(const QString &pin);
		void GoHome();
		QString GetHost() { return host; }
		bool IsPS5() const { return target_ps5; }
		QString GetNickname() const { return nickname; }
		QString GetPcSourceKind() const;
		int GetCoPlayHostSource() const;
		QVariantMap GetCoPlayJoinedRoom() const { return coplay_joined_room; }
		bool GetConnected() { return connected; }
		double GetMeasuredBitrate()	{ return measured_bitrate; }
		double GetAveragePacketLoss()	{ return average_packet_loss; }
		bool GetWeakConnection() const	{ return weak_connection; }
		quint64 DecoderFlushGeneration() const { return decoder_flush_generation.loadRelaxed(); }
		int GetFramesLost()		{ return frames_lost; }
		bool GetMuted()	{ return muted; }
		void SetMuted(bool enable)	{ if (enable != muted) ToggleMute(); }
		void SetAudioVolume(int volume) { audio_volume = volume; }
		bool GetCantDisplay()	{ return cant_display; }
		bool IsCoPlayGuest() const;
		bool IsPcSource() const { return pc_source; }
		/** The game runs on a game computer (docs/game-computer.md), not on this one. */
		bool IsGameComputer() const { return gc_remote; }
		int GetGameComputerSwitching() const { return gc_switching; }
		int GetGameComputerMode() const { return gc_mode; }
		bool GetGameComputerWaking() const { return gc_waking; }
		bool GetGameComputerTakesMic() const;
		QString GetGameComputerPicture() const;
		bool GetCoPlayGuestsSwitchModes() const { return gc_guests_switch_modes; }
		void SetCoPlayGuestsSwitchModes(bool on);
		bool GetGameComputerDesktop() const { return gc_desktop_on; }
		/** Control the game computer, on or off; kept for that game computer and its mode (GameComputerDesktopRemembered). */
		void setGameComputerDesktop(bool on);
		/** Asks the game computer to switch to its other mode (gameComputerMode): Game Mode or Desktop Mode. */
		Q_INVOKABLE void gameComputerSwitchMode();
		QString GetGameComputerName() const { return gc_name; }
		/**
		 * The link to a game computer as the stats overlay shows it (LinkStatsChanged): the round trip
		 * (ms), whole pictures a second, the bit rate its encoder has and a picture's time in it (µs);
		 * -1 where it is not known (no game computer, or one before 1.0.0 for the encoder).
		 */
		int GetLinkRttMs() const { return gc_link_rtt_ms; }
		/**
		 * There and back (ms) for the stream statistics: to a game computer (its link), to the host (a
		 * guest's link), to a console (measured as the session started); -1 where it does not apply
		 * (this computer) or is not known yet.
		 */
		int GetRoundTripMs() const;
		/** A picture's time in the decoder lately (ms), -1 where not known (StreamStats). */
		double GetDecodeMs() const;
		/**
		 * While hosting, each guest's connection for the statistics (from 1.0.1): what the host knows,
		 * and what the guest's app or page reports; empty otherwise.
		 */
		QList<StreamStats::GuestValues> GetCoPlayGuestStats() const;
		/**
		 * A guest: what the window counted this second (pictures shown, -1 without a picture; pictures
		 * dropped), for its report to the host, with the decoder's time.
		 */
		void NoteShownStats(int shown_fps, int dropped_this_second);
		int GetLinkFps() const { return gc_link_fps; }
		int GetLinkEncoderKbps() const { return gc_link_encoder_kbps; }
		int GetLinkEncodeUs() const { return gc_link_encode_us; }
		QString GetGameComputerKind() const { return gc_kind; }
		bool GetGameComputerCanPower() const;
		bool GetGameComputerCanLaunch() const;
		bool GetGameComputerWakes() const { return gc_can_wake; }
		QVariantList GetGameComputerGames() const { return gc_games; }
		QString GetGameComputerGamesProblem() const { return gc_games_problem; }
		bool GetGameComputerGamesLoading() const { return gc_games_loading; }
		QVariantList GetGameComputerPlayers() const;
		/**
		 * The host asks its game computer to sleep (1), restart (2) or shut down (3), a coplay::GcPowerAction;
		 * the session ends once it does, or a notice says why it cannot. Never for a guest.
		 */
		Q_INVOKABLE void gameComputerPower(int action);
		/** Asks the game computer for Steam's games (gameComputerGames). */
		Q_INVOKABLE void gameComputerListGames();
		/** Starts Steam's Big Picture there (appid 0) or a Steam game; a notice says when it cannot. */
		Q_INVOKABLE void gameComputerLaunch(int appid);
		/** No console session: the room of a console that sleeps (StreamSessionConnectInfo::coplay_asleep). */
		bool IsAsleepRoom() const { return asleep_room; }
		/** The guests wait when this session ends, for the one that comes next (asleep room, waking). */
		void SetKeepGuests(bool keep) { keep_guests = keep; }
		/**
		 * Another source takes this one's place while the room stays (QmlBackend::switchSource): the guests
		 * are told the host comes back in a moment (they join again by themselves, on the same port with the
		 * same invite), and `next` gets the room as it is: private or public, its invite's key, what it remembers
		 * of its players, the lock, the room size, who gets in, who controls. Call right before this session is taken apart.
		 */
		void CoPlayHandOver(StreamSessionConnectInfo &next);
		/** What CoPlayHandOver() gives `next` about the room, without stopping anything. */
		void CoPlayRemember(StreamSessionConnectInfo &next);
		/** Of that, whether the room is public and its invite's key alone, as they are now (New invite may have changed it since the rest was taken). */
		void CoPlayRememberKey(StreamSessionConnectInfo &next);
		/**
		 * The console's stream starts anew while the room stays (another bit rate from the room panel):
		 * it ends as a lost one does (ReconnectWanted()), and its owner makes the next from its connect info.
		 * False where there is no console stream to start anew.
		 */
		bool RestartConsoleStream();
		bool GetCoPlayConsoleAsleep() const;
		bool GetCoPlayTalkOnly() const;
		bool GetCoPlayMayWake() const;
		bool GetCoPlayWaking() const;
		/** Wakes the sleeping console: a guest asks the host, the host does it. */
		Q_INVOKABLE void coplayWake();
		QString GetPcSourceName() const;
		QString GetPcPadsProblem() const { return pc_pads_problem; }
		/** A guest whose host lets guests put the console to sleep when they leave. */
		bool CoPlayGuestMaySleep() const;
		bool IsCoPlayHosting() const;
		/** It has a room of its own: IsCoPlayHosting(), or not now, as its console is not there yet or was lost. */
		bool CoPlayHasRoom() const;
		QString GetCoPlayInvite() const;
		/** The invites as people see and copy them ("controltogether://…"); the ones above go to servers and apps. */
		QString GetCoPlayInviteShown() const;
		QString GetCoPlayInviteLanShown() const;
		QString GetCoPlayInvitePublicShown() const;
		QString GetCoPlayInviteIPv6Shown() const;
		/** With this computer's address on the local network. */
		QString GetCoPlayInviteLan() const;
		/** With its address on the internet; empty until that is known. */
		QString GetCoPlayInvitePublic() const;
		/** With its global IPv6 address; empty if it has none. */
		QString GetCoPlayInviteIPv6() const;
		/** The link for a friend's web browser; empty if this session takes no browsers. */
		QString GetCoPlayInviteWeb() const;
		QVariantMap GetCoPlayInviteCard() const;
		/** While sharing: whether friends elsewhere get in without a forwarded port, in a sentence. Empty when there is nothing to say. */
		QString GetCoPlayReachText() const;
		QString GetCoPlayHostCheck() const;
		/** Whether that sentence is good news. */
		bool GetCoPlayReachGood() const;
		bool GetCoPlayHadFriend() const;
		int GetCoPlayUnreached() const;
		QVariantList GetCoPlayHelpSteps() const;
		QString GetCoPlayHelpMessage() const;
		QVariantList GetCoPlayPlayers() const;
		/** coplayPlayers as our stream may show them: whoever asked to be left out as "Player N" (streampeople.h). */
		Q_INVOKABLE QVariantList coplayStreamPlayers() const;
		/** Whoever is in this place asked to be left out of streams (and is not us). */
		bool CoPlayLeftOut(int slot) const;
		/** Hosting: the names of the players removed or blocked in this session. */
		QStringList CoPlayRemovedNames() const;
		int GetCoPlayMixMode() const;
		QVariantMap GetCoPlayControl() const;
		QVariantMap GetCoPlayPicture() const;
		/** A guest: Auto (0), the original (1) or the smaller picture (2), from now on. */
		Q_INVOKABLE void setCoPlayPictureChoice(int choice);
		/** A host: whether guests may get the smaller picture, from now on. */
		Q_INVOKABLE void setCoPlayOfferSmaller(bool offer);
		QVariantMap GetCoPlayBitrate() const;
		/**
		 * A host: the bit rate from now on (kbit/s, 0 Auto), where coplayBitrate's kind allows it; the
		 * caller keeps it in Settings for the next session.
		 */
		Q_INVOKABLE void setCoPlayBitrate(int kbps);
		QVariantMap GetCoPlayPcSound() const;
		/** A host sharing this computer: its sound from now on (coplayPcSound's "from"); the caller keeps it in Settings. */
		Q_INVOKABLE void setCoPlayPcSound(const QVariantMap &from);
		QString GetCoPlayRoomLink() const;
		QString GetCoPlayRoomCode() const;
		/** The host's choices about who plays, applied to the session. */
		void CoPlayApplyControl(const QVariantMap &choices);
		/** Taking turns: tells this player half a minute before their turn begins. */
		void CoPlayArmTurnNotice();
		/** A new session key is in use: the invites, the public room, and who wants to know. */
		void CoPlayUseSecret(const std::array<uint8_t, 16> &secret); // a coplay::Secret
		/** coplayNewInvite(), and who in the room is handed it. */
		void CoPlayNewInvite(coplay::NewKeyFor tell);
		/** Empties the chat (a new group). */
		void CoPlayClearChat();
		void SetCoPlayMixMode(int mode);
		int GetCoPlayMaxGuests() const;
		void SetCoPlayMaxGuests(int max_guests);
		int GetCoPlayMaxGuestsLimit() const;
		/**
		 * The host: a new invite while the session runs. The ones handed out before do not get
		 * in any more; who is in stays, and is handed the new one (not who came through the viewer queue),
		 * so that they get back in when their connection breaks. The new key is kept for later sessions (CoPlayNewKey).
		 * A room that waits for its console comes back with it, and the host is told that who was in needs it.
		 */
		Q_INVOKABLE void coplayNewInvite();
		/** What the host is told then. */
		static QString CoPlayInviteForThoseWhoWereIn();
		/**
		 * The host removed or blocked a friend: out of the room first, if they are in, then a new invite for who else is.
		 * Who proved to be a friend (coplayLookForFriends()) is that one, whatever their name; of anybody else the
		 * name says it. They stay out for the rest of the session. Where that finds nobody, the new invite goes only to
		 * those who proved to be somebody else, and the host is told (coplay::FindFriend()).
		 */
		void CoPlayNewInviteWithout(const QString &fp, const QString &name);
		/** Asks who in the room is on the friends list, for a while: only friends answer, with their own app (docs/remote-desktop.md). */
		Q_INVOKABLE void coplayLookForFriends();
		/**
		 * Host: starts over with a new group while the game goes on: a new invite, everybody
		 * leaves (they are told the session has ended), the chat starts empty.
		 */
		Q_INVOKABLE void coplayStartOver();
		bool GetCoPlayVideoEnabled() const;
		bool GetCoPlayControllerOff() const { return controller_off; }
		void SetCoPlayControllerOff(bool off);
		bool GetCoPlayKeyMouseAllowed() const;
		bool GetCoPlayKeyMouse() const;
		void SetCoPlayKeyMouse(bool on);
		/** This window's mouse and keys go to the host's game now (QmlMainWindow::event). */
		bool CoPlayKeyMouseCapturing() const;
		/** A key, a mouse button or the wheel, while CoPlayKeyMouseCapturing() or CoPlayDesktopCapturing(). */
		void CoPlayKeyMouseEvent(QEvent *event);
		/** The mouse moved this many pixels, while CoPlayKeyMouseCapturing(). */
		void CoPlayKeyMouseMove(int dx, int dy);
		/** A menu took mouse and keys: what the host's game or computer still holds for us is let go of. */
		void CoPlayKeyMouseLetGo();
		void SetCoPlayVideoEnabled(bool enabled);
		bool GetPictureOff() const;
		bool GetSoundOff() const;
		/** A guest that lost the host and is joining again by itself. */
		bool IsCoPlayReconnecting() const;
		/** What to tell the user while that goes on. */
		QString CoPlayReconnectStatus() const;
		/**
		 * This session is an attempt to get a lost one back: if it cannot connect it says so
		 * at once instead of trying again by itself. Call before Start().
		 */
		void SetReconnectAttempt(bool attempt)	{ reconnect_attempt = attempt; }
		/**
		 * Valid from SessionQuit on: the connection to the console was lost (rather than ended)
		 * and connecting again is worth a try. Guests of a shared session are told to wait.
		 */
		bool ReconnectWanted() const	{ return reconnect_wanted; }
		/** Stop() or GoToBed() was called: whatever ends the session now, the user wanted it to end. */
		bool StopRequested() const	{ return stop_requested; }
		QVariantList GetCoPlayChat() const;
		/** The latest messages for the OBS overlay, without those of whoever asked to be left out of streams. */
		QJsonArray OverlayChat() const;
		int GetCoPlayChatUnread() const;
		bool GetCoPlayChatMentioned() const;
		/** Writes in the chat. A link in it gets a preview, made by this app; reply is the message it answers (0: none). */
		Q_INVOKABLE void coplaySendChat(const QString &text, qint64 reply = 0);
		/** Deletes one of this player's own messages for everybody. */
		Q_INVOKABLE void coplayDeleteChat(qint64 seq);
		Q_INVOKABLE void coplayMarkChatRead();
		QVariantMap GetCoPlayChatMarks() const;
		/** This player's reaction to a message: given, or taken back if it was given already. */
		Q_INVOKABLE void coplayReact(qint64 seq, const QString &emoji);
		/**
		 * An emote of ours (web/js/emotemotion.js: a pack and its 0..7), to everybody and back through
		 * coplayEmote. Only from a pack we own; false sooner than a second after the last one.
		 */
		Q_INVOKABLE bool coplaySendEmote(const QString &pack, int index);
		/** The emote packs we may send, in the packs' order ("free" first; a supporter every one). */
		Q_INVOKABLE QStringList coplayEmotePacks() const;
		/** Whether we support the project (every pack is ours). */
		Q_INVOKABLE bool coplayEmoteSupporter() const;
		QVariantMap CoPlayEmoteWheel() const { return emote_wheel; }
		/** Read marks or reactions changed (host or guest). */
		void CoPlayOnChatMarks();
		// Where the chat reaches the host or the guest's connection (streamsession_coplay.cpp)
		void CoPlaySendChatRead(uint32_t seq);
		void CoPlaySendReaction(uint32_t seq, const std::string &emoji, bool on);
		// Emotes (streamsession_emotes.cpp); where they reach the host or the guest's connection (streamsession_coplay.cpp)
		bool CoPlaySendEmoteToRoom(const std::string &pack, uint8_t index, const std::string &proof);
		void CoPlayOnEmote(const coplay::Emote &e);
		/** An emote for your game night's next half second (CoPlayOnEmote): who sent it, its id. */
		void CoPlayNightEmote(int slot, const QString &id);
		/** Keys 1 to 8, unless the keyboard plays with them: an emote of the chosen pack. True if it was one. */
		bool EmoteKey(QKeyEvent *event);
		/** Create held: the wheel; it and what is pressed with it stay out of the game. */
		void EmoteCombo(ChiakiControllerState *state);
		void EmoteWheelUpdate();
		QString EmotePackNow() const;
		struct EmoteHold
		{
			bool held = false;
			/** An emote went, or the pack changed, while it was held: no press of Create for the game. */
			bool used = false;
			bool shown = false;
			/** Down when Create went down: they go on to the game until let go. */
			uint32_t before = 0;
			/** The wheel's buttons pressed since, each acts once until let go. */
			uint32_t seen = 0;
			qint64 since = 0;
			int lit = -1;
			qint64 lit_at = 0;
			QString pack;
			/** After a hold that sent nothing: Create for the game until then. */
			qint64 tap_until = 0;
		} emote_hold;
		QTimer *emote_hold_timer = nullptr;
		QVariantMap emote_wheel;
		void CoPlaySendDelete(uint32_t seq);
		coplay::ChatMarks CoPlayFetchChatMarks();
		Q_INVOKABLE void coplayKick(int slot);
		/**
		 * Each their own controller on this computer: makes a guest player `number` (2..4); whoever
		 * was that player gets the guest's old number, or watches if it had none.
		 */
		Q_INVOKABLE void coplaySetPlayerNumber(int slot, int number);
		/** A game on this computer: lets a guest use mouse and keyboard in it, or not. */
		Q_INVOKABLE void coplaySetKeyMouse(int slot, bool allowed);
		/**
		 * Remote desktop (docs/remote-desktop.md): lets a guest control this computer (a game on
		 * it, or the game computer), or not. Only in a private session; for this session only.
		 */
		Q_INVOKABLE void coplaySetDesktop(int slot, bool allowed);
		/** Takes remote desktop back from everybody, and from friends who join later (the red bar's Stop). */
		Q_INVOKABLE void coplayStopDesktop();
		/**
		 * Friends may control this computer (docs/remote-desktop.md): every guest who proves to be on
		 * the friends list gets remote desktop, but one the host took it back from in the player's
		 * menu. Off takes it back from those it gave it to. Private sessions only, this session only.
		 */
		Q_INVOKABLE void coplaySetFriendsDesktop(bool on);
		bool GetCoPlayFriendsDesktop() const { return desktop_for_friends; }
		/** The friends list, for Friends may control this computer (hosting). */
		void SetFriends(FriendsClient *friends);
		/** As a guest: control the host's computer (where it lets us), or play again. */
		Q_INVOKABLE void coplaySetDesktopOn(bool on);
		/**
		 * Where the pointer is over the picture (0..1 each way), while we control the host's computer
		 * as a guest, or our own game computer as its host (Control the game computer).
		 */
		void CoPlayDesktopPointer(double x, double y);
		/** A key the system would keep (the Windows key, Alt+Tab), taken from it meanwhile. */
		void CoPlayDesktopKey(uint8_t hid, bool down);
		/** This window's pointer, clicks and keys go to a computer over its picture now (QmlMainWindow::MouseCatch::Desktop). */
		bool CoPlayDesktopCapturing() const;
		/**
		 * The other computer's pointer is drawn into the picture (remote desktop): this computer's own is
		 * then hidden over it. Not in Steam's Game Mode, where gamescope draws none into what it shares
		 * (a guest knows the mode only where the host lets guests switch it).
		 */
		bool CoPlayDesktopPointerShown() const;
		/** Hosting: remote desktop can be given here (a game on this computer or a game computer, a private session). */
		bool GetCoPlayDesktopPossible() const;
		/** Hosting: who may control this computer now, by name. */
		QStringList GetCoPlayDesktopGuests() const;
		bool GetCoPlayDesktopAllowed() const;
		bool GetCoPlayDesktopOn() const;
		/** Removes a guest and keeps it out for the rest of the session. */
		Q_INVOKABLE void coplayBlock(int slot);
		/** Lets somebody who knocks in, or not (id from coplayPending). */
		Q_INVOKABLE void coplayAdmit(const QString &id, bool allow);
		bool GetCoPlayPublic() const;
		/** It shares with the public rooms' key: public, or made private by itself since (the relay was gone). */
		bool CoPlayUsesPublicKey() const;
		QString GetCoPlayRoomTitle() const;
		QString GetCoPlayRoomGame() const;
		/** The page for browsers (no invite in it); empty when we do not host. */
		QString GetCoPlayWebPage() const;
		/** We host and friends may join from a web browser. */
		bool GetCoPlayWebGuestsOn() const;
		QString GetCoPlayRoomProblem() const;
		int GetCoPlayJoinPolicy() const;
		void SetCoPlayJoinPolicy(int policy);
		bool GetCoPlayLocked() const;
		void SetCoPlayLocked(bool locked);
		QVariantList GetCoPlayPending() const;
		/** The game the console runs, for the list of public rooms. */
		void SetCoPlayRoomGame(const QString &game, const QString &title_id);
		/** The host's Twitch channel for the public room list, or empty: not streaming, or not shown. */
		void SetCoPlayRoomStream(const QString &twitch_login);
		/** What viewer actions press right now (idle to let go); goes out with the player's own input. */
		void SetViewerInput(const ChiakiControllerState &state);
		QString CoPlayRoomTwitch();
		/** True once for each picture of the game the list of public rooms wants (any thread). */
		bool TakeRoomPictureRequest() { return room_picture_wanted.fetchAndStoreRelaxed(0) != 0; }
		/** A picture of the game (a small JPEG) for the list of public rooms. */
		void CoPlayRoomPicture(const QByteArray &jpeg);
		/** Your game night (gamenight.h): this session feeds its moments while the evening runs. */
		void SetGameNight(GameNight *night) { game_night = night; }

		// Clips (streamsession_clips.cpp, clips.h): what this session gives to the last seconds
		/** Clips were switched on while it runs: who is there now. */
		void ClipBegin();
		/** We saved a clip of this many seconds: everybody in the session is told. */
		void ClipTell(int seconds);
		Q_INVOKABLE void coplaySetCanControl(int slot, bool allowed);
		/** Host: who plays, any of policy, mayPass, turnMinutes, hostTakesTurns, skipAbsent, guestSystemButtons. */
		Q_INVOKABLE void coplaySetControl(const QVariantMap &choices);
		/** Host: this player plays now (a new turn). Guest in control: hands it to that player (0: the host). */
		Q_INVOKABLE void coplayGiveControl(int slot);
		/** Taking turns: the own turn ends, or for the host, the current one. */
		Q_INVOKABLE void coplayEndTurn();
		/** Host, taking turns: the clock stands still, or runs again. */
		Q_INVOKABLE void coplayPauseTurns(bool paused);
		/** Host, taking turns: more minutes for the current turn. */
		Q_INVOKABLE void coplayExtendTurn(int minutes);
		/** Host, taking turns: moves a player earlier (-1) or later (+1) in the order. */
		Q_INVOKABLE void coplayMoveInTurns(int slot, int delta);
		/** Host, taking turns: the order, by place; who it leaves out keeps their order after it. */
		Q_INVOKABLE void coplaySetTurnOrder(const QVariantList &places);
		Q_INVOKABLE void coplayCopyInvite();
		Q_INVOKABLE void coplayCopyInviteLan();
		Q_INVOKABLE void coplayCopyInvitePublic();
		Q_INVOKABLE void coplayCopyInviteIPv6();
		Q_INVOKABLE void coplayCopyInviteWeb();
		/** Sharing our session, or taking part in somebody else's. */
		bool IsCoPlayActive() const;
		bool GetCoPlayVoiceOn() const;
		void SetCoPlayVoiceOn(bool on);
		bool GetCoPlayMicMuted() const;
		void SetCoPlayMicMuted(bool muted);
		bool GetCoPlayDeafened() const;
		void SetCoPlayDeafened(bool deafened);
		bool GetCoPlayCameraOn() const;
		void SetCoPlayCameraOn(bool on);
		bool GetCoPlayCameraSupported() const;
		/** Who is talking right now: slot (as text) -> true. */
		QVariantMap GetCoPlayTalking() const;
		/** Changes with every new webcam picture, of anybody. */
		int GetCoPlayCamSerial() const;
		/** Stops playing one player on this computer only. */
		Q_INVOKABLE void coplaySetPlayerMuted(int slot, bool muted);
		/** Hosting: the programs whose sound can be shared as the room's music (PcSource::Target maps). */
		Q_INVOKABLE QVariantList coplayMusicPrograms() const;
		/** Hosting: shares this program's sound as the room's music, instead of what played before. */
		Q_INVOKABLE void coplayShareMusic(const QVariantMap &program);
		Q_INVOKABLE void coplayStopMusic();
		bool GetCoPlayMusicShared() const;
		QString GetCoPlayMusicTitle() const;
		QString GetCoPlayMusicUnsupported() const;
		// Hosting: our own music files as the room's music (roommusicfiles.h)
		/** Asks for music files (or a folder) and adds them; with nothing playing, the first starts. */
		Q_INVOKABLE void coplayMusicChooseFiles();
		Q_INVOKABLE void coplayMusicChooseFolder();
		/** Files and folders dropped on the player (file:// addresses). */
		Q_INVOKABLE void coplayMusicAdd(const QVariantList &urls);
		Q_INVOKABLE void coplayMusicPlay(int index);
		/** Pause, or play (the list's first track with nothing chosen yet). */
		Q_INVOKABLE void coplayMusicToggle();
		Q_INVOKABLE void coplayMusicNext();
		Q_INVOKABLE void coplayMusicPrevious();
		Q_INVOKABLE void coplayMusicSeek(double ms);
		Q_INVOKABLE void coplayMusicRemove(int index);
		Q_INVOKABLE void coplayMusicMove(int from, int to);
		Q_INVOKABLE void coplayMusicClear();
		Q_INVOKABLE void coplayMusicSetShuffle(bool on);
		Q_INVOKABLE void coplayMusicSetRepeat(int mode);
		/**
		 * A guest presses a control on the card of what plays ("toggle", "next", "previous",
		 * "seek" with `ms`): its own music it plays to the room, or the host's where it lets guests.
		 */
		Q_INVOKABLE void coplayMusicPress(const QString &what, double ms = 0);
		bool GetCoPlayMusicMayPlay() const;
		/** A song of the host's list now, or after the one that plays (`next`). */
		Q_INVOKABLE void coplayMusicChoose(int index, bool next);
		/** Hosting: our Spotify Jam for the room (a link of open.spotify.com or spotify.link), or "" for none; false if it is no such link. */
		Q_INVOKABLE bool coplaySetMusicJam(const QString &link);
		QVariantList GetCoPlayMusicUpNext() const;
		bool GetCoPlayMusicMayChoose() const;
		QString GetCoPlayMusicJam() const;
		QVariantMap GetCoPlayMusicNow() const;
		QVariantList GetCoPlayMusicTracks() const;
		int GetCoPlayMusicCurrent() const;
		bool GetCoPlayMusicShuffle() const;
		int GetCoPlayMusicRepeat() const;
		bool GetCoPlayMusicFiles() const;
		/** The settings of the room's music changed (QmlSettings::coplayMusicChanged). */
		void CoPlaySetMusicSettings(int volume, bool muted, bool duck, bool in_streams);
		/** Host only: stops passing a guest's microphone on to everybody. */
		Q_INVOKABLE void coplaySetSilenced(int slot, bool silenced);
		/** Host only: stops passing a guest's webcam, or what it writes in the chat, on to everybody. */
		Q_INVOKABLE void coplaySetCamBlocked(int slot, bool blocked);
		Q_INVOKABLE void coplaySetChatBlocked(int slot, bool blocked);
		/** The viewer queue (docs/viewer-queue.md): on with a relay only. */
		QVariantMap GetCoPlayQueue() const;
		Q_INVOKABLE void coplayQueueOn(bool on);
		/** seats, turnMinutes, subscribersFirst, skipAbsent, twitchOnly, open, mic, camera, chat */
		Q_INVOKABLE void coplayQueueSet(const QVariantMap &choices);
		Q_INVOKABLE void coplayQueueRoundOver();
		Q_INVOKABLE void coplayQueueKeepRound();
		Q_INVOKABLE void coplayQueueRemove(const QString &entry);
		/** which: 0 microphone, 1 webcam, 2 chat */
		Q_INVOKABLE void coplayQueueOwn(const QString &entry, int which, bool on);
		/** "!join CODE" in one of the streamer's chats (StreamChat::Joined). */
		void CoPlayQueueJoin(const ViewerQueueHost::JoinProof &proof);
		/** The streamer's Twitch login (empty: not logged in to Twitch), and whether any chat is read for "!join". */
		QString CoPlayQueueChannel() const { return coplay_queue_twitch; }
		/** One of the stream's chats is read now, so viewers can type "!join CODE" there. */
		bool CoPlayQueueReadsChat() const { return coplay_queue_chat; }
		void SetCoPlayQueueChannel(const QString &login, bool chat);
		/**
		 * Host only: lets the guest in `slot` run the viewer queue (docs/viewer-queue.md, "A guest runs the queue"),
		 * 0 takes it back. That guest sees the queue's window, its card goes on that guest's stream, and that
		 * guest's Twitch chat is read for "!join"; this app keeps letting viewers in, through the relay.
		 */
		Q_INVOKABLE void coplayQueueManager(int slot);
		/** A guest the host lets run its queue (the queue's window, card and key are ours to use). */
		bool CoPlayQueueManaging() const;
		/** A player's latest webcam picture (JPEG) for the overlay's pages, and a number that changes with each one. */
		QByteArray CoPlayCamJpeg(int slot, quint64 *serial = nullptr);
		/** The conversation for the stream overlay; see VoiceChat::SetTap(). */
		void CoPlaySetOverlayAudio(bool enabled, bool include_own);
		QByteArray CoPlayReadOverlayAudio();
		/** Our live stream gets the voices and our own microphone, as asked (both false: neither). */
		void CoPlaySetLiveAudio(bool voices, bool own_mic);
		/** We are on air (or not any more): the others see it next to our name. */
		void CoPlaySetLive(bool live);
		/** Asks everybody else to leave us out of their live streams (voice, webcam, name). */
		void CoPlaySetLeaveMeOut(bool leave_out);
		void CoPlayMicPermissionResult(bool granted);
		/** Everything the stream overlay shows: players, who is in control, what everybody presses. */
		QJsonObject OverlayState();
		/**
		 * What everybody presses right now, for drawing controllers on the game picture:
		 * one entry per player slot ("0", "1", ...) plus "combined", each with
		 * b (buttons), l2, r2, lx, ly, rx, ry.
		 */
		Q_INVOKABLE QVariantMap coplayPadStates();
		/**
		 * The display drew everybody's controller (states as coplayPadStates() gave them): the others' presses
		 * are heard (presssounds.h), each from `places` (slot -> -1 left edge .. 1 right edge of the picture).
		 * on and volume: the settings (coplayPressSounds, coplayPressVolume); off closes their output.
		 */
		Q_INVOKABLE void coplayPressLook(const QVariantMap &states, const QVariantMap &places, bool on, int volume);
		/** Ourselves as an entry of the player list, for when nobody else is in the session. */
		Q_INVOKABLE QVariantMap coplayOwnPlayer();
		/** As a guest: ask the host for everybody's inputs (only needed while something shows them). */
		Q_INVOKABLE void coplaySetWantInputs(bool wanted);
		/** A player's picture by the id the overlay state gives; empty if unknown, or not for streams. */
		QByteArray CoPlayAvatarData(const QString &id);
		ChiakiErrorCode ConnectPsnConnection(QString duid, bool ps5);
		void CancelPsnConnection(bool stop_thread);

		ChiakiLog *GetChiakiLog()				{ return log.GetChiakiLog(); }
		QList<Controller *> GetControllers()	{ return controllers.values(); }
		ChiakiFfmpegDecoder *GetFfmpegDecoder()	{ return ffmpeg_decoder; }
		/**
		 * A game computer's HDR10 picture: its mastering and light levels (HdrMeta) on a decoded frame
		 * that does not carry them itself, for the renderer's tone mapping. The frame thread.
		 */
		void GcFrameHdr(AVFrame *frame);
#if CHIAKI_LIB_ENABLE_PI_DECODER
		ChiakiPiDecoder *GetPiDecoder()	{ return pi_decoder; }
#endif
		void HandleKeyboardEvent(QKeyEvent *event);
		/** Whose keys, mouse buttons and mouse movement count as this session's controller; it outlives the session. */
		void SetKeyMouse(KeyMouse *key_mouse);
		/** Whether the keyboard plays as a controller in this session. */
		bool KeyboardPlays() const { return keyboard_controller_enabled; }
		void HandleTouchEvent(QTouchEvent *event, qreal width, qreal height);
		void HandleDpadTouchEvent(ChiakiControllerState *state, bool placeholder = false);
		void HandleMouseReleaseEvent(QMouseEvent *event);
		void HandleMousePressEvent(QMouseEvent *event);
		void HandleMouseMoveEvent(QMouseEvent *event, qreal width, qreal height);
#if CHIAKI_GUI_ENABLE_SPEEX
		bool ProcessMicFrame(int16_t *echo_buf);
#endif
		void QueueMicData(const uint8_t *micdata, size_t micdata_size);
		void DrainMicRingBuffer();
		void ReadMic(const QByteArray &micdata);

		void BlockInput(bool block) { input_block = block ? 1 : 2; SendFeedbackState(); }

	signals:
		void FfmpegFrameAvailable();
		void RumbleHapticPushed(uint16_t strength);
#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
		void SdeckHapticPushed(haptic_packet_t packetl, haptic_packet_t packetr);
#endif
		void DualSenseIntensityChanged(uint8_t intensity);
		void SessionQuit(ChiakiQuitReason reason, const QString &reason_str);
		void LoginPINRequested(bool incorrect);
		void DataHolepunchProgress(bool finished);
		void AutoRegistSucceeded(const ChiakiRegisteredHost &host);
		void NicknameReceived(QString nickname);
		void ConnectedChanged();
		void MeasuredBitrateChanged();
		void AveragePacketLossChanged();
		void WeakConnectionChanged();
		void CoPlayBitrateChanged();
		void CoPlayPcSoundChanged();
		void FramesLostChanged();
		void MutedChanged();
		void CantDisplayChanged(bool cant_display);
		void FecFailure();
		void CoPlayChanged();
		void CoPlayQueueChanged();
		/** A game on this computer: the game found in what is shared changed (empty: none). */
		void PcGameChanged(const QString &game);
		void GameComputerSwitchingChanged();
		/** The link to the game computer has new numbers (GetLinkRttMs() and the others). */
		void LinkStatsChanged();
		void GameComputerGamesChanged();
		void GameComputerPlayersChanged();
		void GameComputerMediaChanged();
		/** The game computer (its id) does not know this app any more: it has to pair again. */
		void GameComputerNotPaired(const QString &id);
		/**
		 * Control the game computer was switched on or off in a mode (a coplay::GcMode): kept for that game
		 * computer (its id) and that mode for next time, a GcDesktop::Choice (kAutomatic: by the mode again).
		 */
		void GameComputerDesktopRemembered(const QString &id, int mode, int choice);
		void CoPlayMediaChanged();
		void CoPlayMusicChanged();
		void CoPlayMusicListChanged();
		void CoPlayTalkingChanged();
		void CoPlayCamChanged();
		void CoPlayReconnectingChanged();
		void CoPlayChatChanged();
		/**
		 * Somebody else wrote something new (not what was said before we came). Named like a QML
		 * signal on purpose: a handler in QML ("onCoplayChatMessage") only finds a signal whose name
		 * starts with a small letter, and the notes on the game picture were never shown while this
		 * was "CoPlayChatMessage".
		 */
		void coplayChatMessage(const QVariantMap &message);
		/** Something the user should be told, e.g. that the port for sharing is taken. */
		void CoPlayNotice(const QString &text);
		/** A guest's session is over: the host ended it, or removed this guest (kicked). */
		void CoPlayEnded(bool kicked);
		/** A viewer from a streamer's queue: the host ended the turn. */
		void CoPlayTurnOver();
		/** coplayNewInvite() made a new key: the private sessions' one, or the public room's. */
		void CoPlayNewKey(const QString &key, bool public_room);
		/** A guest: the host made a new invite and handed it to us. The one we came with (`before`) leads in no more. */
		void CoPlayInviteReplaced(const QString &before, const QString &invite);
		/** Host: a guest left and asked for the console to be put to sleep, and guests may. */
		void CoPlaySleepRequested(const QString &name);
		/** Somebody in the room wants the sleeping console woken: a guest's name, or empty for the host. */
		void CoPlayWakeRequested(const QString &name);
		/** Host: somebody knocks on the public room, and `more` others with them (QML: onCoplayKnock). */
		void coplayKnock(const QString &name, int more);
		/** Somebody's emote, ours too: {slot, id, pack, index, mine} (QML: onCoplayEmote). */
		void coplayEmote(const QVariantMap &emote);
		/** Somebody else in the session saved a clip of the last seconds. */
		void clipSavedBy(const QString &name, int seconds);
		/** Create (or Share, View) held and the right stick pressed: save a clip. */
		void clipComboPressed();
		/** An emote of a pack whose file the app has not (yet): LiveEmotes fetches it, its next emotes show. */
		void coplayEmotePackWanted(const QString &pack);
		void coplayEmoteWheelChanged();

	private slots:
		void UpdateGamepads();
		void DpadSendFeedbackState();
		void SendFeedbackState();
		/** KeyMouse's controller looks different: it goes out with the rest. */
		void KeyMouseChanged();
};

Q_DECLARE_METATYPE(ChiakiQuitReason)
#if CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
Q_DECLARE_METATYPE(haptic_packet_t)
#endif

#endif // CHIAKI_STREAMSESSION_H
