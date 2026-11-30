// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "hostupdate.h"
#include "hostsystem.h"

#include "appupdate.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSysInfo>

#include <utility>

namespace {

const char kLatestRelease[] = "https://api.github.com/repos/Crypto90/ControlTogether/releases/latest";
/** The same before the project's repository took its name of 0.9.0: asked while the new one has no release. */
const char kOldLatestRelease[] = "https://api.github.com/repos/Crypto90/PSRemotePlayTogether/releases/latest";
/** The command that installs its own download, on Linux and SteamOS (scripts/install-controltogether-host.sh.in). */
const char kInstallCommand[] = "curl -fsSL https://github.com/Crypto90/ControlTogether/releases/latest/download/install-controltogether-host.sh | bash";
/** A file this large is not controltogether-host. */
constexpr qint64 kLargest = 512ll * 1024 * 1024;

QNetworkRequest Request(const QUrl &url, int timeout_ms)
{
	QNetworkRequest request(url);
	// GitHub hands a release's file on to where it is kept
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("controltogether-host/%1").arg(QCoreApplication::applicationVersion()));
	request.setTransferTimeout(timeout_ms);
	return request;
}

} // namespace

HostUpdater::HostUpdater(QObject *parent) : QObject(parent)
{
}

HostUpdater::~HostUpdater()
{
	if(reply)
		reply->abort();
}

QString HostUpdater::OwnAppImage()
{
	const QString appimage = qEnvironmentVariable("APPIMAGE");
	if(appimage.isEmpty() || HostSystem::OwnDownloadPath().isEmpty() || HostSystem::CameWithApp())
		return QString();
	// Known by its name, which has no version in it, rather than by its whole path: the service's
	// environment may say another XDG_DATA_HOME than the terminal it was installed from
	const QFileInfo running(appimage);
	const QString path = running.canonicalFilePath();
	if(path.isEmpty() || QFileInfo(path).fileName() != QFileInfo(HostSystem::OwnDownloadPath()).fileName())
		return QString();
	if(!QFileInfo(path).isWritable() || !QFileInfo(QFileInfo(path).absolutePath()).isWritable())
		return QString();
	return path;
}

QString HostUpdater::WhyNot()
{
	if(!OwnAppImage().isEmpty())
		return QString();
	const QString appimage = qEnvironmentVariable("APPIMAGE");
	if(appimage.isEmpty())
		return QStringLiteral("This controltogether-host came with the app: updating the app updates it.");
	if(HostSystem::CameWithApp())
		return QStringLiteral("This controltogether-host came with the app's AppImage: updating the app updates it. "
			"Its own download updates itself; it takes the app's place as the game computer with: %1")
			.arg(QLatin1String(kInstallCommand));
	const QString place = HostSystem::OwnDownloadPath();
	const QFileInfo running(QFileInfo(appimage).canonicalFilePath());
	if(running.fileName() != QFileInfo(place).fileName())
		return QStringLiteral("It runs from %1, not from %2, where it updates itself: run \"%1 install\" once, which puts it there.")
			.arg(appimage, place);
	return QStringLiteral("%1 cannot be written to, so a newer version cannot take its place.").arg(running.absoluteFilePath());
}

QString HostUpdater::AppAppImage()
{
#if defined(_WIN32) || defined(__APPLE__)
	return QString();
#else
	const QString appimage = qEnvironmentVariable("APPIMAGE");
	if(appimage.isEmpty() || !HostSystem::CameWithApp())
		return QString();
	const QString path = QFileInfo(appimage).canonicalFilePath();
	if(path.isEmpty() || !QFileInfo(path).isWritable() || !QFileInfo(QFileInfo(path).absolutePath()).isWritable())
		return QString();
	return path;
#endif
}

void HostUpdater::CheckApp(std::function<bool()> is_busy)
{
	if(working)
		return;
	for_app = true;
	Check(std::move(is_busy));
}

void HostUpdater::Check(std::function<bool()> is_busy)
{
	if(working)
		return;
	working = true;
	busy = std::move(is_busy);
	// PSRPT_UPDATE_CHECK_URL: another address that answers like GitHub's "latest release", for
	// trying this out; files are followed from there only if it is on this computer
	const QString address = qEnvironmentVariable("PSRPT_UPDATE_CHECK_URL", QString::fromLatin1(kLatestRelease));
	also = qEnvironmentVariableIsSet("PSRPT_UPDATE_CHECK_URL")
		? QString::fromStdString(appupdate::TestServerPrefix(address.toStdString())) : QString();
	QNetworkRequest request = Request(QUrl(address), 15000);
	request.setRawHeader("Accept", "application/vnd.github+json");
	reply = network.get(request);
	QNetworkReply *answer = reply;
	connect(answer, &QNetworkReply::finished, this, [this, answer]() { Answered(answer); });
}

void HostUpdater::Answered(QNetworkReply *answer)
{
	answer->deleteLater();
	const QString mine = QCoreApplication::applicationVersion();
	if(answer->error() != QNetworkReply::NoError)
	{
		// The repository under the project's new name has no release yet: its releases are still
		// under the old name (the rename of 0.9.0 comes last)
		if(answer->url() == QUrl(QString::fromLatin1(kLatestRelease))
			&& answer->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 404)
		{
			QNetworkRequest request = Request(QUrl(QString::fromLatin1(kOldLatestRelease)), 15000);
			request.setRawHeader("Accept", "application/vnd.github+json");
			reply = network.get(request);
			QNetworkReply *again = reply;
			connect(again, &QNetworkReply::finished, this, [this, again]() { Answered(again); });
			return;
		}
		Finish(Failed, QString(), QStringLiteral("No answer about the latest version: %1").arg(answer->errorString()));
		return;
	}
	const QJsonObject release = QJsonDocument::fromJson(answer->read(4 * 1024 * 1024)).object();
	if(release.isEmpty())
	{
		Finish(Failed, QString(), QStringLiteral("The answer about the latest version could not be read."));
		return;
	}
	latest = QString::fromStdString(appupdate::ReleaseVersion(release.value(QStringLiteral("tag_name")).toString().toStdString()));
	// A draft, a pre-release ("1.2.3-rc1") or anything else that is not a plain version is not taken
	if(release.value(QStringLiteral("draft")).toBool() || release.value(QStringLiteral("prerelease")).toBool() || latest.isEmpty()
		|| !appupdate::NewerVersion(latest.toStdString(), mine.toStdString()))
	{
		Finish(Newest, mine, QStringLiteral("This is the newest version (%1).").arg(mine));
		return;
	}

	asset_name = QString::fromStdString(for_app ? appupdate::AssetName(latest.toStdString(), "linux", QSysInfo::buildCpuArchitecture().toStdString())
		: appupdate::HostAssetName(latest.toStdString(), QSysInfo::buildCpuArchitecture().toStdString()));
	asset_url.clear();
	sums_url.clear();
	asset_digest.clear();
	asset_size = 0;
	const QJsonArray assets = release.value(QStringLiteral("assets")).toArray();
	for(const QJsonValue &value : assets)
	{
		const QJsonObject asset = value.toObject();
		const QString name = asset.value(QStringLiteral("name")).toString();
		const QString url = asset.value(QStringLiteral("browser_download_url")).toString();
		// Only the project's own release files (or the test server's): the answer is not trusted with more
		if(asset_name.isEmpty() || !appupdate::TrustedUrl(url.toStdString(), also.toStdString()))
			continue;
		if(name == asset_name)
		{
			asset_url = QUrl(url);
			asset_size = static_cast<qint64>(asset.value(QStringLiteral("size")).toDouble());
			asset_digest = QString::fromStdString(appupdate::Sha256FromDigest(asset.value(QStringLiteral("digest")).toString().toStdString()));
		}
		else if(name == asset_name + QLatin1String(".sha256"))
			sums_url = QUrl(url);
	}
	if(asset_url.isEmpty())
	{
		Finish(Failed, latest, for_app ? QStringLiteral("Version %1 is out, but has no AppImage of the app for this computer.").arg(latest)
			: QStringLiteral("Version %1 is out, but has no controltogether-host of its own for this computer.").arg(latest));
		return;
	}
	if(sums_url.isEmpty() && asset_digest.isEmpty())
	{
		Finish(Failed, latest, QStringLiteral("Version %1 does not say what its download must be, so it is not taken.").arg(latest));
		return;
	}
	if(asset_size > kLargest)
	{
		Finish(Failed, latest, QStringLiteral("The download of version %1 is larger than controltogether-host can be, so it is not taken.").arg(latest));
		return;
	}
	if(busy && busy())
	{
		Finish(Busy, latest, QStringLiteral("Version %1 is out: it is put in place once nobody plays here.").arg(latest));
		return;
	}
	Download();
}

void HostUpdater::Download()
{
	const QString target = for_app ? AppAppImage() : OwnAppImage();
	if(target.isEmpty())
	{
		Finish(Failed, latest, for_app ? QStringLiteral("The app's AppImage cannot be written to, so a newer version cannot take its place.") : WhyNot());
		return;
	}
	// Written next to the running one, and put in its place in one step once it is checked
	file = std::make_unique<QSaveFile>(target);
	if(!file->open(QIODevice::WriteOnly))
	{
		const QString why = file->errorString();
		file.reset();
		Finish(Failed, latest, QStringLiteral("Could not write next to %1: %2").arg(target, why));
		return;
	}
	file->setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
		| QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::ExeOther);
	hash.reset();
	file_sum.clear();
	reply = network.get(Request(asset_url, 60000));
	QNetworkReply *download = reply;
	connect(download, &QNetworkReply::readyRead, this, [this, download]() {
		const QByteArray data = download->readAll();
		hash.addData(data);
		// More than any controltogether-host is, or somebody began to play: not now
		if(!file || file->write(data) != data.size() || file->size() > kLargest || (busy && busy()))
			download->abort();
	});
	connect(download, &QNetworkReply::finished, this, [this, download]() { Downloaded(download); });
}

void HostUpdater::Downloaded(QNetworkReply *download)
{
	download->deleteLater();
	if(!file)
		return;
	if(download->error() != QNetworkReply::NoError)
	{
		file->cancelWriting();
		file.reset();
		if(busy && busy())
			Finish(Busy, latest, QStringLiteral("Version %1 is put in place once nobody plays here.").arg(latest));
		else
			Finish(Failed, latest, QStringLiteral("The download of version %1 did not arrive: %2. Nothing was changed.")
				.arg(latest, download->errorString()));
		return;
	}
	file_sum = QString::fromLatin1(hash.result().toHex());
	if(sums_url.isEmpty())
	{
		Verify(QByteArray());
		return;
	}
	// The sum the release publishes next to the file
	reply = network.get(Request(sums_url, 20000));
	QNetworkReply *sums = reply;
	connect(sums, &QNetworkReply::finished, this, [this, sums]() {
		sums->deleteLater();
		if(!file)
			return;
		if(sums->error() != QNetworkReply::NoError)
		{
			file->cancelWriting();
			file.reset();
			Finish(Failed, latest, QStringLiteral("What the download of version %1 must be could not be fetched: %2. Nothing was changed.")
				.arg(latest, sums->errorString()));
			return;
		}
		Verify(sums->read(64 * 1024));
	});
}

void HostUpdater::Verify(const QByteArray &published)
{
	QStringList wanted;
	if(!sums_url.isEmpty())
		wanted.append(QString::fromStdString(appupdate::Sha256For(published.toStdString(), asset_name.toStdString())));
	if(!asset_digest.isEmpty())
		wanted.append(asset_digest);
	// Every sum there is has to be the file's; one that is missing where it should be is a no as well
	bool matches = !wanted.isEmpty();
	for(const QString &sum : std::as_const(wanted))
		matches = matches && !sum.isEmpty() && sum == file_sum;
	if(!matches)
	{
		file->cancelWriting();
		file.reset();
		Finish(Failed, latest, QStringLiteral("The download is not what version %1 says it must be, so it was thrown away. Nothing was changed.").arg(latest));
		return;
	}
	const QString place = file->fileName();
	if(!file->commit())
	{
		const QString why = file->errorString();
		file.reset();
		Finish(Failed, latest, QStringLiteral("Version %1 could not take the old one's place (%2): %3").arg(latest, place, why));
		return;
	}
	file.reset();
	Finish(Updated, latest, QStringLiteral("Version %1 is in place (%2).").arg(latest, place));
}

void HostUpdater::Finish(Result result, const QString &version, const QString &text)
{
	working = false;
	for_app = false;
	emit finished(result, version, text);
}
