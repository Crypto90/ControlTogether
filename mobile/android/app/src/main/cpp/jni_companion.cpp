// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion in the Android app (net.gamernova.controltogether.CompanionNative), over the core's
// ctcompanion.h: texts go as UTF-8 bytes (NewStringUTF takes no emoji), the core's calls to the
// listener in Kotlin on the companion's own thread.

#include <jni.h>

#include <android/log.h>

#include <cstdlib>
#include <string>

#include "ctcompanion.h"

namespace ctjni {
JNIEnv *ThreadEnv();
}

namespace {

struct Companion
{
	jobject listener = nullptr; // global
	jmethodID http_post = nullptr, on_state = nullptr, on_keep = nullptr, on_seen = nullptr, on_act = nullptr;
	ct_companion *companion = nullptr;
};

Companion *Of(jlong h) { return reinterpret_cast<Companion *>(h); }
ct_companion *CoreOf(jlong h) { return h ? Of(h)->companion : nullptr; }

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

jbyteArray Bytes(JNIEnv *env, const char *text)
{
	const std::string s = text ? text : "";
	jbyteArray a = env->NewByteArray(static_cast<jsize>(s.size()));
	if(a)
		env->SetByteArrayRegion(a, 0, static_cast<jsize>(s.size()), reinterpret_cast<const jbyte *>(s.data()));
	return a;
}

void Clear(JNIEnv *env)
{
	if(env->ExceptionCheck())
	{
		env->ExceptionDescribe();
		env->ExceptionClear();
	}
}

int HttpPost(void *user, void *answer, const char *url, const char *body, uint32_t timeout_ms)
{
	auto *c = static_cast<Companion *>(user);
	JNIEnv *env = ctjni::ThreadEnv();
	if(!env)
		return 0;
	jstring u = env->NewStringUTF(url);
	jstring b = env->NewStringUTF(body);
	auto reply = static_cast<jbyteArray>(env->CallObjectMethod(c->listener, c->http_post, u, b, static_cast<jint>(timeout_ms)));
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
	const std::string text = Text(env, reply);
	env->DeleteLocalRef(reply);
	const size_t nl = text.find('\n');
	const int status = std::atoi(text.substr(0, nl).c_str());
	const std::string content = nl == std::string::npos ? std::string() : text.substr(nl + 1);
	ct_http_answer(answer, status, content.data(), content.size());
	return 1;
}

void Say(Companion *c, jmethodID method, const char *text)
{
	JNIEnv *env = ctjni::ThreadEnv();
	if(!env)
		return;
	jbyteArray a = Bytes(env, text);
	env->CallVoidMethod(c->listener, method, a);
	Clear(env);
	env->DeleteLocalRef(a);
}

void OnState(void *user, const char *json) { auto *c = static_cast<Companion *>(user); Say(c, c->on_state, json); }
void OnKeep(void *user, const char *kept) { auto *c = static_cast<Companion *>(user); Say(c, c->on_keep, kept); }
void OnSeen(void *user, const char *what) { auto *c = static_cast<Companion *>(user); Say(c, c->on_seen, what); }

void OnAct(void *user, uint64_t press, const char *what, const char *with)
{
	auto *c = static_cast<Companion *>(user);
	JNIEnv *env = ctjni::ThreadEnv();
	if(!env)
		return;
	jbyteArray w = Bytes(env, what), x = Bytes(env, with);
	env->CallVoidMethod(c->listener, c->on_act, static_cast<jlong>(press), w, x);
	Clear(env);
	env->DeleteLocalRef(w);
	env->DeleteLocalRef(x);
}

void OnLog(void *, const char *text) { __android_log_print(ANDROID_LOG_INFO, "ControlTogether", "companion: %s", text); }

} // namespace

#define FN(name) Java_net_gamernova_controltogether_CompanionNative_##name

extern "C" {

JNIEXPORT jlong JNICALL FN(create)(JNIEnv *env, jobject, jbyteArray kept, jboolean on, jobject listener)
{
	auto *c = new Companion;
	c->listener = env->NewGlobalRef(listener);
	jclass k = env->GetObjectClass(listener);
	c->http_post = env->GetMethodID(k, "httpPost", "(Ljava/lang/String;Ljava/lang/String;I)[B");
	c->on_state = env->GetMethodID(k, "onState", "([B)V");
	c->on_keep = env->GetMethodID(k, "onKeep", "([B)V");
	c->on_seen = env->GetMethodID(k, "onSeen", "([B)V");
	c->on_act = env->GetMethodID(k, "onAct", "(J[B[B)V");
	env->DeleteLocalRef(k);
	ct_companion_callbacks cb{};
	cb.user = c;
	cb.http_post = HttpPost;
	cb.state = OnState;
	cb.keep = OnKeep;
	cb.seen = OnSeen;
	cb.act = OnAct;
	cb.log = OnLog;
	c->companion = ct_companion_new(Text(env, kept).c_str(), on ? 1 : 0, &cb);
	return reinterpret_cast<jlong>(c);
}

JNIEXPORT void JNICALL FN(setOn)(JNIEnv *, jobject, jlong h, jboolean on) { ct_companion_set_on(CoreOf(h), on ? 1 : 0); }

JNIEXPORT void JNICALL FN(network)(JNIEnv *env, jobject, jlong h, jboolean use_meet, jstring stun, jstring meet, jstring page)
{
	ct_companion_network(CoreOf(h), use_meet ? 1 : 0, Str(env, stun).c_str(), Str(env, meet).c_str(), Str(env, page).c_str());
}

JNIEXPORT void JNICALL FN(page)(JNIEnv *env, jobject, jlong h, jbyteArray json) { ct_companion_page(CoreOf(h), Text(env, json).c_str()); }
JNIEXPORT void JNICALL FN(look)(JNIEnv *env, jobject, jlong h, jbyteArray json) { ct_companion_look(CoreOf(h), Text(env, json).c_str()); }

JNIEXPORT void JNICALL FN(picture)(JNIEnv *env, jobject, jlong h, jstring see, jstring name, jbyteArray data)
{
	ct_companion_picture(CoreOf(h), Str(env, see).c_str(), Str(env, name).c_str(), Text(env, data).c_str());
}

JNIEXPORT void JNICALL FN(done)(JNIEnv *env, jobject, jlong h, jlong press, jbyteArray error)
{
	ct_companion_done(CoreOf(h), static_cast<uint64_t>(press), Text(env, error).c_str());
}

} // extern "C"
