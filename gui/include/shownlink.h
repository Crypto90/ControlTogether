// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_GUI_SHOWNLINK_H
#define CHIAKI_GUI_SHOWNLINK_H

#include <coplay/invite.h>

#include <QString>

/**
 * A link as a person sees and copies it: "controltogether://…" and "controltogether-relay://…" for the
 * "psrpt://…" and "psrpt-relay://…" that still go to servers and other apps (apps before 0.9.0 read only
 * those; every version since reads both). coplay::WithNewScheme, for Qt strings.
 */
inline QString ShownLink(const QString &link)
{
	return link.isEmpty() ? link : QString::fromStdString(coplay::WithNewScheme(link.toStdString()));
}

#endif // CHIAKI_GUI_SHOWNLINK_H
