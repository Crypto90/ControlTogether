// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The setting sets (gui/src/settings.cpp), in a folder of the test's own: a set renamed keeps everything in it,
// also by upper and lower case alone and where both names lead to one store, as on Windows.
//
//   build/test/settings-unit

#include <settings.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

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

static QString StoreFile(const QString &set)
{
	return QSettings(QCoreApplication::organizationName(), QCoreApplication::applicationName() + (set.isEmpty() ? QString() : "-" + set)).fileName();
}

static RegisteredHost Console(const QString &name, uint8_t number)
{
	QTemporaryDir dir;
	QSettings s(dir.filePath("console.ini"), QSettings::IniFormat);
	const uint8_t mac[6] = { 1, 2, 3, 4, 5, number };
	s.setValue("target", static_cast<int>(CHIAKI_TARGET_PS5_1));
	s.setValue("server_nickname", name);
	s.setValue("server_mac", QByteArray(reinterpret_cast<const char *>(mac), 6));
	s.setValue("rp_regist_key", QByteArray("key of " + name.toUtf8()).leftJustified(CHIAKI_SESSION_AUTH_SIZE, '.', true));
	s.setValue("rp_key", QByteArray("morning " + name.toUtf8()).leftJustified(16, '.', true));
	return RegisteredHost::LoadFromSettings(&s);
}

/** A set with consoles, a PSN login and a key, in use or not. */
static void Fill(const QString &set, const QStringList &consoles)
{
	Settings s(set);
	uint8_t number = 0;
	for(const QString &c : consoles)
		s.AddRegisteredHost(Console(c, ++number));
	s.SetPsnRefreshToken("refresh " + set);
	s.SetPsnAccountId("account " + set);
	s.SetCoPlaySecret("secret " + set);
}

static bool Whole(const QString &set, const QStringList &consoles, const QString &of)
{
	Settings s(set);
	QStringList names;
	for(const RegisteredHost &h : s.GetRegisteredHosts())
		names.append(h.GetServerNickname());
	names.sort();
	return names == consoles && s.GetPsnRefreshToken() == "refresh " + of && s.GetPsnAccountId() == "account " + of
		&& s.GetCoPlaySecret() == "secret " + of;
}

static void Renaming()
{
	const QStringList two = { "PS4", "PS5" };
	{
		Settings start{QString()};
		start.SetCurrentProfile("living room");
	}
	Fill("living room", two);

	// Another name, the set not in use
	{
		Settings s{QString()};
		s.SetCurrentProfile(QString());
		CHECK(s.RenameProfile("living room", "sofa"));
		CHECK(s.GetProfiles() == QStringList({ "sofa" }));
		CHECK(!s.RenameProfile("sofa", "Default"));
	}
	CHECK(Whole("sofa", two, "living room"));
	CHECK(QSettings(StoreFile("living room"), QSettings::IniFormat).allKeys().isEmpty());

	// By upper and lower case alone
	{
		Settings s{QString()};
		CHECK(s.RenameProfile("sofa", "Sofa"));
		CHECK(s.GetProfiles() == QStringList({ "Sofa" }));
	}
	CHECK(Whole("Sofa", two, "living room"));

#ifndef Q_OS_WIN
	// The same where both names are one store, as Windows' registry and most Macs' disks have it: here one name's
	// file is a link to the other's. Not in use, then in use
	QFile::remove(StoreFile("SOFA"));
	CHECK(QFile::link(StoreFile("Sofa"), StoreFile("SOFA")));
	{
		Settings s{QString()};
		CHECK(s.RenameProfile("Sofa", "SOFA"));
	}
	CHECK(Whole("SOFA", two, "living room"));
	CHECK(Whole("Sofa", two, "living room"));
	{
		Settings s{QString()};
		s.SetCurrentProfile("SOFA");
	}
	{
		Settings s("SOFA");
		bool told = false;
		QObject::connect(&s, &Settings::CurrentProfileChanged, &s, [&told]() { told = true; });
		CHECK(s.RenameProfile("SOFA", "Sofa"));
		CHECK(told && s.GetCurrentProfile() == "Sofa");
	}
	CHECK(Whole("Sofa", two, "living room"));
	QFile::remove(StoreFile("SOFA"));
#endif

	// What a set of that name left behind does not come along
	{
		QSettings left(QCoreApplication::organizationName(), QCoreApplication::applicationName() + "-attic");
		left.setValue("settings/streamer_mode", true);
	}
	{
		Settings s("Sofa");
		CHECK(s.RenameProfile("Sofa", "attic"));
		CHECK(!s.RenameProfile("nobody", "somebody"));
	}
	CHECK(Whole("attic", two, "living room"));
	CHECK(!Settings("attic").GetStreamerMode());
}

int main(int argc, char *argv[])
{
	QTemporaryDir dir;
	CHECK(dir.isValid());
	// Every store of the test in its own folder, never the app's; Windows and macOS have no folder to point elsewhere:
	// there other names, and what an earlier run left is taken out
	qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
	QCoreApplication app(argc, argv);
	QCoreApplication::setOrganizationName(QStringLiteral("ControlTogether test"));
	QCoreApplication::setApplicationName(QStringLiteral("settings-unit"));
	for(const char *set : { "", "-living room", "-sofa", "-attic" })
		QSettings(QCoreApplication::organizationName(), QCoreApplication::applicationName() + set).clear();
	Renaming();
	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
