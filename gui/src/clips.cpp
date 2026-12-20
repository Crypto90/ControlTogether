// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "clips.h"

#include "audiodevices.h"
#include "settings.h"
#include "streamsession.h"
#include "supporterlinks.h"

#include <coplay/socket.h>
#include <coplay/supporter.h>

#include <QJSEngine>
#include <QBuffer>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QPainter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThreadPool>

#include <algorithm>
#include <iterator>

Q_DECLARE_LOGGING_CATEGORY(chiakiGui)

static QString DataUrl(const QImage &image, int quality = 82)
{
	QByteArray jpeg;
	QBuffer buffer(&jpeg);
	buffer.open(QIODevice::WriteOnly);
	if(image.isNull() || !image.save(&buffer, "JPG", quality))
		return QString();
	return QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(jpeg.toBase64());
}

/** "Nova, Leo and Mia": the others in a clip. */
static QString OthersOf(const coplay::Clip &clip)
{
	QStringList names;
	for(const coplay::ClipPerson &p : clip.People())
	{
		if(!p.self && !p.left_out && !p.name.empty())
			names << QString::fromStdString(p.name);
	}
	if(names.isEmpty())
		return QString();
	if(names.size() == 1)
		return names.first();
	const QString last = names.takeLast();
	return Clips::tr("%1 and %2").arg(names.join(QStringLiteral(", ")), last);
}

// ------------------------------------------------------------------ the kept ones

Clips::Clips(Settings *settings, QObject *parent) : QObject(parent), settings(settings)
{
	SetLength();
	ReadKept();
}

Clips::~Clips()
{
	ClipPieces().SetOn(false);
}

void Clips::SetSettings(Settings *new_settings)
{
	settings = new_settings;
	SetLength();
	ClipPieces().SetOn(session && wanted());
	emit wantedChanged();
}

void Clips::SetSession(StreamSession *new_session)
{
	if(new_session == session && session)
		return;
	// Another session: its last seconds are its own
	ClipPieces().SetOn(false);
	session = new_session;
	ClipPieces().SetOn(session && wanted());
	if(session)
	{
		connect(session, &StreamSession::clipComboPressed, this, &Clips::save, Qt::UniqueConnection);
		session->ClipBegin();
	}
}

bool Clips::wanted() const
{
	return settings->GetClipsWanted();
}

void Clips::setWanted(bool on)
{
	if(on == wanted())
		return;
	settings->SetClipsWanted(on);
	ClipPieces().SetOn(session && on);
	if(session && on)
		session->ClipBegin();
	emit wantedChanged();
}

int Clips::seconds() const
{
	return static_cast<int>(coplay::ClipLength(settings->GetClipSeconds()));
}

void Clips::setSeconds(int seconds)
{
	if(seconds == this->seconds())
		return;
	settings->SetClipSeconds(seconds);
	SetLength();
	emit wantedChanged();
}

QList<int> Clips::lengths() const
{
	return QList<int>(std::begin(coplay::kClipLengths), std::end(coplay::kClipLengths));
}

QString Clips::words(int seconds) const
{
	return seconds == 120 ? tr("2 minutes") : tr("%1 seconds").arg(seconds);
}

void Clips::SetLength()
{
	const uint32_t length = static_cast<uint32_t>(seconds());
	ClipPieces().SetLimits({ length, coplay::ClipMemory(length) });
}

QString Clips::Folder() const
{
	return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/clips");
}

void Clips::ReadKept()
{
	list.clear();
	const QDir dir(Folder());
	const QStringList files = dir.entryList({ QStringLiteral("*.ctclip") }, QDir::Files, QDir::Name | QDir::Reversed);
	for(const QString &file : files)
	{
		const QString id = file.chopped(7);
		QFile words(dir.filePath(id + QStringLiteral(".json")));
		if(!words.open(QIODevice::ReadOnly))
			continue;
		QVariantMap clip = QJsonDocument::fromJson(words.readAll()).object().toVariantMap();
		clip[QStringLiteral("id")] = id;
		list << clip;
	}
}

int Clips::save()
{
	if(!session)
		return 0;
	if(!wanted())
	{
		emit saveFailed(tr("Clips are switched off under Settings › General."));
		return 0;
	}
	// Pressed twice in the excitement: one clip
	if(last_save.isValid() && last_save.elapsed() < 2000)
		return 0;
	const uint64_t now = coplay::NowMs();
	const qint64 made = QDateTime::currentMSecsSinceEpoch();
	const std::shared_ptr<const coplay::Clip> clip = ClipPieces().Take(game_now.toStdString(), static_cast<uint64_t>(made), now);
	if(!clip || clip->Length() < 1000)
	{
		emit saveFailed(tr("There is nothing to keep yet. Try again in a moment."));
		return 0;
	}
	last_save.start();
	const int seconds = static_cast<int>((clip->Length() + 500) / 1000);
	session->ClipTell(seconds);
	const QString folder = Folder(), id = QString::number(made);
	busy++;
	emit savingChanged();
	QPointer<Clips> self(this);
	const std::shared_ptr<const ClipArt> art = Art(ClipNeeds::Of(*clip));
	QThreadPool::globalInstance()->start([self, clip, folder, id, made, seconds, art]() {
		QString problem;
		QVariantMap words;
		QDir().mkpath(folder);
		const QString path = folder + QLatin1Char('/') + id + QStringLiteral(".ctclip");
		QSaveFile file(path);
		const bool written = file.open(QIODevice::WriteOnly)
			&& clip->Write([&file](const void *data, size_t size) { return file.write(static_cast<const char *>(data), static_cast<qint64>(size)) == static_cast<qint64>(size); })
			&& file.commit();
		if(!written)
			problem = Clips::tr("The clip could not be kept: %1").arg(file.errorString());
		else
		{
			ClipRender render;
			QImage thumb;
			if(render.Open(clip, &problem, art))
				thumb = render.Draw(clip->end_ms - std::min(clip->Length(), 4000u), QStringLiteral("{\"mark\":false}"), QSize(480, 270));
			else
				QFile::remove(path);
			words[QStringLiteral("game")] = QString::fromStdString(clip->game);
			words[QStringLiteral("made")] = made;
			words[QStringLiteral("seconds")] = seconds;
			words[QStringLiteral("people")] = OthersOf(*clip);
			words[QStringLiteral("thumb")] = DataUrl(thumb);
			QSaveFile sidecar(folder + QLatin1Char('/') + id + QStringLiteral(".json"));
			if(problem.isEmpty() && sidecar.open(QIODevice::WriteOnly))
			{
				sidecar.write(QJsonDocument(QJsonObject::fromVariantMap(words)).toJson(QJsonDocument::Compact));
				sidecar.commit();
			}
		}
		words[QStringLiteral("id")] = id;
		AudioDevices::ToMain([self, words, problem]() {
			if(!self)
				return;
			self->busy--;
			emit self->savingChanged();
			if(!problem.isEmpty())
			{
				qCWarning(chiakiGui).noquote() << "Clips:" << problem;
				emit self->saveFailed(problem);
				return;
			}
			self->list.prepend(words);
			self->Tidy();
			emit self->keptChanged();
			emit self->saved(words);
		});
	});
	return seconds;
}

int Clips::Staying(const QList<qint64> &sizes)
{
	int n = 0;
	for(qint64 all = 0; n < sizes.size() && n < kKept; n++)
	{
		all += sizes[n];
		if(n > 0 && all > kKeptBytes)
			break;
	}
	return n;
}

void Clips::Tidy()
{
	QList<qint64> sizes;
	for(const QVariant &clip : std::as_const(list))
		sizes << QFileInfo(Folder() + QLatin1Char('/') + clip.toMap().value(QStringLiteral("id")).toString() + QStringLiteral(".ctclip")).size();
	const int staying = Staying(sizes);
	while(list.size() > staying)
	{
		const QString id = list.takeLast().toMap().value(QStringLiteral("id")).toString();
		QFile::remove(Folder() + QLatin1Char('/') + id + QStringLiteral(".ctclip"));
		QFile::remove(Folder() + QLatin1Char('/') + id + QStringLiteral(".json"));
	}
}

void Clips::remove(const QString &id)
{
	for(int i = 0; i < list.size(); i++)
	{
		if(list.at(i).toMap().value(QStringLiteral("id")).toString() != id)
			continue;
		list.removeAt(i);
		QFile::remove(Folder() + QLatin1Char('/') + id + QStringLiteral(".ctclip"));
		QFile::remove(Folder() + QLatin1Char('/') + id + QStringLiteral(".json"));
		emit keptChanged();
		return;
	}
}

QJSValue Clips::scene() const
{
	QJSEngine *engine = qjsEngine(this);
	const QJSValue m = engine ? engine->importModule(QStringLiteral(":/clip/js/clip/scene.mjs")) : QJSValue();
	if(m.isError())
		qCWarning(chiakiGui).noquote() << "Clips:" << m.property(QStringLiteral("fileName")).toString() << "line" << m.property(QStringLiteral("lineNumber")).toInt() << m.toString();
	return m;
}

ClipEditor *Clips::open(const QString &id)
{
	// Only one of the list: an id is part of a path
	for(const QVariant &v : std::as_const(list))
	{
		if(v.toMap().value(QStringLiteral("id")).toString() == id)
			return new ClipEditor(id, Folder() + QLatin1Char('/') + id + QStringLiteral(".ctclip"), settings, this);
	}
	return nullptr;
}

void Clips::showFolder(const QUrl &file)
{
	QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(file.toLocalFile()).absolutePath()));
}

// ------------------------------------------------------------------ one of them open

/** What of a look the sound depends on. */
static QString SoundOf(const QString &look)
{
	const QJsonObject all = QJsonDocument::fromJson(look.toUtf8()).object();
	QJsonObject of;
	for(const char *key : { "game", "voice", "extra", "voices", "noVoice", "emotes", "entrances" })
		of[QLatin1String(key)] = all.value(QLatin1String(key));
	QJsonArray added;
	for(const QJsonValue &v : all.value(QStringLiteral("added")).toArray())
	{
		const QJsonObject e = v.toObject();
		added.append(QJsonArray{ e.value(QStringLiteral("pack")), e.value(QStringLiteral("index")), e.value(QStringLiteral("ms")) });
	}
	of[QStringLiteral("added")] = added;
	return QString::fromUtf8(QJsonDocument(of).toJson(QJsonDocument::Compact));
}

ClipEditor::ClipEditor(const QString &id, const QString &path, Settings *settings, Clips *clips)
	: QObject(clips), clip_id(id), settings(settings), clips(clips)
{
	supporter = supporter::Valid(settings->GetSupporterKey());
	// Something it is drawn with was fetched: several at once are one
	connect(clips, &Clips::artChanged, this, [this]() { QMetaObject::invokeMethod(this, [this]() { CollectArt(true); }, Qt::QueuedConnection); });
	timer.setInterval(16);
	timer.setTimerType(Qt::PreciseTimer);
	connect(&timer, &QTimer::timeout, this, &ClipEditor::Tick);
	worker = std::thread([this, path]() { Work(path); });
}

ClipEditor::~ClipEditor()
{
	stop_making = true;
	{
		QMutexLocker locker(&mutex);
		quit = true;
		wake.wakeAll();
	}
	if(worker.joinable())
		worker.join();
	if(maker.joinable())
		maker.join();
	AudioDevices::Close(speakers);
}

void ClipEditor::close()
{
	pause();
	deleteLater();
}

QString ClipEditor::game() const
{
	return clip ? QString::fromStdString(clip->game) : QString();
}

QString ClipEditor::people() const
{
	return clip ? OthersOf(*clip) : QString();
}

int ClipEditor::length() const
{
	return clip ? static_cast<int>(clip->Length()) : 0;
}

/** The thread that reads the clip and draws it: the newest wish first, then the sound, the small pictures when there is none. */
void ClipEditor::Work(QString path)
{
	auto read = std::make_shared<coplay::Clip>();
	QString problem;
	ClipRender render;
	{
		QFile file(path);
		std::string error;
		QByteArray data;
		if(file.open(QIODevice::ReadOnly))
			data = file.readAll();
		if(data.isEmpty() || !coplay::Clip::Read(reinterpret_cast<const uint8_t *>(data.constData()), static_cast<size_t>(data.size()), *read, &error))
			problem = tr("This clip cannot be read any more.");
	}
	const std::shared_ptr<const coplay::Clip> of = read;
	if(problem.isEmpty())
		render.Open(of, &problem);
	QMetaObject::invokeMethod(this, [this, of, problem, info = render.Info()]() { Opened(of, problem, info); }, Qt::QueuedConnection);
	if(!problem.isEmpty())
		return;
	constexpr int kStrip = 12;
	int strip_at = 0, layout_at = 0;
	QStringList strip_done, layouts_done;
	ClipRender small;
	bool small_open = false;
	std::shared_ptr<const ClipArt> with;
	for(;;)
	{
		Wish now;
		{
			QMutexLocker locker(&mutex);
			while(!quit && !wish.due && !wish.sound && !wish.art && strip_at >= kStrip && layout_at >= 3)
				wake.wait(&mutex);
			if(quit)
				return;
			now = wish;
			wish.due = false;
			wish.art = nullptr;
			if(!now.due)
				wish.sound = false;
		}
		if(now.art)
		{
			with = now.art;
			render.SetArt(with);
			small.SetArt(with);
			// The layouts' small pictures show names and controllers too
			layout_at = 0;
			layouts_done.clear();
		}
		if(now.due)
		{
			const QImage drawn = render.Draw(now.ms, now.look, now.size, now.from_ms);
			QMetaObject::invokeMethod(this, [this, drawn]() {
				image = drawn;
				emit imageChanged();
			}, Qt::QueuedConnection);
			continue;
		}
		if(now.sound)
		{
			std::vector<int16_t> mix = coplay::MixClip(*of, of->start_ms, of->end_ms, render.Sound(now.look));
			QMetaObject::invokeMethod(this, [this, mix = std::move(mix), key = SoundOf(now.look)]() mutable {
				sound = std::move(mix);
				sound_for = key;
				if(runs)
					StartSound();
			}, Qt::QueuedConnection);
			continue;
		}
		// Nothing to show right now: the next of the small pictures, from a decoder of their own
		if(!small_open)
		{
			small_open = true;
			if(!small.Open(of, &problem, with))
			{
				strip_at = kStrip;
				layout_at = 3;
				continue;
			}
		}
		if(strip_at < kStrip)
		{
			static const QString bare = QStringLiteral(R"({"cams":false,"pads":false,"names":2,"mark":false,"emotes":false,"entrances":false})");
			strip_done << DataUrl(small.Draw(of->start_ms + of->Length() * (2 * strip_at + 1) / (2 * kStrip), bare, QSize(160, 90)), 76);
			strip_at++;
			QMetaObject::invokeMethod(this, [this, strip_done]() {
				strip_pictures = strip_done;
				emit stripChanged();
			}, Qt::QueuedConnection);
			continue;
		}
		if(layout_at < 3)
		{
			const QString plain = QStringLiteral(R"({"format":1,"layout":%1,"mark":false,"emotes":false,"entrances":false})").arg(layout_at);
			layouts_done << DataUrl(small.Draw(of->start_ms + of->Length() / 2, plain, QSize(162, 288)), 88);
			if(++layout_at == 3)
				QMetaObject::invokeMethod(this, [this, layouts_done]() {
					layout_pictures = layouts_done;
					emit layoutsChanged();
				}, Qt::QueuedConnection);
		}
	}
}

void ClipEditor::Opened(std::shared_ptr<const coplay::Clip> of, const QString &problem, const QString &info)
{
	clip = problem.isEmpty() ? std::move(of) : nullptr;
	why = problem;
	is_ready = clip != nullptr;
	if(clip)
	{
		cut_to = length();
		info_json = info;
		QSet<int> cams, voices;
		QHash<int, QString> faces;
		for(const uint8_t slot : clip->Cams())
			cams.insert(slot);
		for(const coplay::ClipPiece &p : clip->pieces)
		{
			if(p.kind == coplay::ClipPieceKind::Audio && p.track >= coplay::kClipVoice)
				voices.insert(p.track - coplay::kClipVoice);
			if(p.kind == coplay::ClipPieceKind::Face && p.data)
			{
				const QByteArray bytes(reinterpret_cast<const char *>(p.data->data()), static_cast<qsizetype>(p.data->size()));
				faces[p.track] = (bytes.startsWith("\xff\xd8") ? QStringLiteral("data:image/jpeg;base64,") : QStringLiteral("data:image/png;base64,")) + QString::fromLatin1(bytes.toBase64());
			}
		}
		for(const QJsonValue &v : QJsonDocument::fromJson(info.toUtf8()).object().value(QStringLiteral("people")).toArray())
		{
			QVariantMap player = v.toObject().toVariantMap();
			const int slot = player.value(QStringLiteral("slot")).toInt();
			player[QStringLiteral("avatar")] = faces.value(slot);
			player[QStringLiteral("cam")] = cams.contains(slot);
			player[QStringLiteral("pad")] = !player.value(QStringLiteral("pad")).toMap().isEmpty();
			player[QStringLiteral("voice")] = voices.contains(slot);
			player_list << player;
		}
	}
	emit readyChanged();
	emit cutChanged();
	CollectArt(true);
	Show();
	WantSound();
}

void ClipEditor::CollectArt(bool anew)
{
	if(!clip || !clips)
		return;
	const ClipNeeds now = ClipNeeds::Of(*clip, look_json);
	if(!anew && now == needs)
		return;
	needs = now;
	if(needs == ClipNeeds())
		return;
	art = clips->Art(needs);
	if(!art)
		return;
	{
		QMutexLocker locker(&mutex);
		wish.art = art;
		wake.wakeAll();
	}
	// Its sounds may be here now
	sound_wanted.clear();
	Show();
	WantSound();
}

void ClipEditor::Show()
{
	if(!clip)
		return;
	QMutexLocker locker(&mutex);
	wish.ms = clip->start_ms + static_cast<uint32_t>(std::clamp(at, 0, length()));
	wish.from_ms = clip->start_ms + static_cast<uint32_t>(cut_from);
	wish.look = look_json;
	wish.size = upright ? QSize(720, 1280) : QSize(1280, 720);
	wish.due = true;
	wake.wakeAll();
}

void ClipEditor::WantSound()
{
	const QString key = SoundOf(look_json);
	if(!clip || key == sound_wanted)
		return;
	sound_wanted = key;
	QMutexLocker locker(&mutex);
	wish.look = look_json;
	wish.sound = true;
	wake.wakeAll();
}

QString ClipEditor::savedLook() const
{
	return settings->GetClipLook();
}

void ClipEditor::keep(const QString &choices)
{
	settings->SetClipLook(choices);
}

void ClipEditor::setLook(const QString &json)
{
	if(json == look_json)
		return;
	QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
	// Only a supporter leaves it out, whatever the window says
	if(!supporter && o.value(QStringLiteral("mark")).toBool(true) == false)
	{
		o[QStringLiteral("mark")] = true;
		look_json = QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
	}
	else
		look_json = json;
	upright = o.value(QStringLiteral("format")).toInt() == 1;
	emit lookChanged();
	CollectArt(false);
	Show();
	WantSound();
}

/** A clip of less than a second is none. */
static const int kShortest = 1000;

void ClipEditor::setFrom(int ms)
{
	ms = std::clamp(ms, 0, std::max(0, cut_to - kShortest));
	if(ms == cut_from)
		return;
	cut_from = ms;
	emit cutChanged();
	seek(ms);
}

void ClipEditor::setTo(int ms)
{
	ms = std::clamp(ms, std::min(length(), cut_from + kShortest), length());
	if(ms == cut_to)
		return;
	cut_to = ms;
	emit cutChanged();
	seek(ms);
}

void ClipEditor::seek(int ms)
{
	if(!clip)
		return;
	at = std::clamp(ms, 0, length());
	emit positionChanged();
	Show();
	if(runs)
	{
		run_from = at;
		run_clock.restart();
		StartSound();
	}
}

void ClipEditor::play()
{
	if(!clip || runs)
		return;
	if(at < cut_from || at >= cut_to - 30)
		at = cut_from;
	runs = true;
	run_from = at;
	run_clock.restart();
	timer.start();
	StartSound();
	emit playingChanged();
	emit positionChanged();
}

void ClipEditor::pause()
{
	if(!runs)
		return;
	runs = false;
	timer.stop();
	StopSound();
	emit playingChanged();
}

void ClipEditor::Tick()
{
	at = run_from + static_cast<int>(run_clock.elapsed());
	if(at >= cut_to)
	{
		// The end: back to where it begins, ready to play again
		pause();
		at = cut_from;
	}
	emit positionChanged();
	Show();
}

void ClipEditor::StartSound()
{
	if(!speakers)
	{
		if(speakers_asked)
			return;
		speakers_asked = true;
		SDL_AudioSpec want;
		SDL_zero(want);
		want.freq = static_cast<int>(coplay::kClipRate);
		want.format = AUDIO_S16SYS;
		want.channels = 2;
		want.samples = 1024;
		AudioDevices::OpenQueued(settings->GetAudioOutDevice(), false, want, this, [this](const AudioDevices::Opened &opened) {
			speakers = opened.device;
			if(!speakers)
				qCWarning(chiakiGui).noquote() << "Clips: no sound, the speakers could not be opened:" << opened.error;
			else if(runs)
				StartSound();
		});
		return;
	}
	const int now = runs ? run_from + static_cast<int>(run_clock.elapsed()) : at;
	const size_t frames = sound.size() / 2;
	const size_t begin = std::min(frames, static_cast<size_t>(std::max(0, now)) * coplay::kClipRate / 1000);
	const size_t end = std::min(frames, static_cast<size_t>(std::max(0, cut_to)) * coplay::kClipRate / 1000);
	SDL_PauseAudioDevice(speakers, 1);
	SDL_ClearQueuedAudio(speakers);
	if(begin < end)
		SDL_QueueAudio(speakers, sound.data() + begin * 2, static_cast<Uint32>((end - begin) * 2 * sizeof(int16_t)));
	SDL_PauseAudioDevice(speakers, 0);
}

void ClipEditor::StopSound()
{
	if(!speakers)
		return;
	SDL_PauseAudioDevice(speakers, 1);
	SDL_ClearQueuedAudio(speakers);
}

QUrl ClipEditor::suggestedFile() const
{
	const QString folder = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
	QString name = game().isEmpty() ? tr("Clip") : game();
	name.remove(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|\\x00-\\x1f]")));
	const QDateTime made_at = QDateTime::fromMSecsSinceEpoch(clip_id.toLongLong());
	name += made_at.toString(QStringLiteral(" yyyy-MM-dd HH.mm"));
	if(upright)
		name += QLatin1Char(' ') + tr("upright");
	return QUrl::fromLocalFile((folder.isEmpty() ? QDir::homePath() : folder) + QLatin1Char('/') + name.trimmed() + QStringLiteral(".mp4"));
}

void ClipEditor::makeVideo(const QUrl &to_file)
{
	if(!clip || made >= 0)
		return;
	pause();
	QString path = to_file.toLocalFile();
	if(!path.endsWith(QLatin1String(".mp4"), Qt::CaseInsensitive))
		path += QStringLiteral(".mp4");
	ClipVideo video;
	video.from_ms = clip->start_ms + static_cast<uint32_t>(cut_from);
	video.to_ms = clip->start_ms + static_cast<uint32_t>(cut_to);
	video.look = look_json;
	video.art = art;
	video.encoder = qEnvironmentVariable("PSRPT_LIVE_ENCODER").toStdString();
	made = 0;
	emit progressChanged();
	stop_making = false;
	if(maker.joinable())
		maker.join();
	maker = std::thread([this, of = clip, video, path]() {
		QString problem;
		int told = 0;
		const std::vector<uint8_t> file = MakeClipVideo(of, video, [this, &told](double part) {
			const int percent = static_cast<int>(part * 100);
			if(percent == told)
				return;
			told = percent;
			QMetaObject::invokeMethod(this, [this, part]() {
				if(made < 0)
					return;
				made = part;
				emit progressChanged();
			}, Qt::QueuedConnection);
		}, stop_making, &problem);
		if(!file.empty() && !stop_making)
		{
			QSaveFile out(path);
			if(!out.open(QIODevice::WriteOnly) || out.write(reinterpret_cast<const char *>(file.data()), static_cast<qint64>(file.size())) != static_cast<qint64>(file.size())
				|| !out.commit())
				problem = tr("It could not be saved there: %1").arg(out.errorString());
		}
		const bool stopped = stop_making;
		QMetaObject::invokeMethod(this, [this, problem, path, stopped]() {
			made = -1;
			emit progressChanged();
			if(stopped)
				return;
			if(problem.isEmpty())
				emit videoDone(QUrl::fromLocalFile(path));
			else
				emit videoFailed(problem);
		}, Qt::QueuedConnection);
	});
}

void ClipEditor::stopVideo()
{
	stop_making = true;
}

// ------------------------------------------------------------------ its picture

ClipView::ClipView(QQuickItem *parent) : QQuickPaintedItem(parent)
{
	setOpaquePainting(false);
}

void ClipView::setEditor(ClipEditor *editor)
{
	if(editor == shown)
		return;
	if(shown)
		disconnect(shown, nullptr, this, nullptr);
	shown = editor;
	if(shown)
		connect(shown, &ClipEditor::imageChanged, this, [this]() { update(); });
	emit editorChanged();
	update();
}

void ClipView::paint(QPainter *painter)
{
	const QImage image = shown ? shown->Image() : QImage();
	if(image.isNull())
		return;
	const QSizeF size = QSizeF(image.size()).scaled(boundingRect().size(), Qt::KeepAspectRatio);
	const QRectF at(QPointF((width() - size.width()) / 2, (height() - size.height()) / 2), size);
	painter->setRenderHints(QPainter::SmoothPixmapTransform | QPainter::Antialiasing);
	if(size.width() > width() - 2 && size.height() > height() - 2)
	{
		// It fills its card: with the card's corners
		QBrush brush(image);
		brush.setTransform(QTransform::fromTranslate(at.x(), at.y()).scale(at.width() / image.width(), at.height() / image.height()));
		painter->setPen(Qt::NoPen);
		painter->setBrush(brush);
		painter->drawRoundedRect(at, 16, 16);
		return;
	}
	painter->drawImage(at, image);
}
