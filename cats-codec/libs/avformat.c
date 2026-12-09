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
#include "avformat_internal.h"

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
