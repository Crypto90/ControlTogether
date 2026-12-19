// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "looksfetch.h"

#include <QNetworkAccessManager>
#include <QPointer>
#include <QTimer>

#include <algorithm>
#include <deque>
#include <iterator>

namespace looksfetch
{

namespace
{

struct Job
{
	QPointer<QNetworkAccessManager> net;
	QNetworkRequest request;
	QPointer<QObject> context;
	std::function<void(QNetworkReply *)> done;
	int tries = 0;
};

class Queue : public QObject
{
	public:
		std::deque<Job> waiting;
		int running = 0;

		void Next()
		{
			while(running < kAtOnce && !waiting.empty())
			{
				Job job = std::move(waiting.front());
				waiting.pop_front();
				// Gone meanwhile: nobody to tell
				if(!job.net || !job.context)
					continue;
				Start(std::move(job));
			}
		}

		void Start(Job job)
		{
			QNetworkReply *reply = job.net->get(job.request);
			running++;
			connect(reply, &QNetworkReply::finished, this, [this, reply, job = std::move(job)]() mutable {
				running--;
				if(job.context && job.tries < int(std::size(kRetryMs)) && Retry(reply))
				{
					reply->deleteLater();
					const int wait = kRetryMs[job.tries++];
					QTimer::singleShot(wait, this, [this, job = std::move(job)]() mutable {
						// before the ones that came meanwhile: it was asked first
						waiting.push_front(std::move(job));
						Next();
					});
				}
				else if(job.context)
					job.done(reply);
				else
					reply->deleteLater();
				Next();
			});
		}
};

Queue &Instance()
{
	static Queue *queue = new Queue;
	return *queue;
}

} // namespace

ListRetry::ListRetry(QObject *owner, std::function<void()> again)
	: timer(new QTimer(owner))
{
	timer->setSingleShot(true);
	QObject::connect(timer, &QTimer::timeout, owner, [again = std::move(again)] { again(); });
}

void ListRetry::Failed(const char *what, const QString &why)
{
	const int minutes = 1 << std::min(failures, 6);
	failures++;
	timer->start(std::min(minutes, 60) * 60 * 1000);
	qWarning("%s could not be fetched (%d time%s now): %s; asked again in %d min", what, failures, failures == 1 ? "" : "s",
		qPrintable(why), std::min(minutes, 60));
}

void ListRetry::Succeeded()
{
	failures = 0;
	timer->stop();
}

int ListRetry::DueInMinutes() const
{
	return timer->isActive() ? (timer->remainingTime() + 59999) / 60000 : 0;
}

bool Retry(QNetworkReply *reply)
{
	const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
	if(status == 429 || status == 502 || status == 503 || status == 504)
		return true;
	if(status >= 400 && status < 500)
		return false;
	switch(reply->error())
	{
		case QNetworkReply::ConnectionRefusedError:
		case QNetworkReply::RemoteHostClosedError:
		case QNetworkReply::HostNotFoundError:
		case QNetworkReply::TimeoutError:
		case QNetworkReply::OperationCanceledError: // its transfer timeout
		case QNetworkReply::TemporaryNetworkFailureError:
		case QNetworkReply::NetworkSessionFailedError:
		case QNetworkReply::UnknownNetworkError:
		case QNetworkReply::ProxyConnectionClosedError:
		case QNetworkReply::ProtocolFailure:
		case QNetworkReply::InternalServerError:
		case QNetworkReply::ServiceUnavailableError:
		case QNetworkReply::UnknownServerError:
			return true;
		default:
			return false;
	}
}

void Get(QNetworkAccessManager *net, const QNetworkRequest &request, QObject *context, std::function<void(QNetworkReply *)> done)
{
	Queue &queue = Instance();
	queue.waiting.push_back(Job { net, request, context, std::move(done), 0 });
	queue.Next();
}

int Running()
{
	return Instance().running;
}

int Waiting()
{
	return int(Instance().waiting.size());
}

} // namespace looksfetch
