// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "gamenight.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QImage>
#include <QMetaObject>
#include <QSet>

#include <cmath>

/** How often a picture of the game is taken while it runs (the last few are kept, for a moment's lead). */
static const qint64 kFrameEveryMs = 1000;
/** How often the evening card's picture is taken anew: at the end it is at most this old. */
static const qint64 kGameFrameEveryMs = 5 * 60 * 1000;

GameNight::GameNight(QObject *parent) : QObject(parent)
{
}

void GameNight::start()
{
	highlights = std::make_unique<coplay::Highlights>();
	ring.clear();
	frames.clear();
	game_frame.clear();
	names.clear();
	game_frame_at = 0;
	last_frame_ask = -1000000;
	frame_wanted.storeRelaxed(0);
	clock.restart();
	active = true;
	emit changed();
}

void GameNight::Sample(const std::vector<Seen> &players, const std::vector<coplay::Highlights::Emote> &emotes)
{
	if(!active || !highlights)
		return;
	const qint64 at = clock.elapsed();
	if(at - last_frame_ask >= kFrameEveryMs)
	{
		last_frame_ask = at;
		frame_wanted.storeRelaxed(1);
	}
	std::vector<coplay::Highlights::Player> step;
	for(const Seen &s : players)
	{
		if(!s.name.isEmpty())
			names.insert(s.id, s.name);
		coplay::Highlights::Player p;
		p.id = s.id;
		p.voice = s.voice;
		p.presses = s.presses;
		p.controller = s.controller;
		step.push_back(p);
	}
	const uint32_t id = highlights->Step(static_cast<uint64_t>(at), step, emotes);
	if(id)
		KeepFrame(id, at);
	// Pictures of moments no longer kept go
	QSet<uint32_t> kept;
	for(const auto &m : highlights->Kept())
		kept.insert(m.id);
	for(auto it = frames.begin(); it != frames.end();)
		it = kept.contains(it.key()) ? std::next(it) : frames.erase(it);
}

void GameNight::AddFrame(const QByteArray &jpeg)
{
	// From the frame thread's helper: on this object's thread from here on
	QMetaObject::invokeMethod(this, [this, jpeg]() {
		if(!active || jpeg.isEmpty())
			return;
		const qint64 at = clock.elapsed();
		ring.push_back({ at, jpeg });
		while(ring.size() > 4)
			ring.pop_front();
		if(game_frame.isEmpty() || at - game_frame_at >= kGameFrameEveryMs)
		{
			game_frame = jpeg;
			game_frame_at = at;
		}
	}, Qt::QueuedConnection);
}

void GameNight::KeepFrame(uint32_t id, qint64 at)
{
	// From the last few pictures, the one nearest to the moment's lead before it (a laugh comes after
	// what was funny)
	qint64 lead = 0;
	for(const auto &m : highlights->Kept())
	{
		if(m.id == id)
			lead = coplay::Highlights::LeadMs(m.kind);
	}
	const qint64 want = at - lead;
	const Frame *best = nullptr;
	for(const Frame &f : ring)
	{
		if(!best || std::llabs(f.at - want) < std::llabs(best->at - want))
			best = &f;
	}
	if(best)
		frames.insert(id, best->jpeg);
}

static QString DataUrl(const QByteArray &jpeg)
{
	return jpeg.isEmpty() ? QString() : QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(jpeg.toBase64());
}

QString GameNight::MomentWords(const QString &kind, const QString &name)
{
	const QString who = name.isEmpty() ? tr("Somebody") : name;
	if(kind == QLatin1String("lostIt"))
		return tr("%1 lost it").arg(who);
	if(kind == QLatin1String("bigMoment"))
		return tr("%1's big moment").arg(who);
	if(kind == QLatin1String("joined"))
		return tr("%1 joined the party").arg(who);
	if(kind == QLatin1String("laugh"))
		return tr("Everybody laughed");
	if(kind == QLatin1String("calm"))
		return tr("The calm before the storm");
	if(kind == QLatin1String("rush"))
		return tr("The wildest minute");
	if(kind == QLatin1String("allHands"))
		return tr("All hands on deck");
	if(kind == QLatin1String("gg"))
		return tr("GG all round");
	if(kind == QLatin1String("cheer"))
		return tr("Everybody cheered");
	if(kind == QLatin1String("surprise"))
		return tr("Nobody saw that coming");
	if(kind == QLatin1String("crew"))
		return tr("The whole crew");
	if(kind == QLatin1String("last"))
		return tr("The last round");
	return tr("It got loud");
}

QVariantMap GameNight::finish()
{
	if(!active || !highlights)
		return QVariantMap();
	const qint64 at = clock.elapsed();
	const uint32_t last = highlights->End(static_cast<uint64_t>(at));
	if(last)
		KeepFrame(last, at);
	active = false;
	frame_wanted.storeRelaxed(0);
	// The best three first, then every other moment kept ("More moments")
	QVariantList moments;
	int rank = 0;
	for(const auto &m : highlights->Best(coplay::Highlights::kKept))
	{
		const QByteArray jpeg = frames.value(m.id);
		if(jpeg.isEmpty())
			continue;
		const QString kind = QString::fromLatin1(coplay::Highlights::KindName(m.kind));
		moments.append(QVariantMap{
			{ QStringLiteral("kind"), kind },
			{ QStringLiteral("minute"), static_cast<int>(std::lround(static_cast<double>(m.at_ms) / 60000.0)) },
			{ QStringLiteral("words"), MomentWords(kind, names.value(m.who)) },
			{ QStringLiteral("frame"), DataUrl(jpeg) },
			{ QStringLiteral("rank"), ++rank },
		});
	}
	// The evening in numbers (GameNightCard.qml's third picture), each player with their name
	const coplay::Highlights::Numbers n = highlights->GetNumbers();
	QVariantList curve;
	for(int v : n.curve)
		curve.append(v);
	QVariantList tallies;
	for(const auto &t : n.players)
	{
		tallies.append(QVariantMap{
			{ QStringLiteral("id"), static_cast<int>(t.id) },
			{ QStringLiteral("name"), names.value(t.id) },
			{ QStringLiteral("talkMs"), static_cast<double>(t.talk_ms) },
			{ QStringLiteral("presses"), static_cast<int>(t.presses) },
			{ QStringLiteral("emotes"), static_cast<int>(t.emotes) },
			{ QStringLiteral("loudest"), t.loudest },
		});
	}
	const QVariantMap numbers{
		{ QStringLiteral("lengthMs"), static_cast<double>(n.length_ms) },
		{ QStringLiteral("curve"), curve },
		{ QStringLiteral("laughs"), static_cast<int>(n.laughs) },
		{ QStringLiteral("longestQuietMs"), static_cast<double>(n.longest_quiet_ms) },
		{ QStringLiteral("players"), tallies },
	};
	QVariantMap out{
		{ QStringLiteral("minutes"), static_cast<int>(std::lround(static_cast<double>(at) / 60000.0)) },
		{ QStringLiteral("gameFrame"), DataUrl(game_frame) },
		{ QStringLiteral("moments"), moments },
		{ QStringLiteral("numbers"), numbers },
	};
	ring.clear();
	frames.clear();
	game_frame.clear();
	highlights.reset();
	emit changed();
	return out;
}

void GameNight::discard()
{
	active = false;
	frame_wanted.storeRelaxed(0);
	ring.clear();
	frames.clear();
	game_frame.clear();
	highlights.reset();
	emit changed();
}

bool GameNight::copyPicture(const QVariant &image)
{
	const QImage img = image.value<QImage>();
	QClipboard *clipboard = QGuiApplication::clipboard();
	if(img.isNull() || !clipboard)
		return false;
	clipboard->setImage(img);
	return true;
}
