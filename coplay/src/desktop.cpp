// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Remote desktop's one pointer (desktop.h).

#include <coplay/desktop.h>

#include <utility>

namespace coplay {

DesktopPointer::DesktopPointer(Out out)
	: out(std::move(out))
{
}

void DesktopPointer::SetOut(Out o)
{
	out = std::move(o);
}

bool DesktopPointer::Update(int who, const KeyMouseState &state, int wheel_y, int wheel_x, uint64_t now_ms)
{
	if(owner != who && owner != kDesktopNobody)
	{
		// A guest waits until whoever has it leaves it alone; the host's own takes it at once
		if(who != kDesktopHost && now_ms - owner_ms < kDesktopRestMs)
			return false;
		// Nothing of the one before stays held
		if(out.let_go)
			out.let_go();
	}
	owner = who;
	owner_ms = now_ms;
	if(out.apply)
		out.apply(state, wheel_y, wheel_x);
	return true;
}

bool DesktopPointer::Leave(int who)
{
	if(owner != who || who == kDesktopNobody)
		return false;
	owner = kDesktopNobody;
	if(out.let_go)
		out.let_go();
	return true;
}

void DesktopPointer::Reset()
{
	owner = kDesktopNobody;
}

} // namespace coplay
