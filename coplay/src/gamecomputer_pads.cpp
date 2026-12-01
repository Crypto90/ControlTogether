// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// A DualSense's and a DualShock 4's reports for a game computer's players (gamecomputer_pads.h).
// The layouts are the ones the Linux kernel's hid-playstation reads (struct dualsense_input_report,
// dualsense_output_report_common, the calibration and pairing feature reports) and that ViGEm's
// DS4_REPORT_EX has.

#include <coplay/gamecomputer_pads.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace coplay {

namespace {

constexpr float kPi = 3.14159265358979f;
/** Both controllers' gyro: 16 a degree a second (±2000°/s in 16 bits); accelerometer: 8192 a g. */
constexpr float kGyroPerDegree = 16.0f;
constexpr float kAccelPerG = 8192.0f;

void Le16(uint8_t *p, int v)
{
	const uint16_t u = static_cast<uint16_t>(static_cast<int16_t>(v));
	p[0] = static_cast<uint8_t>(u);
	p[1] = static_cast<uint8_t>(u >> 8);
}

void Le32(uint8_t *p, uint32_t v)
{
	for(int i = 0; i < 4; i++)
		p[i] = static_cast<uint8_t>(v >> (8 * i));
}

/** A stick's axis (-32768..32767, up negative) as one byte (0..255, up 0), as both controllers have it. */
uint8_t Axis(int16_t v)
{
	return static_cast<uint8_t>((static_cast<int>(v) + 32768) >> 8);
}

/** The D-pad as a hat: 0 up, clockwise to 7 up-left, 8 nothing (DualSense and DualShock 4 alike). */
uint8_t Hat(uint32_t buttons)
{
	const bool up = buttons & kButtonDpadUp, down = buttons & kButtonDpadDown;
	const bool left = buttons & kButtonDpadLeft, right = buttons & kButtonDpadRight;
	if(up && right)
		return 1;
	if(down && right)
		return 3;
	if(down && left)
		return 5;
	if(up && left)
		return 7;
	if(up)
		return 0;
	if(right)
		return 2;
	if(down)
		return 4;
	if(left)
		return 6;
	return 8;
}

/** A touch point as both controllers send it: id (high bit: not touching), then 12 bits of x and of y. */
void TouchPoint(const PadTouch &t, int max_y, uint8_t *out)
{
	const bool down = t.id >= 0;
	out[0] = static_cast<uint8_t>((down ? (t.id & 0x7f) : 0) | (down ? 0 : 0x80));
	const int x = std::clamp<int>(t.x, 0, 1919);
	// PadState's y runs to 1079 (the DualSense's); the DualShock 4's touchpad is lower
	const int y = std::clamp<int>(max_y == 1079 ? t.y : t.y * max_y / 1079, 0, max_y);
	out[1] = static_cast<uint8_t>(x);
	out[2] = static_cast<uint8_t>(((x >> 8) & 0x0f) | ((y & 0x0f) << 4));
	out[3] = static_cast<uint8_t>(y >> 4);
}

} // namespace

const std::vector<uint8_t> &DualSenseReportDescriptor()
{
	// A wired DualSense's own (input 1: 63 bytes; output 2; the feature reports, sizes as hid-playstation asks them)
	static const std::vector<uint8_t> descriptor = {
		0x05, 0x01, 0x09, 0x05, 0xA1, 0x01, 0x85, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x32, 0x09, 0x35,
		0x09, 0x33, 0x09, 0x34, 0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, 0x06, 0x81, 0x02, 0x06,
		0x00, 0xFF, 0x09, 0x20, 0x95, 0x01, 0x81, 0x02, 0x05, 0x01, 0x09, 0x39, 0x15, 0x00, 0x25, 0x07,
		0x35, 0x00, 0x46, 0x3B, 0x01, 0x65, 0x14, 0x75, 0x04, 0x95, 0x01, 0x81, 0x42, 0x65, 0x00, 0x05,
		0x09, 0x19, 0x01, 0x29, 0x0F, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x0F, 0x81, 0x02, 0x06,
		0x00, 0xFF, 0x09, 0x21, 0x95, 0x0D, 0x81, 0x02, 0x06, 0x00, 0xFF, 0x09, 0x22, 0x15, 0x00, 0x26,
		0xFF, 0x00, 0x75, 0x08, 0x95, 0x34, 0x81, 0x02, 0x85, 0x02, 0x09, 0x23, 0x95, 0x2F, 0x91, 0x02,
		0x85, 0x05, 0x09, 0x33, 0x95, 0x28, 0xB1, 0x02, 0x85, 0x08, 0x09, 0x34, 0x95, 0x2F, 0xB1, 0x02,
		0x85, 0x09, 0x09, 0x24, 0x95, 0x13, 0xB1, 0x02, 0x85, 0x0A, 0x09, 0x25, 0x95, 0x1A, 0xB1, 0x02,
		0x85, 0x20, 0x09, 0x26, 0x95, 0x3F, 0xB1, 0x02, 0x85, 0x21, 0x09, 0x27, 0x95, 0x04, 0xB1, 0x02,
		0x85, 0x22, 0x09, 0x40, 0x95, 0x3F, 0xB1, 0x02, 0x85, 0x80, 0x09, 0x28, 0x95, 0x3F, 0xB1, 0x02,
		0x85, 0x81, 0x09, 0x29, 0x95, 0x3F, 0xB1, 0x02, 0x85, 0x82, 0x09, 0x2A, 0x95, 0x09, 0xB1, 0x02,
		0x85, 0x83, 0x09, 0x2B, 0x95, 0x3F, 0xB1, 0x02, 0x85, 0x84, 0x09, 0x2C, 0x95, 0x3F, 0xB1, 0x02,
		0x85, 0x85, 0x09, 0x2D, 0x95, 0x02, 0xB1, 0x02, 0x85, 0xA0, 0x09, 0x2E, 0x95, 0x01, 0xB1, 0x02,
		0x85, 0xE0, 0x09, 0x2F, 0x95, 0x3F, 0xB1, 0x02, 0x85, 0xF0, 0x09, 0x30, 0x95, 0x3F, 0xB1, 0x02,
		0x85, 0xF1, 0x09, 0x31, 0x95, 0x3F, 0xB1, 0x02, 0x85, 0xF2, 0x09, 0x32, 0x95, 0x0F, 0xB1, 0x02,
		0x85, 0xF4, 0x09, 0x35, 0x95, 0x3F, 0xB1, 0x02, 0x85, 0xF5, 0x09, 0x36, 0x95, 0x03, 0xB1, 0x02,
		0xC0,
	};
	return descriptor;
}

int16_t PadGyroRaw(float radians_per_second)
{
	if(!std::isfinite(radians_per_second))
		return 0;
	const float raw = radians_per_second * (180.0f / kPi) * kGyroPerDegree;
	return static_cast<int16_t>(std::lround(std::clamp(raw, -32768.0f, 32767.0f)));
}

int16_t PadAccelRaw(float g)
{
	if(!std::isfinite(g))
		return 0;
	return static_cast<int16_t>(std::lround(std::clamp(g * kAccelPerG, -32768.0f, 32767.0f)));
}

void BuildDualSenseInputReport(const PadState &p, uint8_t seq, uint32_t timestamp,
	std::array<uint8_t, kDualSenseInputReportSize> &out)
{
	out.fill(0);
	out[0] = 0x01;
	out[1] = Axis(p.left_x);
	out[2] = Axis(p.left_y);
	out[3] = Axis(p.right_x);
	out[4] = Axis(p.right_y);
	out[5] = p.l2;
	out[6] = p.r2;
	out[7] = seq;
	uint8_t b0 = Hat(p.buttons);
	if(p.buttons & kButtonSquare)
		b0 |= 0x10;
	if(p.buttons & kButtonCross)
		b0 |= 0x20;
	if(p.buttons & kButtonCircle)
		b0 |= 0x40;
	if(p.buttons & kButtonTriangle)
		b0 |= 0x80;
	uint8_t b1 = 0;
	if(p.buttons & kButtonL1)
		b1 |= 0x01;
	if(p.buttons & kButtonR1)
		b1 |= 0x02;
	// The triggers' own buttons: pressed as soon as they move, as on the controller
	if(p.l2 > 0)
		b1 |= 0x04;
	if(p.r2 > 0)
		b1 |= 0x08;
	if(p.buttons & kButtonShare)
		b1 |= 0x10;
	if(p.buttons & kButtonOptions)
		b1 |= 0x20;
	if(p.buttons & kButtonL3)
		b1 |= 0x40;
	if(p.buttons & kButtonR3)
		b1 |= 0x80;
	uint8_t b2 = 0;
	if(p.buttons & kButtonPs)
		b2 |= 0x01;
	if(p.buttons & kButtonTouchpad)
		b2 |= 0x02;
	out[8] = b0;
	out[9] = b1;
	out[10] = b2;
	// Motion: x, y, z of the gyro, then of the accelerometer
	for(int i = 0; i < 3; i++)
	{
		Le16(&out[16 + 2 * i], PadGyroRaw(p.gyro[i]));
		Le16(&out[22 + 2 * i], PadAccelRaw(p.accel[i]));
	}
	Le32(&out[28], timestamp);
	TouchPoint(p.touches[0], 1079, &out[33]);
	TouchPoint(p.touches[1], 1079, &out[37]);
	// On a cable, full: nothing asks for a charge
	out[53] = 0x2a;
}

bool DualSenseFeatureReport(uint8_t id, const std::array<uint8_t, 6> &mac, std::vector<uint8_t> &out)
{
	switch(id)
	{
		case 0x05:
		{
			// Calibration (41 bytes): no bias; gyro ranges of ±(speed × 16) for ±speed, so that 16
			// counts are a degree a second; the accelerometer's ±1 g at ±8192
			out.assign(41, 0);
			out[0] = id;
			const int gyro_range = 8640; // 540°/s × 16
			for(int axis = 0; axis < 3; axis++)
			{
				Le16(&out[7 + 4 * axis], gyro_range);
				Le16(&out[9 + 4 * axis], -gyro_range);
			}
			Le16(&out[19], 540);
			Le16(&out[21], 540);
			for(int axis = 0; axis < 3; axis++)
			{
				Le16(&out[23 + 4 * axis], 8192);
				Le16(&out[25 + 4 * axis], -8192);
			}
			return true;
		}
		case 0x09:
		{
			// Pairing (20 bytes): its own address, last byte first
			out.assign(20, 0);
			out[0] = id;
			for(size_t i = 0; i < 6; i++)
				out[1 + i] = mac[5 - i];
			return true;
		}
		case 0x20:
		{
			// Firmware (64 bytes): a build date and time, the hardware and the firmware's versions, and
			// the update version that decides how its motors are asked (before 2.21: as a DualShock 4)
			out.assign(64, 0);
			out[0] = id;
			const char date[] = "Jun 22 2023";
			const char time[] = "11:00:00";
			std::memcpy(&out[1], date, 11);
			std::memcpy(&out[12], time, 8);
			Le16(&out[20], 0x0003);
			Le16(&out[22], 0x0001);
			Le32(&out[24], 0x00000411);
			Le32(&out[28], 0x01000218);
			Le16(&out[44], 0x0213);
			return true;
		}
		default:
			return false;
	}
}

bool ParseDualSenseOutputReport(const uint8_t *data, size_t size, DualSenseOutput &out)
{
	out = DualSenseOutput();
	if(!data || size < 2)
		return false;
	// The part both have in common: 47 bytes after the id (Bluetooth: after its tag too)
	const uint8_t *c;
	if(data[0] == 0x02)
		c = data + 1;
	else if(data[0] == 0x31)
		c = data + 2;
	else
		return false;
	if(static_cast<size_t>(c - data) + 47 > size)
		return false;
	const uint8_t valid0 = c[0], valid1 = c[1], valid2 = c[38];
	// The motors, as a DualShock 4 has them (the newer firmware's flag says the same)
	if((valid0 & 0x01) || (valid2 & 0x04))
	{
		out.rumble = true;
		out.rumble_right = c[2];
		out.rumble_left = c[3];
	}
	GcPadFeedback &f = out.feedback;
	f.kind = kGcPadDualSense;
	// Either trigger's effect, each with its own flag (0x04 the right one, 0x08 the left)
	if(valid0 & 0x04)
	{
		out.right_trigger = true;
		f.trigger_right_mode = c[10];
		std::memcpy(f.trigger_right.data(), c + 11, 10);
	}
	if(valid0 & 0x08)
	{
		out.left_trigger = true;
		f.trigger_left_mode = c[21];
		std::memcpy(f.trigger_left.data(), c + 22, 10);
	}
	if(out.left_trigger || out.right_trigger)
		f.set |= kGcFeedbackTriggers;
	if(valid1 & 0x04)
	{
		f.set |= kGcFeedbackLightBar;
		f.light_bar = { c[44], c[45], c[46] };
	}
	if(valid1 & 0x10)
	{
		f.set |= kGcFeedbackPlayerLights;
		// Bit 5 only says to light them at once rather than fade in
		f.player_lights = c[43] & 0x1f;
	}
	return true;
}

void ApplyDualSenseOutput(const DualSenseOutput &o, GcPadFeedback &kept)
{
	const GcPadFeedback &f = o.feedback;
	// A trigger the report did not set keeps its effect
	if(o.right_trigger)
	{
		kept.trigger_right_mode = f.trigger_right_mode;
		kept.trigger_right = f.trigger_right;
	}
	if(o.left_trigger)
	{
		kept.trigger_left_mode = f.trigger_left_mode;
		kept.trigger_left = f.trigger_left;
	}
	if(f.set & kGcFeedbackTriggers)
		kept.set |= kGcFeedbackTriggers;
	if(f.set & kGcFeedbackLightBar)
	{
		kept.light_bar = f.light_bar;
		kept.set |= kGcFeedbackLightBar;
	}
	if(f.set & kGcFeedbackPlayerLights)
	{
		kept.player_lights = f.player_lights;
		kept.set |= kGcFeedbackPlayerLights;
	}
}

uint8_t DualSensePlayerLights(int number)
{
	// As hid-playstation and the PS5 light them: the middle one, the two inside, three, four, all five
	static const uint8_t lights[5] = { 0x04, 0x0a, 0x15, 0x1b, 0x1f };
	return number >= 1 && number <= 5 ? lights[number - 1] : 0;
}

void BuildDualShock4Report(const PadState &p, uint16_t timestamp, uint8_t touch_packet,
	std::array<uint8_t, kDualShock4ReportSize> &out)
{
	out.fill(0);
	out[0] = Axis(p.left_x);
	out[1] = Axis(p.left_y);
	out[2] = Axis(p.right_x);
	out[3] = Axis(p.right_y);
	uint16_t buttons = Hat(p.buttons);
	struct { uint32_t from; uint16_t to; } const map[] = {
		{ kButtonSquare, 1u << 4 }, { kButtonCross, 1u << 5 }, { kButtonCircle, 1u << 6 }, { kButtonTriangle, 1u << 7 },
		{ kButtonL1, 1u << 8 }, { kButtonR1, 1u << 9 }, { kButtonShare, 1u << 12 }, { kButtonOptions, 1u << 13 },
		{ kButtonL3, 1u << 14 }, { kButtonR3, 1u << 15 },
	};
	for(const auto &m : map)
	{
		if(p.buttons & m.from)
			buttons |= m.to;
	}
	if(p.l2 > 0)
		buttons |= 1u << 10;
	if(p.r2 > 0)
		buttons |= 1u << 11;
	out[4] = static_cast<uint8_t>(buttons);
	out[5] = static_cast<uint8_t>(buttons >> 8);
	out[6] = static_cast<uint8_t>(((p.buttons & kButtonPs) ? 0x01 : 0) | ((p.buttons & kButtonTouchpad) ? 0x02 : 0));
	out[7] = p.l2;
	out[8] = p.r2;
	Le16(&out[9], timestamp);
	for(int i = 0; i < 3; i++)
	{
		Le16(&out[12 + 2 * i], PadGyroRaw(p.gyro[i]));
		Le16(&out[18 + 2 * i], PadAccelRaw(p.accel[i]));
	}
	// On a cable, full
	out[29] = 0x1b;
	// One touch report: its counter, then both points (the touchpad is 1920 × 943)
	out[32] = 1;
	out[33] = touch_packet;
	TouchPoint(p.touches[0], 942, &out[34]);
	TouchPoint(p.touches[1], 942, &out[38]);
	// The touch reports before it: none touching
	for(size_t i = 0; i < 2; i++)
	{
		out[43 + 9 * i] = 0x80;
		out[47 + 9 * i] = 0x80;
	}
}

} // namespace coplay
