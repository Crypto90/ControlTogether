// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The room's extras for the Android app (net.gamernova.controltogether.RoomNative), from the
// shared core's ctroom.h: one's own music to the room (the player lives in the core, the app
// decodes the files), the chat's emoji and link previews, the statistics' compact line.

#include <jni.h>

#include <cstring>
#include <string>
#include <vector>

#include "ctmobile.h"

namespace ctjni {
JNIEnv *ThreadEnv();
ct_session *SessionOf(jlong h);
ct_host *HostOfHandle(jlong h);
void VideoNumbers(jlong h, uint64_t &shown, uint64_t &dropped, double &decode_ms);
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

jbyteArray Bytes(JNIEnv *env, const std::string &text)
{
	const jsize n = static_cast<jsize>(text.size());
	jbyteArray a = env->NewByteArray(n);
	if(n)
		env->SetByteArrayRegion(a, 0, n, reinterpret_cast<const jbyte *>(text.data()));
	return a;
}

std::vector<uint8_t> Data(JNIEnv *env, jbyteArray a)
{
	if(!a)
		return {};
	const jsize n = env->GetArrayLength(a);
	std::vector<uint8_t> v(static_cast<size_t>(n));
	if(n)
		env->GetByteArrayRegion(a, 0, n, reinterpret_cast<jbyte *>(v.data()));
	return v;
}

/** A size_t (char *, size_t) call of the core into a string, as long as it needs. */
template<typename F>
std::string Sized(F f)
{
	std::string out(1024, '\0');
	size_t need = f(&out[0], out.size());
	if(need > out.size())
	{
		out.assign(need, '\0');
		need = f(&out[0], out.size());
	}
	out.resize(need ? need - 1 : 0);
	return out;
}

/** One player of one's own music, with its listener in Kotlin (MusicListener). */
struct Music
{
	ct_music *music = nullptr;
	jobject listener = nullptr; // global
	jmethodID on_open = nullptr, on_state = nullptr, on_audio = nullptr, on_blob = nullptr;
	jshortArray pcm = nullptr; // global, reused: 960 stereo frames, or a friend's decoded frame
	jbyteArray state_bytes = nullptr;
};

Music *M(jlong h) { return reinterpret_cast<Music *>(h); }

void Clear(JNIEnv *env)
{
	if(env->ExceptionCheck())
		env->ExceptionClear();
}

void OnOpen(void *user, const char *uri, uint32_t position_ms, uint32_t gen)
{
	auto *m = static_cast<Music *>(user);
	JNIEnv *env = ctjni::ThreadEnv();
	if(!env || !m->listener)
		return;
	jstring u = env->NewStringUTF(uri);
	env->CallVoidMethod(m->listener, m->on_open, u, static_cast<jint>(position_ms), static_cast<jint>(gen));
	env->DeleteLocalRef(u);
	Clear(env);
}

void OnState(void *user, const char *json)
{
	auto *m = static_cast<Music *>(user);
	JNIEnv *env = ctjni::ThreadEnv();
	if(!env || !m->listener)
		return;
	jbyteArray a = Bytes(env, json);
	env->CallVoidMethod(m->listener, m->on_state, a);
	env->DeleteLocalRef(a);
	Clear(env);
}

void OnAudio(void *user, const int16_t *pcm, size_t frames)
{
	auto *m = static_cast<Music *>(user);
	JNIEnv *env = ctjni::ThreadEnv();
	if(!env || !m->listener)
		return;
	const jsize n = static_cast<jsize>(frames * 2);
	if(n > env->GetArrayLength(m->pcm))
		return;
	env->SetShortArrayRegion(m->pcm, 0, n, pcm);
	env->CallVoidMethod(m->listener, m->on_audio, m->pcm, static_cast<jint>(frames));
	Clear(env);
}

void OnBlob(void *user, const char *hash, const uint8_t *data, size_t size)
{
	auto *m = static_cast<Music *>(user);
	JNIEnv *env = ctjni::ThreadEnv();
	if(!env || !m->listener)
		return;
	jstring h = env->NewStringUTF(hash);
	jbyteArray a = env->NewByteArray(static_cast<jsize>(size));
	env->SetByteArrayRegion(a, 0, static_cast<jsize>(size), reinterpret_cast<const jbyte *>(data));
	env->CallVoidMethod(m->listener, m->on_blob, h, a);
	env->DeleteLocalRef(h);
	env->DeleteLocalRef(a);
	Clear(env);
}

jlong NewMusic(JNIEnv *env, jlong session, jlong host, jobject listener)
{
	auto *m = new Music;
	m->listener = env->NewGlobalRef(listener);
	jclass c = env->GetObjectClass(listener);
	m->on_open = env->GetMethodID(c, "onOpen", "(Ljava/lang/String;II)V");
	m->on_state = env->GetMethodID(c, "onState", "([B)V");
	m->on_audio = env->GetMethodID(c, "onAudio", "([SI)V");
	m->on_blob = env->GetMethodID(c, "onBlob", "(Ljava/lang/String;[B)V");
	m->pcm = static_cast<jshortArray>(env->NewGlobalRef(env->NewShortArray(5760 * 2)));
	ct_music_callbacks cb{};
	cb.user = m;
	cb.open = OnOpen;
	cb.state = OnState;
	cb.audio = OnAudio;
	cb.blob = OnBlob;
	m->music = session ? ct_music_new_guest(ctjni::SessionOf(session), &cb) : ct_music_new_host(ctjni::HostOfHandle(host), &cb);
	if(!m->music)
	{
		env->DeleteGlobalRef(m->pcm);
		env->DeleteGlobalRef(m->listener);
		delete m;
		return 0;
	}
	return reinterpret_cast<jlong>(m);
}

} // namespace

extern "C" {

#define FN(name) Java_net_gamernova_controltogether_RoomNative_##name

// ---- one's own music to the room

JNIEXPORT jlong JNICALL FN(musicNewGuest)(JNIEnv *env, jobject, jlong session, jobject listener)
{
	return session ? NewMusic(env, session, 0, listener) : 0;
}

JNIEXPORT jlong JNICALL FN(musicNewHost)(JNIEnv *env, jobject, jlong host, jobject listener)
{
	return host ? NewMusic(env, 0, host, listener) : 0;
}

JNIEXPORT void JNICALL FN(musicFree)(JNIEnv *env, jobject, jlong h)
{
	Music *m = M(h);
	if(!m)
		return;
	ct_music_free(m->music); // its thread joined: no callback after this
	env->DeleteGlobalRef(m->pcm);
	env->DeleteGlobalRef(m->listener);
	delete m;
}

JNIEXPORT jint JNICALL FN(musicAdd)(JNIEnv *env, jobject, jlong h, jstring uri, jbyteArray title, jbyteArray artist, jbyteArray album,
	jint duration_ms)
{
	return ct_music_add(M(h)->music, Str(env, uri).c_str(), Text(env, title).c_str(), Text(env, artist).c_str(), Text(env, album).c_str(),
		static_cast<uint32_t>(duration_ms));
}

JNIEXPORT void JNICALL FN(musicTags)(JNIEnv *env, jobject, jlong h, jstring uri, jbyteArray title, jbyteArray artist, jbyteArray album,
	jint duration_ms, jbyteArray cover)
{
	const std::vector<uint8_t> c = Data(env, cover);
	ct_music_tags(M(h)->music, Str(env, uri).c_str(), Text(env, title).c_str(), Text(env, artist).c_str(), Text(env, album).c_str(),
		static_cast<uint32_t>(duration_ms), c.empty() ? nullptr : c.data(), c.size());
}

JNIEXPORT void JNICALL FN(musicPlay)(JNIEnv *, jobject, jlong h, jint index) { ct_music_play(M(h)->music, index); }
JNIEXPORT void JNICALL FN(musicPlayNext)(JNIEnv *, jobject, jlong h, jint index) { ct_music_play_next(M(h)->music, index); }
JNIEXPORT void JNICALL FN(musicSetPlaying)(JNIEnv *, jobject, jlong h, jboolean on) { ct_music_set_playing(M(h)->music, on ? 1 : 0); }
JNIEXPORT void JNICALL FN(musicNext)(JNIEnv *, jobject, jlong h) { ct_music_next(M(h)->music); }
JNIEXPORT void JNICALL FN(musicPrevious)(JNIEnv *, jobject, jlong h) { ct_music_previous(M(h)->music); }
JNIEXPORT void JNICALL FN(musicSeek)(JNIEnv *, jobject, jlong h, jint ms) { ct_music_seek(M(h)->music, static_cast<uint32_t>(ms)); }
JNIEXPORT void JNICALL FN(musicRemove)(JNIEnv *, jobject, jlong h, jint index) { ct_music_remove(M(h)->music, index); }
JNIEXPORT void JNICALL FN(musicMove)(JNIEnv *, jobject, jlong h, jint from, jint to) { ct_music_move(M(h)->music, from, to); }
JNIEXPORT void JNICALL FN(musicClear)(JNIEnv *, jobject, jlong h) { ct_music_clear(M(h)->music); }
JNIEXPORT void JNICALL FN(musicShuffle)(JNIEnv *, jobject, jlong h, jboolean on) { ct_music_set_shuffle(M(h)->music, on ? 1 : 0); }
JNIEXPORT void JNICALL FN(musicRepeat)(JNIEnv *, jobject, jlong h, jint mode) { ct_music_set_repeat(M(h)->music, mode); }
JNIEXPORT void JNICALL FN(musicStop)(JNIEnv *, jobject, jlong h) { ct_music_stop(M(h)->music); }
JNIEXPORT void JNICALL FN(musicGuests)(JNIEnv *, jobject, jlong h, jboolean control, jboolean play)
{
	ct_music_set_guests(M(h)->music, control ? 1 : 0, play ? 1 : 0);
}

JNIEXPORT jint JNICALL FN(musicFeed)(JNIEnv *env, jobject, jlong h, jint gen, jshortArray pcm, jint frames, jint channels, jint rate)
{
	if(!pcm || frames <= 0)
		return ct_music_feed(M(h)->music, static_cast<uint32_t>(gen), nullptr, 0, channels, rate);
	jshort *p = env->GetShortArrayElements(pcm, nullptr);
	const int r = ct_music_feed(M(h)->music, static_cast<uint32_t>(gen), p, static_cast<size_t>(frames), channels, rate);
	env->ReleaseShortArrayElements(pcm, p, JNI_ABORT);
	return r;
}

JNIEXPORT void JNICALL FN(musicFeedEnd)(JNIEnv *, jobject, jlong h, jint gen) { ct_music_feed_end(M(h)->music, static_cast<uint32_t>(gen)); }
JNIEXPORT jint JNICALL FN(musicPosition)(JNIEnv *, jobject, jlong h) { return static_cast<jint>(ct_music_position_ms(M(h)->music)); }

// ---- the chat: emoji and link previews

JNIEXPORT jbyteArray JNICALL FN(chatEmoji)(JNIEnv *env, jobject, jbyteArray text)
{
	const std::string t = Text(env, text);
	return Bytes(env, Sized([&](char *out, size_t size) { return ct_chat_emoji(t.c_str(), out, size); }));
}

JNIEXPORT jbyteArray JNICALL FN(chatShortcodes)(JNIEnv *env, jobject, jbyteArray before_caret)
{
	const std::string t = Text(env, before_caret);
	return Bytes(env, Sized([&](char *out, size_t size) { return ct_chat_shortcodes(t.c_str(), out, size); }));
}

JNIEXPORT jbyteArray JNICALL FN(chatFirstLink)(JNIEnv *env, jobject, jbyteArray text)
{
	const std::string t = Text(env, text);
	return Bytes(env, Sized([&](char *out, size_t size) { return ct_chat_first_link(t.c_str(), out, size); }));
}

/** What to fetch for a link's preview, or null when it is not one to look at. */
JNIEXPORT jstring JNICALL FN(linkPreviewFetch)(JNIEnv *env, jobject, jbyteArray link)
{
	const std::string l = Text(env, link);
	char fetch[4096] = "";
	if(!ct_link_preview_fetch(l.c_str(), fetch, sizeof(fetch)))
		return nullptr;
	return env->NewStringUTF(fetch);
}

/** {"url","site","title","description","image"} from what came, or null when nothing is worth a preview. */
JNIEXPORT jbyteArray JNICALL FN(linkPreviewRead)(JNIEnv *env, jobject, jbyteArray link, jstring content_type, jbyteArray body)
{
	const std::string l = Text(env, link);
	const std::string type = Str(env, content_type);
	const std::vector<uint8_t> b = Data(env, body);
	// Short: a page's title and description at most, and two addresses
	std::vector<char> out(32 * 1024, '\0');
	const int ok = ct_link_preview_read(l.c_str(), type.c_str(), b.empty() ? nullptr : b.data(), b.size(), out.data(), out.size());
	return ok ? Bytes(env, std::string(out.data())) : nullptr;
}

JNIEXPORT jint JNICALL FN(sessionChatEmbed)(JNIEnv *env, jobject, jlong session, jbyteArray text, jint reply, jbyteArray url,
	jbyteArray site, jbyteArray title, jbyteArray description, jbyteArray jpeg)
{
	const std::vector<uint8_t> j = Data(env, jpeg);
	return static_cast<jint>(ct_session_chat_embed(ctjni::SessionOf(session), Text(env, text).c_str(), static_cast<uint32_t>(reply),
		Text(env, url).c_str(), Text(env, site).c_str(), Text(env, title).c_str(), Text(env, description).c_str(),
		j.empty() ? nullptr : j.data(), j.size()));
}

JNIEXPORT jint JNICALL FN(hostChatEmbed)(JNIEnv *env, jobject, jlong host, jbyteArray text, jint reply, jbyteArray url,
	jbyteArray site, jbyteArray title, jbyteArray description, jbyteArray jpeg)
{
	const std::vector<uint8_t> j = Data(env, jpeg);
	return static_cast<jint>(ct_host_chat_embed(ctjni::HostOfHandle(host), Text(env, text).c_str(), static_cast<uint32_t>(reply),
		Text(env, url).c_str(), Text(env, site).c_str(), Text(env, title).c_str(), Text(env, description).c_str(),
		j.empty() ? nullptr : j.data(), j.size()));
}

// ---- the statistics' compact line

/** values: shown fps, arriving fps, round trip ms, Mbps, loss %, frames lost, frames dropped, decode ms, encode ms (negative: left out). */
JNIEXPORT jbyteArray JNICALL FN(statsLine)(JNIEnv *env, jobject, jdoubleArray values, jint items)
{
	double v[9];
	for(double &x : v)
		x = -1;
	const jsize n = values ? env->GetArrayLength(values) : 0;
	if(n > 0)
		env->GetDoubleArrayRegion(values, 0, n < 9 ? n : 9, v);
	ct_stats_values s{ v[0], v[1], v[2], v[3], v[4], static_cast<int>(v[5]), static_cast<int>(v[6]), v[7], v[8] };
	return Bytes(env, Sized([&](char *out, size_t size) { return ct_stats_line(&s, static_cast<uint32_t>(items), out, size); }));
}

JNIEXPORT jbyteArray JNICALL FN(statsItems)(JNIEnv *env, jobject, jint skip)
{
	return Bytes(env, Sized([&](char *out, size_t size) { return ct_stats_items(static_cast<uint32_t>(skip), out, size); }));
}

/** The picture of a session here: [frames shown, frames dropped since the start, decode time in µs or -1]. */
JNIEXPORT jlongArray JNICALL FN(videoNumbers)(JNIEnv *env, jobject, jlong session)
{
	uint64_t shown = 0, dropped = 0;
	double decode_ms = -1;
	ctjni::VideoNumbers(session, shown, dropped, decode_ms);
	const jlong v[3] = { static_cast<jlong>(shown), static_cast<jlong>(dropped), decode_ms < 0 ? -1 : static_cast<jlong>(decode_ms * 1000) };
	jlongArray a = env->NewLongArray(3);
	env->SetLongArrayRegion(a, 0, 3, v);
	return a;
}

} // extern "C"

// For the settings' part (jni_settings.cpp): the core's player of a handle
namespace ctjni {
ct_music *MusicOf(jlong h) { return h ? M(h)->music : nullptr; }
}
