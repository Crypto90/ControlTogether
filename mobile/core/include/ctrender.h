/* SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL */
/*
 * The desktop's Settings › Picture › Rendering and Your screen on the phones (ctrender.cpp): the
 * same renderer, libplacebo, with the same presets, the same custom renderer settings (its options
 * by their own names, as the desktop keeps them), the same FSR and FSRCNNX shaders, the same frame
 * queue and blending, the desktop's own pictures in between (gui/src/framegen.cpp) and the same
 * display target. OpenGL ES on Android (from a SurfaceTexture), Vulkan on iOS (MoltenVK, Metal
 * underneath, from VideoToolbox's or the processor's pictures).
 *
 * While nothing in the settings asks for it (ct_render_direct), the apps leave the picture to the
 * system as before: MediaCodec or the display layer straight onto the screen, HDR as the stream has
 * it, the least delay. The core is built with it where CTMOBILE_PLACEBO points at a libplacebo
 * build; ct_render_available says whether it was.
 */

#ifndef CTRENDER_H
#define CTRENDER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct ct_video_color;

/*
 * The settings, as text: one "key=value" per line, the desktop's names and values.
 *   preset             fast, default, high_quality (the desktop's default), high_quality_spatial,
 *                      high_quality_advanced_spatial, custom
 *   vsync              yes, no (no)
 *   frame_queue        yes (Frame queue), no (Direct, the default)
 *   smooth_motion      0 Off, 1 Blend pictures, 2 Generate pictures
 *   frame_mixer        oversample, hermite, linear, cubic (Blend with)
 *   target_prim, target_trc, target_peak, target_contrast
 *                      Your screen: libplacebo's pl_color_primaries and pl_color_transfer, nits,
 *                      n:1 (-1 infinite); 0 is Auto
 *   colours            yes when the Colour settings apply; brightness, contrast, saturation, hue,
 *                      gamma, temperature (ct_picture_adjust's)
 *   placebo.<option>   one of the custom renderer settings the person changed (the desktop's
 *                      placebo_settings: upscaler, deband_threshold, tone_mapping, ...), applied as
 *                      the desktop applies them with Custom: over libplacebo's default preset
 * Unknown keys are left alone, so older and newer apps read each other's settings.
 */

/* 1 when this build has the renderer. */
int ct_render_available(void);

/*
 * 1 when nothing in the settings asks for the renderer: the Fast preset, no vertical sync, Direct
 * delivery, smoother motion off, Your screen on Auto and the colours as they are. The picture then
 * goes to the screen as the system shows it.
 */
int ct_render_direct(const char *settings);

/*
 * The delay the settings add to each picture, in milliseconds, for a stream at `stream_fps` on a
 * screen at `refresh_hz` (a guide, as the settings explain it; the drawing's own time comes on top).
 */
double ct_render_added_delay_ms(const char *settings, double stream_fps, double refresh_hz);

/* Where the renderer's log lines go (libplacebo's warnings and its own); NULL for none. */
void ct_render_set_logger(void (*logger)(const char *line));

typedef struct ct_render ct_render;

/*
 * Android: OpenGL ES 3 (or 2) on the calling thread's current EGL context and window surface,
 * `get_proc_address` its eglGetProcAddress. Every call after this on the same thread. NULL when
 * the context will not do.
 */
ct_render *ct_render_new_gl(void *(*get_proc_address)(const char *name), void (*swap_buffers)(void *opaque), void *opaque);

/*
 * iOS: Vulkan through MoltenVK onto a CAMetalLayer (passed as a pointer). Every call after this
 * on one thread at a time. NULL where the build has no Vulkan.
 */
ct_render *ct_render_new_metal(void *ca_metal_layer);

void ct_render_free(ct_render *r);

/* New settings (the text above): from the next picture on. */
void ct_render_set(ct_render *r, const char *settings);

/*
 * The screen: its drawable size in pixels, refresh rate, whether the surface takes HDR (PQ in
 * BT.2020: the app made it so) and the screen's peak brightness in nits (0 when unknown).
 */
void ct_render_screen(ct_render *r, int width, int height, double refresh_hz, int hdr, float peak_nits);

/*
 * Where the picture goes on the screen: the apps' Fit, Zoom and Stretch (the page's).
 *   CT_RENDER_FIT      its shape kept, black around it (the default)
 *   CT_RENDER_ZOOM     from `zoom` 0 up (to 4) the fitted picture 1 + zoom times as large; towards
 *                      -1 the black bars go, at -1 it covers the screen; what reaches beyond is cut
 *   CT_RENDER_STRETCH  the whole screen, its shape not kept
 * From the next drawing on; a picture drawn with the screen's own size again where it changes.
 */
#define CT_RENDER_FIT 0
#define CT_RENDER_ZOOM 1
#define CT_RENDER_STRETCH 2
void ct_render_place(ct_render *r, int fit, double zoom);

/*
 * The same rule for a view of view_w x view_h and a picture of pic_w x pic_h (any units): the box
 * the picture takes, as x, y, width and height from the view's top left (it may reach beyond the
 * view with Zoom). For the apps' views where the system draws the picture.
 */
void ct_render_box(int fit, double zoom, double view_w, double view_h, double pic_w, double pic_h, double box[4]);

/* The stream's colours (ct_video_color_read); without them BT.709 SDR, or HDR10 for `hdr`. */
void ct_render_colour(ct_render *r, const struct ct_video_color *c);

/*
 * Android: the picture a SurfaceTexture has just latched into `texture` (GL_TEXTURE_EXTERNAL_OES),
 * with its transform matrix (getTransformMatrix) and size. `time_s` is when it came (a monotonic
 * clock in seconds, the same as ct_render_draw's). 1 when taken, 0 when left out (no room), -1 on
 * an error.
 */
int ct_render_push_oes(ct_render *r, unsigned int texture, const float transform[16], int width, int height, double time_s);

/*
 * iOS: a decoded picture's planes in memory: the luma, then Cb and Cr side by side at half the
 * size. `bits` 8 (NV12) or 10 (P010: 16-bit words, the value in the high bits). Copied before this
 * returns. Same answers as ct_render_push_oes.
 */
int ct_render_push_nv12(ct_render *r, const void *y, size_t y_stride, const void *uv, size_t uv_stride, int width, int height,
	int bits, int full_range, double time_s);

/*
 * Draws for a refresh due at `time_s` and hands it to the screen. 1 drawn, 0 nothing to draw (no
 * new picture yet), -1 failed (the app goes back to showing the picture directly).
 */
int ct_render_draw(ct_render *r, double time_s);

/*
 * 1 when the renderer wants ct_render_draw at every refresh of the screen (Frame queue, or
 * Smoother motion, which takes the queue), 0 when once for each picture as it comes.
 */
int ct_render_paced(const ct_render *r);

/*
 * 1 when each picture waits for the screen's refresh (Vertical sync): eglSwapInterval 1 on
 * Android, the swapchain's FIFO on iOS. Phones never tear: without it a newer picture replaces one
 * that waits, with it each waits its turn (steadier, up to a refresh later).
 */
int ct_render_vsync(const ct_render *r);

/*
 * 1 when the last picture drawn went to the screen as HDR (PQ or HLG: the surface takes HDR, or Your
 * screen says so), 0 when in SDR. An app whose screen shows HDR keeps an HDR picture with the system
 * where its renderer gets no HDR surface (iOS: the swapchain the system gave).
 */
int ct_render_output_hdr(const ct_render *r);

/* A line for the log: what the renderer does now (preset, scaling, delivery, motion). */
const char *ct_render_describe(const ct_render *r);

/*
 * The custom renderer settings' pages, as the desktop's dialogs have them, for the apps to draw:
 * JSON, {"seed":{key:value...}, "pages":[{"id","title","sections":[{"title","groups":[{"title",
 * "text","rows":[...]}]}]}]}. A row has "kind" (choice, toggle, amount, count, note, link, open),
 * "key" (the option; the page's id for open, the address for link), "title", "text", "default" (the
 * value shown while none was written), "when" ("key=a|b;key2!=c": shown while each holds, by the
 * values shown), "choices" ([[label, value]...], a value "" removes the key: the desktop's Custom
 * preset) and for amounts "from", "to", "step", "decimals" (the value written with as many). The
 * seed is what the desktop writes at its first start: the apps write it once too. Each value goes
 * into the settings as "placebo.<key>=<value>" once it was written (ct_render_set). `gles`: 1 where
 * the renderer draws with OpenGL ES (Android), which leaves out what it cannot do.
 */
const char *ct_render_options(int gles);

/* For the core's test: every value of the pages and the seed given to libplacebo; how many it took, 0 when one was refused (`why`). */
int ct_render_options_verify(char *why, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* CTRENDER_H */
