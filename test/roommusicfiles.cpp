// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The room's music player (gui/src/roommusicfiles.cpp): a folder in album order, tags and the
// folder's cover, playing in real time as Opus, the next track by itself, pause, seek, repeat,
// shuffle and removing what plays. With WAV files the test writes itself. Run: build/gui/musicfiles-test

#include "roommusicfiles.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QTemporaryDir>
#include <QTimer>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <functional>

static int failures = 0;

#define CHECK(x) do { if(!(x)) { std::printf("    FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); failures++; } } while(0)

static bool WaitFor(const std::function<bool()> &done, int ms = 5000)
{
	QElapsedTimer clock;
	clock.start();
	while(!done() && clock.elapsed() < ms)
	{
		QEventLoop loop;
		QTimer::singleShot(5, &loop, &QEventLoop::quit);
		loop.exec();
	}
	return done();
}

static void Rest(int ms)
{
	WaitFor([] { return false; }, ms);
}

/** A WAV file of `seconds` of a tone, with RIFF INFO tags (title, artist, album) where given. */
static void WriteWav(const QString &path, double seconds, double hz, const QByteArray &title, const QByteArray &artist,
	const QByteArray &album)
{
	const int rate = 44100; // not 48 kHz: the player resamples
	const int frames = static_cast<int>(seconds * rate);
	QByteArray pcm;
	for(int i = 0; i < frames; i++)
	{
		const int16_t v = static_cast<int16_t>(std::sin(2 * M_PI * hz * i / rate) * 8000);
		for(int c = 0; c < 2; c++)
			pcm.append(reinterpret_cast<const char *>(&v), 2);
	}
	auto u32 = [](uint32_t v) { return QByteArray(reinterpret_cast<const char *>(&v), 4); };
	auto u16 = [](uint16_t v) { return QByteArray(reinterpret_cast<const char *>(&v), 2); };
	QByteArray info = "INFO";
	auto tag = [&](const char *id, const QByteArray &text) {
		if(text.isEmpty())
			return;
		QByteArray t = text + '\0';
		if(t.size() % 2)
			t += '\0';
		info += QByteArray(id) + u32(static_cast<uint32_t>(t.size())) + t;
	};
	tag("INAM", title);
	tag("IART", artist);
	tag("IPRD", album);
	QByteArray fmt = u16(1) + u16(2) + u32(rate) + u32(rate * 4) + u16(4) + u16(16);
	QByteArray body = "WAVE" + QByteArray("fmt ") + u32(16) + fmt;
	if(info.size() > 4)
		body += "LIST" + u32(static_cast<uint32_t>(info.size())) + info;
	body += "data" + u32(static_cast<uint32_t>(pcm.size())) + pcm;
	QFile f(path);
	f.open(QIODevice::WriteOnly);
	f.write("RIFF" + u32(static_cast<uint32_t>(body.size())) + body);
}

int main(int argc, char **argv)
{
	QGuiApplication app(argc, argv);
	QTemporaryDir dir;
	const QString album = dir.filePath(QStringLiteral("Album"));
	QDir().mkpath(album);
	// "2" before "10", whatever the order on the disk
	WriteWav(album + QStringLiteral("/10 Third.wav"), 0.5, 660, "Third song", "Band", "The album");
	WriteWav(album + QStringLiteral("/01 First.wav"), 0.5, 440, "First song", "Band", "The album");
	WriteWav(album + QStringLiteral("/2 Second.wav"), 0.5, 550, "", "", "");
	QImage cover(800, 600, QImage::Format_RGB32);
	cover.fill(QColor(140, 82, 255));
	cover.save(album + QStringLiteral("/cover.jpg"), "JPEG", 95);

	std::atomic<int> frames{0};
	std::atomic<int> samples{0};
	RoomMusicFiles::Callbacks cb;
	cb.on_opus = [&frames](const uint8_t *, size_t size) {
		if(size > 0)
			frames++;
	};
	cb.on_samples = [&samples](const int16_t *, size_t n) { samples += static_cast<int>(n); };
	RoomMusicFiles player(cb);

	std::printf("a folder, in the order of its album, with its tags and cover\n");
	CHECK(RoomMusicFiles::FilesIn(album).size() == 3);
	player.Add({ album }, false);
	CHECK(player.Tracks().size() == 3);
	CHECK(player.Tracks()[0].path.endsWith(QStringLiteral("01 First.wav")));
	CHECK(player.Tracks()[1].path.endsWith(QStringLiteral("2 Second.wav")));
	CHECK(player.Tracks()[2].path.endsWith(QStringLiteral("10 Third.wav")));
	CHECK(WaitFor([&] { return player.Tracks()[2].read; }));
	CHECK(player.Tracks()[0].title == QStringLiteral("First song") && player.Tracks()[0].artist == QStringLiteral("Band"));
	CHECK(player.Tracks()[0].album == QStringLiteral("The album"));
	CHECK(player.Tracks()[1].title == QStringLiteral("2 Second")); // no tags: its name
	CHECK(player.Tracks()[0].duration_ms > 400 && player.Tracks()[0].duration_ms < 600);
	CHECK(!player.Tracks()[0].cover.isEmpty() && player.Tracks()[0].cover == player.Tracks()[2].cover);
	CHECK(MusicCoverProvider::Has(player.Tracks()[0].cover));
	CHECK(frames == 0 && player.Current() == -1 && !player.Playing());

	std::printf("playing in real time, and the next track by itself\n");
	player.Play(0);
	CHECK(player.Current() == 0 && player.Playing());
	const QByteArray room_cover = player.RoomCover();
	CHECK(!room_cover.isEmpty() && room_cover.size() <= 48 * 1024);
	QImage small;
	CHECK(small.loadFromData(room_cover, "JPEG") && small.width() == 320 && small.height() == 320);
	const quint32 first_number = player.TrackNumber();
	Rest(300);
	CHECK(frames >= 10 && frames <= 20);
	CHECK(player.PositionMs() >= 200 && player.PositionMs() <= 400);
	CHECK(WaitFor([&] { return player.Current() == 1; }, 2000));
	CHECK(player.TrackNumber() != first_number && player.Playing());

	std::printf("pause and go on\n");
	player.SetPlaying(false);
	Rest(60);
	const int paused_at = frames;
	Rest(200);
	CHECK(frames == paused_at);
	player.SetPlaying(true);
	Rest(200);
	CHECK(frames > paused_at + 5);

	std::printf("seek, previous, next\n");
	player.Play(2);
	player.Seek(300);
	CHECK(player.PositionMs() == 300);
	player.Previous(); // only just begun since the seek? past 3 s it would restart: here, the one before
	CHECK(player.Current() == 1);
	player.Next();
	CHECK(player.Current() == 2);

	std::printf("the end of the list, without repeat: ready at its start, quiet\n");
	player.SetRepeat(RoomMusicFiles::kRepeatOff);
	CHECK(WaitFor([&] { return !player.Playing(); }, 2000));
	CHECK(player.Current() == 0);
	Rest(100);
	const int quiet = frames;
	Rest(200);
	CHECK(frames == quiet);

	std::printf("repeat the whole list\n");
	player.SetRepeat(RoomMusicFiles::kRepeatAll);
	player.Play(2);
	CHECK(WaitFor([&] { return player.Current() == 0 && player.Playing(); }, 2000));

	std::printf("repeat one track\n");
	player.SetRepeat(RoomMusicFiles::kRepeatOne);
	const quint32 before = player.TrackNumber();
	CHECK(WaitFor([&] { return player.TrackNumber() != before; }, 2000));
	CHECK(player.Current() == 0 && player.Playing());

	std::printf("shuffle plays each once a round\n");
	player.SetRepeat(RoomMusicFiles::kRepeatOff);
	player.SetShuffle(true);
	player.Play(1);
	QList<int> seen{ 1 };
	for(int i = 0; i < 2; i++)
	{
		const quint32 n = player.TrackNumber();
		CHECK(WaitFor([&] { return player.TrackNumber() != n; }, 2000));
		seen.append(player.Current());
	}
	std::sort(seen.begin(), seen.end());
	CHECK(seen == QList<int>({ 0, 1, 2 }));
	CHECK(WaitFor([&] { return !player.Playing(); }, 2000));
	player.SetShuffle(false);

	std::printf("removing what plays: the next one goes on\n");
	player.SetRepeat(RoomMusicFiles::kRepeatAll);
	player.Play(1);
	player.Remove(1);
	CHECK(player.Tracks().size() == 2 && player.Current() == 1 && player.Playing());
	CHECK(player.Tracks()[1].title == QStringLiteral("Third song"));
	player.Move(1, 0);
	CHECK(player.Current() == 0 && player.Tracks()[0].title == QStringLiteral("Third song"));

	std::printf("a file that is gone is skipped\n");
	QFile::remove(album + QStringLiteral("/10 Third.wav"));
	player.Play(0);
	CHECK(player.Current() == 1 && player.Playing());

	std::printf("covers: a room's go with it, the player's own come back in a long list\n");
	const QString own = player.Tracks()[0].cover;
	MusicCoverProvider covers;
	QSize size;
	auto shown = [&](const QString &id) { return covers.requestImage(id + QStringLiteral("/1"), &size, QSize()); };
	CHECK(shown(own).size() == QSize(640, 480) && size == QSize(640, 480));
	QImage small_cover(64, 64, QImage::Format_RGB32);
	small_cover.fill(Qt::red);
	for(int i = 0; i < 3 * MusicCoverProvider::kMost; i++)
	{
		MusicCoverProvider::Set(QStringLiteral("room-%1").arg(i), small_cover);
		CHECK(!shown(QStringLiteral("room-0")).isNull()); // looked at all the time: it stays
	}
	int kept = 0;
	for(int i = 0; i < 3 * MusicCoverProvider::kMost; i++)
		kept += MusicCoverProvider::Has(QStringLiteral("room-%1").arg(i));
	CHECK(kept == MusicCoverProvider::kMost && !MusicCoverProvider::Has(QStringLiteral("room-1")));
	CHECK(MusicCoverProvider::Has(own) && shown(own).size() == QSize(320, 320)); // from the room's small one
	MusicCoverProvider::ForgetRoom();
	CHECK(!MusicCoverProvider::Has(QStringLiteral("room-0")) && shown(QStringLiteral("room-0")).isNull() && MusicCoverProvider::Has(own));

	std::printf("cleared: nothing plays\n");
	player.Clear();
	CHECK(!MusicCoverProvider::Has(own));
	CHECK(player.Tracks().isEmpty() && player.Current() == -1 && !player.Playing());
	Rest(100);
	const int cleared = frames;
	Rest(150);
	CHECK(frames == cleared);
	CHECK(samples > 0);

	std::printf("a file whose cover is no picture has none\n");
	const QString odd = dir.filePath(QStringLiteral("Odd"));
	QDir().mkpath(odd);
	WriteWav(odd + QStringLiteral("/1 Odd.wav"), 0.2, 440, "Odd", "", "");
	QFile svg(odd + QStringLiteral("/cover.jpg"));
	CHECK(svg.open(QIODevice::WriteOnly));
	svg.write("<svg xmlns='http://www.w3.org/2000/svg' width='64' height='64'><rect width='64' height='64' fill='red'/></svg>");
	svg.close();
	player.Add({ odd }, false);
	CHECK(WaitFor([&] { return player.Tracks().size() == 1 && player.Tracks()[0].read; }));
	CHECK(player.Tracks()[0].title == QStringLiteral("Odd") && player.Tracks()[0].cover.isEmpty());

	std::printf("%s\n", failures ? "FAILED" : "all passed");
	return failures ? 1 : 0;
}
