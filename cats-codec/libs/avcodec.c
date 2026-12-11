/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libavcodec-compatible subset (send/receive model) over the cats_*.h common API.
 * Images and audio; whole-stream semantics (see libavcodec/avcodec.h).
 *
 * Basic usage:
 *	cc -c libs/avcodec.c -Ilibs/include -Iinclude     // or: make -C libs
 *	cc app.c libs/libavcodec.a libs/libavutil.a -Ilibs/include -lm
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "packet_codec.h"
#include "libavcodec/avcodec.h"

typedef struct {
  AVCodec pub;                 /* first member: AVCodec* <-> CatsCodec* */
  const char *exts;
  int (*idec)(const uint8_t *, size_t, cats_image *);
  int (*ienc)(const cats_image *, const cats_options *, uint8_t **, size_t *);
  int (*adec)(const uint8_t *, size_t, cats_audio *);
  int (*aenc)(const cats_audio *, const cats_options *, uint8_t **, size_t *);
  int can_dec, can_enc;
} CatsCodec;

#define IMG(n, id, ln, e) {{#n, ln, AVMEDIA_TYPE_VIDEO, id, 0}, e, cats_shared_##n##_decode, cats_shared_##n##_encode, NULL, NULL, 0, 0}
#define AUD(n, id, ln, e) {{#n, ln, AVMEDIA_TYPE_AUDIO, id, 0}, e, NULL, NULL, cats_shared_##n##_decode, cats_shared_##n##_encode, 0, 0}
static CatsCodec CODECS[] = {
  IMG(png, AV_CODEC_ID_PNG, "PNG", "png"),
  IMG(jpeg, AV_CODEC_ID_MJPEG, "JPEG", "jpg,jpeg"),
  IMG(gif, AV_CODEC_ID_GIF, "GIF", "gif"),
  IMG(bmp, AV_CODEC_ID_BMP, "BMP", "bmp"),
  IMG(tga, AV_CODEC_ID_TARGA, "Truevision Targa", "tga"),
  IMG(dng, AV_CODEC_ID_DNG, "Digital Negative", "dng"),
  IMG(tiff, AV_CODEC_ID_TIFF, "TIFF", "tif,tiff"),
  IMG(pnm, AV_CODEC_ID_PPM, "PNM (PPM/PGM)", "ppm,pnm,pgm"),
  IMG(qoi, AV_CODEC_ID_QOI, "QOI", "qoi"),
  IMG(webp, AV_CODEC_ID_WEBP, "WebP", "webp"),
  IMG(jxl, AV_CODEC_ID_JPEGXL, "JPEG XL", "jxl"),
  IMG(dds, AV_CODEC_ID_DDS, "DirectDraw Surface", "dds"),
  AUD(wav, AV_CODEC_ID_PCM_S16LE, "WAV", "wav"),
  AUD(caf, AV_CODEC_ID_PCM_S16BE, "Core Audio Format", "caf"),
  AUD(flac, AV_CODEC_ID_FLAC, "FLAC", "flac"),
  AUD(alac, AV_CODEC_ID_ALAC, "Apple Lossless (M4A)", "m4a"),
  AUD(wavpack, AV_CODEC_ID_WAVPACK, "WavPack", "wv"),
  AUD(tta, AV_CODEC_ID_TTA, "TTA", "tta"),
  AUD(aac, AV_CODEC_ID_AAC, "AAC (ADTS or M4A input)", "aac"),
  AUD(ac3, AV_CODEC_ID_AC3, "Dolby Digital", "ac3"),
  AUD(eac3, AV_CODEC_ID_EAC3, "Dolby Digital Plus", "eac3,ec3"),
  AUD(wma, AV_CODEC_ID_WMAV2, "WMA Standard", "wma"),
  AUD(mp3, AV_CODEC_ID_MP3, "MPEG audio layer 3", "mp3"),
  AUD(vorbis, AV_CODEC_ID_VORBIS, "Vorbis (Ogg)", "ogg,oga"),
  AUD(qoa, AV_CODEC_ID_QOA, "QOA", "qoa"),
  {{"h264", "H.264 / AVC", AVMEDIA_TYPE_VIDEO, AV_CODEC_ID_H264, AV_CODEC_CAP_DELAY},
   "h264", NULL, NULL, NULL, NULL, 1, 0},
  {{"av1", "AV1", AVMEDIA_TYPE_VIDEO, AV_CODEC_ID_AV1, AV_CODEC_CAP_DELAY},
   "av1,obu", NULL, NULL, NULL, NULL, 1, 0},
  IMG(jpeg2000, AV_CODEC_ID_JPEG2000, "JPEG 2000", "jp2,j2k,j2c,jpc"),
  IMG(hevc, AV_CODEC_ID_HEVC, "H.265 / HEVC intra", "hevc,h265"),
  IMG(heic, AV_CODEC_ID_HEIC, "HEVC Image File", "heic,heif"),
};
#define NCODEC ((int)(sizeof CODECS / sizeof CODECS[0]))
static const char *const NAMES[] = {"png", "mjpeg", "gif", "bmp", "targa", "dng", "tiff", "ppm", "qoi", "webp", "jpegxl", "dds",
                                    "pcm_s16le", "pcm_s16be", "flac", "alac", "wavpack", "tta", "aac", "ac3", "eac3", "wmav2", "mp3", "vorbis", "qoa", "h264", "av1", "jpeg2000", "hevc", "heic"
                                   };
/* one AVCodec object per direction, like ffmpeg: find_decoder and find_encoder return different objects */
typedef struct {
  AVCodec pub;                 /* first member */
  const CatsCodec *e;
  int enc;
} View;
static View VDEC[sizeof CODECS / sizeof CODECS[0]], VENC[sizeof CODECS / sizeof CODECS[0]];
static int caps_ready;

static void init_caps(void)
{
  int k;
  if (caps_ready) {
    return;
  }
  for (k = 0; k < NCODEC; k++) {
    CatsCodec *c = &CODECS[k];
    cats_image im;
    cats_audio au;
    uint8_t *o = NULL;
    size_t on = 0;
    /* a missing function answers CATS_ERR_UNSUPPORTED even for empty input */
    if (c->idec || c->adec)
      c->can_dec = (c->idec ? c->idec(NULL, 0, &im) : c->adec(NULL, 0, &au)) != CATS_ERR_UNSUPPORTED;
    if (c->ienc || c->aenc)
      c->can_enc = (c->ienc ? c->ienc(NULL, NULL, &o, &on) : c->aenc(NULL, NULL, &o, &on)) != CATS_ERR_UNSUPPORTED;
    c->pub.name = NAMES[k];
    VDEC[k].pub = VENC[k].pub = c->pub;
    VDEC[k].e = VENC[k].e = c;
    VENC[k].enc = 1;
  }
  caps_ready = 1;
}
static const AVCodec *find(enum AVCodecID id, const char *name, int enc)
{
  int k;
  init_caps();
  if (name && !strcmp(name, "libopenjpeg"))
    name = "jpeg2000";
  for (k = 0; k < NCODEC; k++) {
    const CatsCodec *c = &CODECS[k];
    if ((name ? !strcmp(c->pub.name, name) : c->pub.id == id) && (enc ? c->can_enc : c->can_dec)) {
      return enc ? &VENC[k].pub : &VDEC[k].pub;
    }
  }
  return NULL;
}
const AVCodec *avcodec_find_decoder(enum AVCodecID id)
{
  return find(id, NULL, 0);
}
const AVCodec *avcodec_find_encoder(enum AVCodecID id)
{
  return find(id, NULL, 1);
}
const AVCodec *avcodec_find_decoder_by_name(const char *n)
{
  return n ? find(AV_CODEC_ID_NONE, n, 0) : NULL;
}
const AVCodec *avcodec_find_encoder_by_name(const char *n)
{
  if (n && !strcmp(n, "libmp3lame")) {
    n = "mp3";
  } else if (n && !strcmp(n, "libvorbis")) {
    n = "vorbis";
  }
  return n ? find(AV_CODEC_ID_NONE, n, 1) : NULL;
}
/* iterates every decoder, then every encoder */
const AVCodec *av_codec_iterate(void **opaque)
{
  size_t i = (size_t)(uintptr_t) * opaque;
  init_caps();
  while (i < (size_t)NCODEC * 2) {
    size_t k = i % (size_t)NCODEC;
    int enc = i >= (size_t)NCODEC;
    i++;
    if (enc ? CODECS[k].can_enc : CODECS[k].can_dec) {
      *opaque = (void *)(uintptr_t)i;
      return enc ? &VENC[k].pub : &VDEC[k].pub;
    }
  }
  *opaque = (void *)(uintptr_t)i;
  return NULL;
}
int av_codec_is_encoder(const AVCodec *c)
{
  return c && ((const View *)c)->enc;
}
int av_codec_is_decoder(const AVCodec *c)
{
  return c && !((const View *)c)->enc;
}
const char *avcodec_get_name(enum AVCodecID id)
{
  int k;
  init_caps();
  for (k = 0; k < NCODEC; k++) {
    if (CODECS[k].pub.id == id) {
      return CODECS[k].pub.name;
    }
  }
  return "unknown_codec";
}

/* ---- context ---- */
typedef struct {
  int64_t pts;
  unsigned order;
  int key;
} PictureStamp;

typedef struct {
  const CatsCodec *c;
  int enc, eof;
  /* decoder: result waiting for receive_frame */
  int have_img, have_aud;
  int64_t audio_pts, hevc_pts;
  cats_image img;
  cats_audio aud;
  cats_video video;
  CatsAvcPacketDecoder *avc;
  struct cats_aac_decoder *aac;
  struct cats_av1_decoder *av1;
  PictureStamp *pictures;
  size_t picture_count, picture_capacity, picture_index;
  /* encoder: packet waiting for receive_packet, collected audio */
  uint8_t *pkt;
  size_t pktn;
  int32_t *acc;
  size_t acc_frames, acc_cap;
  int acc_bits, acc_ch, acc_rate;
} State;

AVCodecContext *avcodec_alloc_context3(const AVCodec *codec)
{
  AVCodecContext *x = (AVCodecContext *)calloc(1, sizeof *x);
  if (!x) {
    return NULL;
  }
  x->pix_fmt = AV_PIX_FMT_NONE;
  x->sample_fmt = AV_SAMPLE_FMT_NONE;
  x->time_base.num = 0;
  x->time_base.den = 1;
  if (codec) {
    x->codec = codec;
    x->codec_type = codec->type;
    x->codec_id = codec->id;
  }
  return x;
}
static void state_reset(State *s)
{
  cats_image_free(&s->img);
  cats_audio_free(&s->aud);
  s->have_img = s->have_aud = 0;
  cats_video_free(&s->video);
  cats_packet_avc_reset(s->avc);
  cats_packet_aac_close(s->aac);
  s->aac = NULL;
  cats_packet_av1_close(s->av1);
  s->av1 = NULL;
  s->picture_count = s->picture_index = 0;
  free(s->pkt);
  s->pkt = NULL;
  s->pktn = 0;
  free(s->acc);
  s->acc = NULL;
  s->acc_frames = s->acc_cap = 0;
  s->eof = 0;
}
int avcodec_close(AVCodecContext *x)
{
  if (x && x->priv_data) {
    State *s = x->priv_data;
    state_reset(s);
    cats_packet_avc_close(s->avc);
    av_free(s->pictures);
    free(x->priv_data);
    x->priv_data = NULL;
  }
  return 0;
}
void avcodec_free_context(AVCodecContext **x)
{
  if (!x || !*x) {
    return;
  }
  avcodec_close(*x);
  av_free((*x)->extradata);
  free(*x);
  *x = NULL;
}
int avcodec_open2(AVCodecContext *x, const AVCodec *codec, AVDictionary **opts)
{
  State *s;
  const View *v;
  (void)opts;
  if (!x) {
    return AVERROR(EINVAL);
  }
  if (!codec) {
    codec = x->codec;
  }
  if (!codec) {
    return AVERROR(EINVAL);
  }
  v = (const View *)codec;
  x->codec = codec;
  x->codec_type = codec->type;
  x->codec_id = codec->id;
  s = (State *)calloc(1, sizeof *s);
  if (!s) {
    return AVERROR(ENOMEM);
  }
  s->c = v->e;
  s->enc = v->enc;
  if (s->enc) {
    int ok = codec->type == AVMEDIA_TYPE_VIDEO ? x->width > 0 && x->height > 0 && x->pix_fmt != AV_PIX_FMT_NONE
             : x->sample_rate > 0 && x->channels > 0 && x->sample_fmt != AV_SAMPLE_FMT_NONE;
    if (!ok) {
      free(s);
      return AVERROR(EINVAL);
    }
  }
  if (x->priv_data) {
    avcodec_close(x);
  }
  x->priv_data = s;
  return 0;
}
static int copy_extradata(uint8_t **target, const uint8_t *data, int size)
{
  uint8_t *copy = NULL;
  if (size < 0 || (size && !data))
    return AVERROR(EINVAL);
  if (size) {
    copy = av_mallocz((size_t)size + AV_INPUT_BUFFER_PADDING_SIZE);
    if (!copy)
      return AVERROR(ENOMEM);
    memcpy(copy, data, (size_t)size);
  }
  *target = copy;
  return 0;
}

AVCodecParameters *avcodec_parameters_alloc(void)
{
  AVCodecParameters *par = av_mallocz(sizeof(*par));
  if (par) {
    par->codec_type = AVMEDIA_TYPE_UNKNOWN;
    par->format = -1;
  }
  return par;
}

void avcodec_parameters_free(AVCodecParameters **par)
{
  if (par && *par) {
    av_free((*par)->extradata);
    av_freep(par);
  }
}

int avcodec_parameters_copy(AVCodecParameters *dst, const AVCodecParameters *src)
{
  uint8_t *extradata;
  if (!dst || !src)
    return AVERROR(EINVAL);
  if (dst == src)
    return 0;
  int ret = copy_extradata(&extradata, src->extradata, src->extradata_size);
  if (ret < 0)
    return ret;
  av_free(dst->extradata);
  *dst = *src;
  dst->extradata = extradata;
  return 0;
}

int avcodec_parameters_to_context(AVCodecContext *x, const AVCodecParameters *p)
{
  if (!x || !p) {
    return AVERROR(EINVAL);
  }
  uint8_t *extradata;
  int ret = copy_extradata(&extradata, p->extradata, p->extradata_size);
  if (ret < 0)
    return ret;
  av_free(x->extradata);
  x->extradata = extradata;
  x->extradata_size = p->extradata_size;
  x->codec_type = p->codec_type;
  x->codec_id = p->codec_id;
  x->bit_rate = p->bit_rate;
  if (p->codec_type == AVMEDIA_TYPE_VIDEO) {
    x->width = p->width;
    x->height = p->height;
    x->pix_fmt = (enum AVPixelFormat)p->format;
  } else {
    x->sample_rate = p->sample_rate;
    x->channels = p->channels;
    x->sample_fmt = (enum AVSampleFormat)p->format;
  }
  return 0;
}
int avcodec_parameters_from_context(AVCodecParameters *p, const AVCodecContext *x)
{
  if (!x || !p) {
    return AVERROR(EINVAL);
  }
  uint8_t *extradata;
  int ret = copy_extradata(&extradata, x->extradata, x->extradata_size);
  if (ret < 0)
    return ret;
  av_free(p->extradata);
  memset(p, 0, sizeof *p);
  p->extradata = extradata;
  p->extradata_size = x->extradata_size;
  p->codec_type = x->codec_type;
  p->codec_id = x->codec_id;
  p->bit_rate = x->bit_rate;
  if (x->codec_type == AVMEDIA_TYPE_VIDEO) {
    p->width = x->width;
    p->height = x->height;
    p->format = x->pix_fmt;
  } else {
    p->sample_rate = x->sample_rate;
    p->channels = x->channels;
    p->format = x->sample_fmt;
  }
  return 0;
}
void avcodec_flush_buffers(AVCodecContext *x)
{
  if (x && x->priv_data) {
    state_reset((State *)x->priv_data);
  }
}

static int map_err(int rc)
{
  switch (rc) {
  case CATS_OK:
    return 0;
  case CATS_ERR_ARG:
    return AVERROR(EINVAL);
  case CATS_ERR_NOMEM:
    return AVERROR(ENOMEM);
  case CATS_ERR_UNSUPPORTED:
    return AVERROR_PATCHWELCOME;
  default:
    return AVERROR_INVALIDDATA;
  }
}

/* ---- decoding ---- */
static int receive_raw_pcm(State *state, const AVCodecContext *ctx, const AVPacket *pkt)
{
  cats_audio *audio = &state->aud;
  size_t count = (size_t)pkt->size / 2;
  int little = ctx->codec_id == AV_CODEC_ID_PCM_S16LE;
  if ((!little && ctx->codec_id != AV_CODEC_ID_PCM_S16BE) ||
      ctx->sample_rate <= 0 || ctx->channels <= 0 || ctx->channels > 64 ||
      (pkt->size & 1) || (count % (unsigned)ctx->channels))
    return AVERROR_INVALIDDATA;
  if (count > SIZE_MAX / sizeof(*audio->pcm))
    return AVERROR(ENOMEM);
  audio->pcm = av_malloc(count * sizeof(*audio->pcm));
  if (!audio->pcm)
    return AVERROR(ENOMEM);
  audio->frames = count / ctx->channels;
  audio->channels = (unsigned)ctx->channels;
  audio->sample_rate = (unsigned)ctx->sample_rate;
  audio->bits = 16;
  for (size_t i = 0; i < count; i++) {
    const uint8_t *sample = pkt->data + 2 * i;
    int value = little ? sample[0] | (sample[1] << 8) : sample[1] | (sample[0] << 8);
    audio->pcm[i] = value < 32768 ? value : value - 65536;
  }
  state->audio_pts = pkt->pts;
  state->have_aud = 1;
  return 0;
}

static int send_aac_access_unit(AVCodecContext *x, State *s, const AVPacket *pkt)
{
  if (!s->aac) {
    int ret = cats_packet_aac_open(&s->aac, x->extradata, (size_t)x->extradata_size,
                                   &x->sample_rate, &x->channels);
    if (ret)
      return map_err(ret);
  }
  int ret = cats_packet_aac_decode(s->aac, pkt->data, (size_t)pkt->size, &s->aud);
  if (ret)
    return map_err(ret);
  s->audio_pts = pkt->pts;
  s->have_aud = 1;
  x->sample_fmt = AV_SAMPLE_FMT_S16;
  return 0;
}

/* Stamps of the packets inside the decoder, ascending by pts: pictures leave the decoder in display
 * order, so the oldest stamp belongs to the next picture. */
static int add_avc_stamp(State *s, const AVPacket *pkt)
{
  if (s->picture_count == s->picture_capacity) {
    size_t capacity = s->picture_capacity ? s->picture_capacity * 2 : 64;
    PictureStamp *pictures = av_realloc(s->pictures, capacity * sizeof(*pictures));
    if (!pictures)
      return AVERROR(ENOMEM);
    s->pictures = pictures;
    s->picture_capacity = capacity;
  }
  size_t at = s->picture_count;
  while (at && s->pictures[at - 1].pts > pkt->pts)
    at--;
  memmove(s->pictures + at + 1, s->pictures + at, (s->picture_count - at) * sizeof(*s->pictures));
  s->pictures[at] = (PictureStamp){pkt->pts, 0, !!(pkt->flags & AV_PKT_FLAG_KEY)};
  s->picture_count++;
  return 0;
}

static int send_avc_access_unit(AVCodecContext *x, State *s, const AVPacket *pkt)
{
  if (!s->avc) {
    int ret = cats_packet_avc_open(&s->avc, x->extradata, (size_t)x->extradata_size);
    if (ret)
      return map_err(ret);
  }
  if (cats_packet_avc_pending(s->avc) > 32)
    return AVERROR(EAGAIN);
  int ret = cats_packet_avc_send(s->avc, pkt->data, (size_t)pkt->size);
  /* A damaged slice still leaves a picture behind; only stop on resource errors. */
  if (ret == CATS_ERR_NOMEM || ret == CATS_ERR_UNSUPPORTED)
    return map_err(ret);
  ret = add_avc_stamp(s, pkt);
  if (ret < 0)
    return ret;
  unsigned w, h;
  cats_packet_avc_dimensions(s->avc, &w, &h);
  if (w) {
    x->width = (int)w;
    x->height = (int)h;
    x->pix_fmt = AV_PIX_FMT_RGBA;
  }
  return 0;
}

static int receive_avc_frame(State *s, AVFrame *f)
{
  unsigned w, h;
  int ret;
  cats_packet_avc_dimensions(s->avc, &w, &h);
  av_frame_unref(f);
  f->format = AV_PIX_FMT_RGBA;
  f->width = (int)w;
  f->height = (int)h;
  ret = av_frame_get_buffer(f, 0);
  if (ret < 0)
    return ret;
  if ((size_t)f->linesize[0] == (size_t)w * 4) {
    ret = cats_packet_avc_take(s->avc, f->data[0], &w, &h);
  } else {
    uint8_t *tmp = malloc((size_t)w * h * 4);
    if (!tmp)
      return AVERROR(ENOMEM);
    ret = cats_packet_avc_take(s->avc, tmp, &w, &h);
    for (unsigned y = 0; !ret && y < h; y++)
      memcpy(f->data[0] + (size_t)y * f->linesize[0], tmp + (size_t)y * w * 4, (size_t)w * 4);
    free(tmp);
  }
  if (ret)
    return map_err(ret);
  if (s->picture_count) {
    PictureStamp stamp = s->pictures[0];
    memmove(s->pictures, s->pictures + 1, --s->picture_count * sizeof(*s->pictures));
    f->pts = stamp.pts;
    f->key_frame = stamp.key;
  } else {
    f->pts = AV_NOPTS_VALUE;
  }
  return 0;
}

int avcodec_send_packet(AVCodecContext *x, const AVPacket *pkt)
{
  State *s;
  int rc;
  if (!x || !(s = (State *)x->priv_data) || s->enc) {
    return AVERROR(EINVAL);
  }
  if (s->eof)
    return AVERROR_EOF;
  if (pkt && (s->have_img || s->have_aud))
    return AVERROR(EAGAIN);
  if (!pkt) {
    if (s->avc) {
      rc = cats_packet_avc_flush(s->avc);
      if (rc == CATS_ERR_NOMEM || rc == CATS_ERR_UNSUPPORTED)
        return map_err(rc);
    }
    s->eof = 1;
    return 0;
  }
  if (!pkt->data || pkt->size <= 0) {
    return AVERROR_INVALIDDATA;
  }
  if (pkt->flags & AV_PKT_FLAG_CATS_RAW_PCM)
    return receive_raw_pcm(s, x, pkt);
  if (x->codec_id == AV_CODEC_ID_H264)
    return x->extradata_size > 0 ? send_avc_access_unit(x, s, pkt) : AVERROR_PATCHWELCOME;
  if (x->codec_id == AV_CODEC_ID_AV1) {
    if (!s->av1) {
      rc = cats_packet_av1_open(&s->av1, x->extradata, x->extradata_size > 0 ? (size_t)x->extradata_size : 0);
      if (rc) return map_err(rc);
    }
    rc = cats_packet_av1_decode(s->av1, pkt->data, (size_t)pkt->size, &s->img);
    if (rc == 1) return 0;
    if (rc == CATS_OK) {
      s->have_img = 1;
      x->width = (int)s->img.width;
      x->height = (int)s->img.height;
      x->pix_fmt = AV_PIX_FMT_RGBA;
    }
    return map_err(rc);
  }
  if (x->codec_id == AV_CODEC_ID_AAC && x->extradata_size > 0)
    return send_aac_access_unit(x, s, pkt);
  if (s->c->idec) {
    if (x->codec_id == AV_CODEC_ID_HEVC && x->extradata_size > 0)
      rc = cats_packet_hevc_decode(x->extradata, (size_t)x->extradata_size, pkt->data, (size_t)pkt->size, &s->img);
    else
      rc = s->c->idec(pkt->data, (size_t)pkt->size, &s->img);
    if (!rc && x->codec_id == AV_CODEC_ID_HEVC)
      s->hevc_pts = pkt->pts;
    if (rc == CATS_OK) {
      s->have_img = 1;
      x->width = (int)s->img.width;
      x->height = (int)s->img.height;
      x->pix_fmt = AV_PIX_FMT_RGBA;
    }
  } else {
    rc = s->c->adec(pkt->data, (size_t)pkt->size, &s->aud);
    if (rc == CATS_OK) {
      s->have_aud = 1;
      s->audio_pts = 0;
      x->sample_rate = (int)s->aud.sample_rate;
      x->channels = (int)s->aud.channels;
      x->sample_fmt = s->aud.bits <= 16 ? AV_SAMPLE_FMT_S16 : AV_SAMPLE_FMT_S32;
    }
  }
  return map_err(rc);
}
int avcodec_receive_frame(AVCodecContext *x, AVFrame *f)
{
  State *s;
  int rc;
  if (!x || !f || !(s = (State *)x->priv_data) || s->enc) {
    return AVERROR(EINVAL);
  }
  if (s->avc && cats_packet_avc_pending(s->avc))
    return receive_avc_frame(s, f);
  if (s->have_img) {
    av_frame_unref(f);
    f->format = AV_PIX_FMT_RGBA;
    f->width = (int)s->img.width;
    f->height = (int)s->img.height;
    rc = av_frame_get_buffer(f, 0);
    if (rc < 0) {
      return rc;
    }
    memcpy(f->data[0], s->img.rgba, (size_t)f->linesize[0] * f->height);
    f->pts = x->codec_id == AV_CODEC_ID_HEVC ? s->hevc_pts : 0;
    f->key_frame = 1;
    cats_image_free(&s->img);
    s->have_img = 0;
    return 0;
  }
  if (s->have_aud) {
    size_t i, n = (size_t)s->aud.frames * s->aud.channels;
    int bits = (int)s->aud.bits, wide = bits > 16;
    av_frame_unref(f);
    f->format = wide ? AV_SAMPLE_FMT_S32 : AV_SAMPLE_FMT_S16;
    f->nb_samples = (int)s->aud.frames;
    f->channels = (int)s->aud.channels;
    f->sample_rate = (int)s->aud.sample_rate;
    rc = av_frame_get_buffer(f, 0);
    if (rc < 0) {
      return rc;
    }
    /* left-justify to full scale so the sample values are comparable across sources */
    if (wide) {
      for (i = 0; i < n; i++) {
        ((int32_t *)f->data[0])[i] = (int32_t)((uint32_t)s->aud.pcm[i] << (32 - bits));
      }
    } else {
      for (i = 0; i < n; i++) {
        ((int16_t *)f->data[0])[i] = (int16_t)(s->aud.pcm[i] * (1 << (16 - bits)));
      }
    }
    f->pts = s->audio_pts;
    f->key_frame = 1;
    cats_audio_free(&s->aud);
    s->have_aud = 0;
    return 0;
  }
  return s->eof ? AVERROR_EOF : AVERROR(EAGAIN);
}

/* ---- encoding ---- */
static int to_image(const AVCodecContext *x, const AVFrame *f, cats_image *im)
{
  int w = f->width > 0 ? f->width : x->width, h = f->height > 0 ? f->height : x->height;
  enum AVPixelFormat pf = f->format >= 0 ? (enum AVPixelFormat)f->format : x->pix_fmt;
  int bpp = av_pix_fmt_bytes_per_pixel(pf), ls = f->linesize[0] ? f->linesize[0] : w * bpp, xx, yy;
  if (!f->data[0] || w <= 0 || h <= 0 || !bpp) {
    return AVERROR(EINVAL);
  }
  im->width = (uint32_t)w;
  im->height = (uint32_t)h;
  im->rgba = (uint8_t *)malloc((size_t)w * h * 4 + 4);
  if (!im->rgba) {
    return AVERROR(ENOMEM);
  }
  for (yy = 0; yy < h; yy++) {
    const uint8_t *r = f->data[0] + (size_t)yy * ls;
    uint8_t *d = im->rgba + (size_t)yy * w * 4;
    for (xx = 0; xx < w; xx++, r += bpp, d += 4) {
      switch (pf) {
      case AV_PIX_FMT_RGBA:
        d[0] = r[0];
        d[1] = r[1];
        d[2] = r[2];
        d[3] = r[3];
        break;
      case AV_PIX_FMT_BGRA:
        d[0] = r[2];
        d[1] = r[1];
        d[2] = r[0];
        d[3] = r[3];
        break;
      case AV_PIX_FMT_RGB24:
        d[0] = r[0];
        d[1] = r[1];
        d[2] = r[2];
        d[3] = 255;
        break;
      case AV_PIX_FMT_BGR24:
        d[0] = r[2];
        d[1] = r[1];
        d[2] = r[0];
        d[3] = 255;
        break;
      default:
        d[0] = d[1] = d[2] = r[0];
        d[3] = 255;
        break;
      }
    }
  }
  return 0;
}
static int acc_append(State *s, const AVCodecContext *x, const AVFrame *f)
{
  size_t n = (size_t)f->nb_samples * x->channels, i;
  const uint8_t *p = f->data[0];
  if (!p || f->nb_samples <= 0) {
    return AVERROR(EINVAL);
  }
  if (!s->acc) {
    s->acc_bits = x->sample_fmt == AV_SAMPLE_FMT_U8 ? 8 : x->sample_fmt == AV_SAMPLE_FMT_S32 ? 32 : 16;
    s->acc_ch = x->channels;
    s->acc_rate = x->sample_rate;
  }
  if (s->acc_frames + (size_t)f->nb_samples > s->acc_cap) {
    size_t cap = s->acc_cap ? s->acc_cap : 65536;
    int32_t *nb;
    while (cap < s->acc_frames + (size_t)f->nb_samples) {
      cap *= 2;
    }
    nb = (int32_t *)realloc(s->acc, cap * x->channels * sizeof(int32_t));
    if (!nb) {
      return AVERROR(ENOMEM);
    }
    s->acc = nb;
    s->acc_cap = cap;
  }
  for (i = 0; i < n; i++) {
    int32_t v;
    double d;
    switch (x->sample_fmt) {
    case AV_SAMPLE_FMT_U8:
      v = (int32_t)p[i] - 128;
      break;
    case AV_SAMPLE_FMT_S16:
      v = ((const int16_t *)p)[i];
      break;
    case AV_SAMPLE_FMT_S32:
      v = ((const int32_t *)p)[i];
      break;
    case AV_SAMPLE_FMT_FLT:
    case AV_SAMPLE_FMT_DBL:
      d = (x->sample_fmt == AV_SAMPLE_FMT_FLT ? (double)((const float *)p)[i] : ((const double *)p)[i]) * 32768.0;
      v = (int32_t)(d > 32767 ? 32767 : d < -32768 ? -32768 : floor(d + 0.5));
      break;
    default:
      return AVERROR(EINVAL);
    }
    s->acc[s->acc_frames * x->channels + i] = v;
  }
  s->acc_frames += (size_t)f->nb_samples;
  return 0;
}
static int encode_acc(AVCodecContext *x, State *s)
{
  cats_audio a;
  cats_options o;
  int rc;
  if (!s->acc_frames) {
    return AVERROR(EINVAL);
  }
  memset(&a, 0, sizeof a);
  a.frames = s->acc_frames;
  a.channels = (uint32_t)s->acc_ch;
  a.sample_rate = (uint32_t)s->acc_rate;
  a.bits = (uint32_t)s->acc_bits;
  a.pcm = s->acc;
  o.quality = x->global_quality;
  o.bitrate = (int)x->bit_rate;
  rc = s->c->aenc(&a, &o, &s->pkt, &s->pktn);
  free(s->acc);
  s->acc = NULL;
  s->acc_frames = s->acc_cap = 0;
  return map_err(rc);
}
int avcodec_send_frame(AVCodecContext *x, const AVFrame *f)
{
  State *s;
  int rc;
  if (!x || !(s = (State *)x->priv_data) || !s->enc) {
    return AVERROR(EINVAL);
  }
  if (!f) {
    if (s->eof) {
      return 0;
    }
    s->eof = 1;
    return s->c->aenc && s->acc_frames ? encode_acc(x, s) : 0;
  }
  if (s->eof) {
    return AVERROR_EOF;
  }
  if (s->pkt) {
    return AVERROR(EAGAIN);
  }
  if (s->c->ienc) {
    cats_image im;
    cats_options o;
    memset(&im, 0, sizeof im);
    rc = to_image(x, f, &im);
    if (rc < 0) {
      return rc;
    }
    o.quality = x->global_quality;
    o.bitrate = (int)x->bit_rate;
    rc = s->c->ienc(&im, &o, &s->pkt, &s->pktn);
    cats_image_free(&im);
    return map_err(rc);
  }
  return acc_append(s, x, f);
}
int avcodec_receive_packet(AVCodecContext *x, AVPacket *p)
{
  State *s;
  if (!x || !p || !(s = (State *)x->priv_data) || !s->enc) {
    return AVERROR(EINVAL);
  }
  if (s->pkt) {
    int rc;
    av_packet_unref(p);
    rc = av_packet_from_data(p, s->pkt, (int)s->pktn);
    if (rc < 0) {
      return rc;
    }
    s->pkt = NULL;
    s->pktn = 0;
    p->flags = AV_PKT_FLAG_KEY;
    p->pts = p->dts = 0;
    return 0;
  }
  return s->eof ? AVERROR_EOF : AVERROR(EAGAIN);
}

/* ---- probing ---- */
static int ext_match(const CatsCodec *c, const char *fn)
{
  const char *dot = fn ? strrchr(fn, '.') : NULL, *e = c->exts;
  size_t n;
  if (!dot) {
    return 0;
  }
  dot++;
  n = strlen(dot);
  while (*e) {
    const char *q = strchr(e, ',');
    size_t l = q ? (size_t)(q - e) : strlen(e);
    if (l == n && !strncasecmp(e, dot, l)) {
      return 1;
    }
    if (!q) {
      break;
    }
    e = q + 1;
  }
  return 0;
}
int avcodec_probe_data(const uint8_t *data, size_t size, const char *filename, AVCodecParameters *par)
{
  int k;
  init_caps();
  for (k = 0; k < NCODEC; k++) {
    const CatsCodec *c = &CODECS[k];
    int rc;
    if (!c->can_dec || (!c->idec && !c->adec)) {
      continue;
    }
    if (c->pub.id == AV_CODEC_ID_HEVC && (size < 4 || data[0] || data[1] ||
        (data[2] != 1 && (data[2] || data[3] != 1))))
      continue;
    if (c->pub.id == AV_CODEC_ID_HEIC && (size < 12 || memcmp(data + 4, "ftyp", 4)))
      continue;
    if (!strcmp(c->pub.name, "targa") && !ext_match(c, filename)) {
      continue;   /* TGA has no magic number */
    }
    if (c->idec) {
      cats_image im;
      memset(&im, 0, sizeof im);
      rc = c->idec(data, size, &im);
      if (rc == CATS_OK) {
        if (par) {
          memset(par, 0, sizeof *par);
          par->codec_type = AVMEDIA_TYPE_VIDEO;
          par->codec_id = c->pub.id;
          par->width = (int)im.width;
          par->height = (int)im.height;
          par->format = AV_PIX_FMT_RGBA;
        }
        cats_image_free(&im);
        return (int)c->pub.id;
      }
    } else {
      cats_audio au;
      memset(&au, 0, sizeof au);
      rc = c->adec(data, size, &au);
      if (rc == CATS_OK) {
        if (par) {
          memset(par, 0, sizeof *par);
          par->codec_type = AVMEDIA_TYPE_AUDIO;
          par->codec_id = c->pub.id;
          par->sample_rate = (int)au.sample_rate;
          par->channels = (int)au.channels;
          par->format = au.bits <= 16 ? AV_SAMPLE_FMT_S16 : AV_SAMPLE_FMT_S32;
        }
        cats_audio_free(&au);
        return (int)c->pub.id;
      }
    }
  }
  return AVERROR_INVALIDDATA;
}

unsigned avcodec_version(void)
{
  return 61u << 16;
}
const char *avcodec_configuration(void)
{
  return "cats-codec-lib single-header codecs (images + audio)";
}
