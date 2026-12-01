// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_DESKTOP_H
#define COPLAY_DESKTOP_H

/*
 * Remote desktop's one pointer (docs/remote-desktop.md). The host shares a computer, this one or a
 * game computer, and lets guests control it; on a game computer the host's own mouse and keyboard
 * may control it too, over its picture (Control the game computer). That computer has one
 * pointer: whoever uses it keeps it, and a guest gets it once it rested for kDesktopRestMs. The
 * host's own takes it at once: the guests are there by the host's leave.
 */

#include "protocol.h"

#include <cstdint>
#include <functional>

namespace coplay {

/** The host's own mouse and keyboard; guests are their slots, 1 to 255. */
constexpr int kDesktopHost = 0;
/** Nobody has the pointer. */
constexpr int kDesktopNobody = -1;
/** How long whoever has the pointer leaves it alone before a guest gets it. */
constexpr uint64_t kDesktopRestMs = 500;

/** Decides who has the pointer, and puts in what they do. One thread uses it. */
class DesktopPointer
{
	public:
		/** Where it goes: this computer's input, or a game computer (GameComputerClient::MoveDesktop). */
		struct Out
		{
			/**
			 * The pointer to state.x/state.y (0..65535 over what is shared, from the top left),
			 * state's buttons and keys held, the wheel moved by wheel_y/wheel_x since the last.
			 */
			std::function<void(const KeyMouseState &state, int wheel_y, int wheel_x)> apply;
			/** Let go of every key and button held there. */
			std::function<void()> let_go;
		};

		explicit DesktopPointer(Out out = Out());
		void SetOut(Out out);

		/**
		 * What `who` (kDesktopHost or a guest's slot) holds and where it points, at now_ms (any
		 * steady clock in ms). False when somebody else has the pointer: the update is dropped.
		 * Taken from somebody, what they held is let go of first.
		 */
		bool Update(int who, const KeyMouseState &state, int wheel_y, int wheel_x, uint64_t now_ms);
		/**
		 * `who` stops (it left, was switched off, or its menu opened). If it had the pointer, all
		 * it held is let go of and nobody has it: true then.
		 */
		bool Leave(int who);
		/** Nobody has it, without a word to Out (what it went to is gone). */
		void Reset();
		/** Who has it: kDesktopHost, a guest's slot, or kDesktopNobody. */
		int Owner() const	{ return owner; }

	private:
		Out out;
		int owner = kDesktopNobody;
		uint64_t owner_ms = 0;
};

} // namespace coplay

#endif // COPLAY_DESKTOP_H
