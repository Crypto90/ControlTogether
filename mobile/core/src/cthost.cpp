// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Sharing one's own console or game computer from the phone or tablet (ctmobile.h, "hosting"):
// coplay's Host as the desktop app runs it while sharing, fed by ct_console or ct_gc, with the
// meeting point so that friends get in without a forwarded port.

#include "ctmobile.h"
#include "ctinternal.h"

#include <coplay/host.h>
#include <coplay/invite.h>
#include <coplay/meet.h>
#include <coplay/stun.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

using namespace coplay;

namespace {

void Out(const std::string &text, char *out, size_t size)
{
	if(!out || !size)
		return;
	const size_t n = std::min(text.size(), size - 1);
	std::memcpy(out, text.data(), n);
	out[n] = '\0';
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

const char *ModeOf(MixMode m)
{
	switch(m)
	{
		case MixMode::Together: return "together";
		case MixMode::LastActive: return "turns";
		case MixMode::HostOnly: return "host";
		default: return "each";
	}
}

} // namespace

struct ct_host
{
	HostConfig config;
	std::unique_ptr<Host> host;
	ct_callbacks cb{};
	std::string name;
	std::string invite;
	std::mutex mutex;
	ct_console *console = nullptr;
	ct_gc *gc = nullptr;

	/** Who is here, as a guest's state has them (the host first, slot 0), for the app's lists. */
	void SendState()
	{
		if(!cb.state || !host)
			return;
		std::string j = "{\"you\":0,\"mode\":\"" + std::string(ModeOf(host->GetMixMode())) + "\"";
		j += ",\"locked\":" + std::string(host->Locked() ? "true" : "false");
		j += ",\"players\":[{\"slot\":0,\"name\":" + Js(name) + ",\"host\":true,\"canControl\":true,\"inControl\":"
			+ (host->HostInControl() ? "true" : "false") + "}";
		for(const GuestInfo &g : host->Guests())
		{
			j += ",{\"slot\":" + std::to_string(g.slot) + ",\"name\":" + Js(g.name) + ",\"host\":false";
			j += ",\"canControl\":" + std::string(g.can_control ? "true" : "false");
			j += ",\"inControl\":" + std::string(g.in_control ? "true" : "false");
			j += ",\"controller\":" + std::to_string(static_cast<int>(g.controller));
			j += ",\"battery\":" + std::to_string(g.battery) + ",\"media\":" + std::to_string(g.media);
			j += ",\"rtt\":" + std::to_string(g.rtt_ms) + ",\"web\":" + std::string(g.web ? "true" : "false") + "}";
		}
		j += "],\"pending\":[";
		bool first = true;
		for(const PendingGuest &p : host->Pending())
		{
			j += std::string(first ? "" : ",") + "{\"id\":\"" + std::to_string(p.id) + "\",\"name\":" + Js(p.name) + "}";
			first = false;
		}
		const HostReach r = host->Reach();
		j += "],\"meet\":" + std::to_string(static_cast<int>(r.meet)) + ",\"publicAddress\":" + Js(r.public_address) + "}";
		cb.state(cb.user, j.c_str());
	}

	void Mixed()
	{
		const PadState p = host->MixedInput();
		if(console)
			ctinternal::ConsoleMixed(console, p);
		else if(gc)
			ctinternal::GcMixed(gc, p);
	}
};

extern "C" {

ct_host *ct_host_new(const char *name, const uint8_t *avatar, size_t avatar_size, int max_guests, int ask,
	const ct_callbacks *callbacks, char *error, size_t error_size)
{
	auto h = std::make_unique<ct_host>();
	if(callbacks)
		h->cb = *callbacks;
	h->name = name && *name ? name : "Host";
	HostConfig &c = h->config;
	c.port = 0; // any free one
	c.name = h->name;
	if(avatar && avatar_size)
		c.avatar.assign(avatar, avatar + avatar_size);
	c.secret = GenerateSecret();
	c.max_guests = static_cast<size_t>(std::max(1, std::min(15, max_guests)));
	c.join_policy = ask ? JoinPolicy::Ask : JoinPolicy::Open;
	c.controller = ControllerKind::DualSense;
	// The meeting point: friends elsewhere get in without a forwarded port
	if(h->cb.http_post)
	{
		c.meet.url = MeetUrlFromInvite("");
		ct_callbacks cb = h->cb;
		c.meet.post = [cb](const HttpRequest &request, HttpResponse &response, std::string *err) {
			const int got = cb.http_post(cb.user, &response, request.url.c_str(), request.body.c_str(), request.timeout_ms);
			if(!got && err)
				*err = "The meeting point did not answer.";
			return got != 0;
		};
		c.meet.stun_servers = DefaultStunServers();
	}
	(void)error;
	(void)error_size;
	return h.release();
}

int ct_host_start(ct_host *h, const char *address, char *invite, size_t invite_size, char *error, size_t error_size)
{
	if(!h || h->host)
		return 0;
	ct_host *self = h;
	HostCallbacks hcb;
	hcb.on_input_changed = [self] { self->Mixed(); };
	hcb.on_keyframe_needed = [self] {
		if(self->console)
			ctinternal::ConsoleKeyframe(self->console);
		else if(self->gc)
			ctinternal::GcKeyframe(self->gc);
	};
	hcb.on_guests_changed = [self] { self->SendState(); };
	hcb.on_reach_changed = [self] { self->SendState(); };
	hcb.on_chat = [self](const ChatMessage &m) {
		if(!self->cb.chat)
			return;
		const std::string j = "{\"seq\":" + std::to_string(m.seq) + ",\"slot\":" + std::to_string(m.slot) + ",\"name\":" + Js(m.name)
			+ ",\"text\":" + Js(m.text) + ",\"own\":" + (m.slot == 0 ? "true" : "false") + "}";
		self->cb.chat(self->cb.user, j.c_str());
	};
	h->host = std::make_unique<Host>(h->config, hcb);
	std::string why;
	if(!h->host->Start(&why))
	{
		Out(why.empty() ? "Sharing could not start here." : why, error, error_size);
		h->host.reset();
		return 0;
	}
	// The invite: this device's address where one is given, else the meeting point alone finds it
	Invite inv;
	inv.host = address ? address : "";
	inv.port = h->host->Port();
	inv.secret = h->config.secret;
	h->invite = EncodeInvite(inv);
	Out(h->invite, invite, invite_size);
	h->SendState();
	return 1;
}

void ct_host_share_console(ct_host *h, ct_console *console)
{
	if(!h || !h->host)
		return;
	std::lock_guard<std::mutex> lock(h->mutex);
	h->gc = nullptr;
	h->console = console;
	h->host->SetStreamInfo(ctinternal::ConsoleStream(console));
	ctinternal::ConsoleShare(console, h->host.get());
}

void ct_host_share_gc(ct_host *h, ct_gc *gc)
{
	if(!h || !h->host)
		return;
	std::lock_guard<std::mutex> lock(h->mutex);
	h->console = nullptr;
	h->gc = gc;
	h->host->SetStreamInfo(ctinternal::GcStream(gc));
	ctinternal::GcShare(gc, h->host.get());
}

void ct_host_set_mode(ct_host *h, int mode)
{
	if(!h || !h->host)
		return;
	h->host->SetMixMode(mode == 1 ? MixMode::LastActive : mode == 2 ? MixMode::HostOnly : mode == 3 ? MixMode::EachOwn : MixMode::Together);
	h->SendState();
}

void ct_host_admit(ct_host *h, const char *pending_id, int allow)
{
	if(h && h->host && pending_id)
		h->host->Admit(std::strtoull(pending_id, nullptr, 10), allow != 0);
}

void ct_host_kick(ct_host *h, int slot)
{
	if(h && h->host && slot > 0)
		h->host->KickGuest(static_cast<uint8_t>(slot));
}

void ct_host_lock(ct_host *h, int locked)
{
	if(h && h->host)
	{
		h->host->SetLocked(locked != 0);
		h->SendState();
	}
}

int ct_host_chat(ct_host *h, const char *text)
{
	if(!h || !h->host || !text || !*text)
		return 0;
	const ChatMessage m = h->host->SendChat(text, ChatEmbed{}, {});
	if(h->cb.chat)
	{
		const std::string j = "{\"seq\":" + std::to_string(m.seq) + ",\"slot\":0,\"name\":" + Js(h->name) + ",\"text\":" + Js(text)
			+ ",\"own\":true}";
		h->cb.chat(h->cb.user, j.c_str());
	}
	return static_cast<int>(m.seq);
}

void ct_host_free(ct_host *h)
{
	if(!h)
		return;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		if(h->console)
			ctinternal::ConsoleShare(h->console, nullptr);
		if(h->gc)
			ctinternal::GcShare(h->gc, nullptr);
		h->console = nullptr;
		h->gc = nullptr;
	}
	if(h->host)
		h->host->Stop();
	delete h;
}

} // extern "C"
