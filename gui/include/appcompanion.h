// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_APPCOMPANION_H
#define CHIAKI_APPCOMPANION_H

#include "companionhost.h"
#include "sessionautomation.h"

#include <QHash>
#include <QImage>
#include <QPointer>

class Clips;
class LiveAlerts;
class LiveController;
class LiveEmotes;
class LiveScenes;
class PresetSettings;
class QmlMainWindow;
class QmlSettings;
class StreamChat;
class StreamSession;
class TwitchElements;
class WebSources;

/**
 * This app for its companions (companionhost.h): what every part says, and what a press does, each with the calls the
 * stream menu makes. The host has it, a guest has it, and either of them who streams.
 */
class AppCompanion : public QObject, public CompanionTarget
{
	Q_OBJECT
	/** A device shows the scenes' small pictures: CompanionScenes.qml draws them, one after the other. */
	Q_PROPERTY(bool scenesWanted READ scenesWanted NOTIFY scenesWantedChanged)

	public:
		/** What it shows and works. */
		struct Uses
		{
			QmlSettings *settings = nullptr;
			QmlMainWindow *window = nullptr;
			LiveController *live = nullptr;
			LiveScenes *scenes = nullptr;
			LiveAlerts *alerts = nullptr;
			TwitchElements *elements = nullptr;
			WebSources *sources = nullptr;
			StreamChat *chat = nullptr;
			Clips *clips = nullptr;
			LiveEmotes *emotes = nullptr;
			/** The display on one's own game picture (Settings, Overlays & OBS). */
			PresetSettings *hud = nullptr;
			/** Ends the session, or leaves it; `sleep`: and the console sleeps. */
			std::function<void(bool sleep)> stop;
		};

		explicit AppCompanion(const Uses &app, QObject *parent = nullptr);
		~AppCompanion() override;

		void SetSession(StreamSession *session);

		bool scenesWanted() const { return scenes_wanted; }
		/** CompanionScenes.qml drew one: grabToImage()'s image. */
		Q_INVOKABLE void takeScene(const QString &id, const QVariant &image);

		QStringList Parts() const override;
		QJsonValue Part(const QString &name) override;
		QStringList Pictures(const QString &see) const override;
		QString Picture(const QString &name) override;
		void Seen(const QStringList &see) override;
		QJsonValue Chat() override;
		QStringList Can() const override;
		void Act(const QString &what, const QJsonObject &with, std::function<void(const QString &error)> done) override;
		QJsonObject App() const override;

	signals:
		void scenesWantedChanged();
		/** Something a device waits for changed. */
		void soon();

	private:
		bool Streams() const;
		/** Streams() is for whoever could; this one does, or has all it takes: the page begins with it. */
		bool StreamReady() const;
		bool Room() const;
		bool Hosts() const;
		/** Runs the viewer queue: the host, or the guest it gave it to. */
		bool Queue() const;
		QJsonValue SessionPart() const;
		QJsonValue LivePart() const;
		QJsonValue RoomPart();
		QJsonValue RoomChatPart() const;
		QJsonValue QueuePart() const;
		QJsonValue AlertsPart() const;
		QJsonValue OverlaysPart() const;
		QJsonValue DisplayPart() const;
		QJsonValue LooksPart();
		QJsonValue ClipsPart() const;
		QJsonValue SoundPart() const;
		QJsonValue MusicPart() const;
		QJsonValue DevicePart() const;
		QJsonValue EmotesPart();
		QJsonValue ChatPart() const;
		/** What went wrong, or empty: everything but what waits for an answer. */
		QString Do(const QString &what, const QJsonObject &with);
		void WatchShots();

		Uses app;
		QPointer<StreamSession> session;
		SessionAutomation automation;
		bool shots_wanted = false;
		bool scenes_wanted = false;
		/** The two pictures as they went out last, and whether there is a newer one. */
		QString shot[2];
		bool shot_old[2] = { true, true };
		QHash<QString, QString> scene_pictures;
		/** What takes a moment to put together, until it changes. */
		QJsonValue looks_kept, emotes_kept;
		QStringList emotes_of;
		QHash<QString, QString> emote_pictures;
};

/** A picture for a phone: at most this wide, JPEG, as a data URL. */
QString CompanionJpeg(const QImage &image, int width, int quality);

#endif // CHIAKI_APPCOMPANION_H
