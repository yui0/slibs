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
 * Decoding uses the CATS decoders (libcats), audio output uses slibs/alsa.h.
 * No SDL2.
 *
 * Build:
 *   cc -O2 -std=gnu11 -Ilibs/include -I$LUNA_UI -I$SLIBS lmplayer.c -o lmplayer \
 *      libs/build/libcats_media.so $(pkg-config --cflags --libs glfw3 alsa) -lGL -lm -lpthread
 *
 * Usage: lmplayer [files...]     (files can also be dropped on the window)
 * Keys:  Space play/pause  Left/Right seek 5s  Up/Down volume  N/P next/prev
 *        L loop  F fullscreen  Q/Esc quit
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

#include "libcats/codec.h"
#include "cats_aac.h"  /* cats_m4s_audio: streaming m4a/mp4 AAC */
#include "cats_avc.h"  /* cats_m4s_video: streaming mp4 AVC */
#include "alsa.h"   /* slibs/alsa.h: AUDIO_init / AUDIO_play / AUDIO_close */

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
    if (d->decode(data, size, &m) == CATS_OK) { *out = m; return 0; }
    free_media(kind, &m);
  }
  return -1;
}

/* ------------------------------------------------------------------ state */

#define MAX_LIST 256
#define PCM_CHUNK 1024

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
  pthread_mutex_t wlock;           /* held while the audio thread is inside AUDIO_play */
  AUDIO out;
  int pcm_open;
  unsigned rate;                   /* rate ALSA actually selected */
  double wpos;                     /* next source audio frame (fractional: linear resampler phase) */
  int flush;
  int audio_run;
  int audio_ok;
  int noaudio;                     /* audio device unavailable: use the wall clock */

  /* streaming (mp4/m4a): decoded incrementally by two worker threads */
  cats_m4s_audio *sa;
  cats_m4s_video *sv;
  const uint8_t *map;
  size_t map_n;
  int astream, vstream, srun;
  pthread_t athr, vthr;
  int athr_on, vthr_on;
  float *ring;                     /* decoded audio ahead of the play position (guarded by lock) */
  size_t ring_R;
  uint64_t ring_w, sgen;
  pthread_mutex_t vlock;
  pthread_cond_t vcond;
  uint8_t *vb[2];
  int vri, vwi, v_have;
  int64_t vreq, vdone, vready;

  /* ui */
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
    if (p->pcm_open && snd_pcm_delay(p->out.handle, &delay) < 0) delay = 0;
    if (delay < 0) delay = 0;
    double ratio = p->rate ? (double)p->audio.sample_rate / p->rate : 1.0;
    double frames = p->wpos - (double)delay * ratio;
    pos = (frames < 0 ? 0 : frames) / p->audio.sample_rate;
  }
  pthread_mutex_unlock(&p->lock);
  return pos;
}

static void *audio_thread(void *arg)
{
  Player *p = arg;
  int16_t buf[PCM_CHUNK * 8];
  while (p->audio_run) {
    pthread_mutex_lock(&p->lock);
    if (p->flush && p->pcm_open) {
      snd_pcm_drop(p->out.handle);
      snd_pcm_prepare(p->out.handle);
      p->flush = 0;
    }
    int ok = p->pcm_open && p->has_audio && p->playing && p->wpos < (double)p->audio.frames;
    size_t n = 0;
    if (ok) {
      unsigned ch = p->audio.channels;
      /* Linear-interpolating resampler: source rate -> the rate ALSA selected. */
      double ratio = p->rate ? (double)p->audio.sample_rate / p->rate : 1.0;
      size_t total = p->audio.frames;
      double scale = p->muted ? 0.0 : p->astream ? (double)p->volume / 100.0 * 32767.0
                                                 : ldexp((double)p->volume / 100.0, 16 - (int)p->audio.bits);
      n = PCM_CHUNK;
      for (size_t i = 0; i < n; ++i) {
        double sp = p->wpos + (double)i * ratio;
        size_t i0 = (size_t)sp;
        if (i0 >= total) { n = i; break; }
        size_t i1 = i0 + 1 < total ? i0 + 1 : i0;
        double f = sp - (double)i0;
        if (p->astream) {
          if (i1 >= p->ring_w) { n = i; break; }      /* decoder has not caught up yet */
          const float *a0 = p->ring + (i0 % p->ring_R) * ch, *a1 = p->ring + (i1 % p->ring_R) * ch;
          for (unsigned c = 0; c < ch; ++c) {
            double v = (a0[c] + (a1[c] - (double)a0[c]) * f) * scale;
            buf[i * ch + c] = (int16_t)(v < -32768 ? -32768 : v > 32767 ? 32767 : v);
          }
        } else {
          const int32_t *a0 = p->audio.pcm + i0 * ch, *a1 = p->audio.pcm + i1 * ch;
          for (unsigned c = 0; c < ch; ++c) {
            double v = (a0[c] + (a1[c] - (double)a0[c]) * f) * scale;
            buf[i * ch + c] = (int16_t)(v < -32768 ? -32768 : v > 32767 ? 32767 : v);
          }
        }
      }
      if (n) p->wpos += (double)n * ratio;
      else ok = 0;
    }
    if (ok) pthread_mutex_lock(&p->wlock);
    pthread_mutex_unlock(&p->lock);
    if (!ok) {
      struct timespec ts = {0, 5 * 1000 * 1000};
      nanosleep(&ts, NULL);
      continue;
    }
    /* Only this thread writes; close/open happen with playing==0 or under flush. */
    AUDIO_play(&p->out, (char *)buf, (int)n);
    pthread_mutex_unlock(&p->wlock);
  }
  return NULL;
}

/* Audio decoder: keeps the ring filled a few seconds ahead of the play position. */
static void *adec_thread(void *arg)
{
  Player *p = arg;
  unsigned ch = p->audio.channels;
  float *tmp = malloc((size_t)1024 * ch * sizeof(float));
  uint64_t dgen = (uint64_t)-1;
  int eof = 0;
  while (tmp && p->srun) {
    pthread_mutex_lock(&p->lock);
    if (dgen != p->sgen) {            /* seek / resync requested */
      dgen = p->sgen;
      cats_m4s_audio_seek(p->sa, p->ring_w);
      eof = 0;
    }
    uint64_t rpos = p->wpos < 0 ? 0 : (uint64_t)p->wpos;
    size_t used = p->ring_w > rpos ? (size_t)(p->ring_w - rpos) : 0;
    size_t room = p->ring_R > used ? p->ring_R - used : 0;
    pthread_mutex_unlock(&p->lock);
    if (eof || room < 1024) {
      struct timespec ts = {0, 5 * 1000 * 1000};
      nanosleep(&ts, NULL);
      continue;
    }
    size_t got = cats_m4s_audio_read(p->sa, tmp, 1024);
    pthread_mutex_lock(&p->lock);
    if (dgen == p->sgen) {
      if (!got) eof = 1;
      for (size_t i = 0; i < got; ++i)
        memcpy(p->ring + ((p->ring_w + i) % p->ring_R) * ch, tmp + i * ch, ch * sizeof(float));
      p->ring_w += got;
    }
    pthread_mutex_unlock(&p->lock);
  }
  free(tmp);
  return NULL;
}

/* Video decoder: always works toward the frame the UI asked for; late frames are skipped. */
static void *vdec_thread(void *arg)
{
  Player *p = arg;
  pthread_mutex_lock(&p->vlock);
  while (p->srun) {
    if (p->vreq < 0 || p->vreq == p->vdone) {
      struct timespec ts;
      clock_gettime(CLOCK_REALTIME, &ts);
      ts.tv_nsec += 30 * 1000 * 1000;
      if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
      pthread_cond_timedwait(&p->vcond, &p->vlock, &ts);
      continue;
    }
    int64_t t = p->vreq;
    uint8_t *dst = p->vb[p->vwi];
    pthread_mutex_unlock(&p->vlock);
    int rc = cats_m4s_video_get(p->sv, (uint64_t)t, dst);
    pthread_mutex_lock(&p->vlock);
    p->vdone = t;
    if (!rc) { p->vri = p->vwi; p->vwi ^= 1; p->vready = t; }
  }
  pthread_mutex_unlock(&p->vlock);
  return NULL;
}

static void stream_stop(void)
{
  Player *p = &P;
  if (!p->sa && !p->sv) return;
  p->srun = 0;
  pthread_cond_broadcast(&p->vcond);
  if (p->athr_on) pthread_join(p->athr, NULL);
  if (p->vthr_on) pthread_join(p->vthr, NULL);
  p->athr_on = p->vthr_on = 0;
  cats_m4s_audio_close(p->sa);
  cats_m4s_video_close(p->sv);
  p->sa = NULL; p->sv = NULL;
  free(p->ring); p->ring = NULL;
  free(p->vb[0]); free(p->vb[1]); p->vb[0] = p->vb[1] = NULL;
  if (p->map) munmap((void *)p->map, p->map_n);
  p->map = NULL;
  p->astream = p->vstream = 0;
}

static void audio_close(void)
{
  Player *p = &P;
  pthread_mutex_lock(&p->wlock);
  pthread_mutex_lock(&p->lock);
  if (p->pcm_open) { p->pcm_open = 0; AUDIO_close(&p->out); }
  pthread_mutex_unlock(&p->lock);
  pthread_mutex_unlock(&p->wlock);
}

static int audio_open(void)
{
  Player *p = &P;
  audio_close();
  if (!p->has_audio || p->audio.channels == 0 || p->audio.channels > 8) return -1;
  AUDIO a;
  memset(&a, 0, sizeof a);
  if (AUDIO_init(&a, "default", p->audio.sample_rate, (int)p->audio.channels, PCM_CHUNK, 1, 0)) return -1;
  pthread_mutex_lock(&p->lock);
  p->out = a;
  p->rate = a.freq;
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
    p->wpos = f < (double)p->audio.frames ? f : (double)p->audio.frames;
    if (p->astream) { p->ring_w = (uint64_t)p->wpos; p->sgen++; }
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
    p->wpos = f < (double)p->audio.frames ? f : (double)p->audio.frames;
    if (p->astream) { p->ring_w = (uint64_t)p->wpos; p->sgen++; }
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
} Loader;
static Loader L = {.pending = -1};

static void *load_thread(void *arg)
{
  Loader *l = arg;
  size_t size;
  uint8_t *data = lm_read_file(l->path, &size);
  if (!data) l->readfail = 1;
  else {
    l->ha = !decode_any(MEDIA_audio, data, size, l->path, &l->a);
    l->hv = !decode_any(MEDIA_video, data, size, l->path, &l->v);
    if (!l->hv) l->hi = !decode_any(MEDIA_image, data, size, l->path, &l->i);
    free(data);
  }
  atomic_store(&l->done, 1);
  return NULL;
}

static void begin_playback(int idx);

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
    int n = l->pending;
    l->pending = -1;
    load_index(n);
    return;
  }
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

static void begin_playback(int idx)
{
  Player *p = &P;
  const char *path = p->list[idx];
  double da = p->has_audio ? (double)p->audio.frames / p->audio.sample_rate : 0;
  double dv = p->has_video ? p->video.frames / video_fps() : 0;
  p->duration = da > dv ? da : dv;
  p->noaudio = 0;
  if (p->has_audio && audio_open() < 0) { p->noaudio = 1; set_status("Audio device unavailable"); }
  else {
    char s[256];
    if (p->has_video) snprintf(s, sizeof s, "%ux%u  %.2f fps%s", p->video.width, p->video.height, video_fps(),
                               p->has_audio ? "  +audio" : "");
    else if (p->has_audio) snprintf(s, sizeof s, "%u Hz  %u ch  %u bit", p->audio.sample_rate, p->audio.channels,
                                    p->audio.bits);
    else snprintf(s, sizeof s, "%ux%u image", p->image.width, p->image.height);
    set_status(s);
  }
  if (p->e_title >= 0) luna_set_text(p->e_title, lm_base(path));
  p->layout_dirty = 1;
  p->tex_w = p->tex_h = 0;
  seek_to(0);
  set_playing(p->has_audio || p->has_video);
  refresh_list();
}

/* mp4/m4a: map the file and decode incrementally. Returns 1 when streaming was set up. */
static int stream_open(int idx)
{
  Player *p = &P;
  int fd = open(p->list[idx], O_RDONLY);
  if (fd < 0) return 0;
  struct stat st;
  if (fstat(fd, &st) || st.st_size < 16) { close(fd); return 0; }
  void *m = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);
  if (m == MAP_FAILED) return 0;
  cats_m4s_audio *sa = cats_m4s_audio_open(m, (size_t)st.st_size);
  cats_m4s_video *sv = cats_m4s_video_open(m, (size_t)st.st_size);
  if (!sa && !sv) { munmap(m, (size_t)st.st_size); return 0; }
  p->map = m;
  p->map_n = (size_t)st.st_size;
  p->srun = 1;
  if (sa) {
    p->sa = sa;
    p->audio.sample_rate = sa->rate;
    p->audio.channels = sa->ch;
    p->audio.bits = 16;
    p->audio.frames = (size_t)cats_m4s_audio_frames(sa);
    p->ring_R = (size_t)sa->rate * 3;
    p->ring = malloc(p->ring_R * sa->ch * sizeof(float));
    p->ring_w = 0; p->sgen = 0; p->wpos = 0;
    if (p->ring) { p->has_audio = p->astream = 1; pthread_create(&p->athr, NULL, adec_thread, p); p->athr_on = 1; }
  }
  if (sv) {
    p->sv = sv;
    p->video.width = sv->width;
    p->video.height = sv->height;
    p->video.fps_num = sv->fps_num;
    p->video.fps_den = sv->fps_den;
    p->video.frames = (size_t)cats_m4s_video_frames(sv);
    size_t fb = (size_t)sv->width * sv->height * 4;
    p->vb[0] = malloc(fb); p->vb[1] = malloc(fb);
    p->vri = 0; p->vwi = 1; p->v_have = 0;
    p->vreq = p->vdone = p->vready = -1;
    if (p->vb[0] && p->vb[1]) { p->has_video = p->vstream = 1; pthread_create(&p->vthr, NULL, vdec_thread, p); p->vthr_on = 1; }
  }
  return 1;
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
  if (stream_open(idx)) { begin_playback(idx); return 0; }
  memset(&l->a, 0, sizeof l->a); memset(&l->v, 0, sizeof l->v); memset(&l->i, 0, sizeof l->i);
  l->ha = l->hv = l->hi = l->readfail = 0;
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
    "  <div id=\"left\">"
  "    <div id=\"stage\"><div id=\"screen\"></div><div id=\"hint\">Drop files here</div></div>"
  "    <div id=\"controls\">"
  "      <div id=\"seek\"><div id=\"fill\"></div><div id=\"knob\"></div></div>"
  "      <div id=\"row\">"
  "        <button id=\"play\" class=\"main\" onclick=\"lm_play\">▶</button>"
  "        <button id=\"stop\" onclick=\"lm_stop\">■</button>"
  "        <button id=\"prev\" onclick=\"lm_prev\">⏮</button>"
  "        <button id=\"rew\" onclick=\"lm_rew\">⏪</button>"
  "        <button id=\"fwd\" onclick=\"lm_fwd\">⏩</button>"
  "        <button id=\"next\" onclick=\"lm_next\">⏭</button>"
  "        <span id=\"time\">0:00 / 0:00</span>"
  "        <span class=\"sp\"></span>"
  "        <button id=\"loop\" onclick=\"lm_loop\">Loop</button>"
  "        <button id=\"lst\" class=\"on\" onclick=\"lm_list\">List</button>"
  "        <button id=\"full\" onclick=\"lm_full\">Full</button>"
  "        <button id=\"mute\" onclick=\"lm_mute\">Vol</button>"
  "        <div id=\"vol\"><div id=\"volfill\"></div><div id=\"vknob\"></div></div>"
  "      </div>"
  "    </div>"
  "    <div id=\"statusbar\"><span id=\"title\">LMPlayer</span><span id=\"status\"></span></div>"
  "  </div>"
  "  <div id=\"side\"><div id=\"sidehead\">Playlist</div><div id=\"list\"></div></div>"
  "</body>";

static const char *css =
  "body{display:flex;flex-direction:row;width:100%;height:100%;background:#000;color:#d8dde8;margin:0;}"
  "#left{flex:1;height:100%;display:flex;flex-direction:column;min-width:0;}"
  "#stage{position:relative;flex:1;background:#000;overflow:hidden;}"
  "#screen{position:absolute;left:0;top:0;width:0;height:0;background-size:100% 100%;}"
  "#hint{position:absolute;left:0;top:45%;width:100%;text-align:center;color:#3b4b66;font-size:22px;}"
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
  "#side{width:260px;height:100%;display:flex;flex-direction:column;background:#141c27;border-left:1px solid #2f4058;}"
  "#side.hidden{display:none;}"
  "#sidehead{padding:7px 10px;font-size:13px;font-weight:bold;background:#222f42;color:#cfe3ff;}"
  "#list{flex:1;overflow:auto;padding:4px;}"
  ".item{padding:5px 8px;font-size:12px;color:#9fb0cb;cursor:pointer;border-radius:4px;}"
  ".item:hover{background:#22314a;}"
  ".cur{color:#fff;background:#2b5a8f;}";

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
}
static void lm_list(LunaElement *e)
{
  (void)e;
  int side = luna_get_element_by_id("side");
  P.list_shown = !P.list_shown;
  if (P.list_shown) { luna_remove_class(side, "hidden"); luna_add_class(P.e_lst, "on"); }
  else { luna_add_class(side, "hidden"); luna_remove_class(P.e_lst, "on"); }
  P.layout_dirty = 1;
}
static void lm_full(LunaElement *e)
{
  (void)e;
  static int fs;
  fs = !fs;
  luna_platform_set_fullscreen(fs);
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
    if (p->vready >= 0 && p->vready != p->shown_frame) {
      upload(p->vb[p->vri], w, h);
      p->shown_frame = (int)p->vready;
      p->v_have = 1;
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
  char a[32], b[32], s[80], st[64];
  lm_fmt_time(a, sizeof a, pos);
  lm_fmt_time(b, sizeof b, p->duration);
  snprintf(s, sizeof s, "%s / %s", a, b);
  luna_set_text_paint_only(p->e_time, s);
  double f = p->duration > 0 ? pos / p->duration : 0;
  if (f < 0) f = 0;
  if (f > 1) f = 1;
  snprintf(st, sizeof st, "width:%.1f%%;", f * 100);
  luna_dom_set_attr(p->e_fill, "style", st);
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
    p->volume = (int)(f * 100 + 0.5);
    char st[32];
    snprintf(st, sizeof st, "width:%d%%;", p->volume);
    luna_dom_set_attr(p->e_volfill, "style", st);
  }
}

static int on_mouse_button(int button, int action, int mods, double x, double y, void *ud)
{
  (void)mods; (void)ud;
  if (button != LUNA_MOUSE_BUTTON_LEFT) return 0;
  if (action == LUNA_RELEASE) { P.dragging = 0; return 0; }
  int hit = luna_element_at_point(x, y);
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
  case 265: P.volume = P.volume > 95 ? 100 : P.volume + 5; goto vol;
  case 264: P.volume = P.volume < 5 ? 0 : P.volume - 5; goto vol;
  case 'N': if (action == LUNA_PRESS) next_track(+1); return 1;
  case 'P': if (action == LUNA_PRESS) next_track(-1); return 1;
  case 'L': if (action == LUNA_PRESS) lm_loop(NULL); return 1;
  case 'F': if (action == LUNA_PRESS) lm_full(NULL); return 1;
  case 'M': if (action == LUNA_PRESS) lm_mute(NULL); return 1;
  case 'S': if (action == LUNA_PRESS) lm_stop(NULL); return 1;
  case 'Q':
  case LUNA_KEY_ESCAPE: P.quit = 1; return 1;
  }
  return 0;
vol: {
    char st[32];
    snprintf(st, sizeof st, "width:%d%%;", P.volume);
    luna_dom_set_attr(P.e_volfill, "style", st);
    return 1;
  }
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
  p->list_shown = 1;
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
  if (L.busy) { pthread_join(L.th, NULL); L.busy = 0; free(L.path); }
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
  p->shown_frame = -1;
  for (int i = 1; i < argc; ++i) add_path(argv[i]);

  p->audio_run = 1;
  pthread_create(&p->thread, NULL, audio_thread, p);

  LunaAppConfig cfg = {0};
  cfg.title = "lmplayer";
  cfg.width = 960;
  cfg.height = 640;
  cfg.resizable = 1;
  cfg.vsync = 1;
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
