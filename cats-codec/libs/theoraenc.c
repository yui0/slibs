/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libtheoraenc ABI (th_encode_* API) on cats_theoraenc.h. Keyframes plus predicted
 * (motion compensated) frames. Tables in theoraenc_tables.h come from the Theora setup header
 * (Xiph.Org, BSD-style licence).
 */
#include <stdlib.h>
#include <string.h>
#include <theora/theoraenc.h>
#include "cats_theoraenc.h"

struct th_enc_ctx {
  cats_thenc *e;
  th_info info;
  int hdr;
  uint8_t *pkt;     /* storage behind the last returned packet */
  uint8_t *pending; /* encoded frame waiting for packetout */
  size_t pending_n;
  int64_t pending_gp;
  int64_t packetno;
  int ended;
  int splevel;
};

#define API __attribute__((visibility("default")))

API th_enc_ctx *th_encode_alloc(const th_info *_info)
{
  th_enc_ctx *c;
  cats_thdec_info ci;
  if (!_info) return NULL;
  if (_info->pixel_fmt == TH_PF_RSVD || _info->pixel_fmt >= TH_PF_NFORMATS) return NULL;
  memset(&ci, 0, sizeof ci);
  ci.frame_width = _info->frame_width;
  ci.frame_height = _info->frame_height;
  ci.pic_width = _info->pic_width;
  ci.pic_height = _info->pic_height;
  ci.pic_x = _info->pic_x;
  ci.pic_y = _info->pic_y;
  ci.fps_numerator = _info->fps_numerator;
  ci.fps_denominator = _info->fps_denominator;
  ci.aspect_numerator = _info->aspect_numerator;
  ci.aspect_denominator = _info->aspect_denominator;
  ci.colorspace = (int)_info->colorspace;
  ci.pixel_fmt = (int)_info->pixel_fmt;
  ci.target_bitrate = _info->target_bitrate;
  ci.quality = _info->quality;
  ci.keyframe_granule_shift = _info->keyframe_granule_shift;
  if (!ci.fps_numerator || !ci.fps_denominator || ci.quality < 0 || ci.quality > 63 || ci.target_bitrate < 0) return NULL;
  c = (th_enc_ctx *)calloc(1, sizeof *c);
  if (!c) return NULL;
  c->e = cats_thenc_new(&ci);
  if (!c->e) {
    free(c);
    return NULL;
  }
  c->info = *_info;
  return c;
}
API void th_encode_free(th_enc_ctx *_enc)
{
  if (!_enc) return;
  cats_thenc_free(_enc->e);
  free(_enc->pkt);
  free(_enc->pending);
  free(_enc);
}
API int th_encode_ctl(th_enc_ctx *_enc, int _req, void *_buf, size_t _buf_sz)
{
  if (!_enc) return TH_EFAULT;
  switch (_req) {
  case TH_ENCCTL_SET_KEYFRAME_FREQUENCY_FORCE:
    if (!_buf) return TH_EFAULT;
    if (_buf_sz != sizeof(ogg_uint32_t)) return TH_EINVAL;
    {
      ogg_uint32_t n = *(ogg_uint32_t *)_buf, mx = (ogg_uint32_t)1 << _enc->e->info.keyframe_granule_shift;
      if (n < 1) n = 1;
      if (n > mx) n = mx;
      _enc->e->keyint = (int)n;
      *(ogg_uint32_t *)_buf = n;
    }
    return 0;
  case TH_ENCCTL_SET_VP3_COMPATIBLE:
    if (!_buf) return TH_EFAULT;
    if (_buf_sz != sizeof(int)) return TH_EINVAL;
    *(int *)_buf = 1; /* the standard VP3-compatible setup is always used */
    return 0;
  case TH_ENCCTL_GET_SPLEVEL_MAX:
    if (!_buf) return TH_EFAULT;
    if (_buf_sz != sizeof(int)) return TH_EINVAL;
    *(int *)_buf = 2;
    return 0;
  case TH_ENCCTL_SET_SPLEVEL: {
    int l;
    if (!_buf) return TH_EFAULT;
    if (_buf_sz != sizeof(int)) return TH_EINVAL;
    l = *(int *)_buf;
    if (l < 0 || l > 2) return TH_EINVAL;
    _enc->splevel = l;
    return 0;
  }
  case TH_ENCCTL_GET_SPLEVEL:
    if (!_buf) return TH_EFAULT;
    if (_buf_sz != sizeof(int)) return TH_EINVAL;
    *(int *)_buf = _enc->splevel;
    return 0;
  case TH_ENCCTL_SET_DUP_COUNT:
    if (!_buf) return TH_EFAULT;
    if (_buf_sz != sizeof(int)) return TH_EINVAL;
    return 0;
  case TH_ENCCTL_SET_RATE_FLAGS:
    if (!_buf) return TH_EFAULT;
    if (_buf_sz != sizeof(int)) return TH_EINVAL;
    return 0;
  case TH_ENCCTL_SET_QUALITY: {
    int q;
    if (!_buf) return TH_EFAULT;
    if (_buf_sz != sizeof(int)) return TH_EINVAL;
    q = *(int *)_buf;
    if (q < 0 || q > 63) return TH_EINVAL;
    _enc->e->info.quality = q;
    _enc->e->info.target_bitrate = 0;
    return 0;
  }
  case TH_ENCCTL_SET_BITRATE: {
    int b;
    if (!_buf) return TH_EFAULT;
    if (_buf_sz != sizeof(int)) return TH_EINVAL;
    b = *(int *)_buf;
    if (b < 0) return TH_EINVAL;
    _enc->e->info.target_bitrate = b;
    return 0;
  }
  default:
    return TH_EIMPL;
  }
}
API int th_encode_flushheader(th_enc_ctx *_enc, th_comment *_tc, ogg_packet *_op)
{
  const char **cm = NULL;
  uint8_t *p = NULL;
  size_t n = 0;
  int which, i;
  if (!_enc || !_op) return TH_EFAULT;
  if (_enc->hdr >= 3) return 0;
  which = _enc->hdr;
  if (which == 1 && _tc) {
    cm = (const char **)calloc((size_t)_tc->comments + 1, sizeof *cm);
    if (!cm) return TH_EFAULT;
    for (i = 0; i < _tc->comments; i++) cm[i] = _tc->user_comments[i];
  }
  i = cats_thenc_header(_enc->e, which, cm, &p, &n);
  free(cm);
  if (i) return TH_EFAULT;
  free(_enc->pkt);
  _enc->pkt = p;
  _op->packet = p;
  _op->bytes = (long)n;
  _op->b_o_s = which == 0;
  _op->e_o_s = 0;
  _op->granulepos = 0;
  _op->packetno = which;
  _enc->hdr++;
  return _enc->hdr;
}
API int th_encode_ycbcr_in(th_enc_ctx *_enc, th_ycbcr_buffer _ycbcr)
{
  const uint8_t *pl[3];
  int st[3], i, cw, chh;
  const cats_thdec_info *in;
  if (!_enc || !_ycbcr) return TH_EFAULT;
  if (_enc->pending || _enc->ended) return TH_EINVAL;
  in = &_enc->e->info;
  cw = in->pixel_fmt == 3 ? (int)in->frame_width : (int)(in->frame_width >> 1);
  chh = in->pixel_fmt == 0 ? (int)(in->frame_height >> 1) : (int)in->frame_height;
  if (_ycbcr[0].width != (int)in->frame_width || _ycbcr[0].height != (int)in->frame_height) return TH_EINVAL;
  for (i = 1; i < 3; i++)
    if (_ycbcr[i].width != cw || _ycbcr[i].height != chh) return TH_EINVAL;
  for (i = 0; i < 3; i++) {
    pl[i] = _ycbcr[i].data;
    st[i] = _ycbcr[i].stride;
    if (!pl[i]) return TH_EFAULT;
  }
  if (cats_thenc_frame(_enc->e, pl, st, &_enc->pending, &_enc->pending_n, &_enc->pending_gp)) return TH_EFAULT;
  return 0;
}
API int th_encode_packetout(th_enc_ctx *_enc, int _last, ogg_packet *_op)
{
  if (!_enc || !_op) return TH_EFAULT;
  if (!_enc->pending) return 0;
  free(_enc->pkt);
  _enc->pkt = _enc->pending;
  _enc->pending = NULL;
  _op->packet = _enc->pkt;
  _op->bytes = (long)_enc->pending_n;
  _op->b_o_s = 0;
  _op->e_o_s = _last ? 1 : 0;
  _op->granulepos = _enc->pending_gp;
  _op->packetno = 3 + (_enc->e->frame - 1);
  if (_last) _enc->ended = 1;
  return 1;
}
#include "theoraenc_tables.h"
