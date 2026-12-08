/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Source-level compatible subset of the libavutil API, written from scratch
 * (no ffmpeg header is copied). Struct layouts and enum values are this library's own,
 * so applications must be recompiled against these headers; this is not a binary
 * drop-in for the ffmpeg shared objects.
 *
 * Basic usage:
 *	#include <libavutil/avutil.h>
 *	AVFrame *f = av_frame_alloc();
 *	f->format = AV_PIX_FMT_RGBA; f->width = 64; f->height = 64;
 *	av_frame_get_buffer(f, 0);
 *	av_frame_free(&f);
 *	// link: cc app.c -Llibs -lavutil
 */
#ifndef CATS_LIBAVUTIL_H
#define CATS_LIBAVUTIL_H
#include <stdint.h>
#include <stddef.h>
#include <errno.h>
#ifdef __cplusplus
extern "C" {
#endif

#define LIBAVUTIL_VERSION_MAJOR 59
#define AV_NOPTS_VALUE ((int64_t)0x8000000000000000LL)
#define AV_TIME_BASE 1000000
#define MKTAG(a,b,c,d) ((unsigned)(a)|((unsigned)(b)<<8)|((unsigned)(c)<<16)|((unsigned)(d)<<24))
#define FFERRTAG(a,b,c,d) (-(int)MKTAG(a,b,c,d))
#define AVERROR(e) (-(e))
#define AVUNERROR(e) (-(e))
#define AVERROR_EOF FFERRTAG('E','O','F',' ')
#define AVERROR_INVALIDDATA FFERRTAG('I','N','D','A')
#define AVERROR_DECODER_NOT_FOUND FFERRTAG(0xF8,'D','E','C')
#define AVERROR_ENCODER_NOT_FOUND FFERRTAG(0xF8,'E','N','C')
#define AVERROR_FILTER_NOT_FOUND FFERRTAG(0xF8,'F','I','L')
#define AVERROR_DEMUXER_NOT_FOUND FFERRTAG(0xF8,'D','E','M')
#define AVERROR_MUXER_NOT_FOUND FFERRTAG(0xF8,'M','U','X')
#define AVERROR_OPTION_NOT_FOUND FFERRTAG(0xF8,'O','P','T')
#define AVERROR_STREAM_NOT_FOUND FFERRTAG(0xF8,'S','T','R')
#define AVERROR_PATCHWELCOME FFERRTAG('P','A','W','E')
#define AVERROR_BUG FFERRTAG('B','U','G','!')
#define AVERROR_UNKNOWN FFERRTAG('U','N','K','N')
#define AV_ERROR_MAX_STRING_SIZE 64

enum AVMediaType { AVMEDIA_TYPE_UNKNOWN = -1, AVMEDIA_TYPE_VIDEO, AVMEDIA_TYPE_AUDIO, AVMEDIA_TYPE_DATA };

/* Packed formats only. Decoders always deliver AV_PIX_FMT_RGBA. */
enum AVPixelFormat { AV_PIX_FMT_NONE = -1, AV_PIX_FMT_RGBA, AV_PIX_FMT_RGB24, AV_PIX_FMT_BGRA, AV_PIX_FMT_BGR24, AV_PIX_FMT_GRAY8 };

/* Decoders deliver interleaved S16 (<=16 bit sources) or S32. */
enum AVSampleFormat {
  AV_SAMPLE_FMT_NONE = -1,
  AV_SAMPLE_FMT_U8, AV_SAMPLE_FMT_S16, AV_SAMPLE_FMT_S32, AV_SAMPLE_FMT_FLT, AV_SAMPLE_FMT_DBL,
  AV_SAMPLE_FMT_U8P, AV_SAMPLE_FMT_S16P, AV_SAMPLE_FMT_S32P, AV_SAMPLE_FMT_FLTP, AV_SAMPLE_FMT_DBLP,
  AV_SAMPLE_FMT_NB
};

typedef struct AVRational {
  int num, den;
} AVRational;
typedef struct AVDictionary AVDictionary;

#define AV_NUM_DATA_POINTERS 8
typedef struct AVFrame {
  uint8_t *data[AV_NUM_DATA_POINTERS];
  int linesize[AV_NUM_DATA_POINTERS];
  uint8_t **extended_data;
  int width, height;
  int nb_samples;
  int format;                /* enum AVPixelFormat or enum AVSampleFormat */
  int sample_rate;
  int channels;
  int64_t pts;
  int key_frame;
  void *opaque_buf;          /* owned buffer, released by av_frame_unref */
  uint64_t channel_layout;
  AVRational sample_aspect_ratio;
} AVFrame;

#define AV_PKT_FLAG_KEY 1
#define AV_PKT_FLAG_CATS_RAW_PCM 0x00010000
typedef struct AVPacket {
  uint8_t *data;
  int size;
  int64_t pts, dts, duration;
  int stream_index;
  int flags;
  void *opaque_buf;          /* owned buffer, released by av_packet_unref */
  int64_t pos;
} AVPacket;

#define AV_LOG_QUIET (-8)
#define AV_LOG_ERROR 16
#define AV_LOG_WARNING 24
#define AV_LOG_INFO 32
#define AV_LOG_DEBUG 48

void *av_malloc(size_t size);
void *av_mallocz(size_t size);
void *av_realloc(void *ptr, size_t size);
void av_free(void *ptr);
void av_freep(void *ptr);
char *av_strdup(const char *s);

AVFrame *av_frame_alloc(void);
void av_frame_free(AVFrame **frame);
void av_frame_unref(AVFrame *frame);
int av_frame_get_buffer(AVFrame *frame, int align);   /* needs format + (width,height | nb_samples,channels) */
int av_frame_make_writable(AVFrame *frame);

AVPacket *av_packet_alloc(void);
void av_packet_free(AVPacket **pkt);
void av_packet_unref(AVPacket *pkt);
int av_new_packet(AVPacket *pkt, int size);
int av_packet_from_data(AVPacket *pkt, uint8_t *data, int size);   /* adopts a buffer from av_malloc */

#define AV_CH_FRONT_LEFT 0x1ULL
#define AV_CH_FRONT_RIGHT 0x2ULL
#define AV_CH_FRONT_CENTER 0x4ULL
#define AV_CH_LOW_FREQUENCY 0x8ULL
#define AV_CH_BACK_LEFT 0x10ULL
#define AV_CH_BACK_RIGHT 0x20ULL
#define AV_CH_LAYOUT_MONO (AV_CH_FRONT_CENTER)
#define AV_CH_LAYOUT_STEREO (AV_CH_FRONT_LEFT | AV_CH_FRONT_RIGHT)
#define AV_CH_LAYOUT_5POINT1 (AV_CH_FRONT_LEFT | AV_CH_FRONT_RIGHT | AV_CH_FRONT_CENTER | AV_CH_LOW_FREQUENCY | AV_CH_BACK_LEFT | AV_CH_BACK_RIGHT)
int av_get_channel_layout_nb_channels(uint64_t channel_layout);
int64_t av_get_default_channel_layout(int nb_channels);

int av_get_bytes_per_sample(enum AVSampleFormat fmt);
int av_sample_fmt_is_planar(enum AVSampleFormat fmt);
enum AVSampleFormat av_get_packed_sample_fmt(enum AVSampleFormat fmt);
const char *av_get_sample_fmt_name(enum AVSampleFormat fmt);
const char *av_get_pix_fmt_name(enum AVPixelFormat fmt);
int av_pix_fmt_bytes_per_pixel(enum AVPixelFormat fmt);    /* this library's own helper */
int av_image_get_buffer_size(enum AVPixelFormat fmt, int width, int height, int align);

int av_strerror(int errnum, char *errbuf, size_t errbuf_size);
void av_log(void *avcl, int level, const char *fmt, ...);
void av_log_set_level(int level);
int av_log_get_level(void);

int64_t av_rescale_q(int64_t a, AVRational bq, AVRational cq);
int64_t av_rescale(int64_t a, int64_t b, int64_t c);
static inline double av_q2d(AVRational a)
{
  return a.num / (double)a.den;
}
static inline AVRational av_make_q(int num, int den)
{
  AVRational r;
  r.num = num;
  r.den = den;
  return r;
}
static inline AVRational av_inv_q(AVRational q)
{
  AVRational r;
  r.num = q.den;
  r.den = q.num;
  return r;
}

unsigned avutil_version(void);
const char *av_version_info(void);

#ifdef __cplusplus
}
#endif
#endif
