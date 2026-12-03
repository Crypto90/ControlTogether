// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Between MediaCodec and the screen (picture.cpp): which decoder (Settings › Picture › Hardware
// decoder, as the desktop's: the graphics chip, or the processor when it fails or is chosen), the
// desktop's renderer (Settings › Picture › Rendering and Your screen: libplacebo, ctrender.h) and
// the picture's own colours (the desktop's Colour settings), drawn with OpenGL ES from a
// SurfaceTexture. While none of them asks for anything (the Fast preset, Direct, the rest on Auto
// and the colours as they are), MediaCodec draws onto the screen's surface itself, as before: no
// copy, HDR as the stream has it, the least delay.

#pragma once

#include <android/native_window.h>
#include <media/NdkMediaCodec.h>

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "ctmobile.h"

namespace picture {

class Gl;

/** One picture's decoder and drawing (a member of jni.cpp's Video, used under its lock). */
class Stage
{
	public:
		~Stage() { Stop(); }

		/** The decoder for this MIME type as chosen; nullptr when there is none. */
		AMediaCodec *NewDecoder(const char *mime);
		/** The device's own refused to start: true once when Auto goes on with the processor's. */
		bool Refused();
		/** The picture about to be decoded: its parameter sets (for its colours) and size, for the renderer. */
		void Stream(int codec, const uint8_t *config, size_t size, int width, int height);
		/** The window the decoder draws into: the screen's, or the stage's while the renderer or the colours are wanted. */
		ANativeWindow *Output(ANativeWindow *screen);
		/** The decoder stopped: the colour stage too. */
		void Stop();
		/** The colours, the decoder or whether the renderer draws were changed, or the device's own failed: start the decoder anew (with a key frame). */
		bool Changed();
		/** A frame went in, and one came out: the device's own that takes frames and gives none for long has failed. */
		void Queued();
		void Shown();
		/** The decoder said it failed. */
		void Error();
		/** The processor decodes now. */
		bool Software() const { return software; }

	private:
		Gl *gl = nullptr;
		int generation = -1;
		ct_video_color colour{};
		bool have_colour = false;
		int width = 0, height = 0;
		bool software = false;
		/** Auto after the device's own failed: the processor's for the rest of this picture. */
		std::atomic<bool> fell_back{false};
		std::atomic<bool> failing{false};
		// Counted from the decoder's output thread too
		std::atomic<int> waiting{0};
		std::atomic<int> errors{0};
		void FallBack(const char *why);
		/** Whether the renderer draws this picture (the settings ask for it; HDR kept where it has no HDR surface). */
		bool Renders() const;
};

} // namespace picture
