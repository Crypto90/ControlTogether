// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_PCCURSOR_H
#define PSRPT_PCCURSOR_H

// The mouse pointer drawn into a shared picture (pcsource_linux.cpp): KDE Plasma (KWin) and GNOME
// (Mutter) send it beside the picture (PipeWire's SPA_META_Cursor) rather than in it, also on its
// own when only the pointer moved, so that it moves as often as the screen refreshes; a desktop
// that draws it in gives a new picture only when something else changes (3 to 4 a second on KWin
// 6.8 while only the pointer moved). Drawn here into the picture as it goes to the encoder: NV12 or
// YUV420P, BT.709 in video range, as pcscale.cpp makes it.

#include <cstddef>
#include <cstdint>
#include <vector>

struct AVFrame;

namespace PcCursor {

/** How the pointer's picture lies in memory: the order of its four bytes, alpha premultiplied. */
enum class Layout
{
	RGBA,
	BGRA,
	ARGB,
	ABGR,
};

/** A pointer's picture: premultiplied RGBA, width * 4 bytes a row. */
struct Bitmap
{
	int width = 0;
	int height = 0;
	std::vector<uint8_t> rgba;

	bool Empty() const { return width <= 0 || height <= 0 || rgba.size() < static_cast<std::size_t>(width) * height * 4; }
};

/** The pointer's picture as sent (at most 1024 x 1024); false where it is unusable. */
bool ToRgba(const uint8_t *data, int width, int height, int stride, Layout layout, Bitmap *out);

/** Where the pointer is, in the pixels of the picture as sent (its tip: position), and its picture. */
struct State
{
	bool visible = false;
	int x = 0;
	int y = 0;
	/** Where its tip is in its picture. */
	int hot_x = 0;
	int hot_y = 0;
	Bitmap bitmap;
};

/**
 * Where the picture as sent lies in the frame: the part of it shown (src, the window's part of a
 * buffer), and the rectangle of the frame it was scaled into (dst; black bars around it).
 */
struct Placement
{
	int src_x = 0;
	int src_y = 0;
	int src_w = 0;
	int src_h = 0;
	int dst_x = 0;
	int dst_y = 0;
	int dst_w = 0;
	int dst_h = 0;
};

/**
 * Draws the pointer into an NV12 or YUV420P frame, scaled as the picture was and cut off at the
 * edges of the picture's rectangle. Nothing where it is not visible or has no picture.
 */
void Draw(AVFrame *frame, const State &cursor, const Placement &place);

} // namespace PcCursor

#endif // PSRPT_PCCURSOR_H
