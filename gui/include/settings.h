// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_SETTINGS_H
#define CHIAKI_SETTINGS_H

#include <chiaki/session.h>

#include "host.h"

#include <QSettings>
#include <QLocale>
#include <QList>
#include <QMap>
#include <QRect>

enum class ControllerButtonExt
{
	// must not overlap with ChiakiControllerButton and ChiakiControllerAnalogButton
	ANALOG_STICK_LEFT_X_UP = (1 << 18),
	ANALOG_STICK_LEFT_X_DOWN = (1 << 19),
	ANALOG_STICK_LEFT_Y_UP = (1 << 20),
	ANALOG_STICK_LEFT_Y_DOWN = (1 << 21),
	ANALOG_STICK_RIGHT_X_UP = (1 << 22),
	ANALOG_STICK_RIGHT_X_DOWN = (1 << 23),
	ANALOG_STICK_RIGHT_Y_UP = (1 << 24),
	ANALOG_STICK_RIGHT_Y_DOWN = (1 << 25),
	ANALOG_STICK_LEFT_X = (1 << 26),
	ANALOG_STICK_LEFT_Y = (1 << 27),
	ANALOG_STICK_RIGHT_X = (1 << 28),
	ANALOG_STICK_RIGHT_Y = (1 << 29),
	MISC1 = (1 << 30),
};

enum class RumbleHapticsIntensity
{
	Off,
	VeryWeak,
	Weak,
	Normal,
	Strong,
	VeryStrong
};

enum class DisconnectAction
{
	AlwaysNothing,
	AlwaysSleep,
	Ask
};

enum class SuspendAction
{
	Nothing,
	Sleep,
};

enum class Decoder
{
	Ffmpeg,
	Pi
};

enum class PlaceboPreset {
	Fast,
	Default,
	HighQuality,
	HighQualitySpatial,
	HighQualityAdvancedSpatial,
	Custom
};

enum class RenderBackend {
	Vulkan,
	OpenGL
};

enum class WindowType {
	SelectedResolution,
	CustomResolution,
	AdjustableResolution,
	Fullscreen,
	Zoom,
	Stretch
};

enum class PlaceboUpscaler {
	None,
	Nearest,
	Bilinear,
	Oversample,
	Bicubic,
	Gaussian,
	CatmullRom,
	Lanczos,
	EwaLanczos,
	EwaLanczosSharp,
	EwaLanczos4Sharpest,
	FSR,
	FSRCNNX8,
	FSRCNNX16
};

enum class PlaceboDownscaler {
	None,
	Box,
	Hermite,
	Bilinear,
	Bicubic,
	Gaussian,
	CatmullRom,
	Mitchell,
	Lanczos
};

/**
 * Smoother motion (Settings > Picture, docs/frame-generation.md): every picture as it comes, neighbouring
 * pictures blended (libplacebo's frame mixer), or pictures in between made here (FrameGen). Both need
 * the frame queue (not direct frame mapping).
 */
enum class SmoothMotion {
	Off = 0,
	Blend = 1,
	Generate = 2
};

enum class PlaceboFrameMixer {
	None,
	Oversample,
	Hermite,
	Linear,
	Cubic
};

enum class PlaceboDeinterlacePreset {
	Default,
};

enum class PlaceboDeinterlaceAlgorithm {
	Weave,
	Bob,
	Yadif,
	Bwdif,
};

enum class PlaceboDebandPreset {
	None,
	Default
};

enum class PlaceboSigmoidPreset {
	None,
	Default
};

enum class PlaceboColorAdjustmentPreset {
	None,
	Neutral
};

enum class PlaceboPeakDetectionPreset {
	None,
	Default,
	HighQuality
};

enum class PlaceboColorMappingPreset {
	None,
	Default,
	HighQuality
};

enum class PlaceboGamutMappingFunction {
	Clip,
	Perceptual,
	SoftClip,
	Relative,
	Saturation,
	Absolute,
	Desaturate,
	Darken,
	Highlight,
	Linear
};

enum class PlaceboToneMappingFunction {
	Clip,
	Spline,
	St209440,
	St209410,
	Bt2390,
	Bt2446a,
	Reinhard,
	Mobius,
	Hable,
	Gamma,
	Linear,
	LinearLight
};

enum class PlaceboToneMappingMetadata {
	Any,
	None,
	Hdr10,
	Hdr10Plus,
	CieY
};

/** Whether this build knows the project's relay for supporters (gui/CMakeLists.txt). */
bool CoPlayProjectRelayOffered();

class Settings : public QObject
{
	Q_OBJECT

	private:
		QSettings settings;
		QSettings default_settings;
		QSettings placebo_settings;
		QString time_format;
		QMap<HostMAC, HiddenHost> hidden_hosts;

		QMap<HostMAC, RegisteredHost> registered_hosts;
		QMap<QString, RegisteredHost> nickname_registered_hosts;
		QMap<QString, QString> controller_mappings;
		QList<QString> profiles;
		size_t ps4s_registered;
		QMap<int, ManualHost> manual_hosts;
		int manual_hosts_id_next;

		void LoadRegisteredHosts(QSettings *qsettings = nullptr);
		void SaveRegisteredHosts(QSettings *qsettings = nullptr);

		void LoadHiddenHosts(QSettings *qsettings = nullptr);
		void SaveHiddenHosts(QSettings *qsettings = nullptr);

		void LoadManualHosts(QSettings *qsettings = nullptr);
		void SaveManualHosts(QSettings *qsettings = nullptr);

		void LoadControllerMappings(QSettings *qsettings = nullptr);
		void SaveControllerMappings(QSettings *qsettings = nullptr);

		void LoadProfiles();
		void SaveProfiles();

	public:
		explicit Settings(const QString &conf, QObject *parent = nullptr);

		void ExportSettings(QString filepath);
		/** What opening a settings file would do. */
		struct ImportCheck
		{
			/** Why it is refused, in words; empty if it can be opened. */
			QString problem;
			/** The set it is of ("" the default one), and whether that is on this computer already: it is replaced then. */
			QString set;
			bool known = false;
			/** What is in the file, as ProfileSummary() says it of a set. */
			QVariantMap summary;
		};
		ImportCheck CheckSettingsFile(const QString &filepath) const;
		/**
		 * Puts a file's settings in the place of its set's, which are kept in a file first (`kept`, one that opens
		 * again the same way; empty where the set is new). False if nothing was changed, and why (`problem`).
		 * Strangers may have got the file's private invite since: RenewCoPlaySecretAfterStrangers() finds it noted.
		 */
		bool ImportSettings(const QString &filepath, QString *problem, QString *kept);

		void ExportPlaceboSettings(QString filepath);
		/** Why a file of renderer settings is refused; empty if it can be opened. */
		QString PlaceboFileProblem(const QString &filepath) const;
		bool ImportPlaceboSettings(const QString &filepath, QString *problem, QString *kept);

		QMap<QString, QString> GetPlaceboValues();

		ChiakiDisableAudioVideo GetAudioVideoDisabled() const       { return static_cast<ChiakiDisableAudioVideo>(settings.value("settings/audio_video_disabled", 0).toInt()); }
		void SetAudioVideoDisabled(ChiakiDisableAudioVideo disabled) { settings.setValue("settings/audio_video_disabled", disabled); }

		bool GetDiscoveryEnabled() const		{ return settings.value("settings/auto_discovery", true).toBool(); }
		void SetDiscoveryEnabled(bool enabled)	{ settings.setValue("settings/auto_discovery", enabled); }

		QRect GetGeometry() const;
		void SetGeometry(QRect geometry);

		QRect GetStreamGeometry() const;
		void SetStreamGeometry(QRect geometry);

		bool GetRemotePlayAsk() const           { return settings.value("settings/remote_play_ask", true).toBool(); }
		void SetRemotePlayAsk(bool asked)       { settings.setValue("settings/remote_play_ask", asked); }

		bool GetAddSteamShortcutAsk() const           { return settings.value("settings/add_steam_shortcut_ask", true).toBool(); }
		void SetAddSteamShortcutAsk(bool asked)       { settings.setValue("settings/add_steam_shortcut_ask", asked); }

		// Play Together
		bool GetCoPlayHostEnabled() const		{ return settings.value("coplay/host_enabled", false).toBool(); }
		void SetCoPlayHostEnabled(bool enabled)	{ settings.setValue("coplay/host_enabled", enabled); }
		int GetCoPlayPort() const				{ return settings.value("coplay/port", 9410).toInt(); }
		void SetCoPlayPort(int port)			{ settings.setValue("coplay/port", port); }
		/** Address written into invites; empty = this computer's address on the local network. */
		QString GetCoPlayAddress() const		{ return settings.value("coplay/address").toString(); }
		void SetCoPlayAddress(const QString &a)	{ settings.setValue("coplay/address", a); }
		/**
		 * A relay of the user's own (coplay/relay.h): the key it printed, "psrpt-relay://...";
		 * empty = guests join this computer directly.
		 */
		QString GetCoPlayRelay() const			{ return settings.value("coplay/relay").toString(); }
		void SetCoPlayRelay(const QString &r)	{ settings.setValue("coplay/relay", r); }
		/** Which relay: 0 none, 1 the project's (with a supporter's key), 2 the user's own (GetCoPlayRelay()). */
		int GetCoPlayRelayMode() const
		{
			const QVariant v = settings.value("coplay/relay_mode");
			// Before there was a choice, a link meant the user's own relay
			if(!v.isValid())
				return GetCoPlayRelay().trimmed().isEmpty() ? 0 : 2;
			return qBound(0, v.toInt(), 2);
		}
		void SetCoPlayRelayMode(int m)			{ settings.setValue("coplay/relay_mode", qBound(0, m, 2)); }
		/** The supporter's access key for the project's relay. */
		QString GetCoPlayRelayKey() const		{ return settings.value("coplay/relay_key").toString(); }
		void SetCoPlayRelayKey(const QString &k)	{ settings.setValue("coplay/relay_key", k); }
		/**
		 * The relay that is set, as a link: the project's with the key, or the user's own; empty for
		 * none. project says which; problem why a relay that is chosen does not work.
		 */
		QString GetCoPlayRelayLink(bool *project = nullptr, QString *problem = nullptr) const;
		/**
		 * The most the relay of `link` asks to be sent for each guest, in kbit/s, as it said when it
		 * was last reached (coplay::HostReach::relay_max_kbps); 0: no limit. The picture is chosen
		 * before the relay answers, so a session keeps to what the relay said the time before.
		 * Until the project's relay has said anything: its limit, kProjectRelayKbps.
		 */
		uint32_t GetCoPlayRelayMaxKbps(const QString &link, bool project) const;
		void SetCoPlayRelayMaxKbps(const QString &link, bool project, uint32_t kbps);
		/** The same for the relay that is set now (GetCoPlayRelayLink()); 0 without one. */
		uint32_t GetCoPlayRelayMaxKbps() const;
		/** The project's relay's limit for each guest (build/relay-jumpgate: --max-kbps). */
		static constexpr uint32_t kProjectRelayKbps = 10000;
		/**
		 * Whom to ask for this computer's address on the internet: "host:port" of a STUN
		 * server; empty = the built-in ones, "off" = nobody, ever.
		 */
		QString GetCoPlayStunServer() const		{ return settings.value("coplay/stun_server").toString(); }
		void SetCoPlayStunServer(const QString &s)	{ settings.setValue("coplay/stun_server", s); }
		// The meeting point that lets friends in without a forwarded port (coplaymeet.h).
		// Empty is the built-in one, "off" means that none is ever asked.
		QString GetCoPlayMeetServer() const		{ return settings.value("coplay/meet_server").toString(); }
		void SetCoPlayMeetServer(const QString &s)	{ settings.setValue("coplay/meet_server", s); }
		// The own address a switched-off meeting point had, for when it is switched on again
		QString GetCoPlayMeetServerKept() const		{ return settings.value("coplay/meet_server_kept").toString(); }
		void SetCoPlayMeetServerKept(const QString &s)	{ settings.setValue("coplay/meet_server_kept", s); }
		// Friends who join from a web browser, without the app (coplay/web.h). The page
		// they open: empty is the built-in one.
		// A public room: listed for everybody (coplayrooms.h). It has a key of its own, which
		// is renewed after each public session, so that strangers cannot come back later.
		bool GetCoPlayPublic() const			{ return settings.value("coplay/public", false).toBool(); }
		void SetCoPlayPublic(bool on)			{ settings.setValue("coplay/public", on); }
		QString GetCoPlayPublicSecret() const	{ return settings.value("coplay/public_secret").toString(); }
		void SetCoPlayPublicSecret(const QString &s)	{ settings.setValue("coplay/public_secret", s); }
		QString GetCoPlayRoomTitle() const		{ return settings.value("coplay/room_title").toString(); }
		void SetCoPlayRoomTitle(const QString &t)	{ settings.setValue("coplay/room_title", t); }
		/** A public room shows a small picture of its game in the list now and then (never in streamer mode). */
		bool GetCoPlayRoomPreview() const		{ return settings.value("coplay/room_preview", true).toBool(); }
		void SetCoPlayRoomPreview(bool on)		{ settings.setValue("coplay/room_preview", on); }
		/** Two letters, or empty for "any language". */
		QString GetCoPlayRoomLanguage() const	{ return settings.value("coplay/room_lang", QLocale::system().name().left(2)).toString(); }
		void SetCoPlayRoomLanguage(const QString &l)	{ settings.setValue("coplay/room_lang", l); }
		/** Who gets into a public room: 0 the host lets each in, 1 everybody watches first, 2 everybody plays. */
		int GetCoPlayJoinPolicy() const			{ return qBound(0, settings.value("coplay/join_policy", 0).toInt(), 2); }
		void SetCoPlayJoinPolicy(int p)			{ settings.setValue("coplay/join_policy", qBound(0, p, 2)); }
		/** Who gets into a private session, whoever has the invite, the room code or the room link: the same numbers. */
		int GetCoPlayPrivateJoinPolicy() const	{ return qBound(0, settings.value("coplay/private_join_policy", 2).toInt(), 2); }
		void SetCoPlayPrivateJoinPolicy(int p)	{ settings.setValue("coplay/private_join_policy", qBound(0, p, 2)); }
		/** The list of public rooms: empty is the built-in one, "off" none. */
		QString GetCoPlayRoomsServer() const	{ return settings.value("coplay/rooms_server").toString(); }
		void SetCoPlayRoomsServer(const QString &s)	{ settings.setValue("coplay/rooms_server", s); }
		// The own address a switched-off room list had, for when it is switched on again
		QString GetCoPlayRoomsServerKept() const	{ return settings.value("coplay/rooms_server_kept").toString(); }
		void SetCoPlayRoomsServerKept(const QString &s)	{ settings.setValue("coplay/rooms_server_kept", s); }
		/**
		 * How many friends may join a session at the same time: 1 to 15 (coplay::kRoomGuests), as a
		 * room's size counts the host (16). More than 7 only take effect with a relay (the session
		 * holds it to 7 without one, a room of 8). Up to 0.8.0 it went to 16: such a value reads 15.
		 */
		int GetCoPlayMaxGuests() const			{ return qBound(1, settings.value("coplay/max_guests", 4).toInt(), 15); }
		void SetCoPlayMaxGuests(int n)			{ settings.setValue("coplay/max_guests", qBound(1, n, 15)); }
		/** Guests may put the console to sleep when they leave. Off: only the host decides that. */
		bool GetCoPlayGuestsMaySleep() const		{ return settings.value("coplay/guests_may_sleep", false).toBool(); }
		void SetCoPlayGuestsMaySleep(bool on)		{ settings.setValue("coplay/guests_may_sleep", on); }
		bool GetCoPlayWebGuests() const			{ return settings.value("coplay/web_guests", true).toBool(); }
		void SetCoPlayWebGuests(bool on)			{ settings.setValue("coplay/web_guests", on); }
		/** The picture this computer asks for as a guest: 0 Auto, 1 the original, 2 the smaller one (coplay::PictureChoice). */
		int GetCoPlayPicture() const			{ return qBound(0, settings.value("coplay/picture", 0).toInt(), 2); }
		void SetCoPlayPicture(int choice)		{ settings.setValue("coplay/picture", qBound(0, choice, 2)); }
		/** Guests may get a smaller picture this computer encodes. Unset: on where the graphics card has an encoder. */
		bool HasCoPlayOfferSmaller() const		{ return settings.contains("coplay/offer_smaller"); }
		bool GetCoPlayOfferSmaller(bool fallback) const	{ return settings.value("coplay/offer_smaller", fallback).toBool(); }
		void SetCoPlayOfferSmaller(bool on)		{ settings.setValue("coplay/offer_smaller", on); }
		/**
		 * The UDP port all browser guests come in on, for a host who forwards ports:
		 * 0 = the one above the sharing port, -1 = any free one for each browser.
		 */
		int GetCoPlayWebPort() const				{ return settings.value("coplay/web_port", 0).toInt(); }
		void SetCoPlayWebPort(int port)			{ settings.setValue("coplay/web_port", port); }
		/** While sharing, the app asks the router (UPnP) to forward the sharing port and the port for browsers. */
		bool GetCoPlayUpnp() const				{ return settings.value("coplay/upnp", true).toBool(); }
		void SetCoPlayUpnp(bool on)				{ settings.setValue("coplay/upnp", on); }
		QString GetCoPlayWebUrl() const			{ return settings.value("coplay/web_url").toString(); }
		void SetCoPlayWebUrl(const QString &s)	{ settings.setValue("coplay/web_url", s); }
		QString GetCoPlaySecret() const			{ return settings.value("coplay/secret").toString(); }
		void SetCoPlaySecret(const QString &s)	{ settings.setValue("coplay/secret", s); }
		/**
		 * The private invite's key as it was when strangers last had it: a viewer the queue called, or whoever
		 * follows the room link (StreamSession::CoPlayKeyWentToStrangers()). A new invite is another key.
		 */
		QString GetCoPlaySecretWithStrangers() const	{ return settings.value("coplay/secret_with_strangers").toString(); }
		void SetCoPlaySecretWithStrangers(const QString &s)	{ settings.setValue("coplay/secret_with_strangers", s); }
		/**
		 * No session goes on with the private invite: where strangers have it, it is made new. @return whether it was,
		 * which is then to be said once (GetCoPlayNewInviteUnsaid()), in this run of the app or the next. Where nothing
		 * is noted yet, the set is looked through once: settings of the viewer queue or a room link in it mean that
		 * strangers may have the invite, a relay alone does not. Reads what another one of the app wrote meanwhile.
		 */
		bool RenewCoPlaySecretAfterStrangers();
		bool GetCoPlayNewInviteUnsaid() const	{ return settings.value("coplay/new_invite_unsaid", false).toBool(); }
		void SetCoPlayNewInviteUnsaid(bool unsaid)	{ settings.setValue("coplay/new_invite_unsaid", unsaid); }
		/** This app's own at the meeting point (coplay::MeetConfig::host_key), made the first time it is asked for. */
		QString GetCoPlayMeetKey();
		QString GetCoPlayName() const			{ return settings.value("coplay/name").toString(); }
		void SetCoPlayName(const QString &n)	{ settings.setValue("coplay/name", n); }
		int GetCoPlayMixMode() const			{ return settings.value("coplay/mix_mode", 0).toInt(); }
		/** This computer as the game source: the window or screen shared last (PcSource::Target::ToMap()). */
		/**
		 * Game computers (docs/game-computer.md): each a map with "id" (32 hex), "name", "kind",
		 * "key" (the pair key, base64url; empty: not paired), "address" (where it was last
		 * found or was added), "port", "manual" (added by hand), "target" (what it shares: a
		 * window or screen of it, empty for its whole screen), "desktop" and "desktop_game"
		 * (Control the game computer as the host switched it on its desktop and in Game Mode:
		 * true or false; none: by the mode, gcdesktop.h).
		 */
		QVariantList GetGameComputers() const	{ return settings.value("gamecomputers/list").toList(); }
		void SetGameComputers(const QVariantList &list)	{ settings.setValue("gamecomputers/list", list); emit GameComputersUpdated(); }
		/** This app's id towards game computers (32 hex), made once. */
		QString GetGameComputerAppId();
		/**
		 * The picture a game computer sends (from 1.0.0, its own; before, the Host page's Picture and
		 * Bit rate for this computer and the PS5's frame rate): its height (720, 1080, 1440, 2160; the
		 * width follows the shape of what it shares), at first what "This computer" had.
		 */
		int GetGameComputerHeight() const		{ return settings.value("gamecomputers/height", GetCoPlayPcHeight()).toInt(); }
		void SetGameComputerHeight(int h)		{ settings.setValue("gamecomputers/height", h); }
		/** Its frame rate: 30, 60 or 120. */
		int GetGameComputerFps() const			{ return settings.value("gamecomputers/fps", 60).toInt(); }
		void SetGameComputerFps(int fps)		{ settings.setValue("gamecomputers/fps", fps); }
		/** Its bit rate in kbit/s, fixed (up to 100 Mbit/s); 0: Auto, adapting to the network. */
		int GetGameComputerBitrate() const		{ return settings.value("gamecomputers/bitrate", 0).toInt(); }
		void SetGameComputerBitrate(int kbps)	{ settings.setValue("gamecomputers/bitrate", kbps); }
		/**
		 * A game computer's picture (docs/game-computer.md): 0 Automatic (HEVC or AV1 where both can,
		 * else H.264), 1 H.264, 2 HEVC, 3 AV1.
		 */
		int GetGameComputerCodec() const		{ return qBound(0, settings.value("gamecomputers/codec", 0).toInt(), 3); }
		void SetGameComputerCodec(int codec)	{ settings.setValue("gamecomputers/codec", codec); }
		/** HDR10 where the game computer's screen shows HDR (HEVC and AV1, the Vulkan renderer). */
		bool GetGameComputerHdr() const			{ return settings.value("gamecomputers/hdr", true).toBool(); }
		void SetGameComputerHdr(bool on)		{ settings.setValue("gamecomputers/hdr", on); }
		/** "Match its screen to this one": the game computer's screen set to the picture's height and frame rate. */
		bool GetGameComputerMatchScreen() const	{ return settings.value("gamecomputers/match_screen", false).toBool(); }
		void SetGameComputerMatchScreen(bool on)	{ settings.setValue("gamecomputers/match_screen", on); }
		QVariantMap GetCoPlayPcTarget() const	{ return settings.value("coplay/pc_target").toMap(); }
		void SetCoPlayPcTarget(const QVariantMap &t)	{ settings.setValue("coplay/pc_target", t); }
		/** Its picture's bit rate in kbit/s, at most (the Host page's Bit rate); 0: by the picture's size and frame rate. */
		int GetCoPlayPcBitrate() const			{ return settings.value("coplay/pc_bitrate", 0).toInt(); }
		void SetCoPlayPcBitrate(int kbps)		{ settings.setValue("coplay/pc_bitrate", kbps); }
		/**
		 * This computer's sound (the Host page's Sound; PcCapture::Config::sound_from): empty with what is
		 * shared, {"kind": "screen"} everything but this app, a program (PcSource::Target::ToMap()), {"kind": "none"}.
		 */
		QVariantMap GetCoPlayPcSound() const		{ return settings.value("coplay/pc_sound").toMap(); }
		void SetCoPlayPcSound(const QVariantMap &from)	{ settings.setValue("coplay/pc_sound", from); }
		/** Its picture's height (720, 1080, 1440, 2160); the width follows the window's shape. */
		int GetCoPlayPcHeight() const			{ return settings.value("coplay/pc_height", 1080).toInt(); }
		void SetCoPlayPcHeight(int h)			{ settings.setValue("coplay/pc_height", h); }
		/** A game on this computer: friends may use mouse and keyboard in it (pcinput.h). */
		bool GetCoPlayPcKeyMouse() const		{ return settings.value("coplay/pc_keymouse", false).toBool(); }
		/** Windows: our frame around what is shared stays (shareframe.h); else it glows only as sharing starts. */
		bool GetCoPlayPcFrame() const			{ return settings.value("coplay/pc_frame", false).toBool(); }
		void SetCoPlayPcFrame(bool on)			{ settings.setValue("coplay/pc_frame", on); }
		/**
		 * Hosting a console whose HDMI goes through a capture card: friends get the card's picture
		 * and sound, their controllers still go through Remote Play. The card, as PcSource::Target::ToMap().
		 */
		bool GetCoPlayCard() const				{ return settings.value("coplay/card", false).toBool(); }
		void SetCoPlayCard(bool on)				{ settings.setValue("coplay/card", on); }
		QVariantMap GetCoPlayCardTarget() const	{ return settings.value("coplay/card_target").toMap(); }
		void SetCoPlayCardTarget(const QVariantMap &t)	{ settings.setValue("coplay/card_target", t); }
		/** Hosting a console: the room stays while it sleeps, and friends may wake it. */
		bool GetCoPlayKeepRoomAsleep() const	{ return settings.value("coplay/keep_room_asleep", false).toBool(); }
		void SetCoPlayKeepRoomAsleep(bool on)	{ settings.setValue("coplay/keep_room_asleep", on); }
		void SetCoPlayPcKeyMouse(bool on)		{ settings.setValue("coplay/pc_keymouse", on); }
		void SetCoPlayMixMode(int mode)			{ settings.setValue("coplay/mix_mode", mode); }
		/**
		 * Who plays when one plays at a time, as the host chose last: policy (0 whoever picks up,
		 * 1 the host decides, 2 taking turns), mayPass, turnMinutes (0: until passed on),
		 * hostTakesTurns, skipAbsent, and guestSystemButtons (the guests' PS and Share).
		 */
		QVariantMap GetCoPlayControl() const	{ return settings.value("coplay/control").toMap(); }
		/**
		 * The local automation interface (automation.h, docs/automation.md): off by default; on
		 * 127.0.0.1 at this port, for programs that know the key.
		 */
		/** The supporter key (docs/supporters.md) and the name of one's room link; empty: none. */
		QString GetSupporterKey() const			{ return settings.value("supporter/key").toString(); }
		void SetSupporterKey(const QString &k)	{ settings.setValue("supporter/key", k); }
		/**
		 * Controller skins (docs/controller-skins.md): how one's own controller looks to everybody
		 * ("" today's way, "colour:<free colour>", "skin:<id>"), the skins bought (codes redeemed,
		 * for good), and codes that still hold skins to choose (code -> how many).
		 */
		QString GetSkinsMine() const	{ return settings.value("skins/mine").toString(); }
		void SetSkinsMine(const QString &v)	{ settings.setValue("skins/mine", v); }
		/** Controller shape: how one's controller is drawn for everybody, "" (the one held), "ds", "ds4" or "xb". */
		QString GetSkinsShape() const	{ return settings.value("skins/shape").toString(); }
		void SetSkinsShape(const QString &v)	{ settings.setValue("skins/shape", v); }
		/** One's nameplate (coplay/nameplates.h), "" for none: shown only while one owns it. */
		QString GetSkinsPlate() const	{ return settings.value("skins/plate").toString(); }
		void SetSkinsPlate(const QString &v)	{ settings.setValue("skins/plate", v); }
		/** One's entrance (coplay/entrances.h), "" for Pop in: worn only while one owns it. */
		QString GetSkinsEntrance() const	{ return settings.value("skins/entrance").toString(); }
		void SetSkinsEntrance(const QString &v)	{ settings.setValue("skins/entrance", v); }
		QStringList GetSkinsOwned() const	{ return settings.value("skins/owned").toStringList(); }
		void SetSkinsOwned(const QStringList &v)	{ settings.setValue("skins/owned", v); }
		/** Purchases linked by e-mail (docs/kofi-link.md): the address as typed here (shown on this device only), whether linked, the purchases seen. */
		QString GetKofiEmail() const			{ return settings.value("looks/kofi_email").toString(); }
		void SetKofiEmail(const QString &v)		{ settings.setValue("looks/kofi_email", v); }
		bool GetKofiLinked() const			{ return settings.value("looks/kofi_linked", false).toBool(); }
		void SetKofiLinked(bool v)			{ settings.setValue("looks/kofi_linked", v); }
		QStringList GetKofiSeen() const		{ return settings.value("looks/kofi_seen").toStringList(); }
		/** Gifts sent by code from here: the code's ref -> the friend's name (a purchase given so shows as given). */
		QVariantMap GetKofiGiven() const		{ return settings.value("looks/kofi_given").toMap(); }
		void SetKofiGiven(const QVariantMap &v)	{ settings.setValue("looks/kofi_given", v); }
		/** Gifts from friends kept with the linked address (docs/kofi-link.md "Gifts kept"): their codes' refs. */
		QStringList GetKofiKept() const		{ return settings.value("looks/kofi_kept").toStringList(); }
		void SetKofiKept(const QStringList &v)	{ settings.setValue("looks/kofi_kept", v); }
		void SetKofiSeen(const QStringList &v)	{ settings.setValue("looks/kofi_seen", v); }
		QVariantMap GetSkinCredits() const	{ return settings.value("skins/credits").toMap(); }
		void SetSkinCredits(const QVariantMap &v)	{ settings.setValue("skins/credits", v); }
		QString GetSupporterRoomName() const	{ return settings.value("supporter/room_name").toString(); }
		void SetSupporterRoomName(const QString &n)	{ settings.setValue("supporter/room_name", n); }
		/** The room link's name as one writes it ("Nico" for "nico"): its preview says it so; the link stays in small letters. */
		QString GetSupporterRoomSpelling() const	{ return settings.value("supporter/room_spelling").toString(); }
		void SetSupporterRoomSpelling(const QString &n)	{ settings.setValue("supporter/room_spelling", n); }
		/**
		 * Looks bought on Ko-fi (server/looks/README.md): this installation's owner token (32 random
		 * bytes, base64url; made once, never shown) and the ids of the looks its redeemed codes cover.
		 */
		QString GetLooksOwner() const			{ return settings.value("looks/owner").toString(); }
		void SetLooksOwner(const QString &t)	{ settings.setValue("looks/owner", t); }
		QStringList GetLooksRedeemed() const	{ return settings.value("looks/redeemed").toStringList(); }
		void SetLooksRedeemed(const QStringList &ids)	{ settings.setValue("looks/redeemed", ids); }
		/**
		 * The look of the week (docs/stream-scenes.md): a notice when a new look comes also without using
		 * stream scenes ("Tell me on Friday"), a supporter's new looks installed by themselves (on unless
		 * switched off), and the ids of the looks chosen here at least once, of those whose notice was
		 * shown, of those installed here at least once (one removed is not installed by itself again),
		 * and of those that came by themselves.
		 */
		bool GetLooksTellMe() const				{ return settings.value("looks/tell_me", false).toBool(); }
		void SetLooksTellMe(bool on)			{ settings.setValue("looks/tell_me", on); }
		bool GetLooksAutoInstall() const		{ return settings.value("looks/auto_install", true).toBool(); }
		void SetLooksAutoInstall(bool on)		{ settings.setValue("looks/auto_install", on); }
		QStringList GetLooksTried() const		{ return settings.value("looks/tried").toStringList(); }
		void SetLooksTried(const QStringList &ids)	{ settings.setValue("looks/tried", ids); }
		QStringList GetLooksNoticed() const		{ return settings.value("looks/noticed").toStringList(); }
		void SetLooksNoticed(const QStringList &ids)	{ settings.setValue("looks/noticed", ids); }
		QStringList GetLooksArrived() const		{ return settings.value("looks/arrived").toStringList(); }
		void SetLooksArrived(const QStringList &ids)	{ settings.setValue("looks/arrived", ids); }
		QStringList GetLooksByThemselves() const	{ return settings.value("looks/by_themselves").toStringList(); }
		void SetLooksByThemselves(const QStringList &ids)	{ settings.setValue("looks/by_themselves", ids); }
		/**
		 * The supporter key came from a code of a membership (it renews by itself while the membership
		 * runs; a key typed in by hand never), and whether the server said the membership has ended.
		 */
		bool GetSupporterFromCode() const		{ return settings.value("supporter/from_code", false).toBool(); }
		void SetSupporterFromCode(bool on)		{ settings.setValue("supporter/from_code", on); }
		bool GetSupporterEnded() const			{ return settings.value("supporter/ended", false).toBool(); }
		void SetSupporterEnded(bool ended)		{ settings.setValue("supporter/ended", ended); }
		bool GetAutomationEnabled() const		{ return settings.value("automation/enabled", false).toBool(); }
		void SetAutomationEnabled(bool on)		{ settings.setValue("automation/enabled", on); }
		int GetAutomationPort() const			{ return settings.value("automation/port", 9420).toInt(); }
		void SetAutomationPort(int port)		{ settings.setValue("automation/port", port); }
		QString GetAutomationToken() const		{ return settings.value("automation/token").toString(); }
		void SetAutomationToken(const QString &t)	{ settings.setValue("automation/token", t); }
		void SetCoPlayControl(const QVariantMap &c)	{ settings.setValue("coplay/control", c); }
		QString GetCoPlayLastInvite() const		{ return settings.value("coplay/last_invite").toString(); }
		void SetCoPlayLastInvite(const QString &i)	{ settings.setValue("coplay/last_invite", i); }
		/** Sessions joined before, newest first, as JSON (coplayrecent.h). */
		QString GetCoPlayRecent() const			{ return settings.value("coplay/recent").toString(); }
		void SetCoPlayRecent(const QString &json)	{ settings.setValue("coplay/recent", json); }
		bool GetCoPlayControllerOnly() const	{ return settings.value("coplay/controller_only", false).toBool(); }
		void SetCoPlayControllerOnly(bool on)	{ settings.setValue("coplay/controller_only", on); }
		/** File with the player's picture, already scaled down. */
		QString GetCoPlayAvatar() const			{ return settings.value("coplay/avatar").toString(); }
		void SetCoPlayAvatar(const QString &p)	{ settings.setValue("coplay/avatar", p); }
		/** Get a lost connection back without asking: the console's, or as a guest the host's. */
		bool GetCoPlayAutoReconnect() const		{ return settings.value("coplay/auto_reconnect", true).toBool(); }
		void SetCoPlayAutoReconnect(bool on)	{ settings.setValue("coplay/auto_reconnect", on); }

		// Play Together: talking to and seeing each other
		bool GetCoPlayVoiceEnabled() const		{ return settings.value("coplay/voice_enabled", true).toBool(); }
		void SetCoPlayVoiceEnabled(bool on)		{ settings.setValue("coplay/voice_enabled", on); }
		bool GetCoPlayVoiceStartMuted() const	{ return settings.value("coplay/voice_start_muted", false).toBool(); }
		void SetCoPlayVoiceStartMuted(bool on)	{ settings.setValue("coplay/voice_start_muted", on); }
		int GetCoPlayVoiceVolume() const		{ return settings.value("coplay/voice_volume", 100).toInt(); }
		void SetCoPlayVoiceVolume(int percent)	{ settings.setValue("coplay/voice_volume", percent); }
		/** The room's music (a program the host shares): how loud here, 0..100. */
		int GetCoPlayMusicVolume() const		{ return settings.value("coplay/music_volume", 70).toInt(); }
		void SetCoPlayMusicVolume(int percent)	{ settings.setValue("coplay/music_volume", percent); }
		/** The room's music is switched off here (and not sent here at all). */
		bool GetCoPlayMusicMuted() const		{ return settings.value("coplay/music_muted", false).toBool(); }
		void SetCoPlayMusicMuted(bool on)		{ settings.setValue("coplay/music_muted", on); }
		/** The emotes' sounds here (everybody's, our own too); their pictures always show. */
		bool GetCoPlayEmoteSounds() const		{ return settings.value("coplay/emote_sounds", true).toBool(); }
		void SetCoPlayEmoteSounds(bool on)		{ settings.setValue("coplay/emote_sounds", on); }
		/**
		 * The others' controller presses heard while the session shows the players' controllers (presssounds.h),
		 * and how loud, 0..100; our own stay silent. Into our live stream and the OBS overlay as heard.
		 */
		bool GetCoPlayPressSounds() const		{ return settings.value("coplay/press_sounds", true).toBool(); }
		void SetCoPlayPressSounds(bool on)		{ settings.setValue("coplay/press_sounds", on); }
		int GetCoPlayPressVolume() const		{ return qBound(0, settings.value("coplay/press_volume", 50).toInt(), 100); }
		void SetCoPlayPressVolume(int volume)		{ settings.setValue("coplay/press_volume", qBound(0, volume, 100)); }
		/** Holding Create (Share, View) on a controller opens the emote wheel; it then stays out of the game. */
		bool GetCoPlayEmoteCombo() const		{ return settings.value("coplay/emote_combo", true).toBool(); }
		void SetCoPlayEmoteCombo(bool on)		{ settings.setValue("coplay/emote_combo", on); }
		/** The pack the keys 1 to 8 and the wheel send from (web/js/emotemotion.js). */
		QString GetCoPlayEmotePack() const		{ return settings.value("coplay/emote_pack", QStringLiteral("free")).toString(); }
		void SetCoPlayEmotePack(const QString &pack)	{ settings.setValue("coplay/emote_pack", pack); }
		/** The music goes down while somebody else talks. */
		bool GetCoPlayMusicDuck() const			{ return settings.value("coplay/music_duck", true).toBool(); }
		/** Friends in the room may switch a SteamOS game computer between Game Mode and Desktop Mode. */
		bool GetCoPlayGuestsSwitchModes() const	{ return settings.value("coplay/guests_switch_modes", false).toBool(); }
		void SetCoPlayGuestsSwitchModes(bool on)	{ settings.setValue("coplay/guests_switch_modes", on); }
		void SetCoPlayMusicDuck(bool on)		{ settings.setValue("coplay/music_duck", on); }
		/** Hosting: the music we share may go into live streams, ours and the players'. Off: most music may not be streamed. */
		/** The host's own music (roommusicfiles.h): the player's list, and how it plays. */
		QStringList GetCoPlayMusicList() const	{ return settings.value("coplay/music_list").toStringList(); }
		void SetCoPlayMusicList(const QStringList &paths)	{ settings.setValue("coplay/music_list", paths); }
		bool GetCoPlayMusicShuffle() const		{ return settings.value("coplay/music_shuffle", false).toBool(); }
		void SetCoPlayMusicShuffle(bool on)		{ settings.setValue("coplay/music_shuffle", on); }
		int GetCoPlayMusicRepeat() const		{ return settings.value("coplay/music_repeat", 1).toInt(); }
		void SetCoPlayMusicRepeat(int mode)		{ settings.setValue("coplay/music_repeat", mode); }
		/** The others may play, pause, skip and seek the host's own music; off at first. */
		bool GetCoPlayGuestsControlMusic() const	{ return settings.value("coplay/guests_control_music", false).toBool(); }
		void SetCoPlayGuestsControlMusic(bool on)	{ settings.setValue("coplay/guests_control_music", on); }
		/** The others may play music of their own to the room (the last who starts plays); off at first. */
		bool GetCoPlayGuestsPlayMusic() const	{ return settings.value("coplay/guests_play_music", false).toBool(); }
		void SetCoPlayGuestsPlayMusic(bool on)	{ settings.setValue("coplay/guests_play_music", on); }
		bool GetCoPlayMusicInStreams() const	{ return settings.value("coplay/music_in_streams", false).toBool(); }
		void SetCoPlayMusicInStreams(bool on)	{ settings.setValue("coplay/music_in_streams", on); }
		/** Name of the webcam; empty = the system's default camera. */
		QString GetCoPlayCameraDevice() const	{ return settings.value("coplay/camera_device").toString(); }
		void SetCoPlayCameraDevice(const QString &d)	{ settings.setValue("coplay/camera_device", d); }
		/** 0 = small, 1 = medium, 2 = large. */
		int GetCoPlayCameraQuality() const		{ return settings.value("coplay/camera_quality", 1).toInt(); }
		void SetCoPlayCameraQuality(int q)		{ settings.setValue("coplay/camera_quality", q); }
		bool GetCoPlayCameraOnStart() const		{ return settings.value("coplay/camera_on_start", false).toBool(); }
		void SetCoPlayCameraOnStart(bool on)	{ settings.setValue("coplay/camera_on_start", on); }
		/** Receive and show the other players' webcams. */
		bool GetCoPlayShowCams() const			{ return settings.value("coplay/show_cams", true).toBool(); }
		/** Chat: look at the first link of one's own message and send a preview along. */
		bool GetCoPlayChatPreviews() const		{ return settings.value("coplay/chat_previews", true).toBool(); }
		void SetCoPlayChatPreviews(bool on)		{ settings.setValue("coplay/chat_previews", on); }
		void SetCoPlayShowCams(bool on)			{ settings.setValue("coplay/show_cams", on); }
		/** Keep the webcams in a corner of the game picture while playing. */
		bool GetCoPlayCamsOnStream() const		{ return settings.value("coplay/cams_on_stream", true).toBool(); }
		void SetCoPlayCamsOnStream(bool on)		{ settings.setValue("coplay/cams_on_stream", on); }

		// Stream overlay (OBS browser source)
		bool GetOverlayEnabled() const			{ return settings.value("overlay/enabled", false).toBool(); }
		void SetOverlayEnabled(bool enabled)	{ settings.setValue("overlay/enabled", enabled); }
		int GetOverlayPort() const				{ return settings.value("overlay/port", 9412).toInt(); }
		void SetOverlayPort(int port)			{ settings.setValue("overlay/port", port); }
		bool GetOverlayPlayers() const			{ return settings.value("overlay/players", true).toBool(); }
		void SetOverlayPlayers(bool on)			{ settings.setValue("overlay/players", on); }
		bool GetOverlayPads() const				{ return settings.value("overlay/pads", true).toBool(); }
		void SetOverlayPads(bool on)			{ settings.setValue("overlay/pads", on); }
		bool GetOverlayCombined() const			{ return settings.value("overlay/combined", true).toBool(); }
		void SetOverlayCombined(bool on)		{ settings.setValue("overlay/combined", on); }
		QString GetOverlaySkin() const			{ return settings.value("overlay/skin", "auto").toString(); }
		void SetOverlaySkin(const QString &s)	{ settings.setValue("overlay/skin", s); }
		int GetOverlayScale() const				{ return settings.value("overlay/scale", 30).toInt(); }
		void SetOverlayScale(int percent)		{ settings.setValue("overlay/scale", percent); }
		QString GetOverlayLayout() const		{ return settings.value("overlay/layout", "row").toString(); }
		void SetOverlayLayout(const QString &l)	{ settings.setValue("overlay/layout", l); }
		bool GetOverlayWebcams() const			{ return settings.value("overlay/webcams", true).toBool(); }
		void SetOverlayWebcams(bool on)			{ settings.setValue("overlay/webcams", on); }
		/** The page plays the conversation, so that OBS can pick it up from the browser source. */
		bool GetOverlayVoice() const			{ return settings.value("overlay/voice", true).toBool(); }
		void SetOverlayVoice(bool on)			{ settings.setValue("overlay/voice", on); }
		/** Whether that includes our own microphone (off if OBS records it anyway). */
		bool GetOverlayOwnVoice() const			{ return settings.value("overlay/own_voice", false).toBool(); }
		void SetOverlayOwnVoice(bool on)		{ settings.setValue("overlay/own_voice", on); }

		/** For groups of settings that are handled as a whole, see PresetSettings. */
		QVariant GetValue(const QString &key, const QVariant &default_value = QVariant()) const	{ return settings.value(key, default_value); }
		void SetValue(const QString &key, const QVariant &value)	{ settings.setValue(key, value); }

		bool GetLogVerbose() const 				{ return settings.value("settings/log_verbose", false).toBool(); }
		void SetLogVerbose(bool enabled)		{ settings.setValue("settings/log_verbose", enabled); }
		bool GetLogSanitize() const            { return settings.value("settings/log_sanitize", true).toBool(); }
		void SetLogSanitize(bool enabled)      { settings.setValue("settings/log_sanitize", enabled); }
		bool GetVSyncEnabled() const           { return settings.value("settings/vsync", false).toBool(); }
		void SetVSyncEnabled(bool enabled)     { settings.setValue("settings/vsync", enabled); }
		uint32_t GetLogLevelMask();

		bool GetHideCursor() const				{ return settings.value("settings/hide_cursor", true).toBool(); }
		void SetHideCursor(bool enabled)		{ settings.setValue("settings/hide_cursor", enabled); }

		RumbleHapticsIntensity GetRumbleHapticsIntensity() const;
		void SetRumbleHapticsIntensity(RumbleHapticsIntensity intensity);

		/** The stream statistics shown at all (a level above off: StreamStats::Level). */
		bool GetShowStreamStats() const            { return GetStreamStatsLevel() > 0; }
		void SetShowStreamStats(bool enabled)      { SetStreamStatsLevel(enabled ? 2 : 0); }
		/**
		 * The stream statistics' level (from 1.0.0, StreamStats::Level): 0 off, 1 the compact line, 2 the
		 * detailed card. Before, only on or off ("show_stream_stats"): on is the detailed card. That key is
		 * kept as it was for an app before 1.0.0.
		 */
		int GetStreamStatsLevel() const
		{
			if(settings.contains("settings/stream_stats_level"))
				return qBound(0, settings.value("settings/stream_stats_level").toInt(), 2);
			return settings.value("settings/show_stream_stats", false).toBool() ? 2 : 0;
		}
		void SetStreamStatsLevel(int level)
		{
			settings.setValue("settings/stream_stats_level", qBound(0, level, 2));
			settings.setValue("settings/show_stream_stats", level > 0);
			if(level > 0)
				settings.setValue("settings/stream_stats_shown_level", qBound(1, level, 2));
		}
		/** What the compact line shows (StreamStats::Item bits; StreamStats::kDefaultItems until chosen). */
		uint32_t GetStreamStatsItems() const      { return settings.value("settings/stream_stats_items", 1u | 4u | 8u | 16u).toUInt() & 0xffu; }
		void SetStreamStatsItems(uint32_t items)  { settings.setValue("settings/stream_stats_items", items & 0xffu); }
		/** Where they stand on the picture (StreamStats::Corner): top right until chosen. */
		int GetStreamStatsCorner() const           { return qBound(0, settings.value("settings/stream_stats_corner", 1).toInt(), 3); }
		void SetStreamStatsCorner(int corner)      { settings.setValue("settings/stream_stats_corner", qBound(0, corner, 3)); }
		/** While hosting, the statistics show each guest too (from 1.0.1): a line each, or a card each. */
		bool GetStreamStatsGuests() const          { return settings.value("settings/stream_stats_guests", true).toBool(); }
		void SetStreamStatsGuests(bool enabled)    { settings.setValue("settings/stream_stats_guests", enabled); }
		/** What each guest's line shows (StreamStats::GuestItem bits; StreamStats::kDefaultGuestItems until chosen). */
		uint32_t GetStreamStatsGuestItems() const  { return settings.value("settings/stream_stats_guest_items", 1u | 2u | 8u | 128u).toUInt() & 0x3ffu; }
		void SetStreamStatsGuestItems(uint32_t items) { settings.setValue("settings/stream_stats_guest_items", items & 0x3ffu); }
		/**
		 * The key that shows or hides the statistics (from 1.0.1), as QKeySequence's portable text
		 * ("Ctrl+Shift+S", Ctrl being ⌘ on a Mac); empty for none.
		 */
		QString GetStreamStatsKey() const          { return settings.value("settings/stream_stats_key", QStringLiteral("Ctrl+Shift+S")).toString(); }
		void SetStreamStatsKey(const QString &key) { settings.setValue("settings/stream_stats_key", key); }
		/** The level the key brings back (compact or detailed): the last one shown. */
		int GetStreamStatsShownLevel() const       { return qBound(1, settings.value("settings/stream_stats_shown_level", 1).toInt(), 2); }
		void SetStreamStatsShownLevel(int level)   { settings.setValue("settings/stream_stats_shown_level", qBound(1, level, 2)); }

		// Asking GitHub at start whether a newer release exists (qmlbackend_update.cpp)
		bool GetUpdateCheckEnabled() const		{ return settings.value("settings/update_check", true).toBool(); }
		void SetUpdateCheckEnabled(bool enabled)	{ settings.setValue("settings/update_check", enabled); }
		// The release the user answered "later" to: the start does not ask about that one again
		QString GetUpdateSkippedVersion() const	{ return settings.value("settings/update_skipped_version").toString(); }
		void SetUpdateSkippedVersion(const QString &version)	{ settings.setValue("settings/update_skipped_version", version); }

		bool GetStreamerMode() const		{ return settings.value("settings/streamer_mode", false).toBool(); }
		void SetStreamerMode(bool enabled)	{ settings.setValue("settings/streamer_mode", enabled); }

		/**
		 * The intro film (gui/src/qml/intro): "pending" on a new installation, where it plays by
		 * itself once; "seen" once somebody has watched it or left it; empty on an installation
		 * older than the film, where the start page only points at it. One for the whole app, not
		 * for each setting set.
		 */
		QString GetIntroState() const				{ return default_settings.value("settings/intro").toString(); }
		void SetIntroState(const QString &state)	{ default_settings.setValue("settings/intro", state); }
		/**
		 * When the card after a good session last showed (SupportNotice.qml; Unix seconds, 0 never):
		 * at most once in 30 days, for the whole app, not for each setting set.
		 */
		qint64 GetSupportNoticeShown() const		{ return default_settings.value("settings/support_notice_shown", 0).toLongLong(); }
		void SetSupportNoticeShown(qint64 at)		{ default_settings.setValue("settings/support_notice_shown", at); }
		/** The film's sound: on unless it was switched off in the film. */
		bool GetIntroSound() const					{ return default_settings.value("settings/intro_sound", true).toBool(); }
		void SetIntroSound(bool on)					{ default_settings.setValue("settings/intro_sound", on); }

		/** Clips (docs/clips.md): the last seconds are kept in memory while one plays, how many, and what was last in one's videos. */
		bool GetClipsWanted() const					{ return default_settings.value("clips/wanted", true).toBool(); }
		void SetClipsWanted(bool on)				{ default_settings.setValue("clips/wanted", on); }
		/** The key that saves one, as GetStreamStatsKey(); empty for none. */
		QString GetClipKey() const					{ return default_settings.value("clips/key", QStringLiteral("Ctrl+K")).toString(); }
		void SetClipKey(const QString &key)			{ default_settings.setValue("clips/key", key); }
		/** The viewer queue's "Round over" key: taken from the system only while the queue is on. */
		QString GetQueueKey() const					{ return default_settings.value("queue/key", QStringLiteral("Ctrl+Alt+N")).toString(); }
		void SetQueueKey(const QString &key)			{ default_settings.setValue("queue/key", key); }
		/** How far back a clip reaches, in seconds (coplay/clip.h kClipLengths). */
		int GetClipSeconds() const					{ return default_settings.value("clips/seconds", 30).toInt(); }
		void SetClipSeconds(int seconds)			{ default_settings.setValue("clips/seconds", seconds); }
		/** The choices of the last clip (web/js/clip/scene.js keepLook()). */
		QString GetClipLook() const					{ return default_settings.value("clips/choices").toString(); }
		void SetClipLook(const QString &look)		{ default_settings.setValue("clips/choices", look); }

		/**
		 * The tray (tray.h) and starting with the computer (autostart.h), for the whole app as
		 * well. Whether the app starts with the computer at all is kept by the system itself.
		 */
		/** A start with the computer opens no window, only the icon in the tray. */
		bool GetStartInTray() const					{ return default_settings.value("settings/start_in_tray", true).toBool(); }
		void SetStartInTray(bool on)				{ default_settings.setValue("settings/start_in_tray", on); }
		/** Closing the window keeps the app in the tray. */
		bool GetCloseToTray() const					{ return default_settings.value("settings/close_to_tray", false).toBool(); }
		void SetCloseToTray(bool on)				{ default_settings.setValue("settings/close_to_tray", on); }
		/** Notifications from the system: a message, a friend request, a friend who hosts. */
		bool GetNotifications() const				{ return default_settings.value("settings/notifications", true).toBool(); }
		void SetNotifications(bool on)				{ default_settings.setValue("settings/notifications", on); }
		/** A notification of a message shows its words, not only who wrote. */
		bool GetNotificationWords() const			{ return default_settings.value("settings/notification_words", false).toBool(); }
		void SetNotificationWords(bool on)			{ default_settings.setValue("settings/notification_words", on); }

		bool GetButtonsByPosition() const 		{ return settings.value("settings/buttons_by_pos", false).toBool(); }
		void SetButtonsByPosition(bool enabled) { settings.setValue("settings/buttons_by_pos", enabled); }

		bool GetAllowJoystickBackgroundEvents() const { return settings.value("settings/allow_joystick_background_events", true).toBool(); }
		void SetAllowJoystickBackgroundEvents(bool enabled) { settings.setValue("settings/allow_joystick_background_events", enabled); }

		bool GetStartMicUnmuted() const          { return settings.value("settings/start_mic_unmuted", false).toBool(); }
		void SetStartMicUnmuted(bool unmuted) { return settings.setValue("settings/start_mic_unmuted", unmuted); }

#ifdef CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE
		bool GetVerticalDeckEnabled() const       { return settings.value("settings/gyro_inverted", false).toBool(); }
		void SetVerticalDeckEnabled(bool enabled) { settings.setValue("settings/gyro_inverted", enabled); }

		bool GetSteamDeckHapticsEnabled() const   { return settings.value("settings/steamdeck_haptics", false).toBool(); }
		void SetSteamDeckHapticsEnabled(bool enabled) { settings.setValue("settings/steamdeck_haptics", enabled); }
#endif

		bool GetAutomaticConnect() const         { return settings.value("settings/automatic_connect", false).toBool(); }
		void SetAutomaticConnect(bool autoconnect)    { settings.setValue("settings/automatic_connect", autoconnect); }

		bool GetFullscreenDoubleClickEnabled() const	   { return settings.value("settings/fullscreen_doubleclick", false).toBool(); }
		void SetFullscreenDoubleClickEnabled(bool enabled) { settings.setValue("settings/fullscreen_doubleclick", enabled); }

		bool GetIDROnFECFailureEnabled() const	   { return settings.value("settings/idr_on_fec_failure", false).toBool(); }
		void SetIDROnFECFailureEnabled(bool enabled) { settings.setValue("settings/idr_on_fec_failure", enabled); }

		float GetHapticOverride() const 			{ return settings.value("settings/haptic_override", 1.0).toFloat(); }
		void SetHapticOverride(float override)	{ settings.setValue("settings/haptic_override", override); }

		ChiakiVideoResolutionPreset GetResolutionLocalPS4() const;
		ChiakiVideoResolutionPreset GetResolutionRemotePS4() const;
		ChiakiVideoResolutionPreset GetResolutionLocalPS5() const;
		ChiakiVideoResolutionPreset GetResolutionRemotePS5() const;
		void SetResolutionLocalPS4(ChiakiVideoResolutionPreset resolution);
		void SetResolutionRemotePS4(ChiakiVideoResolutionPreset resolution);
		void SetResolutionLocalPS5(ChiakiVideoResolutionPreset resolution);
		void SetResolutionRemotePS5(ChiakiVideoResolutionPreset resolution);

		/**
		 * @return 0 if set to "automatic"
		 */
		ChiakiVideoFPSPreset GetFPSLocalPS4() const;
		ChiakiVideoFPSPreset GetFPSRemotePS4() const;
		ChiakiVideoFPSPreset GetFPSLocalPS5() const;
		ChiakiVideoFPSPreset GetFPSRemotePS5() const;
		void SetFPSLocalPS4(ChiakiVideoFPSPreset fps);
		void SetFPSRemotePS4(ChiakiVideoFPSPreset fps);
		void SetFPSLocalPS5(ChiakiVideoFPSPreset fps);
		void SetFPSRemotePS5(ChiakiVideoFPSPreset fps);

		unsigned int GetBitrateLocalPS4() const;
		unsigned int GetBitrateRemotePS4() const;
		unsigned int GetBitrateLocalPS5() const;
		unsigned int GetBitrateRemotePS5() const;
		void SetBitrateLocalPS4(unsigned int bitrate);
		void SetBitrateRemotePS4(unsigned int bitrate);
		void SetBitrateLocalPS5(unsigned int bitrate);
		void SetBitrateRemotePS5(unsigned int bitrate);

		ChiakiCodec GetCodecPS4() const;
		ChiakiCodec GetCodecLocalPS5() const;
		ChiakiCodec GetCodecRemotePS5() const;
		void SetCodecPS4(ChiakiCodec codec);
		void SetCodecLocalPS5(ChiakiCodec codec);
		void SetCodecRemotePS5(ChiakiCodec codec);

		int GetDisplayTargetContrast() const;
		void SetDisplayTargetContrast(int contrast);

		int GetDisplayTargetPeak() const;
		void SetDisplayTargetPeak(int peak);

		int GetDisplayTargetTrc() const;
		void SetDisplayTargetTrc(int trc);

		int GetDisplayTargetPrim() const;
		void SetDisplayTargetPrim(int prim);

		Decoder GetDecoder() const;
		void SetDecoder(Decoder decoder);

		QString GetHardwareDecoder() const;
		void SetHardwareDecoder(const QString &hw_decoder);
		bool GetUseZeroCopy() const { return settings.value("settings/use_zero_copy", true).toBool(); }
		void SetUseZeroCopy(bool enabled) { settings.setValue("settings/use_zero_copy", enabled); }
		bool GetVulkanDeferredSwap() const { return settings.value("settings/vulkan_deferred_swap", false).toBool(); }
		void SetVulkanDeferredSwap(bool enabled) { settings.setValue("settings/vulkan_deferred_swap", enabled); }

		WindowType GetWindowType() const;
		void SetWindowType(WindowType type);

		uint GetCustomResolutionWidth() const;
		void SetCustomResolutionWidth(uint width);

		uint GetCustomResolutionHeight() const;
		void SetCustomResolutionHeight(uint length);

		PlaceboPreset GetPlaceboPreset() const;
		void SetPlaceboPreset(PlaceboPreset preset);

		RenderBackend GetRenderBackend() const;
		void SetRenderBackend(RenderBackend backend);
		// Set while Vulkan starts up and cleared once it has shown a frame, so a launch that
		// crashed inside the Vulkan driver or a Vulkan layer can be told apart on the next one
		bool GetVulkanStartupPending() const { return settings.value("settings/vulkan_startup_pending", false).toBool(); }
		void SetVulkanStartupPending(bool pending) { settings.setValue("settings/vulkan_startup_pending", pending); }
		void Sync();

		float GetZoomFactor() const;
		void SetZoomFactor(float factor);

		float GetPacketLossReportedMax() const;
		void SetPacketLossReportedMax(float reported_max);

		RegisteredHost GetAutoConnectHost() const;
		void SetAutoConnectHost(const QByteArray &mac);

		int GetAudioVolume() const;
		void SetAudioVolume(int volume);

		unsigned int GetAudioBufferSizeDefault() const;

		/**
		 * @return 0 if set to "automatic"
		 */
		unsigned int GetAudioBufferSizeRaw() const;

		/**
		 * @return actual size to be used, default value if GetAudioBufferSizeRaw() would return 0
		 */
		unsigned int GetAudioBufferSize() const;
		void SetAudioBufferSize(unsigned int size);
		
		QString GetAudioOutDevice() const;
		void SetAudioOutDevice(QString device_name);

		QString GetAudioInDevice() const;
		void SetAudioInDevice(QString device_name);

		uint GetWifiDroppedNotif() const;
		void SetWifiDroppedNotif(uint percent);

		bool GetPortGuessingEnabled() const;
		void SetPortGuessingEnabled(bool enabled);
		int GetPortGuessCount() const;
		void SetPortGuessCount(int count);
		int GetPortGuessSocketCount() const;
		void SetPortGuessSocketCount(int count);

		QString GetPsnAuthToken() const;
		void SetPsnAuthToken(QString auth_token);

		QString GetPsnRefreshToken() const;
		void SetPsnRefreshToken(QString refresh_token);

		QString GetPsnAuthTokenExpiry() const;
		void SetPsnAuthTokenExpiry(QString expiry_date);

		QString GetCurrentProfile() const;
		void SetCurrentProfile(QString profile);

		bool GetKeyboardEnabled() const;
		void SetKeyboardEnabled(bool enabled);

		/** Mouse and keyboard as a controller (keymouse.h) keeps its bindings and its way of aiming here, under "keymouse/". */
		QVariant GetKeyMouse(const QString &name, const QVariant &fallback = QVariant()) const;
		void SetKeyMouse(const QString &name, const QVariant &value);
		bool HasKeyMouse(const QString &name) const;

		bool GetMouseTouchEnabled() const;
		void SetMouseTouchEnabled(bool enabled);

		bool GetDpadTouchEnabled() const;
		void SetDpadTouchEnabled(bool enabled);

		uint16_t GetDpadTouchIncrement() const;
		void SetDpadTouchIncrement(uint16_t increment);

		uint GetDpadTouchShortcut1() const;
		void SetDpadTouchShortcut1(uint button);

		uint GetDpadTouchShortcut2() const;
		void SetDpadTouchShortcut2(uint button);

		uint GetDpadTouchShortcut3() const;
		void SetDpadTouchShortcut3(uint button);

		uint GetDpadTouchShortcut4() const;
		void SetDpadTouchShortcut4(uint button);

		bool GetStreamMenuEnabled() const;
		void SetStreamMenuEnabled(bool enabled);

		uint GetStreamMenuShortcut1() const;
		void SetStreamMenuShortcut1(uint button);

		uint GetStreamMenuShortcut2() const;
		void SetStreamMenuShortcut2(uint button);

		uint GetStreamMenuShortcut3() const;
		void SetStreamMenuShortcut3(uint button);

		uint GetStreamMenuShortcut4() const;
		void SetStreamMenuShortcut4(uint button);

		void DeleteProfile(QString profile);
		/**
		 * Gives a setting set another name, with everything in it. The set in use stays in use
		 * under the new name. False if `from` is not a set or `to` is taken.
		 */
		bool RenameProfile(const QString &from, const QString &to);
		/** What is in a set ("" for the default one): its consoles, PSN login and streamer mode. */
		QVariantMap ProfileSummary(const QString &profile);

		QString GetPsnAccountId() const;
		void SetPsnAccountId(QString account_id);

		QString GetTimeFormat() const     { return time_format; }

#if CHIAKI_GUI_ENABLE_SPEEX
		bool GetSpeechProcessingEnabled() const;
		int GetNoiseSuppressLevel() const;
		int GetEchoSuppressLevel() const;

		void SetSpeechProcessingEnabled(bool enabled);
		void SetNoiseSuppressLevel(int reduceby);
		void SetEchoSuppressLevel(int reduceby);
#endif

		ChiakiConnectVideoProfile GetVideoProfileLocalPS4();
		ChiakiConnectVideoProfile GetVideoProfileRemotePS4();
		ChiakiConnectVideoProfile GetVideoProfileLocalPS5();
		ChiakiConnectVideoProfile GetVideoProfileRemotePS5();

		DisconnectAction GetDisconnectAction();
		void SetDisconnectAction(DisconnectAction action);

		SuspendAction GetSuspendAction();
		void SetSuspendAction(SuspendAction action);

		PlaceboUpscaler GetPlaceboUpscaler() const;
		void SetPlaceboUpscaler(PlaceboUpscaler upscaler);

		PlaceboUpscaler GetPlaceboPlaneUpscaler() const;
		void SetPlaceboPlaneUpscaler(PlaceboUpscaler upscaler);
		
		PlaceboDownscaler GetPlaceboDownscaler() const;
		void SetPlaceboDownscaler(PlaceboDownscaler downscaler);

		PlaceboDownscaler GetPlaceboPlaneDownscaler() const;
		void SetPlaceboPlaneDownscaler(PlaceboDownscaler downscaler);

		PlaceboFrameMixer GetPlaceboFrameMixer() const;
		/**
		 * Not set yet: Blend where a frame mixer was chosen before there was this choice and was in effect
		 * (the frame queue chosen, as direct delivery skips the mixer), else Off: nobody's picture changes.
		 */
		SmoothMotion GetSmoothMotion() const
		{
			const QVariant v = settings.value("settings/smooth_motion");
			if (!v.isValid())
				return GetPlaceboFrameMixer() == PlaceboFrameMixer::None || GetDirectFrameMapping()
					? SmoothMotion::Off : SmoothMotion::Blend;
			return static_cast<SmoothMotion>(qBound(0, v.toInt(), 2));
		}
		void SetSmoothMotion(SmoothMotion m) { settings.setValue("settings/smooth_motion", static_cast<int>(m)); }
		bool GetDirectFrameMapping() const { return settings.value("settings/direct_frame_mapping", true).toBool(); }
		void SetDirectFrameMapping(bool enabled) { settings.setValue("settings/direct_frame_mapping", enabled); }
		void SetPlaceboFrameMixer(PlaceboFrameMixer frame_mixer);

		bool GetPlaceboDeinterlaceEnabled() const;
		void SetPlaceboDeinterlaceEnabled(bool enabled);
		PlaceboDeinterlacePreset GetPlaceboDeinterlacePreset() const;
		void SetPlaceboDeinterlacePreset(PlaceboDeinterlacePreset preset);
		PlaceboDeinterlaceAlgorithm GetPlaceboDeinterlaceAlgorithm() const;
		void SetPlaceboDeinterlaceAlgorithm(PlaceboDeinterlaceAlgorithm algorithm);
		bool GetPlaceboDeinterlaceSkipSpatial() const;
		void SetPlaceboDeinterlaceSkipSpatial(bool skip);
		QString GetPlaceboDeinterlacePresetValue() const;
		QString GetPlaceboDeinterlaceAlgorithmValue() const;

		float GetPlaceboAntiringingStrength() const;
		void SetPlaceboAntiringingStrength(float strength);

		bool GetPlaceboDebandEnabled() const;
		void SetPlaceboDebandEnabled(bool enabled);

		PlaceboDebandPreset GetPlaceboDebandPreset() const;
		void SetPlaceboDebandPreset(PlaceboDebandPreset preset);

		int GetPlaceboDebandIterations() const;
		void SetPlaceboDebandIterations(int iterations);

		float GetPlaceboDebandThreshold() const;
		void SetPlaceboDebandThreshold(float threshold);

		float GetPlaceboDebandRadius() const;
		void SetPlaceboDebandRadius(float radius);
		
		float GetPlaceboDebandGrain() const;
		void SetPlaceboDebandGrain(float grain);
		
		bool GetPlaceboSigmoidEnabled() const;
		void SetPlaceboSigmoidEnabled(bool enabled);

		PlaceboSigmoidPreset GetPlaceboSigmoidPreset() const;
		void SetPlaceboSigmoidPreset(PlaceboSigmoidPreset preset);
		
		float GetPlaceboSigmoidCenter() const;
		void SetPlaceboSigmoidCenter(float center);

		float GetPlaceboSigmoidSlope() const;
		void SetPlaceboSigmoidSlope(float slope);

		bool GetPlaceboColorAdjustmentEnabled() const;
		void SetPlaceboColorAdjustmentEnabled(bool enabled);

		PlaceboColorAdjustmentPreset GetPlaceboColorAdjustmentPreset() const;
		void SetPlaceboColorAdjustmentPreset(PlaceboColorAdjustmentPreset preset);

		float GetPlaceboColorAdjustmentBrightness() const;
		void SetPlaceboColorAdjustmentBrightness(float brightness);

		float GetPlaceboColorAdjustmentContrast() const;
		void SetPlaceboColorAdjustmentContrast(float contrast);

		float GetPlaceboColorAdjustmentSaturation() const;
		void SetPlaceboColorAdjustmentSaturation(float saturation);

		float GetPlaceboColorAdjustmentHue() const;
		void SetPlaceboColorAdjustmentHue(float hue);

		float GetPlaceboColorAdjustmentGamma() const;
		void SetPlaceboColorAdjustmentGamma(float gamma);

		float GetPlaceboColorAdjustmentTemperature() const;
		void SetPlaceboColorAdjustmentTemperature(float temperature);

		bool GetPlaceboPeakDetectionEnabled() const;
		void SetPlaceboPeakDetectionEnabled(bool enabled);

		PlaceboPeakDetectionPreset GetPlaceboPeakDetectionPreset() const;
		void SetPlaceboPeakDetectionPreset(PlaceboPeakDetectionPreset preset);

		float GetPlaceboPeakDetectionPeakSmoothingPeriod() const;
		void SetPlaceboPeakDetectionPeakSmoothingPeriod(float period);

		float GetPlaceboPeakDetectionSceneThresholdLow() const;
		void SetPlaceboPeakDetectionSceneThresholdLow(float threshold_low);

		float GetPlaceboPeakDetectionSceneThresholdHigh() const;
		void SetPlaceboPeakDetectionSceneThresholdHigh(float threshold_high);

		float GetPlaceboPeakDetectionPeakPercentile() const;
		void SetPlaceboPeakDetectionPeakPercentile(float percentile);

		float GetPlaceboPeakDetectionBlackCutoff() const;
		void SetPlaceboPeakDetectionBlackCutoff(float cutoff);

		bool GetPlaceboPeakDetectionAllowDelayedPeak() const;
		void SetPlaceboPeakDetectionAllowDelayedPeak(bool allowed);

		bool GetPlaceboColorMappingEnabled() const;
		void SetPlaceboColorMappingEnabled(bool enabled);

		PlaceboColorMappingPreset GetPlaceboColorMappingPreset() const;
		void SetPlaceboColorMappingPreset(PlaceboColorMappingPreset preset);

		PlaceboGamutMappingFunction GetPlaceboGamutMappingFunction() const;
		void SetPlaceboGamutMappingFunction(PlaceboGamutMappingFunction function);

		float GetPlaceboGamutMappingPerceptualDeadzone() const;
		void SetPlaceboGamutMappingPerceptualDeadzone(float deadzone);

		float GetPlaceboGamutMappingPerceptualStrength() const;
		void SetPlaceboGamutMappingPerceptualStrength(float strength);

		float GetPlaceboGamutMappingColorimetricGamma() const;
		void SetPlaceboGamutMappingColorimetricGamma(float gamma);

		float GetPlaceboGamutMappingSoftClipKnee() const;
		void SetPlaceboGamutMappingSoftClipKnee(float knee);

		float GetPlaceboGamutMappingSoftClipDesat() const;
		void SetPlaceboGamutMappingSoftClipDesat(float strength);

		int GetPlaceboGamutMappingLut3dSizeI() const;
		void SetPlaceboGamutMappingLut3dSizeI(int size);

		int GetPlaceboGamutMappingLut3dSizeC() const;
		void SetPlaceboGamutMappingLut3dSizeC(int size);

		int GetPlaceboGamutMappingLut3dSizeH() const;
		void SetPlaceboGamutMappingLut3dSizeH(int size);

		bool GetPlaceboGamutMappingLut3dTricubicEnabled() const;
		void SetPlaceboGamutMappingLut3dTricubicEnabled(bool enabled);

		bool GetPlaceboGamutMappingGamutExpansionEnabled() const;
		void SetPlaceboGamutMappingGamutExpansionEnabled(bool enabled);

		PlaceboToneMappingFunction GetPlaceboToneMappingFunction() const;
		void SetPlaceboToneMappingFunction(PlaceboToneMappingFunction function);

		float GetPlaceboToneMappingKneeAdaptation() const;
		void SetPlaceboToneMappingKneeAdaptation(float knee);

		float GetPlaceboToneMappingKneeMinimum() const;
		void SetPlaceboToneMappingKneeMinimum(float knee);

		float GetPlaceboToneMappingKneeMaximum() const;
		void SetPlaceboToneMappingKneeMaximum(float knee);

		float GetPlaceboToneMappingKneeDefault() const;
		void SetPlaceboToneMappingKneeDefault(float knee);

		float GetPlaceboToneMappingKneeOffset() const;
		void SetPlaceboToneMappingKneeOffset(float knee);

		float GetPlaceboToneMappingSlopeTuning() const;
		void SetPlaceboToneMappingSlopeTuning(float slope);

		float GetPlaceboToneMappingSlopeOffset() const;
		void SetPlaceboToneMappingSlopeOffset(float offset);

		float GetPlaceboToneMappingSplineContrast() const;
		void SetPlaceboToneMappingSplineContrast(float contrast);

		float GetPlaceboToneMappingReinhardContrast() const;
		void SetPlaceboToneMappingReinhardContrast(float contrast);

		float GetPlaceboToneMappingLinearKnee() const;
		void SetPlaceboToneMappingLinearKnee(float knee);

		float GetPlaceboToneMappingExposure() const;
		void SetPlaceboToneMappingExposure(float exposure);

		bool GetPlaceboToneMappingInverseToneMappingEnabled() const;
		void SetPlaceboToneMappingInverseToneMappingEnabled(bool enabled);

		PlaceboToneMappingMetadata GetPlaceboToneMappingMetadata() const;
		void SetPlaceboToneMappingMetadata(PlaceboToneMappingMetadata function);

		int GetPlaceboToneMappingToneLutSize() const;
		void SetPlaceboToneMappingToneLutSize(int size);

		float GetPlaceboToneMappingContrastRecovery() const;
		void SetPlaceboToneMappingContrastRecovery(float recovery);

		float GetPlaceboToneMappingContrastSmoothness() const;
		void SetPlaceboToneMappingContrastSmoothness(float smoothness);

		void PlaceboSettingsApply();

		QList<RegisteredHost> GetRegisteredHosts() const			{ return registered_hosts.values(); }
		void AddRegisteredHost(const RegisteredHost &host);
		void RemoveRegisteredHost(const HostMAC &mac);
		bool GetRegisteredHostRegistered(const HostMAC &mac) const	{ return registered_hosts.contains(mac); }
		RegisteredHost GetRegisteredHost(const HostMAC &mac) const	{ return registered_hosts[mac]; }
		QList<HiddenHost> GetHiddenHosts() const 					{ return hidden_hosts.values(); }
		void AddHiddenHost(const HiddenHost &host);
		void RemoveHiddenHost(const HostMAC &mac);
		bool GetHiddenHostHidden(const HostMAC &mac) const			{ return hidden_hosts.contains(mac); }
		HiddenHost GetHiddenHost(const HostMAC &mac) const 			{ return hidden_hosts[mac]; }
		bool GetNicknameRegisteredHostRegistered(const QString &nickname) const { return nickname_registered_hosts.contains(nickname); }
		RegisteredHost GetNicknameRegisteredHost(const QString &nickname) const { return nickname_registered_hosts[nickname]; }
		size_t GetPS4RegisteredHostsRegistered() const { return ps4s_registered; }
		QList<QString> GetProfiles() const                          { return profiles; }

		QList<ManualHost> GetManualHosts() const 					{ return manual_hosts.values(); }
		int SetManualHost(const ManualHost &host);
		void RemoveManualHost(int id);
		bool GetManualHostExists(int id)							{ return manual_hosts.contains(id); }
		ManualHost GetManualHost(int id) const						{ return manual_hosts[id]; }

		QMap<QString, QString> GetControllerMappings() const		{ return controller_mappings; }
		void SetControllerMapping(const QString &vidpid, const QString &mapping);
		void RemoveControllerMapping(const QString &vidpid);

		static QString GetChiakiControllerButtonName(int);
		/** The keys of before KeyMouse, one for each button: what it starts from the first time. */
		QMap<int, Qt::Key> GetControllerMapping();

	signals:
		void RegisteredHostsUpdated();
		void HiddenHostsUpdated();
		void ManualHostsUpdated();
		void GameComputersUpdated();
		void ControllerMappingsUpdated();
		void CurrentProfileChanged();
		void ProfilesUpdated();
		void PlaceboSettingsUpdated();
		/** A relay said another limit (SetCoPlayRelayMaxKbps()). */
		void CoPlayRelayLimitUpdated();
};

#endif // CHIAKI_SETTINGS_H
