// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Play Together: the parts of StreamSession that share a console session with
// other people (host) or take part in somebody else's (guest).
//
// Host:  everything the console sends is passed on to the guests untouched, and
//        the guests' controllers are merged with ours before the state goes to
//        the console.
// Guest: there is no console connection. Video, audio, haptics and controller
//        feedback come from the host and are fed into the same decoders and
//        controller code a console session uses.

#include <streamsession.h>
#include <coplayaddress.h>
#include <coplaycamera.h>
#include <camdecoder.h>
#include <voicechat.h>
#include <roommusic.h>
#include <presssounds.h>
#include <roommusicfiles.h>
#include <safeimage.h>
#include <livestream.h>

#include <chiaki/time.h>
#include <chiaki/video.h>

#include <coplay/web.h>
#include <coplay/blob.h>
#include <coplay/client.h>
#include <coplay/gamecomputer.h>
#include <coplay/host.h>
#include <coplay/invite.h>
#include <coplay/reachhelp.h>
#include <coplay/relay.h>
#include <coplay/socket.h>
#include <coplay/video.h>

#include "coplaymeet.h"
#include "clippieces.h"
#include "gamenight.h"
#include "coplayrooms.h"
#include "coplayupnp.h"
#include "keymap.h"
#include "pcsource.h"
#include "shownlink.h"
#include "streampeople.h"
#include "supporterlinks.h"
#include "viewerqueuehost.h"
#include "skins.h"

#include <QBuffer>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QClipboard>
#include <QFileDialog>
#include <QFileInfo>
#include <QUrl>
#include <QGuiApplication>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QPainter>
#include <QHash>
#include <QJsonArray>
#include <QMutex>
#include <QMutexLocker>
#include <QPointer>
#include <QTimer>

#include <bitset>
#include <QRegularExpression>
#include <QSet>
#include <QVariantMap>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>

/** One try to find the host again; it is asked every quarter of a second during this time. */
static const uint32_t kRejoinAttemptMs = 2000;
/** A guest that could not join again after this long gives up. */
static const uint64_t kRejoinTimeoutMs = 90 * 1000;
/** Ending a session waits this long at most for the thread that is joining again. */
static const int kRejoinCancelWaitMs = 300;
/**
 * A host that is getting its console back needs a moment to take its old session apart;
 * asked at once, it may still answer and then go silent.
 */
static const int kRejoinHostBackDelayMs = 1500;

/**
 * A guest joining again after it lost the host. Shared between the session and the
 * thread that looks for the host: that thread is never waited for longer than a moment
 * (looking up a host name can take long), so it may outlive the session.
 */
struct CoPlayRejoin
{
	std::mutex mutex; // everything below
	std::condition_variable changed;
	bool cancelled = false;
	bool finished = false;
	std::shared_ptr<coplay::Client> attempt; // the one that is connecting right now
};

struct CoPlayState
{
	// host
	std::unique_ptr<coplay::Host> host;
	std::atomic<bool> hosting{false};
	/** The host starts, stops and gets a new invite (CoPlayNewInvite()) one after the other, whichever thread it is. */
	QMutex host_mutex;
	QString host_name;

	// guest
	// The connection to the host. Joining again replaces it, on the session's own thread and
	// while no receiving thread runs; any other thread takes its reference with client_mutex.
	std::shared_ptr<coplay::Client> client;
	QMutex client_mutex;
	std::shared_ptr<const coplay::ClientConfig> client_config;
	coplay::ClientCallbacks client_callbacks;
	bool auto_rejoin = false;
	std::shared_ptr<CoPlayRejoin> rejoin; // session's thread; set while joining again
	QString rejoin_status;
	std::atomic<bool> guest_quit_sent{false};
	/** The host lets guests put the console to sleep when they leave (from the session state). */
	std::atomic<bool> may_sleep{false};
	/** The host's console sleeps and the room stays; and whether this guest may wake it, and asked. */
	std::atomic<bool> console_asleep{false};
	/** The host shares no game: the players only talk. */
	std::atomic<bool> talk_only{false};
	/** A guest: the host's game computer switches modes, and whether guests may (StreamInfo::gc_…). */
	std::atomic<int> room_gc_switching{0};
	std::atomic<int> room_gc_mode{0};
	std::atomic<bool> may_wake{false};
	bool wake_asked = false;
	/** The host lets this guest use mouse and keyboard; and whether it does now. */
	std::atomic<bool> key_mouse_allowed{false};
	bool key_mouse_on = false;
	/** Remote desktop: the host lets us control its computer (SessionState::desktop), and we do. */
	std::atomic<bool> desktop_allowed{false};
	bool desktop_on = false;
	coplay::KeyMouseState key_mouse;
	std::atomic<bool> audio_ready{false};
	coplay::Feedback applied_feedback;
	bool applied_any = false;
	coplay::AudioHeader applied_audio;
	std::vector<uint8_t> video_buf;
	uint64_t bitrate_window_start_ms = 0;
	uint64_t bitrate_window_bytes = 0;

	std::vector<coplay::Participant> participants; // receiving thread only

	// both
	ChiakiAudioSink opus_sink = {};
	QMutex mutex; // everything below
	QVariantList players;
	int mix_mode = 0;
	/** Who plays, as the host said last, and when (ms since the epoch); a guest's. */
	coplay::ControlState control;
	bool has_control = false;
	qint64 control_at_ms = 0;
	/** The host's own choice: whether it takes turns too. */
	bool host_takes_turns = true;
	/** Supporters: one's room link and the key it is kept with (GUI thread); empty name: none. */
	RoomLinks *room_links = nullptr;
	QTimer *room_link_timer = nullptr;
	QString room_link_name;
	/** The name as its owner writes it, for the room's preview (supporter::ValidSpelling()); may be empty. */
	QString room_link_spelling;
	QString room_link_key;
	bool room_link_live = false;
	QString room_link_error;
	/** The viewer queue while hosting (GUI thread); null until first turned on. */
	ViewerQueueHost *queue = nullptr;
	/** Host: the guest that runs the queue as last seen (to notice it leaving), its Twitch login ("" none), and whether it reads a chat for "!join". */
	uint8_t queue_manager_seen = 0;
	QString queue_manager_twitch;
	bool queue_manager_chat = false;
	/** Guest: who runs the host's queue (SessionState::queue_manager), and whether it is us. */
	std::atomic<uint8_t> queue_manager{0};
	std::atomic<bool> queue_managing{false};
	/** Guest that runs it (GUI thread): how the host's queue is, its state as the window reads it, when that was heard, the host's name. */
	coplay::QueueNow queue_now;
	QVariantMap queue_remote;
	qint64 queue_now_at = 0;
	QString queue_host_name;
	/** The host's own supporter key is valid: the heart next to its name. */
	bool own_supporter = false;
	/** How often a friend found this session at the meeting point and never got in (on_friend_unreached). */
	int unreached = 0;
	/** Somebody was in this room, or in the one it goes on from. */
	bool had_friend = false;
	/** Taking turns: tells this player half a minute before their turn (GUI thread). */
	QTimer *turn_notice = nullptr;
	/** Whose turn it was when this player was last told that theirs is next. */
	int turn_noticed_after = -2;
	QString invite;
	// What the invites are made of; set once before sharing starts
	coplay::Secret invite_secret{};
	uint16_t invite_port = 0;
	QString invite_address; // what the user wants in the invite, if anything
	/** A relay of the host's own: every invite leads there, and its address replaces this computer's. */
	QString relay_host;
	/** The project's relay, which the session goes on without if it turns the host away. */
	bool relay_project = false;
	/** The relay's link, and where the limit it says is kept for the next session (CoPlayRelayLimit). */
	QString relay_link;
	Settings *settings = nullptr;
	/** Its limit was heard this session. */
	bool relay_limit_heard = false;
	/** What the invites name without a relay: this computer's port and the address the user set. */
	uint16_t own_port = 0;
	QString own_address;
	QString invite_lan;
	QString stun_server;
	// Joining without a forwarded port: whether a meeting point is asked, and what
	// the invites say about it (nothing for the built-in one)
	bool meet_on = false;
	std::string invite_meet;
	/** The page friends in a web browser open; empty if this session takes none. */
	std::string web_page;
	/** The UDP port all browsers come in on; 0 when they take none, or a port of their own each. */
	uint16_t web_port = 0;
	/**
	 * The router opens the sharing port and the browsers' while this session is shared
	 * (coplayupnp.h); null if the host does not let the app ask. Made before any thread runs.
	 */
	std::unique_ptr<CoPlayPortMapping> ports;
	/** What the session log said last about them, so that it says each outcome once. */
	QString ports_logged;
	// A public room (coplayrooms.h): on the list while it is shared, with its own key
	bool is_public = false;
	/** It was one until the project's relay turned it away (CoPlayCheckRelayGone()): it stays private, with that key's successor. */
	bool was_public = false;
	/** On the list only while guests of this room get to this host: the meeting point has its note, a relay chosen serves it. */
	coplay::ListedRoom room_place;
	bool room_ready = false;
	/** The project's relay is gone: the room link, which anybody may have, leads here no more this session. */
	bool room_link_off = false;
	/** The room link waits for the relay to be there. */
	bool room_link_waits = false;
	CoPlayRoomAnnouncer *room = nullptr; // a child of the session
	CoPlayRoomAnnouncer::Room room_info;
	/** The list of rooms, which also keeps room codes; empty when it is switched off. */
	QString rooms_url;
	/** The session's room code on that list (a child of the session); null before sharing. */
	CoPlayRoomCode *room_code = nullptr;
	/** What the game runs on, as rooms say it: "ps5", "ps4", "pc", "xbox", or empty for just talking. */
	QString console;
	/** The players' pictures as the list takes them (64x64 JPEG), by picture id; made once each. */
	QHash<QString, QByteArray> room_faces;
	QString room_problem;
	bool locked = false;
	int join_policy = 0; // as in the settings: 0 ask, 1 watch first, 2 open
	QVariantList pending; // who knocks: id, name, web
	/** Hosting: the names of those removed or blocked, which our stream does not list among who played. */
	QStringList removed_names;
	coplay::PadState local_pad;       // our own controllers, before merging
	coplay::InputsSnapshot guest_inputs;
	bool have_guest_inputs = false;
	QHash<QString, QString> avatar_urls; // picture id -> data: URL for the QML side
	std::atomic<bool> video_enabled{true};

	// ourselves
	QString own_name;
	std::vector<uint8_t> own_avatar;
	coplay::BlobRef own_avatar_ref;
	/** How our own controller looks (LiveSkins::OwnLook), as everybody sees it. */
	coplay::PlayerLook own_look;
	coplay::BlobData own_skin;
	std::atomic<int> own_controller{0};
	/** Controller shape as a controller kind (1, 2, 4), 0 for the one held (LiveSkins::OwnShapeKind()). */
	int own_shape = 0;
	std::atomic<int> own_battery{255};
	int battery_ticks = 0;

	// Talking to and seeing each other. The voice engine lives as long as the session,
	// so the network threads can always hand it what they receive.
	std::unique_ptr<VoiceChat> voice;
	CoPlayCamera *camera = nullptr; // owned by the session object
	QTimer *media_timer = nullptr;
	bool media_started = false;
	// The game night's moments (gamenight.h): each player's buttons as last seen, the presses since
	// the last half second, how many 50 ms ticks of it have passed; whether the room panel wants inputs
	QTimer *night_timer = nullptr;
	QHash<int, uint32_t> night_buttons;
	QHash<int, uint32_t> night_presses;
	/** The emotes sent since the last half second, for your game night (CoPlayNightEmote). */
	std::vector<coplay::Highlights::Emote> night_emotes;
	int night_ticks = 0;
	bool hud_wants_inputs = false;
	bool voice_wanted = true;
	bool camera_on_start = false;
	bool show_cams = true;
	QString mic_device;
	QString speaker_device;
	QString camera_device;
	int camera_quality = 1;
	std::atomic<bool> voice_on{false};
	std::atomic<bool> mic_muted{false};
	std::atomic<bool> deafened{false};
	std::atomic<bool> camera_on{false};
	bool mic_permission_pending = false;
	/** The microphone is being opened (it can wait for a permission prompt); counts the tries. */
	bool mic_opening = false;
	uint64_t mic_request = 0;
	/** The microphone waits for the game sound to open first (CoPlayOpenMicrophone()). */
	bool mic_after_sound = false;

	// The room's music (roommusic.h). Hosting: a program's sound we share.
	std::unique_ptr<PcProgramSound> music_source;
	PcSource::Target music_program;
	std::atomic<bool> music_to_streams{false}; // hosting: into our own live stream too
	// Hosting: our own music files (roommusicfiles.h); music_files_on while they are the room's music
	std::unique_ptr<RoomMusicFiles> music_files;
	bool music_files_on = false;
	/** Hosting: our own files are heard here too, through music_player as the guests hear them. */
	std::atomic<bool> music_files_here{false};
	// As a guest playing our own music to the room: the host has said it is ours (a later "somebody
	// else's" then means another took over)
	bool own_dj_confirmed = false;
	// Hosting: a friend's music plays to the room (its slot and name), and the music plays here
	uint8_t dj_slot = 0;
	QString dj_name;
	std::atomic<bool> dj_here{false};
	// As a guest: our own music goes to the host (where it lets us), again every two seconds
	QTimer *music_up_timer = nullptr;
	// The host's list for the room (ours hosting, the host's as a guest), and its name for choices
	QVariantList music_list;
	uint32_t music_list_id = 0;
	int music_list_total = 0;
	// Hosting: our Spotify Jam for the room
	QString music_jam;
	// As a guest: what the host says plays (coplay::MusicNow), when that was, and its cover's name
	coplay::MusicNow music_now;
	qint64 music_now_at = 0;
	QString music_now_cover;
	// As a guest: the host's music, played here (hosting: our own files, see music_files_here)
	std::unique_ptr<RoomMusicPlayer> music_player;
	// The others' controller presses, heard while the display shows the controllers (made at the first look)
	std::unique_ptr<PressSounds> press_sounds;
	std::atomic<bool> host_music{false};
	std::atomic<bool> host_music_in_streams{false};
	// Our settings (QmlSettings: coplayMusic…)
	int music_volume = 70;
	bool music_muted = false;
	bool music_duck = true;
	bool music_in_streams = false;
	QVariantMap talking;
	QMutex cam_mutex; // cam_jpeg, cam_serial
	QHash<int, QByteArray> cam_jpeg;
	QHash<int, quint64> cam_serial;
	std::atomic<int> cam_serial_total{0};
	/** The other players' webcam pictures, decoded beside our thread. */
	std::unique_ptr<CamDecoder> cam_decoder;
	// Going live (livestream.h): we stream right now, and we ask the others to leave us out of theirs
	bool live = false;
	bool no_streams = false;

	// A console on a capture card (docs/pc-source.md): the guests get the card's picture and
	// sound instead of the console's, their controllers still go to the console
	/** The card, PcSource::Target::ToMap(); empty: none. Set before any thread runs. */
	QVariantMap card_target;
	std::unique_ptr<PcCapture> card; // session's thread
	bool card_failed = false;        // session's thread: the guests are back on the console for good
	/** What the console's session gives the guests (CoPlayInit), for going back to it. */
	coplay::StreamInfo console_stream;
	/** The card's picture goes to the guests now, the console's does not. */
	std::atomic<bool> card_live{false};
	/**
	 * And the card's sound, once it has some: without (no permission, no sound input of the
	 * card's name) the guests hear the console.
	 */
	std::atomic<bool> card_sound{false};
	/**
	 * The three below, and a change of card_live or card_sound together with what the guests
	 * are told about it: no frame of the console's slips in between.
	 */
	std::mutex card_mutex;
	/** The console's parameter sets and sound format, kept while the card's go to the guests. */
	std::vector<uint8_t> console_config;
	coplay::AudioHeader console_audio;
};

/** What a player's flags say, for the player list. */
static void MediaToMap(QVariantMap &m, uint8_t media)
{
	m["voice"] = (media & coplay::kMediaVoice) != 0;
	m["muted"] = (media & coplay::kMediaMuted) != 0;
	m["camera"] = (media & coplay::kMediaCamera) != 0;
	m["silenced"] = (media & coplay::kMediaSilenced) != 0;
	m["live"] = (media & coplay::kMediaLive) != 0;
	m["noStreams"] = (media & coplay::kMediaNoStreams) != 0;
}

static QString AvatarId(const coplay::BlobRef &ref)
{
	if(!ref.Valid())
		return QString();
	return QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(ref.hash.data()), static_cast<int>(ref.hash.size())).toHex());
}

/**
 * How a player's controller looks, for QML (controls/SkinPad.qml) and the overlay: "look" ("", "colour",
 * "skin"), "lookColour", and "skin", the skin's id in skins::Store once its file is here and the project's.
 */
static void LookToMap(QVariantMap &m, const coplay::PlayerLook &look, const coplay::BlobData &skin_file)
{
	m["look"] = QString();
	m["lookColour"] = QString();
	m["skin"] = QString();
	m["lookColourDs4"] = QString();
	m["lookColourXb"] = QString();
	if(look.kind == coplay::LookKind::Colour || look.kind == coplay::LookKind::Colours)
	{
		m["look"] = QStringLiteral("colour");
		m["lookColour"] = QString::fromStdString(look.colour);
		// Their PS4's and Xbox's own (since 0.9.8); "" for the nearest of the PS5 one
		m["lookColourDs4"] = QString::fromStdString(look.colour_ds4);
		m["lookColourXb"] = QString::fromStdString(look.colour_xb);
	}
	else if(look.kind == coplay::LookKind::Skin && skin_file)
	{
		const QString id = skins::Store::Instance().Add(QByteArray(reinterpret_cast<const char *>(skin_file->data()), static_cast<qsizetype>(skin_file->size())));
		if(!id.isEmpty())
		{
			m["look"] = QStringLiteral("skin");
			m["skin"] = id;
		}
	}
}

static bool AvatarHash(const QString &id, coplay::BlobHash &hash)
{
	QByteArray raw = QByteArray::fromHex(id.toLatin1());
	if(raw.size() != static_cast<int>(hash.size()) || id.size() != static_cast<int>(hash.size()) * 2)
		return false;
	memcpy(hash.data(), raw.constData(), hash.size());
	return true;
}

/** Picture as a data: URL the QML side can show; empty if it is not an image we know. */
static QString RoomInitial(const QString &name);

static QString AvatarUrl(const coplay::BlobData &data)
{
	if(!data || data->empty())
		return QString();
	return safeimage::Url(QByteArray(reinterpret_cast<const char *>(data->data()), static_cast<int>(data->size())));
}

/** The cover of the room's music as it came from another player, for MusicCoverProvider; null if it is none. */
static QImage RoomCoverImage(const coplay::BlobData &data)
{
	return data ? safeimage::Read(QByteArray(reinterpret_cast<const char *>(data->data()), static_cast<int>(data->size())), QSize(640, 640))
		: QImage();
}

static QJsonObject PadJson(uint32_t buttons, int l2, int r2, int lx, int ly, int rx, int ry)
{
	QJsonObject o;
	o["b"] = static_cast<qint64>(buttons);
	o["l2"] = l2;
	o["r2"] = r2;
	o["lx"] = lx;
	o["ly"] = ly;
	o["rx"] = rx;
	o["ry"] = ry;
	return o;
}

static QJsonObject PadJson(const coplay::PlayerInput &p)
{
	return PadJson(p.buttons, p.l2, p.r2, p.left_x, p.left_y, p.right_x, p.right_y);
}

static QJsonObject PadJson(const coplay::PadState &p)
{
	return PadJson(p.buttons, p.l2, p.r2, p.left_x, p.left_y, p.right_x, p.right_y);
}

static coplay::PadState ToPad(const ChiakiControllerState &s)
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
	for(size_t i = 0; i < CHIAKI_CONTROLLER_TOUCHES_MAX; i++)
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

coplay::PadState StreamSession::PadOf(const ChiakiControllerState &state)
{
	return ToPad(state);
}

static void FromPad(const coplay::PadState &p, ChiakiControllerState *s)
{
	s->buttons = p.buttons;
	s->l2_state = p.l2;
	s->r2_state = p.r2;
	s->left_x = p.left_x;
	s->left_y = p.left_y;
	s->right_x = p.right_x;
	s->right_y = p.right_y;
	s->touch_id_next = p.touch_id_next;
	for(size_t i = 0; i < CHIAKI_CONTROLLER_TOUCHES_MAX; i++)
	{
		s->touches[i].x = p.touches[i].x;
		s->touches[i].y = p.touches[i].y;
		s->touches[i].id = p.touches[i].id;
	}
	s->gyro_x = p.gyro[0];
	s->gyro_y = p.gyro[1];
	s->gyro_z = p.gyro[2];
	s->accel_x = p.accel[0];
	s->accel_y = p.accel[1];
	s->accel_z = p.accel[2];
	s->orient_x = p.orient[0];
	s->orient_y = p.orient[1];
	s->orient_z = p.orient[2];
	s->orient_w = p.orient[3];
}

/** The join policy of the settings (0 ask, 1 watch first, 2 open) in the library's words. */
static coplay::JoinPolicy JoinPolicyFromSetting(int policy)
{
	switch(policy)
	{
		case 1: return coplay::JoinPolicy::WatchFirst;
		case 2: return coplay::JoinPolicy::Open;
		default: return coplay::JoinPolicy::Ask;
	}
}

/** How the players control, in the words of the list of public rooms. */
static QString ControlName(coplay::MixMode mode)
{
	switch(mode)
	{
		case coplay::MixMode::LastActive: return QStringLiteral("turns");
		case coplay::MixMode::HostOnly: return QStringLiteral("host");
		case coplay::MixMode::EachOwn: return QStringLiteral("each");
		default: return QStringLiteral("all");
	}
}

/** A title id as the console reports it ("PPSA01234"), or nothing for anything else. */
static QString TitleIdOrEmpty(const QString &id)
{
	static const QRegularExpression pattern(QStringLiteral("^[A-Z]{4}[0-9]{5}$"));
	return pattern.match(id).hasMatch() ? id : QString();
}

/** The sound of a PcCapture (this computer, a capture card): Opus as a console sends it, 48 kHz stereo, 10 ms frames. */
static coplay::AudioHeader PcAudioHeader()
{
	coplay::AudioHeader audio;
	audio.valid = true;
	audio.channels = PcCapture::kAudioChannels;
	audio.bits = 16;
	audio.rate = PcCapture::kAudioRate;
	audio.frame_size = PcCapture::kAudioFrameSamples;
	return audio;
}

static QString JoinPolicyName(int policy)
{
	switch(policy)
	{
		case 1: return QStringLiteral("watch");
		case 2: return QStringLiteral("open");
		default: return QStringLiteral("ask");
	}
}

void StreamSession::CoPlayInit(const StreamSessionConnectInfo &connect_info)
{
	coplay = new CoPlayState;
	coplay->cam_decoder = std::make_unique<CamDecoder>([this](int slot, const QByteArray &jpeg, const QImage &image) {
		{
			QMutexLocker locker(&coplay->cam_mutex);
			coplay->cam_jpeg[slot] = jpeg;
			coplay->cam_serial[slot]++;
		}
		CoPlayCamProvider::Set(slot, image);
		coplay->cam_serial_total++;
		emit CoPlayCamChanged();
	});
	CoPlayChatInit(connect_info.coplay_chat_previews);
	chiaki_opus_decoder_get_sink(&opus_decoder, &coplay->opus_sink);
	coplay->mix_mode = connect_info.coplay_mix_mode;
	coplay->own_name = connect_info.coplay_name.trimmed();
	if(!connect_info.coplay_avatar.isEmpty() && connect_info.coplay_avatar.size() <= static_cast<int>(coplay::kMaxAvatarSize))
	{
		coplay->own_avatar.assign(connect_info.coplay_avatar.constBegin(), connect_info.coplay_avatar.constEnd());
		coplay->own_avatar_ref = coplay::MakeBlobRef(coplay->own_avatar);
	}
	coplay->own_look.kind = static_cast<coplay::LookKind>(connect_info.coplay_look);
	coplay->own_look.colour = connect_info.coplay_look_colour.toStdString();
	coplay->own_look.colour_ds4 = connect_info.coplay_look_colour_ds4.toStdString();
	coplay->own_look.colour_xb = connect_info.coplay_look_colour_xb.toStdString();
	coplay->own_shape = connect_info.coplay_shape;
	if(!connect_info.coplay_skin.isEmpty())
	{
		coplay->own_skin = std::make_shared<const std::vector<uint8_t>>(connect_info.coplay_skin.constBegin(), connect_info.coplay_skin.constEnd());
		coplay->own_look.skin = coplay::MakeBlobRef(*coplay->own_skin);
	}

	coplay->voice = std::make_unique<VoiceChat>(GetChiakiLog());
	coplay->voice->SetVolume(connect_info.coplay_voice_volume);
	coplay->voice_wanted = connect_info.coplay_voice_enabled;
	coplay->mic_muted = connect_info.coplay_voice_start_muted;
	coplay->no_streams = connect_info.coplay_leave_out_of_streams;
	coplay->camera_on_start = connect_info.coplay_camera_on_start;
	coplay->show_cams = connect_info.coplay_show_cams;
	coplay->camera_device = connect_info.coplay_camera_device;
	coplay->camera_quality = connect_info.coplay_camera_quality;
	coplay->mic_device = connect_info.audio_in_device;
	coplay->speaker_device = connect_info.audio_out_device;
	coplay->music_volume = connect_info.coplay_music_volume;
	coplay->music_muted = connect_info.coplay_music_muted;
	coplay->music_duck = connect_info.coplay_music_duck;
	coplay->music_in_streams = connect_info.coplay_music_in_streams;
	gc_guests_switch_modes = connect_info.coplay_guests_switch_modes;
	coplay->music_player = std::make_unique<RoomMusicPlayer>(GetChiakiLog());
	coplay->music_player->SetVolume(coplay->music_volume);

	coplay->client = connect_info.coplay_client;
	if(coplay->client)
	{
		coplay->client_config = connect_info.coplay_client_config;
		coplay->auto_rejoin = connect_info.auto_reconnect && coplay->client_config;
		coplay->video_enabled = (coplay->client->Want() & coplay::kWantVideo) != 0;
		// What the host said when it let us in, until its first state: no game shared, or its
		// console asleep (the stream view then shows that at once, not a picture to come)
		const coplay::StreamInfo &stream = coplay->client->Welcome().stream;
		coplay->talk_only = stream.TalkOnly();
		coplay->console_asleep = stream.console_asleep;
		coplay->room_gc_switching = stream.gc_switching;
		coplay->room_gc_mode = stream.gc_mode_for_guests;
		gc_switching = stream.gc_switching;
		gc_mode = stream.gc_mode_for_guests;
		return;
	}
	if(!connect_info.coplay_host_enabled)
		return;

	coplay::HostConfig config;
	if(!coplay::SecretFromString(connect_info.coplay_secret.toStdString(), config.secret))
	{
		CHIAKI_LOGE(GetChiakiLog(), "Play Together: no valid session key in the settings, not sharing");
		return;
	}
	config.port = static_cast<uint16_t>(connect_info.coplay_port > 0 && connect_info.coplay_port < 65536
		? connect_info.coplay_port : coplay::kDefaultPort);
	coplay->host_name = connect_info.coplay_name.trimmed().isEmpty() ? tr("Host") : connect_info.coplay_name.trimmed();
	config.name = coplay->host_name.toStdString();
	config.avatar = coplay->own_avatar;
	// Supporters: hearts for the keys that are valid, one's own room link
	config.supporter_public_key = supporter::PublicKey().toStdString();
	config.own_supporter_key = connect_info.coplay_supporter_key.toStdString();
	// Controller skins: the guests' are passed on only once checked with the project's content key
	config.skin_public_key = skins::PublicKey().toStdString();
	// A guest's skin bought shows with its ownership proof; before proofs are needed also without, and
	// in a build that knows no proofs always as before
	config.proof_public_key = supporter::ProofPublicKey().toStdString();
	config.proofs_required_from = config.proof_public_key.empty() ? 0 : supporter::kProofsNeededFrom;
	config.skin_id_of = [](const std::vector<uint8_t> &file) {
		QJsonObject skin;
		const QByteArray bytes(reinterpret_cast<const char *>(file.data()), static_cast<qsizetype>(file.size()));
		return skins::ReadSkinFile(bytes, skins::PublicKey(), &skin).isEmpty() ? skin.value(QStringLiteral("id")).toString().toStdString() : std::string();
	};
	// An earned skin (Kindred) is a supporter's only by its proof
	config.skin_earned = [](const std::vector<uint8_t> &file) {
		QJsonObject skin;
		const QByteArray bytes(reinterpret_cast<const char *>(file.data()), static_cast<qsizetype>(file.size()));
		return skins::ReadSkinFile(bytes, skins::PublicKey(), &skin).isEmpty() && skin.value(QStringLiteral("earned")).toBool();
	};
	config.own_look.kind = static_cast<coplay::LookKind>(connect_info.coplay_look);
	config.own_look.colour = connect_info.coplay_look_colour.toStdString();
	config.own_look.colour_ds4 = connect_info.coplay_look_colour_ds4.toStdString();
	config.own_look.colour_xb = connect_info.coplay_look_colour_xb.toStdString();
	config.own_skin.assign(connect_info.coplay_skin.constBegin(), connect_info.coplay_skin.constEnd());
	// One's nameplate and entrance, which this app checked one owns: everybody sees them
	if(!connect_info.coplay_plate.isEmpty())
		config.own_wears.push_back("plate:" + connect_info.coplay_plate.toStdString());
	if(!connect_info.coplay_entrance.isEmpty())
		config.own_wears.push_back("entrance:" + connect_info.coplay_entrance.toStdString());
	coplay->own_supporter = !connect_info.coplay_supporter_key.isEmpty();
	if(coplay->own_supporter && supporter::ValidName(connect_info.coplay_room_name))
	{
		coplay->room_link_name = connect_info.coplay_room_name;
		coplay->room_link_spelling = connect_info.coplay_room_spelling;
		coplay->room_link_key = connect_info.coplay_supporter_key;
	}
	// A room of 8 with you (7 friends), more with a relay (below): this computer's upload carries
	// no more
	config.max_guests = static_cast<size_t>(std::clamp(connect_info.coplay_max_guests, 1, static_cast<int>(coplay::kRoomGuestsDirect)));

	coplay::HostCallbacks callbacks;
	// These arrive on the sharing thread; the work happens on ours
	callbacks.on_input_changed = [this] {
		QMetaObject::invokeMethod(this, [this] { SendFeedbackState(); }, Qt::QueuedConnection);
	};
	callbacks.on_keyframe_needed = [this] {
		QMetaObject::invokeMethod(this, [this] {
			// The guests see a capture card's picture: its next one is a key frame
			if(coplay && coplay->card && coplay->card_live)
				coplay->card->RequestKeyframe();
			else
				RequestIDR();
		}, Qt::QueuedConnection);
	};
	callbacks.on_guests_changed = [this] {
		QMetaObject::invokeMethod(this, [this] {
			CoPlayUpdatePlayers();
			CoPlayApplyFriendsDesktop();
			if(coplay && coplay->queue)
				coplay->queue->GuestsChanged();
			// The guest that ran the queue may have left
			CoPlayQueueManagerCheck();
		}, Qt::QueuedConnection);
	};
	callbacks.on_voice = [this](uint8_t slot, const uint8_t *data, size_t size) {
		CoPlayOnVoice(slot, data, size);
	};
	callbacks.on_cam_frame = [this](uint8_t slot, const std::vector<uint8_t> &jpeg) {
		CoPlayOnCamFrame(slot, QByteArray(reinterpret_cast<const char *>(jpeg.data()), static_cast<int>(jpeg.size())));
	};
	callbacks.on_chat = [this](const coplay::ChatMessage &m) {
		QMetaObject::invokeMethod(this, [this, m] { CoPlayOnChat(m); }, Qt::QueuedConnection);
	};
	callbacks.on_chat_image = [this](const coplay::BlobRef &ref) {
		QMetaObject::invokeMethod(this, [this, ref] { CoPlayOnChatImage(ref); }, Qt::QueuedConnection);
	};
	callbacks.on_chat_marks = [this]() {
		QMetaObject::invokeMethod(this, [this] { CoPlayOnChatMarks(); }, Qt::QueuedConnection);
	};
	callbacks.on_emote = [this](const coplay::Emote &e) {
		QMetaObject::invokeMethod(this, [this, e] { CoPlayOnEmote(e); }, Qt::QueuedConnection);
	};
	callbacks.on_clip = [this](const coplay::ClipNews &news) { ClipToldBy(news); };
	ChiakiLog *session_log = GetChiakiLog();
	callbacks.on_log = [session_log](const std::string &line) {
		CHIAKI_LOGI(session_log, "Play Together: %s", line.c_str());
	};
	// Friends without a way through the host's router meet it at the meeting point
	config.meet = CoPlayMeet::ForHost(connect_info.coplay_meet_server, connect_info.coplay_stun_server,
		connect_info.settings ? connect_info.settings->GetCoPlayMeetKey() : QString());
	coplay->meet_on = config.meet.Enabled();
	coplay->invite_meet = CoPlayMeet::InviteValue(connect_info.coplay_meet_server);
	callbacks.on_reach_changed = [this] {
		QMetaObject::invokeMethod(this, [this] {
			CoPlayRelayLimit();
			CoPlayCheckRelayGone();
			CoPlayReachChanged();
			emit CoPlayChanged();
		}, Qt::QueuedConnection);
	};
	// A friend found the session and could not get in: the two routers could not connect. The note over
	// the game says what helps (FirstFriendCard.qml)
	callbacks.on_friend_unreached = [this] {
		QMetaObject::invokeMethod(this, [this] {
			if(!coplay)
				return;
			coplay->unreached++;
			emit CoPlayChanged();
		}, Qt::QueuedConnection);
	};
	// A guest that leaves may send the console to sleep, if the host has said so
	config.guests_may_sleep = connect_info.coplay_guests_may_sleep;
	// A console that sleeps keeps the room where the host wants it, and the guests may wake it
	config.guests_may_wake = connect_info.coplay_keep_room_asleep && !pc_source;
	coplay->is_public = connect_info.coplay_public;
	coplay->was_public = connect_info.coplay_was_public;
	// Room codes live on the list of rooms, whether this session is listed or not
	coplay->rooms_url = CoPlayRooms::UrlFromSetting(connect_info.coplay_rooms_server);
	// Where the music player keeps its list
	coplay->settings = connect_info.settings;
	// Who gets in, of those with the invite: as the host chose for this kind of session
	coplay->join_policy = std::clamp(connect_info.coplay_join_policy, 0, 2);
	config.join_policy = JoinPolicyFromSetting(coplay->join_policy);
	callbacks.on_pending_changed = [this] {
		QMetaObject::invokeMethod(this, [this] { CoPlayUpdatePending(); }, Qt::QueuedConnection);
	};
	callbacks.on_knock = [this](const coplay::PendingGuest &who, size_t more) {
		const QString name = QString::fromStdString(who.name);
		QMetaObject::invokeMethod(this, [this, name, more] { emit coplayKnock(name, static_cast<int>(more)); }, Qt::QueuedConnection);
	};
	// Friends may control this computer: a guest proved who it is; the friends list decides
	callbacks.on_friend_proven = [this](uint8_t, const std::string &, const std::array<uint8_t, 16> &) {
		QMetaObject::invokeMethod(this, [this] { CoPlayApplyFriendsDesktop(); }, Qt::QueuedConnection);
	};
	callbacks.on_sleep_requested = [this](uint8_t, const std::string &name) {
		QString who = QString::fromStdString(name);
		QMetaObject::invokeMethod(this, [this, who] { emit CoPlaySleepRequested(who); }, Qt::QueuedConnection);
	};
	// A game on this computer: the guests' mouse and keyboard (pcinput.h)
	callbacks.on_key_mouse = [this](const coplay::KeyMouseUpdate &u) {
		QMetaObject::invokeMethod(this, [this, u] { PcKeyMouse(u); }, Qt::QueuedConnection);
	};
	// The console sleeps and the room stays: a guest wants it woken
	callbacks.on_wake_requested = [this](uint8_t, const std::string &name) {
		const QString who = QString::fromStdString(name);
		QMetaObject::invokeMethod(this, [this, who] { emit CoPlayWakeRequested(who); }, Qt::QueuedConnection);
	};
	// A friend plays music of their own to the room, where we let them: ours stops, theirs is heard here
	callbacks.on_dj_changed = [this](uint8_t slot, const std::string &name) {
		const QString who = QString::fromStdString(name);
		QMetaObject::invokeMethod(this, [this, slot, who] { CoPlayOnDjChanged(slot, who); }, Qt::QueuedConnection);
	};
	callbacks.on_dj_now = [this](const coplay::MusicNow &now) {
		// Its cover, from the host's store once it is here
		QString cover;
		if(now.cover.Valid() && coplay && coplay->host)
		{
			cover = QStringLiteral("room-") + QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(now.cover.hash.data()),
				static_cast<qsizetype>(now.cover.hash.size())).toHex());
			if(!MusicCoverProvider::Has(cover))
			{
				const QImage image = RoomCoverImage(coplay->host->Avatar(now.cover.hash));
				if(!image.isNull())
					MusicCoverProvider::Set(cover, image);
			}
		}
		QMetaObject::invokeMethod(this, [this, now, cover] {
			if(!coplay)
				return;
			coplay->music_now = now;
			coplay->music_now_at = QDateTime::currentMSecsSinceEpoch();
			coplay->music_now_cover = cover;
			emit CoPlayMusicChanged();
		}, Qt::QueuedConnection);
	};
	callbacks.on_dj_music = [this](const uint8_t *data, size_t size) {
		if(coplay->dj_here)
			coplay->music_player->Push(data, size);
	};
	// A friend presses a control of our music, where we let them
	callbacks.on_music_control = [this](uint8_t, const std::string &name, const coplay::MusicControl &control) {
		const QString who = QString::fromStdString(name);
		QMetaObject::invokeMethod(this, [this, who, control] { CoPlayOnMusicControl(who, control); }, Qt::QueuedConnection);
	};
	// The guest that runs the viewer queue pressed something
	callbacks.on_queue_control = [this](uint8_t slot, const std::string &name, const coplay::QueueControl &control) {
		const QString who = QString::fromStdString(name);
		QMetaObject::invokeMethod(this, [this, slot, who, control] { CoPlayOnQueueControl(slot, who, control); }, Qt::QueuedConnection);
	};
	// A friend switches the game computer between Game Mode and Desktop Mode, where the host lets them
	callbacks.on_mode_switch_requested = [this](uint8_t, const std::string &name, uint8_t mode) {
		const QString who = QString::fromStdString(name);
		QMetaObject::invokeMethod(this, [this, who, mode] { GcGuestSwitchesMode(who, mode); }, Qt::QueuedConnection);
	};
	// A friend in a web browser whose connection cannot carry the picture as it is sent: the
	// host is the only one who can change that, so the host is told, once
	callbacks.on_guest_behind = [this](uint8_t, const std::string &name) {
		const QString who = QString::fromStdString(name);
		QMetaObject::invokeMethod(this, [this, who] {
			const QString where = IsPcSource()
				? tr("A smaller picture helps: choose a lower one under Picture where you pick what to share, for the next session.")
				: tr("A lower bitrate helps: Settings → Stream quality, for the next session.");
			emit CoPlayNotice(tr("%1's browser cannot keep up with the picture. It stutters for them, and every new start costs everybody a little quality. %2 With the app instead of a browser, %1 gets the picture more directly.").arg(who, where));
		}, Qt::QueuedConnection);
	};
	// A relay of the host's own serves the guests, so that this computer sends the session once
	if(!connect_info.coplay_relay.isEmpty())
	{
		std::string relay_error;
		if(coplay::DecodeRelayLink(connect_info.coplay_relay.toStdString(), config.relay, &relay_error))
		{
			CHIAKI_LOGI(GetChiakiLog(), "Play Together: guests join through the relay at %s:%u",
				config.relay.host.c_str(), static_cast<unsigned>(config.relay.port));
			// The relay's upload carries a larger room: 16 with you (15 friends)
			config.max_guests = static_cast<size_t>(std::clamp(connect_info.coplay_max_guests, 1, static_cast<int>(coplay::kRoomGuests)));
			// The project's relay may turn a key away: the session goes on without it then
			config.relay_fallback = connect_info.coplay_relay_project;
			coplay->relay_project = connect_info.coplay_relay_project;
			coplay->relay_link = connect_info.coplay_relay;
			coplay->settings = connect_info.settings;
			if(relay_max_kbps)
				CHIAKI_LOGI(GetChiakiLog(), "Play Together: the relay asked for at most %u kbit/s for each guest the time before; this session keeps within it",
					static_cast<unsigned>(relay_max_kbps));
		}
		else
		{
			config.relay = coplay::RelayLink();
			CHIAKI_LOGE(GetChiakiLog(), "Play Together: the relay link in the settings does not work (%s); guests join this computer directly",
				relay_error.c_str());
		}
	}
	// Friends without the app join from a web browser; the meeting point leads them here (or, with
	// a relay, to the relay, which has the WebRTC side then)
	if(connect_info.coplay_web_guests && config.meet.Enabled() && (coplay::WebGuestsSupported() || config.relay.Valid()))
	{
		config.web.enabled = true;
		config.web.stun_servers = config.meet.stun_servers;
		// All browsers on one port that a host can forward next to the sharing port
		int web_port = connect_info.coplay_web_port;
		if(web_port == 0)
			web_port = config.port < 65535 ? config.port + 1 : 0;
		config.web.port = web_port > 0 && web_port < 65536 ? static_cast<uint16_t>(web_port) : 0;
		coplay->web_page = coplay::WebUrlFromText(connect_info.coplay_web_url.toStdString());
		// The browsers' port on this computer, when this computer has the WebRTC side
		coplay->web_port = coplay::WebGuestsSupported() ? config.web.port : 0;
	}
	if(connect_info.coplay_upnp)
	{
		// Made now, before any thread of the session runs; the router is asked once sharing has started
		coplay->ports = std::make_unique<CoPlayPortMapping>([this] {
			QMetaObject::invokeMethod(this, [this] { CoPlayPortsChanged(); }, Qt::QueuedConnection);
		});
		// The app may end before the session is taken apart; the router is told all the same
		connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { CoPlayClosePorts(); });
	}
	// Guests may get a smaller picture this computer makes (streamsession_picture.cpp)
	CoPlayPictureHost(config, callbacks, connect_info);
	coplay->host = std::make_unique<coplay::Host>(config, callbacks);
	// Strangers read this key on the list of rooms, or have had it since an earlier session
	if(coplay->is_public || (connect_info.settings && connect_info.settings->GetCoPlaySecretWithStrangers() == connect_info.coplay_secret))
		coplay->host->KeyWentToStrangers(config.secret);

	// Each on a controller of their own only works for a game on this computer
	const int max_mode = static_cast<int>(pc_source ? coplay::MixMode::EachOwn : coplay::MixMode::HostOnly);
	if(connect_info.coplay_mix_mode >= 0 && connect_info.coplay_mix_mode <= max_mode)
		coplay->host->SetMixMode(static_cast<coplay::MixMode>(connect_info.coplay_mix_mode));
	coplay->mix_mode = static_cast<int>(coplay->host->GetMixMode());
	// Who plays when one plays at a time, as chosen last
	CoPlayApplyControl(connect_info.coplay_control);
	// The room of the source before (a switch): its players come back as they were, and it stays closed if it was
	if(connect_info.coplay_memory)
	{
		coplay->host->Remember(*connect_info.coplay_memory);
		coplay->had_friend = connect_info.coplay_memory->had_friend;
	}
	if(connect_info.coplay_locked)
	{
		coplay->locked = true;
		coplay->host->SetLocked(true);
	}

	bool ps5 = chiaki_target_is_ps5(connect_info.target);
	// What an invite to a friend shows (also without a public room): the title, the game and its picture
	coplay->console = talk_room ? QString()
		: pc_source ? (connect_info.pc_target.value(QStringLiteral("xbox")).toBool() ? QStringLiteral("xbox") : QStringLiteral("pc"))
		: ps5 ? QStringLiteral("ps5") : QStringLiteral("ps4");
	{
		const QString title = connect_info.coplay_room_title.simplified();
		coplay->room_info.title = title.isEmpty() ? tr("%1's session").arg(coplay->host_name) : title;
		coplay->room_info.game = connect_info.coplay_room_game;
		coplay->room_info.title_id = TitleIdOrEmpty(connect_info.coplay_room_title_id);
	}
	CoPlayFindCover();
	coplay::StreamInfo info;
	info.codec = ps5 ? static_cast<coplay::VideoCodec>(connect_info.video_profile.codec) : coplay::VideoCodec::H264;
	info.width = static_cast<uint16_t>(connect_info.video_profile.width);
	info.height = static_cast<uint16_t>(connect_info.video_profile.height);
	info.fps = static_cast<uint8_t>(connect_info.video_profile.max_fps);
	info.ps5 = ps5;
	info.dualsense = connect_info.enable_dualsense;
	info.console_asleep = asleep_room && !talk_room;
	if(talk_room)
	{
		// No game: this computer as the source with no picture (StreamInfo::TalkOnly())
		info = coplay::StreamInfo();
		info.source = coplay::GameSource::Computer;
	}
	if(pc_source)
	{
		// H.264 from this computer's encoder; no DualSense features, no touchpad
		info.codec = coplay::VideoCodec::H264;
		info.ps5 = true;
		info.dualsense = false;
		info.source = connect_info.pc_target.value(QStringLiteral("xbox")).toBool()
			? coplay::GameSource::XboxApp : coplay::GameSource::Computer;
		coplay->host->SetAudioHeader(PcAudioHeader());
	}
	coplay->host->SetStreamInfo(info);
	coplay->console_stream = info;
	// A game computer already playing: its modes for the room
	GcSyncRoomModes();
	// A console on a capture card: the guests get the card's picture and sound (CoPlayStartCard)
	if(!pc_source && !asleep_room)
		coplay->card_target = connect_info.coplay_card;

	coplay->invite_secret = config.secret;
	coplay->invite_port = config.port;
	coplay->invite_address = connect_info.coplay_address.trimmed();
	coplay->stun_server = connect_info.coplay_stun_server;
	coplay->own_port = config.port;
	coplay->own_address = coplay->invite_address;
	if(config.relay.Valid())
	{
		// Every invite names the relay: this computer's own port lets nobody in now
		coplay->relay_host = QString::fromStdString(config.relay.host);
		coplay->invite_port = config.relay.port;
		coplay->invite_address = coplay->relay_host;
		coplay->invite_lan = CoPlayInviteFor(coplay->relay_host);
	}
	else
	{
		QString local = QString::fromStdString(coplay::GuessLocalAddress());
		coplay->invite_lan = CoPlayInviteFor(local.isEmpty() ? QStringLiteral("127.0.0.1") : local);
	}
	coplay->invite = coplay->invite_address.isEmpty() ? coplay->invite_lan : CoPlayInviteFor(coplay->invite_address);
	// The invite for friends elsewhere appears when the address on the internet is found
	connect(CoPlayPublicAddress::Instance(), &CoPlayPublicAddress::Changed, this, &StreamSession::CoPlayChanged);

	if(coplay->is_public)
		CoPlayStartRoom(connect_info, config.max_guests);
}

/** A public room goes on the list. Its invite names no address: guests find it through the meeting point. */
void StreamSession::CoPlayStartRoom(const StreamSessionConnectInfo &connect_info, size_t max_guests)
{
	const QString url = CoPlayRooms::UrlFromSetting(connect_info.coplay_rooms_server);
	if(url.isEmpty())
	{
		coplay->room_problem = tr("Public rooms are switched off (Settings › Network & invites), so this room is not listed.");
		CHIAKI_LOGW(GetChiakiLog(), "Play Together: no list of public rooms, the room is not listed");
		return;
	}
	if(!coplay->meet_on)
	{
		coplay->room_problem = tr("A public room needs the meeting point, which is switched off (Settings › Network & invites). The room is not listed.");
		CHIAKI_LOGW(GetChiakiLog(), "Play Together: a public room needs the meeting point, the room is not listed");
		return;
	}
	coplay->room = new CoPlayRoomAnnouncer(url, this);
	// A supporter's room has a heart and comes first in the project's own list (no other list gets the key)
	coplay->room->SetSupporterKey(connect_info.coplay_supporter_key);
	// The host's controller in front of the game's cover
	coplay->room->SetPad(connect_info.coplay_pad, connect_info.coplay_pad_proof, connect_info.coplay_installation, connect_info.coplay_has_installation);
	connect(coplay->room, &CoPlayRoomAnnouncer::Changed, this, [this]() {
		if(!coplay || !coplay->room || !coplay->room_ready)
			return; // (off the list, CoPlayCheckRoom() says why)
		coplay->room_problem = coplay->room->Problem();
		if(!coplay->room_problem.isEmpty())
			CHIAKI_LOGW(GetChiakiLog(), "Play Together: the list of public rooms says: %s", qPrintable(coplay->room_problem));
		emit CoPlayChanged();
	});
	CoPlayRoomAnnouncer::Room &room = coplay->room_info;
	const QString title = connect_info.coplay_room_title.simplified();
	room.title = title.isEmpty() ? tr("%1's room").arg(coplay->host_name) : title;
	room.lang = connect_info.coplay_room_lang;
	room.game = connect_info.coplay_room_game;
	room.title_id = TitleIdOrEmpty(connect_info.coplay_room_title_id);
	// Just talk runs on nothing: the room says no console
	room.console = talk_room ? QString()
		: pc_source ? (connect_info.pc_target.value(QStringLiteral("xbox")).toBool() ? QStringLiteral("xbox") : QStringLiteral("pc"))
		: chiaki_target_is_ps5(connect_info.target) ? QStringLiteral("ps5") : QStringLiteral("ps4");
	room.game_computer = gc_remote && !talk_room;
	room.host = coplay->host_name;
	room.policy = JoinPolicyName(coplay->join_policy);
	room.control = ControlName(coplay->host->GetMixMode());
	room.invite = CoPlayInviteFor(QString());
	room.web = !coplay->web_page.empty();
	room.players = 1;
	room.initials = RoomInitial(coplay->host_name);
	room.twitch = CoPlayRoomTwitch();
	room.max = static_cast<int>(max_guests) + 1;
	room.proto = coplay::kProtocolVersion;
	// Listed only once the room is this host's at the meeting point
	CoPlayUpdateRoom();
	CHIAKI_LOGI(GetChiakiLog(), "Play Together: public room \"%s\" goes on the list once friends find it", qPrintable(room.title));
	CoPlayFindCover();
	// A picture of the game now and then, when the list takes pictures; the frame thread
	// takes the next frame shown (QmlBackend), and CoPlayRoomPicture() sends it
	if(connect_info.coplay_room_preview)
	{
		connect(coplay->room, &CoPlayRoomAnnouncer::PictureWanted, this, [this]() {
			room_picture_wanted.storeRelaxed(1);
		});
		coplay->room->SetPictures(true);
	}
}

void StreamSession::CoPlayRoomPicture(const QByteArray &jpeg)
{
	if(!coplay || !coplay->room || jpeg.isEmpty())
		return;
	coplay->room->SendPicture(jpeg);
}

/**
 * For the list of public rooms: a player's picture (a data: URL, as the players panel shows it)
 * as a JPEG of 64x64, cut to a square from the middle. Empty if it is no picture.
 */
static QByteArray RoomFace(const QString &data_url)
{
	const int comma = data_url.indexOf(QLatin1Char(','));
	if(!data_url.startsWith(QLatin1String("data:image/")) || comma < 0)
		return QByteArray();
	const QImage image = safeimage::Read(QByteArray::fromBase64(data_url.mid(comma + 1).toLatin1()));
	if(image.isNull())
		return QByteArray();
	const QImage scaled = image.scaled(64, 64, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
	// A picture with see-through parts gets the app's dark ground behind them, not black
	QImage square(64, 64, QImage::Format_RGB888);
	square.fill(QColor(0x1b, 0x17, 0x35));
	{
		QPainter painter(&square);
		painter.drawImage(0, 0, scaled, (scaled.width() - 64) / 2, (scaled.height() - 64) / 2, 64, 64);
	}
	for(int quality : { 80, 60, 40 })
	{
		QByteArray jpeg;
		QBuffer buffer(&jpeg);
		buffer.open(QIODevice::WriteOnly);
		if(!square.save(&buffer, "JPG", quality))
			return QByteArray();
		if(jpeg.size() <= 8 * 1024)
			return jpeg;
	}
	return QByteArray();
}

/** For the list of public rooms: the first letter of each player's name ("?" without one), no more. */
static QString RoomInitial(const QString &name)
{
	const QList<uint> code = name.trimmed().toUcs4();
	if(code.isEmpty() || !QChar::isLetterOrNumber(static_cast<char32_t>(code.first())))
		return QStringLiteral("?");
	const char32_t upper = QChar::toUpper(static_cast<char32_t>(code.first()));
	return QString::fromUcs4(&upper, 1);
}

void StreamSession::CoPlayUpdateRoom()
{
	if(!coplay || !coplay->room)
		return;
	coplay->room->SetListed(!coplay->locked && coplay->room_ready);
	coplay->room->Update(coplay->room_info);
}

/** The public room goes on the list, or off it, by what the meeting point and the relay say of its invite now. */
void StreamSession::CoPlayCheckRoom()
{
	if(!coplay || !coplay->room)
		return;
	const coplay::HostReach reach = coplay->host->Reach();
	const bool was_ready = coplay->room_ready;
	coplay->room_ready = coplay->room_place.Look(coplay->invite_secret, reach.meet, reach.meet_taken,
		coplay->relay_host.isEmpty() || reach.relay == coplay::RelayState::Ok);
	if(!coplay->room_ready)
		coplay->room_problem = reach.meet_taken ? tr("Another session already uses this room's invite: make a new invite, then the room is listed.")
			: reach.meet == coplay::MeetState::Failed ? tr("The meeting point does not answer, so nobody could join: the room is listed once it does.")
			: QString();
	else if(!was_ready)
		coplay->room_problem = coplay->room->Problem();
	CoPlayUpdateRoom();
	if(coplay->room_place.TellTaken())
	{
		CHIAKI_LOGW(GetChiakiLog(), "Play Together: another host holds the public room's invite, the room is off the list until it is this one's again or there is a new invite");
		emit CoPlayNotice(QString::fromStdString(coplay::RoomTakenText()));
	}
}

void StreamSession::SetCoPlayRoomGame(const QString &game, const QString &title_id)
{
	const QString id = TitleIdOrEmpty(title_id);
	// Hosting: the public room's card and the invites to friends show the game
	if(!coplay || !coplay->host || (coplay->room_info.game == game && coplay->room_info.title_id == id))
		return;
	const bool other_game = coplay->room_info.title_id != id;
	coplay->room_info.game = game;
	coplay->room_info.title_id = id;
	if(other_game)
		coplay->room_info.cover.clear();
	CoPlayUpdateRoom();
	if(other_game)
		CoPlayFindCover();
	emit CoPlayChanged();
}

void StreamSession::SetCoPlayRoomStream(const QString &twitch_login)
{
	coplay_room_twitch = twitch_login;
	// A guest tells the host, whose room carries everybody's channel
	if(coplay && coplay->client)
		coplay->client->SetTwitch(twitch_login.toStdString());
	if(!coplay || !coplay->room)
		return;
	const QString all = CoPlayRoomTwitch();
	if(coplay->room_info.twitch == all)
		return;
	coplay->room_info.twitch = all;
	CoPlayUpdateRoom();
}

/** Everybody in the room who is live on Twitch and wants it shown: the host first, as "a,b,c". */
QString StreamSession::CoPlayRoomTwitch()
{
	QStringList logins;
	if(!coplay_room_twitch.isEmpty())
		logins.append(coplay_room_twitch);
	if(coplay && coplay->host)
	{
		for(const coplay::GuestInfo &g : coplay->host->Guests())
		{
			const QString login = QString::fromStdString(g.twitch);
			if(!login.isEmpty() && !logins.contains(login) && logins.size() < 9)
				logins.append(login);
		}
	}
	return logins.join(QLatin1Char(','));
}

/** The game's picture for the list, from Sony's catalog (no login), once it is known. */
void StreamSession::CoPlayFindCover()
{
	if(!coplay || !coplay->host || coplay->room_info.title_id.isEmpty())
		return;
	const QString id = coplay->room_info.title_id;
	CoPlayRooms::FindCover(id, this, [this, id](const QString &cover) {
		if(!coplay || !coplay->host || coplay->room_info.title_id != id)
			return;
		CHIAKI_LOGI(GetChiakiLog(), "Play Together: Sony's catalog has %s for %s", cover.isEmpty() ? "no picture" : "a picture", qPrintable(id));
		if(coplay->room_info.cover == cover)
			return;
		coplay->room_info.cover = cover;
		CoPlayUpdateRoom();
		emit CoPlayChanged();
	});
}

void StreamSession::CoPlaySendChatRead(uint32_t seq)
{
	if(IsCoPlayHosting())
		coplay->host->SetChatRead(seq);
	else if(IsCoPlayGuest() && coplay->client)
		coplay->client->SetChatRead(seq);
}

void StreamSession::CoPlaySendReaction(uint32_t seq, const std::string &emoji, bool on)
{
	if(IsCoPlayHosting())
		coplay->host->React(seq, emoji, on);
	else if(IsCoPlayGuest() && coplay->client)
		coplay->client->React(seq, emoji, on);
}

bool StreamSession::CoPlaySendEmoteToRoom(const std::string &pack, uint8_t index, const std::string &proof)
{
	if(IsCoPlayHosting())
		return coplay->host->SendEmote(pack, index);
	if(IsCoPlayGuest() && coplay->client)
		return coplay->client->SendEmote(pack, index, proof);
	return false;
}

void StreamSession::CoPlaySendDelete(uint32_t seq)
{
	if(IsCoPlayHosting())
		coplay->host->DeleteChat(seq);
	else if(IsCoPlayGuest() && coplay->client)
		coplay->client->DeleteChat(seq);
}

coplay::ChatMarks StreamSession::CoPlayFetchChatMarks()
{
	if(IsCoPlayHosting())
		return coplay->host->GetChatMarks();
	if(IsCoPlayGuest() && coplay->client)
		return coplay->client->GetChatMarks();
	return coplay::ChatMarks();
}

QVariantMap StreamSession::GetCoPlayInviteCard() const
{
	QVariantMap card;
	if(!IsCoPlayHosting())
		return card;
	card[QStringLiteral("invite")] = GetCoPlayInvite();
	card[QStringLiteral("web")] = GetCoPlayInviteWeb();
	card[QStringLiteral("title")] = coplay->room_info.title.isEmpty() ? tr("%1's session").arg(coplay->host_name) : coplay->room_info.title;
	card[QStringLiteral("host")] = coplay->host_name;
	card[QStringLiteral("game")] = coplay->room_info.game;
	card[QStringLiteral("cover")] = coplay->room_info.cover;
	card[QStringLiteral("console")] = coplay->console;
	card[QStringLiteral("policy")] = JoinPolicyName(coplay->join_policy);
	card[QStringLiteral("control")] = ControlName(static_cast<coplay::MixMode>(GetCoPlayMixMode()));
	card[QStringLiteral("players")] = static_cast<int>(GetCoPlayPlayers().size());
	card[QStringLiteral("max")] = GetCoPlayMaxGuests() + 1;
	card[QStringLiteral("talk")] = talk_room;
	return card;
}

bool StreamSession::GetCoPlayPublic() const
{
	return coplay && coplay->is_public && coplay->host;
}

bool StreamSession::CoPlayUsesPublicKey() const
{
	return coplay && coplay->host && (coplay->is_public || coplay->was_public);
}

QString StreamSession::GetCoPlayRoomTitle() const
{
	return coplay ? coplay->room_info.title : QString();
}

QString StreamSession::GetCoPlayRoomProblem() const
{
	return coplay ? coplay->room_problem : QString();
}

QString StreamSession::GetCoPlayRoomGame() const
{
	return coplay ? coplay->room_info.game : QString();
}

QString StreamSession::GetCoPlayWebPage() const
{
	if(!IsCoPlayHosting() || coplay->web_page.empty())
		return QString();
	return QString::fromStdString(coplay->web_page);
}

bool StreamSession::GetCoPlayWebGuestsOn() const
{
	return IsCoPlayHosting() && !coplay->web_page.empty() && coplay->host->WebGuestsOn();
}

int StreamSession::GetCoPlayJoinPolicy() const
{
	return coplay ? coplay->join_policy : 0;
}

void StreamSession::SetCoPlayJoinPolicy(int policy)
{
	if(!coplay || !coplay->host)
		return;
	policy = std::clamp(policy, 0, 2);
	if(policy == coplay->join_policy)
		return;
	coplay->join_policy = policy;
	coplay->host->SetJoinPolicy(JoinPolicyFromSetting(policy));
	coplay->room_info.policy = JoinPolicyName(policy);
	CoPlayUpdateRoom();
	emit CoPlayChanged();
}

bool StreamSession::GetCoPlayLocked() const
{
	return coplay && coplay->locked;
}

void StreamSession::SetCoPlayLocked(bool locked)
{
	if(!coplay || !coplay->host || coplay->locked == locked)
		return;
	coplay->locked = locked;
	coplay->host->SetLocked(locked);
	// Closed rooms are not listed: nobody could get in
	CoPlayUpdateRoom();
	emit CoPlayChanged();
}

QVariantList StreamSession::GetCoPlayPending() const
{
	return coplay ? coplay->pending : QVariantList();
}

/** On our own thread: who knocks has changed. */
void StreamSession::CoPlayUpdatePending()
{
	if(!coplay || !coplay->host)
		return;
	QVariantList now;
	for(const coplay::PendingGuest &p : coplay->host->Pending())
	{
		QVariantMap m;
		m["id"] = QString::number(p.id);
		m["name"] = QString::fromStdString(p.name);
		m["web"] = p.web;
		now.append(m);
	}
	coplay->pending = now;
	emit CoPlayChanged();
}

void StreamSession::coplayAdmit(const QString &id, bool allow)
{
	if(!coplay || !coplay->host)
		return;
	bool ok = false;
	const quint64 pending_id = id.toULongLong(&ok);
	if(ok)
		coplay->host->Admit(pending_id, allow);
}

void StreamSession::coplayBlock(int slot)
{
	if(!coplay || !coplay->host || slot < 1 || slot > 255)
		return;
	CoPlayNoteRemoved(slot);
	coplay->host->KickGuest(static_cast<uint8_t>(slot), true);
}

void StreamSession::CoPlayNoteRemoved(int slot)
{
	for(const QVariant &v : GetCoPlayPlayers())
	{
		const QVariantMap p = v.toMap();
		const QString name = p.value(QStringLiteral("name")).toString();
		if(p.value(QStringLiteral("slot")).toInt() == slot && !coplay->removed_names.contains(name))
			coplay->removed_names.append(name);
	}
}

QStringList StreamSession::CoPlayRemovedNames() const
{
	return coplay ? coplay->removed_names : QStringList();
}

/**
 * The invite to this session under the given address. Without an address there is
 * none, unless a meeting point is asked: then the invite says so instead.
 */
QString StreamSession::CoPlayInviteFor(const QString &host) const
{
	if(!coplay || !coplay->host || (host.isEmpty() && !coplay->meet_on))
		return QString();
	coplay::Invite invite;
	invite.host = host.toStdString();
	invite.port = coplay->invite_port;
	invite.secret = coplay->invite_secret;
	if(coplay->meet_on)
		invite.meet = coplay->invite_meet;
	return QString::fromStdString(coplay::EncodeInvite(invite));
}

void StreamSession::CoPlayStopThreads()
{
	if(!coplay)
		return;
	// The game night's ticks stop with the session (the evening itself goes on, Main.qml ends it)
	if(coplay->night_timer)
		coplay->night_timer->stop();
	// First what sends through them: the microphone (its audio thread), the room's music, the camera
	// and a capture card
	if(coplay->voice)
		coplay->voice->CloseMicrophone();
	coplay->music_source.reset();
	coplay->music_files.reset();
	if(coplay->camera)
		coplay->camera->Stop();
	CoPlayStopCard();
	// Both calls return only after the respective thread has ended, so that none of
	// its callbacks runs while the rest of the session is taken apart
	CoPlayStopHost();
	CoPlayCancelRejoin();
	if(coplay->client)
		coplay->client->Stop();
	if(coplay->voice)
		coplay->voice->CloseSpeakers();
	if(coplay->music_player)
		coplay->music_player->Close();
	if(coplay->press_sounds)
		coplay->press_sounds->Close();
}

void StreamSession::CoPlayStopHost()
{
	if(!coplay)
		return;
	// Everybody from the queue leaves while the room is still there, and the server forgets it
	if(coplay->queue && coplay->queue->On())
	{
		coplay->queue->Stop();
		emit CoPlayQueueChanged();
	}
	coplay->hosting = false;
	// Its thread hands the music to the host: it ends first
	if(coplay->music_source || coplay->music_files)
	{
		coplay->music_source.reset();
		coplay->music_files.reset();
		coplay->music_files_on = false;
		coplay->music_files_here = false;
		emit CoPlayMusicChanged();
	}
	if(!coplay->room_link_name.isEmpty() && coplay->room_link_live)
	{
		// Nobody hosts on the room link any more. Asked by an object of its own, which outlives
		// the session and goes when the answer is in.
		const QString name = coplay->room_link_name;
		const QString key = coplay->room_link_key;
		coplay->room_link_live = false;
		QMetaObject::invokeMethod(qApp, [name, key] {
			auto *links = new RoomLinks(qApp);
			links->Clear(name, key, [links](const RoomLinks::Answer &) { links->deleteLater(); });
		}, Qt::QueuedConnection);
	}
	if(coplay->room)
	{
		// Off the list: the request goes out after the session is gone
		coplay->room->deleteLater();
		coplay->room = nullptr;
	}
	if(coplay->room_code)
	{
		// The code stops leading here (taken back as it goes)
		coplay->room_code->deleteLater();
		coplay->room_code = nullptr;
	}
	// The router stops forwarding the ports the app opened (a session that shares again opens them again)
	CoPlayClosePorts();
	if(!coplay->host)
		return;
	CoPlayPictureStop();
	QMutexLocker locker(&coplay->host_mutex);
	// Guests wait for a host that is getting its console back, or that keeps its room while the
	// console sleeps or wakes, and leave one that is done
	if(reconnect_wanted || keep_guests)
		coplay->host->StopForReconnect();
	else
		coplay->host->Stop();
}

void StreamSession::CoPlayRememberKey(StreamSessionConnectInfo &next)
{
	if(!coplay || !coplay->host)
		return;
	// The room stays what it is, whatever the settings (or the session's start) say: one that the project's relay
	// turned away does not go back on the list by itself, and the list never gets a private room's key
	next.coplay_public = coplay->is_public;
	next.coplay_was_public = coplay->was_public;
	next.coplay_secret = QString::fromStdString(coplay::SecretToString(coplay->invite_secret));
}

void StreamSession::CoPlayRemember(StreamSessionConnectInfo &next)
{
	if(!coplay || !coplay->host)
		return;
	// A new invite made in this room is the one that counts in the next: the ones before stay out
	CoPlayRememberKey(next);
	next.coplay_memory = std::make_shared<coplay::HostMemory>(coplay->host->Memory());
	next.coplay_locked = coplay->locked;
	next.coplay_max_guests = static_cast<int>(coplay->host->MaxGuests());
	next.coplay_join_policy = coplay->join_policy;
	next.coplay_mix_mode = coplay->mix_mode;
}

void StreamSession::CoPlayHandOver(StreamSessionConnectInfo &next)
{
	if(!IsCoPlayHosting())
		return;
	CoPlayRemember(next);
	CHIAKI_LOGI(GetChiakiLog(), "Play Together: another source takes over, the room stays (%zu remembered)",
		next.coplay_memory->admitted.size());
	// Now, not when this session is gone: the next one opens the same port at once
	keep_guests = true;
	CoPlayStopThreads();
}

void StreamSession::CoPlayFini()
{
	CoPlayStopThreads();
	CoPlayCamProvider::ClearAll();
	MusicCoverProvider::ForgetRoom();
	delete coplay;
	coplay = nullptr;
	CoPlayChatFini();
}

coplay::Host *StreamSession::CoPlayHost() const
{
	return coplay ? coplay->host.get() : nullptr;
}

QString StreamSession::CoPlayOwnName() const
{
	if(!coplay)
		return QString();
	// As everybody in the room gets it from the host
	const auto plain = [](const QString &name) { return QString::fromStdString(coplay::PlainName(name.toStdString())); };
	if(!coplay->own_name.isEmpty())
		return plain(coplay->own_name);
	return IsCoPlayGuest() ? tr("You") : plain(coplay->host_name);
}

std::shared_ptr<coplay::Client> StreamSession::CoPlayClient() const
{
	if(!coplay)
		return nullptr;
	QMutexLocker locker(&coplay->client_mutex);
	return coplay->client;
}


bool StreamSession::IsCoPlayActive() const
{
	return IsCoPlayGuest() || IsCoPlayHosting();
}

bool StreamSession::IsCoPlayGuest() const
{
	return coplay && coplay->client;
}

bool StreamSession::IsCoPlayHosting() const
{
	return coplay && coplay->host && coplay->hosting;
}

bool StreamSession::CoPlayHasRoom() const
{
	return coplay && coplay->host;
}

QList<StreamStats::GuestValues> StreamSession::GetCoPlayGuestStats() const
{
	QList<StreamStats::GuestValues> out;
	if(!IsCoPlayHosting())
		return out;
	// A report this old says nothing about now any more (the guest froze, or its way up broke)
	static constexpr uint64_t kReportStaleMs = 3500;
	// The longest frame time of about the last two seconds
	static constexpr size_t kWorstOf = 120;
	for(const coplay::GuestStatsInfo &g : coplay->host->GuestStats())
	{
		StreamStats::GuestValues v;
		v.slot = g.slot;
		v.name = QString::fromStdString(g.name);
		v.route = static_cast<int>(g.route);
		v.video = g.video;
		v.reports = g.reports;
		v.rtt_ms = g.rtt_ms ? static_cast<double>(g.rtt_ms) : -1;
		v.loss_percent = g.loss_permille != coplay::kStatUnknown16 ? g.loss_permille / 10.0 : -1;
		v.fell_behind = static_cast<int>(g.fell_behind);
		const coplay::StatsReport &r = g.report;
		if(g.have_report && g.report_age_ms < kReportStaleMs)
		{
			auto tenths = [](uint16_t x) { return x == coplay::kStatUnknown16 ? -1.0 : x / 10.0; };
			auto whole = [](uint32_t x) { return x == coplay::kStatUnknown32 ? -1 : static_cast<int>(std::min<uint32_t>(x, INT32_MAX)); };
			v.arriving_fps = tenths(r.fps_x10);
			v.shown_fps = tenths(r.shown_fps_x10);
			v.frame_ms = tenths(r.frame_time_x10);
			v.jitter_ms = tenths(r.jitter_x10);
			v.decode_ms = tenths(r.decode_x10);
			v.mbps = r.kbps == coplay::kStatUnknown32 ? -1 : r.kbps / 1000.0;
			v.frames_lost = whole(r.frames_lost);
			v.frames_dropped = whole(r.frames_dropped);
			v.frame_times_ms.reserve(g.frame_times.size());
			for(uint8_t t : g.frame_times)
				v.frame_times_ms.push_back(t * (coplay::kFrameTimeUnitUs / 1000.0f));
			const size_t from = g.frame_times.size() > kWorstOf ? g.frame_times.size() - kWorstOf : 0;
			if(from < g.frame_times.size())
				v.worst_ms = *std::max_element(v.frame_times_ms.begin() + static_cast<std::ptrdiff_t>(from), v.frame_times_ms.end());
		}
		else if(g.loss_permille != coplay::kStatUnknown16 && g.have_report)
		{
			// The loss came with the stale report: unknown too, unless its Ping says one
			v.loss_percent = -1;
		}
		out.append(v);
	}
	return out;
}

void StreamSession::NoteShownStats(int shown_fps, int dropped_this_second)
{
	if(!IsCoPlayGuest())
		return;
	std::shared_ptr<coplay::Client> client = CoPlayClient();
	if(!client)
		return;
	if(dropped_this_second > 0)
		shown_dropped_total += dropped_this_second;
	client->SetShownStats(shown_fps, GetDecodeMs(), shown_dropped_total);
}

QString StreamSession::GetCoPlayInvite() const
{
	if(!IsCoPlayHosting())
		return QString();
	QMutexLocker locker(&coplay->mutex);
	return coplay->invite;
}

QString StreamSession::GetCoPlayInviteLan() const
{
	if(!IsCoPlayHosting())
		return QString();
	return coplay->invite_lan;
}

QString StreamSession::GetCoPlayInvitePublic() const
{
	if(!IsCoPlayHosting())
		return QString();
	// As in the settings: an address the user wrote down is the one for friends elsewhere,
	// otherwise the one that was looked up, which the settings and every session share
	if(!coplay->invite_address.isEmpty())
		return CoPlayInviteFor(coplay->invite_address);
	const QString looked_up = CoPlayPublicAddress::Instance()->Address();
	// None found (address lookup off, or no answer): the router says its own while it forwards the port
	return CoPlayInviteFor(looked_up.isEmpty() ? CoPlayRouterAddress() : looked_up);
}

QString StreamSession::GetCoPlayInviteIPv6() const
{
	// With a relay, this computer's own addresses lead nowhere
	if(!IsCoPlayHosting() || !coplay->relay_host.isEmpty())
		return QString();
	// Without an IPv6 address there is no IPv6 invite, meeting point or not
	const QString address = QString::fromStdString(coplay::GuessGlobalIPv6Address());
	return address.isEmpty() ? QString() : CoPlayInviteFor(address);
}

QString StreamSession::GetCoPlayInviteShown() const { return ShownLink(GetCoPlayInvite()); }
QString StreamSession::GetCoPlayInviteLanShown() const { return ShownLink(GetCoPlayInviteLan()); }
QString StreamSession::GetCoPlayInvitePublicShown() const { return ShownLink(GetCoPlayInvitePublic()); }
QString StreamSession::GetCoPlayInviteIPv6Shown() const { return ShownLink(GetCoPlayInviteIPv6()); }

QString StreamSession::GetCoPlayInviteWeb() const
{
	if(!IsCoPlayHosting() || coplay->web_page.empty() || !coplay->host->WebGuestsOn())
		return QString();
	// Who invites and on what, for the page to say before joining (behind the "#": never seen by
	// a server or a chat app's preview). Only a name the host set: none rather than "Host"
	return QString::fromStdString(coplay::WebInviteLink(coplay->web_page, coplay->invite_secret, coplay->invite_meet,
		coplay::WebStunForLink(coplay->stun_server.toStdString()), coplay->own_name.toStdString(),
		coplay->console.toStdString()));
}

int StreamSession::RelayKbps(int kbps) const
{
	if(!relay_max_kbps || kbps <= 0)
		return kbps;
	return std::min(kbps, static_cast<int>(relay_max_kbps));
}

// The host's bit rate while playing (the room panel's Sharing)

QVariantMap StreamSession::GetCoPlayBitrate() const
{
	QVariantMap m;
	QString kind;
	int auto_kbps = 0;
	if(!IsCoPlayHosting() || talk_room || asleep_room)
		kind = QString();
	else if(gc_remote)
	{
		// A game computer before 1.0.0 keeps the rate it started with
		if(gc_client && (gc_client->SharedFeatures() & coplay::kGcFeatureRate))
			kind = QStringLiteral("gc");
		auto_kbps = PcSource::BitrateFor(pc_width, pc_height, pc_fps);
	}
	else if(pc_source && pc_capture)
	{
		kind = QStringLiteral("pc");
		auto_kbps = RelayKbps(PcSource::BitrateFor(pc_width, pc_height, pc_fps));
	}
	else if(coplay && coplay->card && coplay->card_live)
	{
		kind = QStringLiteral("card");
		auto_kbps = RelayKbps(PcSource::BitrateFor(coplay->console_stream.width, coplay->console_stream.height, coplay->console_stream.fps));
	}
	else if(HasConsole())
		kind = QStringLiteral("console");
	m[QStringLiteral("kind")] = kind;
	m[QStringLiteral("kbps")] = sent_kbps;
	m[QStringLiteral("auto")] = kind == QLatin1String("card") ? true : pc_bitrate_auto;
	m[QStringLiteral("autoKbps")] = auto_kbps;
	m[QStringLiteral("relayKbps")] = static_cast<int>(relay_max_kbps);
	return m;
}

void StreamSession::setCoPlayBitrate(int kbps)
{
	if(!IsCoPlayHosting())
		return;
	kbps = kbps > 0 ? std::clamp(kbps, 1000, 100000) : 0;
	const QString kind = GetCoPlayBitrate().value(QStringLiteral("kind")).toString();
	if(kind == QLatin1String("gc"))
	{
		// As GcStart chooses: Auto adapts between a floor and a ceiling for this picture, a chosen one stays
		const bool adaptive = kbps <= 0;
		const int base = PcSource::BitrateFor(pc_width, pc_height, pc_fps);
		const uint32_t most = static_cast<uint32_t>(adaptive ? PcSource::AutoMaxBitrateFor(pc_width, pc_height, pc_fps)
			: std::clamp(kbps, 2000, 100000));
		const uint32_t floor = static_cast<uint32_t>(std::clamp(base / 4, 2000, 6000));
		gc_client->SetChosenKbps(adaptive, floor, most, adaptive ? static_cast<uint32_t>(base) : 0);
		// A reconnect starts with it too (GcStart)
		pc_video_kbps = kbps;
		CHIAKI_LOGI(GetChiakiLog(), adaptive ? "Game computer: bit rate Auto from now on (%u to %u kbit/s)"
			: "Game computer: bit rate %u kbit/s from now on (at least %u)", static_cast<unsigned>(adaptive ? floor : most),
			static_cast<unsigned>(adaptive ? most : floor));
	}
	else if(kind == QLatin1String("pc"))
	{
		const int k = RelayKbps(kbps > 0 ? kbps : PcSource::BitrateFor(pc_width, pc_height, pc_fps));
		pc_capture->SetBitrate(k, false, true);
		pc_video_kbps = k;
		sent_kbps = k;
		CHIAKI_LOGI(GetChiakiLog(), "This computer: bit rate %s from now on, %d kbit/s", kbps > 0 ? "chosen" : "Auto", k);
	}
	else if(kind == QLatin1String("card"))
	{
		const int k = RelayKbps(kbps > 0 ? kbps
			: PcSource::BitrateFor(coplay->console_stream.width, coplay->console_stream.height, coplay->console_stream.fps));
		coplay->card->SetBitrate(k, false, true);
		sent_kbps = k;
		CHIAKI_LOGI(GetChiakiLog(), "Capture card: bit rate %d kbit/s from now on", k);
	}
	else
		return;
	pc_bitrate_auto = kbps <= 0;
	emit CoPlayBitrateChanged();
}

void StreamSession::CoPlayRelayLimit()
{
	// What the relay said in its welcome, once it took the host
	if(!IsCoPlayHosting() || coplay->relay_host.isEmpty() || coplay->relay_limit_heard || !coplay->settings)
		return;
	const coplay::HostReach reach = coplay->host->Reach();
	if(reach.relay != coplay::RelayState::Ok)
		return;
	coplay->relay_limit_heard = true;
	const uint32_t said = reach.relay_max_kbps;
	// The next session starts within it: the picture is chosen before the relay answers
	coplay->settings->SetCoPlayRelayMaxKbps(coplay->relay_link, coplay->relay_project, said);
	if(said == relay_max_kbps)
		return;
	if(!said)
	{
		CHIAKI_LOGI(GetChiakiLog(), "Play Together: the relay asks for no limit now (it was %u kbit/s for each guest); from the next session on",
			static_cast<unsigned>(relay_max_kbps));
		return;
	}
	CHIAKI_LOGI(GetChiakiLog(), "Play Together: the relay asks for at most %u kbit/s for each guest now (%s before); this session sends about %d",
		static_cast<unsigned>(said), relay_max_kbps ? qPrintable(QString::number(relay_max_kbps)) : "no limit", sent_kbps);
	// More than it asks for goes out until the next session: the host knows why it may stutter
	if(sent_kbps > static_cast<int>(said))
		emit CoPlayNotice(tr("The relay asks for at most %1 Mbit/s for each friend, less than this session sends. Your friends may see the picture stutter until the next session, which keeps within it.")
			.arg(QString::number(said / 1000.0, 'f', said % 1000 ? 1 : 0)));
}

void StreamSession::CoPlayCheckRelayGone()
{
	// The project's relay turned the key away (or did not answer): the session goes on without it,
	// and the invites lead to this computer again
	if(!IsCoPlayHosting() || coplay->relay_host.isEmpty() || !coplay->host->Reach().relay_fallback)
		return;
	const coplay::HostReach reach = coplay->host->Reach();
	coplay::RelayGone gone;
	gone.refusal = reach.relay_refusal;
	gone.error = reach.relay_error;
	gone.queue_ended = coplay->queue && coplay->queue->On();
	gone.made_private = coplay->is_public;
	gone.new_invite = reach.needs_new_key || gone.queue_ended || gone.made_private;
	// Who follows the room link would learn this computer's address: it leads here no more this session
	gone.link_off = !coplay->room_link_name.isEmpty();
	coplay->room_link_off = true;
	if(coplay->room_link_live)
	{
		coplay->room_link_live = false;
		coplay->room_link_timer->stop();
		coplay->room_links->Clear(coplay->room_link_name, coplay->room_link_key, [](const RoomLinks::Answer &) {});
	}
	// Strangers hold the invite: the host keeps quiet until there is another one, and nobody gets that
	// before what brought them is closed. First the queue, whose viewers' turns end
	if(gone.queue_ended)
	{
		coplay->queue->Stop();
		emit CoPlayQueueChanged();
	}
	if(gone.made_private)
	{
		delete coplay->room; // takes it off the list
		coplay->room = nullptr;
		coplay->room_problem.clear();
	}
	const coplay::Secret secret = gone.new_invite ? coplay::GenerateSecret() : coplay->invite_secret;
	{
		QMutexLocker locker(&coplay->mutex);
		coplay->invite_secret = secret;
		coplay->relay_host.clear();
		coplay->invite_port = coplay->own_port;
		coplay->invite_address = coplay->own_address;
		const QString local = QString::fromStdString(coplay::GuessLocalAddress());
		coplay->invite_lan = CoPlayInviteFor(local.isEmpty() ? QStringLiteral("127.0.0.1") : local);
		coplay->invite = coplay->invite_address.isEmpty() ? coplay->invite_lan : CoPlayInviteFor(coplay->invite_address);
	}
	if(gone.new_invite)
	{
		// To nobody who is in: a viewer the queue called may be among them
		coplay->host->SetSecret(secret);
		CoPlayUseSecret(secret);
		coplay->was_public = coplay->was_public || coplay->is_public;
		coplay->is_public = false;
	}
	// This computer's upload carries no larger room; who is in stays
	if(coplay->host->MaxGuests() > coplay::kRoomGuestsDirect)
		SetCoPlayMaxGuests(static_cast<int>(coplay::kRoomGuestsDirect));
	// Friends elsewhere need this computer's address on the internet now
	CoPlayOnSharingStarted();
	CHIAKI_LOGW(GetChiakiLog(), "Play Together: the relay cannot be used (%s); guests join this computer directly%s",
		reach.relay_error.c_str(), gone.new_invite ? ", with a new invite" : "");
	emit CoPlayNotice(QString::fromStdString(coplay::RelayGoneText(gone)));
}

bool StreamSession::CoPlayRelayUp() const
{
	return IsCoPlayHosting() && !coplay->relay_host.isEmpty() && coplay->host->Reach().relay == coplay::RelayState::Ok;
}

void StreamSession::CoPlayReachChanged()
{
	if(!IsCoPlayHosting())
		return;
	CoPlayCheckRoom();
	if(coplay->room_link_waits && CoPlayRelayUp())
		CoPlayUpdateRoomLink();
	// A called viewer gets the way in only while the relay is there
	if(coplay->queue && coplay->queue->On())
	{
		CoPlayQueueRoom();
		CoPlayQueueShare();
	}
	emit CoPlayQueueChanged();
}

void StreamSession::CoPlayKeyWentToStrangers()
{
	if(!coplay || !coplay->host)
		return;
	coplay->host->KeyWentToStrangers(coplay->invite_secret);
	// The private key is the later sessions' too (a public room gets another one each time)
	if(!coplay->is_public && !coplay->was_public && coplay->settings)
		coplay->settings->SetCoPlaySecretWithStrangers(QString::fromStdString(coplay::SecretToString(coplay->invite_secret)));
}

QString StreamSession::GetCoPlayHostCheck() const
{
	const std::shared_ptr<coplay::Client> client = CoPlayClient();
	return client ? QString::fromUtf8(coplay::HostCheckText(client->HostChecked())) : QString();
}

QString StreamSession::GetCoPlayReachText() const
{
	if(!IsCoPlayHosting())
		return QString();
	const coplay::HostReach reach = coplay->host->Reach();
	if(reach.relay != coplay::RelayState::Off && !reach.relay_fallback)
	{
		if(reach.relay == coplay::RelayState::Ok && reach.meet_taken)
			return tr("Another session already uses this invite, so friends over the internet do not find yours. Press New invite and send that one.");
		const QString relay = QString::fromStdString(reach.public_address);
		switch(reach.relay)
		{
			case coplay::RelayState::Ok:
				return tr("Friends join through your relay at %1: this computer sends the game once, however many play along.").arg(relay);
			case coplay::RelayState::Failed:
				switch(static_cast<coplay::TrunkRefusal>(reach.relay_refusal))
				{
					case coplay::TrunkRefusal::KeyNeeded:
						return tr("Your relay at %1 needs an access key. Paste the link with the key its owner gave you; until then nobody can join.").arg(relay);
					case coplay::TrunkRefusal::KeyRefused:
						return tr("Your relay at %1 did not accept this access key, or it was revoked. Ask its owner for a new link; until then nobody can join.").arg(relay);
					case coplay::TrunkRefusal::KeyExpired:
						return tr("The access key for your relay at %1 has run out. Ask its owner for a new one; until then nobody can join.").arg(relay);
					case coplay::TrunkRefusal::KeyOverShare:
						return tr("The access key for your relay at %1 used its share for this month. It works again from the 1st; until then nobody can join.").arg(relay);
					case coplay::TrunkRefusal::Full:
						return tr("Your relay at %1 serves as many sessions as it takes right now. The app keeps trying; nobody can join until then.").arg(relay);
					case coplay::TrunkRefusal::Busy:
						return tr("Your relay at %1 serves another session right now. The app keeps trying; nobody can join until then.").arg(relay);
					case coplay::TrunkRefusal::Version:
						return tr("Your relay at %1 is of another version: update it to this app's version. Nobody can join until then.").arg(relay);
					default:
						return tr("Your relay at %1 cannot be used: %2. Nobody can join until it works again.").arg(relay, QString::fromStdString(reach.relay_error));
				}
			default:
				return tr("Connecting to your relay at %1… If this takes long, check that the relay runs and that its UDP port is open.").arg(relay);
		}
	}
	// What the router said when asked to open the ports by itself (coplayupnp.h)
	bool open = false;
	bool no_public = false;
	const QString router = CoPlayPortsText(&open, &no_public);
	auto both = [](const QString &first, const QString &then) {
		return then.isEmpty() ? first : first + QLatin1Char(' ') + then;
	};
	if(!coplay->meet_on)
		return router;
	if(reach.meet_taken)
		return tr("Another session already uses this invite, so friends over the internet do not find yours. Press New invite and send that one.");
	const QString port = QString::number(coplay->invite_port);
	switch(reach.meet)
	{
		case coplay::MeetState::Failed:
			if(open)
				return tr("The meeting point cannot be reached, so friends in a web browser cannot find you. Your router forwards UDP port %1 to this computer, so friends with the app get in with the Internet invite.").arg(port);
			if(no_public)
				return both(tr("The meeting point cannot be reached, so friends over the internet cannot find you."), router);
			return both(tr("The meeting point cannot be reached: friends over the internet need UDP port %1 forwarded to this computer.").arg(port), router);
		case coplay::MeetState::Ok:
			// Forwarded to this computer: friends get in whatever the routers are like
			if(open)
				return router;
			// A friend has already tried and failed: say what gets everybody in
			if(coplay->unreached)
				return both(tr("A friend found your session but could not get in through the two routers. A relay gets everybody in: the project's, for supporters, on the Host page (it counts from the next time you share)."), router);
			if(reach.mapping == coplay::PortMapping::PerDestination)
				return both(no_public
					? tr("Your router gives every connection a new port (symmetric NAT). Friends with an ordinary router may still get in.")
					: tr("Your router gives every connection a new port (symmetric NAT). Friends with an ordinary router may still get in; if not, forward UDP port %1.").arg(port), router);
			if(reach.public_address.empty() && reach.stun_silent)
				return both(no_public
					? tr("No STUN server answers, so friends cannot be told this computer's address on the internet. Over IPv6 it may still work.")
					: tr("No STUN server answers, so friends cannot be told this computer's address on the internet. Over IPv6 it may still work; otherwise forward UDP port %1.").arg(port), router);
			return both(tr("Friends over the internet can join without a forwarded port, through the meeting point."), router);
		default:
			return router;
	}
}

bool StreamSession::GetCoPlayReachGood() const
{
	if(!IsCoPlayHosting())
		return false;
	const coplay::HostReach reach = coplay->host->Reach();
	if(reach.relay != coplay::RelayState::Off && !reach.relay_fallback)
		return reach.relay == coplay::RelayState::Ok && !reach.meet_taken;
	bool open = false;
	bool no_public = false;
	CoPlayPortsText(&open, &no_public);
	if(!coplay->meet_on)
		return open;
	if(reach.meet_taken)
		return false;
	if(open && reach.meet != coplay::MeetState::Failed)
		return true;
	if(coplay->unreached)
		return false;
	return reach.meet == coplay::MeetState::Ok && reach.mapping != coplay::PortMapping::PerDestination
		&& !(reach.public_address.empty() && reach.stun_silent);
}

bool StreamSession::GetCoPlayHadFriend() const
{
	return IsCoPlayHosting() && coplay->had_friend;
}

int StreamSession::GetCoPlayUnreached() const
{
	return IsCoPlayHosting() ? coplay->unreached : 0;
}

QVariantList StreamSession::GetCoPlayHelpSteps() const
{
	QVariantList list;
	if(!IsCoPlayHosting() || !coplay->unreached)
		return list;
	coplay::ReachFacts facts;
	facts.port = coplay->own_port;
	facts.web_port = coplay->web_port;
	facts.supporter = coplay->own_supporter;
	if(coplay->ports)
	{
		const CoPlayPortMapping::Status s = coplay->ports->GetStatus();
		facts.no_public_address = s.problem == CoPlayPortMapping::Problem::NoPublicAddress;
		facts.router_did_not = s.state == CoPlayPortMapping::State::Done && !facts.no_public_address
			&& (s.problem == CoPlayPortMapping::Problem::NoRouter || std::any_of(s.ports.begin(), s.ports.end(), [](const CoPlayPortMapping::PortResult &p) {
				return p.outcome == CoPlayPortMapping::Outcome::Refused || p.outcome == CoPlayPortMapping::Outcome::Taken;
			}));
	}
	for(const coplay::HelpStep &step : coplay::FriendUnreachedSteps(facts))
		list.append(QVariantMap{ { QStringLiteral("title"), QString::fromStdString(step.title) },
			{ QStringLiteral("text"), QString::fromStdString(step.text) } });
	return list;
}

QString StreamSession::GetCoPlayHelpMessage() const
{
	if(!IsCoPlayHosting())
		return QString();
	const QString web = GetCoPlayInviteWeb();
	return QString::fromStdString(coplay::FriendUnreachedMessage((web.isEmpty() ? ShownLink(GetCoPlayInvitePublic()) : web).toStdString()));
}

/** "UDP port 9410", "UDP ports 9410 and 9411". */
static QString PortWords(QList<uint16_t> ports)
{
	std::sort(ports.begin(), ports.end());
	QStringList numbers;
	for(uint16_t port : ports)
		numbers.append(QString::number(port));
	if(numbers.size() <= 1)
		return StreamSession::tr("UDP port %1").arg(numbers.value(0));
	const QString last = numbers.takeLast();
	return StreamSession::tr("UDP ports %1 and %2").arg(numbers.join(QStringLiteral(", ")), last);
}

QString StreamSession::CoPlayPortsText(bool *open, bool *no_public) const
{
	*open = false;
	*no_public = false;
	if(!coplay || !coplay->ports)
		return QString();
	const CoPlayPortMapping::Status s = coplay->ports->GetStatus();
	// Nothing while the router is being asked: it takes a few seconds
	if(s.state != CoPlayPortMapping::State::Done || s.ports.empty())
		return QString();
	QList<uint16_t> asked, opened, forwarded, taken, refused;
	QString other;
	QString refusal;
	for(const CoPlayPortMapping::PortResult &p : s.ports)
	{
		asked.append(p.port);
		switch(p.outcome)
		{
			case CoPlayPortMapping::Outcome::Opened:
				opened.append(p.port);
				break;
			case CoPlayPortMapping::Outcome::Forwarded:
				forwarded.append(p.port);
				break;
			case CoPlayPortMapping::Outcome::Taken:
				taken.append(p.port);
				if(other.isEmpty())
					other = QString::fromStdString(p.other);
				break;
			case CoPlayPortMapping::Outcome::Refused:
				refused.append(p.port);
				if(refusal.isEmpty())
					refusal = QString::fromStdString(p.detail);
				break;
			default:
				break;
		}
	}
	switch(s.problem)
	{
		case CoPlayPortMapping::Problem::NoRouter:
			return tr("Your router did not answer when asked to open the ports (UPnP is off there, or it has none). If a friend cannot connect, forward %1 to this computer yourself.").arg(PortWords(asked));
		case CoPlayPortMapping::Problem::NoPublicAddress:
			*no_public = true;
			return tr("Your router has no internet address of its own (%1): it is behind your provider's network or another router, so forwarding ports cannot help on this connection. Where a friend cannot get in, a relay helps (Host page, Your own relay).")
				.arg(QString::fromStdString(s.external_address));
		default:
			break;
	}
	QStringList out;
	const bool all = taken.isEmpty() && refused.isEmpty() && opened.size() + forwarded.size() == asked.size();
	if(!opened.isEmpty() || !forwarded.isEmpty())
	{
		const QString what = PortWords(opened + forwarded);
		if(all)
		{
			*open = true;
			out.append(forwarded.isEmpty()
				? tr("The app opened %1 on your router for this session, so friends get in whatever their own router is like.").arg(what)
				: tr("Your router forwards %1 to this computer, so friends get in whatever their own router is like.").arg(what));
		}
		else
			out.append(forwarded.isEmpty()
				? tr("The app opened %1 on your router for this session.").arg(what)
				: tr("Your router forwards %1 to this computer.").arg(what));
	}
	if(!taken.isEmpty())
		out.append(other.isEmpty()
			? tr("Your router already forwards %1 to another device, so the app left it alone. If a friend cannot connect, change that in the router, or choose another port under Settings → Network & invites.").arg(PortWords(taken))
			: tr("Your router already forwards %1 to another computer (%2), so the app left it alone. If a friend cannot connect, change that in the router, or choose another port under Settings → Network & invites.").arg(PortWords(taken), other));
	if(!refused.isEmpty())
		out.append(tr("Your router did not open %1 (%2). If a friend cannot connect, forward it to this computer yourself.").arg(PortWords(refused), refusal));
	return out.join(QLatin1Char(' '));
}

QString StreamSession::CoPlayRouterAddress() const
{
	if(!coplay || !coplay->ports)
		return QString();
	const CoPlayPortMapping::Status s = coplay->ports->GetStatus();
	if(s.state != CoPlayPortMapping::State::Done || s.problem != CoPlayPortMapping::Problem::None || s.ports.empty())
		return QString();
	// The sharing port comes first
	const CoPlayPortMapping::Outcome first = s.ports.front().outcome;
	if(first != CoPlayPortMapping::Outcome::Opened && first != CoPlayPortMapping::Outcome::Forwarded)
		return QString();
	uint8_t bytes[4];
	if(!CoPlayPortMapping::ParseIPv4(s.external_address, bytes) || CoPlayPortMapping::IsPrivateAddress(s.external_address))
		return QString();
	return QString::fromStdString(s.external_address);
}

void StreamSession::CoPlayOpenPorts()
{
	// Not with a relay: friends come in there, and this computer needs no open port
	if(!IsCoPlayHosting() || !coplay->ports || !coplay->relay_host.isEmpty())
		return;
	std::vector<uint16_t> ports{ coplay->host->Port() };
	if(coplay->web_port)
		ports.push_back(coplay->web_port);
	coplay->ports->Open(ports);
}

void StreamSession::CoPlayClosePorts()
{
	if(!coplay || !coplay->ports)
		return;
	const CoPlayPortMapping::Status s = coplay->ports->GetStatus();
	coplay->ports->Close();
	for(const CoPlayPortMapping::PortResult &p : s.ports)
	{
		if(p.outcome == CoPlayPortMapping::Outcome::Opened)
		{
			CHIAKI_LOGI(GetChiakiLog(), "Play Together: the router stops forwarding the ports the app opened");
			break;
		}
	}
}

/** For the session log, in one line; empty when there is nothing to say. */
static QString PortsLogLine(const CoPlayPortMapping::Status &s, bool *problem)
{
	*problem = false;
	QStringList numbers;
	for(const CoPlayPortMapping::PortResult &p : s.ports)
		numbers.append(QString::number(p.port));
	const QString router = s.router.empty() ? QStringLiteral("the router") : QStringLiteral("the router at %1").arg(QString::fromStdString(s.router));
	switch(s.state)
	{
		case CoPlayPortMapping::State::Off:
			return QString();
		case CoPlayPortMapping::State::Working:
			return QStringLiteral("asking the router to forward UDP %1 to this computer (UPnP)").arg(numbers.join(QStringLiteral(", ")));
		default:
			break;
	}
	*problem = true;
	if(s.problem == CoPlayPortMapping::Problem::NoRouter)
		return QStringLiteral("no router answered the UPnP search (off there, or none); UDP %1 is not opened by itself").arg(numbers.join(QStringLiteral(", ")));
	if(s.problem == CoPlayPortMapping::Problem::NoPublicAddress)
		return QStringLiteral("%1 has no internet address of its own (%2): no port asked for, forwarding cannot help")
			.arg(router, QString::fromStdString(s.external_address));
	*problem = false;
	QStringList parts;
	for(const CoPlayPortMapping::PortResult &p : s.ports)
	{
		const QString port = QStringLiteral("UDP %1 ").arg(p.port);
		switch(p.outcome)
		{
			case CoPlayPortMapping::Outcome::Opened:
				parts.append(port + (p.lease_s
					? QStringLiteral("opened for %1 (lease %2 s, renewed)").arg(QString::fromStdString(s.lan_address)).arg(p.lease_s)
					: QStringLiteral("opened for %1 (no lease: taken back when sharing stops)").arg(QString::fromStdString(s.lan_address))));
				break;
			case CoPlayPortMapping::Outcome::Forwarded:
				parts.append(port + QStringLiteral("already forwarded to this computer, left as it is"));
				break;
			case CoPlayPortMapping::Outcome::Taken:
				*problem = true;
				parts.append(port + QStringLiteral("forwarded to another device (%1), left alone")
					.arg(p.other.empty() ? QStringLiteral("not named") : QString::fromStdString(p.other)));
				break;
			case CoPlayPortMapping::Outcome::Refused:
				*problem = true;
				parts.append(port + QStringLiteral("refused (%1: %2)").arg(p.error).arg(QString::fromStdString(p.detail)));
				break;
			default:
				break;
		}
	}
	return QStringLiteral("%1: %2").arg(router, parts.join(QStringLiteral("; ")));
}

void StreamSession::CoPlayPortsChanged()
{
	if(!coplay || !coplay->ports)
		return;
	bool problem = false;
	const QString line = PortsLogLine(coplay->ports->GetStatus(), &problem);
	if(!line.isEmpty() && line != coplay->ports_logged)
	{
		if(problem)
			CHIAKI_LOGW(GetChiakiLog(), "Play Together: %s", qPrintable(line));
		else
			CHIAKI_LOGI(GetChiakiLog(), "Play Together: %s", qPrintable(line));
	}
	coplay->ports_logged = line;
	emit CoPlayChanged();
}

QVariantList StreamSession::GetCoPlayPlayers() const
{
	if(!coplay)
		return {};
	QMutexLocker locker(&coplay->mutex);
	return coplay->players;
}

QVariantList StreamSession::coplayStreamPlayers() const
{
	return streampeople::Shown(GetCoPlayPlayers());
}

bool StreamSession::CoPlayLeftOut(int slot) const
{
	for(const QVariant &v : GetCoPlayPlayers())
	{
		const QVariantMap p = v.toMap();
		if(p.value(QStringLiteral("slot")).toInt() == slot)
			return streampeople::LeftOut(p);
	}
	return false;
}

int StreamSession::GetCoPlayMixMode() const
{
	if(!coplay)
		return 0;
	QMutexLocker locker(&coplay->mutex);
	return coplay->mix_mode;
}

int StreamSession::GetCoPlayMaxGuests() const
{
	if(!coplay || !coplay->host)
		return 0;
	return static_cast<int>(coplay->host->MaxGuests());
}

int StreamSession::GetCoPlayMaxGuestsLimit() const
{
	// With a relay its upload carries the larger room; without one, this computer's does not.
	// A room's size counts you: 16 or 8, so 15 or 7 friends
	const bool relay = coplay && !coplay->relay_host.isEmpty();
	return static_cast<int>(relay ? coplay::kRoomGuests : coplay::kRoomGuestsDirect);
}

void StreamSession::SetCoPlayMaxGuests(int max_guests)
{
	if(!IsCoPlayHosting() || max_guests < 1 || max_guests > GetCoPlayMaxGuestsLimit())
		return;
	if(static_cast<size_t>(max_guests) == coplay->host->MaxGuests())
		return;
	// Fewer than are in removes nobody: newcomers are turned away until there is room
	coplay->host->SetMaxGuests(static_cast<size_t>(max_guests));
	CHIAKI_LOGI(GetChiakiLog(), "Play Together: room for %d friends now", max_guests);
	// The room list says how many fit
	if(coplay->room)
	{
		coplay->room_info.max = max_guests + 1;
		CoPlayUpdateRoom();
	}
	emit CoPlayChanged();
}

QVariantMap StreamSession::GetCoPlayControl() const
{
	QVariantMap m;
	if(!coplay)
		return m;
	coplay::ControlState c;
	bool has = false;
	qint64 at = 0;
	int you = 0;
	bool host_takes_turns = true;
	if(IsCoPlayHosting())
	{
		c = coplay->host->Control();
		has = true;
		at = QDateTime::currentMSecsSinceEpoch();
		QMutexLocker locker(&coplay->mutex);
		host_takes_turns = coplay->host_takes_turns;
	}
	else if(IsCoPlayGuest())
	{
		QMutexLocker locker(&coplay->mutex);
		c = coplay->control;
		has = coplay->has_control;
		at = coplay->control_at_ms;
		you = coplay->client->Welcome().slot;
	}
	auto slot = [](uint8_t s) { return s == coplay::kNoSlot ? -1 : static_cast<int>(s); };
	m["has"] = has;
	m["policy"] = static_cast<int>(c.policy);
	m["holder"] = slot(c.holder);
	m["next"] = slot(c.next);
	m["turnMs"] = static_cast<qint64>(c.turn_ms);
	m["leftMs"] = static_cast<qint64>(c.left_ms);
	m["at"] = at;
	m["paused"] = (c.flags & coplay::kControlPaused) != 0;
	m["mayPass"] = (c.flags & coplay::kControlMayPass) != 0;
	m["skipAbsent"] = (c.flags & coplay::kControlSkipAbsent) != 0;
	m["noSystemButtons"] = (c.flags & coplay::kControlNoSystemButtons) != 0;
	QVariantList order;
	for(uint8_t s : c.order)
		order.append(static_cast<int>(s));
	m["order"] = order;
	m["you"] = you;
	m["hostTakesTurns"] = host_takes_turns;
	return m;
}

void StreamSession::CoPlayArmTurnNotice()
{
	if(!coplay)
		return;
	const QVariantMap c = GetCoPlayControl();
	const int you = c.value(QStringLiteral("you")).toInt();
	const int holder = c.value(QStringLiteral("holder")).toInt();
	const bool next = GetCoPlayMixMode() == static_cast<int>(coplay::MixMode::LastActive) && c.value(QStringLiteral("has")).toBool()
		&& c.value(QStringLiteral("policy")).toInt() == static_cast<int>(coplay::TurnPolicy::Turns)
		&& c.value(QStringLiteral("next")).toInt() == you && holder != you
		&& c.value(QStringLiteral("turnMs")).toLongLong() > 0 && !c.value(QStringLiteral("paused")).toBool();
	if(!coplay->turn_notice)
	{
		coplay->turn_notice = new QTimer(this);
		coplay->turn_notice->setSingleShot(true);
		connect(coplay->turn_notice, &QTimer::timeout, this, [this] {
			const QVariantMap now = GetCoPlayControl();
			coplay->turn_noticed_after = now.value(QStringLiteral("holder")).toInt();
			emit CoPlayNotice(tr("Your turn in half a minute: get ready."));
		});
	}
	coplay->turn_notice->stop();
	// Once per turn of somebody else, however often the state comes
	if(!next || coplay->turn_noticed_after == holder)
		return;
	const qint64 left = c.value(QStringLiteral("leftMs")).toLongLong() - (QDateTime::currentMSecsSinceEpoch() - c.value(QStringLiteral("at")).toLongLong());
	if(left <= 0)
		return;
	coplay->turn_notice->start(static_cast<int>(std::max<qint64>(0, left - static_cast<qint64>(coplay::kTurnNoticeMs))));
}

void StreamSession::CoPlayApplyControl(const QVariantMap &choices)
{
	// Also right after the host is made, before it shares
	if(!coplay || !coplay->host)
		return;
	coplay::Host &host = *coplay->host;
	if(choices.contains(QStringLiteral("guestSystemButtons")))
		host.SetGuestSystemButtons(choices.value(QStringLiteral("guestSystemButtons")).toBool());
	if(choices.contains(QStringLiteral("mayPass")))
		host.SetMayPass(choices.value(QStringLiteral("mayPass")).toBool());
	if(choices.contains(QStringLiteral("turnMinutes")))
	{
		const int minutes = std::clamp(choices.value(QStringLiteral("turnMinutes")).toInt(), 0, 240);
		host.SetTurnLength(static_cast<uint32_t>(minutes) * 60000u);
	}
	if(choices.contains(QStringLiteral("hostTakesTurns")))
	{
		const bool takes = choices.value(QStringLiteral("hostTakesTurns")).toBool();
		{
			QMutexLocker locker(&coplay->mutex);
			coplay->host_takes_turns = takes;
		}
		host.SetHostTakesTurns(takes);
	}
	if(choices.contains(QStringLiteral("skipAbsent")))
		host.SetSkipAbsent(choices.value(QStringLiteral("skipAbsent")).toBool());
	if(choices.contains(QStringLiteral("policy")))
	{
		const int policy = choices.value(QStringLiteral("policy")).toInt();
		if(policy >= 0 && policy <= static_cast<int>(coplay::TurnPolicy::Turns))
			host.SetTurnPolicy(static_cast<coplay::TurnPolicy>(policy));
	}
}

void StreamSession::coplaySetControl(const QVariantMap &choices)
{
	if(!IsCoPlayHosting())
		return;
	CoPlayApplyControl(choices);
	CoPlayUpdatePlayers();
	emit CoPlayChanged();
}

void StreamSession::coplayGiveControl(int slot)
{
	if(!coplay || slot < 0 || slot > static_cast<int>(coplay::kMaxGuests))
		return;
	if(IsCoPlayHosting())
		coplay->host->GiveControl(static_cast<uint8_t>(slot));
	else if(IsCoPlayGuest())
		coplay->client->PassControl(static_cast<uint8_t>(slot));
}

void StreamSession::coplayEndTurn()
{
	if(!coplay)
		return;
	if(IsCoPlayHosting())
		coplay->host->NextTurn();
	else if(IsCoPlayGuest())
		coplay->client->EndTurn();
}

void StreamSession::coplayPauseTurns(bool paused)
{
	if(IsCoPlayHosting())
		coplay->host->PauseTurns(paused);
}

void StreamSession::coplayExtendTurn(int minutes)
{
	if(IsCoPlayHosting() && minutes > 0 && minutes <= 240)
		coplay->host->ExtendTurn(static_cast<uint32_t>(minutes) * 60000u);
}

void StreamSession::coplayMoveInTurns(int slot, int delta)
{
	if(!IsCoPlayHosting() || (delta != -1 && delta != 1))
		return;
	std::vector<uint8_t> order = coplay->host->Control().order;
	auto it = std::find(order.begin(), order.end(), static_cast<uint8_t>(slot));
	if(it == order.end())
		return;
	const long index = it - order.begin();
	const long to = index + delta;
	if(to < 0 || to >= static_cast<long>(order.size()))
		return;
	std::swap(order[static_cast<size_t>(index)], order[static_cast<size_t>(to)]);
	coplay->host->SetTurnOrder(order);
}

void StreamSession::coplaySetTurnOrder(const QVariantList &places)
{
	if(!IsCoPlayHosting())
		return;
	std::vector<uint8_t> order;
	for(const QVariant &v : places)
	{
		const int slot = v.toInt();
		if(slot >= 0 && slot <= static_cast<int>(coplay::kMaxGuests))
			order.push_back(static_cast<uint8_t>(slot));
	}
	coplay->host->SetTurnOrder(order);
}

void StreamSession::coplayNewInvite()
{
	CoPlayNewInvite(coplay::NewKeyFor::GuestsInside);
}

void StreamSession::CoPlayNewInvite(coplay::NewKeyFor tell)
{
	if(!CoPlayHasRoom())
		return;
	const coplay::Secret secret = coplay::GenerateSecret();
	bool waits = false;
	{
		// A room that waits for its console starts with it, here or in the session after this one (CoPlayRememberKey())
		QMutexLocker locker(&coplay->host_mutex);
		waits = !coplay->hosting;
		coplay->host->SetSecret(secret, tell);
	}
	CoPlayUseSecret(secret);
	CHIAKI_LOGI(GetChiakiLog(), "Play Together: new invite; the ones handed out before do not get in any more");
	// Nobody is connected who could be handed it
	if(waits && coplay->had_friend)
		emit CoPlayNotice(CoPlayInviteForThoseWhoWereIn());
}

QString StreamSession::CoPlayInviteForThoseWhoWereIn()
{
	return tr("Your session has a new invite, and nobody who was in has it: send it to them, so that they can join again. Friends in your Friends list get in through your status.");
}

void StreamSession::coplayStartOver()
{
	if(!IsCoPlayHosting())
		return;
	const coplay::Secret secret = coplay::GenerateSecret();
	coplay->host->StartOver(secret);
	CoPlayUseSecret(secret);
	// The chat starts empty, as it does for the guests to come
	CoPlayClearChat();
	CHIAKI_LOGI(GetChiakiLog(), "Play Together: started over; everybody left, only the new invite gets in");
}

static_assert(std::is_same<coplay::Secret, std::array<uint8_t, 16>>::value, "CoPlayUseSecret takes a coplay::Secret");

void StreamSession::CoPlayUseSecret(const std::array<uint8_t, 16> &secret)
{
	{
		QMutexLocker locker(&coplay->mutex);
		coplay->invite_secret = secret;
		const QString local = QString::fromStdString(coplay::GuessLocalAddress());
		coplay->invite_lan = CoPlayInviteFor(!coplay->relay_host.isEmpty() ? coplay->relay_host
			: local.isEmpty() ? QStringLiteral("127.0.0.1") : local);
		coplay->invite = coplay->invite_address.isEmpty() ? coplay->invite_lan : CoPlayInviteFor(coplay->invite_address);
	}
	// Strangers get this one as well: from the list, the queue, or as guests who had the one before (Host::SetSecret())
	if(coplay->room || (coplay->queue && coplay->queue->On()) || coplay->host->Memory().stranger_keys.count(secret))
	{
		CoPlayKeyWentToStrangers();
		// The project's relay went this moment: what brings strangers ends first, and they do not get this one
		if(!coplay->relay_host.isEmpty() && coplay->host->Reach().relay_fallback)
		{
			CoPlayCheckRelayGone();
			return;
		}
	}
	// A public room: the list hands out the new one, once its room at the meeting point is this host's as well
	if(coplay->room)
	{
		coplay->room_info.invite = CoPlayInviteFor(QString());
		CoPlayCheckRoom();
	}
	emit CoPlayNewKey(QString::fromStdString(coplay::SecretToString(secret)), coplay->is_public || coplay->was_public);
	// The room link leads to the new invite at once, and the new invite has a new room code
	CoPlayUpdateRoomLink();
	CoPlayUpdateRoomCode();
	emit CoPlayChanged();
}

void StreamSession::SetCoPlayMixMode(int mode)
{
	const int max_mode = static_cast<int>(pc_source ? coplay::MixMode::EachOwn : coplay::MixMode::HostOnly);
	if(!coplay || !coplay->host || mode < 0 || mode > max_mode)
		return;
	{
		QMutexLocker locker(&coplay->mutex);
		coplay->mix_mode = mode;
	}
	coplay->host->SetMixMode(static_cast<coplay::MixMode>(mode));
	// A game on this computer: as many controllers as the new way needs
	PcPlugPads();
	CoPlayUpdatePlayers();
	// The combined state may have changed with the mode
	SendFeedbackState();
}

bool StreamSession::GetCoPlayConsoleAsleep() const
{
	if(asleep_room)
		return !talk_room;
	return IsCoPlayGuest() && coplay->console_asleep;
}

bool StreamSession::GetCoPlayTalkOnly() const
{
	if(talk_room)
		return true;
	return IsCoPlayGuest() && coplay->talk_only;
}

bool StreamSession::GetCoPlayMayWake() const
{
	if(asleep_room)
		return !talk_room;
	return IsCoPlayGuest() && coplay->console_asleep && coplay->may_wake;
}

int StreamSession::GetCoPlayHostSource() const
{
	if(!IsCoPlayGuest() || !coplay->client)
		return -1;
	return static_cast<int>(coplay->client->Welcome().stream.source);
}

bool StreamSession::GetCoPlayWaking() const
{
	return coplay && coplay->wake_asked;
}

void StreamSession::coplayWake()
{
	if(!GetCoPlayMayWake() || !coplay)
		return;
	coplay->wake_asked = true;
	if(IsCoPlayGuest())
		coplay->client->RequestWake();
	else
		emit CoPlayWakeRequested(QString());
	emit CoPlayChanged();
}

bool StreamSession::GetCoPlayKeyMouseAllowed() const
{
	return IsCoPlayGuest() && coplay->key_mouse_allowed;
}

bool StreamSession::GetCoPlayKeyMouse() const
{
	return IsCoPlayGuest() && coplay->key_mouse_on;
}

void StreamSession::SetCoPlayKeyMouse(bool on)
{
	if(!IsCoPlayGuest() || coplay->key_mouse_on == on)
		return;
	coplay->key_mouse_on = on;
	// Let go of everything when it stops
	coplay->key_mouse.buttons = 0;
	coplay->key_mouse.keys.clear();
	coplay->client->SetKeyMouse(coplay->key_mouse);
	emit CoPlayChanged();
}

bool StreamSession::CoPlayKeyMouseCapturing() const
{
	return IsCoPlayGuest() && coplay->key_mouse_on && coplay->key_mouse_allowed && !CoPlayDesktopCapturing();
}

bool StreamSession::GetCoPlayDesktopAllowed() const
{
	return IsCoPlayGuest() && coplay->desktop_allowed;
}

bool StreamSession::GetCoPlayDesktopOn() const
{
	return GuestDesktopCapturing();
}

bool StreamSession::GuestDesktopCapturing() const
{
	return IsCoPlayGuest() && coplay->desktop_on && coplay->desktop_allowed;
}

bool StreamSession::CoPlayDesktopCapturing() const
{
	// A guest on the host's computer, or the host on its own game computer
	return GuestDesktopCapturing() || GcDesktopCapturing();
}

int StreamSession::GetRoundTripMs() const
{
	if(gc_remote)
		return gc_link_rtt_ms;
	if(std::shared_ptr<coplay::Client> client = CoPlayClient())
	{
		const uint32_t rtt = client->Stats().rtt_ms;
		return rtt ? static_cast<int>(rtt) : -1;
	}
	if(!HasConsole())
		return -1;
	// The console's, measured as the session started (Senkusha)
	return session.rtt_us ? static_cast<int>((session.rtt_us + 500) / 1000) : -1;
}

void StreamSession::CoPlayGuestUpdateLinkStats()
{
	std::shared_ptr<coplay::Client> client = CoPlayClient();
	if(!client)
		return;
	// About once a second, as the apps' and the page's numbers
	const qint64 now = static_cast<qint64>(chiaki_time_now_monotonic_ms());
	if(guest_link_at && now - guest_link_at < 1000)
		return;
	const coplay::ClientStats st = client->Stats();
	// Joined again (a new link counts from 0): this look only takes the numbers
	const bool fresh = !guest_link_at || st.video.fragments < guest_link_fragments_at || st.video.nack_fragments < guest_link_nack_at
		|| st.video.parity_recovered < guest_link_parity_at || st.bytes_received < guest_link_bytes_at;
	double loss = -1;
	if(!fresh)
	{
		// Lost on the way before repairs (asked for again, or made again from parity), of what came, as the apps say it
		const uint64_t missed = (st.video.nack_fragments - guest_link_nack_at) + (st.video.parity_recovered - guest_link_parity_at);
		const uint64_t came = st.video.fragments - guest_link_fragments_at;
		if(came + missed > 0)
			loss = 100.0 * static_cast<double>(missed) / static_cast<double>(came + missed);
		const double mbps = static_cast<double>(st.bytes_received - guest_link_bytes_at) * 8.0 / 1000.0 / static_cast<double>(now - guest_link_at);
		if(mbps != measured_bitrate)
		{
			measured_bitrate = mbps;
			emit MeasuredBitrateChanged();
		}
	}
	guest_link_at = now;
	guest_link_nack_at = st.video.nack_fragments;
	guest_link_parity_at = st.video.parity_recovered;
	guest_link_fragments_at = st.video.fragments;
	guest_link_bytes_at = st.bytes_received;
	if(loss >= 0 && loss / 100.0 != average_packet_loss)
	{
		average_packet_loss = loss / 100.0;
		emit AveragePacketLossChanged();
	}
	const int32_t lost = static_cast<int32_t>(std::min<uint64_t>(st.video.frames_dropped, INT32_MAX));
	if(lost != frames_lost)
	{
		frames_lost = lost;
		emit FramesLostChanged();
	}
	UpdateWeakConnection(loss, st.video.frames_dropped);
}

void StreamSession::UpdateWeakConnection(double loss_percent, uint64_t frames_lost_total)
{
	// Settings › Sound & Wi-Fi › Warn about weak Wi-Fi, as it stands now (it may change while playing)
	const double limit = app_settings ? static_cast<double>(app_settings->GetWifiDroppedNotif()) : 3.0;
	const bool weak = weak_note.Sample(chiaki_time_now_monotonic_ms(), loss_percent, frames_lost_total, limit);
	if(weak != weak_connection)
	{
		weak_connection = weak;
		emit WeakConnectionChanged();
	}
}

bool StreamSession::CoPlayDesktopPointerShown() const
{
	// Windows, macOS and the Linux desktops share the pointer in the picture (KDE's and GNOME's drawn
	// in by the game computer from 1.0.0); gamescope draws none
	return gc_mode != coplay::kGcModeGame;
}

namespace {

/** Holds a key (a USB HID usage) down or lets it go in `km`; false if nothing changed. */
bool HoldKey(coplay::KeyMouseState &km, uint8_t hid, bool down)
{
	auto it = std::find(km.keys.begin(), km.keys.end(), hid);
	if(down && it == km.keys.end() && km.keys.size() < coplay::KeyMouseState::kMaxKeys)
		km.keys.push_back(hid);
	else if(!down && it != km.keys.end())
		km.keys.erase(it);
	else
		return false;
	return true;
}

/**
 * A key, a mouse button or the wheel into `km` (the wheel added to its totals); false for what it
 * does not carry (a repeated key, a key without its place on the keyboard, another event).
 */
bool KeyMouseFromEvent(QEvent *event, coplay::KeyMouseState &km)
{
	switch(event->type())
	{
		case QEvent::KeyPress:
		case QEvent::KeyRelease:
		{
			auto e = static_cast<QKeyEvent *>(event);
			if(e->isAutoRepeat())
				return false;
			// The key's place on the keyboard, whatever its letter
#if defined(Q_OS_WIN)
			const uint8_t hid = KeyMap::WindowsToHid(e->nativeScanCode());
#elif defined(Q_OS_MACOS)
			const uint8_t hid = KeyMap::MacToHid(e->nativeVirtualKey());
#else
			const uint8_t hid = e->nativeScanCode() > 8 ? KeyMap::EvdevToHid(e->nativeScanCode() - 8) : 0;
#endif
			if(!hid)
				return false;
			HoldKey(km, hid, event->type() == QEvent::KeyPress);
			return true;
		}
		case QEvent::MouseButtonPress:
		case QEvent::MouseButtonDblClick:
		case QEvent::MouseButtonRelease:
		{
			const Qt::MouseButtons held = static_cast<QMouseEvent *>(event)->buttons();
			uint8_t buttons = 0;
			if(held & Qt::LeftButton)
				buttons |= coplay::kMouseLeft;
			if(held & Qt::RightButton)
				buttons |= coplay::kMouseRight;
			if(held & Qt::MiddleButton)
				buttons |= coplay::kMouseMiddle;
			if(held & Qt::BackButton)
				buttons |= coplay::kMouseBack;
			if(held & Qt::ForwardButton)
				buttons |= coplay::kMouseForward;
			km.buttons = buttons;
			return true;
		}
		case QEvent::Wheel:
		{
			// In 1/120 of a notch, up and right positive, as on the wire
			const QPoint angle = static_cast<QWheelEvent *>(event)->angleDelta();
			km.wheel_y += angle.y();
			km.wheel_x += angle.x();
			return true;
		}
		default:
			return false;
	}
}

/** Where the pointer is over the picture, 0..1 each way, as 0..65535 on the wire. */
uint16_t PicturePlace(double v)
{
	return static_cast<uint16_t>(std::lround(std::clamp(v, 0.0, 1.0) * 65535.0));
}

} // namespace

void StreamSession::coplaySetDesktopOn(bool on)
{
	if(!IsCoPlayGuest())
		return;
	on = on && coplay->desktop_allowed;
	if(coplay->desktop_on == on)
		return;
	coplay->desktop_on = on;
	// Let go of everything at the change: the host lets go of what the other way held
	// (Host: from the game to the computer or back)
	coplay::KeyMouseState &km = coplay->key_mouse;
	km.buttons = 0;
	km.keys.clear();
	km.absolute = on;
	if(on)
		coplay->key_mouse_on = false; // the computer or the game, not both
	coplay->client->SetKeyMouse(km);
	emit CoPlayChanged();
}

void StreamSession::CoPlayDesktopPointer(double x, double y)
{
	// The host's own on its game computer: only when it moved (using the pointer keeps it the host's)
	if(GcDesktopCapturing())
	{
		if(!gc_desktop_own)
			return;
		coplay::KeyMouseState &own = *gc_desktop_own;
		const uint16_t px = PicturePlace(x), py = PicturePlace(y);
		if(gc_desktop_placed && px == own.x && py == own.y)
			return;
		own.absolute = true;
		own.x = px;
		own.y = py;
		gc_desktop_placed = true;
		GcDesktopOwn(0, 0);
		return;
	}
	if(!GuestDesktopCapturing())
		return;
	coplay::KeyMouseState &km = coplay->key_mouse;
	km.absolute = true;
	km.x = PicturePlace(x);
	km.y = PicturePlace(y);
	coplay->client->SetKeyMouse(km);
}

void StreamSession::CoPlayDesktopKey(uint8_t hid, bool down)
{
	if(!hid)
		return;
	if(GcDesktopCapturing())
	{
		if(gc_desktop_own && HoldKey(*gc_desktop_own, hid, down))
			GcDesktopOwn(0, 0);
		return;
	}
	if(!GuestDesktopCapturing())
		return;
	if(HoldKey(coplay->key_mouse, hid, down))
		coplay->client->SetKeyMouse(coplay->key_mouse);
}

void StreamSession::CoPlayKeyMouseMove(int dx, int dy)
{
	if(!CoPlayKeyMouseCapturing())
		return;
	coplay->key_mouse.move_x += dx;
	coplay->key_mouse.move_y += dy;
	coplay->client->SetKeyMouse(coplay->key_mouse);
}

void StreamSession::CoPlayKeyMouseLetGo()
{
	// The host's own on its game computer: let go, and the pointer is free for the guests at once
	if(gc_remote)
	{
		GcDesktopLetGo();
		return;
	}
	if(!IsCoPlayGuest())
		return;
	coplay::KeyMouseState &km = coplay->key_mouse;
	if(!km.buttons && km.keys.empty())
		return;
	km.buttons = 0;
	km.keys.clear();
	coplay->client->SetKeyMouse(km);
}

void StreamSession::CoPlayKeyMouseEvent(QEvent *event)
{
	// The host's own on its game computer
	if(GcDesktopCapturing())
	{
		if(!gc_desktop_own)
			return;
		coplay::KeyMouseState &own = *gc_desktop_own;
		const int32_t wheel_y = own.wheel_y, wheel_x = own.wheel_x;
		if(KeyMouseFromEvent(event, own))
			GcDesktopOwn(own.wheel_y - wheel_y, own.wheel_x - wheel_x);
		return;
	}
	if(!CoPlayKeyMouseCapturing() && !GuestDesktopCapturing())
		return;
	if(KeyMouseFromEvent(event, coplay->key_mouse))
		coplay->client->SetKeyMouse(coplay->key_mouse);
}

bool StreamSession::GetCoPlayVideoEnabled() const
{
	return !coplay || coplay->video_enabled;
}

bool StreamSession::GetPictureOff() const
{
	return IsCoPlayGuest() ? !coplay->video_enabled : console_video_off;
}

bool StreamSession::GetSoundOff() const
{
	// A guest without the picture has no sound either (SetCoPlayVideoEnabled)
	return IsCoPlayGuest() ? !coplay->video_enabled : console_audio_off;
}

void StreamSession::SetCoPlayVideoEnabled(bool enabled)
{
	if(!IsCoPlayGuest() || coplay->video_enabled == enabled)
		return;
	coplay->video_enabled = enabled;
	// Controller only: no picture and no sound, but still rumble, haptics and triggers
	uint8_t others = coplay->client->Want() & (coplay::kWantInputs | coplay::kWantVoice | coplay::kWantCams);
	coplay->client->SetWant(static_cast<uint8_t>((enabled ? coplay::kWantAll : coplay::kWantHaptics) | others));
	CoPlaySyncMusic(); // no music without the picture and sound either
	emit CoPlayChanged();
}

void StreamSession::coplayKick(int slot)
{
	if(!coplay || !coplay->host || slot < 1 || slot > 255)
		return;
	CoPlayNoteRemoved(slot);
	coplay->host->KickGuest(static_cast<uint8_t>(slot));
}

void StreamSession::coplaySetCanControl(int slot, bool allowed)
{
	if(!coplay || !coplay->host || slot < 1 || slot > 255)
		return;
	coplay->host->SetGuestCanControl(static_cast<uint8_t>(slot), allowed);
}

void StreamSession::coplayCopyInvite()
{
	QString invite = GetCoPlayInviteShown();
	if(!invite.isEmpty())
		QGuiApplication::clipboard()->setText(invite);
}

void StreamSession::coplayCopyInviteLan()
{
	QString invite = GetCoPlayInviteLanShown();
	if(!invite.isEmpty())
		QGuiApplication::clipboard()->setText(invite);
}

void StreamSession::coplayCopyInvitePublic()
{
	QString invite = GetCoPlayInvitePublicShown();
	if(!invite.isEmpty())
		QGuiApplication::clipboard()->setText(invite);
}

void StreamSession::coplayCopyInviteIPv6()
{
	QString invite = GetCoPlayInviteIPv6Shown();
	if(!invite.isEmpty())
		QGuiApplication::clipboard()->setText(invite);
}

void StreamSession::coplayCopyInviteWeb()
{
	QString invite = GetCoPlayInviteWeb();
	if(!invite.isEmpty())
		QGuiApplication::clipboard()->setText(invite);
}

void StreamSession::CoPlaySetPictureSize(int width, int height, int fps)
{
	if(!coplay || !coplay->host)
		return;
	coplay::StreamInfo info = coplay->console_stream;
	// A game computer's picture goes to the guests as it comes, H.265 (in HDR) too, as a PS5's; AV1
	// never comes in a room (GcFeatures())
	info.codec = gc_remote && gc_codec <= static_cast<int>(coplay::VideoCodec::H265Hdr)
		? static_cast<coplay::VideoCodec>(gc_codec) : coplay::VideoCodec::H264;
	if(gc_remote && gc_codec > static_cast<int>(coplay::VideoCodec::H265Hdr))
		CHIAKI_LOGW(GetChiakiLog(), "Play Together: the game computer sends AV1, which friends cannot decode");
	info.width = static_cast<uint16_t>(std::clamp(width, 0, 65535));
	info.height = static_cast<uint16_t>(std::clamp(height, 0, 65535));
	if(fps > 0)
		info.fps = static_cast<uint8_t>(std::clamp(fps, 1, 255));
	coplay->console_stream = info;
	coplay->host->SetStreamInfo(info);
}

void StreamSession::SendControllerState(ChiakiControllerState *state)
{
	// Disconnected in the stream menu: the game gets an idle controller from this player
	if(controller_off)
		chiaki_controller_state_set_idle(state);
	if(coplay)
	{
		QMutexLocker locker(&coplay->mutex);
		coplay->local_pad = ToPad(*state);
	}
	if(IsCoPlayGuest())
	{
		coplay->client->SetInput(ToPad(*state));
		return;
	}
	if(pc_source)
	{
		// The host's own controllers reach the game on this computer directly; they still
		// count for who is in control and for what the others see the host press. On a game
		// computer they are player 1 there (streamsession_gc.cpp).
		if(IsCoPlayHosting())
			coplay->host->SetLocalInput(ToPad(*state));
		if(gc_remote && gc_own_pad)
			*gc_own_pad = ToPad(*state);
		PcUpdatePads();
		return;
	}
	if(IsCoPlayHosting())
	{
		coplay->host->SetLocalInput(ToPad(*state));
		FromPad(coplay->host->MixedInput(), state);
	}
	chiaki_session_set_controller_state(&session, state);
}

// ------------------------------------------------------------------ host

void StreamSession::CoPlayUpdatePlayers()
{
	if(!coplay || !coplay->host)
		return;
	// Each their own controller on this computer: newcomers get a player, leavers free theirs
	PcAssignPlayers();
	// A game computer sends at most what friends may get while they are there
	GcGuestLimit();
	QVariantList players;
	if(coplay->hosting)
	{
		QVariantMap me;
		me["player"] = PcPlayerOf(0);
		// A game computer: the other controllers here that are players of their own (2..4)
		if(gc_remote)
		{
			QVariantList local;
			for(const QVariant &v : GetGameComputerPlayers())
			{
				if(v.toMap().value(QStringLiteral("player")).toInt() > 1)
					local.append(v.toMap().value(QStringLiteral("player")));
			}
			me["localPlayers"] = local;
		}
		me["slot"] = 0;
		me["name"] = coplay->host_name;
		me["host"] = true;
		me["you"] = true;
		me["canControl"] = true;
		me["inControl"] = coplay->host->HostInControl();
		me["supporter"] = coplay->own_supporter;
		me["video"] = true;
		me["controller"] = coplay->own_controller.load();
		me["battery"] = coplay->own_battery.load();
		me["avatar"] = AvatarId(coplay->own_avatar_ref);
		me["avatarUrl"] = AvatarUrl(coplay->host->Avatar(coplay->own_avatar_ref.hash));
		{
			const coplay::PlayerLook own = coplay->host->OwnLook();
			LookToMap(me, own, own.kind == coplay::LookKind::Skin ? coplay->host->Avatar(own.skin.hash) : nullptr);
		}
		me["plate"] = QString::fromStdString(coplay::WornOf(coplay->host->OwnWears(), "plate"));
		me["entrance"] = QString::fromStdString(coplay::WornOf(coplay->host->OwnWears(), "entrance"));
		MediaToMap(me, coplay->host->LocalMedia());
		me["mutedHere"] = false;
		players.append(me);
		const std::vector<coplay::GuestInfo> here = coplay->host->Guests();
		coplay->had_friend = coplay->had_friend || !here.empty();
		for(const coplay::GuestInfo &g : here)
		{
			QVariantMap p;
			p["slot"] = g.slot;
			p["name"] = QString::fromStdString(g.name);
			p["host"] = false;
			p["you"] = false;
			p["canControl"] = g.can_control;
			p["inControl"] = g.in_control;
			p["video"] = (g.want & coplay::kWantVideo) != 0;
			p["address"] = QString::fromStdString(g.address);
			p["web"] = g.web;
			p["rttMs"] = static_cast<int>(g.rtt_ms);
			p["controller"] = static_cast<int>(g.controller);
			p["battery"] = static_cast<int>(g.battery);
			p["avatar"] = AvatarId(g.avatar);
			p["avatarUrl"] = g.avatar.Valid() ? AvatarUrl(coplay->host->Avatar(g.avatar.hash)) : QString();
			LookToMap(p, g.look, g.look.kind == coplay::LookKind::Skin ? coplay->host->Avatar(g.look.skin.hash) : nullptr);
			p["plate"] = QString::fromStdString(coplay::WornOf(g.wears, "plate"));
			// The entrance they arrive in, as the host checked it ("" for Pop in)
			p["entrance"] = QString::fromStdString(coplay::WornOf(g.wears, "entrance"));
			MediaToMap(p, g.media);
			p["camBlocked"] = g.cam_blocked;
			p["chatBlocked"] = g.chat_blocked;
			p["fromQueue"] = !g.ticket.empty();
			p["runsQueue"] = g.slot != 0 && g.slot == coplay->host->QueueManager();
			p["twitch"] = QString::fromStdString(g.twitch);
			p["mutedHere"] = coplay->voice->PlayerMuted(g.slot);
			p["player"] = PcPlayerOf(g.slot);
			p["keyMouse"] = g.key_mouse;
			p["desktop"] = g.desktop;
			p["supporter"] = g.supporter;
			players.append(p);
		}
	}
	{
		QMutexLocker locker(&coplay->mutex);
		coplay->players = players;
		coplay->mix_mode = static_cast<int>(coplay->host->GetMixMode());
	}
	CoPlaySyncPlayers(players);
	CoPlayArmTurnNotice();
	if(coplay->room)
	{
		coplay->room_info.players = static_cast<int>(players.size());
		QString initials;
		QList<QByteArray> faces;
		QSet<QString> still;
		for(const QVariant &player : players)
		{
			const QVariantMap p = player.toMap();
			initials += RoomInitial(p.value(QStringLiteral("name")).toString());
			// Each player's picture, where they have one: made small once, sent when they change
			const QString id = p.value(QStringLiteral("avatar")).toString();
			if(id.isEmpty())
			{
				faces.append(QByteArray());
				continue;
			}
			still.insert(id);
			auto it = coplay->room_faces.find(id);
			if(it == coplay->room_faces.end())
				it = coplay->room_faces.insert(id, RoomFace(p.value(QStringLiteral("avatarUrl")).toString()));
			faces.append(it.value());
		}
		for(auto it = coplay->room_faces.begin(); it != coplay->room_faces.end();)
		{
			if(still.contains(it.key()))
				++it;
			else
				it = coplay->room_faces.erase(it);
		}
		coplay->room_info.initials = initials;
		coplay->room_info.twitch = CoPlayRoomTwitch();
		coplay->room->SetFaces(faces);
		coplay->room_info.control = ControlName(coplay->host->GetMixMode());
		CoPlayUpdateRoom();
	}
	emit CoPlayChanged();
}

/** On our own thread, once the session is open to guests. */
void StreamSession::CoPlayOnSharingStarted()
{
	if(!IsCoPlayHosting())
		return;
	// The music player, with the list from last time (nothing plays until the host says so), and
	// whether friends may play theirs
	CoPlayMakeMusicFiles();
	if(coplay->settings)
		coplay->host->SetGuestsPlayMusic(coplay->settings->GetCoPlayGuestsPlayMusic());
	// For trying hosting out without anybody at the window: the invite into a file, as soon as
	// there is one (PSRPT_TEST_INVITE_FILE), and a program's sound shared as the room's music
	// (PSRPT_TEST_SHARE_MUSIC: the first program whose name or title contains it)
	if(qEnvironmentVariableIsSet("PSRPT_TEST_INVITE_FILE") || qEnvironmentVariableIsSet("PSRPT_TEST_SHARE_MUSIC"))
	{
		auto *test = new QTimer(this);
		test->setInterval(1000);
		connect(test, &QTimer::timeout, this, [this, test, tries = 0]() mutable {
			const QString path = qEnvironmentVariable("PSRPT_TEST_INVITE_FILE");
			const QString invite = GetCoPlayInviteLan().isEmpty() ? GetCoPlayInvite() : GetCoPlayInviteLan();
			if(!path.isEmpty() && !invite.isEmpty())
			{
				// The LAN invite first (as before); then the one through the meeting point and the
				// link for browsers, each on a line of its own after a word
				QFile file(path);
				if(file.open(QIODevice::WriteOnly | QIODevice::Truncate))
				{
					file.write(invite.toUtf8() + '\n');
					file.write("app " + GetCoPlayInvite().toUtf8() + '\n');
					file.write("web " + GetCoPlayInviteWeb().toUtf8() + '\n');
				}
			}
			const QString music = qEnvironmentVariable("PSRPT_TEST_SHARE_MUSIC");
			if(!music.isEmpty() && !GetCoPlayMusicShared())
			{
				for(const PcSource::Target &t : PcProgramSound::Programs())
				{
					if(t.app.contains(music, Qt::CaseInsensitive) || t.title.contains(music, Qt::CaseInsensitive))
					{
						coplayShareMusic(t.ToMap());
						break;
					}
				}
			}
			if(++tries >= 30 || ((path.isEmpty() || !invite.isEmpty()) && (music.isEmpty() || GetCoPlayMusicShared())))
				test->deleteLater();
		});
		test->start();
	}
	// Friends elsewhere need this computer's address on the internet in their invite.
	// Sharing is the user's word that it may be asked for; nothing to ask if they wrote one down.
	if(coplay->invite_address.isEmpty())
		CoPlayPublicAddress::Instance()->LookupIfStale(coplay->stun_server);
	// And the router forwards the ports while sharing, if the host lets the app ask it
	CoPlayOpenPorts();
	CoPlayUpdateRoomLink();
	CoPlayUpdateRoomCode();
}

QString StreamSession::GetCoPlayRoomCode() const
{
	if(!IsCoPlayHosting() || !coplay->room_code)
		return QString();
	return coplay->room_code->Code();
}

void StreamSession::CoPlayUpdateRoomCode()
{
	if(!coplay || !IsCoPlayHosting() || coplay->rooms_url.isEmpty())
		return;
	if(!coplay->room_code)
	{
		coplay->room_code = new CoPlayRoomCode(coplay->rooms_url, this);
		connect(coplay->room_code, &CoPlayRoomCode::Changed, this, [this]() {
			if(!coplay || !coplay->room_code)
				return;
			const QString problem = coplay->room_code->Problem();
			if(!problem.isEmpty())
				CHIAKI_LOGW(GetChiakiLog(), "Play Together: the room code: %s", qPrintable(problem));
			emit CoPlayChanged();
		});
	}
	// What the room link leads to: the invite that works from anywhere, and the link for browsers
	QString invite;
	coplay::Secret secret{};
	{
		QMutexLocker locker(&coplay->mutex);
		invite = coplay->meet_on ? CoPlayInviteFor(QString()) : coplay->invite;
		secret = coplay->invite_secret;
	}
	coplay->room_code->Set(secret, invite, GetCoPlayInviteWeb());
}

QString StreamSession::GetCoPlayRoomLink() const
{
	if(!coplay || coplay->room_link_name.isEmpty() || !coplay->room_link_live)
		return QString();
	return supporter::LinkUrl(coplay->room_link_name);
}

void StreamSession::CoPlayUpdateRoomLink()
{
	if(!coplay || coplay->room_link_name.isEmpty() || !IsCoPlayHosting() || coplay->room_link_off)
		return;
	// With a relay chosen, only once it is there: should it turn this session away, nobody has the invite yet
	coplay->room_link_waits = !coplay->relay_host.isEmpty() && !coplay->room_link_live && !CoPlayRelayUp();
	if(coplay->room_link_waits)
		return;
	if(!coplay->room_links)
	{
		coplay->room_links = new RoomLinks(this);
		coplay->room_link_timer = new QTimer(this);
		coplay->room_link_timer->setSingleShot(true);
		connect(coplay->room_link_timer, &QTimer::timeout, this, [this] { CoPlayUpdateRoomLink(); });
	}
	// The invite that works from anywhere: through the meeting point when it is asked, else the address
	QString invite;
	{
		QMutexLocker locker(&coplay->mutex);
		invite = coplay->meet_on ? CoPlayInviteFor(QString()) : coplay->invite;
	}
	QString web = GetCoPlayInviteWeb();
	if(invite.isEmpty())
		return;
	// With the viewer queue on, the link leads to the queue: nobody gets the room's invite without a ticket
	const QString queue = coplay->queue ? coplay->queue->Id() : QString();
	if(!queue.isEmpty())
	{
		invite.clear();
		web.clear();
	}
	else
	{
		CoPlayKeyWentToStrangers();
		// And once more, now that it is said: the relay may have gone meanwhile (CoPlayCheckRelayGone() is on its way)
		if(!coplay->relay_host.isEmpty() && coplay->host->Reach().relay_fallback)
			return;
	}
	coplay->room_links->Set(coplay->room_link_name, coplay->room_link_spelling, coplay->room_link_key, invite, web, queue, [this](const RoomLinks::Answer &a) {
		if(!coplay)
			return;
		if(coplay->room_link_off)
		{
			// The relay went while this was on its way
			coplay->room_links->Clear(coplay->room_link_name, coplay->room_link_key, [](const RoomLinks::Answer &) {});
			return;
		}
		const bool was_live = coplay->room_link_live;
		coplay->room_link_live = a.ok;
		if(!a.ok && a.error != coplay->room_link_error)
		{
			CHIAKI_LOGW(GetChiakiLog(), "Play Together: the room link could not be kept: %s", qPrintable(a.error));
			emit CoPlayNotice(tr("Your room link does not lead here: %1").arg(a.error));
		}
		coplay->room_link_error = a.ok ? QString() : a.error;
		// Sent again while the session is shared, also after an error (the server may be back)
		coplay->room_link_timer->start(a.ok ? a.refresh_ms : 60000);
		if(was_live != coplay->room_link_live)
		{
			emit CoPlayChanged();
			CoPlayQueueRoom();
		}
	});
}

// ------------------------------------------------------------------ the viewer queue

void StreamSession::CoPlayQueueRoom()
{
	if(!coplay || !coplay->queue)
		return;
	ViewerQueueHost::Room r;
	r.host_name = coplay->own_name.isEmpty() ? coplay->host_name : coplay->own_name;
	r.twitch = coplay_queue_twitch;
	r.chat = coplay_queue_chat;
	// A guest runs it: the page names that streamer, and "!join" is typed in that streamer's chat
	const uint8_t manager = coplay->host ? coplay->host->QueueManager() : 0;
	if(manager != 0)
	{
		for(const coplay::GuestInfo &g : coplay->host->Guests())
		{
			if(g.slot == manager)
				r.host_name = QString::fromStdString(g.name);
		}
		r.twitch = coplay->queue_manager_twitch;
		r.chat = coplay->queue_manager_chat;
	}
	r.title = coplay->room_info.game.isEmpty() ? coplay->room_info.title : coplay->room_info.game;
	r.room_link = GetCoPlayRoomLink();
	// Called viewers join through the relay: the page's link works in the apps too. Without it nobody
	// is given a way in, whatever else the queue does
	const bool relay = CoPlayRelayUp();
	if(relay)
		r.invite = GetCoPlayInviteWeb();
	if(relay && r.invite.isEmpty())
	{
		QMutexLocker locker(&coplay->mutex);
		r.invite = coplay->meet_on ? CoPlayInviteFor(QString()) : coplay->invite;
	}
	coplay->queue->SetRoom(r);
}

QVariantMap StreamSession::GetCoPlayQueue() const
{
	QVariantMap m;
	if(!app_settings)
		return m;
	// A guest the host lets run its queue: the host's, as it told us
	if(CoPlayQueueManaging())
		return CoPlayRemoteQueue();
	m = coplay && coplay->queue ? coplay->queue->State() : ViewerQueueHost::SavedState(app_settings);
	const bool hosting = coplay && coplay->host && IsCoPlayHosting();
	// Who runs it, when a guest does
	const uint8_t manager = hosting ? coplay->host->QueueManager() : 0;
	m[QStringLiteral("managerSlot")] = manager;
	if(manager != 0)
	{
		for(const coplay::GuestInfo &g : coplay->host->Guests())
		{
			if(g.slot == manager)
				m[QStringLiteral("managerName")] = g.name.empty() ? tr("A guest") : QString::fromStdString(g.name);
		}
		m[QStringLiteral("chatOf")] = coplay->queue_manager_twitch;
		m[QStringLiteral("chatRead")] = coplay->queue_manager_chat;
	}
	const bool relay = CoPlayRelayUp();
	m[QStringLiteral("allowed")] = relay;
	m[QStringLiteral("why")] = !hosting ? tr("Share your game first.")
		: !relay && !coplay->relay_host.isEmpty() ? tr("The relay is not connected right now. The queue needs it, so that nobody in it learns your address: it calls viewers again once it is back.")
		: !relay ? tr("The queue needs a relay, so that nobody in it learns your address: the project's relay with a membership, or one of your own (Host page, Relay).")
		: QString();
	m[QStringLiteral("seatsMost")] = static_cast<int>(coplay && coplay->host ? std::max(1, GetCoPlayMaxGuestsLimit()) : 1);
	return m;
}

void StreamSession::coplayQueueOn(bool on)
{
	if(CoPlayQueueManaging())
	{
		coplay::QueueControl c;
		c.action = coplay::QueueAction::Switch;
		c.on = on;
		CoPlayQueueSend(c);
		return;
	}
	if(!app_settings || !coplay || !coplay->host || !IsCoPlayHosting())
		return;
	if(on && !CoPlayRelayUp())
		return;
	if(!coplay->queue)
	{
		coplay->queue = new ViewerQueueHost(app_settings, this);
		connect(coplay->queue, &ViewerQueueHost::Changed, this, &StreamSession::CoPlayQueueChanged);
		connect(coplay->queue, &ViewerQueueHost::Changed, this, &StreamSession::CoPlayQueueShare);
		connect(coplay->queue, &ViewerQueueHost::Notice, this, &StreamSession::CoPlayNotice);
	}
	if(on == coplay->queue->On())
		return;
	if(on)
	{
		CoPlayKeyWentToStrangers();
		CoPlayQueueRoom();
		coplay->queue->Start(coplay->host.get());
		// The room link leads to the queue
		CoPlayUpdateRoomLink();
	}
	else
	{
		coplay->queue->Stop();
		// The viewers it called had the invite: the room gets another one, which who is in is handed, and the
		// room link leads to that
		coplayNewInvite();
		emit CoPlayNotice(QString::fromStdString(coplay::QueueOffText(!GetCoPlayRoomLink().isEmpty())));
	}
	emit CoPlayQueueChanged();
}

void StreamSession::coplayQueueSet(const QVariantMap &choices)
{
	if(!app_settings)
		return;
	if(CoPlayQueueManaging())
	{
		// Every setting at once: what the window shows, changed by these choices
		const QVariantMap now = CoPlayRemoteQueue();
		auto pick = [&](const char *key) { const QString k = QString::fromLatin1(key); return choices.contains(k) ? choices.value(k) : now.value(k); };
		coplay::QueueControl c;
		c.action = coplay::QueueAction::Settings;
		c.seats = static_cast<uint8_t>(qBound(1, pick("seats").toInt(), static_cast<int>(coplay::kRoomGuests)));
		c.turn_minutes = static_cast<uint16_t>(qBound(0, pick("turnMinutes").toInt(), 240));
		c.subscribers_first = pick("subscribersFirst").toBool();
		c.skip_absent = pick("skipAbsent").toBool();
		c.twitch_only = pick("twitchOnly").toBool();
		c.open = pick("open").toBool();
		c.microphone = pick("mic").toBool();
		c.camera = pick("camera").toBool();
		c.chat = pick("chat").toBool();
		CoPlayQueueSend(c);
		// Shown at once, and what the next press starts from: the host's answer takes a moment, and a second
		// switch pressed meanwhile would send the first one's old value back
		coplay->queue_remote[QStringLiteral("seats")] = static_cast<int>(c.seats);
		coplay->queue_remote[QStringLiteral("turnMinutes")] = static_cast<int>(c.turn_minutes);
		coplay->queue_remote[QStringLiteral("subscribersFirst")] = c.subscribers_first;
		coplay->queue_remote[QStringLiteral("skipAbsent")] = c.skip_absent;
		coplay->queue_remote[QStringLiteral("twitchOnly")] = c.twitch_only;
		coplay->queue_remote[QStringLiteral("open")] = c.open;
		coplay->queue_remote[QStringLiteral("mic")] = c.microphone;
		coplay->queue_remote[QStringLiteral("camera")] = c.camera;
		coplay->queue_remote[QStringLiteral("chat")] = c.chat;
		emit CoPlayQueueChanged();
		return;
	}
	if(coplay && coplay->queue)
		coplay->queue->Set(choices);
	else
		ViewerQueueHost::SaveChoices(app_settings, choices);
	emit CoPlayQueueChanged();
}

void StreamSession::coplayQueueRoundOver()
{
	if(CoPlayQueueManaging())
	{
		coplay::QueueControl c;
		c.action = coplay::QueueAction::RoundOver;
		CoPlayQueueSend(c);
	}
	else if(coplay && coplay->queue)
		coplay->queue->RoundOver();
}

void StreamSession::coplayQueueKeepRound()
{
	if(CoPlayQueueManaging())
	{
		coplay::QueueControl c;
		c.action = coplay::QueueAction::KeepRound;
		CoPlayQueueSend(c);
	}
	else if(coplay && coplay->queue)
		coplay->queue->KeepRound();
}

void StreamSession::coplayQueueRemove(const QString &entry)
{
	if(CoPlayQueueManaging())
	{
		coplay::QueueControl c;
		c.action = coplay::QueueAction::Remove;
		c.entry = entry.left(32).toStdString();
		CoPlayQueueSend(c);
	}
	else if(coplay && coplay->queue)
		coplay->queue->Remove(entry);
}

void StreamSession::coplayQueueOwn(const QString &entry, int which, bool on)
{
	if(CoPlayQueueManaging())
	{
		if(which < 0 || which > 2)
			return;
		coplay::QueueControl c;
		c.action = coplay::QueueAction::Own;
		c.entry = entry.left(32).toStdString();
		c.which = static_cast<uint8_t>(which);
		c.on = on;
		CoPlayQueueSend(c);
	}
	else if(coplay && coplay->queue)
		coplay->queue->SetOwn(entry, which, on);
}

void StreamSession::SetCoPlayQueueChannel(const QString &login, bool chat)
{
	if(login == coplay_queue_twitch && chat == coplay_queue_chat)
		return;
	coplay_queue_twitch = login;
	coplay_queue_chat = chat;
	CoPlayQueueRoom();
	// Running the host's queue: the host hears whose chat is read for "!join" now
	if(CoPlayQueueManaging())
	{
		coplay::QueueControl c;
		c.action = coplay::QueueAction::Chat;
		c.on = chat;
		c.entry = login.left(25).toStdString();
		CoPlayQueueSend(c);
	}
}

void StreamSession::CoPlayQueueJoin(const ViewerQueueHost::JoinProof &proof)
{
	// Running the host's queue: a "!join CODE" in our chat goes to the host, which ties the place to that account
	if(CoPlayQueueManaging())
	{
		coplay::QueueControl c;
		c.action = coplay::QueueAction::Proven;
		c.entry = proof.code.substr(0, 32);
		c.twitch_id = proof.twitch_id;
		c.login = proof.login;
		c.name = proof.name;
		c.badges = proof.badges;
		CoPlayQueueSend(c);
		return;
	}
	if(coplay && coplay->queue)
		coplay->queue->Proven(proof);
}

// ------------------------------------------------------------------ a guest runs the viewer queue

bool StreamSession::CoPlayQueueManaging() const
{
	return coplay && coplay->client && !IsCoPlayHosting() && coplay->queue_managing.load();
}

void StreamSession::CoPlayQueueSend(const coplay::QueueControl &control)
{
	if(coplay && coplay->client)
		coplay->client->SendQueueControl(control);
}

QVariantMap StreamSession::CoPlayRemoteQueue() const
{
	QVariantMap m = coplay ? coplay->queue_remote : QVariantMap();
	if(!coplay)
		return m;
	// What goes on by itself counts on from when the host made the state, and since we heard of it. It is made
	// the moment a round starts or a viewer is called, so it says 0 then: what runs is told by the round and the
	// viewer's state, not by the number
	const qint64 age = static_cast<qint64>(coplay->queue_now.age_ms)
		+ (coplay->queue_now_at ? std::max<qint64>(0, QDateTime::currentMSecsSinceEpoch() - coplay->queue_now_at) : 0);
	const bool runs = coplay->queue_now.on;
	auto on = [age, runs](const QVariantList &list) {
		QVariantList out;
		for(const QVariant &v : list)
		{
			QVariantMap e = v.toMap();
			const QString state = e.value(QStringLiteral("state")).toString();
			if(runs && (state == QLatin1String("called") || state == QLatin1String("playing")))
				e[QStringLiteral("since")] = e.value(QStringLiteral("since")).toLongLong() + age;
			out.append(e);
		}
		return out;
	};
	m[QStringLiteral("playing")] = on(m.value(QStringLiteral("playing")).toList());
	m[QStringLiteral("line")] = on(m.value(QStringLiteral("line")).toList());
	if(runs && m.value(QStringLiteral("round")).toInt() > 0)
		m[QStringLiteral("roundStartedAgo")] = m.value(QStringLiteral("roundStartedAgo")).toLongLong() + age;
	if(runs && m.value(QStringLiteral("timed")).toBool())
		m[QStringLiteral("roundLeft")] = std::max<qint64>(0, m.value(QStringLiteral("roundLeft")).toLongLong() - age);
	m[QStringLiteral("on")] = runs;
	m[QStringLiteral("allowed")] = coplay->queue_now.allowed;
	// Ours to run, the room the host's
	m[QStringLiteral("remote")] = true;
	m[QStringLiteral("hostName")] = coplay->queue_host_name;
	return m;
}

void StreamSession::CoPlayQueueManagingChanged(bool managing)
{
	if(!coplay)
		return;
	const QString host = coplay->queue_host_name.isEmpty() ? tr("The host") : coplay->queue_host_name;
	if(managing)
	{
		emit CoPlayNotice(tr("%1 lets you run the viewer queue: open it in the room panel. Your stream gets its card.").arg(host));
		// Whose chat is read for "!join": ours, while one of our chats comes in
		coplay::QueueControl c;
		c.action = coplay::QueueAction::Chat;
		c.on = coplay_queue_chat;
		c.entry = coplay_queue_twitch.left(25).toStdString();
		CoPlayQueueSend(c);
	}
	else
	{
		coplay->queue_remote.clear();
		coplay->queue_now = coplay::QueueNow();
		coplay->queue_now_at = 0;
		emit CoPlayNotice(tr("%1 runs the viewer queue again.").arg(host));
	}
	emit CoPlayQueueChanged();
}

void StreamSession::coplayQueueManager(int slot)
{
	if(!coplay || !coplay->host || !IsCoPlayHosting() || slot < 0 || slot > 255)
		return;
	QString name;
	for(const coplay::GuestInfo &g : coplay->host->Guests())
	{
		// A guest of an app (a web browser cannot go live), and not a viewer who came from the queue itself
		if(g.slot == slot && !g.web && g.ticket.empty())
			name = g.name.empty() ? tr("A guest") : QString::fromStdString(g.name);
	}
	if(slot != 0 && name.isEmpty())
		return;
	coplay->queue_manager_twitch.clear();
	coplay->queue_manager_chat = false;
	coplay->host->SetQueueManager(static_cast<uint8_t>(slot));
	const uint8_t now = coplay->host->QueueManager();
	if(now != slot)
		return; // not a guest of an app
	coplay->queue_manager_seen = now;
	CoPlayQueueRoom();
	CoPlayQueueShare();
	emit CoPlayQueueChanged();
	emit CoPlayNotice(slot ? tr("%1 runs the viewer queue now: their app shows it and their stream gets its card. Viewers still come in through your relay.").arg(name)
		: tr("You run the viewer queue again."));
}

void StreamSession::CoPlayQueueManagerCheck()
{
	if(!coplay || !coplay->host)
		return;
	const uint8_t now = coplay->host->QueueManager();
	if(now == coplay->queue_manager_seen)
		return;
	const uint8_t was = coplay->queue_manager_seen;
	coplay->queue_manager_seen = now;
	if(was != 0 && now == 0)
	{
		coplay->queue_manager_twitch.clear();
		coplay->queue_manager_chat = false;
		emit CoPlayNotice(tr("The guest who ran the viewer queue left: you run it again. Everybody in line keeps their place."));
	}
	CoPlayQueueRoom();
	CoPlayQueueShare();
	emit CoPlayQueueChanged();
}

void StreamSession::CoPlayQueueShare()
{
	if(!app_settings || !coplay || !coplay->host || !IsCoPlayHosting() || coplay->host->QueueManager() == 0)
		return;
	coplay::QueueShared shared;
	shared.allowed = CoPlayRelayUp();
	shared.why_not = shared.allowed ? std::string()
		: !coplay->relay_host.isEmpty() ? tr("%1's relay is not connected right now. The queue needs it, so that nobody in it learns their address: it calls viewers again once it is back.")
			.arg(coplay->own_name.isEmpty() ? coplay->host_name : coplay->own_name).toStdString()
		: tr("The queue needs a relay in %1's room, so that nobody in it learns their address: the project's relay with a membership, or one of their own.")
			.arg(coplay->own_name.isEmpty() ? coplay->host_name : coplay->own_name).toStdString();
	shared.seats_most = std::max(1, GetCoPlayMaxGuestsLimit());
	shared.chat_of = coplay->queue_manager_twitch.toStdString();
	shared.chat_read = coplay->queue_manager_chat;
	const std::string json = ViewerQueueHost::ShareJson(coplay->queue, app_settings, shared, true);
	const std::string key = ViewerQueueHost::ShareJson(coplay->queue, app_settings, shared, false);
	coplay->host->SetQueueState(coplay->queue && coplay->queue->On(), shared.allowed, json, key);
}

void StreamSession::CoPlayOnQueueControl(uint8_t slot, const QString &name, const coplay::QueueControl &c)
{
	Q_UNUSED(name);
	if(!coplay || !coplay->host || !IsCoPlayHosting() || slot == 0 || coplay->host->QueueManager() != slot)
		return;
	switch(c.action)
	{
		case coplay::QueueAction::Switch:
			coplayQueueOn(c.on);
			break;
		case coplay::QueueAction::Settings: {
			QVariantMap m;
			m[QStringLiteral("seats")] = static_cast<int>(c.seats);
			m[QStringLiteral("turnMinutes")] = static_cast<int>(c.turn_minutes);
			m[QStringLiteral("subscribersFirst")] = c.subscribers_first;
			m[QStringLiteral("skipAbsent")] = c.skip_absent;
			m[QStringLiteral("twitchOnly")] = c.twitch_only;
			m[QStringLiteral("open")] = c.open;
			m[QStringLiteral("mic")] = c.microphone;
			m[QStringLiteral("camera")] = c.camera;
			m[QStringLiteral("chat")] = c.chat;
			coplayQueueSet(m);
			break;
		}
		case coplay::QueueAction::RoundOver:
			coplayQueueRoundOver();
			break;
		case coplay::QueueAction::KeepRound:
			coplayQueueKeepRound();
			break;
		case coplay::QueueAction::Remove:
			coplayQueueRemove(QString::fromStdString(c.entry));
			break;
		case coplay::QueueAction::Own:
			coplayQueueOwn(QString::fromStdString(c.entry), c.which, c.on);
			break;
		case coplay::QueueAction::Proven:
			if(coplay->queue)
			{
				ViewerQueueHost::JoinProof proof;
				proof.code = c.entry;
				proof.twitch_id = c.twitch_id;
				proof.login = c.login;
				proof.name = c.name;
				proof.badges = c.badges;
				coplay->queue->Proven(proof);
			}
			break;
		case coplay::QueueAction::Chat:
			// The login also without a chat read now (its page leads to that channel); "!join" only with one
			coplay->queue_manager_twitch = QString::fromStdString(c.entry);
			coplay->queue_manager_chat = c.on;
			CoPlayQueueRoom();
			CoPlayQueueShare();
			break;
	}
}

void StreamSession::coplaySetCamBlocked(int slot, bool blocked)
{
	if(coplay && coplay->host && slot > 0 && slot < 256)
		coplay->host->SetGuestCamBlocked(static_cast<uint8_t>(slot), blocked);
}

void StreamSession::coplaySetChatBlocked(int slot, bool blocked)
{
	if(coplay && coplay->host && slot > 0 && slot < 256)
		coplay->host->SetGuestChatBlocked(static_cast<uint8_t>(slot), blocked);
}

void StreamSession::CoPlayOnEvent(ChiakiEvent *event)
{
	if(!coplay || !coplay->host)
		return;
	coplay::Host *host = coplay->host.get();
	switch(event->type)
	{
		case CHIAKI_EVENT_CONNECTED: {
			std::string error;
			bool started = false;
			{
				QMutexLocker locker(&coplay->host_mutex);
				started = host->Start(&error);
				coplay->hosting = started;
			}
			if(started)
			{
				CHIAKI_LOGI(GetChiakiLog(), "Play Together: sharing this session on UDP port %u", host->Port());
				QMetaObject::invokeMethod(this, [this] { CoPlayStartMedia(); }, Qt::QueuedConnection);
				QMetaObject::invokeMethod(this, [this] { CoPlayOnSharingStarted(); }, Qt::QueuedConnection);
			}
			else
			{
				CHIAKI_LOGE(GetChiakiLog(), "Play Together: cannot share this session: %s", error.c_str());
				emit CoPlayNotice(tr("This session is not shared with friends: %1").arg(QString::fromStdString(error)));
			}
			QMetaObject::invokeMethod(this, [this] { CoPlayUpdatePlayers(); }, Qt::QueuedConnection);
			break;
		}
		case CHIAKI_EVENT_QUIT:
			CoPlayStopHost();
			QMetaObject::invokeMethod(this, [this] { CoPlayUpdatePlayers(); }, Qt::QueuedConnection);
			// The capture card is let go with the console: a session that gets it back opens it again
			QMetaObject::invokeMethod(this, [this] { CoPlayStopCard(); }, Qt::QueuedConnection);
			break;
		case CHIAKI_EVENT_RUMBLE:
			host->SetRumble(event->rumble.left, event->rumble.right);
			break;
		case CHIAKI_EVENT_TRIGGER_EFFECTS:
			host->SetTriggerEffects(event->trigger_effects.type_left, event->trigger_effects.type_right,
				event->trigger_effects.left, event->trigger_effects.right);
			break;
		case CHIAKI_EVENT_LED_COLOR:
			host->SetLed(event->led_state);
			break;
		case CHIAKI_EVENT_PLAYER_INDEX:
			host->SetPlayerIndex(event->player_index);
			break;
		case CHIAKI_EVENT_HAPTIC_INTENSITY:
			host->SetHapticIntensity(static_cast<uint8_t>(event->intensity));
			break;
		case CHIAKI_EVENT_TRIGGER_INTENSITY:
			host->SetTriggerIntensity(static_cast<uint8_t>(event->intensity));
			break;
		case CHIAKI_EVENT_MOTION_RESET:
			host->NotifyMotionReset();
			break;
		default:
			break;
	}
}

bool StreamSession::CoPlayVideoSampleCb(uint8_t *buf, size_t buf_size, int32_t frames_lost, bool frame_recovered, void *user)
{
	auto self = static_cast<StreamSession *>(user);
	// For noticing a console that stays connected but stopped sending, see CheckVideoStalled()
	self->last_video_ms = chiaki_time_now_monotonic_ms();
	self->ClipVideo(self->coplay ? self->coplay->console_stream.codec : coplay::VideoCodec::H264, buf, buf_size);
	// Before decoding: the guests get the stream exactly as the console sent it
	if(self->coplay && self->coplay->host)
	{
		CoPlayState *c = self->coplay;
		if(c->card_target.isEmpty())
			c->host->PushVideo(buf, buf_size, frames_lost, frame_recovered);
		else
		{
			// Unless they get a capture card's picture instead. The console's parameter sets are
			// kept for going back to its picture, which the guests cannot decode without them.
			std::lock_guard<std::mutex> lock(c->card_mutex);
			if(coplay::ClassifyFrame(c->console_stream.codec, buf, buf_size) == coplay::FrameKind::Config)
				c->console_config.assign(buf, buf + buf_size);
			if(!c->card_live)
				c->host->PushVideo(buf, buf_size, frames_lost, frame_recovered);
		}
	}
	// Controller only: the picture is for the guests, this computer shows none
	if(self->local_video_off)
		return true;
#if CHIAKI_LIB_ENABLE_PI_DECODER
	if(self->pi_decoder)
		return chiaki_pi_decoder_video_sample_cb(buf, buf_size, self->pi_decoder);
#endif
	return chiaki_ffmpeg_decoder_video_sample_cb(buf, buf_size, frames_lost, frame_recovered, self->ffmpeg_decoder);
}

void StreamSession::CoPlayAudioHeaderCb(ChiakiAudioHeader *header, void *user)
{
	auto self = static_cast<StreamSession *>(user);
	if(self->coplay->host)
	{
		coplay::AudioHeader h;
		h.valid = true;
		h.channels = header->channels;
		h.bits = header->bits;
		h.rate = header->rate;
		h.frame_size = header->frame_size;
		h.unknown = header->unknown;
		// Kept for going back to it while a capture card's sound goes to the guests
		std::lock_guard<std::mutex> lock(self->coplay->card_mutex);
		self->coplay->console_audio = h;
		if(!(self->coplay->card_live && self->coplay->card_sound))
			self->coplay->host->SetAudioHeader(h);
	}
	// Controller only: the sound is for the guests; no output device is opened here
	if(self->local_audio_off)
		return;
	self->coplay->opus_sink.header_cb(header, self->coplay->opus_sink.user);
}

void StreamSession::CoPlayAudioFrameCb(uint8_t *buf, size_t buf_size, void *user)
{
	auto self = static_cast<StreamSession *>(user);
	// Not while a capture card's sound goes to the guests
	if(self->coplay->host && self->coplay->hosting && !(self->coplay->card_live && self->coplay->card_sound))
		self->coplay->host->PushAudio(buf, buf_size);
	if(self->local_audio_off)
		return;
	self->coplay->opus_sink.frame_cb(buf, buf_size, self->coplay->opus_sink.user);
}

void StreamSession::CoPlayOnHaptics(uint8_t *buf, size_t buf_size)
{
	if(coplay && coplay->host && coplay->hosting)
		coplay->host->PushHaptics(buf, buf_size);
}

// ------------------------------------------------------------------ a console on a capture card

void StreamSession::CoPlayStartCard()
{
	if(!coplay || !coplay->host || coplay->card_target.isEmpty() || coplay->card || coplay->card_failed)
		return;
	const PcSource::Target chosen = PcSource::Target::FromMap(coplay->card_target);
	const PcSource::Target target = chosen.kind == QLatin1String("device") ? PcSource::Find(chosen) : PcSource::Target();
	if(!target.Valid())
	{
		CoPlayCardFailed(tr("The capture card \"%1\" is not connected. Your friends see and hear the console through Remote Play.")
			.arg(chosen.title));
		return;
	}

	// The picture the console's session would give the guests, from the card
	PcCapture::Config config;
	config.target = target;
	config.width = coplay->console_stream.width;
	config.height = coplay->console_stream.height;
	config.fps = coplay->console_stream.fps;
	config.video_kbps = RelayKbps(PcSource::BitrateFor(config.width, config.height, config.fps));
	sent_kbps = config.video_kbps;
	PcCapture::Callbacks callbacks;
	// On the capture's threads
	callbacks.on_video = [this](const uint8_t *data, size_t size) {
		std::lock_guard<std::mutex> lock(coplay->card_mutex);
		if(coplay->card_live)
			coplay->host->PushVideo(data, size, 0, false);
	};
	callbacks.on_audio = [this](const uint8_t *data, size_t size) {
		if(!coplay->card_live)
			return;
		if(!coplay->card_sound)
		{
			// The card's first sound: from now on the guests hear the card instead of the console
			std::lock_guard<std::mutex> lock(coplay->card_mutex);
			if(!coplay->card_live)
				return;
			coplay->card_sound = true;
			coplay->host->SetAudioHeader(PcAudioHeader());
		}
		if(coplay->hosting)
			coplay->host->PushAudio(data, size);
	};
	callbacks.on_error = [this](const std::string &why) {
		const QString text = QString::fromStdString(why);
		QMetaObject::invokeMethod(this, [this, text]() {
			CoPlayCardFailed(tr("The capture card stopped: %1. Your friends see and hear the console through Remote Play again.").arg(text));
		}, Qt::QueuedConnection);
	};
	ChiakiLog *session_log = GetChiakiLog();
	callbacks.on_log = [session_log](const std::string &line) {
		CHIAKI_LOGI(session_log, "Capture card: %s", line.c_str());
	};

	// What the guests are told: the card's picture, H.264 as large as the console's (its sound
	// once there is some). They keep the console's controller: theirs still go to it.
	coplay::StreamInfo info = coplay->console_stream;
	info.codec = coplay::VideoCodec::H264;
	{
		std::lock_guard<std::mutex> lock(coplay->card_mutex);
		coplay->host->SetStreamInfo(info);
		// Before the card starts: its first parameter sets go to the guests
		coplay->card_sound = false;
		coplay->card_live = true;
	}
	coplay->card = std::make_unique<PcCapture>(config, callbacks);
	std::string error;
	if(!coplay->card->Start(&error))
	{
		coplay->card.reset();
		CoPlayCardFailed(tr("The capture card cannot be used: %1. Your friends see and hear the console through Remote Play.")
			.arg(QString::fromStdString(error)));
		return;
	}
	CHIAKI_LOGI(GetChiakiLog(), "Capture card: the friends get the picture and sound of \"%s\", their controllers go to the console",
		qPrintable(target.title));
}

void StreamSession::CoPlayStopCard()
{
	if(!coplay || !coplay->card)
		return;
	coplay->card_live = false;
	coplay->card->Stop();
	coplay->card.reset();
}

void StreamSession::CoPlayCardFailed(const QString &notice)
{
	if(!coplay || coplay->card_failed)
		return;
	coplay->card_failed = true;
	CHIAKI_LOGW(GetChiakiLog(), "Capture card: %s", qPrintable(notice));
	if(coplay->host)
	{
		// The console's picture and sound to the guests again, with what they need to decode
		// it: its format, its parameter sets, and (below) a key frame
		std::lock_guard<std::mutex> lock(coplay->card_mutex);
		coplay->card_live = false;
		coplay->card_sound = false;
		coplay->host->SetStreamInfo(coplay->console_stream);
		if(coplay->console_audio.valid)
			coplay->host->SetAudioHeader(coplay->console_audio);
		if(!coplay->console_config.empty())
			coplay->host->PushVideo(coplay->console_config.data(), coplay->console_config.size(), 0, false);
	}
	if(coplay->card)
	{
		coplay->card->Stop();
		coplay->card.reset();
	}
	if(connected)
		RequestIDR();
	emit CoPlayNotice(notice);
}

// ------------------------------------------------------------------ guest

void StreamSession::CoPlayGuestAudioSettingsCb(uint32_t channels, uint32_t rate, void *user)
{
	// A console session blocks its audio thread until the output device is open. Here that
	// would be the thread Stop() waits for, so open it without waiting and let the frames
	// that arrive in between go.
	auto self = static_cast<StreamSession *>(user);
	self->coplay->audio_ready = false;
	QMetaObject::invokeMethod(self, [self, channels, rate] {
		self->InitAudio(channels, rate);
		if(self->coplay)
			self->coplay->audio_ready = true;
	}, Qt::QueuedConnection);
}

void StreamSession::CoPlayGuestAudioFrameCb(int16_t *buf, size_t samples_count, void *user)
{
	auto self = static_cast<StreamSession *>(user);
	if(self->coplay->audio_ready)
		self->PushAudioFrame(buf, samples_count);
}

static bool ValidAudioHeader(const coplay::AudioHeader &h)
{
	if(!h.valid || h.channels < 1 || h.channels > 2 || h.bits != 16)
		return false;
	if(h.rate != 8000 && h.rate != 12000 && h.rate != 16000 && h.rate != 24000 && h.rate != 48000)
		return false;
	return h.frame_size > 0 && h.frame_size <= 5760;
}

void StreamSession::CoPlayStartGuest()
{
	chiaki_opus_decoder_set_cb(&opus_decoder, CoPlayGuestAudioSettingsCb, CoPlayGuestAudioFrameCb, this);

	auto feed_decoder = [this](const uint8_t *data, size_t size, int32_t frames_lost, bool recovered) {
		// The decoder reads a little past the end of what it is given
		std::vector<uint8_t> &buf = coplay->video_buf;
		buf.resize(size + CHIAKI_VIDEO_BUFFER_PADDING_SIZE);
		memcpy(buf.data(), data, size);
		memset(buf.data() + size, 0, CHIAKI_VIDEO_BUFFER_PADDING_SIZE);
		chiaki_ffmpeg_decoder_video_sample_cb(buf.data(), size, frames_lost, recovered, ffmpeg_decoder);
	};

	coplay::ClientCallbacks callbacks;
	callbacks.on_video_config = [this, feed_decoder](const uint8_t *data, size_t size) {
		// The host may switch us between its pictures, which may differ in codec
		CoPlayGuestCodecFor(data, size);
		ClipVideo(CoPlayGuestCodec(), data, size);
		feed_decoder(data, size, 0, false);
	};
	callbacks.on_video_frame = [this, feed_decoder](const coplay::AssembledFrame &frame) {
		ClipVideo(CoPlayGuestCodec(), frame.data.data(), frame.data.size());
		feed_decoder(frame.data.data(), frame.data.size(), static_cast<int32_t>(frame.frames_lost), frame.recovered);

		// The numbers shown in the stream overlay; they belong to our own thread
		if(frame.frames_lost)
		{
			int32_t lost = static_cast<int32_t>(frame.frames_lost);
			QMetaObject::invokeMethod(this, [this, lost] {
				frames_lost += lost;
				emit FramesLostChanged();
			}, Qt::QueuedConnection);
		}
		uint64_t now = coplay::NowMs();
		coplay->bitrate_window_bytes += frame.data.size();
		if(!coplay->bitrate_window_start_ms)
			coplay->bitrate_window_start_ms = now;
		else if(now - coplay->bitrate_window_start_ms >= 1000)
		{
			double mbit = coplay->bitrate_window_bytes * 8.0 / (now - coplay->bitrate_window_start_ms) / 1000.0;
			coplay->bitrate_window_start_ms = now;
			coplay->bitrate_window_bytes = 0;
			QMetaObject::invokeMethod(this, [this, mbit] {
				measured_bitrate = mbit;
				emit MeasuredBitrateChanged();
			}, Qt::QueuedConnection);
		}
	};
	callbacks.on_audio = [this](const uint8_t *data, size_t size) {
		if(coplay->applied_audio.valid)
			coplay->opus_sink.frame_cb(const_cast<uint8_t *>(data), size, coplay->opus_sink.user);
	};
	callbacks.on_haptics = [this](const uint8_t *data, size_t size) {
		PushHapticsFrame(const_cast<uint8_t *>(data), size);
	};
	callbacks.on_music = [this](const uint8_t *data, size_t size) {
		coplay->music_player->Push(data, size);
	};
	// What the room's music is now, and its cover once it is here
	callbacks.on_music_now = [this](const coplay::MusicNow &m) {
		QMetaObject::invokeMethod(this, [this, m]() {
			if(!coplay)
				return;
			// Our own music to the room: somebody else's took over, or the host switched it off
			if(CoPlayOwnMusicOn())
			{
				const bool ours = m.dj != 0 && m.dj == CoPlayOwnSlot();
				if(ours)
					coplay->own_dj_confirmed = true;
				else if(!m.guests_play || coplay->own_dj_confirmed)
				{
					coplay->music_source.reset();
					coplay->music_files_on = false;
					coplay->music_files_here = false;
					if(coplay->music_files)
						coplay->music_files->SetPlaying(false);
					if(coplay->music_up_timer)
						coplay->music_up_timer->stop();
					emit CoPlayNotice(!m.guests_play ? tr("The host stopped music from guests.")
						: tr("Somebody else plays music to the room now."));
				}
			}
			coplay->music_now = m;
			coplay->music_now_at = QDateTime::currentMSecsSinceEpoch();
			coplay->music_now_cover = m.cover.Valid()
				? QStringLiteral("room-") + QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(m.cover.hash.data()),
					static_cast<qsizetype>(m.cover.hash.size())).toHex())
				: QString();
			emit CoPlayMusicChanged();
		}, Qt::QueuedConnection);
	};
	callbacks.on_music_list = [this](const coplay::BlobRef &ref) {
		const coplay::BlobData data = coplay->client ? coplay->client->Avatar(ref.hash) : coplay::BlobData();
		std::vector<coplay::MusicListEntry> entries;
		uint16_t total = 0;
		if(!data || !coplay::ReadMusicList(data->data(), data->size(), entries, total))
			return;
		QVariantList list;
		for(const coplay::MusicListEntry &e : entries)
		{
			QVariantMap m;
			m[QStringLiteral("title")] = QString::fromStdString(e.title);
			m[QStringLiteral("artist")] = QString::fromStdString(e.artist);
			m[QStringLiteral("durationMs")] = static_cast<double>(e.duration_ms);
			list.append(m);
		}
		const uint32_t id = coplay::MusicListId(ref);
		QMetaObject::invokeMethod(this, [this, list, id, total] {
			if(!coplay)
				return;
			coplay->music_list = list;
			coplay->music_list_id = id;
			coplay->music_list_total = total;
			emit CoPlayMusicChanged();
		}, Qt::QueuedConnection);
	};
	callbacks.on_music_cover = [this](const coplay::BlobRef &ref) {
		const QImage image = RoomCoverImage(coplay->client ? coplay->client->Avatar(ref.hash) : coplay::BlobData());
		if(image.isNull())
			return;
		MusicCoverProvider::Set(QStringLiteral("room-") + QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(ref.hash.data()),
			static_cast<qsizetype>(ref.hash.size())).toHex()), image);
		QMetaObject::invokeMethod(this, [this]() {
			if(coplay)
				emit CoPlayMusicChanged();
		}, Qt::QueuedConnection);
	};
	// Runs on the receiving thread, like everything that touches coplay->participants
	auto rebuild_players = [this](uint8_t your_slot, int mix_mode) {
		QVariantList players;
		for(const coplay::Participant &p : coplay->participants)
		{
			QVariantMap m;
			m["slot"] = p.slot;
			m["name"] = QString::fromStdString(p.name);
			m["host"] = (p.flags & coplay::kParticipantHost) != 0;
			m["you"] = p.slot == your_slot;
			m["canControl"] = (p.flags & coplay::kParticipantCanControl) != 0;
			m["inControl"] = (p.flags & coplay::kParticipantInControl) != 0;
			m["maySleep"] = (p.flags & coplay::kParticipantMaySleep) != 0;
			if(p.slot == your_slot)
				coplay->may_sleep = (p.flags & coplay::kParticipantMaySleep) != 0;
			if(p.slot == your_slot)
				coplay->key_mouse_allowed = (p.flags & coplay::kParticipantKeyMouse) != 0;
			if(p.slot == your_slot)
				coplay->may_wake = (p.flags & coplay::kParticipantMayWake) != 0;
			m["keyMouse"] = (p.flags & coplay::kParticipantKeyMouse) != 0;
			// Joined from a web browser: the host says so of every guest
			m["web"] = (p.flags & coplay::kParticipantWeb) != 0;
			// Runs the host's viewer queue (from 1.4.2 hosts)
			m["runsQueue"] = p.slot != 0 && p.slot == coplay->queue_manager.load();
			// Supports the project: the host checked the key
			m["supporter"] = (p.flags & coplay::kParticipantSupporter) != 0;
			m["controller"] = static_cast<int>(p.controller);
			m["battery"] = static_cast<int>(p.battery);
			m["player"] = static_cast<int>(p.player);
			// Only once the picture itself is here
			coplay::BlobData data = p.avatar.Valid() ? coplay->client->Avatar(p.avatar.hash) : nullptr;
			m["avatar"] = data ? AvatarId(p.avatar) : QString();
			m["avatarUrl"] = AvatarUrl(data);
			// Our own skin we have; the others' once they are here (on_skin)
			coplay::BlobData skin_file = p.look.kind != coplay::LookKind::Skin ? nullptr
				: p.slot == your_slot && coplay->own_skin && p.look.skin == coplay->own_look.skin ? coplay->own_skin
				: coplay->client->Avatar(p.look.skin.hash);
			LookToMap(m, p.look, skin_file);
			// Their nameplate and the entrance they arrive in, as the host checked them
			m["plate"] = QString::fromStdString(coplay::WornOf(p.wears, "plate"));
			m["entrance"] = QString::fromStdString(coplay::WornOf(p.wears, "entrance"));
			MediaToMap(m, p.media);
			m["mutedHere"] = coplay->voice->PlayerMuted(p.slot);
			players.append(m);
		}
		bool changed;
		{
			QMutexLocker locker(&coplay->mutex);
			changed = players != coplay->players || coplay->mix_mode != mix_mode;
			coplay->players = players;
			coplay->mix_mode = mix_mode;
		}
		if(changed)
		{
			QMetaObject::invokeMethod(this, [this, players] { CoPlaySyncPlayers(players); }, Qt::QueuedConnection);
			emit CoPlayChanged();
		}
	};
	callbacks.on_state = [this, rebuild_players](const coplay::SessionState &s) {
		// Remote desktop: given or taken back by the host
		if(coplay->desktop_allowed.exchange(s.desktop) != s.desktop)
		{
			QMetaObject::invokeMethod(this, [this]() {
				if(!coplay)
					return;
				if(coplay->desktop_allowed)
				{
#ifdef Q_OS_MACOS
					const QString menu_key = QStringLiteral("⌘O");
#else
					const QString menu_key = QStringLiteral("Ctrl+O");
#endif
					emit CoPlayNotice(tr("The host lets you control their computer: Control the computer, in the stream menu (%1).").arg(menu_key));
					emit CoPlayChanged();
				}
				else
				{
					if(coplay->desktop_on)
						coplaySetDesktopOn(false);
					else
						emit CoPlayChanged();
					emit CoPlayNotice(tr("The host took back the control of their computer."));
				}
			}, Qt::QueuedConnection);
		}
		// The room's music: the host's own flags (slot 0)
		for(const auto &p : s.participants)
		{
			if(p.slot != 0)
				continue;
			const bool music = (p.media & coplay::kMediaMusic) != 0;
			const bool in_streams = (p.media & coplay::kMediaMusicInStreams) != 0;
			if(coplay->host_music.exchange(music) != music || coplay->host_music_in_streams.exchange(in_streams) != in_streams)
				QMetaObject::invokeMethod(this, [this]() { CoPlaySyncMusic(); }, Qt::QueuedConnection);
			break;
		}
		// Sound format, once the host knows it
		if(ValidAudioHeader(s.audio) && !(s.audio == coplay->applied_audio))
		{
			ChiakiAudioHeader header;
			chiaki_audio_header_set(&header, s.audio.channels, s.audio.bits, s.audio.rate, s.audio.frame_size);
			header.unknown = s.audio.unknown;
			coplay->applied_audio = s.audio;
			coplay->opus_sink.header_cb(&header, coplay->opus_sink.user);
		}

		// Controller feedback: replay what changed as the events a console would have sent.
		// The intensities go first, they decide whether rumble and triggers are applied at all.
		const coplay::Feedback &f = s.feedback;
		coplay::Feedback &a = coplay->applied_feedback;
		ChiakiEvent event;
		if(f.haptic_intensity_seq != a.haptic_intensity_seq && f.haptic_intensity <= 3)
		{
			memset(&event, 0, sizeof(event));
			event.type = CHIAKI_EVENT_HAPTIC_INTENSITY;
			event.intensity = static_cast<ChiakiDualSenseEffectIntensity>(f.haptic_intensity);
			Event(&event);
		}
		if(f.trigger_intensity_seq != a.trigger_intensity_seq && f.trigger_intensity <= 3)
		{
			memset(&event, 0, sizeof(event));
			event.type = CHIAKI_EVENT_TRIGGER_INTENSITY;
			event.intensity = static_cast<ChiakiDualSenseEffectIntensity>(f.trigger_intensity);
			Event(&event);
		}
		if(f.led_seq != a.led_seq)
		{
			memset(&event, 0, sizeof(event));
			event.type = CHIAKI_EVENT_LED_COLOR;
			memcpy(event.led_state, f.led.data(), sizeof(event.led_state));
			Event(&event);
		}
		if(f.player_index_seq != a.player_index_seq)
		{
			memset(&event, 0, sizeof(event));
			event.type = CHIAKI_EVENT_PLAYER_INDEX;
			event.player_index = f.player_index;
			Event(&event);
		}
		// Not for resets that happened before we joined
		if(coplay->applied_any && f.motion_reset_seq != a.motion_reset_seq)
		{
			memset(&event, 0, sizeof(event));
			event.type = CHIAKI_EVENT_MOTION_RESET;
			Event(&event);
		}
		if(f.trigger_seq != a.trigger_seq)
		{
			memset(&event, 0, sizeof(event));
			event.type = CHIAKI_EVENT_TRIGGER_EFFECTS;
			event.trigger_effects.type_left = f.trigger_type_left;
			event.trigger_effects.type_right = f.trigger_type_right;
			memcpy(event.trigger_effects.left, f.trigger_left.data(), sizeof(event.trigger_effects.left));
			memcpy(event.trigger_effects.right, f.trigger_right.data(), sizeof(event.trigger_effects.right));
			Event(&event);
		}
		if(f.rumble_seq != a.rumble_seq)
		{
			memset(&event, 0, sizeof(event));
			event.type = CHIAKI_EVENT_RUMBLE;
			event.rumble.left = f.rumble_left;
			event.rumble.right = f.rumble_right;
			Event(&event);
		}
		a = f;
		coplay->applied_any = true;

		// The host's console sleeps, or woke
		if(coplay->console_asleep.exchange(s.stream.console_asleep) != s.stream.console_asleep)
			QMetaObject::invokeMethod(this, [this] { emit CoPlayChanged(); }, Qt::QueuedConnection);
		// Or shares no game at all
		if(coplay->talk_only.exchange(s.stream.TalkOnly()) != s.stream.TalkOnly())
			QMetaObject::invokeMethod(this, [this] { emit CoPlayChanged(); }, Qt::QueuedConnection);
		// Its game computer switches between Game Mode and Desktop Mode, or the host lets guests switch it
		{
			const int gc_s = s.stream.gc_switching, gc_m = s.stream.gc_mode_for_guests;
			const bool switching_changed = coplay->room_gc_switching.exchange(gc_s) != gc_s;
			const bool mode_changed = coplay->room_gc_mode.exchange(gc_m) != gc_m;
			if(switching_changed || mode_changed)
				QMetaObject::invokeMethod(this, [this, gc_s, gc_m] { GcRoomModes(gc_s, gc_m); }, Qt::QueuedConnection);
		}

		coplay->participants = s.participants;
		// Who plays: the clock counts down from now
		bool turn_came = false;
		bool control_changed = false;
		{
			QMutexLocker locker(&coplay->mutex);
			const bool was_holder = coplay->has_control && coplay->control.holder == s.your_slot;
			const bool holder = s.has_control && s.control.holder == s.your_slot;
			turn_came = holder && !was_holder && coplay->has_control;
			control_changed = coplay->has_control != s.has_control || coplay->control != s.control;
			coplay->control = s.control;
			coplay->has_control = s.has_control;
			coplay->control_at_ms = QDateTime::currentMSecsSinceEpoch();
		}
		if(turn_came)
		{
			const bool turns = s.control.policy == coplay::TurnPolicy::Turns;
			QMetaObject::invokeMethod(this, [this, turns] {
				emit CoPlayNotice(turns ? tr("Your turn: the controller is yours now.") : tr("You have the controller now."));
			}, Qt::QueuedConnection);
		}
		// Only when who plays changed: a new state comes with every change of the console's feedback
		// too (rumble, lights, triggers: many a second in some games), and CoPlayChanged makes the QML
		// read all of the session's co-play properties again and rebuild the players on the picture.
		// With vertical sync each of those redraws held the GUI thread for a refresh, so the stream's
		// pictures piled up and were thrown away (a freeze once a second with the test host). The
		// players are rebuilt and announced by rebuild_players() when they changed.
		QMetaObject::invokeMethod(this, [this, control_changed] {
			if(control_changed)
				emit CoPlayChanged();
			CoPlayArmTurnNotice();
		}, Qt::QueuedConnection);
		// Who runs the host's viewer queue (from 1.4.2 hosts): us, or no longer
		coplay->queue_manager = s.queue_manager;
		const bool managing = s.queue_manager != 0 && s.queue_manager == s.your_slot;
		if(coplay->queue_managing.exchange(managing) != managing)
		{
			QString host;
			for(const coplay::Participant &p : s.participants)
			{
				if(p.flags & coplay::kParticipantHost)
					host = QString::fromStdString(p.name);
			}
			QMetaObject::invokeMethod(this, [this, managing, host] {
				if(!coplay)
					return;
				coplay->queue_host_name = host;
				CoPlayQueueManagingChanged(managing);
			}, Qt::QueuedConnection);
		}
		rebuild_players(s.your_slot, static_cast<int>(s.mix_mode));
	};
	// How the host's viewer queue is, while we run it
	callbacks.on_queue_now = [this](const coplay::QueueNow &q) {
		QMetaObject::invokeMethod(this, [this, q] {
			if(!coplay || !coplay->queue_managing.load())
				return;
			coplay->queue_now = q;
			coplay->queue_now_at = QDateTime::currentMSecsSinceEpoch();
			emit CoPlayQueueChanged();
		}, Qt::QueuedConnection);
	};
	callbacks.on_queue_state = [this](const coplay::BlobRef &ref) {
		const coplay::BlobData data = coplay->client ? coplay->client->Avatar(ref.hash) : coplay::BlobData();
		if(!data)
			return;
		const QVariantMap state = QJsonDocument::fromJson(QByteArray(reinterpret_cast<const char *>(data->data()),
			static_cast<qsizetype>(data->size()))).object().toVariantMap();
		QMetaObject::invokeMethod(this, [this, state] {
			if(!coplay || !coplay->queue_managing.load())
				return;
			coplay->queue_remote = state;
			emit CoPlayQueueChanged();
		}, Qt::QueuedConnection);
	};
	callbacks.on_skin = [this, rebuild_players](const coplay::BlobRef &) {
		// A controller skin arrived: the list draws it now
		int mode;
		{
			QMutexLocker locker(&coplay->mutex);
			mode = coplay->mix_mode;
		}
		rebuild_players(coplay->client->Welcome().slot, mode);
	};
	callbacks.on_avatar = [this, rebuild_players](const coplay::BlobRef &) {
		// A picture arrived: the list can show it now
		int mode;
		{
			QMutexLocker locker(&coplay->mutex);
			mode = coplay->mix_mode;
		}
		rebuild_players(coplay->client->Welcome().slot, mode);
	};
	callbacks.on_inputs = [this](const coplay::InputsSnapshot &inputs) {
		QMutexLocker locker(&coplay->mutex);
		coplay->guest_inputs = inputs;
		coplay->have_guest_inputs = true;
	};
	callbacks.on_voice = [this](uint8_t slot, const uint8_t *data, size_t size) {
		CoPlayOnVoice(slot, data, size);
	};
	callbacks.on_cam_frame = [this](uint8_t slot, const std::vector<uint8_t> &jpeg) {
		CoPlayOnCamFrame(slot, QByteArray(reinterpret_cast<const char *>(jpeg.data()), static_cast<int>(jpeg.size())));
	};
	callbacks.on_chat = [this](const coplay::ChatMessage &m) {
		QMetaObject::invokeMethod(this, [this, m] { CoPlayOnChat(m); }, Qt::QueuedConnection);
	};
	callbacks.on_chat_image = [this](const coplay::BlobRef &ref) {
		QMetaObject::invokeMethod(this, [this, ref] { CoPlayOnChatImage(ref); }, Qt::QueuedConnection);
	};
	callbacks.on_chat_marks = [this]() {
		QMetaObject::invokeMethod(this, [this] { CoPlayOnChatMarks(); }, Qt::QueuedConnection);
	};
	callbacks.on_emote = [this](const coplay::Emote &e) {
		QMetaObject::invokeMethod(this, [this, e] { CoPlayOnEmote(e); }, Qt::QueuedConnection);
	};
	callbacks.on_clip = [this](const coplay::ClipNews &news) { ClipToldBy(news); };
	callbacks.on_new_invite = [this](const coplay::Invite &invite) {
		// Before a loss that comes after it: that is queued for the same thread
		QMetaObject::invokeMethod(this, [this, invite] { CoPlayTakeNewInvite(invite); }, Qt::QueuedConnection);
	};
	callbacks.on_disconnected = [this](coplay::DisconnectReason reason) {
		// On the receiving thread, which ends as soon as this returns
		bool lost = reason == coplay::DisconnectReason::Timeout || reason == coplay::DisconnectReason::HostReconnecting;
		if(lost && coplay->auto_rejoin)
		{
			// The session stays and joins again. Not from here: that replaces the client
			// this thread belongs to.
			QMetaObject::invokeMethod(this, [this, reason] { CoPlayBeginRejoin(reason); }, Qt::QueuedConnection);
			return;
		}
		CoPlayGuestLost(reason);
	};
	// Kept: a connection that replaces this one is started with the same
	CoPlayPictureGuest(callbacks);
	coplay->client_callbacks = callbacks;
	coplay->client->SetTwitch(coplay_room_twitch.toStdString());
	coplay->client->Start(callbacks);

	ChiakiEvent event;
	memset(&event, 0, sizeof(event));
	event.type = CHIAKI_EVENT_CONNECTED;
	Event(&event);
	CoPlayStartMedia();
}

void StreamSession::CoPlayStopGuest(bool sleep_console)
{
	if(!IsCoPlayGuest())
		return;
	CoPlayCancelRejoin();
	// Waits for the receiving thread; nothing from the host is processed after this.
	// The console only goes to sleep with it if the host lets guests decide that.
	coplay->client->Stop(sleep_console && coplay->may_sleep);
	CoPlayGuestQuit();
}

bool StreamSession::CoPlayGuestMaySleep() const
{
	return IsCoPlayGuest() && coplay->may_sleep;
}

void StreamSession::CoPlayGuestLost(coplay::DisconnectReason reason)
{
	switch(reason)
	{
		// Not a passing note: a card that stays, with Join again, as on the page for web browsers
		case coplay::DisconnectReason::HostEnded:
			emit CoPlayEnded(false);
			break;
		case coplay::DisconnectReason::Kicked:
			emit CoPlayEnded(true);
			break;
		case coplay::DisconnectReason::Timeout:
			emit CoPlayNotice(tr("The connection to the host was lost."));
			break;
		case coplay::DisconnectReason::HostReconnecting:
			emit CoPlayNotice(tr("The host lost the connection to its console."));
			break;
		// From a streamer's viewer queue: the turn is over, nothing went wrong
		case coplay::DisconnectReason::TurnOver:
			emit CoPlayNotice(tr("Your turn is over. Thanks for playing!"));
			emit CoPlayTurnOver();
			break;
	}
	CoPlayGuestQuit();
}

void StreamSession::CoPlayGuestQuit()
{
	if(coplay->guest_quit_sent.exchange(true))
		return;
	ChiakiEvent event;
	memset(&event, 0, sizeof(event));
	event.type = CHIAKI_EVENT_QUIT;
	event.quit.reason = CHIAKI_QUIT_REASON_STOPPED;
	Event(&event);
}

// ------------------------------------------------------------------ guest: joining again

bool StreamSession::IsCoPlayReconnecting() const
{
	return coplay && coplay->rejoin;
}

QString StreamSession::CoPlayReconnectStatus() const
{
	return coplay && coplay->rejoin ? coplay->rejoin_status : QString();
}

void StreamSession::CoPlayTakeNewInvite(const coplay::Invite &invite)
{
	if(!coplay || !coplay->client_config || invite.secret == coplay->client_config->invite.secret)
		return;
	CHIAKI_LOGI(GetChiakiLog(), "Play Together: the host made a new invite and handed it to us; joining again uses it");
	auto text = [](const coplay::Invite &i) { return QString::fromStdString(coplay::WithNewScheme(coplay::EncodeInvite(i))); };
	const QString before = text(coplay->client_config->invite);
	auto config = std::make_shared<coplay::ClientConfig>(*coplay->client_config);
	config->invite.secret = invite.secret;
	coplay->client_config = config;
	emit CoPlayInviteReplaced(before, text(config->invite));
}

void StreamSession::CoPlayBeginRejoin(coplay::DisconnectReason reason)
{
	// On the session's thread, asked for by the receiving thread of the connection that broke
	if(!IsCoPlayGuest() || coplay->guest_quit_sent || coplay->rejoin)
		return;
	bool host_reconnecting = reason == coplay::DisconnectReason::HostReconnecting;
	CHIAKI_LOGW(GetChiakiLog(), "Play Together: %s, joining again",
		host_reconnecting ? "the host is getting its console back" : "the connection to the host was lost");

	// Its receiving thread ends by itself after a loss. Once this has waited for it, nothing
	// from the host is processed until the new connection is started.
	coplay->client->Stop();

	// Nobody tells the controllers to stop any more, and whatever the host says about them
	// once we are back is news
	for(auto controller : controllers)
	{
		const uint8_t clear_effect[10] = { 0 };
		controller->SetTriggerEffects(0x05, clear_effect, 0x05, clear_effect);
		controller->SetRumble(0, 0);
	}
	coplay->applied_feedback = coplay::Feedback();
	coplay->applied_any = false;

	coplay::ClientConfig config = *coplay->client_config;
	config.want = coplay->client->Want();
	config.media = coplay->client->Media();
	config.controller = static_cast<coplay::ControllerKind>(coplay->own_controller.load());
	config.connect_timeout_ms = kRejoinAttemptMs;

	auto job = std::make_shared<CoPlayRejoin>();
	coplay->rejoin = job;
	coplay->rejoin_status = host_reconnecting
		? tr("The host lost its console — waiting for it to come back…")
		: tr("Connection to the host lost — reconnecting…");
	emit CoPlayReconnectingChanged();

	// Looking the host up and waiting for its answer block, so that is not for this thread.
	// The one doing it touches the session in a single place, see below.
	std::thread([this, job, config, host_reconnecting] {
		std::shared_ptr<coplay::Client> joined;
		std::string error;
		uint64_t started_ms = coplay::NowMs();
		std::unique_lock<std::mutex> lock(job->mutex);
		if(host_reconnecting)
			job->changed.wait_for(lock, std::chrono::milliseconds(kRejoinHostBackDelayMs), [&job] { return job->cancelled; });
		while(!job->cancelled)
		{
			auto attempt_started = std::chrono::steady_clock::now();
			auto client = std::make_shared<coplay::Client>(config);
			job->attempt = client; // for CancelConnect()
			lock.unlock();
			bool ok = client->Connect(&error);
			lock.lock();
			job->attempt.reset();
			if(job->cancelled)
				break; // should it have got through all the same, it says goodbye as it goes
			if(ok)
			{
				joined = client;
				break;
			}
			if(coplay::NowMs() - started_ms >= kRejoinTimeoutMs)
				break;
			// An error that came at once (no network, for one) must not make this a busy loop
			job->changed.wait_until(lock, attempt_started + std::chrono::milliseconds(kRejoinAttemptMs),
				[&job] { return job->cancelled; });
		}
		// Whoever ends the session cancels first, and needs this lock for it: if it is not
		// cancelled, the session is still there to be told
		if(!job->cancelled)
		{
			QString message = QString::fromStdString(error);
			QMetaObject::invokeMethod(this, [this, job, joined, message] {
				CoPlayRejoinFinished(job, joined, message);
			}, Qt::QueuedConnection);
		}
		job->finished = true;
		job->changed.notify_all();
	}).detach();
}

void StreamSession::CoPlayRejoinFinished(const std::shared_ptr<CoPlayRejoin> &job,
		const std::shared_ptr<coplay::Client> &client, const QString &error)
{
	if(!coplay || coplay->rejoin != job)
	{
		// Cancelled while this was on its way
		if(client)
			client->Stop();
		return;
	}
	coplay->rejoin.reset();
	coplay->rejoin_status.clear();
	emit CoPlayReconnectingChanged();

	if(!client)
	{
		CHIAKI_LOGE(GetChiakiLog(), "Play Together: could not join again: %s", qPrintable(error));
		emit CoPlayNotice(tr("The connection to the host was lost."));
		CoPlayGuestQuit();
		return;
	}
	if(client->Welcome().stream.codec != coplay->client->Welcome().stream.codec)
	{
		// The host shares something else now (another source, the room stayed): the decoder follows the
		// new parameter sets as they come (CoPlayGuestCodecFor), HDR if the new one is
		const coplay::StreamInfo &s = client->Welcome().stream;
		CHIAKI_LOGI(GetChiakiLog(), "Play Together: the host came back with another video codec, the decoder follows");
		coplay_original_codec = s.ps5 ? static_cast<int>(s.codec) : CHIAKI_CODEC_H264;
	}

	// What was switched while we were away went to the old connection
	client->SetWant(coplay->client->Want());
	client->SetPicture(coplay->client->PictureWanted());
	client->SetMedia(coplay->client->Media());
	client->SetController(static_cast<coplay::ControllerKind>(coplay->own_controller.load()));
	{
		QMutexLocker locker(&coplay->client_mutex);
		coplay->client = client;
	}
	{
		QMutexLocker locker(&coplay->mutex);
		coplay->have_guest_inputs = false;
	}
	CHIAKI_LOGI(GetChiakiLog(), "Play Together: joined again at %s as player %u",
		client->HostAddress().c_str(), static_cast<unsigned>(client->Welcome().slot));
	// The picture comes back by itself: a new connection starts with a key frame
	client->SetTwitch(coplay_room_twitch.toStdString());
	client->Start(coplay->client_callbacks);
	emit CoPlayChanged();
}

void StreamSession::CoPlayCancelRejoin()
{
	if(!coplay || !coplay->rejoin)
		return;
	std::shared_ptr<CoPlayRejoin> job = coplay->rejoin;
	coplay->rejoin.reset();
	coplay->rejoin_status.clear();
	{
		std::unique_lock<std::mutex> lock(job->mutex);
		job->cancelled = true;
		if(job->attempt)
			job->attempt->CancelConnect();
		job->changed.notify_all();
		// It notices within a few milliseconds, unless it is stuck looking up the host's
		// name: then it is left behind and ends by itself, without touching the session
		job->changed.wait_for(lock, std::chrono::milliseconds(kRejoinCancelWaitMs), [&job] { return job->finished; });
	}
	emit CoPlayReconnectingChanged();
}

// ------------------------------------------------------------------ overlay

void StreamSession::SetCoPlayControllerOff(bool off)
{
	if(off == controller_off)
		return;
	controller_off = off;
	if(off)
	{
		// Let go of everything held right now, so nothing stays pressed in the game
		ChiakiControllerState idle;
		chiaki_controller_state_set_idle(&idle);
		SendControllerState(&idle);
	}
	CoPlayUpdateControllerKind();
	emit CoPlayChanged();
}

void StreamSession::CoPlayUpdateControllerKind()
{
	if(!coplay)
		return;
	coplay::ControllerKind kind = coplay::ControllerKind::None;
#if CHIAKI_GUI_ENABLE_SDL_GAMECONTROLLER
	for(auto controller : controllers)
	{
		coplay::ControllerKind k = coplay::ControllerKindFromWire(static_cast<uint8_t>(controller->CoPlayKind()));
		// With several controllers connected a DualSense wins: it is the one with all the features
		if(kind == coplay::ControllerKind::None || k == coplay::ControllerKind::DualSense)
			kind = k;
	}
#endif
	// Playing with the keyboard counts as having a controller, as in the browser
	if(kind == coplay::ControllerKind::None && keyboard_active)
		kind = coplay::ControllerKind::Other;
	// Controller shape (Settings → Controller skins): the others draw it as the one chosen there
	if(kind != coplay::ControllerKind::None && coplay->own_shape != 0)
		kind = coplay::ControllerKindFromWire(static_cast<uint8_t>(coplay->own_shape));
	// The charge of the controller that is running out first; on a cable if all are
	int battery = 255;
#if CHIAKI_GUI_ENABLE_SDL_GAMECONTROLLER
	for(auto controller : controllers)
	{
		int level = controller->GetBattery();
		if(level == 255)
			continue;
		if(battery == 255 || (level <= 100 && (battery > 100 || level < battery)))
			battery = level;
	}
#endif
	// Disconnected in the stream menu: no controller, as far as the others see
	if(controller_off)
	{
		kind = coplay::ControllerKind::None;
		battery = 255;
	}
	bool kind_changed = coplay->own_controller.exchange(static_cast<int>(kind)) != static_cast<int>(kind);
	bool battery_changed = coplay->own_battery.exchange(battery) != battery;
	if(!kind_changed && !battery_changed)
		return;
	if(coplay->host)
	{
		coplay->host->SetController(kind);
		coplay->host->SetBattery(static_cast<uint8_t>(battery));
		CoPlayUpdatePlayers();
	}
	if(coplay->client)
	{
		coplay->client->SetController(kind);
		coplay->client->SetBattery(static_cast<uint8_t>(battery));
	}
	if(!coplay->host && !coplay->client)
		emit CoPlayChanged(); // playing alone: the display on the game picture shows it too
}

QByteArray StreamSession::CoPlayAvatarData(const QString &id)
{
	coplay::BlobHash hash;
	if(!coplay || !AvatarHash(id, hash))
		return QByteArray();
	// Not the picture of somebody who asked to be left out of streams, unless another player has it too
	bool left_out = false;
	bool shown = false;
	for(const QVariant &v : GetCoPlayPlayers())
	{
		const QVariantMap p = v.toMap();
		if(p.value(QStringLiteral("avatar")).toString() == id)
			(streampeople::LeftOut(p) ? left_out : shown) = true;
	}
	if(left_out && !shown)
		return QByteArray();
	coplay::BlobData data;
	if(coplay->host)
		data = coplay->host->Avatar(hash);
	else if(coplay->client)
		data = coplay->client->Avatar(hash);
	if(data)
		return QByteArray(reinterpret_cast<const char *>(data->data()), static_cast<int>(data->size()));
	if(coplay->own_avatar_ref.Valid() && hash == coplay->own_avatar_ref.hash)
		return QByteArray(reinterpret_cast<const char *>(coplay->own_avatar.data()), static_cast<int>(coplay->own_avatar.size()));
	return QByteArray();
}

QJsonObject StreamSession::OverlayState()
{
	QJsonObject state;
	if(!coplay || !connected)
	{
		state["active"] = false;
		return state;
	}
	state["active"] = true;

	QVariantList players;
	int mix_mode;
	coplay::PadState local;
	coplay::InputsSnapshot inputs;
	bool have_inputs = false;
	{
		QMutexLocker locker(&coplay->mutex);
		players = coplay->players;
		mix_mode = coplay->mix_mode;
		local = coplay->local_pad;
		if(coplay->client)
		{
			inputs = coplay->guest_inputs;
			have_inputs = coplay->have_guest_inputs;
		}
	}
	if(IsCoPlayHosting())
	{
		inputs = coplay->host->Inputs();
		have_inputs = true;
	}

	if(players.isEmpty())
	{
		// Playing alone: the overlay still shows our own controller
		QVariantMap me;
		me["slot"] = 0;
		me["name"] = coplay->own_name;
		me["host"] = false;
		me["you"] = true;
		me["canControl"] = true;
		me["inControl"] = true;
		me["controller"] = coplay->own_controller.load();
		me["battery"] = coplay->own_battery.load();
		me["avatar"] = AvatarId(coplay->own_avatar_ref);
		players.append(me);
		mix_mode = 0;
	}

	QJsonArray list;
	for(const QVariant &entry : std::as_const(players))
	{
		// Whoever asked to be left out of streams as the app's own stream shows them
		const QVariantMap p = streampeople::Shown(entry.toMap());
		const bool left_out = streampeople::LeftOut(p);
		QJsonObject o;
		int slot = p.value("slot").toInt();
		o["slot"] = slot;
		o["name"] = p.value("name").toString();
		o["host"] = p.value("host").toBool();
		o["you"] = p.value("you").toBool();
		o["canControl"] = p.value("canControl").toBool();
		o["inControl"] = p.value("inControl").toBool();
		o["controller"] = p.value("controller").toInt();
		o["battery"] = p.value("battery", 255).toInt();
		o["avatar"] = p.value("avatar").toString();
		// How their controller looks: the overlay draws their skin from /skin/<id> (overlayserver.cpp)
		o["look"] = p.value("look").toString();
		o["lookColour"] = p.value("lookColour").toString();
		o["lookColourDs4"] = p.value("lookColourDs4").toString();
		o["lookColourXb"] = p.value("lookColourXb").toString();
		o["skin"] = p.value("skin").toString();
		// The entrance they arrive in (overlay.js plays it in the stream as the app does), "" for Pop in
		o["entrance"] = p.value("entrance").toString();
		o["voice"] = p.value("voice").toBool();
		o["muted"] = p.value("muted").toBool() || p.value("silenced").toBool();
		o["camera"] = p.value("camera").toBool();
		bool you = p.value("you").toBool();
		o["talking"] = you ? coplay->voice->OwnSpeaking() : !left_out && coplay->voice->Level(slot) > 12;
		{
			QMutexLocker cam_locker(&coplay->cam_mutex);
			o["cam"] = left_out ? 0 : static_cast<qint64>(coplay->cam_serial.value(slot, 0));
		}
		QJsonObject pad = PadJson(coplay::PadState());
		if(p.value("you").toBool())
			pad = PadJson(local); // our own without the detour over the host
		else if(have_inputs)
		{
			for(const coplay::PlayerInput &input : inputs.players)
			{
				if(input.slot == slot)
				{
					pad = PadJson(input);
					break;
				}
			}
		}
		o["pad"] = pad;
		list.append(o);
	}
	state["mixMode"] = mix_mode;
	state["players"] = list;
	state["combined"] = have_inputs ? PadJson(inputs.combined) : PadJson(local);
	// What the console gets is drawn as its own controller ("ds", "ds4"); a computer's game: the host's
	{
		const int source = IsCoPlayGuest() ? GetCoPlayHostSource() : (IsPcSource() ? 1 : 0);
		state["console_shape"] = source != 0 ? QString() : IsPS5() ? QStringLiteral("ds") : QStringLiteral("ds4");
	}
	return state;
}

// ------------------------------------------------------------------ voice and webcams

#ifdef Q_OS_MACOS
static void CoPlayMicPermissionCb(Authorization authorization, void *user)
{
	// Arrives on whatever thread the system likes, and as late as the user answers the
	// system's question: the session may be gone by then, hence the guarded pointer,
	// which is only looked at on the session's own thread
	auto guard = static_cast<QPointer<StreamSession> *>(user);
	bool granted = authorization == AUTHORIZED;
	QMetaObject::invokeMethod(qApp, [guard, granted] {
		if(*guard)
			(*guard)->CoPlayMicPermissionResult(granted);
		delete guard;
	}, Qt::QueuedConnection);
}
#endif

int StreamSession::CoPlayOwnSlot() const
{
	return IsCoPlayGuest() ? coplay->client->Welcome().slot : 0;
}

void StreamSession::CoPlayStartMedia()
{
	if(!coplay || coplay->media_started || !IsCoPlayActive())
		return;
	coplay->media_started = true;

	// The game night (gamenight.h): what everybody presses every 50 ms, a half second at a time
	coplay->night_timer = new QTimer(this);
	coplay->night_timer->setInterval(50);
	connect(coplay->night_timer, &QTimer::timeout, this, [this]() { CoPlayNightTick(); });
	coplay->night_timer->start();
	// A guest needs everybody's buttons for it (as the room panel's controllers do)
	if(IsCoPlayGuest())
		coplaySetWantInputs(coplay->hud_wants_inputs);

	coplay->voice->SetSendCallback([this](const uint8_t *data, size_t size) {
		// On the microphone's thread; both ends outlive the microphone (see CoPlayStopThreads)
		std::shared_ptr<coplay::Client> client;
		{
			QMutexLocker locker(&coplay->client_mutex);
			client = coplay->client;
		}
		if(client)
			client->SendVoice(data, size);
		else if(coplay->host && coplay->hosting)
			coplay->host->PushVoice(data, size);
	});

	coplay->camera = new CoPlayCamera(this);
	connect(coplay->camera, &CoPlayCamera::Frame, this, [this](const QByteArray &jpeg, const QImage &image) {
		if(!coplay || !coplay->camera_on)
			return;
		const uint8_t *data = reinterpret_cast<const uint8_t *>(jpeg.constData());
		if(coplay->client)
			coplay->client->SendCamFrame(data, static_cast<size_t>(jpeg.size()));
		else if(coplay->host && coplay->hosting)
			coplay->host->PushCamFrame(data, static_cast<size_t>(jpeg.size()));
		// And into our own tile, without decoding what we just encoded
		int slot = CoPlayOwnSlot();
		{
			QMutexLocker locker(&coplay->cam_mutex);
			coplay->cam_jpeg[slot] = jpeg;
			coplay->cam_serial[slot]++;
		}
		ClipCam(slot, jpeg);
		CoPlayCamProvider::Set(slot, image);
		coplay->cam_serial_total++;
		emit CoPlayCamChanged();
	});
	connect(coplay->camera, &CoPlayCamera::Failed, this, [this](const QString &message) {
		if(!coplay)
			return;
		coplay->camera_on = false;
		CoPlayUpdateMedia();
		emit CoPlayNotice(tr("Webcam: %1").arg(message));
	});

	coplay->media_timer = new QTimer(this);
	coplay->media_timer->setInterval(100);
	connect(coplay->media_timer, &QTimer::timeout, this, &StreamSession::CoPlayMediaTick);
	coplay->media_timer->start();

	// For trying things out without a camera (and without its permission prompt)
	if(qEnvironmentVariableIsSet("COPLAY_TEST_CAMERA"))
	{
		coplay->camera_device = CoPlayCamera::TestDevice();
		coplay->camera_on_start = true;
	}

	if(coplay->voice_wanted)
		SetCoPlayVoiceOn(true);
	if(coplay->camera_on_start)
		SetCoPlayCameraOn(true);
	CoPlayUpdateMedia();
}

bool StreamSession::GetCoPlayVoiceOn() const
{
	return coplay && coplay->voice_on;
}

void StreamSession::SetCoPlayVoiceOn(bool on)
{
	if(!coplay || !coplay->media_started || coplay->voice_on == on)
		return;
	if(!on)
	{
		coplay->voice_on = false;
		coplay->mic_opening = false;
		coplay->mic_after_sound = false;
		coplay->voice->CloseMicrophone();
		coplay->voice->CloseSpeakers();
		for(int slot = 0; slot < VoiceChat::kMaxPlayers; slot++)
			coplay->voice->ForgetPlayer(slot);
		if(coplay->client)
			coplay->client->SetWant(static_cast<uint8_t>(coplay->client->Want() & ~coplay::kWantVoice));
		CoPlayUpdateMedia();
		return;
	}

	// Opens on the sound device thread; only a failure comes back here
	coplay->voice->OpenSpeakers(coplay->speaker_device, this, [this](bool ok, const QString &error) {
		if(ok || !coplay || !coplay->voice_on)
			return;
		CHIAKI_LOGE(GetChiakiLog(), "Voice chat: cannot open the speakers: %s", qPrintable(error));
		emit CoPlayNotice(tr("Voice chat: the audio output could not be opened (%1).").arg(error));
		SetCoPlayVoiceOn(false);
	});
	coplay->voice->SetDeafened(coplay->deafened);
	coplay->voice->SetMuted(coplay->mic_muted);
	coplay->voice_on = true;
	if(coplay->client)
		coplay->client->SetWant(static_cast<uint8_t>(coplay->client->Want() | coplay::kWantVoice));
	CoPlayUpdateMedia();

	// Listening works from here on; talking needs the microphone, and on macOS the user's consent
	if(qEnvironmentVariableIsSet("COPLAY_TEST_VOICE"))
	{
		CoPlayMicPermissionResult(true);
		return;
	}
#ifdef Q_OS_MACOS
	if(!coplay->mic_permission_pending)
	{
		coplay->mic_permission_pending = true;
		macMicPermission(CoPlayMicPermissionCb, new QPointer<StreamSession>(this));
	}
#else
	CoPlayMicPermissionResult(true);
#endif
}

void StreamSession::CoPlayMicPermissionResult(bool granted)
{
	if(!coplay)
		return;
	coplay->mic_permission_pending = false;
	if(!coplay->voice_on)
		return;
	if(!granted)
	{
		emit CoPlayNotice(tr("Voice chat: this app is not allowed to use the microphone, so you can listen but not talk. You can change that in the system's privacy settings."));
		CoPlayUpdateMedia();
		return;
	}
	CoPlayOpenMicrophone();
}

void StreamSession::CoPlayOpenMicrophone()
{
	// Windows opens sound devices one after the other: while the microphone waits for a
	// permission prompt (Norton's, for one), so does every other device. So the game sound
	// opens first, and plays meanwhile. At the start of a session its open may not have been
	// asked for yet: it gets a moment, a session without game sound ("Just talk", a computer
	// as the game) waits only that long.
	if(audio_out)
	{
		CoPlayStartMicrophone();
		return;
	}
	coplay->mic_after_sound = true;
	CHIAKI_LOGI(GetChiakiLog(), "Voice chat: the microphone opens after the game sound");
	if(audio_out_opening)
		return; // CoPlaySoundSettled()
	QTimer::singleShot(2000, this, [this]() {
		if(!coplay || !coplay->mic_after_sound || audio_out_opening)
			return; // opens after the game sound, or is no longer wanted
		CoPlaySoundSettled();
	});
}

void StreamSession::CoPlaySoundSettled()
{
	if(!coplay || !coplay->mic_after_sound)
		return;
	coplay->mic_after_sound = false;
	if(coplay->voice_on)
		CoPlayStartMicrophone();
}

void StreamSession::CoPlayStartMicrophone()
{
	QString error;
	QString device = qEnvironmentVariableIsSet("COPLAY_TEST_VOICE") ? QStringLiteral("test") : coplay->mic_device;
	const uint64_t request = ++coplay->mic_request;
	auto failed = [this](const QString &error) {
		CHIAKI_LOGE(GetChiakiLog(), "Voice chat: cannot open the microphone: %s", qPrintable(error));
		emit CoPlayNotice(tr("Voice chat: the microphone could not be opened (%1). You can listen but not talk.").arg(error));
	};
	// Opens on the sound device thread: it can wait for a permission prompt (Windows' or a
	// security program's), and the session goes on meanwhile
	coplay->mic_opening = coplay->voice->OpenMicrophone(device, this, [this, request, failed](bool ok, const QString &error) {
		if(!coplay || coplay->mic_request != request)
			return;
		coplay->mic_opening = false;
		if(!ok)
			failed(error);
		CoPlayUpdateMedia();
	}, &error);
	if(!coplay->mic_opening)
	{
		failed(error);
		CoPlayUpdateMedia();
		return;
	}
	QTimer::singleShot(3000, this, [this, request]() {
		if(!coplay || coplay->mic_request != request || !coplay->mic_opening || !coplay->voice_on)
			return;
		CHIAKI_LOGW(GetChiakiLog(), "Voice chat: the microphone has not opened after 3 seconds");
		emit CoPlayNotice(tr("Voice chat: the microphone is not open yet. Your system or a security program may be asking whether this app may use it. You can listen meanwhile."));
	});
}

bool StreamSession::GetCoPlayMicMuted() const
{
	return coplay && coplay->mic_muted;
}

void StreamSession::SetCoPlayMicMuted(bool muted)
{
	if(!coplay || coplay->mic_muted == muted)
		return;
	coplay->mic_muted = muted;
	coplay->voice->SetMuted(muted);
	CoPlayUpdateMedia();
}

bool StreamSession::GetCoPlayDeafened() const
{
	return coplay && coplay->deafened;
}

void StreamSession::SetCoPlayDeafened(bool deafened)
{
	if(!coplay || coplay->deafened == deafened)
		return;
	coplay->deafened = deafened;
	coplay->voice->SetDeafened(deafened);
	emit CoPlayMediaChanged();
}

bool StreamSession::GetCoPlayCameraSupported() const
{
	return CoPlayCamera::Supported();
}

bool StreamSession::GetCoPlayCameraOn() const
{
	return coplay && coplay->camera_on;
}

void StreamSession::SetCoPlayCameraOn(bool on)
{
	if(!coplay || !coplay->media_started || !coplay->camera || coplay->camera_on == on)
		return;
	coplay->camera_on = on;
	if(on)
		coplay->camera->Start(coplay->camera_device, coplay->camera_quality); // reports back through Failed
	else
	{
		coplay->camera->Stop();
		int slot = CoPlayOwnSlot();
		{
			QMutexLocker locker(&coplay->cam_mutex);
			coplay->cam_jpeg.remove(slot);
			coplay->cam_serial.remove(slot);
		}
		CoPlayCamProvider::Clear(slot);
		coplay->cam_serial_total++;
		emit CoPlayCamChanged();
	}
	CoPlayUpdateMedia();
}

void StreamSession::CoPlayUpdateMedia()
{
	if(!coplay)
		return;
	uint8_t media = 0;
	if(coplay->voice_on && coplay->voice->MicrophoneOpen())
		media |= coplay::kMediaVoice;
	if(coplay->voice_on && coplay->mic_muted)
		media |= coplay::kMediaMuted;
	if(coplay->camera_on)
		media |= coplay::kMediaCamera;
	if(coplay->live)
		media |= coplay::kMediaLive;
	if(coplay->no_streams)
		media |= coplay::kMediaNoStreams;
	if(coplay->host && (coplay->music_source || coplay->music_files_on || coplay->dj_slot != 0))
	{
		media |= coplay::kMediaMusic;
		if(coplay->music_in_streams)
			media |= coplay::kMediaMusicInStreams;
	}
	if(coplay->client)
		coplay->client->SetMedia(media);
	else if(coplay->host)
	{
		coplay->host->SetLocalMedia(media);
		CoPlayUpdatePlayers();
	}
	emit CoPlayMediaChanged();
}

void StreamSession::coplaySetPlayerMuted(int slot, bool muted)
{
	if(!coplay || slot < 0 || slot >= VoiceChat::kMaxPlayers)
		return;
	coplay->voice->SetPlayerMuted(slot, muted);
	{
		QMutexLocker locker(&coplay->mutex);
		for(QVariant &entry : coplay->players)
		{
			QVariantMap m = entry.toMap();
			if(m.value("slot").toInt() == slot)
			{
				m["mutedHere"] = muted;
				entry = m;
			}
		}
	}
	emit CoPlayChanged();
}

void StreamSession::coplaySetSilenced(int slot, bool silenced)
{
	if(!coplay || !coplay->host || slot < 1 || slot > 255)
		return;
	coplay->host->SetGuestSilenced(static_cast<uint8_t>(slot), silenced);
}

void StreamSession::CoPlayOnVoice(int slot, const uint8_t *data, size_t size)
{
	// On a network thread
	if(coplay->voice_on)
		coplay->voice->PushVoice(slot, data, size);
}

void StreamSession::CoPlayOnCamFrame(int slot, const QByteArray &jpeg)
{
	// On a network thread
	if(!coplay->show_cams)
		return;
	ClipCam(slot, jpeg);
	coplay->cam_decoder->Push(slot, jpeg);
}

void StreamSession::CoPlaySyncPlayers(const QVariantList &players)
{
	// Whoever left or switched the webcam off must not stay on screen as a frozen picture,
	// and whoever takes over a place must not inherit the old voice
	if(!coplay)
		return;
	ClipPlayers(players);
	coplay->voice->SetOwnSlot(CoPlayOwnSlot());
	bool present[VoiceChat::kMaxPlayers] = {};
	bool camera[VoiceChat::kMaxPlayers] = {};
	uint32_t not_in_streams = 0;
	for(const QVariant &entry : players)
	{
		QVariantMap m = entry.toMap();
		int slot = m.value("slot").toInt();
		if(slot >= 0 && slot < 32 && streampeople::LeftOut(m))
			not_in_streams |= 1u << slot;
		if(slot < 0 || slot >= VoiceChat::kMaxPlayers)
			continue;
		present[slot] = true;
		camera[slot] = m.value("camera").toBool();
	}
	// Whoever asked to be left out of other people's streams is not heard in ours, nor read in its overlay
	coplay->voice->SetStreamExcluded(not_in_streams);
	CoPlayChatLeaveOut(not_in_streams);
	bool cams_changed = false;
	for(int slot = 0; slot < VoiceChat::kMaxPlayers; slot++)
	{
		if(!present[slot])
			coplay->voice->ForgetPlayer(slot);
		if(!camera[slot])
		{
			coplay->cam_decoder->Forget(slot);
			QMutexLocker locker(&coplay->cam_mutex);
			if(coplay->cam_jpeg.remove(slot))
			{
				coplay->cam_serial.remove(slot);
				CoPlayCamProvider::Clear(slot);
				ClipCam(slot, QByteArray());
				cams_changed = true;
			}
		}
	}
	if(cams_changed)
	{
		coplay->cam_serial_total++;
		emit CoPlayCamChanged();
	}
}

void StreamSession::CoPlayMediaTick()
{
	if(!coplay)
		return;
	// Every half minute: has a controller's charge changed?
	if(++coplay->battery_ticks >= 300)
	{
		coplay->battery_ticks = 0;
		CoPlayUpdateControllerKind();
	}
	QVariantMap talking;
	int own = CoPlayOwnSlot();
	if(coplay->voice_on)
	{
		for(int slot = 0; slot < VoiceChat::kMaxPlayers; slot++)
		{
			bool on = slot == own ? coplay->voice->OwnSpeaking() : coplay->voice->Level(slot) > 12;
			if(on)
				talking[QString::number(slot)] = true;
		}
	}
	// The room's music goes down while somebody else talks
	if(coplay->music_player->IsOpen())
	{
		bool others = false;
		for(auto it = talking.constBegin(); it != talking.constEnd() && !others; ++it)
			others = it.key().toInt() != own;
		coplay->music_player->SetDucked(coplay->music_duck && others);
	}
	if(talking != coplay->talking)
	{
		coplay->talking = talking;
		ClipTalking(talking);
		emit CoPlayTalkingChanged();
	}
}

QVariantMap StreamSession::GetCoPlayTalking() const
{
	return coplay ? coplay->talking : QVariantMap();
}

int StreamSession::GetCoPlayCamSerial() const
{
	return coplay ? coplay->cam_serial_total.load() : 0;
}

QByteArray StreamSession::CoPlayCamJpeg(int slot, quint64 *serial)
{
	if(!coplay || CoPlayLeftOut(slot))
		return QByteArray();
	QMutexLocker locker(&coplay->cam_mutex);
	if(serial)
		*serial = coplay->cam_serial.value(slot, 0);
	return coplay->cam_jpeg.value(slot);
}

void StreamSession::CoPlaySetOverlayAudio(bool enabled, bool include_own)
{
	if(coplay)
		coplay->voice->SetTap(enabled, include_own);
}

QByteArray StreamSession::CoPlayReadOverlayAudio()
{
	return coplay ? coplay->voice->ReadTap() : QByteArray();
}

void StreamSession::CoPlaySetLiveAudio(bool voices, bool own_mic)
{
	if(coplay)
		coplay->voice->SetStreamTap(voices, own_mic);
}

void StreamSession::CoPlaySetLive(bool live)
{
	if(!coplay || coplay->live == live)
		return;
	coplay->live = live;
	CoPlayUpdateMedia();
}

void StreamSession::CoPlaySetLeaveMeOut(bool leave_out)
{
	if(!coplay || coplay->no_streams == leave_out)
		return;
	coplay->no_streams = leave_out;
	CoPlayUpdateMedia();
}

QVariantMap StreamSession::coplayPadStates()
{
	QVariantMap out;
	QJsonObject state = OverlayState();
	if(!state.value("active").toBool())
		return out;
	const QJsonArray players = state.value("players").toArray();
	for(const QJsonValue &v : players)
	{
		QJsonObject p = v.toObject();
		out.insert(QString::number(p.value("slot").toInt()), p.value("pad").toObject().toVariantMap());
	}
	out.insert("combined", state.value("combined").toObject().toVariantMap());
	return out;
}

void StreamSession::coplayPressLook(const QVariantMap &states, const QVariantMap &places, bool on, int volume)
{
	if(!coplay)
		return;
	if(!coplay->press_sounds)
	{
		if(!on)
			return;
		coplay->press_sounds = std::make_unique<PressSounds>(GetChiakiLog());
		// Our live stream hears what we hear
		coplay->press_sounds->SetTap([](const int16_t *pcm, size_t frames) { live::Engine::Get().PushPresses(pcm, frames); });
	}
	QVariantList players;
	{
		QMutexLocker locker(&coplay->mutex);
		players = coplay->players;
	}
	std::vector<press::Seen> seen;
	int own_slot = -1;
	for(const QVariant &v : std::as_const(players))
	{
		const QVariantMap p = v.toMap();
		const QString slot = QString::number(p.value(QStringLiteral("slot")).toInt());
		if(p.value(QStringLiteral("you")).toBool())
			own_slot = slot.toInt();
		const QVariantMap pad = states.value(slot).toMap();
		if(pad.isEmpty())
			continue;
		press::Seen s;
		s.slot = slot.toInt();
		s.pad.buttons = static_cast<uint32_t>(pad.value(QStringLiteral("b")).toLongLong());
		s.pad.l2 = pad.value(QStringLiteral("l2")).toInt();
		s.pad.r2 = pad.value(QStringLiteral("r2")).toInt();
		// An Xbox controller sounds like one; the others as the PlayStation's (padshapes.js setOfKind)
		s.set = p.value(QStringLiteral("controller")).toInt() == 2 ? press::Xbox : press::PlayStation;
		s.place = std::clamp(places.value(slot).toDouble(), -1.0, 1.0);
		seen.push_back(s);
	}
	coplay->press_sounds->Look(seen, own_slot, on, volume, coplay->speaker_device);
}

void StreamSession::ClipPresses()
{
	coplay::ClipBuffer &pieces = ClipPieces();
	if(!pieces.On())
	{
		clip_presses.stop();
		return;
	}
	if(!coplay)
		return;
	coplay::PadState local;
	coplay::InputsSnapshot inputs;
	int own_slot = 0;
	{
		QMutexLocker locker(&coplay->mutex);
		local = coplay->local_pad;
		if(coplay->client && coplay->have_guest_inputs)
			inputs = coplay->guest_inputs;
	}
	if(IsCoPlayActive())
		own_slot = CoPlayOwnSlot();
	if(IsCoPlayHosting())
		inputs = coplay->host->Inputs();
	const uint64_t now = coplay::NowMs();
	if(own_slot >= 0)
		pieces.Pad(static_cast<uint8_t>(own_slot), local, now);
	for(const coplay::PlayerInput &input : inputs.players)
	{
		if(input.slot == own_slot)
			continue;
		coplay::PadState pad;
		pad.buttons = input.buttons;
		pad.l2 = input.l2;
		pad.r2 = input.r2;
		pad.left_x = input.left_x;
		pad.left_y = input.left_y;
		pad.right_x = input.right_x;
		pad.right_y = input.right_y;
		pieces.Pad(input.slot, pad, now);
	}
}

void StreamSession::CoPlayNightTick()
{
	if(!coplay || !coplay->voice || !game_night || !game_night->running())
		return;
	QVariantList players;
	coplay::PadState local;
	coplay::InputsSnapshot inputs;
	bool have_inputs = false;
	{
		QMutexLocker locker(&coplay->mutex);
		players = coplay->players;
		local = coplay->local_pad;
		if(coplay->client)
		{
			inputs = coplay->guest_inputs;
			have_inputs = coplay->have_guest_inputs;
		}
	}
	if(IsCoPlayHosting())
	{
		inputs = coplay->host->Inputs();
		have_inputs = true;
	}
	// Each button pressed once: what is down now that was not the last time
	const auto count = [this](int slot, uint32_t buttons) {
		const uint32_t down = buttons & ~coplay->night_buttons.value(slot, 0);
		if(down)
			coplay->night_presses[slot] += static_cast<uint32_t>(std::bitset<32>(down).count());
		coplay->night_buttons[slot] = buttons;
	};
	int own_slot = -1;
	for(const QVariant &v : std::as_const(players))
	{
		const QVariantMap p = v.toMap();
		if(p.value("you").toBool())
			own_slot = p.value("slot").toInt();
	}
	if(own_slot >= 0)
		count(own_slot, local.buttons);
	if(have_inputs)
	{
		for(const coplay::PlayerInput &input : inputs.players)
		{
			if(input.slot != own_slot)
				count(input.slot, input.buttons);
		}
	}
	if(++coplay->night_ticks < 10)
		return;
	coplay->night_ticks = 0;

	// A half second: everybody, how loud each was (as heard here), the buttons each pressed
	double voices[VoiceChat::kMaxPlayers] = {};
	double own = 0;
	coplay->voice->TakeLoudness(voices, &own);
	std::vector<GameNight::Seen> seen;
	for(const QVariant &v : std::as_const(players))
	{
		const QVariantMap p = v.toMap();
		const int slot = p.value("slot").toInt();
		if(slot < 0)
			continue;
		GameNight::Seen s;
		s.id = static_cast<uint32_t>(slot) + 1;
		s.name = p.value("name").toString();
		s.voice = p.value("you").toBool() ? own : slot < VoiceChat::kMaxPlayers ? voices[slot] : 0.0;
		s.presses = coplay->night_presses.value(slot, 0);
		s.controller = p.value("canControl").toBool() && p.value("controller").toInt() != 0;
		seen.push_back(s);
	}
	coplay->night_presses.clear();
	// The emotes sent in it: two or more of the same feeling make a moment
	std::vector<coplay::Highlights::Emote> emotes;
	emotes.swap(coplay->night_emotes);
	game_night->Sample(seen, emotes);
}

void StreamSession::CoPlayNightEmote(int slot, const QString &id)
{
	if(!coplay || slot < 0 || id.isEmpty() || coplay->night_emotes.size() >= 64)
		return;
	coplay::Highlights::Emote e;
	e.id = static_cast<uint32_t>(slot) + 1;
	e.name = id.toStdString();
	coplay->night_emotes.push_back(e);
}

QVariantMap StreamSession::coplayOwnPlayer()
{
	QVariantMap me;
	if(!coplay)
		return me;
	me["slot"] = 0;
	me["name"] = coplay->own_name;
	me["host"] = false;
	me["you"] = true;
	me["canControl"] = true;
	me["inControl"] = true;
	me["controller"] = coplay->own_controller.load();
	me["battery"] = coplay->own_battery.load();
	me["avatar"] = AvatarId(coplay->own_avatar_ref);
	coplay::BlobData data;
	if(coplay->own_avatar_ref.Valid())
		data = std::make_shared<const std::vector<uint8_t>>(coplay->own_avatar);
	me["avatarUrl"] = AvatarUrl(data);
	LookToMap(me, coplay->own_look, coplay->own_skin);
	me["live"] = coplay->live;
	return me;
}

void StreamSession::coplaySetWantInputs(bool wanted)
{
	if(!IsCoPlayGuest())
		return;
	// The room panel's wish, the game night's while the evening runs (its moments count everybody's buttons), and clips'
	coplay->hud_wants_inputs = wanted;
	wanted = wanted || (game_night && game_night->running()) || ClipPieces().On();
	uint8_t want = coplay->client->Want();
	uint8_t updated = static_cast<uint8_t>(wanted ? (want | coplay::kWantInputs) : (want & ~coplay::kWantInputs));
	if(updated != want)
		coplay->client->SetWant(updated);
}

// ------------------------------------------------------------------ the room's music

QVariantList StreamSession::coplayMusicPrograms() const
{
	QVariantList list;
	for(const PcSource::Target &t : PcProgramSound::Programs())
		list.append(t.ToMap());
	return list;
}

void StreamSession::coplayShareMusic(const QVariantMap &program)
{
	if(!coplay || (!coplay->host && !(coplay->client && coplay->music_now.guests_play)))
		return;
	const PcSource::Target target = PcSource::Target::FromMap(program);
	if(!target.Valid())
		return;
	coplay->music_source.reset();
	// One music at a time: our own files rest meanwhile
	if(coplay->music_files)
		coplay->music_files->SetPlaying(false);
	coplay->music_files_on = false;
	PcProgramSound::Callbacks cb;
	coplay::Host *host = coplay->host.get();
	coplay::Client *client = coplay->host ? nullptr : coplay->client.get();
	CoPlayState *state = coplay;
	// On the sound's own thread; the host (or our connection to it) outlives it (CoPlayStopHost(),
	// CoPlayStopThreads()). A guest's goes to the host, which passes it on.
	cb.on_opus = [host, client](const uint8_t *data, size_t size) {
		if(host)
			host->PushMusic(data, size);
		else if(client)
			client->SendMusicUp(data, size);
	};
	cb.on_samples = [state](const int16_t *samples, size_t frames) {
		if(state->music_to_streams)
			live::Engine::Get().PushRoomMusic(samples, frames);
	};
	ChiakiLog *log = GetChiakiLog();
	cb.on_log = [log](const std::string &line) { CHIAKI_LOGI(log, "%s", line.c_str()); };
	coplay->music_program = target;
	coplay->music_to_streams = coplay->host && coplay->music_in_streams;
	// Hosting: ours takes over from a friend's; a guest's is new to the room
	coplay->dj_slot = 0;
	coplay->own_dj_confirmed = false;
	coplay->music_source = std::make_unique<PcProgramSound>(target, cb);
	coplay->music_source->Start();
	CHIAKI_LOGI(GetChiakiLog(), "Room music: sharing the sound of %s", qPrintable(target.app.isEmpty() ? target.title : target.app));
	CoPlayUpdateMedia();
	CoPlayUpdateMusicNow();
	emit CoPlayMusicChanged();
}

void StreamSession::coplayStopMusic()
{
	if(!coplay || (!coplay->music_source && !coplay->music_files_on))
		return;
	coplay->music_source.reset();
	if(coplay->music_files)
		coplay->music_files->SetPlaying(false);
	coplay->music_files_on = false;
	coplay->music_files_here = false;
	CHIAKI_LOGI(GetChiakiLog(), "Room music: stopped");
	CoPlayUpdateMedia();
	CoPlayUpdateMusicNow();
	emit CoPlayMusicChanged();
}

bool StreamSession::GetCoPlayMusicShared() const
{
	if(!coplay)
		return false;
	return coplay->host ? (coplay->music_source != nullptr || coplay->music_files_on) : coplay->host_music.load();
}

QString StreamSession::GetCoPlayMusicTitle() const
{
	if(coplay && !coplay->music_source && coplay->music_files_on && coplay->music_files && coplay->music_files->Current() >= 0)
		return coplay->music_files->Tracks()[coplay->music_files->Current()].title;
	if(!coplay || !coplay->music_source)
		return QString();
	const PcSource::Target &t = coplay->music_program;
	if(t.kind == QLatin1String("program")) // Linux: the name it gives itself
		return t.title;
	QString app = t.app;
	if(app.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive))
		app.chop(4);
	return app.isEmpty() ? t.title : app;
}

QString StreamSession::GetCoPlayMusicUnsupported() const
{
	return PcProgramSound::Unsupported();
}

void StreamSession::CoPlaySetMusicSettings(int volume, bool muted, bool duck, bool in_streams)
{
	if(!coplay)
		return;
	coplay->music_volume = volume;
	coplay->music_muted = muted;
	coplay->music_duck = duck;
	coplay->music_player->SetVolume(volume);
	if(!duck)
		coplay->music_player->SetDucked(false);
	if(coplay->music_in_streams != in_streams)
	{
		coplay->music_in_streams = in_streams;
		coplay->music_to_streams = in_streams;
		CoPlayUpdateMedia();
	}
	CoPlaySyncMusic();
	// Hosting: our own music is heard here as the settings say, and the room hears whether
	// friends may play theirs
	if(coplay->host)
	{
		if(coplay->settings)
			coplay->host->SetGuestsPlayMusic(coplay->settings->GetCoPlayGuestsPlayMusic());
		CoPlayUpdateMusicNow();
	}
}

// ------------------------------------------------------------------ our own music files (roommusicfiles.h)

void StreamSession::CoPlayMakeMusicFiles()
{
	if(!coplay || coplay->music_files || (!coplay->host && !coplay->client))
		return;
	RoomMusicFiles::Callbacks cb;
	coplay::Host *host = coplay->host.get();
	coplay::Client *client = coplay->host ? nullptr : coplay->client.get();
	CoPlayState *state = coplay;
	// On the player's own thread; the host (or our connection to it) and the music player
	// outlive it (CoPlayStopHost(), CoPlayStopThreads()). A guest's goes to the host.
	cb.on_opus = [host, client, state](const uint8_t *data, size_t size) {
		if(host)
			host->PushMusic(data, size);
		else if(client)
			client->SendMusicUp(data, size);
		if(state->music_files_here)
			state->music_player->Push(data, size);
	};
	cb.on_samples = [state](const int16_t *samples, size_t frames) {
		if(state->music_to_streams)
			live::Engine::Get().PushRoomMusic(samples, frames);
	};
	coplay->music_files = std::make_unique<RoomMusicFiles>(cb);
	RoomMusicFiles *files = coplay->music_files.get();
	if(coplay->settings)
	{
		files->SetShuffle(coplay->settings->GetCoPlayMusicShuffle());
		files->SetRepeat(coplay->settings->GetCoPlayMusicRepeat());
	}
	connect(files, &RoomMusicFiles::ListChanged, this, [this]() {
		if(!coplay || !coplay->music_files)
			return;
		// Hosting: the list for the room, which friends choose from where we let them
		if(coplay->host)
		{
			std::vector<coplay::MusicListEntry> entries;
			QVariantList list;
			for(const RoomMusicFiles::Track &t : coplay->music_files->Tracks())
			{
				entries.push_back({ t.title.toStdString(), t.artist.toStdString(), static_cast<uint32_t>(std::max<qint64>(0, t.duration_ms)) });
				QVariantMap m;
				m[QStringLiteral("title")] = t.title;
				m[QStringLiteral("artist")] = t.artist;
				m[QStringLiteral("durationMs")] = static_cast<double>(t.duration_ms);
				m[QStringLiteral("cover")] = t.cover.isEmpty() ? QString() : QStringLiteral("image://musiccover/") + t.cover;
				list.append(m);
			}
			const std::vector<uint8_t> bytes = coplay::WriteMusicList(entries);
			coplay->music_list = list;
			coplay->music_list_total = static_cast<int>(list.size());
			coplay->music_list_id = entries.empty() ? 0 : coplay::MusicListId(coplay::MakeBlobRef(bytes));
			coplay->host->SetMusicList(entries.empty() ? std::vector<uint8_t>() : bytes);
			emit CoPlayMusicChanged();
		}
		if(coplay->settings)
		{
			QStringList paths;
			for(const RoomMusicFiles::Track &t : coplay->music_files->Tracks())
				paths.append(t.path);
			coplay->settings->SetCoPlayMusicList(paths);
		}
		emit CoPlayMusicListChanged();
	});
	connect(files, &RoomMusicFiles::StateChanged, this, [this]() {
		if(!coplay || !coplay->music_files)
			return;
		if(coplay->settings)
		{
			coplay->settings->SetCoPlayMusicShuffle(coplay->music_files->Shuffle());
			coplay->settings->SetCoPlayMusicRepeat(coplay->music_files->Repeat());
		}
		CoPlayUpdateMusicNow();
		emit CoPlayMusicChanged();
	});
	if(coplay->settings)
		files->Add(coplay->settings->GetCoPlayMusicList(), false);
}

void StreamSession::CoPlayUseMusicFiles()
{
	if(!coplay || (!coplay->host && !coplay->client))
		return;
	// A guest: only where the host lets guests play to the room
	if(!coplay->host && !coplay->music_now.guests_play)
		return;
	CoPlayMakeMusicFiles();
	// One music at a time: a program's sound stops
	coplay->music_source.reset();
	// Hosting: ours takes over from a friend's
	coplay->dj_slot = 0;
	if(coplay->music_files_on)
		return;
	if(!coplay->host)
	{
		coplay->music_files_on = true;
		coplay->own_dj_confirmed = false;
		CHIAKI_LOGI(GetChiakiLog(), "Room music: playing our own music files to the room");
		return;
	}
	coplay->music_files_on = true;
	coplay->music_to_streams = coplay->music_in_streams;
	CHIAKI_LOGI(GetChiakiLog(), "Room music: playing our own music files");
	CoPlayUpdateMedia();
}

void StreamSession::CoPlayUpdateMusicNow()
{
	if(!coplay)
		return;
	if(!coplay->host)
	{
		CoPlaySendMusicNowUp();
		return;
	}
	coplay::MusicNow now;
	QByteArray cover;
	RoomMusicFiles *files = coplay->music_files.get();
	if(coplay->music_source)
	{
		now.kind = coplay::kMusicProgram;
		now.playing = true;
		now.track = 1;
		now.title = GetCoPlayMusicTitle().toStdString();
	}
	else if(coplay->music_files_on && files && files->Current() >= 0)
	{
		const RoomMusicFiles::Track &t = files->Tracks()[files->Current()];
		now.kind = coplay::kMusicFiles;
		now.playing = files->Playing();
		now.track = files->TrackNumber();
		now.position_ms = static_cast<uint32_t>(std::max<qint64>(0, files->PositionMs()));
		now.duration_ms = static_cast<uint32_t>(std::max<qint64>(0, t.duration_ms));
		now.title = t.title.toStdString();
		now.artist = t.artist.toStdString();
		now.album = t.album.toStdString();
		now.index = static_cast<uint16_t>(std::min(files->Current() + 1, 65535));
		now.count = static_cast<uint16_t>(std::min(static_cast<int>(files->Tracks().size()), 65535));
		now.guests_control = coplay->settings && coplay->settings->GetCoPlayGuestsControlMusic();
		cover = files->RoomCover();
	}
	coplay->host->SetMusicNow(now, std::vector<uint8_t>(cover.constBegin(), cover.constEnd()));
	// Our own files are heard here too, through the player the guests have: the same volume, the
	// same quieter music while somebody talks (the live stream has them from the player already)
	const bool listening = !coplay->music_muted && coplay->music_volume > 0;
	const bool here = now.kind == coplay::kMusicFiles && listening;
	// A friend's music, passed on through us: heard here too
	const bool dj_here = coplay->dj_slot != 0 && listening;
	coplay->dj_here = dj_here;
	if((here || dj_here) && !coplay->music_player->IsOpen())
	{
		coplay->music_player->SetStreamTap(false);
		coplay->music_player->Open(coplay->speaker_device);
	}
	else if(!here && !dj_here && coplay->music_player->IsOpen())
		coplay->music_player->Close();
	coplay->music_files_here = here;
}

bool StreamSession::CoPlayOwnMusicOn() const
{
	return coplay && !coplay->host && (coplay->music_files_on || coplay->music_source);
}

void StreamSession::CoPlaySendMusicNowUp()
{
	if(!coplay || coplay->host || !coplay->client)
		return;
	coplay::MusicNow now;
	RoomMusicFiles *files = coplay->music_files.get();
	if(coplay->music_source)
	{
		now.kind = coplay::kMusicProgram;
		now.playing = true;
		now.track = 1;
		now.title = GetCoPlayMusicTitle().toStdString();
	}
	else if(coplay->music_files_on && files && files->Current() >= 0)
	{
		const RoomMusicFiles::Track &t = files->Tracks()[files->Current()];
		now.kind = coplay::kMusicFiles;
		now.playing = files->Playing();
		now.track = files->TrackNumber();
		now.position_ms = static_cast<uint32_t>(std::max<qint64>(0, files->PositionMs()));
		now.duration_ms = static_cast<uint32_t>(std::max<qint64>(0, t.duration_ms));
		now.title = t.title.toStdString();
		now.artist = t.artist.toStdString();
		now.album = t.album.toStdString();
		now.index = static_cast<uint16_t>(std::min(files->Current() + 1, 65535));
		now.count = static_cast<uint16_t>(std::min(static_cast<int>(files->Tracks().size()), 65535));
		const QByteArray cover = files->RoomCover();
		if(!cover.isEmpty())
			now.cover = coplay->client->SetMusicCover(std::vector<uint8_t>(cover.constBegin(), cover.constEnd()));
	}
	coplay->client->SendMusicNowUp(now);
	// Our own files are heard here too (a program's we hear from the program itself)
	coplay->music_files_here = now.kind == coplay::kMusicFiles && !coplay->music_muted && coplay->music_volume > 0;
	// Again every two seconds while it plays, for the room's position and in case one was lost
	if(!coplay->music_up_timer)
	{
		coplay->music_up_timer = new QTimer(this);
		coplay->music_up_timer->setInterval(2000);
		connect(coplay->music_up_timer, &QTimer::timeout, this, [this] { CoPlaySendMusicNowUp(); });
	}
	if(now.kind != coplay::kMusicNone && !coplay->music_up_timer->isActive())
		coplay->music_up_timer->start();
	else if(now.kind == coplay::kMusicNone)
		coplay->music_up_timer->stop();
}

void StreamSession::CoPlayOnDjChanged(uint8_t slot, const QString &name)
{
	if(!coplay || !coplay->host)
		return;
	coplay->dj_slot = slot;
	coplay->dj_name = name;
	if(slot != 0)
	{
		// Theirs plays: ours rests (said as nothing, which leaves theirs be)
		coplay->music_source.reset();
		coplay->music_files_on = false;
		if(coplay->music_files)
			coplay->music_files->SetPlaying(false);
		CHIAKI_LOGI(GetChiakiLog(), "Room music: %s plays music to the room", qPrintable(name));
		emit CoPlayNotice(tr("%1 plays music to the room now.").arg(name));
	}
	else
		coplay->music_now = coplay::MusicNow();
	CoPlayUpdateMedia();
	CoPlayUpdateMusicNow();
	emit CoPlayMusicChanged();
}

void StreamSession::coplayMusicChooseFiles()
{
	if(!coplay || !CoPlayMayPlayMusic())
		return;
	const QStringList files = QFileDialog::getOpenFileNames(nullptr, tr("Choose music for the room"), QString(), RoomMusicFiles::DialogFilter());
	if(files.isEmpty())
		return;
	CoPlayMakeMusicFiles();
	// With nothing playing, the first new one starts
	const bool play = !(coplay->music_files_on && coplay->music_files->Playing());
	if(play)
		CoPlayUseMusicFiles();
	coplay->music_files->Add(files, play);
}

void StreamSession::coplayMusicChooseFolder()
{
	if(!coplay || !CoPlayMayPlayMusic())
		return;
	const QString folder = QFileDialog::getExistingDirectory(nullptr, tr("Choose a folder of music for the room"));
	if(folder.isEmpty())
		return;
	CoPlayMakeMusicFiles();
	const bool play = !(coplay->music_files_on && coplay->music_files->Playing());
	if(play)
		CoPlayUseMusicFiles();
	coplay->music_files->Add({ folder }, play);
}

void StreamSession::coplayMusicAdd(const QVariantList &urls)
{
	if(!coplay || !CoPlayMayPlayMusic())
		return;
	QStringList paths;
	for(const QVariant &v : urls)
	{
		const QUrl url = v.toUrl();
		const QString path = url.isLocalFile() ? url.toLocalFile() : v.toString();
		if(!path.isEmpty() && QFileInfo::exists(path))
			paths.append(path);
	}
	if(paths.isEmpty())
		return;
	CoPlayMakeMusicFiles();
	const bool play = !(coplay->music_files_on && coplay->music_files->Playing());
	if(play)
		CoPlayUseMusicFiles();
	coplay->music_files->Add(paths, play);
}

void StreamSession::coplayMusicPlay(int index)
{
	if(!coplay || !CoPlayMayPlayMusic())
		return;
	CoPlayUseMusicFiles();
	coplay->music_files->Play(index);
}

void StreamSession::coplayMusicToggle()
{
	if(!coplay || !CoPlayMayPlayMusic())
		return;
	CoPlayMakeMusicFiles();
	if(coplay->music_files_on && coplay->music_files->Playing())
	{
		coplay->music_files->SetPlaying(false);
		return;
	}
	CoPlayUseMusicFiles();
	coplay->music_files->SetPlaying(true);
}

void StreamSession::coplayMusicNext()
{
	if(!coplay)
		return;
	// A friend: the host does it, where it lets us
	if(coplay->music_files)
		coplay->music_files->Next();
}

void StreamSession::coplayMusicPrevious()
{
	if(!coplay)
		return;
	if(coplay->music_files)
		coplay->music_files->Previous();
}

void StreamSession::coplayMusicSeek(double ms)
{
	if(!coplay)
		return;
	if(coplay->music_files)
		coplay->music_files->Seek(static_cast<qint64>(ms));
}

bool StreamSession::CoPlayMayPlayMusic() const
{
	return coplay && (coplay->host || (coplay->client && coplay->music_now.guests_play));
}

void StreamSession::coplayMusicPress(const QString &what, double ms)
{
	if(!coplay || coplay->host || !coplay->client)
		return;
	// Our own music to the room: ours to play, pause and skip
	if(CoPlayOwnMusicOn() && coplay->music_now.dj == CoPlayOwnSlot())
	{
		if(what == QLatin1String("toggle"))
			coplayMusicToggle();
		else if(what == QLatin1String("next"))
			coplayMusicNext();
		else if(what == QLatin1String("previous"))
			coplayMusicPrevious();
		else if(what == QLatin1String("seek"))
			coplayMusicSeek(ms);
		return;
	}
	// The host's: where it lets us, it does it
	if(!coplay->music_now.guests_control || coplay->music_now.dj != 0)
		return;
	const uint32_t track = coplay->music_now.track;
	if(what == QLatin1String("toggle"))
		coplay->client->SendMusicControl(coplay->music_now.playing ? coplay::kMusicPause : coplay::kMusicPlay, track);
	else if(what == QLatin1String("next"))
		coplay->client->SendMusicControl(coplay::kMusicNext, track);
	else if(what == QLatin1String("previous"))
		coplay->client->SendMusicControl(coplay::kMusicPrevious, track);
	else if(what == QLatin1String("seek"))
		coplay->client->SendMusicControl(coplay::kMusicSeek, track, static_cast<uint32_t>(std::max(0.0, ms)));
}

void StreamSession::CoPlayOnMusicControl(const QString &who, const coplay::MusicControl &control)
{
	RoomMusicFiles *files = coplay ? coplay->music_files.get() : nullptr;
	if(!files || !coplay->music_files_on || !coplay->settings || !coplay->settings->GetCoPlayGuestsControlMusic())
		return;
	// Pressed on a track that is not the one any more (somebody was quicker): nothing
	const bool on_this = control.track == files->TrackNumber();
	switch(control.action)
	{
		case coplay::kMusicPlay:
			files->SetPlaying(true);
			break;
		case coplay::kMusicPause:
			files->SetPlaying(false);
			break;
		case coplay::kMusicNext:
			if(on_this)
				files->Next();
			break;
		case coplay::kMusicPrevious:
			if(on_this)
				files->Previous();
			break;
		case coplay::kMusicSeek:
			if(on_this)
				files->Seek(control.position_ms);
			break;
		case coplay::kMusicPlayIndex:
		case coplay::kMusicPlayNext:
			// Chosen from the list as it is now (a list changed meanwhile: nothing)
			if(control.track != coplay->music_list_id || coplay->music_list_id == 0)
				return;
			coplayMusicChoose(static_cast<int>(control.position_ms), control.action == coplay::kMusicPlayNext);
			break;
		default:
			return;
	}
	CHIAKI_LOGI(GetChiakiLog(), "Room music: %s pressed %s", qPrintable(who),
		control.action == coplay::kMusicPlay ? "play" : control.action == coplay::kMusicPause ? "pause"
		: control.action == coplay::kMusicNext ? "next" : control.action == coplay::kMusicPrevious ? "previous"
		: control.action == coplay::kMusicPlayIndex ? "a song of the list" : control.action == coplay::kMusicPlayNext ? "a song to play next" : "seek");
}

void StreamSession::coplayMusicRemove(int index)
{
	if(coplay && coplay->music_files)
		coplay->music_files->Remove(index);
}

void StreamSession::coplayMusicMove(int from, int to)
{
	if(coplay && coplay->music_files)
		coplay->music_files->Move(from, to);
}

void StreamSession::coplayMusicClear()
{
	if(!coplay || !coplay->music_files)
		return;
	coplay->music_files->Clear();
	if(coplay->music_files_on)
	{
		coplay->music_files_on = false;
		CoPlayUpdateMedia();
		CoPlayUpdateMusicNow();
		emit CoPlayMusicChanged();
	}
}

void StreamSession::coplayMusicSetShuffle(bool on)
{
	if(!coplay || !CoPlayMayPlayMusic())
		return;
	CoPlayMakeMusicFiles();
	coplay->music_files->SetShuffle(on);
}

void StreamSession::coplayMusicSetRepeat(int mode)
{
	if(!coplay || !CoPlayMayPlayMusic())
		return;
	CoPlayMakeMusicFiles();
	coplay->music_files->SetRepeat(mode);
}

QVariantMap StreamSession::GetCoPlayMusicNow() const
{
	QVariantMap m;
	m[QStringLiteral("kind")] = 0;
	if(!coplay)
		return m;
	const qint64 now_ms = QDateTime::currentMSecsSinceEpoch();
	m[QStringLiteral("guestsPlay")] = coplay->host ? (coplay->settings && coplay->settings->GetCoPlayGuestsPlayMusic())
		: coplay->music_now.guests_play;
	if(coplay->host && coplay->dj_slot == 0)
	{
		RoomMusicFiles *files = coplay->music_files.get();
		m[QStringLiteral("mine")] = true;
		if(coplay->music_source)
		{
			m[QStringLiteral("kind")] = static_cast<int>(coplay::kMusicProgram);
			m[QStringLiteral("playing")] = true;
			m[QStringLiteral("title")] = GetCoPlayMusicTitle();
		}
		else if(coplay->music_files_on && files && files->Current() >= 0)
		{
			const RoomMusicFiles::Track &t = files->Tracks()[files->Current()];
			m[QStringLiteral("kind")] = static_cast<int>(coplay::kMusicFiles);
			m[QStringLiteral("playing")] = files->Playing();
			m[QStringLiteral("title")] = t.title;
			m[QStringLiteral("artist")] = t.artist;
			m[QStringLiteral("album")] = t.album;
			m[QStringLiteral("cover")] = t.cover.isEmpty() ? QString() : QStringLiteral("image://musiccover/") + t.cover;
			m[QStringLiteral("positionMs")] = static_cast<double>(files->PositionMs());
			m[QStringLiteral("at")] = static_cast<double>(now_ms);
			m[QStringLiteral("durationMs")] = static_cast<double>(t.duration_ms);
			m[QStringLiteral("index")] = files->Current() + 1;
			m[QStringLiteral("count")] = static_cast<int>(files->Tracks().size());
			m[QStringLiteral("guestsControl")] = coplay->settings && coplay->settings->GetCoPlayGuestsControlMusic();
		}
		return m;
	}
	const coplay::MusicNow &n = coplay->music_now;
	if(n.kind == coplay::kMusicNone)
		return m;
	m[QStringLiteral("kind")] = static_cast<int>(n.kind);
	// Whose it is: a friend's, by name; ours where we play to the room
	m[QStringLiteral("dj")] = static_cast<int>(n.dj);
	m[QStringLiteral("mine")] = n.dj != 0 && !coplay->host && n.dj == CoPlayOwnSlot();
	if(n.dj != 0)
	{
		QString who = coplay->host ? coplay->dj_name : QString();
		for(const QVariant &v : coplay->players)
		{
			const QVariantMap p = v.toMap();
			if(p.value(QStringLiteral("slot")).toInt() == n.dj)
				who = p.value(QStringLiteral("name")).toString();
		}
		m[QStringLiteral("djName")] = who;
	}
	m[QStringLiteral("playing")] = n.playing;
	m[QStringLiteral("title")] = QString::fromStdString(n.title);
	m[QStringLiteral("artist")] = QString::fromStdString(n.artist);
	m[QStringLiteral("album")] = QString::fromStdString(n.album);
	m[QStringLiteral("cover")] = !coplay->music_now_cover.isEmpty() && MusicCoverProvider::Has(coplay->music_now_cover)
		? QStringLiteral("image://musiccover/") + coplay->music_now_cover : QString();
	m[QStringLiteral("positionMs")] = static_cast<double>(n.position_ms);
	m[QStringLiteral("at")] = static_cast<double>(coplay->music_now_at);
	m[QStringLiteral("durationMs")] = static_cast<double>(n.duration_ms);
	m[QStringLiteral("index")] = static_cast<int>(n.index);
	m[QStringLiteral("count")] = static_cast<int>(n.count);
	m[QStringLiteral("guestsControl")] = n.guests_control;
	return m;
}

QVariantList StreamSession::GetCoPlayMusicTracks() const
{
	QVariantList list;
	if(!coplay || !coplay->music_files)
		return list;
	for(const RoomMusicFiles::Track &t : coplay->music_files->Tracks())
	{
		QVariantMap m;
		m[QStringLiteral("title")] = t.title;
		m[QStringLiteral("artist")] = t.artist;
		m[QStringLiteral("album")] = t.album;
		m[QStringLiteral("durationMs")] = static_cast<double>(t.duration_ms);
		m[QStringLiteral("cover")] = t.cover.isEmpty() ? QString() : QStringLiteral("image://musiccover/") + t.cover;
		m[QStringLiteral("file")] = QFileInfo(t.path).fileName();
		list.append(m);
	}
	return list;
}

int StreamSession::GetCoPlayMusicCurrent() const
{
	return coplay && coplay->music_files ? coplay->music_files->Current() : -1;
}

bool StreamSession::GetCoPlayMusicShuffle() const
{
	return coplay && coplay->music_files ? coplay->music_files->Shuffle() : false;
}

int StreamSession::GetCoPlayMusicRepeat() const
{
	return coplay && coplay->music_files ? coplay->music_files->Repeat() : RoomMusicFiles::kRepeatAll;
}

bool StreamSession::GetCoPlayMusicFiles() const
{
	return coplay && coplay->music_files_on;
}

bool StreamSession::GetCoPlayMusicMayPlay() const
{
	return CoPlayMayPlayMusic();
}

void StreamSession::coplayMusicChoose(int index, bool next)
{
	if(!coplay || index < 0)
		return;
	if(!coplay->host)
	{
		// The host's list: where it lets us, it does it
		if(coplay->client && GetCoPlayMusicMayChoose())
			coplay->client->SendMusicControl(next ? coplay::kMusicPlayNext : coplay::kMusicPlayIndex, coplay->music_list_id,
				static_cast<uint32_t>(index));
		return;
	}
	RoomMusicFiles *files = coplay->music_files.get();
	if(!files || index >= files->Tracks().size())
		return;
	const int current = files->Current();
	if(!next || current < 0)
	{
		coplayMusicPlay(index);
		return;
	}
	// Right after the one that plays
	if(index > current + 1)
		files->Move(index, current + 1);
	else if(index < current)
		files->Move(index, current);
}

bool StreamSession::coplaySetMusicJam(const QString &link)
{
	if(!coplay || !coplay->host)
		return false;
	const QString text = link.trimmed();
	const QUrl url(text);
	const bool ok = text.isEmpty() || (url.scheme() == QLatin1String("https")
		&& (url.host() == QLatin1String("open.spotify.com") || url.host() == QLatin1String("spotify.link"))
		&& text.size() <= 200);
	if(!ok)
		return false;
	coplay->music_jam = text;
	coplay->host->SetMusicJam(text.toStdString());
	CHIAKI_LOGI(GetChiakiLog(), text.isEmpty() ? "Room music: no Spotify Jam" : "Room music: a Spotify Jam for the room");
	emit CoPlayMusicChanged();
	return true;
}

QVariantList StreamSession::GetCoPlayMusicUpNext() const
{
	QVariantList out;
	if(!coplay)
		return out;
	// Hosting: our list after the one that plays; as a guest: the host's, where its music plays
	int current = -1;
	if(coplay->host)
	{
		if(!coplay->music_files_on || !coplay->music_files || coplay->dj_slot != 0)
			return out;
		current = coplay->music_files->Current();
	}
	else
	{
		if(coplay->music_now.kind != coplay::kMusicFiles || coplay->music_now.dj != 0 || !coplay->music_now.list.Valid())
			return out;
		current = static_cast<int>(coplay->music_now.index) - 1;
	}
	const QVariantList &list = coplay->music_list;
	for(int i = current + 1; i < list.size() && out.size() < 50; i++)
	{
		QVariantMap m = list[i].toMap();
		m[QStringLiteral("index")] = i;
		out.append(m);
	}
	return out;
}

bool StreamSession::GetCoPlayMusicMayChoose() const
{
	if(!coplay)
		return false;
	if(coplay->host)
		return coplay->music_files_on && coplay->dj_slot == 0;
	return coplay->music_now.guests_control && coplay->music_now.dj == 0 && coplay->music_list_id != 0;
}

QString StreamSession::GetCoPlayMusicJam() const
{
	if(!coplay)
		return QString();
	if(coplay->host)
		return coplay->music_jam;
	const QString jam = QString::fromStdString(coplay->music_now.jam);
	const QUrl url(jam);
	// Only Spotify's own addresses are opened from the room
	return url.scheme() == QLatin1String("https") && (url.host() == QLatin1String("open.spotify.com") || url.host() == QLatin1String("spotify.link"))
		? jam : QString();
}

void StreamSession::CoPlaySyncMusic()
{
	if(!coplay || !coplay->client)
		return;
	// Heard here while the host shares music, unless we switched it off or play without picture and sound
	const bool listen = coplay->host_music && !coplay->music_muted && coplay->music_volume > 0 && coplay->video_enabled;
	RoomMusicPlayer *player = coplay->music_player.get();
	if(listen && !player->IsOpen())
		player->Open(coplay->speaker_device);
	else if(!listen && player->IsOpen())
		player->Close();
	player->SetStreamTap(listen && coplay->host_music_in_streams);
	const uint8_t want = coplay->client->Want();
	const uint8_t now = static_cast<uint8_t>(listen ? (want | coplay::kWantMusic) : (want & ~coplay::kWantMusic));
	if(now != want)
		coplay->client->SetWant(now);
	emit CoPlayMusicChanged();
}

// ------------------------------------------------------------------ a game computer's modes in the room

void StreamSession::GcSyncRoomModes()
{
	if(!coplay || !coplay->host || !gc_client)
		return;
	coplay::StreamInfo info = coplay->console_stream;
	info.gc_switching = static_cast<uint8_t>(gc_switching);
	info.gc_mode_for_guests = gc_guests_switch_modes ? static_cast<uint8_t>(gc_mode) : 0;
	if(info == coplay->console_stream)
		return;
	coplay->console_stream = info;
	coplay->host->SetStreamInfo(info);
}

void StreamSession::CoPlayRequestModeSwitch(uint8_t mode)
{
	if(coplay && coplay->client)
		coplay->client->RequestModeSwitch(mode);
}
