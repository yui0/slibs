/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libtheoradec ABI (th_* decoder API) implemented on cats_theoradec.h.
 */
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <theora/theoradec.h>
#include "cats_theoradec.h"

struct th_setup_info {
  cats_thdec_setup s;
};
struct th_dec_ctx {
  th_info info; /* must stay first: th_granule_* read it */
  cats_thdec *d;
  int pplevel;
  uint8_t *out[3]; /* top-down copies with positive strides, as libtheora hands out */
};

#define API __attribute__((visibility("default")))

API const char *th_version_string(void) { return "cats-codec libtheoradec compatible 1.1.1"; }
API ogg_uint32_t th_version_number(void) { return (3u << 16) | (2u << 8) | 1u; }

static int th_new_version(const th_info *i)
{
  return i->version_major > 3 || (i->version_major == 3 && (i->version_minor > 2 || (i->version_minor == 2 && i->version_subminor >= 1)));
}
API ogg_int64_t th_granule_frame(void *_encdec, ogg_int64_t _granpos)
{
  const th_info *i = (const th_info *)_encdec;
  if (!i || _granpos < 0) return -1;
  {
    int shift = i->keyframe_granule_shift;
    ogg_int64_t iframe = _granpos >> shift, pframe = _granpos - (iframe << shift);
    return iframe + pframe - (th_new_version(i) ? 1 : 0);
  }
}
API double th_granule_time(void *_encdec, ogg_int64_t _granpos)
{
  const th_info *i = (const th_info *)_encdec;
  if (!i || _granpos < 0 || !i->fps_numerator) return -1;
  return (double)(th_granule_frame(_encdec, _granpos) + 1) * i->fps_denominator / i->fps_numerator;
}
API int th_packet_isheader(ogg_packet *_op) { return _op && _op->bytes > 0 && (_op->packet[0] >> 7); }
API int th_packet_iskeyframe(ogg_packet *_op)
{
  if (!_op || !_op->bytes) return 0;
  return (_op->packet[0] & 0x80) ? -1 : !(_op->packet[0] & 0x40);
}
API void th_info_init(th_info *_info)
{
  memset(_info, 0, sizeof *_info);
  _info->version_major = 3;
  _info->version_minor = 2;
  _info->version_subminor = 1;
  _info->keyframe_granule_shift = 6;
}
API void th_info_clear(th_info *_info) { memset(_info, 0, sizeof *_info); }
API void th_comment_init(th_comment *_tc) { memset(_tc, 0, sizeof *_tc); }
API void th_comment_clear(th_comment *_tc)
{
  if (_tc) {
    int i;
    for (i = 0; i < _tc->comments; i++) free(_tc->user_comments[i]);
    free(_tc->user_comments);
    free(_tc->comment_lengths);
    free(_tc->vendor);
    memset(_tc, 0, sizeof *_tc);
  }
}
API void th_comment_add(th_comment *_tc, char *_comment)
{
  size_t n = strlen(_comment);
  char **uc = (char **)realloc(_tc->user_comments, (size_t)(_tc->comments + 2) * sizeof(char *));
  int *cl;
  if (!uc) return;
  _tc->user_comments = uc;
  cl = (int *)realloc(_tc->comment_lengths, (size_t)(_tc->comments + 2) * sizeof(int));
  if (!cl) return;
  _tc->comment_lengths = cl;
  uc[_tc->comments] = (char *)malloc(n + 1);
  if (!uc[_tc->comments]) return;
  memcpy(uc[_tc->comments], _comment, n + 1);
  cl[_tc->comments] = (int)n;
  _tc->comments++;
  uc[_tc->comments] = NULL;
}
API void th_comment_add_tag(th_comment *_tc, char *_tag, char *_val)
{
  size_t a = strlen(_tag), b = strlen(_val);
  char *c = (char *)malloc(a + b + 2);
  if (!c) return;
  memcpy(c, _tag, a);
  c[a] = '=';
  memcpy(c + a + 1, _val, b + 1);
  th_comment_add(_tc, c);
  free(c);
}
API char *th_comment_query(th_comment *_tc, char *_tag, int _count)
{
  size_t n = strlen(_tag);
  int i, found = 0;
  for (i = 0; i < _tc->comments; i++) {
    if (!strncasecmp(_tc->user_comments[i], _tag, n) && _tc->user_comments[i][n] == '=') {
      if (found == _count) return _tc->user_comments[i] + n + 1;
      found++;
    }
  }
  return NULL;
}
API int th_comment_query_count(th_comment *_tc, char *_tag)
{
  size_t n = strlen(_tag);
  int i, c = 0;
  for (i = 0; i < _tc->comments; i++)
    if (!strncasecmp(_tc->user_comments[i], _tag, n) && _tc->user_comments[i][n] == '=') c++;
  return c;
}

API int th_decode_headerin(th_info *_info, th_comment *_tc, th_setup_info **_setup, ogg_packet *_op)
{
  cats_thdec_info ci;
  cats_thdec_setup *cs = NULL;
  int rc;
  if (!_info || !_tc || !_setup) return TH_EFAULT;
  if (!_op) return TH_EFAULT;
  if (_op->bytes <= 0 || !_op->packet) return TH_EBADHEADER;
  if (!(_op->packet[0] & 0x80)) return (_info->frame_width && *_setup) ? 0 : TH_EFAULT; /* data packet: headers are done */
  memset(&ci, 0, sizeof ci);
  ci.frame_width = _info->frame_width;
  if (_op->packet[0] == 0x80) {
    memset(&ci, 0, sizeof ci);
    rc = cats_thdec_headerin(&ci, NULL, &cs, _op->packet, (size_t)_op->bytes);
    if (rc < 0) return rc;
    _info->version_major = ci.version_major;
    _info->version_minor = ci.version_minor;
    _info->version_subminor = ci.version_subminor;
    _info->frame_width = ci.frame_width;
    _info->frame_height = ci.frame_height;
    _info->pic_width = ci.pic_width;
    _info->pic_height = ci.pic_height;
    _info->pic_x = ci.pic_x;
    _info->pic_y = ci.pic_y;
    _info->fps_numerator = ci.fps_numerator;
    _info->fps_denominator = ci.fps_denominator;
    _info->aspect_numerator = ci.aspect_numerator;
    _info->aspect_denominator = ci.aspect_denominator;
    _info->colorspace = (th_colorspace)ci.colorspace;
    _info->pixel_fmt = (th_pixel_fmt)ci.pixel_fmt;
    _info->target_bitrate = ci.target_bitrate;
    _info->quality = ci.quality;
    _info->keyframe_granule_shift = ci.keyframe_granule_shift;
    return rc;
  }
  /* comment / setup headers need an identification header first */
  if (!_info->frame_width) return TH_EBADHEADER;
  ci.frame_width = _info->frame_width;
  if (_op->packet[0] == 0x81) {
    cats_thdec_comment out;
    cats_thdec_comment_init(&out);
    th_comment_clear(_tc);
    rc = cats_thdec_headerin(&ci, &out, &cs, _op->packet, (size_t)_op->bytes);
    if (rc < 0) {
      cats_thdec_comment_clear(&out);
      return rc;
    }
    _tc->user_comments = out.user_comments;
    _tc->comment_lengths = out.comment_lengths;
    _tc->comments = out.comments;
    _tc->vendor = out.vendor;
    return rc;
  }
  if (_op->packet[0] == 0x82) {
    th_setup_info *si;
    if (*_setup) return TH_EBADHEADER;
    rc = cats_thdec_headerin(&ci, NULL, &cs, _op->packet, (size_t)_op->bytes);
    if (rc < 0) return rc;
    si = (th_setup_info *)malloc(sizeof *si);
    if (!si) {
      cats_thdec_setup_free(cs);
      return TH_EFAULT;
    }
    si->s = *cs;
    cats_thdec_setup_free(cs);
    *_setup = si;
    return rc;
  }
  return TH_EBADHEADER;
}
API void th_setup_free(th_setup_info *_setup) { free(_setup); }

API th_dec_ctx *th_decode_alloc(const th_info *_info, const th_setup_info *_setup)
{
  th_dec_ctx *c;
  cats_thdec_info ci;
  if (!_info || !_setup) return NULL;
  memset(&ci, 0, sizeof ci);
  ci.version_major = _info->version_major;
  ci.version_minor = _info->version_minor;
  ci.version_subminor = _info->version_subminor;
  ci.frame_width = _info->frame_width;
  ci.frame_height = _info->frame_height;
  ci.pic_width = _info->pic_width;
  ci.pic_height = _info->pic_height;
  ci.pic_x = _info->pic_x;
  ci.pic_y = _info->pic_y;
  ci.fps_numerator = _info->fps_numerator;
  ci.fps_denominator = _info->fps_denominator;
  ci.pixel_fmt = _info->pixel_fmt;
  ci.keyframe_granule_shift = _info->keyframe_granule_shift;
  if (_info->pixel_fmt == TH_PF_RSVD || (_info->frame_width & 15) || (_info->frame_height & 15)) return NULL;
  c = (th_dec_ctx *)calloc(1, sizeof *c);
  if (!c) return NULL;
  c->info = *_info;
  c->d = cats_thdec_new(&ci, &_setup->s);
  if (!c->d) {
    free(c);
    return NULL;
  }
  return c;
}
API void th_decode_free(th_dec_ctx *_dec)
{
  if (_dec) {
    cats_thdec_free(_dec->d);
    free(_dec->out[0]);
    free(_dec->out[1]);
    free(_dec->out[2]);
    free(_dec);
  }
}
API int th_decode_ctl(th_dec_ctx *_dec, int _req, void *_buf, size_t _buf_sz)
{
  if (!_dec) return TH_EFAULT;
  switch (_req) {
  case TH_DECCTL_GET_PPLEVEL_MAX:
    if (!_buf) return TH_EFAULT;
    if (_buf_sz != sizeof(int)) return TH_EINVAL;
    *(int *)_buf = 7;
    return 0;
  case TH_DECCTL_SET_PPLEVEL: {
    int l;
    if (!_buf) return TH_EFAULT;
    if (_buf_sz != sizeof(int)) return TH_EINVAL;
    l = *(int *)_buf;
    if (l < 0 || l > 7) return TH_EINVAL;
    _dec->pplevel = l;
    return 0;
  }
  case TH_DECCTL_SET_GRANPOS: {
    ogg_int64_t g;
    if (!_buf) return TH_EFAULT;
    if (_buf_sz != sizeof(ogg_int64_t)) return TH_EINVAL;
    g = *(ogg_int64_t *)_buf;
    if (g < 0) return TH_EINVAL;
    _dec->d->granpos = g;
    return 0;
  }
  case TH_DECCTL_SET_STRIPE_CB:
    if (!_buf) return TH_EFAULT;
    if (_buf_sz != sizeof(th_stripe_callback)) return TH_EINVAL;
    return 0; /* whole frames are produced at once; callback is accepted and ignored */
  default:
    return TH_EIMPL;
  }
}
API int th_decode_packetin(th_dec_ctx *_dec, const ogg_packet *_op, ogg_int64_t *_granpos)
{
  int64_t g = -1;
  int rc;
  if (!_dec || !_op) return TH_EFAULT;
  rc = cats_thdec_packetin(_dec->d, _op->packet, (size_t)(_op->bytes < 0 ? 0 : _op->bytes), &g, _op->granulepos);
  if (rc >= 0 && _granpos) *_granpos = g;
  return rc;
}
API int th_decode_ycbcr_out(th_dec_ctx *_dec, th_ycbcr_buffer _ycbcr)
{
  uint8_t *pl[3];
  int w[3], h[3], st[3], i, y;
  if (!_dec || !_ycbcr) return TH_EFAULT;
  cats_thdec_frame(_dec->d, pl, w, h, st);
  for (i = 0; i < 3; i++) {
    if (!_dec->out[i]) {
      _dec->out[i] = (uint8_t *)malloc((size_t)w[i] * (size_t)h[i]);
      if (!_dec->out[i]) return TH_EFAULT;
    }
    for (y = 0; y < h[i]; y++) memcpy(_dec->out[i] + (size_t)y * w[i], pl[i] + (ptrdiff_t)y * st[i], (size_t)w[i]);
    _ycbcr[i].width = w[i];
    _ycbcr[i].height = h[i];
    _ycbcr[i].stride = w[i];
    _ycbcr[i].data = _dec->out[i];
  }
  return 0;
}
