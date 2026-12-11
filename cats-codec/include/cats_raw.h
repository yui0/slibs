/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Camera RAW preview decoder: Canon CR2/CR3, Nikon NEF/NRW, Sony ARW/SR2/SRF, Olympus ORF, Panasonic RW2/RAW,
 * Pentax PEF, Samsung SRW, Fujifilm RAF, Leica, Hasselblad 3FR, Kodak and other TIFF-based RAW files.
 * The largest embedded full-colour JPEG preview is decoded. Demosaicing of the sensor data is not performed
 * (use cats_dng.h for DNG). TIFF containers are walked structurally (IFD0, IFD1, SubIFDs, Exif IFD, Nikon
 * preview IFD); anything else falls back to a validated scan for embedded JPEG streams.
 * Usage: cats_raw_image_decode(src, n, &img) -> RGBA8, cats_raw_detect(src, n).
 */
#ifndef CATS_RAW_H
#define CATS_RAW_H
#include "cats_jpeg.h"
#include "cats_dng.h"

#define CATS_RAW__MAX_CAND 64

typedef struct { size_t off, len; } cats_raw__cand;
typedef struct {
  const uint8_t *d;
  size_t n;
  int be;
  cats_raw__cand c[CATS_RAW__MAX_CAND];
  unsigned nc;
  size_t seen[128];
  unsigned nseen;
  unsigned orientation;
} cats_raw__ctx;

static inline unsigned cats_raw__u16(const cats_raw__ctx *x, size_t o)
{
  return x->be ? ((unsigned)x->d[o] << 8) | x->d[o + 1] : ((unsigned)x->d[o + 1] << 8) | x->d[o];
}

static inline uint32_t cats_raw__u32(const cats_raw__ctx *x, size_t o)
{
  return x->be ? ((uint32_t)x->d[o] << 24) | ((uint32_t)x->d[o + 1] << 16) | ((uint32_t)x->d[o + 2] << 8) | x->d[o + 3]
               : ((uint32_t)x->d[o + 3] << 24) | ((uint32_t)x->d[o + 2] << 16) | ((uint32_t)x->d[o + 1] << 8) | x->d[o];
}

static void cats_raw__add(cats_raw__ctx *x, size_t off, size_t len)
{
  if (x->nc >= CATS_RAW__MAX_CAND || off >= x->n || len < 128 || len > x->n - off) return;
  if (x->d[off] != 0xff || x->d[off + 1] != 0xd8) return;
  for (unsigned i = 0; i < x->nc; i++) if (x->c[i].off == off) return;
  x->c[x->nc].off = off; x->c[x->nc].len = len; x->nc++;
}

/* value of a SHORT/LONG entry element i; returns 0 when not representable */
static int cats_raw__val(const cats_raw__ctx *x, size_t e, unsigned i, uint32_t *v)
{
  unsigned type = cats_raw__u16(x, e + 2);
  uint32_t count = cats_raw__u32(x, e + 4);
  unsigned sz = type == 3 ? 2 : type == 4 ? 4 : 0;
  size_t base;
  if (!sz || i >= count) return 0;
  base = (size_t)sz * count <= 4 ? e + 8 : cats_raw__u32(x, e + 8);
  if (base > x->n || (size_t)sz * (i + 1) > x->n - base) return 0;
  *v = sz == 2 ? cats_raw__u16(x, base + 2 * i) : cats_raw__u32(x, base + 4 * i);
  return 1;
}

/* walk an IFD located at off; base is the offset origin (0 for plain TIFF, makernote start for Nikon) */
static void cats_raw__ifd(cats_raw__ctx *x, size_t base, size_t off, unsigned depth, int chain)
{
  while (off && depth < 6 && off + 2 <= x->n - 0 && off >= base) {
    unsigned count, i;
    uint32_t jpg_off = 0, jpg_len = 0, comp = 0, so = 0, sl = 0, next;
    size_t e0;
    for (i = 0; i < x->nseen; i++) if (x->seen[i] == off) return;
    if (x->nseen < 128) x->seen[x->nseen++] = off;
    count = cats_raw__u16(x, off);
    if (!count || count > 1000 || off + 2 + (size_t)count * 12 + 4 > x->n) return;
    e0 = off + 2;
    for (i = 0; i < count; i++) {
      size_t e = e0 + (size_t)i * 12;
      unsigned tag = cats_raw__u16(x, e);
      uint32_t v;
      switch (tag) {
        case 0x103: if (cats_raw__val(x, e, 0, &v)) comp = v; break;
        case 0x111: if (cats_raw__val(x, e, 0, &v)) so = v; break;
        case 0x117: if (cats_raw__val(x, e, 0, &v)) sl = v; break;
        case 0x201: if (cats_raw__val(x, e, 0, &v)) jpg_off = v; break;
        case 0x202: if (cats_raw__val(x, e, 0, &v)) jpg_len = v; break;
        case 0x112: if (depth == 0 && cats_raw__val(x, e, 0, &v) && v >= 1 && v <= 8) x->orientation = v; break;
        default: break;
      }
    }
    if (jpg_off && jpg_len) cats_raw__add(x, base + jpg_off, jpg_len);
    if ((comp == 6 || comp == 7) && so && sl) cats_raw__add(x, base + so, sl);
    for (i = 0; i < count; i++) {
      size_t e = e0 + (size_t)i * 12;
      unsigned tag = cats_raw__u16(x, e);
      uint32_t v, k, cnt = cats_raw__u32(x, e + 4);
      if (tag == 0x14a) {
        for (k = 0; k < cnt && k < 16; k++) if (cats_raw__val(x, e, k, &v)) cats_raw__ifd(x, base, base + v, depth + 1, 1);
      } else if (tag == 0x8769) {
        if (cats_raw__val(x, e, 0, &v)) cats_raw__ifd(x, base, base + v, depth + 1, 0);
      } else if (tag == 0x927c) {
        /* MakerNote: Nikon type 3 embeds a TIFF header with a preview IFD (tag 0x11) */
        uint32_t len = cnt, mo = cnt > 4 ? cats_raw__u32(x, e + 8) : 0;
        if (mo && len > 18 && mo < x->n && len <= x->n - mo && !memcmp(x->d + mo, "Nikon\0", 6)) {
          cats_raw__ctx sub = *x;
          size_t nb = (size_t)mo + 10;
          sub.be = x->d[nb] == 'M';
          if (nb + 8 <= x->n && (sub.be || x->d[nb] == 'I')) {
            size_t io = nb + cats_raw__u32(&sub, nb + 4);
            sub.nseen = 0; sub.nc = 0;
            if (io + 2 <= x->n) {
              unsigned sc = cats_raw__u16(&sub, io);
              for (unsigned j = 0; j < sc && io + 2 + (size_t)(j + 1) * 12 <= x->n; j++) {
                size_t se = io + 2 + (size_t)j * 12;
                if (cats_raw__u16(&sub, se) == 0x11 && cats_raw__val(&sub, se, 0, &v)) cats_raw__ifd(&sub, nb, nb + v, depth + 1, 0);
              }
            }
            for (unsigned j = 0; j < sub.nc; j++) cats_raw__add(x, sub.c[j].off, sub.c[j].len);
          }
        }
      }
    }
    if (!chain) return;
    next = cats_raw__u32(x, e0 + (size_t)count * 12);
    off = next ? base + next : 0;
    depth++;
  }
}

/* JPEG stream length by walking to the final EOI after the last SOS (fallback scan) */
static int cats_raw__scan(cats_raw__ctx *x)
{
  size_t i, last = 0;
  for (i = 0; i + 4 < x->n && x->nc < CATS_RAW__MAX_CAND; i++) {
    if (x->d[i] == 0xff && x->d[i + 1] == 0xd8 && x->d[i + 2] == 0xff && (x->d[i + 3] == 0xe0 || x->d[i + 3] == 0xe1 || x->d[i + 3] == 0xdb)) {
      size_t j;
      /* end = last EOI before the next plausible SOI (or EOF) */
      for (j = i + 2; j + 1 < x->n; j++) {
        if (x->d[j] == 0xff && x->d[j + 1] == 0xd9) last = j + 2;
        if (x->d[j] == 0xff && x->d[j + 1] == 0xd8 && x->d[j + 2] == 0xff && j > i + 2 && last > i) break;
      }
      if (last > i) cats_raw__add(x, i, last - i);
    }
  }
  return x->nc ? 0 : -1;
}

static int cats_raw__header(cats_raw__ctx *x)
{
  const uint8_t *s = x->d;
  if (x->n < 16) return 0;
  if (!memcmp(s, "II*\0", 4) || !memcmp(s, "IIRO", 4) || !memcmp(s, "IIRS", 4) || !memcmp(s, "IIU\0", 4)) { x->be = 0; return 1; }
  if (!memcmp(s, "MM\0*", 4) || !memcmp(s, "MMOR", 4)) { x->be = 1; return 1; }
  return 0;
}

/* IFD0 Make string starts with a known camera maker */
static int cats_raw__make_known(cats_raw__ctx *x)
{
  static const char *const makers[] = {"Canon", "NIKON", "SONY", "OLYMPUS", "OM Digital", "PENTAX", "RICOH", "SAMSUNG", "Panasonic", "LEICA",
                                       "FUJIFILM", "Hasselblad", "Kodak", "KODAK", "Minolta", "KONICA", "SIGMA", "Phase One", "Mamiya", "Epson", "EPSON"};
  size_t off = cats_raw__u32(x, 4), e;
  unsigned count, i;
  if (off + 2 > x->n) return 0;
  count = cats_raw__u16(x, off);
  if (!count || count > 1000 || off + 2 + (size_t)count * 12 > x->n) return 0;
  for (i = 0; i < count; i++) {
    e = off + 2 + (size_t)i * 12;
    if (cats_raw__u16(x, e) == 0x10f && cats_raw__u16(x, e + 2) == 2) {
      uint32_t len = cats_raw__u32(x, e + 4), vo = len <= 4 ? (uint32_t)e + 8 : cats_raw__u32(x, e + 8);
      if (vo >= x->n || len > x->n - vo) return 0;
      for (unsigned k = 0; k < sizeof makers / sizeof *makers; k++) {
        size_t ml = strlen(makers[k]);
        if (len >= ml && !strncmp((const char *)x->d + vo, makers[k], ml)) return 1;
      }
      return 0;
    }
  }
  return 0;
}

static inline int cats_raw_detect(const uint8_t *src, size_t n)
{
  cats_raw__ctx x;
  if (!src || n < 16) return 0;
  if (!memcmp(src, "FUJIFILMCCD-RAW", 15)) return 1;
  if (!memcmp(src + 4, "ftyp", 4) && !memcmp(src + 8, "crx ", 4)) return 1;
  memset(&x, 0, sizeof x);
  x.d = src; x.n = n;
  if (!cats_raw__header(&x) || cats_dng_detect(src, n)) return 0;
  if (!memcmp(src, "IIRO", 4) || !memcmp(src, "IIRS", 4) || !memcmp(src, "MMOR", 4) || !memcmp(src, "IIU\0", 4)) return 1;
  if (src[8] == 'C' && src[9] == 'R') return 1; /* Canon CR2 */
  if (!cats_raw__make_known(&x)) return 0;
  /* a plain TIFF from a camera maker is not RAW: require an embedded JPEG preview */
  {
    cats_raw__ctx *w = (cats_raw__ctx *)calloc(1, sizeof *w);
    int found;
    if (!w) return 0;
    w->d = src; w->n = n; w->be = x.be;
    cats_raw__ifd(w, 0, cats_raw__u32(w, 4), 0, 1);
    found = w->nc != 0;
    free(w);
    return found;
  }
}

static int cats_raw__decode_cand(const cats_raw__ctx *x, const cats_raw__cand *c, cats_image *out)
{
  cats_image im;
  int r = cats_jpeg_image_decode(x->d + c->off, c->len, &im);
  if (r != CATS_OK) return r;
  if (im.width < 64 || im.height < 64) { cats_image_free(&im); return CATS_ERR_DECODE; }
  *out = im;
  return CATS_OK;
}

static inline int cats_raw_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  cats_raw__ctx *x;
  int r = CATS_ERR_UNSUPPORTED;
  unsigned best = 0, i, j;
  cats_image im;
  if (!src || !out) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  if (!cats_raw_detect(src, n)) return CATS_ERR_FORMAT;
  x = (cats_raw__ctx *)calloc(1, sizeof *x);
  if (!x) return CATS_ERR_NOMEM;
  x->d = src; x->n = n;
  if (!memcmp(src, "FUJIFILMCCD-RAW", 15)) {
    /* big-endian offset/length of the embedded JPEG at 84 / 88 */
    if (n >= 92) {
      size_t off = ((size_t)src[84] << 24) | (src[85] << 16) | (src[86] << 8) | src[87];
      size_t len = ((size_t)src[88] << 24) | (src[89] << 16) | (src[90] << 8) | src[91];
      cats_raw__add(x, off, len);
    }
  } else if (cats_raw__header(x)) {
    cats_raw__ifd(x, 0, cats_raw__u32(x, 4), 0, 1);
  }
  if (!x->nc) cats_raw__scan(x);
  /* try candidates from largest to smallest until one decodes */
  for (i = 0; i < x->nc; i++) {
    unsigned pick = CATS_RAW__MAX_CAND;
    for (j = 0; j < x->nc; j++) {
      if (x->c[j].len == 0) continue;
      if (pick == CATS_RAW__MAX_CAND || x->c[j].len > x->c[pick].len) pick = j;
    }
    if (pick == CATS_RAW__MAX_CAND) break;
    r = cats_raw__decode_cand(x, &x->c[pick], &im);
    if (r == CATS_OK) { best = 1; break; }
    x->c[pick].len = 0;
  }
  if (best) *out = im;
  else if (r != CATS_ERR_NOMEM) r = CATS_ERR_UNSUPPORTED;
  free(x);
  return best ? CATS_OK : r;
}

static inline int cats_raw_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  (void)in; (void)opt; (void)out; (void)out_n;
  return CATS_ERR_UNSUPPORTED;
}
#endif /* CATS_RAW_H */
