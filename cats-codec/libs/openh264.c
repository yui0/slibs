/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libopenh264.so.8 compatible API (WelsCreateDecoder / WelsCreateSVCEncoder and the
 * ISVCDecoder / ISVCEncoder objects) on top of cats_avc.h (decoder) and cats_h264.h (encoder).
 *
 * The C++ classes of the real library are plain abstract classes: an object is a pointer to a
 * vtable. This file builds exactly that layout (Itanium C++ ABI: offset-to-top, typeinfo, the
 * virtual functions in declaration order, then the complete and deleting destructors), so
 * existing C and C++ clients work without recompiling.
 */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cats_avc.h"
#include "wels/codec_api.h"
#include "wels/codec_ver.h"

#define EXPORT __attribute__((visibility("default")))

/* ------------------------------------------------------------------ decoder */
typedef struct frame_q {
  uint8_t *buf;
  int w, h, stride_y, stride_c;
  unsigned long long ts;
  struct frame_q *next;
} frame_q;

typedef struct {
  const void *vptr;
  cats_avc *avc;
  int inited;
  frame_q *head, *tail, *cur;
  int nq, have_sps, end_of_stream, out_of_memory;
} cdec;

static void frame_free(frame_q *f)
{
  if (f) {
    free(f->buf);
    free(f);
  }
}

static void dec_on_frame(void *user, const cats_avc_frame *f)
{
  cdec *d = (cdec *)user;
  frame_q *q = (frame_q *)calloc(1, sizeof *q);
  int cw, ch;
  if (!q) {
    d->out_of_memory = 1;
    return;
  }
  q->w = (int)f->width;
  q->h = (int)f->height;
  cw = (q->w + 1) / 2;
  ch = (q->h + 1) / 2;
  q->stride_y = q->w;
  q->stride_c = cw;
  q->buf = (uint8_t *)malloc((size_t)q->w * q->h + 2 * (size_t)cw * ch);
  if (!q->buf) {
    free(q);
    d->out_of_memory = 1;
    return;
  }
  for (int y = 0; y < q->h; y++) memcpy(q->buf + (size_t)y * q->w, f->plane[0] + (size_t)y * f->stride[0], (size_t)q->w);
  for (int p = 1; p < 3; p++)
    for (int y = 0; y < ch; y++)
      memcpy(q->buf + (size_t)q->w * q->h + (size_t)(p - 1) * cw * ch + (size_t)y * cw, f->plane[p] + (size_t)y * f->stride[p], (size_t)cw);
  q->ts = f->timestamp;
  if (d->tail) d->tail->next = q;
  else d->head = q;
  d->tail = q;
  d->nq++;
}

static long dec_uninit(ISVCDecoder *self);

static long dec_init(ISVCDecoder *self, const SDecodingParam *p)
{
  cdec *d = (cdec *)self;
  if (!p || p->bParseOnly) return cmInitParaError;
  dec_uninit(self);
  d->avc = cats_avc_new();
  if (!d->avc) return cmMallocMemeError;
  d->avc->use_vui_reorder = 1;
  d->inited = 1;
  return cmResultSuccess;
}

static void dec_clear(cdec *d)
{
  while (d->head) {
    frame_q *n = d->head->next;
    frame_free(d->head);
    d->head = n;
  }
  d->tail = NULL;
  d->nq = 0;
  frame_free(d->cur);
  d->cur = NULL;
}

static long dec_uninit(ISVCDecoder *self)
{
  cdec *d = (cdec *)self;
  dec_clear(d);
  cats_avc_free(d->avc);
  d->avc = NULL;
  d->inited = 0;
  d->have_sps = d->end_of_stream = d->out_of_memory = 0;
  return cmResultSuccess;
}

/* hand out the next queued frame (valid until the next call) */
static int dec_take(cdec *d, unsigned char **dst, SBufferInfo *info)
{
  frame_q *f = d->head;
  if (!f) return 0;
  d->head = f->next;
  if (!d->head) d->tail = NULL;
  d->nq--;
  frame_free(d->cur);
  d->cur = f;
  {
    int cw = (f->w + 1) / 2, ch = (f->h + 1) / 2;
    uint8_t *y = f->buf, *u = f->buf + (size_t)f->w * f->h, *v = u + (size_t)cw * ch;
    if (dst) {
      dst[0] = y;
      dst[1] = u;
      dst[2] = v;
    }
    if (info) {
      info->iBufferStatus = 1;
      info->uiOutYuvTimeStamp = f->ts;
      info->UsrData.sSystemBuffer.iWidth = f->w;
      info->UsrData.sSystemBuffer.iHeight = f->h;
      info->UsrData.sSystemBuffer.iFormat = videoFormatI420;
      info->UsrData.sSystemBuffer.iStride[0] = f->stride_y;
      info->UsrData.sSystemBuffer.iStride[1] = f->stride_c;
      info->pDst[0] = y;
      info->pDst[1] = u;
      info->pDst[2] = v;
    }
  }
  return 1;
}

static int has_sps(const unsigned char *p, int n)
{
  for (int i = 0; i + 3 < n; i++)
    if (p[i] == 0 && p[i + 1] == 0 && p[i + 2] == 1 && (p[i + 3] & 31) == 7) return 1;
  return 0;
}

static void dec_reset_output(unsigned char **dst, SBufferInfo *info)
{
  if (info) {
    info->iBufferStatus = 0;
    info->uiOutYuvTimeStamp = 0;
    memset(info->pDst, 0, sizeof info->pDst);
  }
  if (dst) dst[0] = dst[1] = dst[2] = NULL;
}

static DECODING_STATE dec_run(cdec *d, const unsigned char *src, int len, unsigned char **dst, SBufferInfo *info)
{
  dec_reset_output(dst, info);
  if (!d->inited) return dsInitialOptExpected;
  if (len < 0 || (!src && len > 0) || (!dst && !info)) return dsInvalidArgument;
  d->out_of_memory = 0;
  if (!len && d->end_of_stream) cats_avc_flush(d->avc, dec_on_frame, d);
  if (len > 0) {
    d->end_of_stream = 0;
    if (has_sps(src, len)) d->have_sps = 1;
    d->avc->input_timestamp = info ? info->uiInBsTimeStamp : 0;
    int rc = cats_avc_decode(d->avc, src, (size_t)len, 0, dec_on_frame, d);
    if (rc) {
      if (d->avc->have_pic) {
        d->avc->cur->used = 0;
        d->avc->cur = NULL;
        d->avc->have_pic = 0;
      }
      if (rc == CATS_ERR_NOMEM) return dsOutOfMemory;
      return d->have_sps ? dsBitstreamError : dsNoParamSets;
    }
    cats_avc__finish_pic(d->avc);
  }
  if (d->out_of_memory) return dsOutOfMemory;
  dec_take(d, dst, info);
  return dsErrorFree;
}

static DECODING_STATE dec_frame_nodelay(ISVCDecoder *self, const unsigned char *src, const int len, unsigned char **dst, SBufferInfo *info)
{
  return dec_run((cdec *)self, src, len, dst, info);
}

static DECODING_STATE dec_frame(ISVCDecoder *self, const unsigned char *src, const int len, unsigned char **dst, int *stride, int *w, int *h)
{
  SBufferInfo info;
  DECODING_STATE st;
  memset(&info, 0, sizeof info);
  st = dec_run((cdec *)self, src, len, dst, &info);
  if (info.iBufferStatus) {
    if (stride) {
      stride[0] = info.UsrData.sSystemBuffer.iStride[0];
      stride[1] = info.UsrData.sSystemBuffer.iStride[1];
    }
    if (w) *w = info.UsrData.sSystemBuffer.iWidth;
    if (h) *h = info.UsrData.sSystemBuffer.iHeight;
  } else {
    if (w) *w = 0;
    if (h) *h = 0;
  }
  return st;
}

static DECODING_STATE dec_flush(ISVCDecoder *self, unsigned char **dst, SBufferInfo *info)
{
  cdec *d = (cdec *)self;
  dec_reset_output(dst, info);
  if (!d->inited) return dsInitialOptExpected;
  if (!dst && !info) return dsInvalidArgument;
  d->out_of_memory = 0;
  if (!d->head) cats_avc_flush(d->avc, dec_on_frame, d);
  if (d->out_of_memory) return dsOutOfMemory;
  dec_take(d, dst, info);
  return dsErrorFree;
}

static DECODING_STATE dec_parser(ISVCDecoder *self, const unsigned char *src, const int len, SParserBsInfo *info)
{
  cdec *d = (cdec *)self;
  (void)src;
  (void)len;
  if (!d->inited) return dsInitialOptExpected;
  if (info) info->iNalNum = 0;
  return dsInvalidArgument;
}

static DECODING_STATE dec_frame_ex(ISVCDecoder *self, const unsigned char *src, const int len, unsigned char *dst, int dst_stride, int *dst_len, int *w,
                                   int *h, int *fmt)
{
  (void)self;
  (void)src;
  (void)len;
  (void)dst;
  (void)dst_stride;
  if (dst_len) *dst_len = 0;
  if (w) *w = 0;
  if (h) *h = 0;
  if (fmt) *fmt = 0;
  return dsInvalidArgument;
}

static long dec_set_option(ISVCDecoder *self, DECODER_OPTION id, void *opt)
{
  cdec *d = (cdec *)self;
  if (!opt) return cmInitParaError;
  if (id == DECODER_OPTION_END_OF_STREAM) {
    if (!d->inited) return cmInitExpected;
    d->end_of_stream = *(const int *)opt != 0;
    return cmResultSuccess;
  }
  if (id == DECODER_OPTION_NUM_OF_THREADS && *(const int *)opt == 0) return cmResultSuccess;
  if (id == DECODER_OPTION_ERROR_CON_IDC && *(const int *)opt == ERROR_CON_DISABLE) return cmResultSuccess;
  return cmInitParaError;
}

static long dec_get_option(ISVCDecoder *self, DECODER_OPTION id, void *opt)
{
  cdec *d = (cdec *)self;
  if (!opt) return cmInitParaError;
  switch (id) {
  case DECODER_OPTION_END_OF_STREAM: *(int *)opt = d->end_of_stream; break;
  case DECODER_OPTION_NUM_OF_THREADS: *(int *)opt = 0; break;
  case DECODER_OPTION_NUM_OF_FRAMES_REMAINING_IN_BUFFER:
    *(int *)opt = d->nq + (d->avc ? cats_avc__npending(d->avc) : 0);
    break;
  case DECODER_OPTION_ERROR_CON_IDC: *(int *)opt = ERROR_CON_DISABLE; break;
  case DECODER_OPTION_PROFILE: *(int *)opt = d->avc && d->avc->as ? (int)d->avc->as->profile : 0; break;
  case DECODER_OPTION_LEVEL: *(int *)opt = d->avc && d->avc->as ? (int)d->avc->as->level : 0; break;
  default: return cmInitParaError;
  }
  return cmResultSuccess;
}

static void dtor_noop(void *self) { (void)self; }

typedef struct {
  void *offset_to_top, *typeinfo;
  long (*Initialize)(ISVCDecoder *, const SDecodingParam *);
  long (*Uninitialize)(ISVCDecoder *);
  DECODING_STATE (*DecodeFrame)(ISVCDecoder *, const unsigned char *, const int, unsigned char **, int *, int *, int *);
  DECODING_STATE (*DecodeFrameNoDelay)(ISVCDecoder *, const unsigned char *, const int, unsigned char **, SBufferInfo *);
  DECODING_STATE (*DecodeFrame2)(ISVCDecoder *, const unsigned char *, const int, unsigned char **, SBufferInfo *);
  DECODING_STATE (*FlushFrame)(ISVCDecoder *, unsigned char **, SBufferInfo *);
  DECODING_STATE (*DecodeParser)(ISVCDecoder *, const unsigned char *, const int, SParserBsInfo *);
  DECODING_STATE (*DecodeFrameEx)(ISVCDecoder *, const unsigned char *, const int, unsigned char *, int, int *, int *, int *, int *);
  long (*SetOption)(ISVCDecoder *, DECODER_OPTION, void *);
  long (*GetOption)(ISVCDecoder *, DECODER_OPTION, void *);
  void (*dtor_complete)(void *);
  void (*dtor_deleting)(void *);
} dec_vtable;

static const dec_vtable dec_vt = {NULL, NULL, dec_init, dec_uninit, dec_frame, dec_frame_nodelay, dec_frame_nodelay, dec_flush, dec_parser,
                                  dec_frame_ex, dec_set_option, dec_get_option, dtor_noop, dtor_noop};

EXPORT long WelsCreateDecoder(ISVCDecoder **pp)
{
  cdec *d;
  if (!pp) return cmInitParaError;
  d = (cdec *)calloc(1, sizeof *d);
  if (!d) {
    *pp = NULL;
    return cmMallocMemeError;
  }
  d->vptr = &dec_vt.Initialize;
  *pp = (ISVCDecoder *)d;
  return cmResultSuccess;
}

EXPORT void WelsDestroyDecoder(ISVCDecoder *p)
{
  cdec *d = (cdec *)p;
  if (!d) return;
  dec_uninit(p);
  free(d);
}

EXPORT int WelsGetDecoderCapability(SDecoderCapability *c)
{
  if (!c) return cmInitParaError;
  memset(c, 0, sizeof *c);
  c->iProfileIdc = 100;
  c->iProfileIop = 0xe0;
  c->iLevelIdc = 51;
  c->iMaxMbps = 983040;
  c->iMaxFs = 36864;
  c->iMaxCpb = 240000;
  c->iMaxDpb = 184320;
  c->iMaxBr = 240000;
  c->bRedPicCap = 0;
  return cmResultSuccess;
}

EXPORT OpenH264Version WelsGetCodecVersion(void)
{
  OpenH264Version v = {OPENH264_MAJOR, OPENH264_MINOR, OPENH264_REVISION, 0};
  return v;
}

EXPORT void WelsGetCodecVersionEx(OpenH264Version *v)
{
  if (v) *v = WelsGetCodecVersion();
}

/* ------------------------------------------------------------------ encoder */
typedef struct {
  const void *vptr;
  SEncParamExt p;
  cats_h264_exact_stream_v1693 stream;
  int inited, qp;
  uint8_t *out;
  size_t out_n;
  int nal_len[64];
  int fmt;
} cenc;

static void enc_defaults(SEncParamExt *p)
{
  memset(p, 0, sizeof *p);
  p->iUsageType = CAMERA_VIDEO_REAL_TIME;
  p->iRCMode = RC_QUALITY_MODE;
  p->fMaxFrameRate = 30.0f;
  p->iTemporalLayerNum = 1;
  p->iSpatialLayerNum = 1;
  p->iComplexityMode = LOW_COMPLEXITY;
  p->uiIntraPeriod = 0;
  p->iNumRefFrame = -1;
  p->eSpsPpsIdStrategy = CONSTANT_ID;
  p->iPaddingFlag = 0;
  p->iEntropyCodingModeFlag = 0;
  p->bEnableFrameSkip = 1;
  p->iMaxBitrate = UNSPECIFIED_BIT_RATE;
  p->iMaxQp = 51;
  p->iMinQp = 0;
  p->iMultipleThreadIdc = 1;
  p->iLoopFilterAlphaC0Offset = 0;
  p->iLoopFilterBetaOffset = 0;
  p->bEnableAdaptiveQuant = 1;
  p->bEnableFrameCroppingFlag = 1;
  p->bEnableSceneChangeDetect = 1;
  p->iIdrBitrateRatio = 400;
  p->sSpatialLayers[0].fFrameRate = 30.0f;
  p->sSpatialLayers[0].uiProfileIdc = PRO_UNKNOWN;
  p->sSpatialLayers[0].uiLevelIdc = LEVEL_UNKNOWN;
  p->sSpatialLayers[0].iDLayerQp = 24;
}

static int enc_get_default(ISVCEncoder *self, SEncParamExt *p)
{
  (void)self;
  if (!p) return cmInitParaError;
  enc_defaults(p);
  return cmResultSuccess;
}

static unsigned enc_level(const cats_h264_exact_stream_v1693 *stream, unsigned bitrate)
{
  static const struct { unsigned id, fs, mbps, kbps; } levels[] = {
    {10, 99, 1485, 64}, {11, 396, 3000, 192}, {12, 396, 6000, 384},
    {13, 396, 11880, 768}, {20, 396, 11880, 2000}, {21, 792, 19800, 4000},
    {22, 1620, 20250, 4000}, {30, 1620, 40500, 10000}, {31, 3600, 108000, 14000},
    {32, 5120, 216000, 20000}, {40, 8192, 245760, 20000}, {41, 8192, 245760, 50000},
    {42, 8704, 522240, 50000}, {50, 22080, 589824, 135000},
    {51, 36864, 983040, 240000}, {52, 36864, 2073600, 240000}
  };
  unsigned fs = stream->mw * stream->mh;
  for (size_t i = 0; i < sizeof levels / sizeof levels[0]; i++) {
    unsigned max_kbps = levels[i].kbps * (stream->profile == PRO_HIGH ? 5 : 4) / 4;
    if (fs <= levels[i].fs && stream->mw * stream->mw <= 8 * levels[i].fs &&
        stream->mh * stream->mh <= 8 * levels[i].fs && bitrate <= max_kbps * 1000 &&
        (uint64_t)fs * stream->config.fps_num <= (uint64_t)levels[i].mbps * stream->config.fps_den)
      return levels[i].id;
  }
  return 0;
}

static int enc_init_ext(ISVCEncoder *self, const SEncParamExt *p)
{
  cenc *e = (cenc *)self;
  cats_h264_exact_config_v1693 config = {0};
  cats_h264_exact_stream_v1693 stream;
  unsigned profile, level, requested_level;
  if (!p || p->iPicWidth < 16 || p->iPicHeight < 16 || p->iPicWidth > 3840 ||
      p->iPicHeight > 2160 || (p->iPicWidth & 1) || (p->iPicHeight & 1) ||
      p->iSpatialLayerNum != 1 || p->iTemporalLayerNum != 1 ||
      !isfinite(p->fMaxFrameRate) || p->fMaxFrameRate < 1 || p->fMaxFrameRate > 60 ||
      p->iTargetBitrate < 0 || p->iMinQp < 0 || p->iMaxQp > 51 ||
      p->iMaxQp < p->iMinQp) return cmInitParaError;
  profile = p->sSpatialLayers[0].uiProfileIdc;
  if (profile == PRO_UNKNOWN) profile = p->iEntropyCodingModeFlag ? PRO_MAIN : PRO_BASELINE;
  if ((profile != PRO_BASELINE && profile != PRO_MAIN && profile != PRO_HIGH) ||
      (profile == PRO_BASELINE && p->iEntropyCodingModeFlag)) return cmInitParaError;
  config.width = (unsigned)p->iPicWidth;
  config.height = (unsigned)p->iPicHeight;
  config.chroma = 1;
  config.depth = 8;
  config.gop = 1; /* The codec uses flexible GOP scheduling after initialization. */
  config.radius = p->iComplexityMode == HIGH_COMPLEXITY ? 8 : 4;
  config.fps_den = 1000;
  config.fps_num = (uint32_t)(p->fMaxFrameRate * config.fps_den + 0.5f);
  if (cats_h264_lossy_init_v1695(&stream, &config)) return cmInitParaError;
  stream.profile = profile;
  level = enc_level(&stream, (unsigned)p->iTargetBitrate);
  requested_level = p->sSpatialLayers[0].uiLevelIdc;
  if (!level || (requested_level && (requested_level < level || requested_level > 52))) return cmInitParaError;
  stream.level = requested_level ? requested_level : level;
  stream.entropy_cabac = p->iEntropyCodingModeFlag != 0;
  stream.flexible_gop = 1;
  stream.config.gop = p->uiIntraPeriod ? p->uiIntraPeriod : UINT32_MAX;
  cats_h264_exact_destroy_v1693(&e->stream);
  e->stream = stream;
  e->p = *p;
  e->p.sSpatialLayers[0].uiProfileIdc = (EProfileIdc)profile;
  e->p.sSpatialLayers[0].uiLevelIdc = (ELevelIdc)stream.level;
  e->qp = p->sSpatialLayers[0].iDLayerQp > 0 ? p->sSpatialLayers[0].iDLayerQp : 26;
  if (e->qp < p->iMinQp) e->qp = p->iMinQp;
  if (e->qp > p->iMaxQp) e->qp = p->iMaxQp;
  e->inited = 1;
  e->fmt = videoFormatI420;
  return cmResultSuccess;
}

static int enc_init(ISVCEncoder *self, const SEncParamBase *b)
{
  SEncParamExt p;
  if (!b) return cmInitParaError;
  enc_defaults(&p);
  p.iUsageType = b->iUsageType;
  p.iPicWidth = b->iPicWidth;
  p.iPicHeight = b->iPicHeight;
  p.iTargetBitrate = b->iTargetBitrate;
  p.iRCMode = b->iRCMode;
  if (b->fMaxFrameRate > 0) p.fMaxFrameRate = b->fMaxFrameRate;
  p.sSpatialLayers[0].iVideoWidth = b->iPicWidth;
  p.sSpatialLayers[0].iVideoHeight = b->iPicHeight;
  p.sSpatialLayers[0].fFrameRate = p.fMaxFrameRate;
  p.sSpatialLayers[0].iSpatialBitrate = b->iTargetBitrate;
  return enc_init_ext(self, &p);
}

static int enc_uninit(ISVCEncoder *self)
{
  cenc *e = (cenc *)self;
  cats_h264_exact_destroy_v1693(&e->stream);
  free(e->out);
  e->out = NULL;
  e->out_n = 0;
  e->inited = 0;
  return cmResultSuccess;
}

/* split an Annex B buffer into NAL units (start code included) and fill the SFrameBSInfo layers */
static void fill_layers(cenc *e, SFrameBSInfo *bs, EVideoFrameType ftype)
{
  const uint8_t *b = e->out;
  size_t n = e->out_n, i = 0;
  int nals = 0, vcl_first = -1;
  size_t starts[64];
  while (i + 3 < n && nals < 63) {
    if (b[i] == 0 && b[i + 1] == 0 && (b[i + 2] == 1 || (b[i + 2] == 0 && b[i + 3] == 1))) {
      starts[nals++] = i;
      i += b[i + 2] == 1 ? 3 : 4;
    } else i++;
  }
  starts[nals] = n;
  for (int k = 0; k < nals; k++) {
    size_t s = starts[k], sc = b[s + 2] == 1 ? 3 : 4;
    int type = b[s + sc] & 31;
    e->nal_len[k] = (int)(starts[k + 1] - s);
    if ((type == 1 || type == 5) && vcl_first < 0) vcl_first = k;
  }
  bs->iLayerNum = 0;
  if (vcl_first != 0 && nals > 0) {
    SLayerBSInfo *l = &bs->sLayerInfo[bs->iLayerNum++];
    memset(l, 0, sizeof *l);
    l->uiLayerType = NON_VIDEO_CODING_LAYER;
    l->eFrameType = ftype;
    l->iNalCount = vcl_first < 0 ? nals : vcl_first;
    l->pNalLengthInByte = e->nal_len;
    l->pBsBuf = e->out;
  }
  if (vcl_first >= 0) {
    int first = vcl_first;
    SLayerBSInfo *l = &bs->sLayerInfo[bs->iLayerNum++];
    memset(l, 0, sizeof *l);
    l->uiLayerType = VIDEO_CODING_LAYER;
    l->eFrameType = ftype;
    l->iNalCount = nals - first;
    l->pNalLengthInByte = e->nal_len + first;
    l->pBsBuf = e->out + starts[first];
  }
  bs->eFrameType = ftype;
  bs->iFrameSizeInBytes = (int)n;
}

static void enc_adjust_qp(cenc *e, size_t bytes)
{
  if (e->p.iRCMode == RC_OFF_MODE || !e->p.iTargetBitrate) return;
  double budget = e->p.iTargetBitrate / 8.0 / e->p.fMaxFrameRate;
  if ((double)bytes > budget * 1.15) e->qp += (double)bytes > budget * 2 ? 3 : 1;
  else if ((double)bytes < budget * 0.7) e->qp--;
  if (e->qp < e->p.iMinQp) e->qp = e->p.iMinQp;
  if (e->qp > e->p.iMaxQp) e->qp = e->p.iMaxQp;
}

static int enc_encode_frame(ISVCEncoder *self, const SSourcePicture *pic, SFrameBSInfo *bs)
{
  cenc *e = (cenc *)self;
  if (!e->inited) return cmInitExpected;
  if (!pic || !bs || pic->iColorFormat != videoFormatI420 ||
      !pic->pData[0] || !pic->pData[1] || !pic->pData[2] ||
      pic->iPicWidth != e->p.iPicWidth || pic->iPicHeight != e->p.iPicHeight ||
      pic->iStride[0] < pic->iPicWidth || pic->iStride[1] < pic->iPicWidth / 2 ||
      pic->iStride[2] < pic->iPicWidth / 2)
    return cmInitParaError;
  memset(bs, 0, sizeof *bs);
  uint16_t *samples = (uint16_t *)malloc(e->stream.samples * sizeof *samples);
  if (!samples) return cmMallocMemeError;
  uint16_t *dst = samples;
  for (int p = 0; p < 3; p++) {
    int width = pic->iPicWidth >> (p != 0), height = pic->iPicHeight >> (p != 0);
    for (int y = 0; y < height; y++) {
      const uint8_t *row = pic->pData[p] + (size_t)y * pic->iStride[p];
      for (int x = 0; x < width; x++) *dst++ = row[x];
    }
  }
  uint8_t *out = NULL;
  cats_h264_exact_packet_v1693 packet;
  int rc;
  if (e->stream.entropy_cabac)
    rc = cats_h264_cabac_depth_push_v1717(&e->stream, samples, e->stream.samples, (unsigned)e->qp, &out, &packet, NULL, NULL);
  else
    rc = cats_h264_directional_push_v1697(&e->stream, samples, e->stream.samples, (unsigned)e->qp, &out, &packet, NULL, NULL);
  free(samples);
  if (rc) return cmUnknownReason;
  free(e->out);
  e->out = out;
  e->out_n = packet.bytes;
  fill_layers(e, bs, packet.idr ? videoFrameTypeIDR : videoFrameTypeP);
  bs->uiTimeStamp = pic->uiTimeStamp;
  enc_adjust_qp(e, packet.bytes);
  return cmResultSuccess;
}

static int enc_param_sets(ISVCEncoder *self, SFrameBSInfo *bs)
{
  cenc *e = (cenc *)self;
  size_t size = 0;
  if (!e->inited) return cmInitExpected;
  if (!bs) return cmInitParaError;
  uint8_t *out = (uint8_t *)malloc(256);
  if (!out) return cmMallocMemeError;
  if (cats_h264__headers1717(&e->stream, out, 256, &size, e->stream.entropy_cabac)) {
    free(out);
    return cmUnknownReason;
  }
  free(e->out);
  e->out = out;
  e->out_n = size;
  memset(bs, 0, sizeof *bs);
  fill_layers(e, bs, videoFrameTypeInvalid);
  return cmResultSuccess;
}

static int enc_force_intra(ISVCEncoder *self, bool idr, int layer)
{
  cenc *e = (cenc *)self;
  if (!e->inited) return cmInitExpected;
  if (layer > 0) return cmInitParaError;
  (void)idr; /* Use a random-access picture for external intra requests. */
  e->stream.force_idr = 1;
  return cmResultSuccess;
}

static int enc_set_option(ISVCEncoder *self, ENCODER_OPTION id, void *opt)
{
  cenc *e = (cenc *)self;
  if (!opt) return cmInitParaError;
  switch (id) {
  case ENCODER_OPTION_DATAFORMAT:
    if (*(const int *)opt != videoFormatI420) return cmInitParaError;
    e->fmt = videoFormatI420;
    break;
  case ENCODER_OPTION_IDR_INTERVAL:
    if (*(const int *)opt < 0) return cmInitParaError;
    e->p.uiIntraPeriod = (unsigned)*(const int *)opt;
    e->stream.config.gop = e->p.uiIntraPeriod ? e->p.uiIntraPeriod : UINT32_MAX;
    break;
  case ENCODER_OPTION_FRAME_RATE: {
    float rate = *(const float *)opt;
    if (!isfinite(rate) || rate < 1 || rate > 60) return cmInitParaError;
    e->p.fMaxFrameRate = rate;
    e->stream.config.fps_num = (uint32_t)(rate * e->stream.config.fps_den + 0.5f);
    e->stream.force_idr = 1;
    break;
  }
  case ENCODER_OPTION_BITRATE: {
    SBitrateInfo *b = (SBitrateInfo *)opt;
    e->p.iTargetBitrate = b->iBitrate;
    break;
  }
  case ENCODER_OPTION_RC_MODE: e->p.iRCMode = (RC_MODES) * (int *)opt; break;
  case ENCODER_OPTION_SVC_ENCODE_PARAM_EXT: return enc_init_ext(self, (const SEncParamExt *)opt);
  case ENCODER_OPTION_SVC_ENCODE_PARAM_BASE: return enc_init(self, (const SEncParamBase *)opt);
  default: break;
  }
  return cmResultSuccess;
}

static int enc_get_option(ISVCEncoder *self, ENCODER_OPTION id, void *opt)
{
  cenc *e = (cenc *)self;
  if (!opt) return cmInitParaError;
  switch (id) {
  case ENCODER_OPTION_DATAFORMAT: *(int *)opt = e->fmt; break;
  case ENCODER_OPTION_IDR_INTERVAL: *(int *)opt = (int)e->p.uiIntraPeriod; break;
  case ENCODER_OPTION_FRAME_RATE: *(float *)opt = e->p.fMaxFrameRate; break;
  case ENCODER_OPTION_SVC_ENCODE_PARAM_EXT: *(SEncParamExt *)opt = e->p; break;
  case ENCODER_OPTION_SVC_ENCODE_PARAM_BASE: {
    SEncParamBase *b = (SEncParamBase *)opt;
    b->iUsageType = e->p.iUsageType;
    b->iPicWidth = e->p.iPicWidth;
    b->iPicHeight = e->p.iPicHeight;
    b->iTargetBitrate = e->p.iTargetBitrate;
    b->iRCMode = e->p.iRCMode;
    b->fMaxFrameRate = e->p.fMaxFrameRate;
    break;
  }
  default: break;
  }
  return cmResultSuccess;
}

typedef struct {
  void *offset_to_top, *typeinfo;
  int (*Initialize)(ISVCEncoder *, const SEncParamBase *);
  int (*InitializeExt)(ISVCEncoder *, const SEncParamExt *);
  int (*GetDefaultParams)(ISVCEncoder *, SEncParamExt *);
  int (*Uninitialize)(ISVCEncoder *);
  int (*EncodeFrame)(ISVCEncoder *, const SSourcePicture *, SFrameBSInfo *);
  int (*EncodeParameterSets)(ISVCEncoder *, SFrameBSInfo *);
  int (*ForceIntraFrame)(ISVCEncoder *, bool, int);
  int (*SetOption)(ISVCEncoder *, ENCODER_OPTION, void *);
  int (*GetOption)(ISVCEncoder *, ENCODER_OPTION, void *);
  void (*dtor_complete)(void *);
  void (*dtor_deleting)(void *);
} enc_vtable;

static const enc_vtable enc_vt = {NULL, NULL, enc_init, enc_init_ext, enc_get_default, enc_uninit, enc_encode_frame, enc_param_sets,
                                  enc_force_intra, enc_set_option, enc_get_option, dtor_noop, dtor_noop};

EXPORT int WelsCreateSVCEncoder(ISVCEncoder **pp)
{
  cenc *e;
  if (!pp) return cmInitParaError;
  e = (cenc *)calloc(1, sizeof *e);
  if (!e) {
    *pp = NULL;
    return cmMallocMemeError;
  }
  e->vptr = &enc_vt.Initialize;
  enc_defaults(&e->p);
  *pp = (ISVCEncoder *)e;
  return cmResultSuccess;
}

EXPORT void WelsDestroySVCEncoder(ISVCEncoder *p)
{
  cenc *e = (cenc *)p;
  if (!e) return;
  enc_uninit(p);
  free(e);
}
