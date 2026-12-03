// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What the settings need of the shared core (net.gamernova.controltogether.SettingsNative, from
// ctroom.h's "the settings' servers…"): the servers' addresses, one's own servers while hosting,
// Recent sessions' quiet look, playing with the controller only, the Spotify Jam, and another app's
// sound as the room's music.

#include <jni.h>

#include <cstdlib>
#include <cstring>
#include <string>

#include "ctmobile.h"

namespace ctjni {
ct_session *SessionOf(jlong h);
ct_host *HostOfHandle(jlong h);
ct_music *MusicOf(jlong h);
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

/** The look's way to the meeting point: the poster's httpPost(url, body, timeoutMs) on the calling thread. */
struct Poster
{
	JNIEnv *env;
	jobject poster;
	jmethodID post;
};

int Post(void *user, void *answer, const char *url, const char *body, uint32_t timeout_ms)
{
	auto *p = static_cast<Poster *>(user);
	JNIEnv *env = p->env;
	jstring u = env->NewStringUTF(url);
	jstring b = env->NewStringUTF(body);
	auto reply = static_cast<jbyteArray>(env->CallObjectMethod(p->poster, p->post, u, b, static_cast<jint>(timeout_ms)));
	env->DeleteLocalRef(u);
	env->DeleteLocalRef(b);
	if(env->ExceptionCheck())
	{
		env->ExceptionClear();
		return 0;
	}
	if(!reply)
		return 0;
	// "status\nbody", as the session's own
	const jsize n = env->GetArrayLength(reply);
	std::string text(static_cast<size_t>(n), '\0');
	if(n)
		env->GetByteArrayRegion(reply, 0, n, reinterpret_cast<jbyte *>(&text[0]));
	env->DeleteLocalRef(reply);
	const size_t nl = text.find('\n');
	const int status = std::atoi(text.substr(0, nl).c_str());
	const std::string content = nl == std::string::npos ? std::string() : text.substr(nl + 1);
	ct_http_answer(answer, status, content.data(), content.size());
	return 1;
}

} // namespace

#define FN(name) Java_net_gamernova_controltogether_SettingsNative_##name

extern "C" {

/** The address a setting stands for ("" when switched off), or null when it is no address of that kind. */
JNIEXPORT jstring JNICALL FN(serverUrl)(JNIEnv *env, jobject, jint kind, jstring setting)
{
	char url[512];
	if(!ct_server_url(kind, Str(env, setting).c_str(), url, sizeof(url)))
		return nullptr;
	return env->NewStringUTF(url);
}

JNIEXPORT jboolean JNICALL FN(hostSetServers)(JNIEnv *env, jobject, jlong host, jstring meet, jstring rooms, jstring page)
{
	ct_host *h = ctjni::HostOfHandle(host);
	if(!h)
		return JNI_FALSE;
	return ct_host_set_servers(h, Str(env, meet).c_str(), Str(env, rooms).c_str(), Str(env, page).c_str()) ? JNI_TRUE : JNI_FALSE;
}

/** 1 open now, 2 not open right now, 0 unknown; blocks while it asks (not on the main thread). */
JNIEXPORT jint JNICALL FN(recentLook)(JNIEnv *env, jobject, jstring invite, jobject poster)
{
	if(!poster)
		return 0;
	jclass c = env->GetObjectClass(poster);
	Poster p{ env, poster, env->GetMethodID(c, "httpPost", "(Ljava/lang/String;Ljava/lang/String;I)[B") };
	env->DeleteLocalRef(c);
	if(!p.post)
	{
		if(env->ExceptionCheck())
			env->ExceptionClear();
		return 0;
	}
	ct_callbacks cb{};
	cb.user = &p;
	cb.http_post = Post;
	return ct_recent_look(Str(env, invite).c_str(), &cb);
}

JNIEXPORT void JNICALL FN(setControllerOnly)(JNIEnv *, jobject, jlong session, jboolean on)
{
	ct_session_set_controller_only(ctjni::SessionOf(session), on ? 1 : 0);
}

JNIEXPORT jint JNICALL FN(protocolVersion)(JNIEnv *, jobject)
{
	return ct_protocol_version();
}

JNIEXPORT jboolean JNICALL FN(jamCheck)(JNIEnv *env, jobject, jstring link)
{
	return ct_jam_check(Str(env, link).c_str()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL FN(hostSetJam)(JNIEnv *env, jobject, jlong host, jstring link)
{
	ct_host *h = ctjni::HostOfHandle(host);
	return h && ct_host_set_jam(h, Str(env, link).c_str()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL FN(musicProgram)(JNIEnv *env, jobject, jlong music, jstring title, jstring artist)
{
	ct_music_program(ctjni::MusicOf(music), Str(env, title).c_str(), Str(env, artist).c_str());
}

JNIEXPORT void JNICALL FN(musicProgramFeed)(JNIEnv *env, jobject, jlong music, jshortArray pcm, jint frames, jint channels, jint rate)
{
	ct_music *m = ctjni::MusicOf(music);
	if(!m || !pcm || frames <= 0)
		return;
	jshort *p = env->GetShortArrayElements(pcm, nullptr);
	ct_music_program_feed(m, p, static_cast<size_t>(frames), channels, rate);
	env->ReleaseShortArrayElements(pcm, p, JNI_ABORT);
}

} // extern "C"
