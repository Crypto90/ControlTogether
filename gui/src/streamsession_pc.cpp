// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// This computer as the game source (docs/pc-source.md). Instead of a console session the
// session captures a window or a screen of this computer (PcCapture) and passes the picture
// and the sound on to the guests the way it passes a console's; the guests' controllers go to
// virtual controllers on this computer (VirtualPads). The host plays on their own controller,
// which the game sees directly.

#include "streamsession.h"
#include <coplay/socket.h>
#include "livestream.h"
#include "clippieces.h"
#include "pcsource.h"
#include "pcinput.h"
#include "virtualpads.h"
#include "shareframe.h"
#include "friends.h"

#include <coplay/desktop.h>
#include <coplay/gamecomputer.h>
#include <coplay/host.h>
#include <chiaki/time.h>

#include <QTimer>

#include <algorithm>

#ifndef _WIN32
#include <unistd.h>
#endif

/** How often the game in the shared window or on the shared screen is looked for again. */
static const int kGameCheckMs = 15000;

bool StreamSession::HasConsole() const
{
	return !IsCoPlayGuest() && !pc_source && !asleep_room;
}

// ------------------------------------------------------------------ the room of a console that sleeps

void StreamSession::AsleepStart()
{
	// Open for guests at once: there is no picture to wait for
	ChiakiEvent connected = {};
	connected.type = CHIAKI_EVENT_CONNECTED;
	Event(&connected);
}

void StreamSession::AsleepFinish(ChiakiQuitReason reason)
{
	if(asleep_finished)
		return;
	asleep_finished = true;
	if(reason == CHIAKI_QUIT_REASON_STOPPED)
		stop_requested = true;
	ChiakiEvent quit = {};
	quit.type = CHIAKI_EVENT_QUIT;
	quit.quit.reason = reason;
	Event(&quit);
}

QString StreamSession::GetPcSourceName() const
{
	return pc_target.value(QStringLiteral("title")).toString();
}

QString StreamSession::GetPcSourceKind() const
{
	return pc_target.value(QStringLiteral("kind")).toString();
}

/**
 * This computer's sound as Settings keeps it (Settings::GetCoPlayPcSound), for the capture: a program
 * chosen is found again among those that run now by its file (its process is another one each time);
 * one that does not run now: with what is shared.
 */
static PcSource::Target PcSoundFrom(const QVariantMap &saved)
{
	const QString kind = saved.value(QStringLiteral("kind")).toString();
	PcSource::Target t;
	if(kind == QLatin1String("none") || kind == QLatin1String("screen"))
	{
		t.kind = kind;
		return t;
	}
	if(kind != QLatin1String("window") && kind != QLatin1String("program"))
		return t;
	const PcSource::Target chosen = PcSource::Target::FromMap(saved);
	for(const PcSource::Target &p : PcProgramSound::Programs())
	{
		if(!chosen.app.isEmpty() && p.app.compare(chosen.app, Qt::CaseInsensitive) == 0)
			return p;
	}
	return t;
}

QVariantMap StreamSession::GetCoPlayPcSound() const
{
	QVariantMap m;
	const QString kind = pc_target.value(QStringLiteral("kind")).toString();
	// Not a capture card's or the test picture's: their sound is their own
	m[QStringLiteral("available")] = pc_source && !gc_remote && pc_capture && kind != QLatin1String("device") && kind != QLatin1String("test")
		&& PcProgramSound::Unsupported().isEmpty();
	m[QStringLiteral("from")] = pc_sound_from;
	m[QStringLiteral("what")] = pc_sound_what;
	m[QStringLiteral("window")] = kind == QLatin1String("window");
	return m;
}

void StreamSession::setCoPlayPcSound(const QVariantMap &from)
{
	if(!pc_capture || !GetCoPlayPcSound().value(QStringLiteral("available")).toBool())
		return;
	pc_sound_from = from;
	pc_sound_what.clear();
	pc_capture->SetSound(PcSoundFrom(from));
	emit CoPlayPcSoundChanged();
}

void StreamSession::PcStart()
{
	// A game computer: the picture comes from there (streamsession_gc.cpp)
	if(gc_remote)
	{
		GcStart();
		return;
	}
	const PcSource::Target chosen = PcSource::Target::FromMap(pc_target);
	const PcSource::Target target = PcSource::Find(chosen);
	if(!target.Valid())
	{
		PcFinish(CHIAKI_QUIT_REASON_STREAM_CONNECTION_UNKNOWN,
			tr("\"%1\" is not open any more. Choose what to share again on the Host page.").arg(chosen.title));
		return;
	}
	pc_target = target.ToMap();

	// The guests' controllers on this computer. Without the driver they can still watch.
	// What is plugged into a capture device cannot take controllers from here: nobody's
	// controller is plugged in for it.
	pc_pads = target.kind == QLatin1String("device") ? nullptr : std::make_unique<VirtualPads>();
	std::string pads_error;
	if(!pc_pads)
		pc_pads_problem.clear();
	else if(pc_pads->Open(&pads_error))
	{
		pc_pads_problem.clear();
		pc_pads->on_rumble = [this](int index, uint8_t left, uint8_t right) { PcOnRumble(index, left, right); };
	}
	else
	{
		pc_pads_problem = QString::fromStdString(pads_error);
		pc_pads.reset();
		CHIAKI_LOGW(GetChiakiLog(), "This computer: no controllers for the guests: %s", pads_error.c_str());
	}

	// Open for guests before the first picture, so that it already reaches them
	ChiakiEvent connected = {};
	connected.type = CHIAKI_EVENT_CONNECTED;
	Event(&connected);
	PcPlugPads();

	// Friends' mouse and keyboard, where the host wants them (Host page) and for whom it lets (coplaySetKeyMouse)
	if(coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr)
		host->SetKeyMouseOn(pc_key_mouse);
	if(pc_key_mouse)
	{
		pc_input = std::make_unique<PcInput>(target);
		std::string input_error;
		if(!pc_input->Open(&input_error))
		{
			CHIAKI_LOGW(GetChiakiLog(), "This computer: no mouse and keyboard for the guests: %s", input_error.c_str());
			pc_input.reset();
		}
	}

	PcCapture::Config config;
	config.target = target;
	config.width = pc_width;
	config.height = pc_height;
	config.fps = pc_fps;
	config.video_kbps = pc_video_kbps;
	config.portal_fd = pc_portal_fd;
	config.portal_node = pc_portal_node;
	config.sound_from = PcSoundFrom(pc_sound_from);
	PcCapture::Callbacks callbacks;
	// On the capture's threads
	callbacks.on_video = [this](const uint8_t *data, size_t size) {
		// To the guests, and to this computer's own picture of what they see
		CoPlayVideoSampleCb(const_cast<uint8_t *>(data), size, 0, false, this);
	};
	callbacks.on_audio = [this](const uint8_t *data, size_t size) {
		if(coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr)
			host->PushAudio(data, size);
	};
	// The same sound as it is: this computer plays it itself, so nothing else here hands it to a live stream
	callbacks.on_samples = [](const int16_t *samples, size_t frames) {
		live::Engine::Get().PushGameAudio(samples, frames, static_cast<int>(PcCapture::kAudioChannels), static_cast<int>(PcCapture::kAudioRate));
		ClipPieces().Audio(coplay::kClipGame, samples, frames, PcCapture::kAudioChannels, PcCapture::kAudioRate, coplay::NowMs());
	};
	callbacks.on_error = [this](const std::string &why) {
		const QString text = QString::fromStdString(why);
		QMetaObject::invokeMethod(this, [this, text]() {
			PcFinish(CHIAKI_QUIT_REASON_STREAM_CONNECTION_UNKNOWN, tr("Sharing this computer stopped: %1").arg(text));
		}, Qt::QueuedConnection);
	};
	ChiakiLog *session_log = GetChiakiLog();
	callbacks.on_log = [session_log](const std::string &line) {
		CHIAKI_LOGI(session_log, "This computer: %s", line.c_str());
	};
	pc_capture = std::make_unique<PcCapture>(config, callbacks);
	std::string error;
	if(!pc_capture->Start(&error))
	{
		pc_capture.reset();
		PcFinish(CHIAKI_QUIT_REASON_STREAM_CONNECTION_UNKNOWN,
			tr("The picture of this computer cannot be shared. Try a game's window instead of the whole screen, or the other way round.")
				+ QLatin1Char('\n') + QString::fromStdString(error));
		return;
	}
	// The room panel's Sound and Bit rate can be chosen now
	emit CoPlayPcSoundChanged();
	emit CoPlayBitrateChanged();
	// Windows: our frame shows what is shared, in the app's colours (its own yellow one is off)
	ShareFrame::Show(PcSource::Target::FromMap(pc_target), pc_frame_keep);

	// Which game runs, for the room and the others: now, and again now and then
	auto check_game = [this]() {
		if(!pc_capture)
			return;
		const PcSource::Game game = PcSource::DetectGame(PcSource::Target::FromMap(pc_target));
		if(game.title != pc_game)
		{
			pc_game = game.title;
			if(!pc_game.isEmpty())
				CHIAKI_LOGI(GetChiakiLog(), "This computer: playing %s", qPrintable(pc_game));
			SetCoPlayRoomGame(pc_game, QString());
			emit PcGameChanged(pc_game);
		}
	};
	check_game();
	auto game_timer = new QTimer(this);
	game_timer->setInterval(kGameCheckMs);
	connect(game_timer, &QTimer::timeout, this, check_game);
	game_timer->start();
}

void StreamSession::PcStop()
{
	if(gc_remote)
	{
		GcStop();
		return;
	}
	// Nothing a guest held stays held
	pc_input.reset();
	pc_key_mouse_guests.clear();
	pc_mouse_owner = 0;
	if(remote_pointer)
		remote_pointer->Reset();
	if(pc_capture)
	{
		pc_capture->Stop();
		pc_capture.reset();
		ShareFrame::Hide();
	}
	if(pc_pads)
	{
		pc_pads->Close();
		pc_pads.reset();
	}
	// Linux: the system's screen sharing ends with the session
#ifndef _WIN32
	if(pc_portal_fd >= 0)
	{
		close(pc_portal_fd);
		pc_portal_fd = -1;
	}
#endif
	pc_portal.reset();
}

void StreamSession::PcFinish(ChiakiQuitReason reason, const QString &why)
{
	if(pc_finished)
		return;
	pc_finished = true;
	if(reason == CHIAKI_QUIT_REASON_STOPPED)
		stop_requested = true;
	// What went wrong, also for the log: the sentence and the technical reason on one line
	if(chiaki_quit_reason_is_error(reason) && !why.isEmpty())
		CHIAKI_LOGE(GetChiakiLog(), "This computer: %s", QString(why).replace(QLatin1Char('\n'), QStringLiteral(" | ")).toUtf8().constData());
	PcStop();
	// Ends like a console session: the guests are told, the app closes the stream
	const QByteArray text = why.toUtf8();
	ChiakiEvent quit = {};
	quit.type = CHIAKI_EVENT_QUIT;
	quit.quit.reason = reason;
	quit.quit.reason_str = text.isEmpty() ? nullptr : text.constData();
	Event(&quit);
}

void StreamSession::PcPlugPads()
{
	// A game computer plugs as many as the controllers it gets (GcUpdatePads())
	if(gc_remote)
	{
		PcAssignPlayers();
		GcUpdatePads();
		return;
	}
	if(!pc_source || !pc_pads)
		return;
	coplay::Host *host = CoPlayHost();
	const bool each = host && host->GetMixMode() == coplay::MixMode::EachOwn;
	// Each their own: players 2, 3 and 4 (the host is 1), given out as guests come (PcAssignPlayers).
	// Otherwise the one controller the guests share. They are plugged in that order, so that the
	// game numbers them the same way.
	const int count = each ? VirtualPads::kMaxPads - 1 : 1;
	pc_pads->SetCount(count);
	PcAssignPlayers();
	PcUpdatePads();
}

void StreamSession::PcAssignPlayers()
{
	coplay::Host *host = pc_source && IsCoPlayHosting() ? CoPlayHost() : nullptr;
	if(!host || host->GetMixMode() != coplay::MixMode::EachOwn)
		return;
	const int pads = VirtualPads::kMaxPads - 1;
	std::vector<uint8_t> places;
	for(const coplay::GuestInfo &g : host->Guests())
		places.push_back(g.slot);
	std::map<uint8_t, int> players;
	{
		std::lock_guard<std::mutex> lock(pc_players_mutex);
		for(auto it = pc_pad_of.begin(); it != pc_pad_of.end();)
		{
			if(std::find(places.begin(), places.end(), it->first) == places.end())
				it = pc_pad_of.erase(it);
			else
				++it;
		}
		// Newcomers, in the order they came: the lowest player nobody is
		for(uint8_t slot : places)
		{
			if(pc_pad_of.count(slot))
				continue;
			int free_pad = -1;
			for(int pad = 0; pad < pads && free_pad < 0; pad++)
			{
				bool taken = false;
				for(const auto &e : pc_pad_of)
					taken = taken || e.second == pad;
				// A game computer: the controllers here that are players of their own have theirs
				for(const auto &e : gc_local_pad_of)
					taken = taken || e.second == pad;
				if(!taken)
					free_pad = pad;
			}
			pc_pad_of[slot] = free_pad;
		}
		players = pc_pad_of;
	}
	// Their controller's lights and everybody's list say which player they are (0 is player 1)
	for(const auto &e : players)
		host->SetGuestPlayerIndex(e.first, e.second >= 0 ? static_cast<uint8_t>(e.second + 1) : coplay::Host::kNoPlayer);
}

int StreamSession::PcPlayerOf(uint8_t slot)
{
	coplay::Host *host = pc_source ? CoPlayHost() : nullptr;
	// A game computer with controllers here that are players of their own: the host is player 1 there
	if(slot == 0 && gc_remote)
	{
		std::lock_guard<std::mutex> lock(pc_players_mutex);
		for(const auto &e : gc_local_pad_of)
		{
			if(e.second >= 0)
				return 1;
		}
	}
	if(!host || host->GetMixMode() != coplay::MixMode::EachOwn)
		return 0;
	if(slot == 0)
		return 1;
	std::lock_guard<std::mutex> lock(pc_players_mutex);
	auto it = pc_pad_of.find(slot);
	return it != pc_pad_of.end() && it->second >= 0 ? it->second + 2 : 0;
}

void StreamSession::coplaySetPlayerNumber(int slot, int number)
{
	const int pads = VirtualPads::kMaxPads - 1;
	if(!pc_source || slot < 1 || slot > 255 || number < 2 || number > pads + 1)
		return;
	const int pad = number - 2;
	{
		std::lock_guard<std::mutex> lock(pc_players_mutex);
		auto mine = pc_pad_of.find(static_cast<uint8_t>(slot));
		if(mine == pc_pad_of.end())
			return;
		const int old = mine->second;
		for(auto &e : pc_pad_of)
		{
			if(e.first != slot && e.second == pad)
				e.second = old;
		}
		// A controller at the host's side (a game computer) that has that player swaps too
		for(auto &e : gc_local_pad_of)
		{
			if(e.second == pad)
			{
				if(old >= 0 && static_cast<size_t>(old) < gc_local_pads.size() && static_cast<size_t>(pad) < gc_local_pads.size())
					std::swap(gc_local_pads[static_cast<size_t>(old)], gc_local_pads[static_cast<size_t>(pad)]);
				e.second = old;
			}
		}
		mine->second = pad;
	}
	PcAssignPlayers();
	PcUpdatePads();
	CoPlayUpdatePlayers();
}

void StreamSession::PcUpdatePads()
{
	if(gc_remote)
	{
		GcUpdatePads();
		return;
	}
	if(!pc_pads)
		return;
	coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr;
	if(!host)
	{
		for(int i = 0; i < pc_pads->Count(); i++)
			pc_pads->Set(i, coplay::PadState());
		return;
	}
	if(host->GetMixMode() == coplay::MixMode::EachOwn)
	{
		std::map<uint8_t, int> players;
		{
			std::lock_guard<std::mutex> lock(pc_players_mutex);
			players = pc_pad_of;
		}
		for(int i = 0; i < pc_pads->Count(); i++)
		{
			coplay::PadState state;
			for(const auto &e : players)
			{
				if(e.second == i)
					state = host->GuestInput(e.first);
			}
			pc_pads->Set(i, state);
		}
		return;
	}
	// Together, one at a time, or only the host: what the guests play, the host's own
	// controller is already in the game
	pc_pads->Set(0, host->GuestsInput());
}

void StreamSession::coplaySetKeyMouse(int slot, bool allowed)
{
	coplay::Host *host = pc_source && IsCoPlayHosting() ? CoPlayHost() : nullptr;
	if(!host || slot < 1 || slot > 255)
		return;
	host->SetGuestKeyMouse(static_cast<uint8_t>(slot), allowed);
	CoPlayUpdatePlayers();
}

/** A guest's friends fingerprint as the friends list writes it (base64url); empty until it proved who it is. */
static QString FriendFp(const coplay::GuestInfo &g)
{
	return g.friend_proven ? QString::fromStdString(coplay::Base64UrlEncode(g.friend_fp.data(), g.friend_fp.size())) : QString();
}

void StreamSession::coplaySetDesktop(int slot, bool allowed)
{
	// The host's own choice for this player: taken back, Friends may control this computer does not
	// give it again this session; given, it is the host's, and stays when that switch goes off
	coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr;
	if(!host)
		return;
	QString fp;
	for(const coplay::GuestInfo &g : host->Guests())
	{
		if(g.slot == slot)
			fp = FriendFp(g);
	}
	desktop_by_friends.remove(slot);
	if(!fp.isEmpty())
	{
		if(allowed)
			desktop_kept_from.remove(fp);
		else
			desktop_kept_from.insert(fp);
	}
	if(allowed)
		desktop_kept_from_slots.remove(slot);
	else if(fp.isEmpty())
		desktop_kept_from_slots.insert(slot);
	CoPlayGiveDesktop(slot, allowed);
}

bool StreamSession::CoPlayGiveDesktop(int slot, bool allowed)
{
	coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr;
	if(!host || slot < 1 || slot > 255 || (allowed && !GetCoPlayDesktopPossible()))
		return false;
	// This computer: the way into it may not be open yet (mouse and keyboard for games are off).
	// Not for a game computer, whose own service puts it in there: nothing here may open this
	// computer's input in a game computer's session
	if(allowed && pc_source && !gc_remote && !pc_input)
	{
		const PcSource::Target target = PcSource::Find(PcSource::Target::FromMap(pc_target));
		auto input = std::make_unique<PcInput>(target);
		std::string error;
		if(!input->Open(&error))
		{
			const QString problem = PcInput::Problem();
			CHIAKI_LOGW(GetChiakiLog(), "Remote desktop: cannot control this computer: %s", error.c_str());
			emit CoPlayNotice(problem.isEmpty() ? tr("Your friend cannot control this computer: %1").arg(QString::fromStdString(error)) : problem);
			PcInput::AskPermission();
			return false;
		}
		pc_input = std::move(input);
	}
	host->SetGuestDesktop(static_cast<uint8_t>(slot), allowed);
	if(!allowed)
		pc_desktop_active_ms.erase(static_cast<uint8_t>(slot));
	CHIAKI_LOGI(GetChiakiLog(), "Remote desktop: player %d %s", slot, allowed ? "may control this computer" : "may not control this computer any more");
	CoPlayUpdatePlayers();
	emit CoPlayChanged();
	return true;
}

void StreamSession::coplayStopDesktop()
{
	coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr;
	if(!host)
		return;
	// Stop is for everybody: friends who join later do not get it by the switch either
	if(desktop_for_friends)
	{
		desktop_for_friends = false;
		host->SetFriendCheck(nullptr);
		CHIAKI_LOGI(GetChiakiLog(), "Remote desktop: friends may not control this computer any more (Stop)");
	}
	desktop_by_friends.clear();
	for(const coplay::GuestInfo &g : host->Guests())
	{
		if(g.desktop)
			host->SetGuestDesktop(g.slot, false);
	}
	pc_desktop_active_ms.clear();
	CHIAKI_LOGI(GetChiakiLog(), "Remote desktop: taken back from everybody");
	CoPlayUpdatePlayers();
	emit CoPlayChanged();
}

void StreamSession::SetFriends(FriendsClient *friends)
{
	friends_list = friends;
	// Somebody became a friend, or is none any more (removed, blocked), while the switch is on
	if(friends)
		connect(friends, &FriendsClient::changed, this, [this] {
			if(desktop_for_friends)
				CoPlayApplyFriendsDesktop();
		});
}

void StreamSession::coplaySetFriendsDesktop(bool on)
{
	coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr;
	coplay::friends::Identity identity;
	// Only where remote desktop is possible, and only with friends switched on: they prove who they are
	if(!host || on == desktop_for_friends
		|| (on && (!GetCoPlayDesktopPossible() || !friends_list || !friends_list->SessionIdentity(identity))))
	{
		emit CoPlayChanged(); // the switch shows what it is
		return;
	}
	desktop_for_friends = on;
	host->SetFriendCheck(on ? &identity : nullptr);
	CHIAKI_LOGI(GetChiakiLog(), "Remote desktop: friends %s (this session)",
		on ? "may control this computer" : "may not control this computer any more");
	if(on)
	{
		desktop_told_about.clear();
		CoPlayApplyFriendsDesktop(); // who proved it before, this session
	}
	else
	{
		// Off: from those it gave it to; whom the host let one by one keeps it
		for(const coplay::GuestInfo &g : host->Guests())
		{
			const auto given = desktop_by_friends.constFind(g.slot);
			if(g.desktop && given != desktop_by_friends.constEnd() && *given == FriendFp(g))
				CoPlayGiveDesktop(g.slot, false);
		}
		desktop_by_friends.clear();
	}
	emit CoPlayChanged();
}

void StreamSession::CoPlayApplyFriendsDesktop()
{
	coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr;
	if(!host)
		return;
	const std::vector<coplay::GuestInfo> guests = host->Guests();
	// Who the host took it back from before they proved who they are: only while they are here
	QSet<int> present;
	for(const coplay::GuestInfo &g : guests)
		present.insert(g.slot);
	desktop_kept_from_slots.intersect(present);
	// What holds for one connection goes with it
	for(QMap<int, QString> *places : { &desktop_by_friends, &desktop_told_about })
		places->removeIf([&present](const QMap<int, QString>::iterator it) { return !present.contains(it.key()); });
	if(!desktop_for_friends)
		return;
	// Friends switched off on this computer meanwhile: nobody can be a friend any more
	if(!friends_list || !friends_list->Enabled())
	{
		coplaySetFriendsDesktop(false);
		return;
	}
	QStringList by_hand;
	for(const coplay::GuestInfo &g : guests)
	{
		const QString fp = FriendFp(g);
		if(fp.isEmpty())
			continue;
		// Taken back in the player's menu before it proved who it is: that holds for who it is
		if(desktop_kept_from_slots.remove(g.slot))
			desktop_kept_from.insert(fp);
		const bool friend_now = friends_list->IsFriend(fp);
		if(!g.desktop && friend_now && !desktop_kept_from.contains(fp) && !g.line_certain)
		{
			// Their proof came over a connection somebody else could sit on (an older app, a relay): the host decides by hand
			if(desktop_told_about.value(g.slot) != fp)
			{
				desktop_told_about.insert(g.slot, fp);
				CHIAKI_LOGI(GetChiakiLog(), "Remote desktop: %s, on your friends list as %s, joined with an older app or through a relay: only by hand",
					g.name.c_str(), qPrintable(friends_list->FriendName(fp)));
				const QString name = friends_list->FriendName(fp), here = QString::fromStdString(g.name);
				by_hand.append(name == here ? name : tr("%1 (here as %2)").arg(name, here));
			}
		}
		else if(!g.desktop && friend_now && !desktop_kept_from.contains(fp))
		{
			if(!CoPlayGiveDesktop(g.slot, true))
			{
				// This computer's input does not open (the notice says why): every friend would only repeat it
				coplaySetFriendsDesktop(false);
				return;
			}
			desktop_by_friends.insert(g.slot, fp);
			// Under the name the room sees, and the one on the friends list, which only the friend can prove
			CHIAKI_LOGI(GetChiakiLog(), "Remote desktop: %s, on your friends list as %s, may control this computer",
				g.name.c_str(), qPrintable(friends_list->FriendName(fp)));
		}
		else if(g.desktop && !friend_now && desktop_by_friends.value(g.slot) == fp)
		{
			desktop_by_friends.remove(g.slot);
			CoPlayGiveDesktop(g.slot, false); // no friend any more: what the switch gave goes
		}
	}
	// One note for all of them: a newer one takes the place of the one before
	if(!by_hand.isEmpty())
		emit CoPlayNotice((gc_remote ? tr("On your friends list, but joined with an older app or through a relay: %1. If it is really them, click their name under Players and choose Let them control the game computer.")
			: tr("On your friends list, but joined with an older app or through a relay: %1. If it is really them, click their name under Players and choose Let them control this computer."))
			.arg(by_hand.join(QStringLiteral(", "))));
}

void StreamSession::coplayLookForFriends()
{
	coplay::Host *host = IsCoPlayHosting() ? CoPlayHost() : nullptr;
	coplay::friends::Identity identity;
	// (with Friends may control this computer they are asked all the time)
	if(!host || desktop_for_friends || !friends_list || !friends_list->SessionIdentity(identity))
		return;
	host->SetFriendCheck(&identity);
	QTimer::singleShot(30000, this, [this] {
		if(IsCoPlayHosting() && !desktop_for_friends)
			CoPlayHost()->SetFriendCheck(nullptr);
	});
}

void StreamSession::CoPlayNewInviteWithout(const QString &fp, const QString &name)
{
	coplay::Host *host = CoPlayHost();
	if(!host)
		return;
	coplay::friends::Id16 id{};
	std::vector<uint8_t> bytes;
	if(coplay::Base64UrlDecode(fp.toStdString(), bytes) && bytes.size() == id.size())
		std::copy(bytes.begin(), bytes.end(), id.begin());
	const QString known_as = QString::fromStdString(coplay::PlainName(name.toStdString())).simplified();
	const std::vector<coplay::GuestInfo> here = host->Guests();
	const coplay::FriendInRoom found = coplay::FindFriend(here, id, [&known_as](const std::string &guest) {
		return !known_as.isEmpty() && QString::fromStdString(guest).simplified().compare(known_as, Qt::CaseInsensitive) == 0;
	});
	for(const coplay::GuestInfo &g : found.guests)
	{
		CHIAKI_LOGI(GetChiakiLog(), "Play Together: %s, no friend any more, leaves the room", g.name.c_str());
		coplayBlock(g.slot);
	}
	CoPlayNewInvite(found.NewKey());
	// The room is back, and the others are still on their way
	if(here.empty() && GetCoPlayHadFriend())
		emit CoPlayNotice(CoPlayInviteForThoseWhoWereIn());
	if(found.unsure)
		emit CoPlayNotice(tr("Nobody in your session was recognised as %1. If one of the players is them, remove that player. Who is in may need the new invite from you once their connection breaks.")
			.arg(known_as.isEmpty() ? tr("this player") : known_as));
}

bool StreamSession::GetCoPlayDesktopPossible() const
{
	// A computer's picture (a game on this one, or a game computer that takes it) in a session only
	// friends get into
	return IsCoPlayHosting() && (gc_remote ? gc_client && gc_takes_desktop : pc_source) && !GetCoPlayPublic();
}

QStringList StreamSession::GetCoPlayDesktopGuests() const
{
	QStringList names;
	for(const QVariant &v : GetCoPlayPlayers())
	{
		const QVariantMap p = v.toMap();
		if(p.value(QStringLiteral("desktop")).toBool())
			names.append(p.value(QStringLiteral("name")).toString());
	}
	return names;
}

coplay::DesktopPointer &StreamSession::RemotePointer()
{
	if(!remote_pointer)
	{
		// Into what is shared: this computer's own input, or the game computer's (Desktop packets)
		coplay::DesktopPointer::Out out;
		out.apply = [this](const coplay::KeyMouseState &s, int wheel_y, int wheel_x) {
			if(gc_remote)
			{
				if(gc_client)
					gc_client->MoveDesktop(s, wheel_y, wheel_x);
			}
			else if(pc_input)
				pc_input->ApplyDesktop(s.x, s.y, wheel_y, wheel_x, s.buttons, s.keys);
		};
		out.let_go = [this]() {
			if(gc_remote)
			{
				if(gc_client)
					gc_client->LetGoDesktop();
			}
			else if(pc_input)
				pc_input->ReleaseAll();
		};
		remote_pointer = std::make_unique<coplay::DesktopPointer>(out);
	}
	return *remote_pointer;
}

void StreamSession::PcDesktop(const coplay::KeyMouseUpdate &u)
{
	const uint64_t now = chiaki_time_now_monotonic_ms();
	if(u.gone)
	{
		pc_desktop_active_ms.erase(u.slot);
		RemotePointer().Leave(u.slot);
		return;
	}
	// One pointer: whoever has it keeps it while they use it; a guest gets it once it rests, the
	// host's own mouse on its game computer at once (Control the game computer)
	if(!RemotePointer().Update(u.slot, u.state, u.wheel_y, u.wheel_x, now))
		return;
	const bool was_active = pc_desktop_active_ms.count(u.slot) && now - pc_desktop_active_ms[u.slot] < 3000;
	pc_desktop_active_ms[u.slot] = now;
	if(!was_active)
		emit CoPlayChanged();
}

void StreamSession::PcKeyMouse(const coplay::KeyMouseUpdate &u)
{
	// Remote desktop: its own way
	if(u.desktop)
	{
		PcDesktop(u);
		return;
	}
	if(!pc_input)
		return;
	const uint64_t now = chiaki_time_now_monotonic_ms();
	int dx = 0, dy = 0, wheel_y = 0, wheel_x = 0;
	if(u.gone)
	{
		pc_key_mouse_guests.erase(u.slot);
		if(pc_mouse_owner == u.slot)
			pc_mouse_owner = 0;
	}
	else
	{
		PcKeyMouseGuest &g = pc_key_mouse_guests[u.slot];
		const bool uses_mouse = u.dx || u.dy || u.wheel_y || u.wheel_x || u.state.buttons != g.buttons;
		g.keys = u.state.keys;
		g.buttons = u.state.buttons;
		if(uses_mouse)
		{
			// One mouse: whoever has it keeps it while they use it; somebody else gets it once it rests
			auto owner = pc_key_mouse_guests.find(pc_mouse_owner);
			const bool free = owner == pc_key_mouse_guests.end()
				|| (owner->second.buttons == 0 && now - pc_mouse_owner_ms > 500);
			if(pc_mouse_owner == u.slot || free)
			{
				pc_mouse_owner = u.slot;
				pc_mouse_owner_ms = now;
				dx = u.dx;
				dy = u.dy;
				wheel_y = u.wheel_y;
				wheel_x = u.wheel_x;
			}
		}
	}
	// Keys from everybody together, the buttons of whoever has the mouse
	std::vector<uint8_t> keys;
	for(const auto &e : pc_key_mouse_guests)
		keys.insert(keys.end(), e.second.keys.begin(), e.second.keys.end());
	auto owner = pc_key_mouse_guests.find(pc_mouse_owner);
	const uint8_t buttons = owner != pc_key_mouse_guests.end() ? owner->second.buttons : 0;
	pc_input->Apply(dx, dy, wheel_y, wheel_x, buttons, keys);
}

void StreamSession::PcOnRumble(int index, uint8_t left, uint8_t right)
{
	// On the driver's thread; the host is safe to call from any
	coplay::Host *host = CoPlayHost();
	if(!host || !IsCoPlayHosting())
		return;
	if(host->GetMixMode() == coplay::MixMode::EachOwn)
	{
		// To whoever drives that controller
		std::lock_guard<std::mutex> lock(pc_players_mutex);
		for(const auto &e : pc_pad_of)
		{
			if(e.second == index)
				host->SetGuestRumble(e.first, left, right);
		}
	}
	else if(index == 0)
		host->SetRumble(left, right);
}
