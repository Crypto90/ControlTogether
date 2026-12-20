// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Clips (docs/clips.md) as the app draws them and makes videos of them, without a session: the pieces are made
// up here, each tenth of a second of the game in a colour of its own, so that a picture says which moment it is.
// Run build/gui/cliprender-test; CLIP_TEST_OUT=<folder> keeps the pictures and the videos to look at.

#include "cliprender.h"
#include "h264encoder.h"
#include "skins.h"

#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QPainter>

#include <cmath>
#include <cstdio>
#include <cstring>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
}

Q_LOGGING_CATEGORY(chiakiGui, "chiaki.gui", QtInfoMsg);

static int failed = 0, checks = 0;
#define CHECK(cond) \
	do \
	{ \
		checks++; \
		if(!(cond)) \
		{ \
			failed++; \
			std::printf("  FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while(0)

static const uint32_t kLength = 6000;
static const int kGameWidth = 1280, kGameHeight = 720;

/** The game's colour in this tenth of a second. */
static QColor GameColour(uint32_t ms)
{
	const uint32_t step = ms / 100;
	return QColor::fromHsv(static_cast<int>(step * 47 % 360), 200, 90 + static_cast<int>(step * 31 % 150));
}

static bool Near(QRgb a, const QColor &b, int by = 14)
{
	return std::abs(qRed(a) - b.red()) <= by && std::abs(qGreen(a) - b.green()) <= by && std::abs(qBlue(a) - b.blue()) <= by;
}

static QByteArray Jpeg(const QColor &colour, const QSize &size)
{
	QImage image(size, QImage::Format_RGB32);
	image.fill(colour);
	QByteArray out;
	QBuffer buffer(&out);
	buffer.open(QIODevice::WriteOnly);
	image.save(&buffer, "JPG", 95);
	return out;
}

/** The game encoded by this computer's encoder, 60 pictures a second, a key frame every `key_every`. */
static bool FeedGame(coplay::ClipBuffer &buffer, int key_every, std::string *name)
{
	H264Encoder encoder;
	std::string tried;
	if(!encoder.Open(kGameWidth, kGameHeight, 60, 8000, key_every, "", &tried))
	{
		std::printf("no H.264 encoder here: %s\n", tried.c_str());
		return false;
	}
	*name = encoder.name;
	const uint8_t *extra = encoder.context->extradata;
	const bool lengths = encoder.context->extradata_size > 0 && extra[0] == 1;
	std::vector<uint8_t> config;
	if(lengths)
	{
		// An MP4's form of the parameter sets
		size_t at = 6;
		for(int i = 0; i < 2; i++)
		{
			const size_t n = static_cast<size_t>(extra[at] << 8 | extra[at + 1]);
			config.insert(config.end(), { 0, 0, 0, 1 });
			config.insert(config.end(), extra + at + 2, extra + at + 2 + n);
			at += 2 + n + (i == 0 ? 1 : 0);
		}
	}
	else
		config.assign(extra, extra + encoder.context->extradata_size);
	buffer.Config(coplay::VideoCodec::H264, 0, 0, config.data(), config.size(), 1000);
	AVPacket *packet = av_packet_alloc();
	const auto take = [&]() {
		while(avcodec_receive_packet(encoder.context, packet) >= 0)
		{
			std::vector<uint8_t> picture;
			for(int at = 0; lengths && at + 4 <= packet->size;)
			{
				const int n = packet->data[at] << 24 | packet->data[at + 1] << 16 | packet->data[at + 2] << 8 | packet->data[at + 3];
				picture.insert(picture.end(), { 0, 0, 0, 1 });
				picture.insert(picture.end(), packet->data + at + 4, packet->data + at + 4 + n);
				at += 4 + n;
			}
			if(!lengths)
				picture.assign(packet->data, packet->data + packet->size);
			buffer.Video(coplay::VideoCodec::H264, (packet->flags & AV_PKT_FLAG_KEY) != 0, picture.data(), picture.size(),
				1000 + static_cast<uint64_t>(packet->pts * 1000 / 60));
			av_packet_unref(packet);
		}
	};
	for(int i = 0; i < static_cast<int>(kLength) * 60 / 1000; i++)
	{
		av_frame_make_writable(encoder.frame);
		const QColor c = GameColour(static_cast<uint32_t>(i * 1000 / 60));
		const double r = c.redF(), g = c.greenF(), b = c.blueF();
		const double y = 0.2126 * r + 0.7152 * g + 0.0722 * b;
		std::memset(encoder.frame->data[0], static_cast<int>(std::lround(16 + 219 * y)), static_cast<size_t>(encoder.frame->linesize[0]) * kGameHeight);
		const int u = static_cast<int>(std::lround(128 + 224 * (b - y) / 1.8556)), v = static_cast<int>(std::lround(128 + 224 * (r - y) / 1.5748));
		for(int row = 0; row < kGameHeight / 2; row++)
		{
			for(int x = 0; x < kGameWidth / 2; x++)
			{
				if(encoder.planar)
				{
					encoder.frame->data[1][row * encoder.frame->linesize[1] + x] = static_cast<uint8_t>(u);
					encoder.frame->data[2][row * encoder.frame->linesize[2] + x] = static_cast<uint8_t>(v);
				}
				else
				{
					encoder.frame->data[1][row * encoder.frame->linesize[1] + x * 2] = static_cast<uint8_t>(u);
					encoder.frame->data[1][row * encoder.frame->linesize[1] + x * 2 + 1] = static_cast<uint8_t>(v);
				}
			}
		}
		encoder.Send(i);
		take();
	}
	avcodec_send_frame(encoder.context, nullptr);
	take();
	av_packet_free(&packet);
	return true;
}

/** The video decoded again: its size, pictures, length, and the colour in the middle of the game at each tenth of a second. */
struct Decoded
{
	QSize size;
	int pictures = 0;
	double seconds = 0;
	double sound_seconds = 0;
	double sound_from = -1; // when the tone is first heard
	int wrong = 0;
};

static Decoded Decode(const QString &path, const QPointF &game_middle)
{
	Decoded d;
	AVFormatContext *in = nullptr;
	if(avformat_open_input(&in, path.toUtf8().constData(), nullptr, nullptr) < 0 || avformat_find_stream_info(in, nullptr) < 0)
		return d;
	const int video = av_find_best_stream(in, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0), audio = av_find_best_stream(in, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
	AVCodecContext *context[2] = {};
	for(int i = 0; i < 2; i++)
	{
		const int stream = i ? audio : video;
		if(stream < 0)
			continue;
		const AVCodec *codec = avcodec_find_decoder(in->streams[stream]->codecpar->codec_id);
		context[i] = avcodec_alloc_context3(codec);
		avcodec_parameters_to_context(context[i], in->streams[stream]->codecpar);
		context[i]->pkt_timebase = in->streams[stream]->time_base;
		avcodec_open2(context[i], codec, nullptr);
	}
	AVPacket *packet = av_packet_alloc();
	AVFrame *frame = av_frame_alloc();
	const auto take = [&](int i) {
		while(context[i] && avcodec_receive_frame(context[i], frame) >= 0)
		{
			const double at = frame->best_effort_timestamp * av_q2d(in->streams[i ? audio : video]->time_base);
			if(i)
			{
				for(int s = 0; s < frame->nb_samples && d.sound_from < 0; s++)
				{
					if(std::fabs(reinterpret_cast<float *>(frame->data[0])[s]) > 0.1f)
						d.sound_from = at + static_cast<double>(s) / frame->sample_rate;
				}
				d.sound_seconds = std::max(d.sound_seconds, at + static_cast<double>(frame->nb_samples) / frame->sample_rate);
				continue;
			}
			d.size = QSize(frame->width, frame->height);
			const QImage image = ClipFrameImage(frame, ClipPart(), d.size);
			const uint32_t ms = static_cast<uint32_t>(std::lround(at * 1000));
			// Not right at a change of colour
			if(ms % 100 > 20 && ms % 100 < 80 && !Near(image.pixel(static_cast<int>(game_middle.x() * d.size.width()), static_cast<int>(game_middle.y() * d.size.height())), GameColour(ms + 1000), 22))
				d.wrong++;
			d.pictures++;
			d.seconds = at;
		}
	};
	while(av_read_frame(in, packet) >= 0)
	{
		const int i = packet->stream_index == audio ? 1 : 0;
		avcodec_send_packet(context[i], packet);
		av_packet_unref(packet);
		take(i);
	}
	for(int i = 0; i < 2; i++)
	{
		if(context[i])
			avcodec_send_packet(context[i], nullptr);
		take(i);
		avcodec_free_context(&context[i]);
	}
	av_frame_free(&frame);
	av_packet_free(&packet);
	avformat_close_input(&in);
	return d;
}

int main(int argc, char **argv)
{
	qputenv("QT_QPA_PLATFORM", qgetenv("QT_QPA_PLATFORM").isEmpty() ? "offscreen" : qgetenv("QT_QPA_PLATFORM"));
	QGuiApplication app(argc, argv);
	const QString keep = qEnvironmentVariable("CLIP_TEST_OUT");
	const QString out = keep.isEmpty() ? QDir::tempPath() : keep;
	QDir().mkpath(out);

	coplay::ClipBuffer buffer;
	buffer.SetOn(true);
	std::vector<coplay::ClipPerson> people(4);
	const char *names[4] = { "Alex", "Nova", "Leo", "Mia" };
	for(uint8_t i = 0; i < 4; i++)
	{
		people[i].slot = i;
		people[i].name = names[i];
	}
	people[0].self = true;
	people[2].left_out = true;
	buffer.People(people, 1000);
	const QColor cam_colours[4] = { QColor(120, 60, 200), QColor(40, 160, 220), QColor(250, 250, 0), QColor(230, 90, 160) };
	const QByteArray face = Jpeg(QColor(200, 120, 40), QSize(64, 64));
	buffer.Face(1, reinterpret_cast<const uint8_t *>(face.constData()), static_cast<size_t>(face.size()), 1000);
	for(uint32_t ms = 0; ms < kLength; ms += 100)
	{
		for(uint8_t i = 1; i < 4; i++)
		{
			// Nova's goes off after four seconds
			const QByteArray cam = i == 1 && ms >= 4000 ? QByteArray() : Jpeg(cam_colours[i], QSize(480, 270));
			buffer.Cam(i, reinterpret_cast<const uint8_t *>(cam.constData()), static_cast<size_t>(cam.size()), 1000 + ms);
		}
		buffer.Talk(ms / 1000 % 2 ? 2 : 0, 1000 + ms);
	}
	// Their controllers: Alex plays with a black one, Nova with a skin, Mia with a white Xbox controller; Nova has a nameplate
	QFile skin(QStringLiteral(FIXTURES "/skin-test.psrptskin")), key(QStringLiteral(FIXTURES "/skin-test.pub"));
	CHECK(skin.open(QIODevice::ReadOnly) && key.open(QIODevice::ReadOnly));
	skins::Store::Instance().SetPublicKey(QString::fromUtf8(key.readAll()).trimmed());
	const QByteArray skin_file = skin.readAll();
	buffer.Own(coplay::ClipPieceKind::Skin, 1, reinterpret_cast<const uint8_t *>(skin_file.constData()), static_cast<size_t>(skin_file.size()), 1000);
	const char *shapes[4] = { "ds", "ds", "ds", "xb" }, *colours[4] = { "PS5 (black)", "", "", "PS5" };
	for(uint8_t i = 0; i < 4; i++)
	{
		coplay::ClipStyle style;
		style.shape = shapes[i];
		style.colour = colours[i];
		style.plate = i == 1 ? "test-plate" : "";
		buffer.Style(i, style, 1000);
	}
	for(uint32_t ms = 0; ms < kLength; ms += 50)
	{
		coplay::PadState pad;
		pad.buttons = 1u << (ms / 500 % 12);
		pad.r2 = static_cast<uint8_t>(ms / 10);
		pad.left_x = static_cast<int16_t>(32000 * std::sin(ms / 400.0));
		pad.left_y = static_cast<int16_t>(32000 * std::cos(ms / 400.0));
		for(uint8_t i = 0; i < 4; i++)
			buffer.Pad(i, pad, 1000 + ms);
	}
	buffer.Emote(1, "free", 2, 5, 1000 + 2000);
	buffer.Entrance(3, "hello", "Mia", 4, 1000 + 3000);
	auto art = std::make_shared<ClipArt>();
	art->plates = R"j([{"id":"test-plate","name":"Test","ring":["#ff0000","#00ff00","#0000ff"],"glow":"rgba(255, 0, 0, 0.8)","text":["#ff8080","#80ff80"],"accent":["#ffffff"]}])j";
	// The game is silent for two and a half seconds, then a tone
	std::vector<int16_t> tone(960 * 2);
	for(uint32_t ms = 0; ms < kLength; ms += 20)
	{
		for(size_t i = 0; i < 960; i++)
			tone[i * 2] = tone[i * 2 + 1] = ms < 2500 ? 0 : static_cast<int16_t>(12000 * std::sin((ms * 48.0 + static_cast<double>(i)) * 440 * 6.283185307 / 48000));
		buffer.Audio(coplay::kClipGame, tone.data(), 960, 2, 48000, 1000 + ms);
	}
	std::string encoder;
	if(!FeedGame(buffer, 90, &encoder))
	{
		std::printf("skipped\n");
		return 0;
	}
	const std::shared_ptr<const coplay::Clip> clip = buffer.Take("Hollow Crown", 0, 1000 + kLength);
	CHECK(clip && clip->Length() == kLength);
	if(!clip)
		return 1;

	ClipRender render;
	QString error;
	CHECK(render.Open(clip, &error, art));
	CHECK(render.GameSize() == QSize(kGameWidth, kGameHeight) && render.Fps() == 60);
	// CLIP_TEST_SPEED=1: how long a picture takes, part by part (nothing else should run meanwhile)
	if(qEnvironmentVariableIsSet("CLIP_TEST_SPEED"))
	{
		const char *looks[][2] = { { "the game alone", R"({"cams":false,"pads":false,"names":2,"mark":false,"emotes":false,"entrances":false})" },
			{ "and the webcams", R"({"pads":false,"names":2,"mark":false,"emotes":false,"entrances":false})" },
			{ "and the controllers", R"({"names":2,"mark":false,"emotes":false,"entrances":false})" },
			{ "and plain names", R"({"names":1,"mark":false,"emotes":false,"entrances":false})" },
			{ "and nameplates", R"({"mark":false,"emotes":false,"entrances":false})" }, { "and the mark", R"({"emotes":false,"entrances":false})" },
			{ "and the emotes", R"({"entrances":false})" }, { "everything", "{}" } };
		for(const auto &look : looks)
		{
			render.Draw(1000, look[1], QSize(1920, 1080));
			QElapsedTimer clock;
			clock.start();
			for(int i = 0; i < 240; i++)
				render.Draw(1000 + static_cast<uint32_t>(i) * 1000 / 60, look[1], QSize(1920, 1080));
			std::printf("  %-20s %5.1f ms a picture\n", look[0], clock.elapsed() / 240.0);
		}
		return 0;
	}
	const QSize sizes[2] = { QSize(960, 540), QSize(540, 960) };
	for(int format = 0; format < 2; format++)
	{
		for(int layout = 0; layout < (format ? 3 : 1); layout++)
		{
			// Without the sounds and the entrance, which darkens the game: both are looked at below
			const QString look = QStringLiteral(R"({"format":%1,"layout":%2,"entrances":false,"extra":0})").arg(format).arg(layout);
			const QVariantMap scene = render.Scene(look);
			const auto rect = [](const QVariant &v) { const QVariantMap m = v.toMap(); return QRectF(m["x"].toDouble(), m["y"].toDouble(), m["w"].toDouble(), m["h"].toDouble()); };
			const QRectF game = rect(scene["game"]);
			const QSize whole(scene["width"].toInt(), scene["height"].toInt());
			const QVariantList scene_tiles = scene["tiles"].toList();
			CHECK(whole == (format ? QSize(1080, 1920) : QSize(1920, 1080)));
			if(whole.isEmpty())
				return 1;
			const double scale = static_cast<double>(sizes[format].width()) / whole.width();
			const QPoint middle((game.center() * scale).toPoint());
			// On, far on, and back again: always the moment asked for
			for(uint32_t ms : { 50u, 250u, 2750u, 5950u, 3350u, 150u, 3350u, 3450u, 1u })
			{
				const QImage image = render.Draw(ms, look, sizes[format]);
				CHECK(image.size() == sizes[format]);
				CHECK(Near(image.pixel(middle), GameColour(ms)));
			}
			const bool tiles = !(format && layout == 2);
			CHECK(scene_tiles.size() == (tiles ? 2 : 0)); // Nova and Mia; Leo asked to be left out
			CHECK(scene["pads"].toList().size() == (format && layout < 2 ? 1 : 3)); // on their webcams; Alex has none
			const QImage early = render.Draw(1050, look, sizes[format]), late = render.Draw(5050, look, sizes[format]);
			for(const QVariant &tile : scene_tiles)
			{
				const QRectF box = rect(tile.toMap()["at"]);
				const int slot = tile.toMap()["slot"].toInt();
				const QPoint at((QPointF(box.x() + box.width() * 0.8, box.y() + box.height() * 0.3) * scale).toPoint());
				CHECK(slot == 1 || slot == 3);
				CHECK(Near(early.pixel(at), cam_colours[slot], 20));
				CHECK(Near(late.pixel(at), cam_colours[slot], 20) == (slot == 3));
			}
			for(int y = 0; y < early.height(); y += 7)
			{
				for(int x = 0; x < early.width(); x += 7)
				{
					if(Near(early.pixel(x, y), cam_colours[2], 10))
					{
						CHECK(!"Leo is in the picture");
						y = early.height();
						break;
					}
				}
			}
			if(!keep.isEmpty())
				early.save(QStringLiteral("%1/clip-%2-%3.png").arg(out).arg(format ? "upright" : "wide").arg(layout));

			ClipVideo video;
			video.from_ms = 1000;
			video.to_ms = 5000;
			video.look = look;
			video.art = art;
			const std::atomic<bool> stop{ false };
			double last = 0;
			bool onward = true;
			QElapsedTimer clock;
			clock.start();
			const std::vector<uint8_t> made = MakeClipVideo(clip, video, [&](double part) { onward = onward && part >= last; last = part; }, stop, &error);
			CHECK(!made.empty() && onward && last == 1);
			std::printf("  %s %d: %zu KB in %.1f s with %s\n", format ? "upright" : "wide", layout, made.size() / 1024, clock.elapsed() / 1000.0, encoder.c_str());
			const QString path = QStringLiteral("%1/clip-%2-%3.mp4").arg(out).arg(format ? "upright" : "wide").arg(layout);
			{
				QFile file(path);
				CHECK(file.open(QIODevice::WriteOnly) && file.write(reinterpret_cast<const char *>(made.data()), static_cast<qint64>(made.size())) == static_cast<qint64>(made.size()));
			}
			const Decoded d = Decode(path, QPointF(game.center().x() / whole.width(), game.center().y() / whole.height()));
			CHECK(d.size == whole);
			CHECK(d.pictures == 240 && std::fabs(d.seconds - 3.983) < 0.01);
			CHECK(d.wrong == 0);
			CHECK(std::fabs(d.sound_from - 1.5) < 0.03 && std::fabs(d.sound_seconds - 4) < 0.05);
			if(d.wrong || d.pictures != 240 || std::fabs(d.sound_from - 1.5) >= 0.03)
				std::printf("    %d pictures, %d wrong, to %.3f s, sound from %.3f to %.3f\n", d.pictures, d.wrong, d.seconds, d.sound_from, d.sound_seconds);
			if(keep.isEmpty())
				QFile::remove(path);
		}
	}
	if(!keep.isEmpty())
	{
		// The clip itself, to look at what this computer's encoder wrote
		QFile file(out + QStringLiteral("/made.ctclip"));
		CHECK(file.open(QIODevice::WriteOnly) && clip->Write([&](const void *data, size_t size) { return file.write(static_cast<const char *>(data), static_cast<qint64>(size)) == static_cast<qint64>(size); }));
	}
	// Everything that is drawn over the game, each on and off: it shows where it is, and nothing else changes
	const QSize full(1920, 1080);
	const auto differs = [](const QImage &a, const QImage &b, const QRectF &in) {
		int n = 0;
		const QRect box = in.toRect() & a.rect();
		for(int y = box.top(); y <= box.bottom(); y += 2)
		{
			for(int x = box.left(); x <= box.right(); x += 2)
				n += !Near(a.pixel(x, y), QColor(b.pixel(x, y)), 10);
		}
		return n;
	};
	const auto shot = [&](uint32_t ms, const QString &look, const QString &name) {
		const QImage image = render.Draw(ms, look, full);
		if(!keep.isEmpty())
			image.save(QStringLiteral("%1/over-%2.png").arg(out, name));
		return image;
	};
	const QRectF all(0, 0, 1920, 1080), pads(34, 700, 840, 380), middle_part(500, 350, 400, 400);
	const QImage usual = shot(2400, "{}", "usual");
	const QImage without = shot(2400, R"({"pads":false})", "no-pads"), one = shot(2400, R"({"noPad":[1]})", "no-nova"), plain = shot(2400, R"({"names":1})", "plain");
	CHECK(differs(usual, without, pads) > 5000 && differs(usual, without, QRectF(1000, 0, 900, 600)) == 0);
	CHECK(differs(usual, one, pads) > 1000);
	CHECK(differs(usual, plain, all) > 50 && differs(usual, plain, middle_part) == 0); // Nova's ring and name in colours
	const QImage still = shot(2400, R"({"emotes":false})", "no-emote");
	CHECK(differs(usual, still, middle_part) > 300 && differs(usual, still, pads) == 0);
	const QImage added = shot(2400, R"({"emotes":false,"added":[{"pack":"free","index":0,"ms":900,"x":0.7,"y":0.55,"size":1.4}]})", "added");
	CHECK(differs(still, added, QRectF(1150, 400, 400, 400)) > 1000 && differs(still, added, middle_part) == 0);
	CHECK(differs(shot(4600, R"({"entrances":false})", "no-entrance"), shot(4600, "{}", "entrance"), QRectF(600, 200, 800, 300)) > 5000);
	const QImage text = shot(1500, R"({"text":"Wait for it","textFirst":true,"textAt":1})", "text");
	CHECK(differs(text, shot(1500, "{}", "no-text"), middle_part.adjusted(0, 0, 600, 0)) > 2000);
	CHECK(differs(render.Draw(4700, R"({"text":"Wait","textFirst":true,"textAt":1,"entrances":false})", full, 1500), shot(4700, R"({"entrances":false})", "after"), all) == 0);
	CHECK(differs(shot(2400, R"({"zoom":2,"x":1,"y":0})", "zoom"), usual, middle_part) < 60); // one colour, zoomed or not, but for the emote's edge
	// The same moment drawn again after another is the same picture
	CHECK(differs(shot(2400, "{}", "again"), usual, all) == 0); // (Linux rounds the edges of coloured letters a touch differently the second time)
	// The sounds: the emote's and the entrance's, as loud as chosen; nobody's where it is switched off
	coplay::ClipSound heard = render.Sound(R"({"voice":40,"noVoice":[1,3],"extra":50})");
	CHECK(heard.game == 100 && heard.voice == 40 && heard.silent == std::vector<uint8_t>({ 1, 3 }) && heard.extra.size() == 2);
	if(heard.extra.size() == 2)
		CHECK(heard.extra[0].ms == 2000 && heard.extra[0].gain == 27 && heard.extra[0].samples->size() > 48000 && heard.extra[1].ms == 3000 && heard.extra[1].gain == 40);
	heard = render.Sound(R"({"voices":false,"extra":0})");
	CHECK(heard.voice == 0 && heard.extra.empty());

	// Stopped early, and nothing to make
	const std::atomic<bool> stopped{ true };
	ClipVideo video;
	video.to_ms = 5000;
	error.clear();
	CHECK(MakeClipVideo(clip, video, {}, stopped, &error).empty() && error.isEmpty());
	const std::atomic<bool> go{ false };
	video.from_ms = 4990;
	CHECK(MakeClipVideo(clip, video, {}, go, &error).empty() && !error.isEmpty());
	auto empty = std::make_shared<coplay::Clip>();
	empty->end_ms = 1000;
	CHECK(!render.Open(empty, &error) && !error.isEmpty());

	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
