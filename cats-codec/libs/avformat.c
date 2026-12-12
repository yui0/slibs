/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libavformat-compatible subset: one-stream "raw" demux/mux where the container is the
 * codec's own file format. The input is read into memory and identified by content.
 *
 * Basic usage:
 *	cc -c libs/avformat.c -Ilibs/include         // or: make -C libs
 *	cc app.c libs/libavformat.a libs/libavcodec.a libs/libavutil.a -Ilibs/include -lm
 */
#ifndef _FILE_OFFSET_BITS
#define _FILE_OFFSET_BITS 64
#endif
#include <stdio.h>
#include <sys/types.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "libavformat/avformat.h"
#include "cats_aac.h"
#include "cats_hevc.h"
#include "libcats/codec.h"

static const AVInputFormat cats_wav_demuxer;
static const AVInputFormat cats_mov_demuxer;
static const AVOutputFormat cats_mp4_muxer;
static int cats_wav_open(AVFormatContext *ctx);
static int cats_mov_open(AVFormatContext *ctx, uint8_t *data, size_t size);
static int cats_mov_open_seekable(AVFormatContext *ctx);

typedef struct {
  uint8_t *data;
  size_t size;
  int delivered;
  int header_done;
  int stream_info_done;
} Priv;

static AVOutputFormat OFMT[32];
static const AVInputFormat IFMT = {.name = "cats", .long_name = "CATS single-stream file", .extensions = ""};
static const AVInputFormat *input_device;
static const AVOutputFormat *output_device;

void cats_register_device_formats(const AVInputFormat *input, const AVOutputFormat *output)
{
  __atomic_store_n(&input_device, input, __ATOMIC_RELEASE);
  __atomic_store_n(&output_device, output, __ATOMIC_RELEASE);
}

const AVInputFormat *av_find_input_format(const char *name)
{
  const AVInputFormat *device = __atomic_load_n(&input_device, __ATOMIC_ACQUIRE);
  if (!name)
    return NULL;
  if (device && !strcmp(name, device->name))
    return device;
  if (!strcmp(name, "wav"))
    return &cats_wav_demuxer;
  const char *aliases = cats_mov_demuxer.name;
  size_t size = strlen(name);
  while (*aliases) {
    size_t length = strcspn(aliases, ",");
    if (!strncmp(aliases, name, size) && (size == length || !strcmp(aliases, name)))
      return &cats_mov_demuxer;
    aliases += length;
    if (*aliases)
      aliases++;
  }
  return !strcmp(name, IFMT.name) ? &IFMT : NULL;
}
static int ofmt_ready, nofmt;

static const char *EXTS[][2] = {
  {"png", "png"}, {"mjpeg", "jpg,jpeg"}, {"gif", "gif"}, {"bmp", "bmp"}, {"targa", "tga"}, {"tiff", "tif,tiff"},
  {"ppm", "ppm,pnm,pgm"}, {"qoi", "qoi"}, {"webp", "webp"}, {"jpegxl", "jxl"}, {"dds", "dds"},
  {"wav", "wav"}, {"caf", "caf"}, {"flac", "flac"}, {"ipod", "m4a"}, {"wv", "wv"}, {"tta", "tta"}, {"adts", "aac"},
  {"ac3", "ac3"}, {"eac3", "eac3,ec3"}, {"asf", "wma"}, {"mp3", "mp3"}, {"ogg", "ogg,oga"}, {"qoa", "qoa"},
  {"jp2", "jp2"}
};
static const enum AVCodecID IDS[] = {
  AV_CODEC_ID_PNG, AV_CODEC_ID_MJPEG, AV_CODEC_ID_GIF, AV_CODEC_ID_BMP, AV_CODEC_ID_TARGA, AV_CODEC_ID_TIFF,
  AV_CODEC_ID_PPM, AV_CODEC_ID_QOI, AV_CODEC_ID_WEBP, AV_CODEC_ID_JPEGXL, AV_CODEC_ID_DDS,
  AV_CODEC_ID_PCM_S16LE, AV_CODEC_ID_PCM_S16BE, AV_CODEC_ID_FLAC, AV_CODEC_ID_ALAC, AV_CODEC_ID_WAVPACK, AV_CODEC_ID_TTA,
  AV_CODEC_ID_AAC, AV_CODEC_ID_AC3, AV_CODEC_ID_EAC3, AV_CODEC_ID_WMAV2, AV_CODEC_ID_MP3, AV_CODEC_ID_VORBIS, AV_CODEC_ID_QOA,
  AV_CODEC_ID_JPEG2000
};
static void init_ofmt(void)
{
  int k, n = (int)(sizeof IDS / sizeof IDS[0]);
  if (ofmt_ready) {
    return;
  }
  for (k = 0; k < n; k++) {
    AVOutputFormat *o = &OFMT[nofmt];
    const AVCodec *codec = avcodec_find_encoder(IDS[k]);
    if (!codec) {
      continue;
    }
    o->name = EXTS[k][0];
    o->long_name = avcodec_get_name(IDS[k]);
    o->extensions = EXTS[k][1];
    if (codec->type == AVMEDIA_TYPE_VIDEO) {
      o->video_codec = IDS[k];
    } else {
      o->audio_codec = IDS[k];
    }
    nofmt++;
  }
  ofmt_ready = 1;
}
static int ext_in(const char *list, const char *fn)
{
  const char *dot = fn ? strrchr(fn, '.') : NULL;
  size_t n;
  if (!dot) {
    return 0;
  }
  dot++;
  n = strlen(dot);
  while (*list) {
    const char *q = strchr(list, ',');
    size_t l = q ? (size_t)(q - list) : strlen(list);
    if (l == n && !strncasecmp(list, dot, l)) {
      return 1;
    }
    if (!q) {
      break;
    }
    list = q + 1;
  }
  return 0;
}
const AVOutputFormat *av_guess_format(const char *short_name, const char *filename, const char *mime)
{
  int k;
  const AVOutputFormat *device = __atomic_load_n(&output_device, __ATOMIC_ACQUIRE);
  (void)mime;
  if (short_name && device && !strcmp(short_name, device->name))
    return device;
  if (short_name ? !strcmp(short_name, cats_mp4_muxer.name) : ext_in("mp4", filename))
    return &cats_mp4_muxer;
  init_ofmt();
  for (k = 0; k < nofmt; k++) {
    if (short_name ? !strcmp(OFMT[k].name, short_name) : ext_in(OFMT[k].extensions, filename)) {
      return &OFMT[k];
    }
  }
  return NULL;
}

/* ---- avio ---- */
int avio_open(AVIOContext **s, const char *url, int flags)
{
  AVIOContext *c;
  FILE *file;
  if (!s || !url || (flags != AVIO_FLAG_READ && flags != AVIO_FLAG_WRITE))
    return AVERROR(EINVAL);
  *s = NULL;
  c = av_mallocz(sizeof *c);
  if (!c)
    return AVERROR(ENOMEM);
  c->write_flag = flags == AVIO_FLAG_WRITE;
  file = fopen(url, c->write_flag ? "wb" : "rb");
  if (!file) {
    int err = errno;
    av_free(c);
    return AVERROR(err ? err : EIO);
  }
  c->private_file = file;
  if (ftello(file) >= 0)
    c->seekable = AVIO_SEEKABLE_NORMAL;
  *s = c;
  return 0;
}

AVIOContext *avio_alloc_context(uint8_t *buffer, int buffer_size, int write_flag, void *opaque,
                                int (*read_packet)(void *, uint8_t *, int),
                                int (*write_packet)(void *, uint8_t *, int),
                                int64_t (*seek)(void *, int64_t, int))
{
  AVIOContext *c;
  if (!buffer || buffer_size <= 0 || (write_flag ? !write_packet : !read_packet))
    return NULL;
  c = av_mallocz(sizeof *c);
  if (c) {
    c->buffer = buffer;
    c->buffer_size = buffer_size;
    c->write_flag = write_flag != 0;
    c->opaque = opaque;
    c->read_packet = read_packet;
    c->write_packet = write_packet;
    c->seek = seek;
    c->seekable = seek ? AVIO_SEEKABLE_NORMAL : 0;
  }
  return c;
}

void avio_context_free(AVIOContext **s)
{
  if (s)
    av_freep(s);
}

int avio_close(AVIOContext *s)
{
  int ret;
  if (!s)
    return 0;
  ret = s->error;
  if (s->private_file && fclose(s->private_file) && ret >= 0)
    ret = AVERROR(EIO);
  avio_context_free(&s);
  return ret;
}

int avio_closep(AVIOContext **s)
{
  int ret = 0;
  if (s) {
    ret = avio_close(*s);
    *s = NULL;
  }
  return ret;
}

static int read_chunk(AVIOContext *s, uint8_t *buf, int size)
{
  int got;
  if (s->private_file) {
    FILE *file = s->private_file;
    got = (int)fread(buf, 1, (size_t)size, file);
    if (!got && ferror(file))
      return AVERROR(EIO);
  } else {
    if (size > s->buffer_size)
      size = s->buffer_size;
    got = s->read_packet(s->opaque, buf, size);
    if (got > size)
      return AVERROR(EIO);
  }
  return got ? got : AVERROR_EOF;
}

int avio_read(AVIOContext *s, uint8_t *buf, int size)
{
  int total = 0;
  if (!s || !buf || size < 0 || s->write_flag)
    return AVERROR(EINVAL);
  if (!size)
    return 0;
  if (s->error)
    return s->error;
  if (s->eof_reached)
    return AVERROR_EOF;
  if (s->pos > INT64_MAX - size)
    return AVERROR(EOVERFLOW);
  while (total < size) {
    int got = read_chunk(s, buf + total, size - total);
    if (got < 0) {
      if (got == AVERROR_EOF)
        s->eof_reached = 1;
      else if (got != AVERROR(EAGAIN))
        s->error = got;
      return total ? total : got;
    }
    total += got;
    s->pos += got;
  }
  return total;
}

void avio_write(AVIOContext *s, const uint8_t *buf, int size)
{
  if (!s || s->error)
    return;
  if (size < 0 || !s->write_flag || (!buf && size)) {
    s->error = AVERROR(EINVAL);
    return;
  }
  if (s->pos > INT64_MAX - size) {
    s->error = AVERROR(EOVERFLOW);
    return;
  }
  while (size > 0) {
    int sent, chunk = size;
    if (s->private_file) {
      sent = (int)fwrite(buf, 1, (size_t)chunk, s->private_file);
    } else {
      if (chunk > s->buffer_size)
        chunk = s->buffer_size;
      memmove(s->buffer, buf, (size_t)chunk);
      sent = s->write_packet(s->opaque, s->buffer, chunk);
    }
    if (sent <= 0 || sent > chunk) {
      s->error = sent < 0 ? sent : AVERROR(EIO);
      return;
    }
    s->pos += sent;
    size -= sent;
    buf += sent;
  }
}

void avio_flush(AVIOContext *s)
{
  if (s && !s->error && s->write_flag && s->private_file && fflush(s->private_file))
    s->error = AVERROR(EIO);
}

int64_t avio_seek(AVIOContext *s, int64_t offset, int whence)
{
  int64_t pos;
  if (!s)
    return AVERROR(EINVAL);
  whence &= ~AVSEEK_FORCE;
  if (whence == SEEK_CUR && !offset)
    return s->pos;
  if (s->private_file) {
    FILE *file = s->private_file;
    if (whence == AVSEEK_SIZE) {
      off_t restore = ftello(file), size;
      if (restore < 0 || fseeko(file, 0, SEEK_END))
        return AVERROR(errno ? errno : EIO);
      size = ftello(file);
      if (fseeko(file, restore, SEEK_SET) || size < 0)
        return AVERROR(errno ? errno : EIO);
      return size;
    }
    if ((int64_t)(off_t)offset != offset)
      return AVERROR(EOVERFLOW);
    if (fseeko(file, (off_t)offset, whence))
      return AVERROR(errno ? errno : EIO);
    pos = ftello(file);
    if (pos < 0)
      return AVERROR(errno ? errno : EIO);
    clearerr(file);
  } else {
    if (!s->seek)
      return AVERROR(ENOSYS);
    pos = s->seek(s->opaque, offset, whence);
    if (pos < 0 || whence == AVSEEK_SIZE)
      return pos;
  }
  s->pos = pos;
  s->eof_reached = s->error = 0;
  return pos;
}

int64_t avio_size(AVIOContext *s)
{
  return avio_seek(s, 0, AVSEEK_SIZE);
}

int avio_feof(AVIOContext *s)
{
  return !s || s->eof_reached;
}

/* ---- demux ---- */
static void free_streams(AVFormatContext *s)
{
  unsigned i;
  for (i = 0; i < s->nb_streams; i++) {
    avcodec_parameters_free(&s->streams[i]->codecpar);
    free(s->streams[i]);
  }
  free(s->streams);
  s->streams = NULL;
  s->nb_streams = 0;
}
AVStream *avformat_new_stream(AVFormatContext *s, const AVCodec *c)
{
  AVStream *st, **ns;
  if (!s) {
    return NULL;
  }
  st = (AVStream *)calloc(1, sizeof *st);
  if (!st) {
    return NULL;
  }
  st->codecpar = avcodec_parameters_alloc();
  ns = st->codecpar ? (AVStream **)realloc(s->streams, (s->nb_streams + 1) * sizeof *ns) : NULL;
  if (!ns) {
    avcodec_parameters_free(&st->codecpar);
    free(st);
    return NULL;
  }
  if (c) {
    st->codecpar->codec_type = c->type;
    st->codecpar->codec_id = c->id;
  }
  st->index = (int)s->nb_streams;
  st->time_base.num = 1;
  st->time_base.den = 1000;
  s->streams = ns;
  s->streams[s->nb_streams++] = st;
  return st;
}
AVFormatContext *avformat_alloc_context(void)
{
  return av_mallocz(sizeof(AVFormatContext));
}

static int read_input(AVIOContext *io, Priv *p)
{
  size_t capacity = 0;
  for (;;) {
    int got;
    if (p->size == capacity) {
      size_t limit = INT_MAX;
      size_t next = capacity ? capacity * 2 : 65536;
      uint8_t *grown;
      if (capacity == limit) {
        uint8_t extra;
        got = avio_read(io, &extra, 1);
        return got == AVERROR_EOF ? 0 : got < 0 ? got : AVERROR(EFBIG);
      }
      if (next > limit)
        next = limit;
      grown = av_realloc(p->data, next);
      if (!grown)
        return AVERROR(ENOMEM);
      p->data = grown;
      capacity = next;
    }
    got = avio_read(io, p->data + p->size, (int)(capacity - p->size));
    if (got == AVERROR_EOF)
      return 0;
    if (got < 0)
      return got;
    p->size += (size_t)got;
    if (io->error)
      return io->error;
    if (avio_feof(io))
      return 0;
  }
}

int avformat_open_input(AVFormatContext **ps, const char *url, const AVInputFormat *fmt, AVDictionary **opts)
{
  AVFormatContext *s;
  AVCodecParameters par;
  AVStream *st;
  Priv *p;
  int ret, tried_mov = 0;
  if (!ps)
    return AVERROR(EINVAL);
  s = *ps;
  if (s && (s->priv_data || s->nb_streams || s->url))
    return AVERROR(EINVAL);
  if (!s) {
    s = avformat_alloc_context();
    if (!s)
      return AVERROR(ENOMEM);
  }
  *ps = NULL;
  /* The MOV demuxer takes ownership only after its index has been read. */
  s->iformat = fmt && fmt != &cats_mov_demuxer ? fmt : &IFMT;
  s->url = av_strdup(url ? url : "");
  if (!s->url) {
    ret = AVERROR(ENOMEM);
    goto fail;
  }
  if (s->pb)
    s->flags |= AVFMT_FLAG_CUSTOM_IO;
  if (s->iformat->read_header) {
    ret = s->iformat->read_header(s, opts);
    if (ret < 0)
      goto fail;
    *ps = s;
    return 0;
  }
  if (!s->pb) {
    ret = avio_open(&s->pb, url, AVIO_FLAG_READ);
    if (ret < 0)
      goto fail;
  }
  if (fmt == &cats_wav_demuxer || (!fmt && (s->pb->seekable & AVIO_SEEKABLE_NORMAL))) {
    int64_t start = avio_tell(s->pb);
    ret = cats_wav_open(s);
    if (!ret) {
      *ps = s;
      return 0;
    }
    if (fmt == &cats_wav_demuxer ||
        (ret != AVERROR_DEMUXER_NOT_FOUND && ret != AVERROR_PATCHWELCOME))
      goto fail;
    int64_t restored = avio_seek(s->pb, start, SEEK_SET);
    if (restored != start) {
      ret = restored < 0 ? (int)restored : AVERROR(EIO);
      goto fail;
    }
  }
  if ((!fmt || fmt == &cats_mov_demuxer) && (s->pb->seekable & AVIO_SEEKABLE_NORMAL)) {
    int64_t start = avio_tell(s->pb);
    ret = cats_mov_open_seekable(s);
    if (!ret) {
      *ps = s;
      return 0;
    }
    if (ret != AVERROR(ENOSYS)) {
      if (fmt == &cats_mov_demuxer || s->nb_streams ||
          (ret != AVERROR_DEMUXER_NOT_FOUND && ret != AVERROR_PATCHWELCOME))
        goto fail;
      tried_mov = 1;
      if (avio_tell(s->pb) != start || s->pb->error || avio_feof(s->pb)) {
        int64_t restored = avio_seek(s->pb, start, SEEK_SET);
        if (restored != start) {
          ret = restored < 0 ? (int)restored : AVERROR(EIO);
          goto fail;
        }
      }
    }
  }
  p = av_mallocz(sizeof *p);
  if (!p) {
    ret = AVERROR(ENOMEM);
    goto fail;
  }
  s->priv_data = p;
  ret = read_input(s->pb, p);
  if (ret < 0)
    goto fail;
  if (!tried_mov && (!fmt || fmt == &cats_mov_demuxer)) {
    ret = cats_mov_open(s, p->data, p->size);
    if (!ret) {
      free(p);
      *ps = s;
      return 0;
    }
    if (fmt == &cats_mov_demuxer || s->nb_streams ||
        (ret != AVERROR_DEMUXER_NOT_FOUND && ret != AVERROR_PATCHWELCOME))
      goto fail;
  }
  if (avcodec_probe_data(p->data, p->size, s->url, &par) < 0) {
    ret = AVERROR_INVALIDDATA;
    goto fail;
  }
  st = avformat_new_stream(s, NULL);
  if (!st) {
    ret = AVERROR(ENOMEM);
    goto fail;
  }
  *st->codecpar = par;
  if (par.codec_type == AVMEDIA_TYPE_AUDIO && par.sample_rate > 0)
    st->time_base = av_make_q(1, par.sample_rate);
  *ps = s;
  return 0;

fail:
  avformat_close_input(&s);
  return ret;
}
int avformat_find_stream_info(AVFormatContext *s, AVDictionary **opts)
{
  Priv *p;
  AVStream *st;
  (void)opts;
  if (!s || !s->iformat || !s->nb_streams || !(p = (Priv *)s->priv_data)) {
    return AVERROR(EINVAL);
  }
  if (s->iformat->read_packet)
    return 0;
  if (p->stream_info_done) {
    return 0;
  }
  st = s->streams[0];
  if (st->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
    /* the duration needs the sample count: decode once */
    AVCodecContext *x = avcodec_alloc_context3(avcodec_find_decoder(st->codecpar->codec_id));
    AVPacket *pk = av_packet_alloc();
    AVFrame *fr = av_frame_alloc();
    if (x && pk && fr && avcodec_open2(x, NULL, NULL) == 0) {
      pk->data = p->data;
      pk->size = (int)p->size;
      if (avcodec_send_packet(x, pk) == 0 && avcodec_receive_frame(x, fr) == 0 && fr->sample_rate > 0) {
        s->duration = av_rescale(fr->nb_samples, AV_TIME_BASE, fr->sample_rate);
        st->duration = fr->nb_samples;
        st->time_base.num = 1;
        st->time_base.den = fr->sample_rate;
      }
      pk->data = NULL;
      pk->size = 0;
    }
    av_frame_free(&fr);
    av_packet_free(&pk);
    avcodec_free_context(&x);
  }
  p->stream_info_done = 1;
  return 0;
}
int av_find_best_stream(AVFormatContext *s, enum AVMediaType type, int wanted_stream,
                        int related_stream, const AVCodec **decoder_ret, int flags)
{
  unsigned i;
  int decoder_missing = 0;
  (void)related_stream;
  (void)flags;
  if (!s) {
    return AVERROR(EINVAL);
  }
  for (i = 0; i < s->nb_streams; i++) {
    const AVCodecParameters *par = s->streams[i]->codecpar;
    if (par->codec_type != type || (wanted_stream >= 0 && i != (unsigned)wanted_stream)) {
      continue;
    }
    if (decoder_ret) {
      const AVCodec *decoder = avcodec_find_decoder(par->codec_id);
      if (!decoder) {
        decoder_missing = 1;
        continue;
      }
      *decoder_ret = decoder;
    }
    return (int)i;
  }
  return decoder_missing ? AVERROR_DECODER_NOT_FOUND : AVERROR_STREAM_NOT_FOUND;
}
int av_read_frame(AVFormatContext *s, AVPacket *pkt)
{
  Priv *p;
  int rc;
  if (!s || !pkt || !s->iformat || !s->nb_streams || !(p = (Priv *)s->priv_data)) {
    return AVERROR(EINVAL);
  }
  if (s->iformat->read_packet)
    return s->iformat->read_packet(s, pkt);
  if (p->delivered) {
    return AVERROR_EOF;
  }
  rc = av_new_packet(pkt, (int)p->size);
  if (rc < 0) {
    return rc;
  }
  memcpy(pkt->data, p->data, p->size);
  pkt->stream_index = 0;
  pkt->flags = AV_PKT_FLAG_KEY;
  pkt->pts = pkt->dts = 0;
  pkt->duration = s->streams[0]->duration;
  p->delivered = 1;
  return 0;
}
int av_seek_frame(AVFormatContext *s, int stream_index, int64_t timestamp, int flags)
{
  if (!s || !s->iformat || !s->priv_data || timestamp == AV_NOPTS_VALUE || stream_index < -1)
    return AVERROR(EINVAL);
  return s->iformat->read_seek ? s->iformat->read_seek(s, stream_index, timestamp, flags) : AVERROR(ENOSYS);
}

void avformat_close_input(AVFormatContext **ps)
{
  if (ps && *ps) {
    if (!((*ps)->flags & AVFMT_FLAG_CUSTOM_IO))
      avio_closep(&(*ps)->pb);
    avformat_free_context(*ps);
    *ps = NULL;
  }
}

/* ---- mux ---- */
int avformat_alloc_output_context2(AVFormatContext **ctx, const AVOutputFormat *of, const char *fmt, const char *fn)
{
  AVFormatContext *s;
  if (!ctx) {
    return AVERROR(EINVAL);
  }
  *ctx = NULL;
  if (!of) {
    of = av_guess_format(fmt, fn, NULL);
  }
  if (!of) {
    return AVERROR_MUXER_NOT_FOUND;
  }
  s = (AVFormatContext *)calloc(1, sizeof *s);
  if (!s) {
    return AVERROR(ENOMEM);
  }
  s->oformat = of;
  s->url = av_strdup(fn ? fn : "");
  if (!s->url) {
    av_free(s);
    return AVERROR(ENOMEM);
  }
  *ctx = s;
  return 0;
}
int avformat_write_header(AVFormatContext *s, AVDictionary **opts)
{
  Priv *p;
  if (!s || !s->nb_streams)
    return AVERROR(EINVAL);
  if (s->oformat && s->oformat->write_header)
    return s->oformat->write_header(s, opts);
  if (s->nb_streams != 1 || !s->pb)
    return AVERROR(EINVAL);
  p = (Priv *)calloc(1, sizeof *p);
  if (!p) {
    return AVERROR(ENOMEM);
  }
  p->header_done = 1;
  free(s->priv_data);
  s->priv_data = p;
  return 0;
}
int av_write_frame(AVFormatContext *s, AVPacket *pkt)
{
  if (!s || !s->priv_data)
    return AVERROR(EINVAL);
  if (s->oformat && s->oformat->write_packet)
    return s->oformat->write_packet(s, pkt);
  if (!s->pb)
    return AVERROR(EINVAL);
  if (!pkt) {
    return 0;
  }
  avio_write(s->pb, pkt->data, pkt->size);
  return s->pb->error;
}
int av_interleaved_write_frame(AVFormatContext *s, AVPacket *pkt)
{
  return av_write_frame(s, pkt);
}
int av_write_trailer(AVFormatContext *s)
{
  if (!s)
    return AVERROR(EINVAL);
  if (s->oformat && s->oformat->write_trailer)
    return s->priv_data ? s->oformat->write_trailer(s) : AVERROR(EINVAL);
  if (!s->pb)
    return AVERROR(EINVAL);
  avio_flush(s->pb);
  return s->pb->error;
}
void avformat_free_context(AVFormatContext *s)
{
  if (!s) {
    return;
  }
  if (s->iformat && s->iformat->close)
    s->iformat->close(s);
  else if (s->oformat && s->oformat->close)
    s->oformat->close(s);
  else if (s->priv_data)
    free(((Priv *)s->priv_data)->data);
  free_streams(s);
  free(s->priv_data);
  free(s->url);
  free(s);
}
void av_dump_format(AVFormatContext *ic, int index, const char *url, int is_output)
{
  unsigned i;
  (void)index;
  if (!ic) {
    return;
  }
  fprintf(stderr, "%s #0, %s: '%s'\n", is_output ? "Output" : "Input",
          is_output ? (ic->oformat ? ic->oformat->name : "?") : (ic->iformat ? ic->iformat->name : "?"), url ? url : "");
  for (i = 0; i < ic->nb_streams; i++) {
    const AVCodecParameters *c = ic->streams[i]->codecpar;
    if (c->codec_type == AVMEDIA_TYPE_VIDEO) {
      fprintf(stderr, "  Stream #0:%u: Video: %s, %dx%d\n", i, avcodec_get_name(c->codec_id), c->width, c->height);
    } else {
      fprintf(stderr, "  Stream #0:%u: Audio: %s, %d Hz, %d ch\n", i, avcodec_get_name(c->codec_id), c->sample_rate, c->channels);
    }
  }
}
unsigned avformat_version(void)
{
  return 61u << 16;
}

/* RIFF/RF64 demuxer */
typedef struct {
  int64_t offset, size, cursor;
  int stride, filled;
  AVPacket pending;
} WavInput;

static unsigned le16(const uint8_t *p)
{
  return p[0] | (unsigned)p[1] << 8;
}

static uint32_t le32(const uint8_t *p)
{
  return le16(p) | (uint32_t)le16(p + 2) << 16;
}

static uint64_t le64(const uint8_t *p)
{
  return le32(p) | (uint64_t)le32(p + 4) << 32;
}

static int read_exact(AVIOContext *io, uint8_t *data, int size)
{
  int n = avio_read(io, data, size);
  return n == size ? 0 : n < 0 && n != AVERROR_EOF ? n : AVERROR_INVALIDDATA;
}

static int skip_to(AVIOContext *io, int64_t target)
{
  if (io->seekable & AVIO_SEEKABLE_NORMAL) {
    int64_t pos = avio_seek(io, target, SEEK_SET);
    return pos == target ? 0 : pos < 0 ? (int)pos : AVERROR(EIO);
  }
  int64_t left = target - avio_tell(io);
  uint8_t scratch[4096];
  if (left < 0)
    return AVERROR(ENOSYS);
  while (left) {
    int n = left > (int64_t)sizeof scratch ? (int)sizeof scratch : (int)left;
    int ret = read_exact(io, scratch, n);
    if (ret < 0)
      return ret;
    left -= n;
  }
  return 0;
}

static int read_format(AVIOContext *io, uint64_t size, AVCodecParameters *par)
{
  uint8_t fmt[40];
  static const uint8_t pcm_guid[] = {1,0,0,0,0,0,16,0,128,0,0,170,0,56,155,113};
  if (size < 16)
    return AVERROR_INVALIDDATA;
  int ret = read_exact(io, fmt, 16);
  if (ret < 0)
    return ret;
  unsigned tag = le16(fmt), channels = le16(fmt + 2), rate = le32(fmt + 4);
  uint64_t layout = 0;
  if (tag == 0xfffe) {
    if (size < sizeof fmt)
      return AVERROR_INVALIDDATA;
    ret = read_exact(io, fmt + 16, sizeof fmt - 16);
    if (ret < 0)
      return ret;
    unsigned extension = le16(fmt + 16);
    if (extension < 22 || extension > size - 18)
      return AVERROR_INVALIDDATA;
    if (le16(fmt + 18) != 16 || memcmp(fmt + 24, pcm_guid, sizeof pcm_guid))
      return AVERROR_PATCHWELCOME;
    layout = le32(fmt + 20);
    tag = 1;
  }
  if (tag != 1 || le16(fmt + 14) != 16)
    return AVERROR_PATCHWELCOME;
  if (!channels || channels > 64 || !rate || rate > INT_MAX || le16(fmt + 12) != channels * 2 ||
      (layout && av_get_channel_layout_nb_channels(layout) != (int)channels))
    return AVERROR_INVALIDDATA;
  *par = (AVCodecParameters){
    .codec_type = AVMEDIA_TYPE_AUDIO, .codec_id = AV_CODEC_ID_PCM_S16LE, .format = AV_SAMPLE_FMT_S16,
    .channels = channels, .sample_rate = rate, .bit_rate = (int64_t)rate * channels * 16
  };
  return 0;
}

static int cats_wav_open(AVFormatContext *ctx)
{
  AVIOContext *io = ctx->pb;
  int64_t start = avio_tell(io), file_size = avio_size(io);
  uint8_t head[28];
  int ret = avio_read(io, head, 12);
  if (ret < 0 && ret != AVERROR_EOF)
    return ret;
  if (ret < 12 || memcmp(head + 8, "WAVE", 4) ||
      (memcmp(head, "RIFF", 4) && memcmp(head, "RF64", 4)))
    return AVERROR_DEMUXER_NOT_FOUND;

  int rf64 = !memcmp(head, "RF64", 4);
  uint64_t riff_size = le32(head + 4), rf64_data_size = 0;
  if (rf64) {
    if (riff_size != UINT32_MAX)
      return AVERROR_INVALIDDATA;
    ret = read_exact(io, head, 8);
    if (ret < 0)
      return ret;
    uint64_t ds64 = le32(head + 4);
    if (memcmp(head, "ds64", 4) || ds64 < 28)
      return AVERROR_INVALIDDATA;
    ret = read_exact(io, head, sizeof head);
    if (ret < 0)
      return ret;
    riff_size = le64(head);
    rf64_data_size = le64(head + 8);
    if (riff_size < 12 || ds64 + (ds64 & 1) > riff_size - 12)
      return AVERROR_INVALIDDATA;
    if (start > INT64_MAX - 20 - (int64_t)(ds64 + (ds64 & 1)))
      return AVERROR_INVALIDDATA;
    int64_t next = start + 20 + (int64_t)(ds64 + (ds64 & 1));
    if (file_size >= 0 && next > file_size)
      return AVERROR_INVALIDDATA;
    ret = skip_to(io, next);
    if (ret < 0)
      return ret;
  }
  if (start < 0 || start > INT64_MAX - 8 || riff_size > (uint64_t)(INT64_MAX - start - 8))
    return AVERROR_INVALIDDATA;
  int64_t end = start + 8 + (int64_t)riff_size;
  if (file_size >= 0 && end > file_size)
    return AVERROR_INVALIDDATA;

  AVCodecParameters par = {0};
  int64_t data_offset = -1, data_size = 0;
  for (unsigned chunks = 0; chunks < 1000000 && end - avio_tell(io) >= 8; chunks++) {
    ret = read_exact(io, head, 8);
    if (ret < 0)
      return ret;
    int is_data = !memcmp(head, "data", 4);
    uint64_t size = le32(head + 4);
    if (rf64 && size == UINT32_MAX) {
      if (!is_data)
        return AVERROR_PATCHWELCOME;
      size = rf64_data_size;
    }
    int64_t offset = avio_tell(io);
    uint64_t remaining = (uint64_t)(end - offset);
    if (size > remaining || (size & 1) > remaining - size)
      return AVERROR_INVALIDDATA;
    if (is_data && data_offset < 0) {
      data_offset = offset;
      data_size = (int64_t)size;
      if (par.channels)
        break;
      if (!(io->seekable & AVIO_SEEKABLE_NORMAL))
        return AVERROR_INVALIDDATA;
    } else if (!memcmp(head, "fmt ", 4) && !par.channels) {
      ret = read_format(io, size, &par);
      if (ret < 0)
        return ret;
      if (data_offset >= 0)
        break;
    }
    ret = skip_to(io, offset + (int64_t)size + (size & 1));
    if (ret < 0)
      return ret;
  }
  if (data_offset < 0 || !par.channels || data_size % (par.channels * 2))
    return AVERROR_INVALIDDATA;
  if (avio_tell(io) != data_offset) {
    ret = skip_to(io, data_offset);
    if (ret < 0)
      return ret;
  }

  WavInput *wav = av_mallocz(sizeof *wav);
  if (!wav)
    return AVERROR(ENOMEM);
  AVStream *stream = avformat_new_stream(ctx, NULL);
  if (!stream) {
    av_free(wav);
    return AVERROR(ENOMEM);
  }
  wav->stride = par.channels * 2;
  wav->offset = data_offset;
  wav->size = data_size;
  *stream->codecpar = par;
  stream->time_base = av_make_q(1, par.sample_rate);
  stream->duration = wav->size / wav->stride;
  stream->start_time = 0;
  ctx->duration = av_rescale(stream->duration, AV_TIME_BASE, par.sample_rate);
  ctx->start_time = 0;
  ctx->priv_data = wav;
  ctx->iformat = &cats_wav_demuxer;
  return 0;
}

static void close_wav(AVFormatContext *ctx)
{
  WavInput *wav = ctx->priv_data;
  if (wav)
    av_packet_unref(&wav->pending);
  av_freep(&ctx->priv_data);
}

static int read_wav_packet(AVFormatContext *ctx, AVPacket *pkt)
{
  WavInput *wav = ctx->priv_data;
  if (wav->cursor == wav->size)
    return AVERROR_EOF;
  AVPacket *pending = &wav->pending;
  if (!pending->data) {
    int limit = 32768 / wav->stride * wav->stride;
    int64_t left = wav->size - wav->cursor;
    int ret = av_new_packet(pending, left < limit ? (int)left : limit);
    if (ret < 0)
      return ret;
  }
  while (wav->filled < pending->size) {
    int n = avio_read(ctx->pb, pending->data + wav->filled, pending->size - wav->filled);
    if (n < 0)
      return n == AVERROR_EOF ? AVERROR_INVALIDDATA : n;
    wav->filled += n;
  }
  pending->stream_index = 0;
  pending->pts = pending->dts = wav->cursor / wav->stride;
  pending->duration = pending->size / wav->stride;
  pending->pos = wav->offset + wav->cursor;
  pending->flags = AV_PKT_FLAG_KEY | AV_PKT_FLAG_CATS_RAW_PCM;
  wav->cursor += pending->size;
  av_packet_unref(pkt);
  *pkt = *pending;
  memset(pending, 0, sizeof *pending);
  wav->filled = 0;
  return 0;
}

static int seek_wav(AVFormatContext *ctx, int stream, int64_t timestamp, int flags)
{
  WavInput *wav = ctx->priv_data;
  if (stream > 0 || timestamp < 0 || (flags & (AVSEEK_FLAG_BYTE | AVSEEK_FLAG_FRAME)))
    return AVERROR(EINVAL);
  if (!(ctx->pb->seekable & AVIO_SEEKABLE_NORMAL))
    return AVERROR(ENOSYS);
  if (stream < 0)
    timestamp = av_rescale(timestamp, ctx->streams[0]->codecpar->sample_rate, AV_TIME_BASE);
  if (timestamp < 0 || timestamp > wav->size / wav->stride)
    return AVERROR(EINVAL);
  int64_t cursor = timestamp * wav->stride;
  int ret = skip_to(ctx->pb, wav->offset + cursor);
  if (ret < 0)
    return ret;
  av_packet_unref(&wav->pending);
  wav->filled = 0;
  wav->cursor = cursor;
  return 0;
}

static const AVInputFormat cats_wav_demuxer = {
  .name = "wav", .long_name = "RIFF/RF64 WAVE", .extensions = "wav",
  .read_packet = read_wav_packet, .read_seek = seek_wav, .close = close_wav
};

/* MP4 muxer */
typedef struct {
  uint64_t pos;
  uint32_t size, duration;
  int64_t offset; /* PTS minus DTS */
  int key;
} Mp4Sample;

typedef struct {
  Mp4Sample *samples;
  unsigned count, capacity;
  int64_t first_dts, last_dts, max_end;
} Mp4Track;

typedef struct {
  Mp4Track *tracks;
  unsigned count, total;
  int64_t mdat;
  int finalized;
} Mp4Output;

typedef struct {
  uint8_t *data;
  size_t size, capacity;
  int error;
} Boxes;

static void put(Boxes *b, const void *data, size_t size)
{
  if (b->error)
    return;
  if (size > INT_MAX - b->size) {
    b->error = AVERROR(EFBIG);
    return;
  }
  if (b->size + size > b->capacity) {
    size_t capacity = b->capacity ? b->capacity * 2 : 4096;
    if (capacity < b->size + size)
      capacity = b->size + size;
    uint8_t *p = av_realloc(b->data, capacity);
    if (!p) {
      b->error = AVERROR(ENOMEM);
      return;
    }
    b->data = p;
    b->capacity = capacity;
  }
  memcpy(b->data + b->size, data, size);
  b->size += size;
}

static void u8(Boxes *b, unsigned n)
{
  uint8_t data[] = {n};
  put(b, data, sizeof data);
}

static void u16(Boxes *b, unsigned n)
{
  uint8_t data[] = {n >> 8, n};
  put(b, data, sizeof data);
}

static void write32(uint8_t *p, uint32_t n)
{
  p[0] = n >> 24; p[1] = n >> 16; p[2] = n >> 8; p[3] = n;
}

static void u32(Boxes *b, uint32_t n)
{
  uint8_t data[4];
  write32(data, n);
  put(b, data, sizeof data);
}

static void u64(Boxes *b, uint64_t n)
{
  u32(b, n >> 32);
  u32(b, n);
}

static void zeros(Boxes *b, size_t size)
{
  uint8_t data[32] = {0};
  while (size) {
    size_t count = size < sizeof data ? size : sizeof data;
    put(b, data, count);
    size -= count;
  }
}

static size_t box(Boxes *b, const char *name)
{
  size_t pos = b->size;
  u32(b, 0);
  put(b, name, 4);
  return pos;
}

static void endbox(Boxes *b, size_t pos)
{
  if (!b->error)
    write32(b->data + pos, b->size - pos);
}

static void identity(Boxes *b)
{
  u32(b, 65536); zeros(b, 12); u32(b, 65536); zeros(b, 12); u32(b, 0x40000000);
}

static void descriptor(Boxes *b, unsigned tag, unsigned size)
{
  u8(b, tag);
  /* Four length bytes also accommodate large AudioSpecificConfig records. */
  for (int shift = 21; shift > 0; shift -= 7)
    u8(b, ((size >> shift) & 127) | 128);
  u8(b, size & 127);
}

static void sample_description(Boxes *b, const AVCodecParameters *par, unsigned id)
{
  int video = par->codec_type == AVMEDIA_TYPE_VIDEO;
  size_t sd = box(b, "stsd");
  u32(b, 0); u32(b, 1);
  size_t entry = box(b, video ? "avc1" : "mp4a");
  zeros(b, 6); u16(b, 1);
  if (video) {
    zeros(b, 16); u16(b, par->width); u16(b, par->height);
    u32(b, 72 << 16); u32(b, 72 << 16); u32(b, 0); u16(b, 1);
    zeros(b, 32); u16(b, 24); u16(b, 0xffff);
    size_t conf = box(b, "avcC");
    put(b, par->extradata, par->extradata_size);
    endbox(b, conf);
  } else {
    zeros(b, 8);
    u16(b, par->channels); u16(b, 16); u32(b, 0);
    u32(b, par->sample_rate <= 65535 ? (uint32_t)par->sample_rate << 16 : 0);
    unsigned size = par->extradata_size;
    size_t esds = box(b, "esds");
    u32(b, 0);
    descriptor(b, 3, 32 + size);
    u16(b, id); u8(b, 0);
    descriptor(b, 4, 18 + size);
    u8(b, 0x40); u8(b, 0x15); zeros(b, 11);
    descriptor(b, 5, size);
    put(b, par->extradata, size);
    descriptor(b, 6, 1); u8(b, 2);
    endbox(b, esds);
  }
  endbox(b, entry);
  endbox(b, sd);
}

static void timing(Boxes *b, const Mp4Track *track, int composition)
{
  int signed_offsets = 0;
  for (unsigned i = 0; composition && i < track->count; i++)
    signed_offsets |= track->samples[i].offset < 0;
  size_t table = box(b, composition ? "ctts" : "stts");
  u32(b, signed_offsets ? 1 << 24 : 0);
  size_t count_pos = b->size;
  u32(b, 0);
  unsigned runs = 0, index = 0;
  while (index < track->count) {
    unsigned first = index++;
    int64_t value = composition ? track->samples[first].offset : track->samples[first].duration;
    if (signed_offsets && value > INT32_MAX) {
      b->error = AVERROR(EINVAL);
      return;
    }
    while (index < track->count &&
           value == (composition ? track->samples[index].offset : track->samples[index].duration))
      index++;
    u32(b, index - first); u32(b, value);
    runs++;
  }
  if (!b->error)
    write32(b->data + count_pos, runs);
  endbox(b, table);
}

static void sample_tables(Boxes *b, const AVStream *stream, const Mp4Track *track, unsigned id)
{
  size_t table = box(b, "stbl");
  sample_description(b, stream->codecpar, id);
  timing(b, track, 0);
  unsigned keys = 0;
  int composition = 0;
  for (unsigned i = 0; i < track->count; i++) {
    keys += track->samples[i].key;
    composition |= track->samples[i].offset != 0;
  }
  if (composition)
    timing(b, track, 1);
  if (stream->codecpar->codec_type == AVMEDIA_TYPE_VIDEO && keys != track->count) {
    size_t sync = box(b, "stss");
    u32(b, 0); u32(b, keys);
    for (unsigned i = 0; i < track->count; i++)
      if (track->samples[i].key)
        u32(b, i + 1);
    endbox(b, sync);
  }
  size_t sc = box(b, "stsc");
  u32(b, 0); u32(b, 1); u32(b, 1); u32(b, 1); u32(b, 1);
  endbox(b, sc);
  size_t sz = box(b, "stsz");
  u32(b, 0); u32(b, 0); u32(b, track->count);
  for (unsigned i = 0; i < track->count; i++)
    u32(b, track->samples[i].size);
  endbox(b, sz);
  size_t co = box(b, "co64");
  u32(b, 0); u32(b, track->count);
  for (unsigned i = 0; i < track->count; i++)
    u64(b, track->samples[i].pos);
  endbox(b, co);
  endbox(b, table);
}

typedef struct {
  uint64_t media_duration, leading, presentation;
  int64_t media_start;
} TrackTime;

static int movie_time(const AVStream *stream, const Mp4Track *track, TrackTime *time)
{
  int64_t start = stream->start_time == AV_NOPTS_VALUE ? 0 : stream->start_time;
  if (start < 0 || start < track->first_dts || start >= track->max_end)
    return AVERROR(EINVAL);
  uint64_t span = (uint64_t)track->max_end - (uint64_t)track->first_dts;
  uint64_t skip = (uint64_t)start - (uint64_t)track->first_dts;
  if (span > INT64_MAX)
    return AVERROR(EOVERFLOW);
  time->media_start = (int64_t)skip;
  time->media_duration = span;
  int64_t duration = track->max_end - start;
  if (stream->duration > 0 && stream->duration < duration)
    duration = stream->duration;
  int64_t leading = av_rescale(start, AV_TIME_BASE, stream->time_base.den);
  int64_t presentation = av_rescale(duration, AV_TIME_BASE, stream->time_base.den);
  if (leading < 0 || presentation <= 0 || leading > INT64_MAX - presentation)
    return AVERROR(EOVERFLOW);
  time->leading = leading;
  time->presentation = presentation;
  return 0;
}

static void write_track(Boxes *b, const AVStream *stream, const Mp4Track *track, TrackTime time, unsigned id)
{
  int video = stream->codecpar->codec_type == AVMEDIA_TYPE_VIDEO;
  size_t tr = box(b, "trak");
  size_t tk = box(b, "tkhd");
  u32(b, (1 << 24) | 7); zeros(b, 16);
  u32(b, id); u32(b, 0); u64(b, time.leading + time.presentation);
  zeros(b, 12); u16(b, video ? 0 : 256); u16(b, 0); identity(b);
  u32(b, (uint32_t)stream->codecpar->width << 16);
  u32(b, (uint32_t)stream->codecpar->height << 16);
  endbox(b, tk);
  size_t ed = box(b, "edts"), el = box(b, "elst");
  u32(b, 1 << 24); u32(b, time.leading ? 2 : 1);
  if (time.leading) {
    u64(b, time.leading); u64(b, UINT64_MAX); u32(b, 65536);
  }
  u64(b, time.presentation); u64(b, time.media_start); u32(b, 65536);
  endbox(b, el); endbox(b, ed);
  size_t md = box(b, "mdia"), mh = box(b, "mdhd");
  u32(b, 1 << 24); zeros(b, 16);
  u32(b, stream->time_base.den); u64(b, time.media_duration);
  u16(b, 0x55c4); u16(b, 0);
  endbox(b, mh);
  size_t hd = box(b, "hdlr");
  zeros(b, 8); put(b, video ? "vide" : "soun", 4); zeros(b, 13);
  endbox(b, hd);
  size_t mi = box(b, "minf");
  size_t media_header = box(b, video ? "vmhd" : "smhd");
  u32(b, video ? 1 : 0); zeros(b, video ? 8 : 4);
  endbox(b, media_header);
  size_t di = box(b, "dinf"), dr = box(b, "dref");
  u32(b, 0); u32(b, 1);
  size_t url = box(b, "url ");
  u32(b, 1);
  endbox(b, url); endbox(b, dr); endbox(b, di);
  sample_tables(b, stream, track, id);
  endbox(b, mi); endbox(b, md); endbox(b, tr);
}

static void close_mp4_output(AVFormatContext *ctx)
{
  Mp4Output *mp4 = ctx->priv_data;
  if (!mp4)
    return;
  for (unsigned i = 0; i < mp4->count; i++)
    av_free(mp4->tracks[i].samples);
  av_free(mp4->tracks);
  av_freep(&ctx->priv_data);
}

static int write_mp4_header(AVFormatContext *ctx, AVDictionary **opts)
{
  static const uint8_t header[] = {
    0,0,0,24,'f','t','y','p','i','s','o','m',0,0,2,0,'i','s','o','m','m','p','4','2',
    0,0,0,1,'m','d','a','t',0,0,0,0,0,0,0,0
  };
  (void)opts;
  if (ctx->priv_data || !ctx->pb || !ctx->pb->write_flag ||
      !(ctx->pb->seekable & AVIO_SEEKABLE_NORMAL) || !ctx->nb_streams || ctx->nb_streams > 128)
    return AVERROR(EINVAL);
  for (unsigned i = 0; i < ctx->nb_streams; i++) {
    const AVStream *s = ctx->streams[i];
    const AVCodecParameters *p = s->codecpar;
    if (!p->extradata || p->extradata_size < 1 || p->extradata_size > (1 << 20) ||
        s->time_base.num != 1 || s->time_base.den <= 0)
      return AVERROR(EINVAL);
    if (p->codec_id == AV_CODEC_ID_H264 && p->codec_type == AVMEDIA_TYPE_VIDEO) {
      if (p->width < 1 || p->width > UINT16_MAX || p->height < 1 || p->height > UINT16_MAX ||
          p->extradata_size < 7 || p->extradata[0] != 1)
        return AVERROR(EINVAL);
    } else if (p->codec_id == AV_CODEC_ID_AAC && p->codec_type == AVMEDIA_TYPE_AUDIO) {
      if (p->sample_rate <= 0 || p->channels < 1 || p->channels > 64)
        return AVERROR(EINVAL);
    } else {
      return AVERROR_PATCHWELCOME;
    }
  }
  if (avio_tell(ctx->pb) != 0)
    return AVERROR(EINVAL);
  Mp4Output *mp4 = av_mallocz(sizeof *mp4);
  if (!mp4)
    return AVERROR(ENOMEM);
  mp4->tracks = av_mallocz(ctx->nb_streams * sizeof(*mp4->tracks));
  if (!mp4->tracks) {
    av_free(mp4);
    return AVERROR(ENOMEM);
  }
  mp4->count = ctx->nb_streams;
  mp4->mdat = 24;
  ctx->priv_data = mp4;
  avio_write(ctx->pb, header, sizeof header);
  return ctx->pb->error;
}

static int write_mp4_packet(AVFormatContext *ctx, AVPacket *pkt)
{
  Mp4Output *mp4 = ctx->priv_data;
  if (mp4->finalized)
    return AVERROR(EINVAL);
  if (!pkt)
    return ctx->pb->error;
  if (pkt->stream_index < 0 || (unsigned)pkt->stream_index >= mp4->count ||
      !pkt->data || pkt->size <= 0 || pkt->dts == AV_NOPTS_VALUE || pkt->pts == AV_NOPTS_VALUE ||
      pkt->duration < 0 || pkt->duration > UINT32_MAX || pkt->pts > INT64_MAX - pkt->duration)
    return AVERROR(EINVAL);
  /* A zero-duration fragment sample contributes no time to the output track. */
  if (!pkt->duration)
    return 0;
  int64_t offset;
  if (pkt->pts >= pkt->dts) {
    uint64_t d = (uint64_t)pkt->pts - (uint64_t)pkt->dts;
    if (d > UINT32_MAX)
      return AVERROR(EINVAL);
    offset = d;
  } else {
    uint64_t d = (uint64_t)pkt->dts - (uint64_t)pkt->pts;
    if (d > (uint64_t)INT32_MAX + 1)
      return AVERROR(EINVAL);
    offset = -(int64_t)d;
  }
  Mp4Track *track = &mp4->tracks[pkt->stream_index];
  uint64_t step = 0;
  if (track->count) {
    step = (uint64_t)pkt->dts - (uint64_t)track->last_dts;
    if (pkt->dts <= track->last_dts || step > UINT32_MAX)
      return AVERROR(EINVAL);
  }
  if (mp4->total >= 8000000)
    return AVERROR(EFBIG);
  if (track->count == track->capacity) {
    unsigned capacity = track->capacity ? track->capacity * 2 : 64;
    Mp4Sample *samples = av_realloc(track->samples, (size_t)capacity * sizeof(*samples));
    if (!samples)
      return AVERROR(ENOMEM);
    track->capacity = capacity;
    track->samples = samples;
  }
  int64_t position = avio_tell(ctx->pb);
  avio_write(ctx->pb, pkt->data, pkt->size);
  if (ctx->pb->error)
    return ctx->pb->error;
  if (track->count)
    track->samples[track->count - 1].duration = (uint32_t)step;
  else {
    track->first_dts = pkt->dts;
    track->max_end = INT64_MIN;
  }
  track->samples[track->count++] = (Mp4Sample){
    position, pkt->size, pkt->duration, offset, !!(pkt->flags & AV_PKT_FLAG_KEY)
  };
  track->last_dts = pkt->dts;
  if (pkt->pts + pkt->duration > track->max_end)
    track->max_end = pkt->pts + pkt->duration;
  mp4->total++;
  return 0;
}

static int write_mp4_trailer(AVFormatContext *ctx)
{
  Mp4Output *mp4 = ctx->priv_data;
  if (ctx->pb->error)
    return ctx->pb->error;
  if (mp4->finalized)
    return 0;
  TrackTime times[128];
  uint64_t length = 0;
  for (unsigned i = 0; i < mp4->count; i++) {
    if (!mp4->tracks[i].count)
      return AVERROR(EINVAL);
    int ret = movie_time(ctx->streams[i], &mp4->tracks[i], &times[i]);
    if (ret < 0)
      return ret;
    uint64_t end = times[i].leading + times[i].presentation;
    if (end > length)
      length = end;
  }
  Boxes b = {0};
  size_t moov = box(&b, "moov"), mvhd = box(&b, "mvhd");
  u32(&b, 1 << 24); zeros(&b, 16); u32(&b, AV_TIME_BASE); u64(&b, length);
  u32(&b, 65536); u16(&b, 256); zeros(&b, 10); identity(&b); zeros(&b, 24);
  u32(&b, mp4->count + 1);
  endbox(&b, mvhd);
  for (unsigned i = 0; i < mp4->count; i++)
    write_track(&b, ctx->streams[i], &mp4->tracks[i], times[i], i + 1);
  endbox(&b, moov);
  int ret = b.error;
  if (ret >= 0) {
    int64_t end = avio_tell(ctx->pb);
    uint64_t size = end - mp4->mdat;
    uint8_t field[8];
    write32(field, size >> 32);
    write32(field + 4, size);
    if (avio_seek(ctx->pb, mp4->mdat + 8, SEEK_SET) != mp4->mdat + 8)
      ret = AVERROR(EIO);
    else {
      avio_write(ctx->pb, field, sizeof field);
      if (ctx->pb->error)
        ret = ctx->pb->error;
      else if (avio_seek(ctx->pb, end, SEEK_SET) != end)
        ret = AVERROR(EIO);
      else {
        avio_write(ctx->pb, b.data, (int)b.size);
        avio_flush(ctx->pb);
        ret = ctx->pb->error;
        if (!ret)
          mp4->finalized = 1;
      }
    }
  }
  av_free(b.data);
  return ret;
}

static const AVOutputFormat cats_mp4_muxer = {
  .name = "mp4", .long_name = "ISO base media (AVC and AAC)", .extensions = "mp4,m4a",
  .audio_codec = AV_CODEC_ID_AAC, .video_codec = AV_CODEC_ID_H264,
  .write_header = write_mp4_header, .write_packet = write_mp4_packet,
  .write_trailer = write_mp4_trailer, .close = close_mp4_output
};

/* MOV/MP4 demuxer */

/* Local ISO BMFF. Media offsets are relative to the supplied input origin. */
typedef cats_aac__mp4_span Box;
#define u16 cats_aac__mp4_u16
#define u32 cats_aac__mp4_u32
#define u64 cats_aac__mp4_u64
#define next_box cats_aac__mp4_next
#define find_box cats_aac__mp4_find

typedef struct {
  uint64_t begin, end, header;
} Range;

typedef struct {
  Range *ranges;
  size_t count, capacity;
} RangeList;

typedef struct {
  const uint8_t *data;
  AVIOContext *io;
  int64_t base;
  uint64_t size;
} MovSource;

typedef struct {
  uint64_t pos;
  uint32_t size, duration;
  int key;
  int64_t dts, pts;
} MovSample;

typedef struct {
  MovSample *samples;
  unsigned count, cursor, capacity;
  int rate;
  uint32_t id;
  int64_t next_dts;
  Box header;
} MovTrack;

typedef struct {
  MovSource source;
  uint8_t *data;
  MovTrack *tracks;
  unsigned count, indexed_samples;
} MovInput;

typedef struct {
  Box offsets, chunks, sizes, times, composition, sync;
  unsigned offset_width, chunk_count, chunk_runs, fixed_size, sample_count;
} SampleTables;


static int read_at(const MovSource *source, uint64_t offset, uint8_t *buf, size_t size)
{
  if (offset > source->size || size > source->size - offset || size > INT_MAX)
    return AVERROR_INVALIDDATA;
  if (!size)
    return 0;
  if (source->data) {
    memcpy(buf, source->data + (size_t)offset, size);
    return 0;
  }
  int64_t position = source->base + (int64_t)offset;
  if (avio_tell(source->io) != position) {
    int64_t actual = avio_seek(source->io, position, SEEK_SET);
    if (actual != position)
      return actual < 0 ? (int)actual : AVERROR(EIO);
  }
  int read = avio_read(source->io, buf, (int)size);
  if (read == (int)size)
    return 0;
  if (read == AVERROR_EOF || avio_feof(source->io))
    return AVERROR_INVALIDDATA;
  if (source->io->error)
    return source->io->error;
  return read < 0 ? read : AVERROR(EAGAIN);
}

static int load_box(const MovSource *source, Range range, Box *box, uint8_t **owned)
{
  const unsigned max_metadata_size = 128u * 1024u * 1024u;
  uint64_t size = range.end - range.begin;
  *owned = NULL;
  if (size > max_metadata_size)
    return AVERROR(EFBIG);
  box->n = (size_t)size;
  if (source->data) {
    box->p = source->data + (size_t)range.begin;
    return 0;
  }
  uint8_t *buf = av_malloc(box->n);
  if (!buf)
    return AVERROR(ENOMEM);
  int ret = read_at(source, range.begin, buf, box->n);
  if (ret < 0) {
    av_free(buf);
    return ret;
  }
  *owned = buf;
  box->p = buf;
  return 0;
}

static int append_range(RangeList *list, Range range)
{
  if (list->count == list->capacity) {
    const size_t max_capacity = 1000000;
    size_t capacity = list->capacity ? list->capacity * 2 : 16;
    if (list->count == max_capacity)
      return AVERROR(EFBIG);
    if (capacity > max_capacity)
      capacity = max_capacity;
    Range *ranges = av_realloc(list->ranges, capacity * sizeof(*ranges));
    if (!ranges)
      return AVERROR(ENOMEM);
    list->ranges = ranges;
    list->capacity = capacity;
  }
  list->ranges[list->count++] = range;
  return 0;
}

static int scan_boxes(const MovSource *source, Range *movie, RangeList *media, RangeList *fragments)
{
  uint64_t offset = 0;
  if (source->size < 8)
    return AVERROR_DEMUXER_NOT_FOUND;
  unsigned box_count = 0;
  while (offset < source->size) {
    if (++box_count > 1000000)
      return AVERROR(EFBIG);
    uint8_t bytes[16];
    unsigned head = 8;
    int ret = read_at(source, offset, bytes, head);
    if (ret < 0)
      return ret;
    const uint8_t *type = bytes + 4;
    if (!offset && memcmp(type, "ftyp", 4) && memcmp(type, "moov", 4) &&
        memcmp(type, "mdat", 4) && memcmp(type, "free", 4) && memcmp(type, "wide", 4) &&
        memcmp(type, "skip", 4) && memcmp(type, "pdin", 4) && memcmp(type, "sidx", 4))
      return AVERROR_DEMUXER_NOT_FOUND;
    uint64_t length = u32(bytes);
    if (length == 1) {
      ret = read_at(source, offset + head, bytes + head, 8);
      if (ret < 0)
        return ret;
      head += 8;
      length = u64(bytes + 8);
    } else if (!length)
      length = source->size - offset;
    if (length < head || length > source->size - offset)
      return AVERROR_INVALIDDATA;
    Range box = {offset + head, offset + length, offset};
    if (!memcmp(type, "moov", 4)) {
      if (movie->end)
        return AVERROR_INVALIDDATA;
      *movie = box;
    } else if (!memcmp(type, "mdat", 4)) {
      ret = append_range(media, box);
      if (ret < 0)
        return ret;
    } else if (!memcmp(type, "moof", 4)) {
      ret = append_range(fragments, box);
      if (ret < 0)
        return ret;
    }
    offset += length;
  }
  return movie->end && media->count ? 0 : AVERROR_DEMUXER_NOT_FOUND;
}

enum { MAX_INDEXED_SAMPLES = 8000000 };

static int reserve_samples(MovInput *mov, MovTrack *track, unsigned count)
{
  if (count > MAX_INDEXED_SAMPLES - mov->indexed_samples ||
      (uint64_t)(track->count + count) * sizeof(*track->samples) > SIZE_MAX)
    return AVERROR(EFBIG);
  unsigned needed = track->count + count;
  if (needed <= track->capacity)
    return 0;
  unsigned capacity = track->capacity && track->capacity <= MAX_INDEXED_SAMPLES / 2
                    ? track->capacity * 2 : needed;
  if (capacity < needed || (uint64_t)capacity * sizeof(*track->samples) > SIZE_MAX)
    capacity = needed;
  MovSample *samples = av_realloc(track->samples, (size_t)capacity * sizeof(*samples));
  if (!samples)
    return AVERROR(ENOMEM);
  track->samples = samples;
  track->capacity = capacity;
  return 0;
}

static int read_tables(Box table, SampleTables *t, int fragmented)
{
  t->offset_width = 4;
  if (find_box(table, "stco", &t->offsets)) {
    t->offset_width = 8;
    if (find_box(table, "co64", &t->offsets))
      return -1;
  }
  if (find_box(table, "stsc", &t->chunks) || find_box(table, "stsz", &t->sizes) ||
      find_box(table, "stts", &t->times) ||
      t->offsets.n < 8 || t->chunks.n < 8 || t->sizes.n < 12 || t->times.n < 8 ||
      u32(t->offsets.p) || u32(t->chunks.p) || u32(t->sizes.p) || u32(t->times.p))
    return -1;
  t->sample_count = u32(t->sizes.p + 8);
  t->fixed_size = u32(t->sizes.p + 4);
  t->chunk_count = u32(t->offsets.p + 4);
  t->chunk_runs = u32(t->chunks.p + 4);
  if (!t->sample_count)
    return fragmented && !t->chunk_count && !t->chunk_runs && !u32(t->times.p + 4) ? 0 : -1;
  if (!t->chunk_count || !t->chunk_runs ||
      t->chunk_count > (t->offsets.n - 8) / t->offset_width ||
      t->chunk_runs > (t->chunks.n - 8) / 12 ||
      (!t->fixed_size && t->sample_count > (t->sizes.n - 12) / 4))
    return -1;
  unsigned previous = 0;
  for (unsigned i = 0; i < t->chunk_runs; i++) {
    const uint8_t *entry = t->chunks.p + 8 + (size_t)i * 12;
    unsigned first = u32(entry);
    if ((!i && first != 1) || first <= previous || first > t->chunk_count ||
        !u32(entry + 4) || u32(entry + 8) != 1)
      return -1;
    previous = first;
  }
  find_box(table, "ctts", &t->composition);
  find_box(table, "stss", &t->sync);
  return 0;
}

static uint64_t mdat_end(uint64_t offset, const RangeList *media)
{
  size_t lo = 0, hi = media->count;
  while (lo < hi) {
    size_t mid = lo + (hi - lo) / 2;
    Range range = media->ranges[mid];
    if (offset < range.begin)
      hi = mid;
    else if (offset >= range.end)
      lo = mid + 1;
    else
      return range.end;
  }
  return 0;
}

static int index_offsets(const SampleTables *t, MovSample *out, const RangeList *media)
{
  unsigned run = 0, sample = 0;
  for (unsigned chunk = 0; chunk < t->chunk_count; chunk++) {
    if (run + 1 < t->chunk_runs && u32(t->chunks.p + 8 + (size_t)(run + 1) * 12) == chunk + 1)
      run++;
    unsigned count = u32(t->chunks.p + 12 + (size_t)run * 12);
    const uint8_t *entry = t->offsets.p + 8 + (size_t)chunk * t->offset_width;
    uint64_t offset = t->offset_width == 8 ? u64(entry) : u32(entry);
    uint64_t end = mdat_end(offset, media);
    if (!end || count > t->sample_count - sample)
      return -1;
    for (unsigned i = 0; i < count; i++, sample++) {
      unsigned size = t->fixed_size ? t->fixed_size : u32(t->sizes.p + 12 + (size_t)sample * 4);
      if (!size || size > INT_MAX || size > end - offset)
        return -1;
      out[sample].size = size;
      out[sample].pos = offset;
      offset += size;
    }
  }
  return sample == t->sample_count ? 0 : -1;
}

static int add_timestamp(int64_t left, int64_t right, int64_t *sum)
{
  if ((right > 0 && left > INT64_MAX - right) ||
      (right < 0 && left <= INT64_MIN - right))
    return -1;
  *sum = left + right;
  return 0;
}

static int index_timestamps(const SampleTables *t, MovSample *samples,
                            int64_t *next_dts)
{
  unsigned count = u32(t->times.p + 4), index = 0;
  int64_t dts = 0;
  if (!count || count > (t->times.n - 8) / 8)
    return -1;
  for (unsigned i = 0; i < count; i++) {
    const uint8_t *entry = t->times.p + 8 + (size_t)i * 8;
    unsigned run = u32(entry), duration = u32(entry + 4);
    if (!run || run > t->sample_count - index)
      return -1;
    for (unsigned j = 0; j < run; j++, index++) {
      samples[index].pts = samples[index].dts = dts;
      samples[index].duration = duration;
      if (add_timestamp(dts, duration, &dts))
        return -1;
    }
  }
  if (index != t->sample_count)
    return -1;
  if (t->composition.p) {
    const Box box = t->composition;
    index = 0;
    if (box.n < 8 || box.p[0] > 1 || (u32(box.p) & 0xffffff))
      return -1;
    count = u32(box.p + 4);
    if (!count || count > (box.n - 8) / 8)
      return -1;
    for (unsigned i = 0; i < count; i++) {
      const uint8_t *entry = box.p + 8 + (size_t)i * 8;
      unsigned run = u32(entry), raw = u32(entry + 4);
      int64_t delay = box.p[0] && raw > INT32_MAX ? (int64_t)raw - (INT64_C(1) << 32) : raw;
      if (!run || run > t->sample_count - index)
        return -1;
      for (unsigned j = 0; j < run; j++, index++) {
        if (add_timestamp(samples[index].dts, delay, &samples[index].pts))
          return -1;
      }
    }
    if (index != t->sample_count)
      return -1;
  }

  *next_dts = dts;
  return 0;
}

static int index_sync(const SampleTables *t, MovSample *samples)
{
  for (unsigned i = 0; i < t->sample_count; i++)
    samples[i].key = !t->sync.p;
  if (!t->sync.p)
    return 0;
  if (t->sync.n < 8 || u32(t->sync.p))
    return -1;
  unsigned count = u32(t->sync.p + 4), previous = 0;
  if (count > (t->sync.n - 8) / 4)
    return -1;
  for (unsigned i = 0; i < count; i++) {
    unsigned index = u32(t->sync.p + 8 + (size_t)i * 4);
    if (index <= previous || index > t->sample_count)
      return -1;
    samples[index - 1].key = 1;
    previous = index;
  }
  return 0;
}

static int rescale_positive(uint64_t value, unsigned num, unsigned den, int64_t *out)
{
  uint64_t fraction = ((value % den) * num + den / 2) / den;
  uint64_t whole = value / den;
  if (whole > (INT64_MAX - fraction) / num)
    return -1;
  *out = (int64_t)(whole * num + fraction);
  return 0;
}

/* Applies the edit list (elst): segments play back to back; empty edits are gaps, media segments
 * map media time [media_time, media_time + duration) to the running timeline. A sample belongs to
 * the first segment that covers it (repeated segments are not replayed); samples before the first
 * segment keep a negative timestamp as decoder preroll; samples past the last segment are dropped.
 * An edit list that cannot be applied (rate != 1) is ignored and the track starts at its first
 * timestamp. */
static int apply_edit(Box track, unsigned movie_rate, MovTrack *index,
                      int64_t first, int64_t end, AVStream *stream)
{
  Box edts = {0}, elst = {0};
  int64_t *shift = NULL;
  uint8_t *done = NULL;
  if (find_box(track, "edts", &edts) || !movie_rate || find_box(edts, "elst", &elst) || elst.n < 8 ||
      elst.p[0] > 1 || (u32(elst.p) & 0xffffff))
    goto plain;
  unsigned count = u32(elst.p + 4), wide = elst.p[0], stride = wide ? 20 : 12;
  if (!count || count > 4096 || count > (elst.n - 8) / stride)
    goto plain;
  shift = av_mallocz(((size_t)index->count + 1) * sizeof *shift);
  done = av_mallocz((size_t)index->count + 1);
  if (!shift || !done)
    goto plain;
  int64_t t = 0, leading = 0, first_media = 0, first_shift = 0;
  int have = 0;
  for (unsigned i = 0; i < count; i++) {
    const uint8_t *p = elst.p + 8 + (size_t)i * stride;
    uint64_t segment = wide ? u64(p) : u32(p);
    int64_t media_time = wide ? (int64_t)u64(p + 8) : (int32_t)u32(p + 4);
    int64_t dur;
    if (u32(p + stride - 4) != 65536)
      goto plain;
    if (media_time == -1) {
      if (rescale_positive(segment, index->rate, movie_rate, &dur))
        goto plain;
      if (!have)
        leading += dur;
      t += dur;
      continue;
    }
    if (media_time < 0 || rescale_positive(segment, index->rate, movie_rate, &dur))
      goto plain;
    if (!segment || dur > end - media_time)
      dur = end > media_time ? end - media_time : 0;
    int64_t hi = media_time + dur;
    unsigned taken = 0;
    for (unsigned j = 0; j < index->count; j++) {
      const MovSample *sample = &index->samples[j];
      if (!done[j] && sample->pts >= media_time && sample->pts < hi) {
        done[j] = 1;
        shift[j] = t - media_time;
        taken++;
      }
    }
    if (!have) {
      have = 1;
      first_media = media_time;
      first_shift = t - media_time;
    }
    if (taken || dur == 0)
      t += dur;
  }
  if (!have)
    goto plain;
  unsigned kept = 0;
  for (unsigned j = 0; j < index->count; j++) {
    MovSample sample = index->samples[j];
    int64_t delta;
    if (done[j])
      delta = shift[j];
    else if (sample.pts < first_media)
      delta = first_shift;
    else
      continue;
    if (add_timestamp(sample.pts, delta, &sample.pts) || add_timestamp(sample.dts, delta, &sample.dts)) {
      av_free(shift);
      av_free(done);
      return -1;
    }
    index->samples[kept++] = sample;
  }
  index->count = kept;
  stream->start_time = leading;
  stream->duration = t - leading;
  av_free(shift);
  av_free(done);
  return 0;
plain:
  av_free(shift);
  av_free(done);
  stream->start_time = first;
  return add_timestamp(end, -first, &stream->duration);
}

static int read_description(Box table, AVCodecParameters *par, Box *config)
{
  Box sd = {0}, entry = {0};
  const uint8_t *tag;
  size_t offset = 8;
  if (find_box(table, "stsd", &sd) || sd.n < 8 || u32(sd.p) || !u32(sd.p + 4) ||
      next_box(sd, &offset, &entry, &tag))
    return AVERROR_INVALIDDATA;
  int avc = !memcmp(tag, "avc1", 4) || !memcmp(tag, "avc3", 4);
  int hevc = !memcmp(tag, "hvc1", 4) || !memcmp(tag, "hev1", 4);
  if (par->codec_type == AVMEDIA_TYPE_VIDEO && (avc || hevc)) {
    if (u32(sd.p + 4) != 1 || entry.n < 78 || u16(entry.p + 6) != 1 ||
        find_box((Box){entry.p + 78, entry.n - 78}, avc ? "avcC" : "hvcC", config))
      return AVERROR_INVALIDDATA;
    par->codec_id = avc ? AV_CODEC_ID_H264 : AV_CODEC_ID_HEVC;
    par->width = (int)u16(entry.p + 24);
    par->height = (int)u16(entry.p + 26);
    par->format = AV_PIX_FMT_RGBA;
  } else if (par->codec_type == AVMEDIA_TYPE_AUDIO && !memcmp(tag, "mp4a", 4)) {
    Box esds = {0}, wave = {0}, children;
    if (u32(sd.p + 4) != 1 || entry.n < 28 || u16(entry.p + 6) != 1)
      return AVERROR_INVALIDDATA;
    unsigned version = u16(entry.p + 8);
    size_t skip = version == 0 ? 28 : version == 1 ? 44 : 0;
    if (!skip || entry.n < skip)
      return AVERROR_PATCHWELCOME;
    children = (Box){entry.p + skip, entry.n - skip};
    if (find_box(children, "esds", &esds) &&
        (find_box(children, "wave", &wave) || find_box(wave, "esds", &esds)))
      return AVERROR_INVALIDDATA;
    if (cats_aac__mp4_esds(esds, config))
      return AVERROR_PATCHWELCOME;
    par->codec_id = AV_CODEC_ID_AAC;
    par->channels = (int)u16(entry.p + 16);
    par->sample_rate = (int)(u32(entry.p + 24) >> 16);
    par->format = AV_SAMPLE_FMT_S16;
    cats_aac_decoder *aac = NULL;
    if (!cats_aac_decoder_create(config->p, config->n, &aac)) {
      cats_aac_decode_info info;
      cats_aac_decoder_info(aac, &info);
      par->sample_rate = (int)info.sample_rate;
      par->channels = (int)info.channels;
      cats_aac_decoder_free(aac);
    }
  } else
    return AVERROR_PATCHWELCOME;
  return config->n && config->n <= INT_MAX ? 0 : AVERROR_INVALIDDATA;
}

static int open_track(AVFormatContext *ctx, MovInput *mov, Box track,
                      const RangeList *media, int fragmented)
{
  Box mdia, hdlr, mdhd, minf, table, config = {0}, tkhd = {0};
  unsigned rate;
  AVCodecParameters par = {0};
  SampleTables tables = {0};
  MovTrack index = {0};
  if (find_box(track, "mdia", &mdia) || find_box(mdia, "hdlr", &hdlr) || hdlr.n < 12)
    return AVERROR_INVALIDDATA;
  if (!memcmp(hdlr.p + 8, "vide", 4))
    par.codec_type = AVMEDIA_TYPE_VIDEO;
  else if (!memcmp(hdlr.p + 8, "soun", 4))
    par.codec_type = AVMEDIA_TYPE_AUDIO;
  else
    return AVERROR_PATCHWELCOME;
  if (find_box(mdia, "mdhd", &mdhd) || cats_aac__mp4_timescale(mdhd, &rate) || rate > INT_MAX ||
      find_box(mdia, "minf", &minf) || find_box(minf, "stbl", &table))
    return AVERROR_INVALIDDATA;
  int ret = read_description(table, &par, &config);
  if (ret < 0)
    return ret;
  if (find_box(track, "tkhd", &tkhd) || tkhd.n < 16 || tkhd.p[0] > 1 || (tkhd.p[0] && tkhd.n < 24))
    return AVERROR_INVALIDDATA;
  index.id = u32(tkhd.p + (tkhd.p[0] ? 20 : 12));
  if (!index.id)
    return AVERROR_INVALIDDATA;
  for (unsigned i = 0; i < mov->count; i++) {
    if (mov->tracks[i].id == index.id)
      return AVERROR_INVALIDDATA;
  }
  if (mov->count >= 128)
    return AVERROR(EFBIG);
  index.rate = (int)rate;
  index.header = track;
  if (read_tables(table, &tables, fragmented) || tables.sample_count > mov->source.size)
    return AVERROR_INVALIDDATA;
  if (tables.sample_count) {
    ret = reserve_samples(mov, &index, tables.sample_count);
    if (ret < 0)
      return ret;
    index.count = tables.sample_count;
    ret = AVERROR_INVALIDDATA;
    if (index_offsets(&tables, index.samples, media) ||
        index_timestamps(&tables, index.samples, &index.next_dts) ||
        index_sync(&tables, index.samples))
      goto fail;
  }

  ret = AVERROR(ENOMEM);
  MovTrack *tracks = av_realloc(mov->tracks, (mov->count + 1) * sizeof(*tracks));
  if (!tracks)
    goto fail;
  mov->tracks = tracks;
  par.extradata = av_mallocz(config.n + AV_INPUT_BUFFER_PADDING_SIZE);
  if (!par.extradata)
    goto fail;
  memcpy(par.extradata, config.p, config.n);
  par.extradata_size = (int)config.n;
  if (par.codec_type == AVMEDIA_TYPE_AUDIO && !par.sample_rate)
    par.sample_rate = (int)rate;
  AVStream *stream = avformat_new_stream(ctx, NULL);
  if (!stream) {
    av_free(par.extradata);
    goto fail;
  }
  *stream->codecpar = par;
  stream->time_base = av_make_q(1, index.rate);
  mov->tracks[mov->count++] = index;
  mov->indexed_samples += index.count;
  return 0;

fail:
  av_free(index.samples);
  return ret;
}

static int finish_tracks(AVFormatContext *ctx, MovInput *mov, unsigned movie_rate)
{
  int64_t end_us = INT64_MIN;
  ctx->start_time = INT64_MAX;
  for (unsigned i = 0; i < mov->count; i++) {
    MovTrack *track = &mov->tracks[i];
    AVStream *stream = ctx->streams[i];
    int64_t first = INT64_MAX, end = INT64_MIN, start_us, duration_us, stream_end;
    if (!track->count) {
      track->header = (Box){0};
      continue;
    }
    for (unsigned j = 0; j < track->count; j++) {
      MovSample *sample = &track->samples[j];
      int64_t stop;
      if (add_timestamp(sample->pts, sample->duration, &stop))
        return AVERROR_INVALIDDATA;
      if (sample->pts < first)
        first = sample->pts;
      if (stop > end)
        end = stop;
    }
    if (apply_edit(track->header, movie_rate, track, first, end, stream) ||
        rescale_positive((uint64_t)stream->duration, AV_TIME_BASE, track->rate, &duration_us) ||
        rescale_positive(stream->start_time < 0 ? (uint64_t)-stream->start_time : (uint64_t)stream->start_time,
                         AV_TIME_BASE, track->rate, &start_us))
      return AVERROR_INVALIDDATA;
    if (stream->start_time < 0)
      start_us = -start_us;
    if (add_timestamp(start_us, duration_us, &stream_end))
      return AVERROR_INVALIDDATA;
    if (start_us < ctx->start_time)
      ctx->start_time = start_us;
    if (stream_end > end_us)
      end_us = stream_end;
    stream->nb_frames = track->count;
    track->header = (Box){0};
  }
  if (!mov->indexed_samples)
    return AVERROR_INVALIDDATA;
  return add_timestamp(end_us, -ctx->start_time, &ctx->duration) ? AVERROR_INVALIDDATA : 0;
}

typedef struct {
  uint32_t description, duration, size, flags;
} FragmentDefaults;

typedef struct {
  MovTrack *track;
  uint64_t base, next_offset;
  int64_t dts;
  FragmentDefaults defaults;
  int duration_empty;
} TrackFragment;

enum {
  TFHD_BASE_OFFSET = 0x000001, TFHD_DESCRIPTION = 0x000002,
  TFHD_DURATION = 0x000008, TFHD_SIZE = 0x000010, TFHD_FLAGS = 0x000020,
  TFHD_EMPTY = 0x010000, TFHD_BASE_MOOF = 0x020000
};
enum {
  TRUN_OFFSET = 0x000001, TRUN_FIRST_FLAGS = 0x000004,
  TRUN_DURATION = 0x000100, TRUN_SIZE = 0x000200,
  TRUN_FLAGS = 0x000400, TRUN_COMPOSITION = 0x000800
};

static int read_word(Box *box, uint32_t *out)
{
  if (box->n < 4)
    return -1;
  *out = u32(box->p);
  box->p += 4;
  box->n -= 4;
  return 0;
}

static int fragment_defaults(Box mvex, uint32_t id, FragmentDefaults *defaults)
{
  size_t offset = 0;
  while (offset < mvex.n) {
    Box box;
    const uint8_t *tag;
    if (next_box(mvex, &offset, &box, &tag))
      return -1;
    if (memcmp(tag, "trex", 4))
      continue;
    if (box.n < 24 || u32(box.p))
      return -1;
    if (u32(box.p + 4) != id)
      continue;
    defaults->description = u32(box.p + 8);
    defaults->duration = u32(box.p + 12);
    defaults->size = u32(box.p + 16);
    defaults->flags = u32(box.p + 20);
    return 0;
  }
  return -1;
}

static int read_tfhd(MovInput *mov, Box traf, Box mvex, uint64_t moof, uint64_t previous_end,
                     TrackFragment *fragment)
{
  Box box = {0}, tfdt = {0};
  uint32_t flags, id;
  if (find_box(traf, "tfhd", &box) || read_word(&box, &flags) || read_word(&box, &id) ||
      (flags & ~(TFHD_BASE_OFFSET | TFHD_DESCRIPTION | TFHD_DURATION | TFHD_SIZE |
                 TFHD_FLAGS | TFHD_EMPTY | TFHD_BASE_MOOF)) ||
      fragment_defaults(mvex, id, &fragment->defaults))
    return AVERROR_INVALIDDATA;
  for (unsigned i = 0; i < mov->count; i++) {
    if (mov->tracks[i].id == id) {
      fragment->track = &mov->tracks[i];
      fragment->dts = fragment->track->next_dts;
      break;
    }
  }
  fragment->base = flags & TFHD_BASE_MOOF ? moof : previous_end;
  if (flags & TFHD_BASE_OFFSET) {
    if (box.n < 8 || flags & TFHD_BASE_MOOF)
      return AVERROR_INVALIDDATA;
    fragment->base = u64(box.p);
    box.p += 8;
    box.n -= 8;
  }
  FragmentDefaults *defaults = &fragment->defaults;
  if (((flags & TFHD_DESCRIPTION) && read_word(&box, &defaults->description)) ||
      ((flags & TFHD_DURATION) && read_word(&box, &defaults->duration)) ||
      ((flags & TFHD_SIZE) && read_word(&box, &defaults->size)) ||
      ((flags & TFHD_FLAGS) && read_word(&box, &defaults->flags)))
    return AVERROR_INVALIDDATA;
  if (fragment->track && defaults->description != 1)
    return AVERROR_PATCHWELCOME;
  if (!find_box(traf, "tfdt", &tfdt)) {
    if (tfdt.n < 8 || tfdt.p[0] > 1 || (u32(tfdt.p) & 0xffffff) ||
        (tfdt.p[0] && tfdt.n < 12))
      return AVERROR_INVALIDDATA;
    uint64_t dts = tfdt.p[0] ? u64(tfdt.p + 4) : u32(tfdt.p + 4);
    if (dts > INT64_MAX || (fragment->track && fragment->track->count && dts < (uint64_t)fragment->dts))
      return AVERROR_INVALIDDATA;
    fragment->dts = (int64_t)dts;
  }
  if (fragment->base > mov->source.size)
    return AVERROR_INVALIDDATA;
  fragment->next_offset = fragment->base;
  fragment->duration_empty = !!(flags & TFHD_EMPTY);
  return 0;
}

static int read_trun(MovInput *mov, TrackFragment *fragment, Box box, const RangeList *media)
{
  uint32_t options, count, raw_offset, first_flags = fragment->defaults.flags;
  int64_t dts = fragment->dts;
  uint64_t offset = fragment->next_offset;
  if (read_word(&box, &options) || read_word(&box, &count) || (options >> 24) > 1)
    return AVERROR_INVALIDDATA;
  unsigned flags = options & 0xffffff;
  if (flags & ~(TRUN_OFFSET | TRUN_FIRST_FLAGS | TRUN_DURATION | TRUN_SIZE | TRUN_FLAGS | TRUN_COMPOSITION))
    return AVERROR_PATCHWELCOME;
  if (flags & TRUN_OFFSET) {
    if (read_word(&box, &raw_offset))
      return AVERROR_INVALIDDATA;
    int64_t real_offset;
    int64_t delta = raw_offset <= INT32_MAX ? (int64_t)raw_offset : (int64_t)raw_offset - (INT64_C(1) << 32);
    if (add_timestamp((int64_t)fragment->base, delta, &real_offset) || real_offset < 0)
      return AVERROR_INVALIDDATA;
    offset = (uint64_t)real_offset;
  }
  if ((flags & TRUN_FIRST_FLAGS) && ((flags & TRUN_FLAGS) || read_word(&box, &first_flags)))
    return AVERROR_INVALIDDATA;

  unsigned words = !!(flags & TRUN_DURATION) + !!(flags & TRUN_SIZE) +
                   !!(flags & TRUN_FLAGS) + !!(flags & TRUN_COMPOSITION);
  if ((words && count > box.n / (words * 4)) || (fragment->duration_empty && count))
    return AVERROR_INVALIDDATA;
  if (!count) {
    fragment->next_offset = offset;
    return 0;
  }
  uint64_t end = mdat_end(offset, media);
  if (!end || count > end - offset)
    return AVERROR_INVALIDDATA;

  MovTrack *track = fragment->track;
  if (track) {
    int ret = reserve_samples(mov, track, count);
    if (ret < 0)
      return ret;
  } else if (count > MAX_INDEXED_SAMPLES)
    return AVERROR(EFBIG);

  for (unsigned i = 0; i < count; i++) {
    uint32_t duration = fragment->defaults.duration, size = fragment->defaults.size;
    uint32_t sample_flags = i ? fragment->defaults.flags : first_flags, composition = 0;
    if (((flags & TRUN_DURATION) && read_word(&box, &duration)) ||
        ((flags & TRUN_SIZE) && read_word(&box, &size)) ||
        ((flags & TRUN_FLAGS) && read_word(&box, &sample_flags)) ||
        ((flags & TRUN_COMPOSITION) && read_word(&box, &composition)) ||
        !size || size > INT_MAX || size > end - offset)
      return AVERROR_INVALIDDATA;
    int64_t cts = (options >> 24) && composition > INT32_MAX
                ? (int64_t)composition - (INT64_C(1) << 32) : composition;
    MovSample sample = {.pos = offset, .size = size, .duration = duration, .dts = dts,
                        .key = !(sample_flags & 0x10000) && ((sample_flags >> 24) & 3) != 1};
    if (add_timestamp(dts, cts, &sample.pts) || add_timestamp(dts, duration, &dts))
      return AVERROR_INVALIDDATA;
    if (track)
      track->samples[track->count + i] = sample;
    offset += size;
  }
  if (track) {
    track->count += count;
    mov->indexed_samples += count;
    track->next_dts = dts;
  }
  fragment->next_offset = offset;
  fragment->dts = dts;
  return 0;
}

static int read_fragment(MovInput *mov, Range range, Box mvex, const RangeList *media)
{
  Box moof = {0};
  uint8_t *owned = NULL;
  size_t offset = 0;
  uint64_t previous_end = range.header;
  int ret = load_box(&mov->source, range, &moof, &owned);
  if (ret < 0)
    return ret;
  while (offset < moof.n) {
    const uint8_t *tag;
    Box traf;
    if (next_box(moof, &offset, &traf, &tag)) {
      ret = AVERROR_INVALIDDATA;
      break;
    }
    if (memcmp(tag, "traf", 4))
      continue;
    TrackFragment fragment = {0};
    ret = read_tfhd(mov, traf, mvex, range.header, previous_end, &fragment);
    if (ret < 0)
      break;
    size_t inner = 0;
    while (inner < traf.n) {
      Box box;
      if (next_box(traf, &inner, &box, &tag)) {
        ret = AVERROR_INVALIDDATA;
        break;
      }
      if (memcmp(tag, "trun", 4))
        continue;
      ret = read_trun(mov, &fragment, box, media);
      if (ret < 0)
        break;
    }
    if (ret < 0)
      break;
    previous_end = fragment.next_offset;
  }
  av_free(owned);
  return ret;
}

static void destroy_mov(MovInput *mov)
{
  if (!mov)
    return;
  for (unsigned i = 0; i < mov->count; i++)
    av_free(mov->tracks[i].samples);
  av_free(mov->tracks);
  av_free(mov->data);
  av_free(mov);
}

static void close_mov(AVFormatContext *ctx)
{
  destroy_mov(ctx->priv_data);
  ctx->priv_data = NULL;
}

static int open_mov(AVFormatContext *ctx, MovSource source)
{
  Range movie_range = {0};
  RangeList media = {0}, fragments = {0};
  Box movie = {0}, header = {0}, mvex = {0}, box;
  uint8_t *owned = NULL;
  MovInput *mov = NULL;
  size_t offset = 0;
  unsigned movie_rate = 0;
  int ret = scan_boxes(&source, &movie_range, &media, &fragments);
  if (ret < 0)
    goto done;
  ret = load_box(&source, movie_range, &movie, &owned);
  if (ret < 0)
    goto done;
  if (!find_box(movie, "mvhd", &header))
    cats_aac__mp4_timescale(header, &movie_rate);
  find_box(movie, "mvex", &mvex);
  if (fragments.count && !mvex.p) {
    ret = AVERROR_INVALIDDATA;
    goto done;
  }

  mov = av_mallocz(sizeof(*mov));
  if (!mov) {
    ret = AVERROR(ENOMEM);
    goto done;
  }
  mov->source = source;
  while (offset < movie.n) {
    const uint8_t *tag;
    if (next_box(movie, &offset, &box, &tag)) {
      ret = AVERROR_INVALIDDATA;
      goto done;
    }
    if (memcmp(tag, "trak", 4))
      continue;
    ret = open_track(ctx, mov, box, &media, mvex.p != NULL);
    if (ret < 0 && (ret != AVERROR_PATCHWELCOME || (ctx->flags & AVFMT_FLAG_CATS_STRICT_TRACKS)))
      goto done;
  }
  if (!mov->count) {
    ret = AVERROR_PATCHWELCOME;
    goto done;
  }
  for (size_t i = 0; i < fragments.count; i++) {
    ret = read_fragment(mov, fragments.ranges[i], mvex, &media);
    if (ret < 0)
      goto done;
  }
  ret = finish_tracks(ctx, mov, movie_rate);
  if (ret < 0)
    goto done;

  ctx->priv_data = mov;
  ctx->iformat = &cats_mov_demuxer;
  mov = NULL;

done:
  destroy_mov(mov);
  av_free(owned);
  av_free(media.ranges);
  av_free(fragments.ranges);
  return ret;
}

static int cats_mov_open(AVFormatContext *ctx, uint8_t *data, size_t size)
{
  int ret = open_mov(ctx, (MovSource){.data = data, .size = size});
  if (!ret)
    ((MovInput *)ctx->priv_data)->data = data;
  return ret;
}

static int cats_mov_open_seekable(AVFormatContext *ctx)
{
  int64_t base = avio_tell(ctx->pb);
  int64_t end = avio_size(ctx->pb);
  if (end < 0)
    return AVERROR(ENOSYS);
  if (base < 0 || base > end)
    return AVERROR_INVALIDDATA;
  return open_mov(ctx, (MovSource){.io = ctx->pb, .base = base, .size = (uint64_t)(end - base)});
}

static int compare_time(int64_t a, int scale_a, int64_t b, int scale_b)
{
  int64_t first = a / scale_a, second = b / scale_b;
  if (first != second)
    return first < second ? -1 : 1;
  first = (a % scale_a) * scale_b;
  second = (b % scale_b) * scale_a;
  return first < second ? -1 : first > second;
}

static int read_track_packet(MovInput *mov, MovTrack *track, AVPacket *pkt)
{
  if (track->cursor == track->count)
    return AVERROR_EOF;
  const MovSample *sample = &track->samples[track->cursor];
  int ret = av_new_packet(pkt, (int)sample->size);
  if (ret < 0)
    return ret;
  ret = read_at(&mov->source, sample->pos, pkt->data, sample->size);
  if (ret < 0) {
    av_packet_unref(pkt);
    return ret;
  }
  pkt->stream_index = (int)(track - mov->tracks);
  pkt->pos = sample->pos;
  pkt->dts = sample->dts;
  pkt->pts = sample->pts;
  pkt->duration = sample->duration;
  pkt->flags = sample->key ? AV_PKT_FLAG_KEY : 0;
  track->cursor++;
  return 0;
}

int cats_avformat_read_track(AVFormatContext *ctx, int stream_index, AVPacket *pkt)
{
  if (!ctx || ctx->iformat != &cats_mov_demuxer || !ctx->priv_data || !pkt ||
      stream_index < 0 || (unsigned)stream_index >= ctx->nb_streams)
    return AVERROR(EINVAL);
  MovInput *mov = ctx->priv_data;
  return read_track_packet(mov, &mov->tracks[stream_index], pkt);
}

/* Decode one HEVC track from a borrowed MP4 buffer. */
int cats_shared_hevc_mov_decode(const uint8_t *src, size_t n, cats_video *out)
{
  AVFormatContext *ctx;
  AVPacket *pkt = NULL;
  const AVStream *stream = NULL;
  const AVCodecParameters *par;
  chd_dstate decoder;
  unsigned nal_length;
  size_t capacity = 0;
  int64_t previous_pts = 0, previous_duration = 0;
  int ret, r = CATS_ERR_FORMAT;

  if (!out) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  if (!src || !n) return CATS_ERR_ARG;
  ctx = avformat_alloc_context();
  if (!ctx) return CATS_ERR_NOMEM;
  ret = open_mov(ctx, (MovSource){.data = src, .size = n});
  if (ret < 0) {
    if (ret == AVERROR(ENOMEM)) r = CATS_ERR_NOMEM;
    else if (ret == AVERROR_PATCHWELCOME) r = CATS_ERR_UNSUPPORTED;
    goto done;
  }
  for (unsigned i = 0; i < ctx->nb_streams; i++) {
    if (ctx->streams[i]->codecpar->codec_id == AV_CODEC_ID_HEVC) {
      stream = ctx->streams[i];
      break;
    }
  }
  if (!stream) goto done;
  par = stream->codecpar;
  if (!par->extradata || par->extradata_size <= 0 ||
      stream->time_base.num <= 0 || stream->time_base.den <= 0) {
    r = CATS_ERR_DECODE;
    goto done;
  }
  pkt = av_packet_alloc();
  if (!pkt) { r = CATS_ERR_NOMEM; goto done; }
  if (chd_dec_init(&decoder)) r = CATS_ERR_NOMEM;
  else r = chd_hvcc_config(&decoder, par->extradata, (size_t)par->extradata_size, &nal_length);
  while (!r) {
    ret = cats_avformat_read_track(ctx, stream->index, pkt);
    if (ret == AVERROR_EOF) break;
    if (ret < 0) {
      r = ret == AVERROR(ENOMEM) ? CATS_ERR_NOMEM : CATS_ERR_DECODE;
      break;
    }
    if (pkt->pts == AV_NOPTS_VALUE || pkt->duration <= 0 ||
        (uint64_t)pkt->duration > UINT64_MAX / (unsigned)stream->time_base.num ||
        (out->frames && (previous_pts > INT64_MAX - previous_duration ||
                         pkt->pts != previous_pts + previous_duration))) {
      r = CATS_ERR_UNSUPPORTED;
      break;
    }
    r = chd_video_rate(out, (uint64_t)stream->time_base.den,
                       (uint64_t)pkt->duration * (unsigned)stream->time_base.num);
    if (!r) r = chd_hvcc_sample(&decoder, nal_length, pkt->data, (size_t)pkt->size);
    if (!r && decoder.finished) r = CATS_ERR_DECODE;
    if (!r) r = chd_video_append(&decoder, out, &capacity);
    chd_reset_picture(&decoder);
    previous_pts = pkt->pts;
    previous_duration = pkt->duration;
    av_packet_unref(pkt);
  }
  if (!r) r = chd_video_flush(&decoder, out, &capacity);
  chd_dec_free(&decoder);
  if (!r && !out->frames) r = CATS_ERR_DECODE;
done:
  av_packet_free(&pkt);
  avformat_free_context(ctx);
  if (r) cats_video_free(out);
  return r;
}

static int read_mov_packet(AVFormatContext *ctx, AVPacket *pkt)
{
  MovInput *mov = ctx->priv_data;
  MovTrack *chosen = NULL;
  MovSample *sample = NULL;
  for (unsigned i = 0; i < mov->count; i++) {
    MovTrack *track = &mov->tracks[i];
    if (track->cursor == track->count)
      continue;
    MovSample *candidate = &track->samples[track->cursor];
    int cmp = sample ? compare_time(candidate->dts, track->rate, sample->dts, chosen->rate) : -1;
    if (cmp < 0 || (cmp == 0 && candidate->pos < sample->pos)) {
      sample = candidate;
      chosen = track;
    }
  }
  return chosen ? read_track_packet(mov, chosen, pkt) : AVERROR_EOF;
}

static int seek_tracks(AVFormatContext *ctx, int stream_index, int64_t time, int flags, int align_tracks)
{
  MovInput *mov = ctx->priv_data;
  int backward = !!(flags & AVSEEK_FLAG_BACKWARD);
  int scale;
  if (flags & ~(AVSEEK_FLAG_BACKWARD | AVSEEK_FLAG_ANY))
    return AVERROR(ENOSYS);
  if (stream_index < 0) {
    scale = AV_TIME_BASE;
    stream_index = av_find_best_stream(ctx, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    if (stream_index < 0)
      stream_index = 0;
  } else {
    if ((unsigned)stream_index >= mov->count)
      return AVERROR(EINVAL);
    scale = mov->tracks[stream_index].rate;
  }
  MovTrack *master = &mov->tracks[stream_index];
  unsigned index = master->count;
  for (unsigned i = 0; i < master->count; i++) {
    const MovSample *sample = &master->samples[i];
    if (!sample->key && !(flags & AVSEEK_FLAG_ANY))
      continue;
    int cmp = compare_time(sample->pts, master->rate, time, scale);
    if ((backward ? cmp <= 0 : cmp >= 0) &&
        (index == master->count ||
         (backward ? sample->pts > master->samples[index].pts : sample->pts < master->samples[index].pts)))
      index = i;
  }
  if (index == master->count)
    return AVERROR(EINVAL);
  master->cursor = index;
  if (!align_tracks)
    return 0;
  for (unsigned i = 0; i < mov->count; i++) {
    if ((int)i == stream_index)
      continue;
    MovTrack *track = &mov->tracks[i];
    unsigned lo = 0, hi = track->count;
    while (lo < hi) {
      unsigned mid = lo + (hi - lo) / 2;
      if (compare_time(track->samples[mid].dts, track->rate, master->samples[index].dts, master->rate) <= 0)
        lo = mid + 1;
      else
        hi = mid;
    }
    track->cursor = lo ? lo - 1 : 0;
    if (!(flags & AVSEEK_FLAG_ANY)) {
      while (track->cursor && !track->samples[track->cursor].key)
        track->cursor--;
    }
  }
  return 0;
}

static int seek_mov(AVFormatContext *ctx, int stream_index, int64_t time, int flags)
{
  return seek_tracks(ctx, stream_index, time, flags, 1);
}

int cats_avformat_seek_track(AVFormatContext *ctx, int stream_index, int64_t time, int flags)
{
  if (!ctx || ctx->iformat != &cats_mov_demuxer || !ctx->priv_data ||
      stream_index < 0 || time == AV_NOPTS_VALUE)
    return AVERROR(EINVAL);
  return seek_tracks(ctx, stream_index, time, flags, 0);
}

static const AVInputFormat cats_mov_demuxer = {
  .name = "mov,mp4,m4a,3gp,3g2,mj2",
  .long_name = "QuickTime / ISO Base Media",
  .extensions = "mov,mp4,m4a,3gp,3g2,mj2",
  .read_packet = read_mov_packet,
  .close = close_mov,
  .read_seek = seek_mov,
};
