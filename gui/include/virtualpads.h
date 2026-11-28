// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_VIRTUALPADS_H
#define PSRPT_VIRTUALPADS_H

// Game controllers on this computer that the players' controllers drive, for a game on
// the host's computer (docs/pc-source.md): Xbox 360 controllers, which games, Steam and the
// Xbox app all take. On Windows through the ViGEmBus driver (BSD-3-Clause, by Nefarius
// Software Solutions), whose signed setup comes with the app; on Linux through the kernel's
// uinput; macOS has none for apps (friends watch there).

#include <coplay/protocol.h>

#include <QString>

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

class VirtualPads
{
	public:
		/** The most controllers there can be (XInput's four, the host's own one among them). */
		static constexpr int kMaxPads = 4;

		/** Whether this build has virtual controllers on this system at all. */
		static bool Built();
		/**
		 * Windows: the driver's own setup, which comes with the app (drivers/ in its folder; the
		 * installer runs it too); empty elsewhere, or when it is not there.
		 */
		static QString DriverSetup();
		/** Linux: the command that lets this app add controllers (a udev rule); empty elsewhere. */
		static QString FixCommand();

		/** How SetUp() went. */
		enum class SetUpResult
		{
			Done,        ///< Controllers can be added now
			Restart,     ///< The system wants a restart first (an older driver was replaced)
			Cancelled,   ///< The person said no to the system's question
			Failed       ///< It did not work: the text says why
		};
		/**
		 * Whether SetUp() can do it here at one click: Windows with the driver's setup in the
		 * app's folder, Linux with pkexec (which asks for the password).
		 */
		static bool CanSetUp();
		/**
		 * Sets up what the players' controllers need, with the system's permission: on Windows the
		 * driver's setup (Windows asks whether it may change this computer), on Linux the udev rule of
		 * FixCommand() through pkexec (asks for the password). Waits until it is done, so not on the
		 * UI thread. `window` is the window the system's question belongs to (Windows; may be 0).
		 */
		static SetUpResult SetUp(quintptr window, QString *why);

		/**
		 * Windows: whether this XInput slot (0..3) is one of this app's controllers right now, so
		 * that the app does not take its friends' controllers for the host's own. (On Linux they
		 * carry "ControlTogether" in their name.)
		 */
		static bool IsOwnSlot(int slot);
		/** Counts up each time this app starts plugging controllers in; 0 if it never has. */
		static int PlugGeneration();
		/** Whether any of this app's controllers are plugged in now. */
		static bool AnyPlugged();
		/**
		 * Why there are no virtual controllers right now, in words for the Host page; empty if
		 * there are. Asks the driver, so not every frame.
		 */
		static QString Problem();

		VirtualPads();
		~VirtualPads();
		VirtualPads(const VirtualPads &) = delete;
		VirtualPads &operator=(const VirtualPads &) = delete;

		bool Open(std::string *error);
		void Close();
		bool IsOpen() const;

		/**
		 * Makes sure there are this many controllers, plugged in this order; the game numbers
		 * them as they come (after any real one already there). Fewer unplugs the last ones.
		 */
		void SetCount(int count);
		int Count() const;
		/** What controller `index` presses now. */
		void Set(int index, const coplay::PadState &state);

		/** The game makes a controller rumble (0..255 each); on the driver's thread. */
		std::function<void(int index, uint8_t left, uint8_t right)> on_rumble;

	private:
		struct Private;
		std::unique_ptr<Private> d;
};

#endif // PSRPT_VIRTUALPADS_H
