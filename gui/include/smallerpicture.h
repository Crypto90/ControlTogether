// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_SMALLERPICTURE_H
#define PSRPT_SMALLERPICTURE_H

// The smaller picture a host's guests can get (coplay::PictureStep::Smaller, docs/web-guests.md):
// the host's own decoded game picture, never its scenes or the display on top, drawn at 720p by
// the main window (QmlMainWindow::captureSmallerFrame) and encoded once with PcCapture's
// encoders, however many guests get it. It runs only while a guest gets it or is about to
// (coplay::HostCallbacks::on_smaller_wanted).
//
// One for the whole app, like live::Engine: the render thread reaches it without knowing the
// session.

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

class PcCapture;
class PcFrameFeed;

class SmallerPicture
{
	public:
		struct Callbacks
		{
			/** One access unit, H.264 Annex B: parameter sets on their own first, then frames. Encoder thread. */
			std::function<void(const uint8_t *data, size_t size)> on_video;
			/** The encoder stopped for good. Encoder thread. */
			std::function<void(const std::string &why)> on_error;
			std::function<void(const std::string &line)> on_log;
		};

		static SmallerPicture &Get();

		/** Opens the encoder (a hardware one where there is one) and waits for pictures. */
		bool Start(int width, int height, int fps, int kbps, const Callbacks &callbacks, std::string *error);
		void Stop();
		bool Running() const { return running; }
		/** The next picture is a key frame, for a guest that has to start decoding. */
		void RequestKeyframe();
		/** The encoder in use, once started. */
		std::string Encoder() const;

		/** Render thread: whether a picture is due now (paced at the frame rate), and at which size. */
		bool WantsFrame(int64_t now_us, int *width, int *height);
		/** Render thread: one picture, NV12 (BT.709, limited range) at that size. */
		void PushFrame(const uint8_t *y, int y_stride, const uint8_t *uv, int uv_stride, int width, int height);

	private:
		SmallerPicture() = default;
		void Delivered(const uint8_t *data, size_t size);

		mutable std::mutex mutex;
		std::unique_ptr<PcCapture> capture;
		std::shared_ptr<PcFrameFeed> feed;
		Callbacks callbacks;
		std::atomic<bool> running{false};
		std::atomic<int> width{0};
		std::atomic<int> height{0};
		std::atomic<int> fps{60};
		std::atomic<int64_t> next_capture_us{0};
		// What it costs: from a picture handed over to its frame out of the encoder, averaged and logged
		std::atomic<int64_t> pushed_us{0};
		int64_t stats_since_us = 0;
		uint64_t stats_frames = 0;
		uint64_t stats_bytes = 0;
		int64_t stats_delay_us = 0;
		int64_t stats_delay_max_us = 0;
};

#endif // PSRPT_SMALLERPICTURE_H
