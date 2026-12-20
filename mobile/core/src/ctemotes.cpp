// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "ctemotes.h"

#include <algorithm>

namespace ctemotes {

namespace {

// The same bits as the console library's (coplay::PadButton)
constexpr uint32_t kCross = 1u << 0, kCircle = 1u << 1, kSquare = 1u << 2, kTriangle = 1u << 3;
constexpr uint32_t kLeft = 1u << 4, kRight = 1u << 5, kUp = 1u << 6, kDown = 1u << 7;
constexpr uint32_t kL1 = 1u << 8, kR1 = 1u << 9, kR3 = 1u << 11, kShare = 1u << 13;
/** Up, right, down, left; then Triangle, Circle, Cross, Square where those directions are (Y, B, A, X). */
constexpr uint32_t kSpots[8] = { kUp, kRight, kDown, kLeft, kTriangle, kCircle, kCross, kSquare };
constexpr uint32_t kWheel = kUp | kRight | kDown | kLeft | kTriangle | kCircle | kCross | kSquare | kL1 | kR1 | kR3;

} // namespace

std::vector<std::string> Packs(const char *csv)
{
	std::vector<std::string> out;
	std::string one;
	for(const char *p = csv ? csv : ""; ; ++p)
	{
		if(*p == ',' || *p == '\0')
		{
			if(!one.empty())
				out.push_back(one);
			one.clear();
			if(*p == '\0')
				break;
		}
		else if((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '-')
			one += *p;
	}
	if(std::find(out.begin(), out.end(), "free") == out.end())
		out.insert(out.begin(), "free");
	return out;
}

void Combo::Apply(uint32_t &buttons, uint64_t now_ms, bool active, const std::vector<std::string> &packs, const std::string &pack_now,
	const std::function<bool(const std::string &, int)> &send, std::string *chosen)
{
	const bool create = (buttons & kShare) != 0;
	if(active && create && !held)
	{
		*this = Combo();
		held = true;
		since = now_ms;
		before = buttons & ~kShare;
		pack = std::find(packs.begin(), packs.end(), pack_now) != packs.end() ? pack_now : std::string("free");
	}
	if(held)
	{
		if(active && create)
		{
			buttons &= ~kShare;
			before &= buttons;
			const uint32_t fresh = buttons & kWheel & ~before;
			const uint32_t pressed = fresh & ~seen;
			seen = fresh;
			buttons &= ~fresh;
			if(pressed)
			{
				// The right stick keeps the last seconds (ctclip.h): no emote, and the wheel stays as it was
				if(pressed & kR3)
				{
					used = true;
					keep = true;
				}
				pressed_once = pressed_once || (pressed & ~kR3) != 0;
				if((pressed & (kL1 | kR1)) && !packs.empty())
				{
					const auto at = std::find(packs.begin(), packs.end(), pack);
					size_t i = at == packs.end() ? 0 : static_cast<size_t>(at - packs.begin());
					i = (i + ((pressed & kR1) ? 1 : packs.size() - 1)) % packs.size();
					pack = packs[i];
					if(chosen)
						*chosen = pack;
					used = true;
					lit = -1;
				}
				for(int i = 0; i < 8; i++)
				{
					if(pressed & kSpots[i])
					{
						used = true;
						if(send && send(pack, i))
						{
							lit = i;
							lit_at = now_ms;
						}
						break;
					}
				}
			}
		}
		else
		{
			const bool tap = active && !used;
			held = false;
			if(tap)
				tap_until = now_ms + kCreateTapMs;
		}
	}
	if(tap_until)
	{
		if(now_ms < tap_until)
			buttons |= kShare;
		else
			tap_until = 0;
	}
}

std::string Combo::WheelJson(uint64_t now_ms, size_t packs) const
{
	const bool shown = held && (pressed_once || now_ms - since >= kWheelAfterMs);
	const bool lit_now = lit >= 0 && now_ms - lit_at < 1600;
	return std::string("{\"wheel\":{\"shown\":") + (shown ? "true" : "false") + ",\"pack\":\"" + (pack.empty() ? "free" : pack)
		+ "\",\"lit\":" + std::to_string(lit_now ? lit : -1) + ",\"litAgo\":" + std::to_string(lit_now ? now_ms - lit_at : 0)
		+ ",\"more\":" + (packs > 1 ? "true" : "false") + "}}";
}

} // namespace ctemotes
