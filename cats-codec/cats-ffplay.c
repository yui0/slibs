/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats-ffplay: local playback using CATS decoders and SDL2.
 *
 * Basic usage:
 *   cats-ffplay -autoexit input.y4m
 *   cats-ffplay -nodisp -autoexit input.flac
 */

#include <SDL.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "libcats/codec.h"
#include "libavformat/avformat.h"

typedef enum { MEDIA_image, MEDIA_audio, MEDIA_video } MediaKind;
typedef union {
  cats_image image;
  cats_audio audio;
  cats_video video;
} Media;

typedef struct {
  const char *name;
  MediaKind kind;
  int (*decode)(const uint8_t *, size_t, Media *);
} Decoder;

#define CATS_CODEC(name, header, media, decoder, encoder) \
  static int decode_##name(const uint8_t *data, size_t size, Media *out) \
  { return cats_shared_##name##_decode(data, size, &out->media); }
#include "libcats/codecs.def"
#undef CATS_CODEC

#define CATS_CODEC(name, header, media, decoder, encoder) {#name, MEDIA_##media, decode_##name},
static const Decoder decoders[] = {
#include "libcats/codecs.def"
};
#undef CATS_CODEC

typedef struct {
  const char *input, *title;
  double start, duration;
  int no_display, no_audio, no_video, auto_exit, fullscreen, width, height, volume, loops, quiet;
} Options;

typedef struct {
  AVStream *stream;
  AVCodecContext *codec;
  AVFrame *frame;
  AVPacket *packet;
  int64_t packet_duration;
  int input_eof, eof, ready;
} MovieTrack;

typedef struct {
  AVFormatContext *input;
  MovieTrack audio, video;
  AVFrame *shown;
  double origin;
  int independent_tracks, priming;
  int16_t wave[4096];
  size_t wave_samples;
} Movie;

typedef struct {
  SDL_Window *window;
  SDL_Renderer *renderer;
  SDL_Texture *texture;
  SDL_AudioDeviceID audio_device;
  cats_audio audio;
  cats_video video;
  cats_image image;
  Movie movie;
  size_t queued_until, audio_end, presented;
  double position, start, end;
  uint64_t tick;
  int paused, quit, fullscreen;
} Player;

static int option_number(const char *text, int minimum, int maximum, int *number)
{
  char *end;
  errno = 0;
  long value = strtol(text, &end, 10);
  if (end == text || *end || errno || value < minimum || value > maximum) {
    return -1;
  }
  *number = (int)value;
  return 0;
}

static int option_time(const char *text, double *time)
{
  double value = 0;
  for (int field = 0; field < 3; ++field) {
    char *end;
    errno = 0;
    double part = strtod(text, &end);
    if (end == text || errno || !isfinite(part) || part < 0 || (field && part >= 60)) {
      return -1;
    }
    value = value * 60 + part;
    if (!isfinite(value)) {
      return -1;
    }
    if (!*end) {
      *time = value;
      return 0;
    }
    if (*end != ':' || floor(part) != part) {
      return -1;
    }
    text = end + 1;
  }
  return -1;
}

static int parse_options(int argc, char **argv, Options *opt)
{
  for (int i = 1; i < argc; ++i) {
    const char *arg = argv[i];
    const char *next = i + 1 < argc ? argv[i + 1] : NULL;
    if (!strcmp(arg, "-version")) {
      puts("cats-ffplay 0.1 (cats-codec)");
      return 1;
    }
    if (!strcmp(arg, "-h") || !strcmp(arg, "-help") || !strcmp(arg, "--help")) {
      puts("usage: ffplay [-autoexit] [-nodisp] [-an|-vn] [-ss time] [-t time]\n"
           "              [-loop n] [-volume 0-100] [-x width] [-y height] [-fs] [-window_title title] file\n"
           "Keys: Space or P toggles pause, arrows seek, F toggles fullscreen, Q or Esc exits.");
      return 1;
    }
    if (!strcmp(arg, "-nodisp")) {
      opt->no_display = 1;
    } else if (!strcmp(arg, "-autoexit")) {
      opt->auto_exit = 1;
    } else if (!strcmp(arg, "-an")) {
      opt->no_audio = 1;
    } else if (!strcmp(arg, "-vn")) {
      opt->no_video = 1;
    } else if (!strcmp(arg, "-fs")) {
      opt->fullscreen = 1;
    } else if (!strcmp(arg, "-hide_banner") || !strcmp(arg, "-nostats")) {
      continue;
    } else if (next && (!strcmp(arg, "-v") || !strcmp(arg, "-loglevel"))) {
      opt->quiet = !strcmp(next, "quiet") || !strcmp(next, "error") || !strcmp(next, "warning") || !strcmp(next, "fatal");
      ++i;
    } else if (next && !strcmp(arg, "-window_title")) {
      opt->title = next;
      ++i;
    } else if (next && ((!strcmp(arg, "-ss") && !option_time(next, &opt->start)) ||
                        (!strcmp(arg, "-t") && !option_time(next, &opt->duration)) ||
                        (!strcmp(arg, "-loop") && !option_number(next, 0, INT_MAX, &opt->loops)) ||
                        (!strcmp(arg, "-volume") && !option_number(next, 0, 100, &opt->volume)) ||
                        (!strcmp(arg, "-x") && !option_number(next, 1, INT_MAX, &opt->width)) ||
                        (!strcmp(arg, "-y") && !option_number(next, 1, INT_MAX, &opt->height)))) {
      ++i;
    } else if (next && !opt->input && !strcmp(arg, "-i")) {
      opt->input = next;
      ++i;
    } else if (!opt->input && (arg[0] != '-' || !strcmp(arg, "-"))) {
      opt->input = arg;
    } else {
      fprintf(stderr, "ffplay: unsupported option or invalid argument: %s\n", arg);
      return -1;
    }
  }
  if (!opt->input) {
    fputs("ffplay: an input file is required\n", stderr);
    return -1;
  }
  return 0;
}

static uint8_t *read_input(const char *path, size_t *size)
{
  FILE *input = !strcmp(path, "-") ? stdin : fopen(path, "rb");
  if (!input) {
    return NULL;
  }
  uint8_t *data = NULL;
  size_t used = 0, capacity = 0;
  while (!feof(input)) {
    unsigned char buffer[32768];
    size_t count = fread(buffer, 1, sizeof(buffer), input);
    if (ferror(input) || count > SIZE_MAX - used) {
      free(data);
      data = NULL;
      break;
    }
    if (used + count > capacity) {
      size_t next = capacity <= SIZE_MAX / 2 ? capacity * 2 : SIZE_MAX;
      if (next < used + count) {
        next = used + count;
      }
      uint8_t *larger = realloc(data, next);
      if (!larger) {
        free(data);
        data = NULL;
        break;
      }
      data = larger;
      capacity = next;
    }
    if (count) {
      memcpy(data + used, buffer, count);
      used += count;
    }
  }
  if (input != stdin) {
    fclose(input);
  }
  *size = used;
  return data;
}

static int decode(MediaKind kind, const uint8_t *data, size_t size, const char *name, Media *out)
{
  const char *extension = strrchr(name, '.');
  for (size_t i = 0; i < sizeof(decoders) / sizeof(*decoders); ++i) {
    const Decoder *decoder = &decoders[i];
    if (decoder->kind != kind || !strcmp(decoder->name, "aac_m4a") || !strcmp(decoder->name, "h264_mp4") ||
        (!strcmp(decoder->name, "tga") && (!extension || strcasecmp(extension, ".tga")))) {
      continue;
    }
    Media media = {0};
    if (decoder->decode(data, size, &media) == CATS_OK) {
      *out = media;
      return 0;
    }
    switch (kind) {
    case MEDIA_audio:
      cats_audio_free(&media.audio);
      break;
    case MEDIA_video:
      cats_video_free(&media.video);
      break;
    case MEDIA_image:
      cats_image_free(&media.image);
      break;
    }
  }
  return -1;
}

static void close_movie_track(MovieTrack *track)
{
  av_frame_free(&track->frame);
  av_packet_free(&track->packet);
  avcodec_free_context(&track->codec);
}

static void close_movie(Movie *movie)
{
  close_movie_track(&movie->video);
  close_movie_track(&movie->audio);
  av_frame_free(&movie->shown);
  avformat_close_input(&movie->input);
}

static int playback_error(const char *where, int error)
{
  char message[AV_ERROR_MAX_STRING_SIZE];
  av_strerror(error, message, sizeof message);
  return SDL_SetError("%s: %s", where, message);
}

static int open_movie_track(Movie *movie, MovieTrack *track, enum AVMediaType type)
{
  const AVCodec *decoder;
  int index = av_find_best_stream(movie->input, type, -1, -1, &decoder, 0);
  if (index < 0)
    return 0;
  track->stream = movie->input->streams[index];
  if (movie->independent_tracks && !track->stream->nb_frames)
    return 0;
  track->codec = avcodec_alloc_context3(decoder);
  track->frame = av_frame_alloc();
  track->packet = av_packet_alloc();
  if (!track->codec || !track->frame || !track->packet)
    return AVERROR(ENOMEM);
  int ret = avcodec_parameters_to_context(track->codec, track->stream->codecpar);
  return ret < 0 ? ret : avcodec_open2(track->codec, decoder, NULL);
}

static int try_movie(Player *p, const Options *opt)
{
  struct stat info;
  if (!strcmp(opt->input, "-") || stat(opt->input, &info) || !S_ISREG(info.st_mode))
    return 0;
  Movie *movie = &p->movie;
  int ret = avformat_open_input(&movie->input, opt->input, av_find_input_format("wav"), NULL);
  if (ret == AVERROR_DEMUXER_NOT_FOUND) {
    ret = avformat_open_input(&movie->input, opt->input, av_find_input_format("mp4"), NULL);
    movie->independent_tracks = !ret;
  }
  if (ret == AVERROR_DEMUXER_NOT_FOUND || ret == AVERROR_PATCHWELCOME)
    return 0;
  if (ret < 0)
    return playback_error("open media stream", ret);
  if (!opt->no_audio && (ret = open_movie_track(movie, &movie->audio, AVMEDIA_TYPE_AUDIO)) < 0)
    return playback_error("open audio decoder", ret);
  if (!opt->no_video && !opt->no_display &&
      (ret = open_movie_track(movie, &movie->video, AVMEDIA_TYPE_VIDEO)) < 0)
    return playback_error("open video decoder", ret);
  if (!movie->audio.codec && !movie->video.codec)
    return SDL_SetError("input has no selected playable tracks");
  if (movie->audio.codec) {
    p->audio.sample_rate = (unsigned)movie->audio.codec->sample_rate;
    p->audio.channels = (unsigned)movie->audio.codec->channels;
    p->audio.bits = 16;
  }
  if (movie->video.codec) {
    if (movie->video.codec->width <= 0 || movie->video.codec->height <= 0)
      return SDL_SetError("invalid MP4 picture dimensions");
    movie->shown = av_frame_alloc();
    if (!movie->shown)
      return SDL_OutOfMemory();
  }
  movie->origin = (double)movie->input->start_time / AV_TIME_BASE;
  return 1;
}

static double track_end(const Movie *movie, const MovieTrack *track)
{
  if (!track->codec)
    return 0;
  const AVStream *s = track->stream;
  return ((double)s->start_time + s->duration) * av_q2d(s->time_base) - movie->origin;
}

static int load_media(Player *player, const Options *opt)
{
  int movie = try_movie(player, opt);
  if (movie)
    return movie > 0 ? 0 : -1;
  size_t size;
  uint8_t *input = read_input(opt->input, &size);
  if (!input) {
    fprintf(stderr, "ffplay: cannot read %s\n", opt->input);
    return -1;
  }
  Media decoded;
  if (!opt->no_audio && !decode(MEDIA_audio, input, size, opt->input, &decoded)) {
    player->audio = decoded.audio;
  }
  if (!opt->no_video && !opt->no_display) {
    if (!decode(MEDIA_video, input, size, opt->input, &decoded)) {
      player->video = decoded.video;
    } else if (!decode(MEDIA_image, input, size, opt->input, &decoded)) {
      player->image = decoded.image;
    }
  }
  free(input);
  if (!player->audio.pcm && !player->video.rgba && !player->image.rgba) {
    fprintf(stderr, "ffplay: no supported media stream in %s\n", opt->input);
    return -1;
  }
  return 0;
}

static double video_fps(const Player *player)
{
  return player->video.fps_num && player->video.fps_den ?
         (double)player->video.fps_num / player->video.fps_den : 25;
}

static int open_window(Player *p, const Options *opt, unsigned width, unsigned height)
{
  double scale = fmin(1.0, fmin(960.0 / width, 540.0 / height));
  double w = opt->width ? opt->width : opt->height ? (double)width / height * opt->height : width * scale;
  double h = opt->height ? opt->height : opt->width ? (double)height / width * opt->width : height * scale;
  if (w > INT_MAX || h > INT_MAX || width > INT_MAX / 4 || height > INT_MAX) {
    return SDL_SetError("picture dimensions are too large");
  }
  p->fullscreen = opt->fullscreen;
  unsigned flags = SDL_WINDOW_RESIZABLE | (p->fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
  p->window = SDL_CreateWindow(opt->title ? opt->title : opt->input, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               (int)fmax(w, 1), (int)fmax(h, 1), flags);
  if (!p->window) {
    return -1;
  }
  p->renderer = SDL_CreateRenderer(p->window, -1, SDL_RENDERER_ACCELERATED);
  if (!p->renderer) {
    p->renderer = SDL_CreateRenderer(p->window, -1, SDL_RENDERER_SOFTWARE);
  }
  if (!p->renderer || SDL_RenderSetLogicalSize(p->renderer, (int)width, (int)height)) {
    return -1;
  }
  if (p->movie.video.codec || p->video.rgba || p->image.rgba) {
    p->texture = SDL_CreateTexture(p->renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, (int)width, (int)height);
    if (!p->texture) {
      return -1;
    }
  }
  return 0;
}

static int open_audio(Player *p)
{
  if (!p->audio.sample_rate || p->audio.sample_rate > INT_MAX || !p->audio.channels || p->audio.channels > 8 ||
      !p->audio.bits || p->audio.bits > 32) {
    return SDL_SetError("invalid or unsupported PCM format");
  }
  SDL_AudioSpec audio = {0};
  audio.freq = (int)p->audio.sample_rate;
  audio.format = AUDIO_S16SYS;
  audio.channels = (Uint8)p->audio.channels;
  audio.samples = 1024;
  p->audio_device = SDL_OpenAudioDevice(NULL, 0, &audio, NULL, 0);
  return p->audio_device ? 0 : -1;
}

static size_t audio_frame(const cats_audio *audio, double position)
{
  double frame = position * audio->sample_rate;
  return frame < (double)audio->frames ? (size_t)frame : audio->frames;
}

static size_t pending_audio(const Player *p)
{
  return SDL_GetQueuedAudioSize(p->audio_device) / (p->audio.channels * sizeof(int16_t));
}

/* Each track advances independently. The caller owns one pending frame per
 * track; the AVC decoder keeps its own bounded GOP of reordered pictures. */
static int next_movie_frame(Movie *movie, MovieTrack *track, unsigned *budget)
{
  if (track->ready || track->eof)
    return track->ready;
  while (*budget) {
    --*budget;
    int ret = avcodec_receive_frame(track->codec, track->frame);
    if (!ret) {
      track->ready = 1;
      return 1;
    }
    if (ret == AVERROR_EOF) {
      track->eof = 1;
      return 0;
    }
    if (ret != AVERROR(EAGAIN))
      return playback_error("receive frame", ret);
    if (!track->packet->data && !track->input_eof) {
      ret = movie->independent_tracks
          ? cats_avformat_read_track(movie->input, track->stream->index, track->packet)
          : av_read_frame(movie->input, track->packet);
      if (ret == AVERROR(EAGAIN))
        return 0;
      if (ret == AVERROR_EOF)
        track->input_eof = 1;
      else if (ret < 0)
        return playback_error("read packet", ret);
    }
    ret = avcodec_send_packet(track->codec, track->input_eof ? NULL : track->packet);
    if (ret == AVERROR(EAGAIN))
      continue;
    if (ret < 0 && ret != AVERROR_EOF)
      return playback_error("decode packet", ret);
    if (!track->input_eof)
      track->packet_duration = track->packet->duration;
    av_packet_unref(track->packet);
  }
  return 0;
}

static double movie_time(const Movie *movie, const MovieTrack *track)
{
  return (double)track->frame->pts * av_q2d(track->stream->time_base) - movie->origin;
}

static int64_t timestamp_floor(double value)
{
  if (value <= (double)INT64_MIN)
    return INT64_MIN + 1;
  if (value >= (double)INT64_MAX)
    return INT64_MAX;
  return (int64_t)floor(value);
}

static int seek_movie_track(Movie *movie, MovieTrack *track, double position, int preroll)
{
  if (!track->codec)
    return 0;
  double timestamp = (movie->origin + position) / av_q2d(track->stream->time_base);
  if (preroll && movie->independent_tracks)
    timestamp -= 2048.0 / track->codec->sample_rate / av_q2d(track->stream->time_base);
  int64_t target = timestamp_floor(timestamp);
  int ret;
  if (movie->independent_tracks) {
    ret = cats_avformat_seek_track(movie->input, track->stream->index, target, AVSEEK_FLAG_BACKWARD);
    if (ret == AVERROR(EINVAL))
      ret = cats_avformat_seek_track(movie->input, track->stream->index, target, 0);
  } else {
    ret = av_seek_frame(movie->input, track->stream->index, target, 0);
  }
  if (ret < 0)
    return playback_error("seek track", ret);
  avcodec_flush_buffers(track->codec);
  av_frame_unref(track->frame);
  av_packet_unref(track->packet);
  track->input_eof = track->eof = track->ready = 0;
  return 0;
}

static int fill_movie_audio(Player *p, int volume)
{
  MovieTrack *track = &p->movie.audio;
  const size_t channels = p->audio.channels;
  const unsigned rate = p->audio.sample_rate;
  int16_t samples[4096];
  unsigned budget = 64;
  size_t queued = pending_audio(p);
  const size_t target = rate / 8 + 1;
  double track_start = (double)track->stream->start_time * av_q2d(track->stream->time_base);
  int64_t audible_start = timestamp_floor((track_start - p->movie.origin) * rate + 0.5);
  while (budget && queued < target && p->queued_until < p->audio_end) {
    int ret = next_movie_frame(&p->movie, track, &budget);
    if (ret < 0)
      return ret;
    if (!ret) {
      if (track->eof)
        p->audio_end = p->queued_until;
      break;
    }
    AVFrame *frame = track->frame;
    if (frame->pts == AV_NOPTS_VALUE || !frame->data[0] || frame->format != AV_SAMPLE_FMT_S16 ||
        frame->channels != (int)channels || frame->sample_rate != (int)rate ||
        frame->nb_samples <= 0 || (size_t)frame->nb_samples > INT_MAX / channels / sizeof(int16_t) ||
        frame->linesize[0] < (int)((size_t)frame->nb_samples * channels * sizeof(int16_t)))
      return SDL_SetError("invalid audio frame");
    int64_t valid = av_rescale_q(track->packet_duration, track->stream->time_base, av_make_q(1, (int)rate));
    if (valid > frame->nb_samples)
      valid = frame->nb_samples;
    if (valid <= 0) {
      track->ready = 0;
      continue;
    }
    int64_t first = timestamp_floor(movie_time(&p->movie, track) * rate + 0.5);
    int64_t cursor = (int64_t)p->queued_until;
    size_t count = target - queued;
    if (count > sizeof(samples) / sizeof(*samples) / channels)
      count = sizeof(samples) / sizeof(*samples) / channels;
    if (count > p->audio_end - p->queued_until)
      count = p->audio_end - p->queued_until;
    int64_t visible = first > audible_start ? first : audible_start;
    if (visible > cursor) {
      uint64_t gap = (uint64_t)visible - (uint64_t)cursor;
      if (count > gap)
        count = (size_t)gap;
      memset(samples, 0, count * channels * sizeof(*samples));
    } else {
      uint64_t offset = (uint64_t)cursor - (uint64_t)first;
      if (offset >= (uint64_t)valid) {
        track->ready = 0;
        continue;
      }
      size_t remaining = (size_t)valid - (size_t)offset;
      const int16_t *pcm = (const int16_t *)frame->data[0] + (size_t)offset * channels;
      if (count > remaining)
        count = remaining;
      for (size_t i = 0; i < count * channels; i++)
        samples[i] = (int16_t)((int)pcm[i] * volume / 100);
      if (count == remaining)
        track->ready = 0;
    }
    if (SDL_QueueAudio(p->audio_device, samples, (Uint32)(count * channels * sizeof(*samples))))
      return -1;
    p->movie.wave_samples = count;
    for (size_t i = 0; i < count; i++)
      p->movie.wave[i] = samples[i * channels];
    p->queued_until += count;
    queued += count;
  }
  return 0;
}

static int update_movie_picture(Player *p)
{
  Movie *movie = &p->movie;
  MovieTrack *track = &movie->video;
  if (!track->codec)
    return 0;
  unsigned budget = 128;
  while (budget) {
    int ret = next_movie_frame(movie, track, &budget);
    if (ret <= 0)
      return ret;
    AVFrame *frame = track->frame;
    if (frame->pts == AV_NOPTS_VALUE || frame->format != AV_PIX_FMT_RGBA ||
        frame->width <= 0 || frame->height <= 0 || frame->width > INT_MAX / 4 ||
        frame->linesize[0] < frame->width * 4)
      return SDL_SetError("invalid MP4 picture frame");
    if (frame->pts < track->stream->start_time) {
      track->ready = 0;
      continue;
    }
    if (movie_time(movie, track) > fmin(p->position, p->end))
      return 0;
    av_frame_unref(movie->shown);
    track->frame = movie->shown;
    movie->shown = frame;
    track->ready = 0;
    p->presented = SIZE_MAX;
  }
  return 0;
}

static int seek_player(Player *p, double position)
{
  p->position = fmin(fmax(position, p->start), p->end);
  p->presented = SIZE_MAX;
  p->tick = SDL_GetPerformanceCounter();
  if (p->audio_device) {
    SDL_ClearQueuedAudio(p->audio_device);
    p->queued_until = audio_frame(&p->audio, p->position);
    p->audio_end = audio_frame(&p->audio, p->end);
  }
  if (p->movie.input) {
    Movie *movie = &p->movie;
    if (p->audio_device)
      SDL_PauseAudioDevice(p->audio_device, 1);
    movie->wave_samples = 0;
    if (movie->shown)
      av_frame_unref(movie->shown);
    if (seek_movie_track(movie, &movie->audio, p->position, 1) ||
        seek_movie_track(movie, &movie->video, p->position, 0))
      return -1;
    movie->priming = 1;
  }
  return 0;
}

static int fill_audio(Player *p, int volume)
{
  if (p->movie.input)
    return fill_movie_audio(p, volume);
  const cats_audio *audio = &p->audio;
  int16_t samples[4096];
  const size_t buffer_frames = sizeof(samples) / sizeof(*samples) / audio->channels;
  const size_t target = audio->sample_rate / 8 + 1;
  size_t queued = pending_audio(p);
  const double scale = ldexp((double)volume / 100, 16 - (int)audio->bits);
  while (queued < target && p->queued_until < p->audio_end) {
    size_t count = target - queued;
    if (count > buffer_frames) {
      count = buffer_frames;
    }
    if (count > p->audio_end - p->queued_until) {
      count = p->audio_end - p->queued_until;
    }
    const int32_t *source = audio->pcm + p->queued_until * audio->channels;
    for (size_t i = 0; i < count * audio->channels; ++i) {
      samples[i] = (int16_t)fmax(-32768.0, fmin(32767.0, source[i] * scale));
    }
    if (SDL_QueueAudio(p->audio_device, samples, (Uint32)(count * audio->channels * sizeof(*samples)))) {
      return -1;
    }
    p->queued_until += count;
    queued += count;
  }
  return 0;
}

static void advance_clock(Player *p)
{
  uint64_t now = SDL_GetPerformanceCounter();
  if (p->paused) {
    p->tick = now;
    return;
  }
  size_t queued = p->audio_device ? pending_audio(p) : 0;
  if (queued) {
    double played = (double)(p->queued_until - queued) / p->audio.sample_rate;
    p->position = fmax(p->position, played);
  } else {
    p->position += (double)(now - p->tick) / SDL_GetPerformanceFrequency();
  }
  p->tick = now;
}

static int draw_waveform(Player *p, unsigned width, unsigned height)
{
  size_t frame = audio_frame(&p->audio, p->position);
  if (frame == p->presented) {
    return 0;
  }
  p->presented = frame;
  if (SDL_SetRenderDrawColor(p->renderer, 0, 0, 0, 255) || SDL_RenderClear(p->renderer) ||
      SDL_SetRenderDrawColor(p->renderer, 105, 223, 184, 255)) {
    return -1;
  }
  size_t span = p->audio.sample_rate / 40;
  size_t first = frame > span / 2 ? frame - span / 2 : 0;
  double scale = ldexp((double)height * 0.45, 1 - (int)p->audio.bits);
  int previous = (int)(height / 2);
  for (unsigned x = 0; x < width; ++x) {
    size_t sample = first + (size_t)x * span / width;
    double value = 0;
    if (p->movie.input) {
      if (p->movie.wave_samples)
        value = p->movie.wave[(size_t)x * p->movie.wave_samples / width] * scale;
    } else if (sample < p->audio.frames)
      value = (double)p->audio.pcm[sample * p->audio.channels] * scale;
    int y = (int)(height / 2 - fmax(-(double)height / 2, fmin((double)height / 2, value)));
    if (x && SDL_RenderDrawLine(p->renderer, (int)x - 1, previous, (int)x, y)) {
      return -1;
    }
    previous = y;
  }
  SDL_RenderPresent(p->renderer);
  return 0;
}

static int present(Player *p, unsigned width, unsigned height)
{
  if (!p->renderer) {
    return 0;
  }
  if (!p->texture) {
    return draw_waveform(p, width, height);
  }
  size_t frame = 0;
  int pitch = (int)(width * 4);
  const uint8_t *pixels = p->image.rgba;
  if (p->movie.input) {
    AVFrame *shown = p->movie.shown;
    if (!shown || !shown->data[0])
      return 0;
    if (p->presented == frame)
      return 0;
    int texture_width, texture_height;
    if (SDL_QueryTexture(p->texture, NULL, NULL, &texture_width, &texture_height))
      return -1;
    if (shown->width != texture_width || shown->height != texture_height) {
      SDL_Texture *texture = SDL_CreateTexture(p->renderer, SDL_PIXELFORMAT_RGBA32,
                                                SDL_TEXTUREACCESS_STREAMING, shown->width, shown->height);
      if (!texture)
        return -1;
      if (SDL_RenderSetLogicalSize(p->renderer, shown->width, shown->height)) {
        SDL_DestroyTexture(texture);
        return -1;
      }
      SDL_DestroyTexture(p->texture);
      p->texture = texture;
    }
    pixels = shown->data[0];
    pitch = shown->linesize[0];
  } else if (p->video.rgba) {
    double index = p->position * video_fps(p);
    frame = index < p->video.frames ? (size_t)index : p->video.frames - 1;
    pixels = p->video.rgba + frame * (size_t)width * height * 4;
  }
  if (frame == p->presented) {
    return 0;
  }
  p->presented = frame;
  if (SDL_UpdateTexture(p->texture, NULL, pixels, pitch) ||
      SDL_RenderClear(p->renderer) || SDL_RenderCopy(p->renderer, p->texture, NULL, NULL)) {
    return -1;
  }
  SDL_RenderPresent(p->renderer);
  return 0;
}

static int handle_events(Player *p)
{
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    if (event.type == SDL_QUIT) {
      p->quit = 1;
    } else if (event.type == SDL_WINDOWEVENT &&
               (event.window.event == SDL_WINDOWEVENT_EXPOSED || event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)) {
      p->presented = SIZE_MAX;
    } else if (event.type == SDL_KEYDOWN && !event.key.repeat) {
      switch (event.key.keysym.sym) {
      case SDLK_ESCAPE:
      case SDLK_q:
        p->quit = 1;
        break;
      case SDLK_SPACE:
      case SDLK_p:
        p->paused = !p->paused;
        if (p->audio_device) {
          SDL_PauseAudioDevice(p->audio_device, p->paused || p->movie.priming);
        }
        p->tick = SDL_GetPerformanceCounter();
        break;
      case SDLK_LEFT:
        if (seek_player(p, p->position - 10))
          return -1;
        break;
      case SDLK_RIGHT:
        if (seek_player(p, p->position + 10))
          return -1;
        break;
      case SDLK_f:
        if (p->window && !SDL_SetWindowFullscreen(p->window, p->fullscreen ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP)) {
          p->fullscreen = !p->fullscreen;
          p->presented = SIZE_MAX;
        }
        break;
      }
    }
  }
  return 0;
}

static int movie_primed(const Player *p)
{
  const Movie *movie = &p->movie;
  int picture = !movie->video.codec || movie->video.eof || movie->video.ready || movie->shown->data[0];
  int audio = !p->audio_device || p->queued_until >= p->audio_end || pending_audio(p);
  return p->position >= p->end || (picture && audio);
}

static int run_player(Player *p, const Options *opt)
{
  unsigned width = p->video.rgba ? p->video.width : p->image.width;
  unsigned height = p->video.rgba ? p->video.height : p->image.height;
  if (p->movie.video.codec) {
    width = (unsigned)p->movie.video.codec->width;
    height = (unsigned)p->movie.video.codec->height;
  }
  int have_audio = p->audio.pcm || p->movie.audio.codec;
  if (!width && have_audio && !opt->no_display) {
    width = 640;
    height = 192;
  }
  Uint32 subsystems = SDL_INIT_TIMER | SDL_INIT_EVENTS;
  if (width) {
    subsystems |= SDL_INIT_VIDEO;
  }
  if (have_audio) {
    subsystems |= SDL_INIT_AUDIO;
  }
  if (SDL_Init(subsystems) || (width && open_window(p, opt, width, height)) || (have_audio && open_audio(p))) {
    return -1;
  }
  double audio_duration = p->audio_device ? (double)p->audio.frames / p->audio.sample_rate : 0;
  double video_duration = p->video.rgba ? p->video.frames / video_fps(p) :
                          p->image.rgba ? (opt->auto_exit ? 0 : INFINITY) : 0;
  if (p->movie.input) {
    audio_duration = track_end(&p->movie, &p->movie.audio);
    video_duration = track_end(&p->movie, &p->movie.video);
    if (have_audio) {
      double samples = fmax(0, audio_duration) * p->audio.sample_rate;
      if (samples >= (double)SIZE_MAX || samples >= (double)INT64_MAX)
        return SDL_SetError("audio timeline is out of range");
      p->audio.frames = (size_t)(samples + 0.5);
    }
  }
  p->end = fmax(audio_duration, video_duration);
  if (opt->duration >= 0) {
    p->end = fmin(p->end, opt->start + opt->duration);
  }
  p->start = fmin(opt->start, p->end);
  if (!opt->quiet) {
    if (p->texture) {
      fprintf(stderr, "ffplay: %ux%u picture\n", width, height);
    }
    if (p->audio_device) {
      fprintf(stderr, "ffplay: %u Hz, %u-channel audio\n", p->audio.sample_rate, p->audio.channels);
    }
  }
  if (seek_player(p, p->start))
    return -1;
  if (p->audio_device && !p->movie.input) {
    if (fill_audio(p, opt->volume)) {
      return -1;
    }
    SDL_PauseAudioDevice(p->audio_device, 0);
  }
  int loops = opt->loops;
  while (!p->quit) {
    if (handle_events(p))
      return -1;
    if (p->quit) {
      break;
    }
    if (!p->movie.priming)
      advance_clock(p);
    if ((p->audio_device && fill_audio(p, opt->volume)) ||
        (p->movie.input && update_movie_picture(p)) || present(p, width, height))
      return -1;
    if (p->movie.priming && movie_primed(p)) {
      p->movie.priming = 0;
      p->tick = SDL_GetPerformanceCounter();
      if (p->audio_device)
        SDL_PauseAudioDevice(p->audio_device, p->paused);
    }
    int drained = !p->audio_device ||
                  (p->queued_until >= p->audio_end && !pending_audio(p) &&
                   (p->movie.input || p->position >= audio_duration - 0.001));
    if (p->position >= p->end && (drained || opt->duration >= 0)) {
      if (loops != 1 && p->end > p->start) {
        if (loops > 1) {
          --loops;
        }
        if (seek_player(p, p->start))
          return -1;
      } else if (opt->auto_exit || !p->window) {
        break;
      } else {
        p->position = p->end;
      }
    }
    SDL_Delay(5);
  }
  return 0;
}

int main(int argc, char **argv)
{
  Options options = {.duration = -1, .volume = 100, .loops = 1};
  Player player = {0};
  int parsed = parse_options(argc, argv, &options);
  if (parsed) {
    return parsed < 0;
  }
  int result = load_media(&player, &options);
  if (!result)
    result = run_player(&player, &options);
  if (result && *SDL_GetError())
    fprintf(stderr, "ffplay: %s\n", SDL_GetError());
  if (player.audio_device) {
    SDL_CloseAudioDevice(player.audio_device);
  }
  if (player.window) {
    SDL_DestroyTexture(player.texture);
    SDL_DestroyRenderer(player.renderer);
    SDL_DestroyWindow(player.window);
  }
  SDL_Quit();
  close_movie(&player.movie);
  cats_audio_free(&player.audio);
  cats_video_free(&player.video);
  cats_image_free(&player.image);
  return result != 0;
}
