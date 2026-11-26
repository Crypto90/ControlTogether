// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <coplay/picture.h>

#include <algorithm>

namespace coplay {

AutoPicture::AutoPicture() : AutoPicture(Config()) {}

AutoPicture::AutoPicture(const Config &config) : config(config), retry_wait_ms(config.retry_ms) {}

void AutoPicture::Reset(uint64_t now_ms)
{
	want = cannot_decode ? PictureStep::Smaller : PictureStep::Original;
	reason = cannot_decode ? PictureReason::AutoCannotDecode : PictureReason::AutoSmooth;
	troubles.clear();
	settle_until_ms = now_ms + config.settle_ms;
	smooth_since_ms = now_ms;
	retry_wait_ms = config.retry_ms;
	trying = false;
	try_started_ms = 0;
	window_started_ms = now_ms;
	window_sent = 0;
	window_nacked = 0;
	failed_tries = 0;
	moves = 0;
}

bool AutoPicture::Settling(uint64_t now_ms) const
{
	return now_ms < settle_until_ms;
}

void AutoPicture::OnRestart(uint64_t now_ms)
{
	Trouble(now_ms, PictureReason::AutoBehind);
}

void AutoPicture::OnBehind(uint64_t now_ms)
{
	Trouble(now_ms, PictureReason::AutoBehind);
}

void AutoPicture::OnSent(uint32_t fragments)
{
	window_sent += fragments;
}

void AutoPicture::OnNack(uint32_t fragments)
{
	window_nacked += fragments;
}

void AutoPicture::Trouble(uint64_t now_ms, PictureReason why)
{
	if(Settling(now_ms))
		return;
	if(want == PictureStep::Smaller)
	{
		// There is nothing smaller: the wait for smooth play starts over
		smooth_since_ms = now_ms;
		return;
	}
	troubles.push_back(now_ms);
	while(!troubles.empty() && now_ms - troubles.front() > config.trouble_window_ms)
		troubles.pop_front();
	if(troubles.size() >= config.trouble_count)
		MoveToSmaller(now_ms, why);
}

void AutoPicture::MoveToSmaller(uint64_t now_ms, PictureReason why)
{
	if(trying)
	{
		// The original did not hold: the next try waits longer
		failed_tries++;
		retry_wait_ms = std::min(config.max_retry_ms, retry_wait_ms * 2);
		trying = false;
	}
	want = PictureStep::Smaller;
	reason = why;
	troubles.clear();
	smooth_since_ms = now_ms;
	moves++;
}

void AutoPicture::SetCannotDecode(bool cannot, uint64_t now_ms)
{
	if(cannot == cannot_decode)
		return;
	cannot_decode = cannot;
	if(cannot)
	{
		want = PictureStep::Smaller;
		reason = PictureReason::AutoCannotDecode;
		trying = false;
		troubles.clear();
	}
	else if(want == PictureStep::Smaller)
	{
		// It can after all: the original once it has been smooth for a while, as after trouble
		reason = PictureReason::AutoBehind;
	}
	smooth_since_ms = now_ms;
}

void AutoPicture::OnSwitched(PictureStep step, uint64_t now_ms)
{
	settle_until_ms = now_ms + config.settle_ms;
	window_started_ms = now_ms;
	window_sent = 0;
	window_nacked = 0;
	if(step == PictureStep::Smaller)
		smooth_since_ms = now_ms;
	else if(trying)
		try_started_ms = now_ms; // the try begins when the original is there
}

void AutoPicture::Tick(uint64_t now_ms)
{
	if(!window_started_ms)
		window_started_ms = now_ms;
	if(now_ms - window_started_ms >= config.loss_window_ms)
	{
		const bool lossy = window_sent >= config.loss_min_fragments
			&& static_cast<double>(window_nacked) >= config.loss_share * static_cast<double>(window_sent);
		window_started_ms = now_ms;
		window_sent = 0;
		window_nacked = 0;
		if(lossy)
			Trouble(now_ms, PictureReason::AutoLoss);
	}
	if(want == PictureStep::Smaller && !cannot_decode && now_ms - smooth_since_ms >= retry_wait_ms)
	{
		want = PictureStep::Original;
		reason = PictureReason::AutoTrying;
		trying = true;
		try_started_ms = now_ms;
		troubles.clear();
	}
	if(want == PictureStep::Original && trying && now_ms - try_started_ms >= config.trial_ms)
	{
		// It held: the original stays, and a later fall waits only the first while again
		trying = false;
		reason = PictureReason::AutoSmooth;
		retry_wait_ms = config.retry_ms;
	}
}

uint32_t AutoPicture::RetryInMs(uint64_t now_ms) const
{
	if(want != PictureStep::Smaller || cannot_decode)
		return 0;
	const uint64_t smooth = now_ms - smooth_since_ms;
	return smooth >= retry_wait_ms ? 1 : static_cast<uint32_t>(retry_wait_ms - smooth);
}

} // namespace coplay
