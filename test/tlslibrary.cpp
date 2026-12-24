// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Which OpenSSL runs: the app's own (co-play's encryption, browser guests) is a version 3 or newer, and Qt's TLS (the
// looks, friends, the updates), which opens it by its name while it runs, has the very same one. Linux only looks at the
// files: with a folder, both have to come from there, as in an AppImage (scripts/ci/build-linux.sh).
//
//   build/gui/tlslibrary-test [folder]

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSet>
#include <QSslSocket>

#include <openssl/crypto.h>

#include <cstdio>

static int checks = 0;
static int failed = 0;

#define CHECK(cond) \
	do \
	{ \
		checks++; \
		if(!(cond)) \
		{ \
			failed++; \
			std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while(0)

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	const QString own = QString::fromLatin1(OpenSSL_version(OPENSSL_VERSION));
	std::printf("the app: %s\n", qPrintable(own));
	CHECK(OpenSSL_version_num() >= 0x30000000UL);

	CHECK(QSslSocket::supportsSsl());
	const QString qt = QSslSocket::sslLibraryVersionString();
	std::printf("Qt's TLS (%s): %s\n", qPrintable(QSslSocket::activeBackend()), qPrintable(qt));
	// Windows and macOS have TLS of their own, which Qt may use
	if(QSslSocket::activeBackend() == QLatin1String("openssl"))
		CHECK(qt == own);

#ifdef Q_OS_LINUX
	// One file of each in the process, both from the same folder
	const QString folder = argc > 1 ? QDir(QString::fromLocal8Bit(argv[1])).canonicalPath() : QString();
	QSet<QString> ssl, crypto;
	QFile maps(QStringLiteral("/proc/self/maps"));
	CHECK(maps.open(QIODevice::ReadOnly));
	const QList<QByteArray> lines = maps.readAll().split('\n');
	for(const QByteArray &line : lines)
	{
		const int at = line.indexOf('/');
		const QString path = at < 0 ? QString() : QString::fromLocal8Bit(line.mid(at));
		const QString name = path.section(QLatin1Char('/'), -1);
		if(name.startsWith(QLatin1String("libssl.so")))
			ssl.insert(path);
		else if(name.startsWith(QLatin1String("libcrypto.so")))
			crypto.insert(path);
	}
	for(const QSet<QString> &found : { ssl, crypto })
	{
		CHECK(found.size() == 1);
		for(const QString &path : found)
		{
			std::printf("%s\n", qPrintable(path));
			CHECK(folder.isEmpty() || path.section(QLatin1Char('/'), 0, -2) == folder);
		}
	}
#endif
	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
