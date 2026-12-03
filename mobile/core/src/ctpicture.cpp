// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The picture's own colours and a decoder on the processor, for the apps (ctmobile.h):
//
// - The desktop's Colour settings (libplacebo's pl_color_adjustment) as one matrix, an offset and
//   an exponent, which the apps' shaders and Core Image filters apply to the decoded picture.
//   libplacebo works them into the YCbCr decoding; on R'G'B' that comes as decoded from the
//   device's decoder it is the same with a BT.709 YCbCr model around it, as libplacebo does for RGB.
// - FFmpeg's libavcodec (H.264 and H.265 only) where the core is built with it (CTMOBILE_SOFTDEC).

#include "ctmobile.h"

#include <cmath>
#include <cstdint>
#include <cstring>

#if CTMOBILE_SOFTDEC
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
#include <libavutil/log.h>
#include <libavutil/pixdesc.h>
}
#endif

namespace {

struct M3
{
	double m[3][3];

	M3 operator*(const M3 &o) const
	{
		M3 r{};
		for(int i = 0; i < 3; i++)
			for(int j = 0; j < 3; j++)
				for(int k = 0; k < 3; k++)
					r.m[i][j] += m[i][k] * o.m[k][j];
		return r;
	}

	M3 Inverse() const
	{
		const double (&a)[3][3] = m;
		const double det = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1])
			- a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0])
			+ a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
		M3 r{};
		if(std::fabs(det) < 1e-12)
			return r;
		const double d = 1.0 / det;
		r.m[0][0] = (a[1][1] * a[2][2] - a[1][2] * a[2][1]) * d;
		r.m[0][1] = (a[0][2] * a[2][1] - a[0][1] * a[2][2]) * d;
		r.m[0][2] = (a[0][1] * a[1][2] - a[0][2] * a[1][1]) * d;
		r.m[1][0] = (a[1][2] * a[2][0] - a[1][0] * a[2][2]) * d;
		r.m[1][1] = (a[0][0] * a[2][2] - a[0][2] * a[2][0]) * d;
		r.m[1][2] = (a[0][2] * a[1][0] - a[0][0] * a[1][2]) * d;
		r.m[2][0] = (a[1][0] * a[2][1] - a[1][1] * a[2][0]) * d;
		r.m[2][1] = (a[0][1] * a[2][0] - a[0][0] * a[2][1]) * d;
		r.m[2][2] = (a[0][0] * a[1][1] - a[0][1] * a[1][0]) * d;
		return r;
	}
};

struct Xy
{
	double x, y;
};

/** The Planckian locus (Kim et al.'s cubic spline), 1667 K to 25000 K. */
Xy Blackbody(double t)
{
	t = std::fmin(std::fmax(t, 1667.0), 25000.0);
	const double t2 = t * t, t3 = t2 * t;
	double x;
	if(t <= 4000.0)
		x = -0.2661239e9 / t3 - 0.2343589e6 / t2 + 0.8776956e3 / t + 0.179910;
	else
		x = -3.0258469e9 / t3 + 2.1070379e6 / t2 + 0.2226347e3 / t + 0.240390;
	const double x2 = x * x, x3 = x2 * x;
	double y;
	if(t <= 2222.0)
		y = -1.1063814 * x3 - 1.34811020 * x2 + 2.18555832 * x - 0.20219683;
	else if(t <= 4000.0)
		y = -0.9549476 * x3 - 1.37418593 * x2 + 2.09137015 * x - 0.16748867;
	else
		y = 3.0817580 * x3 - 5.87338670 * x2 + 3.75112997 * x - 0.37001483;
	return { x, y };
}

/** CIE daylight, 4000 K to 25000 K. */
Xy Daylight(double t)
{
	t = std::fmin(std::fmax(t, 4000.0), 25000.0);
	const double t2 = t * t, t3 = t2 * t;
	const double x = t <= 7000.0 ? -4.6070e9 / t3 + 2.9678e6 / t2 + 0.09911e3 / t + 0.244063
		: -2.0064e9 / t3 + 1.9018e6 / t2 + 0.24748e3 / t + 0.237040;
	return { x, -3.0 * x * x + 2.870 * x - 0.275 };
}

/** A white of this temperature, as libplacebo's pl_white_from_temp: the Planckian locus below 2500 K, daylight above 4000 K. */
Xy White(double t)
{
	const Xy a = Blackbody(t), b = Daylight(t);
	double f = (t - 2500.0) / (4000.0 - 2500.0);
	f = std::fmin(std::fmax(f, 0.0), 1.0);
	return { (1.0 - f) * a.x + f * b.x, (1.0 - f) * a.y + f * b.y };
}

/** Bradford: XYZ seen under one white to XYZ under another. */
M3 Adaptation(Xy src, Xy dst)
{
	const M3 bradford = { { { 0.8951, 0.2664, -0.1614 }, { -0.7502, 1.7135, 0.0367 }, { 0.0389, -0.0685, 1.0296 } } };
	double s[3], d[3];
	{
		const double xyz[3] = { src.x / src.y, 1.0, (1.0 - src.x - src.y) / src.y };
		for(int i = 0; i < 3; i++)
			s[i] = bradford.m[i][0] * xyz[0] + bradford.m[i][1] * xyz[1] + bradford.m[i][2] * xyz[2];
	}
	{
		const double xyz[3] = { dst.x / dst.y, 1.0, (1.0 - dst.x - dst.y) / dst.y };
		for(int i = 0; i < 3; i++)
			d[i] = bradford.m[i][0] * xyz[0] + bradford.m[i][1] * xyz[1] + bradford.m[i][2] * xyz[2];
	}
	M3 scale{};
	for(int i = 0; i < 3; i++)
		scale.m[i][i] = d[i] / s[i];
	return bradford.Inverse() * scale * bradford;
}

} // namespace

extern "C" {

void ct_picture_neutral(ct_picture_adjust *a)
{
	if(!a)
		return;
	a->brightness = 0.0f;
	a->contrast = 1.0f;
	a->saturation = 1.0f;
	a->hue = 0.0f;
	a->gamma = 1.0f;
	a->temperature = 0.0f;
}

int ct_picture_is_neutral(const ct_picture_adjust *a)
{
	if(!a)
		return 1;
	auto near = [](float v, float n) { return std::fabs(v - n) < 0.0005f; };
	return near(a->brightness, 0) && near(a->contrast, 1) && near(a->saturation, 1) && near(a->hue, 0)
		&& near(a->gamma, 1) && near(a->temperature, 0) ? 1 : 0;
}

float ct_picture_matrix(const ct_picture_adjust *a, float m[12])
{
	ct_picture_adjust n;
	ct_picture_neutral(&n);
	if(!a)
		a = &n;
	// R'G'B' to Y'CbCr and back, BT.709
	const double kr = 0.2126, kb = 0.0722, kg = 1.0 - kr - kb;
	const M3 to_ycbcr = { { { kr, kg, kb },
		{ -kr / (2.0 * (1.0 - kb)), -kg / (2.0 * (1.0 - kb)), 0.5 },
		{ 0.5, -kg / (2.0 * (1.0 - kr)), -kb / (2.0 * (1.0 - kr)) } } };
	const M3 to_rgb = to_ycbcr.Inverse();
	// Hue turns [Cb, Cr], saturation scales it (libplacebo's apply_hue_sat on the decoding matrix's columns)
	const double c = a->saturation * std::cos(a->hue), s = a->saturation * std::sin(a->hue);
	const M3 hue_sat = { { { 1, 0, 0 }, { 0, c, s }, { 0, -s, c } } };
	M3 total = to_rgb * hue_sat * to_ycbcr;
	// Contrast: the gain of all of it
	for(auto &row : total.m)
		for(double &v : row)
			v *= a->contrast;
	// Temperature: a white of 6500 K moved to the chosen one, relative to BT.709's primaries
	if(std::fabs(a->temperature) > 0.0005f)
	{
		const M3 rgb_to_xyz = { { { 0.4124564, 0.3575761, 0.1804375 }, { 0.2126729, 0.7151522, 0.0721750 },
			{ 0.0193339, 0.1191920, 0.9503041 } } };
		const M3 adapt = rgb_to_xyz.Inverse() * Adaptation(White(6500.0), White(6500.0 + 3500.0 * a->temperature)) * rgb_to_xyz;
		total = adapt * total;
	}
	for(int i = 0; i < 3; i++)
		for(int j = 0; j < 3; j++)
			m[i * 3 + j] = static_cast<float>(total.m[i][j]);
	// Brightness: lifts (or lowers) the black
	for(int i = 0; i < 3; i++)
		m[9 + i] = a->brightness;
	if(a->gamma <= 0.0f)
	{
		std::memset(m, 0, sizeof(float) * 12); // black, as libplacebo makes it
		return 1.0f;
	}
	return 1.0f / a->gamma;
}

} // extern "C"

// ------------------------------------------------------------------ the decoder on the processor

#if CTMOBILE_SOFTDEC

struct ct_softdec
{
	AVCodecContext *context = nullptr;
	AVPacket *packet = nullptr;
	AVFrame *frame = nullptr; // the newest picture
	AVFrame *next = nullptr;
	bool ready = false;
};

extern "C" {

int ct_softdec_available(void) { return 1; }

ct_softdec *ct_softdec_new(int codec)
{
	av_log_set_level(AV_LOG_FATAL); // a damaged frame is said by its answer, not on the console
	const AVCodec *c = avcodec_find_decoder(codec == CT_CODEC_H264 ? AV_CODEC_ID_H264 : AV_CODEC_ID_HEVC);
	if(!c)
		return nullptr;
	auto *d = new ct_softdec;
	d->context = avcodec_alloc_context3(c);
	d->packet = av_packet_alloc();
	d->frame = av_frame_alloc();
	d->next = av_frame_alloc();
	if(!d->context || !d->packet || !d->frame || !d->next)
	{
		ct_softdec_free(d);
		return nullptr;
	}
	// Each picture out as soon as it is decoded: no frames held back for reordering, no frame
	// threads (each would hold one more); slices in parallel where the stream has them
	d->context->flags |= AV_CODEC_FLAG_LOW_DELAY;
	d->context->flags2 |= AV_CODEC_FLAG2_FAST;
	d->context->thread_type = FF_THREAD_SLICE;
	d->context->thread_count = 0;
	if(avcodec_open2(d->context, c, nullptr) < 0)
	{
		ct_softdec_free(d);
		return nullptr;
	}
	return d;
}

int ct_softdec_decode(ct_softdec *d, const uint8_t *data, size_t size, int *width, int *height, int *full_range)
{
	if(!d || !data || !size)
		return -1;
	d->ready = false;
	av_packet_unref(d->packet);
	if(av_new_packet(d->packet, static_cast<int>(size)) < 0)
		return -1;
	std::memcpy(d->packet->data, data, size);
	int r = avcodec_send_packet(d->context, d->packet);
	if(r < 0 && r != AVERROR(EAGAIN))
		return -1;
	// The newest picture that is ready (avcodec_receive_frame empties the frame it is given even
	// when it has none, so each goes into `next` first)
	int got = 0;
	for(;;)
	{
		r = avcodec_receive_frame(d->context, d->next);
		if(r == AVERROR(EAGAIN) || r == AVERROR_EOF)
			break;
		if(r < 0)
			return -1;
		const AVPixFmtDescriptor *desc = av_pix_fmt_desc_get(static_cast<AVPixelFormat>(d->next->format));
		// Planar 4:2:0, 8 to 16 bits, is what H.264 and H.265 streams of consoles and computers are
		if(!desc || desc->nb_components < 3 || (desc->flags & AV_PIX_FMT_FLAG_RGB) || desc->log2_chroma_w != 1
			|| desc->log2_chroma_h != 1 || (desc->flags & AV_PIX_FMT_FLAG_PLANAR) == 0)
		{
			av_frame_unref(d->next);
			return -1;
		}
		av_frame_unref(d->frame);
		av_frame_move_ref(d->frame, d->next);
		got = 1;
	}
	d->ready = got != 0;
	if(!got)
		return 0;
	if(width)
		*width = d->frame->width;
	if(height)
		*height = d->frame->height;
	if(full_range)
		*full_range = d->frame->color_range == AVCOL_RANGE_JPEG || d->frame->format == AV_PIX_FMT_YUVJ420P ? 1 : 0;
	return 1;
}

void ct_softdec_nv12(ct_softdec *d, uint8_t *y, size_t y_stride, uint8_t *uv, size_t uv_stride)
{
	if(!d || !d->ready || !y || !uv)
		return;
	const AVFrame *f = d->frame;
	const AVPixFmtDescriptor *desc = av_pix_fmt_desc_get(static_cast<AVPixelFormat>(f->format));
	const int depth = desc ? desc->comp[0].depth : 8;
	const int w = f->width, h = f->height, cw = (w + 1) / 2, ch = (h + 1) / 2;
	if(depth <= 8)
	{
		for(int row = 0; row < h; row++)
			std::memcpy(y + row * y_stride, f->data[0] + row * f->linesize[0], static_cast<size_t>(w));
		for(int row = 0; row < ch; row++)
		{
			const uint8_t *cb = f->data[1] + row * f->linesize[1];
			const uint8_t *cr = f->data[2] + row * f->linesize[2];
			uint8_t *out = uv + row * uv_stride;
			for(int i = 0; i < cw; i++)
			{
				out[2 * i] = cb[i];
				out[2 * i + 1] = cr[i];
			}
		}
		return;
	}
	// 9 to 16 bits in 16-bit words (little endian, as on every device here): the top 8 bits
	const int shift = depth - 8;
	for(int row = 0; row < h; row++)
	{
		const uint16_t *in = reinterpret_cast<const uint16_t *>(f->data[0] + row * f->linesize[0]);
		uint8_t *out = y + row * y_stride;
		for(int i = 0; i < w; i++)
			out[i] = static_cast<uint8_t>(in[i] >> shift);
	}
	for(int row = 0; row < ch; row++)
	{
		const uint16_t *cb = reinterpret_cast<const uint16_t *>(f->data[1] + row * f->linesize[1]);
		const uint16_t *cr = reinterpret_cast<const uint16_t *>(f->data[2] + row * f->linesize[2]);
		uint8_t *out = uv + row * uv_stride;
		for(int i = 0; i < cw; i++)
		{
			out[2 * i] = static_cast<uint8_t>(cb[i] >> shift);
			out[2 * i + 1] = static_cast<uint8_t>(cr[i] >> shift);
		}
	}
}

void ct_softdec_free(ct_softdec *d)
{
	if(!d)
		return;
	if(d->context)
		avcodec_free_context(&d->context);
	if(d->packet)
		av_packet_free(&d->packet);
	if(d->frame)
		av_frame_free(&d->frame);
	if(d->next)
		av_frame_free(&d->next);
	delete d;
}

} // extern "C"

#else // no FFmpeg in this build: the device's own decoder only

struct ct_softdec
{
};

extern "C" {

int ct_softdec_available(void) { return 0; }
ct_softdec *ct_softdec_new(int) { return nullptr; }
int ct_softdec_decode(ct_softdec *, const uint8_t *, size_t, int *, int *, int *) { return -1; }
void ct_softdec_nv12(ct_softdec *, uint8_t *, size_t, uint8_t *, size_t) {}
void ct_softdec_free(ct_softdec *) {}

} // extern "C"

#endif
