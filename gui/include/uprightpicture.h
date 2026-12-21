// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_UPRIGHTPICTURE_H
#define CHIAKI_UPRIGHTPICTURE_H

#include <libplacebo/renderer.h>

/** Where the game goes in the upright picture of the live stream; all in parts of its width and height. */
struct UprightGame
{
	float x = 0, y = 0, width = 1, height = 1;
	/** All of the game, as large as fits there; else it fills the place and is cut. */
	bool whole = false;
	/** Which part shows where it is cut: the middle of it, in parts of the game picture, and how much closer. */
	float focus_x = 0.5f, focus_y = 0.5f;
	float zoom = 1;
	/** Around it a blurred, darker copy of the game, else black. */
	bool blurred = false;
};

/** The game drawn tiny, for the blurred copy of it: made large again it is blurred, at next to no cost. */
pl_tex CreateUprightTiny(pl_gpu gpu);

/** Draws the game into the whole of `target` (`width` x `height`, its planes made with blit_dst); its crop is left changed. */
bool DrawUprightGame(pl_gpu gpu, pl_renderer renderer, pl_tex tiny, const UprightGame &game, const struct pl_frame *image,
	struct pl_frame &target, int width, int height, const struct pl_render_params &params);

#endif // CHIAKI_UPRIGHTPICTURE_H
