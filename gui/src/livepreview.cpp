// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "livepreview.h"

#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QThreadPool>

#include <algorithm>
#include <cstring>

namespace {

constexpr int64_t kIntervalUs = 1000000 / 30;

inline uint32_t Pixel(int y, int u, int v)
{
	// BT.709, limited range, in 1/1024
	const int c = 1192 * (y - 16) + 512;
	const int r = (c + 1836 * (v - 128)) >> 10;
	const int g = (c - 218 * (u - 128) - 546 * (v - 128)) >> 10;
	const int b = (c + 2163 * (u - 128)) >> 10;
	auto clip = [](int x) { return static_cast<uint32_t>(x < 0 ? 0 : x > 255 ? 255 : x); };
	return 0xff000000u | clip(r) << 16 | clip(g) << 8 | clip(b);
}

} // namespace

LivePreview &LivePreview::Get()
{
	static LivePreview preview;
	return preview;
}

void LivePreview::ToRgb(const uint8_t *y, int y_stride, const uint8_t *uv, int uv_stride, int width, int height, bool half,
	uint32_t *out, int out_stride)
{
	if(half)
	{
		// One pixel for each colour value, the brightness the mean of its four
		for(int row = 0; row < height / 2; row++)
		{
			const uint8_t *y0 = y + 2 * row * y_stride;
			const uint8_t *y1 = y0 + y_stride;
			const uint8_t *c = uv + row * uv_stride;
			uint32_t *to = out + row * out_stride;
			for(int x = 0; x < width / 2; x++)
				to[x] = Pixel((y0[2 * x] + y0[2 * x + 1] + y1[2 * x] + y1[2 * x + 1] + 2) >> 2, c[2 * x], c[2 * x + 1]);
		}
		return;
	}
	for(int row = 0; row < height; row++)
	{
		const uint8_t *line = y + row * y_stride;
		const uint8_t *c = uv + (row / 2) * uv_stride;
		uint32_t *to = out + row * out_stride;
		for(int x = 0; x < width; x++)
			to[x] = Pixel(line[x], c[x & ~1], c[x | 1]);
	}
}

void LivePreview::Watch(const void *who, int shape, const QSize &stream, const QSize &pixels)
{
	if(stream.isEmpty())
		return Unwatch(who, shape);
	watchers[shape].insert(who, pixels.width());
	int widest = 0;
	for(int width : std::as_const(watchers[shape]))
		widest = std::max(widest, width);
	Slot &s = slots_[shape];
	s.width = stream.width() & ~1;
	s.height = stream.height() & ~1;
	// A small window does with a quarter of the pixels
	s.half = widest <= stream.width() * 0.6;
	s.wanted = true;
}

void LivePreview::Unwatch(const void *who, int shape)
{
	if(!watchers[shape].remove(who) || !watchers[shape].isEmpty())
		return;
	Slot &s = slots_[shape];
	s.wanted = false;
	std::lock_guard<std::mutex> locker(s.mutex);
	s.image = QImage();
}

QImage LivePreview::Image(int shape) const
{
	const Slot &s = slots_[shape];
	std::lock_guard<std::mutex> locker(s.mutex);
	return s.image;
}

bool LivePreview::Due(int shape, int64_t now_us) const
{
	const Slot &s = slots_[shape];
	return s.wanted && now_us >= s.next_us.load() - kIntervalUs / 4;
}

void LivePreview::Push(int shape, int64_t now_us, const uint8_t *y, int y_stride, const uint8_t *uv, int uv_stride, int width, int height)
{
	if(!Due(shape, now_us) || width < 2 || height < 2)
		return;
	Slot &s = slots_[shape];
	const int64_t next = s.next_us.load();
	s.next_us = now_us - next > kIntervalUs ? now_us + kIntervalUs : next + kIntervalUs;
	{
		std::lock_guard<std::mutex> locker(s.mutex);
		// This computer is busy with the one before: that one is left out, never the game slowed down
		if(s.converting)
			return;
		s.converting = true;
		s.in_width = width;
		s.in_height = height;
	}
	// Only this thread and the conversion use them, and that one has not begun
	s.y.resize(static_cast<size_t>(width) * height);
	s.uv.resize(static_cast<size_t>(width) * (height / 2));
	for(int row = 0; row < height; row++)
		memcpy(s.y.data() + static_cast<size_t>(row) * width, y + static_cast<size_t>(row) * y_stride, width);
	for(int row = 0; row < height / 2; row++)
		memcpy(s.uv.data() + static_cast<size_t>(row) * width, uv + static_cast<size_t>(row) * uv_stride, width);
	QThreadPool::globalInstance()->start([this, shape] { Convert(shape); });
}

void LivePreview::Convert(int shape)
{
	Slot &s = slots_[shape];
	const bool half = s.half.load();
	const int width = s.in_width, height = s.in_height;
	QImage image(half ? width / 2 : width, half ? height / 2 : height, QImage::Format_RGB32);
	if(!image.isNull())
		ToRgb(s.y.data(), width, s.uv.data(), width, width, height, half, reinterpret_cast<uint32_t *>(image.bits()),
			static_cast<int>(image.bytesPerLine() / 4));
	{
		std::lock_guard<std::mutex> locker(s.mutex);
		s.converting = false;
		if(!s.wanted)
			return;
		s.image = image;
	}
	emit changed(shape);
}

// ------------------------------------------------------------------ the item

LivePreviewView::LivePreviewView(QQuickItem *parent) : QQuickItem(parent)
{
	setFlag(ItemHasContents);
	connect(&LivePreview::Get(), &LivePreview::changed, this, [this](int which) {
		if(which != shape)
			return;
		fresh = true;
		if(!has_picture)
		{
			has_picture = true;
			emit showingChanged();
		}
		update();
	}, Qt::QueuedConnection);
}

LivePreviewView::~LivePreviewView()
{
	LivePreview::Get().Unwatch(this, shape);
}

void LivePreviewView::setUpright(bool on)
{
	if(on == upright())
		return;
	LivePreview::Get().Unwatch(this, shape);
	shape = on ? 1 : 0;
	emit uprightChanged();
	Watch();
}

void LivePreviewView::setStreamSize(const QSize &size)
{
	if(size == stream_size)
		return;
	stream_size = size;
	emit streamSizeChanged();
	Watch();
}

void LivePreviewView::componentComplete()
{
	QQuickItem::componentComplete();
	Watch();
}

void LivePreviewView::geometryChange(const QRectF &now, const QRectF &before)
{
	QQuickItem::geometryChange(now, before);
	Watch();
	update();
}

void LivePreviewView::Watch()
{
	if(!isComponentComplete())
		return;
	const qreal ratio = window() ? window()->effectiveDevicePixelRatio() : 1.0;
	LivePreview::Get().Watch(this, shape, stream_size, (size() * ratio).toSize());
}

QSGNode *LivePreviewView::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
	auto *node = static_cast<QSGSimpleTextureNode *>(old);
	const QImage image = fresh || !node ? LivePreview::Get().Image(shape) : QImage();
	if(!node && image.isNull())
		return nullptr;
	if(!node)
	{
		node = new QSGSimpleTextureNode;
		node->setOwnsTexture(true);
		node->setFiltering(QSGTexture::Linear);
	}
	if(!image.isNull())
	{
		if(QSGTexture *texture = window()->createTextureFromImage(image, QQuickWindow::TextureIsOpaque))
			node->setTexture(texture);
		fresh = false;
	}
	if(!node->texture())
	{
		delete node;
		return nullptr;
	}
	node->setRect(boundingRect());
	return node;
}
