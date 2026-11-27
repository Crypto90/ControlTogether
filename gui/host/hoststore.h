// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_HOSTSTORE_H
#define PSRPT_HOSTSTORE_H

// What controltogether-host keeps (docs/game-computer.md), in one folder of the user's:
//
//   host.json   its id, and the name, kind, port and updates it was given (`controltogether-host set`)
//   apps.json   the paired apps: id, name, pair key, when paired, when last seen
//   pin.json    the PIN that is up for pairing, until when, and the tries it has left
//   host.pid    the running service's process id
//
// The service and the commands (`controltogether-host pair`, `apps remove`) are separate programs that
// read and write the same files; each change is written whole (QSaveFile) under a lock file.

#include <coplay/gamecomputer.h>

#include <QDateTime>
#include <QList>
#include <QString>

class HostStore
{
	public:
		/** Linux ~/.config/psrpt-host, macOS ~/Library/Application Support/psrpt-host, Windows %APPDATA%\psrpt-host (named as before 0.9.0); PSRPT_HOST_DIR instead if set. */
		static QString DefaultDir();

		explicit HostStore(const QString &dir = DefaultDir());
		QString Dir() const { return dir; }

		struct Settings
		{
			coplay::GameComputerId id{};
			/** Empty: the computer's own name. */
			QString name;
			/** Empty: found by itself (HostSystem::DetectKind()). */
			QString kind;
			quint16 port = coplay::kGameComputerPort;
			/** Linux: what the system's screen sharing shares again without asking. */
			QString portal_token;
			/** The picture's height and frame rate when the app leaves it to the game computer. */
			int height = 1080;
			int fps = 60;
			/** Its own download (Linux, SteamOS) updates itself; `controltogether-host set updates off` stops that. */
			bool updates = true;
		};
		/** Makes the id on the first call and keeps it. */
		Settings LoadSettings() const;
		bool SaveSettings(const Settings &settings) const;

		struct App
		{
			coplay::GameComputerId id{};
			QString name;
			coplay::Key key{};
			QDateTime paired;
			QDateTime last_seen;
		};
		QList<App> LoadApps() const;
		bool SaveApps(const QList<App> &apps) const;
		/** Adds or replaces (the same app pairing again). */
		bool AddApp(const App &app) const;
		/** By its number in the list (1 first) or its name; how many went. */
		int RemoveApps(const QString &which) const;
		void Seen(const coplay::GameComputerId &id) const;
		/** When apps.json last changed, to read it again only then. */
		QDateTime AppsChanged() const;

		struct Pin
		{
			QString pin;
			qint64 expires = 0; // seconds since 1970
			int tries = 0;
			bool Valid(qint64 now) const { return !pin.isEmpty() && now < expires && tries > 0; }
		};
		/** The PIN that is up and still valid, opening one (for `seconds`) if none is. */
		Pin OpenPin(int seconds, bool *opened) const;
		/** The PIN that is up, as it is (also one that ran out). */
		bool LoadPin(Pin &pin) const;
		/**
		 * Takes one try of the PIN that is up; false if none is up, with `no_tries` when it
		 * has used them all.
		 */
		bool TakePinTry(QString &pin, bool &no_tries) const;
		void ClearPin() const;

		/** The running service's process id, 0 if none (or it is gone). */
		qint64 RunningPid() const;
		void WritePid() const;
		void ClearPid() const;

		/** How many tries a PIN has, and how long it lasts. */
		static constexpr int kPinTries = 5;
		static constexpr int kPinSeconds = 300;

	private:
		QString dir;
		QString PathOf(const char *name) const;
		bool WriteJson(const char *name, const QByteArray &json) const;
};

#endif // PSRPT_HOSTSTORE_H
