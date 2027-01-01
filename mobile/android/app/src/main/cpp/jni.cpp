// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The Android app's native side (net.gamernova.controltogether.Native): a session of the shared
// core (ctmobile.h), its events passed on to a Kotlin listener, and the picture decoded by the
// system's MediaCodec onto the SurfaceView's surface, with no copy through Java.

#include <jni.h>

#include <android/log.h>
#include <android/native_window_jni.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>
#include <pthread.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "ctmobile.h"
#include "hdr.h"
#include "picture.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "ControlTogether", __VA_ARGS__)

namespace {

JavaVM *vm = nullptr;
pthread_key_t detach_key;

/** The JNIEnv of this thread; a library thread is attached once and detached when it ends. */
JNIEnv *Env()
{
	JNIEnv *env = nullptr;
	if(vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) == JNI_OK)
		return env;
	if(vm->AttachCurrentThread(&env, nullptr) != JNI_OK)
		return nullptr;
	pthread_setspecific(detach_key, env);
	return env;
}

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

/** Java's modified UTF-8 refuses 4-byte sequences (emoji): passed as bytes, made a String in Kotlin. */
jbyteArray Bytes(JNIEnv *env, const char *text)
{
	const jsize n = static_cast<jsize>(std::strlen(text));
	jbyteArray a = env->NewByteArray(n);
	env->SetByteArrayRegion(a, 0, n, reinterpret_cast<const jbyte *>(text));
	return a;
}

/** The picture: MediaCodec onto a surface, started at a key frame, again after the surface changes. */
class Video
{
	public:
		~Video() { SetWindow(nullptr); }

		/** The surface to draw on, or none (the app went to the background). True if a key frame is needed now. */
		bool SetWindow(ANativeWindow *w)
		{
			std::lock_guard<std::mutex> lock(mutex);
			StopLocked();
			if(window)
				ANativeWindow_release(window);
			window = w;
			need_key = true;
			return window != nullptr && !config.empty();
		}

		void Config(int codec, int w, int h, const uint8_t *data, size_t size)
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(codec != codec_type || w != width || h != height)
				StopLocked();
			codec_type = codec;
			width = w > 0 ? w : 1920;
			height = h > 0 ? h : 1080;
			config.assign(data, data + size);
			need_key = true;
		}

		void Frame(const uint8_t *data, size_t size, bool key)
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(codec && stage.Changed()) // the colours or the decoder changed (picture.h): anew from a key frame
			{
				StopLocked();
				need_key = true;
				wants_key = true;
			}
			if(!codec)
			{
				if(!key || !window || config.empty() || !StartLocked())
					return;
			}
			if(need_key && !key)
			{
				dropped++;
				return;
			}
			need_key = false;
			const ssize_t index = AMediaCodec_dequeueInputBuffer(codec, 30000);
			if(index < 0)
			{
				need_key = true; // a frame dropped: the next ones cannot be used without it
				wants_key = true;
				dropped++;
				return;
			}
			size_t capacity = 0;
			uint8_t *buf = AMediaCodec_getInputBuffer(codec, static_cast<size_t>(index), &capacity);
			size_t n = 0;
			if(key && config.size() + size <= capacity)
			{
				std::memcpy(buf, config.data(), config.size()); // parameter sets in band: every decoder takes them
				n = config.size();
			}
			const size_t take = std::min(size, capacity - n);
			std::memcpy(buf + n, data, take);
			n += take;
			pts_us += 16667;
			queued_at[(pts_us / 16667) % kQueued] = { pts_us, NowUs() };
			AMediaCodec_queueInputBuffer(codec, static_cast<size_t>(index), 0, n, pts_us, 0);
			stage.Queued();
			frames++;
		}

		/** Whether the decoder lost a frame since it was last asked: the host should send a key frame. */
		bool TakeWantsKey()
		{
			std::lock_guard<std::mutex> lock(mutex);
			const bool w = wants_key;
			wants_key = false;
			return w;
		}

		uint64_t Frames() const { return frames; }

		/** For the statistics: frames shown and dropped since the start, a frame's time in the decoder now (ms, -1 unknown). */
		void Numbers(uint64_t &shown_out, uint64_t &dropped_out, double &decode_ms) const
		{
			shown_out = shown;
			dropped_out = dropped;
			decode_ms = decode_us < 0 ? -1.0 : decode_us / 1000.0;
		}

	private:
		bool StartLocked()
		{
			const char *mime = codec_type == CT_CODEC_H264 ? "video/avc" : "video/hevc";
			codec = stage.NewDecoder(mime);
			if(!codec)
			{
				LOG("no decoder for %s", mime);
				return false;
			}
			// First with the hints for showing each frame at once (Android 11's and vendors' own keys);
			// a decoder that refuses them gets the plain format
			media_status_t st = AMEDIA_ERROR_UNKNOWN;
			stage.Stream(codec_type, config.data(), config.size(), width, height); // its colours and size, for the renderer
			for(int tuned = 1; tuned >= 0; tuned--)
			{
				if(!codec)
					codec = stage.NewDecoder(mime);
				if(!codec)
					break;
				AMediaFormat *format = AMediaFormat_new();
				AMediaFormat_setString(format, AMEDIAFORMAT_KEY_MIME, mime);
				AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_WIDTH, width);
				AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_HEIGHT, height);
				const bool hdr = HdrFormat(format, codec_type, config); // an HDR picture said to be one
				if(tuned)
				{
					AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_MAX_INPUT_SIZE, width * height);
					AMediaFormat_setInt32(format, "low-latency", 1);
					AMediaFormat_setInt32(format, "priority", 0);
					AMediaFormat_setInt32(format, "vendor.qti-ext-dec-low-latency.enable", 1);
					AMediaFormat_setInt32(format, "vendor.qti-ext-dec-picture-order.enable", 1);
					AMediaFormat_setInt32(format, "vendor.rtc-ext-dec-low-latency.enable", 1);
				}
				st = AMediaCodec_configure(codec, format, stage.Output(window), nullptr, 0);
				AMediaFormat_delete(format);
				if(st == AMEDIA_OK)
					st = AMediaCodec_start(codec);
				if(st == AMEDIA_OK)
				{
					LOG("decoder started: %s %dx%d%s%s", mime, width, height, tuned ? " (low latency)" : "", hdr ? " HDR" : "");
					break;
				}
				LOG("decoder refused the %s format (%d)", tuned ? "low-latency" : "plain", st);
				AMediaCodec_delete(codec); // a codec that failed to configure is used up
				codec = nullptr;
			}
			if(!codec)
				return stage.Refused() && StartLocked(); // Auto: the processor's decoder then
			running = true;
			out = std::thread([this] { Drain(); });
			return true;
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
			stage.Stop();
		}

		/** Shows every decoded frame at once. */
		void Drain()
		{
			while(running)
			{
				AMediaCodecBufferInfo info;
				const ssize_t index = AMediaCodec_dequeueOutputBuffer(codec, &info, 8000);
				if(index >= 0)
				{
					// How long it was in the decoder (an average that follows the last second or so)
					const Queued q = queued_at[(info.presentationTimeUs / 16667) % kQueued];
					if(q.pts == info.presentationTimeUs && q.at)
					{
						const double us = static_cast<double>(NowUs() - q.at);
						const double before = decode_us;
						decode_us = before < 0 ? us : before * 0.95 + us * 0.05;
					}
					AMediaCodec_releaseOutputBuffer(codec, static_cast<size_t>(index), true);
					shown++;
					stage.Shown();
				}
				else if(index < AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED)
					stage.Error();
			}
		}

		std::mutex mutex;
		ANativeWindow *window = nullptr;
		AMediaCodec *codec = nullptr;
		picture::Stage stage; // the decoder chosen, the colours (picture.h)
		std::thread out;
		std::atomic<bool> running{false};
		int codec_type = -1;
		int width = 0, height = 0;
		std::vector<uint8_t> config;
		bool need_key = true;
		bool wants_key = false;
		int64_t pts_us = 0;
		std::atomic<uint64_t> frames{0};
		std::atomic<uint64_t> shown{0}, dropped{0};
		std::atomic<double> decode_us{-1.0};
		struct Queued
		{
			int64_t pts = 0;
			int64_t at = 0;
		};
		static constexpr int64_t kQueued = 64;
		Queued queued_at[kQueued] = {};

		static int64_t NowUs()
		{
			return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
		}
};

struct Session;
void RequestKey(Session *s);

/** One session, with the listener in Kotlin (SessionListener). */
struct Session
{
	jobject listener = nullptr; // global
	jmethodID on_waiting, on_looking, on_state, on_chat, on_audio, on_rumble, on_ended, http_post, on_blob, on_marks, on_cam, on_music, on_inputs, on_console;
	jmethodID on_emote = nullptr;
	jshortArray pcm = nullptr; // global, reused
	ct_session *session = nullptr;
	/** One's own console instead of a friend's session (ct_console_*): the same picture and sound. */
	ct_console *console = nullptr;
	/** Or one's own game computer (ct_gc_*), and the kind of controller in hand for it. */
	ct_gc *gc = nullptr;
	int gc_kind = 0;
	Video video;
	std::atomic<bool> closing{false};

	static Session *Of(void *user) { return static_cast<Session *>(user); }
};

void RequestKey(Session *s)
{
	if(s->gc)
		ct_gc_request_keyframe(s->gc);
	else if(s->console)
		ct_console_request_keyframe(s->console);
	else if(s->session)
		ct_session_request_keyframe(s->session);
}

int HttpPost(void *user, void *answer, const char *url, const char *body, uint32_t timeout_ms)
{
	Session *s = Session::Of(user);
	JNIEnv *env = Env();
	if(!env || s->closing)
		return 0;
	jstring u = env->NewStringUTF(url);
	jstring b = env->NewStringUTF(body);
	auto reply = static_cast<jbyteArray>(env->CallObjectMethod(s->listener, s->http_post, u, b, static_cast<jint>(timeout_ms)));
	env->DeleteLocalRef(u);
	env->DeleteLocalRef(b);
	if(env->ExceptionCheck())
	{
		env->ExceptionClear();
		return 0;
	}
	if(!reply)
		return 0;
	// "status\nbody"
	const jsize n = env->GetArrayLength(reply);
	std::string text(static_cast<size_t>(n), '\0');
	env->GetByteArrayRegion(reply, 0, n, reinterpret_cast<jbyte *>(&text[0]));
	env->DeleteLocalRef(reply);
	const size_t nl = text.find('\n');
	const int status = std::atoi(text.substr(0, nl).c_str());
	const std::string content = nl == std::string::npos ? std::string() : text.substr(nl + 1);
	ct_http_answer(answer, status, content.data(), content.size());
	return 1;
}

void CallBytes(Session *s, jmethodID m, const char *json)
{
	if(s->closing)
		return;
	JNIEnv *env = Env();
	if(!env)
		return;
	jbyteArray a = Bytes(env, json);
	env->CallVoidMethod(s->listener, m, a);
	env->DeleteLocalRef(a);
	if(env->ExceptionCheck())
		env->ExceptionClear();
}

void OnWaiting(void *user)
{
	Session *s = Session::Of(user);
	JNIEnv *env = Env();
	if(env && !s->closing)
		env->CallVoidMethod(s->listener, s->on_waiting);
}

void OnLooking(void *user)
{
	Session *s = Session::Of(user);
	JNIEnv *env = Env();
	if(env && !s->closing)
		env->CallVoidMethod(s->listener, s->on_looking);
}

void OnState(void *user, const char *json) { CallBytes(Session::Of(user), Session::Of(user)->on_state, json); }
void OnMarks(void *user, const char *json) { CallBytes(Session::Of(user), Session::Of(user)->on_marks, json); }
void OnMusic(void *user, const char *json) { CallBytes(Session::Of(user), Session::Of(user)->on_music, json); }
void OnInputs(void *user, const char *json) { CallBytes(Session::Of(user), Session::Of(user)->on_inputs, json); }
void OnConsole(void *user, const char *json) { CallBytes(Session::Of(user), Session::Of(user)->on_console, json); }

void OnCam(void *user, int slot, const uint8_t *jpeg, size_t size)
{
	Session *s = Session::Of(user);
	JNIEnv *env = Env();
	if(!env || s->closing)
		return;
	jbyteArray a = env->NewByteArray(static_cast<jsize>(size));
	env->SetByteArrayRegion(a, 0, static_cast<jsize>(size), reinterpret_cast<const jbyte *>(jpeg));
	env->CallVoidMethod(s->listener, s->on_cam, slot, a);
	env->DeleteLocalRef(a);
	if(env->ExceptionCheck())
		env->ExceptionClear();
}

void OnBlob(void *user, const char *hash, const uint8_t *data, size_t size)
{
	Session *s = Session::Of(user);
	JNIEnv *env = Env();
	if(!env || s->closing)
		return;
	jstring h = env->NewStringUTF(hash);
	jbyteArray a = env->NewByteArray(static_cast<jsize>(size));
	env->SetByteArrayRegion(a, 0, static_cast<jsize>(size), reinterpret_cast<const jbyte *>(data));
	env->CallVoidMethod(s->listener, s->on_blob, h, a);
	env->DeleteLocalRef(h);
	env->DeleteLocalRef(a);
	if(env->ExceptionCheck())
		env->ExceptionClear();
}
void OnChat(void *user, const char *json) { CallBytes(Session::Of(user), Session::Of(user)->on_chat, json); }
void OnEmote(void *user, const char *json) { CallBytes(Session::Of(user), Session::Of(user)->on_emote, json); }

void OnVideoConfig(void *user, int codec, int width, int height, const uint8_t *data, size_t size)
{
	Session::Of(user)->video.Config(codec, width, height, data, size);
}

void OnVideoFrame(void *user, const uint8_t *data, size_t size, int key, uint32_t)
{
	Session *s = Session::Of(user);
	s->video.Frame(data, size, key != 0);
	if(s->video.TakeWantsKey())
		RequestKey(s);
}

void OnAudio(void *user, int stream, const int16_t *pcm, size_t frames, int channels, int rate)
{
	Session *s = Session::Of(user);
	JNIEnv *env = Env();
	if(!env || s->closing)
		return;
	const jsize n = static_cast<jsize>(frames * channels);
	if(n > env->GetArrayLength(s->pcm))
		return;
	env->SetShortArrayRegion(s->pcm, 0, n, pcm);
	env->CallVoidMethod(s->listener, s->on_audio, stream, s->pcm, n, channels, rate);
	if(env->ExceptionCheck())
		env->ExceptionClear();
}

void OnRumble(void *user, int left, int right)
{
	Session *s = Session::Of(user);
	JNIEnv *env = Env();
	if(env && !s->closing)
		env->CallVoidMethod(s->listener, s->on_rumble, left, right);
}

void OnEnded(void *user, int reason)
{
	Session *s = Session::Of(user);
	JNIEnv *env = Env();
	if(env && !s->closing)
		env->CallVoidMethod(s->listener, s->on_ended, reason);
}

// The DualSense's haptics (ct_callbacks.haptics) to Kotlin's DualSense.haptics, a static method
// found while a Java thread loads the library: a library thread's FindClass sees only the system's
jclass dualsense_class = nullptr; // global
jmethodID dualsense_haptics = nullptr;

void HapticsBind(JNIEnv *env)
{
	jclass c = env->FindClass("net/gamernova/controltogether/DualSense");
	jmethodID m = c ? env->GetStaticMethodID(c, "haptics", "([SII)V") : nullptr;
	if(env->ExceptionCheck())
	{
		env->ExceptionClear();
		m = nullptr;
	}
	if(c && m)
	{
		dualsense_class = static_cast<jclass>(env->NewGlobalRef(c));
		dualsense_haptics = m;
	}
	if(c)
		env->DeleteLocalRef(c);
}

void OnHaptics(void *user, const int16_t *pcm, size_t frames, int rate)
{
	Session *s = Session::Of(user);
	if(!dualsense_class || s->closing || !pcm || frames == 0 || frames > 960)
		return;
	JNIEnv *env = Env();
	if(!env)
		return;
	const jsize n = static_cast<jsize>(frames * 2);
	jshortArray a = env->NewShortArray(n);
	if(!a)
	{
		env->ExceptionClear();
		return;
	}
	env->SetShortArrayRegion(a, 0, n, pcm);
	env->CallStaticVoidMethod(dualsense_class, dualsense_haptics, a, static_cast<jint>(frames), static_cast<jint>(rate));
	env->DeleteLocalRef(a);
	if(env->ExceptionCheck())
		env->ExceptionClear();
}

Session *From(jlong h) { return reinterpret_cast<Session *>(h); }

/** A session's listener and callbacks, a friend's session's or one's own console's. */
Session *NewSession(JNIEnv *env, jobject listener)
{
	auto *s = new Session;
	s->listener = env->NewGlobalRef(listener);
	jclass c = env->GetObjectClass(listener);
	s->on_waiting = env->GetMethodID(c, "onWaiting", "()V");
	s->on_looking = env->GetMethodID(c, "onLooking", "()V");
	s->on_state = env->GetMethodID(c, "onState", "([B)V");
	s->on_chat = env->GetMethodID(c, "onChat", "([B)V");
	s->on_audio = env->GetMethodID(c, "onAudio", "(I[SIII)V");
	s->on_rumble = env->GetMethodID(c, "onRumble", "(II)V");
	s->on_ended = env->GetMethodID(c, "onEnded", "(I)V");
	s->http_post = env->GetMethodID(c, "httpPost", "(Ljava/lang/String;Ljava/lang/String;I)[B");
	s->on_blob = env->GetMethodID(c, "onBlob", "(Ljava/lang/String;[B)V");
	s->on_marks = env->GetMethodID(c, "onMarks", "([B)V");
	s->on_cam = env->GetMethodID(c, "onCam", "(I[B)V");
	s->on_music = env->GetMethodID(c, "onMusic", "([B)V");
	s->on_inputs = env->GetMethodID(c, "onInputs", "([B)V");
	s->on_console = env->GetMethodID(c, "onConsole", "([B)V");
	s->on_emote = env->GetMethodID(c, "onEmote", "([B)V");
	s->pcm = static_cast<jshortArray>(env->NewGlobalRef(env->NewShortArray(5760 * 2)));
	return s;
}

ct_callbacks CallbacksOf(Session *s)
{
	ct_callbacks cb{};
	cb.user = s;
	cb.http_post = HttpPost;
	cb.waiting = OnWaiting;
	cb.looking = OnLooking;
	cb.state = OnState;
	cb.video_config = OnVideoConfig;
	cb.video_frame = OnVideoFrame;
	cb.audio = OnAudio;
	cb.chat = OnChat;
	cb.emote = OnEmote;
	cb.rumble = OnRumble;
	cb.ended = OnEnded;
	cb.blob = OnBlob;
	cb.marks = OnMarks;
	cb.cam = OnCam;
	cb.music = OnMusic;
	cb.inputs = OnInputs;
	cb.console = OnConsole;
	cb.haptics = OnHaptics;
	return cb;
}

void DropSession(JNIEnv *env, Session *s)
{
	env->DeleteGlobalRef(s->pcm);
	env->DeleteGlobalRef(s->listener);
	delete s;
}

} // namespace

extern "C" {

JNIEXPORT jint JNI_OnLoad(JavaVM *v, void *)
{
	vm = v;
	pthread_key_create(&detach_key, [](void *) { vm->DetachCurrentThread(); });
	JNIEnv *env = nullptr;
	if(v->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) == JNI_OK)
		HapticsBind(env);
	return JNI_VERSION_1_6;
}

#define FN(name) Java_net_gamernova_controltogether_Native_##name

JNIEXPORT jstring JNICALL FN(version)(JNIEnv *env, jobject)
{
	return env->NewStringUTF(ct_version());
}

/** "host name\nconsole" when the text is an invite, else null. */
JNIEXPORT jbyteArray JNICALL FN(readInvite)(JNIEnv *env, jobject, jstring text)
{
	char name[128] = "", console[32] = "";
	if(!ct_invite_read(Str(env, text).c_str(), name, sizeof(name), console, sizeof(console)))
		return nullptr;
	const std::string out = std::string(name) + "\n" + console;
	return Bytes(env, out.c_str());
}

/** A session, or 0 with the reason in error[0]. */
JNIEXPORT jlong JNICALL FN(create)(JNIEnv *env, jobject, jstring invite, jstring name, jlong player_id, jint controller,
	jobject listener, jobjectArray error)
{
	Session *s = NewSession(env, listener);
	ct_callbacks cb = CallbacksOf(s);
	char why[256] = "";
	s->session = ct_session_new(Str(env, invite).c_str(), Str(env, name).c_str(), static_cast<uint64_t>(player_id),
		controller, &cb, why, sizeof(why));
	if(!s->session)
	{
		if(error && env->GetArrayLength(error) > 0)
			env->SetObjectArrayElement(error, 0, env->NewStringUTF(why));
		DropSession(env, s);
		return 0;
	}
	return reinterpret_cast<jlong>(s);
}

// ---- one's own PS5 or PS4

/** A session with one's own console, or 0 with the reason in error[0]. */
JNIEXPORT jlong JNICALL FN(consoleCreate)(JNIEnv *env, jobject, jstring host, jboolean ps5, jstring registration, jint height,
	jint fps, jint codec, jobject listener, jobjectArray error)
{
	Session *s = NewSession(env, listener);
	ct_callbacks cb = CallbacksOf(s);
	char why[256] = "";
	s->console = ct_console_new(Str(env, host).c_str(), ps5 ? 1 : 0, Str(env, registration).c_str(), height, fps, codec, &cb, why, sizeof(why));
	if(!s->console)
	{
		if(error && env->GetArrayLength(error) > 0)
			env->SetObjectArrayElement(error, 0, env->NewStringUTF(why));
		DropSession(env, s);
		return 0;
	}
	return reinterpret_cast<jlong>(s);
}

JNIEXPORT jboolean JNICALL FN(consoleStart)(JNIEnv *, jobject, jlong h) { return ct_console_start(From(h)->console) ? JNI_TRUE : JNI_FALSE; }
JNIEXPORT void JNICALL FN(consoleLoginPin)(JNIEnv *env, jobject, jlong h, jstring pin) { ct_console_login_pin(From(h)->console, Str(env, pin).c_str()); }
JNIEXPORT void JNICALL FN(consoleSleep)(JNIEnv *, jobject, jlong h) { ct_console_sleep(From(h)->console); }

/** Registering: {"key",...} as JSON, or "!" and why. Blocking: off the main thread. */
JNIEXPORT jstring JNICALL FN(consoleRegister)(JNIEnv *env, jobject, jstring host, jboolean ps5, jint target, jstring account, jstring pin)
{
	char out[1024] = "", why[256] = "";
	if(!ct_console_register(Str(env, host).c_str(), ps5 ? 1 : 0, target, Str(env, account).c_str(), Str(env, pin).c_str(),
			out, sizeof(out), why, sizeof(why)))
		return env->NewStringUTF((std::string("!") + why).c_str());
	return env->NewStringUTF(out);
}

JNIEXPORT jboolean JNICALL FN(consoleWake)(JNIEnv *env, jobject, jstring host, jboolean ps5, jstring key)
{
	return ct_console_wake(Str(env, host).c_str(), ps5 ? 1 : 0, Str(env, key).c_str()) ? JNI_TRUE : JNI_FALSE;
}

// ---- one's own PS5 or PS4 away from home, through PSN (PsnAway.kt)

JNIEXPORT void JNICALL FN(psnCaFile)(JNIEnv *env, jobject, jstring path) { ct_psn_ca_file(Str(env, path).c_str()); }

JNIEXPORT jstring JNICALL FN(psnClientDuid)(JNIEnv *env, jobject)
{
	char duid[64] = "";
	ct_psn_client_duid(duid, sizeof(duid));
	return env->NewStringUTF(duid);
}

/** The account's PS5s as JSON, or "!" and why. Blocking: off the main thread. */
JNIEXPORT jbyteArray JNICALL FN(psnConsoles)(JNIEnv *env, jobject, jstring token)
{
	std::vector<char> out(16384);
	char why[256] = "";
	if(!ct_psn_consoles(Str(env, token).c_str(), out.data(), out.size(), why, sizeof(why)))
		return Bytes(env, (std::string("!") + why).c_str());
	return Bytes(env, out.data()); // the consoles' names may have any letters
}

/** A session with one's own console through PSN, or 0 with the reason in error[0]. */
JNIEXPORT jlong JNICALL FN(consolePsnCreate)(JNIEnv *env, jobject, jstring token, jstring account, jstring duid, jboolean ps5,
	jint height, jint fps, jint codec, jobject listener, jobjectArray error)
{
	Session *s = NewSession(env, listener);
	ct_callbacks cb = CallbacksOf(s);
	char why[256] = "";
	s->console = ct_console_new_psn(Str(env, token).c_str(), Str(env, account).c_str(), Str(env, duid).c_str(), ps5 ? 1 : 0,
		height, fps, codec, &cb, why, sizeof(why));
	if(!s->console)
	{
		if(error && env->GetArrayLength(error) > 0)
			env->SetObjectArrayElement(error, 0, env->NewStringUTF(why));
		DropSession(env, s);
		return 0;
	}
	return reinterpret_cast<jlong>(s);
}

/** Starts a console's session: null, or why not. Through PSN it opens the way first: blocking, consoleCancel gives up. */
JNIEXPORT jstring JNICALL FN(consoleConnect)(JNIEnv *env, jobject, jlong h)
{
	char why[256] = "";
	if(ct_console_connect(From(h)->console, why, sizeof(why)))
		return nullptr;
	return env->NewStringUTF(why[0] ? why : "The session could not start.");
}

JNIEXPORT void JNICALL FN(consoleCancel)(JNIEnv *, jobject, jlong h) { ct_console_cancel(From(h)->console); }

// ---- one's own game computer

JNIEXPORT jstring JNICALL FN(gcFind)(JNIEnv *env, jobject, jstring addresses, jint timeout_ms)
{
	std::vector<char> out(16384);
	ct_gc_find(Str(env, addresses).c_str(), static_cast<uint32_t>(timeout_ms), out.data(), out.size());
	return env->NewStringUTF(out.data());
}

JNIEXPORT jstring JNICALL FN(gcNewAppId)(JNIEnv *env, jobject)
{
	char id[64] = "";
	ct_gc_new_app_id(id, sizeof(id));
	return env->NewStringUTF(id);
}

/** "" when it shows a PIN, else why not. Blocking. */
JNIEXPORT jstring JNICALL FN(gcAskPin)(JNIEnv *env, jobject, jstring address, jstring app_id, jstring app_name)
{
	char why[512] = "";
	ct_gc_ask_pin(Str(env, address).c_str(), Str(env, app_id).c_str(), Str(env, app_name).c_str(), why, sizeof(why));
	return env->NewStringUTF(why);
}

/** Pairing: {"key",...} as JSON, or "!" and why. Blocking. */
JNIEXPORT jstring JNICALL FN(gcPair)(JNIEnv *env, jobject, jstring address, jstring app_id, jstring app_name, jstring host_id, jstring pin)
{
	char out[1024] = "", why[512] = "";
	if(!ct_gc_pair(Str(env, address).c_str(), Str(env, app_id).c_str(), Str(env, app_name).c_str(), Str(env, host_id).c_str(),
			Str(env, pin).c_str(), out, sizeof(out), why, sizeof(why)))
		return env->NewStringUTF((std::string("!") + why).c_str());
	return env->NewStringUTF(out);
}

/** A session with one's own game computer, or 0 with the reason in error[0]. */
JNIEXPORT jlong JNICALL FN(gcCreate)(JNIEnv *env, jobject, jstring address, jstring app_id, jstring app_name, jstring pairing,
	jint height, jint fps, jobject listener, jobjectArray error)
{
	Session *s = NewSession(env, listener);
	ct_callbacks cb = CallbacksOf(s);
	char why[256] = "";
	s->gc = ct_gc_new(Str(env, address).c_str(), Str(env, app_id).c_str(), Str(env, app_name).c_str(), Str(env, pairing).c_str(),
		height, fps, &cb, why, sizeof(why));
	if(!s->gc)
	{
		if(error && env->GetArrayLength(error) > 0)
			env->SetObjectArrayElement(error, 0, env->NewStringUTF(why));
		DropSession(env, s);
		return 0;
	}
	return reinterpret_cast<jlong>(s);
}

/** Until the picture starts: null, or why it did not. Blocking. */
JNIEXPORT jstring JNICALL FN(gcConnect)(JNIEnv *env, jobject, jlong h)
{
	char why[256] = "";
	if(ct_gc_connect(From(h)->gc, why, sizeof(why)))
		return nullptr;
	return env->NewStringUTF(why[0] ? why : "The game computer did not let us in.");
}

JNIEXPORT void JNICALL FN(gcCancel)(JNIEnv *, jobject, jlong h) { ct_gc_cancel(From(h)->gc); }
JNIEXPORT jboolean JNICALL FN(gcPower)(JNIEnv *, jobject, jlong h, jint action) { return ct_gc_power(From(h)->gc, action) ? JNI_TRUE : JNI_FALSE; }
JNIEXPORT void JNICALL FN(gcSwitchMode)(JNIEnv *, jobject, jlong h, jint mode) { ct_gc_switch_mode(From(h)->gc, mode); }

// ---- keyboard and mouse

std::vector<uint8_t> Vec(JNIEnv *env, jbyteArray data);

JNIEXPORT jlong JNICALL FN(keypadNew)(JNIEnv *, jobject) { return reinterpret_cast<jlong>(ct_keypad_new()); }
JNIEXPORT void JNICALL FN(keypadFree)(JNIEnv *, jobject, jlong k) { ct_keypad_free(reinterpret_cast<ct_keypad *>(k)); }
JNIEXPORT jint JNICALL FN(keypadPress)(JNIEnv *, jobject, jlong k, jint input, jboolean down)
{
	return ct_keypad_press(reinterpret_cast<ct_keypad *>(k), static_cast<uint32_t>(input), down ? 1 : 0);
}
JNIEXPORT void JNICALL FN(keypadWheel)(JNIEnv *, jobject, jlong k, jint notches, jlong now)
{
	ct_keypad_wheel(reinterpret_cast<ct_keypad *>(k), notches, static_cast<uint64_t>(now));
}
JNIEXPORT void JNICALL FN(keypadMove)(JNIEnv *, jobject, jlong k, jfloat dx, jfloat dy, jlong now)
{
	ct_keypad_move(reinterpret_cast<ct_keypad *>(k), dx, dy, static_cast<uint64_t>(now));
}
JNIEXPORT void JNICALL FN(keypadAim)(JNIEnv *, jobject, jlong k, jboolean on) { ct_keypad_aim(reinterpret_cast<ct_keypad *>(k), on ? 1 : 0); }
JNIEXPORT void JNICALL FN(keypadReleaseAll)(JNIEnv *, jobject, jlong k) { ct_keypad_release_all(reinterpret_cast<ct_keypad *>(k)); }

/** The controller now: [buttons, l2, r2, lx, ly, rx, ry, busy]. */
JNIEXPORT jintArray JNICALL FN(keypadState)(JNIEnv *env, jobject, jlong k, jlong now)
{
	ct_pad p{};
	const int busy = ct_keypad_state(reinterpret_cast<ct_keypad *>(k), static_cast<uint64_t>(now), &p);
	const jint v[8] = { static_cast<jint>(p.buttons), p.l2, p.r2, p.left_x, p.left_y, p.right_x, p.right_y, busy };
	jintArray a = env->NewIntArray(8);
	env->SetIntArrayRegion(a, 0, 8, v);
	return a;
}

/** Mouse and keyboard to the host's computer, or the pointer over its picture (remote desktop). */
JNIEXPORT void JNICALL FN(keyMouse)(JNIEnv *env, jobject, jlong h, jint buttons, jint mx, jint my, jint wy, jint wx,
	jbyteArray keys, jboolean absolute, jint x, jint y)
{
	const std::vector<uint8_t> k = Vec(env, keys);
	Session *s = From(h);
	if(s->gc)
		ct_gc_desktop(s->gc, buttons, x, y, wy, wx, k.data(), k.size(), 0);
	else if(s->session)
		ct_session_key_mouse(s->session, buttons, mx, my, wy, wx, k.data(), k.size(), absolute ? 1 : 0, x, y);
}

// ---- hosting from this device

/** A host, with its listener in Kotlin (HostListener: onState, onChat, onAudio, onBlob, onKeyframe, httpPost). */
struct HostJni
{
	ct_host *host = nullptr;
	jobject listener = nullptr;
	jmethodID on_state = nullptr, on_chat = nullptr, on_audio = nullptr, on_blob = nullptr, on_keyframe = nullptr, on_pointer = nullptr,
		on_cam = nullptr, http_post = nullptr, on_event = nullptr;
	jmethodID on_marks = nullptr; // the chat's read marks, reactions, deleted messages
	jmethodID on_emote = nullptr; // everybody's emotes and the controller's wheel
	jshortArray pcm = nullptr; // friends' voices, handed over in one array
	std::mutex pcm_mutex;
};

void HostCall(HostJni *h, jmethodID m, const char *json)
{
	JNIEnv *env = Env();
	if(!env || !h->listener)
		return;
	jbyteArray a = Bytes(env, json);
	env->CallVoidMethod(h->listener, m, a);
	env->DeleteLocalRef(a);
	if(env->ExceptionCheck())
		env->ExceptionClear();
}

int HostHttpPost(void *user, void *answer, const char *url, const char *body, uint32_t timeout_ms)
{
	auto *h = static_cast<HostJni *>(user);
	JNIEnv *env = Env();
	if(!env || !h->listener)
		return 0;
	jstring u = env->NewStringUTF(url);
	jstring b = env->NewStringUTF(body);
	auto reply = static_cast<jbyteArray>(env->CallObjectMethod(h->listener, h->http_post, u, b, static_cast<jint>(timeout_ms)));
	env->DeleteLocalRef(u);
	env->DeleteLocalRef(b);
	if(env->ExceptionCheck())
	{
		env->ExceptionClear();
		return 0;
	}
	if(!reply)
		return 0;
	const jsize n = env->GetArrayLength(reply);
	std::string text(static_cast<size_t>(n), '\0');
	env->GetByteArrayRegion(reply, 0, n, reinterpret_cast<jbyte *>(&text[0]));
	env->DeleteLocalRef(reply);
	const size_t nl = text.find('\n');
	const int status = std::atoi(text.substr(0, nl).c_str());
	const std::string content = nl == std::string::npos ? std::string() : text.substr(nl + 1);
	ct_http_answer(answer, status, content.data(), content.size());
	return 1;
}

void HostAudio(void *user, int stream, const int16_t *pcm, size_t frames, int channels, int rate)
{
	auto *h = static_cast<HostJni *>(user);
	JNIEnv *env = Env();
	if(!env || !h->listener)
		return;
	std::lock_guard<std::mutex> lock(h->pcm_mutex);
	const jsize n = static_cast<jsize>(frames * channels);
	if(n > env->GetArrayLength(h->pcm))
		return;
	env->SetShortArrayRegion(h->pcm, 0, n, pcm);
	env->CallVoidMethod(h->listener, h->on_audio, stream, h->pcm, n, channels, rate);
	if(env->ExceptionCheck())
		env->ExceptionClear();
}

void HostBlob(void *user, const char *hash, const uint8_t *data, size_t size)
{
	auto *h = static_cast<HostJni *>(user);
	JNIEnv *env = Env();
	if(!env || !h->listener)
		return;
	jstring hs = env->NewStringUTF(hash);
	jbyteArray a = env->NewByteArray(static_cast<jsize>(size));
	env->SetByteArrayRegion(a, 0, static_cast<jsize>(size), reinterpret_cast<const jbyte *>(data));
	env->CallVoidMethod(h->listener, h->on_blob, hs, a);
	env->DeleteLocalRef(hs);
	env->DeleteLocalRef(a);
	if(env->ExceptionCheck())
		env->ExceptionClear();
}

void HostKeyframe(void *user)
{
	auto *h = static_cast<HostJni *>(user);
	JNIEnv *env = Env();
	if(!env || !h->listener)
		return;
	env->CallVoidMethod(h->listener, h->on_keyframe);
	if(env->ExceptionCheck())
		env->ExceptionClear();
}

void HostPointer(void *user, int slot, int buttons, int x, int y, int wheel_y, int gone)
{
	auto *h = static_cast<HostJni *>(user);
	JNIEnv *env = Env();
	if(!env || !h->listener)
		return;
	env->CallVoidMethod(h->listener, h->on_pointer, slot, buttons, x, y, wheel_y, gone ? JNI_TRUE : JNI_FALSE);
	if(env->ExceptionCheck())
		env->ExceptionClear();
}

void HostCam(void *user, int slot, const uint8_t *jpeg, size_t size)
{
	auto *h = static_cast<HostJni *>(user);
	JNIEnv *env = Env();
	if(!env || !h->listener)
		return;
	jbyteArray a = env->NewByteArray(static_cast<jsize>(size));
	env->SetByteArrayRegion(a, 0, static_cast<jsize>(size), reinterpret_cast<const jbyte *>(jpeg));
	env->CallVoidMethod(h->listener, h->on_cam, slot, a);
	env->DeleteLocalRef(a);
	if(env->ExceptionCheck())
		env->ExceptionClear();
}

ct_host *HostOf(jlong h) { return h ? reinterpret_cast<HostJni *>(h)->host : nullptr; }

JNIEXPORT jlong JNICALL FN(hostNew)(JNIEnv *env, jobject, jstring name, jbyteArray avatar, jint max_guests, jint policy, jobject listener)
{
	auto *h = new HostJni;
	h->listener = env->NewGlobalRef(listener);
	jclass c = env->GetObjectClass(listener);
	h->on_state = env->GetMethodID(c, "onState", "([B)V");
	h->on_chat = env->GetMethodID(c, "onChat", "([B)V");
	h->on_audio = env->GetMethodID(c, "onAudio", "(I[SIII)V");
	h->on_blob = env->GetMethodID(c, "onBlob", "(Ljava/lang/String;[B)V");
	h->on_keyframe = env->GetMethodID(c, "onKeyframe", "()V");
	h->on_pointer = env->GetMethodID(c, "onPointer", "(IIIIIZ)V");
	h->on_cam = env->GetMethodID(c, "onCam", "(I[B)V");
	h->http_post = env->GetMethodID(c, "httpPost", "(Ljava/lang/String;Ljava/lang/String;I)[B");
	h->on_marks = env->GetMethodID(c, "onMarks", "([B)V");
	h->on_event = env->GetMethodID(c, "onEvent", "([B)V");
	h->on_emote = env->GetMethodID(c, "onEmote", "([B)V");
	h->pcm = static_cast<jshortArray>(env->NewGlobalRef(env->NewShortArray(5760 * 2)));
	ct_callbacks cb{};
	cb.user = h;
	cb.http_post = HostHttpPost;
	cb.state = [](void *u, const char *json) { HostCall(static_cast<HostJni *>(u), static_cast<HostJni *>(u)->on_state, json); };
	cb.chat = [](void *u, const char *json) { HostCall(static_cast<HostJni *>(u), static_cast<HostJni *>(u)->on_chat, json); };
	cb.emote = [](void *u, const char *json) { HostCall(static_cast<HostJni *>(u), static_cast<HostJni *>(u)->on_emote, json); };
	cb.audio = HostAudio;
	cb.blob = HostBlob;
	cb.keyframe = HostKeyframe;
	cb.pointer = HostPointer;
	cb.cam = HostCam;
	cb.marks = [](void *u, const char *json) { HostCall(static_cast<HostJni *>(u), static_cast<HostJni *>(u)->on_marks, json); };
	// Somebody knocks, a friend asks to wake the console, the last one out put it to rest
	cb.host_event = [](void *u, const char *json) { HostCall(static_cast<HostJni *>(u), static_cast<HostJni *>(u)->on_event, json); };
	const std::vector<uint8_t> a = Vec(env, avatar);
	char why[256] = "";
	h->host = ct_host_new(Str(env, name).c_str(), a.empty() ? nullptr : a.data(), a.size(), max_guests, policy, &cb, why, sizeof(why));
	if(!h->host)
	{
		env->DeleteGlobalRef(h->pcm);
		env->DeleteGlobalRef(h->listener);
		delete h;
		return 0;
	}
	return reinterpret_cast<jlong>(h);
}

JNIEXPORT jboolean JNICALL FN(hostNetwork)(JNIEnv *env, jobject, jlong h, jboolean meet, jstring stun)
{
	return ct_host_set_network(HostOf(h), meet ? 1 : 0, Str(env, stun).c_str()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL FN(hostWeb)(JNIEnv *, jobject, jlong h, jboolean on)
{
	return ct_host_set_web(HostOf(h), on ? 1 : 0) ? JNI_TRUE : JNI_FALSE;
}

/** Null when the relay is set, or why not. */
JNIEXPORT jstring JNICALL FN(hostRelay)(JNIEnv *env, jobject, jlong h, jint mode, jstring key)
{
	char why[256] = "";
	if(ct_host_set_relay(HostOf(h), mode, Str(env, key).c_str(), why, sizeof(why)))
		return nullptr;
	return env->NewStringUTF(why[0] ? why : "The relay cannot be used.");
}

JNIEXPORT jboolean JNICALL FN(relayOffered)(JNIEnv *, jobject) { return ct_relay_offered() ? JNI_TRUE : JNI_FALSE; }

JNIEXPORT void JNICALL FN(hostRoom)(JNIEnv *env, jobject, jlong h, jstring json) { ct_host_set_room(HostOf(h), Str(env, json).c_str()); }
JNIEXPORT void JNICALL FN(hostSupporter)(JNIEnv *env, jobject, jlong h, jstring key) { ct_host_set_supporter(HostOf(h), Str(env, key).c_str()); }
JNIEXPORT void JNICALL FN(hostPlate)(JNIEnv *env, jobject, jlong h, jstring id) { ct_host_set_plate(HostOf(h), Str(env, id).c_str()); }
JNIEXPORT void JNICALL FN(hostEntrance)(JNIEnv *env, jobject, jlong h, jstring id) { ct_host_set_entrance(HostOf(h), Str(env, id).c_str()); }
/** The host's controller in front of the cover in the list of public rooms (ct_host_set_pad); `seed` signs a bought skin's proof. */
JNIEXPORT void JNICALL FN(hostPad)(JNIEnv *env, jobject, jlong h, jint kind, jstring what, jstring own, jstring shape, jstring proof, jbyteArray seed)
{
	const std::vector<uint8_t> k = seed ? Vec(env, seed) : std::vector<uint8_t>();
	ct_host_set_pad(HostOf(h), kind, Str(env, what).c_str(), Str(env, own).c_str(), Str(env, shape).c_str(), Str(env, proof).c_str(),
		k.size() == 32 ? k.data() : nullptr);
}

JNIEXPORT void JNICALL FN(hostRoomPicture)(JNIEnv *env, jobject, jlong h, jbyteArray jpeg)
{
	const std::vector<uint8_t> j = Vec(env, jpeg);
	if(!j.empty())
		ct_host_room_picture(HostOf(h), j.data(), j.size());
}

/* Your game night (ct_night_*, ctmobile.h): one for the evening, stepped with the session that runs now. */
static ct_night *NightOf(jlong n) { return reinterpret_cast<ct_night *>(n); }

JNIEXPORT jlong JNICALL FN(nightNew)(JNIEnv *, jobject) { return reinterpret_cast<jlong>(ct_night_new()); }

/** A friend's session's half second: the moment's id in the upper 32 bits, its picture's lead (ms) in the lower. */
JNIEXPORT jlong JNICALL FN(nightStep)(JNIEnv *, jobject, jlong night, jlong h)
{
	Session *s = h ? From(h) : nullptr;
	if(!night || !s || !s->session)
		return 0;
	uint32_t lead = 0;
	const uint32_t id = ct_night_step_session(NightOf(night), s->session, &lead);
	return static_cast<jlong>((static_cast<uint64_t>(id) << 32) | lead);
}

/** Sharing from here: the same. */
JNIEXPORT jlong JNICALL FN(nightStepHost)(JNIEnv *, jobject, jlong night, jlong h)
{
	if(!night || !HostOf(h))
		return 0;
	uint32_t lead = 0;
	const uint32_t id = ct_night_step_host(NightOf(night), HostOf(h), &lead);
	return static_cast<jlong>((static_cast<uint64_t>(id) << 32) | lead);
}

JNIEXPORT jbyteArray JNICALL FN(nightKept)(JNIEnv *env, jobject, jlong night)
{
	char buf[512];
	ct_night_kept(NightOf(night), buf, sizeof(buf));
	return Bytes(env, buf);
}

JNIEXPORT jbyteArray JNICALL FN(nightEnd)(JNIEnv *env, jobject, jlong night)
{
	std::string out(ct_night_end(NightOf(night), nullptr, 0) + 1, '\0');
	ct_night_end(NightOf(night), &out[0], out.size());
	return Bytes(env, out.c_str());
}

JNIEXPORT void JNICALL FN(nightFree)(JNIEnv *, jobject, jlong night) { ct_night_free(NightOf(night)); }

JNIEXPORT void JNICALL FN(hostRoomFaces)(JNIEnv *env, jobject, jlong h, jobjectArray faces)
{
	const jsize n = faces ? env->GetArrayLength(faces) : 0;
	std::vector<std::vector<uint8_t>> list(static_cast<size_t>(n));
	std::vector<const uint8_t *> pointers(static_cast<size_t>(n), nullptr);
	std::vector<size_t> sizes(static_cast<size_t>(n), 0);
	for(jsize i = 0; i < n; i++)
	{
		auto a = static_cast<jbyteArray>(env->GetObjectArrayElement(faces, i));
		if(a)
		{
			list[static_cast<size_t>(i)] = Vec(env, a);
			env->DeleteLocalRef(a);
		}
		pointers[static_cast<size_t>(i)] = list[static_cast<size_t>(i)].empty() ? nullptr : list[static_cast<size_t>(i)].data();
		sizes[static_cast<size_t>(i)] = list[static_cast<size_t>(i)].size();
	}
	ct_host_room_faces(HostOf(h), pointers.data(), sizes.data(), static_cast<size_t>(n));
}

/** The invite, or "!" and why. */
JNIEXPORT jstring JNICALL FN(hostStart)(JNIEnv *env, jobject, jlong h, jstring address)
{
	char invite[2048] = "", why[256] = "";
	if(!ct_host_start(HostOf(h), Str(env, address).c_str(), invite, sizeof(invite), why, sizeof(why)))
		return env->NewStringUTF((std::string("!") + why).c_str());
	return env->NewStringUTF(invite);
}

/** Shares what a session plays (one's own console or game computer). */
JNIEXPORT void JNICALL FN(hostShare)(JNIEnv *, jobject, jlong h, jlong session)
{
	Session *s = From(session);
	ct_host *host = HostOf(h);
	if(s->console)
		ct_host_share_console(host, s->console);
	else if(s->gc)
		ct_host_share_gc(host, s->gc);
}

JNIEXPORT void JNICALL FN(hostShareDevice)(JNIEnv *, jobject, jlong h, jint width, jint height, jint fps)
{
	ct_host_share_device(HostOf(h), width, height, fps);
}

/** Just talk: no game at all, the players talk, write and see each other. */
JNIEXPORT void JNICALL FN(hostShareTalk)(JNIEnv *, jobject, jlong h)
{
	ct_host_share_talk(HostOf(h));
}

/** One buffer of the encoder's output, straight from its direct ByteBuffer. */
JNIEXPORT void JNICALL FN(hostDeviceVideo)(JNIEnv *env, jobject, jlong h, jobject buffer, jint offset, jint size)
{
	auto *data = static_cast<const uint8_t *>(env->GetDirectBufferAddress(buffer));
	const jlong capacity = env->GetDirectBufferCapacity(buffer);
	if(!data || offset < 0 || size <= 0 || offset + size > capacity)
		return;
	ct_host_device_video(HostOf(h), data + offset, static_cast<size_t>(size));
}

JNIEXPORT void JNICALL FN(hostDeviceAudio)(JNIEnv *env, jobject, jlong h, jshortArray pcm, jint frames, jint channels, jint rate)
{
	if(!pcm || frames <= 0 || channels <= 0 || frames * channels > env->GetArrayLength(pcm))
		return;
	jshort *p = env->GetShortArrayElements(pcm, nullptr);
	ct_host_device_audio(HostOf(h), p, static_cast<size_t>(frames), channels, rate);
	env->ReleaseShortArrayElements(pcm, p, JNI_ABORT);
}

JNIEXPORT void JNICALL FN(hostSetMic)(JNIEnv *, jobject, jlong h, jboolean open, jboolean muted)
{
	ct_host_set_mic(HostOf(h), open ? 1 : 0, muted ? 1 : 0);
}

JNIEXPORT void JNICALL FN(hostCamera)(JNIEnv *, jobject, jlong h, jboolean on) { ct_host_set_camera(HostOf(h), on ? 1 : 0); }

JNIEXPORT void JNICALL FN(hostCam)(JNIEnv *env, jobject, jlong h, jbyteArray jpeg)
{
	const std::vector<uint8_t> j = Vec(env, jpeg);
	if(!j.empty())
		ct_host_cam(HostOf(h), j.data(), j.size());
}

JNIEXPORT void JNICALL FN(hostDesktop)(JNIEnv *, jobject, jlong h, jint slot, jboolean allowed)
{
	ct_host_set_desktop(HostOf(h), slot, allowed ? 1 : 0);
}

JNIEXPORT void JNICALL FN(hostMic)(JNIEnv *env, jobject, jlong h, jshortArray pcm, jint count, jint rate)
{
	if(!pcm || count <= 0 || count > env->GetArrayLength(pcm))
		return;
	jshort *p = env->GetShortArrayElements(pcm, nullptr);
	ct_host_mic(HostOf(h), p, static_cast<size_t>(count), rate);
	env->ReleaseShortArrayElements(pcm, p, JNI_ABORT);
}

JNIEXPORT void JNICALL FN(hostMode)(JNIEnv *, jobject, jlong h, jint mode) { ct_host_set_mode(HostOf(h), mode); }
JNIEXPORT void JNICALL FN(hostAdmit)(JNIEnv *env, jobject, jlong h, jstring id, jboolean allow)
{
	ct_host_admit(HostOf(h), Str(env, id).c_str(), allow ? 1 : 0);
}
JNIEXPORT void JNICALL FN(hostKick)(JNIEnv *, jobject, jlong h, jint slot) { ct_host_kick(HostOf(h), slot); }
JNIEXPORT void JNICALL FN(hostLock)(JNIEnv *, jobject, jlong h, jboolean locked) { ct_host_lock(HostOf(h), locked ? 1 : 0); }
JNIEXPORT jint JNICALL FN(hostChat)(JNIEnv *env, jobject, jlong h, jstring text)
{
	return ct_host_chat(HostOf(h), Str(env, text).c_str());
}

JNIEXPORT void JNICALL FN(hostFree)(JNIEnv *env, jobject, jlong h)
{
	auto *host = reinterpret_cast<HostJni *>(h);
	if(!host)
		return;
	ct_host_free(host->host); // no callback after this
	env->DeleteGlobalRef(host->pcm);
	env->DeleteGlobalRef(host->listener);
	delete host;
}

// ---- hosting: room controls (the desktop's player menu, room panel and Network page)

JNIEXPORT void JNICALL FN(hostCanControl)(JNIEnv *, jobject, jlong h, jint slot, jboolean on) { ct_host_set_can_control(HostOf(h), slot, on ? 1 : 0); }
JNIEXPORT void JNICALL FN(hostSilence)(JNIEnv *, jobject, jlong h, jint slot, jboolean on) { ct_host_set_silenced(HostOf(h), slot, on ? 1 : 0); }
JNIEXPORT void JNICALL FN(hostBlock)(JNIEnv *, jobject, jlong h, jint slot) { ct_host_block(HostOf(h), slot); }
JNIEXPORT jint JNICALL FN(hostMaxGuests)(JNIEnv *, jobject, jlong h, jint n) { return ct_host_set_max_guests(HostOf(h), n); }
JNIEXPORT void JNICALL FN(hostJoinPolicy)(JNIEnv *, jobject, jlong h, jint policy) { ct_host_set_join_policy(HostOf(h), policy); }
JNIEXPORT void JNICALL FN(hostNewInvite)(JNIEnv *, jobject, jlong h) { ct_host_new_invite(HostOf(h)); }
JNIEXPORT void JNICALL FN(hostStartOver)(JNIEnv *, jobject, jlong h) { ct_host_start_over(HostOf(h)); }
JNIEXPORT void JNICALL FN(hostSystemButtons)(JNIEnv *, jobject, jlong h, jboolean on) { ct_host_set_system_buttons(HostOf(h), on ? 1 : 0); }
JNIEXPORT void JNICALL FN(hostMaySleep)(JNIEnv *, jobject, jlong h, jboolean on) { ct_host_set_guests_may_sleep(HostOf(h), on ? 1 : 0); }
JNIEXPORT void JNICALL FN(hostMayWake)(JNIEnv *, jobject, jlong h, jboolean on) { ct_host_set_guests_may_wake(HostOf(h), on ? 1 : 0); }
JNIEXPORT void JNICALL FN(hostAsleep)(JNIEnv *, jobject, jlong h, jboolean on) { ct_host_set_console_asleep(HostOf(h), on ? 1 : 0); }
JNIEXPORT void JNICALL FN(hostKeyMouse)(JNIEnv *, jobject, jlong h, jint slot, jboolean on) { ct_host_set_key_mouse(HostOf(h), slot, on ? 1 : 0); }
JNIEXPORT void JNICALL FN(hostKeyMouseNewcomers)(JNIEnv *, jobject, jlong h, jboolean on) { ct_host_set_key_mouse_newcomers(HostOf(h), on ? 1 : 0); }
JNIEXPORT void JNICALL FN(hostPreview)(JNIEnv *, jobject, jlong h, jboolean on) { ct_host_set_room_preview(HostOf(h), on ? 1 : 0); }
JNIEXPORT jboolean JNICALL FN(hostPorts)(JNIEnv *, jobject, jlong h, jint port, jint web_port)
{
	return ct_host_set_ports(HostOf(h), port, web_port) ? JNI_TRUE : JNI_FALSE;
}
JNIEXPORT void JNICALL FN(hostPublicAddress)(JNIEnv *env, jobject, jlong h, jstring address)
{
	ct_host_set_public_address(HostOf(h), Str(env, address).c_str());
}
JNIEXPORT void JNICALL FN(hostUpnp)(JNIEnv *, jobject, jlong h, jboolean on) { ct_host_set_upnp(HostOf(h), on ? 1 : 0); }

/** Looking for consoles: the listener's onFound([B) gets each as JSON. */
struct Finder
{
	ct_finder *finder = nullptr;
	jobject listener = nullptr;
	jmethodID on_found = nullptr;
};

void OnFound(void *user, const char *json)
{
	auto *f = static_cast<Finder *>(user);
	JNIEnv *env = Env();
	if(!env || !f->listener)
		return;
	jbyteArray a = Bytes(env, json);
	env->CallVoidMethod(f->listener, f->on_found, a);
	env->DeleteLocalRef(a);
	if(env->ExceptionCheck())
		env->ExceptionClear();
}

JNIEXPORT jlong JNICALL FN(finderNew)(JNIEnv *env, jobject, jstring address, jobject listener)
{
	auto *f = new Finder;
	f->listener = env->NewGlobalRef(listener);
	f->on_found = env->GetMethodID(env->GetObjectClass(listener), "onFound", "([B)V");
	f->finder = ct_finder_new(Str(env, address).c_str(), OnFound, f);
	if(!f->finder)
	{
		env->DeleteGlobalRef(f->listener);
		delete f;
		return 0;
	}
	return reinterpret_cast<jlong>(f);
}

JNIEXPORT void JNICALL FN(finderFree)(JNIEnv *env, jobject, jlong h)
{
	auto *f = reinterpret_cast<Finder *>(h);
	if(!f)
		return;
	ct_finder_free(f->finder); // its thread is gone after this
	env->DeleteGlobalRef(f->listener);
	delete f;
}

JNIEXPORT jboolean JNICALL FN(checkStun)(JNIEnv *env, jobject, jstring stun)
{
	return ct_stun_check(Str(env, stun).c_str()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL FN(setNetwork)(JNIEnv *env, jobject, jlong h, jboolean meet, jstring stun)
{
	return ct_session_set_network(From(h)->session, meet ? 1 : 0, Str(env, stun).c_str()) ? JNI_TRUE : JNI_FALSE;
}

std::vector<uint8_t> Vec(JNIEnv *env, jbyteArray data)
{
	if(!data)
		return {};
	const jsize n = env->GetArrayLength(data);
	std::vector<uint8_t> b(static_cast<size_t>(n));
	env->GetByteArrayRegion(data, 0, n, reinterpret_cast<jbyte *>(b.data()));
	return b;
}

JNIEXPORT jboolean JNICALL FN(setLook)(JNIEnv *env, jobject, jlong h, jint kind, jstring colour, jstring ds4, jstring xb, jbyteArray skin)
{
	const std::vector<uint8_t> file = Vec(env, skin);
	return ct_session_set_look(From(h)->session, kind, Str(env, colour).c_str(), Str(env, ds4).c_str(), Str(env, xb).c_str(),
		file.empty() ? nullptr : file.data(), file.size()) ? JNI_TRUE : JNI_FALSE;
}

/** Emotes: the packs this installation may send (JSON), the proofs of those bought, our emote, the controller's wheel. */
JNIEXPORT jstring JNICALL FN(emotePacks)(JNIEnv *env, jobject, jstring proofs, jbyteArray seed)
{
	const std::vector<uint8_t> k = Vec(env, seed);
	char out[256] = "";
	ct_emote_packs(Str(env, proofs).c_str(), k.size() == 32 ? k.data() : nullptr, out, sizeof(out));
	return env->NewStringUTF(out);
}

JNIEXPORT void JNICALL FN(setEmoteProofs)(JNIEnv *env, jobject, jlong h, jstring proofs, jbyteArray seed)
{
	const std::vector<uint8_t> k = Vec(env, seed);
	if(k.size() == 32)
		ct_session_set_emote_proofs(From(h)->session, Str(env, proofs).c_str(), k.data());
}

JNIEXPORT void JNICALL FN(setEmotes)(JNIEnv *env, jobject, jlong h, jstring packs, jstring pack, jboolean wheel)
{
	ct_session_set_emotes(From(h)->session, Str(env, packs).c_str(), Str(env, pack).c_str(), wheel ? 1 : 0);
}

JNIEXPORT jboolean JNICALL FN(emote)(JNIEnv *env, jobject, jlong h, jstring pack, jint index)
{
	return ct_session_emote(From(h)->session, Str(env, pack).c_str(), index) ? JNI_TRUE : JNI_FALSE;
}

/** The supporter's proof for the heart, never the key (ct_session_set_supporter_proof). */
JNIEXPORT jboolean JNICALL FN(setSupporterProof)(JNIEnv *env, jobject, jlong h, jstring proofs, jbyteArray seed)
{
	const std::vector<uint8_t> k = Vec(env, seed);
	if(k.size() != 32)
		return JNI_FALSE;
	return ct_session_set_supporter_proof(From(h)->session, Str(env, proofs).c_str(), k.data()) ? JNI_TRUE : JNI_FALSE;
}

/** Our nameplate, with its proof among the kept ones or as a supporter (ct_session_set_plate). */
JNIEXPORT jboolean JNICALL FN(setPlate)(JNIEnv *env, jobject, jlong h, jstring id, jstring proofs, jbyteArray seed)
{
	const std::vector<uint8_t> k = Vec(env, seed);
	if(k.size() != 32)
		return JNI_FALSE;
	return ct_session_set_plate(From(h)->session, Str(env, id).c_str(), Str(env, proofs).c_str(), k.data()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL FN(nameplateIds)(JNIEnv *env, jobject) { return env->NewStringUTF(ct_nameplate_ids()); }

/** The one-time ticket a streamer's viewer queue gave us when it called us (ct_session_set_ticket), before connecting. */
JNIEXPORT void JNICALL FN(setTicket)(JNIEnv *env, jobject, jlong h, jstring ticket) { ct_session_set_ticket(From(h)->session, Str(env, ticket).c_str()); }

/** Our entrance, with its proof among the kept ones or as a supporter (ct_session_set_entrance). */
JNIEXPORT jboolean JNICALL FN(setEntrance)(JNIEnv *env, jobject, jlong h, jstring id, jstring proofs, jbyteArray seed)
{
	const std::vector<uint8_t> k = Vec(env, seed);
	if(k.size() != 32)
		return JNI_FALSE;
	return ct_session_set_entrance(From(h)->session, Str(env, id).c_str(), Str(env, proofs).c_str(), k.data()) ? JNI_TRUE : JNI_FALSE;
}

/** Bring your friends' vouch: [installation key, signature] (ct_vouch_sign), or null. */
JNIEXPORT jobjectArray JNICALL FN(vouchSign)(JNIEnv *env, jobject, jbyteArray seed, jstring r)
{
	const std::vector<uint8_t> k = Vec(env, seed);
	char inst[64] = "", sig[128] = "";
	if(k.size() != 32 || !ct_vouch_sign(k.data(), Str(env, r).c_str(), inst, sizeof(inst), sig, sizeof(sig)))
		return nullptr;
	jobjectArray out = env->NewObjectArray(2, env->FindClass("java/lang/String"), nullptr);
	env->SetObjectArrayElement(out, 0, env->NewStringUTF(inst));
	env->SetObjectArrayElement(out, 1, env->NewStringUTF(sig));
	return out;
}

/** Whether a proof among the kept ones says this installation owns nameplate `id` (ct_plate_owned). */
JNIEXPORT jboolean JNICALL FN(plateOwned)(JNIEnv *env, jobject, jstring id, jstring proofs, jbyteArray seed)
{
	const std::vector<uint8_t> k = Vec(env, seed);
	return k.size() == 32 && ct_plate_owned(Str(env, id).c_str(), Str(env, proofs).c_str(), k.data()) ? JNI_TRUE : JNI_FALSE;
}

/** Whether a proof among the kept ones says this installation owns entrance `id` (ct_entrance_owned). */
JNIEXPORT jboolean JNICALL FN(entranceOwned)(JNIEnv *env, jobject, jstring id, jstring proofs, jbyteArray seed)
{
	const std::vector<uint8_t> k = Vec(env, seed);
	return k.size() == 32 && ct_entrance_owned(Str(env, id).c_str(), Str(env, proofs).c_str(), k.data()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL FN(setOwnership)(JNIEnv *env, jobject, jlong h, jstring proof, jbyteArray seed)
{
	const std::vector<uint8_t> k = Vec(env, seed);
	if(k.size() == 32)
		ct_session_set_ownership(From(h)->session, Str(env, proof).c_str(), k.data());
}

JNIEXPORT void JNICALL FN(nightInputs)(JNIEnv *, jobject, jlong h, jboolean on)
{
	if(From(h)->session)
		ct_session_night_inputs(From(h)->session, on ? 1 : 0);
}

JNIEXPORT void JNICALL FN(wantInputs)(JNIEnv *, jobject, jlong h, jboolean on)
{
	ct_session_want_inputs(From(h)->session, on ? 1 : 0);
}

JNIEXPORT jboolean JNICALL FN(skinCheck)(JNIEnv *env, jobject, jbyteArray data)
{
	const std::vector<uint8_t> b = Vec(env, data);
	return ct_skin_check(b.data(), b.size()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL FN(emotePackCheck)(JNIEnv *env, jobject, jbyteArray data)
{
	const std::vector<uint8_t> b = Vec(env, data);
	return ct_emote_pack_check(b.data(), b.size()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL FN(plateArtCheck)(JNIEnv *env, jobject, jbyteArray data)
{
	const std::vector<uint8_t> b = Vec(env, data);
	return ct_plate_art_check(b.data(), b.size()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL FN(emotePackData)(JNIEnv *env, jobject, jstring pack, jstring emotes, jstring feelings)
{
	return ct_emote_pack_data(Str(env, pack).c_str(), Str(env, emotes).c_str(), Str(env, feelings).c_str()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL FN(entranceCheck)(JNIEnv *env, jobject, jbyteArray data)
{
	const std::vector<uint8_t> b = Vec(env, data);
	return ct_entrance_check(b.data(), b.size()) ? JNI_TRUE : JNI_FALSE;
}

/** {"valid","until","why"} */
JNIEXPORT jstring JNICALL FN(supporterCheck)(JNIEnv *env, jobject, jstring key)
{
	int64_t until = 0;
	char why[160] = "";
	const int ok = ct_supporter_check(Str(env, key).c_str(), &until, why, sizeof(why));
	std::string w;
	for(const char *p = why; *p; p++)
		if(*p != '"' && *p != '\\')
			w += *p;
	const std::string out = std::string("{\"valid\":") + (ok ? "true" : "false") + ",\"until\":" + std::to_string(until)
		+ ",\"why\":\"" + w + "\"}";
	return env->NewStringUTF(out.c_str());
}

/** A new installation key: its 32-byte seed. */
JNIEXPORT jbyteArray JNICALL FN(installationNew)(JNIEnv *env, jobject)
{
	uint8_t seed[32];
	char pub[64];
	if(!ct_installation_new(seed, pub, sizeof(pub)))
		return nullptr;
	jbyteArray a = env->NewByteArray(32);
	env->SetByteArrayRegion(a, 0, 32, reinterpret_cast<const jbyte *>(seed));
	return a;
}

JNIEXPORT jstring JNICALL FN(installationPublic)(JNIEnv *env, jobject, jbyteArray seed)
{
	const std::vector<uint8_t> k = Vec(env, seed);
	char pub[64] = "";
	if(k.size() != 32 || !ct_installation_public(k.data(), pub, sizeof(pub)))
		return nullptr;
	return env->NewStringUTF(pub);
}

JNIEXPORT jstring JNICALL FN(proofPick)(JNIEnv *env, jobject, jstring proofs, jbyteArray seed, jstring skin)
{
	const std::vector<uint8_t> k = Vec(env, seed);
	char out[512] = "";
	if(k.size() != 32 || !ct_proof_pick(Str(env, proofs).c_str(), k.data(), Str(env, skin).c_str(), out, sizeof(out)))
		return nullptr;
	return env->NewStringUTF(out);
}

/** The proofs to keep after the looks server answered (ct_proofs_merge); null if they do not fit. */
JNIEXPORT jstring JNICALL FN(proofsMerge)(JNIEnv *env, jobject, jstring kept, jstring fresh)
{
	// As long as both together: a proof is some 300 characters, and every skin and look has one
	const std::string k = Str(env, kept), f = Str(env, fresh);
	std::vector<char> out(k.size() + f.size() + 2);
	if(!ct_proofs_merge(k.c_str(), f.c_str(), out.data(), out.size()))
		return nullptr;
	return env->NewStringUTF(out.data());
}

JNIEXPORT void JNICALL FN(setAvatar)(JNIEnv *env, jobject, jlong h, jbyteArray data)
{
	if(!data)
		return;
	const jsize n = env->GetArrayLength(data);
	std::vector<uint8_t> b(static_cast<size_t>(n));
	env->GetByteArrayRegion(data, 0, n, reinterpret_cast<jbyte *>(b.data()));
	ct_session_set_avatar(From(h)->session, b.data(), b.size());
}

/** Null when in, else why not. Blocks: call it off the main thread. */
JNIEXPORT jstring JNICALL FN(connect)(JNIEnv *env, jobject, jlong h)
{
	char why[1024] = ""; // what helps where the routers could not connect has several lines (coplay/reachhelp.h)
	if(ct_session_connect(From(h)->session, why, sizeof(why)))
		return nullptr;
	return env->NewStringUTF(why);
}

JNIEXPORT void JNICALL FN(cancel)(JNIEnv *, jobject, jlong h) { ct_session_cancel(From(h)->session); }
JNIEXPORT void JNICALL FN(start)(JNIEnv *, jobject, jlong h) { ct_session_start(From(h)->session); }

JNIEXPORT void JNICALL FN(setSurface)(JNIEnv *env, jobject, jlong h, jobject surface)
{
	Session *s = From(h);
	ANativeWindow *w = surface ? ANativeWindow_fromSurface(env, surface) : nullptr;
	if(s->video.SetWindow(w))
		RequestKey(s); // a new decoder starts at a key frame
}

JNIEXPORT void JNICALL FN(setPad)(JNIEnv *, jobject, jlong h, jint buttons, jint l2, jint r2, jint lx, jint ly, jint rx, jint ry)
{
	ct_pad pad{};
	pad.buttons = static_cast<uint32_t>(buttons);
	pad.l2 = static_cast<uint8_t>(std::max(0, std::min(255, static_cast<int>(l2))));
	pad.r2 = static_cast<uint8_t>(std::max(0, std::min(255, static_cast<int>(r2))));
	auto axis = [](jint v) { return static_cast<int16_t>(std::max(-32768, std::min(32767, static_cast<int>(v)))); };
	pad.left_x = axis(lx);
	pad.left_y = axis(ly);
	pad.right_x = axis(rx);
	pad.right_y = axis(ry);
	Session *s = From(h);
	if(s->gc)
		ct_gc_set_pad(s->gc, &pad, s->gc_kind);
	else if(s->console)
		ct_console_set_pad(s->console, &pad);
	else
		ct_session_set_pad(s->session, &pad);
}

JNIEXPORT void JNICALL FN(setController)(JNIEnv *, jobject, jlong h, jint kind)
{
	Session *s = From(h);
	if(s->session)
		ct_session_set_controller(s->session, kind);
	else
		s->gc_kind = kind; // a game computer plugs in the same kind; a console has its own
}
JNIEXPORT void JNICALL FN(setBattery)(JNIEnv *, jobject, jlong h, jint battery) { ct_session_set_battery(From(h)->session, battery); }
JNIEXPORT void JNICALL FN(wake)(JNIEnv *, jobject, jlong h) { ct_session_wake(From(h)->session); }
JNIEXPORT void JNICALL FN(setPicture)(JNIEnv *, jobject, jlong h, jint choice) { ct_session_set_picture(From(h)->session, choice); }
JNIEXPORT void JNICALL FN(setCamera)(JNIEnv *, jobject, jlong h, jboolean on) { ct_session_set_camera(From(h)->session, on ? 1 : 0); }
JNIEXPORT void JNICALL FN(music)(JNIEnv *, jobject, jlong h, jint action, jint track, jint position)
{
	ct_session_music(From(h)->session, action, static_cast<uint32_t>(track), static_cast<uint32_t>(position));
}

JNIEXPORT void JNICALL FN(cam)(JNIEnv *env, jobject, jlong h, jbyteArray jpeg)
{
	const jsize n = env->GetArrayLength(jpeg);
	std::vector<uint8_t> b(static_cast<size_t>(n));
	env->GetByteArrayRegion(jpeg, 0, n, reinterpret_cast<jbyte *>(b.data()));
	ct_session_cam(From(h)->session, b.data(), b.size());
}
JNIEXPORT void JNICALL FN(passControl)(JNIEnv *, jobject, jlong h, jint slot) { ct_session_pass_control(From(h)->session, slot); }
JNIEXPORT void JNICALL FN(endTurn)(JNIEnv *, jobject, jlong h) { ct_session_end_turn(From(h)->session); }
JNIEXPORT void JNICALL FN(switchMode)(JNIEnv *, jobject, jlong h, jint mode) { ct_session_switch_mode(From(h)->session, mode); }
JNIEXPORT void JNICALL FN(chatDelete)(JNIEnv *, jobject, jlong h, jint seq) { ct_session_chat_delete(From(h)->session, static_cast<uint32_t>(seq)); }

JNIEXPORT jint JNICALL FN(chatReply)(JNIEnv *env, jobject, jlong h, jbyteArray text, jint reply)
{
	const jsize n = env->GetArrayLength(text);
	std::string t(static_cast<size_t>(n), '\0');
	env->GetByteArrayRegion(text, 0, n, reinterpret_cast<jbyte *>(&t[0]));
	return static_cast<jint>(ct_session_chat_reply(From(h)->session, t.c_str(), static_cast<uint32_t>(reply)));
}

JNIEXPORT void JNICALL FN(react)(JNIEnv *env, jobject, jlong h, jint seq, jbyteArray emoji, jboolean on)
{
	const jsize n = env->GetArrayLength(emoji);
	std::string e(static_cast<size_t>(n), '\0');
	env->GetByteArrayRegion(emoji, 0, n, reinterpret_cast<jbyte *>(&e[0]));
	ct_session_react(From(h)->session, static_cast<uint32_t>(seq), e.c_str(), on ? 1 : 0);
}

JNIEXPORT void JNICALL FN(setMic)(JNIEnv *, jobject, jlong h, jboolean open, jboolean muted)
{
	ct_session_set_mic(From(h)->session, open ? 1 : 0, muted ? 1 : 0);
}

JNIEXPORT void JNICALL FN(mic)(JNIEnv *env, jobject, jlong h, jshortArray pcm, jint count, jint rate)
{
	jshort *p = env->GetShortArrayElements(pcm, nullptr);
	ct_session_mic(From(h)->session, p, static_cast<size_t>(count), rate);
	env->ReleaseShortArrayElements(pcm, p, JNI_ABORT);
}
JNIEXPORT void JNICALL FN(chatRead)(JNIEnv *, jobject, jlong h, jint seq) { ct_session_chat_read(From(h)->session, static_cast<uint32_t>(seq)); }

JNIEXPORT jint JNICALL FN(chat)(JNIEnv *env, jobject, jlong h, jbyteArray text)
{
	const jsize n = env->GetArrayLength(text);
	std::string t(static_cast<size_t>(n), '\0');
	env->GetByteArrayRegion(text, 0, n, reinterpret_cast<jbyte *>(&t[0]));
	return static_cast<jint>(ct_session_chat(From(h)->session, t.c_str()));
}

JNIEXPORT jbyteArray JNICALL FN(stats)(JNIEnv *env, jobject, jlong h)
{
	char buf[512];
	Session *s = From(h);
	if(s->gc)
		ct_gc_stats_json(s->gc, buf, sizeof(buf));
	else if(s->console)
		ct_console_stats_json(s->console, buf, sizeof(buf));
	else
		ct_session_stats_json(s->session, buf, sizeof(buf));
	return Bytes(env, buf);
}

/* Settings › Sound & Wi-Fi › "Warn about weak Wi-Fi" for every stats JSON's "weak" (ctmobile.h). */
JNIEXPORT void JNICALL FN(setWeakWarning)(JNIEnv *, jobject, jint percent)
{
	ct_set_weak_warning(percent);
}

JNIEXPORT void JNICALL FN(free)(JNIEnv *env, jobject, jlong h)
{
	Session *s = From(h);
	s->closing = true;
	// Joins the library's threads: no callback after this
	if(s->gc)
		ct_gc_free(s->gc);
	else if(s->console)
		ct_console_free(s->console);
	else
		ct_session_free(s->session);
	s->session = nullptr;
	s->console = nullptr;
	s->gc = nullptr;
	s->video.SetWindow(nullptr);
	DropSession(env, s);
}

/** The alias of a room code: 64 bytes (its id first), or null if it is not twelve digits. */
JNIEXPORT jbyteArray JNICALL FN(roomCodeAlias)(JNIEnv *env, jobject, jstring digits)
{
	uint8_t alias[64];
	char id[80];
	if(!ct_room_code_alias(Str(env, digits).c_str(), id, sizeof(id), alias))
		return nullptr;
	jbyteArray a = env->NewByteArray(64);
	env->SetByteArrayRegion(a, 0, 64, reinterpret_cast<const jbyte *>(alias));
	return a;
}

/** The invite the list keeps under a room code, "" if it has another code, or null if it does not open. */
JNIEXPORT jstring JNICALL FN(roomCodeOpen)(JNIEnv *env, jobject, jstring digits, jbyteArray alias, jstring sealed)
{
	if(!alias || env->GetArrayLength(alias) != 64)
		return nullptr;
	uint8_t a[64];
	env->GetByteArrayRegion(alias, 0, 64, reinterpret_cast<jbyte *>(a));
	char invite[2048];
	const int opened = ct_room_code_open(Str(env, digits).c_str(), a, Str(env, sealed).c_str(), invite, sizeof(invite));
	if(!opened)
		return nullptr;
	return env->NewStringUTF(opened == CT_ROOM_CODE_OTHER ? "" : invite);
}

} // extern "C"

// For the room's extras (jni_room.cpp): this thread's JNIEnv, and the core's session and host of a handle
namespace ctjni {

JNIEnv *ThreadEnv() { return Env(); }
ct_session *SessionOf(jlong h) { return h ? From(h)->session : nullptr; }
ct_host *HostOfHandle(jlong h) { return HostOf(h); }
// One's own console and game computer (jni_own.cpp; jni_guest.cpp: their touchpad and motion)
ct_console *ConsoleOf(jlong h) { return h ? From(h)->console : nullptr; }
ct_gc *GcOf(jlong h) { return h ? From(h)->gc : nullptr; }

void VideoNumbers(jlong h, uint64_t &shown, uint64_t &dropped, double &decode_ms)
{
	shown = dropped = 0;
	decode_ms = -1;
	if(h)
		From(h)->video.Numbers(shown, dropped, decode_ms);
}

} // namespace ctjni
