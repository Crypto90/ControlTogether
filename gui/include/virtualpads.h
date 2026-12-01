// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_VIRTUALPADS_H
#define PSRPT_VIRTUALPADS_H

// Game controllers on this computer that the players' controllers drive, for a game on
// the host's computer (docs/pc-source.md): Xbox 360 controllers, which games, Steam and the
// Xbox app all take. On Windows through the ViGEmBus driver (BSD-3-Clause, by Nefarius
// Software Solutions), whose signed setup comes with the app; on Linux through the kernel's
// uinput; macOS has none for apps (friends watch there).
//
// A game computer (docs/game-computer.md) plugs in what each player holds where it can (from
// 0.9.10, SetKinds()): a DualSense on Linux through the kernel's uhid (hid-playstation takes it as
// the real one: motion, touchpad, adaptive triggers, light bar), a DualShock 4 on Windows through
// ViGEmBus (motion, touchpad, light bar); the reports are coplay/gamecomputer_pads.h's.

#include <coplay/gamecomputer.h>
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
		/**
		 * Whether this build can plug in PlayStation controllers on this system at all: Linux (a
		 * DualSense, uhid) and Windows (a DualShock 4, ViGEmBus).
		 */
		static bool PlayStationBuilt();
		/**
		 * Why a DualSense cannot be plugged in now though Xbox controllers can (Linux: /dev/uhid not
		 * open to this user; SetUp() allows it with the same rule); empty if it can, or elsewhere.
		 */
		static QString PlayStationProblem();
		/** The kind this system plugs in for a player who holds `wanted` (coplay::GcPadKind), if it can. */
		static uint8_t NearestKind(uint8_t wanted);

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
		/**
		 * Makes sure there are as many controllers as `kinds` has (a coplay::GcPadKind each), in this
		 * order: a player whose kind changes is unplugged and plugged in again as that kind. Where
		 * this system has no such controller it plugs in the nearest it has (NearestKind()), and an
		 * Xbox 360 controller where that fails (Kind() says what is plugged in).
		 */
		void SetKinds(const std::vector<uint8_t> &kinds);
		/** What is plugged in for controller `index` (a coplay::GcPadKind). */
		uint8_t Kind(int index) const;
		/** Why the last PlayStation controller asked for became an Xbox 360 controller; empty if none did. */
		QString KindProblem() const;
		/** What controller `index` presses now (motion and touch on a DualSense or DualShock 4). */
		void Set(int index, const coplay::PadState &state);

		/** The game makes a controller rumble (0..255 each); on the driver's thread. */
		std::function<void(int index, uint8_t left, uint8_t right)> on_rumble;
		/**
		 * A DualSense or DualShock 4 was plugged in, or the game set its triggers, light bar or
		 * player lights: everything set so far, with its kind. On the driver's thread (or the one
		 * that plugs it in).
		 */
		std::function<void(int index, const coplay::GcPadFeedback &feedback)> on_feedback;

	private:
		struct Private;
		std::unique_ptr<Private> d;
};

#endif // PSRPT_VIRTUALPADS_H
