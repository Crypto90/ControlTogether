// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The setting sets (gui/src/settings.cpp), in a folder of the test's own: a set renamed keeps everything in it,
// also by upper and lower case alone and where both names lead to one store, as on Windows. A settings file opened
// takes the place of its own set alone, which is kept in a file first, and any other file changes nothing. And a set's
// private invite, made new when strangers may have it, also when it comes with an opened file.
//
//   build/test/settings-unit

#include <settings.h>

#include <coplay/invite.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>

#include <cstdio>
#include <cstring>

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

static QByteArray Read(const QString &path)
{
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

static QString Write(const QString &path, const QByteArray &bytes)
{
	QFile file(path);
	CHECK(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size());
	return path;
}

/** Everything in every store, and the files beside them. */
static QString Everything()
{
	QString all;
	const QDir folder = QFileInfo(StoreFile(QString())).absoluteDir();
	for(const QString &name : folder.entryList(QDir::Files, QDir::Name))
		all += name + "\n" + QString::fromUtf8(Read(folder.filePath(name)));
	return all;
}

static void Opening(const QString &dir)
{
	const QStringList two = { "PS4", "PS5" }, one = { "Steam" };
	Fill(QString(), two);
	{
		Settings s{QString()};
		s.SetCurrentProfile("guest");
	}
	Fill("guest", one);
	QString problem, kept;
	const QString mine = dir + "/mine.ini", guest = dir + "/guest.ini", renderer = dir + "/renderer.ini";
	{
		Settings s{QString()};
		s.SetCurrentProfile(QString());
		s.ExportSettings(mine);
		s.SetPlaceboDebandEnabled(false);
		s.ExportPlaceboSettings(renderer);
		s.SetPlaceboDebandEnabled(true);
	}
	{
		Settings s("guest");
		s.SetCurrentProfile("guest");
		s.ExportSettings(guest);
		s.SetCurrentProfile(QString());
	}
	const QByteArray whole = Read(mine);
	CHECK(whole.contains("this_profile="));

	// What is no settings file, or no whole one, changes nothing and is not asked about
	{
		Settings s{QString()};
		s.Sync();
		const QString before = Everything();
		const QString wrong = dir + "/wrong.ini";
		for(const QByteArray &bytes : { QByteArray(), QByteArray("[General]\nversion=2\nname=some game\n\n[video]\nwidth=1920\n"), QByteArray("Dear diary,\ntoday\n"),
				whole.left(whole.size() / 3), whole.left(whole.size() / 2), whole.left(whole.size() - 1),
				whole.left(whole.indexOf("[settings]") + 11), QByteArray(whole).replace("version=2", "version=3"), Read(renderer) })
		{
			Write(wrong, bytes);
			CHECK(!s.CheckSettingsFile(wrong).problem.isEmpty());
			problem.clear();
			CHECK(!s.ImportSettings(wrong, &problem, &kept) && !problem.isEmpty() && kept.isEmpty());
		}
		CHECK(!s.ImportSettings(dir + "/not there.ini", &problem, &kept) && !problem.isEmpty());
		for(const QByteArray &bytes : { QByteArray(), whole, Read(renderer).left(200), QByteArray(Read(renderer)).replace("version=0", "version=1") })
		{
			Write(wrong, bytes);
			CHECK(!s.PlaceboFileProblem(wrong).isEmpty());
			CHECK(!s.ImportPlaceboSettings(wrong, &problem, &kept) && !problem.isEmpty() && kept.isEmpty());
		}
		s.Sync();
		CHECK(Everything() == before);
	}

	// Its own set is replaced, the others and the list of the sets are not; also while another is in use
	Fill(QString(), { "New", "PS4", "PS5" });
	{
		Settings s("guest");
		s.SetCurrentProfile("guest");
		s.SetPsnRefreshToken("refresh guest");
		const Settings::ImportCheck check = s.CheckSettingsFile(mine);
		CHECK(check.problem.isEmpty() && check.set.isEmpty() && check.known);
		CHECK(check.summary.value("consoles").toInt() == 2 && check.summary.value("psn").toBool() && !check.summary.value("streamerMode").toBool());
		CHECK(s.ImportSettings(mine, &problem, &kept) && problem.isEmpty() && QFile::exists(kept));
		CHECK(s.GetCurrentProfile().isEmpty());
	}
	CHECK(Whole(QString(), two, QString()));
	CHECK(Whole("guest", one, "guest"));
	CHECK(Settings(QString()).GetProfiles().contains("guest"));
	CHECK(!(QFile::permissions(kept) & (QFile::ReadGroup | QFile::ReadOther)));

	// And back with the file that was kept, in the same way
	{
		Settings s{QString()};
		QString again;
		CHECK(s.ImportSettings(kept, &problem, &again) && again != kept);
		CHECK(s.GetRegisteredHosts().size() == 3);
	}
	CHECK(Whole(QString(), { "New", "PS4", "PS5" }, QString()));

	// A set's own file, over the set in use: this computer's companion devices stay
	{
		Settings s("guest");
		s.SetCurrentProfile("guest");
		s.RemoveRegisteredHost(Console("Steam", 1).GetServerMAC());
		QSettings store(QCoreApplication::organizationName(), QCoreApplication::applicationName() + "-guest");
		store.setValue("companion/devices", "tablet");
		store.sync();
		CHECK(s.ImportSettings(guest, &problem, &kept));
		CHECK(store.value("companion/devices").toString() == "tablet");
		CHECK(!Read(kept).contains("tablet"));
		s.SetCurrentProfile(QString());
	}
	CHECK(Whole("guest", one, "guest"));

	// A set this computer does not have is added; nothing is replaced, so nothing is kept
	{
		Settings s{QString()};
		s.DeleteProfile("guest");
		const Settings::ImportCheck check = s.CheckSettingsFile(guest);
		CHECK(check.problem.isEmpty() && check.set == "guest" && !check.known);
		kept.clear();
		CHECK(s.ImportSettings(guest, &problem, &kept) && kept.isEmpty());
		CHECK(s.GetProfiles().contains("guest") && s.GetCurrentProfile() == "guest");
	}
	CHECK(Whole("guest", one, "guest"));

	// The same set in other letters is that set (one store, on Windows), not a second one
	{
		Settings s("guest");
		CHECK(s.RenameProfile("guest", "Guest"));
		CHECK(s.CheckSettingsFile(guest).set == "Guest" && s.CheckSettingsFile(guest).known);
	}

	// The renderer's file, and back
	{
		Settings s{QString()};
		CHECK(s.GetPlaceboDebandEnabled());
		CHECK(s.PlaceboFileProblem(renderer).isEmpty());
		CHECK(s.ImportPlaceboSettings(renderer, &problem, &kept) && !s.GetPlaceboDebandEnabled());
		QString again;
		CHECK(s.ImportPlaceboSettings(kept, &problem, &again) && s.GetPlaceboDebandEnabled());
	}
}

/** The private invite stays from session to session, unless strangers have it: then the next session has another. */
static void NewInvites()
{
	Settings s{QString()};
	// None yet: nothing to make new
	CHECK(!s.RenewCoPlaySecretAfterStrangers());
	CHECK(s.GetCoPlaySecret().isEmpty() && !s.GetCoPlayNewInviteUnsaid());
	s.SetCoPlaySecret("friends");
	CHECK(!s.RenewCoPlaySecretAfterStrangers());
	CHECK(s.GetCoPlaySecret() == "friends");
	// A viewer the queue called had it. Whatever ended that session: the next start of the app knows
	s.SetCoPlaySecretWithStrangers("friends");
	s.Sync();
	{
		Settings next{QString()};
		CHECK(next.RenewCoPlaySecretAfterStrangers());
		coplay::Secret secret;
		CHECK(coplay::SecretFromString(next.GetCoPlaySecret().toStdString(), secret));
		CHECK(next.GetCoPlayNewInviteUnsaid());
		// Once, and the new one stays
		const QString fresh = next.GetCoPlaySecret();
		CHECK(!next.RenewCoPlaySecretAfterStrangers());
		CHECK(next.GetCoPlaySecret() == fresh);
		next.SetCoPlayNewInviteUnsaid(false);
		CHECK(!next.GetCoPlayNewInviteUnsaid());
	}
}

/** Where nothing is noted about who had the invite: what else is in the set says it, once. */
static void InvitesNotNoted()
{
	struct { const char *set; QMap<QString, QVariant> in_it; bool renewed; } sets[] = {
		{ "friends", {}, false },
		{ "relay", { { "coplay/relay_mode", 2 }, { "coplay/relay", "psrpt-relay://relay.example" }, { "supporter/key", "a key" } }, false },
		{ "queue", { { "coplay/queue/seats", 2 } }, true },
		{ "link", { { "supporter/room_name", "nico" } }, true },
		{ "link given up", { { "supporter/room_name", "" } }, true },
	};
	for(const auto &one : sets)
	{
		{
			Settings before(one.set);
			before.SetCoPlaySecret("friends");
			for(auto i = one.in_it.cbegin(); i != one.in_it.cend(); ++i)
				before.SetValue(i.key(), i.value());
		}
		Settings s(one.set);
		CHECK(s.RenewCoPlaySecretAfterStrangers() == one.renewed);
		CHECK((s.GetCoPlaySecret() != "friends") == one.renewed);
		CHECK(s.GetCoPlayNewInviteUnsaid() == one.renewed);
		// Once: from now on it is noted when strangers get it, whatever is set
		const QString kept = s.GetCoPlaySecret();
		s.SetValue("coplay/queue/seats", 3);
		s.SetSupporterRoomName("nico");
		s.Sync();
		Settings next(one.set);
		CHECK(!next.RenewCoPlaySecretAfterStrangers());
		CHECK(next.GetCoPlaySecret() == kept);
	}

	// The queue's key is one for all sets
	Settings s("queue key");
	s.SetCoPlaySecret("friends");
	s.SetQueueKey("Ctrl+Alt+Q");
	CHECK(s.RenewCoPlaySecretAfterStrangers());
}

/** A file whose private invite strangers may have got after it was saved: opened, it is made new, once. The set's own stays. */
static void InvitesInFiles(const QString &dir)
{
	enum class Saved { NoStrangersYet, AfterTheQueue, BeforeInvitesWereNoted };
	enum class Then { Nothing, TheQueue, AnotherComputer };
	struct { const char *name; Saved saved; Then then; bool renewed; } files[] = {
		{ "opened at once", Saved::NoStrangersYet, Then::Nothing, false },
		{ "opened at once, the queue used before", Saved::AfterTheQueue, Then::Nothing, false },
		{ "opened at once, nothing noted in it", Saved::BeforeInvitesWereNoted, Then::Nothing, false },
		{ "the queue used for the first time since", Saved::NoStrangersYet, Then::TheQueue, true },
		{ "the queue used again since", Saved::AfterTheQueue, Then::TheQueue, true },
		{ "the queue used since, nothing noted in it", Saved::BeforeInvitesWereNoted, Then::TheQueue, true },
		{ "another computer, no queue ever", Saved::NoStrangersYet, Then::AnotherComputer, false },
		{ "another computer, the queue used before", Saved::AfterTheQueue, Then::AnotherComputer, true },
		{ "another computer, nothing noted in it", Saved::BeforeInvitesWereNoted, Then::AnotherComputer, true },
	};
	// A session with the queue on, and its end
	const auto queue = [](Settings &s) {
		s.SetValue("coplay/queue/seats", 2);
		s.SetCoPlaySecretWithStrangers(s.GetCoPlaySecret());
		CHECK(s.RenewCoPlaySecretAfterStrangers());
		s.SetCoPlayNewInviteUnsaid(false);
	};
	// A computer that does not have the set, nor a key for the queue
	const auto without = []() {
		Settings s{QString()};
		s.SetCurrentProfile(QString());
		s.DeleteProfile("files");
		QSettings(QCoreApplication::organizationName(), QCoreApplication::applicationName() + "-files").clear();
		QSettings(QCoreApplication::organizationName(), QCoreApplication::applicationName()).remove("queue/key");
	};
	const QString path = dir + "/invite.ini";
	QString problem, kept;
	for(const auto &one : files)
	{
		const int failed_before = failed;
		without();
		QFile::remove(path);
		QString saved;
		{
			Settings s("files");
			s.SetCurrentProfile("files");
			s.SetCoPlaySecret("friends");
			CHECK(!s.RenewCoPlaySecretAfterStrangers());
			if(one.saved != Saved::NoStrangersYet)
				queue(s);
			saved = s.GetCoPlaySecret();
			s.ExportSettings(path);
			if(one.saved == Saved::BeforeInvitesWereNoted)
			{
				QSettings file(path, QSettings::IniFormat);
				CHECK(file.contains("coplay/secret_with_strangers"));
				file.remove("coplay/secret_with_strangers");
			}
			if(one.then == Then::TheQueue)
				queue(s);
		}
		if(one.then == Then::AnotherComputer)
			without();
		CHECK(Settings(QString()).ImportSettings(path, &problem, &kept));
		// The app looks at the set as it comes into use
		Settings s("files");
		CHECK(s.RenewCoPlaySecretAfterStrangers() == one.renewed);
		CHECK((s.GetCoPlaySecret() != saved) == one.renewed);
		CHECK(s.GetCoPlayNewInviteUnsaid() == one.renewed);
		CHECK(!s.RenewCoPlaySecretAfterStrangers());
		if(failed > failed_before)
			std::printf("  (%s)\n", one.name);
	}
	without();
}

/** Two of the app at once: the one that was open meanwhile does not host with the invite the other one's viewers had. */
static void AnotherOneHosts()
{
	Settings open("two");
	open.SetCoPlaySecret("friends");
	CHECK(!open.RenewCoPlaySecretAfterStrangers());
	open.Sync();
	CHECK(QProcess::execute(QCoreApplication::applicationFilePath(), { "hosts with the queue on", "two" }) == 0);
	CHECK(!open.RenewCoPlaySecretAfterStrangers());
	CHECK(!open.GetCoPlaySecret().isEmpty() && open.GetCoPlaySecret() != "friends");
	CHECK(open.GetCoPlayNewInviteUnsaid());
}

/** The other one of AnotherOneHosts(), a process of its own. */
static int HostsWithTheQueueOn(const QString &set)
{
	Settings s(set);
	s.SetCoPlaySecretWithStrangers(s.GetCoPlaySecret());
	return s.GetCoPlaySecret() == "friends" && s.RenewCoPlaySecretAfterStrangers() ? 0 : 1;
}

int main(int argc, char *argv[])
{
	const bool other_one = argc == 3 && std::strcmp(argv[1], "hosts with the queue on") == 0;
	QTemporaryDir dir;
	CHECK(dir.isValid());
	// Every store of the test in its own folder, never the app's; Windows and macOS have no folder to point elsewhere:
	// there other names, and what an earlier run left is taken out
	if(!other_one)
		qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
	QCoreApplication app(argc, argv);
	QCoreApplication::setOrganizationName(QStringLiteral("ControlTogether test"));
	QCoreApplication::setApplicationName(QStringLiteral("settings-unit"));
	if(other_one)
		return HostsWithTheQueueOn(argv[2]);
	for(const char *set : { "", "-living room", "-sofa", "-attic", "-guest", "-friends", "-relay", "-queue", "-link", "-link given up", "-two", "-queue key", "-files" })
		QSettings(QCoreApplication::organizationName(), QCoreApplication::applicationName() + set).clear();
	NewInvites();
	AnotherOneHosts();
	InvitesNotNoted();
	Renaming();
	Opening(dir.path());
	InvitesInFiles(dir.path());
	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
