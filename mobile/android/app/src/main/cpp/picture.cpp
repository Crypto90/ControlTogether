// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Between MediaCodec and the screen (picture.h): the decoder as chosen, the desktop's renderer for
// Settings › Picture (Rendering and Your screen: the core's ctrender.h, libplacebo on OpenGL ES 3)
// and the picture's own colours. While the renderer or the colours are wanted, MediaCodec draws into
// a SurfaceTexture (PictureFrames.kt); a thread of its own takes each frame from there and draws it
// onto the screen's surface: with the renderer, or where it cannot draw, with OpenGL ES 2 and the
// core's colour matrix (ct_picture_matrix) in a shader. The settings come from GamePicture.kt and
// Rendering.kt.
//
// The processor's decoder is Android's own (Google's c2.android / OMX.google decoders, on every
// device): nothing more in the APK.

#include "picture.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <android/log.h>
#include <android/native_window_jni.h>
#include <dlfcn.h>
#include <jni.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <set>
#include <string>
#include <thread>

#include "ctmobile.h"
#include "ctrender.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "ControlTogether", __VA_ARGS__)

namespace ctjni {
/** The calling thread's JNIEnv, attached (and detached at its end) where it was not (jni.cpp). */
JNIEnv *ThreadEnv();
}

namespace picture {

namespace {

/** Settings › Picture, as GamePicture.kt last gave them. */
std::mutex settings_mutex;
ct_picture_adjust adjust = { 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f };
bool adjust_on = false;
/** 0 Auto (the device's own, the processor's when it fails), 1 the graphics chip only, 2 the processor. */
int decoder_choice = 0;

/** Rendering and Your screen, as Rendering.kt last gave them (ctrender.h's text), and the screen. */
std::string render_text;
bool render_wanted = false; // the settings ask for the renderer (not ct_render_direct)
double render_hz = 60.0;
bool render_hdr_screen = false;
float render_peak = 0.0f;
std::atomic<int> render_version{0};
/** Where the picture goes on the renderer's way (ct_render_place): Fit, Zoom or Stretch, Zoom's amount. */
int render_fit = CT_RENDER_FIT;
double render_zoom = 0.0;
/** The renderer failed on this device: the picture goes on as before, for as long as the app runs. */
std::atomic<bool> render_broken{false};
/**
 * The renderer's EGL here gives an HDR picture on an HDR screen no HDR surface: such a picture goes
 * to the screen as the system shows it (HDR kept), as before the renderer.
 */
std::atomic<bool> render_no_hdr{false};
/** Rendering.showing(renderer): whether the renderer draws the game picture now (the game view's size follows). */
jclass rendering_class = nullptr;
jmethodID rendering_shown = nullptr;

bool ColoursWanted()
{
	std::lock_guard<std::mutex> lock(settings_mutex);
	return adjust_on && !ct_picture_is_neutral(&adjust);
}

bool RendererWanted()
{
	if(render_broken || !ct_render_available())
		return false;
	std::lock_guard<std::mutex> lock(settings_mutex);
	return render_wanted;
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

struct RenderSettings
{
	std::string text;
	double hz;
	float peak;
	int version;
	int fit;
	double zoom;
};

RenderSettings RenderNow()
{
	std::lock_guard<std::mutex> lock(settings_mutex);
	return { render_text, render_hz, render_peak, render_version.load(), render_fit, render_zoom };
}

/** Rendering.kt is told whether the renderer draws the game picture now (any thread the JVM knows or may know). */
void TellShowing(JNIEnv *env, bool renderer)
{
	if(!env)
		env = ctjni::ThreadEnv();
	if(env && rendering_class && rendering_shown)
	{
		env->CallStaticVoidMethod(rendering_class, rendering_shown, renderer ? JNI_TRUE : JNI_FALSE);
		if(env->ExceptionCheck())
			env->ExceptionClear();
	}
}

/** The renderer cannot go on here: for the rest of the app's run, and Rendering.kt is told (on the GL thread). */
void Broken(JNIEnv *env)
{
	render_broken = true;
	TellShowing(env, false);
}

/** An HDR picture on an HDR screen and no HDR surface for the renderer: the system shows such pictures from now on. */
void NoHdr()
{
	if(!render_no_hdr.exchange(true))
		LOG("renderer: no HDR surface here: HDR pictures go to the screen as the system shows them (HDR kept)");
}

double Now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

/** OpenGL ES's functions for libplacebo: the library's own first (older EGLs give no core functions). */
void *GlProcAddress(const char *name)
{
	static void *lib = dlopen("libGLESv3.so", RTLD_NOW | RTLD_LOCAL);
	void *p = lib ? dlsym(lib, name) : nullptr;
	if(!p)
		p = reinterpret_cast<void *>(eglGetProcAddress(name));
	return p;
}

void RenderLog(const char *line) { __android_log_print(ANDROID_LOG_INFO, "ControlTogether", "%s", line); }

bool HasExtension(EGLDisplay display, const char *name)
{
	const char *all = eglQueryString(display, EGL_EXTENSIONS);
	if(!all)
		return false;
	const size_t n = std::strlen(name);
	for(const char *p = std::strstr(all, name); p; p = std::strstr(p + n, name))
	{
		if((p == all || p[-1] == ' ') && (p[n] == ' ' || p[n] == '\0'))
			return true;
	}
	return false;
}

// PictureFrames.kt, found while a Java thread sets the settings (a library thread's FindClass sees only the system's)
JavaVM *vm = nullptr;
jclass frames_class = nullptr;
jmethodID frames_create = nullptr, frames_surface = nullptr, frames_latch = nullptr, frames_release = nullptr;

/** The stages that live: a frame's call from Java finds only those. */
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

GLuint ColourProgram()
{
	const GLuint vs = Shader(GL_VERTEX_SHADER, kVertex), fs = Shader(GL_FRAGMENT_SHADER, kFragment);
	if(!vs || !fs)
	{
		if(vs)
			glDeleteShader(vs);
		if(fs)
			glDeleteShader(fs);
		return 0;
	}
	GLuint program = glCreateProgram();
	glAttachShader(program, vs);
	glAttachShader(program, fs);
	glBindAttribLocation(program, 0, "pos");
	glLinkProgram(program);
	glDeleteShader(vs);
	glDeleteShader(fs);
	GLint linked = 0;
	glGetProgramiv(program, GL_LINK_STATUS, &linked);
	if(!linked)
	{
		glDeleteProgram(program);
		return 0;
	}
	return program;
}

constexpr EGLint kEs3Bit = 0x0040; // EGL_OPENGL_ES3_BIT_KHR
constexpr EGLint kColourSpace = 0x309D; // EGL_GL_COLORSPACE_KHR
constexpr EGLint kColourSpacePq = 0x3340; // EGL_GL_COLORSPACE_BT2020_PQ_EXT

} // namespace

/**
 * The stage between MediaCodec and the screen: a SurfaceTexture for MediaCodec, drawn onto the
 * screen by the renderer (Settings › Picture's Rendering and Your screen), or with the colours
 * adjusted where the renderer is not wanted or cannot draw.
 */
class Gl
{
	public:
		Gl(ANativeWindow *s, bool render, const ct_video_color *c, int w, int h)
			: screen(s), render(render), have_colour(c != nullptr), width(w), height(h)
		{
			ANativeWindow_acquire(screen);
			if(c)
				colour = *c;
		}

		~Gl()
		{
			Stop();
			ANativeWindow_release(screen);
		}

		ANativeWindow *Screen() const { return screen; }
		ANativeWindow *Input() const { return input; }
		bool Rendering() const { return render; }
		bool Matches(bool r, const ct_video_color *c, int w, int h) const
		{
			return r == render && w == width && h == height && (c != nullptr) == have_colour
				&& (!c || std::memcmp(c, &colour, sizeof(colour)) == 0);
		}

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
				arrivals.push_back(Now());
				while(arrivals.size() > 16)
					arrivals.pop_front();
			}
			cv.notify_all();
		}

		/** The settings changed (Rendering.kt): the renderer takes them at once. */
		void Wake() { cv.notify_all(); }

	private:
		void Fail()
		{
			std::lock_guard<std::mutex> lock(mutex);
			failed = true;
			cv.notify_all();
		}

		/** An EGL configuration for OpenGL ES 3 (the renderer) or 2 (the colours), 8 or 10 bits a colour. */
		static bool Choose(EGLDisplay display, EGLint renderable, int bits, EGLConfig *config)
		{
			const EGLint attributes[] = { EGL_RENDERABLE_TYPE, renderable, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
				EGL_RED_SIZE, bits, EGL_GREEN_SIZE, bits, EGL_BLUE_SIZE, bits, EGL_ALPHA_SIZE, bits == 10 ? 2 : 0, EGL_NONE };
			EGLConfig configs[16];
			EGLint count = 0;
			if(!eglChooseConfig(display, attributes, configs, 16, &count) || count < 1)
				return false;
			// The first with exactly as many bits (EGL lists larger ones first)
			for(EGLint i = 0; i < count; i++)
			{
				EGLint r = 0;
				eglGetConfigAttrib(display, configs[i], EGL_RED_SIZE, &r);
				if(r == bits)
				{
					*config = configs[i];
					return true;
				}
			}
			*config = configs[0];
			return true;
		}

		static void Swap(void *opaque)
		{
			auto *g = static_cast<Gl *>(opaque);
			eglSwapBuffers(g->display, g->surface);
		}

		void Run()
		{
			JNIEnv *env = nullptr;
			if(vm->AttachCurrentThread(&env, nullptr) != JNI_OK)
			{
				Fail();
				return;
			}
			display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
			EGLContext context = EGL_NO_CONTEXT;
			GLuint program = 0, texture = 0;
			jobject frames = nullptr;
			jfloatArray tm_array = nullptr;
			ct_render *r = nullptr;
			do
			{
				if(display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr))
					break;
				EGLConfig config;
				// An HDR picture on a screen that shows HDR: PQ in BT.2020 on ten bits, as MediaCodec shows it
				bool hdr_wanted = false;
				{
					std::lock_guard<std::mutex> lock(settings_mutex);
					hdr_wanted = render && have_colour && colour.hdr && render_hdr_screen;
				}
				if(hdr_wanted && !(HasExtension(display, "EGL_EXT_gl_colorspace_bt2020_pq") && HasExtension(display, "EGL_KHR_gl_colorspace")))
				{
					NoHdr();
					hdr_wanted = false;
				}
				bool chosen = false;
				if(render)
				{
					if(hdr_wanted && Choose(display, kEs3Bit, 10, &config))
						chosen = hdr = true;
					else if(hdr_wanted)
						NoHdr();
					else if(Choose(display, kEs3Bit, 8, &config))
						chosen = true;
					if(chosen)
					{
						const EGLint version[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
						context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
					}
					if(context == EGL_NO_CONTEXT)
					{
						LOG("renderer: no OpenGL ES 3 here (%x): the picture goes on as before", eglGetError());
						Broken(env);
						render = false;
						hdr = false;
						chosen = false;
					}
				}
				if(!render)
				{
					if(!Choose(display, EGL_OPENGL_ES2_BIT, 8, &config))
						break;
					const EGLint version[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
					context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
					if(context == EGL_NO_CONTEXT)
						break;
				}
				const EGLint pq[] = { kColourSpace, kColourSpacePq, EGL_NONE };
				surface = eglCreateWindowSurface(display, config, screen, hdr ? pq : nullptr);
				if(surface == EGL_NO_SURFACE && hdr)
				{
					LOG("renderer: the screen's surface takes no HDR here");
					NoHdr();
					hdr = false;
					surface = eglCreateWindowSurface(display, config, screen, nullptr);
				}
				if(surface == EGL_NO_SURFACE || !eglMakeCurrent(display, surface, surface, context))
					break;
				eglSwapInterval(display, 0); // each frame at once, as MediaCodec shows them (the renderer's vertical sync below)
				if(render)
				{
					r = ct_render_new_gl(GlProcAddress, Swap, this);
					if(!r)
					{
						LOG("renderer: libplacebo cannot draw here: the picture goes on as before");
						Broken(env);
						render = false;
					}
				}
				if(!render && !(program = ColourProgram()))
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
				if(render)
				{
					if(ColoursWanted())
						LOG("colours: adjusted on the way to the screen (by the renderer)");
					LOG("renderer: drawing the picture%s", hdr ? " in HDR" : "");
					RenderLoop(env, tm_array, frames, texture, r);
				}
				else
				{
					LOG("colours: adjusted on the way to the screen");
					Loop(env, program, tm_array, frames);
				}
			} while(false);
			if(!ready)
			{
				LOG("colours: no OpenGL ES stage here (%x): the picture goes to the screen as it is", eglGetError());
				Fail();
			}
			if(r)
				ct_render_free(r);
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

		/** The colour stage: each frame as it comes, the newest drawn with the colour matrix. */
		void Loop(JNIEnv *env, GLuint program, jfloatArray tm_array, jobject frames)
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
					arrivals.clear();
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
				const GLfloat colour_matrix[9] = { m[0], m[3], m[6], m[1], m[4], m[7], m[2], m[5], m[8] };
				EGLint w = 0, h = 0;
				eglQuerySurface(display, surface, EGL_WIDTH, &w);
				eglQuerySurface(display, surface, EGL_HEIGHT, &h);
				glViewport(0, 0, w, h);
				glUniformMatrix4fv(u_tm, 1, GL_FALSE, tm);
				glUniformMatrix3fv(u_colour, 1, GL_FALSE, colour_matrix);
				glUniform3f(u_offset, m[9], m[10], m[11]);
				glUniform1f(u_exponent, exponent);
				glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
				eglSwapBuffers(display, surface);
			}
		}

		/** Takes the next `n` frames (one by one when each counts, else the newest) into the renderer. */
		bool Take(JNIEnv *env, jfloatArray tm_array, jobject frames, GLuint texture, ct_render *r, int n, bool each,
			const std::deque<double> &times)
		{
			GLfloat tm[16];
			const int skip = each ? std::max(0, n - 4) : n - 1; // a burst: only its last few
			const int count = n - skip;
			for(int i = 0; i < count; i++)
			{
				env->CallVoidMethod(frames, frames_latch, tm_array, static_cast<jint>(i == 0 ? skip + 1 : 1));
				if(env->ExceptionCheck())
				{
					env->ExceptionClear();
					return false;
				}
				env->GetFloatArrayRegion(tm_array, 0, 16, tm);
				const size_t at = static_cast<size_t>(skip + i);
				const double t = at < times.size() ? times[at] : Now();
				if(ct_render_push_oes(r, texture, tm, width, height, t) < 0)
					return false;
			}
			return true;
		}

		/**
		 * The renderer: each picture as it comes (Direct), or at each refresh of the screen (Frame queue,
		 * Smoother motion); the settings taken at once when they change.
		 */
		void RenderLoop(JNIEnv *env, jfloatArray tm_array, jobject frames, GLuint texture, ct_render *r)
		{
			ct_render_colour(r, have_colour ? &colour : nullptr);
			int version = -1;
			bool paced = false;
			double hz = 60.0, next = 0.0;
			float peak = 0.0f;
			int failures = 0;
			for(;;)
			{
				if(render_version != version)
				{
					const RenderSettings s = RenderNow();
					version = s.version;
					hz = s.hz > 1.0 ? s.hz : 60.0;
					peak = s.peak;
					ct_render_set(r, s.text.c_str());
					ct_render_place(r, s.fit, s.zoom);
					// Vertical sync: each picture waits for the screen's refresh
					eglSwapInterval(display, ct_render_vsync(r) ? 1 : 0);
					paced = ct_render_paced(r) != 0;
					next = 0.0;
				}
				EGLint w = 0, h = 0;
				eglQuerySurface(display, surface, EGL_WIDTH, &w);
				eglQuerySurface(display, surface, EGL_HEIGHT, &h);
				ct_render_screen(r, w, h, hz, hdr ? 1 : 0, peak);
				int n = 0;
				std::deque<double> times;
				{
					std::unique_lock<std::mutex> lock(mutex);
					if(paced)
					{
						// The next refresh of the screen, on this clock
						const double now = Now(), period = 1.0 / hz;
						if(next <= now || next > now + 2.0 * period)
							next = now + period;
						const auto until = std::chrono::steady_clock::time_point(
							std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(next)));
						cv.wait_until(lock, until, [this, version] { return stop || render_version != version; });
						next += period;
					}
					else
						cv.wait(lock, [this, version] { return stop || pending > 0 || render_version != version; });
					if(stop)
						return;
					if(render_version != version)
						continue;
					n = pending;
					pending = 0;
					times.swap(arrivals);
				}
				if(n > 0 && !Take(env, tm_array, frames, texture, r, n, paced, times))
				{
					if(++failures >= 3)
						break;
					continue;
				}
				if(!paced && n == 0)
					continue;
				const int drawn = ct_render_draw(r, Now());
				if(drawn < 0)
				{
					if(++failures >= 3)
						break;
				}
				else if(drawn > 0)
					failures = 0;
			}
			LOG("renderer: it failed here: the picture goes on as before");
			Broken(env);
			// Until the decoder starts anew (Stage::Changed), the frames are taken and dropped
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
					arrivals.clear();
				}
				env->CallVoidMethod(frames, frames_latch, tm_array, static_cast<jint>(n));
				if(env->ExceptionCheck())
					env->ExceptionClear();
			}
		}

		ANativeWindow *screen;
		ANativeWindow *input = nullptr;
		bool render;
		bool hdr = false;
		bool have_colour;
		ct_video_color colour{};
		int width, height;
		EGLDisplay display = EGL_NO_DISPLAY;
		EGLSurface surface = EGL_NO_SURFACE;
		std::thread thread;
		std::mutex mutex;
		std::condition_variable cv;
		bool ready = false, failed = false, stop = false;
		int pending = 0;
		std::deque<double> arrivals;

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

int Generation(bool render) { return (ColoursWanted() ? 1 : 0) | (DecoderChoice() << 1) | (render ? 8 : 0); }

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

void Stage::Stream(int codec, const uint8_t *config, size_t size, int w, int h)
{
	ct_video_color c{};
	have_colour = ct_video_color_read(codec, config, size, &c) != 0;
	if(!have_colour && codec == CT_CODEC_H265_HDR)
	{
		// Said to be HDR, its parameter sets not read: a PS5's HDR is HDR10 (as hdr.cpp)
		c.primaries = 9;
		c.transfer = 16;
		c.matrix = 9;
		c.bit_depth = 10;
		c.hdr = 1;
		have_colour = true;
	}
	colour = c;
	width = w;
	height = h;
}

bool Stage::Renders() const
{
	if(!RendererWanted())
		return false;
	// HDR kept: an HDR picture on an HDR screen where the renderer has no HDR surface goes the system's way
	bool hdr_screen = false;
	{
		std::lock_guard<std::mutex> lock(settings_mutex);
		hdr_screen = render_hdr_screen;
	}
	return !(render_no_hdr && have_colour && colour.hdr && hdr_screen);
}

ANativeWindow *Stage::Output(ANativeWindow *screen)
{
	const bool render = Renders();
	generation = Generation(render);
	TellShowing(nullptr, render && screen);
	if(!(render || ColoursWanted()) || !screen)
	{
		Stop();
		return screen;
	}
	const ct_video_color *c = have_colour ? &colour : nullptr;
	if(gl && gl->Screen() == screen && gl->Input() && gl->Matches(render, c, width, height))
		return gl->Input();
	Stop();
	gl = new Gl(screen, render, c, width, height);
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
	return generation >= 0 && Generation(Renders()) != generation;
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

// ---- GamePicture.kt, Rendering.kt and PictureFrames.kt

namespace picture {
struct Access
{
	static void Frame(Gl *g) { g->Frame(); }
	static void Wake(Gl *g) { g->Wake(); }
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

/** Rendering.kt: Settings › Picture's Rendering and Your screen (ctrender.h's text) and the screen it is for. */
JNIEXPORT void JNICALL Java_net_gamernova_controltogether_Rendering_nativeSet(JNIEnv *env, jclass, jstring text, jfloat refresh_hz,
	jboolean hdr_screen, jfloat peak_nits)
{
	using namespace picture;
	static std::once_flag logger;
	std::call_once(logger, [] { ct_render_set_logger(RenderLog); });
	if(!rendering_class)
	{
		jclass c = env->FindClass("net/gamernova/controltogether/Rendering");
		if(c)
		{
			rendering_shown = env->GetStaticMethodID(c, "showing", "(Z)V");
			rendering_class = rendering_shown ? static_cast<jclass>(env->NewGlobalRef(c)) : nullptr;
			env->DeleteLocalRef(c);
		}
		if(env->ExceptionCheck())
		{
			env->ExceptionClear();
			rendering_class = nullptr;
			rendering_shown = nullptr;
		}
	}
	const char *chars = text ? env->GetStringUTFChars(text, nullptr) : nullptr;
	std::string t = chars ? chars : "";
	if(chars)
		env->ReleaseStringUTFChars(text, chars);
	{
		std::lock_guard<std::mutex> lock(settings_mutex);
		if(t == render_text && render_hz == refresh_hz && render_hdr_screen == (hdr_screen != 0) && render_peak == peak_nits)
			return;
		render_wanted = ct_render_direct(t.c_str()) == 0;
		render_text = std::move(t);
		render_hz = refresh_hz > 1.0f ? refresh_hz : 60.0;
		render_hdr_screen = hdr_screen != 0;
		render_peak = peak_nits > 0.0f ? peak_nits : 0.0f;
		render_version++;
	}
	std::lock_guard<std::mutex> lock(live_mutex);
	for(Gl *g : live)
		Access::Wake(g);
}

/** Where the picture goes on the renderer's way: 0 Fit, 1 Zoom, 2 Stretch (ctrender.h), Zoom's amount -1 to 4. */
JNIEXPORT void JNICALL Java_net_gamernova_controltogether_Rendering_nativePlace(JNIEnv *, jclass, jint fit, jfloat zoom)
{
	using namespace picture;
	{
		std::lock_guard<std::mutex> lock(settings_mutex);
		const int f = fit == CT_RENDER_ZOOM || fit == CT_RENDER_STRETCH ? fit : CT_RENDER_FIT;
		if(f == render_fit && zoom == render_zoom)
			return;
		render_fit = f;
		render_zoom = zoom;
		render_version++;
	}
	std::lock_guard<std::mutex> lock(live_mutex);
	for(Gl *g : live)
		Access::Wake(g);
}

/** Whether this build has the renderer (libplacebo). */
JNIEXPORT jboolean JNICALL Java_net_gamernova_controltogether_Rendering_nativeAvailable(JNIEnv *, jclass)
{
	return ct_render_available() ? JNI_TRUE : JNI_FALSE;
}

/** The custom renderer settings' pages (ctrender.h), as this device's OpenGL ES draws them. */
JNIEXPORT jstring JNICALL Java_net_gamernova_controltogether_Rendering_nativeOptions(JNIEnv *env, jclass)
{
	return env->NewStringUTF(ct_render_options(1));
}

/** What the settings add to each picture's delay, in milliseconds (a guide, as ctrender.h says). */
JNIEXPORT jdouble JNICALL Java_net_gamernova_controltogether_Rendering_nativeDelay(JNIEnv *env, jclass, jstring text, jdouble fps,
	jdouble hz)
{
	const char *chars = text ? env->GetStringUTFChars(text, nullptr) : nullptr;
	const double ms = ct_render_added_delay_ms(chars ? chars : "", fps, hz);
	if(chars)
		env->ReleaseStringUTFChars(text, chars);
	return ms;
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
