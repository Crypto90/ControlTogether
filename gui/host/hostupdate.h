// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_HOSTUPDATE_H
#define PSRPT_HOSTUPDATE_H

// controltogether-host updating itself (docs/game-computer.md): only its own download on Linux and
// SteamOS (controltogether-host-<version>-linux-<cpu>.AppImage, kept at
// ~/.local/share/psrpt-host/psrpt-host.AppImage). It asks GitHub for the latest release, as the
// app does (gui/src/qmlbackend_update.cpp), and takes the same rules (appupdate.h): only the
// project's own release files over https, the release's sum (its digest and the .sha256 next to
// the file) has to match, and PSRPT_UPDATE_CHECK_URL may point at a server on this computer for
// trying it. The new file takes the old one's place in one step; the service then starts anew
// (HostService), never while an app plays on it.
//
// A controltogether-host that came with the app (Windows, a Mac, the app's AppImage) does not update
// itself: the app's own update brings the new one.

#include <QCryptographicHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QSaveFile>
#include <QUrl>

#include <functional>
#include <memory>

class QNetworkReply;

class HostUpdater : public QObject
{
	Q_OBJECT

	public:
		enum Result
		{
			/** A newer version is in place now. */
			Updated,
			/** This is the newest version. */
			Newest,
			/** A newer version is out, but an app plays: nothing was downloaded. */
			Busy,
			Failed
		};

		explicit HostUpdater(QObject *parent = nullptr);
		~HostUpdater() override;

		/**
		 * The AppImage this controltogether-host may replace with a newer one: its own download, at the
		 * place where it stays (HostSystem::OwnDownloadPath()), where it can write. "" otherwise.
		 */
		static QString OwnAppImage();
		/** Why it does not update itself, in a sentence or two; "" if it does. */
		static QString WhyNot();
		/**
		 * Where it came with the app's AppImage (Linux, SteamOS): that AppImage, which the app's
		 * newest release may take the place of while the app does not run (a running app updates
		 * itself, appupdatesocket.h). "" elsewhere, or where it cannot be written.
		 */
		static QString AppAppImage();
		/** How often the service looks for a newer version. */
		static constexpr int kEveryHours = 6;

		/**
		 * Looks for a newer release and puts it in place. `busy` is asked before the download and
		 * while it runs: while an app plays, nothing is downloaded (Busy).
		 */
		void Check(std::function<bool()> busy = {});
		/**
		 * As Check, for the app's AppImage it came with (AppAppImage): the app's file of the newest
		 * release takes its place under its own name, so that the service, a Steam shortcut and the
		 * menu still find it; the service starts anew from it once nobody plays (its file changed).
		 */
		void CheckApp(std::function<bool()> busy = {});
		bool Working() const { return working; }

	signals:
		/**
		 * The check is over. `version` is the newer one (Updated, Busy) or this one (Newest);
		 * `text` says what happened, in a sentence.
		 */
		void finished(int result, const QString &version, const QString &text);

	private:
		void Answered(QNetworkReply *answer);
		void Download();
		void Downloaded(QNetworkReply *download);
		void Verify(const QByteArray &published);
		void Finish(Result result, const QString &version, const QString &text);

		QNetworkAccessManager network;
		QPointer<QNetworkReply> reply;
		std::function<bool()> busy;
		bool working = false;
		/** CheckApp: the app's AppImage, not its own. */
		bool for_app = false;
		/** Followed besides the project's releases (PSRPT_UPDATE_CHECK_URL on this computer); "" otherwise. */
		QString also;
		QString latest;
		QString asset_name;
		QUrl asset_url;
		QUrl sums_url;
		QString asset_digest;
		qint64 asset_size = 0;
		std::unique_ptr<QSaveFile> file;
		QCryptographicHash hash{QCryptographicHash::Sha256};
		QString file_sum;
};

#endif // PSRPT_HOSTUPDATE_H
