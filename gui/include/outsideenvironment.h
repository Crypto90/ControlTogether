// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_OUTSIDEENVIRONMENT_H
#define CHIAKI_OUTSIDEENVIRONMENT_H

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

/**
 * The environment for a program started from the running AppImage that is not part of it:
 * what the AppImage put into it for itself points into the old one.
 */
inline QProcessEnvironment OutsideEnvironment()
{
	QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
	const QString appdir = environment.value(QStringLiteral("APPDIR"));
	if(!appdir.isEmpty())
	{
		const QStringList names = environment.keys();
		for(const QString &name : names)
		{
			const QString value = environment.value(name);
			if(!value.contains(appdir))
				continue;
			QStringList kept;
			const QStringList parts = value.split(QLatin1Char(':'));
			for(const QString &piece : parts)
			{
				if(!piece.contains(appdir))
					kept.append(piece);
			}
			if(kept.isEmpty())
				environment.remove(name);
			else
				environment.insert(name, kept.join(QLatin1Char(':')));
		}
	}
	for(const char *name : { "APPIMAGE", "APPDIR", "ARGV0", "OWD" })
		environment.remove(QLatin1String(name));
	return environment;
}

#endif // CHIAKI_OUTSIDEENVIRONMENT_H
