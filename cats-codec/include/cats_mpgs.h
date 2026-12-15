/*
 * cats_mpgs.h - streaming MPEG-1 / MPEG-2 video (ISO/IEC 11172-2, ITU-T H.262) from an MPEG program stream
 * (.mpg / .mpeg / .vob / VCD / DVD) or a bare video elementary stream.
 * Video: I, P and B pictures, frame and field pictures, frame / field / 16x8 / dual-prime motion, field DCT,
 * alternate scan, both run/level tables, non-linear quantiser, custom matrices; 4:2:0 only, no scalability.
 * The program stream is indexed once: the video PES payloads are kept as a list of file ranges (nothing is
 * copied, so multi-gigabyte files are fine), pictures are indexed in display order from the temporal
 * references, a field pair is one frame. The first audio stream (MPEG audio, else AC-3 from private
 * stream 1) is returned as a separate elementary stream for the audio indexer.
 * Decoding is incremental in display order; a seek restarts at the group of pictures.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 *   uint8_t *audio; size_t an;
 *   cats_mpgs *g = cats_mpgs_open(file, n, &audio, &an);   // NULL if not decodable; audio malloc'd or NULL
 *   g->width, g->height, g->fps_num, g->fps_den, cats_mpgs_frames(g)
 *   cats_mpgs_get(g, frame, rgba);                          // 0 on success; rgba = width * height * 4
 *   cats_mpgs_close(g);
 */
#ifndef CATS_MPGS_H
#define CATS_MPGS_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* ---- tables (ISO/IEC 11172-2 / 13818-2 annex B) ---- */
static const uint16_t cats_mpgs__t_rl[113][2] = {{3,2},{4,4},{5,5},{6,7},{38,8},{33,8},{10,10},{29,12},{24,12},{19,12},{16,12},{26,13},{25,13},{24,13},{23,13},{31,14},{30,14},{29,14},{28,14},{27,14},{26,14},{25,14},{24,14},{23,14},{22,14},{21,14},{20,14},{19,14},{18,14},{17,14},{16,14},{24,15},{23,15},{22,15},{21,15},{20,15},{19,15},{18,15},{17,15},{16,15},{3,3},{6,6},{37,8},{12,10},{27,12},{22,13},{21,13},{31,15},{30,15},{29,15},{28,15},{27,15},{26,15},{25,15},{19,16},{18,16},{17,16},{16,16},{5,4},{4,7},{11,10},{20,12},{20,13},{7,5},{36,8},{28,12},{19,13},{6,5},{15,10},{18,12},{7,6},{9,10},{18,13},{5,6},{30,12},{20,16},{4,6},{21,12},{7,7},{17,12},{5,7},{17,13},{39,8},{16,13},{35,8},{26,16},{34,8},{25,16},{32,8},{24,16},{14,10},{23,16},{13,10},{22,16},{8,10},{21,16},{31,12},{26,12},{25,12},{23,12},{22,12},{31,13},{30,13},{29,13},{28,13},{27,13},{31,16},{30,16},{29,16},{28,16},{27,16},{1,6},{2,2}};
static const uint8_t cats_mpgs__t_addr[36][2] = {{1,1},{3,3},{2,3},{3,4},{2,4},{3,5},{2,5},{7,7},{6,7},{11,8},{10,8},{9,8},{8,8},{7,8},{6,8},{23,10},{22,10},{21,10},{20,10},{19,10},{18,10},{35,11},{34,11},{33,11},{32,11},{31,11},{30,11},{29,11},{28,11},{27,11},{26,11},{25,11},{24,11},{8,11},{15,11},{0,8}};
static const uint8_t cats_mpgs__t_cbp[64][2] = {{1,9},{11,5},{9,5},{13,6},{13,4},{23,7},{19,7},{31,8},{12,4},{22,7},{18,7},{30,8},{19,5},{27,8},{23,8},{19,8},{11,4},{21,7},{17,7},{29,8},{17,5},{25,8},{21,8},{17,8},{15,6},{15,8},{13,8},{3,9},{15,5},{11,8},{7,8},{7,9},{10,4},{20,7},{16,7},{28,8},{14,6},{14,8},{12,8},{2,9},{16,5},{24,8},{20,8},{16,8},{14,5},{10,8},{6,8},{6,9},{18,5},{26,8},{22,8},{18,8},{13,5},{9,8},{5,8},{5,9},{12,5},{8,8},{4,8},{4,9},{7,3},{10,5},{8,5},{12,6}};
static const uint8_t cats_mpgs__t_mv[17][2] = {{1,1},{1,2},{1,3},{1,4},{3,6},{5,7},{4,7},{3,7},{11,9},{10,9},{9,9},{17,10},{16,10},{15,10},{14,10},{13,10},{12,10}};
static const uint8_t cats_mpgs__t_run[111] = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,2,2,2,2,2,3,3,3,3,4,4,4,5,5,5,6,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13,14,14,15,15,16,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31};
static const uint8_t cats_mpgs__t_lev[111] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,1,2,3,4,5,1,2,3,4,1,2,3,1,2,3,1,2,3,1,2,1,2,1,2,1,2,1,2,1,2,1,2,1,2,1,2,1,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1};
static const uint16_t cats_mpgs__t_dcl_c[12] = {4,0,1,5,6,14,30,62,126,254,510,511};
static const uint8_t cats_mpgs__t_dcl_n[12] = {3,2,2,3,3,4,5,6,7,8,9,9};
static const uint16_t cats_mpgs__t_dcc_c[12] = {0,1,2,6,14,30,62,126,254,510,1022,1023};
static const uint8_t cats_mpgs__t_dcc_n[12] = {2,2,2,3,4,5,6,7,8,9,10,10};

static const uint16_t cats_mpgs__t_rl2[113][2] = {{2,2},{6,3},{7,4},{28,5},{29,5},{5,6},{4,6},{123,7},{124,7},{35,8},{34,8},{250,8},{251,8},{254,8},{255,8},{31,14},{30,14},{29,14},{28,14},{27,14},{26,14},{25,14},{24,14},{23,14},{22,14},{21,14},{20,14},{19,14},{18,14},{17,14},{16,14},{24,15},{23,15},{22,15},{21,15},{20,15},{19,15},{18,15},{17,15},{16,15},{2,3},{6,5},{121,7},{39,8},{32,8},{22,13},{21,13},{31,15},{30,15},{29,15},{28,15},{27,15},{26,15},{25,15},{19,16},{18,16},{17,16},{16,16},{5,5},{7,7},{252,8},{12,10},{20,13},{7,5},{38,8},{28,12},{19,13},{6,6},{253,8},{18,12},{7,6},{4,9},{18,13},{6,7},{30,12},{20,16},{4,7},{21,12},{5,7},{17,12},{120,7},{17,13},{122,7},{16,13},{33,8},{26,16},{37,8},{25,16},{36,8},{24,16},{5,9},{23,16},{7,9},{22,16},{13,10},{21,16},{31,12},{26,12},{25,12},{23,12},{22,12},{31,13},{30,13},{29,13},{28,13},{27,13},{31,16},{30,16},{29,16},{28,16},{27,16},{1,6},{6,4}};


static const uint8_t cats_mpgs__zz[64] = {
  0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
  35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
static const uint8_t cats_mpgs__alt[64] = {
  0, 8, 16, 24, 1, 9, 2, 10, 17, 25, 32, 40, 48, 56, 57, 49, 41, 33, 26, 18, 3, 11, 4, 12, 19, 27, 34, 42, 50, 58, 35, 43,
  51, 59, 20, 28, 5, 13, 6, 14, 21, 29, 36, 44, 52, 60, 37, 45, 53, 61, 22, 30, 7, 15, 23, 31, 38, 46, 54, 62, 39, 47, 55, 63};
static const uint8_t cats_mpgs__intra_def[64] = {
  8, 16, 19, 22, 26, 27, 29, 34, 16, 16, 22, 24, 27, 29, 34, 37, 19, 22, 26, 27, 29, 34, 34, 38, 22, 22, 26, 27, 29, 34, 37, 40,
  22, 26, 27, 29, 32, 35, 40, 48, 26, 27, 29, 32, 35, 40, 48, 58, 26, 27, 29, 34, 38, 46, 56, 69, 27, 29, 35, 38, 46, 56, 69, 83};
static const uint8_t cats_mpgs__nlq[32] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 18, 20, 22, 24, 28, 32, 36, 40, 44, 48, 52, 56, 64, 72, 80, 88, 96, 104, 112};

/* lookup tables built once: index = next `bits` bits of the stream */
static uint8_t cats_mpgs__lrl[65536], cats_mpgs__vrl[65536], cats_mpgs__lrl2[65536], cats_mpgs__vrl2[65536];
static uint8_t cats_mpgs__laddr[2048], cats_mpgs__vaddr[2048];
static uint8_t cats_mpgs__lcbp[512], cats_mpgs__vcbp[512];
static uint8_t cats_mpgs__lmv[1024], cats_mpgs__vmv[1024];
static uint8_t cats_mpgs__ldcl[512], cats_mpgs__vdcl[512], cats_mpgs__ldcc[1024], cats_mpgs__vdcc[1024];
static uint8_t cats_mpgs__lmbp[64], cats_mpgs__vmbp[64], cats_mpgs__lmbb[64], cats_mpgs__vmbb[64];
static float cats_mpgs__cosm[8][8];
static int cats_mpgs__ready;

static inline void cats_mpgs__fill(uint8_t *tl, uint8_t *tv, int bits, unsigned code, int len, int val)
{
  unsigned base = code << (bits - len), cnt = 1u << (bits - len);
  for (unsigned i = 0; i < cnt; i++) { tl[base + i] = (uint8_t)len; tv[base + i] = (uint8_t)val; }
}

static inline void cats_mpgs__init(void)
{
  if (cats_mpgs__ready) return;
  static const uint8_t pf[7] = {0x01, 0x02, 0x08, 0x0A, 0x11, 0x12, 0x1A};
  static const uint8_t pc[7][2] = {{3, 5}, {1, 2}, {1, 3}, {1, 1}, {1, 6}, {1, 5}, {2, 5}};
  static const uint8_t bf[11] = {0x01, 0x04, 0x06, 0x08, 0x0A, 0x0C, 0x0E, 0x11, 0x16, 0x1A, 0x1E};
  static const uint8_t bc[11][2] = {{3, 5}, {2, 3}, {3, 3}, {2, 4}, {3, 4}, {2, 2}, {3, 2}, {1, 6}, {2, 6}, {3, 6}, {2, 5}};
  for (int i = 0; i < 113; i++) {
    cats_mpgs__fill(cats_mpgs__lrl, cats_mpgs__vrl, 16, cats_mpgs__t_rl[i][0], cats_mpgs__t_rl[i][1], i);
    cats_mpgs__fill(cats_mpgs__lrl2, cats_mpgs__vrl2, 16, cats_mpgs__t_rl2[i][0], cats_mpgs__t_rl2[i][1], i);
  }
  for (int i = 0; i < 35; i++) cats_mpgs__fill(cats_mpgs__laddr, cats_mpgs__vaddr, 11, cats_mpgs__t_addr[i][0], cats_mpgs__t_addr[i][1], i);
  for (int i = 0; i < 64; i++) cats_mpgs__fill(cats_mpgs__lcbp, cats_mpgs__vcbp, 9, cats_mpgs__t_cbp[i][0], cats_mpgs__t_cbp[i][1], i);
  for (int i = 0; i < 17; i++) cats_mpgs__fill(cats_mpgs__lmv, cats_mpgs__vmv, 10, cats_mpgs__t_mv[i][0], cats_mpgs__t_mv[i][1], i);
  for (int i = 0; i < 12; i++) {
    cats_mpgs__fill(cats_mpgs__ldcl, cats_mpgs__vdcl, 9, cats_mpgs__t_dcl_c[i], cats_mpgs__t_dcl_n[i], i);
    cats_mpgs__fill(cats_mpgs__ldcc, cats_mpgs__vdcc, 10, cats_mpgs__t_dcc_c[i], cats_mpgs__t_dcc_n[i], i);
  }
  for (int i = 0; i < 7; i++) cats_mpgs__fill(cats_mpgs__lmbp, cats_mpgs__vmbp, 6, pc[i][0], pc[i][1], pf[i]);
  for (int i = 0; i < 11; i++) cats_mpgs__fill(cats_mpgs__lmbb, cats_mpgs__vmbb, 6, bc[i][0], bc[i][1], bf[i]);
  for (int u = 0; u < 8; u++)
    for (int x = 0; x < 8; x++)
      cats_mpgs__cosm[u][x] = (float)((u ? 0.5 : 0.35355339059327373) * cos((2 * x + 1) * u * 3.14159265358979323846 / 16.0));
  cats_mpgs__ready = 1;
}

/* ---- bit reader (buffers carry >= 8 zero bytes of padding) ---- */
typedef struct { const uint8_t *b; size_t pos, end; } cats_mpgs__br;
static inline uint32_t cats_mpgs__peek(const cats_mpgs__br *r, int n)
{
  const uint8_t *p = r->b + (r->pos >> 3);
  uint32_t v = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
  return (v << (r->pos & 7)) >> (32 - n);
}
static inline uint32_t cats_mpgs__get(cats_mpgs__br *r, int n) { uint32_t v = n ? cats_mpgs__peek(r, n) : 0; r->pos += (size_t)n; return v; }

static inline void cats_mpgs__idct(const int *in, int *out)
{
  float t[64];
  for (int v = 0; v < 8; v++) {
    const int *r = in + v * 8;
    if (!(r[1] | r[2] | r[3] | r[4] | r[5] | r[6] | r[7])) { float d = r[0] * cats_mpgs__cosm[0][0]; for (int x = 0; x < 8; x++) t[v * 8 + x] = d; continue; }
    for (int x = 0; x < 8; x++) {
      float s = 0;
      for (int u = 0; u < 8; u++) s += r[u] * cats_mpgs__cosm[u][x];
      t[v * 8 + x] = s;
    }
  }
  for (int x = 0; x < 8; x++)
    for (int y = 0; y < 8; y++) {
      float s = 0;
      for (int v = 0; v < 8; v++) s += t[v * 8 + x] * cats_mpgs__cosm[v][y];
      out[y * 8 + x] = (int)floorf(s + 0.5f);
    }
}
static inline int cats_mpgs__clip(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

/* ---- decoder object ---- */
typedef struct {
  const uint8_t *f; size_t fn;            /* the mapped file (or the de-sectored copy of a RIFF/CDXA file) */
  uint8_t *own;
  uint64_t *sf, *sv; uint32_t *sl; size_t nseg, segcap;   /* video ES = file ranges: file offset, virtual start, length */
  uint64_t es_n;
  uint8_t *pbuf; size_t pcap;             /* gathered unit */
  uint32_t count;                         /* frame units in decode order */
  uint64_t *off, *end, *seq;
  uint8_t *type, *gstart;
  uint32_t *disp;
  size_t shown;
  unsigned width, height, fps_num, fps_den;
  int mpeg2, progressive_seq;
  int W, H, mbw, mbh;
  uint8_t *pl[3][3];
  int fb, bb, cb;
  int64_t fid, bid, cid;
  uint32_t next;
  /* per picture */
  int ptype, pstruct, parity, first_field, tff, fpfd, conc, qst, ivf, altscan, dcp, fc[2][2], fullpel[2];
  uint8_t qi[64], qn[64];
  const uint8_t *scan;
  /* per slice / macroblock */
  int dc[3], quant, lastflags, idct_f;
  int mvtype, dirs, mv[2][4][2], fsel[2][2], pmv[2][2][2];
} cats_mpgs;

static inline size_t cats_mpgs_frames(const cats_mpgs *g) { return g ? g->shown : 0; }

static inline void cats_mpgs_close(cats_mpgs *g)
{
  if (!g) return;
  for (int b = 0; b < 3; b++) for (int p = 0; p < 3; p++) free(g->pl[b][p]);
  free(g->own); free(g->sf); free(g->sv); free(g->sl); free(g->pbuf);
  free(g->off); free(g->end); free(g->seq); free(g->type); free(g->gstart); free(g->disp);
  free(g);
}

/* copy n bytes of the virtual video stream at v into dst (zero beyond the end) */
static inline void cats_mpgs__gather(const cats_mpgs *g, uint64_t v, size_t n, uint8_t *dst)
{
  size_t lo = 0, hi = g->nseg;
  while (n) {
    if (v >= g->es_n) { memset(dst, 0, n); return; }
    lo = 0; hi = g->nseg;
    while (hi - lo > 1) { size_t m = (lo + hi) / 2; if (g->sv[m] <= v) lo = m; else hi = m; }
    uint64_t in = v - g->sv[lo];
    size_t c = g->sl[lo] - (size_t)in;
    if (c > n) c = n;
    memcpy(dst, g->f + g->sf[lo] + in, c);
    dst += c; v += c; n -= c;
  }
}

static inline int cats_mpgs__addseg(cats_mpgs *g, uint64_t foff, uint32_t len)
{
  if (!len) return 0;
  if (g->nseg && g->sf[g->nseg - 1] + g->sl[g->nseg - 1] == foff && (uint64_t)g->sl[g->nseg - 1] + len < 0x7fffffffu) { g->sl[g->nseg - 1] += len; g->es_n += len; return 0; }
  if (g->nseg == g->segcap) {
    size_t c = g->segcap ? g->segcap * 2 : 4096;
    uint64_t *a = (uint64_t *)realloc(g->sf, c * 8), *b = (uint64_t *)realloc(g->sv, c * 8);
    uint32_t *l = (uint32_t *)realloc(g->sl, c * 4);
    if (a) g->sf = a;
    if (b) g->sv = b;
    if (l) g->sl = l;
    if (!a || !b || !l) return -1;
    g->segcap = c;
  }
  g->sf[g->nseg] = foff; g->sv[g->nseg] = g->es_n; g->sl[g->nseg] = len; g->nseg++; g->es_n += len;
  return 0;
}

static inline void cats_mpgs__qscan(cats_mpgs *g, const uint8_t *p, int mpeg2ext)
{
  cats_mpgs__br r = {p, 0, 0};
  if (mpeg2ext) cats_mpgs__get(&r, 4);
  if (cats_mpgs__get(&r, 1)) for (int i = 0; i < 64; i++) g->qi[cats_mpgs__zz[i]] = (uint8_t)cats_mpgs__get(&r, 8);
  if (cats_mpgs__get(&r, 1)) for (int i = 0; i < 64; i++) g->qn[cats_mpgs__zz[i]] = (uint8_t)cats_mpgs__get(&r, 8);
}

/* matrices of the sequence header at virtual offset o (and a quantiser matrix extension after it) */
static inline void cats_mpgs__matrices(cats_mpgs *g, uint64_t o)
{
  uint8_t t[1400];
  cats_mpgs__gather(g, o, sizeof t - 8, t);
  memset(t + sizeof t - 8, 0, 8);
  memcpy(g->qi, cats_mpgs__intra_def, 64);
  memset(g->qn, 16, 64);
  {
    cats_mpgs__br q = {t + 4, 62, 0};
    if (cats_mpgs__get(&q, 1)) for (int i = 0; i < 64; i++) g->qi[cats_mpgs__zz[i]] = (uint8_t)cats_mpgs__get(&q, 8);
    if (cats_mpgs__get(&q, 1)) for (int i = 0; i < 64; i++) g->qn[cats_mpgs__zz[i]] = (uint8_t)cats_mpgs__get(&q, 8);
  }
  for (size_t i = 4; i + 6 < sizeof t - 8; i++) {            /* extensions up to the first picture */
    if (t[i] || t[i + 1] || t[i + 2] != 1) continue;
    if (t[i + 3] == 0x00) break;
    if (t[i + 3] == 0xB5 && (t[i + 4] >> 4) == 3) cats_mpgs__qscan(g, t + i + 4, 1);
  }
}

static inline int cats_mpgs__qscale(const cats_mpgs *g, int code) { return g->mpeg2 ? (g->qst ? cats_mpgs__nlq[code] : code << 1) : code; }

/* one 8x8 block; returns 0, or -1 on a damaged stream */
static inline int cats_mpgs__block(cats_mpgs *g, cats_mpgs__br *r, int *blk, int intra, int comp, int q)
{
  const uint8_t *qm = intra ? g->qi : g->qn, *scan = g->scan;
  const uint8_t *lt = intra && g->ivf ? cats_mpgs__lrl2 : cats_mpgs__lrl, *vt = intra && g->ivf ? cats_mpgs__vrl2 : cats_mpgs__vrl;
  int i = -1, sum = 0, m2 = g->mpeg2;
  memset(blk, 0, 64 * sizeof *blk);
  if (intra) {
    int size, diff = 0;
    if (comp == 0) { uint32_t v = cats_mpgs__peek(r, 9); size = cats_mpgs__vdcl[v]; if (!cats_mpgs__ldcl[v]) return -1; r->pos += cats_mpgs__ldcl[v]; }
    else { uint32_t v = cats_mpgs__peek(r, 10); size = cats_mpgs__vdcc[v]; if (!cats_mpgs__ldcc[v]) return -1; r->pos += cats_mpgs__ldcc[v]; }
    if (size) {
      diff = (int)cats_mpgs__get(r, size);
      if (diff < (1 << (size - 1))) diff = diff - (1 << size) + 1;
    }
    g->dc[comp] += diff;
    blk[0] = g->dc[comp] * (m2 ? 8 >> g->dcp : 8);
    sum = blk[0];
    i = 0;
  } else if (cats_mpgs__peek(r, 1)) {            /* first coefficient: '1s' is run 0 / level 1 */
    int neg = (int)cats_mpgs__peek(r, 2) & 1;
    r->pos += 2;
    int level = m2 ? ((2 * 1 + 1) * q * qm[0]) >> 5 : ((2 * 1 + 1) * q * qm[0]) >> 4;
    if (!m2) level = (level - 1) | 1;
    if (level > 2047) level = 2047;
    blk[0] = neg ? -level : level;
    sum = blk[0];
    i = 0;
  }
  for (;;) {
    if (r->pos >= r->end) return -1;
    uint32_t v = cats_mpgs__peek(r, 16);
    int len = lt[v], sym = vt[v];
    if (!len) return -1;
    r->pos += (size_t)len;
    if (sym == 112) break;
    int run, level, neg;
    if (sym == 111) {
      run = (int)cats_mpgs__get(r, 6);
      if (m2) {
        level = (int)cats_mpgs__get(r, 12);
        if (level >= 2048) level -= 4096;
      } else {
        level = (int)cats_mpgs__get(r, 8);
        if (level == 0) level = (int)cats_mpgs__get(r, 8);
        else if (level == 128) level = (int)cats_mpgs__get(r, 8) - 256;
        else if (level > 128) level -= 256;
      }
      if (!level) return -1;
      neg = level < 0;
      if (neg) level = -level;
    } else {
      run = cats_mpgs__t_run[sym]; level = cats_mpgs__t_lev[sym];
      neg = (int)cats_mpgs__get(r, 1);
    }
    i += run + 1;
    if (i > 63) return -1;
    int j = scan[i];
    if (m2) {
      level = intra ? (level * q * qm[j]) >> 4 : ((2 * level + 1) * q * qm[j]) >> 5;
      if (level > 2047) level = neg ? 2048 : 2047;
    } else {
      level = intra ? (level * q * qm[j]) >> 3 : ((2 * level + 1) * q * qm[j]) >> 4;
      level = (level - 1) | 1;
      if (level > 2047) level = 2047;
    }
    blk[j] = neg ? -level : level;
    sum ^= blk[j];
  }
  if (m2) blk[63] ^= sum & 1;                    /* mismatch control */
  return 0;
}

/* motion compensated block from ref (base pointer / stride of the access, w x h of the access) */
static inline void cats_mpgs__mc(uint8_t *dst, int ds, const uint8_t *ref, int rs, int W, int H, int x, int y, int bw, int bh, int hx, int hy, int avg)
{
  int inside = x >= 0 && y >= 0 && x + bw + 1 <= W && y + bh + 1 <= H;
  for (int j = 0; j < bh; j++)
    for (int i = 0; i < bw; i++) {
      int x0 = x + i, y0 = y + j, x1 = x0 + hx, y1 = y0 + hy;
      if (!inside) {
        x0 = x0 < 0 ? 0 : x0 >= W ? W - 1 : x0; x1 = x1 < 0 ? 0 : x1 >= W ? W - 1 : x1;
        y0 = y0 < 0 ? 0 : y0 >= H ? H - 1 : y0; y1 = y1 < 0 ? 0 : y1 >= H ? H - 1 : y1;
      }
      int v = (ref[y0 * rs + x0] + ref[y0 * rs + x1] + ref[y1 * rs + x0] + ref[y1 * rs + x1] + 2) >> 2;
      uint8_t *d = dst + j * ds + i;
      *d = (uint8_t)(avg ? (*d + v + 1) >> 1 : v);
    }
}

/* predict a luma region (bh lines at line y0 of the destination access) and its chroma.
 * dpar / rpar: -1 = frame access, 0/1 = field of that parity. mv in half-pel units of the access. */
static inline void cats_mpgs__pred(cats_mpgs *g, int cur, int rb, int dpar, int rpar, int mx, int y0, int bh, int vx, int vy, int avg)
{
  int W = g->W, cw = W / 2, H = g->H;
  int ds = dpar < 0 ? W : 2 * W, rs = rpar < 0 ? W : 2 * W, rh = rpar < 0 ? H : H / 2;
  uint8_t *dst = g->pl[cur][0] + (dpar < 0 ? 0 : dpar * W) + (ptrdiff_t)y0 * ds + mx * 16;
  const uint8_t *ref = g->pl[rb][0] + (rpar < 0 ? 0 : rpar * W);
  cats_mpgs__mc(dst, ds, ref, rs, W, rh, mx * 16 + (vx >> 1), y0 + (vy >> 1), 16, bh, vx & 1, vy & 1, avg);
  int cx = vx / 2, cy = vy / 2, cds = dpar < 0 ? cw : 2 * cw, crs = rpar < 0 ? cw : 2 * cw;
  for (int c = 1; c < 3; c++) {
    uint8_t *cd = g->pl[cur][c] + (dpar < 0 ? 0 : dpar * cw) + (ptrdiff_t)(y0 / 2) * cds + mx * 8;
    const uint8_t *cr = g->pl[rb][c] + (rpar < 0 ? 0 : rpar * cw);
    cats_mpgs__mc(cd, cds, cr, crs, cw, rh / 2, mx * 8 + (cx >> 1), y0 / 2 + (cy >> 1), 8, bh / 2, cx & 1, cy & 1, avg);
  }
}

/* reference frame buffer for direction d and the wanted field parity */
static inline int cats_mpgs__refbuf(const cats_mpgs *g, int d, int rpar, int fb, int bb, int cur)
{
  if (g->ptype == 2) return (bb < 0 || (g->pstruct != 3 && !g->first_field && rpar >= 0 && rpar != g->parity)) ? cur : bb;
  return d ? bb : fb;
}

static inline void cats_mpgs__predict(cats_mpgs *g, int mx, int my, int fb, int bb, int cur)
{
  int n = 0;
  for (int d = 0; d < 2; d++) {
    if (!(g->dirs & (1 << d))) continue;
    if (g->pstruct == 3) {
      if (g->mvtype == 0) {
        cats_mpgs__pred(g, cur, cats_mpgs__refbuf(g, d, -1, fb, bb, cur), -1, -1, mx, my * 16, 16, g->mv[d][0][0], g->mv[d][0][1], n);
      } else if (g->mvtype == 1) {
        for (int j = 0; j < 2; j++)
          cats_mpgs__pred(g, cur, cats_mpgs__refbuf(g, d, -1, fb, bb, cur), j, g->fsel[d][j], mx, my * 8, 8, g->mv[d][j][0], g->mv[d][j][1], n);
      } else {                                           /* dual prime, frame picture: P only, one direction */
        for (int j = 0; j < 2; j++) {
          cats_mpgs__pred(g, cur, bb, j, j, mx, my * 8, 8, g->mv[d][0][0], g->mv[d][0][1], 0);
          cats_mpgs__pred(g, cur, bb, j, 1 - j, mx, my * 8, 8, g->mv[d][2 + j][0], g->mv[d][2 + j][1], 1);
        }
      }
    } else {
      int par = g->parity;
      if (g->mvtype == 2) {                              /* 16x8 */
        for (int h = 0; h < 2; h++)
          cats_mpgs__pred(g, cur, cats_mpgs__refbuf(g, d, g->fsel[d][h], fb, bb, cur), par, g->fsel[d][h], mx, my * 16 + h * 8, 8, g->mv[d][h][0], g->mv[d][h][1], n);
      } else if (g->mvtype == 3) {                       /* dual prime */
        cats_mpgs__pred(g, cur, cats_mpgs__refbuf(g, d, par, fb, bb, cur), par, par, mx, my * 16, 16, g->mv[d][0][0], g->mv[d][0][1], 0);
        cats_mpgs__pred(g, cur, cats_mpgs__refbuf(g, d, 1 - par, fb, bb, cur), par, 1 - par, mx, my * 16, 16, g->mv[d][2][0], g->mv[d][2][1], 1);
      } else {
        cats_mpgs__pred(g, cur, cats_mpgs__refbuf(g, d, g->fsel[d][0], fb, bb, cur), par, g->fsel[d][0], mx, my * 16, 16, g->mv[d][0][0], g->mv[d][0][1], n);
      }
    }
    n++;
  }
}

static inline int cats_mpgs__mvcomp(cats_mpgs__br *r, int fcode, int pred)
{
  uint32_t v = cats_mpgs__peek(r, 10);
  int len = cats_mpgs__lmv[v], code = cats_mpgs__vmv[v];
  if (!len) return 0x7fff;
  r->pos += (size_t)len;
  if (!code) return pred;
  int neg = (int)cats_mpgs__get(r, 1), shift = fcode - 1, val = code;
  if (shift) { val = ((val - 1) << shift) | (int)cats_mpgs__get(r, shift); val++; }
  if (neg) val = -val;
  val += pred;
  int bits = 5 + shift;
  return (int)((uint32_t)val << (32 - bits)) >> (32 - bits);
}
static inline int cats_mpgs__dmv(cats_mpgs__br *r) { return cats_mpgs__get(r, 1) ? 1 - ((int)cats_mpgs__get(r, 1) << 1) : 0; }

/* decode one slice (r after the slice start code of row `row`); returns 0 or -1 */
static inline int cats_mpgs__slice(cats_mpgs *g, cats_mpgs__br *r, int row, int fb, int bb, int cur)
{
  int mbw = g->mbw, pmbh = g->pstruct == 3 ? g->mbh : g->mbh / 2, total = mbw * pmbh, addr = row * mbw - 1, W = g->W, cw = W / 2;
  int m2 = g->mpeg2, frame = g->pstruct == 3;
  int dcreset = 128 << (m2 ? g->dcp : 0);
  g->quant = cats_mpgs__qscale(g, (int)cats_mpgs__get(r, 5));
  if (m2) { if (cats_mpgs__get(r, 1)) { cats_mpgs__get(r, 8); while (cats_mpgs__get(r, 1)) { cats_mpgs__get(r, 8); if (r->pos >= r->end) return -1; } } }
  else while (cats_mpgs__get(r, 1)) { cats_mpgs__get(r, 8); if (r->pos >= r->end) return -1; }
  g->dc[0] = g->dc[1] = g->dc[2] = dcreset;
  memset(g->pmv, 0, sizeof g->pmv);
  g->lastflags = 0;
  int first = 1;
  for (;;) {
    int inc = 0;
    for (;;) {
      uint32_t v = cats_mpgs__peek(r, 11);
      int len = cats_mpgs__laddr[v], sym = cats_mpgs__vaddr[v];
      if (!len) return -1;
      r->pos += (size_t)len;
      if (sym == 34) continue;
      if (sym == 33) { inc += 33; continue; }
      inc += sym + 1;
      break;
    }
    if (!first || inc > 1) {
      for (int s = 1; s < inc; s++) {
        int a = addr + s;
        if (a < 0 || a >= total) return -1;
        int mx = a % mbw, my = a / mbw;
        g->dc[0] = g->dc[1] = g->dc[2] = dcreset;
        if (g->ptype == 2) {
          memset(g->pmv, 0, sizeof g->pmv);
          memset(g->mv, 0, sizeof g->mv);
          g->dirs = 1;
          if (frame) g->mvtype = 0; else { g->mvtype = 1; g->fsel[0][0] = g->parity; }
          cats_mpgs__predict(g, mx, my, fb, bb, cur);
        } else if (g->ptype == 3) {
          if (g->lastflags & 1) return -1;
          cats_mpgs__predict(g, mx, my, fb, bb, cur);
        }
      }
    }
    addr += inc;
    first = 0;
    if (addr >= total) return -1;
    int mx = addr % mbw, my = addr / mbw, flags;
    if (g->ptype == 1) {
      if (cats_mpgs__get(r, 1)) flags = 0x01;
      else if (cats_mpgs__get(r, 1)) flags = 0x11;
      else return -1;
    } else {
      uint32_t v = cats_mpgs__peek(r, 6);
      int len = g->ptype == 2 ? cats_mpgs__lmbp[v] : cats_mpgs__lmbb[v];
      flags = g->ptype == 2 ? cats_mpgs__vmbp[v] : cats_mpgs__vmbb[v];
      if (!len) return -1;
      r->pos += (size_t)len;
    }
    int intra = flags & 1, dct_field = 0, cbp = 0, mt = 2;
    if (!intra) g->dc[0] = g->dc[1] = g->dc[2] = dcreset;
    if (intra) {
      if (m2 && frame && !g->fpfd) dct_field = (int)cats_mpgs__get(r, 1);
      if (flags & 0x10) g->quant = cats_mpgs__qscale(g, (int)cats_mpgs__get(r, 5));
      if (m2 && g->conc) {
        if (!frame) cats_mpgs__get(r, 1);
        int x = cats_mpgs__mvcomp(r, g->fc[0][0], g->pmv[0][0][0]), y = cats_mpgs__mvcomp(r, g->fc[0][1], g->pmv[0][0][1]);
        if (x == 0x7fff || y == 0x7fff) return -1;
        g->pmv[0][0][0] = g->pmv[0][1][0] = x; g->pmv[0][0][1] = g->pmv[0][1][1] = y;
        cats_mpgs__get(r, 1);                            /* marker */
      } else memset(g->pmv, 0, sizeof g->pmv);
      cbp = 63;
    } else if (g->ptype == 2 && !(flags & 8)) {            /* P, no motion: zero vector */
      if (m2 && frame && !g->fpfd) dct_field = (int)cats_mpgs__get(r, 1);
      if (flags & 0x10) g->quant = cats_mpgs__qscale(g, (int)cats_mpgs__get(r, 5));
      memset(g->pmv, 0, sizeof g->pmv);
      memset(g->mv, 0, sizeof g->mv);
      g->dirs = 1;
      if (frame) g->mvtype = 0; else { g->mvtype = 1; g->fsel[0][0] = g->parity; }
    } else {
      if (m2 && !(frame && g->fpfd)) {
        mt = (int)cats_mpgs__get(r, 2);
        if (frame && (flags & 2)) dct_field = (int)cats_mpgs__get(r, 1);
      } else mt = 2;
      if (flags & 0x10) g->quant = cats_mpgs__qscale(g, (int)cats_mpgs__get(r, 5));
      g->dirs = ((flags & 8) ? 1 : 0) | ((flags & 4) ? 2 : 0);
      if (!m2) mt = 2;
      if (mt == 2) g->mvtype = frame ? 0 : 2;
      else if (mt == 1) g->mvtype = 1;
      else if (mt == 3) g->mvtype = 3;
      else return -1;
      for (int d = 0; d < 2; d++) {
        if (!(g->dirs & (1 << d))) continue;
        int fx = g->fc[d][0], fy = g->fc[d][1];
        if (fx < 1 || fx > 9 || fy < 1 || fy > 9) return -1;
        if (g->mvtype == 0) {
          int x = cats_mpgs__mvcomp(r, fx, g->pmv[d][0][0]), y = cats_mpgs__mvcomp(r, fy, g->pmv[d][0][1]);
          if (x == 0x7fff || y == 0x7fff) return -1;
          g->pmv[d][0][0] = g->pmv[d][1][0] = x; g->pmv[d][0][1] = g->pmv[d][1][1] = y;
          g->mv[d][0][0] = g->fullpel[d] ? x * 2 : x; g->mv[d][0][1] = g->fullpel[d] ? y * 2 : y;
        } else if (g->mvtype == 2) {                       /* 16x8 (field picture) */
          for (int j = 0; j < 2; j++) {
            g->fsel[d][j] = (int)cats_mpgs__get(r, 1);
            for (int k = 0; k < 2; k++) {
              int val = cats_mpgs__mvcomp(r, g->fc[d][k], g->pmv[d][j][k]);
              if (val == 0x7fff) return -1;
              g->pmv[d][j][k] = val; g->mv[d][j][k] = val;
            }
          }
        } else if (g->mvtype == 1) {
          if (frame) {
            for (int j = 0; j < 2; j++) {
              g->fsel[d][j] = (int)cats_mpgs__get(r, 1);
              int vx = cats_mpgs__mvcomp(r, fx, g->pmv[d][j][0]);
              if (vx == 0x7fff) return -1;
              g->pmv[d][j][0] = vx; g->mv[d][j][0] = vx;
              int vy = cats_mpgs__mvcomp(r, fy, g->pmv[d][j][1] >> 1);
              if (vy == 0x7fff) return -1;
              g->pmv[d][j][1] = 2 * vy; g->mv[d][j][1] = vy;
            }
          } else {
            g->fsel[d][0] = (int)cats_mpgs__get(r, 1);
            for (int k = 0; k < 2; k++) {
              int val = cats_mpgs__mvcomp(r, g->fc[d][k], g->pmv[d][0][k]);
              if (val == 0x7fff) return -1;
              g->pmv[d][0][k] = g->pmv[d][1][k] = val; g->mv[d][0][k] = val;
            }
          }
        } else {                                           /* dual prime */
          int sh = frame ? 1 : 0;
          int mvx = cats_mpgs__mvcomp(r, fx, g->pmv[d][0][0]);
          if (mvx == 0x7fff) return -1;
          g->pmv[d][0][0] = g->pmv[d][1][0] = mvx;
          int dmx = cats_mpgs__dmv(r);
          int mvy = cats_mpgs__mvcomp(r, fy, g->pmv[d][0][1] >> sh);
          if (mvy == 0x7fff) return -1;
          int dmy = cats_mpgs__dmv(r);
          g->pmv[d][0][1] = g->pmv[d][1][1] = mvy << sh;
          g->mv[d][0][0] = mvx; g->mv[d][0][1] = mvy;
          if (frame) {
            int m = g->tff ? 1 : 3;
            g->mv[d][2][0] = ((mvx * m + (mvx > 0)) >> 1) + dmx;
            g->mv[d][2][1] = ((mvy * m + (mvy > 0)) >> 1) + dmy - 1;
            m = 4 - m;
            g->mv[d][3][0] = ((mvx * m + (mvx > 0)) >> 1) + dmx;
            g->mv[d][3][1] = ((mvy * m + (mvy > 0)) >> 1) + dmy + 1;
          } else {
            g->mv[d][2][0] = ((mvx + (mvx > 0)) >> 1) + dmx;
            g->mv[d][2][1] = ((mvy + (mvy > 0)) >> 1) + dmy + (g->parity ? 1 : -1);
          }
        }
      }
    }
    if (!intra && ((flags & 2) || (g->ptype == 2 && !(flags & 8)))) {
      uint32_t v = cats_mpgs__peek(r, 9);
      if (!cats_mpgs__lcbp[v]) return -1;
      r->pos += cats_mpgs__lcbp[v];
      cbp = cats_mpgs__vcbp[v];
      if (!cbp) return -1;
    }
    if (g->quant <= 0 || g->quant > 255) return -1;
    if (!intra) cats_mpgs__predict(g, mx, my, fb, bb, cur);
    g->lastflags = flags;
    /* destination of the residual: frame lines, or the lines of the field */
    int ds = frame ? W : 2 * W, cs = frame ? cw : 2 * cw, boff = frame ? 0 : g->parity;
    for (int b = 0; b < 6; b++) {
      int coef[64], res[64];
      if (!(cbp & (32 >> b))) continue;
      if (cats_mpgs__block(g, r, coef, intra, b < 4 ? 0 : b - 3, g->quant)) return -1;
      cats_mpgs__idct(coef, res);
      uint8_t *d;
      int st;
      if (b < 4) {
        int bx = (b & 1) * 8;
        if (dct_field) { d = g->pl[cur][0] + (my * 16 + (b >> 1)) * (ptrdiff_t)W + mx * 16 + bx; st = 2 * W; }
        else { d = g->pl[cur][0] + (boff + (ptrdiff_t)(my * 16 + (b >> 1) * 8) * (ds / W)) * W + mx * 16 + bx; st = ds; }
      } else { d = g->pl[cur][b - 3] + (boff + (ptrdiff_t)my * 8 * (cs / cw)) * cw + mx * 8; st = cs; }
      for (int j = 0; j < 8; j++)
        for (int i = 0; i < 8; i++)
          d[j * st + i] = (uint8_t)cats_mpgs__clip(intra ? res[j * 8 + i] : d[j * st + i] + res[j * 8 + i]);
    }
    if (r->pos >= r->end || cats_mpgs__peek(r, 23) == 0) return 0;
  }
}

/* decode frame unit k (one frame picture or a field pair) into buffer `cur` */
static inline int cats_mpgs__decode(cats_mpgs *g, uint32_t k, int fb, int bb, int cur)
{
  size_t n = (size_t)(g->end[k] - g->off[k]);
  if (n + 16 > g->pcap) {
    size_t c = (n + 16) * 2;
    uint8_t *p = (uint8_t *)realloc(g->pbuf, c);
    if (!p) return -1;
    g->pbuf = p; g->pcap = c;
  }
  cats_mpgs__gather(g, g->off[k], n, g->pbuf);
  memset(g->pbuf + n, 0, 16);
  const uint8_t *p = g->pbuf, *e = p + n;
  cats_mpgs__matrices(g, g->seq[k]);
  int errs = 0, npic = 0;
  for (const uint8_t *s = p; s + 8 < e; s++) {
    if (s[0] || s[1] || s[2] != 1 || s[3] != 0) continue;
    /* picture header */
    cats_mpgs__br r = {s + 4, 0, (size_t)(e - s - 4) * 8};
    cats_mpgs__get(&r, 10);
    g->ptype = (int)cats_mpgs__get(&r, 3);
    cats_mpgs__get(&r, 16);
    g->fullpel[0] = g->fullpel[1] = 0;
    g->fc[0][0] = g->fc[0][1] = g->fc[1][0] = g->fc[1][1] = 1;
    if (g->ptype >= 2) { g->fullpel[0] = (int)cats_mpgs__get(&r, 1); g->fc[0][0] = g->fc[0][1] = (int)cats_mpgs__get(&r, 3); }
    if (g->ptype == 3) { g->fullpel[1] = (int)cats_mpgs__get(&r, 1); g->fc[1][0] = g->fc[1][1] = (int)cats_mpgs__get(&r, 3); }
    if (g->ptype < 1 || g->ptype > 3) { errs++; continue; }
    g->pstruct = 3; g->parity = 0; g->tff = 0; g->fpfd = 0; g->conc = 0; g->qst = 0; g->ivf = 0; g->altscan = 0; g->dcp = 0;
    const uint8_t *sl = s + 4;
    /* extensions (MPEG-2) up to the first slice */
    for (; sl + 8 < e; sl++) {
      if (sl[0] || sl[1] || sl[2] != 1) continue;
      unsigned c = sl[3];
      if (c >= 1 && c <= 0xAF) break;
      if (c == 0xB5 && g->mpeg2) {
        cats_mpgs__br x = {sl + 4, 0, 0};
        unsigned id = cats_mpgs__get(&x, 4);
        if (id == 8) {
          for (int a = 0; a < 2; a++) for (int b = 0; b < 2; b++) g->fc[a][b] = (int)cats_mpgs__get(&x, 4);
          g->dcp = (int)cats_mpgs__get(&x, 2); g->pstruct = (int)cats_mpgs__get(&x, 2);
          g->tff = (int)cats_mpgs__get(&x, 1); g->fpfd = (int)cats_mpgs__get(&x, 1); g->conc = (int)cats_mpgs__get(&x, 1);
          g->qst = (int)cats_mpgs__get(&x, 1); g->ivf = (int)cats_mpgs__get(&x, 1); g->altscan = (int)cats_mpgs__get(&x, 1);
        } else if (id == 3) cats_mpgs__qscan(g, sl + 4, 1);
      } else if (c == 0x00 || c == 0xB8 || c == 0xB3) break;
    }
    if (g->pstruct < 1 || g->pstruct > 3) { errs++; continue; }
    g->parity = g->pstruct == 2;
    g->first_field = npic == 0;
    g->scan = g->altscan ? cats_mpgs__alt : cats_mpgs__zz;
    if (g->ptype >= 2 && bb < 0 && !(g->ptype == 2 && g->pstruct != 3 && !g->first_field)) { errs++; npic++; continue; }
    int pfb = fb;
    if (g->ptype == 3 && pfb < 0) pfb = bb;
    for (const uint8_t *q = sl; q + 8 < e; q++) {
      if (q[0] || q[1] || q[2] != 1) continue;
      unsigned c = q[3];
      if (c == 0x00 || c == 0xB3 || c == 0xB8) break;
      if (c < 1 || c > 0xAF) continue;
      cats_mpgs__br sr = {q + 4, 0, (size_t)(e - q - 4) * 8};
      if (cats_mpgs__slice(g, &sr, (int)c - 1, pfb, bb, cur)) errs++;
    }
    npic++;
    s = sl > s + 3 ? sl - 1 : s + 3;
  }
  return errs ? 1 : 0;
}

/* ---- demux + index ---- */
static inline int cats_mpgs__cdxa(const uint8_t *m, size_t n) { return n > 2400 && !memcmp(m, "RIFF", 4) && !memcmp(m + 8, "CDXA", 4); }
static inline int cats_mpgs_probe(const uint8_t *m, size_t n)
{
  if (cats_mpgs__cdxa(m, n)) return 1;
  return n > 16 && !m[0] && !m[1] && m[2] == 1 && (m[3] == 0xBA || m[3] == 0xB3);
}

typedef struct { uint8_t *p; size_t n, cap; } cats_mpgs__buf;
static inline int cats_mpgs__bput(cats_mpgs__buf *b, const uint8_t *s, size_t n)
{
  if (b->n + n + 16 > b->cap) {
    size_t c = (b->cap ? b->cap : 1 << 20);
    while (c < b->n + n + 16) c *= 2;
    uint8_t *p = (uint8_t *)realloc(b->p, c);
    if (!p) return -1;
    b->p = p; b->cap = c;
  }
  memcpy(b->p + b->n, s, n); b->n += n;
  memset(b->p + b->n, 0, 16);
  return 0;
}

static inline cats_mpgs *cats_mpgs_open(const uint8_t *f, size_t n, uint8_t **audio, size_t *an)
{
  if (audio) *audio = NULL;
  if (an) *an = 0;
  if (!cats_mpgs_probe(f, n)) return NULL;
  cats_mpgs__init();
  cats_mpgs *g = (cats_mpgs *)calloc(1, sizeof *g);
  if (!g) return NULL;
  cats_mpgs__buf mp = {0}, ac = {0};
  uint16_t *tref = NULL;
  if (cats_mpgs__cdxa(f, n)) {                       /* RIFF/CDXA (VCD): 2352-byte sectors, 24 bytes of header, 2048 or 2324 bytes of data */
    size_t at = 44, o = 0;
    g->own = (uint8_t *)malloc(n / 2352 * 2324 + 16);
    if (!g->own) goto fail;
    for (; at + 2352 <= n; at += 2352) {
      size_t l = (f[at + 18] & 0x20) ? 2324 : 2048;
      memcpy(g->own + o, f + at + 24, l); o += l;
    }
    memset(g->own + o, 0, 16);
    f = g->own; n = o;
    if (n < 16) goto fail;
  }
  g->f = f; g->fn = n;
  if (!g->own && f[3] == 0xB3) { if (cats_mpgs__addseg(g, 0, (uint32_t)(n < 0x7fffffffu ? n : 0x7ffffff0u))) goto fail; }
  else {
    int vid = -1, aid = -1, a3 = -1;
    size_t i = 0;
    while (i + 6 <= n) {
      if (f[i] || f[i + 1] || f[i + 2] != 1) { i++; continue; }
      unsigned id = f[i + 3];
      if (id == 0xBA) { i += (f[i + 4] & 0xC0) == 0x40 ? 14 + (f[i + 13] & 7) : 12; continue; }
      if (id < 0xBB) { i += 4; continue; }
      size_t len = ((size_t)f[i + 4] << 8) | f[i + 5], pend = i + 6 + len, q = i + 6;
      if (!len) {
        pend = n;
        for (size_t k = i + 6; k + 4 <= n; k++) if (!f[k] && !f[k + 1] && f[k + 2] == 1 && f[k + 3] >= 0xB9) { pend = k; break; }
      }
      if (pend > n) pend = n;
      int isv = id >= 0xE0 && id <= 0xEF, isa = id >= 0xC0 && id <= 0xDF, isp = id == 0xBD;
      if (isv || isa || isp) {
        if (isv && vid < 0) vid = (int)id;
        if (isa && aid < 0) aid = (int)id;
        if (q < pend && (f[q] & 0xC0) == 0x80) { if (q + 3 <= pend) q += 3 + f[q + 2]; else q = pend; }
        else {
          while (q < pend && f[q] == 0xFF) q++;
          if (q < pend && (f[q] & 0xC0) == 0x40) q += 2;
          if (q < pend && (f[q] & 0xF0) == 0x20) q += 5;
          else if (q < pend && (f[q] & 0xF0) == 0x30) q += 10;
          else if (q < pend && f[q] == 0x0F) q += 1;
        }
        if (q > pend) q = pend;
        if (isv && (int)id == vid) { if (cats_mpgs__addseg(g, q, (uint32_t)(pend - q))) goto fail; }
        else if (isa && (int)id == aid) { if (cats_mpgs__bput(&mp, f + q, pend - q)) goto fail; }
        else if (isp && q + 4 <= pend && f[q] >= 0x80 && f[q] <= 0x87) {      /* AC-3: substream id, frame count, first access unit pointer */
          if (a3 < 0) a3 = f[q];
          if (f[q] == a3 && cats_mpgs__bput(&ac, f + q + 4, pend - q - 4)) goto fail;
        }
      }
      i = pend > i + 6 ? pend : i + 6;
    }
  }
  if (g->es_n < 16) goto fail;
  {
    size_t cap = 4096;
    g->off = (uint64_t *)malloc(cap * 8); g->end = (uint64_t *)malloc(cap * 8); g->seq = (uint64_t *)malloc(cap * 8);
    g->type = (uint8_t *)malloc(cap); g->gstart = (uint8_t *)malloc(cap); tref = (uint16_t *)malloc(cap * 2);
    if (!g->off || !g->end || !g->seq || !g->type || !g->gstart || !tref) goto fail;
    int newgroup = 0, have_seq = 0, gops = 0, nfield = 0, firstpar = 0;
    uint64_t seqoff = 0;
    /* walk the 00 00 01 xx start codes of the virtual stream */
    uint8_t carry[2] = {0xff, 0xff};
    for (size_t si = 0; si < g->nseg; si++) {
      const uint8_t *sp = g->f + g->sf[si], *se = sp + g->sl[si], *p = sp;
      while (p < se) {
        const uint8_t *q = (const uint8_t *)memchr(p, 1, (size_t)(se - p));
        if (!q) { size_t L = (size_t)(se - sp); carry[0] = L >= 2 ? sp[L - 2] : (L == 1 ? carry[1] : carry[0]); carry[1] = se[-1]; break; }
        uint8_t b2 = q - sp >= 2 ? q[-2] : (q - sp == 1 ? carry[1] : carry[0]), b1 = q - sp >= 1 ? q[-1] : carry[1];
        p = q + 1;
        if (b2 || b1) continue;
        uint64_t v = g->sv[si] + (uint64_t)(q - sp) - 2;
        uint8_t t[40];
        cats_mpgs__gather(g, v, sizeof t, t);
        unsigned c = t[3];
        if (c == 0xB3) {
          if (!have_seq) {
            cats_mpgs__br r = {t + 4, 0, 0};
            g->width = cats_mpgs__get(&r, 12); g->height = cats_mpgs__get(&r, 12);
            cats_mpgs__get(&r, 4);
            unsigned fr = cats_mpgs__get(&r, 4);
            static const unsigned frn[16] = {0, 24000, 24, 25, 30000, 30, 50, 60000, 60, 15, 5, 10, 12, 15, 0, 0};
            static const unsigned frd[16] = {1, 1001, 1, 1, 1001, 1, 1, 1001, 1, 1, 1, 1, 1, 1, 1, 1};
            g->fps_num = frn[fr] ? frn[fr] : 30000; g->fps_den = frn[fr] ? frd[fr] : 1001;
            have_seq = 1; g->progressive_seq = 1;
          }
          seqoff = v; newgroup = 1;
        } else if (c == 0xB5 && have_seq && g->count == 0 && (t[4] >> 4) == 1) {          /* sequence extension */
          cats_mpgs__br r = {t + 4, 0, 0};
          cats_mpgs__get(&r, 4); cats_mpgs__get(&r, 8);
          g->progressive_seq = (int)cats_mpgs__get(&r, 1);
          unsigned cf = cats_mpgs__get(&r, 2), hx = cats_mpgs__get(&r, 2), vx = cats_mpgs__get(&r, 2);
          if (cf != 1) goto fail;                                                           /* 4:2:2 / 4:4:4 */
          g->width |= hx << 12; g->height |= vx << 12;
          g->mpeg2 = 1;
        } else if (c == 0xB8) { newgroup = 1; gops++; }
        else if (c == 0x00 && have_seq) {
          unsigned tr = ((unsigned)t[4] << 2) | (t[5] >> 6), ty = (t[5] >> 3) & 7;
          if (ty < 1 || ty > 3) continue;
          int st = 3;
          if (g->mpeg2) {
            for (int k = 6; k + 8 < (int)sizeof t; k++)
              if (!t[k] && !t[k + 1] && t[k + 2] == 1 && t[k + 3] == 0xB5 && (t[k + 4] >> 4) == 8) { st = t[k + 6] & 3; break; }
          }
          if (st == 0) continue;
          if (st != 3 && nfield == 1 && st == 3 - firstpar && g->count) { nfield = 2; continue; }   /* second field of the open unit */
          nfield = st != 3 ? 1 : 0; firstpar = st;
          if (g->count) g->end[g->count - 1] = v;
          if (g->count + 1 >= cap) {
            cap *= 2;
            g->off = (uint64_t *)realloc(g->off, cap * 8); g->end = (uint64_t *)realloc(g->end, cap * 8); g->seq = (uint64_t *)realloc(g->seq, cap * 8);
            g->type = (uint8_t *)realloc(g->type, cap); g->gstart = (uint8_t *)realloc(g->gstart, cap); tref = (uint16_t *)realloc(tref, cap * 2);
            if (!g->off || !g->end || !g->seq || !g->type || !g->gstart || !tref) goto fail;
          }
          g->off[g->count] = v; g->end[g->count] = g->es_n; g->seq[g->count] = seqoff;
          g->type[g->count] = (uint8_t)ty; tref[g->count] = (uint16_t)tr;
          g->gstart[g->count] = (uint8_t)(ty == 1 && (gops ? newgroup : 1));
          if (newgroup && ty == 1) newgroup = 0;
          g->count++;
        }
      }
      if (p >= se && se > sp) { size_t L = (size_t)(se - sp); carry[0] = L >= 2 ? sp[L - 2] : carry[1]; carry[1] = se[-1]; }
    }
    /* a unit ends where the next one starts; the last one at the end of the stream; units after a group header
       that begin with a non-I picture stay in the previous group */
    if (!have_seq || !g->count || !g->width || !g->height || g->width > 8192 || g->height > 8192) goto fail;
    g->disp = (uint32_t *)malloc((size_t)g->count * 4);
    if (!g->disp) goto fail;
    uint32_t a = 0;
    size_t nd = 0;
    while (a < g->count) {
      uint32_t b = a + 1;
      while (b < g->count && !g->gstart[b]) b++;
      for (uint32_t t = a; t < b; t++) {
        size_t j = nd + (t - a);
        while (j > nd && tref[g->disp[j - 1]] > tref[t]) { g->disp[j] = g->disp[j - 1]; j--; }
        g->disp[j] = t;
      }
      nd += b - a;
      a = b;
    }
    g->shown = nd;
    free(tref); tref = NULL;
  }
  g->W = (int)((g->width + 15) & ~15u);
  g->mbw = g->W / 16;
  g->mbh = g->mpeg2 && !g->progressive_seq ? (int)(2 * ((g->height + 31) / 32)) : (int)((g->height + 15) / 16);
  g->H = g->mbh * 16;
  for (int b = 0; b < 3; b++) {
    g->pl[b][0] = (uint8_t *)calloc((size_t)g->W * g->H, 1);
    g->pl[b][1] = (uint8_t *)calloc((size_t)g->W * g->H / 4, 1);
    g->pl[b][2] = (uint8_t *)calloc((size_t)g->W * g->H / 4, 1);
    if (!g->pl[b][0] || !g->pl[b][1] || !g->pl[b][2]) goto fail;
  }
  g->fb = g->bb = g->cb = -1; g->fid = g->bid = g->cid = -1;
  if (audio && an) {
    if (mp.n > 64) { *audio = mp.p; *an = mp.n; mp.p = NULL; }
    else if (ac.n > 64) { *audio = ac.p; *an = ac.n; ac.p = NULL; }
  }
  free(mp.p); free(ac.p);
  return g;
fail:
  free(mp.p); free(ac.p); free(tref);
  cats_mpgs_close(g);
  return NULL;
}

static inline void cats_mpgs__rgba(const cats_mpgs *g, int b, uint8_t *rgba)
{
  int W = g->W, cw = W / 2;
  for (unsigned y = 0; y < g->height; y++)
    for (unsigned x = 0; x < g->width; x++) {
      int Y = g->pl[b][0][y * W + x] - 16, U = g->pl[b][1][(y >> 1) * cw + (x >> 1)] - 128, V = g->pl[b][2][(y >> 1) * cw + (x >> 1)] - 128;
      if (Y < 0) Y = 0;
      int r = (298 * Y + 409 * V + 128) >> 8, gg = (298 * Y - 100 * U - 208 * V + 128) >> 8, bl = (298 * Y + 516 * U + 128) >> 8;
      uint8_t *o = rgba + ((size_t)y * g->width + x) * 4;
      o[0] = (uint8_t)cats_mpgs__clip(r); o[1] = (uint8_t)cats_mpgs__clip(gg); o[2] = (uint8_t)cats_mpgs__clip(bl); o[3] = 255;
    }
}

/* display frame `frame` as RGBA; 0 on success */
static inline int cats_mpgs_get(cats_mpgs *g, uint64_t frame, uint8_t *rgba)
{
  if (frame >= g->shown) return -1;
  uint32_t w = g->disp[frame];
  int64_t cur = -1;
  if (g->bid == w) cur = g->bb; else if (g->fid == w) cur = g->fb; else if (g->cid == w) cur = g->cb;
  if (cur < 0) {
    uint32_t rs = w;
    while (rs > 0 && !g->gstart[rs]) rs--;
    if (w < g->next || rs > g->next || (g->bid < 0 && g->fid < 0 && g->cid < 0)) {
      g->fb = g->bb = g->cb = -1; g->fid = g->bid = g->cid = -1;
      g->next = rs;
    }
    while (g->next <= w) {
      uint32_t k = g->next++;
      int fresh = 0;
      while (fresh == g->fb || fresh == g->bb) fresh++;
      cats_mpgs__decode(g, k, g->fb, g->bb, fresh);
      if (g->type[k] == 3) { g->cb = fresh; g->cid = k; }
      else { g->fb = g->bb; g->fid = g->bid; g->bb = fresh; g->bid = k; g->cid = -1; }
    }
    if (g->bid == w) cur = g->bb; else if (g->fid == w) cur = g->fb; else if (g->cid == w) cur = g->cb;
    if (cur < 0) return -1;
  }
  cats_mpgs__rgba(g, (int)cur, rgba);
  return 0;
}

#endif
