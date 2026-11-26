// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_HOSTSERVICE_H
#define PSRPT_HOSTSERVICE_H

// psrpt-host's service (docs/game-computer.md): the game computer's side of the protocol
// (coplay::GameComputerServer), with the app's "This computer" source behind it: the picture
// and the sound of a window or a screen (PcCapture), and the players' virtual controllers
// (VirtualPads). One app plays at a time.

#include "hoststore.h"

#include <coplay/gamecomputer.h>

#include <QObject>
#include <QTimer>
#include <QVariantMap>

#include <array>
#include <atomic>
#include <memory>
#include <mutex>

class PcCapture;
class PcPortal;
class VirtualPads;
namespace PcSource { struct Target; }

class HostService : public QObject
{
	Q_OBJECT

	public:
		explicit HostService(HostStore *store, QObject *parent = nullptr);
		~HostService() override;

		bool Start(QString *error);
		void Stop();
		/** Logs what the players press (psrpt-host run --verbose). */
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
		std::shared_ptr<PcPortal> portal;
		int portal_fd = -1;
		QString pads_problem;
		QString game;
		QString title;
		/** What is shared (PcSource::Target::ToMap()), for finding its game. */
		QVariantMap shared_target;
		QString app_name;
		coplay::GameComputerId app_id{};
		int width = 0, height = 0, fps = 60;
		int pad_count = 0;
		/** Counts sessions, so that a late answer of the system's screen sharing is for this one. */
		int session_number = 0;
		std::mutex pads_mutex;
		bool verbose = false;
		std::array<uint32_t, 4> logged_buttons{};
		QTimer game_timer;
		QTimer pin_timer;
		QString pin_shown;

		void StartSession(const coplay::GcPairedApp &app, const coplay::GcHello &hello);
		void StartCapture(const PcSource::Target &target, const coplay::GcHello &hello, int session);
		void EndSession(const QString &why);
		void StopCapture();
		void CheckGame();
		coplay::GcStatus Status() const;
		void ShowPin(const QString &app_name);
		void CheckPin();
		void Log(const QString &line) const;
};

#endif // PSRPT_HOSTSERVICE_H
