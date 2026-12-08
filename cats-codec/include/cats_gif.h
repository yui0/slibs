/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats-codec-lib v986: consolidated C99 single-header distribution for gif; source includes preserved.
 *
 * Basic usage:
 *	cats_image img;
 *	if (cats_gif_image_decode(data, size, &img) == CATS_OK) {   // img.rgba is RGBA8, img.width x img.height
 *		...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_gif_image_encode(&img, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_image_free(&img);
 *
 * Same API in every cats_*.h image codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_gif_image_decode(const uint8_t *src, size_t n, cats_image *out);
 *	int cats_gif_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: decode: first frame; encode: fixed 3-3-2 palette, no dithering.
 */
#ifndef CATS_GIF_SINGLE_DISTRIBUTION_V961
#define CATS_GIF_SINGLE_DISTRIBUTION_V961
#include <stddef.h>
#include <stdint.h>
/* entry: cats_gif.h */
/* SPDX-License-Identifier: MPL-2.0
 * cats-codec-lib: SDK-free GIF89a indexed still-image encode and GIF87a/89a
 * single-frame LZW decode. Portable C99, no libgif / FFmpeg dependency.
 * Encoder now uses a bounded 4096-code LZW dictionary with variable
 * 9..12-bit codes and CLEAR on saturation. 256 RGB palette entries.
 * Decoder accepts normal GIF LZW dictionaries, global/local palettes, and
 * transparent index, including four-pass GIF interlacing. Legacy still API;
 * v1751 adds full GIF89a animation and RGB24 palette reduction below.
 */
#ifndef CATS_GIF_H
#define CATS_GIF_H
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef int (*cats_gif_sink)(void *, const uint8_t *, size_t);
typedef struct cats_gif_image {
  uint16_t width, height;
  const uint8_t *indices;
  size_t capacity, stride;
  const uint8_t *palette_rgb; /* 768 bytes: 256 x {R,G,B}. */
  int transparent_index; /* -1: opaque; 0..255: transparent. */
  unsigned delay_centiseconds;
} cats_gif_image;
typedef struct cats_gif__writer {
  cats_gif_sink sink;
  void *user;
  uint8_t block[256];
  unsigned used;
  uint32_t bits;
  unsigned filled;
} cats_gif__writer;
static inline int cats_gif__flush(cats_gif__writer *s)
{
  uint8_t size = (uint8_t)s->used;
  if (!size)return 0;
  if (s->sink(s->user, &size, 1u) || s->sink(s->user, s->block, s->used))return -1;
  s->used = 0u;
  return 0;
}
/* GIF LZW emits variable 3..12-bit codes least-significant bit first. */
static inline int cats_gif__code(cats_gif__writer*s, unsigned code, unsigned width)
{
  if (!s || width < 3u || width > 12u || code >= (1u << width))return -1;
  s->bits |= (uint32_t)code << s->filled;
  s->filled += width;
  while (s->filled >= 8u) {
    s->block[s->used++] = (uint8_t)s->bits;
    s->bits >>= 8u;
    s->filled -= 8u;
    if (s->used == 255u && cats_gif__flush(s))return -1;
  }
  return 0;
}
/* Open-addressed bounded dictionary (prefix-code, suffix-symbol) -> code. */
#define CATS_GIF_HASH_V949 8191u
static inline unsigned cats_gif__slot_v949(uint32_t key)
{
  return (unsigned)((key * UINT32_C(2654435761)) % CATS_GIF_HASH_V949);
}
static inline int cats_gif__lzw_v1751(const uint8_t *, size_t, unsigned, unsigned, unsigned, unsigned, cats_gif_sink, void *);
static inline int cats_gif_encode(const cats_gif_image *img, cats_gif_sink sink, void *user)
{
  uint8_t header[13] = {'G', 'I', 'F', '8', '9', 'a', 0, 0, 0, 0, 0xF7, 0, 0};
  uint8_t gce[8] = {0x21, 0xF9, 4, 0, 0, 0, 0, 0}, desc[10] = {0x2C, 0, 0, 0, 0, 0, 0, 0, 0, 0}, ending = 0x3b;
  if (!img || !sink || !img->indices || !img->palette_rgb || !img->width || !img->height || img->stride < img->width ||
      (size_t)(img->height - 1u) > (SIZE_MAX - img->width) / img->stride || img->capacity < (size_t)(img->height - 1u) * img->stride + img->width ||
      img->transparent_index < -1 || img->transparent_index > 255 || img->delay_centiseconds > 65535u)return -1;
  header[6] = (uint8_t)img->width;
  header[7] = (uint8_t)(img->width >> 8u);
  header[8] = (uint8_t)img->height;
  header[9] = (uint8_t)(img->height >> 8u);
  desc[5] = header[6];
  desc[6] = header[7];
  desc[7] = header[8];
  desc[8] = header[9];
  gce[3] = (uint8_t)(img->transparent_index >= 0 ? 1u : 0u);
  gce[4] = (uint8_t)img->delay_centiseconds;
  gce[5] = (uint8_t)(img->delay_centiseconds >> 8u);
  gce[6] = (uint8_t)(img->transparent_index >= 0 ? img->transparent_index : 0);
  if (sink(user, header, sizeof(header)) || sink(user, img->palette_rgb, 768u) || sink(user, gce, sizeof(gce)) || sink(user, desc, sizeof(desc)) ||
      cats_gif__lzw_v1751(img->indices, img->stride, img->width, img->height, 0, 8u, sink, user) || sink(user, &ending, 1u))return -3;
  return 0;
}
/* Output is the GIF's *first* non-interlaced frame. Offsets must be zero
   and frame dimensions must match the logical canvas. No compositing. */
static inline int cats_gif_decode(const uint8_t*src, size_t length,
                                  uint8_t *indices, size_t capacity, uint8_t palette_rgb[768],
                                  uint16_t *width, uint16_t *height, int *transparent_index)
{
  uint16_t prefix[4096];
  uint8_t suffix[4096], stack[4096];
  uint8_t *compressed = NULL;
  size_t at, pos = 0u, packed = 0u, total = 0u, produced = 0u;
  uint32_t bits = 0u;
  unsigned nbits = 0u, minbits, codebits, clear, eoi, next, old = 4096u,
                                                            first = 0u, palette_count, trans = 256u, sp;
  uint16_t w, h;
  int rc = -1;
  if (width) * width = 0u;
  if (height) * height = 0u;
  if (transparent_index) * transparent_index = -1;
  if (!src || !indices || !palette_rgb || !width || !height || !transparent_index ||
      length < 13u || (memcmp(src, "GIF87a", 6u) && memcmp(src, "GIF89a", 6u)))return -1;
  w = (uint16_t)(src[6] | ((unsigned)src[7] << 8u));
  h = (uint16_t)(src[8] | ((unsigned)src[9] << 8u));
  if (!w || !h || capacity < (size_t)w * h)return -1;
  memset(palette_rgb, 0, 768u);
  at = 13u;
  if (src[10] & 0x80u) {
    palette_count = 1u << ((src[10] & 7u) +1u);
    if (length - at < 3u * palette_count)return -1;
    memcpy(palette_rgb, src + at, 3u * palette_count);
    at += 3u * palette_count;
  }
  while (at < length) {
    unsigned kind = src[at++];
    if (kind == 0x21u) {
      unsigned label;
      if (at >= length)return -1;
      label = src[at++];
      if (label == 0xF9u) {
        if (length - at < 6u || src[at] != 4u || src[at + 5u] != 0u)return -1;
        if (src[at + 1u] & 1u)trans = src[at + 4u];
        at += 6u;
      } else {
        while (at < length) {
          unsigned len = src[at++];
          if (!len)break;
          if (len > length - at)return -1;
          at += len;
        }
      }
    } else if (kind == 0x2Cu) {
      unsigned left, top, fw, fh, flags, interlaced, pass = 0u, row = 0u, col = 0u;
      if (length - at < 9u)return -1;
      left = src[at] | ((unsigned)src[at + 1u] << 8u);
      top = src[at + 2u] | ((unsigned)src[at + 3u] << 8u);
      fw = src[at + 4u] | ((unsigned)src[at + 5u] << 8u);
      fh = src[at + 6u] | ((unsigned)src[at + 7u] << 8u);
      flags = src[at + 8u];
      at += 9u;
      if (left || top || fw != w || fh != h)return -1;
      interlaced = (flags & 0x40u) != 0u;
      if (flags & 0x80u) {
        palette_count = 1u << ((flags & 7u) +1u);
        if (length - at < 3u * palette_count)return -1;
        memcpy(palette_rgb, src + at, 3u * palette_count);
        at += 3u * palette_count;
      }
      if (at >= length)return -1;
      minbits = src[at++];
      if (minbits < 2u || minbits > 8u)return -1;
      /* Concatenate GIF subblocks with a bounded allocation. */
      pos = at;
      while (pos < length) {
        size_t nb = src[pos++];
        if (!nb)break;
        if (nb > length - pos || total > SIZE_MAX - nb)return -1;
        total += nb;
        pos += nb;
      }
      if (pos > length || !total || total > 64u * 1024u * 1024u)return -1;
      compressed = (uint8_t*)malloc(total);
      if (!compressed)return -1;
      packed = 0u;
      while (at < pos) {
        size_t nb = src[at++];
        if (!nb)break;
        memcpy(compressed + packed, src + at, nb);
        packed += nb;
        at += nb;
      }
      codebits = minbits + 1u;
      clear = 1u << minbits;
      eoi = clear + 1u;
      next = eoi + 1u;
      pos = 0u;
      while (produced < (size_t)w * h || pos < packed || nbits >= codebits) {
        unsigned code, incoming;
        uint8_t first_byte;
        while (nbits < codebits) {
          if (pos >= packed)goto done;
          bits |= (uint32_t)compressed[pos++] << nbits;
          nbits += 8u;
        }
        code = bits & ((1u << codebits) -1u);
        bits >>= codebits;
        nbits -= codebits;
        if (code == clear) {
          codebits = minbits + 1u;
          next = eoi + 1u;
          old = 4096u;
          continue;
        }
        if (code == eoi) {
          if (produced != (size_t)w * h)goto done;
          rc = 0;
          goto done;
        }
        if (code >= 4096u || code > next || (code == next && old == 4096u))goto done;
        incoming = code;
        sp = 0u;
        if (code == next) {
          stack[sp++] = (uint8_t)first;
          code = old;
        }
        while (code >= clear + 2u) {
          if (code >= next || sp >= 4095u)goto done;
          stack[sp++] = suffix[code];
          code = prefix[code];
        }
        if (code >= clear || sp >= 4095u)goto done;
        first_byte = (uint8_t)code;
        stack[sp++] = first_byte;
        if (produced + sp > (size_t)w * h)goto done;
        while (sp) {
          uint8_t value = stack[--sp];
          if (interlaced) {
            static const unsigned pass_start[4] = {0u, 4u, 2u, 1u};
            static const unsigned pass_step[4] = {8u, 8u, 4u, 2u};
            if (pass >= 4u || row >= h)goto done;
            indices[(size_t)row * w + col] = value;
            if (++col == w) {
              col = 0u;
              row += pass_step[pass];
              while (row >= h && ++pass < 4u)row = pass_start[pass];
            }
          } else indices[produced] = value;
          produced++;
        }
        if (old != 4096u && next < 4096u) {
          prefix[next] = (uint16_t)old;
          suffix[next] = first_byte;
          next++;
          if (next == (1u << codebits) && codebits < 12u)codebits++;
        }
        old = incoming;
        first = first_byte;
      }
      goto done;
    } else return -1;
  }
done:
  free(compressed);
  if (!rc) {
    *width = w;
    *height = h;
    *transparent_index = trans == 256u ? -1 : (int)trans;
  }
  return rc;
}
/* v1751: GIF89a animation, palette reduction and full frame decoding. */
#define CATS_GIF_MAX_BYTES_V1751 ((size_t)128u*1024u*1024u)
#define CATS_GIF_MAX_PIXELS_V1751 ((size_t)32u*1024u*1024u)
#define CATS_GIF_MAX_FRAMES_V1751 4096u
typedef struct cats_gif_frame_v1751 {
  uint16_t left, top, width, height, delay_centiseconds;
  unsigned disposal, interlaced;
  int transparent_index;
  const uint8_t *indices;
  size_t capacity, stride;
  const uint8_t *palette_rgb;
  unsigned palette_count; /* 0: global */
} cats_gif_frame_v1751;
typedef struct cats_gif_info_v1751 {
  uint16_t width, height;
  unsigned palette_count, background, frames;
  int loop_count; /* -1 absent, 0 infinite, 1..65535 raw extension */
  uint8_t palette_rgb[768];
} cats_gif_info_v1751;
typedef struct cats_gif_stats_v1751 {
  size_t frames, delta_frames, transparent_frames, quantized_frames, encoded_pixels;
} cats_gif_stats_v1751;
typedef int (*cats_gif_frame_fn_v1751)(void *, const cats_gif_info_v1751 *, const cats_gif_frame_v1751 *);
typedef int (*cats_gif_rgba_fn_v1751)(void *, const cats_gif_info_v1751 *, const cats_gif_frame_v1751 *, const uint8_t *, size_t);
typedef struct cats_gif__buf_v1751 {
  uint8_t *p;
  size_t n, cap, limit;
} cats_gif__buf_v1751;
static inline int cats_gif__append_v1751(void *v, const uint8_t *p, size_t n)
{
  cats_gif__buf_v1751 *b = (cats_gif__buf_v1751*)v;
  size_t need, cap;
  uint8_t *q;
  if (n > b->limit - b->n)return -1;
  need = b->n + n;
  if (need > b->cap) {
    cap = b->cap ? b->cap : 256u;
    if (cap > b->limit)cap = b->limit;
    while (cap < need)cap = cap > b->limit / 2u ? b->limit : cap * 2u;
    q = (uint8_t*)realloc(b->p, cap);
    if (!q)return -1;
    b->p = q;
    b->cap = cap;
  }
  if (n)memcpy(b->p + b->n, p, n);
  b->n = need;
  return 0;
}
static inline void cats_gif__put16_v1751(uint8_t *p, unsigned x)
{
  p[0] = (uint8_t)x;
  p[1] = (uint8_t)(x >> 8u);
}
static inline unsigned cats_gif__get16_v1751(const uint8_t *p)
{
  return p[0] | ((unsigned)p[1] << 8u);
}
static inline unsigned cats_gif__palbits_v1751(unsigned n)
{
  unsigned b = 1;
  while ((1u << b) < n)b++;
  return b;
}
static inline int cats_gif__table_v1751(cats_gif__buf_v1751 *b, const uint8_t *p, unsigned n)
{
  uint8_t zero[768] = {0};
  unsigned count = 1u << cats_gif__palbits_v1751(n);
  return cats_gif__append_v1751(b, p, 3u * n) || cats_gif__append_v1751(b, zero, 3u * (count - n));
}
static inline int cats_gif__header_v1751(cats_gif__buf_v1751 *b, unsigned w, unsigned h, const uint8_t *pal, unsigned n, unsigned bg, int loop)
{
  uint8_t hdr[13] = {'G', 'I', 'F', '8', '9', 'a', 0, 0, 0, 0, 0x70, 0, 0};
  uint8_t app[19] = {0x21, 0xff, 11, 'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0', 3, 1, 0, 0, 0};
  if (!w || !h || w > 65535u || h > 65535u || n > 256u || (n && !pal) || (n ? bg >= n : bg != 0) || loop < -1 || loop > 65535)return -1;
  cats_gif__put16_v1751(hdr + 6, w);
  cats_gif__put16_v1751(hdr + 8, h);
  if (n)hdr[10] |= (uint8_t)(0x80u+cats_gif__palbits_v1751(n) -1u);
  hdr[11] = (uint8_t)bg;
  if (cats_gif__append_v1751(b, hdr, 13u) || (n && cats_gif__table_v1751(b, pal, n)))return -1;
  if (loop >= 0) {
    cats_gif__put16_v1751(app + 16, (unsigned)loop);
    if (cats_gif__append_v1751(b, app, 19u))return -1;
  }
  return 0;
}
static inline int cats_gif__frame_valid_v1751(const cats_gif_frame_v1751 *f, unsigned w, unsigned h, unsigned global)
{
  unsigned n = f->palette_count ? f->palette_count : global, y, x;
  if (!f->indices || !f->width || !f->height || f->left > w || f->top > h || f->width > w - f->left || f->height > h - f->top ||
      f->stride < f->width || (size_t)(f->height - 1u) > (SIZE_MAX - f->width) / f->stride ||
      f->capacity < (size_t)(f->height - 1u) * f->stride + f->width || !n || n > 256u ||
      (f->palette_count && !f->palette_rgb) || f->disposal > 3u || f->interlaced > 1u ||
      f->transparent_index < -1 || f->transparent_index >= (int)n)return -1;
  for (y = 0; y < f->height; y++)for (x = 0; x < f->width; x++)if (f->indices[(size_t)y * f->stride + x] >= n)return -1;
  return 0;
}
/* Shared LZW writer: encoder has one dictionary insertion of look-ahead.
 * After its final data code the decoder can cross a width boundary BEFORE EOI. */
static inline int cats_gif__lzw_v1751(const uint8_t *idx, size_t stride, unsigned w, unsigned h, unsigned interlace, unsigned minbits, cats_gif_sink sink, void *user)
{
  uint32_t *keys = NULL;
  uint16_t *vals = NULL;
  cats_gif__writer s;
  unsigned clear = 1u << minbits, eoi = clear + 1u, next = clear + 2u, bits = minbits + 1u, cur = 0, y, x, pass;
  static const unsigned starts[4] = {0, 4, 2, 1}, steps[4] = {8, 8, 4, 2};
  uint8_t mb = (uint8_t)minbits, zero = 0;
  int have = 0, rc = -1;
  keys = (uint32_t*)malloc(CATS_GIF_HASH_V949 * sizeof(*keys));
  vals = (uint16_t*)malloc(CATS_GIF_HASH_V949 * sizeof(*vals));
  if (!keys || !vals)goto done;
  memset(keys, 0xff, CATS_GIF_HASH_V949 * sizeof(*keys));
  memset(&s, 0, sizeof(s));
  s.sink = sink;
  s.user = user;
  if (sink(user, &mb, 1u) || cats_gif__code(&s, clear, bits))goto done;
  for (pass = 0; pass < (interlace ? 4u : 1u); pass++)for (y = interlace ? starts[pass] : 0; y < h; y += interlace ? steps[pass] : 1u)for (x = 0; x < w; x++) {
        unsigned v = idx[(size_t)y * stride + x], slot;
        uint32_t key;
        if (!have) {
          cur = v;
          have = 1;
          continue;
        }
        key = ((uint32_t)cur << 8u) | v;
        slot = cats_gif__slot_v949(key);
        while (keys[slot] != UINT32_MAX && keys[slot] != key) {
          if (++slot == CATS_GIF_HASH_V949)slot = 0;
        }
        if (keys[slot] == key) {
          cur = vals[slot];
          continue;
        }
        if (cats_gif__code(&s, cur, bits))goto done;
        if (next < 4096u) {
          keys[slot] = key;
          vals[slot] = (uint16_t)next++;
          if (next > (1u << bits) && bits < 12u)bits++;
        } else {
          if (cats_gif__code(&s, clear, bits))goto done;
          memset(keys, 0xff, CATS_GIF_HASH_V949 * sizeof(*keys));
          next = clear + 2u;
          bits = minbits + 1u;
        }
        cur = v;
      }
  if (!have || cats_gif__code(&s, cur, bits))goto done;
  if (next == (1u << bits) && bits < 12u)bits++;
  if (cats_gif__code(&s, eoi, bits))goto done;
  if (s.filled)s.block[s.used++] = (uint8_t)s.bits;
  if (cats_gif__flush(&s) || sink(user, &zero, 1u))goto done;
  rc = 0;
done: free(keys);
  free(vals);
  return rc;
}
static inline int cats_gif__write_frame_v1751(cats_gif__buf_v1751 *b, const cats_gif_frame_v1751 *f, unsigned global)
{
  uint8_t gce[8] = {0x21, 0xf9, 4, 0, 0, 0, 0, 0}, d[10] = {0x2c, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  unsigned n = f->palette_count ? f->palette_count : global, mb = cats_gif__palbits_v1751(n);
  gce[3] = (uint8_t)((f->disposal << 2u)|(f->transparent_index >= 0 ? 1u : 0u));
  cats_gif__put16_v1751(gce + 4, f->delay_centiseconds);
  gce[6] = (uint8_t)(f->transparent_index >= 0 ? f->transparent_index : 0);
  cats_gif__put16_v1751(d + 1, f->left);
  cats_gif__put16_v1751(d + 3, f->top);
  cats_gif__put16_v1751(d + 5, f->width);
  cats_gif__put16_v1751(d + 7, f->height);
  d[9] = (uint8_t)((f->interlaced ? 0x40u : 0u) | (f->palette_count ? 0x80u+mb - 1u : 0u));
  if (cats_gif__append_v1751(b, gce, 8u) || cats_gif__append_v1751(b, d, 10u) ||
      (f->palette_count && cats_gif__table_v1751(b, f->palette_rgb, n)))return -1;
  return cats_gif__lzw_v1751(f->indices, f->stride, f->width, f->height, f->interlaced, mb < 2u ? 2u : mb, cats_gif__append_v1751, b);
}
static inline int cats_gif_encode_animation_v1751(unsigned w, unsigned h, const uint8_t *global, unsigned global_n, unsigned bg, int loop,
    const cats_gif_frame_v1751 *frames, size_t count, size_t max_bytes, uint8_t **out, size_t *out_n)
{
  cats_gif__buf_v1751 b = {NULL, 0, 0, CATS_GIF_MAX_BYTES_V1751};
  size_t i, pixels = 0;
  uint8_t end = 0x3b;
  if (!out || !out_n || !frames || !count || count > CATS_GIF_MAX_FRAMES_V1751 || !w || !h || w > 65535u || h > 65535u || (size_t)w * h > CATS_GIF_MAX_PIXELS_V1751)return -1;
  if (max_bytes && max_bytes < b.limit)b.limit = max_bytes;
  if (cats_gif__header_v1751(&b, w, h, global, global_n, bg, loop))goto fail;
  for (i = 0; i < count; i++) {
    size_t n = (size_t)frames[i].width * frames[i].height;
    if (n > CATS_GIF_MAX_PIXELS_V1751 - pixels || cats_gif__frame_valid_v1751(frames + i, w, h, global_n) || cats_gif__write_frame_v1751(&b, frames + i, global_n))goto fail;
    pixels += n;
  }
  if (cats_gif__append_v1751(&b, &end, 1u))goto fail;
  *out = b.p;
  *out_n = b.n;
  return 0;
fail: free(b.p);
  return -1;
}
/* Exact-color lookup, then bounded 5:5:5 weighted median-cut if needed. */
typedef struct cats_gif__bin_v1751 {
  uint32_t count, sum[3];
} cats_gif__bin_v1751;
typedef struct cats_gif__box_v1751 {
  unsigned lo, hi, min[3], max[3];
  uint32_t weight;
} cats_gif__box_v1751;
static inline unsigned cats_gif__binid_v1751(const uint8_t *p)
{
  return ((unsigned)(p[0] >> 3u) << 10u)|((unsigned)(p[1]>>3u)<<5u) | (p[2] >> 3u);
}
static inline unsigned cats_gif__axis_v1751(unsigned v, unsigned a)
{
  return (v >> (10u-5u * a)) & 31u;
}
static inline void cats_gif__boxcalc_v1751(cats_gif__box_v1751 *b, const uint16_t *ids, const cats_gif__bin_v1751 *hist)
{
  unsigned i, a;
  b->weight = 0;
  for (a = 0; a < 3; a++) {
    b->min[a] = 31u;
    b->max[a] = 0u;
  }
  for (i = b->lo; i < b->hi; i++) {
    unsigned v = ids[i];
    b->weight += hist[v].count;
    for (a = 0; a < 3; a++) {
      unsigned k = cats_gif__axis_v1751(v, a);
      if (k < b->min[a])b->min[a] = k;
      if (k > b->max[a])b->max[a] = k;
    }
  }
}
static inline int cats_gif__quantize_v1751(const uint8_t *rgb, size_t n, unsigned allow, unsigned max_colors, uint8_t *idx, uint8_t *pal, unsigned *colors, int *lossy)
{
  uint32_t keys[1024];
  uint16_t val[1024];
  unsigned c = 0, i, j;
  size_t p;
  cats_gif__bin_v1751 *hist = NULL;
  uint16_t *ids = NULL;
  uint8_t *map = NULL;
  cats_gif__box_v1751 boxes[256];
  memset(keys, 0xff, sizeof(keys));
  for (p = 0; p < n; p++) {
    const uint8_t *s = rgb + 3u * p;
    uint32_t key = ((uint32_t)s[0] << 16u) | ((uint32_t)s[1] << 8u) | s[2];
    unsigned slot = (unsigned)((key * UINT32_C(2654435761)) >> 22u);
    while (keys[slot] != UINT32_MAX && keys[slot] != key)slot = (slot + 1u) & 1023u;
    if (keys[slot] == UINT32_MAX) {
      if (c == max_colors)break;
      keys[slot] = key;
      val[slot] = (uint16_t)c;
      memcpy(pal + 3u * c, s, 3u);
      c++;
    }
    idx[p] = (uint8_t)val[slot];
  }
  if (p == n) {
    *colors = c;
    *lossy = 0;
    return 0;
  }
  if (!allow)return -1;
  /* per-frame limit keeps 8-bit channel sums within uint32_t. */
  hist = (cats_gif__bin_v1751*)calloc(32768u, sizeof(*hist));
  ids = (uint16_t*)malloc(32768u * sizeof(*ids));
  map = (uint8_t*)malloc(32768u);
  if (!hist || !ids || !map)goto fail;
  for (p = 0; p < n; p++) {
    const uint8_t *s = rgb + 3u * p;
    cats_gif__bin_v1751 *b = hist + cats_gif__binid_v1751(s);
    b->count++;
    for (j = 0; j < 3; j++)b->sum[j] += s[j];
  }
  c = 0;
  for (i = 0; i < 32768u; i++)if (hist[i].count)ids[c++] = (uint16_t)i;
  boxes[0].lo = 0;
  boxes[0].hi = c;
  cats_gif__boxcalc_v1751(boxes, ids, hist);
  c = 1;
  while (c < max_colors) {
    uint64_t best = 0;
    unsigned bi = 0, a = 0, b, k, split = 0, l, r;
    uint32_t weights[32] = {0}, sum = 0;
    uint64_t diff = UINT64_MAX;
    for (b = 0; b < c; b++)if (boxes[b].hi - boxes[b].lo > 1u)for (j = 0; j < 3; j++) {
          unsigned d = boxes[b].max[j] - boxes[b].min[j];
          uint64_t score = (uint64_t)d * d * boxes[b].weight;
          if (score > best) {
            best = score;
            bi = b;
            a = j;
          }
        }
    if (!best)break;
    for (i = boxes[bi].lo; i < boxes[bi].hi; i++) {
      k = ids[i];
      weights[cats_gif__axis_v1751(k, a)] += hist[k].count;
    }
    for (k = boxes[bi].min[a]; k < boxes[bi].max[a]; k++) {
      uint64_t twice, delta;
      sum += weights[k];
      twice = (uint64_t)sum * 2u;
      delta = twice > boxes[bi].weight ? twice - boxes[bi].weight : boxes[bi].weight - twice;
      if (delta < diff) {
        diff = delta;
        split = k;
      }
    }
    l = boxes[bi].lo;
    r = boxes[bi].hi;
    while (l < r) {
      if (cats_gif__axis_v1751(ids[l], a) <= split)l++;
      else {
        uint16_t tmp = ids[l];
        ids[l] = ids[--r];
        ids[r] = tmp;
      }
    }
    if (l == boxes[bi].lo || l == boxes[bi].hi)goto fail;
    boxes[c].lo = l;
    boxes[c].hi = boxes[bi].hi;
    boxes[bi].hi = l;
    cats_gif__boxcalc_v1751(boxes + bi, ids, hist);
    cats_gif__boxcalc_v1751(boxes + c, ids, hist);
    c++;
  }
  for (i = 0; i < c; i++) {
    uint64_t sums[3] = {0, 0, 0};
    unsigned z;
    for (z = boxes[i].lo; z < boxes[i].hi; z++)for (j = 0; j < 3; j++)sums[j] += hist[ids[z]].sum[j];
    for (j = 0; j < 3; j++)pal[i * 3u+j] = (uint8_t)((sums[j] + boxes[i].weight / 2u) / boxes[i].weight);
  }
  for (i = 0; i < 32768u; i++)if (hist[i].count) {
      unsigned v[3], best = UINT32_MAX, which = 0;
      for (j = 0; j < 3; j++)v[j] = (hist[i].sum[j] + hist[i].count / 2u) / hist[i].count;
      for (j = 0; j < c; j++) {
        int r = (int)v[0] - pal[3u * j], g = (int)v[1] - pal[3u * j + 1u], b = (int)v[2] - pal[3u * j + 2u];
        unsigned e = (unsigned)(r * r + g * g + b * b);
        if (e < best) {
          best = e;
          which = j;
        }
      }
      map[i] = (uint8_t)which;
    }
  for (p = 0; p < n; p++)idx[p] = map[cats_gif__binid_v1751(rgb + 3u * p)];
  free(hist);
  free(ids);
  free(map);
  *colors = c;
  *lossy = 1;
  return 0;
fail: free(hist);
  free(ids);
  free(map);
  return -1;
}
/* Try a full or cropped reconstructed image. Compact its palette, and try
 * the existing global table too. Holes use a new transparent index only. */
static inline int cats_gif__candidate_v1751(const uint8_t *idx, const uint8_t *pal, const uint8_t *prev, unsigned w, unsigned x0, unsigned y0, unsigned rw, unsigned rh,
    unsigned holes, unsigned delay, const uint8_t *global, unsigned gn, cats_gif__buf_v1751 *best, size_t *best_pixels, unsigned *best_holes)
{
  uint8_t local[768],*pixels = NULL,*mapped = NULL;
  unsigned remap[256], globalmap[256], used[256] = {0};
  unsigned x, y, n = 0, i, j, trans = 256, can = 1;
  size_t count = (size_t)rw * rh, p = 0;
  cats_gif_frame_v1751 f;
  cats_gif__buf_v1751 trial = {NULL, 0, 0, CATS_GIF_MAX_BYTES_V1751};
  int rc = -1;
  for (i = 0; i < 256u; i++)remap[i] = 256u;
  pixels = (uint8_t*)malloc(count);
  mapped = (uint8_t*)malloc(count);
  if (!pixels || !mapped)goto done;
  /* Find used opaque colors first; reserve a transparent slot afterwards. */
  for (y = y0; y < y0 + rh; y++)for (x = x0; x < x0 + rw; x++) {
      size_t at = (size_t)y * w + x;
      unsigned v = idx[at];
      if (holes && !memcmp(pal + 3u * v, prev + 3u * at, 3u))continue;
      if (remap[v] == 256u) {
        remap[v] = n;
        memcpy(local + 3u * n, pal + 3u * v, 3u);
        n++;
      }
    }
  if (holes) {
    if (n == 256u) {
      rc = 0;
      goto done;
    }
    trans = n++;
    memset(local + 3u * trans, 0, 3u);
  }
  if (!n)goto done;
  for (y = y0; y < y0 + rh; y++)for (x = x0; x < x0 + rw; x++) {
      size_t at = (size_t)y * w + x;
      unsigned v = idx[at];
      pixels[p++] = (uint8_t)(holes && !memcmp(pal + 3u * v, prev + 3u * at, 3u) ? trans : remap[v]);
    }
  memset(&f, 0, sizeof(f));
  f.left = (uint16_t)x0;
  f.top = (uint16_t)y0;
  f.width = (uint16_t)rw;
  f.height = (uint16_t)rh;
  f.delay_centiseconds = (uint16_t)delay;
  f.disposal = 1;
  f.transparent_index = holes ? (int)trans : -1;
  f.indices = pixels;
  f.capacity = count;
  f.stride = rw;
  f.palette_rgb = local;
  f.palette_count = n;
  /* Global mapping needs a free index for transparency, including pad colors. */
  for (i = 0; i < n; i++)if (i != trans) {
      for (j = 0; j < gn; j++)if (!memcmp(local + 3u * i, global + 3u * j, 3u))break;
      if (j == gn) {
        can = 0;
        break;
      }
      globalmap[i] = j;
      used[j] = 1;
    }
  if (can && holes) {
    for (j = 0; j < gn && used[j]; j++) {} if (j == gn)can = 0;
    else globalmap[trans] = j;
  }
  if (can) {
    for (p = 0; p < count; p++)mapped[p] = (uint8_t)globalmap[pixels[p]];
    f.indices = mapped;
    f.palette_count = 0;
    f.transparent_index = holes ? (int)globalmap[trans] : -1;
    if (cats_gif__write_frame_v1751(&trial, &f, gn))goto done;
    if (!best->p || trial.n < best->n) {
      free(best->p);
      *best = trial;
      trial.p = NULL;
      trial.n = trial.cap = 0;
      *best_pixels = count;
      *best_holes = holes;
    }
    free(trial.p);
    trial.p = NULL;
    trial.n = trial.cap = 0;
  }
  f.indices = pixels;
  f.palette_count = n;
  f.transparent_index = holes ? (int)trans : -1;
  if (cats_gif__write_frame_v1751(&trial, &f, gn))goto done;
  if (!best->p || trial.n < best->n) {
    free(best->p);
    *best = trial;
    trial.p = NULL;
    *best_pixels = count;
    *best_holes = holes;
  }
  rc = 0;
done: free(trial.p);
  free(pixels);
  free(mapped);
  return rc;
}
/* Packed opaque RGB24 canvases, exact mode or median-cut, optional delta.
 * Full and delta candidates reproduce the SAME quantized canvas. */
static inline int cats_gif_encode_rgb_animation_v1751(const uint8_t *rgb, size_t rgb_n, unsigned w, unsigned h, size_t frames, const uint16_t *delays, unsigned default_delay, int loop, unsigned quantize, unsigned delta, size_t max_bytes, uint8_t **out, size_t *out_n, cats_gif_stats_v1751 *stats)
{
  cats_gif__buf_v1751 b = {NULL, 0, 0, CATS_GIF_MAX_BYTES_V1751}, best = {NULL, 0, 0, CATS_GIF_MAX_BYTES_V1751};
  cats_gif_stats_v1751 st = {0, 0, 0, 0, 0};
  uint8_t *idx = NULL,*prev = NULL, pal[768], global[768] = {0}, end = 0x3b;
  size_t n, f, p, best_pixels = 0;
  unsigned gn = 0, colors, best_holes = 0;
  int lossy;
  if (!rgb || !out || !out_n || !w || !h || w > 65535u || h > 65535u || !frames || frames > CATS_GIF_MAX_FRAMES_V1751 || default_delay > 65535u || loop < -1 || loop > 65535 || quantize > 1u || delta > 1u)return -1;
  n = (size_t)w * h;
  if (n > 16777216u || n > CATS_GIF_MAX_PIXELS_V1751 / frames || rgb_n != n * frames * 3u)return -1;
  if (max_bytes && max_bytes < b.limit)b.limit = max_bytes;
  idx = (uint8_t*)malloc(n);
  prev = (uint8_t*)malloc(n * 3u);
  if (!idx || !prev)goto fail;
  for (f = 0; f < frames; f++) {
    unsigned x, y, x0 = w, y0 = h, x1 = 0, y1 = 0, delay = delays ? delays[f] : default_delay;
    if (cats_gif__quantize_v1751(rgb + f * n * 3u, n, quantize, 256u, idx, pal, &colors, &lossy))goto fail;
    if (lossy)st.quantized_frames++;
    if (!f) {
      gn = 1u << cats_gif__palbits_v1751(colors);
      memcpy(global, pal, colors * 3u);
      if (cats_gif__header_v1751(&b, w, h, global, gn, 0, loop))goto fail;
    }
    if (cats_gif__candidate_v1751(idx, pal, prev, w, 0, 0, w, h, 0, delay, global, gn, &best, &best_pixels, &best_holes))goto fail;
    if (f && delta) {
      for (y = 0; y < h; y++)for (x = 0; x < w; x++) {
          p = (size_t)y * w + x;
          if (memcmp(pal + 3u * idx[p], prev + 3u * p, 3u)) {
            if (x < x0)x0 = x;
            if (y < y0)y0 = y;
            if (x >= x1)x1 = x + 1u;
            if (y >= y1)y1 = y + 1u;
          }
        }
      if (x0 == w) {
        x0 = y0 = 0;
        x1 = y1 = 1;
      }
      if ((x1 - x0 != w || y1 - y0 != h) && cats_gif__candidate_v1751(idx, pal, prev, w, x0, y0, x1 - x0, y1 - y0, 0, delay, global, gn, &best, &best_pixels, &best_holes))goto fail;
      if (cats_gif__candidate_v1751(idx, pal, prev, w, x0, y0, x1 - x0, y1 - y0, 1, delay, global, gn, &best, &best_pixels, &best_holes))goto fail;
    }
    if (cats_gif__append_v1751(&b, best.p, best.n))goto fail;
    st.frames++;
    st.encoded_pixels += best_pixels;
    if (best_pixels < n)st.delta_frames++;
    if (best_holes)st.transparent_frames++;
    free(best.p);
    best.p = NULL;
    best.n = best.cap = 0;
    for (p = 0; p < n; p++)memcpy(prev + 3u * p, pal + 3u * idx[p], 3u);
  }
  if (cats_gif__append_v1751(&b, &end, 1u))goto fail;
  free(idx);
  free(prev);
  *out = b.p;
  *out_n = b.n;
  if (stats) * stats = st;
  return 0;
fail: free(best.p);
  free(b.p);
  free(idx);
  free(prev);
  return -1;
}
/* Full RGBA canvases: reserve transparent index 0 on every frame, use
 * restore-background between frames. Exact mode requires binary alpha and
 * at most 255 opaque colors per frame; quantize mode thresholds at 128.
 * Transparent RGB payload is not preserved (GIF has only one transparent index). */
static inline int cats_gif_encode_rgba_animation_v1751(const uint8_t *rgba, size_t rgba_n, unsigned w, unsigned h, size_t frames, const uint16_t *delays, unsigned default_delay, int loop, unsigned quantize, size_t max_bytes, uint8_t **out, size_t *out_n, cats_gif_stats_v1751 *stats)
{
  cats_gif__buf_v1751 b = {NULL, 0, 0, CATS_GIF_MAX_BYTES_V1751};
  cats_gif_stats_v1751 st = {0, 0, 0, 0, 0};
  uint8_t *idx = NULL,*rgb = NULL,*oi = NULL, pal[768], global[768] = {0}, end = 0x3b;
  size_t n, f, p, opaque, k;
  unsigned colors, gn = 0;
  int lossy;
  if (!rgba || !out || !out_n || !w || !h || w > 65535u || h > 65535u || !frames || frames > CATS_GIF_MAX_FRAMES_V1751 || default_delay > 65535u || loop < -1 || loop > 65535 || quantize > 1u)return -1;
  n = (size_t)w * h;
  if (n > 16777216u || n > CATS_GIF_MAX_PIXELS_V1751 / frames || rgba_n != n * frames * 4u)return -1;
  if (max_bytes && max_bytes < b.limit)b.limit = max_bytes;
  idx = (uint8_t*)malloc(n);
  rgb = (uint8_t*)malloc(n * 3u);
  oi = (uint8_t*)malloc(n);
  if (!idx || !rgb || !oi)goto fail;
  for (f = 0; f < frames; f++) {
    cats_gif_frame_v1751 frame;
    int alpha_loss = 0;
    const uint8_t *src = rgba + f * n * 4u;
    opaque = 0;
    for (p = 0; p < n; p++) {
      unsigned a = src[p * 4u+3u];
      if (a && a != 255u) {
        if (!quantize)goto fail;
        alpha_loss = 1;
      }
      if (a >= 128u) {
        memcpy(rgb + 3u * opaque, src + 4u * p, 3u);
        opaque++;
      }
    }
    memset(pal, 0, sizeof(pal));
    colors = 0;
    lossy = 0;
    if (opaque && cats_gif__quantize_v1751(rgb, opaque, quantize, 255u, oi, pal + 3u, &colors, &lossy))goto fail;
    colors++;
    k = 0;
    for (p = 0; p < n; p++)idx[p] = src[4u * p + 3u] >= 128u ? (uint8_t)(oi[k++] + 1u) : 0u;
    if (!f) {
      gn = 1u << cats_gif__palbits_v1751(colors);
      memcpy(global, pal, colors * 3u);
      if (cats_gif__header_v1751(&b, w, h, global, gn, 0, loop))goto fail;
    }
    memset(&frame, 0, sizeof(frame));
    frame.width = (uint16_t)w;
    frame.height = (uint16_t)h;
    frame.delay_centiseconds = delays ? delays[f] : (uint16_t)default_delay;
    frame.disposal = 2;
    frame.transparent_index = 0;
    frame.indices = idx;
    frame.capacity = n;
    frame.stride = w;
    frame.palette_rgb = pal;
    frame.palette_count = (colors <= gn && !memcmp(pal, global, colors * 3u)) ? 0u : colors;
    if (cats_gif__write_frame_v1751(&b, &frame, gn))goto fail;
    st.frames++;
    st.transparent_frames++;
    st.encoded_pixels += n;
    if (lossy || alpha_loss)st.quantized_frames++;
  }
  if (cats_gif__append_v1751(&b, &end, 1u))goto fail;
  free(idx);
  free(rgb);
  free(oi);
  *out = b.p;
  *out_n = b.n;
  if (stats) * stats = st;
  return 0;
fail: free(idx);
  free(rgb);
  free(oi);
  free(b.p);
  return -1;
}
/* Strict bounded image-data reader. Terminator and EOI are both required. */
static inline int cats_gif__subblocks_v1751(const uint8_t *src, size_t n, size_t *at, cats_gif__buf_v1751 *b)
{
  while (*at < n) {
    unsigned k = src[(*at)++];
    if (!k)return 0;
    if (k > n - *at || (b && cats_gif__append_v1751(b, src + *at, k)))return -1;
    *at += k;
  }
  return -1;
}
static inline int cats_gif__unlzw_v1751(const uint8_t *p, size_t n, unsigned minbits, unsigned colors, uint8_t *dst, unsigned w, unsigned h, unsigned interlace)
{
  uint16_t prefix[4096];
  uint8_t suffix[4096], stack[4096];
  uint32_t bits = 0;
  unsigned filled = 0, cb = minbits + 1u, clear = 1u << minbits, eoi = clear + 1u, next = eoi + 1u, old = 4096, first = 0, started = 0;
  size_t at = 0, produced = 0, total = (size_t)w * h;
  unsigned pass = 0, row = 0, col = 0;
  static const unsigned starts[4] = {0, 4, 2, 1}, steps[4] = {8, 8, 4, 2};
  for (;;) {
    unsigned code, incoming, sp = 0;
    while (filled < cb) {
      if (at >= n)return -1;
      bits |= (uint32_t)p[at++] << filled;
      filled += 8u;
    }
    code = bits & ((1u << cb) -1u);
    bits >>= cb;
    filled -= cb;
    if (code == clear) {
      cb = minbits + 1u;
      next = eoi + 1u;
      old = 4096;
      started = 1;
      continue;
    }
    if (!started)return -1;
    if (code == eoi)return produced == total ? 0 : -1;
    if (code > next || code >= 4096u || (code == next && old == 4096u))return -1;
    incoming = code;
    if (code == next) {
      stack[sp++] = (uint8_t)first;
      code = old;
    }
    while (code >= clear + 2u) {
      if (code >= next || sp >= 4095u)return -1;
      stack[sp++] = suffix[code];
      code = prefix[code];
    }
    if (code >= clear || code >= colors || sp >= 4096u)return -1;
    first = code;
    stack[sp++] = (uint8_t)first;
    if (sp > total - produced)return -1;
    while (sp) {
      uint8_t v = stack[--sp];
      if (interlace) {
        if (pass >= 4u || row >= h)return -1;
        dst[(size_t)row * w + col] = v;
        if (++col == w) {
          col = 0;
          row += steps[pass];
          while (row >= h && ++pass < 4u)row = starts[pass];
        }
      } else dst[produced] = v;
      produced++;
    }
    if (old != 4096u && next < 4096u) {
      prefix[next] = (uint16_t)old;
      suffix[next] = (uint8_t)first;
      next++;
      if (next == (1u << cb) && cb < 12u)cb++;
    }
    old = incoming;
  }
}
static inline int cats_gif_decode_animation_v1751(const uint8_t *src, size_t n, size_t max_pixels, cats_gif_frame_fn_v1751 fn, void *user, cats_gif_info_v1751 *out_info)
{
  cats_gif_info_v1751 info;
  cats_gif_frame_v1751 f;
  size_t at = 13, total = 0;
  uint8_t local[768],*idx = NULL;
  cats_gif__buf_v1751 packed = {NULL, 0, 0, CATS_GIF_MAX_BYTES_V1751};
  unsigned delay = 0, disp = 0;
  int trans = -1, rc = -1;
  if (!src || n < 14u || n > CATS_GIF_MAX_BYTES_V1751 || (memcmp(src, "GIF87a", 6u) && memcmp(src, "GIF89a", 6u)))return -1;
  memset(&info, 0, sizeof(info));
  info.width = (uint16_t)cats_gif__get16_v1751(src + 6);
  info.height = (uint16_t)cats_gif__get16_v1751(src + 8);
  info.loop_count = -1;
  info.background = src[11];
  if (!max_pixels || max_pixels > CATS_GIF_MAX_PIXELS_V1751)max_pixels = CATS_GIF_MAX_PIXELS_V1751;
  if (!info.width || !info.height || (size_t)info.width * info.height > max_pixels)return -1;
  if (src[10] & 0x80u) {
    info.palette_count = 1u << ((src[10] & 7u) +1u);
    if (3u * info.palette_count > n - at || info.background >= info.palette_count)return -1;
    memcpy(info.palette_rgb, src + at, 3u * info.palette_count);
    at += 3u * info.palette_count;
  }
  while (at < n) {
    unsigned tag = src[at++];
    if (tag == 0x3bu) {
      if (!info.frames)goto done;
      if (out_info) * out_info = info;
      rc = 0;
      goto done;
    }
    if (tag == 0x21u) {
      unsigned label;
      if (at >= n)goto done;
      label = src[at++];
      if (label == 0xf9u) {
        if (n - at < 6u || src[at] != 4u || src[at + 5u] || ((src[at + 1u] >> 2u) & 7u) > 3u)goto done;
        disp = (src[at + 1u] >> 2u) & 7u;
        delay = cats_gif__get16_v1751(src + at + 2u);
        trans = src[at + 1u] & 1u ? (int)src[at + 4u] : -1;
        at += 6u;
      } else if (label == 0x01u)goto done; /* plain text is a rendering block; no font rasterizer */
      else {
        if (label == 0xffu && n - at >= 17u && src[at] == 11u && (!memcmp(src + at + 1u, "NETSCAPE2.0", 11u) || !memcmp(src + at + 1u, "ANIMEXTS1.0", 11u)) && src[at + 12u] == 3u && src[at + 13u] == 1u)info.loop_count = (int)cats_gif__get16_v1751(src + at + 14u);
        if (cats_gif__subblocks_v1751(src, n, &at, NULL))goto done;
      }
      continue;
    }
    if (tag != 0x2cu || n - at < 9u || info.frames >= CATS_GIF_MAX_FRAMES_V1751)goto done;
    memset(&f, 0, sizeof(f));
    f.left = (uint16_t)cats_gif__get16_v1751(src + at);
    f.top = (uint16_t)cats_gif__get16_v1751(src + at + 2u);
    f.width = (uint16_t)cats_gif__get16_v1751(src + at + 4u);
    f.height = (uint16_t)cats_gif__get16_v1751(src + at + 6u);
    f.interlaced = (src[at + 8u] & 0x40u) != 0;
    f.palette_count = info.palette_count;
    f.palette_rgb = info.palette_rgb;
    if (src[at + 8u] & 0x80u) {
      f.palette_count = 1u << ((src[at + 8u] & 7u) +1u);
      at += 9u;
      if (3u * f.palette_count > n - at)goto done;
      memcpy(local, src + at, 3u * f.palette_count);
      at += 3u * f.palette_count;
      f.palette_rgb = local;
    } else at += 9u;
    f.transparent_index = trans;
    f.delay_centiseconds = (uint16_t)delay;
    f.disposal = disp;
    if (!f.palette_count || trans >= (int)f.palette_count || !f.width || !f.height || f.left > info.width || f.top > info.height || f.width > info.width - f.left || f.height > info.height - f.top || at >= n)goto done;
    f.capacity = (size_t)f.width * f.height;
    f.stride = f.width;
    if (f.capacity > max_pixels - total)goto done;
    total += f.capacity;
    {
      unsigned mb = src[at++];
      packed.n = 0;
      if (mb < 2u || mb > 8u || cats_gif__subblocks_v1751(src, n, &at, &packed) || !packed.n)goto done;
      idx = (uint8_t*)malloc(f.capacity);
      if (!idx || cats_gif__unlzw_v1751(packed.p, packed.n, mb, f.palette_count, idx, f.width, f.height, f.interlaced))goto done;
    }
    f.indices = idx;
    info.frames++;
    if (fn && fn(user, &info, &f))goto done;
    free(idx);
    idx = NULL;
    delay = disp = 0;
    trans = -1;
  }
done: free(idx);
  free(packed.p);
  return rc;
}
/* Optional RGBA compositor. background=0: transparent canvas/clear;
 * background=1: logical global background color, if present. Disposal 3
 * restores the saved canvas. Callbacks see pixels BEFORE disposal. */
typedef struct cats_gif__rgba_v1751 {
  cats_gif_rgba_fn_v1751 fn;
  void *user;
  uint8_t *canvas,*save;
  size_t bytes, limit, used;
  unsigned bg;
  uint8_t bg_rgba[4];
} cats_gif__rgba_v1751;
static inline int cats_gif__compose_v1751(void *v, const cats_gif_info_v1751 *i, const cats_gif_frame_v1751 *f)
{
  cats_gif__rgba_v1751 *s = (cats_gif__rgba_v1751*)v;
  unsigned x, y;
  size_t p;
  if (!s->canvas) {
    s->bytes = (size_t)i->width * i->height * 4u;
    if (s->bytes > s->limit)return -1;
    s->canvas = (uint8_t*)malloc(s->bytes);
    if (!s->canvas)return -1;
    memset(s->bg_rgba, 0, 4u);
    if (s->bg && i->palette_count) {
      memcpy(s->bg_rgba, i->palette_rgb + 3u * i->background, 3u);
      s->bg_rgba[3] = 255;
    }
    for (p = 0; p < s->bytes; p += 4u)memcpy(s->canvas + p, s->bg_rgba, 4u);
  }
  if (s->bytes > s->limit - s->used)return -1;
  s->used += s->bytes;
  if (f->disposal == 3u) {
    if (!s->save)s->save = (uint8_t *)malloc(s->bytes);
    if (!s->save)return -1;
    memcpy(s->save, s->canvas, s->bytes);
  }
  for (y = 0; y < f->height; y++)for (x = 0; x < f->width; x++) {
      unsigned idx = f->indices[(size_t)y * f->stride + x];
      if ((int)idx != f->transparent_index) {
        p = ((size_t)(f->top + y) * i->width + f->left + x) * 4u;
        memcpy(s->canvas + p, f->palette_rgb + 3u * idx, 3u);
        s->canvas[p + 3u] = 255;
      }
    }
  if (s->fn && s->fn(s->user, i, f, s->canvas, s->bytes))return -1;
  if (f->disposal == 2u)for (y = 0; y < f->height; y++)for (x = 0; x < f->width; x++)memcpy(s->canvas+((size_t)(f->top+y) * i->width+f->left + x) * 4u, s->bg_rgba, 4u);
  if (f->disposal == 3u)memcpy(s->canvas, s->save, s->bytes);
  return 0;
}
static inline int cats_gif_decode_rgba_animation_v1751(const uint8_t *src, size_t n, unsigned background, size_t max_raw, cats_gif_rgba_fn_v1751 fn, void *user, cats_gif_info_v1751 *info)
{
  cats_gif__rgba_v1751 s;
  int rc;
  if (background > 1u)return -1;
  memset(&s, 0, sizeof(s));
  s.bg = background;
  s.fn = fn;
  s.user = user;
  s.limit = max_raw && max_raw < CATS_GIF_MAX_BYTES_V1751 ? max_raw : CATS_GIF_MAX_BYTES_V1751;
  rc = cats_gif_decode_animation_v1751(src, n, 0, cats_gif__compose_v1751, &s, info);
  free(s.canvas);
  free(s.save);
  return rc;
}
#ifdef __cplusplus
}
#endif
#endif


#endif /* CATS_GIF_SINGLE_DISTRIBUTION_V961 */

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
#ifndef CATS_GIF_API_V1
#define CATS_GIF_API_V1

static inline int cats_gif_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  unsigned w, h;
  uint8_t *idx, pal[768];
  uint16_t gw = 0, gh = 0;
  int tr = -1, rc;
  size_t i;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n < 10 || memcmp(src, "GIF8", 4)) {
    return CATS_ERR_FORMAT;
  }
  w = src[6] | src[7] << 8;
  h = src[8] | src[9] << 8;
  rc = cats__image_alloc(out, w, h);
  if (rc) {
    return rc;
  }
  idx = (uint8_t *)malloc((size_t)w * h);
  if (!idx) {
    cats_image_free(out);
    return CATS_ERR_NOMEM;
  }
  if (cats_gif_decode(src, n, idx, (size_t)w * h, pal, &gw, &gh, &tr)) {
    free(idx);
    cats_image_free(out);
    return CATS_ERR_DECODE;
  }
  for (i = 0; i < (size_t)w * h; i++) {
    out->rgba[i * 4] = pal[idx[i] * 3];
    out->rgba[i * 4 + 1] = pal[idx[i] * 3 + 1];
    out->rgba[i * 4 + 2] = pal[idx[i] * 3 + 2];
    out->rgba[i * 4 + 3] = (int)idx[i] == tr ? 0 : 255;
  }
  free(idx);
  return CATS_OK;
}
/* Encoder uses a fixed 3-3-2 palette (no dithering); first frame only. */
static inline int cats_gif_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats_gif_image g;
  cats__buf bf;
  uint8_t pal[768], *idx;
  size_t i, n;
  (void)opt;
  if (!in || !in->rgba || !out || !out_n || !in->width || !in->height) {
    return CATS_ERR_ARG;
  }
  n = (size_t)in->width * in->height;
  idx = (uint8_t *)malloc(n);
  if (!idx) {
    return CATS_ERR_NOMEM;
  }
  for (i = 0; i < 256; i++) {
    pal[i * 3] = (uint8_t)(((i >> 5) & 7) * 255 / 7);
    pal[i * 3 + 1] = (uint8_t)(((i >> 2) & 7) * 255 / 7);
    pal[i * 3 + 2] = (uint8_t)((i & 3) * 255 / 3);
  }
  for (i = 0; i < n; i++) {
    const uint8_t *p = in->rgba + i * 4;
    idx[i] = (uint8_t)((p[0] >> 5) << 5 | (p[1] >> 5) << 2 | p[2] >> 6);
  }
  memset(&g, 0, sizeof g);
  g.width = (uint16_t)in->width;
  g.height = (uint16_t)in->height;
  g.indices = idx;
  g.capacity = n;
  g.stride = in->width;
  g.palette_rgb = pal;
  g.transparent_index = -1;
  memset(&bf, 0, sizeof bf);
  if (cats_gif_encode(&g, cats__buf_sink, &bf)) {
    free(idx);
    free(bf.b);
    return CATS_ERR_ENCODE;
  }
  free(idx);
  *out = bf.b;
  *out_n = bf.n;
  return CATS_OK;
}
#endif /* CATS_GIF_API_V1 */

/* ==== cats common API (end) ==== */
