// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What the console gives the controller in hand, for a guest as for one's own console: the
// DualSense's light bar, player lights, adaptive triggers and the console's strength settings as
// the console callback's events, and its haptics as samples (ctmobile.h, ct_callbacks.haptics).

#include "ctinternal.h"

#include <cstring>

namespace ctinternal {

std::string TriggersJson(uint8_t type_left, uint8_t type_right, const uint8_t left[10], const uint8_t right[10])
{
	std::string j = "{\"event\":\"triggers\",\"typeLeft\":" + std::to_string(type_left);
	j += ",\"typeRight\":" + std::to_string(type_right) + ",\"left\":[";
	for(int i = 0; i < 10; i++)
		j += (i ? "," : "") + std::to_string(left[i]);
	j += "],\"right\":[";
	for(int i = 0; i < 10; i++)
		j += (i ? "," : "") + std::to_string(right[i]);
	return j + "]}";
}

std::string IntensityJson(bool haptics, int value)
{
	return std::string("{\"event\":\"intensity\",\"kind\":\"") + (haptics ? "haptics" : "triggers") + "\",\"value\":"
		+ std::to_string(value) + "}";
}

std::vector<std::string> FeedbackEvents(const coplay::Feedback &f, coplay::Feedback &applied)
{
	std::vector<std::string> out;
	// The strengths first, so that the effects after them come at the console's strength
	if(f.haptic_intensity_seq != applied.haptic_intensity_seq && f.haptic_intensity <= 3)
		out.push_back(IntensityJson(true, f.haptic_intensity));
	if(f.trigger_intensity_seq != applied.trigger_intensity_seq && f.trigger_intensity <= 3)
		out.push_back(IntensityJson(false, f.trigger_intensity));
	if(f.led_seq != applied.led_seq)
		out.push_back("{\"event\":\"led\",\"rgb\":[" + std::to_string(f.led[0]) + "," + std::to_string(f.led[1]) + ","
			+ std::to_string(f.led[2]) + "]}");
	if(f.player_index_seq != applied.player_index_seq)
		out.push_back("{\"event\":\"player\",\"index\":" + std::to_string(f.player_index) + "}");
	if(f.trigger_seq != applied.trigger_seq)
		out.push_back(TriggersJson(f.trigger_type_left, f.trigger_type_right, f.trigger_left.data(), f.trigger_right.data()));
	applied = f;
	return out;
}

void HapticsOut(const ct_callbacks &cb, const uint8_t *data, size_t size)
{
	if(!cb.haptics || !data)
		return;
	// 16-bit little-endian stereo at 3 kHz, 10 ms (120 bytes) a frame from a PS5; copied, as the
	// packet's bytes need not be aligned for 16-bit samples
	const size_t frames = size / 4;
	if(!frames || frames > 480)
		return;
	int16_t pcm[960];
	for(size_t i = 0; i < frames * 2; i++)
		pcm[i] = static_cast<int16_t>(static_cast<uint16_t>(data[2 * i]) | (static_cast<uint16_t>(data[2 * i + 1]) << 8));
	cb.haptics(cb.user, pcm, frames, kHapticsRate);
}

} // namespace ctinternal
