// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion's side of the app (gui/include/companionhost.h) with a stand-in app and a stand-in WebRTC gateway: this
// test is the page. Who gets in and is known again, what they are told when, and what a press may do.

#include "companionhost.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonDocument>

#include <cstdio>
#include <mutex>

static int failed = 0, checks = 0;
#define CHECK(x) do { checks++; if(!(x)) { failed++; std::printf("  FAILED line %d: %s\n", __LINE__, #x); } } while(0)

/** What a gateway was told to send, by device. */
struct Air
{
	std::mutex mutex;
	coplay::WebGateway::Callbacks callbacks;
	std::map<uint64_t, std::string> open;
	std::map<uint64_t, std::vector<std::string>> got;
	std::vector<uint64_t> closed;
	size_t waiting = 0;
};

class Gateway : public coplay::WebGateway
{
	public:
		explicit Gateway(std::shared_ptr<Air> air) : air(std::move(air)) {}
		void Stop() override {}
		std::array<uint8_t, coplay::kWebFingerprintSize> PeerFingerprint(uint64_t) override { return {}; }
		bool Offer(const coplay::WebOffer &) override { return true; }
		coplay::WebAnswers Answers() override { return {}; }
		bool Send(uint64_t peer, const uint8_t *data, size_t size) override
		{
			std::lock_guard<std::mutex> lock(air->mutex);
			std::string &text = air->open[peer];
			if(data[0] & 1)
				text.clear();
			text.append(reinterpret_cast<const char *>(data + 1), size - 1);
			if(data[0] & 2)
				air->got[peer].push_back(text);
			return true;
		}
		size_t Buffered(uint64_t) override
		{
			std::lock_guard<std::mutex> lock(air->mutex);
			return air->waiting;
		}
		void Close(uint64_t peer) override
		{
			std::lock_guard<std::mutex> lock(air->mutex);
			air->closed.push_back(peer);
		}

		std::string PeerAddress(uint64_t) override { return {}; }

	private:
		std::shared_ptr<Air> air;
};

/** The app, as the test says it is. */
class Stand : public CompanionTarget
{
	public:
		QHash<QString, QJsonValue> parts;
		QHash<QString, QString> pictures;
		QJsonArray chat;
		QStringList can { QStringLiteral("scene"), QStringLiteral("kick"), QStringLiteral("say") };
		QStringList acted, seen;
		int looked = 0;

		QStringList Parts() const override { return { QStringLiteral("live"), QStringLiteral("room") }; }
		QJsonValue Part(const QString &name) override
		{
			looked++;
			return parts.value(name, QJsonValue::Null);
		}
		QStringList Pictures(const QString &see) const override { return see == QLatin1String("shots") ? QStringList { QStringLiteral("shot.wide") } : QStringList(); }
		QString Picture(const QString &name) override { return pictures.value(name); }
		void Seen(const QStringList &see) override { seen = see; }
		QJsonValue Chat() override { return chat; }
		QStringList Can() const override { return can; }
		void Act(const QString &what, const QJsonObject &with, std::function<void(const QString &)> done) override
		{
			acted.append(what + QLatin1Char(' ') + QString::fromUtf8(QJsonDocument(with).toJson(QJsonDocument::Compact)));
			done(what == QLatin1String("kick") ? QStringLiteral("nobody there") : QString());
		}
		QJsonObject App() const override { return { { QStringLiteral("name"), QStringLiteral("Mika's computer") } }; }
};

/** The settings file, the way to the app, and the app's side of it. */
struct Bench
{
	QHash<QString, QVariant> kept;
	std::string meet = "https://meet.test/psrpt_meet.php";
	std::shared_ptr<Air> air = std::make_shared<Air>();
	Stand app;
	std::unique_ptr<CompanionHost> host;
	int started = 0;

	void Start()
	{
		host.reset();
		host = std::make_unique<CompanionHost>(CompanionHost::Keep { [this](const QString &k, const QVariant &unset) { return kept.value(k, unset); },
				[this](const QString &k, const QVariant &v) { kept.insert(k, v); } },
			[this] {
				CompanionHost::Way way;
				way.meet.url = meet;
				way.meet.post = [](const coplay::HttpRequest &, coplay::HttpResponse &, std::string *) { return false; };
				way.page = "https://play.test/";
				return way;
			}, &app, nullptr, [this](const coplay::WebConfig &, const coplay::WebGateway::Callbacks &callbacks) {
				started++;
				air->callbacks = callbacks;
				return std::unique_ptr<coplay::WebGateway>(new Gateway(air));
			});
	}

	static void Wait(int ms)
	{
		QElapsedTimer t;
		t.start();
		while(t.elapsed() < ms)
			QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
	}
	void Say(uint64_t peer, const QByteArray &text)
	{
		QByteArray piece(1, 3);
		piece += text;
		air->callbacks.on_message(peer, reinterpret_cast<const uint8_t *>(piece.constData()), static_cast<size_t>(piece.size()));
	}
	QString shown; // the number on the last page that said Hello()
	/** The way in, with the first known device's id for a token; the app shows that it is the one before it gets the secret. */
	void Hello(uint64_t peer, const QByteArray &how, const QByteArray &with, const QByteArray &name = "Tablet")
	{
		const bool token = how == "token" && !host->devices().isEmpty();
		air->callbacks.on_open(peer);
		Say(peer, "hello\n1\n" + how + "\n" + (token ? host->devices().first().toMap().value(QStringLiteral("id")).toByteArray() : QByteArray())
			+ "\n0123456789abcdef\n" + name + "\ntablet");
		const std::string secret = with.toStdString();
		std::vector<std::string> got = Got(peer);
		if(got == std::vector<std::string> { "app\n" + coplay::CompanionProof(token ? coplay::CompanionTokenMark(secret) : secret, "0123456789abcdef", {}, {}) })
		{
			shown = QString::fromStdString(coplay::CompanionNumber(got[0].substr(4)));
			Say(peer, "secret\n" + with);
		}
		else
		{
			std::lock_guard<std::mutex> lock(air->mutex);
			for(const std::string &text : got)
			{
				if(text.rfind("app\n", 0) != 0) // it knows another secret: a page says no more then
					air->got[peer].push_back(text);
			}
		}
		Wait(20);
	}
	/** The answer to the question there is, 0 is no: once it is not taken for a second click on the one before. */
	void Answer(int rights)
	{
		const QString peer = host->asking().value(QStringLiteral("peer")).toString();
		CHECK(!peer.isEmpty());
		for(int i = 0; i < 100 && host->asking().value(QStringLiteral("peer")).toString() == peer; i++)
		{
			if(rights)
				host->allow(peer, rights);
			else
				host->deny(peer);
			if(host->asking().value(QStringLiteral("peer")).toString() == peer)
				Wait(20);
		}
	}
	QByteArray Code() const
	{
		const QString link = host->link();
		return link.mid(link.indexOf(QLatin1String("?p=")) + 3).toUtf8();
	}
	std::vector<std::string> Got(uint64_t peer)
	{
		std::lock_guard<std::mutex> lock(air->mutex);
		return std::exchange(air->got[peer], {});
	}
	/** The messages since the last call, those of the state by their part's name. */
	QHash<QString, QJsonValue> State(uint64_t peer, QList<QJsonObject> *others = nullptr)
	{
		QHash<QString, QJsonValue> out;
		for(const std::string &text : Got(peer))
		{
			const QJsonObject m = QJsonDocument::fromJson(QByteArray::fromStdString(text)).object();
			if(m.value(QLatin1String("t")).toString() == QLatin1String("set"))
				out.insert(m.value(QLatin1String("name")).toString(), m.value(QLatin1String("value")));
			else if(others && !m.isEmpty())
				others->append(m);
		}
		return out;
	}
	/** In, with these rights; returns its token. */
	QByteArray Pair(uint64_t peer, int rights)
	{
		host->pairing(true);
		Hello(peer, "code", Code());
		Answer(rights);
		const std::vector<std::string> got = Got(peer);
		CHECK(got.size() == 2 && got[0] == "wait");
		const QList<QByteArray> lines = QByteArray::fromStdString(got.empty() ? std::string() : got.back()).split('\n');
		CHECK(lines.size() == 4 && lines[0] == "ok");
		Wait(20);
		host->pairing(false);
		return lines.value(2);
	}
};

static void Pairs()
{
	std::printf("who gets in\n");
	Bench b;
	b.Start();
	// Nothing is asked for while no device is known
	CHECK(b.started == 0 && b.host->problem().isEmpty() && b.host->link().isEmpty() && b.host->devices().isEmpty());
	b.host->pairing(true);
	CHECK(b.started == 1 && b.host->link().startsWith(QLatin1String("https://play.test/companion/#")));
	const QByteArray first = b.Code();
	b.Hello(1, "code", first, "Mika's tablet");
	CHECK(b.host->asking().value(QStringLiteral("name")).toString() == QLatin1String("Mika's tablet"));
	CHECK(b.host->asking().value(QStringLiteral("kind")).toString() == QLatin1String("tablet"));
	CHECK(b.host->asking().value(QStringLiteral("number")).toString() == b.shown);
	// The picture on the screen has a fresh code at once: the first one is used up
	CHECK(b.Code() != first && !b.Code().isEmpty());
	b.Answer(0);
	CHECK(b.host->asking().isEmpty() && b.Got(1) == (std::vector<std::string> { "wait", "no\ndenied" }));
	b.Hello(2, "code", first);
	CHECK(b.Got(2).empty() && b.host->asking().isEmpty()); // the app has another code by now: it cannot show that it knows this one

	const QByteArray token = b.Pair(3, 2);
	CHECK(b.host->here() == 1 && b.host->devices().size() == 1);
	const QVariantMap device = b.host->devices().first().toMap();
	CHECK(device.value(QStringLiteral("here")).toBool() && device.value(QStringLiteral("rights")).toInt() == 2);
	// What is kept lets nobody in
	CHECK(b.kept.value(QStringLiteral("companion/devices")).toByteArray().contains("\"mark\"") && !b.kept.value(QStringLiteral("companion/devices")).toByteArray().contains(token));

	// The app starts again: the device comes by itself, and what it is called and may do stayed
	b.host->rename(device.value(QStringLiteral("id")).toString(), QStringLiteral("Beside the keyboard"));
	const int before = b.started;
	b.Start();
	CHECK(b.started == before + 1);
	b.Hello(4, "token", token);
	CHECK(b.host->here() == 1 && b.host->devices().first().toMap().value(QStringLiteral("name")).toString() == QLatin1String("Beside the keyboard"));
	b.Hello(5, "token", "wrong");
	CHECK(b.host->here() == 1);

	// Switched off nobody is in, and it is not asked for; on again it is
	b.host->setOn(false);
	CHECK(b.host->here() == 0);
	const int off = b.started;
	b.Start();
	CHECK(b.started == off && !b.host->on());
	b.host->setOn(true);
	CHECK(b.started == off + 1);
	b.Hello(6, "token", token);
	CHECK(b.host->here() == 1);
	b.host->forget(device.value(QStringLiteral("id")).toString());
	Bench::Wait(20);
	CHECK(b.host->here() == 0 && b.host->devices().isEmpty());

	// The code left the screen while somebody waits for a word: they still get one, and it arrives before the room ends
	b.host->pairing(true);
	const int run = b.started;
	b.Hello(7, "code", b.Code());
	b.host->pairing(false);
	CHECK(!b.host->asking().isEmpty());
	b.Answer(2);
	Bench::Wait(20);
	CHECK(b.host->here() == 1 && b.started == run);
	b.Got(7);
	b.host->forget(b.host->devices().first().toMap().value(QStringLiteral("id")).toString());
	CHECK(b.Got(7) == std::vector<std::string> { "no\ntoken" });
	b.host->pairing(true);
	CHECK(b.started == run); // it was still open
	b.Hello(8, "code", b.Code());
	b.host->pairing(false);
	b.Answer(0);
	CHECK(b.Got(8) == (std::vector<std::string> { "wait", "no\ndenied" }));
	Bench::Wait(1700);
	b.host->pairing(true);
	CHECK(b.started == run + 1); // it had ended
	b.host->pairing(false);

	// Without a meeting point it says so
	b.meet.clear();
	b.host->Follow();
	CHECK(!b.host->problem().isEmpty());
	b.host->pairing(true);
	CHECK(b.host->link().isEmpty());
}

static void Questions()
{
	std::printf("whom an answer is for\n");
	Bench b;
	b.Start();
	b.host->pairing(true);
	b.Hello(1, "code", b.Code(), "iPhone");
	b.Hello(2, "code", b.Code(), "iPhone"); // somebody else who saw the code
	const QString first = b.host->asking().value(QStringLiteral("peer")).toString();
	CHECK(first == QLatin1String("1") && !b.host->asking().value(QStringLiteral("another")).toBool());
	b.host->allow(QStringLiteral("2"), 3); // not the one who is asked about
	CHECK(b.host->asking().value(QStringLiteral("peer")).toString() == first);
	b.host->allow(first, 3);
	const QVariantMap second = b.host->asking();
	CHECK(second.value(QStringLiteral("peer")).toString() == QLatin1String("2") && second.value(QStringLiteral("another")).toBool());
	// The second click of a double click, on the button that is about the next one now
	b.host->allow(first, 3);
	b.host->allow(QStringLiteral("2"), 3);
	Bench::Wait(30);
	CHECK(b.host->here() == 1 && !b.host->asking().isEmpty());
	b.Answer(0);
	CHECK(b.host->here() == 1 && b.host->devices().size() == 1);
	// It goes away while it is asked about
	b.Hello(3, "code", b.Code());
	CHECK(b.host->asking().value(QStringLiteral("another")).toBool());
	b.air->callbacks.on_closed(3);
	Bench::Wait(20);
	CHECK(b.host->asking().isEmpty());

	// Forgotten in the moment it comes in: it is not here
	const QString id = b.host->devices().first().toMap().value(QStringLiteral("id")).toString();
	const QByteArray token = QByteArray::fromStdString(b.Got(1).at(1)).split('\n').value(2);
	b.air->callbacks.on_closed(1);
	Bench::Wait(20);
	b.air->callbacks.on_open(4);
	b.Say(4, "hello\n1\ntoken\n" + id.toUtf8() + "\n0123456789abcdef\nTablet\ntablet");
	b.Say(4, "secret\n" + token);
	b.host->forget(id);
	Bench::Wait(20);
	CHECK(b.host->here() == 0 && b.host->devices().isEmpty());
}

static void Tells()
{
	std::printf("what they are told\n");
	Bench b;
	b.app.parts.insert(QStringLiteral("room"), QJsonObject { { QStringLiteral("code"), QStringLiteral("K7QF") }, { QStringLiteral("link"), QStringLiteral("https://x") },
		{ QStringLiteral("mode"), QStringLiteral("together") } });
	b.app.chat = { QJsonObject { { QStringLiteral("key"), QStringLiteral("a") }, { QStringLiteral("text"), QStringLiteral("hello") } } };
	b.Start();
	const int none = b.app.looked;
	Bench::Wait(400);
	CHECK(b.app.looked == none); // nobody is there: nothing is looked at
	b.Pair(1, 3);
	b.Pair(2, 2);
	QList<QJsonObject> others;
	b.air->got.clear();
	b.host->setRights(b.host->devices().first().toMap().value(QStringLiteral("id")).toString(), 3);
	Bench::Wait(60);
	QHash<QString, QJsonValue> state = b.State(1, &others);
	CHECK(state.value(QStringLiteral("room")).toObject().value(QLatin1String("code")).toString() == QLatin1String("K7QF"));
	CHECK(state.value(QStringLiteral("app")).toObject().value(QLatin1String("can")).toArray().size() == 3);
	CHECK(state.value(QStringLiteral("app")).toObject().value(QLatin1String("rights")).toInt() == 3);
	// Only once, until something is another
	Bench::Wait(400);
	CHECK(b.State(1).isEmpty() && b.State(2).isEmpty());

	// Who may only work the stream gets neither the invite nor what is not theirs to press
	const QString second = b.host->devices().last().toMap().value(QStringLiteral("id")).toString();
	b.host->setRights(second, 2);
	Bench::Wait(60);
	state = b.State(2, &others);
	CHECK(state.contains(QStringLiteral("room")) && !state.value(QStringLiteral("room")).toObject().contains(QLatin1String("code"))
		&& !state.value(QStringLiteral("room")).toObject().contains(QLatin1String("link")));
	CHECK(state.value(QStringLiteral("app")).toObject().value(QLatin1String("can")).toArray() == (QJsonArray { QStringLiteral("scene"), QStringLiteral("say") }));

	// A part that comes, and one that goes
	b.app.parts.insert(QStringLiteral("live"), QJsonObject { { QStringLiteral("on"), true }, { QStringLiteral("seconds"), 10 } });
	b.app.parts.remove(QStringLiteral("room"));
	b.host->Soon();
	Bench::Wait(80);
	state = b.State(1);
	CHECK(state.value(QStringLiteral("live")).toObject().value(QLatin1String("seconds")).toInt() == 10 && state.value(QStringLiteral("room")).isNull() && state.contains(QStringLiteral("room")));

	// The chat: all of it first, then what is new, other or gone
	others.clear();
	b.app.chat = { QJsonObject { { QStringLiteral("key"), QStringLiteral("b") }, { QStringLiteral("text"), QStringLiteral("hi") } } };
	b.host->Soon();
	Bench::Wait(80);
	b.State(1, &others);
	CHECK(others.size() == 1 && others[0].value(QLatin1String("t")).toString() == QLatin1String("chat") && !others[0].value(QLatin1String("all")).toBool()
		&& others[0].value(QLatin1String("add")).toArray().size() == 1 && others[0].value(QLatin1String("drop")).toArray() == (QJsonArray { QStringLiteral("a") }));

	// Pictures only for who looks, and not while the way is full
	b.app.pictures.insert(QStringLiteral("shot.wide"), QStringLiteral("data:1"));
	Bench::Wait(300);
	CHECK(!b.State(1).contains(QStringLiteral("shot.wide")) && b.app.seen.isEmpty());
	b.Say(1, R"({"t":"see","parts":["shots"]})");
	Bench::Wait(100);
	CHECK(b.app.seen == QStringList { QStringLiteral("shots") } && b.State(1).value(QStringLiteral("shot.wide")).toString() == QLatin1String("data:1"));
	CHECK(!b.State(2).contains(QStringLiteral("shot.wide")));
	b.air->waiting = 200 * 1024;
	b.app.pictures.insert(QStringLiteral("shot.wide"), QStringLiteral("data:2"));
	Bench::Wait(300);
	CHECK(b.State(1).isEmpty());
	b.air->waiting = 0;
	Bench::Wait(300);
	CHECK(b.State(1).value(QStringLiteral("shot.wide")).toString() == QLatin1String("data:2"));
	b.air->callbacks.on_closed(1);
	Bench::Wait(30);
	CHECK(b.app.seen.isEmpty() && b.host->here() == 1);
}

static void Presses()
{
	std::printf("what they may press\n");
	Bench b;
	b.Start();
	b.Pair(1, 2);
	b.Got(1);
	auto press = [&](const char *text) {
		QList<QJsonObject> others;
		b.Say(1, text);
		Bench::Wait(20);
		b.State(1, &others);
		for(const QJsonObject &m : others)
		{
			if(m.value(QLatin1String("t")).toString() == QLatin1String("done"))
				return m;
		}
		return QJsonObject();
	};
	QJsonObject done = press(R"({"t":"do","id":7,"what":"scene","with":{"id":"brb"}})");
	CHECK(done.value(QLatin1String("id")).toInt() == 7 && done.value(QLatin1String("error")).toString().isEmpty());
	CHECK(b.app.acted == QStringList { QStringLiteral("scene {\"id\":\"brb\"}") });
	// Not with these rights, whatever the page says; nor what is not possible now, nor what nobody knows
	CHECK(!press(R"({"t":"do","id":8,"what":"kick","with":{"slot":2}})").value(QLatin1String("error")).toString().isEmpty());
	CHECK(!press(R"({"t":"do","id":9,"what":"end"})").value(QLatin1String("error")).toString().isEmpty());
	CHECK(!press(R"({"t":"do","id":10})").value(QLatin1String("error")).toString().isEmpty());
	CHECK(press("no JSON").isEmpty() && press(R"({"t":"set","name":"app"})").isEmpty());
	CHECK(b.app.acted.size() == 1);
	// More rights count at once
	b.host->setRights(b.host->devices().first().toMap().value(QStringLiteral("id")).toString(), 3);
	CHECK(press(R"({"t":"do","id":11,"what":"kick","with":{"slot":2}})").value(QLatin1String("error")).toString() == QLatin1String("nobody there"));
	CHECK(b.app.acted.size() == 2);
	// Only looking
	b.host->setRights(b.host->devices().first().toMap().value(QStringLiteral("id")).toString(), 1);
	CHECK(!press(R"({"t":"do","id":12,"what":"scene","with":{"id":"brb"}})").value(QLatin1String("error")).toString().isEmpty() && b.app.acted.size() == 2);
	// Everything nobody thought of needs all rights
	CHECK(CompanionHost::Needs(QStringLiteral("something new")) == coplay::CompanionRights::Everything);
	CHECK(CompanionHost::Needs(QStringLiteral("admit")) == coplay::CompanionRights::Everything);
}

static void Clocks()
{
	std::printf("clocks are not told again and again\n");
	auto live = [](int seconds) { return QJsonObject { { QStringLiteral("on"), true }, { QStringLiteral("seconds"), seconds } }; };
	CHECK(!CompanionPartNew(live(10), live(10), 0));
	CHECK(!CompanionPartNew(live(10), live(70), 60000) && !CompanionPartNew(live(10), live(71), 60000));
	CHECK(CompanionPartNew(live(10), live(75), 60000) && CompanionPartNew(live(100), live(0), 3000));
	auto room = [](int left, bool paused, int holder = 1) {
		return QJsonObject { { QStringLiteral("control"), QJsonObject { { QStringLiteral("leftSeconds"), left }, { QStringLiteral("paused"), paused }, { QStringLiteral("holder"), holder } } } };
	};
	CHECK(!CompanionPartNew(room(300, false), room(240, false), 60000));
	CHECK(CompanionPartNew(room(300, false), room(360, false), 60000)); // more time was given
	CHECK(CompanionPartNew(room(300, false), room(299, true), 1000));
	CHECK(!CompanionPartNew(room(3, false), room(0, false), 9000));
	CHECK(CompanionPartNew(room(300, false), room(240, false, 2), 60000));
	const QJsonObject queue { { QStringLiteral("roundLeft"), 250000 } };
	CHECK(!CompanionPartNew(queue, QJsonObject { { QStringLiteral("roundLeft"), 240000 } }, 10000));
	CHECK(CompanionPartNew(queue, QJsonObject { { QStringLiteral("roundLeft"), 250000 }, { QStringLiteral("on"), true } }, 0));
	CHECK(CompanionPartNew(QJsonValue::Null, live(1), 0) && CompanionPartNew(live(1), QJsonValue::Null, 0));
	CHECK(CompanionPartNew(QJsonArray { 1 }, QJsonArray { 1, 2 }, 0));
}

int main(int argc, char **argv)
{
	QCoreApplication application(argc, argv);
	Pairs();
	Questions();
	Tells();
	Presses();
	Clocks();
	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
