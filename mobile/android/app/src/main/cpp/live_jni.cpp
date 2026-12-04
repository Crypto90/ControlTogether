// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Going live in the Android app (net.gamernova.controltogether.LiveNative), over the core's
// ctlive.h: the stream's sound encoded as AAC-LC by the system's encoder as the core hands it out,
// the game picture decoded a second time onto the surface of the stream's own screen (a private
// virtual display, LivePicture.kt), and the pictures the app's H.264 encoder makes handed to the
// core, which sends them. Everything the core calls back is handled here, without Kotlin: the
// encoder's thread only asks whether a key frame is wanted.

#include <jni.h>

#include <android/log.h>
#include <android/native_window_jni.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "ctlive.h"
#include "ctmobile.h"

#define LIVELOG(...) __android_log_print(ANDROID_LOG_INFO, "ControlTogether", __VA_ARGS__)

namespace ctjni {
JNIEnv *ThreadEnv();
ct_session *SessionOf(jlong h);
ct_host *HostOfHandle(jlong h);
}

namespace {

std::string Str(JNIEnv *env, jstring s)
{
	if(!s)
		return {};
	const char *c = env->GetStringUTFChars(s, nullptr);
	std::string out = c ? c : "";
	if(c)
		env->ReleaseStringUTFChars(s, c);
	return out;
}

jbyteArray Bytes(JNIEnv *env, const char *data, size_t size)
{
	jbyteArray a = env->NewByteArray(static_cast<jsize>(size));
	env->SetByteArrayRegion(a, 0, static_cast<jsize>(size), reinterpret_cast<const jbyte *>(data));
	return a;
}

// ------------------------------------------------------------------ the stream's sound: AAC-LC

/** The system's AAC encoder, fed by the core's mix (48 kHz stereo, 1024 frames at a time). */
class Aac
{
	public:
		bool Start(int kbps)
		{
			std::lock_guard<std::mutex> lock(mutex);
			StopLocked();
			codec = AMediaCodec_createEncoderByType("audio/mp4a-latm");
			if(!codec)
			{
				LIVELOG("live: no AAC encoder");
				return false;
			}
			AMediaFormat *f = AMediaFormat_new();
			AMediaFormat_setString(f, AMEDIAFORMAT_KEY_MIME, "audio/mp4a-latm");
			AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_SAMPLE_RATE, 48000);
			AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_CHANNEL_COUNT, 2);
			AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_BIT_RATE, kbps * 1000);
			AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_AAC_PROFILE, 2); // AAC-LC
			AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_MAX_INPUT_SIZE, 1024 * 2 * 2 * 4);
			media_status_t st = AMediaCodec_configure(codec, f, nullptr, nullptr, AMEDIACODEC_CONFIGURE_FLAG_ENCODE);
			AMediaFormat_delete(f);
			if(st == AMEDIA_OK)
				st = AMediaCodec_start(codec);
			if(st != AMEDIA_OK)
			{
				LIVELOG("live: the AAC encoder refused (%d)", st);
				AMediaCodec_delete(codec);
				codec = nullptr;
				return false;
			}
			return true;
		}

		void Stop()
		{
			std::lock_guard<std::mutex> lock(mutex);
			StopLocked();
		}

		/** One block of the mix: encoded, and whatever came out of the encoder handed to the core. */
		void Encode(const int16_t *pcm, size_t frames, int64_t time_ms)
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(!codec)
				return;
			const ssize_t in = AMediaCodec_dequeueInputBuffer(codec, 20000);
			if(in >= 0)
			{
				size_t capacity = 0;
				uint8_t *buf = AMediaCodec_getInputBuffer(codec, static_cast<size_t>(in), &capacity);
				const size_t bytes = std::min(capacity, frames * 2 * sizeof(int16_t));
				if(buf)
					std::memcpy(buf, pcm, bytes);
				AMediaCodec_queueInputBuffer(codec, static_cast<size_t>(in), 0, buf ? bytes : 0, time_ms * 1000, 0);
			}
			Drain();
		}

	private:
		void Drain()
		{
			for(;;)
			{
				AMediaCodecBufferInfo info;
				const ssize_t out = AMediaCodec_dequeueOutputBuffer(codec, &info, 0);
				if(out < 0)
				{
					if(out == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED || out == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED)
						continue;
					return;
				}
				size_t capacity = 0;
				uint8_t *buf = AMediaCodec_getOutputBuffer(codec, static_cast<size_t>(out), &capacity);
				// The codec's own config (AudioSpecificConfig) is the core's to make: only the frames go on
				if(buf && info.size > 0 && !(info.flags & 2 /* BUFFER_FLAG_CODEC_CONFIG */))
					ct_live_audio(buf + info.offset, static_cast<size_t>(info.size), info.presentationTimeUs / 1000);
				AMediaCodec_releaseOutputBuffer(codec, static_cast<size_t>(out), false);
			}
		}

		void StopLocked()
		{
			if(!codec)
				return;
			AMediaCodec_stop(codec);
			AMediaCodec_delete(codec);
			codec = nullptr;
		}

		std::mutex mutex;
		AMediaCodec *codec = nullptr;
};

// ------------------------------------------------------------------ the game picture, for the stream

/**
 * The game picture decoded a second time, onto the SurfaceView of the stream's own screen, as the
 * session's picture comes (ct_live_callbacks video_config / video_frame). Starts at a key frame, and
 * asks the session for one whenever it needs one.
 */
class Game
{
	public:
		~Game() { SetWindow(nullptr); }

		void SetWindow(ANativeWindow *w)
		{
			std::lock_guard<std::mutex> lock(mutex);
			StopLocked();
			if(window)
				ANativeWindow_release(window);
			window = w;
			need_key = true;
			if(window)
				ct_live_want_game_keyframe();
		}

		void Config(int codec_type_in, int w, int h, const uint8_t *data, size_t size)
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(codec_type_in != codec_type || w != width || h != height)
				StopLocked();
			codec_type = codec_type_in;
			width = w > 0 ? w : 1920;
			height = h > 0 ? h : 1080;
			config.assign(data, data + size);
			need_key = true;
		}

		void Frame(const uint8_t *data, size_t size, bool key)
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(!window)
				return;
			if(!codec)
			{
				if(!key || config.empty() || !StartLocked())
				{
					if(!key)
						AskKey();
					return;
				}
			}
			if(need_key && !key)
			{
				AskKey();
				return;
			}
			need_key = false;
			const ssize_t index = AMediaCodec_dequeueInputBuffer(codec, 10000);
			if(index < 0)
			{
				need_key = true; // a frame left out: the next ones cannot be used without a key frame
				AskKey();
				return;
			}
			size_t capacity = 0;
			uint8_t *buf = AMediaCodec_getInputBuffer(codec, static_cast<size_t>(index), &capacity);
			size_t n = 0;
			if(buf && key && config.size() + size <= capacity)
			{
				std::memcpy(buf, config.data(), config.size()); // parameter sets in band: every decoder takes them
				n = config.size();
			}
			if(buf)
			{
				const size_t take = std::min(size, capacity - n);
				std::memcpy(buf + n, data, take);
				n += take;
			}
			pts_us += 16667;
			AMediaCodec_queueInputBuffer(codec, static_cast<size_t>(index), 0, n, pts_us, 0);
		}

		/** The size of the game picture, for laying it out in the stream (0 x 0 before the first). */
		void Size(int &w, int &h)
		{
			std::lock_guard<std::mutex> lock(mutex);
			w = config.empty() ? 0 : width;
			h = config.empty() ? 0 : height;
		}

	private:
		/** At most one ask a second: the session's host sends a key frame soon either way. */
		void AskKey()
		{
			const auto now = std::chrono::steady_clock::now();
			if(now - last_ask < std::chrono::seconds(1))
				return;
			last_ask = now;
			ct_live_want_game_keyframe();
		}

		bool StartLocked()
		{
			const char *mime = codec_type == CT_CODEC_H264 ? "video/avc" : "video/hevc";
			for(int tuned = 1; tuned >= 0; tuned--)
			{
				codec = AMediaCodec_createDecoderByType(mime);
				if(!codec)
				{
					LIVELOG("live: no decoder for %s", mime);
					return false;
				}
				AMediaFormat *format = AMediaFormat_new();
				AMediaFormat_setString(format, AMEDIAFORMAT_KEY_MIME, mime);
				AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_WIDTH, width);
				AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_HEIGHT, height);
				if(tuned)
				{
					AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_MAX_INPUT_SIZE, width * height);
					AMediaFormat_setInt32(format, "low-latency", 1);
				}
				media_status_t st = AMediaCodec_configure(codec, format, window, nullptr, 0);
				AMediaFormat_delete(format);
				if(st == AMEDIA_OK)
					st = AMediaCodec_start(codec);
				if(st == AMEDIA_OK)
				{
					LIVELOG("live: the game picture's second decoder started (%s %dx%d)", mime, width, height);
					running = true;
					out = std::thread([this] { Drain(); });
					return true;
				}
				AMediaCodec_delete(codec);
				codec = nullptr;
			}
			LIVELOG("live: the device has no second decoder for the game picture");
			return false;
		}

		void StopLocked()
		{
			if(!codec)
				return;
			running = false;
			if(out.joinable())
				out.join();
			AMediaCodec_stop(codec);
			AMediaCodec_delete(codec);
			codec = nullptr;
		}

		/** Every decoded picture onto the stream's screen at once. */
		void Drain()
		{
			while(running)
			{
				AMediaCodecBufferInfo info;
				const ssize_t index = AMediaCodec_dequeueOutputBuffer(codec, &info, 8000);
				if(index >= 0)
					AMediaCodec_releaseOutputBuffer(codec, static_cast<size_t>(index), true);
			}
		}

		std::mutex mutex;
		ANativeWindow *window = nullptr;
		AMediaCodec *codec = nullptr;
		std::thread out;
		std::atomic<bool> running{false};
		int codec_type = -1;
		int width = 0, height = 0;
		std::vector<uint8_t> config;
		bool need_key = true;
		int64_t pts_us = 0;
		std::chrono::steady_clock::time_point last_ask{};
};

Aac aac;
Game game;
std::atomic<bool> keyframe_wanted{false};
std::once_flag callbacks_once;

void InstallCallbacks()
{
	std::call_once(callbacks_once, [] {
		ct_live_callbacks cb{};
		cb.audio = [](void *, const int16_t *pcm, size_t frames, int64_t time_ms) { aac.Encode(pcm, frames, time_ms); };
		cb.keyframe = [](void *) { keyframe_wanted = true; };
		cb.video_config = [](void *, int codec, int w, int h, const uint8_t *data, size_t size) { game.Config(codec, w, h, data, size); };
		cb.video_frame = [](void *, const uint8_t *data, size_t size, int key) { game.Frame(data, size, key != 0); };
		ct_live_set_callbacks(&cb);
	});
}

} // namespace

extern "C" {

#define LFN(name) Java_net_gamernova_controltogether_LiveNative_##name

/** Goes live: null if it started, else why not. */
JNIEXPORT jstring JNICALL LFN(start)(JNIEnv *env, jobject, jstring url, jstring ca_file, jint width, jint height, jint fps,
	jint video_kbps, jint audio_kbps)
{
	InstallCallbacks();
	keyframe_wanted = false;
	if(!aac.Start(audio_kbps))
		return env->NewStringUTF("This device's sound encoder (AAC) could not start.");
	char error[256] = {};
	const std::string address = Str(env, url);
	const std::string ca = Str(env, ca_file);
	if(!ct_live_start(address.c_str(), ca.empty() ? nullptr : ca.c_str(), width, height, fps, video_kbps, audio_kbps, error, sizeof(error)))
	{
		aac.Stop();
		return env->NewStringUTF(error[0] ? error : "The last stream is still ending. Try again in a moment.");
	}
	return nullptr;
}

JNIEXPORT void JNICALL LFN(stop)(JNIEnv *, jobject)
{
	ct_live_stop();
	aac.Stop();
}

/** The stream's sound encoder goes once the stream has ended by itself (it gave up). */
JNIEXPORT void JNICALL LFN(stopSound)(JNIEnv *, jobject) { aac.Stop(); }

JNIEXPORT jint JNICALL LFN(state)(JNIEnv *, jobject) { return ct_live_state(); }
JNIEXPORT jboolean JNICALL LFN(running)(JNIEnv *, jobject) { return ct_live_running() ? JNI_TRUE : JNI_FALSE; }
JNIEXPORT jlong JNICALL LFN(clockMs)(JNIEnv *, jobject) { return static_cast<jlong>(ct_live_clock_ms()); }

JNIEXPORT jbyteArray JNICALL LFN(stats)(JNIEnv *env, jobject)
{
	char buf[2048] = {};
	const size_t n = ct_live_stats_json(buf, sizeof(buf));
	return Bytes(env, buf, std::min(n, sizeof(buf) - 1));
}

/** One picture of the app's H.264 encoder (a MediaCodec output buffer, direct), or its codec config. */
JNIEXPORT void JNICALL LFN(video)(JNIEnv *env, jobject, jobject buffer, jint offset, jint size, jlong time_ms, jboolean key)
{
	auto *data = static_cast<uint8_t *>(env->GetDirectBufferAddress(buffer));
	const jlong capacity = env->GetDirectBufferCapacity(buffer);
	if(!data || offset < 0 || size <= 0 || offset + size > capacity)
		return;
	ct_live_video(data + offset, static_cast<size_t>(size), static_cast<int64_t>(time_ms), key ? 1 : 0);
}

JNIEXPORT void JNICALL LFN(setEncoder)(JNIEnv *env, jobject, jstring name) { ct_live_set_encoder(Str(env, name).c_str()); }

/** Whether the core asked for a key frame since the last time (the encoder's thread asks often). */
JNIEXPORT jboolean JNICALL LFN(takeKeyframe)(JNIEnv *, jobject) { return keyframe_wanted.exchange(false) ? JNI_TRUE : JNI_FALSE; }

/** The surface the game picture is decoded onto (the stream's screen), or none. */
JNIEXPORT void JNICALL LFN(gameSurface)(JNIEnv *env, jobject, jobject surface)
{
	InstallCallbacks();
	game.SetWindow(surface ? ANativeWindow_fromSurface(env, surface) : nullptr);
}

/** The game picture's size: [width, height], 0 x 0 before it came. */
JNIEXPORT jintArray JNICALL LFN(gameSize)(JNIEnv *env, jobject)
{
	int wh[2] = {0, 0};
	game.Size(wh[0], wh[1]);
	jintArray a = env->NewIntArray(2);
	env->SetIntArrayRegion(a, 0, 2, wh);
	return a;
}

JNIEXPORT void JNICALL LFN(wantGameKeyframe)(JNIEnv *, jobject) { ct_live_want_game_keyframe(); }

JNIEXPORT void JNICALL LFN(pcm)(JNIEnv *env, jobject, jint part, jint slot, jshortArray pcm, jint frames, jint channels, jint rate)
{
	if(!pcm || frames <= 0 || channels <= 0)
		return;
	const jsize n = env->GetArrayLength(pcm);
	if(static_cast<jlong>(frames) * channels > n)
		return;
	jshort *p = env->GetShortArrayElements(pcm, nullptr);
	if(!p)
		return;
	ct_live_pcm(part, slot, reinterpret_cast<const int16_t *>(p), static_cast<size_t>(frames), channels, rate);
	env->ReleaseShortArrayElements(pcm, p, JNI_ABORT);
}

JNIEXPORT jint JNICALL LFN(musicQueued)(JNIEnv *, jobject) { return static_cast<jint>(ct_live_music_queued()); }
JNIEXPORT void JNICALL LFN(levels)(JNIEnv *, jobject, jint game_level, jint voices, jint mic) { ct_live_set_levels(game_level, voices, mic); }
JNIEXPORT void JNICALL LFN(parts)(JNIEnv *, jobject, jboolean voices, jboolean mic) { ct_live_set_parts(voices ? 1 : 0, mic ? 1 : 0); }
JNIEXPORT void JNICALL LFN(leftOut)(JNIEnv *, jobject, jlong slots) { ct_live_set_left_out(static_cast<uint64_t>(slots)); }
JNIEXPORT void JNICALL LFN(roomMusic)(JNIEnv *, jobject, jboolean allowed) { ct_live_set_room_music(allowed ? 1 : 0); }

/** The QR code of `text` as SVG (the desktop's drawing), or "". */
JNIEXPORT jstring JNICALL LFN(qr)(JNIEnv *env, jobject, jstring text)
{
	std::vector<char> out(64 * 1024);
	const size_t n = ct_qr_svg(Str(env, text).c_str(), out.data(), out.size());
	return env->NewStringUTF(n > 0 ? out.data() : "");
}

// What the others see: live now, left out of their streams; the Twitch login for the public room list
JNIEXPORT void JNICALL LFN(sessionLive)(JNIEnv *, jobject, jlong h, jboolean live, jboolean leave_out)
{
	if(ct_session *s = ctjni::SessionOf(h))
		ct_session_set_live(s, live ? 1 : 0, leave_out ? 1 : 0);
}

JNIEXPORT void JNICALL LFN(hostLive)(JNIEnv *, jobject, jlong h, jboolean live, jboolean leave_out)
{
	if(ct_host *host = ctjni::HostOfHandle(h))
		ct_host_set_live(host, live ? 1 : 0, leave_out ? 1 : 0);
}

JNIEXPORT void JNICALL LFN(sessionTwitch)(JNIEnv *env, jobject, jlong h, jstring login)
{
	if(ct_session *s = ctjni::SessionOf(h))
		ct_session_set_twitch(s, Str(env, login).c_str());
}

JNIEXPORT void JNICALL LFN(hostTwitch)(JNIEnv *env, jobject, jlong h, jstring login)
{
	if(ct_host *host = ctjni::HostOfHandle(h))
		ct_host_set_twitch(host, Str(env, login).c_str());
}

} // extern "C"
