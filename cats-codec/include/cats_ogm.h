/* cats_ogm.h - Ogg Media (.ogm) demuxer helpers: the "video" logical stream of an Ogg file.
 *
 *   cats_ogm_video v;
 *   if (cats_ogm_video_open(file, n, &v) == 0) { v.pk[i].p / .n / .key, v.fourcc, v.w, v.h, v.time_unit ... }
 *   cats_ogm_video_free(&v);
 *   uint32_t serial; cats_ogm_vorbis_serial(file, n, 0, &serial);     // serial number of the first Vorbis stream
 *
 * Packets that span Ogg pages are copied; the others point into `file`, which must stay mapped.  MPL-2.0. */
#ifndef CATS_OGM_H
#define CATS_OGM_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  const uint8_t *p;
  uint32_t n;
  uint8_t key, own;
} cats_ogm_pkt;

typedef struct {
  cats_ogm_pkt *pk;
  size_t count, cap;
  char fourcc[5];
  uint64_t time_unit, samples_per_unit;     /* 100 ns units per `samples_per_unit` frames */
  unsigned w, h;
  uint32_t serial;
} cats_ogm_video;

static inline void cats_ogm_video_free(cats_ogm_video *v)
{
  if (!v) return;
  for (size_t i = 0; i < v->count; i++) if (v->pk[i].own) free((void *)v->pk[i].p);
  free(v->pk);
  memset(v, 0, sizeof *v);
}

static inline uint32_t cats_ogm__u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static inline uint64_t cats_ogm__u64(const uint8_t *p) { return (uint64_t)cats_ogm__u32(p) | (uint64_t)cats_ogm__u32(p + 4) << 32; }

/* serial number of the index-th logical Vorbis stream (by order of appearance); 0 on success */
static inline int cats_ogm_vorbis_serial(const uint8_t *src, size_t n, unsigned index, uint32_t *serial)
{
  size_t at = 0;
  unsigned seen = 0;
  while (at + 27 <= n && !memcmp(src + at, "OggS", 4)) {
    unsigned ns = src[at + 26];
    if (at + 27 + ns > n) break;
    size_t len = 0;
    for (unsigned i = 0; i < ns; i++) len += src[at + 27 + i];
    size_t body = at + 27 + ns;
    if (!(src[at + 5] & 2)) break;      /* all beginning-of-stream pages come first */
    if (len >= 7 && body + 7 <= n && src[body] == 1 && !memcmp(src + body + 1, "vorbis", 6)) {
      if (seen++ == index) { *serial = cats_ogm__u32(src + at + 14); return 0; }
    }
    at = body + len;
  }
  return -1;
}

/* the first "video" stream; 0 on success */
static inline int cats_ogm_video_open(const uint8_t *src, size_t n, cats_ogm_video *v)
{
  memset(v, 0, sizeof *v);
  if (!src || n < 64 || memcmp(src, "OggS", 4)) return -1;
  size_t at = 0, acc_n = 0, acc_cap = 0;
  uint8_t *acc = NULL;
  int found = 0, inprog = 0, span = 0;
  size_t pstart = 0, plen = 0;
  while (at + 27 <= n && !memcmp(src + at, "OggS", 4)) {
    unsigned ns = src[at + 26];
    if (at + 27 + ns > n) break;
    size_t body = at + 27 + ns, len = 0;
    for (unsigned i = 0; i < ns; i++) len += src[at + 27 + i];
    if (body + len > n) break;
    uint32_t sn = cats_ogm__u32(src + at + 14);
    if ((src[at + 5] & 2) && !found && len >= 53 && body + 9 <= n && src[body] == 1 && !memcmp(src + body + 1, "video\0\0\0", 8)) {
      const uint8_t *h = src + body + 9;
      memcpy(v->fourcc, h, 4); v->fourcc[4] = 0;
      v->time_unit = cats_ogm__u64(h + 8);
      v->samples_per_unit = cats_ogm__u64(h + 16);
      v->w = cats_ogm__u32(h + 36);
      v->h = cats_ogm__u32(h + 40);
      v->serial = sn;
      found = 1;
    } else if (found && sn == v->serial) {
      size_t o = body;
      for (unsigned i = 0; i < ns; i++) {
        unsigned sl = src[at + 27 + i];
        if (!inprog) { inprog = 1; span = 0; pstart = o; plen = 0; acc_n = 0; }
        if (span) {
          if (acc_n + sl > acc_cap) { acc_cap = (acc_n + sl) * 2 + 4096; uint8_t *t = (uint8_t *)realloc(acc, acc_cap); if (!t) goto fail; acc = t; }
          memcpy(acc + acc_n, src + o, sl); acc_n += sl;
        }
        plen += sl;
        o += sl;
        if (sl < 255) {
          const uint8_t *pp = span ? acc : src + pstart;
          inprog = 0;
          if (plen >= 1 && !(pp[0] & 1)) {    /* data packet (header packets have bit 0 set) */
            unsigned lb = ((pp[0] & 0xC0) >> 6) | ((pp[0] & 2) << 1);
            if (plen >= 1 + (size_t)lb) {
              if (v->count == v->cap) {
                size_t nc = v->cap ? v->cap * 2 : 4096;
                cats_ogm_pkt *np = (cats_ogm_pkt *)realloc(v->pk, nc * sizeof *np);
                if (!np) goto fail;
                v->pk = np; v->cap = nc;
              }
              cats_ogm_pkt *k = &v->pk[v->count];
              k->n = (uint32_t)(plen - 1 - lb);
              k->key = (pp[0] & 8) ? 1 : 0;
              k->own = 0;
              if (span) {
                uint8_t *cp = (uint8_t *)malloc(k->n ? k->n : 1);
                if (!cp) goto fail;
                memcpy(cp, pp + 1 + lb, k->n);
                k->p = cp; k->own = 1;
              } else k->p = pp + 1 + lb;
              v->count++;
            }
          }
        }
      }
      if (inprog && !span) {
        if (plen > acc_cap) { acc_cap = plen * 2 + 4096; uint8_t *t = (uint8_t *)realloc(acc, acc_cap); if (!t) goto fail; acc = t; }
        memcpy(acc, src + pstart, plen); acc_n = plen; span = 1;
      }
    }
    at = body + len;
  }
  free(acc);
  if (!found || !v->count || !v->w || !v->h) { cats_ogm_video_free(v); return -1; }
  return 0;
fail:
  free(acc);
  cats_ogm_video_free(v);
  return -1;
}

#endif /* CATS_OGM_H */
