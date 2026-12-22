// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "uprightpicture.h"

#include <algorithm>
#include <cmath>

namespace {

/** The largest part of the game picture with this shape, `zoom` times closer, around the focus. */
pl_rect2df Cut(const pl_rect2df &crop, float aspect, float zoom, float focus_x, float focus_y)
{
	const float iw = pl_rect_w(crop), ih = pl_rect_h(crop);
	float w = std::abs(iw), h = std::abs(ih);
	if(w / h > aspect)
		w = h * aspect;
	else
		h = w / aspect;
	w /= std::max(1.0f, zoom);
	h /= std::max(1.0f, zoom);
	const float x = std::clamp(focus_x * std::abs(iw) - w / 2, 0.0f, std::abs(iw) - w);
	const float y = std::clamp(focus_y * std::abs(ih) - h / 2, 0.0f, std::abs(ih) - h);
	// A picture may come mirrored: its crop then runs backwards
	const float sx = iw < 0 ? -1.0f : 1.0f, sy = ih < 0 ? -1.0f : 1.0f;
	pl_rect2df part;
	part.x0 = crop.x0 + sx * x;
	part.x1 = part.x0 + sx * w;
	part.y0 = crop.y0 + sy * y;
	part.y1 = part.y0 + sy * h;
	return part;
}

} // namespace

pl_tex CreateUprightTiny(pl_gpu gpu)
{
	pl_fmt rgba = pl_find_fmt(gpu, PL_FMT_UNORM, 4, 8, 8, static_cast<enum pl_fmt_caps>(PL_FMT_CAP_RENDERABLE | PL_FMT_CAP_LINEAR));
	if(!rgba)
		return nullptr;
	struct pl_tex_params p = {};
	p.w = 27;
	p.h = 48;
	p.format = rgba;
	p.sampleable = true;
	p.renderable = true;
	return pl_tex_create(gpu, &p);
}

bool DrawUprightGame(pl_gpu gpu, pl_renderer renderer, pl_tex tiny, const UprightGame &game, const struct pl_frame *image,
	struct pl_frame &target, int width, int height, const struct pl_render_params &params)
{
	const float w = static_cast<float>(width), h = static_cast<float>(height);
	pl_rect2df place = { game.x * w, game.y * h, (game.x + game.width) * w, (game.y + game.height) * h };
	struct pl_frame source = *image;
	if(game.whole)
		pl_rect2df_aspect_copy(&place, &image->crop, 0.0f);
	else
		source.crop = Cut(image->crop, pl_rect_w(place) / std::max(1.0f, pl_rect_h(place)), game.zoom, game.focus_x, game.focus_y);
	const bool everywhere = place.x0 <= 0 && place.y0 <= 0 && place.x1 >= w && place.y1 >= h;

	if(!everywhere)
	{
		const pl_rect2df all = { 0, 0, w, h };
		target.crop = all;
		if(game.blurred && tiny)
		{
			struct pl_frame small = {};
			small.num_planes = 1;
			small.planes[0].texture = tiny;
			small.planes[0].components = 4;
			for(int c = 0; c < 4; c++)
				small.planes[0].component_mapping[c] = c;
			small.repr = pl_color_repr_rgb;
			small.color = target.color;
			const float tw = static_cast<float>(tiny->params.w), th = static_cast<float>(tiny->params.h);
			small.crop = { 0, 0, tw, th };
			struct pl_frame behind = *image;
			behind.crop = Cut(image->crop, w / h, 1, 0.5f, 0.5f);
			struct pl_render_params soft = pl_render_fast_params;
			soft.downscaler = &pl_filter_box;
			if(!pl_render_image(renderer, &behind, &small, &soft))
				return false;
			// Darker, so that what lies on it stands out
			struct pl_color_adjustment darker = pl_color_adjustment_neutral;
			darker.contrast = 0.45f;
			soft.color_adjustment = &darker;
			soft.upscaler = &pl_filter_gaussian;
			if(!pl_render_image(renderer, &small, &target, &soft))
				return false;
		}
		else
		{
			const float black[3] = { 0, 0, 0 };
			pl_frame_clear(gpu, &target, black);
		}
	}
	target.crop = place;
	struct pl_render_params over = params;
	if(!everywhere)
		over.border = PL_CLEAR_SKIP;
	return pl_render_image(renderer, &source, &target, &over);
}
