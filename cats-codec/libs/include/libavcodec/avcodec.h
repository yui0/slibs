/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Source-level compatible subset of the libavcodec API (send/receive model), written
 * from scratch on top of the cats_*.h codecs. Images and audio only.
 *
 * Whole-stream semantics: every codec here encodes/decodes a complete file image.
 *   decode image : one packet (the file)  -> one RGBA AVFrame
 *   decode audio : one packet (the file)  -> one AVFrame holding all samples
 *   encode image : one AVFrame            -> one packet (the file)
 *   encode audio : frames are collected; send_frame(NULL) -> one packet (the file)
 *
 * Basic usage:
 *	#include <libavcodec/avcodec.h>
 *	const AVCodec *c = avcodec_find_encoder(AV_CODEC_ID_PNG);
 *	AVCodecContext *ctx = avcodec_alloc_context3(c);
 *	ctx->width = w; ctx->height = h; ctx->pix_fmt = AV_PIX_FMT_RGBA;
 *	avcodec_open2(ctx, c, NULL);
 *	avcodec_send_frame(ctx, frame);
 *	AVPacket *pkt = av_packet_alloc();
 *	if (avcodec_receive_packet(ctx, pkt) == 0) { ... pkt->data, pkt->size ... }
 *	// link: cc app.c -Llibs -lavcodec -lavutil -lm
 */
#ifndef CATS_LIBAVCODEC_H
#define CATS_LIBAVCODEC_H
#include "../libavutil/avutil.h"
#ifdef __cplusplus
extern "C" {
#endif

enum AVCodecID {
  AV_CODEC_ID_NONE = 0,
  AV_CODEC_ID_PNG, AV_CODEC_ID_MJPEG, AV_CODEC_ID_GIF, AV_CODEC_ID_BMP, AV_CODEC_ID_TARGA,
  AV_CODEC_ID_TIFF, AV_CODEC_ID_PPM, AV_CODEC_ID_QOI, AV_CODEC_ID_WEBP, AV_CODEC_ID_JPEGXL,
  AV_CODEC_ID_PCM_S16LE,   /* WAV */
  AV_CODEC_ID_PCM_S16BE,   /* CAF */
  AV_CODEC_ID_FLAC, AV_CODEC_ID_ALAC, AV_CODEC_ID_WAVPACK, AV_CODEC_ID_TTA, AV_CODEC_ID_AAC,
  AV_CODEC_ID_AC3, AV_CODEC_ID_WMAV2, AV_CODEC_ID_MP3, AV_CODEC_ID_VORBIS, AV_CODEC_ID_QOA, AV_CODEC_ID_DDS, AV_CODEC_ID_EAC3, AV_CODEC_ID_H264, AV_CODEC_ID_JPEG2000, AV_CODEC_ID_AV1,
  AV_CODEC_ID_HEVC, AV_CODEC_ID_HEIC, AV_CODEC_ID_DNG
};

#define AV_CODEC_CAP_DELAY (1 << 5)
#define AV_INPUT_BUFFER_PADDING_SIZE 64
typedef struct AVCodec {
  const char *name;
  const char *long_name;
  enum AVMediaType type;
  enum AVCodecID id;
  int capabilities;
} AVCodec;

typedef struct AVCodecParameters {
  enum AVMediaType codec_type;
  enum AVCodecID codec_id;
  int format;              /* AVPixelFormat or AVSampleFormat */
  int64_t bit_rate;
  int width, height;
  int sample_rate;
  int channels;
  uint8_t *extradata;
  int extradata_size;
} AVCodecParameters;

typedef struct AVCodecContext {
  const AVCodec *codec;
  enum AVMediaType codec_type;
  enum AVCodecID codec_id;
  int64_t bit_rate;        /* encoders: target bit/s for lossy audio */
  int global_quality;      /* encoders: 1-100 for JPEG/WebP (0 = codec default) */
  int width, height;
  enum AVPixelFormat pix_fmt;
  AVRational time_base;
  int sample_rate;
  int channels;
  enum AVSampleFormat sample_fmt;
  void *priv_data;
  uint8_t *extradata;
  int extradata_size;
} AVCodecContext;

const AVCodec *avcodec_find_decoder(enum AVCodecID id);
const AVCodec *avcodec_find_encoder(enum AVCodecID id);
const AVCodec *avcodec_find_decoder_by_name(const char *name);
const AVCodec *avcodec_find_encoder_by_name(const char *name);
const AVCodec *av_codec_iterate(void **opaque);
int av_codec_is_encoder(const AVCodec *codec);
int av_codec_is_decoder(const AVCodec *codec);
const char *avcodec_get_name(enum AVCodecID id);

AVCodecContext *avcodec_alloc_context3(const AVCodec *codec);
void avcodec_free_context(AVCodecContext **ctx);
int avcodec_open2(AVCodecContext *ctx, const AVCodec *codec, AVDictionary **options);
int avcodec_close(AVCodecContext *ctx);
AVCodecParameters *avcodec_parameters_alloc(void);
void avcodec_parameters_free(AVCodecParameters **par);
int avcodec_parameters_copy(AVCodecParameters *dst, const AVCodecParameters *src);
int avcodec_parameters_to_context(AVCodecContext *ctx, const AVCodecParameters *par);
int avcodec_parameters_from_context(AVCodecParameters *par, const AVCodecContext *ctx);

int avcodec_send_packet(AVCodecContext *ctx, const AVPacket *pkt);   /* NULL = flush */
int avcodec_receive_frame(AVCodecContext *ctx, AVFrame *frame);
int avcodec_send_frame(AVCodecContext *ctx, const AVFrame *frame);   /* NULL = flush */
int avcodec_receive_packet(AVCodecContext *ctx, AVPacket *pkt);
void avcodec_flush_buffers(AVCodecContext *ctx);

/* This library's own helper (used by libavformat): identify a whole file by content. */
int avcodec_probe_data(const uint8_t *data, size_t size, const char *filename, AVCodecParameters *par);

unsigned avcodec_version(void);
const char *avcodec_configuration(void);

#ifdef __cplusplus
}
#endif
#endif
