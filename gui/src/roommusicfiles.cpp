// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "roommusicfiles.h"
#include "safeimage.h"
#include "sounddecoder.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QRandomGenerator>
#include <QSet>
#include <QtConcurrentRun>

#include <opus/opus.h>

#include <algorithm>
#include <chrono>

namespace {

constexpr int kRate = 48000;
constexpr int kFrame = 960; // 20 ms
constexpr int kBitrate = 128000;
/** More than this many entries make no sense to a room, and a whole disk dropped by mistake stops here. */
constexpr int kMaxTracks = 5000;
/** The cover the room gets: square, at most this wide, and at most coplay::kMusicCoverMax bytes. */
constexpr int kRoomCoverSide = 320;
constexpr int kRoomCoverBytes = 48 * 1024;
/** The cover the host's own player shows. */
constexpr int kShownCoverSide = 640;
/** The cover in a music file may be this large; it is made smaller as it is read. */
constexpr uint32_t kFileCoverSide = 6000;
/** What the covers of another player's music are called, from which on the host's own are told apart. */
const QLatin1String kRoomPrefix("room-");

struct CoverStore
{
	QMutex mutex;
	QHash<QString, QImage> images;
	/** The ids of `images`, the one shown longest ago first. */
	QStringList order;
	QHash<QString, QByteArray> own;

	/** With the mutex, as the others. */
	void Keep(const QString &id, const QImage &image)
	{
		order.removeOne(id);
		order.append(id);
		images.insert(id, image);
		while(order.size() > MusicCoverProvider::kMost)
			images.remove(order.takeFirst());
	}

	void Forget(bool room)
	{
		for(auto it = order.begin(); it != order.end();)
		{
			if(it->startsWith(kRoomPrefix) != room)
			{
				++it;
				continue;
			}
			images.remove(*it);
			it = order.erase(it);
		}
		if(!room)
			own.clear();
	}
};

CoverStore &Covers()
{
	static CoverStore store;
	return store;
}

/** A picture's bytes as a square JPEG for the room, small enough to travel. */
QByteArray RoomJpeg(const QImage &image)
{
	if(image.isNull())
		return QByteArray();
	const int side = std::min(image.width(), image.height());
	const QImage square = image.copy((image.width() - side) / 2, (image.height() - side) / 2, side, side)
		.scaled(kRoomCoverSide, kRoomCoverSide, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
		.convertToFormat(QImage::Format_RGB888);
	for(int quality = 85; quality >= 40; quality -= 10)
	{
		QByteArray out;
		QBuffer buffer(&out);
		buffer.open(QIODevice::WriteOnly);
		if(square.save(&buffer, "JPEG", quality) && out.size() <= kRoomCoverBytes)
			return out;
	}
	return QByteArray();
}

/** A picture of the album next to the file, where the file has none in it. */
QByteArray FolderCover(const QString &path)
{
	const QDir dir = QFileInfo(path).dir();
	static const QStringList names = { QStringLiteral("cover"), QStringLiteral("folder"), QStringLiteral("front"),
		QStringLiteral("album"), QStringLiteral("albumart") };
	const QStringList files = dir.entryList({ QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"), QStringLiteral("*.png") },
		QDir::Files | QDir::Readable);
	for(const QString &name : names)
	{
		for(const QString &file : files)
		{
			if(QFileInfo(file).completeBaseName().compare(name, Qt::CaseInsensitive) != 0)
				continue;
			QFile f(dir.filePath(file));
			if(f.size() > 0 && f.size() < 16 * 1024 * 1024 && f.open(QIODevice::ReadOnly))
				return f.readAll();
		}
	}
	return QByteArray();
}

/** "03 - Midnight_City" for a file without tags: its name, as readable as it gets. */
QString NameOf(const QString &path)
{
	QString name = QFileInfo(path).completeBaseName();
	name.replace(QLatin1Char('_'), QLatin1Char(' '));
	return name.simplified();
}

/** "2 Song" < "10 Song" < "b": runs of digits as numbers, the rest without case. */
bool NaturalLess(const QString &a, const QString &b)
{
	qsizetype i = 0, j = 0;
	while(i < a.size() && j < b.size())
	{
		if(a[i].isDigit() && b[j].isDigit())
		{
			qsizetype ie = i, je = j;
			while(ie < a.size() && a[ie].isDigit())
				ie++;
			while(je < b.size() && b[je].isDigit())
				je++;
			// Without leading zeros, the longer number is the larger
			QStringView na = QStringView(a).mid(i, ie - i), nb = QStringView(b).mid(j, je - j);
			while(na.size() > 1 && na.front() == QLatin1Char('0'))
				na = na.mid(1);
			while(nb.size() > 1 && nb.front() == QLatin1Char('0'))
				nb = nb.mid(1);
			if(na.size() != nb.size())
				return na.size() < nb.size();
			const int c = na.compare(nb);
			if(c != 0)
				return c < 0;
			i = ie;
			j = je;
			continue;
		}
		const QChar ca = a[i].toCaseFolded(), cb = b[j].toCaseFolded();
		if(ca != cb)
			return ca < cb;
		i++;
		j++;
	}
	return a.size() - i < b.size() - j;
}

} // namespace

// ------------------------------------------------------------------ the list

QStringList RoomMusicFiles::Extensions()
{
	return { QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("ogg"), QStringLiteral("oga"), QStringLiteral("opus"),
		QStringLiteral("wav"), QStringLiteral("m4a"), QStringLiteral("aac") };
}

QString RoomMusicFiles::DialogFilter()
{
	QStringList patterns;
	for(const QString &e : Extensions())
		patterns.append(QStringLiteral("*.") + e);
	return tr("Music (%1)").arg(patterns.join(QLatin1Char(' ')));
}

QStringList RoomMusicFiles::FilesIn(const QString &folder)
{
	QStringList patterns;
	for(const QString &e : Extensions())
		patterns.append(QStringLiteral("*.") + e);
	QStringList files;
	QDirIterator it(folder, patterns, QDir::Files | QDir::Readable, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
	while(it.hasNext() && files.size() < kMaxTracks)
		files.append(it.next());
	// "2 Song" before "10 Song": numbers as numbers, folder by folder (QCollator's numeric mode
	// needs ICU, which not every Qt has)
	std::sort(files.begin(), files.end(), [](const QString &a, const QString &b) {
		const QString da = QFileInfo(a).path(), db = QFileInfo(b).path();
		if(da != db)
			return NaturalLess(da, db);
		return NaturalLess(QFileInfo(a).fileName(), QFileInfo(b).fileName());
	});
	return files;
}

RoomMusicFiles::RoomMusicFiles(const Callbacks &callbacks, QObject *parent)
	: QObject(parent),
	callbacks(callbacks)
{
	thread = std::thread([this] { Run(); });
}

RoomMusicFiles::~RoomMusicFiles()
{
	quit = true;
	if(thread.joinable())
		thread.join();
	MusicCoverProvider::ForgetOwn();
}

void RoomMusicFiles::Add(const QStringList &paths, bool play)
{
	QVector<Track> added;
	for(const QString &path : paths)
	{
		const QFileInfo info(path);
		const QStringList files = info.isDir() ? FilesIn(path) : QStringList{ path };
		for(const QString &file : files)
		{
			if(tracks.size() + added.size() >= kMaxTracks)
				break;
			if(!Extensions().contains(QFileInfo(file).suffix().toLower()))
				continue;
			Track t;
			t.id = next_id++;
			t.path = QFileInfo(file).absoluteFilePath();
			t.title = NameOf(file);
			added.append(t);
		}
	}
	if(added.isEmpty())
		return;
	const int first = static_cast<int>(tracks.size());
	tracks += added;
	emit ListChanged();
	ReadTags(added);
	if(play)
		Play(first);
}

void RoomMusicFiles::ReadTags(const QVector<Track> &which)
{
	QPointer<RoomMusicFiles> self(this);
	(void)QtConcurrent::run([self, which]() {
		QVector<Track> found;
		QHash<QString, QByteArray> room;
		QSet<QString> covers_seen;
		for(Track t : which)
		{
			sound::Tags tags;
			if(sound::ReadTags(t.path, &tags))
			{
				if(!tags.title.isEmpty())
					t.title = tags.title;
				t.artist = tags.artist;
				t.album = tags.album;
				t.duration_ms = tags.duration_ms;
				t.track = tags.track;
				t.disc = tags.disc;
			}
			const QByteArray bytes = tags.cover.isEmpty() ? FolderCover(t.path) : tags.cover;
			if(!bytes.isEmpty())
			{
				// One picture for every track of an album: named after its bytes
				const QString id = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex().left(16));
				if(!covers_seen.contains(id))
				{
					covers_seen.insert(id);
					// The file is the player's own, its picture is from wherever the file is from
					const QImage image = safeimage::Read(bytes, QSize(kShownCoverSide, kShownCoverSide), kFileCoverSide);
					if(!image.isNull())
					{
						if(!MusicCoverProvider::Has(id))
							MusicCoverProvider::Set(id, image);
						room.insert(id, RoomJpeg(image));
					}
				}
				if(room.contains(id))
					t.cover = id;
			}
			t.read = true;
			found.append(t);
		}
		if(self)
			QMetaObject::invokeMethod(self.data(), [self, found, room]() {
				if(self)
					self->TagsRead(found, room);
			}, Qt::QueuedConnection);
	});
}

void RoomMusicFiles::TagsRead(const QVector<Track> &found, const QHash<QString, QByteArray> &covers)
{
	QHash<quint64, const Track *> by_id;
	for(const Track &t : found)
		by_id.insert(t.id, &t);
	bool current_changed = false;
	for(int i = 0; i < tracks.size(); i++)
	{
		const Track *t = by_id.value(tracks[i].id);
		if(!t)
			continue;
		tracks[i] = *t;
		current_changed |= i == current;
		// The covers of what is still in the list
		const auto cover = covers.constFind(t->cover);
		if(cover != covers.constEnd() && !room_covers.contains(t->cover))
		{
			room_covers.insert(t->cover, *cover);
			MusicCoverProvider::SetOwn(t->cover, *cover);
		}
	}
	emit ListChanged();
	// The tags of the track that plays: the room hears of them
	if(current_changed)
		emit StateChanged();
}

QByteArray RoomMusicFiles::RoomCover() const
{
	if(current < 0 || current >= tracks.size())
		return QByteArray();
	return room_covers.value(tracks[current].cover);
}

// ------------------------------------------------------------------ playing

bool RoomMusicFiles::Open(int index, qint64 at_ms)
{
	if(index < 0 || index >= tracks.size())
		return false;
	auto opened = std::make_unique<sound::Stream>(tracks[index].path);
	if(!opened->Open())
		return false;
	if(at_ms > 0)
		opened->Seek(at_ms);
	if(!tracks[index].read && opened->DurationMs() > 0)
		tracks[index].duration_ms = opened->DurationMs();
	std::unique_ptr<sound::Stream> old;
	{
		std::lock_guard<std::mutex> lock(sound_mutex);
		old = std::move(stream);
		stream = std::move(opened);
		frames = at_ms * (kRate / 1000);
		paused = !playing;
	}
	current = index;
	track_number++;
	if(shuffle && !played.contains(tracks[index].id))
		played.append(tracks[index].id);
	return true;
}

void RoomMusicFiles::Play(int index)
{
	if(index < 0 || index >= tracks.size())
		return;
	playing = true;
	// A file that cannot be played (moved, broken): the next one
	for(int tries = 0; tries < tracks.size(); tries++)
	{
		const int at = (index + tries) % static_cast<int>(tracks.size());
		if(Open(at))
		{
			emit StateChanged();
			return;
		}
	}
	playing = false;
	emit StateChanged();
}

void RoomMusicFiles::SetPlaying(bool on)
{
	if(current < 0)
	{
		if(on && !tracks.isEmpty())
			Play(shuffle ? static_cast<int>(QRandomGenerator::global()->bounded(static_cast<quint32>(tracks.size()))) : 0);
		return;
	}
	if(playing == on)
		return;
	playing = on;
	{
		std::lock_guard<std::mutex> lock(sound_mutex);
		paused = !on;
	}
	emit StateChanged();
}

int RoomMusicFiles::Following() const
{
	if(tracks.isEmpty())
		return -1;
	if(shuffle)
	{
		QVector<int> left;
		for(int i = 0; i < tracks.size(); i++)
		{
			if(i != current && !played.contains(tracks[i].id))
				left.append(i);
		}
		if(left.isEmpty())
		{
			if(repeat != kRepeatAll || tracks.size() < 2)
				return repeat == kRepeatAll ? current : -1;
			for(int i = 0; i < tracks.size(); i++)
				if(i != current)
					left.append(i);
		}
		return left[static_cast<int>(QRandomGenerator::global()->bounded(static_cast<quint32>(left.size())))];
	}
	const int next = current + 1;
	if(next < tracks.size())
		return next;
	return repeat == kRepeatAll ? 0 : -1;
}

void RoomMusicFiles::Next()
{
	if(tracks.isEmpty())
		return;
	// Shuffle: every track played once, a new round
	if(shuffle && played.size() >= tracks.size())
		played.clear();
	int next = Following();
	// The end of the list: back to its start
	if(next < 0)
		next = 0;
	if(playing)
		Play(next);
	else
	{
		Open(next);
		emit StateChanged();
	}
}

void RoomMusicFiles::Previous()
{
	if(current < 0)
		return;
	if(PositionMs() > 3000)
	{
		Seek(0);
		return;
	}
	int before = current - 1;
	if(shuffle && played.size() >= 2)
	{
		// The one that played before this one
		played.removeLast();
		const quint64 id = played.last();
		played.removeLast();
		for(int i = 0; i < tracks.size(); i++)
			if(tracks[i].id == id)
				before = i;
	}
	if(before < 0)
		before = repeat == kRepeatAll ? static_cast<int>(tracks.size()) - 1 : 0;
	if(playing)
		Play(before);
	else
	{
		Open(before);
		emit StateChanged();
	}
}

void RoomMusicFiles::Ended()
{
	{
		std::lock_guard<std::mutex> lock(sound_mutex);
		// Paused meanwhile, or another track already
		if(!stream || !paused)
			return;
	}
	if(!playing)
		return;
	if(repeat == kRepeatOne)
	{
		Play(current);
		return;
	}
	if(shuffle && repeat == kRepeatAll && played.size() >= tracks.size())
		played.clear();
	const int next = Following();
	if(next >= 0)
	{
		Play(next);
		return;
	}
	// The end of the list: ready at its start, quiet
	playing = false;
	played.clear();
	Open(0);
	emit StateChanged();
}

void RoomMusicFiles::Seek(qint64 ms)
{
	if(current < 0)
		return;
	const qint64 duration = tracks[current].duration_ms;
	ms = std::clamp<qint64>(ms, 0, duration > 0 ? duration : ms);
	{
		std::lock_guard<std::mutex> lock(sound_mutex);
		if(!stream || !stream->Seek(ms))
			return;
		frames = ms * (kRate / 1000);
		paused = !playing;
	}
	// A jump: the room counts on from here
	track_number++;
	emit StateChanged();
}

qint64 RoomMusicFiles::PositionMs() const
{
	return frames.load() / (kRate / 1000);
}

void RoomMusicFiles::Remove(int index)
{
	if(index < 0 || index >= tracks.size())
		return;
	const quint64 id = tracks[index].id;
	played.removeAll(id);
	tracks.removeAt(index);
	if(index < current)
		current--;
	else if(index == current)
	{
		// What takes its place plays on, or nothing
		std::unique_ptr<sound::Stream> old;
		{
			std::lock_guard<std::mutex> lock(sound_mutex);
			old = std::move(stream);
			paused = true;
		}
		current = -1;
		if(playing && index < tracks.size())
			Play(index);
		else
		{
			playing = false;
			emit StateChanged();
		}
	}
	emit ListChanged();
}

void RoomMusicFiles::Move(int from, int to)
{
	if(from < 0 || from >= tracks.size() || to < 0 || to >= tracks.size() || from == to)
		return;
	tracks.move(from, to);
	if(current == from)
		current = to;
	else if(from < current && to >= current)
		current--;
	else if(from > current && to <= current)
		current++;
	emit ListChanged();
	emit StateChanged();
}

void RoomMusicFiles::Clear()
{
	std::unique_ptr<sound::Stream> old;
	{
		std::lock_guard<std::mutex> lock(sound_mutex);
		old = std::move(stream);
		paused = true;
	}
	tracks.clear();
	played.clear();
	current = -1;
	playing = false;
	room_covers.clear();
	MusicCoverProvider::ForgetOwn();
	emit ListChanged();
	emit StateChanged();
}

void RoomMusicFiles::SetShuffle(bool on)
{
	if(shuffle == on)
		return;
	shuffle = on;
	played.clear();
	if(on && current >= 0)
		played.append(tracks[current].id);
	emit StateChanged();
}

void RoomMusicFiles::SetRepeat(int mode)
{
	mode = std::clamp(mode, kRepeatOff, kRepeatOne);
	if(repeat == mode)
		return;
	repeat = mode;
	emit StateChanged();
}

void RoomMusicFiles::Run()
{
	int err = 0;
	OpusEncoder *encoder = opus_encoder_create(kRate, 2, OPUS_APPLICATION_AUDIO, &err);
	if(!encoder || err != OPUS_OK)
		return;
	opus_encoder_ctl(encoder, OPUS_SET_BITRATE(kBitrate));
	std::vector<int16_t> pcm(kFrame * 2);
	std::vector<uint8_t> out(4000);
	using clock = std::chrono::steady_clock;
	auto next = clock::now();
	while(!quit)
	{
		next += std::chrono::milliseconds(20);
		size_t got = 0;
		bool ended = false;
		{
			std::lock_guard<std::mutex> lock(sound_mutex);
			if(stream && !paused)
			{
				got = stream->Read(pcm.data(), kFrame);
				frames += static_cast<qint64>(got);
				if(got < static_cast<size_t>(kFrame))
				{
					// The end of the track: the GUI thread starts the next one
					ended = true;
					paused = true;
				}
			}
		}
		if(got > 0)
		{
			std::fill(pcm.begin() + static_cast<long>(got * 2), pcm.end(), 0);
			if(callbacks.on_samples)
				callbacks.on_samples(pcm.data(), kFrame);
			const opus_int32 n = opus_encode(encoder, pcm.data(), kFrame, out.data(), static_cast<opus_int32>(out.size()));
			if(n > 0 && callbacks.on_opus)
				callbacks.on_opus(out.data(), static_cast<size_t>(n));
		}
		if(ended)
			QMetaObject::invokeMethod(this, [this] { Ended(); }, Qt::QueuedConnection);
		const auto now = clock::now();
		// Far behind (the computer slept): from now on, instead of catching up in a rush
		if(now - next > std::chrono::milliseconds(200))
			next = now;
		std::this_thread::sleep_until(next);
	}
	opus_encoder_destroy(encoder);
}

// ------------------------------------------------------------------ covers for QML

void MusicCoverProvider::Set(const QString &id, const QImage &image)
{
	QMutexLocker locker(&Covers().mutex);
	Covers().Keep(id, image);
}

void MusicCoverProvider::SetOwn(const QString &id, const QByteArray &jpeg)
{
	QMutexLocker locker(&Covers().mutex);
	if(!jpeg.isEmpty())
		Covers().own.insert(id, jpeg);
}

bool MusicCoverProvider::Has(const QString &id)
{
	QMutexLocker locker(&Covers().mutex);
	return Covers().images.contains(id) || Covers().own.contains(id);
}

void MusicCoverProvider::ForgetRoom()
{
	QMutexLocker locker(&Covers().mutex);
	Covers().Forget(true);
}

void MusicCoverProvider::ForgetOwn()
{
	QMutexLocker locker(&Covers().mutex);
	Covers().Forget(false);
}

QImage MusicCoverProvider::requestImage(const QString &id, QSize *size, const QSize &requested_size)
{
	// "<id>" or "<id>/<anything>", so that QML loads it again when that changes
	const QString key = id.section(QLatin1Char('/'), 0, 0);
	QImage image;
	{
		QMutexLocker locker(&Covers().mutex);
		CoverStore &covers = Covers();
		image = covers.images.value(key);
		if(image.isNull() && covers.own.contains(key))
			image = safeimage::Read(covers.own.value(key));
		if(!image.isNull())
			covers.Keep(key, image);
	}
	if(size)
		*size = image.size();
	if(!image.isNull() && requested_size.isValid() && requested_size.width() > 0 && requested_size.height() > 0)
		image = image.scaled(requested_size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
	return image;
}
