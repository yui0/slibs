/* cats_wmapd.h - WMA Professional (ASF tag 0x0162) decoder.
 *
 * Decodes the bitstream of WMA Pro (variable subframes, channel groups,
 * bit reservoir with length-prefixed frames).  Code and table numbers follow
 * the published bitstream format; the VLC tables are shared with the encoder
 * in cats_wma.h (cats_wmapro__*) plus the scale-factor run-level table below.
 *
 *   cats_wmapd *d = cats_wmapd_new(extra, extra_n, channels, rate, block_align);
 *   n = cats_wmapd_packet(d, pkt, pkt_n, &pcm);   // pcm: n * channels floats
 *   cats_wmapd_reset(d);                          // after a seek
 *   cats_wmapd_free(d);
 *
 * Supported: mono/stereo, any block layout, M/S channel transform, 16/24 bit.
 * Not supported (frame is skipped, error counted): arithmetic/lossless
 * extensions, >2 channel groups with decorrelation matrices, no length prefix.
 * Output is float in [-1,1]; the first frame after new/reset is dropped
 * (it only primes the overlap-add).  MPL-2.0. */
#ifndef CATS_WMAPD_H
#define CATS_WMAPD_H
#include "cats_wma.h"

#define CATS_WMAPD_MAXCH 8
#define CATS_WMAPD_MAXSUB 16
#define CATS_WMAPD_MAXBANDS 29
#define CATS_WMAPD_MAXFRAME 8192

static const struct { uint32_t code; uint8_t bits, run, level; } cats_wmapd__srl[120] = {
  {268,9,0,0}, {1,2,0,0}, {1113642,21,0,1}, {3,2,0,2},
  {3,4,1,2}, {1,5,2,2}, {19,5,3,2}, {32,6,4,2},
  {41,6,5,2}, {20,7,6,2}, {22,7,7,2}, {69,7,8,2},
  {73,7,9,2}, {47,6,10,2}, {66,7,11,2}, {142,8,12,2},
  {143,8,13,2}, {297,9,14,2}, {9,10,15,2}, {13,10,16,2},
  {1196,11,17,2}, {44,12,18,2}, {1377,11,19,2}, {742,12,20,2},
  {2172,12,21,2}, {738,12,22,2}, {2396,12,23,2}, {24,11,24,2},
  {1,4,0,3}, {22,5,1,3}, {68,7,2,3}, {42,8,3,3},
  {7,9,4,3}, {345,9,5,3}, {323,9,6,3}, {296,9,7,3},
  {346,9,8,3}, {301,9,9,3}, {43,8,10,3}, {160,8,11,3},
  {322,9,12,3}, {298,9,13,3}, {751,12,14,3}, {1199,11,15,3},
  {2173,12,16,3}, {19177,15,17,3}, {17401,15,18,3}, {103,13,19,3},
  {409,15,20,3}, {11013,14,21,3}, {5507,13,22,3}, {8702,14,23,3},
  {1113644,21,24,3}, {4,5,0,4}, {46,6,1,4}, {269,9,2,4},
  {10,10,3,4}, {580,10,4,4}, {23,11,5,4}, {581,10,6,4},
  {17,11,7,4}, {270,9,8,4}, {300,9,9,4}, {42,6,10,4},
  {47,8,11,4}, {289,9,12,4}, {70,7,13,4}, {2174,12,14,4},
  {186,10,15,4}, {50,12,16,4}, {34800,16,17,4}, {22236,15,18,4},
  {748,12,19,4}, {17402,15,20,4}, {11119,14,21,4}, {19176,15,22,4},
  {695,10,23,4}, {1113643,21,24,4}, {1,6,0,5}, {81,7,1,5},
  {16,11,2,5}, {750,12,3,5}, {2972,14,4,5}, {9590,14,5,5},
  {408,15,6,5}, {22237,15,7,5}, {205,14,8,5}, {2752,12,9,5},
  {368,11,10,5}, {19183,15,11,5}, {45,12,12,5}, {1197,11,13,5},
  {8703,14,14,5}, {1487,13,15,5}, {11012,14,16,5}, {1113641,21,17,5},
  {1113640,21,18,5}, {749,12,19,5}, {11892,16,20,5}, {139204,18,21,5},
  {19182,15,22,5}, {69603,17,23,5}, {556823,20,24,5}, {0,7,0,6},
  {151,8,1,6}, {739,12,2,6}, {2778,12,3,6}, {9589,14,4,6},
  {5947,15,5,6}, {17403,15,6,6}, {11893,16,7,6}, {1113645,21,8,6},
  {5558,13,9,6}, {1388,11,10,6}, {87,7,0,7}, {291,9,1,7},
  {288,9,0,8}, {542,10,1,8}, {370,11,0,9}, {689,10,1,9},
};

typedef struct {
  unsigned num_sub, sub_len[CATS_WMAPD_MAXSUB], cur_sub, decoded;
  unsigned prev_len;
  int quant_step, max_sf, sf_idx, sf_step, table_idx, reuse_sf, transmit, num_vec, grouped;
  int sf_buf[2][CATS_WMAPD_MAXBANDS];
  int *sf;
  float *out;   /* 1.5 * spf */
  float *coef;  /* spf */
  unsigned coef_off;
} cats_wmapd__ch;

typedef struct {
  unsigned num, ch[CATS_WMAPD_MAXCH], transform;
  uint8_t band[CATS_WMAPD_MAXBANDS];
} cats_wmapd__grp;

typedef struct {
  unsigned nch, rate, align, bps, flags, mask, log2fs, spf, len_prefix, drc, max_sub, max_sub_len_bit, sub_len_bits, min_sub;
  int nsfb[8], sfb[8][CATS_WMAPD_MAXBANDS + 1];
  int8_t sfoff[8][8][CATS_WMAPD_MAXBANDS];
  unsigned cutoff[8];
  cats_wma__trie t_sf, t_vec4, t_vec2, t_vec1, t_rl[2], t_srl;
  int vec4_n, vec2_n;
  cats_wmapd__ch c[CATS_WMAPD_MAXCH];
  cats_wmapd__grp grp[CATS_WMAPD_MAXCH];
  unsigned ngrp;
  /* current subframe */
  unsigned sub_len, esc_len, table_idx, nbands, ncur, cur[CATS_WMAPD_MAXCH];
  int parsed_all;
  /* bit assembly */
  uint8_t *pend, *fbuf;
  size_t pend_bits, pend_cap, fbuf_cap;
  int have_seq;
  unsigned seq;
  int skip_first;
  float *pcm;
  size_t pcm_cap, npcm;
  float *tmp, *re, *im;
  float *win[8];
  unsigned errors, frames_ok;
  int lfe;
} cats_wmapd;

/* ---- helpers ---- */
static inline unsigned cats_wmapd__ilog(unsigned v)
{
  unsigned n = 0;
  while (v > 1) {
    v >>= 1;
    n++;
  }
  return n;
}

static inline void cats_wmapd_free(cats_wmapd *d)
{
  if (!d) return;
  free(d->t_sf.node);
  free(d->t_vec4.node);
  free(d->t_vec2.node);
  free(d->t_vec1.node);
  free(d->t_rl[0].node);
  free(d->t_rl[1].node);
  free(d->t_srl.node);
  for (unsigned i = 0; i < CATS_WMAPD_MAXCH; i++) {
    free(d->c[i].out);
    free(d->c[i].coef);
  }
  for (unsigned i = 0; i < 8; i++) free(d->win[i]);
  free(d->pend);
  free(d->fbuf);
  free(d->pcm);
  free(d->tmp);
  free(d->re);
  free(d->im);
  free(d);
}

static inline void cats_wmapd_reset(cats_wmapd *d)
{
  for (unsigned i = 0; i < d->nch; i++) {
    memset(d->c[i].out, 0, 2 * d->spf * sizeof(float));
    d->c[i].prev_len = d->spf;
  }
  d->pend_bits = 0;
  d->have_seq = 0;
  d->skip_first = 1;
  d->npcm = 0;
}

static inline cats_wmapd *cats_wmapd_new(const uint8_t *extra, unsigned extra_n, unsigned channels, unsigned rate, unsigned block_align)
{
  if (!extra || extra_n < 18 || channels < 1 || channels > CATS_WMAPD_MAXCH || block_align < 64 || !rate) return NULL;
  cats_wmapd *d = (cats_wmapd *)calloc(1, sizeof *d);
  if (!d) return NULL;
  d->nch = channels;
  d->rate = rate;
  d->align = block_align;
  d->bps = extra[0] | extra[1] << 8;
  d->mask = extra[2] | extra[3] << 8 | extra[4] << 16 | (unsigned)extra[5] << 24;
  d->flags = extra[14] | extra[15] << 8;
  d->lfe = -1;
  if (d->mask & 8)
    for (unsigned m = 1; m < 16; m <<= 1)
      if (d->mask & m) d->lfe++;
  if (d->bps < 8 || d->bps > 32) goto fail;
  d->log2fs = cats_wmapd__ilog(block_align) + 4;
  d->len_prefix = (d->flags & 0x40) != 0;
  /* frame length */
  {
    unsigned bits;
    if (rate <= 16000) bits = 9;
    else if (rate <= 22050) bits = 10;
    else if (rate <= 48000) bits = 11;
    else if (rate <= 96000) bits = 12;
    else bits = 13;
    unsigned t = d->flags & 6;
    if (t == 2) bits++;
    else if (t == 4) bits--;
    else if (t == 6) bits -= 2;
    d->spf = 1u << bits;
  }
  if (d->spf > CATS_WMAPD_MAXFRAME || d->spf < 128) goto fail;
  unsigned lg = (d->flags & 0x38) >> 3;
  d->max_sub = 1u << lg;
  if (d->max_sub == 16 || d->max_sub == 4) d->max_sub_len_bit = 1;
  d->sub_len_bits = cats_wmapd__ilog(lg) + 1;
  d->min_sub = d->spf / d->max_sub;
  d->drc = (d->flags & 0x80) != 0;
  if (d->max_sub > CATS_WMAPD_MAXSUB || d->min_sub < 64) goto fail;
  unsigned nsizes = lg + 1;
  /* band layout per block size */
  {
    static const unsigned freq[28] = {100, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000, 2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000, 15500, 20675, 28575, 41375, 63875};
    for (unsigned i = 0; i < nsizes; i++) {
      int len = (int)(d->spf >> i), band = 1;
      d->sfb[i][0] = 0;
      for (int x = 0; x < CATS_WMAPD_MAXBANDS - 1 && d->sfb[i][band - 1] < len; x++) {
        int off = (int)(((uint64_t)len * 2 * freq[x]) / rate + 2);
        off &= ~3;
        if (off > d->sfb[i][band - 1]) d->sfb[i][band++] = off;
      }
      d->sfb[i][band - 1] = len;
      d->nsfb[i] = band - 1;
      int cut = (int)((440u * len + 3u * (rate >> 1) - 1) / rate);
      if (cut < 4) cut = 4;
      if (cut > len) cut = len;
      d->cutoff[i] = (unsigned)cut;
    }
    for (unsigned i = 0; i < nsizes; i++)
      for (int b = 0; b < d->nsfb[i]; b++) {
        int off = ((d->sfb[i][b] + d->sfb[i][b + 1] - 1) << i) >> 1;
        for (unsigned x = 0; x < nsizes; x++) {
          int v = 0;
          while (v + 1 < d->nsfb[x] && (d->sfb[x][v + 1] << x) < off) ++v;
          d->sfoff[i][x][b] = (int8_t)v;
        }
      }
  }
  /* VLC tries */
  {
    cats_wma__vlc *v = (cats_wma__vlc *)calloc(300, sizeof *v);
    if (!v) goto fail;
    int rc = cats_wma__trie_build(&d->t_sf, cats_wmapro__sf, 121);
    for (unsigned i = 0; i < 127 && !rc; i++) v[i] = cats_wmapro__vec4[i].vlc;
    if (!rc) rc = cats_wma__trie_build(&d->t_vec4, v, 127);
    for (unsigned i = 0; i < 256; i++) v[i] = cats_wmapro__vec2[i];
    v[256] = cats_wmapro__vec2escape;
    if (!rc) rc = cats_wma__trie_build(&d->t_vec2, v, 257);
    if (!rc) rc = cats_wma__trie_build(&d->t_vec1, cats_wmapro__vec1, 101);
    for (unsigned i = 0; i < 272; i++) {
      v[i].code = cats_wmapro__rl0[i].code;
      v[i].bits = cats_wmapro__rl0[i].bits;
    }
    if (!rc) rc = cats_wma__trie_build(&d->t_rl[0], v, 272);
    for (unsigned i = 0; i < 244; i++) {
      v[i].code = cats_wmapro__rl1[i].code;
      v[i].bits = cats_wmapro__rl1[i].bits;
    }
    if (!rc) rc = cats_wma__trie_build(&d->t_rl[1], v, 244);
    for (unsigned i = 0; i < 120; i++) {
      v[i].code = cats_wmapd__srl[i].code;
      v[i].bits = cats_wmapd__srl[i].bits;
    }
    if (!rc) rc = cats_wma__trie_build(&d->t_srl, v, 120);
    free(v);
    if (rc) goto fail;
  }
  for (unsigned i = 0; i < channels; i++) {
    d->c[i].out = (float *)calloc((size_t)2 * d->spf, sizeof(float));
    d->c[i].coef = (float *)calloc(d->spf, sizeof(float));
    if (!d->c[i].out || !d->c[i].coef) goto fail;
  }
  d->tmp = (float *)malloc(d->spf * sizeof(float));
  d->re = (float *)malloc((size_t)2 * d->spf * sizeof(float));
  d->im = (float *)malloc((size_t)2 * d->spf * sizeof(float));
  if (!d->tmp || !d->re || !d->im) goto fail;
  cats_wmapd_reset(d);
  return d;
fail:
  cats_wmapd_free(d);
  return NULL;
}

/* ---- transforms ---- */
/* H[j] = sum_k X[k] cos(pi/N (j + N/2 + 1/2 + N/2)(k + 1/2)), j < N: the middle half of the IMDCT */
static inline void cats_wmapd__imdct(cats_wmapd *d, const float *X, float *H, unsigned n)
{
  /* double-precision work arrays (2n complex) */
  const double pi = 3.14159265358979323846264338327950288, a = n / 2.0 + 0.5;
  unsigned len = 2 * n;
  double *re = (double *)malloc((size_t)len * 2 * sizeof(double)), *im = re + len;
  (void)d;
  if (!re) {
    memset(H, 0, n * sizeof(float));
    return;
  }
  for (unsigned k = 0; k < n; k++) {
    double ph = pi * a * k / n;
    re[k] = X[k] * cos(ph);
    im[k] = X[k] * sin(ph);
  }
  for (unsigned k = n; k < len; k++) re[k] = im[k] = 0;
  cats_wma__ifft(re, im, len);
  for (unsigned j = 0; j < n; j++) {
    unsigned t = n / 2 + j;
    double ph = pi * (0.5 * t + 0.5 * a) / n;
    H[j] = (float)(re[t] * cos(ph) - im[t] * sin(ph));
  }
  free(re);
}

static inline const float *cats_wmapd__window(cats_wmapd *d, unsigned n)
{
  unsigned i = cats_wmapd__ilog(n) - 6;
  if (i >= 8) return NULL;
  if (!d->win[i]) {
    d->win[i] = (float *)malloc(n * sizeof(float));
    if (!d->win[i]) return NULL;
    for (unsigned k = 0; k < n; k++) d->win[i][k] = (float)sin(3.14159265358979323846 * (k + 0.5) / (2.0 * n));
  }
  return d->win[i];
}

/* ---- bit helpers ---- */
static inline unsigned cats_wmapd__large(cats_wma__br *b)
{
  unsigned n = 8;
  if (cats_wma__get(b, 1)) {
    n += 8;
    if (cats_wma__get(b, 1)) {
      n += 8;
      if (cats_wma__get(b, 1)) n += 7;
    }
  }
  return cats_wma__get(b, n);
}

/* ---- frame decoding ---- */
static inline int cats_wmapd__tilehdr(cats_wmapd *d, cats_wma__br *b)
{
  unsigned num_samples[CATS_WMAPD_MAXCH] = {0};
  uint8_t has[CATS_WMAPD_MAXCH];
  unsigned ch_cur = d->nch, min_len = 0, fixed = 0;
  for (unsigned c = 0; c < d->nch; c++) d->c[c].num_sub = 0;
  if (d->max_sub == 1 || cats_wma__get(b, 1)) fixed = 1;
  do {
    for (unsigned c = 0; c < d->nch; c++) {
      if (num_samples[c] == min_len) {
        if (fixed || ch_cur == 1 || min_len == d->spf - d->min_sub) has[c] = 1;
        else has[c] = (uint8_t)cats_wma__get(b, 1);
      } else has[c] = 0;
    }
    unsigned sub_len, shift = 0;
    if (min_len == d->spf - d->min_sub) sub_len = d->min_sub;
    else {
      if (d->max_sub_len_bit) {
        if (cats_wma__get(b, 1)) shift = 1 + cats_wma__get(b, d->sub_len_bits - 1);
      } else shift = cats_wma__get(b, d->sub_len_bits);
      sub_len = d->spf >> shift;
      if (sub_len < d->min_sub || sub_len > d->spf) return -1;
    }
    min_len += sub_len;
    for (unsigned c = 0; c < d->nch; c++) {
      cats_wmapd__ch *ch = &d->c[c];
      if (has[c]) {
        if (ch->num_sub >= CATS_WMAPD_MAXSUB) return -1;
        ch->sub_len[ch->num_sub++] = sub_len;
        num_samples[c] += sub_len;
        if (num_samples[c] > d->spf) return -1;
      } else if (num_samples[c] <= min_len) {
        if (num_samples[c] < min_len) {
          ch_cur = 0;
          min_len = num_samples[c];
        }
        ++ch_cur;
      }
    }
    if (b->pos > b->nbits) return -1;
  } while (min_len < d->spf);
  return 0;
}

static inline int cats_wmapd__chtransform(cats_wmapd *d, cats_wma__br *b)
{
  d->ngrp = 0;
  if (d->nch < 2) return 0;
  unsigned remaining = d->ncur;
  if (cats_wma__get(b, 1)) return -4; /* channel transform bit */
  while (remaining && d->ngrp < d->ncur) {
    cats_wmapd__grp *g = &d->grp[d->ngrp];
    g->num = 0;
    g->transform = 0;
    if (remaining > 2) {
      for (unsigned i = 0; i < d->ncur; i++) {
        unsigned ci = d->cur[i];
        if (!d->c[ci].grouped && cats_wma__get(b, 1)) {
          g->ch[g->num++] = ci;
          d->c[ci].grouped = 1;
        }
      }
    } else {
      g->num = remaining;
      unsigned k = 0;
      for (unsigned i = 0; i < d->ncur; i++) {
        unsigned ci = d->cur[i];
        if (!d->c[ci].grouped) g->ch[k++] = ci;
        d->c[ci].grouped = 1;
      }
    }
    if (g->num == 2) {
      if (cats_wma__get(b, 1)) {
        if (cats_wma__get(b, 1)) return -4;
      } else g->transform = 1;
    } else if (g->num > 2) {
      if (cats_wma__get(b, 1)) return -4; /* decorrelation matrices: unsupported */
    }
    if (g->transform) {
      if (!cats_wma__get(b, 1)) {
        for (int i = 0; i < d->nsfb[d->table_idx]; i++) g->band[i] = (uint8_t)cats_wma__get(b, 1);
      } else memset(g->band, 1, sizeof g->band);
    }
    remaining -= g->num;
    d->ngrp++;
    if (g->num == 0) break;
  }
  return 0;
}

static inline int cats_wmapd__scalefactors(cats_wmapd *d, cats_wma__br *b)
{
  for (unsigned i = 0; i < d->ncur; i++) {
    cats_wmapd__ch *c = &d->c[d->cur[i]];
    int nb = (int)d->nbands;
    c->sf = c->sf_buf[!c->sf_idx];
    if (c->reuse_sf) {
      const int8_t *off = d->sfoff[d->table_idx][c->table_idx];
      for (int k = 0; k < nb; k++) c->sf[k] = c->sf_buf[c->sf_idx][off[k]];
    }
    if (!c->cur_sub || cats_wma__get(b, 1)) {
      if (!c->reuse_sf) {
        c->sf_step = (int)cats_wma__get(b, 2) + 1;
        int val = 45 / c->sf_step;
        for (int k = 0; k < nb; k++) {
          int s = cats_wma__vget(b, &d->t_sf);
          if (s < 0) return -1;
          val += s - 60;
          c->sf[k] = val;
        }
      } else {
        for (int k = 0; k < nb; k++) {
          int idx = cats_wma__vget(b, &d->t_srl), val, skip, sign;
          if (idx < 0) return -1;
          if (!idx) {
            uint32_t code = cats_wma__get(b, 14);
            val = (int)(code >> 6);
            sign = (int)(code & 1) - 1;
            skip = (int)((code & 0x3f) >> 1);
          } else if (idx == 1) break;
          else {
            skip = cats_wmapd__srl[idx].run;
            val = cats_wmapd__srl[idx].level;
            sign = (int)cats_wma__get(b, 1) - 1;
          }
          k += skip;
          if (k >= nb) return -1;
          c->sf[k] += (val ^ sign) - sign;
        }
      }
      c->sf_idx = !c->sf_idx;
      c->table_idx = (int)d->table_idx;
      c->reuse_sf = 1;
    }
    c->max_sf = c->sf[0];
    for (int k = 1; k < nb; k++)
      if (c->sf[k] > c->max_sf) c->max_sf = c->sf[k];
  }
  return 0;
}

static inline int cats_wmapd__coeffs(cats_wmapd *d, cats_wma__br *b, unsigned ci, int transmit_num_vec)
{
  cats_wmapd__ch *c = &d->c[ci];
  unsigned t = cats_wma__get(b, 1), cur = 0, num_zeros = 0, n = d->sub_len;
  int rl_mode = 0;
  float *co = c->coef;
  while ((transmit_num_vec || !rl_mode) && cur + 3 < (unsigned)c->num_vec) {
    unsigned vals[4];
    int idx = cats_wma__vget(b, &d->t_vec4);
    if (idx < 0) return -1;
    if (idx == 0) {
      for (unsigned i = 0; i < 4; i += 2) {
        int i2 = cats_wma__vget(b, &d->t_vec2);
        if (i2 < 0) return -1;
        if (i2 == 256) {
          unsigned v0, v1;
          int a = cats_wma__vget(b, &d->t_vec1);
          if (a < 0) return -1;
          v0 = (unsigned)a;
          if (v0 == 100) v0 += cats_wmapd__large(b);
          a = cats_wma__vget(b, &d->t_vec1);
          if (a < 0) return -1;
          v1 = (unsigned)a;
          if (v1 == 100) v1 += cats_wmapd__large(b);
          vals[i] = v0;
          vals[i + 1] = v1;
        } else {
          vals[i] = (unsigned)i2 >> 4;
          vals[i + 1] = (unsigned)i2 & 15;
        }
      }
    } else {
      unsigned s = (unsigned)cats_wmapro__vec4[idx].symbol - 1;
      vals[0] = s >> 12;
      vals[1] = (s >> 8) & 15;
      vals[2] = (s >> 4) & 15;
      vals[3] = s & 15;
    }
    for (unsigned i = 0; i < 4; i++) {
      if (vals[i]) {
        unsigned neg = !cats_wma__get(b, 1);
        co[cur] = neg ? -(float)vals[i] : (float)vals[i];
        num_zeros = 0;
      } else {
        co[cur] = 0;
        rl_mode |= (++num_zeros > (n >> 8));
      }
      ++cur;
    }
    if (b->pos > b->nbits) return -1;
  }
  if (cur < n) {
    for (unsigned k = cur; k < n; k++) co[k] = 0;
    const cats_wmapro__symbol *rl = t ? cats_wmapro__rl1 : cats_wmapro__rl0;
    unsigned off = cur, mask = n - 1;
    for (; off < n; off++) {
      int code = cats_wma__vget(b, &d->t_rl[t]);
      if (code < 0) return -1;
      if (code > 1) {
        off += rl[code].run;
        unsigned neg = !cats_wma__get(b, 1);
        co[off & mask] = neg ? -(float)rl[code].level : (float)rl[code].level;
      } else if (code == 1) break;
      else {
        unsigned level = cats_wmapd__large(b);
        if (cats_wma__get(b, 1)) {
          if (cats_wma__get(b, 1)) {
            if (cats_wma__get(b, 1)) return -1;
            off += cats_wma__get(b, d->esc_len) + 4;
          } else off += cats_wma__get(b, 2) + 1;
        }
        unsigned neg = !cats_wma__get(b, 1);
        co[off & mask] = neg ? -(float)level : (float)level;
      }
      if (b->pos > b->nbits) return -1;
    }
    if (off > n) return -1;
  }
  return 0;
}

static inline int cats_wmapd__subframe(cats_wmapd *d, cats_wma__br *b)
{
  unsigned offset = d->spf, sub_len = d->spf;
  long total = (long)d->spf * d->nch;
  int transmit_any = 0, transmit_num_vec = 0;
  for (unsigned i = 0; i < d->nch; i++) {
    d->c[i].grouped = 0;
    if (offset > d->c[i].decoded) {
      offset = d->c[i].decoded;
      if (d->c[i].cur_sub >= d->c[i].num_sub) return -1;
      sub_len = d->c[i].sub_len[d->c[i].cur_sub];
    }
  }
  d->ncur = 0;
  for (unsigned i = 0; i < d->nch; i++) {
    cats_wmapd__ch *c = &d->c[i];
    total -= c->decoded;
    if (offset == c->decoded && c->cur_sub < c->num_sub && sub_len == c->sub_len[c->cur_sub]) {
      total -= c->sub_len[c->cur_sub];
      c->decoded += c->sub_len[c->cur_sub];
      d->cur[d->ncur++] = i;
    }
  }
  if (!total) d->parsed_all = 1;
  d->table_idx = cats_wmapd__ilog(d->spf / sub_len);
  d->nbands = (unsigned)d->nsfb[d->table_idx];
  const int *sfb = d->sfb[d->table_idx];
  unsigned cutoff = d->cutoff[d->table_idx];
  d->sub_len = sub_len;
  d->esc_len = cats_wmapd__ilog(sub_len - 1) + 1;
  unsigned boff = offset + (d->spf >> 1);
  for (unsigned i = 0; i < d->ncur; i++) d->c[d->cur[i]].coef_off = boff;

  cats_wma__get(b, 1); /* seekable tile / reserved */
  if (cats_wma__get(b, 1)) { /* extended header: fill bits */
    unsigned fill = cats_wma__get(b, 2);
    if (!fill) {
      unsigned len = cats_wma__get(b, 4);
      fill = (len ? cats_wma__get(b, len) : 0) + 1;
    }
    b->pos += fill;
  }
  int rc = cats_wmapd__chtransform(d, b);
  if (rc) return rc;
  for (unsigned i = 0; i < d->ncur; i++) {
    cats_wmapd__ch *c = &d->c[d->cur[i]];
    c->transmit = (int)cats_wma__get(b, 1);
    if (c->transmit) transmit_any = 1;
  }
  if (transmit_any) {
    int quant_step = (int)(90 * d->bps >> 4);
    transmit_num_vec = (int)cats_wma__get(b, 1);
    if (transmit_num_vec) {
      unsigned nb = cats_wmapd__ilog((sub_len + 3) / 4) + 1;
      for (unsigned i = 0; i < d->ncur; i++) d->c[d->cur[i]].num_vec = (int)(cats_wma__get(b, nb) << 2);
    } else
      for (unsigned i = 0; i < d->ncur; i++) d->c[d->cur[i]].num_vec = (int)sub_len;
    int step = (int)cats_wma__get(b, 6);
    if (step >= 32) step -= 64;
    quant_step += step;
    if (step == -32 || step == 31) {
      int sign = (step == 31) - 1, quant = 0;
      while (b->pos + 5 < b->nbits && (step = (int)cats_wma__get(b, 5)) == 31) quant += 31;
      quant_step += ((quant + step) ^ sign) - sign;
    }
    if (d->ncur == 1) d->c[d->cur[0]].quant_step = quant_step;
    else {
      unsigned mlen = cats_wma__get(b, 3);
      for (unsigned i = 0; i < d->ncur; i++) {
        cats_wmapd__ch *c = &d->c[d->cur[i]];
        c->quant_step = quant_step;
        if (cats_wma__get(b, 1)) {
          if (mlen) c->quant_step += (int)cats_wma__get(b, mlen) + 1;
          else ++c->quant_step;
        }
      }
    }
    if (cats_wmapd__scalefactors(d, b) < 0) return -1;
  }
  for (unsigned i = 0; i < d->ncur; i++) {
    cats_wmapd__ch *c = &d->c[d->cur[i]];
    if (c->transmit && b->pos < b->nbits) {
      if (cats_wmapd__coeffs(d, b, d->cur[i], transmit_num_vec) < 0) return -1;
    } else memset(c->coef, 0, sub_len * sizeof(float));
  }
  /* inverse channel transform */
  for (unsigned g = 0; g < d->ngrp; g++) {
    cats_wmapd__grp *gr = &d->grp[g];
    if (!gr->transform || gr->num != 2) continue;
    float *x = d->c[gr->ch[0]].coef, *y = d->c[gr->ch[1]].coef;
    for (unsigned k = 0; k < d->nbands; k++) {
      unsigned s = (unsigned)sfb[k], e = (unsigned)sfb[k + 1];
      if (e > sub_len) e = sub_len;
      if (gr->band[k]) {
        for (unsigned j = s; j < e; j++) {
          float a = x[j], bb = y[j];
          x[j] = a - bb; /* matrix {1,-1; 1,1} for stereo */
          y[j] = a + bb;
        }
      } else if (d->nch == 2) {
        for (unsigned j = s; j < e; j++) {
          x[j] *= 0.70710678f;
          y[j] *= 0.70710678f;
        }
      }
    }
  }
  /* dequantise, IMDCT, window + overlap-add */
  float imdct_scale = (float)(2.0 / sub_len / (double)(1ull << (d->bps - 1)));
  for (unsigned i = 0; i < d->ncur; i++) {
    cats_wmapd__ch *c = &d->c[d->cur[i]];
    float *dst = c->out + boff;
    if (c->transmit) {
      for (unsigned k = 0; k < d->nbands; k++) {
        unsigned s = (unsigned)sfb[k], e = (unsigned)sfb[k + 1];
        if (e > sub_len) e = sub_len;
        int ex = c->quant_step - (c->max_sf - c->sf[k]) * c->sf_step;
        float q = (float)pow(10.0, ex / 20.0) * imdct_scale;
        for (unsigned j = s; j < e; j++) d->tmp[j] = c->coef[j] * q;
      }
      if ((int)d->cur[i] == d->lfe)
        for (unsigned j = cutoff; j < sub_len; j++) d->tmp[j] = 0;
      cats_wmapd__imdct(d, d->tmp, dst, sub_len);
    } else memset(dst, 0, sub_len * sizeof(float));
    /* window */
    unsigned winlen = c->prev_len;
    float *start = c->out + boff - (winlen >> 1);
    if (sub_len < winlen) {
      start += (winlen - sub_len) >> 1;
      winlen = sub_len;
    }
    const float *w = cats_wmapd__window(d, winlen);
    if (!w) return -1;
    unsigned len = winlen >> 1;
    for (unsigned k = 0; k < len; k++) {
      unsigned j = len - 1 - k;
      float s0 = start[k], s1 = start[len + j];
      float wi = w[k], wj = w[winlen - 1 - k];
      start[k] = s0 * wj - s1 * wi;
      start[len + j] = s0 * wi + s1 * wj;
    }
    c->prev_len = sub_len;
  }
  for (unsigned i = 0; i < d->ncur; i++) {
    cats_wmapd__ch *c = &d->c[d->cur[i]];
    if (c->cur_sub >= c->num_sub) return -1;
    ++c->cur_sub;
  }
  return 0;
}

static inline int cats_wmapd__emit(cats_wmapd *d)
{
  size_t need = (size_t)(d->npcm + d->spf) * d->nch;
  if (need > d->pcm_cap) {
    size_t cap = need * 2;
    float *p = (float *)realloc(d->pcm, cap * sizeof(float));
    if (!p) return -1;
    d->pcm = p;
    d->pcm_cap = cap;
  }
  float *o = d->pcm + d->npcm * d->nch;
  for (unsigned c = 0; c < d->nch; c++)
    for (unsigned i = 0; i < d->spf; i++) o[(size_t)i * d->nch + c] = d->c[c].out[i];
  d->npcm += d->spf;
  return 0;
}

/* Decode one length-prefixed frame held in buf[0..nbits). Returns the "more frames" flag (0/1) or <0 on error. */
static inline int cats_wmapd__frame(cats_wmapd *d, const uint8_t *buf, size_t nbits)
{
  cats_wma__br b = {buf, 0, nbits};
  unsigned len = cats_wma__get(&b, d->log2fs);
  if (len > nbits || len < d->log2fs + 2) return -1;
  b.nbits = len;
  if (cats_wmapd__tilehdr(d, &b) < 0) return -1;
  if (d->nch > 1 && cats_wma__get(&b, 1)) {
    if (cats_wma__get(&b, 1))
      for (unsigned i = 0; i < d->nch * d->nch; i++) cats_wma__get(&b, 4);
  }
  if (d->drc) cats_wma__get(&b, 8);
  if (cats_wma__get(&b, 1)) {
    unsigned sb = cats_wmapd__ilog(d->spf * 2);
    if (cats_wma__get(&b, 1)) cats_wma__get(&b, sb);
    if (cats_wma__get(&b, 1)) cats_wma__get(&b, sb);
  }
  d->parsed_all = 0;
  for (unsigned i = 0; i < d->nch; i++) {
    d->c[i].decoded = 0;
    d->c[i].cur_sub = 0;
    d->c[i].reuse_sf = 0;
  }
  while (!d->parsed_all) {
    int rc = cats_wmapd__subframe(d, &b);
    if (rc < 0 || b.pos > b.nbits) return -1;
  }
#ifdef CATS_WMAPD_DEBUG
  if (len != b.pos + 2) fprintf(stderr, "wmapd: frame len %u consumed %zu\n", len, b.pos);
#endif
  int more = (int)((buf[(len - 1) >> 3] >> (7 - ((len - 1) & 7))) & 1);
  if (d->skip_first) d->skip_first = 0;
  else if (cats_wmapd__emit(d) < 0) return -1;
  /* keep the second half of the overlap for the next frame */
  for (unsigned c = 0; c < d->nch; c++) memmove(d->c[c].out, d->c[c].out + d->spf, (d->spf >> 1) * sizeof(float));
  d->frames_ok++;
  return more;
}

/* ---- packet level (bit reservoir) ---- */
static inline void cats_wmapd__bitcopy(uint8_t *dst, size_t dpos, const uint8_t *src, size_t spos, size_t n)
{
  while (n) {
    if (!(dpos & 7) && !(spos & 7) && n >= 8) {
      size_t bytes = n >> 3;
      memcpy(dst + (dpos >> 3), src + (spos >> 3), bytes);
      dpos += bytes * 8;
      spos += bytes * 8;
      n -= bytes * 8;
      continue;
    }
    unsigned bit = (src[spos >> 3] >> (7 - (spos & 7))) & 1u;
    uint8_t m = (uint8_t)(0x80u >> (dpos & 7));
    if (bit) dst[dpos >> 3] |= m;
    else dst[dpos >> 3] &= (uint8_t)~m;
    dpos++;
    spos++;
    n--;
  }
}

static inline int cats_wmapd__reserve(uint8_t **p, size_t *cap, size_t bits)
{
  size_t need = (bits >> 3) + 16;
  if (need <= *cap) return 0;
  uint8_t *q = (uint8_t *)realloc(*p, need * 2);
  if (!q) return -1;
  *p = q;
  *cap = need * 2;
  return 0;
}

/* Feed one ASF audio object (block_align bytes). Returns the number of PCM frames now available at *pcm
 * (interleaved float), 0 if none, <0 on a fatal error. The data stays valid until the next call. */
static inline int cats_wmapd_packet(cats_wmapd *d, const uint8_t *pkt, size_t n, const float **pcm)
{
  d->npcm = 0;
  if (pcm) *pcm = d->pcm;
  if (n < d->align) return 0;
  size_t nbits = (size_t)d->align * 8;
  cats_wma__br b = {pkt, 0, nbits};
  unsigned seq = cats_wma__get(&b, 4);
  cats_wma__get(&b, 2);
  unsigned nbp = cats_wma__get(&b, d->log2fs);
  int loss = d->have_seq && ((d->seq + 1) & 15) != seq;
  d->have_seq = 1;
  d->seq = seq;
  if (loss) d->pend_bits = 0;
  int done = 0;
  if (nbp > 0) {
    size_t rem = nbits - b.pos;
    if (nbp >= rem) {
      nbp = (unsigned)rem;
      done = 1;
    }
    if (d->pend_bits && !loss) {
      if (cats_wmapd__reserve(&d->pend, &d->pend_cap, d->pend_bits + nbp) < 0) return -1;
      cats_wmapd__bitcopy(d->pend, d->pend_bits, pkt, b.pos, nbp);
      size_t tot = d->pend_bits + nbp;
      unsigned fs = 0;
      if (tot > d->log2fs) {
        cats_wma__br pb = {d->pend, 0, tot};
        fs = cats_wma__get(&pb, d->log2fs);
      }
      if (fs == tot) {
        if (cats_wmapd__frame(d, d->pend, tot) < 0) d->errors++;
      } else d->errors++;
    }
    d->pend_bits = 0;
    b.pos += nbp;
  } else d->pend_bits = 0;
  while (!done) {
    size_t rem = nbits - b.pos;
    unsigned fs = 0;
    if (rem > d->log2fs) {
      cats_wma__br pb = {pkt, b.pos, nbits};
      fs = cats_wma__get(&pb, d->log2fs);
    }
    if (fs && fs <= rem) {
      if (cats_wmapd__reserve(&d->fbuf, &d->fbuf_cap, fs) < 0) return -1;
      cats_wmapd__bitcopy(d->fbuf, 0, pkt, b.pos, fs);
      int more = cats_wmapd__frame(d, d->fbuf, fs);
      if (more < 0) {
        d->errors++;
        more = 1;
      }
      b.pos += fs;
      if (!more) done = 1;
    } else done = 1;
  }
  if (nbits > b.pos) {
    size_t rem = nbits - b.pos;
    if (cats_wmapd__reserve(&d->pend, &d->pend_cap, rem) < 0) return -1;
    cats_wmapd__bitcopy(d->pend, 0, pkt, b.pos, rem);
    d->pend_bits = rem;
  } else d->pend_bits = 0;
  if (pcm) *pcm = d->pcm;
  return (int)d->npcm;
}

#endif /* CATS_WMAPD_H */
