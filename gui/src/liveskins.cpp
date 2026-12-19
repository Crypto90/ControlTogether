// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "inbackground.h"
#include "looksfetch.h"
#include "startupmarks.h"
#include "liveskins.h"

#include <coplay/entrances.h>
#include <coplay/nameplates.h>
#include <coplay/protocol.h>
#include <QTimer>
#include "settings.h"
#include "skins.h"
#include "supporterlinks.h"
#include "weeklylook.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrlQuery>

namespace {

QString Folder()
{
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/skins");
}

bool IsId(const QString &id)
{
	static const QRegularExpression re(QStringLiteral("^[a-z0-9][a-z0-9-]{0,39}$"));
	return re.match(id).hasMatch();
}

} // namespace

LiveSkins::LiveSkins(Settings *settings, QObject *parent)
	: QObject(parent), settings(settings), net(new QNetworkAccessManager(this)), shop(new ShopCodes(settings, this))
{
	// Before anyone else hears of a change: the lists are built anew for them (listcache.h)
	connect(this, &LiveSkins::changed, this, [this] {
		skins_cache.Clear();
		plates_cache.Clear();
		entrances_cache.Clear();
		credits_cache.Clear();
	});
	startupmarks::Mark("the skins' shop codes");
	supporter_valid = supporter::Valid(settings->GetSupporterKey());
	startupmarks::Mark("the supporter key");
	proven = supporter::Proven(settings, QStringLiteral("skin"));
	proven_plates = supporter::Proven(settings, QStringLiteral("plate"));
	proven_entrances = supporter::Proven(settings, QStringLiteral("entrance"));
	startupmarks::Mark("the proofs");
	LoadKept();
	// Fresh ownership proofs a moment after the start, and every 6 hours (they last a year)
	proof_timer = new QTimer(this);
	connect(proof_timer, &QTimer::timeout, this, [this]() {
		proof_timer->setInterval(6 * 3600 * 1000);
		RefreshProofs();
	});
	proof_timer->start(20 * 1000);
	// The list (the skins, the looks' nameplates and entrances) a moment after the start, as the emote packs' and the
	// entrances' lists: what shows a nameplate at the start (New this week, the friends list) has it without a page
	// opened first
	QTimer::singleShot(3000, this, &LiveSkins::refresh);
}

QString LiveSkins::FilePath(const QString &id, int version) const
{
	return Folder() + QStringLiteral("/") + id + QStringLiteral("-v") + QString::number(version) + QStringLiteral(".psrptskin");
}

void LiveSkins::LoadKept()
{
	// The list as the server last gave it, and the files: one's own skin works also without the internet
	QFile kept(Folder() + QStringLiteral("/list.json"));
	if(kept.open(QIODevice::ReadOnly))
		list = QJsonDocument::fromJson(kept.readAll()).array().toVariantList();
	// The files (decrypted, their signatures checked) on a thread of their own: on the window's thread they held a Windows
	// computer's start for 3 s (1.3.7). skins::Store is for every thread; a skin chosen for a session reads its file itself
	// (OwnLook), and pictures follow changed() (their store's name comes with the list)
	InBackground<QHash<QString, QVariant>>(this, [] {
		QHash<QString, QVariant> out;
		static const QRegularExpression name_re(QStringLiteral("^([a-z0-9][a-z0-9-]{0,39})-v([0-9]{1,6})\\.psrptskin$"));
		for(const QString &name : QDir(Folder()).entryList({ QStringLiteral("*.psrptskin") }, QDir::Files))
		{
			const QRegularExpressionMatch m = name_re.match(name);
			QFile f(Folder() + QStringLiteral("/") + name);
			if(!m.hasMatch() || f.size() > 64 * 1024 || !f.open(QIODevice::ReadOnly))
				continue;
			const QString store = skins::Store::Instance().Add(f.readAll());
			const int version = m.captured(2).toInt();
			if(!store.isEmpty() && out.value(m.captured(1)).toMap().value(QStringLiteral("version")).toInt() < version)
				out[m.captured(1)] = QVariantMap{ { QStringLiteral("store"), store }, { QStringLiteral("version"), version } };
		}
		return out;
	}, [this](QHash<QString, QVariant> &kept) {
		// One fetched meanwhile is as new or newer
		for(auto it = kept.constBegin(); it != kept.constEnd(); ++it)
		{
			if(stored.value(it.key()).toMap().value(QStringLiteral("version")).toInt() < it.value().toMap().value(QStringLiteral("version")).toInt())
				stored[it.key()] = it.value();
		}
		kept_loaded = true;
		if(!kept.isEmpty())
			emit changed();
		if(list_waits)
			refresh();
	});
}

QVariantList LiveSkins::skins() const
{
	return skins_cache.Get(this, [this] { return BuildSkins(); });
}

QVariantList LiveSkins::BuildSkins() const
{
	QVariantList out;
	for(const QVariant &v : list)
	{
		QVariantMap m = v.toMap();
		const QString id = m.value(QStringLiteral("id")).toString();
		m[QStringLiteral("owned")] = Owned(id);
		m[QStringLiteral("store")] = stored.value(id).toMap().value(QStringLiteral("store")).toString();
		out.append(m);
	}
	return out;
}

bool LiveSkins::Owned(const QString &id) const
{
	// A supporter's (but an earned skin, the skin of an earned look or Kindred, only by its proof), or
	// bought: by its proof, or by the settings' list until proofs are needed
	const bool earned = Earned(id) || earned_skins.contains(id) || id == QLatin1String("kindred");
	return (supporter_valid && !earned) || proven.contains(id) || (!supporter::ProofsNeeded() && settings->GetSkinsOwned().contains(id));
}

bool LiveSkins::Earned(const QString &id) const
{
	for(const QVariant &v : list)
	{
		const QVariantMap m = v.toMap();
		if(m.value(QStringLiteral("id")).toString() == id)
			return m.value(QStringLiteral("earned")).toBool();
	}
	return false;
}

bool LiveSkins::OwnsSkin(Settings *settings, const QString &id, QString *proof, bool earned)
{
	const QString found = supporter::ProofFor(settings, QStringLiteral("skin"), id);
	if(proof)
		*proof = found;
	// An earned skin (Kindred) is never a supporter's by the key alone
	return (!earned && id != QLatin1String("kindred") && supporter::Valid(settings->GetSupporterKey())) || !found.isEmpty()
		|| (!supporter::ProofsNeeded() && settings->GetSkinsOwned().contains(id));
}

void LiveSkins::RefreshProofs()
{
	// Only in a build that knows proofs, and only where something was bought here or for a supporter
	// (the supporter's proof: a guest's Hello carries it instead of the key, docs/supporters.md)
	if(supporter::ProofPublicKey().isEmpty()
		|| (!supporter_valid && settings->GetSkinsOwned().isEmpty() && settings->GetLooksRedeemed().isEmpty() && settings->GetSkinCredits().isEmpty()
			&& proven_plates.isEmpty() && proven_entrances.isEmpty()))
		return;
	shop->Proof(supporter::OwnerToken(settings), supporter_valid ? settings->GetSupporterKey().trimmed() : QString(), [this](const ShopCodes::Answer &a) {
		if(!a.ok)
			return;
		proven = supporter::Proven(settings, QStringLiteral("skin"));
		proven_plates = supporter::Proven(settings, QStringLiteral("plate"));
		proven_entrances = supporter::Proven(settings, QStringLiteral("entrance"));
		emit proofsChanged();
		emit changed();
	});
}

bool LiveSkins::supporter() const
{
	return supporter_valid;
}

QString LiveSkins::mine() const
{
	return settings->GetSkinsMine();
}

void LiveSkins::setMine(const QString &value)
{
	if(value == settings->GetSkinsMine())
		return;
	if(!value.isEmpty() && !value.startsWith(QLatin1String("colour:")) && !value.startsWith(QLatin1String("skin:")))
		return;
	settings->SetSkinsMine(value);
	// The PS5 colour is kept for when a PS4 or Xbox colour is chosen later
	if(value.startsWith(QLatin1String("colour:")))
		settings->SetValue(QStringLiteral("skins/colour_ds"), value.mid(7));
	emit changed();
}

// The PS4's and the Xbox's own colours, as their pictures' folders (padshapes.js PAD_SHAPES)
static const QStringList kDs4Colours = { QStringLiteral("PS4"), QStringLiteral("PS4 (white)"), QStringLiteral("PS4 (blue)"),
	QStringLiteral("PS4 (red)"), QStringLiteral("PS4 (dracula)"), QStringLiteral("PS4 (gold)"),
	QStringLiteral("PS4 (silver)"), QStringLiteral("PS4 (rose gold)"), QStringLiteral("PS4 (midnight blue)"),
	QStringLiteral("PS4 (steel black)"), QStringLiteral("PS4 (titanium blue)"),
	QStringLiteral("PS4 (electric purple)"), QStringLiteral("PS4 (sunset orange)"),
	QStringLiteral("PS4 (green camouflage)"), QStringLiteral("PS4 (crystal)") };
static const QStringList kXbColours = { QStringLiteral("Xbox"), QStringLiteral("Xbox (white)"), QStringLiteral("Xbox (blue)"),
	QStringLiteral("Xbox (dracula)"), QStringLiteral("Xbox (pulse red)"), QStringLiteral("Xbox (shock blue)"),
	QStringLiteral("Xbox (electric volt)"), QStringLiteral("Xbox (deep pink)"),
	QStringLiteral("Xbox (velocity green)"), QStringLiteral("Xbox (astral purple)"),
	QStringLiteral("Xbox (stellar shift)"), QStringLiteral("Xbox (mineral camo)"),
	QStringLiteral("Xbox (arctic camo)"), QStringLiteral("Xbox (elite series 2)"),
	QStringLiteral("Xbox (elite core white)"), QStringLiteral("Xbox (elite core red)"),
	QStringLiteral("Xbox (elite core blue)") };

void LiveSkins::setDemo(bool on)
{
	if(on == demo_on)
		return;
	demo_on = on;
	emit demoChanged();
}

QString LiveSkins::colourDs4() const
{
	const QString v = settings->GetValue(QStringLiteral("skins/colour_ds4")).toString();
	return kDs4Colours.contains(v) ? v : QString();
}

QString LiveSkins::colourXb() const
{
	const QString v = settings->GetValue(QStringLiteral("skins/colour_xb")).toString();
	return kXbColours.contains(v) ? v : QString();
}

QString LiveSkins::colourDs() const
{
	const QString mine_value = settings->GetSkinsMine();
	if(mine_value.startsWith(QLatin1String("colour:")) && colours().contains(mine_value.mid(7)))
		return mine_value.mid(7);
	const QString kept = settings->GetValue(QStringLiteral("skins/colour_ds")).toString();
	return colours().contains(kept) ? kept : QStringLiteral("PS5");
}

void LiveSkins::setColourDs4(const QString &folder)
{
	const QString clean = kDs4Colours.contains(folder) ? folder : QString();
	settings->SetValue(QStringLiteral("skins/colour_ds4"), clean);
	// Choosing a colour makes the look a free colour, as in CryptoPad
	if(!clean.isEmpty() && !settings->GetSkinsMine().startsWith(QLatin1String("colour:")))
		settings->SetSkinsMine(QStringLiteral("colour:") + colourDs());
	emit changed();
}

void LiveSkins::setColourXb(const QString &folder)
{
	const QString clean = kXbColours.contains(folder) ? folder : QString();
	settings->SetValue(QStringLiteral("skins/colour_xb"), clean);
	if(!clean.isEmpty() && !settings->GetSkinsMine().startsWith(QLatin1String("colour:")))
		settings->SetSkinsMine(QStringLiteral("colour:") + colourDs());
	emit changed();
}

QString LiveSkins::shape() const
{
	const QString value = settings->GetSkinsShape();
	return value == QLatin1String("ds") || value == QLatin1String("ds4") || value == QLatin1String("xb") ? value : QString();
}

void LiveSkins::setShape(const QString &value)
{
	const QString clean = value == QLatin1String("ds") || value == QLatin1String("ds4") || value == QLatin1String("xb") ? value : QString();
	if(clean == shape())
		return;
	settings->SetSkinsShape(clean);
	emit changed();
}

QString LiveSkins::plate() const
{
	const QString id = settings->GetSkinsPlate();
	return coplay::NameplateIdForm(id.toStdString()) && PlateOwned(id) ? id : QString();
}

void LiveSkins::setPlate(const QString &value)
{
	// Only one's own; "" takes it off
	if(!value.isEmpty() && (!coplay::NameplateIdForm(value.toStdString()) || !PlateOwned(value)))
		return;
	if(value == settings->GetSkinsPlate())
		return;
	settings->SetSkinsPlate(value);
	emit changed();
}

bool LiveSkins::emotePackOwned(const QString &pack) const
{
	if(pack.isEmpty() || !coplay::ValidEmotePack(pack.toStdString()))
		return false;
	if(pack == QLatin1String(coplay::kFreeEmotePack))
		return true;
	if(supporter_valid && !coplay::EmotePackEarned(pack.toStdString()))
		return true;
	return supporter::Proven(settings, QStringLiteral("emote")).contains(pack);
}

bool LiveSkins::PlateEarned(const QString &id) const
{
	if(!coplay::NameplateSold(id.toStdString()))
		return true;
	for(const QVariant &v : served_plates)
	{
		const QVariantMap p = v.toMap();
		if(p.value(QStringLiteral("id")).toString() == id)
			return p.value(QStringLiteral("earned")).toBool();
	}
	return false;
}

bool LiveSkins::PlateOwned(const QString &id) const
{
	// A supporter has every one sold; an earned one (Kindred) only by its proof
	return (supporter_valid && !PlateEarned(id)) || proven_plates.contains(id);
}

QVariantList LiveSkins::plates() const
{
	return plates_cache.Get(this, [this] { return BuildPlates(); });
}

QVariantList LiveSkins::BuildPlates() const
{
	QVariantList out;
	// The apps' own, then the looks' own the server lists (only those out, with their looks)
	QStringList ids;
	for(const char *id : coplay::kNameplateIds)
		ids.append(QString::fromLatin1(id));
	// The server lists the apps' own too: each once (Your style showed them twice, 1.3.0 to 1.3.5)
	for(const QVariant &v : served_plates)
	{
		const QString id = v.toMap().value(QStringLiteral("id")).toString();
		if(!id.isEmpty() && !ids.contains(id))
			ids.append(id);
	}
	for(const QString &name : ids)
	{
		const std::string id = name.toStdString();
		out.append(QVariantMap{ { QStringLiteral("id"), name }, { QStringLiteral("owned"), PlateOwned(name) },
			{ QStringLiteral("sold"), !PlateEarned(name) } });
	}
	return out;
}

QString LiveSkins::OwnPlate(Settings *settings, QString *proof)
{
	const QString id = settings->GetSkinsPlate();
	if(!coplay::NameplateIdForm(id.toStdString()))
		return QString();
	const QString found = supporter::ProofFor(settings, QStringLiteral("plate"), id);
	if(proof)
		*proof = found;
	return (supporter::Valid(settings->GetSupporterKey()) && coplay::NameplateSold(id.toStdString())) || !found.isEmpty() ? id : QString();
}

QString LiveSkins::entrance() const
{
	const QString id = settings->GetSkinsEntrance();
	return coplay::EntranceIdForm(id.toStdString()) && entranceOwned(id) ? id : QString();
}

void LiveSkins::setEntrance(const QString &id)
{
	// Only one's own; "" (or Pop in's own id) takes it off
	const QString value = id == QLatin1String(coplay::kFreeEntranceId) ? QString() : id;
	if(!value.isEmpty() && (!coplay::EntranceIdForm(value.toStdString()) || !entranceOwned(value)))
		return;
	if(value == settings->GetSkinsEntrance())
		return;
	settings->SetSkinsEntrance(value);
	emit changed();
}

bool LiveSkins::EntranceEarned(const QString &id) const
{
	if(!coplay::EntranceSold(id.toStdString()))
		return true;
	for(const QVariant &v : served_entrances)
	{
		const QVariantMap e = v.toMap();
		if(e.value(QStringLiteral("id")).toString() == id)
			return e.value(QStringLiteral("earned")).toBool();
	}
	return false;
}

bool LiveSkins::entranceOwned(const QString &id) const
{
	// Pop in is everybody's; a supporter has every one sold; an earned one (Kindred) only by its proof
	if(id.isEmpty() || id == QLatin1String(coplay::kFreeEntranceId))
		return true;
	return (supporter_valid && !EntranceEarned(id)) || proven_entrances.contains(id);
}

QVariantList LiveSkins::entrances() const
{
	return entrances_cache.Get(this, [this] { return BuildEntrances(); });
}

QVariantList LiveSkins::BuildEntrances() const
{
	QVariantList out;
	// The apps' own, then the looks' own the server lists (only those out, with their looks)
	QStringList ids;
	for(const char *id : coplay::kEntranceIds)
		ids.append(QString::fromLatin1(id));
	QHash<QString, QVariantMap> served;
	for(const QVariant &v : served_entrances)
	{
		const QVariantMap e = v.toMap();
		const QString id = e.value(QStringLiteral("id")).toString();
		served.insert(id, e);
		if(!ids.contains(id))
			ids.append(id);
	}
	// One bought before the list came (or of a look no longer listed) is still one's own to wear
	for(const QString &id : proven_entrances)
	{
		if(!ids.contains(id) && coplay::EntranceIdForm(id.toStdString()))
			ids.append(id);
	}
	for(const QString &id : ids)
	{
		const QVariantMap e = served.value(id);
		out.append(QVariantMap{ { QStringLiteral("id"), id }, { QStringLiteral("owned"), entranceOwned(id) },
			{ QStringLiteral("sold"), !EntranceEarned(id) }, { QStringLiteral("look"), e.value(QStringLiteral("look")).toString() },
			{ QStringLiteral("kofi"), e.value(QStringLiteral("kofi")).toString() }, { QStringLiteral("name"), e.value(QStringLiteral("name")).toString() },
			{ QStringLiteral("earned"), e.value(QStringLiteral("earned")).toBool() } });
	}
	return out;
}

QString LiveSkins::OwnEntrance(Settings *settings, QString *proof)
{
	const QString id = settings->GetSkinsEntrance();
	if(!coplay::EntranceIdForm(id.toStdString()))
		return QString();
	const QString found = supporter::ProofFor(settings, QStringLiteral("entrance"), id);
	if(proof)
		*proof = found;
	return (supporter::Valid(settings->GetSupporterKey()) && coplay::EntranceSold(id.toStdString())) || !found.isEmpty() ? id : QString();
}

int LiveSkins::OwnShapeKind(Settings *settings)
{
	const QString value = settings->GetSkinsShape();
	return value == QLatin1String("ds") ? 1 : value == QLatin1String("xb") ? 2 : value == QLatin1String("ds4") ? 4 : 0;
}

QVariantMap LiveSkins::shown() const
{
	const QString mine_value = settings->GetSkinsMine();
	if(mine_value.startsWith(QLatin1String("colour:")))
		return { { QStringLiteral("kind"), QStringLiteral("colour") }, { QStringLiteral("colour"), mine_value.mid(7) },
			{ QStringLiteral("colourDs4"), colourDs4() }, { QStringLiteral("colourXb"), colourXb() } };
	if(mine_value.startsWith(QLatin1String("skin:")))
	{
		const QString id = mine_value.mid(5);
		const QString store = stored.value(id).toMap().value(QStringLiteral("store")).toString();
		// A skin that came only with a membership falls back once the membership has ended
		if(Owned(id) && !store.isEmpty())
			return { { QStringLiteral("kind"), QStringLiteral("skin") }, { QStringLiteral("skin"), id }, { QStringLiteral("store"), store } };
	}
	return { { QStringLiteral("kind"), QStringLiteral("none") } };
}

int LiveSkins::OwnLook(Settings *settings, QString *colour, QByteArray *file, QString *colour_ds4, QString *colour_xb, QString *proof)
{
	const QString mine_value = settings->GetSkinsMine();
	if(mine_value.startsWith(QLatin1String("colour:")))
	{
		if(colour)
			*colour = mine_value.mid(7);
		// The PS4's and the Xbox's own (coplay::LookKind::Colours, 3), where one is chosen
		const QString ds4 = settings->GetValue(QStringLiteral("skins/colour_ds4")).toString();
		const QString xb = settings->GetValue(QStringLiteral("skins/colour_xb")).toString();
		const QString own_ds4 = kDs4Colours.contains(ds4) ? ds4 : QString();
		const QString own_xb = kXbColours.contains(xb) ? xb : QString();
		if(colour_ds4)
			*colour_ds4 = own_ds4;
		if(colour_xb)
			*colour_xb = own_xb;
		return own_ds4.isEmpty() && own_xb.isEmpty() ? 1 : 3;
	}
	if(!mine_value.startsWith(QLatin1String("skin:")))
		return 0;
	const QString id = mine_value.mid(5);
	if(!IsId(id))
		return 0;
	const QStringList kept = QDir(Folder()).entryList({ id + QStringLiteral("-v*.psrptskin") }, QDir::Files, QDir::Name);
	if(kept.isEmpty())
		return 0;
	QFile f(Folder() + QStringLiteral("/") + kept.last());
	if(f.size() > 64 * 1024 || !f.open(QIODevice::ReadOnly))
		return 0;
	const QByteArray bytes = f.readAll();
	const QString store = skins::Store::Instance().Add(bytes);
	// Whether it is an earned skin (Kindred) says the signed file itself: then only its proof counts
	if(store.isEmpty() || !OwnsSkin(settings, id, proof, skins::Store::Instance().Skin(store).value(QStringLiteral("earned")).toBool()))
		return 0;
	if(file)
		*file = bytes;
	return 2;
}

QVariantMap LiveSkins::OwnPad(Settings *settings, QString *proof)
{
	QString colour, colour_ds4, colour_xb, own_proof;
	const int look = OwnLook(settings, &colour, nullptr, &colour_ds4, &colour_xb, &own_proof);
	QString shape = settings->GetSkinsShape();
	if(shape != QLatin1String("ds") && shape != QLatin1String("ds4") && shape != QLatin1String("xb"))
		shape = !colour_xb.isEmpty() && colour_ds4.isEmpty() ? QStringLiteral("xb")
			: !colour_ds4.isEmpty() && colour_xb.isEmpty() ? QStringLiteral("ds4") : QStringLiteral("ds");
	if(look == 2)
	{
		if(proof)
			*proof = own_proof;
		return { { QStringLiteral("kind"), QStringLiteral("skin") }, { QStringLiteral("id"), settings->GetSkinsMine().mid(5) },
			{ QStringLiteral("shape"), shape } };
	}
	if(look == 1 || look == 3)
		return { { QStringLiteral("kind"), QStringLiteral("colour") }, { QStringLiteral("colour"), colour },
			{ QStringLiteral("own"), shape == QLatin1String("xb") ? colour_xb : shape == QLatin1String("ds4") ? colour_ds4 : QString() },
			{ QStringLiteral("shape"), shape } };
	return QVariantMap();
}

int LiveSkins::OwnLookKind() const
{
	const QString kind = shown().value(QStringLiteral("kind")).toString();
	return kind == QLatin1String("skin") ? 2 : kind == QLatin1String("colour") ? 1 : 0;
}

QString LiveSkins::OwnColour() const
{
	return shown().value(QStringLiteral("colour")).toString();
}

QByteArray LiveSkins::OwnSkinFile() const
{
	const QString store = shown().value(QStringLiteral("store")).toString();
	return store.isEmpty() ? QByteArray() : skins::Store::Instance().File(store);
}

QStringList LiveSkins::colours() const
{
	return { QStringLiteral("PS5"), QStringLiteral("PS5 (30th anniversary)"), QStringLiteral("PS5 (black)"), QStringLiteral("PS5 (chroma indigo)"),
		QStringLiteral("PS5 (chroma pearl)"), QStringLiteral("PS5 (chroma teal)"), QStringLiteral("PS5 (cobalt blue)"), QStringLiteral("PS5 (cosmic red)"),
		QStringLiteral("PS5 (galactic purple)"), QStringLiteral("PS5 (gray camouflage)"), QStringLiteral("PS5 (nova pink)"),
		QStringLiteral("PS5 (starlight blue)"), QStringLiteral("PS5 (sterling silver)"), QStringLiteral("PS5 (volcanic red)") };
}

QVariantList LiveSkins::credits() const
{
	return credits_cache.Get(this, [this] { return BuildCredits(); });
}

QVariantList LiveSkins::BuildCredits() const
{
	QVariantList out;
	const QVariantMap codes = settings->GetSkinCredits();
	for(auto it = codes.constBegin(); it != codes.constEnd(); ++it)
	{
		if(it.value().toInt() > 0)
			out.append(QVariantMap{ { QStringLiteral("code"), it.key().right(4) }, { QStringLiteral("left"), it.value().toInt() } });
	}
	return out;
}

QVariantMap LiveSkins::describe(const QString &store) const
{
	return skins::Store::Instance().Describe(store);
}

void LiveSkins::CheckSupporter()
{
	proven = supporter::Proven(settings, QStringLiteral("skin"));
	proven_plates = supporter::Proven(settings, QStringLiteral("plate"));
	proven_entrances = supporter::Proven(settings, QStringLiteral("entrance"));
	const bool valid = supporter::Valid(settings->GetSupporterKey());
	if(valid == supporter_valid)
		return;
	supporter_valid = valid;
	// A new key: its supporter's proof now, for the next session's heart
	if(valid)
		QTimer::singleShot(0, this, [this]() { RefreshProofs(); });
	emit changed();
}

void LiveSkins::refresh()
{
	// The list is compared with the kept files: before they are read, every skin would come again
	if(!kept_loaded)
	{
		list_waits = true;
		return;
	}
	list_waits = false;
	CheckSupporter();
	QUrl url(supporter::LooksUrl());
	url.setQuery(QStringLiteral("v=1"));
	QNetworkRequest request(url);
	request.setTransferTimeout(20000);
	fetching++;
	problem_text.clear();
	emit changed();
	looksfetch::Get(net, request, this, [this](QNetworkReply *reply) {
		reply->deleteLater();
		fetching--;
		const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
		if(reply->error() != QNetworkReply::NoError || !o.value(QStringLiteral("ok")).toBool())
		{
			problem_text = tr("The skins could not be fetched: %1").arg(reply->error() != QNetworkReply::NoError ? reply->errorString() : o.value(QStringLiteral("error")).toString());
			list_retry.Failed("The skins' list", problem_text);
			emit changed();
			return;
		}
		list_retry.Succeeded();
		// "kofi": the code of an item in the Ko-fi shop (ko-fi.com/s/<code>), once the server has one: a
		// skin's own, and for a look's skin its look's too (the look's item sells both together)
		static const QRegularExpression kofi_re(QStringLiteral("^[a-z0-9]{1,40}$"));
		const auto kofiOf = [](const QJsonObject &item) {
			const QString kofi = item.value(QStringLiteral("kofi")).toString().toLower();
			return kofi_re.match(kofi).hasMatch() ? kofi : QString();
		};
		QHash<QString, QJsonObject> looks;
		// The looks' own nameplates (out with their looks): drawn by the app from these data
		QVariantList plates;
		for(const QJsonValue &v : o.value(QStringLiteral("plates")).toArray())
		{
			const QJsonObject p = v.toObject();
			if(coplay::NameplateIdForm(p.value(QStringLiteral("id")).toString().toStdString()))
				plates.append(p.toVariantMap());
		}
		if(plates != served_plates)
		{
			served_plates = plates;
			plates_rev++;
		}
		// The entrances out (docs/entrances.md): the apps' own and the looks' own, to choose from
		served_entrances.clear();
		for(const QJsonValue &v : o.value(QStringLiteral("entrances")).toArray())
		{
			const QJsonObject e = v.toObject();
			const QString id = e.value(QStringLiteral("id")).toString();
			if(!coplay::EntranceIdForm(id.toStdString()))
				continue;
			const QString look = e.value(QStringLiteral("look")).toString();
			served_entrances.append(QVariantMap{ { QStringLiteral("id"), id }, { QStringLiteral("look"), IsId(look) ? look : QString() },
				{ QStringLiteral("earned"), e.value(QStringLiteral("earned")).toBool() }, { QStringLiteral("kofi"), kofiOf(e) },
				{ QStringLiteral("name"), e.value(QStringLiteral("name")).toString().left(60) } });
		}
		for(const QJsonValue &v : o.value(QStringLiteral("looks")).toArray())
			looks.insert(v.toObject().value(QStringLiteral("id")).toString(), v.toObject());
		earned_skins.clear();
		for(const QJsonValue &v : o.value(QStringLiteral("skins")).toArray())
		{
			const QString look = v.toObject().value(QStringLiteral("look")).toString();
			if(looks.value(look).value(QStringLiteral("earned")).toBool())
				earned_skins.insert(v.toObject().value(QStringLiteral("id")).toString());
		}
		// Matching skins come in sets (docs/controller-skins.md): a set's item gives a code for each
		// friend (two or four), every code the whole set
		QHash<QString, QJsonObject> sets;
		for(const QJsonValue &v : o.value(QStringLiteral("sets")).toArray())
		{
			const QJsonObject set = v.toObject();
			const int of = set.value(QStringLiteral("of")).toInt();
			if(IsId(set.value(QStringLiteral("id")).toString()) && (of == 2 || of == 4))
				sets.insert(set.value(QStringLiteral("id")).toString(), set);
		}
		member_list = o.value(QStringLiteral("memberships")).toArray().toVariantList();
		// Only what the server lists is out: a look's skin comes with its look, never before
		QVariantList fresh;
		QJsonArray keep;
		for(const QJsonValue &v : o.value(QStringLiteral("skins")).toArray())
		{
			const QJsonObject s = v.toObject();
			const QString id = s.value(QStringLiteral("id")).toString();
			if(!IsId(id))
				continue;
			const QString look = s.value(QStringLiteral("look")).toString();
			const QJsonObject of_look = looks.value(look);
			QJsonObject line{ { QStringLiteral("id"), id }, { QStringLiteral("name"), s.value(QStringLiteral("name")).toString(id).left(60) },
				{ QStringLiteral("family"), s.value(QStringLiteral("family")).toString() }, { QStringLiteral("look"), look },
				{ QStringLiteral("version"), std::max(1, s.value(QStringLiteral("version")).toInt(1)) },
				{ QStringLiteral("kofi"), kofiOf(s) }, { QStringLiteral("lookKofi"), kofiOf(of_look) },
				{ QStringLiteral("lookName"), of_look.value(QStringLiteral("name")).toString().left(60) } };
			// Earned, never sold (the Kindred set): the page says how to earn it
			if(s.value(QStringLiteral("earned")).toBool())
				line.insert(QStringLiteral("earned"), true);
			const QJsonObject of_set = sets.value(s.value(QStringLiteral("set")).toString());
			if(!of_set.isEmpty())
			{
				line.insert(QStringLiteral("set"), of_set.value(QStringLiteral("id")).toString());
				line.insert(QStringLiteral("setName"), of_set.value(QStringLiteral("name")).toString().left(60));
				line.insert(QStringLiteral("setOf"), of_set.value(QStringLiteral("of")).toInt());
				line.insert(QStringLiteral("setKofi"), kofiOf(of_set));
				line.insert(QStringLiteral("setAbout"), of_set.value(QStringLiteral("about")).toString().left(240));
			}
			keep.append(line);
			fresh.append(line.toVariantMap());
		}
		list = fresh;
		// The skin of next week's look: its tease and the look's day and hint, nothing that names it
		const weeklylook::Answer answer = weeklylook::Parse(o, QDateTime::currentDateTimeUtc().date());
		const QByteArray picture = weeklylook::TeasePicture(weeklylook::Tease(answer.next.value(QStringLiteral("skinTease")).toByteArray()));
		next_skin.clear();
		if(!picture.isEmpty())
			next_skin = QVariantMap{ { QStringLiteral("from"), answer.next.value(QStringLiteral("from")) }, { QStringLiteral("hint"), answer.next.value(QStringLiteral("hint")) },
				{ QStringLiteral("tease"), QStringLiteral("data:image/png;base64,") + QString::fromLatin1(picture.toBase64()) } };
		QDir().mkpath(Folder());
		QSaveFile kept(Folder() + QStringLiteral("/list.json"));
		if(kept.open(QIODevice::WriteOnly))
		{
			kept.write(QJsonDocument(keep).toJson(QJsonDocument::Compact));
			kept.commit();
		}
		for(const QVariant &v : list)
		{
			const QVariantMap m = v.toMap();
			const QString id = m.value(QStringLiteral("id")).toString();
			const int version = m.value(QStringLiteral("version")).toInt();
			if(stored.value(id).toMap().value(QStringLiteral("version")).toInt() != version)
				Fetch(id, version);
		}
		emit changed();
	});
	// What the codes with credits hold now: another of one's computers may have chosen meanwhile
	const QVariantMap codes = settings->GetSkinCredits();
	for(auto it = codes.constBegin(); it != codes.constEnd(); ++it)
	{
		const QString code = it.key();
		shop->Redeem(code, supporter::OwnerToken(settings), [this, code](const ShopCodes::Answer &a) {
			if(a.ok)
				TakeCode(code, a.skins, a.skin_credits);
		});
	}
}

QVariantMap LiveSkins::nextSkin() const
{
	// As the Look page tells the look (LiveScenes::nextLook): out by now, the list has the skin
	const QDate day = weeklylook::Day(next_skin.value(QStringLiteral("from")).toString());
	const QDateTime now = QDateTime::currentDateTime();
	if(!day.isValid() || day <= now.toUTC().date())
		return QVariantMap();
	const QLocale locale = weeklylook::Locale();
	const weeklylook::Countdown left = weeklylook::Until(day, now);
	QVariantMap m = next_skin;
	m[QStringLiteral("day")] = weeklylook::ShortDay(day, locale);
	m[QStringLiteral("date")] = weeklylook::LongDay(day, locale);
	m[QStringLiteral("weekday")] = locale.dayName(day.dayOfWeek());
	m[QStringLiteral("days")] = left.days;
	m[QStringLiteral("when")] = left.when == weeklylook::When::Today ? tr("today")
		: left.when == weeklylook::When::Tomorrow ? tr("tomorrow") : tr("in %1 days").arg(left.days);
	return m;
}

void LiveSkins::Fetch(const QString &id, int version)
{
	QUrl url(supporter::LooksUrl());
	QUrlQuery q;
	q.addQueryItem(QStringLiteral("v"), QStringLiteral("1"));
	q.addQueryItem(QStringLiteral("skin"), id);
	url.setQuery(q);
	QNetworkRequest request(url);
	request.setTransferTimeout(20000);
	fetching++;
	looksfetch::Get(net, request, this, [this, id, version](QNetworkReply *reply) {
		reply->deleteLater();
		fetching--;
		const QByteArray file = reply->read(64 * 1024);
		QString why;
		const QString store = reply->error() == QNetworkReply::NoError ? skins::Store::Instance().Add(file, &why) : QString();
		if(!store.isEmpty())
		{
			QDir().mkpath(Folder());
			for(const QString &old : QDir(Folder()).entryList({ id + QStringLiteral("-v*.psrptskin") }, QDir::Files))
				QFile::remove(Folder() + QStringLiteral("/") + old);
			QSaveFile f(FilePath(id, version));
			if(f.open(QIODevice::WriteOnly))
			{
				f.write(file);
				f.commit();
			}
			stored[id] = QVariantMap{ { QStringLiteral("store"), store }, { QStringLiteral("version"), version } };
		}
		else if(problem_text.isEmpty())
			problem_text = tr("A skin could not be fetched: %1").arg(why.isEmpty() ? reply->errorString() : why);
		emit changed();
	});
}

void LiveSkins::TakeCode(const QString &code, const QStringList &got, int credits)
{
	proven = supporter::Proven(settings, QStringLiteral("skin"));
	proven_plates = supporter::Proven(settings, QStringLiteral("plate"));
	proven_entrances = supporter::Proven(settings, QStringLiteral("entrance"));
	QStringList owned = settings->GetSkinsOwned();
	bool changed_any = false;
	for(const QString &id : got)
	{
		if(IsId(id) && !owned.contains(id))
		{
			owned.append(id);
			changed_any = true;
		}
	}
	if(changed_any)
		settings->SetSkinsOwned(owned);
	QVariantMap codes = settings->GetSkinCredits();
	if(credits > 0)
		codes[code] = credits;
	else
		codes.remove(code);
	if(codes != settings->GetSkinCredits())
		settings->SetSkinCredits(codes);
	emit changed();
}

void LiveSkins::choose(const QString &code_end, const QString &skin)
{
	if(choosing || !IsId(skin))
		return;
	QString code;
	const QVariantMap codes = settings->GetSkinCredits();
	for(auto it = codes.constBegin(); it != codes.constEnd(); ++it)
	{
		if(it.key().right(4) == code_end)
			code = it.key();
	}
	if(code.isEmpty())
		return;
	choosing = true;
	note_text.clear();
	emit changed();
	shop->Choose(code, supporter::OwnerToken(settings), skin, [this, code, skin](const ShopCodes::Answer &a) {
		choosing = false;
		if(a.ok)
		{
			TakeCode(code, a.skins, a.skin_credits);
			note_text = tr("Yours for good.");
		}
		else
			note_text = tr("It could not be chosen: %1").arg(a.error);
		emit changed();
	});
}
