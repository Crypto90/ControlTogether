// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_CAMDECODER_H
#define CHIAKI_CAMDECODER_H

#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QThreadPool>

#include <functional>

/**
 * The players' webcam pictures, decoded beside the thread that shows them: one job per player at a
 * time, over only when that thread has taken its picture. Of what comes meanwhile the newest picture
 * waits, so that neither thread ever has more than that to do, however fast they come.
 */
class CamDecoder : public QObject
{
	public:
		/** On this object's thread: a picture that could be read, and its file. */
		using Shown = std::function<void(int slot, const QByteArray &jpeg, const QImage &image)>;

		explicit CamDecoder(Shown shown);
		/** Waits for what is being decoded; nothing is shown any more. */
		~CamDecoder() override;

		/** Any thread. */
		void Push(int slot, const QByteArray &jpeg);
		/** This object's thread: the webcam is off, nothing of what came so far is shown any more. */
		void Forget(int slot);

	private:
		struct Player
		{
			QByteArray waiting;
			bool busy = false;
			/** Counts Forget(): a picture that came before is not shown. */
			quint64 since = 0;
		};

		/** With mutex: the waiting picture's job. */
		void Start(int slot, Player &player);
		void Done(int slot, quint64 since, const QByteArray &jpeg, const QImage &image);

		Shown shown;
		QMutex mutex;
		QHash<int, Player> players;
		QThreadPool pool;
};

#endif // CHIAKI_CAMDECODER_H
