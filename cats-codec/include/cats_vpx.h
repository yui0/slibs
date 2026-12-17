/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * VP8/VP9 key/inter-frame encoders (RFC 6386 / VP9 v0.7), YUV420,
 * including VP9 Profiles 0–3, planar YUV420/422/444/440 and full-range planar GBR.
 * standalone C99/C++11. VP9 normative probabilities cross-checked
 * against installed libvpx numeric tables. No libvpx code included.
 * Numeric probability tables: RFC 6386 sections 13.4/13.5, cross-checked
 * with the installed libvpx read-only numeric tables at development time.
 * No libvpx code, linkage or invocation is required by this encoder.
 *
 * Basic usage:
 *	#include "cats_vpx.h"   // include only, link with -lm
 *	// main entry points; see the comment above each function for its arguments:
 *	//   cats_vpx_encode_vp8_frame()
 *	//   cats_vpx_encode_vp8_ivf_ip()
 *	//   cats_vpx_encode_vp8_ivf()
 *	//   cats_vpx_encode_webp()
 *	//   cats_vpx_encode_vp8_webm()
 *	//   cats_vpx_encode_vp9_format_frame()
 */
#ifndef CATS_VPX_H
#define CATS_VPX_H
#include <stdint.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  unsigned width, height, quant_index;
} cats_vpx_config;
/* v1503: VP9 uncompressed-header quantization parameters. Signed deltas
 * are magnitude (4 bits) plus sign, and apply to Y DC / UV DC / UV AC. */
typedef struct {
  int y_dc, uv_dc, uv_ac;
} cats_vpx_vp9_deltas_v1503;
typedef struct {
  unsigned q;
  cats_vpx_vp9_deltas_v1503 delta;
} cats_vpx_vp9_quant_v1503;
static inline int cats_vpx__vp9_delta_valid(const cats_vpx_vp9_deltas_v1503 *d)
{
  return !d || (d->y_dc >= -15 && d->y_dc <= 15 && d->uv_dc >= -15 && d->uv_dc <= 15&&d->uv_ac>=-15 && d->uv_ac <= 15);
}
static inline unsigned cats_vpx__vp9_qclip(unsigned q, int delta)
{
  int v = (int)q + delta;
  return (unsigned)(v < 0 ? 0 : v > 255 ? 255 : v);
}
static inline int cats_vpx__vp9_lossless(unsigned q, const cats_vpx_vp9_deltas_v1503 *d)
{
  return !q && (!d || (!d->y_dc && !d->uv_dc && !d->uv_ac));
}

/* v1443: opt in to quarter-luma-sample motion search. Old ranges unchanged. */
#define CATS_VPX_SEARCH_QPEL 32u
/* v1444 VP9-only eighth-pel search modes (one flag + radius 1..16). */
#define CATS_VPX_SEARCH_EPEL 64u /* bilinear */
#define CATS_VPX_SEARCH_EPEL_REGULAR 128u
#define CATS_VPX_SEARCH_EPEL_SMOOTH 256u
#define CATS_VPX_SEARCH_EPEL_SHARP 512u
#define CATS_VPX_SEARCH_EPEL_SWITCHABLE 1024u
static inline unsigned cats_vpx__epel_mode(unsigned range)
{
  unsigned flag = range & ~31u;
  return flag == 64 || flag == 128 || flag == 256 || flag == 512 || flag == 1024 ? flag : 0;
}
static inline int cats_vpx__valid_range(unsigned range, int vp9)
{
  if (vp9 && cats_vpx__epel_mode(range))return (range & 31u) >= 1 && (range & 31u) <= 16;
  if (range & CATS_VPX_SEARCH_QPEL)return range >= 33 && range <= 48;
  return range <= 16 && (!vp9 || !(range & 1));
}
static inline int cats_vpx__floor8(int v)
{
  return v >= 0 ? v / 8 : -((-v + 7) / 8);
}

/* Format: tight planar Y, U, V (rounded-up chroma dimensions), or G, B, R
 * for CATS_VPX_GBR (VP9 RGB color space, full range). */
typedef enum { CATS_VPX_420 = 0, CATS_VPX_422 = 1, CATS_VPX_444 = 2, CATS_VPX_440 = 3, CATS_VPX_GBR = 4 } cats_vpx_chroma;
static inline unsigned cats_vpx__sx(unsigned chroma)
{
  return chroma == CATS_VPX_420 || chroma == CATS_VPX_422;
}
static inline unsigned cats_vpx__sy(unsigned chroma)
{
  return chroma == CATS_VPX_420 || chroma == CATS_VPX_440;
}
static inline unsigned cats_vpx__plane_size(unsigned n, unsigned shift)
{
  return (n + ((1u << shift)-1))>>shift;
}
static inline size_t cats_vpx_vp9_frame_samples(unsigned w, unsigned h, unsigned chroma)
{
  if (!w || !h || w > 4096 || h > 4096 || chroma > CATS_VPX_GBR)return 0;
  return (size_t)w * h + 2 * (size_t)cats_vpx__plane_size(w, cats_vpx__sx(chroma)) * cats_vpx__plane_size(h, cats_vpx__sy(chroma));
}
typedef struct {
  size_t frames, bytes, nonzero_coefficients, key_frames, inter_frames, skipped_macroblocks;
} cats_vpx_stats;
static const uint8_t cats_vpx__update[1056] = {
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  176, 246, 255, 255, 255, 255, 255, 255, 255, 255, 255, 223, 241, 252, 255, 255, 255, 255, 255, 255, 255, 255, 249, 253, 253, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 244, 252, 255, 255, 255, 255, 255, 255, 255, 255, 234, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255, 253, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 246, 254, 255, 255, 255, 255, 255, 255, 255, 255, 239, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255, 254, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 248, 254, 255, 255, 255, 255, 255, 255, 255, 255, 251, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255, 251, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255, 254, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 254, 253, 255, 254, 255, 255, 255, 255, 255, 255, 250, 255, 254, 255, 254, 255, 255, 255, 255, 255, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  217, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 225, 252, 241, 253, 255, 255, 254, 255, 255, 255, 255, 234, 250, 241, 250, 253, 255, 253, 254, 255, 255, 255,
  255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 223, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255, 238, 253, 254, 254, 255, 255, 255, 255, 255, 255, 255,
  255, 248, 254, 255, 255, 255, 255, 255, 255, 255, 255, 249, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 253, 255, 255, 255, 255, 255, 255, 255, 255, 255, 247, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255, 252, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255, 253, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 254, 253, 255, 255, 255, 255, 255, 255, 255, 255, 250, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  186, 251, 250, 255, 255, 255, 255, 255, 255, 255, 255, 234, 251, 244, 254, 255, 255, 255, 255, 255, 255, 255, 251, 251, 243, 253, 254, 255, 254, 255, 255, 255, 255,
  255, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255, 236, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255, 251, 253, 253, 254, 254, 255, 255, 255, 255, 255, 255,
  255, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255, 254, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  248, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 250, 254, 252, 254, 255, 255, 255, 255, 255, 255, 255, 248, 254, 249, 253, 255, 255, 255, 255, 255, 255, 255,
  255, 253, 253, 255, 255, 255, 255, 255, 255, 255, 255, 246, 253, 253, 255, 255, 255, 255, 255, 255, 255, 255, 252, 254, 251, 254, 254, 255, 255, 255, 255, 255, 255,
  255, 254, 252, 255, 255, 255, 255, 255, 255, 255, 255, 248, 254, 253, 255, 255, 255, 255, 255, 255, 255, 255, 253, 255, 254, 254, 255, 255, 255, 255, 255, 255, 255,
  255, 251, 254, 255, 255, 255, 255, 255, 255, 255, 255, 245, 251, 254, 255, 255, 255, 255, 255, 255, 255, 255, 253, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 251, 253, 255, 255, 255, 255, 255, 255, 255, 255, 252, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 252, 255, 255, 255, 255, 255, 255, 255, 255, 255, 249, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 253, 255, 255, 255, 255, 255, 255, 255, 255, 250, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
};
static const uint8_t cats_vpx__default[1056] = {
  128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
  253, 136, 254, 255, 228, 219, 128, 128, 128, 128, 128, 189, 129, 242, 255, 227, 213, 255, 219, 128, 128, 128, 106, 126, 227, 252, 214, 209, 255, 255, 128, 128, 128,
  1, 98, 248, 255, 236, 226, 255, 255, 128, 128, 128, 181, 133, 238, 254, 221, 234, 255, 154, 128, 128, 128, 78, 134, 202, 247, 198, 180, 255, 219, 128, 128, 128,
  1, 185, 249, 255, 243, 255, 128, 128, 128, 128, 128, 184, 150, 247, 255, 236, 224, 128, 128, 128, 128, 128, 77, 110, 216, 255, 236, 230, 128, 128, 128, 128, 128,
  1, 101, 251, 255, 241, 255, 128, 128, 128, 128, 128, 170, 139, 241, 252, 236, 209, 255, 255, 128, 128, 128, 37, 116, 196, 243, 228, 255, 255, 255, 128, 128, 128,
  1, 204, 254, 255, 245, 255, 128, 128, 128, 128, 128, 207, 160, 250, 255, 238, 128, 128, 128, 128, 128, 128, 102, 103, 231, 255, 211, 171, 128, 128, 128, 128, 128,
  1, 152, 252, 255, 240, 255, 128, 128, 128, 128, 128, 177, 135, 243, 255, 234, 225, 128, 128, 128, 128, 128, 80, 129, 211, 255, 194, 224, 128, 128, 128, 128, 128,
  1, 1, 255, 128, 128, 128, 128, 128, 128, 128, 128, 246, 1, 255, 128, 128, 128, 128, 128, 128, 128, 128, 255, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
  198, 35, 237, 223, 193, 187, 162, 160, 145, 155, 62, 131, 45, 198, 221, 172, 176, 220, 157, 252, 221, 1, 68, 47, 146, 208, 149, 167, 221, 162, 255, 223, 128,
  1, 149, 241, 255, 221, 224, 255, 255, 128, 128, 128, 184, 141, 234, 253, 222, 220, 255, 199, 128, 128, 128, 81, 99, 181, 242, 176, 190, 249, 202, 255, 255, 128,
  1, 129, 232, 253, 214, 197, 242, 196, 255, 255, 128, 99, 121, 210, 250, 201, 198, 255, 202, 128, 128, 128, 23, 91, 163, 242, 170, 187, 247, 210, 255, 255, 128,
  1, 200, 246, 255, 234, 255, 128, 128, 128, 128, 128, 109, 178, 241, 255, 231, 245, 255, 255, 128, 128, 128, 44, 130, 201, 253, 205, 192, 255, 255, 128, 128, 128,
  1, 132, 239, 251, 219, 209, 255, 165, 128, 128, 128, 94, 136, 225, 251, 218, 190, 255, 255, 128, 128, 128, 22, 100, 174, 245, 186, 161, 255, 199, 128, 128, 128,
  1, 182, 249, 255, 232, 235, 128, 128, 128, 128, 128, 124, 143, 241, 255, 227, 234, 128, 128, 128, 128, 128, 35, 77, 181, 251, 193, 211, 255, 205, 128, 128, 128,
  1, 157, 247, 255, 236, 231, 255, 255, 128, 128, 128, 121, 141, 235, 255, 225, 227, 255, 255, 128, 128, 128, 45, 99, 188, 251, 195, 217, 255, 224, 128, 128, 128,
  1, 1, 251, 255, 213, 255, 128, 128, 128, 128, 128, 203, 1, 248, 255, 255, 128, 128, 128, 128, 128, 128, 137, 1, 177, 255, 224, 255, 128, 128, 128, 128, 128,
  253, 9, 248, 251, 207, 208, 255, 192, 128, 128, 128, 175, 13, 224, 243, 193, 185, 249, 198, 255, 255, 128, 73, 17, 171, 221, 161, 179, 236, 167, 255, 234, 128,
  1, 95, 247, 253, 212, 183, 255, 255, 128, 128, 128, 239, 90, 244, 250, 211, 209, 255, 255, 128, 128, 128, 155, 77, 195, 248, 188, 195, 255, 255, 128, 128, 128,
  1, 24, 239, 251, 218, 219, 255, 205, 128, 128, 128, 201, 51, 219, 255, 196, 186, 128, 128, 128, 128, 128, 69, 46, 190, 239, 201, 218, 255, 228, 128, 128, 128,
  1, 191, 251, 255, 255, 128, 128, 128, 128, 128, 128, 223, 165, 249, 255, 213, 255, 128, 128, 128, 128, 128, 141, 124, 248, 255, 255, 128, 128, 128, 128, 128, 128,
  1, 16, 248, 255, 255, 128, 128, 128, 128, 128, 128, 190, 36, 230, 255, 236, 255, 128, 128, 128, 128, 128, 149, 1, 255, 128, 128, 128, 128, 128, 128, 128, 128,
  1, 226, 255, 128, 128, 128, 128, 128, 128, 128, 128, 247, 192, 255, 128, 128, 128, 128, 128, 128, 128, 128, 240, 128, 255, 128, 128, 128, 128, 128, 128, 128, 128,
  1, 134, 252, 255, 255, 128, 128, 128, 128, 128, 128, 213, 62, 250, 255, 255, 128, 128, 128, 128, 128, 128, 55, 93, 255, 128, 128, 128, 128, 128, 128, 128, 128,
  128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
  202, 24, 213, 235, 186, 191, 220, 160, 240, 175, 255, 126, 38, 182, 232, 169, 184, 228, 174, 255, 187, 128, 61, 46, 138, 219, 151, 178, 240, 170, 255, 216, 128,
  1, 112, 230, 250, 199, 191, 247, 159, 255, 255, 128, 166, 109, 228, 252, 211, 215, 255, 174, 128, 128, 128, 39, 77, 162, 232, 172, 180, 245, 178, 255, 255, 128,
  1, 52, 220, 246, 198, 199, 249, 220, 255, 255, 128, 124, 74, 191, 243, 183, 193, 250, 221, 255, 255, 128, 24, 71, 130, 219, 154, 170, 243, 182, 255, 255, 128,
  1, 182, 225, 249, 219, 240, 255, 224, 128, 128, 128, 149, 150, 226, 252, 216, 205, 255, 171, 128, 128, 128, 28, 108, 170, 242, 183, 194, 254, 223, 255, 255, 128,
  1, 81, 230, 252, 204, 203, 255, 192, 128, 128, 128, 123, 102, 209, 247, 188, 196, 255, 233, 128, 128, 128, 20, 95, 153, 243, 164, 173, 255, 203, 128, 128, 128,
  1, 222, 248, 255, 216, 213, 128, 128, 128, 128, 128, 168, 175, 246, 252, 235, 205, 255, 255, 128, 128, 128, 47, 116, 215, 255, 211, 212, 255, 255, 128, 128, 128,
  1, 121, 236, 253, 212, 214, 255, 255, 128, 128, 128, 141, 84, 213, 252, 201, 202, 255, 219, 128, 128, 128, 42, 80, 160, 240, 162, 185, 255, 205, 128, 128, 128,
  1, 1, 255, 128, 128, 128, 128, 128, 128, 128, 128, 244, 1, 255, 128, 128, 128, 128, 128, 128, 128, 128, 238, 1, 255, 128, 128, 128, 128, 128, 128, 128, 128,
};
static const uint8_t cats_vpx__dc[128] = {4, 5, 6, 7, 8, 9, 10, 10, 11, 12, 13, 14, 15, 16, 17, 17, 18, 19, 20, 20, 21, 21, 22, 22, 23, 23, 24, 25, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 91, 93, 95, 96, 98, 100, 101, 102, 104, 106, 108, 110, 112, 114, 116, 118, 122, 124, 126, 128, 130, 132, 134, 136, 138, 140, 143, 145, 148, 151, 154, 157};
static const uint16_t cats_vpx__ac[128] = {4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 60, 62, 64, 66, 68, 70, 72, 74, 76, 78, 80, 82, 84, 86, 88, 90, 92, 94, 96, 98, 100, 102, 104, 106, 108, 110, 112, 114, 116, 119, 122, 125, 128, 131, 134, 137, 140, 143, 146, 149, 152, 155, 158, 161, 164, 167, 170, 173, 177, 181, 185, 189, 193, 197, 201, 205, 209, 213, 217, 221, 225, 229, 234, 239, 245, 249, 254, 259, 264, 269, 274, 279, 284};
static const uint8_t cats_vpx__zig[16] = {0, 1, 4, 8, 5, 2, 3, 6, 9, 12, 13, 10, 7, 11, 14, 15};
static const uint8_t cats_vpx__band[16] = {0, 1, 2, 3, 6, 4, 5, 6, 6, 6, 6, 6, 6, 6, 6, 7};
typedef struct {
  uint8_t *p;
  size_t n, cap;
  uint32_t low, range;
  unsigned count;
  int bad;
} cats_vpx__bool;
static inline void cats_vpx__byte(cats_vpx__bool *b, unsigned v)
{
  if (b->bad)return;
  if (b->n == b->cap) {
    size_t cap = b->cap ? b->cap * 2 : 256;
    if (cap < b->cap) {
      b->bad = 1;
      return;
    }
    uint8_t *p = (uint8_t*)realloc(b->p, cap);
    if (!p) {
      b->bad = 1;
      return;
    }
    b->p = p;
    b->cap = cap;
  }
  b->p[b->n++] = (uint8_t)v;
}
static inline void cats_vpx__carry(cats_vpx__bool *b)
{
  size_t i = b->n;
  while (i && b->p[i - 1] == 255)b->p[--i] = 0;
  if (i)b->p[i - 1]++;
  else b->bad = 1;
}
static inline void cats_vpx__bit(cats_vpx__bool *b, unsigned prob, unsigned v)
{
  if (b->bad)return;
  uint32_t split = 1 + ((b->range - 1) * prob >> 8);
  if (v) {
    b->low += split;
    b->range -= split;
  } else b->range = split;
  while (b->range < 128) {
    b->range *= 2;
    if (b->low & UINT32_C(0x80000000))cats_vpx__carry(b);
    b->low <<= 1;
    if (!--b->count) {
      cats_vpx__byte(b, b->low >> 24);
      b->low &= 0xffffff;
      b->count = 8;
    }
  }
}
static inline void cats_vpx__lit(cats_vpx__bool *b, unsigned n, unsigned v)
{
  while (n) {
    --n;
    cats_vpx__bit(b, 128, (v >> n) & 1);
  }
}
static inline void cats_vpx__finish(cats_vpx__bool *b)
{
  /* Encode zero padding instead of special carry flush. */for (unsigned i = 0; i < 32; i++)cats_vpx__bit(b, 128, 0);
}
static inline void cats_vpx__token(cats_vpx__bool *b, const uint8_t *p, unsigned token, int no_eob)
{
  static const unsigned code[12] = {2, 6, 28, 58, 59, 60, 61, 124, 125, 126, 127, 0};
  static const unsigned len[12] = {2, 3, 5, 6, 6, 6, 6, 7, 7, 7, 7, 1};
  static const uint8_t child[11][2] = {{0, 1}, {0, 2}, {0, 3}, {4, 6}, {0, 5}, {0, 0}, {7, 8}, {0, 0}, {9, 10}, {0, 0}, {0, 0}};
  unsigned n = len[token], node = 0;
  if (no_eob) {
    --n;
    node = 1;
  }
  while (n) {
    unsigned bit = (code[token] >> (--n)) & 1;
    cats_vpx__bit(b, p[node], bit);
    node = child[node][bit];
  }
}
static inline int cats_vpx__tokens(cats_vpx__bool *b, const int q[16], unsigned type, unsigned ctx)
{
  static const uint8_t extra[6][11] = {{159}, {165, 145}, {173, 148, 140}, {176, 155, 140, 135}, {180, 157, 141, 134, 130}, {254, 254, 243, 230, 196, 177, 153, 140, 133, 130, 129}};
  static const unsigned base[6] = {5, 7, 11, 19, 35, 67}, nb[6] = {1, 2, 3, 4, 5, 11};
  int first = type == 0 ? 1 : 0, last = 15;
  while (last >= first && !q[cats_vpx__zig[last]])--last;
  int prevzero = 0;
  for (int i = first; i <= 15; i++) {
    const uint8_t *p = cats_vpx__default + ((type * 8 + cats_vpx__band[i]) * 3 + ctx) * 11;
    if (i > last) {
      cats_vpx__token(b, p, 11, 0);
      break;
    }
    int v = q[cats_vpx__zig[i]];
    unsigned a = (unsigned)(v < 0 ? -v : v), t = a;
    if (a > 4) {
      unsigned c = 0;
      while (c < 5 && a >= base[c + 1])++c;
      t = 5 + c;
      cats_vpx__token(b, p, t, prevzero);
      unsigned v2 = a - base[c];
      for (unsigned j = 0; j < nb[c]; j++)cats_vpx__bit(b, extra[c][j], (v2 >> (nb[c] - 1 - j)) & 1);
    } else cats_vpx__token(b, p, t, prevzero);
    if (a)cats_vpx__bit(b, 128, v < 0);
    ctx = a > 1 ? 2 : a;
    prevzero = !a;
  }
  return last >= first;
}
/* Signed floor division independent of the compiler's negative right shift. */
static inline int cats_vpx__floor(int64_t x, unsigned n)
{
  int64_t d = INT64_C(1) << n;
  return (int)(x >= 0 ? x / d : -((-x + d - 1) / d));
}
static inline void cats_vpx__idct1(const int *a, int stride, int *r, int step)
{
  int p = a[0] + a[2 * stride], q = a[0] - a[2 * stride];
  int s = cats_vpx__floor((int64_t)a[stride] * 35468, 16) - a[3 * stride] - cats_vpx__floor((int64_t)a[3 * stride] * 20091, 16);
  int t = a[stride] + cats_vpx__floor((int64_t)a[stride] * 20091, 16) + cats_vpx__floor((int64_t)a[3 * stride] * 35468, 16);
  r[0] = p + t;
  r[step] = q + s;
  r[2 * step] = q - s;
  r[3 * step] = p - t;
}
static inline unsigned cats_vpx__clip(int a)
{
  return a < 0 ? 0u : a > 255 ? 255u : (unsigned)a;
}
static inline unsigned cats_vpx__pred(const uint8_t *r, unsigned stride, unsigned x, unsigned y, unsigned n, int block)
{
  unsigned sum = 0, den = 0;
  if (y || block) {
    for (unsigned i = 0; i < n; i++)sum += y ? r[(size_t)(y - 1) * stride + x + i] : 127;
    den += n;
  }
  if (x || block) {
    for (unsigned i = 0; i < n; i++)sum += x ? r[(size_t)(y + i) * stride + x - 1] : 129;
    den += n;
  }
  return den ? (sum + den / 2) / den : 128;
}
static inline void cats_vpx__block(cats_vpx__bool *b, const uint8_t *src, unsigned w, unsigned h, uint8_t *r, uint8_t *nz, unsigned stride, unsigned x, unsigned y, unsigned pred, unsigned qindex, unsigned type, const double *m, cats_vpx_stats *st)
{
  int residual[16], q[16], dq[16], tmp[16], out[16];
  unsigned dc = cats_vpx__dc[qindex], ac = cats_vpx__ac[qindex];
  if (type == 2 && dc > 132)dc = 132;
  for (unsigned j = 0; j < 4; j++)for (unsigned i = 0; i < 4; i++) {
      unsigned sx = x + i < w ? x + i : w - 1, sy = y + j < h ? y + j : h - 1;
      residual[j * 4 + i] = (int)src[(size_t)sy * w + sx] - (int)pred;
    }
  for (unsigned v = 0; v < 4; v++)for (unsigned u = 0; u < 4; u++) {
      double s = 0;
      for (unsigned j = 0; j < 4; j++)for (unsigned i = 0; i < 4; i++)s += m[v * 4 + j] * m[u * 4 + i] * residual[j * 4 + i];
      unsigned z = v * 4 + u, step = z ? ac : dc;
      q[z] = (int)lround(2 * s / step);
      dq[z] = q[z] * (int)step;
      st->nonzero_coefficients += (q[z] != 0);
    }
  unsigned bs = stride / 4, bx = x / 4, by = y / 4;
  unsigned ctx = (bx ? nz[(size_t)by * bs + bx - 1] : 0) + (by ? nz[(size_t)(by - 1) * bs + bx] : 0);
  nz[(size_t)by * bs + bx] = (uint8_t)cats_vpx__tokens(b, q, type, ctx);
  for (unsigned i = 0; i < 4; i++)cats_vpx__idct1(dq + i, 4, tmp + i, 4);
  for (unsigned i = 0; i < 4; i++)cats_vpx__idct1(tmp + i * 4, 1, out + i * 4, 1);
  for (unsigned j = 0; j < 4; j++)for (unsigned i = 0; i < 4; i++)r[(size_t)(y + j) * stride + x + i] = (uint8_t)cats_vpx__clip((int)pred + cats_vpx__floor(out[j * 4 + i] + 4, 3));
}
static inline void cats_vpx__le(uint8_t *p, uint64_t v, unsigned n)
{
  for (unsigned i = 0; i < n; i++)p[i] = (uint8_t)(v >> (8 * i));
}
static inline size_t cats_vpx_frame_samples(unsigned w, unsigned h)
{
  if (!w || !h || w > 4096 || h > 4096)return 0;
  return (size_t)w * h + 2 * (size_t)((w + 1) / 2) * ((h + 1) / 2);
}
/* Returns 0 success, -1 invalid input, -2 memory/syntax bound failure. */
static inline int cats_vpx__encode_frame_segment_v1787(const uint8_t *yuv, size_t samples, const cats_vpx_config *c, const uint8_t *prev, const uint8_t *ref, uint8_t **recon, uint8_t **out, size_t *bytes, cats_vpx_stats *stats, const uint8_t *map, size_t map_count, const unsigned *qs)
{
  if (!yuv || !c || !out || !bytes || c->quant_index > 127 || !cats_vpx_frame_samples(c->width, c->height) || samples != cats_vpx_frame_samples(c->width, c->height))return -1;
  unsigned w = c->width, h = c->height, q = c->quant_index, mw = (w + 15) / 16, mh = (h + 15) / 16, sw = mw * 16, sh = mh * 16, cw = (w + 1) / 2, ch = (h + 1) / 2;
  unsigned segprob[3] = {128, 128, 128};
  if (map) {
    if (prev || !qs || map_count != (size_t)mw * mh)return -1;
    unsigned freq[4] = {0, 0, 0, 0};
    for (unsigned i = 0; i < 4; i++)if (qs[i] > 127)return -1;
    for (size_t i = 0; i < map_count; i++) {
      if (map[i] > 3)return -1;
      freq[map[i]]++;
    }
    unsigned zeros[3] = {freq[0] + freq[1], freq[0], freq[2]}, totals[3] = {(unsigned)map_count, freq[0] + freq[1], freq[2] + freq[3]};
    for (unsigned i = 0; i < 3; i++)if (totals[i]) {
        unsigned v = (zeros[i] * 256u+totals[i] / 2u) / totals[i];
        segprob[i] = v < 1u ? 1u : v > 255u ? 255u : v;
      }
  } else if (map_count || qs)return -1;
  size_t ps = (size_t)sw * sh, cs = ps / 4, total = ps + 2 * cs;
  uint8_t *r = (uint8_t*)calloc(total, 1),*nz = (uint8_t*)calloc(total / 16, 1),*data = NULL;
  cats_vpx__bool hdr = {NULL, 0, 0, 0, 255, 24, 0}, tok = {NULL, 0, 0, 0, 255, 24, 0};
  cats_vpx_stats st = {1, 0, 0, prev ? 0u : 1u, prev ? 1u : 0u, 0};
  uint8_t *skip = (uint8_t*)calloc((size_t)mw * mh, 1);
  int rc = -2;
  if (!r || !nz || !skip)goto done;
  {
    double m[16];
    for (unsigned u = 0; u < 4; u++)for (unsigned i = 0; i < 4; i++)m[u * 4 + i] = (u ? sqrt(0.5) : 0.5) * cos(3.14159265358979323846 * (2 * i + 1) * u / 8);
    if (!prev)cats_vpx__lit(&hdr, 2, 0); /* color, clamp */
    cats_vpx__lit(&hdr, 1, map != NULL); /* segmentation */
    if (map) {
      /* RFC 6386 9.3: update map and data, absolute Q, unchanged LF=0. */
      cats_vpx__lit(&hdr, 3, 7);
      for (unsigned i = 0; i < 4; i++) {
        cats_vpx__lit(&hdr, 1, 1);
        cats_vpx__lit(&hdr, 7, qs[i]);
        cats_vpx__lit(&hdr, 1, 0);
      }
      cats_vpx__lit(&hdr, 4, 0); /* no loop-filter feature updates */
      for (unsigned i = 0; i < 3; i++) {
        cats_vpx__lit(&hdr, 1, 1);
        cats_vpx__lit(&hdr, 8, segprob[i]);
      }
    }
    cats_vpx__lit(&hdr, 1 + 6 + 3 + 1 + 2, 0); /* filter, sharpness, lf deltas, partitions */
    cats_vpx__lit(&hdr, 7, q);
    cats_vpx__lit(&hdr, 5, 0); /* quant deltas */
    if (prev)cats_vpx__lit(&hdr, 8, 0); /* refresh golden/alt=0, copies=0, sign bias=0 */
    cats_vpx__lit(&hdr, 1, 0); /* no refresh entropy */
    if (prev)cats_vpx__lit(&hdr, 1, 1); /* refresh last */
    for (unsigned i = 0; i < 1056; i++)cats_vpx__bit(&hdr, cats_vpx__update[i], 0);
    cats_vpx__lit(&hdr, 1, prev != NULL);
    if (prev) {
      static const uint8_t mvup[38] = {237, 246, 253, 253, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 250, 250, 252, 254, 254, 231, 243, 245, 253, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 251, 251, 254, 254, 254};
      cats_vpx__lit(&hdr, 8, 128); /* skip probability */
      cats_vpx__lit(&hdr, 8, 128);
      cats_vpx__lit(&hdr, 8, 255);
      cats_vpx__lit(&hdr, 8, 128); /* intra, last, golden */
      cats_vpx__lit(&hdr, 2, 0);
      for (unsigned i = 0; i < 38; i++)cats_vpx__bit(&hdr, mvup[i], 0);
    }
    for (unsigned my = 0; my < mh; my++)for (unsigned mx = 0; mx < mw; mx++) {
        unsigned blockq = q;
        if (map) {
          unsigned id = map[(size_t)my * mw + mx];
          blockq = qs[id];
          cats_vpx__bit(&hdr, segprob[0], id >> 1);
          cats_vpx__bit(&hdr, segprob[1 + (id >> 1)], id & 1u);
        }
        if (prev) {
          /* An exactly unchanged input MB may copy its reconstructed predecessor.
           * Otherwise encode the entire MB using intra residuals. */
          int same = 1;
          for (unsigned p = 0; p < 3 && same; p++) {
            unsigned ww = p ? cw : w, hh = p ? ch : h, step = p ? 8 : 16, x = mx * step, y = my * step;
            size_t off = p ? (size_t)w * h + (p - 1) * (size_t)cw * ch : 0;
            unsigned cols = ww - x < step ? ww - x : step, rows = hh - y < step ? hh - y : step;
            for (unsigned j = 0; j < rows; j++)if (memcmp(yuv + off + (size_t)(y + j) * ww + x, prev + off + (size_t)(y + j) * ww + x, cols)) {
                same = 0;
                break;
              }
          }
          cats_vpx__bit(&hdr, 128, (unsigned)same);
          cats_vpx__bit(&hdr, 128, (unsigned)same);
          if (same) {
            static const unsigned probs[6] = {7, 14, 135, 60, 159, 234};
            size_t mi = (size_t)my * mw + mx;
            unsigned cnt = (my ? 2u * skip[mi - mw] : 0) + (mx ? 2u * skip[mi - 1] : 0) + (my && mx ? skip[mi - mw - 1] : 0);
            cats_vpx__bit(&hdr, 255, 0);
            cats_vpx__bit(&hdr, probs[cnt], 0);
            skip[mi] = 1;
            st.skipped_macroblocks++;
            for (unsigned p = 0; p < 3; p++) {
              unsigned stride = p ? sw / 2 : sw, step = p ? 8 : 16, x = mx * step, y = my * step;
              size_t off = p ? ps + (p - 1) * cs : 0;
              for (unsigned j = 0; j < step; j++) {
                size_t pos = off + (size_t)(y + j) * stride + x;
                memcpy(r + pos, ref + pos, step);
              }
            }
            continue;
          }
          cats_vpx__bit(&hdr, 112, 1);
          cats_vpx__bit(&hdr, 86, 1);
          cats_vpx__bit(&hdr, 37, 1);
        } else cats_vpx__bit(&hdr, 145, 0); /* B_PRED */
        for (unsigned j = 0; j < 16; j++)cats_vpx__bit(&hdr, prev ? 120 : 231, 0); /* B_DC_PRED */
        cats_vpx__bit(&hdr, prev ? 162 : 142, 0); /* UV DC */
        for (unsigned by = 0; by < 4; by++)for (unsigned bx = 0; bx < 4; bx++) {
            unsigned x = mx * 16 + bx * 4, y = my * 16 + by * 4;
            unsigned pred = cats_vpx__pred(r, sw, x, y, 4, 1);
            cats_vpx__block(&tok, yuv, w, h, r, nz, sw, x, y, pred, blockq, 3, m, &st);
          }
        for (unsigned p = 0; p < 2; p++) {
          uint8_t *rp = r + ps + p * cs,*np = nz + ps / 16 + p * cs / 16;
          const uint8_t *sp = yuv + (size_t)w * h + p * (size_t)cw * ch;
          unsigned x = mx * 8, y = my * 8, pred = cats_vpx__pred(rp, sw / 2, x, y, 8, 0);
          for (unsigned by = 0; by < 2; by++)for (unsigned bx = 0; bx < 2; bx++)cats_vpx__block(&tok, sp, cw, ch, rp, np, sw / 2, x + bx * 4, y + by * 4, pred, blockq, 2, m, &st);
        }
      }
    cats_vpx__finish(&hdr);
    cats_vpx__finish(&tok);
    if (hdr.bad || tok.bad || hdr.n > 0x7ffff || tok.n > SIZE_MAX - hdr.n - 10)goto done;
    size_t prefix = prev ? 3 : 10;
    st.bytes = prefix + hdr.n + tok.n;
    data = (uint8_t*)malloc(st.bytes);
    if (!data)goto done;
    cats_vpx__le(data, ((uint32_t)hdr.n << 5) | 16 | (prev ? 1u : 0u), 3);
    if (!prev) {
      data[3] = 0x9d;
      data[4] = 1;
      data[5] = 0x2a;
      cats_vpx__le(data + 6, w, 2);
      cats_vpx__le(data + 8, h, 2);
    }
    memcpy(data + prefix, hdr.p, hdr.n);
    memcpy(data + prefix + hdr.n, tok.p, tok.n);
    *out = data;
    *bytes = st.bytes;
    if (stats) * stats = st;
    if (recon) {
      *recon = r;
      r = NULL;
    }
    rc = 0;
  }
done: free(r);
  free(nz);
  free(skip);
  free(hdr.p);
  free(tok.p);
  return rc;
}
/* Legacy path: identical syntax and coefficient decisions when no map. */
static inline int cats_vpx__encode_frame(const uint8_t *yuv, size_t samples, const cats_vpx_config *c, const uint8_t *prev, const uint8_t *ref, uint8_t **recon, uint8_t **out, size_t *bytes, cats_vpx_stats *stats)
{
  return cats_vpx__encode_frame_segment_v1787(yuv, samples, c, prev, ref, recon, out, bytes, stats, NULL, 0, NULL);
}
/* Standard VP8 keyframe with four absolute Q indices. Map is one raster-order
 * byte per 16x16 luma MB; partial edge MBs are included. Reconstruction, if
 * requested, uses the existing padded planar layout. Caller owns outputs. */
static inline int cats_vpx_encode_vp8_segment_frame_v1787(const uint8_t *yuv, size_t samples, const cats_vpx_config *c, const uint8_t *map, size_t map_count, const unsigned qs[4], uint8_t **recon, uint8_t **out, size_t *bytes, cats_vpx_stats *stats)
{
  if (!map || !qs)return -1;
  return cats_vpx__encode_frame_segment_v1787(yuv, samples, c, NULL, NULL, recon, out, bytes, stats, map, map_count, qs);
}
static inline int cats_vpx_encode_vp8_frame(const uint8_t *yuv, size_t samples, const cats_vpx_config *c, uint8_t **out, size_t *bytes, cats_vpx_stats *stats)
{
  return cats_vpx__encode_frame(yuv, samples, c, NULL, NULL, NULL, out, bytes, stats);
}
/* Displayed key frames and optional inter-frame zero-motion skip + intra MBs. */
static inline int cats_vpx_encode_vp8_ivf_ip(const uint8_t *yuv, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, uint8_t **out, size_t *bytes, cats_vpx_stats *stats)
{
  if (!yuv || !c || !out || !bytes || !frames || frames > UINT32_MAX || !fps_num || !fps_den || !key_interval || c->quant_index > 127)return -1;
  size_t fs = cats_vpx_frame_samples(c->width, c->height);
  if (!fs || frames > SIZE_MAX / fs || samples != fs * frames)return -1;
  size_t len = 32;
  uint8_t *p = (uint8_t*)calloc(32, 1);
  cats_vpx_stats st = {frames, 0, 0, 0, 0, 0};
  uint8_t *ref = NULL;
  if (!p)return -2;
  memcpy(p, "DKIF", 4);
  cats_vpx__le(p + 6, 32, 2);
  memcpy(p + 8, "VP80", 4);
  cats_vpx__le(p + 12, c->width, 2);
  cats_vpx__le(p + 14, c->height, 2);
  cats_vpx__le(p + 16, fps_num, 4);
  cats_vpx__le(p + 20, fps_den, 4);
  cats_vpx__le(p + 24, frames, 4);
  for (size_t i = 0; i < frames; i++) {
    uint8_t *f = NULL;
    size_t n = 0;
    cats_vpx_stats s;
    uint8_t *newref = NULL;
    int inter = i % key_interval != 0;
    int rc = cats_vpx__encode_frame(yuv + i * fs, fs, c, inter ? yuv + (i - 1) * fs : NULL, inter ? ref : NULL, &newref, &f, &n, &s);
    free(ref);
    ref = newref;
    if (rc) {
      free(p);
      return rc;
    }
    if (n > UINT32_MAX || n > SIZE_MAX - 12 - len) {
      free(f);
      free(p);
      free(ref);
      return -2;
    }
    uint8_t *np = (uint8_t*)realloc(p, len + 12 + n);
    if (!np) {
      free(f);
      free(p);
      free(ref);
      return -2;
    }
    p = np;
    cats_vpx__le(p + len, n, 4);
    cats_vpx__le(p + len + 4, i, 8);
    memcpy(p + len + 12, f, n);
    len += 12 + n;
    st.nonzero_coefficients += s.nonzero_coefficients;
    st.key_frames += s.key_frames;
    st.inter_frames += s.inter_frames;
    st.skipped_macroblocks += s.skipped_macroblocks;
    free(f);
  }
  free(ref);
  st.bytes = len;
  *out = p;
  *bytes = len;
  if (stats) * stats = st;
  return 0;
}
static inline int cats_vpx_encode_vp8_ivf(const uint8_t *yuv, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, uint8_t **out, size_t *bytes, cats_vpx_stats *stats)
{
  return cats_vpx_encode_vp8_ivf_ip(yuv, samples, frames, c, fps_num, fps_den, 1, out, bytes, stats);
}
/* Still lossy WebP container with native VP8 payload; no RGB conversion. */
static inline int cats_vpx_encode_webp(const uint8_t *yuv, size_t samples, const cats_vpx_config *c, uint8_t **out, size_t *bytes, cats_vpx_stats *stats)
{
  if (!out || !bytes)return -1;
  uint8_t *f = NULL;
  size_t n = 0;
  cats_vpx_stats st;
  int rc = cats_vpx_encode_vp8_frame(yuv, samples, c, &f, &n, &st);
  if (rc)return rc;
  if (n > UINT32_MAX - 13u || n > SIZE_MAX - 21u) {
    free(f);
    return -2;
  }
  size_t total = 20 + n + (n & 1);
  uint8_t *p = (uint8_t*)calloc(total, 1);
  if (!p) {
    free(f);
    return -2;
  }
  memcpy(p, "RIFF", 4);
  cats_vpx__le(p + 4, total - 8, 4);
  memcpy(p + 8, "WEBPVP8 ", 8);
  cats_vpx__le(p + 16, n, 4);
  memcpy(p + 20, f, n);
  free(f);
  st.bytes = total;
  *out = p;
  *bytes = total;
  if (stats) * stats = st;
  return 0;
}
/* EBML writer, used only for native WebM muxing. All EBML element lengths
 * are finite; the Segment length is patched once assembly is complete. */
static inline unsigned cats_vpx__be_width(uint64_t n)
{
  unsigned k = 1;
  while (k < 8 && (n >> (k * 8)))k++;
  return k;
}
static inline void cats_vpx__eb_be(cats_vpx__bool *b, uint64_t n, unsigned k)
{
  while (k)cats_vpx__byte(b, (unsigned)(n >> (8 * --k)));
}
static inline void cats_vpx__eb_size(cats_vpx__bool *b, uint64_t n)
{
  unsigned k = 1;
  while (k < 8 && n >= (UINT64_C(1) << (7 * k)) - 1)k++;
  if (n >= (UINT64_C(1) << 56) -1) {
    b->bad = 1;
    return;
  }
  cats_vpx__eb_be(b, n | (UINT64_C(1) << (7 * k)), k);
}
static inline void cats_vpx__eb_data(cats_vpx__bool *b, const uint8_t *p, size_t n)
{
  if (b->bad)return;
  if (n > SIZE_MAX - b->n) {
    b->bad = 1;
    return;
  }
  size_t want = b->n + n;
  if (want > b->cap) {
    size_t cap = b->cap ? b->cap : 256;
    while (cap < want) {
      if (cap > SIZE_MAX / 2) {
        cap = want;
        break;
      }
      cap *= 2;
    }
    uint8_t *a = (uint8_t*)realloc(b->p, cap);
    if (!a) {
      b->bad = 1;
      return;
    }
    b->p = a;
    b->cap = cap;
  }
  if (n)memcpy(b->p + b->n, p, n);
  b->n = want;
}
static inline void cats_vpx__eb_element(cats_vpx__bool *b, uint32_t id, const uint8_t *p, size_t n)
{
  cats_vpx__eb_be(b, id, cats_vpx__be_width(id));
  cats_vpx__eb_size(b, n);
  cats_vpx__eb_data(b, p, n);
}
static inline void cats_vpx__eb_uint(cats_vpx__bool *b, uint32_t id, uint64_t n)
{
  unsigned k = cats_vpx__be_width(n);
  cats_vpx__eb_be(b, id, cats_vpx__be_width(id));
  cats_vpx__eb_size(b, k);
  cats_vpx__eb_be(b, n, k);
}
static inline void cats_vpx__eb_str(cats_vpx__bool *b, uint32_t id, const char *s)
{
  cats_vpx__eb_element(b, id, (const uint8_t*)s, strlen(s));
}
static inline void cats_vpx__eb_master(cats_vpx__bool *b, uint32_t id, cats_vpx__bool *c)
{
  if (c->bad)b->bad = 1;
  else cats_vpx__eb_element(b, id, c->p, c->n);
  free(c->p);
  c->p = NULL;
  c->n = 0;
  c->cap = 0;
  c->bad = 0;
}
static inline uint32_t cats_vpx__read32(const uint8_t *p)
{
  return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
/* Video-only WebM. 1 ms timecode units; each frame gets a Cluster and a
 * SimpleBlock. Fixed frame duration metadata uses nearest ns. No audio,
 * Cues or SeekHead yet. Timestamp error <= 0.5 ms. */
static inline int cats_vpx__webm_from_ivf(uint8_t *ivf, size_t ivfn, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, int vp9, uint8_t **out, size_t *bytes, cats_vpx_stats *st)
{
  cats_vpx__bool b = {NULL, 0, 0, 0, 0, 0, 0}, tmp = {NULL, 0, 0, 0, 0, 0, 0}, tr = {NULL, 0, 0, 0, 0, 0, 0}, vid = {NULL, 0, 0, 0, 0, 0, 0};
  cats_vpx__eb_uint(&tmp, 0x4286, 1);
  cats_vpx__eb_uint(&tmp, 0x42f7, 1);
  cats_vpx__eb_uint(&tmp, 0x42f2, 4);
  cats_vpx__eb_uint(&tmp, 0x42f3, 8);
  cats_vpx__eb_str(&tmp, 0x4282, "webm");
  cats_vpx__eb_uint(&tmp, 0x4287, 4);
  cats_vpx__eb_uint(&tmp, 0x4285, 2);
  cats_vpx__eb_master(&b, 0x1a45dfa3, &tmp);
  cats_vpx__eb_be(&b, 0x18538067, 4);
  size_t seg_pos = b.n;
  cats_vpx__eb_be(&b, UINT64_C(1) << 56, 8);
  size_t seg_start = b.n;
  cats_vpx__eb_uint(&tmp, 0x2ad7b1, 1000000);
  cats_vpx__eb_str(&tmp, 0x4d80, "cats_vpx");
  cats_vpx__eb_str(&tmp, 0x5741, "cats_vpx");
  cats_vpx__eb_master(&b, 0x1549a966, &tmp);
  cats_vpx__eb_uint(&tr, 0xd7, 1);
  cats_vpx__eb_uint(&tr, 0x73c5, 1);
  cats_vpx__eb_uint(&tr, 0x83, 1);
  cats_vpx__eb_uint(&tr, 0x9c, 0);
  cats_vpx__eb_str(&tr, 0x86, vp9 ? "V_VP9" : "V_VP8");
  cats_vpx__eb_uint(&tr, 0x23e383, ((uint64_t)fps_den * 1000000000 + fps_num / 2) / fps_num);
  cats_vpx__eb_uint(&vid, 0xb0, c->width);
  cats_vpx__eb_uint(&vid, 0xba, c->height);
  cats_vpx__eb_master(&tr, 0xe0, &vid);
  cats_vpx__eb_master(&tmp, 0xae, &tr);
  cats_vpx__eb_master(&b, 0x1654ae6b, &tmp);
  size_t at = 32;
  for (size_t i = 0; i < frames && !b.bad; i++) {
    uint32_t n = cats_vpx__read32(ivf + at);
    const uint8_t *f = ivf + at + 12;
    uint64_t ts = ((uint64_t)i * 1000 * fps_den + fps_num / 2) / fps_num;
    cats_vpx__eb_uint(&tmp, 0xe7, ts);
    cats_vpx__byte(&tmp, 0xa3);
    cats_vpx__eb_size(&tmp, (uint64_t)n + 4);
    cats_vpx__byte(&tmp, 0x81);
    cats_vpx__eb_be(&tmp, 0, 2);
    cats_vpx__byte(&tmp, (vp9 ? (f[0] & ((f[0] & 0x30) == 0x30 ? 6 : 12)) : (f[0] & 1)) ? 0 : 0x80);
    cats_vpx__eb_data(&tmp, f, n);
    cats_vpx__eb_master(&b, 0x1f43b675, &tmp);
    at += 12 + (size_t)n;
  }
  free(ivf);
  if (b.bad || b.n - seg_start >= (UINT64_C(1) << 56) -1 || at != ivfn) {
    free(b.p);
    return -2;
  }
  uint64_t seg = (uint64_t)(b.n - seg_start) | (UINT64_C(1) << 56);
  for (unsigned i = 0; i < 8; i++)b.p[seg_pos + i] = (uint8_t)(seg >> (56 - 8 * i));
  st->bytes = b.n;
  *out = b.p;
  *bytes = b.n;
  return 0;
}
static inline int cats_vpx_encode_vp8_webm(const uint8_t *yuv, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, uint8_t **out, size_t *bytes, cats_vpx_stats *stats)
{
  if (!out || !bytes || !fps_num || !fps_den || fps_num > 1000000 || fps_den > 1000000 || (uint64_t)fps_num > 1000 * (uint64_t)fps_den)return -1;
  uint8_t *ivf = NULL;
  size_t ivfn = 0;
  cats_vpx_stats st;
  int rc = cats_vpx_encode_vp8_ivf_ip(yuv, samples, frames, c, fps_num, fps_den, key_interval, &ivf, &ivfn, &st);
  if (rc)return rc;
  rc = cats_vpx__webm_from_ivf(ivf, ivfn, frames, c, fps_num, fps_den, 0, out, bytes, &st);
  if (!rc && stats) * stats = st;
  return rc;
}
/* VP9 profile 0, 4x4 WHT/DCT, intra DC prediction, one tile.
 * Normative probability tables: VP9 bitstream specification v0.6 sections 10.3,10.4,10.5,
 * cross-checked with installed libvpx numeric tables at development time. */
static const uint8_t cats_vpx__vp9_coef[216] = {
  195, 29, 183, 84, 49, 136, 8, 42, 71, 0, 0, 0, 0, 0, 0, 0, 0, 0, 31, 107, 169, 35, 99, 159,
  17, 82, 140, 8, 66, 114, 2, 44, 76, 1, 19, 32, 40, 132, 201, 29, 114, 187, 13, 91, 157, 7, 75, 127,
  3, 58, 95, 1, 28, 47, 69, 142, 221, 42, 122, 201, 15, 91, 159, 6, 67, 121, 1, 42, 77, 1, 17, 31,
  102, 148, 228, 67, 117, 204, 17, 82, 154, 6, 59, 114, 2, 39, 75, 1, 15, 29, 156, 57, 233, 119, 57, 212,
  58, 48, 163, 29, 40, 124, 12, 30, 81, 3, 12, 31, 214, 49, 220, 132, 63, 188, 42, 65, 137, 0, 0, 0,
  0, 0, 0, 0, 0, 0, 85, 137, 221, 104, 131, 216, 49, 111, 192, 21, 87, 155, 2, 49, 87, 1, 16, 28,
  89, 163, 230, 90, 137, 220, 29, 100, 183, 10, 70, 135, 2, 42, 81, 1, 17, 33, 108, 167, 237, 55, 133, 222,
  15, 97, 179, 4, 72, 135, 1, 45, 85, 1, 19, 38, 124, 146, 240, 66, 124, 224, 17, 88, 175, 4, 58, 122,
  1, 36, 75, 1, 18, 37, 141, 79, 241, 126, 70, 227, 66, 58, 182, 30, 44, 136, 12, 34, 96, 2, 20, 47,
};
/* VP9 v0.7 section 10.5, TX_4X4 inter coefficient probabilities. */
static const uint8_t cats_vpx__vp9_inter_coef[216] = {
  191, 107, 226, 124, 117, 204, 25, 99, 155, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  29, 148, 210, 37, 126, 194, 8, 93, 157, 2, 68, 118, 1, 39, 69, 1, 17, 33,
  41, 151, 213, 27, 123, 193, 3, 82, 144, 1, 58, 105, 1, 32, 60, 1, 13, 26,
  59, 159, 220, 23, 126, 198, 4, 88, 151, 1, 66, 114, 1, 38, 71, 1, 18, 34,
  114, 136, 232, 51, 114, 207, 11, 83, 155, 3, 56, 105, 1, 33, 65, 1, 17, 34,
  149, 65, 234, 121, 57, 215, 61, 49, 166, 28, 36, 114, 12, 25, 76, 3, 16, 42,
  229, 99, 249, 143, 111, 235, 46, 109, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  82, 158, 236, 94, 146, 224, 25, 117, 191, 9, 87, 149, 3, 56, 99, 1, 33, 57,
  83, 167, 237, 68, 145, 222, 10, 103, 177, 2, 72, 131, 1, 41, 79, 1, 20, 39,
  99, 167, 239, 47, 141, 224, 10, 104, 178, 2, 73, 133, 1, 44, 85, 1, 22, 47,
  127, 145, 243, 71, 129, 228, 17, 93, 177, 3, 61, 124, 1, 41, 84, 1, 21, 52,
  157, 78, 244, 140, 72, 231, 69, 58, 184, 31, 44, 137, 14, 38, 105, 8, 23, 61,
};
static const uint8_t cats_vpx__vp9_pareto[2040] = {
  3, 86, 128, 6, 86, 23, 88, 29, 6, 86, 128, 11, 87, 42, 91, 52, 9, 86, 129, 17, 88, 61, 94, 76,
  12, 86, 129, 22, 88, 77, 97, 93, 15, 87, 129, 28, 89, 93, 100, 110, 17, 87, 129, 33, 90, 105, 103, 123,
  20, 88, 130, 38, 91, 118, 106, 136, 23, 88, 130, 43, 91, 128, 108, 146, 26, 89, 131, 48, 92, 139, 111, 156,
  28, 89, 131, 53, 93, 147, 114, 163, 31, 90, 131, 58, 94, 156, 117, 171, 34, 90, 131, 62, 94, 163, 119, 177,
  37, 90, 132, 66, 95, 171, 122, 184, 39, 90, 132, 70, 96, 177, 124, 189, 42, 91, 132, 75, 97, 183, 127, 194,
  44, 91, 132, 79, 97, 188, 129, 198, 47, 92, 133, 83, 98, 193, 132, 202, 49, 92, 133, 86, 99, 197, 134, 205,
  52, 93, 133, 90, 100, 201, 137, 208, 54, 93, 133, 94, 100, 204, 139, 211, 57, 94, 134, 98, 101, 208, 142, 214,
  59, 94, 134, 101, 102, 211, 144, 216, 62, 94, 135, 105, 103, 214, 146, 218, 64, 94, 135, 108, 103, 216, 148, 220,
  66, 95, 135, 111, 104, 219, 151, 222, 68, 95, 135, 114, 105, 221, 153, 223, 71, 96, 136, 117, 106, 224, 155, 225,
  73, 96, 136, 120, 106, 225, 157, 226, 76, 97, 136, 123, 107, 227, 159, 228, 78, 97, 136, 126, 108, 229, 160, 229,
  80, 98, 137, 129, 109, 231, 162, 231, 82, 98, 137, 131, 109, 232, 164, 232, 84, 98, 138, 134, 110, 234, 166, 233,
  86, 98, 138, 137, 111, 235, 168, 234, 89, 99, 138, 140, 112, 236, 170, 235, 91, 99, 138, 142, 112, 237, 171, 235,
  93, 100, 139, 145, 113, 238, 173, 236, 95, 100, 139, 147, 114, 239, 174, 237, 97, 101, 140, 149, 115, 240, 176, 238,
  99, 101, 140, 151, 115, 241, 177, 238, 101, 102, 140, 154, 116, 242, 179, 239, 103, 102, 140, 156, 117, 242, 180, 239,
  105, 103, 141, 158, 118, 243, 182, 240, 107, 103, 141, 160, 118, 243, 183, 240, 109, 104, 141, 162, 119, 244, 185, 241,
  111, 104, 141, 164, 119, 244, 186, 241, 113, 104, 142, 166, 120, 245, 187, 242, 114, 104, 142, 168, 121, 245, 188, 242,
  116, 105, 143, 170, 122, 246, 190, 243, 118, 105, 143, 171, 122, 246, 191, 243, 120, 106, 143, 173, 123, 247, 192, 244,
  121, 106, 143, 175, 124, 247, 193, 244, 123, 107, 144, 177, 125, 248, 195, 244, 125, 107, 144, 178, 125, 248, 196, 244,
  127, 108, 145, 180, 126, 249, 197, 245, 128, 108, 145, 181, 127, 249, 198, 245, 130, 109, 145, 183, 128, 249, 199, 245,
  132, 109, 145, 184, 128, 249, 200, 245, 134, 110, 146, 186, 129, 250, 201, 246, 135, 110, 146, 187, 130, 250, 202, 246,
  137, 111, 147, 189, 131, 251, 203, 246, 138, 111, 147, 190, 131, 251, 204, 246, 140, 112, 147, 192, 132, 251, 205, 247,
  141, 112, 147, 193, 132, 251, 206, 247, 143, 113, 148, 194, 133, 251, 207, 247, 144, 113, 148, 195, 134, 251, 207, 247,
  146, 114, 149, 197, 135, 252, 208, 248, 147, 114, 149, 198, 135, 252, 209, 248, 149, 115, 149, 199, 136, 252, 210, 248,
  150, 115, 149, 200, 137, 252, 210, 248, 152, 115, 150, 201, 138, 252, 211, 248, 153, 115, 150, 202, 138, 252, 212, 248,
  155, 116, 151, 204, 139, 253, 213, 249, 156, 116, 151, 205, 139, 253, 213, 249, 158, 117, 151, 206, 140, 253, 214, 249,
  159, 117, 151, 207, 141, 253, 215, 249, 161, 118, 152, 208, 142, 253, 216, 249, 162, 118, 152, 209, 142, 253, 216, 249,
  163, 119, 153, 210, 143, 253, 217, 249, 164, 119, 153, 211, 143, 253, 217, 249, 166, 120, 153, 212, 144, 254, 218, 250,
  167, 120, 153, 212, 145, 254, 219, 250, 168, 121, 154, 213, 146, 254, 220, 250, 169, 121, 154, 214, 146, 254, 220, 250,
  171, 122, 155, 215, 147, 254, 221, 250, 172, 122, 155, 216, 147, 254, 221, 250, 173, 123, 155, 217, 148, 254, 222, 250,
  174, 123, 155, 217, 149, 254, 222, 250, 176, 124, 156, 218, 150, 254, 223, 250, 177, 124, 156, 219, 150, 254, 223, 250,
  178, 125, 157, 220, 151, 254, 224, 251, 179, 125, 157, 220, 151, 254, 224, 251, 180, 126, 157, 221, 152, 254, 225, 251,
  181, 126, 157, 221, 152, 254, 225, 251, 183, 127, 158, 222, 153, 254, 226, 251, 184, 127, 158, 223, 154, 254, 226, 251,
  185, 128, 159, 224, 155, 255, 227, 251, 186, 128, 159, 224, 155, 255, 227, 251, 187, 129, 160, 225, 156, 255, 228, 251,
  188, 130, 160, 225, 156, 255, 228, 251, 189, 131, 160, 226, 157, 255, 228, 251, 190, 131, 160, 226, 158, 255, 228, 251,
  191, 132, 161, 227, 159, 255, 229, 251, 192, 132, 161, 227, 159, 255, 229, 251, 193, 133, 162, 228, 160, 255, 230, 252,
  194, 133, 162, 229, 160, 255, 230, 252, 195, 134, 163, 230, 161, 255, 231, 252, 196, 134, 163, 230, 161, 255, 231, 252,
  197, 135, 163, 231, 162, 255, 231, 252, 198, 135, 163, 231, 162, 255, 231, 252, 199, 136, 164, 232, 163, 255, 232, 252,
  200, 136, 164, 232, 164, 255, 232, 252, 201, 137, 165, 233, 165, 255, 233, 252, 201, 137, 165, 233, 165, 255, 233, 252,
  202, 138, 166, 233, 166, 255, 233, 252, 203, 138, 166, 233, 166, 255, 233, 252, 204, 139, 166, 234, 167, 255, 234, 252,
  205, 139, 166, 234, 167, 255, 234, 252, 206, 140, 167, 235, 168, 255, 235, 252, 206, 140, 167, 235, 168, 255, 235, 252,
  207, 141, 168, 236, 169, 255, 235, 252, 208, 141, 168, 236, 170, 255, 235, 252, 209, 142, 169, 237, 171, 255, 236, 252,
  209, 143, 169, 237, 171, 255, 236, 252, 210, 144, 169, 237, 172, 255, 236, 252, 211, 144, 169, 237, 172, 255, 236, 252,
  212, 145, 170, 238, 173, 255, 237, 252, 213, 145, 170, 238, 173, 255, 237, 252, 214, 146, 171, 239, 174, 255, 237, 253,
  214, 146, 171, 239, 174, 255, 237, 253, 215, 147, 172, 240, 175, 255, 238, 253, 215, 147, 172, 240, 175, 255, 238, 253,
  216, 148, 173, 240, 176, 255, 238, 253, 217, 148, 173, 240, 176, 255, 238, 253, 218, 149, 173, 241, 177, 255, 239, 253,
  218, 149, 173, 241, 178, 255, 239, 253, 219, 150, 174, 241, 179, 255, 239, 253, 219, 151, 174, 241, 179, 255, 239, 253,
  220, 152, 175, 242, 180, 255, 240, 253, 221, 152, 175, 242, 180, 255, 240, 253, 222, 153, 176, 242, 181, 255, 240, 253,
  222, 153, 176, 242, 181, 255, 240, 253, 223, 154, 177, 243, 182, 255, 240, 253, 223, 154, 177, 243, 182, 255, 240, 253,
  224, 155, 178, 244, 183, 255, 241, 253, 224, 155, 178, 244, 183, 255, 241, 253, 225, 156, 178, 244, 184, 255, 241, 253,
  225, 157, 178, 244, 184, 255, 241, 253, 226, 158, 179, 244, 185, 255, 242, 253, 227, 158, 179, 244, 185, 255, 242, 253,
  228, 159, 180, 245, 186, 255, 242, 253, 228, 159, 180, 245, 186, 255, 242, 253, 229, 160, 181, 245, 187, 255, 242, 253,
  229, 160, 181, 245, 187, 255, 242, 253, 230, 161, 182, 246, 188, 255, 243, 253, 230, 162, 182, 246, 188, 255, 243, 253,
  231, 163, 183, 246, 189, 255, 243, 253, 231, 163, 183, 246, 189, 255, 243, 253, 232, 164, 184, 247, 190, 255, 243, 253,
  232, 164, 184, 247, 190, 255, 243, 253, 233, 165, 185, 247, 191, 255, 244, 253, 233, 165, 185, 247, 191, 255, 244, 253,
  234, 166, 185, 247, 192, 255, 244, 253, 234, 167, 185, 247, 192, 255, 244, 253, 235, 168, 186, 248, 193, 255, 244, 253,
  235, 168, 186, 248, 193, 255, 244, 253, 236, 169, 187, 248, 194, 255, 244, 253, 236, 169, 187, 248, 194, 255, 244, 253,
  236, 170, 188, 248, 195, 255, 245, 253, 236, 170, 188, 248, 195, 255, 245, 253, 237, 171, 189, 249, 196, 255, 245, 254,
  237, 172, 189, 249, 196, 255, 245, 254, 238, 173, 190, 249, 197, 255, 245, 254, 238, 173, 190, 249, 197, 255, 245, 254,
  239, 174, 191, 249, 198, 255, 245, 254, 239, 174, 191, 249, 198, 255, 245, 254, 240, 175, 192, 249, 199, 255, 246, 254,
  240, 176, 192, 249, 199, 255, 246, 254, 240, 177, 193, 250, 200, 255, 246, 254, 240, 177, 193, 250, 200, 255, 246, 254,
  241, 178, 194, 250, 201, 255, 246, 254, 241, 178, 194, 250, 201, 255, 246, 254, 242, 179, 195, 250, 202, 255, 246, 254,
  242, 180, 195, 250, 202, 255, 246, 254, 242, 181, 196, 250, 203, 255, 247, 254, 242, 181, 196, 250, 203, 255, 247, 254,
  243, 182, 197, 251, 204, 255, 247, 254, 243, 183, 197, 251, 204, 255, 247, 254, 244, 184, 198, 251, 205, 255, 247, 254,
  244, 184, 198, 251, 205, 255, 247, 254, 244, 185, 199, 251, 206, 255, 247, 254, 244, 185, 199, 251, 206, 255, 247, 254,
  245, 186, 200, 251, 207, 255, 247, 254, 245, 187, 200, 251, 207, 255, 247, 254, 246, 188, 201, 252, 207, 255, 248, 254,
  246, 188, 201, 252, 207, 255, 248, 254, 246, 189, 202, 252, 208, 255, 248, 254, 246, 190, 202, 252, 208, 255, 248, 254,
  247, 191, 203, 252, 209, 255, 248, 254, 247, 191, 203, 252, 209, 255, 248, 254, 247, 192, 204, 252, 210, 255, 248, 254,
  247, 193, 204, 252, 210, 255, 248, 254, 248, 194, 205, 252, 211, 255, 248, 254, 248, 194, 205, 252, 211, 255, 248, 254,
  248, 195, 206, 252, 212, 255, 249, 254, 248, 196, 206, 252, 212, 255, 249, 254, 249, 197, 207, 253, 213, 255, 249, 254,
  249, 197, 207, 253, 213, 255, 249, 254, 249, 198, 208, 253, 214, 255, 249, 254, 249, 199, 209, 253, 214, 255, 249, 254,
  250, 200, 210, 253, 215, 255, 249, 254, 250, 200, 210, 253, 215, 255, 249, 254, 250, 201, 211, 253, 215, 255, 249, 254,
  250, 202, 211, 253, 215, 255, 249, 254, 250, 203, 212, 253, 216, 255, 249, 254, 250, 203, 212, 253, 216, 255, 249, 254,
  251, 204, 213, 253, 217, 255, 250, 254, 251, 205, 213, 253, 217, 255, 250, 254, 251, 206, 214, 254, 218, 255, 250, 254,
  251, 206, 215, 254, 218, 255, 250, 254, 252, 207, 216, 254, 219, 255, 250, 254, 252, 208, 216, 254, 219, 255, 250, 254,
  252, 209, 217, 254, 220, 255, 250, 254, 252, 210, 217, 254, 220, 255, 250, 254, 252, 211, 218, 254, 221, 255, 250, 254,
  252, 212, 218, 254, 221, 255, 250, 254, 253, 213, 219, 254, 222, 255, 250, 254, 253, 213, 220, 254, 222, 255, 250, 254,
  253, 214, 221, 254, 223, 255, 250, 254, 253, 215, 221, 254, 223, 255, 250, 254, 253, 216, 222, 254, 224, 255, 251, 254,
  253, 217, 223, 254, 224, 255, 251, 254, 253, 218, 224, 254, 225, 255, 251, 254, 253, 219, 224, 254, 225, 255, 251, 254,
  254, 220, 225, 254, 225, 255, 251, 254, 254, 221, 226, 254, 225, 255, 251, 254, 254, 222, 227, 255, 226, 255, 251, 254,
  254, 223, 227, 255, 226, 255, 251, 254, 254, 224, 228, 255, 227, 255, 251, 254, 254, 225, 229, 255, 227, 255, 251, 254,
  254, 226, 230, 255, 228, 255, 251, 254, 254, 227, 230, 255, 229, 255, 251, 254, 255, 228, 231, 255, 230, 255, 251, 254,
  255, 229, 232, 255, 230, 255, 251, 254, 255, 230, 233, 255, 231, 255, 252, 254, 255, 231, 234, 255, 231, 255, 252, 254,
  255, 232, 235, 255, 232, 255, 252, 254, 255, 233, 236, 255, 232, 255, 252, 254, 255, 235, 237, 255, 233, 255, 252, 254,
  255, 236, 238, 255, 234, 255, 252, 254, 255, 238, 240, 255, 235, 255, 252, 255, 255, 239, 241, 255, 235, 255, 252, 254,
  255, 241, 243, 255, 236, 255, 252, 254, 255, 243, 245, 255, 237, 255, 252, 254, 255, 246, 247, 255, 239, 255, 253, 255,
};
static inline int cats_vpx__vp9_half(int x)
{
  return x >= 0 ? x / 2 : -((-x + 1) / 2);
}
/* Invert the lifting steps of section 8.7.1.10 exactly, including signed rounding. */
static inline void cats_vpx__vp9_wht1(int t[4])
{
  int e = cats_vpx__vp9_half(t[0] + t[1] + t[2] - t[3]), b = e - t[1], c = e - t[2];
  int a = t[0] + t[1] - c, d = t[3] - t[2] + b;
  t[0] = a;
  t[1] = c;
  t[2] = d;
  t[3] = b;
}
static inline void cats_vpx__vp9_wht(int t[16])
{
  for (unsigned x = 0; x < 4; x++) {
    int a[4];
    for (unsigned y = 0; y < 4; y++)a[y] = t[4 * y + x];
    cats_vpx__vp9_wht1(a);
    for (unsigned y = 0; y < 4; y++)t[4 * y + x] = a[y];
  }
  for (unsigned y = 0; y < 4; y++)cats_vpx__vp9_wht1(t + 4 * y);
}
static inline int cats_vpx__vp9_tokens(cats_vpx__bool *b, const int q[16], unsigned plane, unsigned ctx, size_t *count, int inter, unsigned depth)
{
  static const uint8_t scan[16] = {0, 4, 1, 5, 8, 2, 12, 9, 3, 6, 13, 10, 7, 14, 11, 15};
  static const uint8_t band[16] = {0, 1, 1, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 5, 5, 5};
  static const uint8_t energy[11] = {0, 1, 2, 3, 3, 4, 4, 5, 5, 5, 5};
  static const uint8_t extra[6][14] = {{159}, {165, 145}, {173, 148, 140}, {176, 155, 140, 135}, {180, 157, 141, 134, 130}, {254, 254, 254, 252, 249, 243, 230, 196, 177, 153, 140, 133, 130, 129}};
  static const unsigned base[6] = {5, 7, 11, 19, 35, 67}, nb[6] = {1, 2, 3, 4, 5, 14};
  int last = 15;
  while (last >= 0 && !q[scan[last]])last--;
  unsigned cache[16] = {0};
  int prevzero = 0;
  for (int i = 0; i < 16; i++) {
    unsigned at = scan[i], x = at % 4, y = at / 4;
    if (i) {
      unsigned a = y ? cache[at - 4] : cache[at - 1], c = x ? cache[at - 1] : cache[at - 4];
      ctx = (1 + a + c) >> 1;
    }
    const uint8_t *d = (inter ? cats_vpx__vp9_inter_coef : cats_vpx__vp9_coef) + (plane ? 108 : 0) +18 * band[i] + 3 * ctx;
    uint8_t p[11];
    p[0] = d[0];
    p[1] = d[1];
    p[2] = d[2];
    memcpy(p + 3, cats_vpx__vp9_pareto + (d[2] - 1u) * 8, 8);
    if (i > last) {
      cats_vpx__token(b, p, 11, 0);
      break;
    }
    int v = q[at];
    unsigned a = (unsigned)(v < 0 ? -v : v), t = a, c = 0;
    if (a > 4) {
      while (c < 5 && a >= base[c + 1])c++;
      t = 5 + c;
    }
    cats_vpx__token(b, p, t, prevzero);
    if (a > 4) {
      unsigned lead = c == 5 ? depth - 8 : 0, n = nb[c] + lead;
      for (unsigned j = 0; j < n; j++)cats_vpx__bit(b, j < lead?255:extra[c][j-lead], ((a-base[c])>>(n - 1 - j)) & 1);
    }
    if (a) {
      cats_vpx__bit(b, 128, v < 0);
      (*count)++;
    }
    cache[at] = energy[t];
    prevzero = !a;
  }
  return last >= 0;
}
static const uint16_t cats_vpx__vp9_dc[256] = {
  4, 8, 8, 9, 10, 11, 12, 12, 13, 14, 15, 16, 17, 18, 19, 19,
  20, 21, 22, 23, 24, 25, 26, 26, 27, 28, 29, 30, 31, 32, 32, 33,
  34, 35, 36, 37, 38, 38, 39, 40, 41, 42, 43, 43, 44, 45, 46, 47,
  48, 48, 49, 50, 51, 52, 53, 53, 54, 55, 56, 57, 57, 58, 59, 60,
  61, 62, 62, 63, 64, 65, 66, 66, 67, 68, 69, 70, 70, 71, 72, 73,
  74, 74, 75, 76, 77, 78, 78, 79, 80, 81, 81, 82, 83, 84, 85, 85,
  87, 88, 90, 92, 93, 95, 96, 98, 99, 101, 102, 104, 105, 107, 108, 110,
  111, 113, 114, 116, 117, 118, 120, 121, 123, 125, 127, 129, 131, 134, 136, 138,
  140, 142, 144, 146, 148, 150, 152, 154, 156, 158, 161, 164, 166, 169, 172, 174,
  177, 180, 182, 185, 187, 190, 192, 195, 199, 202, 205, 208, 211, 214, 217, 220,
  223, 226, 230, 233, 237, 240, 243, 247, 250, 253, 257, 261, 265, 269, 272, 276,
  280, 284, 288, 292, 296, 300, 304, 309, 313, 317, 322, 326, 330, 335, 340, 344,
  349, 354, 359, 364, 369, 374, 379, 384, 389, 395, 400, 406, 411, 417, 423, 429,
  435, 441, 447, 454, 461, 467, 475, 482, 489, 497, 505, 513, 522, 530, 539, 549,
  559, 569, 579, 590, 602, 614, 626, 640, 654, 668, 684, 700, 717, 736, 755, 775,
  796, 819, 843, 869, 896, 925, 955, 988, 1022, 1058, 1098, 1139, 1184, 1232, 1282, 1336,
};
static const uint16_t cats_vpx__vp9_ac[256] = {
  4, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22,
  23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38,
  39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54,
  55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70,
  71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86,
  87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 102,
  104, 106, 108, 110, 112, 114, 116, 118, 120, 122, 124, 126, 128, 130, 132, 134,
  136, 138, 140, 142, 144, 146, 148, 150, 152, 155, 158, 161, 164, 167, 170, 173,
  176, 179, 182, 185, 188, 191, 194, 197, 200, 203, 207, 211, 215, 219, 223, 227,
  231, 235, 239, 243, 247, 251, 255, 260, 265, 270, 275, 280, 285, 290, 295, 300,
  305, 311, 317, 323, 329, 335, 341, 347, 353, 359, 366, 373, 380, 387, 394, 401,
  408, 416, 424, 432, 440, 448, 456, 465, 474, 483, 492, 501, 510, 520, 530, 540,
  550, 560, 571, 582, 593, 604, 615, 627, 639, 651, 663, 676, 689, 702, 715, 729,
  743, 757, 771, 786, 801, 816, 832, 848, 864, 881, 898, 915, 933, 951, 969, 988,
  1007, 1026, 1046, 1066, 1087, 1108, 1129, 1151, 1173, 1196, 1219, 1243, 1267, 1292, 1317, 1343,
  1369, 1396, 1423, 1451, 1479, 1508, 1537, 1567, 1597, 1628, 1660, 1692, 1725, 1759, 1793, 1828,
};
/* VP9 normative high-bit-depth quantizer values; cross-checked against installed libvpx numeric tables. */
static const uint16_t cats_vpx__vp9_dc10[256] = {
  4, 9, 10, 13, 15, 17, 20, 22, 25, 28, 31, 34, 37, 40, 43, 47,
  50, 53, 57, 60, 64, 68, 71, 75, 78, 82, 86, 90, 93, 97, 101, 105,
  109, 113, 116, 120, 124, 128, 132, 136, 140, 143, 147, 151, 155, 159, 163, 166,
  170, 174, 178, 182, 185, 189, 193, 197, 200, 204, 208, 212, 215, 219, 223, 226,
  230, 233, 237, 241, 244, 248, 251, 255, 259, 262, 266, 269, 273, 276, 280, 283,
  287, 290, 293, 297, 300, 304, 307, 310, 314, 317, 321, 324, 327, 331, 334, 337,
  343, 350, 356, 362, 369, 375, 381, 387, 394, 400, 406, 412, 418, 424, 430, 436,
  442, 448, 454, 460, 466, 472, 478, 484, 490, 499, 507, 516, 525, 533, 542, 550,
  559, 567, 576, 584, 592, 601, 609, 617, 625, 634, 644, 655, 666, 676, 687, 698,
  708, 718, 729, 739, 749, 759, 770, 782, 795, 807, 819, 831, 844, 856, 868, 880,
  891, 906, 920, 933, 947, 961, 975, 988, 1001, 1015, 1030, 1045, 1061, 1076, 1090, 1105,
  1120, 1137, 1153, 1170, 1186, 1202, 1218, 1236, 1253, 1271, 1288, 1306, 1323, 1342, 1361, 1379,
  1398, 1416, 1436, 1456, 1476, 1496, 1516, 1537, 1559, 1580, 1601, 1624, 1647, 1670, 1692, 1717,
  1741, 1766, 1791, 1817, 1844, 1871, 1900, 1929, 1958, 1990, 2021, 2054, 2088, 2123, 2159, 2197,
  2236, 2276, 2319, 2363, 2410, 2458, 2508, 2561, 2616, 2675, 2737, 2802, 2871, 2944, 3020, 3102,
  3188, 3280, 3375, 3478, 3586, 3702, 3823, 3953, 4089, 4236, 4394, 4559, 4737, 4929, 5130, 5347,
};
static const uint16_t cats_vpx__vp9_dc12[256] = {
  4, 12, 18, 25, 33, 41, 50, 60, 70, 80, 91, 103, 115, 127, 140, 153,
  166, 180, 194, 208, 222, 237, 251, 266, 281, 296, 312, 327, 343, 358, 374, 390,
  405, 421, 437, 453, 469, 484, 500, 516, 532, 548, 564, 580, 596, 611, 627, 643,
  659, 674, 690, 706, 721, 737, 752, 768, 783, 798, 814, 829, 844, 859, 874, 889,
  904, 919, 934, 949, 964, 978, 993, 1008, 1022, 1037, 1051, 1065, 1080, 1094, 1108, 1122,
  1136, 1151, 1165, 1179, 1192, 1206, 1220, 1234, 1248, 1261, 1275, 1288, 1302, 1315, 1329, 1342,
  1368, 1393, 1419, 1444, 1469, 1494, 1519, 1544, 1569, 1594, 1618, 1643, 1668, 1692, 1717, 1741,
  1765, 1789, 1814, 1838, 1862, 1885, 1909, 1933, 1957, 1992, 2027, 2061, 2096, 2130, 2165, 2199,
  2233, 2267, 2300, 2334, 2367, 2400, 2434, 2467, 2499, 2532, 2575, 2618, 2661, 2704, 2746, 2788,
  2830, 2872, 2913, 2954, 2995, 3036, 3076, 3127, 3177, 3226, 3275, 3324, 3373, 3421, 3469, 3517,
  3565, 3621, 3677, 3733, 3788, 3843, 3897, 3951, 4005, 4058, 4119, 4181, 4241, 4301, 4361, 4420,
  4479, 4546, 4612, 4677, 4742, 4807, 4871, 4942, 5013, 5083, 5153, 5222, 5291, 5367, 5442, 5517,
  5591, 5665, 5745, 5825, 5905, 5984, 6063, 6149, 6234, 6319, 6404, 6495, 6587, 6678, 6769, 6867,
  6966, 7064, 7163, 7269, 7376, 7483, 7599, 7715, 7832, 7958, 8085, 8214, 8352, 8492, 8635, 8788,
  8945, 9104, 9275, 9450, 9639, 9832, 10031, 10245, 10465, 10702, 10946, 11210, 11482, 11776, 12081, 12409,
  12750, 13118, 13501, 13913, 14343, 14807, 15290, 15812, 16356, 16943, 17575, 18237, 18949, 19718, 20521, 21387,
};
static const uint16_t cats_vpx__vp9_ac10[256] = {
  4, 9, 11, 13, 16, 18, 21, 24, 27, 30, 33, 37, 40, 44, 48, 51,
  55, 59, 63, 67, 71, 75, 79, 83, 88, 92, 96, 100, 105, 109, 114, 118,
  122, 127, 131, 136, 140, 145, 149, 154, 158, 163, 168, 172, 177, 181, 186, 190,
  195, 199, 204, 208, 213, 217, 222, 226, 231, 235, 240, 244, 249, 253, 258, 262,
  267, 271, 275, 280, 284, 289, 293, 297, 302, 306, 311, 315, 319, 324, 328, 332,
  337, 341, 345, 349, 354, 358, 362, 367, 371, 375, 379, 384, 388, 392, 396, 401,
  409, 417, 425, 433, 441, 449, 458, 466, 474, 482, 490, 498, 506, 514, 523, 531,
  539, 547, 555, 563, 571, 579, 588, 596, 604, 616, 628, 640, 652, 664, 676, 688,
  700, 713, 725, 737, 749, 761, 773, 785, 797, 809, 825, 841, 857, 873, 889, 905,
  922, 938, 954, 970, 986, 1002, 1018, 1038, 1058, 1078, 1098, 1118, 1138, 1158, 1178, 1198,
  1218, 1242, 1266, 1290, 1314, 1338, 1362, 1386, 1411, 1435, 1463, 1491, 1519, 1547, 1575, 1603,
  1631, 1663, 1695, 1727, 1759, 1791, 1823, 1859, 1895, 1931, 1967, 2003, 2039, 2079, 2119, 2159,
  2199, 2239, 2283, 2327, 2371, 2415, 2459, 2507, 2555, 2603, 2651, 2703, 2755, 2807, 2859, 2915,
  2971, 3027, 3083, 3143, 3203, 3263, 3327, 3391, 3455, 3523, 3591, 3659, 3731, 3803, 3876, 3952,
  4028, 4104, 4184, 4264, 4348, 4432, 4516, 4604, 4692, 4784, 4876, 4972, 5068, 5168, 5268, 5372,
  5476, 5584, 5692, 5804, 5916, 6032, 6148, 6268, 6388, 6512, 6640, 6768, 6900, 7036, 7172, 7312,
};
static const uint16_t cats_vpx__vp9_ac12[256] = {
  4, 13, 19, 27, 35, 44, 54, 64, 75, 87, 99, 112, 126, 139, 154, 168,
  183, 199, 214, 230, 247, 263, 280, 297, 314, 331, 349, 366, 384, 402, 420, 438,
  456, 475, 493, 511, 530, 548, 567, 586, 604, 623, 642, 660, 679, 698, 716, 735,
  753, 772, 791, 809, 828, 846, 865, 884, 902, 920, 939, 957, 976, 994, 1012, 1030,
  1049, 1067, 1085, 1103, 1121, 1139, 1157, 1175, 1193, 1211, 1229, 1246, 1264, 1282, 1299, 1317,
  1335, 1352, 1370, 1387, 1405, 1422, 1440, 1457, 1474, 1491, 1509, 1526, 1543, 1560, 1577, 1595,
  1627, 1660, 1693, 1725, 1758, 1791, 1824, 1856, 1889, 1922, 1954, 1987, 2020, 2052, 2085, 2118,
  2150, 2183, 2216, 2248, 2281, 2313, 2346, 2378, 2411, 2459, 2508, 2556, 2605, 2653, 2701, 2750,
  2798, 2847, 2895, 2943, 2992, 3040, 3088, 3137, 3185, 3234, 3298, 3362, 3426, 3491, 3555, 3619,
  3684, 3748, 3812, 3876, 3941, 4005, 4069, 4149, 4230, 4310, 4390, 4470, 4550, 4631, 4711, 4791,
  4871, 4967, 5064, 5160, 5256, 5352, 5448, 5544, 5641, 5737, 5849, 5961, 6073, 6185, 6297, 6410,
  6522, 6650, 6778, 6906, 7034, 7162, 7290, 7435, 7579, 7723, 7867, 8011, 8155, 8315, 8475, 8635,
  8795, 8956, 9132, 9308, 9484, 9660, 9836, 10028, 10220, 10412, 10604, 10812, 11020, 11228, 11437, 11661,
  11885, 12109, 12333, 12573, 12813, 13053, 13309, 13565, 13821, 14093, 14365, 14637, 14925, 15213, 15502, 15806,
  16110, 16414, 16734, 17054, 17390, 17726, 18062, 18414, 18766, 19134, 19502, 19886, 20270, 20670, 21070, 21486,
  21902, 22334, 22766, 23214, 23662, 24126, 24590, 25070, 25551, 26047, 26559, 27071, 27599, 28143, 28687, 29247,
};
static const double cats_vpx__vp9_matrix[4][4] = {
  {0.5, 0.5, 0.5, 0.5},
  {0.65328148243818829, 0.27059805007309856, -0.27059805007309851, -0.65328148243818829},
  {0.50000000000000011, -0.5, -0.50000000000000011, 0.49999999999999989},
  {0.27059805007309856, -0.6532814824381884, 0.65328148243818818, -0.27059805007309862},
};
static inline int cats_vpx__vp9_round(int64_t x, unsigned bits)
{
  int64_t z = x + (1 << (bits - 1)), d = 1 << bits;
  return (int)(z >= 0 ? z / d : -((-z + d - 1) / d));
}
static inline void cats_vpx__vp9_idct1(int t[4])
{
  int a = cats_vpx__vp9_round(((int64_t)t[0] + t[2]) * 11585, 14), b = cats_vpx__vp9_round(((int64_t)t[0] - t[2]) * 11585, 14);
  int c = cats_vpx__vp9_round((int64_t)t[1] * 6270 - (int64_t)t[3] * 15137, 14), d = cats_vpx__vp9_round((int64_t)t[1] * 15137 + (int64_t)t[3] * 6270, 14);
  t[0] = a + d;
  t[1] = b + c;
  t[2] = b - c;
  t[3] = a - d;
}
static inline void cats_vpx__vp9_dct_q(int q[16], int recon[16], unsigned dc_q, unsigned ac_q, unsigned depth)
{
  const uint16_t *ac = depth == 12 ? cats_vpx__vp9_ac12 : depth == 10 ? cats_vpx__vp9_ac10 : cats_vpx__vp9_ac,*dc = depth == 12 ? cats_vpx__vp9_dc12 : depth == 10 ? cats_vpx__vp9_dc10 : cats_vpx__vp9_dc;
  double tmp[16];
  for (unsigned y = 0; y < 4; y++)for (unsigned u = 0; u < 4; u++) {
      double v = 0;
      for (unsigned x = 0; x < 4; x++)v += q[y * 4 + x] * cats_vpx__vp9_matrix[u][x];
      tmp[y * 4 + u] = v;
    }
  for (unsigned v = 0; v < 4; v++)for (unsigned u = 0; u < 4; u++) {
      double z = 0;
      for (unsigned y = 0; y < 4; y++)z += tmp[y * 4 + u] * cats_vpx__vp9_matrix[v][y];
      unsigned j = v * 4 + u, step = j ? ac[ac_q] : dc[dc_q];
      q[j] = (int)round(z * 8 / step);
      recon[j] = q[j] * (int)step;
    }
  for (unsigned y = 0; y < 4; y++)cats_vpx__vp9_idct1(recon + 4 * y);
  for (unsigned x = 0; x < 4; x++) {
    int a[4];
    for (unsigned y = 0; y < 4; y++)a[y] = recon[4 * y + x];
    cats_vpx__vp9_idct1(a);
    for (unsigned y = 0; y < 4; y++)recon[4 * y + x] = cats_vpx__vp9_round(a[y], 4);
  }
}
static inline void cats_vpx__vp9_dct(int q[16], int recon[16], unsigned qi, unsigned depth)
{
  cats_vpx__vp9_dct_q(q, recon, qi, qi, depth);
}
/* Samples are native uint16_t for depth 10/12 and uint8_t for depth 8.
 * A byte-addressed allocation permits both paths to share entropy and partition logic. */
static inline unsigned cats_vpx__vp9_get(const void *p, size_t at, unsigned depth)
{
  return depth == 8 ? ((const uint8_t*)p)[at] : ((const uint16_t*)p)[at];
}
static inline void cats_vpx__vp9_store(void *p, size_t at, unsigned depth, unsigned v)
{
  if (depth == 8)((uint8_t *)p)[at] = (uint8_t)v;
  else ((uint16_t*)p)[at] = (uint16_t)v;
}
static inline unsigned cats_vpx__vp9_clip(int v, unsigned depth)
{
  int max = (1 << depth) -1;
  return (unsigned)(v < 0 ? 0 : v > max ? max : v);
}
static inline int cats_vpx__vp9_valid_depth(unsigned depth)
{
  return depth == 8 || depth == 10 || depth == 12;
}
static inline int cats_vpx__vp9_valid_samples(const void *p, size_t n, unsigned depth)
{
  if (!cats_vpx__vp9_valid_depth(depth) || !p)return 0;
  if (depth > 8) {
    const uint16_t *a = (const uint16_t*)p;
    unsigned max = (1u << depth) -1;
    for (size_t i = 0; i < n; i++)if (a[i] > max)return 0;
  }
  return 1;
}
typedef struct {
  cats_vpx__bool b;
  uint8_t *p[3],*nz[3];
  unsigned w[3], h[3], mw, mh, qi, depth, sx, sy, x0;
  cats_vpx_vp9_deltas_v1503 delta;
  int lossless;
  uint8_t *skip;
  size_t count, skipped;
} cats_vpx__vp9_tile;
static inline void cats_vpx__vp9_quant_init(cats_vpx__vp9_tile *t, unsigned q, const cats_vpx_vp9_deltas_v1503 *d)
{
  t->qi = q;
  if (d)t->delta = *d;
  t->lossless = cats_vpx__vp9_lossless(q, d);
}
static inline void cats_vpx__vp9_dct_plane(cats_vpx__vp9_tile *t, unsigned plane, int q[16], int recon[16])
{
  cats_vpx__vp9_dct_q(q, recon, cats_vpx__vp9_qclip(t->qi, plane ? t->delta.uv_dc : t->delta.y_dc), cats_vpx__vp9_qclip(t->qi, plane ? t->delta.uv_ac : 0), t->depth);
}
static inline void cats_vpx__vp9_transform(cats_vpx__vp9_tile *t, unsigned plane, unsigned x, unsigned y, int q[16])
{
  unsigned w = t->w[plane], sum = 0, n = 0;
  uint8_t *p = t->p[plane];
  if (y) {
    for (unsigned i = 0; i < 4; i++)sum += cats_vpx__vp9_get(p, (size_t)(y - 1) * w + x + i, t->depth);
    n += 4;
  }
  if (x > t->x0 * (8 >> (plane ? t->sx : 0))) {
    for (unsigned i = 0; i < 4; i++)sum += cats_vpx__vp9_get(p, (size_t)(y + i) * w + x - 1, t->depth);
    n += 4;
  }
  unsigned pred = n ? (sum + n / 2) / n : (1u << (t->depth - 1));
  for (unsigned i = 0; i < 16; i++)q[i] = (int)cats_vpx__vp9_get(p, (size_t)(y + i / 4) * w + x + i % 4, t->depth) - (int)pred;
  if (!t->lossless) {
    int recon[16];
    cats_vpx__vp9_dct_plane(t, plane, q, recon);
    for (unsigned i = 0; i < 16; i++)cats_vpx__vp9_store(p, (size_t)(y + i / 4) * w + x + i % 4, t->depth, cats_vpx__vp9_clip((int)pred + recon[i], t->depth));
  } else cats_vpx__vp9_wht(q);
}
static inline void cats_vpx__vp9_emit(cats_vpx__vp9_tile *t, unsigned plane, unsigned x, unsigned y, const int q[16], int skip)
{
  unsigned stride = t->w[plane] / 4, xx = x / 4, yy = y / 4;
  uint8_t *z = t->nz[plane];
  unsigned ctx = (xx > t->x0 * (2 >> (plane ? t->sx : 0)) ? z[(size_t)yy * stride + xx - 1] : 0) + (yy ? z[(size_t)(yy - 1) * stride + xx] : 0);
  z[(size_t)yy * stride + xx] = (uint8_t)(skip ? 0 : cats_vpx__vp9_tokens(&t->b, q, plane, ctx, &t->count, 0, t->depth));
}
static inline void cats_vpx__vp9_partition(cats_vpx__vp9_tile *t, unsigned x, unsigned y, unsigned lg)
{
  static const uint8_t pp[16][3] = {{158, 97, 94}, {93, 24, 99}, {85, 119, 44}, {62, 59, 67}, {149, 53, 53}, {94, 20, 48}, {83, 53, 24}, {52, 18, 18}, {150, 40, 39}, {78, 12, 26}, {67, 33, 11}, {24, 7, 5}, {174, 35, 49}, {68, 11, 27}, {57, 15, 9}, {12, 3, 3}};
  if (x >= t->mw || y >= t->mh)return;
  if (!lg) {
    int q[12][16], skip = 1;
    unsigned n = 0;
    static const unsigned sp[3] = {192, 128, 64};
    for (unsigned k = 0; k < 3; k++) {
      unsigned bw = 8 >> (k ? t->sx : 0), bh = 8 >> (k ? t->sy : 0);
      for (unsigned j = 0; j < bh; j += 4)for (unsigned i = 0; i < bw; i += 4)cats_vpx__vp9_transform(t, k, bw * x + i, bh * y + j, q[n++]);
    }
    for (unsigned j = 0; j < n; j++)for (unsigned i = 0; i < 16; i++)if (q[j][i])skip = 0;
    unsigned ctx = (x > t->x0 ? t->skip[(size_t)y * t->mw + x - 1] : 0) + (y ? t->skip[(size_t)(y - 1) * t->mw + x] : 0);
    t->skip[(size_t)y * t->mw + x] = (uint8_t)skip;
    t->skipped += (unsigned)skip;
    cats_vpx__bit(&t->b, pp[0][0], 0);
    cats_vpx__bit(&t->b, sp[ctx], (unsigned)skip);
    cats_vpx__bit(&t->b, 137, 0);
    cats_vpx__bit(&t->b, 144, 0); /* Y and UV DC */
    n = 0;
    for (unsigned k = 0; k < 3; k++) {
      unsigned bw = 8 >> (k ? t->sx : 0), bh = 8 >> (k ? t->sy : 0);
      for (unsigned j = 0; j < bh; j += 4)for (unsigned i = 0; i < bw; i += 4)cats_vpx__vp9_emit(t, k, bw * x + i, bh * y + j, q[n++], skip);
    }
    return;
  }
  unsigned h = 1u << (lg - 1);
  const uint8_t *p = pp[lg * 4 + 2 * (x > t->x0) + (y > 0)];
  int rows = y + h < t->mh, cols = x + h < t->mw;
  if (rows && cols) {
    cats_vpx__bit(&t->b, p[0], 1);
    cats_vpx__bit(&t->b, p[1], 1);
    cats_vpx__bit(&t->b, p[2], 1);
  } else if (cols)cats_vpx__bit(&t->b, p[1], 1);
  else if (rows)cats_vpx__bit(&t->b, p[2], 1);
  for (unsigned j = 0; j < 2; j++)for (unsigned i = 0; i < 2; i++)cats_vpx__vp9_partition(t, x + i * h, y + j * h, lg - 1);
}
/* VP9 packets ending in 110xxxxx can be mistaken for a superframe index.
 * One zero pad byte is permitted after the arithmetic coder termination. */
static inline void cats_vpx__vp9_finish(cats_vpx__bool *b)
{
  cats_vpx__finish(b);
  if (b->n && (b->p[b->n - 1] & 0xe0u) == 0xc0u)cats_vpx__byte(b, 0);
}
static inline void cats_vpx__vp9_put(uint8_t *p, unsigned *at, unsigned n, unsigned v)
{
  while (n) {
    --n;
    p[*at / 8] |= (uint8_t)(((v >> n) & 1u) << (7 - *at % 8));
    ++*at;
  }
}
static inline void cats_vpx__vp9_delta_put(uint8_t *h, unsigned *at, int v)
{
  cats_vpx__vp9_put(h, at, 1, v != 0);
  if (v) {
    cats_vpx__vp9_put(h, at, 4, (unsigned)abs(v));
    cats_vpx__vp9_put(h, at, 1, v < 0);
  }
}
static inline void cats_vpx__vp9_quant_put(uint8_t *h, unsigned *at, const cats_vpx__vp9_tile *t)
{
  cats_vpx__vp9_put(h, at, 8, t->qi);
  cats_vpx__vp9_delta_put(h, at, t->delta.y_dc);
  cats_vpx__vp9_delta_put(h, at, t->delta.uv_dc);
  cats_vpx__vp9_delta_put(h, at, t->delta.uv_ac);
}
/* VP9 uncompressed header prefix: profile 3 adds a reserved zero bit. */
static inline void cats_vpx__vp9_prefix(uint8_t *h, unsigned *at, unsigned depth, unsigned chroma, unsigned inter)
{
  unsigned profile = (depth > 8 ? 2u : 0u) + (chroma != CATS_VPX_420);
  cats_vpx__vp9_put(h, at, 2, 2);
  cats_vpx__vp9_put(h, at, 1, profile & 1);
  cats_vpx__vp9_put(h, at, 1, profile >> 1);
  if (profile == 3)cats_vpx__vp9_put(h, at, 1, 0);
  cats_vpx__vp9_put(h, at, 4, inter ? 7 : 3); /* show-existing=0, type, show=1, resilient=1 */
}
/* v1600: independent VP9 tile columns; one tile row. Each column starts
 * on a 64x64 superblock boundary. The final tile has no size prefix. */
static inline unsigned cats_vpx_vp9_max_tile_log2_v1600(unsigned width)
{
  if (!width || width > 4096)return 0;
  unsigned sb = (width + 63) / 64, n = 0;
  while ((sb >> (n + 1)) >= 4)n++;
  return n;
}
/* v1601: rows have their own arithmetic payloads but ABOVE prediction and
 * entropy contexts persist across tile rows. Only column boundaries isolate
 * left and horizontal MV neighbors. Require nonempty superblock rows. */
static inline unsigned cats_vpx_vp9_max_tile_rows_log2_v1601(unsigned height)
{
  if (!height || height > 4096)return 0;
  unsigned sb = (height + 63) / 64;
  return sb >= 4 ? 2u : sb >= 2 ? 1u : 0u;
}
static inline int cats_vpx__vp9_grid_valid_v1601(unsigned width, unsigned height, unsigned cols, unsigned rows)
{
  return width && width <= 4096 && height && height <= 4096 && cols <= cats_vpx_vp9_max_tile_log2_v1600(width) && rows <= cats_vpx_vp9_max_tile_rows_log2_v1601(height);
}
/* Internal layout: low 3 bits log2(columns), remaining bits log2(rows).
 * Public APIs validate each axis before packing; v1600 selects rows=0. */
static inline int cats_vpx__vp9_layout_valid_v1601(unsigned width, unsigned height, unsigned layout)
{
  return cats_vpx__vp9_grid_valid_v1601(width, height, layout & 7u, layout >> 3);
}
static inline void cats_vpx__vp9_tile_header_v1601(uint8_t *h, unsigned *at, unsigned width, unsigned layout)
{
  unsigned max = cats_vpx_vp9_max_tile_log2_v1600(width), cols = layout & 7u, rows = layout >> 3;
  for (unsigned i = 0; i < max; i++) {
    cats_vpx__vp9_put(h, at, 1, i < cols);
    if (i == cols)break;
  }
  cats_vpx__vp9_put(h, at, 1, rows != 0);
  if (rows)cats_vpx__vp9_put(h, at, 1, rows == 2);
}
static inline int cats_vpx__vp9_tile_append_v1600(cats_vpx__bool *payload, cats_vpx__bool *tile, int last)
{
  if (tile->bad || !tile->n || tile->n > UINT32_MAX || payload->n > SIZE_MAX - 4 || tile->n > SIZE_MAX - payload->n - 4)return -2;
  if (last && !payload->n) {
    *payload = *tile;
    tile->p = NULL;
    tile->n = tile->cap = 0;
    return 0;
  }
  size_t need = payload->n + tile->n + (last ? 0 : 4);
  if (need > payload->cap) {
    size_t cap = need;
    if (payload->cap <= SIZE_MAX / 2 && cap < payload->cap * 2)cap = payload->cap * 2;
    uint8_t *p = (uint8_t*)realloc(payload->p, cap);
    if (!p)return -2;
    payload->p = p;
    payload->cap = cap;
  }
  if (!last)for (unsigned j = 0; j < 4; j++)payload->p[payload->n++] = (uint8_t)(tile->n >> (24 - 8 * j));
  memcpy(payload->p + payload->n, tile->p, tile->n);
  payload->n += tile->n;
  /* Reuse allocated arithmetic buffer, reset coder state, not pixel maps. */
  tile->n = 0;
  tile->low = 0;
  tile->range = 255;
  tile->count = 24;
  return 0;
}
/* v1607: VP9 8.8 loop filtering for the native 8x8 prediction/4x4
 * transform subset. No ref/mode deltas or segmentation. */
static inline int cats_vpx__lf_clamp_v1607(int x, int lo, int hi)
{
  return x < lo ? lo : x > hi ? hi : x;
}
static inline int cats_vpx__lf_floor_v1607(int x, unsigned shift)
{
  int d = 1 << shift;
  return x >= 0 ? x / d : -((-x + d - 1) / d);
}
static inline void cats_vpx__lf_edge_v1607(uint8_t *buf, size_t pos, size_t step, unsigned depth, int lim, int blim, int hevlim, int wide)
{
  int a[8], b[6], scale = 1 << (depth - 8), half = 1 << (depth - 1);
  for (unsigned j = 0; j < 4; j++) {
    a[3 - j] = (int)cats_vpx__vp9_get(buf, pos - (j + 1) * step, depth);
    a[4 + j] = (int)cats_vpx__vp9_get(buf, pos + j * step, depth);
  }
  for (unsigned j = 0; j < 3; j++)if (abs(a[j] - a[j + 1]) > lim || abs(a[4 + j] - a[5 + j]) > lim)return;
  if (2 * abs(a[3] - a[4]) + abs(a[2] - a[5]) / 2 > blim)return;
  if (wide) {
    for (unsigned j = 0; j < 3; j++)if (abs(a[j] - a[3]) > scale || abs(a[5 + j] - a[4]) > scale) {
        wide = 0;
        break;
      }
  }
  if (wide) {
    for (int i = 1; i <= 6; i++) {
      int sum = a[i];
      for (int j = -3; j <= 3; j++)sum += a[cats_vpx__lf_clamp_v1607(i + j, 0, 7)];
      b[i - 1] = (sum + 4) / 8;
    }
    for (unsigned j = 0; j < 6; j++)cats_vpx__vp9_store(buf, pos - 3 * step + j * step, depth, (unsigned)b[j]);
  } else {
    int hev = abs(a[2] - a[3]) > hevlim || abs(a[5] - a[4]) > hevlim;
    int f = hev ? cats_vpx__lf_clamp_v1607(a[2] - a[5], -half, half - 1) : 0;
    f = cats_vpx__lf_clamp_v1607(f + 3 * (a[4] - a[3]), -half, half - 1);
    int f1 = cats_vpx__lf_floor_v1607(cats_vpx__lf_clamp_v1607(f + 4, -half, half - 1), 3), f2 = cats_vpx__lf_floor_v1607(cats_vpx__lf_clamp_v1607(f + 3, -half, half - 1), 3);
    cats_vpx__vp9_store(buf, pos, depth, cats_vpx__vp9_clip(a[4] - f1, depth));
    cats_vpx__vp9_store(buf, pos - step, depth, cats_vpx__vp9_clip(a[3] + f2, depth));
    if (!hev) {
      int g = cats_vpx__lf_floor_v1607(f1 + 1, 1);
      cats_vpx__vp9_store(buf, pos + step, depth, cats_vpx__vp9_clip(a[5] - g, depth));
      cats_vpx__vp9_store(buf, pos - 2 * step, depth, cats_vpx__vp9_clip(a[2] + g, depth));
    }
  }
}
/* Identical interior limit at a fixed level implies identical filter output. */
static inline unsigned cats_vpx__lf_limit_v1609(unsigned level, unsigned sharp)
{
  unsigned lim = level >> (sharp > 4 ? 2 : sharp ? 1 : 0);
  if (sharp && lim > 9 - sharp)lim = 9 - sharp;
  return lim ? lim : 1;
}
static inline void cats_vpx__lf_plane_v1607(uint8_t *buf, unsigned w, unsigned h, const cats_vpx__vp9_tile *t, unsigned plane, int inter, unsigned lf)
{
  unsigned lvl = lf >> 4, sharp = (lf >> 1) & 7u;
  if (!lvl || t->lossless)return;
  unsigned sx = plane ? t->sx : 0, sy = plane ? t->sy : 0, bw = 64 >> sx, bh = 64 >> sy;
  int lim = (int)cats_vpx__lf_limit_v1609(lvl, sharp);
  int scale = 1 << (t->depth - 8), blim = (2 * ((int)lvl+2)+lim)*scale, hevlim=(int)(lvl>>4) * scale;
  lim *= scale;
  for (unsigned by = 0; by < h; by += bh)for (unsigned bx = 0; bx < w; bx += bw)for (unsigned pass = 0; pass < 2; pass++) {
        unsigned ne = pass ? bh : bw, ns = pass ? bw : bh;
        for (unsigned edge = 0; edge < ne; edge += 4)for (unsigned i = 0; i < ns; i++) {
            unsigned x = bx + (pass ? i : edge), y = by + (pass ? edge : i), at = pass ? y : x;
            if (x >= w || y >= h || !at)continue;
            unsigned mx = ((x << sx)>>3)&~sx, my=((y<<sy) >> 3) & ~sy;
            if ((at & 7u) && (pass && sx && (t->mw & 1u) && mx + 2 >= t->mw))continue;
            if (inter && (at & 7u) && t->skip[(size_t)my * t->mw + mx])continue;
            cats_vpx__lf_edge_v1607(buf, (size_t)y * w + x, pass ? w : 1, t->depth, lim, blim, hevlim, (at & 31u) == 0);
          }
      }
}
/* v1608: adaptive frame-level filter. All candidates have the same
 * syntax length. Search exact visible-sample SSE, ties favor lower level.
 * One scratch plane; no second motion search or coefficient coding.
 * Internal option: bit 16 = adaptive; bits 10..15 = step. */
#define CATS_VPX__LF_AUTO_V1608 65536u
static inline int cats_vpx__lf_select_v1608(const cats_vpx__vp9_tile *t, const uint8_t *const src[3], uint8_t *const base[3], const unsigned vw[3], const unsigned vh[3], int inter, unsigned *lf)
{
  if (!(*lf & CATS_VPX__LF_AUTO_V1608))return 0;
  if (t->lossless) {
    *lf = 0;
    return 0;
  }
  unsigned max = (*lf >> 4) & 63u, step = (*lf >> 10) & 63u, sharp = (*lf >> 1) & 7u, sb = t->depth == 8 ? 1 : 2;
  if (!max || !step) {
    *lf = 0;
    return 0;
  }
  size_t cap = 0;
  for (unsigned k = 0; k < 3; k++) {
    size_t n = (size_t)t->w[k] * t->h[k] * sb;
    if (n > cap)cap = n;
  }
  uint8_t *work = (uint8_t*)malloc(cap);
  if (!work)return -2;
  /* v1609: optional sharpness mask in bits 17..24. The old fixed-sharpness
   * path is the singleton mask. At a fixed level, equal interior limits
   * imply identical blim/hevlim and reconstruction; keep the first.
   * The SSE is additive and nonnegative, so a losing prefix cannot win.
   * Enumeration order (level,sharpness) implements deterministic ties. */
  unsigned mask = (*lf >> 17) & 255u;
  if (!mask)mask = 1u << sharp;
  uint64_t best = UINT64_MAX;
  unsigned chosen = 0;
  for (unsigned level = 0;;) {
    uint64_t seen = 0;
    for (unsigned sh = 0; sh < 8; sh++) {
      if (level && !(mask & (1u << sh)))continue;
      if (level) {
        unsigned lim = cats_vpx__lf_limit_v1609(level, sh);
        uint64_t bit = UINT64_C(1) << (lim - 1);
        if (seen & bit)continue;
        seen |= bit;
      }
      unsigned cand = level ? ((level << 4) | (sh << 1)) : 0;
      uint64_t sum = 0;
      for (unsigned k = 0; k < 3 && sum < best; k++) {
        const uint8_t *plane = base[k];
        if (cand) {
          size_t n = (size_t)t->w[k] * t->h[k] * sb;
          memcpy(work, base[k], n);
          cats_vpx__lf_plane_v1607(work, t->w[k], t->h[k], t, k, inter, cand);
          plane = work;
        }
        for (unsigned y = 0; y < vh[k] && sum < best; y++)for (unsigned x = 0; x < vw[k]; x++) {
            int d = (int)cats_vpx__vp9_get(src[k], (size_t)y * vw[k] + x, t->depth) - (int)cats_vpx__vp9_get(plane, (size_t)y * t->w[k] + x, t->depth);
            sum += (uint64_t)(d * d);
          }
      }
      if (sum < best) {
        best = sum;
        chosen = cand;
      }
      if (!level || !best)break;
    }
    if (level == max || !best)break;
    level = step > max - level ? max : level + step;
  }
  free(work);
  *lf = chosen;
  return 0;
}
/* Profiles 0–3, quant_index=0 is lossless. */
static inline int cats_vpx__vp9_key_format_lf_v1607(const void *yuv, size_t samples, const cats_vpx_config *c, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_stats *stats, void *reconstructed, const cats_vpx_vp9_deltas_v1503 *delta, unsigned layout, unsigned lf)
{
  if (!yuv || !c || !out || !bytes || c->quant_index > 255 || !cats_vpx__vp9_valid_depth(depth) || !cats_vpx__vp9_delta_valid(delta))return -1;
  size_t fs = cats_vpx_vp9_frame_samples(c->width, c->height, chroma);
  if (!fs || samples != fs || !cats_vpx__vp9_layout_valid_v1601(c->width, c->height, layout))return -1;
  unsigned sb = depth == 8 ? 1 : 2;
  uint8_t *recon = (uint8_t*)reconstructed;
  cats_vpx__vp9_tile t;
  memset(&t, 0, sizeof(t));
  t.b.range = 255;
  t.b.count = 24;
  t.mw = (c->width + 7) / 8;
  t.mh = (c->height + 7) / 8;
  cats_vpx__vp9_quant_init(&t, c->quant_index, delta);
  t.depth = depth;
  t.sx = cats_vpx__sx(chroma);
  t.sy = cats_vpx__sy(chroma);
  const uint8_t *src = (const uint8_t*)yuv;
  int rc = -2;
  cats_vpx__bool hdr = {NULL, 0, 0, 0, 255, 24, 0}, payload = {NULL, 0, 0, 0, 0, 0, 0};
  unsigned lc = layout & 7u, lr = layout >> 3, cols = 1u << lc, rows = 1u << lr, sbs = (t.mw + 7) / 8, sbr = (t.mh + 7) / 8;
  t.skip = (uint8_t*)calloc((size_t)t.mw * t.mh, 1);
  if (!t.skip)goto done;
  for (unsigned k = 0; k < 3; k++) {
    unsigned sx = k ? t.sx : 0, sy = k ? t.sy : 0, w = cats_vpx__plane_size(c->width, sx), h = cats_vpx__plane_size(c->height, sy);
    t.w[k] = t.mw * (8 >> sx);
    t.h[k] = t.mh * (8 >> sy);
    t.p[k] = (uint8_t*)malloc((size_t)t.w[k] * t.h[k] * sb);
    t.nz[k] = (uint8_t*)calloc((size_t)t.w[k] / 4 * (t.h[k] / 4), 1);
    if (!t.p[k] || !t.nz[k])goto done;
    for (unsigned y = 0; y < t.h[k]; y++)for (unsigned x = 0; x < t.w[k]; x++)cats_vpx__vp9_store(t.p[k], (size_t)y * t.w[k] + x, depth, cats_vpx__vp9_get(src, (size_t)(y < h ? y : h - 1) * w + (x < w ? x : w - 1), depth));
    src += (size_t)w * h * sb;
  }
  cats_vpx__bit(&hdr, 128, 0); /* boolean marker */
  if (!t.lossless)cats_vpx__lit(&hdr, 2, 0); /* only 4x4 transforms */
  cats_vpx__bit(&hdr, 128, 0); /* no coefficient probability changes */
  for (unsigned j = 0; j < 3; j++)cats_vpx__bit(&hdr, 252, 0);
  cats_vpx__finish(&hdr);
  for (unsigned row = 0; row < rows; row++)for (unsigned col = 0; col < cols; col++) {
      t.x0 = 8 * ((col * sbs) >> lc);
      unsigned end = 8 * (((col + 1) * sbs) >> lc), y0 = 8 * ((row * sbr) >> lr), yend = 8 * (((row + 1) * sbr) >> lr);
      if (yend > t.mh)yend = t.mh;
      cats_vpx__bit(&t.b, 128, 0);
      for (unsigned y = y0; y < yend; y += 8)for (unsigned x = t.x0; x < end; x += 8)cats_vpx__vp9_partition(&t, x, y, 3);
      cats_vpx__vp9_finish(&t.b);
      if (cats_vpx__vp9_tile_append_v1600(&payload, &t.b, row + 1 == rows && col + 1 == cols))goto done;
    }
  if (hdr.bad || hdr.n > 65535 || payload.n > SIZE_MAX - hdr.n - 32)goto done;
  if (lf & CATS_VPX__LF_AUTO_V1608) {
    const uint8_t *planes[3],*cur = (const uint8_t*)yuv;
    unsigned vw[3], vh[3];
    for (unsigned k = 0; k < 3; k++) {
      vw[k] = cats_vpx__plane_size(c->width, k ? t.sx : 0);
      vh[k] = cats_vpx__plane_size(c->height, k ? t.sy : 0);
      planes[k] = cur;
      cur += (size_t)vw[k] * vh[k] * sb;
    }
    if (cats_vpx__lf_select_v1608(&t, planes, t.p, vw, vh, 0, &lf))goto done;
  }
  {
    uint8_t h[32] = {0};
    unsigned at = 0;
    cats_vpx__vp9_prefix(h, &at, depth, chroma, 0);
    cats_vpx__vp9_put(h, &at, 24, 0x498342);
    if (depth > 8)cats_vpx__vp9_put(h, &at, 1, depth == 12);
    if (chroma == CATS_VPX_GBR) { /* RGB implies full range and no subsampling; only reserved zero follows. */
      cats_vpx__vp9_put(h, &at, 3, 7);
      cats_vpx__vp9_put(h, &at, 1, 0);
    } else {
      cats_vpx__vp9_put(h, &at, 4, 2); /* BT.601 studio range */
      if (chroma != CATS_VPX_420) {
        cats_vpx__vp9_put(h, &at, 1, t.sx);
        cats_vpx__vp9_put(h, &at, 1, t.sy);
        cats_vpx__vp9_put(h, &at, 1, 0);
      }
    }
    cats_vpx__vp9_put(h, &at, 16, c->width - 1);
    cats_vpx__vp9_put(h, &at, 16, c->height - 1);
    cats_vpx__vp9_put(h, &at, 1, 0); /* same render size */
    cats_vpx__vp9_put(h, &at, 2, 0);
    cats_vpx__vp9_put(h, &at, 10, t.lossless ? 0 : lf); /* frame-level loop filter */
    cats_vpx__vp9_quant_put(h, &at, &t);
    cats_vpx__vp9_put(h, &at, 1, 0); /* no segmentation */
    cats_vpx__vp9_tile_header_v1601(h, &at, c->width, layout);
    cats_vpx__vp9_put(h, &at, 16, (unsigned)hdr.n);
    size_t hn = (at + 7) / 8, n = hn + hdr.n + payload.n;
    uint8_t *p = (uint8_t*)malloc(n);
    if (!p)goto done;
    memcpy(p, h, hn);
    memcpy(p + hn, hdr.p, hdr.n);
    memcpy(p + hn + hdr.n, payload.p, payload.n);
    if (recon) {
      for (unsigned k = 0; k < 3; k++) {
        cats_vpx__lf_plane_v1607(t.p[k], t.w[k], t.h[k], &t, k, 0, lf);
        unsigned w = cats_vpx__plane_size(c->width, k ? t.sx : 0), hg = cats_vpx__plane_size(c->height, k ? t.sy : 0);
        for (unsigned y = 0; y < hg; y++) {
          memcpy(recon, t.p[k] + (size_t)y * t.w[k]*sb, (size_t)w * sb);
          recon += (size_t)w * sb;
        }
      }
    }
    *out = p;
    *bytes = n;
    if (stats) {
      cats_vpx_stats s = {1, n, t.count, 1, 0, t.skipped};
      *stats = s;
    }
    rc = 0;
  }
done: for (unsigned k = 0; k < 3; k++) {
    free(t.p[k]);
    free(t.nz[k]);
  }
  free(t.skip);
  free(hdr.p);
  free(t.b.p);
  free(payload.p);
  return rc;
}
static inline int cats_vpx__vp9_key_format_tiles_q(const void *yuv, size_t samples, const cats_vpx_config *c, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_stats *stats, void *reconstructed, const cats_vpx_vp9_deltas_v1503 *delta, unsigned layout)
{
  return cats_vpx__vp9_key_format_lf_v1607(yuv, samples, c, depth, chroma, out, bytes, stats, reconstructed, delta, layout, 0);
}
static inline int cats_vpx__vp9_key_format_q(const void *yuv, size_t samples, const cats_vpx_config *c, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_stats *stats, void *reconstructed, const cats_vpx_vp9_deltas_v1503 *delta)
{
  return cats_vpx__vp9_key_format_tiles_q(yuv, samples, c, depth, chroma, out, bytes, stats, reconstructed, delta, 0);
}
static inline int cats_vpx__vp9_key_format(const void *yuv, size_t samples, const cats_vpx_config *c, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_stats *stats, void *reconstructed)
{
  return cats_vpx__vp9_key_format_q(yuv, samples, c, depth, chroma, out, bytes, stats, reconstructed, NULL);
}
static inline int cats_vpx__vp9_key_depth(const void *yuv, size_t samples, const cats_vpx_config *c, unsigned depth, uint8_t **out, size_t *bytes, cats_vpx_stats *stats, void *reconstructed)
{
  return cats_vpx__vp9_key_format(yuv, samples, c, depth, CATS_VPX_420, out, bytes, stats, reconstructed);
}
static inline int cats_vpx_encode_vp9_format_frame(const void *yuv, size_t samples, const cats_vpx_config *c, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_stats *stats)
{
  if (!c || !cats_vpx_vp9_frame_samples(c->width, c->height, chroma) || samples != cats_vpx_vp9_frame_samples(c->width, c->height, chroma) || !cats_vpx__vp9_valid_samples(yuv, samples, depth))return -1;
  return cats_vpx__vp9_key_format(yuv, samples, c, depth, chroma, out, bytes, stats, NULL);
}
static inline int cats_vpx__vp9_key(const uint8_t *yuv, size_t samples, const cats_vpx_config *c, uint8_t **out, size_t *bytes, cats_vpx_stats *stats, uint8_t *recon)
{
  return cats_vpx__vp9_key_depth(yuv, samples, c, 8, out, bytes, stats, recon);
}
static inline int cats_vpx_encode_vp9_highbd_frame(const uint16_t *yuv, size_t samples, const cats_vpx_config *c, unsigned depth, uint8_t **out, size_t *bytes, cats_vpx_stats *stats)
{
  if (!c || (depth != 10 && depth != 12) || samples != cats_vpx_frame_samples(c->width, c->height) || !cats_vpx__vp9_valid_samples(yuv, samples, depth))return -1;
  return cats_vpx__vp9_key_depth(yuv, samples, c, depth, out, bytes, stats, NULL);
}
static inline int cats_vpx_encode_vp9_frame(const uint8_t *yuv, size_t samples, const cats_vpx_config *c, uint8_t **out, size_t *bytes, cats_vpx_stats *stats)
{
  return cats_vpx__vp9_key(yuv, samples, c, out, bytes, stats, NULL);
}
static inline int cats_vpx_encode_vp9_ivf_repeat(const uint8_t *yuv, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, uint8_t **out, size_t *bytes, cats_vpx_stats *stats)
{
  if (!yuv || !c || !out || !bytes || !frames || frames > UINT32_MAX || !fps_num || !fps_den || !key_interval || c->quant_index > 255)return -1;
  size_t fs = cats_vpx_frame_samples(c->width, c->height);
  if (!fs || frames > SIZE_MAX / fs || samples != fs * frames)return -1;
  size_t len = 32;
  uint8_t *p = (uint8_t*)calloc(32, 1);
  cats_vpx_stats st = {frames, 0, 0, 0, 0, 0};
  if (!p)return -2;
  memcpy(p, "DKIF", 4);
  cats_vpx__le(p + 6, 32, 2);
  memcpy(p + 8, "VP90", 4);
  cats_vpx__le(p + 12, c->width, 2);
  cats_vpx__le(p + 14, c->height, 2);
  cats_vpx__le(p + 16, fps_num, 4);
  cats_vpx__le(p + 20, fps_den, 4);
  cats_vpx__le(p + 24, frames, 4);
  for (size_t i = 0; i < frames; i++) {
    uint8_t *f = NULL;
    size_t n = 0;
    cats_vpx_stats s;
    int rc = 0;
    if (i % key_interval && memcmp(yuv + i * fs, yuv + (i - 1) * fs, fs) == 0) {
      f = (uint8_t*)malloc(1); /* show_existing_frame, reference 0 */
      if (!f) {
        free(p);
        return -2;
      }
      f[0] = 0x88;
      n = 1;
      st.inter_frames++;
    } else {
      rc = cats_vpx_encode_vp9_frame(yuv + i * fs, fs, c, &f, &n, &s);
      if (rc) {
        free(p);
        return rc;
      }
      st.key_frames++;
      st.nonzero_coefficients += s.nonzero_coefficients;
      st.skipped_macroblocks += s.skipped_macroblocks;
    }
    if (n > UINT32_MAX || len > SIZE_MAX - 12 || n > SIZE_MAX - 12 - len) {
      free(f);
      free(p);
      return -2;
    }
    uint8_t *np = (uint8_t*)realloc(p, len + 12 + n);
    if (!np) {
      free(f);
      free(p);
      return -2;
    }
    p = np;
    cats_vpx__le(p + len, n, 4);
    cats_vpx__le(p + len + 4, i, 8);
    memcpy(p + len + 12, f, n);
    len += 12 + n;
    free(f);
  }
  st.bytes = len;
  *out = p;
  *bytes = len;
  if (stats) * stats = st;
  return 0;
}
static inline int cats_vpx_encode_vp9_ivf(const uint8_t *yuv, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, uint8_t **out, size_t *bytes, cats_vpx_stats *stats)
{
  return cats_vpx_encode_vp9_ivf_repeat(yuv, samples, frames, c, fps_num, fps_den, 1, out, bytes, stats);
}
static inline int cats_vpx_encode_vp9_webm(const uint8_t *yuv, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, uint8_t **out, size_t *bytes, cats_vpx_stats *stats)
{
  if (!out || !bytes || !fps_num || !fps_den || fps_num > 1000000 || fps_den > 1000000 || (uint64_t)fps_num > 1000 * (uint64_t)fps_den)return -1;
  uint8_t *ivf = NULL;
  size_t ivfn = 0;
  cats_vpx_stats st;
  int rc = cats_vpx_encode_vp9_ivf_repeat(yuv, samples, frames, c, fps_num, fps_den, key_interval, &ivf, &ivfn, &st);
  if (rc)return rc;
  rc = cats_vpx__webm_from_ivf(ivf, ivfn, frames, c, fps_num, fps_den, 1, out, bytes, &st);
  if (!rc && stats) * stats = st;
  return rc;
}
/* v1400: VP9 Profile 0, actual inter frames with LAST reference and 4x4
 * residual transforms. Legacy motion uses even luma pixels; v1443 adds
 * opt-in quarter-luma motion with fixed bilinear fractional prediction.
 * v1444 adds eighth-luma MV and fixed/switchable 16-phase filters.
 * All blocks are 8x8, optional tile grid (v1601), no loop filter. Error resilient frames
 * reset probability and MV history. */
typedef struct {
  cats_vpx_stats base;
  size_t motion_blocks, residual_blocks, zero_motion_blocks;
} cats_vpx_vp9_ip_stats;
typedef struct {
  int x, y;
  unsigned mode;
} cats_vpx__vp9_mv;
typedef struct {
  cats_vpx__vp9_tile t;
  const uint8_t *src[3],*ref[3];
  uint8_t *recon[3];
  unsigned visible_w[3], visible_h[3], range, qpel, filter, switchable;
  uint8_t *filters;
  cats_vpx__vp9_mv *mv;
  size_t motion_blocks, residual_blocks, zero_motion_blocks;
} cats_vpx__vp9_ip;
static inline unsigned cats_vpx__vp9_clamp_coord(int x, unsigned n)
{
  return x < 0 ? 0u : (unsigned)x >= n ? n - 1 : (unsigned)x;
}
static inline unsigned cats_vpx__vp9_sample(const uint8_t *p, unsigned w, unsigned h, int x, int y, unsigned depth)
{
  return cats_vpx__vp9_get(p, (size_t)cats_vpx__vp9_clamp_coord(y, h) * w + cats_vpx__vp9_clamp_coord(x, w), depth);
}
/* Magnitudes in eighth-pixel units; high precision bit coded when allowed.
 * VP9 v0.7 mv_fr_tree, mv_class0_fr and mv_fr default probabilities. */
static inline void cats_vpx__vp9_mv_fr(cats_vpx__bool *b, unsigned f, unsigned p0, unsigned p1, unsigned p2)
{
  cats_vpx__bit(b, p0, f != 0);
  if (f) {
    cats_vpx__bit(b, p1, f != 1);
    if (f >= 2)cats_vpx__bit(b, p2, f == 3);
  }
}
static inline void cats_vpx__vp9_mv_component_hp(cats_vpx__bool *b, int v, unsigned comp, unsigned hp)
{
  static const unsigned cp[2][4] = {{224, 144, 192, 168}, {216, 128, 176, 160}};
  static const unsigned bp[10] = {136, 140, 148, 160, 176, 192, 224, 234, 234, 240};
  unsigned a = (unsigned)(v < 0 ? -v : v), cls = 0, z = a - 1u;
  while (cls < 9 && z >= (16u << cls))cls++;
  cats_vpx__bit(b, 128, v < 0);
  cats_vpx__bit(b, cp[comp][0], cls != 0);
  if (!cls) {
    unsigned d = z >> 3;
    cats_vpx__bit(b, comp ? 208 : 216, d);
    cats_vpx__vp9_mv_fr(b, (z >> 1) & 3, d ? 96 : 128, d ? 112 : 128, 64);
    if (hp)cats_vpx__bit(b, 160, z & 1);
    return;
  }
  /* Magnitudes are bounded by search<=16, differences<=32 (class<=4). */
  cats_vpx__bit(b, cp[comp][1], cls != 1);
  if (cls >= 2) {
    cats_vpx__bit(b, cp[comp][2], cls >= 4);
    if (cls < 4)cats_vpx__bit(b, cp[comp][3], cls == 3);
    else {
      cats_vpx__bit(b, comp ? 176 : 192, 0);
      cats_vpx__bit(b, 176, 0);
    }
  }
  z -= 8u << cls;
  for (unsigned j = 0; j < cls; j++)cats_vpx__bit(b, bp[j], (z >> (3 + j)) & 1u);
  cats_vpx__vp9_mv_fr(b, (z >> 1) & 3, 64, 96, 64);
  if (hp)cats_vpx__bit(b, 128, z & 1);
}
static inline void cats_vpx__vp9_mv_diff_hp(cats_vpx__bool *b, int dx, int dy, unsigned hp)
{
  cats_vpx__bit(b, 32, dx || dy);
  if (!dx && !dy)return;
  cats_vpx__bit(b, 64, dy != 0);
  if (dy)cats_vpx__bit(b, 96, dx != 0);
  if (dy)cats_vpx__vp9_mv_component_hp(b, dy, 0, hp);
  if (dx)cats_vpx__vp9_mv_component_hp(b, dx, 1, hp);
}
static inline void cats_vpx__vp9_mv_diff(cats_vpx__bool *b, int dx, int dy)
{
  cats_vpx__vp9_mv_diff_hp(b, 2 * dx, 2 * dy, 0);
}
/* Fixed BILINEAR interpolation: two separately rounded 1-D passes.
 * Coordinates are eighth-plane-sample units. VP9 uses 16 phase filters;
 * these even phases are exactly the weights below. */
static inline unsigned cats_vpx__vp9_bilinear(const uint8_t *p, unsigned w, unsigned h, int x, int y, int dx, int dy, unsigned depth)
{
  int ix = cats_vpx__floor8(dx), iy = cats_vpx__floor8(dy), fx = dx - 8 * ix, fy = dy - 8 * iy;
  x += ix;
  y += iy;
  unsigned a = cats_vpx__vp9_sample(p, w, h, x, y, depth);
  if (!fx && !fy)return a;
  unsigned b = fx ? cats_vpx__vp9_sample(p, w, h, x + 1, y, depth) : a;
  unsigned top = (a * (8 - fx) + b * fx + 4) >> 3;
  if (!fy)return top;
  a = cats_vpx__vp9_sample(p, w, h, x, y + 1, depth);
  b = fx ? cats_vpx__vp9_sample(p, w, h, x + 1, y + 1, depth) : a;
  unsigned bot = (a * (8 - fx) + b * fx + 4) >> 3;
  return (top * (8 - fy) + bot * fy + 4) >> 3;
}
/* VP9 v0.7 normative subpel filters, regular / smooth / sharp. */
static const int16_t cats_vpx__vp9_taps[3][16][8] = {
  {{0, 0, 0, 128, 0, 0, 0, 0}, {0, 1, -5, 126, 8, -3, 1, 0}, {-1, 3, -10, 122, 18, -6, 2, 0}, {-1, 4, -13, 118, 27, -9, 3, -1}, {-1, 4, -16, 112, 37, -11, 4, -1}, {-1, 5, -18, 105, 48, -14, 4, -1}, {-1, 5, -19, 97, 58, -16, 5, -1}, {-1, 6, -19, 88, 68, -18, 5, -1}, {-1, 6, -19, 78, 78, -19, 6, -1}, {-1, 5, -18, 68, 88, -19, 6, -1}, {-1, 5, -16, 58, 97, -19, 5, -1}, {-1, 4, -14, 48, 105, -18, 5, -1}, {-1, 4, -11, 37, 112, -16, 4, -1}, {-1, 3, -9, 27, 118, -13, 4, -1}, {0, 2, -6, 18, 122, -10, 3, -1}, {0, 1, -3, 8, 126, -5, 1, 0}},
  {{0, 0, 0, 128, 0, 0, 0, 0}, {-3, -1, 32, 64, 38, 1, -3, 0}, {-2, -2, 29, 63, 41, 2, -3, 0}, {-2, -2, 26, 63, 43, 4, -4, 0}, {-2, -3, 24, 62, 46, 5, -4, 0}, {-2, -3, 21, 60, 49, 7, -4, 0}, {-1, -4, 18, 59, 51, 9, -4, 0}, {-1, -4, 16, 57, 53, 12, -4, -1}, {-1, -4, 14, 55, 55, 14, -4, -1}, {-1, -4, 12, 53, 57, 16, -4, -1}, {0, -4, 9, 51, 59, 18, -4, -1}, {0, -4, 7, 49, 60, 21, -3, -2}, {0, -4, 5, 46, 62, 24, -3, -2}, {0, -4, 4, 43, 63, 26, -2, -2}, {0, -3, 2, 41, 63, 29, -2, -2}, {0, -3, 1, 38, 64, 32, -1, -3}},
  {{0, 0, 0, 128, 0, 0, 0, 0}, {-1, 3, -7, 127, 8, -3, 1, 0}, {-2, 5, -13, 125, 17, -6, 3, -1}, {-3, 7, -17, 121, 27, -10, 5, -2}, {-4, 9, -20, 115, 37, -13, 6, -2}, {-4, 10, -23, 108, 48, -16, 8, -3}, {-4, 10, -24, 100, 59, -19, 9, -3}, {-4, 11, -24, 90, 70, -21, 10, -4}, {-4, 11, -23, 80, 80, -23, 11, -4}, {-4, 10, -21, 70, 90, -24, 11, -4}, {-3, 9, -19, 59, 100, -24, 10, -4}, {-3, 8, -16, 48, 108, -23, 10, -4}, {-2, 6, -13, 37, 115, -20, 9, -4}, {-2, 5, -10, 27, 121, -17, 7, -3}, {-1, 3, -6, 17, 125, -13, 5, -2}, {0, 1, -3, 8, 127, -7, 3, -1}}
};
static inline int cats_vpx__vp9_floor16(int v)
{
  return v >= 0 ? v / 16 : -((-v + 15) / 16);
}
static inline int cats_vpx__vp9_round7(int v)
{
  v += 64;
  return v >= 0 ? v / 128 : -((-v + 127) / 128);
}
static inline unsigned cats_vpx__vp9_filter16(const uint8_t *p, unsigned w, unsigned h, int x, int y, int dx, int dy, unsigned depth, unsigned filter)
{
  int ix = cats_vpx__vp9_floor16(dx), iy = cats_vpx__vp9_floor16(dy), fx = dx - 16 * ix, fy = dy - 16 * iy;
  x += ix;
  y += iy;
  if (!fx && !fy)return cats_vpx__vp9_sample(p, w, h, x, y, depth);
  if (filter == 3) {
    unsigned a = cats_vpx__vp9_sample(p, w, h, x, y, depth), b = cats_vpx__vp9_sample(p, w, h, x + 1, y, depth);
    unsigned top = (a * (16 - fx) + b * fx + 8) >> 4;
    if (!fy)return top;
    a = cats_vpx__vp9_sample(p, w, h, x, y + 1, depth);
    b = cats_vpx__vp9_sample(p, w, h, x + 1, y + 1, depth);
    unsigned bot = (a * (16 - fx) + b * fx + 8) >> 4;
    return (top * (16 - fy) + bot * fy + 8) >> 4;
  }
  int sum = 0;
  for (int j = 0; j < 8; j++) {
    int wy = cats_vpx__vp9_taps[filter][fy][j];
    if (!wy)continue;
    int hsum = 0;
    if (!fx)hsum = (int)cats_vpx__vp9_sample(p, w, h, x, y + j - 3, depth) * 128;
    else for (int i = 0; i < 8; i++) {
        int wx = cats_vpx__vp9_taps[filter][fx][i];
        if (wx)hsum += wx * (int)cats_vpx__vp9_sample(p, w, h, x + i - 3, y + j - 3, depth);
      }
    sum += wy * (int)cats_vpx__vp9_clip(cats_vpx__vp9_round7(hsum), depth);
  }
  return cats_vpx__vp9_clip(cats_vpx__vp9_round7(sum), depth);
}
static inline unsigned cats_vpx__vp9_ip_pred(const cats_vpx__vp9_ip *a, unsigned k, int x, int y, int dx, int dy)
{
  unsigned w = a->visible_w[k], h = a->visible_h[k], sx = k ? a->t.sx : 0, sy = k ? a->t.sy : 0;
  if (a->qpel == 2)return cats_vpx__vp9_filter16(a->ref[k], w, h, x, y, dx * (2 >> sx), dy * (2 >> sy), a->t.depth, a->filter);
  if (a->qpel)return cats_vpx__vp9_bilinear(a->ref[k], w, h, x, y, dx * (2 >> sx), dy * (2 >> sy), a->t.depth);
  return cats_vpx__vp9_sample(a->ref[k], w, h, x + dx / (1 << sx), y + dy / (1 << sy), a->t.depth);
}
static inline unsigned cats_vpx__vp9_sad(const cats_vpx__vp9_ip *a, unsigned x, unsigned y, int dx, int dy)
{
  unsigned sum = 0;
  for (unsigned k = 0; k < 3; k++) {
    unsigned sx = k ? a->t.sx : 0, sy = k ? a->t.sy : 0, w = a->visible_w[k], h = a->visible_h[k], bw = 8 >> sx, bh = 8 >> sy, xx = x >> sx, yy = y >> sy;
    for (unsigned j = 0; j < bh; j++)for (unsigned i = 0; i < bw; i++) {
        if (xx + i >= w || yy + j >= h)continue;
        int d = (int)cats_vpx__vp9_get(a->src[k], (size_t)(yy + j) * w + xx + i, a->t.depth) - (int)cats_vpx__vp9_ip_pred(a, k, (int)(xx + i), (int)(yy + j), dx, dy);
        sum += (unsigned)(d < 0 ? -d : d);
      }
  }
  return sum;
}
static inline void cats_vpx__vp9_ip_transform(cats_vpx__vp9_ip *a, unsigned plane, unsigned x, unsigned y, int dx, int dy, int q[16])
{
  unsigned w = a->visible_w[plane], h = a->visible_h[plane];
  int pred[16], r[16];
  for (unsigned i = 0; i < 16; i++) {
    int xx = (int)(x + i % 4), yy = (int)(y + i / 4);
    pred[i] = (int)cats_vpx__vp9_ip_pred(a, plane, xx, yy, dx, dy);
    q[i] = (int)cats_vpx__vp9_sample(a->src[plane], w, h, xx, yy, a->t.depth) - pred[i];
    r[i] = q[i];
  }
  if (!a->t.lossless)cats_vpx__vp9_dct_plane(&a->t, plane, q, r);
  else cats_vpx__vp9_wht(q);
  uint8_t *dst = a->t.p[plane] ? a->t.p[plane] : a->recon[plane];
  if (a->t.p[plane]) {
    w = a->t.w[plane];
    h = a->t.h[plane];
  }
  for (unsigned i = 0; i < 16; i++)if (x + i % 4 < w && y + i / 4 < h)cats_vpx__vp9_store(dst, (size_t)(y + i / 4) * w + x + i % 4, a->t.depth, cats_vpx__vp9_clip(pred[i] + r[i], a->t.depth));
}
static inline void cats_vpx__vp9_ip_emit(cats_vpx__vp9_ip *a, unsigned plane, unsigned x, unsigned y, const int q[16], int skip)
{
  cats_vpx__vp9_tile *t = &a->t;
  unsigned stride = t->w[plane] / 4, xx = x / 4, yy = y / 4;
  uint8_t *z = t->nz[plane];
  unsigned ctx = (xx > t->x0 * (2 >> (plane ? t->sx : 0)) ? z[(size_t)yy * stride + xx - 1] : 0) + (yy ? z[(size_t)(yy - 1) * stride + xx] : 0);
  z[(size_t)yy * stride + xx] = (uint8_t)(skip ? 0 : cats_vpx__vp9_tokens(&t->b, q, plane, ctx, &t->count, 1, t->depth));
}
static inline void cats_vpx__vp9_qpel_try(const cats_vpx__vp9_ip *a, unsigned x, unsigned y, int dx, int dy, cats_vpx__vp9_mv nearmv, cats_vpx__vp9_mv *v, unsigned *best)
{
  int unit = a->qpel == 2 ? 8 : 4, lim = (int)a->range * unit;
  if (abs(dx) > lim || abs(dy) > lim || (!dx && !dy))return;
  if (a->qpel == 2 && (abs(nearmv.x) >= 64 || abs(nearmv.y) >= 64) && ((dx % 2) || (dy % 2)))return;
  /* Keep all referenced samples within the visible rectangle. Partial
   * blocks remain zero-MV, avoiding codec-specific padded-edge behavior. */
  if ((int)x * unit + dx < 0 || (int)y * unit + dy < 0||(int)(x+8) * unit+dx>(int)a->visible_w[0]*unit||(int)(y+8) * unit+dy>(int)a->visible_h[0]*unit)return;
  unsigned penalty = (dx == nearmv.x && dy == nearmv.y) ? 0u : (8u+(unsigned)(abs(dx - nearmv.x) + abs(dy - nearmv.y) + unit - 1) / (unsigned)unit) << (a->t.depth - 8);
  unsigned cost = cats_vpx__vp9_sad(a, x, y, dx, dy) + penalty;
  if (cost < *best) {
    *best = cost;
    v->x = dx;
    v->y = dy;
    v->mode = (dx == nearmv.x && dy == nearmv.y) ? 0u : 1u;
  }
}
static inline void cats_vpx__vp9_ip_partition(cats_vpx__vp9_ip *a, unsigned x, unsigned y, unsigned lg)
{
  static const uint8_t pp[16][3] = {{199, 122, 141}, {147, 63, 159}, {148, 133, 118}, {121, 104, 114}, {174, 73, 87}, {92, 41, 83}, {82, 99, 50}, {53, 39, 39}, {177, 58, 59}, {68, 26, 63}, {52, 79, 25}, {17, 14, 12}, {222, 34, 30}, {72, 16, 44}, {58, 32, 12}, {10, 7, 6}};
  static const unsigned sp[3] = {192, 128, 64}, mp[7][3] = {{2, 173, 34}, {7, 145, 85}, {7, 166, 63}, {7, 94, 66}, {8, 64, 46}, {17, 81, 31}, {25, 29, 30}};
  static const unsigned mode_context[7] = {2, 3, 4, 1, 3, 0, 0}; /* 0..6 sums; 5 impossible */
  cats_vpx__vp9_tile *t = &a->t;
  if (x >= t->mw || y >= t->mh)return;
  if (!lg) {
    size_t at = (size_t)y * t->mw + x;
    cats_vpx__vp9_mv nearmv = {0, 0, 0}, v = {0, 0, 3};
    unsigned counter = 0;
    /* BLOCK_8X8 candidate order: above then left. All are LAST, so the
     * first available candidate is the best MV. Error resilient disables
     * previous-frame MV history. Mode counters: ZERO=3, NEW=1, NEAREST=0. */
    if (y) {
      nearmv = a->mv[at - t->mw];
      counter += nearmv.mode;
    }
    if (x > t->x0) {
      cats_vpx__vp9_mv l = a->mv[at - 1];
      counter += l.mode;
      if (!y)nearmv = l;
    }
    unsigned hp = a->qpel == 2 && abs(nearmv.x) < 64 && abs(nearmv.y) < 64;
    if (a->qpel == 2 && !hp) {
      nearmv.x = nearmv.x / 2 * 2;
      nearmv.y = nearmv.y / 2 * 2;
    }
    if (a->switchable)a->filter = 0;
    unsigned best = cats_vpx__vp9_sad(a, 8 * x, 8 * y, 0, 0);
    /* Limit nonzero search to whole visible blocks and in-picture reference
     * areas; partial blocks use zero motion. This also avoids edge filter
     * and chroma subpixel ambiguity. */
    if (8 * x + 8 <= a->visible_w[0] && 8 * y + 8 <= a->visible_h[0]) {
      int range = (int)a->range;
      if (a->qpel == 2) {
        for (int dy = -(range & ~1) * 8; dy <= range * 8; dy += 16)for (int dx = -(range & ~1) * 8; dx <= range * 8; dx += 16)cats_vpx__vp9_qpel_try(a, 8 * x, 8 * y, dx, dy, nearmv, &v, &best);
        cats_vpx__vp9_qpel_try(a, 8 * x, 8 * y, nearmv.x, nearmv.y, nearmv, &v, &best);
        for (int step = 8; step >= (hp ? 1 : 2); step /= 2) {
          int bx = v.x, by = v.y;
          for (int j = -1; j <= 1; j++)for (int i = -1; i <= 1; i++)if (i || j)cats_vpx__vp9_qpel_try(a, 8 * x, 8 * y, bx + i * step, by + j * step, nearmv, &v, &best);
        }
      } else if (a->qpel) {
        for (int dy = -(range & ~1) * 4; dy <= range * 4; dy += 8)for (int dx = -(range & ~1) * 4; dx <= range * 4; dx += 8)cats_vpx__vp9_qpel_try(a, 8 * x, 8 * y, dx, dy, nearmv, &v, &best);
        cats_vpx__vp9_qpel_try(a, 8 * x, 8 * y, nearmv.x, nearmv.y, nearmv, &v, &best);
        for (int step = 4; step; step /= 2) {
          int bx = v.x, by = v.y;
          for (int j = -1; j <= 1; j++)for (int i = -1; i <= 1; i++)if (i || j)cats_vpx__vp9_qpel_try(a, 8 * x, 8 * y, bx + i * step, by + j * step, nearmv, &v, &best);
        }
      } else for (int dy = -range; dy <= range; dy += 2)for (int dx = -range; dx <= range; dx += 2) {
            if (!dx && !dy)continue;
            int rx = (int)(8 * x) + dx, ry = (int)(8 * y) + dy;
            if (rx < 0 || ry < 0||rx+8>(int)a->visible_w[0]||ry+8>(int)a->visible_h[0])continue;
            unsigned cost = cats_vpx__vp9_sad(a, 8 * x, 8 * y, dx, dy) + (dx == nearmv.x && dy == nearmv.y ? 0u : (8u+(unsigned)(abs(dx - nearmv.x) + abs(dy - nearmv.y))) << (t->depth - 8));
            if (cost < best) {
              best = cost;
              v.x = dx;
              v.y = dy;
              v.mode = (dx == nearmv.x && dy == nearmv.y) ? 0u : 1u;
            }
          }
    }
    if (a->switchable) {
      /* Choose among all three filters for the selected MV, and refine once
       * under each alternate filter. Ties favour the regular filter. */
      unsigned bf = 0;
      if (v.x || v.y) {
        cats_vpx__vp9_mv initial = v;
        for (unsigned f = 1; f < 3; f++) {
          a->filter = f;
          cats_vpx__vp9_mv trial = v;
          unsigned trialcost = best;
          cats_vpx__vp9_qpel_try(a, 8 * x, 8 * y, initial.x, initial.y, nearmv, &trial, &trialcost);
          int step = hp ? 1 : 2;
          for (int j = -1; j <= 1; j++)for (int i = -1; i <= 1; i++)if (i || j)cats_vpx__vp9_qpel_try(a, 8 * x, 8 * y, initial.x + i * step, initial.y + j * step, nearmv, &trial, &trialcost);
          if (trialcost < best) {
            v = trial;
            best = trialcost;
            bf = f;
          }
        }
      }
      a->filters[at] = (uint8_t)bf;
      a->filter = bf;
    }
    a->mv[at] = v;
    int q[12][16], skip = 1;
    unsigned n = 0;
    for (unsigned k = 0; k < 3; k++) {
      unsigned sx = k ? t->sx : 0, sy = k ? t->sy : 0, bw = 8 >> sx, bh = 8 >> sy;
      for (unsigned j = 0; j < bh; j += 4)for (unsigned i = 0; i < bw; i += 4)cats_vpx__vp9_ip_transform(a, k, bw * x + i, bh * y + j, v.x, v.y, q[n++]);
    }
    for (unsigned j = 0; j < n; j++)for (unsigned i = 0; i < 16; i++)if (q[j][i])skip = 0;
    unsigned ctx = (x > t->x0 ? t->skip[at - 1] : 0) + (y ? t->skip[at - t->mw] : 0);
    t->skip[at] = (uint8_t)skip;
    t->skipped += (unsigned)skip;
    cats_vpx__bit(&t->b, pp[0][0], 0);
    cats_vpx__bit(&t->b, sp[ctx], (unsigned)skip);
    cats_vpx__bit(&t->b, 9, 1); /* all neighbours inter, context 0 */
    cats_vpx__bit(&t->b, x > t->x0 || y ? 238 : 142, 0); /* single LAST */
    const unsigned *m = mp[mode_context[counter]];
    cats_vpx__bit(&t->b, m[0], v.mode != 3);
    if (v.mode != 3) {
      cats_vpx__bit(&t->b, m[1], v.mode == 1);
      if (v.mode == 1)cats_vpx__bit(&t->b, m[2], 1);
    }
    if (a->switchable) {
      static const uint8_t fp[4][2] = {{235, 162}, {36, 255}, {34, 3}, {149, 144}};
      unsigned left = x > t->x0 ? a->filters[at - 1] : 3, above = y ? a->filters[at - t->mw] : 3, fc = left == above ? left : left == 3 ? above : above == 3 ? left : 3;
      cats_vpx__bit(&t->b, fp[fc][0], a->filter != 0);
      if (a->filter)cats_vpx__bit(&t->b, fp[fc][1], a->filter == 2);
    }
    if (v.mode == 1) {
      if (a->qpel == 2)cats_vpx__vp9_mv_diff_hp(&t->b, v.x - nearmv.x, v.y - nearmv.y, hp);
      else cats_vpx__vp9_mv_diff(&t->b, (v.x - nearmv.x) * (a->qpel ? 1 : 4), (v.y - nearmv.y) * (a->qpel ? 1 : 4));
    }
    if (v.x || v.y)a->motion_blocks++;
    else a->zero_motion_blocks++;
    if (!skip)a->residual_blocks++;
    n = 0;
    for (unsigned k = 0; k < 3; k++) {
      unsigned bw = 8 >> (k ? t->sx : 0), bh = 8 >> (k ? t->sy : 0);
      for (unsigned j = 0; j < bh; j += 4)for (unsigned i = 0; i < bw; i += 4)cats_vpx__vp9_ip_emit(a, k, bw * x + i, bh * y + j, q[n++], skip);
    }
    return;
  }
  unsigned h = 1u << (lg - 1);
  const uint8_t *p = pp[lg * 4 + 2 * (x > t->x0) + (y > 0)];
  int rows = y + h < t->mh, cols = x + h < t->mw;
  if (rows && cols) {
    cats_vpx__bit(&t->b, p[0], 1);
    cats_vpx__bit(&t->b, p[1], 1);
    cats_vpx__bit(&t->b, p[2], 1);
  } else if (cols)cats_vpx__bit(&t->b, p[1], 1);
  else if (rows)cats_vpx__bit(&t->b, p[2], 1);
  for (unsigned j = 0; j < 2; j++)for (unsigned i = 0; i < 2; i++)cats_vpx__vp9_ip_partition(a, x + i * h, y + j * h, lg - 1);
}
static inline int cats_vpx__vp9_inter_format_lf_v1607(const void *source, const void *reference, void *reconstructed, const cats_vpx_config *c, unsigned range, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *st, const cats_vpx_vp9_deltas_v1503 *delta, unsigned layout, unsigned slot, unsigned refresh, int visible, unsigned future, unsigned lf)
{
  if (!cats_vpx__vp9_layout_valid_v1601(c->width, c->height, layout))return -1;
  unsigned sb = depth == 8 ? 1 : 2;
  const uint8_t *src = (const uint8_t*)source,*ref = (const uint8_t*)reference;
  uint8_t *recon = (uint8_t*)reconstructed;
  cats_vpx__vp9_ip a;
  memset(&a, 0, sizeof(a));
  cats_vpx__vp9_tile *t = &a.t;
  t->b.range = 255;
  t->b.count = 24;
  t->mw = (c->width + 7) / 8;
  t->mh = (c->height + 7) / 8;
  cats_vpx__vp9_quant_init(t, c->quant_index, delta);
  t->depth = depth;
  t->sx = cats_vpx__sx(chroma);
  t->sy = cats_vpx__sy(chroma);
  unsigned epel = cats_vpx__epel_mode(range);
  a.qpel = epel ? 2 : !!(range & CATS_VPX_SEARCH_QPEL);
  a.range = epel ? (range & 31u) : range & ~CATS_VPX_SEARCH_QPEL;
  a.filter = epel == 64 ? 3 : epel == 256 ? 1 : epel == 512 ? 2 : 0;
  a.switchable = epel == 1024;
  int rc = -2;
  cats_vpx__bool hdr = {NULL, 0, 0, 0, 255, 24, 0}, payload = {NULL, 0, 0, 0, 0, 0, 0};
  size_t mb = (size_t)t->mw * t->mh;
  unsigned lc = layout & 7u, lr = layout >> 3, cols = 1u << lc, rows=1u<<lr, sbs = (t->mw + 7) / 8, sbr = (t->mh + 7) / 8;
  t->skip = (uint8_t*)calloc(mb, 1);
  a.mv = (cats_vpx__vp9_mv*)calloc(mb, sizeof(*a.mv));
  if (!t->skip || !a.mv)goto done;
  if (a.switchable) {
    a.filters = (uint8_t*)calloc(mb, 1);
    if (!a.filters)goto done;
  }
  for (unsigned k = 0; k < 3; k++) {
    unsigned sx = k ? t->sx : 0, sy = k ? t->sy : 0, w = cats_vpx__plane_size(c->width, sx), h = cats_vpx__plane_size(c->height, sy);
    a.visible_w[k] = w;
    a.visible_h[k] = h;
    t->w[k] = t->mw * (8 >> sx);
    t->h[k] = t->mh * (8 >> sy);
    a.src[k] = src;
    a.ref[k] = ref;
    a.recon[k] = recon;
    if (lf && !t->lossless && (w != t->w[k] || h != t->h[k])) {
      t->p[k] = (uint8_t*)malloc((size_t)t->w[k] * t->h[k] * sb);
      if (!t->p[k])goto done;
    }
    src += (size_t)w * h * sb;
    ref += (size_t)w * h * sb;
    recon += (size_t)w * h * sb;
    t->nz[k] = (uint8_t*)calloc((size_t)t->w[k] / 4 * (t->h[k] / 4), 1);
    if (!t->nz[k])goto done;
  }
  cats_vpx__bit(&hdr, 128, 0);
  if (!t->lossless)cats_vpx__lit(&hdr, 2, 0);
  cats_vpx__bit(&hdr, 128, 0); /* no coefficient updates */
  for (unsigned j = 0; j < 3 + 21 + 4 + 10 + 36 + 48 + 3 + 44 + 18 + (a.qpel == 2 ? 4u : 0u) + (a.switchable ? 8u : 0u); j++)cats_vpx__bit(&hdr, 252, 0); /* no probability updates */
  cats_vpx__finish(&hdr);
  for (unsigned row = 0; row < rows; row++)for (unsigned col = 0; col < cols; col++) {
      t->x0 = 8 * ((col * sbs) >> lc);
      unsigned end = 8 * (((col + 1) * sbs) >> lc), y0 = 8 * ((row * sbr) >> lr), yend = 8 * (((row + 1) * sbr) >> lr);
      if (yend > t->mh)yend = t->mh;
      cats_vpx__bit(&t->b, 128, 0);
      for (unsigned y = y0; y < yend; y += 8)for (unsigned x = t->x0; x < end; x += 8)cats_vpx__vp9_ip_partition(&a, x, y, 3);
      cats_vpx__vp9_finish(&t->b);
      if (cats_vpx__vp9_tile_append_v1600(&payload, &t->b, row + 1 == rows && col + 1 == cols))goto done;
    }
  if (hdr.bad || hdr.n > 65535 || payload.n > SIZE_MAX - hdr.n - 32)goto done;
  if (lf & CATS_VPX__LF_AUTO_V1608) {
    uint8_t *base[3];
    for (unsigned k = 0; k < 3; k++)base[k] = t->p[k] ? t->p[k] : a.recon[k];
    if (cats_vpx__lf_select_v1608(t, a.src, base, a.visible_w, a.visible_h, 1, &lf))goto done;
  }
  {
    uint8_t h[32] = {0};
    unsigned at = 0;
    cats_vpx__vp9_prefix(h, &at, depth, chroma, 1);
    if (!visible) { /* show_frame=0, then intra_only=0 (error resilient). */
      unsigned bit = at - 2;
      h[bit / 8] &= (uint8_t)~(1u << (7 - bit % 8));
      cats_vpx__vp9_put(h, &at, 1, 0);
    }
    cats_vpx__vp9_put(h, &at, 8, refresh); /* refresh selected slots */
    for (unsigned j = 0; j < 3; j++)cats_vpx__vp9_put(h, &at, 4, (slot << 1) | future); /* all names map to one reference, with common sign bias */
    cats_vpx__vp9_put(h, &at, 1, 1); /* size from first reference */
    cats_vpx__vp9_put(h, &at, 1, 0); /* same render size */
    cats_vpx__vp9_put(h, &at, 1, a.qpel == 2); /* high precision MV */
    if (a.switchable)cats_vpx__vp9_put(h, &at, 1, 1);
    else {
      static const unsigned literal[4] = {1, 0, 2, 3};
      cats_vpx__vp9_put(h, &at, 3, a.qpel == 2 ? literal[a.filter] : a.qpel ? 3 : 0);
    }
    cats_vpx__vp9_put(h, &at, 2, 0);
    cats_vpx__vp9_put(h, &at, 10, t->lossless ? 0 : lf);
    cats_vpx__vp9_quant_put(h, &at, t);
    cats_vpx__vp9_put(h, &at, 1, 0);
    cats_vpx__vp9_tile_header_v1601(h, &at, c->width, layout);
    cats_vpx__vp9_put(h, &at, 16, (unsigned)hdr.n);
    size_t hn = (at + 7) / 8, n = hn + hdr.n + payload.n;
    uint8_t *p = (uint8_t*)malloc(n);
    if (!p)goto done;
    memcpy(p, h, hn);
    memcpy(p + hn, hdr.p, hdr.n);
    memcpy(p + hn + hdr.n, payload.p, payload.n);
    if (lf || t->p[0] || t->p[1] || t->p[2])for (unsigned k = 0; k < 3; k++) {
        if (t->p[k]) {
          cats_vpx__lf_plane_v1607(t->p[k], t->w[k], t->h[k], t, k, 1, lf);
          for (unsigned y = 0; y < a.visible_h[k]; y++)memcpy(a.recon[k] + (size_t)y * a.visible_w[k]*sb, t->p[k] + (size_t)y * t->w[k]*sb, (size_t)a.visible_w[k]*sb);
        } else cats_vpx__lf_plane_v1607(a.recon[k], a.visible_w[k], a.visible_h[k], t, k, 1, lf);
      }
    *out = p;
    *bytes = n;
    st->base.nonzero_coefficients += t->count;
    st->base.skipped_macroblocks += t->skipped;
    st->base.inter_frames++;
    st->motion_blocks += a.motion_blocks;
    st->residual_blocks += a.residual_blocks;
    st->zero_motion_blocks += a.zero_motion_blocks;
    rc = 0;
  }
done: for (unsigned k = 0; k < 3; k++) {
    free(t->nz[k]);
    free(t->p[k]);
  }
  free(t->skip);
  free(a.mv);
  free(a.filters);
  free(hdr.p);
  free(t->b.p);
  free(payload.p);
  return rc;
}
static inline int cats_vpx__vp9_inter_format_flags_v1604(const void *source, const void *reference, void *reconstructed, const cats_vpx_config *c, unsigned range, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *st, const cats_vpx_vp9_deltas_v1503 *delta, unsigned layout, unsigned slot, unsigned refresh, int visible, unsigned future)
{
  return cats_vpx__vp9_inter_format_lf_v1607(source, reference, reconstructed, c, range, depth, chroma, out, bytes, st, delta, layout, slot, refresh, visible, future, 0);
}
static inline int cats_vpx__vp9_inter_format_slots_v1602(const void *source, const void *reference, void *reconstructed, const cats_vpx_config *c, unsigned range, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *st, const cats_vpx_vp9_deltas_v1503 *delta, unsigned layout, unsigned slot, unsigned refresh)
{
  return cats_vpx__vp9_inter_format_flags_v1604(source, reference, reconstructed, c, range, depth, chroma, out, bytes, st, delta, layout, slot, refresh, 1, 0);
}
static inline int cats_vpx__vp9_inter_format_tiles_q(const void *source, const void *reference, void *reconstructed, const cats_vpx_config *c, unsigned range, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *st, const cats_vpx_vp9_deltas_v1503 *delta, unsigned layout)
{
  return cats_vpx__vp9_inter_format_slots_v1602(source, reference, reconstructed, c, range, depth, chroma, out, bytes, st, delta, layout, 0, 1);
}
static inline int cats_vpx__vp9_inter_format_q(const void *source, const void *reference, void *reconstructed, const cats_vpx_config *c, unsigned range, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *st, const cats_vpx_vp9_deltas_v1503 *delta)
{
  return cats_vpx__vp9_inter_format_tiles_q(source, reference, reconstructed, c, range, depth, chroma, out, bytes, st, delta, 0);
}
static inline int cats_vpx__vp9_inter_format(const void *source, const void *reference, void *reconstructed, const cats_vpx_config *c, unsigned range, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *st)
{
  return cats_vpx__vp9_inter_format_q(source, reference, reconstructed, c, range, depth, chroma, out, bytes, st, NULL);
}
static inline int cats_vpx__vp9_inter_depth(const void *source, const void *reference, void *reconstructed, const cats_vpx_config *c, unsigned range, unsigned depth, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *st)
{
  return cats_vpx__vp9_inter_format(source, reference, reconstructed, c, range, depth, CATS_VPX_420, out, bytes, st);
}
static inline int cats_vpx__vp9_inter(const uint8_t *src, const uint8_t *ref, uint8_t *recon, const cats_vpx_config *c, unsigned range, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *st)
{
  return cats_vpx__vp9_inter_depth(src, ref, recon, c, range, 8, out, bytes, st);
}
/* New APIs preserve old all-key/repeat APIs. Output and stats unchanged
 * on error. range is 0..16 even (legacy), 33..48 (quarter-pel), or
 * one CATS_VPX_SEARCH_EPEL* flag plus radius 1..16 (eighth-pel).
 * key_interval >=1. */
static inline int cats_vpx__vp9_ivf_ip_format_tiles_q(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *stats, const cats_vpx_vp9_quant_v1503 *plan, size_t plan_count, uint8_t *all_recon, unsigned layout)
{
  const uint8_t *yuv = (const uint8_t*)source;
  if (!yuv || !c || !out || !bytes || !frames || frames > UINT32_MAX || !fps_num || !fps_den || !key_interval || c->quant_index > 255 || !cats_vpx__valid_range(range, 1))return -1;
  size_t fs = cats_vpx_vp9_frame_samples(c->width, c->height, chroma);
  unsigned sb = depth == 8 ? 1 : 2;
  if (!cats_vpx__vp9_layout_valid_v1601(c->width, c->height, layout) || !cats_vpx__vp9_valid_depth(depth) || !fs || frames > SIZE_MAX / fs / sb || samples != fs * frames || !cats_vpx__vp9_valid_samples(source, samples, depth))return -1;
  if (plan) {
    if (plan_count != frames)return -1;
    for (size_t i = 0; i < frames; i++)if (plan[i].q > 255 || !cats_vpx__vp9_delta_valid(&plan[i].delta))return -1;
  } else if (plan_count)return -1;
  cats_vpx_vp9_ip_stats st;
  memset(&st, 0, sizeof(st));
  st.base.frames = frames;
  size_t len = 32;
  uint8_t *p = (uint8_t*)calloc(32, 1),*ref = (uint8_t*)malloc(fs * sb),*recon = (uint8_t*)malloc(fs * sb);
  int rc = -2;
  if (!p || !ref || !recon)goto fail;
  memcpy(p, "DKIF", 4);
  cats_vpx__le(p + 6, 32, 2);
  memcpy(p + 8, "VP90", 4);
  cats_vpx__le(p + 12, c->width, 2);
  cats_vpx__le(p + 14, c->height, 2);
  cats_vpx__le(p + 16, fps_num, 4);
  cats_vpx__le(p + 20, fps_den, 4);
  cats_vpx__le(p + 24, frames, 4);
  for (size_t i = 0; i < frames; i++) {
    uint8_t *f = NULL;
    size_t n = 0;
    cats_vpx_config cfg = *c;
    const cats_vpx_vp9_deltas_v1503 *d = NULL;
    if (plan) {
      cfg.quant_index = plan[i].q;
      d = &plan[i].delta;
    }
    if (i % key_interval == 0) {
      cats_vpx_stats s;
      rc = cats_vpx__vp9_key_format_tiles_q(yuv + i * fs * sb, fs, &cfg, depth, chroma, &f, &n, &s, recon, d, layout);
      if (!rc) {
        st.base.key_frames++;
        st.base.nonzero_coefficients += s.nonzero_coefficients;
        st.base.skipped_macroblocks += s.skipped_macroblocks;
      }
    } else rc = cats_vpx__vp9_inter_format_tiles_q(yuv + i * fs * sb, ref, recon, &cfg, range, depth, chroma, &f, &n, &st, d, layout);
    if (rc) {
      free(f);
      goto fail;
    }
    rc = -2;
    if (n > UINT32_MAX || len > SIZE_MAX - 12 || n > SIZE_MAX - 12 - len) {
      free(f);
      goto fail;
    }
    uint8_t *np = (uint8_t*)realloc(p, len + 12 + n);
    if (!np) {
      free(f);
      goto fail;
    }
    p = np;
    cats_vpx__le(p + len, n, 4);
    cats_vpx__le(p + len + 4, i, 8);
    memcpy(p + len + 12, f, n);
    len += 12 + n;
    free(f);
    if (all_recon)memcpy(all_recon + i * fs * sb, recon, fs * sb);
    uint8_t *swap = ref;
    ref = recon;
    recon = swap;
  }
  free(ref);
  free(recon);
  st.base.bytes = len;
  *out = p;
  *bytes = len;
  if (stats) * stats = st;
  return 0;
fail: free(p);
  free(ref);
  free(recon);
  return rc;
}
static inline int cats_vpx__vp9_ivf_ip_format_q(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *stats, const cats_vpx_vp9_quant_v1503 *plan, size_t plan_count, uint8_t *all_recon)
{
  return cats_vpx__vp9_ivf_ip_format_tiles_q(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, out, bytes, stats, plan, plan_count, all_recon, 0);
}
static inline int cats_vpx__vp9_ivf_ip_format(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *stats)
{
  return cats_vpx__vp9_ivf_ip_format_q(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, out, bytes, stats, NULL, 0, NULL);
}
/* v1600: one optional explicit Q/delta record per frame, fixed Q if NULL.
 * Grid geometry validated before encoding. Optional reconstructed output
 * is newly allocated, tight native-endian samples, owned by caller. All
 * public output pointers and stats remain unchanged on failure. */
static inline int cats_vpx__encode_vp9_layout_v1601(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_quant_v1503 *plan, size_t plan_count, int webm, unsigned layout, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *stats, void **reconstructed)
{
  if (!source || !c || (plan ? plan_count != frames : plan_count != 0) || !cats_vpx__vp9_layout_valid_v1601(c->width, c->height, layout) || !frames || !out || !bytes || (webm != 0 && webm != 1) || !cats_vpx__vp9_valid_depth(depth) || !fps_num || !fps_den || !key_interval || !cats_vpx__valid_range(range, 1) || c->quant_index > 255)return -1;
  if (webm && (fps_num > 1000000 || fps_den > 1000000 || (uint64_t)fps_num > 1000ull * fps_den))return -1;
  size_t fs = cats_vpx_vp9_frame_samples(c->width, c->height, chroma);
  unsigned sb = depth == 8 ? 1 : 2;
  if (!fs || frames > UINT32_MAX || frames > SIZE_MAX / fs / sb || samples != fs * frames)return -1;
  if (plan)for (size_t i = 0; i < frames; i++)if (plan[i].q > 255 || !cats_vpx__vp9_delta_valid(&plan[i].delta))return -1;
  uint8_t *rec = NULL,*p = NULL;
  size_t n = 0;
  cats_vpx_vp9_ip_stats st;
  if (reconstructed) {
    rec = (uint8_t*)malloc(samples * sb);
    if (!rec)return -2;
  }
  int rc = cats_vpx__vp9_ivf_ip_format_tiles_q(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, &p, &n, &st, plan, plan_count, rec, layout);
  if (!rc && webm) {
    uint8_t *ivf = p;
    size_t ivfn = n;
    p = NULL;
    rc = cats_vpx__webm_from_ivf(ivf, ivfn, frames, c, fps_num, fps_den, 1, &p, &n, &st.base);
  }
  if (rc) {
    free(p);
    free(rec);
    return rc;
  }
  *out = p;
  *bytes = n;
  if (stats) * stats = st;
  if (reconstructed) * reconstructed = rec;
  return 0;
}
static inline int cats_vpx_encode_vp9_grid_v1601(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_quant_v1503 *plan, size_t plan_count, int webm, unsigned log2cols, unsigned log2rows, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *stats, void **reconstructed)
{
  if (!c || !cats_vpx__vp9_grid_valid_v1601(c->width, c->height, log2cols, log2rows))return -1;
  return cats_vpx__encode_vp9_layout_v1601(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, plan, plan_count, webm, log2cols | (log2rows << 3), out, bytes, stats, reconstructed);
}
static inline int cats_vpx_encode_vp9_tiles_v1600(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_quant_v1503 *plan, size_t plan_count, int webm, unsigned log2cols, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *stats, void **reconstructed)
{
  return cats_vpx_encode_vp9_grid_v1601(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, plan, plan_count, webm, log2cols, 0, out, bytes, stats, reconstructed);
}
/* v1602: selectable reference slots, one active reference per coded picture.
 * All three reference names map to the selected slot, with past sign bias.
 * Automatic selection tries distinct reconstructed pictures, not originals.
 * NULL plan: refresh recent (0), every fourth (1), every eighth (2), retain
 * key in other slots. Explicit plans can update any combination or none.
 * Key records must be {AUTO,255}; trace can be reused as an explicit plan.
 * lambda is squared 8-bit-normalized sample error per encoded byte. */
#define CATS_VPX_VP9_REF_AUTO_V1602 255u
typedef struct {
  uint8_t slot, refresh;
} cats_vpx_vp9_ref_v1602;
typedef struct {
  cats_vpx_vp9_ip_stats coding;
  size_t trials, selected[8];
} cats_vpx_vp9_ref_stats_v1602;
static inline void cats_vpx__vp9_slots_free_v1602(uint8_t **slots)
{
  for (unsigned i = 0; i < 8; i++)if (slots[i]) {
      uint8_t *p = slots[i];
      for (unsigned j = i; j < 8; j++)if (slots[j] == p)slots[j] = NULL;
      free(p);
    }
}
static inline void cats_vpx__vp9_slots_commit_v1602(uint8_t **slots, uint8_t *p, unsigned mask)
{
  if (!mask) {
    free(p);
    return;
  }
  for (unsigned i = 0; i < 8; i++)if (mask & (1u << i)) {
      uint8_t *old = slots[i];
      slots[i] = p;
      if (old) {
        unsigned j = 0;
        while (j < 8 && slots[j] != old)j++;
        if (j == 8)free(old);
      }
    }
}
static inline uint64_t cats_vpx__vp9_dist_v1602(const void *a, const void *b, size_t samples, unsigned depth)
{
  uint64_t sum = 0;
  for (size_t i = 0; i < samples; i++) {
    int d = (int)cats_vpx__vp9_get(a, i, depth) - (int)cats_vpx__vp9_get(b, i, depth);
    sum += (uint64_t)(d * d);
  }
  return sum >> (2 * (depth - 8));
}
static inline void cats_vpx__vp9_stats_add_v1602(cats_vpx_vp9_ip_stats *s, const cats_vpx_vp9_ip_stats *a)
{
  s->base.key_frames += a->base.key_frames;
  s->base.inter_frames += a->base.inter_frames;
  s->base.nonzero_coefficients += a->base.nonzero_coefficients;
  s->base.skipped_macroblocks += a->base.skipped_macroblocks;
  s->motion_blocks += a->motion_blocks;
  s->residual_blocks += a->residual_blocks;
  s->zero_motion_blocks += a->zero_motion_blocks;
}
/* v1603: display an already decoded reference picture. No coded picture,
 * entropy state update, or reference refresh occurs. Only exact matches of
 * visible reconstructed samples are eligible, even in lossy mode. */
static inline unsigned cats_vpx__vp9_show_match_v1603(const uint8_t *src, size_t fb, uint8_t *const *slots, unsigned req)
{
  for (unsigned j = 0; j < 8; j++)if ((req == 255 || req == j) && slots[j] && !memcmp(src, slots[j], fb))return j;
  return 255;
}
static inline size_t cats_vpx__vp9_show_packet_v1603(uint8_t p[2], unsigned depth, unsigned chroma, unsigned slot)
{
  unsigned profile = (depth > 8 ? 2u : 0u) + (chroma != CATS_VPX_420), at = 0;
  p[0] = p[1] = 0;
  cats_vpx__vp9_put(p, &at, 2, 2);
  cats_vpx__vp9_put(p, &at, 1, profile & 1);
  cats_vpx__vp9_put(p, &at, 1, profile >> 1);
  if (profile == 3)cats_vpx__vp9_put(p, &at, 1, 0);
  cats_vpx__vp9_put(p, &at, 1, 1);
  cats_vpx__vp9_put(p, &at, 3, slot);
  return (at + 7) / 8;
}
static inline int cats_vpx__encode_vp9_refs_v1603(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_quant_v1503 *quant, size_t quant_count, const cats_vpx_vp9_ref_v1602 *plan, size_t plan_count, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, uint8_t **out, size_t *bytes, cats_vpx_vp9_ref_stats_v1602 *stats, void **reconstructed, cats_vpx_vp9_ref_v1602 **trace, int show_existing, size_t *shown_existing)
{
  if (!source || !c || !out || !bytes || !frames || frames > UINT32_MAX || !fps_num || !fps_den || !key_interval || !cats_vpx__valid_range(range, 1) || !cats_vpx__vp9_valid_depth(depth) || c->quant_index > 255 || lambda > 65535 || (webm != 0 && webm != 1) || !cats_vpx__vp9_grid_valid_v1601(c->width, c->height, log2cols, log2rows) || (quant ? quant_count != frames : quant_count != 0) || (plan ? plan_count != frames : plan_count != 0))return -1;
  if (webm && (fps_num > 1000000 || fps_den > 1000000 || (uint64_t)fps_num > 1000ull * fps_den))return -1;
  size_t fs = cats_vpx_vp9_frame_samples(c->width, c->height, chroma), sb = depth == 8 ? 1 : 2;
  if (!fs || frames > SIZE_MAX / fs / sb || samples != fs * frames || frames > SIZE_MAX / sizeof(cats_vpx_vp9_ref_v1602) || !cats_vpx__vp9_valid_samples(source, samples, depth))return -1;
  for (size_t i = 0; i < frames; i++) {
    if (quant && (quant[i].q > 255 || !cats_vpx__vp9_delta_valid(&quant[i].delta)))return -1;
    if (plan && (i % key_interval ? (plan[i].slot > 7 && plan[i].slot != 255) : (plan[i].slot != 255 || plan[i].refresh != 255)))return -1;
  }
  unsigned layout = log2cols | (log2rows << 3);
  size_t fb = fs * sb;
  int rc = -2;
  cats_vpx_vp9_ref_stats_v1602 st;
  memset(&st, 0, sizeof(st));
  st.coding.base.frames = frames;
  uint8_t *slots[8] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL},*p = NULL,*rec = NULL,*best = NULL,*bestrec = NULL,*trial = NULL,*trialrec = NULL;
  cats_vpx_vp9_ref_v1602 *tr = NULL;
  size_t len = 32, shown = 0;
  p = (uint8_t*)calloc(32, 1);
  if (!p)goto fail;
  if (reconstructed) {
    rec = (uint8_t*)malloc(samples * sb);
    if (!rec)goto fail;
  }
  if (trace) {
    tr = (cats_vpx_vp9_ref_v1602*)malloc(frames * sizeof(*tr));
    if (!tr)goto fail;
  }
  memcpy(p, "DKIF", 4);
  cats_vpx__le(p + 6, 32, 2);
  memcpy(p + 8, "VP90", 4);
  cats_vpx__le(p + 12, c->width, 2);
  cats_vpx__le(p + 14, c->height, 2);
  cats_vpx__le(p + 16, fps_num, 4);
  cats_vpx__le(p + 20, fps_den, 4);
  cats_vpx__le(p + 24, frames, 4);
  for (size_t i = 0; i < frames; i++) {
    size_t pos = i % key_interval, bn = 0;
    unsigned chosen = 255, refresh = pos ? (plan ? plan[i].refresh : 1u | (pos % 4 == 0 ? 2u : 0u) | (pos % 8 == 0 ? 4u : 0u)) : 255u;
    cats_vpx_config cfg = *c;
    const cats_vpx_vp9_deltas_v1503 *d = NULL;
    cats_vpx_vp9_ip_stats bst;
    memset(&bst, 0, sizeof(bst));
    const uint8_t *src = (const uint8_t*)source + i * fb;
    if (quant) {
      cfg.quant_index = quant[i].q;
      d = &quant[i].delta;
    }
    if (show_existing && pos && (!plan || !refresh)) {
      unsigned j = cats_vpx__vp9_show_match_v1603(src, fb, slots, plan ? plan[i].slot : 255);
      if (j < 8) {
        uint8_t packet[2];
        size_t pn = cats_vpx__vp9_show_packet_v1603(packet, depth, chroma, j);
        if (len > SIZE_MAX - 12 || pn > SIZE_MAX - 12 - len)goto fail;
        uint8_t *np = (uint8_t*)realloc(p, len + 12 + pn);
        if (!np)goto fail;
        p = np;
        cats_vpx__le(p + len, pn, 4);
        cats_vpx__le(p + len + 4, i, 8);
        memcpy(p + len + 12, packet, pn);
        len += 12 + pn;
        st.coding.base.inter_frames++;
        st.selected[j]++;
        shown++;
        if (rec)memcpy(rec + i * fb, slots[j], fb);
        if (tr) {
          tr[i].slot = (uint8_t)j;
          tr[i].refresh = 0;
        }
        continue;
      }
    }
    bestrec = (uint8_t*)malloc(fb);
    if (!bestrec)goto fail;
    if (!pos) {
      rc = cats_vpx__vp9_key_format_tiles_q(src, fs, &cfg, depth, chroma, &best, &bn, &bst.base, bestrec, d, layout);
      if (rc)goto fail;
      rc = -2;
    } else {
      unsigned req = plan ? plan[i].slot : 255;
      uint64_t bs = UINT64_MAX;
      trialrec = (uint8_t*)malloc(fb);
      if (!trialrec)goto fail;
      for (unsigned j = 0; j < 8; j++) {
        if (req != 255 && j != req)continue;
        if (req == 255) {
          unsigned k = 0;
          while (k < j && slots[k] != slots[j])k++;
          if (k < j)continue;
        }
        size_t tn = 0;
        cats_vpx_vp9_ip_stats ast;
        memset(&ast, 0, sizeof(ast));
        rc = cats_vpx__vp9_inter_format_slots_v1602(src, slots[j], trialrec, &cfg, range, depth, chroma, &trial, &tn, &ast, d, layout, j, refresh);
        if (rc)goto fail;
        rc = -2;
        if (tn > UINT32_MAX)goto fail;
        st.trials++;
        uint64_t score = cats_vpx__vp9_dist_v1602(src, trialrec, fs, depth) + (uint64_t)lambda * tn;
        if (!best || score < bs || (score == bs && tn < bn)) {
          free(best);
          best = trial;
          trial = NULL;
          bn = tn;
          bs = score;
          chosen = j;
          bst = ast;
          uint8_t *swap = bestrec;
          bestrec = trialrec;
          trialrec = swap;
        } else {
          free(trial);
          trial = NULL;
        }
      }
      free(trialrec);
      trialrec = NULL;
      if (chosen == 255)goto fail;
      st.selected[chosen]++;
    }
    if (!best || !bn || bn > UINT32_MAX || len > SIZE_MAX - 12 || bn > SIZE_MAX - 12 - len)goto fail;
    {
      uint8_t *np = (uint8_t*)realloc(p, len + 12 + bn);
      if (!np)goto fail;
      p = np;
    }
    cats_vpx__le(p + len, bn, 4);
    cats_vpx__le(p + len + 4, i, 8);
    memcpy(p + len + 12, best, bn);
    len += 12 + bn;
    free(best);
    best = NULL;
    cats_vpx__vp9_stats_add_v1602(&st.coding, &bst);
    if (rec)memcpy(rec + i * fb, bestrec, fb);
    if (tr) {
      tr[i].slot = (uint8_t)chosen;
      tr[i].refresh = (uint8_t)refresh;
    }
    cats_vpx__vp9_slots_commit_v1602(slots, bestrec, refresh);
    bestrec = NULL;
  }
  cats_vpx__vp9_slots_free_v1602(slots);
  st.coding.base.bytes = len;
  if (webm) {
    uint8_t *ivf = p;
    p = NULL;
    rc = cats_vpx__webm_from_ivf(ivf, len, frames, c, fps_num, fps_den, 1, &p, &len, &st.coding.base);
    if (rc)goto fail;
  }
  *out = p;
  *bytes = len;
  if (stats) * stats = st;
  if (reconstructed) * reconstructed = rec;
  if (trace) * trace = tr;
  if (shown_existing) * shown_existing = shown;
  return 0;
fail: cats_vpx__vp9_slots_free_v1602(slots);
  free(p);
  free(rec);
  free(tr);
  free(best);
  free(bestrec);
  free(trial);
  free(trialrec);
  return rc;
}
static inline int cats_vpx_encode_vp9_refs_v1602(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_quant_v1503 *quant, size_t quant_count, const cats_vpx_vp9_ref_v1602 *plan, size_t plan_count, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, uint8_t **out, size_t *bytes, cats_vpx_vp9_ref_stats_v1602 *stats, void **reconstructed, cats_vpx_vp9_ref_v1602 **trace)
{
  return cats_vpx__encode_vp9_refs_v1603(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, quant, quant_count, plan, plan_count, lambda, webm, log2cols, log2rows, out, bytes, stats, reconstructed, trace, 0, NULL);
}
static inline int cats_vpx_encode_vp9_show_v1603(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_quant_v1503 *quant, size_t quant_count, const cats_vpx_vp9_ref_v1602 *plan, size_t plan_count, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, uint8_t **out, size_t *bytes, cats_vpx_vp9_ref_stats_v1602 *stats, void **reconstructed, cats_vpx_vp9_ref_v1602 **trace, size_t *shown_existing)
{
  return cats_vpx__encode_vp9_refs_v1603(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, quant, quant_count, plan, plan_count, lambda, webm, log2cols, log2rows, out, bytes, stats, reconstructed, trace, 1, shown_existing);
}
/* v1604: one-picture lookahead, with an invisible future anchor and a
 * visible inter picture in a standard VP9 superframe. The next packet
 * redisplays the anchor at its original presentation timestamp. Both
 * candidates use exactly one reference per coded picture; this is NOT
 * compound prediction. The error-resilient path avoids temporal MV reuse.
 * Adaptive mode compares pair-local actual payload bytes and reconstruction
 * SSE (8-bit normalized), including the superframe index and redisplay.
 * Forced mode is useful for explicit reordering and interoperability tests.
 */
#define CATS_VPX_VP9_LOOKAHEAD_ADAPT_V1604 0u
#define CATS_VPX_VP9_LOOKAHEAD_FORCE_V1604 1u
typedef struct {
  cats_vpx_vp9_ip_stats coding;
  size_t pairs, hidden_frames, future_refs, shown_existing, trials, coded_inter, superframe_index_bytes;
} cats_vpx_vp9_lookahead_stats_v1604;
typedef struct {
  uint8_t *p,*rec;
  size_t n;
  int shown;
  cats_vpx_vp9_ip_stats st;
} cats_vpx__vp9_picture_v1604;
static inline void cats_vpx__vp9_picture_free_v1604(cats_vpx__vp9_picture_v1604 *p)
{
  free(p->p);
  free(p->rec);
  memset(p, 0, sizeof(*p));
}
/* The largest two-member index is 10 bytes. Frame sizes are LE. */
static inline size_t cats_vpx__vp9_pair_index_v1604(uint8_t idx[10], size_t a, size_t b)
{
  if (!a || !b || a > UINT32_MAX || b > UINT32_MAX)return 0;
  unsigned mag = 1;
  uint32_t m = (uint32_t)(a > b ? a : b);
  while (m > 255) {
    m >>= 8;
    mag++;
  }
  unsigned mark = 0xc1u | ((mag - 1) << 3);
  idx[0] = (uint8_t)mark;
  cats_vpx__le(idx + 1, a, mag);
  cats_vpx__le(idx + 1 + mag, b, mag);
  idx[1 + 2 * mag] = (uint8_t)mark;
  return 2 + 2 * mag;
}
static inline int cats_vpx__vp9_append_v1604(cats_vpx__bool *buf, size_t pts, const uint8_t *a, size_t an, const uint8_t *b, size_t bn, size_t *index_bytes)
{
  uint8_t idx[10], fh[12];
  size_t in = 0;
  if (!a || !an || an > UINT32_MAX || (!b && bn) || (b && !bn))return -2;
  if (b) {
    in = cats_vpx__vp9_pair_index_v1604(idx, an, bn);
    if (!in || bn > UINT32_MAX - in || an > UINT32_MAX - in - bn)return -2;
  }
  cats_vpx__le(fh, an + bn + in, 4);
  cats_vpx__le(fh + 4, pts, 8);
  cats_vpx__eb_data(buf, fh, 12);
  cats_vpx__eb_data(buf, a, an);
  if (b) {
    cats_vpx__eb_data(buf, b, bn);
    cats_vpx__eb_data(buf, idx, in);
  }
  if (buf->bad)return -2;
  if (index_bytes) * index_bytes += in;
  return 0;
}
static inline int cats_vpx__vp9_picture_lf_v1607(cats_vpx__vp9_picture_v1604 *p, const uint8_t *src, const uint8_t *ref, size_t fs, size_t fb, const cats_vpx_config *c, const cats_vpx_vp9_quant_v1503 *q, unsigned range, unsigned depth, unsigned chroma, unsigned layout, unsigned slot, unsigned refresh, int visible, unsigned future, int allow_show, size_t *trials, unsigned lf)
{
  cats_vpx_config cfg = *c;
  const cats_vpx_vp9_deltas_v1503 *d = NULL;
  if (q) {
    cfg.quant_index = q->q;
    d = &q->delta;
  }
  p->rec = (uint8_t*)malloc(fb);
  if (!p->rec)return -2;
  if (!ref)return cats_vpx__vp9_key_format_lf_v1607(src, fs, &cfg, depth, chroma, &p->p, &p->n, &p->st.base, p->rec, d, layout, lf);
  if (allow_show && visible && !memcmp(src, ref, fb)) {
    p->p = (uint8_t*)malloc(2);
    if (!p->p)return -2;
    p->n = cats_vpx__vp9_show_packet_v1603(p->p, depth, chroma, slot);
    memcpy(p->rec, ref, fb);
    p->shown = 1;
    p->st.base.inter_frames = 1;
    return 0;
  }
  (*trials)++;
  return cats_vpx__vp9_inter_format_lf_v1607(src, ref, p->rec, &cfg, range, depth, chroma, &p->p, &p->n, &p->st, d, layout, slot, refresh, visible, future, lf);
}
static inline int cats_vpx__vp9_picture_v1604_encode(cats_vpx__vp9_picture_v1604 *p, const uint8_t *src, const uint8_t *ref, size_t fs, size_t fb, const cats_vpx_config *c, const cats_vpx_vp9_quant_v1503 *q, unsigned range, unsigned depth, unsigned chroma, unsigned layout, unsigned slot, unsigned refresh, int visible, unsigned future, int allow_show, size_t *trials)
{
  return cats_vpx__vp9_picture_lf_v1607(p, src, ref, fs, fb, c, q, range, depth, chroma, layout, slot, refresh, visible, future, allow_show, trials, 0);
}
static inline void cats_vpx__vp9_lookahead_count_v1604(cats_vpx_vp9_lookahead_stats_v1604 *s, const cats_vpx__vp9_picture_v1604 *p)
{
  cats_vpx__vp9_stats_add_v1602(&s->coding, &p->st);
  s->shown_existing += (size_t)p->shown;
  s->coded_inter += p->st.base.inter_frames - (size_t)p->shown;
}
/* Input: tight planar samples, native-endian uint16_t for depth 10/12.
 * One IVF packet / WebM block per input picture; key interval is in display
 * order. Optional per-picture Q/deltas also follow display order. No future
 * anchor crosses a key boundary. All public outputs are atomic on failure.
 * Optional reconstructed buffer follows display order and is malloc-owned.
 */
static inline int cats_vpx_encode_vp9_lookahead_v1604(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_quant_v1503 *quant, size_t quant_count, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, unsigned mode, uint8_t **out, size_t *bytes, cats_vpx_vp9_lookahead_stats_v1604 *stats, void **reconstructed)
{
  if (!source || !c || !out || !bytes || !frames || frames > UINT32_MAX || !fps_num || !fps_den || !key_interval || !cats_vpx__valid_range(range, 1) || !cats_vpx__vp9_valid_depth(depth) || c->quant_index > 255 || lambda > 65535 || mode > 1 || (webm != 0 && webm != 1) || !cats_vpx__vp9_grid_valid_v1601(c->width, c->height, log2cols, log2rows) || (quant ? quant_count != frames : quant_count != 0))return -1;
  if (webm && (fps_num > 1000000 || fps_den > 1000000 || (uint64_t)fps_num > 1000ull * fps_den))return -1;
  size_t fs = cats_vpx_vp9_frame_samples(c->width, c->height, chroma), sb = depth == 8 ? 1 : 2;
  if (!fs || frames > SIZE_MAX / fs / sb || samples != fs * frames || !cats_vpx__vp9_valid_samples(source, samples, depth))return -1;
  for (size_t i = 0; quant && i < frames; i++)if (quant[i].q > 255 || !cats_vpx__vp9_delta_valid(&quant[i].delta))return -1;
  size_t fb = fs * sb;
  unsigned layout = log2cols | (log2rows << 3), slot = 0;
  int rc = -2;
  cats_vpx_vp9_lookahead_stats_v1604 st;
  memset(&st, 0, sizeof(st));
  st.coding.base.frames = frames;
  cats_vpx__bool ivf = {NULL, 0, 0, 0, 0, 0, 0};
  uint8_t ih[32] = {0},*past = NULL,*rec = NULL;
  cats_vpx__vp9_picture_v1604 a, b, h, m;
  memset(&a, 0, sizeof(a));
  memset(&b, 0, sizeof(b));
  memset(&h, 0, sizeof(h));
  memset(&m, 0, sizeof(m));
  if (reconstructed) {
    rec = (uint8_t*)malloc(samples * sb);
    if (!rec)goto fail;
  }
  memcpy(ih, "DKIF", 4);
  cats_vpx__le(ih + 6, 32, 2);
  memcpy(ih + 8, "VP90", 4);
  cats_vpx__le(ih + 12, c->width, 2);
  cats_vpx__le(ih + 14, c->height, 2);
  cats_vpx__le(ih + 16, fps_num, 4);
  cats_vpx__le(ih + 20, fps_den, 4);
  cats_vpx__le(ih + 24, frames, 4);
  cats_vpx__eb_data(&ivf, ih, 32);
  if (ivf.bad)goto fail;
  for (size_t i = 0; i < frames;) {
    const uint8_t *src = (const uint8_t*)source + i * fb;
    const cats_vpx_vp9_quant_v1503 *q = quant ? quant + i : NULL;
    int key = (i % key_interval) == 0, pair = !key && i + 1 < frames && (i + 1) % key_interval != 0;
    if (!pair) {
      rc = cats_vpx__vp9_picture_v1604_encode(&a, src, key ? NULL : past, fs, fb, c, q, range, depth, chroma, layout, slot, 1u << slot, 1, 0, 1, &st.trials);
      if (rc)goto fail;
      rc = cats_vpx__vp9_append_v1604(&ivf, i, a.p, a.n, NULL, 0, NULL);
      if (rc)goto fail;
      if (key)slot = 0;
      cats_vpx__vp9_lookahead_count_v1604(&st, &a);
      if (rec)memcpy(rec + i * fb, a.rec, fb);
      free(past);
      past = a.rec;
      a.rec = NULL;
      cats_vpx__vp9_picture_free_v1604(&a);
      i++;
      continue;
    }
    const uint8_t *next = src + fb;
    const cats_vpx_vp9_quant_v1503 *nq = q ? q + 1 : NULL;
    unsigned future = slot ^ 1u;
    st.pairs++;
    if (mode == CATS_VPX_VP9_LOOKAHEAD_ADAPT_V1604) {
      rc = cats_vpx__vp9_picture_v1604_encode(&a, src, past, fs, fb, c, q, range, depth, chroma, layout, slot, 1u << slot, 1, 0, 1, &st.trials);
      if (rc)goto fail;
      rc = cats_vpx__vp9_picture_v1604_encode(&b, next, a.rec, fs, fb, c, nq, range, depth, chroma, layout, slot, 1u << slot, 1, 0, 1, &st.trials);
      if (rc)goto fail;
    }
    /* Encode next display picture first, updating another reference slot. */
    rc = cats_vpx__vp9_picture_v1604_encode(&h, next, past, fs, fb, c, nq, range, depth, chroma, layout, slot, 1u << future, 0, 0, 0, &st.trials);
    if (rc)goto fail;
    rc = cats_vpx__vp9_picture_v1604_encode(&m, src, h.rec, fs, fb, c, q, range, depth, chroma, layout, future, 0, 1, 1, 0, &st.trials);
    if (rc)goto fail;
    uint8_t show[2], idx[10];
    size_t sn = cats_vpx__vp9_show_packet_v1603(show, depth, chroma, future), in = cats_vpx__vp9_pair_index_v1604(idx, h.n, m.n);
    if (!in || h.n > UINT32_MAX - in || m.n > UINT32_MAX - in - h.n) {
      rc = -2;
      goto fail;
    }
    uint64_t nr = (uint64_t)h.n + m.n + in + sn, nd = cats_vpx__vp9_dist_v1602(src, m.rec, fs, depth) + cats_vpx__vp9_dist_v1602(next, h.rec, fs, depth);
    int reorder = mode == CATS_VPX_VP9_LOOKAHEAD_FORCE_V1604;
    if (!reorder) {
      uint64_t ar = (uint64_t)a.n + b.n, ad = cats_vpx__vp9_dist_v1602(src, a.rec, fs, depth) + cats_vpx__vp9_dist_v1602(next, b.rec, fs, depth), j = nd + (uint64_t)lambda * nr, k = ad + (uint64_t)lambda * ar;
      reorder = j < k || (j == k && nr < ar);
    }
    if (reorder) {
      rc = cats_vpx__vp9_append_v1604(&ivf, i, h.p, h.n, m.p, m.n, &st.superframe_index_bytes);
      if (rc)goto fail;
      rc = cats_vpx__vp9_append_v1604(&ivf, i + 1, show, sn, NULL, 0, NULL);
      if (rc)goto fail;
      cats_vpx__vp9_lookahead_count_v1604(&st, &h);
      cats_vpx__vp9_lookahead_count_v1604(&st, &m);
      st.hidden_frames++;
      st.future_refs++;
      st.shown_existing++;
      if (rec) {
        memcpy(rec + i * fb, m.rec, fb);
        memcpy(rec + (i + 1)*fb, h.rec, fb);
      }
      free(past);
      past = h.rec;
      h.rec = NULL;
      slot = future;
    } else {
      rc = cats_vpx__vp9_append_v1604(&ivf, i, a.p, a.n, NULL, 0, NULL);
      if (rc)goto fail;
      rc = cats_vpx__vp9_append_v1604(&ivf, i + 1, b.p, b.n, NULL, 0, NULL);
      if (rc)goto fail;
      cats_vpx__vp9_lookahead_count_v1604(&st, &a);
      cats_vpx__vp9_lookahead_count_v1604(&st, &b);
      if (rec) {
        memcpy(rec + i * fb, a.rec, fb);
        memcpy(rec + (i + 1)*fb, b.rec, fb);
      }
      free(past);
      past = b.rec;
      b.rec = NULL;
    }
    cats_vpx__vp9_picture_free_v1604(&a);
    cats_vpx__vp9_picture_free_v1604(&b);
    cats_vpx__vp9_picture_free_v1604(&h);
    cats_vpx__vp9_picture_free_v1604(&m);
    i += 2;
  }
  free(past);
  past = NULL;
  st.coding.base.bytes = ivf.n;
  if (webm) {
    uint8_t *p = NULL;
    size_t n = 0;
    rc = cats_vpx__webm_from_ivf(ivf.p, ivf.n, frames, c, fps_num, fps_den, 1, &p, &n, &st.coding.base);
    ivf.p = NULL;
    if (rc)goto fail;
    ivf.p = p;
    ivf.n = n;
  }
  *out = ivf.p;
  *bytes = ivf.n;
  if (stats) * stats = st;
  if (reconstructed) * reconstructed = rec;
  return 0;
fail: free(past);
  free(rec);
  free(ivf.p);
  cats_vpx__vp9_picture_free_v1604(&a);
  cats_vpx__vp9_picture_free_v1604(&b);
  cats_vpx__vp9_picture_free_v1604(&h);
  cats_vpx__vp9_picture_free_v1604(&m);
  return rc;
}
/* Exact whole-file budget including mux and superframe bytes. Try base Q
 * in ascending order, optionally with per-display-picture signed deltas.
 * Offline exhaustive search: up to 256 encodes, no VBV guarantee. */
typedef struct {
  cats_vpx_vp9_lookahead_stats_v1604 coding;
  unsigned selected_q, tested_q;
  size_t budget_bytes;
} cats_vpx_vp9_lookahead_budget_stats_v1604;
static inline int cats_vpx_encode_vp9_lookahead_budget_v1604(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, unsigned q_min, unsigned q_max, size_t max_bytes, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, unsigned mode, uint8_t **out, size_t *bytes, cats_vpx_vp9_lookahead_budget_stats_v1604 *stats, void **reconstructed)
{
  if (!c || !source || !frames || frames > UINT32_MAX || !out || !bytes || !max_bytes || q_min > q_max || q_max > 255 || (delta ? delta_count != frames : delta_count != 0) || frames > SIZE_MAX / sizeof(cats_vpx_vp9_quant_v1503))return -1;
  size_t fs = cats_vpx_vp9_frame_samples(c->width, c->height, chroma), sb = depth == 8 ? 1 : 2;
  if (!cats_vpx__vp9_valid_depth(depth) || !fs || frames > SIZE_MAX / fs / sb || samples != fs * frames || !fps_num || !fps_den || !key_interval || !cats_vpx__valid_range(range, 1) || lambda > 65535 || mode > 1 || (webm != 0 && webm != 1) || !cats_vpx__vp9_grid_valid_v1601(c->width, c->height, log2cols, log2rows))return -1;
  if (webm && (fps_num > 1000000 || fps_den > 1000000 || (uint64_t)fps_num > 1000ull * fps_den))return -1;
  for (size_t i = 0; delta && i < frames; i++)if (!cats_vpx__vp9_delta_valid(delta + i))return -1;
  cats_vpx_vp9_quant_v1503 *plan = NULL;
  cats_vpx_config cfg = *c;
  if (delta) {
    plan = (cats_vpx_vp9_quant_v1503*)malloc(frames * sizeof(*plan));
    if (!plan)return -2;
    for (size_t i = 0; i < frames; i++)plan[i].delta = delta[i];
  }
  for (unsigned q = q_min; q <= q_max; q++) {
    uint8_t *p = NULL;
    void *rec = NULL;
    size_t n = 0;
    cats_vpx_vp9_lookahead_budget_stats_v1604 st;
    memset(&st, 0, sizeof(st));
    cfg.quant_index = q;
    for (size_t i = 0; plan && i < frames; i++)plan[i].q = q;
    int rc = cats_vpx_encode_vp9_lookahead_v1604(source, samples, frames, &cfg, fps_num, fps_den, key_interval, range, depth, chroma, plan, plan ? frames : 0, lambda, webm, log2cols, log2rows, mode, &p, &n, &st.coding, reconstructed ? &rec : NULL);
    if (rc) {
      free(plan);
      return rc;
    }
    if (n <= max_bytes) {
      free(plan);
      st.selected_q = q;
      st.tested_q = q - q_min + 1;
      st.budget_bytes = max_bytes;
      *out = p;
      *bytes = n;
      if (stats) * stats = st;
      if (reconstructed) * reconstructed = rec;
      return 0;
    }
    free(p);
    free(rec);
  }
  free(plan);
  return -4;
}
/* v1605: combine eight persistent reference slots and one-picture lookahead.
 * Keep the GOP key in slot 0; rotate slots 1..7 by display position.
 * Each speculative pair uses a borrowed slot view. Commit only the winner.
 * Each coded unit still uses one reference (no compound prediction).
 */
static inline unsigned cats_vpx__vp9_write_slot_v1605(size_t pos)
{
  return 1u+(unsigned)((pos - 1) % 7);
}
static inline int cats_vpx__vp9_pick_picture_v1605(cats_vpx__vp9_picture_v1604 *best, const uint8_t *src, uint8_t *const *slots, size_t fs, size_t fb, const cats_vpx_config *c, const cats_vpx_vp9_quant_v1503 *q, unsigned range, unsigned depth, unsigned chroma, unsigned layout, unsigned refresh, int visible, unsigned lambda, size_t *trials)
{
  if (visible) {
    unsigned j = cats_vpx__vp9_show_match_v1603(src, fb, slots, 255);
    if (j < 8)return cats_vpx__vp9_picture_v1604_encode(best, src, slots[j], fs, fb, c, q, range, depth, chroma, layout, j, 0, 1, 0, 1, trials);
  }
  uint64_t score = UINT64_MAX;
  for (unsigned j = 0; j < 8; j++) {
    if (!slots[j])continue;
    unsigned k = 0;
    while (k < j && slots[k] != slots[j])k++;
    if (k < j)continue;
    cats_vpx__vp9_picture_v1604 t;
    memset(&t, 0, sizeof(t));
    int rc = cats_vpx__vp9_picture_v1604_encode(&t, src, slots[j], fs, fb, c, q, range, depth, chroma, layout, j, refresh, visible, 0, 0, trials);
    if (rc || !t.n || t.n > UINT32_MAX) {
      cats_vpx__vp9_picture_free_v1604(&t);
      return rc ? rc : -2;
    }
    uint64_t s = cats_vpx__vp9_dist_v1602(src, t.rec, fs, depth) + (uint64_t)lambda * t.n;
    if (!best->p || s < score || (s == score && t.n < best->n)) {
      cats_vpx__vp9_picture_free_v1604(best);
      *best = t;
      score = s;
    } else cats_vpx__vp9_picture_free_v1604(&t);
  }
  return best->p ? 0 : -2;
}
/* Transfer a coded reconstruction, but a redisplay never refreshes slots. */
static inline void cats_vpx__vp9_commit_picture_v1605(uint8_t **slots, cats_vpx__vp9_picture_v1604 *pic, unsigned mask)
{
  if (!pic->shown) {
    cats_vpx__vp9_slots_commit_v1602(slots, pic->rec, mask);
    pic->rec = NULL;
  }
}
static inline int cats_vpx_encode_vp9_lookahead_refs_v1605(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_quant_v1503 *quant, size_t quant_count, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, unsigned mode, uint8_t **out, size_t *bytes, cats_vpx_vp9_lookahead_stats_v1604 *stats, void **reconstructed)
{
  if (!source || !c || !out || !bytes || !frames || frames > UINT32_MAX || !fps_num || !fps_den || !key_interval || !cats_vpx__valid_range(range, 1) || !cats_vpx__vp9_valid_depth(depth) || c->quant_index > 255 || lambda > 65535 || mode > 1 || (webm != 0 && webm != 1) || !cats_vpx__vp9_grid_valid_v1601(c->width, c->height, log2cols, log2rows) || (quant ? quant_count != frames : quant_count != 0))return -1;
  if (webm && (fps_num > 1000000 || fps_den > 1000000 || (uint64_t)fps_num > 1000ull * fps_den))return -1;
  size_t fs = cats_vpx_vp9_frame_samples(c->width, c->height, chroma), sb = depth == 8 ? 1 : 2;
  if (!fs || frames > SIZE_MAX / fs / sb || samples != fs * frames || !cats_vpx__vp9_valid_samples(source, samples, depth))return -1;
  for (size_t i = 0; quant && i < frames; i++)if (quant[i].q > 255 || !cats_vpx__vp9_delta_valid(&quant[i].delta))return -1;
  size_t fb = fs * sb;
  unsigned layout = log2cols | (log2rows << 3);
  int rc = -2;
  cats_vpx_vp9_lookahead_stats_v1604 st;
  memset(&st, 0, sizeof(st));
  st.coding.base.frames = frames;
  cats_vpx__bool ivf = {NULL, 0, 0, 0, 0, 0, 0};
  uint8_t ih[32] = {0},*rec = NULL,*slots[8] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
  cats_vpx__vp9_picture_v1604 a, b, h, m;
  memset(&a, 0, sizeof(a));
  memset(&b, 0, sizeof(b));
  memset(&h, 0, sizeof(h));
  memset(&m, 0, sizeof(m));
  if (reconstructed) {
    rec = (uint8_t*)malloc(samples * sb);
    if (!rec)goto fail;
  }
  memcpy(ih, "DKIF", 4);
  cats_vpx__le(ih + 6, 32, 2);
  memcpy(ih + 8, "VP90", 4);
  cats_vpx__le(ih + 12, c->width, 2);
  cats_vpx__le(ih + 14, c->height, 2);
  cats_vpx__le(ih + 16, fps_num, 4);
  cats_vpx__le(ih + 20, fps_den, 4);
  cats_vpx__le(ih + 24, frames, 4);
  cats_vpx__eb_data(&ivf, ih, 32);
  if (ivf.bad)goto fail;
  for (size_t i = 0; i < frames;) {
    const uint8_t *src = (const uint8_t*)source + i * fb;
    const cats_vpx_vp9_quant_v1503 *q = quant ? quant + i : NULL;
    size_t pos = i % key_interval;
    int key = pos == 0, pair = !key && i + 1 < frames && (i + 1) % key_interval != 0;
    unsigned wa = key ? 0 : cats_vpx__vp9_write_slot_v1605(pos), ma = key ? 255u : 1u << wa;
    if (!pair) {
      rc = key ? cats_vpx__vp9_picture_v1604_encode(&a, src, NULL, fs, fb, c, q, range, depth, chroma, layout, 0, 255, 1, 0, 0, &st.trials) : cats_vpx__vp9_pick_picture_v1605(&a, src, slots, fs, fb, c, q, range, depth, chroma, layout, ma, 1, lambda, &st.trials);
      if (rc)goto fail;
      rc = cats_vpx__vp9_append_v1604(&ivf, i, a.p, a.n, NULL, 0, NULL);
      if (rc)goto fail;
      cats_vpx__vp9_lookahead_count_v1604(&st, &a);
      if (rec)memcpy(rec + i * fb, a.rec, fb);
      cats_vpx__vp9_commit_picture_v1605(slots, &a, ma);
      cats_vpx__vp9_picture_free_v1604(&a);
      i++;
      continue;
    }
    const uint8_t *next = src + fb;
    const cats_vpx_vp9_quant_v1503 *nq = q ? q + 1 : NULL;
    unsigned wb = cats_vpx__vp9_write_slot_v1605(pos + 1), mb = 1u << wb;
    st.pairs++;
    if (mode == CATS_VPX_VP9_LOOKAHEAD_ADAPT_V1604) {
      uint8_t *view[8];
      memcpy(view, slots, sizeof(view));
      rc = cats_vpx__vp9_pick_picture_v1605(&a, src, view, fs, fb, c, q, range, depth, chroma, layout, ma, 1, lambda, &st.trials);
      if (rc)goto fail;
      if (!a.shown)view[wa] = a.rec;
      rc = cats_vpx__vp9_pick_picture_v1605(&b, next, view, fs, fb, c, nq, range, depth, chroma, layout, mb, 1, lambda, &st.trials);
      if (rc)goto fail;
    }
    /* Hidden anchor may use any retained past reference. Its paired visible
     * picture references the future slot only and refreshes its own slot.
     * The later redisplay does not overwrite either reconstruction. */
    rc = cats_vpx__vp9_pick_picture_v1605(&h, next, slots, fs, fb, c, nq, range, depth, chroma, layout, mb, 0, lambda, &st.trials);
    if (rc)goto fail;
    rc = cats_vpx__vp9_picture_v1604_encode(&m, src, h.rec, fs, fb, c, q, range, depth, chroma, layout, wb, ma, 1, 1, 0, &st.trials);
    if (rc)goto fail;
    uint8_t show[2], idx[10];
    size_t sn = cats_vpx__vp9_show_packet_v1603(show, depth, chroma, wb), in = cats_vpx__vp9_pair_index_v1604(idx, h.n, m.n);
    if (!in || h.n > UINT32_MAX - in || m.n > UINT32_MAX - in - h.n) {
      rc = -2;
      goto fail;
    }
    uint64_t nr = (uint64_t)h.n + m.n + in + sn, nd = cats_vpx__vp9_dist_v1602(src, m.rec, fs, depth) + cats_vpx__vp9_dist_v1602(next, h.rec, fs, depth);
    int reorder = mode == CATS_VPX_VP9_LOOKAHEAD_FORCE_V1604;
    if (!reorder) {
      uint64_t ar = (uint64_t)a.n + b.n, ad = cats_vpx__vp9_dist_v1602(src, a.rec, fs, depth) + cats_vpx__vp9_dist_v1602(next, b.rec, fs, depth), j = nd + (uint64_t)lambda * nr, k = ad + (uint64_t)lambda * ar;
      reorder = j < k || (j == k && nr < ar);
    }
    if (reorder) {
      rc = cats_vpx__vp9_append_v1604(&ivf, i, h.p, h.n, m.p, m.n, &st.superframe_index_bytes);
      if (rc)goto fail;
      rc = cats_vpx__vp9_append_v1604(&ivf, i + 1, show, sn, NULL, 0, NULL);
      if (rc)goto fail;
      cats_vpx__vp9_lookahead_count_v1604(&st, &h);
      cats_vpx__vp9_lookahead_count_v1604(&st, &m);
      st.hidden_frames++;
      st.future_refs++;
      st.shown_existing++;
      if (rec) {
        memcpy(rec + i * fb, m.rec, fb);
        memcpy(rec + (i + 1)*fb, h.rec, fb);
      }
      cats_vpx__vp9_commit_picture_v1605(slots, &h, mb);
      cats_vpx__vp9_commit_picture_v1605(slots, &m, ma);
    } else {
      rc = cats_vpx__vp9_append_v1604(&ivf, i, a.p, a.n, NULL, 0, NULL);
      if (rc)goto fail;
      rc = cats_vpx__vp9_append_v1604(&ivf, i + 1, b.p, b.n, NULL, 0, NULL);
      if (rc)goto fail;
      cats_vpx__vp9_lookahead_count_v1604(&st, &a);
      cats_vpx__vp9_lookahead_count_v1604(&st, &b);
      if (rec) {
        memcpy(rec + i * fb, a.rec, fb);
        memcpy(rec + (i + 1)*fb, b.rec, fb);
      }
      cats_vpx__vp9_commit_picture_v1605(slots, &a, ma);
      cats_vpx__vp9_commit_picture_v1605(slots, &b, mb);
    }
    cats_vpx__vp9_picture_free_v1604(&a);
    cats_vpx__vp9_picture_free_v1604(&b);
    cats_vpx__vp9_picture_free_v1604(&h);
    cats_vpx__vp9_picture_free_v1604(&m);
    i += 2;
  }
  cats_vpx__vp9_slots_free_v1602(slots);
  st.coding.base.bytes = ivf.n;
  if (webm) {
    uint8_t *p = NULL;
    size_t n = 0;
    rc = cats_vpx__webm_from_ivf(ivf.p, ivf.n, frames, c, fps_num, fps_den, 1, &p, &n, &st.coding.base);
    ivf.p = NULL;
    if (rc)goto fail;
    ivf.p = p;
    ivf.n = n;
  }
  *out = ivf.p;
  *bytes = ivf.n;
  if (stats) * stats = st;
  if (reconstructed) * reconstructed = rec;
  return 0;
fail: cats_vpx__vp9_slots_free_v1602(slots);
  free(rec);
  free(ivf.p);
  cats_vpx__vp9_picture_free_v1604(&a);
  cats_vpx__vp9_picture_free_v1604(&b);
  cats_vpx__vp9_picture_free_v1604(&h);
  cats_vpx__vp9_picture_free_v1604(&m);
  return rc;
}
static inline int cats_vpx_encode_vp9_lookahead_refs_budget_v1605(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, unsigned q_min, unsigned q_max, size_t max_bytes, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, unsigned mode, uint8_t **out, size_t *bytes, cats_vpx_vp9_lookahead_budget_stats_v1604 *stats, void **reconstructed)
{
  if (!c || !source || !frames || frames > UINT32_MAX || !out || !bytes || !max_bytes || q_min > q_max || q_max > 255 || (delta ? delta_count != frames : delta_count != 0) || frames > SIZE_MAX / sizeof(cats_vpx_vp9_quant_v1503))return -1;
  size_t fs = cats_vpx_vp9_frame_samples(c->width, c->height, chroma), sb = depth == 8 ? 1 : 2;
  if (!cats_vpx__vp9_valid_depth(depth) || !fs || frames > SIZE_MAX / fs / sb || samples != fs * frames || !fps_num || !fps_den || !key_interval || !cats_vpx__valid_range(range, 1) || lambda > 65535 || mode > 1 || (webm != 0 && webm != 1) || !cats_vpx__vp9_grid_valid_v1601(c->width, c->height, log2cols, log2rows))return -1;
  if (webm && (fps_num > 1000000 || fps_den > 1000000 || (uint64_t)fps_num > 1000ull * fps_den))return -1;
  for (size_t i = 0; delta && i < frames; i++)if (!cats_vpx__vp9_delta_valid(delta + i))return -1;
  cats_vpx_vp9_quant_v1503 *plan = NULL;
  cats_vpx_config cfg = *c;
  if (delta) {
    plan = (cats_vpx_vp9_quant_v1503*)malloc(frames * sizeof(*plan));
    if (!plan)return -2;
    for (size_t i = 0; i < frames; i++)plan[i].delta = delta[i];
  }
  for (unsigned q = q_min; q <= q_max; q++) {
    uint8_t *p = NULL;
    void *rec = NULL;
    size_t n = 0;
    cats_vpx_vp9_lookahead_budget_stats_v1604 st;
    memset(&st, 0, sizeof(st));
    cfg.quant_index = q;
    for (size_t i = 0; plan && i < frames; i++)plan[i].q = q;
    int rc = cats_vpx_encode_vp9_lookahead_refs_v1605(source, samples, frames, &cfg, fps_num, fps_den, key_interval, range, depth, chroma, plan, plan ? frames : 0, lambda, webm, log2cols, log2rows, mode, &p, &n, &st.coding, reconstructed ? &rec : NULL);
    if (rc) {
      free(plan);
      return rc;
    }
    if (n <= max_bytes) {
      free(plan);
      st.selected_q = q;
      st.tested_q = q - q_min + 1;
      st.budget_bytes = max_bytes;
      *out = p;
      *bytes = n;
      if (stats) * stats = st;
      if (reconstructed) * reconstructed = rec;
      return 0;
    }
    free(p);
    free(rec);
  }
  free(plan);
  return -4;
}
/* v1606: bounded multi-picture lookahead with standard multi-unit VP9
 * superframes. Up to six hidden pictures + one displayed picture, using
 * distinct slots 1..7 and retaining the GOP key in slot 0. Each coded unit
 * chooses one reference (past or future); this is not compound prediction.
 * The adaptive encoder evaluates chronological, reverse-decode, and
 * far-anchor-only groups (one hidden unit, up to six pictures ahead).
 */
#define CATS_VPX_VP9_MAX_LOOKAHEAD_V1606 6u
#define CATS_VPX_VP9_WINDOW_ANCHOR_V1606 2u
static inline size_t cats_vpx__vp9_window_index_v1606(uint8_t idx[34], const size_t *sizes, unsigned count)
{
  if (!idx || !sizes || count < 2 || count > 8)return 0;
  uint32_t max = 0;
  for (unsigned j = 0; j < count; j++) {
    if (!sizes[j] || sizes[j] > UINT32_MAX)return 0;
    if (sizes[j] > max)max = (uint32_t)sizes[j];
  }
  unsigned mag = 1;
  while (max > 255) {
    max >>= 8;
    mag++;
  }
  unsigned mark = 0xc0u | (count - 1) | ((mag - 1) << 3);
  idx[0] = (uint8_t)mark;
  for (unsigned j = 0; j < count; j++)cats_vpx__le(idx + 1 + j * mag, sizes[j], mag);
  idx[1 + count * mag] = (uint8_t)mark;
  return 2 + count * mag;
}
/* The array is in display order; write hidden units in reverse order,
 * then the visible unit. Index sizes are in actual decode order. */
static inline size_t cats_vpx__vp9_window_packet_v1606(const cats_vpx__vp9_picture_v1604 *pics, unsigned count, uint8_t idx[34], size_t *index_n)
{
  if (!count || count > 7)return 0;
  size_t sizes[8], total = 0, in = 0;
  for (unsigned j = 0; j < count; j++) {
    const cats_vpx__vp9_picture_v1604 *p = pics + count - 1 - j;
    if (!p->p || !p->n || p->n > UINT32_MAX - total)return 0;
    sizes[j] = p->n;
    total += p->n;
  }
  if (count > 1) {
    in = cats_vpx__vp9_window_index_v1606(idx, sizes, count);
    if (!in || in > UINT32_MAX - total)return 0;
  }
  *index_n = in;
  return total + in;
}
static inline int cats_vpx__vp9_window_append_v1606(cats_vpx__bool *buf, size_t pts, const cats_vpx__vp9_picture_v1604 *pics, unsigned count, size_t *index_bytes)
{
  uint8_t idx[34], fh[12];
  size_t in = 0, n = cats_vpx__vp9_window_packet_v1606(pics, count, idx, &in);
  if (!n)return -2;
  cats_vpx__le(fh, n, 4);
  cats_vpx__le(fh + 4, pts, 8);
  cats_vpx__eb_data(buf, fh, 12);
  for (unsigned j = count; j > 0; j--)cats_vpx__eb_data(buf, pics[j - 1].p, pics[j - 1].n);
  if (in)cats_vpx__eb_data(buf, idx, in);
  if (buf->bad)return -2;
  if (index_bytes) * index_bytes += in;
  return 0;
}
static inline int cats_vpx__vp9_window_pick_lf_v1607(cats_vpx__vp9_picture_v1604 *best, const uint8_t *src, uint8_t *const *slots, size_t fs, size_t fb, const cats_vpx_config *c, const cats_vpx_vp9_quant_v1503 *q, unsigned range, unsigned depth, unsigned chroma, unsigned layout, unsigned refresh, int visible, unsigned future_mask, unsigned lambda, size_t *trials, unsigned *used_future, unsigned lf)
{
  *used_future = 0;
  if (visible) {
    unsigned j = cats_vpx__vp9_show_match_v1603(src, fb, slots, 255);
    if (j < 8)return cats_vpx__vp9_picture_lf_v1607(best, src, slots[j], fs, fb, c, q, range, depth, chroma, layout, j, 0, 1, 0, 1, trials, lf);
  }
  uint64_t score = UINT64_MAX;
  for (unsigned j = 0; j < 8; j++) {
    if (!slots[j])continue;
    unsigned future = (future_mask >> j) & 1u, k = 0;
    while (k < j && (slots[k] != slots[j] || ((future_mask >> k) & 1u) != future))k++;
    if (k < j)continue;
    cats_vpx__vp9_picture_v1604 t;
    memset(&t, 0, sizeof(t));
    int rc = cats_vpx__vp9_picture_lf_v1607(&t, src, slots[j], fs, fb, c, q, range, depth, chroma, layout, j, refresh, visible, future, 0, trials, lf);
    if (rc || !t.n || t.n > UINT32_MAX) {
      cats_vpx__vp9_picture_free_v1604(&t);
      return rc ? rc : -2;
    }
    uint64_t s = cats_vpx__vp9_dist_v1602(src, t.rec, fs, depth) + (uint64_t)lambda * t.n;
    if (!best->p || s < score || (s == score && t.n < best->n)) {
      cats_vpx__vp9_picture_free_v1604(best);
      *best = t;
      score = s;
      *used_future = future;
    } else cats_vpx__vp9_picture_free_v1604(&t);
  }
  return best->p ? 0 : -2;
}
static inline int cats_vpx__vp9_window_pick_v1606(cats_vpx__vp9_picture_v1604 *best, const uint8_t *src, uint8_t *const *slots, size_t fs, size_t fb, const cats_vpx_config *c, const cats_vpx_vp9_quant_v1503 *q, unsigned range, unsigned depth, unsigned chroma, unsigned layout, unsigned refresh, int visible, unsigned future_mask, unsigned lambda, size_t *trials, unsigned *used_future)
{
  return cats_vpx__vp9_window_pick_lf_v1607(best, src, slots, fs, fb, c, q, range, depth, chroma, layout, refresh, visible, future_mask, lambda, trials, used_future, 0);
}
/* Statistics: pairs counts eligible groups of >=2 pictures; hidden_frames
 * counts hidden coded units; future_refs counts coded units with future
 * reference sign bias (including hidden units). shown_existing includes
 * the scheduled redisplays and any exact matches. No hidden unit crosses
 * a GOP boundary, and every input timestamp has one displayed picture.
 * lookahead=0 disables reordering, 1..6 gives max future pictures/group.
 * mode=0 compares group-local SSE + lambda*payload bytes; mode=1 forces
 * reverse coding, mode=2 forces only the farthest hidden anchor. Neither
 * forced mode requires that a coded picture actually choose a future ref.
 */
static inline int cats_vpx__vp9_window_lf_v1607(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_quant_v1503 *quant, size_t quant_count, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, unsigned mode, unsigned lookahead, uint8_t **out, size_t *bytes, cats_vpx_vp9_lookahead_stats_v1604 *stats, void **reconstructed, unsigned lf)
{
  if (!source || !c || !out || !bytes || !frames || frames > UINT32_MAX || !fps_num || !fps_den || !key_interval || !cats_vpx__valid_range(range, 1) || !cats_vpx__vp9_valid_depth(depth) || c->quant_index > 255 || lambda > 65535 || mode > 2 || lookahead > CATS_VPX_VP9_MAX_LOOKAHEAD_V1606 || (webm != 0 && webm != 1) || !cats_vpx__vp9_grid_valid_v1601(c->width, c->height, log2cols, log2rows) || (quant ? quant_count != frames : quant_count != 0))return -1;
  if (webm && (fps_num > 1000000 || fps_den > 1000000 || (uint64_t)fps_num > 1000ull * fps_den))return -1;
  size_t fs = cats_vpx_vp9_frame_samples(c->width, c->height, chroma), sb = depth == 8 ? 1 : 2;
  if (!fs || frames > SIZE_MAX / fs / sb || samples != fs * frames || !cats_vpx__vp9_valid_samples(source, samples, depth))return -1;
  for (size_t i = 0; quant && i < frames; i++)if (quant[i].q > 255 || !cats_vpx__vp9_delta_valid(&quant[i].delta))return -1;
  size_t fb = fs * sb;
  unsigned layout = log2cols | (log2rows << 3);
  int rc = -2;
  cats_vpx_vp9_lookahead_stats_v1604 st;
  memset(&st, 0, sizeof(st));
  st.coding.base.frames = frames;
  cats_vpx__bool ivf = {NULL, 0, 0, 0, 0, 0, 0};
  uint8_t ih[32] = {0},*rec = NULL,*slots[8] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
  cats_vpx__vp9_picture_v1604 a[7], r[7], s[7];
  memset(a, 0, sizeof(a));
  memset(r, 0, sizeof(r));
  memset(s, 0, sizeof(s));
  if (reconstructed) {
    rec = (uint8_t*)malloc(samples * sb);
    if (!rec)goto fail;
  }
  memcpy(ih, "DKIF", 4);
  cats_vpx__le(ih + 6, 32, 2);
  memcpy(ih + 8, "VP90", 4);
  cats_vpx__le(ih + 12, c->width, 2);
  cats_vpx__le(ih + 14, c->height, 2);
  cats_vpx__le(ih + 16, fps_num, 4);
  cats_vpx__le(ih + 20, fps_den, 4);
  cats_vpx__le(ih + 24, frames, 4);
  cats_vpx__eb_data(&ivf, ih, 32);
  if (ivf.bad)goto fail;
  for (size_t i = 0; i < frames;) {
    const uint8_t *src = (const uint8_t*)source + i * fb;
    const cats_vpx_vp9_quant_v1503 *q = quant ? quant + i : NULL;
    size_t pos = i % key_interval;
    if (!pos) {
      rc = cats_vpx__vp9_picture_lf_v1607(a, src, NULL, fs, fb, c, q, range, depth, chroma, layout, 0, 255, 1, 0, 0, &st.trials, lf);
      if (rc)goto fail;
      rc = cats_vpx__vp9_append_v1604(&ivf, i, a[0].p, a[0].n, NULL, 0, NULL);
      if (rc)goto fail;
      cats_vpx__vp9_lookahead_count_v1604(&st, a);
      if (rec)memcpy(rec + i * fb, a[0].rec, fb);
      cats_vpx__vp9_commit_picture_v1605(slots, a, 255);
      cats_vpx__vp9_picture_free_v1604(a);
      i++;
      continue;
    }
    size_t remain = frames - i;
    if (remain > key_interval - pos)remain = key_interval - pos;
    unsigned n = lookahead + 1;
    if (n > remain)n = (unsigned)remain;
    unsigned w[7], used[7] = {0}, anchor_used[7] = {0}, future_mask = 0;
    uint8_t *view[8];
    uint64_t ar = 0, ad = 0, rr = 0, rd = 0, sr = 0, sd = 0;
    for (unsigned j = 0; j < n; j++)w[j] = cats_vpx__vp9_write_slot_v1605(pos + j);
    if (n > 1)st.pairs++;
    if (n == 1 || mode == CATS_VPX_VP9_LOOKAHEAD_ADAPT_V1604) {
      memcpy(view, slots, sizeof(view));
      for (unsigned j = 0; j < n; j++) {
        rc = cats_vpx__vp9_window_pick_lf_v1607(a + j, src + j * fb, view, fs, fb, c, q ? q + j : NULL, range, depth, chroma, layout, 1u << w[j], 1, 0, lambda, &st.trials, used + j, lf);
        if (rc)goto fail;
        if (!a[j].shown)view[w[j]] = a[j].rec;
        ar += a[j].n;
        ad += cats_vpx__vp9_dist_v1602(src + j * fb, a[j].rec, fs, depth);
      }
    }
    unsigned choice = 0;
    uint64_t best_score = ad + (uint64_t)lambda * ar, best_rate = ar;
    if (n > 1 && mode != CATS_VPX_VP9_WINDOW_ANCHOR_V1606) {
      memcpy(view, slots, sizeof(view));
      for (unsigned j = n; j > 0;) {
        --j;
        rc = cats_vpx__vp9_window_pick_lf_v1607(r + j, src + j * fb, view, fs, fb, c, q ? q + j : NULL, range, depth, chroma, layout, 1u << w[j], j == 0, future_mask, lambda, &st.trials, used + j, lf);
        if (rc)goto fail;
        if (!r[j].shown) {
          view[w[j]] = r[j].rec;
          future_mask |= 1u << w[j];
        }
        rd += cats_vpx__vp9_dist_v1602(src + j * fb, r[j].rec, fs, depth);
      }
      uint8_t idx[34], show[2];
      size_t in = 0, packet = cats_vpx__vp9_window_packet_v1606(r, n, idx, &in);
      if (!packet) {
        rc = -2;
        goto fail;
      }
      rr = (uint64_t)packet + (n - 1) * cats_vpx__vp9_show_packet_v1603(show, depth, chroma, w[1]);
      uint64_t j = rd + (uint64_t)lambda * rr;
      if (mode == CATS_VPX_VP9_LOOKAHEAD_FORCE_V1604 || j < best_score || (j == best_score && rr < best_rate)) {
        choice = 1;
        best_score = j;
        best_rate = rr;
      }
    }
    /* The far-anchor candidate avoids the cost and peak packet size of
     * hiding every intervening picture. The intervening visible pictures
     * may use the far future anchor or any retained past reconstruction. */
    if (n > 1 && (mode == CATS_VPX_VP9_WINDOW_ANCHOR_V1606 || (mode == 0 && n > 2))) {
      memcpy(view, slots, sizeof(view));
      unsigned last = n - 1;
      rc = cats_vpx__vp9_window_pick_lf_v1607(s + last, src + last * fb, view, fs, fb, c, q ? q + last : NULL, range, depth, chroma, layout, 1u << w[last], 0, 0, lambda, &st.trials, anchor_used + last, lf);
      if (rc)goto fail;
      view[w[last]] = s[last].rec;
      future_mask = 1u << w[last];
      sr = s[last].n;
      sd = cats_vpx__vp9_dist_v1602(src + last * fb, s[last].rec, fs, depth);
      for (unsigned j = 0; j < last; j++) {
        rc = cats_vpx__vp9_window_pick_lf_v1607(s + j, src + j * fb, view, fs, fb, c, q ? q + j : NULL, range, depth, chroma, layout, 1u << w[j], 1, future_mask, lambda, &st.trials, anchor_used + j, lf);
        if (rc)goto fail;
        if (!s[j].shown)view[w[j]] = s[j].rec;
        sr += s[j].n;
        sd += cats_vpx__vp9_dist_v1602(src + j * fb, s[j].rec, fs, depth);
      }
      uint8_t idx[10], show[2];
      size_t in = cats_vpx__vp9_pair_index_v1604(idx, s[last].n, s[0].n);
      if (!in || s[last].n > UINT32_MAX - in || s[0].n > UINT32_MAX - in - s[last].n) {
        rc = -2;
        goto fail;
      }
      sr += in + cats_vpx__vp9_show_packet_v1603(show, depth, chroma, w[last]);
      uint64_t j = sd + (uint64_t)lambda * sr;
      if (mode == CATS_VPX_VP9_WINDOW_ANCHOR_V1606 || j < best_score || (j == best_score && sr < best_rate)) {
        choice = 2;
      }
    }
    if (choice == 1) {
      rc = cats_vpx__vp9_window_append_v1606(&ivf, i, r, n, &st.superframe_index_bytes);
      if (rc)goto fail;
      for (unsigned j = 1; j < n; j++) {
        uint8_t show[2];
        size_t sn = cats_vpx__vp9_show_packet_v1603(show, depth, chroma, w[j]);
        rc = cats_vpx__vp9_append_v1604(&ivf, i + j, show, sn, NULL, 0, NULL);
        if (rc)goto fail;
      }
      st.hidden_frames += n - 1;
      st.shown_existing += n - 1;
      for (unsigned j = n; j > 0;) {
        --j;
        cats_vpx__vp9_lookahead_count_v1604(&st, r + j);
        st.future_refs += used[j];
        if (rec)memcpy(rec + (i + j) * fb, r[j].rec, fb);
        cats_vpx__vp9_commit_picture_v1605(slots, r + j, 1u << w[j]);
      }
    } else if (choice == 2) {
      unsigned last = n - 1;
      uint8_t show[2];
      size_t sn = cats_vpx__vp9_show_packet_v1603(show, depth, chroma, w[last]);
      rc = cats_vpx__vp9_append_v1604(&ivf, i, s[last].p, s[last].n, s[0].p, s[0].n, &st.superframe_index_bytes);
      if (rc)goto fail;
      for (unsigned j = 1; j < last; j++) {
        rc = cats_vpx__vp9_append_v1604(&ivf, i + j, s[j].p, s[j].n, NULL, 0, NULL);
        if (rc)goto fail;
      }
      rc = cats_vpx__vp9_append_v1604(&ivf, i + last, show, sn, NULL, 0, NULL);
      if (rc)goto fail;
      st.hidden_frames++;
      st.shown_existing++;
      cats_vpx__vp9_lookahead_count_v1604(&st, s + last);
      if (rec)memcpy(rec + (i + last) * fb, s[last].rec, fb);
      cats_vpx__vp9_commit_picture_v1605(slots, s + last, 1u << w[last]);
      for (unsigned j = 0; j < last; j++) {
        cats_vpx__vp9_lookahead_count_v1604(&st, s + j);
        st.future_refs += anchor_used[j];
        if (rec)memcpy(rec + (i + j) * fb, s[j].rec, fb);
        cats_vpx__vp9_commit_picture_v1605(slots, s + j, 1u << w[j]);
      }
    } else {
      for (unsigned j = 0; j < n; j++) {
        rc = cats_vpx__vp9_append_v1604(&ivf, i + j, a[j].p, a[j].n, NULL, 0, NULL);
        if (rc)goto fail;
        cats_vpx__vp9_lookahead_count_v1604(&st, a + j);
        if (rec)memcpy(rec + (i + j) * fb, a[j].rec, fb);
        cats_vpx__vp9_commit_picture_v1605(slots, a + j, 1u << w[j]);
      }
    }
    for (unsigned j = 0; j < n; j++) {
      cats_vpx__vp9_picture_free_v1604(a + j);
      cats_vpx__vp9_picture_free_v1604(r + j);
      cats_vpx__vp9_picture_free_v1604(s + j);
    }
    i += n;
  }
  cats_vpx__vp9_slots_free_v1602(slots);
  st.coding.base.bytes = ivf.n;
  if (webm) {
    uint8_t *p = NULL;
    size_t n = 0;
    rc = cats_vpx__webm_from_ivf(ivf.p, ivf.n, frames, c, fps_num, fps_den, 1, &p, &n, &st.coding.base);
    ivf.p = NULL;
    if (rc)goto fail;
    ivf.p = p;
    ivf.n = n;
  }
  *out = ivf.p;
  *bytes = ivf.n;
  if (stats) * stats = st;
  if (reconstructed) * reconstructed = rec;
  return 0;
fail: cats_vpx__vp9_slots_free_v1602(slots);
  free(rec);
  free(ivf.p);
  for (unsigned j = 0; j < 7; j++) {
    cats_vpx__vp9_picture_free_v1604(a + j);
    cats_vpx__vp9_picture_free_v1604(r + j);
    cats_vpx__vp9_picture_free_v1604(s + j);
  }
  return rc;
}
static inline int cats_vpx_encode_vp9_window_v1606(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_quant_v1503 *quant, size_t quant_count, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, unsigned mode, unsigned lookahead, uint8_t **out, size_t *bytes, cats_vpx_vp9_lookahead_stats_v1604 *stats, void **reconstructed)
{
  return cats_vpx__vp9_window_lf_v1607(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, quant, quant_count, lambda, webm, log2cols, log2rows, mode, lookahead, out, bytes, stats, reconstructed, 0);
}
/* Opt-in loop filter: level 0..63, sharpness 0..7; level 0 preserves
 * the v1606 stream. Effective lossless pictures force filter off.
 * Reconstruction and all reference slots contain filtered samples. */
static inline int cats_vpx_encode_vp9_filter_v1607(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_quant_v1503 *quant, size_t quant_count, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, unsigned mode, unsigned lookahead, unsigned level, unsigned sharpness, uint8_t **out, size_t *bytes, cats_vpx_vp9_lookahead_stats_v1604 *stats, void **reconstructed)
{
  if (level > 63 || sharpness > 7)return -1;
  return cats_vpx__vp9_window_lf_v1607(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, quant, quant_count, lambda, webm, log2cols, log2rows, mode, lookahead, out, bytes, stats, reconstructed, level ? ((level << 4) | (sharpness << 1)) : 0);
}
static inline int cats_vpx_encode_vp9_adaptive_filter_v1608(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_quant_v1503 *quant, size_t quant_count, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, unsigned mode, unsigned lookahead, unsigned level, unsigned sharpness, unsigned step, uint8_t **out, size_t *bytes, cats_vpx_vp9_lookahead_stats_v1604 *stats, void **reconstructed)
{
  if (level > 63 || sharpness > 7 || !step || step > 63)return -1;
  return cats_vpx__vp9_window_lf_v1607(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, quant, quant_count, lambda, webm, log2cols, log2rows, mode, lookahead, out, bytes, stats, reconstructed, level ? (CATS_VPX__LF_AUTO_V1608 | (step << 10) | (level << 4) | (sharpness << 1)) : 0);
}
/* v1609: joint level and sharpness search; mask bit s enables sharpness s. */
static inline int cats_vpx_encode_vp9_joint_filter_v1609(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_quant_v1503 *quant, size_t quant_count, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, unsigned mode, unsigned lookahead, unsigned level, unsigned sharpness_mask, unsigned step, uint8_t **out, size_t *bytes, cats_vpx_vp9_lookahead_stats_v1604 *stats, void **reconstructed)
{
  if (level > 63 || !sharpness_mask || sharpness_mask > 255 || !step || step > 63)return -1;
  return cats_vpx__vp9_window_lf_v1607(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, quant, quant_count, lambda, webm, log2cols, log2rows, mode, lookahead, out, bytes, stats, reconstructed, level ? (CATS_VPX__LF_AUTO_V1608 | (step << 10) | (level << 4) | (sharpness_mask << 17)) : 0);
}
/* Exact file-cap search, including the complete mux and multi-unit indexes. */
static inline int cats_vpx__vp9_window_budget_lf_v1607(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, unsigned q_min, unsigned q_max, size_t max_bytes, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, unsigned mode, unsigned lookahead, uint8_t **out, size_t *bytes, cats_vpx_vp9_lookahead_budget_stats_v1604 *stats, void **reconstructed, unsigned lf)
{
  if (!c || !source || !frames || frames > UINT32_MAX || !out || !bytes || !max_bytes || q_min > q_max || q_max > 255 || (delta ? delta_count != frames : delta_count != 0) || frames > SIZE_MAX / sizeof(cats_vpx_vp9_quant_v1503))return -1;
  size_t fs = cats_vpx_vp9_frame_samples(c->width, c->height, chroma), sb = depth == 8 ? 1 : 2;
  if (!cats_vpx__vp9_valid_depth(depth) || !fs || frames > SIZE_MAX / fs / sb || samples != fs * frames || !fps_num || !fps_den || !key_interval || !cats_vpx__valid_range(range, 1) || lambda > 65535 || mode > 2 || lookahead > CATS_VPX_VP9_MAX_LOOKAHEAD_V1606 || (webm != 0 && webm != 1) || !cats_vpx__vp9_grid_valid_v1601(c->width, c->height, log2cols, log2rows))return -1;
  if (webm && (fps_num > 1000000 || fps_den > 1000000 || (uint64_t)fps_num > 1000ull * fps_den))return -1;
  for (size_t i = 0; delta && i < frames; i++)if (!cats_vpx__vp9_delta_valid(delta + i))return -1;
  cats_vpx_vp9_quant_v1503 *plan = NULL;
  cats_vpx_config cfg = *c;
  if (delta) {
    plan = (cats_vpx_vp9_quant_v1503*)malloc(frames * sizeof(*plan));
    if (!plan)return -2;
    for (size_t i = 0; i < frames; i++)plan[i].delta = delta[i];
  }
  for (unsigned q = q_min; q <= q_max; q++) {
    uint8_t *p = NULL;
    void *rec = NULL;
    size_t n = 0;
    cats_vpx_vp9_lookahead_budget_stats_v1604 st;
    memset(&st, 0, sizeof(st));
    cfg.quant_index = q;
    for (size_t i = 0; plan && i < frames; i++)plan[i].q = q;
    int rc = cats_vpx__vp9_window_lf_v1607(source, samples, frames, &cfg, fps_num, fps_den, key_interval, range, depth, chroma, plan, plan ? frames : 0, lambda, webm, log2cols, log2rows, mode, lookahead, &p, &n, &st.coding, reconstructed ? &rec : NULL, lf);
    if (rc) {
      free(plan);
      return rc;
    }
    if (n <= max_bytes) {
      free(plan);
      st.selected_q = q;
      st.tested_q = q - q_min + 1;
      st.budget_bytes = max_bytes;
      *out = p;
      *bytes = n;
      if (stats) * stats = st;
      if (reconstructed) * reconstructed = rec;
      return 0;
    }
    free(p);
    free(rec);
  }
  free(plan);
  return -4;
}
static inline int cats_vpx_encode_vp9_window_budget_v1606(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, unsigned q_min, unsigned q_max, size_t max_bytes, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, unsigned mode, unsigned lookahead, uint8_t **out, size_t *bytes, cats_vpx_vp9_lookahead_budget_stats_v1604 *stats, void **reconstructed)
{
  return cats_vpx__vp9_window_budget_lf_v1607(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, delta, delta_count, q_min, q_max, max_bytes, lambda, webm, log2cols, log2rows, mode, lookahead, out, bytes, stats, reconstructed, 0);
}
static inline int cats_vpx_encode_vp9_filter_budget_v1607(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, unsigned q_min, unsigned q_max, size_t max_bytes, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, unsigned mode, unsigned lookahead, unsigned level, unsigned sharpness, uint8_t **out, size_t *bytes, cats_vpx_vp9_lookahead_budget_stats_v1604 *stats, void **reconstructed)
{
  if (level > 63 || sharpness > 7)return -1;
  return cats_vpx__vp9_window_budget_lf_v1607(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, delta, delta_count, q_min, q_max, max_bytes, lambda, webm, log2cols, log2rows, mode, lookahead, out, bytes, stats, reconstructed, level ? ((level << 4) | (sharpness << 1)) : 0);
}
static inline int cats_vpx_encode_vp9_adaptive_filter_budget_v1608(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, unsigned q_min, unsigned q_max, size_t max_bytes, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, unsigned mode, unsigned lookahead, unsigned level, unsigned sharpness, unsigned step, uint8_t **out, size_t *bytes, cats_vpx_vp9_lookahead_budget_stats_v1604 *stats, void **reconstructed)
{
  if (level > 63 || sharpness > 7 || !step || step > 63)return -1;
  return cats_vpx__vp9_window_budget_lf_v1607(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, delta, delta_count, q_min, q_max, max_bytes, lambda, webm, log2cols, log2rows, mode, lookahead, out, bytes, stats, reconstructed, level ? (CATS_VPX__LF_AUTO_V1608 | (step << 10) | (level << 4) | (sharpness << 1)) : 0);
}
/* v1609: joint level and sharpness search; mask bit s enables sharpness s. */
static inline int cats_vpx_encode_vp9_joint_filter_budget_v1609(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, unsigned q_min, unsigned q_max, size_t max_bytes, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, unsigned mode, unsigned lookahead, unsigned level, unsigned sharpness_mask, unsigned step, uint8_t **out, size_t *bytes, cats_vpx_vp9_lookahead_budget_stats_v1604 *stats, void **reconstructed)
{
  if (level > 63 || !sharpness_mask || sharpness_mask > 255 || !step || step > 63)return -1;
  return cats_vpx__vp9_window_budget_lf_v1607(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, delta, delta_count, q_min, q_max, max_bytes, lambda, webm, log2cols, log2rows, mode, lookahead, out, bytes, stats, reconstructed, level ? (CATS_VPX__LF_AUTO_V1608 | (step << 10) | (level << 4) | (sharpness_mask << 17)) : 0);
}
/* v1610: chronological packet/rolling-window rate control. Bounds apply
 * to VP9 payload bytes, not container overhead. No future inputs are used
 * for mode decisions. This is greedy, not an offline feasibility proof. */
typedef struct {
  unsigned q_min, q_max, window_frames;
  size_t max_packet_bytes, max_window_bytes;
} cats_vpx_vp9_peak_config_v1610;
typedef struct {
  size_t payload_bytes, allowance_bytes, window_bytes;
  unsigned q, ref_slot; /* 8 = key; 0..7 = reference (including redisplay) */
} cats_vpx_vp9_peak_trace_v1610;
typedef struct {
  cats_vpx_vp9_lookahead_stats_v1604 coding;
  size_t payload_bytes, max_packet_bytes, max_window_bytes, q_trials;
  unsigned min_q, max_q;
} cats_vpx_vp9_peak_stats_v1610;
/* First feasible Q is selected after trying every distinct reference at
 * that Q. Within the cap use the same RD objective as the window encoder.
 * An exact redisplay is optimal and is checked before running motion search.
 * A return of -4 means no candidate at this Q fits, not a fatal codec error. */
static inline int cats_vpx__vp9_peak_pick_v1610(cats_vpx__vp9_picture_v1604 *best, const uint8_t *src, uint8_t *const *slots, size_t fs, size_t fb, const cats_vpx_config *c, const cats_vpx_vp9_quant_v1503 *q, unsigned range, unsigned depth, unsigned chroma, unsigned layout, unsigned refresh, unsigned lambda, size_t cap, int key, size_t *trials, unsigned *ref_slot, unsigned lf)
{
  if (key) {
    int rc = cats_vpx__vp9_picture_lf_v1607(best, src, NULL, fs, fb, c, q, range, depth, chroma, layout, 0, 255, 1, 0, 0, trials, lf);
    if (rc)return rc;
    *ref_slot = 8;
    return best->n && best->n <= cap ? 0 : -4;
  }
  unsigned j = cats_vpx__vp9_show_match_v1603(src, fb, slots, 255);
  if (j < 8) {
    int rc = cats_vpx__vp9_picture_lf_v1607(best, src, slots[j], fs, fb, c, q, range, depth, chroma, layout, j, 0, 1, 0, 1, trials, lf);
    if (rc)return rc;
    *ref_slot = j;
    return best->n && best->n <= cap ? 0 : -4;
  }
  uint64_t score = UINT64_MAX;
  for (j = 0; j < 8; j++) {
    if (!slots[j])continue;
    unsigned k = 0;
    while (k < j && slots[k] != slots[j])k++;
    if (k < j)continue;
    cats_vpx__vp9_picture_v1604 t;
    memset(&t, 0, sizeof(t));
    int rc = cats_vpx__vp9_picture_lf_v1607(&t, src, slots[j], fs, fb, c, q, range, depth, chroma, layout, j, refresh, 1, 0, 0, trials, lf);
    if (rc || !t.n || t.n > UINT32_MAX) {
      cats_vpx__vp9_picture_free_v1604(&t);
      return rc ? rc : -2;
    }
    if (t.n <= cap) {
      uint64_t v = cats_vpx__vp9_dist_v1602(src, t.rec, fs, depth) + (uint64_t)lambda * t.n;
      if (!best->p || v < score || (v == score && t.n < best->n)) {
        cats_vpx__vp9_picture_free_v1604(best);
        *best = t;
        score = v;
        *ref_slot = j;
        continue;
      }
    }
    cats_vpx__vp9_picture_free_v1604(&t);
  }
  return best->p ? 0 : -4;
}
/* At least one cap must be nonzero; zero disables that cap. A rolling
 * window of W frames limits every trailing W-frame sum, including shorter
 * initial prefixes. Previous W-1 payload sizes are kept in a ring. No reset
 * at keyframes. Optional trace and reconstruction are malloc-owned.
 * Atomic outputs: -1 invalid, -2 allocation/encoding error, -4 impossible
 * with the already committed history and the specified Q interval. */
static inline int cats_vpx_encode_vp9_peak_v1610(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, const cats_vpx_vp9_peak_config_v1610 *rate, unsigned lambda, int webm, unsigned log2cols, unsigned log2rows, unsigned level, unsigned sharpness_mask, unsigned step, uint8_t **out, size_t *bytes, cats_vpx_vp9_peak_stats_v1610 *stats, void **reconstructed, cats_vpx_vp9_peak_trace_v1610 **trace)
{
  if (!source || !c || !rate || !out || !bytes || !frames || frames > UINT32_MAX || !fps_num || !fps_den || !key_interval || !cats_vpx__valid_range(range, 1) || !cats_vpx__vp9_valid_depth(depth) || c->quant_index > 255 || lambda > 65535 || (webm != 0 && webm != 1) || !cats_vpx__vp9_grid_valid_v1601(c->width, c->height, log2cols, log2rows) || (delta ? delta_count != frames : delta_count != 0) || rate->q_min > rate->q_max || rate->q_max > 255 || (!rate->max_packet_bytes && !rate->max_window_bytes) || ((rate->window_frames != 0) != (rate->max_window_bytes != 0)) || level > 63 || !sharpness_mask || sharpness_mask > 255 || !step || step > 63)return -1;
  if (webm && (fps_num > 1000000 || fps_den > 1000000 || (uint64_t)fps_num > 1000ull * fps_den))return -1;
  size_t fs = cats_vpx_vp9_frame_samples(c->width, c->height, chroma), sb = depth == 8 ? 1 : 2;
  if (!fs || frames > SIZE_MAX / fs / sb || samples != fs * frames || !cats_vpx__vp9_valid_samples(source, samples, depth) || (trace && frames > SIZE_MAX / sizeof(cats_vpx_vp9_peak_trace_v1610)))return -1;
  for (size_t i = 0; delta && i < frames; i++)if (!cats_vpx__vp9_delta_valid(delta + i))return -1;
  size_t fb = fs * sb, window = rate->window_frames, ring_n = window < frames ? window : frames, rolling = 0;
  if (ring_n > SIZE_MAX / sizeof(size_t))return -1;
  unsigned layout = log2cols | (log2rows << 3), lf = level ? (CATS_VPX__LF_AUTO_V1608 | (step << 10) | (level << 4) | (sharpness_mask << 17)) : 0;
  int rc = -2;
  cats_vpx_vp9_peak_stats_v1610 st;
  memset(&st, 0, sizeof(st));
  st.coding.coding.base.frames = frames;
  st.min_q = 255;
  cats_vpx__bool ivf = {NULL, 0, 0, 0, 0, 0, 0};
  uint8_t ih[32] = {0},*rec = NULL,*slots[8] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
  size_t *ring = NULL;
  cats_vpx_vp9_peak_trace_v1610 *tr = NULL;
  cats_vpx__vp9_picture_v1604 best;
  memset(&best, 0, sizeof(best));
  if (ring_n) {
    ring = (size_t*)calloc(ring_n, sizeof(*ring));
    if (!ring)goto fail;
  }
  if (trace) {
    tr = (cats_vpx_vp9_peak_trace_v1610*)malloc(frames * sizeof(*tr));
    if (!tr)goto fail;
  }
  if (reconstructed) {
    rec = (uint8_t*)malloc(samples * sb);
    if (!rec)goto fail;
  }
  memcpy(ih, "DKIF", 4);
  cats_vpx__le(ih + 6, 32, 2);
  memcpy(ih + 8, "VP90", 4);
  cats_vpx__le(ih + 12, c->width, 2);
  cats_vpx__le(ih + 14, c->height, 2);
  cats_vpx__le(ih + 16, fps_num, 4);
  cats_vpx__le(ih + 20, fps_den, 4);
  cats_vpx__le(ih + 24, frames, 4);
  cats_vpx__eb_data(&ivf, ih, 32);
  if (ivf.bad)goto fail;
  for (size_t i = 0; i < frames; i++) {
    const uint8_t *src = (const uint8_t*)source + i * fb;
    size_t pos = i % key_interval;
    unsigned refresh = pos ? 1u << cats_vpx__vp9_write_slot_v1605(pos) : 255, ref_slot = 8;
    size_t cap = UINT32_MAX;
    if (rate->max_packet_bytes && rate->max_packet_bytes < cap)cap = rate->max_packet_bytes;
    if (window) {
      if (i >= window)rolling -= ring[i % ring_n];
      size_t left = rate->max_window_bytes - rolling;
      if (left < cap)cap = left;
    }
    if (!cap) {
      rc = -4;
      goto fail;
    }
    cats_vpx_vp9_quant_v1503 q = {rate->q_min, {0, 0, 0}};
    if (delta)q.delta = delta[i];
    for (;;) {
      st.q_trials++;
      rc = cats_vpx__vp9_peak_pick_v1610(&best, src, slots, fs, fb, c, &q, range, depth, chroma, layout, refresh, lambda, cap, !pos, &st.coding.trials, &ref_slot, lf);
      if (!rc)break;
      cats_vpx__vp9_picture_free_v1604(&best);
      if (rc != -4 || q.q == rate->q_max)goto fail;
      q.q++;
    }
    rc = cats_vpx__vp9_append_v1604(&ivf, i, best.p, best.n, NULL, 0, NULL);
    if (rc)goto fail;
    st.payload_bytes += best.n;
    if (best.n > st.max_packet_bytes)st.max_packet_bytes = best.n;
    if (window) {
      rolling += best.n;
      ring[i % ring_n] = best.n;
      if (rolling > st.max_window_bytes)st.max_window_bytes = rolling;
    }
    if (q.q < st.min_q)st.min_q = q.q;
    if (q.q > st.max_q)st.max_q = q.q;
    if (tr) {
      tr[i].payload_bytes = best.n;
      tr[i].allowance_bytes = cap;
      tr[i].window_bytes = rolling;
      tr[i].q = q.q;
      tr[i].ref_slot = ref_slot;
    }
    cats_vpx__vp9_lookahead_count_v1604(&st.coding, &best);
    if (rec)memcpy(rec + i * fb, best.rec, fb);
    cats_vpx__vp9_commit_picture_v1605(slots, &best, refresh);
    cats_vpx__vp9_picture_free_v1604(&best);
  }
  cats_vpx__vp9_slots_free_v1602(slots);
  free(ring);
  ring = NULL;
  st.coding.coding.base.bytes = ivf.n;
  if (webm) {
    uint8_t *p = NULL;
    size_t n = 0;
    rc = cats_vpx__webm_from_ivf(ivf.p, ivf.n, frames, c, fps_num, fps_den, 1, &p, &n, &st.coding.coding.base);
    ivf.p = NULL;
    if (rc)goto fail;
    ivf.p = p;
    ivf.n = n;
  }
  *out = ivf.p;
  *bytes = ivf.n;
  if (stats) * stats = st;
  if (reconstructed) * reconstructed = rec;
  if (trace) * trace = tr;
  return 0;
fail: cats_vpx__vp9_picture_free_v1604(&best);
  cats_vpx__vp9_slots_free_v1602(slots);
  free(rec);
  free(tr);
  free(ring);
  free(ivf.p);
  return rc;
}
/* v1611: incremental native VP9 encoder. Retains reconstructed reference
 * slots and rolling payload history only, never the entire input/output. */
typedef struct {
  cats_vpx_config picture;
  cats_vpx_vp9_peak_config_v1610 rate;
  unsigned fps_num, fps_den, key_interval, range, depth, chroma;
  unsigned lambda, log2cols, log2rows, level, sharpness_mask, step;
} cats_vpx_vp9_stream_config_v1611;
typedef struct {
  uint64_t frames, payload_bytes, q_trials, reference_trials, key_frames, shown_existing;
  size_t max_packet_bytes, max_window_bytes;
  unsigned min_q, max_q;
} cats_vpx_vp9_stream_stats_v1611;
/* Private state: do not copy or directly modify a live context. */
typedef struct {
  cats_vpx_vp9_stream_config_v1611 cfg;
  cats_vpx_vp9_stream_stats_v1611 stats;
  uint8_t *slots[8];
  size_t *ring, rolling, fs, fb;
  unsigned gop_pos, layout, lf;
} cats_vpx_vp9_stream_v1611;
static inline int cats_vpx_vp9_stream_create_v1611(const cats_vpx_vp9_stream_config_v1611 *cfg, cats_vpx_vp9_stream_v1611 **out)
{
  if (!cfg || !out)return -1;
  const cats_vpx_vp9_peak_config_v1610 *r = &cfg->rate;
  if (!cfg->fps_num || !cfg->fps_den || !cfg->key_interval || !cats_vpx__valid_range(cfg->range, 1) || !cats_vpx__vp9_valid_depth(cfg->depth) || cfg->picture.quant_index > 255 || cfg->lambda > 65535 || !cats_vpx__vp9_grid_valid_v1601(cfg->picture.width, cfg->picture.height, cfg->log2cols, cfg->log2rows) || r->q_min > r->q_max || r->q_max > 255 || ((r->window_frames != 0) != (r->max_window_bytes != 0)) || cfg->level > 63 || !cfg->sharpness_mask || cfg->sharpness_mask > 255 || !cfg->step || cfg->step > 63)return -1;
  size_t fs = cats_vpx_vp9_frame_samples(cfg->picture.width, cfg->picture.height, cfg->chroma), sb = cfg->depth == 8 ? 1 : 2, window = r->window_frames;
  if (!fs || fs > SIZE_MAX / sb || window > SIZE_MAX / sizeof(size_t))return -1;
  cats_vpx_vp9_stream_v1611 *s = (cats_vpx_vp9_stream_v1611*)calloc(1, sizeof(*s));
  if (!s)return -2;
  if (window) {
    s->ring = (size_t*)calloc(window, sizeof(*s->ring));
    if (!s->ring) {
      free(s);
      return -2;
    }
  }
  s->cfg = *cfg;
  s->fs = fs;
  s->fb = fs * sb;
  s->layout = cfg->log2cols | (cfg->log2rows << 3);
  s->lf = cfg->level ? (CATS_VPX__LF_AUTO_V1608 | (cfg->step << 10)|(cfg->level << 4) | (cfg->sharpness_mask << 17)) : 0;
  s->stats.min_q = 255;
  *out = s;
  return 0;
}
static inline void cats_vpx_vp9_stream_destroy_v1611(cats_vpx_vp9_stream_v1611 *s)
{
  if (s) {
    cats_vpx__vp9_slots_free_v1602(s->slots);
    free(s->ring);
    free(s);
  }
}
/* Start a NEW independent stream. Outstanding owned packets remain valid. */
static inline int cats_vpx_vp9_stream_reset_v1611(cats_vpx_vp9_stream_v1611 *s)
{
  if (!s)return -1;
  cats_vpx__vp9_slots_free_v1602(s->slots);
  s->rolling = 0;
  s->gop_pos = 0;
  memset(&s->stats, 0, sizeof(s->stats));
  s->stats.min_q = 255;
  return 0;
}
/* Change future Q bounds, e.g. retry an infeasible cap. Preserve history. */
static inline int cats_vpx_vp9_stream_set_q_v1611(cats_vpx_vp9_stream_v1611 *s, unsigned lo, unsigned hi)
{
  if (!s || lo > hi || hi > 255)return -1;
  s->cfg.rate.q_min = lo;
  s->cfg.rate.q_max = hi;
  return 0;
}
static inline int cats_vpx_vp9_stream_stats_get_v1611(const cats_vpx_vp9_stream_v1611 *s, cats_vpx_vp9_stream_stats_v1611 *out)
{
  if (!s || !out)return -1;
  *out = s->stats;
  return 0;
}
/* One displayed raw VP9 packet per successful push. Output and optional
 * tight reconstructed frame are malloc-owned, independent of the context.
 * Input remains alive only for this call; depth>8 uses aligned native-endian
 * uint16_t. force_key resets GOP timing, not rate history. All errors leave
 * state and outputs unchanged: -1 invalid/limit, -2 codec/allocation, -4 cap. */
static inline int cats_vpx__vp9_stream_push_v1612(cats_vpx_vp9_stream_v1611 *s, const void *source, size_t samples, const cats_vpx_vp9_deltas_v1503 *delta, int force_key, unsigned min_key_interval, unsigned key_penalty, uint8_t **out, size_t *bytes, void **reconstructed, cats_vpx_vp9_peak_trace_v1610 *trace)
{
  if (!s || !source || !out || !bytes || samples != s->fs || s->stats.frames >= UINT32_MAX || (force_key != 0 && force_key != 1) || !cats_vpx__vp9_delta_valid(delta) || !cats_vpx__vp9_valid_samples(source, samples, s->cfg.depth))return -1;
  const cats_vpx_vp9_stream_config_v1611 *cfg = &s->cfg;
  const cats_vpx_vp9_peak_config_v1610 *rate = &cfg->rate;
  if (min_key_interval > cfg->key_interval)return -1;
  size_t cap = UINT32_MAX, rolling = s->rolling, window = rate->window_frames, index = 0;
  if (rate->max_packet_bytes && rate->max_packet_bytes < cap)cap = rate->max_packet_bytes;
  if (window) {
    index = (size_t)(s->stats.frames % window);
    if (s->stats.frames >= window)rolling -= s->ring[index];
    size_t left = rate->max_window_bytes - rolling;
    if (left < cap)cap = left;
  }
  if (!cap)return -4;
  unsigned pos = force_key ? 0 : s->gop_pos, refresh = pos ? 1u << cats_vpx__vp9_write_slot_v1605(pos) : 255, ref_slot = 8;
  cats_vpx_vp9_quant_v1503 q = {rate->q_min, {0, 0, 0}};
  if (delta)q.delta = *delta;
  cats_vpx__vp9_picture_v1604 best;
  memset(&best, 0, sizeof(best));
  size_t trials = 0;
  unsigned qt = 0;
  int rc;
  for (;;) {
    qt++;
    rc = cats_vpx__vp9_peak_pick_v1610(&best, (const uint8_t*)source, s->slots, s->fs, s->fb, &cfg->picture, &q, cfg->range, cfg->depth, cfg->chroma, s->layout, refresh, cfg->lambda, cap, !pos, &trials, &ref_slot, s->lf);
    /* Optional adaptive GOP: compare an actual key picture against the best
     * feasible inter picture at this Q. Never replace exact redisplay. */
    if (pos && min_key_interval && pos >= min_key_interval && (rc == -4 || (!rc && !best.shown))) {
      cats_vpx__vp9_picture_v1604 intra;
      memset(&intra, 0, sizeof(intra));
      unsigned kslot = 8;
      int kr = cats_vpx__vp9_peak_pick_v1610(&intra, (const uint8_t*)source, s->slots, s->fs, s->fb, &cfg->picture, &q, cfg->range, cfg->depth, cfg->chroma, s->layout, 255, cfg->lambda, cap, 1, &trials, &kslot, s->lf);
      if (kr && kr != -4) {
        cats_vpx__vp9_picture_free_v1604(&intra);
        cats_vpx__vp9_picture_free_v1604(&best);
        return kr;
      }
      if (!kr) {
        uint64_t ki = cats_vpx__vp9_dist_v1602(source, intra.rec, s->fs, cfg->depth) + (uint64_t)cfg->lambda * intra.n + key_penalty;
        uint64_t ip = rc ? UINT64_MAX : cats_vpx__vp9_dist_v1602(source, best.rec, s->fs, cfg->depth) + (uint64_t)cfg->lambda * best.n;
        if (rc || ki < ip) {
          cats_vpx__vp9_picture_free_v1604(&best);
          best = intra;
          memset(&intra, 0, sizeof(intra));
          pos = 0;
          refresh = 255;
          ref_slot = 8;
          rc = 0;
        }
      }
      cats_vpx__vp9_picture_free_v1604(&intra);
    }
    if (!rc)break;
    cats_vpx__vp9_picture_free_v1604(&best);
    if (rc != -4 || q.q == rate->q_max)return rc;
    q.q++;
  }
  /* Prepare the caller's reconstruction before any state commit. */
  uint8_t *rec = NULL;
  if (reconstructed) {
    if (best.shown) {
      rec = best.rec;
      best.rec = NULL;
    } else {
      rec = (uint8_t*)malloc(s->fb);
      if (!rec) {
        cats_vpx__vp9_picture_free_v1604(&best);
        return -2;
      }
      memcpy(rec, best.rec, s->fb);
    }
  }
  if (window) {
    rolling += best.n;
    s->ring[index] = best.n;
    s->rolling = rolling;
    if (rolling > s->stats.max_window_bytes)s->stats.max_window_bytes = rolling;
  }
  s->stats.frames++;
  s->stats.payload_bytes += best.n;
  s->stats.q_trials += qt;
  s->stats.reference_trials += trials;
  s->stats.key_frames += (pos == 0);
  s->stats.shown_existing += (unsigned)best.shown;
  if (best.n > s->stats.max_packet_bytes)s->stats.max_packet_bytes = best.n;
  if (q.q < s->stats.min_q)s->stats.min_q = q.q;
  if (q.q > s->stats.max_q)s->stats.max_q = q.q;
  s->gop_pos = pos + 1;
  if (s->gop_pos == cfg->key_interval)s->gop_pos = 0;
  if (trace) {
    trace->payload_bytes = best.n;
    trace->allowance_bytes = cap;
    trace->window_bytes = rolling;
    trace->q = q.q;
    trace->ref_slot = ref_slot;
  }
  cats_vpx__vp9_commit_picture_v1605(s->slots, &best, refresh);
  *out = best.p;
  *bytes = best.n;
  best.p = NULL;
  if (reconstructed) * reconstructed = rec;
  cats_vpx__vp9_picture_free_v1604(&best);
  return 0;
}
/* Legacy policy is unchanged; adaptive key selection is opt-in per push.
 * min_key_interval=0 disables the extra key candidate. key_penalty is an
 * additive normalized-SSE RD cost; ties keep inter. If inter cannot meet
 * the cap at this Q, a feasible key wins regardless of penalty. */
static inline int cats_vpx_vp9_stream_push_v1611(cats_vpx_vp9_stream_v1611 *s, const void *source, size_t samples, const cats_vpx_vp9_deltas_v1503 *delta, int force_key, uint8_t **out, size_t *bytes, void **reconstructed, cats_vpx_vp9_peak_trace_v1610 *trace)
{
  return cats_vpx__vp9_stream_push_v1612(s, source, samples, delta, force_key, 0, 0, out, bytes, reconstructed, trace);
}
static inline int cats_vpx_vp9_stream_push_adaptive_v1612(cats_vpx_vp9_stream_v1611 *s, const void *source, size_t samples, const cats_vpx_vp9_deltas_v1503 *delta, int force_key, unsigned min_key_interval, unsigned key_penalty, uint8_t **out, size_t *bytes, void **reconstructed, cats_vpx_vp9_peak_trace_v1610 *trace)
{
  return cats_vpx__vp9_stream_push_v1612(s, source, samples, delta, force_key, min_key_interval, key_penalty, out, bytes, reconstructed, trace);
}
/* IVF: zero frame count for unknown-length live output. PTS is expressed
 * in fps_den/fps_num units. Caller controls writing and packet lifetime. */
static inline int cats_vpx_vp9_stream_ivf_header_v1611(const cats_vpx_vp9_stream_v1611 *s, uint32_t frame_count, uint8_t header[32])
{
  if (!s || !header)return -1;
  memset(header, 0, 32);
  memcpy(header, "DKIF", 4);
  cats_vpx__le(header + 6, 32, 2);
  memcpy(header + 8, "VP90", 4);
  cats_vpx__le(header + 12, s->cfg.picture.width, 2);
  cats_vpx__le(header + 14, s->cfg.picture.height, 2);
  cats_vpx__le(header + 16, s->cfg.fps_num, 4);
  cats_vpx__le(header + 20, s->cfg.fps_den, 4);
  cats_vpx__le(header + 24, frame_count, 4);
  return 0;
}
static inline int cats_vpx_vp9_stream_ivf_packet_header_v1611(size_t bytes, uint64_t pts, uint8_t header[12])
{
  if (!header || !bytes || bytes > UINT32_MAX)return -1;
  cats_vpx__le(header, bytes, 4);
  cats_vpx__le(header + 4, pts, 8);
  return 0;
}
/* v1612 live video-only WebM: unknown-size Segment and finite per-frame
 * Clusters. No seek index or Duration. Header/prefix are malloc-owned;
 * write prefix then raw VP9 payload without copying it. CFR frame PTS. */
static inline int cats_vpx__vp9_webm_valid_v1612(const cats_vpx_vp9_stream_v1611 *s)
{
  return s && s->cfg.fps_num && s->cfg.fps_den && s->cfg.fps_num <= 1000000 && s->cfg.fps_den <= 1000000&&(uint64_t)s->cfg.fps_num <= 1000ull * s->cfg.fps_den;
}
/* Optional native Hybrid Opus family-0 track (48 kHz, 120/480/960-sample pre-skip). */
static inline int cats_vpx__vp9_stream_webm_header_scale_v1627(const cats_vpx_vp9_stream_v1611 *s, unsigned audio_channels, unsigned audio_preskip, unsigned scale_ns, uint8_t **out, size_t *bytes)
{
  if (!out || !bytes || audio_channels > 2 || (audio_channels && audio_preskip != 120 && audio_preskip != 240 && audio_preskip != 480 && audio_preskip != 960 && audio_preskip != 1920 && audio_preskip != 2880) || !cats_vpx__vp9_webm_valid_v1612(s))return -1;
  cats_vpx__bool b = {NULL, 0, 0, 0, 0, 0, 0}, tmp = {NULL, 0, 0, 0, 0, 0, 0}, tr = {NULL, 0, 0, 0, 0, 0, 0}, vid = {NULL, 0, 0, 0, 0, 0, 0};
  cats_vpx__eb_uint(&tmp, 0x4286, 1);
  cats_vpx__eb_uint(&tmp, 0x42f7, 1);
  cats_vpx__eb_uint(&tmp, 0x42f2, 4);
  cats_vpx__eb_uint(&tmp, 0x42f3, 8);
  cats_vpx__eb_str(&tmp, 0x4282, "webm");
  cats_vpx__eb_uint(&tmp, 0x4287, 4);
  cats_vpx__eb_uint(&tmp, 0x4285, 2);
  cats_vpx__eb_master(&b, 0x1a45dfa3, &tmp);
  cats_vpx__eb_be(&b, 0x18538067, 4);
  cats_vpx__eb_be(&b, (UINT64_C(1) << 57) -1, 8);
  cats_vpx__eb_uint(&tmp, 0x2ad7b1, scale_ns);
  cats_vpx__eb_str(&tmp, 0x4d80, "cats_vpx");
  cats_vpx__eb_str(&tmp, 0x5741, "cats_vpx");
  cats_vpx__eb_master(&b, 0x1549a966, &tmp);
  cats_vpx__eb_uint(&tr, 0xd7, 1);
  cats_vpx__eb_uint(&tr, 0x73c5, 1);
  cats_vpx__eb_uint(&tr, 0x83, 1);
  cats_vpx__eb_uint(&tr, 0x9c, 0);
  cats_vpx__eb_str(&tr, 0x86, "V_VP9");
  cats_vpx__eb_uint(&tr, 0x23e383, ((uint64_t)s->cfg.fps_den * 1000000000 + s->cfg.fps_num / 2) / s->cfg.fps_num);
  /* CodecPrivate feature TLVs for profile and depth. Do not invent level
   * or chroma siting (4:4:0 has no WebM feature enum). */
  uint8_t priv[6] = {1, 1, (uint8_t)((s->cfg.depth > 8 ? 2 : 0) + (s->cfg.chroma != CATS_VPX_420)), 3, 1, (uint8_t)s->cfg.depth};
  cats_vpx__eb_element(&tr, 0x63a2, priv, sizeof(priv));
  cats_vpx__eb_uint(&vid, 0xb0, s->cfg.picture.width);
  cats_vpx__eb_uint(&vid, 0xba, s->cfg.picture.height);
  cats_vpx__eb_master(&tr, 0xe0, &vid);
  cats_vpx__eb_master(&tmp, 0xae, &tr);
  if (audio_channels) {
    uint8_t head[19] = {'O', 'p', 'u', 's', 'H', 'e', 'a', 'd', 1, (uint8_t)audio_channels, (uint8_t)audio_preskip, (uint8_t)(audio_preskip >> 8), 128, 187, 0, 0, 0, 0, 0};
    uint8_t hz[4] = {0x47, 0x3b, 0x80, 0}; /* IEEE binary32 48000 */
    cats_vpx__eb_uint(&tr, 0xd7, 2);
    cats_vpx__eb_uint(&tr, 0x73c5, 2);
    cats_vpx__eb_uint(&tr, 0x83, 2);
    cats_vpx__eb_uint(&tr, 0x9c, 0);
    cats_vpx__eb_str(&tr, 0x86, "A_OPUS");
    cats_vpx__eb_element(&tr, 0x63a2, head, sizeof(head));
    cats_vpx__eb_uint(&tr, 0x56aa, (uint64_t)audio_preskip * 1000000000u / 48000u);
    cats_vpx__eb_uint(&tr, 0x56bb, 80000000);
    cats_vpx__eb_element(&vid, 0xb5, hz, sizeof(hz));
    cats_vpx__eb_uint(&vid, 0x9f, audio_channels);
    cats_vpx__eb_master(&tr, 0xe1, &vid);
    cats_vpx__eb_master(&tmp, 0xae, &tr);
  }
  cats_vpx__eb_master(&b, 0x1654ae6b, &tmp);
  if (b.bad) {
    free(b.p);
    return -2;
  }
  *out = b.p;
  *bytes = b.n;
  return 0;
}
static inline int cats_vpx__vp9_stream_webm_header_scale_v1617(const cats_vpx_vp9_stream_v1611 *s, unsigned audio_channels, unsigned audio_preskip, unsigned scale_ns, uint8_t **out, size_t *bytes)
{
  if (audio_channels && audio_preskip != 120 && audio_preskip != 240 && audio_preskip != 480 && audio_preskip != 960)return -1;
  return cats_vpx__vp9_stream_webm_header_scale_v1627(s, audio_channels, audio_preskip, scale_ns, out, bytes);
}
/* 1ms WebM clock; use with SILK cluster v1627. */
static inline int cats_vpx_vp9_stream_webm_silk_header_v1627(const cats_vpx_vp9_stream_v1611 *s, unsigned audio_channels, unsigned audio_preskip, uint8_t **out, size_t *bytes)
{
  if (!audio_channels || (audio_preskip != 480 && audio_preskip != 960 && audio_preskip != 1920 && audio_preskip != 2880))return -1;
  return cats_vpx__vp9_stream_webm_header_scale_v1627(s, audio_channels, audio_preskip, 1000000, out, bytes);
}
static inline int cats_vpx__vp9_stream_webm_header_v1613(const cats_vpx_vp9_stream_v1611 *s, unsigned audio_channels, unsigned audio_preskip, uint8_t **out, size_t *bytes)
{
  return cats_vpx__vp9_stream_webm_header_scale_v1617(s, audio_channels, audio_preskip, 1000000, out, bytes);
}
static inline int cats_vpx_vp9_stream_webm_av_header_v1617(const cats_vpx_vp9_stream_v1611 *s, unsigned audio_channels, unsigned audio_preskip, uint8_t **out, size_t *bytes)
{
  if (!audio_channels)return -1;
  return cats_vpx__vp9_stream_webm_header_scale_v1617(s, audio_channels, audio_preskip, 500000, out, bytes);
}
static inline int cats_vpx_vp9_stream_webm_header_v1612(const cats_vpx_vp9_stream_v1611 *s, uint8_t **out, size_t *bytes)
{
  return cats_vpx__vp9_stream_webm_header_v1613(s, 0, 0, out, bytes);
}
static inline int cats_vpx_vp9_stream_webm_av_header_v1613(const cats_vpx_vp9_stream_v1611 *s, unsigned audio_channels, unsigned audio_preskip, uint8_t **out, size_t *bytes)
{
  if (!audio_channels || audio_preskip == 240)return -1;
  return cats_vpx__vp9_stream_webm_header_v1613(s, audio_channels, audio_preskip, out, bytes);
}
static inline int cats_vpx_vp9_stream_webm_av_header_v1616(const cats_vpx_vp9_stream_v1611 *s, unsigned audio_channels, unsigned audio_preskip, uint8_t **out, size_t *bytes)
{
  if (!audio_channels)return -1;
  return cats_vpx__vp9_stream_webm_header_v1613(s, audio_channels, audio_preskip, out, bytes);
}
/* Native Hybrid Opus single-frame payload. start_sample is the untrimmed
 * 48 kHz timestamp, a multiple of 480; discard_samples is positive only
 * on the last packet. Complete small audio Cluster is malloc-owned. */
/* Shared native WebM audio cluster body. Callers validate Opus framing. */
static inline int cats_vpx__webm_opus_cluster_scale_v1617(const uint8_t*packet, size_t n, uint64_t start_sample, unsigned discard_samples, unsigned tick_samples, uint8_t**out, size_t*bytes)
{
  cats_vpx__bool b = {NULL, 0, 0, 0, 0, 0, 0}, cl = {NULL, 0, 0, 0, 0, 0, 0}, group = {NULL, 0, 0, 0, 0, 0, 0}, block = {NULL, 0, 0, 0, 0, 0, 0};
  cats_vpx__eb_uint(&cl, 0xe7, start_sample / tick_samples);
  cats_vpx__byte(&block, 0x82);
  cats_vpx__eb_be(&block, 0, 2);
  cats_vpx__byte(&block, discard_samples ? 0 : 0x80);
  cats_vpx__eb_data(&block, packet, n);
  if (discard_samples) {
    uint64_t ns = ((uint64_t)discard_samples * 1000000000u+24000u) / 48000u;
    cats_vpx__eb_master(&group, 0xa1, &block);
    cats_vpx__eb_be(&group, 0x75a2, 2);
    cats_vpx__eb_size(&group, 8);
    cats_vpx__eb_be(&group, ns, 8);
    cats_vpx__eb_master(&cl, 0xa0, &group);
  } else cats_vpx__eb_master(&cl, 0xa3, &block);
  cats_vpx__eb_master(&b, 0x1f43b675, &cl);
  if (b.bad) {
    free(b.p);
    return -2;
  }
  *out = b.p;
  *bytes = b.n;
  return 0;
}
static inline int cats_vpx__webm_opus_cluster_body_v1615(const uint8_t*packet, size_t n, uint64_t start_sample, unsigned discard_samples, uint8_t**out, size_t*bytes)
{
  return cats_vpx__webm_opus_cluster_scale_v1617(packet, n, start_sample, discard_samples, 48, out, bytes);
}
static inline int cats_vpx_webm_opus_cluster_v1613(const uint8_t*packet, size_t n, uint64_t start_sample, unsigned discard_samples, uint8_t**out, size_t*bytes)
{
  if (!packet || n < 2 || n > 480 || !out || !bytes || (packet[0] & 3) || packet[0] >> 3 < 12||packet[0]>>3 > 15 || start_sample % 480u)return -1;
  unsigned per = (packet[0] & 8) ? 960u : 480u;
  if (discard_samples >= per)return -1;
  return cats_vpx__webm_opus_cluster_body_v1615(packet, n, start_sample, discard_samples, out, bytes);
}
/* Family-0 CELT-only, one true 10/20 ms frame, RFC 6716 configurations
 * 18/19,22/23,26/27,30/31. Existing Hybrid API is intentionally unchanged. */
static inline int cats_vpx_webm_opus_celt_cluster_v1615(const uint8_t*packet, size_t n, uint64_t start_sample, unsigned discard_samples, uint8_t**out, size_t*bytes)
{
  if (!packet || n < 3 || n > 1276 || !out || !bytes || (packet[0] & 3) || packet[0] >> 3 < 16||((packet[0]>>3) & 3u) < 2 || start_sample % 480u)return -1;
  unsigned per = (packet[0] & 8) ? 960u : 480u;
  if (discard_samples >= per)return -1;
  return cats_vpx__webm_opus_cluster_body_v1615(packet, n, start_sample, discard_samples, out, bytes);
}
/* v1616: true single-frame CELT 5/10/20 ms, on a 5 ms clock. */
static inline int cats_vpx_webm_opus_celt_cluster_v1616(const uint8_t*packet, size_t n, uint64_t start_sample, unsigned discard_samples, uint8_t**out, size_t*bytes)
{
  if (!packet || n < 3 || n > 1276 || !out || !bytes || (packet[0] & 3) || packet[0] >> 3 < 16||((packet[0]>>3) & 3u) == 0 || start_sample % 240u)return -1;
  unsigned per = 120u << ((packet[0]>>3) & 3u);
  if (discard_samples >= per)return -1;
  return cats_vpx__webm_opus_cluster_body_v1615(packet, n, start_sample, discard_samples, out, bytes);
}
static inline int cats_vpx__vp9_stream_webm_cluster_scale_v1617(const cats_vpx_vp9_stream_v1611 *s, size_t payload_bytes, uint64_t pts, int key, unsigned ticks_per_second, uint8_t **out, size_t *bytes)
{
  if (!out || !bytes || !payload_bytes || payload_bytes > UINT32_MAX || pts >= UINT32_MAX || (key != 0 && key != 1) || !cats_vpx__vp9_webm_valid_v1612(s))return -1;
  cats_vpx__bool b = {NULL, 0, 0, 0, 0, 0, 0}, tmp = {NULL, 0, 0, 0, 0, 0, 0};
  uint64_t ts = (pts * ticks_per_second * s->cfg.fps_den + s->cfg.fps_num / 2) / s->cfg.fps_num;
  cats_vpx__eb_uint(&tmp, 0xe7, ts);
  cats_vpx__byte(&tmp, 0xa3);
  cats_vpx__eb_size(&tmp, (uint64_t)payload_bytes + 4);
  cats_vpx__byte(&tmp, 0x81);
  cats_vpx__eb_be(&tmp, 0, 2);
  cats_vpx__byte(&tmp, key ? 0x80 : 0);
  if (!tmp.bad) {
    cats_vpx__eb_be(&b, 0x1f43b675, 4);
    cats_vpx__eb_size(&b, (uint64_t)tmp.n + payload_bytes);
    cats_vpx__eb_data(&b, tmp.p, tmp.n);
  } else b.bad = 1;
  free(tmp.p);
  if (b.bad) {
    free(b.p);
    return -2;
  }
  *out = b.p;
  *bytes = b.n;
  return 0;
}
static inline int cats_vpx_vp9_stream_webm_cluster_prefix_v1612(const cats_vpx_vp9_stream_v1611 *s, size_t payload_bytes, uint64_t pts, int key, uint8_t **out, size_t *bytes)
{
  return cats_vpx__vp9_stream_webm_cluster_scale_v1617(s, payload_bytes, pts, key, 1000, out, bytes);
}
/* Use these three v1617 helpers together: 500000 ns TimestampScale. */
static inline int cats_vpx_vp9_stream_webm_cluster_prefix_v1617(const cats_vpx_vp9_stream_v1611 *s, size_t payload_bytes, uint64_t pts, int key, uint8_t **out, size_t *bytes)
{
  return cats_vpx__vp9_stream_webm_cluster_scale_v1617(s, payload_bytes, pts, key, 2000, out, bytes);
}
static inline int cats_vpx_webm_opus_celt_cluster_v1617(const uint8_t*packet, size_t n, uint64_t start_sample, unsigned discard_samples, uint8_t**out, size_t*bytes)
{
  if (!packet || n < 3 || n > 1276 || !out || !bytes || (packet[0] & 3) || packet[0] >> 3 < 16 || start_sample % 120u)return -1;
  unsigned per = 120u << ((packet[0]>>3) & 3u);
  if (discard_samples >= per)return -1;
  return cats_vpx__webm_opus_cluster_scale_v1617(packet, n, start_sample, discard_samples, 24, out, bytes);
}
/* v1625: admit TOC-only CELT PLC/DTX frames; legacy helper unchanged.
 * The v1617 timebase (500000 ns) and end padding rules are retained. */
static inline int cats_vpx_webm_opus_celt_cluster_v1625(const uint8_t*packet, size_t n, uint64_t start_sample, unsigned discard_samples, uint8_t**out, size_t*bytes)
{
  if (n != 1)return cats_vpx_webm_opus_celt_cluster_v1617(packet, n, start_sample, discard_samples, out, bytes);
  if (!packet || !out || !bytes || (packet[0] & 3) || packet[0] >> 3 < 16 || start_sample % 120u || discard_samples >= (120u << ((packet[0] >> 3) & 3u)))return -1;
  return cats_vpx__webm_opus_cluster_scale_v1617(packet, n, start_sample, discard_samples, 24, out, bytes);
}
/* v1626: SILK-only single-frame 10/20ms Opus (including in-band LBRR).
 * Same 1ms timestamp scale as v1613 and whole-packet pre-skip. */
static inline int cats_vpx_webm_opus_silk_cluster_v1626(const uint8_t*packet, size_t n, uint64_t start_sample, unsigned discard_samples, uint8_t**out, size_t*bytes)
{
  if (!packet || n < 3 || n > 1276 || !out || !bytes || (packet[0] & 3) || packet[0] >> 3 >= 12 || ((packet[0] >> 3) & 3u) > 1 || start_sample % 480u)return -1;
  unsigned per = (packet[0] & 8) ? 960u : 480u;
  if (discard_samples >= per)return -1;
  return cats_vpx__webm_opus_cluster_body_v1615(packet, n, start_sample, discard_samples, out, bytes);
}
static inline int cats_vpx_webm_opus_silk_cluster_v1627(const uint8_t*packet, size_t n, uint64_t start_sample, unsigned discard_samples, uint8_t**out, size_t*bytes)
{
  if (!packet || n < 3 || n > 1276 || !out || !bytes || (packet[0] & 3) || packet[0] >> 3 >= 12 || start_sample % 480u)return -1;
  unsigned per = 480u << ((packet[0]>>3) & 3u);
  if (per == 3840u)per = 2880u;
  if (discard_samples >= per)return -1;
  return cats_vpx__webm_opus_cluster_body_v1615(packet, n, start_sample, discard_samples, out, bytes);
}
static inline int cats_vpx_encode_vp9_quant_v1503(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, const cats_vpx_vp9_quant_v1503 *plan, size_t plan_count, int webm, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *stats, void **reconstructed)
{
  if (!plan)return -1;
  return cats_vpx_encode_vp9_tiles_v1600(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, plan, plan_count, webm, 0, out, bytes, stats, reconstructed);
}
static inline int cats_vpx__vp9_ivf_ip_depth(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *stats)
{
  return cats_vpx__vp9_ivf_ip_format(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, CATS_VPX_420, out, bytes, stats);
}
static inline int cats_vpx_encode_vp9_format_ivf_ip(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *stats)
{
  return cats_vpx__vp9_ivf_ip_format(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, out, bytes, stats);
}
static inline int cats_vpx_encode_vp9_format_webm_ip(const void *source, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *stats)
{
  if (!out || !bytes || !fps_num || !fps_den || fps_num > 1000000 || fps_den > 1000000 || (uint64_t)fps_num > 1000 * (uint64_t)fps_den)return -1;
  uint8_t *ivf = NULL;
  size_t n = 0;
  cats_vpx_vp9_ip_stats st;
  int rc = cats_vpx__vp9_ivf_ip_format(source, samples, frames, c, fps_num, fps_den, key_interval, range, depth, chroma, &ivf, &n, &st);
  if (rc)return rc;
  rc = cats_vpx__webm_from_ivf(ivf, n, frames, c, fps_num, fps_den, 1, out, bytes, &st.base);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_vpx_encode_vp9_ivf_ip(const uint8_t *yuv, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *stats)
{
  return cats_vpx__vp9_ivf_ip_depth(yuv, samples, frames, c, fps_num, fps_den, key_interval, range, 8, out, bytes, stats);
}
static inline int cats_vpx_encode_vp9_highbd_ivf_ip(const uint16_t *yuv, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *stats)
{
  if (depth != 10 && depth != 12)return -1;
  return cats_vpx__vp9_ivf_ip_depth(yuv, samples, frames, c, fps_num, fps_den, key_interval, range, depth, out, bytes, stats);
}
static inline int cats_vpx_encode_vp9_highbd_webm_ip(const uint16_t *yuv, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, unsigned depth, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *stats)
{
  if (!out || !bytes || !fps_num || !fps_den || fps_num > 1000000 || fps_den > 1000000 || (uint64_t)fps_num > 1000 * (uint64_t)fps_den)return -1;
  uint8_t *ivf = NULL;
  size_t n = 0;
  cats_vpx_vp9_ip_stats st;
  int rc = cats_vpx_encode_vp9_highbd_ivf_ip(yuv, samples, frames, c, fps_num, fps_den, key_interval, range, depth, &ivf, &n, &st);
  if (rc)return rc;
  rc = cats_vpx__webm_from_ivf(ivf, n, frames, c, fps_num, fps_den, 1, out, bytes, &st.base);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_vpx_encode_vp9_webm_ip(const uint8_t *yuv, size_t samples, size_t frames, const cats_vpx_config *c, unsigned fps_num, unsigned fps_den, unsigned key_interval, unsigned range, uint8_t **out, size_t *bytes, cats_vpx_vp9_ip_stats *stats)
{
  if (!out || !bytes || !fps_num || !fps_den || fps_num > 1000000 || fps_den > 1000000 || (uint64_t)fps_num > 1000 * (uint64_t)fps_den)return -1;
  uint8_t *ivf = NULL;
  size_t n = 0;
  cats_vpx_vp9_ip_stats st;
  int rc = cats_vpx_encode_vp9_ivf_ip(yuv, samples, frames, c, fps_num, fps_den, key_interval, range, &ivf, &n, &st);
  if (rc)return rc;
  rc = cats_vpx__webm_from_ivf(ivf, n, frames, c, fps_num, fps_den, 1, out, bytes, &st.base);
  if (!rc && stats) * stats = st;
  return rc;
}
/* v1401: native VP8 LAST-reference motion compensation with a Y2 WHT.
 * RFC 6386 sections 9, 13, 14, 16, 18. Fixed Q, legacy even integer
 * luma motion or v1443 opt-in quarter-pel, single coefficient partition;
 * all non-key macroblocks use LAST.
 * Old VP8 APIs remain unchanged. */
typedef struct {
  cats_vpx_stats base;
  size_t motion_blocks, residual_blocks, zero_motion_blocks;
} cats_vpx_vp8_mc_stats;
typedef struct {
  int x, y;
} cats_vpx__vp8_mv;
static inline int cats_vpx__vp8_eq(cats_vpx__vp8_mv a, cats_vpx__vp8_mv b)
{
  return a.x == b.x && a.y == b.y;
}
static inline void cats_vpx__vp8_component(cats_vpx__bool *b, int value, unsigned comp)
{
  /* RFC 6386 16.6: default row/column MV probabilities. Magnitudes
   * are in quarter-pixel units (each coded unit is two eighth pixels). */
  static const uint8_t defaults[2][19] = {{162, 128, 225, 146, 172, 147, 214, 39, 156, 128, 129, 132, 75, 145, 178, 206, 239, 254, 254}, {164, 128, 204, 170, 119, 235, 140, 230, 228, 128, 130, 130, 74, 148, 180, 203, 236, 254, 254}};
  const uint8_t *p = defaults[comp];
  unsigned a = (unsigned)(value < 0 ? -value : value);
  cats_vpx__bit(b, p[0], a >= 8);
  if (a < 8) {
    unsigned high = a >> 2, mid = (a >> 1) & 1;
    cats_vpx__bit(b, p[2], high);
    cats_vpx__bit(b, p[high ? 6 : 3], mid);
    cats_vpx__bit(b, p[(high ? 7 : 4) + mid], a & 1);
  } else {
    for (unsigned j = 0; j < 3; j++)cats_vpx__bit(b, p[9 + j], (a >> j) & 1);
    for (unsigned j = 9; j > 3; j--)cats_vpx__bit(b, p[9 + j], (a >> j) & 1);
    if (a >= 16)cats_vpx__bit(b, p[12], (a >> 3) & 1);
  }
  if (a)cats_vpx__bit(b, p[1], value < 0);
}
static inline void cats_vpx__vp8_mode(cats_vpx__bool *b, const cats_vpx__vp8_mv *mv, unsigned mw, unsigned x, unsigned y, cats_vpx__vp8_mv v, unsigned qpel)
{
  static const uint8_t p[6][4] = {{7, 1, 1, 143}, {14, 18, 14, 107}, {135, 64, 57, 68}, {60, 56, 128, 65}, {159, 134, 128, 34}, {234, 188, 128, 28}};
  cats_vpx__vp8_mv m[4] = {{0, 0}, {0, 0}, {0, 0}, {0, 0}};
  unsigned count[4] = {0, 0, 0, 0}, k = 0;
  size_t at = (size_t)y * mw + x;
  for (unsigned j = 0; j < 3; j++) {
    if ((j == 0 && !y) || (j == 1 && !x) || (j == 2 && (!x || !y)))continue;
    cats_vpx__vp8_mv n = mv[at - (j == 0 ? mw : j == 1 ? 1 : mw + 1)];
    unsigned weight = j == 2 ? 1 : 2;
    if (!n.x && !n.y)count[0] += weight;
    else {
      if (!cats_vpx__vp8_eq(n, m[k]))m[++k] = n;
      count[k] += weight;
    }
  }
  if (count[3] && cats_vpx__vp8_eq(m[k], m[1]))count[1]++;
  if (count[2] > count[1]) {
    unsigned z = count[1];
    count[1] = count[2];
    count[2] = z;
    cats_vpx__vp8_mv t = m[1];
    m[1] = m[2];
    m[2] = t;
  }
  cats_vpx__vp8_mv best = count[1] >= count[0] ? m[1] : m[0];
  unsigned nonzero = (v.x || v.y) != 0;
  cats_vpx__bit(b, p[count[0]][0], nonzero);
  if (!nonzero)return;
  unsigned not_nearest = !cats_vpx__vp8_eq(v, m[1]);
  cats_vpx__bit(b, p[count[1]][1], not_nearest);
  if (!not_nearest)return;
  unsigned not_near = !cats_vpx__vp8_eq(v, m[2]);
  cats_vpx__bit(b, p[count[2]][2], not_near);
  if (!not_near)return;
  cats_vpx__bit(b, p[0][3], 0); /* NEWMV, not SPLITMV */
  cats_vpx__vp8_component(b, (v.y - best.y) * (qpel ? 1 : 4), 0);
  cats_vpx__vp8_component(b, (v.x - best.x) * (qpel ? 1 : 4), 1);
}
static inline unsigned cats_vpx__vp8_ref(const uint8_t *r, unsigned stride, unsigned w, unsigned h, int x, int y)
{
  unsigned sx = x < 0 ? 0u : (unsigned)x >= w ? w - 1 : (unsigned)x, sy = y < 0 ? 0u : (unsigned)y >= h ? h - 1 : (unsigned)y;
  return r[(size_t)sy * stride + sx];
}
/* RFC 6386 section 18.3. Version zero six-tap prediction; clamp the
 * intermediate horizontal pass to 8 bits before vertical filtering. */
static inline unsigned cats_vpx__vp8_subpel(const uint8_t *r, unsigned stride, unsigned w, unsigned h, int x, int y, int dx, int dy)
{
  static const int taps[8][6] = {{0, 0, 128, 0, 0, 0}, {0, -6, 123, 12, -1, 0}, {2, -11, 108, 36, -8, 1}, {0, -9, 93, 50, -6, 0}, {3, -16, 77, 77, -16, 3}, {0, -6, 50, 93, -9, 0}, {1, -8, 36, 108, -11, 2}, {0, -1, 12, 123, -6, 0}};
  int ix = cats_vpx__floor8(dx), iy = cats_vpx__floor8(dy), fx = dx - 8 * ix, fy = dy - 8 * iy;
  x += ix;
  y += iy;
  if (!fx && !fy)return cats_vpx__vp8_ref(r, stride, w, h, x, y);
  int total = 0;
  for (int j = 0; j < 6; j++)if (taps[fy][j]) {
      int v = 0;
      if (fx) {
        for (int i = 0; i < 6; i++)if (taps[fx][i])v += taps[fx][i] * (int)cats_vpx__vp8_ref(r, stride, w, h, x + i - 2, y + j - 2);
        v = cats_vpx__clip(cats_vpx__floor(v + 64, 7));
      } else v = (int)cats_vpx__vp8_ref(r, stride, w, h, x, y + j - 2);
      total += taps[fy][j] * v;
    }
  return (unsigned)cats_vpx__clip(cats_vpx__floor(total + 64, 7));
}
static inline unsigned cats_vpx__vp8_pred(const uint8_t *r, unsigned stride, unsigned w, unsigned h, int x, int y, cats_vpx__vp8_mv v, unsigned plane, unsigned qpel)
{
  if (qpel)return cats_vpx__vp8_subpel(r, stride, w, h, x, y, v.x * (plane ? 1 : 2), v.y * (plane ? 1 : 2));
  return cats_vpx__vp8_ref(r, stride, w, h, x + (plane ? v.x / 2 : v.x), y + (plane ? v.y / 2 : v.y));
}
static inline cats_vpx__vp8_mv cats_vpx__vp8_search(const uint8_t *src, const uint8_t *ref, unsigned w, unsigned h, unsigned sw, unsigned sh, unsigned x, unsigned y, unsigned range)
{
  size_t ps = (size_t)sw * sh, cs = ps / 4;
  unsigned cw = (w + 1) / 2, ch = (h + 1) / 2;
  cats_vpx__vp8_mv best = {0, 0};
  uint64_t bestcost = UINT64_MAX;
  /* Even luma motion keeps chroma integer. Compare all visible planes,
   * using absolute error and a small tie-breaking motion cost. */
  for (int dy = -(int)(range & ~1u); dy <= (int)range; dy += 2)for (int dx = -(int)(range & ~1u); dx <= (int)range; dx += 2) {
      if ((int)x + dx < 0 || (int)y + dy < 0 || (int)x+dx+16>(int)sw || (int)y + dy + 16 > (int)sh)continue;
      /* Keep shifted reference rectangles inside the visible picture to
       * avoid reliance on decoder padding semantics. Partial MBs can use zero. */
      if ((dx || dy) && ((int)x + dx + 16 > (int)w || (int)y + dy + 16 > (int)h))continue;
      uint64_t cost = (unsigned)(abs(dx) + abs(dy)) * 4u;
      for (unsigned p = 0; p < 3; p++) {
        unsigned ww = p ? cw : w, hh = p ? ch : h, stride = p ? sw / 2 : sw, step = p ? 8 : 16, xx = p ? x / 2 : x, yy = p ? y / 2 : y;
        size_t so = p ? (size_t)w * h + (p - 1) * (size_t)cw * ch : 0, ro = p ? ps + (p - 1) * cs : 0;
        for (unsigned j = 0; j < step && yy + j < hh; j++)for (unsigned i = 0; i < step && xx + i < ww; i++)
            cost += (unsigned)abs((int)src[so + (size_t)(yy + j) * ww + xx + i] - (int)cats_vpx__vp8_ref(ref + ro, stride, ww, hh, (int)(xx + i) + (p ? dx / 2 : dx), (int)(yy + j) + (p ? dy / 2 : dy)));
        if (cost >= bestcost)break;
      }
      if (cost < bestcost) {
        bestcost = cost;
        best.x = dx;
        best.y = dy;
      }
    }
  return best;
}
static inline void cats_vpx__vp8_qpel_try(const uint8_t *src, const uint8_t *ref, unsigned w, unsigned h, unsigned sw, unsigned sh, unsigned x, unsigned y, unsigned range, int dx, int dy, cats_vpx__vp8_mv *best, uint64_t *costbest)
{
  int lim = (int)range * 4;
  if (abs(dx) > lim || abs(dy) > lim)return;
  if ((dx || dy) && ((int)x * 4 + dx < 0 || (int)y * 4 + dy < 0 || (int)(x+16) * 4+dx>(int)w * 4 || (int)(y + 16) * 4 + dy > (int)h * 4))return;
  /* Padded VP8 reconstruction can differ beyond the visible edge; only
   * use fractional filters with their complete support inside the frame. */
  size_t ps = (size_t)sw * sh, cs = ps / 4;
  unsigned cw = (w + 1) / 2, ch = (h + 1) / 2;
  cats_vpx__vp8_mv v = {dx, dy};
  uint64_t cost = (unsigned)(abs(dx) + abs(dy));
  for (unsigned p = 0; p < 3; p++) {
    unsigned ww = p ? cw : w, hh = p ? ch : h, stride = p ? sw / 2 : sw, step = p ? 8 : 16, xx = p ? x / 2 : x, yy = p ? y / 2 : y;
    int ux = dx * (p ? 1 : 2), uy = dy * (p ? 1 : 2), ix = cats_vpx__floor8(ux), iy = cats_vpx__floor8(uy);
    if ((ux - ix * 8) && ((int)xx + ix < 2 || (int)(xx + step) + ix + 3 > (int)ww))return;
    if ((uy - iy * 8) && ((int)yy + iy < 2 || (int)(yy + step) + iy + 3 > (int)hh))return;
    size_t so = p ? (size_t)w * h + (p - 1) * (size_t)cw * ch : 0, ro = p ? ps + (p - 1) * cs : 0;
    for (unsigned j = 0; j < step && yy + j < hh; j++)for (unsigned i = 0; i < step && xx + i < ww; i++)
        cost += (unsigned)abs((int)src[so + (size_t)(yy + j) * ww + xx + i] - (int)cats_vpx__vp8_pred(ref + ro, stride, ww, hh, (int)(xx + i), (int)(yy + j), v, p, 1));
    if (cost >= *costbest)return;
  }
  *costbest = cost;
  *best = v;
}
static inline cats_vpx__vp8_mv cats_vpx__vp8_qpel_search(const uint8_t *src, const uint8_t *ref, unsigned w, unsigned h, unsigned sw, unsigned sh, unsigned x, unsigned y, unsigned range)
{
  cats_vpx__vp8_mv v = cats_vpx__vp8_search(src, ref, w, h, sw, sh, x, y, range);
  v.x *= 4;
  v.y *= 4;
  uint64_t best = UINT64_MAX;
  cats_vpx__vp8_qpel_try(src, ref, w, h, sw, sh, x, y, range, v.x, v.y, &v, &best);
  for (int step = 4; step; step /= 2) {
    int bx = v.x, by = v.y;
    for (int j = -1; j <= 1; j++)for (int i = -1; i <= 1; i++)if (i || j)cats_vpx__vp8_qpel_try(src, ref, w, h, sw, sh, x, y, range, bx + i * step, by + j * step, &v, &best);
  }
  return v;
}
static inline void cats_vpx__vp8_wht(const int a[16], int b[16])
{
  static const int h[4][4] = {{1, 1, 1, 1}, {1, 1, -1, -1}, {1, -1, -1, 1}, {1, -1, 1, -1}};
  int t[16];
  for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
      int s = 0;
      for (unsigned i = 0; i < 4; i++)s += h[y][i] * a[i * 4 + x];
      t[y * 4 + x] = s;
    }
  for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
      int s = 0;
      for (unsigned i = 0; i < 4; i++)s += t[y * 4 + i] * h[x][i];
      b[y * 4 + x] = s;
    }
}
static inline int cats_vpx__vp8_quant(double v, unsigned step)
{
  int a = (int)lround(v / step);
  return a > 2114 ? 2114 : a < -2114 ? -2114 : a;
}
static inline int cats_vpx__vp8_inter(const uint8_t *src, const cats_vpx_config *c, const uint8_t *ref, unsigned range, uint8_t **recon, uint8_t **out, size_t *bytes, cats_vpx_vp8_mc_stats *stats)
{
  unsigned w = c->width, h = c->height, q = c->quant_index, mw = (w + 15) / 16, mh = (h + 15) / 16, sw = mw * 16, sh = mh * 16, cw = (w + 1) / 2, ch = (h + 1) / 2;
  size_t ps = (size_t)sw * sh, cs = ps / 4, total = ps + 2 * cs;
  uint8_t *r = (uint8_t*)malloc(total),*nz = (uint8_t*)calloc(total / 16, 1),*y2 = (uint8_t*)calloc(mw, 1);
  cats_vpx__vp8_mv *mv = (cats_vpx__vp8_mv*)calloc((size_t)mw * mh, sizeof(*mv));
  cats_vpx__bool hdr = {NULL, 0, 0, 0, 255, 24, 0}, tok = {NULL, 0, 0, 0, 255, 24, 0};
  cats_vpx_vp8_mc_stats st = {{1, 0, 0, 0, 1, 0}, 0, 0, 0};
  int rc = -2;
  static const uint8_t mvup[38] = {237, 246, 253, 253, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 250, 250, 252, 254, 254, 231, 243, 245, 253, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 251, 251, 254, 254, 254};
  if (!r || !nz || !y2 || !mv)goto done;
  {
    double m[16];
    for (unsigned u = 0; u < 4; u++)for (unsigned i = 0; i < 4; i++)m[u * 4 + i] = (u ? sqrt(0.5) : 0.5) * cos(3.14159265358979323846 * (2 * i + 1) * u / 8);
    cats_vpx__lit(&hdr, 1 + 1 + 6 + 3 + 1 + 2, 0); /* segmentation and filter off, one partition */
    cats_vpx__lit(&hdr, 7, q);
    cats_vpx__lit(&hdr, 5, 0);
    cats_vpx__lit(&hdr, 8, 0);
    cats_vpx__lit(&hdr, 1, 0);
    cats_vpx__lit(&hdr, 1, 1);
    for (unsigned i = 0; i < 1056; i++)cats_vpx__bit(&hdr, cats_vpx__update[i], 0);
    cats_vpx__lit(&hdr, 1, 1);
    cats_vpx__lit(&hdr, 8, 128);
    cats_vpx__lit(&hdr, 8, 128);
    cats_vpx__lit(&hdr, 8, 255);
    cats_vpx__lit(&hdr, 8, 128);
    cats_vpx__lit(&hdr, 2, 0);
    for (unsigned i = 0; i < 38; i++)cats_vpx__bit(&hdr, mvup[i], 0);
    for (unsigned my = 0; my < mh; my++) {
      unsigned lefty2 = 0;
      for (unsigned mx = 0; mx < mw; mx++) {
        unsigned x = mx * 16, y = my * 16, qpel = !!(range & CATS_VPX_SEARCH_QPEL);
        cats_vpx__vp8_mv v = qpel ? cats_vpx__vp8_qpel_search(src, ref, w, h, sw, sh, x, y, range & ~CATS_VPX_SEARCH_QPEL) : cats_vpx__vp8_search(src, ref, w, h, sw, sh, x, y, range);
        int coeff[24][16], pred[24][16], dc[16], wh[16], qy2[16], dy2[16], idc[16];
        unsigned steps[24][2];
        int any = 0;
        for (unsigned p = 0; p < 3; p++) {
          unsigned ww = p ? cw : w, hh = p ? ch : h, stride = p ? sw / 2 : sw, nb = p ? 2 : 4, xx = p ? x / 2 : x, yy = p ? y / 2 : y;
          size_t so = p ? (size_t)w * h + (p - 1) * (size_t)cw * ch : 0, ro = p ? ps + (p - 1) * cs : 0;
          for (unsigned by = 0; by < nb; by++)for (unsigned bx = 0; bx < nb; bx++) {
              unsigned k = p ? 16 + (p - 1) * 4 + by * 2 + bx : by * 4 + bx, tx = xx + bx * 4, ty = yy + by * 4;
              int res[16];
              steps[k][0] = cats_vpx__dc[q];
              if (p && steps[k][0] > 132)steps[k][0] = 132;
              steps[k][1] = cats_vpx__ac[q];
              for (unsigned j = 0; j < 4; j++)for (unsigned i = 0; i < 4; i++) {
                  unsigned sx = tx + i < ww ? tx + i : ww - 1, sy = ty + j < hh ? ty + j : hh - 1;
                  /* With zero motion, padded predictor values cannot affect any
                   * visible sample through spatial prediction (all P blocks inter). */
                  pred[k][j * 4 + i] = (int)cats_vpx__vp8_pred(ref + ro, stride, ww, hh, (int)(tx + i), (int)(ty + j), v, p, qpel);
                  res[j * 4 + i] = (int)src[so + (size_t)sy * ww + sx] - pred[k][j * 4 + i];
                }
              for (unsigned a = 0; a < 4; a++)for (unsigned b = 0; b < 4; b++) {
                  unsigned z = a * 4 + b;
                  double s = 0;
                  for (unsigned j = 0; j < 4; j++)for (unsigned i = 0; i < 4; i++)s += m[a * 4 + j] * m[b * 4 + i] * res[j * 4 + i];
                  if (!p && !z) {
                    dc[k] = (int)lround(2 * s);
                    coeff[k][0] = 0;
                  } else {
                    coeff[k][z] = cats_vpx__vp8_quant(2 * s, steps[k][z != 0]);
                    if (coeff[k][z]) {
                      any = 1;
                      st.base.nonzero_coefficients++;
                    }
                  }
                }
            }
        }
        cats_vpx__vp8_wht(dc, wh);
        unsigned y2dc = 2u * cats_vpx__dc[q], y2ac = cats_vpx__ac[q] * 155u / 100u;
        if (y2ac < 8)y2ac = 8;
        for (unsigned i = 0; i < 16; i++) {
          unsigned step = i ? y2ac : y2dc;
          qy2[i] = cats_vpx__vp8_quant(wh[i] / 2.0, step);
          dy2[i] = qy2[i] * (int)step;
          if (qy2[i]) {
            any = 1;
            st.base.nonzero_coefficients++;
          }
        }
        cats_vpx__vp8_wht(dy2, idc);
        cats_vpx__bit(&hdr, 128, !any);
        cats_vpx__bit(&hdr, 128, 1);
        cats_vpx__bit(&hdr, 255, 0);
        cats_vpx__vp8_mode(&hdr, mv, mw, mx, my, v, qpel);
        mv[(size_t)my * mw + mx] = v;
        if (v.x || v.y)st.motion_blocks++;
        else st.zero_motion_blocks++;
        if (any)st.residual_blocks++;
        else st.base.skipped_macroblocks++;
        if (any)lefty2 = y2[mx] = (uint8_t)cats_vpx__tokens(&tok, qy2, 1, lefty2 + y2[mx]);
        else lefty2 = y2[mx] = 0;
        for (unsigned p = 0; p < 3; p++) {
          unsigned stride = p ? sw / 2 : sw, nb = p ? 2 : 4, xx = p ? x / 2 : x, yy = p ? y / 2 : y;
          size_t ro = p ? ps + (p - 1) * cs : 0;
          uint8_t *np = nz + ro / 16;
          for (unsigned by = 0; by < nb; by++)for (unsigned bx = 0; bx < nb; bx++) {
              unsigned k = p ? 16 + (p - 1) * 4 + by * 2 + bx : by * 4 + bx, tx = xx + bx * 4, ty = yy + by * 4, bs = stride / 4, ix = tx / 4, iy = ty / 4;
              size_t ni = (size_t)iy * bs + ix;
              unsigned ctx = (ix ? np[ni - 1] : 0) + (iy ? np[ni - bs] : 0);
              np[ni] = any ? (uint8_t)cats_vpx__tokens(&tok, coeff[k], p ? 2 : 0, ctx) : 0;
              int dq[16], tmp[16], a[16];
              for (unsigned z = 0; z < 16; z++)dq[z] = coeff[k][z] * (int)steps[k][z != 0];
              if (!p)dq[0] = cats_vpx__floor(idc[k] + 3, 3);
              for (unsigned i = 0; i < 4; i++)cats_vpx__idct1(dq + i, 4, tmp + i, 4);
              for (unsigned i = 0; i < 4; i++)cats_vpx__idct1(tmp + i * 4, 1, a + i * 4, 1);
              for (unsigned j = 0; j < 4; j++)for (unsigned i = 0; i < 4; i++)r[ro + (size_t)(ty + j) * stride + tx + i] = (uint8_t)cats_vpx__clip(pred[k][j * 4 + i] + cats_vpx__floor(a[j * 4 + i] + 4, 3));
            }
        }
      }
    }
    cats_vpx__finish(&hdr);
    cats_vpx__finish(&tok);
    if (hdr.bad || tok.bad || hdr.n > 0x7ffff || tok.n > SIZE_MAX - hdr.n - 3)goto done;
    size_t n = 3 + hdr.n + tok.n;
    uint8_t *p = (uint8_t*)malloc(n);
    if (!p)goto done;
    cats_vpx__le(p, ((uint32_t)hdr.n << 5) | 17u, 3);
    memcpy(p + 3, hdr.p, hdr.n);
    memcpy(p + 3 + hdr.n, tok.p, tok.n);
    st.base.bytes = n;
    *out = p;
    *bytes = n;
    *recon = r;
    r = NULL;
    if (stats) * stats = st;
    rc = 0;
  }
done: free(r);
  free(nz);
  free(y2);
  free(mv);
  free(hdr.p);
  free(tok.p);
  return rc;
}
/* v1701: internal VP8 references use macroblock-aligned plane strides.
 * Export only visible samples, including ceil-rounded chroma dimensions. */
static inline void cats_vpx__vp8_copy_visible_v1701(uint8_t *dst, const uint8_t *ref, unsigned w, unsigned h)
{
  unsigned sw = (w + 15u) / 16u * 16u, sh = (h + 15u) / 16u * 16u;
  size_t ps = (size_t)sw * sh;
  for (unsigned k = 0; k < 3; k++) {
    unsigned ww = k ? (w + 1u) / 2u : w, hh = k ? (h + 1u) / 2u : h, stride = k ? sw / 2u : sw;
    const uint8_t *r = ref + (k ? ps + (k - 1u) * ps / 4u : 0);
    for (unsigned j = 0; j < hh; j++) {
      memcpy(dst, r + (size_t)j * stride, ww);
      dst += ww;
    }
  }
}
/* Compare tight source with the visible part of the padded VP8 reference.
 * A uint64_t accumulator covers even 4096x4096 YUV420 at full contrast. */
static inline uint64_t cats_vpx__vp8_visible_sse_v1701(const uint8_t *src, const uint8_t *ref, unsigned w, unsigned h)
{
  unsigned sw = (w + 15u) / 16u * 16u, sh = (h + 15u) / 16u * 16u;
  size_t ps = (size_t)sw * sh;
  uint64_t sum = 0;
  for (unsigned k = 0; k < 3; k++) {
    unsigned ww = k ? (w + 1u) / 2u : w, hh = k ? (h + 1u) / 2u : h, stride = k ? sw / 2u : sw;
    const uint8_t *r = ref + (k ? ps + (k - 1u) * ps / 4u : 0);
    for (unsigned j = 0; j < hh; j++)for (unsigned x = 0; x < ww; x++) {
        int d = (int) * src++ -(int)r[(size_t)j * stride + x];
        sum += (unsigned)(d * d);
      }
  }
  return sum;
}
/* Optional tight reconstruction buffer is for independent testing; public
 * APIs allocate only the output bitstream. Failure leaves outputs untouched. */
static inline int cats_vpx__vp8_mc_ivf(const uint8_t *src, size_t samples, size_t frames, const cats_vpx_config *c, unsigned num, unsigned den, unsigned key, unsigned range, uint8_t **out, size_t *bytes, cats_vpx_vp8_mc_stats *stats, uint8_t *recon)
{
  if (!src || !c || !out || !bytes || !frames || frames > UINT32_MAX || !num || !den || !key || !cats_vpx__valid_range(range, 0) || c->quant_index > 127)return -1;
  size_t fs = cats_vpx_frame_samples(c->width, c->height);
  if (!fs || frames > SIZE_MAX / fs || samples != fs * frames)return -1;
  size_t len = 32;
  uint8_t *p = (uint8_t*)calloc(32, 1),*ref = NULL;
  cats_vpx_vp8_mc_stats st = {{frames, 0, 0, 0, 0, 0}, 0, 0, 0};
  if (!p)return -2;
  memcpy(p, "DKIF", 4);
  cats_vpx__le(p + 6, 32, 2);
  memcpy(p + 8, "VP80", 4);
  cats_vpx__le(p + 12, c->width, 2);
  cats_vpx__le(p + 14, c->height, 2);
  cats_vpx__le(p + 16, num, 4);
  cats_vpx__le(p + 20, den, 4);
  cats_vpx__le(p + 24, frames, 4);
  for (size_t i = 0; i < frames; i++) {
    uint8_t *f = NULL,*newref = NULL;
    size_t n = 0;
    cats_vpx_vp8_mc_stats s = {{0, 0, 0, 0, 0, 0}, 0, 0, 0};
    int rc = i % key ? cats_vpx__vp8_inter(src + i * fs, c, ref, range, &newref, &f, &n, &s) : cats_vpx__encode_frame(src + i * fs, fs, c, NULL, NULL, &newref, &f, &n, &s.base);
    free(ref);
    ref = newref;
    if (rc) {
      free(p);
      return rc;
    }
    if (n > UINT32_MAX || len > SIZE_MAX - 12 || n > SIZE_MAX - 12 - len) {
      free(f);
      free(p);
      free(ref);
      return -2;
    }
    uint8_t *np = (uint8_t*)realloc(p, len + 12 + n);
    if (!np) {
      free(f);
      free(p);
      free(ref);
      return -2;
    }
    p = np;
    cats_vpx__le(p + len, n, 4);
    cats_vpx__le(p + len + 4, i, 8);
    memcpy(p + len + 12, f, n);
    len += 12 + n;
    free(f);
    st.base.nonzero_coefficients += s.base.nonzero_coefficients;
    st.base.key_frames += s.base.key_frames;
    st.base.inter_frames += s.base.inter_frames;
    st.base.skipped_macroblocks += s.base.skipped_macroblocks;
    st.motion_blocks += s.motion_blocks;
    st.residual_blocks += s.residual_blocks;
    st.zero_motion_blocks += s.zero_motion_blocks;
    if (recon) {
      cats_vpx__vp8_copy_visible_v1701(recon, ref, c->width, c->height);
      recon += fs;
    }
  }
  free(ref);
  st.base.bytes = len;
  *out = p;
  *bytes = len;
  if (stats) * stats = st;
  return 0;
}
static inline int cats_vpx_encode_vp8_ivf_mc(const uint8_t *src, size_t samples, size_t frames, const cats_vpx_config *c, unsigned num, unsigned den, unsigned key, unsigned range, uint8_t **out, size_t *bytes, cats_vpx_vp8_mc_stats *stats)
{
  return cats_vpx__vp8_mc_ivf(src, samples, frames, c, num, den, key, range, out, bytes, stats, NULL);
}
static inline int cats_vpx_encode_vp8_webm_mc(const uint8_t *src, size_t samples, size_t frames, const cats_vpx_config *c, unsigned num, unsigned den, unsigned key, unsigned range, uint8_t **out, size_t *bytes, cats_vpx_vp8_mc_stats *stats)
{
  if (!out || !bytes || !num || !den || num > 1000000 || den > 1000000 || (uint64_t)num > 1000 * (uint64_t)den)return -1;
  uint8_t *ivf = NULL;
  size_t n = 0;
  cats_vpx_vp8_mc_stats st;
  int rc = cats_vpx_encode_vp8_ivf_mc(src, samples, frames, c, num, den, key, range, &ivf, &n, &st);
  if (rc)return rc;
  rc = cats_vpx__webm_from_ivf(ivf, n, frames, c, num, den, 0, out, bytes, &st.base);
  if (!rc && stats) * stats = st;
  return rc;
}
/* v1434: shared VP8/VP9 measured, container-inclusive rate controller.
 * RFC 6386 and VP9 uncompressed/compressed quantizer syntax is emitted by
 * the existing motion-compensated encoders; no new external codec calls.
 * A bounded search retains only actual packets and their reconstructed
 * reference. No padding, dropped pictures, or fake rate metadata. */
typedef struct {
  unsigned width, height, bitrate, fps_num, fps_den, key_interval, motion_range, q_min, q_max;
  uint64_t burst_bytes, max_payload_bytes;
} cats_vpx_rate_config;
typedef struct {
  cats_vpx_stats base;
  size_t motion_blocks, residual_blocks, zero_motion_blocks, payload_bytes, max_payload_bytes, trials, passes;
  unsigned min_q, max_q;
  uint64_t budget_bytes;
} cats_vpx_rate_stats;
/* floor(frames*den*bitrate/(8*num)), saturating only beyond UINT64_MAX.
 * Caller validates the frame and rate bounds before entering the search. */
static inline uint64_t cats_vpx__rate_budget(const cats_vpx_rate_config *c, size_t frames)
{
  uint64_t t = (uint64_t)frames * c->fps_den, d = 8ull * c->fps_num;
  if (!d || !c->bitrate)return 0;
  uint64_t a = t / d, b = (t % d) * c->bitrate / d;
  return a > (UINT64_MAX - b) / c->bitrate ? UINT64_MAX : a * c->bitrate + b;
}
static inline unsigned cats_vpx__rate_vint(uint64_t n)
{
  unsigned k = 1;
  while (k < 8 && n >= (UINT64_C(1) << (7 * k)) - 1)k++;
  return k;
}
static inline uint64_t cats_vpx__rate_wire(size_t n, size_t i, const cats_vpx_rate_config *c, int webm)
{
  if (!webm)return (uint64_t)n + 12;
  uint64_t ts = ((uint64_t)i * 1000 * c->fps_den + c->fps_num / 2) / c->fps_num;
  uint64_t block = (uint64_t)n + 4, cluster = 2 + cats_vpx__be_width(ts) +1 + cats_vpx__rate_vint(block) + block;
  return 4 + cats_vpx__rate_vint(cluster) + cluster;
}
typedef struct {
  uint8_t *packet,*ref;
  size_t n;
  unsigned q, slot;
  uint64_t wire;
  cats_vpx_rate_stats st;
} cats_vpx__rate_candidate;
static inline void cats_vpx__rate_clear(cats_vpx__rate_candidate *a)
{
  free(a->packet);
  free(a->ref);
  memset(a, 0, sizeof(*a));
}
static inline int cats_vpx__rate_try(const uint8_t *src, size_t fs, const uint8_t *ref, const cats_vpx_rate_config *c, unsigned q, size_t i, int vp9, int webm, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, unsigned layout, unsigned slot, unsigned refresh, cats_vpx__rate_candidate *a)
{
  cats_vpx_config cfg = {c->width, c->height, q};
  int rc;
  int key = i % c->key_interval == 0;
  memset(a, 0, sizeof(*a));
  a->q = q;
  a->slot = key ? 255u : slot;
  if (vp9) {
    cats_vpx_vp9_ip_stats st;
    unsigned depth = vp9 == 1 ? 8u : (unsigned)vp9;
    memset(&st, 0, sizeof(st));
    a->ref = (uint8_t*)malloc(fs);
    if (!a->ref)return -2;
    rc = key ? cats_vpx__vp9_key_format_tiles_q(src, fs / (depth > 8 ? 2 : 1), &cfg, depth, chroma, &a->packet, &a->n, &st.base, a->ref, delta, layout) : cats_vpx__vp9_inter_format_slots_v1602(src, ref, a->ref, &cfg, c->motion_range, depth, chroma, &a->packet, &a->n, &st, delta, layout, slot, refresh);
    a->st.base = st.base;
    a->st.motion_blocks = st.motion_blocks;
    a->st.residual_blocks = st.residual_blocks;
    a->st.zero_motion_blocks = st.zero_motion_blocks;
  } else {
    cats_vpx_vp8_mc_stats st;
    memset(&st, 0, sizeof(st));
    rc = key ? cats_vpx__encode_frame(src, fs, &cfg, NULL, NULL, &a->ref, &a->packet, &a->n, &st.base) : cats_vpx__vp8_inter(src, &cfg, ref, c->motion_range, &a->ref, &a->packet, &a->n, &st);
    a->st.base = st.base;
    a->st.motion_blocks = st.motion_blocks;
    a->st.residual_blocks = st.residual_blocks;
    a->st.zero_motion_blocks = st.zero_motion_blocks;
  }
  if (rc || !a->packet || !a->ref || !a->n || a->n > UINT32_MAX) {
    cats_vpx__rate_clear(a);
    return rc ? rc : -2;
  }
  a->wire = cats_vpx__rate_wire(a->n, i, c, webm);
  return 0;
}
/* At each measured Q, select the smallest actual packet across permitted
 * reconstructed reference slots; equal packet sizes favor lower SSE. The
 * existing rate search then chooses Q using exact soft/hard byte budgets. */
static inline int cats_vpx__rate_try_refs_v1602(const uint8_t *src, size_t fs, const uint8_t *ref, const cats_vpx_rate_config *c, unsigned q, size_t i, int vp9, int webm, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, unsigned layout, const cats_vpx_vp9_ref_v1602 *rp, uint8_t *const *slots, size_t *trials, cats_vpx__rate_candidate *best)
{
  if (!rp || i % c->key_interval == 0) {
    (*trials)++;
    return cats_vpx__rate_try(src, fs, ref, c, q, i, vp9, webm, chroma, delta, layout, 0, rp ? 255u : 1u, best);
  }
  unsigned depth = (unsigned)vp9;
  uint64_t dist = UINT64_MAX;
  memset(best, 0, sizeof(*best));
  for (unsigned j = 0; j < 8; j++) {
    if (rp->slot != 255 && rp->slot != j)continue;
    if (rp->slot == 255) {
      unsigned k = 0;
      while (k < j && slots[k] != slots[j])k++;
      if (k < j)continue;
    }
    cats_vpx__rate_candidate a;
    (*trials)++;
    int rc = cats_vpx__rate_try(src, fs, slots[j], c, q, i, vp9, webm, chroma, delta, layout, j, rp->refresh, &a);
    if (rc) {
      cats_vpx__rate_clear(best);
      return rc;
    }
    uint64_t d = cats_vpx__vp9_dist_v1602(src, a.ref, fs / (depth > 8 ? 2 : 1), depth);
    if (!best->packet || a.n < best->n || (a.n == best->n && d < dist)) {
      cats_vpx__rate_clear(best);
      *best = a;
      dist = d;
    } else cats_vpx__rate_clear(&a);
  }
  return best->packet ? 0 : -2;
}
/* Prefer the finest measured Q meeting the soft allocation. If that is
 * impossible, prefer the smallest measured packet meeting the hard cap.
 * Quantized motion/entropy sizes need not be monotonic, so the search is
 * bounded and does not promise a globally optimal schedule. */
static inline int cats_vpx__rate_pick(const uint8_t *src, size_t fs, const uint8_t *ref, const cats_vpx_rate_config *c, size_t i, int vp9, int webm, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, unsigned layout, unsigned floor_q, uint64_t soft, uint64_t hard, const cats_vpx_vp9_ref_v1602 *rp, uint8_t *const *slots, size_t *trials, cats_vpx__rate_candidate *best)
{
  unsigned lo = floor_q, hi = c->q_max, q = lo, seen[256] = {0};
  int first = 1;
  memset(best, 0, sizeof(*best));
  for (;;) {
    cats_vpx__rate_candidate a;
    int rc = cats_vpx__rate_try_refs_v1602(src, fs, ref, c, q, i, vp9, webm, chroma, delta, layout, rp, slots, trials, &a);
    if (rc) {
      cats_vpx__rate_clear(best);
      return rc;
    }
    seen[q] = 1;
    int fit = a.wire <= hard && (!c->max_payload_bytes || a.n <= c->max_payload_bytes);
    int good = fit && a.wire <= soft;
    int best_good = best->packet && best->wire <= soft;
    if (fit && (!best->packet || (good && (!best_good || q < best->q)) || (!good && !best_good && (a.wire < best->wire||(a.wire==best->wire && q < best->q))))) {
      cats_vpx__rate_clear(best);
      *best = a;
      memset(&a, 0, sizeof(a));
    }
    cats_vpx__rate_clear(&a);
    if (first) {
      first = 0;
      if (good || lo == hi)break;
      lo++;
      q = hi;
      continue;
    }
    if (good) {
      if (q == 0)break;
      hi = q - 1;
    } else lo = q + 1;
    if (lo > hi)break;
    q = lo + (hi - lo) / 2;
    if (seen[q])break;
  }
  /* Upper endpoint may be larger than a nearby lower Q. Sparse fallback
   * samples are useful when a nominal maximum-Q trial cannot fit at all. */
  if (!best->packet || best->wire > soft) {
    for (unsigned j = 1; j < 8; j++) {
      q = floor_q + (c->q_max - floor_q) * j / 8;
      if (seen[q])continue;
      seen[q] = 1;
      cats_vpx__rate_candidate a;
      int rc = cats_vpx__rate_try_refs_v1602(src, fs, ref, c, q, i, vp9, webm, chroma, delta, layout, rp, slots, trials, &a);
      if (rc) {
        cats_vpx__rate_clear(best);
        return rc;
      }
      int good = a.wire <= soft, best_good = best->packet && best->wire <= soft;
      if (a.wire <= hard && (!c->max_payload_bytes || a.n <= c->max_payload_bytes)&&(!best->packet||(good&&(!best_good||q<best->q))||(!good&&!best_good&&(a.wire<best->wire || (a.wire == best->wire && q < best->q))))) {
        cats_vpx__rate_clear(best);
        *best = a;
        memset(&a, 0, sizeof(a));
      }
      cats_vpx__rate_clear(&a);
    }
  }
  return best->packet ? 0 : -4;
}
/* recon and trace are optional internal test-only buffers (one tight
 * reconstructed frame per input frame, and one byte Q per frame). They
 * may be partially written on failure; all public outputs are atomic. */
static inline int cats_vpx__rate_validate(const uint8_t *src, size_t samples, size_t frames, const cats_vpx_rate_config *c, int vp9, unsigned chroma, size_t *frame_bytes)
{
  if (!src || !c || !frames || frames > 1000000 || !c->bitrate || c->bitrate > 1000000000u || !c->fps_num || !c->fps_den || c->fps_num > 1000000 || c->fps_den > 1000000 || (uint64_t)c->fps_num > 1000ull * c->fps_den || !c->key_interval || !cats_vpx__valid_range(c->motion_range, vp9) || c->q_min > c->q_max || c->q_max > (vp9 ? 255u : 127u))return -1;
  size_t fs = cats_vpx_vp9_frame_samples(c->width, c->height, chroma);
  if (!vp9 && chroma != CATS_VPX_420)return -1;
  unsigned depth = vp9 == 0 || vp9 == 1 ? 8u : (unsigned)vp9, sb = depth == 8 ? 1 : 2;
  if (!cats_vpx__vp9_valid_depth(depth) || !fs || frames > SIZE_MAX / fs / sb || samples != fs * frames || !cats_vpx__vp9_valid_samples(src, samples, depth))return -1;
  *frame_bytes = fs * sb;
  return 0;
}
static inline int cats_vpx__rate_deltas_valid(const cats_vpx_vp9_deltas_v1503 *d, size_t n, size_t frames, int vp9)
{
  if (!d)return n == 0;
  if (!vp9 || (n != 1 && n != frames))return 0;
  for (size_t i = 0; i < n; i++)if (!cats_vpx__vp9_delta_valid(d + i))return 0;
  return 1;
}
static inline int cats_vpx__rate_encode_refs_v1603(const uint8_t *src, size_t samples, size_t frames, const cats_vpx_rate_config *c, int vp9, int webm, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats, uint8_t *recon, uint8_t *trace, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, unsigned layout, int use_refs, const cats_vpx_vp9_ref_v1602 *refplan, cats_vpx_vp9_ref_v1602 *reftrace, int show_existing, size_t *shown_existing)
{
  size_t fs = 0;
  if (!out || !bytes || cats_vpx__rate_validate(src, samples, frames, c, vp9, chroma, &fs) || !cats_vpx__rate_deltas_valid(delta, delta_count, frames, vp9) || (!vp9 && layout) || !cats_vpx__vp9_layout_valid_v1601(c->width, c->height, layout))return -1;
  cats_vpx_config cfg = {c->width, c->height, c->q_min};
  uint64_t total = cats_vpx__rate_budget(c, frames), header = 32;
  if (webm) {
    uint8_t *dummy = (uint8_t*)calloc(32, 1),*head = NULL;
    size_t n = 0;
    cats_vpx_stats hs = {0, 0, 0, 0, 0, 0};
    if (!dummy)return -2;
    int rc = cats_vpx__webm_from_ivf(dummy, 32, 0, &cfg, c->fps_num, c->fps_den, vp9, &head, &n, &hs);
    if (rc)return rc;
    header = n;
    free(head);
  }
  if (total <= header)return -4;
  size_t trials = 0, passes = 0;
  unsigned previous_floor = 256;
  for (unsigned pass = 0; pass <= 4; pass++) {
    unsigned floor_q = c->q_min + ((c->q_max - c->q_min) * pass + 3) / 4;
    if (floor_q == previous_floor)continue;
    previous_floor = floor_q;
    passes++;
    cats_vpx_rate_stats st;
    memset(&st, 0, sizeof(st));
    st.base.frames = frames;
    st.min_q = 256;
    st.budget_bytes = total;
    cats_vpx__bool ivf = {NULL, 0, 0, 0, 0, 0, 0};
    uint8_t ih[32] = {0},*ref = NULL,*slots[8] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
    uint64_t wire = header;
    int rc = 0;
    size_t shown = 0;
    memcpy(ih, "DKIF", 4);
    cats_vpx__le(ih + 6, 32, 2);
    memcpy(ih + 8, vp9 ? "VP90" : "VP80", 4);
    cats_vpx__le(ih + 12, c->width, 2);
    cats_vpx__le(ih + 14, c->height, 2);
    cats_vpx__le(ih + 16, c->fps_num, 4);
    cats_vpx__le(ih + 20, c->fps_den, 4);
    cats_vpx__le(ih + 24, frames, 4);
    cats_vpx__eb_data(&ivf, ih, 32);
    if (ivf.bad)return -2;
    for (size_t i = 0; i < frames; i++) {
      uint64_t cap = cats_vpx__rate_budget(c, i + 1);
      if (i + 1 < frames) {
        cap = c->burst_bytes > UINT64_MAX - cap ? UINT64_MAX : cap + c->burst_bytes;
        if (cap > total)cap = total;
      } else cap = total;
      if (wire >= cap) {
        rc = -4;
        break;
      }
      uint64_t hard = cap - wire, left = total - wire;
      size_t keys = (frames - 1) / c->key_interval + 1 - (i ? (i - 1) / c->key_interval + 1 : 0), weight = i % c->key_interval == 0 ? 3 : 1, weights = frames - i + 2 * keys;
      uint64_t soft = (left / weights) * weight + (left % weights) * weight / weights;
      if (soft > hard)soft = hard;
      size_t pos = i % c->key_interval;
      cats_vpx_vp9_ref_v1602 rp = {255, (uint8_t)(pos ? 1u | (pos % 4 == 0 ? 2u : 0u) | (pos % 8 == 0 ? 4u : 0u) : 255u)};
      if (refplan)rp = refplan[i];
      if (show_existing && use_refs && pos && (!refplan || !rp.refresh)) {
        unsigned j = cats_vpx__vp9_show_match_v1603(src + i * fs, fs, slots, rp.slot);
        if (j < 8) {
          uint8_t packet[2], fh[12];
          size_t pn = cats_vpx__vp9_show_packet_v1603(packet, (unsigned)vp9, chroma, j);
          uint64_t nw = cats_vpx__rate_wire(pn, i, c, webm);
          if (nw > hard || (c->max_payload_bytes && pn > c->max_payload_bytes)) {
            rc = -4;
            break;
          }
          cats_vpx__le(fh, pn, 4);
          cats_vpx__le(fh + 4, i, 8);
          cats_vpx__eb_data(&ivf, fh, 12);
          cats_vpx__eb_data(&ivf, packet, pn);
          if (ivf.bad) {
            rc = -2;
            break;
          }
          wire += nw;
          st.payload_bytes += pn;
          if (pn > st.max_payload_bytes)st.max_payload_bytes = pn;
          st.base.inter_frames++;
          shown++;
          /* No Q is signaled. Use the current floor as a reproducible trace value. */
          if (floor_q < st.min_q)st.min_q = floor_q;
          if (floor_q > st.max_q)st.max_q = floor_q;
          if (trace)trace[i] = (uint8_t)floor_q;
          if (recon)memcpy(recon + i * fs, slots[j], fs);
          if (reftrace) {
            reftrace[i].slot = (uint8_t)j;
            reftrace[i].refresh = 0;
          }
          continue;
        }
      }
      cats_vpx__rate_candidate best;
      rc = cats_vpx__rate_pick(src + i * fs, fs, ref, c, i, vp9, webm, chroma, delta_count > 1 ? delta + i : delta, layout, floor_q, soft, hard, use_refs ? &rp : NULL, slots, &trials, &best);
      if (rc)break;
      uint8_t fh[12];
      cats_vpx__le(fh, best.n, 4);
      cats_vpx__le(fh + 4, i, 8);
      cats_vpx__eb_data(&ivf, fh, 12);
      cats_vpx__eb_data(&ivf, best.packet, best.n);
      if (ivf.bad) {
        cats_vpx__rate_clear(&best);
        rc = -2;
        break;
      }
      wire += best.wire;
      st.payload_bytes += best.n;
      if (best.n > st.max_payload_bytes)st.max_payload_bytes = best.n;
      st.base.key_frames += best.st.base.key_frames;
      st.base.inter_frames += best.st.base.inter_frames;
      st.base.skipped_macroblocks += best.st.base.skipped_macroblocks;
      st.base.nonzero_coefficients += best.st.base.nonzero_coefficients;
      st.motion_blocks += best.st.motion_blocks;
      st.residual_blocks += best.st.residual_blocks;
      st.zero_motion_blocks += best.st.zero_motion_blocks;
      if (best.q < st.min_q)st.min_q = best.q;
      if (best.q > st.max_q)st.max_q = best.q;
      if (trace)trace[i] = (uint8_t)best.q;
      if (!use_refs) {
        free(ref);
      }
      ref = best.ref;
      best.ref = NULL;
      if (recon) {
        uint8_t *dst = recon + i * fs;
        if (vp9)memcpy(dst, ref, fs);
        else {
          unsigned w = c->width, h = c->height, sw = (w + 15) / 16 * 16, sh = (h + 15) / 16 * 16;
          size_t ps = (size_t)sw * sh;
          for (unsigned k = 0; k < 3; k++) {
            unsigned ww = k ? (w + 1) / 2 : w, hh = k ? (h + 1) / 2 : h, stride = k ? sw / 2 : sw;
            const uint8_t *r = ref + (k ? ps + (k - 1) * ps / 4 : 0);
            for (unsigned j = 0; j < hh; j++) {
              memcpy(dst, r + (size_t)j * stride, ww);
              dst += ww;
            }
          }
        }
      }
      if (use_refs) {
        if (reftrace) {
          reftrace[i].slot = (uint8_t)best.slot;
          reftrace[i].refresh = rp.refresh;
        }
        cats_vpx__vp9_slots_commit_v1602(slots, ref, rp.refresh);
        ref = NULL;
      }
      cats_vpx__rate_clear(&best);
    }
    free(ref);
    cats_vpx__vp9_slots_free_v1602(slots);
    if (rc) {
      free(ivf.p);
      if (rc != -4)return rc;
      continue;
    }
    uint8_t *p = ivf.p;
    size_t n = ivf.n;
    if (webm) {
      p = NULL;
      n = 0;
      rc = cats_vpx__webm_from_ivf(ivf.p, ivf.n, frames, &cfg, c->fps_num, c->fps_den, vp9, &p, &n, &st.base);
      if (rc)return rc;
    }
    if (n != wire || n > total) {
      free(p);
      return -2;
    }
    st.base.bytes = n;
    st.trials = trials;
    st.passes = passes;
    *out = p;
    *bytes = n;
    if (stats) * stats = st;
    if (shown_existing) * shown_existing = shown;
    return 0;
  }
  return -4;
}
static inline int cats_vpx__rate_encode_refs_v1602(const uint8_t *src, size_t samples, size_t frames, const cats_vpx_rate_config *c, int vp9, int webm, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats, uint8_t *recon, uint8_t *trace, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, unsigned layout, int use_refs, const cats_vpx_vp9_ref_v1602 *refplan, cats_vpx_vp9_ref_v1602 *reftrace)
{
  return cats_vpx__rate_encode_refs_v1603(src, samples, frames, c, vp9, webm, chroma, out, bytes, stats, recon, trace, delta, delta_count, layout, use_refs, refplan, reftrace, 0, NULL);
}
static inline int cats_vpx__rate_encode_format_tiles_plan(const uint8_t *src, size_t samples, size_t frames, const cats_vpx_rate_config *c, int vp9, int webm, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats, uint8_t *recon, uint8_t *trace, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, unsigned layout)
{
  return cats_vpx__rate_encode_refs_v1602(src, samples, frames, c, vp9, webm, chroma, out, bytes, stats, recon, trace, delta, delta_count, layout, 0, NULL, NULL);
}
static inline int cats_vpx__rate_encode_format_plan(const uint8_t *src, size_t samples, size_t frames, const cats_vpx_rate_config *c, int vp9, int webm, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats, uint8_t *recon, uint8_t *trace, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count)
{
  return cats_vpx__rate_encode_format_tiles_plan(src, samples, frames, c, vp9, webm, chroma, out, bytes, stats, recon, trace, delta, delta_count, 0);
}
static inline int cats_vpx__rate_encode_format_q(const uint8_t *src, size_t samples, size_t frames, const cats_vpx_rate_config *c, int vp9, int webm, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats, uint8_t *recon, uint8_t *trace, const cats_vpx_vp9_deltas_v1503 *delta)
{
  return cats_vpx__rate_encode_format_plan(src, samples, frames, c, vp9, webm, chroma, out, bytes, stats, recon, trace, delta, delta ? 1 : 0);
}
static inline int cats_vpx__rate_encode_format(const uint8_t *src, size_t samples, size_t frames, const cats_vpx_rate_config *c, int vp9, int webm, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats, uint8_t *recon, uint8_t *trace)
{
  return cats_vpx__rate_encode_format_q(src, samples, frames, c, vp9, webm, chroma, out, bytes, stats, recon, trace, NULL);
}
/* Rate control uses the actual syntax, quantization and reconstructed
 * reference for each measured Q trial. Same deltas throughout the clip. */
static inline int cats_vpx_encode_vp9_rate_quant_v1503(const void *source, size_t samples, size_t frames, const cats_vpx_rate_config *c, unsigned depth, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, int webm, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats)
{
  if (!cats_vpx__vp9_valid_depth(depth) || (webm != 0 && webm != 1))return -1;
  return cats_vpx__rate_encode_format_q((const uint8_t*)source, samples, frames, c, (int)depth, webm, chroma, out, bytes, stats, NULL, NULL, delta);
}
/* Measured rate with zero, one, or one delta record per frame. Optional
 * reconstruction and Q trace are separately malloc-owned and published only
 * on success, like the bitstream. No partial results on exhausted budget. */
static inline int cats_vpx__encode_vp9_layout_rate_v1601(const void *source, size_t samples, size_t frames, const cats_vpx_rate_config *c, unsigned depth, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, int webm, unsigned layout, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats, void **reconstructed, uint8_t **q_trace)
{
  size_t fs = 0;
  if (!out || !bytes || !cats_vpx__vp9_valid_depth(depth) || (webm != 0 && webm != 1) || cats_vpx__rate_validate((const uint8_t *)source, samples, frames, c, (int)depth, chroma, &fs) || !cats_vpx__rate_deltas_valid(delta, delta_count, frames, 1) || !cats_vpx__vp9_layout_valid_v1601(c->width, c->height, layout))return -1;
  if (cats_vpx__rate_budget(c, frames) <= 32)return -4;
  uint8_t *rec = NULL,*trace = NULL,*p = NULL;
  size_t n = 0;
  cats_vpx_rate_stats st;
  if (reconstructed) {
    rec = (uint8_t*)malloc(fs * frames);
    if (!rec)return -2;
  }
  if (q_trace) {
    trace = (uint8_t*)malloc(frames);
    if (!trace) {
      free(rec);
      return -2;
    }
  }
  int rc = cats_vpx__rate_encode_format_tiles_plan((const uint8_t*)source, samples, frames, c, (int)depth, webm, chroma, &p, &n, &st, rec, trace, delta, delta_count, layout);
  if (rc) {
    free(rec);
    free(trace);
    free(p);
    return rc;
  }
  *out = p;
  *bytes = n;
  if (stats) * stats = st;
  if (reconstructed) * reconstructed = rec;
  if (q_trace) * q_trace = trace;
  return 0;
}
static inline int cats_vpx_encode_vp9_grid_rate_v1601(const void *source, size_t samples, size_t frames, const cats_vpx_rate_config *c, unsigned depth, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, int webm, unsigned log2cols, unsigned log2rows, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats, void **reconstructed, uint8_t **q_trace)
{
  if (!c || !cats_vpx__vp9_grid_valid_v1601(c->width, c->height, log2cols, log2rows))return -1;
  return cats_vpx__encode_vp9_layout_rate_v1601(source, samples, frames, c, depth, chroma, delta, delta_count, webm, log2cols | (log2rows << 3), out, bytes, stats, reconstructed, q_trace);
}
/* Rate-controlled reference-slot encoding. Actual Q and reference trace
 * are optional owned outputs. All public outputs remain atomic on failure.
 * Unlike fixed-Q RDO, each trial Q minimizes packet bytes first. */
static inline int cats_vpx__encode_vp9_refs_rate_v1603(const void *source, size_t samples, size_t frames, const cats_vpx_rate_config *c, unsigned depth, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, const cats_vpx_vp9_ref_v1602 *plan, size_t plan_count, int webm, unsigned log2cols, unsigned log2rows, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats, void **reconstructed, uint8_t **q_trace, cats_vpx_vp9_ref_v1602 **ref_trace, int show_existing, size_t *shown_existing)
{
  size_t fs = 0;
  if (!out || !bytes || !cats_vpx__vp9_valid_depth(depth) || (webm != 0 && webm != 1) || cats_vpx__rate_validate((const uint8_t *)source, samples, frames, c, (int)depth, chroma, &fs) || !cats_vpx__rate_deltas_valid(delta, delta_count, frames, 1) || !cats_vpx__vp9_grid_valid_v1601(c->width, c->height, log2cols, log2rows) || (plan ? plan_count != frames : plan_count != 0))return -1;
  for (size_t i = 0; plan && i < frames; i++)if (i % c->key_interval ? (plan[i].slot > 7 && plan[i].slot != 255) : (plan[i].slot != 255 || plan[i].refresh != 255))return -1;
  if (cats_vpx__rate_budget(c, frames) <= 32)return -4;
  uint8_t *rec = NULL,*qt = NULL,*p = NULL;
  cats_vpx_vp9_ref_v1602 *rt = NULL;
  size_t n = 0;
  cats_vpx_rate_stats st;
  int rc = -2;
  if (reconstructed) {
    rec = (uint8_t*)malloc(fs * frames);
    if (!rec)goto fail;
  }
  if (q_trace) {
    qt = (uint8_t*)malloc(frames);
    if (!qt)goto fail;
  }
  if (ref_trace) {
    rt = (cats_vpx_vp9_ref_v1602*)malloc(frames * sizeof(*rt));
    if (!rt)goto fail;
  }
  rc = cats_vpx__rate_encode_refs_v1603((const uint8_t*)source, samples, frames, c, (int)depth, webm, chroma, &p, &n, &st, rec, qt, delta, delta_count, log2cols | (log2rows << 3), 1, plan, rt, show_existing, shown_existing);
  if (rc)goto fail;
  *out = p;
  *bytes = n;
  if (stats) * stats = st;
  if (reconstructed) * reconstructed = rec;
  if (q_trace) * q_trace = qt;
  if (ref_trace) * ref_trace = rt;
  return 0;
fail: free(rec);
  free(qt);
  free(rt);
  free(p);
  return rc;
}
static inline int cats_vpx_encode_vp9_refs_rate_v1602(const void *source, size_t samples, size_t frames, const cats_vpx_rate_config *c, unsigned depth, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, const cats_vpx_vp9_ref_v1602 *plan, size_t plan_count, int webm, unsigned log2cols, unsigned log2rows, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats, void **reconstructed, uint8_t **q_trace, cats_vpx_vp9_ref_v1602 **ref_trace)
{
  return cats_vpx__encode_vp9_refs_rate_v1603(source, samples, frames, c, depth, chroma, delta, delta_count, plan, plan_count, webm, log2cols, log2rows, out, bytes, stats, reconstructed, q_trace, ref_trace, 0, NULL);
}
static inline int cats_vpx_encode_vp9_show_rate_v1603(const void *source, size_t samples, size_t frames, const cats_vpx_rate_config *c, unsigned depth, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, const cats_vpx_vp9_ref_v1602 *plan, size_t plan_count, int webm, unsigned log2cols, unsigned log2rows, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats, void **reconstructed, uint8_t **q_trace, cats_vpx_vp9_ref_v1602 **ref_trace, size_t *shown_existing)
{
  return cats_vpx__encode_vp9_refs_rate_v1603(source, samples, frames, c, depth, chroma, delta, delta_count, plan, plan_count, webm, log2cols, log2rows, out, bytes, stats, reconstructed, q_trace, ref_trace, 1, shown_existing);
}
static inline int cats_vpx_encode_vp9_tiles_rate_v1600(const void *source, size_t samples, size_t frames, const cats_vpx_rate_config *c, unsigned depth, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, int webm, unsigned log2cols, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats, void **reconstructed, uint8_t **q_trace)
{
  return cats_vpx_encode_vp9_grid_rate_v1601(source, samples, frames, c, depth, chroma, delta, delta_count, webm, log2cols, 0, out, bytes, stats, reconstructed, q_trace);
}
static inline int cats_vpx_encode_vp9_rate_plan_v1503(const void *source, size_t samples, size_t frames, const cats_vpx_rate_config *c, unsigned depth, unsigned chroma, const cats_vpx_vp9_deltas_v1503 *delta, size_t delta_count, int webm, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats, void **reconstructed, uint8_t **q_trace)
{
  return cats_vpx_encode_vp9_tiles_rate_v1600(source, samples, frames, c, depth, chroma, delta, delta_count, webm, 0, out, bytes, stats, reconstructed, q_trace);
}
static inline int cats_vpx__rate_encode(const uint8_t *src, size_t samples, size_t frames, const cats_vpx_rate_config *c, int vp9, int webm, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats, uint8_t *recon, uint8_t *trace)
{
  return cats_vpx__rate_encode_format(src, samples, frames, c, vp9, webm, CATS_VPX_420, out, bytes, stats, recon, trace);
}
static inline int cats_vpx_encode_vp9_format_rate_ivf(const void *src, size_t samples, size_t frames, const cats_vpx_rate_config *c, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats)
{
  if (!cats_vpx__vp9_valid_depth(depth))return -1;
  return cats_vpx__rate_encode_format((const uint8_t*)src, samples, frames, c, (int)depth, 0, chroma, out, bytes, stats, NULL, NULL);
}
static inline int cats_vpx_encode_vp9_format_rate_webm(const void *src, size_t samples, size_t frames, const cats_vpx_rate_config *c, unsigned depth, unsigned chroma, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats)
{
  if (!cats_vpx__vp9_valid_depth(depth))return -1;
  return cats_vpx__rate_encode_format((const uint8_t*)src, samples, frames, c, (int)depth, 1, chroma, out, bytes, stats, NULL, NULL);
}
static inline int cats_vpx_encode_vp8_rate_ivf(const uint8_t *src, size_t samples, size_t frames, const cats_vpx_rate_config *c, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats)
{
  return cats_vpx__rate_encode(src, samples, frames, c, 0, 0, out, bytes, stats, NULL, NULL);
}
static inline int cats_vpx_encode_vp8_rate_webm(const uint8_t *src, size_t samples, size_t frames, const cats_vpx_rate_config *c, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats)
{
  return cats_vpx__rate_encode(src, samples, frames, c, 0, 1, out, bytes, stats, NULL, NULL);
}
static inline int cats_vpx_encode_vp9_rate_ivf(const uint8_t *src, size_t samples, size_t frames, const cats_vpx_rate_config *c, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats)
{
  return cats_vpx__rate_encode(src, samples, frames, c, 1, 0, out, bytes, stats, NULL, NULL);
}
static inline int cats_vpx_encode_vp9_rate_webm(const uint8_t *src, size_t samples, size_t frames, const cats_vpx_rate_config *c, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats)
{
  return cats_vpx__rate_encode(src, samples, frames, c, 1, 1, out, bytes, stats, NULL, NULL);
}
/* Profile 2 APIs: native-endian uint16_t, values 0..1023/4095, sample count (not bytes).
 * Rate caps include container overhead, just as in the 8-bit API. */
static inline int cats_vpx_encode_vp9_highbd_rate_ivf(const uint16_t *src, size_t samples, size_t frames, const cats_vpx_rate_config *c, unsigned depth, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats)
{
  if (depth != 10 && depth != 12)return -1;
  return cats_vpx__rate_encode((const uint8_t*)src, samples, frames, c, (int)depth, 0, out, bytes, stats, NULL, NULL);
}
static inline int cats_vpx_encode_vp9_highbd_rate_webm(const uint16_t *src, size_t samples, size_t frames, const cats_vpx_rate_config *c, unsigned depth, uint8_t **out, size_t *bytes, cats_vpx_rate_stats *stats)
{
  if (depth != 10 && depth != 12)return -1;
  return cats_vpx__rate_encode((const uint8_t*)src, samples, frames, c, (int)depth, 1, out, bytes, stats, NULL, NULL);
}
/* v1646: genuine one-frame VP8 encoder, retaining the reconstructed LAST
 * picture rather than re-encoding independent chunks. IVF/WebM output.
 * Token bucket charges per-frame wire bytes excluding the global header.
 * Input/output/state must not alias. Output owned by caller (free). */
typedef struct cats_vpx_vp8_control_v1646 {
  unsigned q_min, q_max, q_step, bitrate;
  size_t bucket_bytes, max_payload_bytes, max_wire_bytes;
} cats_vpx_vp8_control_v1646;
typedef struct cats_vpx_vp8_config_v1646 {
  unsigned width, height, fps_num, fps_den, key_interval, range, webm;
  size_t initial_credit;
  cats_vpx_vp8_control_v1646 control;
} cats_vpx_vp8_config_v1646;
typedef struct cats_vpx_vp8_stream_v1646 {
  cats_vpx_vp8_config_v1646 cfg;
  uint8_t *ref;
  size_t samples, credit;
  uint64_t frames, bytes, payload, phase;
  unsigned pos, active;
} cats_vpx_vp8_stream_v1646;
typedef struct cats_vpx_vp8_packet_v1646 {
  size_t bytes, wire_bytes, payload_bytes, credit_after;
  uint64_t frame_index, total_bytes;
  unsigned q, key, attempts;
} cats_vpx_vp8_packet_v1646;
static inline int cats_vpx__vp8_control_v1646(const cats_vpx_vp8_control_v1646 *c)
{
  return c && c->q_min <= c->q_max && c->q_max <= 127u&&c->q_step&&c->q_step<=127u&&c->bitrate <= 1000000000u && ((c->bitrate == 0) == (c->bucket_bytes == 0));
}
static inline int cats_vpx_vp8_stream_init_v1646(cats_vpx_vp8_stream_v1646 *s, const cats_vpx_vp8_config_v1646 *c)
{
  cats_vpx_vp8_stream_v1646 t;
  memset(&t, 0, sizeof(t));
  if (!s || !c || !c->fps_num || !c->fps_den || c->fps_num > 1000000u || c->fps_den > 1000000u || !c->key_interval || !cats_vpx__valid_range(c->range, 0) || c->webm > 1u || (c->webm && (uint64_t)c->fps_num > 1000ull * c->fps_den) || !cats_vpx__vp8_control_v1646(&c->control) || c->initial_credit > c->control.bucket_bytes)return -1;
  t.samples = cats_vpx_frame_samples(c->width, c->height);
  if (!t.samples)return -1;
  t.cfg = *c;
  t.credit = c->initial_credit;
  t.active = 1;
  *s = t;
  return 0;
}
static inline void cats_vpx_vp8_stream_destroy_v1646(cats_vpx_vp8_stream_v1646 *s)
{
  if (s) {
    free(s->ref);
    memset(s, 0, sizeof(*s));
  }
}
static inline int cats_vpx_vp8_stream_set_control_v1646(cats_vpx_vp8_stream_v1646 *s, const cats_vpx_vp8_control_v1646 *c)
{
  if (!s || !s->active || !cats_vpx__vp8_control_v1646(c))return -1;
  if (!c->bitrate || !s->cfg.control.bitrate)s->phase = 0;
  if (s->credit > c->bucket_bytes)s->credit = c->bucket_bytes;
  s->cfg.control = *c;
  return 0;
}
static inline void cats_vpx__vp8_stream_webm_header_v1646(const cats_vpx_vp8_config_v1646 *c, cats_vpx__bool *b)
{
  cats_vpx__bool tmp = {NULL, 0, 0, 0, 0, 0, 0}, tr = {NULL, 0, 0, 0, 0, 0, 0}, vid = {NULL, 0, 0, 0, 0, 0, 0};
  cats_vpx__eb_uint(&tmp, 0x4286, 1);
  cats_vpx__eb_uint(&tmp, 0x42f7, 1);
  cats_vpx__eb_uint(&tmp, 0x42f2, 4);
  cats_vpx__eb_uint(&tmp, 0x42f3, 8);
  cats_vpx__eb_str(&tmp, 0x4282, "webm");
  cats_vpx__eb_uint(&tmp, 0x4287, 4);
  cats_vpx__eb_uint(&tmp, 0x4285, 2);
  cats_vpx__eb_master(b, 0x1a45dfa3, &tmp);
  cats_vpx__eb_be(b, 0x18538067, 4);
  cats_vpx__eb_be(b, (UINT64_C(1) << 57) -1, 8);
  cats_vpx__eb_uint(&tmp, 0x2ad7b1, 1000000);
  cats_vpx__eb_str(&tmp, 0x4d80, "cats_vpx");
  cats_vpx__eb_str(&tmp, 0x5741, "cats_vpx");
  cats_vpx__eb_master(b, 0x1549a966, &tmp);
  cats_vpx__eb_uint(&tr, 0xd7, 1);
  cats_vpx__eb_uint(&tr, 0x73c5, 1);
  cats_vpx__eb_uint(&tr, 0x83, 1);
  cats_vpx__eb_uint(&tr, 0x9c, 0);
  cats_vpx__eb_str(&tr, 0x86, "V_VP8");
  cats_vpx__eb_uint(&tr, 0x23e383, ((uint64_t)c->fps_den * 1000000000u+c->fps_num / 2u) / c->fps_num);
  cats_vpx__eb_uint(&vid, 0xb0, c->width);
  cats_vpx__eb_uint(&vid, 0xba, c->height);
  cats_vpx__eb_master(&tr, 0xe0, &vid);
  cats_vpx__eb_master(&tmp, 0xae, &tr);
  cats_vpx__eb_master(b, 0x1654ae6b, &tmp);
}
static inline int cats_vpx_vp8_stream_push_v1646(cats_vpx_vp8_stream_v1646 *s, const uint8_t *source, size_t samples, unsigned force_key, uint8_t **out, cats_vpx_vp8_packet_v1646 *meta)
{
  if (!s || !s->active || !source || !out || !meta || samples != s->samples || force_key > 1u || s->frames == UINT64_MAX)return -1;
  const cats_vpx_vp8_config_v1646 *c = &s->cfg;
  const cats_vpx_vp8_control_v1646 *ctl = &c->control;
  unsigned pos = force_key ? 0 : s->pos, q = ctl->q_min, attempts = 0;
  int key = !pos;
  uint64_t stamp = 0, phase = s->phase;
  size_t credit = s->credit;
  if (c->webm) {
    uint64_t scale = (uint64_t)c->fps_den * 1000u;
    if (s->frames > (UINT64_MAX - c->fps_num / 2u) / scale)return -1;
    stamp = (s->frames * scale + c->fps_num / 2u) / c->fps_num;
  }
  if (ctl->bitrate) {
    uint64_t clock = phase + (uint64_t)ctl->bitrate * c->fps_den, div = 8ull * c->fps_num, grant = clock / div;
    phase = clock % div;
    size_t room = ctl->bucket_bytes - credit;
    credit += grant < room ? (size_t)grant : room;
  }
  cats_vpx_rate_config r;
  memset(&r, 0, sizeof(r));
  r.width = c->width;
  r.height = c->height;
  r.fps_num = c->fps_num;
  r.fps_den = c->fps_den;
  r.key_interval = c->key_interval;
  r.motion_range = c->range;
  cats_vpx__rate_candidate a;
  uint64_t wire = 0;
  int rc;
  for (;;) {
    attempts++;
    rc = cats_vpx__rate_try(source, s->samples, s->ref, &r, q, pos, 0, 0, CATS_VPX_420, NULL, 0, 0, 1, &a);
    if (rc)return rc;
    if (c->webm) {
      uint64_t block = (uint64_t)a.n + 4, cluster = 2u+cats_vpx__be_width(stamp) +1u+cats_vpx__rate_vint(block) + block;
      wire = 4u+cats_vpx__rate_vint(cluster) + cluster;
    } else wire = (uint64_t)a.n + 12u;
    if (wire <= SIZE_MAX && (!ctl->max_payload_bytes || a.n <= ctl->max_payload_bytes)&&(!ctl->max_wire_bytes||wire<=ctl->max_wire_bytes) && (!ctl->bitrate || wire <= credit))break;
    cats_vpx__rate_clear(&a);
    if (q == ctl->q_max)return -4;
    unsigned step = ctl->q_max - q;
    q += step < ctl->q_step ? step : ctl->q_step;
  }
  cats_vpx__bool b = {NULL, 0, 0, 0, 0, 0, 0}, cl = {NULL, 0, 0, 0, 0, 0, 0};
  if (!s->frames) {
    if (c->webm)cats_vpx__vp8_stream_webm_header_v1646(c, &b);
    else {
      uint8_t h[32] = {0};
      memcpy(h, "DKIF", 4);
      cats_vpx__le(h + 6, 32, 2);
      memcpy(h + 8, "VP80", 4);
      cats_vpx__le(h + 12, c->width, 2);
      cats_vpx__le(h + 14, c->height, 2);
      cats_vpx__le(h + 16, c->fps_num, 4);
      cats_vpx__le(h + 20, c->fps_den, 4);
      cats_vpx__eb_data(&b, h, 32);
    }
  }
  size_t hn = b.n;
  if (c->webm) {
    cats_vpx__eb_uint(&cl, 0xe7, stamp);
    cats_vpx__byte(&cl, 0xa3);
    cats_vpx__eb_size(&cl, (uint64_t)a.n + 4);
    cats_vpx__byte(&cl, 0x81);
    cats_vpx__eb_be(&cl, 0, 2);
    cats_vpx__byte(&cl, key ? 128 : 0);
    cats_vpx__eb_data(&cl, a.packet, a.n);
    cats_vpx__eb_master(&b, 0x1f43b675, &cl);
  } else {
    uint8_t h[12];
    cats_vpx__le(h, a.n, 4);
    cats_vpx__le(h + 4, s->frames, 8);
    cats_vpx__eb_data(&b, h, 12);
    cats_vpx__eb_data(&b, a.packet, a.n);
  }
  if (b.bad || b.n - hn != wire || s->bytes > UINT64_MAX - b.n || s->payload > UINT64_MAX - a.n) {
    free(b.p);
    cats_vpx__rate_clear(&a);
    return -2;
  }
  cats_vpx_vp8_packet_v1646 m;
  memset(&m, 0, sizeof(m));
  m.bytes = b.n;
  m.wire_bytes = (size_t)wire;
  m.payload_bytes = a.n;
  m.frame_index = s->frames;
  m.q = q;
  m.key = (unsigned)key;
  m.attempts = attempts;
  if (ctl->bitrate)credit -= (size_t)wire;
  m.credit_after = credit;
  free(s->ref);
  s->ref = a.ref;
  a.ref = NULL;
  s->pos = pos + 1u;
  if (s->pos == c->key_interval)s->pos = 0;
  s->frames++;
  s->bytes += b.n;
  s->payload += a.n;
  s->credit = credit;
  s->phase = phase;
  m.total_bytes = s->bytes;
  cats_vpx__rate_clear(&a);
  *out = b.p;
  *meta = m;
  return 0;
}

/* v1700: shared VP8/VP9 streaming measured-size soft ABR. The native
 * picture encoder runs on committed references without mutating them.
 * Only the selected candidate is committed, after mux/allocation succeed. */
typedef struct cats_vpx_abr_control_v1700 {
  unsigned q_min, q_max, target_bps, balance_limit_bytes;
  size_t max_payload_bytes, max_wire_bytes;
} cats_vpx_abr_control_v1700;
typedef struct cats_vpx_abr_config_v1700 {
  unsigned codec, width, height, depth, chroma, fps_num, fps_den, key_interval, range, webm;
  unsigned lambda, log2cols, log2rows, level, sharpness_mask, step, min_key_interval, key_penalty;
  unsigned window_frames;
  size_t max_window_bytes;
  cats_vpx_abr_control_v1700 control;
} cats_vpx_abr_config_v1700;
/* v1786: same-state motion/interpolation portfolio for measured VPx ABR.
 * Mask bits: integer, quarter, bilinear eighth, regular eighth, smooth
 * eighth, sharp eighth, switchable eighth. VP8 accepts the first two. */
typedef struct cats_vpx_motion_report_v1786 {
  unsigned trials, feasible_mask, selected_range, baseline_valid;
  size_t baseline_bytes;
  uint64_t baseline_sse, sse;
} cats_vpx_motion_report_v1786;
typedef struct cats_vpx_abr_stream_v1700 {
  cats_vpx_abr_config_v1700 cfg;
  cats_vpx_vp9_stream_v1611 *vp9;
  uint8_t *ref8;
  size_t *ring, rolling, frame_samples, frame_bytes;
  uint64_t frames, bytes, payload, grants, phase;
  int64_t balance;
  unsigned pos, last_q, active;
  /* v1726 opt-in measured refinement; zero preserves legacy decisions. */
  unsigned refine_trials, refine_budget, refine_deltas;
  /* v1762: source history, three 16x16 sample grids; no heap allocation. */
  unsigned scene_threshold, scene_min_interval, scene_fallback, scene_history;
  uint16_t scene_previous[3 * 256];
  unsigned motion_mask, motion_radius, motion_policy, motion_lambda;
} cats_vpx_abr_stream_v1700;
typedef struct cats_vpx_abr_packet_v1700 {
  size_t bytes, wire_bytes, payload_bytes, window_bytes;
  uint64_t frame_index, total_bytes, total_payload, total_grants, grant_bytes, budget_bytes;
  int64_t balance_bytes;
  unsigned q, key, shown_existing, ref_slot, trials, over_budget;
  size_t refine_baseline_bytes, refine_cap;
  uint64_t refine_baseline_sse, refine_sse;
  unsigned refine_trials, refine_accepted, refine_baseline_q;
  cats_vpx_vp9_deltas_v1503 selected_delta;
  unsigned scene_score[3], scene_compared, scene_requested, scene_retried, scene_deferred;
  cats_vpx_motion_report_v1786 motion;
} cats_vpx_abr_packet_v1700;
static inline int cats_vpx__abr_control_v1700(unsigned codec, const cats_vpx_abr_control_v1700 *c)
{
  return c && c->target_bps && c->target_bps <= 1000000000u && c->q_min <= c->q_max && c->q_max <= (codec == 8 ? 127u : 255u);
}
static inline int64_t cats_vpx__abr_clip_v1700(int64_t balance, const cats_vpx_abr_control_v1700 *c)
{
  int64_t limit = c->balance_limit_bytes ? c->balance_limit_bytes : c->target_bps / 8u;
  if (!limit)limit = 1;
  return balance > limit ? limit : balance < -limit ? -limit : balance;
}
static inline int cats_vpx_abr_init_v1700(cats_vpx_abr_stream_v1700 *s, const cats_vpx_abr_config_v1700 *c)
{
  cats_vpx_abr_stream_v1700 t;
  memset(&t, 0, sizeof(t));
  if (!s || !c || (c->codec != 8 && c->codec != 9) || !c->fps_num || !c->fps_den || c->fps_num > 1000000u || c->fps_den > 1000000u || !c->key_interval || c->webm > 1u || (c->webm && (uint64_t)c->fps_num > 1000ull * c->fps_den) || !cats_vpx__abr_control_v1700(c->codec, &c->control) || !cats_vpx__valid_range(c->range, c->codec == 9) || ((c->window_frames != 0) != (c->max_window_bytes != 0)) || c->window_frames > 1000000u || c->min_key_interval > c->key_interval)return -1;
  if (c->codec == 8) {
    if (c->depth != 8 || c->chroma != CATS_VPX_420 || c->log2cols || c->log2rows || c->level || (c->min_key_interval && c->lambda > 65535u) || (!c->min_key_interval && c->key_penalty))return -1;
    t.frame_samples = cats_vpx_frame_samples(c->width, c->height);
  } else {
    cats_vpx_vp9_stream_config_v1611 v;
    memset(&v, 0, sizeof(v));
    v.picture.width = c->width;
    v.picture.height = c->height;
    v.picture.quant_index = c->control.q_min;
    v.fps_num = c->fps_num;
    v.fps_den = c->fps_den;
    v.key_interval = c->key_interval;
    v.range = c->range;
    v.depth = c->depth;
    v.chroma = c->chroma;
    v.lambda = c->lambda;
    v.log2cols = c->log2cols;
    v.log2rows = c->log2rows;
    v.level = c->level;
    v.sharpness_mask = c->sharpness_mask;
    v.step = c->step;
    v.rate.q_min = c->control.q_min;
    v.rate.q_max = c->control.q_max;
    int rc = cats_vpx_vp9_stream_create_v1611(&v, &t.vp9);
    if (rc)return rc;
    t.frame_samples = t.vp9->fs;
  }
  if (!t.frame_samples) {
    cats_vpx_vp9_stream_destroy_v1611(t.vp9);
    return -1;
  }
  t.frame_bytes = t.frame_samples * (c->depth == 8 ? 1u : 2u);
  if (c->window_frames) {
    t.ring = (size_t*)calloc(c->window_frames, sizeof(size_t));
    if (!t.ring) {
      cats_vpx_vp9_stream_destroy_v1611(t.vp9);
      return -2;
    }
  }
  t.cfg = *c;
  t.last_q = c->control.q_min;
  t.active = 1;
  *s = t;
  return 0;
}
static inline void cats_vpx_abr_destroy_v1700(cats_vpx_abr_stream_v1700 *s)
{
  if (s) {
    cats_vpx_vp9_stream_destroy_v1611(s->vp9);
    free(s->ref8);
    free(s->ring);
    memset(s, 0, sizeof(*s));
  }
}
static inline int cats_vpx_abr_set_control_v1700(cats_vpx_abr_stream_v1700 *s, const cats_vpx_abr_control_v1700 *c)
{
  if (!s || !s->active || !cats_vpx__abr_control_v1700(s->cfg.codec, c))return -1;
  s->balance = cats_vpx__abr_clip_v1700(s->balance, c);
  s->cfg.control = *c;
  return 0;
}
/* Configure measured local quantizer search. Explicit caller deltas are
 * respected unchanged. Automatic deltas are VP9-only and never modify a
 * lossless Q=0 candidate. (0,0,0) restores the legacy ABR selection. */
static inline int cats_vpx_abr_set_refinement_v1726(cats_vpx_abr_stream_v1700 *s, unsigned trials, unsigned use_budget, unsigned auto_deltas)
{
  if (!s || !s->active || trials > 32u || use_budget > 1u || auto_deltas > 1u || (!trials && (use_budget || auto_deltas)) || (auto_deltas && !s->vp9))return -1;
  s->refine_trials = trials;
  s->refine_budget = use_budget;
  s->refine_deltas = auto_deltas;
  return 0;
}
static inline int cats_vpx_abr_set_motion_v1786(cats_vpx_abr_stream_v1700 *s, unsigned mask, unsigned radius, unsigned policy, unsigned lambda)
{
  if (!s || !s->active || mask > (s->vp9 ? 127u : 3u) || policy > 2u || lambda > 1000000u || (!mask && (radius || policy || lambda)) || (mask && (!radius || radius > 16u || !policy || (policy == 1u && lambda))))return -1;
  s->motion_mask = mask;
  s->motion_radius = radius;
  s->motion_policy = policy;
  s->motion_lambda = lambda;
  return 0;
}
typedef struct cats_vpx__abr_candidate_v1700 {
  uint8_t *packet,*rec;
  size_t n;
  uint64_t wire;
  unsigned q, pos, refresh, shown, slot;
  cats_vpx_motion_report_v1786 motion;
} cats_vpx__abr_candidate_v1700;
static inline void cats_vpx__abr_clear_v1700(cats_vpx__abr_candidate_v1700 *a)
{
  free(a->packet);
  free(a->rec);
  memset(a, 0, sizeof(*a));
}
static inline uint64_t cats_vpx__abr_wire_v1700(const cats_vpx_abr_stream_v1700 *s, size_t n)
{
  cats_vpx_rate_config r;
  memset(&r, 0, sizeof(r));
  r.fps_num = s->cfg.fps_num;
  r.fps_den = s->cfg.fps_den;
  return cats_vpx__rate_wire(n, (size_t)s->frames, &r, (int)s->cfg.webm);
}
/* Native payload cap incorporates the rolling window. Wire caps are
 * monotone in payload length, so fold them into that cap BEFORE reference
 * selection, not after a lower-distortion but oversized candidate wins. */
static inline size_t cats_vpx__abr_cap_v1700(const cats_vpx_abr_stream_v1700 *s, size_t rolling)
{
  size_t cap = UINT32_MAX;
  const cats_vpx_abr_config_v1700 *c = &s->cfg;
  if (c->control.max_payload_bytes && c->control.max_payload_bytes < cap)cap = c->control.max_payload_bytes;
  if (c->window_frames && c->max_window_bytes - rolling < cap)cap = c->max_window_bytes - rolling;
  if (c->control.max_wire_bytes) {
    size_t lo = 0, hi = cap;
    while (lo < hi) {
      size_t mid = lo + (hi - lo) / 2 + (hi - lo) % 2;
      if (cats_vpx__abr_wire_v1700(s, mid) <= c->control.max_wire_bytes)lo = mid;
      else hi = mid - 1;
    }
    cap = lo;
  }
  return cap;
}
static inline int cats_vpx__abr_try_range_v1786(const cats_vpx_abr_stream_v1700 *s, const void *source, unsigned pos, unsigned q, const cats_vpx_vp9_deltas_v1503 *delta, size_t cap, unsigned range, cats_vpx__abr_candidate_v1700 *a)
{
  const cats_vpx_abr_config_v1700 *c = &s->cfg;
  memset(a, 0, sizeof(*a));
  a->q = q;
  a->pos = pos;
  a->slot = 8;
  if (c->codec == 8) {
    cats_vpx_rate_config r;
    memset(&r, 0, sizeof(r));
    r.width = c->width;
    r.height = c->height;
    r.fps_num = c->fps_num;
    r.fps_den = c->fps_den;
    r.key_interval = c->key_interval;
    r.motion_range = range;
    cats_vpx__rate_candidate v;
    int rc = cats_vpx__rate_try((const uint8_t*)source, s->frame_samples, s->ref8, &r, q, pos, 0, 0, CATS_VPX_420, NULL, 0, 0, 1, &v);
    if (rc)return rc;
    /* v1701: opt-in real intra/inter competition at each measured Q.
     * Both candidates are encoded from the same committed state. A hard-valid
     * key may rescue an oversized inter; otherwise use visible SSE + byte cost.
     * Ties keep inter. Only the finally selected ABR candidate refreshes LAST. */
    if (pos && c->min_key_interval && pos >= c->min_key_interval) {
      cats_vpx__rate_candidate intra;
      rc = cats_vpx__rate_try((const uint8_t*)source, s->frame_samples, NULL, &r, q, 0, 0, 0, CATS_VPX_420, NULL, 0, 0, 1, &intra);
      if (rc) {
        cats_vpx__rate_clear(&v);
        return rc;
      }
      if (intra.n <= cap && (v.n > cap ||
                             cats_vpx__vp8_visible_sse_v1701((const uint8_t *)source, intra.ref, c->width, c->height) + (uint64_t)c->lambda * intra.n + c->key_penalty <
                             cats_vpx__vp8_visible_sse_v1701((const uint8_t *)source, v.ref, c->width, c->height) + (uint64_t)c->lambda * v.n)) {
        cats_vpx__rate_clear(&v);
        v = intra;
        memset(&intra, 0, sizeof(intra));
        a->pos = 0;
      }
      cats_vpx__rate_clear(&intra);
    }
    a->packet = v.packet;
    a->rec = v.ref;
    a->n = v.n;
    a->slot = a->pos ? 0u : 8u;
  } else {
    const cats_vpx_vp9_stream_v1611 *v = s->vp9;
    cats_vpx_vp9_quant_v1503 quant = {q, {0, 0, 0}};
    if (delta)quant.delta = *delta;
    cats_vpx__vp9_picture_v1604 best;
    memset(&best, 0, sizeof(best));
    unsigned refresh = pos ? 1u << cats_vpx__vp9_write_slot_v1605(pos) : 255u, slot = 8;
    size_t trials = 0;
    int rc = cats_vpx__vp9_peak_pick_v1610(&best, (const uint8_t*)source, v->slots, v->fs, v->fb, &v->cfg.picture, &quant, range, c->depth, c->chroma, v->layout, refresh, c->lambda, cap, !pos, &trials, &slot, v->lf);
    if (pos && c->min_key_interval && pos >= c->min_key_interval && (rc == -4 || (!rc && !best.shown))) {
      cats_vpx__vp9_picture_v1604 intra;
      memset(&intra, 0, sizeof(intra));
      unsigned kslot = 8;
      int kr = cats_vpx__vp9_peak_pick_v1610(&intra, (const uint8_t*)source, v->slots, v->fs, v->fb, &v->cfg.picture, &quant, range, c->depth, c->chroma, v->layout, 255, c->lambda, cap, 1, &trials, &kslot, v->lf);
      if (kr && kr != -4) {
        cats_vpx__vp9_picture_free_v1604(&intra);
        cats_vpx__vp9_picture_free_v1604(&best);
        return kr;
      }
      if (!kr) {
        uint64_t ki = cats_vpx__vp9_dist_v1602(source, intra.rec, v->fs, c->depth) + (uint64_t)c->lambda * intra.n + c->key_penalty;
        uint64_t ip = rc ? UINT64_MAX : cats_vpx__vp9_dist_v1602(source, best.rec, v->fs, c->depth) + (uint64_t)c->lambda * best.n;
        if (rc || ki < ip) {
          cats_vpx__vp9_picture_free_v1604(&best);
          best = intra;
          memset(&intra, 0, sizeof(intra));
          pos = 0;
          refresh = 255;
          slot = 8;
          rc = 0;
        }
      }
      cats_vpx__vp9_picture_free_v1604(&intra);
    }
    if (rc) {
      cats_vpx__vp9_picture_free_v1604(&best);
      return rc;
    }
    a->packet = best.p;
    a->rec = best.rec;
    a->n = best.n;
    a->shown = (unsigned)best.shown;
    a->pos = pos;
    a->refresh = refresh;
    a->slot = slot;
  }
  if (!a->packet || !a->rec || !a->n || a->n > UINT32_MAX) {
    cats_vpx__abr_clear_v1700(a);
    return -2;
  }
  a->wire = cats_vpx__abr_wire_v1700(s, a->n);
  if (a->n > cap || a->wire > SIZE_MAX) {
    cats_vpx__abr_clear_v1700(a);
    return -4;
  }
  return 0;
}
static inline int cats_vpx__abr_try_v1700(const cats_vpx_abr_stream_v1700 *s, const void *source, unsigned pos, unsigned q, const cats_vpx_vp9_deltas_v1503 *delta, size_t cap, cats_vpx__abr_candidate_v1700 *a)
{
  return cats_vpx__abr_try_range_v1786(s, source, pos, q, delta, cap, s->cfg.range, a);
}
static inline int cats_vpx__abr_mux_v1700(const cats_vpx_abr_stream_v1700 *s, const cats_vpx__abr_candidate_v1700 *a, uint8_t **out, size_t *bytes)
{
  const cats_vpx_abr_config_v1700 *c = &s->cfg;
  cats_vpx__bool b = {NULL, 0, 0, 0, 0, 0, 0}, cl = {NULL, 0, 0, 0, 0, 0, 0};
  if (!s->frames) {
    if (c->webm) {
      if (c->codec == 9) {
        uint8_t *p = NULL;
        size_t n = 0;
        int rc = cats_vpx_vp9_stream_webm_header_v1612(s->vp9, &p, &n);
        if (rc)return rc;
        cats_vpx__eb_data(&b, p, n);
        free(p);
      } else {
        cats_vpx_vp8_config_v1646 v;
        memset(&v, 0, sizeof(v));
        v.width = c->width;
        v.height = c->height;
        v.fps_num = c->fps_num;
        v.fps_den = c->fps_den;
        cats_vpx__vp8_stream_webm_header_v1646(&v, &b);
      }
    } else {
      uint8_t h[32] = {0};
      memcpy(h, "DKIF", 4);
      cats_vpx__le(h + 6, 32, 2);
      memcpy(h + 8, c->codec == 9 ? "VP90" : "VP80", 4);
      cats_vpx__le(h + 12, c->width, 2);
      cats_vpx__le(h + 14, c->height, 2);
      cats_vpx__le(h + 16, c->fps_num, 4);
      cats_vpx__le(h + 20, c->fps_den, 4);
      cats_vpx__eb_data(&b, h, 32);
    }
  }
  size_t hn = b.n;
  if (c->webm) {
    uint64_t ts = (s->frames * 1000u * c->fps_den + c->fps_num / 2) / c->fps_num;
    cats_vpx__eb_uint(&cl, 0xe7, ts);
    cats_vpx__byte(&cl, 0xa3);
    cats_vpx__eb_size(&cl, (uint64_t)a->n + 4);
    cats_vpx__byte(&cl, 0x81);
    cats_vpx__eb_be(&cl, 0, 2);
    cats_vpx__byte(&cl, a->pos ? 0 : 128);
    cats_vpx__eb_data(&cl, a->packet, a->n);
    cats_vpx__eb_master(&b, 0x1f43b675, &cl);
  } else {
    uint8_t h[12];
    cats_vpx__le(h, a->n, 4);
    cats_vpx__le(h + 4, s->frames, 8);
    cats_vpx__eb_data(&b, h, 12);
    cats_vpx__eb_data(&b, a->packet, a->n);
  }
  if (b.bad || b.n - hn != a->wire) {
    free(b.p);
    return -2;
  }
  *out = b.p;
  *bytes = b.n;
  return 0;
}
/* Exact visible sample SSE (not depth-normalized or rounded). */
static inline uint64_t cats_vpx__abr_sse_v1726(const cats_vpx_abr_stream_v1700 *s, const void *src, const cats_vpx__abr_candidate_v1700 *a)
{
  if (!s->vp9)return cats_vpx__vp8_visible_sse_v1701((const uint8_t *)src, a->rec, s->cfg.width, s->cfg.height);
  uint64_t sum = 0;
  for (size_t i = 0; i < s->frame_samples; i++) {
    int d = (int)cats_vpx__vp9_get(src, i, s->cfg.depth) - (int)cats_vpx__vp9_get(a->rec, i, s->cfg.depth);
    sum += (uint64_t)(d * d);
  }
  return sum;
}
/* Choose from real encodes at the same Q and committed reference state.
 * Mode 1 is Pareto conservative relative to the configured range; mode 2
 * uses depth-scaled byte cost within the soft budget, with size priority
 * outside it. Hard caps apply to every candidate. If the original range
 * fails the hard cap, the portfolio can rescue the picture. */
static inline int cats_vpx__abr_motion_try_v1786(const cats_vpx_abr_stream_v1700 *s, const void *src, unsigned pos, unsigned q, const cats_vpx_vp9_deltas_v1503 *delta, size_t cap, uint64_t budget, cats_vpx__abr_candidate_v1700 *best)
{
  int rc = cats_vpx__abr_try_v1700(s, src, pos, q, delta, cap, best);
  if (!s->motion_mask || !pos || (rc && rc != -4))return rc;
  if (!rc && best->shown)return 0; /* Exact redisplay cannot be improved. */
  cats_vpx_motion_report_v1786 m;
  memset(&m, 0, sizeof(m));
  m.selected_range = s->cfg.range;
  m.baseline_valid = !rc;
  if (!rc) {
    m.baseline_bytes = best->n;
    m.baseline_sse = m.sse = cats_vpx__abr_sse_v1726(s, src, best);
  }
  unsigned rad = s->motion_radius;
  unsigned ranges[7] = {s->vp9 ? (rad & ~1u) : rad, 32u | rad, 64u | rad, 128u | rad, 256u | rad, 512u | rad, 1024u | rad};
  uint64_t weight = (uint64_t)s->motion_lambda << (2u * (s->cfg.depth - 8u));
  for (unsigned k = 0; k < 7; k++) {
    unsigned r = ranges[k];
    if (!(s->motion_mask & (1u << k)) || r == s->cfg.range)continue;
    cats_vpx__abr_candidate_v1700 a;
    int ar = cats_vpx__abr_try_range_v1786(s, src, pos, q, delta, cap, r, &a);
    m.trials++;
    if (ar == -4)continue;
    if (ar) {
      cats_vpx__abr_clear_v1700(best);
      return ar;
    }
    m.feasible_mask |= 1u << k;
    uint64_t e = cats_vpx__abr_sse_v1726(s, src, &a);
    int take = !best->packet;
    if (best->packet) {
      if (s->motion_policy == 1u && m.baseline_valid) {
        take = a.n <= m.baseline_bytes && e <= m.baseline_sse && (e < m.sse || (e == m.sse && a.n < best->n));
      } else {
        int fit = a.n <= budget, bfit = best->n <= budget;
        if (fit != bfit)take = fit;
        else if (!fit || s->motion_policy == 1u)take = a.n < best->n || (a.n == best->n && e < m.sse);
        else {
          uint64_t j = e + weight * a.n, bj = m.sse + weight * best->n;
          take = j < bj || (j == bj && a.n < best->n);
        }
      }
    }
    if (take) {
      cats_vpx__abr_clear_v1700(best);
      *best = a;
      memset(&a, 0, sizeof(a));
      m.sse = e;
      m.selected_range = r;
    }
    cats_vpx__abr_clear_v1700(&a);
  }
  if (!best->packet)return -4;
  best->motion = m;
  return 0;
}
static inline int cats_vpx__delta_equal_v1726(cats_vpx_vp9_deltas_v1503 a, cats_vpx_vp9_deltas_v1503 b)
{
  return a.y_dc == b.y_dc && a.uv_dc == b.uv_dc && a.uv_ac == b.uv_ac;
}
static inline int cats_vpx__delta_clip_v1726(int a)
{
  return a < -15 ? -15 : a > 15 ? 15 : a;
}
/* Candidate trials see identical committed references, caps and key request.
 * Only the winning picture is committed by the original push routine.
 * Strict SSE improvement, or equal SSE and fewer payload bytes, is required.
 * Search is local and bounded, not a global quantizer optimum. */
static inline int cats_vpx__abr_refine_v1726(const cats_vpx_abr_stream_v1700 *s, const void *src, unsigned pos, const cats_vpx_vp9_deltas_v1503 *delta, size_t hard, uint64_t budget, cats_vpx__abr_candidate_v1700 *best, cats_vpx_abr_packet_v1700 *m)
{
  static const int qstep[12] = {-1, 1, -4, 4, -12, 12, -24, 24, -2, 2, -8, 8};
  static const int offsets[20][3] = {{0, -8, -8}, {0, 8, 8}, {-8, 0, 0}, {8, 0, 0}, {0, 0, -8}, {0, 0, 8}, {0, -8, 0}, {0, 8, 0}, {-8, 8, 8}, {8, -8, -8}, {-4, -4, -4}, {4, 4, 4}, {0, -15, -15}, {0, 15, 15}, {-15, 0, 0}, {15, 0, 0}, {0, -4, -4}, {0, 4, 4}, {-4, 0, 0}, {4, 0, 0}};
  cats_vpx_vp9_deltas_v1503 initial = {0, 0, 0};
  if (delta)initial = *delta;
  m->selected_delta = initial;
  if (!s->refine_trials)return 0;
  m->refine_baseline_bytes = best->n;
  m->refine_baseline_q = best->q;
  m->refine_baseline_sse = m->refine_sse = cats_vpx__abr_sse_v1726(s, src, best);
  size_t cap = best->n;
  if (s->refine_budget && budget >= best->n)cap = budget < hard ? (size_t)budget : hard;
  m->refine_cap = cap;
  /* Exact displayed references and true VP9 lossless are not re-quantized. */
  if (best->shown || (s->vp9 && cats_vpx__vp9_lossless(best->q, &initial)))return 0;
  unsigned seen_q[33];
  cats_vpx_vp9_deltas_v1503 seen_d[33];
  unsigned seen = 1;
  seen_q[0] = best->q;
  seen_d[0] = initial;
  unsigned auto_d = (unsigned)(s->vp9 && s->refine_deltas && !delta && best->q != 0);
  unsigned limit = auto_d ? 32u : 12u;
  for (unsigned i = 0; i < limit && m->refine_trials < s->refine_trials; i++) {
    int q = (int)m->refine_baseline_q;
    cats_vpx_vp9_deltas_v1503 d = initial;
    if (auto_d && i < 24u) {
      /* Interleave Q moves and color/DC alternatives so small budgets exercise both. */
      if (i % 3u == 2u)q += qstep[i / 3u];
      else {
        unsigned j = i - i / 3u;
        d.y_dc = offsets[j][0];
        d.uv_dc = offsets[j][1];
        d.uv_ac = offsets[j][2];
      }
    } else if (auto_d) {
      /* Fine Q moves around the best delta, then small delta refinements. */
      q = (int)best->q;
      d = m->selected_delta;
      if (i < 28u)q += qstep[i - 24u];
      else {
        unsigned j = i - 28u;
        d.y_dc = cats_vpx__delta_clip_v1726(d.y_dc + offsets[j][0] / 2);
        d.uv_dc = cats_vpx__delta_clip_v1726(d.uv_dc + offsets[j][1] / 2);
        d.uv_ac = cats_vpx__delta_clip_v1726(d.uv_ac + offsets[j][2] / 2);
      }
    } else q += qstep[i];
    if (q < (int)s->cfg.control.q_min || q > (int)s->cfg.control.q_max)continue;
    if (auto_d && q == 0 && (d.y_dc || d.uv_dc || d.uv_ac))continue;
    unsigned j = 0;
    while (j < seen && (seen_q[j] != (unsigned)q || !cats_vpx__delta_equal_v1726(seen_d[j], d)))j++;
    if (j < seen)continue;
    seen_q[seen] = (unsigned)q;
    seen_d[seen++] = d;
    cats_vpx__abr_candidate_v1700 a;
    int rc = cats_vpx__abr_motion_try_v1786(s, src, pos, (unsigned)q, s->vp9 ? &d : NULL, cap, cap, &a);
    m->refine_trials++;
    if (rc == -4)continue;
    if (rc)return rc;
    uint64_t error = cats_vpx__abr_sse_v1726(s, src, &a);
    if (error < m->refine_sse || (error == m->refine_sse && a.n < best->n)) {
      cats_vpx__abr_clear_v1700(best);
      *best = a;
      memset(&a, 0, sizeof(a));
      m->refine_sse = error;
      m->refine_accepted++;
      m->selected_delta = d;
    }
    cats_vpx__abr_clear_v1700(&a);
  }
  return 0;
}
/* One complete container packet per picture; first includes init. Optional
 * reconstruction is a separate malloc-owned tight native-endian frame.
 * Soft budget charges codec payload only; caps are hard. On any failure
 * outputs, reference slots, rolling history and clock remain unchanged. */
static inline int cats_vpx__abr_push_core_v1762(cats_vpx_abr_stream_v1700 *s, const void *source, size_t samples, unsigned force_key, const cats_vpx_vp9_deltas_v1503 *delta, uint8_t **out, cats_vpx_abr_packet_v1700 *meta, void **reconstructed)
{
  if (!s || !s->active || !source || !out || !meta || samples != s->frame_samples || force_key > 1 || s->frames >= UINT32_MAX || (!s->vp9 && delta) || !cats_vpx__vp9_delta_valid(delta) || !cats_vpx__vp9_valid_samples(source, samples, s->cfg.depth))return -1;
  const cats_vpx_abr_config_v1700 *c = &s->cfg;
  const cats_vpx_abr_control_v1700 *ctl = &c->control;
  size_t rolling = s->rolling, index = 0;
  if (c->window_frames) {
    index = (size_t)(s->frames % c->window_frames);
    if (s->frames >= c->window_frames)rolling -= s->ring[index];
  }
  size_t cap = cats_vpx__abr_cap_v1700(s, rolling);
  if (!cap)return -4;
  uint64_t clock = s->phase + (uint64_t)ctl->target_bps * c->fps_den, div = 8ull * c->fps_num, grant = clock / div;
  int64_t soft = (int64_t)grant + s->balance;
  uint64_t budget = soft > 0 ? (uint64_t)soft : 0;
  if (s->grants > UINT64_MAX - grant)return -2;
  cats_vpx__abr_candidate_v1700 best;
  memset(&best, 0, sizeof(best));
  unsigned lo = ctl->q_min, hi = ctl->q_max, q = s->last_q, attempts = 0, pos = force_key ? 0 : s->pos;
  if (q < lo)q = lo;
  if (q > hi)q = hi;
  for (;;) {
    cats_vpx__abr_candidate_v1700 a;
    int rc = cats_vpx__abr_motion_try_v1786(s, source, pos, q, delta, cap, budget, &a);
    attempts++;
    if (rc && rc != -4) {
      cats_vpx__abr_clear_v1700(&best);
      return rc;
    }
    int fit = !rc && a.n <= budget, oldfit = best.packet && best.n <= budget;
    if (!rc && (!best.packet || (fit && (!oldfit || q < best.q)) || (!fit && !oldfit && (a.n < best.n || (a.n == best.n && q < best.q))))) {
      cats_vpx__abr_clear_v1700(&best);
      best = a;
      memset(&a, 0, sizeof(a));
    }
    cats_vpx__abr_clear_v1700(&a);
    if (fit) {
      if (q == lo)break;
      hi = q - 1;
    } else {
      if (q == hi)break;
      lo = q + 1;
    }
    if (lo > hi)break;
    q = lo + (hi - lo) / 2;
  }
  if (!best.packet)return -4;
  cats_vpx_abr_packet_v1700 m;
  memset(&m, 0, sizeof(m));
  int refine_rc = cats_vpx__abr_refine_v1726(s, source, pos, delta, cap, budget, &best, &m);
  if (refine_rc) {
    cats_vpx__abr_clear_v1700(&best);
    return refine_rc;
  }
  uint8_t *p = NULL,*rec = NULL;
  size_t n = 0;
  int rc = cats_vpx__abr_mux_v1700(s, &best, &p, &n);
  if (rc || s->bytes > UINT64_MAX - n || s->payload > UINT64_MAX - best.n) {
    free(p);
    cats_vpx__abr_clear_v1700(&best);
    return rc ? rc : -2;
  }
  if (reconstructed) {
    rec = (uint8_t*)malloc(s->frame_bytes);
    if (!rec) {
      free(p);
      cats_vpx__abr_clear_v1700(&best);
      return -2;
    }
    if (c->codec == 8)cats_vpx__vp8_copy_visible_v1701(rec, best.rec, c->width, c->height);
    else memcpy(rec, best.rec, s->frame_bytes);
  }
  m.motion = best.motion;
  m.bytes = n;
  m.wire_bytes = (size_t)best.wire;
  m.payload_bytes = best.n;
  m.frame_index = s->frames;
  m.q = best.q;
  m.key = !best.pos;
  m.shown_existing = best.shown;
  m.ref_slot = best.slot;
  m.trials = attempts;
  m.grant_bytes = grant;
  m.budget_bytes = budget;
  m.over_budget = best.n > budget;
  s->balance = cats_vpx__abr_clip_v1700(soft - (int64_t)best.n, ctl);
  s->grants += grant;
  s->phase = clock % div;
  s->bytes += n;
  s->payload += best.n;
  s->frames++;
  s->last_q = best.q;
  s->pos = best.pos + 1;
  if (s->pos == c->key_interval)s->pos = 0;
  if (c->window_frames) {
    s->rolling = rolling + best.n;
    s->ring[index] = best.n;
    m.window_bytes = s->rolling;
  }
  if (s->vp9) {
    if (!best.shown) {
      cats_vpx__vp9_slots_commit_v1602(s->vp9->slots, best.rec, best.refresh);
      best.rec = NULL;
    }
  } else {
    free(s->ref8);
    s->ref8 = best.rec;
    best.rec = NULL;
  }
  m.total_bytes = s->bytes;
  m.total_payload = s->payload;
  m.total_grants = s->grants;
  m.balance_bytes = s->balance;
  cats_vpx__abr_clear_v1700(&best);
  *out = p;
  *meta = m;
  if (reconstructed) * reconstructed = rec;
  return 0;
}

/* v1762: opt-in source-domain scene cuts for both codecs. Threshold is
 * mean absolute sample change in per mille of full code range, using the
 * largest of the three plane scores. No extra full-frame storage. Setting
 * threshold=0, min_interval=0, fallback=0 restores legacy operation.
 * Fallback permits a normal ABR retry only on hard-cap rejection (-4).
 * Explicit key requests and fixed maximum GOP remain non-deferrable. */
static inline int cats_vpx_abr_set_scene_v1762(cats_vpx_abr_stream_v1700 *s, unsigned threshold, unsigned min_interval, unsigned fallback)
{
  if (!s || !s->active || threshold > 1000u || fallback > 1u || (!threshold && (min_interval || fallback)) || (threshold && (!min_interval || min_interval > s->cfg.key_interval)))return -1;
  if (!threshold || !s->scene_threshold)s->scene_history = 0;
  s->scene_threshold = threshold;
  s->scene_min_interval = min_interval;
  s->scene_fallback = fallback;
  return 0;
}
static inline void cats_vpx__scene_grid_v1762(const cats_vpx_abr_stream_v1700 *s, const void *src, uint16_t grid[768], unsigned scores[3])
{
  unsigned w = s->cfg.width, h = s->cfg.height, d = s->cfg.depth, range = (1u << d) -1u;
  unsigned sx = cats_vpx__sx(s->cfg.chroma), sy = cats_vpx__sy(s->cfg.chroma);
  size_t offset = 0;
  for (unsigned k = 0; k < 3; k++) {
    unsigned pw = k ? (w + sx) >> sx : w, ph = k ? (h + sy) >> sy : h, nx = pw < 16u ? pw : 16u, ny = ph < 16u ? ph : 16u;
    uint64_t diff = 0;
    unsigned n = nx * ny;
    for (unsigned y = 0; y < ny; y++)for (unsigned x = 0; x < nx; x++) {
        unsigned xx = (2u * x + 1u) * pw / (2u * nx), yy = (2u * y + 1u) * ph / (2u * ny), idx = k * 256u+y * nx + x;
        unsigned v = cats_vpx__vp9_get(src, offset + (size_t)yy * pw + xx, d), old = s->scene_previous[idx];
        grid[idx] = (uint16_t)v;
        diff += v > old ? v - old : old - v;
      }
    scores[k] = s->scene_history ? (unsigned)((diff * 1000u+(uint64_t)n * range / 2u) / ((uint64_t)n * range)) : 0;
    offset += (size_t)pw * ph;
  }
}
static inline int cats_vpx_abr_push_v1700(cats_vpx_abr_stream_v1700 *s, const void *source, size_t samples, unsigned force_key, const cats_vpx_vp9_deltas_v1503 *delta, uint8_t **out, cats_vpx_abr_packet_v1700 *meta, void **reconstructed)
{
  if (!s || !s->active || !s->scene_threshold)return cats_vpx__abr_push_core_v1762(s, source, samples, force_key, delta, out, meta, reconstructed);
  if (!source || !out || !meta || samples != s->frame_samples || force_key > 1u || !cats_vpx__vp9_valid_samples(source, samples, s->cfg.depth))return -1;
  uint16_t grid[768] = {0};
  unsigned scores[3], compared = s->scene_history, requested = 0, retried = 0, deferred = 0;
  cats_vpx__scene_grid_v1762(s, source, grid, scores);
  if (compared && !force_key && s->pos && s->pos >= s->scene_min_interval && (scores[0] >= s->scene_threshold || scores[1] >= s->scene_threshold || scores[2] >= s->scene_threshold))requested = 1;
  int rc = cats_vpx__abr_push_core_v1762(s, source, samples, force_key || requested, delta, out, meta, reconstructed);
  if (rc == -4 && requested && s->scene_fallback) {
    rc = cats_vpx__abr_push_core_v1762(s, source, samples, 0, delta, out, meta, reconstructed);
    if (!rc) {
      retried = 1;
      deferred = !meta->key;
    }
  }
  if (rc)return rc;
  memcpy(s->scene_previous, grid, sizeof(grid));
  s->scene_history = 1;
  memcpy(meta->scene_score, scores, sizeof(scores));
  meta->scene_compared = compared;
  meta->scene_requested = requested;
  meta->scene_retried = retried;
  meta->scene_deferred = deferred;
  return 0;
}

/* v1734: native lossy RGB/RGBA WebP still and full-canvas animation.
 * RFC 9649 VP8X/ALPH/ANIM/ANMF; existing VP8 key-frame encoder supplies
 * actual compressed color. ALPH is exact, raw or restricted VP8L literals.
 * RGB is converted to limited-range BT.601 YUV420 with box chroma sampling.
 * A bounded exhaustive/evenly spaced Q search selects minimum visible YUV
 * SSE among measured candidates fitting the complete frame/file budget.
 * No other header, SDK or process. Outputs are malloc-owned; failure leaves
 * output pointers, sizes and optional statistics unchanged.
 */
typedef struct {
  unsigned width, height, channels; /* packed RGB=3, RGBA=4 */
  unsigned q_min, q_max, q_trials; /* 0..127; 1..128 candidates */
  size_t max_frame_bytes, max_file_bytes; /* 0 unlimited; see API notes */
  unsigned alpha_mode; /* 0 adaptive lossless, 1 raw */
} cats_vpx_webp_config_v1734;
typedef struct {
  size_t bytes, frames, alpha_frames, alpha_payload_bytes, vp8_payload_bytes, trials, compressed_alpha_frames;
  unsigned min_q, max_q;
  uint64_t yuv_sse;
} cats_vpx_webp_stats_v1734;
static inline int cats_vpx__webp_valid_v1734(const cats_vpx_webp_config_v1734 *c)
{
  return c && cats_vpx_frame_samples(c->width, c->height) && (c->channels == 3 || c->channels == 4) && c->q_min <= c->q_max && c->q_max <= 127&&c->q_trials>=1&&c->q_trials <= 128 && c->alpha_mode <= 1;
}
static inline int cats_vpx__webp_input_v1734(const cats_vpx_webp_config_v1734 *c, size_t row_stride, size_t *span)
{
  if (!cats_vpx__webp_valid_v1734(c))return -1;
  size_t row = (size_t)c->width * c->channels;
  if (row_stride < row || row_stride > (size_t)PTRDIFF_MAX || (c->height > 1 && row_stride > (SIZE_MAX - row) / (c->height - 1u)))return -1;
  *span = (size_t)(c->height - 1u) * row_stride + row;
  return 0;
}
/* Rounded signed division, ties toward positive infinity. Inputs bounded
 * by four 8-bit RGB pixels. */
static inline int cats_vpx__webp_round_v1734(int x, int d)
{
  x += d / 2;
  return x >= 0 ? x / d : -((-x + d - 1) / d);
}
static inline void cats_vpx__webp_rgb_yuv_v1734(const uint8_t *src, size_t stride, const cats_vpx_webp_config_v1734 *c, uint8_t *yuv)
{
  unsigned w = c->width, h = c->height, ch = c->channels, cw = (w + 1u) / 2u, hh = (h + 1u) / 2u;
  size_t pixels = (size_t)w * h, cs = (size_t)cw * hh;
  for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++) {
      const uint8_t *p = src + (size_t)y * stride + (size_t)x * ch;
      yuv[(size_t)y * w + x] = (uint8_t)cats_vpx__clip(16 + cats_vpx__webp_round_v1734(66 * p[0] + 129 * p[1] + 25 * p[2], 256));
    }
  for (unsigned y = 0; y < hh; y++)for (unsigned x = 0; x < cw; x++) {
      int u = 0, v = 0, n = 0;
      for (unsigned dy = 0; dy < 2 && 2 * y + dy < h; dy++)for (unsigned dx = 0; dx < 2 && 2 * x + dx < w; dx++) {
          const uint8_t *p = src + (size_t)(2 * y + dy) * stride + (size_t)(2 * x + dx) * ch;
          u += -38 * p[0] - 74 * p[1] + 112 * p[2];
          v += 112 * p[0] - 94 * p[1] - 18 * p[2];
          n++;
        }
      yuv[pixels + (size_t)y * cw + x] = (uint8_t)cats_vpx__clip(128 + cats_vpx__webp_round_v1734(u, 256 * n));
      yuv[pixels + cs + (size_t)y * cw + x] = (uint8_t)cats_vpx__clip(128 + cats_vpx__webp_round_v1734(v, 256 * n));
    }
}
static inline unsigned cats_vpx__webp_alpha_v1734(const uint8_t *src, size_t stride, const cats_vpx_webp_config_v1734 *c)
{
  if (c->channels == 4)for (unsigned y = 0; y < c->height; y++)for (unsigned x = 0; x < c->width; x++)if (src[(size_t)y * stride + (size_t)x * 4u+3u] != 255)return 1;
  return 0;
}
static inline size_t cats_vpx__webp_chunk_size_v1734(size_t n)
{
  return 8u+n + (n & 1u);
}
static inline void cats_vpx__webp_chunk_v1734(uint8_t *dst, const char *tag, const uint8_t *body, size_t n)
{
  memcpy(dst, tag, 4);
  cats_vpx__le(dst + 4, n, 4);
  if (n)memcpy(dst + 8, body, n);
  if (n & 1u)dst[8 + n] = 0;
}
/* Restricted single-plane VP8L literal coder for ALPH (RFC 9649 sections
 * 2.7.1.2, 3.6.2.1 and 3.7). No duplicate full VP8L encoder: only the
 * green alphabet varies, the other four trees are singletons. Evaluate all
 * four normative ALPH predictors; raw is always a candidate. */
typedef struct {
  uint8_t *p;
  size_t cap, bit;
  int bad;
} cats_vpx__alpha_bw_v1734;
static inline void cats_vpx__alpha_put_v1734(cats_vpx__alpha_bw_v1734 *b, unsigned value, unsigned n)
{
  if (b->bad || n > 16u || n > b->cap * 8u-b->bit) {
    b->bad = 1;
    return;
  }
  for (unsigned i = 0; i < n; i++, b->bit++)if ((value >> i) & 1u)b->p[b->bit / 8u] |= (uint8_t)(1u << (b->bit % 8u));
}
static inline unsigned cats_vpx__alpha_reverse_v1734(unsigned v, unsigned n)
{
  unsigned r = 0;
  while (n--) {
    r = (r << 1) | (v & 1u);
    v >>= 1;
  }
  return r;
}
static inline void cats_vpx__alpha_simple_v1734(cats_vpx__alpha_bw_v1734 *b, unsigned a, unsigned two, unsigned z)
{
  cats_vpx__alpha_put_v1734(b, 1, 1);
  cats_vpx__alpha_put_v1734(b, two, 1);
  cats_vpx__alpha_put_v1734(b, a > 1u, 1);
  cats_vpx__alpha_put_v1734(b, a, a > 1u ? 8u : 1u);
  if (two)cats_vpx__alpha_put_v1734(b, z, 8);
}
static inline unsigned cats_vpx__alpha_value_v1734(const uint8_t *src, size_t stride, unsigned x, unsigned y, unsigned filter)
{
  const uint8_t *p = src + (size_t)y * stride + (size_t)x * 4u+3u;
  unsigned pred = 0;
  if (filter) {
    if (!x) {
      if (y)pred = *(p - stride);
    } else if (!y || filter == 1)pred = p[-4];
    else if (filter == 2)pred = *(p - stride);
    else pred = cats_vpx__clip((int)p[-4] + * (p - stride) - (p - stride)[-4]);
  }
  return ((unsigned) * p - pred) & 255u;
}
/* Deterministic Huffman merge, with a complete balanced fallback for a
 * depth greater than 15. Canonical codes are derived below. */
static inline unsigned cats_vpx__alpha_lengths_v1734(const uint32_t freq[256], uint8_t len[280], unsigned ids[256])
{
  uint64_t weight[511] = {0};
  int parent[511];
  unsigned used = 0, nodes = 256;
  memset(len, 0, 280);
  for (unsigned i = 0; i < 511; i++)parent[i] = -1;
  for (unsigned i = 0; i < 256; i++)if (freq[i]) {
      weight[i] = freq[i];
      ids[used++] = i;
    }
  if (used <= 2) {
    for (unsigned i = 0; i < used; i++)len[ids[i]] = 1;
    return used;
  }
  for (unsigned i = 1; i < used; i++) {
    unsigned a = 511, b = 511;
    for (unsigned j = 0; j < nodes; j++)if (weight[j] && parent[j] < 0) {
        if (a == 511 || weight[j] < weight[a]) {
          b = a;
          a = j;
        } else if (b == 511 || weight[j] < weight[b])b = j;
      }
    parent[a] = parent[b] = (int)nodes;
    weight[nodes++] = weight[a] + weight[b];
  }
  unsigned deepest = 0;
  for (unsigned i = 0; i < used; i++) {
    unsigned d = 0, j = ids[i];
    while (parent[j] >= 0) {
      d++;
      j = (unsigned)parent[j];
    }
    len[ids[i]] = (uint8_t)d;
    if (d > deepest)deepest = d;
  }
  if (deepest > 15) {
    unsigned l = 0;
    while ((2u << l) <= used)l++;
    unsigned shortn = (2u << l) - used;
    for (unsigned i = 0; i < used; i++)for (unsigned j = i + 1; j < used; j++)if (freq[ids[j]] > freq[ids[i]]) {
          unsigned t = ids[i];
          ids[i] = ids[j];
          ids[j] = t;
        }
    for (unsigned i = 0; i < used; i++)len[ids[i]] = (uint8_t)(i < shortn ? l : l + 1u);
  }
  return used;
}
/* Code length alphabet has a fixed complete tree: symbols 0..12 four
 * bits, 13..18 five bits. Use zero-run codes 17/18 where beneficial. */
static inline void cats_vpx__alpha_cl_v1734(cats_vpx__alpha_bw_v1734 *b, unsigned symbol)
{
  unsigned n = symbol <= 12 ? 4u : 5u, code = symbol <= 12 ? symbol : 26u+symbol - 13u;
  cats_vpx__alpha_put_v1734(b, cats_vpx__alpha_reverse_v1734(code, n), n);
}
static inline size_t cats_vpx__alpha_trial_v1734(const uint8_t *src, size_t stride, const cats_vpx_webp_config_v1734 *c, unsigned filter, uint8_t *dst, size_t cap)
{
  if (cap <= 1)return 0;
  uint32_t freq[256] = {0};
  uint8_t len[280];
  unsigned ids[256], codes[256] = {0}, count[16] = {0}, next[16] = {0};
  for (unsigned y = 0; y < c->height; y++)for (unsigned x = 0; x < c->width; x++)freq[cats_vpx__alpha_value_v1734(src, stride, x, y, filter)]++;
  unsigned used = cats_vpx__alpha_lengths_v1734(freq, len, ids);
  if (!used)return 0;
  memset(dst, 0, cap);
  dst[0] = (uint8_t)(1u | (filter << 2));
  cats_vpx__alpha_bw_v1734 b = {dst + 1, cap - 1, 0, 0};
  cats_vpx__alpha_put_v1734(&b, 0, 3); /* no transform, color cache, meta groups */
  if (used <= 2)cats_vpx__alpha_simple_v1734(&b, ids[0], used == 2, used == 2 ? ids[1] : 0);
  else {
    static const uint8_t order[19] = {17, 18, 0, 1, 2, 3, 4, 5, 16, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    cats_vpx__alpha_put_v1734(&b, 0, 1);
    cats_vpx__alpha_put_v1734(&b, 15, 4);
    for (unsigned i = 0; i < 19; i++)cats_vpx__alpha_put_v1734(&b, order[i] <= 12 ? 4u : 5u, 3);
    cats_vpx__alpha_put_v1734(&b, 0, 1); /* full 280-symbol alphabet */
    for (unsigned i = 0; i < 280;) {
      unsigned run = 1;
      while (i + run < 280 && len[i + run] == len[i])run++;
      if (!len[i] && run >= 11) {
        unsigned k = run > 138 ? 138 : run;
        cats_vpx__alpha_cl_v1734(&b, 18);
        cats_vpx__alpha_put_v1734(&b, k - 11u, 7);
        i += k;
      } else if (!len[i] && run >= 3) {
        unsigned k = run > 10 ? 10 : run;
        cats_vpx__alpha_cl_v1734(&b, 17);
        cats_vpx__alpha_put_v1734(&b, k - 3u, 3);
        i += k;
      } else {
        cats_vpx__alpha_cl_v1734(&b, len[i]);
        i++;
      }
    }
  }
  cats_vpx__alpha_simple_v1734(&b, 0, 0, 0);
  cats_vpx__alpha_simple_v1734(&b, 0, 0, 0);
  cats_vpx__alpha_simple_v1734(&b, 255, 0, 0);
  cats_vpx__alpha_simple_v1734(&b, 0, 0, 0);
  if (used > 1) {
    for (unsigned i = 0; i < 256; i++)if (len[i])count[len[i]]++;
    for (unsigned i = 1; i < 16; i++)next[i] = (next[i - 1] + count[i - 1]) << 1;
    for (unsigned i = 0; i < 256; i++)if (len[i])codes[i] = cats_vpx__alpha_reverse_v1734(next[len[i]]++, len[i]);
    for (unsigned y = 0; y < c->height && !b.bad; y++)for (unsigned x = 0; x < c->width && !b.bad; x++) {
        unsigned v = cats_vpx__alpha_value_v1734(src, stride, x, y, filter);
        cats_vpx__alpha_put_v1734(&b, codes[v], len[v]);
      }
  }
  return b.bad ? 0 : 1u+(b.bit + 7u) / 8u;
}
static inline int cats_vpx__alpha_encode_v1734(const uint8_t *src, size_t stride, const cats_vpx_webp_config_v1734 *c, uint8_t **out, size_t *bytes)
{
  size_t n = (size_t)c->width * c->height + 1u;
  uint8_t *best = (uint8_t*)malloc(n);
  if (!best)return -2;
  best[0] = 0;
  for (unsigned y = 0; y < c->height; y++)for (unsigned x = 0; x < c->width; x++)best[1u+(size_t)y * c->width + x] = src[(size_t)y * stride + (size_t)x * 4u+3u];
  if (!c->alpha_mode) {
    uint8_t *trial = (uint8_t*)malloc(n);
    if (!trial) {
      free(best);
      return -2;
    }
    size_t cap = n;
    for (unsigned filter = 0; filter < 4; filter++) {
      size_t k = cats_vpx__alpha_trial_v1734(src, stride, c, filter, trial, cap);
      if (k && k < n) {
        uint8_t *t = best;
        best = trial;
        trial = t;
        n = k;
      }
    }
    free(trial);
  }
  *out = best;
  *bytes = n;
  return 0;
}
/* v1787: standard VP8 16x16 activity AQ for lossy WebP. All candidate
 * comparisons use visible YUV SSE and actual padded chunk bytes. */
typedef struct {
  unsigned strength, policy;
} cats_vpx_webp_aq_options_v1787;
typedef struct {
  size_t trials, segmented_frames, baseline_bytes;
  uint64_t baseline_sse;
  unsigned baseline_valid, selected_mode;
} cats_vpx_webp_aq_report_v1787;
static inline int cats_vpx__webp_aq_valid_v1787(const cats_vpx_webp_aq_options_v1787 *a)
{
  return !a || (!a->policy && !a->strength) || (a->policy >= 1 && a->policy <= 2 && a->strength >= 1 && a->strength <= 63);
}
static inline unsigned cats_vpx__aq_clip_v1787(int q)
{
  return (unsigned)(q < 0 ? 0 : q > 127 ? 127 : q);
}
/* Sample horizontal/vertical luma differences in each visible MB. A bounded
 * histogram derives quartile thresholds; ties remain deterministic. */
static inline void cats_vpx__aq_map_v1787(const uint8_t *y, unsigned w, unsigned h, uint8_t *map)
{
  unsigned mw = (w + 15u) / 16u, mh = (h + 15u) / 16u, hist[256] = {0};
  size_t count = (size_t)mw * mh;
  for (unsigned my = 0; my < mh; my++)for (unsigned mx = 0; mx < mw; mx++) {
      unsigned x0 = mx * 16u, y0 = my * 16u, x1 = x0 + 16u < w ? x0 + 16u : w, y1 = y0 + 16u < h ? y0 + 16u : h, sum = 0, n = 0;
      for (unsigned j = y0; j < y1; j++)for (unsigned i = x0; i < x1; i++) {
          int v = y[(size_t)j * w + i];
          if (i > x0) {
            sum += (unsigned)abs(v - y[(size_t)j * w + i - 1]);
            n++;
          }
          if (j > y0) {
            sum += (unsigned)abs(v - y[(size_t)(j - 1) * w + i]);
            n++;
          }
        }
      unsigned a = n ? (sum + n / 2u) / n : 0;
      map[(size_t)my * mw + mx] = (uint8_t)a;
      hist[a]++;
    }
  unsigned t[3] = {0, 0, 0};
  size_t acc = 0;
  unsigned k = 0;
  for (unsigned a = 0; a < 256 && k < 3; a++) {
    acc += hist[a];
    while (k < 3 && acc >= (count * (k + 1u) +3u) / 4u)t[k++] = a;
  }
  for (size_t i = 0; i < count; i++) {
    unsigned a = map[i];
    map[i] = (uint8_t)((a > t[0]) + (a > t[1]) + (a > t[2]));
  }
}
/* Creates the ALPH/VP8 subchunks. `limit` includes both chunk headers and
 * pads but not RIFF/VP8X/ANMF. Return -4 if no measured Q fits. */
static inline int cats_vpx__webp_frame_aq_v1787(const uint8_t *src, size_t stride, const cats_vpx_webp_config_v1734 *c, unsigned alpha, size_t limit, uint8_t **out, size_t *bytes, cats_vpx_webp_stats_v1734 *report, uint8_t **reconstructed, const cats_vpx_webp_aq_options_v1787 *aq, cats_vpx_webp_aq_report_v1787 *aqreport, const uint8_t *explicit_map, size_t explicit_count, const unsigned *explicit_q)
{
  if (!cats_vpx__webp_aq_valid_v1787(aq))return -1;
  if (explicit_map) {
    size_t expected = (size_t)((c->width + 15u) / 16u) * ((c->height + 15u) / 16u);
    if (!explicit_q || explicit_count != expected || (aq && aq->policy) || c->q_min != c->q_max || c->q_trials != 1u)return -1;
    for (unsigned i = 0; i < 4; i++)if (explicit_q[i] > 127u)return -1;
    for (size_t i = 0; i < expected; i++)if (explicit_map[i] > 3u)return -1;
  } else if (explicit_q || explicit_count)return -1;
  size_t fs = cats_vpx_frame_samples(c->width, c->height), an = 0, alph = 0;
  uint8_t *abody = NULL;
  if (alpha) {
    int e = cats_vpx__alpha_encode_v1734(src, stride, c, &abody, &an);
    if (e)return e;
    alph = cats_vpx__webp_chunk_size_v1734(an);
  }
  if (limit < alph + 8u) {
    free(abody);
    return -4;
  }
  uint8_t *yuv = (uint8_t*)malloc(fs),*best = NULL,*bestrec = NULL;
  size_t bestn = 0;
  unsigned bestq = 0;
  if (!yuv) {
    free(abody);
    return -2;
  }
  cats_vpx__webp_rgb_yuv_v1734(src, stride, c, yuv);
  cats_vpx_webp_aq_report_v1787 ar = {0, 0, 0, 0, 0, 0};
  uint64_t besterr = UINT64_MAX;
  unsigned span = c->q_max - c->q_min + 1u, trials = c->q_trials < span ? c->q_trials : span;
  for (unsigned i = 0; i < trials; i++) {
    /* With one trial choose q_min. Otherwise sample inclusive endpoints. */
    unsigned q = c->q_min + (trials == 1 ? 0 : (i * (span - 1u)) / (trials - 1u));
    cats_vpx_config cfg = {c->width, c->height, q};
    uint8_t *f = NULL,*rec = NULL;
    size_t n = 0;
    ar.trials++;
    int rc = cats_vpx__encode_frame_segment_v1787(yuv, fs, &cfg, NULL, NULL, &rec, &f, &n, NULL, explicit_map, explicit_count, explicit_q);
    if (rc) {
      free(f);
      free(rec);
      free(best);
      free(bestrec);
      free(yuv);
      free(abody);
      return rc;
    }
    uint64_t err = cats_vpx__vp8_visible_sse_v1701(yuv, rec, c->width, c->height);
    if (n <= UINT32_MAX - 16u && n <= SIZE_MAX - 9u && cats_vpx__webp_chunk_size_v1734(n) <= limit - alph &&
        (!best || err < besterr || (err == besterr && (n < bestn || (n == bestn && q < bestq))))) {
      free(best);
      best = f;
      bestn = n;
      besterr = err;
      bestq = q;
      f = NULL;
      if (reconstructed) {
        free(bestrec);
        bestrec = rec;
        rec = NULL;
      }
    }
    free(f);
    free(rec);
  }
  if (best && !explicit_map) {
    ar.baseline_valid = 1;
    ar.baseline_bytes = alph + cats_vpx__webp_chunk_size_v1734(bestn);
    ar.baseline_sse = besterr;
  }
  if (aq && aq->policy) {
    size_t count = (size_t)((c->width + 15u) / 16u) * ((c->height + 15u) / 16u);
    uint8_t *map = (uint8_t*)malloc(count);
    if (!map) {
      free(best);
      free(bestrec);
      free(yuv);
      free(abody);
      return -2;
    }
    cats_vpx__aq_map_v1787(yuv, c->width, c->height, map);
    unsigned used = 0;
    for (size_t j = 0; j < count; j++)used |= 1u << map[j];
    size_t aqcap = limit;
    if (aq->policy == 1 && ar.baseline_valid && ar.baseline_bytes < aqcap)aqcap = ar.baseline_bytes;
    for (unsigned i = 0; (used & (used - 1u)) && i < trials; i++) {
      unsigned q = c->q_min + (trials == 1 ? 0 : (i * (span - 1u)) / (trials - 1u));
      cats_vpx_config cfg = {c->width, c->height, q};
      for (unsigned mode = 1; mode <= (aq->strength > 1u ? 4u : 2u); mode++) {
        unsigned qs[4];
        int d = (int)(mode <= 2 ? aq->strength : aq->strength / 2u);
        for (unsigned j = 0; j < 4; j++) {
          int delta = j == 0 ? d : j == 1 ? d / 2 : j == 2 ? -d / 2 : -d;
          qs[j] = cats_vpx__aq_clip_v1787((int)q + ((mode & 1u) ? delta : -delta));
        }
        uint8_t *f = NULL,*rec = NULL;
        size_t n = 0;
        ar.trials++;
        int rc = cats_vpx_encode_vp8_segment_frame_v1787(yuv, fs, &cfg, map, count, qs, &rec, &f, &n, NULL);
        if (rc) {
          free(f);
          free(rec);
          free(map);
          free(best);
          free(bestrec);
          free(yuv);
          free(abody);
          return rc;
        }
        uint64_t err = cats_vpx__vp8_visible_sse_v1701(yuv, rec, c->width, c->height);
        if (n <= UINT32_MAX - 16u && n <= SIZE_MAX - 9u && cats_vpx__webp_chunk_size_v1734(n) <= aqcap - alph &&
            (!best || err < besterr || (err == besterr && cats_vpx__webp_chunk_size_v1734(n) < cats_vpx__webp_chunk_size_v1734(bestn)))) {
          free(best);
          best = f;
          bestn = n;
          besterr = err;
          bestq = q;
          f = NULL;
          ar.selected_mode = mode;
          if (reconstructed) {
            free(bestrec);
            bestrec = rec;
            rec = NULL;
          }
        }
        free(f);
        free(rec);
      }
    }
    free(map);
  }
  if (explicit_map && best)ar.selected_mode = 5;
  ar.segmented_frames = ar.selected_mode != 0;
  free(yuv);
  if (!best) {
    free(abody);
    return -4;
  }
  size_t total = alph + cats_vpx__webp_chunk_size_v1734(bestn);
  uint8_t *p = (uint8_t*)malloc(total);
  if (!p) {
    free(best);
    free(bestrec);
    free(abody);
    return -2;
  }
  unsigned compressed = alpha && (abody[0] & 1u);
  if (alpha)cats_vpx__webp_chunk_v1734(p, "ALPH", abody, an);
  free(abody);
  cats_vpx__webp_chunk_v1734(p + alph, "VP8 ", best, bestn);
  free(best);
  cats_vpx_webp_stats_v1734 s;
  memset(&s, 0, sizeof(s));
  s.bytes = total;
  s.frames = 1;
  s.alpha_frames = alpha;
  s.alpha_payload_bytes = an;
  s.compressed_alpha_frames = compressed;
  s.vp8_payload_bytes = bestn;
  s.trials = ar.trials;
  s.min_q = s.max_q = bestq;
  s.yuv_sse = besterr;
  *out = p;
  *bytes = total;
  *report = s;
  if (aqreport) * aqreport = ar;
  if (reconstructed) * reconstructed = bestrec;
  return 0;
}
static inline int cats_vpx__webp_frame_recon_v1735(const uint8_t *src, size_t stride, const cats_vpx_webp_config_v1734 *c, unsigned alpha, size_t limit, uint8_t **out, size_t *bytes, cats_vpx_webp_stats_v1734 *report, uint8_t **reconstructed)
{
  return cats_vpx__webp_frame_aq_v1787(src, stride, c, alpha, limit, out, bytes, report, reconstructed, NULL, NULL, NULL, 0, NULL);
}
static inline int cats_vpx__webp_frame_v1734(const uint8_t *src, size_t stride, const cats_vpx_webp_config_v1734 *c, unsigned alpha, size_t limit, uint8_t **out, size_t *bytes, cats_vpx_webp_stats_v1734 *report)
{
  return cats_vpx__webp_frame_recon_v1735(src, stride, c, alpha, limit, out, bytes, report, NULL);
}
static inline void cats_vpx__webp_vp8x_v1734(uint8_t *p, unsigned w, unsigned h, unsigned flags)
{
  uint8_t x[10] = {0};
  x[0] = (uint8_t)flags;
  cats_vpx__le(x + 4, w - 1u, 3);
  cats_vpx__le(x + 7, h - 1u, 3);
  cats_vpx__webp_chunk_v1734(p, "VP8X", x, 10);
}
static inline void cats_vpx__webp_riff_v1734(uint8_t *p, size_t n)
{
  memcpy(p, "RIFF", 4);
  cats_vpx__le(p + 4, n - 8u, 4);
  memcpy(p + 8, "WEBP", 4);
}
static inline size_t cats_vpx__webp_limit_v1734(size_t configured)
{
  size_t max = (size_t)(UINT32_MAX - 1u);
  return configured && configured < max ? configured : max;
}
/* Packed RGB/RGBA still image. Row stride may exceed packed width; bytes
 * must cover the last visible pixel. max_frame_bytes counts the subchunks;
 * max_file_bytes counts the entire RIFF. Opaque output is simple VP8 WebP. */
static inline int cats_vpx__webp_encode_rgb_v1787(const uint8_t *src, size_t source_bytes, size_t row_stride, const cats_vpx_webp_config_v1734 *c, uint8_t **out, size_t *bytes, cats_vpx_webp_stats_v1734 *stats, const cats_vpx_webp_aq_options_v1787 *aq, cats_vpx_webp_aq_report_v1787 *report, const uint8_t *map, size_t count, const unsigned *qs)
{
  size_t span = 0;
  if (!cats_vpx__webp_aq_valid_v1787(aq) || !src || !out || !bytes || cats_vpx__webp_input_v1734(c, row_stride, &span) || source_bytes < span)return -1;
  unsigned alpha = cats_vpx__webp_alpha_v1734(src, row_stride, c);
  size_t prefix = alpha ? 30u : 12u, limit = cats_vpx__webp_limit_v1734(c->max_file_bytes);
  if (limit < prefix)return -4;
  limit -= prefix;
  if (c->max_frame_bytes && c->max_frame_bytes < limit)limit = c->max_frame_bytes;
  uint8_t *f = NULL;
  size_t n = 0;
  cats_vpx_webp_stats_v1734 s;
  cats_vpx_webp_aq_report_v1787 ar;
  int rc = cats_vpx__webp_frame_aq_v1787(src, row_stride, c, alpha, limit, &f, &n, &s, NULL, aq, &ar, map, count, qs);
  if (rc)return rc;
  uint8_t *p = (uint8_t*)malloc(prefix + n);
  if (!p) {
    free(f);
    return -2;
  }
  cats_vpx__webp_riff_v1734(p, prefix + n);
  if (alpha)cats_vpx__webp_vp8x_v1734(p + 12, c->width, c->height, 0x10);
  memcpy(p + prefix, f, n);
  free(f);
  s.bytes = prefix + n;
  *out = p;
  *bytes = s.bytes;
  if (stats) * stats = s;
  if (report) {
    ar.baseline_bytes += ar.baseline_valid ? prefix : 0;
    *report = ar;
  }
  return 0;
}
static inline int cats_vpx_webp_encode_rgb_aq_v1787(const uint8_t *src, size_t source_bytes, size_t row_stride, const cats_vpx_webp_config_v1734 *c, uint8_t **out, size_t *bytes, cats_vpx_webp_stats_v1734 *stats, const cats_vpx_webp_aq_options_v1787 *aq, cats_vpx_webp_aq_report_v1787 *report)
{
  return cats_vpx__webp_encode_rgb_v1787(src, source_bytes, row_stride, c, out, bytes, stats, aq, report, NULL, 0, NULL);
}
/* Explicit ROI map, four absolute Q indices; c specifies one base Q trial.
 * The actual VP8 Q values are qs[map[mb]], not the nominal base Q. */
static inline int cats_vpx_webp_encode_rgb_segment_v1787(const uint8_t *src, size_t source_bytes, size_t row_stride, const cats_vpx_webp_config_v1734 *c, const uint8_t *map, size_t count, const unsigned qs[4], uint8_t **out, size_t *bytes, cats_vpx_webp_stats_v1734 *stats)
{
  if (!map || !qs)return -1;
  return cats_vpx__webp_encode_rgb_v1787(src, source_bytes, row_stride, c, out, bytes, stats, NULL, NULL, map, count, qs);
}
static inline int cats_vpx_webp_encode_rgb_v1734(const uint8_t *src, size_t source_bytes, size_t row_stride, const cats_vpx_webp_config_v1734 *c, uint8_t **out, size_t *bytes, cats_vpx_webp_stats_v1734 *stats)
{
  return cats_vpx_webp_encode_rgb_aq_v1787(src, source_bytes, row_stride, c, out, bytes, stats, NULL, NULL);
}
/* Full-canvas independent VP8 frames; no blend, no disposal. Frame duration
 * is 1..0xffffff ms; loop 0 means infinite. Background is straight RGBA.
 * max_frame_bytes bounds each ALPH/VP8 subchunk set; max_file_bytes bounds
 * all RIFF bytes. A cap failure is atomic, but greedy per-frame Q selection
 * is not a global allocation search across frames. No external dependency.
 * Frame stride may include padding; duration_count must equal frame_count.
 */
static inline int cats_vpx_webp_encode_animation_aq_v1787(const uint8_t *src, size_t source_bytes, size_t row_stride, size_t frame_stride, size_t frame_count, const unsigned *duration_ms, size_t duration_count, unsigned loop, const uint8_t background_rgba[4], const cats_vpx_webp_config_v1734 *c, uint8_t **out, size_t *bytes, cats_vpx_webp_stats_v1734 *stats, const cats_vpx_webp_aq_options_v1787 *aq, cats_vpx_webp_aq_report_v1787 *report)
{
  size_t span = 0;
  if (!cats_vpx__webp_aq_valid_v1787(aq) || !src || !duration_ms || !background_rgba || !out || !bytes || !frame_count || duration_count != frame_count || loop > 65535u || cats_vpx__webp_input_v1734(c, row_stride, &span) || frame_stride < span || frame_count - 1u > (SIZE_MAX - span) / frame_stride || source_bytes < (frame_count - 1u) * frame_stride + span)return -1;
  size_t limit = cats_vpx__webp_limit_v1734(c->max_file_bytes);
  if (limit < 44u || frame_count > (limit - 44u) / 32u)return -4;
  for (size_t i = 0; i < frame_count; i++)if (!duration_ms[i] || duration_ms[i] > 0xffffffu)return -1;
  uint8_t *p = (uint8_t*)calloc(44, 1);
  if (!p)return -2;
  size_t len = 44, capacity = 44;
  unsigned any = 0;
  cats_vpx_webp_stats_v1734 s;
  memset(&s, 0, sizeof(s));
  s.min_q = 127;
  cats_vpx_webp_aq_report_v1787 ar = {0, 0, 0, 0, 0, 0};
  for (size_t i = 0; i < frame_count; i++) {
    const uint8_t *frame = src + i * frame_stride;
    unsigned alpha = cats_vpx__webp_alpha_v1734(frame, row_stride, c);
    any |= alpha;
    if (limit - len < 24u) {
      free(p);
      return -4;
    }
    size_t room = limit - len - 24u;
    if (c->max_frame_bytes && c->max_frame_bytes < room)room = c->max_frame_bytes;
    uint8_t *f = NULL;
    size_t n = 0;
    cats_vpx_webp_stats_v1734 r;
    cats_vpx_webp_aq_report_v1787 fr;
    int rc = cats_vpx__webp_frame_aq_v1787(frame, row_stride, c, alpha, room, &f, &n, &r, NULL, aq, &fr, NULL, 0, NULL);
    if (rc) {
      free(p);
      return rc;
    }
    size_t want = len + 24u+n;
    if (want > capacity) {
      size_t next = capacity > limit / 2u ? limit : capacity * 2u;
      if (next < want)next = want;
      uint8_t *np = (uint8_t*)realloc(p, next);
      if (!np) {
        free(p);
        free(f);
        return -2;
      }
      p = np;
      capacity = next;
    }
    memcpy(p + len, "ANMF", 4);
    cats_vpx__le(p + len + 4, 16u+n, 4);
    uint8_t *h = p + len + 8;
    memset(h, 0, 16);
    cats_vpx__le(h + 6, c->width - 1u, 3);
    cats_vpx__le(h + 9, c->height - 1u, 3);
    cats_vpx__le(h + 12, duration_ms[i], 3);
    h[15] = 2; /* B=1 (replace), D=0 */
    memcpy(h + 16, f, n);
    free(f);
    len = want;
    if (s.yuv_sse > UINT64_MAX - r.yuv_sse || s.trials > SIZE_MAX - r.trials) {
      free(p);
      return -2;
    }
    ar.trials += fr.trials;
    ar.segmented_frames += fr.segmented_frames;
    s.frames++;
    s.alpha_frames += r.alpha_frames;
    s.compressed_alpha_frames += r.compressed_alpha_frames;
    s.alpha_payload_bytes += r.alpha_payload_bytes;
    s.vp8_payload_bytes += r.vp8_payload_bytes;
    s.trials += r.trials;
    s.yuv_sse += r.yuv_sse;
    if (r.min_q < s.min_q)s.min_q = r.min_q;
    if (r.max_q > s.max_q)s.max_q = r.max_q;
  }
  cats_vpx__webp_riff_v1734(p, len);
  cats_vpx__webp_vp8x_v1734(p + 12, c->width, c->height, 2u | (any ? 0x10u : 0));
  uint8_t anim[6] = {background_rgba[2], background_rgba[1], background_rgba[0], background_rgba[3], 0, 0};
  cats_vpx__le(anim + 4, loop, 2);
  cats_vpx__webp_chunk_v1734(p + 30, "ANIM", anim, 6);
  s.bytes = len;
  *out = p;
  *bytes = len;
  if (stats) * stats = s;
  if (report) * report = ar;
  return 0;
}

static inline int cats_vpx_webp_encode_animation_v1734(const uint8_t *src, size_t source_bytes, size_t row_stride, size_t frame_stride, size_t frame_count, const unsigned *duration_ms, size_t duration_count, unsigned loop, const uint8_t background_rgba[4], const cats_vpx_webp_config_v1734 *c, uint8_t **out, size_t *bytes, cats_vpx_webp_stats_v1734 *stats)
{
  return cats_vpx_webp_encode_animation_aq_v1787(src, source_bytes, row_stride, frame_stride, frame_count, duration_ms, duration_count, loop, background_rgba, c, out, bytes, stats, NULL, NULL);
}

/* v1735: native rectangle animation. The first frame replaces the entire
 * canvas. Subsequent frames compare independent full and cropped VP8
 * candidates; crop origins are even, and right/bottom are even or canvas
 * edges. Exact source RGBA differences (including hidden RGB) are covered.
 * No blend/dispose: unchanged alpha remains exact. Reconstruction scoring
 * is on composited YUV420, not RGB after chroma interpolation. */
typedef struct {
  cats_vpx_webp_stats_v1734 base;
  size_t cropped_frames, full_frames, encoded_pixels, candidate_trials;
  uint64_t full_candidate_sse; /* sum over frames with feasible full candidate */
  size_t full_candidates;
} cats_vpx_webp_delta_stats_v1735;
typedef struct {
  unsigned x, y, w, h;
} cats_vpx__webp_rect_v1735;
static inline cats_vpx__webp_rect_v1735 cats_vpx__webp_bounds_v1735(const uint8_t *src, const uint8_t *prev, size_t stride, const cats_vpx_webp_config_v1734 *c, unsigned align)
{
  unsigned x0 = c->width, y0 = c->height, x1 = 0, y1 = 0, ch = c->channels;
  for (unsigned y = 0; y < c->height; y++) {
    const uint8_t *a = src + (size_t)y * stride,*b = prev + (size_t)y * stride;
    if (!memcmp(a, b, (size_t)c->width * ch))continue;
    for (unsigned x = 0; x < c->width; x++)if (memcmp(a + (size_t)x * ch, b + (size_t)x * ch, ch)) {
        if (x < x0)x0 = x;
        if (y < y0)y0 = y;
        if (x + 1u > x1)x1 = x + 1u;
        if (y + 1u > y1)y1 = y + 1u;
      }
  }
  if (!x1) {
    x0 = y0 = 0;
    x1 = y1 = 1;
  }
  x0 = x0 / align * align;
  y0 = y0 / align * align;
  x1 = (x1 + align - 1u) / align * align;
  y1 = (y1 + align - 1u) / align * align;
  if (x1 > c->width)x1 = c->width;
  if (y1 > c->height)y1 = c->height;
  cats_vpx__webp_rect_v1735 r = {x0, y0, x1 - x0, y1 - y0};
  return r;
}
/* Sum old canvas error outside rectangle, with the same chroma sample grid
 * as the full image. No hidden padding samples are read by the score. */
static inline uint64_t cats_vpx__webp_outside_v1735(const uint8_t *target, const uint8_t *canvas, unsigned w, unsigned h, cats_vpx__webp_rect_v1735 r)
{
  unsigned sw = (w + 15u) / 16u * 16u, sh = (h + 15u) / 16u * 16u;
  size_t ps = (size_t)sw * sh;
  uint64_t sum = 0;
  for (unsigned k = 0; k < 3; k++) {
    unsigned ww = k ? (w + 1u) / 2u : w, hh = k ? (h + 1u) / 2u : h, st = k ? sw / 2u : sw;
    unsigned x = k ? r.x / 2u : r.x, y = k ? r.y / 2u : r.y, rw = k ? (r.w + 1u) / 2u : r.w, rh = k ? (r.h + 1u) / 2u : r.h;
    const uint8_t *a = canvas + (k ? ps + (k - 1u) * ps / 4u : 0);
    for (unsigned j = 0; j < hh; j++)for (unsigned i = 0; i < ww; i++)if (j<y || j >= y + rh || i < x || i >= x + rw) {
          int d = (int)target[(size_t)j * ww + i] - (int)a[(size_t)j * st + i];
          sum += (unsigned)(d * d);
        }
    target += (size_t)ww * hh;
  }
  return sum;
}
static inline void cats_vpx__webp_commit_v1735(uint8_t *canvas, unsigned w, unsigned h, const uint8_t *crop, cats_vpx__webp_rect_v1735 r)
{
  unsigned sw = (w + 15u) / 16u * 16u, sh = (h + 15u) / 16u * 16u, cw = (r.w + 15u) / 16u * 16u, ch = (r.h + 15u) / 16u * 16u;
  size_t ps = (size_t)sw * sh, cs = (size_t)cw * ch;
  for (unsigned k = 0; k < 3; k++) {
    unsigned x = k ? r.x / 2u : r.x, y = k ? r.y / 2u : r.y, rw = k ? (r.w + 1u) / 2u : r.w, rh = k ? (r.h + 1u) / 2u : r.h, st = k ? sw / 2u : sw, ct = k ? cw / 2u : cw;
    uint8_t *a = canvas + (k ? ps + (k - 1u) * ps / 4u : 0) + (size_t)y * st + x;
    const uint8_t *b = crop + (k ? cs + (k - 1u) * cs / 4u : 0);
    for (unsigned j = 0; j < rh; j++)memcpy(a + (size_t)j * st, b + (size_t)j * ct, rw);
  }
}
/* max_extra_mse is the allowed increase in full-canvas YUV SSE per sample
 * relative to a feasible full candidate (0 = no increase). With a cap that
 * rules out the full candidate, choose the smallest fitting crop (ties
 * by lower error) to leave space for later frames.
 * Every frame preserves the input alpha and its original duration. The
 * size/quality comparison is local, not a globally optimized animation. */
static inline int cats_vpx_webp_encode_delta_animation_v1735(const uint8_t *src, size_t source_bytes, size_t row_stride, size_t frame_stride, size_t frame_count, const unsigned *duration_ms, size_t duration_count, unsigned loop, const uint8_t background_rgba[4], const cats_vpx_webp_config_v1734 *c, unsigned max_extra_mse, uint8_t **out, size_t *bytes, cats_vpx_webp_delta_stats_v1735 *stats)
{
  size_t span = 0;
  if (!src || !duration_ms || !background_rgba || !out || !bytes || !frame_count || duration_count != frame_count || loop > 65535u || max_extra_mse > 65535u || cats_vpx__webp_input_v1734(c, row_stride, &span) || frame_stride < span || frame_count - 1u > (SIZE_MAX - span) / frame_stride || source_bytes < (frame_count - 1u) * frame_stride + span)return -1;
  size_t limit = cats_vpx__webp_limit_v1734(c->max_file_bytes), fs = cats_vpx_frame_samples(c->width, c->height);
  if (limit < 44u || frame_count > (limit - 44u) / 32u)return -4;
  for (size_t i = 0; i < frame_count; i++)if (!duration_ms[i] || duration_ms[i] > 0xffffffu)return -1;
  uint8_t *p = (uint8_t*)calloc(44, 1),*target = (uint8_t*)malloc(fs),*canvas = NULL,*best = NULL,*bestrec = NULL;
  int rc = -2;
  size_t len = 44, capacity = 44;
  unsigned any = 0;
  cats_vpx_webp_delta_stats_v1735 st;
  memset(&st, 0, sizeof(st));
  st.base.min_q = 127;
  if (!p || !target)goto done;
  for (size_t i = 0; i < frame_count; i++) {
    const uint8_t *frame = src + i * frame_stride;
    cats_vpx__webp_rect_v1735 full = {0, 0, c->width, c->height}, selected = full;
    if (limit - len < 24u) {
      rc = -4;
      goto done;
    }
    size_t room = limit - len - 24u;
    if (c->max_frame_bytes && c->max_frame_bytes < room)room = c->max_frame_bytes;
    cats_vpx_webp_stats_v1734 bs;
    size_t bn = 0;
    uint64_t threshold = 0;
    int fullok = 0;
    rc = cats_vpx__webp_frame_recon_v1735(frame, row_stride, c, cats_vpx__webp_alpha_v1734(frame, row_stride, c), room, &best, &bn, &bs, &bestrec);
    if (rc && rc != -4)goto done;
    if (!rc) {
      fullok = 1;
      threshold = bs.yuv_sse + (uint64_t)max_extra_mse * fs;
      if (st.full_candidate_sse > UINT64_MAX - bs.yuv_sse) {
        rc = -2;
        goto done;
      }
      st.full_candidate_sse += bs.yuv_sse;
      st.full_candidates++;
    }
    unsigned trials = c->q_max - c->q_min + 1u;
    if (trials > c->q_trials)trials = c->q_trials;
    if (st.candidate_trials > SIZE_MAX - trials) {
      rc = -2;
      goto done;
    }
    st.candidate_trials += trials;
    if (i) {
      cats_vpx__webp_rgb_yuv_v1734(frame, row_stride, c, target);
      cats_vpx__webp_rect_v1735 prevrect = full;
      for (unsigned align = 2; align <= 16; align *= 8) {
        cats_vpx__webp_rect_v1735 r = cats_vpx__webp_bounds_v1735(frame, frame - frame_stride, row_stride, c, align);
        if ((r.w == full.w && r.h == full.h) || (r.x == prevrect.x && r.y == prevrect.y && r.w == prevrect.w && r.h == prevrect.h))continue;
        prevrect = r;
        cats_vpx_webp_config_v1734 sub = *c;
        sub.width = r.w;
        sub.height = r.h;
        const uint8_t *srcsub = frame + (size_t)r.y * row_stride + (size_t)r.x * c->channels;
        uint8_t *f = NULL,*rec = NULL;
        size_t n = 0;
        cats_vpx_webp_stats_v1734 ss;
        rc = cats_vpx__webp_frame_recon_v1735(srcsub, row_stride, &sub, cats_vpx__webp_alpha_v1734(srcsub, row_stride, &sub), room, &f, &n, &ss, &rec);
        if (st.candidate_trials > SIZE_MAX - trials) {
          free(f);
          free(rec);
          rc = -2;
          goto done;
        }
        st.candidate_trials += trials;
        if (rc == -4)continue;
        if (rc) {
          free(f);
          free(rec);
          goto done;
        }
        ss.yuv_sse += cats_vpx__webp_outside_v1735(target, canvas, c->width, c->height, r);
        if ((fullok && ss.yuv_sse <= threshold && (n < bn || (n == bn && ss.yuv_sse < bs.yuv_sse))) || (!fullok && (!best || n < bn || (n == bn && ss.yuv_sse < bs.yuv_sse)))) {
          free(best);
          free(bestrec);
          best = f;
          bestrec = rec;
          bn = n;
          bs = ss;
          selected = r;
          f = rec = NULL;
        }
        free(f);
        free(rec);
      }
    }
    if (!best) {
      rc = -4;
      goto done;
    }
    size_t want = len + 24u+bn;
    if (want > capacity) {
      size_t next = capacity > limit / 2u ? limit : capacity * 2u;
      if (next < want)next = want;
      uint8_t *np = (uint8_t*)realloc(p, next);
      if (!np) {
        rc = -2;
        goto done;
      }
      p = np;
      capacity = next;
    }
    memcpy(p + len, "ANMF", 4);
    cats_vpx__le(p + len + 4, 16u+bn, 4);
    uint8_t *hd = p + len + 8;
    memset(hd, 0, 16);
    cats_vpx__le(hd, selected.x / 2u, 3);
    cats_vpx__le(hd + 3, selected.y / 2u, 3);
    cats_vpx__le(hd + 6, selected.w - 1u, 3);
    cats_vpx__le(hd + 9, selected.h - 1u, 3);
    cats_vpx__le(hd + 12, duration_ms[i], 3);
    hd[15] = 2;
    memcpy(hd + 16, best, bn);
    free(best);
    best = NULL;
    len = want;
    if (selected.w == full.w && selected.h == full.h) {
      free(canvas);
      canvas = bestrec;
      bestrec = NULL;
      st.full_frames++;
    } else {
      cats_vpx__webp_commit_v1735(canvas, c->width, c->height, bestrec, selected);
      free(bestrec);
      bestrec = NULL;
      st.cropped_frames++;
    }
    size_t pixels = (size_t)selected.w * selected.h;
    if (st.base.yuv_sse > UINT64_MAX - bs.yuv_sse || st.base.trials > SIZE_MAX - bs.trials || st.encoded_pixels > SIZE_MAX - pixels) {
      rc = -2;
      goto done;
    }
    st.encoded_pixels += pixels;
    any |= (unsigned)bs.alpha_frames;
    st.base.frames++;
    st.base.alpha_frames += bs.alpha_frames;
    st.base.compressed_alpha_frames += bs.compressed_alpha_frames;
    st.base.alpha_payload_bytes += bs.alpha_payload_bytes;
    st.base.vp8_payload_bytes += bs.vp8_payload_bytes;
    st.base.trials += bs.trials;
    st.base.yuv_sse += bs.yuv_sse;
    if (bs.min_q < st.base.min_q)st.base.min_q = bs.min_q;
    if (bs.max_q > st.base.max_q)st.base.max_q = bs.max_q;
  }
  cats_vpx__webp_riff_v1734(p, len);
  cats_vpx__webp_vp8x_v1734(p + 12, c->width, c->height, 2u | (any ? 0x10u : 0));
  {
    uint8_t anim[6] = {background_rgba[2], background_rgba[1], background_rgba[0], background_rgba[3], 0, 0};
    cats_vpx__le(anim + 4, loop, 2);
    cats_vpx__webp_chunk_v1734(p + 30, "ANIM", anim, 6);
  }
  st.base.bytes = len;
  *out = p;
  *bytes = len;
  if (stats) * stats = st;
  p = NULL;
  rc = 0;
done: free(p);
  free(target);
  free(canvas);
  free(best);
  free(bestrec);
  return rc;
}

/* WebP VP8L implementation moved intact from cats_webp.h in v1737. */
#define CATS_WEBP_MAX_PIXELS 16777216u
#define CATS_WEBP_MAX_SYMBOLS 2328u
typedef struct {
  unsigned width, height, has_alpha;
} cats_webp_info;
typedef struct {
  uint8_t *p;
  size_t cap, pos;
  int bad;
} cats_webp_bw;
typedef struct {
  const uint8_t *p;
  size_t cap, pos;
  int bad;
} cats_webp_br;
static inline void cats_webp_put(cats_webp_bw *b, unsigned v, unsigned n)
{
  if (b->bad || n > 24u || b->pos > SIZE_MAX - n) {
    b->bad = 1;
    return;
  }
  for (unsigned k = 0; k < n; k++, b->pos++)if (b->p) {
      size_t at = b->pos / 8u;
      if (at >= b->cap) {
        b->bad = 1;
        return;
      }
      b->p[at] |= (uint8_t)(((v >> k) & 1u) << (b->pos % 8u));
    }
}
static inline unsigned cats_webp_get(cats_webp_br *b, unsigned n)
{
  unsigned v = 0;
  if (b->bad || n > 24u || b->pos > SIZE_MAX - n) {
    b->bad = 1;
    return 0;
  }
  for (unsigned k = 0; k < n; k++, b->pos++) {
    size_t at = b->pos / 8u;
    if (at >= b->cap) {
      b->bad = 1;
      return 0;
    }
    v |= ((unsigned)(b->p[at] >> (b->pos % 8u)) & 1u) << k;
  }
  return v;
}
static inline unsigned cats_webp_reverse(unsigned v, unsigned n)
{
  unsigned r = 0;
  for (unsigned k = 0; k < n; k++) {
    r = (r << 1u) | (v & 1u);
    v >>= 1u;
  }
  return r;
}
typedef struct {
  uint8_t len[CATS_WEBP_MAX_SYMBOLS];
  uint16_t code[CATS_WEBP_MAX_SYMBOLS], sorted[CATS_WEBP_MAX_SYMBOLS], first[16], count[16], index[16];
  unsigned n, single, max;
} cats_webp_huff;
/* Canonical tree validation: reject oversubscribed or incomplete trees. */
static inline int cats_webp_huff_init(cats_webp_huff *h, unsigned n)
{
  unsigned used = 0, code = 0, off = 0;
  int remain = 1;
  h->n = n;
  h->single = CATS_WEBP_MAX_SYMBOLS;
  h->max = 0;
  memset(h->count, 0, sizeof(h->count));
  for (unsigned i = 0; i < n; i++) {
    unsigned l = h->len[i];
    if (l > 15u)return -1;
    if (l) {
      h->count[l]++;
      used++;
      h->single = i;
      if (l > h->max)h->max = l;
    }
  }
  if (!used)return -1;
  if (used == 1u) {
    if (h->len[h->single] != 1u)return -1;
    h->code[h->single] = 0;
    return 0;
  }
  h->single = CATS_WEBP_MAX_SYMBOLS;
  for (unsigned l = 1; l <= 15; l++) {
    remain = remain * 2 - h->count[l];
    if (remain < 0)return -1;
    code = (code + h->count[l - 1u]) << 1u;
    h->first[l] = (uint16_t)code;
    h->index[l] = (uint16_t)off;
    off += h->count[l];
  }
  if (remain)return -1;
  for (unsigned l = 1; l <= 15; l++) {
    unsigned j = 0;
    for (unsigned i = 0; i < n; i++)if (h->len[i] == l) {
        h->sorted[h->index[l] + j] = (uint16_t)i;
        h->code[i] = (uint16_t)cats_webp_reverse(h->first[l] + j, l);
        j++;
      }
  }
  return 0;
}
/* Deterministic Huffman merging; balanced complete fallback when too deep. */
static inline int cats_webp_huff_build(cats_webp_huff *h, const uint32_t *freq, unsigned n, unsigned maxlen)
{
  uint64_t weights[2u * CATS_WEBP_MAX_SYMBOLS] = {0};
  int parent[2u * CATS_WEBP_MAX_SYMBOLS];
  unsigned ids[CATS_WEBP_MAX_SYMBOLS], used = 0, nodes = n;
  memset(h, 0, sizeof(*h));
  for (unsigned i = 0; i < (2u * CATS_WEBP_MAX_SYMBOLS); i++)parent[i] = -1;
  for (unsigned i = 0; i < n; i++)if (freq[i]) {
      weights[i] = freq[i];
      ids[used++] = i;
    }
  if (!used) {
    h->len[0] = 1;
    return cats_webp_huff_init(h, n);
  }
  if (used == 1u) {
    h->len[ids[0]] = 1;
    return cats_webp_huff_init(h, n);
  }
  for (unsigned k = 1; k < used; k++) {
    unsigned a = (2u * CATS_WEBP_MAX_SYMBOLS), b = (2u * CATS_WEBP_MAX_SYMBOLS);
    for (unsigned j = 0; j < nodes; j++)if (weights[j] && parent[j] < 0) {
        if (a == (2u * CATS_WEBP_MAX_SYMBOLS) || weights[j] < weights[a]) {
          b = a;
          a = j;
        } else if (b == (2u * CATS_WEBP_MAX_SYMBOLS) || weights[j] < weights[b])b = j;
      }
    if (b == (2u * CATS_WEBP_MAX_SYMBOLS))return -1;
    parent[a] = parent[b] = (int)nodes;
    weights[nodes++] = weights[a] + weights[b];
  }
  unsigned deepest = 0;
  for (unsigned k = 0; k < used; k++) {
    unsigned l = 0, j = ids[k];
    while (parent[j] >= 0) {
      l++;
      j = (unsigned)parent[j];
    }
    h->len[ids[k]] = (uint8_t)l;
    if (l > deepest)deepest = l;
  }
  if (deepest > maxlen) {
    /* A complete two-length tree, short codes assigned to most common symbols. */
    unsigned l = 0;
    while ((1u << (l + 1u)) <= used)l++;
    unsigned shortn = (1u << (l + 1u)) - used;
    if (l + 1u > maxlen && shortn != used)return -1;
    for (unsigned i = 0; i < used; i++)for (unsigned j = i + 1; j < used; j++)if (freq[ids[j]] > freq[ids[i]]) {
          unsigned t = ids[i];
          ids[i] = ids[j];
          ids[j] = t;
        }
    for (unsigned i = 0; i < used; i++)h->len[ids[i]] = (uint8_t)(l + (i >= shortn));
  }
  return cats_webp_huff_init(h, n);
}
static inline void cats_webp_huff_put(cats_webp_bw *b, const cats_webp_huff *h, unsigned s)
{
  if (s >= h->n || !h->len[s]) {
    b->bad = 1;
    return;
  }
  if (h->single == CATS_WEBP_MAX_SYMBOLS)cats_webp_put(b, h->code[s], h->len[s]);
}
static inline unsigned cats_webp_huff_get(cats_webp_br *b, const cats_webp_huff *h)
{
  if (h->single != CATS_WEBP_MAX_SYMBOLS)return h->single;
  unsigned code = 0;
  for (unsigned l = 1; l <= h->max; l++) {
    code = (code << 1u) | cats_webp_get(b, 1);
    if (b->bad)return 0;
    if (code >= h->first[l] && code - h->first[l] < h->count[l])return h->sorted[h->index[l] + code - h->first[l]];
  }
  b->bad = 1;
  return 0;
}
static const uint8_t cats_webp_cl_order[19] = {17, 18, 0, 1, 2, 3, 4, 5, 16, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
static inline int cats_webp_tree_put(cats_webp_bw *b, const cats_webp_huff *h)
{
  unsigned ids[2] = {0}, n = 0;
  for (unsigned i = 0; i < h->n; i++)if (h->len[i]) {
      if (n < 2u)ids[n] = i;
      n++;
    }
  if (n <= 2u && ids[n - 1u] < 256u) {
    cats_webp_put(b, 1, 1);
    cats_webp_put(b, n - 1u, 1);
    cats_webp_put(b, ids[0] > 1u, 1);
    cats_webp_put(b, ids[0], ids[0] > 1u ? 8u : 1u);
    if (n == 2u)cats_webp_put(b, ids[1], 8);
    return b->bad ? -1 : 0;
  }
  /* Code-length alphabet, with zero-run compression. */
  uint8_t sym[CATS_WEBP_MAX_SYMBOLS], extra[CATS_WEBP_MAX_SYMBOLS];
  uint32_t freq[19] = {0};
  unsigned nt = 0;
  for (unsigned i = 0; i < h->n;) {
    unsigned s = h->len[i], run = 1;
    while (i + run < h->n && h->len[i + run] == s)run++;
    if (!s && run >= 11u) {
      unsigned k = run > 138u ? 138u : run;
      sym[nt] = 18;
      extra[nt++] = (uint8_t)(k - 11u);
      freq[18]++;
      i += k;
    } else if (!s && run >= 3u) {
      unsigned k = run > 10u ? 10u : run;
      sym[nt] = 17;
      extra[nt++] = (uint8_t)(k - 3u);
      freq[17]++;
      i += k;
    } else {
      sym[nt] = s;
      extra[nt++] = 0;
      freq[s]++;
      i++;
    }
  }
  cats_webp_huff cl;
  if (cats_webp_huff_build(&cl, freq, 19, 7))return -1;
  unsigned nc = 19;
  while (nc > 4u && !cl.len[cats_webp_cl_order[nc - 1u]])nc--;
  cats_webp_put(b, 0, 1);
  cats_webp_put(b, nc - 4u, 4);
  for (unsigned j = 0; j < nc; j++)cats_webp_put(b, cl.len[cats_webp_cl_order[j]], 3);
  cats_webp_put(b, 0, 1); /* full alphabet */
  for (unsigned j = 0; j < nt; j++) {
    cats_webp_huff_put(b, &cl, sym[j]);
    if (sym[j] >= 17u)cats_webp_put(b, extra[j], sym[j] == 17u ? 3u : 7u);
  }
  return b->bad ? -1 : 0;
}
static inline int cats_webp_tree_get(cats_webp_br *b, cats_webp_huff *h, unsigned n)
{
  memset(h, 0, sizeof(*h));
  if (cats_webp_get(b, 1)) {
    unsigned count = 1u+cats_webp_get(b, 1), wide = cats_webp_get(b, 1), s = cats_webp_get(b, wide ? 8u : 1u);
    if (s >= n)return -1;
    h->len[s] = 1;
    if (count == 2u) {
      unsigned t = cats_webp_get(b, 8);
      if (t >= n || t == s)return -1;
      h->len[t] = 1;
    }
  } else {
    cats_webp_huff cl;
    memset(&cl, 0, sizeof(cl));
    unsigned nc = 4u+cats_webp_get(b, 4);
    for (unsigned j = 0; j < nc; j++)cl.len[cats_webp_cl_order[j]] = (uint8_t)cats_webp_get(b, 3);
    if (b->bad || cats_webp_huff_init(&cl, 19))return -1;
    unsigned max = n;
    if (cats_webp_get(b, 1)) {
      unsigned nb = 2u+2u * cats_webp_get(b, 3);
      max = 2u+cats_webp_get(b, nb);
      if (max > n)return -1;
    }
    unsigned i = 0, prev = 8, read = 0;
    while (i < n && read < max) {
      read++;
      unsigned s = cats_webp_huff_get(b, &cl);
      if (b->bad)return -1;
      if (s < 16u) {
        h->len[i++] = (uint8_t)s;
        if (s)prev = s;
      } else {
        unsigned k = s == 16u ? 3u+cats_webp_get(b, 2) : s == 17u ? 3u+cats_webp_get(b, 3) : 11u+cats_webp_get(b, 7);
        if (b->bad || k > n - i)return -1;
        while (k--)h->len[i++] = (uint8_t)(s == 16u ? prev : 0u);
      }
    }
  }
  return b->bad ? -1 : cats_webp_huff_init(h, n);
}
static inline unsigned cats_webp_prefix(unsigned value, unsigned *extra, unsigned *bits)
{
  if (value <= 4u) {
    *extra = *bits = 0;
    return value - 1u;
  }
  for (unsigned p = 4u; p < 40u; p++) {
    unsigned b = (p - 2u) / 2u, base = ((2u+(p & 1u)) << b) +1u;
    if (value >= base && value - base < (1u << b)) {
      *extra = value - base;
      *bits = b;
      return p;
    }
  }
  *extra = *bits = 0;
  return 40u;
}
static inline unsigned cats_webp_prefix_get(cats_webp_br *b, unsigned p)
{
  if (p < 4u)return p + 1u;
  unsigned n = (p - 2u) / 2u;
  return ((2u+(p & 1u)) << n) +1u+cats_webp_get(b, n);
}
static inline uint32_t cats_webp_pixel(const uint8_t *src, size_t stride, unsigned w, unsigned ch, size_t i)
{
  const uint8_t *p = src + (i / w) * stride + (i % w) * ch;
  return ((uint32_t)(ch == 4u ? p[3] : 255u) << 24) | ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
}
/* Greedy repeated-pixel or preceding-row copy, at most 4096 pixels. */
/* RFC 9649 section 3.5.2.2: two-dimensional backward-distance mapping. */
static const int8_t cats_webp_dist_xy_v1133[120][2] = {
  {0, 1}, {1, 0}, {1, 1}, {-1, 1}, {0, 2}, {2, 0}, {1, 2}, {-1, 2}, {2, 1}, {-2, 1}, {2, 2}, {-2, 2}, {0, 3}, {3, 0},
  {1, 3}, {-1, 3}, {3, 1}, {-3, 1}, {2, 3}, {-2, 3}, {3, 2}, {-3, 2}, {0, 4}, {4, 0}, {1, 4}, {-1, 4}, {4, 1}, {-4, 1},
  {3, 3}, {-3, 3}, {2, 4}, {-2, 4}, {4, 2}, {-4, 2}, {0, 5}, {3, 4}, {-3, 4}, {4, 3}, {-4, 3}, {5, 0}, {1, 5}, {-1, 5},
  {5, 1}, {-5, 1}, {2, 5}, {-2, 5}, {5, 2}, {-5, 2}, {4, 4}, {-4, 4}, {3, 5}, {-3, 5}, {5, 3}, {-5, 3}, {0, 6}, {6, 0},
  {1, 6}, {-1, 6}, {6, 1}, {-6, 1}, {2, 6}, {-2, 6}, {6, 2}, {-6, 2}, {4, 5}, {-4, 5}, {5, 4}, {-5, 4}, {3, 6}, {-3, 6},
  {6, 3}, {-6, 3}, {0, 7}, {7, 0}, {1, 7}, {-1, 7}, {5, 5}, {-5, 5}, {7, 1}, {-7, 1}, {4, 6}, {-4, 6}, {6, 4}, {-6, 4},
  {2, 7}, {-2, 7}, {7, 2}, {-7, 2}, {3, 7}, {-3, 7}, {7, 3}, {-7, 3}, {5, 6}, {-5, 6}, {6, 5}, {-6, 5}, {8, 0}, {4, 7},
  {-4, 7}, {7, 4}, {-7, 4}, {8, 1}, {8, 2}, {6, 6}, {-6, 6}, {8, 3}, {5, 7}, {-5, 7}, {7, 5}, {-7, 5}, {8, 4}, {6, 7},
  {-6, 7}, {7, 6}, {-7, 6}, {8, 5}, {7, 7}, {-7, 7}, {8, 6}, {8, 7}
};
static inline unsigned cats_webp_distance_v1133(unsigned code, unsigned w)
{
  if (code > 120u)return code - 120u;
  if (!code)return 0u;
  int d = cats_webp_dist_xy_v1133[code - 1u][0] + (int)w * cats_webp_dist_xy_v1133[code - 1u][1];
  return d > 0 ? (unsigned)d : 1u;
}
static inline unsigned cats_webp_distance_code_v1133(unsigned d, unsigned w)
{
  if (d <= 7u * w + 8u)for (unsigned k = 1; k <= 120u; k++)if (cats_webp_distance_v1133(k, w) == d)return k;
  return d + 120u;
}
static inline unsigned cats_webp_match(const uint8_t *src, size_t stride, unsigned w, unsigned ch, size_t i, size_t n, unsigned *dist)
{
  unsigned best = 0;
  *dist = 0;
  for (unsigned k = 0; k < 2u; k++) {
    unsigned d = k ? w : 1u;
    if (i < d || (k && w == 1u))continue;
    unsigned run = 0;
    while (run < 4096u && i + run < n && cats_webp_pixel(src, stride, w, ch, i + run) == cats_webp_pixel(src, stride, w, ch, i + run - d))run++;
    if (run > best) {
      best = run;
      *dist = k ? 1u : 2u;
    }
  }
  return best >= 3u ? best : 0u;
}
static inline unsigned cats_webp_component(uint32_t p, unsigned c, unsigned green)
{
  unsigned g = (p >> 8) & 255u;
  return c == 0u ? g : c == 1u ? (((p >> 16) & 255u) - (green ? g : 0u)) & 255u : c == 2u ? ((p & 255u) - (green ? g : 0u)) & 255u : p >> 24;
}
static inline unsigned cats_webp_hash3_v1132(const uint8_t *src, size_t stride, unsigned w, unsigned ch, size_t i)
{
  uint32_t a = cats_webp_pixel(src, stride, w, ch, i), b = cats_webp_pixel(src, stride, w, ch, i + 1u), c = cats_webp_pixel(src, stride, w, ch, i + 2u);
  return (unsigned)((a * 0x1e35a7bdu+b * 0x9e3779b1u+c * 0x85ebca6bu) >> 16u);
}
static inline unsigned cats_webp_match_hash_v1132(const uint8_t *src, size_t stride, unsigned w, unsigned ch, size_t i, size_t n, unsigned *dist, uint32_t *table)
{
  unsigned best = cats_webp_match(src, stride, w, ch, i, n, dist);
  if (table && n - i >= 3u) {
    uint32_t old = table[cats_webp_hash3_v1132(src, stride, w, ch, i)];
    if (old && i >= old && i - (old - 1u) <= 1048456u) {
      unsigned d = (unsigned)(i - (old - 1u)), run = 0;
      while (run < 4096u && run < n - i && cats_webp_pixel(src, stride, w, ch, i + run) == cats_webp_pixel(src, stride, w, ch, i + run - d))run++;
      if (run > best && run >= 3u) {
        best = run;
        *dist = d == 1u ? 2u : d == w ? 1u : d + 120u;
      }
    }
  }
  if (table) {
    size_t end = i + (best ? best : 1u);
    for (size_t j = i; j < end && n - j >= 3u; j++)table[cats_webp_hash3_v1132(src, stride, w, ch, j)] = (uint32_t)(j + 1u);
  }
  return best;
}
static inline uint32_t cats_webp_cache_pixel_v1133(uint32_t px, unsigned green)
{
  return (px & 0xff00ff00u) | ((uint32_t)cats_webp_component(px, 1u, green) << 16u) | cats_webp_component(px, 2u, green);
}
static inline unsigned cats_webp_cache_index_v1133(uint32_t px, unsigned bits)
{
  return (unsigned)((uint32_t)(0x1e35a7bdu * px) >> (32u-bits));
}
static inline int cats_webp_encode_stream_v1134(const uint8_t *src, size_t stride, unsigned w, unsigned h, unsigned ch, unsigned alpha, unsigned green, unsigned lz, cats_webp_bw *b, uint32_t *table, unsigned cache_bits, unsigned near_dist, unsigned stream)
{
  size_t n = (size_t)w * h;
  uint32_t freq[5][CATS_WEBP_MAX_SYMBOLS] = {{0}}, cache[2048] = {0};
  cats_webp_huff tree[5];
  unsigned gn = 280u+(cache_bits ? (1u << cache_bits) : 0u);
  if (table)memset(table, 0, 65536u * sizeof(*table));
  for (size_t i = 0; i < n;) {
    unsigned dist = 0, run = lz ? cats_webp_match_hash_v1132(src, stride, w, ch, i, n, &dist, table) : 0;
    if (run) {
      unsigned ex, nb, p = cats_webp_prefix(run, &ex, &nb);
      if (near_dist)dist = cats_webp_distance_code_v1133(cats_webp_distance_v1133(dist, w), w);
      freq[0][256u+p]++;
      freq[4][cats_webp_prefix(dist, &ex, &nb)]++;
    } else {
      uint32_t px = cats_webp_pixel(src, stride, w, ch, i);
      unsigned hit = 0;
      if (cache_bits) {
        uint32_t cp = cats_webp_cache_pixel_v1133(px, green);
        unsigned ci = cats_webp_cache_index_v1133(cp, cache_bits);
        if (cache[ci] == cp) {
          freq[0][280u+ci]++;
          hit = 1;
        }
      }
      if (!hit)for (unsigned c = 0; c < 4u; c++)freq[c][cats_webp_component(px, c, green)]++;
    }
    unsigned step = run ? run : 1u;
    if (cache_bits)for (unsigned k = 0; k < step; k++) {
        uint32_t cp = cats_webp_cache_pixel_v1133(cats_webp_pixel(src, stride, w, ch, i + k), green);
        cache[cats_webp_cache_index_v1133(cp, cache_bits)] = cp;
      }
    i += step;
  }
  for (unsigned c = 0; c < 5u; c++)if (cats_webp_huff_build(&tree[c], freq[c], c == 0u ? gn : c == 4u ? 40u : 256u, 15u))return -1;
  if (!stream) {
    cats_webp_put(b, 0x2f, 8);
    cats_webp_put(b, w - 1u, 14);
    cats_webp_put(b, h - 1u, 14);
    cats_webp_put(b, alpha, 1);
    cats_webp_put(b, 0, 3);
    if (green) {
      cats_webp_put(b, 1, 1);
      cats_webp_put(b, 2, 2);
    }
    cats_webp_put(b, 0, 1);
  }
  cats_webp_put(b, cache_bits != 0u, 1);
  if (cache_bits)cats_webp_put(b, cache_bits, 4);
  if (stream != 2u)cats_webp_put(b, 0, 1);
  for (unsigned c = 0; c < 5u; c++)if (cats_webp_tree_put(b, &tree[c]))return -1;
  if (table)memset(table, 0, 65536u * sizeof(*table));
  memset(cache, 0, sizeof(cache));
  for (size_t i = 0; i < n;) {
    unsigned dist = 0, run = lz ? cats_webp_match_hash_v1132(src, stride, w, ch, i, n, &dist, table) : 0;
    if (run) {
      unsigned ex, nb, p = cats_webp_prefix(run, &ex, &nb);
      if (near_dist)dist = cats_webp_distance_code_v1133(cats_webp_distance_v1133(dist, w), w);
      cats_webp_huff_put(b, &tree[0], 256u+p);
      cats_webp_put(b, ex, nb);
      p = cats_webp_prefix(dist, &ex, &nb);
      cats_webp_huff_put(b, &tree[4], p);
      cats_webp_put(b, ex, nb);
    } else {
      uint32_t px = cats_webp_pixel(src, stride, w, ch, i);
      unsigned hit = 0;
      if (cache_bits) {
        uint32_t cp = cats_webp_cache_pixel_v1133(px, green);
        unsigned ci = cats_webp_cache_index_v1133(cp, cache_bits);
        if (cache[ci] == cp) {
          cats_webp_huff_put(b, &tree[0], 280u+ci);
          hit = 1;
        }
      }
      if (!hit)for (unsigned c = 0; c < 4u; c++)cats_webp_huff_put(b, &tree[c], cats_webp_component(px, c, green));
    }
    unsigned step = run ? run : 1u;
    if (cache_bits)for (unsigned k = 0; k < step; k++) {
        uint32_t cp = cats_webp_cache_pixel_v1133(cats_webp_pixel(src, stride, w, ch, i + k), green);
        cache[cats_webp_cache_index_v1133(cp, cache_bits)] = cp;
      }
    i += step;
  }
  return b->bad ? -1 : 0;
}
static inline int cats_webp_encode_pass_v1133(const uint8_t *src, size_t stride, unsigned w, unsigned h, unsigned ch, unsigned alpha, unsigned green, unsigned lz, cats_webp_bw *b, uint32_t *table, unsigned cache_bits, unsigned near_dist)
{
  return cats_webp_encode_stream_v1134(src, stride, w, h, ch, alpha, green, lz, b, table, cache_bits, near_dist, 0u);
}
static inline int cats_webp_encode_pass(const uint8_t *src, size_t stride, unsigned w, unsigned h, unsigned ch, unsigned alpha, unsigned green, unsigned lz, cats_webp_bw *b, uint32_t *table)
{
  return cats_webp_encode_pass_v1133(src, stride, w, h, ch, alpha, green, lz, b, table, 0u, 0u);
}
static inline void cats_webp_le32(uint8_t *p, uint32_t n)
{
  for (unsigned i = 0; i < 4u; i++)p[i] = (uint8_t)(n >> (8u * i));
}
static inline uint32_t cats_webp_read32(const uint8_t *p)
{
  return (uint32_t)p[0] | (uint32_t)p[1] << 8u | (uint32_t)p[2] << 16u | (uint32_t)p[3] << 24u;
}
/* Standard color indexing: delta palette and packed green indices. */
static inline unsigned cats_webp_palette_v1134(const uint8_t *src, size_t stride, unsigned w, unsigned h, unsigned ch, uint8_t pal[1024], uint8_t **packed, unsigned *pw)
{
  uint32_t keys[512] = {0};
  unsigned ids[512] = {0}, count = 0;
  size_t n = (size_t)w * h;
  *packed = NULL;
  uint8_t *idx = (uint8_t*)malloc(n);
  if (!idx)return 0;
  for (size_t i = 0; i < n; i++) {
    uint32_t px = cats_webp_pixel(src, stride, w, ch, i);
    unsigned k = (px * 0x1e35a7bdu) >> 23u;
    while (ids[k] && keys[k] != px)k = (k + 1u) & 511u;
    if (!ids[k]) {
      if (count == 256u) {
        free(idx);
        return 0;
      }
      keys[k] = px;
      ids[k] = ++count;
      uint8_t *v = pal + 4u * (count - 1u);
      v[0] = (uint8_t)(px >> 16u);
      v[1] = (uint8_t)(px >> 8u);
      v[2] = (uint8_t)px;
      v[3] = (uint8_t)(px >> 24u);
    }
    idx[i] = (uint8_t)(ids[k] - 1u);
  }
  unsigned shift = count <= 2u ? 3u : count <= 4u ? 2u:count<=16u ? 1u : 0u, pack = 1u << shift, bits = 8u>>shift;
  *pw = (w + pack - 1u) / pack;
  *packed = (uint8_t*)calloc((size_t) * pw * h, 4u);
  if (!*packed) {
    free(idx);
    return 0;
  }
  for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++) {
      uint8_t *v = *packed + 4u * ((size_t)y * (*pw) + x / pack);
      v[1] |= (uint8_t)(idx[(size_t)y * w + x] << ((x % pack) * bits));
      v[3] = 255u;
    }
  for (unsigned i = count - 1u; i; i--)for (unsigned c = 0; c < 4u; c++)pal[4u * i + c] = (uint8_t)(pal[4u * i + c] - pal[4u * (i - 1u) + c]);
  free(idx);
  return count;
}
static inline int cats_webp_palette_pass_v1134(const uint8_t *pal, unsigned count, const uint8_t *packed, unsigned pw, unsigned w, unsigned h, unsigned alpha, unsigned mode, cats_webp_bw *b, uint32_t *table)
{
  cats_webp_put(b, 0x2f, 8);
  cats_webp_put(b, w - 1u, 14);
  cats_webp_put(b, h - 1u, 14);
  cats_webp_put(b, alpha, 1);
  cats_webp_put(b, 0, 3);
  cats_webp_put(b, 1, 1);
  cats_webp_put(b, 3, 2);
  cats_webp_put(b, count - 1u, 8);
  if (cats_webp_encode_stream_v1134(pal, count * 4u, count, 1u, 4u, 1u, 0u, 0u, b, NULL, 0u, 0u, 2u))return -1;
  cats_webp_put(b, 0, 1);
  return cats_webp_encode_stream_v1134(packed, pw * 4u, pw, h, 4u, 0u, 0u, mode != 0u, b, mode ? table : NULL, mode == 2u ? 4u : 0u, 1u, 1u);
}
/* v1135: all fourteen VP8L predictors and special border rules. */
static inline unsigned cats_webp_avg_v1135(unsigned a, unsigned b)
{
  return (a + b) / 2u;
}
static inline uint8_t cats_webp_clamp_v1135(int a)
{
  return (uint8_t)(a < 0 ? 0 : a > 255 ? 255 : a);
}
static inline void cats_webp_predict_v1135(const uint8_t *p, unsigned w, unsigned x, unsigned y, unsigned mode, uint8_t out[4])
{
  if (!x && !y) {
    out[0] = out[1] = out[2] = 0;
    out[3] = 255;
    return;
  }
  const uint8_t *v = p + 4u * ((size_t)y * w + x);
  if (!y) {
    memcpy(out, v - 4, 4);
    return;
  }
  if (!x) {
    memcpy(out, v - 4u * w, 4);
    return;
  }
  const uint8_t *l = v - 4,*t = v - 4u * w,*tl = t - 4,*tr = x + 1u < w ? t + 4 : p + 4u * (size_t)y * w;
  if (mode == 11u) {
    int pl = 0, pt = 0;
    for (unsigned c = 0; c < 4; c++) {
      pl += abs((int)t[c] - tl[c]);
      pt += abs((int)l[c] - tl[c]);
    }
    memcpy(out, pl < pt ? l : t, 4);
    return;
  }
  for (unsigned c = 0; c < 4; c++) {
    unsigned a = l[c], b = t[c], d = tl[c], e = tr[c], m = cats_webp_avg_v1135(a, b);
    switch (mode) {
    case 0:
      out[c] = c == 3u ? 255u : 0u;
      break;
    case 1:
      out[c] = (uint8_t)a;
      break;
    case 2:
      out[c] = (uint8_t)b;
      break;
    case 3:
      out[c] = (uint8_t)e;
      break;
    case 4:
      out[c] = (uint8_t)d;
      break;
    case 5:
      out[c] = (uint8_t)cats_webp_avg_v1135(cats_webp_avg_v1135(a, e), b);
      break;
    case 6:
      out[c] = (uint8_t)cats_webp_avg_v1135(a, d);
      break;
    case 7:
      out[c] = (uint8_t)m;
      break;
    case 8:
      out[c] = (uint8_t)cats_webp_avg_v1135(d, b);
      break;
    case 9:
      out[c] = (uint8_t)cats_webp_avg_v1135(b, e);
      break;
    case 10:
      out[c] = (uint8_t)cats_webp_avg_v1135(cats_webp_avg_v1135(a, d), cats_webp_avg_v1135(b, e));
      break;
    case 12:
      out[c] = cats_webp_clamp_v1135((int)a + (int)b - (int)d);
      break;
    default:
      out[c] = cats_webp_clamp_v1135((int)m + ((int)m - (int)d) / 2);
      break;
    }
  }
}
static inline void cats_webp_prediction_prepare_v1135(const uint8_t *src, size_t stride, unsigned w, unsigned h, unsigned ch, unsigned green, unsigned bits, unsigned fixed, uint8_t *original, uint8_t *res, uint8_t *map)
{
  unsigned block = 1u << bits, mw = (w + block - 1u) / block, mh = (h + block - 1u) / block;
  for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++) {
      const uint8_t *v = src + (size_t)y * stride + x * ch;
      uint8_t *d = original + 4u * ((size_t)y * w + x);
      d[0] = (uint8_t)(v[0] - (green ? v[1] : 0));
      d[1] = v[1];
      d[2] = (uint8_t)(v[2] - (green ? v[1] : 0));
      d[3] = ch == 4u ? v[3] : 255u;
    }
  for (unsigned by = 0; by < mh; by++)for (unsigned bx = 0; bx < mw; bx++) {
      unsigned x0 = bx * block, y0 = by * block, xe = x0 + block < w ? x0 + block : w, ye = y0 + block < h ? y0 + block : h, best = fixed;
      uint64_t score = UINT64_MAX;
      if (fixed == 14u)for (unsigned mode = 0; mode < 14u; mode++) {
          uint64_t cost = 0;
          for (unsigned y = y0; y < ye; y++)for (unsigned x = x0; x < xe; x++) {
              uint8_t pred[4];
              cats_webp_predict_v1135(original, w, x, y, mode, pred);
              const uint8_t *v = original + 4u * ((size_t)y * w + x);
              for (unsigned c = 0; c < 4; c++) {
                unsigned e = (uint8_t)(v[c] - pred[c]);
                if (e > 128u)e = 256u-e;
                if (e) {
                  cost += 2u;
                  while (e) {
                    cost++;
                    e >>= 1u;
                  }
                }
              }
            }
          if (cost < score) {
            score = cost;
            best = mode;
          }
        }
      uint8_t *m = map + 4u * ((size_t)by * mw + bx);
      m[0] = m[2] = 0;
      m[1] = (uint8_t)best;
      m[3] = 255;
      for (unsigned y = y0; y < ye; y++)for (unsigned x = x0; x < xe; x++) {
          uint8_t pred[4];
          cats_webp_predict_v1135(original, w, x, y, best, pred);
          size_t i = 4u * ((size_t)y * w + x);
          for (unsigned c = 0; c < 4; c++)res[i + c] = (uint8_t)(original[i + c] - pred[c]);
        }
    }
}
static inline int cats_webp_prediction_pass_v1135(const uint8_t *res, const uint8_t *map, unsigned w, unsigned h, unsigned alpha, unsigned green, unsigned bits, cats_webp_bw *b, uint32_t *table)
{
  unsigned block = 1u << bits, mw = (w + block - 1u) / block, mh = (h + block - 1u) / block;
  cats_webp_put(b, 0x2f, 8);
  cats_webp_put(b, w - 1u, 14);
  cats_webp_put(b, h - 1u, 14);
  cats_webp_put(b, alpha, 1);
  cats_webp_put(b, 0, 3);
  if (green) {
    cats_webp_put(b, 1, 1);
    cats_webp_put(b, 2, 2);
  }
  cats_webp_put(b, 1, 1);
  cats_webp_put(b, 0, 2);
  cats_webp_put(b, bits - 2u, 3);
  if (cats_webp_encode_stream_v1134(map, 4u * mw, mw, mh, 4u, 0u, 0u, 0u, b, NULL, 0u, 0u, 2u))return -1;
  cats_webp_put(b, 0, 1);
  return cats_webp_encode_stream_v1134(res, 4u * w, w, h, 4u, alpha, 0u, table != NULL, b, table, 0u, 1u, 1u);
}
/* VP8L standard color transform; independently choose G->R, G->B, R->B per tile. */
static inline int cats_webp_signed_v1136(unsigned v)
{
  return v < 128u ? (int)v : (int)v - 256;
}
static inline int cats_webp_delta_v1136(int a, int b)
{
  int d = a * b;
  return d >= 0 ? d / 32 : -((-d + 31) / 32);
}
static inline unsigned cats_webp_cost_v1136(unsigned v)
{
  v &= 255u;
  if (v > 128u)v = 256u-v;
  unsigned c = 0;
  while (v) {
    c++;
    v >>= 1u;
  }
  return c;
}
static inline void cats_webp_color_prepare_v1136(const uint8_t *src, size_t stride, unsigned w, unsigned h, unsigned ch, unsigned bits, uint8_t *res, uint8_t *map)
{
  static const int candidates[] = {0, 16, 32, -16, -32, 8, -8, 24, -24, 48, -48, 64, -64};
  unsigned block = 1u << bits, mw = (w + block - 1u) / block, mh = (h + block - 1u) / block;
  for (unsigned by = 0; by < mh; by++)for (unsigned bx = 0; bx < mw; bx++) {
      unsigned x0 = bx * block, y0 = by * block, xe = x0 + block < w ? x0 + block : w, ye = y0 + block < h ? y0 + block : h;
      int gr = 0, gb = 0, rb = 0;
      for (unsigned step = 0; step < 5; step++) {
        uint64_t best = UINT64_MAX;
        int chosen = 0;
        for (unsigned k = 0; k < sizeof(candidates) / sizeof(*candidates); k++) {
          int a = step % 2u ? candidates[k] : gb, b = step % 2u ? rb : candidates[k];
          uint64_t score = 0;
          for (unsigned y = y0; y < ye; y++)for (unsigned x = x0; x < xe; x++) {
              const uint8_t *v = src + (size_t)y * stride + x * ch;
              int g = cats_webp_signed_v1136(v[1]), r = cats_webp_signed_v1136(v[0]);
              score += cats_webp_cost_v1136((unsigned)(step ? v[2] - cats_webp_delta_v1136(a, g) - cats_webp_delta_v1136(b, r) : v[0] - cats_webp_delta_v1136(candidates[k], g)));
            }
          if (score < best) {
            best = score;
            chosen = candidates[k];
          }
        }
        if (!step)gr = chosen;
        else if (step % 2u)gb = chosen;
        else rb = chosen;
      }
      uint8_t *m = map + 4u * ((size_t)by * mw + bx);
      m[0] = (uint8_t)rb;
      m[1] = (uint8_t)gb;
      m[2] = (uint8_t)gr;
      m[3] = 255u;
      for (unsigned y = y0; y < ye; y++)for (unsigned x = x0; x < xe; x++) {
          const uint8_t *v = src + (size_t)y * stride + x * ch;
          uint8_t *d = res + 4u * ((size_t)y * w + x);
          int g = cats_webp_signed_v1136(v[1]), r = cats_webp_signed_v1136(v[0]);
          d[0] = (uint8_t)(v[0] - cats_webp_delta_v1136(gr, g));
          d[1] = v[1];
          d[2] = (uint8_t)(v[2] - cats_webp_delta_v1136(gb, g) - cats_webp_delta_v1136(rb, r));
          d[3] = ch == 4u ? v[3] : 255u;
        }
    }
}
static inline int cats_webp_color_pass_v1136(const uint8_t *res, const uint8_t *map, unsigned w, unsigned h, unsigned alpha, unsigned bits, cats_webp_bw *b, uint32_t *table, unsigned cache_bits)
{
  unsigned block = 1u << bits, mw = (w + block - 1u) / block, mh = (h + block - 1u) / block;
  cats_webp_put(b, 0x2f, 8);
  cats_webp_put(b, w - 1u, 14);
  cats_webp_put(b, h - 1u, 14);
  cats_webp_put(b, alpha, 1);
  cats_webp_put(b, 0, 3);
  cats_webp_put(b, 1, 1);
  cats_webp_put(b, 1, 2);
  cats_webp_put(b, bits - 2u, 3);
  if (cats_webp_encode_stream_v1134(map, 4u * mw, mw, mh, 4u, 0u, 0u, 0u, b, NULL, 0u, 0u, 2u))return -1;
  cats_webp_put(b, 0, 1);
  return cats_webp_encode_stream_v1134(res, 4u * w, w, h, 4u, alpha, 0u, table != NULL, b, table, cache_bits, 1u, 1u);
}
/* v1137: color decorrelation followed by spatial prediction. Both maps
 * are independent VP8L subimages. Inversion is in reverse transform order. */
static inline int cats_webp_color_prediction_pass_v1137(const uint8_t *res, const uint8_t *map, unsigned w, unsigned h, unsigned alpha, unsigned bits, cats_webp_bw *b, uint32_t *table, unsigned cache_bits)
{
  unsigned block = 1u << bits, mw = (w + block - 1u) / block, mh = (h + block - 1u) / block;
  cats_webp_put(b, 0x2f, 8);
  cats_webp_put(b, w - 1u, 14);
  cats_webp_put(b, h - 1u, 14);
  cats_webp_put(b, alpha, 1);
  cats_webp_put(b, 0, 3);
  cats_webp_put(b, 1, 1);
  cats_webp_put(b, 1, 2);
  cats_webp_put(b, bits - 2u, 3);
  if (cats_webp_encode_stream_v1134(map, 4u * mw, mw, mh, 4u, 0u, 0u, 0u, b, NULL, 0u, 0u, 2u))return -1;
  cats_webp_put(b, 1, 1);
  cats_webp_put(b, 0, 2);
  cats_webp_put(b, bits - 2u, 3);
  if (cats_webp_encode_stream_v1134(map + (size_t)4u * mw * mh, 4u * mw, mw, mh, 4u, 0u, 0u, 0u, b, NULL, 0u, 0u, 2u))return -1;
  cats_webp_put(b, 0, 1);
  return cats_webp_encode_stream_v1134(res, 4u * w, w, h, 4u, alpha, 0u, table != NULL, b, table, cache_bits, 1u, 1u);
}
/* Spatial prefix groups: one group per tile, with optional global LZ77.
 * A copy is coded using the group at its first pixel, per VP8L syntax. */
static inline int cats_webp_groups_cache_stream_v1141(const uint8_t *src, size_t stride, unsigned w, unsigned h, unsigned ch, unsigned alpha, unsigned green, unsigned bits, cats_webp_bw *b, uint32_t *table, unsigned cache_bits, unsigned residual)
{
  if (bits < 5u || bits > 7u || cache_bits > 11u)return -1;
  unsigned mw = (w + (1u << bits)-1u)>>bits, mh=(h+(1u<<bits) -1u) >> bits, groups = mw * mh;
  if (groups < 2u || groups > 32u)return -1;
  uint8_t map[128];
  size_t n = (size_t)w * h;
  uint32_t (*freq)[5][CATS_WEBP_MAX_SYMBOLS] = (uint32_t(*)[5][CATS_WEBP_MAX_SYMBOLS])calloc(groups, sizeof(*freq));
  unsigned gn = 280u+(cache_bits ? (1u << cache_bits) : 0u);
  uint32_t cache[2048];
  cats_webp_huff *trees = (cats_webp_huff*)malloc((size_t)groups * 5u * sizeof(*trees));
  int rc = -1;
  if (!freq || !trees)goto done;
  for (unsigned i = 0; i < groups; i++) {
    map[i * 4u] = map[i * 4u+2u] = 0;
    map[i * 4u+1u] = (uint8_t)i;
    map[i * 4u+3u] = 255;
  }
  for (unsigned pass = 0; pass < 2u; pass++) {
    if (table)memset(table, 0, 65536u * sizeof(*table));
    memset(cache, 0, sizeof(cache));
    for (size_t i = 0; i < n;) {
      unsigned g = (unsigned)((i / w) >> bits) * mw + (unsigned)((i % w) >> bits), dist = 0, run = table ? cats_webp_match_hash_v1132(src, stride, w, ch, i, n, &dist, table) : 0;
      cats_webp_huff *t = trees + 5u * g;
      if (run) {
        unsigned ex, nb, dp, dex, dnb, p = cats_webp_prefix(run, &ex, &nb);
        dist = cats_webp_distance_code_v1133(cats_webp_distance_v1133(dist, w), w);
        dp = cats_webp_prefix(dist, &dex, &dnb);
        if (!pass) {
          freq[g][0][256u+p]++;
          freq[g][4][dp]++;
        } else {
          cats_webp_huff_put(b, &t[0], 256u+p);
          cats_webp_put(b, ex, nb);
          cats_webp_huff_put(b, &t[4], dp);
          cats_webp_put(b, dex, dnb);
        }
      } else {
        uint32_t px = cats_webp_pixel(src, stride, w, ch, i);
        unsigned hit = 0;
        if (cache_bits) {
          uint32_t cp = cats_webp_cache_pixel_v1133(px, green);
          unsigned ci = cats_webp_cache_index_v1133(cp, cache_bits);
          if (cache[ci] == cp) {
            hit = 1;
            if (!pass)freq[g][0][280u+ci]++;
            else cats_webp_huff_put(b, &t[0], 280u+ci);
          }
        }
        if (!hit)for (unsigned c = 0; c < 4u; c++) {
            unsigned v = cats_webp_component(px, c, green);
            if (!pass)freq[g][c][v]++;
            else cats_webp_huff_put(b, &t[c], v);
          }
      }
      unsigned step = run ? run : 1u;
      if (cache_bits)for (unsigned k = 0; k < step; k++) {
          uint32_t cp = cats_webp_cache_pixel_v1133(cats_webp_pixel(src, stride, w, ch, i + k), green);
          cache[cats_webp_cache_index_v1133(cp, cache_bits)] = cp;
        }
      i += step;
    }
    if (!pass) {
      if (!residual) {
        cats_webp_put(b, 0x2f, 8);
        cats_webp_put(b, w - 1u, 14);
        cats_webp_put(b, h - 1u, 14);
        cats_webp_put(b, alpha, 1);
        cats_webp_put(b, 0, 3);
        if (green) {
          cats_webp_put(b, 1, 1);
          cats_webp_put(b, 2, 2);
        }
        cats_webp_put(b, 0, 1);
      }
      cats_webp_put(b, cache_bits != 0u, 1);
      if (cache_bits)cats_webp_put(b, cache_bits, 4);
      cats_webp_put(b, 1, 1);
      cats_webp_put(b, bits - 2u, 3);
      if (cats_webp_encode_stream_v1134(map, 4u * mw, mw, mh, 4u, 0u, 0u, 0u, b, NULL, 0u, 0u, 2u))goto done;
      for (unsigned g = 0; g < groups; g++)for (unsigned c = 0; c < 5u; c++)if (cats_webp_huff_build(&trees[g * 5u+c], freq[g][c], c == 0u ? gn : c == 4u ? 40u : 256u, 15u) || cats_webp_tree_put(b, &trees[g * 5u+c]))goto done;
    }
  }
  rc = b->bad ? -1 : 0;
done: free(freq);
  free(trees);
  return rc;
}
static inline int cats_webp_groups_cache_pass_v1138(const uint8_t *src, size_t stride, unsigned w, unsigned h, unsigned ch, unsigned alpha, unsigned green, unsigned bits, cats_webp_bw *b, uint32_t *table, unsigned cache_bits)
{
  return cats_webp_groups_cache_stream_v1141(src, stride, w, h, ch, alpha, green, bits, b, table, cache_bits, 0u);
}
/* v1141: spatial prefix groups on the residual of the two standard transforms. */
static inline int cats_webp_color_prediction_groups_v1141(const uint8_t *res, const uint8_t *map, unsigned w, unsigned h, unsigned alpha, unsigned bits, cats_webp_bw *b, uint32_t *table, unsigned cache_bits, unsigned group_bits)
{
  unsigned block = 1u << bits, mw = (w + block - 1u) / block, mh = (h + block - 1u) / block;
  cats_webp_put(b, 0x2f, 8);
  cats_webp_put(b, w - 1u, 14);
  cats_webp_put(b, h - 1u, 14);
  cats_webp_put(b, alpha, 1);
  cats_webp_put(b, 0, 3);
  cats_webp_put(b, 1, 1);
  cats_webp_put(b, 1, 2);
  cats_webp_put(b, bits - 2u, 3);
  if (cats_webp_encode_stream_v1134(map, 4u * mw, mw, mh, 4u, 0u, 0u, 0u, b, NULL, 0u, 0u, 2u))return -1;
  cats_webp_put(b, 1, 1);
  cats_webp_put(b, 0, 2);
  cats_webp_put(b, bits - 2u, 3);
  if (cats_webp_encode_stream_v1134(map + (size_t)4u * mw * mh, 4u * mw, mw, mh, 4u, 0u, 0u, 0u, b, NULL, 0u, 0u, 2u))return -1;
  cats_webp_put(b, 0, 1);
  return cats_webp_groups_cache_stream_v1141(res, 4u * w, w, h, 4u, alpha, 0u, group_bits, b, table, cache_bits, 1u);
}
static inline int cats_webp_groups_pass_v1137(const uint8_t *src, size_t stride, unsigned w, unsigned h, unsigned ch, unsigned alpha, unsigned green, unsigned bits, cats_webp_bw *b, uint32_t *table)
{
  return cats_webp_groups_cache_pass_v1138(src, stride, w, h, ch, alpha, green, bits, b, table, 0u);
}
/* Allocated RIFF/VP8L output. RGB/RGBA 8-bit, padded input strides.
 * Compare literal/copy x direct/subtract-green using actual bit lengths.
 * Caller frees output. No changes to source; outputs cleared on error. */
static inline int cats_webp_encode(const uint8_t *src, size_t src_bytes, unsigned w, unsigned h, unsigned channels, size_t stride, uint8_t **out, size_t *out_bytes)
{
  if (out) * out = NULL;
  if (out_bytes) * out_bytes = 0;
  if (!out || !out_bytes || !src || !w || !h || w > 16384u || h > 16384u || h > CATS_WEBP_MAX_PIXELS / w || (channels != 3u && channels != 4u))return -1;
  size_t row = (size_t)w * channels;
  if (stride < row || (h - 1u) > (SIZE_MAX - row) / stride || src_bytes < (h - 1u) * stride + row)return -1;
  unsigned alpha = 0;
  if (channels == 4u)for (unsigned y = 0; y < h && !alpha; y++)for (unsigned x = 0; x < w; x++)if (src[y * stride + 4u * x + 3u] != 255u) {
          alpha = 1;
          break;
        }
  size_t best = SIZE_MAX;
  unsigned chosen = 0;
  uint32_t *table = (uint32_t*)malloc(65536u * sizeof(*table));
  for (unsigned mode = 0; mode < (table ? 14u : 4u); mode++) {
    cats_webp_bw b = {NULL, 0, 0, 0};
    if (cats_webp_encode_pass_v1133(src, stride, w, h, channels, alpha, mode & 1u, mode >> 1u, &b, mode >= 4u ? table : NULL, mode >= 8u ? 4u+2u * ((mode - 8u) / 2u) : 0u, mode >= 6u)) {
      free(table);
      return -3;
    }
    if (b.pos < best) {
      best = b.pos;
      chosen = mode;
    }
  }
  uint8_t pal[1024],*packed = NULL;
  unsigned pw = 0, count = cats_webp_palette_v1134(src, stride, w, h, channels, pal, &packed, &pw);
  if (count)for (unsigned m = 0; m < (table ? 3u : 1u); m++) {
      cats_webp_bw t = {NULL, 0, 0, 0};
      if (cats_webp_palette_pass_v1134(pal, count, packed, pw, w, h, alpha, m, &t, table)) {
        free(packed);
        free(table);
        return -3;
      }
      if (t.pos < best) {
        best = t.pos;
        chosen = 14u+m;
      }
    }
  size_t np = (size_t)w * h;
  uint8_t *orig = NULL,*res = NULL,*pmap = NULL,*bestres = NULL,*bestmap = NULL;
  unsigned pred_green = 0, pred_bits = 0, color_cache = 0, group_bits = 0, group_green = 0, group_cache = 0;
  unsigned direct_cache = 0, direct_green = 0, trans_group_bits = 0;
  if (table)for (unsigned cb = 10u; cb <= 11u; cb++)for (unsigned green = 0; green < 2u; green++) {
        cats_webp_bw t = {NULL, 0, 0, 0};
        if (!cats_webp_encode_pass_v1133(src, stride, w, h, channels, alpha, green, 7u, &t, table, cb, 1u) && t.pos < best) {
          best = t.pos;
          chosen = 21u;
          direct_cache = cb;
          direct_green = green;
        }
      }
  if (np <= 4194304u) {
    size_t mapbytes = (size_t)((w + 15u) / 16u) * ((h + 15u) / 16u) * 4u;
    orig = (uint8_t*)malloc(np * 4u);
    res = (uint8_t*)malloc(np * 4u);
    pmap = (uint8_t*)malloc(2u * mapbytes);
    bestres = (uint8_t*)malloc(np * 4u);
    bestmap = (uint8_t*)malloc(2u * mapbytes);
    if (orig && res && pmap && bestres && bestmap)for (unsigned bits = 4u; bits <= 5u; bits++)for (unsigned green = 0; green < 2; green++) {
          cats_webp_prediction_prepare_v1135(src, stride, w, h, channels, green, bits, 14u, orig, res, pmap);
          cats_webp_bw t = {NULL, 0, 0, 0};
          if (!cats_webp_prediction_pass_v1135(res, pmap, w, h, alpha, green, bits, &t, table) && t.pos < best) {
            best = t.pos;
            chosen = 17u;
            pred_green = green;
            pred_bits = bits;
            uint8_t *swap = bestres;
            bestres = res;
            res = swap;
            swap = bestmap;
            bestmap = pmap;
            pmap = swap;
          }
        }
  }
  if (res && pmap && bestres && bestmap)for (unsigned bits = 4u; bits <= 5u; bits++) {
      cats_webp_color_prepare_v1136(src, stride, w, h, channels, bits, res, pmap);
      unsigned win = 0, cache = 0;
      for (unsigned cb = 0; cb <= (table ? 6u : 0u); cb += 6u) {
        cats_webp_bw t = {NULL, 0, 0, 0};
        if (!cats_webp_color_pass_v1136(res, pmap, w, h, alpha, bits, &t, table, cb) && t.pos < best) {
          best = t.pos;
          win = 1;
          cache = cb;
        }
      }
      if (win) {
        chosen = 18u;
        pred_bits = bits;
        color_cache = cache;
        uint8_t *swap = bestres;
        bestres = res;
        res = swap;
        swap = bestmap;
        bestmap = pmap;
        pmap = swap;
      }
    }
  if (orig && res && pmap && bestres && bestmap)for (unsigned bits = 4u; bits <= 5u; bits++) {
      size_t mapbytes = (size_t)4u * ((w + (1u << bits)-1u)>>bits)*((h+(1u<<bits) -1u) >> bits);
      cats_webp_color_prepare_v1136(src, stride, w, h, channels, bits, orig, pmap);
      /* In-place copy of already transformed RGBA is safe; predictor reads original. */
      cats_webp_prediction_prepare_v1135(orig, (size_t)w * 4u, w, h, 4u, 0u, bits, 14u, orig, res, pmap + mapbytes);
      unsigned win = 0, cache = 0, gb = 0;
      for (unsigned cb = 0; cb <= (table ? 6u : 0u); cb += 6u) {
        cats_webp_bw t = {NULL, 0, 0, 0};
        if (!cats_webp_color_prediction_pass_v1137(res, pmap, w, h, alpha, bits, &t, table, cb) && t.pos < best) {
          best = t.pos;
          win = 1;
          cache = cb;
        }
      }
      if (table)for (unsigned g = 5u; g <= 7u; g++)for (unsigned cb = 0; cb <= 6u; cb += 6u) {
            cats_webp_bw t = {NULL, 0, 0, 0};
            if (!cats_webp_color_prediction_groups_v1141(res, pmap, w, h, alpha, bits, &t, table, cb, g) && t.pos < best) {
              best = t.pos;
              win = 2;
              cache = cb;
              gb = g;
            }
          }
      if (win) {
        chosen = win == 2u ? 22u : 19u;
        trans_group_bits = gb;
        pred_bits = bits;
        color_cache = cache;
        uint8_t *swap = bestres;
        bestres = res;
        res = swap;
        swap = bestmap;
        bestmap = pmap;
        pmap = swap;
      }
    }
  if (np <= 4194304u)for (unsigned bits = 5u; bits <= 7u; bits++)for (unsigned green = 0; green < 2u; green++)for (unsigned cb = 0; cb <= 11u; cb = cb == 10u ? 11u : cb ? cb + 2u : 4u) {
          cats_webp_bw t = {NULL, 0, 0, 0};
          if (!cats_webp_groups_cache_pass_v1138(src, stride, w, h, channels, alpha, green, bits, &t, table, cb) && t.pos < best) {
            best = t.pos;
            chosen = 20u;
            group_bits = bits;
            group_green = green;
            group_cache = cb;
          }
        }
  free(orig);
  free(res);
  free(pmap);
  size_t payload = (best + 7u) / 8u, total = 20u+payload + (payload & 1u);
  if (total > UINT32_MAX) {
    free(bestres);
    free(bestmap);
    free(packed);
    free(table);
    return -3;
  }
  uint8_t *p = (uint8_t*)calloc(total, 1);
  if (!p) {
    free(bestres);
    free(bestmap);
    free(packed);
    free(table);
    return -2;
  }
  memcpy(p, "RIFF", 4);
  cats_webp_le32(p + 4, (uint32_t)(total - 8u));
  memcpy(p + 8, "WEBPVP8L", 8);
  cats_webp_le32(p + 16, (uint32_t)payload);
  cats_webp_bw b = {p + 20, payload, 0, 0};
  if ((chosen == 22u ? cats_webp_color_prediction_groups_v1141(bestres, bestmap, w, h, alpha, pred_bits, &b, table, color_cache, trans_group_bits) : chosen == 21u ? cats_webp_encode_pass_v1133(src, stride, w, h, channels, alpha, direct_green, 7u, &b, table, direct_cache, 1u) : chosen == 20u ? cats_webp_groups_cache_pass_v1138(src, stride, w, h, channels, alpha, group_green, group_bits, &b, table, group_cache) : chosen == 19u ? cats_webp_color_prediction_pass_v1137(bestres, bestmap, w, h, alpha, pred_bits, &b, table, color_cache) : chosen == 18u ? cats_webp_color_pass_v1136(bestres, bestmap, w, h, alpha, pred_bits, &b, table, color_cache) : chosen == 17u ? cats_webp_prediction_pass_v1135(bestres, bestmap, w, h, alpha, pred_green, pred_bits, &b, table) : chosen >= 14u ? cats_webp_palette_pass_v1134(pal, count, packed, pw, w, h, alpha, chosen - 14u, &b, table) : cats_webp_encode_pass_v1133(src, stride, w, h, channels, alpha, chosen & 1u, chosen >> 1u, &b, chosen >= 4u ? table : NULL, chosen >= 8u ? 4u+2u * ((chosen - 8u) / 2u) : 0u, chosen >= 6u)) || b.pos != best) {
    free(p);
    free(bestres);
    free(bestmap);
    free(packed);
    free(table);
    return -3;
  }
  free(bestres);
  free(bestmap);
  free(packed);
  free(table);
  *out = p;
  *out_bytes = total;
  return 0;
}
static inline int cats_webp_decode_stream_v1134(cats_webp_br *b, unsigned w, unsigned h, unsigned main_image, uint8_t **out)
{
  *out = NULL;
  unsigned cache_bits = 0;
  uint32_t cache[2048] = {0};
  if (cats_webp_get(b, 1)) {
    cache_bits = cats_webp_get(b, 4);
    if (!cache_bits || cache_bits > 11u)return -1;
  }
  unsigned bits = 0, mw = 0, groups = 1u;
  uint8_t *map = NULL,*p = NULL;
  cats_webp_huff *all = NULL;
  int rc = -1;
  size_t n = (size_t)w * h;
  if (main_image && cats_webp_get(b, 1)) {
    bits = 2u+cats_webp_get(b, 3);
    mw = (w + (1u << bits)-1u)>>bits;
    unsigned mh = (h + (1u << bits)-1u)>>bits;
    rc = cats_webp_decode_stream_v1134(b, mw, mh, 0u, &map);
    if (rc)return rc;
    for (size_t i = 0; i < (size_t)mw * mh; i++) {
      unsigned id = (unsigned)map[4u * i] * 256u+map[4u * i + 1u];
      if (id >= groups)groups = id + 1u;
    }
    /* Bound untrusted Huffman-table allocations. Most encoders use few groups. */
    if (groups > 512u) {
      rc = -3;
      goto fail;
    }
  }
  rc = -1;
  if (b->bad)goto fail;
  all = (cats_webp_huff*)malloc((size_t)groups * 5u * sizeof(*all));
  if (!all) {
    rc = -2;
    goto fail;
  }
  for (unsigned g = 0; g < groups; g++)for (unsigned c = 0; c < 5u; c++)if (cats_webp_tree_get(b, &all[g * 5u+c], c == 0u ? 280u+(cache_bits ? (1u << cache_bits) : 0u) : c == 4u ? 40u : 256u))goto fail;
  p = (uint8_t*)malloc(n * 4u);
  if (!p) {
    rc = -2;
    goto fail;
  }
  for (size_t i = 0; i < n;) {
    size_t start = i;
    cats_webp_huff *tree = all;
    if (map) {
      size_t at = 4u * ((i / w >> bits) * mw + ((i % w) >> bits));
      tree += 5u * ((unsigned)map[at] * 256u+map[at + 1u]);
    }
    unsigned g = cats_webp_huff_get(b, &tree[0]);
    if (b->bad)goto fail;
    if (g < 256u) {
      unsigned r = cats_webp_huff_get(b, &tree[1]), bl = cats_webp_huff_get(b, &tree[2]), a = cats_webp_huff_get(b, &tree[3]);
      if (b->bad)goto fail;
      p[4u * i] = (uint8_t)r;
      p[4u * i + 1u] = (uint8_t)g;
      p[4u * i + 2u] = (uint8_t)bl;
      p[4u * i + 3u] = (uint8_t)a;
      i++;
    } else if (g < 280u) {
      unsigned len = cats_webp_prefix_get(b, g - 256u), dp = cats_webp_huff_get(b, &tree[4]);
      if (b->bad)goto fail;
      unsigned d = cats_webp_distance_v1133(cats_webp_prefix_get(b, dp), w);
      if (b->bad || !d || d > i || len > n - i)goto fail;
      for (unsigned k = 0; k < len; k++, i++)memcpy(p + 4u * i, p + 4u * (i - d), 4);
    } else {
      if (!cache_bits || g - 280u >= (1u << cache_bits))goto fail;
      uint32_t cp = cache[g - 280u];
      p[4u * i] = (uint8_t)(cp >> 16u);
      p[4u * i + 1u] = (uint8_t)(cp >> 8u);
      p[4u * i + 2u] = (uint8_t)cp;
      p[4u * i + 3u] = (uint8_t)(cp >> 24u);
      i++;
    }
    if (cache_bits)for (size_t k = start; k < i; k++) {
        const uint8_t *q = p + 4u * k;
        uint32_t cp = ((uint32_t)q[3] << 24u) | ((uint32_t)q[0] << 16u) | ((uint32_t)q[1] << 8u) | q[2];
        cache[cats_webp_cache_index_v1133(cp, cache_bits)] = cp;
      }
  }
  if (b->bad)goto fail;
  free(all);
  free(map);
  *out = p;
  return 0;
fail: free(all);
  free(map);
  free(p);
  return rc;
}
/* VP8L decoder: up to 512 prefix groups, all four transforms,
 * all distance codes and 1..11-bit color cache. Always returns RGBA8.
 * Reject unsupported syntax (-3); malformed inputs (-1); allocation (-2). */
static inline int cats_webp_decode(const uint8_t *src, size_t bytes, uint8_t **rgba, size_t *rgba_bytes, cats_webp_info *info)
{
  if (rgba) * rgba = NULL;
  if (rgba_bytes) * rgba_bytes = 0;
  if (info)memset(info, 0, sizeof(*info));
  if (!rgba || !rgba_bytes || !info || !src || bytes < 25u || memcmp(src, "RIFF", 4) || memcmp(src + 8, "WEBP", 4) || cats_webp_read32(src + 4) != (uint64_t)bytes - 8u)return -1;
  /* v1133: locate the still VP8L chunk in simple or extended RIFF.
   * Metadata is ignored; animation and lossy payloads remain unsupported. */
  size_t payload = 0;
  const uint8_t *data = NULL;
  unsigned canvas_w = 0, canvas_h = 0;
  for (size_t off = 12u; off < bytes;) {
    if (bytes - off < 8u)return -1;
    const uint8_t *chunk = src + off;
    size_t len = cats_webp_read32(chunk + 4u);
    off += 8u;
    if (len > bytes - off || (len & 1u) > bytes - off - len)return -1;
    if (!memcmp(chunk, "VP8X", 4)) {
      if (canvas_w || chunk != src + 12u || len != 10u)return -1;
      if (chunk[8] & 2u)return -3;
      if ((chunk[8] & 0xc1u) || chunk[9] || chunk[10] || chunk[11])return -1;
      canvas_w = 1u+((unsigned)chunk[12] | (unsigned)chunk[13] << 8u | (unsigned)chunk[14] << 16u);
      canvas_h = 1u+((unsigned)chunk[15] | (unsigned)chunk[16] << 8u | (unsigned)chunk[17] << 16u);
    } else if (!memcmp(chunk, "VP8L", 4)) {
      if (data || len < 5u)return -1;
      data = src + off;
      payload = len;
    } else if (!memcmp(chunk, "VP8 ", 4) || !memcmp(chunk, "ALPH", 4) || !memcmp(chunk, "ANIM", 4) || !memcmp(chunk, "ANMF", 4))return -3;
    off += len + (len & 1u);
  }
  if (!data)return -1;
  cats_webp_br b = {data, payload, 0, 0};
  if (cats_webp_get(&b, 8) != 0x2fu)return -1;
  unsigned w = 1u+cats_webp_get(&b, 14), h = 1u+cats_webp_get(&b, 14), alpha = cats_webp_get(&b, 1);
  if (cats_webp_get(&b, 3) || h > CATS_WEBP_MAX_PIXELS / w || (canvas_w && (w != canvas_w || h != canvas_h)))return -1;
  unsigned seen = 0, nt = 0, packed_w = w;
  uint8_t *p = NULL;
  size_t n = (size_t)w * h;
  int rc = -1;
  struct {
    unsigned type, bits, width, count;
    uint8_t *map;
  } transforms[4] = {{0, 0, 0, 0, NULL}};
  while (cats_webp_get(&b, 1)) {
    unsigned type = cats_webp_get(&b, 2);
    if (b.bad || nt >= 4u || (seen & (1u << type)))goto fail;
    seen |= 1u << type;
    unsigned k = nt++;
    transforms[k].type = type;
    transforms[k].width = packed_w;
    if (type == 0u || type == 1u) {
      unsigned bits = 2u+cats_webp_get(&b, 3), block = 1u << bits, mw = (packed_w + block - 1u) / block, mh = (h + block - 1u) / block;
      transforms[k].bits = bits;
      rc = cats_webp_decode_stream_v1134(&b, mw, mh, 0u, &transforms[k].map);
      if (rc)goto fail;
      if (type == 0u)for (size_t i = 0; i < (size_t)mw * mh; i++)if (transforms[k].map[4u * i + 1u] > 13u) {
            rc = -1;
            goto fail;
          }
    } else if (type == 3u) {
      unsigned count = 1u+cats_webp_get(&b, 8), shift = count <= 2u ? 3u : count <= 4u ? 2u : count <= 16u ? 1u : 0u;
      transforms[k].count = count;
      transforms[k].bits = shift;
      rc = cats_webp_decode_stream_v1134(&b, count, 1u, 0u, &transforms[k].map);
      if (rc)goto fail;
      uint8_t *pal = transforms[k].map;
      for (unsigned i = 4u; i < 4u * count; i++)pal[i] = (uint8_t)(pal[i] + pal[i - 4u]);
      packed_w = (packed_w + (1u << shift)-1u)>>shift;
    }
    rc = -1;
  }
  if (b.bad)goto fail;
  rc = cats_webp_decode_stream_v1134(&b, packed_w, h, 1u, &p);
  if (rc)goto fail;
  while (nt) {
    unsigned k = --nt, type = transforms[k].type, bits = transforms[k].bits, tw = transforms[k].width;
    uint8_t *map = transforms[k].map;
    if (type == 3u) {
      uint8_t *full = (uint8_t*)malloc((size_t)tw * h * 4u);
      if (!full) {
        rc = -2;
        goto fail;
      }
      unsigned pack = 1u << bits, nb=8u>>bits, mask = (1u << nb) -1u;
      for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < tw; x++) {
          unsigned index = (p[4u * ((size_t)y * packed_w + x / pack) +1u] >> ((x % pack) * nb))&mask;
          uint8_t *v = full + 4u * ((size_t)y * tw + x);
          if (index >= transforms[k].count)memset(v, 0, 4u);
          else memcpy(v, map + 4u * index, 4u);
        }
      free(p);
      p = full;
      packed_w = tw;
    } else if (type == 2u) {
      for (size_t i = 0; i < (size_t)packed_w * h; i++) {
        p[4u * i] = (uint8_t)(p[4u * i] + p[4u * i + 1u]);
        p[4u * i + 2u] = (uint8_t)(p[4u * i + 2u] + p[4u * i + 1u]);
      }
    } else {
      unsigned mw = (packed_w + (1u << bits)-1u)>>bits;
      for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < packed_w; x++) {
          const uint8_t *m = map + 4u * ((size_t)(y >> bits) * mw + (x >> bits));
          uint8_t *v = p + 4u * ((size_t)y * packed_w + x);
          if (type == 0u) {
            uint8_t pred[4];
            cats_webp_predict_v1135(p, packed_w, x, y, m[1], pred);
            for (unsigned c = 0; c < 4; c++)v[c] = (uint8_t)(v[c] + pred[c]);
          } else {
            int g = v[1] < 128u ? v[1] : (int)v[1] - 256, gr = m[2] < 128u ? m[2] : (int)m[2] - 256, gb = m[1] < 128u ? m[1] : (int)m[1] - 256, rb = m[0] < 128u ? m[0] : (int)m[0] - 256;
            int d = gr * g;
            v[0] = (uint8_t)(v[0] + (d >= 0 ? d / 32 : -((-d + 31) / 32)));
            int r = v[0] < 128u ? v[0] : (int)v[0] - 256;
            d = gb * g;
            int e = rb * r;
            v[2] = (uint8_t)(v[2] + (d >= 0 ? d / 32 : -((-d + 31) / 32)) + (e >= 0 ? e / 32 : -((-e + 31) / 32)));
          }
        }
    }
    free(map);
    transforms[k].map = NULL;
  }
  if (b.bad || packed_w != w) {
    rc = -1;
    goto fail;
  }
  info->width = w;
  info->height = h;
  info->has_alpha = alpha;
  *rgba = p;
  *rgba_bytes = n * 4u;
  return 0;
fail: for (unsigned k = 0; k < 4u; k++)free(transforms[k].map);
  free(p);
  return rc;

}
/* v1736: RFC 9649 lossless VP8L animation, with measured rectangle selection.
 * Only replacement frames (no blend, no disposal), preserving hidden RGB.
 * New APIs publish output only after complete success. No external SDK. */
typedef struct {
  unsigned width, height, channels, delta; /* delta=0 full canvas, 1 measured rectangles */
  size_t max_frame_bytes, max_file_bytes; /* 0: no additional user limit; frame cap includes VP8L chunk */
} cats_webp_anim_config_v1736;
typedef struct {
  size_t frames, full_frames, cropped_frames, unchanged_frames, bytes, encoded_pixels, candidates;
} cats_webp_anim_stats_v1736;
typedef struct {
  unsigned width, height, loop, has_alpha;
  uint8_t background_rgba[4];
  size_t frames, rgba_bytes;
  uint8_t *rgba; /* packed RGBA canvases, including hidden RGB */
  unsigned *duration_ms;
} cats_webp_anim_result_v1736;
typedef struct {
  unsigned x, y, w, h;
} cats_webp_anim_rect_v1736;
static inline void cats_webp_anim_le24_v1736(uint8_t *p, unsigned n)
{
  p[0] = (uint8_t)n;
  p[1] = (uint8_t)(n >> 8);
  p[2] = (uint8_t)(n >> 16);
}
static inline unsigned cats_webp_anim_read24_v1736(const uint8_t *p)
{
  return (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16);
}
static inline int cats_webp_anim_dims_v1736(unsigned w, unsigned h)
{
  return w && h && w <= 16384u && h <= 16384u && h <= CATS_WEBP_MAX_PIXELS / w;
}
static inline int cats_webp_anim_same_v1736(cats_webp_anim_rect_v1736 a, cats_webp_anim_rect_v1736 b)
{
  return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}
static inline cats_webp_anim_rect_v1736 cats_webp_anim_align_v1736(cats_webp_anim_rect_v1736 r, unsigned w, unsigned h, unsigned a)
{
  unsigned x0 = r.x & ~(a - 1u), y0 = r.y & ~(a - 1u), x1 = (r.x + r.w + a - 1u) & ~(a - 1u), y1 = (r.y + r.h + a - 1u) & ~(a - 1u);
  if (x1 > w)x1 = w;
  if (y1 > h)y1 = h;
  cats_webp_anim_rect_v1736 v = {x0, y0, x1 - x0, y1 - y0};
  return v;
}
static inline cats_webp_anim_rect_v1736 cats_webp_anim_bounds_v1736(const uint8_t *a, const uint8_t *b, size_t stride, unsigned w, unsigned h, unsigned ch, unsigned *unchanged)
{
  unsigned x0 = w, y0 = h, x1 = 0, y1 = 0;
  for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++)if (memcmp(a + (size_t)y * stride + (size_t)x * ch, b + (size_t)y * stride + (size_t)x * ch, ch)) {
        if (x < x0)x0 = x;
        if (y < y0)y0 = y;
        if (x >= x1)x1 = x + 1u;
        if (y >= y1)y1 = y + 1u;
      }
  *unchanged = (x0 == w);
  if (*unchanged) {
    cats_webp_anim_rect_v1736 r = {0, 0, 1, 1};
    return r;
  }
  cats_webp_anim_rect_v1736 r = {x0, y0, x1 - x0, y1 - y0};
  return r;
}
/* Output cap is the complete RIFF length; no external encode/decode calls.
 * -1 bad input, -2 allocation/codec failure, -4 size limit. */
static inline int cats_webp_encode_animation_v1736(const uint8_t *src, size_t source_bytes, size_t row_stride, size_t frame_stride, size_t frame_count, const unsigned *duration_ms, size_t duration_count, unsigned loop, const uint8_t background_rgba[4], const cats_webp_anim_config_v1736 *c, uint8_t **out, size_t *bytes, cats_webp_anim_stats_v1736 *stats)
{
  if (!src || !duration_ms || !background_rgba || !c || !out || !bytes || !frame_count || duration_count != frame_count || loop > 65535u || c->delta > 1u || !cats_webp_anim_dims_v1736(c->width, c->height) || (c->channels != 3u && c->channels != 4u))return -1;
  size_t row = (size_t)c->width * c->channels, span, pixels = (size_t)c->width * c->height;
  if (row_stride < row || (c->height - 1u) > (SIZE_MAX - row) / row_stride)return -1;
  span = (c->height - 1u) * row_stride + row;
  if (frame_stride < span || frame_count - 1u > (SIZE_MAX - span) / frame_stride || source_bytes < (frame_count-1u) * frame_stride+span||frame_count>SIZE_MAX / pixels || frame_count > SIZE_MAX / 3u)return -1;
  size_t limit = (size_t)UINT32_MAX - 1u; /* conservative RIFF bound, even length */
  if (c->max_file_bytes && c->max_file_bytes < limit)limit = c->max_file_bytes;
  if (limit < 44u || frame_count > (limit - 44u) / 38u)return -4;
  for (size_t i = 0; i < frame_count; i++)if (!duration_ms[i] || duration_ms[i] > 0xffffffu)return -1;
  uint8_t *p = (uint8_t*)calloc(44, 1);
  if (!p)return -2;
  size_t len = 44, capacity = 44;
  unsigned any_alpha = 0;
  int rc = -2;
  cats_webp_anim_stats_v1736 st;
  memset(&st, 0, sizeof(st));
  for (size_t i = 0; i < frame_count; i++) {
    const uint8_t *frame = src + i * frame_stride;
    unsigned unchanged = 0;
    cats_webp_anim_rect_v1736 full = {0, 0, c->width, c->height}, rect[3], selected = full;
    unsigned count = 1;
    rect[0] = full;
    if (i && c->delta) {
      cats_webp_anim_rect_v1736 raw = cats_webp_anim_bounds_v1736(frame, frame - frame_stride, row_stride, c->width, c->height, c->channels, &unchanged);
      if (unchanged) {
        if (!cats_webp_anim_same_v1736(raw, full))rect[count++] = raw;
      } else for (unsigned align = 2; align <= 16; align *= 8) {
          cats_webp_anim_rect_v1736 r = cats_webp_anim_align_v1736(raw, c->width, c->height, align);
          if (!cats_webp_anim_same_v1736(r, full) && (count == 1u || !cats_webp_anim_same_v1736(r, rect[count - 1u])))rect[count++] = r;
        }
    }
    if (limit - len < 24u) {
      rc = -4;
      goto fail;
    }
    size_t room = limit - len - 24u;
    if (c->max_frame_bytes && room > c->max_frame_bytes)room = c->max_frame_bytes;
    uint8_t *best = NULL;
    size_t bestn = 0;
    for (unsigned j = 0; j < count; j++) {
      cats_webp_anim_rect_v1736 r = rect[j];
      size_t offset = (size_t)r.y * row_stride + (size_t)r.x * c->channels;
      uint8_t *candidate = NULL;
      size_t n = 0;
      st.candidates++;
      if (cats_webp_encode(frame + offset, span - offset, r.w, r.h, c->channels, row_stride, &candidate, &n)) {
        free(candidate);
        free(best);
        goto fail;
      }
      /* Still writer always returns RIFF + exactly one padded VP8L chunk. */
      if (n < 26u || memcmp(candidate + 12, "VP8L", 4)) {
        free(candidate);
        free(best);
        goto fail;
      }
      if (n - 12u <= room && (!best || n < bestn || (n == bestn && (size_t)r.w * r.h < (size_t)selected.w * selected.h))) {
        free(best);
        best = candidate;
        bestn = n;
        selected = r;
      } else free(candidate);
    }
    if (!best) {
      rc = -4;
      goto fail;
    }
    size_t chunk = bestn - 12u, need = len + 24u+chunk;
    if (need > capacity) {
      size_t next = capacity;
      while (next < need) {
        if (next > limit / 2u) {
          next = limit;
          break;
        }
        next *= 2u;
      }
      uint8_t *q = (uint8_t*)realloc(p, next);
      if (!q) {
        free(best);
        goto fail;
      }
      p = q;
      capacity = next;
    }
    uint8_t *d = p + len;
    memcpy(d, "ANMF", 4);
    cats_webp_le32(d + 4, (uint32_t)(16u+chunk));
    cats_webp_anim_le24_v1736(d + 8, selected.x / 2u);
    cats_webp_anim_le24_v1736(d + 11, selected.y / 2u);
    cats_webp_anim_le24_v1736(d + 14, selected.w - 1u);
    cats_webp_anim_le24_v1736(d + 17, selected.h - 1u);
    cats_webp_anim_le24_v1736(d + 20, duration_ms[i]);
    d[23] = 2u;
    memcpy(d + 24, best + 12, chunk);
    any_alpha |= (best[24] >> 4) & 1u;
    free(best);
    len = need;
    st.encoded_pixels += (size_t)selected.w * selected.h;
    st.frames++;
    st.unchanged_frames += unchanged;
    if (cats_webp_anim_same_v1736(selected, full))st.full_frames++;
    else st.cropped_frames++;
  }
  memcpy(p, "RIFF", 4);
  cats_webp_le32(p + 4, (uint32_t)(len - 8u));
  memcpy(p + 8, "WEBPVP8X", 8);
  cats_webp_le32(p + 16, 10u);
  p[20] = (uint8_t)(2u | (any_alpha ? 16u : 0u));
  cats_webp_anim_le24_v1736(p + 24, c->width - 1u);
  cats_webp_anim_le24_v1736(p + 27, c->height - 1u);
  memcpy(p + 30, "ANIM", 4);
  cats_webp_le32(p + 34, 6u);
  p[38] = background_rgba[2];
  p[39] = background_rgba[1];
  p[40] = background_rgba[0];
  p[41] = background_rgba[3];
  p[42] = (uint8_t)loop;
  p[43] = (uint8_t)(loop >> 8);
  st.bytes = len;
  *out = p;
  *bytes = len;
  if (stats) * stats = st;
  return 0;
fail: free(p);
  return rc;
}
/* v1737: unified VP8/VP8L animation. A frame may be exact (0), lossy (1),
 * or size-selected (2). Lossy candidates are subject to an absolute visible
 * YUV420 MSE ceiling; alpha is exact. Delta rectangles are only considered
 * after a provably exact previous canvas, preventing lossy drift in VP8L.
 * Full first frame, no blend/dispose. All outputs transactional. */
typedef struct {
  cats_vpx_webp_config_v1734 base;
  unsigned delta, max_yuv_mse;
} cats_webp_mixed_config_v1737;
typedef struct {
  size_t bytes, frames, lossless_frames, lossy_frames, cropped_frames, exact_refreshes, encoded_pixels, lossless_trials, lossy_trials;
  uint64_t lossy_yuv_sse;
} cats_webp_mixed_stats_v1737;
/* Select minimum byte count, not merely highest quality under a byte cap. */
static inline int cats_webp__mixed_lossy_v1737(const uint8_t *src, size_t stride, const cats_vpx_webp_config_v1734 *c, unsigned mse, size_t room, uint8_t **out, size_t *bytes, uint64_t *error, unsigned *alpha, size_t *trials)
{
  size_t fs = cats_vpx_frame_samples(c->width, c->height), an = 0, alph = 0, bn = 0;
  uint8_t *ab = NULL,*yuv = NULL,*best = NULL;
  unsigned has = cats_vpx__webp_alpha_v1734(src, stride, c), span = c->q_max - c->q_min + 1u, count = c->q_trials < span ? c->q_trials : span;
  uint64_t be = UINT64_MAX;
  int rc = -2;
  if (has) {
    rc = cats_vpx__alpha_encode_v1734(src, stride, c, &ab, &an);
    if (rc)return rc;
    alph = cats_vpx__webp_chunk_size_v1734(an);
  }
  if (room < alph + 8u) {
    rc = -4;
    goto done;
  }
  yuv = (uint8_t*)malloc(fs);
  if (!yuv) {
    rc = -2;
    goto done;
  }
  cats_vpx__webp_rgb_yuv_v1734(src, stride, c, yuv);
  for (unsigned k = 0; k < count; k++) {
    unsigned q = c->q_min + (count == 1 ? 0 : k * (span - 1u) / (count - 1u));
    cats_vpx_config cfg = {c->width, c->height, q};
    uint8_t *f = NULL,*rec = NULL;
    size_t n = 0;
    rc = cats_vpx__encode_frame(yuv, fs, &cfg, NULL, NULL, &rec, &f, &n, NULL);
    (*trials)++;
    if (rc) {
      free(f);
      free(rec);
      goto done;
    }
    uint64_t e = cats_vpx__vp8_visible_sse_v1701(yuv, rec, c->width, c->height);
    free(rec);
    if (n <= UINT32_MAX - 16u && cats_vpx__webp_chunk_size_v1734(n) <= room - alph && e <= (uint64_t)mse * fs && (!best || cats_vpx__webp_chunk_size_v1734(n) < cats_vpx__webp_chunk_size_v1734(bn) || (cats_vpx__webp_chunk_size_v1734(n) == cats_vpx__webp_chunk_size_v1734(bn) && e < be))) {
      free(best);
      best = f;
      bn = n;
      be = e;
      f = NULL;
    }
    free(f);
  }
  if (!best) {
    rc = -4;
    goto done;
  }
  {
    size_t n = alph + cats_vpx__webp_chunk_size_v1734(bn);
    uint8_t *p = (uint8_t*)malloc(n);
    if (!p) {
      rc = -2;
      goto done;
    }
    if (has)cats_vpx__webp_chunk_v1734(p, "ALPH", ab, an);
    cats_vpx__webp_chunk_v1734(p + alph, "VP8 ", best, bn);
    *out = p;
    *bytes = n;
    *error = be;
    *alpha = has;
    rc = 0;
  }
done: free(ab);
  free(yuv);
  free(best);
  return rc;
}
static inline int cats_webp__encode_mixed_greedy_v1737(const uint8_t *src, size_t source_bytes, size_t row_stride, size_t frame_stride, size_t frame_count, const unsigned *duration_ms, size_t duration_count, const uint8_t *mode, size_t mode_count, unsigned loop, const uint8_t background_rgba[4], const cats_webp_mixed_config_v1737 *c, uint8_t **out, size_t *bytes, cats_webp_mixed_stats_v1737 *stats)
{
  size_t span = 0;
  if (!c || !src || !duration_ms || !mode || !background_rgba || !out || !bytes || !frame_count || duration_count != frame_count || (mode_count != 1u && mode_count != frame_count) || loop > 65535u || c->delta > 1u || c->max_yuv_mse > 65025u || cats_vpx__webp_input_v1734(&c->base, row_stride, &span) || frame_stride < span || frame_count - 1u > (SIZE_MAX - span) / frame_stride || source_bytes < (frame_count - 1u) * frame_stride + span)return -1;
  const cats_vpx_webp_config_v1734 *cfg = &c->base;
  size_t pixels = (size_t)cfg->width * cfg->height;
  if (frame_count > SIZE_MAX / pixels || frame_count > SIZE_MAX / 384u || frame_count > UINT64_MAX / ((uint64_t)cats_vpx_frame_samples(cfg->width, cfg->height) * 65025u))return -1;
  size_t limit = cats_vpx__webp_limit_v1734(cfg->max_file_bytes);
  if (limit < 44u || frame_count > (limit - 44u) / 32u)return -4;
  for (size_t i = 0; i < frame_count; i++)if (!duration_ms[i] || duration_ms[i] > 0xffffffu || mode[mode_count == 1u ? 0 : i] > 2u)return -1;
  uint8_t *p = (uint8_t*)calloc(44, 1),*best = NULL;
  size_t len = 44, capacity = 44;
  unsigned any = 0, prev_exact = 0;
  int rc = -2;
  cats_webp_mixed_stats_v1737 st;
  memset(&st, 0, sizeof(st));
  if (!p)return -2;
  for (size_t i = 0; i < frame_count; i++) {
    const uint8_t *frame = src + i * frame_stride;
    unsigned m = mode[mode_count == 1u ? 0 : i], unchanged = 0, ct = 1, btype = 0, ba = 0;
    size_t bn = 0;
    uint64_t be = 0;
    cats_webp_anim_rect_v1736 full = {0, 0, cfg->width, cfg->height}, rect[3], chosen = full;
    rect[0] = full;
    if (i && prev_exact && c->delta) {
      cats_webp_anim_rect_v1736 raw = cats_webp_anim_bounds_v1736(frame, frame - frame_stride, row_stride, cfg->width, cfg->height, cfg->channels, &unchanged);
      if (unchanged) {
        if (!cats_webp_anim_same_v1736(raw, full))rect[ct++] = raw;
      } else for (unsigned a = 2; a <= 16; a *= 8) {
          cats_webp_anim_rect_v1736 r = cats_webp_anim_align_v1736(raw, cfg->width, cfg->height, a);
          if (!cats_webp_anim_same_v1736(r, full) && (ct == 1u || !cats_webp_anim_same_v1736(r, rect[ct - 1u])))rect[ct++] = r;
        }
    }
    if (limit - len < 24u) {
      rc = -4;
      goto done;
    }
    size_t room = limit - len - 24u;
    if (cfg->max_frame_bytes && room > cfg->max_frame_bytes)room = cfg->max_frame_bytes;
    for (unsigned j = 0; j < ct; j++) {
      cats_webp_anim_rect_v1736 r = rect[j];
      size_t offset = (size_t)r.y * row_stride + (size_t)r.x * cfg->channels;
      const uint8_t *sub = frame + offset;
      for (unsigned type = 0; type < 2; type++) {
        if (m != 2u && m != type)continue;
        uint8_t *f = NULL;
        size_t n = 0;
        uint64_t e = 0;
        unsigned alpha = 0;
        if (!type) {
          st.lossless_trials++;
          rc = cats_webp_encode(sub, span - offset, r.w, r.h, cfg->channels, row_stride, &f, &n);
          if (rc) {
            free(f);
            rc = -2;
            goto done;
          }
          if (n < 26u || memcmp(f + 12, "VP8L", 4)) {
            free(f);
            rc = -2;
            goto done;
          }
          alpha = (f[24] >> 4) & 1u;
          n -= 12u;
          memmove(f, f + 12u, n);
        } else {
          cats_vpx_webp_config_v1734 v = *cfg;
          v.width = r.w;
          v.height = r.h;
          rc = cats_webp__mixed_lossy_v1737(sub, row_stride, &v, c->max_yuv_mse, room, &f, &n, &e, &alpha, &st.lossy_trials);
          if (rc == -4)continue;
          if (rc) {
            free(f);
            goto done;
          }
        }
        if (n <= room && (!best || n < bn || (n == bn && (type < btype || (type == btype && (e < be || (e == be && (size_t)r.w * r.h < (size_t)chosen.w * chosen.h))))))) {
          free(best);
          best = f;
          bn = n;
          be = e;
          ba = alpha;
          btype = type;
          chosen = r;
          f = NULL;
        }
        free(f);
      }
    }
    if (!best) {
      rc = -4;
      goto done;
    }
    size_t need = len + 24u+bn;
    if (need > capacity) {
      size_t next = capacity > limit / 2u ? limit : capacity * 2u;
      if (next < need)next = need;
      uint8_t *q = (uint8_t*)realloc(p, next);
      if (!q) {
        rc = -2;
        goto done;
      }
      p = q;
      capacity = next;
    }
    uint8_t *d = p + len;
    memcpy(d, "ANMF", 4);
    cats_webp_le32(d + 4, (uint32_t)(16u+bn));
    cats_webp_anim_le24_v1736(d + 8, chosen.x / 2u);
    cats_webp_anim_le24_v1736(d + 11, chosen.y / 2u);
    cats_webp_anim_le24_v1736(d + 14, chosen.w - 1u);
    cats_webp_anim_le24_v1736(d + 17, chosen.h - 1u);
    cats_webp_anim_le24_v1736(d + 20, duration_ms[i]);
    d[23] = 2u;
    memcpy(d + 24, best, bn);
    free(best);
    best = NULL;
    len = need;
    st.frames++;
    st.encoded_pixels += (size_t)chosen.w * chosen.h;
    st.cropped_frames += !cats_webp_anim_same_v1736(chosen, full);
    any |= ba;
    if (btype) {
      st.lossy_frames++;
      st.lossy_yuv_sse += be;
      prev_exact = 0;
    } else {
      st.lossless_frames++;
      st.exact_refreshes += (i && !prev_exact);
      prev_exact = 1;
    }
  }
  cats_vpx__webp_riff_v1734(p, len);
  cats_vpx__webp_vp8x_v1734(p + 12, cfg->width, cfg->height, 2u | (any ? 16u : 0u));
  {
    uint8_t a[6] = {background_rgba[2], background_rgba[1], background_rgba[0], background_rgba[3], 0, 0};
    cats_vpx__le(a + 4, loop, 2);
    cats_vpx__webp_chunk_v1734(p + 30, "ANIM", a, 6);
  }
  st.bytes = len;
  *out = p;
  *bytes = len;
  if (stats) * stats = st;
  return 0;
done: free(best);
  free(p);
  return rc;
}

/* Guard the greedy result against a complete all-exact animation when the
 * policy permits it. The comparison is whole-file, not a global search
 * over every mixed plan. Preserve caller outputs on all failures. */
static inline int cats_webp_encode_mixed_animation_v1737(const uint8_t *src, size_t source_bytes, size_t row_stride, size_t frame_stride, size_t frame_count, const unsigned *duration_ms, size_t duration_count, const uint8_t *mode, size_t mode_count, unsigned loop, const uint8_t background_rgba[4], const cats_webp_mixed_config_v1737 *c, uint8_t **out, size_t *bytes, cats_webp_mixed_stats_v1737 *stats)
{
  if (!out || !bytes)return -1;
  uint8_t *p = NULL;
  size_t n = 0;
  cats_webp_mixed_stats_v1737 st;
  memset(&st, 0, sizeof(st));
  int rc = cats_webp__encode_mixed_greedy_v1737(src, source_bytes, row_stride, frame_stride, frame_count, duration_ms, duration_count, mode, mode_count, loop, background_rgba, c, &p, &n, &st);
  if (rc && rc != -4)return rc;
  unsigned auto_mode = 0, forced = 0;
  for (size_t i = 0; i < mode_count; i++) {
    if (mode[i] > 2u) {
      free(p);
      return -1;
    }
    auto_mode |= mode[i] == 2u;
    forced |= mode[i] == 1u;
  }
  if (auto_mode && !forced && (rc == -4 || st.lossy_frames)) {
    cats_webp_anim_config_v1736 lc = {c->base.width, c->base.height, c->base.channels, c->delta, c->base.max_frame_bytes, c->base.max_file_bytes};
    cats_webp_anim_stats_v1736 ls;
    uint8_t *exact = NULL;
    size_t en = 0;
    int er = cats_webp_encode_animation_v1736(src, source_bytes, row_stride, frame_stride, frame_count, duration_ms, duration_count, loop, background_rgba, &lc, &exact, &en, &ls);
    if (er && er != -4) {
      free(p);
      return er;
    }
    if (!er) {
      st.lossless_trials += ls.candidates;
      if (rc || en <= n) {
        free(p);
        p = exact;
        n = en;
        exact = NULL;
        st.bytes = en;
        st.frames = ls.frames;
        st.lossless_frames = ls.frames;
        st.lossy_frames = 0;
        st.cropped_frames = ls.cropped_frames;
        st.encoded_pixels = ls.encoded_pixels;
        st.exact_refreshes = 0;
        st.lossy_yuv_sse = 0;
        rc = 0;
      }
      free(exact);
    }
  }
  if (rc) {
    free(p);
    return rc;
  }
  *out = p;
  *bytes = n;
  if (stats) * stats = st;
  return 0;
}

static const uint8_t cats_vp8d_kf_bmode[10][10][9] = {
 {
  {231,120,48,89,115,113,120,152,112},
  {152,179,64,126,170,118,46,70,95},
  {175,69,143,80,85,82,72,155,103},
  {56,58,10,171,218,189,17,13,152},
  {144,71,10,38,171,213,144,34,26},
  {114,26,17,163,44,195,21,10,173},
  {121,24,80,195,26,62,44,64,85},
  {170,46,55,19,136,160,33,206,71},
  {63,20,8,114,114,208,12,9,226},
  {81,40,11,96,182,84,29,16,36}
 },
 {
  {134,183,89,137,98,101,106,165,148},
  {72,187,100,130,157,111,32,75,80},
  {66,102,167,99,74,62,40,234,128},
  {41,53,9,178,241,141,26,8,107},
  {104,79,12,27,217,255,87,17,7},
  {74,43,26,146,73,166,49,23,157},
  {65,38,105,160,51,52,31,115,128},
  {87,68,71,44,114,51,15,186,23},
  {47,41,14,110,182,183,21,17,194},
  {66,45,25,102,197,189,23,18,22}
 },
 {
  {88,88,147,150,42,46,45,196,205},
  {43,97,183,117,85,38,35,179,61},
  {39,53,200,87,26,21,43,232,171},
  {56,34,51,104,114,102,29,93,77},
  {107,54,32,26,51,1,81,43,31},
  {39,28,85,171,58,165,90,98,64},
  {34,22,116,206,23,34,43,166,73},
  {68,25,106,22,64,171,36,225,114},
  {34,19,21,102,132,188,16,76,124},
  {62,18,78,95,85,57,50,48,51}
 },
 {
  {193,101,35,159,215,111,89,46,111},
  {60,148,31,172,219,228,21,18,111},
  {112,113,77,85,179,255,38,120,114},
  {40,42,1,196,245,209,10,25,109},
  {100,80,8,43,154,1,51,26,71},
  {88,43,29,140,166,213,37,43,154},
  {61,63,30,155,67,45,68,1,209},
  {142,78,78,16,255,128,34,197,171},
  {41,40,5,102,211,183,4,1,221},
  {51,50,17,168,209,192,23,25,82}
 },
 {
  {125,98,42,88,104,85,117,175,82},
  {95,84,53,89,128,100,113,101,45},
  {75,79,123,47,51,128,81,171,1},
  {57,17,5,71,102,57,53,41,49},
  {115,21,2,10,102,255,166,23,6},
  {38,33,13,121,57,73,26,1,85},
  {41,10,67,138,77,110,90,47,114},
  {101,29,16,10,85,128,101,196,26},
  {57,18,10,102,102,213,34,20,43},
  {117,20,15,36,163,128,68,1,26}
 },
 {
  {138,31,36,171,27,166,38,44,229},
  {67,87,58,169,82,115,26,59,179},
  {63,59,90,180,59,166,93,73,154},
  {40,40,21,116,143,209,34,39,175},
  {57,46,22,24,128,1,54,17,37},
  {47,15,16,183,34,223,49,45,183},
  {46,17,33,183,6,98,15,32,183},
  {65,32,73,115,28,128,23,128,205},
  {40,3,9,115,51,192,18,6,223},
  {87,37,9,115,59,77,64,21,47}
 },
 {
  {104,55,44,218,9,54,53,130,226},
  {64,90,70,205,40,41,23,26,57},
  {54,57,112,184,5,41,38,166,213},
  {30,34,26,133,152,116,10,32,134},
  {75,32,12,51,192,255,160,43,51},
  {39,19,53,221,26,114,32,73,255},
  {31,9,65,234,2,15,1,118,73},
  {88,31,35,67,102,85,55,186,85},
  {56,21,23,111,59,205,45,37,192},
  {55,38,70,124,73,102,1,34,98}
 },
 {
  {102,61,71,37,34,53,31,243,192},
  {69,60,71,38,73,119,28,222,37},
  {68,45,128,34,1,47,11,245,171},
  {62,17,19,70,146,85,55,62,70},
  {75,15,9,9,64,255,184,119,16},
  {37,43,37,154,100,163,85,160,1},
  {63,9,92,136,28,64,32,201,85},
  {86,6,28,5,64,255,25,248,1},
  {56,8,17,132,137,255,55,116,128},
  {58,15,20,82,135,57,26,121,40}
 },
 {
  {164,50,31,137,154,133,25,35,218},
  {51,103,44,131,131,123,31,6,158},
  {86,40,64,135,148,224,45,183,128},
  {22,26,17,131,240,154,14,1,209},
  {83,12,13,54,192,255,68,47,28},
  {45,16,21,91,64,222,7,1,197},
  {56,21,39,155,60,138,23,102,213},
  {85,26,85,85,128,128,32,146,171},
  {18,11,7,63,144,171,4,4,246},
  {35,27,10,146,174,171,12,26,128}
 },
 {
  {190,80,35,99,180,80,126,54,45},
  {85,126,47,87,176,51,41,20,32},
  {101,75,128,139,118,146,116,128,85},
  {56,41,15,176,236,85,37,9,62},
  {146,36,19,30,171,255,97,27,20},
  {71,30,17,119,118,255,17,18,138},
  {101,38,60,138,55,70,43,26,142},
  {138,45,61,62,219,1,81,188,64},
  {32,41,20,117,151,142,20,21,163},
  {112,19,12,61,195,128,48,4,24}
 }
};
/* ---- VP8 decoder (RFC 6386): key and inter frames, all versions ---- */
#define CATS_VP8D_MAXREF 4
enum { CATS_VP8D_DC = 0, CATS_VP8D_V, CATS_VP8D_H, CATS_VP8D_TM, CATS_VP8D_B,
       CATS_VP8D_NEAREST, CATS_VP8D_NEAR, CATS_VP8D_ZERO, CATS_VP8D_NEW, CATS_VP8D_SPLIT };
enum { CATS_VP8D_B_DC = 0, CATS_VP8D_B_TM, CATS_VP8D_B_VE, CATS_VP8D_B_HE, CATS_VP8D_B_LD, CATS_VP8D_B_RD,
       CATS_VP8D_B_VR, CATS_VP8D_B_VL, CATS_VP8D_B_HD, CATS_VP8D_B_HU };

typedef struct {
  const uint8_t *p, *end;
  uint32_t value;
  int range, bits;
} cats_vp8d_bd;

static inline void cats_vp8d_bd_init(cats_vp8d_bd *b, const uint8_t *p, size_t n)
{
  b->p = p;
  b->end = p + n;
  b->value = 0;
  b->range = 255;
  b->bits = 0;
  for (int i = 0; i < 2; i++) b->value = (b->value << 8) | (b->p < b->end ? *b->p++ : 0);
}

static inline int cats_vp8d_read(cats_vp8d_bd *b, unsigned prob)
{
  unsigned split = 1u + (((unsigned)(b->range - 1) * prob) >> 8);
  uint32_t big = split << 8;
  int ret;
  if (b->value >= big) { ret = 1; b->range -= (int)split; b->value -= big; }
  else { ret = 0; b->range = (int)split; }
  while (b->range < 128) {
    b->value <<= 1;
    b->range <<= 1;
    if (++b->bits == 8) { b->bits = 0; b->value |= (b->p < b->end ? *b->p++ : 0); }
  }
  return ret;
}

static inline unsigned cats_vp8d_lit(cats_vp8d_bd *b, int n)
{
  unsigned v = 0;
  while (n--) v = (v << 1) | (unsigned)cats_vp8d_read(b, 128);
  return v;
}

static inline int cats_vp8d_signed(cats_vp8d_bd *b, int n)
{
  int v = (int)cats_vp8d_lit(b, n);
  return cats_vp8d_read(b, 128) ? -v : v;
}

static inline int cats_vp8d_tree(cats_vp8d_bd *b, const int8_t *tree, const uint8_t *prob)
{
  int i = 0;
  while ((i = tree[i + cats_vp8d_read(b, prob[i >> 1])]) > 0) {}
  return -i;
}

static const int8_t cats_vp8d_kf_ymode_tree[8] = {-CATS_VP8D_B, 2, 4, 6, -CATS_VP8D_DC, -CATS_VP8D_V, -CATS_VP8D_H, -CATS_VP8D_TM};
static const int8_t cats_vp8d_ymode_tree[8] = {-CATS_VP8D_DC, 2, 4, 6, -CATS_VP8D_V, -CATS_VP8D_H, -CATS_VP8D_TM, -CATS_VP8D_B};
static const int8_t cats_vp8d_uvmode_tree[6] = {-CATS_VP8D_DC, 2, -CATS_VP8D_V, 4, -CATS_VP8D_H, -CATS_VP8D_TM};
static const int8_t cats_vp8d_bmode_tree[18] = {
  -CATS_VP8D_B_DC, 2, -CATS_VP8D_B_TM, 4, -CATS_VP8D_B_VE, 6, 8, 12, -CATS_VP8D_B_HE, 10,
  -CATS_VP8D_B_RD, -CATS_VP8D_B_VR, -CATS_VP8D_B_LD, 14, -CATS_VP8D_B_VL, 16, -CATS_VP8D_B_HD, -CATS_VP8D_B_HU};
static const uint8_t cats_vp8d_kf_ymode_prob[4] = {145, 156, 163, 128};
static const uint8_t cats_vp8d_kf_uv_prob[3] = {142, 114, 183};
static const uint8_t cats_vp8d_def_ymode_prob[4] = {112, 86, 140, 37};
static const uint8_t cats_vp8d_def_uv_prob[3] = {162, 101, 204};
static const uint8_t cats_vp8d_bmode_prob[9] = {120, 90, 79, 133, 87, 85, 80, 111, 151};
static const uint8_t cats_vp8d_mode_ctx[6][4] = {
  {7, 1, 1, 143}, {14, 18, 14, 107}, {135, 64, 57, 68}, {60, 56, 128, 65}, {159, 134, 128, 34}, {234, 188, 128, 28}};
static const uint8_t cats_vp8d_sub_mv_prob[5][3] = {{147, 136, 18}, {106, 145, 1}, {179, 121, 1}, {223, 1, 34}, {208, 1, 1}};
static const uint8_t cats_vp8d_split_prob[3] = {110, 111, 150};
static const uint8_t cats_vp8d_def_mv[2][19] = {
  {162, 128, 225, 146, 172, 147, 214, 39, 156, 128, 129, 132, 75, 145, 178, 206, 239, 254, 254},
  {164, 128, 204, 170, 119, 235, 140, 230, 228, 128, 130, 130, 74, 148, 180, 203, 236, 254, 254}};
static const uint8_t cats_vp8d_mv_update[2][19] = {
  {237, 246, 253, 253, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 250, 250, 252, 254, 254},
  {231, 243, 245, 253, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 251, 251, 254, 254, 254}};
static const int8_t cats_vp8d_small_mv_tree[14] = {2, 8, 4, 6, -0, -1, -2, -3, 10, 12, -4, -5, -6, -7};
/* split layouts: block -> partition index */
static const uint8_t cats_vp8d_split_map[4][16] = {
  {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1},
  {0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1},
  {0, 0, 1, 1, 0, 0, 1, 1, 2, 2, 3, 3, 2, 2, 3, 3},
  {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15}};
static const uint8_t cats_vp8d_split_count[4] = {2, 2, 4, 16};
static const uint8_t cats_vp8d_band17[17] = {0, 1, 2, 3, 6, 4, 5, 6, 6, 6, 6, 6, 6, 6, 6, 7, 0};
static const uint8_t cats_vp8d_cat3[] = {173, 148, 140, 0};
static const uint8_t cats_vp8d_cat4[] = {176, 155, 140, 135, 0};
static const uint8_t cats_vp8d_cat5[] = {180, 157, 141, 134, 130, 0};
static const uint8_t cats_vp8d_cat6[] = {254, 254, 243, 230, 196, 177, 153, 140, 133, 130, 129, 0};
static const uint8_t *const cats_vp8d_cat3456[4] = {cats_vp8d_cat3, cats_vp8d_cat4, cats_vp8d_cat5, cats_vp8d_cat6};
static const int8_t cats_vp8d_sixtap[8][6] = {
  {0, 0, 128, 0, 0, 0}, {0, -6, 123, 12, -1, 0}, {2, -11, 108, 36, -8, 1}, {0, -9, 93, 50, -6, 0},
  {3, -16, 77, 77, -16, 3}, {0, -6, 50, 93, -9, 0}, {1, -8, 36, 108, -11, 2}, {0, -1, 12, 123, -6, 0}};

typedef struct { int16_t row, col; } cats_vp8d_mv;

typedef struct {
  uint8_t ymode, uvmode, ref, segment, skip, has_coeffs;
  cats_vp8d_mv mv;
  uint8_t bmode[16];
  cats_vp8d_mv bmv[16];
} cats_vp8d_mb;

typedef struct {
  uint8_t *plane[3];
  unsigned stride[3];
  int refs;
} cats_vp8d_frame;

typedef struct {
  uint8_t coef[4][8][3][11];
  uint8_t mv[2][19];
  uint8_t ymode[4], uvmode[3];
} cats_vp8d_probs;

typedef struct {
  unsigned width, height, mbw, mbh;
  int have_key;
  cats_vp8d_probs probs, saved;
  cats_vp8d_frame *fr[CATS_VP8D_MAXREF]; /* 0 current, 1 last, 2 golden, 3 altref */
  int sign_bias[4];
  int seg_enabled, seg_update_map, seg_abs;
  int8_t seg_quant[4], seg_lf[4];
  uint8_t seg_prob[3];
  int lf_delta_enabled;
  int8_t ref_lf[4], mode_lf[4];
  int filter_type, filter_level, sharpness;
  int version;
  int key_frame, show_frame;
  int q_index, qd[5];
  int mb_no_coeff_skip, prob_skip;
  int prob_intra, prob_last, prob_gf;
  cats_vp8d_mb *mb;      /* (mbw + 1) * (mbh + 1) with a border row/column at index 0 */
  uint8_t *segmap;
  uint8_t *above_nz;     /* mbw * 9: 4 Y, 2 U, 2 V, 1 Y2 */
  uint8_t left_nz[9];
  int16_t (*coef)[25][16];
} cats_vp8d;

static inline cats_vp8d_mb *cats_vp8d_at(const cats_vp8d *d, int mx, int my)
{
  return d->mb + (size_t)(my + 1) * (d->mbw + 1) + (size_t)(mx + 1);
}

static inline void cats_vp8d_frame_release(cats_vp8d_frame **f)
{
  if (*f && --(*f)->refs <= 0) {
    free((*f)->plane[0]);
    free(*f);
  }
  *f = NULL;
}

static inline cats_vp8d_frame *cats_vp8d_frame_new(unsigned aw, unsigned ah)
{
  cats_vp8d_frame *f = (cats_vp8d_frame *)calloc(1, sizeof *f);
  size_t ys = (size_t)aw * ah, cs = (size_t)(aw / 2) * (ah / 2);
  if (!f) return NULL;
  f->plane[0] = (uint8_t *)calloc(ys + 2 * cs + 16, 1);
  if (!f->plane[0]) { free(f); return NULL; }
  f->plane[1] = f->plane[0] + ys;
  f->plane[2] = f->plane[1] + cs;
  f->stride[0] = aw;
  f->stride[1] = f->stride[2] = aw / 2;
  f->refs = 1;
  return f;
}

static inline void cats_vp8d_free(cats_vp8d *d)
{
  if (!d) return;
  for (int i = 0; i < CATS_VP8D_MAXREF; i++) cats_vp8d_frame_release(&d->fr[i]);
  free(d->mb);
  free(d->segmap);
  free(d->above_nz);
  free(d->coef);
  free(d);
}

static inline void cats_vp8d_default_probs(cats_vp8d_probs *p)
{
  memcpy(p->coef, cats_vpx__default, sizeof p->coef);
  memcpy(p->mv, cats_vp8d_def_mv, sizeof p->mv);
  memcpy(p->ymode, cats_vp8d_def_ymode_prob, 4);
  memcpy(p->uvmode, cats_vp8d_def_uv_prob, 3);
}

static inline int cats_vp8d_resize(cats_vp8d *d, unsigned w, unsigned h)
{
  unsigned mbw = (w + 15) / 16, mbh = (h + 15) / 16;
  for (int i = 0; i < CATS_VP8D_MAXREF; i++) cats_vp8d_frame_release(&d->fr[i]);
  free(d->mb); free(d->segmap); free(d->above_nz);
  d->mb = NULL; d->segmap = NULL; d->above_nz = NULL;
  d->width = w; d->height = h; d->mbw = mbw; d->mbh = mbh;
  d->mb = (cats_vp8d_mb *)calloc((size_t)(mbw + 1) * (mbh + 1), sizeof *d->mb);
  d->segmap = (uint8_t *)calloc((size_t)mbw * mbh, 1);
  d->above_nz = (uint8_t *)calloc((size_t)mbw * 9, 1);
  if (!d->mb || !d->segmap || !d->above_nz) return 0;
  return 1;
}

/* ---- residual decoding ---- */
static inline int cats_vp8d_large(cats_vp8d_bd *b, const uint8_t *p)
{
  int v;
  if (!cats_vp8d_read(b, p[3])) {
    if (!cats_vp8d_read(b, p[4])) v = 2;
    else v = 3 + cats_vp8d_read(b, p[5]);
  } else if (!cats_vp8d_read(b, p[6])) {
    if (!cats_vp8d_read(b, p[7])) v = 5 + cats_vp8d_read(b, 159);
    else { v = 7 + 2 * cats_vp8d_read(b, 165); v += cats_vp8d_read(b, 145); }
  } else {
    int bit1 = cats_vp8d_read(b, p[8]);
    int bit0 = cats_vp8d_read(b, p[9 + bit1]);
    int cat = 2 * bit1 + bit0;
    const uint8_t *t = cats_vp8d_cat3456[cat];
    v = 0;
    for (; *t; ++t) v += v + cats_vp8d_read(b, *t);
    v += 3 + (8 << cat);
  }
  return v;
}

static inline int cats_vp8d_block_tokens(cats_vp8d_bd *b, uint8_t (*prob)[3][11], int ctx, int first, const int dq[2], int16_t *out)
{
  int n = first;
  const uint8_t *p = prob[cats_vp8d_band17[n]][ctx];
  for (; n < 16; ++n) {
    if (!cats_vp8d_read(b, p[0])) return n;
    while (!cats_vp8d_read(b, p[1])) {
      p = prob[cats_vp8d_band17[++n]][0];
      if (n == 16) return 16;
    }
    {
      uint8_t (*pc)[11] = prob[cats_vp8d_band17[n + 1]];
      int v;
      if (!cats_vp8d_read(b, p[2])) { v = 1; p = pc[1]; }
      else { v = cats_vp8d_large(b, p); p = pc[2]; }
      if (cats_vp8d_read(b, 128)) v = -v;
      out[cats_vpx__zig[n]] = (int16_t)(v * dq[n > 0]);
    }
  }
  return 16;
}

static inline int cats_vp8d_clampq(int q) { return q < 0 ? 0 : q > 127 ? 127 : q; }

static inline void cats_vp8d_dequant(const cats_vp8d *d, int seg, int dq[3][2])
{
  int q = d->q_index;
  if (d->seg_enabled) q = d->seg_abs ? d->seg_quant[seg] : q + d->seg_quant[seg];
  q = cats_vp8d_clampq(q);
  /* 0..1 y1, 2..3 y2, 4..5 uv (dc, ac) laid out as dq[plane][dc/ac] */
  dq[0][0] = cats_vpx__dc[cats_vp8d_clampq(q + d->qd[0])];
  dq[0][1] = cats_vpx__ac[q];
  dq[1][0] = cats_vpx__dc[cats_vp8d_clampq(q + d->qd[1])] * 2;
  dq[1][1] = cats_vpx__ac[cats_vp8d_clampq(q + d->qd[2])] * 155 / 100;
  if (dq[1][1] < 8) dq[1][1] = 8;
  dq[2][0] = cats_vpx__dc[cats_vp8d_clampq(q + d->qd[3])];
  if (dq[2][0] > 132) dq[2][0] = 132;
  dq[2][1] = cats_vpx__ac[cats_vp8d_clampq(q + d->qd[4])];
}

static inline void cats_vp8d_iwht(const int16_t *in, int16_t *out)
{
  int tmp[16], i;
  for (i = 0; i < 4; i++) {
    int a1 = in[i] + in[12 + i], b1 = in[4 + i] + in[8 + i], c1 = in[4 + i] - in[8 + i], d1 = in[i] - in[12 + i];
    tmp[i] = a1 + b1; tmp[4 + i] = c1 + d1; tmp[8 + i] = a1 - b1; tmp[12 + i] = d1 - c1;
  }
  for (i = 0; i < 4; i++) {
    int a1 = tmp[4 * i] + tmp[4 * i + 3], b1 = tmp[4 * i + 1] + tmp[4 * i + 2];
    int c1 = tmp[4 * i + 1] - tmp[4 * i + 2], d1 = tmp[4 * i] - tmp[4 * i + 3];
    out[4 * i] = (int16_t)((a1 + b1 + 3) >> 3);
    out[4 * i + 1] = (int16_t)((c1 + d1 + 3) >> 3);
    out[4 * i + 2] = (int16_t)((a1 - b1 + 3) >> 3);
    out[4 * i + 3] = (int16_t)((d1 - c1 + 3) >> 3);
  }
}

static inline uint8_t cats_vp8d_clip8(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

static inline void cats_vp8d_idct_add(const int16_t *in, uint8_t *dst, unsigned stride)
{
  int tmp[16], i;
  for (i = 0; i < 4; i++) {
    int a1 = in[i] + in[8 + i], b1 = in[i] - in[8 + i];
    int t1 = (in[4 + i] * 35468) >> 16, t2 = in[12 + i] + ((in[12 + i] * 20091) >> 16);
    int c1 = t1 - t2;
    t1 = in[4 + i] + ((in[4 + i] * 20091) >> 16);
    t2 = (in[12 + i] * 35468) >> 16;
    {
      int d1 = t1 + t2;
      tmp[i] = (int16_t)(a1 + d1); tmp[12 + i] = (int16_t)(a1 - d1);
      tmp[4 + i] = (int16_t)(b1 + c1); tmp[8 + i] = (int16_t)(b1 - c1);
    }
  }
  for (i = 0; i < 4; i++) {
    const int *ip = tmp + 4 * i;
    int a1 = ip[0] + ip[2], b1 = ip[0] - ip[2];
    int t1 = (ip[1] * 35468) >> 16, t2 = ip[3] + ((ip[3] * 20091) >> 16);
    int c1 = t1 - t2;
    t1 = ip[1] + ((ip[1] * 20091) >> 16);
    t2 = (ip[3] * 35468) >> 16;
    {
      int d1 = t1 + t2;
      uint8_t *o = dst + (size_t)i * stride;
      o[0] = cats_vp8d_clip8(o[0] + ((a1 + d1 + 4) >> 3));
      o[3] = cats_vp8d_clip8(o[3] + ((a1 - d1 + 4) >> 3));
      o[1] = cats_vp8d_clip8(o[1] + ((b1 + c1 + 4) >> 3));
      o[2] = cats_vp8d_clip8(o[2] + ((b1 - c1 + 4) >> 3));
    }
  }
}
/* ---- mode / motion vector parsing ---- */
static inline int cats_vp8d_mv_comp(cats_vp8d_bd *b, const uint8_t *p)
{
  int a = 0;
  if (cats_vp8d_read(b, p[0])) {
    int i;
    for (i = 0; i < 3; i++) a += cats_vp8d_read(b, p[9 + i]) << i;
    for (i = 9; i > 3; i--) a += cats_vp8d_read(b, p[9 + i]) << i;
    if (!(a & 0xfff0) || cats_vp8d_read(b, p[9 + 3])) a += 8;
  } else {
    a = cats_vp8d_tree(b, cats_vp8d_small_mv_tree, p + 2);
  }
  return a && cats_vp8d_read(b, p[1]) ? -a : a;
}

static inline cats_vp8d_mv cats_vp8d_read_mv(cats_vp8d *d, cats_vp8d_bd *b)
{
  cats_vp8d_mv m;
  m.row = (int16_t)(cats_vp8d_mv_comp(b, d->probs.mv[0]) * 2);
  m.col = (int16_t)(cats_vp8d_mv_comp(b, d->probs.mv[1]) * 2);
  return m;
}

static inline int cats_vp8d_mv_eq(cats_vp8d_mv a, cats_vp8d_mv b) { return a.row == b.row && a.col == b.col; }
static inline int cats_vp8d_mv_zero(cats_vp8d_mv a) { return !a.row && !a.col; }

static inline cats_vp8d_mv cats_vp8d_clamp_mv(cats_vp8d_mv m, int mx, int my, const cats_vp8d *d)
{
  int l = -(mx * 16 << 3) - (16 << 3), r = (((int)d->mbw - 1 - mx) * 16 << 3) + (16 << 3);
  int t = -(my * 16 << 3) - (16 << 3), bt = (((int)d->mbh - 1 - my) * 16 << 3) + (16 << 3);
  if (m.col < l) m.col = (int16_t)l; else if (m.col > r) m.col = (int16_t)r;
  if (m.row < t) m.row = (int16_t)t; else if (m.row > bt) m.row = (int16_t)bt;
  return m;
}

static inline cats_vp8d_mv cats_vp8d_bias(const cats_vp8d *d, const cats_vp8d_mb *n, int ref)
{
  cats_vp8d_mv m = n->mv;
  if (d->sign_bias[n->ref] != d->sign_bias[ref]) { m.row = (int16_t)-m.row; m.col = (int16_t)-m.col; }
  return m;
}

static inline void cats_vp8d_parse_mb(cats_vp8d *d, cats_vp8d_bd *b, int mx, int my)
{
  cats_vp8d_mb *mb = cats_vp8d_at(d, mx, my);
  cats_vp8d_mb *above = mb - (d->mbw + 1), *left = mb - 1;
  int i;
  memset(mb, 0, sizeof *mb);
  if (d->seg_update_map) {
    int s;
    if (cats_vp8d_read(b, d->seg_prob[0])) s = 2 + cats_vp8d_read(b, d->seg_prob[2]);
    else s = cats_vp8d_read(b, d->seg_prob[1]);
    d->segmap[(size_t)my * d->mbw + mx] = (uint8_t)s;
  }
  mb->segment = d->seg_enabled ? d->segmap[(size_t)my * d->mbw + mx] : 0;
  mb->skip = d->mb_no_coeff_skip ? (uint8_t)cats_vp8d_read(b, (unsigned)d->prob_skip) : 0;
  if (d->key_frame) {
    mb->ref = 0;
    mb->ymode = (uint8_t)cats_vp8d_tree(b, cats_vp8d_kf_ymode_tree, cats_vp8d_kf_ymode_prob);
    if (mb->ymode == CATS_VP8D_B) {
      for (i = 0; i < 16; i++) {
        int a = i < 4 ? above->bmode[12 + i] : mb->bmode[i - 4];
        int l = (i & 3) == 0 ? left->bmode[i + 3] : mb->bmode[i - 1];
        mb->bmode[i] = (uint8_t)cats_vp8d_tree(b, cats_vp8d_bmode_tree, cats_vp8d_kf_bmode[a][l]);
      }
    } else {
      static const uint8_t map[4] = {CATS_VP8D_B_DC, CATS_VP8D_B_VE, CATS_VP8D_B_HE, CATS_VP8D_B_TM};
      memset(mb->bmode, map[mb->ymode], 16);
    }
    mb->uvmode = (uint8_t)cats_vp8d_tree(b, cats_vp8d_uvmode_tree, cats_vp8d_kf_uv_prob);
    return;
  }
  if (!cats_vp8d_read(b, (unsigned)d->prob_intra)) {
    mb->ref = 0;
    mb->ymode = (uint8_t)cats_vp8d_tree(b, cats_vp8d_ymode_tree, d->probs.ymode);
    if (mb->ymode == CATS_VP8D_B) {
      for (i = 0; i < 16; i++) mb->bmode[i] = (uint8_t)cats_vp8d_tree(b, cats_vp8d_bmode_tree, cats_vp8d_bmode_prob);
    }
    mb->uvmode = (uint8_t)cats_vp8d_tree(b, cats_vp8d_uvmode_tree, d->probs.uvmode);
    return;
  }
  {
    int ref = 1, cnt[4] = {0, 0, 0, 0};
    cats_vp8d_mv near_mvs[4], best, nearest, nearv;
    cats_vp8d_mv *mvp = near_mvs;
    int *cntx = cnt;
    uint8_t p[4];
    if (cats_vp8d_read(b, (unsigned)d->prob_last)) ref = 2 + cats_vp8d_read(b, (unsigned)d->prob_gf);
    mb->ref = (uint8_t)ref;
    memset(near_mvs, 0, sizeof near_mvs);
    if (above->ref) {
      if (!cats_vp8d_mv_zero(above->mv)) { *++mvp = cats_vp8d_bias(d, above, ref); ++cntx; }
      *cntx += 2;
    }
    if (left->ref) {
      if (!cats_vp8d_mv_zero(left->mv)) {
        cats_vp8d_mv t = cats_vp8d_bias(d, left, ref);
        if (!cats_vp8d_mv_eq(t, *mvp)) { *++mvp = t; ++cntx; }
        *cntx += 2;
      } else cnt[0] += 2;
    }
    {
      cats_vp8d_mb *al = above - 1;
      if (al->ref) {
        if (!cats_vp8d_mv_zero(al->mv)) {
          cats_vp8d_mv t = cats_vp8d_bias(d, al, ref);
          if (!cats_vp8d_mv_eq(t, *mvp)) { *++mvp = t; ++cntx; }
          *cntx += 1;
        } else cnt[0] += 1;
      }
      if (cnt[3] && cats_vp8d_mv_eq(*mvp, near_mvs[1])) cnt[1] += 1;
      cnt[3] = ((above->ymode == CATS_VP8D_SPLIT) + (left->ymode == CATS_VP8D_SPLIT)) * 2 + (al->ymode == CATS_VP8D_SPLIT);
    }
    if (cnt[2] > cnt[1]) {
      int t = cnt[1]; cnt[1] = cnt[2]; cnt[2] = t;
      { cats_vp8d_mv tm = near_mvs[1]; near_mvs[1] = near_mvs[2]; near_mvs[2] = tm; }
    }
    if (cnt[1] >= cnt[0]) near_mvs[0] = near_mvs[1];
    best = cats_vp8d_clamp_mv(near_mvs[0], mx, my, d);
    nearest = cats_vp8d_clamp_mv(near_mvs[1], mx, my, d);
    nearv = cats_vp8d_clamp_mv(near_mvs[2], mx, my, d);
    for (i = 0; i < 4; i++) p[i] = cats_vp8d_mode_ctx[cnt[i]][i];
    if (!cats_vp8d_read(b, p[0])) mb->ymode = CATS_VP8D_ZERO;
    else if (!cats_vp8d_read(b, p[1])) { mb->ymode = CATS_VP8D_NEAREST; mb->mv = nearest; }
    else if (!cats_vp8d_read(b, p[2])) { mb->ymode = CATS_VP8D_NEAR; mb->mv = nearv; }
    else if (!cats_vp8d_read(b, p[3])) {
      cats_vp8d_mv r = cats_vp8d_read_mv(d, b);
      mb->ymode = CATS_VP8D_NEW;
      mb->mv.row = (int16_t)(r.row + best.row);
      mb->mv.col = (int16_t)(r.col + best.col);
    } else {
      int part = cats_vp8d_read(b, cats_vp8d_split_prob[0]) ? (cats_vp8d_read(b, cats_vp8d_split_prob[1]) ? 2 + 0 : 0) : 3;
      int k, n;
      /* tree: MV_16 = "0", quarters = "10", top_bottom = "110", left_right = "111" */
      if (part == 2) part = cats_vp8d_read(b, cats_vp8d_split_prob[2]) ? 1 : 0;
      else if (part == 0) part = 2;
      mb->ymode = CATS_VP8D_SPLIT;
      n = cats_vp8d_split_count[part];
      for (k = 0; k < n; k++) {
        int first = 0, ctx, sub;
        cats_vp8d_mv lm, am, v;
        while (cats_vp8d_split_map[part][first] != k) first++;
        if (first & 3) lm = mb->bmv[first - 1];
        else lm = left->ymode == CATS_VP8D_SPLIT ? left->bmv[first + 3] : left->mv;
        if (first >> 2) am = mb->bmv[first - 4];
        else am = above->ymode == CATS_VP8D_SPLIT ? above->bmv[first + 12] : above->mv;
        {
          int lez = cats_vp8d_mv_zero(lm), aez = cats_vp8d_mv_zero(am), lea = cats_vp8d_mv_eq(lm, am);
          ctx = lea && lez ? 4 : lea ? 3 : aez ? 2 : lez ? 1 : 0;
        }
        if (!cats_vp8d_read(b, cats_vp8d_sub_mv_prob[ctx][0])) sub = 0;
        else if (!cats_vp8d_read(b, cats_vp8d_sub_mv_prob[ctx][1])) sub = 1;
        else if (!cats_vp8d_read(b, cats_vp8d_sub_mv_prob[ctx][2])) sub = 2;
        else sub = 3;
        if (sub == 0) v = lm;
        else if (sub == 1) v = am;
        else if (sub == 2) { v.row = 0; v.col = 0; }
        else {
          cats_vp8d_mv r = cats_vp8d_read_mv(d, b);
          v.row = (int16_t)(r.row + best.row);
          v.col = (int16_t)(r.col + best.col);
        }
        for (i = 0; i < 16; i++) if (cats_vp8d_split_map[part][i] == k) mb->bmv[i] = v;
      }
      mb->mv = mb->bmv[15];
    }
    if (mb->ymode != CATS_VP8D_SPLIT) for (i = 0; i < 16; i++) mb->bmv[i] = mb->mv;
  }
}

/* ---- intra prediction ---- */
static inline int cats_vp8d_px(const cats_vp8d_frame *f, int plane, int x, int y, int aw)
{
  if (y < 0) return 127;
  if (x < 0) return 129;
  if (x >= aw) x = aw - 1;
  return f->plane[plane][(size_t)y * f->stride[plane] + (unsigned)x];
}

static inline void cats_vp8d_pred_block(cats_vp8d_frame *f, int plane, int x0, int y0, int n, int mode, int aw, int avail_top, int avail_left)
{
  uint8_t *dst = f->plane[plane] + (size_t)y0 * f->stride[plane] + (unsigned)x0;
  unsigned st = f->stride[plane];
  int i, j, v = 0;
  int shift = n == 16 ? 3 : 2;
  switch (mode) {
    case CATS_VP8D_DC: {
      int sum = 0, cnt = 0;
      if (avail_top) { for (i = 0; i < n; i++) sum += dst[i - (int)st]; cnt++; }
      if (avail_left) { for (i = 0; i < n; i++) sum += dst[(int)st * i - 1]; cnt++; }
      if (cnt == 2) v = (sum + n) >> (shift + 2);
      else if (cnt == 1) v = (sum + (n >> 1)) >> (shift + 1);
      else v = 128;
      for (j = 0; j < n; j++) memset(dst + (size_t)j * st, v, (size_t)n);
      break;
    }
    case CATS_VP8D_V:
      for (j = 0; j < n; j++) for (i = 0; i < n; i++) dst[(size_t)j * st + i] = (uint8_t)cats_vp8d_px(f, plane, x0 + i, y0 - 1, aw);
      break;
    case CATS_VP8D_H:
      for (j = 0; j < n; j++) for (i = 0; i < n; i++) dst[(size_t)j * st + i] = (uint8_t)cats_vp8d_px(f, plane, x0 - 1, y0 + j, aw);
      break;
    default: {
      int p = cats_vp8d_px(f, plane, x0 - 1, y0 - 1, aw);
      for (j = 0; j < n; j++) {
        int l = cats_vp8d_px(f, plane, x0 - 1, y0 + j, aw);
        for (i = 0; i < n; i++) dst[(size_t)j * st + i] = cats_vp8d_clip8(l + cats_vp8d_px(f, plane, x0 + i, y0 - 1, aw) - p);
      }
    }
  }
}

static inline int cats_vp8d_avg3(int x, int y, int z) { return (x + y + y + z + 2) >> 2; }
static inline int cats_vp8d_avg2(int x, int y) { return (x + y + 1) >> 1; }

/* 4x4 subblock prediction; A[-1..7] above (A[-1] = corner), L[0..3] left */
static inline void cats_vp8d_pred4(uint8_t *dst, unsigned st, int mode, const int *A, const int *L)
{
  int B[4][4], E[9], r, c;
  E[0] = L[3]; E[1] = L[2]; E[2] = L[1]; E[3] = L[0]; E[4] = A[-1];
  E[5] = A[0]; E[6] = A[1]; E[7] = A[2]; E[8] = A[3];
#define AV3(p) cats_vp8d_avg3((p)[-1], (p)[0], (p)[1])
#define AV2(p) cats_vp8d_avg2((p)[0], (p)[1])
  switch (mode) {
    case CATS_VP8D_B_DC: {
      int v = 4;
      for (c = 0; c < 4; c++) v += A[c] + L[c];
      v >>= 3;
      for (r = 0; r < 4; r++) for (c = 0; c < 4; c++) B[r][c] = v;
      break;
    }
    case CATS_VP8D_B_TM:
      for (r = 0; r < 4; r++) for (c = 0; c < 4; c++) B[r][c] = cats_vp8d_clip8(L[r] + A[c] - A[-1]);
      break;
    case CATS_VP8D_B_VE:
      for (c = 0; c < 4; c++) { int v = AV3(A + c); B[0][c] = B[1][c] = B[2][c] = B[3][c] = v; }
      break;
    case CATS_VP8D_B_HE: {
      int Lm[6];
      Lm[0] = A[-1]; Lm[1] = L[0]; Lm[2] = L[1]; Lm[3] = L[2]; Lm[4] = L[3]; Lm[5] = L[3];
      for (r = 0; r < 4; r++) { int v = cats_vp8d_avg3(Lm[r], Lm[r + 1], Lm[r + 2]); B[r][0] = B[r][1] = B[r][2] = B[r][3] = v; }
      break;
    }
    case CATS_VP8D_B_LD:
      B[0][0] = AV3(A + 1);
      B[0][1] = B[1][0] = AV3(A + 2);
      B[0][2] = B[1][1] = B[2][0] = AV3(A + 3);
      B[0][3] = B[1][2] = B[2][1] = B[3][0] = AV3(A + 4);
      B[1][3] = B[2][2] = B[3][1] = AV3(A + 5);
      B[2][3] = B[3][2] = AV3(A + 6);
      B[3][3] = cats_vp8d_avg3(A[6], A[7], A[7]);
      break;
    case CATS_VP8D_B_RD:
      B[3][0] = AV3(E + 1);
      B[3][1] = B[2][0] = AV3(E + 2);
      B[3][2] = B[2][1] = B[1][0] = AV3(E + 3);
      B[3][3] = B[2][2] = B[1][1] = B[0][0] = AV3(E + 4);
      B[2][3] = B[1][2] = B[0][1] = AV3(E + 5);
      B[1][3] = B[0][2] = AV3(E + 6);
      B[0][3] = AV3(E + 7);
      break;
    case CATS_VP8D_B_VR:
      B[3][0] = AV3(E + 2);
      B[2][0] = AV3(E + 3);
      B[3][1] = B[1][0] = AV3(E + 4);
      B[2][1] = B[0][0] = AV2(E + 4);
      B[3][2] = B[1][1] = AV3(E + 5);
      B[2][2] = B[0][1] = AV2(E + 5);
      B[3][3] = B[1][2] = AV3(E + 6);
      B[2][3] = B[0][2] = AV2(E + 6);
      B[1][3] = AV3(E + 7);
      B[0][3] = AV2(E + 7);
      break;
    case CATS_VP8D_B_VL:
      B[0][0] = AV2(A);
      B[1][0] = AV3(A + 1);
      B[2][0] = B[0][1] = AV2(A + 1);
      B[1][1] = B[3][0] = AV3(A + 2);
      B[2][1] = B[0][2] = AV2(A + 2);
      B[3][1] = B[1][2] = AV3(A + 3);
      B[2][2] = B[0][3] = AV2(A + 3);
      B[3][2] = B[1][3] = AV3(A + 4);
      B[2][3] = AV3(A + 5);
      B[3][3] = AV3(A + 6);
      break;
    case CATS_VP8D_B_HD:
      B[3][0] = AV2(E);
      B[3][1] = AV3(E + 1);
      B[2][0] = B[3][2] = AV2(E + 1);
      B[2][1] = B[3][3] = AV3(E + 2);
      B[2][2] = B[1][0] = AV2(E + 2);
      B[2][3] = B[1][1] = AV3(E + 3);
      B[1][2] = B[0][0] = AV2(E + 3);
      B[1][3] = B[0][1] = AV3(E + 4);
      B[0][2] = AV3(E + 5);
      B[0][3] = AV3(E + 6);
      break;
    default: /* HU */
      B[0][0] = AV2(L);
      B[0][1] = AV3(L + 1);
      B[0][2] = B[1][0] = AV2(L + 1);
      B[0][3] = B[1][1] = AV3(L + 2);
      B[1][2] = B[2][0] = AV2(L + 2);
      B[1][3] = B[2][1] = cats_vp8d_avg3(L[2], L[3], L[3]);
      B[2][2] = B[2][3] = B[3][0] = B[3][1] = B[3][2] = B[3][3] = L[3];
      break;
  }
#undef AV3
#undef AV2
  for (r = 0; r < 4; r++) for (c = 0; c < 4; c++) dst[(size_t)r * st + c] = (uint8_t)B[r][c];
}

/* ---- inter prediction ---- */
/* predict a w x h block at (x,y) of plane from ref with motion vector in 1/8 sample units */
static inline void cats_vp8d_inter_block(const cats_vp8d *d, const cats_vp8d_frame *ref, int plane, uint8_t *dst, unsigned dst_stride,
                                         int x, int y, int w, int h, int mvx, int mvy, int pw, int ph)
{
  int fx = mvx & 7, fy = mvy & 7;
  int sx = x + (mvx >> 3), sy = y + (mvy >> 3);
  uint8_t patch[(16 + 5) * (16 + 5)];
  const uint8_t *src;
  unsigned sst;
  int i, j;
  int need_x = fx ? 5 : 0, need_y = fy ? 5 : 0;
  int x0 = sx - (fx ? 2 : 0), y0 = sy - (fy ? 2 : 0);
  int pwid = w + need_x, phgt = h + need_y;
  if (x0 >= 0 && y0 >= 0 && x0 + pwid <= pw && y0 + phgt <= ph) {
    src = ref->plane[plane] + (size_t)y0 * ref->stride[plane] + (unsigned)x0;
    sst = ref->stride[plane];
  } else {
    for (j = 0; j < phgt; j++) {
      int yy = y0 + j;
      yy = yy < 0 ? 0 : yy >= ph ? ph - 1 : yy;
      for (i = 0; i < pwid; i++) {
        int xx = x0 + i;
        xx = xx < 0 ? 0 : xx >= pw ? pw - 1 : xx;
        patch[j * (16 + 5) + i] = ref->plane[plane][(size_t)yy * ref->stride[plane] + (unsigned)xx];
      }
    }
    src = patch;
    sst = 16 + 5;
  }
  if (!fx && !fy) {
    for (j = 0; j < h; j++) memcpy(dst + (size_t)j * dst_stride, src + (size_t)j * sst, (size_t)w);
    return;
  }
  {
    int tmp[(16 + 5) * 16];
    const uint8_t *s0 = src; /* points at (x0, y0) */
    if (d->version == 0) {
      const int8_t *hf = cats_vp8d_sixtap[fx], *vf = cats_vp8d_sixtap[fy];
      for (j = 0; j < h + need_y; j++) {
        for (i = 0; i < w; i++) {
          int a;
          if (fx) {
            const uint8_t *p = s0 + (size_t)j * sst + i;
            a = p[0] * hf[0] + p[1] * hf[1] + p[2] * hf[2] + p[3] * hf[3] + p[4] * hf[4] + p[5] * hf[5];
            tmp[j * 16 + i] = cats_vp8d_clip8((a + 64) >> 7);
          } else tmp[j * 16 + i] = s0[(size_t)j * sst + i];
        }
      }
      for (j = 0; j < h; j++) {
        for (i = 0; i < w; i++) {
          if (fy) {
            const int *p = tmp + j * 16 + i;
            int a = p[0] * vf[0] + p[16] * vf[1] + p[32] * vf[2] + p[48] * vf[3] + p[64] * vf[4] + p[80] * vf[5];
            dst[(size_t)j * dst_stride + i] = cats_vp8d_clip8((a + 64) >> 7);
          } else dst[(size_t)j * dst_stride + i] = (uint8_t)tmp[(j) * 16 + i];
        }
      }
    } else {
      /* bilinear: source origin is (sx, sy); the patch holds exactly w+1 / h+1 samples starting there when fractional */
      int hx = fx, hy = fy;
      for (j = 0; j < h + 1; j++) {
        for (i = 0; i < w; i++) {
          const uint8_t *p = ref->plane[plane];
          int a, b;
          int xx = sx + i, yy = sy + j;
          int xx1 = xx + 1;
          yy = yy < 0 ? 0 : yy >= ph ? ph - 1 : yy;
          xx = xx < 0 ? 0 : xx >= pw ? pw - 1 : xx;
          xx1 = xx1 < 0 ? 0 : xx1 >= pw ? pw - 1 : xx1;
          a = p[(size_t)yy * ref->stride[plane] + (unsigned)xx];
          b = p[(size_t)yy * ref->stride[plane] + (unsigned)xx1];
          tmp[j * 16 + i] = (a * (128 - hx * 16) + b * (hx * 16) + 64) >> 7;
        }
      }
      for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
          dst[(size_t)j * dst_stride + i] = (uint8_t)((tmp[j * 16 + i] * (128 - hy * 16) + tmp[(j + 1) * 16 + i] * (hy * 16) + 64) >> 7);
    }
  }
}
/* ---- loop filter ---- */
static inline int cats_vp8d_c8(int v) { return v < -128 ? -128 : v > 127 ? 127 : v; }

static inline void cats_vp8d_lf_common(int outer, uint8_t *p, ptrdiff_t s)
{
  int p1 = p[-2 * s] - 128, p0 = p[-s] - 128, q0 = p[0] - 128, q1 = p[s] - 128;
  int a = cats_vp8d_c8((outer ? cats_vp8d_c8(p1 - q1) : 0) + 3 * (q0 - p0));
  int b = cats_vp8d_c8(a + 3) >> 3;
  a = cats_vp8d_c8(a + 4) >> 3;
  p[0] = (uint8_t)(cats_vp8d_c8(q0 - a) + 128);
  p[-s] = (uint8_t)(cats_vp8d_c8(p0 + b) + 128);
}

static inline void cats_vp8d_lf_simple(uint8_t *p, ptrdiff_t s, int edge_limit)
{
  int p1 = p[-2 * s], p0 = p[-s], q0 = p[0], q1 = p[s];
  if (abs(p0 - q0) * 2 + (abs(p1 - q1) >> 1) <= edge_limit) cats_vp8d_lf_common(1, p, s);
}

static inline int cats_vp8d_lf_yes(const uint8_t *p, ptrdiff_t s, int I, int E)
{
  int p3 = p[-4 * s], p2 = p[-3 * s], p1 = p[-2 * s], p0 = p[-s], q0 = p[0], q1 = p[s], q2 = p[2 * s], q3 = p[3 * s];
  return (abs(p0 - q0) * 2 + (abs(p1 - q1) >> 1)) <= E && abs(p3 - p2) <= I && abs(p2 - p1) <= I && abs(p1 - p0) <= I &&
         abs(q3 - q2) <= I && abs(q2 - q1) <= I && abs(q1 - q0) <= I;
}

static inline int cats_vp8d_lf_hev(const uint8_t *p, ptrdiff_t s, int thr)
{
  return abs(p[-2 * s] - p[-s]) > thr || abs(p[s] - p[0]) > thr;
}

static inline void cats_vp8d_lf_sub(uint8_t *p, ptrdiff_t s, int hevt, int I, int E)
{
  if (cats_vp8d_lf_yes(p, s, I, E)) {
    int hv = cats_vp8d_lf_hev(p, s, hevt);
    int p1 = p[-2 * s] - 128, q1 = p[s] - 128;
    int q0 = p[0] - 128, p0 = p[-s] - 128;
    int a = cats_vp8d_c8((hv ? cats_vp8d_c8(p1 - q1) : 0) + 3 * (q0 - p0));
    int b = cats_vp8d_c8(a + 3) >> 3;
    a = cats_vp8d_c8(a + 4) >> 3;
    p[0] = (uint8_t)(cats_vp8d_c8(q0 - a) + 128);
    p[-s] = (uint8_t)(cats_vp8d_c8(p0 + b) + 128);
    if (!hv) {
      a = (a + 1) >> 1;
      p[s] = (uint8_t)(cats_vp8d_c8(q1 - a) + 128);
      p[-2 * s] = (uint8_t)(cats_vp8d_c8(p1 + a) + 128);
    }
  }
}

static inline void cats_vp8d_lf_mb(uint8_t *p, ptrdiff_t s, int hevt, int I, int E)
{
  if (cats_vp8d_lf_yes(p, s, I, E)) {
    if (!cats_vp8d_lf_hev(p, s, hevt)) {
      int p2 = p[-3 * s] - 128, p1 = p[-2 * s] - 128, p0 = p[-s] - 128, q0 = p[0] - 128, q1 = p[s] - 128, q2 = p[2 * s] - 128;
      int w = cats_vp8d_c8(cats_vp8d_c8(p1 - q1) + 3 * (q0 - p0));
      int a = cats_vp8d_c8((27 * w + 63) >> 7);
      p[0] = (uint8_t)(cats_vp8d_c8(q0 - a) + 128);
      p[-s] = (uint8_t)(cats_vp8d_c8(p0 + a) + 128);
      a = cats_vp8d_c8((18 * w + 63) >> 7);
      p[s] = (uint8_t)(cats_vp8d_c8(q1 - a) + 128);
      p[-2 * s] = (uint8_t)(cats_vp8d_c8(p1 + a) + 128);
      a = cats_vp8d_c8((9 * w + 63) >> 7);
      p[2 * s] = (uint8_t)(cats_vp8d_c8(q2 - a) + 128);
      p[-3 * s] = (uint8_t)(cats_vp8d_c8(p2 + a) + 128);
    } else {
      cats_vp8d_lf_common(1, p, s);
    }
  }
}

static inline void cats_vp8d_loop_filter(cats_vp8d *d)
{
  cats_vp8d_frame *f = d->fr[0];
  int mx, my;
  if (!d->filter_level) return;
  for (my = 0; my < (int)d->mbh; my++) {
    for (mx = 0; mx < (int)d->mbw; mx++) {
      const cats_vp8d_mb *mb = cats_vp8d_at(d, mx, my);
      int level = d->filter_level, interior, hevt, mbl, subl, skip_inner, k;
      if (d->seg_enabled) {
        level = d->seg_abs ? d->seg_lf[mb->segment] : level + d->seg_lf[mb->segment];
        level = level < 0 ? 0 : level > 63 ? 63 : level;
      }
      if (d->lf_delta_enabled) {
        level += d->ref_lf[mb->ref];
        if (mb->ref == 0) {
          if (mb->ymode == CATS_VP8D_B) level += d->mode_lf[0];
        } else if (mb->ymode == CATS_VP8D_ZERO) level += d->mode_lf[1];
        else if (mb->ymode == CATS_VP8D_SPLIT) level += d->mode_lf[3];
        else level += d->mode_lf[2];
        level = level < 0 ? 0 : level > 63 ? 63 : level;
      }
      if (!level) continue;
      interior = level;
      if (d->sharpness) {
        interior >>= d->sharpness > 4 ? 2 : 1;
        if (interior > 9 - d->sharpness) interior = 9 - d->sharpness;
      }
      if (!interior) interior = 1;
      hevt = 0;
      if (d->key_frame) { if (level >= 40) hevt = 2; else if (level >= 15) hevt = 1; }
      else if (level >= 40) hevt = 3; else if (level >= 20) hevt = 2; else if (level >= 15) hevt = 1;
      mbl = ((level + 2) * 2) + interior;
      subl = level * 2 + interior;
      skip_inner = !mb->has_coeffs && mb->ymode != CATS_VP8D_B && mb->ymode != CATS_VP8D_SPLIT;
      if (d->filter_type) {
        uint8_t *y = f->plane[0] + (size_t)my * 16 * f->stride[0] + (size_t)mx * 16;
        ptrdiff_t st = f->stride[0];
        if (mx > 0) for (k = 0; k < 16; k++) cats_vp8d_lf_simple(y + k * st, 1, mbl);
        if (!skip_inner) for (int e = 4; e < 16; e += 4) for (k = 0; k < 16; k++) cats_vp8d_lf_simple(y + k * st + e, 1, subl);
        if (my > 0) for (k = 0; k < 16; k++) cats_vp8d_lf_simple(y + k, st, mbl);
        if (!skip_inner) for (int e = 4; e < 16; e += 4) for (k = 0; k < 16; k++) cats_vp8d_lf_simple(y + e * st + k, st, subl);
      } else {
        for (int pl = 0; pl < 3; pl++) {
          int n = pl ? 8 : 16, step = pl ? 4 : 4;
          ptrdiff_t st = f->stride[pl];
          uint8_t *y = f->plane[pl] + (size_t)my * n * st + (size_t)mx * n;
          if (mx > 0) for (k = 0; k < n; k++) cats_vp8d_lf_mb(y + k * st, 1, hevt, interior, mbl);
          if (!skip_inner) for (int e = step; e < n; e += step) for (k = 0; k < n; k++) cats_vp8d_lf_sub(y + k * st + e, 1, hevt, interior, subl);
          if (my > 0) for (k = 0; k < n; k++) cats_vp8d_lf_mb(y + k, st, hevt, interior, mbl);
          if (!skip_inner) for (int e = step; e < n; e += step) for (k = 0; k < n; k++) cats_vp8d_lf_sub(y + e * st + k, st, hevt, interior, subl);
        }
      }
    }
  }
}

/* ---- macroblock reconstruction ---- */
static inline void cats_vp8d_add_block(cats_vp8d_frame *f, int plane, int x, int y, const int16_t *c)
{
  cats_vp8d_idct_add(c, f->plane[plane] + (size_t)y * f->stride[plane] + (unsigned)x, f->stride[plane]);
}

static inline int cats_vp8d_nonzero16(const int16_t *c)
{
  for (int i = 0; i < 16; i++) if (c[i]) return 1;
  return 0;
}

static inline void cats_vp8d_inter_mb(cats_vp8d *d, cats_vp8d_mb *mb, int mx, int my)
{
  const cats_vp8d_frame *ref = d->fr[mb->ref];
  cats_vp8d_frame *cur = d->fr[0];
  int aw = (int)d->mbw * 16, ah = (int)d->mbh * 16;
  int fullpix = d->version == 3;
  if (mb->ymode != CATS_VP8D_SPLIT) {
    int r = mb->mv.row, c = mb->mv.col;
    cats_vp8d_inter_block(d, ref, 0, cur->plane[0] + (size_t)my * 16 * cur->stride[0] + (size_t)mx * 16, cur->stride[0],
                          mx * 16, my * 16, 16, 16, c, r, aw, ah);
    r += r < 0 ? -1 : 1; c += c < 0 ? -1 : 1;
    r /= 2; c /= 2;
    if (fullpix) { r &= ~7; c &= ~7; }
    for (int pl = 1; pl < 3; pl++)
      cats_vp8d_inter_block(d, ref, pl, cur->plane[pl] + (size_t)my * 8 * cur->stride[pl] + (size_t)mx * 8, cur->stride[pl],
                            mx * 8, my * 8, 8, 8, c, r, aw / 2, ah / 2);
  } else {
    for (int b = 0; b < 16; b++) {
      int bx = b & 3, by = b >> 2;
      cats_vp8d_inter_block(d, ref, 0, cur->plane[0] + (size_t)(my * 16 + by * 4) * cur->stride[0] + (size_t)(mx * 16 + bx * 4), cur->stride[0],
                            mx * 16 + bx * 4, my * 16 + by * 4, 4, 4, mb->bmv[b].col, mb->bmv[b].row, aw, ah);
    }
    for (int j = 0; j < 2; j++) {
      for (int i = 0; i < 2; i++) {
        int b0 = (2 * j) * 4 + 2 * i;
        int tr = mb->bmv[b0].row + mb->bmv[b0 + 1].row + mb->bmv[b0 + 4].row + mb->bmv[b0 + 5].row;
        int tc = mb->bmv[b0].col + mb->bmv[b0 + 1].col + mb->bmv[b0 + 4].col + mb->bmv[b0 + 5].col;
        tr += tr < 0 ? -4 : 4; tc += tc < 0 ? -4 : 4;
        tr /= 8; tc /= 8;
        if (fullpix) { tr &= ~7; tc &= ~7; }
        for (int pl = 1; pl < 3; pl++)
          cats_vp8d_inter_block(d, ref, pl, cur->plane[pl] + (size_t)(my * 8 + j * 4) * cur->stride[pl] + (size_t)(mx * 8 + i * 4), cur->stride[pl],
                                mx * 8 + i * 4, my * 8 + j * 4, 4, 4, tc, tr, aw / 2, ah / 2);
      }
    }
  }
}

static inline void cats_vp8d_decode_mb(cats_vp8d *d, cats_vp8d_bd *tb, int mx, int my)
{
  cats_vp8d_mb *mb = cats_vp8d_at(d, mx, my);
  cats_vp8d_frame *cur = d->fr[0];
  int16_t (*co)[16] = d->coef[0];
  int has_y2 = mb->ymode != CATS_VP8D_B && mb->ymode != CATS_VP8D_SPLIT;
  uint8_t *an = d->above_nz + (size_t)mx * 9, *ln = d->left_nz;
  int nzflag[25];
  int i, aw = (int)d->mbw * 16;
  memset(co, 0, 25 * 16 * sizeof(int16_t));
  memset(nzflag, 0, sizeof nzflag);
  mb->has_coeffs = 0;
  if (!mb->skip) {
    int dq[3][2];
    cats_vp8d_dequant(d, mb->segment, dq);
    if (has_y2) {
      int ctx = an[8] + ln[8];
      int eob = cats_vp8d_block_tokens(tb, d->probs.coef[1], ctx, 0, dq[1], co[24]);
      an[8] = ln[8] = eob > 0;
      if (eob > 0) {
        int16_t dc[16];
        cats_vp8d_iwht(co[24], dc);
        for (i = 0; i < 16; i++) { co[i][0] = dc[i]; }
        mb->has_coeffs = 1;
      }
    }
    for (i = 0; i < 16; i++) {
      int bx = i & 3, by = i >> 2, first = has_y2 ? 1 : 0;
      int eob = cats_vp8d_block_tokens(tb, d->probs.coef[has_y2 ? 0 : 3], an[bx] + ln[by], first, dq[0], co[i]);
      an[bx] = ln[by] = eob > first;
      if (eob > first) mb->has_coeffs = 1;
    }
    for (i = 16; i < 24; i++) {
      int pl = i < 20 ? 0 : 1, k = i & 3, bx = k & 1, by = k >> 1;
      uint8_t *a = an + 4 + pl * 2 + bx, *l = ln + 4 + pl * 2 + by;
      int eob = cats_vp8d_block_tokens(tb, d->probs.coef[2], *a + *l, 0, dq[2], co[i]);
      *a = *l = eob > 0;
      if (eob > 0) mb->has_coeffs = 1;
    }
  } else {
    memset(an, 0, 8);
    memset(ln, 0, 8);
    if (has_y2) an[8] = ln[8] = 0;
  }
  for (i = 0; i < 24; i++) nzflag[i] = cats_vp8d_nonzero16(co[i]);
  if (mb->ref == 0) {
    int pl, bx, by;
    if (mb->ymode == CATS_VP8D_B) {
      for (i = 0; i < 16; i++) {
        int x = mx * 16 + (i & 3) * 4, y = my * 16 + (i >> 2) * 4, k;
        int A[9], L[4];
        int *Ap = A + 1;
        Ap[-1] = cats_vp8d_px(cur, 0, x - 1, y - 1, aw);
        for (k = 0; k < 4; k++) Ap[k] = cats_vp8d_px(cur, 0, x + k, y - 1, aw);
        if ((i & 3) == 3 && (i >> 2) > 0) for (k = 0; k < 4; k++) Ap[4 + k] = cats_vp8d_px(cur, 0, mx * 16 + 16 + k, my * 16 - 1, aw);
        else for (k = 0; k < 4; k++) Ap[4 + k] = cats_vp8d_px(cur, 0, x + 4 + k, y - 1, aw);
        for (k = 0; k < 4; k++) L[k] = cats_vp8d_px(cur, 0, x - 1, y + k, aw);
        cats_vp8d_pred4(cur->plane[0] + (size_t)y * cur->stride[0] + (unsigned)x, cur->stride[0], mb->bmode[i], Ap, L);
        if (nzflag[i]) cats_vp8d_add_block(cur, 0, x, y, co[i]);
      }
    } else {
      cats_vp8d_pred_block(cur, 0, mx * 16, my * 16, 16, mb->ymode, aw, my > 0, mx > 0);
    }
    for (pl = 1; pl < 3; pl++)
      cats_vp8d_pred_block(cur, pl, mx * 8, my * 8, 8, mb->uvmode, aw / 2, my > 0, mx > 0);
    (void)bx; (void)by;
  } else {
    cats_vp8d_inter_mb(d, mb, mx, my);
  }
  if (mb->ymode != CATS_VP8D_B)
    for (i = 0; i < 16; i++) if (nzflag[i]) cats_vp8d_add_block(cur, 0, mx * 16 + (i & 3) * 4, my * 16 + (i >> 2) * 4, co[i]);
  for (i = 16; i < 24; i++)
    if (nzflag[i]) {
      int pl = i < 20 ? 1 : 2, k = i & 3;
      cats_vp8d_add_block(cur, pl, mx * 8 + (k & 1) * 4, my * 8 + (k >> 1) * 4, co[i]);
    }
}

/* ---- frame decode ---- */
static inline int cats_vp8d_decode(cats_vp8d *d, const uint8_t *data, size_t n)
{
  cats_vp8d_bd bd, tp[8];
  unsigned tag, first_size, np, i, j, k, l;
  const uint8_t *p = data, *end = data + n;
  int key, hdr = 3;
  if (n < 3) return -3;
  tag = data[0] | (data[1] << 8) | (data[2] << 16);
  key = !(tag & 1);
  d->version = (int)((tag >> 1) & 7);
  d->show_frame = (int)((tag >> 4) & 1);
  first_size = (tag >> 5) & 0x7ffff;
  d->key_frame = key;
  if (key) {
    unsigned w, h;
    if (n < 10 || data[3] != 0x9d || data[4] != 0x01 || data[5] != 0x2a) return -3;
    w = (data[6] | (data[7] << 8)) & 0x3fff;
    h = (data[8] | (data[9] << 8)) & 0x3fff;
    if (!w || !h) return -3;
    hdr = 10;
    if (w != d->width || h != d->height || !d->mb) {
      if (!cats_vp8d_resize(d, w, h)) return -5;
    }
    d->have_key = 1;
  } else if (!d->have_key) {
    return -3;
  }
  if (d->version > 3) return -6;
  p += hdr;
  if (first_size > (size_t)(end - p)) return -3;
  cats_vp8d_bd_init(&bd, p, first_size);
  p += first_size;
  if (key) {
    cats_vp8d_default_probs(&d->probs);
    memset(d->seg_quant, 0, sizeof d->seg_quant);
    memset(d->seg_lf, 0, sizeof d->seg_lf);
    d->seg_abs = 0;
    memset(d->ref_lf, 0, sizeof d->ref_lf);
    memset(d->mode_lf, 0, sizeof d->mode_lf);
    memset(d->sign_bias, 0, sizeof d->sign_bias);
    memset(d->segmap, 0, (size_t)d->mbw * d->mbh);
    cats_vp8d_lit(&bd, 1); /* color space */
    cats_vp8d_lit(&bd, 1); /* clamping type */
  }
  d->seg_enabled = (int)cats_vp8d_lit(&bd, 1);
  d->seg_update_map = 0;
  if (d->seg_enabled) {
    int upd_data;
    d->seg_update_map = (int)cats_vp8d_lit(&bd, 1);
    upd_data = (int)cats_vp8d_lit(&bd, 1);
    if (upd_data) {
      d->seg_abs = (int)cats_vp8d_lit(&bd, 1);
      for (i = 0; i < 4; i++) d->seg_quant[i] = (int8_t)(cats_vp8d_lit(&bd, 1) ? cats_vp8d_signed(&bd, 7) : 0);
      for (i = 0; i < 4; i++) d->seg_lf[i] = (int8_t)(cats_vp8d_lit(&bd, 1) ? cats_vp8d_signed(&bd, 6) : 0);
    }
    if (d->seg_update_map) for (i = 0; i < 3; i++) d->seg_prob[i] = (uint8_t)(cats_vp8d_lit(&bd, 1) ? cats_vp8d_lit(&bd, 8) : 255);
  }
  d->filter_type = (int)cats_vp8d_lit(&bd, 1);
  d->filter_level = (int)cats_vp8d_lit(&bd, 6);
  d->sharpness = (int)cats_vp8d_lit(&bd, 3);
  d->lf_delta_enabled = (int)cats_vp8d_lit(&bd, 1);
  if (d->lf_delta_enabled && cats_vp8d_lit(&bd, 1)) {
    for (i = 0; i < 4; i++) if (cats_vp8d_lit(&bd, 1)) d->ref_lf[i] = (int8_t)cats_vp8d_signed(&bd, 6);
    for (i = 0; i < 4; i++) if (cats_vp8d_lit(&bd, 1)) d->mode_lf[i] = (int8_t)cats_vp8d_signed(&bd, 6);
  }
  np = 1u << cats_vp8d_lit(&bd, 2);
  d->q_index = (int)cats_vp8d_lit(&bd, 7);
  for (i = 0; i < 5; i++) d->qd[i] = cats_vp8d_lit(&bd, 1) ? cats_vp8d_signed(&bd, 4) : 0;
  {
    int refresh_golden = 1, refresh_alt = 1, copy_gf = 0, copy_arf = 0, refresh_last = 1, refresh_entropy;
    if (!key) {
      refresh_golden = (int)cats_vp8d_lit(&bd, 1);
      refresh_alt = (int)cats_vp8d_lit(&bd, 1);
      if (!refresh_golden) copy_gf = (int)cats_vp8d_lit(&bd, 2);
      if (!refresh_alt) copy_arf = (int)cats_vp8d_lit(&bd, 2);
      d->sign_bias[2] = (int)cats_vp8d_lit(&bd, 1);
      d->sign_bias[3] = (int)cats_vp8d_lit(&bd, 1);
      refresh_entropy = (int)cats_vp8d_lit(&bd, 1);
      refresh_last = (int)cats_vp8d_lit(&bd, 1);
    } else {
      refresh_entropy = (int)cats_vp8d_lit(&bd, 1);
    }
    if (!refresh_entropy) d->saved = d->probs;
    for (i = 0; i < 4; i++) for (j = 0; j < 8; j++) for (k = 0; k < 3; k++) for (l = 0; l < 11; l++)
      if (cats_vp8d_read(&bd, cats_vpx__update[((i * 8 + j) * 3 + k) * 11 + l])) d->probs.coef[i][j][k][l] = (uint8_t)cats_vp8d_lit(&bd, 8);
    d->mb_no_coeff_skip = (int)cats_vp8d_lit(&bd, 1);
    d->prob_skip = d->mb_no_coeff_skip ? (int)cats_vp8d_lit(&bd, 8) : 0;
    if (!key) {
      d->prob_intra = (int)cats_vp8d_lit(&bd, 8);
      d->prob_last = (int)cats_vp8d_lit(&bd, 8);
      d->prob_gf = (int)cats_vp8d_lit(&bd, 8);
      if (cats_vp8d_lit(&bd, 1)) for (i = 0; i < 4; i++) d->probs.ymode[i] = (uint8_t)cats_vp8d_lit(&bd, 8);
      if (cats_vp8d_lit(&bd, 1)) for (i = 0; i < 3; i++) d->probs.uvmode[i] = (uint8_t)cats_vp8d_lit(&bd, 8);
      for (i = 0; i < 2; i++) for (j = 0; j < 19; j++)
        if (cats_vp8d_read(&bd, cats_vp8d_mv_update[i][j])) {
          unsigned x = cats_vp8d_lit(&bd, 7);
          d->probs.mv[i][j] = (uint8_t)(x ? x << 1 : 1);
        }
    }
    /* token partitions */
    {
      size_t sizes = (size_t)(np - 1) * 3;
      const uint8_t *q;
      if (sizes > (size_t)(end - p)) return -3;
      q = p + sizes;
      for (i = 0; i < np; i++) {
        size_t sz;
        if (i < np - 1) sz = p[i * 3] | (p[i * 3 + 1] << 8) | (p[i * 3 + 2] << 16);
        else sz = (size_t)(end - q);
        if (sz > (size_t)(end - q)) sz = (size_t)(end - q);
        cats_vp8d_bd_init(&tp[i], q, sz);
        q += sz;
      }
    }
    if (!d->coef) {
      d->coef = (int16_t(*)[25][16])calloc(1, sizeof(int16_t) * 25 * 16);
      if (!d->coef) return -5;
    }
    cats_vp8d_frame_release(&d->fr[0]);
    d->fr[0] = cats_vp8d_frame_new(d->mbw * 16, d->mbh * 16);
    if (!d->fr[0]) return -5;
    if (!key && (!d->fr[1] || !d->fr[2] || !d->fr[3])) return -3;
    {
      int mx, my;
      for (my = 0; my < (int)d->mbh; my++) for (mx = 0; mx < (int)d->mbw; mx++) cats_vp8d_parse_mb(d, &bd, mx, my);
      for (my = 0; my < (int)d->mbh; my++) {
        cats_vp8d_bd *tb = &tp[my & (np - 1)];
        memset(d->left_nz, 0, sizeof d->left_nz);
        if (my == 0) memset(d->above_nz, 0, (size_t)d->mbw * 9);
        for (mx = 0; mx < (int)d->mbw; mx++) cats_vp8d_decode_mb(d, tb, mx, my);
      }
    }
    cats_vp8d_loop_filter(d);
    /* reference updates */
    if (key) {
      for (i = 1; i < 4; i++) { cats_vp8d_frame_release(&d->fr[i]); d->fr[i] = d->fr[0]; d->fr[0]->refs++; }
    } else {
      if (copy_arf) {
        cats_vp8d_frame *src = copy_arf == 1 ? d->fr[1] : d->fr[2];
        if (src) { src->refs++; cats_vp8d_frame_release(&d->fr[3]); d->fr[3] = src; }
      }
      if (copy_gf) {
        cats_vp8d_frame *src = copy_gf == 1 ? d->fr[1] : d->fr[3];
        if (src) { src->refs++; cats_vp8d_frame_release(&d->fr[2]); d->fr[2] = src; }
      }
      if (refresh_golden) { cats_vp8d_frame_release(&d->fr[2]); d->fr[2] = d->fr[0]; d->fr[0]->refs++; }
      if (refresh_alt) { cats_vp8d_frame_release(&d->fr[3]); d->fr[3] = d->fr[0]; d->fr[0]->refs++; }
      if (refresh_last) { cats_vp8d_frame_release(&d->fr[1]); d->fr[1] = d->fr[0]; d->fr[0]->refs++; }
    }
    if (!refresh_entropy) d->probs = d->saved;
  }
  return 0;
}

static inline cats_vp8d *cats_vp8d_create(void)
{
  return (cats_vp8d *)calloc(1, sizeof(cats_vp8d));
}


/* ---- lossy WebP: VP8 key frame + optional ALPH, libwebp-compatible YUV->RGB and fancy upsampling ---- */
static inline int cats_vp8d_mulhi(int v, int c) { return (v * c) >> 8; }
static inline uint8_t cats_vp8d_clip6(int v) { return (uint8_t)((v & ~((256 << 6) - 1)) == 0 ? v >> 6 : v < 0 ? 0 : 255); }
static inline void cats_vp8d_yuv_px(int y, int u, int v, uint8_t *o)
{
  int yy = cats_vp8d_mulhi(y, 19077);
  o[0] = cats_vp8d_clip6(yy + cats_vp8d_mulhi(v, 26149) - 14234);
  o[1] = cats_vp8d_clip6(yy - cats_vp8d_mulhi(u, 6419) - cats_vp8d_mulhi(v, 13320) + 8708);
  o[2] = cats_vp8d_clip6(yy + cats_vp8d_mulhi(u, 33050) - 17685);
  o[3] = 255;
}

/* RGBA of a window (x0 even, y0 even) of the last decoded frame, fancy upsampled inside the window like libwebp */
static inline void cats_vp8d_to_rgba_win(const cats_vp8d *d, uint8_t *rgba, unsigned x0, unsigned y0, unsigned w, unsigned h)
{
  const cats_vp8d_frame *f = d->fr[0];
  unsigned cw = (w + 1) / 2, ch = (h + 1) / 2, r, i;
  for (r = 0; r < h; r++) {
    unsigned a, b;
    const uint8_t *yrow = f->plane[0] + (size_t)(y0 + r) * f->stride[0] + x0;
    uint8_t *o = rgba + (size_t)r * w * 4;
    const uint8_t *ua, *ub, *va, *vb;
    if (r == 0) { a = 0; b = 0; }
    else if (r & 1) { a = (r - 1) / 2; b = (r + 1) / 2; if (b >= ch) b = ch - 1; }
    else { a = r / 2; b = r / 2 - 1; }
    ua = f->plane[1] + (size_t)(y0 / 2 + a) * f->stride[1] + x0 / 2; ub = f->plane[1] + (size_t)(y0 / 2 + b) * f->stride[1] + x0 / 2;
    va = f->plane[2] + (size_t)(y0 / 2 + a) * f->stride[2] + x0 / 2; vb = f->plane[2] + (size_t)(y0 / 2 + b) * f->stride[2] + x0 / 2;
    for (i = 0; i < w; i++) {
      int ui, vi;
      if (i == 0 || (i == w - 1 && !(w & 1))) {
        int k = i == 0 ? 0 : (int)cw - 1;
        ui = (3 * ua[k] + ub[k] + 2) >> 2;
        vi = (3 * va[k] + vb[k] + 2) >> 2;
      } else {
        int xl, xr, avgu, avgv, d1u, d1v, d2u, d2v;
        if (!(i & 1)) { xl = (int)i / 2 - 1; xr = (int)i / 2; }
        else { xl = (int)(i + 1) / 2 - 1; xr = (int)(i + 1) / 2; }
        avgu = ua[xl] + ua[xr] + ub[xl] + ub[xr] + 8;
        avgv = va[xl] + va[xr] + vb[xl] + vb[xr] + 8;
        d1u = (avgu + 2 * (ua[xr] + ub[xl])) >> 3; d2u = (avgu + 2 * (ua[xl] + ub[xr])) >> 3;
        d1v = (avgv + 2 * (va[xr] + vb[xl])) >> 3; d2v = (avgv + 2 * (va[xl] + vb[xr])) >> 3;
        if (i & 1) { ui = (d1u + ua[xl]) >> 1; vi = (d1v + va[xl]) >> 1; }
        else { ui = (d2u + ua[xr]) >> 1; vi = (d2v + va[xr]) >> 1; }
      }
      cats_vp8d_yuv_px(yrow[i], ui, vi, o + (size_t)i * 4);
    }
  }
}
/* writes RGBA of the whole last decoded frame (width x height) */
static inline void cats_vp8d_to_rgba(const cats_vp8d *d, uint8_t *rgba) { cats_vp8d_to_rgba_win(d, rgba, 0, 0, d->width, d->height); }

static inline void cats_webp__unfilter_alpha(uint8_t *a, unsigned w, unsigned h, unsigned method)
{
  unsigned x, y;
  if (!method) return;
  for (y = 0; y < h; y++) {
    uint8_t *row = a + (size_t)y * w, *up = y ? row - w : NULL;
    if (y == 0) { for (x = 1; x < w; x++) row[x] = (uint8_t)(row[x] + row[x - 1]); continue; }
    row[0] = (uint8_t)(row[0] + up[0]);
    if (method == 1) { for (x = 1; x < w; x++) row[x] = (uint8_t)(row[x] + row[x - 1]); }
    else if (method == 2) { for (x = 1; x < w; x++) row[x] = (uint8_t)(row[x] + up[x]); }
    else {
      for (x = 1; x < w; x++) {
        int g = row[x - 1] + up[x] - up[x - 1];
        row[x] = (uint8_t)(row[x] + (g < 0 ? 0 : g > 255 ? 255 : g));
      }
    }
  }
}

/* decode the ALPH chunk into w*h alpha bytes; 0 on success */
static inline int cats_webp__alph(const uint8_t *al, size_t n, unsigned w, unsigned h, uint8_t *out)
{
  unsigned comp, method;
  size_t i, px = (size_t)w * h;
  if (n < 1) return -1;
  comp = al[0] & 3;
  method = (al[0] >> 2) & 3;
  if (comp == 0) {
    if (n - 1 < px) return -1;
    memcpy(out, al + 1, px);
  } else if (comp == 1) {
    uint8_t *riff, *rgba = NULL;
    size_t chunk = 5 + (n - 1), rn = 12 + 8 + chunk + (chunk & 1), rb = 0;
    uint32_t v, hd;
    cats_webp_info info;
    int rc;
    riff = (uint8_t *)calloc(1, rn + 1);
    if (!riff) return -5;
    memcpy(riff, "RIFF", 4);
    v = (uint32_t)(rn - 8);
    riff[4] = (uint8_t)v; riff[5] = (uint8_t)(v >> 8); riff[6] = (uint8_t)(v >> 16); riff[7] = (uint8_t)(v >> 24);
    memcpy(riff + 8, "WEBPVP8L", 8);
    v = (uint32_t)chunk;
    riff[16] = (uint8_t)v; riff[17] = (uint8_t)(v >> 8); riff[18] = (uint8_t)(v >> 16); riff[19] = (uint8_t)(v >> 24);
    /* VP8L header: signature, 14-bit w-1, 14-bit h-1, alpha_is_used, 3-bit version */
    hd = 0x2fu | ((uint32_t)(w - 1) << 8) | ((uint32_t)(h - 1) << 22);
    riff[20] = (uint8_t)hd; riff[21] = (uint8_t)(hd >> 8); riff[22] = (uint8_t)(hd >> 16); riff[23] = (uint8_t)(hd >> 24);
    riff[24] = (uint8_t)(((h - 1) >> 10) & 15);
    memcpy(riff + 25, al + 1, n - 1);
    rc = cats_webp_decode(riff, rn, &rgba, &rb, &info);
    free(riff);
    if (rc) { free(rgba); return rc == -2 ? -5 : -3; }
    if (info.width != w || info.height != h) { free(rgba); return -3; }
    for (i = 0; i < px; i++) out[i] = rgba[4 * i + 1];
    free(rgba);
  } else return -3;
  cats_webp__unfilter_alpha(out, w, h, method);
  return 0;
}

/* RIFF WebP with a lossy VP8 payload: 0 on success, rgba is malloc'd (w*h*4) */
static inline int cats_webp_lossy_decode(const uint8_t *src, size_t bytes, uint8_t **rgba, unsigned *wout, unsigned *hout, int *has_alpha)
{
  const uint8_t *vp8 = NULL, *alph = NULL;
  size_t vp8n = 0, alphn = 0, off;
  unsigned cw = 0, ch = 0;
  cats_vp8d *d;
  int rc;
  *rgba = NULL;
  if (bytes < 20 || memcmp(src, "RIFF", 4) || memcmp(src + 8, "WEBP", 4)) return -1;
  for (off = 12; off + 8 <= bytes;) {
    const uint8_t *c = src + off;
    size_t len = (size_t)c[4] | ((size_t)c[5] << 8) | ((size_t)c[6] << 16) | ((size_t)c[7] << 24);
    off += 8;
    if (len > bytes - off) len = bytes - off;
    if (!memcmp(c, "VP8X", 4) && len >= 10) {
      if (c[8] & 2) return -6; /* animation */
      cw = 1u + (c[12] | (c[13] << 8) | (c[14] << 16));
      ch = 1u + (c[15] | (c[16] << 8) | (c[17] << 16));
    } else if (!memcmp(c, "VP8 ", 4)) { if (!vp8) { vp8 = src + off; vp8n = len; } }
    else if (!memcmp(c, "ALPH", 4)) { if (!alph) { alph = src + off; alphn = len; } }
    off += len + (len & 1);
  }
  if (!vp8) return -1;
  d = cats_vp8d_create();
  if (!d) return -5;
  rc = cats_vp8d_decode(d, vp8, vp8n);
  if (!rc && !d->key_frame) rc = -3;
  if (!rc && cw && (cw != d->width || ch != d->height)) rc = -3;
  if (!rc) {
    size_t px = (size_t)d->width * d->height;
    *rgba = (uint8_t *)malloc(px * 4);
    if (!*rgba) rc = -5;
    else {
      cats_vp8d_to_rgba(d, *rgba);
      *wout = d->width; *hout = d->height; *has_alpha = 0;
      if (alph) {
        uint8_t *a = (uint8_t *)malloc(px);
        if (a && !cats_webp__alph(alph, alphn, d->width, d->height, a)) {
          for (size_t i = 0; i < px; i++) (*rgba)[4 * i + 3] = a[i];
          *has_alpha = 1;
        }
        free(a);
      }
    }
  }
  cats_vp8d_free(d);
  return rc;
}

/* ========================================================================
 * VP9 decoder (VP9 Bitstream & Decoding Process Specification v0.7)
 * ===================================================================== */
enum {
  CV9_BLOCK_4X4 = 0, CV9_BLOCK_4X8, CV9_BLOCK_8X4, CV9_BLOCK_8X8, CV9_BLOCK_8X16, CV9_BLOCK_16X8,
  CV9_BLOCK_16X16, CV9_BLOCK_16X32, CV9_BLOCK_32X16, CV9_BLOCK_32X32, CV9_BLOCK_32X64,
  CV9_BLOCK_64X32, CV9_BLOCK_64X64, CV9_BLOCK_INVALID,
  CV9_PARTITION_NONE = 0, CV9_PARTITION_HORZ, CV9_PARTITION_VERT, CV9_PARTITION_SPLIT,
  CV9_DC_PRED = 0, CV9_V_PRED, CV9_H_PRED, CV9_D45_PRED, CV9_D135_PRED, CV9_D117_PRED,
  CV9_D153_PRED, CV9_D207_PRED, CV9_D63_PRED, CV9_TM_PRED,
  CV9_NEARESTMV = 10, CV9_NEARMV, CV9_ZEROMV, CV9_NEWMV,
  CV9_DCT_DCT = 0, CV9_ADST_DCT, CV9_DCT_ADST, CV9_ADST_ADST,
  CV9_EIGHTTAP = 0, CV9_EIGHTTAP_SMOOTH, CV9_EIGHTTAP_SHARP, CV9_BILINEAR, CV9_SWITCHABLE,
  CV9_MV_JOINT_ZERO = 0, CV9_MV_JOINT_HNZVZ, CV9_MV_JOINT_HZVNZ, CV9_MV_JOINT_HNZVNZ,
  CV9_MV_CLASS_0 = 0, CV9_MV_CLASS_1, CV9_MV_CLASS_2, CV9_MV_CLASS_3, CV9_MV_CLASS_4,
  CV9_MV_CLASS_5, CV9_MV_CLASS_6, CV9_MV_CLASS_7, CV9_MV_CLASS_8, CV9_MV_CLASS_9, CV9_MV_CLASS_10,
  CV9_TX_4X4 = 0, CV9_TX_8X8, CV9_TX_16X16, CV9_TX_32X32,
  CV9_ZERO_TOKEN = 0, CV9_ONE_TOKEN, CV9_TWO_TOKEN, CV9_THREE_TOKEN, CV9_FOUR_TOKEN,
  CV9_DCT_VAL_CATEGORY1, CV9_DCT_VAL_CATEGORY2, CV9_DCT_VAL_CATEGORY3, CV9_DCT_VAL_CATEGORY4,
  CV9_DCT_VAL_CATEGORY5, CV9_DCT_VAL_CATEGORY6,
  CV9_BOTH_ZERO = 0, CV9_ZERO_PLUS_PREDICTED, CV9_BOTH_PREDICTED, CV9_NEW_PLUS_NON_INTRA,
  CV9_BOTH_NEW, CV9_INTRA_PLUS_NON_INTRA, CV9_BOTH_INTRA, CV9_INVALID_CASE = 9
};

/* VP9 constant tables, transcribed from the VP9 Bitstream & Decoding Process Specification v0.7. */

static const uint16_t cats_vp9d_ac_qlookup[3][256] = {
 {4,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,64,65,66,67,68,69,70,71,72,73,74,75,76,77,78,79,80,81,82,83,84,85,86,87,88,89,90,91,92,93,94,95,96,97,98,99,100,101,102,104,106,108,110,112,114,116,118,120,122,124,126,128,130,132,134,136,138,140,142,144,146,148,150,152,155,158,161,164,167,170,173,176,179,182,185,188,191,194,197,200,203,207,211,215,219,223,227,231,235,239,243,247,251,255,260,265,270,275,280,285,290,295,300,305,311,317,323,329,335,341,347,353,359,366,373,380,387,394,401,408,416,424,432,440,448,456,465,474,483,492,501,510,520,530,540,550,560,571,582,593,604,615,627,639,651,663,676,689,702,715,729,743,757,771,786,801,816,832,848,864,881,898,915,933,951,969,988,1007,1026,1046,1066,1087,1108,1129,1151,1173,1196,1219,1243,1267,1292,1317,1343,1369,1396,1423,1451,1479,1508,1537,1567,1597,1628,1660,1692,1725,1759,1793,1828},
 {4,9,11,13,16,18,21,24,27,30,33,37,40,44,48,51,55,59,63,67,71,75,79,83,88,92,96,100,105,109,114,118,122,127,131,136,140,145,149,154,158,163,168,172,177,181,186,190,195,199,204,208,213,217,222,226,231,235,240,244,249,253,258,262,267,271,275,280,284,289,293,297,302,306,311,315,319,324,328,332,337,341,345,349,354,358,362,367,371,375,379,384,388,392,396,401,409,417,425,433,441,449,458,466,474,482,490,498,506,514,523,531,539,547,555,563,571,579,588,596,604,616,628,640,652,664,676,688,700,713,725,737,749,761,773,785,797,809,825,841,857,873,889,905,922,938,954,970,986,1002,1018,1038,1058,1078,1098,1118,1138,1158,1178,1198,1218,1242,1266,1290,1314,1338,1362,1386,1411,1435,1463,1491,1519,1547,1575,1603,1631,1663,1695,1727,1759,1791,1823,1859,1895,1931,1967,2003,2039,2079,2119,2159,2199,2239,2283,2327,2371,2415,2459,2507,2555,2603,2651,2703,2755,2807,2859,2915,2971,3027,3083,3143,3203,3263,3327,3391,3455,3523,3591,3659,3731,3803,3876,3952,4028,4104,4184,4264,4348,4432,4516,4604,4692,4784,4876,4972,5068,5168,5268,5372,5476,5584,5692,5804,5916,6032,6148,6268,6388,6512,6640,6768,6900,7036,7172,7312},
 {4,13,19,27,35,44,54,64,75,87,99,112,126,139,154,168,183,199,214,230,247,263,280,297,314,331,349,366,384,402,420,438,456,475,493,511,530,548,567,586,604,623,642,660,679,698,716,735,753,772,791,809,828,846,865,884,902,920,939,957,976,994,1012,1030,1049,1067,1085,1103,1121,1139,1157,1175,1193,1211,1229,1246,1264,1282,1299,1317,1335,1352,1370,1387,1405,1422,1440,1457,1474,1491,1509,1526,1543,1560,1577,1595,1627,1660,1693,1725,1758,1791,1824,1856,1889,1922,1954,1987,2020,2052,2085,2118,2150,2183,2216,2248,2281,2313,2346,2378,2411,2459,2508,2556,2605,2653,2701,2750,2798,2847,2895,2943,2992,3040,3088,3137,3185,3234,3298,3362,3426,3491,3555,3619,3684,3748,3812,3876,3941,4005,4069,4149,4230,4310,4390,4470,4550,4631,4711,4791,4871,4967,5064,5160,5256,5352,5448,5544,5641,5737,5849,5961,6073,6185,6297,6410,6522,6650,6778,6906,7034,7162,7290,7435,7579,7723,7867,8011,8155,8315,8475,8635,8795,8956,9132,9308,9484,9660,9836,10028,10220,10412,10604,10812,11020,11228,11437,11661,11885,12109,12333,12573,12813,13053,13309,13565,13821,14093,14365,14637,14925,15213,15502,15806,16110,16414,16734,17054,17390,17726,18062,18414,18766,19134,19502,19886,20270,20670,21070,21486,21902,22334,22766,23214,23662,24126,24590,25070,25551,26047,26559,27071,27599,28143,28687,29247}
};

static const uint8_t cats_vp9d_b_height_log2_lookup[13] = {0,1,0,1,2,1,2,3,2,3,4,3,4};

static const uint8_t cats_vp9d_b_width_log2_lookup[13] = {0,0,1,1,1,2,2,2,3,3,3,4,4};

static const int8_t cats_vp9d_binary_tree[2] = {0,-1};

static const uint8_t cats_vp9d_cat_probs[7][14] = {
 {0,0,0,0,0,0,0,0,0,0,0,0,0,0},
 {159,0,0,0,0,0,0,0,0,0,0,0,0,0},
 {165,145,0,0,0,0,0,0,0,0,0,0,0,0},
 {173,148,140,0,0,0,0,0,0,0,0,0,0,0},
 {176,155,140,135,0,0,0,0,0,0,0,0,0,0},
 {180,157,141,134,130,0,0,0,0,0,0,0,0,0},
 {254,254,254,252,249,243,230,196,177,153,140,133,130,129}
};

static const uint8_t cats_vp9d_coefband_4x4[16] = {0,1,1,2,2,2,3,3,3,3,4,4,4,5,5,5};

static const uint8_t cats_vp9d_coefband_8x8plus[1024] = {0,1,1,2,2,2,3,3,3,3,4,4,4,4,4,4,4,4,4,4,4,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5};

static const uint8_t cats_vp9d_col_scan_16x16[256] = {0,16,32,48,1,64,17,80,33,96,49,2,65,112,18,81,34,128,50,97,3,66,144,19,113,35,82,160,98,51,129,4,67,176,20,114,145,83,36,99,130,52,192,5,161,68,115,21,146,84,208,177,37,131,100,53,162,224,69,6,116,193,147,85,22,240,132,38,178,101,163,54,209,117,70,7,148,194,86,179,225,23,133,39,164,8,102,210,241,55,195,118,149,71,180,24,87,226,134,165,211,40,103,56,72,150,196,242,119,9,181,227,88,166,25,135,41,104,212,57,151,197,120,73,243,182,136,167,213,89,10,228,105,152,198,26,42,121,183,244,168,58,137,229,74,214,90,153,199,184,11,106,245,27,122,230,169,43,215,59,200,138,185,246,75,12,91,154,216,231,107,28,44,201,123,170,60,247,232,76,139,13,92,217,186,248,155,108,29,124,45,202,233,171,61,14,77,140,15,249,93,30,187,156,218,46,109,125,62,172,78,203,31,141,234,94,47,188,63,157,110,250,219,79,126,204,173,142,95,189,111,235,158,220,251,127,174,143,205,236,159,190,221,252,175,206,237,191,253,222,238,207,254,223,239,255};

static const uint8_t cats_vp9d_col_scan_4x4[16] = {0,4,8,1,12,5,9,2,13,6,10,3,7,14,11,15};

static const uint8_t cats_vp9d_col_scan_8x8[64] = {0,8,16,1,24,9,32,17,2,40,25,10,33,18,48,3,26,41,11,56,19,34,4,49,27,42,12,35,20,57,50,28,5,43,13,36,58,51,21,44,6,29,59,37,14,52,22,7,45,60,30,15,38,53,23,46,31,61,39,54,47,62,55,63};

static const int8_t cats_vp9d_cols_partition_tree[2] = {-CV9_PARTITION_HORZ,-CV9_PARTITION_SPLIT};

static const uint16_t cats_vp9d_cos64_lookup[33] = {16384,16364,16305,16207,16069,15893,15679,15426,15137,14811,14449,14053,13623,13160,12665,12140,11585,11003,10394,9760,9102,8423,7723,7005,6270,5520,4756,3981,3196,2404,1606,804,0};

static const uint8_t cats_vp9d_counter_to_context[19] = {CV9_BOTH_PREDICTED,CV9_NEW_PLUS_NON_INTRA,CV9_BOTH_NEW,CV9_ZERO_PLUS_PREDICTED,CV9_NEW_PLUS_NON_INTRA,CV9_INVALID_CASE,CV9_BOTH_ZERO,CV9_INVALID_CASE,CV9_INVALID_CASE,CV9_INTRA_PLUS_NON_INTRA,CV9_INTRA_PLUS_NON_INTRA,CV9_INVALID_CASE,CV9_INTRA_PLUS_NON_INTRA,CV9_INVALID_CASE,CV9_INVALID_CASE,CV9_INVALID_CASE,CV9_INVALID_CASE,CV9_INVALID_CASE,CV9_BOTH_INTRA};

static const uint16_t cats_vp9d_dc_qlookup[3][256] = {
 {4,8,8,9,10,11,12,12,13,14,15,16,17,18,19,19,20,21,22,23,24,25,26,26,27,28,29,30,31,32,32,33,34,35,36,37,38,38,39,40,41,42,43,43,44,45,46,47,48,48,49,50,51,52,53,53,54,55,56,57,57,58,59,60,61,62,62,63,64,65,66,66,67,68,69,70,70,71,72,73,74,74,75,76,77,78,78,79,80,81,81,82,83,84,85,85,87,88,90,92,93,95,96,98,99,101,102,104,105,107,108,110,111,113,114,116,117,118,120,121,123,125,127,129,131,134,136,138,140,142,144,146,148,150,152,154,156,158,161,164,166,169,172,174,177,180,182,185,187,190,192,195,199,202,205,208,211,214,217,220,223,226,230,233,237,240,243,247,250,253,257,261,265,269,272,276,280,284,288,292,296,300,304,309,313,317,322,326,330,335,340,344,349,354,359,364,369,374,379,384,389,395,400,406,411,417,423,429,435,441,447,454,461,467,475,482,489,497,505,513,522,530,539,549,559,569,579,590,602,614,626,640,654,668,684,700,717,736,755,775,796,819,843,869,896,925,955,988,1022,1058,1098,1139,1184,1232,1282,1336},
 {4,9,10,13,15,17,20,22,25,28,31,34,37,40,43,47,50,53,57,60,64,68,71,75,78,82,86,90,93,97,101,105,109,113,116,120,124,128,132,136,140,143,147,151,155,159,163,166,170,174,178,182,185,189,193,197,200,204,208,212,215,219,223,226,230,233,237,241,244,248,251,255,259,262,266,269,273,276,280,283,287,290,293,297,300,304,307,310,314,317,321,324,327,331,334,337,343,350,356,362,369,375,381,387,394,400,406,412,418,424,430,436,442,448,454,460,466,472,478,484,490,499,507,516,525,533,542,550,559,567,576,584,592,601,609,617,625,634,644,655,666,676,687,698,708,718,729,739,749,759,770,782,795,807,819,831,844,856,868,880,891,906,920,933,947,961,975,988,1001,1015,1030,1045,1061,1076,1090,1105,1120,1137,1153,1170,1186,1202,1218,1236,1253,1271,1288,1306,1323,1342,1361,1379,1398,1416,1436,1456,1476,1496,1516,1537,1559,1580,1601,1624,1647,1670,1692,1717,1741,1766,1791,1817,1844,1871,1900,1929,1958,1990,2021,2054,2088,2123,2159,2197,2236,2276,2319,2363,2410,2458,2508,2561,2616,2675,2737,2802,2871,2944,3020,3102,3188,3280,3375,3478,3586,3702,3823,3953,4089,4236,4394,4559,4737,4929,5130,5347},
 {4,12,18,25,33,41,50,60,70,80,91,103,115,127,140,153,166,180,194,208,222,237,251,266,281,296,312,327,343,358,374,390,405,421,437,453,469,484,500,516,532,548,564,580,596,611,627,643,659,674,690,706,721,737,752,768,783,798,814,829,844,859,874,889,904,919,934,949,964,978,993,1008,1022,1037,1051,1065,1080,1094,1108,1122,1136,1151,1165,1179,1192,1206,1220,1234,1248,1261,1275,1288,1302,1315,1329,1342,1368,1393,1419,1444,1469,1494,1519,1544,1569,1594,1618,1643,1668,1692,1717,1741,1765,1789,1814,1838,1862,1885,1909,1933,1957,1992,2027,2061,2096,2130,2165,2199,2233,2267,2300,2334,2367,2400,2434,2467,2499,2532,2575,2618,2661,2704,2746,2788,2830,2872,2913,2954,2995,3036,3076,3127,3177,3226,3275,3324,3373,3421,3469,3517,3565,3621,3677,3733,3788,3843,3897,3951,4005,4058,4119,4181,4241,4301,4361,4420,4479,4546,4612,4677,4742,4807,4871,4942,5013,5083,5153,5222,5291,5367,5442,5517,5591,5665,5745,5825,5905,5984,6063,6149,6234,6319,6404,6495,6587,6678,6769,6867,6966,7064,7163,7269,7376,7483,7599,7715,7832,7958,8085,8214,8352,8492,8635,8788,8945,9104,9275,9450,9639,9832,10031,10245,10465,10702,10946,11210,11482,11776,12081,12409,12750,13118,13501,13913,14343,14807,15290,15812,16356,16943,17575,18237,18949,19718,20521,21387}
};

static const uint8_t cats_vp9d_default_coef_probs[4][2][2][6][6][3] = {
 {
  {
   {
    {
     {195,29,183},
     {84,49,136},
     {8,42,71},
     {0,0,0},
     {0,0,0},
     {0,0,0}
    },
    {
     {31,107,169},
     {35,99,159},
     {17,82,140},
     {8,66,114},
     {2,44,76},
     {1,19,32}
    },
    {
     {40,132,201},
     {29,114,187},
     {13,91,157},
     {7,75,127},
     {3,58,95},
     {1,28,47}
    },
    {
     {69,142,221},
     {42,122,201},
     {15,91,159},
     {6,67,121},
     {1,42,77},
     {1,17,31}
    },
    {
     {102,148,228},
     {67,117,204},
     {17,82,154},
     {6,59,114},
     {2,39,75},
     {1,15,29}
    },
    {
     {156,57,233},
     {119,57,212},
     {58,48,163},
     {29,40,124},
     {12,30,81},
     {3,12,31}
    }
   },
   {
    {
     {191,107,226},
     {124,117,204},
     {25,99,155},
     {0,0,0},
     {0,0,0},
     {0,0,0}
    },
    {
     {29,148,210},
     {37,126,194},
     {8,93,157},
     {2,68,118},
     {1,39,69},
     {1,17,33}
    },
    {
     {41,151,213},
     {27,123,193},
     {3,82,144},
     {1,58,105},
     {1,32,60},
     {1,13,26}
    },
    {
     {59,159,220},
     {23,126,198},
     {4,88,151},
     {1,66,114},
     {1,38,71},
     {1,18,34}
    },
    {
     {114,136,232},
     {51,114,207},
     {11,83,155},
     {3,56,105},
     {1,33,65},
     {1,17,34}
    },
    {
     {149,65,234},
     {121,57,215},
     {61,49,166},
     {28,36,114},
     {12,25,76},
     {3,16,42}
    }
   }
  },
  {
   {
    {
     {214,49,220},
     {132,63,188},
     {42,65,137},
     {0,0,0},
     {0,0,0},
     {0,0,0}
    },
    {
     {85,137,221},
     {104,131,216},
     {49,111,192},
     {21,87,155},
     {2,49,87},
     {1,16,28}
    },
    {
     {89,163,230},
     {90,137,220},
     {29,100,183},
     {10,70,135},
     {2,42,81},
     {1,17,33}
    },
    {
     {108,167,237},
     {55,133,222},
     {15,97,179},
     {4,72,135},
     {1,45,85},
     {1,19,38}
    },
    {
     {124,146,240},
     {66,124,224},
     {17,88,175},
     {4,58,122},
     {1,36,75},
     {1,18,37}
    },
    {
     {141,79,241},
     {126,70,227},
     {66,58,182},
     {30,44,136},
     {12,34,96},
     {2,20,47}
    }
   },
   {
    {
     {229,99,249},
     {143,111,235},
     {46,109,192},
     {0,0,0},
     {0,0,0},
     {0,0,0}
    },
    {
     {82,158,236},
     {94,146,224},
     {25,117,191},
     {9,87,149},
     {3,56,99},
     {1,33,57}
    },
    {
     {83,167,237},
     {68,145,222},
     {10,103,177},
     {2,72,131},
     {1,41,79},
     {1,20,39}
    },
    {
     {99,167,239},
     {47,141,224},
     {10,104,178},
     {2,73,133},
     {1,44,85},
     {1,22,47}
    },
    {
     {127,145,243},
     {71,129,228},
     {17,93,177},
     {3,61,124},
     {1,41,84},
     {1,21,52}
    },
    {
     {157,78,244},
     {140,72,231},
     {69,58,184},
     {31,44,137},
     {14,38,105},
     {8,23,61}
    }
   }
  }
 },
 {
  {
   {
    {
     {125,34,187},
     {52,41,133},
     {6,31,56},
     {0,0,0},
     {0,0,0},
     {0,0,0}
    },
    {
     {37,109,153},
     {51,102,147},
     {23,87,128},
     {8,67,101},
     {1,41,63},
     {1,19,29}
    },
    {
     {31,154,185},
     {17,127,175},
     {6,96,145},
     {2,73,114},
     {1,51,82},
     {1,28,45}
    },
    {
     {23,163,200},
     {10,131,185},
     {2,93,148},
     {1,67,111},
     {1,41,69},
     {1,14,24}
    },
    {
     {29,176,217},
     {12,145,201},
     {3,101,156},
     {1,69,111},
     {1,39,63},
     {1,14,23}
    },
    {
     {57,192,233},
     {25,154,215},
     {6,109,167},
     {3,78,118},
     {1,48,69},
     {1,21,29}
    }
   },
   {
    {
     {202,105,245},
     {108,106,216},
     {18,90,144},
     {0,0,0},
     {0,0,0},
     {0,0,0}
    },
    {
     {33,172,219},
     {64,149,206},
     {14,117,177},
     {5,90,141},
     {2,61,95},
     {1,37,57}
    },
    {
     {33,179,220},
     {11,140,198},
     {1,89,148},
     {1,60,104},
     {1,33,57},
     {1,12,21}
    },
    {
     {30,181,221},
     {8,141,198},
     {1,87,145},
     {1,58,100},
     {1,31,55},
     {1,12,20}
    },
    {
     {32,186,224},
     {7,142,198},
     {1,86,143},
     {1,58,100},
     {1,31,55},
     {1,12,22}
    },
    {
     {57,192,227},
     {20,143,204},
     {3,96,154},
     {1,68,112},
     {1,42,69},
     {1,19,32}
    }
   }
  },
  {
   {
    {
     {212,35,215},
     {113,47,169},
     {29,48,105},
     {0,0,0},
     {0,0,0},
     {0,0,0}
    },
    {
     {74,129,203},
     {106,120,203},
     {49,107,178},
     {19,84,144},
     {4,50,84},
     {1,15,25}
    },
    {
     {71,172,217},
     {44,141,209},
     {15,102,173},
     {6,76,133},
     {2,51,89},
     {1,24,42}
    },
    {
     {64,185,231},
     {31,148,216},
     {8,103,175},
     {3,74,131},
     {1,46,81},
     {1,18,30}
    },
    {
     {65,196,235},
     {25,157,221},
     {5,105,174},
     {1,67,120},
     {1,38,69},
     {1,15,30}
    },
    {
     {65,204,238},
     {30,156,224},
     {7,107,177},
     {2,70,124},
     {1,42,73},
     {1,18,34}
    }
   },
   {
    {
     {225,86,251},
     {144,104,235},
     {42,99,181},
     {0,0,0},
     {0,0,0},
     {0,0,0}
    },
    {
     {85,175,239},
     {112,165,229},
     {29,136,200},
     {12,103,162},
     {6,77,123},
     {2,53,84}
    },
    {
     {75,183,239},
     {30,155,221},
     {3,106,171},
     {1,74,128},
     {1,44,76},
     {1,17,28}
    },
    {
     {73,185,240},
     {27,159,222},
     {2,107,172},
     {1,75,127},
     {1,42,73},
     {1,17,29}
    },
    {
     {62,190,238},
     {21,159,222},
     {2,107,172},
     {1,72,122},
     {1,40,71},
     {1,18,32}
    },
    {
     {61,199,240},
     {27,161,226},
     {4,113,180},
     {1,76,129},
     {1,46,80},
     {1,23,41}
    }
   }
  }
 },
 {
  {
   {
    {
     {7,27,153},
     {5,30,95},
     {1,16,30},
     {0,0,0},
     {0,0,0},
     {0,0,0}
    },
    {
     {50,75,127},
     {57,75,124},
     {27,67,108},
     {10,54,86},
     {1,33,52},
     {1,12,18}
    },
    {
     {43,125,151},
     {26,108,148},
     {7,83,122},
     {2,59,89},
     {1,38,60},
     {1,17,27}
    },
    {
     {23,144,163},
     {13,112,154},
     {2,75,117},
     {1,50,81},
     {1,31,51},
     {1,14,23}
    },
    {
     {18,162,185},
     {6,123,171},
     {1,78,125},
     {1,51,86},
     {1,31,54},
     {1,14,23}
    },
    {
     {15,199,227},
     {3,150,204},
     {1,91,146},
     {1,55,95},
     {1,30,53},
     {1,11,20}
    }
   },
   {
    {
     {19,55,240},
     {19,59,196},
     {3,52,105},
     {0,0,0},
     {0,0,0},
     {0,0,0}
    },
    {
     {41,166,207},
     {104,153,199},
     {31,123,181},
     {14,101,152},
     {5,72,106},
     {1,36,52}
    },
    {
     {35,176,211},
     {12,131,190},
     {2,88,144},
     {1,60,101},
     {1,36,60},
     {1,16,28}
    },
    {
     {28,183,213},
     {8,134,191},
     {1,86,142},
     {1,56,96},
     {1,30,53},
     {1,12,20}
    },
    {
     {20,190,215},
     {4,135,192},
     {1,84,139},
     {1,53,91},
     {1,28,49},
     {1,11,20}
    },
    {
     {13,196,216},
     {2,137,192},
     {1,86,143},
     {1,57,99},
     {1,32,56},
     {1,13,24}
    }
   }
  },
  {
   {
    {
     {211,29,217},
     {96,47,156},
     {22,43,87},
     {0,0,0},
     {0,0,0},
     {0,0,0}
    },
    {
     {78,120,193},
     {111,116,186},
     {46,102,164},
     {15,80,128},
     {2,49,76},
     {1,18,28}
    },
    {
     {71,161,203},
     {42,132,192},
     {10,98,150},
     {3,69,109},
     {1,44,70},
     {1,18,29}
    },
    {
     {57,186,211},
     {30,140,196},
     {4,93,146},
     {1,62,102},
     {1,38,65},
     {1,16,27}
    },
    {
     {47,199,217},
     {14,145,196},
     {1,88,142},
     {1,57,98},
     {1,36,62},
     {1,15,26}
    },
    {
     {26,219,229},
     {5,155,207},
     {1,94,151},
     {1,60,104},
     {1,36,62},
     {1,16,28}
    }
   },
   {
    {
     {233,29,248},
     {146,47,220},
     {43,52,140},
     {0,0,0},
     {0,0,0},
     {0,0,0}
    },
    {
     {100,163,232},
     {179,161,222},
     {63,142,204},
     {37,113,174},
     {26,89,137},
     {18,68,97}
    },
    {
     {85,181,230},
     {32,146,209},
     {7,100,164},
     {3,71,121},
     {1,45,77},
     {1,18,30}
    },
    {
     {65,187,230},
     {20,148,207},
     {2,97,159},
     {1,68,116},
     {1,40,70},
     {1,14,29}
    },
    {
     {40,194,227},
     {8,147,204},
     {1,94,155},
     {1,65,112},
     {1,39,66},
     {1,14,26}
    },
    {
     {16,208,228},
     {3,151,207},
     {1,98,160},
     {1,67,117},
     {1,41,74},
     {1,17,31}
    }
   }
  }
 },
 {
  {
   {
    {
     {17,38,140},
     {7,34,80},
     {1,17,29},
     {0,0,0},
     {0,0,0},
     {0,0,0}
    },
    {
     {37,75,128},
     {41,76,128},
     {26,66,116},
     {12,52,94},
     {2,32,55},
     {1,10,16}
    },
    {
     {50,127,154},
     {37,109,152},
     {16,82,121},
     {5,59,85},
     {1,35,54},
     {1,13,20}
    },
    {
     {40,142,167},
     {17,110,157},
     {2,71,112},
     {1,44,72},
     {1,27,45},
     {1,11,17}
    },
    {
     {30,175,188},
     {9,124,169},
     {1,74,116},
     {1,48,78},
     {1,30,49},
     {1,11,18}
    },
    {
     {10,222,223},
     {2,150,194},
     {1,83,128},
     {1,48,79},
     {1,27,45},
     {1,11,17}
    }
   },
   {
    {
     {36,41,235},
     {29,36,193},
     {10,27,111},
     {0,0,0},
     {0,0,0},
     {0,0,0}
    },
    {
     {85,165,222},
     {177,162,215},
     {110,135,195},
     {57,113,168},
     {23,83,120},
     {10,49,61}
    },
    {
     {85,190,223},
     {36,139,200},
     {5,90,146},
     {1,60,103},
     {1,38,65},
     {1,18,30}
    },
    {
     {72,202,223},
     {23,141,199},
     {2,86,140},
     {1,56,97},
     {1,36,61},
     {1,16,27}
    },
    {
     {55,218,225},
     {13,145,200},
     {1,86,141},
     {1,57,99},
     {1,35,61},
     {1,13,22}
    },
    {
     {15,235,212},
     {1,132,184},
     {1,84,139},
     {1,57,97},
     {1,34,56},
     {1,14,23}
    }
   }
  },
  {
   {
    {
     {181,21,201},
     {61,37,123},
     {10,38,71},
     {0,0,0},
     {0,0,0},
     {0,0,0}
    },
    {
     {47,106,172},
     {95,104,173},
     {42,93,159},
     {18,77,131},
     {4,50,81},
     {1,17,23}
    },
    {
     {62,147,199},
     {44,130,189},
     {28,102,154},
     {18,75,115},
     {2,44,65},
     {1,12,19}
    },
    {
     {55,153,210},
     {24,130,194},
     {3,93,146},
     {1,61,97},
     {1,31,50},
     {1,10,16}
    },
    {
     {49,186,223},
     {17,148,204},
     {1,96,142},
     {1,53,83},
     {1,26,44},
     {1,11,17}
    },
    {
     {13,217,212},
     {2,136,180},
     {1,78,124},
     {1,50,83},
     {1,29,49},
     {1,14,23}
    }
   },
   {
    {
     {197,13,247},
     {82,17,222},
     {25,17,162},
     {0,0,0},
     {0,0,0},
     {0,0,0}
    },
    {
     {126,186,247},
     {234,191,243},
     {176,177,234},
     {104,158,220},
     {66,128,186},
     {55,90,137}
    },
    {
     {111,197,242},
     {46,158,219},
     {9,104,171},
     {2,65,125},
     {1,44,80},
     {1,17,91}
    },
    {
     {104,208,245},
     {39,168,224},
     {3,109,162},
     {1,79,124},
     {1,50,102},
     {1,43,102}
    },
    {
     {84,220,246},
     {31,177,231},
     {2,115,180},
     {1,79,134},
     {1,55,77},
     {1,60,79}
    },
    {
     {43,243,240},
     {8,180,217},
     {1,115,166},
     {1,84,121},
     {1,51,67},
     {1,16,6}
    }
   }
  }
 }
};

static const uint8_t cats_vp9d_default_comp_mode_prob[5] = {239,183,119,96,41};

static const uint8_t cats_vp9d_default_comp_ref_prob[5] = {50,126,123,221,226};

static const uint8_t cats_vp9d_default_inter_mode_probs[7][3] = {
 {2,173,34},
 {7,145,85},
 {7,166,63},
 {7,94,66},
 {8,64,46},
 {17,81,31},
 {25,29,30}
};

static const uint8_t cats_vp9d_default_interp_filter_probs[4][2] = {
 {235,162},
 {36,255},
 {34,3},
 {149,144}
};

static const uint8_t cats_vp9d_default_is_inter_prob[4] = {9,102,187,225};

static const uint8_t cats_vp9d_default_mv_bits_prob[2][10] = {
 {136,140,148,160,176,192,224,234,234,240},
 {136,140,148,160,176,192,224,234,234,240}
};

static const uint8_t cats_vp9d_default_mv_class0_bit_prob[2] = {216,208};

static const uint8_t cats_vp9d_default_mv_class0_fr_probs[2][2][3] = {
 {
  {128,128,64},
  {96,112,64}
 },
 {
  {128,128,64},
  {96,112,64}
 }
};

static const uint8_t cats_vp9d_default_mv_class0_hp_prob[2] = {160,160};

static const uint8_t cats_vp9d_default_mv_class_probs[2][10] = {
 {224,144,192,168,192,176,192,198,198,245},
 {216,128,176,160,176,176,192,198,198,208}
};

static const uint8_t cats_vp9d_default_mv_fr_probs[2][3] = {
 {64,96,64},
 {64,96,64}
};

static const uint8_t cats_vp9d_default_mv_hp_prob[2] = {128,128};

static const uint8_t cats_vp9d_default_mv_joint_probs[3] = {32,64,96};

static const uint8_t cats_vp9d_default_mv_sign_prob[2] = {128,128};

static const uint8_t cats_vp9d_default_partition_probs[16][3] = {
 {199,122,141},
 {147,63,159},
 {148,133,118},
 {121,104,114},
 {174,73,87},
 {92,41,83},
 {82,99,50},
 {53,39,39},
 {177,58,59},
 {68,26,63},
 {52,79,25},
 {17,14,12},
 {222,34,30},
 {72,16,44},
 {58,32,12},
 {10,7,6}
};

static const uint8_t cats_vp9d_default_scan_16x16[256] = {0,16,1,32,17,2,48,33,18,3,64,34,49,19,65,80,50,4,35,66,20,81,96,51,5,36,82,97,67,112,21,52,98,37,83,113,6,68,128,53,22,99,114,84,7,129,38,69,100,115,144,130,85,54,23,8,145,39,70,116,101,131,160,146,55,86,24,71,132,117,161,40,9,102,147,176,162,87,56,25,133,118,177,148,72,103,41,163,10,192,178,88,57,134,149,119,26,164,73,104,193,42,179,208,11,135,89,165,120,150,58,194,180,27,74,209,105,151,136,43,90,224,166,195,181,121,210,59,12,152,106,167,196,75,137,225,211,240,182,122,91,28,197,13,226,168,183,153,44,212,138,107,241,60,29,123,198,184,227,169,242,76,213,154,45,92,14,199,139,61,228,214,170,185,243,108,77,155,30,15,200,229,124,215,244,93,46,186,171,201,109,140,230,62,216,245,31,125,78,156,231,47,187,202,217,94,246,141,63,232,172,110,247,157,79,218,203,126,233,188,248,95,173,142,219,111,249,234,158,127,189,204,250,235,143,174,220,205,159,251,190,221,175,236,237,191,206,252,222,253,207,238,223,254,239,255};

static const uint16_t cats_vp9d_default_scan_32x32[1024] = {0,32,1,64,33,2,96,65,34,128,3,97,66,160,129,35,98,4,67,130,161,192,36,99,224,5,162,193,68,131,37,100,225,194,256,163,69,132,6,226,257,288,195,101,164,38,258,7,227,289,133,320,70,196,165,290,259,228,39,321,102,352,8,197,71,134,322,291,260,353,384,229,166,103,40,354,323,292,135,385,198,261,72,9,416,167,386,355,230,324,104,293,41,417,199,136,262,387,448,325,356,10,73,418,231,168,449,294,388,105,419,263,42,200,357,450,137,480,74,326,232,11,389,169,295,420,106,451,481,358,264,327,201,43,138,512,482,390,296,233,170,421,75,452,359,12,513,265,483,328,107,202,514,544,422,391,453,139,44,234,484,297,360,171,76,515,545,266,329,454,13,423,203,108,546,485,576,298,235,140,361,330,172,547,45,455,267,577,486,77,204,362,608,14,299,578,109,236,487,609,331,141,579,46,15,173,610,363,78,205,16,110,237,611,142,47,174,79,206,17,111,238,48,143,80,175,112,207,49,18,239,81,113,19,50,82,114,51,83,115,640,516,392,268,144,20,672,641,548,517,424,393,300,269,176,145,52,21,704,673,642,580,549,518,456,425,394,332,301,270,208,177,146,84,53,22,736,705,674,643,612,581,550,519,488,457,426,395,364,333,302,271,240,209,178,147,116,85,54,23,737,706,675,613,582,551,489,458,427,365,334,303,241,210,179,117,86,55,738,707,614,583,490,459,366,335,242,211,118,87,739,615,491,367,243,119,768,644,520,396,272,148,24,800,769,676,645,552,521,428,397,304,273,180,149,56,25,832,801,770,708,677,646,584,553,522,460,429,398,336,305,274,212,181,150,88,57,26,864,833,802,771,740,709,678,647,616,585,554,523,492,461,430,399,368,337,306,275,244,213,182,151,120,89,58,27,865,834,803,741,710,679,617,586,555,493,462,431,369,338,307,245,214,183,121,90,59,866,835,742,711,618,587,494,463,370,339,246,215,122,91,867,743,619,495,371,247,123,896,772,648,524,400,276,152,28,928,897,804,773,680,649,556,525,432,401,308,277,184,153,60,29,960,929,898,836,805,774,712,681,650,588,557,526,464,433,402,340,309,278,216,185,154,92,61,30,992,961,930,899,868,837,806,775,744,713,682,651,620,589,558,527,496,465,434,403,372,341,310,279,248,217,186,155,124,93,62,31,993,962,931,869,838,807,745,714,683,621,590,559,497,466,435,373,342,311,249,218,187,125,94,63,994,963,870,839,746,715,622,591,498,467,374,343,250,219,126,95,995,871,747,623,499,375,251,127,900,776,652,528,404,280,156,932,901,808,777,684,653,560,529,436,405,312,281,188,157,964,933,902,840,809,778,716,685,654,592,561,530,468,437,406,344,313,282,220,189,158,996,965,934,903,872,841,810,779,748,717,686,655,624,593,562,531,500,469,438,407,376,345,314,283,252,221,190,159,997,966,935,873,842,811,749,718,687,625,594,563,501,470,439,377,346,315,253,222,191,998,967,874,843,750,719,626,595,502,471,378,347,254,223,999,875,751,627,503,379,255,904,780,656,532,408,284,936,905,812,781,688,657,564,533,440,409,316,285,968,937,906,844,813,782,720,689,658,596,565,534,472,441,410,348,317,286,1000,969,938,907,876,845,814,783,752,721,690,659,628,597,566,535,504,473,442,411,380,349,318,287,1001,970,939,877,846,815,753,722,691,629,598,567,505,474,443,381,350,319,1002,971,878,847,754,723,630,599,506,475,382,351,1003,879,755,631,507,383,908,784,660,536,412,940,909,816,785,692,661,568,537,444,413,972,941,910,848,817,786,724,693,662,600,569,538,476,445,414,1004,973,942,911,880,849,818,787,756,725,694,663,632,601,570,539,508,477,446,415,1005,974,943,881,850,819,757,726,695,633,602,571,509,478,447,1006,975,882,851,758,727,634,603,510,479,1007,883,759,635,511,912,788,664,540,944,913,820,789,696,665,572,541,976,945,914,852,821,790,728,697,666,604,573,542,1008,977,946,915,884,853,822,791,760,729,698,667,636,605,574,543,1009,978,947,885,854,823,761,730,699,637,606,575,1010,979,886,855,762,731,638,607,1011,887,763,639,916,792,668,948,917,824,793,700,669,980,949,918,856,825,794,732,701,670,1012,981,950,919,888,857,826,795,764,733,702,671,1013,982,951,889,858,827,765,734,703,1014,983,890,859,766,735,1015,891,767,920,796,952,921,828,797,984,953,922,860,829,798,1016,985,954,923,892,861,830,799,1017,986,955,893,862,831,1018,987,894,863,1019,895,924,956,925,988,957,926,1020,989,958,927,1021,990,959,1022,991,1023};

static const uint8_t cats_vp9d_default_scan_4x4[16] = {0,4,1,5,8,2,12,9,3,6,13,10,7,14,11,15};

static const uint8_t cats_vp9d_default_scan_8x8[64] = {0,8,1,16,9,2,17,24,10,3,18,25,32,11,4,26,33,19,40,12,34,27,5,41,20,48,13,35,42,28,21,6,49,56,36,43,29,7,14,50,57,44,22,37,15,51,58,30,45,23,52,59,38,31,60,53,46,39,61,54,47,62,55,63};

static const uint8_t cats_vp9d_default_single_ref_prob[5][2] = {
 {33,16},
 {77,74},
 {142,142},
 {172,170},
 {238,247}
};

static const uint8_t cats_vp9d_default_skip_prob[3] = {192,128,64};

static const uint8_t cats_vp9d_default_tx_probs[4][2][3] = {
 {
  {0,0,0},
  {0,0,0}
 },
 {
  {100,0,0},
  {66,0,0}
 },
 {
  {20,152,0},
  {15,101,0}
 },
 {
  {3,136,37},
  {5,52,13}
 }
};

static const uint8_t cats_vp9d_default_uv_mode_probs[10][9] = {
 {120,7,76,176,208,126,28,54,103},
 {48,12,154,155,139,90,34,117,119},
 {67,6,25,204,243,158,13,21,96},
 {97,5,44,131,176,139,48,68,97},
 {83,5,42,156,111,152,26,49,152},
 {80,5,58,178,74,83,33,62,145},
 {86,5,32,154,192,168,14,22,163},
 {85,5,32,156,216,148,19,29,73},
 {77,7,64,116,132,122,37,126,120},
 {101,21,107,181,192,103,19,67,125}
};

static const uint8_t cats_vp9d_default_y_mode_probs[4][9] = {
 {65,32,18,144,162,194,41,51,98},
 {132,68,18,165,217,196,45,40,78},
 {173,80,19,176,240,193,64,35,46},
 {221,135,38,194,248,121,96,85,29}
};

static const uint8_t cats_vp9d_energy_class[12] = {0,1,2,3,3,4,4,5,5,5,5,5};

static const uint8_t cats_vp9d_extra_bits[11][3] = {
 {0,0,0},
 {0,0,1},
 {0,0,2},
 {0,0,3},
 {0,0,4},
 {1,1,5},
 {2,2,7},
 {3,3,11},
 {4,4,19},
 {5,5,35},
 {6,14,67}
};

static const uint8_t cats_vp9d_idx_n_column_to_subblock[4][2] = {
 {1,2},
 {1,3},
 {3,2},
 {3,3}
};

static const int8_t cats_vp9d_inter_mode_tree[10] = {CV9_ZEROMV,-CV9_NEARESTMV,2,CV9_NEARESTMV,-CV9_NEARESTMV,4,CV9_NEARMV,-CV9_NEARESTMV,CV9_NEWMV,-CV9_NEARESTMV};

static const int8_t cats_vp9d_interp_filter_tree[4] = {-CV9_EIGHTTAP,2,-CV9_EIGHTTAP_SMOOTH,-CV9_EIGHTTAP_SHARP};

static const int8_t cats_vp9d_intra_mode_tree[18] = {-CV9_DC_PRED,2,-CV9_TM_PRED,4,-CV9_V_PRED,6,8,12,-CV9_H_PRED,10,-CV9_D135_PRED,-CV9_D117_PRED,-CV9_D45_PRED,14,-CV9_D63_PRED,16,-CV9_D153_PRED,-CV9_D207_PRED};

static const uint8_t cats_vp9d_inv_map_table[255] = {7,20,33,46,59,72,85,98,111,124,137,150,163,176,189,202,215,228,241,254,1,2,3,4,5,6,8,9,10,11,12,13,14,15,16,17,18,19,21,22,23,24,25,26,27,28,29,30,31,32,34,35,36,37,38,39,40,41,42,43,44,45,47,48,49,50,51,52,53,54,55,56,57,58,60,61,62,63,64,65,66,67,68,69,70,71,73,74,75,76,77,78,79,80,81,82,83,84,86,87,88,89,90,91,92,93,94,95,96,97,99,100,101,102,103,104,105,106,107,108,109,110,112,113,114,115,116,117,118,119,120,121,122,123,125,126,127,128,129,130,131,132,133,134,135,136,138,139,140,141,142,143,144,145,146,147,148,149,151,152,153,154,155,156,157,158,159,160,161,162,164,165,166,167,168,169,170,171,172,173,174,175,177,178,179,180,181,182,183,184,185,186,187,188,190,191,192,193,194,195,196,197,198,199,200,201,203,204,205,206,207,208,209,210,211,212,213,214,216,217,218,219,220,221,222,223,224,225,226,227,229,230,231,232,233,234,235,236,237,238,239,240,242,243,244,245,246,247,248,249,250,251,252,253,253};

static const uint8_t cats_vp9d_kf_partition_probs[16][3] = {
 {158,97,94},
 {93,24,99},
 {85,119,44},
 {62,59,67},
 {149,53,53},
 {94,20,48},
 {83,53,24},
 {52,18,18},
 {150,40,39},
 {78,12,26},
 {67,33,11},
 {24,7,5},
 {174,35,49},
 {68,11,27},
 {57,15,9},
 {12,3,3}
};

static const uint8_t cats_vp9d_kf_uv_mode_probs[10][9] = {
 {144,11,54,157,195,130,46,58,108},
 {118,15,123,148,131,101,44,93,131},
 {113,12,23,188,226,142,26,32,125},
 {120,11,50,123,163,135,64,77,103},
 {113,9,36,155,111,157,32,44,161},
 {116,9,55,176,76,96,37,61,149},
 {115,9,28,141,161,167,21,25,193},
 {120,12,32,145,195,142,32,38,86},
 {116,12,64,120,140,125,49,115,121},
 {102,19,66,162,182,122,35,59,128}
};

static const uint8_t cats_vp9d_kf_y_mode_probs[10][10][9] = {
 {
  {137,30,42,148,151,207,70,52,91},
  {92,45,102,136,116,180,74,90,100},
  {73,32,19,187,222,215,46,34,100},
  {91,30,32,116,121,186,93,86,94},
  {72,35,36,149,68,206,68,63,105},
  {73,31,28,138,57,124,55,122,151},
  {67,23,21,140,126,197,40,37,171},
  {86,27,28,128,154,212,45,43,53},
  {74,32,27,107,86,160,63,134,102},
  {59,67,44,140,161,202,78,67,119}
 },
 {
  {63,36,126,146,123,158,60,90,96},
  {43,46,168,134,107,128,69,142,92},
  {44,29,68,159,201,177,50,57,77},
  {58,38,76,114,97,172,78,133,92},
  {46,41,76,140,63,184,69,112,57},
  {38,32,85,140,46,112,54,151,133},
  {39,27,61,131,110,175,44,75,136},
  {52,30,74,113,130,175,51,64,58},
  {47,35,80,100,74,143,64,163,74},
  {36,61,116,114,128,162,80,125,82}
 },
 {
  {82,26,26,171,208,204,44,32,105},
  {55,44,68,166,179,192,57,57,108},
  {42,26,11,199,241,228,23,15,85},
  {68,42,19,131,160,199,55,52,83},
  {58,50,25,139,115,232,39,52,118},
  {50,35,33,153,104,162,64,59,131},
  {44,24,16,150,177,202,33,19,156},
  {55,27,12,153,203,218,26,27,49},
  {53,49,21,110,116,168,59,80,76},
  {38,72,19,168,203,212,50,50,107}
 },
 {
  {103,26,36,129,132,201,83,80,93},
  {59,38,83,112,103,162,98,136,90},
  {62,30,23,158,200,207,59,57,50},
  {67,30,29,84,86,191,102,91,59},
  {60,32,33,112,71,220,64,89,104},
  {53,26,34,130,56,149,84,120,103},
  {53,21,23,133,109,210,56,77,172},
  {77,19,29,112,142,228,55,66,36},
  {61,29,29,93,97,165,83,175,162},
  {47,47,43,114,137,181,100,99,95}
 },
 {
  {69,23,29,128,83,199,46,44,101},
  {53,40,55,139,69,183,61,80,110},
  {40,29,19,161,180,207,43,24,91},
  {60,34,19,105,61,198,53,64,89},
  {52,31,22,158,40,209,58,62,89},
  {44,31,29,147,46,158,56,102,198},
  {35,19,12,135,87,209,41,45,167},
  {55,25,21,118,95,215,38,39,66},
  {51,38,25,113,58,164,70,93,97},
  {47,54,34,146,108,203,72,103,151}
 },
 {
  {64,19,37,156,66,138,49,95,133},
  {46,27,80,150,55,124,55,121,135},
  {36,23,27,165,149,166,54,64,118},
  {53,21,36,131,63,163,60,109,81},
  {40,26,35,154,40,185,51,97,123},
  {35,19,34,179,19,97,48,129,124},
  {36,20,26,136,62,164,33,77,154},
  {45,18,32,130,90,157,40,79,91},
  {45,26,28,129,45,129,49,147,123},
  {38,44,51,136,74,162,57,97,121}
 },
 {
  {75,17,22,136,138,185,32,34,166},
  {56,39,58,133,117,173,48,53,187},
  {35,21,12,161,212,207,20,23,145},
  {56,29,19,117,109,181,55,68,112},
  {47,29,17,153,64,220,59,51,114},
  {46,16,24,136,76,147,41,64,172},
  {34,17,11,108,152,187,13,15,209},
  {51,24,14,115,133,209,32,26,104},
  {55,30,18,122,79,179,44,88,116},
  {37,49,25,129,168,164,41,54,148}
 },
 {
  {82,22,32,127,143,213,39,41,70},
  {62,44,61,123,105,189,48,57,64},
  {47,25,17,175,222,220,24,30,86},
  {68,36,17,106,102,206,59,74,74},
  {57,39,23,151,68,216,55,63,58},
  {49,30,35,141,70,168,82,40,115},
  {51,25,15,136,129,202,38,35,139},
  {68,26,16,111,141,215,29,28,28},
  {59,39,19,114,75,180,77,104,42},
  {40,61,26,126,152,206,61,59,93}
 },
 {
  {78,23,39,111,117,170,74,124,94},
  {48,34,86,101,92,146,78,179,134},
  {47,22,24,138,187,178,68,69,59},
  {56,25,33,105,112,187,95,177,129},
  {48,31,27,114,63,183,82,116,56},
  {43,28,37,121,63,123,61,192,169},
  {42,17,24,109,97,177,56,76,122},
  {58,18,28,105,139,182,70,92,63},
  {46,23,32,74,86,150,67,183,88},
  {36,38,48,92,122,165,88,137,91}
 },
 {
  {65,70,60,155,159,199,61,60,81},
  {44,78,115,132,119,173,71,112,93},
  {39,38,21,184,227,206,42,32,64},
  {58,47,36,124,137,193,80,82,78},
  {49,50,35,144,95,205,63,78,59},
  {41,53,52,148,71,142,65,128,51},
  {40,36,28,143,143,202,40,55,137},
  {52,34,29,129,183,227,42,35,43},
  {42,44,44,104,105,164,64,130,80},
  {43,81,53,140,169,204,68,84,72}
 }
};

static const uint8_t cats_vp9d_literal_to_type[4] = {CV9_EIGHTTAP_SMOOTH,CV9_EIGHTTAP,CV9_EIGHTTAP_SHARP,CV9_BILINEAR};

static const uint8_t cats_vp9d_max_txsize_lookup[13] = {CV9_TX_4X4,CV9_TX_4X4,CV9_TX_4X4,CV9_TX_8X8,CV9_TX_8X8,CV9_TX_8X8,CV9_TX_16X16,CV9_TX_16X16,CV9_TX_16X16,CV9_TX_32X32,CV9_TX_32X32,CV9_TX_32X32,CV9_TX_32X32};

static const uint8_t cats_vp9d_mi_height_log2_lookup[13] = {0,0,0,0,1,0,1,2,1,2,3,2,3};

static const uint8_t cats_vp9d_mi_width_log2_lookup[13] = {0,0,0,0,0,1,1,1,2,2,2,3,3};

static const uint8_t cats_vp9d_mode2txfm_map[14] = {CV9_DCT_DCT,CV9_ADST_DCT,CV9_DCT_ADST,CV9_DCT_DCT,CV9_ADST_ADST,CV9_ADST_DCT,CV9_DCT_ADST,CV9_DCT_ADST,CV9_ADST_DCT,CV9_ADST_ADST,CV9_DCT_DCT,CV9_DCT_DCT,CV9_DCT_DCT,CV9_DCT_DCT};

static const uint8_t cats_vp9d_mode_2_counter[14] = {9,9,9,9,9,9,9,9,9,9,0,0,3,1};

static const int8_t cats_vp9d_mv_class_tree[20] = {-CV9_MV_CLASS_0,2,-CV9_MV_CLASS_1,4,6,8,-CV9_MV_CLASS_2,-CV9_MV_CLASS_3,10,12,-CV9_MV_CLASS_4,-CV9_MV_CLASS_5,-CV9_MV_CLASS_6,14,16,18,-CV9_MV_CLASS_7,-CV9_MV_CLASS_8,-CV9_MV_CLASS_9,-CV9_MV_CLASS_10};

static const int8_t cats_vp9d_mv_fr_tree[6] = {-0,2,-1,4,-2,-3};

static const int8_t cats_vp9d_mv_joint_tree[6] = {-CV9_MV_JOINT_ZERO,2,-CV9_MV_JOINT_HNZVZ,4,-CV9_MV_JOINT_HZVNZ,-CV9_MV_JOINT_HNZVNZ};

static const int8_t cats_vp9d_mv_ref_blocks[13][8][2] = {
 {
  {-1,0},
  {0,-1},
  {-1,-1},
  {-2,0},
  {0,-2},
  {-2,-1},
  {-1,-2},
  {-2,-2}
 },
 {
  {-1,0},
  {0,-1},
  {-1,-1},
  {-2,0},
  {0,-2},
  {-2,-1},
  {-1,-2},
  {-2,-2}
 },
 {
  {-1,0},
  {0,-1},
  {-1,-1},
  {-2,0},
  {0,-2},
  {-2,-1},
  {-1,-2},
  {-2,-2}
 },
 {
  {-1,0},
  {0,-1},
  {-1,-1},
  {-2,0},
  {0,-2},
  {-2,-1},
  {-1,-2},
  {-2,-2}
 },
 {
  {0,-1},
  {-1,0},
  {1,-1},
  {-1,-1},
  {0,-2},
  {-2,0},
  {-2,-1},
  {-1,-2}
 },
 {
  {-1,0},
  {0,-1},
  {-1,1},
  {-1,-1},
  {-2,0},
  {0,-2},
  {-1,-2},
  {-2,-1}
 },
 {
  {-1,0},
  {0,-1},
  {-1,1},
  {1,-1},
  {-1,-1},
  {-3,0},
  {0,-3},
  {-3,-3}
 },
 {
  {0,-1},
  {-1,0},
  {2,-1},
  {-1,-1},
  {-1,1},
  {0,-3},
  {-3,0},
  {-3,-3}
 },
 {
  {-1,0},
  {0,-1},
  {-1,2},
  {-1,-1},
  {1,-1},
  {-3,0},
  {0,-3},
  {-3,-3}
 },
 {
  {-1,1},
  {1,-1},
  {-1,2},
  {2,-1},
  {-1,-1},
  {-3,0},
  {0,-3},
  {-3,-3}
 },
 {
  {0,-1},
  {-1,0},
  {4,-1},
  {-1,2},
  {-1,-1},
  {0,-3},
  {-3,0},
  {2,-1}
 },
 {
  {-1,0},
  {0,-1},
  {-1,4},
  {2,-1},
  {-1,-1},
  {-3,0},
  {0,-3},
  {-1,2}
 },
 {
  {-1,3},
  {3,-1},
  {-1,4},
  {4,-1},
  {-1,-1},
  {-1,0},
  {0,-1},
  {-1,6}
 }
};

static const uint8_t cats_vp9d_num_4x4_blocks_high_lookup[13] = {1,2,1,2,4,2,4,8,4,8,16,8,16};

static const uint8_t cats_vp9d_num_4x4_blocks_wide_lookup[13] = {1,1,2,2,2,4,4,4,8,8,8,16,16};

static const uint8_t cats_vp9d_num_8x8_blocks_high_lookup[13] = {1,1,1,1,2,1,2,4,2,4,8,4,8};

static const uint8_t cats_vp9d_num_8x8_blocks_wide_lookup[13] = {1,1,1,1,1,2,2,2,4,4,4,8,8};

static const uint8_t cats_vp9d_pareto_table[128][8] = {
 {3,86,128,6,86,23,88,29},
 {9,86,129,17,88,61,94,76},
 {15,87,129,28,89,93,100,110},
 {20,88,130,38,91,118,106,136},
 {26,89,131,48,92,139,111,156},
 {31,90,131,58,94,156,117,171},
 {37,90,132,66,95,171,122,184},
 {42,91,132,75,97,183,127,194},
 {47,92,133,83,98,193,132,202},
 {52,93,133,90,100,201,137,208},
 {57,94,134,98,101,208,142,214},
 {62,94,135,105,103,214,146,218},
 {66,95,135,111,104,219,151,222},
 {71,96,136,117,106,224,155,225},
 {76,97,136,123,107,227,159,228},
 {80,98,137,129,109,231,162,231},
 {84,98,138,134,110,234,166,233},
 {89,99,138,140,112,236,170,235},
 {93,100,139,145,113,238,173,236},
 {97,101,140,149,115,240,176,238},
 {101,102,140,154,116,242,179,239},
 {105,103,141,158,118,243,182,240},
 {109,104,141,162,119,244,185,241},
 {113,104,142,166,120,245,187,242},
 {116,105,143,170,122,246,190,243},
 {120,106,143,173,123,247,192,244},
 {123,107,144,177,125,248,195,244},
 {127,108,145,180,126,249,197,245},
 {130,109,145,183,128,249,199,245},
 {134,110,146,186,129,250,201,246},
 {137,111,147,189,131,251,203,246},
 {140,112,147,192,132,251,205,247},
 {143,113,148,194,133,251,207,247},
 {146,114,149,197,135,252,208,248},
 {149,115,149,199,136,252,210,248},
 {152,115,150,201,138,252,211,248},
 {155,116,151,204,139,253,213,249},
 {158,117,151,206,140,253,214,249},
 {161,118,152,208,142,253,216,249},
 {163,119,153,210,143,253,217,249},
 {166,120,153,212,144,254,218,250},
 {168,121,154,213,146,254,220,250},
 {171,122,155,215,147,254,221,250},
 {173,123,155,217,148,254,222,250},
 {176,124,156,218,150,254,223,250},
 {178,125,157,220,151,254,224,251},
 {180,126,157,221,152,254,225,251},
 {183,127,158,222,153,254,226,251},
 {185,128,159,224,155,255,227,251},
 {187,129,160,225,156,255,228,251},
 {189,131,160,226,157,255,228,251},
 {191,132,161,227,159,255,229,251},
 {193,133,162,228,160,255,230,252},
 {195,134,163,230,161,255,231,252},
 {197,135,163,231,162,255,231,252},
 {199,136,164,232,163,255,232,252},
 {201,137,165,233,165,255,233,252},
 {202,138,166,233,166,255,233,252},
 {204,139,166,234,167,255,234,252},
 {206,140,167,235,168,255,235,252},
 {207,141,168,236,169,255,235,252},
 {209,142,169,237,171,255,236,252},
 {210,144,169,237,172,255,236,252},
 {212,145,170,238,173,255,237,252},
 {214,146,171,239,174,255,237,253},
 {215,147,172,240,175,255,238,253},
 {216,148,173,240,176,255,238,253},
 {218,149,173,241,177,255,239,253},
 {219,150,174,241,179,255,239,253},
 {220,152,175,242,180,255,240,253},
 {222,153,176,242,181,255,240,253},
 {223,154,177,243,182,255,240,253},
 {224,155,178,244,183,255,241,253},
 {225,156,178,244,184,255,241,253},
 {226,158,179,244,185,255,242,253},
 {228,159,180,245,186,255,242,253},
 {229,160,181,245,187,255,242,253},
 {230,161,182,246,188,255,243,253},
 {231,163,183,246,189,255,243,253},
 {232,164,184,247,190,255,243,253},
 {233,165,185,247,191,255,244,253},
 {234,166,185,247,192,255,244,253},
 {235,168,186,248,193,255,244,253},
 {236,169,187,248,194,255,244,253},
 {236,170,188,248,195,255,245,253},
 {237,171,189,249,196,255,245,254},
 {238,173,190,249,197,255,245,254},
 {239,174,191,249,198,255,245,254},
 {240,175,192,249,199,255,246,254},
 {240,177,193,250,200,255,246,254},
 {241,178,194,250,201,255,246,254},
 {242,179,195,250,202,255,246,254},
 {242,181,196,250,203,255,247,254},
 {243,182,197,251,204,255,247,254},
 {244,184,198,251,205,255,247,254},
 {244,185,199,251,206,255,247,254},
 {245,186,200,251,207,255,247,254},
 {246,188,201,252,207,255,248,254},
 {246,189,202,252,208,255,248,254},
 {247,191,203,252,209,255,248,254},
 {247,192,204,252,210,255,248,254},
 {248,194,205,252,211,255,248,254},
 {248,195,206,252,212,255,249,254},
 {249,197,207,253,213,255,249,254},
 {249,198,208,253,214,255,249,254},
 {250,200,210,253,215,255,249,254},
 {250,201,211,253,215,255,249,254},
 {250,203,212,253,216,255,249,254},
 {251,204,213,253,217,255,250,254},
 {251,206,214,254,218,255,250,254},
 {252,207,216,254,219,255,250,254},
 {252,209,217,254,220,255,250,254},
 {252,211,218,254,221,255,250,254},
 {253,213,219,254,222,255,250,254},
 {253,214,221,254,223,255,250,254},
 {253,216,222,254,224,255,251,254},
 {253,218,224,254,225,255,251,254},
 {254,220,225,254,225,255,251,254},
 {254,222,227,255,226,255,251,254},
 {254,224,228,255,227,255,251,254},
 {254,226,230,255,228,255,251,254},
 {255,228,231,255,230,255,251,254},
 {255,230,233,255,231,255,252,254},
 {255,232,235,255,232,255,252,254},
 {255,235,237,255,233,255,252,254},
 {255,238,240,255,235,255,252,255},
 {255,241,243,255,236,255,252,254},
 {255,246,247,255,239,255,253,255}
};

static const int8_t cats_vp9d_partition_tree[6] = {-CV9_PARTITION_NONE,2,-CV9_PARTITION_HORZ,4,-CV9_PARTITION_VERT,-CV9_PARTITION_SPLIT};

static const uint8_t cats_vp9d_row_scan_16x16[256] = {0,1,2,16,3,17,4,18,32,5,33,19,6,34,48,20,49,7,35,21,50,64,8,36,65,22,51,37,80,9,66,52,23,38,81,67,10,53,24,82,68,96,39,11,54,83,97,69,25,98,84,40,112,55,12,70,99,113,85,26,41,56,114,100,13,71,128,86,27,115,101,129,42,57,72,116,14,87,130,102,144,73,131,117,28,58,15,88,43,145,103,132,146,118,74,160,89,133,104,29,59,147,119,44,161,148,90,105,134,162,120,176,75,135,149,30,60,163,177,45,121,91,106,164,178,150,192,136,165,179,31,151,193,76,122,61,137,194,107,152,180,208,46,166,167,195,92,181,138,209,123,153,224,196,77,168,210,182,240,108,197,62,154,225,183,169,211,47,139,93,184,226,212,241,198,170,124,155,199,78,213,185,109,227,200,63,228,242,140,214,171,186,156,229,243,125,94,201,244,215,216,230,141,187,202,79,172,110,157,245,217,231,95,246,232,126,203,247,233,173,218,142,111,158,188,248,127,234,219,249,189,204,143,174,159,250,235,205,220,175,190,251,221,191,206,236,207,237,252,222,253,223,238,239,254,255};

static const uint8_t cats_vp9d_row_scan_4x4[16] = {0,1,4,2,5,3,6,8,9,7,12,10,13,11,14,15};

static const uint8_t cats_vp9d_row_scan_8x8[64] = {0,1,2,8,9,3,16,10,4,17,11,24,5,18,25,12,19,26,32,6,13,20,33,27,7,34,40,21,28,41,14,35,48,42,29,36,49,22,43,15,56,37,50,44,30,57,23,51,58,45,38,52,31,59,53,46,60,39,61,47,54,55,62,63};

static const int8_t cats_vp9d_rows_partition_tree[2] = {-CV9_PARTITION_VERT,-CV9_PARTITION_SPLIT};

static const int8_t cats_vp9d_segment_tree[14] = {2,4,6,8,10,12,0,-1,-2,-3,-4,-5,-6,-7};

static const uint8_t cats_vp9d_segmentation_feature_bits[4] = {8,6,2,0};

static const uint8_t cats_vp9d_segmentation_feature_signed[4] = {1,1,0,0};

static const uint8_t cats_vp9d_size_group_lookup[13] = {0,0,0,1,1,1,2,2,2,3,3,3,3};

static const int8_t cats_vp9d_small_token_tree[6] = {0,0,-CV9_ZERO_TOKEN,4,-CV9_ONE_TOKEN,-CV9_TWO_TOKEN};

static const uint8_t cats_vp9d_ss_size_lookup[13][2][2] = {
 {
  {CV9_BLOCK_4X4,CV9_BLOCK_INVALID},
  {CV9_BLOCK_INVALID,CV9_BLOCK_INVALID}
 },
 {
  {CV9_BLOCK_4X8,CV9_BLOCK_4X4},
  {CV9_BLOCK_INVALID,CV9_BLOCK_INVALID}
 },
 {
  {CV9_BLOCK_8X4,CV9_BLOCK_INVALID},
  {CV9_BLOCK_4X4,CV9_BLOCK_INVALID}
 },
 {
  {CV9_BLOCK_8X8,CV9_BLOCK_8X4},
  {CV9_BLOCK_4X8,CV9_BLOCK_4X4}
 },
 {
  {CV9_BLOCK_8X16,CV9_BLOCK_8X8},
  {CV9_BLOCK_INVALID,CV9_BLOCK_4X8}
 },
 {
  {CV9_BLOCK_16X8,CV9_BLOCK_INVALID},
  {CV9_BLOCK_8X8,CV9_BLOCK_8X4}
 },
 {
  {CV9_BLOCK_16X16,CV9_BLOCK_16X8},
  {CV9_BLOCK_8X16,CV9_BLOCK_8X8}
 },
 {
  {CV9_BLOCK_16X32,CV9_BLOCK_16X16},
  {CV9_BLOCK_INVALID,CV9_BLOCK_8X16}
 },
 {
  {CV9_BLOCK_32X16,CV9_BLOCK_INVALID},
  {CV9_BLOCK_16X16,CV9_BLOCK_16X8}
 },
 {
  {CV9_BLOCK_32X32,CV9_BLOCK_32X16},
  {CV9_BLOCK_16X32,CV9_BLOCK_16X16}
 },
 {
  {CV9_BLOCK_32X64,CV9_BLOCK_32X32},
  {CV9_BLOCK_INVALID,CV9_BLOCK_16X32}
 },
 {
  {CV9_BLOCK_64X32,CV9_BLOCK_INVALID},
  {CV9_BLOCK_32X32,CV9_BLOCK_32X16}
 },
 {
  {CV9_BLOCK_64X64,CV9_BLOCK_64X32},
  {CV9_BLOCK_32X64,CV9_BLOCK_32X32}
 }
};

static const int16_t cats_vp9d_subpel_filters[4][16][8] = {
 {
  {0,0,0,128,0,0,0,0},
  {0,1,-5,126,8,-3,1,0},
  {-1,3,-10,122,18,-6,2,0},
  {-1,4,-13,118,27,-9,3,-1},
  {-1,4,-16,112,37,-11,4,-1},
  {-1,5,-18,105,48,-14,4,-1},
  {-1,5,-19,97,58,-16,5,-1},
  {-1,6,-19,88,68,-18,5,-1},
  {-1,6,-19,78,78,-19,6,-1},
  {-1,5,-18,68,88,-19,6,-1},
  {-1,5,-16,58,97,-19,5,-1},
  {-1,4,-14,48,105,-18,5,-1},
  {-1,4,-11,37,112,-16,4,-1},
  {-1,3,-9,27,118,-13,4,-1},
  {0,2,-6,18,122,-10,3,-1},
  {0,1,-3,8,126,-5,1,0}
 },
 {
  {0,0,0,128,0,0,0,0},
  {-3,-1,32,64,38,1,-3,0},
  {-2,-2,29,63,41,2,-3,0},
  {-2,-2,26,63,43,4,-4,0},
  {-2,-3,24,62,46,5,-4,0},
  {-2,-3,21,60,49,7,-4,0},
  {-1,-4,18,59,51,9,-4,0},
  {-1,-4,16,57,53,12,-4,-1},
  {-1,-4,14,55,55,14,-4,-1},
  {-1,-4,12,53,57,16,-4,-1},
  {0,-4,9,51,59,18,-4,-1},
  {0,-4,7,49,60,21,-3,-2},
  {0,-4,5,46,62,24,-3,-2},
  {0,-4,4,43,63,26,-2,-2},
  {0,-3,2,41,63,29,-2,-2},
  {0,-3,1,38,64,32,-1,-3}
 },
 {
  {0,0,0,128,0,0,0,0},
  {-1,3,-7,127,8,-3,1,0},
  {-2,5,-13,125,17,-6,3,-1},
  {-3,7,-17,121,27,-10,5,-2},
  {-4,9,-20,115,37,-13,6,-2},
  {-4,10,-23,108,48,-16,8,-3},
  {-4,10,-24,100,59,-19,9,-3},
  {-4,11,-24,90,70,-21,10,-4},
  {-4,11,-23,80,80,-23,11,-4},
  {-4,10,-21,70,90,-24,11,-4},
  {-3,9,-19,59,100,-24,10,-4},
  {-3,8,-16,48,108,-23,10,-4},
  {-2,6,-13,37,115,-20,9,-4},
  {-2,5,-10,27,121,-17,7,-3},
  {-1,3,-6,17,125,-13,5,-2},
  {0,1,-3,8,127,-7,3,-1}
 },
 {
  {0,0,0,128,0,0,0,0},
  {0,0,0,120,8,0,0,0},
  {0,0,0,112,16,0,0,0},
  {0,0,0,104,24,0,0,0},
  {0,0,0,96,32,0,0,0},
  {0,0,0,88,40,0,0,0},
  {0,0,0,80,48,0,0,0},
  {0,0,0,72,56,0,0,0},
  {0,0,0,64,64,0,0,0},
  {0,0,0,56,72,0,0,0},
  {0,0,0,48,80,0,0,0},
  {0,0,0,40,88,0,0,0},
  {0,0,0,32,96,0,0,0},
  {0,0,0,24,104,0,0,0},
  {0,0,0,16,112,0,0,0},
  {0,0,0,8,120,0,0,0}
 }
};

static const uint8_t cats_vp9d_subsize_lookup[4][13] = {
 {CV9_BLOCK_4X4,CV9_BLOCK_4X8,CV9_BLOCK_8X4,CV9_BLOCK_8X8,CV9_BLOCK_8X16,CV9_BLOCK_16X8,CV9_BLOCK_16X16,CV9_BLOCK_16X32,CV9_BLOCK_32X16,CV9_BLOCK_32X32,CV9_BLOCK_32X64,CV9_BLOCK_64X32,CV9_BLOCK_64X64},
 {CV9_BLOCK_INVALID,CV9_BLOCK_INVALID,CV9_BLOCK_INVALID,CV9_BLOCK_8X4,CV9_BLOCK_INVALID,CV9_BLOCK_INVALID,CV9_BLOCK_16X8,CV9_BLOCK_INVALID,CV9_BLOCK_INVALID,CV9_BLOCK_32X16,CV9_BLOCK_INVALID,CV9_BLOCK_INVALID,CV9_BLOCK_64X32},
 {CV9_BLOCK_INVALID,CV9_BLOCK_INVALID,CV9_BLOCK_INVALID,CV9_BLOCK_4X8,CV9_BLOCK_INVALID,CV9_BLOCK_INVALID,CV9_BLOCK_8X16,CV9_BLOCK_INVALID,CV9_BLOCK_INVALID,CV9_BLOCK_16X32,CV9_BLOCK_INVALID,CV9_BLOCK_INVALID,CV9_BLOCK_32X64},
 {CV9_BLOCK_INVALID,CV9_BLOCK_INVALID,CV9_BLOCK_INVALID,CV9_BLOCK_4X4,CV9_BLOCK_INVALID,CV9_BLOCK_INVALID,CV9_BLOCK_8X8,CV9_BLOCK_INVALID,CV9_BLOCK_INVALID,CV9_BLOCK_16X16,CV9_BLOCK_INVALID,CV9_BLOCK_INVALID,CV9_BLOCK_32X32}
};

static const int8_t cats_vp9d_token_tree[20] = {-CV9_ZERO_TOKEN,2,-CV9_ONE_TOKEN,4,6,10,-CV9_TWO_TOKEN,8,-CV9_THREE_TOKEN,-CV9_FOUR_TOKEN,12,14,-CV9_DCT_VAL_CATEGORY1,-CV9_DCT_VAL_CATEGORY2,16,18,-CV9_DCT_VAL_CATEGORY3,-CV9_DCT_VAL_CATEGORY4,-CV9_DCT_VAL_CATEGORY5,-CV9_DCT_VAL_CATEGORY6};

static const uint8_t cats_vp9d_tx_mode_to_biggest_tx_size[5] = {CV9_TX_4X4,CV9_TX_8X8,CV9_TX_16X16,CV9_TX_32X32,CV9_TX_32X32};

static const int8_t cats_vp9d_tx_size_16_tree[4] = {-CV9_TX_4X4,2,-CV9_TX_8X8,-CV9_TX_16X16};

static const int8_t cats_vp9d_tx_size_32_tree[6] = {-CV9_TX_4X4,2,-CV9_TX_8X8,4,-CV9_TX_16X16,-CV9_TX_32X32};

static const int8_t cats_vp9d_tx_size_8_tree[2] = {-CV9_TX_4X4,-CV9_TX_8X8};


#define CV9_INTRA_FRAME 0
#define CV9_LAST_FRAME 1
#define CV9_GOLDEN_FRAME 2
#define CV9_ALTREF_FRAME 3
#define CV9_NONE (-1)

typedef struct { int16_t r, c; } cats_vp9d_mv;

typedef struct {
  uint8_t size, skip, tx, ymode, seg, interp, is_inter;
  int8_t ref[2];
  uint8_t sub[4];
  cats_vp9d_mv mv[2][4];
} cats_vp9d_mi;

typedef struct {
  uint8_t tx[4][2][3];
  uint8_t coef[4][2][2][6][6][3];
  uint8_t skip[3];
  uint8_t inter_mode[7][3];
  uint8_t interp[4][2];
  uint8_t is_inter[4];
  uint8_t comp_mode[5];
  uint8_t single_ref[5][2];
  uint8_t comp_ref[5];
  uint8_t y_mode[4][9];
  uint8_t uv_mode[10][9];
  uint8_t partition[16][3];
  uint8_t mv_joint[3];
  uint8_t mv_sign[2];
  uint8_t mv_class[2][10];
  uint8_t mv_class0_bit[2];
  uint8_t mv_bits[2][10];
  uint8_t mv_class0_fr[2][2][3];
  uint8_t mv_fr[2][3];
  uint8_t mv_class0_hp[2];
  uint8_t mv_hp[2];
} cats_vp9d_probs;

typedef struct {
  uint32_t intra_mode[4][10], uv_mode[10][10], partition[16][4], interp[4][3], inter_mode[7][4];
  uint32_t tx[4][2][4], is_inter[4][2], comp_mode[5][2], single_ref[5][2][2], comp_ref[5][2], skip[3][2];
  uint32_t mv_joint[4], mv_sign[2][2], mv_class[2][11], mv_class0_bit[2][2], mv_class0_fr[2][2][4];
  uint32_t mv_class0_hp[2][2], mv_bits[2][10][2], mv_fr[2][4], mv_hp[2][2];
  uint32_t token[4][2][2][6][6][3], more_coefs[4][2][2][6][6][2];
} cats_vp9d_counts;

typedef struct {
  uint16_t *p[3];
  int stride[3], w, h, ssx, ssy, bd, refs;
  size_t alloc[3];
} cats_vp9d_frame;

typedef struct {
  const uint8_t *buf, *end;
  uint64_t value;
  int count;
  uint32_t range;
} cats_vp9d_bool;

typedef struct cats_vp9d {
  /* persistent state */
  cats_vp9d_frame *ref[8];
  cats_vp9d_frame *cur;
  cats_vp9d_probs fc, saved[4];
  cats_vp9d_counts cnt;
  int have_saved;
  /* uncompressed header */
  int profile, show_existing, show_frame, last_show_frame, frame_type, last_frame_type, err_res, intra_only, reset_ctx;
  int refresh_flags, ref_idx[3], sign_bias[4], allow_hp, interp_filter, refresh_ctx, parallel, ctx_idx;
  int frame_is_intra, bd, ssx, ssy, color_space, color_range;
  int width, height, last_width, last_height, mi_cols, mi_rows, sb_cols, sb_rows, have_size;
  int lf_level, lf_sharp, lf_delta_enabled, lf_delta_update, lf_ref_deltas[4], lf_mode_deltas[2];
  int base_q, dq_ydc, dq_uvdc, dq_uvac, lossless;
  int seg_enabled, seg_update_map, seg_temporal, seg_update_data, seg_abs;
  uint8_t seg_tree_probs[7], seg_pred_probs[3];
  uint8_t feat_en[8][4];
  int16_t feat_data[8][4];
  int tile_cols_log2, tile_rows_log2, header_size;
  int tx_mode, reference_mode, comp_fixed_ref, comp_var_ref[2];
  int use_prev_mvs;
  /* per frame arrays */
  cats_vp9d_mi *mi;
  cats_vp9d_mv *prev_mv; /* [mi][2] */
  int8_t *prev_ref;      /* [mi][2] */
  uint8_t *seg_ids, *prev_seg_ids;
  uint8_t *above_nz[3], *left_nz[3], *above_part, *left_part, *above_segpred, *left_segpred;
  int mi_alloc, ctx_cols_alloc, ctx_rows_alloc;
  /* block state */
  cats_vp9d_bool bd_;
  int mi_row_start, mi_row_end, mi_col_start, mi_col_end;
  int mi_row, mi_col, mi_size, avail_u, avail_l;
  int seg_id, skip, tx_size, is_inter, ymode, uvmode, interp, eob_total;
  int8_t ref_frame[2];
  uint8_t sub_modes[4];
  cats_vp9d_mv block_mvs[2][4];
  cats_vp9d_mv nearest[2], near_[2], best[2];
  cats_vp9d_mv ref_list[2];
  int ref_mv_count, mode_ctx[4];
  int left_ref[2], above_ref[2], left_intra, above_intra, left_single, above_single;
  int tx_type, cur_interp, dq_cur[2];
  int32_t inter_buf[160 * 64];
  uint8_t lf_limit[64], lf_blimit[64], lf_thresh[64];
  uint8_t pareto[256][8];
  int dq[8][2][2];
  uint8_t lvl_lookup[8][4][2];
  int32_t coefs[1024];
  uint8_t token_cache[1024];
  uint16_t pred_tmp[2][64 * 64];
  int err;
  int out_valid;
  cats_vp9d_frame *out;
} cats_vp9d;

/* ---------------- bool decoder ---------------- */
static inline void cats_vp9d_bd_fill(cats_vp9d_bool *b)
{
  int shift = 64 - 8 - (b->count + 8);
  while (shift >= 0) {
    if (b->buf >= b->end) {
      b->count += 0x40000000;
      break;
    }
    b->count += 8;
    b->value |= (uint64_t)*b->buf++ << shift;
    shift -= 8;
  }
}

static inline int cats_vp9d_bd_read(cats_vp9d_bool *b, int prob)
{
  uint32_t split = (b->range * (uint32_t)prob + (256 - (uint32_t)prob)) >> 8;
  uint64_t big;
  int bit, shift;
  if (b->count < 0) cats_vp9d_bd_fill(b);
  big = (uint64_t)split << 56;
  if (b->value >= big) {
    b->range -= split;
    b->value -= big;
    bit = 1;
  } else {
    b->range = split;
    bit = 0;
  }
  shift = 0;
  while ((b->range << shift) < 128) shift++;
  b->range <<= shift;
  b->value <<= shift;
  b->count -= shift;
  return bit;
}

static inline int cats_vp9d_bd_init(cats_vp9d_bool *b, const uint8_t *buf, size_t n)
{
  if (n < 1) return -1;
  b->buf = buf;
  b->end = buf + n;
  b->value = 0;
  b->count = -8;
  b->range = 255;
  cats_vp9d_bd_fill(b);
  return cats_vp9d_bd_read(b, 128) ? -1 : 0;
}

static inline int cats_vp9d_bd_lit(cats_vp9d_bool *b, int n)
{
  int x = 0;
  while (n-- > 0) x = (x << 1) | cats_vp9d_bd_read(b, 128);
  return x;
}

static inline int cats_vp9d_bd_tree(cats_vp9d_bool *b, const int8_t *tree, const uint8_t *probs)
{
  int n = 0;
  do n = tree[n + cats_vp9d_bd_read(b, probs[n >> 1])];
  while (n > 0);
  return -n;
}

/* ---------------- frame buffers ---------------- */
static inline void cats_vp9d_frame_unref(cats_vp9d_frame **pf)
{
  cats_vp9d_frame *f = *pf;
  *pf = NULL;
  if (f && --f->refs <= 0) {
    for (int i = 0; i < 3; i++) free(f->p[i]);
    free(f);
  }
}

static inline cats_vp9d_frame *cats_vp9d_frame_new(int w, int h, int ssx, int ssy, int bd)
{
  cats_vp9d_frame *f = (cats_vp9d_frame *)calloc(1, sizeof *f);
  int aw = (w + 63) & ~63, ah = (h + 63) & ~63;
  if (!f) return NULL;
  f->w = w;
  f->h = h;
  f->ssx = ssx;
  f->ssy = ssy;
  f->bd = bd;
  f->refs = 1;
  for (int i = 0; i < 3; i++) {
    int pw = i ? aw >> ssx : aw, ph = i ? ah >> ssy : ah;
    f->stride[i] = pw;
    f->alloc[i] = (size_t)pw * ph;
    f->p[i] = (uint16_t *)calloc((size_t)pw * ph + 16, sizeof(uint16_t));
    if (!f->p[i]) {
      cats_vp9d_frame_unref(&f);
      return NULL;
    }
  }
  return f;
}

/* ---------------- probabilities ---------------- */
static inline void cats_vp9d_default_probs(cats_vp9d_probs *p)
{
  memcpy(p->tx, cats_vp9d_default_tx_probs, sizeof p->tx);
  memcpy(p->coef, cats_vp9d_default_coef_probs, sizeof p->coef);
  memcpy(p->skip, cats_vp9d_default_skip_prob, sizeof p->skip);
  memcpy(p->inter_mode, cats_vp9d_default_inter_mode_probs, sizeof p->inter_mode);
  memcpy(p->interp, cats_vp9d_default_interp_filter_probs, sizeof p->interp);
  memcpy(p->is_inter, cats_vp9d_default_is_inter_prob, sizeof p->is_inter);
  memcpy(p->comp_mode, cats_vp9d_default_comp_mode_prob, sizeof p->comp_mode);
  memcpy(p->single_ref, cats_vp9d_default_single_ref_prob, sizeof p->single_ref);
  memcpy(p->comp_ref, cats_vp9d_default_comp_ref_prob, sizeof p->comp_ref);
  memcpy(p->y_mode, cats_vp9d_default_y_mode_probs, sizeof p->y_mode);
  memcpy(p->uv_mode, cats_vp9d_default_uv_mode_probs, sizeof p->uv_mode);
  memcpy(p->partition, cats_vp9d_default_partition_probs, sizeof p->partition);
  memcpy(p->mv_joint, cats_vp9d_default_mv_joint_probs, sizeof p->mv_joint);
  memcpy(p->mv_sign, cats_vp9d_default_mv_sign_prob, sizeof p->mv_sign);
  memcpy(p->mv_class, cats_vp9d_default_mv_class_probs, sizeof p->mv_class);
  memcpy(p->mv_class0_bit, cats_vp9d_default_mv_class0_bit_prob, sizeof p->mv_class0_bit);
  memcpy(p->mv_bits, cats_vp9d_default_mv_bits_prob, sizeof p->mv_bits);
  memcpy(p->mv_class0_fr, cats_vp9d_default_mv_class0_fr_probs, sizeof p->mv_class0_fr);
  memcpy(p->mv_fr, cats_vp9d_default_mv_fr_probs, sizeof p->mv_fr);
  memcpy(p->mv_class0_hp, cats_vp9d_default_mv_class0_hp_prob, sizeof p->mv_class0_hp);
  memcpy(p->mv_hp, cats_vp9d_default_mv_hp_prob, sizeof p->mv_hp);
}

static inline int cats_vp9d_merge_prob(int pre, unsigned ct0, unsigned ct1, unsigned sat, unsigned maxf)
{
  unsigned den = ct0 + ct1, count, factor;
  int prob;
  if (den == 0) prob = 128;
  else {
    unsigned v = (unsigned)(((uint64_t)ct0 * 256 + (den >> 1)) / den);
    prob = v < 1 ? 1 : v > 255 ? 255 : (int)v;
  }
  count = den < sat ? den : sat;
  factor = maxf * count / sat;
  return (int)((pre * (256 - factor) + prob * factor + 128) >> 8);
}

static inline unsigned cats_vp9d_merge_probs(const int8_t *tree, int i, uint8_t *probs, const uint32_t *counts,
                                             unsigned sat, unsigned maxf)
{
  int s = tree[i], r = tree[i + 1];
  unsigned l = s <= 0 ? counts[-s] : cats_vp9d_merge_probs(tree, s, probs, counts, sat, maxf);
  unsigned rr = r <= 0 ? counts[-r] : cats_vp9d_merge_probs(tree, r, probs, counts, sat, maxf);
  probs[i >> 1] = (uint8_t)cats_vp9d_merge_prob(probs[i >> 1], l, rr, sat, maxf);
  return l + rr;
}

static inline int cats_vp9d_adapt_prob(int pre, const uint32_t *c)
{
  return cats_vp9d_merge_prob(pre, c[0], c[1], 20, 128);
}

static inline void cats_vp9d_adapt_probs(const int8_t *tree, uint8_t *probs, const uint32_t *counts)
{
  cats_vp9d_merge_probs(tree, 0, probs, counts, 20, 128);
}

static const int8_t cats_vp9d_t_inter_mode[6] = {-2, 2, 0, 4, -1, -3};
static const int8_t cats_vp9d_t_tx8[2] = {0, -1};
static const int8_t cats_vp9d_t_tx16[4] = {0, 2, -1, -2};
static const int8_t cats_vp9d_t_tx32[6] = {0, 2, -1, 4, -2, -3};
static const int8_t cats_vp9d_t_small_token[6] = {0, 0, 0, 4, -1, -2};
static const int8_t cats_vp9d_t_binary[2] = {0, -1};
static const int8_t cats_vp9d_t_interp[4] = {0, 2, -1, -2};
static const int8_t cats_vp9d_t_partition[6] = {0, 2, -1, 4, -2, -3};
static const int8_t cats_vp9d_t_mv_joint[6] = {0, 2, -1, 4, -2, -3};
static const int8_t cats_vp9d_t_mv_class[20] = {0, 2, -1, 4, 6, 8, -2, -3, 10, 12, -4, -5, -6, 14, 16, 18, -7, -8, -9, -10};
static const int8_t cats_vp9d_t_mv_fr[6] = {0, 2, -1, 4, -2, -3};
static const int8_t cats_vp9d_t_intra[18] = {0, 2, -9, 4, -1, 6, 8, 12, -2, 10, -4, -5, -3, 14, -8, 16, -6, -7};
static const int8_t cats_vp9d_t_segment[14] = {2, 4, 6, 8, 10, 12, 0, -1, -2, -3, -4, -5, -6, -7};
static const int8_t cats_vp9d_t_token[20] = {0, 2, -1, 4, 6, 10, -2, 8, -3, -4, 12, 14, -5, -6, 16, 18, -7, -8, -9, -10};

static inline void cats_vp9d_adapt_coef(cats_vp9d *d)
{
  unsigned uf = d->frame_is_intra ? 112 : d->last_frame_type == 0 ? 128 : 112;
  for (int t = 0; t < 4; t++)
    for (int i = 0; i < 2; i++)
      for (int j = 0; j < 2; j++)
        for (int k = 0; k < 6; k++)
          for (int l = 0; l < (k == 0 ? 3 : 6); l++) {
            uint8_t *pr = d->fc.coef[t][i][j][k][l];
            cats_vp9d_merge_probs(cats_vp9d_t_small_token, 2, pr, d->cnt.token[t][i][j][k][l], 24, uf);
            cats_vp9d_merge_probs(cats_vp9d_t_binary, 0, pr, d->cnt.more_coefs[t][i][j][k][l], 24, uf);
          }
}

static inline void cats_vp9d_adapt_noncoef(cats_vp9d *d)
{
  cats_vp9d_probs *f = &d->fc;
  cats_vp9d_counts *c = &d->cnt;
  for (int i = 0; i < 4; i++) f->is_inter[i] = (uint8_t)cats_vp9d_adapt_prob(f->is_inter[i], c->is_inter[i]);
  for (int i = 0; i < 5; i++) f->comp_mode[i] = (uint8_t)cats_vp9d_adapt_prob(f->comp_mode[i], c->comp_mode[i]);
  for (int i = 0; i < 5; i++) f->comp_ref[i] = (uint8_t)cats_vp9d_adapt_prob(f->comp_ref[i], c->comp_ref[i]);
  for (int i = 0; i < 5; i++)
    for (int j = 0; j < 2; j++) f->single_ref[i][j] = (uint8_t)cats_vp9d_adapt_prob(f->single_ref[i][j], c->single_ref[i][j]);
  for (int i = 0; i < 7; i++) cats_vp9d_adapt_probs(cats_vp9d_t_inter_mode, f->inter_mode[i], c->inter_mode[i]);
  for (int i = 0; i < 4; i++) cats_vp9d_adapt_probs(cats_vp9d_t_intra, f->y_mode[i], c->intra_mode[i]);
  for (int i = 0; i < 10; i++) cats_vp9d_adapt_probs(cats_vp9d_t_intra, f->uv_mode[i], c->uv_mode[i]);
  for (int i = 0; i < 16; i++) cats_vp9d_adapt_probs(cats_vp9d_t_partition, f->partition[i], c->partition[i]);
  for (int i = 0; i < 3; i++) f->skip[i] = (uint8_t)cats_vp9d_adapt_prob(f->skip[i], c->skip[i]);
  if (d->interp_filter == CV9_SWITCHABLE)
    for (int i = 0; i < 4; i++) cats_vp9d_adapt_probs(cats_vp9d_t_interp, f->interp[i], c->interp[i]);
  if (d->tx_mode == 4)
    for (int i = 0; i < 2; i++) {
      cats_vp9d_adapt_probs(cats_vp9d_t_tx8, f->tx[1][i], c->tx[1][i]);
      cats_vp9d_adapt_probs(cats_vp9d_t_tx16, f->tx[2][i], c->tx[2][i]);
      cats_vp9d_adapt_probs(cats_vp9d_t_tx32, f->tx[3][i], c->tx[3][i]);
    }
  cats_vp9d_adapt_probs(cats_vp9d_t_mv_joint, f->mv_joint, c->mv_joint);
  for (int i = 0; i < 2; i++) {
    f->mv_sign[i] = (uint8_t)cats_vp9d_adapt_prob(f->mv_sign[i], c->mv_sign[i]);
    cats_vp9d_adapt_probs(cats_vp9d_t_mv_class, f->mv_class[i], c->mv_class[i]);
    f->mv_class0_bit[i] = (uint8_t)cats_vp9d_adapt_prob(f->mv_class0_bit[i], c->mv_class0_bit[i]);
    for (int j = 0; j < 10; j++) f->mv_bits[i][j] = (uint8_t)cats_vp9d_adapt_prob(f->mv_bits[i][j], c->mv_bits[i][j]);
    for (int j = 0; j < 2; j++) cats_vp9d_adapt_probs(cats_vp9d_t_mv_fr, f->mv_class0_fr[i][j], c->mv_class0_fr[i][j]);
    cats_vp9d_adapt_probs(cats_vp9d_t_mv_fr, f->mv_fr[i], c->mv_fr[i]);
    if (d->allow_hp) {
      f->mv_class0_hp[i] = (uint8_t)cats_vp9d_adapt_prob(f->mv_class0_hp[i], c->mv_class0_hp[i]);
      f->mv_hp[i] = (uint8_t)cats_vp9d_adapt_prob(f->mv_hp[i], c->mv_hp[i]);
    }
  }
}

/* ---------------- uncompressed header ---------------- */
typedef struct {
  const uint8_t *p;
  size_t n, pos; /* bit position */
  int err;
} cats_vp9d_br;

static inline int cats_vp9d_br_f(cats_vp9d_br *b, int n)
{
  int x = 0;
  while (n-- > 0) {
    int bit = 0;
    if ((b->pos >> 3) >= b->n) b->err = 1;
    else bit = (b->p[b->pos >> 3] >> (7 - (b->pos & 7))) & 1;
    b->pos++;
    x = (x << 1) | bit;
  }
  return x;
}

static inline int cats_vp9d_br_s(cats_vp9d_br *b, int n)
{
  int v = cats_vp9d_br_f(b, n);
  return cats_vp9d_br_f(b, 1) ? -v : v;
}

static inline void cats_vp9d_free_arrays(cats_vp9d *d)
{
  free(d->mi);
  free(d->prev_mv);
  free(d->prev_ref);
  free(d->seg_ids);
  free(d->prev_seg_ids);
  for (int i = 0; i < 3; i++) {
    free(d->above_nz[i]);
    free(d->left_nz[i]);
    d->above_nz[i] = d->left_nz[i] = NULL;
  }
  free(d->above_part);
  free(d->left_part);
  free(d->above_segpred);
  free(d->left_segpred);
  d->mi = NULL;
  d->prev_mv = NULL;
  d->prev_ref = NULL;
  d->seg_ids = d->prev_seg_ids = NULL;
  d->above_part = d->left_part = d->above_segpred = d->left_segpred = NULL;
}

static inline int cats_vp9d_alloc_arrays(cats_vp9d *d)
{
  size_t n = (size_t)d->mi_cols * d->mi_rows;
  int cols = d->sb_cols * 16 + 32, rows = d->sb_rows * 16 + 32;
  cats_vp9d_free_arrays(d);
  d->mi = (cats_vp9d_mi *)calloc(n + 1, sizeof(cats_vp9d_mi));
  d->prev_mv = (cats_vp9d_mv *)calloc((n + 1) * 2, sizeof(cats_vp9d_mv));
  d->prev_ref = (int8_t *)calloc((n + 1) * 2, 1);
  d->seg_ids = (uint8_t *)calloc(n + 1, 1);
  d->prev_seg_ids = (uint8_t *)calloc(n + 1, 1);
  for (int i = 0; i < 3; i++) {
    d->above_nz[i] = (uint8_t *)calloc((size_t)cols, 1);
    d->left_nz[i] = (uint8_t *)calloc((size_t)rows, 1);
  }
  d->above_part = (uint8_t *)calloc((size_t)cols, 1);
  d->left_part = (uint8_t *)calloc((size_t)rows, 1);
  d->above_segpred = (uint8_t *)calloc((size_t)cols, 1);
  d->left_segpred = (uint8_t *)calloc((size_t)rows, 1);
  d->ctx_cols_alloc = cols;
  d->ctx_rows_alloc = rows;
  if (!d->mi || !d->prev_mv || !d->prev_ref || !d->seg_ids || !d->prev_seg_ids || !d->above_nz[2] || !d->left_nz[2] ||
      !d->above_part || !d->left_part || !d->above_segpred || !d->left_segpred)
    return -1;
  return 0;
}

static inline int cats_vp9d_compute_size(cats_vp9d *d)
{
  int changed = !d->have_size || d->width != d->last_width || d->height != d->last_height;
  d->mi_cols = (d->width + 7) >> 3;
  d->mi_rows = (d->height + 7) >> 3;
  d->sb_cols = (d->mi_cols + 7) >> 3;
  d->sb_rows = (d->mi_rows + 7) >> 3;
  if (changed) {
    if (cats_vp9d_alloc_arrays(d)) return -1;
  }
  d->use_prev_mvs = d->have_size && !changed && d->last_show_frame && !d->err_res && !d->frame_is_intra;
  d->have_size = 1;
  return 0;
}

static inline void cats_vp9d_setup_past_independence(cats_vp9d *d)
{
  memset(d->feat_en, 0, sizeof d->feat_en);
  memset(d->feat_data, 0, sizeof d->feat_data);
  d->seg_abs = 0;
  if (d->prev_seg_ids) memset(d->prev_seg_ids, 0, (size_t)d->mi_cols * d->mi_rows);
  d->lf_delta_enabled = 1;
  d->lf_ref_deltas[0] = 1;
  d->lf_ref_deltas[1] = 0;
  d->lf_ref_deltas[2] = -1;
  d->lf_ref_deltas[3] = -1;
  d->lf_mode_deltas[0] = d->lf_mode_deltas[1] = 0;
  memset(d->sign_bias, 0, sizeof d->sign_bias);
  cats_vp9d_default_probs(&d->fc);
}

static inline int cats_vp9d_color_config(cats_vp9d *d, cats_vp9d_br *b)
{
  if (d->profile >= 2) d->bd = cats_vp9d_br_f(b, 1) ? 12 : 10;
  else d->bd = 8;
  d->color_space = cats_vp9d_br_f(b, 3);
  if (d->color_space != 7) {
    d->color_range = cats_vp9d_br_f(b, 1);
    if (d->profile == 1 || d->profile == 3) {
      d->ssx = cats_vp9d_br_f(b, 1);
      d->ssy = cats_vp9d_br_f(b, 1);
      if (cats_vp9d_br_f(b, 1)) return -1;
    } else d->ssx = d->ssy = 1;
  } else {
    d->color_range = 1;
    if (d->profile == 1 || d->profile == 3) {
      d->ssx = d->ssy = 0;
      if (cats_vp9d_br_f(b, 1)) return -1;
    } else return -1;
  }
  return 0;
}

static inline int cats_vp9d_frame_size(cats_vp9d *d, cats_vp9d_br *b)
{
  d->width = cats_vp9d_br_f(b, 16) + 1;
  d->height = cats_vp9d_br_f(b, 16) + 1;
  return 0;
}

static inline void cats_vp9d_render_size(cats_vp9d *d, cats_vp9d_br *b)
{
  if (cats_vp9d_br_f(b, 1)) {
    cats_vp9d_br_f(b, 16);
    cats_vp9d_br_f(b, 16);
  }
  (void)d;
}

/* parses the uncompressed header; returns 0 ok, 1 = show_existing handled (no more work), <0 error */
static inline int cats_vp9d_parse_uncompressed(cats_vp9d *d, const uint8_t *data, size_t n, size_t *hdr_bytes)
{
  cats_vp9d_br b = {data, n, 0, 0};
  int prev_w, prev_h;
  if (cats_vp9d_br_f(&b, 2) != 2) return -1;
  d->profile = cats_vp9d_br_f(&b, 1);
  d->profile |= cats_vp9d_br_f(&b, 1) << 1;
  if (d->profile == 3 && cats_vp9d_br_f(&b, 1)) return -1;
  d->show_existing = cats_vp9d_br_f(&b, 1);
  if (d->show_existing) {
    int idx = cats_vp9d_br_f(&b, 3);
    if (b.err || !d->ref[idx]) return -1;
    d->refresh_flags = 0;
    d->header_size = 0;
    d->out = d->ref[idx];
    d->show_frame = 1;
    *hdr_bytes = (b.pos + 7) >> 3;
    return 1;
  }
  d->last_frame_type = d->frame_type;
  d->frame_type = cats_vp9d_br_f(&b, 1);
  d->show_frame = cats_vp9d_br_f(&b, 1);
  d->err_res = cats_vp9d_br_f(&b, 1);
  prev_w = d->width;
  prev_h = d->height;
  d->last_width = prev_w;
  d->last_height = prev_h;
  if (d->frame_type == 0) {
    if (cats_vp9d_br_f(&b, 8) != 0x49 || cats_vp9d_br_f(&b, 8) != 0x83 || cats_vp9d_br_f(&b, 8) != 0x42) return -1;
    if (cats_vp9d_color_config(d, &b)) return -1;
    cats_vp9d_frame_size(d, &b);
    cats_vp9d_render_size(d, &b);
    d->refresh_flags = 0xff;
    d->frame_is_intra = 1;
    d->intra_only = 0;
    d->reset_ctx = 0;
    if (cats_vp9d_compute_size(d)) return -1;
  } else {
    d->intra_only = d->show_frame ? 0 : cats_vp9d_br_f(&b, 1);
    d->frame_is_intra = d->intra_only;
    d->reset_ctx = d->err_res ? 0 : cats_vp9d_br_f(&b, 2);
    if (d->intra_only) {
      if (cats_vp9d_br_f(&b, 8) != 0x49 || cats_vp9d_br_f(&b, 8) != 0x83 || cats_vp9d_br_f(&b, 8) != 0x42) return -1;
      if (d->profile > 0) {
        if (cats_vp9d_color_config(d, &b)) return -1;
      } else {
        d->color_space = 2;
        d->ssx = d->ssy = 1;
        d->bd = 8;
      }
      d->refresh_flags = cats_vp9d_br_f(&b, 8);
      cats_vp9d_frame_size(d, &b);
      cats_vp9d_render_size(d, &b);
      if (cats_vp9d_compute_size(d)) return -1;
    } else {
      int found = 0;
      d->refresh_flags = cats_vp9d_br_f(&b, 8);
      for (int i = 0; i < 3; i++) {
        d->ref_idx[i] = cats_vp9d_br_f(&b, 3);
        d->sign_bias[1 + i] = cats_vp9d_br_f(&b, 1);
        if (!d->ref[d->ref_idx[i]]) return -1;
      }
      for (int i = 0; i < 3; i++) {
        found = cats_vp9d_br_f(&b, 1);
        if (found) {
          d->width = d->ref[d->ref_idx[i]]->w;
          d->height = d->ref[d->ref_idx[i]]->h;
          break;
        }
      }
      if (!found) cats_vp9d_frame_size(d, &b);
      /* bit depth / subsampling are inherited from the references */
      d->bd = d->ref[d->ref_idx[0]]->bd;
      d->ssx = d->ref[d->ref_idx[0]]->ssx;
      d->ssy = d->ref[d->ref_idx[0]]->ssy;
      if (cats_vp9d_compute_size(d)) return -1;
      cats_vp9d_render_size(d, &b);
      d->allow_hp = cats_vp9d_br_f(&b, 1);
      if (cats_vp9d_br_f(&b, 1)) d->interp_filter = CV9_SWITCHABLE;
      else d->interp_filter = cats_vp9d_literal_to_type[cats_vp9d_br_f(&b, 2)];
    }
  }
  if (!d->err_res) {
    d->refresh_ctx = cats_vp9d_br_f(&b, 1);
    d->parallel = cats_vp9d_br_f(&b, 1);
  } else {
    d->refresh_ctx = 0;
    d->parallel = 1;
  }
  d->ctx_idx = cats_vp9d_br_f(&b, 2);
  if (d->frame_is_intra || d->err_res) {
    cats_vp9d_setup_past_independence(d);
    if (d->frame_type == 0 || d->err_res || d->reset_ctx == 3) {
      for (int i = 0; i < 4; i++) d->saved[i] = d->fc;
      d->have_saved = 1;
    } else if (d->reset_ctx == 2) d->saved[d->ctx_idx] = d->fc;
    d->ctx_idx = 0;
  }
  /* loop filter */
  d->lf_level = cats_vp9d_br_f(&b, 6);
  d->lf_sharp = cats_vp9d_br_f(&b, 3);
  d->lf_delta_enabled = cats_vp9d_br_f(&b, 1);
  d->lf_delta_update = 0;
  if (d->lf_delta_enabled) {
    d->lf_delta_update = cats_vp9d_br_f(&b, 1);
    if (d->lf_delta_update) {
      for (int i = 0; i < 4; i++)
        if (cats_vp9d_br_f(&b, 1)) d->lf_ref_deltas[i] = cats_vp9d_br_s(&b, 6);
      for (int i = 0; i < 2; i++)
        if (cats_vp9d_br_f(&b, 1)) d->lf_mode_deltas[i] = cats_vp9d_br_s(&b, 6);
    }
  }
  /* quantization */
  d->base_q = cats_vp9d_br_f(&b, 8);
  d->dq_ydc = cats_vp9d_br_f(&b, 1) ? cats_vp9d_br_s(&b, 4) : 0;
  d->dq_uvdc = cats_vp9d_br_f(&b, 1) ? cats_vp9d_br_s(&b, 4) : 0;
  d->dq_uvac = cats_vp9d_br_f(&b, 1) ? cats_vp9d_br_s(&b, 4) : 0;
  d->lossless = d->base_q == 0 && !d->dq_ydc && !d->dq_uvdc && !d->dq_uvac;
  /* segmentation */
  d->seg_enabled = cats_vp9d_br_f(&b, 1);
  d->seg_update_map = d->seg_temporal = d->seg_update_data = 0;
  if (d->seg_enabled) {
    d->seg_update_map = cats_vp9d_br_f(&b, 1);
    if (d->seg_update_map) {
      for (int i = 0; i < 7; i++) d->seg_tree_probs[i] = cats_vp9d_br_f(&b, 1) ? (uint8_t)cats_vp9d_br_f(&b, 8) : 255;
      d->seg_temporal = cats_vp9d_br_f(&b, 1);
      for (int i = 0; i < 3; i++)
        d->seg_pred_probs[i] = d->seg_temporal ? (cats_vp9d_br_f(&b, 1) ? (uint8_t)cats_vp9d_br_f(&b, 8) : 255) : 255;
    }
    d->seg_update_data = cats_vp9d_br_f(&b, 1);
    if (d->seg_update_data) {
      d->seg_abs = cats_vp9d_br_f(&b, 1);
      for (int i = 0; i < 8; i++)
        for (int j = 0; j < 4; j++) {
          int v = 0, en = cats_vp9d_br_f(&b, 1);
          d->feat_en[i][j] = (uint8_t)en;
          if (en) {
            v = cats_vp9d_br_f(&b, cats_vp9d_segmentation_feature_bits[j]);
            if (cats_vp9d_segmentation_feature_signed[j] && cats_vp9d_br_f(&b, 1)) v = -v;
          }
          d->feat_data[i][j] = (int16_t)v;
        }
    }
  }
  /* tile info */
  {
    int minl = 0, maxl = 1;
    while ((64 << minl) < d->sb_cols) minl++;
    while ((d->sb_cols >> maxl) >= 4) maxl++;
    maxl--;
    d->tile_cols_log2 = minl;
    while (d->tile_cols_log2 < maxl) {
      if (cats_vp9d_br_f(&b, 1)) d->tile_cols_log2++;
      else break;
    }
    d->tile_rows_log2 = cats_vp9d_br_f(&b, 1);
    if (d->tile_rows_log2) d->tile_rows_log2 += cats_vp9d_br_f(&b, 1);
  }
  d->header_size = cats_vp9d_br_f(&b, 16);
  if (b.err) return -1;
  *hdr_bytes = (b.pos + 7) >> 3;
  return 0;
}

/* ---------------- compressed header ---------------- */
static inline int cats_vp9d_inv_recenter(int v, int m)
{
  if (v > 2 * m) return v;
  if (v & 1) return m - ((v + 1) >> 1);
  return m + (v >> 1);
}

static inline int cats_vp9d_diff_update(cats_vp9d_bool *b, int prob)
{
  int delta, m, v;
  if (!cats_vp9d_bd_read(b, 252)) return prob;
  if (!cats_vp9d_bd_lit(b, 1)) delta = cats_vp9d_bd_lit(b, 4);
  else if (!cats_vp9d_bd_lit(b, 1)) delta = cats_vp9d_bd_lit(b, 4) + 16;
  else if (!cats_vp9d_bd_lit(b, 1)) delta = cats_vp9d_bd_lit(b, 5) + 32;
  else {
    v = cats_vp9d_bd_lit(b, 7);
    if (v < 65) delta = v + 64;
    else delta = (v << 1) - 1 + cats_vp9d_bd_lit(b, 1);
  }
  if (delta > 254) delta = 254;
  v = cats_vp9d_inv_map_table[delta];
  m = prob - 1;
  if ((m << 1) <= 255) m = 1 + cats_vp9d_inv_recenter(v, m);
  else m = 255 - cats_vp9d_inv_recenter(v, 255 - 1 - m);
  return m < 1 ? 1 : m > 255 ? 255 : m;
}

static inline int cats_vp9d_mv_update(cats_vp9d_bool *b, int prob)
{
  if (cats_vp9d_bd_read(b, 252)) return (cats_vp9d_bd_lit(b, 7) << 1) | 1;
  return prob;
}

static inline int cats_vp9d_parse_compressed(cats_vp9d *d, const uint8_t *data, size_t n)
{
  cats_vp9d_bool b;
  cats_vp9d_probs *f = &d->fc;
  if (cats_vp9d_bd_init(&b, data, n)) return -1;
  if (d->lossless) d->tx_mode = 0;
  else {
    d->tx_mode = cats_vp9d_bd_lit(&b, 2);
    if (d->tx_mode == 3) d->tx_mode += cats_vp9d_bd_lit(&b, 1);
  }
  if (d->tx_mode == 4) {
    for (int i = 0; i < 2; i++) f->tx[1][i][0] = (uint8_t)cats_vp9d_diff_update(&b, f->tx[1][i][0]);
    for (int i = 0; i < 2; i++)
      for (int j = 0; j < 2; j++) f->tx[2][i][j] = (uint8_t)cats_vp9d_diff_update(&b, f->tx[2][i][j]);
    for (int i = 0; i < 2; i++)
      for (int j = 0; j < 3; j++) f->tx[3][i][j] = (uint8_t)cats_vp9d_diff_update(&b, f->tx[3][i][j]);
  }
  {
    int maxtx = cats_vp9d_tx_mode_to_biggest_tx_size[d->tx_mode];
    for (int t = 0; t <= maxtx; t++) {
      if (!cats_vp9d_bd_lit(&b, 1)) continue;
      for (int i = 0; i < 2; i++)
        for (int j = 0; j < 2; j++)
          for (int k = 0; k < 6; k++)
            for (int l = 0; l < (k == 0 ? 3 : 6); l++)
              for (int m = 0; m < 3; m++)
                f->coef[t][i][j][k][l][m] = (uint8_t)cats_vp9d_diff_update(&b, f->coef[t][i][j][k][l][m]);
    }
  }
  for (int i = 0; i < 3; i++) f->skip[i] = (uint8_t)cats_vp9d_diff_update(&b, f->skip[i]);
  if (!d->frame_is_intra) {
    int comp_allowed = 0;
    for (int i = 0; i < 7; i++)
      for (int j = 0; j < 3; j++) f->inter_mode[i][j] = (uint8_t)cats_vp9d_diff_update(&b, f->inter_mode[i][j]);
    if (d->interp_filter == CV9_SWITCHABLE)
      for (int j = 0; j < 4; j++)
        for (int i = 0; i < 2; i++) f->interp[j][i] = (uint8_t)cats_vp9d_diff_update(&b, f->interp[j][i]);
    for (int i = 0; i < 4; i++) f->is_inter[i] = (uint8_t)cats_vp9d_diff_update(&b, f->is_inter[i]);
    for (int i = 1; i < 3; i++)
      if (d->sign_bias[i + 1] != d->sign_bias[1]) comp_allowed = 1;
    d->reference_mode = 0;
    if (comp_allowed) {
      if (cats_vp9d_bd_lit(&b, 1)) d->reference_mode = cats_vp9d_bd_lit(&b, 1) ? 2 : 1;
    }
    if (d->reference_mode != 0) {
      if (d->sign_bias[1] == d->sign_bias[2]) {
        d->comp_fixed_ref = 3;
        d->comp_var_ref[0] = 1;
        d->comp_var_ref[1] = 2;
      } else if (d->sign_bias[1] == d->sign_bias[3]) {
        d->comp_fixed_ref = 2;
        d->comp_var_ref[0] = 1;
        d->comp_var_ref[1] = 3;
      } else {
        d->comp_fixed_ref = 1;
        d->comp_var_ref[0] = 2;
        d->comp_var_ref[1] = 3;
      }
    }
    if (d->reference_mode == 2)
      for (int i = 0; i < 5; i++) f->comp_mode[i] = (uint8_t)cats_vp9d_diff_update(&b, f->comp_mode[i]);
    if (d->reference_mode != 1)
      for (int i = 0; i < 5; i++) {
        f->single_ref[i][0] = (uint8_t)cats_vp9d_diff_update(&b, f->single_ref[i][0]);
        f->single_ref[i][1] = (uint8_t)cats_vp9d_diff_update(&b, f->single_ref[i][1]);
      }
    if (d->reference_mode != 0)
      for (int i = 0; i < 5; i++) f->comp_ref[i] = (uint8_t)cats_vp9d_diff_update(&b, f->comp_ref[i]);
    for (int i = 0; i < 4; i++)
      for (int j = 0; j < 9; j++) f->y_mode[i][j] = (uint8_t)cats_vp9d_diff_update(&b, f->y_mode[i][j]);
    for (int i = 0; i < 16; i++)
      for (int j = 0; j < 3; j++) f->partition[i][j] = (uint8_t)cats_vp9d_diff_update(&b, f->partition[i][j]);
    for (int j = 0; j < 3; j++) f->mv_joint[j] = (uint8_t)cats_vp9d_mv_update(&b, f->mv_joint[j]);
    for (int i = 0; i < 2; i++) {
      f->mv_sign[i] = (uint8_t)cats_vp9d_mv_update(&b, f->mv_sign[i]);
      for (int j = 0; j < 10; j++) f->mv_class[i][j] = (uint8_t)cats_vp9d_mv_update(&b, f->mv_class[i][j]);
      f->mv_class0_bit[i] = (uint8_t)cats_vp9d_mv_update(&b, f->mv_class0_bit[i]);
      for (int j = 0; j < 10; j++) f->mv_bits[i][j] = (uint8_t)cats_vp9d_mv_update(&b, f->mv_bits[i][j]);
    }
    for (int i = 0; i < 2; i++) {
      for (int j = 0; j < 2; j++)
        for (int k = 0; k < 3; k++) f->mv_class0_fr[i][j][k] = (uint8_t)cats_vp9d_mv_update(&b, f->mv_class0_fr[i][j][k]);
      for (int k = 0; k < 3; k++) f->mv_fr[i][k] = (uint8_t)cats_vp9d_mv_update(&b, f->mv_fr[i][k]);
    }
    if (d->allow_hp)
      for (int i = 0; i < 2; i++) {
        f->mv_class0_hp[i] = (uint8_t)cats_vp9d_mv_update(&b, f->mv_class0_hp[i]);
        f->mv_hp[i] = (uint8_t)cats_vp9d_mv_update(&b, f->mv_hp[i]);
      }
  }
  return 0;
}

/* ---------------- mode info ---------------- */
static inline cats_vp9d_mi *cats_vp9d_mi_at(cats_vp9d *d, int r, int c)
{
  return &d->mi[(size_t)r * d->mi_cols + c];
}

static inline int cats_vp9d_seg_active(cats_vp9d *d, int feature)
{
  return d->seg_enabled && d->feat_en[d->seg_id][feature];
}

static inline int cats_vp9d_read_skip(cats_vp9d *d)
{
  int ctx = 0, v;
  if (cats_vp9d_seg_active(d, 3)) return 1;
  if (d->avail_u) ctx += cats_vp9d_mi_at(d, d->mi_row - 1, d->mi_col)->skip;
  if (d->avail_l) ctx += cats_vp9d_mi_at(d, d->mi_row, d->mi_col - 1)->skip;
  v = cats_vp9d_bd_read(&d->bd_, d->fc.skip[ctx]);
  d->cnt.skip[ctx][v]++;
  return v;
}

static inline int cats_vp9d_read_tx_size(cats_vp9d *d, int allow_select)
{
  int maxtx = cats_vp9d_max_txsize_lookup[d->mi_size];
  if (allow_select && d->tx_mode == 4 && d->mi_size >= CV9_BLOCK_8X8) {
    int above = maxtx, left = maxtx, ctx, v;
    const int8_t *tree = maxtx == 3 ? cats_vp9d_t_tx32 : maxtx == 2 ? cats_vp9d_t_tx16 : cats_vp9d_t_tx8;
    if (d->avail_u) {
      cats_vp9d_mi *m = cats_vp9d_mi_at(d, d->mi_row - 1, d->mi_col);
      if (!m->skip) above = m->tx;
    }
    if (d->avail_l) {
      cats_vp9d_mi *m = cats_vp9d_mi_at(d, d->mi_row, d->mi_col - 1);
      if (!m->skip) left = m->tx;
    }
    if (!d->avail_l) left = above;
    if (!d->avail_u) above = left;
    ctx = (above + left) > maxtx;
    v = cats_vp9d_bd_tree(&d->bd_, tree, d->fc.tx[maxtx][ctx]);
    d->cnt.tx[maxtx][ctx][v]++;
    return v;
  } else {
    int big = cats_vp9d_tx_mode_to_biggest_tx_size[d->tx_mode];
    return maxtx < big ? maxtx : big;
  }
}

static inline int cats_vp9d_intra_mode_ctx_above(cats_vp9d *d, int idx, int idy, const uint8_t *sub)
{
  if (d->mi_size >= CV9_BLOCK_8X8) {
    return d->avail_u ? cats_vp9d_mi_at(d, d->mi_row - 1, d->mi_col)->sub[2] : CV9_DC_PRED;
  }
  if (idy) return sub[idx];
  return d->avail_u ? cats_vp9d_mi_at(d, d->mi_row - 1, d->mi_col)->sub[2 + idx] : CV9_DC_PRED;
}

static inline int cats_vp9d_intra_mode_ctx_left(cats_vp9d *d, int idx, int idy, const uint8_t *sub)
{
  if (d->mi_size >= CV9_BLOCK_8X8) {
    return d->avail_l ? cats_vp9d_mi_at(d, d->mi_row, d->mi_col - 1)->sub[1] : CV9_DC_PRED;
  }
  if (idx) return sub[idy * 2];
  return d->avail_l ? cats_vp9d_mi_at(d, d->mi_row, d->mi_col - 1)->sub[1 + idy * 2] : CV9_DC_PRED;
}

static inline void cats_vp9d_intra_frame_mode_info(cats_vp9d *d)
{
  d->seg_id = (d->seg_enabled && d->seg_update_map) ? cats_vp9d_bd_tree(&d->bd_, cats_vp9d_t_segment, d->seg_tree_probs) : 0;
  d->skip = cats_vp9d_read_skip(d);
  d->tx_size = cats_vp9d_read_tx_size(d, 1);
  d->ref_frame[0] = CV9_INTRA_FRAME;
  d->ref_frame[1] = CV9_NONE;
  d->is_inter = 0;
  if (d->mi_size >= CV9_BLOCK_8X8) {
    int a = cats_vp9d_intra_mode_ctx_above(d, 0, 0, d->sub_modes), l = cats_vp9d_intra_mode_ctx_left(d, 0, 0, d->sub_modes);
    d->ymode = cats_vp9d_bd_tree(&d->bd_, cats_vp9d_t_intra, cats_vp9d_kf_y_mode_probs[a][l]);
    for (int b = 0; b < 4; b++) d->sub_modes[b] = (uint8_t)d->ymode;
  } else {
    int w4 = cats_vp9d_num_4x4_blocks_wide_lookup[d->mi_size], h4 = cats_vp9d_num_4x4_blocks_high_lookup[d->mi_size], m = 0;
    for (int idy = 0; idy < 2; idy += h4)
      for (int idx = 0; idx < 2; idx += w4) {
        int a = cats_vp9d_intra_mode_ctx_above(d, idx, idy, d->sub_modes), l = cats_vp9d_intra_mode_ctx_left(d, idx, idy, d->sub_modes);
        m = cats_vp9d_bd_tree(&d->bd_, cats_vp9d_t_intra, cats_vp9d_kf_y_mode_probs[a][l]);
        for (int y2 = 0; y2 < h4; y2++)
          for (int x2 = 0; x2 < w4; x2++) d->sub_modes[(idy + y2) * 2 + idx + x2] = (uint8_t)m;
      }
    d->ymode = m;
  }
  d->uvmode = cats_vp9d_bd_tree(&d->bd_, cats_vp9d_t_intra, cats_vp9d_kf_uv_mode_probs[d->ymode]);
}

static inline int cats_vp9d_get_segment_id(cats_vp9d *d)
{
  int bw = cats_vp9d_num_8x8_blocks_wide_lookup[d->mi_size], bh = cats_vp9d_num_8x8_blocks_high_lookup[d->mi_size];
  int xm = d->mi_cols - d->mi_col < bw ? d->mi_cols - d->mi_col : bw;
  int ym = d->mi_rows - d->mi_row < bh ? d->mi_rows - d->mi_row : bh;
  int seg = 7;
  for (int y = 0; y < ym; y++)
    for (int x = 0; x < xm; x++) {
      int s = d->prev_seg_ids[(size_t)(d->mi_row + y) * d->mi_cols + d->mi_col + x];
      if (s < seg) seg = s;
    }
  return seg;
}

static inline void cats_vp9d_inter_segment_id(cats_vp9d *d)
{
  if (!d->seg_enabled) {
    d->seg_id = 0;
    return;
  }
  {
    int pred = cats_vp9d_get_segment_id(d);
    if (d->seg_update_map) {
      if (d->seg_temporal) {
        int ctx = d->left_segpred[d->mi_row] + d->above_segpred[d->mi_col];
        int p = cats_vp9d_bd_read(&d->bd_, d->seg_pred_probs[ctx]);
        d->seg_id = p ? pred : cats_vp9d_bd_tree(&d->bd_, cats_vp9d_t_segment, d->seg_tree_probs);
        for (int i = 0; i < cats_vp9d_num_8x8_blocks_wide_lookup[d->mi_size]; i++) d->above_segpred[d->mi_col + i] = (uint8_t)p;
        for (int i = 0; i < cats_vp9d_num_8x8_blocks_high_lookup[d->mi_size]; i++) d->left_segpred[d->mi_row + i] = (uint8_t)p;
      } else d->seg_id = cats_vp9d_bd_tree(&d->bd_, cats_vp9d_t_segment, d->seg_tree_probs);
    } else d->seg_id = pred;
  }
}

static inline int cats_vp9d_ref_ctx_comp_mode(cats_vp9d *d)
{
  int fx = d->comp_fixed_ref;
  if (d->avail_u && d->avail_l) {
    if (d->above_single && d->left_single) return (d->above_ref[0] == fx) ^ (d->left_ref[0] == fx);
    if (d->above_single) return 2 + (d->above_ref[0] == fx || d->above_intra);
    if (d->left_single) return 2 + (d->left_ref[0] == fx || d->left_intra);
    return 4;
  }
  if (d->avail_u) return d->above_single ? d->above_ref[0] == fx : 3;
  if (d->avail_l) return d->left_single ? d->left_ref[0] == fx : 3;
  return 1;
}

static inline int cats_vp9d_ref_ctx_comp_ref(cats_vp9d *d)
{
  int fix_idx = d->sign_bias[d->comp_fixed_ref], var_idx = !fix_idx;
  int fx = d->comp_fixed_ref, v0 = d->comp_var_ref[0], v1 = d->comp_var_ref[1];
  if (d->avail_u && d->avail_l) {
    if (d->above_intra && d->left_intra) return 2;
    if (d->left_intra) {
      if (d->above_single) return 1 + 2 * (d->above_ref[0] != v1);
      return 1 + 2 * (d->above_ref[var_idx] != v1);
    }
    if (d->above_intra) {
      if (d->left_single) return 1 + 2 * (d->left_ref[0] != v1);
      return 1 + 2 * (d->left_ref[var_idx] != v1);
    }
    {
      int vrfa = d->above_single ? d->above_ref[0] : d->above_ref[var_idx];
      int vrfl = d->left_single ? d->left_ref[0] : d->left_ref[var_idx];
      if (vrfa == vrfl && v1 == vrfa) return 0;
      if (d->left_single && d->above_single) {
        if ((vrfa == fx && vrfl == v0) || (vrfl == fx && vrfa == v0)) return 4;
        if (vrfa == vrfl) return 3;
        return 1;
      }
      if (d->left_single || d->above_single) {
        int vrfc = d->left_single ? vrfa : vrfl, rfs = d->above_single ? vrfa : vrfl;
        if (vrfc == v1 && rfs != v1) return 1;
        if (rfs == v1 && vrfc != v1) return 2;
        return 4;
      }
      if (vrfa == vrfl) return 4;
      return 2;
    }
  }
  if (d->avail_u) {
    if (d->above_intra) return 2;
    if (d->above_single) return 3 * (d->above_ref[0] != v1);
    return 4 * (d->above_ref[var_idx] != v1);
  }
  if (d->avail_l) {
    if (d->left_intra) return 2;
    if (d->left_single) return 3 * (d->left_ref[0] != v1);
    return 4 * (d->left_ref[var_idx] != v1);
  }
  return 2;
}

static inline int cats_vp9d_ref_ctx_single_p1(cats_vp9d *d)
{
  const int L = CV9_LAST_FRAME;
  int *a = d->above_ref, *l = d->left_ref;
  if (d->avail_u && d->avail_l) {
    if (d->above_intra && d->left_intra) return 2;
    if (d->left_intra) {
      if (d->above_single) return 4 * (a[0] == L);
      return 1 + (a[0] == L || a[1] == L);
    }
    if (d->above_intra) {
      if (d->left_single) return 4 * (l[0] == L);
      return 1 + (l[0] == L || l[1] == L);
    }
    if (d->above_single && d->left_single) return 2 * (a[0] == L) + 2 * (l[0] == L);
    if (!d->above_single && !d->left_single) return 1 + (a[0] == L || a[1] == L || l[0] == L || l[1] == L);
    {
      int rfs = d->above_single ? a[0] : l[0];
      int crf1 = d->above_single ? l[0] : a[0];
      int crf2 = d->above_single ? l[1] : a[1];
      if (rfs == L) return 3 + (crf1 == L || crf2 == L);
      return crf1 == L || crf2 == L;
    }
  }
  if (d->avail_u) {
    if (d->above_intra) return 2;
    if (d->above_single) return 4 * (a[0] == L);
    return 1 + (a[0] == L || a[1] == L);
  }
  if (d->avail_l) {
    if (d->left_intra) return 2;
    if (d->left_single) return 4 * (l[0] == L);
    return 1 + (l[0] == L || l[1] == L);
  }
  return 2;
}

static inline int cats_vp9d_ref_ctx_single_p2(cats_vp9d *d)
{
  const int L = CV9_LAST_FRAME, G = CV9_GOLDEN_FRAME, A = CV9_ALTREF_FRAME;
  int *a = d->above_ref, *l = d->left_ref;
  if (d->avail_u && d->avail_l) {
    if (d->above_intra && d->left_intra) return 2;
    if (d->left_intra) {
      if (d->above_single) {
        if (a[0] == L) return 3;
        return 4 * (a[0] == G);
      }
      return 1 + 2 * (a[0] == G || a[1] == G);
    }
    if (d->above_intra) {
      if (d->left_single) {
        if (l[0] == L) return 3;
        return 4 * (l[0] == G);
      }
      return 1 + 2 * (l[0] == G || l[1] == G);
    }
    if (d->above_single && d->left_single) {
      if (a[0] == L && l[0] == L) return 3;
      if (a[0] == L) return 4 * (l[0] == G);
      if (l[0] == L) return 4 * (a[0] == G);
      return 2 * (a[0] == G) + 2 * (l[0] == G);
    }
    if (!d->above_single && !d->left_single) {
      if (a[0] == l[0] && a[1] == l[1]) return 3 * (a[0] == G || a[1] == G);
      return 2;
    }
    {
      int rfs = d->above_single ? a[0] : l[0];
      int crf1 = d->above_single ? l[0] : a[0];
      int crf2 = d->above_single ? l[1] : a[1];
      if (rfs == G) return 3 + (crf1 == G || crf2 == G);
      if (rfs == A) return crf1 == G || crf2 == G;
      return 1 + 2 * (crf1 == G || crf2 == G);
    }
  }
  if (d->avail_u) {
    if (d->above_intra || (a[0] == L && d->above_single)) return 2;
    if (d->above_single) return 4 * (a[0] == G);
    return 3 * (a[0] == G || a[1] == G);
  }
  if (d->avail_l) {
    if (d->left_intra || (l[0] == L && d->left_single)) return 2;
    if (d->left_single) return 4 * (l[0] == G);
    return 3 * (l[0] == G || l[1] == G);
  }
  return 2;
}

static inline void cats_vp9d_read_ref_frames(cats_vp9d *d)
{
  if (cats_vp9d_seg_active(d, 2)) {
    d->ref_frame[0] = (int8_t)d->feat_data[d->seg_id][2];
    d->ref_frame[1] = CV9_NONE;
    return;
  }
  {
    int comp;
    if (d->reference_mode == 2) {
      int ctx = cats_vp9d_ref_ctx_comp_mode(d);
      comp = cats_vp9d_bd_read(&d->bd_, d->fc.comp_mode[ctx]);
      d->cnt.comp_mode[ctx][comp]++;
    } else comp = d->reference_mode;
    if (comp == 1) {
      int idx = d->sign_bias[d->comp_fixed_ref], ctx = cats_vp9d_ref_ctx_comp_ref(d);
      int v = cats_vp9d_bd_read(&d->bd_, d->fc.comp_ref[ctx]);
      d->cnt.comp_ref[ctx][v]++;
      d->ref_frame[idx] = (int8_t)d->comp_fixed_ref;
      d->ref_frame[!idx] = (int8_t)d->comp_var_ref[v];
    } else {
      int ctx = cats_vp9d_ref_ctx_single_p1(d);
      int p1 = cats_vp9d_bd_read(&d->bd_, d->fc.single_ref[ctx][0]);
      d->cnt.single_ref[ctx][0][p1]++;
      if (p1) {
        int ctx2 = cats_vp9d_ref_ctx_single_p2(d);
        int p2 = cats_vp9d_bd_read(&d->bd_, d->fc.single_ref[ctx2][1]);
        d->cnt.single_ref[ctx2][1][p2]++;
        d->ref_frame[0] = p2 ? CV9_ALTREF_FRAME : CV9_GOLDEN_FRAME;
      } else d->ref_frame[0] = CV9_LAST_FRAME;
      d->ref_frame[1] = CV9_NONE;
    }
  }
}

/* ---- motion vector prediction ---- */
static inline int cats_vp9d_clamp(int v, int lo, int hi)
{
  return v < lo ? lo : v > hi ? hi : v;
}

static inline int cats_vp9d_clamp_mv_row(cats_vp9d *d, int mvec, int border)
{
  int bh = cats_vp9d_num_8x8_blocks_high_lookup[d->mi_size];
  int top = -((d->mi_row * 8) * 8), bot = ((d->mi_rows - bh - d->mi_row) * 8) * 8;
  return cats_vp9d_clamp(mvec, top - border, bot + border);
}

static inline int cats_vp9d_clamp_mv_col(cats_vp9d *d, int mvec, int border)
{
  int bw = cats_vp9d_num_8x8_blocks_wide_lookup[d->mi_size];
  int left = -((d->mi_col * 8) * 8), right = ((d->mi_cols - bw - d->mi_col) * 8) * 8;
  return cats_vp9d_clamp(mvec, left - border, right + border);
}

static inline int cats_vp9d_use_mv_hp(cats_vp9d_mv m)
{
  return (abs(m.r) >> 3) < 8 && (abs(m.c) >> 3) < 8;
}

static inline int cats_vp9d_mv_eq(cats_vp9d_mv a, cats_vp9d_mv b)
{
  return a.r == b.r && a.c == b.c;
}

static inline void cats_vp9d_add_mv_ref(cats_vp9d *d, cats_vp9d_mv mv)
{
  if (d->ref_mv_count >= 2) return;
  if (d->ref_mv_count > 0 && cats_vp9d_mv_eq(mv, d->ref_list[0])) return;
  d->ref_list[d->ref_mv_count++] = mv;
}

static inline void cats_vp9d_get_block_mv(cats_vp9d *d, int r, int c, int use_prev, cats_vp9d_mv *mv, int *fr)
{
  size_t i = (size_t)r * d->mi_cols + c;
  if (use_prev) {
    for (int j = 0; j < 2; j++) {
      mv[j] = d->prev_mv[i * 2 + j];
      fr[j] = d->prev_ref[i * 2 + j];
    }
  } else {
    cats_vp9d_mi *m = &d->mi[i];
    for (int j = 0; j < 2; j++) {
      mv[j] = m->mv[j][3];
      fr[j] = m->ref[j];
    }
  }
}

static inline void cats_vp9d_if_same_ref(cats_vp9d *d, int r, int c, int ref, int use_prev)
{
  cats_vp9d_mv mv[2];
  int fr[2];
  cats_vp9d_get_block_mv(d, r, c, use_prev, mv, fr);
  for (int j = 0; j < 2; j++)
    if (fr[j] == ref) {
      cats_vp9d_add_mv_ref(d, mv[j]);
      return;
    }
}

static inline void cats_vp9d_scale_mv(cats_vp9d *d, cats_vp9d_mv *m, int cand_frame, int ref)
{
  if (d->sign_bias[cand_frame] != d->sign_bias[ref]) {
    m->r = (int16_t)-m->r;
    m->c = (int16_t)-m->c;
  }
}

static inline void cats_vp9d_if_diff_ref(cats_vp9d *d, int r, int c, int ref, int use_prev)
{
  cats_vp9d_mv mv[2];
  int fr[2], same;
  cats_vp9d_get_block_mv(d, r, c, use_prev, mv, fr);
  same = cats_vp9d_mv_eq(mv[0], mv[1]);
  if (fr[0] > CV9_INTRA_FRAME && fr[0] != ref) {
    cats_vp9d_scale_mv(d, &mv[0], fr[0], ref);
    cats_vp9d_add_mv_ref(d, mv[0]);
  }
  if (fr[1] > CV9_INTRA_FRAME && fr[1] != ref && !same) {
    cats_vp9d_scale_mv(d, &mv[1], fr[1], ref);
    cats_vp9d_add_mv_ref(d, mv[1]);
  }
}

static inline void cats_vp9d_find_mv_refs(cats_vp9d *d, int ref, int block)
{
  const int8_t(*search)[2] = cats_vp9d_mv_ref_blocks[d->mi_size];
  int different = 0, counter = 0;
  d->ref_mv_count = 0;
  memset(d->ref_list, 0, sizeof d->ref_list);
  for (int i = 0; i < 2; i++) {
    int cr = d->mi_row + search[i][0], cc = d->mi_col + search[i][1];
    if (cr >= 0 && cr < d->mi_rows && cc >= d->mi_col_start && cc < d->mi_col_end) {
      cats_vp9d_mi *m = cats_vp9d_mi_at(d, cr, cc);
      different = 1;
      counter += cats_vp9d_mode_2_counter[m->ymode];
      for (int j = 0; j < 2; j++)
        if (m->ref[j] == ref) {
          int idx = block >= 0 ? cats_vp9d_idx_n_column_to_subblock[block][search[i][1] == 0] : 3;
          cats_vp9d_add_mv_ref(d, m->mv[j][idx]);
          break;
        }
    }
  }
  for (int i = 2; i < 8; i++) {
    int cr = d->mi_row + search[i][0], cc = d->mi_col + search[i][1];
    if (cr >= 0 && cr < d->mi_rows && cc >= d->mi_col_start && cc < d->mi_col_end) {
      different = 1;
      cats_vp9d_if_same_ref(d, cr, cc, ref, 0);
    }
  }
  if (d->use_prev_mvs) cats_vp9d_if_same_ref(d, d->mi_row, d->mi_col, ref, 1);
  if (different)
    for (int i = 0; i < 8; i++) {
      int cr = d->mi_row + search[i][0], cc = d->mi_col + search[i][1];
      if (cr >= 0 && cr < d->mi_rows && cc >= d->mi_col_start && cc < d->mi_col_end) cats_vp9d_if_diff_ref(d, cr, cc, ref, 0);
    }
  if (d->use_prev_mvs) cats_vp9d_if_diff_ref(d, d->mi_row, d->mi_col, ref, 1);
  d->mode_ctx[ref] = cats_vp9d_counter_to_context[counter];
  for (int i = 0; i < 2; i++) {
    d->ref_list[i].r = (int16_t)cats_vp9d_clamp_mv_row(d, d->ref_list[i].r, 128);
    d->ref_list[i].c = (int16_t)cats_vp9d_clamp_mv_col(d, d->ref_list[i].c, 128);
  }
}

static inline void cats_vp9d_find_best_ref_mvs(cats_vp9d *d, int list)
{
  for (int i = 0; i < 2; i++) {
    int dr = d->ref_list[i].r, dc = d->ref_list[i].c;
    if (!d->allow_hp || !cats_vp9d_use_mv_hp(d->ref_list[i])) {
      if (dr & 1) dr += dr > 0 ? -1 : 1;
      if (dc & 1) dc += dc > 0 ? -1 : 1;
    }
    d->ref_list[i].r = (int16_t)cats_vp9d_clamp_mv_row(d, dr, (160 - 4) << 3);
    d->ref_list[i].c = (int16_t)cats_vp9d_clamp_mv_col(d, dc, (160 - 4) << 3);
  }
  d->nearest[list] = d->ref_list[0];
  d->near_[list] = d->ref_list[1];
  d->best[list] = d->ref_list[0];
}

static inline void cats_vp9d_append_sub8x8(cats_vp9d *d, int block, int list)
{
  cats_vp9d_mv sub[2];
  int dst = 0;
  cats_vp9d_find_mv_refs(d, d->ref_frame[list], block);
  memset(sub, 0, sizeof sub);
  if (block == 0) {
    sub[0] = d->ref_list[0];
    sub[1] = d->ref_list[1];
    dst = 2;
  } else if (block <= 2) sub[dst++] = d->block_mvs[list][0];
  else {
    sub[dst++] = d->block_mvs[list][2];
    for (int idx = 1; idx >= 0 && dst < 2; idx--)
      if (!cats_vp9d_mv_eq(d->block_mvs[list][idx], sub[0])) sub[dst++] = d->block_mvs[list][idx];
  }
  for (int n = 0; n < 2 && dst < 2; n++)
    if (!cats_vp9d_mv_eq(d->ref_list[n], sub[0])) sub[dst++] = d->ref_list[n];
  if (dst < 2) {
    sub[dst].r = sub[dst].c = 0;
    dst++;
  }
  d->nearest[list] = sub[0];
  d->near_[list] = sub[1];
}

static inline int cats_vp9d_read_mv_component(cats_vp9d *d, int comp, int use_hp)
{
  cats_vp9d_probs *f = &d->fc;
  cats_vp9d_counts *c = &d->cnt;
  int sign = cats_vp9d_bd_read(&d->bd_, f->mv_sign[comp]), cls, mag;
  c->mv_sign[comp][sign]++;
  cls = cats_vp9d_bd_tree(&d->bd_, cats_vp9d_t_mv_class, f->mv_class[comp]);
  c->mv_class[comp][cls]++;
  if (cls == 0) {
    int b = cats_vp9d_bd_read(&d->bd_, f->mv_class0_bit[comp]), fr, hp = 1;
    c->mv_class0_bit[comp][b]++;
    fr = cats_vp9d_bd_tree(&d->bd_, cats_vp9d_t_mv_fr, f->mv_class0_fr[comp][b]);
    c->mv_class0_fr[comp][b][fr]++;
    if (use_hp) hp = cats_vp9d_bd_read(&d->bd_, f->mv_class0_hp[comp]);
    c->mv_class0_hp[comp][hp]++;
    mag = ((b << 3) | (fr << 1) | hp) + 1;
  } else {
    int dd = 0, fr, hp = 1;
    for (int i = 0; i < cls; i++) {
      int bit = cats_vp9d_bd_read(&d->bd_, f->mv_bits[comp][i]);
      c->mv_bits[comp][i][bit]++;
      dd |= bit << i;
    }
    mag = 2 << (cls + 2);
    fr = cats_vp9d_bd_tree(&d->bd_, cats_vp9d_t_mv_fr, f->mv_fr[comp]);
    c->mv_fr[comp][fr]++;
    if (use_hp) hp = cats_vp9d_bd_read(&d->bd_, f->mv_hp[comp]);
    c->mv_hp[comp][hp]++;
    mag += ((dd << 3) | (fr << 1) | hp) + 1;
  }
  return sign ? -mag : mag;
}

static inline cats_vp9d_mv cats_vp9d_read_mv(cats_vp9d *d, int ref)
{
  int use_hp = d->allow_hp && cats_vp9d_use_mv_hp(d->best[ref]);
  int joint = cats_vp9d_bd_tree(&d->bd_, cats_vp9d_t_mv_joint, d->fc.mv_joint);
  int dr = 0, dc = 0;
  cats_vp9d_mv mv;
  d->cnt.mv_joint[joint]++;
  if (joint == CV9_MV_JOINT_HZVNZ || joint == CV9_MV_JOINT_HNZVNZ) dr = cats_vp9d_read_mv_component(d, 0, use_hp);
  if (joint == CV9_MV_JOINT_HNZVZ || joint == CV9_MV_JOINT_HNZVNZ) dc = cats_vp9d_read_mv_component(d, 1, use_hp);
  mv.r = (int16_t)(d->best[ref].r + dr);
  mv.c = (int16_t)(d->best[ref].c + dc);
  return mv;
}

static inline void cats_vp9d_assign_mv(cats_vp9d *d, int compound, cats_vp9d_mv *out)
{
  out[1].r = out[1].c = 0;
  for (int i = 0; i < 1 + compound; i++) {
    if (d->ymode == CV9_NEWMV) out[i] = cats_vp9d_read_mv(d, i);
    else if (d->ymode == CV9_NEARESTMV) out[i] = d->nearest[i];
    else if (d->ymode == CV9_NEARMV) out[i] = d->near_[i];
    else out[i].r = out[i].c = 0;
  }
}

static inline int cats_vp9d_read_inter_mode(cats_vp9d *d)
{
  int ctx = d->mode_ctx[d->ref_frame[0]];
  int v = cats_vp9d_bd_tree(&d->bd_, cats_vp9d_t_inter_mode, d->fc.inter_mode[ctx]);
  d->cnt.inter_mode[ctx][v]++;
  return v;
}

static inline void cats_vp9d_inter_block_mode_info(cats_vp9d *d)
{
  int compound;
  cats_vp9d_read_ref_frames(d);
  memset(d->block_mvs, 0, sizeof d->block_mvs);
  for (int j = 0; j < 2; j++)
    if (d->ref_frame[j] > CV9_INTRA_FRAME) {
      cats_vp9d_find_mv_refs(d, d->ref_frame[j], -1);
      cats_vp9d_find_best_ref_mvs(d, j);
    }
  compound = d->ref_frame[1] > CV9_INTRA_FRAME;
  if (cats_vp9d_seg_active(d, 3)) d->ymode = CV9_ZEROMV;
  else if (d->mi_size >= CV9_BLOCK_8X8) d->ymode = CV9_NEARESTMV + cats_vp9d_read_inter_mode(d);
  if (d->interp_filter == CV9_SWITCHABLE) {
    int li = (d->avail_l && d->left_ref[0] > CV9_INTRA_FRAME) ? cats_vp9d_mi_at(d, d->mi_row, d->mi_col - 1)->interp : 3;
    int ai = (d->avail_u && d->above_ref[0] > CV9_INTRA_FRAME) ? cats_vp9d_mi_at(d, d->mi_row - 1, d->mi_col)->interp : 3;
    int ctx = li == ai ? li : (li == 3 && ai != 3) ? ai : (li != 3 && ai == 3) ? li : 3;
    d->interp = cats_vp9d_bd_tree(&d->bd_, cats_vp9d_t_interp, d->fc.interp[ctx]);
    d->cnt.interp[ctx][d->interp]++;
  } else d->interp = d->interp_filter;
  if (d->mi_size < CV9_BLOCK_8X8) {
    int w4 = cats_vp9d_num_4x4_blocks_wide_lookup[d->mi_size], h4 = cats_vp9d_num_4x4_blocks_high_lookup[d->mi_size];
    for (int idy = 0; idy < 2; idy += h4)
      for (int idx = 0; idx < 2; idx += w4) {
        cats_vp9d_mv mv[2];
        d->ymode = CV9_NEARESTMV + cats_vp9d_read_inter_mode(d);
        if (d->ymode == CV9_NEARESTMV || d->ymode == CV9_NEARMV)
          for (int j = 0; j < 1 + compound; j++) cats_vp9d_append_sub8x8(d, idy * 2 + idx, j);
        cats_vp9d_assign_mv(d, compound, mv);
        for (int y2 = 0; y2 < h4; y2++)
          for (int x2 = 0; x2 < w4; x2++) {
            int blk = (idy + y2) * 2 + idx + x2;
            for (int rl = 0; rl < 1 + compound; rl++) d->block_mvs[rl][blk] = mv[rl];
          }
      }
  } else {
    cats_vp9d_mv mv[2];
    cats_vp9d_assign_mv(d, compound, mv);
    for (int rl = 0; rl < 1 + compound; rl++)
      for (int b = 0; b < 4; b++) d->block_mvs[rl][b] = mv[rl];
  }
}

static inline void cats_vp9d_intra_block_mode_info(cats_vp9d *d)
{
  d->ref_frame[0] = CV9_INTRA_FRAME;
  d->ref_frame[1] = CV9_NONE;
  if (d->mi_size >= CV9_BLOCK_8X8) {
    int ctx = cats_vp9d_size_group_lookup[d->mi_size];
    d->ymode = cats_vp9d_bd_tree(&d->bd_, cats_vp9d_t_intra, d->fc.y_mode[ctx]);
    d->cnt.intra_mode[ctx][d->ymode]++;
    for (int b = 0; b < 4; b++) d->sub_modes[b] = (uint8_t)d->ymode;
  } else {
    int w4 = cats_vp9d_num_4x4_blocks_wide_lookup[d->mi_size], h4 = cats_vp9d_num_4x4_blocks_high_lookup[d->mi_size], m = 0;
    for (int idy = 0; idy < 2; idy += h4)
      for (int idx = 0; idx < 2; idx += w4) {
        m = cats_vp9d_bd_tree(&d->bd_, cats_vp9d_t_intra, d->fc.y_mode[0]);
        d->cnt.intra_mode[0][m]++;
        for (int y2 = 0; y2 < h4; y2++)
          for (int x2 = 0; x2 < w4; x2++) d->sub_modes[(idy + y2) * 2 + idx + x2] = (uint8_t)m;
      }
    d->ymode = m;
  }
  d->uvmode = cats_vp9d_bd_tree(&d->bd_, cats_vp9d_t_intra, d->fc.uv_mode[d->ymode]);
  d->cnt.uv_mode[d->ymode][d->uvmode]++;
}

static inline void cats_vp9d_inter_frame_mode_info(cats_vp9d *d)
{
  cats_vp9d_mi *lm = d->avail_l ? cats_vp9d_mi_at(d, d->mi_row, d->mi_col - 1) : NULL;
  cats_vp9d_mi *am = d->avail_u ? cats_vp9d_mi_at(d, d->mi_row - 1, d->mi_col) : NULL;
  d->left_ref[0] = lm ? lm->ref[0] : CV9_INTRA_FRAME;
  d->above_ref[0] = am ? am->ref[0] : CV9_INTRA_FRAME;
  d->left_ref[1] = lm ? lm->ref[1] : CV9_NONE;
  d->above_ref[1] = am ? am->ref[1] : CV9_NONE;
  d->left_intra = d->left_ref[0] <= CV9_INTRA_FRAME;
  d->above_intra = d->above_ref[0] <= CV9_INTRA_FRAME;
  d->left_single = d->left_ref[1] <= CV9_NONE;
  d->above_single = d->above_ref[1] <= CV9_NONE;
  cats_vp9d_inter_segment_id(d);
  d->skip = cats_vp9d_read_skip(d);
  if (cats_vp9d_seg_active(d, 2)) d->is_inter = d->feat_data[d->seg_id][2] != CV9_INTRA_FRAME;
  else {
    int ctx;
    if (d->avail_u && d->avail_l) ctx = (d->left_intra && d->above_intra) ? 3 : (d->left_intra || d->above_intra);
    else if (d->avail_u || d->avail_l) ctx = 2 * (d->avail_u ? d->above_intra : d->left_intra);
    else ctx = 0;
    d->is_inter = cats_vp9d_bd_read(&d->bd_, d->fc.is_inter[ctx]);
    d->cnt.is_inter[ctx][d->is_inter]++;
  }
  d->tx_size = cats_vp9d_read_tx_size(d, !d->skip || !d->is_inter);
  if (d->is_inter) cats_vp9d_inter_block_mode_info(d);
  else cats_vp9d_intra_block_mode_info(d);
}

#if defined(__GNUC__) && !defined(__clang__) && !defined(CATS_NO_OPT_PRAGMA)
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif
/* ---------------- inverse transforms ---------------- */
#if defined(__GNUC__) || defined(__clang__)
#define CV9_AI static inline __attribute__((always_inline))
#else
#define CV9_AI static inline
#endif
CV9_AI int32_t cats_vp9d_cos64(int angle)
{
  int a = angle & 127;
  if (a <= 32) return cats_vp9d_cos64_lookup[a];
  if (a <= 64) return -(int32_t)cats_vp9d_cos64_lookup[64 - a];
  if (a <= 96) return -(int32_t)cats_vp9d_cos64_lookup[a - 64];
  return cats_vp9d_cos64_lookup[128 - a];
}

CV9_AI int32_t cats_vp9d_sin64(int angle)
{
  return cats_vp9d_cos64(angle - 32);
}

#define CV9_R2(x, n) ((int32_t)(((int64_t)(x) + ((int64_t)1 << ((n)-1))) >> (n)))

CV9_AI int cats_vp9d_brev(int nbits, int x)
{
  int t = 0;
  for (int i = 0; i < nbits; i++) t += ((x >> i) & 1) << (nbits - 1 - i);
  return t;
}

CV9_AI void cats_vp9d_B(int32_t *T, int a, int b, int angle, int flip)
{
  int64_t x = (int64_t)T[a] * cats_vp9d_cos64(angle) - (int64_t)T[b] * cats_vp9d_sin64(angle);
  int64_t y = (int64_t)T[a] * cats_vp9d_sin64(angle) + (int64_t)T[b] * cats_vp9d_cos64(angle);
  T[a] = CV9_R2(x, 14);
  T[b] = CV9_R2(y, 14);
  if (flip) {
    int32_t t = T[a];
    T[a] = T[b];
    T[b] = t;
  }
}

CV9_AI void cats_vp9d_H(int32_t *T, int a, int b, int flip)
{
  int32_t x, y;
  if (flip) {
    int t = a;
    a = b;
    b = t;
  }
  x = T[a];
  y = T[b];
  T[a] = x + y;
  T[b] = x - y;
}

/* 32-bit butterfly (bit depth 8: conformant streams keep T within 16 bits, so products fit 32 bits; unsigned math avoids UB) */
CV9_AI void cats_vp9d_Bn(int32_t *T, int a, int b, int angle, int flip)
{
  uint32_t c = (uint32_t)cats_vp9d_cos64(angle), sn = (uint32_t)cats_vp9d_sin64(angle);
  uint32_t ta = (uint32_t)T[a], tb = (uint32_t)T[b];
  int32_t x = (int32_t)(ta * c - tb * sn + 8192u) >> 14;
  int32_t y = (int32_t)(ta * sn + tb * c + 8192u) >> 14;
  if (flip) {
    T[a] = y;
    T[b] = x;
  } else {
    T[a] = x;
    T[b] = y;
  }
}

#define CV9_BFW(T, wide, a, b, ang, flip) do { if (wide) cats_vp9d_B(T, a, b, ang, flip); else cats_vp9d_Bn(T, a, b, ang, flip); } while (0)
CV9_AI void cats_vp9d_idct_body(int32_t *T, int n, int wide)
{
  int n0 = 1 << n, n1 = n0 >> 1, n2 = n0 >> 2, n3 = n0 >> 3;
  for (int i = 0; i < n2; i++) CV9_BFW(T, wide, n1 + i, n0 - 1 - i, 32 - cats_vp9d_brev(5, n1 + i), 0);
  if (n >= 3)
    for (int i = 0; i < n3; i++)
      for (int j = 0; j < 2; j++) cats_vp9d_H(T, n1 + 4 * i + 2 * j, n1 + 1 + 4 * i + 2 * j, j);
  if (n == 5) {
    for (int i = 0; i < 2; i++)
      for (int j = 0; j < 2; j++)
        CV9_BFW(T, wide, n0 - n + 3 - n2 * j - 4 * i, n1 + n - 4 + n2 * j + 4 * i, 28 - 16 * i + 56 * j, 1);
    for (int i = 0; i < 2; i++)
      for (int j = 0; j < 4; j++) cats_vp9d_H(T, n1 + n3 * j + i, n1 + n2 - 5 + n3 * j - i, j & 1);
  }
  if (n >= 4) {
    for (int i = 0; i <= (n == 5); i++)
      for (int j = 0; j < 2; j++) CV9_BFW(T, wide, n0 - n + 2 - i - n2 * j, n1 + n - 3 + i + n2 * j, 24 + 48 * j, 1);
    for (int i = 0; i <= 2 * n - 7; i++)
      for (int j = 0; j < 2; j++) cats_vp9d_H(T, n1 + n2 * j + i, n1 + n2 - 1 + n2 * j - i, j & 1);
  }
  if (n >= 3)
    for (int i = 0; i < n3; i++) CV9_BFW(T, wide, n0 - n3 - 1 - i, n1 + n3 + i, 16, 1);
  for (int i = 0; i < n1; i++) cats_vp9d_H(T, i, n0 - 1 - i, 0);
}

CV9_AI void cats_vp9d_idct_core2(int32_t *T, int wide)
{
  CV9_BFW(T, wide, 0, 1, 16, 1);
  cats_vp9d_idct_body(T, 2, wide);
}
CV9_AI void cats_vp9d_idct_core3(int32_t *T, int wide)
{
  cats_vp9d_idct_core2(T, wide);
  cats_vp9d_idct_body(T, 3, wide);
}
CV9_AI void cats_vp9d_idct_core4(int32_t *T, int wide)
{
  cats_vp9d_idct_core3(T, wide);
  cats_vp9d_idct_body(T, 4, wide);
}
CV9_AI void cats_vp9d_idct_core5(int32_t *T, int wide)
{
  cats_vp9d_idct_core4(T, wide);
  cats_vp9d_idct_body(T, 5, wide);
}

#define CV9_IDCT_N(N)                                          \
  {                                                            \
    int32_t c[1 << (N)];                                       \
    memcpy(c, T, sizeof c);                                    \
    for (int i = 0; i < (1 << (N)); i++) T[i] = c[cats_vp9d_brev(N, i)]; \
    cats_vp9d_idct_core##N(T, wide);                                 \
  }
static inline void cats_vp9d_idct(int32_t *T, int n, int wide)
{
  switch (n) {
  case 2: CV9_IDCT_N(2) break;
  case 3: CV9_IDCT_N(3) break;
  case 4: CV9_IDCT_N(4) break;
  default: CV9_IDCT_N(5) break;
  }
}
#undef CV9_IDCT_N

static inline void cats_vp9d_SB(int64_t *S, const int32_t *T, int a, int b, int angle, int flip)
{
  int64_t x = (int64_t)T[a] * cats_vp9d_cos64(angle) - (int64_t)T[b] * cats_vp9d_sin64(angle);
  int64_t y = (int64_t)T[a] * cats_vp9d_sin64(angle) + (int64_t)T[b] * cats_vp9d_cos64(angle);
  if (flip) {
    S[a] = y;
    S[b] = x;
  } else {
    S[a] = x;
    S[b] = y;
  }
}

static inline void cats_vp9d_SH(int32_t *T, const int64_t *S, int a, int b)
{
  int64_t sa = S[a], sb = S[b];
  T[a] = CV9_R2(sa + sb, 14);
  T[b] = CV9_R2(sa - sb, 14);
}

static inline void cats_vp9d_adst_in_perm(int32_t *T, int n)
{
  int32_t c[16];
  int n0 = 1 << n, n1 = n0 >> 1;
  memcpy(c, T, sizeof(int32_t) * (size_t)n0);
  for (int i = 0; i < n1; i++) {
    T[2 * i] = c[n0 - 1 - 2 * i];
    T[2 * i + 1] = c[2 * i];
  }
}

static inline void cats_vp9d_adst_out_perm(int32_t *T, int n)
{
  int32_t c[16];
  memcpy(c, T, sizeof(int32_t) * (size_t)(1 << n));
  if (n == 4) {
    for (int a = 0; a < 2; a++)
      for (int b = 0; b < 2; b++)
        for (int cc = 0; cc < 2; cc++)
          for (int dd = 0; dd < 2; dd++)
            T[8 * a + 4 * b + 2 * cc + dd] = c[8 * (dd ^ cc) + 4 * (cc ^ b) + 2 * (b ^ a) + a];
  } else {
    for (int a = 0; a < 2; a++)
      for (int b = 0; b < 2; b++)
        for (int cc = 0; cc < 2; cc++) T[4 * a + 2 * b + cc] = c[4 * (cc ^ b) + 2 * (b ^ a) + a];
  }
}

static inline void cats_vp9d_adst4(int32_t *T)
{
  const int64_t s1_9 = 5283, s2_9 = 9929, s3_9 = 13377, s4_9 = 15212;
  int64_t s0 = s1_9 * T[0], s1 = s2_9 * T[0], s2 = s3_9 * T[1], s3 = s4_9 * T[2], s4 = s1_9 * T[2], s5 = s2_9 * T[3],
          s6 = s4_9 * T[3], s7, x0, x1, x2, x3;
  int64_t v = (int64_t)T[0] - T[2] + T[3];
  s7 = s3_9 * v;
  x0 = s0 + s3 + s5;
  x1 = s1 - s4 - s6;
  x2 = s7;
  x3 = s2;
  s0 = x0 + x3;
  s1 = x1 + x3;
  s2 = x2;
  s3 = x0 + x1 - x3;
  T[0] = CV9_R2(s0, 14);
  T[1] = CV9_R2(s1, 14);
  T[2] = CV9_R2(s2, 14);
  T[3] = CV9_R2(s3, 14);
}

static inline void cats_vp9d_adst8(int32_t *T)
{
  int64_t S[8];
  cats_vp9d_adst_in_perm(T, 3);
  for (int i = 0; i < 4; i++) cats_vp9d_SB(S, T, 2 * i, 1 + 2 * i, 30 - 8 * i, 1);
  for (int i = 0; i < 4; i++) cats_vp9d_SH(T, S, i, 4 + i);
  for (int i = 0; i < 2; i++) cats_vp9d_SB(S, T, 4 + 3 * i, 5 + i, 24 - 16 * i, 1);
  for (int i = 0; i < 2; i++) cats_vp9d_SH(T, S, 4 + i, 6 + i);
  for (int i = 0; i < 2; i++) cats_vp9d_H(T, i, 2 + i, 0);
  for (int i = 0; i < 2; i++) cats_vp9d_B(T, 2 + 4 * i, 3 + 4 * i, 16, 1);
  cats_vp9d_adst_out_perm(T, 3);
  for (int i = 0; i < 4; i++) T[1 + 2 * i] = -T[1 + 2 * i];
}

static inline void cats_vp9d_adst16(int32_t *T)
{
  int64_t S[16];
  cats_vp9d_adst_in_perm(T, 4);
  for (int i = 0; i < 8; i++) cats_vp9d_SB(S, T, 2 * i, 1 + 2 * i, 31 - 4 * i, 1);
  for (int i = 0; i < 8; i++) cats_vp9d_SH(T, S, i, 8 + i);
  for (int i = 0; i < 4; i++) cats_vp9d_SB(S, T, 8 + 2 * i, 9 + 2 * i, 28 - 16 * i, 1);
  for (int i = 0; i < 4; i++) cats_vp9d_SH(T, S, 8 + i, 12 + i);
  for (int i = 0; i < 4; i++) cats_vp9d_H(T, i, 4 + i, 0);
  for (int i = 0; i < 2; i++)
    for (int j = 0; j < 2; j++) cats_vp9d_SB(S, T, 4 + 8 * i + 3 * j, 5 + 8 * i + j, 24 - 16 * j, 1);
  for (int i = 0; i < 2; i++)
    for (int j = 0; j < 2; j++) cats_vp9d_SH(T, S, 4 + 8 * j + i, 6 + 8 * j + i);
  for (int i = 0; i < 2; i++)
    for (int j = 0; j < 2; j++) cats_vp9d_H(T, 8 * j + i, 2 + 8 * j + i, 0);
  for (int i = 0; i < 2; i++)
    for (int j = 0; j < 2; j++) cats_vp9d_B(T, 2 + 4 * j + 8 * i, 3 + 4 * j + 8 * i, 48 + 64 * (i ^ j), 0);
  cats_vp9d_adst_out_perm(T, 4);
  for (int i = 0; i < 2; i++)
    for (int j = 0; j < 2; j++) T[1 + 12 * j + 2 * i] = -T[1 + 12 * j + 2 * i];
}

static inline void cats_vp9d_iadst(int32_t *T, int n)
{
  if (n == 2) cats_vp9d_adst4(T);
  else if (n == 3) cats_vp9d_adst8(T);
  else cats_vp9d_adst16(T);
}

static inline void cats_vp9d_iwht(int32_t *T, int shift)
{
  int32_t a = T[0] >> shift, c = T[1] >> shift, dd = T[2] >> shift, b = T[3] >> shift, e;
  a += c;
  dd -= b;
  e = (a - dd) >> 1;
  b = e - b;
  c = e - c;
  a -= b;
  dd += c;
  T[0] = a;
  T[1] = b;
  T[2] = c;
  T[3] = dd;
}

/* in-place 2D inverse transform of coef block (n0 x n0, row-major); result added by caller */
static inline void cats_vp9d_itx2d(cats_vp9d *d, int32_t *blk, int n, int tx_type, int eob_rows)
{
  int n0 = 1 << n;
  int32_t T[32];
  for (int i = 0; i < n0; i++) {
    int32_t *row = blk + i * n0;
    int nz = 0;
    if (i >= eob_rows) {
      continue;
    }
    for (int j = 0; j < n0; j++) {
      T[j] = row[j];
      nz |= row[j];
    }
    if (!nz) continue;
    if (d->lossless) cats_vp9d_iwht(T, 2);
    else if (tx_type == CV9_DCT_DCT || tx_type == CV9_ADST_DCT) cats_vp9d_idct(T, n, d->bd > 8);
    else cats_vp9d_iadst(T, n);
    for (int j = 0; j < n0; j++) row[j] = T[j];
  }
  for (int j = 0; j < n0; j++) {
    for (int i = 0; i < n0; i++) T[i] = blk[i * n0 + j];
    if (d->lossless) cats_vp9d_iwht(T, 0);
    else if (tx_type == CV9_DCT_DCT || tx_type == CV9_DCT_ADST) cats_vp9d_idct(T, n, d->bd > 8);
    else cats_vp9d_iadst(T, n);
    if (d->lossless)
      for (int i = 0; i < n0; i++) blk[i * n0 + j] = T[i];
    else {
      int sh = n + 2 < 6 ? n + 2 : 6;
      for (int i = 0; i < n0; i++) blk[i * n0 + j] = CV9_R2(T[i], sh);
    }
  }
}

/* ---------------- prediction ---------------- */
static inline void cats_vp9d_predict_intra(cats_vp9d *d, int plane, int x, int y, int have_left, int have_above, int not_right, int txsz, int mode)
{
  cats_vp9d_frame *f = d->cur;
  uint16_t *buf = f->p[plane];
  int stride = f->stride[plane];
  int ssx = plane ? d->ssx : 0, ssy = plane ? d->ssy : 0;
  int size = 4 << txsz, log2 = txsz + 2;
  int max_x = ((d->mi_cols * 8) >> ssx) - 1, max_y = ((d->mi_rows * 8) >> ssy) - 1;
  int base = 1 << (d->bd - 1), maxv = (1 << d->bd) - 1;
  int abuf[1 + 64 + 8], left[32];
  int *above = abuf + 1;
  int pred[32][32];
  uint16_t *dst = buf + (size_t)y * stride + x;
  if (!have_above) for (int i = 0; i < 2 * size; i++) above[i] = base - 1;
  else {
    const uint16_t *row = buf + (size_t)(y - 1) * stride;
    for (int i = 0; i < size; i++) above[i] = row[x + i < max_x ? x + i : max_x];
    if (not_right && txsz == 0) for (int i = size; i < 2 * size; i++) above[i] = row[x + i < max_x ? x + i : max_x];
    else for (int i = size; i < 2 * size; i++) above[i] = above[size - 1];
  }
  if (have_above && have_left) above[-1] = buf[(size_t)(y - 1) * stride + (x - 1 < max_x ? x - 1 : max_x)];
  else if (have_above) above[-1] = base + 1;
  else above[-1] = base - 1;
  for (int i = 0; i < size; i++) left[i] = have_left ? buf[(size_t)(y + i < max_y ? y + i : max_y) * stride + x - 1] : base + 1;
  switch (mode) {
  case CV9_V_PRED:
    for (int i = 0; i < size; i++) for (int j = 0; j < size; j++) pred[i][j] = above[j];
    break;
  case CV9_H_PRED:
    for (int i = 0; i < size; i++) for (int j = 0; j < size; j++) pred[i][j] = left[i];
    break;
  case CV9_D207_PRED:
    for (int j = 0; j < size; j++) pred[size - 1][j] = left[size - 1];
    for (int i = 0; i < size - 1; i++) pred[i][0] = (left[i] + left[i + 1] + 1) >> 1;
    for (int i = 0; i < size - 2; i++) pred[i][1] = (left[i] + 2 * left[i + 1] + left[i + 2] + 2) >> 2;
    pred[size - 2][1] = (left[size - 2] + 3 * left[size - 1] + 2) >> 2;
    for (int j = 2; j < size; j++)
      for (int i = size - 2; i >= 0; i--) pred[i][j] = pred[i + 1][j - 2];
    break;
  case CV9_D45_PRED:
    for (int i = 0; i < size; i++)
      for (int j = 0; j < size; j++)
        pred[i][j] = (i + j + 2 < size * 2) ? (above[i + j] + above[i + j + 1] * 2 + above[i + j + 2] + 2) >> 2 : above[2 * size - 1];
    break;
  case CV9_D63_PRED:
    for (int i = 0; i < size; i++)
      for (int j = 0; j < size; j++) {
        int i2 = i / 2;
        pred[i][j] = (i & 1) ? (above[i2 + j] + above[i2 + j + 1] * 2 + above[i2 + j + 2] + 2) >> 2 : (above[i2 + j] + above[i2 + j + 1] + 1) >> 1;
      }
    break;
  case CV9_D117_PRED:
    for (int j = 0; j < size; j++) pred[0][j] = (above[j - 1] + above[j] + 1) >> 1;
    pred[1][0] = (left[0] + 2 * above[-1] + above[0] + 2) >> 2;
    for (int j = 1; j < size; j++) pred[1][j] = (above[j - 2] + 2 * above[j - 1] + above[j] + 2) >> 2;
    pred[2][0] = (above[-1] + 2 * left[0] + left[1] + 2) >> 2;
    for (int i = 3; i < size; i++) pred[i][0] = (left[i - 3] + 2 * left[i - 2] + left[i - 1] + 2) >> 2;
    for (int i = 2; i < size; i++)
      for (int j = 1; j < size; j++) pred[i][j] = pred[i - 2][j - 1];
    break;
  case CV9_D135_PRED:
    pred[0][0] = (left[0] + 2 * above[-1] + above[0] + 2) >> 2;
    for (int j = 1; j < size; j++) pred[0][j] = (above[j - 2] + 2 * above[j - 1] + above[j] + 2) >> 2;
    pred[1][0] = (above[-1] + 2 * left[0] + left[1] + 2) >> 2;
    for (int i = 2; i < size; i++) pred[i][0] = (left[i - 2] + 2 * left[i - 1] + left[i] + 2) >> 2;
    for (int i = 1; i < size; i++)
      for (int j = 1; j < size; j++) pred[i][j] = pred[i - 1][j - 1];
    break;
  case CV9_D153_PRED:
    pred[0][0] = (left[0] + above[-1] + 1) >> 1;
    for (int i = 1; i < size; i++) pred[i][0] = (left[i - 1] + left[i] + 1) >> 1;
    pred[0][1] = (left[0] + 2 * above[-1] + above[0] + 2) >> 2;
    pred[1][1] = (above[-1] + 2 * left[0] + left[1] + 2) >> 2;
    for (int i = 2; i < size; i++) pred[i][1] = (left[i - 2] + 2 * left[i - 1] + left[i] + 2) >> 2;
    for (int j = 2; j < size; j++) pred[0][j] = (above[j - 3] + 2 * above[j - 2] + above[j - 1] + 2) >> 2;
    for (int i = 1; i < size; i++)
      for (int j = 2; j < size; j++) pred[i][j] = pred[i - 1][j - 2];
    break;
  case CV9_TM_PRED:
    for (int i = 0; i < size; i++)
      for (int j = 0; j < size; j++) {
        int v = above[j] + left[i] - above[-1];
        pred[i][j] = v < 0 ? 0 : v > maxv ? maxv : v;
      }
    break;
  default: {
    int sum = 0, avg;
    if (have_left && have_above) {
      for (int k = 0; k < size; k++) sum += left[k] + above[k];
      avg = (sum + size) >> (log2 + 1);
    } else if (have_left) {
      for (int k = 0; k < size; k++) sum += left[k];
      avg = (sum + (1 << (log2 - 1))) >> log2;
    } else if (have_above) {
      for (int k = 0; k < size; k++) sum += above[k];
      avg = (sum + (1 << (log2 - 1))) >> log2;
    } else avg = base;
    for (int i = 0; i < size; i++) for (int j = 0; j < size; j++) pred[i][j] = avg;
  }
  }
  for (int i = 0; i < size; i++) for (int j = 0; j < size; j++) dst[(size_t)i * stride + j] = (uint16_t)pred[i][j];
}

static inline int cats_vp9d_round_q2(int v) { return (v < 0 ? v - 1 : v + 1) / 2; }
static inline int cats_vp9d_round_q4(int v) { return (v < 0 ? v - 2 : v + 2) / 4; }

/* block inter prediction into out[h][w] */
static inline void cats_vp9d_block_inter(cats_vp9d *d, const cats_vp9d_frame *ref, int plane, int sx, int sy, int xstep, int ystep, int w, int h, uint16_t *out)
{
  int subx = plane ? d->ssx : 0, suby = plane ? d->ssy : 0;
  int last_x = ((ref->w + subx) >> subx) - 1, last_y = ((ref->h + suby) >> suby) - 1;
  int maxv = (1 << d->bd) - 1;
  const uint16_t *rp = ref->p[plane];
  int rs = ref->stride[plane];
  const int16_t(*filt)[8] = cats_vp9d_subpel_filters[d->cur_interp];
  int x0 = (sx >> 4) - 3;
  if (xstep == 16 && ystep == 16) {
    /* unscaled: one fractional phase per axis */
    int fx = sx & 15, fy = sy & 15, y0 = (sy >> 4) - 3;
    int rows = fy ? h + 7 : h, rfirst = fy ? 0 : 3;
    int inside = x0 >= 0 && x0 + w + 7 <= last_x + 1 && y0 + rfirst >= 0 && y0 + rfirst + rows - 1 <= last_y;
    if (!fx && !fy) {
      int bx = x0 + 3, by = y0 + 3;
      if (inside) {
        for (int r = 0; r < h; r++) memcpy(out + r * w, rp + (size_t)(by + r) * rs + bx, sizeof(uint16_t) * (size_t)w);
      } else {
        for (int r = 0; r < h; r++) {
          int ry = by + r;
          const uint16_t *row;
          ry = ry < 0 ? 0 : ry > last_y ? last_y : ry;
          row = rp + (size_t)ry * rs;
          for (int c = 0; c < w; c++) {
            int xx = bx + c;
            xx = xx < 0 ? 0 : xx > last_x ? last_x : xx;
            out[r * w + c] = row[xx];
          }
        }
      }
      return;
    }
    {
      int32_t *inter = d->inter_buf;
      const int16_t *kx = filt[fx], *ky = filt[fy];
      /* horizontal pass into inter[rows][64] */
      for (int r = 0; r < rows; r++) {
        int ry = y0 + rfirst + r;
        const uint16_t *row;
        int32_t *dst = inter + r * 64;
        ry = ry < 0 ? 0 : ry > last_y ? last_y : ry;
        row = rp + (size_t)ry * rs;
        if (!fx) {
          if (inside || (x0 + 3 >= 0 && x0 + 3 + w - 1 <= last_x)) for (int c = 0; c < w; c++) dst[c] = row[x0 + 3 + c];
          else for (int c = 0; c < w; c++) {
            int xx = x0 + 3 + c;
            dst[c] = row[xx < 0 ? 0 : xx > last_x ? last_x : xx];
          }
        } else if (x0 >= 0 && x0 + w + 7 <= last_x + 1) {
          const uint16_t *src = row + x0;
          for (int c = 0; c < w; c++) {
            int sum = kx[0] * src[c] + kx[1] * src[c + 1] + kx[2] * src[c + 2] + kx[3] * src[c + 3] + kx[4] * src[c + 4] + kx[5] * src[c + 5] +
                      kx[6] * src[c + 6] + kx[7] * src[c + 7];
            sum = (sum + 64) >> 7;
            dst[c] = sum < 0 ? 0 : sum > maxv ? maxv : sum;
          }
        } else {
          for (int c = 0; c < w; c++) {
            int sum = 0;
            for (int t = 0; t < 8; t++) {
              int xx = x0 + c + t;
              sum += kx[t] * row[xx < 0 ? 0 : xx > last_x ? last_x : xx];
            }
            sum = (sum + 64) >> 7;
            dst[c] = sum < 0 ? 0 : sum > maxv ? maxv : sum;
          }
        }
      }
      if (!fy) {
        for (int r = 0; r < h; r++)
          for (int c = 0; c < w; c++) out[r * w + c] = (uint16_t)inter[r * 64 + c];
      } else {
        for (int r = 0; r < h; r++) {
          const int32_t *col = inter + r * 64;
          for (int c = 0; c < w; c++) {
            int sum = ky[0] * col[c] + ky[1] * col[64 + c] + ky[2] * col[128 + c] + ky[3] * col[192 + c] + ky[4] * col[256 + c] + ky[5] * col[320 + c] +
                      ky[6] * col[384 + c] + ky[7] * col[448 + c];
            sum = (sum + 64) >> 7;
            out[r * w + c] = (uint16_t)(sum < 0 ? 0 : sum > maxv ? maxv : sum);
          }
        }
      }
      return;
    }
  }
  {
    int ih = (((h - 1) * ystep + 15) >> 4) + 8;
    int32_t *inter = d->inter_buf;
    if (ih > 160) ih = 160;
    for (int r = 0; r < ih; r++) {
      int ry = (sy >> 4) + r - 3;
      const uint16_t *row;
      ry = ry < 0 ? 0 : ry > last_y ? last_y : ry;
      row = rp + (size_t)ry * rs;
      for (int c = 0; c < w; c++) {
        int p = (sx & 15) + xstep * c, fx = p & 15, bx = x0 + (p >> 4);
        int s = 0;
        if (fx == 0) {
          int xx = bx + 3;
          xx = xx < 0 ? 0 : xx > last_x ? last_x : xx;
          inter[r * 64 + c] = row[xx];
        } else {
          const int16_t *k = filt[fx];
          if (bx >= 0 && bx + 7 <= last_x) {
            for (int t = 0; t < 8; t++) s += k[t] * row[bx + t];
          } else {
            for (int t = 0; t < 8; t++) {
              int xx = bx + t;
              xx = xx < 0 ? 0 : xx > last_x ? last_x : xx;
              s += k[t] * row[xx];
            }
          }
          s = (s + 64) >> 7;
          inter[r * 64 + c] = s < 0 ? 0 : s > maxv ? maxv : s;
        }
      }
    }
    for (int r = 0; r < h; r++) {
      int p = (sy & 15) + ystep * r, fy = p & 15, by = p >> 4;
      for (int c = 0; c < w; c++) {
        if (fy == 0) out[r * w + c] = (uint16_t)inter[(by + 3) * 64 + c];
        else {
          const int16_t *k = filt[fy];
          int s = 0;
          for (int t = 0; t < 8; t++) s += k[t] * inter[(by + t) * 64 + c];
          s = (s + 64) >> 7;
          out[r * w + c] = (uint16_t)(s < 0 ? 0 : s > maxv ? maxv : s);
        }
      }
    }
  }
}

static inline void cats_vp9d_predict_inter(cats_vp9d *d, int plane, int x, int y, int w, int h, int block_idx)
{
  int compound = d->ref_frame[1] > CV9_INTRA_FRAME;
  int ssx = plane ? d->ssx : 0, ssy = plane ? d->ssy : 0;
  for (int rl = 0; rl < 1 + compound; rl++) {
    cats_vp9d_mv mv, cm;
    const cats_vp9d_frame *ref = d->ref[d->ref_idx[d->ref_frame[rl] - 1]];
    int bh = cats_vp9d_num_8x8_blocks_high_lookup[d->mi_size], bw = cats_vp9d_num_8x8_blocks_wide_lookup[d->mi_size];
    int to_top, to_bot, to_left, to_right, spel_l, spel_r, spel_t, spel_b;
    int64_t xs, ys, base_x, base_y, frac_x, frac_y, dx, dy;
    int step_x, step_y, start_x, start_y;
    const cats_vp9d_mv *bm = d->block_mvs[rl];
    if (plane == 0 || d->mi_size >= CV9_BLOCK_8X8) mv = bm[block_idx];
    else if (!ssx && !ssy) mv = bm[block_idx];
    else if (!ssx && ssy) {
      mv.r = (int16_t)cats_vp9d_round_q2(bm[block_idx].r + bm[block_idx + 2].r);
      mv.c = (int16_t)cats_vp9d_round_q2(bm[block_idx].c + bm[block_idx + 2].c);
    } else if (ssx && !ssy) {
      mv.r = (int16_t)cats_vp9d_round_q2(bm[block_idx].r + bm[block_idx + 1].r);
      mv.c = (int16_t)cats_vp9d_round_q2(bm[block_idx].c + bm[block_idx + 1].c);
    } else {
      mv.r = (int16_t)cats_vp9d_round_q4(bm[0].r + bm[1].r + bm[2].r + bm[3].r);
      mv.c = (int16_t)cats_vp9d_round_q4(bm[0].c + bm[1].c + bm[2].c + bm[3].c);
    }
    to_top = -((d->mi_row * 8) * 16) >> ssy;
    to_bot = (((d->mi_rows - bh - d->mi_row) * 8) * 16) >> ssy;
    to_left = -((d->mi_col * 8) * 16) >> ssx;
    to_right = (((d->mi_cols - bw - d->mi_col) * 8) * 16) >> ssx;
    spel_l = (4 + ((bw * 8) >> ssx)) << 4;
    spel_r = spel_l - 16;
    spel_t = (4 + ((bh * 8) >> ssy)) << 4;
    spel_b = spel_t - 16;
    cm.r = (int16_t)cats_vp9d_clamp((2 * mv.r) >> ssy, to_top - spel_t, to_bot + spel_b);
    cm.c = (int16_t)cats_vp9d_clamp((2 * mv.c) >> ssx, to_left - spel_l, to_right + spel_r);
    xs = ((int64_t)ref->w << 14) / d->width;
    ys = ((int64_t)ref->h << 14) / d->height;
    base_x = ((int64_t)x * xs) >> 14;
    base_y = ((int64_t)y * ys) >> 14;
    frac_x = ((16 * (int64_t)(plane ? x << d->ssx : x) * xs) >> 14) & 15;
    frac_y = ((16 * (int64_t)(plane ? y << d->ssy : y) * ys) >> 14) & 15;
    dx = (((int64_t)cm.c * xs) >> 14) + frac_x;
    dy = (((int64_t)cm.r * ys) >> 14) + frac_y;
    step_x = (int)((16 * xs) >> 14);
    step_y = (int)((16 * ys) >> 14);
    start_x = (int)((base_x << 4) + dx);
    start_y = (int)((base_y << 4) + dy);
    cats_vp9d_block_inter(d, ref, plane, start_x, start_y, step_x, step_y, w, h, d->pred_tmp[rl]);
  }
  {
    cats_vp9d_frame *f = d->cur;
    uint16_t *dst = f->p[plane] + (size_t)y * f->stride[plane] + x;
    for (int i = 0; i < h; i++)
      for (int j = 0; j < w; j++) {
        int v = d->pred_tmp[0][i * w + j];
        if (compound) v = (v + d->pred_tmp[1][i * w + j] + 1) >> 1;
        dst[(size_t)i * f->stride[plane] + j] = (uint16_t)v;
      }
  }
}

/* ---------------- residual ---------------- */
static inline int cats_vp9d_plane_bsize(cats_vp9d *d, int bsize, int plane)
{
  return cats_vp9d_ss_size_lookup[bsize][plane ? d->ssx : 0][plane ? d->ssy : 0];
}

static inline int cats_vp9d_uv_tx_size(cats_vp9d *d)
{
  int t;
  if (d->mi_size < CV9_BLOCK_8X8) return CV9_TX_4X4;
  t = cats_vp9d_max_txsize_lookup[cats_vp9d_plane_bsize(d, d->mi_size, 1)];
  return d->tx_size < t ? d->tx_size : t;
}

static inline int cats_vp9d_tokens(cats_vp9d *d, int plane, int sx, int sy, int txsz, int block_idx, int *eob_out, const void **scan_out)
{
  int seg_eob = 16 << (txsz << 1);
  int ptype = plane > 0, c;
  int tx_type;
  const uint8_t *scan8 = NULL;
  const uint16_t *scan16 = NULL;
  int n = 4 << txsz;
  uint8_t *tc = d->token_cache;
  const uint8_t(*pr)[6][3];
  int ctx, dqd, band;
  cats_vp9d_probs *f = &d->fc;
  /* tx type + scan */
  if (plane > 0 || txsz == CV9_TX_32X32) tx_type = CV9_DCT_DCT;
  else if (txsz == CV9_TX_4X4) {
    if (d->lossless || d->is_inter) tx_type = CV9_DCT_DCT;
    else tx_type = cats_vp9d_mode2txfm_map[d->mi_size < CV9_BLOCK_8X8 ? d->sub_modes[block_idx] : d->ymode];
  } else tx_type = cats_vp9d_mode2txfm_map[d->ymode];
  d->tx_type = tx_type;
  switch (txsz) {
  case 0: scan8 = tx_type == CV9_ADST_DCT ? cats_vp9d_row_scan_4x4 : tx_type == CV9_DCT_ADST ? cats_vp9d_col_scan_4x4 : cats_vp9d_default_scan_4x4; break;
  case 1: scan8 = tx_type == CV9_ADST_DCT ? cats_vp9d_row_scan_8x8 : tx_type == CV9_DCT_ADST ? cats_vp9d_col_scan_8x8 : cats_vp9d_default_scan_8x8; break;
  case 2: scan8 = tx_type == CV9_ADST_DCT ? cats_vp9d_row_scan_16x16 : tx_type == CV9_DCT_ADST ? cats_vp9d_col_scan_16x16 : cats_vp9d_default_scan_16x16; break;
  default: scan16 = cats_vp9d_default_scan_32x32; break;
  }
  *scan_out = scan8 ? (const void *)scan8 : (const void *)scan16;
  /* initial context */
  {
    int ssx = plane ? d->ssx : 0, ssy = plane ? d->ssy : 0;
    int max_x = (2 * d->mi_cols) >> ssx, max_y = (2 * d->mi_rows) >> ssy;
    int x4 = sx >> 2, y4 = sy >> 2, above = 0, left = 0;
    for (int i = 0; i < (1 << txsz); i++) {
      if (x4 + i < max_x) above |= d->above_nz[plane][x4 + i];
      if (y4 + i < max_y) left |= d->left_nz[plane][y4 + i];
    }
    ctx = above + left;
  }
  pr = (const uint8_t(*)[6][3])f->coef[txsz][ptype][d->is_inter];
  dqd = txsz == CV9_TX_32X32 ? 2 : 1;
  (void)dqd;
  for (c = 0, band = 0; c < seg_eob;) {
    int pos, tok, check_eob = 1, val;
    const uint8_t *p;
    pos = scan8 ? scan8[c] : scan16[c];
    band = txsz == 0 ? cats_vp9d_coefband_4x4[c] : cats_vp9d_coefband_8x8plus[c];
    if (c > 0) {
      int i = pos / n, j = pos % n, a, a2, n0, n1;
      if (i > 0 && j > 0) {
        a = (i - 1) * n + j;
        a2 = i * n + j - 1;
        if (tx_type == CV9_DCT_ADST) n0 = n1 = a;
        else if (tx_type == CV9_ADST_DCT) n0 = n1 = a2;
        else { n0 = a; n1 = a2; }
      } else if (i > 0) n0 = n1 = (i - 1) * n + j;
      else n0 = n1 = i * n + j - 1;
      ctx = (1 + tc[n0] + tc[n1]) >> 1;
    }
    (void)check_eob;
    /* more_coefs is checked at the top of the loop; zero tokens continue below */
    p = f->coef[txsz][ptype][d->is_inter][band][ctx];
    if (!cats_vp9d_bd_read(&d->bd_, p[0])) {
      d->cnt.more_coefs[txsz][ptype][d->is_inter][band][ctx][0]++;
      break;
    }
    d->cnt.more_coefs[txsz][ptype][d->is_inter][band][ctx][1]++;
    for (;;) {
      /* read token at position c */
      const uint8_t *pp = f->coef[txsz][ptype][d->is_inter][band][ctx];
      if (!cats_vp9d_bd_read(&d->bd_, pp[1])) {
        d->cnt.token[txsz][ptype][d->is_inter][band][ctx][0]++;
        tc[pos] = 0;
        c++;
        if (c >= seg_eob) goto done;
        pos = scan8 ? scan8[c] : scan16[c];
        band = txsz == 0 ? cats_vp9d_coefband_4x4[c] : cats_vp9d_coefband_8x8plus[c];
        {
          int i = pos / n, j = pos % n, a, a2, n0, n1;
          if (i > 0 && j > 0) {
            a = (i - 1) * n + j;
            a2 = i * n + j - 1;
            if (tx_type == CV9_DCT_ADST) n0 = n1 = a;
            else if (tx_type == CV9_ADST_DCT) n0 = n1 = a2;
            else { n0 = a; n1 = a2; }
          } else if (i > 0) n0 = n1 = (i - 1) * n + j;
          else n0 = n1 = i * n + j - 1;
          ctx = (1 + tc[n0] + tc[n1]) >> 1;
        }
        continue;
      }
      if (!cats_vp9d_bd_read(&d->bd_, pp[2])) {
        tok = 1;
        d->cnt.token[txsz][ptype][d->is_inter][band][ctx][1]++;
      } else {
        int px = (pp[2] - 1) / 2;
        uint8_t par[8];
        d->cnt.token[txsz][ptype][d->is_inter][band][ctx][2]++;
        (void)px;
        memcpy(par, d->pareto[pp[2]], 8);
        if (!cats_vp9d_bd_read(&d->bd_, par[0])) {
          if (!cats_vp9d_bd_read(&d->bd_, par[1])) tok = 2;
          else tok = 3 + cats_vp9d_bd_read(&d->bd_, par[2]);
        } else if (!cats_vp9d_bd_read(&d->bd_, par[3])) {
          tok = 5 + cats_vp9d_bd_read(&d->bd_, par[4]);
        } else if (!cats_vp9d_bd_read(&d->bd_, par[5])) {
          tok = 7 + cats_vp9d_bd_read(&d->bd_, par[6]);
        } else tok = 9 + cats_vp9d_bd_read(&d->bd_, par[7]);
      }
      tc[pos] = cats_vp9d_energy_class[tok];
      /* coefficient value */
      if (tok < 5) val = tok;
      else {
        int cat = cats_vp9d_extra_bits[tok][0], ne = cats_vp9d_extra_bits[tok][1];
        val = cats_vp9d_extra_bits[tok][2];
        if (tok == CV9_DCT_VAL_CATEGORY6)
          for (int e = 0; e < d->bd - 8; e++) val += cats_vp9d_bd_read(&d->bd_, 255) << (5 + d->bd - e);
        for (int e = 0; e < ne; e++) val += cats_vp9d_bd_read(&d->bd_, cats_vp9d_cat_probs[cat][e]) << (ne - 1 - e);
      }
      {
        int64_t q = (int64_t)val * d->dq_cur[c == 0 ? 0 : 1];
        if (txsz == CV9_TX_32X32) q /= 2;
        if (cats_vp9d_bd_read(&d->bd_, 128)) q = -q;
        d->coefs[pos] = (int32_t)q;
      }
      c++;
      break;
    }
  }
done:
  *eob_out = c;
  return c > 0;
}

static inline void cats_vp9d_reconstruct(cats_vp9d *d, int plane, int x, int y, int txsz, int eob, const void *scan)
{
  cats_vp9d_frame *f = d->cur;
  int n = txsz + 2, n0 = 1 << n, maxv = (1 << d->bd) - 1, stride = f->stride[plane];
  uint16_t *dst = f->p[plane] + (size_t)y * stride + x;
  if (eob == 1 && !d->lossless && d->tx_type == CV9_DCT_DCT) {
    /* DC only: every row/column stage reduces to a single multiply by cos(pi/4) */
    int sh = n + 2 < 6 ? n + 2 : 6;
    int dc = CV9_R2(CV9_R2((int64_t)d->coefs[0] * 11585, 14) * (int64_t)11585, 14);
    dc = CV9_R2(dc, sh);
    d->coefs[0] = 0;
    for (int i = 0; i < n0; i++) {
      uint16_t *row = dst + (size_t)i * stride;
      for (int j = 0; j < n0; j++) {
        int v = row[j] + dc;
        row[j] = (uint16_t)(v < 0 ? 0 : v > maxv ? maxv : v);
      }
    }
    return;
  }
  {
    int maxrow = 0;
    if (txsz < 3) {
      const uint8_t *sc = (const uint8_t *)scan;
      for (int k = 0; k < eob; k++) if ((sc[k] >> n) > maxrow) maxrow = sc[k] >> n;
    } else {
      const uint16_t *sc = (const uint16_t *)scan;
      for (int k = 0; k < eob; k++) if ((sc[k] >> n) > maxrow) maxrow = sc[k] >> n;
    }
    cats_vp9d_itx2d(d, d->coefs, n, d->tx_type, maxrow + 1);
  }
  for (int i = 0; i < n0; i++) {
    uint16_t *row = dst + (size_t)i * stride;
    const int32_t *c = d->coefs + i * n0;
    for (int j = 0; j < n0; j++) {
      int v = row[j] + c[j];
      row[j] = (uint16_t)(v < 0 ? 0 : v > maxv ? maxv : v);
    }
  }
  memset(d->coefs, 0, sizeof(int32_t) * (size_t)n0 * n0);
}

/* ---------------- block / partition / tile ---------------- */
static inline void cats_vp9d_residual(cats_vp9d *d)
{
  int bsize = d->mi_size < CV9_BLOCK_8X8 ? CV9_BLOCK_8X8 : d->mi_size;
  d->cur_interp = d->interp;
  for (int plane = 0; plane < 3; plane++) {
    int txsz = plane > 0 ? cats_vp9d_uv_tx_size(d) : d->tx_size;
    int step = 1 << txsz;
    int plane_sz = cats_vp9d_plane_bsize(d, bsize, plane);
    int w4 = cats_vp9d_num_4x4_blocks_wide_lookup[plane_sz], h4 = cats_vp9d_num_4x4_blocks_high_lookup[plane_sz];
    int ssx = plane > 0 ? d->ssx : 0, ssy = plane > 0 ? d->ssy : 0;
    int base_x = (d->mi_col * 8) >> ssx, base_y = (d->mi_row * 8) >> ssy;
    int max_x = (d->mi_cols * 8) >> ssx, max_y = (d->mi_rows * 8) >> ssy;
    int block_idx = 0;
    d->dq_cur[0] = d->dq[d->seg_id][plane > 0][0];
    d->dq_cur[1] = d->dq[d->seg_id][plane > 0][1];
    if (d->is_inter) {
      if (d->mi_size < CV9_BLOCK_8X8) {
        for (int y = 0; y < h4; y++)
          for (int x = 0; x < w4; x++) cats_vp9d_predict_inter(d, plane, base_x + 4 * x, base_y + 4 * y, 4, 4, y * w4 + x);
      } else cats_vp9d_predict_inter(d, plane, base_x, base_y, w4 * 4, h4 * 4, 0);
    }
    for (int y = 0; y < h4; y += step)
      for (int x = 0; x < w4; x += step) {
        int sx = base_x + 4 * x, sy = base_y + 4 * y, nonzero = 0;
        if (sx < max_x && sy < max_y) {
          if (!d->is_inter) {
            int mode = plane > 0 ? d->uvmode : (d->mi_size >= CV9_BLOCK_8X8 ? d->ymode : d->sub_modes[block_idx]);
            cats_vp9d_predict_intra(d, plane, sx, sy, d->avail_l || x > 0, d->avail_u || y > 0, (x + step) < w4, txsz, mode);
          }
          if (!d->skip) {
            int eob = 0;
            const void *scan = NULL;
            nonzero = cats_vp9d_tokens(d, plane, sx, sy, txsz, block_idx, &eob, &scan);
            d->eob_total += nonzero;
            if (eob > 0) cats_vp9d_reconstruct(d, plane, sx, sy, txsz, eob, scan);
          }
        }
        for (int i = 0; i < step; i++) {
          d->above_nz[plane][(sx >> 2) + i] = (uint8_t)nonzero;
          d->left_nz[plane][(sy >> 2) + i] = (uint8_t)nonzero;
        }
        block_idx++;
      }
  }
}

static inline void cats_vp9d_decode_block(cats_vp9d *d, int r, int c, int subsize)
{
  cats_vp9d_mi m;
  int bh, bw;
  d->mi_row = r;
  d->mi_col = c;
  d->mi_size = subsize;
  d->avail_u = r > 0;
  d->avail_l = c > d->mi_col_start;
  d->interp = 0;
  if (d->frame_is_intra) cats_vp9d_intra_frame_mode_info(d);
  else cats_vp9d_inter_frame_mode_info(d);
  d->eob_total = 0;
  cats_vp9d_residual(d);
  if (d->is_inter && subsize >= CV9_BLOCK_8X8 && d->eob_total == 0) d->skip = 1;
  memset(&m, 0, sizeof m);
  m.size = (uint8_t)subsize;
  m.skip = (uint8_t)d->skip;
  m.tx = (uint8_t)d->tx_size;
  m.ymode = (uint8_t)d->ymode;
  m.seg = (uint8_t)d->seg_id;
  m.is_inter = (uint8_t)d->is_inter;
  m.ref[0] = d->ref_frame[0];
  m.ref[1] = d->ref_frame[1];
  if (d->is_inter) {
    m.interp = (uint8_t)d->interp;
    memcpy(m.mv, d->block_mvs, sizeof m.mv);
  } else memcpy(m.sub, d->sub_modes, 4);
  bh = cats_vp9d_num_8x8_blocks_high_lookup[subsize];
  bw = cats_vp9d_num_8x8_blocks_wide_lookup[subsize];
  for (int y = 0; y < bh && r + y < d->mi_rows; y++)
    for (int x = 0; x < bw && c + x < d->mi_cols; x++) {
      *cats_vp9d_mi_at(d, r + y, c + x) = m;
      d->seg_ids[(size_t)(r + y) * d->mi_cols + c + x] = (uint8_t)d->seg_id;
    }
}

static inline void cats_vp9d_decode_partition(cats_vp9d *d, int r, int c, int bsize)
{
  int num8 = cats_vp9d_num_8x8_blocks_wide_lookup[bsize], half = num8 >> 1;
  int has_rows, has_cols, partition, subsize, ctx;
  const uint8_t *probs;
  if (r >= d->mi_rows || c >= d->mi_cols) return;
  has_rows = (r + half) < d->mi_rows;
  has_cols = (c + half) < d->mi_cols;
  {
    int above = 0, left = 0, bsl = cats_vp9d_mi_width_log2_lookup[bsize], boff = 3 - bsl;
    for (int i = 0; i < num8; i++) {
      above |= d->above_part[c + i];
      left |= d->left_part[r + i];
    }
    above = (above & (1 << boff)) > 0;
    left = (left & (1 << boff)) > 0;
    ctx = bsl * 4 + left * 2 + above;
  }
  probs = d->frame_is_intra ? cats_vp9d_kf_partition_probs[ctx] : d->fc.partition[ctx];
  if (has_rows && has_cols) partition = cats_vp9d_bd_tree(&d->bd_, cats_vp9d_t_partition, probs);
  else if (has_cols) partition = cats_vp9d_bd_read(&d->bd_, probs[1]) ? CV9_PARTITION_SPLIT : CV9_PARTITION_HORZ;
  else if (has_rows) partition = cats_vp9d_bd_read(&d->bd_, probs[2]) ? CV9_PARTITION_SPLIT : CV9_PARTITION_VERT;
  else partition = CV9_PARTITION_SPLIT;
  d->cnt.partition[ctx][partition]++;
  subsize = cats_vp9d_subsize_lookup[partition][bsize];
  if (subsize < CV9_BLOCK_8X8 || partition == CV9_PARTITION_NONE) cats_vp9d_decode_block(d, r, c, subsize);
  else if (partition == CV9_PARTITION_HORZ) {
    cats_vp9d_decode_block(d, r, c, subsize);
    if (has_rows) cats_vp9d_decode_block(d, r + half, c, subsize);
  } else if (partition == CV9_PARTITION_VERT) {
    cats_vp9d_decode_block(d, r, c, subsize);
    if (has_cols) cats_vp9d_decode_block(d, r, c + half, subsize);
  } else {
    cats_vp9d_decode_partition(d, r, c, subsize);
    cats_vp9d_decode_partition(d, r, c + half, subsize);
    cats_vp9d_decode_partition(d, r + half, c, subsize);
    cats_vp9d_decode_partition(d, r + half, c + half, subsize);
  }
  if (bsize == CV9_BLOCK_8X8 || partition != CV9_PARTITION_SPLIT)
    for (int i = 0; i < num8; i++) {
      d->above_part[c + i] = (uint8_t)(15 >> cats_vp9d_b_width_log2_lookup[subsize]);
      d->left_part[r + i] = (uint8_t)(15 >> cats_vp9d_b_height_log2_lookup[subsize]);
    }
}

static inline int cats_vp9d_tile_offset(int tile, int mis, int log2)
{
  int sbs = (mis + 7) >> 3;
  int off = ((tile * sbs) >> log2) << 3;
  return off < mis ? off : mis;
}

static inline int cats_vp9d_decode_tiles(cats_vp9d *d, const uint8_t *data, size_t sz)
{
  int tcols = 1 << d->tile_cols_log2, trows = 1 << d->tile_rows_log2;
  for (int i = 0; i < 3; i++) memset(d->above_nz[i], 0, (size_t)d->ctx_cols_alloc);
  memset(d->above_part, 0, (size_t)d->ctx_cols_alloc);
  memset(d->above_segpred, 0, (size_t)d->ctx_cols_alloc);
  for (int tr = 0; tr < trows; tr++)
    for (int tc = 0; tc < tcols; tc++) {
      int last = tr == trows - 1 && tc == tcols - 1;
      size_t tsz;
      if (last) tsz = sz;
      else {
        if (sz < 4) return -1;
        tsz = ((size_t)data[0] << 24) | ((size_t)data[1] << 16) | ((size_t)data[2] << 8) | data[3];
        data += 4;
        sz -= 4;
        if (tsz > sz) return -1;
      }
      d->mi_row_start = cats_vp9d_tile_offset(tr, d->mi_rows, d->tile_rows_log2);
      d->mi_row_end = cats_vp9d_tile_offset(tr + 1, d->mi_rows, d->tile_rows_log2);
      d->mi_col_start = cats_vp9d_tile_offset(tc, d->mi_cols, d->tile_cols_log2);
      d->mi_col_end = cats_vp9d_tile_offset(tc + 1, d->mi_cols, d->tile_cols_log2);
      if (cats_vp9d_bd_init(&d->bd_, data, tsz)) return -1;
      for (int r = d->mi_row_start; r < d->mi_row_end; r += 8) {
        for (int i = 0; i < 3; i++) memset(d->left_nz[i], 0, (size_t)d->ctx_rows_alloc);
        memset(d->left_part, 0, (size_t)d->ctx_rows_alloc);
        memset(d->left_segpred, 0, (size_t)d->ctx_rows_alloc);
        for (int c = d->mi_col_start; c < d->mi_col_end; c += 8) cats_vp9d_decode_partition(d, r, c, CV9_BLOCK_64X64);
      }
      data += tsz;
      sz -= tsz;
    }
  return 0;
}

/* ---------------- loop filter ---------------- */
static inline void cats_vp9d_lf_frame_init(cats_vp9d *d)
{
  int nshift = d->lf_level >> 5;
  for (int lvl = 0; lvl < 64; lvl++) {
    int shift = d->lf_sharp > 4 ? 2 : d->lf_sharp > 0 ? 1 : 0, limit;
    if (d->lf_sharp > 0) limit = cats_vp9d_clamp(lvl >> shift, 1, 9 - d->lf_sharp);
    else limit = (lvl >> shift) > 1 ? (lvl >> shift) : 1;
    d->lf_limit[lvl] = (uint8_t)limit;
    d->lf_blimit[lvl] = (uint8_t)(2 * (lvl + 2) + limit);
    d->lf_thresh[lvl] = (uint8_t)(lvl >> 4);
  }
  for (int seg = 0; seg < 8; seg++) {
    int lvl_seg = d->lf_level;
    if (d->seg_enabled && d->feat_en[seg][1]) {
      lvl_seg = d->seg_abs ? d->feat_data[seg][1] : d->feat_data[seg][1] + d->lf_level;
      lvl_seg = cats_vp9d_clamp(lvl_seg, 0, 63);
    }
    if (!d->lf_delta_enabled) {
      for (int ref = 0; ref < 4; ref++)
        for (int mode = 0; mode < 2; mode++) d->lvl_lookup[seg][ref][mode] = (uint8_t)lvl_seg;
    } else {
      int scale = 1 << nshift;
      d->lvl_lookup[seg][0][0] = d->lvl_lookup[seg][0][1] = (uint8_t)cats_vp9d_clamp(lvl_seg + d->lf_ref_deltas[0] * scale, 0, 63);
      for (int ref = 1; ref < 4; ref++)
        for (int mode = 0; mode < 2; mode++)
          d->lvl_lookup[seg][ref][mode] = (uint8_t)cats_vp9d_clamp(lvl_seg + d->lf_ref_deltas[ref] * scale + d->lf_mode_deltas[mode] * scale, 0, 63);
    }
  }
}

static inline int cats_vp9d_iabs(int v) { return v < 0 ? -v : v; }

/* One edge sample set (q points at the first sample after the edge, st steps across it). */
static inline void cats_vp9d_lf_sample(int bd, uint16_t *q, ptrdiff_t st, int filter_size, int limit, int blimit, int thresh)
{
  int bdsh = bd - 8;
  int q0 = q[0], q1 = q[st], q2 = q[2 * st], q3 = q[3 * st];
  int p0 = q[-st], p1 = q[-2 * st], p2 = q[-3 * st], p3 = q[-4 * st];
  int thr_bd = thresh << bdsh, lim_bd = limit << bdsh, blim_bd = blimit << bdsh, one = 1 << bdsh;
  int ap1p0 = cats_vp9d_iabs(p1 - p0), aq1q0 = cats_vp9d_iabs(q1 - q0);
  int hev, flat = 0;
  if (cats_vp9d_iabs(p3 - p2) > lim_bd || cats_vp9d_iabs(p2 - p1) > lim_bd || ap1p0 > lim_bd || aq1q0 > lim_bd || cats_vp9d_iabs(q2 - q1) > lim_bd ||
      cats_vp9d_iabs(q3 - q2) > lim_bd || cats_vp9d_iabs(p0 - q0) * 2 + cats_vp9d_iabs(p1 - q1) / 2 > blim_bd)
    return;
  hev = ap1p0 > thr_bd || aq1q0 > thr_bd;
  if (filter_size >= CV9_TX_8X8)
    flat = ap1p0 <= one && aq1q0 <= one && cats_vp9d_iabs(p2 - p0) <= one && cats_vp9d_iabs(q2 - q0) <= one && cats_vp9d_iabs(p3 - p0) <= one &&
           cats_vp9d_iabs(q3 - q0) <= one;
  if (!flat) {
    int lo = -(1 << (bd - 1)), hi = (1 << (bd - 1)) - 1, off = 0x80 << bdsh;
    int ps1 = p1 - off, ps0 = p0 - off, qs0 = q0 - off, qs1 = q1 - off, filter, f1, f2;
#define CV9_C4(v) cats_vp9d_clamp((v), lo, hi)
    filter = hev ? CV9_C4(ps1 - qs1) : 0;
    filter = CV9_C4(filter + 3 * (qs0 - ps0));
    f1 = CV9_C4(filter + 4) >> 3;
    f2 = CV9_C4(filter + 3) >> 3;
    q[0] = (uint16_t)(CV9_C4(qs0 - f1) + off);
    q[-st] = (uint16_t)(CV9_C4(ps0 + f2) + off);
    if (!hev) {
      filter = (f1 + 1) >> 1;
      q[st] = (uint16_t)(CV9_C4(qs1 - filter) + off);
      q[-2 * st] = (uint16_t)(CV9_C4(ps1 + filter) + off);
    }
#undef CV9_C4
    return;
  }
  if (filter_size >= CV9_TX_16X16) {
    int m = 0;
    for (int k = 4; k < 8 && !m; k++) m |= cats_vp9d_iabs(q[-(k + 1) * st] - p0) > one || cats_vp9d_iabs(q[k * st] - q0) > one;
    if (!m) {
      /* 15-tap wide filter via a sliding window: out[i] = (a[i] + sum_{j=-7..7} a[clamp(i+j,-8,7)] + 8) >> 4 */
      int a[16], out[14], sum = 0;
      for (int i = -8; i < 8; i++) a[i + 8] = q[i * st];
      /* window for i = -7 covers clamp(-14..0): index -8 (clamped) and -7..0 */
      for (int j = -7; j <= 7; j++) {
        int idx = -7 + j;
        idx = idx < -8 ? -8 : idx > 7 ? 7 : idx;
        sum += a[idx + 8];
      }
      for (int i = -7; i <= 6; i++) {
        out[i + 7] = (sum + a[i + 8] + 8) >> 4;
        {
          int drop = i - 7, add = i + 8;
          drop = drop < -8 ? -8 : drop;
          add = add > 7 ? 7 : add;
          sum += a[add + 8] - a[drop + 8];
        }
      }
      for (int i = -7; i <= 6; i++) q[i * st] = (uint16_t)out[i + 7];
      return;
    }
  }
  /* 7-tap filter: out[i] = (a[i] + sum_{j=-3..3} a[clamp(i+j,-4,3)] + 4) >> 3 */
  {
    int a0 = p3, a1 = p2, a2 = p1, a3 = p0, a4 = q0, a5 = q1, a6 = q2, a7 = q3;
    q[-3 * st] = (uint16_t)((a0 + a0 + a0 + 2 * a1 + a2 + a3 + a4 + 4) >> 3);
    q[-2 * st] = (uint16_t)((a0 + a0 + a1 + 2 * a2 + a3 + a4 + a5 + 4) >> 3);
    q[-st] = (uint16_t)((a0 + a1 + a2 + 2 * a3 + a4 + a5 + a6 + 4) >> 3);
    q[0] = (uint16_t)((a1 + a2 + a3 + 2 * a4 + a5 + a6 + a7 + 4) >> 3);
    q[st] = (uint16_t)((a2 + a3 + a4 + 2 * a5 + a6 + a7 + a7 + 4) >> 3);
    q[2 * st] = (uint16_t)((a3 + a4 + a5 + 2 * a6 + a7 + a7 + a7 + 4) >> 3);
  }
}

static inline void cats_vp9d_loop_filter(cats_vp9d *d)
{
  cats_vp9d_frame *f = d->cur;
  cats_vp9d_lf_frame_init(d);
  for (int row = 0; row < d->mi_rows; row += 8)
    for (int col = 0; col < d->mi_cols; col += 8)
      for (int plane = 0; plane < 3; plane++)
        for (int pass = 0; pass < 2; pass++) {
          int subx = plane ? d->ssx : 0, suby = plane ? d->ssy : 0;
          int dx = pass == 0, dy = pass == 1;
          int sub = pass == 0 ? subx : suby;
          int edge_len = pass == 0 ? 64 >> suby : 64 >> subx;
          int stride = f->stride[plane];
          int step = pass == 0 ? 1 : stride;
          (void)dx;
          (void)dy;
          int ulen = 8 >> (pass == 0 ? suby : subx);
          ptrdiff_t along = pass == 0 ? stride : 1;
          for (int edge = 0; edge < (16 >> sub); edge++)
            for (int i = 0; i < edge_len; i += ulen) {
              int x, y, loop_col, loop_row, msize, txsz, sbsize, skip, intra, block_edge, tx_edge, is32, on, apply, fsize, base_size;
              int lvl, limit, blimit, thresh, shift;
              cats_vp9d_mi *m;
              if (pass == 0) {
                x = col * 8 + edge * (4 << subx);
                y = row * 8 + (i << suby);
              } else {
                x = col * 8 + (i << subx);
                y = row * 8 + edge * (4 << suby);
              }
              if (x >= 8 * d->mi_cols || y >= 8 * d->mi_rows) continue;
              if (pass == 0 && x == 0) continue;
              if (pass == 1 && y == 0) continue;
              loop_col = ((x >> 3) >> subx) << subx;
              loop_row = ((y >> 3) >> suby) << suby;
              m = cats_vp9d_mi_at(d, loop_row, loop_col);
              msize = m->size;
              txsz = m->tx;
              if (plane > 0) {
                if (msize < CV9_BLOCK_8X8) txsz = CV9_TX_4X4;
                else {
                  int t = cats_vp9d_max_txsize_lookup[cats_vp9d_ss_size_lookup[msize][d->ssx][d->ssy]];
                  txsz = txsz < t ? txsz : t;
                }
              }
              sbsize = sub == 0 ? msize : (msize > CV9_BLOCK_16X16 ? msize : CV9_BLOCK_16X16);
              skip = m->skip;
              intra = m->ref[0] <= CV9_INTRA_FRAME;
              if (pass == 0) block_edge = (x & (8 * cats_vp9d_num_8x8_blocks_wide_lookup[sbsize] - 1)) == 0;
              else block_edge = (y & (8 * cats_vp9d_num_8x8_blocks_high_lookup[sbsize] - 1)) == 0;
              if (pass == 1 && subx == 1 && (d->mi_cols & 1) && (edge & 1) && (x + 8) >= d->mi_cols * 8) tx_edge = 0;
              else tx_edge = (edge & ((1 << txsz) - 1)) == 0;
              is32 = (edge & 7) == 0;
              on = 1;
              apply = block_edge || (tx_edge && intra) || (tx_edge && !skip);
              (void)on;
              if (!apply) continue;
              base_size = (txsz == CV9_TX_4X4 && is32) ? CV9_TX_8X8 : (txsz < CV9_TX_16X16 ? txsz : CV9_TX_16X16);
              fsize = base_size;
              if (pass == 0 && subx == 1 && base_size == CV9_TX_16X16 && (x >> 3) == d->mi_cols - 1) fsize = CV9_TX_8X8;
              else if (pass == 1 && suby == 1 && base_size == CV9_TX_16X16 && (y >> 3) == d->mi_rows - 1) fsize = CV9_TX_8X8;
              {
                int mode = m->ymode, mt = (mode == CV9_NEARESTMV || mode == CV9_NEARMV || mode == CV9_NEWMV) ? 1 : 0;
                lvl = d->lvl_lookup[m->seg][m->ref[0] < 0 ? 0 : m->ref[0]][mt];
              }
              if (!lvl) continue;
              (void)shift;
              limit = d->lf_limit[lvl];
              blimit = d->lf_blimit[lvl];
              thresh = d->lf_thresh[lvl];
              {
                uint16_t *q = f->p[plane] + (size_t)(y >> suby) * stride + (x >> subx);
                for (int k = 0; k < ulen; k++, q += along) cats_vp9d_lf_sample(d->bd, q, step, fsize, limit, blimit, thresh);
              }
            }
        }
}

/* ---------------- frame driver ---------------- */
static inline cats_vp9d *cats_vp9d_create(void)
{
  cats_vp9d *d = (cats_vp9d *)calloc(1, sizeof *d);
  if (!d) return NULL;
  for (int p = 1; p < 256; p++)
    for (int k = 0; k < 8; k++) {
      int x = (p - 1) / 2;
      d->pareto[p][k] = (p & 1) ? cats_vp9d_pareto_table[x][k]
                                : (uint8_t)((cats_vp9d_pareto_table[x][k] + cats_vp9d_pareto_table[x + 1][k]) >> 1);
    }
  return d;
}

static inline void cats_vp9d_free(cats_vp9d *d)
{
  if (!d) return;
  for (int i = 0; i < 8; i++) cats_vp9d_frame_unref(&d->ref[i]);
  cats_vp9d_frame_unref(&d->cur);
  cats_vp9d_free_arrays(d);
  free(d);
}

static inline int cats_vp9d_decode_frame(cats_vp9d *d, const uint8_t *data, size_t n)
{
  size_t hb = 0;
  int rc;
  cats_vp9d_frame *nf;
  rc = cats_vp9d_parse_uncompressed(d, data, n, &hb);
  if (rc < 0) return -3;
  if (rc == 1) return 0; /* show existing */
  if (d->header_size == 0 || hb + d->header_size > n) return -3;
  if (!d->frame_is_intra) {
    int ok = 0;
    for (int i = 0; i < 3; i++) {
      cats_vp9d_frame *r = d->ref[d->ref_idx[i]];
      if (!r) return -3;
      if (r->bd != d->bd || r->ssx != d->ssx || r->ssy != d->ssy) return -3;
      if (2 * d->width >= r->w && 2 * d->height >= r->h && d->width <= 16 * r->w && d->height <= 16 * r->h) ok = 1;
    }
    if (!ok) return -3;
  }
  if (!d->have_saved) return -3;
  nf = cats_vp9d_frame_new(d->width, d->height, d->ssx, d->ssy, d->bd);
  if (!nf) return -5;
  cats_vp9d_frame_unref(&d->cur);
  d->cur = nf;
  d->fc = d->saved[d->ctx_idx];
  memset(&d->cnt, 0, sizeof d->cnt);
  if (cats_vp9d_parse_compressed(d, data + hb, d->header_size)) return -3;
  /* dequant tables */
  for (int seg = 0; seg < 8; seg++) {
    int q = d->base_q;
    if (d->seg_enabled && d->feat_en[seg][0]) {
      q = d->feat_data[seg][0];
      if (!d->seg_abs) q += d->base_q;
      q = cats_vp9d_clamp(q, 0, 255);
    }
    {
      int bi = (d->bd - 8) >> 1;
      d->dq[seg][0][0] = cats_vp9d_dc_qlookup[bi][cats_vp9d_clamp(q + d->dq_ydc, 0, 255)];
      d->dq[seg][0][1] = cats_vp9d_ac_qlookup[bi][cats_vp9d_clamp(q, 0, 255)];
      d->dq[seg][1][0] = cats_vp9d_dc_qlookup[bi][cats_vp9d_clamp(q + d->dq_uvdc, 0, 255)];
      d->dq[seg][1][1] = cats_vp9d_ac_qlookup[bi][cats_vp9d_clamp(q + d->dq_uvac, 0, 255)];
    }
  }
  memset(d->mi, 0, sizeof(cats_vp9d_mi) * (size_t)d->mi_cols * d->mi_rows);
  if (cats_vp9d_decode_tiles(d, data + hb + d->header_size, n - hb - d->header_size)) return -3;
  if (d->lf_level) cats_vp9d_loop_filter(d);
  /* refresh probs */
  if (!d->err_res && !d->parallel) {
    cats_vp9d_probs *s = &d->saved[d->ctx_idx];
    cats_vp9d_probs keep = d->fc;
    d->fc = *s;
    memcpy(d->fc.tx, keep.tx, sizeof keep.tx);
    memcpy(d->fc.skip, keep.skip, sizeof keep.skip);
    cats_vp9d_adapt_coef(d);
    if (!d->frame_is_intra) {
      memcpy(d->fc.tx, s->tx, sizeof s->tx);
      memcpy(d->fc.skip, s->skip, sizeof s->skip);
      cats_vp9d_adapt_noncoef(d);
    }
  }
  if (d->refresh_ctx) d->saved[d->ctx_idx] = d->fc;
  /* segmentation map */
  if (d->seg_enabled && d->seg_update_map) memcpy(d->prev_seg_ids, d->seg_ids, (size_t)d->mi_cols * d->mi_rows);
  /* reference update */
  for (int i = 0; i < 8; i++)
    if ((d->refresh_flags >> i) & 1) {
      cats_vp9d_frame_unref(&d->ref[i]);
      d->ref[i] = d->cur;
      d->cur->refs++;
    }
  {
    size_t cells = (size_t)d->mi_cols * d->mi_rows;
    for (size_t i = 0; i < cells; i++)
      for (int j = 0; j < 2; j++) {
        d->prev_ref[i * 2 + j] = d->mi[i].ref[j];
        d->prev_mv[i * 2 + j] = d->mi[i].mv[j][3];
      }
  }
  d->last_show_frame = d->show_frame;
  d->out = d->show_frame ? d->cur : NULL;
  return 0;
}

/* Decodes a packet (possibly a superframe). On success d->out is the last shown frame (or NULL). */
static inline int cats_vp9d_decode(cats_vp9d *d, const uint8_t *data, size_t n)
{
  size_t sizes[8], total = 0;
  int frames = 0;
  d->out = NULL;
  if (!n) return -3;
  {
    uint8_t marker = data[n - 1];
    if ((marker & 0xe0) == 0xc0) {
      int cnt = (marker & 7) + 1, mag = ((marker >> 3) & 3) + 1;
      size_t idx = 2 + (size_t)mag * cnt;
      if (n >= idx && data[n - idx] == marker) {
        const uint8_t *x = data + n - idx + 1;
        for (int i = 0; i < cnt; i++) {
          size_t s = 0;
          for (int j = 0; j < mag; j++) s |= (size_t)*x++ << (j * 8);
          sizes[i] = s;
          total += s;
        }
        if (total + idx > n) return -3;
        frames = cnt;
      }
    }
  }
  if (!frames) {
    int rc = cats_vp9d_decode_frame(d, data, n);
    return rc;
  }
  {
    cats_vp9d_frame *last_out = NULL;
    size_t off = 0;
    for (int i = 0; i < frames; i++) {
      int rc;
      if (!sizes[i]) continue;
      rc = cats_vp9d_decode_frame(d, data + off, sizes[i]);
      if (rc) return rc;
      if (d->out) last_out = d->out;
      off += sizes[i];
    }
    d->out = last_out;
  }
  return 0;
}

#if defined(__GNUC__) && !defined(__clang__) && !defined(CATS_NO_OPT_PRAGMA)
#pragma GCC pop_options
#endif

/* Animation decoder: VP8L and lossy VP8(+ALPH) frames with blend and dispose,
 * composited to full canvases. max_rgba_bytes=0 defaults to 256 MiB.
 * Returns -3 for unsupported syntax, -4 for output size cap. */
static inline void cats_webp_anim_free_v1736(cats_webp_anim_result_v1736 *r)
{
  if (r) {
    free(r->rgba);
    free(r->duration_ms);
    memset(r, 0, sizeof(*r));
  }
}
static inline int cats_webp_decode_animation_v1736(const uint8_t *src, size_t bytes, size_t max_rgba_bytes, cats_webp_anim_result_v1736 *out)
{
  if (!src || !out || bytes < 44u || memcmp(src, "RIFF", 4) || cats_webp_read32(src + 4) != (uint64_t)bytes - 8u || memcmp(src + 8, "WEBPVP8X", 8) || cats_webp_read32(src + 16) != 10u)return -1;
  if (src[20] & 0xc1u || src[21] || src[22] || src[23])return -1;
  if (!(src[20] & 2u))return -3;
  cats_webp_anim_result_v1736 result;
  memset(&result, 0, sizeof(result));
  result.width = 1u+cats_webp_anim_read24_v1736(src + 24);
  result.height = 1u+cats_webp_anim_read24_v1736(src + 27);
  result.has_alpha = (src[20] >> 4) & 1u;
  if (!cats_webp_anim_dims_v1736(result.width, result.height))return -1;
  size_t framebytes = (size_t)result.width * result.height * 4u, count = 0;
  unsigned anim = 0, actual_alpha = 0;
  if (!max_rgba_bytes)max_rgba_bytes = 256u * 1024u * 1024u;
  /* Validate and count frames before allocating expanded output. */
  for (size_t off = 30; off < bytes;) {
    if (bytes - off < 8u)return -1;
    const uint8_t *d = src + off;
    size_t n = cats_webp_read32(d + 4);
    if (n > bytes - off - 8u || (n & 1u) > bytes - off - 8u-n)return -1;
    if (!memcmp(d, "ANIM", 4)) {
      if (anim || count || n != 6u)return -1;
      anim = 1;
      result.background_rgba[0] = d[10];
      result.background_rgba[1] = d[9];
      result.background_rgba[2] = d[8];
      result.background_rgba[3] = d[11];
      result.loop = (unsigned)d[12] | ((unsigned)d[13] << 8);
    } else if (!memcmp(d, "ANMF", 4)) {
      if (!anim || n < 30u || d[23] & 0xfcu)return -1;
      if (memcmp(d + 24, "VP8L", 4) && memcmp(d + 24, "VP8 ", 4) && memcmp(d + 24, "ALPH", 4))return -3;
      unsigned x = 2u * cats_webp_anim_read24_v1736(d + 8), y = 2u * cats_webp_anim_read24_v1736(d + 11), w = 1u+cats_webp_anim_read24_v1736(d + 14), h = 1u+cats_webp_anim_read24_v1736(d + 17);
      if (w > result.width || h > result.height || x > result.width - w || y > result.height - h)return -1;
      if (++count > max_rgba_bytes / framebytes || count > SIZE_MAX / sizeof(unsigned))return -4;
    } else if (!memcmp(d, "VP8 ", 4) || !memcmp(d, "VP8L", 4) || !memcmp(d, "ALPH", 4) || !memcmp(d, "VP8X", 4))return -3;
    off += 8u+n + (n & 1u);
  }
  (void)actual_alpha;
  if (!anim || !count)return -1;
  result.frames = count;
  result.rgba_bytes = count * framebytes;
  result.rgba = (uint8_t*)malloc(result.rgba_bytes);
  result.duration_ms = (unsigned*)malloc(count * sizeof(unsigned));
  if (!result.rgba || !result.duration_ms) {
    cats_webp_anim_free_v1736(&result);
    return -2;
  }
  size_t i = 0;
  int rc = -2;
  uint8_t *prev = (uint8_t*)malloc(framebytes);
  if (!prev) {
    cats_webp_anim_free_v1736(&result);
    return -2;
  }
  for (size_t off = 30; off < bytes;) {
    const uint8_t *d = src + off;
    size_t n = cats_webp_read32(d + 4);
    if (!memcmp(d, "ANMF", 4)) {
      unsigned x = 2u * cats_webp_anim_read24_v1736(d + 8), y = 2u * cats_webp_anim_read24_v1736(d + 11), w = 1u+cats_webp_anim_read24_v1736(d + 14), h = 1u+cats_webp_anim_read24_v1736(d + 17);
      int wrap = !memcmp(d + 24, "ALPH", 4);
      size_t stillbytes = 12u + (wrap ? 18u : 0u) + n - 16u;
      uint8_t *still = (uint8_t*)malloc(stillbytes),*crop = NULL;
      size_t cropbytes = 0;
      cats_webp_info info;
      if (!still)goto fail;
      memcpy(still, "RIFF", 4);
      cats_webp_le32(still + 4, (uint32_t)(stillbytes - 8u));
      memcpy(still + 8, "WEBP", 4);
      if (wrap) {
        memcpy(still + 12, "VP8X", 4);
        cats_webp_le32(still + 16, 10u);
        memset(still + 20, 0, 10);
        still[20] = 16u;
        cats_webp_anim_le24_v1736(still + 24, w - 1u);
        cats_webp_anim_le24_v1736(still + 27, h - 1u);
      }
      memcpy(still + 12 + (wrap ? 18 : 0), d + 24, n - 16u);
      if (!memcmp(d + 24, "VP8L", 4)) {
        rc = cats_webp_decode(still, stillbytes, &crop, &cropbytes, &info);
      } else {
        unsigned lw = 0, lh = 0;
        int la = 0;
        rc = cats_webp_lossy_decode(still, stillbytes, &crop, &lw, &lh, &la);
        info.width = lw;
        info.height = lh;
        cropbytes = (size_t)lw * lh * 4u;
      }
      free(still);
      if (rc || info.width != w || info.height != h || cropbytes != (size_t)w * h * 4u) {
        free(crop);
        if (!rc)rc = -1;
        goto fail;
      }
      uint8_t *canvas = result.rgba + i * framebytes;
      if (i)memcpy(canvas, prev, framebytes);
      else memset(canvas, 0, framebytes);
      for (unsigned yy = 0; yy < h; yy++) {
        uint8_t *dst = canvas + 4u * ((size_t)(y + yy) * result.width + x);
        const uint8_t *srcp = crop + (size_t)yy * w * 4u;
        if (d[23] & 2u)memcpy(dst, srcp, (size_t)w * 4u);
        else for (unsigned xx = 0; xx < w; xx++, dst += 4, srcp += 4) {
          unsigned sa = srcp[3];
          if (sa == 255u)memcpy(dst, srcp, 4);
          else if (sa) {
            unsigned df = ((unsigned)dst[3] * (256u - sa)) >> 8, ba = sa + df;
            uint64_t scale = ((uint64_t)1 << 24) / ba;
            for (int ch = 0; ch < 3; ch++)dst[ch] = (uint8_t)((((uint64_t)srcp[ch] * sa + (uint64_t)dst[ch] * df) * scale) >> 24);
            dst[3] = (uint8_t)ba;
          }
        }
      }
      memcpy(prev, canvas, framebytes);
      if (d[23] & 1u)for (unsigned yy = 0; yy < h; yy++)memset(prev + 4u * ((size_t)(y + yy) * result.width + x), 0, (size_t)w * 4u);
      free(crop);
      result.duration_ms[i++] = cats_webp_anim_read24_v1736(d + 20);
      rc = -2;
    }
    off += 8u+n + (n & 1u);
  }
  free(prev);
  *out = result;
  return 0;
fail: free(prev);
  cats_webp_anim_free_v1736(&result);
  return rc;
}

#ifdef __cplusplus
}
#endif
#endif

/* ==== cats common API (begin) ==== */

/* ---- common cats API (identical in every cats_*.h; defined once) ---- */
#ifndef CATS_COMMON_API_V1
#define CATS_COMMON_API_V1
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
enum {
  CATS_OK = 0,
  CATS_ERR_ARG = -1,
  CATS_ERR_FORMAT = -2,      /* input is not this format */
  CATS_ERR_DECODE = -3,      /* corrupt or unsupported stream */
  CATS_ERR_ENCODE = -4,
  CATS_ERR_NOMEM = -5,
  CATS_ERR_UNSUPPORTED = -6  /* this codec has no encoder/decoder */
};
/* RGBA, 8 bits per channel, row-major, no padding. pixels are malloc'd. */
typedef struct cats_image {
  unsigned width, height;
  uint8_t *rgba;
} cats_image;
/* Interleaved signed PCM. bits = significant bits per sample (8..32). */
typedef struct cats_audio {
  size_t frames;
  unsigned channels, sample_rate, bits;
  int32_t *pcm;
} cats_audio;
/* Encoder options; 0 selects the codec default. NULL is accepted. */
typedef struct cats_options {
  int quality;   /* image: JPEG 1-100; audio: Vorbis 0-10 */
  int bitrate;   /* audio, bits per second (MP3) */
} cats_options;
static inline void cats_free(void *p)
{
  free(p);
}
static inline void cats_image_free(cats_image *im)
{
  if (im) {
    free(im->rgba);
    memset(im, 0, sizeof *im);
  }
}
static inline void cats_audio_free(cats_audio *au)
{
  if (au) {
    free(au->pcm);
    memset(au, 0, sizeof *au);
  }
}
static inline int cats__image_alloc(cats_image *im, unsigned w, unsigned h)
{
  memset(im, 0, sizeof *im);
  if (!w || !h || w > 65535u || h > 65535u) {
    return CATS_ERR_FORMAT;
  }
  im->rgba = (uint8_t *)calloc((size_t)w * h, 4);
  if (!im->rgba) {
    return CATS_ERR_NOMEM;
  }
  im->width = w;
  im->height = h;
  return CATS_OK;
}
/* expand 1..4 channel samples to RGBA */
static inline void cats__expand_rgba(cats_image *im, const uint8_t *src, unsigned ch)
{
  size_t i, n = (size_t)im->width * im->height;
  for (i = 0; i < n; i++) {
    uint8_t *d = im->rgba + i * 4;
    const uint8_t *s = src + i * ch;
    if (ch < 3) {
      d[0] = d[1] = d[2] = s[0];
      d[3] = ch == 2 ? s[1] : 255;
    } else {
      d[0] = s[0];
      d[1] = s[1];
      d[2] = s[2];
      d[3] = ch == 4 ? s[3] : 255;
    }
  }
}
static inline int cats__has_alpha(const cats_image *im)
{
  size_t i, n = (size_t)im->width * im->height;
  for (i = 0; i < n; i++) {
    if (im->rgba[i * 4 + 3] != 255) {
      return 1;
    }
  }
  return 0;
}
static inline uint8_t *cats__pack_rgb(const cats_image *im)
{
  size_t i, n = (size_t)im->width * im->height;
  uint8_t *o = (uint8_t *)malloc(n * 3 + 1);
  if (!o) {
    return NULL;
  }
  for (i = 0; i < n; i++) {
    o[i * 3] = im->rgba[i * 4];
    o[i * 3 + 1] = im->rgba[i * 4 + 1];
    o[i * 3 + 2] = im->rgba[i * 4 + 2];
  }
  return o;
}
typedef struct cats__buf {
  uint8_t *b;
  size_t n, cap;
} cats__buf;
static inline int cats__buf_sink(void *u, const uint8_t *p, size_t n)
{
  cats__buf *o = (cats__buf *)u;
  if (o->n + n > o->cap) {
    size_t c = o->cap ? o->cap : 4096;
    uint8_t *t;
    while (c < o->n + n) {
      c *= 2;
    }
    t = (uint8_t *)realloc(o->b, c);
    if (!t) {
      return -1;
    }
    o->b = t;
    o->cap = c;
  }
  memcpy(o->b + o->n, p, n);
  o->n += n;
  return 0;
}
/* interleaved int32 (any bit depth) -> malloc'd int16 */
static inline int16_t *cats__audio_s16(const cats_audio *a)
{
  size_t i, n = a->frames * a->channels;
  int16_t *o = (int16_t *)malloc(n * sizeof *o + 2);
  if (!o) {
    return NULL;
  }
  for (i = 0; i < n; i++) {
    int32_t v = a->pcm[i];
    if (a->bits > 16) {
      v = (int32_t)(((int64_t)v + (1LL << (a->bits - 17))) >> (a->bits - 16));
      if (v > 32767) {
        v = 32767;
      }
    } else if (a->bits < 16) {
      v *= 1 << (16 - a->bits);
    }
    o[i] = (int16_t)v;
  }
  return o;
}
/* malloc'd int16 -> cats_audio (takes a copy) */
static inline int cats__audio_from_s16(cats_audio *a, const int16_t *p, size_t frames, unsigned ch, unsigned rate)
{
  size_t i, n = frames * ch;
  memset(a, 0, sizeof *a);
  a->pcm = (int32_t *)malloc(n * sizeof(int32_t) + 4);
  if (!a->pcm) {
    return CATS_ERR_NOMEM;
  }
  for (i = 0; i < n; i++) {
    a->pcm[i] = p[i];
  }
  a->frames = frames;
  a->channels = ch;
  a->sample_rate = rate;
  a->bits = 16;
  return CATS_OK;
}
#endif /* CATS_COMMON_API_V1 */

/* ---- common video API (identical in every video header; defined once) ---- */
#ifndef CATS_COMMON_VIDEO_API_V1
#define CATS_COMMON_VIDEO_API_V1
/* frames of RGBA8, back to back: rgba = frames * width * height * 4 bytes (malloc) */
typedef struct {
  uint32_t width, height;
  uint32_t fps_num, fps_den;
  size_t frames;
  uint8_t *rgba;
} cats_video;
static inline void cats_video_free(cats_video *v)
{
  if (v) {
    free(v->rgba);
    memset(v, 0, sizeof *v);
  }
}
/* RGBA8 -> planar I420 (BT.601, limited range); chroma planes are rounded up for odd sizes */
static inline void cats__rgba_to_i420(const uint8_t *rgba, uint32_t w, uint32_t h, uint8_t *yuv)
{
  uint32_t x, y, cw = (w + 1) / 2, ch = (h + 1) / 2;
  uint8_t *py = yuv, *pu = yuv + (size_t)w * h, *pv = pu + (size_t)cw * ch;
  for (y = 0; y < h; y++) {
    for (x = 0; x < w; x++) {
      const uint8_t *p = rgba + ((size_t)y * w + x) * 4;
      py[(size_t)y * w + x] = (uint8_t)(16 + ((66 * p[0] + 129 * p[1] + 25 * p[2] + 128) >> 8));
    }
  }
  for (y = 0; y < ch; y++) {
    for (x = 0; x < cw; x++) {
      int r = 0, g = 0, b = 0, n = 0, dy, dx;
      for (dy = 0; dy < 2; dy++) {
        for (dx = 0; dx < 2; dx++) {
          uint32_t sx = x * 2 + dx, sy = y * 2 + dy;
          if (sx < w && sy < h) {
            const uint8_t *p = rgba + ((size_t)sy * w + sx) * 4;
            r += p[0];
            g += p[1];
            b += p[2];
            n++;
          }
        }
      }
      r /= n;
      g /= n;
      b /= n;
      pu[(size_t)y * cw + x] = (uint8_t)(128 + ((-38 * r - 74 * g + 112 * b + 128) >> 8));
      pv[(size_t)y * cw + x] = (uint8_t)(128 + ((112 * r - 94 * g - 18 * b + 128) >> 8));
    }
  }
}
/* planar Y,U,V (8-bit, chroma subsampled by hs x vs) -> RGBA8, BT.601 limited range */
static inline void cats__planar_to_rgba(const uint8_t *yuv, uint32_t w, uint32_t h, unsigned hs, unsigned vs, uint8_t *rgba)
{
  uint32_t x, y, cw = (w + hs - 1) / hs, ch = (h + vs - 1) / vs;
  const uint8_t *py = yuv, *pu = yuv + (size_t)w * h, *pv = pu + (size_t)cw * ch;
  for (y = 0; y < h; y++) {
    for (x = 0; x < w; x++) {
      size_t c = (size_t)(y / vs) * cw + x / hs;
      int Y = py[(size_t)y * w + x] - 16, U = pu[c] - 128, V = pv[c] - 128, r, g, b;
      uint8_t *o = rgba + ((size_t)y * w + x) * 4;
      if (Y < 0) {
        Y = 0;
      }
      r = (298 * Y + 409 * V + 128) >> 8;
      g = (298 * Y - 100 * U - 208 * V + 128) >> 8;
      b = (298 * Y + 516 * U + 128) >> 8;
      o[0] = (uint8_t)(r < 0 ? 0 : r > 255 ? 255 : r);
      o[1] = (uint8_t)(g < 0 ? 0 : g > 255 ? 255 : g);
      o[2] = (uint8_t)(b < 0 ? 0 : b > 255 ? 255 : b);
      o[3] = 255;
    }
  }
}
#endif
#ifndef CATS_VPX_API_V1
#define CATS_VPX_API_V1

/* VP8 in IVF, encode only. opt->quality 1-100 (default 75). */
static inline int cats_vpx_video_encode(const cats_video *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats_vpx_config c;
  cats_vpx_stats st;
  size_t i, fb, yb;
  uint8_t *yuv;
  int quality, rc;
  if (!in || !in->rgba || !out || !out_n || !in->width || !in->height || !in->frames) {
    return CATS_ERR_ARG;
  }
  quality = opt && opt->quality > 0 ? opt->quality : 75;
  if (quality > 100) {
    quality = 100;
  }
  memset(&c, 0, sizeof c);
  c.width = in->width;
  c.height = in->height;
  c.quant_index = (unsigned)((100 - quality) * 127 / 100);
  fb = (size_t)in->width * in->height * 4;
  yb = cats_vpx_frame_samples(c.width, c.height);
  yuv = (uint8_t *)malloc(yb * in->frames + 16);
  if (!yuv) {
    return CATS_ERR_NOMEM;
  }
  for (i = 0; i < in->frames; i++) {
    cats__rgba_to_i420(in->rgba + i * fb, in->width, in->height, yuv + i * yb);
  }
  rc = cats_vpx_encode_vp8_ivf(yuv, yb * in->frames, in->frames, &c, in->fps_num ? in->fps_num : 30, in->fps_den ? in->fps_den : 1, out, out_n, &st);
  free(yuv);
  return rc ? CATS_ERR_ENCODE : CATS_OK;
}

/* ---- VP8 / VP9 video decode (IVF and WebM/Matroska input) ---- */
typedef struct {
  const uint8_t *p;
  size_t n;
  int64_t pts;
} cats_vpx__pkt;

typedef struct {
  cats_vpx__pkt *v;
  size_t n, cap;
  int codec; /* 8 = VP8, 9 = VP9 */
  uint32_t fps_num, fps_den;
} cats_vpx__pkts;

static inline int cats_vpx__pkts_add(cats_vpx__pkts *k, const uint8_t *p, size_t n, int64_t pts)
{
  if (k->n == k->cap) {
    size_t nc = k->cap ? k->cap * 2 : 64;
    cats_vpx__pkt *nv = (cats_vpx__pkt *)realloc(k->v, nc * sizeof *nv);
    if (!nv) return -1;
    k->v = nv;
    k->cap = nc;
  }
  k->v[k->n].p = p;
  k->v[k->n].n = n;
  k->v[k->n].pts = pts;
  k->n++;
  return 0;
}

static inline int cats_vpx__ebml_vint(const uint8_t *p, size_t n, size_t *len, uint64_t *val, int keep_marker)
{
  int l = 1;
  uint8_t m = 0x80;
  uint64_t v;
  if (!n) return -1;
  while (l <= 8 && !(p[0] & m)) {
    l++;
    m >>= 1;
  }
  if (l > 8 || (size_t)l > n) return -1;
  v = keep_marker ? p[0] : (uint64_t)(p[0] & (m - 1));
  for (int i = 1; i < l; i++) v = (v << 8) | p[i];
  *len = (size_t)l;
  *val = v;
  return 0;
}

static inline int cats_vpx__mkv_walk(const uint8_t *p, size_t n, cats_vpx__pkts *k, int64_t cluster_tc, int depth)
{
  size_t pos = 0;
  while (pos < n) {
    size_t il, sl;
    uint64_t id, size;
    size_t body, end;
    if (cats_vpx__ebml_vint(p + pos, n - pos, &il, &id, 1)) return -1;
    if (cats_vpx__ebml_vint(p + pos + il, n - pos - il, &sl, &size, 0)) return -1;
    body = pos + il + sl;
    if (size == ((1ull << (7 * sl)) - 1) || body + size > n) end = n;
    else end = body + (size_t)size;
    if (id == 0x18538067u || id == 0x1F43B675u || id == 0xA0u || id == 0x1654AE6Bu || id == 0xAEu) {
      if (depth > 6) return -1;
      if (id == 0x1F43B675u) cluster_tc = 0;
      if (cats_vpx__mkv_walk(p + body, end - body, k, cluster_tc, depth + 1)) return -1;
    } else if (id == 0xE7u) {
      uint64_t v = 0;
      for (size_t i = body; i < end; i++) v = (v << 8) | p[i];
      cluster_tc = (int64_t)v;
    } else if (id == 0x86u) {
      if (end - body >= 5 && !memcmp(p + body, "V_VP8", 5)) k->codec = 8;
      else if (end - body >= 5 && !memcmp(p + body, "V_VP9", 5)) k->codec = 9;
    } else if (id == 0xA3u || id == 0xA1u) {
      size_t tl;
      uint64_t tr;
      if (cats_vpx__ebml_vint(p + body, end - body, &tl, &tr, 0) == 0 && end - body >= tl + 3) {
        int16_t rel = (int16_t)(((unsigned)p[body + tl] << 8) | p[body + tl + 1]);
        uint8_t flags = p[body + tl + 2];
        if (!(flags & 0x06)) { /* no lacing */
          if (cats_vpx__pkts_add(k, p + body + tl + 3, end - body - tl - 3, cluster_tc + rel)) return -1;
        }
      }
    }
    pos = end;
  }
  return 0;
}

static inline int cats_vpx__collect_packets(const uint8_t *src, size_t n, cats_vpx__pkts *k)
{
  memset(k, 0, sizeof *k);
  k->fps_num = 30;
  k->fps_den = 1;
  if (n >= 32 && !memcmp(src, "DKIF", 4)) {
    size_t hl = (size_t)src[6] | ((size_t)src[7] << 8), pos;
    uint32_t den = (uint32_t)src[16] | ((uint32_t)src[17] << 8) | ((uint32_t)src[18] << 16) | ((uint32_t)src[19] << 24);
    uint32_t num = (uint32_t)src[20] | ((uint32_t)src[21] << 8) | ((uint32_t)src[22] << 16) | ((uint32_t)src[23] << 24);
    if (!memcmp(src + 8, "VP80", 4)) k->codec = 8;
    else if (!memcmp(src + 8, "VP90", 4)) k->codec = 9;
    else return CATS_ERR_FORMAT;
    if (den && num) {
      k->fps_num = den;
      k->fps_den = num;
    }
    pos = hl < 32 ? 32 : hl;
    while (pos + 12 <= n) {
      size_t fs = (size_t)src[pos] | ((size_t)src[pos + 1] << 8) | ((size_t)src[pos + 2] << 16) | ((size_t)src[pos + 3] << 24);
      if (fs > n - pos - 12) break;
      if (cats_vpx__pkts_add(k, src + pos + 12, fs, 0)) return CATS_ERR_NOMEM;
      pos += 12 + fs;
    }
    return k->n ? CATS_OK : CATS_ERR_DECODE;
  }
  if (n >= 4 && src[0] == 0x1A && src[1] == 0x45 && src[2] == 0xDF && src[3] == 0xA3) {
    if (cats_vpx__mkv_walk(src, n, k, 0, 0)) {
      free(k->v);
      return CATS_ERR_DECODE;
    }
    if (k->codec != 8 && k->codec != 9) {
      free(k->v);
      return CATS_ERR_FORMAT;
    }
    if (k->n >= 2 && k->v[1].pts > k->v[0].pts) {
      k->fps_num = 1000;
      k->fps_den = (uint32_t)(k->v[1].pts - k->v[0].pts);
    }
    return k->n ? CATS_OK : CATS_ERR_DECODE;
  }
  return CATS_ERR_FORMAT;
}

static inline void cats_vpx__resample_nn(const uint8_t *s, unsigned sw, unsigned sh, uint8_t *d, unsigned dw, unsigned dh)
{
  for (unsigned y = 0; y < dh; y++)
    for (unsigned x = 0; x < dw; x++)
      memcpy(d + ((size_t)y * dw + x) * 4, s + ((size_t)(y * sh / dh) * sw + x * sw / dw) * 4, 4);
}

static inline int cats_vpx_video_decode(const uint8_t *src, size_t n, cats_video *out)
{
  cats_vpx__pkts k;
  cats_vp8d *d8 = NULL;
  cats_vp9d *d9 = NULL;
  uint8_t *frames = NULL, *yuv = NULL, *tmp = NULL;
  size_t nframes = 0, cap = 0;
  unsigned W = 0, H = 0;
  int rc;
  if (out) memset(out, 0, sizeof *out);
  if (!src || !out) return CATS_ERR_ARG;
  rc = cats_vpx__collect_packets(src, n, &k);
  if (rc) return rc;
  if (k.codec == 8) d8 = cats_vp8d_create();
  else d9 = cats_vp9d_create();
  if (!d8 && !d9) {
    free(k.v);
    return CATS_ERR_NOMEM;
  }
  rc = CATS_OK;
  for (size_t i = 0; i < k.n && rc == CATS_OK; i++) {
    unsigned w, h, cw, ch;
    int shown = 0;
    if (d8) {
      if (cats_vp8d_decode(d8, k.v[i].p, k.v[i].n)) {
        if (nframes) continue; /* tolerate a damaged tail */
        rc = CATS_ERR_DECODE;
        break;
      }
      shown = d8->show_frame;
      w = d8->width;
      h = d8->height;
    } else {
      if (cats_vp9d_decode(d9, k.v[i].p, k.v[i].n)) {
        if (nframes) continue;
        rc = CATS_ERR_DECODE;
        break;
      }
      shown = d9->out != NULL;
      w = shown ? (unsigned)d9->out->w : 0;
      h = shown ? (unsigned)d9->out->h : 0;
    }
    if (!shown || !w || !h) continue;
    cw = (w + 1) / 2;
    ch = (h + 1) / 2;
    free(yuv);
    yuv = (uint8_t *)malloc((size_t)w * h + 2 * (size_t)cw * ch + 16);
    if (!yuv) {
      rc = CATS_ERR_NOMEM;
      break;
    }
    for (int pl = 0; pl < 3; pl++) {
      unsigned pw = pl ? cw : w, ph = pl ? ch : h;
      uint8_t *dst = yuv + (pl == 0 ? 0 : pl == 1 ? (size_t)w * h : (size_t)w * h + (size_t)cw * ch);
      for (unsigned y = 0; y < ph; y++) {
        if (d8) memcpy(dst + (size_t)y * pw, d8->fr[0]->plane[pl] + (size_t)y * d8->fr[0]->stride[pl], pw);
        else {
          const cats_vp9d_frame *f = d9->out;
          int sh = f->bd - 8;
          for (unsigned x = 0; x < pw; x++) {
            unsigned xx = x, yy = y;
            dst[(size_t)y * pw + x] = (uint8_t)(f->p[pl][(size_t)yy * f->stride[pl] + xx] >> sh);
          }
        }
      }
    }
    if (d9 && (d9->out->ssx != 1 || d9->out->ssy != 1)) {
      /* average chroma down to 4:2:0 */
      const cats_vp9d_frame *f = d9->out;
      int sh = f->bd - 8;
      for (int pl = 1; pl < 3; pl++) {
        uint8_t *dst = yuv + (pl == 1 ? (size_t)w * h : (size_t)w * h + (size_t)cw * ch);
        for (unsigned y = 0; y < ch; y++)
          for (unsigned x = 0; x < cw; x++) {
            unsigned sxs = f->ssx ? 1 : 2, sys = f->ssy ? 1 : 2, acc = 0, cnt = 0;
            for (unsigned dy = 0; dy < sys; dy++)
              for (unsigned dx = 0; dx < sxs; dx++) {
                unsigned xx = f->ssx ? x : x * 2 + dx, yy = f->ssy ? y : y * 2 + dy;
                unsigned pw = f->ssx ? cw : w, ph = f->ssy ? ch : h;
                if (xx >= pw) xx = pw - 1;
                if (yy >= ph) yy = ph - 1;
                acc += f->p[pl][(size_t)yy * f->stride[pl] + xx] >> sh;
                cnt++;
              }
            dst[(size_t)y * cw + x] = (uint8_t)((acc + cnt / 2) / cnt);
          }
      }
    }
    if (!W) {
      W = w;
      H = h;
    }
    if (nframes == cap) {
      size_t nc = cap ? cap * 2 : 16;
      uint8_t *nb = (uint8_t *)realloc(frames, nc * (size_t)W * H * 4);
      if (!nb) {
        rc = CATS_ERR_NOMEM;
        break;
      }
      frames = nb;
      cap = nc;
    }
    if (w == W && h == H) cats__planar_to_rgba(yuv, w, h, 2, 2, frames + nframes * (size_t)W * H * 4);
    else {
      tmp = (uint8_t *)realloc(tmp, (size_t)w * h * 4);
      if (!tmp) {
        rc = CATS_ERR_NOMEM;
        break;
      }
      cats__planar_to_rgba(yuv, w, h, 2, 2, tmp);
      cats_vpx__resample_nn(tmp, w, h, frames + nframes * (size_t)W * H * 4, W, H);
    }
    nframes++;
  }
  cats_vp8d_free(d8);
  cats_vp9d_free(d9);
  free(yuv);
  free(tmp);
  if (rc == CATS_OK && !nframes) rc = CATS_ERR_DECODE;
  if (rc != CATS_OK) {
    free(frames);
    free(k.v);
    return rc;
  }
  out->width = W;
  out->height = H;
  out->fps_num = k.fps_num;
  out->fps_den = k.fps_den;
  out->frames = nframes;
  out->rgba = frames;
  free(k.v);
  return CATS_OK;
}

/* ---- Streaming VP8/VP9 decode (WebM/Matroska or IVF, local files) ----
 * Incremental counterpart of cats_vpx_video_decode: only the packet table is built at open and frames are
 * decoded on demand (O(1) memory), restarting at the previous keyframe for backward/far seeks.
 *   cats_vpxs *v = cats_vpxs_open(file, n);          // NULL if there is no VP8/VP9 track
 *   cats_vpxs_get(v, display_frame, rgba);           // RGBA, width*height*4
 * Only the video track is read (audio blocks of the container are ignored). */
typedef struct {
  const uint8_t *p;
  size_t n;
  uint8_t key, shown;
} cats_vpxs__pkt;

typedef struct {
  cats_vpxs__pkt *pk;
  uint32_t *base;               /* base[k]: display index of the first frame shown at or after packet k */
  size_t count, cap;
  size_t frames;                /* shown frames */
  int codec;                    /* 8 = VP8, 9 = VP9 */
  int64_t vtrack, cur_track;    /* Matroska video track number (-1 unknown) */
  int64_t pts0, pts1;
  unsigned width, height;
  uint32_t fps_num, fps_den;
  cats_vp8d *d8;
  cats_vp9d *d9;
  size_t next;                  /* next packet to decode */
  int64_t have;                 /* display index of the frame held by the decoder, -1 none */
  uint8_t *yuv, *tmp;
} cats_vpxs;

static inline void cats_vpxs_close(cats_vpxs *v)
{
  if (!v) return;
  cats_vp8d_free(v->d8);
  cats_vp9d_free(v->d9);
  free(v->pk); free(v->base); free(v->yuv); free(v->tmp);
  free(v);
}

static inline uint64_t cats_vpxs_frames(const cats_vpxs *v) { return v->frames; }

static inline int cats_vpxs__add(cats_vpxs *v, const uint8_t *p, size_t n, int64_t pts)
{
  if (!n) return 0;
  if (v->count == v->cap) {
    size_t nc = v->cap ? v->cap * 2 : 256;
    cats_vpxs__pkt *np = (cats_vpxs__pkt *)realloc(v->pk, nc * sizeof *np);
    if (!np) return -1;
    v->pk = np;
    v->cap = nc;
  }
  cats_vpxs__pkt *k = &v->pk[v->count++];
  k->p = p; k->n = n;
  if (v->codec == 8) {          /* frame tag: bit0 = !key, bit4 = show_frame */
    k->key = !(p[0] & 1);
    k->shown = (p[0] >> 4) & 1;
  } else {                      /* VP9 uncompressed header (first frame of the packet) */
    unsigned b = p[0];
    unsigned prof = ((b >> 5) & 1) | (((b >> 4) & 1) << 1);
    unsigned q = prof == 3 ? 5 : 4;               /* bit index (from the MSB) of show_existing_frame */
    k->shown = 1;
    k->key = !((b >> (7 - q)) & 1) && !((b >> (6 - q)) & 1);   /* show_existing_frame == 0 && frame_type == KEY */
  }
  if (v->pts0 < 0 || pts < v->pts0) v->pts0 = pts;
  if (pts > v->pts1) v->pts1 = pts;
  return 0;
}

static inline int cats_vpxs__walk(cats_vpxs *v, const uint8_t *p, size_t n, int64_t cluster_tc, int depth)
{
  size_t pos = 0;
  while (pos < n) {
    size_t il, sl;
    uint64_t id, size;
    size_t body, end;
    if (cats_vpx__ebml_vint(p + pos, n - pos, &il, &id, 1)) return -1;
    if (cats_vpx__ebml_vint(p + pos + il, n - pos - il, &sl, &size, 0)) return -1;
    body = pos + il + sl;
    if (size == ((1ull << (7 * sl)) - 1) || size > n - body) end = n;
    else end = body + (size_t)size;
    if (id == 0x18538067u || id == 0x1F43B675u || id == 0xA0u || id == 0x1654AE6Bu || id == 0xAEu) {
      if (depth > 6) return -1;
      if (id == 0x1F43B675u) cluster_tc = 0;
      if (id == 0xAEu) v->cur_track = -1;
      if (cats_vpxs__walk(v, p + body, end - body, cluster_tc, depth + 1)) return -1;
    } else if (id == 0xE7u) {
      uint64_t t = 0;
      for (size_t i = body; i < end; i++) t = (t << 8) | p[i];
      cluster_tc = (int64_t)t;
    } else if (id == 0xD7u) {
      uint64_t t = 0;
      for (size_t i = body; i < end; i++) t = (t << 8) | p[i];
      v->cur_track = (int64_t)t;
    } else if (id == 0x86u) {
      int c = 0;
      if (end - body >= 5 && !memcmp(p + body, "V_VP8", 5)) c = 8;
      else if (end - body >= 5 && !memcmp(p + body, "V_VP9", 5)) c = 9;
      if (c && !v->codec) { v->codec = c; v->vtrack = v->cur_track; }
    } else if (id == 0xA3u || id == 0xA1u) {
      size_t tl;
      uint64_t tr;
      if (cats_vpx__ebml_vint(p + body, end - body, &tl, &tr, 0) == 0 && end - body >= tl + 3) {
        int16_t rel = (int16_t)(((unsigned)p[body + tl] << 8) | p[body + tl + 1]);
        uint8_t flags = p[body + tl + 2];
        if (v->codec && !(flags & 0x06) && (v->vtrack < 0 || (int64_t)tr == v->vtrack) &&
            cats_vpxs__add(v, p + body + tl + 3, end - body - tl - 3, cluster_tc + rel))
          return -1;
      }
    }
    pos = end;
  }
  return 0;
}

/* RGBA of the frame currently held by the decoder, resampled to width x height. 0 on success. */
static inline int cats_vpxs__rgba(cats_vpxs *v, uint8_t *rgba)
{
  unsigned w, h, cw, ch;
  const cats_vp9d_frame *f9 = v->d9 ? v->d9->out : NULL;
  if (v->d8) { w = v->d8->width; h = v->d8->height; }
  else if (f9) { w = (unsigned)f9->w; h = (unsigned)f9->h; }
  else return -1;
  if (!w || !h) return -1;
  cw = (w + 1) / 2;
  ch = (h + 1) / 2;
  uint8_t *yuv = (uint8_t *)realloc(v->yuv, (size_t)w * h + 2 * (size_t)cw * ch + 16);
  if (!yuv) return -1;
  v->yuv = yuv;
  for (int pl = 0; pl < 3; pl++) {
    unsigned pw = pl ? cw : w, ph = pl ? ch : h;
    uint8_t *dst = yuv + (pl == 0 ? 0 : pl == 1 ? (size_t)w * h : (size_t)w * h + (size_t)cw * ch);
    for (unsigned y = 0; y < ph; y++) {
      if (v->d8) memcpy(dst + (size_t)y * pw, v->d8->fr[0]->plane[pl] + (size_t)y * v->d8->fr[0]->stride[pl], pw);
      else {
        int sh = f9->bd - 8;
        for (unsigned x = 0; x < pw; x++) dst[(size_t)y * pw + x] = (uint8_t)(f9->p[pl][(size_t)y * f9->stride[pl] + x] >> sh);
      }
    }
  }
  if (f9 && (f9->ssx != 1 || f9->ssy != 1)) {   /* average chroma down to 4:2:0 */
    int sh = f9->bd - 8;
    for (int pl = 1; pl < 3; pl++) {
      uint8_t *dst = yuv + (pl == 1 ? (size_t)w * h : (size_t)w * h + (size_t)cw * ch);
      for (unsigned y = 0; y < ch; y++)
        for (unsigned x = 0; x < cw; x++) {
          unsigned sxs = f9->ssx ? 1 : 2, sys = f9->ssy ? 1 : 2, acc = 0, cnt = 0;
          for (unsigned dy = 0; dy < sys; dy++)
            for (unsigned dx = 0; dx < sxs; dx++) {
              unsigned xx = f9->ssx ? x : x * 2 + dx, yy = f9->ssy ? y : y * 2 + dy;
              unsigned pw = f9->ssx ? cw : w, ph = f9->ssy ? ch : h;
              if (xx >= pw) xx = pw - 1;
              if (yy >= ph) yy = ph - 1;
              acc += f9->p[pl][(size_t)yy * f9->stride[pl] + xx] >> sh;
              cnt++;
            }
          dst[(size_t)y * cw + x] = (uint8_t)((acc + cnt / 2) / cnt);
        }
    }
  }
  if (w == v->width && h == v->height) cats__planar_to_rgba(yuv, w, h, 2, 2, rgba);
  else {
    uint8_t *tmp = (uint8_t *)realloc(v->tmp, (size_t)w * h * 4);
    if (!tmp) return -1;
    v->tmp = tmp;
    cats__planar_to_rgba(yuv, w, h, 2, 2, tmp);
    cats_vpx__resample_nn(tmp, w, h, rgba, v->width, v->height);
  }
  return 0;
}

static inline int cats_vpxs__reset(cats_vpxs *v, size_t k)
{
  cats_vp8d_free(v->d8); v->d8 = NULL;
  cats_vp9d_free(v->d9); v->d9 = NULL;
  if (v->codec == 8) v->d8 = cats_vp8d_create();
  else v->d9 = cats_vp9d_create();
  if (!v->d8 && !v->d9) return -1;
  v->next = k;
  v->have = (int64_t)v->base[k] - 1;
  return 0;
}

/* Decode the next packet; returns 1 if it produced a shown frame, 0 if not, -1 at the end. */
static inline int cats_vpxs__step(cats_vpxs *v)
{
  if (v->next >= v->count) return -1;
  const cats_vpxs__pkt *k = &v->pk[v->next++];
  int shown;
  if (v->d8) {
    if (cats_vp8d_decode(v->d8, k->p, k->n)) return 0;
    shown = v->d8->show_frame;
  } else {
    if (cats_vp9d_decode(v->d9, k->p, k->n)) return 0;
    shown = v->d9->out != NULL;
  }
  if (shown) v->have++;
  return shown;
}

static inline int cats_vpxs_get(cats_vpxs *v, uint64_t frame, uint8_t *rgba)
{
  if (frame >= v->frames) return -1;
  int64_t want = (int64_t)frame;
  if (!v->d8 && !v->d9 && cats_vpxs__reset(v, 0)) return -1;
  if (want != v->have) {
    /* nearest keyframe at or before the wanted display frame */
    size_t lo = 0, hi = v->count;
    while (lo + 1 < hi) {                       /* last packet with base <= want */
      size_t mid = (lo + hi) / 2;
      if ((int64_t)v->base[mid] <= want) lo = mid; else hi = mid;
    }
    size_t k = lo;
    while (k > 0 && !v->pk[k].key) k--;
    if (want < v->have || (int64_t)v->next < (int64_t)k) {
      if (cats_vpxs__reset(v, k)) return -1;
    }
    while (v->have < want) {
      int rc = cats_vpxs__step(v);
      if (rc < 0) return -1;
    }
  }
  return cats_vpxs__rgba(v, rgba);
}

static inline cats_vpxs *cats_vpxs_open(const uint8_t *src, size_t n)
{
  if (!src || n < 32) return NULL;
  cats_vpxs *v = (cats_vpxs *)calloc(1, sizeof *v);
  if (!v) return NULL;
  v->vtrack = -1; v->cur_track = -1; v->pts0 = -1; v->pts1 = 0;
  if (src[0] == 0x1A && src[1] == 0x45 && src[2] == 0xDF && src[3] == 0xA3) {
    if (cats_vpxs__walk(v, src, n, 0, 0) || !v->count) goto fail;
  } else if (!memcmp(src, "DKIF", 4)) {
    size_t hl = (size_t)src[6] | ((size_t)src[7] << 8), pos = hl < 32 ? 32 : hl;
    uint32_t den = (uint32_t)src[16] | ((uint32_t)src[17] << 8) | ((uint32_t)src[18] << 16) | ((uint32_t)src[19] << 24);
    uint32_t num = (uint32_t)src[20] | ((uint32_t)src[21] << 8) | ((uint32_t)src[22] << 16) | ((uint32_t)src[23] << 24);
    if (!memcmp(src + 8, "VP80", 4)) v->codec = 8;
    else if (!memcmp(src + 8, "VP90", 4)) v->codec = 9;
    else goto fail;
    while (pos + 12 <= n) {
      size_t fs = (size_t)src[pos] | ((size_t)src[pos + 1] << 8) | ((size_t)src[pos + 2] << 16) | ((size_t)src[pos + 3] << 24);
      if (fs > n - pos - 12) break;
      if (cats_vpxs__add(v, src + pos + 12, fs, 0)) goto fail;
      pos += 12 + fs;
    }
    v->fps_num = den && num ? den : 30;
    v->fps_den = den && num ? num : 1;
  } else goto fail;
  if (!v->codec || !v->count) goto fail;
  v->base = (uint32_t *)malloc(v->count * sizeof *v->base);
  if (!v->base) goto fail;
  if (v->codec == 8) {                           /* exact: the frame tag carries show_frame */
    uint32_t s = 0;
    for (size_t i = 0; i < v->count; i++) { v->base[i] = s; s += v->pk[i].shown; }
    v->frames = s;
  } else {                                       /* VP9: one output frame per packet */
    for (size_t i = 0; i < v->count; i++) v->base[i] = (uint32_t)i;
    v->frames = v->count;
  }
  if (!v->frames) goto fail;
  if (v->fps_num == 0) {                         /* Matroska: millisecond timecodes */
    int64_t span = v->pts1 - v->pts0;
    if (span > 0 && v->frames > 1) { v->fps_num = (uint32_t)((v->frames - 1) * 1000); v->fps_den = (uint32_t)span; }
    else { v->fps_num = 30; v->fps_den = 1; }
  }
  /* The first decoded frame fixes the output size. */
  if (cats_vpxs__reset(v, 0)) goto fail;
  while (v->have < 0) {
    int rc = cats_vpxs__step(v);
    if (rc < 0) goto fail;
  }
  if (v->d8) { v->width = v->d8->width; v->height = v->d8->height; }
  else { v->width = (unsigned)v->d9->out->w; v->height = (unsigned)v->d9->out->h; }
  if (!v->width || !v->height) goto fail;
  return v;
fail:
  cats_vpxs_close(v);
  return NULL;
}

#endif /* CATS_VPX_API_V1 */

/* ==== cats common API (end) ==== */
