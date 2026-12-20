// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What a session gives to clips (docs/clips.md, clips.h): the game's encoded pictures, the sounds, the
// webcams and who is there, as each comes; and the news that somebody saved one.

#include "streamsession.h"

#include "clips.h"
#include "skins.h"
#include "voicechat.h"

#include <coplay/client.h>
#include <coplay/host.h>
#include <coplay/socket.h>

#include <algorithm>

void StreamSession::ClipBegin()
{
	// Switched on in the middle of a session: who is there, and a whole picture to begin with
	clip_people.clear();
	clip_styles.clear();
	if(!clip_presses.isActive())
	{
		clip_presses.setInterval(16);
		clip_presses.setTimerType(Qt::PreciseTimer);
		connect(&clip_presses, &QTimer::timeout, this, &StreamSession::ClipPresses, Qt::UniqueConnection);
		clip_presses.start();
	}
	// A guest gets the others' presses only when it asks for them
	if(const std::shared_ptr<coplay::Client> client = CoPlayClient())
		client->SetWant(static_cast<uint8_t>(client->Want() | coplay::kWantInputs));
	if(IsCoPlayActive())
		ClipPlayers(GetCoPlayPlayers());
	else
		ClipPlayers({ coplayOwnPlayer() });
}

void StreamSession::ClipVideo(coplay::VideoCodec codec, const uint8_t *data, size_t size)
{
	coplay::ClipBuffer &pieces = ClipPieces();
	const uint64_t now = coplay::NowMs();
	switch(coplay::ClassifyFrame(codec, data, size))
	{
		case coplay::FrameKind::Config:
			pieces.Config(codec, 0, 0, data, size, now);
			break;
		case coplay::FrameKind::Key:
			// For the log, to know how far back a clip can reach: how often a whole picture comes
			if(clip_keys++ && now > clip_key_ms)
				clip_key_gap_ms = std::max(clip_key_gap_ms, now - clip_key_ms);
			clip_key_ms = now;
			pieces.Video(codec, true, data, size, now);
			break;
		case coplay::FrameKind::Delta:
			pieces.Video(codec, false, data, size, now);
			break;
	}
}

void StreamSession::ClipLogKeys()
{
	if(!clip_keys)
		return;
	const uint64_t since = coplay::NowMs() - clip_key_ms;
	CHIAKI_LOGI(GetChiakiLog(), "Clips: %llu whole pictures came in this session, at most %llu s apart, the last %llu s ago",
		static_cast<unsigned long long>(clip_keys.load()), static_cast<unsigned long long>(std::max(clip_key_gap_ms, since) / 1000),
		static_cast<unsigned long long>(since / 1000));
	clip_keys = 0;
}

void StreamSession::ClipPlayers(const QVariantList &players)
{
	if(!ClipPieces().On())
		return;
	const uint64_t now = coplay::NowMs();
	std::vector<coplay::ClipPerson> people;
	const bool first = clip_people.isEmpty();
	QSet<int> here;
	for(const QVariant &v : players)
	{
		const QVariantMap m = v.toMap();
		const int slot = m.value(QStringLiteral("slot")).toInt();
		if(slot < 0 || slot >= VoiceChat::kMaxPlayers)
			continue;
		coplay::ClipPerson p;
		p.slot = static_cast<uint8_t>(slot);
		p.name = m.value(QStringLiteral("name")).toString().toStdString();
		p.self = m.value(QStringLiteral("you")).toBool();
		p.left_out = !p.self && m.value(QStringLiteral("noStreams")).toBool();
		people.push_back(p);
		here.insert(slot);
		// Somebody new came in, in their entrance: a clip can show it, also where it is not shown now
		if(!first && !clip_people.contains(slot))
		{
			const QString entrance = m.value(QStringLiteral("entrance")).toString();
			ClipPieces().Entrance(p.slot, entrance.isEmpty() ? "hello" : entrance.toStdString(), p.name, slot * 7 + static_cast<int>(now % 97), now);
		}
		// How they look: the controller as everybody sees it, the nameplate
		coplay::ClipStyle style;
		const int kind = m.value(QStringLiteral("controller")).toInt();
		const QString shape = skins::ShapeForController(kind), skin = m.value(QStringLiteral("skin")).toString();
		if(kind != 0)
			style.shape = shape.toStdString();
		style.colour = m.value(QStringLiteral("lookColour")).toString().toStdString();
		style.own = m.value(shape == QLatin1String("ds4") ? QStringLiteral("lookColourDs4") : shape == QLatin1String("xb") ? QStringLiteral("lookColourXb") : QString()).toString().toStdString();
		style.plate = m.value(QStringLiteral("plate")).toString().toStdString();
		const QString looks = QString::fromStdString(style.Json()) + skin;
		if(clip_styles.value(slot) != looks)
		{
			clip_styles[slot] = looks;
			ClipPieces().Style(p.slot, style, now);
			const QByteArray file = skin.isEmpty() ? QByteArray() : skins::Store::Instance().File(skin);
			ClipPieces().Own(coplay::ClipPieceKind::Skin, p.slot, reinterpret_cast<const uint8_t *>(file.constData()), static_cast<size_t>(file.size()), now);
		}
		// The player's own picture, where it is another than before ("data:image/png;base64,...")
		const QString address = m.value(QStringLiteral("avatarUrl")).toString();
		if(clip_people.value(slot) != address)
		{
			clip_people[slot] = address;
			const QByteArray picture = QByteArray::fromBase64(address.section(QLatin1Char(','), 1).toLatin1());
			ClipPieces().Face(p.slot, reinterpret_cast<const uint8_t *>(picture.constData()), static_cast<size_t>(picture.size()), now);
		}
	}
	ClipPieces().People(people, now);
	// Whoever left and comes again comes in again
	clip_people.removeIf([&here](const auto &it) { return !here.contains(it.key()); });
	clip_styles.removeIf([&here](const auto &it) { return !here.contains(it.key()); });
}

void StreamSession::ClipTalking(const QVariantMap &talking)
{
	uint32_t slots_talking = 0;
	for(auto it = talking.constBegin(); it != talking.constEnd(); ++it)
	{
		const int slot = it.key().toInt();
		if(slot >= 0 && slot < 32)
			slots_talking |= 1u << slot;
	}
	ClipPieces().Talk(slots_talking, coplay::NowMs());
}

void StreamSession::ClipCam(int slot, const QByteArray &jpeg)
{
	if(slot >= 0 && slot < VoiceChat::kMaxPlayers)
		ClipPieces().Cam(static_cast<uint8_t>(slot), reinterpret_cast<const uint8_t *>(jpeg.constData()), static_cast<size_t>(jpeg.size()), coplay::NowMs());
}

void StreamSession::ClipTell(int seconds)
{
	const uint8_t told = static_cast<uint8_t>(std::clamp(seconds, 1, 255));
	if(const std::shared_ptr<coplay::Client> client = CoPlayClient())
		client->TellClip(told);
	else if(coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr)
		host->TellClip(told);
}

void StreamSession::ClipToldBy(const coplay::ClipNews &news)
{
	// On a network thread
	QMetaObject::invokeMethod(this, [this, news]() {
		QString name;
		const QVariantList players = GetCoPlayPlayers();
		for(const QVariant &v : players)
		{
			const QVariantMap m = v.toMap();
			if(m.value(QStringLiteral("slot")).toInt() == news.slot)
				name = m.value(QStringLiteral("name")).toString();
		}
		emit clipSavedBy(name.isEmpty() ? tr("Somebody") : name, news.seconds);
	}, Qt::QueuedConnection);
}
