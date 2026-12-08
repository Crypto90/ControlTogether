// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// One's own console and game computer for the Android app (net.gamernova.controltogether.OwnNative),
// from the shared core's ctown.h: the console's stream quality and microphone, registering it
// through PSN, waking it and playing once it is up; a game computer's quality, what it shares,
// waking it, its microphone, Steam's games, its update, several controllers each its own player.

#include <jni.h>

#include <algorithm>
#include <string>
#include <vector>

#include "ctmobile.h"

namespace ctjni {
ct_console *ConsoleOf(jlong h);
ct_gc *GcOf(jlong h);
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

/** Text that may hold any letters (names of games and windows): as UTF-8 bytes, which Java's modified UTF-8 may refuse. */
jbyteArray Bytes(JNIEnv *env, const std::string &text)
{
	const jsize n = static_cast<jsize>(text.size());
	jbyteArray a = env->NewByteArray(n);
	if(n)
		env->SetByteArrayRegion(a, 0, n, reinterpret_cast<const jbyte *>(text.data()));
	return a;
}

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

} // namespace

#define FN(name) Java_net_gamernova_controltogether_OwnNative_##name

extern "C" {

// ---- one's own PS5 or PS4

JNIEXPORT void JNICALL FN(consoleBitrate)(JNIEnv *, jobject, jlong h, jint kbps) { ct_console_set_bitrate(ctjni::ConsoleOf(h), kbps); }
JNIEXPORT void JNICALL FN(consoleWakeFirst)(JNIEnv *, jobject, jlong h) { ct_console_wake_first(ctjni::ConsoleOf(h)); }
JNIEXPORT void JNICALL FN(consoleLink)(JNIEnv *, jobject, jlong h, jint loss_percent, jboolean fresh)
{
	ct_console_set_link(ctjni::ConsoleOf(h), loss_percent, fresh ? 1 : 0);
}

JNIEXPORT void JNICALL FN(consoleSetMic)(JNIEnv *, jobject, jlong h, jboolean open, jboolean muted)
{
	ct_console_set_mic(ctjni::ConsoleOf(h), open ? 1 : 0, muted ? 1 : 0);
}

JNIEXPORT void JNICALL FN(consoleMic)(JNIEnv *env, jobject, jlong h, jshortArray pcm, jint count, jint rate)
{
	ct_console *c = ctjni::ConsoleOf(h);
	if(!c || !pcm)
		return;
	jshort *p = env->GetShortArrayElements(pcm, nullptr);
	ct_console_mic(c, p, static_cast<size_t>(std::max(0, static_cast<int>(count))), rate);
	env->ReleaseShortArrayElements(pcm, p, JNI_ABORT);
}

/** Registering through PSN, without the PIN: the registration as JSON, or "!" and why. Blocking, up to a minute. */
JNIEXPORT jstring JNICALL FN(consoleRegisterPsn)(JNIEnv *env, jobject, jstring token, jstring account, jstring duid, jboolean ps5,
	jstring name)
{
	char out[1024] = "", why[512] = "";
	if(!ct_console_register_psn(Str(env, token).c_str(), Str(env, account).c_str(), Str(env, duid).c_str(), ps5 ? 1 : 0,
			Str(env, name).c_str(), out, sizeof(out), why, sizeof(why)))
		return env->NewStringUTF((std::string("!") + why).c_str());
	return env->NewStringUTF(out);
}

// ---- one's own game computer

JNIEXPORT void JNICALL FN(gcQuality)(JNIEnv *, jobject, jlong h, jint kbps, jint codecs, jboolean hdr, jboolean match)
{
	ct_gc_set_quality(ctjni::GcOf(h), kbps, static_cast<uint32_t>(codecs), hdr ? 1 : 0, match ? 1 : 0);
}

/* While playing (the stream menu's Bit rate): a game computer of 1.0.0 or newer takes it at once (ctown.h). */
JNIEXPORT jboolean JNICALL FN(gcBitrate)(JNIEnv *, jobject, jlong h, jint kbps)
{
	return ct_gc_set_bitrate(ctjni::GcOf(h), kbps) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL FN(gcTarget)(JNIEnv *env, jobject, jlong h, jbyteArray json) { ct_gc_set_target(ctjni::GcOf(h), Text(env, json).c_str()); }
JNIEXPORT void JNICALL FN(gcWake)(JNIEnv *env, jobject, jlong h, jstring macs) { ct_gc_set_wake(ctjni::GcOf(h), Str(env, macs).c_str()); }
JNIEXPORT void JNICALL FN(gcPlayers)(JNIEnv *, jobject, jlong h, jint pads) { ct_gc_set_players(ctjni::GcOf(h), pads); }

/** Several controllers: seven numbers each (buttons, l2, r2, lx, ly, rx, ry) and the kind of each. */
JNIEXPORT void JNICALL FN(gcPads)(JNIEnv *env, jobject, jlong h, jintArray states, jintArray kinds)
{
	ct_gc *gc = ctjni::GcOf(h);
	if(!gc || !states || !kinds)
		return;
	const jsize n = std::min(env->GetArrayLength(states) / 7, env->GetArrayLength(kinds));
	if(n <= 0)
		return;
	std::vector<jint> s(static_cast<size_t>(n) * 7), k(static_cast<size_t>(n));
	env->GetIntArrayRegion(states, 0, n * 7, s.data());
	env->GetIntArrayRegion(kinds, 0, n, k.data());
	std::vector<ct_pad> pads(static_cast<size_t>(n));
	std::vector<int> kind_list(static_cast<size_t>(n));
	auto axis = [](jint v) { return static_cast<int16_t>(std::max(-32768, std::min(32767, static_cast<int>(v)))); };
	auto trigger = [](jint v) { return static_cast<uint8_t>(std::max(0, std::min(255, static_cast<int>(v)))); };
	for(jsize i = 0; i < n; i++)
	{
		const jint *v = &s[static_cast<size_t>(i) * 7];
		pads[i].buttons = static_cast<uint32_t>(v[0]);
		pads[i].l2 = trigger(v[1]);
		pads[i].r2 = trigger(v[2]);
		pads[i].left_x = axis(v[3]);
		pads[i].left_y = axis(v[4]);
		pads[i].right_x = axis(v[5]);
		pads[i].right_y = axis(v[6]);
		kind_list[i] = k[static_cast<size_t>(i)];
	}
	ct_gc_set_pads(gc, pads.data(), kind_list.data(), pads.size());
}

JNIEXPORT jint JNICALL FN(gcFeatures)(JNIEnv *, jobject, jlong h) { return static_cast<jint>(ct_gc_features(ctjni::GcOf(h))); }
JNIEXPORT jboolean JNICALL FN(gcTakesMic)(JNIEnv *, jobject, jlong h) { return ct_gc_takes_mic(ctjni::GcOf(h)) ? JNI_TRUE : JNI_FALSE; }

JNIEXPORT void JNICALL FN(gcSetMic)(JNIEnv *, jobject, jlong h, jboolean open, jboolean muted)
{
	ct_gc_set_mic(ctjni::GcOf(h), open ? 1 : 0, muted ? 1 : 0);
}

JNIEXPORT void JNICALL FN(gcMic)(JNIEnv *env, jobject, jlong h, jshortArray pcm, jint count, jint rate)
{
	ct_gc *gc = ctjni::GcOf(h);
	if(!gc || !pcm)
		return;
	jshort *p = env->GetShortArrayElements(pcm, nullptr);
	ct_gc_mic(gc, p, static_cast<size_t>(std::max(0, static_cast<int>(count))), rate);
	env->ReleaseShortArrayElements(pcm, p, JNI_ABORT);
}

JNIEXPORT jboolean JNICALL FN(gcListGames)(JNIEnv *, jobject, jlong h) { return ct_gc_list_games(ctjni::GcOf(h)) ? JNI_TRUE : JNI_FALSE; }

JNIEXPORT jboolean JNICALL FN(gcLaunch)(JNIEnv *, jobject, jlong h, jint appid)
{
	return ct_gc_launch(ctjni::GcOf(h), static_cast<uint32_t>(appid)) ? JNI_TRUE : JNI_FALSE;
}

/** What it can share: a JSON array (UTF-8), or "!" and why. Blocking. */
JNIEXPORT jbyteArray JNICALL FN(gcTargets)(JNIEnv *env, jobject, jstring address, jstring app_id, jstring pairing)
{
	std::vector<char> out(32768);
	char why[256] = "";
	if(!ct_gc_targets(Str(env, address).c_str(), Str(env, app_id).c_str(), Str(env, pairing).c_str(), 3000, out.data(), out.size(), why,
			sizeof(why)))
		return Bytes(env, std::string("!") + why);
	return Bytes(env, out.data());
}

/** Its update: "answer\ntext" (1 it will, 2 with the app there, 3 it cannot, 0 no answer, -1 not paired). Blocking. */
JNIEXPORT jbyteArray JNICALL FN(gcUpdate)(JNIEnv *env, jobject, jstring address, jstring app_id, jstring pairing)
{
	char text[512] = "";
	const int answer = ct_gc_update(Str(env, address).c_str(), Str(env, app_id).c_str(), Str(env, pairing).c_str(), text, sizeof(text));
	return Bytes(env, std::to_string(answer) + "\n" + text);
}

} // extern "C"
