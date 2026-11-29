// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "framegen.h"

#include <libplacebo/shaders/custom.h>

#include <algorithm>
#include <cmath>

namespace {

/** A texture to sample in a pass, under the name the pass's GLSL uses. */
struct pl_shader_desc Tex(const char *name, pl_tex tex, bool linear)
{
	struct pl_shader_desc d = {};
	d.desc.name = name;
	d.desc.type = PL_DESC_SAMPLED_TEX;
	d.binding.object = tex;
	d.binding.address_mode = PL_TEX_ADDRESS_CLAMP;
	d.binding.sample_mode = linear ? PL_TEX_SAMPLE_LINEAR : PL_TEX_SAMPLE_NEAREST;
	return d;
}

struct pl_shader_var Var(struct pl_var var, const void *data)
{
	struct pl_shader_var v = {};
	v.var = var;
	v.data = data;
	v.dynamic = true;
	return v;
}

// Brightness of the picture's RGB as it is (gamma-encoded): what the eye tells motion by
const char *kLumaHeader = R"(
float fg_luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
)";

// One brightness pixel from the area of the picture it covers: n x n linear taps
const char *kLumaBody = R"(
	float y = 0.0;
	for (int j = 0; j < fg_taps; j++) {
		for (int i = 0; i < fg_taps; i++) {
			vec2 o = (vec2(float(i), float(j)) + 0.5) / float(fg_taps) - 0.5;
			y += fg_luma(texture(fg_src, fg_pos + o / fg_out_size).rgb);
		}
	}
	color = vec4(y / float(fg_taps * fg_taps), 0.0, 0.0, 1.0);
)";

// Half the size: one linear tap at the middle of each 2 x 2 is their mean
const char *kHalfBody = R"(
	color = vec4(texture(fg_src, fg_pos).r, 0.0, 0.0, 1.0);
)";

// How badly v explains the 8 x 8 pixels around c (level pixels): a moved back by half of v, b on by
// half of it, their mean difference in brightness. Symmetric around the moment in between, so every
// point of the picture in between gets a motion (no holes, as moving one picture forward would leave)
const char *kCostHeader = R"(
float fg_cost(vec2 c, vec2 v) {
	float s = 0.0;
	for (int j = -4; j < 4; j++) {
		for (int i = -4; i < 4; i++) {
			vec2 q = c + vec2(float(i) + 0.5, float(j) + 0.5);
			s += abs(texture(fg_la, (q - 0.5 * v) / fg_lsize).r - texture(fg_lb, (q + 0.5 * v) / fg_lsize).r);
		}
	}
	return s / 64.0;
}
)";

// The coarsest level: the range every other pixel, then the best of it one pixel either way;
// standing still favoured
const char *kSearchBody = R"(
	vec2 c = fg_pos * fg_vsize * 4.0;
	vec2 best = vec2(0.0);
	float still_cost = fg_cost(c, vec2(0.0));
	float best_cost = still_cost - fg_zero_bias;
	for (int y = -fg_range; y <= fg_range; y += 2) {
		for (int x = -fg_range; x <= fg_range; x += 2) {
			vec2 v = vec2(float(x), float(y));
			float k = fg_cost(c, v) + 0.25 * fg_smooth * length(v);
			if (k < best_cost) {
				best_cost = k;
				best = v;
			}
		}
	}
	vec2 around = best;
	for (int y = -1; y <= 1; y++) {
		for (int x = -1; x <= 1; x++) {
			vec2 v = around + vec2(float(x), float(y));
			float k = fg_cost(c, v) + 0.25 * fg_smooth * length(v);
			if (k < best_cost) {
				best_cost = k;
				best = v;
			}
		}
	}
	// How clearly the match decides here: how much better than standing still. A flat sky decides nothing
	color = vec4(best, max(best_cost, 0.0), max(still_cost - best_cost, 0.0));
)";

// The picture's dominant motion (a camera turning): of 8 x 8 points of the coarsest motion, the one
// closest to all the others. Offered everywhere, it carries the motion into flat parts (a sky, a wall)
// that match any motion about as well, where a point alone would stand still
const char *kGlobalBody = R"(
	vec2 s[64];
	float w[64];
	for (int j = 0; j < 8; j++) {
		for (int i = 0; i < 8; i++) {
			vec4 m = texture(fg_src, (vec2(float(i), float(j)) + 0.5) / 8.0);
			s[j * 8 + i] = m.xy;
			w[j * 8 + i] = m.w;
		}
	}
	vec2 best = vec2(0.0);
	float best_sum = 1e9;
	for (int i = 0; i < 64; i++) {
		if (w[i] <= 0.002)
			continue; // only where the match decides
		float d = 0.0;
		for (int j = 0; j < 64; j++)
			d += w[j] * (abs(s[i].x - s[j].x) + abs(s[i].y - s[j].y));
		if (d < best_sum) {
			best_sum = d;
			best = s[i];
		}
	}
	color = vec4(best, 0.0, 1.0);
)";

// A finer level: the coarser level's motion here and around, doubled, and the dominant motion, each
// looked at; the best one pixel either way. Leaving the motion found here costs a little
const char *kRefineBody = R"(
	vec2 g = fg_pos * fg_vsize;
	vec2 cg = floor(g * 0.5) + 0.5;
	vec2 c = g * 4.0;
	vec2 here = texture(fg_prev, cg / fg_psize).xy * 2.0;
	vec2 cand[6];
	cand[0] = here;
	cand[1] = texture(fg_prev, (cg + vec2(-1.0, 0.0)) / fg_psize).xy * 2.0;
	cand[2] = texture(fg_prev, (cg + vec2(1.0, 0.0)) / fg_psize).xy * 2.0;
	cand[3] = texture(fg_prev, (cg + vec2(0.0, -1.0)) / fg_psize).xy * 2.0;
	cand[4] = texture(fg_prev, (cg + vec2(0.0, 1.0)) / fg_psize).xy * 2.0;
	cand[5] = texture(fg_global, vec2(0.5)).xy * fg_gscale;
	// The dominant motion first: where nothing decides (a flat sky), it stays, so that what little
	// there is in it (a star) moves along; standing still has to be clearly better to win
	vec2 best = cand[5];
	float best_cost = fg_cost(c, cand[5]);
	float still = fg_cost(c, vec2(0.0));
	if (still + fg_zero_bias < best_cost) {
		best_cost = still;
		best = vec2(0.0);
	}
	for (int k = 0; k < 5; k++) {
		float cost = fg_cost(c, cand[k]) + fg_smooth * min(length(cand[k] - here), length(cand[k] - cand[5]));
		if (cost < best_cost) {
			best_cost = cost;
			best = cand[k];
		}
	}
	// One pixel either way, then on the finest level half and a quarter of one: at 1080p a pixel of
	// this level is four of the picture's, too coarse for a star or a thin line to stay in place
	for (int s = 0; s < 3; s++) {
		if (s > 0 && fg_sub == 0)
			break;
		float step = s == 0 ? 1.0 : (s == 1 ? 0.5 : 0.25);
		vec2 around = best;
		for (int y = -1; y <= 1; y++) {
			for (int x = -1; x <= 1; x++) {
				if (x == 0 && y == 0)
					continue;
				vec2 v = around + step * vec2(float(x), float(y));
				float cost = fg_cost(c, v) + fg_smooth * min(length(v - here), length(v - cand[5]));
				if (cost < best_cost) {
					best_cost = cost;
					best = v;
				}
			}
		}
	}
	color = vec4(best, max(best_cost, 0.0), max(still - best_cost, 0.0));
)";

// The motion smoothed: of the 3 x 3 around, the one closest to all the others (a vector median),
// which keeps edges between objects where a mean would blur them; its cost the mean of the nine
const char *kMedianBody = R"(
	vec4 m[9];
	int n = 0;
	for (int y = -1; y <= 1; y++) {
		for (int x = -1; x <= 1; x++) {
			m[n] = texture(fg_vec, fg_pos + vec2(float(x), float(y)) / fg_vsize);
			n++;
		}
	}
	int best = 4;
	float best_sum = 1e9;
	float cost = 0.0;
	for (int i = 0; i < 9; i++) {
		float s = 0.0;
		for (int j = 0; j < 9; j++)
			s += abs(m[i].x - m[j].x) + abs(m[i].y - m[j].y);
		if (s < best_sum) {
			best_sum = s;
			best = i;
		}
		cost += m[i].z;
	}
	color = vec4(m[best].xy, cost / 9.0, 1.0);
)";

// The mean cost of the whole picture (a cut), in two steps: 8 x 8 grid points to a pixel (16 linear
// taps, each the mean of 2 x 2), then all of those
const char *kCostPartBody = R"(
	float s = 0.0;
	for (int j = 0; j < 4; j++) {
		for (int i = 0; i < 4; i++) {
			vec2 o = (vec2(float(i), float(j)) * 2.0 - 3.0) / (8.0 * fg_out_size);
			s += texture(fg_src, fg_pos + o).z;
		}
	}
	color = vec4(0.0, 0.0, s / 16.0, 1.0);
)";
const char *kCostAllBody = R"(
	float s = 0.0;
	for (int j = 0; j < fg_n.y; j++) {
		for (int i = 0; i < fg_n.x; i++)
			s += texture(fg_src, (vec2(float(i), float(j)) + 0.5) / vec2(fg_n)).z;
	}
	color = vec4(0.0, 0.0, s / float(fg_n.x * fg_n.y), 1.0);
)";

// The picture at fg_t. Each pixel takes, of the motions of the four grid points around it (and their
// blend), the one under which the two pictures, moved towards fg_t, agree best: edges between things
// moving differently stay sharp and a small bright thing keeps its own motion, where blending the
// grid's motions would smear both. Both moved pictures mixed; where they still disagree, the nearer
// one - but where hardly anything moves (a fade, a flicker), the mix is the better guess. Where the
// motion explains nothing, the nearer picture unmoved (or mixed, where little moves); that alone at a cut
const char *kDrawBody = R"(
	vec2 g = fg_pos * fg_vsize - 0.5;
	vec2 g0 = floor(g);
	vec4 m4[4];
	// At the grid points' middles, linear sampling gives each point's own motion
	m4[0] = texture(fg_vec, (g0 + vec2(0.5, 0.5)) / fg_vsize);
	m4[1] = texture(fg_vec, (g0 + vec2(1.5, 0.5)) / fg_vsize);
	m4[2] = texture(fg_vec, (g0 + vec2(0.5, 1.5)) / fg_vsize);
	m4[3] = texture(fg_vec, (g0 + vec2(1.5, 1.5)) / fg_vsize);
	vec4 mb = texture(fg_vec, fg_pos);
	vec4 ca = vec4(0.0);
	vec4 cb = vec4(0.0);
	float best = 1e9;
	vec2 px = vec2(0.0);
	float cost = mb.z;
	vec2 smooth_px = mb.xy * fg_vscale;
	for (int k = 0; k < 6; k++) {
		// The four grid points' motions, their blend, and standing still (a HUD over a moving world)
		vec4 m = k < 4 ? m4[k] : (k == 4 ? mb : vec4(0.0, 0.0, mb.z, 0.0));
		vec2 p = m.xy * fg_vscale;
		vec2 d = p / fg_out_size;
		vec4 a = texture(fg_a, fg_pos - fg_t * d);
		vec4 b = texture(fg_b, fg_pos + (1.0 - fg_t) * d);
		// Leaving the blend costs, by how far: two pictures agree as well on empty sky as on a star,
		// so another motion has to agree clearly better (an edge, a HUD) to be taken
		float e = length(a.rgb - b.rgb) + fg_leave * length(p - smooth_px);
		if (e < best) {
			best = e;
			ca = a;
			cb = b;
			px = p;
			cost = m.z;
		}
	}
	vec4 near = fg_t < 0.5 ? ca : cb;
	float moving = smoothstep(1.0, 4.0, length(px));
	float apart = smoothstep(fg_occ_lo, fg_occ_hi, length(ca.rgb - cb.rgb)) * moving;
	vec4 moved = mix(mix(ca, cb, fg_t), near, apart);
	vec4 sa = texture(fg_a, fg_pos);
	vec4 sb = texture(fg_b, fg_pos);
	vec4 still = mix(mix(sa, sb, fg_t), fg_t < 0.5 ? sa : sb, moving);
	float poor = smoothstep(fg_poor_lo, fg_poor_hi, cost);
	float cut = texture(fg_cut, vec2(0.5)).z > fg_cut_level ? 1.0 : 0.0;
	vec4 made = mix(moved, cut > 0.5 ? (fg_t < 0.5 ? sa : sb) : still, max(poor, cut));
	// What did not change at all and has an edge here is fixed on the screen (a HUD, text, a frame):
	// it stays as it is, whatever moves behind it. Something moving over flat ground is flat in both
	// pictures here, so it is not taken for one
	vec2 o = 1.0 / fg_out_size;
	float edge = length(texture(fg_a, fg_pos + vec2(o.x, 0.0)).rgb - texture(fg_a, fg_pos - vec2(o.x, 0.0)).rgb)
		+ length(texture(fg_a, fg_pos + vec2(0.0, o.y)).rgb - texture(fg_a, fg_pos - vec2(0.0, o.y)).rgb);
	float fixed_here = (1.0 - smoothstep(0.02, 0.06, length(sa.rgb - sb.rgb))) * smoothstep(0.10, 0.30, edge);
	color = mix(made, mix(sa, sb, fg_t), fixed_here);
)";

} // namespace

FrameGen::FrameGen(pl_gpu gpu, pl_log log)
	: gpu(gpu), log(log)
{
	dispatch = pl_dispatch_create(log, gpu);
	const enum pl_fmt_caps caps = static_cast<enum pl_fmt_caps>(PL_FMT_CAP_SAMPLEABLE | PL_FMT_CAP_RENDERABLE | PL_FMT_CAP_LINEAR);
	fmt_luma = pl_find_fmt(gpu, PL_FMT_FLOAT, 1, 16, 16, caps);
	fmt_vec = pl_find_fmt(gpu, PL_FMT_FLOAT, 4, 16, 16, caps);
	fmt_pos = pl_find_vertex_fmt(gpu, PL_FMT_FLOAT, 2);
	if (!fmt_pos)
		fmt_luma = nullptr; // not usable
}

FrameGen::~FrameGen()
{
	for (Level &l : levels) {
		pl_tex_destroy(gpu, &l.a);
		pl_tex_destroy(gpu, &l.b);
		pl_tex_destroy(gpu, &l.vec);
	}
	pl_tex_destroy(gpu, &vec_smooth);
	pl_tex_destroy(gpu, &global);
	pl_tex_destroy(gpu, &cut_part);
	pl_tex_destroy(gpu, &cut);
	pl_dispatch_destroy(&dispatch);
}

bool FrameGen::Texture(pl_tex *tex, pl_fmt fmt, int w, int h)
{
	struct pl_tex_params params = {};
	params.w = std::max(1, w);
	params.h = std::max(1, h);
	params.format = fmt;
	params.sampleable = true;
	params.renderable = true;
	params.storable = (fmt->caps & PL_FMT_CAP_STORABLE) != 0;
	params.blit_src = (fmt->caps & PL_FMT_CAP_BLITTABLE) != 0; // the lab reads the motion
	return pl_tex_recreate(gpu, tex, &params);
}

bool FrameGen::Prepare(int w, int h)
{
	if (w == width && h == height && levels[0].a)
		return true;
	width = w;
	height = h;
	// The finest level about 480 pixels wide (never larger than the picture), each next half of it
	const double scale = std::max(1.0, w / 480.0);
	int lw = std::max(16, static_cast<int>(std::lround(w / scale)));
	int lh = std::max(16, static_cast<int>(std::lround(h / scale)));
	for (int i = 0; i < kLevels; i++) {
		Level &l = levels[i];
		l.w = lw;
		l.h = lh;
		l.gw = (lw + 3) / 4;
		l.gh = (lh + 3) / 4;
		if (!Texture(&l.a, fmt_luma, l.w, l.h) || !Texture(&l.b, fmt_luma, l.w, l.h) || !Texture(&l.vec, fmt_vec, l.gw, l.gh))
			return false;
		lw = std::max(8, lw / 2);
		lh = std::max(8, lh / 2);
	}
	if (!Texture(&vec_smooth, fmt_vec, levels[0].gw, levels[0].gh) || !Texture(&global, fmt_vec, 1, 1))
		return false;
	last_b_id = 0;
	return Texture(&cut_part, fmt_vec, (levels[0].gw + 7) / 8, (levels[0].gh + 7) / 8) && Texture(&cut, fmt_vec, 1, 1);
}

bool FrameGen::Pass(pl_tex target, const char *header, const char *body,
	std::initializer_list<struct pl_shader_desc> descriptors, std::initializer_list<struct pl_shader_var> variables)
{
	// The position in the target, 0 to 1 from its top left, at each pixel's middle
	static const float corners[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, 1.0f }, { 1.0f, 1.0f } };
	struct pl_shader_va pos = {};
	pos.attr.name = "fg_pos";
	pos.attr.fmt = fmt_pos;
	for (int i = 0; i < 4; i++)
		pos.data[i] = corners[i];
	const float out_size[2] = { static_cast<float>(target->params.w), static_cast<float>(target->params.h) };
	struct pl_shader_var size = Var(pl_var_vec2("fg_out_size"), out_size);

	struct pl_shader_desc descs[8];
	int num_descs = 0;
	for (const struct pl_shader_desc &d : descriptors)
		descs[num_descs++] = d;
	struct pl_shader_var vars[16];
	int num_vars = 0;
	vars[num_vars++] = size;
	for (const struct pl_shader_var &v : variables)
		vars[num_vars++] = v;

	struct pl_custom_shader custom = {};
	custom.header = header;
	custom.body = body;
	custom.input = PL_SHADER_SIG_NONE;
	custom.output = PL_SHADER_SIG_COLOR;
	custom.descriptors = descs;
	custom.num_descriptors = num_descs;
	custom.variables = vars;
	custom.num_variables = num_vars;
	custom.vertex_attribs = &pos;
	custom.num_vertex_attribs = 1;
	custom.description = "frame generation";

	pl_shader sh = pl_dispatch_begin(dispatch);
	if (!pl_shader_custom(sh, &custom)) {
		pl_dispatch_abort(dispatch, &sh);
		return false;
	}
	struct pl_dispatch_params params = {};
	params.shader = &sh;
	params.target = target;
	return pl_dispatch_finish(dispatch, &params);
}

bool FrameGen::SetPair(pl_tex a, pl_tex b, uint64_t a_id, uint64_t b_id)
{
	if (!Usable() || !a || !b || a->params.w != b->params.w || a->params.h != b->params.h)
		return false;
	if (!Prepare(a->params.w, a->params.h))
		return false;
	pair_a = a;
	pair_b = b;

	// Brightness, about 480 wide, then halves; the last pair's second picture's when it is this one's first
	const bool carried = a_id != 0 && a_id == last_b_id;
	if (carried) {
		for (Level &l : levels)
			std::swap(l.a, l.b);
	}
	last_b_id = b_id;
	const int taps = std::clamp(static_cast<int>(std::ceil(width / static_cast<double>(levels[0].w) / 2.0)), 1, 4);
	for (int which = carried ? 1 : 0; which < 2; which++) {
		pl_tex src = which ? b : a;
		Level &top = levels[0];
		if (!Pass(which ? top.b : top.a, kLumaHeader, kLumaBody, { Tex("fg_src", src, true) },
				{ Var(pl_var_int("fg_taps"), &taps) }))
			return false;
		for (int i = 1; i < kLevels; i++) {
			if (!Pass(which ? levels[i].b : levels[i].a, nullptr, kHalfBody, { Tex("fg_src", which ? levels[i - 1].b : levels[i - 1].a, true) }, {}))
				return false;
		}
	}

	// The motion, coarse to fine
	const float zero_bias = tuning.zero_bias;
	const float smooth = tuning.smooth;
	const int range = std::clamp(tuning.search, 1, 16);
	for (int i = kLevels - 1; i >= 0; i--) {
		Level &l = levels[i];
		// The dominant motion of the coarser level, found and refined there, for this one
		if (i < kLevels - 1 && !Pass(global, nullptr, kGlobalBody, { Tex("fg_src", levels[i + 1].vec, false) }, {}))
			return false;
		const float lsize[2] = { static_cast<float>(l.w), static_cast<float>(l.h) };
		const float vsize[2] = { static_cast<float>(l.gw), static_cast<float>(l.gh) };
		if (i == kLevels - 1) {
			if (!Pass(l.vec, kCostHeader, kSearchBody, { Tex("fg_la", l.a, true), Tex("fg_lb", l.b, true) },
					{ Var(pl_var_vec2("fg_lsize"), lsize), Var(pl_var_vec2("fg_vsize"), vsize), Var(pl_var_float("fg_zero_bias"), &zero_bias),
					  Var(pl_var_float("fg_smooth"), &smooth), Var(pl_var_int("fg_range"), &range) })
				)
				return false;
		} else {
			const Level &p = levels[i + 1];
			const float psize[2] = { static_cast<float>(p.gw), static_cast<float>(p.gh) };
			const float gscale = 2.0f; // the coarser level's pixels to this one's
			const int sub = i == 0 ? 1 : 0;
			if (!Pass(l.vec, kCostHeader, kRefineBody, { Tex("fg_la", l.a, true), Tex("fg_lb", l.b, true), Tex("fg_prev", p.vec, false), Tex("fg_global", global, false) },
					{ Var(pl_var_vec2("fg_lsize"), lsize), Var(pl_var_vec2("fg_vsize"), vsize), Var(pl_var_vec2("fg_psize"), psize),
					  Var(pl_var_float("fg_zero_bias"), &zero_bias), Var(pl_var_float("fg_smooth"), &smooth), Var(pl_var_float("fg_gscale"), &gscale),
					  Var(pl_var_int("fg_sub"), &sub) }))
				return false;
		}
	}
	const float vsize[2] = { static_cast<float>(levels[0].gw), static_cast<float>(levels[0].gh) };
	if (!Pass(vec_smooth, nullptr, kMedianBody, { Tex("fg_vec", levels[0].vec, false) }, { Var(pl_var_vec2("fg_vsize"), vsize) }))
		return false;

	// The whole picture's mean cost
	const int n[2] = { cut_part->params.w, cut_part->params.h };
	if (!Pass(cut_part, nullptr, kCostPartBody, { Tex("fg_src", vec_smooth, true) }, {})
		|| !Pass(cut, nullptr, kCostAllBody, { Tex("fg_src", cut_part, false) }, { Var(pl_var_ivec2("fg_n"), n) }))
		return false;
	last_cost = -1.0f; // read only when asked for (a download waits for the GPU)
	return true;
}

bool FrameGen::Draw(float t, pl_tex out)
{
	if (!pair_a || !pair_b || !out || out->params.w != width || out->params.h != height)
		return false;
	const float tt = std::clamp(t, 0.0f, 1.0f);
	const float vscale = static_cast<float>(width) / static_cast<float>(levels[0].w);
	const Tuning &k = tuning;
	const float vsize[2] = { static_cast<float>(levels[0].gw), static_cast<float>(levels[0].gh) };
	return Pass(out, nullptr, kDrawBody,
		{ Tex("fg_a", pair_a, true), Tex("fg_b", pair_b, true), Tex("fg_vec", vec_smooth, true), Tex("fg_cut", cut, false) },
		{ Var(pl_var_float("fg_t"), &tt), Var(pl_var_float("fg_vscale"), &vscale), Var(pl_var_vec2("fg_vsize"), vsize), Var(pl_var_float("fg_leave"), &k.leave), Var(pl_var_float("fg_occ_lo"), &k.occlusion_lo),
		  Var(pl_var_float("fg_occ_hi"), &k.occlusion_hi), Var(pl_var_float("fg_poor_lo"), &k.poor_lo), Var(pl_var_float("fg_poor_hi"), &k.poor_hi),
		  Var(pl_var_float("fg_cut_level"), &k.cut) });
}
