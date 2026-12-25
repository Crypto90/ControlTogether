// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_GAMECOMPUTERSETUP_H
#define CHIAKI_GAMECOMPUTERSETUP_H

#include <QObject>
#include <QStringList>
#include <QVariantMap>

#include <functional>
#include <memory>

class QProcess;
class QTimer;

namespace coplay { class OpenAppAnswerer; }

/**
 * This computer as a game computer (docs/game-computer.md), from the app: Settings › Game computer
 * and the start page's card. It runs the controltogether-host that comes with the app (next to the app's
 * program: in the Mac's bundle, the Windows folder, the AppImage) for what it knows and does:
 * `status --json`, `install`, `uninstall`, `apps remove`, `set updates`, `pair`.
 *
 * While this computer is no game computer, the open app answers the apps that look for game
 * computers ("the app is open here", coplay::OpenAppAnswerer), so that they can say how to make it
 * one. It gives the port up to controltogether-host, and does so on Linux by itself; on Windows and a Mac
 * only when switched on (their firewalls would ask about it the first time the app opens).
 */
class GameComputerSetup : public QObject
{
	Q_OBJECT
	/** controltogether-host is next to the app's program: the app can make this computer a game computer. */
	Q_PROPERTY(bool available READ available CONSTANT)
	/** controltogether-host is being asked or is doing something (install, uninstall, ...). */
	Q_PROPERTY(bool busy READ busy NOTIFY changed)
	/** What controltogether-host said last (its `status --json`), known once it answered. */
	Q_PROPERTY(bool known READ known NOTIFY changed)
	Q_PROPERTY(QVariantMap status READ status NOTIFY changed)
	/** It starts with the login: this computer is a game computer. */
	Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
	/** What the last switch, removal or change did or why not, in words; empty when nothing to say. */
	Q_PROPERTY(QString message READ message NOTIFY changed)
	/** The PIN for pairing that showPin() opened, in controltogether-host's words, and how it ended; empty before. */
	Q_PROPERTY(QString pinText READ pinText NOTIFY changed)
	/** That PIN is up: not used yet, nor run out. */
	Q_PROPERTY(bool pinUp READ pinUp NOTIFY changed)
	/** The open app answers searches right now. */
	Q_PROPERTY(bool answering READ answering NOTIFY changed)
	/** Whether the open app answers searches while this computer is no game computer. */
	Q_PROPERTY(bool answerSearches READ answerSearches WRITE setAnswerSearches NOTIFY changed)
	/** The start page's card "Play on this computer from your other devices?" shows. */
	Q_PROPERTY(bool showHint READ showHint NOTIFY changed)
	/** "linux", "windows" or "macos". */
	Q_PROPERTY(QString system READ system CONSTANT)
	Q_PROPERTY(bool steamOs READ steamOs CONSTANT)
	/** The one command that installs controltogether-host's own download on SteamOS and Linux. */
	Q_PROPERTY(QString installCommand READ installCommand CONSTANT)

	public:
		explicit GameComputerSetup(QObject *parent = nullptr);
		~GameComputerSetup() override;

		/** Where controltogether-host is (next to the app's program), "" if it is not there. */
		static QString Program();
		/** This app's id in its answers to searches, so that it does not list itself (32 hex, made once). */
		static QString OpenAppId();
		static QString InstallCommandText();

		bool available() const;
		bool busy() const { return running > 0; }
		bool known() const { return !status_.isEmpty(); }
		QVariantMap status() const { return status_; }
		bool enabled() const { return status_.value(QStringLiteral("installed")).toBool(); }
		QString message() const { return message_; }
		QString pinText() const { return pin_text_; }
		bool pinUp() const { return pairing != nullptr; }
		bool answering() const;
		bool answerSearches() const;
		void setAnswerSearches(bool on);
		bool showHint() const;
		QString system() const;
		bool steamOs() const;
		QString installCommand() const { return InstallCommandText(); }

		/** Asks controltogether-host again what it knows. */
		Q_INVOKABLE void refresh();
		/** Makes this computer a game computer (controltogether-host install), or no longer (uninstall). */
		Q_INVOKABLE void setEnabled(bool on);
		/** Removes the paired app at this place of status.apps (0 first). */
		Q_INVOKABLE void removeApp(int index);
		Q_INVOKABLE void setUpdates(bool on);
		/** A PIN for pairing at once, also after too many wrong ones (controltogether-host pair), until it is used. */
		Q_INVOKABLE void showPin();
		/** The start page's card goes for good. */
		Q_INVOKABLE void dismissHint();
		Q_INVOKABLE void copy(const QString &text);

	signals:
		void changed();

	private:
		void Run(const QStringList &args, std::function<void(int, const QString &, const QString &)> done);
		/** Starts or stops answering searches as things are now. */
		void UpdateAnswering();
		void StopAnswering();

		QVariantMap status_;
		QString message_;
		int running = 0;
		QString pin_text_;
		/** controltogether-host pair, while its PIN is up. */
		QProcess *pairing = nullptr;
		std::unique_ptr<coplay::OpenAppAnswerer> answerer;
		QTimer *timer = nullptr;
};

#endif // CHIAKI_GAMECOMPUTERSETUP_H
