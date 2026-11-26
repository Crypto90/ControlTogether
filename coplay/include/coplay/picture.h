// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_PICTURE_H
#define COPLAY_PICTURE_H

#include <cstdint>
#include <deque>

#include "protocol.h"

namespace coplay {

/**
 * Auto's choice of picture for one guest (PictureChoice::Auto), on the host: the original while
 * the guest's connection carries it, the smaller picture once it does not, and the original
 * again after a while of smooth play.
 *
 * Trouble is a picture that had to start over for the guest (it asked for a key frame, or its
 * browser fell so far behind that the host held the picture back), or a stretch in which it had
 * to ask for much of the picture again. Once is a hiccup; again within trouble_window_ms moves the
 * guest to the smaller picture. It tries the original again after retry_ms without trouble; when
 * that fails within trial_ms, the next try waits twice as long (up to max_retry_ms). A try that
 * holds for trial_ms starts the waiting over at retry_ms.
 *
 * Nothing here knows the time by itself: every call takes the host's clock, so that the tests can
 * play minutes in an instant.
 */
class AutoPicture
{
	public:
		struct Config
		{
			/** Trouble this often within trouble_window_ms moves the guest to the smaller picture. */
			uint32_t trouble_count = 2;
			uint32_t trouble_window_ms = 20000;
			/** Fragments asked for again, as a share of those sent within loss_window_ms, that count as trouble. */
			double loss_share = 0.08;
			uint32_t loss_window_ms = 4000;
			/** Fewer fragments than this in a window say nothing about loss. */
			uint32_t loss_min_fragments = 400;
			/** Smooth play on the smaller picture before the original is tried again, at first. */
			uint32_t retry_ms = 60000;
			uint32_t max_retry_ms = 16 * 60000;
			/** Trouble this soon after a try means it failed; a try that lasts this long worked. */
			uint32_t trial_ms = 45000;
			/** After a start or a switch, trouble is not counted this long: a new start costs a key frame anyway. */
			uint32_t settle_ms = 3000;
		};

		AutoPicture();
		explicit AutoPicture(const Config &config);

		/** Starts over on the original: a guest that joins, or comes back to Auto. */
		void Reset(uint64_t now_ms);
		/** The guest's picture had to start over: it asked for a key frame. */
		void OnRestart(uint64_t now_ms);
		/** The guest's browser fell behind: the host holds its picture back until the pile is gone. */
		void OnBehind(uint64_t now_ms);
		/** Fragments of the picture that went out to the guest. */
		void OnSent(uint32_t fragments);
		/** Fragments the guest asked for again. */
		void OnNack(uint32_t fragments);
		/** The guest cannot decode the original at all: the smaller picture, for good. */
		void SetCannotDecode(bool cannot, uint64_t now_ms);
		/** The guest gets this picture from now on (its key frame went out): settling starts here. */
		void OnSwitched(PictureStep step, uint64_t now_ms);
		/** Call regularly: ends loss windows, tries the original again. */
		void Tick(uint64_t now_ms);

		/** The picture Auto wants for the guest now. */
		PictureStep Want() const { return want; }
		PictureReason Reason() const { return reason; }
		/** On the smaller picture: how long until the original is tried again; 0 if no try is planned. */
		uint32_t RetryInMs(uint64_t now_ms) const;
		/** How long the next try waits for smooth play (grows after each failed try). */
		uint32_t RetryWaitMs() const { return retry_wait_ms; }
		/** Tries of the original that failed, and moves to the smaller picture, since Reset(). */
		uint32_t FailedTries() const { return failed_tries; }
		uint32_t Moves() const { return moves; }

	private:
		void Trouble(uint64_t now_ms, PictureReason why);
		void MoveToSmaller(uint64_t now_ms, PictureReason why);
		bool Settling(uint64_t now_ms) const;

		Config config;
		PictureStep want = PictureStep::Original;
		PictureReason reason = PictureReason::AutoSmooth;
		bool cannot_decode = false;
		std::deque<uint64_t> troubles;
		uint64_t settle_until_ms = 0;
		/** On the smaller picture: since when it has been smooth. */
		uint64_t smooth_since_ms = 0;
		uint32_t retry_wait_ms = 0;
		/** On the original after a try: since when, while the try is not yet decided. */
		bool trying = false;
		uint64_t try_started_ms = 0;
		// The loss window
		uint64_t window_started_ms = 0;
		uint32_t window_sent = 0;
		uint32_t window_nacked = 0;
		uint32_t failed_tries = 0;
		uint32_t moves = 0;
};

} // namespace coplay

#endif // COPLAY_PICTURE_H
