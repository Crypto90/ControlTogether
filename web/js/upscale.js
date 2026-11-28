// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// "HQ + spatial" in the page's Quality menu: the picture made larger on this device's graphics
// chip with AMD FidelityFX Super Resolution 1 (EASU, edge-adaptive upscaling, then RCAS,
// sharpening), as the app does with the same choice (gui/res/shaders/FSR.glsl). Only when the
// picture is shown larger than it comes; off by default, each player's own choice.
//
// A port of FidelityFX FSR 1.0.2 (ffx_fsr1.h) to WebGL 2 on RGB, as AMD's reference works:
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

/** FSR 1 enlarges up to four times each way; beyond that the page's own scaling does the rest. */
export const MAX_FACTOR = 4;
/** Below this the picture is about as large as it comes: drawn as it is. */
export const MIN_FACTOR = 1.05;
/** The largest picture made, each way (a 4K screen): zoomed far in, most of it is off the screen anyway. */
const MAX_SIDE = 4096;
/** RCAS' sharpness in stops below the most (0 the most, 2 the least); the app's FSR.glsl has 0.2. */
const SHARPNESS = 0.2;

// One triangle that covers the whole target, without any vertex buffer
const VERTEX = `#version 300 es
void main() {
  vec2 p = vec2(float((gl_VertexID & 1) << 2), float((gl_VertexID & 2) << 1)) - 1.0;
  gl_Position = vec4(p, 0.0, 1.0);
}`;

// Both passes read whole texels (texelFetch): rows count from the picture's top, as uploaded
const COMMON = `#version 300 es
precision highp float;
precision highp int;
uniform highp sampler2D src;
out vec4 color;

float APrxLoRcpF1(float a) { return uintBitsToFloat(uint(0x7ef07ebb) - floatBitsToUint(a)); }
float APrxLoRsqF1(float a) { return uintBitsToFloat(uint(0x5f347d74) - (floatBitsToUint(a) >> uint(1))); }
float APrxMedRcpF1(float a) { float b = uintBitsToFloat(uint(0x7ef19fff) - floatBitsToUint(a)); return b * (-b * a + 2.0); }
float AMin3F1(float x, float y, float z) { return min(x, min(y, z)); }
float AMax3F1(float x, float y, float z) { return max(x, max(y, z)); }
vec3 AMin3F3(vec3 x, vec3 y, vec3 z) { return min(x, min(y, z)); }
vec3 AMax3F3(vec3 x, vec3 y, vec3 z) { return max(x, max(y, z)); }
// Luma times 2, as FSR's analysis takes it
float L(vec3 c) { return c.b * 0.5 + (c.r * 0.5 + c.g); }
`;

// EASU: the output picture at the size of the target (outSize), its rows from the picture's top
// like the source's (the framebuffer's row 0 is the picture's first row)
const EASU = COMMON + `
uniform vec2 outSize;
vec3 at(ivec2 p, ivec2 last) { return texelFetch(src, clamp(p, ivec2(0), last), 0).rgb; }

void FsrEasuTap(inout vec3 aC, inout float aW, vec2 off, vec2 dir, vec2 len, float lob, float clp, vec3 c) {
  vec2 v;
  v.x = (off.x * ( dir.x)) + (off.y * dir.y);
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

void FsrEasuSet(inout vec2 dir, inout float len, float w, float lA, float lB, float lC, float lD, float lE) {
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
  dir += vec2(dirX, dirY) * w;
  len += (lenX + lenY) * w;
}

void main() {
  ivec2 size = textureSize(src, 0);
  ivec2 last = size - 1;
  // The output pixel's centre in the picture's texels; F is the texel up and left of it
  vec2 pp = gl_FragCoord.xy * vec2(size) / outSize - vec2(0.5);
  vec2 fp = floor(pp);
  pp -= fp;
  ivec2 f0 = ivec2(fp);
  //    b c
  //  e f g h
  //  i j k l
  //    n o
  vec3 b = at(f0 + ivec2(0, -1), last), c = at(f0 + ivec2(1, -1), last);
  vec3 e = at(f0 + ivec2(-1, 0), last), f = at(f0, last), g = at(f0 + ivec2(1, 0), last), h = at(f0 + ivec2(2, 0), last);
  vec3 i = at(f0 + ivec2(-1, 1), last), j = at(f0 + ivec2(0, 1), last), k = at(f0 + ivec2(1, 1), last), l = at(f0 + ivec2(2, 1), last);
  vec3 n = at(f0 + ivec2(0, 2), last), oo = at(f0 + ivec2(1, 2), last);
  float bL = L(b), cL = L(c), eL = L(e), fL = L(f), gL = L(g), hL = L(h);
  float iL = L(i), jL = L(j), kL = L(k), lL = L(l), nL = L(n), oL = L(oo);

  // Direction and length, for the bilinear weights of f, g, j, k
  vec2 dir = vec2(0.0);
  float len = 0.0;
  FsrEasuSet(dir, len, (1.0 - pp.x) * (1.0 - pp.y), bL, eL, fL, gL, jL);
  FsrEasuSet(dir, len, pp.x * (1.0 - pp.y), cL, fL, gL, hL, kL);
  FsrEasuSet(dir, len, (1.0 - pp.x) * pp.y, fL, iL, jL, kL, nL);
  FsrEasuSet(dir, len, pp.x * pp.y, gL, jL, kL, lL, oL);

  vec2 dir2 = dir * dir;
  float dirR = dir2.x + dir2.y;
  bool zro = dirR < (1.0 / 32768.0);
  dirR = APrxLoRsqF1(dirR);
  dirR = zro ? 1.0 : dirR;
  dir.x = zro ? 1.0 : dir.x;
  dir *= vec2(dirR);
  len = len * 0.5;
  len *= len;
  float stretch = (dir.x * dir.x + dir.y * dir.y) * APrxLoRcpF1(max(abs(dir.x), abs(dir.y)));
  vec2 len2 = vec2(1.0 + (stretch - 1.0) * len, 1.0 + -0.5 * len);
  float lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len;
  float clp = APrxLoRcpF1(lob);

  vec3 aC = vec3(0.0);
  float aW = 0.0;
  FsrEasuTap(aC, aW, vec2( 0.0, -1.0) - pp, dir, len2, lob, clp, b);
  FsrEasuTap(aC, aW, vec2( 1.0, -1.0) - pp, dir, len2, lob, clp, c);
  FsrEasuTap(aC, aW, vec2(-1.0,  1.0) - pp, dir, len2, lob, clp, i);
  FsrEasuTap(aC, aW, vec2( 0.0,  1.0) - pp, dir, len2, lob, clp, j);
  FsrEasuTap(aC, aW, vec2( 0.0,  0.0) - pp, dir, len2, lob, clp, f);
  FsrEasuTap(aC, aW, vec2(-1.0,  0.0) - pp, dir, len2, lob, clp, e);
  FsrEasuTap(aC, aW, vec2( 1.0,  1.0) - pp, dir, len2, lob, clp, k);
  FsrEasuTap(aC, aW, vec2( 2.0,  1.0) - pp, dir, len2, lob, clp, l);
  FsrEasuTap(aC, aW, vec2( 2.0,  0.0) - pp, dir, len2, lob, clp, h);
  FsrEasuTap(aC, aW, vec2( 1.0,  0.0) - pp, dir, len2, lob, clp, g);
  FsrEasuTap(aC, aW, vec2( 1.0,  2.0) - pp, dir, len2, lob, clp, oo);
  FsrEasuTap(aC, aW, vec2( 0.0,  2.0) - pp, dir, len2, lob, clp, n);

  // Normalise, and no ringing beyond the four nearest texels
  vec3 min4 = min(AMin3F3(f, g, j), k);
  vec3 max4 = max(AMax3F3(f, g, j), k);
  color = vec4(clamp(aC / aW, min4, max4), 1.0);
}`;

// RCAS: sharpens EASU's picture onto the screen (whose rows count from the bottom)
const RCAS = COMMON + `
uniform float sharpness;
void main() {
  ivec2 size = textureSize(src, 0);
  ivec2 last = size - 1;
  ivec2 p = ivec2(int(gl_FragCoord.x), size.y - 1 - int(gl_FragCoord.y));
  //    b
  //  d e f
  //    h
  vec3 b = texelFetch(src, clamp(p + ivec2(0, -1), ivec2(0), last), 0).rgb;
  vec3 d = texelFetch(src, clamp(p + ivec2(-1, 0), ivec2(0), last), 0).rgb;
  vec3 e = texelFetch(src, p, 0).rgb;
  vec3 f = texelFetch(src, clamp(p + ivec2(1, 0), ivec2(0), last), 0).rgb;
  vec3 h = texelFetch(src, clamp(p + ivec2(0, 1), ivec2(0), last), 0).rgb;
  float bL = L(b), dL = L(d), eL = L(e), fL = L(f), hL = L(h);
  // Less sharpening where it is noisy
  float nz = 0.25 * bL + 0.25 * dL + 0.25 * fL + 0.25 * hL - eL;
  nz = clamp(abs(nz) * APrxMedRcpF1(AMax3F1(AMax3F1(bL, dL, eL), fL, hL) - AMin3F1(AMin3F1(bL, dL, eL), fL, hL)), 0.0, 1.0);
  nz = -0.5 * nz + 1.0;
  // Min and max of the ring, and how far the lobe may go before it clips
  vec3 mn4 = min(AMin3F3(b, d, f), h);
  vec3 mx4 = max(AMax3F3(b, d, f), h);
  vec2 peakC = vec2(1.0, -4.0);
  // (kept off 0: all black or all white around would divide 0 by 0, which GLSL leaves open)
  vec3 hitMin = min(mn4, e) / (4.0 * max(mx4, vec3(1e-5)));
  vec3 hitMax = (peakC.x - max(mx4, e)) / min(4.0 * mn4 + peakC.y, vec3(-1e-5));
  vec3 lobeRGB = max(-hitMin, hitMax);
  float lobe = max(-(0.25 - (1.0 / 16.0)), min(AMax3F1(lobeRGB.r, lobeRGB.g, lobeRGB.b), 0.0)) * sharpness;
  lobe *= nz;
  float rcpL = APrxMedRcpF1(4.0 * lobe + 1.0);
  color = vec4(clamp((lobe * b + lobe * d + lobe * h + lobe * f + e) * rcpL, 0.0, 1.0), 1.0);
}`;

/**
 * How large the picture is made: `scale` device pixels for each of its own pixels, as it is
 * shown, within FSR's four times and the largest side. Null when it is shown about as large as it
 * comes (or smaller): then it is drawn as it is.
 * @returns {{width: number, height: number}|null}
 */
export function upscaleSize(width, height, scale, maxSide = MAX_SIDE) {
  if (!(width > 0 && height > 0 && scale > 0)) return null;
  const factor = Math.min(scale, MAX_FACTOR, maxSide / width, maxSide / height);
  if (factor < MIN_FACTOR) return null;
  return { width: Math.round(width * factor), height: Math.round(height * factor) };
}

/** EASU and RCAS on a canvas of their own, with WebGL 2. */
export class Upscaler {
  /** Whether this browser has WebGL 2 (and so can try). */
  static supported() {
    try {
      return typeof WebGL2RenderingContext === 'function' && !!document.createElement('canvas').getContext('webgl2');
    } catch (e) {
      return false;
    }
  }

  /** @param {HTMLCanvasElement} canvas only for this: a canvas has one kind of context for good */
  constructor(canvas) {
    this.canvas = canvas;
    this.gl = null;
    this.failed = false;
    canvas.addEventListener('webglcontextlost', (e) => {
      e.preventDefault();
      this.gl = null;
    });
    canvas.addEventListener('webglcontextrestored', () => {
      this.failed = false;
    });
  }

  /** The largest side a texture may have here (MAX_SIDE until the context is there). */
  get maxSide() {
    return this.gl ? Math.min(MAX_SIDE, this.gl.getParameter(this.gl.MAX_TEXTURE_SIZE)) : MAX_SIDE;
  }

  init() {
    const gl = this.canvas.getContext('webgl2', {
      alpha: false, antialias: false, depth: false, stencil: false, premultipliedAlpha: false, preserveDrawingBuffer: false,
    });
    if (!gl) throw new Error('no WebGL 2');
    const compile = (type, text) => {
      const s = gl.createShader(type);
      gl.shaderSource(s, text);
      gl.compileShader(s);
      if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s) || 'shader');
      return s;
    };
    const vertex = compile(gl.VERTEX_SHADER, VERTEX);
    const program = (fragment) => {
      const p = gl.createProgram();
      gl.attachShader(p, vertex);
      gl.attachShader(p, compile(gl.FRAGMENT_SHADER, fragment));
      gl.linkProgram(p);
      if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(p) || 'program');
      return p;
    };
    const texture = () => {
      const t = gl.createTexture();
      gl.bindTexture(gl.TEXTURE_2D, t);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      return t;
    };
    this.easu = program(EASU);
    this.rcas = program(RCAS);
    this.easuOut = gl.getUniformLocation(this.easu, 'outSize');
    this.rcasSharpness = gl.getUniformLocation(this.rcas, 'sharpness');
    this.source = texture();
    this.middle = texture();
    this.middleSize = [0, 0];
    this.fbo = gl.createFramebuffer();
    this.vao = gl.createVertexArray();
    this.gl = gl;
  }

  /**
   * Draws the frame at width x height on this canvas. False when it cannot (no WebGL 2, the
   * context lost, the frame not taken): the caller draws it the plain way.
   * @param {VideoFrame|CanvasImageSource} frame
   */
  draw(frame, width, height) {
    if (this.failed) return false;
    try {
      if (!this.gl) {
        // Lost, and not given back yet
        const lost = this.canvas.getContext('webgl2');
        if (lost && lost.isContextLost()) return false;
        this.init();
      }
      const gl = this.gl;
      if (this.canvas.width !== width || this.canvas.height !== height) {
        this.canvas.width = width;
        this.canvas.height = height;
      }
      gl.bindVertexArray(this.vao);
      gl.activeTexture(gl.TEXTURE0);
      // The picture as it comes, rows from its top
      gl.bindTexture(gl.TEXTURE_2D, this.source);
      gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, frame);
      // EASU into a picture of the target's size
      gl.bindTexture(gl.TEXTURE_2D, this.middle);
      if (this.middleSize[0] !== width || this.middleSize[1] !== height) {
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, width, height, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
        this.middleSize = [width, height];
      }
      gl.bindFramebuffer(gl.FRAMEBUFFER, this.fbo);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, this.middle, 0);
      gl.viewport(0, 0, width, height);
      gl.useProgram(this.easu);
      gl.bindTexture(gl.TEXTURE_2D, this.source);
      gl.uniform2f(this.easuOut, width, height);
      gl.drawArrays(gl.TRIANGLES, 0, 3);
      // RCAS onto the canvas
      gl.bindFramebuffer(gl.FRAMEBUFFER, null);
      gl.viewport(0, 0, width, height);
      gl.useProgram(this.rcas);
      gl.bindTexture(gl.TEXTURE_2D, this.middle);
      gl.uniform1f(this.rcasSharpness, Math.pow(2, -SHARPNESS));
      gl.drawArrays(gl.TRIANGLES, 0, 3);
      return true;
    } catch (e) {
      console.warn('HQ + spatial:', e);
      this.failed = true;
      return false;
    }
  }
}
