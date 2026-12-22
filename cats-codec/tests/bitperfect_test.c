/* Every lossless audio codec must return the exact samples at every bit depth it accepts (left-justified when the
 * container is wider), and lossy encoders must not drop what lies below 16 bits. SPDX-License-Identifier: MPL-2.0 */
#define CATS_AUDIO_DECODE_BITS 24
#include "cats_wav.h"
#include "cats_flac.h"
#include "cats_alac.h"
#include "cats_wavpack.h"
#include "cats_tta.h"
#include "cats_caf.h"
#include "cats_aac.h"
#include "cats_mpeg_audio.h"
#include "cats_vorbis.h"
#include "cats_wma.h"
#include "cats_ac3.h"
#include <stdio.h>

typedef int (*dec_t)(const uint8_t *, size_t, cats_audio *);
typedef int (*enc_t)(const cats_audio *, const cats_options *, uint8_t **, size_t *);

static int lossless(const char *name, dec_t dec, enc_t enc, unsigned max_bits)
{
  static const unsigned bits[] = {8, 12, 16, 20, 24, 32}, chans[] = {1, 2, 6}, rates[] = {44100, 192000};
  int bad = 0;
  uint32_t x = 1;
  for (unsigned b = 0; b < 6; b++)
    for (unsigned c = 0; c < 3; c++)
      for (unsigned m = 0; m < 3; m++) {
        cats_audio a, o;
        uint8_t *file = NULL;
        size_t size = 0, n = m == 2 ? 777 : 5000, total = n * chans[c], i;
        int32_t max = (int32_t)((UINT32_C(1) << (bits[b] - 1)) - 1);
        memset(&a, 0, sizeof a);
        memset(&o, 0, sizeof o);
        a.frames = n; a.channels = chans[c]; a.sample_rate = rates[m & 1]; a.bits = bits[b];
        a.pcm = (int32_t *)malloc(total * 4);
        for (i = 0; i < total; i++) {
          x = x * 1664525u + 1013904223u;
          a.pcm[i] = m == 0 ? (int32_t)(max * 0.9 * sin((double)i * 0.01)) : m == 1 ? (int32_t)x >> (32 - bits[b]) : i % 3 ? max : -max - 1;
        }
        int rc = enc(&a, NULL, &file, &size), ok;
        if (bits[b] > max_bits) ok = rc != CATS_OK;       /* refused, not truncated */
        else {
          ok = !rc && !dec(file, size, &o) && o.frames == n && o.channels == a.channels && o.sample_rate == a.sample_rate && o.bits >= a.bits;
          for (i = 0; ok && i < total; i++) ok = (uint32_t)o.pcm[i] << (32 - o.bits) == (uint32_t)a.pcm[i] << (32 - a.bits);
        }
        if (!ok) { bad++; printf("FAIL %s %u bit %u ch signal %u (rc %d)\n", name, bits[b], chans[c], m, rc); }
        free(a.pcm); free(o.pcm); free(file);
      }
  if (!bad) printf("bit-exact: %s\n", name);
  return bad;
}

/* a -100 dBFS tone in 24-bit PCM: below one 16-bit step */
static int quiet(const char *name, dec_t dec, enc_t enc)
{
  cats_audio a, o;
  uint8_t *file = NULL;
  size_t size = 0, i;
  double e = 0;
  memset(&a, 0, sizeof a);
  memset(&o, 0, sizeof o);
  a.frames = 48000; a.channels = 2; a.sample_rate = 48000; a.bits = 24;
  a.pcm = (int32_t *)malloc(a.frames * 8);
  for (i = 0; i < a.frames * 2; i++) a.pcm[i] = (int32_t)floor(84 * sin((double)(i / 2) * 0.05) + 0.5);
  int rc = enc(&a, NULL, &file, &size);
  if (!rc) rc = dec(file, size, &o);
  if (!rc) for (i = o.frames / 2; i < o.frames * 3 / 2; i++) e += (double)o.pcm[i] * o.pcm[i] / o.frames;
  int ok = !rc && o.bits == 24 && sqrt(2 * e) > 60 && sqrt(2 * e) < 110;
  printf("%s %s: -100 dBFS tone, level %.0f of 84 (rc %d)\n", ok ? "ok" : "FAIL", name, sqrt(2 * e), rc);
  free(a.pcm); free(o.pcm); free(file);
  return !ok;
}

int main(void)
{
  int bad = 0;
  bad += lossless("wav", cats_wav_audio_decode, cats_wav_audio_encode, 32);
  bad += lossless("flac", cats_flac_audio_decode, cats_flac_audio_encode, 32);
  bad += lossless("alac", cats_alac_audio_decode, cats_alac_audio_encode, 32);
  bad += lossless("wavpack", cats_wavpack_audio_decode, cats_wavpack_audio_encode, 32);
  bad += lossless("tta", cats_tta_audio_decode, cats_tta_audio_encode, 24);
  bad += lossless("caf", cats_caf_audio_decode, cats_caf_audio_encode, 32);
  bad += quiet("aac", cats_aac_audio_decode, cats_aac_audio_encode);
  bad += quiet("aac m4a", cats_aac_audio_decode, cats_aac_m4a_audio_encode);
  bad += quiet("mp3", cats_mpeg_audio_audio_decode24, cats_mpeg_audio_audio_encode);
  bad += quiet("vorbis", cats_vorbis_audio_decode, cats_vorbis_audio_encode);
  bad += quiet("wma", cats_wma_audio_decode, cats_wma_audio_encode);
  bad += quiet("ac3", cats_ac3_audio_decode, cats_ac3_audio_encode);
  bad += quiet("eac3", cats_eac3_audio_decode, cats_eac3_audio_encode);
  puts(bad ? "FAILED" : "bitperfect ok");
  return bad != 0;
}
