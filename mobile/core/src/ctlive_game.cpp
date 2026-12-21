// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The game in the live stream's pictures (ctlive.h): where it goes and which part of it shows, the same
// numbers as the desktop's (gui/src/uprightpicture.cpp), and its drawing with OpenGL ES 2 for the app that
// decodes it into an external texture (Android's SurfaceTexture): cut or whole, a blurred and darker copy of
// it behind, an HDR game in the stream's ordinary colours. The functions of OpenGL ES come from the app
// (eglGetProcAddress), so that the core needs neither its headers nor its library.

#include "ctlive.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <type_traits>

// ------------------------------------------------------------------ where it goes

extern "C" void ct_live_game_cut(const ct_live_game *game, int picture_width, int picture_height, int game_width, int game_height,
	ct_live_cut *out)
{
	const float pw = static_cast<float>(std::max(1, picture_width)), ph = static_cast<float>(std::max(1, picture_height));
	const float gw = static_cast<float>(std::max(1, game_width)), gh = static_cast<float>(std::max(1, game_height));
	// Its place, in pixels
	float x = game->x * pw, y = game->y * ph;
	float w = std::max(1.0f, game->w * pw), h = std::max(1.0f, game->h * ph);
	float sx = 0, sy = 0, sw = gw, sh = gh;
	if(game->whole)
	{
		// All of it, as large as fits there, in the middle
		const float s = std::min(w / gw, h / gh);
		x += (w - gw * s) / 2;
		y += (h - gh * s) / 2;
		w = gw * s;
		h = gh * s;
	}
	else
	{
		// The largest part with the place's shape, `zoom` times closer, around the focus, held inside
		const float shape = w / h;
		if(gw / gh > shape)
			sw = gh * shape;
		else
			sh = gw / shape;
		const float zoom = std::max(1.0f, game->zoom);
		sw /= zoom;
		sh /= zoom;
		sx = std::clamp(game->fx * gw - sw / 2, 0.0f, gw - sw);
		sy = std::clamp(game->fy * gh - sh / 2, 0.0f, gh - sh);
	}
	out->sx = sx / gw;
	out->sy = sy / gh;
	out->sw = sw / gw;
	out->sh = sh / gh;
	out->x = x / pw;
	out->y = y / ph;
	out->w = w / pw;
	out->h = h / ph;
}

extern "C" void ct_live_game_wide(ct_live_game *out)
{
	*out = ct_live_game{};
	out->w = out->h = 1;
	out->whole = 1;
	out->zoom = 1;
	out->fx = out->fy = 0.5f;
}

extern "C" void ct_live_game_behind(ct_live_game *out)
{
	ct_live_game_wide(out);
	out->whole = 0;
}

// ------------------------------------------------------------------ its drawing

namespace {

constexpr unsigned kTexture2D = 0x0DE1, kExternal = 0x8D65, kFramebuffer = 0x8D40, kColour0 = 0x8CE0, kComplete = 0x8CD5;
constexpr unsigned kRgba = 0x1908, kByte = 0x1401, kFloat = 0x1406, kStrip = 0x0005, kColourBit = 0x4000;
constexpr unsigned kMin = 0x2801, kMag = 0x2800, kWrapS = 0x2802, kWrapT = 0x2803;
constexpr int kLinear = 0x2601, kEdge = 0x812F;
constexpr unsigned kVertexShader = 0x8B31, kFragmentShader = 0x8B30, kCompiled = 0x8B81, kLinked = 0x8B82;
constexpr unsigned kBoundFramebuffer = 0x8CA6, kPackAlignment = 0x0D05, kTexture0 = 0x84C0, kBlend = 0x0BE2, kScissor = 0x0C11, kArray = 0x8892;

/** The copy behind the game: drawn this small, then made large again softly it is blurred, at next to no cost. */
constexpr int kTinyW = 27, kTinyH = 48;
/** How much of its light it keeps (web/js/live/bridge.js, upright-game). */
constexpr float kBehindLight = 0.42f;

const char *kVertex = R"(
attribute vec2 pos;
uniform vec4 place;
uniform vec4 part;
varying vec2 at;
void main() {
	at = part.xy + pos * part.zw;
	gl_Position = vec4(place.xy + pos * place.zw, 0.0, 1.0);
}
)";

const char *kPrecision = R"(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
varying vec2 at;
)";

const char *kGame = R"(
uniform samplerExternalOES tex;
uniform mat4 tm;
#ifdef HDR
// The light of an HDR game (1.0: the white of an ordinary picture, 203 nits) in the stream's BT.709, its brightest parts rolled off
vec3 light(vec3 e) {
#if HDR == 18
	vec3 low = e * e / 3.0, high = (exp((e - 0.55991073) / 0.17883277) + 0.28466892) / 12.0;
	vec3 s = mix(low, high, step(0.5, e));
	return s * pow(max(dot(s, vec3(0.2627, 0.6780, 0.0593)), 0.000001), 0.2) * 4.9261;
#else
	vec3 p = pow(max(e, 0.0), vec3(0.0126833));
	return pow(max(p - 0.8359375, 0.0) / (18.8515625 - 18.6875 * p), vec3(6.2773946)) * 49.2611;
#endif
}
vec3 ordinary(vec3 e) {
	vec3 c = mat3(1.6605, -0.1246, -0.0182, -0.5876, 1.1329, -0.1006, -0.0728, -0.0083, 1.1187) * light(e);
	c = max(c, 0.0);
	float m = max(max(c.r, c.g), max(c.b, 0.0001));
	float rolled = m <= 0.7 ? m : 0.7 + 0.3 * (1.0 - exp((0.7 - m) / 0.3));
	return pow(c * rolled / m, vec3(0.4545));
}
#else
vec3 ordinary(vec3 e) { return e; }
#endif
vec3 game(vec2 p) { return ordinary(texture2D(tex, (tm * vec4(p, 0.0, 1.0)).xy).rgb); }
)";

const char *kOnce = R"(
void main() { gl_FragColor = vec4(game(at), 1.0); }
)";

/** One pixel of the tiny copy: the mean of what it stands for. */
const char *kSmall = R"(
uniform vec2 pixel;
void main() {
	vec3 sum = vec3(0.0);
	for(int y = 0; y < 8; y++)
		for(int x = 0; x < 8; x++)
			sum += game(at + pixel * ((vec2(float(x), float(y)) + 0.5) / 8.0 - 0.5));
	gl_FragColor = vec4(sum / 64.0, 1.0);
}
)";

/** The tiny copy large and soft: a cubic B-spline in four reads. */
const char *kSoft = R"(
uniform sampler2D tex;
uniform vec2 size;
uniform float light;
void main() {
	vec2 q = at * size - 0.5;
	vec2 i = floor(q), f = q - i, g = 1.0 - f;
	vec2 w0 = g * g * g / 6.0;
	vec2 w1 = (4.0 - 6.0 * f * f + 3.0 * f * f * f) / 6.0;
	vec2 w3 = f * f * f / 6.0;
	vec2 w2 = 1.0 - w0 - w1 - w3;
	vec2 near = w0 + w1, far = w2 + w3;
	vec2 a = (i - 0.5 + w1 / near) / size, b = (i + 1.5 + w3 / far) / size;
	vec3 c = near.y * (near.x * texture2D(tex, a).rgb + far.x * texture2D(tex, vec2(b.x, a.y)).rgb)
		+ far.y * (near.x * texture2D(tex, vec2(a.x, b.y)).rgb + far.x * texture2D(tex, b).rgb);
	gl_FragColor = vec4(c * light, 1.0);
}
)";

} // namespace

/** One OpenGL ES context's (the caller's, current on its thread). */
struct ct_live_gl
{
	explicit ct_live_gl(void *(*get_proc)(const char *)) : proc(get_proc) {}

	bool Load()
	{
		bool ok = true;
		auto load = [&](auto &f, const char *name) {
			f = reinterpret_cast<std::decay_t<decltype(f)>>(proc(name));
			ok = ok && f;
		};
		load(create_shader, "glCreateShader");
		load(shader_source, "glShaderSource");
		load(compile, "glCompileShader");
		load(shader_iv, "glGetShaderiv");
		load(delete_shader, "glDeleteShader");
		load(create_program, "glCreateProgram");
		load(attach, "glAttachShader");
		load(bind_attrib, "glBindAttribLocation");
		load(link, "glLinkProgram");
		load(program_iv, "glGetProgramiv");
		load(delete_program, "glDeleteProgram");
		load(use, "glUseProgram");
		load(uniform_at, "glGetUniformLocation");
		load(uniform_i, "glUniform1i");
		load(uniform_f, "glUniform1f");
		load(uniform_2f, "glUniform2f");
		load(uniform_4f, "glUniform4f");
		load(uniform_m4, "glUniformMatrix4fv");
		load(attrib, "glVertexAttribPointer");
		load(enable_attrib, "glEnableVertexAttribArray");
		load(bind_buffer, "glBindBuffer");
		load(gen_textures, "glGenTextures");
		load(delete_textures, "glDeleteTextures");
		load(active_texture, "glActiveTexture");
		load(bind_texture, "glBindTexture");
		load(tex_param, "glTexParameteri");
		load(tex_image, "glTexImage2D");
		load(gen_framebuffers, "glGenFramebuffers");
		load(delete_framebuffers, "glDeleteFramebuffers");
		load(bind_framebuffer, "glBindFramebuffer");
		load(framebuffer_texture, "glFramebufferTexture2D");
		load(check_framebuffer, "glCheckFramebufferStatus");
		load(get_iv, "glGetIntegerv");
		load(viewport, "glViewport");
		load(clear_colour, "glClearColor");
		load(clear, "glClear");
		load(disable, "glDisable");
		load(draw, "glDrawArrays");
		load(pixel_store, "glPixelStorei");
		load(read_pixels, "glReadPixels");
		return ok;
	}

	~ct_live_gl()
	{
		for(unsigned p : { once, small, soft })
			if(p)
				delete_program(p);
		tiny.Free(*this);
		still.Free(*this);
	}

	/** A picture of its own to draw into. */
	struct Target
	{
		unsigned texture = 0, framebuffer = 0;
		int width = 0, height = 0;

		/** Bound afterwards; false where it cannot be drawn into. */
		bool Bind(ct_live_gl &gl, int w, int h)
		{
			if(texture && (w != width || h != height))
				Free(gl);
			if(!texture)
			{
				gl.gen_textures(1, &texture);
				gl.bind_texture(kTexture2D, texture);
				gl.tex_param(kTexture2D, kMin, kLinear);
				gl.tex_param(kTexture2D, kMag, kLinear);
				gl.tex_param(kTexture2D, kWrapS, kEdge);
				gl.tex_param(kTexture2D, kWrapT, kEdge);
				gl.tex_image(kTexture2D, 0, static_cast<int>(kRgba), w, h, 0, kRgba, kByte, nullptr);
				gl.gen_framebuffers(1, &framebuffer);
				gl.bind_framebuffer(kFramebuffer, framebuffer);
				gl.framebuffer_texture(kFramebuffer, kColour0, kTexture2D, texture, 0);
				width = w;
				height = h;
			}
			gl.bind_framebuffer(kFramebuffer, framebuffer);
			return gl.check_framebuffer(kFramebuffer) == kComplete;
		}

		void Free(ct_live_gl &gl)
		{
			if(framebuffer)
				gl.delete_framebuffers(1, &framebuffer);
			if(texture)
				gl.delete_textures(1, &texture);
			texture = framebuffer = 0;
		}
	};

	unsigned Shader(unsigned type, const std::string &text)
	{
		const unsigned s = create_shader(type);
		const char *source = text.c_str();
		shader_source(s, 1, &source, nullptr);
		compile(s);
		int ok = 0;
		shader_iv(s, kCompiled, &ok);
		if(ok)
			return s;
		delete_shader(s);
		return 0;
	}

	unsigned Program(const std::string &fragment)
	{
		const unsigned vs = Shader(kVertexShader, kVertex), fs = Shader(kFragmentShader, fragment);
		unsigned p = 0;
		if(vs && fs)
		{
			p = create_program();
			attach(p, vs);
			attach(p, fs);
			bind_attrib(p, 0, "pos");
			link(p);
			int ok = 0;
			program_iv(p, kLinked, &ok);
			if(!ok)
			{
				delete_program(p);
				p = 0;
			}
		}
		if(vs)
			delete_shader(vs);
		if(fs)
			delete_shader(fs);
		return p;
	}

	/** The programs for a game with these colours (16: PQ, 18: HLG, anything else as it is). */
	bool Programs(int transfer)
	{
		const int hdr = transfer == 16 || transfer == 18 ? transfer : 0;
		if(once && small && soft && hdr == made_for)
			return true;
		for(unsigned *p : { &once, &small })
		{
			if(*p)
				delete_program(*p);
			*p = 0;
		}
		const std::string head = std::string("#extension GL_OES_EGL_image_external : require\n")
			+ (hdr ? "#define HDR " + std::to_string(hdr) + "\n" : std::string()) + kPrecision + kGame;
		once = Program(head + kOnce);
		small = Program(head + kSmall);
		if(!soft)
			soft = Program(std::string(kPrecision) + kSoft);
		made_for = hdr;
		return once && small && soft;
	}

	/** A rectangle, from 0..1 of the picture and of what is drawn, both from the top left. */
	void Rect(unsigned program, float x, float y, float w, float h, float sx, float sy, float sw, float sh)
	{
		static const float corners[] = { 0, 0, 1, 0, 0, 1, 1, 1 };
		bind_buffer(kArray, 0);
		attrib(0, 2, kFloat, 0, 0, corners);
		enable_attrib(0);
		// OpenGL counts from the bottom left, the picture as well as what a SurfaceTexture's matrix takes
		uniform_4f(uniform_at(program, "place"), x * 2 - 1, 1 - (y + h) * 2, w * 2, h * 2);
		uniform_4f(uniform_at(program, "part"), sx, 1 - (sy + sh), sw, sh);
		draw(kStrip, 0, 4);
	}

	bool Draw(unsigned texture, const float matrix[16], int game_width, int game_height, int transfer, const ct_live_game &game, int width, int height)
	{
		if(!Programs(transfer) || width <= 0 || height <= 0)
			return false;
		disable(kBlend);
		disable(kScissor);
		active_texture(kTexture0);
		ct_live_cut cut;
		ct_live_game_cut(&game, width, height, game_width, game_height, &cut);
		const float slack = 0.0005f;
		const bool everywhere = cut.x <= slack && cut.y <= slack && cut.x + cut.w >= 1 - slack && cut.y + cut.h >= 1 - slack;
		if(!everywhere)
		{
			bool behind = false;
			if(game.blurred)
			{
				int target = 0;
				get_iv(kBoundFramebuffer, &target);
				ct_live_game all;
				ct_live_game_behind(&all);
				ct_live_cut c;
				ct_live_game_cut(&all, width, height, game_width, game_height, &c);
				behind = tiny.Bind(*this, kTinyW, kTinyH);
				if(behind)
				{
					viewport(0, 0, kTinyW, kTinyH);
					use(small);
					bind_texture(kExternal, texture);
					uniform_i(uniform_at(small, "tex"), 0);
					uniform_m4(uniform_at(small, "tm"), 1, 0, matrix);
					uniform_2f(uniform_at(small, "pixel"), c.sw / kTinyW, c.sh / kTinyH);
					Rect(small, 0, 0, 1, 1, c.sx, c.sy, c.sw, c.sh);
				}
				bind_framebuffer(kFramebuffer, static_cast<unsigned>(target));
			}
			viewport(0, 0, width, height);
			if(behind)
			{
				use(soft);
				bind_texture(kTexture2D, tiny.texture);
				uniform_i(uniform_at(soft, "tex"), 0);
				uniform_2f(uniform_at(soft, "size"), kTinyW, kTinyH);
				uniform_f(uniform_at(soft, "light"), kBehindLight);
				Rect(soft, 0, 0, 1, 1, 0, 0, 1, 1);
			}
			else
			{
				clear_colour(0, 0, 0, 1);
				clear(kColourBit);
			}
		}
		viewport(0, 0, width, height);
		use(once);
		bind_texture(kExternal, texture);
		uniform_i(uniform_at(once, "tex"), 0);
		uniform_m4(uniform_at(once, "tm"), 1, 0, matrix);
		Rect(once, cut.x, cut.y, cut.w, cut.h, cut.sx, cut.sy, cut.sw, cut.sh);
		return true;
	}

	bool Still(unsigned texture, const float matrix[16], int game_width, int game_height, int transfer, uint8_t *rgba, int width, int height)
	{
		int target = 0;
		get_iv(kBoundFramebuffer, &target);
		ct_live_game all;
		ct_live_game_wide(&all);
		const bool ok = still.Bind(*this, width, height) && Draw(texture, matrix, game_width, game_height, transfer, all, width, height);
		if(ok)
		{
			pixel_store(kPackAlignment, 4);
			read_pixels(0, 0, width, height, kRgba, kByte, rgba);
			// The top row first
			const size_t row = static_cast<size_t>(width) * 4;
			for(int y = 0; y < height / 2; y++)
				std::swap_ranges(rgba + row * y, rgba + row * (y + 1), rgba + row * (height - 1 - y));
		}
		bind_framebuffer(kFramebuffer, static_cast<unsigned>(target));
		return ok;
	}

	void *(*proc)(const char *);
	unsigned once = 0, small = 0, soft = 0;
	int made_for = -1;
	Target tiny, still;

	unsigned (*create_shader)(unsigned) = nullptr;
	void (*shader_source)(unsigned, int, const char *const *, const int *) = nullptr;
	void (*compile)(unsigned) = nullptr;
	void (*shader_iv)(unsigned, unsigned, int *) = nullptr;
	void (*delete_shader)(unsigned) = nullptr;
	unsigned (*create_program)() = nullptr;
	void (*attach)(unsigned, unsigned) = nullptr;
	void (*bind_attrib)(unsigned, unsigned, const char *) = nullptr;
	void (*link)(unsigned) = nullptr;
	void (*program_iv)(unsigned, unsigned, int *) = nullptr;
	void (*delete_program)(unsigned) = nullptr;
	void (*use)(unsigned) = nullptr;
	int (*uniform_at)(unsigned, const char *) = nullptr;
	void (*uniform_i)(int, int) = nullptr;
	void (*uniform_f)(int, float) = nullptr;
	void (*uniform_2f)(int, float, float) = nullptr;
	void (*uniform_4f)(int, float, float, float, float) = nullptr;
	void (*uniform_m4)(int, int, unsigned char, const float *) = nullptr;
	void (*attrib)(unsigned, int, unsigned, unsigned char, int, const void *) = nullptr;
	void (*enable_attrib)(unsigned) = nullptr;
	void (*bind_buffer)(unsigned, unsigned) = nullptr;
	void (*gen_textures)(int, unsigned *) = nullptr;
	void (*delete_textures)(int, const unsigned *) = nullptr;
	void (*active_texture)(unsigned) = nullptr;
	void (*bind_texture)(unsigned, unsigned) = nullptr;
	void (*tex_param)(unsigned, unsigned, int) = nullptr;
	void (*tex_image)(unsigned, int, int, int, int, int, unsigned, unsigned, const void *) = nullptr;
	void (*gen_framebuffers)(int, unsigned *) = nullptr;
	void (*delete_framebuffers)(int, const unsigned *) = nullptr;
	void (*bind_framebuffer)(unsigned, unsigned) = nullptr;
	void (*framebuffer_texture)(unsigned, unsigned, unsigned, unsigned, int) = nullptr;
	unsigned (*check_framebuffer)(unsigned) = nullptr;
	void (*get_iv)(unsigned, int *) = nullptr;
	void (*viewport)(int, int, int, int) = nullptr;
	void (*clear_colour)(float, float, float, float) = nullptr;
	void (*clear)(unsigned) = nullptr;
	void (*disable)(unsigned) = nullptr;
	void (*draw)(unsigned, int, int) = nullptr;
	void (*pixel_store)(unsigned, int) = nullptr;
	void (*read_pixels)(int, int, int, int, unsigned, unsigned, void *) = nullptr;
};

extern "C" {

ct_live_gl *ct_live_gl_new(void *(*get_proc)(const char *name))
{
	auto *gl = new ct_live_gl(get_proc);
	if(gl->Load() && gl->Programs(0))
		return gl;
	delete gl;
	return nullptr;
}

void ct_live_gl_free(ct_live_gl *gl) { delete gl; }

int ct_live_gl_draw(ct_live_gl *gl, unsigned texture, const float matrix[16], int game_width, int game_height, int transfer,
	const ct_live_game *game, int width, int height)
{
	return gl->Draw(texture, matrix, game_width, game_height, transfer, *game, width, height) ? 1 : 0;
}

int ct_live_gl_still(ct_live_gl *gl, unsigned texture, const float matrix[16], int game_width, int game_height, int transfer,
	uint8_t *rgba, int width, int height)
{
	return gl->Still(texture, matrix, game_width, game_height, transfer, rgba, width, height) ? 1 : 0;
}

} // extern "C"
