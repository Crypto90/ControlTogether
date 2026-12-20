// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_GLOBALHOTKEY_H
#define PSRPT_GLOBALHOTKEY_H

// A key the system hands to the app while another program is in front (from 1.0.1): the key that
// shows or hides the statistics while sharing this computer, whose game is in front then, not the
// app (issue #12), and the key that saves a clip (from 1.4.0), which a Stream Deck may press. Windows: RegisterHotKey; macOS: Carbon's RegisterEventHotKey (no permission
// needed). Elsewhere it does nothing and the key works in the app's window only. While it is taken,
// no other program gets that key.

#include <QObject>
#include <QString>

class GlobalHotkey : public QObject
{
	Q_OBJECT

	public:
		explicit GlobalHotkey(QObject *parent = nullptr);
		~GlobalHotkey() override;

		/** Whether this system lets the app take a key while another program is in front. */
		static bool Supported();

		/**
		 * Takes this key from the system (QKeySequence's portable text: "Ctrl+Shift+S", Ctrl being ⌘
		 * on a Mac); empty lets go of it. Letters, digits and F1 to F24 (a Mac: F20) with Ctrl, Shift, Alt and Meta.
		 * @return false where the system refused (another program has it) or cannot
		 */
		bool Set(const QString &key);
		QString Key() const { return key; }

	signals:
		void pressed();

	private:
		struct Private;
		Private *d = nullptr;
		QString key;

		void Release();
};

#endif // PSRPT_GLOBALHOTKEY_H
