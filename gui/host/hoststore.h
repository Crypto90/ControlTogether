// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_HOSTSTORE_H
#define PSRPT_HOSTSTORE_H

// What controltogether-host keeps (docs/game-computer.md), in one folder of the user's:
//
//   host.json   its id, and the name, kind, port and updates it was given (`controltogether-host set`)
//   apps.json   the paired apps: id, name, pair key, when paired, when last seen
//   pin.json    the PIN that is up for pairing, until when, the tries it has left, and the last day's
//               PINs and tries (when each was)
//   host.pid    the running service's process id
//
// The service and the commands (`controltogether-host pair`, `apps remove`) are separate programs that
// read and write the same files; each change is written whole (QSaveFile) under a lock file.

#include <coplay/gamecomputer.h>

#include <QDateTime>
#include <QList>
#include <QMap>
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
			/** Apps on any network may pair, not only those in this one (coplay::GcMayPairFrom). */
			bool pair_anywhere = false;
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
			/** How many tries each address took of it. */
			QMap<QString, int> by;
			/**
			 * When each try of the last day was taken (seconds since 1970, oldest first), of this PIN and
			 * of those before it. A pairing, and `controltogether-host pair`, start it anew.
			 */
			QList<qint64> taken;
			/** As `taken`, when each PIN of the last day opened that an app asked for and nobody tried. */
			QList<qint64> untried;
			bool Valid(qint64 now) const { return !pin.isEmpty() && now < expires && tries > 0; }
			/** How many seconds an app that asks has to wait for a new PIN; 0: none. */
			qint64 Wait(qint64 now) const;
		};
		/**
		 * The PIN that is up and still valid, for an app that asks, opening one (for `seconds`) if none
		 * is. After too many wrong tries, or PINs that nobody typed, it opens none for a while: what comes
		 * back is not Valid() then, and nothing was written.
		 */
		Pin OpenPin(int seconds, bool *opened) const;
		/**
		 * The PIN for who sits at this computer (`controltogether-host pair`): at once, whatever was
		 * tried before, which is forgotten; `wrong` says how many tries that were.
		 */
		Pin OpenPinHere(int seconds, int *wrong = nullptr) const;
		/** The PIN that is up, as it is (also one that ran out). */
		bool LoadPin(Pin &pin) const;
		/**
		 * Takes one try of the PIN that is up for `who` (an address); false if none is up, with
		 * `no_tries` when it, or who asks, has used them all. `now_up`: the PIN after it.
		 */
		bool TakePinTry(const QString &who, QString &pin, bool &no_tries, Pin *now_up = nullptr) const;
		void ClearPin() const;

		/** The running service's process id, 0 if none (or it is gone). */
		qint64 RunningPid() const;
		void WritePid() const;
		void ClearPid() const;

		/** How many tries a PIN has, and how long it lasts. */
		static constexpr int kPinTries = 5;
		static constexpr int kPinSeconds = 300;
		/**
		 * One opened at this computer has kPinTries for each address, and this many in all: a stranger
		 * who uses up theirs leaves the owner's app its own.
		 */
		static constexpr int kPinTriesHere = 25;
		/** So many tries in a day, over all PINs that apps asked for. */
		static constexpr int kPinTriesDay = 30;
		/** So many PINs that apps ask for and nobody types; then one an hour, so that no card stands on the screen for good. */
		static constexpr int kPinsUntried = 4;

	private:
		QString dir;
		QString PathOf(const char *name) const;
		bool WriteJson(const char *name, const QByteArray &json) const;
		/** Whether `who` can take a try of the PIN that is up (read into `pin`). */
		bool HasPinTry(const QString &who, Pin &pin, bool &no_tries) const;
		/** A new PIN with these tries, up and written; empty if it could not be written. */
		void NewPin(Pin &pin, int seconds, int tries) const;
};

#endif // PSRPT_HOSTSTORE_H
