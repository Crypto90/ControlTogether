// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_LIVEPREVIEW_H
#define CHIAKI_LIVEPREVIEW_H

#include <QHash>
#include <QImage>
#include <QObject>
#include <QQuickItem>
#include <QSize>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <vector>

/**
 * The live stream's pictures for the player's own eyes: a preview window (LivePreviewWindow.qml) shows the wide or the
 * upright one as the app hands it to the encoder, while live and before. While a window asks for one, the stream window
 * draws it even if no place takes it (QmlMainWindow::captureLiveFrame).
 *
 * One for the whole app, as the engine; Push(), Wanted() and Due() from the render thread, the rest from the GUI's.
 */
class LivePreview : public QObject
{
	Q_OBJECT

	public:
		static LivePreview &Get();

		/**
		 * `who` shows this picture (0 wide, 1 upright), `pixels` large on its screen; the stream's own size. Several can
		 * at once: a preview window and the settings (Browser sources). It is drawn until the last one is gone.
		 */
		void Watch(const void *who, int shape, const QSize &stream, const QSize &pixels);
		void Unwatch(const void *who, int shape);
		QImage Image(int shape) const;

		bool Wanted(int shape) const { return slots_[shape].wanted.load(); }
		/** The size to draw it at while nobody is live. */
		int Width(int shape) const { return slots_[shape].width.load(); }
		int Height(int shape) const { return slots_[shape].height.load(); }
		/** The next picture is due: at most thirty a second. */
		bool Due(int shape, int64_t now_us) const;
		/** One picture, NV12 (BT.709, limited range); taken where one is due. */
		void Push(int shape, int64_t now_us, const uint8_t *y, int y_stride, const uint8_t *uv, int uv_stride, int width, int height);

		/** NV12 (BT.709, limited range) as 0xffRRGGBB, whole or half as wide and high. */
		static void ToRgb(const uint8_t *y, int y_stride, const uint8_t *uv, int uv_stride, int width, int height, bool half,
			uint32_t *out, int out_stride);

	signals:
		void changed(int shape);

	private:
		LivePreview() = default;
		void Convert(int shape);

		struct Slot
		{
			std::atomic<bool> wanted { false };
			std::atomic<int> width { 0 };
			std::atomic<int> height { 0 };
			std::atomic<bool> half { false };
			std::atomic<int64_t> next_us { 0 };
			mutable std::mutex mutex;
			/** Waiting for the conversion; one is being made at a time. */
			std::vector<uint8_t> y;
			std::vector<uint8_t> uv;
			int in_width = 0;
			int in_height = 0;
			bool converting = false;
			QImage image;
		};
		Slot slots_[2];
		/** Who shows it, and how wide on the screen; the GUI thread's. */
		QHash<const void *, int> watchers[2];
};

/** What LivePreview has, as an item. */
class LivePreviewView : public QQuickItem
{
	Q_OBJECT
	Q_PROPERTY(bool upright READ upright WRITE setUpright NOTIFY uprightChanged)
	Q_PROPERTY(QSize streamSize READ streamSize WRITE setStreamSize NOTIFY streamSizeChanged)
	/** There is a picture. */
	Q_PROPERTY(bool showing READ showing NOTIFY showingChanged)

	public:
		explicit LivePreviewView(QQuickItem *parent = nullptr);
		~LivePreviewView() override;

		bool upright() const { return shape == 1; }
		void setUpright(bool on);
		QSize streamSize() const { return stream_size; }
		void setStreamSize(const QSize &size);
		bool showing() const { return has_picture; }

	signals:
		void uprightChanged();
		void streamSizeChanged();
		void showingChanged();

	protected:
		QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
		void geometryChange(const QRectF &now, const QRectF &before) override;
		void componentComplete() override;

	private:
		void Watch();
		int shape = 0;
		QSize stream_size;
		bool has_picture = false;
		bool fresh = false;
};

#endif // CHIAKI_LIVEPREVIEW_H
