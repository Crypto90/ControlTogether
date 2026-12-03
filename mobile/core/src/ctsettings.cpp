// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What the settings need of the core (ctroom.h, "the settings' servers…"): the addresses the
// servers' settings stand for, as the desktop app reads them (gui/src/coplaymeet.cpp,
// gui/src/coplayrooms.cpp CoPlayRooms::UrlFromSetting, coplay::WebUrlFromText); Recent sessions'
// quiet look at the meeting point (gui/src/coplayrecent.cpp); a room's Spotify Jam.

#include "ctroom_internal.h"

#include <coplay/invite.h>
#include <coplay/meet.h>
#include <coplay/protocol.h>
#include <coplay/web.h>

#include <algorithm>
#include <cstring>
#include <string>

using namespace coplay;

namespace {

std::string Trimmed(const char *text)
{
	std::string s = text ? text : "";
	const size_t a = s.find_first_not_of(" \t\r\n");
	if(a == std::string::npos)
		return std::string();
	const size_t b = s.find_last_not_of(" \t\r\n");
	return s.substr(a, b - a + 1);
}

bool Off(const std::string &s)
{
	return MeetIsOff(s);
}

bool StartsWith(const std::string &s, const char *prefix)
{
	return s.compare(0, std::strlen(prefix), prefix) == 0;
}

/** The list of public rooms next to the project's meeting point, as the desktop's CoPlayRooms::ProjectUrl. */
std::string ProjectRoomsUrl()
{
	std::string meet = kDefaultMeetUrl;
	const std::string name = "psrpt_meet.php";
	const size_t at = meet.rfind(name);
	if(at != std::string::npos)
		meet.replace(at, name.size(), "psrpt_rooms.php");
	return meet;
}

/**
 * One's own list of rooms as typed: https://, except on this device (a list that anybody on the
 * way could change is worse than none). Empty when it is no such address.
 */
std::string RoomsUrlFromText(std::string text)
{
	if(text.size() > 300)
		return std::string();
	for(char c : text)
	{
		if(static_cast<unsigned char>(c) <= ' ' || c == '"' || c == '<' || c == '>' || c == '\\')
			return std::string();
	}
	if(text.find("://") == std::string::npos)
		text = "https://" + text;
	const bool https = StartsWith(text, "https://");
	const bool http = StartsWith(text, "http://");
	if(!https && !http)
		return std::string();
	const std::string rest = text.substr(https ? 8 : 7);
	std::string host;
	if(!rest.empty() && rest[0] == '[')
	{
		const size_t end = rest.find(']');
		if(end == std::string::npos)
			return std::string();
		host = rest.substr(1, end - 1);
	}
	else
		host = rest.substr(0, rest.find_first_of("/:?#"));
	if(host.empty())
		return std::string();
	if(http && host != "127.0.0.1" && host != "localhost" && host != "::1")
		return std::string();
	return text;
}

void Out(const std::string &text, char *out, size_t size)
{
	if(!out || !size)
		return;
	const size_t n = std::min(text.size(), size - 1);
	std::memcpy(out, text.data(), n);
	out[n] = '\0';
}

} // namespace

extern "C" {

int ct_server_url(int kind, const char *setting, char *out, size_t out_size)
{
	const std::string text = Trimmed(setting);
	std::string url;
	switch(kind)
	{
		case CT_SERVER_MEET:
			if(Off(text))
				break;
			url = MeetUrlFromText(text);
			if(url.empty())
			{
				Out("", out, out_size);
				return 0;
			}
			break;
		case CT_SERVER_ROOMS:
			if(Off(text))
				break;
			url = text.empty() ? ProjectRoomsUrl() : RoomsUrlFromText(text);
			if(url.empty())
			{
				Out("", out, out_size);
				return 0;
			}
			break;
		case CT_SERVER_PAGE:
			url = WebUrlFromText(text);
			if(url.empty())
			{
				Out("", out, out_size);
				return 0;
			}
			break;
		default:
			Out("", out, out_size);
			return 0;
	}
	Out(url, out, out_size);
	return 1;
}

int ct_recent_look(const char *invite_text, const ct_callbacks *callbacks)
{
	if(!invite_text || !callbacks || !callbacks->http_post)
		return 0;
	Invite invite;
	if(!DecodeInvite(invite_text, invite, nullptr))
		return 0;
	const std::string url = MeetUrlFromInvite(invite.meet);
	if(url.empty())
		return 0;
	const ct_callbacks cb = *callbacks;
	const HttpPost post = [cb](const HttpRequest &request, HttpResponse &response, std::string *err) {
		const int got = cb.http_post(cb.user, &response, request.url.c_str(), request.body.c_str(), request.timeout_ms);
		if(!got && err)
			*err = "The meeting point did not answer.";
		return got != 0;
	};
	switch(LookForHost(url, post, invite.secret))
	{
		case HostLook::There: return 1;
		case HostLook::NotThere: return 2;
		default: return 0;
	}
}

int ct_protocol_version(void)
{
	return kProtocolVersion;
}

int ct_jam_check(const char *link)
{
	const std::string text = Trimmed(link);
	if(text.empty() || text.size() > 200)
		return 0;
	for(char c : text)
	{
		if(static_cast<unsigned char>(c) <= ' ' || c == '"' || c == '<' || c == '>' || c == '\\')
			return 0;
	}
	// Only Spotify's own addresses are opened from a room, as the desktop's
	for(const char *site : { "https://open.spotify.com/", "https://spotify.link/" })
	{
		if(StartsWith(text, site) && text.size() > std::strlen(site))
			return 1;
	}
	return 0;
}

int ct_host_set_jam(ct_host *h, const char *link)
{
	const std::string text = Trimmed(link);
	if(!text.empty() && !ct_jam_check(text.c_str()))
		return 0;
	Host *host = ctinternal::HostCore(h);
	if(!host)
		return 0;
	host->SetMusicJam(text);
	return 1;
}

} // extern "C"
