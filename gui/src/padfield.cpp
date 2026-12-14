// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "padfield.h"

#include <coplay/nameplates.h>

#include <QJsonObject>
#include <QRegularExpression>

/**
 * A player's controller in their look as a profile or a room names it (docs/friends.md "Their
 * controller", the page's web/js/friends/pad.js): a skin's id, or a free colour (with the PS4's or
 * the Xbox controller's own where the shape has one), on one of the three shapes. Empty for none
 * and for anything else; whether the colour is one of the app's is the drawing's to know.
 */
QJsonObject CleanPad(const QJsonValue &v)
{
	static const QRegularExpression skin_id(QStringLiteral("^[a-z0-9][a-z0-9-]{0,39}$"));
	static const QRegularExpression ps5(QStringLiteral("^PS5( \\([a-z0-9 ]{1,30}\\))?$"));
	static const QRegularExpression ps4(QStringLiteral("^PS4( \\([a-z0-9 ]{1,30}\\))?$"));
	static const QRegularExpression xbox(QStringLiteral("^Xbox( \\([a-z0-9 ]{1,30}\\))?$"));
	if(!v.isObject())
		return QJsonObject();
	const QJsonObject o = v.toObject();
	QString shape = o.value(QStringLiteral("shape")).toString();
	if(shape != QLatin1String("ds4") && shape != QLatin1String("xb"))
		shape = QStringLiteral("ds");
	const QString kind = o.value(QStringLiteral("kind")).toString();
	if(kind == QLatin1String("skin"))
	{
		const QString id = o.value(QStringLiteral("id")).toString();
		if(!skin_id.match(id).hasMatch())
			return QJsonObject();
		return QJsonObject{ { QStringLiteral("kind"), kind }, { QStringLiteral("id"), id }, { QStringLiteral("shape"), shape } };
	}
	const QString colour = o.value(QStringLiteral("colour")).toString();
	if(kind != QLatin1String("colour") || !ps5.match(colour).hasMatch())
		return QJsonObject();
	QJsonObject out{ { QStringLiteral("kind"), kind }, { QStringLiteral("colour"), colour } };
	const QString own = o.value(QStringLiteral("own")).toString();
	if((shape == QLatin1String("xb") && xbox.match(own).hasMatch()) || (shape == QLatin1String("ds4") && ps4.match(own).hasMatch()))
		out[QStringLiteral("own")] = own;
	out[QStringLiteral("shape")] = shape;
	return out;
}

QString CleanInvite(const QJsonValue &v)
{
	static const QRegularExpression re(QStringLiteral("^[2-9a-hjkmnp-z]{10}$"));
	const QString r = v.toString();
	return re.match(r).hasMatch() ? r : QString();
}

QString CleanPlate(const QJsonValue &v)
{
	const QString id = v.toString();
	return coplay::NameplateIdForm(id.toStdString()) ? id : QString();
}
