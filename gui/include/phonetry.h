// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_PHONETRY_H
#define CHIAKI_PHONETRY_H

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <memory>

class CoPlayPortMapping;
class Settings;
namespace coplay {
class TryRoom;
}

/**
 * "Try it with your phone" (coplay/tryroom.h) for the pages: a small room of its own with a test
 * picture, which the user's phone joins as a friend would (PhoneTryDialog.qml). It uses the ports,
 * the relay and the servers a session would use, has the router open the ports as a session does,
 * and is gone when the box closes. Never beside a session: that one has the ports.
 */
class PhoneTry : public QObject
{
	Q_OBJECT
	/** This can be tried here: friends may join in a browser, and the meeting point is on. */
	Q_PROPERTY(bool possible READ possible NOTIFY changed)
	Q_PROPERTY(bool running READ running NOTIFY changed)
	/** The link to open on the phone, and its QR code ("0101…" a row); empty until the room is open. */
	Q_PROPERTY(QString link READ link NOTIFY changed)
	Q_PROPERTY(QVariantList qr READ qr NOTIFY changed)
	/** What the box says: kind, title, text, steps ([{title, text}]), checks ([{text, done}]). */
	Q_PROPERTY(QVariantMap card READ card NOTIFY changed)
	/** Why it could not start; empty while all is well. */
	Q_PROPERTY(QString problem READ problem NOTIFY changed)

	public:
		explicit PhoneTry(QObject *parent = nullptr);
		~PhoneTry() override;

		/** The settings in use now (a profile switch brings others). */
		void SetSettings(Settings *settings);

		bool possible() const;
		bool running() const { return room != nullptr; }
		QString link() const;
		QVariantList qr() const { return qr_rows; }
		QVariantMap card() const { return card_map; }
		QString problem() const { return problem_text; }

		Q_INVOKABLE void start();
		Q_INVOKABLE void stop();
		Q_INVOKABLE void copyLink();

	signals:
		void changed();

	private:
		void Refresh();

		Settings *settings = nullptr;
		std::unique_ptr<coplay::TryRoom> room;
		std::unique_ptr<CoPlayPortMapping> ports;
		/** News of a room that is gone means nothing to the next one. */
		quint64 generation = 0;
		QString link_text;
		QVariantList qr_rows;
		QVariantMap card_map;
		QString problem_text;
};

#endif // CHIAKI_PHONETRY_H
