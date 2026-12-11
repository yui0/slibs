/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifdef CATS_AVDEVICE_ABI_55

/* Built against the Berry Linux FFmpeg 2.2 headers, isolated from CATS layouts. */
#include <limits.h>
#include <stddef.h>
#include <pthread.h>
#include <libavdevice/avdevice.h>
#include <libavutil/opt.h>
#define SLIBS_ALSA_AVDEVICE
#include <alsa.h>
#undef SLIBS_ALSA_AVDEVICE

#if LIBAVFORMAT_VERSION_INT != AV_VERSION_INT(55, 33, 100) || \
    LIBAVCODEC_VERSION_INT != AV_VERSION_INT(55, 52, 102) || \
    LIBAVUTIL_VERSION_INT != AV_VERSION_INT(52, 66, 100)
#error "This adapter requires the Berry Linux FFmpeg 2.2 ABI"
#endif

typedef struct {
  const AVClass *class;
  int sample_rate, channels;
  AUDIO audio;
  int64_t pts;
} LegacyAlsa;

#define CAPTURE_OPTION(name, value, min, max) \
  {#name, NULL, offsetof(LegacyAlsa, name), AV_OPT_TYPE_INT, {.i64 = value}, min, max, AV_OPT_FLAG_DECODING_PARAM, NULL}
static const AVOption capture_options[] = {
  CAPTURE_OPTION(sample_rate, 48000, 1, INT_MAX),
  CAPTURE_OPTION(channels, 2, 1, 64),
  {0}
};
#undef CAPTURE_OPTION

static const AVClass capture_class = {
  .class_name = "ALSA PCM capture", .item_name = av_default_item_name,
  .option = capture_options, .version = LIBAVUTIL_VERSION_INT
};

void avpriv_set_pts_info(AVStream *stream, int wrap_bits, unsigned num, unsigned den);

static int capture_header(AVFormatContext *ctx)
{
  LegacyAlsa *state = ctx->priv_data;
  AVStream *stream = avformat_new_stream(ctx, NULL);
  if (!stream)
    return AVERROR(ENOMEM);
  int flags = AUDIO_CAPTURE | ((ctx->flags & AVFMT_FLAG_NONBLOCK) ? AUDIO_NONBLOCK : 0);
  int ret = AUDIO_init(&state->audio, ctx->filename, (unsigned)state->sample_rate,
                       state->channels, 1024, flags, SND_PCM_FORMAT_S16_LE);
  if (ret < 0)
    return ret;
  AVCodecContext *codec = stream->codec;
  codec->codec_type = AVMEDIA_TYPE_AUDIO;
  codec->codec_id = AV_CODEC_ID_PCM_S16LE;
  codec->sample_fmt = AV_SAMPLE_FMT_S16;
  codec->sample_rate = state->sample_rate;
  codec->channels = state->channels;
  codec->channel_layout = av_get_default_channel_layout(state->channels);
  codec->bits_per_coded_sample = 16;
  codec->block_align = state->channels * 2;
  int64_t bitrate = (int64_t)state->sample_rate * state->channels * 16;
  codec->bit_rate = bitrate <= INT_MAX ? (int)bitrate : 0;
  avpriv_set_pts_info(stream, 64, 1, state->sample_rate);
  return 0;
}

static int capture_close(AVFormatContext *ctx)
{
  LegacyAlsa *state = ctx->priv_data;
  if (state)
    AUDIO_close(&state->audio);
  return 0;
}

static int capture_packet(AVFormatContext *ctx, AVPacket *pkt)
{
  LegacyAlsa *state = ctx->priv_data;
  int max_frames = (int)state->audio.frames;
  int stride = state->channels * 2;
  if (state->pts > INT64_MAX - max_frames)
    return AVERROR(EOVERFLOW);
  int ret = av_new_packet(pkt, max_frames * stride);
  if (ret < 0)
    return ret;
  int frames = AUDIO_frame(&state->audio);
  if (frames < 0) {
    av_free_packet(pkt);
    return frames;
  }
  memcpy(pkt->data, state->audio.buffer, (size_t)frames * stride);
  av_shrink_packet(pkt, frames * stride);
  pkt->pts = pkt->dts = state->pts;
  pkt->duration = frames;
  pkt->stream_index = 0;
  pkt->flags |= AV_PKT_FLAG_KEY;
  state->pts += frames;
  return 0;
}

static int playback_header(AVFormatContext *ctx)
{
  LegacyAlsa *state = ctx->priv_data;
  if (ctx->nb_streams != 1 || ctx->streams[0]->codec->codec_type != AVMEDIA_TYPE_AUDIO)
    return AVERROR(EINVAL);
  AVStream *stream = ctx->streams[0];
  AVCodecContext *codec = stream->codec;
  snd_pcm_format_t format;
  switch (codec->codec_id) {
  case AV_CODEC_ID_PCM_S16LE: format = SND_PCM_FORMAT_S16_LE; break;
  case AV_CODEC_ID_PCM_S16BE: format = SND_PCM_FORMAT_S16_BE; break;
  default: return AVERROR(EINVAL);
  }
  int flags = AUDIO_PLAYBACK | ((ctx->flags & AVFMT_FLAG_NONBLOCK) ? AUDIO_NONBLOCK : 0);
  int ret = AUDIO_init(&state->audio, ctx->filename, (unsigned)codec->sample_rate,
                       codec->channels, 1024, flags, format);
  if (ret >= 0) {
    state->channels = codec->channels;
    avpriv_set_pts_info(stream, 64, 1, codec->sample_rate);
  }
  return ret;
}

static int playback_packet(AVFormatContext *ctx, AVPacket *pkt)
{
  LegacyAlsa *state = ctx->priv_data;
  if (!pkt)
    return 0;
  int stride = state->channels * 2;
  if (pkt->stream_index || !stride || pkt->size < 0 || pkt->size % stride)
    return AVERROR(EINVAL);
  int ret = AUDIO_play(&state->audio, (char *)pkt->data, pkt->size / stride);
  return ret < 0 ? ret : 0;
}

static int playback_trailer(AVFormatContext *ctx)
{
  LegacyAlsa *state = ctx->priv_data;
  int ret = snd_pcm_drain(state->audio.handle);
  AUDIO_close(&state->audio);
  return ret;
}

static int capture_devices(AVFormatContext *ctx, AVDeviceInfoList *list)
{
  (void)ctx;
  return cats_list_alsa(list, 1);
}

static int playback_devices(AVFormatContext *ctx, AVDeviceInfoList *list)
{
  (void)ctx;
  return cats_list_alsa(list, 0);
}

static AVInputFormat alsa_input = {
  .name = "alsa", .long_name = "ALSA PCM capture (CATS)", .flags = AVFMT_NOFILE,
  .priv_class = &capture_class, .priv_data_size = sizeof(LegacyAlsa),
  .read_header = capture_header, .read_packet = capture_packet, .read_close = capture_close,
  .get_device_list = capture_devices
};
static AVOutputFormat alsa_output = {
  .name = "alsa", .long_name = "ALSA PCM playback (CATS)", .flags = AVFMT_NOFILE,
  .audio_codec = AV_CODEC_ID_PCM_S16LE, .priv_data_size = sizeof(LegacyAlsa),
  .write_header = playback_header, .write_packet = playback_packet, .write_trailer = playback_trailer,
  .get_device_list = playback_devices
};

static void register_alsa(void)
{
  av_register_input_format(&alsa_input);
  av_register_output_format(&alsa_output);
}

void avdevice_register_all(void)
{
  static pthread_once_t once = PTHREAD_ONCE_INIT;
  pthread_once(&once, register_alsa);
}

unsigned avdevice_version(void) { return LIBAVDEVICE_VERSION_INT; }
const char *avdevice_configuration(void) { return "cats-codec --enable-alsa"; }
const char *avdevice_license(void) { return "MPL-2.0"; }

int avdevice_app_to_dev_control_message(AVFormatContext *ctx, enum AVAppToDevMessageType type,
                                       void *data, size_t size)
{
  if (!ctx || !ctx->oformat || !ctx->oformat->control_message)
    return AVERROR(ENOSYS);
  return ctx->oformat->control_message(ctx, type, data, size);
}

int avdevice_dev_to_app_control_message(AVFormatContext *ctx, enum AVDevToAppMessageType type,
                                       void *data, size_t size)
{
  if (!ctx || !ctx->control_message_cb)
    return AVERROR(ENOSYS);
  return ctx->control_message_cb(ctx, type, data, size);
}

void avdevice_free_list_devices(AVDeviceInfoList **devices)
{
  if (!devices || !*devices)
    return;
  AVDeviceInfoList *list = *devices;
  for (int i = 0; i < list->nb_devices; i++) {
    AVDeviceInfo *device = list->devices[i];
    av_free(device->device_name);
    av_free(device->device_description);
    av_free(device);
  }
  av_free(list->devices);
  av_freep(devices);
}

int avdevice_list_devices(AVFormatContext *ctx, AVDeviceInfoList **devices)
{
  if (!devices)
    return AVERROR(EINVAL);
  *devices = NULL;
  if (!ctx || (!ctx->iformat && !ctx->oformat))
    return AVERROR(EINVAL);
  int (*list_devices)(AVFormatContext *, AVDeviceInfoList *) =
      ctx->iformat ? ctx->iformat->get_device_list : ctx->oformat->get_device_list;
  if (!list_devices)
    return AVERROR(ENOSYS);
  AVDeviceInfoList *list = av_mallocz(sizeof *list);
  if (!list)
    return AVERROR(ENOMEM);
  list->default_device = -1;
  int ret = list_devices(ctx, list);
  if (ret < 0) {
    avdevice_free_list_devices(&list);
    return ret;
  }
  *devices = list;
  return list->nb_devices;
}

#else

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "libavdevice/avdevice.h"
#include "libavutil/dict.h"

#if CATS_WITH_ALSA
void cats_register_device_formats(const AVInputFormat *input, const AVOutputFormat *output);

#define SLIBS_ALSA_AVDEVICE
#include <alsa.h>
#undef SLIBS_ALSA_AVDEVICE

typedef struct AlsaPcm {
  AUDIO audio;
  unsigned channels;
  int64_t pts;
} AlsaPcm;

static int option_number(AVDictionary **options, const char *key, unsigned fallback,
                         unsigned max, unsigned *value)
{
  AVDictionaryEntry *entry = options ? av_dict_get(*options, key, NULL, 0) : NULL;
  char *end;
  unsigned long number;
  *value = fallback;
  if (!entry)
    return 0;
  errno = 0;
  number = strtoul(entry->value, &end, 10);
  if (errno || end == entry->value || *end || number < 1 || number > max)
    return AVERROR(EINVAL);
  *value = (unsigned)number;
  return 0;
}

static void alsa_close(AVFormatContext *ctx)
{
  AlsaPcm *state = ctx->priv_data;
  if (state) {
    AUDIO_close(&state->audio);
    av_freep(&ctx->priv_data);
  }
}

static int alsa_open(AVFormatContext *ctx, snd_pcm_stream_t direction, int rate, int channels,
                     snd_pcm_format_t format)
{
  AlsaPcm *state;
  int ret;
  if (ctx->priv_data || ctx->pb || rate <= 0 || channels <= 0 || channels > 64)
    return AVERROR(EINVAL);
  state = av_mallocz(sizeof *state);
  if (!state)
    return AVERROR(ENOMEM);
  ctx->priv_data = state;
  int flags = (direction == SND_PCM_STREAM_PLAYBACK ? AUDIO_PLAYBACK : AUDIO_CAPTURE) |
              ((ctx->flags & AVFMT_FLAG_NONBLOCK) ? AUDIO_NONBLOCK : 0);
  ret = AUDIO_init(&state->audio, ctx->url, (unsigned)rate, channels, 1024, flags, format);
  if (ret < 0) {
    alsa_close(ctx);
    return ret;
  }
  state->channels = (unsigned)channels;
  return 0;
}

static int alsa_capture_header(AVFormatContext *ctx, AVDictionary **options)
{
  unsigned rate, channels;
  int ret;
  AVStream *stream;
  if (option_number(options, "sample_rate", 48000, INT_MAX, &rate) < 0 ||
      option_number(options, "channels", 2, 64, &channels) < 0)
    return AVERROR(EINVAL);
  ret = alsa_open(ctx, SND_PCM_STREAM_CAPTURE, (int)rate, (int)channels, SND_PCM_FORMAT_S16_LE);
  if (ret < 0)
    return ret;
  stream = avformat_new_stream(ctx, NULL);
  if (!stream)
    return AVERROR(ENOMEM);
  stream->codecpar->codec_type = AVMEDIA_TYPE_AUDIO;
  stream->codecpar->codec_id = AV_CODEC_ID_PCM_S16LE;
  stream->codecpar->format = AV_SAMPLE_FMT_S16;
  stream->codecpar->channels = (int)channels;
  stream->codecpar->sample_rate = (int)rate;
  stream->codecpar->bit_rate = (int64_t)rate * channels * 16;
  stream->time_base = av_make_q(1, (int)rate);
  if (options) {
    av_dict_set(options, "sample_rate", NULL, 0);
    av_dict_set(options, "channels", NULL, 0);
  }
  return 0;
}

static int alsa_capture_packet(AVFormatContext *ctx, AVPacket *pkt)
{
  AlsaPcm *state = ctx->priv_data;
  int max_frames = (int)state->audio.frames;
  int stride = (int)state->channels * 2;
  int ret;
  int frames;
  if (state->pts > INT64_MAX - max_frames)
    return AVERROR(EOVERFLOW);
  ret = av_new_packet(pkt, max_frames * stride);
  if (ret < 0)
    return ret;
  frames = AUDIO_frame(&state->audio);
  if (frames < 0) {
    av_packet_unref(pkt);
    return frames;
  }
  pkt->size = frames * stride;
  memcpy(pkt->data, state->audio.buffer, (size_t)pkt->size);
  pkt->stream_index = 0;
  pkt->pts = pkt->dts = state->pts;
  pkt->duration = frames;
  pkt->flags = AV_PKT_FLAG_KEY | AV_PKT_FLAG_CATS_RAW_PCM;
  state->pts += frames;
  memset(pkt->data + pkt->size, 0, 64);
  return 0;
}

static int alsa_playback_header(AVFormatContext *ctx, AVDictionary **options)
{
  AVStream *stream;
  AVCodecParameters *par;
  snd_pcm_format_t format;
  int ret;
  (void)options;
  if (ctx->nb_streams != 1)
    return AVERROR(EINVAL);
  stream = ctx->streams[0];
  par = stream->codecpar;
  if (par->codec_type != AVMEDIA_TYPE_AUDIO)
    return AVERROR(EINVAL);
  switch (par->codec_id) {
  case AV_CODEC_ID_PCM_S16LE: format = SND_PCM_FORMAT_S16_LE; break;
  case AV_CODEC_ID_PCM_S16BE: format = SND_PCM_FORMAT_S16_BE; break;
  default: return AVERROR(EINVAL);
  }
  ret = alsa_open(ctx, SND_PCM_STREAM_PLAYBACK, par->sample_rate, par->channels, format);
  if (ret >= 0)
    stream->time_base = av_make_q(1, par->sample_rate);
  return ret;
}

static int alsa_playback_packet(AVFormatContext *ctx, AVPacket *pkt)
{
  AlsaPcm *state = ctx->priv_data;
  if (!pkt)
    return 0;
  int stride = state->channels * 2;
  if (pkt->stream_index || !stride || pkt->size < 0 || pkt->size % stride)
    return AVERROR(EINVAL);
  int ret = AUDIO_play(&state->audio, (char *)pkt->data, pkt->size / stride);
  return ret < 0 ? ret : 0;
}

static int alsa_playback_trailer(AVFormatContext *ctx)
{
  AlsaPcm *state = ctx->priv_data;
  int ret = snd_pcm_drain(state->audio.handle);
  alsa_close(ctx);
  return ret;
}

static const AVInputFormat alsa_input = {
  .name = "alsa",
  .long_name = "ALSA PCM capture",
  .flags = AVFMT_NOFILE,
  .read_header = alsa_capture_header,
  .read_packet = alsa_capture_packet,
  .close = alsa_close
};

static const AVOutputFormat alsa_output = {
  .name = "alsa",
  .long_name = "ALSA PCM playback",
  .audio_codec = AV_CODEC_ID_PCM_S16LE,
  .flags = AVFMT_NOFILE,
  .write_header = alsa_playback_header,
  .write_packet = alsa_playback_packet,
  .write_trailer = alsa_playback_trailer,
  .close = alsa_close
};

static int list_alsa(AVDeviceInfoList **devices, int capture)
{
  AVDeviceInfoList *list = av_mallocz(sizeof *list);
  if (!list)
    return AVERROR(ENOMEM);
  list->default_device = -1;
  int ret = cats_list_alsa(list, capture);
  if (ret < 0) {
    avdevice_free_list_devices(&list);
    return ret;
  }
  *devices = list;
  return list->nb_devices;
}
#endif

unsigned avdevice_version(void)
{
  return LIBAVDEVICE_VERSION_INT;
}

const char *avdevice_configuration(void)
{
#if CATS_WITH_ALSA
  return "cats-codec --enable-alsa";
#else
  return "cats-codec --disable-alsa";
#endif
}

const char *avdevice_license(void)
{
  return "MPL-2.0";
}

void avdevice_register_all(void)
{
#if CATS_WITH_ALSA
  cats_register_device_formats(&alsa_input, &alsa_output);
#endif
}

const AVInputFormat *av_input_audio_device_next(const AVInputFormat *current)
{
#if CATS_WITH_ALSA
  if (!current)
    return &alsa_input;
#endif
  (void)current;
  return NULL;
}

const AVOutputFormat *av_output_audio_device_next(const AVOutputFormat *current)
{
#if CATS_WITH_ALSA
  if (!current)
    return &alsa_output;
#endif
  (void)current;
  return NULL;
}

int avdevice_list_input_sources(const AVInputFormat *device, const char *name,
                                AVDictionary *options, AVDeviceInfoList **devices)
{
  (void)options;
  if (!devices)
    return AVERROR(EINVAL);
  *devices = NULL;
#if CATS_WITH_ALSA
  if (device == &alsa_input || (!device && name && !strcmp(name, "alsa")))
    return list_alsa(devices, 1);
#endif
  (void)device;
  (void)name;
  return AVERROR(ENOSYS);
}

int avdevice_list_output_sinks(const AVOutputFormat *device, const char *name,
                               AVDictionary *options, AVDeviceInfoList **devices)
{
  (void)options;
  if (!devices)
    return AVERROR(EINVAL);
  *devices = NULL;
#if CATS_WITH_ALSA
  if (device == &alsa_output || (!device && name && !strcmp(name, "alsa")))
    return list_alsa(devices, 0);
#endif
  (void)device;
  (void)name;
  return AVERROR(ENOSYS);
}

int avdevice_list_devices(AVFormatContext *ctx, AVDeviceInfoList **devices)
{
  if (!ctx || !devices)
    return AVERROR(EINVAL);
  *devices = NULL;
  if (ctx->iformat)
    return avdevice_list_input_sources(ctx->iformat, NULL, NULL, devices);
  if (ctx->oformat)
    return avdevice_list_output_sinks(ctx->oformat, NULL, NULL, devices);
  return AVERROR(EINVAL);
}

void avdevice_free_list_devices(AVDeviceInfoList **devices)
{
  if (devices && *devices) {
    AVDeviceInfoList *list = *devices;
    for (int i = 0; i < list->nb_devices; i++) {
      AVDeviceInfo *item = list->devices[i];
      av_free(item->device_name);
      av_free(item->device_description);
      av_free(item);
    }
    av_free(list->devices);
    av_freep(devices);
  }
}

#endif
