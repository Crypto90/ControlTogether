// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Clips in the app (gui/src/clips.cpp) without a session and without the player's settings (test/clips has
// stand-ins): keeping one, the list of the kept ones, opening one, its cut, its choices, its video. Everything
// goes into Qt's own test folders. Run build/gui/clips-test.

#include "clips.h"
#include "clips/makeclip.h"
#include "settings.h"
#include "streamsession.h"

#include <coplay/socket.h>

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QStandardPaths>

#include <cstdio>

Q_LOGGING_CATEGORY(chiakiGui, "chiaki.gui", QtCriticalMsg);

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

/** What a signal said each time. */
template<class Sender, class Value> static std::shared_ptr<QList<QVariant>> Heard(Sender *from, void (Sender::*signal)(Value))
{
	auto list = std::make_shared<QList<QVariant>>();
	QObject::connect(from, signal, from, [list](const auto &value) { list->append(QVariant::fromValue(value)); });
	return list;
}

static bool Wait(const std::function<bool()> &until, int ms = 8000)
{
	QElapsedTimer clock;
	clock.start();
	while(!until())
	{
		if(clock.elapsed() > ms)
			return false;
		QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
	}
	return true;
}

/** Five seconds of a session that ends now, or a moment ago: encoding them takes a little. */
static bool Feed()
{
	coplay::ClipBuffer &pieces = ClipPieces();
	const uint64_t begin = coplay::NowMs() - 5000;
	std::vector<coplay::ClipPerson> people(3);
	people[0].name = "Alex";
	people[0].self = true;
	people[1].slot = 1;
	people[1].name = "Nova";
	people[2].slot = 2;
	people[2].name = "Leo";
	pieces.People(people, begin);
	QImage cam(320, 180, QImage::Format_RGB32);
	cam.fill(QColor(40, 160, 220));
	const QByteArray jpeg = JpegOf(cam);
	for(int i = 0; i < 50; i++)
		pieces.Cam(1, reinterpret_cast<const uint8_t *>(jpeg.constData()), static_cast<size_t>(jpeg.size()), begin + static_cast<uint64_t>(i) * 100);
	coplay::ClipStyle style;
	style.shape = "ds";
	pieces.Style(1, style, begin);
	coplay::PadState pad;
	pad.buttons = 1;
	pieces.Pad(1, pad, begin + 1000);
	const std::vector<int16_t> tone(960 * 2, 3000);
	for(int i = 0; i < 250; i++)
	{
		pieces.Audio(coplay::kClipGame, tone.data(), 960, 2, 48000, begin + static_cast<uint64_t>(i) * 20);
		pieces.Audio(coplay::kClipVoice + 1, tone.data(), 960, 1, 48000, begin + static_cast<uint64_t>(i) * 20);
	}
	return FeedPaintedGame(pieces, QSize(640, 360), 30, 60, begin, 5000, [](QImage &image, uint32_t ms) {
		image.fill(QColor::fromHsv(static_cast<int>(ms / 10 % 360), 180, 200));
	});
}

int main(int argc, char **argv)
{
	// Windows' Qt has no "offscreen": QT_QPA_PLATFORM=windows there
	if(qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
		qputenv("QT_QPA_PLATFORM", "offscreen");
	qputenv("SDL_AUDIODRIVER", "dummy");
	QGuiApplication app(argc, argv);
	QCoreApplication::setApplicationName(QStringLiteral("clips-test"));
	QStandardPaths::setTestModeEnabled(true);
	const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/clips");
	QDir(folder).removeRecursively();
	SDL_Init(SDL_INIT_AUDIO);

	Settings settings;
	StreamSession session;
	QString newest;
	{
		Clips clips(&settings);
		const auto saved = Heard(&clips, &Clips::saved), refused = Heard(&clips, &Clips::saveFailed);
		// Without a session, switched off, and before anything played
		CHECK(clips.save() == 0 && refused->isEmpty());
		clips.SetSession(&session);
		CHECK(session.begun == 1 && ClipPieces().On());
		CHECK(clips.save() == 0 && refused->size() == 1);
		clips.setWanted(false);
		CHECK(!ClipPieces().On() && !settings.wanted);
		CHECK(clips.save() == 0 && refused->size() == 2);
		clips.setWanted(true);
		CHECK(ClipPieces().On() && session.begun == 2);
		// How long: one of the choices, kept, and anything else kept is the usual one
		CHECK(clips.seconds() == 30 && clips.lengths() == QList<int>({ 15, 30, 60, 120 }));
		clips.setSeconds(120);
		CHECK(clips.seconds() == 120 && settings.seconds == 120 && ClipPieces().On() && session.begun == 2);
		settings.seconds = 47;
		CHECK(clips.seconds() == 30);
		clips.setSeconds(60);
		CHECK(clips.words(60) == "60 seconds" && clips.words(120) == "2 minutes");
		if(!Feed())
		{
			std::printf("no H.264 encoder here: skipped\n");
			return 0;
		}
		clips.setProperty("game", QStringLiteral("Hollow: Crown"));
		// The controller's way; a second press right after it makes no second clip
		emit session.clipComboPressed();
		CHECK(clips.saving() && session.told >= 5 && session.told <= 12);
		CHECK(clips.save() == 0);
		CHECK(Wait([&] { return saved->size() == 1; }));
		CHECK(!clips.saving() && clips.kept().size() == 1);
		const QVariantMap kept = clips.kept().value(0).toMap();
		newest = kept.value("id").toString();
		CHECK(kept.value("game") == "Hollow: Crown" && kept.value("people") == "Nova and Leo" && kept.value("seconds") == session.told);
		CHECK(kept.value("thumb").toString().startsWith("data:image/jpeg;base64,"));
		CHECK(QFile::exists(folder + "/" + newest + ".ctclip"));
		// Another session: nothing of the last one is left in memory
		StreamSession next;
		clips.SetSession(&next);
		CHECK(clips.save() == 0);
		clips.SetSession(nullptr);
		CHECK(!ClipPieces().On());
	}
	{
		// The app started again: the kept one is still there, and ids go nowhere else on the disk
		Clips clips(&settings);
		CHECK(clips.kept().size() == 1 && clips.kept().value(0).toMap().value("id") == newest);
		CHECK(!clips.open("../" + newest) && !clips.open("1"));
		QStringList asked;
		clips.SetArtSource([&asked](const ClipNeeds &needs) {
			asked << QStringList(needs.packs.begin(), needs.packs.end());
			return std::make_shared<const ClipArt>();
		});
		ClipEditor *e = clips.open(newest);
		CHECK(e && Wait([&] { return e->ready(); }));
		if(!e)
			return 1;
		CHECK(e->game() == "Hollow: Crown" && e->people() == "Nova and Leo" && e->problem().isEmpty());
		CHECK(e->length() >= 4900 && e->length() <= 12500 && e->from() == 0 && e->to() == e->length());
		// Everybody in it, oneself first, with what there is of them
		const QVariantList players = e->players();
		CHECK(players.size() == 3 && players.value(0).toMap().value("self").toBool() && players.value(1).toMap().value("name") == "Nova");
		CHECK(players.value(1).toMap().value("cam").toBool() && players.value(1).toMap().value("voice").toBool() && players.value(1).toMap().value("pad").toBool());
		CHECK(!players.value(2).toMap().value("cam").toBool() && !players.value(2).toMap().value("pad").toBool());
		CHECK(e->info().contains("\"gameWidth\":640") && e->info().contains("Nova"));
		CHECK(Wait([&] { return !e->Image().isNull() && e->strip().size() == 12 && e->layouts().size() == 3; }));
		CHECK(e->Image().size() == QSize(1280, 720));
		// The cut: never less than a second, never out of the clip
		e->setFrom(1500);
		CHECK(e->from() == 1500 && e->position() == 1500);
		e->setTo(2000);
		CHECK(e->to() == 2500);
		e->setFrom(99999);
		CHECK(e->from() == 1500);
		e->setTo(99999);
		CHECK(e->to() == e->length());
		e->setFrom(-5);
		CHECK(e->from() == 0);
		// What it shows: an upright one is drawn upright; the mark is a member's to leave out
		e->setLook(R"({"format":1,"layout":2})");
		CHECK(Wait([&] { return e->Image().size() == QSize(720, 1280); }));
		e->setLook(R"({"format":1,"mark":false})");
		CHECK(e->look().contains("\"mark\":true") && !e->mayLeaveOutMark());
		e->keep("{\"format\":1}");
		CHECK(settings.look == "{\"format\":1}" && e->savedLook() == settings.look);
		// A pack it needs is asked for once; when more of it came, again
		CHECK(asked.isEmpty());
		e->setLook(R"({"format":1,"added":[{"pack":"pirates","index":1,"ms":500,"x":0.5,"y":0.5,"size":1}]})");
		CHECK(asked == QStringList({ "pirates" }));
		e->setLook(R"({"format":1,"zoom":2,"added":[{"pack":"pirates","index":1,"ms":500,"x":0.7,"y":0.5,"size":1}]})");
		CHECK(asked.size() == 1);
		emit clips.artChanged();
		CHECK(Wait([&] { return asked.size() == 2; }));
		// It plays on its own clock and stops where the cut ends, back at its beginning
		e->setTo(1200);
		e->play();
		CHECK(e->playing() && e->position() == 0);
		CHECK(Wait([&] { return e->position() > 300; }, 2000));
		CHECK(Wait([&] { return !e->playing(); }, 3000));
		CHECK(e->position() == 0);
		e->setTo(99999);
		// A file's name: the game's without what a file may not have in it, the day, the format
		const QString name = e->suggestedFile().fileName();
		CHECK(name.startsWith("Hollow Crown 20") && name.endsWith(" upright.mp4") && !name.contains(':'));

		const QString out = QDir::tempPath() + "/clips-test.mp4";
		QFile::remove(out);
		const auto done = Heard(e, &ClipEditor::videoDone), broken = Heard(e, &ClipEditor::videoFailed);
		e->setFrom(1000);
		e->setTo(3000);
		e->makeVideo(QUrl::fromLocalFile(QDir::tempPath() + "/clips-test")); // without its ending
		CHECK(e->progress() == 0);
		CHECK(Wait([&] { return done->size() == 1; }, 60000));
		CHECK(e->progress() == -1 && QFile(out).size() > 10000 && broken->isEmpty());
		QFile::remove(out);
		// Stopped: no file, no word of it
		e->makeVideo(QUrl::fromLocalFile(out));
		e->stopVideo();
		CHECK(Wait([&] { return e->progress() < 0; }, 60000));
		QCoreApplication::processEvents();
		CHECK(!QFile::exists(out) && done->size() == 1 && broken->isEmpty());
		// Where nothing can be written it says so
		e->makeVideo(QUrl::fromLocalFile("/nowhere/at/all/clip.mp4"));
		CHECK(Wait([&] { return broken->size() == 1; }, 60000) && !broken->value(0).toString().isEmpty());
		e->close();
		QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

		// A member: the mark may go, and last time's choices are there
		settings.supporter_key = "member";
		e = clips.open(newest);
		CHECK(e->savedLook() == "{\"format\":1}" && e->mayLeaveOutMark());
		e->setLook(R"({"mark":false})");
		CHECK(e->look() == R"({"mark":false})");
		// Closed at once, while it still reads
		delete e;
		// A file that is damaged
		QFile file(folder + "/" + newest + ".ctclip");
		CHECK(file.open(QIODevice::WriteOnly) && file.write("CTCLIP1\nnothing") > 0);
		file.close();
		e = clips.open(newest);
		CHECK(Wait([&] { return !e->problem().isEmpty(); }) && !e->ready());
		e->play();
		e->seek(100);
		e->makeVideo(QUrl::fromLocalFile(out));
		CHECK(!e->playing() && e->progress() < 0);
		delete e;

		clips.remove("../x");
		CHECK(clips.kept().size() == 1);
		clips.remove(newest);
		CHECK(clips.kept().isEmpty() && QDir(folder).entryList(QDir::Files).isEmpty());
	}
	{
		// Ten are kept, and no more than two gigabytes; the newest always
		const qint64 giga = 1024ll * 1024 * 1024;
		CHECK(Clips::Staying({}) == 0 && Clips::Staying(QList<qint64>(12, 140ll * 1024 * 1024)) == 10);
		CHECK(Clips::Staying(QList<qint64>(10, giga / 2)) == 4 && Clips::Staying({ 3 * giga, 1 }) == 1 && Clips::Staying({ giga, giga, 1 }) == 2);
		// The oldest goes when there is another
		for(int i = 0; i < 12; i++)
		{
			const QString id = QString::number(1790000000000ll + i);
			QFile clip(folder + "/" + id + ".ctclip"), words(folder + "/" + id + ".json");
			CHECK(clip.open(QIODevice::WriteOnly) && words.open(QIODevice::WriteOnly) && words.write("{\"game\":\"x\"}") > 0);
		}
		Clips clips(&settings);
		CHECK(clips.kept().size() == 12 && clips.kept().value(0).toMap().value("id") == "1790000000011");
		clips.SetSession(&session);
		const auto saved = Heard(&clips, &Clips::saved);
		CHECK(Feed() && clips.save() >= 5 && Wait([&] { return saved->size() == 1; }));
		CHECK(clips.kept().size() == Clips::kKept && QDir(folder).entryList({ "*.ctclip" }, QDir::Files).size() == Clips::kKept);
		CHECK(QFile::exists(folder + "/1790000000011.ctclip") && !QFile::exists(folder + "/1790000000001.ctclip"));
		clips.SetSession(nullptr);
	}
	QDir(folder).removeRecursively();
	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
