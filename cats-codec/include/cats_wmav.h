/* cats_wmav.h - Windows Media Audio Standard (version 2, tag 0x161) decoder for streams from real encoders:
 * bit reservoir, variable block lengths, exponent VLC, noise substitution.
 *
 *   cats_wmav *d = cats_wmav_new(extra, extra_n, channels, rate, bit_rate, block_align);   // NULL if unsupported
 *   int n = cats_wmav_packet(d, packet, packet_bytes, &pcm);   // interleaved float in [-1,1]; n frames (may be 0)
 *   // cats_wmav_packet_f64 accepts const double ** for full precision.
 *   cats_wmav_reset(d);                                         // after a seek
 *   cats_wmav_free(d);
 *
 * Each packet is one ASF audio object of block_align bytes.  The LSP exponent coding of version 1 is not
 * supported (cats_wmav_new returns NULL).  Uses the coefficient/exponent code tables of cats_wma.h.  MPL-2.0. */
#ifndef CATS_WMAV_H
#define CATS_WMAV_H
#include "cats_wma.h"
#include <math.h>

#define CATS_WMAV_MINBITS 7
#define CATS_WMAV_MAXBITS 11
#define CATS_WMAV_NSIZES (CATS_WMAV_MAXBITS - CATS_WMAV_MINBITS + 1)
#define CATS_WMAV_MAXN (1 << CATS_WMAV_MAXBITS)
#define CATS_WMAV_NOISE 8192
#define CATS_WMAV_MAXHIGH 16

/* table numbers of the format: exponent band widths (first value = count) for the short blocks */
static const uint8_t cats_wmav__eb22050[3][25] = {
  {10, 4, 8, 4, 8, 8, 12, 20, 24, 24, 16},
  {14, 4, 8, 8, 4, 12, 12, 16, 24, 16, 20, 24, 32, 40, 36},
  {23, 4, 4, 4, 8, 4, 4, 8, 8, 8, 8, 8, 12, 12, 16, 16, 24, 24, 32, 44, 48, 60, 84, 72}};
static const uint8_t cats_wmav__eb32000[3][25] = {
  {11, 4, 4, 8, 4, 4, 12, 16, 24, 20, 28, 4},
  {15, 4, 8, 4, 4, 8, 8, 16, 20, 12, 20, 20, 28, 40, 56, 8},
  {16, 8, 4, 8, 8, 12, 16, 20, 24, 40, 32, 32, 44, 56, 80, 112, 16}};
static const uint8_t cats_wmav__eb44100[3][25] = {
  {12, 4, 4, 4, 4, 4, 8, 8, 8, 12, 16, 20, 36},
  {15, 4, 8, 4, 8, 8, 4, 8, 8, 12, 12, 12, 24, 28, 40, 76},
  {17, 4, 8, 8, 4, 12, 12, 8, 8, 24, 16, 20, 24, 32, 40, 60, 80, 152}};
/* noise gain codes */
static const cats_wma__vlc cats_wmav__hgain[37] = {
  {0x00003, 10}, {0x002e7, 12}, {0x00001, 10}, {0x005cd, 13}, {0x0005d, 9}, {0x005c9, 13}, {0x0005e, 9}, {0x00003, 8},
  {0x00016, 7}, {0x0000b, 5}, {0x00001, 5}, {0x00006, 4}, {0x00001, 4}, {0x00006, 3}, {0x00004, 3}, {0x00005, 3},
  {0x00004, 4}, {0x00007, 3}, {0x00003, 4}, {0x00007, 4}, {0x00004, 5}, {0x0000a, 5}, {0x0000a, 6}, {0x00002, 8},
  {0x00003, 7}, {0x00000, 10}, {0x00005, 8}, {0x00002, 10}, {0x0005f, 9}, {0x00004, 8}, {0x00003, 9}, {0x00002, 9},
  {0x005c8, 13}, {0x000b8, 10}, {0x005ca, 13}, {0x005cb, 13}, {0x005cc, 13}};

typedef struct {
  unsigned ch, rate, block_align;
  int use_reservoir, use_var, noise_coding;
  int frame_len_bits, frame_len, nsizes, byte_offset_bits;
  int exp_sizes[CATS_WMAV_NSIZES];
  uint16_t exp_bands[CATS_WMAV_NSIZES][25];
  int high_start[CATS_WMAV_NSIZES], coefs_end[CATS_WMAV_NSIZES];
  int exp_high_sizes[CATS_WMAV_NSIZES], exp_high_bands[CATS_WMAV_NSIZES][CATS_WMAV_MAXHIGH];
  cats_wma__trie coef_trie[2], exp_trie, hgain_trie;
  uint16_t *run[2];
  float *level[2];
  /* state */
  int reset_block_lengths, block_len_bits, next_block_len_bits, prev_block_len_bits, block_len, block_num, block_pos;
  int ms_stereo, channel_coded[2], exp_bsize[2];
  double max_exp[2];
  double exponents[2][CATS_WMAV_MAXN];
  float coefs1[2][CATS_WMAV_MAXN];
  double coefs[2][CATS_WMAV_MAXN];
  double output[CATS_WMAV_MAXN * 2];
  double frame_out[2][CATS_WMAV_MAXN * 2];
  int high_coded[2][CATS_WMAV_MAXHIGH], high_val[2][CATS_WMAV_MAXHIGH];
  double *window[CATS_WMAV_NSIZES];
  double *fft_work; /* real and imaginary buffers shared by successive blocks */
  double *pre[CATS_WMAV_NSIZES], *post[CATS_WMAV_NSIZES];   /* IMDCT twiddles: cos, sin pairs */
  double noise_tab[CATS_WMAV_NOISE];
  int noise_index;
  double noise_mult;
  uint8_t *last;     /* reservoir: end of the previous packet */
  size_t last_len, last_cap;
  int last_bitoffset;
  float *pcm;
  double *pcm64;
  size_t pcm_cap;
} cats_wmav;

static inline void cats_wmav_reset(cats_wmav *d)
{
  d->last_len = 0;
  d->last_bitoffset = 0;
  d->noise_index = 0;
  memset(d->exp_bsize, 0, sizeof d->exp_bsize);
  memset(d->exponents, 0, sizeof d->exponents);
  memset(d->max_exp, 0, sizeof d->max_exp);
  d->reset_block_lengths = 1;
  memset(d->frame_out, 0, sizeof d->frame_out);
  d->block_len_bits = d->next_block_len_bits = d->prev_block_len_bits = d->frame_len_bits;
}

static inline void cats_wmav_free(cats_wmav *d)
{
  if (!d) return;
  for (int i = 0; i < 2; i++) {
    free(d->coef_trie[i].node);
    free(d->run[i]);
    free(d->level[i]);
  }
  free(d->exp_trie.node);
  free(d->hgain_trie.node);
  for (int i = 0; i < CATS_WMAV_NSIZES; i++) {
    free(d->window[i]);
    free(d->pre[i]);
    free(d->post[i]);
  }
  free(d->last);
  free(d->pcm);
  free(d->pcm64);
  free(d->fft_work);
  free(d);
}

static inline int cats_wmav__runlevel(const cats_wma__book *bk, uint16_t **run, float **level)
{
  unsigned n = 0;
  /* symbol count: the VLC table sizes are 666, 555, 1336, 1072, 476, 435 */
  n = bk->vlc == cats_wma__vlc0 ? 666 : bk->vlc == cats_wma__vlc1 ? 555 : bk->vlc == cats_wma__vlc2 ? 1336
    : bk->vlc == cats_wma__vlc3 ? 1072 : bk->vlc == cats_wma__vlc4 ? 476 : 435;
  *run = (uint16_t *)calloc(n, sizeof(uint16_t));
  *level = (float *)calloc(n, sizeof(float));
  if (!*run || !*level) return -1;
  unsigned i = 2, k = 0, lv = 1;
  while (i < n && k < bk->nlevels) {
    unsigned l = bk->levels[k++];
    for (unsigned j = 0; j < l && i < n; j++, i++) {
      (*run)[i] = (uint16_t)j;
      (*level)[i] = (float)lv;
    }
    lv++;
  }
  return 0;
}
static inline unsigned cats_wmav__nsym(const cats_wma__book *bk)
{
  return bk->vlc == cats_wma__vlc0 ? 666 : bk->vlc == cats_wma__vlc1 ? 555 : bk->vlc == cats_wma__vlc2 ? 1336
    : bk->vlc == cats_wma__vlc3 ? 1072 : bk->vlc == cats_wma__vlc4 ? 476 : 435;
}

static inline cats_wmav *cats_wmav_new(const uint8_t *extra, size_t extra_n, unsigned ch, unsigned rate, unsigned bit_rate, unsigned block_align)
{
  if (!ch || ch > 2 || !rate || rate > 50000 || !bit_rate || !block_align || extra_n < 6 || !extra) return NULL;
  unsigned flags2 = (unsigned)extra[4] | ((unsigned)extra[5] << 8);
  if (!(flags2 & 1)) return NULL;   /* LSP exponents (version 1 style) are not supported */
  cats_wmav *d = (cats_wmav *)calloc(1, sizeof *d);
  if (!d) return NULL;
  d->ch = ch; d->rate = rate; d->block_align = block_align;
  d->use_reservoir = (flags2 >> 1) & 1;
  d->use_var = (flags2 >> 2) & 1;
  if (extra_n >= 8 && flags2 == 0xd && d->use_var) d->use_var = 0;
  d->frame_len_bits = rate <= 16000 ? 9 : rate <= 22050 ? 10 : 11;
  d->frame_len = 1 << d->frame_len_bits;
  d->fft_work = (double *)malloc((size_t)4 * d->frame_len * sizeof(double));
  if (!d->fft_work) goto fail;
  if (d->use_var) {
    int nb = (int)((flags2 >> 3) & 3) + 1;
    if (bit_rate / ch >= 32000) nb += 2;
    int nb_max = d->frame_len_bits - CATS_WMAV_MINBITS;
    if (nb > nb_max) nb = nb_max;
    d->nsizes = nb + 1;
  } else d->nsizes = 1;
  d->noise_coding = 1;
  double high_freq = rate * 0.5;
  unsigned r1 = rate >= 44100 ? 44100 : rate >= 22050 ? 22050 : rate >= 16000 ? 16000 : rate >= 11025 ? 11025 : 8000;
  float bps = (float)bit_rate / (float)(ch * rate), bps1 = bps;
  d->byte_offset_bits = (int)floor(log2((double)(int)(bps * d->frame_len / 8.0 + 0.5))) + 2;
  if (ch == 2) bps1 = bps * 1.6f;
  if (r1 == 44100) {
    if (bps1 >= 0.61f) d->noise_coding = 0; else high_freq *= 0.4;
  } else if (r1 == 22050) {
    if (bps1 >= 1.16f) d->noise_coding = 0; else if (bps1 >= 0.72f) high_freq *= 0.7; else high_freq *= 0.6;
  } else if (r1 == 16000) {
    high_freq *= bps > 0.5f ? 0.5 : 0.3;
  } else if (r1 == 11025) high_freq *= 0.7;
  else if (r1 == 8000) {
    if (bps <= 0.625f) high_freq *= 0.5; else if (bps > 0.75f) d->noise_coding = 0; else high_freq *= 0.65;
  } else high_freq *= bps >= 0.8f ? 0.75 : bps >= 0.6f ? 0.6 : 0.5;
  for (int k = 0; k < d->nsizes; k++) {
    int block_len = d->frame_len >> k, a = d->frame_len_bits - CATS_WMAV_MINBITS - k;
    const uint8_t *table = NULL;
    if (a < 3) table = rate >= 44100 ? cats_wmav__eb44100[a] : rate >= 32000 ? cats_wmav__eb32000[a] : rate >= 22050 ? cats_wmav__eb22050[a] : NULL;
    if (table) {
      int n = *table++;
      for (int i = 0; i < n; i++) d->exp_bands[k][i] = table[i];
      d->exp_sizes[k] = n;
    } else {
      int j = 0, lpos = 0;
      for (int i = 0; i < 25; i++) {
        int pos = ((block_len * 2 * (int)cats_wma__freq[i]) + ((int)rate << 1)) / (4 * (int)rate);
        pos <<= 2;
        if (pos > block_len) pos = block_len;
        if (pos > lpos) d->exp_bands[k][j++] = (uint16_t)(pos - lpos);
        if (pos >= block_len) break;
        lpos = pos;
      }
      d->exp_sizes[k] = j;
    }
    d->coefs_end[k] = (d->frame_len - ((d->frame_len * 9) / 100)) >> k;
    d->high_start[k] = (int)((block_len * 2 * high_freq) / rate + 0.5);
    int j = 0, pos = 0;
    for (int i = 0; i < d->exp_sizes[k]; i++) {
      int start = pos, end;
      pos += d->exp_bands[k][i];
      end = pos;
      if (start < d->high_start[k]) start = d->high_start[k];
      if (end > d->coefs_end[k]) end = d->coefs_end[k];
      if (end > start && j < CATS_WMAV_MAXHIGH) d->exp_high_bands[k][j++] = end - start;
    }
    d->exp_high_sizes[k] = j;
    /* sine window of block_len taps, IMDCT twiddles of order block_len */
    d->window[k] = (double *)malloc((size_t)block_len * sizeof(double));
    d->pre[k] = (double *)malloc((size_t)block_len * 2 * sizeof(double));
    d->post[k] = (double *)malloc((size_t)block_len * 2 * sizeof(double));
    if (!d->window[k] || !d->pre[k] || !d->post[k]) goto fail;
    const double pi = 3.14159265358979323846264338327950288, aa = block_len / 2.0 + 0.5;
    for (int i = 0; i < block_len; i++) {
      d->window[k][i] = sin(pi * (i + 0.5) / (2.0 * block_len));
      double ph = pi * aa * i / block_len;
      d->pre[k][2 * i] = cos(ph); d->pre[k][2 * i + 1] = sin(ph);
      unsigned t = (unsigned)block_len / 2 + (unsigned)i;
      ph = pi * (0.5 * t + 0.5 * aa) / block_len;
      d->post[k][2 * i] = cos(ph); d->post[k][2 * i + 1] = sin(ph);
    }
  }
  if (d->noise_coding) {
    d->noise_mult = 0.02;
    unsigned seed = 1;
    double norm = (double)((1.0 / (double)(1ll << 31)) * sqrt(3.0) * d->noise_mult);
    for (int i = 0; i < CATS_WMAV_NOISE; i++) {
      seed = seed * 314159u + 1;
      d->noise_tab[i] = (double)(int)seed * norm;
    }
  }
  int tbl = 2;
  if (rate >= 32000) tbl = bps1 < 0.72f ? 0 : bps1 < 1.16f ? 1 : 2;
  for (int i = 0; i < 2; i++) {
    const cats_wma__book *bk = &cats_wma__books[tbl * 2 + i];
    if (cats_wma__trie_build(&d->coef_trie[i], bk->vlc, cats_wmav__nsym(bk))) goto fail;
    if (cats_wmav__runlevel(bk, &d->run[i], &d->level[i])) goto fail;
  }
  if (cats_wma__trie_build(&d->exp_trie, cats_wma__sf, 121)) goto fail;
  if (cats_wma__trie_build(&d->hgain_trie, cats_wmav__hgain, 37)) goto fail;
  d->last_cap = 32768 + 16;
  d->last = (uint8_t *)malloc(d->last_cap);
  d->pcm_cap = (size_t)16 * d->frame_len * ch;
  d->pcm64 = (double *)malloc(d->pcm_cap * sizeof(double));
  if (!d->last || !d->pcm64) goto fail;
  cats_wmav_reset(d);
  return d;
fail:
  cats_wmav_free(d);
  return NULL;
}

/* ---- block decoding ---- */
static const double cats_wmav__pow16[] = {0};
static inline double cats_wmav__exp16(int i) { return pow(10.0, i / 16.0); }

static inline int cats_wmav__decode_exp(cats_wmav *d, cats_wma__br *b, int ch)
{
  const uint16_t *ptr = d->exp_bands[d->frame_len_bits - d->block_len_bits];
  double *q = d->exponents[ch], *q_end = q + d->block_len, max_scale = 0;
  int last_exp = 36;
  while (q < q_end) {
    int code = cats_wma__vget(b, &d->exp_trie);
    if (code < 0) return -1;
    last_exp += code - 60;
    if ((unsigned)last_exp + 60 >= 156) return -1;
    double v = cats_wmav__exp16(last_exp);
    if (v > max_scale) max_scale = v;
    int n = *ptr++;
    while (n-- > 0 && q < q_end) *q++ = v;
  }
  d->max_exp[ch] = max_scale;
  return 0;
}

static inline int cats_wmav__total_gain_bits(int g) { return g < 15 ? 13 : g < 32 ? 12 : g < 40 ? 11 : g < 45 ? 10 : 9; }

static inline int cats_wmav__runlevel_decode(cats_wmav *d, cats_wma__br *b, int tix, float *ptr, int num_coefs, int block_len, int coef_nb_bits)
{
  int offset = 0;
  unsigned mask = (unsigned)block_len - 1;
  for (; offset < num_coefs; offset++) {
    int code = cats_wma__vget(b, &d->coef_trie[tix]);
    if (code < 0) return -1;
    if (code > 1) {
      offset += d->run[tix][code];
      int neg = (int)cats_wma__get(b, 1);
      float v = d->level[tix][code];
      ptr[(unsigned)offset & mask] = neg ? -v : v;
    } else if (code == 1) break;
    else {
      int level = (int)cats_wma__get(b, (unsigned)coef_nb_bits);
      offset += (int)cats_wma__get(b, (unsigned)d->frame_len_bits);
      int neg = (int)cats_wma__get(b, 1);
      ptr[(unsigned)offset & mask] = (float)(neg ? -level : level);
    }
  }
  return offset > num_coefs ? -1 : 0;
}

/* y[0..2N): sum_k X[k] cos(pi/N (j + 1/2 + N/2)(k + 1/2)), scaled */
static inline void cats_wmav__imdct(cats_wmav *d, int sz, const double *X, double *y, double scale)
{
  unsigned n = (unsigned)d->frame_len >> sz, len = 2 * n;
  double *re = d->fft_work, *im = re + len;
  const double *pre = d->pre[sz], *post = d->post[sz];
  for (unsigned k = 0; k < n; k++) { re[k] = X[k] * pre[2 * k]; im[k] = X[k] * pre[2 * k + 1]; }
  for (unsigned k = n; k < len; k++) re[k] = im[k] = 0;
  cats_wma__ifft(re, im, len);
  for (unsigned j = 0; j < n; j++) {
    unsigned t = n / 2 + j;
    y[n / 2 + j] = (re[t] * post[2 * j] - im[t] * post[2 * j + 1]) * scale;
  }
  for (unsigned i = 0; i < n / 2; i++) { y[i] = -y[n - 1 - i]; y[3 * n / 2 + i] = y[3 * n / 2 - 1 - i]; }
}

static inline void cats_wmav__window(cats_wmav *d, double *out)
{
  double *in = d->output;
  int block_len, bsize, n;
  if (d->block_len_bits <= d->prev_block_len_bits) {
    block_len = d->block_len;
    bsize = d->frame_len_bits - d->block_len_bits;
    for (int i = 0; i < block_len; i++) out[i] += in[i] * d->window[bsize][i];
  } else {
    block_len = 1 << d->prev_block_len_bits;
    n = (d->block_len - block_len) / 2;
    bsize = d->frame_len_bits - d->prev_block_len_bits;
    for (int i = 0; i < block_len; i++) out[n + i] += in[n + i] * d->window[bsize][i];
    memcpy(out + n + block_len, in + n + block_len, (size_t)n * sizeof(double));
  }
  out += d->block_len;
  in += d->block_len;
  if (d->block_len_bits <= d->next_block_len_bits) {
    block_len = d->block_len;
    bsize = d->frame_len_bits - d->block_len_bits;
    for (int i = 0; i < block_len; i++) out[i] = in[i] * d->window[bsize][block_len - 1 - i];
  } else {
    block_len = 1 << d->next_block_len_bits;
    n = (d->block_len - block_len) / 2;
    bsize = d->frame_len_bits - d->next_block_len_bits;
    memcpy(out, in, (size_t)n * sizeof(double));
    for (int i = 0; i < block_len; i++) out[n + i] = in[n + i] * d->window[bsize][block_len - 1 - i];
    memset(out + n + block_len, 0, (size_t)n * sizeof(double));
  }
}

/* 0 = ok, 1 = last block of the frame, -1 = error */
static inline int cats_wmav__block(cats_wmav *d, cats_wma__br *b)
{
  int nb_coefs[2], total_gain = 1, coef_nb_bits, bsize;
  if (d->use_var) {
    int n = 0;
    while ((1 << n) < d->nsizes) n++;   /* av_log2(nsizes - 1) + 1 */
    n = 0;
    for (int t = d->nsizes - 1; t > 0; t >>= 1) n++;
    n += 0;
    n = n ? n : 1;
    n = 0; for (int t = d->nsizes - 1; t; t >>= 1) n++;
    if (d->reset_block_lengths) {
      d->reset_block_lengths = 0;
      int v = (int)cats_wma__get(b, (unsigned)n);
      if (v >= d->nsizes) return -1;
      d->prev_block_len_bits = d->frame_len_bits - v;
      v = (int)cats_wma__get(b, (unsigned)n);
      if (v >= d->nsizes) return -1;
      d->block_len_bits = d->frame_len_bits - v;
    } else {
      d->prev_block_len_bits = d->block_len_bits;
      d->block_len_bits = d->next_block_len_bits;
    }
    int v = (int)cats_wma__get(b, (unsigned)n);
    if (v >= d->nsizes) return -1;
    d->next_block_len_bits = d->frame_len_bits - v;
  } else {
    d->next_block_len_bits = d->prev_block_len_bits = d->block_len_bits = d->frame_len_bits;
  }
  if (d->frame_len_bits - d->block_len_bits >= d->nsizes) return -1;
  d->block_len = 1 << d->block_len_bits;
  if (d->block_pos + d->block_len > d->frame_len) return -1;
  if (d->ch == 2) d->ms_stereo = (int)cats_wma__get(b, 1);
  int any = 0;
  for (unsigned ch = 0; ch < d->ch; ch++) {
    d->channel_coded[ch] = (int)cats_wma__get(b, 1);
    any |= d->channel_coded[ch];
  }
  bsize = d->frame_len_bits - d->block_len_bits;
  if (any) {
    for (;;) {
      if (b->pos + 7 > b->nbits) return -1;
      int a = (int)cats_wma__get(b, 7);
      total_gain += a;
      if (a != 127) break;
    }
    coef_nb_bits = cats_wmav__total_gain_bits(total_gain);
    int n = d->coefs_end[bsize];
    for (unsigned ch = 0; ch < d->ch; ch++) nb_coefs[ch] = n;
    if (d->noise_coding) {
      for (unsigned ch = 0; ch < d->ch; ch++)
        if (d->channel_coded[ch])
          for (int i = 0; i < d->exp_high_sizes[bsize]; i++) {
            int a = (int)cats_wma__get(b, 1);
            d->high_coded[ch][i] = a;
            if (a) nb_coefs[ch] -= d->exp_high_bands[bsize][i];
          }
      for (unsigned ch = 0; ch < d->ch; ch++)
        if (d->channel_coded[ch]) {
          int val = (int)0x80000000;
          for (int i = 0; i < d->exp_high_sizes[bsize]; i++)
            if (d->high_coded[ch][i]) {
              if (val == (int)0x80000000) val = (int)cats_wma__get(b, 7) - 19;
              else {
                int code = cats_wma__vget(b, &d->hgain_trie);
                if (code < 0) return -1;
                val += code - 18;
              }
              d->high_val[ch][i] = val;
            }
        }
    }
    if (d->block_len_bits == d->frame_len_bits || cats_wma__get(b, 1)) {
      for (unsigned ch = 0; ch < d->ch; ch++)
        if (d->channel_coded[ch]) {
          if (cats_wmav__decode_exp(d, b, (int)ch) < 0) return -1;
          d->exp_bsize[ch] = bsize;
        }
    }
    for (unsigned ch = 0; ch < d->ch; ch++)
      if (d->channel_coded[ch]) {
        int tix = ch == 1 && d->ms_stereo;
        memset(d->coefs1[ch], 0, (size_t)d->block_len * sizeof(float));
        cats_wmav__runlevel_decode(d, b, tix, d->coefs1[ch], nb_coefs[ch], d->block_len, coef_nb_bits);
      }
    double mdct_norm = 2.0 / d->block_len;
    for (unsigned ch = 0; ch < d->ch; ch++) {
      if (!d->channel_coded[ch]) continue;
      const float *coefs1 = d->coefs1[ch];
      double *exponents = d->exponents[ch], *coefs = d->coefs[ch];
      int esize = d->exp_bsize[ch];
      if (!(d->max_exp[ch] > 0)) return -1; /* no reusable exponent data after a reset */
      double mult = pow(10.0, total_gain * 0.05) / d->max_exp[ch] * mdct_norm;
      if (d->noise_coding) {
        double mult1 = mult;
        int n1 = d->exp_high_sizes[bsize];
        double exp_power[CATS_WMAV_MAXHIGH];
        int last_high = 0;
        const double *ex = d->exponents[ch] + (d->high_start[bsize] << bsize >> esize);
        for (int j = 0; j < n1; j++) {
          int nn = d->exp_high_bands[bsize][j];
          if (d->high_coded[ch][j]) {
            double e2 = 0;
            for (int i = 0; i < nn; i++) { double v = ex[i << bsize >> esize]; e2 += v * v; }
            exp_power[j] = e2 / nn;
            last_high = j;
          }
          ex += nn << bsize >> esize;
        }
        ex = d->exponents[ch];
        for (int j = -1; j < n1; j++) {
          int nn = j < 0 ? d->high_start[bsize] : d->exp_high_bands[bsize][j];
          if (j >= 0 && d->high_coded[ch][j]) {
            mult1 = sqrt(exp_power[j] / exp_power[last_high]);
            mult1 = mult1 * pow(10.0, d->high_val[ch][j] * 0.05);
            mult1 = mult1 / (d->max_exp[ch] * d->noise_mult);
            mult1 *= mdct_norm;
            for (int i = 0; i < nn; i++) {
              double noise = d->noise_tab[d->noise_index];
              d->noise_index = (d->noise_index + 1) & (CATS_WMAV_NOISE - 1);
              *coefs++ = noise * ex[i << bsize >> esize] * mult1;
            }
          } else {
            for (int i = 0; i < nn; i++) {
              double noise = d->noise_tab[d->noise_index];
              d->noise_index = (d->noise_index + 1) & (CATS_WMAV_NOISE - 1);
              *coefs++ = (*coefs1++ + noise) * ex[i << bsize >> esize] * mult;
            }
          }
          ex += nn << bsize >> esize;
        }
        int nn = d->block_len - d->coefs_end[bsize];
        mult1 = mult * ex[(-(1 << bsize)) >> esize];
        for (int i = 0; i < nn; i++) {
          *coefs++ = d->noise_tab[d->noise_index] * mult1;
          d->noise_index = (d->noise_index + 1) & (CATS_WMAV_NOISE - 1);
        }
      } else {
        int n = nb_coefs[ch];
        for (int i = 0; i < n; i++) *coefs++ = coefs1[i] * exponents[i << bsize >> esize] * mult;
        n = d->block_len - d->coefs_end[bsize];
        for (int i = 0; i < n; i++) *coefs++ = 0.0f;
      }
    }
    if (d->ms_stereo && d->channel_coded[1]) {
      if (!d->channel_coded[0]) {
        memset(d->coefs[0], 0, (size_t)d->block_len * sizeof(double));
        d->channel_coded[0] = 1;
      }
      for (int i = 0; i < d->block_len; i++) {
        double a = d->coefs[0][i], c = d->coefs[1][i];
        d->coefs[0][i] = a + c;
        d->coefs[1][i] = a - c;
      }
    }
  }
  for (unsigned ch = 0; ch < d->ch; ch++) {
    int n4 = d->block_len / 2;
    if (d->channel_coded[ch]) cats_wmav__imdct(d, bsize, d->coefs[ch], d->output, 1.0 / 32768.0);
    else if (!(d->ms_stereo && ch == 1)) memset(d->output, 0, sizeof d->output);
    int index = d->frame_len / 2 + d->block_pos - n4;
    cats_wmav__window(d, &d->frame_out[ch][index]);
  }
  d->block_num++;
  d->block_pos += d->block_len;
  return d->block_pos >= d->frame_len ? 1 : 0;
}

static inline int cats_wmav__frame(cats_wmav *d, cats_wma__br *b, double *out)
{
  d->block_num = 0;
  d->block_pos = 0;
  for (;;) {
    int r = cats_wmav__block(d, b);
    if (r < 0) return -1;
    if (r) break;
  }
  for (unsigned ch = 0; ch < d->ch; ch++) {
    for (int i = 0; i < d->frame_len; i++) out[(size_t)i * d->ch + ch] = d->frame_out[ch][i];
    memmove(&d->frame_out[ch][0], &d->frame_out[ch][d->frame_len], (size_t)d->frame_len * sizeof(double));
  }
  return 0;
}

/* bits [from, from+n) of src as a fresh MSB-first byte array position */
static inline unsigned cats_wmav__bits(const uint8_t *s, size_t pos, unsigned n)
{
  unsigned v = 0;
  while (n--) { v = v * 2 + ((s[pos >> 3] >> (7 - (pos & 7))) & 1u); pos++; }
  return v;
}

static inline int cats_wmav_packet_f64(cats_wmav *d, const uint8_t *buf, size_t n, const double **pcm)
{
  size_t buf_size = n;
  int nb_frames, frames_out = 0;
  *pcm = d->pcm64;
  if (!n) { d->last_len = 0; return 0; }
  if (buf_size < d->block_align) return -1;
  buf_size = d->block_align;
  cats_wma__br b = {buf, 0, buf_size * 8};
  if (d->use_reservoir) {
    cats_wma__get(&b, 4);
    nb_frames = (int)cats_wma__get(&b, 4) - (d->last_len == 0);
    if (nb_frames <= 0) {
      if (nb_frames < 0 || b.nbits - b.pos <= 8) goto fail;
      if (d->last_len + buf_size - 1 > 32768) goto fail;
      memcpy(d->last + d->last_len, buf + 1, buf_size - 1);
      d->last_len += buf_size - 1;
      return 0;
    }
  } else nb_frames = 1;
  if (d->use_reservoir) {
    unsigned bit_offset = cats_wma__get(&b, (unsigned)d->byte_offset_bits + 3);
    if (bit_offset > b.nbits - b.pos) goto fail;
    if (d->last_len > 0) {
      if (d->last_len + ((bit_offset + 7) >> 3) > 32768) goto fail;
      uint8_t *q = d->last + d->last_len;
      unsigned len = bit_offset;
      while (len > 7) { *q++ = (uint8_t)cats_wma__get(&b, 8); len -= 8; }
      if (len > 0) *q++ = (uint8_t)(cats_wma__get(&b, len) << (8 - len));
      memset(q, 0, 16);
      cats_wma__br lb = {d->last, 0, d->last_len * 8 + bit_offset};
      if (d->last_bitoffset > 0) cats_wma__get(&lb, (unsigned)d->last_bitoffset);
      if (cats_wmav__frame(d, &lb, d->pcm64 + (size_t)frames_out * d->ch)) goto fail;
      frames_out += d->frame_len;
      nb_frames--;
    }
    size_t pos = bit_offset + 4 + 4 + (unsigned)d->byte_offset_bits + 3;
    if (pos > buf_size * 8) return -1;
    cats_wma__br nb = {buf + (pos >> 3), pos & 7, (buf_size - (pos >> 3)) * 8};
    d->reset_block_lengths = 1;
    for (int i = 0; i < nb_frames; i++) {
      if (cats_wmav__frame(d, &nb, d->pcm64 + (size_t)frames_out * d->ch)) goto fail;
      frames_out += d->frame_len;
    }
    size_t p2 = nb.pos + ((bit_offset + 4 + 4 + (unsigned)d->byte_offset_bits + 3) & ~7u);
    d->last_bitoffset = (int)(p2 & 7);
    p2 >>= 3;
    if (p2 > buf_size) goto fail;
    size_t len = buf_size - p2;
    memcpy(d->last, buf + p2, len);
    d->last_len = len;
  } else {
    if (cats_wmav__frame(d, &b, d->pcm64)) goto fail;
    frames_out += d->frame_len;
  }
  return frames_out;
fail:
  d->last_len = 0;
  return -1;
}

/* Legacy float output is allocated only when requested. */
static inline int cats_wmav_packet(cats_wmav *d, const uint8_t *buf, size_t n, const float **pcm)
{
  if (!d->pcm) d->pcm = (float *)malloc(d->pcm_cap * sizeof *d->pcm);
  *pcm = d->pcm;
  if (!d->pcm) return -1;
  const double *src;
  int frames = cats_wmav_packet_f64(d, buf, n, &src);
  if (frames > 0)
    for (size_t i = 0; i < (size_t)frames * d->ch; i++) d->pcm[i] = (float)src[i];
  return frames;
}

#endif /* CATS_WMAV_H */
