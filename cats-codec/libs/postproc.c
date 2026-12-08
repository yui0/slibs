/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "libpostproc/postprocess.h"

enum {
  HDEBLOCK = 1, VDEBLOCK = 2, DERING = 4, BLEND = 8, INTERPOLATE = 16,
  CUBIC = 32, MEDIAN = 64, FFMPEG_DEINT = 128, LOWPASS = 256, LEVELS = 512,
  DEINTERLACE = BLEND | INTERPOLATE | CUBIC | MEDIAN | FFMPEG_DEINT | LOWPASS,
  SNAPSHOT = DERING | DEINTERLACE
};

typedef struct {
  unsigned filters[2];
  int quality, full_range;
} Mode;

typedef struct {
  int width, height;
  int x_shift, y_shift;
  uint8_t *scratch;
} Context;

/* Keep the Berry Linux libpostproc.so.52 object size for ELF copy relocations. */
const char pp_help[2493] =
  "Filters: hb/hdeblock, vb/vdeblock, dr/dering, lb/linblenddeint, "
  "li/linipoldeint, ci/cubicipoldeint, md/mediandeint, fd/ffmpegdeint, "
  "l5/lowpass5, al/autolevels, de/default, fa/fast, off\n"
  "Separate filters with comma or slash. Prefix a filter with - to disable it. "
  "Options: a/autoq, c/chrom, y/nochrom, n/noluma, al:f/fullyrange.\n";

static int token_matches(const char *start, const char *end, const char *word)
{
  size_t len = (size_t)(end - start);
  return strlen(word) == len && !strncmp(start, word, len);
}

static int parse_filter(Mode *mode, const char *start, const char *end)
{
  static const struct {
    const char *short_name, *long_name;
    unsigned filters;
    int min_quality;
  } supported[] = {
    {"hb", "hdeblock", HDEBLOCK, 1},
    {"vb", "vdeblock", VDEBLOCK, 2},
    {"dr", "dering", DERING, 5},
    {"lb", "linblenddeint", BLEND, 1},
    {"li", "linipoldeint", INTERPOLATE, 1},
    {"ci", "cubicipoldeint", CUBIC, 4},
    {"md", "mediandeint", MEDIAN, 4},
    {"fd", "ffmpegdeint", FFMPEG_DEINT, 4},
    {"l5", "lowpass5", LOWPASS, 4},
    {"al", "autolevels", LEVELS, 2},
    {"de", "default", HDEBLOCK | VDEBLOCK | DERING, 1},
    {"fa", "fast", HDEBLOCK | VDEBLOCK, 1},
    {"off", "off", 0, 0}
  };
  const char *option;
  unsigned filters = 0;
  int enabled = 1, luma = 1, chroma = 1, min_quality = -1, autoq = 0, full_range = 0;
  if (start < end && *start == '-') {
    enabled = 0;
    start++;
  }
  option = start + strcspn(start, ":|,/");
  if (option > end)
    option = end;
  for (size_t i = 0; i < sizeof(supported) / sizeof(*supported); i++) {
    if (token_matches(start, option, supported[i].short_name) ||
        token_matches(start, option, supported[i].long_name)) {
      filters = supported[i].filters;
      min_quality = supported[i].min_quality;
      break;
    }
  }
  if (min_quality < 0)
    return -1;
  if (filters == LEVELS)
    chroma = 0;
  while (option < end) {
    start = option + 1;
    option = start + strcspn(start, ":|,/");
    if (option > end)
      option = end;
    if (token_matches(start, option, "a") || token_matches(start, option, "autoq"))
      autoq = 1;
    else if (token_matches(start, option, "c") || token_matches(start, option, "chrom"))
      chroma = 1;
    else if (token_matches(start, option, "y") || token_matches(start, option, "nochrom"))
      chroma = 0;
    else if (token_matches(start, option, "n") || token_matches(start, option, "noluma"))
      luma = 0;
    else if (filters == LEVELS && (token_matches(start, option, "f") ||
             token_matches(start, option, "fullrange") || token_matches(start, option, "fullyrange")))
      full_range = 1;
    else
      return -1;
  }
  if (!filters) {
    mode->filters[0] = mode->filters[1] = 0;
    return 0;
  }
  if (autoq && mode->quality < min_quality)
    return 0;
  if (enabled && filters == LEVELS)
    mode->full_range = full_range;
  for (int plane = 0; plane < 2; plane++) {
    if (!(plane ? chroma : luma))
      continue;
    if (enabled)
      mode->filters[plane] |= filters;
    else
      mode->filters[plane] &= ~filters;
  }
  return 0;
}

unsigned postproc_version(void)
{
  return LIBPOSTPROC_VERSION_INT;
}

const char *postproc_configuration(void)
{
  return "cats-codec";
}

const char *postproc_license(void)
{
  return "MPL-2.0";
}

pp_mode *pp_get_mode_by_name_and_quality(const char *name, int quality)
{
  Mode mode = {{0, 0}, quality, 0};
  Mode *result;
  if (!name || !*name || quality < 0 || quality > PP_QUALITY_MAX)
    return NULL;
  for (;;) {
    const char *end = name + strcspn(name, ",/");
    if (parse_filter(&mode, name, end))
      return NULL;
    if (!*end)
      break;
    name = end + 1;
  }
  result = malloc(sizeof *result);
  if (result)
    *result = mode;
  return result;
}

void pp_free_mode(pp_mode *mode)
{
  free(mode);
}

pp_context *pp_get_context(int width, int height, int flags)
{
  Context *ctx;
  unsigned format = (unsigned)flags & 31;
  int x_shift = 0, y_shift = 0;
  if (width <= 0 || height <= 0 || (size_t)width > PTRDIFF_MAX / (size_t)height)
    return NULL;
  switch (format) {
  case 0:
  case PP_FORMAT_420:
    y_shift = 1;
    /* fall through */
  case PP_FORMAT_422:
    x_shift = 1;
    break;
  case PP_FORMAT_411:
    x_shift = 2;
    break;
  case PP_FORMAT_444:
    break;
  default:
    return NULL;
  }
  ctx = calloc(1, sizeof *ctx);
  if (ctx) {
    ctx->width = width;
    ctx->height = height;
    ctx->x_shift = x_shift;
    ctx->y_shift = y_shift;
  }
  return ctx;
}

void pp_free_context(pp_context *context)
{
  Context *ctx = context;
  if (ctx)
    free(ctx->scratch);
  free(ctx);
}

static int valid_stride(int stride, int width, int height)
{
  int64_t magnitude = stride;
  if (magnitude < 0)
    magnitude = -magnitude;
  return magnitude >= width &&
         magnitude * (height - 1) <= PTRDIFF_MAX - (width - 1);
}

static int quantizer(const QP_STORE_T *qp, int stride, int type, unsigned x, unsigned y)
{
  int q = qp ? qp[(ptrdiff_t)(y / 16) * stride + (ptrdiff_t)(x / 16)] : 12;
  if (type & PP_PICT_TYPE_QP2)
    q /= 2;
  return q < 1 ? 1 : q > 63 ? 63 : q;
}

static void soften_edge(uint8_t *p, ptrdiff_t step, int threshold)
{
  int a = p[-step - step], b = p[-step], c = p[0], d = p[step];
  int jump = c - b;
  int gradient = abs(b - a) + abs(d - c);
  int correction;
  if (abs(jump) > threshold || gradient > abs(jump))
    return;
  correction = jump / 4;
  p[-step] = (uint8_t)(b + correction);
  p[0] = (uint8_t)(c - correction);
}

static void deblock(uint8_t *plane, int stride, int width, int height, int xs, int ys,
                    unsigned filters, int quality, const QP_STORE_T *qp, int qp_stride, int type)
{
  if (filters & HDEBLOCK) {
    for (int y = 0; y < height; y++) {
      uint8_t *row = plane + (ptrdiff_t)y * stride;
      for (unsigned x = 8; x < (unsigned)(width - 1); x += 8) {
        int threshold = quantizer(qp, qp_stride, type, (unsigned)x << xs, (unsigned)y << ys) + quality;
        soften_edge(row + x, 1, threshold);
      }
    }
  }
  if (filters & VDEBLOCK) {
    for (unsigned y = 8; y < (unsigned)(height - 1); y += 8) {
      uint8_t *row = plane + (ptrdiff_t)y * stride;
      for (int x = 0; x < width; x++) {
        int threshold = quantizer(qp, qp_stride, type, (unsigned)x << xs, (unsigned)y << ys) + quality;
        soften_edge(row + x, stride, threshold);
      }
    }
  }
}

static uint8_t clip_byte(int value)
{
  return value < 0 ? 0 : value > 255 ? 255 : (uint8_t)value;
}

static int median_line(int above, int center, int below)
{
  int low = above < below ? above : below;
  int high = above > below ? above : below;
  return center < low ? low : center > high ? high : center;
}

static void adjust_levels(uint8_t *plane, int stride, int width, int height, int full_range)
{
  int min = 255, max = 0;
  int low = full_range ? 0 : 16;
  int high = full_range ? 255 : 234;
  uint8_t levels[256];
  for (int y = 0; y < height; y++) {
    const uint8_t *row = plane + (ptrdiff_t)y * stride;
    for (int x = 0; x < width; x++) {
      if (row[x] < min)
        min = row[x];
      if (row[x] > max)
        max = row[x];
    }
  }
  if (max == min)
    return;
  for (int i = min; i <= max; i++)
    levels[i] = (uint8_t)(low + ((i - min) * (high - low) + (max - min) / 2) / (max - min));
  for (int y = 0; y < height; y++) {
    uint8_t *row = plane + (ptrdiff_t)y * stride;
    for (int x = 0; x < width; x++)
      row[x] = levels[row[x]];
  }
}

static void postprocess_plane(Context *ctx, uint8_t *plane, int stride, int width, int height,
                              int xs, int ys, unsigned filters, int quality,
                              const QP_STORE_T *qp, int qp_stride, int type)
{
  unsigned snapshot = filters & SNAPSHOT;
  deblock(plane, stride, width, height, xs, ys, filters, quality, qp, qp_stride, type);
  if (!snapshot || height < 3)
    return;
  for (int y = 0; y < height; y++)
    memcpy(ctx->scratch + (size_t)y * width, plane + (ptrdiff_t)y * stride, (size_t)width);
  for (int y = 1; y < height - 1; y++) {
    const uint8_t *src = ctx->scratch + (size_t)y * width;
    uint8_t *dst = plane + (ptrdiff_t)y * stride;
    const uint8_t *outer_above = y > 1 ? src - (size_t)width * 2 : src - width;
    const uint8_t *outer_below = y < height - 2 ? src + (size_t)width * 2 : src + width;
    int odd = y & 1;
    for (int x = 0; x < width; x++) {
      int above = (src - width)[x], below = (src + width)[x], center = src[x];
      if (odd && (filters & CUBIC)) {
        if (y >= 3 && y < height - 3)
          dst[x] = clip_byte((9 * (above + below) - (src - (size_t)width * 3)[x] -
                             (src + (size_t)width * 3)[x] + 8) / 16);
        else
          dst[x] = (uint8_t)((above + below + 1) / 2);
      } else if (odd && (filters & MEDIAN))
        dst[x] = (uint8_t)median_line(above, center, below);
      else if (odd && (filters & FFMPEG_DEINT))
        dst[x] = clip_byte((4 * (above + below) + 2 * center - outer_above[x] -
                            outer_below[x] + 4) / 8);
      else if (odd && (filters & INTERPOLATE))
        dst[x] = (uint8_t)((above + below + 1) / 2);
      else if (filters & LOWPASS)
        dst[x] = clip_byte((2 * (above + below) + 6 * center - outer_above[x] -
                            outer_below[x] + 4) / 8);
      else if (filters & BLEND)
        dst[x] = (uint8_t)((above + 2 * center + below + 2) / 4);
      else if ((filters & DERING) && x > 0 && x < width - 1) {
        int left = src[x - 1], right = src[x + 1];
        int threshold = quantizer(qp, qp_stride, type, (unsigned)x << xs, (unsigned)y << ys) / 2 + quality;
        if (abs(above - center) <= threshold && abs(below - center) <= threshold &&
            abs(left - center) <= threshold && abs(right - center) <= threshold)
          dst[x] = (uint8_t)((above + below + left + right + 4 * center + 4) / 8);
      }
    }
  }
}

void pp_postprocess(const uint8_t *src[3], const int src_stride[3], uint8_t *dst[3],
                    const int dst_stride[3], int width, int height,
                    const QP_STORE_T *qp, int qp_stride, pp_mode *ppmode,
                    pp_context *context, int pict_type)
{
  Context *ctx = context;
  const Mode *mode = ppmode;
  int widths[3], heights[3];
  if (!ctx || !mode || !src || !dst || !src_stride || !dst_stride ||
      width <= 0 || height <= 0 || height > ctx->height)
    return;
  /* FFmpeg's pp filter rounds width up to eight even for tightly packed inputs. */
  if (width > ctx->width) {
    if ((width & 7) || width - ctx->width >= 8)
      return;
    width = ctx->width;
  }
  if (qp && qp_stride && !valid_stride(qp_stride, (width - 1) / 16 + 1, (height - 1) / 16 + 1))
    return;
  widths[0] = width;
  heights[0] = height;
  widths[1] = widths[2] = ((width - 1) >> ctx->x_shift) + 1;
  heights[1] = heights[2] = ((height - 1) >> ctx->y_shift) + 1;
  for (int p = 0; p < 3; p++) {
    if (!src[p] || !dst[p] || !valid_stride(src_stride[p], widths[p], heights[p]) ||
        !valid_stride(dst_stride[p], widths[p], heights[p]))
      return;
  }
  for (int p = 0; p < 3; p++) {
    unsigned filters = mode->filters[p != 0];
    int xs = p ? ctx->x_shift : 0, ys = p ? ctx->y_shift : 0;
    for (int y = 0; y < heights[p]; y++)
      memmove(dst[p] + (ptrdiff_t)y * dst_stride[p],
              src[p] + (ptrdiff_t)y * src_stride[p], (size_t)widths[p]);
    if ((filters & SNAPSHOT) && !ctx->scratch) {
      ctx->scratch = malloc((size_t)ctx->width * ctx->height);
      if (!ctx->scratch)
        filters &= ~SNAPSHOT;
    }
    postprocess_plane(ctx, dst[p], dst_stride[p], widths[p], heights[p],
                      xs, ys, filters, mode->quality, qp, qp_stride, pict_type);
    if (filters & LEVELS)
      adjust_levels(dst[p], dst_stride[p], widths[p], heights[p], mode->full_range);
  }
}
