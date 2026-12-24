// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <coplay/viewerqueue.h>

#include <coplay/crypto.h>

#include <algorithm>
#include <cctype>

namespace coplay
{

namespace
{

std::string RandomTicket()
{
	uint8_t bytes[16];
	if(!RandomBytes(bytes, sizeof(bytes)))
		return std::string();
	static const char hex[] = "0123456789abcdef";
	std::string out;
	for(uint8_t b : bytes)
	{
		out.push_back(hex[b >> 4]);
		out.push_back(hex[b & 15]);
	}
	return out;
}

bool Own(int8_t own, bool everybody)
{
	return own < 0 ? everybody : own != 0;
}

} // namespace

std::string QueueEntry::Shown() const
{
	if(!twitch_name.empty())
		return twitch_name;
	if(!twitch_login.empty())
		return twitch_login;
	if(!name.empty())
		return name;
	return "Viewer";
}

void QueueEntry::Unname()
{
	twitch_id.clear();
	twitch_login.clear();
	twitch_name.clear();
	badges = 0;
}

const char *QueueStateName(QueueState state)
{
	switch(state)
	{
		case QueueState::Waiting: return "wait";
		case QueueState::Next: return "next";
		case QueueState::Called: return "called";
		case QueueState::Playing: return "playing";
		case QueueState::Missed: return "missed";
		case QueueState::Done: return "done";
		case QueueState::Removed: return "removed";
	}
	return "wait";
}

const char *QueueAccountFrom(const std::string &account)
{
	if(account.empty())
		return "";
	if(account[0] == 't')
		return "tiktok";
	return account.compare(0, 2, "UC") == 0 ? "youtube" : "twitch";
}

std::string QueueOffText(bool room_link)
{
	return std::string("The viewer queue is off, so there is a new invite: the one its viewers had no longer works. Who is in has the new one")
		+ (room_link ? ", and your room link leads to your room again." : ".");
}

std::string JoinCommandCode(const std::string &text)
{
	size_t i = 0;
	while(i < text.size() && std::isspace(static_cast<unsigned char>(text[i])))
		i++;
	static const std::string command = "!join";
	if(text.size() - i < command.size())
		return std::string();
	for(size_t k = 0; k < command.size(); k++)
	{
		if(std::tolower(static_cast<unsigned char>(text[i + k])) != command[k])
			return std::string();
	}
	i += command.size();
	if(i < text.size() && !std::isspace(static_cast<unsigned char>(text[i])))
		return std::string();
	while(i < text.size() && std::isspace(static_cast<unsigned char>(text[i])))
		i++;
	std::string code;
	while(i < text.size() && std::isalnum(static_cast<unsigned char>(text[i])) && code.size() < 9)
		code.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(text[i++]))));
	// Exactly a code: four to eight letters and digits, then nothing or a space
	if(code.size() < 4 || code.size() > 8 || (i < text.size() && !std::isspace(static_cast<unsigned char>(text[i]))))
		return std::string();
	return code;
}

ViewerQueue::ViewerQueue(std::function<std::string()> new_ticket)
	: new_ticket(new_ticket ? std::move(new_ticket) : std::function<std::string()>(RandomTicket))
{
}

QueueEntry *ViewerQueue::FindMutable(const std::string &id)
{
	for(QueueEntry &e : entries)
	{
		if(e.id == id)
			return &e;
	}
	return nullptr;
}

const QueueEntry *ViewerQueue::Find(const std::string &id) const
{
	for(const QueueEntry &e : entries)
	{
		if(e.id == id)
			return &e;
	}
	return nullptr;
}

TicketRights ViewerQueue::RightsOf(const QueueEntry &e) const
{
	TicketRights r;
	r.microphone = Own(e.own.microphone, settings.everybody.microphone);
	r.camera = Own(e.own.camera, settings.everybody.camera);
	r.chat = Own(e.own.chat, settings.everybody.chat);
	return r;
}

bool ViewerQueue::Eligible(const QueueEntry &e) const
{
	return e.InLine() && (!settings.twitch_only || !e.twitch_id.empty());
}

void ViewerQueue::Order(std::vector<QueueEntry *> &line) const
{
	const bool first = settings.subscribers_first;
	std::stable_sort(line.begin(), line.end(), [first](const QueueEntry *a, const QueueEntry *b) {
		if(first)
		{
			const bool ab = a->badges != 0;
			const bool bb = b->badges != 0;
			if(ab != bb)
				return ab;
		}
		return a->joined_ms < b->joined_ms;
	});
}

std::vector<const QueueEntry *> ViewerQueue::Line() const
{
	std::vector<QueueEntry *> line;
	for(const QueueEntry &e : entries)
	{
		if(e.InLine())
			line.push_back(const_cast<QueueEntry *>(&e));
	}
	Order(line);
	// Who may be called first, then who waits for its Twitch name
	std::stable_partition(line.begin(), line.end(), [this](const QueueEntry *e) { return Eligible(*e); });
	return std::vector<const QueueEntry *>(line.begin(), line.end());
}

std::vector<const QueueEntry *> ViewerQueue::Players() const
{
	std::vector<const QueueEntry *> out;
	for(const QueueEntry &e : entries)
	{
		if(e.Plays())
			out.push_back(&e);
	}
	std::sort(out.begin(), out.end(), [](const QueueEntry *a, const QueueEntry *b) { return a->called_ms < b->called_ms; });
	return out;
}

int ViewerQueue::PlaceOf(const QueueEntry &e) const
{
	if(!e.InLine())
		return 0;
	const std::vector<const QueueEntry *> line = Line();
	for(size_t i = 0; i < line.size(); i++)
	{
		if(line[i] == &e)
			return static_cast<int>(i + 1);
	}
	return 0;
}

void ViewerQueue::MarkNext()
{
	const std::vector<const QueueEntry *> line = Line();
	int next = std::max(1, settings.seats);
	for(const QueueEntry *c : line)
	{
		QueueEntry *e = const_cast<QueueEntry *>(c);
		if(next > 0 && Eligible(*e))
		{
			e->state = QueueState::Next;
			next--;
		}
		else
			e->state = QueueState::Waiting;
	}
}

void ViewerQueue::SendRights(const QueueEntry &e, QueueActions &a)
{
	if(e.state == QueueState::Playing && e.slot)
		a.rights.push_back({ e.slot, RightsOf(e) });
	a.changed = true;
}

void ViewerQueue::Call(QueueEntry &e, uint64_t now_ms, QueueActions &a)
{
	e.state = QueueState::Called;
	e.ticket = new_ticket();
	e.called_ms = now_ms;
	e.slot = 0;
	e.away_ms = 0;
	e.round = round;
	a.calls.push_back({ e.id, e.ticket, RightsOf(e) });
	a.changed = true;
}

void ViewerQueue::Fill(uint64_t now_ms, QueueActions &a)
{
	int free = std::max(1, settings.seats) - static_cast<int>(Players().size());
	if(free <= 0)
		return;
	for(const QueueEntry *c : Line())
	{
		if(free <= 0)
			break;
		QueueEntry *e = const_cast<QueueEntry *>(c);
		if(!Eligible(*e))
			continue;
		Call(*e, now_ms, a);
		free--;
	}
	MarkNext();
}

void ViewerQueue::Finish(QueueEntry &e, QueueState to, QueueActions &a)
{
	if(!e.ticket.empty())
		a.drop_tickets.push_back(e.ticket);
	if(e.state == QueueState::Playing && e.slot)
		a.end_turns.push_back(e.slot);
	e.ticket.clear();
	e.slot = 0;
	e.away_ms = 0;
	e.state = to;
	a.changed = true;
}

void ViewerQueue::SetSettings(const QueueSettings &s, uint64_t now_ms, QueueActions &a)
{
	const QueueSettings before = settings;
	settings = s;
	settings.seats = std::max(1, std::min(s.seats, static_cast<int>(kRoomGuests)));
	// A right changed for everybody replaces each one's own of that kind
	const bool mic = before.everybody.microphone != settings.everybody.microphone;
	const bool cam = before.everybody.camera != settings.everybody.camera;
	const bool chat = before.everybody.chat != settings.everybody.chat;
	if(mic || cam || chat)
	{
		for(QueueEntry &e : entries)
		{
			if(mic)
				e.own.microphone = -1;
			if(cam)
				e.own.camera = -1;
			if(chat)
				e.own.chat = -1;
			SendRights(e, a);
		}
	}
	// A new time limit counts from the round's start; none: the round runs until the streamer ends it
	if(before.turn_ms != settings.turn_ms && round > 0)
		round_ends_ms = settings.turn_ms ? round_started_ms + settings.turn_ms : 0;
	// More seats while a round runs: more come in now; fewer: who plays finishes the round
	if(round > 0 && !Players().empty())
		Fill(now_ms, a);
	MarkNext();
	a.changed = true;
}

void ViewerQueue::Seen(const std::vector<QueueSeen> &line, uint64_t now_ms, QueueActions &a)
{
	for(QueueEntry &e : entries)
	{
		auto it = std::find_if(line.begin(), line.end(), [&](const QueueSeen &s) { return s.id == e.id; });
		const bool gone = it == line.end() || it->left;
		if(it != line.end())
		{
			if(e.ready != it->ready || e.name != it->name)
				a.changed = true;
			e.ready = it->ready;
			e.name = it->name;
			e.kind = it->kind;
			// Its device got a new code: the name that came with the one before goes with it
			if(!it->code.empty() && it->code != e.code)
			{
				e.code = it->code;
				e.Unname();
				a.changed = true;
			}
		}
		if(!gone)
			continue;
		// Who left the line leaves it; who was called and left misses the turn; who plays is the room's
		if(e.InLine())
			Finish(e, QueueState::Removed, a);
		else if(e.state == QueueState::Called)
		{
			Finish(e, QueueState::Missed, a);
			Fill(now_ms, a);
		}
	}
	for(const QueueSeen &s : line)
	{
		if(s.left || s.id.empty() || Find(s.id) || entries.size() >= kQueueMaxEntries)
			continue;
		QueueEntry e;
		e.id = s.id;
		e.code = s.code;
		e.name = s.name;
		e.kind = s.kind;
		e.ready = s.ready;
		e.joined_ms = now_ms;
		entries.push_back(std::move(e));
		a.changed = true;
	}
	Trim();
	MarkNext();
}

bool ViewerQueue::Proven(const std::string &code, const std::string &id, const std::string &login, const std::string &name,
	uint8_t badges, uint64_t now_ms, QueueActions &a)
{
	(void)now_ms;
	if(code.empty() || id.empty())
		return false;
	QueueEntry *proven = nullptr;
	for(QueueEntry &e : entries)
	{
		if(e.code == code && (e.InLine() || e.Plays()))
			proven = &e;
	}
	// The place is its device's: the first account that types its code gives it a name, no other after it
	if(!proven || (!proven->twitch_id.empty() && proven->twitch_id != id))
		return false;
	// A name is on one place in line: an older one stays in line with the name typed there
	for(QueueEntry &e : entries)
	{
		if(&e != proven && e.twitch_id == id && e.InLine())
			e.Unname();
	}
	proven->twitch_id = id;
	proven->twitch_login = login;
	proven->twitch_name = name;
	proven->badges = badges;
	MarkNext();
	a.changed = true;
	return true;
}

void ViewerQueue::InRoom(const std::vector<std::pair<std::string, uint8_t>> &tickets, uint64_t now_ms, QueueActions &a)
{
	for(QueueEntry &e : entries)
	{
		if(!e.Plays() || e.ticket.empty())
			continue;
		auto it = std::find_if(tickets.begin(), tickets.end(), [&](const std::pair<std::string, uint8_t> &t) { return t.first == e.ticket; });
		if(it != tickets.end())
		{
			if(e.state != QueueState::Playing || e.slot != it->second)
				a.changed = true;
			e.state = QueueState::Playing;
			e.slot = it->second;
			e.away_ms = 0;
		}
		else if(e.state == QueueState::Playing)
		{
			// Gone from the room: it may come back with its ticket for a while
			if(e.slot)
			{
				e.slot = 0;
				e.away_ms = now_ms;
				a.changed = true;
			}
			else if(e.away_ms && now_ms - e.away_ms >= kQueueAwayMs)
				Finish(e, QueueState::Done, a);
		}
	}
}

void ViewerQueue::RoundOver(uint64_t now_ms, QueueActions &a)
{
	for(QueueEntry &e : entries)
	{
		if(e.Plays())
			Finish(e, QueueState::Done, a);
	}
	round++;
	round_started_ms = now_ms;
	round_ends_ms = settings.turn_ms ? now_ms + settings.turn_ms : 0;
	Fill(now_ms, a);
	Trim();
	a.changed = true;
}

void ViewerQueue::KeepRound(uint64_t now_ms, QueueActions &a)
{
	round_started_ms = now_ms;
	round_ends_ms = settings.turn_ms ? now_ms + settings.turn_ms : 0;
	a.changed = true;
}

void ViewerQueue::Tick(uint64_t now_ms, QueueActions &a)
{
	// Nobody plays: the first ones are called (a new round)
	if(Players().empty())
	{
		bool someone = false;
		for(const QueueEntry &e : entries)
			someone = someone || Eligible(e);
		if(someone)
			RoundOver(now_ms, a);
		return;
	}
	if(round_ends_ms && now_ms >= round_ends_ms)
	{
		RoundOver(now_ms, a);
		return;
	}
	// Who was called and did not come: the next one plays instead
	bool missed = false;
	for(QueueEntry &e : entries)
	{
		if(settings.skip_absent && e.state == QueueState::Called && now_ms - e.called_ms >= kQueueCallMs)
		{
			Finish(e, QueueState::Missed, a);
			missed = true;
		}
		if(e.state == QueueState::Playing && !e.slot && e.away_ms && now_ms - e.away_ms >= kQueueAwayMs)
			Finish(e, QueueState::Done, a);
	}
	if(missed)
		Fill(now_ms, a);
}

void ViewerQueue::Remove(const std::string &id, QueueActions &a)
{
	QueueEntry *e = FindMutable(id);
	if(!e || e->state == QueueState::Removed)
		return;
	Finish(*e, QueueState::Removed, a);
	MarkNext();
}

void ViewerQueue::SetOwn(const std::string &id, QueueRight right, bool on, QueueActions &a)
{
	QueueEntry *e = FindMutable(id);
	if(!e)
		return;
	const int8_t v = on ? 1 : 0;
	switch(right)
	{
		case QueueRight::Microphone: e->own.microphone = v; break;
		case QueueRight::Camera: e->own.camera = v; break;
		case QueueRight::Chat: e->own.chat = v; break;
	}
	SendRights(*e, a);
}

void ViewerQueue::Close(QueueActions &a)
{
	for(QueueEntry &e : entries)
	{
		if(e.Plays())
			Finish(e, QueueState::Done, a);
		else if(e.InLine())
			e.state = QueueState::Removed;
	}
	a.changed = true;
}

void ViewerQueue::Trim()
{
	// What is over stays a while, so that its viewer hears of it; the oldest of it goes first
	size_t over = 0;
	for(const QueueEntry &e : entries)
		over += (!e.InLine() && !e.Plays()) ? 1 : 0;
	while(over > 100)
	{
		auto it = std::find_if(entries.begin(), entries.end(), [](const QueueEntry &e) { return !e.InLine() && !e.Plays(); });
		if(it == entries.end())
			break;
		entries.erase(it);
		over--;
	}
}

std::string QueueJsonString(const std::string &s)
{
	std::string out = "\"";
	for(unsigned char c : s)
	{
		switch(c)
		{
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			default:
				if(c < 0x20)
				{
					static const char hex[] = "0123456789abcdef";
					out += "\\u00";
					out += hex[c >> 4];
					out += hex[c & 15];
				}
				else
					out += static_cast<char>(c);
		}
	}
	return out + "\"";
}

namespace {

const char *JsonBool(bool b) { return b ? "true" : "false"; }

/** One entry as the streamer's window shows it (the desktop's EntryMap, the phones' EntryJson). */
std::string SharedEntry(const ViewerQueue &q, const QueueEntry &e, uint64_t now_ms, bool clocks)
{
	const TicketRights r = q.RightsOf(e);
	std::string j = "{\"id\":" + QueueJsonString(e.id) + ",\"name\":" + QueueJsonString(e.Shown()) + ",\"code\":" + QueueJsonString(e.code);
	j += ",\"kind\":" + QueueJsonString(e.kind) + ",\"ready\":" + JsonBool(e.ready) + ",\"twitch\":" + JsonBool(!e.twitch_id.empty())
		+ ",\"from\":" + QueueJsonString(QueueAccountFrom(e.twitch_id));
	j += std::string(",\"sub\":") + JsonBool(e.badges & kBadgeSubscriber) + ",\"vip\":" + JsonBool(e.badges & kBadgeVip)
		+ ",\"mod\":" + JsonBool(e.badges & kBadgeModerator);
	j += std::string(",\"state\":\"") + QueueStateName(e.state) + "\",\"place\":" + std::to_string(q.PlaceOf(e));
	j += ",\"slot\":" + std::to_string(e.slot) + ",\"away\":" + JsonBool(e.state == QueueState::Playing && e.slot == 0);
	j += ",\"since\":" + std::to_string(clocks && e.called_ms && now_ms > e.called_ms ? now_ms - e.called_ms : 0);
	j += std::string(",\"mic\":") + JsonBool(r.microphone) + ",\"camera\":" + JsonBool(r.camera) + ",\"chat\":" + JsonBool(r.chat);
	j += std::string(",\"ownMic\":") + JsonBool(e.own.microphone >= 0) + ",\"ownCamera\":" + JsonBool(e.own.camera >= 0)
		+ ",\"ownChat\":" + JsonBool(e.own.chat >= 0) + "}";
	return j;
}

} // namespace

std::string QueueStateJson(const ViewerQueue &q, const QueueSettings &settings, const QueueShared &shared, uint64_t now_ms, bool clocks)
{
	const QueueSettings &s = shared.on ? q.Settings() : settings;
	std::string j = std::string("{\"on\":") + JsonBool(shared.on) + ",\"id\":" + QueueJsonString(shared.on ? shared.id : std::string());
	j += ",\"link\":" + QueueJsonString(shared.link) + ",\"roomLink\":" + JsonBool(shared.room_link);
	j += ",\"error\":" + QueueJsonString(shared.on ? shared.error : std::string()) + ",\"reached\":" + JsonBool(shared.on && shared.reached);
	j += ",\"seats\":" + std::to_string(s.seats) + ",\"turnMinutes\":" + std::to_string(s.turn_ms / 60000u);
	j += std::string(",\"subscribersFirst\":") + JsonBool(s.subscribers_first) + ",\"skipAbsent\":" + JsonBool(s.skip_absent);
	j += std::string(",\"twitchOnly\":") + JsonBool(s.twitch_only) + ",\"open\":" + JsonBool(shared.on ? s.open : true);
	j += std::string(",\"mic\":") + JsonBool(s.everybody.microphone) + ",\"camera\":" + JsonBool(s.everybody.camera)
		+ ",\"chat\":" + JsonBool(s.everybody.chat);
	j += ",\"round\":" + std::to_string(shared.on ? q.Round() : 0);
	const uint64_t started = shared.on ? q.RoundStartedMs() : 0;
	const uint64_t ends = shared.on ? q.RoundEndsMs() : 0;
	j += ",\"roundStartedAgo\":" + std::to_string(clocks && started && now_ms > started ? now_ms - started : 0);
	j += ",\"roundLeft\":" + std::to_string(clocks && ends > now_ms ? ends - now_ms : 0);
	// Whether the round has a clock at all (roundLeft is 0 without clocks), and which start of it this is: "Keep them
	// a round" starts it again with nothing else changed
	j += std::string(",\"timed\":") + JsonBool(ends != 0) + ",\"roundMark\":" + std::to_string(started);
	j += ",\"allowed\":" + std::string(JsonBool(shared.allowed)) + ",\"why\":" + QueueJsonString(shared.why_not);
	j += ",\"seatsMost\":" + std::to_string(shared.seats_most < 1 ? 1 : shared.seats_most);
	j += ",\"chatOf\":" + QueueJsonString(shared.chat_of) + ",\"chatRead\":" + JsonBool(shared.chat_read);
	j += ",\"playing\":[";
	bool first = true;
	if(shared.on)
	{
		for(const QueueEntry *e : q.Players())
		{
			j += (first ? "" : ",") + SharedEntry(q, *e, now_ms, clocks);
			first = false;
		}
	}
	const std::vector<const QueueEntry *> line = shared.on ? q.Line() : std::vector<const QueueEntry *>();
	j += "],\"lineCount\":" + std::to_string(line.size()) + ",\"line\":[";
	// As many of the line as fit (a little room is left for the end)
	first = true;
	for(size_t i = 0; i < line.size() && i < kQueueSharedLine; i++)
	{
		const std::string e = SharedEntry(q, *line[i], now_ms, clocks);
		if(j.size() + e.size() + 8 > kQueueStateMax)
			break;
		j += (first ? "" : ",") + e;
		first = false;
	}
	return j + "]}";
}

} // namespace coplay

