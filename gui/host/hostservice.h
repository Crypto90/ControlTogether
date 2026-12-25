// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_HOSTSERVICE_H
#define PSRPT_HOSTSERVICE_H

// controltogether-host's service (docs/game-computer.md): the game computer's side of the protocol
// (coplay::GameComputerServer), with the app's "This computer" source behind it: the picture
// and the sound of a window or a screen (PcCapture), and the players' virtual controllers
// (VirtualPads). One app plays at a time.

#include "hoststore.h"
#include "pcsource.h"

#include <coplay/gamecomputer.h>

#include <QDateTime>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

#include <array>
#include <atomic>
#include <memory>
#include <mutex>

class HostUpdater;
class VirtualPads;
class PcVirtualMic;
namespace HostDisplay { class Matcher; }

class HostService : public QObject
{
	Q_OBJECT

	public:
		explicit HostService(HostStore *store, QObject *parent = nullptr);
		~HostService() override;

		bool Start(QString *error);
		void Stop();
		/** Logs what the players press (controltogether-host run --verbose). */
		void SetVerbose(bool on) { verbose = on; }

	private:
		HostStore *store;
		HostStore::Settings settings;
		coplay::GameComputerInfo info;
		std::unique_ptr<coplay::GameComputerServer> server;

		/** The paired apps as the network thread sees them, read again when the file changes. */
		std::mutex apps_mutex;
		QList<HostStore::App> apps;
		QDateTime apps_changed;
		QTimer apps_timer;
		void ReloadApps();

		// The session, on this (the main) thread
		std::unique_ptr<PcCapture> capture;
		std::unique_ptr<VirtualPads> pads;
		/** Remote desktop (docs/remote-desktop.md): the app's guest controls this computer; made when first used. */
		std::unique_ptr<class PcInput> desktop_input;
		void Desktop(const coplay::KeyMouseState &state, int wheel_y, int wheel_x, bool gone);
		std::shared_ptr<PcPortal> portal;
		/** The portal's question that has no answer yet (a number per question), 0 if none. */
		int portal_asking = 0;
		int portal_questions = 0;
		int portal_fd = -1;
		/** The stream the system's screen sharing gave, on portal_fd's PipeWire. */
		quint32 portal_node = 0;
		QString pads_problem;
		QString game;
		QString title;
		/** What is shared (PcSource::Target::ToMap()), for finding its game. */
		QVariantMap shared_target;
		QString app_name;
		coplay::GameComputerId app_id{};
		int width = 0, height = 0, fps = 60;
		int pad_count = 0;
		/** What each player holds, as the app says it (coplay::GcPadKind each); with pads_mutex. */
		std::vector<uint8_t> pad_kinds;
		/** What the controllers were last plugged in for (what was asked, not what came); with pads_mutex. */
		std::vector<uint8_t> plugged_for;
		/** Why a player who holds a PlayStation controller got an Xbox controller here; with the status. */
		QString pads_note;
		/** What this game computer can do with controllers, power and Steam's games (coplay::GcFeature bits), in its status. */
		static uint32_t ControllerFeatures();
		/** The app asks to sleep, restart or shut down this computer (a coplay::GcPowerAction). */
		void Power(uint32_t request, uint8_t action);
		/** One is under way: the session has ended, the system is asked in a moment. */
		bool powering = false;
		/** The app asks for Steam's games, Big Picture or a game (a coplay::GcLaunchOp). */
		void Launch(uint32_t request, uint8_t op, uint32_t appid);
		/** Counts sessions, so that a late answer of the system's screen sharing is for this one. */
		int session_number = 0;
		std::mutex pads_mutex;
		bool verbose = false;
		std::array<uint32_t, 4> logged_buttons{};
		QTimer game_timer;
		/**
		 * Game Mode on Linux: whether Steam's own screens have the input (GcStatus::steam_menu),
		 * from a watching program (HostSystem::WatchSteamMenu) that runs while a session does.
		 */
		bool steam_menu = false;
		class QProcess *steam_menu_watch = nullptr;
		/** Starts the watching program where Game Mode runs and it does not yet; stops it elsewhere. */
		void WatchSteamMenu();
		void StopWatchingSteamMenu();
		/** The adapters that wake it (HostSystem::WakeMacs), as the search answers say them. */
		QTimer wake_timer;
		QStringList wake_said;
		QTimer pin_timer;
		QString pin_shown;
		/** The PIN an app was last told about (its card comes once, however often apps ask); network thread only. */
		QString pin_told;
		/** Until when an app was told to wait for a PIN (the log says it once); network thread only. */
		qint64 pin_wait_told = 0;

		void StartSession(const coplay::GcPairedApp &app, const coplay::GcHello &hello);
		/** Linux: the system's screen sharing for a session; `again` after it was restarted once. */
		void StartPortal(const PcSource::Target &target, const coplay::GcHello &hello, int session, bool again);
		/**
		 * Asks the system's screen sharing (after restarting it where it has another desktop's
		 * settings: false then, ask again in a moment). `on_screen` runs when it takes longer than
		 * sharing what it shared before: it asks on this computer's screen.
		 */
		bool AskPortal(const QString &token, std::function<void()> on_screen,
			std::function<void(const PcPortal::Stream &stream, const QString &error)> done);
		/** Matches the screen to the picture first where the app asks (and it can), then OpenPicture(). */
		void StartCapture(const PcSource::Target &target, const coplay::GcHello &hello, int session);
		void OpenPicture(const PcSource::Target &target, const coplay::GcHello &hello, int session);
		/**
		 * The players' virtual controllers for a session (none to watch, or for a capture device);
		 * `count` how many are plugged in at once. Without the driver or uinput null, with pads_problem.
		 */
		std::unique_ptr<VirtualPads> OpenPads(const coplay::GcHello &hello, bool for_device, int *count);
		/**
		 * The controllers only (coplay::kGcFeaturePadsOnly, controltogether-pad): the players' controllers
		 * and the session, without a picture, sound or the system's screen sharing; its screen stays.
		 */
		void StartPadsOnly(const coplay::GcHello &hello, int session);
		/** A session of the controllers only runs (StartPadsOnly), until StopCapture(). */
		bool pads_only = false;
		/**
		 * Why the picture could not start, for the app: that this computer's screen is off where it
		 * is (HostDisplay::ScreensNow()), else `text`.
		 */
		std::string CannotShareText(const QString &text) const;
		/**
		 * The picture and sound of a target for the session, started; null with *error if it cannot.
		 * `restart`: after switching modes, in the codec the session has (the app's decoder stays with it).
		 */
		std::unique_ptr<PcCapture> NewCapture(const PcSource::Target &target, const coplay::GcHello &hello, int session,
			std::string *error, bool restart = false);

		// What it can do beyond H.264 SDR (docs/game-computer.md): GcStatus::features
		/** Its encoders' HEVC and AV1, HDR where it also captures HDR, its microphone: found once at start. */
		uint32_t own_features = 0;
		/** Whether it can set its screen's mode now (not in Steam's Game Mode): found at each session's start. */
		bool display_possible = false;
		/** What the status says it can do now of these (with ControllerFeatures(): GcStatus::features). */
		uint32_t MediaFeatures() const;
		/** The session's codec (the Welcome's) and whether it is HDR10 now. */
		coplay::VideoCodec session_codec = coplay::VideoCodec::H264;
		/** HDR10's metadata for the app, where the picture is HDR. */
		void SendHdrMeta(const PcSource::Target &target);
		/** The players' microphone (PcVirtualMic), while an app that sends one plays. */
		std::unique_ptr<PcVirtualMic> mic;
		mutable std::mutex mic_mutex;
		/** Its screen set to the picture (HostDisplay), and put back. */
		std::unique_ptr<HostDisplay::Matcher> display;
		/** Why it could not put the screen back, said once. */
		QString display_restore_said;
		void RestoreDisplay(const QString &when);

		// Switching between Game Mode and Desktop Mode (Linux): the session and the players'
		// controllers stay, the picture follows the mode that comes
		/**
		 * What the app asked for when the session started: its picture's size, frame rate, bit rate
		 * (the bit rate it asked for since, from 1.0.0: a picture started anew after a switch starts there).
		 */
		coplay::GcHello session_hello;
		/** The encoder's bit rate and a picture's time in it, told to the app each second (coplay::GcStats). */
		QTimer encoder_timer;
		/** What is shared now. */
		PcSource::Target current_target;
		QTimer follow_timer;
		int follow_session = 0;
		qint64 follow_started_ms = 0;
		qint64 follow_retry_ms = 0;
		/** Why the desktop is not asked yet, said once each (PcPortal::DesktopReady). */
		QString follow_waits_for;
		/** The kind shared before the switch ("node": Game Mode, "portal": the desktop). */
		QString follow_from;
		/** coplay::GcSwitching, for the status: the app shows its switching screen meanwhile. */
		uint8_t switching = 0;
		/** Whether a picture's end looks like the switch of a mode: then FollowMode() instead of the end. */
		bool ModeSwitched(const QString &why) const;
		/** `again`: Game Mode's picture was not offered yet after a switch; once more a moment later. */
		void FollowMode(int session, const QString &why, bool again = false);
		/** When the picture came back after a switch (RestartPicture); 0 if not after a switch. */
		qint64 follow_picture_ms = 0;
		void FollowTick();
		/**
		 * The app asks for Game Mode or Desktop Mode (a coplay::GcMode): SteamOS's switch command,
		 * the switching screen at once, and the picture follows the mode that comes (FollowMode).
		 */
		void SwitchMode(uint8_t mode);
		void RunModeSwitch(QList<QStringList> commands, int session, QStringList failed);
		/** The switch the app asked for (a coplay::GcMode) is on its way since then; 0 if none. */
		uint8_t mode_switch_to = 0;
		qint64 mode_switch_ms = 0;
		QString title_before_switch;
		uint8_t switching_before_switch = 0;
		void RestartPicture(const PcSource::Target &target, int session);
		void EndSession(const QString &why);
		void StopCapture();
		void CheckGame();
		coplay::GcStatus Status() const;
		void ShowPin(const QString &app_name);
		void CheckPin();
		/** A PIN's last try was taken a moment ago: says so in the log, unless it was the right one. */
		void PinUsedUp();
		void Log(const QString &line) const;

		/** An app plays on it (or waits for its picture), or a PIN is up for pairing. */
		bool Busy() const;

		// A newer version of itself (hostupdate.h): its own download looks for one now and then,
		// and when a paired app asks; put in place only while nobody plays
		std::unique_ptr<HostUpdater> updater;
		/** The download it may replace; "" if it does not update itself. Read on the network thread too. */
		QString own_appimage;
		QTimer update_timer;
		/** A check that waits until nobody plays. */
		bool update_waits = false;
		/** The version put in place, which it starts anew as: no second download meanwhile. */
		QString updated_to;
		void CheckUpdate(bool asked);
		void UpdateFinished(int result, const QString &version, const QString &text);

		// Where it came with the app: a paired app's Update updates the app here (docs/game-computer.md).
		// The app, where it runs, does it itself (appupdatesocket.h); where it does not, on Linux the
		// app's AppImage is replaced here (HostUpdater::CheckApp), on Windows and a Mac the app is
		// started in the tray for it. Only once nobody plays.
		void UpdateTheApp();
		/** Tells the app here to update itself; false if no app answers. */
		static bool AskAppToUpdate(bool quit_if_nothing);
		bool app_update_waits = false;
		/** The app was started for it: it is asked again until it answers. */
		QTimer app_update_timer;
		int app_update_tries = 0;

		// Starting anew when its program was replaced (an update of the app or of itself), as the
		// service it was installed as, once nobody plays
		QString start_program;
		QString start_identity;
		QDateTime started;
		QTimer restart_timer;
		bool told_replaced = false;
		void CheckRestart();
};

#endif // PSRPT_HOSTSERVICE_H
