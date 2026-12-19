// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_CLIPRENDER_H
#define CHIAKI_CLIPRENDER_H

#include <coplay/clip.h>

#include <QHash>
#include <QImage>
#include <QString>

#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <vector>

extern "C" {
struct AVBufferRef;
struct AVCodecContext;
struct AVFrame;
}

/**
 * Draws a clip (docs/clips.md, coplay/clip.h): its pictures decoded again, the webcams, the names. The
 * preview (clips.h) and the finished video (ClipMaker) are drawn by the same code, so what one sees is what
 * one gets; web/js/clip/draw.js draws the same for the page and the phones. One thread at a time.
 */
struct ClipLook
{
	coplay::ClipChoice choice;
	/** The icon and controltogether.com. */
	bool mark = true;
};

class ClipRender
{
	public:
		ClipRender();
		~ClipRender();
		ClipRender(const ClipRender &) = delete;
		ClipRender &operator=(const ClipRender &) = delete;

		/** False when nothing in it can be decoded here; `error` says why, in words for the player. */
		bool Open(std::shared_ptr<const coplay::Clip> clip, QString *error);
		const coplay::Clip &Of() const { return *clip; }
		QSize GameSize() const { return game_size; }
		/** 60 where the game's pictures came that often, else 30. */
		int Fps() const { return fps; }
		/** Where everything goes with this look. */
		coplay::ClipScene Scene(const ClipLook &look) const;
		/**
		 * The picture of one moment (of the clip's own clock), `size` in the scene's shape. Going on is quick,
		 * going back decodes from the last key frame again.
		 */
		QImage Draw(uint32_t ms, const ClipLook &look, const QSize &size);

	private:
		struct Picture
		{
			const coplay::ClipPiece *config = nullptr;
			const coplay::ClipPiece *piece = nullptr;
		};
		struct Shown
		{
			uint32_t ms = 0;
			const coplay::ClipPiece *piece = nullptr;
		};

		bool OpenDecoder(coplay::VideoCodec codec);
		void CloseDecoder();
		/** The last decoded picture at or before this one of `pictures`; null if none could be. */
		const AVFrame *FrameAt(int index);
		void Receive();
		/** The webcam's picture of this moment, or the player's own one; null for none. */
		QImage TilePicture(uint8_t slot, uint32_t ms);

		std::shared_ptr<const coplay::Clip> clip;
		std::vector<Picture> pictures;
		std::vector<coplay::ClipPerson> people;
		std::vector<uint8_t> cam_slots;
		std::vector<uint8_t> everybody;
		QHash<uint8_t, std::vector<Shown>> cams;
		QHash<uint8_t, QImage> faces;
		std::vector<std::pair<uint32_t, uint32_t>> talk;
		QSize game_size;
		int fps = 30;

		AVCodecContext *decoder = nullptr;
		AVBufferRef *device = nullptr;
		int hw_format = -1;
		/** The next of `pictures` the decoder gets, and whether it got the end. */
		int next = 0;
		bool ended = false;
		std::deque<AVFrame *> ready;
		AVFrame *shown = nullptr;

		struct CamCache
		{
			const coplay::ClipPiece *piece = nullptr;
			QImage image;
		};
		QHash<uint8_t, CamCache> cam_cache;
		QImage icon;
};

/**
 * Makes the MP4 of a clip: H.264 from this computer's encoder, AAC, the index in front. Blocks; `progress`
 * hears 0 to 1, and `stop` ends it early (an empty result without an error).
 */
struct ClipVideo
{
	uint32_t from_ms = 0;
	uint32_t to_ms = 0;
	ClipLook look;
	coplay::ClipSound sound;
	/** "" for the first encoder that works (H264Encoder). */
	std::string encoder;
};

std::vector<uint8_t> MakeClipVideo(std::shared_ptr<const coplay::Clip> clip, const ClipVideo &video,
	const std::function<void(double)> &progress, const std::atomic<bool> &stop, QString *error);

/** For tests: an encoded frame's part as a picture, the way Draw() makes it. */
QImage ClipFrameImage(const AVFrame *frame, const coplay::ClipRect &part, const QSize &size);

#endif // CHIAKI_CLIPRENDER_H
