/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats-ffmpeg: a small ffmpeg-style converter built only on the cats_*.h
 * single-header codecs and the CATS demuxer and filter graph. Every codec is driven through
 * the common API: cats_<codec>_image_{decode,encode} / _audio_{decode,encode}.
 *
 * Basic usage:
 *	make build/cats-ffmpeg
 *	./cats-ffmpeg -y -i input.png output.jpg -q 90
 *	./cats-ffmpeg -y -i input.wav -ar 22050 -ac 1 output.flac
 *	./cats-ffmpeg -i input.flac          // print stream info
 *	./cats-ffmpeg -formats
 */

#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif
#include <stdio.h>
#include <unistd.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <inttypes.h>
#include <sys/stat.h>
#include "libavformat/avformat.h"
#include "libcats/codec.h"
#include "libavfilter/buffersink.h"
#include "libavfilter/buffersrc.h"
#include "cats_png.h"
#include "cats_jpeg.h"
#include "cats_jpeg2000.h"
#include "cats_gif.h"
#include "cats_bmp.h"
#include "cats_tga.h"
#include "cats_tiff.h"
#include "cats_pnm.h"
#include "cats_qoi.h"
#include "cats_wav.h"
#include "cats_flac.h"
#include "cats_caf.h"
#include "cats_qoa.h"
#include "cats_dsd.h"
#include "cats_tta.h"
#include "cats_wavpack.h"
#include "cats_mpeg_audio.h"
#include "cats_vorbis.h"
#include "cats_aac.h"
#include "cats_alac.h"
#include "cats_ac3.h"
#include "cats_wma.h"
#include "cats_webp.h"
#include "cats_jxl.h"
#include "cats_y4m.h"
#include "cats_huffyuv.h"
#include "cats_utvideo.h"
#include "cats_vpx.h"
#include "cats_dds.h"
#include "cats_h264.h"
#include "cats_avc.h"
#include "cats_qtrle.h"

#define VERSION "cats-ffmpeg 0.1 (cats-codec)"

typedef int (*image_decode_fn)(const uint8_t *, size_t, cats_image *);
typedef int (*image_encode_fn)(const cats_image *, const cats_options *, uint8_t **, size_t *);
typedef int (*audio_decode_fn)(const uint8_t *, size_t, cats_audio *);
typedef int (*audio_encode_fn)(const cats_audio *, const cats_options *, uint8_t **, size_t *);

typedef int (*video_decode_fn)(const uint8_t *, size_t, cats_video *);
typedef int (*video_encode_fn)(const cats_video *, const cats_options *, uint8_t **, size_t *);

typedef struct {
  const char *name;        /* canonical name */
  const char *exts;        /* comma separated extensions */
  image_decode_fn idec;
  image_encode_fn ienc;
  audio_decode_fn adec;
  audio_encode_fn aenc;
  video_decode_fn vdec;
  video_encode_fn venc;
} Codec;

enum { KIND_IMAGE, KIND_AUDIO, KIND_VIDEO };

#define IMG(n, e) {#n, e, cats_##n##_image_decode, cats_##n##_image_encode, NULL, NULL}
#define AUD(n, e) {#n, e, NULL, NULL, cats_##n##_audio_decode, cats_##n##_audio_encode}
#define VID(n, e) {#n, e, NULL, NULL, NULL, NULL, cats_##n##_video_decode, cats_##n##_video_encode}
/* codecs that live in the shared library */
#define SHA(n, e) {#n, e, NULL, NULL, cats_shared_##n##_decode, cats_shared_##n##_encode}
#define SHV(n, name, e) {name, e, NULL, NULL, NULL, NULL, cats_shared_##n##_decode, cats_shared_##n##_encode}
static const Codec CODECS[] = {
  IMG(png, "png"), IMG(jpeg, "jpg,jpeg"), IMG(gif, "gif"), IMG(bmp, "bmp"),
  IMG(tga, "tga"), {"dng", "dng", cats_shared_dng_decode, cats_shared_dng_encode}, IMG(tiff, "tif,tiff"), IMG(pnm, "ppm,pnm,pgm"), IMG(qoi, "qoi"),
  {"heic", "heic,heif", cats_shared_heic_decode, cats_shared_heic_encode, NULL, NULL},
  {"avif", "avif", cats_shared_avif_decode, cats_shared_avif_encode, NULL, NULL},
  {"jpegls", "jls", cats_shared_jpegls_decode, cats_shared_jpegls_encode, NULL, NULL},
  IMG(webp, "webp"), IMG(jxl, "jxl"), IMG(dds, "dds"), {"dpx", "dpx", cats_shared_dpx_decode, cats_shared_dpx_encode, NULL, NULL}, {"exr", "exr", cats_shared_exr_decode, cats_shared_exr_encode, NULL, NULL}, {"hdr", "hdr", cats_shared_hdr_decode, cats_shared_hdr_encode, NULL, NULL}, IMG(jpeg2000, "jp2"),
  {"j2k", "j2k,j2c,jpc", cats_jpeg2000_image_decode, cats_j2k_image_encode, NULL, NULL},
  AUD(wav, "wav"), AUD(flac, "flac"), AUD(caf, "caf"), AUD(qoa, "qoa"),
  AUD(tta, "tta"), AUD(wavpack, "wv"), AUD(mpeg_audio, "mp3"), AUD(vorbis, "ogg,oga"),
  AUD(aac, "aac"), AUD(alac, "m4a"), AUD(ac3, "ac3"), AUD(eac3, "eac3,ec3"), AUD(wma, "wma"), AUD(dsd, "dsf,dff"),
  SHA(aiff, "aiff,aif,aifc"), SHA(opus, "opus"), SHA(dts, "dts"), SHA(gsm, "gsm"), SHA(speex, "spx"), SHA(ape, "ape"), SHA(ima_adpcm, ""),
  {"gif_anim", "", NULL, NULL, NULL, NULL, cats_gif_video_decode, cats_gif_video_encode},
  {"apng", "apng", NULL, NULL, NULL, NULL, cats_apng_video_decode, cats_apng_video_encode},
  VID(y4m, "y4m"), VID(huffyuv, "avi"), VID(utvideo, ""), VID(vpx, "ivf"),
  {"vp9", "webm", NULL, NULL, NULL, NULL, NULL, cats_vp9_video_encode},
  {"h264", "h264,264", NULL, NULL, NULL, NULL, cats_shared_h264_decode, cats_h264_video_encode},
  VID(qtrle, "mov"),
  {"h264_mp4", "mp4", NULL, NULL, NULL, NULL, NULL, cats_h264_mp4_video_encode},
  SHV(hevc_video, "hevc", "hevc,h265"), SHV(hevc_mp4, "hevc_mp4", ""), SHV(av1_video, "av1", ""),
  SHV(ffv1, "ffv1", "mkv"), SHV(theora, "theora", "ogv"), SHV(prores, "prores", ""), SHV(dnx, "dnxhd", ""), SHV(apv, "apv", "apv"),
  SHV(mpeg1, "mpeg1", "m1v"), SHV(mpeg2, "mpeg2", "m2v"), SHV(mpeg4, "mpeg4", "m4v"), SHV(wmv, "wmv", "wmv"), SHV(flv, "flv", "flv"),
};
#define NCODEC ((int)(sizeof CODECS / sizeof CODECS[0]))

static int kind_of(const Codec *c)
{
  return c->idec ? KIND_IMAGE : c->adec ? KIND_AUDIO : KIND_VIDEO;
}

static int die(const char *m, const char *a)
{
  fprintf(stderr, "cats-ffmpeg: %s%s%s\n", m, a ? ": " : "", a ? a : "");
  return 1;
}

static uint8_t *read_file(const char *p, size_t *n)
{
  FILE *f = strcmp(p, "-") ? fopen(p, "rb") : stdin;
  size_t cap = 1 << 16, len = 0;
  uint8_t *b;
  if (!f) {
    return NULL;
  }
  b = malloc(cap);
  while (b) {
    len += fread(b + len, 1, cap - len, f);
    if (len < cap && !ferror(f))
      break;
    if (ferror(f) || cap > SIZE_MAX / 2) {
      free(b);
      b = NULL;
      break;
    }
    cap *= 2;
    uint8_t *grown = realloc(b, cap);
    if (!grown) {
      free(b);
      b = NULL;
      break;
    }
    b = grown;
  }
  if (f != stdin) {
    fclose(f);
  }
  *n = len;
  return b;
}
static int write_file(const char *p, const uint8_t *b, size_t n)
{
  FILE *f = strcmp(p, "-") ? fopen(p, "wb") : stdout;
  size_t w;
  if (!f) {
    return -1;
  }
  w = fwrite(b, 1, n, f);
  if (f != stdout) {
    fclose(f);
  }
  return w == n ? 0 : -1;
}

static const Codec *by_ext(const char *name)
{
  const char *dot = strrchr(name, '.');
  char e[8];
  size_t i = 0;
  int k;
  if (!dot) {
    return NULL;
  }
  for (dot++; *dot && i < 7; dot++) {
    e[i++] = (char)tolower((unsigned char) * dot);
  }
  e[i] = 0;
  for (k = 0; k < NCODEC; k++) {
    const char *p = CODECS[k].exts;
    while (*p) {
      size_t l = strcspn(p, ",");
      if (l == i && !strncmp(p, e, l)) {
        return &CODECS[k];
      }
      p += l + (p[l] ? 1 : 0);
    }
  }
  return NULL;
}
static const Codec *by_name(const char *s)
{
  char t[16];
  int k;
  if (!strcmp(s, "libopenjpeg"))
    s = "jpeg2000";
  for (k = 0; k < NCODEC; k++) {
    if (!strcmp(CODECS[k].name, s)) {
      return &CODECS[k];
    }
  }
  snprintf(t, sizeof t, ".%s", s);
  return by_ext(t);
}

static const Codec *audio_encoder_by_name(const char *name)
{
  if (!strcmp(name, "libmp3lame")) {
    name = "mp3";
  } else if (!strcmp(name, "libvorbis")) {
    name = "vorbis";
  } else if (!strcmp(name, "pcm_s16le")) {
    name = "wav";
  }
  const Codec *codec = by_name(name);
  return codec && codec->aenc ? codec : NULL;
}

static int parse_bitrate(const char *text, int *bitrate)
{
  char *end;
  errno = 0;
  long value = strtol(text, &end, 10);
  if (errno || end == text || value <= 0 ||
      (*end && strcmp(end, "k") && strcmp(end, "K"))) {
    return -1;
  }
  /* Preserve the original shorthand, e.g. -b:a 128. */
  int multiplier = *end || value < 1000 ? 1000 : 1;
  if (value > INT_MAX / multiplier) {
    return -1;
  }
  *bitrate = (int)value * multiplier;
  return 0;
}

/* ---- filters ---- */
static int connect_filter_chain(AVFilterGraph **graph, AVFilterContext **source,
                                AVFilterContext **sink, const char *chain,
                                const char *source_args, int audio)
{
  AVFilterContext *convert;
  AVFilterInOut *input = NULL, *output = NULL;
  int ret = AVERROR(ENOMEM);
  *graph = avfilter_graph_alloc();
  if (!*graph)
    return ret;
  ret = avfilter_graph_create_filter(source, avfilter_get_by_name(audio ? "abuffer" : "buffer"),
                                     "source", source_args, NULL, *graph);
  if (ret < 0)
    goto done;
  ret = avfilter_graph_create_filter(sink, avfilter_get_by_name(audio ? "abuffersink" : "buffersink"),
                                     "sink", NULL, NULL, *graph);
  if (ret < 0)
    goto done;
  ret = avfilter_graph_create_filter(&convert, avfilter_get_by_name(audio ? "aformat" : "format"),
                                     "encoder_format", audio ? "sample_fmts=s32" : "rgba", NULL, *graph);
  if (ret < 0)
    goto done;
  ret = avfilter_link(convert, 0, *sink, 0);
  if (ret < 0)
    goto done;
  input = avfilter_inout_alloc();
  output = avfilter_inout_alloc();
  if (!input || !output) {
    ret = AVERROR(ENOMEM);
    goto done;
  }
  output->filter_ctx = *source;
  input->filter_ctx = convert;
  ret = avfilter_graph_parse_ptr(*graph, chain, &input, &output, NULL);
  if (ret >= 0)
    ret = avfilter_graph_config(*graph, NULL);
done:
  avfilter_inout_free(&input);
  avfilter_inout_free(&output);
  if (ret < 0)
    avfilter_graph_free(graph);
  return ret;
}

static int filter_video(cats_video *video, const char *filters)
{
  AVFilterGraph *graph = NULL;
  AVFilterContext *source, *sink;
  AVFrame *filtered = NULL;
  uint8_t *pixels = NULL;
  char args[128];
  int width, height, ret;
  size_t in_stride, out_stride;
  snprintf(args, sizeof args, "video_size=%ux%u:pix_fmt=rgba:time_base=%u/%u:frame_rate=%u/%u",
           video->width, video->height, video->fps_den, video->fps_num, video->fps_num, video->fps_den);
  ret = connect_filter_chain(&graph, &source, &sink, filters, args, 0);
  if (ret < 0)
    return ret;

  width = av_buffersink_get_w(sink);
  height = av_buffersink_get_h(sink);
  in_stride = (size_t)video->width * 4;
  out_stride = (size_t)width * 4;
  if (width > 65535 || height > 65535 || video->frames > (SIZE_MAX - 4) / out_stride / height) {
    ret = AVERROR(EINVAL);
    goto done;
  }
  pixels = malloc(video->frames * out_stride * height + 4);
  filtered = av_frame_alloc();
  if (!pixels || !filtered) {
    ret = AVERROR(ENOMEM);
    goto done;
  }
  for (size_t i = 0; i < video->frames; i++) {
    AVFrame frame = {0};
    frame.format = AV_PIX_FMT_RGBA;
    frame.width = video->width;
    frame.height = video->height;
    frame.pts = (int64_t)i;
    frame.linesize[0] = (int)in_stride;
    frame.data[0] = video->rgba + i * in_stride * video->height;
    ret = av_buffersrc_write_frame(source, &frame);
    if (ret >= 0)
      ret = av_buffersink_get_frame(sink, filtered);
    if (ret < 0)
      goto done;
    for (int y = 0; y < height; y++)
      memcpy(pixels + (i * height + y) * out_stride,
             filtered->data[0] + (ptrdiff_t)y * filtered->linesize[0], out_stride);
  }
  free(video->rgba);
  video->rgba = pixels;
  pixels = NULL;
  video->width = (unsigned)width;
  video->height = (unsigned)height;
done:
  av_frame_free(&filtered);
  avfilter_graph_free(&graph);
  free(pixels);
  return ret;
}

static int drain_filtered_audio(AVFilterContext *sink, AVFrame *frame, cats_audio *audio,
                                size_t *capacity, int64_t sample_scale, int flushing)
{
  int ret;
  while ((ret = av_buffersink_get_frame(sink, frame)) >= 0) {
    const int32_t *pcm = (const int32_t *)frame->data[0];
    size_t limit = SIZE_MAX / sizeof(*pcm) / audio->channels;
    size_t total, count = (size_t)frame->nb_samples * audio->channels;
    if ((size_t)frame->nb_samples > limit - audio->frames)
      return AVERROR(ENOMEM);
    total = audio->frames + frame->nb_samples;
    if (total > *capacity) {
      size_t next = total;
      int32_t *grown;
      if (*capacity <= limit / 2 && next < *capacity * 2)
        next = *capacity * 2;
      grown = realloc(audio->pcm, next * audio->channels * sizeof(*grown));
      if (!grown)
        return AVERROR(ENOMEM);
      audio->pcm = grown;
      *capacity = next;
    }
    for (size_t i = 0; i < count; i++) {
      int64_t sample = av_rescale(pcm[i], 1, sample_scale);
      if (sample > INT32_MAX / sample_scale)
        sample = INT32_MAX / sample_scale;
      audio->pcm[audio->frames * audio->channels + i] = (int32_t)sample;
    }
    audio->frames = total;
  }
  if (flushing ? ret == AVERROR_EOF : ret == AVERROR(EAGAIN))
    return 0;
  return ret;
}

static int filter_audio(cats_audio *audio, const char *filters)
{
  enum { CHUNK = 4096 };
  AVFilterGraph *graph = NULL;
  AVFilterContext *source, *sink;
  AVFrame *filtered = NULL;
  cats_audio output = {0};
  char args[128];
  size_t capacity = 0;
  int32_t *converted = NULL;
  int64_t sample_scale;
  int ret;
  if (audio->bits < 8 || audio->bits > 32 || !audio->channels || audio->channels > AV_NUM_DATA_POINTERS)
    return AVERROR(EINVAL);
  sample_scale = INT64_C(1) << (32 - audio->bits);
  snprintf(args, sizeof args, "sample_fmt=s32:sample_rate=%u:channels=%u", audio->sample_rate, audio->channels);
  ret = connect_filter_chain(&graph, &source, &sink, filters, args, 1);
  if (ret < 0)
    return ret;

  converted = malloc(CHUNK * audio->channels * sizeof(*converted));
  filtered = av_frame_alloc();
  if (!converted || !filtered) {
    ret = AVERROR(ENOMEM);
    goto done;
  }
  output.bits = audio->bits;
  output.channels = (unsigned)av_buffersink_get_channels(sink);
  output.sample_rate = (unsigned)av_buffersink_get_sample_rate(sink);
  for (size_t offset = 0; offset < audio->frames;) {
    AVFrame frame = {0};
    size_t count = audio->frames - offset;
    if (count > CHUNK)
      count = CHUNK;
    for (size_t i = 0; i < count * audio->channels; i++) {
      int64_t sample = audio->pcm[offset * audio->channels + i] * sample_scale;
      converted[i] = sample > INT32_MAX ? INT32_MAX : sample < INT32_MIN ? INT32_MIN : (int32_t)sample;
    }
    frame.format = AV_SAMPLE_FMT_S32;
    frame.sample_rate = audio->sample_rate;
    frame.channels = audio->channels;
    frame.nb_samples = (int)count;
    frame.pts = (int64_t)offset;
    frame.data[0] = (uint8_t *)converted;
    frame.linesize[0] = (int)(count * audio->channels * sizeof(*converted));
    ret = av_buffersrc_write_frame(source, &frame);
    if (ret >= 0)
      ret = drain_filtered_audio(sink, filtered, &output, &capacity, sample_scale, 0);
    if (ret < 0)
      goto done;
    offset += count;
  }
  ret = av_buffersrc_close(source, AV_NOPTS_VALUE, 0);
  if (ret >= 0)
    ret = drain_filtered_audio(sink, filtered, &output, &capacity, sample_scale, 1);
  if (ret >= 0) {
    cats_audio_free(audio);
    *audio = output;
    output.pcm = NULL;
  }
done:
  cats_audio_free(&output);
  av_frame_free(&filtered);
  avfilter_graph_free(&graph);
  free(converted);
  return ret;
}

static int filter_error(const char *filters, int ret)
{
  char info[AV_ERROR_MAX_STRING_SIZE];
  av_strerror(ret, info, sizeof info);
  fprintf(stderr, "filter '%s': %s\n", filters, info);
  return 1;
}

/* keep frames [first, first + count) */
static void video_trim(cats_video *v, size_t first, size_t count)
{
  size_t fb = (size_t)v->width * v->height * 4;
  if (first > v->frames) {
    first = v->frames;
  }
  if (count > v->frames - first) {
    count = v->frames - first;
  }
  if (first) {
    memmove(v->rgba, v->rgba + first * fb, count * fb);
  }
  v->frames = count;
}
static void audio_trim(cats_audio *a, double ss, double t)
{
  size_t s = (size_t)(ss * a->sample_rate), e = a->frames;
  if (s > a->frames) {
    s = a->frames;
  }
  if (t >= 0 && s + (size_t)(t * a->sample_rate) < e) {
    e = s + (size_t)(t * a->sample_rate);
  }
  if (s) {
    memmove(a->pcm, a->pcm + s * a->channels, (e - s) * a->channels * sizeof(int32_t));
  }
  a->frames = e - s;
}
static int audio_channels(cats_audio *a, unsigned nc)
{
  size_t i;
  unsigned c, k;
  int32_t *o;
  if (!nc || nc == a->channels) {
    return 0;
  }
  o = (int32_t *)malloc(a->frames * nc * sizeof(int32_t) + 4);
  if (!o) {
    return -1;
  }
  for (i = 0; i < a->frames; i++) {
    for (c = 0; c < nc; c++) {
      int64_t v;
      if (nc == 1) {
        v = 0;
        for (k = 0; k < a->channels; k++) {
          v += a->pcm[i * a->channels + k];
        }
        v /= a->channels;
      } else if (a->channels == 1) {
        v = a->pcm[i];
      } else {
        v = a->pcm[i * a->channels + (c < a->channels ? c : a->channels - 1)];
      }
      o[i * nc + c] = (int32_t)v;
    }
  }
  free(a->pcm);
  a->pcm = o;
  a->channels = nc;
  return 0;
}
static int audio_resample(cats_audio *a, unsigned nr)
{
  size_t i, nf;
  unsigned c;
  double step;
  int32_t *o;
  if (!nr || nr == a->sample_rate || !a->frames) {
    return 0;
  }
  nf = (size_t)((double)a->frames * nr / a->sample_rate + 0.5);
  if (!nf) {
    nf = 1;
  }
  o = (int32_t *)malloc(nf * a->channels * sizeof(int32_t) + 4);
  if (!o) {
    return -1;
  }
  step = (double)a->sample_rate / nr;
  for (i = 0; i < nf; i++) {
    double p = i * step, fr;
    size_t i0 = (size_t)p, i1;
    fr = p - i0;
    i1 = i0 + 1 < a->frames ? i0 + 1 : a->frames - 1;
    if (i0 >= a->frames) {
      i0 = a->frames - 1;
    }
    for (c = 0; c < a->channels; c++) {
      o[i * a->channels + c] = (int32_t)floor(a->pcm[i0 * a->channels + c] * (1 - fr) + a->pcm[i1 * a->channels + c] * fr + 0.5);
    }
  }
  free(a->pcm);
  a->pcm = o;
  a->frames = nf;
  a->sample_rate = nr;
  return 0;
}

/* ---- detection + decode in one pass: the first codec that decodes the file owns it.
 * CATS_ERR_FORMAT / UNSUPPORTED mean "not mine". Any other failure is remembered
 * (and reported if no other codec accepts the file), because several codecs share
 * a container (AVI). TGA has no magic number, so it is only tried when the file
 * name says .tga. ---- */
static int prefer_kind; /* container with several streams (mp4): which kind the output wants */
static const Codec *decode_any(const uint8_t *b, size_t n, const char *name, cats_image *im, cats_audio *au, cats_video *vi, int *kind, int *rc_out)
{
  const Codec *byname = by_ext(name), *failed = NULL;
  int k, rc, failed_kind = 0, failed_rc = 0, pass;
  for (pass = prefer_kind ? 0 : 1; pass < 2; pass++)
  for (k = 0; k < NCODEC; k++) {
    const Codec *c = &CODECS[k];
    if (!pass && kind_of(c) != prefer_kind) {
      continue;
    }
    if ((!c->idec && !c->adec && !c->vdec) || (!strcmp(c->name, "tga") && byname != c)) {
      continue;
    }
    rc = c->idec ? c->idec(b, n, im) : c->adec ? c->adec(b, n, au) : c->vdec(b, n, vi);
    if (rc == CATS_ERR_FORMAT || rc == CATS_ERR_UNSUPPORTED) {
      continue;
    }
    if (rc) {
      if (!failed) {
        failed = c;
        failed_kind = kind_of(c);
        failed_rc = rc;
      }
      continue;
    }
    *kind = kind_of(c);
    *rc_out = 0;
    return c;
  }
  if (failed) {
    *kind = failed_kind;
    *rc_out = failed_rc;
  }
  return failed;
}

static void usage(void)
{
  puts(VERSION "\nusage: cats-ffmpeg [options] -i input output\n"
               "  -i file        input (png apng jpeg jls jp2 j2k jxl gif bmp tga tiff pnm qoi heic avif webp dds dpx exr hdr | wav aiff flac caf qoa dsf dff tta wv ape mp3 ogg opus spx aac m4a ac3 eac3 dts gsm |\n"
               "                 y4m avi h264 hevc mp4 mov mkv webm ogv ivf apv)\n"
               "  -f fmt         output format (default: from extension)\n"
               "  -y             overwrite output\n"
               "  -ar hz         audio sample rate    -ac n   audio channels\n"
               "  -vf chain      video filters (e.g. scale=320:-1,hflip)\n"
               "  -af chain      audio filters (e.g. volume=0.5,aresample=22050)\n"
               "  -filters       list supported filters\n"
               "  -frames:v n    keep the first n video frames (image output needs 1)\n"
               "  -ss sec / -t sec   audio and video trim\n"
               "  -q n | -q:v n  quality (jpeg 1-100, jxl 1-99 lossy, vorbis 0-10)\n"
               "  -c:a codec    audio encoder (e.g. libmp3lame, aac, alac, opus)\n"
               "  -c:v codec    video encoder (e.g. h264, hevc, av1, prores, dnxhd, ffv1, qtrle)\n"
               "  -b:a rate     audio bitrate (128k, 128000, or 128)\n"
               "  -map 0 -c copy copy MP4 tracks without transcoding\n"
               "  -formats       list supported formats\n"
               "  -version");
}
static int can_decode(const Codec *c)
{
  cats_image im;
  cats_audio au;
  cats_video vi;
  /* a decoder that is not implemented answers CATS_ERR_UNSUPPORTED even for empty input */
  return (c->idec ? c->idec(NULL, 0, &im) : c->adec ? c->adec(NULL, 0, &au) : c->vdec ? c->vdec(NULL, 0, &vi) : CATS_ERR_UNSUPPORTED) != CATS_ERR_UNSUPPORTED;
}
static int can_encode(const Codec *c)
{
  uint8_t *o = NULL;
  size_t on = 0;
  return (c->ienc ? c->ienc(NULL, NULL, &o, &on) : c->aenc ? c->aenc(NULL, NULL, &o, &on) : c->venc(NULL, NULL, &o, &on)) != CATS_ERR_UNSUPPORTED;
}
static void list_formats(void)
{
  static const char *const kn[] = {"image", "audio", "video"};
  int k;
  puts("name       ext            kind   decode encode");
  for (k = 0; k < NCODEC; k++) {
    const Codec *c = &CODECS[k];
    printf("%-10s %-14s %-6s %-6s %s\n", c->name, c->exts[0] ? c->exts : "-", kn[kind_of(c)], can_decode(c) ? "yes" : "-", can_encode(c) ? "yes" : "-");
  }
}

typedef struct {
  const char *key, *value;
  int numeric;
} ProbeField;

typedef enum { PROBE_DEFAULT, PROBE_JSON, PROBE_CSV } ProbeOutput;

static int probe_token(const char *tokens, size_t length, char delimiter, const char *key)
{
  size_t key_length = strlen(key);
  while (length) {
    const char *end = memchr(tokens, delimiter, length);
    size_t n = end ? (size_t)(end - tokens) : length;
    if (n == key_length && !memcmp(tokens, key, n)) {
      return 1;
    }
    if (!end) {
      break;
    }
    tokens = end + 1;
    length -= n + 1;
  }
  return 0;
}

static int probe_requested(const char *entries, const char *section, const char *field)
{
  if (!entries) {
    return 1;
  }
  size_t section_length = strlen(section);
  while (*entries) {
    size_t n = strcspn(entries, ":");
    const char *fields = memchr(entries, '=', n);
    size_t name_length = fields ? (size_t)(fields - entries) : n;
    if (name_length == section_length && !memcmp(entries, section, section_length)) {
      if (!field || !fields || probe_token(fields + 1, n - name_length - 1, ',', field)) {
        return 1;
      }
    }
    entries += n + (entries[n] == ':');
  }
  return 0;
}

static void probe_json_string(const char *value)
{
  putchar('"');
  for (const unsigned char *c = (const unsigned char *)value; *c; ++c) {
    if (*c == '\\' || *c == '"') {
      putchar('\\');
    }
    if (*c < 32) {
      printf("\\u%04x", (unsigned)*c);
    } else {
      putchar(*c);
    }
  }
  putchar('"');
}

static void probe_csv_string(const char *value)
{
  if (!strpbrk(value, ",\"\n\r")) {
    fputs(value, stdout);
    return;
  }
  putchar('"');
  for (const char *c = value; *c; ++c) {
    if (*c == '"') {
      putchar('"');
    }
    putchar(*c);
  }
  putchar('"');
}

static void probe_fields(const ProbeField *fields, size_t count, const char *entries, const char *section,
                         const char *label, ProbeOutput output, int wrappers, int keys)
{
  int first = 1;
  if (output == PROBE_DEFAULT && wrappers) {
    printf("[%s]\n", label);
  }
  for (size_t i = 0; i < count; ++i) {
    const ProbeField *field = &fields[i];
    if (!field->value || !probe_requested(entries, section, field->key)) {
      continue;
    }
    if (output == PROBE_JSON) {
      fputs(first ? "" : ",", stdout);
      probe_json_string(field->key);
      putchar(':');
      if (field->numeric) {
        fputs(field->value, stdout);
      } else {
        probe_json_string(field->value);
      }
    } else if (output == PROBE_CSV) {
      if (first && wrappers) {
        printf("%s,", section);
      } else if (!first) {
        putchar(',');
      }
      probe_csv_string(field->value);
    } else {
      if (keys) {
        printf("%s=", field->key);
      }
      puts(field->value);
    }
    first = 0;
  }
  if (output == PROBE_CSV && !first) {
    putchar('\n');
  } else if (output == PROBE_DEFAULT && wrappers) {
    printf("[/%s]\n", label);
  }
}

typedef struct {
  const char *entries;
  ProbeOutput output;
  int streams, formats, wrappers, keys;
  char select_type;
  int select_index;
  unsigned written;
} ProbeReport;

static int probe_selection(ProbeReport *report, const char *select)
{
  report->select_index = -1;
  if (!select)
    return 0;
  if (*select == 'a' || *select == 'v') {
    report->select_type = *select++;
    if (!*select)
      return 0;
    if (*select++ != ':')
      return -1;
  }
  if (*select < '0' || *select > '9')
    return -1;
  char *end;
  errno = 0;
  long index = strtol(select, &end, 10);
  if (*end || errno == ERANGE || index > INT_MAX)
    return -1;
  report->select_index = (int)index;
  return 0;
}

static int probe_selected(const ProbeReport *report, int index, char type, int type_index)
{
  if (!report->streams || (report->select_type && report->select_type != type))
    return 0;
  return report->select_index < 0 ||
         report->select_index == (report->select_type ? type_index : index);
}

static void probe_begin(ProbeReport *report)
{
  int stream_entries = report->entries && probe_requested(report->entries, "stream", NULL);
  report->streams |= stream_entries;
  report->formats |= report->entries && probe_requested(report->entries, "format", NULL);
  if (report->output != PROBE_JSON)
    return;
  putchar('{');
  if (stream_entries)
    fputs("\"programs\":[],", stdout);
  if (report->streams)
    fputs("\"streams\":[", stdout);
}

static void probe_stream(ProbeReport *report, const ProbeField *fields, size_t count)
{
  if (report->output == PROBE_JSON)
    fputs(report->written ? ",{" : "{", stdout);
  probe_fields(fields, count, report->entries, "stream", "STREAM",
               report->output, report->wrappers, report->keys);
  if (report->output == PROBE_JSON)
    putchar('}');
  report->written++;
}

static void probe_finish(ProbeReport *report, const char *path, unsigned count,
                         const char *name, double seconds, int64_t size)
{
  char streams[16], duration[48], bytes[32];
  snprintf(streams, sizeof streams, "%u", count);
  snprintf(duration, sizeof duration, "%.6f", seconds);
  snprintf(bytes, sizeof bytes, "%" PRId64, size);
  ProbeField fields[] = {
    {"filename", path, 0}, {"nb_streams", streams, 1}, {"format_name", name, 0},
    {"duration", seconds < 0 ? NULL : duration, 0}, {"size", size < 0 ? NULL : bytes, 0}
  };
  if (report->output == PROBE_JSON && report->streams)
    putchar(']');
  if (report->formats) {
    if (report->output == PROBE_JSON)
      printf("%s\"format\":{", report->streams ? "," : "");
    probe_fields(fields, sizeof fields / sizeof *fields, report->entries,
                 "format", "FORMAT", report->output, report->wrappers, report->keys);
    if (report->output == PROBE_JSON)
      putchar('}');
  }
  if (report->output == PROBE_JSON)
    puts("}");
}

typedef struct {
  const uint8_t *data;
  int64_t size, offset;
} ProbeMemory;

static int probe_memory_read(void *opaque, uint8_t *dst, int limit)
{
  ProbeMemory *memory = opaque;
  int64_t remaining = memory->size - memory->offset;
  int count = remaining < limit ? (int)remaining : limit;
  if (!count)
    return AVERROR_EOF;
  memcpy(dst, memory->data + memory->offset, (size_t)count);
  memory->offset += count;
  return count;
}

static int64_t probe_memory_seek(void *opaque, int64_t offset, int whence)
{
  ProbeMemory *memory = opaque;
  if (whence == AVSEEK_SIZE)
    return memory->size;
  if (whence != SEEK_SET || offset < 0 || offset > memory->size)
    return AVERROR(EINVAL);
  return memory->offset = offset;
}

static void probe_demuxed_stream(ProbeReport *report, const AVStream *stream)
{
  const AVCodecParameters *par = stream->codecpar;
  int is_audio = par->codec_type == AVMEDIA_TYPE_AUDIO;
  char index[16], width[16], height[16], rate[16], channels[16], duration[48], start[48];
  char frames[32], time_base[32], fps[48];
  double tick = av_q2d(stream->time_base);
  snprintf(index, sizeof index, "%d", stream->index);
  snprintf(width, sizeof width, "%d", par->width);
  snprintf(height, sizeof height, "%d", par->height);
  snprintf(rate, sizeof rate, "%d", par->sample_rate);
  snprintf(channels, sizeof channels, "%d", par->channels);
  snprintf(duration, sizeof duration, "%.6f", stream->duration * tick);
  snprintf(start, sizeof start, "%.6f", stream->start_time * tick);
  snprintf(frames, sizeof frames, "%" PRId64, stream->nb_frames);
  snprintf(time_base, sizeof time_base, "%d/%d", stream->time_base.num, stream->time_base.den);
  strcpy(fps, "0/0");
  if (!is_audio && stream->nb_frames > 0 && stream->duration > 0) {
    int64_t num = stream->nb_frames * stream->time_base.den;
    int64_t den = stream->duration;
    int64_t a = num, b = den;
    while (b) {
      int64_t remainder = a % b;
      a = b;
      b = remainder;
    }
    snprintf(fps, sizeof fps, "%" PRId64 "/%" PRId64, num / a, den / a);
  }
  ProbeField fields[] = {
    {"index", index, 1}, {"codec_name", avcodec_get_name(par->codec_id), 0},
    {"codec_type", is_audio ? "audio" : "video", 0},
    {"width", is_audio ? NULL : width, 1}, {"height", is_audio ? NULL : height, 1},
    {"sample_rate", is_audio ? rate : NULL, 0}, {"channels", is_audio ? channels : NULL, 1},
    {"bits_per_sample", par->codec_id == AV_CODEC_ID_PCM_S16LE ? "16" : is_audio ? "0" : NULL, 1},
    {"r_frame_rate", fps, 0}, {"avg_frame_rate", fps, 0}, {"time_base", time_base, 0},
    {"start_time", stream->start_time == AV_NOPTS_VALUE ? NULL : start, 0},
    {"duration", stream->duration > 0 ? duration : NULL, 0},
    {"nb_frames", stream->nb_frames > 0 ? frames : NULL, 0}
  };
  probe_stream(report, fields, sizeof fields / sizeof *fields);
}

static int probe_demuxed(ProbeReport *report, const char *path, const uint8_t *data, int64_t size, const char *name)
{
  const AVInputFormat *format = av_find_input_format(name);
  AVFormatContext *ctx = NULL;
  AVIOContext *io = NULL;
  uint8_t buffer[4096];
  ProbeMemory memory = {data, size, 0};
  if (data) {
    ctx = avformat_alloc_context();
    io = avio_alloc_context(buffer, sizeof buffer, 0, &memory, probe_memory_read, NULL, probe_memory_seek);
    if (!ctx || !io) {
      avformat_free_context(ctx);
      avio_context_free(&io);
      return AVERROR(ENOMEM);
    }
    ctx->pb = io;
  }
  int ret = avformat_open_input(&ctx, path, format, NULL);
  if (!ret) {
    if (!data)
      size = avio_size(ctx->pb);
    int audio = 0, video = 0;
    probe_begin(report);
    for (unsigned i = 0; i < ctx->nb_streams; i++) {
      const AVStream *stream = ctx->streams[i];
      int is_audio = stream->codecpar->codec_type == AVMEDIA_TYPE_AUDIO;
      int type_index = is_audio ? audio++ : video++;
      if (probe_selected(report, stream->index, is_audio ? 'a' : 'v', type_index))
        probe_demuxed_stream(report, stream);
    }
    double seconds = ctx->duration > 0 ? (double)ctx->duration / AV_TIME_BASE : -1;
    probe_finish(report, path, ctx->nb_streams, ctx->iformat->name, seconds, size);
    avformat_close_input(&ctx);
  }
  avio_context_free(&io);
  return ret;
}

static int probe_main(int argc, char **argv)
{
  const char *path = NULL, *entries = NULL, *select = NULL;
  ProbeReport report = {.wrappers = 1, .keys = 1};
  for (int i = 1; i < argc; ++i) {
    const char *arg = argv[i];
    int more = i + 1 < argc;
    if (!strcmp(arg, "-show_streams")) {
      report.streams = 1;
    } else if (!strcmp(arg, "-show_format")) {
      report.formats = 1;
    } else if (!strcmp(arg, "-show_entries") && more) {
      entries = argv[++i];
    } else if (!strcmp(arg, "-select_streams") && more) {
      select = argv[++i];
    } else if ((!strcmp(arg, "-print_format") || !strcmp(arg, "-of") || !strcmp(arg, "-output_format")) && more) {
      const char *format = argv[++i];
      size_t length = strcspn(format, "=");
      if (length == 4 && !strncmp(format, "json", length)) {
        report.output = PROBE_JSON;
      } else if (length == 3 && !strncmp(format, "csv", length)) {
        report.output = PROBE_CSV;
      } else if (length != 7 || strncmp(format, "default", length)) {
        return die("unsupported ffprobe output format", format);
      }
      const char *options = format[length] ? format + length + 1 : "";
      size_t options_len = strlen(options);
      report.wrappers = !probe_token(options, options_len, ':', "noprint_wrappers=1") &&
                 !probe_token(options, options_len, ':', "nw=1") &&
                 !probe_token(options, options_len, ':', "p=0") &&
                 !probe_token(options, options_len, ':', "print_section=0");
      report.keys = !probe_token(options, options_len, ':', "nokey=1") && !probe_token(options, options_len, ':', "nk=1");
    } else if ((!strcmp(arg, "-v") || !strcmp(arg, "-loglevel")) && more) {
      ++i;
    } else if (!strcmp(arg, "-hide_banner")) {
      continue;
    } else if (!strcmp(arg, "-version")) {
      puts("cats-ffprobe 0.1 (cats-codec)");
      return 0;
    } else if (!strcmp(arg, "-help") || !strcmp(arg, "-h") || !strcmp(arg, "--help")) {
      puts("usage: ffprobe [-show_streams] [-show_format] [-show_entries section=fields] [-of default|json|csv] input");
      return 0;
    } else if (!strcmp(arg, "-i") && more && !path) {
      path = argv[++i];
    } else if ((!strcmp(arg, "-") || arg[0] != '-') && !path) {
      path = arg;
    } else {
      return die("unsupported ffprobe argument", arg);
    }
  }
  if (!path) {
    return die("ffprobe requires an input file", NULL);
  }
  report.entries = entries;
  if (probe_selection(&report, select))
    return die("unsupported ffprobe stream specifier", select);

  struct stat info;
  int regular = strcmp(path, "-") && !stat(path, &info) && S_ISREG(info.st_mode);
  if (regular && (!probe_demuxed(&report, path, NULL, 0, "mov") ||
                  !probe_demuxed(&report, path, NULL, 0, "wav")))
    return ferror(stdout) != 0;

  size_t size;
  uint8_t *input = read_file(path, &size);
  if (!input) {
    return die("cannot read", path);
  }
  if (!regular && size <= INT64_MAX &&
      (!probe_demuxed(&report, path, input, (int64_t)size, "mov") ||
       !probe_demuxed(&report, path, input, (int64_t)size, "wav"))) {
    free(input);
    return ferror(stdout) != 0;
  }
  cats_image image = {0};
  cats_audio audio = {0};
  cats_video video = {0};
  int kind = KIND_IMAGE, result = 0;
  const Codec *codec = decode_any(input, size, path, &image, &audio, &video, &kind, &result);
  if (!codec || result) {
    free(input);
    return die("cannot probe input", path);
  }

  const char *codec_name = codec->name, *format_name = codec->name;
  char pcm_codec[16];
  unsigned sample_bits = 0;
  cats_native_wav_info wav;
  if (!strcmp(codec_name, "wav") && !cats_native_wav_parse(input, size, &wav)) {
    sample_bits = wav.bits_per_sample;
    switch (wav.format) {
    case CATS_NATIVE_WAV_PCM:
      if (sample_bits == 8) {
        codec_name = "pcm_u8";
      } else {
        snprintf(pcm_codec, sizeof(pcm_codec), "pcm_s%ule", sample_bits);
        codec_name = pcm_codec;
      }
      break;
    case CATS_NATIVE_WAV_IEEE_FLOAT:
      snprintf(pcm_codec, sizeof(pcm_codec), "pcm_f%ule", sample_bits);
      codec_name = pcm_codec;
      break;
    case CATS_NATIVE_WAV_ALAW:
      codec_name = "pcm_alaw";
      break;
    case CATS_NATIVE_WAV_MULAW:
      codec_name = "pcm_mulaw";
      break;
    case CATS_NATIVE_WAV_IMA_ADPCM:
      codec_name = "adpcm_ima_wav";
      break;
    case CATS_NATIVE_WAV_MS_ADPCM:
      codec_name = "adpcm_ms";
      break;
    case CATS_NATIVE_WAV_GSM610:
      codec_name = "gsm_ms";
      break;
    }
  } else if (!strcmp(codec_name, "mpeg_audio")) {
    codec_name = format_name = "mp3";
  } else if (!strcmp(codec_name, "vorbis") || (size >= 4 && !memcmp(input, "OggS", 4))) {
    format_name = "ogg";
  } else if (!strcmp(codec_name, "jpeg")) {
    codec_name = "mjpeg";
  }
  free(input);

  char width[16], height[16], rate[16], channels[16], bits[16], raw_bits[16], duration[32], frames[32], fps[32];
  double seconds = kind == KIND_AUDIO && audio.sample_rate ? (double)audio.frames / audio.sample_rate :
                   kind == KIND_VIDEO && video.fps_num ? (double)video.frames * video.fps_den / video.fps_num : -1;
  snprintf(width, sizeof(width), "%u", kind == KIND_IMAGE ? image.width : video.width);
  snprintf(height, sizeof(height), "%u", kind == KIND_IMAGE ? image.height : video.height);
  snprintf(rate, sizeof(rate), "%u", audio.sample_rate);
  snprintf(channels, sizeof(channels), "%u", audio.channels);
  snprintf(bits, sizeof(bits), "%u", sample_bits);
  snprintf(raw_bits, sizeof(raw_bits), "%u", audio.bits);
  snprintf(duration, sizeof(duration), "%.6f", seconds);
  snprintf(frames, sizeof(frames), "%zu", video.frames);
  snprintf(fps, sizeof(fps), "%u/%u", video.fps_num, video.fps_den);
  int is_audio = kind == KIND_AUDIO;
  ProbeField stream_fields[] = {
    {"index", "0", 1}, {"codec_name", codec_name, 0}, {"codec_type", is_audio ? "audio" : "video", 0},
    {"width", is_audio ? NULL : width, 1}, {"height", is_audio ? NULL : height, 1},
    {"sample_rate", is_audio ? rate : NULL, 0}, {"channels", is_audio ? channels : NULL, 1},
    {"bits_per_sample", is_audio ? bits : NULL, 1}, {"r_frame_rate", kind == KIND_VIDEO ? fps : NULL, 0},
    {"avg_frame_rate", kind == KIND_VIDEO ? fps : NULL, 0}, {"duration", seconds < 0 ? NULL : duration, 0},
    {"nb_frames", kind == KIND_VIDEO ? frames : NULL, 0},
    {"bits_per_raw_sample", !strcmp(codec_name, "flac") ? raw_bits : NULL, 0}
  };
  probe_begin(&report);
  if (probe_selected(&report, 0, is_audio ? 'a' : 'v', 0))
    probe_stream(&report, stream_fields, sizeof stream_fields / sizeof *stream_fields);
  probe_finish(&report, path, 1, format_name, seconds, size <= INT64_MAX ? (int64_t)size : -1);
  cats_image_free(&image);
  cats_audio_free(&audio);
  cats_video_free(&video);
  return ferror(stdout) != 0;
}

static int mp4_map(AVFormatContext *input, int file, const char *const *maps, unsigned count,
                    int no_video, int no_audio, int *selected)
{
  if (!count) {
    unsigned tracks = 0;
    if (!no_video) {
      int index = av_find_best_stream(input, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
      if (index >= 0)
        selected[tracks++] = index;
    }
    if (!no_audio) {
      int index = av_find_best_stream(input, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
      if (index >= 0)
        selected[tracks++] = index;
    }
    return (int)tracks;
  }
  unsigned tracks = 0;
  for (unsigned i = 0; i < count; i++) {
    const char *spec = maps[i];
    char *file_end;
    long file_number = strtol(spec, &file_end, 10);
    if (file_end == spec || file_number < 0 || file_number >= 8 || (*file_end && *file_end != ':'))
      return AVERROR(EINVAL);
    if (file_number != file)
      continue;
    enum AVMediaType type = AVMEDIA_TYPE_UNKNOWN;
    int ordinal = -1;
    if (*file_end) {
      spec = file_end + 1;
      if (*spec == 'a' || *spec == 'v') {
        type = *spec++ == 'a' ? AVMEDIA_TYPE_AUDIO : AVMEDIA_TYPE_VIDEO;
        if (*spec && (*spec++ != ':' || !*spec))
          return AVERROR(EINVAL);
      } else if (!*spec) {
        return AVERROR(EINVAL);
      }
      if (*spec) {
        if (*spec < '0' || *spec > '9')
          return AVERROR(EINVAL);
        char *end;
        long number = strtol(spec, &end, 10);
        if (*end || number < 0 || number >= 128)
          return AVERROR(EINVAL);
        ordinal = (int)number;
      }
    }
    int relative = 0, matched = 0;
    for (unsigned k = 0; k < input->nb_streams; k++) {
      enum AVMediaType kind = input->streams[k]->codecpar->codec_type;
      if (type != AVMEDIA_TYPE_UNKNOWN && kind != type)
        continue;
      int index = type == AVMEDIA_TYPE_UNKNOWN ? (int)k : relative++;
      if (ordinal >= 0 && ordinal != index)
        continue;
      matched = 1;
      if ((kind == AVMEDIA_TYPE_VIDEO && no_video) || (kind == AVMEDIA_TYPE_AUDIO && no_audio))
        continue;
      if (tracks == 128)
        return AVERROR(EFBIG);
      selected[tracks++] = (int)k;
    }
    if (!matched)
      return AVERROR_STREAM_NOT_FOUND;
  }
  return (int)tracks;
}

/* -ss with stream copy: the video must start on a keyframe. Finds the last keyframe at or before
 * `start` (seconds) and how far its dts lies before its pts, so the output can start at 0. */
static int copy_scan_start(const char *input, unsigned flags, int video, double start, double *kf_pts, double *delay)
{
  *kf_pts = start;
  *delay = 0;
  if (video < 0)
    return 0;
  AVFormatContext *scan = avformat_alloc_context();
  AVPacket *pkt = av_packet_alloc();
  if (!scan || !pkt) {
    avformat_free_context(scan);
    av_packet_free(&pkt);
    return AVERROR(ENOMEM);
  }
  scan->flags |= flags;
  int err = avformat_open_input(&scan, input, av_find_input_format("mp4"), NULL);
  if (err < 0) {
    av_packet_free(&pkt);
    return err;
  }
  int found = 0;
  while (av_read_frame(scan, pkt) >= 0) {
    if (pkt->stream_index == video && (pkt->flags & AV_PKT_FLAG_KEY)) {
      const AVRational tb = scan->streams[video]->time_base;
      int64_t t = pkt->pts != AV_NOPTS_VALUE ? pkt->pts : pkt->dts;
      double pts = (double)t * tb.num / tb.den;
      if (found && pts > start + 1e-6) {
        av_packet_unref(pkt);
        break;
      }
      *kf_pts = pts;
      *delay = pkt->dts != AV_NOPTS_VALUE && pkt->pts != AV_NOPTS_VALUE ? (double)(pkt->pts - pkt->dts) * tb.num / tb.den : 0;
      found = 1;
    }
    av_packet_unref(pkt);
  }
  av_packet_free(&pkt);
  avformat_close_input(&scan);
  return 0;
}

#define COPY_MAX_INPUTS 8

static int copy_mp4(const char *const *inputs, unsigned nin, const char *output, const char *format, int overwrite,
                    const char *const *maps, unsigned map_count, int no_video, int no_audio, double start, double limit)
{
  if (!output || !strcmp(output, "-"))
    return die("MP4 stream copy requires local input and output paths", NULL);
  for (unsigned k = 0; k < nin; k++)
    if (!strcmp(inputs[k], "-"))
      return die("MP4 stream copy requires local input and output paths", NULL);
  const AVOutputFormat *muxer = av_guess_format(format, output, NULL);
  if (!muxer || strcmp(muxer->name, "mp4"))
    return die("stream copy requires MP4 output", output);
  struct stat info;
  if (!overwrite && !lstat(output, &info))
    return die("output exists (use -y)", output);

  AVFormatContext *source[COPY_MAX_INPUTS] = {0}, *target = NULL;
  AVPacket *pending[COPY_MAX_INPUTS] = {0};
  int have[COPY_MAX_INPUTS] = {0};
  struct { int in, stream; } track[128];
  int map_of[COPY_MAX_INPUTS][128];
  int tracks = 0, err = 0;
  char *temporary = NULL;
  int temporary_created = 0;
  for (unsigned k = 0; k < nin; k++)
    for (int j = 0; j < 128; j++)
      map_of[k][j] = -1;
  for (unsigned k = 0; k < map_count; k++) {
    char *e;
    long n = strtol(maps[k], &e, 10);
    if (e == maps[k] || n < 0 || n >= (long)nin) {
      err = AVERROR(EINVAL);
      goto done;
    }
  }
  int have_video = 0, have_audio = 0;
  for (unsigned k = 0; k < nin; k++) {
    source[k] = avformat_alloc_context();
    if (!source[k]) {
      err = AVERROR(ENOMEM);
      goto done;
    }
    if (map_count) /* explicit -map must not silently lose tracks; the default pick ignores unsupported ones */
      source[k]->flags |= AVFMT_FLAG_CATS_STRICT_TRACKS;
    err = avformat_open_input(&source[k], inputs[k], av_find_input_format("mp4"), NULL);
    if (err < 0) {
      goto done;
    }
    int sel[128];
    int n = mp4_map(source[k], (int)k, maps, map_count, no_video || (!map_count && have_video),
                    no_audio || (!map_count && have_audio), sel);
    if (n < 0) {
      err = n;
      goto done;
    }
    for (int j = 0; j < n; j++) {
      if (tracks == 128) {
        err = AVERROR(EFBIG);
        goto done;
      }
      enum AVMediaType t = source[k]->streams[sel[j]]->codecpar->codec_type;
      have_video |= t == AVMEDIA_TYPE_VIDEO;
      have_audio |= t == AVMEDIA_TYPE_AUDIO;
      map_of[k][sel[j]] = tracks;
      track[tracks].in = (int)k;
      track[tracks++].stream = sel[j];
    }
  }
  if (!tracks) {
    err = AVERROR_STREAM_NOT_FOUND;
    goto done;
  }
  err = avformat_alloc_output_context2(&target, muxer, NULL, output);
  if (err < 0)
    goto done;
  for (int i = 0; i < tracks; i++) {
    const AVStream *from = source[track[i].in]->streams[track[i].stream];
    AVStream *to = avformat_new_stream(target, NULL);
    if (!to) {
      err = AVERROR(ENOMEM);
      goto done;
    }
    err = avcodec_parameters_copy(to->codecpar, from->codecpar);
    if (err < 0)
      goto done;
    to->time_base = from->time_base;
    to->start_time = from->start_time;
    to->duration = from->duration;
  }
  double kf_pts = 0, kf_delay = 0;
  int video_track = -1;
  int started[128] = {0}, written[128] = {0};
  if (start > 0) {
    for (int i = 0; i < tracks; i++)
      if (source[track[i].in]->streams[track[i].stream]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO && video_track < 0)
        video_track = i;
    if (video_track >= 0) {
      int in = track[video_track].in;
      err = copy_scan_start(inputs[in], source[in]->flags & AVFMT_FLAG_CATS_STRICT_TRACKS, track[video_track].stream,
                            start, &kf_pts, &kf_delay);
      if (err < 0)
        goto done;
    }
  }
  for (unsigned k = 0; k < nin; k++) {
    pending[k] = av_packet_alloc();
    if (!pending[k]) {
      err = AVERROR(ENOMEM);
      goto done;
    }
  }
  size_t size = strlen(output) + sizeof ".cats-XXXXXX";
  temporary = malloc(size);
  if (!temporary) {
    err = AVERROR(ENOMEM);
    goto done;
  }
  snprintf(temporary, size, "%s.cats-XXXXXX", output);
  int fd = mkstemp(temporary);
  if (fd < 0) {
    err = AVERROR(errno);
    goto done;
  }
  temporary_created = 1;
  if (close(fd)) {
    err = AVERROR(errno);
    goto done;
  }
  err = avio_open(&target->pb, temporary, AVIO_FLAG_WRITE);
  if (err < 0 || (err = avformat_write_header(target, NULL)) < 0)
    goto done;
  for (;;) {
    /* take the next packet of a selected stream from the input whose pending packet is earliest */
    int best = -1;
    double best_sec = 0;
    for (unsigned k = 0; k < nin; k++) {
      while (!have[k]) {
        int r = av_read_frame(source[k], pending[k]);
        if (r == AVERROR_EOF)
          break;
        if (r < 0) {
          err = r;
          goto done;
        }
        if (map_of[k][pending[k]->stream_index] < 0) {
          av_packet_unref(pending[k]);
          continue;
        }
        have[k] = 1;
      }
      if (!have[k])
        continue;
      const AVRational tb = source[k]->streams[pending[k]->stream_index]->time_base;
      int64_t t = pending[k]->dts != AV_NOPTS_VALUE ? pending[k]->dts : pending[k]->pts;
      double sec = t == AV_NOPTS_VALUE ? 0 : (double)t * tb.num / tb.den;
      if (best < 0 || sec < best_sec) {
        best = (int)k;
        best_sec = sec;
      }
    }
    if (best < 0)
      break;
    AVPacket *pkt = pending[best];
    have[best] = 0;
    int i = map_of[best][pkt->stream_index];
    const AVRational tb = source[best]->streams[pkt->stream_index]->time_base;
    int64_t t = pkt->pts != AV_NOPTS_VALUE ? pkt->pts : pkt->dts;
    double sec = t == AV_NOPTS_VALUE ? 0 : (double)t * tb.num / tb.den;
    if (start > 0 && t != AV_NOPTS_VALUE) {
      if (i == video_track && !started[i]) {
        if (!(pkt->flags & AV_PKT_FLAG_KEY) || sec < kf_pts - 1e-6) {
          av_packet_unref(pkt);
          continue;
        }
        started[i] = 1;
      } else if (sec < kf_pts - 1e-6) {
        av_packet_unref(pkt);
        continue;
      }
      int64_t shift = (int64_t)llround((kf_delay - kf_pts) * tb.den / tb.num);
      if (pkt->pts != AV_NOPTS_VALUE)
        pkt->pts += shift;
      if (pkt->dts != AV_NOPTS_VALUE)
        pkt->dts += shift;
      sec -= kf_pts;
    }
    if (limit >= 0 && t != AV_NOPTS_VALUE && sec >= limit) {
      av_packet_unref(pkt);
      continue;
    }
    if (start > 0 && !written[i]) {
      /* the input's stream times no longer apply after seeking: start at the first packet */
      written[i] = 1;
      target->streams[i]->start_time = pkt->pts;
      target->streams[i]->duration = 0;
    }
    pkt->stream_index = i;
    err = av_interleaved_write_frame(target, pkt);
    av_packet_unref(pkt);
    if (err < 0)
      goto done;
  }
  if ((err = av_write_trailer(target)) < 0 || (err = avio_closep(&target->pb)) < 0)
    goto done;
  if ((overwrite ? rename(temporary, output) : link(temporary, output)) < 0)
    err = AVERROR(errno);

done:
  if (target)
    avio_closep(&target->pb);
  if (temporary_created)
    unlink(temporary);
  free(temporary);
  for (unsigned k = 0; k < nin; k++) {
    av_packet_free(&pending[k]);
    avformat_close_input(&source[k]);
  }
  avformat_free_context(target);
  if (err < 0) {
    char message[AV_ERROR_MAX_STRING_SIZE];
    av_strerror(err, message, sizeof message);
    return die("MP4 stream copy failed", message);
  }
  return 0;
}

/* ffmpeg options that do not change the result here. Those with a value consume it. */
static int ignored_option(const char *s, int *takes_value, int *warn)
{
  static const char *const quiet[] = {"-threads", "-preset", "-crf", "-tune", "-profile", "-profile:v", "-level",
      "-vsync", "-fps_mode", "-movflags", "-map_metadata", "-map_chapters", "-metadata", "-metadata:s",
      "-metadata:s:a", "-metadata:s:v", "-strict", "-async", "-analyzeduration", "-probesize", "-fflags",
      "-thread_queue_size", "-max_muxing_queue_size", "-avoid_negative_ts", "-bufsize", "-maxrate", "-minrate",
      "-g", "-bf", "-aspect", "-disposition", "-hwaccel", "-filter_threads", "-flags", "-id3v2_version", NULL};
  static const char *const lossy[] = {"-b:v", "-vb", "-sample_fmt", "-channel_layout",
      "-itsoffset", "-stream_loop", "-aq", "-ac:a", NULL};
  static const char *const flags[] = {"-nostats", "-stats", "-sn", "-dn", "-copyts", "-shortest", "-ignore_unknown",
      "-benchmark", "-report", "-xerror", "-bitexact", NULL};
  for (int i = 0; quiet[i]; i++)
    if (!strcmp(s, quiet[i])) { *takes_value = 1; *warn = 0; return 1; }
  for (int i = 0; lossy[i]; i++)
    if (!strcmp(s, lossy[i])) { *takes_value = 1; *warn = 1; return 1; }
  for (int i = 0; flags[i]; i++)
    if (!strcmp(s, flags[i])) { *takes_value = 0; *warn = 0; return 1; }
  return 0;
}

int main(int argc, char **argv)
{
  const char *program = strrchr(argv[0], '/');
  program = program ? program + 1 : argv[0];
  if (!strcmp(program, "ffprobe") || !strcmp(program, "cats-ffprobe")) {
    return probe_main(argc, argv);
  }
  const char *inputs[COPY_MAX_INPUTS], *in = NULL, *outp = NULL, *fopt = NULL, *audio_encoder = NULL, *video_encoder = NULL;
  unsigned nin = 0;
  const char *size_opt = NULL, *rate_opt = NULL, *pix_opt = NULL;
  char vf_buf[512];
  int audio_only = 0, no_audio = 0, copy = 0, acopy = 0, vcopy = 0;
  const char *maps[128];
  unsigned map_count = 0;
  const char *video_filters = NULL, *audio_filters = NULL;
  int i, yes = 0;
  unsigned ar = 0, ac = 0;
  double ss = 0, tt = -1;
  size_t maxframes = 0;
  cats_options opt;
  memset(&opt, 0, sizeof opt);
  for (i = 1; i < argc; i++) {
    const char *s = argv[i];
    int more = i + 1 < argc;
    if (!strcmp(s, "-i") && more) {
      in = argv[++i];
      if (nin < COPY_MAX_INPUTS)
        inputs[nin++] = in;
      else
        return die("too many inputs", NULL);
    } else if (!strcmp(s, "-f") && more) {
      fopt = argv[++i];
    } else if (!strcmp(s, "-y")) {
      yes = 1;
    } else if (!strcmp(s, "-n") || !strcmp(s, "-hide_banner") || !strcmp(s, "-nostdin")) {
    } else if ((!strcmp(s, "-loglevel") || !strcmp(s, "-v")) && more) {
      i++;
    } else if ((!strcmp(s, "-c") || !strcmp(s, "-codec")) && more && !strcmp(argv[i + 1], "copy")) {
      copy = 1;
      i++;
    } else if ((!strcmp(s, "-c:a") || !strcmp(s, "-codec:a") || !strcmp(s, "-acodec")) && more && !strcmp(argv[i + 1], "copy")) {
      acopy = 1;
      i++;
    } else if ((!strcmp(s, "-c:v") || !strcmp(s, "-codec:v") || !strcmp(s, "-vcodec")) && more && !strcmp(argv[i + 1], "copy")) {
      vcopy = 1;
      i++;
    } else if (!strcmp(s, "-map") && more && map_count < sizeof maps / sizeof *maps) {
      maps[map_count++] = argv[++i];
    } else if (!strcmp(s, "-an")) {
      no_audio = 1;
    } else if ((!strcmp(s, "-c:a") || !strcmp(s, "-codec:a") || !strcmp(s, "-acodec")) && more) {
      audio_encoder = argv[++i];
    } else if ((!strcmp(s, "-c:v") || !strcmp(s, "-codec:v") || !strcmp(s, "-vcodec")) && more) {
      video_encoder = argv[++i];
    } else if (!strcmp(s, "-vn")) {
      audio_only = 1;
    } else if (!strcmp(s, "-ar") && more) {
      ar = (unsigned)atoi(argv[++i]);
    } else if (!strcmp(s, "-ac") && more) {
      ac = (unsigned)atoi(argv[++i]);
    } else if ((!strcmp(s, "-frames:v") || !strcmp(s, "-vframes")) && more) {
      maxframes = (size_t)atoi(argv[++i]);
      cats_avc_set_limit(tt > 0 ? ss + tt : 0, ss > 0 ? 0 : maxframes);
    } else if (!strcmp(s, "-ss") && more) {
      ss = atof(argv[++i]);
      cats_avc_set_limit(tt > 0 ? ss + tt : 0, ss > 0 ? 0 : maxframes);
    } else if (!strcmp(s, "-t") && more) {
      tt = atof(argv[++i]);
      cats_avc_set_limit(tt > 0 ? ss + tt : 0, ss > 0 ? 0 : maxframes);
    } else if ((!strcmp(s, "-q") || !strcmp(s, "-q:v") || !strcmp(s, "-q:a") || !strcmp(s, "-qscale:v")) && more) {
      opt.quality = atoi(argv[++i]);
    } else if ((!strcmp(s, "-b:a") || !strcmp(s, "-ab")) && more) {
      const char *value = argv[++i];
      if (parse_bitrate(value, &opt.bitrate)) {
        return die("invalid audio bitrate", value);
      }
    } else if (!strcmp(s, "-s") && more) {
      size_opt = argv[++i];
    } else if (!strcmp(s, "-r") && more) {
      rate_opt = argv[++i];
    } else if (!strcmp(s, "-pix_fmt") && more) {
      pix_opt = argv[++i];
    } else if ((!strcmp(s, "-vf") || !strcmp(s, "-filter:v")) && more) {
      video_filters = argv[++i];
    } else if ((!strcmp(s, "-af") || !strcmp(s, "-filter:a")) && more) {
      audio_filters = argv[++i];
    } else if (!strcmp(s, "-filters")) {
      const AVFilter *filter = NULL;
      while ((filter = avfilter_next(filter)))
        printf(" %-12s %s\n", filter->name, filter->description);
      return 0;
    } else if (!strcmp(s, "-formats") || !strcmp(s, "-codecs")) {
      list_formats();
      return 0;
    } else if (!strcmp(s, "-version")) {
      puts(VERSION);
      return 0;
    } else if (!strcmp(s, "-h") || !strcmp(s, "-help") || !strcmp(s, "--help")) {
      usage();
      return 0;
    } else if (s[0] == '-' && s[1] && strcmp(s, "-")) {
      int takes_value, warn;
      if (!ignored_option(s, &takes_value, &warn))
        return die("unknown option", s);
      if (takes_value && !more)
        return die("missing value for option", s);
      if (warn)
        fprintf(stderr, "cats-ffmpeg: warning: %s %s is not supported and was ignored\n", s, takes_value ? argv[i + 1] : "");
      if (takes_value)
        i++;
    } else {
      outp = s;
    }
  }
  if (!in) {
    usage();
    return 1;
  }
  if (!copy && (acopy || vcopy)) {
    /* per-stream copy is possible when no other stream would have to be re-encoded */
    int audio_ok = acopy || no_audio, video_ok = vcopy || audio_only;
    if (!audio_ok || !video_ok)
      return die("-c:a/-c:v copy cannot be mixed with re-encoding of the other stream (use -c copy, -an or -vn)", NULL);
    copy = 1;
  }
  if (nin > 1 && !copy)
    return die("multiple inputs are supported only with stream copy (-c copy)", NULL);
  if (copy) {
    if (audio_encoder || video_encoder || audio_filters || video_filters || ac || ar || maxframes ||
        opt.quality || opt.bitrate)
      return die("unsupported option for MP4 stream copy", NULL);
    return copy_mp4(inputs, nin, outp, fopt, yes, maps, map_count, audio_only, no_audio, ss, tt);
  }
  /* A single input with "-map 0..." selects what is converted anyway. */
  for (unsigned m = 0; m < map_count; m++)
    if (maps[m][0] != '0')
      return die("stream mapping requires -c copy", NULL);
  {
    size_t n = 0, on = 0;
    uint8_t *data = read_file(in, &n), *ob = NULL;
    const Codec *dc, *oc;
    int kind = KIND_IMAGE, rc, okind;
    audio_encode_fn encode_audio = NULL;
    cats_image im;
    cats_audio au;
    cats_video vi;
    if (!data) {
      return die("cannot read", in);
    }
    memset(&im, 0, sizeof im);
    memset(&au, 0, sizeof au);
    memset(&vi, 0, sizeof vi);
    {
      const Codec *pc = fopt ? by_name(fopt) : by_ext(outp);
      prefer_kind = no_audio ? KIND_VIDEO : audio_only ? KIND_AUDIO : pc ? (kind_of(pc) == KIND_AUDIO ? KIND_AUDIO : KIND_VIDEO) : 0;
    }
    dc = decode_any(data, n, in, &im, &au, &vi, &kind, &rc);
    free(data);
    if (!dc) {
      return die("unknown input format", in);
    }
    if (rc) {
      return die("decode failed", in);
    }
    if (outp && fopt && !strcmp(fopt, "null"))
      return 0; /* -f null: decode only */
    if (!outp) {
      printf("Input '%s' (%s, %zu bytes)\n", in, dc->name, n);
      if (kind == KIND_AUDIO) {
        printf("  Audio: %u Hz, %u ch, %u bit, %zu frames, %.3f s\n", au.sample_rate, au.channels, au.bits, au.frames,
               au.sample_rate ? (double)au.frames / au.sample_rate : 0.0);
      } else if (kind == KIND_VIDEO) {
        printf("  Video: %ux%u, %zu frames, %.3f fps, %.3f s\n", vi.width, vi.height, vi.frames, (double)vi.fps_num / vi.fps_den,
               (double)vi.frames * vi.fps_den / vi.fps_num);
      } else {
        printf("  Image: %ux%u\n", im.width, im.height);
      }
      return 0;
    }
    if (fopt && !strcmp(fopt, "adts")) {
      fopt = "aac";
    } else if (fopt && !strcmp(fopt, "ipod")) {
      fopt = "m4a";
    }
    oc = fopt ? by_name(fopt) : by_ext(outp);
    if (!oc) {
      return die("unknown output format", fopt ? fopt : outp);
    }
    if (kind == KIND_AUDIO && oc->venc == cats_h264_mp4_video_encode && (!fopt || !strcmp(fopt, "mp4"))) {
      oc = by_name("alac");
    }
    okind = kind_of(oc);
    if (video_encoder) {
      const Codec *selected = by_name(!strcmp(video_encoder, "libx264") ? "h264" : video_encoder);
      if (!selected || (!selected->venc && !selected->ienc)) {
        return die("unknown video encoder", video_encoder);
      }
      if (selected != oc && !(selected->ienc && oc->ienc && selected->idec == oc->idec) &&
          !(selected->venc == cats_h264_video_encode && oc->venc == cats_h264_mp4_video_encode)) {
        return die("video encoder does not match output format", video_encoder);
      }
    }
    if ((okind == KIND_AUDIO) != (kind == KIND_AUDIO)) {
      return die("cannot convert between audio and picture formats", NULL);
    }
    if ((audio_only || audio_encoder) && okind != KIND_AUDIO) {
      return die("audio output required", outp);
    }
    if (okind == KIND_AUDIO) {
      encode_audio = oc->aenc;
      if (audio_encoder) {
        const Codec *selected = audio_encoder_by_name(audio_encoder);
        if (!selected) {
          return die("unknown audio encoder", audio_encoder);
        }
        if (oc->aenc == cats_alac_audio_encode && selected->aenc == cats_aac_audio_encode) {
          encode_audio = cats_aac_m4a_audio_encode;
        } else if (selected != oc) {
          return die("audio encoder does not match output format", audio_encoder);
        }
      }
    }
    if (!yes && strcmp(outp, "-")) {
      FILE *t = fopen(outp, "rb");
      if (t) {
        fclose(t);
        return die("output exists (use -y)", outp);
      }
    }
    if ((kind == KIND_AUDIO && video_filters) || (kind != KIND_AUDIO && audio_filters)) {
      cats_image_free(&im);
      cats_audio_free(&au);
      cats_video_free(&vi);
      return die("filter media type does not match input", NULL);
    }
    if (kind == KIND_AUDIO) {
      if (ss > 0 || tt >= 0) {
        audio_trim(&au, ss, tt);
      }
      if (audio_filters && (rc = filter_audio(&au, audio_filters)) < 0) {
        cats_audio_free(&au);
        return filter_error(audio_filters, rc);
      }
      if (audio_channels(&au, ac) || audio_resample(&au, ar)) {
        return die("audio filter failed", NULL);
      }
      rc = encode_audio(&au, &opt, &ob, &on);
    } else {
      /* picture kinds: image <-> video. An image is a one-frame video. */
      if (kind == KIND_IMAGE) {
        vi.width = im.width;
        vi.height = im.height;
        vi.fps_num = 25;
        vi.fps_den = 1;
        vi.frames = 1;
        vi.rgba = im.rgba;   /* ownership moves to vi */
        im.rgba = NULL;
      }
      if (ss > 0 || tt >= 0 || maxframes) {
        double fps = (double)vi.fps_num / vi.fps_den;
        size_t first = (size_t)(ss * fps + 0.5), count = tt >= 0 ? (size_t)(tt * fps + 0.5) : vi.frames;
        if (maxframes && maxframes < count) {
          count = maxframes;
        }
        video_trim(&vi, first, count);
      }
      if (!vi.frames) {
        return die("no frames left after trimming", NULL);
      }
      if (size_opt || pix_opt) {
        unsigned w, h;
        char tail;
        size_t used = 0;
        vf_buf[0] = 0;
        if (video_filters)
          used = (size_t)snprintf(vf_buf, sizeof vf_buf, "%s", video_filters);
        if (size_opt) {
          if (sscanf(size_opt, "%ux%u%c", &w, &h, &tail) != 2 || !w || !h)
            return die("invalid -s size (use WxH)", size_opt);
          used += (size_t)snprintf(vf_buf + used, sizeof vf_buf - used, "%sscale=%u:%u", used ? "," : "", w, h);
        }
        if (pix_opt) {
          /* pixels are RGBA internally; formats that lose information are applied, lossless ones are no-ops */
          if (!strcmp(pix_opt, "gray") || !strcmp(pix_opt, "gray8") || !strcmp(pix_opt, "gray16le") ||
              !strcmp(pix_opt, "monow") || !strcmp(pix_opt, "monob"))
            used += (size_t)snprintf(vf_buf + used, sizeof vf_buf - used, "%sformat=%s,format=rgba", used ? "," : "",
                                     !strncmp(pix_opt, "mono", 4) ? "gray" : pix_opt);
          else if (strcmp(pix_opt, "rgba") && strcmp(pix_opt, "rgb24") && strcmp(pix_opt, "bgr24") &&
                   strcmp(pix_opt, "bgra") && strncmp(pix_opt, "yuv", 3) && strncmp(pix_opt, "yuvj", 4))
            return die("unsupported -pix_fmt", pix_opt);
        }
        if (used >= sizeof vf_buf)
          return die("filter chain too long", NULL);
        video_filters = vf_buf[0] ? vf_buf : NULL;
      }
      if (video_filters && (rc = filter_video(&vi, video_filters)) < 0) {
        cats_video_free(&vi);
        return filter_error(video_filters, rc);
      }
      if (rate_opt) {
        unsigned num = 0, den = 1;
        double f = 0;
        if (sscanf(rate_opt, "%u/%u", &num, &den) != 2 || !num || !den) {
          f = atof(rate_opt);
          if (!(f > 0 && f < 1000))
            return die("invalid -r rate", rate_opt);
          if (fabs(f - 23.976) < 1e-3 || fabs(f - 29.97) < 1e-3 || fabs(f - 59.94) < 1e-3) {
            num = (unsigned)floor(f + 0.5) * 1000; /* NTSC rates: 24000/1001, 30000/1001, 60000/1001 */
            den = 1001;
          } else {
            num = (unsigned)floor(f * 1000 + 0.5);
            den = 1000;
          }
        }
        if (vi.frames > 1 && (vi.fps_num != num || vi.fps_den != den)) {
          double in_fps = (double)vi.fps_num / vi.fps_den, out_fps = (double)num / den;
          size_t count = (size_t)floor((double)vi.frames / in_fps * out_fps + 0.5);
          size_t fsize = (size_t)vi.width * vi.height * 4;
          if (!count)
            count = 1;
          uint8_t *np = malloc(count * fsize + 4);
          if (!np)
            return die("out of memory", NULL);
          for (size_t k = 0; k < count; k++) {
            size_t src = (size_t)floor((double)k / out_fps * in_fps + 1e-9);
            if (src >= vi.frames)
              src = vi.frames - 1;
            memcpy(np + k * fsize, vi.rgba + src * fsize, fsize);
          }
          free(vi.rgba);
          vi.rgba = np;
          vi.frames = count;
        }
        vi.fps_num = num;
        vi.fps_den = den;
      }
      if (okind == KIND_IMAGE) {
        if (vi.frames > 1 && oc->ienc == cats_gif_image_encode) {
          oc = by_name("gif_anim");
        } else if (vi.frames > 1 && (dc->vdec == cats_gif_video_decode || dc->vdec == cats_apng_video_decode)) {
          vi.frames = 1; /* still from an animated image */
        }
        if (vi.frames != 1 && oc->ienc) {
          return die("image output needs a single frame (use -frames:v 1)", NULL);
        }
        if (oc->venc) {
          rc = oc->venc(&vi, &opt, &ob, &on);
        } else {
          im.width = vi.width;
          im.height = vi.height;
          im.rgba = vi.rgba;
          vi.rgba = NULL;
          rc = oc->ienc(&im, &opt, &ob, &on);
        }
      } else {
        rc = oc->venc(&vi, &opt, &ob, &on);
      }
    }
    if (rc) {
      return die(rc == CATS_ERR_UNSUPPORTED ? "output codec cannot encode" : "encode failed", outp);
    }
    if (write_file(outp, ob, on)) {
      return die("cannot write", outp);
    }
    fprintf(stderr, "%s -> %s (%zu bytes)\n", dc->name, oc->name, on);
    cats_free(ob);
    cats_image_free(&im);
    cats_audio_free(&au);
    cats_video_free(&vi);
  }
  return 0;
}
