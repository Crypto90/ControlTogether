// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "chatvoice.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QFile>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <mutex>

#ifdef Q_OS_WIN
#include <windows.h>
#include <objbase.h>
#include <sapi.h>
#else
#include "outsideenvironment.h"
#endif

namespace {

constexpr int kPieceMs = 40;
constexpr int kPauseMs = 350;      // between two messages
constexpr int kMakeMs = 15000;     // a voice that takes longer than this is stuck
constexpr int kMostSeconds = 60;   // no message is longer, however slow the voice

uint32_t Little(const char *at, int bytes)
{
	uint32_t v = 0;
	for(int i = 0; i < bytes; i++)
		v |= static_cast<uint32_t>(static_cast<unsigned char>(at[i])) << (8 * i);
	return v;
}

/** 16 bit samples of one or two channels as stereo. */
void Stereo(const char *samples, size_t bytes, int channels, int rate, ChatVoice::Speech *out)
{
	const size_t frames = std::min(bytes / (2 * static_cast<size_t>(channels)), static_cast<size_t>(rate) * kMostSeconds);
	out->rate = rate;
	out->pcm.resize(frames * 2);
	for(size_t i = 0; i < frames; i++)
	{
		for(int c = 0; c < 2; c++)
			out->pcm[i * 2 + static_cast<size_t>(c)] = static_cast<int16_t>(Little(samples + 2 * (i * static_cast<size_t>(channels) + static_cast<size_t>(std::min(c, channels - 1))), 2));
	}
}

#ifndef Q_OS_WIN
/** Runs a program with `text` as its input; false when it cannot be started, fails or takes too long. */
bool Run(const QString &program, const QStringList &arguments, const QString &text, const std::atomic<bool> &cancel, QByteArray *out)
{
	QProcess process;
	process.setProcessEnvironment(OutsideEnvironment());
	process.setStandardErrorFile(QProcess::nullDevice());
	process.start(program, arguments);
	if(!process.waitForStarted(3000))
		return false;
	process.write(text.toUtf8() + '\n');
	process.closeWriteChannel();
	QElapsedTimer timer;
	timer.start();
	while(!process.waitForFinished(50))
	{
		if(process.state() == QProcess::NotRunning)
			break;
		if(cancel || timer.elapsed() > kMakeMs)
		{
			process.kill();
			process.waitForFinished(1000);
			return false;
		}
	}
	if(process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
		return false;
	if(out)
		*out = process.readAllStandardOutput();
	return true;
}
#endif

} // namespace

ChatVoice::ChatVoice(Next next, Sink sink, QObject *parent)
	: QObject(parent)
	, next(std::move(next))
	, sink(std::move(sink))
	, maker(&ChatVoice::System)
	, worker(new QObject)
{
	worker->moveToThread(&thread);
	connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
	feed_timer.setInterval(kPieceMs / 2);
	feed_timer.setTimerType(Qt::PreciseTimer);
	connect(&feed_timer, &QTimer::timeout, this, &ChatVoice::Feed);
	pause.setSingleShot(true);
	pause.setInterval(kPauseMs);
	connect(&pause, &QTimer::timeout, this, &ChatVoice::Look);
}

ChatVoice::~ChatVoice()
{
	cancel = true;
	if(thread.isRunning())
	{
		thread.quit();
		thread.wait();
	}
	else
		delete worker;
}

void ChatVoice::Look()
{
	if(Busy() || pause.isActive())
		return;
	const QString text = next ? next() : QString();
	if(text.isEmpty())
		return;
	if(!thread.isRunning())
	{
		thread.setObjectName(QStringLiteral("ct-chat-voice"));
		thread.start(QThread::LowPriority);
	}
	making = true;
	cancel = false;
	QMetaObject::invokeMethod(worker, [this, text, maker = maker]() {
		Speech made;
		QString problem;
		const bool good = maker(text, cancel, &made, &problem);
		QMetaObject::invokeMethod(this, [this, good, made = std::move(made), problem]() { Made(good, made, problem); }, Qt::QueuedConnection);
	}, Qt::QueuedConnection);
}

void ChatVoice::Made(bool good, const Speech &made, const QString &problem)
{
	making = false;
	if(!cancel && problem != last_problem)
	{
		last_problem = problem;
		emit problemChanged();
	}
	if(cancel || !good || made.pcm.size() < 2 || made.rate < 8000)
	{
		pause.start();
		return;
	}
	speech = made;
	fed = 0;
	since.start();
	feed_timer.start();
	Feed();
}

void ChatVoice::Skip()
{
	cancel = true;
	if(speech.pcm.empty())
		return;
	speech = Speech();
	feed_timer.stop();
	pause.start();
}

/** As much as has been heard by now, and one piece ahead. */
void ChatVoice::Feed()
{
	const size_t all = speech.pcm.size() / 2, piece = static_cast<size_t>(speech.rate) * kPieceMs / 1000;
	const size_t due = static_cast<size_t>(since.elapsed()) * static_cast<size_t>(speech.rate) / 1000 + piece;
	while(fed < all && fed + piece <= due)
	{
		const size_t n = std::min(piece, all - fed);
		if(sink)
			sink(speech.pcm.data() + fed * 2, n, speech.rate);
		fed += n;
	}
	if(fed < all)
		return;
	speech = Speech();
	feed_timer.stop();
	pause.start();
}

bool ChatVoice::ReadWav(const QByteArray &file, Speech *out)
{
	if(file.size() < 12 || std::memcmp(file.constData(), "RIFF", 4) != 0 || std::memcmp(file.constData() + 8, "WAVE", 4) != 0)
		return false;
	int channels = 0, rate = 0;
	for(qsizetype at = 12; at + 8 <= file.size();)
	{
		const char *chunk = file.constData() + at;
		// A voice that writes as it speaks does not know yet how much it will be (espeak-ng)
		const qsizetype size = std::min<qsizetype>(Little(chunk + 4, 4), file.size() - at - 8);
		if(std::memcmp(chunk, "fmt ", 4) == 0 && size >= 16)
		{
			const uint32_t format = Little(chunk + 8, 2);
			if((format != 1 && format != 0xfffe) || Little(chunk + 22, 2) != 16)
				return false;
			channels = static_cast<int>(Little(chunk + 10, 2));
			rate = static_cast<int>(std::min<uint32_t>(Little(chunk + 12, 4), 1000000));
		}
		else if(std::memcmp(chunk, "data", 4) == 0)
		{
			if(channels < 1 || channels > 2 || rate < 8000 || rate > 192000)
				return false;
			Stereo(chunk + 8, static_cast<size_t>(size), channels, rate, out);
			return !out->pcm.empty();
		}
		at += 8 + size + (size & 1);
	}
	return false;
}

#if defined(Q_OS_WIN)

bool ChatVoice::System(const QString &text, const std::atomic<bool> &cancel, Speech *out, QString *problem)
{
	const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	static const GUID kWaveFormat = { 0xc31adbae, 0x527f, 0x4ff5, { 0xa2, 0x30, 0xf6, 0x2b, 0xb6, 0x1f, 0xf7, 0x0c } }; // SPDFID_WaveFormatEx
	constexpr int kRate = 22050;
	WAVEFORMATEX format = {};
	format.wFormatTag = WAVE_FORMAT_PCM;
	format.nChannels = 1;
	format.nSamplesPerSec = kRate;
	format.wBitsPerSample = 16;
	format.nBlockAlign = 2;
	format.nAvgBytesPerSec = kRate * 2;

	ISpVoice *voice = nullptr;
	ISpStream *stream = nullptr;
	IStream *memory = nullptr;
	HRESULT hr = CoCreateInstance(__uuidof(SpVoice), nullptr, CLSCTX_ALL, __uuidof(ISpVoice), reinterpret_cast<void **>(&voice));
	if(SUCCEEDED(hr))
		hr = CoCreateInstance(__uuidof(SpStream), nullptr, CLSCTX_ALL, __uuidof(ISpStream), reinterpret_cast<void **>(&stream));
	if(SUCCEEDED(hr))
		hr = CreateStreamOnHGlobal(nullptr, TRUE, &memory);
	if(SUCCEEDED(hr))
		hr = stream->SetBaseStream(memory, kWaveFormat, &format);
	if(SUCCEEDED(hr))
		hr = voice->SetOutput(stream, TRUE);
	if(SUCCEEDED(hr))
		hr = voice->Speak(reinterpret_cast<LPCWSTR>(text.utf16()), SPF_ASYNC | SPF_IS_NOT_XML, nullptr);
	if(SUCCEEDED(hr))
	{
		QElapsedTimer timer;
		timer.start();
		while((hr = voice->WaitUntilDone(50)) == S_FALSE)
		{
			if(!cancel && timer.elapsed() < kMakeMs)
				continue;
			voice->Speak(nullptr, SPF_PURGEBEFORESPEAK, nullptr);
			hr = E_ABORT;
			break;
		}
	}
	if(SUCCEEDED(hr))
	{
		STATSTG stat = {};
		HGLOBAL block = nullptr;
		hr = memory->Stat(&stat, STATFLAG_NONAME);
		if(SUCCEEDED(hr))
			hr = GetHGlobalFromStream(memory, &block);
		if(SUCCEEDED(hr))
		{
			if(const void *bytes = GlobalLock(block))
			{
				Stereo(static_cast<const char *>(bytes), static_cast<size_t>(stat.cbSize.QuadPart), 1, kRate, out);
				GlobalUnlock(block);
			}
		}
	}
	if(voice)
		voice->SetOutput(nullptr, FALSE);
	if(stream)
	{
		stream->Close();
		stream->Release();
	}
	if(memory)
		memory->Release();
	if(voice)
		voice->Release();
	if(SUCCEEDED(com))
		CoUninitialize();
	if(SUCCEEDED(hr) && !out->pcm.empty())
		return true;
	if(!cancel)
		*problem = tr("Windows has no voice that can read here. Add one in Windows' settings, under Time & language, Speech.");
	return false;
}

#elif defined(Q_OS_MACOS)

namespace {

/** One text by one voice, empty for the system's own choice; false when nothing can be heard of it. */
bool SayIt(const QString &text, const QString &voice, const std::atomic<bool> &cancel, ChatVoice::Speech *out)
{
	QTemporaryDir folder;
	const QString file = folder.filePath(QStringLiteral("voice.wav"));
	QStringList arguments = { QStringLiteral("-o"), file, QStringLiteral("--file-format=WAVE"), QStringLiteral("--data-format=LEI16@22050"),
		QStringLiteral("-f"), QStringLiteral("-") };
	if(!voice.isEmpty())
		arguments << QStringLiteral("-v") << voice;
	QFile made(file);
	return folder.isValid() && Run(QStringLiteral("/usr/bin/say"), arguments, text, cancel, nullptr) && made.open(QIODevice::ReadOnly)
		&& ChatVoice::ReadWav(made.readAll(), out) && std::any_of(out->pcm.begin(), out->pcm.end(), [](int16_t v) { return std::abs(v) > 200; });
}

/** The voices of the system's language, the ones that read like a person first. */
QStringList OwnVoices(const std::atomic<bool> &cancel)
{
	// The jokes among them, and the synthetic ones that come in every language
	static const QStringList kOdd = { QStringLiteral("Albert"), QStringLiteral("Bad News"), QStringLiteral("Bahh"), QStringLiteral("Bells"),
		QStringLiteral("Boing"), QStringLiteral("Bubbles"), QStringLiteral("Cellos"), QStringLiteral("Good News"), QStringLiteral("Jester"),
		QStringLiteral("Organ"), QStringLiteral("Superstar"), QStringLiteral("Trinoids"), QStringLiteral("Whisper"), QStringLiteral("Wobble"),
		QStringLiteral("Zarvox"), QStringLiteral("Fred"), QStringLiteral("Junior"), QStringLiteral("Kathy"), QStringLiteral("Ralph"),
		QStringLiteral("Eddy"), QStringLiteral("Flo"), QStringLiteral("Grandma"), QStringLiteral("Grandpa"), QStringLiteral("Reed"),
		QStringLiteral("Rocko"), QStringLiteral("Sandy"), QStringLiteral("Shelley") };
	QByteArray list;
	Run(QStringLiteral("/usr/bin/say"), { QStringLiteral("-v"), QStringLiteral("?") }, QString(), cancel, &list);
	const QString mine = QLocale::system().name(), language = mine.section(QLatin1Char('_'), 0, 0) + QLatin1Char('_');
	static const QRegularExpression kLine(QStringLiteral("^(.+?)\\s+([a-z]{2,3}_\\w+)\\s+#"));
	QStringList best, good, rest;
	const QStringList lines = QString::fromUtf8(list).split(QLatin1Char('\n'));
	for(const QString &line : lines)
	{
		const QRegularExpressionMatch match = kLine.match(line);
		const QString name = match.captured(1), locale = match.captured(2);
		if(!match.hasMatch() || !locale.startsWith(language))
			continue;
		const bool odd = std::any_of(kOdd.begin(), kOdd.end(), [&name](const QString &o) { return name == o || name.startsWith(o + QStringLiteral(" (")); });
		(odd ? rest : locale == mine ? best : good) << name;
	}
	return best + good + rest;
}

} // namespace

bool ChatVoice::System(const QString &text, const std::atomic<bool> &cancel, Speech *out, QString *problem)
{
	// Siri's voices, which many Macs have as the system's, speak for nobody else: what they make is silence. One of the
	// system's language reads then, the same from now on
	static std::mutex mutex;
	static QString found;
	std::lock_guard<std::mutex> lock(mutex);
	if(SayIt(text, found, cancel, out))
		return true;
	const QStringList voices = cancel ? QStringList() : OwnVoices(cancel);
	for(qsizetype i = 0; i < std::min<qsizetype>(voices.size(), 3) && !cancel; i++)
	{
		if(!SayIt(text, voices[i], cancel, out))
			continue;
		found = voices[i];
		return true;
	}
	out->pcm.clear();
	if(!cancel)
		*problem = tr("The Mac's voice does not answer. Choose one in System Settings, under Accessibility, Spoken Content.");
	return false;
}

#else

bool ChatVoice::System(const QString &text, const std::atomic<bool> &cancel, Speech *out, QString *problem)
{
	QString program = QStandardPaths::findExecutable(QStringLiteral("espeak-ng"));
	if(program.isEmpty())
		program = QStandardPaths::findExecutable(QStringLiteral("espeak"));
	if(program.isEmpty())
	{
		*problem = tr("There is no voice on this computer yet. Install espeak-ng, and it reads.");
		return false;
	}
	// In the system's language, where it speaks that one: "pt-br", then "pt", then its own choice
	const QString language = QLocale::system().bcp47Name().toLower();
	const QStringList tries = { language, language.section(QLatin1Char('-'), 0, 0), QString() };
	for(const QString &voice : tries)
	{
		QStringList arguments = { QStringLiteral("--stdin"), QStringLiteral("--stdout") };
		if(!voice.isEmpty())
			arguments << QStringLiteral("-v") << voice;
		QByteArray made;
		if(Run(program, arguments, text, cancel, &made) && ReadWav(made, out))
			return true;
		if(cancel)
			return false;
	}
	*problem = tr("The voice on this computer (%1) does not answer.").arg(program);
	return false;
}

#endif
