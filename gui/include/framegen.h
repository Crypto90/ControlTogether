// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_FRAMEGEN_H
#define PSRPT_FRAMEGEN_H

#include <libplacebo/dispatch.h>
#include <libplacebo/gpu.h>
#include <libplacebo/log.h>

#include <cstdint>
#include <initializer_list>

/**
 * Frame generation (docs/frame-generation.md): pictures in between two pictures of the stream, so that
 * a game at 30 frames a second moves like one at 60 on this computer's screen. Only the picture this
 * computer shows: nothing of it is sent anywhere.
 *
 * The motion between the two is found once for the pair, on the graphics card, from their brightness
 * at about 480 pixels wide whatever their size: coarse to fine on three levels, each point of a grid
 * matched symmetrically around the moment in between (the motion that makes the first picture, moved
 * back, and the second, moved on, agree), then smoothed. Each picture in between is the two moved
 * towards its moment and mixed; where they disagree (something appears or is covered), the nearer
 * one; where the motion explains nothing (a cut, smoke, a flash), the nearer picture as it is.
 *
 * libplacebo passes of our own (pl_shader_custom), so the same code runs on Vulkan (MoltenVK on the
 * Mac) and OpenGL. Not thread-safe: one thread at a time, the renderer's.
 */
class FrameGen
{
	public:
		/** What the picture in between is made with; the defaults are tuned on test clips (scripts/framegen-lab). */
		struct Tuning
		{
			/** Search range at the coarsest level, in its pixels (16 times as many at 1080p): the fastest motion followed. */
			int search = 6;
			/** What standing still is favoured by, in brightness per pixel: a HUD, text, a still background stay put. */
			float zero_bias = 0.001f;
			/** What leaving the motion of the neighbourhood costs, per pixel of difference. */
			float smooth = 0.0015f;
			/** The two moved pictures disagree from here (mix) to here (the nearer one only), in RGB distance. */
			float occlusion_lo = 0.10f, occlusion_hi = 0.30f;
			/** A block's match is poor from here to here (brightness per pixel): the nearer picture, unmoved. */
			float poor_lo = 0.06f, poor_hi = 0.14f;
			/** What a pixel taking another motion than the smooth one costs, per pixel of difference, in RGB distance. */
			float leave = 0.004f;
			/** The whole picture matches this poorly or worse: a cut, nothing in between. */
			float cut = 0.10f;
		};

		FrameGen(pl_gpu gpu, pl_log log);
		~FrameGen();
		FrameGen(const FrameGen &) = delete;
		FrameGen &operator=(const FrameGen &) = delete;

		/** Whether this graphics card has what it takes (half-float textures to render into). */
		bool Usable() const { return dispatch && fmt_luma && fmt_vec; }

		/**
		 * The pair the next pictures fall between: a at t = 0, b at t = 1, the same size, sampleable
		 * with linear filtering. The motion between them is found here, once. With ids (anything that
		 * tells pictures apart, such as the frame's pts; 0 for none): when a is the last pair's b,
		 * its brightness is taken over instead of made again.
		 */
		bool SetPair(pl_tex a, pl_tex b, uint64_t a_id = 0, uint64_t b_id = 0);

		/** The picture at t (0 to 1) between the pair into out: renderable, the pair's size. */
		bool Draw(float t, pl_tex out);

		/** How well the motion explained the pair, as of the last SetPair(): its mean cost (brightness per pixel). */
		float LastCost() const { return last_cost; }

		Tuning tuning;

		/** The motion of the last pair (rgba16f: x, y in its finest level's pixels, cost, how clearly it decided), for the lab. */
		pl_tex Motion() const { return vec_smooth; }
		/** Its finest level's width, for turning that motion into the picture's pixels. */
		int MotionLevelWidth() const { return levels[0].w; }

	private:
		struct Level
		{
			pl_tex a = nullptr;
			pl_tex b = nullptr;
			pl_tex vec = nullptr;
			int w = 0, h = 0;   // the brightness pictures
			int gw = 0, gh = 0; // the grid of motion, one point every 4 pixels
		};

		bool Prepare(int w, int h);
		bool Pass(pl_tex target, const char *header, const char *body,
			std::initializer_list<struct pl_shader_desc> descriptors, std::initializer_list<struct pl_shader_var> variables);
		bool Texture(pl_tex *tex, pl_fmt fmt, int w, int h);

		pl_gpu gpu;
		pl_log log;
		pl_dispatch dispatch = nullptr;
		pl_fmt fmt_luma = nullptr;
		pl_fmt fmt_vec = nullptr;
		pl_fmt fmt_pos = nullptr;
		static constexpr int kLevels = 3;
		Level levels[kLevels]; // 0 the finest (about 480 wide), kLevels - 1 the coarsest
		pl_tex vec_smooth = nullptr;
		pl_tex global = nullptr;   // the picture's dominant motion, at the coarsest level
		pl_tex cut_part = nullptr; // the motion's cost, 8 x 8 grid points to a pixel
		pl_tex cut = nullptr;      // and all of it in one
		uint64_t last_b_id = 0;
		pl_tex pair_a = nullptr;
		pl_tex pair_b = nullptr;
		int width = 0, height = 0;
		float last_cost = 0.0f;
};

#endif // PSRPT_FRAMEGEN_H
