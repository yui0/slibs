/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include "shared_codec_headers.h"
#include "packet_codec.h"
#include "cats_avc.h"

#define CATS_CODEC(name, header, media, decoder, encoder) \
  int cats_shared_##name##_decode(const uint8_t *src, size_t n, cats_##media *out) { \
    return decoder(src, n, out); \
  } \
  int cats_shared_##name##_encode(const cats_##media *in, const cats_options *opt, uint8_t **out, size_t *out_n) { \
    return encoder(in, opt, out, out_n); \
  }
#include "libcats/codecs.def"
#undef CATS_CODEC

int cats_shared_jpeg_decode_native(const uint8_t *src, size_t n, unsigned *width, unsigned *height,
                                   unsigned *channels, uint8_t **pixels)
{
  cats_jpeg_image image;
  if (!src || !width || !height || !channels || !pixels) return CATS_ERR_ARG;
  *pixels = NULL;
  if (n < 4 || src[0] != 255 || src[1] != 216) return CATS_ERR_FORMAT;
  int rc = cats_jpeg_decode(src, n, &image);
  if (rc) return rc == CATS_JPEG_NOMEM ? CATS_ERR_NOMEM : CATS_ERR_DECODE;
  *width = image.width;
  *height = image.height;
  *channels = image.channels;
  *pixels = image.pixels;
  return CATS_OK;
}


int cats_packet_hevc_decode(const uint8_t *hvcc, size_t config_size, const uint8_t *data, size_t size,
                            cats_image *image)
{
  cats_hevc_picture pic;
  int ret = cats_hevc_decode_hvcc_picture(hvcc, config_size, data, size, &pic);
  if (ret) return ret;
  ret = cats_hevc_picture_to_rgba(&pic, pic.has_colour ? pic.matrix : 6, pic.full_range, image);
  cats_hevc_picture_free(&pic);
  return ret;
}

int cats_shared_avif_anim_decode(const uint8_t *src, size_t n, unsigned *width, unsigned *height, unsigned *count,
                                 uint8_t **rgba, unsigned **delay_ms)
{
  cats_avif_anim a;
  int rc = cats_avif_anim_decode(src, n, &a);
  size_t fb, i;
  uint8_t *all;
  if (rc != CATS_OK) return rc;
  fb = (size_t)a.width * a.height * 4;
  all = (uint8_t *)malloc(fb * a.count);
  if (!all) { cats_avif_anim_free(&a); return CATS_ERR_NOMEM; }
  for (i = 0; i < a.count; i++) memcpy(all + i * fb, a.rgba[i], fb);
  *width = a.width; *height = a.height; *count = a.count; *rgba = all; *delay_ms = a.delay_ms;
  a.delay_ms = NULL;
  cats_avif_anim_free(&a);
  return CATS_OK;
}

int cats_shared_jxl_anim_decode(const uint8_t *src, size_t n,
                                 int (*frame)(void *, const cats_image *, unsigned, unsigned), void *user)
{
  return cats_jxl_anim_decode(src, n, frame, user);
}

int cats_shared_jxl_read_icc(const uint8_t *src, size_t n, uint8_t **icc, size_t *icc_size, int *xyb)
{
  int rc = cats_jxl_read_icc(src, n, icc, icc_size, xyb);
  return rc == 0 ? CATS_OK : rc == -5 ? CATS_ERR_NOMEM : rc == -1 ? CATS_ERR_ARG : CATS_ERR_DECODE;
}

int cats_packet_aac_open(struct cats_aac_decoder **decoder, const uint8_t *config,
                         size_t config_size, int *rate, int *channels)
{
  cats_aac_decode_info info;
  int ret = cats_aac_decoder_create(config, config_size, decoder);
  if (ret)
    return ret == -2 ? CATS_ERR_NOMEM : CATS_ERR_UNSUPPORTED;
  cats_aac_decoder_info(*decoder, &info);
  *rate = (int)info.sample_rate;
  *channels = (int)info.channels;
  return CATS_OK;
}

void cats_packet_aac_close(struct cats_aac_decoder *decoder)
{
  cats_aac_decoder_free(decoder);
}

int cats_packet_aac_decode(struct cats_aac_decoder *decoder, const uint8_t *data,
                           size_t size, cats_audio *audio)
{
  cats_aac_decode_info info;
  float samples[8192];
  size_t written = 0;
  cats_aac_decoder_info(decoder, &info);
  memset(audio, 0, sizeof(*audio));
  audio->pcm = malloc(1024u * info.channels * sizeof(*audio->pcm));
  if (!audio->pcm)
    return CATS_ERR_NOMEM;
  int ret = cats_aac_decode_raw_packet(decoder, data, size, samples, sizeof(samples) / sizeof(*samples), &written);
  if (ret) {
    cats_audio_free(audio);
    return ret == -2 ? CATS_ERR_NOMEM : CATS_ERR_DECODE;
  }
  audio->frames = written / info.channels;
  audio->channels = info.channels;
  audio->sample_rate = info.sample_rate;
  audio->bits = 16;
  for (size_t i = 0; i < written; i++) {
    double pcm = samples[i] * 32768.0;
    audio->pcm[i] = (int32_t)(pcm > 32767 ? 32767 : pcm < -32768 ? -32768 : floor(pcm + 0.5));
  }
  return CATS_OK;
}

struct cats_av1_decoder {
  a1dec *d;
  uint8_t *cfg; size_t cfgn;
  int first;
};

int cats_packet_av1_open(struct cats_av1_decoder **decoder, const uint8_t *av1c, size_t length)
{
  struct cats_av1_decoder *x = (struct cats_av1_decoder *)calloc(1, sizeof *x);
  if (!x) return CATS_ERR_NOMEM;
  x->d = (a1dec *)calloc(1, sizeof *x->d);
  if (!x->d) { free(x); return CATS_ERR_NOMEM; }
  if (av1c && length > 4) {
    x->cfg = (uint8_t *)malloc(length - 4);
    if (!x->cfg) { free(x->d); free(x); return CATS_ERR_NOMEM; }
    memcpy(x->cfg, av1c + 4, length - 4); x->cfgn = length - 4;
  }
  x->first = 1;
  *decoder = x;
  return CATS_OK;
}

void cats_packet_av1_close(struct cats_av1_decoder *x)
{
  if (!x) return;
  a1_destroy(x->d); free(x->cfg); free(x);
}

int cats_packet_av1_decode(struct cats_av1_decoder *x, const uint8_t *data, size_t size, cats_image *image)
{
  size_t used = 0, cfgn = x->first ? x->cfgn : 0;
  uint8_t *buf = (uint8_t *)malloc(cfgn + size + 1);
  uint8_t *px;
  unsigned w, h, mc, full;
  int r;
  if (!buf) return CATS_ERR_NOMEM;
  if (cfgn) memcpy(buf, x->cfg, cfgn);
  memcpy(buf + cfgn, data, size);
  x->first = 0;
  r = a1_decode_next(x->d, buf, cfgn + size, &used);
  free(buf);
  if (r == 1) return 1;
  if (r) return r == -2 ? CATS_ERR_UNSUPPORTED : CATS_ERR_DECODE;
  w = x->d->UpscaledWidth; h = x->d->FrameHeight;
  px = (uint8_t *)malloc((size_t)w * h * 4);
  if (!px) return CATS_ERR_NOMEM;
  mc = x->d->matrix_coefficients; full = x->d->color_range;
  if (mc == 2) mc = 6;
  cats_avif__convert(x->d, mc, full, px, (size_t)w * 4, 0);
  image->width = w; image->height = h; image->rgba = px;
  return CATS_OK;
}

/* Streaming H.264 packet decoder: access units go in one at a time, decoded RGBA pictures come out
 * in display order once the reorder window lets them. */
struct CatsAvcPacketDecoder {
  cats_avc *d;
  uint8_t *avcc;
  size_t avcc_n;
  uint8_t *q;            /* queued RGBA pictures [head, count) */
  size_t head, count, cap;
  unsigned width, height;
  int err;
};

static void avc_packet_picture(void *user, const cats_avc_frame *f)
{
  CatsAvcPacketDecoder *d = user;
  if (d->err)
    return;
  if ((f->width & 1) || (f->height & 1) || (d->width && (d->width != f->width || d->height != f->height))) {
    d->err = CATS_ERR_DECODE;
    return;
  }
  d->width = f->width;
  d->height = f->height;
  size_t px = (size_t)f->width * f->height, fb = px * 4;
  if (d->head && d->head * 2 >= d->count) {
    memmove(d->q, d->q + d->head * fb, (d->count - d->head) * fb);
    d->count -= d->head;
    d->head = 0;
  }
  if (d->count >= 4096 || (d->count + 1) * fb > ((size_t)1 << 30)) {
    d->err = CATS_ERR_UNSUPPORTED;
    return;
  }
  if ((d->count + 1) * fb > d->cap) {
    size_t cap = (d->cap ? d->cap * 2 : fb * 8);
    while (cap < (d->count + 1) * fb)
      cap *= 2;
    uint8_t *q = realloc(d->q, cap);
    if (!q) {
      d->err = CATS_ERR_NOMEM;
      return;
    }
    d->q = q;
    d->cap = cap;
  }
  cats_avc_frame_to_rgba(f, d->q + d->count * fb);
  d->count++;
}

static int avc_packet_start(CatsAvcPacketDecoder *d)
{
  cats_avc_free(d->d);
  d->d = cats_avc_new();
  if (!d->d)
    return CATS_ERR_NOMEM;
  return cats_avc_extradata(d->d, d->avcc, d->avcc_n) ? CATS_ERR_UNSUPPORTED : CATS_OK;
}

int cats_packet_avc_open(CatsAvcPacketDecoder **decoder, const uint8_t *avcc, size_t length)
{
  CatsAvcPacketDecoder *d = calloc(1, sizeof(*d));
  if (!d)
    return CATS_ERR_NOMEM;
  d->avcc = malloc(length ? length : 1);
  if (!d->avcc) {
    free(d);
    return CATS_ERR_NOMEM;
  }
  memcpy(d->avcc, avcc, length);
  d->avcc_n = length;
  int ret = avc_packet_start(d);
  if (ret) {
    cats_packet_avc_close(d);
    return ret;
  }
  *decoder = d;
  return CATS_OK;
}

/* Decodes one access unit (every NAL of the sample). */
int cats_packet_avc_send(CatsAvcPacketDecoder *decoder, const uint8_t *data, size_t size)
{
  int ret = cats_avc_decode(decoder->d, data, size, decoder->d->nal_len, avc_packet_picture, decoder);
  if (decoder->err) {
    ret = decoder->err;
    decoder->err = 0;
  }
  return ret;
}

/* End of stream: releases the pictures still held back for reordering. */
int cats_packet_avc_flush(CatsAvcPacketDecoder *decoder)
{
  int ret = cats_avc_flush(decoder->d, avc_packet_picture, decoder);
  if (decoder->err) {
    ret = decoder->err;
    decoder->err = 0;
  }
  return ret;
}

size_t cats_packet_avc_pending(const CatsAvcPacketDecoder *decoder)
{
  return decoder->count - decoder->head;
}

/* Copies the oldest queued picture (width*height*4 bytes) into dst. */
int cats_packet_avc_take(CatsAvcPacketDecoder *decoder, uint8_t *dst, unsigned *width, unsigned *height)
{
  if (decoder->head >= decoder->count)
    return CATS_ERR_ARG;
  size_t fb = (size_t)decoder->width * decoder->height * 4;
  memcpy(dst, decoder->q + decoder->head * fb, fb);
  *width = decoder->width;
  *height = decoder->height;
  if (++decoder->head == decoder->count)
    decoder->head = decoder->count = 0;
  return CATS_OK;
}

void cats_packet_avc_dimensions(const CatsAvcPacketDecoder *decoder, unsigned *width, unsigned *height)
{
  *width = decoder->width;
  *height = decoder->height;
}

/* Seek / flush_buffers: forget all state and start again from the extradata. */
void cats_packet_avc_reset(CatsAvcPacketDecoder *decoder)
{
  if (decoder) {
    decoder->head = decoder->count = 0;
    decoder->err = 0;
    avc_packet_start(decoder);
  }
}

void cats_packet_avc_close(CatsAvcPacketDecoder *decoder)
{
  if (decoder) {
    cats_avc_free(decoder->d);
    free(decoder->q);
    free(decoder->avcc);
    free(decoder);
  }
}
