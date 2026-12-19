// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_INBACKGROUND_H
#define CHIAKI_INBACKGROUND_H

#include <QObject>
#include <QThread>

#include <functional>
#include <memory>
#include <utility>

/**
 * `work` on a thread of its own, then `done` with its result on `owner`'s thread (the window's), unless `owner` is
 * gone by then. For what the start did on the window's thread and need not: reading the kept skins, emote packs and
 * entrances (decrypting and checking each file's signature) held the window 4.5 s on a Windows computer (1.3.7).
 * `work` must touch nothing of `owner`: it gets copies.
 */
template<typename Result>
void InBackground(QObject *owner, std::function<Result()> work, std::function<void(Result &)> done)
{
	auto result = std::make_shared<Result>();
	QThread *thread = QThread::create([result, work = std::move(work)] { *result = work(); });
	QObject::connect(thread, &QThread::finished, owner, [result, done = std::move(done)] { done(*result); });
	QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
	thread->start();
}

#endif // CHIAKI_INBACKGROUND_H
