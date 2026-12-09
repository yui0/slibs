/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Source-level compatible subset of the libavformat API, written from scratch.
 * MP4 and device demuxers return encoded packets incrementally. Standalone
 * formats such as PNG, WAV and FLAC return the whole file as one packet.
 *
 * Basic usage:
 *	#include <libavformat/avformat.h>
 *	AVFormatContext *ic = NULL;
 *	avformat_open_input(&ic, "in.flac", NULL, NULL);
 *	avformat_find_stream_info(ic, NULL);
 *	AVPacket *pkt = av_packet_alloc();
 *	while (av_read_frame(ic, pkt) >= 0) { ... av_packet_unref(pkt); }
 *	avformat_close_input(&ic);
 *	// link: cc app.c -Llibs -lavformat -lavcodec -lavutil -lm
 */
#ifndef CATS_LIBAVFORMAT_H
#define CATS_LIBAVFORMAT_H
#include "../libavcodec/avcodec.h"
#ifdef __cplusplus
extern "C" {
#endif

#define AVIO_FLAG_READ 1
#define AVIO_FLAG_WRITE 2
#define AVFMT_NOFILE 1
#define AVFMT_FLAG_NONBLOCK 0x0004
#define AVFMT_FLAG_CUSTOM_IO 0x0080
/* Fail MP4 opening if any track cannot be exposed by this demuxer. */
#define AVFMT_FLAG_CATS_STRICT_TRACKS 0x01000000
#define AVIO_SEEKABLE_NORMAL 1
#define AVSEEK_SIZE 0x10000
#define AVSEEK_FORCE 0x20000
#define AVSEEK_FLAG_BACKWARD 1
#define AVSEEK_FLAG_BYTE 2
#define AVSEEK_FLAG_ANY 4
#define AVSEEK_FLAG_FRAME 8

typedef struct AVIOContext {
  uint8_t *buffer;         /* caller-owned in avio_alloc_context() */
  int buffer_size;
  void *opaque;
  int (*read_packet)(void *opaque, uint8_t *buf, int size);
  int (*write_packet)(void *opaque, uint8_t *buf, int size);
  int64_t (*seek)(void *opaque, int64_t offset, int whence);
  int write_flag, seekable, eof_reached, error;
  int64_t pos;
  void *private_file;
} AVIOContext;

typedef struct AVFormatContext AVFormatContext;

typedef struct AVOutputFormat {
  const char *name;
  const char *long_name;
  const char *extensions;
  enum AVCodecID audio_codec;
  enum AVCodecID video_codec;
  int flags;
  int (*write_header)(AVFormatContext *, AVDictionary **);
  int (*write_packet)(AVFormatContext *, AVPacket *);
  int (*write_trailer)(AVFormatContext *);
  void (*close)(AVFormatContext *);
} AVOutputFormat;
typedef struct AVInputFormat {
  const char *name;
  const char *long_name;
  const char *extensions;
  int flags;
  int (*read_header)(AVFormatContext *, AVDictionary **);
  int (*read_packet)(AVFormatContext *, AVPacket *);
  void (*close)(AVFormatContext *);
  int (*read_seek)(AVFormatContext *, int stream, int64_t timestamp, int flags);
} AVInputFormat;

typedef struct AVStream {
  int index;
  AVCodecParameters *codecpar;
  AVRational time_base;
  int64_t duration, start_time, nb_frames;
} AVStream;

struct AVFormatContext {
  const AVInputFormat *iformat;
  const AVOutputFormat *oformat;
  AVIOContext *pb;
  int flags;
  unsigned nb_streams;
  AVStream **streams;
  char *url;
  int64_t duration;        /* AV_TIME_BASE units, 0 if unknown */
  void *priv_data;
  int64_t start_time;     /* AV_TIME_BASE units */
};

AVFormatContext *avformat_alloc_context(void);
const AVInputFormat *av_find_input_format(const char *short_name);
int avformat_open_input(AVFormatContext **ps, const char *url, const AVInputFormat *fmt, AVDictionary **options);
int avformat_find_stream_info(AVFormatContext *ic, AVDictionary **options);
int av_find_best_stream(AVFormatContext *s, enum AVMediaType type, int wanted_stream,
                        int related_stream, const AVCodec **decoder_ret, int flags);
int av_read_frame(AVFormatContext *s, AVPacket *pkt);
int av_seek_frame(AVFormatContext *s, int stream_index, int64_t timestamp, int flags);
/* CATS MP4 extension: advance or seek only this track's packet cursor. */
int cats_avformat_read_track(AVFormatContext *s, int stream_index, AVPacket *pkt);
int cats_avformat_seek_track(AVFormatContext *s, int stream_index, int64_t timestamp, int flags);
void avformat_close_input(AVFormatContext **s);

const AVOutputFormat *av_guess_format(const char *short_name, const char *filename, const char *mime_type);
int avformat_alloc_output_context2(AVFormatContext **ctx, const AVOutputFormat *oformat, const char *format_name, const char *filename);
AVStream *avformat_new_stream(AVFormatContext *s, const AVCodec *c);
int avformat_write_header(AVFormatContext *s, AVDictionary **options);
int av_write_frame(AVFormatContext *s, AVPacket *pkt);
int av_interleaved_write_frame(AVFormatContext *s, AVPacket *pkt);
int av_write_trailer(AVFormatContext *s);
void avformat_free_context(AVFormatContext *s);

int avio_open(AVIOContext **s, const char *url, int flags);
int avio_close(AVIOContext *s);
int avio_closep(AVIOContext **s);
AVIOContext *avio_alloc_context(uint8_t *buffer, int buffer_size, int write_flag, void *opaque,
                                int (*read_packet)(void *, uint8_t *, int),
                                int (*write_packet)(void *, uint8_t *, int),
                                int64_t (*seek)(void *, int64_t, int));
void avio_context_free(AVIOContext **s);
int avio_read(AVIOContext *s, uint8_t *buf, int size);
void avio_write(AVIOContext *s, const uint8_t *buf, int size);
void avio_flush(AVIOContext *s);
int64_t avio_seek(AVIOContext *s, int64_t offset, int whence);
int64_t avio_size(AVIOContext *s);
static inline int64_t avio_tell(AVIOContext *s)
{
  return s ? s->pos : AVERROR(EINVAL);
}
int avio_feof(AVIOContext *s);
void av_dump_format(AVFormatContext *ic, int index, const char *url, int is_output);

unsigned avformat_version(void);

#ifdef __cplusplus
}
#endif
#endif
