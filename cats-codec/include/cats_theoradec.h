/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_theoradec.h - complete Theora I decoder (header/setup parsing, intra and
 * inter frames, golden frame, 4:2:0 / 4:2:2 / 4:4:4, loop filter), C99 header-only.
 * Unlike cats_theora.h (keyframe seed packets only) this decodes arbitrary
 * Theora streams. It is the engine behind libs/theoradec.c (libtheoradec ABI).
 *
 * Basic usage:
 *	cats_thdec_info info; cats_thdec_setup *setup = NULL; cats_thdec *dec;
 *	cats_thdec_info_init(&info);
 *	// feed the 3 header packets (identification, comment, setup)
 *	cats_thdec_headerin(&info, NULL, &setup, pkt, n);
 *	dec = cats_thdec_new(&info, setup);
 *	cats_thdec_packetin(dec, pkt, n, &granulepos);
 *	cats_thdec_frame(dec, planes, strides);   // planes are bottom-up: use negative stride
 *	cats_thdec_free(dec); cats_thdec_setup_free(setup);
 */
#ifndef CATS_THEORADEC_H
#define CATS_THEORADEC_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define CATS_THDEC_EFAULT (-1)
#define CATS_THDEC_EINVAL (-10)
#define CATS_THDEC_EBADHEADER (-20)
#define CATS_THDEC_ENOTFORMAT (-21)
#define CATS_THDEC_EVERSION (-22)
#define CATS_THDEC_EIMPL (-23)
#define CATS_THDEC_EBADPACKET (-24)
#define CATS_THDEC_DUPFRAME 1

typedef struct {
  unsigned char version_major, version_minor, version_subminor;
  uint32_t frame_width, frame_height, pic_width, pic_height, pic_x, pic_y;
  uint32_t fps_numerator, fps_denominator, aspect_numerator, aspect_denominator;
  int colorspace, pixel_fmt, target_bitrate, quality, keyframe_granule_shift;
} cats_thdec_info;

typedef struct {
  char **user_comments;
  int *comment_lengths;
  int comments;
  char *vendor;
} cats_thdec_comment;

typedef struct cats_thdec_setup {
  uint8_t lflim[64];
  uint16_t acs[64], dcs[64];
  int nbm;
  uint8_t bm[384][64];
  int nqr[2][3];
  uint8_t qrs[2][3][64];
  uint16_t qrb[2][3][65];
  int16_t huff[80][64][2]; /* node child: >=0 node index, <0 leaf token = -v-1 */
} cats_thdec_setup;

typedef struct {
  const uint8_t *p;
  size_t n, pos; /* pos in bits */
} cats_thbr;
static inline uint32_t cats_thbr_read(cats_thbr *b, int n)
{
  uint32_t v = 0;
  while (n > 0) {
    size_t byte = b->pos >> 3;
    int avail = 8 - (int)(b->pos & 7), take = n < avail ? n : avail;
    unsigned cur = byte < b->n ? b->p[byte] : 0;
    v = (v << take) | ((cur >> (avail - take)) & ((1u << take) - 1));
    b->pos += (size_t)take;
    n -= take;
  }
  return v;
}
static inline unsigned cats_thbr_bit(cats_thbr *b)
{
  size_t byte = b->pos >> 3;
  unsigned v = byte < b->n ? (b->p[byte] >> (7 - (b->pos & 7))) & 1u : 0;
  b->pos++;
  return v;
}
static inline int cats_thbr_eof(const cats_thbr *b) { return b->pos > b->n * 8 + 64; }

static inline void cats_thdec_info_init(cats_thdec_info *i) { memset(i, 0, sizeof *i); }
static inline void cats_thdec_info_clear(cats_thdec_info *i) { memset(i, 0, sizeof *i); }
static inline void cats_thdec_comment_init(cats_thdec_comment *c) { memset(c, 0, sizeof *c); }
static inline void cats_thdec_comment_clear(cats_thdec_comment *c)
{
  int i;
  if (!c) return;
  for (i = 0; i < c->comments; i++) free(c->user_comments[i]);
  free(c->user_comments);
  free(c->comment_lengths);
  free(c->vendor);
  memset(c, 0, sizeof *c);
}
static inline void cats_thdec_setup_free(cats_thdec_setup *s) { free(s); }
static inline unsigned cats_thdec__ilog(unsigned v)
{
  unsigned r = 0;
  while (v) {
    r++;
    v >>= 1;
  }
  return r;
}
static inline int cats_thdec__tree(cats_thbr *b, cats_thdec_setup *s, int t, int *nn, int depth)
{
  /* returns node index (>=0) or leaf encoding (<0); -1000 on error */
  int idx;
  if (depth > 32 || cats_thbr_eof(b)) return -1000;
  if (cats_thbr_bit(b)) {
    int tok = (int)cats_thbr_read(b, 5);
    return -tok - 1;
  }
  if (*nn >= 64) return -1000;
  idx = (*nn)++;
  {
    int a = cats_thdec__tree(b, s, t, nn, depth + 1), c;
    if (a == -1000) return -1000;
    s->huff[t][idx][0] = (int16_t)a;
    c = cats_thdec__tree(b, s, t, nn, depth + 1);
    if (c == -1000) return -1000;
    s->huff[t][idx][1] = (int16_t)c;
  }
  return idx;
}
static inline uint32_t cats_thdec__le32(const uint8_t *p) { return p[0] | (p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
/* Feed one header packet. Returns the number of header packets still expected after this
 * one plus one (3,2,1) like libtheora, or a negative CATS_THDEC_E* code. */
static inline int cats_thdec_headerin(cats_thdec_info *info, cats_thdec_comment *tc, cats_thdec_setup **setup,
    const uint8_t *p, size_t n)
{
  cats_thbr b;
  int type;
  if (!info || !setup || (!p && n)) return CATS_THDEC_EFAULT;
  if (n < 7 || !(p[0] & 0x80)) {
    return CATS_THDEC_ENOTFORMAT; /* data packet */
  }
  if (memcmp(p + 1, "theora", 6)) return CATS_THDEC_ENOTFORMAT;
  type = p[0];
  b.p = p + 7;
  b.n = n - 7;
  b.pos = 0;
  if (type == 0x80) {
    unsigned maj, min, rev;
    if (info->frame_width) return CATS_THDEC_EBADHEADER;
    if (n < 42) return CATS_THDEC_EBADHEADER;
    maj = cats_thbr_read(&b, 8);
    min = cats_thbr_read(&b, 8);
    rev = cats_thbr_read(&b, 8);
    if (maj > 3 || (maj == 3 && min > 2)) return CATS_THDEC_EVERSION;
    if (maj < 3) return CATS_THDEC_EVERSION;
    info->version_major = (unsigned char)maj;
    info->version_minor = (unsigned char)min;
    info->version_subminor = (unsigned char)rev;
    info->frame_width = cats_thbr_read(&b, 16) << 4;
    info->frame_height = cats_thbr_read(&b, 16) << 4;
    info->pic_width = cats_thbr_read(&b, 24);
    info->pic_height = cats_thbr_read(&b, 24);
    info->pic_x = cats_thbr_read(&b, 8);
    info->pic_y = cats_thbr_read(&b, 8);
    info->fps_numerator = cats_thbr_read(&b, 32);
    info->fps_denominator = cats_thbr_read(&b, 32);
    info->aspect_numerator = cats_thbr_read(&b, 24);
    info->aspect_denominator = cats_thbr_read(&b, 24);
    info->colorspace = (int)cats_thbr_read(&b, 8);
    info->target_bitrate = (int)cats_thbr_read(&b, 24);
    info->quality = (int)cats_thbr_read(&b, 6);
    info->keyframe_granule_shift = (int)cats_thbr_read(&b, 5);
    info->pixel_fmt = (int)cats_thbr_read(&b, 2);
    if (!info->frame_width || !info->frame_height || info->pic_width > info->frame_width || info->pic_height > info->frame_height ||
        info->pic_x > info->frame_width - info->pic_width || info->pic_y > info->frame_height - info->pic_height || info->pixel_fmt == 1) {
      memset(info, 0, sizeof *info);
      return CATS_THDEC_EBADHEADER;
    }
    return 3;
  }
  if (!info->frame_width) return CATS_THDEC_EBADHEADER;
  if (type == 0x81) {
    uint32_t len, cnt, i;
    size_t pos = 7;
    if (!tc) return 2;
    if (pos + 4 > n) return CATS_THDEC_EBADHEADER;
    len = cats_thdec__le32(p + pos);
    pos += 4;
    if (len > n - pos) return CATS_THDEC_EBADHEADER;
    cats_thdec_comment_clear(tc);
    tc->vendor = (char *)malloc(len + 1);
    if (!tc->vendor) return CATS_THDEC_EFAULT;
    memcpy(tc->vendor, p + pos, len);
    tc->vendor[len] = 0;
    pos += len;
    if (pos + 4 > n) return CATS_THDEC_EBADHEADER;
    cnt = cats_thdec__le32(p + pos);
    pos += 4;
    if (cnt > (n - pos) / 4 || cnt > 100000) return CATS_THDEC_EBADHEADER;
    tc->user_comments = (char **)calloc(cnt ? cnt : 1, sizeof(char *));
    tc->comment_lengths = (int *)calloc(cnt ? cnt : 1, sizeof(int));
    if (!tc->user_comments || !tc->comment_lengths) return CATS_THDEC_EFAULT;
    for (i = 0; i < cnt; i++) {
      if (pos + 4 > n) return CATS_THDEC_EBADHEADER;
      len = cats_thdec__le32(p + pos);
      pos += 4;
      if (len > n - pos) return CATS_THDEC_EBADHEADER;
      tc->user_comments[i] = (char *)malloc(len + 1);
      if (!tc->user_comments[i]) return CATS_THDEC_EFAULT;
      memcpy(tc->user_comments[i], p + pos, len);
      tc->user_comments[i][len] = 0;
      tc->comment_lengths[i] = (int)len;
      tc->comments = (int)i + 1;
      pos += len;
    }
    return 2;
  }
  if (type == 0x82) {
    cats_thdec_setup *s;
    unsigned nbits, i, qti, pli, nbm;
    int t;
    if (*setup) return CATS_THDEC_EBADHEADER;
    s = (cats_thdec_setup *)calloc(1, sizeof *s);
    if (!s) return CATS_THDEC_EFAULT;
    nbits = cats_thbr_read(&b, 3);
    for (i = 0; i < 64; i++) s->lflim[i] = (uint8_t)cats_thbr_read(&b, (int)nbits);
    nbits = cats_thbr_read(&b, 4) + 1;
    for (i = 0; i < 64; i++) s->acs[i] = (uint16_t)cats_thbr_read(&b, (int)nbits);
    nbits = cats_thbr_read(&b, 4) + 1;
    for (i = 0; i < 64; i++) s->dcs[i] = (uint16_t)cats_thbr_read(&b, (int)nbits);
    nbm = cats_thbr_read(&b, 9) + 1;
    s->nbm = (int)nbm;
    if (nbm > 384) goto bad;
    for (i = 0; i < nbm; i++) {
      unsigned j;
      for (j = 0; j < 64; j++) s->bm[i][j] = (uint8_t)cats_thbr_read(&b, 8);
    }
    for (qti = 0; qti < 2; qti++) {
      for (pli = 0; pli < 3; pli++) {
        unsigned newqr = 1;
        if (qti > 0 || pli > 0) newqr = cats_thbr_bit(&b);
        if (!newqr) {
          unsigned rpqr = 0, qtj, plj;
          if (qti > 0) rpqr = cats_thbr_bit(&b);
          if (rpqr) {
            if (qti == 0) goto bad;
            qtj = qti - 1;
            plj = pli;
          } else {
            qtj = (3 * qti + pli - 1) / 3;
            plj = (pli + 2) % 3;
          }
          s->nqr[qti][pli] = s->nqr[qtj][plj];
          memcpy(s->qrs[qti][pli], s->qrs[qtj][plj], sizeof s->qrs[0][0]);
          memcpy(s->qrb[qti][pli], s->qrb[qtj][plj], sizeof s->qrb[0][0]);
        } else {
          unsigned qri = 0, qi = 0, bits = cats_thdec__ilog(nbm - 1);
          s->qrb[qti][pli][0] = (uint16_t)cats_thbr_read(&b, (int)bits);
          if (s->qrb[qti][pli][0] >= nbm) goto bad;
          do {
            unsigned sz = cats_thbr_read(&b, (int)cats_thdec__ilog(62 - qi)) + 1;
            s->qrs[qti][pli][qri] = (uint8_t)sz;
            qi += sz;
            qri++;
            s->qrb[qti][pli][qri] = (uint16_t)cats_thbr_read(&b, (int)bits);
            if (s->qrb[qti][pli][qri] >= nbm || qri >= 63) goto bad;
          } while (qi < 63);
          if (qi > 63) goto bad;
          s->nqr[qti][pli] = (int)qri;
        }
      }
    }
    for (t = 0; t < 80; t++) {
      int nn = 0, root = cats_thdec__tree(&b, s, t, &nn, 0);
      if (root == -1000) goto bad;
      if (root < 0) {
        /* degenerate single-leaf tree: make a node that yields the token on either bit */
        s->huff[t][0][0] = s->huff[t][0][1] = (int16_t)root;
      } else if (root != 0) goto bad;
    }
    if (cats_thbr_eof(&b)) goto bad;
    *setup = s;
    return 1;
bad:
    free(s);
    return CATS_THDEC_EBADHEADER;
  }
  return CATS_THDEC_EBADHEADER;
}

/* ------------------------------------------------------------------ decoder */
typedef struct {
  int w, h;      /* plane size in pixels */
  uint8_t *d;    /* bottom-up: row 0 is the bottom row */
} cats_thplane;
typedef struct {
  cats_thplane pl[3];
  uint8_t *mem;
} cats_thframe;

typedef struct cats_thdec {
  cats_thdec_info info;
  cats_thdec_setup *setup; /* owned copy */
  int nfx[3], nfy[3];      /* fragments per plane */
  int nfrags, nmbs, nsbs;
  int pf;
  int *fidx[3];            /* [plane][y*nfx+x] -> coded-order index */
  int *fx, *fy, *fpl;      /* per fragment */
  int *sbf;                /* [nsbs*16] */
  int *mbf;                /* [nmbs*12] frag indices (4 luma, 4 cb, 4 cr; -1 none) */
  int nmbc;                /* chroma frags per MB per plane */
  uint8_t *coded, *fqii;
  int8_t *fmode;           /* mode of the macroblock that owns the fragment */
  int16_t *fmv;            /* [nfrags*2] */
  int16_t *coef;           /* [nfrags*64] zigzag order, quantized */
  uint8_t *tis;
  int8_t *mbmode;
  cats_thframe fr[3];      /* 0 = current, 1 = previous, 2 = golden */
  int64_t granpos;
  int frames;
  int pplevel;
  uint16_t dq[3][2][3][64];/* [qii][qti][pli][zzi] */
  int dqvalid[3];
  int have_golden;
} cats_thdec;

static const uint8_t cats_thdec_zigzag[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
static const uint8_t cats_thdec_hilbert[16][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}, {0, 2}, {0, 3}, {1, 3}, {1, 2}, {2, 2}, {2, 3}, {3, 3}, {3, 2}, {3, 1}, {2, 1}, {2, 0}, {3, 0}};
static const uint8_t cats_thdec_mbmap[4][2] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
static const uint8_t cats_thdec_mbquad[4][2] = {{0, 0}, {0, 1}, {1, 1}, {1, 0}};
static const int8_t cats_thdec_alpha[7][8] = {{0, 1, 2, 3, 4, 5, 6, 7}, {3, 4, 2, 0, 1, 5, 6, 7}, {3, 4, 0, 2, 1, 5, 6, 7}, {3, 2, 4, 0, 1, 5, 6, 7}, {3, 2, 0, 4, 1, 5, 6, 7}, {0, 3, 4, 2, 1, 5, 6, 7}, {0, 5, 3, 4, 2, 1, 6, 7}};

static inline void cats_thdec_free(cats_thdec *d)
{
  int i;
  if (!d) return;
  for (i = 0; i < 3; i++) {
    free(d->fidx[i]);
    free(d->fr[i].mem);
  }
  free(d->fx);
  free(d->fy);
  free(d->fpl);
  free(d->sbf);
  free(d->mbf);
  free(d->coded);
  free(d->fqii);
  free(d->fmode);
  free(d->fmv);
  free(d->coef);
  free(d->tis);
  free(d->mbmode);
  free(d->setup);
  free(d);
}
static inline cats_thdec *cats_thdec_new(const cats_thdec_info *info, const cats_thdec_setup *setup)
{
  cats_thdec *d;
  int pl, sb, nsbl[3], x, y, g = 0, i, sbx, sby;
  unsigned fw, fh;
  if (!info || !setup || !info->frame_width) return NULL;
  d = (cats_thdec *)calloc(1, sizeof *d);
  if (!d) return NULL;
  d->info = *info;
  d->setup = (cats_thdec_setup *)malloc(sizeof *setup);
  if (!d->setup) {
    free(d);
    return NULL;
  }
  memcpy(d->setup, setup, sizeof *setup);
  d->pf = info->pixel_fmt;
  fw = info->frame_width;
  fh = info->frame_height;
  for (pl = 0; pl < 3; pl++) {
    unsigned pw = fw, ph = fh;
    if (pl) {
      if (d->pf != 3) pw >>= 1;
      if (d->pf == 0) ph >>= 1;
    }
    d->nfx[pl] = (int)(pw >> 3);
    d->nfy[pl] = (int)(ph >> 3);
    d->fr[0].pl[pl].w = d->fr[1].pl[pl].w = d->fr[2].pl[pl].w = (int)pw;
    d->fr[0].pl[pl].h = d->fr[1].pl[pl].h = d->fr[2].pl[pl].h = (int)ph;
    d->nfrags += d->nfx[pl] * d->nfy[pl];
    nsbl[pl] = ((d->nfx[pl] + 3) >> 2) * ((d->nfy[pl] + 3) >> 2);
    d->nsbs += nsbl[pl];
  }
  d->nmbs = (int)((fw >> 4) * (fh >> 4));
  d->nmbc = d->pf == 0 ? 1 : d->pf == 2 ? 2 : 4;
  for (i = 0; i < 3; i++) {
    size_t sz[3], tot = 0;
    int p2;
    for (p2 = 0; p2 < 3; p2++) {
      sz[p2] = (size_t)d->fr[i].pl[p2].w * (size_t)d->fr[i].pl[p2].h;
      tot += sz[p2];
    }
    d->fr[i].mem = (uint8_t *)calloc(tot, 1);
    if (!d->fr[i].mem) goto fail;
    d->fr[i].pl[0].d = d->fr[i].mem;
    d->fr[i].pl[1].d = d->fr[i].mem + sz[0];
    d->fr[i].pl[2].d = d->fr[i].mem + sz[0] + sz[1];
    memset(d->fr[i].mem, 0x80, tot);
  }
  for (pl = 0; pl < 3; pl++) {
    d->fidx[pl] = (int *)malloc((size_t)d->nfx[pl] * d->nfy[pl] * sizeof(int));
    if (!d->fidx[pl]) goto fail;
  }
  d->fx = (int *)malloc((size_t)d->nfrags * sizeof(int));
  d->fy = (int *)malloc((size_t)d->nfrags * sizeof(int));
  d->fpl = (int *)malloc((size_t)d->nfrags * sizeof(int));
  d->sbf = (int *)malloc((size_t)d->nsbs * 16 * sizeof(int));
  d->mbf = (int *)malloc((size_t)d->nmbs * 12 * sizeof(int));
  d->coded = (uint8_t *)calloc((size_t)d->nfrags, 1);
  d->fqii = (uint8_t *)calloc((size_t)d->nfrags, 1);
  d->fmode = (int8_t *)calloc((size_t)d->nfrags, 1);
  d->fmv = (int16_t *)calloc((size_t)d->nfrags * 2, sizeof(int16_t));
  d->coef = (int16_t *)malloc((size_t)d->nfrags * 64 * sizeof(int16_t));
  d->tis = (uint8_t *)calloc((size_t)d->nfrags, 1);
  d->mbmode = (int8_t *)calloc((size_t)d->nmbs, 1);
  if (!d->fx || !d->fy || !d->fpl || !d->sbf || !d->mbf || !d->coded || !d->fqii || !d->fmode || !d->fmv || !d->coef || !d->tis || !d->mbmode) goto fail;
  sb = 0;
  for (pl = 0; pl < 3; pl++) {
    int nsx = (d->nfx[pl] + 3) >> 2, nsy = (d->nfy[pl] + 3) >> 2;
    for (i = 0; i < d->nfx[pl] * d->nfy[pl]; i++) d->fidx[pl][i] = -1;
    for (sby = 0; sby < nsy; sby++)
      for (sbx = 0; sbx < nsx; sbx++) {
        for (i = 0; i < 16; i++) {
          x = sbx * 4 + cats_thdec_hilbert[i][0];
          y = sby * 4 + cats_thdec_hilbert[i][1];
          if (x < d->nfx[pl] && y < d->nfy[pl]) {
            d->fidx[pl][y * d->nfx[pl] + x] = g;
            d->fx[g] = x;
            d->fy[g] = y;
            d->fpl[g] = pl;
            d->sbf[sb * 16 + i] = g++;
          } else d->sbf[sb * 16 + i] = -1;
        }
        sb++;
      }
  }
  {
    int mb = 0, nsx = (d->nfx[0] + 3) >> 2, nsy = (d->nfy[0] + 3) >> 2, q;
    for (sby = 0; sby < nsy; sby++)
      for (sbx = 0; sbx < nsx; sbx++)
        for (q = 0; q < 4; q++) {
          int mx = sbx * 2 + cats_thdec_mbquad[q][0], my = sby * 2 + cats_thdec_mbquad[q][1], k;
          if (mx * 2 >= d->nfx[0] || my * 2 >= d->nfy[0]) continue;
          for (k = 0; k < 12; k++) d->mbf[mb * 12 + k] = -1;
          for (k = 0; k < 4; k++)
            d->mbf[mb * 12 + k] = d->fidx[0][(my * 2 + cats_thdec_mbmap[k][1]) * d->nfx[0] + mx * 2 + cats_thdec_mbmap[k][0]];
          for (pl = 1; pl < 3; pl++) {
            if (d->pf == 0) d->mbf[mb * 12 + pl * 4] = d->fidx[pl][my * d->nfx[pl] + mx];
            else if (d->pf == 2) {
              d->mbf[mb * 12 + pl * 4] = d->fidx[pl][(my * 2) * d->nfx[pl] + mx];
              d->mbf[mb * 12 + pl * 4 + 1] = d->fidx[pl][(my * 2 + 1) * d->nfx[pl] + mx];
            } else {
              for (k = 0; k < 4; k++)
                d->mbf[mb * 12 + pl * 4 + k] = d->fidx[pl][(my * 2 + cats_thdec_mbmap[k][1]) * d->nfx[pl] + mx * 2 + cats_thdec_mbmap[k][0]];
            }
          }
          mb++;
        }
    d->nmbs = mb;
  }
  d->granpos = 0;
  return d;
fail:
  cats_thdec_free(d);
  return NULL;
}

/* run-length decoders */
static inline int cats_thdec__sbrun(cats_thbr *b, int *full)
{
  static const int base[7] = {1, 2, 4, 6, 10, 18, 34}, ex[7] = {0, 1, 1, 2, 3, 4, 12};
  int k = 0;
  while (k < 6 && cats_thbr_bit(b)) k++;
  /* prefix lengths 1,2,3,4,5,6,6: k ones then a zero, except k==6 which has no terminator */
  {
    int r = base[k] + (int)cats_thbr_read(b, ex[k]);
    *full = r >= 4129;
    return r;
  }
}
static inline int cats_thdec__blkrun(cats_thbr *b)
{
  static const int base[6] = {1, 3, 5, 7, 11, 15}, ex[6] = {1, 1, 1, 2, 2, 4};
  int k = 0;
  while (k < 5 && cats_thbr_bit(b)) k++;
  return base[k] + (int)cats_thbr_read(b, ex[k]);
}

static inline int cats_thdec__mvcomp(cats_thbr *b, int raw)
{
  int mag, sg;
  unsigned i;
  if (raw) {
    mag = (int)cats_thbr_read(b, 5);
    sg = (int)cats_thbr_bit(b);
    return sg ? -mag : mag;
  }
  i = cats_thbr_read(b, 5);
  if (i < 12) {
    b->pos -= 2; /* 3-bit codes */
    return i < 4 ? 0 : i < 8 ? 1 : -1;
  }
  if (i < 20) {
    b->pos -= 1; /* 4-bit codes */
    mag = 2 + (int)((i - 12) >> 2);
    return (i & 2) ? -mag : mag;
  }
  {
    unsigned k = i - 20;
    if (k < 4) {
      mag = 4 + (int)k;
      sg = (int)cats_thbr_bit(b);
    } else if (k < 8) {
      unsigned v = cats_thbr_read(b, 2);
      mag = 8 + (int)(2 * (k - 4) + (v >> 1));
      sg = (int)(v & 1);
    } else {
      unsigned v = cats_thbr_read(b, 3);
      mag = 16 + (int)(4 * (k - 8) + (v >> 1));
      sg = (int)(v & 1);
    }
    return sg ? -mag : mag;
  }
}

static inline void cats_thdec__dequant(cats_thdec *d, int qii, int qi)
{
  int qti, pli, zz;
  const cats_thdec_setup *s = d->setup;
  for (qti = 0; qti < 2; qti++)
    for (pli = 0; pli < 3; pli++) {
      int qri = 0, qs = 0, sz, nq = s->nqr[qti][pli];
      const uint8_t *b0, *b1;
      while (qri < nq - 1 && qi > qs + s->qrs[qti][pli][qri]) {
        qs += s->qrs[qti][pli][qri];
        qri++;
      }
      sz = s->qrs[qti][pli][qri];
      b0 = s->bm[s->qrb[qti][pli][qri]];
      b1 = s->bm[s->qrb[qti][pli][qri + 1]];
      for (zz = 0; zz < 64; zz++) {
        int zi = cats_thdec_zigzag[zz]; /* base matrices are stored in raster order */
        int bm = (2 * (qs + sz - qi) * b0[zi] + 2 * (qi - qs) * b1[zi] + sz) / (2 * sz);
        int sc = zz ? s->acs[qi] : s->dcs[qi];
        int q = ((sc * bm) / 100) * 4;
        int mn = zz ? (qti ? 16 : 8) : (qti ? 32 : 16);
        if (q < mn) q = mn;
        if (q > 4096) q = 4096;
        d->dq[qii][qti][pli][zz] = (uint16_t)q;
      }
    }
}

#define CATS_TH_M(a, b) ((int)(((int)(a) * (int)(b)) >> 16))
static inline void cats_thdec__idct(const int *in, int *out)
{
  int t[64], i;
  for (i = 0; i < 8; i++) { /* rows (horizontal frequency) */
    const int *ip = in + i * 8;
    int *op = t + i * 8, A, B, C, D, Ad, Bd, Cd, Dd, E, F, G, H, Ed, Gd, Add, Bdd, Fd, Hd;
    A = CATS_TH_M(64277, ip[1]) + CATS_TH_M(12785, ip[7]);
    B = CATS_TH_M(12785, ip[1]) - CATS_TH_M(64277, ip[7]);
    C = CATS_TH_M(54491, ip[3]) + CATS_TH_M(36410, ip[5]);
    D = CATS_TH_M(54491, ip[5]) - CATS_TH_M(36410, ip[3]);
    Ad = CATS_TH_M(46341, A - C);
    Bd = CATS_TH_M(46341, B - D);
    Cd = A + C;
    Dd = B + D;
    E = CATS_TH_M(46341, ip[0] + ip[4]);
    F = CATS_TH_M(46341, ip[0] - ip[4]);
    G = CATS_TH_M(60547, ip[2]) + CATS_TH_M(25080, ip[6]);
    H = CATS_TH_M(25080, ip[2]) - CATS_TH_M(60547, ip[6]);
    Ed = E - G;
    Gd = E + G;
    Add = F + Ad;
    Bdd = Bd - H;
    Fd = F - Ad;
    Hd = Bd + H;
    op[0] = (int16_t)(Gd + Cd);
    op[7] = (int16_t)(Gd - Cd);
    op[1] = (int16_t)(Add + Hd);
    op[2] = (int16_t)(Add - Hd);
    op[3] = (int16_t)(Ed + Dd);
    op[4] = (int16_t)(Ed - Dd);
    op[5] = (int16_t)(Fd + Bdd);
    op[6] = (int16_t)(Fd - Bdd);
  }
  for (i = 0; i < 8; i++) { /* columns */
    const int *ip = t + i;
    int A, B, C, D, Ad, Bd, Cd, Dd, E, F, G, H, Ed, Gd, Add, Bdd, Fd, Hd;
    A = CATS_TH_M(64277, ip[8]) + CATS_TH_M(12785, ip[56]);
    B = CATS_TH_M(12785, ip[8]) - CATS_TH_M(64277, ip[56]);
    C = CATS_TH_M(54491, ip[24]) + CATS_TH_M(36410, ip[40]);
    D = CATS_TH_M(54491, ip[40]) - CATS_TH_M(36410, ip[24]);
    Ad = CATS_TH_M(46341, A - C);
    Bd = CATS_TH_M(46341, B - D);
    Cd = A + C;
    Dd = B + D;
    E = CATS_TH_M(46341, ip[0] + ip[32]) + 8;
    F = CATS_TH_M(46341, ip[0] - ip[32]) + 8;
    G = CATS_TH_M(60547, ip[16]) + CATS_TH_M(25080, ip[48]);
    H = CATS_TH_M(25080, ip[16]) - CATS_TH_M(60547, ip[48]);
    Ed = E - G;
    Gd = E + G;
    Add = F + Ad;
    Bdd = Bd - H;
    Fd = F - Ad;
    Hd = Bd + H;
    out[i] = (Gd + Cd) >> 4;
    out[56 + i] = (Gd - Cd) >> 4;
    out[8 + i] = (Add + Hd) >> 4;
    out[16 + i] = (Add - Hd) >> 4;
    out[24 + i] = (Ed + Dd) >> 4;
    out[32 + i] = (Ed - Dd) >> 4;
    out[40 + i] = (Fd + Bdd) >> 4;
    out[48 + i] = (Fd - Bdd) >> 4;
  }
}
static inline uint8_t cats_thdec__clamp(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

static int cats_thdec__flipy = 0;
/* mv units: 1/2 pel in undecimated directions, 1/4 pel in decimated ones (dx,dy = 2 or 4 per pixel) */
static inline void cats_thdec__mc(const cats_thplane *ref, uint8_t pred[64], int x0, int y0, int mvx, int mvy, int sx, int sy)
{
  int tx, ty, ax, ay, r, c;
  if (cats_thdec__flipy) mvy = -mvy;
  tx = mvx / sx;
  ty = mvy / sy;
  ax = tx + ((mvx % sx) ? (mvx < 0 ? -1 : 1) : 0);
  ay = ty + ((mvy % sy) ? (mvy < 0 ? -1 : 1) : 0);
  for (r = 0; r < 8; r++)
    for (c = 0; c < 8; c++) {
      int xa = x0 + c + tx, ya = y0 + r + ty, xb = x0 + c + ax, yb = y0 + r + ay;
      if (xa < 0) xa = 0;
      if (xa >= ref->w) xa = ref->w - 1;
      if (ya < 0) ya = 0;
      if (ya >= ref->h) ya = ref->h - 1;
      if (xb < 0) xb = 0;
      if (xb >= ref->w) xb = ref->w - 1;
      if (yb < 0) yb = 0;
      if (yb >= ref->h) yb = ref->h - 1;
      pred[r * 8 + c] = (uint8_t)((ref->d[ya * ref->w + xa] + ref->d[yb * ref->w + xb] + ((xa != xb || ya != yb) ? 0 : 1)) >> 1);
    }
}
static inline int cats_thdec__div_round(int v, int shift) { return (v + (v < 0 ? -1 : 0) + (1 << (shift - 1))) >> shift; }

static inline void cats_thdec__lf_h(uint8_t *p, int stride, const int *bv)
{
  int y;
  for (y = 0; y < 8; y++) {
    int f = p[-2] - p[1] + 3 * (p[0] - p[-1]);
    int r = (f + 4) >> 3, dl = bv[r + 128];
    p[-1] = cats_thdec__clamp(p[-1] + dl);
    p[0] = cats_thdec__clamp(p[0] - dl);
    p += stride;
  }
}
static inline void cats_thdec__lf_v(uint8_t *p, int stride, const int *bv)
{
  int x;
  for (x = 0; x < 8; x++) {
    int f = p[-2 * stride] - p[stride] + 3 * (p[0] - p[-stride]);
    int r = (f + 4) >> 3, dl = bv[r + 128];
    p[-stride] = cats_thdec__clamp(p[-stride] + dl);
    p[0] = cats_thdec__clamp(p[0] - dl);
    p++;
  }
}

/* Decode one data packet. Returns 0, DUPFRAME(1), or a negative error. */
static inline int cats_thdec_packetin(cats_thdec *d, const uint8_t *pk, size_t n, int64_t *granpos_out, int64_t op_granpos)
{
  cats_thbr b;
  int intra, nqis, qis[3], g, pl, mb, i, k, shift, keyframe, dc_h[2], ac_h[2] = {0, 0}, ti, frames_before = d->frames;
  const cats_thdec_setup *S;
  int nfrags, nmbs, nsbs;
  if (!d || (!pk && n)) return CATS_THDEC_EFAULT;
  S = d->setup;
  nfrags = d->nfrags;
  nmbs = d->nmbs;
  nsbs = d->nsbs;
  shift = d->info.keyframe_granule_shift;
  if (n == 0) {
    if (!d->frames) return CATS_THDEC_EBADPACKET;
    d->frames++;
    d->granpos++;
    if (granpos_out) *granpos_out = op_granpos >= 0 ? op_granpos : d->granpos;
    if (op_granpos >= 0) d->granpos = op_granpos;
    return CATS_THDEC_DUPFRAME;
  }
  if (pk[0] & 0x80) return CATS_THDEC_EBADPACKET;
  b.p = pk;
  b.n = n;
  b.pos = 1;
  intra = !cats_thbr_bit(&b);
  keyframe = intra;
  nqis = 1;
  qis[0] = (int)cats_thbr_read(&b, 6);
  qis[1] = qis[2] = qis[0];
  if (cats_thbr_bit(&b)) {
    nqis = 2;
    qis[1] = (int)cats_thbr_read(&b, 6);
    if (cats_thbr_bit(&b)) {
      nqis = 3;
      qis[2] = (int)cats_thbr_read(&b, 6);
    }
  }
  if (intra) cats_thbr_read(&b, 3);
  else if (!d->frames) return CATS_THDEC_EBADPACKET;
  /* coded fragment flags */
  if (intra) {
    memset(d->coded, 1, (size_t)nfrags);
  } else {
    uint8_t *sbp = (uint8_t *)calloc((size_t)nsbs, 1), *sbfu = (uint8_t *)calloc((size_t)nsbs, 1);
    int flag, sbi, run, full, npart = 0;
    if (!sbp || !sbfu) {
      free(sbp);
      free(sbfu);
      return CATS_THDEC_EFAULT;
    }
    flag = (int)cats_thbr_bit(&b);
    sbi = 0;
    while (sbi < nsbs) {
      run = cats_thdec__sbrun(&b, &full);
      do {
        sbp[sbi++] = (uint8_t)flag;
      } while (--run > 0 && sbi < nsbs);
      if (full && sbi < nsbs) flag = (int)cats_thbr_bit(&b);
      else flag = !flag;
    }
    for (i = 0; i < nsbs; i++) npart += sbp[i];
    if (npart < nsbs) {
      flag = (int)cats_thbr_bit(&b);
      sbi = 0;
      while (sbi < nsbs) {
        while (sbi < nsbs && sbp[sbi]) sbi++;
        if (sbi >= nsbs) break;
        run = cats_thdec__sbrun(&b, &full);
        do {
          sbfu[sbi++] = (uint8_t)flag;
          while (sbi < nsbs && sbp[sbi]) sbi++;
        } while (--run > 0 && sbi < nsbs);
        if (full && sbi < nsbs) flag = (int)cats_thbr_bit(&b);
        else flag = !flag;
      }
    }
    memset(d->coded, 0, (size_t)nfrags);
    {
      int run_count = 0, bflag = 0, started = 0;
      for (i = 0; i < nsbs; i++) {
        for (k = 0; k < 16; k++) {
          g = d->sbf[i * 16 + k];
          if (g < 0) continue;
          if (sbp[i]) {
            if (!started) {
              bflag = (int)cats_thbr_bit(&b);
              started = 1;
              run_count = 0;
            }
            if (run_count <= 0) {
              /* bflag holds the value of the previous run; first run uses the initial bit */
            }
            if (run_count <= 0) {
              run_count = cats_thdec__blkrun(&b);
              if (started == 2) bflag = !bflag;
              started = 2;
            }
            d->coded[g] = (uint8_t)bflag;
            run_count--;
          } else d->coded[g] = sbfu[i];
        }
      }
    }
    free(sbp);
    free(sbfu);
  }
  /* macroblock modes */
  for (mb = 0; mb < nmbs; mb++) {
    int any = 0;
    for (k = 0; k < 4; k++) {
      g = d->mbf[mb * 12 + k];
      if (g >= 0 && d->coded[g]) any = 1;
    }
    d->mbmode[mb] = intra ? 1 : (any ? 0 : -1);
  }
  if (!intra) {
    int scheme = (int)cats_thbr_read(&b, 3);
    int8_t alpha[8];
    if (scheme == 0) {
      for (i = 0; i < 8; i++) alpha[cats_thbr_read(&b, 3)] = (int8_t)i;
    } else if (scheme < 7) memcpy(alpha, cats_thdec_alpha[scheme], 8);
    for (mb = 0; mb < nmbs; mb++) {
      if (d->mbmode[mb] < 0) continue;
      if (scheme == 7) d->mbmode[mb] = (int8_t)cats_thbr_read(&b, 3);
      else {
        int r = 0;
        while (r < 7 && cats_thbr_bit(&b)) r++;
        d->mbmode[mb] = alpha[r];
      }
    }
  }
  /* propagate modes to fragments; clear mvs */
  memset(d->fmv, 0, (size_t)nfrags * 2 * sizeof(int16_t));
  for (g = 0; g < nfrags; g++) d->fmode[g] = 0;
  for (mb = 0; mb < nmbs; mb++)
    for (k = 0; k < 12; k++) {
      g = d->mbf[mb * 12 + k];
      if (g >= 0) d->fmode[g] = d->mbmode[mb] < 0 ? 0 : d->mbmode[mb];
    }
  if (!intra) {
    int raw = (int)cats_thbr_bit(&b), last[2] = {0, 0}, last2[2] = {0, 0};
    for (mb = 0; mb < nmbs; mb++) {
      int mode = d->mbmode[mb], mv[2] = {0, 0}, lmv[4][2];
      if (mode < 0 || mode == 1) continue;
      memset(lmv, 0, sizeof lmv);
      if (mode == 7) {
        int lastblk = -1;
        last2[0] = last[0];
        last2[1] = last[1];
        for (k = 0; k < 4; k++) {
          g = d->mbf[mb * 12 + k];
          if (g >= 0 && d->coded[g]) {
            lmv[k][0] = cats_thdec__mvcomp(&b, raw);
            lmv[k][1] = cats_thdec__mvcomp(&b, raw);
            lastblk = k;
          }
        }
        if (lastblk >= 0) {
          last[0] = lmv[lastblk][0];
          last[1] = lmv[lastblk][1];
        }
      } else {
        if (mode == 6) {
          mv[0] = cats_thdec__mvcomp(&b, raw);
          mv[1] = cats_thdec__mvcomp(&b, raw);
        } else if (mode == 2) {
          mv[0] = cats_thdec__mvcomp(&b, raw);
          mv[1] = cats_thdec__mvcomp(&b, raw);
          last2[0] = last[0];
          last2[1] = last[1];
          last[0] = mv[0];
          last[1] = mv[1];
        } else if (mode == 3) {
          mv[0] = last[0];
          mv[1] = last[1];
        } else if (mode == 4) {
          mv[0] = last2[0];
          mv[1] = last2[1];
          last2[0] = last[0];
          last2[1] = last[1];
          last[0] = mv[0];
          last[1] = mv[1];
        }
        for (k = 0; k < 4; k++) {
          lmv[k][0] = mv[0];
          lmv[k][1] = mv[1];
        }
      }
      /* store luma mvs; derive chroma mvs */
      for (k = 0; k < 4; k++) {
        g = d->mbf[mb * 12 + k];
        if (g >= 0) {
          d->fmv[g * 2] = (int16_t)lmv[k][0];
          d->fmv[g * 2 + 1] = (int16_t)lmv[k][1];
        }
      }
      for (pl = 1; pl < 3; pl++) {
        if (d->pf == 3) {
          for (k = 0; k < 4; k++) {
            g = d->mbf[mb * 12 + pl * 4 + k];
            if (g >= 0) {
              d->fmv[g * 2] = (int16_t)lmv[k][0];
              d->fmv[g * 2 + 1] = (int16_t)lmv[k][1];
            }
          }
        } else if (d->pf == 0) {
          int sx = lmv[0][0] + lmv[1][0] + lmv[2][0] + lmv[3][0], sy = lmv[0][1] + lmv[1][1] + lmv[2][1] + lmv[3][1];
          g = d->mbf[mb * 12 + pl * 4];
          if (g >= 0) {
            d->fmv[g * 2] = (int16_t)cats_thdec__div_round(sx, 2);
            d->fmv[g * 2 + 1] = (int16_t)cats_thdec__div_round(sy, 2);
          }
        } else {
          static const int pr[2][2] = {{0, 1}, {2, 3}};
          for (k = 0; k < 2; k++) {
            int sx = lmv[pr[k][0]][0] + lmv[pr[k][1]][0], sy = lmv[pr[k][0]][1] + lmv[pr[k][1]][1];
            g = d->mbf[mb * 12 + pl * 4 + k];
            if (g >= 0) {
              d->fmv[g * 2] = (int16_t)cats_thdec__div_round(sx, 1);
              d->fmv[g * 2 + 1] = (int16_t)cats_thdec__div_round(sy, 1);
            }
          }
        }
      }
    }
  }
  /* per-fragment quantizer index: long-run bit strings over coded fragments */
  memset(d->fqii, 0, (size_t)nfrags);
  if (nqis > 1) {
    int qii;
    for (qii = 0; qii < nqis - 1; qii++) {
      int flag, full, run, left = 0;
      for (g = 0; g < nfrags; g++)
        if (d->coded[g] && d->fqii[g] == qii) left++;
      if (!left) continue;
      flag = (int)cats_thbr_bit(&b);
      g = 0;
      while (left > 0) {
        run = cats_thdec__sbrun(&b, &full);
        if (run > left) run = left;
        left -= run;
        while (run > 0 && g < nfrags) {
          if (d->coded[g] && d->fqii[g] == qii) {
            if (flag) d->fqii[g]++;
            run--;
          }
          g++;
        }
        if (full && left > 0) flag = (int)cats_thbr_bit(&b);
        else flag = !flag;
      }
    }
  }
  /* tokens */
  dc_h[0] = (int)cats_thbr_read(&b, 4);
  dc_h[1] = (int)cats_thbr_read(&b, 4);
  memset(d->coef, 0, (size_t)nfrags * 64 * sizeof(int16_t));
  memset(d->tis, 0, (size_t)nfrags);
  {
    long eobs = 0;
    for (ti = 0; ti < 64; ti++) {
      int ht[2];
      if (ti == 1) {
        ac_h[0] = (int)cats_thbr_read(&b, 4);
        ac_h[1] = (int)cats_thbr_read(&b, 4);
      }
      if (ti == 0) {
        ht[0] = dc_h[0];
        ht[1] = dc_h[1];
      } else {
        int grp = ti < 6 ? 1 : ti < 15 ? 2 : ti < 28 ? 3 : 4;
        ht[0] = 16 * grp + ac_h[0];
        ht[1] = 16 * grp + ac_h[1];
      }
      for (g = 0; g < nfrags; g++) {
        const int16_t(*tree)[2];
        int node = 0, tok, run = 0, val = 0, pos;
        if (!d->coded[g] || d->tis[g] != ti) continue;
        if (eobs > 0) {
          eobs--;
          d->tis[g] = 64;
          continue;
        }
        tree = S->huff[ht[d->fpl[g] > 0]];
        for (;;) {
          int c = tree[node][cats_thbr_bit(&b)];
          if (c < 0) {
            tok = -c - 1;
            break;
          }
          node = c;
          if (cats_thbr_eof(&b)) return CATS_THDEC_EBADPACKET;
        }
        pos = ti;
        if (tok < 7) {
          static const int eb[7] = {0, 0, 0, 2, 3, 4, 12}, eba[7] = {1, 2, 3, 4, 8, 16, 0};
          long r = eba[tok] + (long)cats_thbr_read(&b, eb[tok]);
          if (tok == 6 && r == 0) r = 4096;
          eobs = r - 1;
          d->tis[g] = 64;
          continue;
        }
        if (tok == 7 || tok == 8) {
          run = 1 + (int)cats_thbr_read(&b, tok == 7 ? 3 : 6);
          pos += run;
          if (pos > 64) return CATS_THDEC_EBADPACKET;
          d->tis[g] = (uint8_t)pos;
          continue;
        }
        if (tok >= 9 && tok <= 12) {
          val = tok == 9 ? 1 : tok == 10 ? -1 : tok == 11 ? 2 : -2;
        } else if (tok <= 16) {
          val = tok - 10;
          if (cats_thbr_bit(&b)) val = -val;
        } else if (tok <= 22) {
          static const int eb2[6] = {1, 2, 3, 4, 5, 9}, bs[6] = {7, 9, 13, 21, 37, 69};
          int sg = (int)cats_thbr_bit(&b);
          int m = bs[tok - 17] + (int)cats_thbr_read(&b, eb2[tok - 17]);
          val = sg ? -m : m;
        } else if (tok <= 27) {
          run = tok - 22;
          val = cats_thbr_bit(&b) ? -1 : 1;
        } else if (tok == 28) {
          int sg = (int)cats_thbr_bit(&b);
          run = 6 + (int)cats_thbr_read(&b, 2);
          val = sg ? -1 : 1;
        } else if (tok == 29) {
          int sg = (int)cats_thbr_bit(&b);
          run = 10 + (int)cats_thbr_read(&b, 3);
          val = sg ? -1 : 1;
        } else if (tok == 30) {
          int sg = (int)cats_thbr_bit(&b);
          run = 1;
          val = 2 + (int)cats_thbr_bit(&b);
          if (sg) val = -val;
        } else {
          int sg = (int)cats_thbr_bit(&b);
          val = 2 + (int)cats_thbr_bit(&b);
          run = 2 + (int)cats_thbr_bit(&b);
          if (sg) val = -val;
        }
        pos += run;
        if (pos >= 64) return CATS_THDEC_EBADPACKET;
        d->coef[(size_t)g * 64 + pos] = (int16_t)val;
        d->tis[g] = (uint8_t)(pos + 1);
      }
    }
  }
  /* dequant tables */
  for (i = 0; i < nqis; i++) cats_thdec__dequant(d, i, qis[i]);
  /* DC prediction, per plane */
  for (pl = 0; pl < 3; pl++) {
    int last[3] = {0, 0, 0}, x, y, nx = d->nfx[pl], ny = d->nfy[pl];
    static const int cls[8] = {1, 2, 1, 1, 1, 0, 0, 1};
    for (y = 0; y < ny; y++)
      for (x = 0; x < nx; x++) {
        int gi = d->fidx[pl][y * nx + x], c, mask = 0, nb[4], pred = 0;
        int ng[4] = {-1, -1, -1, -1};
        if (gi < 0 || !d->coded[gi]) continue;
        c = cls[d->fmode[gi] & 7];
        if (x > 0) ng[0] = d->fidx[pl][y * nx + x - 1];
        if (y > 0) {
          if (x > 0) ng[1] = d->fidx[pl][(y - 1) * nx + x - 1];
          ng[2] = d->fidx[pl][(y - 1) * nx + x];
          if (x + 1 < nx) ng[3] = d->fidx[pl][(y - 1) * nx + x + 1];
        }
        for (k = 0; k < 4; k++) {
          nb[k] = 0;
          if (ng[k] >= 0 && d->coded[ng[k]] && cls[d->fmode[ng[k]] & 7] == c) {
            mask |= 1 << k;
            nb[k] = d->coef[(size_t)ng[k] * 64];
          }
        }
        {
          int L = nb[0], DL = nb[1], D = nb[2], DR = nb[3];
          switch (mask) {
          case 0: pred = last[c]; break;
          case 1: case 3: pred = L; break;
          case 2: pred = DL; break;
          case 4: case 6: case 12: pred = D; break;
          case 5: { int s = L + D; pred = (s + (s < 0)) >> 1; break; }
          case 8: pred = DR; break;
          case 9: case 11: case 13: { int s = 75 * L + 53 * DR; pred = (s + (s < 0 ? 127 : 0)) >> 7; break; }
          case 10: { int s = DL + DR; pred = (s + (s < 0)) >> 1; break; }
          case 14: { int s = 3 * (DL + DR) + 10 * D; pred = (s + (s < 0 ? 15 : 0)) >> 4; break; }
          default: { /* 7, 15 */
            int s = 29 * (L + D) - 26 * DL;
            pred = (s + (s < 0 ? 31 : 0)) >> 5;
            if (abs(pred - D) > 128) pred = D;
            else if (abs(pred - L) > 128) pred = L;
            else if (abs(pred - DL) > 128) pred = DL;
            break;
          }
          }
        }
        d->coef[(size_t)gi * 64] = (int16_t)(d->coef[(size_t)gi * 64] + pred);
        last[c] = d->coef[(size_t)gi * 64];
      }
  }
  /* reconstruction */
  if (!intra) {
    for (pl = 0; pl < 3; pl++) memcpy(d->fr[0].pl[pl].d, d->fr[1].pl[pl].d, (size_t)d->fr[0].pl[pl].w * d->fr[0].pl[pl].h);
  }
  for (g = 0; g < nfrags; g++) {
    int in[64], res[64], r, c, mode, qti, qii, x0, y0, stride;
    uint8_t *dst, pred[64];
    const uint16_t *dq;
    const int16_t *cf;
    cats_thplane *cur;
    if (!d->coded[g]) continue;
    pl = d->fpl[g];
    cur = &d->fr[0].pl[pl];
    stride = cur->w;
    mode = d->fmode[g];
    qti = mode != 1;
    qii = d->fqii[g];
    dq = d->dq[qii][qti][pl];
    cf = d->coef + (size_t)g * 64;
    memset(in, 0, sizeof in);
    for (k = 0; k < 64; k++)
      if (cf[k]) in[cats_thdec_zigzag[k]] = (int16_t)(cf[k] * (int)(k ? dq[k] : d->dq[0][qti][pl][0]));
    cats_thdec__idct(in, res);
    x0 = d->fx[g] * 8;
    y0 = d->fy[g] * 8;
    dst = cur->d + (size_t)y0 * stride + x0;
    if (mode == 1) {
      for (r = 0; r < 8; r++)
        for (c = 0; c < 8; c++) dst[r * stride + c] = cats_thdec__clamp(res[r * 8 + c] + 128);
    } else {
      const cats_thplane *ref = &d->fr[(mode == 5 || mode == 6) ? 2 : 1].pl[pl];
      cats_thdec__mc(ref, pred, x0, y0, d->fmv[g * 2], d->fmv[g * 2 + 1], (pl && !(d->pf & 1)) ? 4 : 2, (pl && !(d->pf & 2)) ? 4 : 2);
      for (r = 0; r < 8; r++)
        for (c = 0; c < 8; c++) dst[r * stride + c] = cats_thdec__clamp(pred[r * 8 + c] + res[r * 8 + c]);
    }
  }
  /* loop filter */
  if (S->lflim[qis[0]]) {
    int bv[256], L = S->lflim[qis[0]];
    for (i = 0; i < 256; i++) {
      int rr = i - 128, a = rr < 0 ? -rr : rr, v;
      if (a < L) v = rr;
      else if (a < 2 * L) v = rr < 0 ? -(2 * L - a) : (2 * L - a);
      else v = 0;
      bv[i] = v;
    }
    for (pl = 0; pl < 3; pl++) {
      int x, y, nx = d->nfx[pl], ny = d->nfy[pl], stride = d->fr[0].pl[pl].w;
      uint8_t *base = d->fr[0].pl[pl].d;
      for (y = 0; y < ny; y++)
        for (x = 0; x < nx; x++) {
          int gi = d->fidx[pl][y * nx + x];
          uint8_t *p = base + (size_t)y * 8 * stride + x * 8;
          if (!d->coded[gi]) continue;
          if (x > 0) cats_thdec__lf_h(p, stride, bv);
          if (y > 0) cats_thdec__lf_v(p, stride, bv);
          if (x + 1 < nx && !d->coded[d->fidx[pl][y * nx + x + 1]]) cats_thdec__lf_h(p + 8, stride, bv);
          if (y + 1 < ny && !d->coded[d->fidx[pl][(y + 1) * nx + x]]) cats_thdec__lf_v(p + 8 * stride, stride, bv);
        }
    }
  }
  /* reference update */
  for (pl = 0; pl < 3; pl++) {
    size_t sz = (size_t)d->fr[0].pl[pl].w * d->fr[0].pl[pl].h;
    memcpy(d->fr[1].pl[pl].d, d->fr[0].pl[pl].d, sz);
    if (keyframe) memcpy(d->fr[2].pl[pl].d, d->fr[0].pl[pl].d, sz);
  }
  d->frames = frames_before + 1;
  if (op_granpos >= 0) d->granpos = op_granpos;
  else {
    int64_t gp = d->granpos, mask = ((int64_t)1 << shift) - 1, iframe = gp >> shift, pframe = gp & mask;
    if (keyframe) {
      iframe += pframe + 1;
      pframe = 0;
    } else pframe++;
    d->granpos = (iframe << shift) + pframe;
  }
  if (granpos_out) *granpos_out = d->granpos;
  return 0;
}
/* Fill plane pointers/strides of the last decoded frame (bottom-up storage => negative stride). */
static inline void cats_thdec_frame(const cats_thdec *d, uint8_t *planes[3], int widths[3], int heights[3], int strides[3])
{
  int pl;
  for (pl = 0; pl < 3; pl++) {
    const cats_thplane *p = &d->fr[1].pl[pl];
    planes[pl] = p->d + (size_t)(p->h - 1) * p->w;
    widths[pl] = p->w;
    heights[pl] = p->h;
    strides[pl] = -p->w;
  }
}
#endif /* CATS_THEORADEC_H */
