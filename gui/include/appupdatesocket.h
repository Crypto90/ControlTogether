// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_APPUPDATESOCKET_H
#define PSRPT_APPUPDATESOCKET_H

#include <QByteArray>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QString>

#ifdef Q_OS_MACOS
#include <unistd.h>
#endif

/**
 * Where the app, while it runs, takes a request to update itself from this computer's game computer
 * service (docs/game-computer.md, "Updating it from another computer"): a local socket of this user,
 * which the app opens (QmlBackend::ListenForUpdateRequests) and controltogether-host writes one line
 * to: "update", or "update quit" when it started the app only for this. The same name for both:
 * from the user's home and the app's own names (GamerNova, PSRemotePlayTogether), as the app's
 * settings are found.
 */
inline QString AppUpdateSocketName()
{
	const QByteArray who = (QDir::homePath() + QStringLiteral("|GamerNova|PSRemotePlayTogether")).toUtf8();
	const QString name = QStringLiteral("psrpt-update-") + QString::fromLatin1(QCryptographicHash::hash(who, QCryptographicHash::Sha256).toHex().left(16));
	// Where both find it, whatever their environment says: the service is started by launchd or
	// systemd, the app from the desktop, and their temporary folders may differ
#if defined(Q_OS_MACOS)
	char dir[1024];
	const size_t n = confstr(_CS_DARWIN_USER_TEMP_DIR, dir, sizeof(dir));
	if(n > 0 && n <= sizeof(dir))
		return QDir(QString::fromUtf8(dir)).filePath(name);
	return name;
#elif defined(Q_OS_UNIX)
	const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
	if(!runtime.isEmpty() && QFileInfo(runtime).isDir())
		return QDir(runtime).filePath(name);
	return QStringLiteral("/tmp/") + name;
#else
	return name; // a named pipe of this user's
#endif
}

#endif // PSRPT_APPUPDATESOCKET_H
