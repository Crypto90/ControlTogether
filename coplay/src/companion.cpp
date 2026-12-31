// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "coplay/companion.h"

#include <algorithm>
#include <chrono>

#include "coplay/invite.h"
#include "coplay/protocol.h"

namespace coplay {

namespace {

constexpr uint8_t kFirst = 1;
constexpr uint8_t kLast = 2;
constexpr size_t kPiece = 1100; // of the text in one message of the channel
constexpr size_t kMaxSeen = 64;
constexpr uint64_t kIdleMs = 10000; // connected, and no word of who it is

std::string RandomText(size_t bytes)
{
	std::vector<uint8_t> raw(bytes);
	if(!RandomBytes(raw.data(), raw.size()))
		return std::string();
	return Base64UrlEncode(raw.data(), raw.size());
}

/** Takes as long for a wrong text as for a right one. */
bool SameText(const std::string &a, const std::string &b)
{
	if(a.empty() || a.size() != b.size())
		return false;
	unsigned char differ = 0;
	for(size_t i = 0; i < a.size(); i++)
		differ |= static_cast<unsigned char>(a[i] ^ b[i]);
	return differ == 0;
}

std::vector<std::string> Lines(const std::string &text)
{
	std::vector<std::string> out;
	size_t from = 0;
	while(out.size() < 8)
	{
		const size_t end = text.find('\n', from);
		out.push_back(text.substr(from, end == std::string::npos ? std::string::npos : end - from));
		if(end == std::string::npos)
			break;
		from = end + 1;
	}
	return out;
}

const char *RightsText(CompanionRights rights)
{
	switch(rights)
	{
		case CompanionRights::Everything:
			return "everything";
		case CompanionRights::Stream:
			return "stream";
		case CompanionRights::Look:
			break;
	}
	return "look";
}

} // namespace

std::string CompanionTokenMark(const std::string &token)
{
	if(token.empty())
		return std::string();
	const Key mark = HkdfSha256(reinterpret_cast<const uint8_t *>(token.data()), token.size(), nullptr, 0, "companion token");
	return Base64UrlEncode(mark.data(), mark.size());
}

std::string CompanionProof(const std::string &known, const std::string &random, const std::array<uint8_t, kWebFingerprintSize> &app,
	const std::array<uint8_t, kWebFingerprintSize> &device)
{
	if(known.empty())
		return std::string();
	std::string about = "companion app\n" + random + "\n";
	about.append(app.begin(), app.end());
	about.append(device.begin(), device.end());
	const Key proof = HkdfSha256(reinterpret_cast<const uint8_t *>(known.data()), known.size(), nullptr, 0, about);
	return Base64UrlEncode(proof.data(), proof.size());
}

std::string CompanionNumber(const std::string &proof)
{
	std::vector<uint8_t> raw;
	if(!Base64UrlDecode(proof, raw) || raw.size() < 2)
		return std::string();
	const unsigned n = (static_cast<unsigned>(raw[0]) << 8 | raw[1]) % 100;
	return std::string(1, static_cast<char>('0' + n / 10)) + static_cast<char>('0' + n % 10);
}

Companion::Companion(const CompanionConfig &config, const CompanionCallbacks &callbacks)
	: config(config), callbacks(callbacks), devices(config.devices)
{
	WebGateway::Callbacks wc;
	wc.on_open = [this](uint64_t peer) { // it says hello first
		std::lock_guard<std::mutex> lock(mutex);
		peers[peer].since = Now();
	};
	wc.on_message = [this](uint64_t peer, const uint8_t *data, size_t size) { OnMessage(peer, data, size); };
	wc.on_closed = [this](uint64_t peer) { OnClosed(peer); };
	wc.on_answers_changed = [this]() { OnAnswers(); };
	wc.on_log = [this](const std::string &text) {
		if(this->callbacks.on_log)
			this->callbacks.on_log(text);
	};
	web = config.web_factory ? config.web_factory(config.web, wc) : CreateWebGateway(config.web, wc);
	if(!web || !config.meet.Enabled())
		return;
	// The room is no session: the day's counts leave out one that goes on (MeetTally::again)
	MeetConfig meet = config.meet;
	meet.continues = true;
	auto w = std::make_unique<MeetWorker>(meet, config.secret, MeetRole::Host, nullptr,
		[this](const std::vector<std::string> &texts) { OnNotes(texts); });
	MeetNote note;
	note.role = MeetRole::Host;
	RandomBytes(reinterpret_cast<uint8_t *>(&note.peer_id), sizeof(note.peer_id));
	{
		std::lock_guard<std::mutex> lock(mutex);
		worker = std::move(w);
	}
	worker->SetNote(note); // from here on it asks: the first notes find everything in place
}

Companion::~Companion()
{
	if(worker)
		worker->Stop();
	if(web)
		web->Stop(); // until here its thread may call us, and we it
	web.reset();
	worker.reset();
}

uint64_t Companion::Now() const
{
	if(config.now_ms)
		return config.now_ms();
	return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count());
}

std::string Companion::NewCode()
{
	std::string fresh = RandomText(9);
	std::lock_guard<std::mutex> lock(mutex);
	code = fresh;
	code_until = Now() + kCompanionCodeMs;
	return code;
}

void Companion::EndCode()
{
	std::lock_guard<std::mutex> lock(mutex);
	code.clear();
}

std::string Companion::Link(const std::string &page_url, const std::string &pairing, const std::string &meet, const std::string &stun) const
{
	std::string link = page_url;
	if(link.empty() || link.back() != '/')
		link += '/';
	link += "companion/#" + SecretToString(config.secret) + "?p=" + pairing;
	if(!meet.empty())
		link += "&meet=" + meet;
	if(!stun.empty())
		link += "&stun=" + stun;
	return link;
}

void Companion::OnNotes(const std::vector<std::string> &texts)
{
	for(const std::string &text : texts)
	{
		WebOffer offer;
		if(!OpenWebOffer(config.secret, text, offer))
			continue;
		{
			// A note stays at the meeting point for half a minute and is seen again and again
			std::lock_guard<std::mutex> lock(mutex);
			if(std::find(seen.begin(), seen.end(), offer.peer_id) != seen.end())
				continue;
			seen.push_back(offer.peer_id);
			if(seen.size() > kMaxSeen)
				seen.erase(seen.begin());
		}
		Sweep();
		if(!web->Offer(offer))
		{
			// As many as can be are on their way in: its turn comes when the note is seen again
			std::lock_guard<std::mutex> lock(mutex);
			seen.erase(std::remove(seen.begin(), seen.end(), offer.peer_id), seen.end());
		}
	}
}

void Companion::Sweep()
{
	std::vector<uint64_t> out, asked;
	{
		std::lock_guard<std::mutex> lock(mutex);
		for(auto it = peers.begin(); it != peers.end();)
		{
			const bool asks = it->second.stage == Peer::Stage::Asking;
			if(it->second.stage == Peer::Stage::In || Now() < it->second.since + (asks ? kCompanionCodeMs : kIdleMs))
			{
				++it;
				continue;
			}
			out.push_back(it->first);
			if(asks)
				asked.push_back(it->first);
			it = peers.erase(it);
		}
	}
	for(uint64_t peer : out)
		web->Close(peer);
	for(uint64_t peer : asked)
	{
		if(callbacks.on_closed)
			callbacks.on_closed(peer);
	}
}

size_t Companion::In() const
{
	return static_cast<size_t>(std::count_if(peers.begin(), peers.end(), [](const auto &p) { return p.second.stage == Peer::Stage::In; }));
}

void Companion::OnAnswers()
{
	if(!worker)
		return;
	WebAnswers answers = web->Answers();
	std::string text;
	while(!answers.answers.empty() && !SealWebAnswers(config.secret, answers, text))
		answers.answers.pop_back();
	if(answers.answers.empty())
		text.clear();
	worker->SetExtraNote(text);
}

void Companion::OnMessage(uint64_t peer, const uint8_t *data, size_t size)
{
	if(size < 1)
		return;
	std::string whole;
	bool too_long = false;
	{
		std::lock_guard<std::mutex> lock(mutex);
		auto it = peers.find(peer);
		if(it == peers.end() || it->second.stage == Peer::Stage::Refused)
			return;
		Peer &p = it->second;
		if(data[0] & kFirst)
		{
			p.in.clear();
			p.in_message = true;
		}
		if(!p.in_message)
			return;
		// Who is not in yet has nothing long to say
		too_long = p.in.size() + size - 1 > (p.stage == Peer::Stage::In ? kCompanionMaxIn : 1024);
		if(!too_long)
		{
			p.in.append(reinterpret_cast<const char *>(data + 1), size - 1);
			if(!(data[0] & kLast))
				return;
			whole.swap(p.in);
			p.in_message = false;
		}
	}
	if(too_long)
	{
		web->Close(peer);
		OnClosed(peer);
		return;
	}
	OnText(peer, whole);
}

void Companion::OnText(uint64_t peer, const std::string &text)
{
	Peer::Stage stage;
	{
		std::lock_guard<std::mutex> lock(mutex);
		auto it = peers.find(peer);
		if(it == peers.end())
			return;
		stage = it->second.stage;
	}
	if(stage == Peer::Stage::New)
		OnHello(peer, text);
	else if(stage == Peer::Stage::Named)
		OnSecret(peer, text);
	else if(stage == Peer::Stage::In && callbacks.on_message)
		callbacks.on_message(peer, text);
}

void Companion::OnHello(uint64_t peer, const std::string &text)
{
	const std::vector<std::string> lines = Lines(text);
	if(lines.size() < 7 || lines[0] != "hello" || lines[1] != std::to_string(kCompanionVersion) || lines[4].size() < 16)
		return Refuse(peer, "version");
	const bool by_token = lines[2] == "token";
	std::string known;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(by_token)
		{
			for(const CompanionDevice &d : devices)
			{
				if(d.id == lines[3])
					known = d.mark;
			}
		}
		else if(Now() < code_until)
			known = code;
	}
	if(known.empty())
		return Refuse(peer, by_token ? "token" : "code");
	const std::string proof = CompanionProof(known, lines[4], web->Answers().fingerprint, web->PeerFingerprint(peer));
	{
		std::lock_guard<std::mutex> lock(mutex);
		auto it = peers.find(peer);
		if(it == peers.end())
			return; // gone in the meantime
		Peer &p = it->second;
		p.stage = Peer::Stage::Named;
		p.by_token = by_token;
		p.id = by_token ? lines[3] : std::string();
		p.name = TruncateUtf8(CleanInviteName(lines[5]), kCompanionMaxName);
		if(p.name.empty())
			p.name = "Companion"; // somebody has to be asked about
		p.kind = lines[6] == "phone" || lines[6] == "tablet" ? lines[6] : "computer";
		p.number = CompanionNumber(proof);
	}
	SendPieces(peer, "app\n" + proof);
}

void Companion::OnSecret(uint64_t peer, const std::string &text)
{
	const std::vector<std::string> lines = Lines(text);
	const std::string secret = lines.size() == 2 && lines[0] == "secret" ? lines[1] : std::string();
	const std::string mark = CompanionTokenMark(secret);
	std::string id, name, kind, number;
	bool by_token = false, right = false;
	{
		std::lock_guard<std::mutex> lock(mutex);
		auto it = peers.find(peer);
		if(it == peers.end())
			return;
		Peer &p = it->second;
		by_token = p.by_token;
		id = p.id;
		name = p.name;
		kind = p.kind;
		number = p.number;
		if(by_token)
			right = std::any_of(devices.begin(), devices.end(), [&](const CompanionDevice &d) { return d.id == id && SameText(d.mark, mark); });
		else if(Now() < code_until && SameText(code, secret))
		{
			right = true;
			code.clear(); // once
			p.stage = Peer::Stage::Asking;
			p.since = Now();
		}
	}
	if(!right)
		return Refuse(peer, by_token ? "token" : "code");
	if(by_token)
	{
		LetIn(peer, id, secret);
		return;
	}
	SendPieces(peer, "wait");
	if(callbacks.on_ask)
		callbacks.on_ask(peer, name, kind, number);
}

void Companion::Refuse(uint64_t peer, const char *why)
{
	SendPieces(peer, std::string("no\n") + why);
	std::lock_guard<std::mutex> lock(mutex);
	Peer &p = peers[peer];
	p = Peer();
	p.stage = Peer::Stage::Refused; // the page closes, or Sweep() does
	p.since = Now();
}

bool Companion::LetIn(uint64_t peer, const std::string &id, const std::string &token)
{
	CompanionDevice device;
	const char *no = nullptr;
	{
		std::lock_guard<std::mutex> lock(mutex);
		auto it = peers.find(peer);
		if(it == peers.end())
			return false; // gone in the meantime
		// As it is now: it may have been forgotten since it was looked at
		const auto d = std::find_if(devices.begin(), devices.end(), [&](const CompanionDevice &known) { return known.id == id; });
		if(d == devices.end())
			no = "token";
		else if(In() >= kCompanionMaxConnected)
			no = "full";
		else
		{
			device = *d;
			it->second.stage = Peer::Stage::In;
			it->second.id = id;
		}
	}
	if(no)
	{
		Refuse(peer, no);
		return false;
	}
	SendPieces(peer, "ok\n" + device.id + "\n" + token + "\n" + RightsText(device.rights));
	if(callbacks.on_open)
		callbacks.on_open(peer, device);
	return true;
}

void Companion::Allow(uint64_t peer, CompanionRights rights)
{
	CompanionDevice device;
	device.id = RandomText(6);
	const std::string token = RandomText(24);
	device.mark = CompanionTokenMark(token);
	device.rights = rights;
	if(device.id.empty() || device.mark.empty())
		return Deny(peer);
	bool full = false;
	{
		std::lock_guard<std::mutex> lock(mutex);
		auto it = peers.find(peer);
		if(it == peers.end() || it->second.stage != Peer::Stage::Asking)
			return;
		device.name = it->second.name;
		device.kind = it->second.kind;
		full = In() >= kCompanionMaxConnected;
		if(!full)
			devices.push_back(device);
	}
	if(full)
		return Refuse(peer, "full"); // and nothing is kept of it: it may ask again
	if(callbacks.on_devices)
		callbacks.on_devices();
	if(LetIn(peer, device.id, token))
		return;
	// Others came in between, or it went: nobody has this token
	{
		std::lock_guard<std::mutex> lock(mutex);
		devices.erase(std::remove_if(devices.begin(), devices.end(), [&](const CompanionDevice &d) { return d.id == device.id; }), devices.end());
	}
	if(callbacks.on_devices)
		callbacks.on_devices();
}

void Companion::Deny(uint64_t peer)
{
	{
		std::lock_guard<std::mutex> lock(mutex);
		auto it = peers.find(peer);
		if(it == peers.end() || it->second.stage != Peer::Stage::Asking)
			return;
	}
	Refuse(peer, "denied");
}

bool Companion::Send(uint64_t peer, const std::string &text)
{
	{
		std::lock_guard<std::mutex> lock(mutex);
		auto it = peers.find(peer);
		if(it == peers.end() || it->second.stage != Peer::Stage::In)
			return false;
	}
	return text.size() <= kCompanionMaxOut && SendPieces(peer, text);
}

bool Companion::SendPieces(uint64_t peer, const std::string &text)
{
	if(!web)
		return false;
	std::vector<uint8_t> piece;
	size_t from = 0;
	do
	{
		const size_t n = std::min(kPiece, text.size() - from);
		piece.assign(1, static_cast<uint8_t>((from == 0 ? kFirst : 0) | (from + n == text.size() ? kLast : 0)));
		piece.insert(piece.end(), text.begin() + static_cast<std::ptrdiff_t>(from), text.begin() + static_cast<std::ptrdiff_t>(from + n));
		if(!web->Send(peer, piece.data(), piece.size()))
			return false;
		from += n;
	} while(from < text.size());
	return true;
}

size_t Companion::Waiting(uint64_t peer)
{
	return web ? web->Buffered(peer) : 0;
}

bool Companion::Who(uint64_t peer, CompanionDevice &device)
{
	std::lock_guard<std::mutex> lock(mutex);
	const auto it = peers.find(peer);
	if(it == peers.end() || it->second.stage != Peer::Stage::In)
		return false;
	const auto d = std::find_if(devices.begin(), devices.end(), [&](const CompanionDevice &known) { return known.id == it->second.id; });
	if(d == devices.end())
		return false;
	device = *d;
	return true;
}

void Companion::OnClosed(uint64_t peer)
{
	{
		std::lock_guard<std::mutex> lock(mutex);
		auto it = peers.find(peer);
		if(it == peers.end())
			return;
		const bool known = it->second.stage == Peer::Stage::Asking || it->second.stage == Peer::Stage::In;
		peers.erase(it);
		if(!known)
			return;
	}
	if(callbacks.on_closed)
		callbacks.on_closed(peer);
}

std::vector<CompanionDevice> Companion::Devices()
{
	std::lock_guard<std::mutex> lock(mutex);
	return devices;
}

void Companion::SetRights(const std::string &id, CompanionRights rights)
{
	{
		std::lock_guard<std::mutex> lock(mutex);
		auto it = std::find_if(devices.begin(), devices.end(), [&](const CompanionDevice &d) { return d.id == id; });
		if(it == devices.end() || it->rights == rights)
			return;
		it->rights = rights;
	}
	if(callbacks.on_devices)
		callbacks.on_devices();
}

void Companion::Rename(const std::string &id, const std::string &name)
{
	const std::string clean = TruncateUtf8(CleanInviteName(name), kCompanionMaxName);
	{
		std::lock_guard<std::mutex> lock(mutex);
		auto it = std::find_if(devices.begin(), devices.end(), [&](const CompanionDevice &d) { return d.id == id; });
		if(it == devices.end() || clean.empty() || it->name == clean)
			return;
		it->name = clean;
	}
	if(callbacks.on_devices)
		callbacks.on_devices();
}

void Companion::Forget(const std::string &id)
{
	std::vector<uint64_t> out;
	{
		std::lock_guard<std::mutex> lock(mutex);
		auto it = std::find_if(devices.begin(), devices.end(), [&](const CompanionDevice &d) { return d.id == id; });
		if(it == devices.end())
			return;
		devices.erase(it);
		for(const auto &entry : peers)
		{
			if(entry.second.stage == Peer::Stage::In && entry.second.id == id)
				out.push_back(entry.first);
		}
	}
	for(uint64_t peer : out)
	{
		SendPieces(peer, "no\ntoken");
		web->Close(peer);
		OnClosed(peer);
	}
	if(callbacks.on_devices)
		callbacks.on_devices();
}

MeetState Companion::State()
{
	return worker ? worker->State() : MeetState::Off;
}

} // namespace coplay
