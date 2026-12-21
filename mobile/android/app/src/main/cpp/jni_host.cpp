// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Hosting from the Android app beyond sharing itself (net.gamernova.controltogether.HostNative),
// from the shared core's ctroom.h: one at a time as the desktop's Who plays, each their own
// controller on a game computer, its modes for friends, the chat's reactions, read marks and
// deleting, the statistics of each guest, and a supporter's room link.

#include <jni.h>

#include <string>

#include "ctmobile.h"

namespace ctjni {
ct_host *HostOfHandle(jlong h);
}

namespace {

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

jbyteArray Bytes(JNIEnv *env, const std::string &text)
{
	const jsize n = static_cast<jsize>(text.size());
	jbyteArray a = env->NewByteArray(n);
	if(n)
		env->SetByteArrayRegion(a, 0, n, reinterpret_cast<const jbyte *>(text.data()));
	return a;
}

/** A size_t (char *, size_t) call of the core into a string, as long as it needs. */
template<typename F>
std::string Sized(F f)
{
	std::string out(4096, '\0');
	size_t need = f(&out[0], out.size());
	if(need > out.size())
	{
		out.assign(need, '\0');
		need = f(&out[0], out.size());
	}
	out.resize(need ? need - 1 : 0);
	return out;
}

ct_host *H(jlong h) { return ctjni::HostOfHandle(h); }

} // namespace

#define FN(name) Java_net_gamernova_controltogether_HostNative_##name

extern "C" {

// ---- one at a time

JNIEXPORT void JNICALL FN(turnPolicy)(JNIEnv *, jobject, jlong h, jint policy) { ct_host_set_turn_policy(H(h), policy); }
JNIEXPORT void JNICALL FN(giveControl)(JNIEnv *, jobject, jlong h, jint slot) { ct_host_give_control(H(h), slot); }
JNIEXPORT void JNICALL FN(mayPass)(JNIEnv *, jobject, jlong h, jboolean on) { ct_host_set_may_pass(H(h), on ? 1 : 0); }
JNIEXPORT void JNICALL FN(turnMinutes)(JNIEnv *, jobject, jlong h, jint minutes) { ct_host_set_turn_minutes(H(h), minutes); }
JNIEXPORT void JNICALL FN(hostTakesTurns)(JNIEnv *, jobject, jlong h, jboolean on) { ct_host_set_host_takes_turns(H(h), on ? 1 : 0); }
JNIEXPORT void JNICALL FN(skipAbsent)(JNIEnv *, jobject, jlong h, jboolean on) { ct_host_set_skip_absent(H(h), on ? 1 : 0); }
JNIEXPORT void JNICALL FN(pauseTurns)(JNIEnv *, jobject, jlong h, jboolean on) { ct_host_pause_turns(H(h), on ? 1 : 0); }
JNIEXPORT void JNICALL FN(nextTurn)(JNIEnv *, jobject, jlong h) { ct_host_next_turn(H(h)); }
JNIEXPORT void JNICALL FN(extendTurn)(JNIEnv *, jobject, jlong h, jint minutes) { ct_host_extend_turn(H(h), minutes); }
JNIEXPORT void JNICALL FN(moveInTurns)(JNIEnv *, jobject, jlong h, jint slot, jint delta) { ct_host_move_in_turns(H(h), slot, delta); }

// ---- each their own controller, a game computer's modes

JNIEXPORT void JNICALL FN(playerNumber)(JNIEnv *, jobject, jlong h, jint slot, jint number) { ct_host_set_player_number(H(h), slot, number); }
JNIEXPORT void JNICALL FN(guestsSwitchModes)(JNIEnv *, jobject, jlong h, jboolean on) { ct_host_set_guests_switch_modes(H(h), on ? 1 : 0); }

// ---- the chat

JNIEXPORT void JNICALL FN(react)(JNIEnv *env, jobject, jlong h, jint seq, jbyteArray emoji, jboolean on)
{
	ct_host_react(H(h), static_cast<uint32_t>(seq), Text(env, emoji).c_str(), on ? 1 : 0);
}

JNIEXPORT void JNICALL FN(chatDelete)(JNIEnv *, jobject, jlong h, jint seq) { ct_host_chat_delete(H(h), static_cast<uint32_t>(seq)); }

// ---- emotes: ours, and the controller's wheel on the console's or game computer's pad while shared

JNIEXPORT jboolean JNICALL FN(emote)(JNIEnv *env, jobject, jlong h, jbyteArray pack, jint index)
{
	return ct_host_emote(H(h), Text(env, pack).c_str(), index) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL FN(setEmotes)(JNIEnv *env, jobject, jlong h, jbyteArray packs, jbyteArray pack, jboolean wheel)
{
	ct_host_set_emotes(H(h), Text(env, packs).c_str(), Text(env, pack).c_str(), wheel ? 1 : 0);
}
JNIEXPORT void JNICALL FN(chatRead)(JNIEnv *, jobject, jlong h, jint seq) { ct_host_chat_read(H(h), static_cast<uint32_t>(seq)); }

// ---- the statistics of each guest

JNIEXPORT jbyteArray JNICALL FN(guestStats)(JNIEnv *env, jobject, jlong h, jint items)
{
	return Bytes(env, Sized([&](char *out, size_t size) { return ct_host_guest_stats_json(H(h), static_cast<uint32_t>(items), out, size); }));
}

JNIEXPORT jbyteArray JNICALL FN(guestStatsItems)(JNIEnv *env, jobject)
{
	return Bytes(env, Sized([&](char *out, size_t size) { return ct_guest_stats_items(out, size); }));
}

// ---- the room link

JNIEXPORT void JNICALL FN(roomLink)(JNIEnv *env, jobject, jlong h, jbyteArray name, jbyteArray spelling)
{
	ct_host_set_room_link(H(h), Text(env, name).c_str(), Text(env, spelling).c_str());
}

JNIEXPORT jbyteArray JNICALL FN(roomLinkName)(JNIEnv *env, jobject, jbyteArray text)
{
	const std::string t = Text(env, text);
	return Bytes(env, Sized([&](char *out, size_t size) { return ct_room_link_name(t.c_str(), out, size); }));
}

JNIEXPORT jbyteArray JNICALL FN(roomLinkUrl)(JNIEnv *env, jobject, jbyteArray name)
{
	const std::string n = Text(env, name);
	return Bytes(env, Sized([&](char *out, size_t size) { return ct_room_link_url(n.c_str(), out, size); }));
}

JNIEXPORT jbyteArray JNICALL FN(roomLinksServer)(JNIEnv *env, jobject)
{
	return Bytes(env, Sized([&](char *out, size_t size) { return ct_room_links_server(out, size); }));
}

// ---- a streamer's viewer queue (docs/viewer-queue.md), and the player menu's webcam and chat

JNIEXPORT void JNICALL FN(queueOn)(JNIEnv *, jobject, jlong h, jboolean on) { ct_host_queue_on(H(h), on ? 1 : 0); }
JNIEXPORT void JNICALL FN(queueSet)(JNIEnv *env, jobject, jlong h, jbyteArray json) { ct_host_queue_set(H(h), Text(env, json).c_str()); }
JNIEXPORT void JNICALL FN(queueRoundOver)(JNIEnv *, jobject, jlong h) { ct_host_queue_round_over(H(h)); }
JNIEXPORT void JNICALL FN(queueKeepRound)(JNIEnv *, jobject, jlong h) { ct_host_queue_keep_round(H(h)); }
JNIEXPORT void JNICALL FN(queueRemove)(JNIEnv *env, jobject, jlong h, jbyteArray entry) { ct_host_queue_remove(H(h), Text(env, entry).c_str()); }
JNIEXPORT void JNICALL FN(queueOwn)(JNIEnv *env, jobject, jlong h, jbyteArray entry, jint which, jboolean on)
{
	ct_host_queue_own(H(h), Text(env, entry).c_str(), which, on ? 1 : 0);
}
/** A guest runs the viewer queue for their stream (ct_host_queue_manager): its slot, 0 takes it back. */
JNIEXPORT void JNICALL FN(queueManager)(JNIEnv *, jobject, jlong h, jint slot) { ct_host_queue_manager(H(h), slot); }
JNIEXPORT void JNICALL FN(camBlocked)(JNIEnv *, jobject, jlong h, jint slot, jboolean blocked) { ct_host_set_cam_blocked(H(h), slot, blocked ? 1 : 0); }
JNIEXPORT void JNICALL FN(chatBlocked)(JNIEnv *, jobject, jlong h, jint slot, jboolean blocked) { ct_host_set_chat_blocked(H(h), slot, blocked ? 1 : 0); }

} // extern "C"
