// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Between MediaCodec and the screen (picture.h): the decoder as chosen, and the picture's own
// colours. With the colours adjusted, MediaCodec draws into a SurfaceTexture (PictureFrames.kt);
// a thread of its own draws each frame from there onto the screen's surface with OpenGL ES 2, the
// core's matrix (ct_picture_matrix) in its shader. The settings come from GamePicture.kt.
//
// The processor's decoder is Android's own (Google's c2.android / OMX.google decoders, on every
// device): nothing more in the APK.

#include "picture.h"

#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <android/log.h>
#include <android/native_window_jni.h>
#include <jni.h>

#include <condition_variable>
#include <mutex>
#include <set>
#include <string>
#include <thread>

#include "ctmobile.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "ControlTogether", __VA_ARGS__)

namespace picture {

namespace {

/** Settings › Picture, as GamePicture.kt last gave them. */
std::mutex settings_mutex;
ct_picture_adjust adjust = { 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f };
bool adjust_on = false;
/** 0 Auto (the device's own, the processor's when it fails), 1 the graphics chip only, 2 the processor. */
int decoder_choice = 0;

bool ColoursWanted()
{
	std::lock_guard<std::mutex> lock(settings_mutex);
	return adjust_on && !ct_picture_is_neutral(&adjust);
}

int DecoderChoice()
{
	std::lock_guard<std::mutex> lock(settings_mutex);
	return decoder_choice;
}

float Matrix(float m[12])
{
	std::lock_guard<std::mutex> lock(settings_mutex);
	ct_picture_adjust a = adjust;
	if(!adjust_on)
		ct_picture_neutral(&a);
	return ct_picture_matrix(&a, m);
}

// PictureFrames.kt, found while a Java thread sets the settings (a library thread's FindClass sees only the system's)
JavaVM *vm = nullptr;
jclass frames_class = nullptr;
jmethodID frames_create = nullptr, frames_surface = nullptr, frames_latch = nullptr, frames_release = nullptr;

/** The colour stages that live: a frame's call from Java finds only those. */
std::mutex live_mutex;
std::set<Gl *> live;

const char *kVertex = R"(
attribute vec2 pos;
uniform mat4 tm;
varying vec2 uv;
void main() {
	uv = (tm * vec4((pos + 1.0) * 0.5, 0.0, 1.0)).xy;
	gl_Position = vec4(pos, 0.0, 1.0);
}
)";

const char *kFragment = R"(
#extension GL_OES_EGL_image_external : require
precision mediump float;
uniform samplerExternalOES tex;
uniform mat3 colour;
uniform vec3 offset;
uniform float exponent;
varying vec2 uv;
void main() {
	vec3 c = colour * texture2D(tex, uv).rgb + offset;
	c = pow(max(c, vec3(0.0)), vec3(exponent));
	gl_FragColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
)";

GLuint Shader(GLenum type, const char *source)
{
	GLuint s = glCreateShader(type);
	glShaderSource(s, 1, &source, nullptr);
	glCompileShader(s);
	GLint ok = 0;
	glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if(!ok)
	{
		char log[512] = {};
		glGetShaderInfoLog(s, sizeof(log), nullptr, log);
		LOG("colours: shader refused: %s", log);
		glDeleteShader(s);
		return 0;
	}
	return s;
}

} // namespace

/** The colour stage: a SurfaceTexture for MediaCodec, drawn onto the screen with the colours adjusted. */
class Gl
{
	public:
		explicit Gl(ANativeWindow *s) : screen(s) { ANativeWindow_acquire(screen); }

		~Gl()
		{
			Stop();
			ANativeWindow_release(screen);
		}

		ANativeWindow *Screen() const { return screen; }
		ANativeWindow *Input() const { return input; }

		/** Starts its thread; true once MediaCodec has its window. */
		bool Start()
		{
			if(!vm || !frames_class)
				return false;
			{
				std::lock_guard<std::mutex> lock(live_mutex);
				live.insert(this);
			}
			thread = std::thread([this] { Run(); });
			std::unique_lock<std::mutex> lock(mutex);
			cv.wait(lock, [this] { return ready || failed; });
			return ready;
		}

		void Stop()
		{
			{
				std::lock_guard<std::mutex> lock(live_mutex);
				live.erase(this);
			}
			{
				std::lock_guard<std::mutex> lock(mutex);
				stop = true;
			}
			cv.notify_all();
			if(thread.joinable())
				thread.join();
		}

		/** A frame came into the SurfaceTexture (PictureFrames' listener). */
		void Frame()
		{
			{
				std::lock_guard<std::mutex> lock(mutex);
				pending++;
			}
			cv.notify_all();
		}

	private:
		void Fail()
		{
			std::lock_guard<std::mutex> lock(mutex);
			failed = true;
			cv.notify_all();
		}

		void Run()
		{
			JNIEnv *env = nullptr;
			if(vm->AttachCurrentThread(&env, nullptr) != JNI_OK)
			{
				Fail();
				return;
			}
			EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
			EGLContext context = EGL_NO_CONTEXT;
			EGLSurface surface = EGL_NO_SURFACE;
			GLuint program = 0, texture = 0;
			jobject frames = nullptr;
			jfloatArray tm_array = nullptr;
			do
			{
				if(display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr))
					break;
				const EGLint attributes[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
					EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE };
				EGLConfig config;
				EGLint count = 0;
				if(!eglChooseConfig(display, attributes, &config, 1, &count) || count < 1)
					break;
				const EGLint version[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
				context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
				if(context == EGL_NO_CONTEXT)
					break;
				surface = eglCreateWindowSurface(display, config, screen, nullptr);
				if(surface == EGL_NO_SURFACE || !eglMakeCurrent(display, surface, surface, context))
					break;
				eglSwapInterval(display, 0); // each frame at once, as MediaCodec shows them
				const GLuint vs = Shader(GL_VERTEX_SHADER, kVertex), fs = Shader(GL_FRAGMENT_SHADER, kFragment);
				if(!vs || !fs)
					break;
				program = glCreateProgram();
				glAttachShader(program, vs);
				glAttachShader(program, fs);
				glBindAttribLocation(program, 0, "pos");
				glLinkProgram(program);
				glDeleteShader(vs);
				glDeleteShader(fs);
				GLint linked = 0;
				glGetProgramiv(program, GL_LINK_STATUS, &linked);
				if(!linked)
					break;
				glGenTextures(1, &texture);
				glBindTexture(GL_TEXTURE_EXTERNAL_OES, texture);
				glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
				// The SurfaceTexture on this thread's context, and its Surface for MediaCodec
				jobject local = env->CallStaticObjectMethod(frames_class, frames_create, static_cast<jint>(texture),
					reinterpret_cast<jlong>(this));
				if(env->ExceptionCheck() || !local)
				{
					env->ExceptionClear();
					break;
				}
				frames = env->NewGlobalRef(local);
				env->DeleteLocalRef(local);
				jobject s = env->CallObjectMethod(frames, frames_surface);
				if(env->ExceptionCheck() || !s)
				{
					env->ExceptionClear();
					break;
				}
				input = ANativeWindow_fromSurface(env, s);
				env->DeleteLocalRef(s);
				if(!input)
					break;
				jfloatArray a = env->NewFloatArray(16);
				tm_array = static_cast<jfloatArray>(env->NewGlobalRef(a));
				env->DeleteLocalRef(a);
				{
					std::lock_guard<std::mutex> lock(mutex);
					ready = true;
				}
				cv.notify_all();
				LOG("colours: adjusted on the way to the screen");
				Loop(env, display, surface, program, tm_array, frames);
			} while(false);
			if(!ready)
			{
				LOG("colours: no OpenGL ES stage here (%x): the picture goes to the screen as it is", eglGetError());
				Fail();
			}
			// Its release, with the listener off first
			if(frames)
			{
				env->CallVoidMethod(frames, frames_release);
				if(env->ExceptionCheck())
					env->ExceptionClear();
				env->DeleteGlobalRef(frames);
			}
			if(tm_array)
				env->DeleteGlobalRef(tm_array);
			if(input)
			{
				ANativeWindow_release(input);
				input = nullptr;
			}
			if(texture)
				glDeleteTextures(1, &texture);
			if(program)
				glDeleteProgram(program);
			if(display != EGL_NO_DISPLAY)
			{
				eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
				if(surface != EGL_NO_SURFACE)
					eglDestroySurface(display, surface);
				if(context != EGL_NO_CONTEXT)
					eglDestroyContext(display, context);
				// Not eglTerminate: the display is the process's, the app's own drawing uses it too
				eglReleaseThread();
			}
			vm->DetachCurrentThread();
		}

		void Loop(JNIEnv *env, EGLDisplay display, EGLSurface surface, GLuint program, jfloatArray tm_array, jobject frames)
		{
			const GLint u_tm = glGetUniformLocation(program, "tm");
			const GLint u_tex = glGetUniformLocation(program, "tex");
			const GLint u_colour = glGetUniformLocation(program, "colour");
			const GLint u_offset = glGetUniformLocation(program, "offset");
			const GLint u_exponent = glGetUniformLocation(program, "exponent");
			static const GLfloat quad[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
			glUseProgram(program);
			glUniform1i(u_tex, 0);
			glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, quad);
			glEnableVertexAttribArray(0);
			for(;;)
			{
				int n = 0;
				{
					std::unique_lock<std::mutex> lock(mutex);
					cv.wait(lock, [this] { return stop || pending > 0; });
					if(stop)
						return;
					n = pending;
					pending = 0;
				}
				// Every frame that came is taken, the newest drawn
				env->CallVoidMethod(frames, frames_latch, tm_array, static_cast<jint>(n));
				if(env->ExceptionCheck())
				{
					env->ExceptionClear();
					continue;
				}
				GLfloat tm[16];
				env->GetFloatArrayRegion(tm_array, 0, 16, tm);
				float m[12];
				const float exponent = Matrix(m);
				// The core's matrix is row by row, GLSL's column by column
				const GLfloat colour[9] = { m[0], m[3], m[6], m[1], m[4], m[7], m[2], m[5], m[8] };
				EGLint w = 0, h = 0;
				eglQuerySurface(display, surface, EGL_WIDTH, &w);
				eglQuerySurface(display, surface, EGL_HEIGHT, &h);
				glViewport(0, 0, w, h);
				glUniformMatrix4fv(u_tm, 1, GL_FALSE, tm);
				glUniformMatrix3fv(u_colour, 1, GL_FALSE, colour);
				glUniform3f(u_offset, m[9], m[10], m[11]);
				glUniform1f(u_exponent, exponent);
				glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
				eglSwapBuffers(display, surface);
			}
		}

		ANativeWindow *screen;
		ANativeWindow *input = nullptr;
		std::thread thread;
		std::mutex mutex;
		std::condition_variable cv;
		bool ready = false, failed = false, stop = false;
		int pending = 0;

		friend struct Access;
};

// ---- Stage

namespace {

/** Android's own decoders on the processor, newest first. */
AMediaCodec *Processor(const char *mime)
{
	const bool avc = std::string(mime) == "video/avc";
	const char *names[] = { avc ? "c2.android.avc.decoder" : "c2.android.hevc.decoder",
		avc ? "OMX.google.h264.decoder" : "OMX.google.hevc.decoder" };
	for(const char *name : names)
	{
		AMediaCodec *c = AMediaCodec_createCodecByName(name);
		if(c)
		{
			LOG("decoder: the processor's (%s)", name);
			return c;
		}
	}
	LOG("decoder: no decoder on the processor for %s", mime);
	return nullptr;
}

} // namespace

AMediaCodec *Stage::NewDecoder(const char *mime)
{
	const int choice = DecoderChoice();
	software = choice == 2 || (choice == 0 && fell_back);
	failing = false;
	waiting = 0;
	errors = 0;
	if(software)
		return Processor(mime);
	return AMediaCodec_createDecoderByType(mime);
}

bool Stage::Refused()
{
	if(software || DecoderChoice() != 0)
		return false;
	FallBack("refused to start");
	failing = false; // started anew right away
	return true;
}

void Stage::FallBack(const char *why)
{
	if(fell_back)
		return;
	LOG("decoder: the device's own %s: the processor decodes from now on", why);
	fell_back = true;
	failing = true;
}

ANativeWindow *Stage::Output(ANativeWindow *screen)
{
	generation = (ColoursWanted() ? 1 : 0) | (DecoderChoice() << 1);
	if(!ColoursWanted() || !screen)
	{
		Stop();
		return screen;
	}
	if(gl && gl->Screen() == screen && gl->Input())
		return gl->Input();
	Stop();
	gl = new Gl(screen);
	if(!gl->Start())
	{
		delete gl;
		gl = nullptr;
		return screen;
	}
	return gl->Input();
}

void Stage::Stop()
{
	delete gl;
	gl = nullptr;
}

bool Stage::Changed()
{
	if(failing)
		return true;
	const int now = (ColoursWanted() ? 1 : 0) | (DecoderChoice() << 1);
	return generation >= 0 && now != generation;
}

void Stage::Queued()
{
	// About three seconds of frames in and none out: the device's own has stopped
	if(++waiting > 180 && !software && DecoderChoice() == 0)
		FallBack("gives no pictures");
}

void Stage::Shown() { waiting = 0; }

void Stage::Error()
{
	if(++errors >= 3 && !software && DecoderChoice() == 0)
		FallBack("failed");
}

} // namespace picture

// ---- GamePicture.kt and PictureFrames.kt

namespace picture {
struct Access
{
	static void Frame(Gl *g) { g->Frame(); }
};
} // namespace picture

extern "C" {

JNIEXPORT void JNICALL Java_net_gamernova_controltogether_GamePicture_nativeSet(JNIEnv *env, jclass, jboolean on,
	jfloat brightness, jfloat contrast, jfloat saturation, jfloat hue, jfloat gamma, jfloat temperature, jint decoder)
{
	using namespace picture;
	if(!vm)
		env->GetJavaVM(&vm);
	if(!frames_class)
	{
		jclass c = env->FindClass("net/gamernova/controltogether/PictureFrames");
		if(c)
		{
			frames_class = static_cast<jclass>(env->NewGlobalRef(c));
			frames_create = env->GetStaticMethodID(c, "create", "(IJ)Lnet/gamernova/controltogether/PictureFrames;");
			frames_surface = env->GetMethodID(c, "getSurface", "()Landroid/view/Surface;");
			frames_latch = env->GetMethodID(c, "latch", "([FI)V");
			frames_release = env->GetMethodID(c, "release", "()V");
			env->DeleteLocalRef(c);
		}
		if(env->ExceptionCheck())
		{
			env->ExceptionClear();
			frames_class = nullptr;
		}
	}
	std::lock_guard<std::mutex> lock(settings_mutex);
	adjust_on = on;
	adjust = { brightness, contrast, saturation, hue, gamma, temperature };
	decoder_choice = decoder < 0 || decoder > 2 ? 0 : decoder;
}

/** A frame came into a stage's SurfaceTexture (PictureFrames' listener, on its own thread). */
JNIEXPORT void JNICALL Java_net_gamernova_controltogether_PictureFrames_frame(JNIEnv *, jclass, jlong handle)
{
	using namespace picture;
	std::lock_guard<std::mutex> lock(live_mutex);
	Gl *g = reinterpret_cast<Gl *>(handle);
	if(live.count(g))
		Access::Frame(g);
}

} // extern "C"
