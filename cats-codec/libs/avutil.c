/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libavutil-compatible subset: memory, AVFrame/AVPacket, sample/pixel format helpers,
 * error strings, logging and rational arithmetic. Written from scratch.
 *
 * Basic usage:
 *	cc -c libs/avutil.c -Ilibs/include        // or: make -C libs
 *	cc app.c libs/libavutil.a -Ilibs/include
 */
#include <inttypes.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "libavutil/opt.h"
#include "libavutil/dict.h"

void *av_malloc(size_t size)
{
  return malloc(size ? size : 1);
}
void *av_mallocz(size_t size)
{
  return calloc(1, size ? size : 1);
}
void *av_realloc(void *ptr, size_t size)
{
  return realloc(ptr, size ? size : 1);
}
void av_free(void *ptr)
{
  free(ptr);
}
void av_freep(void *ptr)
{
  void **p = (void **)ptr;
  free(*p);
  *p = NULL;
}
char *av_strdup(const char *s)
{
  size_t n;
  char *d;
  if (!s) {
    return NULL;
  }
  n = strlen(s) + 1;
  d = (char *)malloc(n);
  if (d) {
    memcpy(d, s, n);
  }
  return d;
}

/* ---- frames ---- */
AVFrame *av_frame_alloc(void)
{
  AVFrame *f = (AVFrame *)calloc(1, sizeof *f);
  if (f) {
    f->format = -1;
    f->pts = AV_NOPTS_VALUE;
    f->extended_data = f->data;
  }
  return f;
}
void av_frame_unref(AVFrame *f)
{
  if (!f) {
    return;
  }
  free(f->opaque_buf);
  memset(f, 0, sizeof *f);
  f->format = -1;
  f->pts = AV_NOPTS_VALUE;
  f->extended_data = f->data;
}
void av_frame_free(AVFrame **f)
{
  if (!f || !*f) {
    return;
  }
  av_frame_unref(*f);
  free(*f);
  *f = NULL;
}
int av_pix_fmt_bytes_per_pixel(enum AVPixelFormat fmt)
{
  switch (fmt) {
  case AV_PIX_FMT_RGBA:
  case AV_PIX_FMT_BGRA:
    return 4;
  case AV_PIX_FMT_RGB24:
  case AV_PIX_FMT_BGR24:
    return 3;
  case AV_PIX_FMT_GRAY8:
    return 1;
  default:
    return 0;
  }
}
int av_sample_fmt_is_planar(enum AVSampleFormat fmt)
{
  return fmt >= AV_SAMPLE_FMT_U8P && fmt < AV_SAMPLE_FMT_NB;
}
enum AVSampleFormat av_get_packed_sample_fmt(enum AVSampleFormat fmt)
{
  if (av_sample_fmt_is_planar(fmt))
    return fmt - AV_SAMPLE_FMT_U8P;
  return fmt >= 0 && fmt < AV_SAMPLE_FMT_U8P ? fmt : AV_SAMPLE_FMT_NONE;
}
int av_get_bytes_per_sample(enum AVSampleFormat fmt)
{
  switch (av_get_packed_sample_fmt(fmt)) {
  case AV_SAMPLE_FMT_U8:
    return 1;
  case AV_SAMPLE_FMT_S16:
    return 2;
  case AV_SAMPLE_FMT_S32:
  case AV_SAMPLE_FMT_FLT:
    return 4;
  case AV_SAMPLE_FMT_DBL:
    return 8;
  default:
    return 0;
  }
}
const char *av_get_sample_fmt_name(enum AVSampleFormat fmt)
{
  static const char *n[] = {"u8", "s16", "s32", "flt", "dbl", "u8p", "s16p", "s32p", "fltp", "dblp"};
  return fmt >= 0 && fmt < AV_SAMPLE_FMT_NB ? n[fmt] : NULL;
}
const char *av_get_pix_fmt_name(enum AVPixelFormat fmt)
{
  static const char *n[] = {"rgba", "rgb24", "bgra", "bgr24", "gray"};
  return fmt >= 0 && fmt < 5 ? n[fmt] : NULL;
}
int av_image_get_buffer_size(enum AVPixelFormat fmt, int w, int h, int align)
{
  int bpp = av_pix_fmt_bytes_per_pixel(fmt);
  int64_t stride;
  if (!bpp || w <= 0 || h <= 0) {
    return AVERROR(EINVAL);
  }
  if (align < 1) {
    align = 1;
  }
  stride = ((int64_t)w * bpp + align - 1) / align * align;
  if (stride > INT_MAX / h)
    return AVERROR(EINVAL);
  return (int)stride * h;
}
int av_frame_get_buffer(AVFrame *f, int align)
{
  size_t n;
  int planes = 1;
  if (!f || f->opaque_buf) {
    return AVERROR(EINVAL);
  }
  if (f->width > 0 && f->height > 0) {
    int bytes = av_image_get_buffer_size(f->format, f->width, f->height, align);
    if (bytes < 0)
      return bytes;
    f->linesize[0] = bytes / f->height;
    n = (size_t)bytes;
  } else if (f->nb_samples > 0) {
    if (!f->channels)
      f->channels = av_get_channel_layout_nb_channels(f->channel_layout);
    if (f->channels <= 0 || (f->channel_layout &&
        f->channels != av_get_channel_layout_nb_channels(f->channel_layout)))
      return AVERROR(EINVAL);
    int bps = av_get_bytes_per_sample((enum AVSampleFormat)f->format);
    int planar = av_sample_fmt_is_planar((enum AVSampleFormat)f->format);
    int64_t stride;
    planes = planar ? f->channels : 1;
    if (!bps || planes > AV_NUM_DATA_POINTERS)
      return AVERROR(EINVAL);
    if (f->nb_samples > INT_MAX / bps / (planar ? 1 : f->channels))
      return AVERROR(EINVAL);
    stride = (int64_t)f->nb_samples * (planar ? 1 : f->channels) * bps;
    if (planar && align > 1)
      stride = (stride + align - 1) / align * align;
    if (stride > INT_MAX || (uint64_t)stride > (SIZE_MAX - 64) / planes)
      return AVERROR(EINVAL);
    f->linesize[0] = (int)stride;
    n = (size_t)stride * planes;
  } else {
    return AVERROR(EINVAL);
  }
  f->opaque_buf = calloc(1, n + 64);
  if (!f->opaque_buf) {
    return AVERROR(ENOMEM);
  }
  for (int i = 0; i < planes; i++)
    f->data[i] = (uint8_t *)f->opaque_buf + (size_t)i * f->linesize[0];
  f->extended_data = f->data;
  return 0;
}
int av_frame_make_writable(AVFrame *f)
{
  return f && f->data[0] ? 0 : AVERROR(EINVAL);
}

/* ---- packets ---- */
AVPacket *av_packet_alloc(void)
{
  AVPacket *p = (AVPacket *)calloc(1, sizeof *p);
  if (p) {
    p->pts = p->dts = AV_NOPTS_VALUE;
    p->pos = -1;
  }
  return p;
}
void av_packet_unref(AVPacket *p)
{
  if (!p) {
    return;
  }
  free(p->opaque_buf);
  memset(p, 0, sizeof *p);
  p->pts = p->dts = AV_NOPTS_VALUE;
  p->pos = -1;
}
void av_packet_free(AVPacket **p)
{
  if (!p || !*p) {
    return;
  }
  av_packet_unref(*p);
  free(*p);
  *p = NULL;
}
int av_new_packet(AVPacket *p, int size)
{
  uint8_t *b;
  if (!p || size < 0) {
    return AVERROR(EINVAL);
  }
  b = (uint8_t *)calloc(1, (size_t)size + 64);
  if (!b) {
    return AVERROR(ENOMEM);
  }
  av_packet_unref(p);
  p->opaque_buf = p->data = b;
  p->size = size;
  return 0;
}
int av_packet_from_data(AVPacket *p, uint8_t *data, int size)
{
  if (!p || !data || size < 0) {
    return AVERROR(EINVAL);
  }
  av_packet_unref(p);
  p->opaque_buf = p->data = data;
  p->size = size;
  return 0;
}

/* ---- channel layouts ---- */
int av_get_channel_layout_nb_channels(uint64_t l)
{
  int n = 0;
  while (l) {
    n += (int)(l & 1);
    l >>= 1;
  }
  return n;
}
int64_t av_get_default_channel_layout(int n)
{
  switch (n) {
  case 1:
    return (int64_t)AV_CH_LAYOUT_MONO;
  case 2:
    return (int64_t)AV_CH_LAYOUT_STEREO;
  case 6:
    return (int64_t)AV_CH_LAYOUT_5POINT1;
  default:
    return n > 0 && n < 63 ? (int64_t)((1ULL << n) - 1) : 0;
  }
}

/* ---- errors, log ---- */
int av_strerror(int e, char *buf, size_t n)
{
  const char *m = NULL;
  if (e == AVERROR_EOF) {
    m = "End of file";
  } else if (e == AVERROR_INVALIDDATA) {
    m = "Invalid data found when processing input";
  } else if (e == AVERROR_FILTER_NOT_FOUND) {
    m = "Filter not found";
  } else if (e == AVERROR_DECODER_NOT_FOUND) {
    m = "Decoder not found";
  } else if (e == AVERROR_ENCODER_NOT_FOUND) {
    m = "Encoder not found";
  } else if (e == AVERROR_DEMUXER_NOT_FOUND) {
    m = "Demuxer not found";
  } else if (e == AVERROR_MUXER_NOT_FOUND) {
    m = "Muxer not found";
  } else if (e == AVERROR_STREAM_NOT_FOUND) {
    m = "Stream not found";
  } else if (e == AVERROR_PATCHWELCOME) {
    m = "Not yet implemented in this library";
  } else if (e == AVERROR_BUG) {
    m = "Internal bug";
  } else if (e == AVERROR_UNKNOWN) {
    m = "Unknown error occurred";
  } else if (e < 0) {
    m = strerror(AVUNERROR(e));
  }
  if (!buf || !n) {
    return -1;
  }
  if (!m) {
    snprintf(buf, n, "Error number %d occurred", e);
    return -1;
  }
  snprintf(buf, n, "%s", m);
  return 0;
}
static int log_level = AV_LOG_INFO;
void av_log_set_level(int l)
{
  log_level = l;
}
int av_log_get_level(void)
{
  return log_level;
}
void av_log(void *c, int level, const char *fmt, ...)
{
  va_list ap;
  (void)c;
  if (level > log_level) {
    return;
  }
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
}

/* ---- arithmetic ---- */
int64_t av_rescale(int64_t a, int64_t b, int64_t c)
{
  /* round to nearest, away from zero on ties; uses 128-bit when available */
#ifdef __SIZEOF_INT128__
  __int128 v = (__int128)a * b;
  if (c == 0) {
    return AV_NOPTS_VALUE;
  }
  v += v < 0 ? -(c / 2) : c / 2;
  return (int64_t)(v / c);
#else
  double v = (double)a * (double)b / (double)c;
  return (int64_t)(v < 0 ? v - 0.5 : v + 0.5);
#endif
}
int64_t av_rescale_q(int64_t a, AVRational bq, AVRational cq)
{
  return av_rescale(a, (int64_t)bq.num * cq.den, (int64_t)bq.den * cq.num);
}
unsigned avutil_version(void)
{
  return LIBAVUTIL_VERSION_MAJOR << 16;
}
const char *av_version_info(void)
{
  return "cats-libav 0.1 (cats-codec-lib)";
}

static const AVOption *find_integer_option(void *obj, const char *name)
{
  const AVClass *class;
  if (!obj || !name)
    return NULL;
  memcpy(&class, obj, sizeof class);
  if (class && class->option) {
    for (const AVOption *opt = class->option; opt->name; opt++) {
      if (!strcmp(opt->name, name))
        return opt;
    }
  }
  return NULL;
}

int av_opt_set_int(void *obj, const char *name, int64_t value, int search_flags)
{
  const AVOption *opt = find_integer_option(obj, name);
  (void)search_flags;
  if (!opt)
    return AVERROR_OPTION_NOT_FOUND;
  if (value < opt->min || value > opt->max)
    return AVERROR(ERANGE);
  memcpy((uint8_t *)obj + opt->offset, &value, sizeof value);
  return 0;
}

int av_opt_get_int(void *obj, const char *name, int search_flags, int64_t *value)
{
  const AVOption *opt = find_integer_option(obj, name);
  (void)search_flags;
  if (!value)
    return AVERROR(EINVAL);
  if (!opt)
    return AVERROR_OPTION_NOT_FOUND;
  memcpy(value, (uint8_t *)obj + opt->offset, sizeof *value);
  return 0;
}

int av_opt_set_sample_fmt(void *obj, const char *name, enum AVSampleFormat fmt, int search_flags)
{
  if (!av_get_bytes_per_sample(fmt))
    return AVERROR(EINVAL);
  return av_opt_set_int(obj, name, fmt, search_flags);
}

struct AVDictionary {
  AVDictionaryEntry *entries;
  int count;
};

AVDictionaryEntry *av_dict_get(const AVDictionary *dict, const char *key,
                               const AVDictionaryEntry *previous, int flags)
{
  size_t prefix;
  int start = 0;
  if (!dict || !key)
    return NULL;
  if (previous) {
    while (start < dict->count && &dict->entries[start] != previous)
      start++;
    if (start == dict->count)
      return NULL;
    start++;
  }
  prefix = strlen(key);
  for (int i = start; i < dict->count; i++) {
    AVDictionaryEntry *entry = &dict->entries[i];
    int equal = flags & AV_DICT_MATCH_CASE ? !strncmp(entry->key, key, prefix)
                                           : !strncasecmp(entry->key, key, prefix);
    if (equal && ((flags & AV_DICT_IGNORE_SUFFIX) || !entry->key[prefix]))
      return entry;
  }
  return NULL;
}

int av_dict_set(AVDictionary **dict, const char *key, const char *value, int flags)
{
  AVDictionaryEntry *existing, *entries;
  char *new_value, *new_key;
  if (!dict || !key || (flags & ~(AV_DICT_MATCH_CASE | AV_DICT_IGNORE_SUFFIX |
                                 AV_DICT_DONT_OVERWRITE | AV_DICT_APPEND)))
    return AVERROR(EINVAL);
  existing = av_dict_get(*dict, key, NULL, flags);
  if (existing && (flags & AV_DICT_DONT_OVERWRITE))
    return 0;
  if (!value) {
    if (existing) {
      AVDictionary *d = *dict;
      size_t index = (size_t)(existing - d->entries);
      av_free(existing->key);
      av_free(existing->value);
      --d->count;
      memmove(existing, existing + 1, (d->count - index) * sizeof(*existing));
      if (!d->count)
        av_dict_free(dict);
    }
    return 0;
  }
  if (existing) {
    if (flags & AV_DICT_APPEND) {
      size_t original = strlen(existing->value), add = strlen(value);
      if (add >= SIZE_MAX - original)
        return AVERROR(ENOMEM);
      new_value = av_malloc(original + add + 1);
      if (new_value) {
        memcpy(new_value, existing->value, original);
        memcpy(new_value + original, value, add + 1);
      }
    } else
      new_value = av_strdup(value);
    if (!new_value)
      return AVERROR(ENOMEM);
    av_free(existing->value);
    existing->value = new_value;
    return 0;
  }
  if (*dict && (size_t)(*dict)->count >= INT_MAX / sizeof(*entries))
    return AVERROR(ENOMEM);
  new_key = av_strdup(key);
  new_value = av_strdup(value);
  if (!new_key || !new_value)
    goto nomem;
  if (!*dict) {
    *dict = av_mallocz(sizeof(**dict));
    if (!*dict)
      goto nomem;
  }
  entries = av_realloc((*dict)->entries, ((*dict)->count + 1) * sizeof(*entries));
  if (!entries) {
    if (!(*dict)->count)
      av_dict_free(dict);
    goto nomem;
  }
  (*dict)->entries = entries;
  entries[(*dict)->count++] = (AVDictionaryEntry){new_key, new_value};
  return 0;
nomem:
  av_free(new_key);
  av_free(new_value);
  return AVERROR(ENOMEM);
}

int av_dict_set_int(AVDictionary **dict, const char *key, int64_t value, int flags)
{
  char text[32];
  snprintf(text, sizeof text, "%" PRId64, value);
  return av_dict_set(dict, key, text, flags);
}

int av_dict_count(const AVDictionary *dict)
{
  return dict ? dict->count : 0;
}

void av_dict_free(AVDictionary **dict)
{
  if (dict && *dict) {
    for (int i = 0; i < (*dict)->count; i++) {
      av_free((*dict)->entries[i].key);
      av_free((*dict)->entries[i].value);
    }
    av_free((*dict)->entries);
    av_freep(dict);
  }
}
