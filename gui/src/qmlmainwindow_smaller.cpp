// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The smaller picture for guests (smallerpicture.h): the decoded game picture drawn once more,
// at 720p, as NV12, and read back without waiting, the way going live reads its picture back
// (QmlMainWindow::captureLiveFrame), but without scene or display: the guests' own game.

#include "qmlmainwindow.h"
#include "smallerpicture.h"

#include "chiaki/time.h"

void QmlMainWindow::releaseSmallerCapture()
{
    pl_gpu gpu = placeboGpu();
    if (!gpu)
        return;
    for (LiveReadback &slot : smaller_readback) {
        pl_buf_destroy(gpu, &slot.y);
        pl_buf_destroy(gpu, &slot.uv);
        slot.pending = false;
    }
    pl_tex_destroy(gpu, &smaller_y);
    pl_tex_destroy(gpu, &smaller_uv);
    pl_renderer_destroy(&smaller_renderer);
    smaller_width = smaller_height = 0;
    smaller_readback_next = 0;
    smaller_sync_y.clear();
    smaller_sync_uv.clear();
}

void QmlMainWindow::collectSmallerReadbacks(bool wait)
{
    pl_gpu gpu = placeboGpu();
    if (!gpu || !smaller_y)
        return;
    SmallerPicture &picture = SmallerPicture::Get();
    // Oldest first: each one handed over replaces the one before
    for (int i = 0; i < 3; i++) {
        LiveReadback &slot = smaller_readback[(smaller_readback_next + i) % 3];
        if (!slot.pending)
            continue;
        const uint64_t timeout = wait ? 100000000ULL : 0;
        if (pl_buf_poll(gpu, slot.y, timeout) || pl_buf_poll(gpu, slot.uv, timeout))
            continue;
        slot.pending = false;
        if (slot.y->data && slot.uv->data) {
            picture.PushFrame(slot.y->data, smaller_width, slot.uv->data, smaller_width, smaller_width, smaller_height);
            continue;
        }
        smaller_sync_y.resize(slot.y->params.size);
        smaller_sync_uv.resize(slot.uv->params.size);
        if (pl_buf_read(gpu, slot.y, 0, smaller_sync_y.data(), smaller_sync_y.size())
            && pl_buf_read(gpu, slot.uv, 0, smaller_sync_uv.data(), smaller_sync_uv.size()))
            picture.PushFrame(smaller_sync_y.data(), smaller_width, smaller_sync_uv.data(), smaller_width, smaller_width, smaller_height);
    }
}

void QmlMainWindow::captureSmallerFrame(const struct pl_frame *image)
{
    SmallerPicture &picture = SmallerPicture::Get();
    if (!picture.Running()) {
        if (smaller_renderer)
            releaseSmallerCapture();
        return;
    }
    collectSmallerReadbacks(false);
    // No game picture (yet): the encoder shows the last one again now and then
    if (!image)
        return;
    int width = 0, height = 0;
    if (!picture.WantsFrame(static_cast<int64_t>(chiaki_time_now_monotonic_us()), &width, &height))
        return;

    pl_gpu gpu = placeboGpu();
    if (!smaller_renderer || width != smaller_width || height != smaller_height) {
        releaseSmallerCapture();
        const enum pl_fmt_caps caps = static_cast<enum pl_fmt_caps>(PL_FMT_CAP_RENDERABLE | PL_FMT_CAP_HOST_READABLE);
        pl_fmt r8 = pl_find_fmt(gpu, PL_FMT_UNORM, 1, 8, 8, caps);
        pl_fmt rg8 = pl_find_fmt(gpu, PL_FMT_UNORM, 2, 8, 8, caps);
        if (!r8 || !rg8) {
            qCWarning(chiakiGui) << "Smaller picture: this GPU cannot draw it (no readable R8/RG8)";
            return;
        }
        struct pl_tex_params y_params = {
            .w = width,
            .h = height,
            .format = r8,
            .renderable = true,
            .host_readable = true,
        };
        struct pl_tex_params uv_params = y_params;
        uv_params.w = width / 2;
        uv_params.h = height / 2;
        uv_params.format = rg8;
        smaller_y = pl_tex_create(gpu, &y_params);
        smaller_uv = pl_tex_create(gpu, &uv_params);
        smaller_renderer = pl_renderer_create(placebo_log, gpu);
        if (!smaller_y || !smaller_uv || !smaller_renderer) {
            qCWarning(chiakiGui) << "Smaller picture: could not create its textures";
            releaseSmallerCapture();
            return;
        }
        const bool can_map = gpu->limits.max_mapped_size >= static_cast<size_t>(width) * height;
        for (LiveReadback &slot : smaller_readback) {
            struct pl_buf_params y_buf = {
                .size = static_cast<size_t>(width) * height,
                .host_readable = !can_map,
                .host_mapped = can_map,
            };
            struct pl_buf_params uv_buf = y_buf;
            uv_buf.size = static_cast<size_t>(width) * (height / 2);
            slot.y = pl_buf_create(gpu, &y_buf);
            slot.uv = pl_buf_create(gpu, &uv_buf);
            if (!slot.y || !slot.uv) {
                for (LiveReadback &s : smaller_readback) {
                    pl_buf_destroy(gpu, &s.y);
                    pl_buf_destroy(gpu, &s.uv);
                }
                qCInfo(chiakiGui) << "Smaller picture: reading it back the slow way (no mapped buffers)";
                break;
            }
        }
        smaller_width = width;
        smaller_height = height;
        qCInfo(chiakiGui) << "Smaller picture: drawing the game picture at" << width << "x" << height;
    }

    const bool mapped = smaller_readback[0].y != nullptr;
    LiveReadback &slot = smaller_readback[smaller_readback_next];
    if (mapped && slot.pending) {
        // The GPU is three pictures behind: wait for the oldest instead of piling up more
        collectSmallerReadbacks(true);
        if (slot.pending)
            return;
    }

    struct pl_frame target = {};
    target.num_planes = 2;
    target.planes[0].texture = smaller_y;
    target.planes[0].components = 1;
    target.planes[0].component_mapping[0] = PL_CHANNEL_Y;
    target.planes[1].texture = smaller_uv;
    target.planes[1].components = 2;
    target.planes[1].component_mapping[0] = PL_CHANNEL_U;
    target.planes[1].component_mapping[1] = PL_CHANNEL_V;
    target.repr.sys = PL_COLOR_SYSTEM_BT_709;
    target.repr.levels = PL_COLOR_LEVELS_LIMITED;
    target.repr.alpha = PL_ALPHA_NONE;
    target.repr.bits.sample_depth = 8;
    target.repr.bits.color_depth = 8;
    // HDR from the console is tone mapped: the guests' decoders get ordinary SDR H.264
    target.color = pl_color_space_bt709;
    target.crop = {0, 0, static_cast<float>(width), static_cast<float>(height)};
    pl_frame_set_chroma_location(&target, PL_CHROMA_LEFT);
    // The whole game picture, with black bars if its shape differs
    pl_rect2df_aspect_copy(&target.crop, &image->crop, 0.0);

    // Plain scaling: this picture is for decoders far away, not for this screen's upscalers
    struct pl_render_params params = pl_render_fast_params;
    if (!pl_render_image(smaller_renderer, image, &target, &params)) {
        qCWarning(chiakiGui) << "Smaller picture: could not draw it";
        return;
    }

    if (mapped) {
        struct pl_tex_transfer_params y_transfer = {
            .tex = smaller_y,
            .row_pitch = static_cast<size_t>(width),
            .buf = slot.y,
        };
        struct pl_tex_transfer_params uv_transfer = {
            .tex = smaller_uv,
            .row_pitch = static_cast<size_t>(width),
            .buf = slot.uv,
        };
        if (pl_tex_download(gpu, &y_transfer) && pl_tex_download(gpu, &uv_transfer)) {
            slot.pending = true;
            smaller_readback_next = (smaller_readback_next + 1) % 3;
        }
        pl_gpu_flush(gpu);
    } else {
        smaller_sync_y.resize(static_cast<size_t>(width) * height);
        smaller_sync_uv.resize(static_cast<size_t>(width) * (height / 2));
        struct pl_tex_transfer_params y_transfer = {
            .tex = smaller_y,
            .row_pitch = static_cast<size_t>(width),
            .ptr = smaller_sync_y.data(),
        };
        struct pl_tex_transfer_params uv_transfer = {
            .tex = smaller_uv,
            .row_pitch = static_cast<size_t>(width),
            .ptr = smaller_sync_uv.data(),
        };
        if (pl_tex_download(gpu, &y_transfer) && pl_tex_download(gpu, &uv_transfer))
            picture.PushFrame(smaller_sync_y.data(), width, smaller_sync_uv.data(), width, width, height);
    }
}
