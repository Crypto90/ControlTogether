// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Tells the user of an older build that a newer release exists. Once per start
// the app asks GitHub for the project's latest release and compares version
// numbers. It downloads and installs nothing by itself: it says so, and hands
// the release to AppUpdater (appupdater.h), which updates the app when the user
// says so, or offers the release page in the browser where the app cannot
// replace itself. Settings > Updates & logs has the switch for the check.

#include "qmlbackend.h"
#include "appupdate.h"
#include "appupdater.h"
#include "appupdatesocket.h"
#include "qmlmainwindow.h"
#include "settings.h"
#include "tray.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QScopeGuard>
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <QVersionNumber>

static const QString kReleasesPage = QStringLiteral("https://github.com/Crypto90/ControlTogether/releases");
static const QString kLatestRelease = QStringLiteral("https://api.github.com/repos/Crypto90/ControlTogether/releases/latest");
// The same under the project's name before 0.9.0: its releases stay there until the repository
// takes the new name (the last step of the rename), and GitHub sends the old addresses on after it
static const QString kOldReleasesPage = QStringLiteral("https://github.com/Crypto90/PSRemotePlayTogether/releases");
static const QString kOldLatestRelease = QStringLiteral("https://api.github.com/repos/Crypto90/PSRemotePlayTogether/releases/latest");

void QmlBackend::checkForUpdate()
{
    if (!settings->GetUpdateCheckEnabled())
        return;

    // PSRPT_UPDATE_CHECK_URL: another address that answers like GitHub's "latest release", for trying this out
    checkForUpdateAt(qEnvironmentVariable("PSRPT_UPDATE_CHECK_URL", kLatestRelease));
}

void QmlBackend::checkForUpdateAt(const QString &address)
{
    QNetworkRequest request{QUrl(address)};
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("ControlTogether/%1").arg(QCoreApplication::applicationVersion()));
    request.setTransferTimeout(10000);

    auto network = new QNetworkAccessManager(this);
    QNetworkReply *reply = network->get(request);
    update_checks_running++;
    connect(reply, &QNetworkReply::finished, this, [this, reply, network, address]() {
        reply->deleteLater();
        network->deleteLater();
        update_checks_running--;
        // Asked for by the game computer service: whatever the check found, it goes on from there
        auto after = qScopeGuard([this]() {
            if (unattended_update && update_checks_running == 0)
                QTimer::singleShot(0, this, &QmlBackend::RunUnattendedUpdate);
        });
        if (reply->error() != QNetworkReply::NoError) {
            // The repository under the project's new name has no release yet: they are still under the old name
            if (address == kLatestRelease && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 404) {
                checkForUpdateAt(kOldLatestRelease);
                return;
            }
            // No connection, or no release yet: nothing to tell the user
            qCInfo(chiakiGui) << "Update check: no answer," << reply->errorString();
            return;
        }
        const QJsonObject release = QJsonDocument::fromJson(reply->readAll()).object();
        if (release.value("draft").toBool() || release.value("prerelease").toBool())
            return;
        QString tag = release.value("tag_name").toString(); // "v1.2.3"
        if (tag.startsWith('v'))
            tag.remove(0, 1);
        qsizetype parsed = 0;
        const QVersionNumber latest = QVersionNumber::fromString(tag, &parsed);
        // "1.2.3-rc1" and anything else that is not a plain version number is not offered
        if (latest.isNull() || parsed != tag.size())
            return;
        const QVersionNumber mine = QVersionNumber::fromString(QCoreApplication::applicationVersion());
        if (QVersionNumber::compare(latest, mine) <= 0) {
            qCInfo(chiakiGui) << "Update check: this is the latest version," << mine.toString();
            return;
        }

        // Asked again every few hours: only a version not known yet is news (the start page's pill,
        // the question, and the note in a session in progress)
        if (update_version == latest.toString())
            return; // the same release again: its files are set already (an update may be under way)
        update_version = latest.toString();
        // Only ever a page of the project's own releases: the answer is not trusted with more
        const QString page = release.value("html_url").toString();
        update_url = page.startsWith(kReleasesPage + '/') || page.startsWith(kOldReleasesPage + '/') ? page : kReleasesPage;
        // Its files and its notes, for updating from inside the app. Asked of a server on this
        // computer for trying it out, files from that server are followed too, and from no other:
        // the variable cannot point the app at files somewhere else
        // (the same rule as a game computer's own update, appupdate.h)
        QString also;
        if (qEnvironmentVariableIsSet("PSRPT_UPDATE_CHECK_URL"))
            also = QString::fromStdString(appupdate::TestServerPrefix(address.toStdString()));
        app_updater->SetRelease(update_version, release.value("assets").toArray(), release.value("body").toString(), also);
        qCInfo(chiakiGui) << "Update check: version" << update_version << "is available, this is" << mine.toString();
        emit updateChanged();
        // "Later" was said to this version already: the start page still shows it, nothing asks again
        if (settings->GetUpdateSkippedVersion() != update_version)
            emit updateFound(update_version);
    });
}

void QmlBackend::openUpdatePage()
{
    QDesktopServices::openUrl(QUrl(update_url.isEmpty() ? kReleasesPage : update_url));
}

void QmlBackend::openLocalNetworkSettings()
{
#ifdef __APPLE__
    QDesktopServices::openUrl(QUrl(QStringLiteral("x-apple.systempreferences:com.apple.preference.security?Privacy_LocalNetwork")));
#endif
}

void QmlBackend::skipUpdate()
{
    if (!update_version.isEmpty())
        settings->SetUpdateSkippedVersion(update_version);
}

// ------------------------------------------------------------------ asked by the game computer service

void QmlBackend::ListenForUpdateRequests()
{
    const QString name = AppUpdateSocketName();
    {
        // Another copy of the app (one more, started for trying something) has it already: it keeps it
        QLocalSocket probe;
        probe.connectToServer(name);
        if (probe.waitForConnected(200)) {
            probe.disconnectFromServer();
            return;
        }
    }
    // Left behind by an app that did not end properly
    QLocalServer::removeServer(name);
    update_server = new QLocalServer(this);
    update_server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!update_server->listen(name)) {
        qCInfo(chiakiGui) << "Update requests from the game computer service: cannot listen," << update_server->errorString();
        delete update_server;
        update_server = nullptr;
        return;
    }
    connect(update_server, &QLocalServer::newConnection, this, [this]() {
        while (update_server && update_server->hasPendingConnections()) {
            QLocalSocket *socket = update_server->nextPendingConnection();
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QLocalSocket::readyRead, this, [this, socket]() {
                if (!socket->canReadLine())
                    return;
                const QByteArray line = socket->readLine(64).trimmed();
                socket->write("ok\n");
                socket->flush();
                socket->disconnectFromServer();
                if (line == "update" || line == "update quit")
                    UpdateUnattended(line == "update quit");
            });
        }
    });
}

void QmlBackend::UpdateUnattended(bool quit_if_nothing)
{
    qCInfo(chiakiGui) << "Update: the game computer service asks for the newest version (asked on another computer)";
    unattended_quit = quit_if_nothing;
    unattended_update = true;
    // Asked for, so also where the app's own check is switched off
    checkForUpdateAt(qEnvironmentVariable("PSRPT_UPDATE_CHECK_URL", kLatestRelease));
}

void QmlBackend::RunUnattendedUpdate()
{
    if (!unattended_update || update_checks_running > 0)
        return;
    // Not in the middle of a session here: once it is over
    if (session) {
        QTimer::singleShot(60 * 1000, this, &QmlBackend::RunUnattendedUpdate);
        return;
    }
    unattended_update = false;
    TrayIcon *tray_icon = qobject_cast<TrayIcon *>(tray);
    const bool hidden = tray_icon && tray_icon->Hidden();
    if (app_updater->busy())
        return; // at it already
    if (!app_updater->possible()) {
        if (app_updater->version().isEmpty())
            qCInfo(chiakiGui) << "Update: this is the newest version," << QCoreApplication::applicationVersion();
        else
            qCInfo(chiakiGui) << "Update: version" << app_updater->version() << "cannot be put in place here:" << app_updater->reason();
        // Started only for this: nothing more to do
        if (unattended_quit && hidden)
            QTimer::singleShot(0, qApp, &QCoreApplication::quit);
        return;
    }
    qCInfo(chiakiGui) << "Update: putting version" << app_updater->version() << "in place";
    // Back as it was: an app in the tray starts in the tray again (main.cpp)
    if (hidden)
        QSettings().setValue(QStringLiteral("app_update/restart_in_tray"), true);
    app_updater->start();
}
