// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "gamecomputersetup.h"

#include <coplay/gamecomputer.h>

#include <QClipboard>
#include <QCoreApplication>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QSettings>
#include <QSysInfo>
#include <QTimer>

namespace {

// Machine-wide, not per setting set: this computer is a game computer or not, whatever set is chosen
const char kHintDone[] = "gamecomputer_setup/hint_done";
const char kAnswer[] = "gamecomputer_setup/answer_searches";
const char kOpenAppId[] = "gamecomputer_setup/open_app_id";

/** How often it looks again while it may answer searches (controltogether-host may have started meanwhile). */
constexpr int kLookAgainMs = 90 * 1000;

} // namespace

GameComputerSetup::GameComputerSetup(QObject *parent) : QObject(parent)
{
	timer = new QTimer(this);
	timer->setInterval(kLookAgainMs);
	connect(timer, &QTimer::timeout, this, &GameComputerSetup::refresh);
	if(available())
	{
		// A moment after the start, not in its way
		QTimer::singleShot(4000, this, &GameComputerSetup::refresh);
		if(answerSearches())
			timer->start();
	}
}

GameComputerSetup::~GameComputerSetup()
{
	StopAnswering();
	if(pairing)
	{
		pairing->disconnect(this);
		pairing->kill();
		pairing->waitForFinished(1000);
	}
}

QString GameComputerSetup::Program()
{
	const QString dir = QCoreApplication::applicationDirPath();
	// Its program file keeps its name from before 0.9.0 (gui/CMakeLists.txt says why)
#ifdef Q_OS_WIN
	const QStringList candidates = { dir + QStringLiteral("/psrpt-host.exe") };
#else
	// In the AppImage and the Mac's bundle next to the app; a build of the source has it beside the bundle
	const QStringList candidates = { dir + QStringLiteral("/psrpt-host"), dir + QStringLiteral("/../../../psrpt-host") };
#endif
	for(const QString &c : candidates)
	{
		const QFileInfo f(c);
		if(f.isFile() && f.isExecutable())
			return f.canonicalFilePath();
	}
	return QString();
}

QString GameComputerSetup::OpenAppId()
{
	QSettings settings;
	QString id = settings.value(QLatin1String(kOpenAppId)).toString();
	coplay::GameComputerId parsed{};
	if(!coplay::GameComputerIdFromString(id.toStdString(), parsed))
	{
		id = QString::fromStdString(coplay::GameComputerIdToString(coplay::RandomGameComputerId()));
		settings.setValue(QLatin1String(kOpenAppId), id);
	}
	return id;
}

QString GameComputerSetup::InstallCommandText()
{
	return QStringLiteral("curl -fsSL https://github.com/Crypto90/ControlTogether/releases/latest/download/install-controltogether-host.sh | bash");
}

bool GameComputerSetup::available() const
{
	return !Program().isEmpty();
}

QString GameComputerSetup::system() const
{
#if defined(Q_OS_WIN)
	return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
	return QStringLiteral("macos");
#else
	return QStringLiteral("linux");
#endif
}

bool GameComputerSetup::steamOs() const
{
	return QSysInfo::productType().compare(QLatin1String("steamos"), Qt::CaseInsensitive) == 0;
}

bool GameComputerSetup::answering() const
{
	return answerer && answerer->Running();
}

bool GameComputerSetup::answerSearches() const
{
	// On by itself on Linux and SteamOS; on Windows and a Mac their firewalls would ask about it as
	// soon as the app opens, so only when switched on there
	return QSettings().value(QLatin1String(kAnswer), system() == QLatin1String("linux")).toBool();
}

void GameComputerSetup::setAnswerSearches(bool on)
{
	if(on == answerSearches())
		return;
	QSettings().setValue(QLatin1String(kAnswer), on);
	if(on && !timer->isActive() && available())
		timer->start();
	else if(!on)
		timer->stop();
	UpdateAnswering();
	emit changed();
}

bool GameComputerSetup::showHint() const
{
	// Where a computer is most likely the one with the games: SteamOS, Windows and Linux desktops
	return system() != QLatin1String("macos") && available() && known() && !enabled()
		&& !QSettings().value(QLatin1String(kHintDone), false).toBool();
}

void GameComputerSetup::dismissHint()
{
	QSettings().setValue(QLatin1String(kHintDone), true);
	emit changed();
}

void GameComputerSetup::copy(const QString &text)
{
	if(QClipboard *clipboard = QGuiApplication::clipboard())
		clipboard->setText(text);
}

void GameComputerSetup::Run(const QStringList &args, std::function<void(int, const QString &, const QString &)> done)
{
	const QString program = Program();
	if(program.isEmpty())
	{
		if(done)
			done(-1, QString(), tr("controltogether-host is not part of this app here."));
		return;
	}
	auto *process = new QProcess(this);
	process->setProgram(program);
	process->setArguments(args);
	running++;
	emit changed();
	// Install and uninstall wait for the system (systemd, launchd); nothing takes longer than this
	auto *limit = new QTimer(process);
	limit->setSingleShot(true);
	connect(limit, &QTimer::timeout, process, &QProcess::kill);
	limit->start(60000);
	connect(process, &QProcess::finished, this, [this, process, done](int code, QProcess::ExitStatus how) {
		const QString out = QString::fromUtf8(process->readAllStandardOutput()).trimmed();
		const QString err = QString::fromUtf8(process->readAllStandardError()).trimmed();
		process->deleteLater();
		running--;
		if(done)
			done(how == QProcess::NormalExit ? code : -1, out, err);
		emit changed();
	});
	connect(process, &QProcess::errorOccurred, this, [this, process, done](QProcess::ProcessError error) {
		if(error != QProcess::FailedToStart)
			return;
		process->deleteLater();
		running--;
		if(done)
			done(-1, QString(), tr("controltogether-host could not be started: %1").arg(process->errorString()));
		emit changed();
	});
	process->start();
}

void GameComputerSetup::refresh()
{
	Run({ QStringLiteral("status"), QStringLiteral("--json") }, [this](int code, const QString &out, const QString &) {
		if(code != 0)
			return;
		// One JSON object on a line of its own (controltogether-host's StatusJson)
		const QStringList lines = out.split(QLatin1Char('\n'));
		for(const QString &line : lines)
		{
			if(!line.startsWith(QLatin1Char('{')))
				continue;
			const QJsonObject o = QJsonDocument::fromJson(line.toUtf8()).object();
			if(!o.isEmpty())
				status_ = o.toVariantMap();
		}
		UpdateAnswering();
	});
}

void GameComputerSetup::setEnabled(bool on)
{
	if(busy() || !available())
		return;
	// The open app gives the port up before controltogether-host starts (it would ask for it anyway)
	if(on)
		StopAnswering();
	QSettings().setValue(QLatin1String(kHintDone), true);
	Run({ on ? QStringLiteral("install") : QStringLiteral("uninstall") }, [this, on](int code, const QString &out, const QString &err) {
		// controltogether-host's own words: what it did, where, or why not
		message_ = code == 0 ? (out.isEmpty() ? (on ? tr("This computer is a game computer now.") : tr("This computer is no game computer any more.")) : out)
			: (err.isEmpty() ? (out.isEmpty() ? tr("controltogether-host could not do it.") : out) : err);
		refresh();
	});
}

void GameComputerSetup::removeApp(int index)
{
	if(busy() || index < 0)
		return;
	Run({ QStringLiteral("apps"), QStringLiteral("remove"), QString::number(index + 1) }, [this](int code, const QString &out, const QString &err) {
		message_ = code == 0 ? out : (err.isEmpty() ? out : err);
		refresh();
	});
}

void GameComputerSetup::setUpdates(bool on)
{
	if(busy())
		return;
	Run({ QStringLiteral("set"), QStringLiteral("updates"), on ? QStringLiteral("on") : QStringLiteral("off") },
		[this](int code, const QString &out, const QString &err) {
			message_ = code == 0 ? QString() : (err.isEmpty() ? out : err);
			refresh();
		});
}

void GameComputerSetup::showPin()
{
	if(pairing || !available())
		return;
	// It says the PIN, stays until that is used or runs out, and says which it was
	pairing = new QProcess(this);
	pin_text_.clear();
	auto ended = [this](const QString &how) {
		pairing->deleteLater();
		pairing = nullptr;
		pin_text_ = how;
		// The app that paired is on the list now
		refresh();
	};
	auto read = [this]() {
		pin_text_ = (pin_text_ + QLatin1Char('\n') + QString::fromUtf8(pairing->readAllStandardOutput())).trimmed();
		emit changed();
	};
	connect(pairing, &QProcess::readyReadStandardOutput, this, read);
	connect(pairing, &QProcess::finished, this, [this, read, ended](int code, QProcess::ExitStatus how) {
		read();
		// Its words are the last line, after what Qt may say about the system (a locale without UTF-8), and for a
		// terminal: here it is the button beside them
		const QString err = QString::fromUtf8(pairing->readAllStandardError()).trimmed().section(QLatin1Char('\n'), -1)
			.replace(QStringLiteral("Run controltogether-host pair again"), tr("Press Show a PIN again"));
		ended(how == QProcess::NormalExit && code == 0 ? pin_text_.section(QLatin1Char('\n'), -1) : err);
	});
	connect(pairing, &QProcess::errorOccurred, this, [this, ended](QProcess::ProcessError error) {
		if(error == QProcess::FailedToStart)
			ended(tr("controltogether-host could not be started: %1").arg(pairing->errorString()));
	});
	pairing->start(Program(), { QStringLiteral("pair") });
	emit changed();
}

void GameComputerSetup::UpdateAnswering()
{
	const bool runs = status_.value(QStringLiteral("runs")).toBool();
	const bool should = answerSearches() && available() && known() && !enabled() && !runs;
	if(!should)
	{
		if(answering())
		{
			StopAnswering();
			emit changed();
		}
		return;
	}
	if(answering())
		return;
	coplay::GameComputerInfo info;
	coplay::GameComputerIdFromString(OpenAppId().toStdString(), info.id);
	info.name = status_.value(QStringLiteral("name")).toString().toStdString();
	info.kind = status_.value(QStringLiteral("kind")).toString().toStdString();
	info.system = system().toStdString();
	info.version = QCoreApplication::applicationVersion().toStdString();
	const int port = status_.value(QStringLiteral("port"), coplay::kGameComputerPort).toInt();
	if(!answerer)
		answerer = std::make_unique<coplay::OpenAppAnswerer>();
	QPointer<GameComputerSetup> self(this);
	answerer->on_yield = [self]() {
		// controltogether-host started here: it has the port now; look again in a moment
		QMetaObject::invokeMethod(qApp, [self]() {
			if(!self)
				return;
			emit self->changed();
			QTimer::singleShot(3000, self, &GameComputerSetup::refresh);
		}, Qt::QueuedConnection);
	};
	std::string error;
	// Taken (controltogether-host runs, started some other way): nothing to answer
	if(answerer->Start(info, static_cast<uint16_t>(port > 0 && port < 65536 ? port : coplay::kGameComputerPort), &error))
		emit changed();
}

void GameComputerSetup::StopAnswering()
{
	if(answerer)
		answerer->Stop();
}
