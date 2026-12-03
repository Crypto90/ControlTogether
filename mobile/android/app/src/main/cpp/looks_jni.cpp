// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The stream scenes' looks in the Android app (net.gamernova.controltogether.LooksNative), over the
// core's ctlooks.h: a pack checked and installed from a file (the app downloads it there, so that up
// to 40 MB never pass through the Java heap), the installed looks listed, one removed, and which
// looks this installation holds a proof of. Answers in JSON come back as UTF-8 bytes.

#include <jni.h>

#include <cstdio>
#include <string>
#include <vector>

#include "ctlooks.h"

namespace {

std::string Str(JNIEnv *env, jstring s)
{
	if(!s)
		return std::string();
	const char *c = env->GetStringUTFChars(s, nullptr);
	std::string out = c ? c : "";
	if(c)
		env->ReleaseStringUTFChars(s, c);
	return out;
}

jbyteArray Bytes(JNIEnv *env, const std::string &s)
{
	jbyteArray a = env->NewByteArray(static_cast<jsize>(s.size()));
	if(a)
		env->SetByteArrayRegion(a, 0, static_cast<jsize>(s.size()), reinterpret_cast<const jbyte *>(s.data()));
	return a;
}

/** A JSON string of `s` (UTF-8 as it is, control characters escaped). */
std::string Quote(const std::string &s)
{
	std::string out = "\"";
	for(const unsigned char c : s)
	{
		if(c == '"' || c == '\\')
		{
			out += '\\';
			out += static_cast<char>(c);
		}
		else if(c < 0x20)
		{
			char buf[8];
			snprintf(buf, sizeof(buf), "\\u%04x", c);
			out += buf;
		}
		else
			out += static_cast<char>(c);
	}
	return out + "\"";
}

bool ReadFile(const std::string &path, std::vector<uint8_t> &out)
{
	FILE *f = fopen(path.c_str(), "rb");
	if(!f)
		return false;
	uint8_t buf[64 * 1024];
	size_t n;
	bool ok = true;
	while((n = fread(buf, 1, sizeof(buf), f)) > 0)
	{
		if(out.size() + n > CT_LOOK_MAX_PACK)
		{
			ok = false;
			break;
		}
		out.insert(out.end(), buf, buf + n);
	}
	fclose(f);
	return ok;
}

} // namespace

extern "C" {

/** {"ok":true,"meta":{…}} or {"ok":false,"error":"…"} in the desktop's words. */
JNIEXPORT jbyteArray JNICALL Java_net_gamernova_controltogether_LooksNative_installPath(JNIEnv *env, jobject, jstring path,
	jstring folder, jstring expect)
{
	std::vector<uint8_t> pack;
	if(!ReadFile(Str(env, path), pack))
		return Bytes(env, "{\"ok\":false,\"error\":" + Quote(pack.empty() ? "The file could not be opened." : "This file is too large to be a pack.") + "}");
	const std::string want = Str(env, expect);
	std::vector<char> meta(512 * 1024);
	char error[512] = "";
	const int ok = ct_look_install(pack.data(), pack.size(), Str(env, folder).c_str(), want.empty() ? nullptr : want.c_str(),
		meta.data(), meta.size(), error, sizeof(error));
	if(!ok)
		return Bytes(env, "{\"ok\":false,\"error\":" + Quote(error[0] ? error : "It is not a look.") + "}");
	return Bytes(env, std::string("{\"ok\":true,\"meta\":") + (meta[0] ? meta.data() : "{}") + "}");
}

/** {id: meta} of every look installed in `folder`. */
JNIEXPORT jbyteArray JNICALL Java_net_gamernova_controltogether_LooksNative_installed(JNIEnv *env, jobject, jstring folder)
{
	const std::string dir = Str(env, folder);
	const size_t need = ct_looks_installed(dir.c_str(), nullptr, 0);
	std::vector<char> out(need + 1);
	if(ct_looks_installed(dir.c_str(), out.data(), out.size()) != need || !out[0])
		return Bytes(env, "{}");
	return Bytes(env, std::string(out.data()));
}

JNIEXPORT jboolean JNICALL Java_net_gamernova_controltogether_LooksNative_remove(JNIEnv *env, jobject, jstring folder, jstring id)
{
	return ct_look_remove(Str(env, folder).c_str(), Str(env, id).c_str()) ? JNI_TRUE : JNI_FALSE;
}

/** The ids of the looks this installation's proofs cover, comma separated. */
JNIEXPORT jstring JNICALL Java_net_gamernova_controltogether_LooksNative_proven(JNIEnv *env, jobject, jstring proofs, jbyteArray seed)
{
	if(!seed || env->GetArrayLength(seed) != 32)
		return env->NewStringUTF("");
	uint8_t s[32];
	env->GetByteArrayRegion(seed, 0, 32, reinterpret_cast<jbyte *>(s));
	std::vector<char> out(16 * 1024);
	ct_looks_proven(Str(env, proofs).c_str(), s, out.data(), out.size());
	out.back() = 0;
	return env->NewStringUTF(out.data());
}

JNIEXPORT jboolean JNICALL Java_net_gamernova_controltogether_LooksNative_proofsNeeded(JNIEnv *, jobject)
{
	return ct_looks_proofs_needed() ? JNI_TRUE : JNI_FALSE;
}

} // extern "C"
