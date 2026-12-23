/* cats_mdct.h - O(n log n) MDCT / IMDCT shared by the lossy audio codecs.
 *
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * n is the number of coefficients: a power of two, 8..CATS_MDCT_MAX.
 *	dct4 : y[k] = sum_{i<n}  x[i] cos(pi/n (i + 1/2)(k + 1/2))
 *	mdct : X[k] = sum_{i<2n} x[i] cos(pi/n (i + 1/2 + n/2)(k + 1/2))
 *	imdct: y[i] = sum_{k<n}  X[k] cos(pi/n (i + 1/2 + n/2)(k + 1/2)), i < 2n
 * No scaling and no window: callers apply their own. One n/2-point complex FFT each.
 * Buffers must not overlap; `work` is scratch for n doubles.
 */
#ifndef CATS_MDCT_H
#define CATS_MDCT_H
#include <math.h>

#define CATS_MDCT_MAX 8192u

typedef struct {
  int ready;
  double *tw;                /* exp(-i pi (k + 1/8) / n), k < n/2 */
  double *fr;                /* per FFT pass of length len (8..n/2): exp(-2 pi i j / len), j < len/2,
                              * one pass after another, so a pass reads its factors in order */
} cats_mdct__plan;

#if defined(__GNUC__) || defined(__clang__)
#define CATS_MDCT__LOAD(p) __atomic_load_n(p, __ATOMIC_ACQUIRE)
#define CATS_MDCT__STORE(p, v) __atomic_store_n(p, v, __ATOMIC_RELEASE)
#else
#define CATS_MDCT__LOAD(p) (*(volatile int *)(p))
#define CATS_MDCT__STORE(p, v) (*(volatile int *)(p) = (v))
#endif

/* Tables live in zero-initialized storage: sizes that are never used cost no memory. Threads that race on
 * the first use write identical values, and `ready` is only published after the table is complete. */
static inline const cats_mdct__plan *cats_mdct__get(unsigned n)
{
  static cats_mdct__plan plans[16];
  static double pool[4 * CATS_MDCT_MAX];     /* size n takes 2n doubles at offset 2n (2n - 8 used) */
  unsigned bits = 0, k;
  cats_mdct__plan *p;
  while ((1u << bits) < n) {
    bits++;
  }
  p = &plans[bits];
  if (!CATS_MDCT__LOAD(&p->ready)) {
    const double pi = 3.14159265358979323846264338327950288;
    double *tw = pool + 2 * n, *fr = tw + n;
    for (k = 0; k < n / 2; k++) {
      double a = -pi * (k + 0.125) / n;
      tw[2 * k] = cos(a);
      tw[2 * k + 1] = sin(a);
    }
    {
      double *f = fr;
      unsigned len;
      for (len = 8; len <= n / 2; len <<= 1)
        for (k = 0; k < len / 2; k++) {
          double a = -2.0 * pi * k / len;
          *f++ = cos(a);
          *f++ = sin(a);
        }
    }
    p->tw = tw;
    p->fr = fr;
    CATS_MDCT__STORE(&p->ready, 1);
  }
  return p;
}

static inline void cats_mdct_dct4(const double *x, unsigned n, double *y)
{
  const cats_mdct__plan *p = cats_mdct__get(n);
  const double *tw = p->tw, *fr = p->fr;
  const unsigned h = n / 2;
  unsigned i, j, k, len;
  /* pre-rotation, stored in bit-reversed order */
  for (k = 0, j = 0; k < h; k++) {
    double re = x[2 * k], im = x[n - 1 - 2 * k], c = tw[2 * k], s = tw[2 * k + 1];
    unsigned bit = h >> 1;
    y[2 * j] = re * c - im * s;
    y[2 * j + 1] = re * s + im * c;
    for (; j & bit; bit >>= 1) {
      j ^= bit;
    }
    j |= bit;
  }
  /* the first two radix-2 stages only multiply by 1 and -i */
  for (i = 0; i < 2 * h; i += 8) {
    double *z = y + i;
    double ar = z[0] + z[2], ai = z[1] + z[3], br = z[0] - z[2], bi = z[1] - z[3];
    double cr = z[4] + z[6], ci = z[5] + z[7], dr = z[4] - z[6], di = z[5] - z[7];
    z[0] = ar + cr; z[1] = ai + ci;
    z[4] = ar - cr; z[5] = ai - ci;
    z[2] = br + di; z[3] = bi - dr;
    z[6] = br - di; z[7] = bi + dr;
  }
  for (len = 8; len <= h; fr += len, len <<= 1) {
    for (i = 0; i < 2 * h; i += 2 * len) {
      double *a = y + i, *b = a + len;
      for (j = 0; j < len; j += 2) {
        double tr = b[j] * fr[j] - b[j + 1] * fr[j + 1], ti = b[j] * fr[j + 1] + b[j + 1] * fr[j];
        double ar = a[j], ai = a[j + 1];
        a[j] = ar + tr; a[j + 1] = ai + ti;
        b[j] = ar - tr; b[j + 1] = ai - ti;
      }
    }
  }
  /* post-rotation: outputs 2m and n-1-2m; bins m and h-1-m share four slots, so this works in place */
  for (i = 0, j = h - 1; i < j; i++, j--) {
    double ar = y[2 * i], ai = y[2 * i + 1], br = y[2 * j], bi = y[2 * j + 1];
    y[2 * i] = ar * tw[2 * i] - ai * tw[2 * i + 1];
    y[2 * j + 1] = -(ar * tw[2 * i + 1] + ai * tw[2 * i]);
    y[2 * j] = br * tw[2 * j] - bi * tw[2 * j + 1];
    y[2 * i + 1] = -(br * tw[2 * j + 1] + bi * tw[2 * j]);
  }
}

/* in: 2n samples (already windowed), out: n coefficients */
static inline void cats_mdct_forward(const double *in, unsigned n, double *out, double *work)
{
  unsigned i, h = n / 2;
  for (i = 0; i < h; i++) {
    work[i] = -in[3 * h - 1 - i] - in[3 * h + i];
    work[h + i] = in[i] - in[n - 1 - i];
  }
  cats_mdct_dct4(work, n, out);
}

/* in: n coefficients, out: 2n samples (not windowed) */
static inline void cats_mdct_inverse(const double *in, unsigned n, double *out, double *work)
{
  unsigned i, h = n / 2;
  cats_mdct_dct4(in, n, work);
  for (i = 0; i < h; i++) {
    out[i] = work[h + i];
    out[h + i] = -work[n - 1 - i];
    out[n + i] = -work[h - 1 - i];
    out[n + h + i] = -work[i];
  }
}
#endif /* CATS_MDCT_H */
