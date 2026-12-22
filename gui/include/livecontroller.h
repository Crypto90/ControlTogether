// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_LIVECONTROLLER_H
#define CHIAKI_LIVECONTROLLER_H

#include <QObject>
#include <QPointer>
#include <QQmlPropertyMap>
#include <QSet>
#include <QSize>
#include <QTimer>
#include <QVariantMap>

class Settings;
class StreamSession;
namespace live
{
struct Place;
}

/**
 * Going live, as the app shows it (Chiaki.live): the settings of the Live streaming
 * page, the stream key, "Go live" and "Stop" in the stream menu, and the numbers
 * while it runs. The work is done by live::Engine (livestream.h).
 *
 * Settings live in "live/<key>" of the configuration file, offered to QML as a
 * property map: read and bind with `values.quality`, change with `set()`. The stream
 * key never goes there; it is kept in the system's password store (keystore.h).
 */
class LiveController : public QObject
{
	Q_OBJECT
	Q_PROPERTY(QObject *values READ valuesObject CONSTANT)
	/**
	 * Where the stream goes, in the player's order: { id, service ("twitch", "youtube", "tiktok", "other"), name,
	 * on, shape ("wide", "upright"), server, keySaved, keyAt (when, ms), missing (what it still needs, in words) }.
	 */
	Q_PROPERTY(QVariantList places READ places NOTIFY placesChanged)
	/** Of each place by its id while live: { state, error, kbps, seconds, dropped, reconnects }. */
	Q_PROPERTY(QVariantMap placeStates READ placeStates NOTIFY statsChanged)
	/** A picture a place that is switched on takes: "wide" and "upright". */
	Q_PROPERTY(bool wide READ wide NOTIFY placesChanged)
	Q_PROPERTY(bool upright READ upright NOTIFY placesChanged)
	/** Whether one of the places takes the upright picture, on or off now: only then alerts ask where to show. */
	Q_PROPERTY(bool knowsUpright READ knowsUpright NOTIFY placesChanged)
	/** What all places switched on take together, kbit/s with the sound. */
	Q_PROPERTY(int upload READ upload NOTIFY placesChanged)
	/** Where the key is kept ("the macOS keychain"); empty: in memory until the app quits. */
	Q_PROPERTY(QString keyStore READ keyStore CONSTANT)
	/** "off", "connecting", "live", "reconnecting" or "failed". */
	Q_PROPERTY(QString state READ state NOTIFY statsChanged)
	/** On air or on its way there (connecting, reconnecting). */
	Q_PROPERTY(bool live READ live NOTIFY statsChanged)
	/** kbps, frames, dropped, seconds, reconnects, encoder, error. */
	Q_PROPERTY(QVariantMap stats READ stats NOTIFY statsChanged)
	/** The places switched on, in words: "Twitch and TikTok". */
	Q_PROPERTY(QString where READ where NOTIFY placesChanged)
	/** Size of the wide picture for the chosen quality, and of the upright one. */
	Q_PROPERTY(QSize streamSize READ streamSize NOTIFY valuesChanged)
	Q_PROPERTY(QSize uprightSize READ uprightSize NOTIFY valuesChanged)
	/** The bitrate the chosen quality calls for, kbit/s (values.video_kbps 0 means this). */
	Q_PROPERTY(int defaultKbps READ defaultKbps NOTIFY valuesChanged)
	Q_PROPERTY(int uprightDefaultKbps READ uprightDefaultKbps NOTIFY valuesChanged)
	/** The preview windows (LivePreviewWindow.qml), open or not; closed again with the session. */
	Q_PROPERTY(bool previewWide MEMBER preview_wide NOTIFY previewChanged)
	Q_PROPERTY(bool previewUpright MEMBER preview_upright NOTIFY previewChanged)

	public:
		LiveController(Settings *settings, QObject *parent = nullptr);
		~LiveController() override;

		QObject *valuesObject() { return &map; }
		QVariantList places() const;
		QVariantMap placeStates() const { return place_states; }
		bool wide() const { return HasShape(QStringLiteral("wide")); }
		bool upright() const { return HasShape(QStringLiteral("upright")); }
		bool knowsUpright() const;
		int upload() const;
		QString keyStore() const;
		QString state() const { return current_state; }
		bool live() const;
		QVariantMap stats() const { return current_stats; }
		QString where() const;
		QSize streamSize() const;
		QSize uprightSize() const;
		int defaultKbps() const;
		int uprightDefaultKbps() const;

		Q_INVOKABLE void set(const QString &key, const QVariant &value);
		/** Another place of this service, switched off until it has what it needs; returns its id. */
		Q_INVOKABLE QString addPlace(const QString &service);
		/**
		 * Changes "name", "on", "shape" or "server" of a place. While live it takes effect at once, for this
		 * place alone: switched on it joins, switched off it ends.
		 */
		Q_INVOKABLE void setPlace(const QString &id, const QString &key, const QVariant &value);
		/** Forgets it and its stream key. */
		Q_INVOKABLE void removePlace(const QString &id);
		/** Saves its stream key (while live it connects with it at once); returns a note, empty if all went well. */
		Q_INVOKABLE QString saveKey(const QString &id, const QString &key);
		Q_INVOKABLE void clearKey(const QString &id);
		/** One that gave up tries again. */
		Q_INVOKABLE void retry(const QString &id);
		/**
		 * Goes live in every place that is switched on and has what it needs; returns what is missing where
		 * none has, empty if it started.
		 */
		Q_INVOKABLE QString start();
		Q_INVOKABLE void stop();

		/** The session whose picture and sound go out; null when there is none (ends the stream). */
		void SetSession(StreamSession *session);
		/** Stops at once and waits, for quitting the app. */
		void Shutdown();

	signals:
		void placesChanged();
		void valuesChanged();
		void statsChanged();
		void previewChanged();

	private:
		void Store(const QString &key, const QVariant &value);
		void Apply(const QString &key);
		void Poll();
		/** Tells the session we are not live any more, if we had told it we were. */
		void ForgetSession();
		struct Target
		{
			QString id;
			QString service;
			QString name;
			QString shape;
			QString server;
			bool on = false;
		};
		void LoadTargets();
		void SaveTargets();
		Target *Find(const QString &id);
		const Target *Find(const QString &id) const { return const_cast<LiveController *>(this)->Find(id); }
		bool HasShape(const QString &shape) const;
		static QString KeyName(const QString &id);
		bool KeySaved(const QString &id) const;
		QString Server(const Target &t) const;
		/** What it still needs before it can go live, in words; empty: nothing. */
		QString Missing(const Target &t) const;
		/** With its key from the store, which may ask the player; false if the key is not there after all. */
		bool ToPlace(const Target &t, live::Place *place) const;
		/** While live: it joins, or connects anew with what changed. */
		void Join(const Target &t);
		static QString CaFile();

		Settings *settings;
		QQmlPropertyMap map;
		QPointer<StreamSession> session;
		QTimer poll_timer;
		QString current_state = QStringLiteral("off");
		QVariantMap current_stats;
		QVariantMap place_states;
		QList<Target> targets;
		bool told_session = false;
		bool told_live = false;
		bool preview_wide = false;
		bool preview_upright = false;
		/** Keys the system's store would not take: kept until the app quits. */
		QSet<QString> keys_in_memory;
};

#endif // CHIAKI_LIVECONTROLLER_H
