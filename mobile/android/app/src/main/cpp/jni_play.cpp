// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What the desktop's settings do to a session, for the Android app (net.gamernova.controltogether
// .PlayNative), from the shared core's ctplay.h: the controller with the touchpad's fingers, the D-pad
// as a touchpad, the microphone's level and the voice chat's mark, the speaker test's chime, and
// leaving a friend's room with its console put to rest.

#include <jni.h>

#include <algorithm>
#include <vector>

#include "ctmobile.h"

namespace ctjni {
ct_session *SessionOf(jlong h);
ct_console *ConsoleOf(jlong h);
ct_gc *GcOf(jlong h);
int GcKindOf(jlong h);
void Resting(jlong h);
}

namespace {

/** [buttons, l2, r2, lx, ly, rx, ry, id0, x0, y0, id1, x1, y1] */
constexpr jsize kPadInts = 13;

ct_pad PadOf(JNIEnv *env, jintArray a)
{
	ct_pad p{};
	jint v[kPadInts] = {};
	if(!a || env->GetArrayLength(a) < kPadInts)
		return p;
	env->GetIntArrayRegion(a, 0, kPadInts, v);
	auto axis = [](jint x) { return static_cast<int16_t>(std::clamp(static_cast<int>(x), -32768, 32767)); };
	p.buttons = static_cast<uint32_t>(v[0]);
	p.l2 = static_cast<uint8_t>(std::clamp(static_cast<int>(v[1]), 0, 255));
	p.r2 = static_cast<uint8_t>(std::clamp(static_cast<int>(v[2]), 0, 255));
	p.left_x = axis(v[3]);
	p.left_y = axis(v[4]);
	p.right_x = axis(v[5]);
	p.right_y = axis(v[6]);
	for(int i = 0; i < 2; i++)
	{
		p.touch_id[i] = static_cast<uint8_t>(std::clamp(static_cast<int>(v[7 + 3 * i]), 0, 128));
		p.touch_x[i] = static_cast<uint16_t>(std::clamp(static_cast<int>(v[8 + 3 * i]), 0, 1920));
		p.touch_y[i] = static_cast<uint16_t>(std::clamp(static_cast<int>(v[9 + 3 * i]), 0, 1079));
	}
	return p;
}

void PadInto(JNIEnv *env, const ct_pad &p, jintArray a)
{
	if(!a || env->GetArrayLength(a) < kPadInts)
		return;
	const jint v[kPadInts] = { static_cast<jint>(p.buttons), p.l2, p.r2, p.left_x, p.left_y, p.right_x, p.right_y,
		p.touch_id[0], p.touch_x[0], p.touch_y[0], p.touch_id[1], p.touch_x[1], p.touch_y[1] };
	env->SetIntArrayRegion(a, 0, kPadInts, v);
}

std::vector<int16_t> Samples(JNIEnv *env, jshortArray pcm, jint count)
{
	std::vector<int16_t> out;
	if(!pcm || count <= 0)
		return out;
	const jsize n = std::min(count, env->GetArrayLength(pcm));
	out.resize(static_cast<size_t>(n));
	env->GetShortArrayRegion(pcm, 0, n, reinterpret_cast<jshort *>(out.data()));
	return out;
}

} // namespace

#define PLAY(name) Java_net_gamernova_controltogether_PlayNative_##name

extern "C" {

/** The controller in hand, the touchpad's fingers too, to whatever the handle plays. */
JNIEXPORT void JNICALL PLAY(setPad)(JNIEnv *env, jobject, jlong h, jintArray pad)
{
	const ct_pad p = PadOf(env, pad);
	if(ct_gc *gc = ctjni::GcOf(h))
		ct_gc_set_pad(gc, &p, ctjni::GcKindOf(h));
	else if(ct_console *c = ctjni::ConsoleOf(h))
		ct_console_set_pad(c, &p);
	else if(ct_session *s = ctjni::SessionOf(h))
		ct_session_set_pad(s, &p);
}

// ---- Touchpad from the D-pad

JNIEXPORT jlong JNICALL PLAY(dpadNew)(JNIEnv *, jobject) { return reinterpret_cast<jlong>(ct_dpad_touch_new()); }
JNIEXPORT void JNICALL PLAY(dpadFree)(JNIEnv *, jobject, jlong t) { ct_dpad_touch_free(reinterpret_cast<ct_dpad_touch *>(t)); }
JNIEXPORT void JNICALL PLAY(dpadSetup)(JNIEnv *, jobject, jlong t, jboolean on, jint step, jint buttons)
{
	ct_dpad_touch_setup(reinterpret_cast<ct_dpad_touch *>(t), on ? 1 : 0, step, static_cast<uint32_t>(buttons));
}
JNIEXPORT void JNICALL PLAY(dpadReset)(JNIEnv *, jobject, jlong t) { ct_dpad_touch_reset(reinterpret_cast<ct_dpad_touch *>(t)); }
JNIEXPORT jboolean JNICALL PLAY(dpadSwiping)(JNIEnv *, jobject, jlong t)
{
	return ct_dpad_touch_swiping(reinterpret_cast<ct_dpad_touch *>(t)) ? JNI_TRUE : JNI_FALSE;
}
/** The pad (13 ints, as setPad) changed in place; true while it changes by itself (again in 10 ms). */
JNIEXPORT jboolean JNICALL PLAY(dpadApply)(JNIEnv *env, jobject, jlong t, jintArray pad, jlong now)
{
	ct_pad p = PadOf(env, pad);
	const int busy = ct_dpad_touch_apply(reinterpret_cast<ct_dpad_touch *>(t), &p, static_cast<uint64_t>(now));
	PadInto(env, p, pad);
	return busy ? JNI_TRUE : JNI_FALSE;
}

// ---- Voice: the tests

JNIEXPORT jint JNICALL PLAY(micLevel)(JNIEnv *env, jobject, jshortArray pcm, jint count)
{
	const std::vector<int16_t> s = Samples(env, pcm, count);
	return ct_mic_level(s.data(), s.size());
}
JNIEXPORT jint JNICALL PLAY(micGate)(JNIEnv *, jobject) { return ct_mic_gate(); }
/** The speaker test's chime: 48 kHz stereo, interleaved. */
JNIEXPORT jshortArray JNICALL PLAY(chime)(JNIEnv *env, jobject)
{
	const size_t frames = ct_test_chime(nullptr, 0);
	std::vector<int16_t> out(frames * 2);
	ct_test_chime(out.data(), frames);
	jshortArray a = env->NewShortArray(static_cast<jsize>(out.size()));
	env->SetShortArrayRegion(a, 0, static_cast<jsize>(out.size()), reinterpret_cast<const jshort *>(out.data()));
	return a;
}

// ---- leaving a friend's room

/** The next free() of this guest's handle asks the host to put its console to rest (where it lets us). */
JNIEXPORT void JNICALL PLAY(restOnLeave)(JNIEnv *, jobject, jlong h) { ctjni::Resting(h); }

} // extern "C"
