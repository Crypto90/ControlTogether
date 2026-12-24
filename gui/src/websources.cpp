// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "websources.h"

#include <QDesktopServices>
#include <QFile>
#include <QJsonDocument>
#include <QLocale>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>
#ifdef CHIAKI_HAVE_WEBENGINE
#include <qtwebenginecoreglobal.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace {

constexpr int kMost = 40;                        // sources: each is a web page that runs
constexpr int kFirstPort = 5000, kPorts = 40;    // TikNova takes the first free one from 5000 on
constexpr QSize kWidePage{ 1920, 1080 }, kUprightPage{ 1080, 1920 };
constexpr int kMaxFrames = 16384;

QSizeF Picture(bool upright)
{
	return upright ? QSizeF(1080, 1920) : QSizeF(1920, 1080);
}

QJsonArray FromRect(const QRectF &r)
{
	return { std::round(r.x()), std::round(r.y()), std::round(r.width()), std::round(r.height()) };
}

QRectF ToRect(const QJsonValue &v)
{
	const QJsonArray a = v.toArray();
	return a.size() == 4 ? QRectF(a[0].toDouble(), a[1].toDouble(), a[2].toDouble(), a[3].toDouble()) : QRectF();
}

QString NewId()
{
	return QString::number(QRandomGenerator::global()->generate64(), 36).left(10);
}

/** TikNova's own words can be long: the first sentence says what an overlay is. */
QString FirstSentence(const QString &text)
{
	const int end = text.indexOf(QStringLiteral(". "));
	return end > 0 ? text.left(end) : text.endsWith(QLatin1Char('.')) ? text.chopped(1) : text;
}

} // namespace

WebSources::WebSources(Keep keep, QObject *parent)
	: QAbstractListModel(parent), keep(std::move(keep))
{
	QFile file(QStringLiteral(":/live/pagesound.js"));
	if(file.open(QIODevice::ReadOnly))
		page_script = QString::fromUtf8(file.readAll());
	save_timer.setSingleShot(true);
	save_timer.setInterval(400);
	connect(&save_timer, &QTimer::timeout, this, &WebSources::Save);
	look_timer.setSingleShot(true);
	connect(&look_timer, &QTimer::timeout, this, &WebSources::Look);
	Load();
	Shown();
	TiknovaView();
}

WebSources::~WebSources()
{
	if(save_timer.isActive())
		Save();
}

QString WebSources::engine() const
{
#if defined(CHIAKI_HAVE_WEBENGINE)
	return QStringLiteral("webengine");
#elif defined(CHIAKI_HAVE_WEBVIEW2)
	return QStringLiteral("webview2");
#else
	return QString();
#endif
}

QString WebSources::engineFixesUntil() const
{
#if defined(CHIAKI_HAVE_WEBENGINE)
	return FixesUntil(QString::fromLatin1(qWebEngineChromiumSecurityPatchVersion()), QDate::currentDate());
#else
	return QString();
#endif
}

QString WebSources::FixesUntil(const QString &chromium, const QDate &today)
{
	// Qt says a version, not a day. Chromium has a new number every four weeks (140 came on 2 September 2025), from 153
	// (8 September 2026) on every two: right to a few weeks, which is enough here
	const int number = chromium.section(QLatin1Char('.'), 0, 0).toInt();
	if(number <= 0)
		return QString();
	const QDate day = number < 153 ? QDate(2025, 9, 2).addDays((number - 140) * 28) : QDate(2026, 9, 8).addDays((number - 153) * 14);
	return day.addYears(1) < today ? QLocale(QLocale::English).toString(day, QStringLiteral("MMMM yyyy")) : QString();
}

// ------------------------------------------------------------------ the list

int WebSources::rowCount(const QModelIndex &parent) const
{
	return parent.isValid() ? 0 : count();
}

QHash<int, QByteArray> WebSources::roleNames() const
{
	return {
		{ IdRole, "sourceId" }, { KindRole, "kind" }, { OverlayRole, "overlay" }, { NameRole, "name" }, { AddressRole, "address" },
		{ OnRole, "on" }, { WhereRole, "where" }, { ScreenRole, "screen" }, { PageWidthRole, "pageWidth" }, { PageHeightRole, "pageHeight" },
		{ WideRole, "wide" }, { UprightRole, "upright" }, { SoundRole, "sound" }, { VolumeRole, "volume" }, { ScenesRole, "scenes" },
		{ StateRole, "status" }, { NoteRole, "note" }, { DeafRole, "deaf" },
	};
}

QVariant WebSources::data(const QModelIndex &index, int role) const
{
	if(!index.isValid() || index.row() < 0 || index.row() >= count())
		return QVariant();
	const Source &s = sources[index.row()];
	switch(role)
	{
		case IdRole: return s.id;
		case KindRole: return s.kind;
		case OverlayRole: return s.overlay;
		case NameRole:
		case Qt::DisplayRole: return NameOf(s);
		case AddressRole: return AddressOf(s);
		case OnRole: return s.on;
		case WhereRole: return s.where;
		case ScreenRole: return s.screen;
		case PageWidthRole: return s.page.width();
		case PageHeightRole: return s.page.height();
		case WideRole: return s.wide;
		case UprightRole: return s.upright;
		case SoundRole: return s.sound;
		case VolumeRole: return s.volume;
		case ScenesRole: return s.scenes;
		case StateRole: return s.kind == QLatin1String("tiknova") && tiknova_address.isEmpty() ? QStringLiteral("waiting") : s.state;
		case NoteRole: return s.note;
		case DeafRole: return s.deaf;
	}
	return QVariant();
}

QVariantMap WebSources::get(const QString &id) const
{
	QVariantMap all;
	const int row = Find(id);
	if(row < 0)
		return all;
	const QHash<int, QByteArray> names = roleNames();
	for(auto it = names.begin(); it != names.end(); ++it)
		all.insert(QString::fromLatin1(it.value()), data(index(row), it.key()));
	return all;
}

int WebSources::Find(const QString &id) const
{
	for(int i = 0; i < count(); i++)
	{
		if(sources[i].id == id)
			return i;
	}
	return -1;
}

void WebSources::Changed(int row, const QList<int> &roles)
{
	emit dataChanged(index(row), index(row), roles);
	save_timer.start();
}

QString WebSources::Address(const QString &typed)
{
	QString text = typed.trimmed();
	if(text.isEmpty() || text.size() > 4000 || text.contains(QRegularExpression(QStringLiteral("\\s"))))
		return QString();
	static const QRegularExpression scheme(QStringLiteral("^([a-zA-Z][a-zA-Z0-9+.-]*)://"));
	const auto has = scheme.match(text);
	if(!has.hasMatch())
	{
		// "localhost:5000/x" and "192.168.1.5/x" are at home, everything else on the internet
		static const QRegularExpression home(QStringLiteral("^(localhost|127\\.|10\\.|192\\.168\\.|172\\.(1[6-9]|2\\d|3[01])\\.|[^/:]+\\.local\\b)"));
		// "javascript:...", "data:...", "about:blank": no pages to put into a stream
		static const QRegularExpression other(QStringLiteral("^[a-zA-Z][a-zA-Z0-9+-]*:(?!\\d)"));
		if(other.match(text).hasMatch())
			return QString();
		text.prepend(home.match(text).hasMatch() ? QStringLiteral("http://") : QStringLiteral("https://"));
	}
	const QUrl url(text, QUrl::TolerantMode);
	const QString host = url.host();
	if(!url.isValid() || host.isEmpty() || (url.scheme() != QLatin1String("http") && url.scheme() != QLatin1String("https")))
		return QString();
	if(!host.contains(QLatin1Char('.')) && !host.contains(QLatin1Char(':')) && host != QLatin1String("localhost"))
		return QString();
	return QString::fromUtf8(url.toEncoded());
}

QRectF WebSources::Fit(const QRectF &want, const QSize &page, bool upright)
{
	const QSizeF picture = Picture(upright);
	const double shape = page.width() / static_cast<double>(std::max(1, page.height()));
	auto fine = [](double v, double or_else) { return std::isfinite(v) ? v : or_else; };
	const double w = std::clamp(fine(want.width(), picture.width()), 40.0, picture.width() * 3);
	const double h = w / shape;
	// It may hang over an edge, but a part of it can always be taken hold of
	const double keep_x = std::min(60.0, w), keep_y = std::min(60.0, h);
	const double x = std::clamp(fine(want.x(), 0), keep_x - w, picture.width() - keep_x);
	const double y = std::clamp(fine(want.y(), 0), keep_y - h, picture.height() - keep_y);
	return QRectF(x, y, w, h);
}

QRectF WebSources::Start(const QSize &page, bool upright)
{
	const QSizeF picture = Picture(upright);
	const double shape = page.width() / static_cast<double>(std::max(1, page.height()));
	const double own = picture.width() / picture.height();
	// Made for the whole picture: it covers it. About its shape is enough, an overlay is empty at its edges
	if(page.width() >= picture.width() * 0.6 && std::abs(shape - own) < 0.12)
		return Fit(QRectF(0, 0, picture.width(), 0), page, upright);
	if(upright)
	{
		// Between the faces above and the chat that TikTok lays over it below (UprightLayout.js)
		const double w = std::min({ picture.width(), page.width() * 1.5, 980.0 * shape });
		const double h = w / shape;
		return Fit(QRectF((picture.width() - w) / 2, std::max(150.0, 1160.0 - h), w, 0), page, upright);
	}
	// A wide band along the bottom, or in its corner, at its own size where there is room
	const double w = std::min({ picture.width() - (shape > 3 ? 0 : 80), static_cast<double>(page.width()), 640.0 * shape });
	const double h = w / shape;
	return Fit(QRectF(w > picture.width() * 0.9 ? (picture.width() - w) / 2 : 40, picture.height() - h - (shape > 3 && w > 1900 ? 0 : 40), w, 0), page, upright);
}

void WebSources::Suit(Source &s)
{
	const bool upright_alone = s.where == QLatin1String("upright");
	if((s.page == kWidePage && upright_alone) || (s.page == kUprightPage && !upright_alone && s.overlay.isEmpty()))
	{
		s.page = upright_alone ? kUprightPage : kWidePage;
		s.wide = Start(s.page, false);
		s.upright = Start(s.page, true);
	}
}

QString WebSources::add(const QString &typed)
{
	const QString address = Address(typed);
	if(address.isEmpty() || count() >= kMost)
		return QString();
	Source s;
	s.id = NewId();
	s.address = address;
	s.wide = Start(s.page, false);
	s.upright = Start(s.page, true);
	beginInsertRows(QModelIndex(), count(), count());
	sources.push_back(s);
	endInsertRows();
	emit countChanged();
	Shown();
	save_timer.start();
	return s.id;
}

bool WebSources::set(const QString &id, const QString &key, const QVariant &value)
{
	const int row = Find(id);
	if(row < 0)
		return false;
	Source &s = sources[row];
	auto size = [&](int w, int h) {
		s.page = QSize(std::clamp(w, 50, 3840), std::clamp(h, 50, 3840));
		s.wide = Fit(s.wide, s.page, false);
		s.upright = Fit(s.upright, s.page, true);
		Changed(row, { PageWidthRole, PageHeightRole, WideRole, UprightRole });
	};
	if(key == QLatin1String("name"))
	{
		s.name = value.toString().simplified().left(60);
		Changed(row, { NameRole });
	}
	else if(key == QLatin1String("address"))
	{
		const QString address = Address(value.toString());
		if(address.isEmpty() || s.kind != QLatin1String("page"))
			return false;
		if(address == s.address)
			return true;
		s.address = address;
		s.title.clear();
		s.state.clear();
		s.note.clear();
		s.deaf = false;
		Changed(row, { AddressRole, NameRole, StateRole, NoteRole, DeafRole });
	}
	else if(key == QLatin1String("on"))
	{
		s.on = value.toBool();
		Changed(row, { OnRole });
		if(WantsTiknova() && tiknova_address.isEmpty())
			LookSoon();
		TiknovaView();
	}
	else if(key == QLatin1String("where"))
	{
		const QString where = value.toString();
		if(where != QLatin1String("wide") && where != QLatin1String("upright") && where != QLatin1String("both") && where != QLatin1String("screen"))
			return false;
		s.where = where;
		Suit(s);
		Changed(row, { WhereRole, PageWidthRole, PageHeightRole, WideRole, UprightRole });
	}
	else if(key == QLatin1String("screen"))
	{
		s.screen = value.toBool();
		Changed(row, { ScreenRole });
	}
	else if(key == QLatin1String("sound"))
	{
		s.sound = value.toBool();
		Changed(row, { SoundRole });
	}
	else if(key == QLatin1String("volume"))
	{
		s.volume = std::clamp(value.toInt(), 0, 200);
		Changed(row, { VolumeRole });
	}
	else if(key == QLatin1String("scenes"))
	{
		s.scenes = value.toBool();
		Changed(row, { ScenesRole });
	}
	else if(key == QLatin1String("width"))
		size(value.toInt(), s.page.height());
	else if(key == QLatin1String("height"))
		size(s.page.width(), value.toInt());
	else
		return false;
	Shown();
	return true;
}

void WebSources::place(const QString &id, const QString &picture, qreal x, qreal y, qreal width)
{
	const int row = Find(id);
	if(row < 0)
		return;
	Source &s = sources[row];
	const bool up = picture == QLatin1String("upright");
	QRectF &at = up ? s.upright : s.wide;
	const QRectF now = Fit(QRectF(x, y, width, 0), s.page, up);
	if(now == at)
		return;
	at = now;
	Changed(row, { up ? UprightRole : WideRole });
}

void WebSources::placeAgain(const QString &id, const QString &picture)
{
	const int row = Find(id);
	if(row < 0)
		return;
	const bool up = picture == QLatin1String("upright");
	const QRectF r = Start(sources[row].page, up);
	place(id, picture, r.x(), r.y(), r.width());
}

void WebSources::remove(const QString &id)
{
	const int row = Find(id);
	if(row < 0)
		return;
	beginRemoveRows(QModelIndex(), row, row);
	sources.erase(sources.begin() + row);
	endRemoveRows();
	emit countChanged();
	Shown();
	TiknovaView();
	save_timer.start();
}

void WebSources::move(const QString &id, int by)
{
	const int row = Find(id);
	const int to = row + (by > 0 ? 1 : -1);
	if(row < 0 || by == 0 || to < 0 || to >= count())
		return;
	beginMoveRows(QModelIndex(), row, row, QModelIndex(), by > 0 ? to + 1 : to);
	std::swap(sources[row], sources[to]);
	endMoveRows();
	save_timer.start();
}

void WebSources::reload(const QString &id)
{
	const int row = Find(id);
	if(row < 0)
		return;
	sources[row].deaf = false;
	emit dataChanged(index(row), index(row), { DeafRole });
	emit reloadRequested(id);
}

void WebSources::Shown()
{
	bool wide = false, upright = false, screen = false;
	for(const Source &s : sources)
	{
		if(!s.on)
			continue;
		const bool both = s.where == QLatin1String("both");
		wide |= both || s.where == QLatin1String("wide");
		upright |= both || s.where == QLatin1String("upright");
		screen |= s.screen || s.where == QLatin1String("screen");
	}
	if(wide == shown_wide && upright == shown_upright && screen == shown_screen)
		return;
	shown_wide = wide;
	shown_upright = upright;
	shown_screen = screen;
	emit shownChanged();
}

QString WebSources::NameOf(const Source &s) const
{
	if(!s.name.isEmpty())
		return s.name;
	if(s.kind == QLatin1String("tiknova"))
	{
		const QString name = Overlay(s.overlay).value(QLatin1String("name")).toString();
		return !name.isEmpty() ? name : !s.title.isEmpty() ? s.title : s.overlay;
	}
	// Never the address itself: it can hold a secret
	return !s.title.isEmpty() ? s.title : QUrl(s.address).host();
}

void WebSources::Load()
{
	const QJsonArray all = QJsonDocument::fromJson(keep.load ? keep.load() : QByteArray()).array();
	for(const QJsonValue &v : all)
	{
		const QJsonObject o = v.toObject();
		Source s;
		s.id = o.value(QLatin1String("id")).toString();
		s.overlay = o.value(QLatin1String("overlay")).toString();
		s.kind = s.overlay.isEmpty() ? QStringLiteral("page") : QStringLiteral("tiknova");
		s.address = s.overlay.isEmpty() ? Address(o.value(QLatin1String("address")).toString()) : QString();
		if(s.id.isEmpty() || Find(s.id) >= 0 || (s.overlay.isEmpty() && s.address.isEmpty()) || count() >= kMost)
			continue;
		s.name = o.value(QLatin1String("name")).toString();
		s.title = o.value(QLatin1String("title")).toString();
		s.options = o.value(QLatin1String("options")).toObject();
		s.on = o.value(QLatin1String("on")).toBool(true);
		const QString where = o.value(QLatin1String("where")).toString();
		if(where == QLatin1String("upright") || where == QLatin1String("both") || where == QLatin1String("screen"))
			s.where = where;
		s.screen = o.value(QLatin1String("screen")).toBool();
		const QJsonArray page = o.value(QLatin1String("page")).toArray();
		if(page.size() == 2)
			s.page = QSize(std::clamp(page[0].toInt(), 50, 3840), std::clamp(page[1].toInt(), 50, 3840));
		const QRectF wide = ToRect(o.value(QLatin1String("wide"))), upright = ToRect(o.value(QLatin1String("upright")));
		s.wide = wide.isEmpty() ? Start(s.page, false) : Fit(wide, s.page, false);
		s.upright = upright.isEmpty() ? Start(s.page, true) : Fit(upright, s.page, true);
		s.sound = o.value(QLatin1String("sound")).toBool(true);
		s.volume = std::clamp(o.value(QLatin1String("volume")).toInt(100), 0, 200);
		s.scenes = o.value(QLatin1String("scenes")).toBool();
		sources.push_back(s);
	}
}

void WebSources::Save()
{
	save_timer.stop();
	if(!keep.save)
		return;
	QJsonArray all;
	for(const Source &s : sources)
	{
		QJsonObject o{ { QStringLiteral("id"), s.id }, { QStringLiteral("on"), s.on }, { QStringLiteral("where"), s.where },
			{ QStringLiteral("page"), QJsonArray{ s.page.width(), s.page.height() } }, { QStringLiteral("wide"), FromRect(s.wide) },
			{ QStringLiteral("upright"), FromRect(s.upright) }, { QStringLiteral("sound"), s.sound }, { QStringLiteral("volume"), s.volume } };
		if(s.overlay.isEmpty())
			o.insert(QStringLiteral("address"), s.address);
		else
		{
			o.insert(QStringLiteral("overlay"), s.overlay);
			if(!s.options.isEmpty())
				o.insert(QStringLiteral("options"), s.options);
		}
		if(!s.name.isEmpty())
			o.insert(QStringLiteral("name"), s.name);
		if(!s.title.isEmpty())
			o.insert(QStringLiteral("title"), s.title);
		if(s.screen)
			o.insert(QStringLiteral("screen"), true);
		if(s.scenes)
			o.insert(QStringLiteral("scenes"), true);
		all.append(o);
	}
	keep.save(QJsonDocument(all).toJson(QJsonDocument::Compact));
}

// ------------------------------------------------------------------ what the pages say

void WebSources::tell(const QString &id, const QString &state, const QString &note)
{
	const int row = Find(id);
	if(row < 0 || (sources[row].state == state && sources[row].note == note))
		return;
	sources[row].state = state;
	sources[row].note = note;
	emit dataChanged(index(row), index(row), { StateRole, NoteRole });
}

void WebSources::titled(const QString &id, const QString &title)
{
	const int row = Find(id);
	// While it loads, a web engine calls a page by its address: that is no name, and can hold a secret
	const QString name = title.simplified().left(60);
	if(row < 0 || name.isEmpty() || name == sources[row].title || name.contains(QStringLiteral("://")) || name.contains(QLatin1Char('/'))
		|| sources[row].address.contains(name))
		return;
	sources[row].title = name;
	Changed(row, { NameRole });
}

bool WebSources::heard(const QString &id, const QString &message, bool trying)
{
	static const QString mark = QStringLiteral("ctpage1|");
	if(!message.startsWith(mark))
		return false;
	const int row = Find(id);
	if(row < 0)
		return true;
	Source &s = sources[row];
	const QList<QStringView> parts = QStringView(message).split(QLatin1Char('|'));
	if(parts.size() >= 2 && parts[1] == QLatin1String("d"))
	{
		if(!s.deaf)
		{
			s.deaf = true;
			emit dataChanged(index(row), index(row), { DeafRole });
		}
		return true;
	}
	if(parts.size() != 6 || parts[1] != QLatin1String("s") || !s.on || !s.sound || s.volume <= 0 || !sink || (scene_up && !s.scenes && !trying))
		return true;
	const int rate = parts[3].toInt(), frames = parts[4].toInt();
	if(parts[2].isEmpty() || parts[2].size() > 24 || rate < 8000 || rate > 384000 || frames < 1 || frames > kMaxFrames)
		return true;
	const QByteArray bytes = QByteArray::fromBase64(parts[5].toLatin1());
	if(bytes.size() != static_cast<qsizetype>(frames) * 4)
		return true;
	Piece piece;
	piece.tap = (s.id + QLatin1Char('/') + parts[2]).toStdString();
	// Every computer this runs on is little endian, as the page wrote it
	std::vector<int16_t> pcm(static_cast<size_t>(frames) * 2);
	memcpy(pcm.data(), bytes.constData(), static_cast<size_t>(bytes.size()));
	piece.pcm = pcm.data();
	piece.frames = static_cast<size_t>(frames);
	piece.rate = rate;
	piece.gain = s.volume / 100.0f;
	const bool both = s.where == QLatin1String("both");
	piece.shapes = trying ? 0u : (both || s.where == QLatin1String("wide") ? 1u : 0u) | (both || s.where == QLatin1String("upright") ? 2u : 0u);
	piece.here = trying || s.screen || s.where == QLatin1String("screen");
	sink(piece);
	return true;
}

// ------------------------------------------------------------------ TikNova

bool WebSources::WantsTiknova() const
{
	return std::any_of(sources.begin(), sources.end(), [](const Source &s) { return s.on && !s.overlay.isEmpty(); });
}

void WebSources::setLooking(bool on)
{
	if(on == is_looking)
		return;
	is_looking = on;
	emit lookingChanged();
	if(on)
		LookSoon();
}

void WebSources::setDrawing(bool on)
{
	if(on == is_drawing)
		return;
	is_drawing = on;
	emit drawingChanged();
	if(on && WantsTiknova())
		LookSoon();
}

void WebSources::LookSoon()
{
	if(asked == 0)
		look_timer.start(0);
}

void WebSources::Look()
{
	if(asked > 0 || (!is_looking && !(is_drawing && WantsTiknova())))
		return;
	answered = false;
	if(!tiknova_address.isEmpty())
	{
		// It was there a moment ago: is it still?
		asked = 1;
		Ask(tiknova_port);
		return;
	}
	asked = kPorts - 1;
	for(int port = kFirstPort; port < kFirstPort + kPorts; port++)
	{
		// Android's adb is there on the computers of those who write apps
		if(port != 5037)
			Ask(port);
	}
}

void WebSources::Ask(int port)
{
	QNetworkRequest request(QUrl(QStringLiteral("http://127.0.0.1:%1/api/overlays").arg(port)));
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
	request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
	request.setTransferTimeout(2500);
	QNetworkReply *reply = network.get(request);
	// Something else that sits on this port may answer without an end
	connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 got, qint64) {
		if(got > 4 * 1024 * 1024)
			reply->abort();
	});
	connect(reply, &QNetworkReply::finished, this, [this, reply, port]() {
		reply->deleteLater();
		const QJsonArray overlays = reply->error() == QNetworkReply::NoError
			? QJsonDocument::fromJson(reply->readAll()).object().value(QLatin1String("overlays")).toArray() : QJsonArray();
		QJsonArray good;
		for(const QJsonValue &v : overlays)
		{
			const QJsonObject o = v.toObject();
			const QString path = o.value(QLatin1String("path")).toString();
			if(!o.value(QLatin1String("id")).toString().isEmpty() && path.startsWith(QLatin1Char('/')) && !path.startsWith(QLatin1String("//")))
				good.append(o);
		}
		if(!good.isEmpty() && !answered)
		{
			answered = true;
			misses = 0;
			TiknovaIs(port, good);
		}
		if(--asked > 0)
			return;
		if(!answered && !tiknova_address.isEmpty() && ++misses >= 2)
			TiknovaIs(0, QJsonArray());
		// Again in a while, as long as anybody wants to know; soon after a miss
		if(is_looking || (is_drawing && WantsTiknova()))
			look_timer.start(answered ? (is_looking ? 5000 : 15000) : 3000);
	});
}

void WebSources::TiknovaIs(int port, const QJsonArray &overlays)
{
	const QString address = port ? QStringLiteral("http://127.0.0.1:%1").arg(port) : QString();
	const bool moved = address != tiknova_address;
	if(!moved && overlays == tiknova_overlays)
		return;
	tiknova_address = address;
	tiknova_port = port;
	// What it said last is kept while it is away: the names of its overlays
	if(!overlays.isEmpty())
		tiknova_overlays = overlays;
	for(int row = 0; row < count(); row++)
	{
		Source &s = sources[row];
		if(s.overlay.isEmpty())
			continue;
		const QString name = Overlay(s.overlay).value(QLatin1String("name")).toString();
		if(!name.isEmpty() && name != s.title)
		{
			s.title = name;
			save_timer.start();
		}
		emit dataChanged(index(row), index(row), { NameRole, AddressRole, StateRole });
	}
	TiknovaView();
}

void WebSources::TiknovaView()
{
	QVariantList overlays;
	for(const QJsonValue &v : std::as_const(tiknova_overlays))
	{
		const QJsonObject o = v.toObject();
		const QString id = o.value(QLatin1String("id")).toString();
		const auto it = std::find_if(sources.begin(), sources.end(), [&](const Source &s) { return s.overlay == id; });
		overlays.append(QVariantMap{ { QStringLiteral("id"), id }, { QStringLiteral("name"), o.value(QLatin1String("name")).toString() },
			{ QStringLiteral("group"), o.value(QLatin1String("group")).toString() },
			{ QStringLiteral("line"), FirstSentence(o.value(QLatin1String("description")).toString()) },
			{ QStringLiteral("source"), it == sources.end() ? QString() : it->id } });
	}
	const QVariantMap now{ { QStringLiteral("found"), !tiknova_address.isEmpty() }, { QStringLiteral("overlays"), overlays } };
	if(now == tiknova_view)
		return;
	tiknova_view = now;
	emit tiknovaChanged();
}

QJsonObject WebSources::Overlay(const QString &overlay) const
{
	for(const QJsonValue &v : tiknova_overlays)
	{
		if(v.toObject().value(QLatin1String("id")).toString() == overlay)
			return v.toObject();
	}
	return QJsonObject();
}

QString WebSources::AddressOf(const Source &s) const
{
	if(s.overlay.isEmpty())
		return s.address;
	const QString path = Overlay(s.overlay).value(QLatin1String("path")).toString();
	if(tiknova_address.isEmpty() || path.isEmpty())
		return QString();
	QUrl url(tiknova_address + path);
	QUrlQuery query(url);
	for(auto it = s.options.begin(); it != s.options.end(); ++it)
	{
		query.removeAllQueryItems(it.key());
		const QJsonValue &v = it.value();
		const QString text = v.isBool() ? (v.toBool() ? QStringLiteral("1") : QStringLiteral("0")) : v.toVariant().toString();
		query.addQueryItem(it.key(), QString::fromLatin1(QUrl::toPercentEncoding(text)));
	}
	if(!query.isEmpty())
		url.setQuery(query);
	return QString::fromUtf8(url.toEncoded());
}

void WebSources::tick(const QString &overlay, bool on)
{
	for(const Source &s : sources)
	{
		if(s.overlay == overlay)
		{
			set(QString(s.id), QStringLiteral("on"), on);
			return;
		}
	}
	const QJsonObject o = Overlay(overlay);
	if(!on || o.isEmpty() || count() >= kMost)
		return;
	Source s;
	s.id = NewId();
	s.kind = QStringLiteral("tiknova");
	s.overlay = overlay;
	s.title = o.value(QLatin1String("name")).toString();
	s.page = QSize(std::clamp(o.value(QLatin1String("width")).toInt(1920), 50, 3840), std::clamp(o.value(QLatin1String("height")).toInt(1080), 50, 3840));
	// They are about TikTok: on its picture
	s.where = QStringLiteral("upright");
	s.wide = Start(s.page, false);
	s.upright = Start(s.page, true);
	Suit(s);
	beginInsertRows(QModelIndex(), count(), count());
	sources.push_back(s);
	endInsertRows();
	emit countChanged();
	Shown();
	TiknovaView();
	save_timer.start();
}

QVariantList WebSources::overlayOptions(const QString &id) const
{
	QVariantList all;
	const int row = Find(id);
	if(row < 0)
		return all;
	const Source &s = sources[row];
	const QJsonArray options = Overlay(s.overlay).value(QLatin1String("options")).toArray();
	for(const QJsonValue &v : options)
	{
		QVariantMap o = v.toObject().toVariantMap();
		const QString key = o.value(QStringLiteral("key")).toString();
		if(key.isEmpty())
			continue;
		QVariantList choices;
		for(const QVariant &c : o.value(QStringLiteral("choices")).toList())
		{
			const QVariantList pair = c.toList();
			if(!pair.isEmpty())
				choices.append(QVariantMap{ { QStringLiteral("value"), pair.first() }, { QStringLiteral("label"), pair.last().toString() } });
		}
		o.insert(QStringLiteral("choices"), choices);
		o.insert(QStringLiteral("value"), s.options.contains(key) ? s.options.value(key).toVariant() : o.value(QStringLiteral("default")));
		all.append(o);
	}
	return all;
}

void WebSources::setOption(const QString &id, const QString &key, const QVariant &value)
{
	const int row = Find(id);
	if(row < 0 || sources[row].overlay.isEmpty() || key.isEmpty())
		return;
	Source &s = sources[row];
	const QJsonValue now = QJsonValue::fromVariant(value);
	QJsonValue usual;
	const QJsonArray options = Overlay(s.overlay).value(QLatin1String("options")).toArray();
	for(const QJsonValue &v : options)
	{
		if(v.toObject().value(QLatin1String("key")).toString() == key)
			usual = v.toObject().value(QLatin1String("default"));
	}
	// Only what differs is kept: TikNova may change what it starts with
	if(now == usual)
		s.options.remove(key);
	else if(s.options.value(key) == now)
		return;
	else
		s.options.insert(key, now);
	Changed(row, { AddressRole });
}

QStringList WebSources::overlayTests(const QString &id) const
{
	QStringList names;
	const int row = Find(id);
	const QJsonArray tests = row < 0 ? QJsonArray() : Overlay(sources[row].overlay).value(QLatin1String("tests")).toArray();
	for(const QJsonValue &v : tests)
		names.append(v.toObject().value(QLatin1String("label")).toString());
	return names;
}

void WebSources::test(const QString &id, int which)
{
	const int row = Find(id);
	if(row < 0 || tiknova_address.isEmpty())
		return;
	const QJsonObject t = Overlay(sources[row].overlay).value(QLatin1String("tests")).toArray().at(which).toObject();
	const bool simulate = t.contains(QLatin1String("simulate"));
	const QString path = simulate ? QStringLiteral("/api/simulate") : t.value(QLatin1String("post")).toString();
	if(!path.startsWith(QLatin1Char('/')) || path.startsWith(QLatin1String("//")))
		return;
	QNetworkRequest request(QUrl(tiknova_address + path));
	request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
	request.setTransferTimeout(5000);
	QNetworkReply *reply = network.post(request,
		QJsonDocument(t.value(simulate ? QLatin1String("simulate") : QLatin1String("payload")).toObject()).toJson(QJsonDocument::Compact));
	connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
}

void WebSources::openTiknova()
{
	QDesktopServices::openUrl(QUrl(tiknova_address.isEmpty() ? QStringLiteral("https://github.com/Crypto90/TikNova") : tiknova_address));
}
