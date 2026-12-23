/* cats_simd128.h - the small subset of SSE2 integer intrinsics used by the codecs, on any compiler with GCC vector extensions.
 *
 * x86 with SSE2: the real <emmintrin.h>.  Anything else (aarch64, arm NEON, ...): the same _mm_* names, implemented with
 * portable vector code that GCC / Clang lower to NEON etc.  Define CATS_SIMD128_PORTABLE to use the portable version on x86 too
 * (for testing).  CATS_SIMD128 is defined when 128-bit vectors are available.  MPL-2.0. */
#ifndef CATS_SIMD128_H
#define CATS_SIMD128_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if defined(CATS_SIMD128_OFF)
/* no SIMD: scalar code only */
#elif defined(__SSE2__) && !defined(CATS_SIMD128_PORTABLE)
#include <emmintrin.h>
#define CATS_SIMD128 1
#if defined(__GNUC__) || defined(__clang__)
/* functions that need SSSE3; call them only when __builtin_cpu_supports("ssse3") */
#include <tmmintrin.h>
#define CATS_SSSE3_FN __attribute__((target("ssse3")))
#endif
#elif (defined(__GNUC__) || defined(__clang__)) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define CATS_SIMD128 1
#define CATS_SIMD128_EMULATED 1

typedef long long cats_v128 __attribute__((vector_size(16), __may_alias__));
typedef uint8_t cats_vu8 __attribute__((vector_size(16)));
typedef int8_t cats_vs8 __attribute__((vector_size(16)));
typedef uint16_t cats_vu16 __attribute__((vector_size(16)));
typedef int16_t cats_vs16 __attribute__((vector_size(16)));
typedef uint32_t cats_vu32 __attribute__((vector_size(16)));
typedef int32_t cats_vs32 __attribute__((vector_size(16)));
typedef uint8_t cats_vu8x8 __attribute__((vector_size(8)));
typedef int32_t cats_vs32x8 __attribute__((vector_size(32)));

#define __m128i cats_v128
#define __m128d cats_v128

#define CV_U8(x) ((cats_vu8)(x))
#define CV_S8(x) ((cats_vs8)(x))
#define CV_U16(x) ((cats_vu16)(x))
#define CV_S16(x) ((cats_vs16)(x))
#define CV_U32(x) ((cats_vu32)(x))
#define CV_S32(x) ((cats_vs32)(x))
#define CV_V(x) ((cats_v128)(x))

static inline cats_v128 cats_v_setzero(void) { cats_v128 z = {0, 0}; return z; }
static inline cats_v128 cats_v_set1_epi8(char a) { cats_vs8 v = {a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a}; return CV_V(v); }
static inline cats_v128 cats_v_set1_epi16(short a) { cats_vs16 v = {a, a, a, a, a, a, a, a}; return CV_V(v); }
static inline cats_v128 cats_v_set1_epi32(int a) { cats_vs32 v = {a, a, a, a}; return CV_V(v); }
static inline cats_v128 cats_v_set_epi8(char e15, char e14, char e13, char e12, char e11, char e10, char e9, char e8, char e7, char e6, char e5, char e4, char e3, char e2, char e1, char e0)
{
  cats_vs8 v = {e0, e1, e2, e3, e4, e5, e6, e7, e8, e9, e10, e11, e12, e13, e14, e15};
  return CV_V(v);
}
static inline cats_v128 cats_v_cvtsi32(int a) { cats_vs32 v = {a, 0, 0, 0}; return CV_V(v); }
static inline int cats_v_cvtsi128(cats_v128 a) { return CV_S32(a)[0]; }

static inline cats_v128 cats_v_loadl(const void *p) { uint64_t t; memcpy(&t, p, 8); cats_v128 v = {(long long)t, 0}; return v; }
static inline cats_v128 cats_v_loadu(const void *p) { cats_v128 v; memcpy(&v, p, 16); return v; }
static inline void cats_v_storel(void *p, cats_v128 a) { memcpy(p, &a, 8); }
static inline void cats_v_storeu(void *p, cats_v128 a) { memcpy(p, &a, 16); }

static inline cats_v128 cats_v_and(cats_v128 a, cats_v128 b) { return a & b; }
static inline cats_v128 cats_v_or(cats_v128 a, cats_v128 b) { return a | b; }
static inline cats_v128 cats_v_xor(cats_v128 a, cats_v128 b) { return a ^ b; }
static inline int cats_v_movemask8(cats_v128 a)
{
  signed char b[16];
  int m = 0;
  memcpy(b, &a, 16);
  for (int i = 0; i < 16; i++) m |= (b[i] < 0) << i;
  return m;
}
static inline cats_v128 cats_v_andnot(cats_v128 a, cats_v128 b) { return ~a & b; }

static inline cats_v128 cats_v_add16(cats_v128 a, cats_v128 b) { return CV_V(CV_U16(a) + CV_U16(b)); }
static inline cats_v128 cats_v_add8(cats_v128 a, cats_v128 b) { return CV_V(CV_U8(a) + CV_U8(b)); }
static inline cats_v128 cats_v_sub8(cats_v128 a, cats_v128 b) { return CV_V(CV_U8(a) - CV_U8(b)); }
static inline cats_v128 cats_v_adds16(cats_v128 a, cats_v128 b)
{
  cats_vu16 x = CV_U16(a), y = CV_U16(b), r = x + y, over = (cats_vu16)(CV_S16(~(x ^ y) & (x ^ r)) < 0), top = (x >> 15) + 32767;
  return CV_V((r & ~over) | (top & over));
}
static inline cats_v128 cats_v_subs16(cats_v128 a, cats_v128 b)
{
  cats_vu16 x = CV_U16(a), y = CV_U16(b), r = x - y, over = (cats_vu16)(CV_S16((x ^ y) & (x ^ r)) < 0), top = (x >> 15) + 32767;
  return CV_V((r & ~over) | (top & over));
}
static inline cats_v128 cats_v_sub16(cats_v128 a, cats_v128 b) { return CV_V(CV_U16(a) - CV_U16(b)); }
static inline cats_v128 cats_v_mullo16(cats_v128 a, cats_v128 b) { return CV_V(CV_U16(a) * CV_U16(b)); }
static inline cats_v128 cats_v_add32(cats_v128 a, cats_v128 b) { return CV_V(CV_U32(a) + CV_U32(b)); }
static inline cats_v128 cats_v_sub32(cats_v128 a, cats_v128 b) { return CV_V(CV_U32(a) - CV_U32(b)); }
static inline cats_v128 cats_v_slli16(cats_v128 a, int n) { return CV_V(CV_U16(a) << n); }
static inline cats_v128 cats_v_srli16(cats_v128 a, int n) { return CV_V(CV_U16(a) >> n); }
static inline cats_v128 cats_v_srai16(cats_v128 a, int n) { return CV_V(CV_S16(a) >> n); }
static inline cats_v128 cats_v_srai32(cats_v128 a, int n) { return CV_V(CV_S32(a) >> n); }

static inline cats_v128 cats_v_min16(cats_v128 a, cats_v128 b) { cats_vs16 x = CV_S16(a), y = CV_S16(b), m = (cats_vs16)(x < y); return CV_V((x & m) | (y & ~m)); }
static inline cats_v128 cats_v_max16(cats_v128 a, cats_v128 b) { cats_vs16 x = CV_S16(a), y = CV_S16(b), m = (cats_vs16)(x > y); return CV_V((x & m) | (y & ~m)); }
static inline cats_v128 cats_v_cmpeq8(cats_v128 a, cats_v128 b) { return CV_V(CV_S8(a) == CV_S8(b)); }
static inline cats_v128 cats_v_cmpeq16(cats_v128 a, cats_v128 b) { return (cats_v128)((cats_vs16)a == (cats_vs16)b); }
static inline cats_v128 cats_v_cmpgt16(cats_v128 a, cats_v128 b) { return (cats_v128)((cats_vs16)a > (cats_vs16)b); }
static inline cats_v128 cats_v_subs_u8(cats_v128 a, cats_v128 b) { cats_vu8 x = CV_U8(a), y = CV_U8(b); return CV_V((x - y) & (cats_vu8)(x > y)); }
static inline cats_v128 cats_v_adds_u8(cats_v128 a, cats_v128 b) { cats_vu8 x = CV_U8(a), y = x + CV_U8(b); return CV_V(y | (cats_vu8)(y < x)); }
static inline cats_v128 cats_v_min_u8(cats_v128 a, cats_v128 b) { cats_vu8 x = CV_U8(a), y = CV_U8(b), m = (cats_vu8)(x < y); return CV_V((x & m) | (y & ~m)); }
static inline cats_v128 cats_v_max_u8(cats_v128 a, cats_v128 b) { cats_vu8 x = CV_U8(a), y = CV_U8(b), m = (cats_vu8)(x > y); return CV_V((x & m) | (y & ~m)); }
/* signed saturation: on overflow (the operands' signs decide) the result is 127 or -128 by the sign of a */
static inline cats_v128 cats_v_adds_s8(cats_v128 a, cats_v128 b)
{
  cats_vu8 x = CV_U8(a), y = CV_U8(b), r = x + y, over = (cats_vu8)(CV_S8(~(x ^ y) & (x ^ r)) < 0), top = (x >> 7) + 127;
  return CV_V((r & ~over) | (top & over));
}
static inline cats_v128 cats_v_subs_s8(cats_v128 a, cats_v128 b)
{
  cats_vu8 x = CV_U8(a), y = CV_U8(b), r = x - y, over = (cats_vu8)(CV_S8((x ^ y) & (x ^ r)) < 0), top = (x >> 7) + 127;
  return CV_V((r & ~over) | (top & over));
}
static inline cats_v128 cats_v_avg_u8(cats_v128 a, cats_v128 b) { cats_vu8 x = CV_U8(a), y = CV_U8(b); return CV_V((x | y) - (((x ^ y) >> 1) & 0x7f)); }

static inline cats_v128 cats_v_madd16(cats_v128 a, cats_v128 b)
{
  /* each 32-bit lane holds two int16: low * low + high * high */
  cats_vs32 x = CV_S32(a), y = CV_S32(b);
  cats_vs32 xl = CV_S32(CV_U32(x) << 16) >> 16, yl = CV_S32(CV_U32(y) << 16) >> 16, xh = x >> 16, yh = y >> 16;
  return CV_V(CV_U32(xl) * CV_U32(yl) + CV_U32(xh) * CV_U32(yh));
}

static inline cats_v128 cats_v_unpack8_lo(cats_v128 a, cats_v128 b) { return CV_V(__builtin_shufflevector(CV_U8(a), CV_U8(b), 0, 16, 1, 17, 2, 18, 3, 19, 4, 20, 5, 21, 6, 22, 7, 23)); }
static inline cats_v128 cats_v_unpack8_hi(cats_v128 a, cats_v128 b) { return CV_V(__builtin_shufflevector(CV_U8(a), CV_U8(b), 8, 24, 9, 25, 10, 26, 11, 27, 12, 28, 13, 29, 14, 30, 15, 31)); }
static inline cats_v128 cats_v_unpack16_lo(cats_v128 a, cats_v128 b) { return CV_V(__builtin_shufflevector(CV_U16(a), CV_U16(b), 0, 8, 1, 9, 2, 10, 3, 11)); }
static inline cats_v128 cats_v_unpack16_hi(cats_v128 a, cats_v128 b) { return CV_V(__builtin_shufflevector(CV_U16(a), CV_U16(b), 4, 12, 5, 13, 6, 14, 7, 15)); }
static inline cats_v128 cats_v_unpack32_lo(cats_v128 a, cats_v128 b) { return CV_V(__builtin_shufflevector(CV_U32(a), CV_U32(b), 0, 4, 1, 5)); }
static inline cats_v128 cats_v_unpack32_hi(cats_v128 a, cats_v128 b) { return CV_V(__builtin_shufflevector(CV_U32(a), CV_U32(b), 2, 6, 3, 7)); }
static inline cats_v128 cats_v_unpack64_lo(cats_v128 a, cats_v128 b) { return __builtin_shufflevector(a, b, 0, 2); }
static inline cats_v128 cats_v_unpack64_hi(cats_v128 a, cats_v128 b) { return __builtin_shufflevector(a, b, 1, 3); }

/* shift right by n = 1..15 bytes */
static inline cats_v128 cats_v_srli_si128(cats_v128 a, int n)
{
  uint8_t t[32] = {0};
  cats_v128 r;
  __builtin_memcpy(t, &a, 16);
  __builtin_memcpy(&r, t + n, 16);
  return r;
}

/* saturating narrowing: signed 16 -> unsigned 8, signed 32 -> signed 16 */
static inline cats_v128 cats_v_packus16(cats_v128 a, cats_v128 b)
{
  const cats_vs16 z = {0, 0, 0, 0, 0, 0, 0, 0}, ff = {255, 255, 255, 255, 255, 255, 255, 255};
  cats_vs16 x = CV_S16(cats_v_min16(cats_v_max16(a, CV_V(z)), CV_V(ff))), y = CV_S16(cats_v_min16(cats_v_max16(b, CV_V(z)), CV_V(ff)));
  cats_vu8x8 lo = __builtin_convertvector(x, cats_vu8x8), hi = __builtin_convertvector(y, cats_vu8x8);
  cats_v128 r = {0, 0};
  memcpy(&r, &lo, 8);
  memcpy((char *)&r + 8, &hi, 8);
  return r;
}
static inline cats_v128 cats_v_packs16(cats_v128 a, cats_v128 b)
{
  const cats_v128 lo = cats_v_set1_epi16(-128), hi = cats_v_set1_epi16(127), o = cats_v_set1_epi16(128), x80 = cats_v_set1_epi8((char)0x80);
  return cats_v_packus16(cats_v_add16(cats_v_max16(lo, cats_v_min16(hi, a)), o), cats_v_add16(cats_v_max16(lo, cats_v_min16(hi, b)), o)) ^ x80;
}
static inline cats_v128 cats_v_packs32(cats_v128 a, cats_v128 b)
{
  cats_vs32 x = CV_S32(a), y = CV_S32(b), lo = {-32768, -32768, -32768, -32768}, hi = {32767, 32767, 32767, 32767};
  cats_vs32 mx = (cats_vs32)(x < lo), my = (cats_vs32)(y < lo);
  x = (x & ~mx) | (lo & mx); y = (y & ~my) | (lo & my);
  mx = (cats_vs32)(x > hi); my = (cats_vs32)(y > hi);
  x = (x & ~mx) | (hi & mx); y = (y & ~my) | (hi & my);
  typedef int16_t cv_s16x4 __attribute__((vector_size(8)));
  cv_s16x4 l = __builtin_convertvector(x, cv_s16x4), h = __builtin_convertvector(y, cv_s16x4);
  cats_v128 r = {0, 0};
  memcpy(&r, &l, 8);
  memcpy((char *)&r + 8, &h, 8);
  return r;
}

#define _mm_setzero_si128 cats_v_setzero
#define _mm_set1_epi8 cats_v_set1_epi8
#define _mm_set1_epi16 cats_v_set1_epi16
#define _mm_set1_epi32 cats_v_set1_epi32
#define _mm_set_epi8 cats_v_set_epi8
#define _mm_cvtsi32_si128 cats_v_cvtsi32
#define _mm_cvtsi128_si32 cats_v_cvtsi128
#define _mm_loadl_epi64(p) cats_v_loadl(p)
#define _mm_loadu_si128(p) cats_v_loadu(p)
#define _mm_storel_epi64(p, a) cats_v_storel(p, a)
#define _mm_storeu_si128(p, a) cats_v_storeu(p, a)
#define _mm_and_si128 cats_v_and
#define _mm_or_si128 cats_v_or
#define _mm_xor_si128 cats_v_xor
#define _mm_movemask_epi8 cats_v_movemask8
#define _mm_andnot_si128 cats_v_andnot
#define _mm_add_epi16 cats_v_add16
#define _mm_sub_epi16 cats_v_sub16
#define _mm_add_epi8 cats_v_add8
#define _mm_sub_epi8 cats_v_sub8
#define _mm_adds_epi16 cats_v_adds16
#define _mm_subs_epi16 cats_v_subs16
#define _mm_min_epu8 cats_v_min_u8
#define _mm_mullo_epi16 cats_v_mullo16
#define _mm_add_epi32 cats_v_add32
#define _mm_sub_epi32 cats_v_sub32
#define _mm_slli_epi16 cats_v_slli16
#define _mm_srli_epi16 cats_v_srli16
#define _mm_srai_epi16 cats_v_srai16
#define _mm_srai_epi32 cats_v_srai32
#define _mm_min_epi16 cats_v_min16
#define _mm_max_epi16 cats_v_max16
#define _mm_cmpeq_epi8 cats_v_cmpeq8
#define _mm_cmpeq_epi16 cats_v_cmpeq16
#define _mm_cmpgt_epi16 cats_v_cmpgt16
#define _mm_subs_epu8 cats_v_subs_u8
#define _mm_adds_epu8 cats_v_adds_u8
#define _mm_max_epu8 cats_v_max_u8
#define _mm_adds_epi8 cats_v_adds_s8
#define _mm_subs_epi8 cats_v_subs_s8
#define _mm_avg_epu8 cats_v_avg_u8
#define _mm_packs_epi16 cats_v_packs16
#define _mm_madd_epi16 cats_v_madd16
#define _mm_unpacklo_epi8 cats_v_unpack8_lo
#define _mm_unpackhi_epi8 cats_v_unpack8_hi
#define _mm_unpacklo_epi16 cats_v_unpack16_lo
#define _mm_unpackhi_epi16 cats_v_unpack16_hi
#define _mm_unpacklo_epi32 cats_v_unpack32_lo
#define _mm_unpackhi_epi32 cats_v_unpack32_hi
#define _mm_unpacklo_epi64 cats_v_unpack64_lo
#define _mm_unpackhi_epi64 cats_v_unpack64_hi
#define _mm_packus_epi16 cats_v_packus16
#define _mm_packs_epi32 cats_v_packs32
#define _mm_srli_si128 cats_v_srli_si128
#endif

#ifdef CATS_SIMD128
#if defined(__GNUC__) || defined(__clang__)
#define CATS_SSE_AI static inline __attribute__((always_inline))
#else
#define CATS_SSE_AI static inline
#endif
/* the first 8 bytes of 16 lines -> 8 vectors, one per column */
static inline void cats_t16x8(const uint8_t *p, ptrdiff_t stride, __m128i o[8])
{
  __m128i a[8], b[4], c[4];
  for (int i = 0; i < 8; i++, p += 2 * stride) a[i] = _mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)p), _mm_loadl_epi64((const __m128i *)(p + stride)));
  for (int j = 0; j < 4; j++) { b[j] = _mm_unpacklo_epi16(a[2 * j], a[2 * j + 1]); c[j] = _mm_unpackhi_epi16(a[2 * j], a[2 * j + 1]); }
  for (int j = 0; j < 2; j++) {
    const __m128i *t = j ? c : b;
    const __m128i x0 = _mm_unpacklo_epi32(t[0], t[1]), y0 = _mm_unpacklo_epi32(t[2], t[3]), x1 = _mm_unpackhi_epi32(t[0], t[1]), y1 = _mm_unpackhi_epi32(t[2], t[3]);
    o[4 * j] = _mm_unpacklo_epi64(x0, y0); o[4 * j + 1] = _mm_unpackhi_epi64(x0, y0);
    o[4 * j + 2] = _mm_unpacklo_epi64(x1, y1); o[4 * j + 3] = _mm_unpackhi_epi64(x1, y1);
  }
}
/* the inverse: 8 columns -> the first 8 bytes of 16 lines */
static inline void cats_t8x16(const __m128i v[8], uint8_t *p, ptrdiff_t stride)
{
  for (int h = 0; h < 2; h++) {
    __m128i a = h ? _mm_unpackhi_epi8(v[0], v[1]) : _mm_unpacklo_epi8(v[0], v[1]), b = h ? _mm_unpackhi_epi8(v[2], v[3]) : _mm_unpacklo_epi8(v[2], v[3]);
    __m128i c = h ? _mm_unpackhi_epi8(v[4], v[5]) : _mm_unpacklo_epi8(v[4], v[5]), d = h ? _mm_unpackhi_epi8(v[6], v[7]) : _mm_unpacklo_epi8(v[6], v[7]);
    __m128i l0 = _mm_unpacklo_epi16(a, b), l1 = _mm_unpackhi_epi16(a, b), r0 = _mm_unpacklo_epi16(c, d), r1 = _mm_unpackhi_epi16(c, d), w[4];
    w[0] = _mm_unpacklo_epi32(l0, r0);
    w[1] = _mm_unpackhi_epi32(l0, r0);
    w[2] = _mm_unpacklo_epi32(l1, r1);
    w[3] = _mm_unpackhi_epi32(l1, r1);
    for (int i = 0; i < 4; i++, p += 2 * stride) {
      _mm_storel_epi64((__m128i *)p, w[i]);
      _mm_storel_epi64((__m128i *)(p + stride), _mm_unpackhi_epi64(w[i], w[i]));
    }
  }
}
#endif

#endif /* CATS_SIMD128_H */
