// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The game picture through the graphics chip (VideoRenderer.swift), for the Quality presets "High
// quality" and "HQ + spatial" and for Smoother motion's "Blend pictures", as the Android app has
// them (GlVideo.kt). Every pass draws one triangle over what it draws into; [[position]] counts in
// that target's pixels from its top left, as the pictures' rows do (row 0 is the picture's top).
//
// "HQ + spatial" is AMD FidelityFX Super Resolution 1 (EASU, edge-adaptive upscaling, then RCAS,
// sharpening), as the page has it in web/js/upscale.js, a port of FidelityFX FSR 1.0.2 (ffx_fsr1.h):
//
//   Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.
//   Permission is hereby granted, free of charge, to any person obtaining a copy of this software
//   and associated documentation files (the "Software"), to deal in the Software without
//   restriction, including without limitation the rights to use, copy, modify, merge, publish,
//   distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the
//   Software is furnished to do so, subject to the following conditions: The above copyright
//   notice and this permission notice shall be included in all copies or substantial portions of
//   the Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
//   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A
//   PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
//   LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
//   OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
//   DEALINGS IN THE SOFTWARE.

#include <metal_stdlib>
using namespace metal;

struct CtVideoVertex {
    float4 position [[position]];
};

// One triangle that covers whatever is drawn into: (-1, -1), (3, -1), (-1, 3)
vertex CtVideoVertex ct_video_vertex(uint vid [[vertex_id]]) {
    CtVideoVertex out;
    float2 p = float2(float((vid << 1) & 2u), float(vid & 2u)) * 2.0 - 1.0;
    out.position = float4(p, 0.0, 1.0);
    return out;
}

constexpr sampler ctLinear(coord::normalized, address::clamp_to_edge, filter::linear);

// ---------------------------------------------------------------- the decoder's picture

// YCbCr to RGB: the rows of the matrix (times Y, Cb, Cr, 1) the picture's colours ask for, with
// Settings › Picture's colour matrix already in them; the size of the picture drawn into; then
// `curve`: x the colours' exponent, used where y is 1 (pow(max(rgb, 0), x), as the desktop does)
struct CtVideoYuv {
    float4 r;
    float4 g;
    float4 b;
    float4 size;
    float4 curve;
};

fragment float4 ct_video_copy(CtVideoVertex in [[stage_in]],
                              texture2d<float> luma [[texture(0)]],
                              texture2d<float> chroma [[texture(1)]],
                              constant CtVideoYuv &m [[buffer(0)]]) {
    float2 uv = in.position.xy / m.size.xy;
    float4 v = float4(luma.sample(ctLinear, uv).r, chroma.sample(ctLinear, uv).rg, 1.0);
    float3 rgb = float3(dot(m.r, v), dot(m.g, v), dot(m.b, v));
    if (m.curve.y > 0.5) {
        rgb = pow(max(rgb, 0.0), float3(m.curve.x));
    }
    return float4(saturate(rgb), 1.0);
}

// ---------------------------------------------------------------- Blend pictures

// The three newest pictures mixed (Blend with): `weights` x the newest, y the one before it, z the
// one before that (0: not read, it may not be there yet). The weights add up to 1.
struct CtVideoBlend {
    float4 weights;
};

fragment float4 ct_video_blend(CtVideoVertex in [[stage_in]],
                               texture2d<float> newest [[texture(0)]],
                               texture2d<float> previous [[texture(1)]],
                               texture2d<float> before [[texture(2)]],
                               constant CtVideoBlend &b [[buffer(0)]]) {
    uint2 p = uint2(in.position.xy);
    float3 c = newest.read(p).rgb * b.weights.x + previous.read(p).rgb * b.weights.y;
    if (b.weights.z > 0.0) {
        c += before.read(p).rgb * b.weights.z;
    }
    return float4(c, 1.0);
}

// ---------------------------------------------------------------- onto the screen

// Where the whole picture is on the target: xy its top left corner, zw its size (the target's pixels)
struct CtVideoBox {
    float4 box;
};

// As the screen's own scaling would (Default, for Blend pictures alone)
fragment float4 ct_video_bilinear(CtVideoVertex in [[stage_in]],
                                  texture2d<float> src [[texture(0)]],
                                  constant CtVideoBox &b [[buffer(0)]]) {
    return float4(src.sample(ctLinear, (in.position.xy - b.box.xy) / b.box.zw).rgb, 1.0);
}

// High quality: Catmull-Rom over the four texels around each way, the middle two of each row and
// column in one bilinear fetch (their weights are both positive), so nine fetches
fragment float4 ct_video_bicubic(CtVideoVertex in [[stage_in]],
                                 texture2d<float> src [[texture(0)]],
                                 constant CtVideoBox &b [[buffer(0)]]) {
    float2 size = float2(float(src.get_width()), float(src.get_height()));
    float2 p = (in.position.xy - b.box.xy) / b.box.zw * size;
    // The texel centre at or before the point, and how far past it the point is
    float2 c1 = floor(p - 0.5) + 0.5;
    float2 t = p - c1;
    float2 t2 = t * t;
    float2 t3 = t2 * t;
    float2 w0 = -0.5 * t3 + t2 - 0.5 * t;
    float2 w1 = 1.5 * t3 - 2.5 * t2 + 1.0;
    float2 w2 = -1.5 * t3 + 2.0 * t2 + 0.5 * t;
    float2 w3 = 0.5 * t3 - 0.5 * t2;
    float2 w12 = w1 + w2;
    float2 a = (c1 - 1.0) / size;
    float2 m = (c1 + w2 / w12) / size;
    float2 c = (c1 + 2.0) / size;
    float3 r0 = src.sample(ctLinear, float2(a.x, a.y)).rgb * w0.x + src.sample(ctLinear, float2(m.x, a.y)).rgb * w12.x
        + src.sample(ctLinear, float2(c.x, a.y)).rgb * w3.x;
    float3 r1 = src.sample(ctLinear, float2(a.x, m.y)).rgb * w0.x + src.sample(ctLinear, float2(m.x, m.y)).rgb * w12.x
        + src.sample(ctLinear, float2(c.x, m.y)).rgb * w3.x;
    float3 r2 = src.sample(ctLinear, float2(a.x, c.y)).rgb * w0.x + src.sample(ctLinear, float2(m.x, c.y)).rgb * w12.x
        + src.sample(ctLinear, float2(c.x, c.y)).rgb * w3.x;
    return float4(saturate(r0 * w0.y + r1 * w12.y + r2 * w3.y), 1.0);
}

// ---------------------------------------------------------------- FSR 1, as web/js/upscale.js has it

static float APrxLoRcpF1(float a) { return as_type<float>(0x7ef07ebbu - as_type<uint>(a)); }
static float APrxLoRsqF1(float a) { return as_type<float>(0x5f347d74u - (as_type<uint>(a) >> 1u)); }
static float APrxMedRcpF1(float a) {
    float b = as_type<float>(0x7ef19fffu - as_type<uint>(a));
    return b * (-b * a + 2.0);
}
static float AMin3F1(float x, float y, float z) { return min(x, min(y, z)); }
static float AMax3F1(float x, float y, float z) { return max(x, max(y, z)); }
static float3 AMin3F3(float3 x, float3 y, float3 z) { return min(x, min(y, z)); }
static float3 AMax3F3(float3 x, float3 y, float3 z) { return max(x, max(y, z)); }
// Luma times 2, as FSR's analysis takes it
static float FsrL(float3 c) { return c.b * 0.5 + (c.r * 0.5 + c.g); }

// A whole texel, at the picture's edge for those beyond it
static float3 FsrAt(texture2d<float> src, int2 p, int2 last) {
    return src.read(uint2(clamp(p, int2(0), last))).rgb;
}

static void FsrEasuTap(thread float3 &aC, thread float &aW, float2 off, float2 dir, float2 len, float lob, float clp, float3 c) {
    float2 v;
    v.x = (off.x * (dir.x)) + (off.y * dir.y);
    v.y = (off.x * (-dir.y)) + (off.y * dir.x);
    v *= len;
    float d2 = min(v.x * v.x + v.y * v.y, clp);
    float wB = (2.0 / 5.0) * d2 + -1.0;
    float wA = lob * d2 + -1.0;
    wB *= wB;
    wA *= wA;
    wB = (25.0 / 16.0) * wB + (-(25.0 / 16.0 - 1.0));
    float w = wB * wA;
    aC += c * w;
    aW += w;
}

static void FsrEasuSet(thread float2 &dir, thread float &len, float w, float lA, float lB, float lC, float lD, float lE) {
    float dc = lD - lC;
    float cb = lC - lB;
    float lenX = APrxLoRcpF1(max(abs(dc), abs(cb)));
    float dirX = lD - lB;
    lenX = clamp(abs(dirX) * lenX, 0.0, 1.0);
    lenX *= lenX;
    float ec = lE - lC;
    float ca = lC - lA;
    float lenY = APrxLoRcpF1(max(abs(ec), abs(ca)));
    float dirY = lE - lA;
    lenY = clamp(abs(dirY) * lenY, 0.0, 1.0);
    lenY *= lenY;
    dir += float2(dirX, dirY) * w;
    len += (lenX + lenY) * w;
}

// EASU: the part of the enlarged picture that is on the screen. The whole picture would be
// `p.zw` large; this part starts `p.xy` from its corner (all in the screen's pixels)
struct CtVideoEasu {
    float4 p;
};

fragment float4 ct_video_easu(CtVideoVertex in [[stage_in]],
                              texture2d<float> src [[texture(0)]],
                              constant CtVideoEasu &e [[buffer(0)]]) {
    int2 size = int2(int(src.get_width()), int(src.get_height()));
    int2 last = size - 1;
    // The output pixel's centre in the picture's texels; f is the texel up and left of it
    float2 pp = (in.position.xy + e.p.xy) * float2(size) / e.p.zw - 0.5;
    float2 fp = floor(pp);
    pp -= fp;
    int2 f0 = int2(fp);
    //    b c
    //  e f g h
    //  i j k l
    //    n o
    float3 b = FsrAt(src, f0 + int2(0, -1), last);
    float3 c = FsrAt(src, f0 + int2(1, -1), last);
    float3 ee = FsrAt(src, f0 + int2(-1, 0), last);
    float3 f = FsrAt(src, f0, last);
    float3 g = FsrAt(src, f0 + int2(1, 0), last);
    float3 h = FsrAt(src, f0 + int2(2, 0), last);
    float3 i = FsrAt(src, f0 + int2(-1, 1), last);
    float3 j = FsrAt(src, f0 + int2(0, 1), last);
    float3 k = FsrAt(src, f0 + int2(1, 1), last);
    float3 l = FsrAt(src, f0 + int2(2, 1), last);
    float3 n = FsrAt(src, f0 + int2(0, 2), last);
    float3 o = FsrAt(src, f0 + int2(1, 2), last);
    float bL = FsrL(b), cL = FsrL(c), eL = FsrL(ee), fL = FsrL(f), gL = FsrL(g), hL = FsrL(h);
    float iL = FsrL(i), jL = FsrL(j), kL = FsrL(k), lL = FsrL(l), nL = FsrL(n), oL = FsrL(o);

    // Direction and length, for the bilinear weights of f, g, j, k
    float2 dir = float2(0.0);
    float len = 0.0;
    FsrEasuSet(dir, len, (1.0 - pp.x) * (1.0 - pp.y), bL, eL, fL, gL, jL);
    FsrEasuSet(dir, len, pp.x * (1.0 - pp.y), cL, fL, gL, hL, kL);
    FsrEasuSet(dir, len, (1.0 - pp.x) * pp.y, fL, iL, jL, kL, nL);
    FsrEasuSet(dir, len, pp.x * pp.y, gL, jL, kL, lL, oL);

    float2 dir2 = dir * dir;
    float dirR = dir2.x + dir2.y;
    bool zro = dirR < (1.0 / 32768.0);
    dirR = APrxLoRsqF1(dirR);
    dirR = zro ? 1.0 : dirR;
    dir.x = zro ? 1.0 : dir.x;
    dir *= float2(dirR);
    len = len * 0.5;
    len *= len;
    float stretch = (dir.x * dir.x + dir.y * dir.y) * APrxLoRcpF1(max(abs(dir.x), abs(dir.y)));
    float2 len2 = float2(1.0 + (stretch - 1.0) * len, 1.0 + -0.5 * len);
    float lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len;
    float clp = APrxLoRcpF1(lob);

    float3 aC = float3(0.0);
    float aW = 0.0;
    FsrEasuTap(aC, aW, float2( 0.0, -1.0) - pp, dir, len2, lob, clp, b);
    FsrEasuTap(aC, aW, float2( 1.0, -1.0) - pp, dir, len2, lob, clp, c);
    FsrEasuTap(aC, aW, float2(-1.0,  1.0) - pp, dir, len2, lob, clp, i);
    FsrEasuTap(aC, aW, float2( 0.0,  1.0) - pp, dir, len2, lob, clp, j);
    FsrEasuTap(aC, aW, float2( 0.0,  0.0) - pp, dir, len2, lob, clp, f);
    FsrEasuTap(aC, aW, float2(-1.0,  0.0) - pp, dir, len2, lob, clp, ee);
    FsrEasuTap(aC, aW, float2( 1.0,  1.0) - pp, dir, len2, lob, clp, k);
    FsrEasuTap(aC, aW, float2( 2.0,  1.0) - pp, dir, len2, lob, clp, l);
    FsrEasuTap(aC, aW, float2( 2.0,  0.0) - pp, dir, len2, lob, clp, h);
    FsrEasuTap(aC, aW, float2( 1.0,  0.0) - pp, dir, len2, lob, clp, g);
    FsrEasuTap(aC, aW, float2( 1.0,  2.0) - pp, dir, len2, lob, clp, o);
    FsrEasuTap(aC, aW, float2( 0.0,  2.0) - pp, dir, len2, lob, clp, n);

    // Normalise, and no ringing beyond the four nearest texels
    float3 min4 = min(AMin3F3(f, g, j), k);
    float3 max4 = max(AMax3F3(f, g, j), k);
    return float4(clamp(aC / aW, min4, max4), 1.0);
}

// RCAS: EASU's picture sharpened onto the screen, where it starts at `p.xy`; `p.z` the sharpness
struct CtVideoRcas {
    float4 p;
};

fragment float4 ct_video_rcas(CtVideoVertex in [[stage_in]],
                              texture2d<float> src [[texture(0)]],
                              constant CtVideoRcas &r [[buffer(0)]]) {
    int2 last = int2(int(src.get_width()), int(src.get_height())) - 1;
    int2 p = int2(in.position.xy) - int2(r.p.xy);
    //    b
    //  d e f
    //    h
    float3 b = FsrAt(src, p + int2(0, -1), last);
    float3 d = FsrAt(src, p + int2(-1, 0), last);
    float3 e = FsrAt(src, p, last);
    float3 f = FsrAt(src, p + int2(1, 0), last);
    float3 h = FsrAt(src, p + int2(0, 1), last);
    float bL = FsrL(b), dL = FsrL(d), eL = FsrL(e), fL = FsrL(f), hL = FsrL(h);
    // Less sharpening where it is noisy
    float nz = 0.25 * bL + 0.25 * dL + 0.25 * fL + 0.25 * hL - eL;
    nz = clamp(abs(nz) * APrxMedRcpF1(AMax3F1(AMax3F1(bL, dL, eL), fL, hL) - AMin3F1(AMin3F1(bL, dL, eL), fL, hL)), 0.0, 1.0);
    nz = -0.5 * nz + 1.0;
    // Min and max of the ring, and how far the lobe may go before it clips
    float3 mn4 = min(AMin3F3(b, d, f), h);
    float3 mx4 = max(AMax3F3(b, d, f), h);
    float2 peakC = float2(1.0, -4.0);
    // (kept off 0: all black or all white around would divide 0 by 0)
    float3 hitMin = min(mn4, e) / (4.0 * max(mx4, float3(1e-5)));
    float3 hitMax = (peakC.x - max(mx4, e)) / min(4.0 * mn4 + peakC.y, float3(-1e-5));
    float3 lobeRGB = max(-hitMin, hitMax);
    float lobe = max(-(0.25 - (1.0 / 16.0)), min(AMax3F1(lobeRGB.r, lobeRGB.g, lobeRGB.b), 0.0)) * r.p.z;
    lobe *= nz;
    float rcpL = APrxMedRcpF1(4.0 * lobe + 1.0);
    return float4(clamp((lobe * b + lobe * d + lobe * h + lobe * f + e) * rcpL, 0.0, 1.0), 1.0);
}
