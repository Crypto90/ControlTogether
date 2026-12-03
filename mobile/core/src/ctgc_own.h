// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Inside the core's game computer part (ctgc.cpp): what one's own game computer keeps for the rest
// of its controls (ctown.h), in the section of its own at the end of ctgc.cpp: waking it first, its
// microphone, what its status said last.

#ifndef CTGC_OWN_H
#define CTGC_OWN_H

#include "ctmobile.h"

#include <coplay/gamecomputer.h>

#include <opus.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

struct GcOwn
{
	// Waking it first (ct_gc_set_wake): its adapters; ct_gc_cancel() stops the waiting
	std::vector<std::string> wake;
	std::atomic<bool> cancelled{false};
	/** The client that connects now, made and cancelled under it (ct_gc_cancel from another thread). */
	std::mutex connect_mutex;
	// Its microphone (ct_gc_set_mic): mono, 48 kHz, 20 ms frames of Opus
	std::mutex mic_mutex;
	bool mic_open = false, mic_muted = false;
	OpusEncoder *mic_encoder = nullptr;
	std::vector<int16_t> mic_buf;
	double mic_phase = 0;
	// What its statuses said last (told to the app when it changes)
	int switching = -1;
	int mode = -1;
	uint32_t features = 0;
	int pads = -1;
	std::string pads_problem;
	/** At most this bit rate while friends are there (0: its own). */
	uint32_t guest_limit = 0;

	GcOwn() = default;
	GcOwn(const GcOwn &) = delete;
	GcOwn &operator=(const GcOwn &) = delete;
	~GcOwn()
	{
		if(mic_encoder)
			opus_encoder_destroy(mic_encoder);
	}
};

/** ct_gc_connect()'s handshake: a new client, woken first where it sleeps (ct_gc_set_wake); false and why. */
bool GcOwnConnect(ct_gc *gc, std::string &why, const std::function<void(uint8_t)> &on_waiting);
/** Before the client starts: Steam's games and starting them, its modes and features, to the app. */
void GcOwnCallbacks(ct_gc *gc, coplay::GameComputerClientCallbacks &callbacks);
/** ct_gc_cancel(): the handshake gives up, also while it is woken. */
void GcOwnCancel(ct_gc *gc);

#endif
