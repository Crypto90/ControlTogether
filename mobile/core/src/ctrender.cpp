// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The desktop's renderer for the phones (ctrender.h): libplacebo as gui/src/qmlmainwindow.cpp uses
// it. The presets are its render params, Custom its options over the default preset (the desktop's
// placebo_settings, applied in the same order), the spatial presets the same mpv shaders
// (gui/res/shaders, built in), Smoother motion its frame queue and mixers and gui/src/framegen.cpp
// itself, Your screen the same display target. What differs is how a picture gets in: Android's
// SurfaceTexture gives RGB, which a pass of ours turns back into the stream's luma and chroma (so
// that the luma shaders, the plane scalers and debanding work on planes as on the desktop); iOS
// gives the decoded planes themselves.

#include "ctrender.h"
#include "ctmobile.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {

void (*logger)(const char *line) = nullptr;

void Log(const char *format, ...)
{
	if(!logger)
		return;
	char line[768];
	va_list args;
	va_start(args, format);
	std::vsnprintf(line, sizeof(line), format, args);
	va_end(args);
	logger(line);
}

/** The quality presets, as the desktop's Settings › Picture › Quality preset. */
enum class Preset { Fast, Default, HighQuality, Spatial, AdvancedSpatial, Custom };

Preset PresetOf(const std::string &s)
{
	if(s == "fast")
		return Preset::Fast;
	if(s == "default")
		return Preset::Default;
	if(s == "high_quality_spatial")
		return Preset::Spatial;
	if(s == "high_quality_advanced_spatial")
		return Preset::AdvancedSpatial;
	if(s == "custom")
		return Preset::Custom;
	return Preset::HighQuality; // the desktop's default
}

const char *PresetName(Preset p)
{
	switch(p)
	{
		case Preset::Fast: return "Fast";
		case Preset::Default: return "Default";
		case Preset::HighQuality: return "High quality";
		case Preset::Spatial: return "HQ + spatial";
		case Preset::AdvancedSpatial: return "HQ + advanced spatial";
		case Preset::Custom: return "Custom";
	}
	return "High quality";
}

struct Settings
{
	std::string preset = "high_quality";
	bool vsync = false;
	bool queue = false; // Frame delivery: Frame queue
	int smooth = 0;     // Smoother motion: 0 Off, 1 Blend pictures, 2 Generate pictures
	std::string mixer = "oversample";
	int prim = 0, trc = 0, peak = 0, contrast = 0;
	bool colours = false;
	ct_picture_adjust adjust = { 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f };
	/** The custom renderer settings that were set (the desktop's placebo_settings), by name: applied in this order. */
	std::map<std::string, std::string> custom;
};

bool Yes(const std::string &v) { return v == "yes" || v == "1" || v == "true"; }

Settings Parse(const char *text)
{
	Settings s;
	if(!text)
		return s;
	const char *p = text;
	while(*p)
	{
		const char *end = std::strchr(p, '\n');
		std::string line = end ? std::string(p, end - p) : std::string(p);
		p = end ? end + 1 : p + line.size();
		while(!line.empty() && (line.back() == '\r' || line.back() == ' '))
			line.pop_back();
		const size_t eq = line.find('=');
		if(eq == std::string::npos || eq == 0)
			continue;
		const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
		const float f = static_cast<float>(std::atof(v.c_str()));
		const int i = std::atoi(v.c_str());
		if(k == "preset")
			s.preset = v;
		else if(k == "vsync")
			s.vsync = Yes(v);
		else if(k == "frame_queue")
			s.queue = Yes(v);
		else if(k == "smooth_motion")
			s.smooth = std::clamp(i, 0, 2);
		else if(k == "frame_mixer")
			s.mixer = v;
		else if(k == "target_prim")
			s.prim = std::max(0, i);
		else if(k == "target_trc")
			s.trc = std::max(0, i);
		else if(k == "target_peak")
			s.peak = std::max(0, i);
		else if(k == "target_contrast")
			s.contrast = std::max(-1, i);
		else if(k == "colours")
			s.colours = Yes(v);
		else if(k == "brightness")
			s.adjust.brightness = f;
		else if(k == "contrast")
			s.adjust.contrast = f;
		else if(k == "saturation")
			s.adjust.saturation = f;
		else if(k == "hue")
			s.adjust.hue = f;
		else if(k == "gamma")
			s.adjust.gamma = f;
		else if(k == "temperature")
			s.adjust.temperature = f;
		else if(k.rfind("placebo.", 0) == 0 && k.size() > 8)
			s.custom[k.substr(8)] = v;
	}
	return s;
}

bool ColoursApply(const Settings &s) { return s.colours && !ct_picture_is_neutral(&s.adjust); }

/** The desktop's wants_direct_delivery(): smoother motion takes the queue whatever Frame delivery says. */
bool Queued(const Settings &s) { return s.queue || s.smooth != 0; }

bool Direct(const Settings &s)
{
	return PresetOf(s.preset) == Preset::Fast && !s.vsync && !Queued(s) && s.prim == 0 && s.trc == 0 && s.peak == 0
		&& s.contrast == 0 && !ColoursApply(s);
}

/** Custom's upscaler is one of the shaders (the desktop's uses_custom_upscale_hook()). */
int CustomHook(const Settings &s)
{
	const auto it = s.custom.find("upscaler");
	if(it == s.custom.end())
		return 0;
	if(it->second == "fsr")
		return 1;
	if(it->second == "fsrcnnx_x2_8_0_4_1")
		return 2;
	if(it->second == "fsrcnnx_x2_16_0_4_1")
		return 3;
	return 0;
}

} // namespace

extern "C" int ct_render_direct(const char *settings) { return Direct(Parse(settings)) ? 1 : 0; }

extern "C" double ct_render_added_delay_ms(const char *settings, double stream_fps, double refresh_hz)
{
	const Settings s = Parse(settings);
	const double picture = 1000.0 / std::max(1.0, stream_fps > 0 ? stream_fps : 60.0);
	const double refresh = 1000.0 / std::max(1.0, refresh_hz > 0 ? refresh_hz : 60.0);
	double ms = 0.0;
	// The queue shows each picture at the refresh after its time (the desktop's pts + one refresh)
	if(Queued(s))
		ms += refresh;
	// Pictures in between need the next picture before its time: one picture later (the desktop's)
	if(s.smooth == 2)
		ms += picture;
	// Waiting for the refresh: half of one, on average
	if(s.vsync)
		ms += refresh / 2.0;
	return ms;
}

extern "C" void ct_render_set_logger(void (*l)(const char *line)) { logger = l; }

extern "C" void ct_render_box(int fit, double zoom, double view_w, double view_h, double pic_w, double pic_h, double box[4])
{
	if(!box)
		return;
	box[0] = 0.0;
	box[1] = 0.0;
	box[2] = view_w;
	box[3] = view_h;
	if(fit == CT_RENDER_STRETCH || !(pic_w > 0.0) || !(pic_h > 0.0) || !(view_w > 0.0) || !(view_h > 0.0))
		return;
	const double sx = view_w / pic_w, sy = view_h / pic_h;
	double s = std::min(sx, sy);
	if(fit == CT_RENDER_ZOOM)
	{
		// The page's zoomScale (web/js/app.js)
		const double z = std::max(-1.0, std::min(4.0, std::isfinite(zoom) ? zoom : 0.0));
		s *= z >= 0.0 ? 1.0 + z : 1.0 + (std::max(sx, sy) / std::min(sx, sy) - 1.0) * -z;
	}
	const double w = pic_w * s, h = pic_h * s;
	box[0] = (view_w - w) / 2.0;
	box[1] = (view_h - h) / 2.0;
	box[2] = w;
	box[3] = h;
}

#ifdef CTMOBILE_PLACEBO

#if defined(CTMOBILE_PLACEBO_VULKAN)
#define VK_USE_PLATFORM_METAL_EXT 1
#include <libplacebo/vulkan.h>
#endif
#if defined(CTMOBILE_PLACEBO_GL)
#include <libplacebo/opengl.h>
#endif
#include <libplacebo/dispatch.h>
#include <libplacebo/options.h>
#include <libplacebo/renderer.h>
#include <libplacebo/shaders/custom.h>
#include <libplacebo/swapchain.h>
#include <libplacebo/utils/frame_queue.h>

#include "framegen.h"

// kShaderFsr, kShaderFsrcnnx8, kShaderFsrcnnx16: gui/res/shaders, made into strings by CMakeLists.txt
#include "ct_render_shaders.inc"

namespace {

void PlaceboLog(void *, enum pl_log_level level, const char *msg)
{
	Log("renderer (libplacebo%s): %s", level <= PL_LOG_ERR ? ", error" : level == PL_LOG_WARN ? ", warning" : "", msg);
}

pl_log MakeLog()
{
	// libplacebo's pl_..._params() macros take a compound literal's address, which C++ refuses
	const pl_log_params params = { .log_cb = PlaceboLog, .log_level = PL_LOG_WARN };
	return pl_log_create(PL_API_VER, &params);
}

/** A picture of the stream on the graphics chip: its luma and its chroma (half the size). */
struct Slot
{
	ct_render *owner = nullptr;
	pl_tex tex[2] = {};
	int w = 0, h = 0;
	int bits = 8;
	bool rendered = false; // made by our pass (Android), not uploaded (iOS)
	bool busy = false;     // in the queue, or the picture shown
	uint64_t id = 0;
	struct pl_color_repr repr = {};
	struct pl_color_space color = {};
	enum pl_chroma_location chroma = PL_CHROMA_UNKNOWN;
	enum pl_field field = PL_FIELD_NONE;
};

struct FgPicture
{
	pl_tex tex = nullptr;
	uint64_t signature = 0;
	uint64_t used = 0;
};

enum pl_color_primaries Primaries(int h273)
{
	switch(h273)
	{
		case 1: return PL_COLOR_PRIM_BT_709;
		case 5: return PL_COLOR_PRIM_BT_601_625;
		case 6: case 7: return PL_COLOR_PRIM_BT_601_525;
		case 9: return PL_COLOR_PRIM_BT_2020;
		case 12: return PL_COLOR_PRIM_DISPLAY_P3;
		default: return PL_COLOR_PRIM_UNKNOWN; // inferred, as for a stream that says nothing on the desktop
	}
}

enum pl_color_transfer Transfer(int h273)
{
	switch(h273)
	{
		case 1: case 6: case 14: case 15: return PL_COLOR_TRC_BT_1886;
		case 8: return PL_COLOR_TRC_LINEAR;
		case 13: return PL_COLOR_TRC_SRGB;
		case 16: return PL_COLOR_TRC_PQ;
		case 18: return PL_COLOR_TRC_HLG;
		default: return PL_COLOR_TRC_UNKNOWN;
	}
}

enum pl_color_system System(int h273, int height)
{
	switch(h273)
	{
		case 1: return PL_COLOR_SYSTEM_BT_709;
		case 5: case 6: return PL_COLOR_SYSTEM_BT_601;
		case 7: return PL_COLOR_SYSTEM_SMPTE_240M;
		case 9: return PL_COLOR_SYSTEM_BT_2020_NC;
		case 10: return PL_COLOR_SYSTEM_BT_2020_C;
		default: return height >= 720 ? PL_COLOR_SYSTEM_BT_709 : PL_COLOR_SYSTEM_BT_601;
	}
}

// The luma from R'G'B' and back to chroma: what Android's sampler of the SurfaceTexture undid
const char *kLumaBody = R"(
	vec2 st = vec2(ct_pos.x, 1.0 - ct_pos.y);
	vec2 uv = vec2(dot(ct_tx, vec3(st, 1.0)), dot(ct_ty, vec3(st, 1.0)));
	color = vec4(dot(texture(ct_src, uv).rgb, ct_k), 0.0, 0.0, 1.0);
)";
// At half the size each pixel's middle is the corner of four of the picture's: one linear tap is their mean
const char *kChromaBody = R"(
	vec2 st = vec2(ct_pos.x, 1.0 - ct_pos.y);
	vec2 uv = vec2(dot(ct_tx, vec3(st, 1.0)), dot(ct_ty, vec3(st, 1.0)));
	vec3 c = texture(ct_src, uv).rgb;
	float y = dot(c, ct_k);
	color = vec4((c.b - y) * ct_cb + ct_mid, (c.r - y) * ct_cr + ct_mid, 0.0, 1.0);
)";

} // namespace

struct ct_render
{
	pl_log log = nullptr;
	pl_gpu gpu = nullptr;
	pl_swapchain sw = nullptr;
	bool sw_vsync = false;
#if defined(CTMOBILE_PLACEBO_GL)
	pl_opengl gl = nullptr;
	pl_tex oes = nullptr;
	unsigned int oes_id = 0;
	int oes_w = 0, oes_h = 0;
#endif
#if defined(CTMOBILE_PLACEBO_VULKAN)
	pl_vk_inst inst = nullptr;
	VkSurfaceKHR surface = VK_NULL_HANDLE;
	pl_vulkan vk = nullptr;
#endif
	pl_renderer renderer = nullptr;
	pl_queue queue = nullptr;
	pl_dispatch dispatch = nullptr;
	pl_options opts = nullptr;
	const struct pl_hook *fsr = nullptr, *fsrcnnx8 = nullptr, *fsrcnnx16 = nullptr;

	Settings settings;
	std::string settings_text;
	bool built = false;
	struct pl_render_params params = {};
	struct pl_color_adjustment adjust = {};
	const struct pl_hook *hook = nullptr;

	std::vector<Slot *> slots;
	Slot *current = nullptr;
	bool current_new = false;
	bool queued = false; // the frames go through the queue
	uint64_t next_id = 1;
	uint64_t shown_id = 0;

	// The stream's timeline: steady steps, kept near the pictures' arrival
	double origin = -1.0, last_pts = 0.0, last_arrival = -1.0, interval = 1.0 / 60.0;
	double queue_last_pts = 0.0;

	int width = 0, height = 0;
	double hz = 60.0;
	bool hdr = false;
	float screen_peak = 0.0f;
	int fit = CT_RENDER_FIT; // where the picture goes (ct_render_place)
	double zoom = 0.0;
	ct_video_color colour = {};
	bool have_colour = false;

	// Smoother motion › Generate pictures: gui/src/framegen.cpp, as renderFrameGen() drives it
	FrameGen *fg = nullptr;
	bool fg_failed = false;
	FgPicture fg_pictures[4];
	pl_tex fg_out = nullptr;
	uint64_t fg_pair[2] = {};
	uint64_t fg_tick = 0;
	int fg_w = 0, fg_h = 0;
	double fg_phase_c = 0.0, fg_phase_s = 0.0;
	int fg_made = 0;

	std::string description;
	int failures = 0;
	bool out_hdr = false; // the last picture went out as HDR (ct_render_output_hdr)
};

namespace {

void Release(Slot *s)
{
	if(s)
		s->busy = false;
}

void FreeSlots(ct_render *r)
{
	for(Slot *s : r->slots)
	{
		for(pl_tex &t : s->tex)
			pl_tex_destroy(r->gpu, &t);
		delete s;
	}
	r->slots.clear();
	r->current = nullptr;
}

pl_fmt PlaneFmt(ct_render *r, int comps, int bits, bool render)
{
	const enum pl_fmt_caps caps = static_cast<enum pl_fmt_caps>(PL_FMT_CAP_SAMPLEABLE | PL_FMT_CAP_LINEAR
		| (render ? PL_FMT_CAP_RENDERABLE : 0));
	pl_fmt f = nullptr;
	if(bits > 8)
	{
		f = pl_find_fmt(r->gpu, PL_FMT_UNORM, comps, 16, render ? 0 : 16, caps);
		if(!f && render)
			f = pl_find_fmt(r->gpu, PL_FMT_FLOAT, comps, 16, 0, caps);
	}
	if(!f)
		f = pl_find_fmt(r->gpu, PL_FMT_UNORM, comps, 8, render ? 0 : 8, caps);
	return f;
}

/** A free picture of this size, made when there is none: at most ten (the queue's and the one shown). */
Slot *TakeSlot(ct_render *r, int w, int h, int bits, bool render)
{
	Slot *pick = nullptr;
	for(Slot *s : r->slots)
	{
		if(!s->busy && s->w == w && s->h == h && s->bits == bits && s->rendered == render)
			return s;
		if(!s->busy && !pick)
			pick = s;
	}
	if(!pick)
	{
		if(r->slots.size() >= 10)
			return nullptr;
		pick = new Slot;
		pick->owner = r;
		r->slots.push_back(pick);
	}
	pl_fmt luma = PlaneFmt(r, 1, bits, render), chroma = PlaneFmt(r, 2, bits, render);
	if(!luma || !chroma)
		return nullptr;
	const int cw = (w + 1) / 2, ch = (h + 1) / 2;
	struct pl_tex_params p = {};
	p.sampleable = true;
	p.renderable = render;
	p.host_writable = !render;
	p.w = w;
	p.h = h;
	p.format = luma;
	if(!pl_tex_recreate(r->gpu, &pick->tex[0], &p))
		return nullptr;
	p.w = cw;
	p.h = ch;
	p.format = chroma;
	if(!pl_tex_recreate(r->gpu, &pick->tex[1], &p))
		return nullptr;
	pick->w = w;
	pick->h = h;
	pick->bits = bits;
	pick->rendered = render;
	return pick;
}

void FrameOf(const Slot &s, struct pl_frame *f)
{
	*f = {};
	f->num_planes = 2;
	f->planes[0].texture = s.tex[0];
	f->planes[0].components = 1;
	f->planes[0].component_mapping[0] = PL_CHANNEL_Y;
	f->planes[1].texture = s.tex[1];
	f->planes[1].components = 2;
	f->planes[1].component_mapping[0] = PL_CHANNEL_CB;
	f->planes[1].component_mapping[1] = PL_CHANNEL_CR;
	f->repr = s.repr;
	f->color = s.color;
	f->crop = { 0.0f, 0.0f, static_cast<float>(s.w), static_cast<float>(s.h) };
	pl_frame_set_chroma_location(f, s.chroma);
}

bool MapFrame(pl_gpu, pl_tex *, const struct pl_source_frame *src, struct pl_frame *out)
{
	FrameOf(*static_cast<const Slot *>(src->frame_data), out);
	return true;
}

void UnmapFrame(pl_gpu, struct pl_frame *, const struct pl_source_frame *src) { Release(static_cast<Slot *>(src->frame_data)); }
void DiscardFrame(const struct pl_source_frame *src) { Release(static_cast<Slot *>(src->frame_data)); }

struct pl_color_space StreamColour(const ct_render *r)
{
	struct pl_color_space c = {};
	if(r->have_colour)
	{
		c.primaries = Primaries(r->colour.primaries);
		c.transfer = Transfer(r->colour.transfer);
		if(r->colour.hdr && c.primaries == PL_COLOR_PRIM_UNKNOWN)
			c.primaries = PL_COLOR_PRIM_BT_2020;
	}
	return c;
}

/** A steady step for each picture, near when it came; a gap or a jump starts again from its arrival. */
double Timeline(ct_render *r, double t)
{
	if(r->origin < 0.0)
	{
		r->origin = t;
		r->last_pts = 0.0;
		r->last_arrival = 0.0;
		return 0.0;
	}
	const double rel = t - r->origin;
	const double d = rel - r->last_arrival;
	if(d > 0.002 && d < 0.2)
		r->interval = r->interval * 0.9 + d * 0.1;
	r->last_arrival = rel;
	double next = r->last_pts + r->interval;
	if(std::fabs(rel - next) > 1.5 * r->interval)
		next = rel;
	else
		next += (rel - next) * 0.05;
	if(next <= r->last_pts)
		next = r->last_pts + r->interval * 0.25;
	r->last_pts = next;
	return next;
}

void StopQueue(ct_render *r)
{
	if(r->queue)
		pl_queue_reset(r->queue);
	r->origin = -1.0;
	r->queue_last_pts = 0.0;
}

void Enqueue(ct_render *r, Slot *s, double t)
{
	s->id = r->next_id++;
	s->busy = true;
	const double pts = Timeline(r, t);
	if(r->queued)
	{
		struct pl_source_frame f = {};
		f.pts = pts;
		f.duration = static_cast<float>(r->interval);
		f.first_field = r->params.deinterlace_params ? s->field : PL_FIELD_NONE; // as the desktop's
		f.frame_data = s;
		f.map = MapFrame;
		f.unmap = UnmapFrame;
		f.discard = DiscardFrame;
		pl_queue_push(r->queue, &f);
	}
	else
	{
		Release(r->current);
		r->current = s;
		r->current_new = true;
	}
}

const struct pl_filter_config *Mixer(const Settings &s)
{
	switch(s.smooth)
	{
		case 0: return nullptr;
		case 2: return pl_find_filter_config("linear", PL_FILTER_FRAME_MIXING); // blended where none can be made
		default: break;
	}
	const char *name = s.mixer == "hermite" || s.mixer == "linear" || s.mixer == "cubic" ? s.mixer.c_str() : "oversample";
	return pl_find_filter_config(name, PL_FILTER_FRAME_MIXING);
}

/** The preset's render params, as the desktop's switch over video_preset (qmlmainwindow.cpp). */
void Build(ct_render *r)
{
	const Settings &s = r->settings;
	const Preset preset = PresetOf(s.preset);
	switch(preset)
	{
		case Preset::Fast:
			r->params = pl_render_fast_params;
			break;
		case Preset::Default:
			r->params = pl_render_default_params;
			break;
		case Preset::HighQuality:
		case Preset::Spatial:
		case Preset::AdvancedSpatial:
			r->params = pl_render_high_quality_params;
			break;
		case Preset::Custom:
		{
			pl_options_reset(r->opts, &pl_render_default_params);
			const bool hook = CustomHook(s) != 0;
			bool invalid = false;
			for(const auto &kv : s.custom)
			{
				if((kv.first == "upscaler" || kv.first == "plane_upscaler") && hook)
					continue;
				if(!pl_options_set_str(r->opts, kv.first.c_str(), kv.second.c_str()))
				{
					invalid = true;
					Log("renderer: the custom setting %s=%s was not taken", kv.first.c_str(), kv.second.c_str());
				}
			}
			Log(invalid ? "renderer: custom settings, one or more not taken" : "renderer: custom settings taken (%d)",
				static_cast<int>(s.custom.size()));
			r->params = r->opts->params;
			break;
		}
	}
	const bool was_queued = r->queued;
	r->queued = Queued(s);
	r->params.frame_mixer = r->queued ? Mixer(s) : nullptr;
	if(ColoursApply(s))
	{
		r->adjust = pl_color_adjustment_neutral;
		r->adjust.brightness = s.adjust.brightness;
		r->adjust.contrast = s.adjust.contrast;
		r->adjust.saturation = s.adjust.saturation;
		r->adjust.hue = s.adjust.hue;
		r->adjust.gamma = s.adjust.gamma;
		r->adjust.temperature = s.adjust.temperature;
		r->params.color_adjustment = &r->adjust;
	}
	// Into the queue or out of it: what waits there is let go, the picture shown starts the new way
	if(was_queued != r->queued)
	{
		StopQueue(r);
		Release(r->current);
		r->current = nullptr;
	}
	pl_renderer_flush_cache(r->renderer);
	r->built = true;
}

/** The desktop's select_spatial_hook(): FSRCNNX from 1.2 times larger, FSR below; only when the picture grows. */
const struct pl_hook *SpatialHook(ct_render *r, float factor)
{
	if(factor <= 1.0f)
		return nullptr;
	const float threshold = 1.2f;
	switch(PresetOf(r->settings.preset))
	{
		case Preset::Spatial: return factor >= threshold ? r->fsrcnnx8 : r->fsr;
		case Preset::AdvancedSpatial: return factor >= threshold ? r->fsrcnnx16 : r->fsr;
		case Preset::Custom:
			switch(CustomHook(r->settings))
			{
				case 1: return r->fsr;
				case 2: return factor >= threshold ? r->fsrcnnx8 : r->fsr;
				case 3: return factor >= threshold ? r->fsrcnnx16 : r->fsr;
				default: return nullptr;
			}
		default: return nullptr;
	}
}

/** Your screen, as the desktop puts it on the target (and, for an HDR curve, its hint to the swapchain). */
void ScreenOverrides(const ct_render *r, struct pl_color_space *c, float base_min_luma)
{
	const Settings &s = r->settings;
	if(s.prim)
	{
		c->primaries = static_cast<enum pl_color_primaries>(s.prim);
		c->hdr.prim = *pl_raw_primaries_get(c->primaries);
	}
	if(s.trc)
		c->transfer = static_cast<enum pl_color_transfer>(s.trc);
	if(s.peak)
		c->hdr.max_luma = static_cast<float>(s.peak);
	switch(s.contrast)
	{
		case -1:
			c->hdr.min_luma = 1e-7f;
			break;
		case 0:
			c->hdr.min_luma = base_min_luma;
			break;
		default:
		{
			struct pl_nominal_luma_params lp = {};
			lp.color = c;
			lp.metadata = PL_HDR_METADATA_HDR10;
			lp.scaling = PL_HDR_NITS;
			lp.out_max = &c->hdr.max_luma;
			pl_color_space_nominal_luma_ex(&lp);
			c->hdr.min_luma = c->hdr.max_luma / static_cast<float>(s.contrast);
			break;
		}
	}
}

void Describe(ct_render *r, const struct pl_frame *image, const struct pl_frame *target)
{
	char line[512];
	const Settings &s = r->settings;
	const char *up = r->hook == r->fsr && r->hook ? "FSR"
		: r->hook == r->fsrcnnx8 && r->hook ? "FSRCNNX x2 8-0-4-1"
		: r->hook == r->fsrcnnx16 && r->hook ? "FSRCNNX x2 16-0-4-1"
		: r->params.upscaler ? r->params.upscaler->name : "bilinear";
	const int sw = image ? static_cast<int>(std::fabs(pl_rect_w(image->crop))) : 0;
	const int sh = image ? static_cast<int>(std::fabs(pl_rect_h(image->crop))) : 0;
	const int tw = target ? static_cast<int>(std::fabs(pl_rect_w(target->crop))) : 0;
	const int th = target ? static_cast<int>(std::fabs(pl_rect_h(target->crop))) : 0;
	static const char *const motion[] = { "off", "blend pictures", "generate pictures" };
	std::snprintf(line, sizeof(line), "%s, %dx%d to %dx%d (%s), %s, smoother motion %s%s%s, vertical sync %s%s%s",
		PresetName(PresetOf(s.preset)), sw, sh, tw, th, up, r->queued ? "frame queue" : "direct", motion[s.smooth],
		s.smooth == 1 ? " with " : "", s.smooth == 1 ? (r->params.frame_mixer ? r->params.frame_mixer->name : "oversample") : "",
		s.vsync ? "on" : "off", ColoursApply(s) ? ", colours adjusted" : "",
		(s.prim || s.trc || s.peak || s.contrast) ? ", your screen set by hand" : "");
	if(r->description != line)
	{
		r->description = line;
		Log("renderer: %s", line);
	}
}

bool Common(ct_render *r)
{
	r->renderer = pl_renderer_create(r->log, r->gpu);
	r->queue = pl_queue_create(r->gpu);
	r->dispatch = pl_dispatch_create(r->log, r->gpu);
	r->opts = pl_options_alloc(r->log);
	if(!r->renderer || !r->queue || !r->dispatch || !r->opts)
		return false;
	r->fsr = pl_mpv_user_shader_parse(r->gpu, kShaderFsr, std::strlen(kShaderFsr));
	r->fsrcnnx8 = pl_mpv_user_shader_parse(r->gpu, kShaderFsrcnnx8, std::strlen(kShaderFsrcnnx8));
	r->fsrcnnx16 = pl_mpv_user_shader_parse(r->gpu, kShaderFsrcnnx16, std::strlen(kShaderFsrcnnx16));
	if(!r->fsr || !r->fsrcnnx8 || !r->fsrcnnx16)
		Log("renderer: a spatial shader was not taken (FSR %d, FSRCNNX 8 %d, 16 %d)", r->fsr != nullptr, r->fsrcnnx8 != nullptr,
			r->fsrcnnx16 != nullptr);
	r->params = pl_render_high_quality_params;
	return true;
}

void DestroyFrameGen(ct_render *r)
{
	delete r->fg;
	r->fg = nullptr;
	for(FgPicture &p : r->fg_pictures)
	{
		pl_tex_destroy(r->gpu, &p.tex);
		p.signature = 0;
	}
	pl_tex_destroy(r->gpu, &r->fg_out);
	r->fg_pair[0] = r->fg_pair[1] = 0;
	r->fg_w = r->fg_h = 0;
}

/**
 * Smoother motion › Generate pictures: the desktop's renderFrameGen() (qmlmainwindow.cpp). The two
 * pictures around this refresh into RGB at the stream's size, the picture in between made there by
 * FrameGen, then onto the screen as any picture.
 */
bool DrawFrameGen(ct_render *r, const struct pl_frame_mix &mix, struct pl_frame &target, const struct pl_render_params &params)
{
	if(r->fg_failed || mix.num_frames <= 0 || !mix.signatures)
		return false;
	if(!r->fg)
	{
		r->fg = new FrameGen(r->gpu, r->log);
		if(!r->fg->Usable())
		{
			Log("renderer: Smoother motion: this graphics chip cannot make pictures in between; blending them instead");
			r->fg_failed = true;
			DestroyFrameGen(r);
			return false;
		}
		Log("renderer: Smoother motion: making pictures in between");
	}
	int ia = -1, ib = -1;
	for(int i = 0; i < mix.num_frames; i++)
	{
		if(mix.timestamps[i] <= 0.0)
			ia = i;
		else if(ib < 0)
			ib = i;
	}
	if(ia < 0 || ib < 0)
		return false;
	const struct pl_frame *fa = mix.frames[ia];
	const int w = std::max(16, static_cast<int>(std::lround(std::fabs(pl_rect_w(fa->crop)))));
	const int h = std::max(16, static_cast<int>(std::lround(std::fabs(pl_rect_h(fa->crop)))));
	if(w != r->fg_w || h != r->fg_h)
	{
		for(FgPicture &p : r->fg_pictures)
			p.signature = 0;
		r->fg_pair[0] = r->fg_pair[1] = 0;
		r->fg_w = w;
		r->fg_h = h;
	}
	const enum pl_fmt_caps caps = static_cast<enum pl_fmt_caps>(PL_FMT_CAP_SAMPLEABLE | PL_FMT_CAP_RENDERABLE | PL_FMT_CAP_LINEAR);
	pl_fmt fmt = pl_find_fmt(r->gpu, PL_FMT_UNORM, 4, 16, 16, caps);
	if(!fmt)
		fmt = pl_find_fmt(r->gpu, PL_FMT_FLOAT, 4, 16, 16, caps);
	if(!fmt)
		return false;
	auto make = [&](pl_tex *tex) -> bool {
		struct pl_tex_params tp = {};
		tp.w = w;
		tp.h = h;
		tp.format = fmt;
		tp.sampleable = true;
		tp.renderable = true;
		return pl_tex_recreate(r->gpu, tex, &tp);
	};
	// Into RGB as it is: the same size, the same colours; nothing sharpened or measured yet
	struct pl_render_params convert = params;
	convert.hooks = nullptr;
	convert.num_hooks = 0;
	convert.frame_mixer = nullptr;
	convert.peak_detect_params = nullptr;
	convert.distort_params = nullptr;
	const struct pl_color_space colors = fa->color;
	auto picture = [&](int i) -> pl_tex {
		const uint64_t signature = mix.signatures[i];
		for(FgPicture &p : r->fg_pictures)
		{
			if(p.tex && p.signature == signature)
			{
				p.used = ++r->fg_tick;
				return p.tex;
			}
		}
		FgPicture *slot = &r->fg_pictures[0];
		for(FgPicture &p : r->fg_pictures)
		{
			if(p.used < slot->used)
				slot = &p;
		}
		slot->signature = 0;
		if(!make(&slot->tex))
			return nullptr;
		struct pl_frame drawn = {};
		drawn.num_planes = 1;
		drawn.planes[0].texture = slot->tex;
		drawn.planes[0].components = 4;
		for(int c = 0; c < 4; c++)
			drawn.planes[0].component_mapping[c] = c;
		drawn.repr = pl_color_repr_rgb;
		drawn.color = colors;
		drawn.crop = { 0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h) };
		if(!pl_render_image(r->renderer, mix.frames[i], &drawn, &convert))
			return nullptr;
		slot->signature = signature;
		slot->used = ++r->fg_tick;
		return slot->tex;
	};

	const double ta = mix.timestamps[ia], tb = mix.timestamps[ib];
	float t = tb > ta ? std::clamp(static_cast<float>(-ta / (tb - ta)), 0.0f, 1.0f) : 0.0f;
	// A screen at a whole multiple of the stream's rate draws its moments at a phase of its own: where
	// the draws keep to the refresh, they are moved onto the even moments (the desktop's phase lock)
	{
		const double source_hz = 1.0 / std::max(r->interval, 0.001);
		const double ratio = r->hz / source_hz;
		const int m = static_cast<int>(std::lround(ratio));
		if(m >= 2 && std::fabs(ratio - m) < 0.03 * m)
		{
			const double x = static_cast<double>(t) * m;
			const double phase = x - std::floor(x);
			const double angle = 2.0 * M_PI * phase;
			r->fg_phase_c = r->fg_phase_c * 0.95 + std::cos(angle) * 0.05;
			r->fg_phase_s = r->fg_phase_s * 0.95 + std::sin(angle) * 0.05;
			if(std::hypot(r->fg_phase_c, r->fg_phase_s) > 0.8)
			{
				double mean = std::atan2(r->fg_phase_s, r->fg_phase_c) / (2.0 * M_PI);
				if(mean < 0.0)
					mean += 1.0;
				t = static_cast<float>(std::clamp(std::round(x - mean) / m, 0.0, 1.0));
			}
		}
	}
	if(t < 0.01f || t > 0.99f)
		return false; // the picture itself, as usual
	pl_tex a = picture(ia);
	pl_tex b = picture(ib);
	if(!a || !b)
		return false;
	const uint64_t sa = mix.signatures[ia], sb = mix.signatures[ib];
	if(sa != r->fg_pair[0] || sb != r->fg_pair[1])
	{
		if(!r->fg->SetPair(a, b, sa, sb))
			return false;
		r->fg_pair[0] = sa;
		r->fg_pair[1] = sb;
	}
	if(!make(&r->fg_out) || !r->fg->Draw(t, r->fg_out))
		return false;
	if(r->fg_made++ == 0)
		Log("renderer: Smoother motion: the first picture in between drawn");
	struct pl_frame image = {};
	image.num_planes = 1;
	image.planes[0].texture = r->fg_out;
	image.planes[0].components = 4;
	for(int c = 0; c < 4; c++)
		image.planes[0].component_mapping[c] = c;
	image.repr = pl_color_repr_rgb;
	image.color = colors;
	image.crop = { 0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h) };
	return pl_render_image(r->renderer, &image, &target, &params);
}

void Destroy(ct_render *r)
{
	if(!r)
		return;
	DestroyFrameGen(r);
	if(r->queue)
		pl_queue_destroy(&r->queue);
	FreeSlots(r);
	pl_mpv_user_shader_destroy(&r->fsr);
	pl_mpv_user_shader_destroy(&r->fsrcnnx8);
	pl_mpv_user_shader_destroy(&r->fsrcnnx16);
	pl_options_free(&r->opts);
	pl_dispatch_destroy(&r->dispatch);
	pl_renderer_destroy(&r->renderer);
	pl_swapchain_destroy(&r->sw);
#if defined(CTMOBILE_PLACEBO_GL)
	pl_tex_destroy(r->gpu, &r->oes);
	pl_opengl_destroy(&r->gl);
#endif
#if defined(CTMOBILE_PLACEBO_VULKAN)
	VkInstance instance = r->inst ? r->inst->instance : VK_NULL_HANDLE;
	PFN_vkGetInstanceProcAddr gpa = r->inst ? r->inst->get_proc_addr : nullptr;
	pl_vulkan_destroy(&r->vk);
	if(r->surface != VK_NULL_HANDLE && gpa)
	{
		auto destroy = reinterpret_cast<PFN_vkDestroySurfaceKHR>(gpa(instance, "vkDestroySurfaceKHR"));
		if(destroy)
			destroy(instance, r->surface, nullptr);
	}
	pl_vk_inst_destroy(&r->inst);
#endif
	pl_log_destroy(&r->log);
	delete r;
}

#if defined(CTMOBILE_PLACEBO_VULKAN)
bool MakeSwapchain(ct_render *r)
{
	pl_swapchain_destroy(&r->sw);
	// The desktop's: FIFO with vertical sync, immediate without (on iOS every picture waits for the
	// refresh all the same; MoltenVK takes what the device has)
	const pl_vulkan_swapchain_params params = { .surface = r->surface,
		.present_mode = r->settings.vsync ? VK_PRESENT_MODE_FIFO_KHR : VK_PRESENT_MODE_IMMEDIATE_KHR, .swapchain_depth = 3 };
	r->sw = pl_vulkan_create_swapchain(r->vk, &params);
	r->sw_vsync = r->settings.vsync;
	if(r->sw && r->width > 0 && r->height > 0)
	{
		int w = r->width, h = r->height;
		pl_swapchain_resize(r->sw, &w, &h);
	}
	return r->sw != nullptr;
}
#endif

} // namespace

extern "C" int ct_render_available(void) { return 1; }

#if defined(CTMOBILE_PLACEBO_GL)
namespace {
pl_voidfunc_t GlProc(void *ctx, const char *name)
{
	auto get = reinterpret_cast<void *(*)(const char *)>(ctx);
	return reinterpret_cast<pl_voidfunc_t>(get(name));
}
} // namespace
#endif

extern "C" ct_render *ct_render_new_gl(void *(*get_proc_address)(const char *name), void (*swap_buffers)(void *opaque), void *opaque)
{
#if defined(CTMOBILE_PLACEBO_GL)
	if(!get_proc_address)
		return nullptr;
	ct_render *r = new ct_render;
	r->log = MakeLog();
	const pl_opengl_params gl_params = { .get_proc_addr_ex = GlProc, .proc_ctx = reinterpret_cast<void *>(get_proc_address),
		.allow_software = true };
	r->gl = pl_opengl_create(r->log, &gl_params);
	if(!r->gl)
	{
		Log("renderer: OpenGL ES will not do here");
		Destroy(r);
		return nullptr;
	}
	r->gpu = r->gl->gpu;
	// The window's own framebuffer, its rows bottom-up as OpenGL keeps them (libplacebo's "flipped" is
	// for a first row at the top)
	const pl_opengl_swapchain_params sw_params = { .swap_buffers = swap_buffers, .framebuffer = { .id = 0, .flipped = false },
		.max_swapchain_depth = 2, .priv = opaque };
	r->sw = pl_opengl_create_swapchain(r->gl, &sw_params);
	if(!r->sw || !Common(r))
	{
		Destroy(r);
		return nullptr;
	}
	Log("renderer: OpenGL ES (GLSL %d%s)", r->gpu->glsl.version, r->gpu->glsl.compute ? ", compute" : "");
	return r;
#else
	(void)get_proc_address;
	(void)swap_buffers;
	(void)opaque;
	return nullptr;
#endif
}

extern "C" ct_render *ct_render_new_metal(void *ca_metal_layer)
{
#if defined(CTMOBILE_PLACEBO_VULKAN)
	if(!ca_metal_layer)
		return nullptr;
	ct_render *r = new ct_render;
	r->log = MakeLog();
	const char *extensions[] = { VK_KHR_SURFACE_EXTENSION_NAME, VK_EXT_METAL_SURFACE_EXTENSION_NAME };
	const char *optional[] = { VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME };
	const pl_vk_inst_params inst_params = { .get_proc_addr = vkGetInstanceProcAddr, .extensions = extensions, .num_extensions = 2,
		.opt_extensions = optional, .num_opt_extensions = 1 };
	r->inst = pl_vk_inst_create(r->log, &inst_params);
	if(!r->inst)
	{
		Log("renderer: no Vulkan (MoltenVK) here");
		Destroy(r);
		return nullptr;
	}
	auto create = reinterpret_cast<PFN_vkCreateMetalSurfaceEXT>(r->inst->get_proc_addr(r->inst->instance, "vkCreateMetalSurfaceEXT"));
	VkMetalSurfaceCreateInfoEXT info = {};
	info.sType = VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT;
	info.pLayer = static_cast<const CAMetalLayer *>(ca_metal_layer);
	if(!create || create(r->inst->instance, &info, nullptr, &r->surface) != VK_SUCCESS)
	{
		Log("renderer: no surface on the Metal layer");
		Destroy(r);
		return nullptr;
	}
	const pl_vulkan_params vk_params = { .instance = r->inst->instance, .get_proc_addr = r->inst->get_proc_addr, .surface = r->surface };
	r->vk = pl_vulkan_create(r->log, &vk_params);
	if(!r->vk)
	{
		Destroy(r);
		return nullptr;
	}
	r->gpu = r->vk->gpu;
	if(!MakeSwapchain(r) || !Common(r))
	{
		Destroy(r);
		return nullptr;
	}
	Log("renderer: Vulkan on Metal (MoltenVK)");
	return r;
#else
	(void)ca_metal_layer;
	return nullptr;
#endif
}

extern "C" void ct_render_free(ct_render *r) { Destroy(r); }

extern "C" void ct_render_set(ct_render *r, const char *settings)
{
	if(!r)
		return;
	const std::string text = settings ? settings : "";
	if(r->built && text == r->settings_text)
		return;
	r->settings_text = text;
	r->settings = Parse(settings);
	Build(r);
#if defined(CTMOBILE_PLACEBO_VULKAN)
	if(r->vk && r->sw_vsync != r->settings.vsync)
		MakeSwapchain(r);
#endif
	if(r->settings.smooth != 2 && r->fg)
		DestroyFrameGen(r);
	if(r->settings.smooth == 2)
		r->fg_failed = false;
	r->current_new = r->current != nullptr; // drawn again with the new settings
	r->shown_id = 0;
}

extern "C" void ct_render_screen(ct_render *r, int width, int height, double refresh_hz, int hdr, float peak_nits)
{
	if(!r)
		return;
	if(refresh_hz > 1.0)
		r->hz = refresh_hz;
	r->hdr = hdr != 0;
	r->screen_peak = peak_nits > 0.0f ? peak_nits : 0.0f;
	if(width > 0 && height > 0 && (width != r->width || height != r->height))
	{
		r->width = width;
		r->height = height;
		if(r->sw)
		{
			int w = width, h = height;
			pl_swapchain_resize(r->sw, &w, &h);
		}
		r->current_new = r->current != nullptr;
		r->shown_id = 0;
	}
}

extern "C" void ct_render_place(ct_render *r, int fit, double zoom)
{
	if(!r)
		return;
	const int f = fit == CT_RENDER_ZOOM || fit == CT_RENDER_STRETCH ? fit : CT_RENDER_FIT;
	const double z = std::isfinite(zoom) ? std::max(-1.0, std::min(4.0, zoom)) : 0.0;
	if(f == r->fit && z == r->zoom)
		return;
	r->fit = f;
	r->zoom = z;
	// Drawn again in its new place, also while no new picture comes
	r->current_new = r->current != nullptr;
	r->shown_id = 0;
}

extern "C" void ct_render_colour(ct_render *r, const ct_video_color *c)
{
	if(!r)
		return;
	r->have_colour = c != nullptr;
	if(c)
		r->colour = *c;
}

extern "C" int ct_render_push_oes(ct_render *r, unsigned int texture, const float tm[16], int width, int height, double time_s)
{
#if defined(CTMOBILE_PLACEBO_GL)
	if(!r || !r->gl || !tm || width <= 0 || height <= 0)
		return -1;
	if(!r->built)
		ct_render_set(r, "");
	if(!r->oes || r->oes_id != texture || r->oes_w != width || r->oes_h != height)
	{
		pl_tex_destroy(r->gpu, &r->oes);
		// GL_TEXTURE_EXTERNAL_OES, GL_RGBA8
		const pl_opengl_wrap_params wrap = { .texture = texture, .width = width, .height = height, .target = 0x8D65, .iformat = 0x8058 };
		r->oes = pl_opengl_wrap(r->gpu, &wrap);
		r->oes_id = texture;
		r->oes_w = width;
		r->oes_h = height;
		if(!r->oes)
			return -1;
	}
	const int bits = r->have_colour && r->colour.bit_depth > 8 ? 10 : 8;
	Slot *s = TakeSlot(r, width, height, bits, true);
	if(!s)
		return 0;
	// Its luma and chroma again, by the stream's own matrix (the one the sampler used)
	const enum pl_color_system sys = System(r->have_colour ? r->colour.matrix : 2, height);
	float kr = 0.2126f, kb = 0.0722f;
	switch(sys)
	{
		case PL_COLOR_SYSTEM_BT_601: kr = 0.299f; kb = 0.114f; break;
		case PL_COLOR_SYSTEM_SMPTE_240M: kr = 0.212f; kb = 0.087f; break;
		case PL_COLOR_SYSTEM_BT_2020_NC: case PL_COLOR_SYSTEM_BT_2020_C: kr = 0.2627f; kb = 0.0593f; break;
		default: break;
	}
	const float k[3] = { kr, 1.0f - kr - kb, kb };
	const float cb = 0.5f / (1.0f - kb), cr = 0.5f / (1.0f - kr);
	// Chroma's middle for the plane's depth, as libplacebo reads full-range chroma back
	const int depth = s->tex[1]->params.format->component_depth[0];
	const float mid = depth >= 16 && s->tex[1]->params.format->type == PL_FMT_FLOAT ? 0.5f
		: static_cast<float>(1 << (depth - 1)) / static_cast<float>((1 << depth) - 1);
	const float tx[3] = { tm[0], tm[4], tm[12] }, ty[3] = { tm[1], tm[5], tm[13] };
	pl_fmt pos_fmt = pl_find_vertex_fmt(r->gpu, PL_FMT_FLOAT, 2);
	static const float corners[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, 1.0f }, { 1.0f, 1.0f } };
	for(int plane = 0; plane < 2; plane++)
	{
		struct pl_shader_desc desc = {};
		desc.desc.name = "ct_src";
		desc.desc.type = PL_DESC_SAMPLED_TEX;
		desc.binding.object = r->oes;
		desc.binding.address_mode = PL_TEX_ADDRESS_CLAMP;
		desc.binding.sample_mode = PL_TEX_SAMPLE_LINEAR;
		struct pl_shader_var vars[6] = {};
		int n = 0;
		auto var = [&](struct pl_var v, const void *data) {
			vars[n].var = v;
			vars[n].data = data;
			vars[n].dynamic = true;
			n++;
		};
		var(pl_var_vec3("ct_tx"), tx);
		var(pl_var_vec3("ct_ty"), ty);
		var(pl_var_vec3("ct_k"), k);
		if(plane == 1)
		{
			var(pl_var_float("ct_cb"), &cb);
			var(pl_var_float("ct_cr"), &cr);
			var(pl_var_float("ct_mid"), &mid);
		}
		struct pl_shader_va pos = {};
		pos.attr.name = "ct_pos";
		pos.attr.fmt = pos_fmt;
		for(int i = 0; i < 4; i++)
			pos.data[i] = corners[i];
		struct pl_custom_shader custom = {};
		custom.body = plane == 0 ? kLumaBody : kChromaBody;
		custom.input = PL_SHADER_SIG_NONE;
		custom.output = PL_SHADER_SIG_COLOR;
		custom.descriptors = &desc;
		custom.num_descriptors = 1;
		custom.variables = vars;
		custom.num_variables = n;
		custom.vertex_attribs = &pos;
		custom.num_vertex_attribs = 1;
		custom.description = plane == 0 ? "the picture's luma" : "the picture's chroma";
		pl_shader sh = pl_dispatch_begin(r->dispatch);
		if(!pl_shader_custom(sh, &custom))
		{
			pl_dispatch_abort(r->dispatch, &sh);
			return -1;
		}
		struct pl_dispatch_params dp = {};
		dp.shader = &sh;
		dp.target = s->tex[plane];
		if(!pl_dispatch_finish(r->dispatch, &dp))
			return -1;
	}
	s->repr = {};
	s->repr.sys = sys;
	s->repr.levels = PL_COLOR_LEVELS_FULL;
	s->color = StreamColour(r);
	s->chroma = PL_CHROMA_CENTER;
	s->field = r->have_colour && r->colour.interlaced ? PL_FIELD_TOP : PL_FIELD_NONE;
	Enqueue(r, s, time_s);
	return 1;
#else
	(void)r;
	(void)texture;
	(void)tm;
	(void)width;
	(void)height;
	(void)time_s;
	return -1;
#endif
}

extern "C" int ct_render_push_nv12(ct_render *r, const void *y, size_t y_stride, const void *uv, size_t uv_stride, int width, int height,
	int bits, int full_range, double time_s)
{
	if(!r || !y || !uv || width <= 0 || height <= 0)
		return -1;
	if(!r->built)
		ct_render_set(r, "");
	const int depth = bits > 8 ? 10 : 8;
	Slot *s = TakeSlot(r, width, height, depth, false);
	if(!s)
		return 0;
	const int cw = (width + 1) / 2, ch = (height + 1) / 2;
	struct pl_tex_transfer_params t = {};
	t.tex = s->tex[0];
	t.rc = { 0, 0, 0, width, height, 1 };
	t.row_pitch = y_stride;
	t.ptr = const_cast<void *>(y);
	if(!pl_tex_upload(r->gpu, &t))
		return -1;
	t.tex = s->tex[1];
	t.rc = { 0, 0, 0, cw, ch, 1 };
	t.row_pitch = uv_stride;
	t.ptr = const_cast<void *>(uv);
	if(!pl_tex_upload(r->gpu, &t))
		return -1;
	s->repr = {};
	s->repr.sys = System(r->have_colour ? r->colour.matrix : 2, height);
	s->repr.levels = full_range ? PL_COLOR_LEVELS_FULL : PL_COLOR_LEVELS_LIMITED;
	if(depth > 8)
	{
		// P010: ten bits at the top of each 16-bit word
		s->repr.bits.sample_depth = 16;
		s->repr.bits.color_depth = 10;
		s->repr.bits.bit_shift = 6;
	}
	else
	{
		s->repr.bits.sample_depth = 8;
		s->repr.bits.color_depth = 8;
	}
	s->color = StreamColour(r);
	s->chroma = PL_CHROMA_UNKNOWN; // as the stream says nothing: libplacebo's default, as for the desktop's
	s->field = r->have_colour && r->colour.interlaced ? PL_FIELD_TOP : PL_FIELD_NONE;
	Enqueue(r, s, time_s);
	return 1;
}

extern "C" int ct_render_draw(ct_render *r, double time_s)
{
	if(!r)
		return -1;
	if(!r->built)
		ct_render_set(r, "");
	struct pl_frame_mix mix = {};
	struct pl_frame single = {};
	const struct pl_frame *one[1] = { &single };
	uint64_t one_signature = 0;
	const double one_timestamp[1] = { 0.0 };
	if(!r->queued)
	{
		if(!r->current || !r->current_new)
			return 0;
		FrameOf(*r->current, &single);
		// Without the queue (which makes two fields of each picture) an interlaced picture shows its
		// first field, filled in by the deinterlacer
		if(r->params.deinterlace_params && r->current->field != PL_FIELD_NONE)
			single.field = single.first_field = r->current->field;
		one_signature = r->current->id;
		mix.num_frames = 1;
		mix.frames = one;
		mix.signatures = &one_signature;
		mix.timestamps = one_timestamp;
		mix.vsync_duration = 1.0;
		r->current_new = false;
	}
	else
	{
		if(r->origin < 0.0)
			return 0;
		const bool fg_wanted = r->settings.smooth == 2 && !r->fg_failed;
		const double vsync = 1.0 / std::max(1.0, r->hz);
		struct pl_queue_params qp = {};
		qp.drift_compensation = 1e-3;
		qp.interpolation_threshold = r->params.frame_mixer ? 0.01 : 0.0;
		qp.radius = pl_frame_mix_radius(&r->params);
		qp.vsync_duration = vsync;
		qp.timeout = 0;
		// The refresh's moment on the stream's timeline (the desktop's: now + a refresh, a hair early)
		double pts = time_s - r->origin + vsync - 0.0005;
		// Pictures in between need the next picture before its time: one picture late; never back in time
		if(fg_wanted)
			pts = std::max(r->queue_last_pts, pts - r->interval);
		qp.pts = std::max(0.0, pts);
		const enum pl_queue_status status = pl_queue_update(r->queue, &mix, &qp);
		r->queue_last_pts = qp.pts;
		if(status == PL_QUEUE_ERR)
			return -1;
		if(mix.num_frames <= 0)
			return 0;
		// The same picture again without anything to mix: nothing new to draw
		if(!r->params.frame_mixer)
		{
			const struct pl_frame *now = pl_frame_mix_current(&mix);
			uint64_t id = 0;
			for(int i = 0; i < mix.num_frames; i++)
			{
				if(mix.frames[i] == now)
					id = mix.signatures[i];
			}
			if(id == r->shown_id && id != 0)
				return 0;
			r->shown_id = id;
		}
	}

	// The target: the screen (or the test's picture)
	struct pl_frame target = {};
	if(!r->sw)
		return -1;
	const struct pl_frame *first = mix.frames[0];
	{
#if defined(CTMOBILE_PLACEBO_VULKAN)
		// Vulkan asks the screen for the stream's colours (HDR where it shows them), as the desktop's
		// hint. Your screen goes into it for an HDR curve (an HDR surface, as on the desktop); an SDR
		// curve or colour space asks for the plain SDR surface and is the renderer's to apply. iOS has
		// surfaces of its own for some (BT.709 linear, Display P3) and would convert them back to the
		// screen itself, so the picture would not change; on Windows, Linux and Android it does.
		if(r->vk)
		{
			struct pl_color_space hint = first->color;
			if(hint.primaries == PL_COLOR_PRIM_UNKNOWN && hint.transfer == PL_COLOR_TRC_UNKNOWN)
				pl_color_space_infer(&hint);
			struct pl_color_space screen = hint;
			ScreenOverrides(r, &screen, 0.0f);
			if(pl_color_transfer_is_hdr(screen.transfer))
				hint = screen;
			else if(r->settings.prim || r->settings.trc)
				hint = pl_color_space_monitor;
			pl_swapchain_colorspace_hint(r->sw, &hint);
		}
#endif
		struct pl_swapchain_frame sf = {};
		if(!pl_swapchain_start_frame(r->sw, &sf))
			return 0;
		pl_frame_from_swapchain(&target, &sf);
#if defined(CTMOBILE_PLACEBO_GL)
		// OpenGL ES says nothing of the surface's colours (libplacebo guesses BT.1886): an HDR surface
		// (the app's) is PQ in BT.2020, any other sRGB, as Android composes it and as the desktop's
		// Vulkan swapchain says
		if(r->gl)
		{
			if(r->hdr)
			{
				target.color = pl_color_space_hdr10;
				if(r->screen_peak > 0.0f)
					target.color.hdr.max_luma = r->screen_peak;
			}
			else
				target.color = pl_color_space_srgb;
		}
#endif
	}
	const float base_min = target.color.hdr.min_luma;
	if(r->settings.prim)
	{
		target.color.primaries = static_cast<enum pl_color_primaries>(r->settings.prim);
		target.color.hdr.prim = *pl_raw_primaries_get(target.color.primaries);
	}
	if(r->settings.trc)
		target.color.transfer = static_cast<enum pl_color_transfer>(r->settings.trc);
	if(r->settings.peak && !target.color.hdr.max_luma)
		target.color.hdr.max_luma = static_cast<float>(r->settings.peak);
	if(!target.color.hdr.min_luma)
	{
		struct pl_color_space c = target.color;
		ScreenOverrides(r, &c, base_min);
		target.color.hdr.min_luma = c.hdr.min_luma;
	}
	r->out_hdr = pl_color_transfer_is_hdr(target.color.transfer);
	// Where the picture goes (ct_render_place): Fit keeps its shape, black around it where the
	// screen's is another; Zoom may reach beyond the screen, which libplacebo cuts (its source with it)
	{
		const float tw = std::fabs(pl_rect_w(target.crop)), th = std::fabs(pl_rect_h(target.crop));
		double box[4];
		ct_render_box(r->fit, r->zoom, tw, th, std::fabs(pl_rect_w(first->crop)), std::fabs(pl_rect_h(first->crop)), box);
		target.crop = { target.crop.x0 + static_cast<float>(box[0]), target.crop.y0 + static_cast<float>(box[1]),
			target.crop.x0 + static_cast<float>(box[0] + box[2]), target.crop.y0 + static_cast<float>(box[1] + box[3]) };
	}

	struct pl_render_params params = r->params;
	const float sw = std::fabs(pl_rect_w(first->crop)), sh = std::fabs(pl_rect_h(first->crop));
	const float factor = sw > 0.0f && sh > 0.0f
		? std::min(std::fabs(pl_rect_w(target.crop)) / sw, std::fabs(pl_rect_h(target.crop)) / sh) : 1.0f;
	r->hook = SpatialHook(r, factor);
	const struct pl_hook *hooks[1] = { r->hook };
	if(r->hook)
	{
		params.hooks = hooks;
		params.num_hooks = 1;
	}
	Describe(r, first, &target);

	bool ok = false;
	if(r->queued && r->settings.smooth == 2)
		ok = DrawFrameGen(r, mix, target, params);
	if(!ok)
		ok = r->queued ? pl_render_image_mix(r->renderer, &mix, &target, &params) : pl_render_image(r->renderer, first, &target, &params);
	if(!ok)
	{
		if(r->failures++ < 5)
			Log("renderer: a picture could not be drawn");
	}
	if(!pl_swapchain_submit_frame(r->sw))
		return -1;
	pl_swapchain_swap_buffers(r->sw);
	return ok ? 1 : -1;
}

extern "C" int ct_render_paced(const ct_render *r) { return r && r->queued ? 1 : 0; }

extern "C" int ct_render_vsync(const ct_render *r) { return r && r->settings.vsync ? 1 : 0; }

extern "C" int ct_render_output_hdr(const ct_render *r) { return r && r->out_hdr ? 1 : 0; }

extern "C" const char *ct_render_describe(const ct_render *r) { return r ? r->description.c_str() : ""; }

#else // without libplacebo

extern "C" int ct_render_available(void) { return 0; }
extern "C" ct_render *ct_render_new_gl(void *(*)(const char *), void (*)(void *), void *) { return nullptr; }
extern "C" ct_render *ct_render_new_metal(void *) { return nullptr; }
extern "C" void ct_render_free(ct_render *) {}
extern "C" void ct_render_set(ct_render *, const char *) {}
extern "C" void ct_render_screen(ct_render *, int, int, double, int, float) {}
extern "C" void ct_render_place(ct_render *, int, double) {}
extern "C" void ct_render_colour(ct_render *, const ct_video_color *) {}
extern "C" int ct_render_push_oes(ct_render *, unsigned int, const float *, int, int, double) { return -1; }
extern "C" int ct_render_push_nv12(ct_render *, const void *, size_t, const void *, size_t, int, int, int, int, double) { return -1; }
extern "C" int ct_render_draw(ct_render *, double) { return -1; }
extern "C" int ct_render_paced(const ct_render *) { return 0; }
extern "C" int ct_render_vsync(const ct_render *) { return 0; }
extern "C" int ct_render_output_hdr(const ct_render *) { return 0; }
extern "C" const char *ct_render_describe(const ct_render *) { return ""; }

#endif
