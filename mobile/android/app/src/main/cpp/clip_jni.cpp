// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Clips in the Android app (net.gamernova.controltogether.ClipNative), over the core's ctclip.h: the last 30
// seconds kept by the core, and the video of a part of them: the trim page (ClipsWeb.kt) hands its encoded
// pictures here, the system's AAC encoder makes the sound, the core puts both into the MP4.

#include <jni.h>

#include <android/log.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "ctclip.h"
#include "ctmobile.h"

#define CLIPLOG(...) __android_log_print(ANDROID_LOG_INFO, "ControlTogether", __VA_ARGS__)

namespace ctjni {
ct_session *SessionOf(jlong h);
ct_host *HostOfHandle(jlong h);
}

namespace {

constexpr int kRate = 48000;
constexpr size_t kFrame = 1024;
constexpr const char *kAac = "audio/mp4a-latm";

/** UTF-8 bytes from Kotlin (emoji pass as bytes: Java's modified UTF-8 refuses them). */
std::string Text(JNIEnv *env, jbyteArray a)
{
	if(!a)
		return {};
	const jsize n = env->GetArrayLength(a);
	std::string s(static_cast<size_t>(n), '\0');
	if(n)
		env->GetByteArrayRegion(a, 0, n, reinterpret_cast<jbyte *>(&s[0]));
	return s;
}

/** From frame `at` on, up to `frames` of stereo samples; how many, 0 at the end. */
using Source = std::function<size_t(size_t at, int16_t *out, size_t frames)>;
using Sink = std::function<void(const uint8_t *data, size_t size)>;

AMediaCodec *Started(AMediaCodec *codec, AMediaFormat *format, uint32_t flags)
{
	if(!codec)
		return nullptr;
	if(AMediaCodec_configure(codec, format, nullptr, nullptr, flags) != AMEDIA_OK || AMediaCodec_start(codec) != AMEDIA_OK)
	{
		AMediaCodec_delete(codec);
		return nullptr;
	}
	return codec;
}

/** All of `source` as AAC-LC by the system's encoder, 192 kbit/s; its AudioSpecificConfig into `config`. */
bool Encode(const Source &source, std::vector<uint8_t> &config, const Sink &frame)
{
	AMediaFormat *f = AMediaFormat_new();
	AMediaFormat_setString(f, AMEDIAFORMAT_KEY_MIME, kAac);
	AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_SAMPLE_RATE, kRate);
	AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_CHANNEL_COUNT, 2);
	AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_BIT_RATE, 192000);
	AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_AAC_PROFILE, 2); // AAC-LC
	AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_MAX_INPUT_SIZE, kFrame * 4 * 4);
	AMediaCodec *codec = Started(AMediaCodec_createEncoderByType(kAac), f, AMEDIACODEC_CONFIGURE_FLAG_ENCODE);
	AMediaFormat_delete(f);
	if(!codec)
	{
		CLIPLOG("clip: no AAC encoder");
		return false;
	}
	size_t at = 0;
	bool all_in = false, ended = false;
	// It stops by itself once everything came out; an encoder that gives nothing for five seconds is given up
	for(int idle = 0; !ended && idle < 500;)
	{
		bool moved = false;
		if(!all_in)
		{
			const ssize_t in = AMediaCodec_dequeueInputBuffer(codec, 0);
			if(in >= 0)
			{
				size_t capacity = 0;
				uint8_t *buf = AMediaCodec_getInputBuffer(codec, static_cast<size_t>(in), &capacity);
				const size_t n = buf ? source(at, reinterpret_cast<int16_t *>(buf), std::min(kFrame, capacity / 4)) : 0;
				all_in = n == 0;
				AMediaCodec_queueInputBuffer(codec, static_cast<size_t>(in), 0, n * 4, static_cast<uint64_t>(at) * 1000000 / kRate,
					all_in ? AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM : 0);
				at += n;
				moved = true;
			}
		}
		AMediaCodecBufferInfo info;
		const ssize_t out = AMediaCodec_dequeueOutputBuffer(codec, &info, moved ? 0 : 10000);
		if(out >= 0)
		{
			size_t capacity = 0;
			const uint8_t *buf = AMediaCodec_getOutputBuffer(codec, static_cast<size_t>(out), &capacity);
			if(buf && info.size > 0)
			{
				if(info.flags & 2 /* BUFFER_FLAG_CODEC_CONFIG */)
					config.assign(buf + info.offset, buf + info.offset + info.size);
				else
					frame(buf + info.offset, static_cast<size_t>(info.size));
			}
			ended = (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0;
			AMediaCodec_releaseOutputBuffer(codec, static_cast<size_t>(out), false);
			moved = true;
		}
		idle = moved ? 0 : idle + 1;
	}
	AMediaCodec_stop(codec);
	AMediaCodec_delete(codec);
	if(config.empty())
		config = {0x11, 0x90}; // AAC-LC, 48 kHz, stereo: what was asked for
	return ended;
}

/** The frames decoded again (interleaved stereo), for where a sound comes out. */
std::vector<int16_t> Decode(const std::vector<uint8_t> &config, const std::vector<std::vector<uint8_t>> &frames)
{
	std::vector<int16_t> pcm;
	AMediaFormat *f = AMediaFormat_new();
	AMediaFormat_setString(f, AMEDIAFORMAT_KEY_MIME, kAac);
	AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_SAMPLE_RATE, kRate);
	AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_CHANNEL_COUNT, 2);
	AMediaFormat_setBuffer(f, "csd-0", const_cast<uint8_t *>(config.data()), config.size());
	AMediaCodec *codec = Started(AMediaCodec_createDecoderByType(kAac), f, 0);
	AMediaFormat_delete(f);
	if(!codec)
		return pcm;
	size_t next = 0;
	bool all_in = false, ended = false;
	for(int idle = 0; !ended && idle < 200;)
	{
		bool moved = false;
		if(!all_in)
		{
			const ssize_t in = AMediaCodec_dequeueInputBuffer(codec, 0);
			if(in >= 0)
			{
				size_t capacity = 0, n = 0;
				uint8_t *buf = AMediaCodec_getInputBuffer(codec, static_cast<size_t>(in), &capacity);
				all_in = next >= frames.size();
				if(!all_in && buf)
				{
					n = std::min(capacity, frames[next].size());
					std::memcpy(buf, frames[next].data(), n);
				}
				AMediaCodec_queueInputBuffer(codec, static_cast<size_t>(in), 0, n, static_cast<uint64_t>(next) * kFrame * 1000000 / kRate,
					all_in ? AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM : 0);
				next++;
				moved = true;
			}
		}
		AMediaCodecBufferInfo info;
		const ssize_t out = AMediaCodec_dequeueOutputBuffer(codec, &info, moved ? 0 : 10000);
		if(out >= 0)
		{
			size_t capacity = 0;
			const uint8_t *buf = AMediaCodec_getOutputBuffer(codec, static_cast<size_t>(out), &capacity);
			if(buf && info.size > 0)
			{
				const size_t old = pcm.size();
				pcm.resize(old + static_cast<size_t>(info.size) / 2);
				std::memcpy(pcm.data() + old, buf + info.offset, static_cast<size_t>(info.size) / 2 * 2);
			}
			ended = (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0;
			AMediaCodec_releaseOutputBuffer(codec, static_cast<size_t>(out), false);
			moved = true;
		}
		idle = moved ? 0 : idle + 1;
	}
	AMediaCodec_stop(codec);
	AMediaCodec_delete(codec);
	return pcm;
}

/**
 * How many samples this device's encoder puts in front of the sound: each maker's has another run-up, and none
 * says so. A click is encoded and decoded again, and where it comes out tells (as web/js/clip/make.js).
 */
int RunUp()
{
	static const int found = [] {
		constexpr size_t kAll = 16384, kAt = 8000;
		std::vector<uint8_t> config;
		std::vector<std::vector<uint8_t>> frames;
		const bool ok = Encode([](size_t at, int16_t *out, size_t n) {
			n = at >= kAll ? 0 : std::min(n, kAll - at);
			for(size_t i = 0; i < n; i++)
				out[i * 2] = out[i * 2 + 1] = at + i >= kAt && at + i < kAt + 8 ? ((at + i) % 2 ? -30000 : 30000) : 0;
			return n;
		}, config, [&frames](const uint8_t *d, size_t n) { frames.emplace_back(d, d + n); });
		const std::vector<int16_t> pcm = ok ? Decode(config, frames) : std::vector<int16_t>();
		int loudest = 0;
		size_t best = 0;
		for(size_t i = 0; i < pcm.size() / 2; i++)
		{
			const int a = std::abs(static_cast<int>(pcm[i * 2]));
			if(a > loudest)
			{
				loudest = a;
				best = i;
			}
		}
		const long up = static_cast<long>(best) - static_cast<long>(kAt) - 3;
		CLIPLOG("clip: the AAC encoder's run-up is %ld samples", up);
		return loudest > 1000 && up >= 0 && up <= 4096 ? static_cast<int>(up) : 2048;
	}();
	return found;
}

ct_clip_video *VideoOf(jlong v) { return reinterpret_cast<ct_clip_video *>(v); }

} // namespace

#define FN(name) Java_net_gamernova_controltogether_ClipNative_##name

extern "C" {

JNIEXPORT void JNICALL FN(setOn)(JNIEnv *, jobject, jboolean on) { ct_clip_set_on(on ? 1 : 0); }

JNIEXPORT void JNICALL FN(setSeconds)(JNIEnv *, jobject, jint seconds) { ct_clip_set_seconds(seconds); }

JNIEXPORT void JNICALL FN(alone)(JNIEnv *env, jobject, jbyteArray name, jbyteArray picture)
{
	if(!name)
	{
		ct_clip_alone(nullptr, nullptr, 0);
		return;
	}
	const std::string p = Text(env, picture);
	ct_clip_alone(Text(env, name).c_str(), reinterpret_cast<const uint8_t *>(p.data()), p.size());
}

/** Before alone(): how the player looks (ct_clip_alone_look). */
JNIEXPORT void JNICALL FN(aloneLook)(JNIEnv *env, jobject, jint controller, jbyteArray colour, jbyteArray ds4, jbyteArray xb, jbyteArray plate, jbyteArray skin)
{
	const std::string file = skin ? Text(env, skin) : std::string();
	ct_clip_alone_look(controller, Text(env, colour).c_str(), Text(env, ds4).c_str(), Text(env, xb).c_str(), Text(env, plate).c_str(),
		file.empty() ? nullptr : reinterpret_cast<const uint8_t *>(file.data()), file.size());
}

JNIEXPORT jint JNICALL FN(save)(JNIEnv *env, jobject, jbyteArray path, jbyteArray game, jlong made)
{
	return ct_clip_save(Text(env, path).c_str(), Text(env, game).c_str(), made);
}

JNIEXPORT void JNICALL FN(tellGuest)(JNIEnv *, jobject, jlong h, jint seconds) { ct_session_tell_clip(ctjni::SessionOf(h), seconds); }
JNIEXPORT void JNICALL FN(tellHost)(JNIEnv *, jobject, jlong h, jint seconds) { ct_host_tell_clip(ctjni::HostOfHandle(h), seconds); }

JNIEXPORT jlong JNICALL FN(videoNew)(JNIEnv *env, jobject, jbyteArray clip, jint from, jint to, jint width, jint height)
{
	return reinterpret_cast<jlong>(ct_clip_video_new(Text(env, clip).c_str(), static_cast<uint32_t>(std::max(from, 0)),
		static_cast<uint32_t>(std::max(to, 0)), width, height));
}

JNIEXPORT jboolean JNICALL FN(videoPicture)(JNIEnv *env, jobject, jlong v, jbyteArray data, jlong us, jboolean key)
{
	if(!v || !data)
		return JNI_FALSE;
	const std::string d = Text(env, data);
	return ct_clip_video_picture(VideoOf(v), reinterpret_cast<const uint8_t *>(d.data()), d.size(), us, key ? 1 : 0) ? JNI_TRUE : JNI_FALSE;
}

/** The volumes in percent, one bit for each slot that is not heard. */
JNIEXPORT void JNICALL FN(videoLevels)(JNIEnv *, jobject, jlong v, jint game, jint voice, jint silent)
{
	if(v)
		ct_clip_video_levels(VideoOf(v), game, voice, static_cast<uint32_t>(silent));
}

/** A sound of its own (48 kHz, stereo, 16 bit little endian) at a moment of the clip's clock. */
JNIEXPORT void JNICALL FN(videoExtra)(JNIEnv *env, jobject, jlong v, jint ms, jint gain, jbyteArray data)
{
	if(!v || !data)
		return;
	const std::string d = Text(env, data);
	std::vector<int16_t> samples(d.size() / 2);
	std::memcpy(samples.data(), d.data(), samples.size() * 2);
	ct_clip_video_extra(VideoOf(v), static_cast<uint32_t>(std::max(ms, 0)), gain, samples.data(), samples.size() / 2);
}

/** The sound encoded and the file written; a while, never on the main thread. */
JNIEXPORT jboolean JNICALL FN(videoFinish)(JNIEnv *env, jobject, jlong v, jbyteArray path, jlong end_us)
{
	ct_clip_video *video = VideoOf(v);
	if(!video)
		return JNI_FALSE;
	std::vector<uint8_t> config;
	std::vector<std::vector<uint8_t>> frames;
	if(ct_clip_video_sound(video, 0, nullptr, 0) > 0
		&& Encode([video](size_t at, int16_t *out, size_t n) { return ct_clip_video_sound(video, at, out, n); }, config,
			[&frames](const uint8_t *d, size_t n) { frames.emplace_back(d, d + n); }))
	{
		ct_clip_video_aac_config(video, config.data(), config.size(), RunUp());
		for(const std::vector<uint8_t> &f : frames)
			ct_clip_video_aac(video, f.data(), f.size());
	}
	else
		CLIPLOG("clip: this video has no sound");
	return ct_clip_video_finish(video, Text(env, path).c_str(), end_us) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL FN(videoFree)(JNIEnv *, jobject, jlong v) { ct_clip_video_free(VideoOf(v)); }

} // extern "C"
