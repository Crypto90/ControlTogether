// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "camdecoder.h"
#include "safeimage.h"

#include <QMetaObject>
#include <QMutexLocker>

CamDecoder::CamDecoder(Shown shown) : shown(std::move(shown))
{
	// Webcam pictures are small: two at once are plenty, beside the game's own picture
	pool.setMaxThreadCount(2);
}

CamDecoder::~CamDecoder()
{
	pool.waitForDone();
}

void CamDecoder::Push(int slot, const QByteArray &jpeg)
{
	QMutexLocker locker(&mutex);
	Player &player = players[slot];
	player.waiting = jpeg;
	if(!player.busy)
		Start(slot, player);
}

void CamDecoder::Forget(int slot)
{
	QMutexLocker locker(&mutex);
	const auto player = players.find(slot);
	if(player == players.end())
		return;
	player->waiting.clear();
	player->since++;
}

void CamDecoder::Start(int slot, Player &player)
{
	player.busy = true;
	const QByteArray jpeg = player.waiting;
	const quint64 since = player.since;
	player.waiting.clear();
	pool.start([this, slot, since, jpeg]() {
		const QImage image = safeimage::Read(jpeg, QSize(), coplay::kMaxCamSide);
		QMetaObject::invokeMethod(this, [this, slot, since, jpeg, image]() { Done(slot, since, jpeg, image); }, Qt::QueuedConnection);
	});
}

void CamDecoder::Done(int slot, quint64 since, const QByteArray &jpeg, const QImage &image)
{
	bool current;
	{
		QMutexLocker locker(&mutex);
		Player &player = players[slot];
		current = player.since == since;
		player.busy = false;
		if(!player.waiting.isEmpty())
			Start(slot, player);
	}
	if(current && !image.isNull())
		shown(slot, jpeg, image);
}
