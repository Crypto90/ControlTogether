// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Going live in the Android app (net.gamernova.controltogether.LiveNative), over the core's
// ctlive.h: the stream's sound encoded as AAC-LC by the system's encoder as the core hands it out
// (for the wide and the upright picture each its own), the game picture decoded once more for the
// stream onto a texture, that texture drawn into the stream's pictures (LiveGame.kt), and what the
// app's H.264 encoders make of them handed to the core, which sends it. Everything the core calls
// back is handled here, without Kotlin: an encoder's thread only asks whether a key frame is wanted.

#include <jni.h>

#include <EGL/egl.h>
#include <android/log.h>
#include <android/native_window_jni.h>
#include <media/NdkMediaCodec.h>
#include <dlfcn.h>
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

std::string Text(JNIEnv *env, jbyteArray a)
{
	if(!a)
		return {};
	std::string out(static_cast<size_t>(env->GetArrayLength(a)), '\0');
	if(!out.empty())
		env->GetByteArrayRegion(a, 0, static_cast<jsize>(out.size()), reinterpret_cast<jbyte *>(&out[0]));
	return out;
}

jbyteArray Bytes(JNIEnv *env, const char *data, size_t size)
{
	jbyteArray a = env->NewByteArray(static_cast<jsize>(size));
	env->SetByteArrayRegion(a, 0, static_cast<jsize>(size), reinterpret_cast<const jbyte *>(data));
	return a;
}

// ------------------------------------------------------------------ the stream's sound: AAC-LC

constexpr const char *kNoAac = "This device's sound encoder (AAC) could not start.";

/** The system's AAC encoder, fed by the core's mix for one shape (48 kHz stereo, 1024 frames at a time). */
class Aac
{
	public:
		explicit Aac(int for_shape) : shape(for_shape) {}

		/** At once, or, for a picture that joins later, with its first sound (Encode). */
		bool Start(int with_kbps, bool now)
		{
			std::lock_guard<std::mutex> lock(mutex);
			StopLocked();
			kbps = with_kbps;
			return !now || StartLocked();
		}

		void Stop()
		{
			std::lock_guard<std::mutex> lock(mutex);
			StopLocked();
			kbps = 0;
		}

		/** One block of the mix: encoded, and whatever came out of the encoder handed to the core. */
		void Encode(const int16_t *pcm, size_t frames, int64_t time_ms)
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(!codec && (kbps <= 0 || !StartLocked()))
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
		bool StartLocked()
		{
			codec = AMediaCodec_createEncoderByType("audio/mp4a-latm");
			if(!codec)
			{
				LIVELOG("live: no AAC encoder");
				Refused();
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
				Refused();
				return false;
			}
			return true;
		}

		/** Not asked again for this stream, and its places say why. */
		void Refused()
		{
			kbps = 0;
			ct_live_no_picture(shape, kNoAac);
		}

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
					ct_live_audio(shape, buf + info.offset, static_cast<size_t>(info.size), info.presentationTimeUs / 1000);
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

		const int shape;
		std::mutex mutex;
		int kbps = 0;
		AMediaCodec *codec = nullptr;
};

// ------------------------------------------------------------------ the game picture, for the stream

/**
 * The game picture decoded once more for the stream, onto the texture its pictures are drawn from
 * (LiveGame.kt), however many they are, as the session's picture comes (ct_live_callbacks
 * video_config / video_frame). Starts at a key frame, and asks the session for one whenever it needs one.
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
			ct_video_color c{};
			shown_transfer = ct_video_color_read(codec_type, data, size, &c) ? c.transfer : 1;
			shown_width = size ? width : 0;
			shown_height = size ? height : 0;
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

		/** The size of the game picture and its transfer curve, for drawing it into the stream (0 x 0 before the first). */
		void Shown(int &w, int &h, int &transfer) const
		{
			w = shown_width;
			h = shown_height;
			transfer = shown_transfer;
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

		/** Every decoded picture onto the texture at once. */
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
		std::atomic<int> shown_width{0}, shown_height{0}, shown_transfer{1};
		bool need_key = true;
		int64_t pts_us = 0;
		std::chrono::steady_clock::time_point last_ask{};
};

Aac aac[CT_LIVE_SHAPES] = { Aac(CT_LIVE_WIDE), Aac(CT_LIVE_UPRIGHT) };
Game game;
std::atomic<bool> keyframe_wanted[CT_LIVE_SHAPES];
std::once_flag callbacks_once;

void InstallCallbacks()
{
	std::call_once(callbacks_once, [] {
		ct_live_callbacks cb{};
		cb.audio = [](void *, int shape, const int16_t *pcm, size_t frames, int64_t time_ms) { aac[shape].Encode(pcm, frames, time_ms); };
		cb.keyframe = [](void *, int shape) { keyframe_wanted[shape] = true; };
		cb.video_config = [](void *, int codec, int w, int h, const uint8_t *data, size_t size) { game.Config(codec, w, h, data, size); };
		cb.video_frame = [](void *, const uint8_t *data, size_t size, int key) { game.Frame(data, size, key != 0); };
		ct_live_set_callbacks(&cb);
	});
}

/** OpenGL ES's functions for the core's drawing, as picture.cpp finds them. */
void *GlProc(const char *name)
{
	static void *lib = [] {
		void *l = dlopen("libGLESv3.so", RTLD_NOW);
		return l ? l : dlopen("libGLESv2.so", RTLD_NOW);
	}();
	void *p = lib ? dlsym(lib, name) : nullptr;
	return p ? p : reinterpret_cast<void *>(eglGetProcAddress(name));
}

/** x, y, w, h, whole, blurred, zoom, fx, fy (LiveGame.kt). */
constexpr jsize kPlaceFloats = 9;

jfloatArray PlaceOut(JNIEnv *env, const ct_live_game &g)
{
	const jfloat v[kPlaceFloats] = { g.x, g.y, g.w, g.h, g.whole ? 1.0f : 0.0f, g.blurred ? 1.0f : 0.0f, g.zoom, g.fx, g.fy };
	jfloatArray a = env->NewFloatArray(kPlaceFloats);
	env->SetFloatArrayRegion(a, 0, kPlaceFloats, v);
	return a;
}

bool Matrix(JNIEnv *env, jfloatArray a, float out[16])
{
	if(!a || env->GetArrayLength(a) < 16)
		return false;
	env->GetFloatArrayRegion(a, 0, 16, out);
	return true;
}

} // namespace

extern "C" {

#define LFN(name) Java_net_gamernova_controltogether_LiveNative_##name

/**
 * Goes live to the places `ids`, each its address (the key at its end) and shape. `pictures`: width, height,
 * frames a second and kbit/s of the wide one, then of the upright one. Null if it started, else why not.
 */
JNIEXPORT jstring JNICALL LFN(start)(JNIEnv *env, jobject, jobjectArray ids, jobjectArray urls, jintArray shapes, jstring ca_file,
	jintArray pictures, jint audio_kbps)
{
	InstallCallbacks();
	const jsize count = std::min(env->GetArrayLength(ids), std::min(env->GetArrayLength(urls), env->GetArrayLength(shapes)));
	jint p[CT_LIVE_SHAPES * 4] = {};
	if(count <= 0 || env->GetArrayLength(pictures) < CT_LIVE_SHAPES * 4)
		return env->NewStringUTF("");
	env->GetIntArrayRegion(pictures, 0, CT_LIVE_SHAPES * 4, p);
	std::vector<jint> shape(static_cast<size_t>(count));
	env->GetIntArrayRegion(shapes, 0, count, shape.data());
	std::vector<std::string> id, url;
	bool used[CT_LIVE_SHAPES] = {};
	for(jsize i = 0; i < count; i++)
	{
		auto a = static_cast<jstring>(env->GetObjectArrayElement(ids, i));
		auto b = static_cast<jstring>(env->GetObjectArrayElement(urls, i));
		id.push_back(Str(env, a));
		url.push_back(Str(env, b));
		env->DeleteLocalRef(a);
		env->DeleteLocalRef(b);
		used[shape[static_cast<size_t>(i)] == CT_LIVE_UPRIGHT ? CT_LIVE_UPRIGHT : CT_LIVE_WIDE] = true;
	}
	bool sound[CT_LIVE_SHAPES] = {};
	for(int i = 0; i < CT_LIVE_SHAPES; i++)
	{
		keyframe_wanted[i] = false;
		sound[i] = aac[i].Start(audio_kbps, used[i]);
	}
	if(!((used[CT_LIVE_WIDE] && sound[CT_LIVE_WIDE]) || (used[CT_LIVE_UPRIGHT] && sound[CT_LIVE_UPRIGHT])))
	{
		for(Aac &a : aac)
			a.Stop();
		return env->NewStringUTF(kNoAac);
	}
	std::vector<ct_live_place> places;
	for(size_t i = 0; i < id.size(); i++)
		places.push_back({ id[i].c_str(), url[i].c_str(), shape[i] });
	ct_live_picture picture[CT_LIVE_SHAPES];
	for(int i = 0; i < CT_LIVE_SHAPES; i++)
		picture[i] = { p[i * 4], p[i * 4 + 1], p[i * 4 + 2], p[i * 4 + 3] };
	const std::string ca = Str(env, ca_file);
	char error[256] = {};
	if(!ct_live_start(picture, audio_kbps, ca.empty() ? nullptr : ca.c_str(), places.data(), places.size(), error, sizeof(error)))
	{
		for(Aac &a : aac)
			a.Stop();
		return env->NewStringUTF(error);
	}
	for(int i = 0; i < CT_LIVE_SHAPES; i++)
	{
		if(used[i] && !sound[i])
			ct_live_no_picture(i, kNoAac);
	}
	return nullptr;
}

/** While live: another place, or this one anew (another key, address or shape, or it had given up). */
JNIEXPORT jboolean JNICALL LFN(setPlace)(JNIEnv *env, jobject, jstring id, jstring url, jint shape)
{
	return ct_live_set_place(Str(env, id).c_str(), Str(env, url).c_str(), shape) ? JNI_TRUE : JNI_FALSE;
}

/** While live: this place ends, the others go on. */
JNIEXPORT void JNICALL LFN(removePlace)(JNIEnv *env, jobject, jstring id) { ct_live_remove_place(Str(env, id).c_str()); }

JNIEXPORT jboolean JNICALL LFN(uses)(JNIEnv *, jobject, jint shape) { return ct_live_uses(shape) ? JNI_TRUE : JNI_FALSE; }

/** This device cannot make this picture: its places say `why`, the others go on. */
JNIEXPORT void JNICALL LFN(noPicture)(JNIEnv *env, jobject, jint shape, jstring why) { ct_live_no_picture(shape, Str(env, why).c_str()); }

JNIEXPORT void JNICALL LFN(stop)(JNIEnv *, jobject)
{
	ct_live_stop();
	for(Aac &a : aac)
		a.Stop();
}

/** The stream's sound encoders go once the stream has ended by itself (it gave up). */
JNIEXPORT void JNICALL LFN(stopSound)(JNIEnv *, jobject)
{
	for(Aac &a : aac)
		a.Stop();
}

JNIEXPORT jint JNICALL LFN(state)(JNIEnv *, jobject) { return ct_live_state(); }
JNIEXPORT jboolean JNICALL LFN(running)(JNIEnv *, jobject) { return ct_live_running() ? JNI_TRUE : JNI_FALSE; }
JNIEXPORT jlong JNICALL LFN(clockMs)(JNIEnv *, jobject) { return static_cast<jlong>(ct_live_clock_ms()); }

JNIEXPORT jbyteArray JNICALL LFN(stats)(JNIEnv *env, jobject)
{
	// Longer with every place; a little more room for what changes between the two calls
	std::vector<char> buf(ct_live_stats_json(nullptr, 0) + 512);
	const size_t n = ct_live_stats_json(buf.data(), buf.size());
	return Bytes(env, buf.data(), std::min(n, buf.size() - 1));
}

/** One picture of this shape's H.264 encoder (a MediaCodec output buffer, direct), or its codec config. */
JNIEXPORT void JNICALL LFN(video)(JNIEnv *env, jobject, jint shape, jobject buffer, jint offset, jint size, jlong time_ms, jboolean key)
{
	auto *data = static_cast<uint8_t *>(env->GetDirectBufferAddress(buffer));
	const jlong capacity = env->GetDirectBufferCapacity(buffer);
	if(!data || offset < 0 || size <= 0 || offset + size > capacity)
		return;
	ct_live_video(shape, data + offset, static_cast<size_t>(size), static_cast<int64_t>(time_ms), key ? 1 : 0);
}

JNIEXPORT void JNICALL LFN(setEncoder)(JNIEnv *env, jobject, jstring name) { ct_live_set_encoder(Str(env, name).c_str()); }

/** Whether the core asked for a key frame of this shape since the last time (its encoder's thread asks often). */
JNIEXPORT jboolean JNICALL LFN(takeKeyframe)(JNIEnv *, jobject, jint shape)
{
	return shape >= 0 && shape < CT_LIVE_SHAPES && keyframe_wanted[shape].exchange(false) ? JNI_TRUE : JNI_FALSE;
}

/** The surface the game picture is decoded onto (LiveGame.kt's texture), or none. */
JNIEXPORT void JNICALL LFN(gameSurface)(JNIEnv *env, jobject, jobject surface)
{
	InstallCallbacks();
	game.SetWindow(surface ? ANativeWindow_fromSurface(env, surface) : nullptr);
}

// ---- the game drawn into the stream's pictures (on LiveGame.kt's thread, its context current)

JNIEXPORT jlong JNICALL LFN(glNew)(JNIEnv *, jobject) { return reinterpret_cast<jlong>(ct_live_gl_new(GlProc)); }
JNIEXPORT void JNICALL LFN(glFree)(JNIEnv *, jobject, jlong gl) { ct_live_gl_free(reinterpret_cast<ct_live_gl *>(gl)); }

/** The game into the framebuffer bound now, at its `place`; false before a picture of it came. */
JNIEXPORT jboolean JNICALL LFN(glDraw)(JNIEnv *env, jobject, jlong gl, jint texture, jfloatArray matrix, jfloatArray place, jint width, jint height)
{
	float m[16];
	jfloat p[kPlaceFloats];
	int w = 0, h = 0, transfer = 1;
	game.Shown(w, h, transfer);
	if(!gl || w <= 0 || h <= 0 || !Matrix(env, matrix, m) || !place || env->GetArrayLength(place) < kPlaceFloats)
		return JNI_FALSE;
	env->GetFloatArrayRegion(place, 0, kPlaceFloats, p);
	const ct_live_game g = { p[0], p[1], p[2], p[3], p[4] != 0.0f, p[5] != 0.0f, p[6], p[7], p[8] };
	return ct_live_gl_draw(reinterpret_cast<ct_live_gl *>(gl), static_cast<unsigned>(texture), m, w, h, transfer, &g, width, height) ? JNI_TRUE : JNI_FALSE;
}

/** All of the game as RGBA, the top row first; null before a picture of it came. */
JNIEXPORT jbyteArray JNICALL LFN(glStill)(JNIEnv *env, jobject, jlong gl, jint texture, jfloatArray matrix, jint width, jint height)
{
	float m[16];
	int w = 0, h = 0, transfer = 1;
	game.Shown(w, h, transfer);
	if(!gl || w <= 0 || h <= 0 || width <= 0 || height <= 0 || !Matrix(env, matrix, m))
		return nullptr;
	std::vector<uint8_t> rgba(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
	if(!ct_live_gl_still(reinterpret_cast<ct_live_gl *>(gl), static_cast<unsigned>(texture), m, w, h, transfer, rgba.data(), width, height))
		return nullptr;
	return Bytes(env, reinterpret_cast<const char *>(rgba.data()), rgba.size());
}

/** Where the game goes in the wide picture, and in an upright one whose page has not said yet. */
JNIEXPORT jfloatArray JNICALL LFN(gamePlace)(JNIEnv *env, jobject, jint shape)
{
	ct_live_game g{};
	if(shape == CT_LIVE_UPRIGHT)
		ct_live_game_behind(&g);
	else
		ct_live_game_wide(&g);
	return PlaceOut(env, g);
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

/** What a browser source's page says of its sound, one message of web/js/live/pagesound.js (ctlive.h ct_live_page). */
JNIEXPORT jint JNICALL LFN(page)(JNIEnv *env, jobject, jstring source, jstring message, jfloat gain, jint shapes, jboolean here)
{
	const std::string text = Str(env, message);
	return ct_live_page(Str(env, source).c_str(), text.data(), text.size(), gain, static_cast<unsigned>(shapes), here ? 1 : 0);
}

/** The voice that reads the chat (ctlive.h ct_live_voice). */
JNIEXPORT void JNICALL LFN(voice)(JNIEnv *env, jobject, jshortArray pcm, jint frames, jint channels, jint rate, jfloat gain, jint shapes, jboolean here)
{
	if(!pcm || frames <= 0 || channels <= 0 || static_cast<jlong>(frames) * channels > env->GetArrayLength(pcm))
		return;
	jshort *p = env->GetShortArrayElements(pcm, nullptr);
	if(!p)
		return;
	ct_live_voice(reinterpret_cast<const int16_t *>(p), static_cast<size_t>(frames), channels, rate, gain, static_cast<unsigned>(shapes), here ? 1 : 0);
	env->ReleaseShortArrayElements(pcm, p, JNI_ABORT);
}

/** What they play on this device now: `frames` of 48 kHz stereo, always all of them. False once none has played for a few seconds. */
JNIEXPORT jboolean JNICALL LFN(pagesHere)(JNIEnv *env, jobject, jshortArray pcm, jint frames)
{
	if(!pcm || frames <= 0 || env->GetArrayLength(pcm) / 2 < frames)
		return JNI_FALSE;
	std::vector<int16_t> out(static_cast<size_t>(frames) * 2);
	const int plays = ct_live_pages_here(out.data(), static_cast<size_t>(frames));
	env->SetShortArrayRegion(pcm, 0, frames * 2, reinterpret_cast<const jshort *>(out.data()));
	return plays ? JNI_TRUE : JNI_FALSE;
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

/** One of the stream's chats is read here, for the viewer queue's "!join" (ct_host_queue_chat, ct_session_queue_chat). */
JNIEXPORT void JNICALL LFN(sessionQueueChat)(JNIEnv *env, jobject, jlong h, jstring login, jboolean reads)
{
	if(ct_session *s = ctjni::SessionOf(h))
		ct_session_queue_chat(s, Str(env, login).c_str(), reads ? 1 : 0);
}

JNIEXPORT void JNICALL LFN(hostQueueChat)(JNIEnv *env, jobject, jlong h, jstring login, jboolean reads)
{
	if(ct_host *host = ctjni::HostOfHandle(h))
		ct_host_queue_chat(host, Str(env, login).c_str(), reads ? 1 : 0);
}

/** A viewer's "!join CODE" as the page says it (JSON in UTF-8: names keep their emoji). */
JNIEXPORT void JNICALL LFN(sessionQueueJoin)(JNIEnv *env, jobject, jlong h, jbyteArray json)
{
	if(ct_session *s = ctjni::SessionOf(h))
		ct_session_queue_join(s, Text(env, json).c_str());
}

JNIEXPORT void JNICALL LFN(hostQueueJoin)(JNIEnv *env, jobject, jlong h, jbyteArray json)
{
	if(ct_host *host = ctjni::HostOfHandle(h))
		ct_host_queue_join(host, Text(env, json).c_str());
}

} // extern "C"
