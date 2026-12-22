// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_WEBPAGEVIEW_H
#define PSRPT_WEBPAGEVIEW_H

#include <QQuickItem>
#include <QSize>
#include <QString>

#include <memory>

/**
 * A web page of a browser source on Windows (docs/live-streaming.md, "Browser sources"): Microsoft Edge WebView2, which
 * Windows brings, as Qt has no web engine for this app's Windows build. The page never has a window. It is drawn into a
 * visual of Windows' own composition, that visual is captured, and its pictures, see-through where the page is, are
 * what this item shows.
 *
 * scenes/WebPageView2.qml uses it the way scenes/WebPageEngine.qml uses Qt WebEngine's view. Everything it says comes
 * later, never while WebView2 is calling: who hears it may take the item away.
 */
class WebPageView : public QQuickItem
{
	Q_OBJECT
	/** The page's size in its own pixels; the item can be smaller, on a screen with a scale. */
	Q_PROPERTY(int pageWidth READ pageWidth WRITE setPageWidth NOTIFY pageSizeChanged)
	Q_PROPERTY(int pageHeight READ pageHeight WRITE setPageHeight NOTIFY pageSizeChanged)
	/** What runs in every frame of the page before its own scripts. Set before open(). */
	Q_PROPERTY(QString script MEMBER script)
	Q_PROPERTY(QString title READ title NOTIFY titleChanged)

	public:
		explicit WebPageView(QQuickItem *parent = nullptr);
		~WebPageView() override;

		int pageWidth() const { return page_size.width(); }
		int pageHeight() const { return page_size.height(); }
		void setPageWidth(int width);
		void setPageHeight(int height);
		QString title() const { return page_title; }

		Q_INVOKABLE void open(const QString &address);
		/** The same page anew, nothing of it from the cache. */
		Q_INVOKABLE void again();

	signals:
		void pageSizeChanged();
		void titleChanged();
		void started();
		void finished();
		void failed(const QString &why);
		/** What a script of the page handed to the app. */
		void message(const QString &text);

	protected:
		QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;

	private:
		struct Page;
		friend struct Page;
		std::shared_ptr<Page> page;
		QSize page_size { 1920, 1080 };
		QString page_title;
		QString script;

		void SetPageSize(const QSize &size);
};

#endif
