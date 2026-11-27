// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Supporters' room links in the app (gui/src/supporterlinks.cpp, docs/supporters.md): the address
// the app writes, "https://play.gamernova.net/r/<name>", whose path a chat app's preview fetcher
// sends to the server; the names the app's Join reads, in that form and as links of 0.8.0 and
// before said them ("…/#r=<name>"); and what is no room link. The page reads them alike
// (web/js/roomlinks.js, test/web/roomlinks.test.mjs).
//
//   build/gui/supporterlinks-test

#include "supporterlinks.h"

#include <QCoreApplication>
#include <QString>

#include <cstdio>

static int checks = 0;
static int failed = 0;

static void Check(const char *what, bool good, const QString &detail = QString())
{
	checks++;
	if(good)
		return;
	failed++;
	std::printf("FAILED: %s\n", what);
	if(!detail.isEmpty())
		std::printf("  got: %s\n", qPrintable(detail));
}

static void Name(const char *text, const char *expected)
{
	const QString got = supporter::NameInLink(QString::fromUtf8(text));
	Check(text, got == QString::fromUtf8(expected), got.isEmpty() ? QStringLiteral("(none)") : got);
}

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);

	// The address the app writes: the page's address and "r/<name>", no "#"
	Check("the room link's address", supporter::LinkUrl(QStringLiteral("nico")) == QStringLiteral("https://play.controltogether.com/r/nico"),
		supporter::LinkUrl(QStringLiteral("nico")));
	for(const char *n : { "nico", "crypto90", "the-longest-room-name-24", "a-b" })
	{
		const QString name = QString::fromLatin1(n);
		Check("what the app writes, it reads", supporter::NameInLink(supporter::LinkUrl(name)) == name, supporter::LinkUrl(name));
	}

	// The new form, wherever the page is: its path ends in "/r/<name>" (on the page's address since 0.9.1,
	// and on play.gamernova.net, where the links of 0.8.1 to 0.9.0 are)
	Name("https://play.controltogether.com/r/nico", "nico");
	Name("play.controltogether.com/r/Crypto90", "crypto90");
	Name("https://play.gamernova.net/r/nico", "nico");
	Name("  play.gamernova.net/r/nico/\n", "nico");
	Name("http://play.gamernova.net/r/crypto90", "crypto90");
	Name("https://crypto90.github.io/ControlTogether/r/nico", "nico");
	Name("http://127.0.0.1:8765/web/r/nico", "nico");
	Name("/r/nico", "nico");
	Name("r/nico", "nico");
	Name("https://play.gamernova.net/r/nico?utm_source=x", "nico");
	Name("https://play.gamernova.net/r/nico#later", "nico");
	Name("https://play.gamernova.net/r/the-longest-room-name-24", "the-longest-room-name-24");

	// The links of 0.8.0 and before still work
	Name("https://play.gamernova.net/#r=nico", "nico");
	Name("https://crypto90.github.io/ControlTogether/#r=nico", "nico");
	Name("#r=nico", "nico");
	Name("r=nico", "nico");
	Name("https://play.gamernova.net/#r=nico&n=Crypto90", "nico");

	// Names the room links never give out, and paths that only look alike
	Name("https://play.gamernova.net/r/Ni--Co", "");
	Name("https://play.gamernova.net/r/ab", "");
	Name("https://play.gamernova.net/r/-nico", "");
	Name("https://play.gamernova.net/r/nico-", "");
	Name("https://play.gamernova.net/r/ni--co", "");
	Name("https://play.gamernova.net/r/this-name-is-far-too-long-for-it", "");
	Name("https://play.gamernova.net/r/nico/more", "");
	Name("https://play.gamernova.net/r/../etc", "");
	Name("https://play.gamernova.net/rr/nico", "");
	Name("https://play.gamernova.net/r/", "");
	Name("https://play.gamernova.net/", "");
	Name("", "");
	// An invite whose meeting point has "/r/<something>" in its address is an invite, not a room link
	Name("https://play.gamernova.net/#AbCdEfGhIjKlMnOpQrStUv?meet=meet.example.org/r/abcd", "");
	Name("https://play.gamernova.net/#AbCdEfGhIjKlMnOpQrStUv?meet=https://meet.example.org/r/abcd&n=Ann", "");
	Name("psrpt://-/AbCdEfGhIjKlMnOpQrStUv", "");
	// Typed with capitals, as a room's preview spells its owner's name: the same link
	Name("https://play.gamernova.net/r/Crypto90", "crypto90");
	Name("play.gamernova.net/r/NICO", "nico");
	Name("https://play.gamernova.net/#r=Nico", "nico");
	Name("https://play.gamernova.net/r/Ni--co", "");
	Name("https://play.gamernova.net/r/Nic\xc3\xb6", "");

	Check("a name", supporter::ValidName(QStringLiteral("nico")));
	Check("no capitals", !supporter::ValidName(QStringLiteral("Nico")));
	Check("no double dash", !supporter::ValidName(QStringLiteral("ni--co")));

	// The owner's spelling: the same name, only capitals may differ
	Check("a spelling", supporter::ValidSpelling(QStringLiteral("Crypto90"), QStringLiteral("crypto90")));
	Check("all capitals", supporter::ValidSpelling(QStringLiteral("NICO-PLAYS"), QStringLiteral("nico-plays")));
	Check("the name itself", supporter::ValidSpelling(QStringLiteral("nico"), QStringLiteral("nico")));
	Check("not another name", !supporter::ValidSpelling(QStringLiteral("Nico2"), QStringLiteral("nico")));
	Check("not with a dash moved", !supporter::ValidSpelling(QStringLiteral("Ni-co"), QStringLiteral("nico")));
	Check("not with letters that only look alike", !supporter::ValidSpelling(QString::fromUtf8("Ni\xe2\x84\xaao"), QStringLiteral("niko")));
	Check("not with a dotted capital I", !supporter::ValidSpelling(QString::fromUtf8("N\xc4\xb0" "CO"), QStringLiteral("nico")));
	Check("not of what is no name", !supporter::ValidSpelling(QStringLiteral("Ni--Co"), QStringLiteral("ni--co")));

	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
