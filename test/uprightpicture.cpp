// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The game in the upright picture of the live stream (gui/src/uprightpicture.cpp), drawn on this computer's
// graphics card as while live, as NV12: which part shows, what is around it, that what the app lays over it
// leaves it alone. A picture whose colours say where each part of it is stands for the game.
// UPRIGHT_TEST_OUT=<folder> keeps what was drawn. "skipped" without a graphics card.

#include "uprightpicture.h"

#include <libplacebo/log.h>
#include <libplacebo/vulkan.h>


#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static int checks = 0, failed = 0;
#define CHECK(x) do { checks++; if(!(x)) { failed++; std::printf("    FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); } } while(0)

static const int W = 540, H = 960;

struct Rgb { int r, g, b; };

struct Drawn
{
	std::vector<uint8_t> y, uv;
	Rgb At(double px, double py) const
	{
		const int x = std::min(W - 1, static_cast<int>(px * W)), row = std::min(H - 1, static_cast<int>(py * H));
		const double l = (y[static_cast<size_t>(row) * W + x] - 16) / 219.0;
		const size_t c = static_cast<size_t>(row / 2) * W + (x / 2) * 2;
		const double cb = (uv[c] - 128) / 224.0, cr = (uv[c + 1] - 128) / 224.0;
		auto to = [](double v) { return static_cast<int>(std::lround(std::min(1.0, std::max(0.0, v)) * 255)); };
		return { to(l + 1.5748 * cr), to(l - 0.1873 * cb - 0.4681 * cr), to(l + 1.8556 * cb) };
	}
	void Save(const std::string &path) const
	{
		FILE *f = std::fopen(path.c_str(), "wb");
		if(!f)
			return;
		std::fprintf(f, "P6\n%d %d\n255\n", W, H);
		for(int row = 0; row < H; row++)
		{
			for(int x = 0; x < W; x++)
			{
				const Rgb c = At((x + 0.5) / W, (row + 0.5) / H);
				const uint8_t px[3] = { static_cast<uint8_t>(c.r), static_cast<uint8_t>(c.g), static_cast<uint8_t>(c.b) };
				std::fwrite(px, 1, 3, f);
			}
		}
		std::fclose(f);
	}
};

static bool Near(const Rgb &c, int r, int g, int b, int by = 12)
{
	const bool ok = std::abs(c.r - r) <= by && std::abs(c.g - g) <= by && std::abs(c.b - b) <= by;
	if(!ok)
		std::printf("    is %d %d %d, not %d %d %d\n", c.r, c.g, c.b, r, g, b);
	return ok;
}

int main()
{
	pl_log log = pl_log_create(PL_API_VER, nullptr);
	struct pl_vulkan_params vk_params = pl_vulkan_default_params;
	vk_params.allow_software = true;
	pl_vulkan vk = pl_vulkan_create(log, &vk_params);
	if(!vk)
	{
		std::printf("skipped: no graphics card here\n");
		return 0;
	}
	pl_gpu gpu = vk->gpu;
	std::printf("drawing on a graphics card\n");

	// The game: red says how far right, green how far down, blue 128
	const int gw = 640, gh = 360;
	std::vector<uint8_t> pixels(static_cast<size_t>(gw) * gh * 4);
	for(int y = 0; y < gh; y++)
	{
		for(int x = 0; x < gw; x++)
		{
			uint8_t *p = &pixels[(static_cast<size_t>(y) * gw + x) * 4];
			p[0] = static_cast<uint8_t>(x * 255 / (gw - 1));
			p[1] = static_cast<uint8_t>(y * 255 / (gh - 1));
			p[2] = 128;
			p[3] = 255;
		}
	}
	pl_fmt rgba = pl_find_named_fmt(gpu, "rgba8");
	struct pl_tex_params game_params = {};
	game_params.w = gw;
	game_params.h = gh;
	game_params.format = rgba;
	game_params.sampleable = true;
	game_params.initial_data = pixels.data();
	pl_tex game_tex = pl_tex_create(gpu, &game_params);

	const enum pl_fmt_caps caps = static_cast<enum pl_fmt_caps>(PL_FMT_CAP_RENDERABLE | PL_FMT_CAP_HOST_READABLE);
	struct pl_tex_params yp = {};
	yp.w = W;
	yp.h = H;
	yp.format = pl_find_fmt(gpu, PL_FMT_UNORM, 1, 8, 8, caps);
	yp.renderable = yp.host_readable = yp.blit_dst = true;
	struct pl_tex_params cp = yp;
	cp.w = W / 2;
	cp.h = H / 2;
	cp.format = pl_find_fmt(gpu, PL_FMT_UNORM, 2, 8, 8, caps);
	pl_tex y_tex = pl_tex_create(gpu, &yp), uv_tex = pl_tex_create(gpu, &cp);
	pl_tex tiny = CreateUprightTiny(gpu);
	pl_renderer renderer = pl_renderer_create(log, gpu);
	CHECK(game_tex && y_tex && uv_tex && tiny && renderer);

	struct pl_frame image = {};
	image.num_planes = 1;
	image.planes[0].texture = game_tex;
	image.planes[0].components = 4;
	for(int c = 0; c < 4; c++)
		image.planes[0].component_mapping[c] = c;
	image.repr = pl_color_repr_rgb;
	image.color = pl_color_space_bt709;
	image.crop = { 0, 0, static_cast<float>(gw), static_cast<float>(gh) };

	const char *out = std::getenv("UPRIGHT_TEST_OUT");
	auto draw = [&](const char *name, const UprightGame &game) {
		struct pl_frame target = {};
		target.num_planes = 2;
		target.planes[0].texture = y_tex;
		target.planes[0].components = 1;
		target.planes[0].component_mapping[0] = PL_CHANNEL_Y;
		target.planes[1].texture = uv_tex;
		target.planes[1].components = 2;
		target.planes[1].component_mapping[0] = PL_CHANNEL_U;
		target.planes[1].component_mapping[1] = PL_CHANNEL_V;
		target.repr.sys = PL_COLOR_SYSTEM_BT_709;
		target.repr.levels = PL_COLOR_LEVELS_LIMITED;
		target.repr.bits.sample_depth = target.repr.bits.color_depth = 8;
		target.color = pl_color_space_bt709;
		target.crop = { 0, 0, static_cast<float>(W), static_cast<float>(H) };
		pl_frame_set_chroma_location(&target, PL_CHROMA_LEFT);
		struct pl_render_params params = pl_render_default_params;
		CHECK(DrawUprightGame(gpu, renderer, tiny, game, &image, target, W, H, params));
		// Then the app lays its display over it, as captureLiveFrame() does: with nothing in it, it changes nothing
		target.crop = { 0, 0, static_cast<float>(W), static_cast<float>(H) };
		params.border = PL_CLEAR_SKIP;
		params.background = PL_CLEAR_SKIP;
		CHECK(pl_render_image(renderer, nullptr, &target, &params));
		Drawn d;
		d.y.resize(static_cast<size_t>(W) * H);
		d.uv.resize(static_cast<size_t>(W) * (H / 2));
		struct pl_tex_transfer_params ty = {};
		ty.tex = y_tex;
		ty.row_pitch = W;
		ty.ptr = d.y.data();
		struct pl_tex_transfer_params tc = {};
		tc.tex = uv_tex;
		tc.row_pitch = W;
		tc.ptr = d.uv.data();
		CHECK(pl_tex_download(gpu, &ty) && pl_tex_download(gpu, &tc));
		if(out)
			d.Save(std::string(out) + "/" + name + ".ppm");
		return d;
	};

	std::printf("the game fills it, the middle of it shows\n");
	{
		const Drawn d = draw("game", UprightGame());
		// 9:16 of a 16:9 picture: 31.6 % of its width
		CHECK(Near(d.At(0.5, 0.5), 128, 128, 128));
		CHECK(Near(d.At(0.01, 0.01), 88, 3, 128) && Near(d.At(0.99, 0.99), 167, 252, 128));
	}
	std::printf("another part of it, closer\n");
	{
		UprightGame g;
		g.focus_x = 0; // as far left as there is something
		const Drawn d = draw("left", g);
		CHECK(Near(d.At(0.01, 0.5), 2, 128, 128) && Near(d.At(0.99, 0.5), 80, 128, 128));
		g.focus_x = 1;
		g.focus_y = 1;
		g.zoom = 2;
		const Drawn z = draw("corner", g);
		CHECK(Near(z.At(0.99, 0.99), 254, 254, 128) && Near(z.At(0.01, 0.01), 215, 129, 128));
	}
	std::printf("below the webcams, black above\n");
	{
		UprightGame g;
		g.y = 0.4f;
		g.height = 0.6f;
		const Drawn d = draw("below", g);
		CHECK(Near(d.At(0.5, 0.1), 0, 0, 0) && Near(d.At(0.5, 0.38), 0, 0, 0));
		// 540 x 576 of the picture: 52.7 % of its width
		CHECK(Near(d.At(0.01, 0.41), 62, 5, 128) && Near(d.At(0.99, 0.99), 194, 252, 128));
	}
	std::printf("all of it, a blurred copy around\n");
	{
		UprightGame g;
		g.y = 0.4f;
		g.height = 0.35f;
		g.whole = true;
		g.blurred = true;
		const Drawn d = draw("whole", g);
		// 540 x 303.75 in the middle of 0.4 .. 0.75
		CHECK(Near(d.At(0.01, 0.575), 3, 128, 128) && Near(d.At(0.99, 0.575), 252, 128, 128));
		const Rgb above = d.At(0.5, 0.1), under = d.At(0.5, 0.95);
		// The copy: darker than the game, and it goes from its top to its bottom
		CHECK(above.b > 15 && above.b < 100 && under.g > above.g + 30 && under.b < 100);
		// No steps in it: smooth from one line to the next
		int most = 0;
		for(int row = 10; row < 300; row++)
			most = std::max(most, std::abs(d.At(0.5, (row + 0.5) / H).g - d.At(0.5, (row + 1.5) / H).g));
		CHECK(most <= 6);
	}

	pl_renderer_destroy(&renderer);
	pl_tex_destroy(gpu, &tiny);
	pl_tex_destroy(gpu, &y_tex);
	pl_tex_destroy(gpu, &uv_tex);
	pl_tex_destroy(gpu, &game_tex);
	pl_vulkan_destroy(&vk);
	pl_log_destroy(&log);
	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
