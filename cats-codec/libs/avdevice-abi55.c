/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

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
