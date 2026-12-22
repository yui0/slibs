/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * HEIC still-image decoder for HEIF files with HEVC intra-coded items.
 * Supports coded items, derived grids, auxiliary alpha, nclx and clap/irot/imir.
 */
#ifndef CATS_HEIC_H
#define CATS_HEIC_H
#include "cats_hevc.h"
#include "cats_heif.h"

static int cats_heic__picture(cats_heif_items_ctx *c, uint32_t id, cats_hevc_picture *pic,
                              unsigned depth)
{
  const cats_heif_items_item *item = cats_heif_items_find(c, id);
  cats_heif_item data = {0};
  int ret;
  if (!item || depth > 3) return CATS_ERR_FORMAT;
  if (item->type == CATS_HEIF__TAG('h','v','c','1') ||
      item->type == CATS_HEIF__TAG('h','e','v','1')) {
    if (!item->config || cats_heif__location(c->iloc, id, c->source, c->idat, c->source.n, &data))
      return CATS_ERR_FORMAT;
    ret = cats_hevc_decode_hvcc_picture(item->config, item->config_size, data.payload, data.payload_size, pic);
    cats_heif_item_free(&data);
    if (ret) return ret;
  } else if (item->type == CATS_HEIF__TAG('g','r','i','d')) {
    const cats_heif_items_ref *tiles;
    unsigned rows, cols, w, h, tw = 0, th = 0;
    ret = cats_heif_items_grid(c, id, &w, &h, &rows, &cols, &tiles);
    if (ret) return ret == -2 ? CATS_ERR_NOMEM : CATS_ERR_DECODE;
    memset(pic, 0, sizeof *pic);
    for (unsigned i = 0; i < rows * cols; i++) {
      cats_hevc_picture tile = {0};
      unsigned row = i / cols, col = i % cols;
      ret = cats_heic__picture(c, tiles->to[i], &tile, depth + 1);
      if (ret) goto tile_done;
      unsigned sx = tile.chroma_format_idc == 1 || tile.chroma_format_idc == 2;
      unsigned sy = tile.chroma_format_idc == 1;
      unsigned planes = tile.chroma_format_idc ? 3 : 1;
      if (!i) {
        tw = tile.width; th = tile.height;
        if ((cols > 1 && (tw & sx)) || (rows > 1 && (th & sy)) ||
            (uint64_t)tw * (cols - 1) >= w || (uint64_t)th * (rows - 1) >= h ||
            (uint64_t)tw * cols < w || (uint64_t)th * rows < h) {
          ret = CATS_ERR_FORMAT;
          goto tile_done;
        }
        pic->width = w; pic->height = h;
        pic->chroma_format_idc = tile.chroma_format_idc;
        pic->bit_depth_y = tile.bit_depth_y; pic->bit_depth_c = tile.bit_depth_c;
        pic->has_colour = tile.has_colour; pic->full_range = tile.full_range; pic->matrix = tile.matrix;
        for (unsigned p = 0; p < planes; p++) {
          pic->pw[p] = (w + (p ? sx : 0)) >> (p ? sx : 0);
          pic->ph[p] = (h + (p ? sy : 0)) >> (p ? sy : 0);
          pic->stride[p] = pic->pw[p];
          pic->plane[p] = (uint16_t *)malloc((size_t)pic->pw[p] * pic->ph[p] * sizeof(uint16_t));
          if (!pic->plane[p]) {
            ret = CATS_ERR_NOMEM;
            goto tile_done;
          }
        }
      }
      if (tile.width != tw || tile.height != th || tile.chroma_format_idc != pic->chroma_format_idc ||
          tile.bit_depth_y != pic->bit_depth_y || tile.bit_depth_c != pic->bit_depth_c) {
        ret = CATS_ERR_FORMAT;
        goto tile_done;
      }
      for (unsigned p = 0; p < planes; p++) {
        unsigned subx = p ? sx : 0, suby = p ? sy : 0;
        unsigned x0 = col * tw >> subx, y0 = row * th >> suby;
        unsigned copy_w = (tw + subx) >> subx, copy_h = (th + suby) >> suby;
        const uint16_t *src = tile.plane[p] + (size_t)(tile.crop_t >> suby) * tile.stride[p] + (tile.crop_l >> subx);
        if (copy_w > pic->pw[p] - x0) copy_w = pic->pw[p] - x0;
        if (copy_h > pic->ph[p] - y0) copy_h = pic->ph[p] - y0;
        for (unsigned y = 0; y < copy_h; y++)
          memcpy(pic->plane[p] + (size_t)(y0 + y) * pic->stride[p] + x0,
                 src + (size_t)y * tile.stride[p], (size_t)copy_w * sizeof *src);
      }
tile_done:
      cats_hevc_picture_free(&tile);
      if (ret) {
        cats_hevc_picture_free(pic);
        return ret;
      }
    }
  } else {
    return CATS_ERR_UNSUPPORTED;
  }

  if (item->has_nclx) {
    pic->has_colour = 1;
    pic->matrix = item->matrix;
    pic->full_range = item->full_range;
  }
  return CATS_OK;
}

static inline int cats_heic_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  cats_heif_items_ctx *c;
  cats_hevc_picture pic = {0};
  const cats_heif_items_item *primary;
  unsigned alpha = 0, premultiplied = 0;
  int ret;
  if (!src || !out) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  c = (cats_heif_items_ctx *)malloc(sizeof *c);
  if (!c) return CATS_ERR_NOMEM;
  ret = cats_heif_items_parse(c, src, n, 1);
  if (ret) {
    free(c);
    return ret == -2 ? CATS_ERR_NOMEM : CATS_ERR_FORMAT;
  }
  primary = cats_heif_items_find(c, c->primary);
  ret = cats_heic__picture(c, c->primary, &pic, 0);
  if (ret) goto done;
  ret = cats_hevc_picture_to_rgba(&pic, pic.has_colour ? pic.matrix : 6, pic.full_range, out);
  cats_hevc_picture_free(&pic);
  if (ret) goto done;

  for (unsigned i = 0; i < c->nrefs; i++) {
    const cats_heif_items_ref *ref = &c->refs[i];
    if (ref->type != CATS_HEIF__TAG('a','u','x','l')) continue;
    const cats_heif_items_item *item = cats_heif_items_find(c, ref->from);
    if (!item || !item->alpha) continue;
    for (unsigned j = 0; j < ref->nto; j++)
      if (ref->to[j] == c->primary) alpha = ref->from;
  }
  if (alpha) {
    ret = cats_heic__picture(c, alpha, &pic, 0);
    if (ret) goto done;
    if (pic.width != out->width || pic.height != out->height) {
      ret = CATS_ERR_FORMAT;
      goto done;
    }
    for (unsigned i = 0; i < c->nrefs; i++) {
      const cats_heif_items_ref *ref = &c->refs[i];
      if (ref->type == CATS_HEIF__TAG('p','r','e','m') && ref->from == c->primary)
        for (unsigned j = 0; j < ref->nto; j++)
          if (ref->to[j] == alpha) premultiplied = 1;
    }
    /* The HEVC auxiliary alpha plane uses the entire sample range. */
    unsigned max = (1u << pic.bit_depth_y) - 1;
    for (unsigned y = 0; y < out->height; y++) {
      const uint16_t *row = pic.plane[0] + (size_t)(y + pic.crop_t) * pic.stride[0] + pic.crop_l;
      for (unsigned x = 0; x < out->width; x++) {
        uint8_t *px = out->rgba + ((size_t)y * out->width + x) * 4;
        unsigned a = (row[x] * 255u + max / 2) / max;
        px[3] = (uint8_t)a;
        if (premultiplied && a && a < 255)
          for (unsigned k = 0; k < 3; k++) {
            unsigned v = (px[k] * 255u + a / 2) / a;
            px[k] = (uint8_t)(v <= 255 ? v : 255);
          }
      }
    }
  }
  ret = cats_heif_items_transform(primary, &out->rgba, &out->width, &out->height) ? CATS_ERR_NOMEM : CATS_OK;
done:
  cats_hevc_picture_free(&pic);
  free(c);
  if (ret) cats_image_free(out);
  return ret;
}

static inline void cats_heic__put(uint8_t **p, uint32_t v, unsigned bytes)
{
  while (bytes--) *(*p)++ = (uint8_t)(v >> (8 * bytes));
}
static inline uint8_t *cats_heic__box(uint8_t **p, const char *type, int full, uint32_t flags)
{
  uint8_t *start = *p;
  cats_heic__put(p, 0, 4);
  memcpy(*p, type, 4);
  *p += 4;
  if (full) cats_heic__put(p, flags, 4);
  return start;
}
static inline void cats_heic__end(uint8_t **p, uint8_t *start)
{
  uint8_t *q = start;
  cats_heic__put(&q, (uint32_t)(*p - start), 4);
}

/* One HEVC intra picture (8-bit 4:2:0) in a HEIF file. Odd sizes are padded and cropped back by the clap property. Alpha is not kept. */
static inline int cats_heic_image_encode(const cats_image *in, const cats_options *opt,
                                         uint8_t **out, size_t *out_n)
{
  cats_video v;
  uint8_t *padded = NULL, *stream = NULL, *file, *p, *meta, *box, *iprp, *ipco, *extent;
  const uint8_t *nal[3] = {0}, *slice = NULL;
  size_t len[3] = {0}, slice_len = 0, bytes = 0;
  int rc;
  if (!in || !in->rgba || !in->width || !in->height || !out || !out_n) return CATS_ERR_ARG;
  memset(&v, 0, sizeof v);
  v.width = (in->width + 1) & ~1u;
  v.height = (in->height + 1) & ~1u;
  v.frames = 1;
  v.rgba = in->rgba;
  if (v.width != in->width || v.height != in->height) {
    v.rgba = padded = (uint8_t *)malloc((size_t)v.width * v.height * 4);
    if (!padded) return CATS_ERR_NOMEM;
    for (size_t y = 0; y < v.height; y++) {
      const uint8_t *src = in->rgba + (y < in->height ? y : in->height - 1) * in->width * 4;
      uint8_t *dst = padded + y * v.width * 4;
      memcpy(dst, src, (size_t)in->width * 4);
      if (v.width != in->width) memcpy(dst + (size_t)in->width * 4, src + ((size_t)in->width - 1) * 4, 4);
    }
  }
  rc = cats_hevc_video_encode(&v, opt, &stream, &bytes);
  free(padded);
  if (rc) return rc;
  for (size_t i = 0; i + 3 < bytes;) { /* split at start codes */
    size_t start, end;
    if (stream[i] || stream[i + 1] || stream[i + 2] != 1) {
      i++;
      continue;
    }
    start = end = i + 3;
    while (end + 2 < bytes && (stream[end] || stream[end + 1] || stream[end + 2] > 1)) end++;
    if (end + 2 >= bytes) end = bytes;
    unsigned type = (stream[start] >> 1) & 63;
    if (type >= 32 && type <= 34) {
      nal[type - 32] = stream + start;
      len[type - 32] = end - start;
    } else if (type < 32 && !slice) {
      slice = stream + start;
      slice_len = end - start;
    }
    i = end;
  }
  if (!nal[0] || !nal[1] || !nal[2] || !slice || len[1] < 15 || slice_len > UINT32_MAX - 4096 || len[0] + len[1] + len[2] > 2048 ||
      !(file = (uint8_t *)malloc(slice_len + 4096))) {
    free(stream);
    return CATS_ERR_ENCODE;
  }
  p = file;
  box = cats_heic__box(&p, "ftyp", 0, 0);
  memcpy(p, "heic\0\0\0\0mif1heic", 16);
  p += 16;
  cats_heic__end(&p, box);
  meta = cats_heic__box(&p, "meta", 1, 0);
  box = cats_heic__box(&p, "hdlr", 1, 0);
  cats_heic__put(&p, 0, 4);
  memcpy(p, "pict", 4);
  p += 4;
  memset(p, 0, 13);
  p += 13;
  cats_heic__end(&p, box);
  box = cats_heic__box(&p, "pitm", 1, 0);
  cats_heic__put(&p, 1, 2);
  cats_heic__end(&p, box);
  box = cats_heic__box(&p, "iloc", 1, 0);
  cats_heic__put(&p, 0x4400, 2); /* 4-byte offset and length, no base offset */
  cats_heic__put(&p, 1, 2);
  cats_heic__put(&p, 1, 2);
  cats_heic__put(&p, 0, 2);
  cats_heic__put(&p, 1, 2);
  extent = p;
  cats_heic__put(&p, 0, 4);
  cats_heic__put(&p, (uint32_t)slice_len + 4, 4);
  cats_heic__end(&p, box);
  box = cats_heic__box(&p, "iinf", 1, 0);
  cats_heic__put(&p, 1, 2);
  uint8_t *infe = cats_heic__box(&p, "infe", 1, 2u << 24);
  cats_heic__put(&p, 1, 2);
  cats_heic__put(&p, 0, 2);
  memcpy(p, "hvc1", 5);
  p += 5;
  cats_heic__end(&p, infe);
  cats_heic__end(&p, box);
  iprp = cats_heic__box(&p, "iprp", 0, 0);
  ipco = cats_heic__box(&p, "ipco", 0, 0);
  box = cats_heic__box(&p, "hvcC", 0, 0);
  cats_heic__put(&p, 1, 1);
  {
    /* undo emulation prevention while copying general_profile .. general_level_idc */
    size_t at = 3, got = 0, zeros = 0;
    while (got < 12 && at < len[1]) {
      uint8_t b = nal[1][at++];
      if (zeros >= 2 && b == 3) {
        zeros = 0;
        continue;
      }
      zeros = b ? 0 : zeros + 1;
      p[got++] = b;
    }
  }
  p += 12;
  cats_heic__put(&p, 0xf000, 2);
  cats_heic__put(&p, 0xfc, 1);
  cats_heic__put(&p, 0xfd, 1); /* 4:2:0 */
  cats_heic__put(&p, 0xf8, 1); /* 8 bit */
  cats_heic__put(&p, 0xf8, 1);
  cats_heic__put(&p, 0, 2);
  cats_heic__put(&p, 0x0f, 1); /* one temporal layer, 4-byte lengths */
  cats_heic__put(&p, 3, 1);
  for (unsigned i = 0; i < 3; i++) {
    cats_heic__put(&p, 0x80 | (32 + i), 1);
    cats_heic__put(&p, 1, 2);
    cats_heic__put(&p, (uint32_t)len[i], 2);
    memcpy(p, nal[i], len[i]);
    p += len[i];
  }
  cats_heic__end(&p, box);
  box = cats_heic__box(&p, "ispe", 1, 0);
  cats_heic__put(&p, v.width, 4);
  cats_heic__put(&p, v.height, 4);
  cats_heic__end(&p, box);
  box = cats_heic__box(&p, "pixi", 1, 0);
  cats_heic__put(&p, 0x03080808, 4);
  cats_heic__end(&p, box);
  box = cats_heic__box(&p, "colr", 0, 0);
  memcpy(p, "nclx\0\1\0\15\0\6\0", 11); /* BT.709 primaries, sRGB, BT.601 matrix, limited range */
  p += 11;
  cats_heic__end(&p, box);
  int crop = v.width != in->width || v.height != in->height;
  if (crop) {
    box = cats_heic__box(&p, "clap", 0, 0);
    cats_heic__put(&p, in->width, 4);
    cats_heic__put(&p, 1, 4);
    cats_heic__put(&p, in->height, 4);
    cats_heic__put(&p, 1, 4);
    cats_heic__put(&p, (uint32_t)-(int32_t)(v.width - in->width), 4); /* centre offset: half the padding, to the left and up */
    cats_heic__put(&p, 2, 4);
    cats_heic__put(&p, (uint32_t)-(int32_t)(v.height - in->height), 4);
    cats_heic__put(&p, 2, 4);
    cats_heic__end(&p, box);
  }
  cats_heic__end(&p, ipco);
  box = cats_heic__box(&p, "ipma", 1, 0);
  cats_heic__put(&p, 1, 4);
  cats_heic__put(&p, 1, 2);
  cats_heic__put(&p, crop ? 5 : 4, 1);
  cats_heic__put(&p, 0x81020304, 4);
  if (crop) cats_heic__put(&p, 0x85, 1);
  cats_heic__end(&p, box);
  cats_heic__end(&p, iprp);
  cats_heic__end(&p, meta);
  box = cats_heic__box(&p, "mdat", 0, 0);
  cats_heic__put(&extent, (uint32_t)(p - file), 4);
  cats_heic__put(&p, (uint32_t)slice_len, 4);
  memcpy(p, slice, slice_len);
  p += slice_len;
  cats_heic__end(&p, box);
  free(stream);
  *out = file;
  *out_n = (size_t)(p - file);
  return CATS_OK;
}
#endif /* CATS_HEIC_H */
