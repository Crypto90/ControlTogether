// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Friends end to end, as the app does them (gui/src/friends.cpp): clients with folders of their
// own against a real friends server (server/friends/psrpt_friends.php). test/friends-client.sh
// starts the server with php -S and runs this with its address. Nothing here touches the
// player's settings or password store: the clients get no store name, their keys stay in the
// temporary folders, and the one part about the store has a stand-in.
//
// A request and a yes, statuses, chats both ways, link previews, a second device of the same
// identity from a backup, friend codes, a new friend link, unfriending and blocking, and the
// state read again after a restart. The second argument is the web server's folder: the pages whose links get a
// preview are written there.
//
// With --peer it is instead the app on the other side for another client's test (the browser's,
// test/web/friends-client.test.mjs): it prints "LINK <friend link>", "FP <fingerprint>" and
// "CODE <friend code>", looks up a friend code that comes on its input as "code <digits>"
// ("LOOKED <fp> <name>", or "LOOKED - <why not>"),
// accepts every request ("ACCEPTED <fp>"), answers every message with "echo: <text>" as a reply
// to it ("GOT <fp> <text>"; "QUOTE <fp> <text>" if the message was itself a reply, with the
// text it quotes), deletes its last echo when asked "delete your echo" ("DELETED <id>"), says
// which of the other's messages were deleted ("GONE <id>"), shows "Playing Peer Game on PS5" as
// its status, and ends after the given seconds or when "quit" comes on its input.
//
//   friends-client-test <server> --peer <folder> <name> <seconds>
//
// It also links devices: "show" on its input shows a link ("SHOWN <link>"), "confirm" says yes to
// the six digits; every step prints "STATE <state> <digits>". With --device in place of --peer it
// starts with friends off, to become one more device of somebody ("join <link>"), and echoes
// nothing: it tells every message it has ("HAS <chat> <mine or theirs> <text>"). "say <chat>
// <text>" makes either write.

#include "friends.h"
#include "friendgift.h"
#include "keystore.h"

#include <coplay/crypto.h>
#include <coplay/friends_crypto.h>

#include <QBuffer>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QPainter>
#include <QUrl>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QHash>
#include <QSet>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>

#include <QSocketNotifier>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <memory>

// The password store, a stand-in for gui/src/keystore.cpp: what is in it, and whether it gives and
// takes anything right now. As the app's, what the store did not take is kept until the app quits
namespace keystore {

static QHash<QString, QString> store, memory;
static bool gives = true, takes = true;
static int asked = 0;

bool Save(const QString &name, const QString &secret, QString *)
{
	memory.remove(name);
	(takes ? store : memory).insert(name, secret);
	return takes;
}

QString Load(const QString &name)
{
	asked++;
	return memory.contains(name) ? memory.value(name) : gives ? store.value(name) : QString();
}

void Remove(const QString &name)
{
	memory.remove(name);
	store.remove(name);
}

QString StoreName()
{
	return QStringLiteral("a stand-in");
}

} // namespace keystore

static int failures = 0;
static int checks = 0;

#define CHECK(what) \
	do { \
		checks++; \
		if(!(what)) \
		{ \
			failures++; \
			std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #what); \
		} \
	} while(0)

static void Spin(int ms)
{
	QEventLoop loop;
	QTimer::singleShot(ms, &loop, &QEventLoop::quit);
	loop.exec();
}

/** Until every client has no request under way (and a little longer, for what the answers start). */
static bool Settle(std::initializer_list<FriendsClient *> clients, int ms = 20000)
{
	QElapsedTimer t;
	t.start();
	int quiet = 0;
	while(t.elapsed() < ms)
	{
		Spin(50);
		bool busy = false;
		for(FriendsClient *c : clients)
			busy = busy || c->Pending() > 0;
		quiet = busy ? 0 : quiet + 1;
		if(quiet >= 4)
			return true;
	}
	return false;
}

/** Asks the server again (each client in turn) and lets everything that follows finish. */
static void Refresh(std::initializer_list<FriendsClient *> clients)
{
	for(FriendsClient *c : clients)
	{
		c->refresh();
		Settle(clients);
	}
}

/** What a lookup of a friend code or link said. */
struct Looked
{
	bool ok = false;
	QString fp, name, error, link;
};

/** Looks up a friend code or link and waits for the answer. */
static Looked LookUp(FriendsClient &c, const QString &text)
{
	Looked out;
	bool came = false;
	const QMetaObject::Connection connection = QObject::connect(&c, &FriendsClient::linkLooked,
		[&](bool ok, const QString &fp, const QString &name, const QString &, const QString &error, const QString &link) {
			out = { ok, fp, name, error, link };
			came = true;
		});
	c.lookUp(text);
	QElapsedTimer t;
	t.start();
	while(!came && t.elapsed() < 20000)
		Spin(20);
	QObject::disconnect(connection);
	return out;
}

static QVariantMap Entry(const QVariantList &list, const QString &key, const QString &value)
{
	for(const QVariant &v : list)
	{
		if(v.toMap().value(key).toString() == value)
			return v.toMap();
	}
	return QVariantMap();
}

static QStringList Texts(const FriendsClient &c, const QString &chat, bool mine)
{
	QStringList out;
	for(const QVariant &v : c.messages(chat))
	{
		if(v.toMap().value(QStringLiteral("mine")).toBool() == mine)
			out.append(v.toMap().value(QStringLiteral("text")).toString());
	}
	return out;
}

// Gifts: the app's rules (friendgift.cpp) answer as the page's (web/js/friends/gift.js) to the same cases
static void GiftVectors()
{
#ifdef GIFT_VECTORS
	QFile f(QStringLiteral(GIFT_VECTORS));
	CHECK(f.open(QIODevice::ReadOnly));
	const QJsonObject v = QJsonDocument::fromJson(f.readAll()).object();
	CHECK(!v.isEmpty());
	for(const QJsonValue &c : v.value(QStringLiteral("codes")).toArray())
		CHECK(friendgift::NormalCode(c[0].toString()) == c[1].toString());
	for(const QJsonValue &c : v.value(QStringLiteral("found")).toArray())
		CHECK(friendgift::CodeIn(c[0].toString()) == c[1].toString());
	for(const QJsonValue &c : v.value(QStringLiteral("kinds")).toArray())
		CHECK(friendgift::KindOf(c[0].toString()) == c[1].toString() && friendgift::IdOf(c[0].toString()) == c[2].toString());
	for(const QJsonValue &c : v.value(QStringLiteral("clean")).toArray())
	{
		const QJsonObject got = friendgift::CleanGift(c[0]);
		const bool same = c[1].isNull() ? got.isEmpty() : got == c[1].toObject();
		if(!same)
			std::printf("gift clean: %s -> %s\n", QJsonDocument(QJsonArray{ c[0] }).toJson(QJsonDocument::Compact).constData(),
				QJsonDocument(got).toJson(QJsonDocument::Compact).constData());
		CHECK(same);
	}
	for(const QJsonValue &c : v.value(QStringLiteral("fits")).toArray())
		CHECK(friendgift::Fits(c[0].toString(), c[1].toObject()) == c[2].toString());
	for(const QJsonValue &c : v.value(QStringLiteral("whatOfPeek")).toArray())
		CHECK(friendgift::WhatOfPeek(c[0].toObject()) == c[1].toString());
	// Cut to bytes, never inside a character
	const QJsonObject cut = friendgift::CleanGift(QJsonObject{ { QStringLiteral("v"), 1 }, { QStringLiteral("code"), QStringLiteral("ABCD-EFGH-JKLM-NPQR") },
		{ QStringLiteral("what"), QStringLiteral("four") }, { QStringLiteral("name"), QString(QStringLiteral("🎁")).repeated(40) } });
	CHECK(cut.value(QStringLiteral("name")).toString() == QString(QStringLiteral("🎁")).repeated(20));
	// The catalogue as the page's
	const QVariantList items = friendgift::Catalogue(
		{ QVariantMap{ { QStringLiteral("id"), QStringLiteral("ember") }, { QStringLiteral("name"), QStringLiteral("Ember") }, { QStringLiteral("kofi"), QStringLiteral("aa11bb22cc") } },
			QVariantMap{ { QStringLiteral("id"), QStringLiteral("noir") }, { QStringLiteral("name"), QStringLiteral("Noir") }, { QStringLiteral("kofi"), QString() } } },
		{ QVariantMap{ { QStringLiteral("id"), QStringLiteral("ember-glow") }, { QStringLiteral("name"), QStringLiteral("Ember") }, { QStringLiteral("look"), QStringLiteral("ember") }, { QStringLiteral("kofi"), QStringLiteral("dd33ee44ff") } },
			QVariantMap{ { QStringLiteral("id"), QStringLiteral("walnut") }, { QStringLiteral("name"), QStringLiteral("Walnut") }, { QStringLiteral("kofi"), QStringLiteral("1234567890") } },
			// A set's skins: the set has the item, a code for each friend
			QVariantMap{ { QStringLiteral("id"), QStringLiteral("golden-hour") }, { QStringLiteral("name"), QStringLiteral("Golden Hour") }, { QStringLiteral("set"), QStringLiteral("perfect-fit") },
				{ QStringLiteral("setName"), QStringLiteral("Perfect Fit") }, { QStringLiteral("setOf"), 2 }, { QStringLiteral("setKofi"), QStringLiteral("ab12cd34ef") } },
			QVariantMap{ { QStringLiteral("id"), QStringLiteral("blue-hour") }, { QStringLiteral("name"), QStringLiteral("Blue Hour") }, { QStringLiteral("set"), QStringLiteral("perfect-fit") },
				{ QStringLiteral("setName"), QStringLiteral("Perfect Fit") }, { QStringLiteral("setOf"), 2 }, { QStringLiteral("setKofi"), QStringLiteral("ab12cd34ef") } },
			QVariantMap{ { QStringLiteral("id"), QStringLiteral("ace-of-hearts") }, { QStringLiteral("name"), QStringLiteral("Ace of Hearts") }, { QStringLiteral("set"), QStringLiteral("four-of-a-kind") },
				{ QStringLiteral("setName"), QStringLiteral("Four of a Kind") }, { QStringLiteral("setOf"), 4 }, { QStringLiteral("setKofi"), QStringLiteral("fe98dc76ba") } },
			QVariantMap{ { QStringLiteral("id"), QStringLiteral("no-item") }, { QStringLiteral("name"), QStringLiteral("No Item") }, { QStringLiteral("set"), QStringLiteral("no-item-yet") },
				{ QStringLiteral("setName"), QStringLiteral("No Item Yet") }, { QStringLiteral("setOf"), 2 }, { QStringLiteral("setKofi"), QString() } } });
	QStringList whats, prices;
	for(const QVariant &i : items)
	{
		whats << i.toMap().value(QStringLiteral("what")).toString();
		prices << i.toMap().value(QStringLiteral("price")).toString();
	}
	CHECK(whats == QStringList({ QStringLiteral("year"), QStringLiteral("four"), QStringLiteral("match:perfect-fit"), QStringLiteral("match:four-of-a-kind"),
		QStringLiteral("look:ember"), QStringLiteral("lookskin:ember"), QStringLiteral("skin:ember-glow"), QStringLiteral("skin:walnut") }));
	CHECK(prices == QStringList({ QStringLiteral("40 €"), QStringLiteral("9 €"), QStringLiteral("5 €"), QStringLiteral("9 €"), QStringLiteral("3 €"),
		QStringLiteral("5 €"), QStringLiteral("3 €"), QStringLiteral("3 €") }));
	// A look's skin carries the look's name: the two together name it once, then the types
	CHECK(items.at(5).toMap().value(QStringLiteral("name")).toString() == QLatin1String("Ember look with controller skin"));
	// A look's own skin names its look (the shop's shelf: as new as the look), any other skin none
	CHECK(items.at(6).toMap().value(QStringLiteral("look")).toString() == QLatin1String("ember"));
	CHECK(!items.at(7).toMap().contains(QStringLiteral("look")));
	// A look's own pieces: each on its own item or its look's, its whole set once its emote pack is out, never anything earned
	auto map = [](std::initializer_list<std::pair<QString, QVariant>> l) {
		QVariantMap m;
		for(const auto &p : l)
			m.insert(p.first, p.second);
		return m;
	};
	const QVariantList pieced = friendgift::Catalogue(
		{ map({ { "id", "ember" }, { "name", "Ember" }, { "kofi", "aa11bb22cc" } }), map({ { "id", "lighthouse" }, { "name", "Lighthouse" }, { "kofi", "bb22cc33dd" } }),
			map({ { "id", "kindred" }, { "name", "Kindred" }, { "kofi", "" }, { "earned", true } }) },
		{ map({ { "id", "harbour-light" }, { "name", "Lighthouse" }, { "look", "lighthouse" }, { "kofi", "cc33dd44ee" } }) },
		{ map({ { "kind", "plate" }, { "id", "ember" }, { "name", "Ember" }, { "look", "ember" } }),
			map({ { "kind", "plate" }, { "id", "lighthouse" }, { "name", "Lighthouse" }, { "look", "lighthouse" } }),
			// as the looks server lists them: a look's pack and entrance with their look's own item
			map({ { "kind", "emotes" }, { "id", "lighthouse" }, { "name", "Lighthouse" }, { "look", "lighthouse" }, { "kofi", "bb22cc33dd" } }),
			map({ { "kind", "entrance" }, { "id", "lighthouse" }, { "name", "Lighthouse" }, { "look", "lighthouse" }, { "kofi", "bb22cc33dd" } }),
			map({ { "kind", "emotes" }, { "id", "neon" }, { "name", "Neon Nights" }, { "kofi", "ee55ff66aa" } }),
			map({ { "kind", "entrance" }, { "id", "spotlight" }, { "name", "Spotlight" }, { "kofi", "ff66aa77bb" } }),
			map({ { "kind", "entrance" }, { "id", "pop-in" }, { "name", "Pop in" } }),
			map({ { "kind", "plate" }, { "id", "kindred" }, { "name", "Kindred" }, { "look", "kindred" }, { "earned", true } }) });
	QStringList own;
	for(const QVariant &i : pieced)
	{
		const QVariantMap m = i.toMap();
		if(QRegularExpression(QStringLiteral("^(set|plate|emotes|entrance):")).match(m.value("what").toString()).hasMatch())
			own << m.value("what").toString() + '|' + m.value("name").toString() + '|' + m.value("price").toString() + '|' + m.value("kofi").toString()
				+ '|' + m.value("option").toString();
	}
	CHECK(own == QStringList({ QStringLiteral("set:lighthouse|Lighthouse, the whole set|9 €|bb22cc33dd|Full set"),
		QStringLiteral("plate:ember|Ember nameplate|2 €|aa11bb22cc|Nameplate"), QStringLiteral("plate:lighthouse|Lighthouse nameplate|2 €|bb22cc33dd|Nameplate"),
		QStringLiteral("emotes:lighthouse|Lighthouse emotes|2 €|bb22cc33dd|Emote pack"), QStringLiteral("entrance:lighthouse|Lighthouse entrance|2 €|bb22cc33dd|Entrance"),
		QStringLiteral("emotes:neon|Neon Nights emotes|2 €|ee55ff66aa|"), QStringLiteral("entrance:spotlight|Spotlight entrance|2 €|ff66aa77bb|") }));
	// A look made for a skin that is not its own (a classic one out before it, a matching one) names it
	const QVariantList named = friendgift::Catalogue(
		{ map({ { "id", "glass-grape" }, { "name", "Glass Grape" }, { "kofi", "dd44ee55ff" }, { "skin", "glass-grape" } }) },
		{ map({ { "id", "glass-grape" }, { "name", "Glass Grape" }, { "family", "classic" }, { "kofi", "ee55ff66aa" } }) },
		{ map({ { "kind", "emotes" }, { "id", "glass-grape" }, { "name", "Glass Grape" }, { "look", "glass-grape" }, { "kofi", "dd44ee55ff" } }) });
	QStringList namedSkins;
	for(const QVariant &i : named)
	{
		const QVariantMap m = i.toMap();
		if(m.value("what").toString().startsWith(QLatin1String("set:")) || m.value("what").toString().startsWith(QLatin1String("lookskin:")))
			namedSkins << m.value("what").toString() + '|' + m.value("skin").toString();
	}
	CHECK(namedSkins == QStringList({ QStringLiteral("lookskin:glass-grape|glass-grape"), QStringLiteral("set:glass-grape|glass-grape") }));
	CHECK(friendgift::KofiUrl(QStringLiteral("year"), QString()) == QLatin1String("https://ko-fi.com/s/d164df39ab"));
	// Memberships for a time, from the server's list, as the page has them (test/web/shopmodel.test.mjs)
	auto length = [](int months, const QString &price) { return QVariantMap{{"months", months}, {"price", price}}; };
	const QVariantList tiers = friendgift::Catalogue({}, {}, {}, QVariantList{
		QVariantMap{{"tier", "supporter"}, {"kofi", "aaaaaa1111"}, {"lengths", QVariantList{length(1, "4 €"), length(3, "12 €"), length(12, "40 €")}}},
		QVariantMap{{"tier", "streamer"}, {"kofi", "aaaaaa2222"}, {"lengths", QVariantList{length(12, "90 €"), length(25, "1 €"), length(6, "")}}},
		QVariantMap{{"tier", "venue"}, {"kofi", ""}, {"lengths", QVariantList{length(1, "29 €")}}},
		QVariantMap{{"tier", "owner"}, {"kofi", "aaaaaa3333"}, {"lengths", QVariantList{length(1, "1 €")}}}});
	QStringList offered;
	for(const QVariant &v : tiers)
		offered << v.toMap().value("what").toString() + "|" + v.toMap().value("name").toString() + "|" + v.toMap().value("price").toString() + "|" + v.toMap().value("option").toString();
	CHECK(offered.mid(2) == QStringList({ "member:supporter-1|Supporter, 1 month|4 €|1 month", "member:supporter-3|Supporter, 3 months|12 €|3 months",
		"member:streamer-12|Streamer, 1 year|90 €|1 year" }));
	CHECK(friendgift::KofiUrl(QStringLiteral("member:streamer-12"), QStringLiteral("aaaaaa2222")) == QLatin1String("https://ko-fi.com/s/aaaaaa2222"));
	CHECK(friendgift::KofiUrl(QStringLiteral("skin:x"), QStringLiteral("javascript:alert(1)")) == friendgift::KofiShop);
	const QString text = friendgift::GiftText(friendgift::CleanGift(QJsonObject{ { QStringLiteral("v"), 1 }, { QStringLiteral("code"), QStringLiteral("ABCD-EFGH-JKLM-NPQR") },
		{ QStringLiteral("what"), QStringLiteral("skin:walnut") }, { QStringLiteral("name"), QStringLiteral("Walnut") }, { QStringLiteral("note"), QStringLiteral("For you, Ava") } }));
	CHECK(text == QStringLiteral("🎁 A gift for you: Walnut\nYour code: ABCD-EFGH-JKLM-NPQR\nRedeem it in ControlTogether: Settings › Controller skins › Bought on Ko-fi.\n\nFor you, Ava"));
#endif
}

/** x asks y, y says yes: friends on both sides. */
static void Befriend(FriendsClient &x, FriendsClient &y, const QString &link = QString())
{
	x.sendRequest(link.isEmpty() ? y.Link() : link, QString());
	Settle({ &x });
	Refresh({ &y });
	y.accept(x.Fingerprint());
	Settle({ &y });
	Refresh({ &x, &y });
	CHECK(!Entry(x.Friends(), QStringLiteral("fp"), y.Fingerprint()).isEmpty() && !Entry(y.Friends(), QStringLiteral("fp"), x.Fingerprint()).isEmpty());
}

/** The devices on a player's own card as this client last had it from the server, sorted. */
static QStringList DeviceIds(const FriendsClient &c)
{
	QStringList out;
	for(const QVariant &d : c.Devices())
		out.append(d.toMap().value(QStringLiteral("id")).toString());
	out.sort();
	return out;
}

/**
 * The friends server as one client reaches it, in the web server's folder: an op with a file
 * "<name>-<op>" there gets what is in it (its first line the status) in place of an answer; with
 * "lost" in front, the server does what it was asked, and only its answer does not come back.
 * What the client asks is counted, by op and by whose card.
 */
struct Unsteady
{
	QDir www;
	QString name, url;
	explicit Unsteady(const QString &server, const QString &folder, const QString &name = QStringLiteral("unsteady")) : www(folder), name(name),
		url(QString(server).replace(QStringLiteral("psrpt_friends.php"), name + QStringLiteral(".php")))
	{
		QFile f(www.filePath(name + QStringLiteral(".php")));
		CHECK(f.open(QIODevice::WriteOnly));
		f.write("<?php\n$f = substr(__FILE__, 0, -4) . '-' . preg_replace('/[^a-z_]/', '', (string) ($_POST['op'] ?? ''));\n"
			"file_put_contents(substr(__FILE__, 0, -4) . '.asked', ($_POST['op'] ?? '') . ' ' . ($_POST['fp'] ?? '') . \"\\n\", FILE_APPEND);\n"
			"if (is_file($f)) {\n\t[$status, $body] = explode(\"\\n\", (string) file_get_contents($f), 2);\n"
			"\tif (strpos($status, 'lost') === 0) {\n\t\tob_start(static function () use ($status, $body) {\n"
			"\t\t\theader_remove('Content-Length');\n\t\t\thttp_response_code((int) substr($status, 5));\n\t\t\treturn $body;\n\t\t});\n"
			"\t} else {\n\t\thttp_response_code((int) $status);\n\t\techo $body;\n\t\texit;\n\t}\n}\nrequire __DIR__ . '/psrpt_friends.php';\n");
	}
	void Instead(const QString &op, const QByteArray &answer)
	{
		const QString path = www.filePath(name + QLatin1Char('-') + op);
		QFile::remove(path);
		if(answer.isEmpty())
			return;
		QFile f(path);
		CHECK(f.open(QIODevice::WriteOnly) && f.write(answer) == answer.size());
	}
	/** How often the client asked for `op` (and `fp`) since the last Forget. */
	int Asked(const QString &op, const QString &fp = QString()) const
	{
		QFile f(www.filePath(name + QStringLiteral(".asked")));
		if(!f.open(QIODevice::ReadOnly))
			return 0;
		const QStringList lines = QString::fromLatin1(f.readAll()).split(QLatin1Char('\n'));
		return static_cast<int>(std::count_if(lines.begin(), lines.end(), [&](const QString &line) {
			return line.section(QLatin1Char(' '), 0, 0) == op && (fp.isEmpty() || line.section(QLatin1Char(' '), 1) == fp);
		}));
	}
	void Forget() { QFile::remove(www.filePath(name + QStringLiteral(".asked"))); }
};

// The card is put only when the server said what is on it: no answer never takes the other own
// devices off, and what was not put is put at a later poll
static void CardWithoutAnswer(const QString &server, const QString &www, const QTemporaryDir &dir)
{
	Unsteady unsteady(server, www);
	const QString get = QStringLiteral("card_get"), put = QStringLiteral("card_put");
	const QByteArray overloaded("503\nService Unavailable");
	FriendsClient a, a2, b;
	a.SetStorage(dir.filePath(QStringLiteral("steady-a")), QString());
	a.SetServer(unsteady.url);
	a.SetProfile(QStringLiteral("Alice"), QByteArray());
	b.SetStorage(dir.filePath(QStringLiteral("steady-b")), QString());
	b.SetServer(server);
	b.SetProfile(QStringLiteral("Bob"), QByteArray());
	b.enable();
	Settle({ &b });
	// Not even the first card without an answer; the next poll puts it
	unsteady.Instead(get, overloaded);
	a.enable();
	Settle({ &a });
	// Bob asks the same server by its own address
	const QString link = a.Link().section(QLatin1Char('?'), 0, 0) + QStringLiteral("?at=") + QString::fromLatin1(QUrl::toPercentEncoding(server));
	CHECK(LookUp(b, link).error == QLatin1String("Nobody uses this link any more."));
	unsteady.Instead(get, QByteArray());
	Refresh({ &a });
	CHECK(LookUp(b, link).name == QLatin1String("Alice"));
	Befriend(b, a, link);
	const QString fa = a.Fingerprint(), fb = b.Fingerprint();

	const QString backup = dir.filePath(QStringLiteral("steady.psrpt-backup"));
	CHECK(a.saveBackup(backup, QStringLiteral("correct horse battery")));
	a2.SetStorage(dir.filePath(QStringLiteral("steady-a2")), QString());
	a2.SetServer(server);
	a2.SetProfile(QStringLiteral("Alice"), QByteArray());
	CHECK(a2.restoreBackup(backup, QStringLiteral("correct horse battery")));
	Settle({ &a2 });
	Refresh({ &a, &b });
	const QStringList both = DeviceIds(a);
	CHECK(both.size() == 2);
	// The first device is the last to put the card, so nothing but the answer stands in its way
	a.SetProfile(QStringLiteral("Alice A"), QByteArray());
	Settle({ &a });
	const QList<QByteArray> answers{ overloaded, QByteArray("200\n<html>Sign in to this network</html>"),
		QByteArray("503\n{\"ok\":false,\"error\":\"cannot_write\"}"), QByteArray("200\n{\"ok\":true,\"poll\":30000}") };
	for(int i = 0; i < answers.size(); i++)
	{
		// A message waits for the second device, whose inbox the server empties when it leaves the card
		const QString text = QStringLiteral("for both of you, %1").arg(i), name = QStringLiteral("Alice %1").arg(i);
		b.send(fa, text);
		Settle({ &b });
		unsteady.Instead(get, answers[i]);
		a.SetProfile(name, QByteArray());
		Settle({ &a });
		CHECK(LookUp(b, link).name != name);
		unsteady.Instead(get, QByteArray());
		Refresh({ &a2 });
		CHECK(Texts(a2, fb, false).contains(text));
		Refresh({ &a });
		CHECK(LookUp(b, link).name == name);
		CHECK(DeviceIds(a) == both);
	}
	// A card the server did not take is put again too
	unsteady.Instead(put, overloaded);
	a.SetProfile(QStringLiteral("Alice again"), QByteArray());
	Settle({ &a });
	unsteady.Instead(put, QByteArray());
	CHECK(LookUp(b, link).name != QLatin1String("Alice again"));
	Refresh({ &a });
	CHECK(LookUp(b, link).name == QLatin1String("Alice again"));
	CHECK(DeviceIds(a) == both);

	// A device taken off while the server does not answer: later, and not forgotten
	QString second;
	for(const QVariant &d : a.Devices())
	{
		if(!d.toMap().value(QStringLiteral("me")).toBool())
			second = d.toMap().value(QStringLiteral("id")).toString();
	}
	unsteady.Instead(get, overloaded);
	a.removeDevice(second);
	Settle({ &a });
	CHECK(DeviceIds(a) == both);
	b.send(fa, QStringLiteral("still for both"));
	Settle({ &b });
	Refresh({ &a2 });
	CHECK(Texts(a2, fb, false).contains(QStringLiteral("still for both")));
	unsteady.Instead(get, QByteArray());
	Refresh({ &a });
	CHECK(DeviceIds(a).size() == 1 && !DeviceIds(a).contains(second));

	// Switched off while the server does not answer: what is here goes all the same
	unsteady.Instead(get, overloaded);
	a.disable();
	Settle({ &a });
	CHECK(!QFile::exists(dir.filePath(QStringLiteral("steady-a/friends.dat"))));
	unsteady.Instead(get, QByteArray());
}

static bool WaitFor(const std::function<bool()> &done, int ms = 20000)
{
	QElapsedTimer t;
	t.start();
	while(!done() && t.elapsed() < ms)
		Spin(100);
	return done();
}

/** `n` becomes one more device of c's identity, linked from c (the six digits confirmed). */
static void LinkDevice(FriendsClient &c, FriendsClient &n)
{
	c.startLinking();
	Settle({ &c });
	n.joinLink(c.LinkText());
	CHECK(WaitFor([&]() { return c.LinkState() == QLatin1String("code") && n.LinkState() == QLatin1String("code"); }));
	c.confirmLinking();
	CHECK(WaitFor([&]() { return n.LinkState() == QLatin1String("done") && c.LinkState() == QLatin1String("done"); }));
	c.cancelLinking();
	n.cancelLinking();
	Settle({ &c, &n });
}

/** What a client keeps in its folder, changed by the test with the key that is beside it; new_key (hex) seals it anew. */
static void ChangeState(const QString &folder, const std::function<void(QJsonObject &)> &change, const QByteArray &new_key = QByteArray())
{
	namespace fc = coplay::friends;
	const QByteArray head("PSRPT-FRIENDS 1\n");
	const auto url64 = QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals;
	QFile key_file(QDir(folder).filePath(QStringLiteral("friends.key"))), file(QDir(folder).filePath(QStringLiteral("friends.dat")));
	CHECK(key_file.open(QIODevice::ReadOnly) && file.open(QIODevice::ReadWrite));
	const QByteArray key = QByteArray::fromHex(key_file.readAll().trimmed()), sealed = QByteArray::fromBase64(file.readAll().mid(head.size()).trimmed(), url64);
	const auto *k = reinterpret_cast<const uint8_t *>(key.constData()), *s = reinterpret_cast<const uint8_t *>(sealed.constData());
	const fc::Bytes label = fc::Label("psrpt friends store");
	fc::Bytes plain, again;
	CHECK(key.size() == 32 && sealed.size() > 12 && fc::Open(k, s, label, fc::Bytes(s + 12, s + sealed.size()), plain));
	QJsonObject state = QJsonDocument::fromJson(QByteArray(reinterpret_cast<const char *>(plain.data()), static_cast<int>(plain.size()))).object();
	change(state);
	const QByteArray json = QJsonDocument(state).toJson(QJsonDocument::Compact), anew = QByteArray::fromHex(new_key);
	CHECK(fc::Seal(anew.isEmpty() ? k : reinterpret_cast<const uint8_t *>(anew.constData()), s, label, fc::Bytes(json.begin(), json.end()), again));
	file.resize(0);
	file.seek(0);
	file.write(head + (sealed.left(12) + QByteArray(reinterpret_cast<const char *>(again.data()), static_cast<int>(again.size()))).toBase64(url64));
}

// The key of the friends' file is in the password store: one that gives none for a moment (it is
// locked) costs nothing, whenever that happens
static void KeyOutOfReach(const QString &server, const QTemporaryDir &dir)
{
	const QString name = QStringLiteral("friends-client-test"), folder = dir.filePath(QStringLiteral("locked"));
	auto path = [&folder](const char *file) { return QDir(folder).filePath(QLatin1String(file)); };
	auto read = [&path]() {
		QFile f(path("friends.dat"));
		return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
	};
	auto aside = [&folder]() { return QDir(folder).entryList({ QStringLiteral("friends-*.unreadable") }, QDir::Files); };
	// The app started: what it reads, then what `then` does with it. The store keeps what it has, the app forgets
	auto start = [&](const std::function<void(FriendsClient &)> &then) {
		keystore::memory.clear();
		FriendsClient c;
		c.SetStorage(folder, name);
		c.SetServer(server);
		then(c);
		Settle({ &c });
	};
	auto locked = [](bool on) { keystore::gives = keystore::takes = !on; };
	QString first;
	start([&](FriendsClient &c) {
		c.enable();
		first = c.Fingerprint();
	});
	const QString key = keystore::store.value(name);
	CHECK(!first.isEmpty() && key.size() == 64 && !QFile::exists(path("friends.key")));

	// Locked while the app runs: what is saved then is read at the next start, with the same key
	start([&](FriendsClient &c) {
		CHECK(c.Enabled() && c.Fingerprint() == first);
		const QByteArray before = read();
		const int asked = keystore::asked;
		locked(true);
		c.SetMyState(QStringLiteral("busy"));
		Settle({ &c });
		CHECK(read() != before && !QFile::exists(path("friends.key")));
		CHECK(keystore::asked == asked);
		locked(false);
	});
	CHECK(keystore::store.value(name) == key);
	start([&](FriendsClient &c) { CHECK(c.Enabled() && c.Fingerprint() == first && c.MyState() == QLatin1String("busy")); });

	// Locked as it starts: nothing is written, and Switch on friends brings them back once it is open
	const QByteArray kept = read();
	locked(true);
	start([&](FriendsClient &c) {
		CHECK(!c.Enabled() && !c.Problem().isEmpty());
		c.SetMyState(QStringLiteral("away"));
		CHECK(read() == kept && !QFile::exists(path("friends.key")));
		locked(false);
		c.enable();
		CHECK(c.Enabled() && c.Fingerprint() == first && c.Problem().isEmpty() && aside().isEmpty());
	});

	// A file that is there with another key, next to it, while the store has its own (as an older version left it):
	// it is read, and the store's key is good for it from its next save on
	const QByteArray other(64, 'c');
	auto older = [&](const QByteArray &from, const QByteArray &to) {
		QFile key_file(path("friends.key"));
		CHECK(key_file.open(QIODevice::WriteOnly | QIODevice::Truncate) && key_file.write(from) == from.size());
		key_file.close();
		ChangeState(folder, [](QJsonObject &) {}, to);
		CHECK(key_file.open(QIODevice::WriteOnly | QIODevice::Truncate) && key_file.write(to) == to.size());
	};
	older(key.toLatin1(), other);
	start([&](FriendsClient &c) {
		CHECK(c.Enabled() && c.Fingerprint() == first && c.MyState() == QLatin1String("busy"));
		c.SetMyState(QStringLiteral("online"));
	});
	CHECK(keystore::store.value(name) == key);
	CHECK(QFile::remove(path("friends.key")));
	start([&](FriendsClient &c) { CHECK(c.Enabled() && c.Fingerprint() == first && c.MyState() == QLatin1String("online")); });

	// Switched on anew while the store gives no key, though it would take one: the old file is put aside, and
	// what opens it stays in the store
	keystore::gives = false;
	QString second;
	start([&](FriendsClient &c) {
		CHECK(!c.Enabled());
		c.enable();
		second = c.Fingerprint();
		CHECK(c.Enabled() && second != first);
	});
	CHECK(keystore::store.value(name) == key && keystore::store.size() == 1 && aside().size() == 1);
	start([&](FriendsClient &c) { CHECK(c.Enabled() && c.Fingerprint() == second); });
	keystore::gives = true;
	start([&](FriendsClient &c) { CHECK(c.Enabled() && c.Fingerprint() == second); });
	CHECK(QFile::remove(path("friends.dat")) && QFile::rename(QDir(folder).filePath(aside().value(0)), path("friends.dat")));
	start([&](FriendsClient &c) {
		CHECK(c.Enabled() && c.Fingerprint() == first);
		// Switched off: the key goes with the friends
		c.disable();
	});
	CHECK(keystore::store.isEmpty() && !QFile::exists(path("friends.dat")) && !QFile::exists(path("friends.key")));

	// No password store at all: the key is next to the file
	locked(true);
	start([&](FriendsClient &c) {
		c.enable();
		first = c.Fingerprint();
	});
	CHECK(QFile::exists(path("friends.key")));
	start([&](FriendsClient &c) { CHECK(c.Enabled() && c.Fingerprint() == first); });
	locked(false);
}

/** What was written in a chat, sorted (messages of the same moment have no order). */
static QStringList Written(const FriendsClient &c, const QString &chat)
{
	QStringList out = Texts(c, chat, false) + Texts(c, chat, true);
	for(const QVariant &v : c.messages(chat))
	{
		if(v.toMap().value(QStringLiteral("system")).toBool())
			out.removeOne(v.toMap().value(QStringLiteral("text")).toString());
	}
	out.sort();
	return out;
}

/** A player's app, with a folder of its own. */
struct Player
{
	QString name, folder;
	FriendsClient client;
	Player(const QString &name, const QString &folder, const QString &url) : name(name), folder(folder)
	{
		client.SetStorage(folder, QString());
		client.SetServer(url);
		client.SetProfile(name, QByteArray());
	}
};

// A group and the devices that come later: linked, from a backup, taken off again. Alice made the
// group; Bob and Carol are friends of hers, not of each other
static void LateDevices(const QString &server, const QString &www, const QTemporaryDir &dir)
{
	// What Bob puts into the group's box can be lost on its way
	Unsteady unsteady(server, www);
	auto folder = [&dir](const char *name) { return dir.filePath(QStringLiteral("late-") + QLatin1String(name)); };
	Player alice(QStringLiteral("Alice"), folder("a"), server), carol(QStringLiteral("Carol"), folder("c"), server);
	auto bob = std::make_unique<Player>(QStringLiteral("Bob"), folder("b"), server);
	FriendsClient &a = alice.client, &c = carol.client;
	for(FriendsClient *x : { &a, &bob->client, &c })
		x->enable();
	Settle({ &a, &bob->client, &c });
	Befriend(a, bob->client);
	Befriend(c, a);
	const QString gid = a.createGroup(QStringLiteral("Friday racing"), { bob->client.Fingerprint(), c.Fingerprint() });
	Settle({ &a });
	for(int round = 0; round < 3; round++)
		Refresh({ &bob->client, &c, &a });
	// Everybody writes once, then everybody looks; what was written
	auto everybody = [&](const QString &what, std::initializer_list<FriendsClient *> readers) {
		QStringList said;
		for(Player *x : { &alice, bob.get(), &carol })
		{
			said.append(QStringLiteral("%1 from %2").arg(what, x->name));
			x->client.send(gid, said.last());
			Settle({ &x->client });
		}
		Refresh(readers);
		return said;
	};
	auto all = [](QStringList list, const QStringList &more) {
		list += more;
		list.sort();
		return list;
	};
	const QStringList before = everybody(QStringLiteral("before"), { &a, &bob->client, &c });
	for(FriendsClient *x : { &a, &bob->client, &c })
		CHECK(Written(*x, gid) == before);
	const QString backup = dir.filePath(QStringLiteral("late.psrpt-backup"));
	CHECK(a.saveBackup(backup, QStringLiteral("correct horse battery")));

	// Linked: it reads on where the other one is, also what is written before anybody's app has heard of it
	Player laptop(QStringLiteral("Alice"), folder("a2"), server);
	FriendsClient &a2 = laptop.client;
	LinkDevice(a, a2);
	const QStringList first = everybody(QStringLiteral("at once"), { &a2 });
	CHECK(Written(a2, gid) == all(before, first));
	CHECK(Texts(a2, gid, true).contains(QStringLiteral("at once from Alice")));
	a2.send(gid, QStringLiteral("from the new device"));
	Settle({ &a2 });
	for(int round = 0; round < 2; round++)
		Refresh({ &a, &bob->client, &c, &a2 });
	const QStringList second = everybody(QStringLiteral("later"), { &a, &bob->client, &c, &a2 }) << QStringLiteral("from the new device");
	QStringList everything = all(all(before, first), second);
	for(FriendsClient *x : { &a, &a2, &bob->client, &c })
		CHECK(Written(*x, gid) == everything);

	// From the backup: everybody's keys for what is written from then on, none for what came before
	Player tablet(QStringLiteral("Alice"), folder("a3"), server);
	FriendsClient &a3 = tablet.client;
	CHECK(a3.restoreBackup(backup, QStringLiteral("correct horse battery")));
	Settle({ &a3 });
	for(int round = 0; round < 3; round++)
		Refresh({ &a, &a2, &bob->client, &c, &a3 });
	CHECK(Written(a3, gid) == before);
	const QStringList third = everybody(QStringLiteral("now"), { &a, &a2, &bob->client, &c, &a3 });
	everything = all(everything, third);
	CHECK(Written(a3, gid) == all(before, third));
	for(FriendsClient *x : { &a, &a2, &bob->client, &c })
		CHECK(Written(*x, gid) == everything);

	// Taken off the card: the others make new keys, and it reads nothing more
	QString gone;
	for(const QVariant &d : a3.Devices())
	{
		if(d.toMap().value(QStringLiteral("me")).toBool())
			gone = d.toMap().value(QStringLiteral("id")).toString();
	}
	a.removeDevice(gone);
	Settle({ &a });
	Refresh({ &a, &a2, &bob->client, &c });
	const QStringList fourth = everybody(QStringLiteral("without it"), { &a, &a2, &bob->client, &c });
	everything = all(everything, fourth);
	for(FriendsClient *x : { &a, &a2, &bob->client, &c })
		CHECK(Written(*x, gid) == everything);
	for(int round = 0; round < 2; round++)
		Refresh({ &a3, &a, &a2, &bob->client, &c });
	CHECK(Written(a3, gid) == all(before, third));

	// Bob's app with what it kept before it noted who has his key: a new key with his next message
	const QString bobs = bob->folder;
	auto bob_again = [&](const QString &url, const std::function<void(QJsonObject &)> &change) {
		bob.reset();
		ChangeState(bobs, change);
		bob = std::make_unique<Player>(QStringLiteral("Bob"), bobs, url);
		Settle({ &bob->client });
	};
	auto mine = [&gid](QJsonObject &state, const std::function<void(QJsonObject &)> &change) {
		QJsonObject groups = state.value(QStringLiteral("groups")).toObject(), g = groups.value(gid).toObject(), m = g.value(QStringLiteral("mine")).toObject();
		change(m);
		g[QStringLiteral("mine")] = m;
		groups[gid] = g;
		state[QStringLiteral("groups")] = groups;
	};
	double chain = 0;
	bob_again(server, [&](QJsonObject &state) {
		mine(state, [&](QJsonObject &m) {
			CHECK(m.contains(QStringLiteral("has")));
			chain = m.value(QStringLiteral("chain")).toDouble();
			m.remove(QStringLiteral("has"));
		});
	});
	bob->client.send(gid, QStringLiteral("a new key"));
	Settle({ &bob->client });
	Refresh({ &a, &a2, &c });
	for(FriendsClient *x : { &a, &a2, &c })
		CHECK(Written(*x, gid).contains(QStringLiteral("a new key")));

	// A key that is lost on its way (as from an app that does not know of later devices): once a message has
	// waited a while for it, it is asked for, and the next message is read
	bob_again(unsteady.url, [&](QJsonObject &state) {
		mine(state, [&](QJsonObject &m) {
			CHECK(m.value(QStringLiteral("chain")).toDouble() == chain + 1);
			m[QStringLiteral("made")] = m.value(QStringLiteral("made")).toDouble() - 8.0 * 24 * 3600 * 1000;
		});
	});
	unsteady.Instead(QStringLiteral("group_put"), QByteArray("200\n{\"ok\":true,\"poll\":30000,\"id\":1}"));
	bob->client.send(gid, QStringLiteral("lost with the key"));
	Settle({ &bob->client });
	unsteady.Instead(QStringLiteral("group_put"), QByteArray());
	bob->client.send(gid, QStringLiteral("nobody has the key"));
	Settle({ &bob->client });
	Refresh({ &a, &a2, &c });
	for(FriendsClient *x : { &a, &a2, &c })
		CHECK(!Written(*x, gid).contains(QStringLiteral("nobody has the key")));
	{
		// Carol's waited an hour
		const QString carols = folder("c-hour");
		CHECK(QDir().mkpath(carols));
		for(const char *file : { "friends.dat", "friends.key" })
			CHECK(QFile::copy(QDir(carol.folder).filePath(QLatin1String(file)), QDir(carols).filePath(QLatin1String(file))));
		ChangeState(carols, [&](QJsonObject &state) {
			QJsonObject groups = state.value(QStringLiteral("groups")).toObject(), g = groups.value(gid).toObject();
			QJsonArray waiting;
			for(const QJsonValue &v : g.value(QStringLiteral("waiting")).toArray())
			{
				QJsonObject w = v.toObject();
				w[QStringLiteral("since")] = w.value(QStringLiteral("since")).toDouble() - 3600000;
				waiting.append(w);
			}
			CHECK(waiting.size() == 1);
			g[QStringLiteral("waiting")] = waiting;
			groups[gid] = g;
			state[QStringLiteral("groups")] = groups;
		});
		Player later(QStringLiteral("Carol"), carols, server);
		Settle({ &later.client });
		Refresh({ &later.client, &bob->client, &later.client });
		bob->client.send(gid, QStringLiteral("asked for"));
		Settle({ &bob->client });
		Refresh({ &later.client });
		CHECK(Written(later.client, gid).contains(QStringLiteral("asked for")) && !Written(later.client, gid).contains(QStringLiteral("nobody has the key")));
	}

	// Of Alice's devices the one with the lowest id takes a member out who leaves. It is switched off: the
	// other one does it, although nothing told it of that
	auto id = [](const FriendsClient &x) {
		for(const QVariant &d : x.Devices())
		{
			if(d.toMap().value(QStringLiteral("me")).toBool())
				return d.toMap().value(QStringLiteral("id")).toString();
		}
		return QString();
	};
	FriendsClient &acts = id(a) < id(a2) ? a : a2, &other = &acts == &a ? a2 : a;
	Refresh({ &acts, &other });
	acts.disable();
	Settle({ &acts });
	bob->client.leaveGroup(gid);
	Settle({ &bob->client });
	Refresh({ &other });
	CHECK(other.group(gid).value(QStringLiteral("members")).toList().size() == 2);
}

/** A client's own device, as its card names it. */
static QString OwnDevice(const FriendsClient &c)
{
	for(const QVariant &d : c.Devices())
	{
		if(d.toMap().value(QStringLiteral("me")).toBool())
			return d.toMap().value(QStringLiteral("id")).toString();
	}
	return QString();
}

// A device taken off the card reads nothing more of a group, whoever was away and whatever got
// lost; what else is told once the server answered that it has the card; and a sender key that comes twice
static void TakenOff(const QString &server, const QString &www, const QTemporaryDir &dir)
{
	// The server as Alice's devices and as Bob's reach it
	Unsteady alices(server, www, QStringLiteral("alices")), bobs(server, www, QStringLiteral("bobs"));
	const QByteArray overloaded("503\nService Unavailable"), lost("lost 502\nBad Gateway"), works;
	const QString put = QStringLiteral("group_put"), card_put = QStringLiteral("card_put"), card_get = QStringLiteral("card_get");
	auto folder = [&dir](const QString &name) { return dir.filePath(QStringLiteral("off-") + name); };
	auto alice = std::make_unique<Player>(QStringLiteral("Alice"), folder(QStringLiteral("a")), alices.url);
	auto bob = std::make_unique<Player>(QStringLiteral("Bob"), folder(QStringLiteral("b")), bobs.url);
	Player carol(QStringLiteral("Carol"), folder(QStringLiteral("c")), server);
	auto a = [&]() { return &alice->client; };
	auto b = [&]() { return &bob->client; };
	FriendsClient *c = &carol.client;
	auto again = [](std::unique_ptr<Player> &player, const std::function<void(QJsonObject &)> &look = [](QJsonObject &) {}) {
		const QString name = player->name, folder = player->folder, url = player->client.ServerAddress();
		player.reset();
		ChangeState(folder, look);
		player = std::make_unique<Player>(name, folder, url);
		Settle({ &player->client });
	};
	for(FriendsClient *x : { a(), b(), c })
		x->enable();
	Settle({ a(), b(), c });
	// Each asks the server by its own address
	auto at = [&](const QString &url) { return a()->Link().section(QLatin1Char('?'), 0, 0) + QStringLiteral("?at=") + QString::fromLatin1(QUrl::toPercentEncoding(url)); };
	Befriend(*b(), *a(), at(bobs.url));
	Befriend(*c, *a(), at(server));

	// Another controller or nameplate is told once it is on the card, whenever that is
	const QString fa = a()->Fingerprint();
	auto seen = [&](const char *what) { return Entry(b()->Friends(), QStringLiteral("fp"), fa).value(QLatin1String(what)); };
	const QMap<QString, QStringList> looks{ { QString(), { QStringLiteral("galaxy"), QStringLiteral("night-drive") } },
		{ card_get, { QStringLiteral("sakura"), QStringLiteral("ember") } }, { card_put, { QStringLiteral("aurora"), QStringLiteral("tide") } } };
	for(auto it = looks.constBegin(); it != looks.constEnd(); ++it)
	{
		for(const bool plate : { true, false })
		{
			if(!it.key().isEmpty())
				alices.Instead(it.key(), overloaded);
			if(plate)
				a()->SetPlate(it.value().first());
			else
				a()->SetPad({ { QStringLiteral("kind"), QStringLiteral("skin") }, { QStringLiteral("id"), it.value().last() }, { QStringLiteral("shape"), QStringLiteral("ds") } });
			Settle({ a() });
			if(!it.key().isEmpty())
				alices.Instead(it.key(), works);
			// Bob looks before the card is up, too: whatever he was told by then
			Refresh({ b(), a(), b() });
			CHECK(plate ? seen("plate").toString() == it.value().first() : seen("pad").toMap().value(QStringLiteral("id")).toString() == it.value().last());
		}
	}

	const QString gid = a()->createGroup(QStringLiteral("Friday racing"), { b()->Fingerprint(), c->Fingerprint() });
	Settle({ a() });
	for(int round = 0; round < 3; round++)
		Refresh({ b(), c, a() });

	// One more device of Alice's, linked or from a backup
	int devices = 0;
	auto one_more = [&](bool link) {
		const QString place = folder(QStringLiteral("late%1").arg(++devices)), backup = place + QStringLiteral(".psrpt-backup");
		auto n = std::make_unique<Player>(QStringLiteral("Alice"), place, alices.url);
		if(link)
			LinkDevice(*a(), n->client);
		else
			CHECK(a()->saveBackup(backup, QStringLiteral("correct horse battery")) && n->client.restoreBackup(backup, QStringLiteral("correct horse battery")));
		Settle({ a(), &n->client });
		return n;
	};
	auto say = [&](FriendsClient *x, const QString &text) {
		x->send(gid, text);
		Settle({ x });
		return text;
	};
	// Everybody has looked and writes again: all of them read it, the device taken off none of it
	auto reads_nothing = [&](const std::unique_ptr<Player> &gone, const QString &what) {
		for(int round = 0; round < 2; round++)
			Refresh({ a(), b(), c });
		const QStringList had = Written(gone->client, gid);
		QStringList said;
		for(int round = 0; round < 2; round++)
		{
			for(FriendsClient *x : { b(), c, a() })
				said << say(x, QStringLiteral("%1, %2").arg(what).arg(said.size()));
			Refresh({ a(), b(), c });
		}
		for(FriendsClient *x : { a(), b(), c })
		{
			const QStringList read = Written(*x, gid);
			CHECK(std::all_of(said.constBegin(), said.constEnd(), [&](const QString &text) { return read.contains(text); }));
		}
		for(int round = 0; round < 2; round++)
			Refresh({ &gone->client });
		CHECK(Written(gone->client, gid) == had);
	};
	auto take_off = [&](const std::unique_ptr<Player> &gone) {
		a()->removeDevice(OwnDevice(gone->client));
		Settle({ a() });
	};

	// Linked, and taken off before anybody's app has looked: nobody noted that it has their keys
	auto gone = one_more(true);
	take_off(gone);
	reads_nothing(gone, QStringLiteral("at once"));

	// Bob's app was closed from before it came until after it went
	for(const bool link : { true, false })
	{
		gone = one_more(link);
		for(int round = 0; round < 2; round++)
			Refresh({ a(), c, &gone->client });
		take_off(gone);
		Refresh({ a(), c });
		reads_nothing(gone, QStringLiteral("while Bob was away, %1").arg(link));
	}

	// Bob gave it his key, but the answer to that did not come back: he did not note it. Nor did the
	// server's answer to Alice that it has the card without it
	gone = one_more(false);
	bobs.Instead(put, lost);
	Refresh({ b() });
	bobs.Instead(put, works);
	for(int round = 0; round < 2; round++)
		Refresh({ &gone->client, a(), c });
	alices.Instead(card_put, lost);
	take_off(gone);
	alices.Instead(card_put, works);
	reads_nothing(gone, QStringLiteral("without an answer"));

	// Nothing of what tells the group goes out, and Alice's app is closed; it is told once it is open again
	gone = one_more(true);
	for(int round = 0; round < 2; round++)
		Refresh({ a(), b(), c, &gone->client });
	alices.Instead(put, overloaded);
	take_off(gone);
	again(alice);
	Refresh({ a() });
	alices.Instead(put, works);
	reads_nothing(gone, QStringLiteral("told later"));

	// Bob hears of it and cannot fetch the card then
	gone = one_more(true);
	for(int round = 0; round < 2; round++)
		Refresh({ a(), b(), c, &gone->client });
	take_off(gone);
	bobs.Instead(card_get, overloaded);
	Refresh({ b() });
	again(bob);
	Refresh({ b() });
	bobs.Instead(card_get, works);
	reads_nothing(gone, QStringLiteral("no card for Bob"));

	// The server does not take the card for a while: what Alice's device writes leaves it out from the first
	gone = one_more(true);
	for(int round = 0; round < 2; round++)
		Refresh({ a(), b(), c, &gone->client });
	alices.Instead(card_put, overloaded);
	take_off(gone);
	const QString early = say(a(), QStringLiteral("before the card is up"));
	alices.Instead(card_put, works);
	Refresh({ &gone->client });
	CHECK(!Written(gone->client, gid).contains(early));
	reads_nothing(gone, QStringLiteral("card later"));
	CHECK(Written(*b(), gid).contains(early) && Written(*c, gid).contains(early));

	// Once everybody has heard of it nothing goes out about it any more
	auto chain = [&](std::unique_ptr<Player> &player) {
		double out = 0;
		again(player, [&](QJsonObject &state) {
			CHECK(!state.value(QStringLiteral("device")).toObject().contains(QStringLiteral("tell")));
			out = state.value(QStringLiteral("groups")).toObject().value(gid).toObject().value(QStringLiteral("mine")).toObject().value(QStringLiteral("chain")).toDouble();
		});
		return out;
	};
	const double alices_chain = chain(alice), bobs_chain = chain(bob);
	for(FriendsClient *x : { a(), b(), c })
		say(x, QStringLiteral("quiet"));
	Refresh({ a(), b(), c });
	CHECK(chain(alice) == alices_chain && chain(bob) == bobs_chain);

	// Its player's app does not say that it went (it switched friends off itself): seen by the card, which
	// is looked at again with the first message after a while
	gone = one_more(true);
	for(int round = 0; round < 2; round++)
		Refresh({ a(), b(), c, &gone->client });
	const double before = chain(bob);
	gone->client.disable();
	Settle({ &gone->client });
	again(bob);
	say(b(), QStringLiteral("a first message"));
	say(b(), QStringLiteral("a second one"));
	CHECK(chain(bob) == before + 1);

	// A device from a backup is told of again until the server answered that it has the card with it
	b()->send(fa, QStringLiteral("before it"));
	Settle({ b() });
	alices.Instead(card_put, lost);
	gone = one_more(false);
	alices.Instead(card_put, works);
	Refresh({ &gone->client, b(), &gone->client });
	b()->send(fa, QStringLiteral("to both of you"));
	Settle({ b() });
	Refresh({ a(), &gone->client });
	for(FriendsClient *x : { a(), &gone->client })
		CHECK(Texts(*x, b()->Fingerprint(), false).contains(QStringLiteral("to both of you")));

	// The same sender key once more counts where it reaches further back: what Alice's other device hands on is
	// there before Bob's own, by which it reads what he wrote in between
	Unsteady tablets(server, www, QStringLiteral("tablets"));
	Player tablet(QStringLiteral("Alice"), folder(QStringLiteral("tablet")), tablets.url);
	const QString backup = folder(QStringLiteral("tablet.psrpt-backup"));
	CHECK(a()->saveBackup(backup, QStringLiteral("correct horse battery")) && tablet.client.restoreBackup(backup, QStringLiteral("correct horse battery")));
	Settle({ &tablet.client });
	Refresh({ b() });
	QStringList said;
	for(const char *text : { "one", "two", "three" })
		said << say(b(), QLatin1String(text));
	Refresh({ a() });
	said << say(b(), QStringLiteral("four"));
	tablets.Instead(QStringLiteral("group_get"), overloaded);
	Refresh({ &tablet.client });
	tablets.Instead(QStringLiteral("group_get"), works);
	Refresh({ &tablet.client });
	const QStringList read = Written(tablet.client, gid);
	CHECK(std::all_of(said.constBegin(), said.constEnd(), [&](const QString &text) { return read.contains(text); }));
}

// Whatever members and the server say, no request goes on without an end or a pause
static void Paced(const QString &server, const QString &www, const QTemporaryDir &dir)
{
	Unsteady bobs(server, www, QStringLiteral("paced-b")), carols(server, www, QStringLiteral("paced-c"));
	const QString card_get = QStringLiteral("card_get"), group_get = QStringLiteral("group_get"), inbox_get = QStringLiteral("inbox_get");
	auto folder = [&dir](const char *name) { return dir.filePath(QStringLiteral("paced-") + QLatin1String(name)); };
	Player alice(QStringLiteral("Alice"), folder("a"), server);
	auto bob = std::make_unique<Player>(QStringLiteral("Bob"), folder("b"), bobs.url), carol = std::make_unique<Player>(QStringLiteral("Carol"), folder("c"), carols.url);
	FriendsClient &a = alice.client;
	for(FriendsClient *x : { &a, &bob->client, &carol->client })
		x->enable();
	Settle({ &a, &bob->client, &carol->client });
	// Each asks the server by its own address
	auto at = [&](const QString &url) { return a.Link().section(QLatin1Char('?'), 0, 0) + QStringLiteral("?at=") + QString::fromLatin1(QUrl::toPercentEncoding(url)); };
	Befriend(bob->client, a, at(bobs.url));
	Befriend(carol->client, a, at(carols.url));
	const QString fa = a.Fingerprint(), fb = bob->client.Fingerprint(), fc = carol->client.Fingerprint();
	const QString gid = a.createGroup(QStringLiteral("Friday racing"), { fb, fc });
	Settle({ &a });
	for(int round = 0; round < 3; round++)
		Refresh({ &bob->client, &carol->client, &a });
	auto again = [&](std::unique_ptr<Player> &player, const std::function<void(QJsonObject &state, QJsonObject &group)> &change) {
		const QString name = player->name, folder = player->folder, url = player->client.ServerAddress();
		player.reset();
		ChangeState(folder, [&](QJsonObject &state) {
			QJsonObject groups = state.value(QStringLiteral("groups")).toObject(), g = groups.value(gid).toObject();
			change(state, g);
			groups[gid] = g;
			state[QStringLiteral("groups")] = groups;
		});
		player = std::make_unique<Player>(name, folder, url);
	};
	auto mine = [](QJsonObject &group, const QString &key, const QJsonValue &value) {
		QJsonObject m = group.value(QStringLiteral("mine")).toObject();
		m[key] = value;
		group[QStringLiteral("mine")] = m;
	};
	const double now = static_cast<double>(QDateTime::currentMSecsSinceEpoch());
	const double weeks_old = now - 8.0 * 24 * 3600 * 1000;

	// A sender key that has not come is asked for only once the box was read to its end: Bob's comes behind
	// more messages than one answer holds
	again(bob, [&](QJsonObject &, QJsonObject &g) { mine(g, QStringLiteral("made"), weeks_old); });
	Settle({ &bob->client });
	bobs.Instead(card_get, QByteArray("503\nService Unavailable"));
	bob->client.send(gid, QStringLiteral("without the key"));
	Settle({ &bob->client });
	bobs.Instead(card_get, QByteArray());
	Refresh({ &carol->client });
	QStringList said;
	for(int i = 0; i < 230; i++)
	{
		said << QStringLiteral("message %1").arg(i);
		a.send(gid, said.last());
	}
	Settle({ &a });
	said << QStringLiteral("with the key");
	bob->client.send(gid, said.last());
	Settle({ &bob->client });
	again(carol, [&](QJsonObject &, QJsonObject &g) {
		QJsonArray waiting = g.value(QStringLiteral("waiting")).toArray();
		CHECK(waiting.size() == 1);
		QJsonObject w = waiting.at(0).toObject();
		w[QStringLiteral("since")] = now - 3600000;
		g[QStringLiteral("waiting")] = QJsonArray{ w };
		carols.Forget();
	});
	const auto read_all = [&]() {
		const QStringList read = Written(carol->client, gid);
		return std::all_of(said.constBegin(), said.constEnd(), [&](const QString &text) { return read.contains(text); });
	};
	CHECK(WaitFor(read_all, 60000));
	Settle({ &carol->client });
	CHECK(carols.Asked(group_get) >= 2 && carols.Asked(QStringLiteral("group_put")) == 0 && carols.Asked(QStringLiteral("inbox_put")) == 0);

	// More is waiting, says the server, and gives nothing: asked for again at the next poll
	const QString second = a.createGroup(QStringLiteral("Saturday racing"), { fb, fc });
	Settle({ &a });
	for(int round = 0; round < 2; round++)
		Refresh({ &bob->client, &carol->client, &a });
	CHECK(carol->client.isGroup(second));
	for(const QString &op : { group_get, inbox_get })
		carols.Instead(op, QByteArray("200\n{\"ok\":true,\"poll\":30000,\"notes\":[],\"more\":true}"));
	carols.Forget();
	carol->client.refresh();
	Spin(5000);
	// Its own poll may fall into that time
	CHECK(carols.Asked(group_get) <= 4 && carols.Asked(inbox_get) <= 4);
	for(const QString &op : { group_get, inbox_get })
		carols.Instead(op, QByteArray());
	Settle({ &carol->client });

	// The server has Carol's card from before she took a device off, as her sender key says: it is asked for a
	// few times, and nobody gets a sender key by it
	again(carol, [&](QJsonObject &state, QJsonObject &g) {
		state[QStringLiteral("gone")] = QJsonObject{ { fc, QJsonObject{ { QStringLiteral("seq"), 1000 }, { QStringLiteral("at"), now } } } };
		mine(g, QStringLiteral("over"), true);
	});
	Settle({ &carol->client }, 10000);
	bobs.Forget();
	carols.Forget();
	carol->client.send(gid, QStringLiteral("by a new key"));
	Settle({ &carol->client }, 10000);
	bob->client.refresh();
	Settle({ &bob->client }, 10000);
	CHECK(Written(bob->client, gid).contains(QStringLiteral("by a new key")));
	bob->client.send(gid, QStringLiteral("from Bob"));
	bob->client.send(fa, QStringLiteral("to Alice alone"));
	Settle({ &bob->client }, 10000);
	CHECK(bobs.Asked(card_get, fc) >= 1 && bobs.Asked(card_get, fc) <= 12);
	CHECK(carols.Asked(card_get, fc) <= 12);
	Refresh({ &a });
	CHECK(Written(a, gid).contains(QStringLiteral("from Bob")) && Texts(a, fb, false).contains(QStringLiteral("to Alice alone")));

	// Eighty changes of Alice's card, each told: Bob's app looks at it so many times in a row, and messages go on
	auto change = [&](int i) {
		a.SetPlate(i % 2 ? QStringLiteral("galaxy") : QStringLiteral("sakura"));
		QElapsedTimer t;
		t.start();
		while(a.Pending() > 0 && t.elapsed() < 20000)
			Spin(5);
	};
	for(int i = 0; i < 80; i++)
		change(i);
	bobs.Forget();
	Refresh({ &bob->client });
	CHECK(bobs.Asked(card_get, fa) >= 10 && bobs.Asked(card_get, fa) <= 65);
	const int then = bobs.Asked(card_get, fa);
	change(0);
	Refresh({ &bob->client });
	bob->client.send(fa, QStringLiteral("a message"));
	Settle({ &bob->client });
	CHECK(bobs.Asked(card_get, fa) <= then + 1);
	Refresh({ &a });
	CHECK(Texts(a, fb, false).contains(QStringLiteral("a message")));
}

// Two members go before the admin's app looks again: both are out, with one new write token for each of them
static void GoneTogether(const QString &server, const QString &www, const QTemporaryDir &dir)
{
	Unsteady alices(server, www, QStringLiteral("together"));
	auto folder = [&dir](const char *name) { return dir.filePath(QStringLiteral("together-") + QLatin1String(name)); };
	Player alice(QStringLiteral("Alice"), folder("a"), alices.url), bob(QStringLiteral("Bob"), folder("b"), server), carol(QStringLiteral("Carol"), folder("c"), server);
	FriendsClient &a = alice.client, &b = bob.client, &c = carol.client;
	for(FriendsClient *x : { &a, &b, &c })
		x->enable();
	Settle({ &a, &b, &c });
	// Each asks the server by its own address
	const QString link = a.Link().section(QLatin1Char('?'), 0, 0) + QStringLiteral("?at=") + QString::fromLatin1(QUrl::toPercentEncoding(server));
	Befriend(b, a, link);
	Befriend(c, a, link);
	const QString fb = b.Fingerprint(), fc = c.Fingerprint(), group_token = QStringLiteral("group_token");
	auto count = [](const FriendsClient &x, const QString &gid, const char *who) { return x.group(gid).value(QLatin1String(who)).toList().size(); };
	for(const bool leave : { true, false })
	{
		const QString gid = a.createGroup(QStringLiteral("Friday racing"), { fb, fc });
		Settle({ &a });
		for(int round = 0; round < 2; round++)
			Refresh({ &b, &c, &a });
		CHECK(count(a, gid, "members") == 3 && !b.group(gid).value(QStringLiteral("left")).toBool() && !c.group(gid).value(QStringLiteral("left")).toBool());
		alices.Forget();
		if(leave)
		{
			b.leaveGroup(gid);
			c.leaveGroup(gid);
			Settle({ &b, &c });
			Refresh({ &a });
		}
		else
		{
			// The admin takes both out, one asked for twice
			a.removeFromGroup(gid, fb, false);
			a.removeFromGroup(gid, fb, false);
			a.removeFromGroup(gid, fc, true);
			Settle({ &a });
		}
		for(int round = 0; round < 2; round++)
			Refresh({ &b, &c, &a });
		CHECK(count(a, gid, "members") == 1 && count(a, gid, "banned") == (leave ? 0 : 1));
		CHECK(b.group(gid).value(QStringLiteral("left")).toBool() && c.group(gid).value(QStringLiteral("left")).toBool());
		CHECK(alices.Asked(group_token) == 2);
	}
}

static int Peer(const QString &server, const QString &folder, const QString &name, int seconds, bool device)
{
	FriendsClient peer;
	peer.SetServer(server);
	peer.SetStorage(folder, QString());
	peer.SetProfile(name, QByteArray());
	if(!peer.Enabled() && !device)
		peer.enable();
	Settle({ &peer });
	peer.SetActivity(QStringLiteral("Playing Peer Game on PS5"), QVariantMap());
	Settle({ &peer });
	std::printf("LINK %s\nFP %s\nCODE %s\n", qPrintable(peer.Link()), qPrintable(peer.Fingerprint()), qPrintable(peer.FriendCodeText()));
	std::fflush(stdout);
	QObject::connect(&peer, &FriendsClient::linkLooked, [](bool ok, const QString &fp, const QString &name, const QString &, const QString &error) {
		std::printf("LOOKED %s %s\n", ok ? qPrintable(fp) : "-", ok ? qPrintable(name) : qPrintable(error));
		std::fflush(stdout);
	});
	QObject::connect(&peer, &FriendsClient::messageArrived, [&](const QString &chat, const QString &, const QString &text) {
		if(device)
			return;
		std::printf("GOT %s %s\n", qPrintable(chat), qPrintable(text));
		const QVariantList messages = peer.messages(chat);
		QVariantMap got;
		for(const QVariant &v : messages)
		{
			if(!v.toMap().value(QStringLiteral("mine")).toBool() && v.toMap().value(QStringLiteral("text")).toString() == text)
				got = v.toMap();
		}
		if(got.contains(QStringLiteral("replyTo")))
			std::printf("QUOTE %s %s\n", qPrintable(chat), qPrintable(got.value(QStringLiteral("replyTo")).toMap().value(QStringLiteral("text")).toString()));
		std::fflush(stdout);
		if(text == QLatin1String("delete your echo"))
		{
			// The newest own echo goes, for both
			QString last;
			for(const QVariant &v : messages)
			{
				if(v.toMap().value(QStringLiteral("mine")).toBool() && !v.toMap().value(QStringLiteral("deleted")).toBool())
					last = v.toMap().value(QStringLiteral("id")).toString();
			}
			peer.deleteMessage(chat, last);
			std::printf("DELETED %s\n", qPrintable(last));
			std::fflush(stdout);
			return;
		}
		peer.send(chat, QStringLiteral("echo: ") + text, got.value(QStringLiteral("id")).toString());
	});
	QString step;
	QObject::connect(&peer, &FriendsClient::changed, [&]() {
		const QString now = (peer.LinkState() + QLatin1Char(' ') + peer.LinkCodeText()).trimmed();
		if(now == step)
			return;
		step = now;
		std::printf("STATE %s\n", qPrintable(now));
		std::fflush(stdout);
	});
	QSet<QString> gone, told;
	bool quit = false;
	QSocketNotifier input(0, QSocketNotifier::Read);
	QObject::connect(&input, &QSocketNotifier::activated, [&]() {
		char line[1024] = {};
		if(!std::fgets(line, sizeof(line), stdin) || std::strncmp(line, "quit", 4) == 0)
			quit = true;
		else if(std::strncmp(line, "code ", 5) == 0)
			peer.lookUp(QString::fromUtf8(line + 5).trimmed());
		else if(std::strncmp(line, "show", 4) == 0)
		{
			peer.startLinking();
			std::printf("SHOWN %s\n", qPrintable(peer.LinkText()));
			std::fflush(stdout);
		}
		else if(std::strncmp(line, "confirm", 7) == 0)
			peer.confirmLinking();
		else if(std::strncmp(line, "join ", 5) == 0)
			peer.joinLink(QString::fromUtf8(line + 5).trimmed());
		else if(std::strncmp(line, "say ", 4) == 0)
		{
			const QString said = QString::fromUtf8(line + 4).trimmed();
			peer.send(said.section(QLatin1Char(' '), 0, 0), said.section(QLatin1Char(' '), 1));
		}
	});
	QElapsedTimer t;
	t.start();
	while(!quit && t.elapsed() < seconds * 1000ll)
	{
		peer.refresh();
		Settle({ &peer }, 5000);
		// The other's messages deleted meanwhile
		for(const QVariant &c : peer.Chats())
		{
			const QString chat = c.toMap().value(QStringLiteral("id")).toString();
			for(const QVariant &v : peer.messages(chat))
			{
				const QVariantMap m = v.toMap();
				const QString id = m.value(QStringLiteral("id")).toString();
				if(device && !told.contains(id))
				{
					told.insert(id);
					std::printf("HAS %s %s %s\n", qPrintable(chat), m.value(QStringLiteral("mine")).toBool() ? "mine" : "theirs", qPrintable(m.value(QStringLiteral("text")).toString()));
					std::fflush(stdout);
				}
				if(m.value(QStringLiteral("deleted")).toBool() && !m.value(QStringLiteral("mine")).toBool() && !gone.contains(id))
				{
					gone.insert(id);
					std::printf("GONE %s\n", qPrintable(id));
					std::fflush(stdout);
				}
			}
		}
		for(const QVariant &v : peer.Requests())
		{
			const QVariantMap r = v.toMap();
			if(r.value(QStringLiteral("incoming")).toBool())
			{
				peer.accept(r.value(QStringLiteral("fp")).toString());
				std::printf("ACCEPTED %s\n", qPrintable(r.value(QStringLiteral("fp")).toString()));
				std::fflush(stdout);
			}
		}
		Spin(300);
	}
	Settle({ &peer }, 5000);
	return 0;
}

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	if(argc < 2)
	{
		std::printf("usage: friends-client-test <friends server address> [--peer|--device <folder> <name> <seconds>]\n");
		return 2;
	}
	const QString server = QString::fromLocal8Bit(argv[1]);
	if(argc >= 6 && (std::strcmp(argv[2], "--peer") == 0 || std::strcmp(argv[2], "--device") == 0))
		return Peer(server, QString::fromLocal8Bit(argv[3]), QString::fromLocal8Bit(argv[4]), std::atoi(argv[5]), std::strcmp(argv[2], "--device") == 0);
	GiftVectors();
	QTemporaryDir dir;
	CHECK(dir.isValid());
	// A page with a preview and its picture, beside the friends server
	const QString www = argc >= 3 ? QString::fromLocal8Bit(argv[2]) : QString();
	const QUrl page = QUrl(server).resolved(QUrl(QStringLiteral("track.html")));
	if(!www.isEmpty())
	{
		QImage picture(1280, 720, QImage::Format_RGB32);
		QPainter painter(&picture);
		QLinearGradient sky(0, 0, 1280, 720);
		sky.setColorAt(0, QColor(0x8c, 0x52, 0xff));
		sky.setColorAt(1, QColor(0x00, 0xf2, 0xff));
		painter.fillRect(picture.rect(), sky);
		for(int i = 0; i < 40; i++)
			painter.fillRect((i * 97) % 1280, (i * 53) % 720, 60, 30, QColor::fromHsv((i * 37) % 360, 200, 230));
		painter.end();
		CHECK(picture.save(QDir(www).filePath(QStringLiteral("track.jpg")), "JPEG", 95));
		QFile html(QDir(www).filePath(QStringLiteral("track.html")));
		CHECK(html.open(QIODevice::WriteOnly));
		html.write("<html><head><meta property=\"og:title\" content=\"Friday&#39;s track\">"
			"<meta property=\"og:site_name\" content=\"Racing club\">"
			"<meta property=\"og:description\" content=\"Twelve corners, one long straight.\">"
			"<meta property=\"og:image\" content=\"track.jpg\"></head><body>Track</body></html>");
		html.close();
	}

	FriendsClient a, b;
	a.SetStorage(dir.filePath(QStringLiteral("a")), QString());
	b.SetStorage(dir.filePath(QStringLiteral("b")), QString());
	a.SetServer(server);
	b.SetServer(server);
	a.SetProfile(QStringLiteral("Alice"), QByteArray());
	b.SetProfile(QStringLiteral("Bob"), QByteArray());
	CHECK(!a.Enabled() && a.Link().isEmpty());

	// ---- on: an identity each, cards on the server
	a.enable();
	b.enable();
	CHECK(Settle({ &a, &b }));
	CHECK(a.Enabled() && b.Enabled());
	CHECK(a.Online() && b.Online());
	CHECK(a.Link().startsWith(QStringLiteral("psrpt://friend/")));
	CHECK(b.WebLink().contains(QStringLiteral("#f=")));
	// The Join field hands a friend link to the friends, the app's and the page's alike; an
	// invite, a page's invite link or a room link stays with joining
	CHECK(a.isFriendLink(b.Link()) && a.isFriendLink(b.WebLink()) && a.isFriendLink(QStringLiteral("  ") + b.Link() + QStringLiteral(" ")));
	CHECK(a.isFriendLink(b.WebLink().mid(b.WebLink().indexOf(QStringLiteral("#f=")) + 3)));
	CHECK(!a.isFriendLink(QStringLiteral("psrpt://join/abc")) && !a.isFriendLink(QStringLiteral("https://play.gamernova.net/#r=nico")));
	CHECK(!a.isFriendLink(QStringLiteral("https://play.gamernova.net/#AAAAAAAAAAAAAAAAAAAAAA")) && !a.isFriendLink(QString()));
	const QString fa = a.Fingerprint(), fb = b.Fingerprint();
	CHECK(!fa.isEmpty() && fa != fb);

	// ---- a link looked up shows the name behind it
	bool looked = false;
	QString looked_name;
	QObject::connect(&a, &FriendsClient::linkLooked, [&](bool ok, const QString &, const QString &name, const QString &, const QString &) {
		looked = ok;
		looked_name = name;
	});
	a.lookUp(b.Link());
	Settle({ &a });
	CHECK(looked && looked_name == QLatin1String("Bob"));
	a.lookUp(QStringLiteral("not a link"));
	Settle({ &a });
	CHECK(!looked);

	// ---- friend codes: twelve digits for the link, shown once the server has them
	const QString code_a = a.FriendCodeText(), code_b = b.FriendCodeText();
	CHECK(code_a.size() == 14 && code_a[4] == QLatin1Char(' ') && code_a[9] == QLatin1Char(' '));
	CHECK(code_b.size() == 14 && code_a != code_b);
	Looked by_code = LookUp(a, code_b);
	CHECK(by_code.ok && by_code.name == QLatin1String("Bob") && by_code.fp == fb && by_code.link == b.Link());
	CHECK(LookUp(a, QString(code_b).replace(QLatin1Char(' '), QLatin1Char('-'))).ok);
	// Still typing: nothing yet, and no error
	by_code = LookUp(a, QStringLiteral("1234 56"));
	CHECK(!by_code.ok && by_code.error.isEmpty());
	CHECK(LookUp(a, QStringLiteral("1234 5678 9012 3")).error == QLatin1String("A friend code has 12 digits."));
	CHECK(LookUp(a, code_a).error == QLatin1String("That is your own friend code."));
	CHECK(LookUp(a, QStringLiteral("0000 0000 0001")).error == QLatin1String("Nobody has this friend code. Check the digits with them."));
	CHECK(LookUp(a, QStringLiteral("not a link")).error == QLatin1String("That is no friend code or link."));

	// ---- a request, and a yes
	int requests_seen = 0;
	QObject::connect(&b, &FriendsClient::requestArrived, [&](const QString &fp, const QString &name) {
		if(fp == fa && name == QLatin1String("Alice"))
			requests_seen++;
	});
	a.sendRequest(b.Link(), QStringLiteral("Hi Bob, from the forum"));
	Settle({ &a, &b });
	QVariantMap out = Entry(a.Requests(), QStringLiteral("fp"), fb);
	CHECK(!out.isEmpty() && !out.value(QStringLiteral("incoming")).toBool() && !out.value(QStringLiteral("unsent")).toBool());
	CHECK(out.value(QStringLiteral("name")).toString() == QLatin1String("Bob"));
	Refresh({ &b });
	QVariantMap in = Entry(b.Requests(), QStringLiteral("fp"), fa);
	CHECK(in.value(QStringLiteral("incoming")).toBool());
	CHECK(in.value(QStringLiteral("name")).toString() == QLatin1String("Alice"));
	CHECK(in.value(QStringLiteral("text")).toString() == QLatin1String("Hi Bob, from the forum"));
	CHECK(requests_seen == 1);
	b.accept(fa);
	Settle({ &a, &b });
	Refresh({ &a, &b, &a });
	CHECK(b.Requests().isEmpty() && a.Requests().isEmpty());
	CHECK(Entry(a.Friends(), QStringLiteral("fp"), fb).value(QStringLiteral("name")).toString() == QLatin1String("Bob"));
	CHECK(Entry(b.Friends(), QStringLiteral("fp"), fa).value(QStringLiteral("name")).toString() == QLatin1String("Alice"));
	// Both see the same safety code
	const QString safety = Entry(a.Friends(), QStringLiteral("fp"), fb).value(QStringLiteral("safety")).toString();
	CHECK(safety.size() == 29 && safety == Entry(b.Friends(), QStringLiteral("fp"), fa).value(QStringLiteral("safety")).toString());

	// ---- what a friend owns (docs/friends-protocol.md "Owned"): told, junk left out, forgotten once switched off
	{
		a.SetOwned({ QStringLiteral("skin:walnut"), QStringLiteral("look:ember"), QStringLiteral("Bad Item"), QStringLiteral("plate:aurora") }, false);
		Settle({ &a, &b });
		Refresh({ &b, &a, &b });
		const QVariantMap owned = Entry(b.Friends(), QStringLiteral("fp"), fa).value(QStringLiteral("owned")).toMap();
		CHECK(owned.value(QStringLiteral("items")).toStringList() == QStringList({ QStringLiteral("look:ember"), QStringLiteral("plate:aurora"), QStringLiteral("skin:walnut") }));
		CHECK(!owned.value(QStringLiteral("all")).toBool());
		CHECK(!Entry(a.Friends(), QStringLiteral("fp"), fb).value(QStringLiteral("owned")).isValid());
		CHECK(a.ShareOwned());
		a.SetShareOwned(false);
		Settle({ &a, &b });
		Refresh({ &b, &a, &b });
		CHECK(!a.ShareOwned() && !Entry(b.Friends(), QStringLiteral("fp"), fa).value(QStringLiteral("owned")).isValid());
	}

	// ---- friends in a session (Friends may control this computer): what the session gets of them
	{
		namespace fc = coplay::friends;
		CHECK(a.IsFriend(fb) && b.IsFriend(fa) && !a.IsFriend(fa) && !a.IsFriend(QString()));
		CHECK(a.FriendName(fb) == QLatin1String("Bob"));
		fc::Identity alice, bob;
		CHECK(a.SessionIdentity(alice) && b.SessionIdentity(bob));
		CHECK(QString::fromStdString(coplay::Base64UrlEncode(alice.fp.data(), alice.fp.size())) == fa);
		const std::vector<fc::KnownFriend> bobs = b.SessionFriends();
		CHECK(bobs.size() == 1 && bobs[0].fp == alice.fp && bobs[0].iks == alice.iks.pub && bobs[0].ikd == alice.ikd.pub);
		// Alice hosts and asks; Bob answers with what the session got; Alice reads that it is Bob
		fc::Id16 challenge{}, nonce{};
		coplay::RandomBytes(challenge.data(), challenge.size());
		coplay::RandomBytes(nonce.data(), nonce.size());
		fc::Bytes ask, proof;
		fc::Id16 who{};
		CHECK(fc::MakeFriendAsk(alice, challenge, nonce, ask));
		CHECK(fc::AnswerFriendAsk(bob, bobs, nonce, ask, proof));
		CHECK(fc::CheckFriendProof(alice, challenge, nonce, proof, who) && who == bob.fp);
	}

	// ---- statuses: what one does, the other sees
	b.SetActivity(QStringLiteral("Playing Astro Bot on PS5"), QVariantMap());
	a.SetMyState(QStringLiteral("busy"));
	a.SetMyFree(QStringLiteral("free after 8"));
	Settle({ &a, &b });
	Refresh({ &a, &b });
	QVariantMap bob = Entry(a.Friends(), QStringLiteral("fp"), fb);
	CHECK(bob.value(QStringLiteral("state")).toString() == QLatin1String("online"));
	CHECK(bob.value(QStringLiteral("activity")).toString() == QLatin1String("Playing Astro Bot on PS5"));
	QVariantMap alice = Entry(b.Friends(), QStringLiteral("fp"), fa);
	CHECK(alice.value(QStringLiteral("state")).toString() == QLatin1String("busy"));
	CHECK(alice.value(QStringLiteral("free")).toString() == QLatin1String("free after 8"));
	// The game hidden: the status stays, without it
	b.SetShowGame(false);
	Settle({ &b });
	Refresh({ &a });
	bob = Entry(a.Friends(), QStringLiteral("fp"), fb);
	CHECK(bob.value(QStringLiteral("state")).toString() == QLatin1String("online") && bob.value(QStringLiteral("activity")).toString().isEmpty());

	// ---- chats, both ways, several in a row
	int messages_seen = 0;
	QObject::connect(&b, &FriendsClient::messageArrived, [&](const QString &chat, const QString &name, const QString &) {
		if(chat == fa && name == QLatin1String("Alice"))
			messages_seen++;
	});
	a.send(fb, QStringLiteral("Hello Bob"));
	a.send(fb, QStringLiteral("Tonight at 8?"));
	Settle({ &a });
	const QVariantList sent = a.messages(fb);
	CHECK(sent.size() == 2);
	CHECK(!sent.isEmpty() && sent.last().toMap().value(QStringLiteral("state")).toString() == QLatin1String("sent"));
	Refresh({ &b });
	CHECK(Texts(b, fa, false) == QStringList({ QStringLiteral("Hello Bob"), QStringLiteral("Tonight at 8?") }));
	CHECK(messages_seen == 2);
	CHECK(b.Unread() == 2);
	// Not read yet: nothing under Alice's messages
	CHECK(!a.messages(fb).last().toMap().value(QStringLiteral("read")).toBool());
	b.markRead(fa);
	CHECK(b.Unread() == 0);
	Settle({ &b });
	Refresh({ &a });
	CHECK(a.messages(fb).last().toMap().value(QStringLiteral("read")).toBool());
	CHECK(a.messages(fb).first().toMap().value(QStringLiteral("read")).toBool());
	// Bob's picture goes under the last message he read: he is one of the readers, as far as that
	CHECK(a.readers(fb).size() == 1 && a.readers(fb).first().toMap().value(QStringLiteral("name")).toString() == QLatin1String("Bob"));
	// A reaction, and taken back
	const QString hello = Entry(b.messages(fa), QStringLiteral("text"), QStringLiteral("Hello Bob")).value(QStringLiteral("id")).toString();
	b.react(fa, hello, QStringLiteral("🔥"));
	Settle({ &b });
	Refresh({ &a });
	CHECK(Entry(a.messages(fb), QStringLiteral("id"), hello).value(QStringLiteral("reactions")).toMap().value(QStringLiteral("🔥")).toList()
		== QVariantList({ fb }));
	b.react(fa, hello, QStringLiteral("🔥"));
	Settle({ &b });
	Refresh({ &a });
	CHECK(Entry(a.messages(fb), QStringLiteral("id"), hello).value(QStringLiteral("reactions")).toMap().isEmpty());
	b.send(fa, QStringLiteral("Yes!"));
	b.send(fa, QStringLiteral("I'll host."));
	a.send(fb, QStringLiteral("Great"));
	Settle({ &a, &b });
	Refresh({ &a, &b });
	CHECK(Texts(a, fb, false) == QStringList({ QStringLiteral("Yes!"), QStringLiteral("I'll host.") }));
	CHECK(Texts(b, fa, false).size() == 3 && Texts(b, fa, false).last() == QLatin1String("Great"));
	// A join card
	b.sendJoin(fa, QVariantMap{ { QStringLiteral("invite"), QStringLiteral("https://example.invalid/#r=room") }, { QStringLiteral("title"), QStringLiteral("Bob's room") } });
	Settle({ &b });
	Refresh({ &a });
	const QVariantList with_join = a.messages(fb);
	CHECK(!with_join.isEmpty() && with_join.last().toMap().value(QStringLiteral("join")).toMap().value(QStringLiteral("title")).toString() == QLatin1String("Bob's room"));

	// A link gets a preview: made by Bob's app, sealed with the message, Alice never opens the link
	if(!www.isEmpty())
	{
		const QString link_text = QStringLiteral("Look at this track: %1 !").arg(page.toString());
		b.send(fa, link_text);
		Settle({ &b });
		Refresh({ &a });
		const QVariantMap got = Entry(a.messages(fb), QStringLiteral("text"), link_text);
		const QVariantMap embed = got.value(QStringLiteral("embed")).toMap();
		CHECK(embed.value(QStringLiteral("url")).toString() == page.toString());
		CHECK(embed.value(QStringLiteral("title")).toString() == QLatin1String("Friday's track"));
		CHECK(embed.value(QStringLiteral("site")).toString() == QLatin1String("Racing club"));
		CHECK(embed.value(QStringLiteral("description")).toString() == QLatin1String("Twelve corners, one long straight."));
		const QString image = embed.value(QStringLiteral("image")).toString();
		CHECK(image.startsWith(QStringLiteral("data:image/jpeg;base64,")));
		const QByteArray jpeg = QByteArray::fromBase64(image.mid(23).toLatin1());
		CHECK(jpeg.size() > 1200 && jpeg.size() <= 5600 && !QImage::fromData(jpeg, "JPEG").isNull());
		// Bob sees the same on his message
		const QVariantMap own = Entry(b.messages(fa), QStringLiteral("text"), link_text);
		CHECK(own.value(QStringLiteral("embed")).toMap().value(QStringLiteral("title")).toString() == QLatin1String("Friday's track"));
		CHECK(own.value(QStringLiteral("state")).toString() == QLatin1String("sent"));
		// A long message: the preview gets what room is left, and the message still fits a note
		const QString long_text = QString(3300, QLatin1Char('x')) + QLatin1Char(' ') + page.toString();
		b.send(fa, long_text);
		Settle({ &b });
		Refresh({ &a });
		const QVariantMap long_got = Entry(a.messages(fb), QStringLiteral("text"), long_text);
		CHECK(!long_got.isEmpty());
		CHECK(long_got.value(QStringLiteral("embed")).toMap().value(QStringLiteral("title")).toString() == QLatin1String("Friday's track"));
		CHECK(Entry(b.messages(fa), QStringLiteral("text"), long_text).value(QStringLiteral("state")).toString() == QLatin1String("sent"));
		// Previews off: the link stays a link
		b.SetLinkPreviews(false);
		const QString plain_text = QStringLiteral("Again: %1").arg(page.toString());
		b.send(fa, plain_text);
		Settle({ &b });
		Refresh({ &a });
		const QVariantMap plain = Entry(a.messages(fb), QStringLiteral("text"), plain_text);
		CHECK(!plain.isEmpty() && !plain.contains(QStringLiteral("embed")));
		b.SetLinkPreviews(true);
	}

	// ---- a second device of Alice, from a backup
	const QString backup = dir.filePath(QStringLiteral("alice.psrpt-backup"));
	CHECK(!a.saveBackup(backup, QStringLiteral("short")));
	CHECK(a.saveBackup(backup, QStringLiteral("correct horse battery")));
	FriendsClient a2;
	a2.SetStorage(dir.filePath(QStringLiteral("a2")), QString());
	a2.SetServer(server);
	a2.SetProfile(QStringLiteral("Alice"), QByteArray());
	CHECK(!a2.restoreBackup(backup, QStringLiteral("wrong horse battery")));
	CHECK(a2.restoreBackup(backup, QStringLiteral("correct horse battery")));
	CHECK(a2.Fingerprint() == fa);
	Settle({ &a, &a2, &b });
	// The same link key: the same friend code, put again from here
	CHECK(!a2.FriendCodeText().isEmpty() && a2.FriendCodeText() == a.FriendCodeText());
	Refresh({ &b, &a });
	CHECK(Entry(a2.Friends(), QStringLiteral("fp"), fb).value(QStringLiteral("name")).toString() == QLatin1String("Bob"));
	// Bob writes once: both of Alice's devices have it
	b.send(fa, QStringLiteral("To both of you"));
	Settle({ &b });
	Refresh({ &a, &a2 });
	CHECK(Texts(a, fb, false).contains(QStringLiteral("To both of you")));
	CHECK(Texts(a2, fb, false).contains(QStringLiteral("To both of you")));
	// Read on one device: read on the other too
	CHECK(Entry(a2.Chats(), QStringLiteral("id"), fb).value(QStringLiteral("unread")).toInt() > 0);
	a.markRead(fb);
	Settle({ &a });
	Refresh({ &a2, &b });
	CHECK(Entry(a2.Chats(), QStringLiteral("id"), fb).value(QStringLiteral("unread")).toInt() == 0);
	// The new device writes: Bob has it, the first device has it as its own
	a2.send(fb, QStringLiteral("Now from my laptop"));
	Settle({ &a2 });
	Refresh({ &b, &a });
	CHECK(Texts(b, fa, false).contains(QStringLiteral("Now from my laptop")));

	// ---- a gift: Bob gives Alice a skin, both of Alice's devices get the card, one opens it, Bob sees that
	CHECK(b.sendGift(fa, QVariantMap{ { QStringLiteral("code"), QStringLiteral("abcd efgh jklm npqr") }, { QStringLiteral("what"), QStringLiteral("skin:walnut") },
		{ QStringLiteral("name"), QStringLiteral("Walnut") }, { QStringLiteral("design"), QStringLiteral("ginger") }, { QStringLiteral("note"), QStringLiteral("Happy holidays!") } }));
	CHECK(!b.sendGift(fa, QVariantMap{ { QStringLiteral("code"), QStringLiteral("nope") }, { QStringLiteral("what"), QStringLiteral("four") } }));
	CHECK(!b.sendGift(QStringLiteral("no-such-friend"), QVariantMap{ { QStringLiteral("code"), QStringLiteral("ABCD-EFGH-JKLM-NPQR") }, { QStringLiteral("what"), QStringLiteral("four") } }));
	Settle({ &b });
	Refresh({ &a, &a2 });
	{
		QVariantMap got;
		for(const QVariant &m : a.messages(fb))
			if(m.toMap().contains(QStringLiteral("gift")))
				got = m.toMap();
		const QVariantMap gift = got.value(QStringLiteral("gift")).toMap();
		CHECK(gift.value(QStringLiteral("code")).toString() == QLatin1String("ABCD-EFGH-JKLM-NPQR") && gift.value(QStringLiteral("what")).toString() == QLatin1String("skin:walnut")
			&& gift.value(QStringLiteral("design")).toString() == QLatin1String("ginger") && gift.value(QStringLiteral("note")).toString() == QLatin1String("Happy holidays!"));
		CHECK(!got.value(QStringLiteral("giftOpened")).toBool() && got.value(QStringLiteral("text")).toString().contains(QStringLiteral("ABCD-EFGH-JKLM-NPQR")));
		// The chat list says what it is, never the code
		const QString line = Entry(a.Chats(), QStringLiteral("id"), fb).value(QStringLiteral("last")).toString();
		CHECK(line.contains(QStringLiteral("Walnut")) && !line.contains(QStringLiteral("ABCD")));
		bool on_laptop = false;
		for(const QVariant &m : a2.messages(fb))
			on_laptop = on_laptop || m.toMap().value(QStringLiteral("gift")).toMap().value(QStringLiteral("code")).toString() == QLatin1String("ABCD-EFGH-JKLM-NPQR");
		CHECK(on_laptop);
		// Bob's own copy keeps the gift too
		bool own = false;
		for(const QVariant &m : b.messages(fa))
			own = own || (m.toMap().value(QStringLiteral("mine")).toBool() && m.toMap().contains(QStringLiteral("gift")));
		CHECK(own);
		a.sendGiftOpened(fb, got.value(QStringLiteral("id")).toString());
		Settle({ &a });
		Refresh({ &b, &a2 });
		auto opened = [&](const FriendsClient &c, const QString &chat) {
			for(const QVariant &m : c.messages(chat))
				if(m.toMap().value(QStringLiteral("id")) == got.value(QStringLiteral("id")))
					return m.toMap().value(QStringLiteral("giftOpened")).toBool();
			return false;
		};
		CHECK(opened(a, fb));
		CHECK(opened(b, fa));
		CHECK(opened(a2, fb));
		CHECK(Texts(b, fa, false).contains(QStringLiteral("🎁 Opened your gift: Walnut")));
	}

	// ---- a reply: the message it answers, and a copy of its start
	const QString laptop = Entry(b.messages(fa), QStringLiteral("text"), QStringLiteral("Now from my laptop")).value(QStringLiteral("id")).toString();
	b.send(fa, QStringLiteral("Nice laptop"), laptop);
	Settle({ &b });
	Refresh({ &a, &a2 });
	const QVariantMap answer = Entry(a.messages(fb), QStringLiteral("text"), QStringLiteral("Nice laptop"));
	const QVariantMap to = answer.value(QStringLiteral("replyTo")).toMap();
	CHECK(to.value(QStringLiteral("id")).toString() == laptop && to.value(QStringLiteral("found")).toBool());
	CHECK(to.value(QStringLiteral("name")).toString() == QLatin1String("Alice") && to.value(QStringLiteral("text")).toString() == QLatin1String("Now from my laptop"));
	CHECK(Entry(b.messages(fa), QStringLiteral("text"), QStringLiteral("Nice laptop")).value(QStringLiteral("replyTo")).toMap()
		.value(QStringLiteral("name")).toString() == QLatin1String("Alice"));
	// Bob's own copy on its way to Bob's devices carried the quote: the copy is what the others keep
	CHECK(Entry(a2.messages(fb), QStringLiteral("text"), QStringLiteral("Nice laptop")).value(QStringLiteral("quote")).toMap()
		.value(QStringLiteral("text")).toString() == QLatin1String("Now from my laptop"));

	// ---- deleting: Alice's laptop deletes its message, for Bob and for Alice's other device
	int alice_notes = 0;
	QObject::connect(&a, &FriendsClient::messageArrived, [&](const QString &chat, const QString &, const QString &) {
		if(chat == fb)
			alice_notes++;
	});
	a2.deleteMessage(fb, laptop);
	CHECK(Entry(a2.messages(fb), QStringLiteral("id"), laptop).value(QStringLiteral("deleted")).toBool());
	Settle({ &a2 });
	Refresh({ &b, &a });
	const QVariantMap gone = Entry(b.messages(fa), QStringLiteral("id"), laptop);
	CHECK(gone.value(QStringLiteral("deleted")).toBool() && gone.value(QStringLiteral("text")).toString().isEmpty());
	CHECK(Entry(a.messages(fb), QStringLiteral("id"), laptop).value(QStringLiteral("deleted")).toBool());
	// The answer to it now quotes a deleted message
	const QVariantMap after = Entry(b.messages(fa), QStringLiteral("text"), QStringLiteral("Nice laptop")).value(QStringLiteral("replyTo")).toMap();
	CHECK(after.value(QStringLiteral("deleted")).toBool() && after.value(QStringLiteral("text")).toString() == QLatin1String("Deleted message"));
	// Only one's own: Bob cannot delete Alice's message, Alice's deletes nothing that is Bob's
	const QString bobs = Entry(a.messages(fb), QStringLiteral("text"), QStringLiteral("Nice laptop")).value(QStringLiteral("id")).toString();
	a.deleteMessage(fb, bobs);
	Settle({ &a });
	Refresh({ &b });
	CHECK(!Entry(b.messages(fa), QStringLiteral("id"), bobs).value(QStringLiteral("deleted")).toBool());
	CHECK(!Entry(a.messages(fb), QStringLiteral("id"), bobs).value(QStringLiteral("deleted")).toBool());

	// ---- muted: no notification and not in the total, unless a message mentions Alice
	a.mute(fb, 60);
	CHECK(a.mutedUntil(fb) > static_cast<double>(QDateTime::currentMSecsSinceEpoch()));
	CHECK(Entry(a.Chats(), QStringLiteral("id"), fb).value(QStringLiteral("muted")).toBool());
	a.markRead(fb);
	Settle({ &a });
	const int notes_before = alice_notes;
	b.send(fa, QStringLiteral("Are you there?"));
	Settle({ &b });
	Refresh({ &a });
	CHECK(alice_notes == notes_before);
	CHECK(Entry(a.Chats(), QStringLiteral("id"), fb).value(QStringLiteral("unread")).toInt() == 1);
	CHECK(a.Unread() == 0);
	b.send(fa, QStringLiteral("@alice, look!"));
	Settle({ &b });
	Refresh({ &a });
	CHECK(alice_notes == notes_before + 1);
	CHECK(a.Unread() == 1);
	const QVariantMap mention = Entry(a.messages(fb), QStringLiteral("text"), QStringLiteral("@alice, look!"));
	CHECK(mention.value(QStringLiteral("mentionsMe")).toBool());
	CHECK(mention.value(QStringLiteral("html")).toString().contains(QStringLiteral("<font color=\"#b18cff\"><b>@alice</b></font>")));
	CHECK(!Entry(a.messages(fb), QStringLiteral("text"), QStringLiteral("Are you there?")).value(QStringLiteral("mentionsMe")).toBool());
	a.mute(fb, 0);
	CHECK(a.mutedUntil(fb) == 0 && a.Unread() == 2);
	a.mute(fb, -1);
	CHECK(a.mutedUntil(fb) > 1.0e15);
	a.mute(fb, 0);
	a.markRead(fb);
	Settle({ &a });
	// The laptop's message is the first device's own too (deleted by now, as a stand-in)
	CHECK(Entry(a.messages(fb), QStringLiteral("id"), laptop).value(QStringLiteral("mine")).toBool());
	// And the first device's own messages reach the second one
	a.send(fb, QStringLiteral("Back on the desktop"));
	Settle({ &a });
	Refresh({ &a2, &b });
	CHECK(Texts(a2, fb, true).contains(QStringLiteral("Back on the desktop")));
	CHECK(Texts(b, fa, false).contains(QStringLiteral("Back on the desktop")));

	// ---- read again after a restart
	{
		FriendsClient again;
		again.SetServer(server);
		again.SetStorage(dir.filePath(QStringLiteral("a")), QString());
		CHECK(again.Enabled() && again.Fingerprint() == fa);
		CHECK(Entry(again.Friends(), QStringLiteral("fp"), fb).value(QStringLiteral("name")).toString() == QLatin1String("Bob"));
		CHECK(again.messages(fb).size() == a.messages(fb).size());
		CHECK(again.MyState() == QLatin1String("busy"));
		// Gone before it asks the server: the folder is the first device's
	}

	// ---- a file that cannot be read is never written over
	{
		const QString folder = dir.filePath(QStringLiteral("broken"));
		const QString path = QDir(folder).filePath(QStringLiteral("friends.dat"));
		const QString key = QDir(folder).filePath(QStringLiteral("friends.key"));
		const auto read = [&path]() {
			QFile f(path);
			return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
		};
		QString first;
		{
			FriendsClient c;
			c.SetStorage(folder, QString());
			c.SetServer(server);
			c.enable();
			Settle({ &c });
			first = c.Fingerprint();
		}
		const QByteArray before = read();
		CHECK(!first.isEmpty() && !before.isEmpty());
		// The key is out of reach, as with a password store that is locked
		CHECK(QFile::rename(key, key + QStringLiteral(".away")));
		{
			FriendsClient c;
			c.SetStorage(folder, QString());
			c.SetServer(server);
			CHECK(!c.Enabled() && !c.Problem().isEmpty());
			c.SetMyState(QStringLiteral("away"));
			c.SetShowGame(false);
			CHECK(read() == before);
			// It cannot be put aside (names that are taken): nothing is changed, and nothing is on
			const qint64 now = QDateTime::currentSecsSinceEpoch();
			QStringList taken;
			for(qint64 s = now; s < now + 5; s++)
				taken.append(QDir(folder).filePath(QStringLiteral("friends-%1.unreadable").arg(s)));
			for(const QString &name : taken)
				CHECK(QFile::copy(path, name));
			c.enable();
			CHECK(!c.Enabled() && !c.Problem().isEmpty() && read() == before);
			for(const QString &name : taken)
				CHECK(QFile::remove(name));
			// The key is there again: switching on brings the same friends back
			CHECK(QFile::rename(key + QStringLiteral(".away"), key));
			c.enable();
			CHECK(c.Enabled() && c.Fingerprint() == first && c.Problem().isEmpty());
			Settle({ &c });
		}
		// The key is gone for good: a new identity, and the old file stays beside it
		CHECK(QFile::remove(key));
		const QByteArray last = read();
		{
			FriendsClient c;
			c.SetStorage(folder, QString());
			c.SetServer(server);
			c.enable();
			CHECK(c.Enabled() && c.Fingerprint() != first);
			Settle({ &c });
		}
		const QStringList aside = QDir(folder).entryList({ QStringLiteral("friends-*.unreadable") }, QDir::Files);
		CHECK(aside.size() == 1);
		QFile kept(QDir(folder).filePath(aside.value(0)));
		CHECK(kept.open(QIODevice::ReadOnly) && kept.readAll() == last);
	}

	// ---- switched on again while a slow server is still being told of the switch-off: a new start, which stays
	{
		QTcpServer slow;
		CHECK(slow.listen(QHostAddress::LocalHost));
		QObject::connect(&slow, &QTcpServer::newConnection, [&slow]() {
			QTcpSocket *s = slow.nextPendingConnection();
			QTimer::singleShot(700, s, [s]() {
				s->readAll();
				const QByteArray body("{\"v\":1,\"ok\":false,\"code\":\"unknown\"}");
				s->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
					+ QByteArray::number(body.size()) + "\r\n\r\n" + body);
				s->disconnectFromHost();
			});
		});
		const QString folder = dir.filePath(QStringLiteral("again"));
		FriendsClient c;
		c.SetStorage(folder, QString());
		c.SetServer(QStringLiteral("http://127.0.0.1:%1/").arg(slow.serverPort()));
		c.enable();
		Settle({ &c });
		const QString first = c.Fingerprint();
		CHECK(c.Enabled() && !first.isEmpty());
		c.disable();
		Spin(100);
		CHECK(!c.Enabled() && c.Pending() > 0);
		c.enable();
		const QString second = c.Fingerprint();
		CHECK(c.Enabled() && !second.isEmpty() && second != first);
		// The switch-off has its answers now: it takes nothing of the new ones
		CHECK(Settle({ &c }));
		CHECK(c.Enabled() && c.Fingerprint() == second);
		{
			FriendsClient read;
			read.SetStorage(folder, QString());
			CHECK(read.Enabled() && read.Fingerprint() == second);
		}
		CHECK(QDir(folder).entryList({ QStringLiteral("friends-*.unreadable") }, QDir::Files).size() == 1);
		// Switched off and left alone, they are gone, and what is switched on after that is new as well
		c.disable();
		CHECK(Settle({ &c }));
		CHECK(!QFile::exists(QDir(folder).filePath(QStringLiteral("friends.dat"))) && !QFile::exists(QDir(folder).filePath(QStringLiteral("friends.key"))));
		c.enable();
		CHECK(c.Enabled() && c.Fingerprint() != second);
	}

	// ---- a third device of Alice, linked from the first one (no backup file)
	{
		FriendsClient a3;
		a3.SetStorage(dir.filePath(QStringLiteral("a3")), QString());
		a3.SetProfile(QStringLiteral("Alice"), QByteArray());
		a.startLinking();
		Settle({ &a });
		// Shown the new way since links show as controltogether:// (the old scheme still read)
		CHECK(a.LinkText().startsWith(QStringLiteral("controltogether://link/")) || a.LinkText().startsWith(QStringLiteral("psrpt://link/")));
		a3.joinLink(a.LinkText());
		auto wait_for = [](const std::function<bool()> &done) {
			QElapsedTimer t;
			t.start();
			while(!done() && t.elapsed() < 20000)
				Spin(100);
			return done();
		};
		CHECK(wait_for([&]() { return a.LinkState() == QLatin1String("code") && a3.LinkState() == QLatin1String("code"); }));
		CHECK(!a.LinkCodeText().isEmpty() && a.LinkCodeText() == a3.LinkCodeText());
		a.confirmLinking();
		CHECK(wait_for([&]() { return a3.LinkState() == QLatin1String("done"); }));
		CHECK(a.LinkState() == QLatin1String("done"));
		CHECK(a3.Enabled() && a3.Fingerprint() == fa);
		Settle({ &a3, &a });
		Refresh({ &b, &a3 });
		CHECK(Entry(a3.Friends(), QStringLiteral("fp"), fb).value(QStringLiteral("name")).toString() == QLatin1String("Bob"));
		// Three devices on the card now, this one marked
		const QVariantList devices = a3.Devices();
		CHECK(devices.size() == 3);
		int marked = 0;
		QString third;
		for(const QVariant &d : devices)
		{
			if(!d.toMap().value(QStringLiteral("me")).toBool())
				continue;
			marked++;
			third = d.toMap().value(QStringLiteral("id")).toString();
		}
		CHECK(marked == 1);
		b.send(fa, QStringLiteral("Three devices now?"));
		Settle({ &b });
		Refresh({ &a3, &a, &a2 });
		CHECK(Texts(a3, fb, false).contains(QStringLiteral("Three devices now?")));
		a3.disable();
		Settle({ &a3 });
		// It is off the card, which her other devices only ask for again after a while. Taken off their lists as well,
		// they know it at once: the group below needs the one that acts for her to be one that is still there
		for(FriendsClient *device : { &a, &a2 })
		{
			device->removeDevice(third);
			Settle({ device });
			CHECK(device->Devices().size() == 2);
		}
		// A link that was never made leads nowhere
		FriendsClient a4;
		a4.SetStorage(dir.filePath(QStringLiteral("a4")), QString());
		a4.SetServer(server);
		a4.joinLink(QStringLiteral("not a link"));
		CHECK(a4.LinkState() == QLatin1String("failed") && !a4.Enabled());
	}

	// ---- a group: Alice (both devices), Bob, and Carol, who is Alice's friend but not Bob's
	{
		FriendsClient carol;
		carol.SetStorage(dir.filePath(QStringLiteral("carol")), QString());
		carol.SetServer(server);
		carol.SetProfile(QStringLiteral("Carol"), QByteArray());
		carol.enable();
		Settle({ &carol });
		carol.sendRequest(a.Link(), QString());
		Settle({ &carol });
		Refresh({ &a });
		a.accept(carol.Fingerprint());
		Settle({ &a });
		Refresh({ &carol, &a2, &a });
		const QString fcarol = carol.Fingerprint();
		const QString gid = a.createGroup(QStringLiteral("Friday racing"), { fb, fcarol });
		CHECK(!gid.isEmpty() && a.isGroup(gid));
		Settle({ &a });
		// The group to everybody, then everybody's sender keys through its box
		for(int round = 0; round < 3; round++)
			Refresh({ &b, &carol, &a2, &a });
		CHECK(b.isGroup(gid) && carol.isGroup(gid) && a2.isGroup(gid));
		const QVariantMap seen_by_carol = carol.group(gid);
		CHECK(seen_by_carol.value(QStringLiteral("name")).toString() == QLatin1String("Friday racing"));
		CHECK(seen_by_carol.value(QStringLiteral("members")).toList().size() == 3);
		CHECK(!seen_by_carol.value(QStringLiteral("admin")).toBool() && a.group(gid).value(QStringLiteral("admin")).toBool());
		CHECK(Entry(carol.Chats(), QStringLiteral("id"), gid).value(QStringLiteral("kind")).toString() == QLatin1String("group"));

		b.send(gid, QStringLiteral("Hi all"));
		Settle({ &b });
		Refresh({ &a, &a2, &carol });
		// A preview in a group: Carol, who is no friend of Bob, gets it too
		if(!www.isEmpty())
		{
			const QString group_link = QStringLiteral("Track for Friday %1").arg(page.toString());
			b.send(gid, group_link);
			Settle({ &b });
			Refresh({ &carol, &a2 });
			CHECK(Entry(carol.messages(gid), QStringLiteral("text"), group_link).value(QStringLiteral("embed")).toMap()
				.value(QStringLiteral("image")).toString().startsWith(QStringLiteral("data:image/jpeg;base64,")));
			CHECK(Entry(a2.messages(gid), QStringLiteral("text"), group_link).value(QStringLiteral("embed")).toMap()
				.value(QStringLiteral("title")).toString() == QLatin1String("Friday's track"));
		}
		CHECK(Texts(a, gid, false).contains(QStringLiteral("Hi all")));
		CHECK(Texts(a2, gid, false).contains(QStringLiteral("Hi all")));
		CHECK(Texts(carol, gid, false).contains(QStringLiteral("Hi all")));
		// Carol knows Bob only from the group: his name comes with it
		CHECK(Entry(carol.messages(gid), QStringLiteral("text"), QStringLiteral("Hi all")).value(QStringLiteral("name")).toString() == QLatin1String("Bob"));
		carol.send(gid, QStringLiteral("Hey, Carol here"));
		a2.send(gid, QStringLiteral("Alice on the laptop"));
		Settle({ &carol, &a2 });
		Refresh({ &b, &a });
		CHECK(Texts(b, gid, false).contains(QStringLiteral("Hey, Carol here")));
		CHECK(Texts(b, gid, false).contains(QStringLiteral("Alice on the laptop")));
		CHECK(Texts(a, gid, true).contains(QStringLiteral("Alice on the laptop")));
		// Who can be mentioned: the others, Carol's Bob by the name the group gave him
		QStringList carols;
		for(const QVariant &v : carol.mentionable(gid))
			carols.append(v.toMap().value(QStringLiteral("name")).toString());
		carols.sort();
		CHECK(carols == QStringList({ QStringLiteral("Alice"), QStringLiteral("Bob") }));
		// A reply in the group, and one deleted: Carol's copy and Alice's devices follow
		const QString carol_hi = Entry(carol.messages(gid), QStringLiteral("text"), QStringLiteral("Hey, Carol here")).value(QStringLiteral("id")).toString();
		b.send(gid, QStringLiteral("@Carol welcome!"), carol_hi);
		b.send(gid, QStringLiteral("oops, wrong chat"));
		Settle({ &b });
		Refresh({ &carol, &a, &a2 });
		const QVariantMap welcome = Entry(carol.messages(gid), QStringLiteral("text"), QStringLiteral("@Carol welcome!"));
		CHECK(welcome.value(QStringLiteral("mentionsMe")).toBool());
		CHECK(welcome.value(QStringLiteral("replyTo")).toMap().value(QStringLiteral("name")).toString() == QLatin1String("Carol"));
		CHECK(Entry(a.messages(gid), QStringLiteral("text"), QStringLiteral("@Carol welcome!")).value(QStringLiteral("replyTo")).toMap()
			.value(QStringLiteral("text")).toString() == QLatin1String("Hey, Carol here"));
		CHECK(!Entry(a.messages(gid), QStringLiteral("text"), QStringLiteral("@Carol welcome!")).value(QStringLiteral("mentionsMe")).toBool());
		const QString oops = Entry(b.messages(gid), QStringLiteral("text"), QStringLiteral("oops, wrong chat")).value(QStringLiteral("id")).toString();
		b.deleteMessage(gid, oops);
		Settle({ &b });
		Refresh({ &carol, &a, &a2 });
		CHECK(Entry(carol.messages(gid), QStringLiteral("id"), oops).value(QStringLiteral("deleted")).toBool());
		CHECK(Entry(a2.messages(gid), QStringLiteral("id"), oops).value(QStringLiteral("deleted")).toBool());
		CHECK(Entry(carol.Chats(), QStringLiteral("id"), gid).value(QStringLiteral("last")).toString().endsWith(QStringLiteral("Message deleted")));
		// Carol (no friend of Bob) reacts to Bob's "Hi all"
		const QString hi = Entry(carol.messages(gid), QStringLiteral("text"), QStringLiteral("Hi all")).value(QStringLiteral("id")).toString();
		carol.react(gid, hi, QStringLiteral("👍"));
		Settle({ &carol });
		Refresh({ &b });
		CHECK(Entry(b.messages(gid), QStringLiteral("id"), hi).value(QStringLiteral("reactions")).toMap().value(QStringLiteral("👍")).toList()
			== QVariantList({ fcarol }));
		// Bob's "Hi all", read by Alice and Carol
		a.markRead(gid);
		carol.markRead(gid);
		Settle({ &a, &carol });
		Refresh({ &b });
		CHECK(Entry(b.messages(gid), QStringLiteral("text"), QStringLiteral("Hi all")).value(QStringLiteral("readBy")).toInt() == 2);
		// Read receipts off: none sent, none shown
		b.SetReadReceipts(false);
		CHECK(!Entry(b.messages(gid), QStringLiteral("text"), QStringLiteral("Hi all")).contains(QStringLiteral("readBy")));
		b.SetReadReceipts(true);

		// A plan, and answers to it
		const double t1 = static_cast<double>(QDateTime::currentMSecsSinceEpoch() + 3600000);
		b.sendPlan(gid, QStringLiteral("Racing"), { t1, t1 + 3600000 });
		Settle({ &b });
		Refresh({ &a, &carol });
		QString plan;
		for(const QVariant &v : a.messages(gid))
		{
			if(v.toMap().contains(QStringLiteral("plan")))
				plan = v.toMap().value(QStringLiteral("id")).toString();
		}
		CHECK(!plan.isEmpty());
		a.vote(gid, plan, { 2, 1 });
		carol.vote(gid, plan, { 0, 2 });
		Settle({ &a, &carol });
		Refresh({ &b });
		QVariantMap votes;
		for(const QVariant &v : b.messages(gid))
		{
			if(v.toMap().value(QStringLiteral("id")).toString() == plan)
				votes = v.toMap().value(QStringLiteral("votes")).toMap();
		}
		CHECK(votes.value(fa).toList() == QVariantList({ 2, 1 }));
		CHECK(votes.value(fcarol).toList() == QVariantList({ 0, 2 }));

		// Carol taken out and banned: she reads nothing new, and cannot be added again by others
		a.removeFromGroup(gid, fcarol, true);
		Settle({ &a });
		for(int round = 0; round < 2; round++)
			Refresh({ &carol, &b, &a2, &a });
		CHECK(carol.group(gid).value(QStringLiteral("left")).toBool());
		CHECK(b.group(gid).value(QStringLiteral("members")).toList().size() == 2);
		CHECK(b.group(gid).value(QStringLiteral("banned")).toList().size() == 1);
		b.send(gid, QStringLiteral("Only us now"));
		Settle({ &b });
		Refresh({ &carol, &a });
		CHECK(Texts(a, gid, false).contains(QStringLiteral("Only us now")));
		CHECK(!Texts(carol, gid, false).contains(QStringLiteral("Only us now")));

		// Bob leaves: the admin takes him out
		b.leaveGroup(gid);
		Settle({ &b });
		// Until the admin has taken him out (a few rounds: notes in the inboxes come in their own time)
		for(int round = 0; round < 6 && (round < 2 || a.group(gid).value(QStringLiteral("members")).toList().size() != 1); round++)
			Refresh({ &a, &a2, &b });
		CHECK(b.group(gid).value(QStringLiteral("left")).toBool());
		CHECK(a.group(gid).value(QStringLiteral("members")).toList().size() == 1);
	}

	// ---- a new link: the old one leads nowhere, the friends stay; a new friend code with it
	const QString old_link = b.Link();
	const QString old_code = b.FriendCodeText();
	b.newLink();
	Settle({ &b });
	CHECK(b.Link() != old_link);
	CHECK(!b.FriendCodeText().isEmpty() && b.FriendCodeText() != old_code);
	// Asked anew (Alice's second device never looked it up): the server has it no more
	CHECK(LookUp(a2, old_code).error == QLatin1String("Nobody has this friend code. Check the digits with them."));
	CHECK(!LookUp(a, old_code).ok);
	by_code = LookUp(a2, b.FriendCodeText());
	CHECK(by_code.ok && by_code.name == QLatin1String("Bob") && by_code.link == b.Link());
	a.lookUp(old_link);
	Settle({ &a });
	CHECK(!looked);
	a.lookUp(b.Link());
	Settle({ &a });
	CHECK(looked && looked_name == QLatin1String("Bob"));
	Refresh({ &a });
	CHECK(!Entry(a.Friends(), QStringLiteral("fp"), fb).isEmpty());

	// ---- unfriending: gone on both sides, and on Alice's second device
	b.unfriend(fa);
	Settle({ &b });
	Refresh({ &a, &a2 });
	CHECK(b.Friends().isEmpty());
	CHECK(Entry(a.Friends(), QStringLiteral("fp"), fb).isEmpty());
	CHECK(Entry(a2.Friends(), QStringLiteral("fp"), fb).isEmpty());
	// A session no longer counts them as friends
	CHECK(!a.IsFriend(fb) && !b.IsFriend(fa) && b.SessionFriends().empty() && a.FriendName(fb).isEmpty());

	// ---- blocking: a new request comes, Bob blocks, the next one never shows
	a.sendRequest(b.Link(), QStringLiteral("Sorry, again?"));
	Settle({ &a });
	Refresh({ &b });
	CHECK(Entry(b.Requests(), QStringLiteral("fp"), fa).value(QStringLiteral("incoming")).toBool());
	b.block(fa);
	Settle({ &b });
	CHECK(b.Requests().isEmpty());
	a.decline(fb);
	a.sendRequest(b.Link(), QStringLiteral("Please?"));
	Settle({ &a });
	Refresh({ &b });
	CHECK(b.Requests().isEmpty() && b.Friends().isEmpty());

	// ---- a picture on a card is a picture, or nobody sees it: Eve's is a drawing
	{
		const QByteArray svg = "<svg xmlns='http://www.w3.org/2000/svg' width='64' height='64'><rect width='64' height='64' fill='red'/></svg>";
		QByteArray jpeg;
		QBuffer buffer(&jpeg);
		CHECK(buffer.open(QIODevice::WriteOnly));
		QImage face(72, 72, QImage::Format_RGB32);
		face.fill(Qt::red);
		CHECK(face.save(&buffer, "JPEG", 80));
		const QString folder = dir.filePath(QStringLiteral("e"));
		QString fe;
		{
			FriendsClient e;
			e.SetStorage(folder, QString());
			e.SetServer(server);
			e.SetProfile(QStringLiteral("Eve"), svg);
			e.enable();
			Settle({ &e });
			fe = e.Fingerprint();
			// Looked up, asked, accepted: her name each time, and no picture
			QObject here;
			QString picture = QStringLiteral("none said");
			QObject::connect(&a, &FriendsClient::linkLooked, &here, [&](bool, const QString &, const QString &, const QString &avatar, const QString &) { picture = avatar; });
			a.lookUp(e.Link());
			Settle({ &a });
			CHECK(looked && looked_name == QLatin1String("Eve") && picture.isEmpty());
			e.sendRequest(a.Link(), QStringLiteral("Hi"));
			Settle({ &e });
			Refresh({ &a });
			const QVariantMap asks = Entry(a.Requests(), QStringLiteral("fp"), fe);
			CHECK(asks.value(QStringLiteral("name")).toString() == QLatin1String("Eve") && asks.value(QStringLiteral("avatar")).toString().isEmpty());
			a.accept(fe);
			Settle({ &a, &e });
			Refresh({ &e, &a });
			auto shown = [&] { return Entry(a.Friends(), QStringLiteral("fp"), fe).value(QStringLiteral("avatar")).toString(); };
			CHECK(!Entry(a.Friends(), QStringLiteral("fp"), fe).isEmpty() && shown().isEmpty());
			// A real one arrives with her next card
			e.SetProfile(QStringLiteral("Eve"), jpeg);
			Settle({ &e });
			a.lookUp(e.Link());
			Settle({ &a });
			CHECK(picture == QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(jpeg.toBase64()));
		}
		// And one that is kept is looked at when it is read: Alice's picture in Eve's file
		namespace fc = coplay::friends;
		const QByteArray head("PSRPT-FRIENDS 1\n");
		QFile key_file(folder + QStringLiteral("/friends.key")), file(folder + QStringLiteral("/friends.dat"));
		CHECK(key_file.open(QIODevice::ReadOnly) && file.open(QIODevice::ReadWrite));
		const QByteArray key = QByteArray::fromHex(key_file.readAll().trimmed());
		const auto url64 = QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals;
		const QByteArray sealed = QByteArray::fromBase64(file.readAll().mid(head.size()).trimmed(), url64);
		CHECK(key.size() == 32 && sealed.size() > 12);
		const auto *k = reinterpret_cast<const uint8_t *>(key.constData());
		const auto *s = reinterpret_cast<const uint8_t *>(sealed.constData());
		const fc::Bytes label = fc::Label("psrpt friends store");
		fc::Bytes plain, again;
		CHECK(fc::Open(k, s, label, fc::Bytes(s + 12, s + sealed.size()), plain));
		QJsonObject state = QJsonDocument::fromJson(QByteArray(reinterpret_cast<const char *>(plain.data()), static_cast<int>(plain.size()))).object();
		auto keep = [&](const QByteArray &picture) {
			QJsonObject friends = state.value(QStringLiteral("friends")).toObject(), f = friends.value(fa).toObject();
			CHECK(f.value(QStringLiteral("name")).toString() == QLatin1String("Alice"));
			f[QStringLiteral("avatar")] = QString::fromLatin1(picture.toBase64());
			friends[fa] = f;
			state[QStringLiteral("friends")] = friends;
			const QByteArray json = QJsonDocument(state).toJson(QJsonDocument::Compact);
			CHECK(fc::Seal(k, s, label, fc::Bytes(json.begin(), json.end()), again));
			file.resize(0);
			file.seek(0);
			file.write(head + (sealed.left(12) + QByteArray(reinterpret_cast<const char *>(again.data()), static_cast<int>(again.size()))).toBase64(url64));
			file.flush();
			FriendsClient e;
			e.SetStorage(folder, QString());
			const QVariantMap alice = Entry(e.Friends(), QStringLiteral("fp"), fa);
			CHECK(alice.value(QStringLiteral("name")).toString() == QLatin1String("Alice"));
			return alice.value(QStringLiteral("avatar")).toString();
		};
		CHECK(keep(jpeg).startsWith(QStringLiteral("data:image/jpeg;base64,")));
		CHECK(keep(svg).isEmpty());
	}

	// ---- by friend code: Dana adds Alice with the twelve digits only
	{
		FriendsClient d;
		d.SetStorage(dir.filePath(QStringLiteral("d")), QString());
		d.SetServer(server);
		d.SetProfile(QStringLiteral("Dana"), QByteArray());
		d.enable();
		Settle({ &d });
		const Looked alice_by_code = LookUp(d, a.FriendCodeText());
		CHECK(alice_by_code.ok && alice_by_code.name == QLatin1String("Alice") && alice_by_code.fp == fa);
		d.sendRequest(a.FriendCodeText().remove(QLatin1Char(' ')), QStringLiteral("Your code from the stream"));
		Settle({ &d });
		CHECK(Entry(d.Requests(), QStringLiteral("fp"), fa).value(QStringLiteral("name")).toString() == QLatin1String("Alice"));
		Refresh({ &a });
		CHECK(Entry(a.Requests(), QStringLiteral("fp"), d.Fingerprint()).value(QStringLiteral("text")).toString() == QLatin1String("Your code from the stream"));
		a.accept(d.Fingerprint());
		Settle({ &a, &d });
		Refresh({ &d, &a });
		CHECK(Entry(d.Friends(), QStringLiteral("fp"), fa).value(QStringLiteral("name")).toString() == QLatin1String("Alice"));
		CHECK(Entry(a.Friends(), QStringLiteral("fp"), d.Fingerprint()).value(QStringLiteral("name")).toString() == QLatin1String("Dana"));
		// Switched off on her only device: her code goes from the server
		const QString code_d = d.FriendCodeText();
		CHECK(!code_d.isEmpty());
		d.disable();
		Settle({ &d });
		CHECK(LookUp(b, code_d).error == QLatin1String("Nobody has this friend code. Check the digits with them."));
	}

	// ---- off: nothing left in the folder
	a2.disable();
	CHECK(!a2.Enabled() && a2.Friends().isEmpty());
	// Off the card first, then the folder is emptied
	Settle({ &a2 });
	CHECK(!QFile::exists(dir.filePath(QStringLiteral("a2/friends.dat"))));

	KeyOutOfReach(server, dir);
	if(!www.isEmpty())
	{
		CardWithoutAnswer(server, www, dir);
		LateDevices(server, www, dir);
		TakenOff(server, www, dir);
		Paced(server, www, dir);
		GoneTogether(server, www, dir);
	}

	std::printf("%d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
