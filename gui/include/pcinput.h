// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_PCINPUT_H
#define PSRPT_PCINPUT_H

// The guests' mouse and keyboard into a game on this computer (docs/pc-source.md, section 7), and
// remote desktop for the guest the host lets control the whole computer (docs/remote-desktop.md):
// Windows' SendInput while the shared window is in front, Linux's uinput while this app is not,
// on a Mac events for the shared program (with the Accessibility permission). Keys come as USB
// HID usages (keymap.h). Keys that leave the game never go through: the Windows or Command key,
// Alt+Tab, Alt+F4, Ctrl+Esc, Ctrl+Alt+Delete.

#include "pcsource.h"

#include <QString>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class PcInput
{
	public:
		/** Why guests cannot use mouse and keyboard on this computer, in words; empty if they can. */
		static QString Problem();
		/** Asks for what is missing: macOS's Accessibility permission. */
		static void AskPermission();

		explicit PcInput(const PcSource::Target &target);
		~PcInput();
		PcInput(const PcInput &) = delete;
		PcInput &operator=(const PcInput &) = delete;

		bool Open(std::string *error);

		/**
		 * Moves and scrolls by this much, and holds these buttons (coplay::MouseButton) and keys
		 * (USB HID usages) from now on, letting go of the others. While the shared game is not in
		 * front, nothing goes through and everything is let go. On the main thread.
		 */
		void Apply(int dx, int dy, int wheel_y, int wheel_x, uint8_t buttons, const std::vector<uint8_t> &keys);
		void ReleaseAll();

		/** The keys of `keys` that may reach the game (no Windows key, Alt+Tab, ...). */
		static std::vector<uint8_t> Allowed(const std::vector<uint8_t> &keys);

		/**
		 * Remote desktop (docs/remote-desktop.md), for the guest the host lets control this
		 * computer: the pointer to (x, y) over the shared screen or window (0..65535 from its top
		 * left; on Linux over the whole desktop), these buttons and keys held, scrolled by this much.
		 * Whatever is in front, every key but Ctrl+Alt+Delete. On the main thread.
		 */
		void ApplyDesktop(uint16_t x, uint16_t y, int wheel_y, int wheel_x, uint8_t buttons, const std::vector<uint8_t> &keys);
		/** The keys of `keys` a remote desktop may press: all but Ctrl+Alt+Delete. */
		static std::vector<uint8_t> AllowedOnDesktop(const std::vector<uint8_t> &keys);
		/**
		 * The app tells whether one of its own windows is in front (Linux, where Wayland does not
		 * say which window is): then nothing goes to the game. Without it, never.
		 */
		static void SetAppInFront(bool (*in_front)());

	private:
		struct Private;
		std::unique_ptr<Private> d;

		bool GameInFront();
		/** Holds these keys and buttons from now on, letting go of the others. */
		void HoldKeys(const std::vector<uint8_t> &wanted);
		void HoldButtons(uint8_t buttons);
		/** The pointer to (x, y) over the shared screen or window, 0..65535 each way. */
		void MoveTo(uint16_t x, uint16_t y);
		/** Remote desktop: keys go to whatever is in front (a Mac otherwise posts them to the shared program). */
		bool desktop = false;
		bool have_desktop_point = false;
		uint16_t desktop_x = 0;
		uint16_t desktop_y = 0;
		void Key(uint8_t hid, bool down);
		void Button(uint8_t button, bool down);
		void Move(int dx, int dy);
		void Wheel(int wheel_y, int wheel_x);
		void Flush();

		PcSource::Target target;
		std::vector<uint8_t> held_keys;
		uint8_t held_buttons = 0;
};

#endif // PSRPT_PCINPUT_H
