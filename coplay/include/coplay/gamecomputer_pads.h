// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_GAMECOMPUTER_PADS_H
#define COPLAY_GAMECOMPUTER_PADS_H

/*
 * The PlayStation controllers a game computer plugs in for the players (from 0.9.10,
 * docs/game-computer.md): the reports of a DualSense and of a DualShock 4 as the system's drivers,
 * Steam and games read them, built from a player's PadState, and what a game's output report sets
 * on them. Plain bytes only: VirtualPads (gui/) hands them to uhid on Linux (a DualSense, as the
 * kernel's hid-playstation knows it) and to ViGEmBus on Windows (a DualShock 4).
 *
 * Motion: PadState's gyro is in radians a second, its accelerometer in g (as SDL gives them, the
 * app's controllers). Both controllers count 16 a degree a second and 8192 a g, which the
 * calibration the virtual DualSense gives says too.
 */

#include "gamecomputer.h"
#include "protocol.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace coplay {

/** Sony's DualSense, wired. */
constexpr uint16_t kDualSenseVendorId = 0x054c;
constexpr uint16_t kDualSenseProductId = 0x0ce6;
/** Its USB input report, id 1 first. */
constexpr size_t kDualSenseInputReportSize = 64;
/** A DualShock 4's USB input report without its id: ViGEm's DS4_REPORT_EX. */
constexpr size_t kDualShock4ReportSize = 63;

/** The DualSense's own USB report descriptor, which hid-playstation, Steam and SDL expect. */
const std::vector<uint8_t> &DualSenseReportDescriptor();

/** Gyro (radians a second) and accelerometer (g) as the controllers count them. */
int16_t PadGyroRaw(float radians_per_second);
int16_t PadAccelRaw(float g);

/**
 * The DualSense's USB input report (id 1) for a player's state: sticks, triggers, buttons (the
 * touchpad's click its own), motion and both touch points. `seq` counts the reports, `timestamp`
 * is the controller's clock (a third of a microsecond each).
 */
void BuildDualSenseInputReport(const PadState &state, uint8_t seq, uint32_t timestamp,
	std::array<uint8_t, kDualSenseInputReportSize> &out);

/**
 * The feature reports hid-playstation, Steam and SDL ask a DualSense for, with their id first:
 * calibration (0x05: no bias, the ranges that keep 16 a degree a second and 8192 a g), pairing
 * (0x09: its address, which tells one controller from the next, `mac` as printed) and firmware
 * (0x20). False for any other.
 */
bool DualSenseFeatureReport(uint8_t id, const std::array<uint8_t, 6> &mac, std::vector<uint8_t> &out);

/** What a game's output report sets on a DualSense. */
struct DualSenseOutput
{
	/** The motors (compatible vibration): left the strong one, as GcStatus' rumble. */
	bool rumble = false;
	uint8_t rumble_left = 0;
	uint8_t rumble_right = 0;
	/** Which trigger's effect it set (each has its own flag). */
	bool left_trigger = false;
	bool right_trigger = false;
	/** The rest: feedback.set says which parts the report set (GcPadFeedbackPart). */
	GcPadFeedback feedback;
};

/** Reads an output report: USB (id 0x02) or Bluetooth (id 0x31, its tag byte first). False for others. */
bool ParseDualSenseOutputReport(const uint8_t *data, size_t size, DualSenseOutput &out);
/** What `output` set, into what is kept for that controller (the parts it did not set stay). */
void ApplyDualSenseOutput(const DualSenseOutput &output, GcPadFeedback &kept);

/** The five player lights a PS5 lights for player `number` (1 to 5); 0 for anything else. */
uint8_t DualSensePlayerLights(int number);

/**
 * A DualShock 4's USB input report without its id (ViGEm's DS4_REPORT_EX): sticks, triggers,
 * buttons, motion and the current touch points. `timestamp` counts 5.33 µs steps; `touch_packet`
 * counts the touch reports.
 */
void BuildDualShock4Report(const PadState &state, uint16_t timestamp, uint8_t touch_packet,
	std::array<uint8_t, kDualShock4ReportSize> &out);

} // namespace coplay

#endif // COPLAY_GAMECOMPUTER_PADS_H
