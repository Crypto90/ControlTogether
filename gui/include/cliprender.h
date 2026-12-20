// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_CLIPRENDER_H
#define CHIAKI_CLIPRENDER_H

#include <coplay/clip.h>

#include <QHash>
#include <QByteArray>
#include <QImage>
#include <QSet>
#include <QString>
#include <QVariantMap>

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

class ClipScript;

/** A part of the game's picture, of 0 to 1 each way. */
struct ClipPart
{
	double x = 0, y = 0, w = 1, h = 1;
};

/**
 * What a clip is drawn and heard with beside what is in it: the nameplates, emotes and entrances the app has. Put
 * together on the window's thread (clips.cpp), used on any. What a name stands for that is not in here is drawn
 * without: a plain name, Pop in, no picture.
 */
struct ClipArt
{
	/** The nameplates' list (nameplates.js addPlates()), as JSON. */
	QByteArray plates;
	/** A nameplate's decoration: {still: {r}, small: {r, cell, ...}} and its pictures, "<id>/still" and "<id>/small". */
	QHash<QString, QVariantMap> plate_numbers;
	QHash<QString, QImage> plate_pictures;
	/** The packs and entrances that come as data, as JSON (emotemotion.js addPackData(), entrancemotion.js addEntranceData()). */
	QHash<QString, QByteArray> packs;
	QHash<QString, QByteArray> entrances;
	/** Drawings (SVG): "<pack>/<emote>", "<entrance>/<piece>"; the free ones are the app's resources. */
	QHash<QString, QByteArray> emotes;
	QHash<QString, QByteArray> pieces;
	/** Sounds (MP3): "<pack>/<emote>", "<entrance>". */
	QHash<QString, QByteArray> sounds;
	/** An entrance's own typeface: the family it is registered as. */
	QHash<QString, QString> fonts;
};

/** What of ClipArt a clip needs with a look: the ids of packs, entrances and nameplates, without the free ones. */
struct ClipNeeds
{
	QSet<QString> packs;
	QSet<QString> entrances;
	QSet<QString> plates;

	static ClipNeeds Of(const coplay::Clip &clip, const QString &look = QString());
	bool operator==(const ClipNeeds &o) const { return packs == o.packs && entrances == o.entrances && plates == o.plates; }
};

class LiveEmotes;
class LiveEntrances;
class LivePlateArt;
class LiveSkins;
/** ClipArt from what the app has (clipart.cpp); what is missing is fetched, and then each says so (changed()). */
std::shared_ptr<const ClipArt> CollectClipArt(const ClipNeeds &needs, LiveEmotes *emotes, LiveEntrances *entrances, LivePlateArt *plates, LiveSkins *skins);

/**
 * Draws a clip (docs/clips.md, coplay/clip.h): its pictures decoded again, and over them everything the page's
 * web/js/clip/scene.js draws, which this runs (clipcanvas.h). The preview (clips.h) and the finished video
 * (MakeClipVideo()) are drawn by the same code, so what one sees is what one gets. One thread at a time, the one
 * that opened it. A look is scene.js usualLook() as JSON; "" for the usual one.
 */
class ClipRender
{
	public:
		ClipRender();
		~ClipRender();
		ClipRender(const ClipRender &) = delete;
		ClipRender &operator=(const ClipRender &) = delete;

		/** False when nothing in it can be decoded here; `error` says why, in words for the player. */
		bool Open(std::shared_ptr<const coplay::Clip> clip, QString *error, std::shared_ptr<const ClipArt> art = nullptr);
		/** More of it is here now (a pack came). */
		void SetArt(std::shared_ptr<const ClipArt> art);
		const coplay::Clip &Of() const { return *clip; }
		QSize GameSize() const { return game_size; }
		/** 60 where the game's pictures came that often, else 30. */
		int Fps() const { return fps; }
		/** Where everything goes with this look: scene.js layOut(). */
		QVariantMap Scene(const QString &look);
		/**
		 * The picture of one moment (of the clip's own clock), `size` in the scene's shape. Going on is quick,
		 * going back decodes from the last key frame again. `from_ms`: where the video begins (a text of its first
		 * seconds).
		 */
		QImage Draw(uint32_t ms, const QString &look, const QSize &size, uint32_t from_ms = 0);
		/** What scene.js knows of the clip, for the window's own questions (where is what): `info` without the presses, as JSON. */
		QString Info() const;
		/** The volumes, who is silent, and the emotes' and entrances' sounds. */
		coplay::ClipSound Sound(const QString &look);

	private:
		struct Picture
		{
			const coplay::ClipPiece *config = nullptr;
			const coplay::ClipPiece *piece = nullptr;
		};

		bool OpenDecoder(coplay::VideoCodec codec);
		void CloseDecoder();
		/** The last decoded picture at or before this one of `pictures`; null if none could be. */
		const AVFrame *FrameAt(int index);
		void Receive();

		std::shared_ptr<const coplay::Clip> clip;
		std::vector<Picture> pictures;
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

		std::unique_ptr<ClipScript> script;
};

/**
 * Makes the MP4 of a clip: H.264 from this computer's encoder, AAC, the index in front. Blocks; `progress`
 * hears 0 to 1, and `stop` ends it early (an empty result without an error).
 */
struct ClipVideo
{
	uint32_t from_ms = 0;
	uint32_t to_ms = 0;
	QString look;
	std::shared_ptr<const ClipArt> art;
	/** "" for the first encoder that works (H264Encoder). */
	std::string encoder;
};

std::vector<uint8_t> MakeClipVideo(std::shared_ptr<const coplay::Clip> clip, const ClipVideo &video,
	const std::function<void(double)> &progress, const std::atomic<bool> &stop, QString *error);

/** For tests: an encoded frame's part as a picture, the way Draw() makes it. */
QImage ClipFrameImage(const AVFrame *frame, const ClipPart &part, const QSize &size);

#endif // CHIAKI_CLIPRENDER_H
