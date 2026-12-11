/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#define EXPORT __attribute__((visibility("default")))

#if defined(CATS_JXL_ABI_THREADS)

/* These runners execute the work items on the calling thread. */
typedef int (*InitFn)(void *, size_t);
typedef void (*RunFn)(void *, uint32_t, size_t);

EXPORT int JxlThreadParallelRunner(void *runner, void *opaque, InitFn init, RunFn run, uint32_t start, uint32_t end)
{
  (void)runner;
  if (init && init(opaque, 1)) {
    return -1;
  }
  for (uint32_t i = start; i < end; i++) {
    run(opaque, i, 0);
  }
  return 0;
}

EXPORT int JxlResizableParallelRunner(void *runner, void *opaque, InitFn init, RunFn run, uint32_t start, uint32_t end)
{
  return JxlThreadParallelRunner(runner, opaque, init, run, start, end);
}

EXPORT void *JxlThreadParallelRunnerCreate(const void *mm, size_t workers)
{
  (void)mm;
  (void)workers;
  return calloc(1, 1);
}

EXPORT void JxlThreadParallelRunnerDestroy(void *p)
{
  free(p);
}

EXPORT size_t JxlThreadParallelRunnerDefaultNumWorkerThreads(void)
{
  return 1;
}

EXPORT void *JxlResizableParallelRunnerCreate(const void *mm)
{
  (void)mm;
  return calloc(1, 1);
}

EXPORT void JxlResizableParallelRunnerDestroy(void *p)
{
  free(p);
}

EXPORT void JxlResizableParallelRunnerSetThreads(void *p, size_t n)
{
  (void)p;
  (void)n;
}

EXPORT uint32_t JxlResizableParallelRunnerSuggestThreads(uint64_t xsize, uint64_t ysize)
{
  (void)xsize;
  (void)ysize;
  return 1;
}

#elif defined(CATS_JXL_ABI_CMS)

/* The default CMS interface exposes no color conversion callbacks. */
static const struct {
  void *fn[16];
} default_cms;

EXPORT const void *JxlGetDefaultCms(void)
{
  return &default_cms;
}

#else

/*
 * libjxl 0.11 ABI (symbol version JXL_0) on top of cats_jxl.h.
 * Implemented: signature check, the decoder event loop for still images
 * (basic info, colour encoding, frame, full image into UINT8/UINT16/FLOAT buffers),
 * and a lossless one-frame encoder.  Everything else of the public ABI is exported
 * and reports JXL_DEC_ERROR / JXL_ENC_ERROR, or accepts and ignores the setting.
 */
#include "cats_jxl.h"
#include <math.h>
#include <string.h>

#define SUCCESS 0
#define FAIL 1

enum { DEC_SUCCESS = 0, DEC_ERROR = 1, DEC_NEED_MORE_INPUT = 2, DEC_NEED_IMAGE_OUT = 5,
       DEC_BASIC_INFO = 0x40, DEC_COLOR = 0x100, DEC_FRAME = 0x400, DEC_FULL_IMAGE = 0x1000 };
enum { T_FLOAT = 0, T_UINT8 = 2, T_UINT16 = 3, T_FLOAT16 = 5 };

typedef struct {
  int have_container;
  uint32_t xsize, ysize, bits, exp;
  float intensity_target, min_nits;
  int relative_to_max_display;
  float linear_below;
  int uses_original_profile, have_preview, have_animation, orientation;
  uint32_t num_color_channels, num_extra_channels, alpha_bits, alpha_exponent_bits;
  int alpha_premultiplied;
  uint32_t preview_xsize, preview_ysize, tps_numerator, tps_denominator, num_loops;
  int have_timecodes;
  uint32_t intrinsic_xsize, intrinsic_ysize;
  uint8_t padding[100];
} BasicInfo;

typedef struct {
  uint32_t num_channels;
  int data_type, endianness;
  size_t align;
} PixelFormat;

typedef void (*ImageOutCallback)(void *, size_t, size_t, size_t, const void *);

static const unsigned char ce_srgb[104] = {0,0,0,0,1,0,0,0,136,99,93,220,70,3,212,63,117,147,24,4,86,14,213,63,1,0,0,0,0,0,0,0,142,75,59,134,222,122,228,63,152,189,131,215,226,30,213,63,43,51,61,18,67,51,211,63,77,196,121,61,58,51,227,63,96,152,243,92,68,51,195,63,244,24,16,26,244,183,174,63,13,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0};
static const unsigned char ce_srgb_gray[104] = {1,0,0,0,1,0,0,0,136,99,93,220,70,3,212,63,117,147,24,4,86,14,213,63,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,13,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0};
static const unsigned char ce_lin[104] = {0,0,0,0,1,0,0,0,136,99,93,220,70,3,212,63,117,147,24,4,86,14,213,63,1,0,0,0,0,0,0,0,142,75,59,134,222,122,228,63,152,189,131,215,226,30,213,63,43,51,61,18,67,51,211,63,77,196,121,61,58,51,227,63,96,152,243,92,68,51,195,63,244,24,16,26,244,183,174,63,8,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0};
static const unsigned char ce_lin_gray[104] = {1,0,0,0,1,0,0,0,136,99,93,220,70,3,212,63,117,147,24,4,86,14,213,63,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,8,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0};

typedef enum {
  DEC_READ_HEADER, DEC_REPORT_BASIC, DEC_REPORT_COLOR, DEC_READ_FRAME,
  DEC_WRITE_FRAME, DEC_FINISHED, DEC_FAILED
} DecoderStage;

typedef struct {
  uint8_t *in;
  size_t in_n;
  int closed, have_meta, subscribed, have_frame;
  DecoderStage stage;
  size_t frame_offset, skip_frames;
  cjd_refs refs;
  cjd_frame_event frame;
  cats_image img;
  uint8_t *icc;
  size_t icc_size;
  cjd_meta meta;
  int xyb;
  void *out;
  ImageOutCallback out_callback;
  void *out_opaque;
  PixelFormat out_fmt;
} Decoder;

EXPORT int JxlSignatureCheck(const uint8_t *buf, size_t len)
{
  static const uint8_t box[12] = {0, 0, 0, 12, 'J', 'X', 'L', ' ', 13, 10, 0x87, 10};
  if (len >= 1 && buf[0] != 0xff && buf[0] != 0) {
    return 1;
  }
  if (len >= 1 && buf[0] == 0xff) {
    return len < 2 ? 0 : buf[1] == 0x0a ? 2 : 1;
  }
  if (len >= 2 && buf[0] == 0 && buf[1] != 0) {
    return 1;
  }
  if (len >= 12) {
    return memcmp(buf, box, 12) ? 1 : 3;
  }
  for (size_t i = 0; i < len; i++) {
    if (buf[i] != box[i]) {
      return 1;
    }
  }
  return 0;
}

EXPORT uint32_t JxlDecoderVersion(void)
{
  return 11002;
}

EXPORT uint32_t JxlEncoderVersion(void)
{
  return 11002;
}

EXPORT void *JxlDecoderCreate(const void *mm)
{
  (void)mm;
  return calloc(1, sizeof(Decoder));
}

static void dec_clear(Decoder *d)
{
  free(d->in);
  free(d->icc);
  cats_image_free(&d->img);
  cjd_refs_free(&d->refs);
  memset(d, 0, sizeof *d);
}

EXPORT void JxlDecoderDestroy(void *p)
{
  if (p) {
    dec_clear(p);
    free(p);
  }
}

EXPORT void JxlDecoderReset(void *p)
{
  if (p) {
    dec_clear(p);
  }
}

EXPORT void JxlDecoderRewind(void *p)
{
  Decoder *d = p;
  if (d) {
    int subscribed = d->subscribed;
    dec_clear(d);
    d->subscribed = subscribed;
  }
}

EXPORT int JxlDecoderSubscribeEvents(void *p, int events)
{
  Decoder *d = p;
  if (!d || d->stage) {
    return FAIL;
  }
  d->subscribed = events;
  return SUCCESS;
}

EXPORT int JxlDecoderSetInput(void *p, const uint8_t *data, size_t size)
{
  Decoder *d = p;
  if (!d || d->closed || (!data && size) || size >= SIZE_MAX - d->in_n) {
    return FAIL;
  }
  uint8_t *n = realloc(d->in, d->in_n + size + 1);
  if (!n) {
    return FAIL;
  }
  if (size) memcpy(n + d->in_n, data, size);
  d->in = n;
  d->in_n += size;
  return SUCCESS;
}

EXPORT size_t JxlDecoderReleaseInput(void *p)
{
  (void)p;
  return 0; /* the whole input was taken over by SetInput */
}

EXPORT void JxlDecoderCloseInput(void *p)
{
  Decoder *d = p;
  if (d) {
    d->closed = 1;
  }
}

EXPORT int JxlDecoderSetParallelRunner(void *p, void *runner, void *opaque)
{
  (void)p;
  (void)runner;
  (void)opaque;
  return SUCCESS;
}

static size_t sample_size(int type)
{
  return type == T_UINT8 ? 1 : (type == T_UINT16 || type == T_FLOAT16) ? 2 : 4;
}

static int fmt_ok(const PixelFormat *f)
{
  return f && f->num_channels >= 1 && f->num_channels <= 4 &&
         (f->data_type == T_UINT8 || f->data_type == T_UINT16 || f->data_type == T_FLOAT);
}

static size_t row_bytes(const PixelFormat *f, uint32_t w)
{
  size_t r = (size_t)w * f->num_channels * sample_size(f->data_type);
  if (f->align > 1 && r % f->align) {
    size_t pad = f->align - r % f->align;
    if (pad > SIZE_MAX - r) return 0;
    r += pad;
  }
  return r;
}

EXPORT int JxlDecoderImageOutBufferSize(const void *p, const PixelFormat *f, size_t *size)
{
  const Decoder *d = p;
  if (!d || !d->have_meta || !fmt_ok(f) || !size) {
    return FAIL;
  }
  size_t tight = (size_t)d->meta.xsize * f->num_channels * sample_size(f->data_type);
  size_t stride = row_bytes(f, d->meta.xsize);
  size_t rows = d->meta.ysize - 1u;
  if (stride < tight || (rows && stride > (SIZE_MAX - tight) / rows)) return FAIL;
  *size = stride * rows + tight;
  return SUCCESS;
}

EXPORT int JxlDecoderSetImageOutBuffer(void *p, const PixelFormat *f, void *buf, size_t size)
{
  Decoder *d = p;
  size_t need;
  if (!d || d->out_callback || JxlDecoderImageOutBufferSize(p, f, &need) || size < need || !buf) {
    return FAIL;
  }
  d->out = buf;
  d->out_fmt = *f;
  return SUCCESS;
}

EXPORT int JxlDecoderSetImageOutCallback(void *p, const PixelFormat *f, ImageOutCallback callback, void *opaque)
{
  Decoder *d = p;
  if (!d || !d->have_meta || d->out || d->stage > DEC_WRITE_FRAME || !fmt_ok(f) || !callback) {
    return FAIL;
  }
  d->out_fmt = *f;
  d->out_callback = callback;
  d->out_opaque = opaque;
  return SUCCESS;
}

EXPORT int JxlDecoderGetBasicInfo(const void *p, BasicInfo *bi)
{
  const Decoder *d = p;
  if (!d || !d->have_meta) {
    return DEC_NEED_MORE_INPUT;
  }
  if (bi) {
    memset(bi, 0, sizeof *bi);
    bi->xsize = d->meta.xsize;
    bi->ysize = d->meta.ysize;
    bi->have_container = JxlSignatureCheck(d->in, d->in_n) == 3;
    bi->bits = d->meta.bits;
    bi->exp = d->meta.float_bits;
    bi->intensity_target = 255.0f;
    bi->orientation = 1;
    bi->num_color_channels = d->meta.gray ? 1 : 3;
    bi->num_extra_channels = d->meta.nec;
    for (uint32_t i = 0; i < d->meta.nec; i++) {
      const cjd_ecinfo *e = &d->meta.ec[i];
      if (e->type == 0) {
        bi->alpha_bits = e->bits;
        bi->alpha_exponent_bits = e->float_bits;
        bi->alpha_premultiplied = (int)e->alpha_assoc;
        break;
      }
    }
    bi->uses_original_profile = !d->xyb;
    bi->have_animation = d->meta.animation;
    bi->tps_numerator = d->meta.tps_num;
    bi->tps_denominator = d->meta.tps_den;
    bi->num_loops = d->meta.loops;
    bi->have_timecodes = d->meta.timecodes;
    bi->intrinsic_xsize = d->meta.intrinsic_x ? d->meta.intrinsic_x : d->meta.xsize;
    bi->intrinsic_ysize = d->meta.intrinsic_y ? d->meta.intrinsic_y : d->meta.ysize;
  }
  return SUCCESS;
}

typedef struct {
  int type;
  uint32_t bits_per_sample, exponent_bits_per_sample, dim_shift, name_length;
  int alpha_premultiplied;
  float spot_color[4];
  uint32_t cfa_channel;
} ExtraChannelInfo;

EXPORT int JxlDecoderGetExtraChannelInfo(const void *p, size_t index, ExtraChannelInfo *info)
{
  const Decoder *d = p;
  if (!d) return DEC_ERROR;
  if (!d->have_meta) return DEC_NEED_MORE_INPUT;
  if (index >= d->meta.nec) return DEC_ERROR;
  if (info) {
    const cjd_ecinfo *e = &d->meta.ec[index];
    *info = (ExtraChannelInfo){(int)e->type, e->bits, e->float_bits, e->dim_shift, e->name_length,
                             (int)e->alpha_assoc, {0}, e->cfa_channel};
    memcpy(info->spot_color, e->spot_color, sizeof info->spot_color);
  }
  return DEC_SUCCESS;
}

EXPORT int JxlDecoderGetExtraChannelName(const void *p, size_t index, char *name, size_t size)
{
  const Decoder *d = p;
  int ret = JxlDecoderGetExtraChannelInfo(p, index, NULL);
  if (ret != DEC_SUCCESS) return ret;
  const cjd_ecinfo *e = &d->meta.ec[index];
  if (!name || size <= e->name_length) return DEC_ERROR;
  if (e->name_length) {
    const uint8_t *cs;
    size_t cs_size;
    int owned = cjd_codestream(d->in, d->in_n, &cs, &cs_size);
    if (owned < 0) return DEC_ERROR;
    cjd_br bits = {cs, cs_size, e->name_pos, 0};
    for (uint32_t i = 0; i < e->name_length; i++) name[i] = (char)cjd_u(&bits, 8);
    if (owned) free((void *)cs);
    if (bits.err) return DEC_ERROR;
  }
  name[e->name_length] = 0;
  return DEC_SUCCESS;
}

static int dec_has_embedded_icc(const Decoder *d, int target)
{
  return d && d->stage >= DEC_READ_FRAME && d->icc_size &&
         (target == 0 || (target == 1 && !d->xyb));
}

EXPORT int JxlDecoderGetColorAsEncodedProfile(const void *p, int target, void *enc)
{
  const Decoder *d = p;
  if (!d || d->stage < DEC_READ_FRAME || (target != 0 && target != 1) ||
      dec_has_embedded_icc(d, target)) {
    return FAIL;
  }
  if (enc) {
    memcpy(enc, ce_srgb, sizeof ce_srgb);
  }
  return SUCCESS;
}

EXPORT int JxlDecoderGetICCProfileSize(const void *p, int target, size_t *size)
{
  const Decoder *d = p;
  if (!size || !dec_has_embedded_icc(d, target)) {
    return FAIL;
  }
  *size = d->icc_size;
  return SUCCESS;
}

EXPORT int JxlDecoderGetColorAsICCProfile(const void *p, int target, uint8_t *icc, size_t size)
{
  const Decoder *d = p;
  if (!icc || !dec_has_embedded_icc(d, target) || size < d->icc_size) {
    return FAIL;
  }
  memcpy(icc, d->icc, d->icc_size);
  return SUCCESS;
}

static void dec_write_row(const PixelFormat *f, const uint8_t *src, uint32_t width, uint8_t *row)
{
  const size_t ss = sample_size(f->data_type);
  for (uint32_t x = 0; x < width; x++) {
    const uint8_t *s = src + (size_t)x * 4;
    unsigned v[4] = {s[0], s[1], s[2], s[3]};
    if (f->num_channels <= 2) {
      v[0] = (s[0] * 54 + s[1] * 183 + s[2] * 19 + 128) >> 8;
      v[1] = s[3];
    }
    for (uint32_t c = 0; c < f->num_channels; c++) {
      unsigned a = v[c];
      uint8_t *o = row + ((size_t)x * f->num_channels + c) * ss;
      if (f->data_type == T_UINT8) {
        *o = (uint8_t)a;
      } else if (f->data_type == T_UINT16) {
        uint16_t w = (uint16_t)(a * 257);
        if (f->endianness == 2) { /* big endian */
          o[0] = w >> 8;
          o[1] = w & 255;
        } else {
          memcpy(o, &w, 2);
        }
      } else {
        float fl = a / 255.0f;
        memcpy(o, &fl, 4);
      }
    }
  }
}

static void dec_finish_frame(Decoder *d)
{
  d->out = NULL;
  d->out_callback = NULL;
  d->out_opaque = NULL;
  cats_image_free(&d->img);
  d->stage = d->frame.is_last ? DEC_FINISHED : DEC_READ_FRAME;
}

EXPORT int JxlDecoderProcessInput(void *p)
{
  Decoder *d = p;
  if (!d) return DEC_ERROR;
  for (;;) {
    switch (d->stage) {
    case DEC_READ_HEADER: {
      int sig = JxlSignatureCheck(d->in, d->in_n);
      if (!sig && !d->closed) return DEC_NEED_MORE_INPUT;
      if (sig < 2) goto failed;
      int rc = cjd_read_file_meta(d->in, d->in_n, &d->meta, &d->icc, &d->icc_size);
      if (rc) {
        if (rc == -2 && !d->closed) return DEC_NEED_MORE_INPUT;
        goto failed;
      }
      d->xyb = d->meta.xyb;
      d->have_meta = 1;
      d->stage = DEC_REPORT_BASIC;
      break;
    }
    case DEC_REPORT_BASIC:
      d->stage = DEC_REPORT_COLOR;
      if (d->subscribed & DEC_BASIC_INFO) return DEC_BASIC_INFO;
      break;
    case DEC_REPORT_COLOR:
      d->stage = DEC_READ_FRAME;
      if (d->subscribed & DEC_COLOR) return DEC_COLOR;
      break;
    case DEC_READ_FRAME: {
      int rc = cjd_decode_display(d->in, d->in_n, &d->frame_offset, &d->refs, &d->img, &d->frame);
      if (rc) {
        if (rc == -7 && !d->closed) return DEC_NEED_MORE_INPUT;
        goto failed;
      }
      if (d->img.width != d->meta.xsize || d->img.height != d->meta.ysize) goto failed;
      if (d->skip_frames) {
        d->skip_frames--;
        d->have_frame = 0;
        if (d->frame.is_last) {
          dec_finish_frame(d);
        } else {
          cats_image_free(&d->img);
        }
        break;
      }
      d->have_frame = 1;
      d->stage = DEC_WRITE_FRAME;
      if (d->subscribed & DEC_FRAME) return DEC_FRAME;
      break;
    }
    case DEC_WRITE_FRAME: {
      if (!(d->subscribed & DEC_FULL_IMAGE)) {
        dec_finish_frame(d);
        break;
      }
      if (!d->out && !d->out_callback) return DEC_NEED_IMAGE_OUT;
      const PixelFormat *f = &d->out_fmt;
      size_t stride = row_bytes(f, d->img.width);
      uint8_t *scanline = NULL;
      if (d->out_callback) {
        size_t bytes = (size_t)d->img.width * f->num_channels * sample_size(f->data_type);
        scanline = (uint8_t *)malloc(bytes);
        if (!scanline) {
          return DEC_ERROR;
        }
      }
      for (uint32_t y = 0; y < d->img.height; y++) {
        uint8_t *row = scanline ? scanline : (uint8_t *)d->out + stride * y;
        dec_write_row(f, d->img.rgba + (size_t)y * d->img.width * 4, d->img.width, row);
        if (d->out_callback) {
          d->out_callback(d->out_opaque, 0, y, d->img.width, row);
        }
      }
      free(scanline);
      dec_finish_frame(d);
      return DEC_FULL_IMAGE;
    }
    case DEC_FINISHED:
      return DEC_SUCCESS;
    case DEC_FAILED:
      return DEC_ERROR;
    }
  }
failed:
  d->stage = DEC_FAILED;
  return DEC_ERROR;
}

EXPORT size_t JxlDecoderSizeHintBasicInfo(const void *p)
{
  (void)p;
  return 64;
}

typedef struct {
  uint32_t duration, timecode, name_length;
  int is_last, have_crop;
  int32_t crop_x, crop_y;
  uint32_t xsize, ysize;
  int blend_mode;
  uint32_t source, alpha;
  int clamp;
  uint32_t save_as_reference;
} FrameHeader;

EXPORT int JxlDecoderGetFrameHeader(const void *p, FrameHeader *header)
{
  const Decoder *d = p;
  if (!d || !d->have_frame) return DEC_ERROR;
  if (header) {
    memset(header, 0, sizeof *header);
    header->duration = d->frame.duration;
    header->timecode = d->frame.timecode;
    header->name_length = d->frame.name_length;
    header->is_last = d->frame.is_last;
    header->xsize = d->meta.xsize;
    header->ysize = d->meta.ysize;
  }
  return DEC_SUCCESS;
}

EXPORT int JxlDecoderGetFrameName(const void *p, char *name, size_t size)
{
  const Decoder *d = p;
  if (!d || !d->have_frame || !name || size <= d->frame.name_length) return DEC_ERROR;
  if (d->frame.name_length) {
    const uint8_t *cs;
    size_t n;
    int owned = cjd_codestream(d->in, d->in_n, &cs, &n);
    if (owned < 0) return DEC_ERROR;
    size_t base = d->frame.name_base;
    cjd_br bits = {cs + base, n - base, d->frame.name_bit, 0};
    for (uint32_t i = 0; i < d->frame.name_length; i++) name[i] = (char)cjd_u(&bits, 8);
    if (owned) free((void *)cs);
    if (bits.err) return DEC_ERROR;
  }
  name[d->frame.name_length] = 0;
  return DEC_SUCCESS;
}

EXPORT int JxlDecoderSkipCurrentFrame(void *p)
{
  Decoder *d = p;
  if (!d || d->stage != DEC_WRITE_FRAME) return DEC_ERROR;
  dec_finish_frame(d);
  return DEC_SUCCESS;
}

EXPORT void JxlDecoderSkipFrames(void *p, size_t amount)
{
  Decoder *d = p;
  if (d) d->skip_frames += amount < SIZE_MAX - d->skip_frames ? amount : SIZE_MAX - d->skip_frames;
}

EXPORT int JxlDecoderSetCoalescing(void *p, int v)
{
  (void)p;
  (void)v;
  return SUCCESS;
}

EXPORT int JxlDecoderSetKeepOrientation(void *p, int v)
{
  (void)p;
  (void)v;
  return SUCCESS;
}

EXPORT int JxlDecoderSetUnpremultiplyAlpha(void *p, int v)
{
  (void)p;
  (void)v;
  return SUCCESS;
}

EXPORT int JxlDecoderSetRenderSpotcolors(void *p, int v)
{
  (void)p;
  (void)v;
  return SUCCESS;
}

EXPORT int JxlDecoderSetDecompressBoxes(void *p, int v)
{
  (void)p;
  (void)v;
  return SUCCESS;
}

EXPORT int JxlDecoderSetDesiredIntensityTarget(void *p, float v)
{
  (void)p;
  (void)v;
  return SUCCESS;
}

EXPORT int JxlDecoderSetProgressiveDetail(void *p, int v)
{
  (void)p;
  (void)v;
  return SUCCESS;
}

EXPORT int JxlDecoderSetCms(void *p, const void *cms)
{
  (void)p;
  (void)cms;
  return SUCCESS;
}

EXPORT int JxlDecoderFlushImage(void *p)
{
  (void)p;
  return FAIL;
}

#define DEC_UNSUPPORTED(name) \
  EXPORT int name() \
  { \
    return DEC_ERROR; \
  }
DEC_UNSUPPORTED(JxlDecoderExtraChannelBufferSize)
DEC_UNSUPPORTED(JxlDecoderGetBoxSizeContents)
DEC_UNSUPPORTED(JxlDecoderGetBoxSizeRaw)
DEC_UNSUPPORTED(JxlDecoderGetBoxType)
DEC_UNSUPPORTED(JxlDecoderGetExtraChannelBlendInfo)
DEC_UNSUPPORTED(JxlDecoderGetIntendedDownsamplingRatio)
DEC_UNSUPPORTED(JxlDecoderPreviewOutBufferSize)
DEC_UNSUPPORTED(JxlDecoderReleaseBoxBuffer)
DEC_UNSUPPORTED(JxlDecoderReleaseJPEGBuffer)
DEC_UNSUPPORTED(JxlDecoderSetBoxBuffer)
DEC_UNSUPPORTED(JxlDecoderSetExtraChannelBuffer)
DEC_UNSUPPORTED(JxlDecoderSetImageOutBitDepth)
DEC_UNSUPPORTED(JxlDecoderSetJPEGBuffer)
DEC_UNSUPPORTED(JxlDecoderSetMultithreadedImageOutCallback)
DEC_UNSUPPORTED(JxlDecoderSetOutputColorProfile)
DEC_UNSUPPORTED(JxlDecoderSetPreferredColorProfile)
DEC_UNSUPPORTED(JxlDecoderSetPreviewOutBuffer)

/* ---------------------------------------------------------------- colour */

EXPORT void JxlColorEncodingSetToSRGB(void *enc, int is_gray)
{
  memcpy(enc, is_gray ? ce_srgb_gray : ce_srgb, 104);
}

EXPORT void JxlColorEncodingSetToLinearSRGB(void *enc, int is_gray)
{
  memcpy(enc, is_gray ? ce_lin_gray : ce_lin, 104);
}

/* --------------------------------------------------------------- encoder */

typedef struct {
  BasicInfo info;
  int have_info, closed, done, err;
  uint8_t *frame;
  size_t frame_n;
  uint8_t *out;
  size_t out_n, out_pos;
  void *settings;
} Encoder;

typedef struct {
  Encoder *enc;
} FrameSettings;

EXPORT void *JxlEncoderCreate(const void *mm)
{
  (void)mm;
  return calloc(1, sizeof(Encoder));
}

static void enc_clear(Encoder *e)
{
  free(e->frame);
  free(e->out);
  free(e->settings);
  memset(e, 0, sizeof *e);
}

EXPORT void JxlEncoderDestroy(void *p)
{
  if (p) {
    enc_clear(p);
    free(p);
  }
}

EXPORT void JxlEncoderReset(void *p)
{
  if (p) {
    enc_clear(p);
  }
}

EXPORT void JxlEncoderInitBasicInfo(BasicInfo *bi)
{
  memset(bi, 0, sizeof *bi);
  bi->bits = 8;
  bi->orientation = 1;
  bi->num_color_channels = 3;
  bi->tps_numerator = 10;
  bi->tps_denominator = 1;
}

EXPORT void JxlEncoderInitFrameHeader(void *h)
{
  memset(h, 0, 256);
}

EXPORT void JxlEncoderInitBlendInfo(void *b)
{
  memset(b, 0, 20);
}

EXPORT void JxlEncoderInitExtraChannelInfo(int type, void *info)
{
  memset(info, 0, 96);
  *(int *)info = type;
  ((uint32_t *)info)[1] = 8;
}

EXPORT int JxlEncoderSetBasicInfo(void *p, const BasicInfo *bi)
{
  Encoder *e = p;
  if (!e || !bi || !bi->xsize || !bi->ysize || bi->bits != 8 || bi->exp) {
    return FAIL;
  }
  e->info = *bi;
  e->have_info = 1;
  return SUCCESS;
}

EXPORT int JxlEncoderSetColorEncoding(void *p, const void *enc)
{
  return p && enc ? SUCCESS : FAIL;
}

EXPORT void *JxlEncoderFrameSettingsCreate(void *p, const void *src)
{
  Encoder *e = p;
  (void)src;
  if (!e) {
    return NULL;
  }
  if (!e->settings) {
    FrameSettings *fs = calloc(1, sizeof *fs);
    if (!fs) {
      return NULL;
    }
    fs->enc = e;
    e->settings = fs;
  }
  return e->settings;
}

EXPORT int JxlEncoderAddImageFrame(void *p, const PixelFormat *f, const void *buf, size_t size)
{
  FrameSettings *fs = p;
  Encoder *e = fs ? fs->enc : NULL;
  if (!e || !e->have_info || e->closed || e->frame || !fmt_ok(f) || f->data_type != T_UINT8 || !buf) {
    return FAIL;
  }
  uint32_t w = e->info.xsize, h = e->info.ysize;
  size_t rb = row_bytes(f, w);
  if (size < rb * (h - 1) + (size_t)w * f->num_channels) {
    return FAIL;
  }
  uint8_t *rgba = malloc((size_t)w * h * 4);
  if (!rgba) {
    return FAIL;
  }
  for (uint32_t y = 0; y < h; y++) {
    const uint8_t *s = (const uint8_t *)buf + rb * y;
    uint8_t *o = rgba + (size_t)y * w * 4;
    for (uint32_t x = 0; x < w; x++, s += f->num_channels, o += 4) {
      switch (f->num_channels) {
      case 1: o[0] = o[1] = o[2] = s[0]; o[3] = 255; break;
      case 2: o[0] = o[1] = o[2] = s[0]; o[3] = s[1]; break;
      case 3: o[0] = s[0]; o[1] = s[1]; o[2] = s[2]; o[3] = 255; break;
      default: memcpy(o, s, 4); break;
      }
    }
  }
  e->frame = rgba;
  e->frame_n = (size_t)w * h * 4;
  return SUCCESS;
}

EXPORT void JxlEncoderCloseInput(void *p)
{
  Encoder *e = p;
  if (e) {
    e->closed = 1;
  }
}

EXPORT void JxlEncoderCloseFrames(void *p)
{
  JxlEncoderCloseInput(p);
}

EXPORT int JxlEncoderProcessOutput(void *p, uint8_t **next_out, size_t *avail_out)
{
  Encoder *e = p;
  if (!e || !next_out || !avail_out || !e->frame) {
    return FAIL;
  }
  if (!e->done) {
    cats_image img = {e->info.xsize, e->info.ysize, e->frame};
    if (cats_jxl_image_encode(&img, NULL, &e->out, &e->out_n) != CATS_OK) {
      return FAIL;
    }
    e->done = 1;
  }
  size_t n = e->out_n - e->out_pos;
  if (n > *avail_out) {
    n = *avail_out;
  }
  memcpy(*next_out, e->out + e->out_pos, n);
  e->out_pos += n;
  *next_out += n;
  *avail_out -= n;
  return e->out_pos < e->out_n ? 2 : SUCCESS;
}

EXPORT int JxlEncoderGetError(void *p)
{
  (void)p;
  return 0;
}

EXPORT float JxlEncoderDistanceFromQuality(float q)
{
  return q >= 100.0f ? 0.0f : q >= 30.0f ? 0.1f + (100.0f - q) * 0.09f : 6.4f + powf(2.5f, (30.0f - q) / 5.0f) / 6.25f;
}

#define ENC_OK(name) \
  EXPORT int name() \
  { \
    return SUCCESS; \
  }
#define ENC_FAIL(name) \
  EXPORT int name() \
  { \
    return FAIL; \
  }
ENC_OK(JxlEncoderFrameSettingsSetOption)
ENC_OK(JxlEncoderFrameSettingsSetFloatOption)
ENC_OK(JxlEncoderSetFrameLossless)
ENC_OK(JxlEncoderSetFrameDistance)
ENC_OK(JxlEncoderSetExtraChannelDistance)
ENC_OK(JxlEncoderSetFrameBitDepth)
ENC_OK(JxlEncoderSetUpsamplingMode)
ENC_OK(JxlEncoderSetFrameName)
ENC_OK(JxlEncoderSetFrameHeader)
ENC_OK(JxlEncoderSetExtraChannelInfo)
ENC_OK(JxlEncoderSetExtraChannelName)
ENC_OK(JxlEncoderSetExtraChannelBlendInfo)
ENC_OK(JxlEncoderSetParallelRunner)
ENC_OK(JxlEncoderSetCms)
ENC_OK(JxlEncoderSetCodestreamLevel)
ENC_OK(JxlEncoderUseContainer)
ENC_OK(JxlEncoderUseBoxes)
ENC_OK(JxlEncoderAllowExpertOptions)
ENC_OK(JxlEncoderCloseBoxes)
ENC_OK(JxlEncoderFlushInput)
ENC_OK(JxlEncoderCollectStats)
ENC_FAIL(JxlEncoderSetICCProfile)
ENC_FAIL(JxlEncoderAddBox)
ENC_FAIL(JxlEncoderAddChunkedFrame)
ENC_FAIL(JxlEncoderAddJPEGFrame)
ENC_FAIL(JxlEncoderSetExtraChannelBuffer)
ENC_FAIL(JxlEncoderStoreJPEGMetadata)
ENC_FAIL(JxlEncoderSetOutputProcessor)
ENC_FAIL(JxlEncoderSetDebugImageCallback)
ENC_FAIL(JxlEncoderGetRequiredCodestreamLevel)

EXPORT void *JxlEncoderStatsCreate(void)
{
  return NULL;
}

EXPORT void JxlEncoderStatsDestroy(void *p)
{
  (void)p;
}

EXPORT void JxlEncoderStatsGet(void)
{
}

EXPORT void JxlEncoderStatsMerge(void)
{
}

#endif
