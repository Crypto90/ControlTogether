// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "sessionautomation.h"
#include "clips.h"
#include "streamsession.h"
#include "shownlink.h"

#include <coplay/protocol.h>

#include <QDateTime>
#include <QJsonArray>

#include <algorithm>

// The words of the interface for what the app keeps as numbers
static const QStringList kModes = { QStringLiteral("together"), QStringLiteral("one-at-a-time"), QStringLiteral("only-me"), QStringLiteral("each-their-own") };
static const QStringList kPolicies = { QStringLiteral("pick-up"), QStringLiteral("host-decides"), QStringLiteral("turns") };
static const QStringList kJoinPolicies = { QStringLiteral("ask"), QStringLiteral("watch-first"), QStringLiteral("open") };

/** The most guests a room can have (with a relay): 15, a room of 16 with the host. */
static constexpr int kMost = static_cast<int>(coplay::kRoomGuests);

static const QString kNoSession = QStringLiteral("no session is shared right now");

QJsonObject SessionAutomation::Invites() const
{
	QJsonObject o;
	auto put = [&o](const char *key, const QString &value) {
		if(!value.isEmpty())
			o.insert(QLatin1String(key), value);
	};
	put("app", session->GetCoPlayInviteShown());
	put("lan", session->GetCoPlayInviteLanShown());
	put("internet", session->GetCoPlayInvitePublicShown());
	put("ipv6", session->GetCoPlayInviteIPv6Shown());
	put("web", session->GetCoPlayInviteWeb());
	return o;
}

QJsonObject SessionAutomation::Status()
{
	if(!session)
		return QJsonObject();
	QJsonObject s;
	const bool hosting = session->IsCoPlayHosting();
	s.insert(QStringLiteral("hosting"), hosting);
	s.insert(QStringLiteral("guest"), session->IsCoPlayGuest());
	if(!hosting)
		return s;
	s.insert(QStringLiteral("title"), session->GetCoPlayRoomTitle());
	s.insert(QStringLiteral("game"), session->GetCoPlayRoomGame());
	s.insert(QStringLiteral("public"), session->GetCoPlayPublic());
	s.insert(QStringLiteral("locked"), session->GetCoPlayLocked());
	s.insert(QStringLiteral("joinPolicy"), kJoinPolicies.value(session->GetCoPlayJoinPolicy(), kJoinPolicies[0]));
	s.insert(QStringLiteral("maxGuests"), session->GetCoPlayMaxGuests());
	s.insert(QStringLiteral("consoleAsleep"), session->GetCoPlayConsoleAsleep());
	s.insert(QStringLiteral("invites"), Invites());
	s.insert(QStringLiteral("mode"), kModes.value(session->GetCoPlayMixMode(), kModes[0]));

	const QVariantMap c = session->GetCoPlayControl();
	QJsonObject control;
	auto slot = [](const QVariant &v) { return v.toInt() < 0 ? QJsonValue(QJsonValue::Null) : QJsonValue(v.toInt()); };
	control.insert(QStringLiteral("policy"), kPolicies.value(c.value(QStringLiteral("policy")).toInt(), kPolicies[0]));
	control.insert(QStringLiteral("holder"), slot(c.value(QStringLiteral("holder"), -1)));
	control.insert(QStringLiteral("next"), slot(c.value(QStringLiteral("next"), -1)));
	const qint64 turn_ms = c.value(QStringLiteral("turnMs")).toLongLong();
	control.insert(QStringLiteral("turnSeconds"), static_cast<qint64>(turn_ms / 1000));
	qint64 left = c.value(QStringLiteral("leftMs")).toLongLong();
	const bool paused = c.value(QStringLiteral("paused")).toBool();
	if(!paused)
		left = std::max<qint64>(0, left - (QDateTime::currentMSecsSinceEpoch() - c.value(QStringLiteral("at")).toLongLong()));
	control.insert(QStringLiteral("leftSeconds"), turn_ms > 0 ? QJsonValue(static_cast<qint64>((left + 999) / 1000)) : QJsonValue(QJsonValue::Null));
	control.insert(QStringLiteral("paused"), paused);
	control.insert(QStringLiteral("mayPass"), c.value(QStringLiteral("mayPass")).toBool());
	control.insert(QStringLiteral("hostTakesTurns"), c.value(QStringLiteral("hostTakesTurns"), true).toBool());
	control.insert(QStringLiteral("skipAbsent"), c.value(QStringLiteral("skipAbsent")).toBool());
	control.insert(QStringLiteral("guestSystemButtons"), !c.value(QStringLiteral("noSystemButtons")).toBool());
	control.insert(QStringLiteral("order"), QJsonArray::fromVariantList(c.value(QStringLiteral("order")).toList()));
	s.insert(QStringLiteral("control"), control);

	QJsonArray players;
	for(const QVariant &entry : session->GetCoPlayPlayers())
	{
		const QVariantMap p = entry.toMap();
		QJsonObject o;
		o.insert(QStringLiteral("slot"), p.value(QStringLiteral("slot")).toInt());
		o.insert(QStringLiteral("name"), p.value(QStringLiteral("name")).toString());
		o.insert(QStringLiteral("host"), p.value(QStringLiteral("host")).toBool());
		o.insert(QStringLiteral("canPlay"), p.value(QStringLiteral("canControl")).toBool());
		o.insert(QStringLiteral("inControl"), p.value(QStringLiteral("inControl")).toBool());
		o.insert(QStringLiteral("web"), p.value(QStringLiteral("web")).toBool());
		o.insert(QStringLiteral("voice"), p.value(QStringLiteral("voice")).toBool());
		o.insert(QStringLiteral("camera"), p.value(QStringLiteral("camera")).toBool());
		o.insert(QStringLiteral("controller"), p.value(QStringLiteral("controller")).toInt() != 0);
		o.insert(QStringLiteral("battery"), p.value(QStringLiteral("battery"), 255).toInt());
		if(p.contains(QStringLiteral("rttMs")))
			o.insert(QStringLiteral("rttMs"), p.value(QStringLiteral("rttMs")).toInt());
		players.append(o);
	}
	s.insert(QStringLiteral("players"), players);

	QJsonArray waiting;
	for(const QVariant &entry : session->GetCoPlayPending())
	{
		const QVariantMap k = entry.toMap();
		QJsonObject o;
		o.insert(QStringLiteral("id"), k.value(QStringLiteral("id")).toString());
		o.insert(QStringLiteral("name"), k.value(QStringLiteral("name")).toString());
		o.insert(QStringLiteral("web"), k.value(QStringLiteral("web")).toBool());
		waiting.append(o);
	}
	s.insert(QStringLiteral("waiting"), waiting);
	return s;
}

/** A whole number in a range, or false. */
static bool Int(const QJsonObject &args, const char *key, int lo, int hi, int &out)
{
	const QJsonValue v = args.value(QLatin1String(key));
	if(!v.isDouble())
		return false;
	const double d = v.toDouble();
	if(d != static_cast<double>(static_cast<int>(d)) || d < lo || d > hi)
		return false;
	out = static_cast<int>(d);
	return true;
}

static bool Bool(const QJsonObject &args, const char *key, bool &out)
{
	const QJsonValue v = args.value(QLatin1String(key));
	if(!v.isBool())
		return false;
	out = v.toBool();
	return true;
}

QString SessionAutomation::Act(const QString &action, const QJsonObject &args, QJsonObject &result)
{
	static const QStringList kActions = { QStringLiteral("lock"), QStringLiteral("join-policy"), QStringLiteral("max-guests"),
		QStringLiteral("new-invite"), QStringLiteral("start-over"), QStringLiteral("mode"), QStringLiteral("control"),
		QStringLiteral("give"), QStringLiteral("next-turn"), QStringLiteral("pause-turns"), QStringLiteral("extend-turn"),
		QStringLiteral("turn-order"), QStringLiteral("can-play"), QStringLiteral("kick"), QStringLiteral("admit"), QStringLiteral("say"),
		QStringLiteral("clip"), QStringLiteral("round-over") };
	if(!kActions.contains(action))
		return QStringLiteral("unknown action");
	if(!session)
		return kNoSession;
	// A clip is the player's own: also as a guest, or without a room
	if(action == QStringLiteral("clip"))
	{
		if(!clips || !clips->wanted())
			return QStringLiteral("clips are switched off (Settings, General)");
		const int seconds = clips->save();
		if(!seconds)
			return QStringLiteral("there is nothing to keep yet, or one was saved a moment ago");
		result.insert(QStringLiteral("seconds"), seconds);
		return QString();
	}
	if(!session->IsCoPlayHosting())
		return QStringLiteral("this computer does not host a shared session right now");

	bool on = false;
	int n = 0;
	if(action == QStringLiteral("lock"))
	{
		if(!Bool(args, "locked", on))
			return QStringLiteral("\"locked\" must be true or false");
		session->SetCoPlayLocked(on);
	}
	else if(action == QStringLiteral("join-policy"))
	{
		const int policy = kJoinPolicies.indexOf(args.value(QStringLiteral("policy")).toString());
		if(policy < 0)
			return QStringLiteral("\"policy\" must be \"ask\", \"watch-first\" or \"open\"");
		session->SetCoPlayJoinPolicy(policy);
	}
	else if(action == QStringLiteral("max-guests"))
	{
		if(!Int(args, "count", 1, kMost, n))
			return QStringLiteral("\"count\" must be 1 to %1").arg(kMost);
		session->SetCoPlayMaxGuests(n);
		if(session->GetCoPlayMaxGuests() != n)
			return QStringLiteral("more than %1 friends need a relay (Host page, Relay)").arg(static_cast<int>(coplay::kRoomGuestsDirect));
	}
	else if(action == QStringLiteral("new-invite"))
	{
		session->coplayNewInvite();
		result.insert(QStringLiteral("invites"), Invites());
	}
	else if(action == QStringLiteral("start-over"))
	{
		session->coplayStartOver();
		result.insert(QStringLiteral("invites"), Invites());
	}
	else if(action == QStringLiteral("mode"))
	{
		const int mode = kModes.indexOf(args.value(QStringLiteral("mode")).toString());
		if(mode < 0)
			return QStringLiteral("\"mode\" must be \"together\", \"one-at-a-time\", \"only-me\" or \"each-their-own\"");
		session->SetCoPlayMixMode(mode);
		if(session->GetCoPlayMixMode() != mode)
			return QStringLiteral("each their own controller only works for a game on this computer");
	}
	else if(action == QStringLiteral("control"))
	{
		QVariantMap choices;
		if(args.contains(QStringLiteral("policy")))
		{
			const int policy = kPolicies.indexOf(args.value(QStringLiteral("policy")).toString());
			if(policy < 0)
				return QStringLiteral("\"policy\" must be \"pick-up\", \"host-decides\" or \"turns\"");
			choices.insert(QStringLiteral("policy"), policy);
		}
		if(args.contains(QStringLiteral("turnMinutes")))
		{
			if(!Int(args, "turnMinutes", 0, 240, n))
				return QStringLiteral("\"turnMinutes\" must be 0 (no clock) to 240");
			choices.insert(QStringLiteral("turnMinutes"), n);
		}
		const char *switches[] = { "mayPass", "hostTakesTurns", "skipAbsent", "guestSystemButtons" };
		for(const char *key : switches)
		{
			if(!args.contains(QLatin1String(key)))
				continue;
			if(!Bool(args, key, on))
				return QStringLiteral("\"%1\" must be true or false").arg(QLatin1String(key));
			choices.insert(QLatin1String(key), on);
		}
		if(choices.isEmpty())
			return QStringLiteral("nothing to change: policy, turnMinutes, mayPass, hostTakesTurns, skipAbsent or guestSystemButtons");
		session->coplaySetControl(choices);
	}
	else if(action == QStringLiteral("give"))
	{
		if(!Int(args, "slot", 0, kMost, n))
			return QStringLiteral("\"slot\" must be a player's place (0 is you)");
		session->coplayGiveControl(n);
	}
	else if(action == QStringLiteral("next-turn"))
		session->coplayEndTurn();
	else if(action == QStringLiteral("round-over"))
	{
		if(!session->GetCoPlayQueue().value(QStringLiteral("on")).toBool())
			return QStringLiteral("the viewer queue is off");
		session->coplayQueueRoundOver();
	}
	else if(action == QStringLiteral("pause-turns"))
	{
		if(!Bool(args, "paused", on))
			return QStringLiteral("\"paused\" must be true or false");
		session->coplayPauseTurns(on);
	}
	else if(action == QStringLiteral("extend-turn"))
	{
		if(!Int(args, "minutes", 1, 240, n))
			return QStringLiteral("\"minutes\" must be 1 to 240");
		session->coplayExtendTurn(n);
	}
	else if(action == QStringLiteral("turn-order"))
	{
		const QJsonArray places = args.value(QStringLiteral("slots")).toArray();
		QVariantList order;
		for(const QJsonValue &v : places)
		{
			const double d = v.toDouble(-1);
			if(!v.isDouble() || d < 0 || d > kMost || d != static_cast<double>(static_cast<int>(d)))
				return QStringLiteral("\"slots\" must be a list of players' places");
			order.append(static_cast<int>(d));
		}
		if(order.isEmpty())
			return QStringLiteral("\"slots\" must be a list of players' places");
		session->coplaySetTurnOrder(order);
	}
	else if(action == QStringLiteral("can-play"))
	{
		if(!Int(args, "slot", 1, kMost, n) || !Bool(args, "allowed", on))
			return QStringLiteral("\"slot\" (a guest's place) and \"allowed\" (true or false) are needed");
		session->coplaySetCanControl(n, on);
	}
	else if(action == QStringLiteral("kick"))
	{
		bool block = false;
		if(!Int(args, "slot", 1, kMost, n))
			return QStringLiteral("\"slot\" must be a guest's place");
		if(args.contains(QStringLiteral("block")) && !Bool(args, "block", block))
			return QStringLiteral("\"block\" must be true or false");
		if(block)
			session->coplayBlock(n);
		else
			session->coplayKick(n);
	}
	else if(action == QStringLiteral("admit"))
	{
		const QString id = args.value(QStringLiteral("id")).toString();
		if(id.isEmpty() || !Bool(args, "allow", on))
			return QStringLiteral("\"id\" (from \"waiting\" in the status) and \"allow\" (true or false) are needed");
		session->coplayAdmit(id, on);
	}
	else if(action == QStringLiteral("say"))
	{
		const QString text = args.value(QStringLiteral("text")).toString().trimmed();
		if(text.isEmpty() || text.toUtf8().size() > 400)
			return QStringLiteral("\"text\" must be 1 to 400 bytes");
		session->coplaySendChat(text);
	}
	return QString();
}
