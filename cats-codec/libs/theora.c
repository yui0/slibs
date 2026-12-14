/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libtheora.so.0 ABI (legacy theora_* API) on cats_theoradec.h / cats_theoraenc.h.
 */
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <theora/theora.h>
#include "cats_theoraenc.h"

typedef struct {
  cats_thdec_info di;
  cats_thdec_setup *setup;
  int have_ident, have_comment;
} lt_setup;
typedef struct {
  cats_thdec *dec;
  uint8_t *buf[3];
  int level;
} lt_dec;
typedef struct {
  cats_thenc *enc;
  uint8_t *pkt, *pending;
  size_t pending_n;
  int64_t pending_gp;
} lt_enc;

#define API __attribute__((visibility("default")))

API const char *theora_version_string(void) { return "cats-codec libtheora compatible 1.1.1"; }
API ogg_uint32_t theora_version_number(void) { return (3u << 16) | (2u << 8) | 1u; }

static int lt_ilog(unsigned v)
{
  int r = 0;
  while (v) {
    r++;
    v >>= 1;
  }
  return r;
}
static int lt_shift(const theora_info *c) { return lt_ilog(c->keyframe_frequency_force ? c->keyframe_frequency_force - 1 : 0); }
static int lt_newver(const theora_info *c)
{
  return c->version_major > 3 || (c->version_major == 3 && (c->version_minor > 2 || (c->version_minor == 2 && c->version_subminor >= 1)));
}

API void theora_info_init(theora_info *c)
{
  memset(c, 0, sizeof *c);
  c->version_major = 3;
  c->version_minor = 2;
  c->version_subminor = 1;
}
API void theora_info_clear(theora_info *c)
{
  lt_setup *s = (lt_setup *)c->codec_setup;
  if (s) {
    free(s->setup);
    free(s);
  }
  memset(c, 0, sizeof *c);
}
API void theora_clear(theora_state *t)
{
  if (!t) return;
  if (t->internal_decode) {
    lt_dec *d = (lt_dec *)t->internal_decode;
    cats_thdec_free(d->dec);
    free(d->buf[0]);
    free(d->buf[1]);
    free(d->buf[2]);
    free(d);
  }
  if (t->internal_encode) {
    lt_enc *e = (lt_enc *)t->internal_encode;
    cats_thenc_free(e->enc);
    free(e->pkt);
    free(e->pending);
    free(e);
  }
  memset(t, 0, sizeof *t);
}

API void theora_comment_init(theora_comment *tc) { memset(tc, 0, sizeof *tc); }
API void theora_comment_clear(theora_comment *tc)
{
  if (tc) {
    int i;
    for (i = 0; i < tc->comments; i++) free(tc->user_comments[i]);
    free(tc->user_comments);
    free(tc->comment_lengths);
    free(tc->vendor);
    memset(tc, 0, sizeof *tc);
  }
}
API void theora_comment_add(theora_comment *tc, char *comment)
{
  size_t n = strlen(comment);
  char **uc = (char **)realloc(tc->user_comments, (size_t)(tc->comments + 2) * sizeof(char *));
  int *cl;
  if (!uc) return;
  tc->user_comments = uc;
  cl = (int *)realloc(tc->comment_lengths, (size_t)(tc->comments + 2) * sizeof(int));
  if (!cl) return;
  tc->comment_lengths = cl;
  uc[tc->comments] = (char *)malloc(n + 1);
  if (!uc[tc->comments]) return;
  memcpy(uc[tc->comments], comment, n + 1);
  cl[tc->comments] = (int)n;
  tc->comments++;
  uc[tc->comments] = NULL;
}
API void theora_comment_add_tag(theora_comment *tc, char *tag, char *val)
{
  size_t a = strlen(tag), b = strlen(val);
  char *c = (char *)malloc(a + b + 2);
  if (!c) return;
  memcpy(c, tag, a);
  c[a] = '=';
  memcpy(c + a + 1, val, b + 1);
  theora_comment_add(tc, c);
  free(c);
}
API char *theora_comment_query(theora_comment *tc, char *tag, int count)
{
  size_t n = strlen(tag);
  int i, found = 0;
  for (i = 0; i < tc->comments; i++)
    if (!strncasecmp(tc->user_comments[i], tag, n) && tc->user_comments[i][n] == '=') {
      if (found == count) return tc->user_comments[i] + n + 1;
      found++;
    }
  return NULL;
}
API int theora_comment_query_count(theora_comment *tc, char *tag)
{
  size_t n = strlen(tag);
  int i, c = 0;
  for (i = 0; i < tc->comments; i++)
    if (!strncasecmp(tc->user_comments[i], tag, n) && tc->user_comments[i][n] == '=') c++;
  return c;
}

API int theora_packet_isheader(ogg_packet *op) { return op && op->bytes > 0 && (op->packet[0] >> 7); }
API int theora_packet_iskeyframe(ogg_packet *op)
{
  if (!op || !op->bytes) return 0;
  if (op->packet[0] & 0x80) return -1;
  return !(op->packet[0] & 0x40);
}
API int theora_granule_shift(theora_info *ti) { return ti ? lt_shift(ti) : OC_FAULT; }
API ogg_int64_t theora_granule_frame(theora_state *th, ogg_int64_t gp)
{
  if (!th || !th->i || gp < 0) return -1;
  {
    int shift = lt_shift(th->i);
    ogg_int64_t i = gp >> shift, p = gp - (i << shift);
    return i + p - (lt_newver(th->i) ? 1 : 0);
  }
}
API double theora_granule_time(theora_state *th, ogg_int64_t gp)
{
  if (!th || !th->i || gp < 0 || !th->i->fps_numerator) return -1;
  return (double)(theora_granule_frame(th, gp) + 1) * th->i->fps_denominator / th->i->fps_numerator;
}

/* ---- decoding ---- */
API int theora_decode_header(theora_info *ci, theora_comment *cc, ogg_packet *op)
{
  lt_setup *s;
  int rc;
  if (!ci || !cc || !op) return OC_FAULT;
  if (op->bytes < 7 || !op->packet || !(op->packet[0] & 0x80)) return OC_NOTFORMAT;
  s = (lt_setup *)ci->codec_setup;
  if (op->packet[0] == 0x80) {
    cats_thdec_info d;
    if (s) return OC_BADHEADER;
    memset(&d, 0, sizeof d);
    rc = cats_thdec_headerin(&d, NULL, &(cats_thdec_setup *){NULL}, op->packet, (size_t)op->bytes);
    if (rc < 0) return rc;
    s = (lt_setup *)calloc(1, sizeof *s);
    if (!s) return OC_FAULT;
    s->di = d;
    s->have_ident = 1;
    ci->codec_setup = s;
    ci->width = d.frame_width;
    ci->height = d.frame_height;
    ci->frame_width = d.pic_width;
    ci->frame_height = d.pic_height;
    ci->offset_x = d.pic_x;
    ci->offset_y = d.frame_height - d.pic_height - d.pic_y;
    ci->fps_numerator = d.fps_numerator;
    ci->fps_denominator = d.fps_denominator;
    ci->aspect_numerator = d.aspect_numerator;
    ci->aspect_denominator = d.aspect_denominator;
    ci->colorspace = (theora_colorspace)d.colorspace;
    ci->pixelformat = (theora_pixelformat)d.pixel_fmt;
    ci->target_bitrate = d.target_bitrate;
    ci->quality = d.quality;
    ci->version_major = d.version_major;
    ci->version_minor = d.version_minor;
    ci->version_subminor = d.version_subminor;
    ci->keyframe_frequency_force = 1u << d.keyframe_granule_shift;
    return 0;
  }
  if (!s || !s->have_ident) return OC_BADHEADER;
  if (op->packet[0] == 0x81) {
    cats_thdec_comment out;
    cats_thdec_info tmp = s->di;
    cats_thdec_comment_init(&out);
    rc = cats_thdec_headerin(&tmp, &out, &(cats_thdec_setup *){NULL}, op->packet, (size_t)op->bytes);
    if (rc < 0) {
      cats_thdec_comment_clear(&out);
      return rc;
    }
    theora_comment_clear(cc);
    cc->user_comments = out.user_comments;
    cc->comment_lengths = out.comment_lengths;
    cc->comments = out.comments;
    cc->vendor = out.vendor;
    s->have_comment = 1;
    return 0;
  }
  if (op->packet[0] == 0x82) {
    cats_thdec_info tmp = s->di;
    cats_thdec_setup *su = NULL;
    if (!s->have_comment || s->setup) return OC_BADHEADER;
    rc = cats_thdec_headerin(&tmp, NULL, &su, op->packet, (size_t)op->bytes);
    if (rc < 0) {
      free(su);
      return rc;
    }
    s->setup = su;
    return 0;
  }
  return OC_BADHEADER;
}
API int theora_decode_init(theora_state *th, theora_info *c)
{
  lt_setup *s;
  lt_dec *d;
  if (!th || !c) return OC_FAULT;
  s = (lt_setup *)c->codec_setup;
  if (!s || !s->setup) return OC_EINVAL;
  d = (lt_dec *)calloc(1, sizeof *d);
  if (!d) return OC_FAULT;
  d->dec = cats_thdec_new(&s->di, s->setup);
  if (!d->dec) {
    free(d);
    return OC_FAULT;
  }
  memset(th, 0, sizeof *th);
  th->i = c;
  th->granulepos = -1;
  th->internal_decode = d;
  return 0;
}
API int theora_decode_packetin(theora_state *th, ogg_packet *op)
{
  lt_dec *d;
  int64_t gp = -1;
  int rc;
  if (!th || !op || !th->internal_decode) return OC_FAULT;
  d = (lt_dec *)th->internal_decode;
  rc = cats_thdec_packetin(d->dec, op->packet, (size_t)(op->bytes < 0 ? 0 : op->bytes), &gp, op->granulepos);
  if (rc < 0) return rc;
  th->granulepos = op->granulepos >= 0 ? op->granulepos : gp;
  return 0;
}
API int theora_decode_YUVout(theora_state *th, yuv_buffer *yuv)
{
  lt_dec *d;
  uint8_t *pl[3];
  int w[3], h[3], st[3], i, y;
  if (!th || !yuv || !th->internal_decode) return OC_FAULT;
  d = (lt_dec *)th->internal_decode;
  cats_thdec_frame(d->dec, pl, w, h, st);
  for (i = 0; i < 3; i++) {
    if (!d->buf[i]) {
      d->buf[i] = (uint8_t *)malloc((size_t)w[i] * (size_t)h[i]);
      if (!d->buf[i]) return OC_FAULT;
    }
    for (y = 0; y < h[i]; y++) memcpy(d->buf[i] + (size_t)y * w[i], pl[i] + (ptrdiff_t)y * st[i], (size_t)w[i]);
  }
  yuv->y_width = w[0];
  yuv->y_height = h[0];
  yuv->y_stride = w[0];
  yuv->uv_width = w[1];
  yuv->uv_height = h[1];
  yuv->uv_stride = w[1];
  yuv->y = d->buf[0];
  yuv->u = d->buf[1];
  yuv->v = d->buf[2];
  return 0;
}

/* ---- encoding ---- */
API int theora_encode_init(theora_state *th, theora_info *ti)
{
  cats_thdec_info ci;
  lt_enc *e;
  if (!th || !ti) return OC_FAULT;
  memset(&ci, 0, sizeof ci);
  ci.frame_width = ti->width;
  ci.frame_height = ti->height;
  ci.pic_width = ti->frame_width;
  ci.pic_height = ti->frame_height;
  ci.pic_x = ti->offset_x;
  ci.pic_y = ti->height - ti->frame_height - ti->offset_y;
  ci.fps_numerator = ti->fps_numerator;
  ci.fps_denominator = ti->fps_denominator;
  ci.aspect_numerator = ti->aspect_numerator;
  ci.aspect_denominator = ti->aspect_denominator;
  ci.colorspace = (int)ti->colorspace;
  ci.pixel_fmt = (int)ti->pixelformat;
  ci.target_bitrate = ti->target_bitrate;
  ci.quality = ti->quality < 0 ? 0 : ti->quality > 63 ? 63 : ti->quality;
  ci.keyframe_granule_shift = lt_shift(ti);
  if (!ci.keyframe_granule_shift) ci.keyframe_granule_shift = 6;
  if (!ci.fps_numerator || !ci.fps_denominator) return OC_EINVAL;
  e = (lt_enc *)calloc(1, sizeof *e);
  if (!e) return OC_FAULT;
  e->enc = cats_thenc_new(&ci);
  if (!e->enc) {
    free(e);
    return OC_EINVAL;
  }
  memset(th, 0, sizeof *th);
  th->i = ti;
  th->internal_encode = e;
  th->granulepos = 0;
  ti->version_major = 3;
  ti->version_minor = 2;
  ti->version_subminor = 1;
  if (ti->keyframe_frequency_force) {
    unsigned long n = ti->keyframe_frequency_force, mx = 1ul << ci.keyframe_granule_shift;
    e->enc->keyint = (int)(n > mx ? mx : n);
  }
  ti->keyframe_frequency_force = 1u << ci.keyframe_granule_shift;
  return 0;
}
static int lt_hdr(theora_state *t, int which, ogg_packet *op, int own)
{
  lt_enc *e;
  uint8_t *p = NULL;
  size_t n = 0;
  if (!t || !op || !t->internal_encode) return OC_FAULT;
  e = (lt_enc *)t->internal_encode;
  if (cats_thenc_header(e->enc, which, NULL, &p, &n)) return OC_FAULT;
  if (!own) {
    free(e->pkt);
    e->pkt = p;
  }
  op->packet = p;
  op->bytes = (long)n;
  op->b_o_s = which == 0;
  op->e_o_s = 0;
  op->granulepos = 0;
  op->packetno = which;
  return 0;
}
API int theora_encode_header(theora_state *t, ogg_packet *op) { return lt_hdr(t, 0, op, 0); }
API int theora_encode_tables(theora_state *t, ogg_packet *op) { return lt_hdr(t, 2, op, 0); }
API int theora_encode_comment(theora_comment *tc, ogg_packet *op)
{
  static const char vendor[] = "cats-codec theora encoder";
  size_t len = 7 + 4 + sizeof vendor - 1 + 4, pos = 0, i;
  uint8_t *p;
  if (!tc || !op) return OC_FAULT;
  for (i = 0; i < (size_t)tc->comments; i++) len += 4 + strlen(tc->user_comments[i]);
  p = (uint8_t *)malloc(len);
  if (!p) return OC_FAULT;
  p[pos++] = 0x81;
  memcpy(p + pos, "theora", 6);
  pos += 6;
  {
    uint32_t vl = (uint32_t)(sizeof vendor - 1), c = (uint32_t)tc->comments;
    memcpy(p + pos, (uint8_t[]){(uint8_t)vl, (uint8_t)(vl >> 8), (uint8_t)(vl >> 16), (uint8_t)(vl >> 24)}, 4);
    pos += 4;
    memcpy(p + pos, vendor, vl);
    pos += vl;
    memcpy(p + pos, (uint8_t[]){(uint8_t)c, (uint8_t)(c >> 8), (uint8_t)(c >> 16), (uint8_t)(c >> 24)}, 4);
    pos += 4;
  }
  for (i = 0; i < (size_t)tc->comments; i++) {
    uint32_t l = (uint32_t)strlen(tc->user_comments[i]);
    memcpy(p + pos, (uint8_t[]){(uint8_t)l, (uint8_t)(l >> 8), (uint8_t)(l >> 16), (uint8_t)(l >> 24)}, 4);
    pos += 4;
    memcpy(p + pos, tc->user_comments[i], l);
    pos += l;
  }
  op->packet = p; /* malloc'd; the header comment says libtheora owns it, so it is never freed here */
  op->bytes = (long)pos;
  op->b_o_s = 0;
  op->e_o_s = 0;
  op->granulepos = 0;
  op->packetno = 1;
  return 0;
}
API int theora_encode_YUVin(theora_state *t, yuv_buffer *yuv)
{
  lt_enc *e;
  const cats_thdec_info *in;
  const uint8_t *pl[3];
  int st[3], cw, chh;
  if (!t || !yuv || !t->internal_encode) return OC_FAULT;
  e = (lt_enc *)t->internal_encode;
  if (e->pending) return OC_EINVAL;
  in = &e->enc->info;
  cw = in->pixel_fmt == 3 ? (int)in->frame_width : (int)(in->frame_width >> 1);
  chh = in->pixel_fmt == 0 ? (int)(in->frame_height >> 1) : (int)in->frame_height;
  if (yuv->y_width != (int)in->frame_width || yuv->y_height != (int)in->frame_height || yuv->uv_width != cw || yuv->uv_height != chh) return OC_EINVAL;
  pl[0] = yuv->y;
  pl[1] = yuv->u;
  pl[2] = yuv->v;
  st[0] = yuv->y_stride;
  st[1] = st[2] = yuv->uv_stride;
  if (!pl[0] || !pl[1] || !pl[2]) return OC_FAULT;
  if (cats_thenc_frame(e->enc, pl, st, &e->pending, &e->pending_n, &e->pending_gp)) return OC_FAULT;
  return 0;
}
API int theora_encode_packetout(theora_state *t, int last_p, ogg_packet *op)
{
  lt_enc *e;
  if (!t || !op || !t->internal_encode) return OC_FAULT;
  e = (lt_enc *)t->internal_encode;
  if (!e->pending) return 0;
  free(e->pkt);
  e->pkt = e->pending;
  e->pending = NULL;
  op->packet = e->pkt;
  op->bytes = (long)e->pending_n;
  op->b_o_s = 0;
  op->e_o_s = last_p ? 1 : 0;
  op->granulepos = e->pending_gp;
  op->packetno = 2 + e->enc->frame;
  t->granulepos = e->pending_gp;
  return 1;
}

API int theora_control(theora_state *th, int req, void *buf, size_t buf_sz)
{
  if (!th) return OC_FAULT;
  if (th->internal_decode) {
    lt_dec *d = (lt_dec *)th->internal_decode;
    switch (req) {
    case TH_DECCTL_GET_PPLEVEL_MAX:
      if (!buf) return OC_FAULT;
      if (buf_sz != sizeof(int)) return OC_EINVAL;
      *(int *)buf = 7;
      return 0;
    case TH_DECCTL_SET_PPLEVEL: {
      int l;
      if (!buf) return OC_FAULT;
      if (buf_sz != sizeof(int)) return OC_EINVAL;
      l = *(int *)buf;
      if (l < 0 || l > 7) return OC_EINVAL;
      d->level = l;
      return 0;
    }
    case TH_DECCTL_SET_GRANPOS: {
      ogg_int64_t g;
      if (!buf) return OC_FAULT;
      if (buf_sz != sizeof(ogg_int64_t)) return OC_EINVAL;
      g = *(ogg_int64_t *)buf;
      if (g < 0) return OC_EINVAL;
      th->granulepos = g;
      d->dec->granpos = g;
      return 0;
    }
    default:
      return OC_IMPL;
    }
  }
  if (th->internal_encode) {
    switch (req) {
    case TH_ENCCTL_SET_KEYFRAME_FREQUENCY_FORCE:
      if (!buf) return OC_FAULT;
      if (buf_sz != sizeof(ogg_uint32_t)) return OC_EINVAL;
      return 0;
    case TH_ENCCTL_SET_VP3_COMPATIBLE:
      if (!buf) return OC_FAULT;
      if (buf_sz != sizeof(int)) return OC_EINVAL;
      *(int *)buf = 1;
      return 0;
    case TH_ENCCTL_GET_SPLEVEL_MAX:
      if (!buf) return OC_FAULT;
      if (buf_sz != sizeof(int)) return OC_EINVAL;
      *(int *)buf = 2;
      return 0;
    case TH_ENCCTL_SET_SPLEVEL:
      if (!buf) return OC_FAULT;
      if (buf_sz != sizeof(int)) return OC_EINVAL;
      return 0;
    default:
      return OC_IMPL;
    }
  }
  return OC_FAULT;
}
