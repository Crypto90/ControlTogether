// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_LOOKSFETCH_H
#define CHIAKI_LOOKSFETCH_H

#include <QNetworkReply>
#include <QNetworkRequest>
#include <QObject>

#include <functional>

class QNetworkAccessManager;
class QTimer;

/**
 * The looks server's requests, a few at a time (its lists, emote packs, entrances, skins, nameplates' pictures,
 * a look's pack). A new installation asked it for every listed piece at once, some eighty requests, and the
 * server turned many away: those pieces were missing until the next list, hours later. Now at most kAtOnce go at
 * a time, and one turned away or cut off (429, 5xx, the connection refused, closed or timed out) is asked again
 * after a wait (kRetryMs), a missing one (404) or a refused one (403) never.
 */
namespace looksfetch
{

constexpr int kAtOnce = 3;
constexpr int kRetryMs[] = { 2000, 8000, 30000 };

/** Whether a reply that failed may come right when asked again: turned away or cut off, not missing or refused. */
bool Retry(QNetworkReply *reply);

/**
 * Asks `net` for `request` once it is the turn of it, and again after a wait while Retry(); `done` gets the last
 * reply (to deleteLater() as usual), unless `context` is gone by then. On `context`'s thread (the window's).
 */
void Get(QNetworkAccessManager *net, const QNetworkRequest &request, QObject *context, std::function<void(QNetworkReply *)> done);

/**
 * A list of the looks server that could not be fetched, asked for again sooner than its next round (hours later):
 * after 1, 2, 4, 8 ... minutes, an hour at most, until it comes; each time a line in the log. A first list that
 * failed left the start page's New this week away for six hours (1.3.6).
 */
class ListRetry
{
	public:
		ListRetry(QObject *owner, std::function<void()> again);
		void Failed(const char *what, const QString &why);
		void Succeeded();
		/** Minutes until the next try (0: none due). */
		int DueInMinutes() const;

	private:
		QTimer *timer;
		int failures = 0;
};

/** Requests going and waiting now (for the tests). */
int Running();
int Waiting();

} // namespace looksfetch

#endif // CHIAKI_LOOKSFETCH_H
