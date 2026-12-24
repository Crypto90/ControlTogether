// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_WEBSOURCES_H
#define CHIAKI_WEBSOURCES_H

#include <QAbstractListModel>
#include <QByteArray>
#include <QDate>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QRectF>
#include <QSize>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

#include <functional>
#include <string>
#include <vector>

/**
 * Browser sources (Chiaki.sources, docs/live-streaming.md "Browser sources"): web pages in the live stream, as OBS
 * calls them, without OBS. Alerts, goals, a chat, games: whatever has an address. Each shows on the wide picture,
 * the upright one, both, or only on the streamer's own screen, at a place and size of its own on each, with its
 * sound in the streams it shows in.
 *
 * This is the list and what belongs to it; the pages themselves are drawn by QML (scenes/WebPages.qml holds them,
 * scenes/WebLayer.qml shows them), with the web engine the system's app has: Qt WebEngine, or WebView2 on Windows.
 * What a page plays comes back through a script inside it (web/js/live/pagesound.js) to heard().
 *
 * TikNova (github.com/Crypto90/TikNova), a program for TikTok LIVE on the same computer, says itself which overlays
 * it has (GET /api/overlays): they are ticked in a list instead of copying addresses. It is looked for on its ports
 * only while somebody looks at the page or one of its overlays is wanted.
 *
 * An address can hold a secret (whoever has it can open the overlay): it is never logged, and hidden in streamer mode.
 */
class WebSources : public QAbstractListModel
{
	Q_OBJECT
	Q_PROPERTY(int count READ count NOTIFY countChanged)
	/** What draws pages here: "webengine", "webview2" or "" (this build has nothing for it). */
	Q_PROPERTY(QString engine READ engine CONSTANT)
	/** The month up to which the app's own web engine (Linux) has Chromium's security fixes, once that is over a year ago. */
	Q_PROPERTY(QString engineFixesUntil READ engineFixesUntil CONSTANT)
	/** The script every page gets before its own ones. */
	Q_PROPERTY(QString script READ script CONSTANT)
	/** Whether one that is on shows on this picture, so that it has to be drawn. */
	Q_PROPERTY(bool onWide READ onWide NOTIFY shownChanged)
	Q_PROPERTY(bool onUpright READ onUpright NOTIFY shownChanged)
	Q_PROPERTY(bool onScreen READ onScreen NOTIFY shownChanged)
	/**
	 * TikNova: { found, overlays: [{ id, name, group, line, source (its id in this list, or "") }] }, the overlays
	 * in its own order and words. What they offer to choose and to try: overlayOptions(), overlayTests().
	 */
	Q_PROPERTY(QVariantMap tiknova READ tiknova NOTIFY tiknovaChanged)
	/** Somebody looks at the settings page: TikNova is looked for. */
	Q_PROPERTY(bool looking READ looking WRITE setLooking NOTIFY lookingChanged)
	/** The pages are drawn for a stream or a session: TikNova is looked for as long as one of its overlays is on. */
	Q_PROPERTY(bool drawing READ drawing WRITE setDrawing NOTIFY drawingChanged)

	public:
		enum Role
		{
			IdRole = Qt::UserRole + 1,
			KindRole,     // "page" or "tiknova"
			OverlayRole,  // TikNova's id of it
			NameRole,
			AddressRole,  // where it is now; empty while TikNova is not there
			OnRole,
			WhereRole,    // "wide", "upright", "both" or "screen" (only the streamer's own screen)
			ScreenRole,   // on the streamer's own screen too
			PageWidthRole,
			PageHeightRole,
			WideRole,     // its place on the 1920 x 1080 picture, a rect
			UprightRole,  // and on the 1080 x 1920 one
			SoundRole,
			VolumeRole,   // percent, 0 to 200
			ScenesRole,   // it stays while a scene (Starting soon, ...) covers the game
			StateRole,    // "", "loading", "ready", "failed" or "waiting" (for TikNova)
			NoteRole,     // what went wrong, in words
			DeafRole,     // some of its sound cannot be had
		};

		/** Where the list is kept: one text (JSON). */
		struct Keep
		{
			std::function<QByteArray()> load;
			std::function<void(const QByteArray &)> save;
		};

		explicit WebSources(Keep keep, QObject *parent = nullptr);
		~WebSources() override;

		int rowCount(const QModelIndex &parent = QModelIndex()) const override;
		QVariant data(const QModelIndex &index, int role) const override;
		QHash<int, QByteArray> roleNames() const override;

		int count() const { return static_cast<int>(sources.size()); }
		QString engine() const;
		QString engineFixesUntil() const;
		/** "September 2025" for the Chromium version whose security fixes an engine has; empty: within the last year, or none. */
		static QString FixesUntil(const QString &chromium, const QDate &today);
		QString script() const { return page_script; }
		bool onWide() const { return shown_wide; }
		bool onUpright() const { return shown_upright; }
		bool onScreen() const { return shown_screen; }
		QVariantMap tiknova() const { return tiknova_view; }
		bool looking() const { return is_looking; }
		void setLooking(bool on);
		bool drawing() const { return is_drawing; }
		void setDrawing(bool on);

		/** A page of one's own: checked and put right ("example.com/x" is https). Its id, or empty: not an address. */
		Q_INVOKABLE QString add(const QString &address);
		/** Changes "name", "address", "on", "where", "screen", "sound", "volume", "scenes", "width" or "height"; false: not taken. */
		Q_INVOKABLE bool set(const QString &id, const QString &key, const QVariant &value);
		/** Its place on "wide" or "upright", in that picture's units; the height follows from the page's own shape. */
		Q_INVOKABLE void place(const QString &id, const QString &picture, qreal x, qreal y, qreal width);
		/** Back to where it was when it was added. */
		Q_INVOKABLE void placeAgain(const QString &id, const QString &picture);
		Q_INVOKABLE void remove(const QString &id);
		/** Before (-1) or after (1) the next one: later ones lie on top. */
		Q_INVOKABLE void move(const QString &id, int by);
		Q_INVOKABLE void reload(const QString &id);
		/** All of one: the roles by their names. */
		Q_INVOKABLE QVariantMap get(const QString &id) const;

		/** One of TikNova's overlays on or off; on for the first time it is added. */
		Q_INVOKABLE void tick(const QString &overlay, bool on);
		/** What an overlay lets one choose: [{ key, label, type, choices, default, min, max, value }]. */
		Q_INVOKABLE QVariantList overlayOptions(const QString &id) const;
		Q_INVOKABLE void setOption(const QString &id, const QString &key, const QVariant &value);
		/** Its trials ("Follow", "Gift"): the names, and one of them pressed. */
		Q_INVOKABLE QStringList overlayTests(const QString &id) const;
		Q_INVOKABLE void test(const QString &id, int index);
		Q_INVOKABLE void openTiknova();

		/**
		 * From the page itself: something it wrote to its console, or that its web engine brought. True: it was ours.
		 * `trying`: the settings page's own copy, while the streamer tries it out: heard on this computer, not in the stream.
		 */
		Q_INVOKABLE bool heard(const QString &id, const QString &message, bool trying = false);
		/** How its loading goes: "loading", "ready", "failed" with why. */
		Q_INVOKABLE void tell(const QString &id, const QString &state, const QString &note = QString());
		/** What the page calls itself: its name here until it is given one. */
		Q_INVOKABLE void titled(const QString &id, const QString &title);

		/**
		 * Deletes a page's web view at once. QML would do it a moment after it has let go of the item, and a page that
		 * goes to another address in between crashes inside Qt WebEngine (QQuickWebEngineView asks for its QML engine).
		 */
		Q_INVOKABLE void drop(QObject *view) { delete view; }

		/** A scene covers the game now: pages that do not stay are neither seen nor heard. */
		void SetSceneUp(bool up) { scene_up = up; }

		/** One piece of what a page plays: 16 bit stereo. */
		struct Piece
		{
			std::string tap;         // which of its sounds: several can play at once
			const int16_t *pcm = nullptr;
			size_t frames = 0;
			int rate = 0;
			float gain = 1.0f;
			unsigned shapes = 0;     // the pictures it is heard with (live::Shape as bits), 0 for none
			bool here = false;       // on this computer too
		};
		/** Where that goes. */
		void SetSink(std::function<void(const Piece &)> sink) { this->sink = std::move(sink); }

		/** An address as somebody types it, made one that can be opened; empty: it is none. */
		static QString Address(const QString &typed);

	signals:
		void countChanged();
		void shownChanged();
		void tiknovaChanged();
		void lookingChanged();
		void drawingChanged();
		/** Load this one again. */
		void reloadRequested(const QString &id);

	private:
		struct Source
		{
			QString id;
			QString kind = QStringLiteral("page");
			QString overlay;
			QString name;
			QString address;
			QJsonObject options;
			bool on = true;
			QString where = QStringLiteral("wide");
			bool screen = false;
			QSize page{ 1920, 1080 };
			QRectF wide;
			QRectF upright;
			bool sound = true;
			int volume = 100;
			bool scenes = false;
			// not kept
			QString title;
			QString state;
			QString note;
			bool deaf = false;
		};
		int Find(const QString &id) const;
		void Changed(int row, const QList<int> &roles);
		void Load();
		void Save();
		void Shown();
		/** Its place when it is new: an overlay for the whole picture fills it, a small one lies in a corner. */
		static QRectF Start(const QSize &page, bool upright);
		static QRectF Fit(const QRectF &want, const QSize &page, bool upright);
		/** A page for a whole picture has that picture's shape: 1920 x 1080, or 1080 x 1920 on the upright one alone. */
		void Suit(Source &s);
		QString AddressOf(const Source &s) const;
		QString NameOf(const Source &s) const;
		QJsonObject Overlay(const QString &overlay) const;

		void LookSoon();
		void Look();
		void Ask(int port);
		void TiknovaIs(int port, const QJsonArray &overlays);
		void TiknovaView();
		bool WantsTiknova() const;

		Keep keep;
		std::vector<Source> sources;
		QString page_script;
		QTimer save_timer;
		bool shown_wide = false, shown_upright = false, shown_screen = false;
		bool scene_up = false;
		std::function<void(const Piece &)> sink;

		QNetworkAccessManager network;
		QTimer look_timer;
		bool is_looking = false;
		bool is_drawing = false;
		QString tiknova_address;   // "http://127.0.0.1:5001", empty while it is not there
		QJsonArray tiknova_overlays;
		QVariantMap tiknova_view;
		int tiknova_port = 0;      // where it was last
		int asked = 0;             // answers still to come of this look
		bool answered = false;
		int misses = 0;
};

#endif // CHIAKI_WEBSOURCES_H
