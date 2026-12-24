// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A streamer's viewer queue while sharing from the phone or tablet (ctroom.h, docs/viewer-queue.md):
// the desktop's ViewerQueueHost (gui/src/viewerqueuehost.cpp) without Qt. coplay's ViewerQueue
// decides; a thread of its own keeps the queue on the queue server (psrpt_queue.php: open, then sync
// every `poll` ms, close at the end), steps it every second (Tick, and who of the queue is in the room)
// and does what it asks to the room: tickets, turns that end, who may use what. Phones do not read
// Twitch chat, so the streamer's word says "chat": false and the pages show no !join code.
//
// Every step runs on the queue's thread, one at a time: what the app asks for (ct_host_queue_*) is handed
// to it, so that the app never waits for a step (the host calls back on the thread that changes the room,
// and the app's callbacks may take the app's own locks). `mutex` guards what the queue knows and is never
// held while the host or the network is called.

#include "ctqueue_internal.h"
#include "ctroom_internal.h"

#include <coplay/crypto.h>
#include <coplay/host.h>
#include <coplay/meet.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace coplay;

namespace ctqueue {

namespace {

/** A called viewer's ticket waits this long in the room for its viewer (a little longer than the queue waits). */
constexpr uint32_t kTicketWaitMs = kQueueCallMs + 15000;
/** Changes go to the server this soon, together. */
constexpr uint64_t kSoonMs = 150;

uint64_t SteadyMs()
{
	return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count());
}

std::string RandomHex(size_t bytes)
{
	std::vector<uint8_t> raw(bytes);
	RandomBytes(raw.data(), raw.size());
	static const char *digits = "0123456789abcdef";
	std::string s;
	for(uint8_t b : raw)
	{
		s += digits[b >> 4];
		s += digits[b & 15];
	}
	return s;
}

std::string Js(const std::string &s)
{
	std::string out = "\"";
	for(unsigned char c : s)
	{
		if(c == '"' || c == '\\')
		{
			out += '\\';
			out += static_cast<char>(c);
		}
		else if(c < 0x20)
		{
			char b[8];
			std::snprintf(b, sizeof(b), "\\u%04x", c);
			out += b;
		}
		else
			out += static_cast<char>(c);
	}
	return out + "\"";
}

const char *Bool(bool b) { return b ? "true" : "false"; }

/** A value in a form (application/x-www-form-urlencoded): everything but the unreserved characters escaped ("+" too). */
std::string FormValue(const std::string &s)
{
	std::string out;
	for(unsigned char c : s)
	{
		if((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~')
			out += static_cast<char>(c);
		else
		{
			char b[4];
			std::snprintf(b, sizeof(b), "%%%02X", c);
			out += b;
		}
	}
	return out;
}

std::string Form(const std::vector<std::pair<std::string, std::string>> &fields)
{
	std::string body;
	for(const auto &f : fields)
		body += (body.empty() ? "" : "&") + f.first + "=" + FormValue(f.second);
	return body;
}

// ------------------------------------------------------------------ a small JSON reader (no library in the core)

void Space(const std::string &s, size_t &p)
{
	while(p < s.size() && (s[p] == ' ' || s[p] == '\t' || s[p] == '\n' || s[p] == '\r'))
		p++;
}

void Utf8(std::string &out, unsigned v)
{
	if(v < 0x80)
		out += static_cast<char>(v);
	else if(v < 0x800)
	{
		out += static_cast<char>(0xc0 | (v >> 6));
		out += static_cast<char>(0x80 | (v & 0x3f));
	}
	else if(v < 0x10000)
	{
		out += static_cast<char>(0xe0 | (v >> 12));
		out += static_cast<char>(0x80 | ((v >> 6) & 0x3f));
		out += static_cast<char>(0x80 | (v & 0x3f));
	}
	else
	{
		out += static_cast<char>(0xf0 | (v >> 18));
		out += static_cast<char>(0x80 | ((v >> 12) & 0x3f));
		out += static_cast<char>(0x80 | ((v >> 6) & 0x3f));
		out += static_cast<char>(0x80 | (v & 0x3f));
	}
}

/** A string at p (its opening quote), unescaped into `out` when given; p after its closing quote. */
bool ReadString(const std::string &s, size_t &p, std::string *out)
{
	if(p >= s.size() || s[p] != '"')
		return false;
	p++;
	while(p < s.size())
	{
		const char c = s[p++];
		if(c == '"')
			return true;
		if(c != '\\')
		{
			if(out)
				*out += c;
			continue;
		}
		if(p >= s.size())
			return false;
		const char e = s[p++];
		if(e == 'u')
		{
			if(p + 4 > s.size())
				return false;
			unsigned v = static_cast<unsigned>(std::strtoul(s.substr(p, 4).c_str(), nullptr, 16));
			p += 4;
			// A pair of surrogates is one character beyond the first plane
			if(v >= 0xd800 && v < 0xdc00 && p + 6 <= s.size() && s[p] == '\\' && s[p + 1] == 'u')
			{
				const unsigned low = static_cast<unsigned>(std::strtoul(s.substr(p + 2, 4).c_str(), nullptr, 16));
				if(low >= 0xdc00 && low < 0xe000)
				{
					v = 0x10000 + ((v - 0xd800) << 10) + (low - 0xdc00);
					p += 6;
				}
			}
			if(out)
				Utf8(*out, v);
		}
		else if(out)
			*out += e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e == 'b' ? '\b' : e == 'f' ? '\f' : e;
	}
	return false;
}

/** Passes one value at p (any kind, nested ones whole); p after it. */
bool SkipValue(const std::string &s, size_t &p, int depth = 0)
{
	Space(s, p);
	if(p >= s.size() || depth > 32)
		return false;
	const char c = s[p];
	if(c == '"')
		return ReadString(s, p, nullptr);
	if(c == '{' || c == '[')
	{
		const char close = c == '{' ? '}' : ']';
		p++;
		Space(s, p);
		if(p < s.size() && s[p] == close)
		{
			p++;
			return true;
		}
		while(p < s.size())
		{
			if(c == '{')
			{
				Space(s, p);
				if(!ReadString(s, p, nullptr))
					return false;
				Space(s, p);
				if(p >= s.size() || s[p] != ':')
					return false;
				p++;
			}
			if(!SkipValue(s, p, depth + 1))
				return false;
			Space(s, p);
			if(p < s.size() && s[p] == ',')
			{
				p++;
				continue;
			}
			if(p < s.size() && s[p] == close)
			{
				p++;
				return true;
			}
			return false;
		}
		return false;
	}
	// A number, true, false or null
	const size_t from = p;
	while(p < s.size() && s[p] != ',' && s[p] != '}' && s[p] != ']' && s[p] != ' ' && s[p] != '\n' && s[p] != '\r' && s[p] != '\t')
		p++;
	return p > from;
}

/** The members of the object at p, each with its value's text as written; p after it. False when it is none. */
bool Members(const std::string &s, size_t &p, std::vector<std::pair<std::string, std::string>> &out)
{
	Space(s, p);
	if(p >= s.size() || s[p] != '{')
		return false;
	p++;
	Space(s, p);
	if(p < s.size() && s[p] == '}')
	{
		p++;
		return true;
	}
	while(p < s.size())
	{
		Space(s, p);
		std::string key;
		if(!ReadString(s, p, &key))
			return false;
		Space(s, p);
		if(p >= s.size() || s[p] != ':')
			return false;
		p++;
		Space(s, p);
		const size_t from = p;
		if(!SkipValue(s, p))
			return false;
		out.emplace_back(key, s.substr(from, p - from));
		Space(s, p);
		if(p < s.size() && s[p] == ',')
		{
			p++;
			continue;
		}
		if(p < s.size() && s[p] == '}')
		{
			p++;
			return true;
		}
		return false;
	}
	return false;
}

/** An object's members (the whole text one object), or none. */
std::vector<std::pair<std::string, std::string>> Object(const std::string &text)
{
	std::vector<std::pair<std::string, std::string>> m;
	size_t p = 0;
	if(!Members(text, p, m))
		m.clear();
	return m;
}

const std::string *Member(const std::vector<std::pair<std::string, std::string>> &m, const std::string &key)
{
	for(const auto &e : m)
		if(e.first == key)
			return &e.second;
	return nullptr;
}

std::string Text(const std::string *raw)
{
	std::string out;
	size_t p = 0;
	if(!raw || !ReadString(*raw, p, &out))
		return std::string();
	return out;
}

bool True(const std::string *raw) { return raw && *raw == "true"; }

bool Int(const std::string *raw, int &out)
{
	if(!raw || raw->empty() || !(raw->front() == '-' || (raw->front() >= '0' && raw->front() <= '9')))
		return false;
	out = static_cast<int>(std::strtol(raw->c_str(), nullptr, 10));
	return true;
}

/** A number of milliseconds as written (0 for none or below). */
uint64_t Ms(const std::string &raw)
{
	if(raw.empty() || raw.front() < '0' || raw.front() > '9')
		return 0;
	return static_cast<uint64_t>(std::strtoull(raw.c_str(), nullptr, 10));
}

/** The elements of the array that is the whole text, each as written; false when it is none. */
bool Elements(const std::string &s, std::vector<std::string> &out)
{
	size_t p = 0;
	Space(s, p);
	if(p >= s.size() || s[p] != '[')
		return false;
	p++;
	Space(s, p);
	if(p < s.size() && s[p] == ']')
		return true;
	while(p < s.size())
	{
		Space(s, p);
		const size_t from = p;
		if(!SkipValue(s, p))
			return false;
		out.push_back(s.substr(from, p - from));
		Space(s, p);
		if(p < s.size() && s[p] == ',')
		{
			p++;
			continue;
		}
		return p < s.size() && s[p] == ']';
	}
	return false;
}

/** At most n characters of UTF-8 (whole ones), as the desktop's left(n). */
std::string Left(const std::string &s, size_t n)
{
	size_t chars = 0, i = 0;
	while(i < s.size() && chars < n)
	{
		const unsigned char c = static_cast<unsigned char>(s[i]);
		i += c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 1;
		chars++;
	}
	return s.substr(0, std::min(i, s.size()));
}

/** "mch": microphone, webcam, chat, each "-" when not. */
std::string RightsWord(const TicketRights &r)
{
	return std::string(r.microphone ? "m" : "-") + (r.camera ? "c" : "-") + (r.chat ? "h" : "-");
}

} // namespace

std::vector<QueueSeen> ScanEntries(const std::string &answer)
{
	std::vector<QueueSeen> line;
	const auto top = Object(answer);
	const std::string *entries = Member(top, "entries");
	if(!entries)
		return line;
	const std::string &s = *entries;
	size_t p = 0;
	Space(s, p);
	if(p >= s.size() || s[p] != '[')
		return line;
	p++;
	while(p < s.size())
	{
		Space(s, p);
		if(p < s.size() && s[p] == ']')
			break;
		std::vector<std::pair<std::string, std::string>> m;
		const size_t from = p;
		if(p < s.size() && s[p] == '{')
		{
			if(!Members(s, p, m))
				break;
			QueueSeen e;
			e.id = Text(Member(m, "id"));
			e.code = Text(Member(m, "code"));
			e.name = Left(Text(Member(m, "name")), 32);
			e.kind = Text(Member(m, "kind"));
			e.ready = True(Member(m, "ready"));
			if(!e.id.empty())
				line.push_back(e);
		}
		else
		{
			p = from;
			if(!SkipValue(s, p)) // not an entry: passed over
				break;
		}
		Space(s, p);
		if(p < s.size() && s[p] == ',')
			p++;
		else
			break;
	}
	return line;
}

std::string ServerUrl()
{
	// Next to the meeting point, as the room links (psrpt_meet.php → psrpt_queue.php)
	const std::string meet = kDefaultMeetUrl;
	const std::string file = "psrpt_meet.php";
	if(meet.size() > file.size() && meet.compare(meet.size() - file.size(), file.size(), file) == 0)
		return meet.substr(0, meet.size() - file.size()) + "psrpt_queue.php";
	return std::string();
}

/** What the app asked for, done on the queue's thread in turn (so that the app never waits for a step). */
struct Todo
{
	enum Kind { Run, On, Off } kind = Run;
	std::function<void(ViewerQueue &, QueueActions &, uint64_t)> step;
};

struct Queue
{
	ct_host *h = nullptr;
	/** What follows; never held while the host or the network is called. */
	std::mutex mutex;
	std::condition_variable wake;
	/** The queue's thread: every step of the queue, the server's requests (started the first time it is turned on). */
	std::thread thread;
	bool stop = false;
	bool on = false;
	bool any_relay = false;
	/** Who is in the room changed since the last step. */
	bool guests = false;
	std::deque<Todo> todo;
	ViewerQueue queue;
	/** How it works, as the app gave it (ct_host_queue_set); "open" counts only while on. */
	QueueSettings saved;
	std::string id;
	std::string token;
	std::string error;
	bool reached = false;
	int sync_ms = 2000;
	uint64_t next_sync = 0;
	/** Changes go to the server then (0: none waiting). */
	uint64_t soon_at = 0;
	uint64_t next_tick = 0;
	/** The room as the word said it last. */
	Room room;
	/** Queues turned off that the server has to forget (id, token). */
	std::vector<std::pair<std::string, std::string>> closing;
	/** A guest runs the queue (ManagerChanged): its state is shared every second, also while off (then). */
	bool managed = false;
	uint64_t next_share = 0;
	/** One sharing at a time, made and handed to the host in turn (so that an older one never comes after a newer one). */
	std::mutex share_mutex;
};

std::shared_ptr<Queue> NewQueue(ct_host *h)
{
	auto q = std::make_shared<Queue>();
	q->h = h;
	return q;
}

void AllowWithoutRelay(Queue &q)
{
	std::lock_guard<std::mutex> lock(q.mutex);
	q.any_relay = true;
}

namespace {

/** One request to the queue server, from the queue's thread only. */
bool Ask(Queue &q, const std::string &body, std::string &answer)
{
	const ct_callbacks &cb = ctinternal::HostAppCallbacks(q.h);
	const std::string url = ServerUrl();
	if(!cb.http_post || url.empty())
		return false;
	HttpResponse response;
	if(!cb.http_post(cb.user, &response, url.c_str(), body.c_str(), 10000))
		return false;
	answer = response.body;
	return true;
}

/**
 * What the queue asks for, done to the room, on the queue's thread with no lock held: the host calls back
 * (who is in changed, the state) on this thread then, and the app's callbacks may wait for the app's own locks.
 */
void Apply(Queue &q, const QueueActions &a)
{
	if(Host *host = ctinternal::HostCore(q.h))
	{
		for(const QueueCall &call : a.calls)
			host->AddTicket(call.ticket, call.rights, kTicketWaitMs);
		for(const std::string &ticket : a.drop_tickets)
			host->DropTicket(ticket);
		for(uint8_t slot : a.end_turns)
			host->EndTurn(slot);
		for(const QueueActions::Rights &r : a.rights)
		{
			host->SetGuestSilenced(r.slot, !r.rights.microphone);
			host->SetGuestCamBlocked(r.slot, !r.rights.camera);
			host->SetGuestChatBlocked(r.slot, !r.rights.chat);
		}
	}
	if(a.changed || !a.calls.empty() || !a.end_turns.empty())
	{
		{
			std::lock_guard<std::mutex> lock(q.mutex);
			if(q.on && !q.soon_at)
				q.soon_at = SteadyMs() + kSoonMs;
		}
		ctinternal::HostSendState(q.h);
	}
}

/** One step of the queue while it is on (`f` with q.mutex held), then the room does what it asks. The queue's thread only. */
template<typename F>
void Step(Queue &q, F f)
{
	QueueActions a;
	{
		std::lock_guard<std::mutex> lock(q.mutex);
		if(!q.on)
			return;
		f(a, SteadyMs());
	}
	Apply(q, a);
}

/** The streamer's word for the queue server (the desktop's Word()), with q.mutex held. */
std::string Word(Queue &q, uint64_t now_ms)
{
	const ViewerQueue &queue = q.queue;
	const QueueSettings &s = queue.Settings();
	// A guest runs it for its stream: the pages name that streamer, and "!join" is typed in that streamer's chat
	const bool managed = q.room.manager != 0;
	std::string w = "{\"title\":" + Js(q.room.title) + ",\"host\":" + Js(managed ? q.room.manager_name : q.room.host_name)
		+ ",\"twitch\":" + Js(managed ? q.room.manager_twitch : q.room.twitch);
	w += ",\"seats\":" + std::to_string(s.seats) + ",\"round\":" + std::to_string(queue.Round());
	w += ",\"ends\":" + std::to_string(queue.RoundEndsMs() > now_ms ? queue.RoundEndsMs() - now_ms : 0);
	w += ",\"open\":" + std::string(Bool(s.open)) + ",\"only_twitch\":" + Bool(s.twitch_only);
	// "!join CODE" is read where one of the stream's chats is: here while live, or by the guest that runs the queue
	w += ",\"chat\":" + std::string(Bool(managed ? q.room.manager_chat : q.room.chat));
	w += ",\"playing\":[";
	bool first = true;
	for(const QueueEntry *e : queue.Players())
	{
		w += (first ? "" : ",") + Js(e->Shown());
		first = false;
	}
	const std::vector<const QueueEntry *> line = queue.Line();
	w += "],\"next\":[";
	for(size_t i = 0; i < line.size() && i < 8; i++)
		w += (i ? "," : "") + Js(line[i]->Shown());
	w += "],\"count\":" + std::to_string(line.size()) + ",\"entries\":{";
	first = true;
	for(const QueueEntry &e : queue.Entries())
	{
		w += (first ? "" : ",") + Js(e.id) + ":{\"p\":" + std::to_string(queue.PlaceOf(e));
		first = false;
		w += ",\"s\":\"" + std::string(QueueStateName(e.state)) + "\",\"n\":" + Js(e.Shown());
		if(!e.twitch_id.empty())
			w += ",\"tw\":true";
		// The code we know it by: the server gives it a new one only to an app that says so
		w += ",\"c\":" + Js(e.code);
		w += ",\"r\":\"" + RightsWord(queue.RightsOf(e)) + "\"";
		// Only a called one gets the way in, and only while the relay is there and the room has an invite to give
		if(e.state == QueueState::Called && (q.room.relay || q.any_relay) && !q.room.invite.empty())
			w += ",\"t\":" + Js(e.ticket) + ",\"i\":" + Js(q.room.invite);
		w += "}";
	}
	return w + "}}";
}

std::string EntryJson(const ViewerQueue &q, const QueueEntry &e, uint64_t now_ms)
{
	const TicketRights r = q.RightsOf(e);
	std::string j = "{\"id\":" + Js(e.id) + ",\"name\":" + Js(e.Shown()) + ",\"code\":" + Js(e.code) + ",\"kind\":" + Js(e.kind);
	j += ",\"ready\":" + std::string(Bool(e.ready)) + ",\"twitch\":" + Bool(!e.twitch_id.empty());
	j += ",\"sub\":" + std::string(Bool(e.badges & kBadgeSubscriber)) + ",\"vip\":" + Bool(e.badges & kBadgeVip)
		+ ",\"mod\":" + Bool(e.badges & kBadgeModerator);
	j += ",\"state\":\"" + std::string(QueueStateName(e.state)) + "\",\"place\":" + std::to_string(q.PlaceOf(e));
	j += ",\"slot\":" + std::to_string(e.slot) + ",\"away\":" + Bool(e.state == QueueState::Playing && e.slot == 0);
	j += ",\"since\":" + std::to_string(e.called_ms && now_ms > e.called_ms ? now_ms - e.called_ms : 0);
	j += ",\"mic\":" + std::string(Bool(r.microphone)) + ",\"camera\":" + Bool(r.camera) + ",\"chat\":" + Bool(r.chat);
	j += ",\"ownMic\":" + std::string(Bool(e.own.microphone >= 0)) + ",\"ownCamera\":" + Bool(e.own.camera >= 0)
		+ ",\"ownChat\":" + Bool(e.own.chat >= 0) + "}";
	return j;
}

/** The queue's way in for viewers: the room link while it leads here, else the page's "#q=<id>"; "" off without one. */
std::string LinkOf(const Queue &q, const Room &room)
{
	if(!room.room_link.empty())
		return room.room_link;
	if(!q.on)
		return std::string();
	std::string page = room.page;
	if(page.empty() || page.back() != '/')
		page += '/';
	return page + "#q=" + q.id;
}

/** The queue's settings changed by the app's choices (the desktop's Chosen()). */
QueueSettings Chosen(QueueSettings s, const std::string &json)
{
	const auto m = Object(json);
	int n = 0;
	if(Int(Member(m, "seats"), n))
		s.seats = std::max(1, std::min(n, static_cast<int>(kRoomGuests)));
	if(Int(Member(m, "turnMinutes"), n))
		s.turn_ms = static_cast<uint32_t>(std::max(0, std::min(n, 240))) * 60000u;
	if(const std::string *v = Member(m, "subscribersFirst"))
		s.subscribers_first = True(v);
	if(const std::string *v = Member(m, "skipAbsent"))
		s.skip_absent = True(v);
	if(const std::string *v = Member(m, "twitchOnly"))
		s.twitch_only = True(v);
	if(const std::string *v = Member(m, "open"))
		s.open = True(v);
	if(const std::string *v = Member(m, "mic"))
		s.everybody.microphone = True(v);
	if(const std::string *v = Member(m, "camera"))
		s.everybody.camera = True(v);
	if(const std::string *v = Member(m, "chat"))
		s.everybody.chat = True(v);
	return s;
}

/** Who of the queue is in the room: ticket and place. */
std::vector<std::pair<std::string, uint8_t>> InRoomNow(Host *host)
{
	std::vector<std::pair<std::string, uint8_t>> in;
	if(!host)
		return in;
	for(const GuestInfo &g : host->Guests())
	{
		if(!g.ticket.empty())
			in.emplace_back(g.ticket, g.slot);
	}
	return in;
}

/** Every second and when who is in the room changed: who of the queue is in, the round's clock, missed calls. */
void TickStep(Queue &q)
{
	Host *host = ctinternal::HostCore(q.h);
	if(!host)
		return;
	const std::vector<std::pair<std::string, uint8_t>> in = InRoomNow(host);
	bool ticking = false;
	Step(q, [&](QueueActions &a, uint64_t now) {
		q.queue.InRoom(in, now, a);
		q.queue.Tick(now, a);
		ticking = q.queue.RoundEndsMs() != 0;
	});
	// The time left in the round goes on
	if(ticking)
		ctinternal::HostSendState(q.h);
}

/** One open or sync with the server; `lock` (q.mutex) held, let go while asking. */
void Sync(Queue &q, std::unique_lock<std::mutex> &lock)
{
	const uint64_t now = SteadyMs();
	q.soon_at = 0;
	const std::string id = q.id;
	const std::string form = Form({{"v", "1"}, {"action", q.reached ? "sync" : "open"}, {"queue", id}, {"token", q.token},
		{"state", Word(q, now)}});
	lock.unlock();
	std::string answer;
	const bool got = Ask(q, form, answer);
	const auto m = Object(answer);
	std::string problem;
	int poll = 2000;
	if(!got && m.empty())
		problem = "The queue server cannot be reached right now.";
	else if(!True(Member(m, "ok")))
	{
		problem = Text(Member(m, "error"));
		if(problem.empty())
			problem = "The queue server said no.";
	}
	else
		Int(Member(m, "poll"), poll);
	const std::vector<QueueSeen> line = problem.empty() ? ScanEntries(answer) : std::vector<QueueSeen>();
	lock.lock();
	if(!q.on || q.id != id)
		return; // turned off meanwhile
	if(problem.empty())
	{
		q.reached = true;
		q.sync_ms = std::max(1000, std::min(10000, poll));
	}
	q.next_sync = SteadyMs() + static_cast<uint64_t>(problem.empty() ? q.sync_ms : 5000);
	const bool told = problem != q.error;
	q.error = problem;
	lock.unlock();
	if(problem.empty())
		Step(q, [&](QueueActions &a, uint64_t at) { q.queue.Seen(line, at, a); });
	if(told)
		ctinternal::HostSendState(q.h);
	lock.lock();
}

/** On, on the queue's thread: a new queue (its id and token), how it works as kept; only through a relay. */
void TurnOn(Queue &q)
{
	Host *host = ctinternal::HostCore(q.h);
	if(!host)
		return;
	// The room as it is now (outside the queue's lock: it takes the host's)
	const Room room = ctinternal::HostQueueRoom(q.h);
	QueueActions a;
	{
		std::lock_guard<std::mutex> lock(q.mutex);
		// It needs a relay: nobody in the queue learns this device's address
		if(q.on || q.stop || (!room.relay && !q.any_relay))
			return;
		const uint64_t now = SteadyMs();
		q.on = true;
		q.id = RandomHex(8);
		q.token = RandomHex(16);
		q.queue = ViewerQueue();
		q.error.clear();
		q.reached = false;
		q.sync_ms = 2000;
		q.room = room;
		q.guests = true;
		q.next_sync = 0;
		q.soon_at = 0;
		q.next_tick = now + 1000;
		QueueSettings s = q.saved;
		s.open = true;
		q.queue.SetSettings(s, now, a);
	}
	// Nobody without a ticket gets in by themselves while it runs (they knock)
	host->SetQueueDoor(true);
	Apply(q, a);
	// The room link leads to the queue
	ctinternal::HostPokeLink(q.h);
	ctinternal::HostSendState(q.h);
}

/** Off, on the queue's thread: everybody from the queue leaves (their turn is over), the server forgets it. */
void TurnOff(Queue &q)
{
	QueueActions a;
	// Whose turn ends is who is there now: a viewer's place may be a friend's since (the relay went)
	const std::vector<std::pair<std::string, uint8_t>> in = InRoomNow(ctinternal::HostCore(q.h));
	bool goes_on = false;
	{
		std::lock_guard<std::mutex> lock(q.mutex);
		if(!q.on)
			return;
		goes_on = !q.stop;
		q.queue.InRoom(in, SteadyMs(), a);
		q.queue.Close(a);
		q.on = false;
		q.closing.emplace_back(q.id, q.token);
		q.id.clear();
	}
	Apply(q, a);
	if(Host *host = ctinternal::HostCore(q.h))
		host->SetQueueDoor(false);
	if(goes_on)
		ctinternal::HostQueueOver(q.h);
	// The room link leads back to the room
	ctinternal::HostPokeLink(q.h);
	ctinternal::HostSendState(q.h);
}

void Loop(Queue *qp)
{
	Queue &q = *qp;
	std::unique_lock<std::mutex> lock(q.mutex);
	for(;;)
	{
		// What the app asked for, in turn
		if(!q.todo.empty())
		{
			Todo t = std::move(q.todo.front());
			q.todo.pop_front();
			lock.unlock();
			if(t.kind == Todo::On)
				TurnOn(q);
			else if(t.kind == Todo::Off)
				TurnOff(q);
			else
				Step(q, [&](QueueActions &a, uint64_t now) { t.step(q.queue, a, now); });
			lock.lock();
			continue;
		}
		// Sharing ends: everybody from the queue leaves while the room is still there
		if(q.stop && q.on)
		{
			lock.unlock();
			TurnOff(q);
			lock.lock();
			continue;
		}
		// Queues turned off: the server forgets them (and their viewers hear "gone"); the answer does not matter
		if(!q.closing.empty())
		{
			std::vector<std::pair<std::string, std::string>> closing;
			closing.swap(q.closing);
			lock.unlock();
			for(const auto &c : closing)
			{
				std::string answer;
				Ask(q, Form({{"v", "1"}, {"action", "close"}, {"queue", c.first}, {"token", c.second}}), answer);
			}
			lock.lock();
			continue;
		}
		if(q.stop)
			break;
		if(!q.on)
		{
			if(!q.managed)
			{
				q.wake.wait(lock, [&q] { return q.stop || q.managed || !q.todo.empty() || !q.closing.empty(); });
				continue;
			}
			// Off while a guest runs it: its settings and why it cannot be on go to that guest, every second
			const uint64_t at = SteadyMs();
			if(at >= q.next_share)
			{
				q.next_share = at + 1000;
				lock.unlock();
				Share(q, ctinternal::HostQueueRoom(q.h));
				lock.lock();
				continue;
			}
			q.wake.wait_for(lock, std::chrono::milliseconds(q.next_share - at),
				[&q] { return q.stop || q.on || !q.managed || !q.todo.empty() || !q.closing.empty(); });
			continue;
		}
		const std::string id = q.id;
		// The room as it is now: the word says it (outside the queue's lock: it takes the host's)
		lock.unlock();
		const Room room = ctinternal::HostQueueRoom(q.h);
		lock.lock();
		if(!q.on || q.id != id)
			continue;
		if(!room.SameWord(q.room))
		{
			q.room = room;
			if(!q.soon_at)
				q.soon_at = SteadyMs() + kSoonMs;
		}
		uint64_t now = SteadyMs();
		if(q.guests || now >= q.next_tick)
		{
			q.next_tick = now + 1000;
			q.guests = false;
			const bool share = q.managed;
			lock.unlock();
			TickStep(q);
			// A guest runs it: how it is goes to that guest every second (the host counts its clocks on in between)
			if(share)
				Share(q, room);
			lock.lock();
			continue;
		}
		if(now >= q.next_sync || (q.soon_at && now >= q.soon_at))
		{
			Sync(q, lock);
			continue;
		}
		uint64_t until = std::min(q.next_tick, q.next_sync);
		if(q.soon_at)
			until = std::min(until, q.soon_at);
		now = SteadyMs();
		const uint64_t wait = until > now ? until - now : 0;
		q.wake.wait_for(lock, std::chrono::milliseconds(wait),
			[&q] { return q.stop || !q.on || q.guests || !q.todo.empty() || !q.closing.empty(); });
	}
}

/** Something for the queue's thread (started the first time); false once sharing ends. */
bool Hand(Queue &q, Todo t)
{
	{
		std::lock_guard<std::mutex> lock(q.mutex);
		if(q.stop)
			return false;
		q.todo.push_back(std::move(t));
		if(!q.thread.joinable())
			q.thread = std::thread(Loop, &q);
	}
	q.wake.notify_all();
	return true;
}

/** A step for the queue's thread while the queue is on (ignored while off). */
void AskStep(Queue &q, std::function<void(ViewerQueue &, QueueActions &, uint64_t)> f)
{
	{
		std::lock_guard<std::mutex> lock(q.mutex);
		if(!q.on)
			return;
	}
	Todo t;
	t.step = std::move(f);
	Hand(q, std::move(t));
}

} // namespace

std::string Id(Queue &q)
{
	std::lock_guard<std::mutex> lock(q.mutex);
	return q.on ? q.id : std::string();
}

void GuestsChanged(Queue &q)
{
	{
		std::lock_guard<std::mutex> lock(q.mutex);
		if(!q.on)
			return;
		q.guests = true;
	}
	q.wake.notify_all();
}

std::string StateJson(Queue &q, const Room &room)
{
	const uint64_t now = SteadyMs();
	std::lock_guard<std::mutex> lock(q.mutex);
	const ViewerQueue &queue = q.queue;
	QueueSettings s = q.on ? queue.Settings() : q.saved;
	if(!q.on)
		s.open = true; // turned on, it takes newcomers
	const bool allowed = room.hosting && (room.relay || q.any_relay);
	std::string j = ",\"queue\":{\"on\":" + std::string(Bool(q.on)) + ",\"id\":" + Js(q.on ? q.id : std::string());
	j += ",\"link\":" + Js(LinkOf(q, room)) + ",\"roomLink\":" + Bool(!room.room_link.empty());
	j += ",\"error\":" + Js(q.on ? q.error : std::string()) + ",\"reached\":" + Bool(q.on && q.reached);
	j += ",\"seats\":" + std::to_string(s.seats) + ",\"turnMinutes\":" + std::to_string(s.turn_ms / 60000u);
	j += ",\"subscribersFirst\":" + std::string(Bool(s.subscribers_first)) + ",\"skipAbsent\":" + Bool(s.skip_absent);
	j += ",\"twitchOnly\":" + std::string(Bool(s.twitch_only)) + ",\"open\":" + Bool(s.open);
	j += ",\"mic\":" + std::string(Bool(s.everybody.microphone)) + ",\"camera\":" + Bool(s.everybody.camera)
		+ ",\"chat\":" + Bool(s.everybody.chat);
	j += ",\"round\":" + std::to_string(queue.Round());
	j += ",\"roundStartedAgo\":" + std::to_string(q.on && queue.RoundStartedMs() && now > queue.RoundStartedMs() ? now - queue.RoundStartedMs() : 0);
	j += ",\"roundLeft\":" + std::to_string(queue.RoundEndsMs() > now ? queue.RoundEndsMs() - now : 0);
	j += ",\"playing\":[";
	bool first = true;
	for(const QueueEntry *e : queue.Players())
	{
		j += (first ? "" : ",") + EntryJson(queue, *e, now);
		first = false;
	}
	j += "],\"line\":[";
	first = true;
	for(const QueueEntry *e : queue.Line())
	{
		j += (first ? "" : ",") + EntryJson(queue, *e, now);
		first = false;
	}
	j += "],\"allowed\":" + std::string(Bool(allowed));
	j += ",\"why\":" + Js(!room.hosting ? "Share your game first."
		: !allowed && room.relay_chosen ? "The relay is not connected right now. The queue needs it, so that nobody in it learns your address: it calls viewers again once it is back."
		: !allowed ? "The queue needs a relay, so that nobody in it learns your address: the project's relay with a membership, or one of your own (Host page, Relay)."
		: "");
	j += ",\"seatsMost\":" + std::to_string(std::max(1, room.seats_most));
	// Who runs it, when a guest does (ct_host_queue_manager), and whose Twitch chat that guest reads for "!join"
	j += ",\"managerSlot\":" + std::to_string(room.manager) + ",\"managerName\":" + Js(room.manager != 0 ? room.manager_name : std::string());
	j += ",\"chatOf\":" + Js(room.manager != 0 ? room.manager_twitch : std::string());
	j += ",\"chatRead\":" + std::string(Bool(room.manager != 0 ? room.manager_chat : room.chat)) + "}";
	return j;
}

void Stop(Queue &q)
{
	{
		std::lock_guard<std::mutex> lock(q.mutex);
		q.stop = true;
	}
	q.wake.notify_all();
	// Its thread turns the queue off first (everybody from it leaves, the server forgets it), then ends
	if(q.thread.joinable())
		q.thread.join();
}

// ------------------------------------------------------------------ a guest runs the queue (ctroom.h ct_host_queue_manager)

void ManagerChanged(Queue &q, bool managed)
{
	{
		std::lock_guard<std::mutex> lock(q.mutex);
		if(q.stop || q.managed == managed)
			return;
		q.managed = managed;
		q.next_share = 0;
		// Shared every second meanwhile, by the queue's thread (started now if it never was)
		if(managed && !q.thread.joinable())
			q.thread = std::thread(Loop, &q);
	}
	q.wake.notify_all();
}

void Share(Queue &q, const Room &room)
{
	Host *host = ctinternal::HostCore(q.h);
	if(!host || room.manager == 0)
		return;
	std::lock_guard<std::mutex> sharing(q.share_mutex);
	QueueShared shared;
	shared.seats_most = std::max(1, room.seats_most);
	shared.chat_of = room.manager_twitch;
	shared.chat_read = room.manager_chat;
	std::string json, key;
	{
		std::lock_guard<std::mutex> lock(q.mutex);
		// The guest's window as the host's own: its relay, or why not (in the host's words for that guest)
		shared.allowed = room.hosting && (room.relay || q.any_relay);
		if(!shared.allowed)
			shared.why_not = room.relay_chosen ? room.host_name
				+ "'s relay is not connected right now. The queue needs it, so that nobody in it learns their address: it calls viewers again once it is back."
				: "The queue needs a relay in " + room.host_name
				+ "'s room, so that nobody in it learns their address: the project's relay with a membership, or one of their own.";
		shared.on = q.on;
		shared.id = q.on ? q.id : std::string();
		shared.link = LinkOf(q, room);
		shared.room_link = !room.room_link.empty();
		shared.error = q.on ? q.error : std::string();
		shared.reached = q.on && q.reached;
		const uint64_t now = SteadyMs();
		json = QueueStateJson(q.queue, q.saved, shared, now, true);
		key = QueueStateJson(q.queue, q.saved, shared, now, false);
	}
	host->SetQueueState(shared.on, shared.allowed, json, key);
}

void Proven(Queue &q, const std::string &code, const std::string &id, const std::string &login, const std::string &name, uint8_t badges)
{
	if(code.empty() || id.empty())
		return;
	AskStep(q, [=](ViewerQueue &queue, QueueActions &a, uint64_t now) {
		queue.Proven(code, Left(id, 25), Left(login, 25), Left(name, 25), badges, now, a);
	});
}

bool JoinControl(const std::string &json, QueueControl &c)
{
	const auto m = Object(json);
	c.action = QueueAction::Proven;
	c.entry = Text(Member(m, "code")).substr(0, 32);
	c.twitch_id = Text(Member(m, "account"));
	// The name goes to a page and into the room: whole characters, as long as the room's names
	c.login = Left(Text(Member(m, "login")), 25);
	c.name = Left(Text(Member(m, "name")), 25);
	if(c.entry.empty() || c.twitch_id.empty() || c.twitch_id.size() > 25)
		return false;
	std::vector<std::string> badges;
	if(const std::string *raw = Member(m, "badges"))
		Elements(*raw, badges);
	c.badges = 0;
	for(const std::string &b : badges)
	{
		const std::string is = Text(&b);
		c.badges |= is == "sub" ? kBadgeSubscriber : is == "vip" ? kBadgeVip : is == "mod" || is == "broadcaster" ? kBadgeModerator : 0;
	}
	return true;
}

std::string SettingsJson(const QueueControl &c)
{
	return "{\"seats\":" + std::to_string(std::max(1, std::min(static_cast<int>(c.seats), static_cast<int>(kRoomGuests))))
		+ ",\"turnMinutes\":" + std::to_string(std::min(static_cast<int>(c.turn_minutes), 240))
		+ ",\"subscribersFirst\":" + Bool(c.subscribers_first) + ",\"skipAbsent\":" + Bool(c.skip_absent)
		+ ",\"twitchOnly\":" + Bool(c.twitch_only) + ",\"open\":" + Bool(c.open)
		+ ",\"mic\":" + Bool(c.microphone) + ",\"camera\":" + Bool(c.camera) + ",\"chat\":" + Bool(c.chat) + "}";
}

namespace {

/** An object's members written again (keys as they were, values as `value` says); "{}" for none. */
std::string Again(const std::vector<std::pair<std::string, std::string>> &m,
	const std::function<std::string(const std::string &, const std::string &)> &value)
{
	std::string j = "{";
	for(const auto &e : m)
	{
		const std::string v = value(e.first, e.second);
		if(v.empty())
			continue;
		j += (j.size() > 1 ? "," : "") + Js(e.first) + ":" + v;
	}
	return j + "}";
}

} // namespace

std::string RemoteJson(const std::string &state, bool on, bool allowed, uint64_t age_ms, const std::string &host_name)
{
	// What goes on by itself counts on from when the host made the state, where it runs: the round's clock once a
	// round began (also one that began the moment the state was made, its 0), its time left in a round that has a
	// clock, and how long ago a viewer who is called or plays was called
	const auto m = Object(state);
	int round = 0;
	Int(Member(m, "round"), round);
	const bool timed = True(Member(m, "timed"));
	std::string j = "{\"on\":" + std::string(Bool(on)) + ",\"allowed\":" + Bool(allowed);
	const std::string rest = Again(m, [&](const std::string &key, const std::string &raw) -> std::string {
		if(key == "on" || key == "allowed" || key == "remote" || key == "hostName")
			return std::string(); // as QueueNow says, and ours
		if(key == "roundStartedAgo")
			return on && round > 0 ? std::to_string(Ms(raw) + age_ms) : raw;
		if(key == "roundLeft")
		{
			const uint64_t n = Ms(raw);
			return on && timed ? std::to_string(n > age_ms ? n - age_ms : 0) : raw;
		}
		if(key == "playing" || key == "line")
		{
			std::vector<std::string> list;
			if(!Elements(raw, list))
				return "[]";
			std::string a = "[";
			for(const std::string &e : list)
			{
				const auto entry = Object(e);
				const std::string was = Text(Member(entry, "state"));
				const bool called = on && (was == "called" || was == "playing");
				a += (a.size() > 1 ? "," : "") + Again(entry, [&](const std::string &k, const std::string &v) {
					return k == "since" && called ? std::to_string(Ms(v) + age_ms) : v;
				});
			}
			return a + "]";
		}
		return raw;
	});
	if(rest.size() > 2)
		j += "," + rest.substr(1, rest.size() - 2);
	return j + ",\"remote\":true,\"hostName\":" + Js(host_name) + "}";
}

std::string WithSettings(const std::string &state, const QueueControl &c)
{
	const std::vector<std::pair<std::string, std::string>> set = { { "seats", std::to_string(c.seats) },
		{ "turnMinutes", std::to_string(c.turn_minutes) }, { "subscribersFirst", Bool(c.subscribers_first) },
		{ "skipAbsent", Bool(c.skip_absent) }, { "twitchOnly", Bool(c.twitch_only) }, { "open", Bool(c.open) },
		{ "mic", Bool(c.microphone) }, { "camera", Bool(c.camera) }, { "chat", Bool(c.chat) } };
	auto m = Object(state);
	for(const auto &s : set)
	{
		bool there = false;
		for(auto &e : m)
		{
			if(e.first == s.first)
			{
				e.second = s.second;
				there = true;
			}
		}
		if(!there)
			m.push_back(s);
	}
	return Again(m, [](const std::string &, const std::string &raw) { return raw; });
}

QueueControl SettingsControl(const std::string &state, const std::string &choices)
{
	const auto now = Object(state);
	const auto chosen = Object(choices);
	// Each as chosen, else as the window shows it now, else as a new queue has it
	auto pick = [&](const char *key) -> const std::string * {
		const std::string *v = Member(chosen, key);
		return v ? v : Member(now, key);
	};
	auto flag = [&](const char *key, bool otherwise) { const std::string *v = pick(key); return v && (*v == "true" || *v == "false") ? *v == "true" : otherwise; };
	const QueueSettings d;
	QueueControl c;
	c.action = QueueAction::Settings;
	int n = 0;
	c.seats = static_cast<uint8_t>(Int(pick("seats"), n) ? std::max(1, std::min(n, static_cast<int>(kRoomGuests))) : d.seats);
	c.turn_minutes = static_cast<uint16_t>(Int(pick("turnMinutes"), n) ? std::max(0, std::min(n, 240)) : 0);
	c.subscribers_first = flag("subscribersFirst", d.subscribers_first);
	c.skip_absent = flag("skipAbsent", d.skip_absent);
	c.twitch_only = flag("twitchOnly", d.twitch_only);
	c.open = flag("open", true);
	c.microphone = flag("mic", d.everybody.microphone);
	c.camera = flag("camera", d.everybody.camera);
	c.chat = flag("chat", d.everybody.chat);
	return c;
}

} // namespace ctqueue

using namespace ctqueue;

extern "C" {

void ct_host_queue_on(ct_host *h, int on)
{
	if(!h || !ctinternal::HostCore(h))
		return;
	Todo t;
	t.kind = on ? Todo::On : Todo::Off;
	Hand(ctinternal::HostQueue(h), std::move(t));
}

void ct_host_queue_set(ct_host *h, const char *json)
{
	if(!h || !json)
		return;
	Queue &q = ctinternal::HostQueue(h);
	bool on;
	{
		std::lock_guard<std::mutex> lock(q.mutex);
		on = q.on;
		q.saved = Chosen(on ? q.queue.Settings() : q.saved, json);
	}
	if(on)
	{
		const std::string choices = json;
		AskStep(q, [choices](ViewerQueue &queue, QueueActions &a, uint64_t now) { queue.SetSettings(Chosen(queue.Settings(), choices), now, a); });
	}
	else if(ctinternal::HostCore(h))
		ctinternal::HostSendState(h);
}

void ct_host_queue_round_over(ct_host *h)
{
	if(h)
		AskStep(ctinternal::HostQueue(h), [](ViewerQueue &queue, QueueActions &a, uint64_t now) { queue.RoundOver(now, a); });
}

void ct_host_queue_keep_round(ct_host *h)
{
	if(h)
		AskStep(ctinternal::HostQueue(h), [](ViewerQueue &queue, QueueActions &a, uint64_t now) { queue.KeepRound(now, a); });
}

void ct_host_queue_remove(ct_host *h, const char *entry)
{
	if(!h || !entry)
		return;
	const std::string id = entry;
	AskStep(ctinternal::HostQueue(h), [id](ViewerQueue &queue, QueueActions &a, uint64_t) { queue.Remove(id, a); });
}

void ct_host_queue_own(ct_host *h, const char *entry, int which, int on)
{
	if(!h || !entry || which < 0 || which > 2)
		return;
	const std::string id = entry;
	AskStep(ctinternal::HostQueue(h), [id, which, on](ViewerQueue &queue, QueueActions &a, uint64_t) {
		queue.SetOwn(id, static_cast<QueueRight>(which), on != 0, a);
	});
}

void ct_host_queue_join(ct_host *h, const char *json)
{
	QueueControl c;
	if(!h || !json || !ctqueue::JoinControl(json, c))
		return;
	ctqueue::Proven(ctinternal::HostQueue(h), c.entry, c.twitch_id, c.login, c.name, c.badges);
}

} // extern "C"
