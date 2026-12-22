/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * lmplayer: media player with a luna-ui (HTML/CSS + OpenGL) front end.
 * Decoding uses the CATS decoders (libcats), audio output is lmaudio.h (ALSA).
 * No SDL2.
 *
 * Build:
 *   cc -O2 -std=gnu11 -Ilibs/include -I$LUNA_UI -I$SLIBS lmplayer.c -o lmplayer \
 *      libs/build/libcats_media.so $(pkg-config --cflags --libs glfw3 alsa) -lGL -lm -lpthread
 *
 * Usage: lmplayer [files...]     (files can also be dropped on the window)
 * Keys:  Space play/pause  Left/Right seek 5s  Up/Down volume  N/P next/prev
 *        L loop  F fullscreen (Esc leaves it)  M mute  D DoP  Q/Esc quit
 * Right click: context menu.
 * Sound button: volume, mute and output device (LMPLAYER_ALSA_DEVICE sets the initial one).
 *
 * Bit-perfect playback: choose a "hw:" device and leave the volume at 100%. Lossless files (wav, flac, alac, wavpack,
 * tta, caf ...) then reach the converter unchanged at their own rate; the status line says "bit-perfect". Lossy
 * formats are decoded to 24 bits or float. "default" goes through the sound server, which may convert.
 *
 * DSD (dsf / dff) is converted to 24-bit PCM, or sent as it is with DoP (DSD over PCM) when that is switched on in
 * the context menu, with the D key or with LMPLAYER_DOP=1. DoP needs a converter that understands it, a "hw:" device
 * running at 1/16 of the DSD rate and the volume at 100%; otherwise the PCM conversion is used. LMPLAYER_DOP=force
 * accepts devices that are not "hw:" (they must pass the samples through untouched).
 */

#define _GNU_SOURCE
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define CATS_AUDIO_DECODE_BITS 24   /* lossy decoders compiled in here keep 24 bits */
#include "libcats/codec.h"
#include "cats_aac.h"  /* cats_m4s_audio: streaming m4a/mp4 AAC */
#include "cats_avc.h"  /* cats_m4s_video: streaming mp4 AVC */
#include "cats_ogm.h"
#include "cats_m4vs.h" /* cats_m4vs: streaming mp4 MPEG-4 Part 2 */
#include "cats_vorbis.h" /* cats_mkva: streaming Vorbis in webm/mkv */
#include "cats_vpx.h"  /* cats_vpxs: streaming webm/ivf VP8/VP9 */
#include "cats_av1s.h" /* cats_av1s: streaming mp4/webm/ivf AV1 */
#include "cats_hevcs.h" /* cats_hevcs: streaming mp4/mkv/ts/annexb HEVC (I/P/B) */
#include "cats_mkv.h"  /* Matroska + FLV demux (H.264 + AAC) */
#include "cats_ts.h"   /* MPEG-2 transport stream demux (H.264 + ADTS AAC) */
#include "cats_gif.h"  /* animated GIF -> video frames */
#include "cats_asf.h"
#include "cats_wmvs.h"
#include "cats_wmapa.h" /* WMA Professional audio in asf */ /* asf/wmv: WMV3 (Windows Media Video 9) video */
#include "cats_avi.h"  /* cats_avis: AVI demux + MS-MPEG4 v3 (DivX 3) video, mp3 / ac3 / pcm audio */
#include "cats_mpeg_audio.h"
#include "cats_ac3.h"
#define XA_DECODE_MP3 cats_mpeg_audio_audio_decode24
#define XA_DECODE_AAC cats_aac_audio_decode
#define XA_DECODE_AC3 cats_ac3_audio_decode
#define XA_DECODE_EAC3 cats_eac3_audio_decode
#define XA_WITH_OPUS   /* native CELT/SILK decoder: Ogg Opus streams packet by packet */
#include "lmstream.h" /* xa_*: incremental wav / flac / mp3 / adts / ogg opus */
#include "lmaudio.h"  /* ALSA output, resampler, dither */

#define LUNA_UI_IMPLEMENTATION
#include "luna-ui.h"

/* ------------------------------------------------------------------ decode */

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

static uint8_t *lm_read_file(const char *path, size_t *size)
{
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (n < 0) { fclose(f); return NULL; }
  uint8_t *buf = malloc((size_t)n + 1);
  if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); fclose(f); return NULL; }
  fclose(f);
  *size = (size_t)n;
  return buf;
}

static void free_media(MediaKind kind, Media *m)
{
  switch (kind) {
  case MEDIA_audio: cats_audio_free(&m->audio); break;
  case MEDIA_video: cats_video_free(&m->video); break;
  case MEDIA_image: cats_image_free(&m->image); break;
  }
}

static int decode_any(MediaKind kind, const uint8_t *data, size_t size, const char *name, Media *out)
{
  const char *ext = strrchr(name, '.');
  for (size_t i = 0; i < sizeof(decoders) / sizeof(*decoders); ++i) {
    const Decoder *d = &decoders[i];
    if (d->kind != kind || !strcmp(d->name, "aac_m4a") || !strcmp(d->name, "h264_mp4") ||
        (!strcmp(d->name, "tga") && (!ext || strcasecmp(ext, ".tga"))))
      continue;
    Media m = {0};
    int (*wide)(const uint8_t *, size_t, cats_audio *) =     /* the shared library rounds these to 16 bits */
      !strcmp(d->name, "mp3") ? cats_mpeg_audio_audio_decode24 : !strcmp(d->name, "aac") ? cats_aac_audio_decode :
      !strcmp(d->name, "vorbis") ? cats_vorbis_audio_decode : !strcmp(d->name, "ac3") ? cats_ac3_audio_decode :
      !strcmp(d->name, "eac3") ? cats_eac3_audio_decode : NULL;
    if ((wide ? wide(data, size, &m.audio) : d->decode(data, size, &m)) == CATS_OK) { *out = m; return 0; }
    free_media(kind, &m);
  }
  return -1;
}

/* ---- animated GIF as an in-memory video ----
 * Frames are composed on a canvas by cats_gif; the per-frame delays (1/100 s) are put on a fixed frame rate by
 * repeating frames to the greatest common delay (a 0/1 cs delay counts as 10 cs, as browsers do). */
typedef struct { uint8_t *rgba; size_t n, cap, fb; uint16_t *delay; } GifAcc;

static int gif_frame_cb(void *user, const cats_gif_info_v1751 *info, const cats_gif_frame_v1751 *f, const uint8_t *canvas, size_t bytes)
{
  GifAcc *a = user;
  (void)info;
  if (a->n == a->cap) {
    size_t nc = a->cap ? a->cap * 2 : 64;
    uint8_t *nr = realloc(a->rgba, nc * bytes);
    uint16_t *nd = realloc(a->delay, nc * sizeof *nd);
    if (nr) a->rgba = nr;
    if (nd) a->delay = nd;
    if (!nr || !nd) return -1;
    a->cap = nc;
  }
  memcpy(a->rgba + a->n * bytes, canvas, bytes);
  a->delay[a->n] = f->delay_centiseconds < 2 ? 10 : f->delay_centiseconds;
  a->fb = bytes;
  a->n++;
  return 0;
}

static unsigned gcd_u(unsigned a, unsigned b) { while (b) { unsigned t = a % b; a = b; b = t; } return a; }

static int gif_video(const uint8_t *data, size_t size, cats_video *out)
{
  GifAcc a = {0};
  cats_gif_info_v1751 info;
  if (size < 14 || memcmp(data, "GIF8", 4)) return -1;
  memset(&info, 0, sizeof info);
  int rc = cats_gif_decode_rgba_animation_v1751(data, size, 0, 0, gif_frame_cb, &a, &info);
  if (rc < 0 || a.n < 2 || !a.fb) { free(a.rgba); free(a.delay); return -1; }
  unsigned tick = 0;
  for (size_t i = 0; i < a.n; ++i) tick = gcd_u(tick, a.delay[i]);
  if (!tick) tick = 10;
  size_t total = 0;
  for (size_t i = 0; i < a.n; ++i) total += a.delay[i] / tick;
  if (total != a.n) {                                    /* variable delays: repeat frames */
    if (total > 200000 || total * a.fb > ((size_t)1 << 31)) { free(a.rgba); free(a.delay); return -1; }
    uint8_t *e = malloc(total * a.fb);
    if (!e) { free(a.rgba); free(a.delay); return -1; }
    size_t k = 0;
    for (size_t i = 0; i < a.n; ++i)
      for (unsigned r = 0; r < a.delay[i] / tick; ++r) memcpy(e + k++ * a.fb, a.rgba + i * a.fb, a.fb);
    free(a.rgba);
    a.rgba = e;
  }
  free(a.delay);
  out->width = info.width; out->height = info.height;
  out->fps_num = 100; out->fps_den = tick;
  out->frames = total;
  out->rgba = a.rgba;
  return 0;
}

/* ------------------------------------------------------------------ state */

#define MAX_LIST 256
#define PCM_CHUNK 1024   /* frames per write at up to 48 kHz; grows with the rate */
#define PCM_CHUNK_MAX 8192
#define VB_N 12   /* video decode-ahead frames (~400 ms at 30 fps): absorbs slow IDR / heavy frames */

typedef struct {
  /* media (owned by main thread; audio fields read by the audio thread under lock) */
  cats_audio audio;
  cats_video video;
  cats_image image;
  int has_audio, has_video, has_image;

  /* playlist */
  char *list[MAX_LIST];
  int list_n, cur;

  /* transport */
  int playing, loop, volume;       /* volume 0..100 */
  double clock_pos;                /* wall clock position when no audio */
  double clock_t0;                 /* monotonic time of last clock update */
  double duration;
  int dragging;                    /* 0 none, 1 seek, 2 volume */
  int quit;

  /* audio thread */
  pthread_t thread;
  pthread_mutex_t lock;
  pthread_mutex_t wlock;           /* held while the audio thread is inside lmo_write */
  LMOut out;
  int pcm_open;
  unsigned rate;                   /* rate ALSA actually selected */
  double wpos;                     /* next source audio frame (fractional while resampling) */
  int flush;
  int audio_run;
  int audio_ok;
  int dop;                         /* DSD over PCM: 0 off, 1 on hw: devices, 2 on any device */
  int dop_any;                     /* LMPLAYER_DOP=force */
  int dop_want, dop_on;            /* asked for at the last audio_open / in use; the device rate is then dsd_rate / 16 */
  int noaudio;                     /* audio device unavailable: use the wall clock */

  /* streaming (mp4/m4a): decoded incrementally by two worker threads */
  cats_m4s_audio *sa;
  cats_m4s_video *sv;
  cats_mkva *wa;                   /* webm/mkv Vorbis audio, alternative to sa */
  cats_vpxs *wv;                   /* webm/ivf video (VP8/VP9), alternative to sv */
  cats_av1s *av;                   /* mp4/webm/ivf AV1, alternative to sv */
  cats_hevcs *hv;                  /* HEVC (mp4/mkv/ts/annexb), alternative to sv */
  cats_avis *iv;                   /* avi (MS-MPEG4 v3), alternative to sv */
  cats_wmvs *wm;                   /* asf/wmv (WMV3), alternative to sv */
  cats_wmapa *wp;                  /* asf/wma/wmv WMA Pro audio, alternative to sa */
  cats_m4vs *mv;                   /* mp4 MPEG-4 Part 2 (mp4v), alternative to sv */
  XA *xa;                          /* wav/flac/mp3/adts audio, alternative to sa/wa */
  uint8_t *abuf;                   /* avi: concatenated audio stream that xa reads from */
  const uint8_t *map;
  size_t map_n;
  int astream, vstream, srun;
  pthread_t athr, vthr;
  int athr_on, vthr_on;
  void *ring;                      /* decoded audio ahead of the play position (guarded by lock) */
  LMSrcKind ring_kind;             /* int32 for lossless sources, else float32 */
  size_t ring_R;
  uint64_t ring_lo, ring_w, sgen;  /* the ring holds frames of [ring_lo, ring_w) */
  int ring_end;                    /* the decoder has nothing after ring_w */
  pthread_mutex_t vlock;
  pthread_cond_t vcond;
  uint8_t *vb[VB_N];                /* decode-ahead ring: slot = frame % VB_N */
  int64_t vidx[VB_N];               /* frame held by each slot, -1 empty */
  int v_have;
  int64_t vreq, vnext;
  int vjump;                        /* vnext is a keyframe ahead of the UI (decoder was too slow) */

  /* ui */
  int e_ctx, ctx_shown, ctx_act[24], ctx_n;
  int fullscreen, snd_shown, e_snd, e_vpct, e_sndlist, e_controls, e_statusbar, e_side, e_sound;
  char dev[128];                   /* ALSA output PCM name, or "off" */
  int muted, list_shown, e_mute, e_lst, e_stage, e_screen, e_seek, e_fill, e_vol, e_volfill, e_title, e_time, e_list, e_play, e_loop, e_status;
  int shown_frame;                 /* video frame index shown, -1 none */
  int tex_w, tex_h;
  float stage_w, stage_h;
  int layout_dirty;
  unsigned char *flip;             /* bottom-up upload buffer */
  size_t flip_cap;
  double last_ui;
} Player;

static Player P;

static double lm_now(void)
{
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec + ts.tv_nsec * 1e-9;
}

static const char *lm_base(const char *p)
{
  const char *s = strrchr(p, '/');
  return s ? s + 1 : p;
}

/* ------------------------------------------------------------------ audio */

static double audio_position(void)
{
  Player *p = &P;
  pthread_mutex_lock(&p->lock);
  double pos = 0;
  if (p->has_audio) {
    snd_pcm_sframes_t delay = 0;
    if (p->pcm_open && snd_pcm_delay(p->out.pcm, &delay) < 0) delay = 0;
    if (delay < 0) delay = 0;
    double ratio = p->rate ? (double)p->audio.sample_rate / p->rate : 1.0;
    double frames = p->wpos - (double)delay * ratio;
    pos = (frames < 0 ? 0 : frames) / p->audio.sample_rate;
  }
  pthread_mutex_unlock(&p->lock);
  return pos;
}

static double lm_gain(void)
{
  return P.muted ? 0.0 : P.volume / 100.0;
}

/* The audio being played, as the renderer sees it (call with the lock held). */
static LMSrc audio_source(void)
{
  Player *p = &P;
  LMSrc s = {0};
  s.ch = p->audio.channels;
  s.bits = p->audio.bits;
  s.rate = p->audio.sample_rate;
  s.total = p->audio.frames;
  if (p->astream) {
    s.data = p->ring; s.kind = p->ring_kind; s.ring = p->ring_R;
    s.hi = p->ring_w; s.ended = p->ring_end;
    s.lo = s.hi > s.ring ? s.hi - s.ring : 0;
    if (s.lo < p->ring_lo) s.lo = p->ring_lo;
  } else {
    s.data = p->audio.pcm; s.kind = LMR_PCM; s.hi = s.total;
  }
  return s;
}

static void *audio_thread(void *arg)
{
  Player *p = arg;
  LMRender render = {0};
  uint8_t *buf = malloc(PCM_CHUNK_MAX * 8 * 4);
  int32_t *dop = malloc(PCM_CHUNK_MAX * 8 * 4);
  int phase = 0;                                  /* DoP marker */
  while (buf && dop && p->audio_run) {
    pthread_mutex_lock(&p->lock);
    if (p->flush && p->pcm_open) {
      snd_pcm_drop(p->out.pcm);
      snd_pcm_prepare(p->out.pcm);
      p->flush = 0;
    }
    size_t n = 0;
    if (p->pcm_open && p->has_audio && p->playing && p->wpos < (double)p->audio.frames) {
      n = (size_t)PCM_CHUNK * ((p->rate + 47999) / 48000);
      if (n > PCM_CHUNK_MAX) n = PCM_CHUNK_MAX;
      if (p->dop_on) {                            /* the PCM rate is the DoP rate divided by a power of two */
        const cats_dsd_stream *d = p->xa->dsd;
        double ratio = (double)p->audio.sample_rate / p->rate;
        n = cats_dsd_dop_read(d->src, &d->info, (uint64_t)(p->wpos / ratio), n, p->muted, dop, &phase);
        lmr_words24(dop, n, d->info.channels, &p->out.fmt, buf);
        p->wpos += (double)n * ratio;
      } else {
        LMSrc s = audio_source();
        n = lmr_render(&render, &s, &p->out.fmt, lm_gain(), &p->wpos, buf, n);
      }
    }
    if (n) pthread_mutex_lock(&p->wlock);
    pthread_mutex_unlock(&p->lock);
    if (!n) {
      struct timespec ts = {0, 5 * 1000 * 1000};
      nanosleep(&ts, NULL);
      continue;
    }
    /* Only this thread writes; close/open happen with playing==0 or under flush. */
    int rc = lmo_write(&p->out, buf, n);
    pthread_mutex_unlock(&p->wlock);
    if (rc) {                                     /* device gone: do not spin */
      struct timespec ts = {0, 20 * 1000 * 1000};
      nanosleep(&ts, NULL);
    }
  }
  lmr_free(&render);
  free(buf);
  free(dop);
  return NULL;
}

/* Audio decoder: keeps the ring filled a few seconds ahead of the play position. */
static void *adec_thread(void *arg)
{
  Player *p = arg;
  unsigned ch = p->audio.channels;
  float *tmp = malloc((size_t)1024 * ch * sizeof(float));     /* int32 samples when ring_kind is LMR_RING_I32 */
  uint64_t dgen = (uint64_t)-1;
  int eof = 0;
  while (tmp && p->srun) {
    pthread_mutex_lock(&p->lock);
    if (dgen != p->sgen) {            /* seek / resync requested */
      dgen = p->sgen;
      if (p->xa) xa_seek(p->xa, p->ring_w); else if (p->wp) cats_wmapa_seek(p->wp, p->ring_w); else if (p->wa) cats_mkva_seek(p->wa, p->ring_w); else cats_m4s_audio_seek(p->sa, p->ring_w);
      eof = 0;
    }
    uint64_t rpos = p->wpos < 0 ? 0 : (uint64_t)p->wpos;
    size_t used = p->ring_w > rpos ? (size_t)(p->ring_w - rpos) : 0;
    used += lmr_history(p->audio.sample_rate, p->rate);          /* the resampler still looks at these */
    size_t room = p->ring_R > used ? p->ring_R - used : 0;
    pthread_mutex_unlock(&p->lock);
    if (eof || room < 1024 || p->dop_on) {                        /* DoP reads the file itself */
      struct timespec ts = {0, 5 * 1000 * 1000};
      nanosleep(&ts, NULL);
      continue;
    }
    size_t got = p->xa ? xa_read(p->xa, tmp, 1024) : p->wp ? cats_wmapa_read(p->wp, tmp, 1024) : p->wa ? cats_mkva_read(p->wa, tmp, 1024) : cats_m4s_audio_read(p->sa, tmp, 1024);
    pthread_mutex_lock(&p->lock);
    if (dgen == p->sgen) {
      if (!got) eof = p->ring_end = 1;
      for (size_t i = 0; i < got; ++i)
        memcpy((float *)p->ring + ((p->ring_w + i) % p->ring_R) * ch, tmp + i * ch, ch * sizeof(float));
      p->ring_w += got;
    }
    pthread_mutex_unlock(&p->lock);
  }
  free(tmp);
  return NULL;
}

/* Video decoder: runs up to VB_N-1 frames ahead of the frame the UI asked for, so that occasional slow
 * frames (IDR, heavy B-frames) do not stall the picture. If it falls behind, it jumps to the requested frame. */
static void *vdec_thread(void *arg)
{
  Player *p = arg;
  pthread_mutex_lock(&p->vlock);
  while (p->srun) {
    int64_t req = p->vreq;
    if (p->vjump && p->vnext <= req + VB_N) p->vjump = 0;
    if (req >= 0 && p->vnext > req + VB_N && p->vjump && p->vnext <= req + 150) { /* holding at a keyframe we jumped to */ }
    else if (req >= 0 && (p->vnext < req || p->vnext > req + VB_N)) {                 /* late, or seeked back */
      int64_t k = -1;
      p->vjump = 0;
      if (p->sv && p->vnext < req - VB_N / 2) k = cats_m4s_video_next_key(p->sv, (uint64_t)req + 3);   /* too slow to catch up: resume at the next keyframe */
      if (k >= 0 && k <= req + 150) { p->vnext = k; p->vjump = 1; }
      else p->vnext = req;
    }
    if (req < 0 || p->vnext >= req + VB_N) {                      /* ring full: wait for the UI to advance */
      struct timespec ts;
      clock_gettime(CLOCK_REALTIME, &ts);
      ts.tv_nsec += 30 * 1000 * 1000;
      if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
      pthread_cond_timedwait(&p->vcond, &p->vlock, &ts);
      continue;
    }
    int64_t t = p->vnext;
    unsigned slot = (unsigned)(t % VB_N);
    if (p->vidx[slot] == t) { p->vnext = t + 1; continue; }   /* already decoded */
    uint8_t *dst = p->vb[slot];
    p->vidx[slot] = -1;
    pthread_mutex_unlock(&p->vlock);
    int rc = p->wm ? cats_wmvs_get(p->wm, (uint64_t)t, dst) : p->mv ? cats_m4vs_get(p->mv, (uint64_t)t, dst) : p->iv ? cats_avis_get(p->iv, (uint64_t)t, dst) : p->hv ? cats_hevcs_get(p->hv, (uint64_t)t, dst) : p->av ? cats_av1s_get(p->av, (uint64_t)t, dst) : p->wv ? cats_vpxs_get(p->wv, (uint64_t)t, dst) : cats_m4s_video_get(p->sv, (uint64_t)t, dst);
    pthread_mutex_lock(&p->vlock);
    if (!rc) p->vidx[slot] = t;
    p->vnext = t + 1;
  }
  pthread_mutex_unlock(&p->vlock);
  return NULL;
}

static void stream_stop(void)
{
  Player *p = &P;
  if (!p->sa && !p->wa && !p->sv && !p->wv && !p->av && !p->hv && !p->iv && !p->wm && !p->wp && !p->mv && !p->xa) return;
  p->srun = 0;
  pthread_cond_broadcast(&p->vcond);
  if (p->athr_on) pthread_join(p->athr, NULL);
  if (p->vthr_on) pthread_join(p->vthr, NULL);
  p->athr_on = p->vthr_on = 0;
  cats_m4s_audio_close(p->sa);
  cats_mkva_close(p->wa);
  cats_m4s_video_close(p->sv);
  cats_vpxs_close(p->wv);
  cats_av1s_close(p->av);
  cats_hevcs_close(p->hv);
  cats_avis_close(p->iv);
  cats_wmvs_close(p->wm);
  cats_wmapa_close(p->wp);
  cats_m4vs_close(p->mv);
  xa_close(p->xa);
  free(p->abuf);
  p->sa = NULL; p->wa = NULL; p->sv = NULL; p->wv = NULL; p->av = NULL; p->hv = NULL; p->iv = NULL; p->wm = NULL; p->wp = NULL; p->mv = NULL; p->xa = NULL; p->abuf = NULL;
  free(p->ring); p->ring = NULL;
  for (int i = 0; i < VB_N; ++i) { free(p->vb[i]); p->vb[i] = NULL; }
  if (p->map) munmap((void *)p->map, p->map_n);
  p->map = NULL;
  p->astream = p->vstream = 0;
}

static void audio_close(void)
{
  Player *p = &P;
  pthread_mutex_lock(&p->wlock);
  pthread_mutex_lock(&p->lock);
  if (p->pcm_open) { p->pcm_open = 0; lmo_close(&p->out); }
  p->dop_on = 0;
  pthread_mutex_unlock(&p->lock);
  pthread_mutex_unlock(&p->wlock);
}

static int is_dsd(void)
{
  return P.xa && P.xa->kind == XA_DSD;
}

/* DoP carries no volume: any other setting than 100% goes through PCM instead of being ignored. */
static int dop_wanted(void)
{
  return P.dop && is_dsd() && P.volume == 100 && P.xa->dsd->info.dsd_rate % 16 == 0;
}

static int audio_open(void)
{
  Player *p = &P;
  audio_close();
  if (!p->has_audio || p->audio.channels == 0 || p->audio.channels > 8 || !strcmp(p->dev, "off")) return -1;
  LMOut a;
  int dop = 0;
  p->dop_want = dop_wanted();
  if (p->dop_want) {
    unsigned rate = p->xa->dsd->info.dsd_rate / 16;
    if (!lmo_open(&a, p->dev, rate, p->audio.channels)) {
      dop = a.fmt.rate == rate && a.fmt.valid >= 24 && (a.direct || p->dop == 2);
      if (!dop) lmo_close(&a);
    }
  }
  if (!dop && lmo_open(&a, p->dev, p->audio.sample_rate, p->audio.channels)) return -1;
  pthread_mutex_lock(&p->lock);
  p->out = a;
  p->rate = a.fmt.rate;
  p->dop_on = dop;
  p->pcm_open = 1;
  p->flush = 0;
  pthread_mutex_unlock(&p->lock);
  return 0;
}

/* ------------------------------------------------------------------ helpers */

static void lm_fmt_time(char *out, size_t n, double t)
{
  if (t < 0) t = 0;
  int s = (int)t;
  if (s >= 3600) snprintf(out, n, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
  else snprintf(out, n, "%d:%02d", s / 60, s % 60);
}

static double video_fps(void)
{
  return P.video.fps_num && P.video.fps_den ? (double)P.video.fps_num / P.video.fps_den : 25.0;
}

static void set_status(const char *msg)
{
  if (P.e_status >= 0) luna_set_text(P.e_status, msg);
}

static double current_pos(void)
{
  Player *p = &P;
  if (p->has_audio && !p->noaudio) return audio_position();
  if (p->playing) return p->clock_pos + (lm_now() - p->clock_t0);
  return p->clock_pos;
}

static void unload(void)
{
  Player *p = &P;
  int as = p->astream, vs = p->vstream;
  stream_stop();
  audio_close();
  pthread_mutex_lock(&p->lock);
  if (p->has_audio && !as) cats_audio_free(&p->audio);
  if (p->has_video && !vs) cats_video_free(&p->video);
  if (p->has_image) cats_image_free(&p->image);
  p->has_audio = p->has_video = p->has_image = 0;
  p->wpos = 0;
  memset(&p->audio, 0, sizeof p->audio);
  memset(&p->video, 0, sizeof p->video);
  memset(&p->image, 0, sizeof p->image);
  pthread_mutex_unlock(&p->lock);
  p->shown_frame = -1;
  p->v_have = 0;
  p->clock_pos = 0;
  p->duration = 0;
}

/* Make the decoder resume a little before wpos, so the resampler has its history (lock held). */
static void ring_restart(void)
{
  Player *p = &P;
  uint64_t at = (uint64_t)p->wpos, h = lmr_history(p->audio.sample_rate, p->rate);
  p->ring_lo = p->ring_w = at > h ? at - h : 0;
  p->ring_end = 0;
  p->sgen++;
}

static void seek_to(double t)
{
  Player *p = &P;
  if (t < 0) t = 0;
  if (p->duration > 0 && t > p->duration) t = p->duration;
  p->clock_pos = t;
  p->clock_t0 = lm_now();
  if (p->has_audio) {
    pthread_mutex_lock(&p->lock);
    double f = t * p->audio.sample_rate;
    p->wpos = floor(f < (double)p->audio.frames ? f : (double)p->audio.frames);
    if (p->astream) ring_restart();
    p->flush = 1;
    pthread_mutex_unlock(&p->lock);
  }
  p->shown_frame = -1;
}

static void set_playing(int on)
{
  Player *p = &P;
  if (on == p->playing) return;
  if (!on) p->clock_pos = current_pos();
  p->playing = on;
  p->clock_t0 = lm_now();
  if (p->has_audio && !on) {
    pthread_mutex_lock(&p->lock);
    p->flush = 1;
    /* resume from the position that was heard */
    double f = p->clock_pos * p->audio.sample_rate;
    p->wpos = floor(f < (double)p->audio.frames ? f : (double)p->audio.frames);
    if (p->astream) ring_restart();
    pthread_mutex_unlock(&p->lock);
  }
  if (P.e_play >= 0) luna_set_text(P.e_play, on ? "❚❚" : "▶");
}

static void refresh_list(void);
static int load_index(int idx);

/* Decoding can take a long time (e.g. AAC in a large mp4), so it runs on a
 * worker thread and the UI stays responsive. */
typedef struct {
  pthread_t th;
  int busy;                 /* worker started and not yet collected */
  atomic_int done;
  int idx, pending;         /* pending: index requested while busy, -1 none */
  char *path;
  Media a, v, i;
  int ha, hv, hi, readfail;
  /* streaming sources opened on the worker (opening walks the whole container: slow on a cold disk cache) */
  int stream;
  cats_m4s_audio *sa;
  cats_m4s_video *sv;
  cats_mkva *wa;
  cats_vpxs *wv;
  cats_av1s *av;
  cats_hevcs *hs;
  cats_avis *iv;
  cats_wmvs *wm;
  cats_wmapa *wp;
  cats_m4vs *mv;
  uint8_t *abuf;
  XA *xa;
  const uint8_t *map;
  size_t map_n;
} Loader;
static Loader L = {.pending = -1};

static int stream_probe(Loader *l);

static void *load_thread(void *arg)
{
  Loader *l = arg;
  size_t size;
  if (stream_probe(l)) { atomic_store(&l->done, 1); return NULL; }
  uint8_t *data = lm_read_file(l->path, &size);
  if (!data) l->readfail = 1;
  else {
    l->ha = !decode_any(MEDIA_audio, data, size, l->path, &l->a);
    l->hv = !gif_video(data, size, &l->v.video) || !decode_any(MEDIA_video, data, size, l->path, &l->v);
    if (!l->hv) l->hi = !decode_any(MEDIA_image, data, size, l->path, &l->i);
    free(data);
  }
  atomic_store(&l->done, 1);
  return NULL;
}

static void begin_playback(int idx);
static void stream_discard(Loader *l);
static void stream_install(Loader *l);

static void load_finish(void)
{
  Player *p = &P;
  Loader *l = &L;
  pthread_join(l->th, NULL);
  l->busy = 0;
  free(l->path);
  l->path = NULL;
  int idx = l->idx;
  if (l->pending >= 0) {            /* user picked something else meanwhile */
    if (l->ha) cats_audio_free(&l->a.audio);
    if (l->hv) cats_video_free(&l->v.video);
    if (l->hi) cats_image_free(&l->i.image);
    stream_discard(l);
    int n = l->pending;
    l->pending = -1;
    load_index(n);
    return;
  }
  if (l->stream) { stream_install(l); begin_playback(idx); return; }
  if (l->readfail) { set_status("Cannot read file"); refresh_list(); return; }
  if (l->ha) { p->audio = l->a.audio; p->has_audio = 1; }
  if (l->hv) { p->video = l->v.video; p->has_video = 1; }
  if (l->hi) { p->image = l->i.image; p->has_image = 1; }
  if (!p->has_audio && !p->has_video && !p->has_image) {
    set_status("Unsupported or undecodable media");
    refresh_list();
    return;
  }
  begin_playback(idx);
}

/* "44100 Hz  2 ch  24 bit", and what happens on the way to the device */
static void audio_status(void)
{
  Player *p = &P;
  char s[256];
  if (is_dsd() && p->pcm_open) {
    const unsigned r = p->xa->dsd->info.dsd_rate;
    const char *why = !p->dop || p->dop_on ? "" : p->volume != 100 ? "  (DoP needs volume 100%)" : "  (no DoP on this device)";
    int k = snprintf(s, sizeof s, "DSD%u  %u ch  >  ", (r + 22050) / 44100, p->audio.channels);
    if (p->dop_on) snprintf(s + k, sizeof s - (size_t)k, "DoP  %u Hz  bit-perfect%s", p->rate, p->muted ? "  muted" : "");
    else snprintf(s + k, sizeof s - (size_t)k, "PCM  %u Hz  %u bit%s", p->rate, p->out.fmt.valid < 24 ? p->out.fmt.valid : 24, why);
    set_status(s);
    return;
  }
  int n = snprintf(s, sizeof s, "%u Hz  %u ch", p->audio.sample_rate, p->audio.channels);
  LMSrc src = audio_source();
  if (src.kind == LMR_RING_F32) n += snprintf(s + n, sizeof s - (size_t)n, "  float");
  else n += snprintf(s + n, sizeof s - (size_t)n, "  %u bit", p->audio.bits);
  if (p->pcm_open) {
    const LMFmt *f = &p->out.fmt;
    n += snprintf(s + n, sizeof s - (size_t)n, "  >  %u bit", f->valid);
    if (f->rate != p->audio.sample_rate) snprintf(s + n, sizeof s - (size_t)n, "  resampled to %u Hz", f->rate);
    else if (lmr_exact(&src, f, lm_gain())) snprintf(s + n, sizeof s - (size_t)n, p->out.direct ? "  bit-perfect" : "  unaltered up to the mixer");
  }
  set_status(s);
}

static void begin_playback(int idx)
{
  Player *p = &P;
  const char *path = p->list[idx];
  double da = p->has_audio ? (double)p->audio.frames / p->audio.sample_rate : 0;
  double dv = p->has_video ? p->video.frames / video_fps() : 0;
  p->duration = da > dv ? da : dv;
  p->noaudio = 0;
  if (p->has_audio && audio_open() < 0) { p->noaudio = 1; set_status(strcmp(p->dev, "off") ? "Audio device unavailable" : "Sound output off"); }
  else {
    char s[256];
    if (p->has_video) snprintf(s, sizeof s, "%ux%u  %.2f fps%s", p->video.width, p->video.height, video_fps(),
                               p->has_audio ? "  +audio" : "");
    else if (p->has_audio) s[0] = 0;
    else snprintf(s, sizeof s, "%ux%u image", p->image.width, p->image.height);
    if (s[0]) set_status(s); else audio_status();
  }
  if (p->e_title >= 0) luna_set_text(p->e_title, lm_base(path));
  p->layout_dirty = 1;
  p->tex_w = p->tex_h = 0;
  seek_to(0);
  set_playing(p->has_audio || p->has_video);
  refresh_list();
}

/* mp4/m4a/webm/mkv: map the file and open the incremental decoders (worker thread; touches no Player state).
 * Returns 1 when streaming was set up. */
static int stream_probe(Loader *l)
{
  int fd = open(l->path, O_RDONLY);
  if (fd < 0) return 0;
  struct stat st;
  if (fstat(fd, &st) || st.st_size < 16) { close(fd); return 0; }
  void *m = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);
  if (m == MAP_FAILED) return 0;
  madvise(m, (size_t)st.st_size, MADV_WILLNEED);     /* the container walk reads the whole file: start readahead */
  if (st.st_size > 12 && !memcmp(m, "RIFF", 4) && !memcmp((const char *)m + 8, "AVI ", 4)) {
    l->iv = cats_avis_open(m, (size_t)st.st_size);
    if (l->iv) {                                 /* audio: the whole mp3 / ac3 / pcm elementary stream, indexed by xa */
      size_t an = 0;
      int af = 0;
      l->abuf = cats_avis_audio(l->iv, &an, &af);   /* (af: 'm' mp3, 'a' ac3, 'w' pcm) */
      if (l->abuf) { l->xa = xa_open(l->abuf, an); if (!l->xa) { free(l->abuf); l->abuf = NULL; } }
      if (l->iv->ver == 264) {                   /* H.264 in avi: the access units go to the AVC streaming decoder */
        cats_ts *t = cats_avis_h264(l->iv);
        l->sv = t ? cats_m4s_video_open_ts(t) : NULL;
        if (l->sv && l->iv->fps_num && l->iv->fps_den) { l->sv->fps_num = l->iv->fps_num; l->sv->fps_den = l->iv->fps_den; }   /* container rate (VFR as repeated empty chunks) */
        cats_ts_free(t);
        cats_avis_close(l->iv);
        l->iv = NULL;
        if (!l->sv) { xa_close(l->xa); l->xa = NULL; free(l->abuf); l->abuf = NULL; munmap(m, (size_t)st.st_size); return 0; }
      }
      if (l->iv && l->iv->ver == 4) {            /* MPEG-4 Part 2 (DivX / Xvid) in avi */
        size_t k = l->iv->count;
        uint32_t *off = (uint32_t *)malloc(k * sizeof *off), *sz = (uint32_t *)malloc(k * sizeof *sz);
        if (off && sz) {
          for (size_t i = 0; i < k; i++) { off[i] = l->iv->pk[i].off; sz[i] = l->iv->pk[i].size; }
          l->mv = cats_m4vs_open_chunks(m, off, sz, k, l->iv->fps_num, l->iv->fps_den);
        }
        free(off); free(sz);
        cats_avis_close(l->iv);
        l->iv = NULL;
        if (!l->mv) { xa_close(l->xa); l->xa = NULL; free(l->abuf); l->abuf = NULL; munmap(m, (size_t)st.st_size); return 0; }
      }
      madvise(m, (size_t)st.st_size, MADV_NORMAL);
      l->map = m;
      l->map_n = (size_t)st.st_size;
      l->stream = 1;
      return 1;
    }
  }
  if (st.st_size > 16 && !memcmp(m, cats_asf__g_header, 16)) {      /* asf / wmv */
    l->wm = cats_wmvs_open(m, (size_t)st.st_size);
    l->wp = cats_wmapa_open(m, (size_t)st.st_size);
    if (l->wm || l->wp) {
      madvise(m, (size_t)st.st_size, MADV_NORMAL);
      l->map = m;
      l->map_n = (size_t)st.st_size;
      l->stream = 1;
      return 1;
    }
  }
  if (cats_mpgs_probe(m, (size_t)st.st_size)) {      /* mpg / mpeg: MPEG-1 video (+ MPEG audio) in a program stream */
    size_t an = 0;
    uint8_t *ab = NULL;
    l->mv = cats_m4vs_open_mpg(m, (size_t)st.st_size, &ab, &an);
    if (l->mv) {
      if (ab) { l->xa = xa_open(ab, an); if (l->xa) l->abuf = ab; else free(ab); }
      madvise(m, (size_t)st.st_size, MADV_NORMAL);
      l->map = m;
      l->map_n = (size_t)st.st_size;
      l->stream = 1;
      return 1;
    }
  }
  if (cats_ts_probe(m, (size_t)st.st_size)) {
    cats_ts *t = cats_ts_open(m, (size_t)st.st_size);
    l->sa = cats_m4s_audio_open_ts(t);
    l->sv = cats_m4s_video_open_ts(t);
    cats_ts_free(t);
  } else if (cats_flv_probe(m, (size_t)st.st_size)) {
    cats_mkv *fl = cats_flv_open(m, (size_t)st.st_size);
    if (fl) {
      l->sa = cats_m4s_audio_open_mkv(fl);
      l->sv = cats_m4s_video_open_mkv(fl);
      cats_mkv_free(fl);
    }
  } else {
    cats_mkv *mk = cats_mkv_open(m, (size_t)st.st_size);
    if (mk) {                                   /* mkv: AVC video / AAC audio here; VP8/9 and Vorbis below */
      l->sa = cats_m4s_audio_open_mkv(mk);
      l->sv = cats_m4s_video_open_mkv(mk);
      if (!l->sa && mk->ac3) {                  /* A_AC3: raw stream indexed by xa */
        size_t an = 0;
        l->abuf = cats_mkv_ac3(mk, &an);
        if (l->abuf) { l->xa = xa_open(l->abuf, an); if (!l->xa) { free(l->abuf); l->abuf = NULL; } }
      }
      cats_mkv_free(mk);
    } else {
      l->sa = cats_m4s_audio_open(m, (size_t)st.st_size);
      l->sv = cats_m4s_video_open(m, (size_t)st.st_size);
      if (!l->sv) l->mv = cats_m4vs_open(m, (size_t)st.st_size);
    }
  }
  l->wv = l->sv || l->mv ? NULL : cats_vpxs_open(m, (size_t)st.st_size);
  l->av = l->sv || l->mv || l->wv ? NULL : cats_av1s_open(m, (size_t)st.st_size);
  l->hs = l->sv || l->mv || l->wv || l->av ? NULL : cats_hevcs_open(m, (size_t)st.st_size);
  l->wa = l->sa || l->xa ? NULL : cats_mkva_open(m, (size_t)st.st_size);
  if (!l->sa && !l->sv && !l->mv && !l->wv && !l->av && !l->hs && !l->wa) {
    uint32_t vs;
    if (st.st_size > 64 && !memcmp(m, "OggS", 4) && !cats_ogm_vorbis_serial(m, (size_t)st.st_size, 0, &vs)) l->wa = cats_mkva_open_ogg_serial(m, (size_t)st.st_size, vs);   /* .ogg / .ogm Vorbis */
    if (!l->wa) l->wa = cats_mkva_open_ogg(m, (size_t)st.st_size);
    if (st.st_size > 64 && !memcmp(m, "OggS", 4)) l->mv = cats_m4vs_open_ogm(m, (size_t)st.st_size);   /* .ogm: MPEG-4 ASP video (DIVX/XVID) */
  }
  l->xa = l->xa ? l->xa : l->sa || l->sv || l->mv || l->wv || l->av || l->hs || l->wa ? NULL : xa_open(m, (size_t)st.st_size);
  if (!l->sa && !l->sv && !l->mv && !l->wv && !l->av && !l->hs && !l->wa && !l->xa) { munmap(m, (size_t)st.st_size); return 0; }
  madvise(m, (size_t)st.st_size, MADV_NORMAL);
  l->map = m;
  l->map_n = (size_t)st.st_size;
  l->stream = 1;
  return 1;
}

static void stream_discard(Loader *l)
{
  if (!l->stream) return;
  cats_m4s_audio_close(l->sa);
  cats_m4s_video_close(l->sv);
  cats_mkva_close(l->wa);
  cats_vpxs_close(l->wv);
  cats_av1s_close(l->av);
  cats_hevcs_close(l->hs);
  cats_avis_close(l->iv);
  cats_wmvs_close(l->wm);
  cats_wmapa_close(l->wp);
  cats_m4vs_close(l->mv);
  xa_close(l->xa);
  free(l->abuf);
  munmap((void *)l->map, l->map_n);
  l->sa = NULL; l->sv = NULL; l->wa = NULL; l->wv = NULL; l->av = NULL; l->hs = NULL; l->iv = NULL; l->wm = NULL; l->wp = NULL; l->mv = NULL; l->xa = NULL; l->abuf = NULL; l->map = NULL;
  l->stream = 0;
}

/* Ring buffer and decoder thread for the audio source just installed. bits: 0 for float samples. */
static void audio_stream_start(unsigned rate, unsigned ch, unsigned bits, uint64_t frames)
{
  Player *p = &P;
  p->audio.sample_rate = rate;
  p->audio.channels = ch;
  p->audio.bits = bits ? bits : 32;
  p->audio.frames = (size_t)frames;
  p->ring_kind = bits ? LMR_RING_I32 : LMR_RING_F32;
  p->ring_R = (size_t)rate * 3;
  p->ring = malloc(p->ring_R * ch * sizeof(float));
  p->ring_lo = p->ring_w = 0; p->ring_end = 0; p->sgen = 0; p->wpos = 0;
  if (!p->ring) return;
  p->has_audio = p->astream = 1;
  pthread_create(&p->athr, NULL, adec_thread, p);
  p->athr_on = 1;
}

/* Hand the opened sources to the player and start the decoder threads (main thread). */
static void stream_install(Loader *l)
{
  Player *p = &P;
  cats_m4s_audio *sa = l->sa;
  cats_m4s_video *sv = l->sv;
  cats_mkva *wa = l->wa;
  cats_vpxs *wv = l->wv;
  cats_av1s *av = l->av;
  cats_hevcs *hv = l->hs;
  cats_avis *iv = l->iv;
  cats_wmvs *wm = l->wm;
  cats_wmapa *wp = l->wp;
  cats_m4vs *mv = l->mv;
  uint8_t *abuf = l->abuf;
  XA *xa = l->xa;
  p->map = l->map;
  p->map_n = l->map_n;
  l->sa = NULL; l->sv = NULL; l->wa = NULL; l->wv = NULL; l->av = NULL; l->hs = NULL; l->iv = NULL; l->wm = NULL; l->wp = NULL; l->mv = NULL; l->xa = NULL; l->abuf = NULL; l->map = NULL;
  l->stream = 0;
  p->abuf = abuf;
  p->srun = 1;
  p->xa = xa; p->wp = wp; p->wa = wa; p->sa = sa;
  if (xa) audio_stream_start(xa->rate, xa->ch, xa->bits, xa->frames);
  else if (wp) audio_stream_start(wp->rate, wp->ch, 0, cats_wmapa_frames(wp));
  else if (wa) audio_stream_start(wa->rate, wa->ch, 0, cats_mkva_frames(wa));
  else if (sa) audio_stream_start(sa->rate, sa->ch, 0, cats_m4s_audio_frames(sa));
  if (sv || wv || av || hv || iv || mv || wm) {
    unsigned vw = wm ? wm->width : mv ? mv->width : sv ? sv->width : wv ? wv->width : av ? av->width : hv ? hv->width : iv->width, vh = wm ? wm->height : mv ? mv->height : sv ? sv->height : wv ? wv->height : av ? av->height : hv ? hv->height : iv->height;
    p->sv = sv;
    p->wv = wv;
    p->av = av;
    p->hv = hv;
    p->iv = iv;
    p->wm = wm;
    p->mv = mv;
    p->video.width = vw;
    p->video.height = vh;
    p->video.fps_num = wm ? wm->fps_num : mv ? mv->fps_num : sv ? sv->fps_num : wv ? wv->fps_num : av ? av->fps_num : hv ? hv->fps_num : iv->fps_num;
    p->video.fps_den = wm ? wm->fps_den : mv ? mv->fps_den : sv ? sv->fps_den : wv ? wv->fps_den : av ? av->fps_den : hv ? hv->fps_den : iv->fps_den;
    p->video.frames = (size_t)(wm ? cats_wmvs_frames(wm) : mv ? cats_m4vs_frames(mv) : sv ? cats_m4s_video_frames(sv) : wv ? cats_vpxs_frames(wv) : av ? cats_av1s_frames(av) : hv ? cats_hevcs_frames(hv) : cats_avis_frames(iv));
    size_t fb = (size_t)vw * vh * 4;
    int vok = 1;
    for (int i = 0; i < VB_N; ++i) { p->vb[i] = malloc(fb); p->vidx[i] = -1; if (!p->vb[i]) vok = 0; }
    p->v_have = 0;
    p->vreq = p->vnext = -1; p->vjump = 0;
    if (vok) { p->has_video = p->vstream = 1; pthread_create(&p->vthr, NULL, vdec_thread, p); p->vthr_on = 1; }
  }
}

static int load_index(int idx)
{
  Player *p = &P;
  Loader *l = &L;
  if (idx < 0 || idx >= p->list_n) return -1;
  if (l->busy) { l->pending = idx; return 0; }
  set_playing(0);
  unload();
  p->cur = idx;
  set_status("Loading…");
  if (p->e_title >= 0) luna_set_text(p->e_title, lm_base(p->list[idx]));
  refresh_list();
  memset(&l->a, 0, sizeof l->a); memset(&l->v, 0, sizeof l->v); memset(&l->i, 0, sizeof l->i);
  l->ha = l->hv = l->hi = l->readfail = 0;
  l->stream = 0;
  l->idx = idx;
  l->pending = -1;
  l->path = strdup(p->list[idx]);
  atomic_store(&l->done, 0);
  if (pthread_create(&l->th, NULL, load_thread, l)) { free(l->path); l->path = NULL; set_status("Cannot start loader"); return -1; }
  l->busy = 1;
  return 0;
}

static void add_path(const char *path)
{
  if (P.list_n < MAX_LIST) P.list[P.list_n++] = strdup(path);
}

static void next_track(int dir)
{
  Player *p = &P;
  if (!p->list_n) return;
  int i = p->cur + dir;
  if (i >= p->list_n) i = p->loop ? 0 : -1;
  if (i < 0) i = dir < 0 ? 0 : -1;
  if (i >= 0) load_index(i);
  else set_playing(0);
}

/* ------------------------------------------------------------------ ui */

static const char *html =
  "<body>"
  "  <div id=\"stage\"><div id=\"screen\"></div>"
  "    <div id=\"sound\" class=\"hidden\">"
  "      <div class=\"sh\">Sound</div>"
  "      <div id=\"sndvol\"><button onclick=\"lm_voldn\">-</button><span id=\"vpct\">100%</span>"
  "        <button onclick=\"lm_volup\">+</button><button id=\"sndmute\" onclick=\"lm_mute\">Mute</button></div>"
  "      <div class=\"sh\">Output</div><div id=\"sndlist\"></div>"
  "    </div></div>"
  "  <div id=\"controls\">"
  "    <div id=\"seek\"><div id=\"fill\"></div><div id=\"knob\"></div></div>"
  "    <div id=\"row\">"
  "      <button id=\"play\" class=\"main\" onclick=\"lm_play\">▶</button>"
  "      <button id=\"stop\" onclick=\"lm_stop\">■</button>"
  "      <button id=\"prev\" onclick=\"lm_prev\">⏮</button>"
  "      <button id=\"rew\" onclick=\"lm_rew\">⏪</button>"
  "      <button id=\"fwd\" onclick=\"lm_fwd\">⏩</button>"
  "      <button id=\"next\" onclick=\"lm_next\">⏭</button>"
  "      <span id=\"time\">0:00 / 0:00</span>"
  "      <span class=\"sp\"></span>"
  "      <button id=\"loop\" onclick=\"lm_loop\">Loop</button>"
  "      <button id=\"lst\" onclick=\"lm_list\">List</button>"
  "      <button id=\"full\" onclick=\"lm_full\">Full</button>"
  "      <button id=\"snd\" onclick=\"lm_sound\">Sound</button>"
  "      <button id=\"mute\" onclick=\"lm_mute\">Vol</button>"
  "      <div id=\"vol\"><div id=\"volfill\"></div><div id=\"vknob\"></div></div>"
  "    </div>"
  "  </div>"
  "  <div id=\"statusbar\"><span id=\"title\">LMPlayer</span><span id=\"status\"></span></div>"
  "  <div id=\"side\" class=\"hidden\"><div id=\"sidehead\">Playlist</div><div id=\"list\"></div></div>"
  "  <div id=\"ctx\" class=\"hidden\"></div>"
  "</body>";

static const char *css =
  "body{display:flex;flex-direction:column;width:100%;height:100%;background:#000;color:#d8dde8;margin:0;}"
  "#stage{position:relative;flex:1;min-height:0;background:#000;overflow:hidden;}"
  "#screen{position:absolute;left:0;top:0;width:0;height:0;background-size:100% 100%;}"
  "#controls{background:linear-gradient(180deg,#2b3a4f,#18222f);border-top:1px solid #3d4f69;padding:7px 10px 6px 10px;}"
  "#seek{display:flex;align-items:center;height:14px;margin-bottom:6px;cursor:pointer;"
  "background:#0c121a;border:1px solid #3a4a60;border-radius:7px;}"
  "#fill{width:0%;height:8px;margin-left:2px;border-radius:4px;background:linear-gradient(180deg,#6fc0ff,#2a82d8);}"
  "#knob{width:12px;height:12px;border-radius:6px;background:#eef5ff;border:1px solid #7a8da8;margin-left:-4px;}"
  "#row{display:flex;align-items:center;}"
  "button{min-width:34px;height:28px;padding:0 9px;margin-right:5px;border-radius:5px;border:1px solid #475a76;"
  "background:linear-gradient(180deg,#3d506b,#26354a);color:#e8eef8;cursor:pointer;font-size:14px;}"
  "button:hover{background:linear-gradient(180deg,#4d6585,#2f4361);}"
  "button.main{min-width:44px;border:1px solid #6fb0f0;background:linear-gradient(180deg,#4a9be8,#2468b0);}"
  "button.on{border:1px solid #6fb0f0;background:linear-gradient(180deg,#2f5f94,#1c3d63);}"
  "#time{margin-left:8px;font-size:13px;color:#cfe3ff;}"
  ".sp{flex:1;}"
  "#vol{display:flex;align-items:center;width:90px;height:12px;margin-left:2px;cursor:pointer;"
  "background:#0c121a;border:1px solid #3a4a60;border-radius:6px;}"
  "#volfill{width:100%;height:6px;margin-left:2px;border-radius:3px;background:linear-gradient(180deg,#6fc0ff,#2a82d8);}"
  "#vknob{width:10px;height:10px;border-radius:5px;background:#eef5ff;margin-left:-4px;}"
  "#statusbar{display:flex;background:#10171f;border-top:1px solid #2a384a;padding:3px 10px;font-size:12px;color:#8fa2bd;}"
  "#statusbar #title{flex:1;}"
  "#side{height:140px;display:flex;flex-direction:column;background:#141c27;border-top:1px solid #2f4058;}"
  "#sound{position:absolute;right:10px;bottom:10px;width:300px;display:flex;flex-direction:column;"
  "background:#141c27;border:1px solid #3d4f69;border-radius:6px;padding:6px;}"
  ".sh{padding:4px 6px;font-size:12px;font-weight:bold;color:#cfe3ff;}"
  "#sndvol{display:flex;align-items:center;padding:2px 4px 6px 4px;}"
  "#vpct{min-width:48px;text-align:center;font-size:13px;color:#cfe3ff;margin-right:5px;}"
  "#sndlist{height:180px;overflow:auto;}"
  "#ctx{position:absolute;left:0;top:0;width:210px;background:#1b2636;border:1px solid #4a5f80;border-radius:6px;padding:4px;}"
  ".cx{padding:5px 10px;font-size:13px;color:#d8dde8;cursor:pointer;border-radius:4px;}"
  ".cx:hover{background:#2b5a8f;color:#fff;}"
  ".cxs{height:1px;background:#3a4a60;margin:3px 2px;}"
  "#controls.hidden,#statusbar.hidden,#side.hidden,#sound.hidden,#ctx.hidden{display:none;}"
  "#sidehead{padding:7px 10px;font-size:13px;font-weight:bold;background:#222f42;color:#cfe3ff;}"
  "#list{flex:1;overflow:auto;padding:4px;}"
  ".item{padding:5px 8px;font-size:12px;color:#9fb0cb;cursor:pointer;border-radius:4px;}"
  ".item:hover{background:#22314a;}"
  ".cur{color:#fff;background:#2b5a8f;}";

static void audio_reopen(void)
{
  Player *p = &P;
  if (!p->has_audio) return;
  double pos = current_pos();
  int was = p->playing;
  set_playing(0);
  p->noaudio = audio_open() < 0;
  if (!p->noaudio && !p->has_video) audio_status();
  else set_status(p->noaudio ? (strcmp(p->dev, "off") ? "Audio device unavailable" : "Sound output off") : "Sound output changed");
  seek_to(pos);
  set_playing(was);
}

static void set_volume(int v)
{
  char st[32];
  P.volume = v < 0 ? 0 : v > 100 ? 100 : v;
  snprintf(st, sizeof st, "width:%d%%;", P.volume);
  luna_dom_set_attr(P.e_volfill, "style", st);
  snprintf(st, sizeof st, "%d%%", P.volume);
  if (P.e_vpct >= 0) luna_set_text(P.e_vpct, st);
  int want = dop_wanted();
  if (P.pcm_open && want != P.dop_want && (want || P.dop_on)) audio_reopen();
  else if (P.pcm_open && !P.has_video) audio_status();
}

static void lm_mute(LunaElement *e);
#define MAX_DEV 32
static char dev_name[MAX_DEV][128], dev_desc[MAX_DEV][128];
static int dev_n;

/* ALSA playback PCMs (same selection as lunaria's sound menu). */
static int enum_devices(void)
{
  void **hints = NULL;
  int n = 0;
  if (snd_device_name_hint(-1, "pcm", &hints) < 0 || !hints) return 0;
  for (void **h = hints; *h && n < MAX_DEV; ++h) {
    char *name = snd_device_name_get_hint(*h, "NAME");
    char *desc = snd_device_name_get_hint(*h, "DESC");
    char *io = snd_device_name_get_hint(*h, "IOID");
    int playback = !io || !strcmp(io, "Output");
    int wanted = name && playback &&
                 (!strcmp(name, "default") || !strcmp(name, "pipewire") || !strcmp(name, "pulse") ||
                  !strcmp(name, "jack") || !strncmp(name, "sysdefault:", 11) || !strncmp(name, "hdmi:", 5) ||
                  !strncmp(name, "hw:", 3) || !strncmp(name, "plughw:", 7));
    if (wanted) {
      char d[256];
      snprintf(dev_name[n], 128, "%s", name);
      snprintf(d, sizeof d, "%s", desc ? desc : name);
      for (char *c = d; *c; ++c) if (*c == '\n') *c = ' ';
      snprintf(dev_desc[n], 128, "%.127s", d);
      ++n;
    }
    free(name); free(desc); free(io);
  }
  snd_device_name_free_hint(hints);
  return n;
}

static void sound_refresh(void)
{
  Player *p = &P;
  if (p->e_sndlist < 0) return;
  size_t cap = 1024 + (size_t)dev_n * 600;
  char *h = malloc(cap), *w = h;
  if (!h) return;
  w += snprintf(w, cap, "<div id=\"dev_off\" class=\"item%s\" onclick=\"lm_dev\">None (release device)</div>",
                !strcmp(p->dev, "off") ? " cur" : "");
  for (int i = 0; i < dev_n; ++i) {
    char name[160];
    size_t k = 0;
    for (const char *b = dev_desc[i]; *b && k < 150; ++b) name[k++] = (*b == '<' || *b == '>' || *b == '&' || *b == '"') ? '_' : *b;
    name[k] = 0;
    w += snprintf(w, cap - (size_t)(w - h), "<div id=\"dev%d\" class=\"item%s\" onclick=\"lm_dev\">%s</div>", i,
                  !strcmp(p->dev, dev_name[i]) ? " cur" : "", name);
  }
  luna_dom_set_inner_html(p->e_sndlist, h);
  free(h);
}

static void lm_dop(void)
{
  P.dop = P.dop ? 0 : P.dop_any ? 2 : 1;
  if (is_dsd()) audio_reopen();
  else set_status(P.dop ? "DoP on (used for DSD files)" : "DoP off");
}

/* Switch the output device, keeping the playback position. */
static void sound_select(const char *name)
{
  Player *p = &P;
  if (!strcmp(p->dev, name)) return;
  snprintf(p->dev, sizeof p->dev, "%s", name);
  audio_reopen();
  sound_refresh();
}

static void lm_dev(LunaElement *e)
{
  if (luna_element_at(luna_get_element_by_id("dev_off")) == e) { sound_select("off"); return; }
  for (int i = 0; i < dev_n; ++i) {
    char id[32];
    snprintf(id, sizeof id, "dev%d", i);
    int idx = luna_get_element_by_id(id);
    if (idx >= 0 && luna_element_at(idx) == e) { sound_select(dev_name[i]); return; }
  }
}
static void lm_volup(LunaElement *e) { (void)e; set_volume(P.volume + 5); if (P.muted) lm_mute(NULL); }
static void lm_voldn(LunaElement *e) { (void)e; set_volume(P.volume - 5); }
static void lm_sound(LunaElement *e)
{
  (void)e;
  P.snd_shown = !P.snd_shown;
  if (P.snd_shown) { dev_n = enum_devices(); sound_refresh(); luna_remove_class(P.e_sound, "hidden"); luna_add_class(P.e_snd, "on"); }
  else { luna_add_class(P.e_sound, "hidden"); luna_remove_class(P.e_snd, "on"); }
}

static void lm_play(LunaElement *e)
{
  (void)e;
  if (!P.list_n || L.busy) return;
  if (!P.has_audio && !P.has_video && !P.has_image) { load_index(P.cur); return; }
  if (!P.playing && P.duration > 0 && current_pos() >= P.duration - 0.01) seek_to(0);
  set_playing(!P.playing);
}
static void lm_prev(LunaElement *e) { (void)e; next_track(-1); }
static void lm_next(LunaElement *e) { (void)e; next_track(+1); }
static void lm_loop(LunaElement *e)
{
  (void)e;
  P.loop = !P.loop;
  if (P.loop) luna_add_class(P.e_loop, "on"); else luna_remove_class(P.e_loop, "on");
}

static void lm_stop(LunaElement *e)
{
  (void)e;
  if (!P.has_audio && !P.has_video && !P.has_image) return;
  set_playing(0);
  seek_to(0);
  P.last_ui = 0;
}
static void lm_rew(LunaElement *e) { (void)e; seek_to(current_pos() - 10); }
static void lm_fwd(LunaElement *e) { (void)e; seek_to(current_pos() + 10); }
static void lm_mute(LunaElement *e)
{
  (void)e;
  P.muted = !P.muted;
  if (P.muted) luna_add_class(P.e_mute, "on"); else luna_remove_class(P.e_mute, "on");
  luna_set_text(P.e_mute, P.muted ? "Mute" : "Vol");
  luna_set_text(luna_get_element_by_id("sndmute"), P.muted ? "Unmute" : "Mute");
  if (P.pcm_open && !P.has_video) audio_status();
}
static void lm_list(LunaElement *e)
{
  (void)e;
  int side = P.e_side;
  P.list_shown = !P.list_shown;
  if (P.fullscreen) return;
  if (P.list_shown) { luna_remove_class(side, "hidden"); luna_add_class(P.e_lst, "on"); }
  else { luna_add_class(side, "hidden"); luna_remove_class(P.e_lst, "on"); }
  P.layout_dirty = 1;
}
static void lm_full(LunaElement *e)
{
  (void)e;
  P.fullscreen = !P.fullscreen;
  luna_platform_set_fullscreen(P.fullscreen);
  /* Fullscreen: the picture takes the whole window, every other panel is hidden. */
  if (P.fullscreen) {
    luna_add_class(P.e_controls, "hidden");
    luna_add_class(P.e_statusbar, "hidden");
    luna_add_class(P.e_side, "hidden");
    luna_add_class(P.e_sound, "hidden");
    P.snd_shown = 0;
    luna_remove_class(P.e_snd, "on");
  } else {
    luna_remove_class(P.e_controls, "hidden");
    luna_remove_class(P.e_statusbar, "hidden");
    if (P.list_shown) luna_remove_class(P.e_side, "hidden");
  }
  P.layout_dirty = 1;
}

static int item_index(LunaElement *e)
{
  for (int i = 0; i < P.list_n; ++i) {
    char id[32];
    snprintf(id, sizeof id, "item%d", i);
    int idx = luna_get_element_by_id(id);
    if (idx >= 0 && luna_element_at(idx) == e) return i;
  }
  return -1;
}
static void lm_pick(LunaElement *e)
{
  int i = item_index(e);
  if (i >= 0) load_index(i);
}

static void refresh_list(void)
{
  Player *p = &P;
  if (p->e_list < 0) return;
  size_t cap = 256 + (size_t)p->list_n * 512;
  char *h = malloc(cap), *w = h;
  *w = 0;
  for (int i = 0; i < p->list_n; ++i) {
    char name[300];
    const char *b = lm_base(p->list[i]);
    size_t k = 0;
    for (; *b && k < 200; ++b) { /* escape for HTML */
      if (*b == '<' || *b == '>' || *b == '&' || *b == '"') name[k++] = '_';
      else name[k++] = *b;
    }
    name[k] = 0;
    w += snprintf(w, cap - (size_t)(w - h), "<div id=\"item%d\" class=\"item%s\" onclick=\"lm_pick\">%d. %s</div>", i,
                  i == p->cur ? " cur" : "", i + 1, name);
  }
  luna_dom_set_inner_html(p->e_list, h);
  free(h);
}

/* ---- right-click context menu ---- */
enum { CX_PLAY, CX_STOP, CX_PREV, CX_NEXT, CX_BACK, CX_FWD, CX_VOLUP, CX_VOLDN, CX_LOOP, CX_MUTE, CX_FULL, CX_LIST,
       CX_SOUND, CX_DOP, CX_QUIT, CX_SEP };

static void ctx_hide(void)
{
  if (!P.ctx_shown) return;
  P.ctx_shown = 0;
  luna_add_class(P.e_ctx, "hidden");
}

static void ctx_open(double x, double y)
{
  Player *p = &P;
  char vol[40];
  snprintf(vol, sizeof vol, "Volume +5%%  (%d%%)", p->volume);
  struct { int act; const char *label; int on; } it[] = {
    { CX_PLAY, p->playing ? "Pause" : "Play", 0 },
    { CX_STOP, "Stop", 0 },
    { CX_PREV, "Previous", 0 },
    { CX_NEXT, "Next", 0 },
    { CX_SEP, NULL, 0 },
    { CX_BACK, "Back 10 s", 0 },
    { CX_FWD, "Forward 10 s", 0 },
    { CX_SEP, NULL, 0 },
    { CX_VOLUP, vol, 0 },
    { CX_VOLDN, "Volume -5%", 0 },
    { CX_MUTE, "Mute", p->muted },
    { CX_SOUND, "Sound output...", 0 },
    { CX_DOP, "DSD over PCM (DoP)", p->dop != 0 },
    { CX_SEP, NULL, 0 },
    { CX_LOOP, "Loop", p->loop },
    { CX_LIST, "Playlist", p->list_shown },
    { CX_FULL, p->fullscreen ? "Exit fullscreen" : "Fullscreen", 0 },
    { CX_SEP, NULL, 0 },
    { CX_QUIT, "Quit", 0 },
  };
  char h[3072], *w = h;
  int n = 0, rows = 0, seps = 0;
  *w = 0;
  for (size_t i = 0; i < sizeof it / sizeof *it; ++i) {
    if (p->fullscreen && (it[i].act == CX_LIST || it[i].act == CX_SOUND)) continue;
    if (it[i].act == CX_SEP) { w += snprintf(w, sizeof h - (size_t)(w - h), "<div class=\"cxs\"></div>"); ++seps; continue; }
    w += snprintf(w, sizeof h - (size_t)(w - h), "<div id=\"cx%d\" class=\"cx\" onclick=\"lm_ctx\">%s%s</div>", n,
                  it[i].on ? "✓ " : "", it[i].label);
    p->ctx_act[n++] = it[i].act;
    ++rows;
  }
  p->ctx_n = n;
  luna_dom_set_inner_html(p->e_ctx, h);
  float ww = 960, wh = 640, bx, by, bw, bh;
  if (luna_element_bounds(0, &bx, &by, &bw, &bh) && bw > 0 && bh > 0) { ww = bw; wh = bh; }
  double mw = 214, mh = rows * 28 + seps * 8 + 12;
  if (x + mw > ww) x = ww - mw;
  if (y + mh > wh) y = wh - mh;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  char st[64];
  snprintf(st, sizeof st, "left:%dpx;top:%dpx;", (int)x, (int)y);
  luna_dom_set_attr(p->e_ctx, "style", st);
  luna_remove_class(p->e_ctx, "hidden");
  p->ctx_shown = 1;
}

static void lm_ctx(LunaElement *e)
{
  int act = -1;
  for (int i = 0; i < P.ctx_n; ++i) {
    char id[16];
    snprintf(id, sizeof id, "cx%d", i);
    int idx = luna_get_element_by_id(id);
    if (idx >= 0 && luna_element_at(idx) == e) { act = P.ctx_act[i]; break; }
  }
  ctx_hide();
  switch (act) {
  case CX_PLAY: lm_play(NULL); break;
  case CX_STOP: lm_stop(NULL); break;
  case CX_PREV: next_track(-1); break;
  case CX_NEXT: next_track(+1); break;
  case CX_BACK: seek_to(current_pos() - 10); break;
  case CX_FWD: seek_to(current_pos() + 10); break;
  case CX_VOLUP: set_volume(P.volume + 5); break;
  case CX_VOLDN: set_volume(P.volume - 5); break;
  case CX_MUTE: lm_mute(NULL); break;
  case CX_LOOP: lm_loop(NULL); break;
  case CX_LIST: lm_list(NULL); break;
  case CX_FULL: lm_full(NULL); break;
  case CX_SOUND: lm_sound(NULL); break;
  case CX_DOP: lm_dop(); break;
  case CX_QUIT: P.quit = 1; break;
  }
}

static void on_drop(int count, const char **paths, void *ud)
{
  (void)ud;
  int first = P.list_n;
  for (int i = 0; i < count; ++i) add_path(paths[i]);
  refresh_list();
  if (P.list_n > first) load_index(first);
}

static void upload(const unsigned char *rgba, int w, int h)
{
  Player *p = &P;
  size_t need = (size_t)w * h * 4;
  if (p->flip_cap < need) {
    free(p->flip);
    p->flip = malloc(need);
    p->flip_cap = p->flip ? need : 0;
    if (!p->flip) return;
  }
  for (int y = 0; y < h; ++y) memcpy(p->flip + (size_t)y * w * 4, rgba + (size_t)(h - 1 - y) * w * 4, (size_t)w * 4);
  luna_update_texture_rgba("lm://frame", w, h, p->flip);
  /* A texture update alone does not mark the page dirty: without this the picture only repainted when
   * something else (the 10 Hz progress label) forced a redraw. */
  luna_app_request_redraw();
}

static void fit_screen(int w, int h)
{
  Player *p = &P;
  float x, y, sw, sh;
  if (!luna_element_bounds(p->e_stage, &x, &y, &sw, &sh) || sw <= 0 || sh <= 0) return;
  double s = fmin(sw / w, sh / h);
  int dw = (int)(w * s), dh = (int)(h * s);
  char st[256];
  snprintf(st, sizeof st, "left:%dpx;top:%dpx;width:%dpx;height:%dpx;background-image:url('lm://frame');",
           (int)((sw - dw) / 2), (int)((sh - dh) / 2), dw, dh);
  luna_dom_set_attr(p->e_screen, "style", st);
  p->stage_w = sw;
  p->stage_h = sh;
}

static void ui_frame(double pos)
{
  Player *p = &P;
  int w = 0, h = 0;
  const unsigned char *pix = NULL;
  if (p->vstream) {
    size_t fi = (size_t)(pos * video_fps());
    if (fi >= p->video.frames) fi = p->video.frames - 1;
    w = (int)p->video.width; h = (int)p->video.height;
    pthread_mutex_lock(&p->vlock);
    p->vreq = (int64_t)fi;
    pthread_cond_signal(&p->vcond);
    /* newest decoded frame that is due (<= fi) */
    for (int d = 0; d < VB_N; ++d) {
      int64_t k = (int64_t)fi - d;
      if (k < 0) break;
      if (p->vidx[k % VB_N] != k) continue;
      if ((int)k != p->shown_frame) {
        upload(p->vb[k % VB_N], w, h);
        p->shown_frame = (int)k;
      }
      p->v_have = 1;
      break;
    }
    if (!p->v_have) {                /* nothing in the window yet: show the newest decoded frame that is not in the future */
      int64_t best = -1;
      for (int d = 0; d < VB_N; ++d) if (p->vidx[d] >= 0 && p->vidx[d] <= (int64_t)fi && p->vidx[d] > best) best = p->vidx[d];
      if (best >= 0) { upload(p->vb[best % VB_N], w, h); p->shown_frame = (int)best; p->v_have = 1; }
    }
    pthread_mutex_unlock(&p->vlock);
    if (!p->v_have) w = h = 0;       /* nothing decoded yet */
  } else if (p->has_video && p->video.frames) {
    size_t fi = (size_t)(pos * video_fps());
    if (fi >= p->video.frames) fi = p->video.frames - 1;
    w = (int)p->video.width; h = (int)p->video.height;
    if ((int)fi != p->shown_frame) {
      pix = p->video.rgba + fi * (size_t)w * h * 4;
      p->shown_frame = (int)fi;
    }
  } else if (p->has_image && p->shown_frame < 0) {
    w = (int)p->image.width; h = (int)p->image.height;
    pix = p->image.rgba;
    p->shown_frame = 0;
  } else if (p->has_image) {
    w = (int)p->image.width; h = (int)p->image.height;
  }
  if (w && h) {
    if (pix) upload(pix, w, h);
    float sx, sy, sw, sh;
    if (p->tex_w != w || p->tex_h != h || p->layout_dirty ||
        (luna_element_bounds(p->e_stage, &sx, &sy, &sw, &sh) && (sw != p->stage_w || sh != p->stage_h))) {
      p->tex_w = w; p->tex_h = h; p->layout_dirty = 0;
      fit_screen(w, h);
    }
  } else if (p->tex_w) {
    luna_dom_set_attr(p->e_screen, "style", "width:0px;height:0px;");
    p->tex_w = p->tex_h = 0;
  }
}

static void ui_labels(double pos)
{
  Player *p = &P;
  double t = lm_now();
  if (t - p->last_ui < 0.1) return;
  p->last_ui = t;
  static char last_s[80], last_st[64];
  char a[32], b[32], s[80], st[64];
  lm_fmt_time(a, sizeof a, pos);
  lm_fmt_time(b, sizeof b, p->duration);
  snprintf(s, sizeof s, "%s / %s", a, b);
  /* Only touch the DOM when the text / bar actually changed: a style change re-lays-out the whole page. */
  if (strcmp(s, last_s)) {
    luna_set_text_paint_only(p->e_time, s);
    strcpy(last_s, s);
  }
  double f = p->duration > 0 ? pos / p->duration : 0;
  if (f < 0) f = 0;
  if (f > 1) f = 1;
  snprintf(st, sizeof st, "width:%.1f%%;", f * 100);
  if (strcmp(st, last_st)) {
    luna_dom_set_attr(p->e_fill, "style", st);
    strcpy(last_st, st);
  }
}

static void on_frame(double dt, void *ud)
{
  (void)dt; (void)ud;
  Player *p = &P;
  if (p->quit) { luna_app_quit(); return; }
  if (L.busy && atomic_load(&L.done)) load_finish();
  double pos = current_pos();
  if (p->playing && p->duration > 0 && pos >= p->duration) {
    if (p->loop && p->list_n == 1) seek_to(0);
    else if (p->cur + 1 < p->list_n || p->loop) next_track(+1);
    else { set_playing(0); seek_to(p->duration); }
    pos = current_pos();
  }
  ui_frame(pos);
  ui_labels(pos);
}

/* seek / volume dragging */
static void apply_drag(double x)
{
  Player *p = &P;
  float bx, by, bw, bh;
  int el = p->dragging == 1 ? p->e_seek : p->e_vol;
  if (!luna_element_bounds(el, &bx, &by, &bw, &bh) || bw <= 0) return;
  double f = (x - bx) / bw;
  f = f < 0 ? 0 : f > 1 ? 1 : f;
  if (p->dragging == 1) {
    seek_to(f * p->duration);
    p->last_ui = 0;
  } else {
    set_volume((int)(f * 100 + 0.5));
  }
}

static int on_mouse_button(int button, int action, int mods, double x, double y, void *ud)
{
  (void)mods; (void)ud;
  if (button == LUNA_MOUSE_BUTTON_RIGHT) {
    if (action == LUNA_PRESS) { P.dragging = 0; ctx_open(x, y); return 1; }
    return 1;
  }
  if (button != LUNA_MOUSE_BUTTON_LEFT) return 0;
  if (action == LUNA_RELEASE) { P.dragging = 0; return 0; }
  int hit = luna_element_at_point(x, y);
  if (P.ctx_shown) {                /* a click outside the menu closes it */
    int h = hit;
    while (h >= 0 && h != P.e_ctx) h = luna_element_parent(h);
    if (h != P.e_ctx) { ctx_hide(); return 1; }
    return 0;
  }
  while (hit >= 0 && hit != P.e_seek && hit != P.e_vol) hit = luna_element_parent(hit);
  if (hit == P.e_seek || hit == P.e_vol) {
    P.dragging = hit == P.e_seek ? 1 : 2;
    apply_drag(x);
    return 1;
  }
  return 0;
}

static int on_mouse_move(double x, double y, void *ud)
{
  (void)y; (void)ud;
  if (P.dragging) { apply_drag(x); return 1; }
  return 0;
}

static int on_key(int key, int scancode, int action, int mods, void *ud)
{
  (void)scancode; (void)mods; (void)ud;
  if (action == LUNA_RELEASE) return 0;
  switch (key) {
  case LUNA_KEY_SPACE: lm_play(NULL); return 1;
  case 263: seek_to(current_pos() - 5); return 1;               /* left */
  case 262: seek_to(current_pos() + 5); return 1;               /* right */
  case 265: set_volume(P.volume + 5); return 1;
  case 264: set_volume(P.volume - 5); return 1;
  case 'N': if (action == LUNA_PRESS) next_track(+1); return 1;
  case 'P': if (action == LUNA_PRESS) next_track(-1); return 1;
  case 'L': if (action == LUNA_PRESS) lm_loop(NULL); return 1;
  case 'F': if (action == LUNA_PRESS) lm_full(NULL); return 1;
  case 'M': if (action == LUNA_PRESS) lm_mute(NULL); return 1;
  case 'D': if (action == LUNA_PRESS) lm_dop(); return 1;
  case 'S': if (action == LUNA_PRESS) lm_stop(NULL); return 1;
  case LUNA_KEY_ESCAPE:
    if (P.ctx_shown) { ctx_hide(); return 1; }
    if (P.fullscreen) { lm_full(NULL); return 1; }
    P.quit = 1; return 1;
  case 'Q': P.quit = 1; return 1;
  }
  return 0;
}

static void on_init(void *ud)
{
  (void)ud;
  Player *p = &P;
  luna_register_js_handler("lm_play", lm_play);
  luna_register_js_handler("lm_prev", lm_prev);
  luna_register_js_handler("lm_next", lm_next);
  luna_register_js_handler("lm_loop", lm_loop);
  luna_register_js_handler("lm_pick", lm_pick);
  luna_register_js_handler("lm_stop", lm_stop);
  luna_register_js_handler("lm_rew", lm_rew);
  luna_register_js_handler("lm_fwd", lm_fwd);
  luna_register_js_handler("lm_mute", lm_mute);
  luna_register_js_handler("lm_list", lm_list);
  luna_register_js_handler("lm_full", lm_full);
  luna_register_js_handler("lm_sound", lm_sound);
  luna_register_js_handler("lm_ctx", lm_ctx);
  luna_register_js_handler("lm_dev", lm_dev);
  luna_register_js_handler("lm_volup", lm_volup);
  luna_register_js_handler("lm_voldn", lm_voldn);
  p->list_shown = 0; /* file list is hidden by default */
  p->e_mute = luna_get_element_by_id("mute");
  p->e_lst = luna_get_element_by_id("lst");
  p->e_stage = luna_get_element_by_id("stage");
  p->e_screen = luna_get_element_by_id("screen");
  p->e_seek = luna_get_element_by_id("seek");
  p->e_fill = luna_get_element_by_id("fill");
  p->e_vol = luna_get_element_by_id("vol");
  p->e_volfill = luna_get_element_by_id("volfill");
  p->e_title = luna_get_element_by_id("title");
  p->e_time = luna_get_element_by_id("time");
  p->e_list = luna_get_element_by_id("list");
  p->e_play = luna_get_element_by_id("play");
  p->e_loop = luna_get_element_by_id("loop");
  p->e_status = luna_get_element_by_id("status");
  p->e_snd = luna_get_element_by_id("snd");
  p->e_vpct = luna_get_element_by_id("vpct");
  p->e_sndlist = luna_get_element_by_id("sndlist");
  p->e_controls = luna_get_element_by_id("controls");
  p->e_statusbar = luna_get_element_by_id("statusbar");
  p->e_side = luna_get_element_by_id("side");
  p->e_sound = luna_get_element_by_id("sound");
  p->e_ctx = luna_get_element_by_id("ctx");
  /* innerHTML replacement renumbers the DOM: keep every stored element index valid. */
  int *track[] = { &p->e_mute, &p->e_lst, &p->e_stage, &p->e_screen, &p->e_seek, &p->e_fill, &p->e_vol,
                   &p->e_volfill, &p->e_title, &p->e_time, &p->e_list, &p->e_play, &p->e_loop, &p->e_status,
                   &p->e_snd, &p->e_vpct, &p->e_sndlist, &p->e_controls, &p->e_statusbar, &p->e_side,
                   &p->e_sound, &p->e_ctx };
  for (size_t i = 0; i < sizeof track / sizeof *track; ++i) luna_dom_track(track[i]);
  luna_platform_set_drop_handler(on_drop, NULL);
  refresh_list();
  if (p->list_n) load_index(0);
}

static void on_shutdown(void *ud)
{
  (void)ud;
  Player *p = &P;
  p->audio_run = 0;
  pthread_join(p->thread, NULL);
  if (L.busy) { pthread_join(L.th, NULL); L.busy = 0; free(L.path); stream_discard(&L); }
  set_playing(0);
  unload();
  free(p->flip);
  for (int i = 0; i < p->list_n; ++i) free(p->list[i]);
}

int main(int argc, char **argv)
{
  Player *p = &P;
  pthread_mutex_init(&p->lock, NULL);
  pthread_mutex_init(&p->wlock, NULL);
  pthread_mutex_init(&p->vlock, NULL);
  pthread_cond_init(&p->vcond, NULL);
  p->volume = 100;
  snprintf(p->dev, sizeof p->dev, "%s", getenv("LMPLAYER_ALSA_DEVICE") ? getenv("LMPLAYER_ALSA_DEVICE") : "default");
  const char *dop = getenv("LMPLAYER_DOP");
  p->dop = !dop || !*dop || !strcmp(dop, "0") ? 0 : !strcmp(dop, "force") ? 2 : 1;
  p->dop_any = p->dop == 2;
  p->shown_frame = -1;
  for (int i = 1; i < argc; ++i) add_path(argv[i]);

  p->audio_run = 1;
  pthread_create(&p->thread, NULL, audio_thread, p);

  LunaAppConfig cfg = {0};
  cfg.title = "LMPlayer☆";
  cfg.width = 960;
  cfg.height = 640;
  cfg.resizable = 1;
  cfg.vsync = 1;
  cfg.frame_interval = 1.0 / 120;   /* sleep between ticks instead of spinning on glfwPollEvents */
  cfg.html = html;
  cfg.css = css;
  cfg.on_init = on_init;
  cfg.on_frame = on_frame;
  cfg.on_shutdown = on_shutdown;
  cfg.on_mouse_button = on_mouse_button;
  cfg.on_mouse_move = on_mouse_move;
  cfg.on_key = on_key;
  return luna_app_run(&cfg);
}
