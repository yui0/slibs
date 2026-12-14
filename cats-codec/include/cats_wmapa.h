/* cats_wmapa.h - streaming WMA Professional audio from an ASF (.wma / .wmv) file.
 *
 *   cats_wmapa *a = cats_wmapa_open(file, n);   // NULL unless the file has a 0x0162 (WMA Pro) or 0x0161 (WMA v2) stream
 *   a->rate, a->ch, cats_wmapa_frames(a)
 *   size_t got = cats_wmapa_read(a, out, nframes);   // interleaved float, 0 at the end
 *   cats_wmapa_seek(a, frame);
 *   cats_wmapa_close(a);
 *
 * `file` must stay mapped while the reader is open.  Several readers (and a cats_wmvs) can share one mapping;
 * each opens its own ASF index.  MPL-2.0. */
#ifndef CATS_WMAPA_H
#define CATS_WMAPA_H
#include "cats_asf.h"
#include "cats_wmapd.h"
#include "cats_wmav.h"

typedef struct {
  cats_asf *asf;
  cats_wmapd *dec;    /* WMA Professional (0x0162) */
  cats_wmav *std;     /* WMA Standard v2 (0x0161) */
  unsigned rate, ch;
  uint64_t frames;
  size_t next;        /* next audio object to decode */
  uint8_t *buf;
  const float *pcm;   /* decoded, not yet delivered */
  size_t pcm_n, pcm_pos;
  uint64_t pos;       /* absolute index of the next sample delivered */
  uint64_t skip;      /* samples to drop (seek) */
  int ended;
} cats_wmapa;

static inline void cats_wmapa_close(cats_wmapa *a)
{
  if (!a) return;
  cats_wmapd_free(a->dec);
  cats_wmav_free(a->std);
  cats_asf_close(a->asf);
  free(a->buf);
  free(a);
}

static inline uint64_t cats_wmapa_frames(const cats_wmapa *a) { return a->frames; }

static inline cats_wmapa *cats_wmapa_open(const void *file, size_t n)
{
  cats_wmapa *a = (cats_wmapa *)calloc(1, sizeof *a);
  if (!a) return NULL;
  a->asf = cats_asf_open(file, n);
  if (!a->asf || !a->asf->has_audio || (a->asf->aud.tag != 0x0162 && a->asf->aud.tag != 0x0161) || !a->asf->a.count) goto fail;
  const cats_asf_audio *au = &a->asf->aud;
  if (au->tag == 0x0161) a->std = cats_wmav_new(au->extra, au->extra_n, au->channels, au->rate, au->avg_bytes * 8, au->block_align);
  else a->dec = cats_wmapd_new(au->extra, au->extra_n, au->channels, au->rate, au->block_align);
  if (!a->dec && !a->std) goto fail;
  a->rate = au->rate;
  a->ch = au->channels;
  size_t mx = 0;
  for (size_t i = 0; i < a->asf->a.count; i++)
    if (a->asf->a.pk[i].size > mx) mx = a->asf->a.pk[i].size;
  a->buf = (uint8_t *)malloc(mx + 16);
  if (!a->buf) goto fail;
  if (a->asf->play_ms > a->asf->preroll_ms) a->frames = (a->asf->play_ms - a->asf->preroll_ms) * a->rate / 1000;
  else {
    int64_t last = a->asf->a.pk[a->asf->a.count - 1].pts;
    a->frames = (uint64_t)(last > 0 ? last : 0) * a->rate / 1000 + (a->dec ? a->dec->spf : (unsigned)a->std->frame_len) * 4;
  }
  return a;
fail:
  cats_wmapa_close(a);
  return NULL;
}

/* decode objects until some PCM is buffered; 0 at the end of the stream */
static inline int cats_wmapa__fill(cats_wmapa *a)
{
  while (a->pcm_pos >= a->pcm_n) {
    if (a->next >= a->asf->a.count) {
      a->ended = 1;
      return 0;
    }
    size_t i = a->next++;
    if (cats_asf_read(a->asf, &a->asf->a, i, a->buf)) continue;
    int r = a->std ? cats_wmav_packet(a->std, a->buf, a->asf->a.pk[i].size, &a->pcm) : cats_wmapd_packet(a->dec, a->buf, a->asf->a.pk[i].size, &a->pcm);
    a->pcm_n = r > 0 ? (size_t)r : 0;
    a->pcm_pos = 0;
  }
  return 1;
}

static inline size_t cats_wmapa_read(cats_wmapa *a, float *out, size_t nframes)
{
  size_t done = 0;
  while (done < nframes) {
    if (a->pcm_pos >= a->pcm_n && !cats_wmapa__fill(a)) break;
    size_t avail = a->pcm_n - a->pcm_pos;
    if (a->skip) {
      size_t s = a->skip < avail ? (size_t)a->skip : avail;
      a->pcm_pos += s;
      a->skip -= s;
      a->pos += s;
      continue;
    }
    size_t k = avail < nframes - done ? avail : nframes - done;
    memcpy(out + done * a->ch, a->pcm + a->pcm_pos * a->ch, k * a->ch * sizeof(float));
    a->pcm_pos += k;
    a->pos += k;
    done += k;
  }
  return done;
}

static inline int cats_wmapa_seek(cats_wmapa *a, uint64_t frame)
{
  const cats_asf_stream *s = &a->asf->a;
  int64_t t = (int64_t)(frame * 1000 / a->rate) - 150;
  size_t q = 0;
  size_t lo = 0, hi = s->count;
  while (lo < hi) {
    size_t mid = (lo + hi) / 2;
    if (s->pk[mid].pts <= t) lo = mid + 1;
    else hi = mid;
  }
  q = lo ? lo - 1 : 0;
  if (t < 0) q = 0;
  if (a->std) cats_wmav_reset(a->std); else cats_wmapd_reset(a->dec);
  a->next = q;
  a->pcm_n = a->pcm_pos = 0;
  a->ended = 0;
  uint64_t start = q ? (uint64_t)(s->pk[q].pts > 0 ? s->pk[q].pts : 0) * a->rate / 1000 : 0;
  a->pos = start;
  a->skip = frame > start ? frame - start : 0;
  return 0;
}

#endif /* CATS_WMAPA_H */
