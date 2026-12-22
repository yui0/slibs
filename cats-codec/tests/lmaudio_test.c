/* lmaudio.h: bit-exact path, resampler quality, dither. No sound device needed. SPDX-License-Identifier: MPL-2.0 */
#define _GNU_SOURCE
#define LMAUDIO_NO_ALSA
#include "../lmaudio.h"

static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); putchar('\n'); } } while (0)

static int32_t get(const uint8_t *p, unsigned width)     /* left-justified */
{
  if (width == 2) { int16_t v; memcpy(&v, p, 2); return (int32_t)((uint32_t)v << 16); }
  if (width == 3) return (int32_t)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 24);
  int32_t v; memcpy(&v, p, 4); return v;
}

static size_t run(const LMSrc *s, const LMFmt *f, double gain, uint8_t *out, size_t cap)
{
  LMRender r = {0};
  double pos = 0;
  size_t n = 0, k;
  while (n < cap && (k = lmr_render(&r, s, f, gain, &pos, out + n * f->ch * f->width, cap - n < 777 ? cap - n : 777))) n += k;
  lmr_free(&r);
  return n;
}

static void exact(void)
{
  static const unsigned bits[] = {8, 16, 20, 24, 32};
  static const LMFmt fm[] = {{48000, 2, 2, 16}, {48000, 2, 3, 24}, {48000, 2, 4, 24}, {48000, 2, 4, 32}};
  enum { N = 20000 };
  int32_t *pcm = malloc(N * 2 * 4), *ring = malloc(N * 2 * 4);
  uint8_t *out = malloc(N * 2 * 4);
  uint32_t x = 1;
  for (unsigned b = 0; b < 5; b++)
    for (unsigned k = 0; k < 4; k++) {
      for (size_t i = 0; i < N * 2; i++) {
        x = x * 1664525u + 1013904223u;
        pcm[i] = (int32_t)x >> (32 - bits[b]);
        ring[i] = (int32_t)((uint32_t)pcm[i] << (32 - bits[b]));
      }
      LMSrc s = {pcm, LMR_PCM, 0, 0, N, N, 1, 2, bits[b], 48000}, q = {ring, LMR_RING_I32, N, 0, N, N, 1, 2, bits[b], 48000};
      int want = bits[b] <= fm[k].valid;
      CHECK(lmr_exact(&s, &fm[k], 1) == want, "exact flag %u in %u", bits[b], fm[k].valid);
      CHECK(!lmr_exact(&s, &fm[k], 0.99), "a volume change is not exact");
      for (int m = 0; m < 2; m++) {
        size_t n = run(m ? &q : &s, &fm[k], 1, out, N), diff = 0;
        CHECK(n == N, "length %zu", n);
        for (size_t i = 0; i < n * 2; i++) diff += get(out + i * fm[k].width, fm[k].width) != ring[i];
        CHECK(!want == !!diff, "%u bit in a %u/%u container: %zu samples differ", bits[b], fm[k].valid, fm[k].width * 8, diff);
      }
    }
  free(pcm); free(ring); free(out);
}

/* residual of the least-squares fit of a sine at f (cycles per sample), in dB below the sine */
static double residual(const uint8_t *out, unsigned width, size_t from, size_t to, double f, double *amp)
{
  double ss = 0, cc = 0, sc = 0, ys = 0, yc = 0, e = 0, w = 0;
  for (size_t i = from; i < to; i++) {
    double v = get(out + i * width, width) / 2147483648.0, a = sin(2 * M_PI * f * i), b = cos(2 * M_PI * f * i);
    ss += a * a; cc += b * b; sc += a * b; ys += v * a; yc += v * b;
  }
  double d = ss * cc - sc * sc, A = (ys * cc - yc * sc) / d, B = (yc * ss - ys * sc) / d;
  for (size_t i = from; i < to; i++) {
    double v = get(out + i * width, width) / 2147483648.0, y = A * sin(2 * M_PI * f * i) + B * cos(2 * M_PI * f * i);
    e += (v - y) * (v - y); w += y * y;
  }
  *amp = sqrt(A * A + B * B);
  return 10 * log10(w / e);
}

static void resample(void)
{
  static const struct { unsigned in, out; double hz; } t[] = {
    {44100, 48000, 997}, {44100, 48000, 19000}, {48000, 44100, 19000}, {96000, 44100, 997}, {192000, 48000, 15000},
    {44100, 192000, 19000}, {8000, 48000, 1000}, {47999, 48000, 997}};
  for (unsigned k = 0; k < sizeof t / sizeof *t; k++) {
    size_t n = t[k].in / 2, cap = t[k].out;
    float *pcm = malloc(n * 4);
    uint8_t *out = malloc(cap * 4);
    int32_t *ip = (int32_t *)(void *)pcm;
    for (size_t i = 0; i < n; i++) ip[i] = (int32_t)floor(0.5 * 2147483647 * sin(2 * M_PI * t[k].hz / t[k].in * i) + 0.5);
    LMSrc s = {ip, LMR_RING_I32, n, 0, n, n, 1, 1, 32, t[k].in};
    LMFmt f = {t[k].out, 1, 4, 32};
    size_t got = run(&s, &f, 1, out, cap), want = (size_t)((double)n * t[k].out / t[k].in + 0.999);
    double a, db = residual(out, 4, got / 8, got - got / 8, t[k].hz / t[k].out, &a);
    printf("resample %6u -> %6u  %5.0f Hz: residual -%.1f dB, level %+.4f dB\n", t[k].in, t[k].out, t[k].hz, db, 20 * log10(a / 0.5));
    CHECK(got + 1 >= want && got <= want + 1, "length %zu want %zu", got, want);
    CHECK(db > 100 && fabs(20 * log10(a / 0.5)) < 0.01, "quality");
    /* a tone above the new Nyquist frequency must vanish */
    if (t[k].out < t[k].in) {
      for (size_t i = 0; i < n; i++) ip[i] = (int32_t)(0.5 * 2147483647 * sin(2 * M_PI * (t[k].out * 0.5 + 500) / t[k].in * i));
      got = run(&s, &f, 1, out, cap);
      double e = 0;
      for (size_t i = got / 8; i < got - got / 8; i++) { double v = get(out + i * 4, 4) / 2147483648.0; e += v * v; }
      e = 10 * log10(e / (got * 0.75) / 0.125 + 1e-30);
      printf("         %6u -> %6u  alias %.1f dB\n", t[k].in, t[k].out, e);
      CHECK(e < -90, "alias");
    }
    free(pcm); free(out);
  }
}

static void stream(void)
{
  /* a decoder that is behind: nothing is rendered past what it delivered, and no sample is lost or repeated */
  enum { N = 30000, RING = 4096 };
  int32_t *ring = malloc(RING * 4);
  uint8_t *out = malloc(N * 8), *ref = malloc(N * 8);
  int32_t *all = malloc(N * 4);
  for (int i = 0; i < N; i++) all[i] = (int32_t)(1e9 * sin(i * .05));
  for (int m = 0; m < 2; m++) {
    LMFmt f = {m ? 48000 : 44100, 1, 4, 32};
    LMSrc whole = {all, LMR_RING_I32, N, 0, N, N, 1, 1, 32, 44100};
    size_t want = run(&whole, &f, 1, ref, N * 2), n = 0;
    LMRender r = {0};
    double pos = 0;
    uint64_t w = 0;
    unsigned hist = lmr_history(44100, f.rate);
    for (int guard = 0; guard < 100000; guard++) {
      while (w < N && w + 1 <= (uint64_t)pos + RING - hist && guard % 3) { ring[w % RING] = all[w]; w++; if (w % 300 == 0) break; }
      LMSrc s = {ring, LMR_RING_I32, RING, w > RING ? w - RING : 0, w, N, w == N, 1, 32, 44100};
      n += lmr_render(&r, &s, &f, 1, &pos, out + n * 4, 1024);
      if (pos >= N) break;
    }
    CHECK(n == want && !memcmp(out, ref, n * 4), "streamed output differs (%zu, %zu)", n, want);
    lmr_free(&r);
  }
  free(ring); free(out); free(ref); free(all);
}

static void dither(void)
{
  /* a tone of a quarter of a 16-bit step survives; silence stays silent */
  enum { N = 200000 };
  float *x = malloc(N * 4);
  uint8_t *out = malloc(N * 2);
  LMSrc s = {x, LMR_RING_F32, N, 0, N, N, 1, 1, 32, 48000};
  LMFmt f = {48000, 1, 2, 16};
  double c = 0;
  for (int i = 0; i < N; i++) x[i] = (float)(0.25 / 32768 * sin(i * .05));
  run(&s, &f, 1, out, N);
  for (int i = 0; i < N; i++) c += get(out + i * 2, 2) / 65536.0 * sin(i * .05) * 2 / N;
  printf("dither: 0.25 LSB tone comes back as %.3f LSB\n", c);
  CHECK(fabs(c - 0.25) < 0.02, "dither");
  memset(x, 0, N * 4);
  run(&s, &f, 0.5, out, N);
  size_t nz = 0;
  for (int i = 0; i < N * 2; i++) nz += out[i] != 0;
  CHECK(!nz, "silence is not silent");
  free(x); free(out);
}

int main(void)
{
  exact();
  resample();
  stream();
  dither();
  puts(bad ? "FAILED" : "lmaudio ok");
  return bad != 0;
}
