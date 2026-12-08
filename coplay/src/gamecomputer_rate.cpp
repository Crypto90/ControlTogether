// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The bit rate between the app and its game computer (gamecomputer.h, from 1.0.0): what the app
// asks for (GcRate, GcRateControl) and what the game computer tells about its encoder (GcStats).

#include <coplay/gamecomputer.h>

#include <algorithm>
#include <cmath>

namespace coplay {

uint32_t ClampGcKbps(uint32_t kbps)
{
	return kbps == 0 ? 0 : std::clamp(kbps, kGcMinKbps, kGcMaxKbps);
}

void WriteGcRate(ByteWriter &w, const GcRate &rate)
{
	w.U32(rate.kbps);
	w.U16(rate.loss_permille);
	w.U16(rate.rtt_ms);
}

bool ReadGcRate(ByteReader &r, GcRate &rate)
{
	rate.kbps = r.U32();
	rate.loss_permille = std::min<uint16_t>(r.U16(), 1000);
	rate.rtt_ms = r.U16();
	// What later versions add is not read
	return r.ok();
}

void WriteGcStats(ByteWriter &w, const GcStats &stats)
{
	w.U32(stats.target_kbps);
	w.U32(stats.sent_kbps);
	w.U16(stats.fps);
	w.U32(stats.encode_us);
	w.U32(stats.frames);
	w.U32(stats.resent);
	w.U8(stats.parity_group);
}

bool ReadGcStats(ByteReader &r, GcStats &stats)
{
	stats.target_kbps = r.U32();
	stats.sent_kbps = r.U32();
	stats.fps = r.U16();
	stats.encode_us = r.U32();
	stats.frames = r.U32();
	stats.resent = r.U32();
	stats.parity_group = r.U8();
	return r.ok();
}

// ------------------------------------------------------------------ GcRateControl

namespace {

/** a < b for differences of the two clocks, which wrap (u32 milliseconds). */
bool Earlier(uint32_t a, uint32_t b)
{
	return static_cast<int32_t>(a - b) < 0;
}

/** Clean this long since it last went wrong: the link may carry more now, it grows quickly again. */
constexpr uint64_t kForgetOveruseMs = 30000;

} // namespace

GcRateControl::GcRateControl() : GcRateControl(Config()) {}

GcRateControl::GcRateControl(const Config &config_in) : config(config_in)
{
	config.max_kbps = std::clamp(config.max_kbps, kGcMinKbps, kGcMaxKbps);
	config.min_kbps = std::clamp(config.min_kbps, kGcMinKbps, config.max_kbps);
	config.interval_ms = std::max<uint32_t>(config.interval_ms, 50);
	const uint32_t start = config.start_kbps ? config.start_kbps : config.max_kbps;
	target_kbps = config.adaptive ? std::clamp(start, config.min_kbps, config.max_kbps) : config.max_kbps;
}

uint32_t GcRateControl::MaxKbps() const
{
	return cap_kbps ? std::min(cap_kbps, config.max_kbps) : config.max_kbps;
}

void GcRateControl::SetMaxKbps(uint32_t kbps)
{
	cap_kbps = kbps ? std::max(kbps, kGcMinKbps) : 0;
	const uint32_t most = MaxKbps();
	// The user's own rate, or the most allowed now; adapting, it grows back by itself
	target_kbps = config.adaptive ? std::min(target_kbps, most) : most;
}

void GcRateControl::SetChosen(bool adaptive, uint32_t min_kbps, uint32_t max_kbps, uint32_t start_kbps)
{
	config.adaptive = adaptive;
	config.max_kbps = std::clamp(max_kbps, kGcMinKbps, kGcMaxKbps);
	config.min_kbps = std::clamp(min_kbps, kGcMinKbps, config.max_kbps);
	const uint32_t most = MaxKbps();
	const uint32_t start = start_kbps ? start_kbps : config.max_kbps;
	target_kbps = adaptive ? std::clamp(start, std::min(config.min_kbps, most), most) : most;
	// A new choice starts as a session does: settling first (the next Tick() holds it), and what went
	// wrong at the old rate says nothing about the new one
	ticked = false;
	last_overuse_kbps = 0;
}

void GcRateControl::OnFrame(uint32_t capture_ms, uint64_t arrival_ms)
{
	// The two clocks have nothing in common but their pace: the difference is the delay plus a
	// constant, and the lowest of the last seconds is the delay without a queue
	const uint32_t diff = static_cast<uint32_t>(arrival_ms) - capture_ms;
	const uint64_t second = arrival_ms / 1000;
	if(lowest.empty() || lowest.back().second != second)
		lowest.push_back({ second, diff });
	else if(Earlier(diff, lowest.back().diff))
		lowest.back().diff = diff;
	const uint64_t keep = std::max<uint64_t>(1, config.delay_window_ms / 1000);
	while(!lowest.empty() && lowest.front().second + keep < second)
		lowest.erase(lowest.begin());
	if(!tick_have || Earlier(diff, tick_lowest))
		tick_lowest = diff;
	tick_have = true;
}

bool GcRateControl::Tick(uint64_t now_ms, const Sample &sample)
{
	if(!ticked)
	{
		ticked = true;
		last_tick_ms = now_ms;
		// The start sends a key frame and fills the decoder: no growing before it settled
		hold_until_ms = now_ms + config.hold_ms;
		return false;
	}
	const uint64_t elapsed = ElapsedMs(now_ms, last_tick_ms);
	if(elapsed < config.interval_ms)
		return false;
	last_tick_ms = now_ms;

	// The delay beyond the lowest lately: the lowest of this tick's frames, which a big frame does not lift
	if(tick_have && !lowest.empty())
	{
		uint32_t base = lowest.front().diff;
		for(const Lowest &l : lowest)
		{
			if(Earlier(l.diff, base))
				base = l.diff;
		}
		const int32_t queue = static_cast<int32_t>(tick_lowest - base);
		queue_delay_ms = queue > 0 ? static_cast<uint32_t>(queue) : 0;
	}
	else
		queue_delay_ms = 0;
	tick_have = false;

	if(!config.adaptive)
		return false;
	const uint32_t before = target_kbps;
	const uint32_t most = MaxKbps();
	const bool lossy = sample.loss_fresh && sample.loss_permille >= config.overuse_loss_permille;
	const bool queued = queue_delay_ms >= config.overuse_delay_ms;
	const bool dropped = sample.frames_dropped > 0;
	if(lossy || queued || dropped)
	{
		if(now_ms >= next_down_ms)
		{
			double factor = config.decrease;
			if(lossy)
				factor = std::min(factor, 1.0 - sample.loss_permille / 2000.0);
			// What got through, where the encoder used most of the rate: the link carries no more
			uint32_t basis = target_kbps;
			if(sample.received_kbps > 0 && sample.received_kbps < target_kbps && sample.received_kbps * 2 >= target_kbps)
				basis = sample.received_kbps;
			const uint32_t down = static_cast<uint32_t>(std::lround(basis * factor));
			last_overuse_kbps = target_kbps;
			target_kbps = std::max(down, config.min_kbps);
			hold_until_ms = now_ms + config.hold_ms;
			next_down_ms = now_ms + config.down_interval_ms;
			decreases++;
		}
	}
	else if(sample.loss_permille < config.clean_loss_permille && queue_delay_ms < config.clean_delay_ms
		&& now_ms >= hold_until_ms && sample.received_kbps > 0)
	{
		if(last_overuse_kbps && now_ms >= hold_until_ms + kForgetOveruseMs)
			last_overuse_kbps = 0;
		// Carefully near where it went wrong last, quickly far below it
		const bool careful = last_overuse_kbps && target_kbps * 10 >= last_overuse_kbps * 9;
		const double share = (careful ? config.slow_increase : config.fast_increase) * (elapsed / 1000.0);
		uint32_t grown = std::max(target_kbps + 50, static_cast<uint32_t>(std::lround(target_kbps * (1.0 + share))));
		// Not past what the encoder sends by more than half: a still picture tells nothing about the link
		grown = std::min(grown, std::max(target_kbps, sample.received_kbps * 3 / 2));
		target_kbps = grown;
	}
	target_kbps = std::clamp(target_kbps, std::min(config.min_kbps, most), most);
	return target_kbps != before;
}

} // namespace coplay
