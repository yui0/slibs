/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libdav1d.so.7 compatible decoder API (dav1d_open / dav1d_send_data / dav1d_get_picture ...) on top of the
 * cats_av1.h AV1 decoder. Decoding is synchronous: dav1d_send_data decodes the whole data block and queues the
 * shown pictures, dav1d_get_picture hands them out (EAGAIN when the queue is empty).
 *
 * The public structures are declared here from the dav1d 1.x ABI (API version 7.0.0). Sequence/frame header
 * blocks are zero-filled and only the leading, stable fields are populated (see seq_fill / frm_fill).
 */
#include <errno.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cats_av1.h"

#define DAV1D_API __attribute__((visibility("default")))
#define DAV1D_ERR(e) (-(e))

/* ---------------------------------------------------------------- ABI types */
typedef struct Dav1dRef Dav1dRef;
typedef struct Dav1dContext Dav1dContext;

typedef struct Dav1dUserData { const uint8_t *data; Dav1dRef *ref; } Dav1dUserData;
typedef struct Dav1dDataProps {
  int64_t timestamp, duration, offset;
  size_t size;
  Dav1dUserData user_data;
} Dav1dDataProps;
typedef struct Dav1dData {
  const uint8_t *data;
  size_t sz;
  Dav1dRef *ref;
  Dav1dDataProps m;
} Dav1dData;

typedef struct Dav1dPictureParameters { int w, h; int layout; int bpc; } Dav1dPictureParameters;
typedef struct Dav1dPicture {
  void *seq_hdr, *frame_hdr;
  void *data[3];
  ptrdiff_t stride[2];
  Dav1dPictureParameters p;
  Dav1dDataProps m;
  void *content_light, *mastering_display, *itut_t35;
  uintptr_t reserved[4];
  Dav1dRef *frame_hdr_ref, *seq_hdr_ref, *content_light_ref, *mastering_display_ref, *itut_t35_ref;
  uintptr_t reserved_ref[4];
  Dav1dRef *ref;
  void *allocator_data;
} Dav1dPicture;

typedef struct Dav1dPicAllocator {
  void *cookie;
  int (*alloc_picture_callback)(Dav1dPicture *pic, void *cookie);
  void (*release_picture_callback)(Dav1dPicture *pic, void *cookie);
} Dav1dPicAllocator;
typedef struct Dav1dLogger { void *cookie; void (*callback)(void *cookie, const char *format, va_list ap); } Dav1dLogger;
typedef struct Dav1dSettings {
  int n_threads, max_frame_delay, apply_grain, operating_point, all_layers;
  unsigned frame_size_limit;
  Dav1dPicAllocator allocator;
  Dav1dLogger logger;
  int strict_std_compliance, output_invisible_frames, inloop_filters, decode_frame_type;
  uint8_t reserved[16];
} Dav1dSettings;

/* Offsets (in ints / bytes) of the populated header fields, verified against libdav1d 1.5.3 */
#define SEQ_BYTES 1024
#define FRM_BYTES 16384
#define FRM_FILM_PRESENT_I 56
#define FRM_TYPE_I 58
#define FRM_WIDTH_I 59        /* width[2], then height */
#define FRM_HEIGHT_I 61

/* ---------------------------------------------------------------- reference counting */
struct Dav1dRef {
  void *data;
  const void *const_data;
  int refcnt;
  void (*free_ref)(const uint8_t *buf, void *cookie);
  void *cookie;
  int own;                       /* free(data) when released */
};

static Dav1dRef *ref_new(void *data, void (*cb)(const uint8_t *, void *), void *cookie, int own)
{
  Dav1dRef *r = (Dav1dRef *)calloc(1, sizeof *r);
  if (!r) return NULL;
  r->data = data; r->const_data = data; r->refcnt = 1; r->free_ref = cb; r->cookie = cookie; r->own = own;
  return r;
}

static void ref_inc(Dav1dRef *r) { if (r) __atomic_add_fetch(&r->refcnt, 1, __ATOMIC_RELAXED); }

static void ref_dec(Dav1dRef *r)
{
  if (!r) return;
  if (__atomic_sub_fetch(&r->refcnt, 1, __ATOMIC_ACQ_REL) == 0) {
    if (r->free_ref) r->free_ref((const uint8_t *)r->data, r->cookie);
    if (r->own) free(r->data);
    free(r);
  }
}

static void props_defaults(Dav1dDataProps *m)
{
  memset(m, 0, sizeof *m);
  m->timestamp = INT64_MIN;
  m->offset = -1;
}

/* ---------------------------------------------------------------- data */
DAV1D_API uint8_t *dav1d_data_create(Dav1dData *buf, size_t sz)
{
  uint8_t *p;
  if (!buf || sz > SIZE_MAX / 2) return NULL;
  p = (uint8_t *)malloc(sz ? sz : 1);
  if (!p) return NULL;
  buf->ref = ref_new(p, NULL, NULL, 1);
  if (!buf->ref) { free(p); return NULL; }
  buf->data = p; buf->sz = sz;
  props_defaults(&buf->m);
  return p;
}

DAV1D_API int dav1d_data_wrap(Dav1dData *buf, const uint8_t *ptr, size_t sz, void (*free_callback)(const uint8_t *, void *), void *cookie)
{
  if (!buf) return DAV1D_ERR(EINVAL);
  if (!ptr || sz > SIZE_MAX / 2) return DAV1D_ERR(EINVAL);
  buf->ref = ref_new((void *)ptr, free_callback, cookie, 0);
  if (!buf->ref) return DAV1D_ERR(ENOMEM);
  buf->data = ptr; buf->sz = sz;
  props_defaults(&buf->m);
  return 0;
}

DAV1D_API int dav1d_data_wrap_user_data(Dav1dData *buf, const uint8_t *user_data, void (*free_callback)(const uint8_t *, void *), void *cookie)
{
  if (!buf) return DAV1D_ERR(EINVAL);
  buf->m.user_data.ref = ref_new((void *)user_data, free_callback, cookie, 0);
  if (!buf->m.user_data.ref) return DAV1D_ERR(ENOMEM);
  buf->m.user_data.data = user_data;
  return 0;
}

DAV1D_API void dav1d_data_props_unref(Dav1dDataProps *props)
{
  if (!props) return;
  ref_dec(props->user_data.ref);
  props_defaults(props);
}

DAV1D_API void dav1d_data_unref(Dav1dData *buf)
{
  if (!buf) return;
  ref_dec(buf->ref);
  ref_dec(buf->m.user_data.ref);
  memset(buf, 0, sizeof *buf);
  props_defaults(&buf->m);
}

/* ---------------------------------------------------------------- settings / context */
static int default_alloc(Dav1dPicture *pic, void *cookie);
static void default_release(Dav1dPicture *pic, void *cookie);

DAV1D_API const char *dav1d_version(void) { return "1.5.3"; }
DAV1D_API unsigned dav1d_version_api(void) { return (7u << 16); }

DAV1D_API void dav1d_default_settings(Dav1dSettings *s)
{
  if (!s) return;
  memset(s, 0, sizeof *s);
  s->n_threads = 0;
  s->max_frame_delay = 0;
  s->apply_grain = 1;
  s->allocator.cookie = NULL;
  s->allocator.alloc_picture_callback = default_alloc;
  s->allocator.release_picture_callback = default_release;
  s->logger.cookie = NULL;
  s->logger.callback = NULL;
  s->operating_point = 0;
  s->all_layers = 1;
  s->frame_size_limit = 0;
  s->strict_std_compliance = 0;
  s->output_invisible_frames = 0;
  s->inloop_filters = 7;
  s->decode_frame_type = 0;
}

typedef struct QPic { Dav1dPicture pic; } QPic;

struct Dav1dContext {
  Dav1dSettings s;
  a1dec *d;
  Dav1dPicture *q;               /* output queue */
  size_t qn, qcap, qh;
  Dav1dDataProps cur;            /* properties of the data being decoded */
  Dav1dData in;                  /* data accepted but not yet consumed (never kept: decoding is synchronous) */
};

DAV1D_API int dav1d_get_frame_delay(const Dav1dSettings *s)
{
  int n;
  if (!s || s->n_threads < 0 || s->n_threads > 256 || s->max_frame_delay < 0 || s->max_frame_delay > 256) return DAV1D_ERR(EINVAL);
  n = s->n_threads ? s->n_threads : 1;
  if (s->max_frame_delay) n = s->max_frame_delay < n ? s->max_frame_delay : n;
  return n > 1 ? (n < 8 ? n : 8) : 1;
}

DAV1D_API int dav1d_open(Dav1dContext **c_out, const Dav1dSettings *s)
{
  Dav1dContext *c;
  if (!c_out || !s) return DAV1D_ERR(EINVAL);
  if (s->n_threads < 0 || s->n_threads > 256 || s->max_frame_delay < 0 || s->max_frame_delay > 256 ||
      s->operating_point < 0 || s->operating_point > 31 || !s->allocator.alloc_picture_callback != !s->allocator.release_picture_callback)
    return DAV1D_ERR(EINVAL);
  c = (Dav1dContext *)calloc(1, sizeof *c);
  if (!c) return DAV1D_ERR(ENOMEM);
  c->s = *s;
  if (!c->s.allocator.alloc_picture_callback) {
    c->s.allocator.cookie = NULL;
    c->s.allocator.alloc_picture_callback = default_alloc;
    c->s.allocator.release_picture_callback = default_release;
  }
  c->d = (a1dec *)calloc(1, sizeof *c->d);
  if (!c->d) { free(c); return DAV1D_ERR(ENOMEM); }
  props_defaults(&c->cur);
  *c_out = c;
  return 0;
}

static void queue_drop(Dav1dContext *c);

DAV1D_API void dav1d_close(Dav1dContext **c_out)
{
  Dav1dContext *c;
  if (!c_out || !(c = *c_out)) return;
  queue_drop(c);
  free(c->q);
  a1_destroy(c->d);
  free(c);
  *c_out = NULL;
}

DAV1D_API void dav1d_set_cpu_flags_mask(unsigned mask) { (void)mask; }

DAV1D_API int dav1d_get_event_flags(Dav1dContext *c, unsigned *flags)
{
  if (!c || !flags) return DAV1D_ERR(EINVAL);
  *flags = 0;
  return 0;
}

DAV1D_API int dav1d_get_decode_error_data_props(Dav1dContext *c, Dav1dDataProps *out)
{
  if (!c || !out) return DAV1D_ERR(EINVAL);
  props_defaults(out);
  return 0;
}

/* ---------------------------------------------------------------- pictures */
static int default_alloc(Dav1dPicture *pic, void *cookie)
{
  size_t aw = ((size_t)pic->p.w + 127) & ~(size_t)127, ah = ((size_t)pic->p.h + 127) & ~(size_t)127;
  size_t bpp = pic->p.bpc > 8 ? 2 : 1, ys = (aw * bpp + 63) & ~(size_t)63, cs = 0, ysz, csz = 0;
  int hor = pic->p.layout != 3, ver = pic->p.layout == 1;
  uint8_t *m;
  (void)cookie;
  ysz = ys * ah;
  if (pic->p.layout) {
    cs = (((aw >> hor) * bpp) + 63) & ~(size_t)63;
    csz = cs * (ah >> ver);
  }
  if (posix_memalign((void **)&m, 64, ((ysz + 2 * csz + 63) & ~(size_t)63) + 64)) return DAV1D_ERR(ENOMEM);
  pic->stride[0] = (ptrdiff_t)ys;
  pic->stride[1] = (ptrdiff_t)cs;
  pic->data[0] = m;
  pic->data[1] = pic->p.layout ? m + ysz : NULL;
  pic->data[2] = pic->p.layout ? m + ysz + csz : NULL;
  pic->allocator_data = m;
  return 0;
}

static void default_release(Dav1dPicture *pic, void *cookie)
{
  (void)cookie;
  free(pic->allocator_data);
}

typedef struct PicOwner {
  Dav1dPicAllocator al;
  Dav1dPicture snap;             /* data/stride/allocator_data as given by the allocator */
} PicOwner;

static void pic_release_cb(const uint8_t *buf, void *cookie)
{
  PicOwner *o = (PicOwner *)cookie;
  (void)buf;
  o->al.release_picture_callback(&o->snap, o->al.cookie);
  free(o);
}

DAV1D_API void dav1d_picture_unref(Dav1dPicture *p)
{
  if (!p) return;
  ref_dec(p->ref);
  ref_dec(p->seq_hdr_ref);
  ref_dec(p->frame_hdr_ref);
  ref_dec(p->content_light_ref);
  ref_dec(p->mastering_display_ref);
  ref_dec(p->itut_t35_ref);
  dav1d_data_props_unref(&p->m);
  memset(p, 0, sizeof *p);
}

static void seq_fill(uint8_t *h, const a1dec *d, int layout)
{
  int32_t *q = (int32_t *)h;
  q[0] = (int32_t)d->seq_profile;
  q[1] = (int32_t)d->max_frame_width;
  q[2] = (int32_t)d->max_frame_height;
  q[3] = layout;
  q[4] = (int32_t)d->color_primaries;
  q[5] = (int32_t)d->transfer_characteristics;
  q[6] = (int32_t)d->matrix_coefficients;
  q[7] = 0;                                     /* chroma sample position */
  h[32] = d->BitDepth > 8;                      /* hbd (0: 8 bit, 1: 10 bit, 2: 12 bit) */
  if (d->BitDepth == 12) h[32] = 2;
  h[33] = (uint8_t)d->color_range;
  h[34] = 1;                                    /* num_operating_points */
}

static void frm_fill(uint8_t *h, const a1dec *d)
{
  int32_t *q = (int32_t *)h;
  q[FRM_TYPE_I] = (int32_t)d->frame_type;
  q[FRM_WIDTH_I] = (int32_t)d->FrameWidth;
  q[FRM_WIDTH_I + 1] = (int32_t)d->UpscaledWidth;
  q[FRM_HEIGHT_I] = (int32_t)d->FrameHeight;
}

static int layout_of(const a1dec *d)
{
  if (d->NumPlanes < 3) return 0;
  return d->subsampling_x ? (d->subsampling_y ? 1 : 2) : 3;
}

static int queue_push(Dav1dContext *c)
{
  const a1dec *d = c->d;
  Dav1dPicture pic, *slot;
  PicOwner *o;
  unsigned w = d->UpscaledWidth, h = d->FrameHeight, pl, y, x, np = d->NumPlanes < 3 ? 1 : 3;
  int layout = layout_of(d), r;
  uint8_t *sh, *fh;
  if (!w || !h || !d->plane[0]) return DAV1D_ERR(EINVAL);
  if (c->s.frame_size_limit && (uint64_t)w * h > c->s.frame_size_limit) return DAV1D_ERR(ERANGE);
  memset(&pic, 0, sizeof pic);
  pic.p.w = (int)w; pic.p.h = (int)h; pic.p.layout = layout; pic.p.bpc = (int)d->BitDepth;
  sh = (uint8_t *)calloc(1, SEQ_BYTES); fh = (uint8_t *)calloc(1, FRM_BYTES);
  o = (PicOwner *)calloc(1, sizeof *o);
  if (!sh || !fh || !o) { free(sh); free(fh); free(o); return DAV1D_ERR(ENOMEM); }
  seq_fill(sh, d, layout);
  frm_fill(fh, d);
  pic.seq_hdr = sh; pic.frame_hdr = fh;
  pic.seq_hdr_ref = ref_new(sh, NULL, NULL, 1);
  pic.frame_hdr_ref = ref_new(fh, NULL, NULL, 1);
  r = c->s.allocator.alloc_picture_callback(&pic, c->s.allocator.cookie);
  if (r < 0 || !pic.seq_hdr_ref || !pic.frame_hdr_ref) {
    ref_dec(pic.seq_hdr_ref); ref_dec(pic.frame_hdr_ref); free(o);
    if (!pic.seq_hdr_ref || !pic.frame_hdr_ref) { if (r >= 0) c->s.allocator.release_picture_callback(&pic, c->s.allocator.cookie); return DAV1D_ERR(ENOMEM); }
    return r < 0 ? r : DAV1D_ERR(ENOMEM);
  }
  o->al = c->s.allocator; o->snap = pic;
  pic.ref = ref_new(o, pic_release_cb, o, 0);
  if (!pic.ref) { c->s.allocator.release_picture_callback(&pic, c->s.allocator.cookie); ref_dec(pic.seq_hdr_ref); ref_dec(pic.frame_hdr_ref); free(o); return DAV1D_ERR(ENOMEM); }
  for (pl = 0; pl < np; pl++) {
    unsigned pw = pl ? (w + d->subsampling_x) >> d->subsampling_x : w, ph = pl ? (h + d->subsampling_y) >> d->subsampling_y : h;
    const uint16_t *src = d->plane[pl];
    uint8_t *dst = (uint8_t *)pic.data[pl];
    ptrdiff_t ds = pic.stride[pl ? 1 : 0];
    for (y = 0; y < ph; y++) {
      const uint16_t *sr = src + (size_t)y * d->stride[pl];
      if (d->BitDepth > 8) memcpy(dst + y * ds, sr, (size_t)pw * 2);
      else for (x = 0; x < pw; x++) dst[y * ds + x] = (uint8_t)sr[x];
    }
  }
  pic.m = c->cur;
  ref_inc(c->cur.user_data.ref);
  if (c->qn == c->qcap - 0 || !c->q) {
    size_t nc = c->qcap ? c->qcap * 2 : 4;
    Dav1dPicture *nq = (Dav1dPicture *)realloc(c->q, nc * sizeof *nq);
    if (!nq) { dav1d_picture_unref(&pic); return DAV1D_ERR(ENOMEM); }
    c->q = nq; c->qcap = nc;
  }
  slot = &c->q[c->qn++];
  *slot = pic;
  return 0;
}

static void queue_drop(Dav1dContext *c)
{
  size_t i;
  for (i = c->qh; i < c->qn; i++) dav1d_picture_unref(&c->q[i]);
  c->qn = c->qh = 0;
}

DAV1D_API int dav1d_send_data(Dav1dContext *c, Dav1dData *in)
{
  size_t off = 0;
  int ret = 0;
  if (!c || !in) return DAV1D_ERR(EINVAL);
  if (in->data && !in->sz) return DAV1D_ERR(EINVAL);
  if (c->qh < c->qn) return DAV1D_ERR(EAGAIN);       /* take the pictures first */
  if (!in->data) return 0;
  c->qn = c->qh = 0;
  dav1d_data_props_unref(&c->cur);
  c->cur = in->m;
  ref_inc(c->cur.user_data.ref);
  c->d->skip_grain = !c->s.apply_grain;
  while (off < in->sz) {
    size_t used = 0;
    int r = a1_decode_next(c->d, in->data + off, in->sz - off, &used);
    if (r == 0) {
      int e = queue_push(c);
      if (e < 0) { ret = e; break; }
      off += used ? used : in->sz - off;
    } else if (r == 1) break;
    else { ret = DAV1D_ERR(r == -2 ? ENOPROTOOPT : EINVAL); break; }
  }
  dav1d_data_unref(in);
  return ret;
}

DAV1D_API int dav1d_get_picture(Dav1dContext *c, Dav1dPicture *out)
{
  if (!c || !out) return DAV1D_ERR(EINVAL);
  if (c->qh >= c->qn) { c->qn = c->qh = 0; return DAV1D_ERR(EAGAIN); }
  *out = c->q[c->qh++];
  return 0;
}

DAV1D_API void dav1d_flush(Dav1dContext *c)
{
  if (!c) return;
  queue_drop(c);
  a1_destroy(c->d);
  c->d = (a1dec *)calloc(1, sizeof *c->d);
}

DAV1D_API int dav1d_parse_sequence_header(void *out, const uint8_t *buf, size_t sz)
{
  a1dec *d;
  size_t used = 0;
  if (!out || !buf || !sz) return DAV1D_ERR(EINVAL);
  d = (a1dec *)calloc(1, sizeof *d);
  if (!d) return DAV1D_ERR(ENOMEM);
  a1_decode_next(d, buf, sz, &used);
  if (!d->have_seq) { a1_destroy(d); return DAV1D_ERR(ENOENT); }
  memset(out, 0, SEQ_BYTES);
  seq_fill((uint8_t *)out, d, d->mono_chrome ? 0 : d->subsampling_x ? (d->subsampling_y ? 1 : 2) : 3);
  a1_destroy(d);
  return 0;
}

DAV1D_API int dav1d_apply_grain(Dav1dContext *c, Dav1dPicture *out, const Dav1dPicture *in)
{
  if (!c || !out || !in) return DAV1D_ERR(EINVAL);
  /* grain is applied (or not) at decode time according to the settings */
  *out = *in;
  ref_inc(out->ref); ref_inc(out->seq_hdr_ref); ref_inc(out->frame_hdr_ref);
  ref_inc(out->m.user_data.ref);
  return 0;
}
