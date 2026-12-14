/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libvisual-0.4 compatible library, second part: rectangles, cpu/thread/os helpers, vector math, DFT,
 * hash tables, ring buffers, caches, config registry, BMP loader, events, parameters, song info,
 * audio/video helpers (blit, fill, scale, rotate, mirror, depth transform), input/morph/transform plugin
 * types, VisBin and the UI description tree. Independent implementation.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libvisual/libvisual.h>

#define API __attribute__((visibility("default")))
#define NEW0(T) ((T *)calloc(1, sizeof(T)))
#define OBJ(o) VISUAL_OBJECT(o)

/* ------------------------------------------------------------------ rectangles / utils */
API int visual_rectangle_set(VisRectangle *r, int x, int y, int w, int h)
{
  if (!r) return -VISUAL_ERROR_RECTANGLE_NULL;
  r->x = x;
  r->y = y;
  r->width = w;
  r->height = h;
  return VISUAL_OK;
}
static int lv_rect_dtor(VisObject *o) { (void)o; return VISUAL_OK; }
API VisRectangle *visual_rectangle_new(int x, int y, int w, int h)
{
  VisRectangle *r = NEW0(VisRectangle);
  if (!r) return NULL;
  visual_object_initialize(OBJ(r), TRUE, lv_rect_dtor);
  visual_rectangle_set(r, x, y, w, h);
  return r;
}
API int visual_rectangle_copy(VisRectangle *d, VisRectangle *s)
{
  if (!d || !s) return -VISUAL_ERROR_RECTANGLE_NULL;
  return visual_rectangle_set(d, s->x, s->y, s->width, s->height);
}
API int visual_rectangle_clip(VisRectangle *dest, VisRectangle *within, VisRectangle *src)
{
  int x0, y0, x1, y1;
  if (!dest || !within || !src) return -VISUAL_ERROR_RECTANGLE_NULL;
  x0 = src->x > within->x ? src->x : within->x;
  y0 = src->y > within->y ? src->y : within->y;
  x1 = src->x + src->width < within->x + within->width ? src->x + src->width : within->x + within->width;
  y1 = src->y + src->height < within->y + within->height ? src->y + src->height : within->y + within->height;
  if (x1 <= x0 || y1 <= y0) return visual_rectangle_set(dest, 0, 0, 0, 0), -VISUAL_ERROR_RECTANGLE_OUT_OF_BOUNDS;
  return visual_rectangle_set(dest, x0, y0, x1 - x0, y1 - y0);
}
API int visual_rectangle_is_empty(VisRectangle *r) { return !r || r->width <= 0 || r->height <= 0; }
API int visual_rectangle_within(VisRectangle *d, VisRectangle *s)
{
  if (!d || !s) return FALSE;
  return s->x >= d->x && s->y >= d->y && s->x + s->width <= d->x + d->width && s->y + s->height <= d->y + d->height;
}
API int visual_rectangle_within_partially(VisRectangle *d, VisRectangle *s)
{
  if (!d || !s) return FALSE;
  return s->x < d->x + d->width && s->x + s->width > d->x && s->y < d->y + d->height && s->y + s->height > d->y;
}
API int visual_rectangle_position_within(VisRectangle *r, int x, int y) { return r && x >= r->x && y >= r->y && x < r->x + r->width && y < r->y + r->height; }
/* normalisation keeps a rectangle in a unit square: here x/y/width/height are used as 16.16-free ints scaled by 1 */
API int visual_rectangle_normalise(VisRectangle *r)
{
  if (!r) return -VISUAL_ERROR_RECTANGLE_NULL;
  if (r->width < 0) {
    r->x += r->width;
    r->width = -r->width;
  }
  if (r->height < 0) {
    r->y += r->height;
    r->height = -r->height;
  }
  return VISUAL_OK;
}
API int visual_rectangle_normalise_to(VisRectangle *d, VisRectangle *s)
{
  if (!d || !s) return -VISUAL_ERROR_RECTANGLE_NULL;
  visual_rectangle_copy(d, s);
  return visual_rectangle_normalise(d);
}
API int visual_rectangle_denormalise_values(VisRectangle *r, float fx, float fy, int32_t *x, int32_t *y)
{
  if (!r || !x || !y) return -VISUAL_ERROR_RECTANGLE_NULL;
  *x = (int32_t)(fx * (float)(r->width - 1) + 0.5f) + r->x;
  *y = (int32_t)(fy * (float)(r->height - 1) + 0.5f) + r->y;
  return VISUAL_OK;
}
API int visual_rectangle_denormalise_values_neg(VisRectangle *r, float fx, float fy, int32_t *x, int32_t *y)
{
  if (!r || !x || !y) return -VISUAL_ERROR_RECTANGLE_NULL;
  *x = (int32_t)(((fx + 1.0f) * 0.5f) * (float)(r->width - 1) + 0.5f) + r->x;
  *y = (int32_t)(((fy + 1.0f) * 0.5f) * (float)(r->height - 1) + 0.5f) + r->y;
  return VISUAL_OK;
}
API int visual_rectangle_denormalise_many_values(VisRectangle *r, float *fx, float *fy, int32_t *x, int32_t *y, int n)
{
  int i;
  for (i = 0; i < n; i++) visual_rectangle_denormalise_values(r, fx[i], fy[i], &x[i], &y[i]);
  return VISUAL_OK;
}
API int visual_rectangle_denormalise_many_values_neg(VisRectangle *r, float *fx, float *fy, int32_t *x, int32_t *y, int n)
{
  int i;
  for (i = 0; i < n; i++) visual_rectangle_denormalise_values_neg(r, fx[i], fy[i], &x[i], &y[i]);
  return VISUAL_OK;
}
API int visual_utils_is_power_of_2(int n) { return n > 0 && (n & (n - 1)) == 0; }

/* ------------------------------------------------------------------ cpu / threads / os */
static VisCPU lv_cpu;
static int lv_cpu_done;
API void visual_cpu_initialize(void)
{
  if (lv_cpu_done) return;
  memset(&lv_cpu, 0, sizeof lv_cpu);
  visual_object_initialize(OBJ(&lv_cpu), FALSE, NULL);
#if defined(__x86_64__) || defined(__i386__)
  lv_cpu.type = VISUAL_CPU_TYPE_X86;
  lv_cpu.hasTSC = lv_cpu.hasMMX = lv_cpu.hasMMX2 = lv_cpu.hasSSE = lv_cpu.hasSSE2 = 1;
#elif defined(__powerpc__)
  lv_cpu.type = VISUAL_CPU_TYPE_POWERPC;
#else
  lv_cpu.type = VISUAL_CPU_TYPE_OTHER;
#endif
  lv_cpu.cacheline = 64;
  lv_cpu.nrcpu = 1;
  /* the optimised paths of the original are not present: everything is reported disabled */
  lv_cpu_done = 1;
}
API VisCPU *visual_cpu_get_caps(void)
{
  visual_cpu_initialize();
  return &lv_cpu;
}
#define CPU_GET(NAME, FIELD) API int visual_cpu_get_##NAME(void) { return visual_cpu_get_caps()->FIELD; }
#define LV_CPU_SETTER(NAME, FIELD, HAS) \
  API int visual_cpu_set_##NAME(int e) { VisCPU *c = visual_cpu_get_caps(); c->FIELD = e && c->HAS; return VISUAL_OK; }
CPU_GET(tsc, enabledTSC)
CPU_GET(mmx, enabledMMX)
CPU_GET(mmx2, enabledMMX2)
CPU_GET(sse, enabledSSE)
CPU_GET(sse2, enabledSSE2)
CPU_GET(3dnow, enabled3DNow)
CPU_GET(3dnow2, enabled3DNowExt)
CPU_GET(altivec, enabledAltiVec)
LV_CPU_SETTER(tsc, enabledTSC, hasTSC)
LV_CPU_SETTER(mmx, enabledMMX, hasMMX)
LV_CPU_SETTER(mmx2, enabledMMX2, hasMMX2)
LV_CPU_SETTER(sse, enabledSSE, hasSSE)
LV_CPU_SETTER(sse2, enabledSSE2, hasSSE2)
LV_CPU_SETTER(3dnow, enabled3DNow, has3DNow)
LV_CPU_SETTER(3dnow2, enabled3DNowExt, has3DNowExt)
LV_CPU_SETTER(altivec, enabledAltiVec, hasAltiVec)

struct _VisThread { pthread_t thread; int joinable; };
struct _VisMutex { pthread_mutex_t mutex; };
static int lv_thr_init, lv_thr_en = 1;
API int visual_thread_initialize(void) { lv_thr_init = 1; return VISUAL_OK; }
API int visual_thread_is_initialized(void) { return lv_thr_init; }
API int visual_thread_is_supported(void) { return TRUE; }
API void visual_thread_enable(int e) { lv_thr_en = e; }
API int visual_thread_is_enabled(void) { return lv_thr_en; }
API VisThread *visual_thread_create(VisThreadFunc f, void *data, int joinable)
{
  VisThread *t;
  pthread_attr_t at;
  if (!lv_thr_en) return NULL;
  t = NEW0(VisThread);
  if (!t) return NULL;
  t->joinable = joinable;
  pthread_attr_init(&at);
  pthread_attr_setdetachstate(&at, joinable ? PTHREAD_CREATE_JOINABLE : PTHREAD_CREATE_DETACHED);
  if (pthread_create(&t->thread, &at, f, data)) {
    pthread_attr_destroy(&at);
    free(t);
    return NULL;
  }
  pthread_attr_destroy(&at);
  return t;
}
API int visual_thread_free(VisThread *t)
{
  if (!t) return -VISUAL_ERROR_THREAD_NULL;
  free(t);
  return VISUAL_OK;
}
API void *visual_thread_join(VisThread *t)
{
  void *r = NULL;
  if (!t || !t->joinable) return NULL;
  pthread_join(t->thread, &r);
  return r;
}
API void visual_thread_exit(void *r) { pthread_exit(r); }
API void visual_thread_yield(void) { sched_yield(); }
API VisMutex *visual_mutex_new(void)
{
  VisMutex *m = NEW0(VisMutex);
  if (m) pthread_mutex_init(&m->mutex, NULL);
  return m;
}
API int visual_mutex_init(VisMutex *m)
{
  if (!m) return -VISUAL_ERROR_MUTEX_NULL;
  pthread_mutex_init(&m->mutex, NULL);
  return VISUAL_OK;
}
API int visual_mutex_free(VisMutex *m)
{
  if (!m) return -VISUAL_ERROR_MUTEX_NULL;
  pthread_mutex_destroy(&m->mutex);
  free(m);
  return VISUAL_OK;
}
API int visual_mutex_lock(VisMutex *m) { return m ? (pthread_mutex_lock(&m->mutex) ? -VISUAL_ERROR_MUTEX_LOCK_FAILURE : VISUAL_OK) : -VISUAL_ERROR_MUTEX_NULL; }
API int visual_mutex_trylock(VisMutex *m) { return m ? (pthread_mutex_trylock(&m->mutex) ? -VISUAL_ERROR_MUTEX_TRYLOCK_FAILURE : VISUAL_OK) : -VISUAL_ERROR_MUTEX_NULL; }
API int visual_mutex_unlock(VisMutex *m) { return m ? (pthread_mutex_unlock(&m->mutex) ? -VISUAL_ERROR_MUTEX_UNLOCK_FAILURE : VISUAL_OK) : -VISUAL_ERROR_MUTEX_NULL; }
API int visual_os_scheduler_yield(void) { return sched_yield() ? -VISUAL_ERROR_OS_SCHED : VISUAL_OK; }
API int visual_os_scheduler_realtime_start(void)
{
  struct sched_param sp;
  memset(&sp, 0, sizeof sp);
  sp.sched_priority = 1;
  return sched_setscheduler(0, SCHED_RR, &sp) ? -VISUAL_ERROR_OS_SCHED : VISUAL_OK;
}
API int visual_os_scheduler_realtime_stop(void)
{
  struct sched_param sp;
  memset(&sp, 0, sizeof sp);
  return sched_setscheduler(0, SCHED_OTHER, &sp) ? -VISUAL_ERROR_OS_SCHED : VISUAL_OK;
}
API void *visual_gl_get_proc_address(char *name)
{
  (void)name;
  return NULL; /* no GL loader in this build */
}

/* ------------------------------------------------------------------ vector math */
API int visual_math_vectorized_floats_to_int32s(int32_t *o, float *f, visual_size_t n) { visual_size_t i; for (i = 0; i < n; i++) o[i] = (int32_t)f[i]; return VISUAL_OK; }
API int visual_math_vectorized_floats_to_int32s_multiply(int32_t *o, float *f, visual_size_t n, float m) { visual_size_t i; for (i = 0; i < n; i++) o[i] = (int32_t)(f[i] * m); return VISUAL_OK; }
API int visual_math_vectorized_floats_to_int32s_multiply_denormalise(int32_t *o, float *f, visual_size_t n, float m) { visual_size_t i; for (i = 0; i < n; i++) o[i] = (int32_t)((f[i] + 1.0f) * 0.5f * m); return VISUAL_OK; }
API int visual_math_vectorized_int32s_to_floats(float *f, int32_t *o, visual_size_t n) { visual_size_t i; for (i = 0; i < n; i++) f[i] = (float)o[i]; return VISUAL_OK; }
API int visual_math_vectorized_int32s_to_floats_multiply(float *f, int32_t *o, visual_size_t n, float m) { visual_size_t i; for (i = 0; i < n; i++) f[i] = (float)o[i] * m; return VISUAL_OK; }
API int visual_math_vectorized_multiplier_floats_const_float(float *d, float *s, visual_size_t n, float m) { visual_size_t i; for (i = 0; i < n; i++) d[i] = s[i] * m; return VISUAL_OK; }
API int visual_math_vectorized_multiplier_floats_floats(float *d, float *a, float *b, visual_size_t n) { visual_size_t i; for (i = 0; i < n; i++) d[i] = a[i] * b[i]; return VISUAL_OK; }
API int visual_math_vectorized_add_floats_const_float(float *d, float *s, visual_size_t n, float v) { visual_size_t i; for (i = 0; i < n; i++) d[i] = s[i] + v; return VISUAL_OK; }
API int visual_math_vectorized_substract_floats_const_float(float *d, float *s, visual_size_t n, float v) { visual_size_t i; for (i = 0; i < n; i++) d[i] = s[i] - v; return VISUAL_OK; }
API int visual_math_vectorized_sqrt_floats(float *d, float *s, visual_size_t n) { visual_size_t i; for (i = 0; i < n; i++) d[i] = sqrtf(s[i]); return VISUAL_OK; }
API int visual_math_vectorized_complex_to_norm(float *d, float *re, float *im, visual_size_t n) { visual_size_t i; for (i = 0; i < n; i++) d[i] = sqrtf(re[i] * re[i] + im[i] * im[i]); return VISUAL_OK; }
API int visual_math_vectorized_complex_to_norm_scale(float *d, float *re, float *im, visual_size_t n, float s) { visual_size_t i; for (i = 0; i < n; i++) d[i] = sqrtf(re[i] * re[i] + im[i] * im[i]) * s; return VISUAL_OK; }

/* ------------------------------------------------------------------ DFT */
static int lv_fourier_ready;
API int visual_fourier_initialize(void) { lv_fourier_ready = 1; return VISUAL_OK; }
API int visual_fourier_deinitialize(void) { lv_fourier_ready = 0; return VISUAL_OK; }
API int visual_fourier_is_initialized(void) { return lv_fourier_ready; }
static int lv_dft_dtor(VisObject *o)
{
  VisDFT *f = (VisDFT *)o;
  free(f->real);
  free(f->imag);
  f->real = f->imag = NULL;
  return VISUAL_OK;
}
API int visual_dft_init(VisDFT *f, unsigned int out, unsigned int in)
{
  if (!f) return -VISUAL_ERROR_FOURIER_NULL;
  memset(f, 0, sizeof *f);
  visual_object_initialize(OBJ(f), FALSE, lv_dft_dtor);
  f->spectrum_size = out;
  f->samples_in = in;
  f->brute_force = !(in && (in & (in - 1)) == 0 && out == in);
  f->real = (float *)calloc(in > out ? in : out, sizeof(float));
  f->imag = (float *)calloc(in > out ? in : out, sizeof(float));
  return f->real && f->imag ? VISUAL_OK : -VISUAL_ERROR_GENERAL;
}
API VisDFT *visual_dft_new(unsigned int out, unsigned int in)
{
  VisDFT *f = NEW0(VisDFT);
  if (!f) return NULL;
  visual_dft_init(f, out, in);
  visual_object_set_allocated(OBJ(f), TRUE);
  return f;
}
API int visual_dft_perform(VisDFT *f, float *output, float *input)
{
  unsigned int k, n, in;
  if (!f) return -VISUAL_ERROR_FOURIER_NULL;
  in = f->samples_in;
  for (k = 0; k < f->spectrum_size; k++) {
    double re = 0, im = 0;
    for (n = 0; n < in; n++) {
      double a = 6.283185307179586 * (double)k * (double)n / (double)in;
      re += input[n] * cos(a);
      im -= input[n] * sin(a);
    }
    f->real[k] = (float)re;
    f->imag[k] = (float)im;
    output[k] = (float)(sqrt(re * re + im * im) / (double)in);
  }
  return VISUAL_OK;
}
API int visual_dft_log_scale_custom(float *out, float *in, int size, float div)
{
  int i;
  for (i = 0; i < size; i++) out[i] = in[i] > 0 ? logf(in[i] + 1.0f) / div : 0.0f;
  return VISUAL_OK;
}
API int visual_dft_log_scale(float *out, float *in, int size) { return visual_dft_log_scale_custom(out, in, size, logf(256.0f)); }
API int visual_dft_log_scale_standard(float *out, float *in, int size) { return visual_dft_log_scale_custom(out, in, size, logf(256.0f)); }

/* ------------------------------------------------------------------ hashmap */
static uint32_t lv_hash_str(const char *s)
{
  uint32_t h = 5381;
  while (*s) h = h * 33u + (uint8_t)*s++;
  return h;
}
static int lv_hm_chain_destroy(VisHashmap *h, VisHashmapChainEntry *e)
{
  if (h->collection.destroyer && e->data) h->collection.destroyer(e->data);
  if (e->keytype == VISUAL_HASHMAP_KEY_TYPE_STRING) free(e->key.string);
  free(e);
  return VISUAL_OK;
}
static int lv_hm_size(VisCollection *c) { return ((VisHashmap *)c)->size; }
static int lv_hm_destroy(VisCollection *c)
{
  VisHashmap *h = (VisHashmap *)c;
  int i;
  for (i = 0; i < h->tablesize && h->table; i++) {
    VisListEntry *le = h->table[i].list.head;
    while (le) {
      VisListEntry *n = le->next;
      lv_hm_chain_destroy(h, (VisHashmapChainEntry *)le->data);
      free(le);
      le = n;
    }
    h->table[i].list.head = h->table[i].list.tail = NULL;
    h->table[i].list.count = 0;
  }
  h->size = 0;
  return VISUAL_OK;
}
static int lv_hm_dtor(VisObject *o)
{
  VisHashmap *h = (VisHashmap *)o;
  lv_hm_destroy(VISUAL_COLLECTION(h));
  free(h->table);
  h->table = NULL;
  return VISUAL_OK;
}
struct lv_hm_iterctx { VisObject object; int bucket; VisListEntry *cur; };
static void lv_hm_adv(VisHashmap *h, struct lv_hm_iterctx *x)
{
  while (!x->cur && x->bucket < h->tablesize) x->cur = h->table[x->bucket++].list.head;
}
static void lv_hm_assign(VisCollectionIter *it, VisCollection *c, VisObject *ctx, int index)
{
  struct lv_hm_iterctx *x = (struct lv_hm_iterctx *)ctx;
  (void)it;
  x->bucket = 0;
  x->cur = NULL;
  lv_hm_adv((VisHashmap *)c, x);
  while (index-- > 0 && x->cur) {
    x->cur = x->cur->next;
    lv_hm_adv((VisHashmap *)c, x);
  }
}
static void lv_hm_next(VisCollectionIter *it, VisCollection *c, VisObject *ctx)
{
  struct lv_hm_iterctx *x = (struct lv_hm_iterctx *)ctx;
  (void)it;
  if (x->cur) x->cur = x->cur->next;
  lv_hm_adv((VisHashmap *)c, x);
}
static int lv_hm_more(VisCollectionIter *it, VisCollection *c, VisObject *ctx)
{
  (void)it;
  (void)c;
  return ((struct lv_hm_iterctx *)ctx)->cur != NULL;
}
static void *lv_hm_data(VisCollectionIter *it, VisCollection *c, VisObject *ctx)
{
  struct lv_hm_iterctx *x = (struct lv_hm_iterctx *)ctx;
  (void)it;
  (void)c;
  return x->cur ? ((VisHashmapChainEntry *)x->cur->data)->data : NULL;
}
static VisCollectionIter *lv_hm_iter(VisCollection *c)
{
  struct lv_hm_iterctx *x = NEW0(struct lv_hm_iterctx);
  if (!x) return NULL;
  visual_object_initialize(&x->object, TRUE, NULL);
  lv_hm_adv((VisHashmap *)c, x);
  return visual_collection_iter_new(lv_hm_assign, lv_hm_next, lv_hm_more, lv_hm_data, c, &x->object);
}
API int visual_hashmap_init(VisHashmap *h, VisCollectionDestroyerFunc destroyer)
{
  if (!h) return -VISUAL_ERROR_HASHMAP_NULL;
  memset(h, 0, sizeof *h);
  visual_object_initialize(OBJ(h), FALSE, lv_hm_dtor);
  visual_collection_set_destroyer(VISUAL_COLLECTION(h), destroyer);
  visual_collection_set_destroy_func(VISUAL_COLLECTION(h), lv_hm_destroy);
  visual_collection_set_size_func(VISUAL_COLLECTION(h), lv_hm_size);
  visual_collection_set_iter_func(VISUAL_COLLECTION(h), lv_hm_iter);
  h->tablesize = 0;
  return visual_hashmap_set_table_size(h, 1031);
}
API VisHashmap *visual_hashmap_new(VisCollectionDestroyerFunc destroyer)
{
  VisHashmap *h = NEW0(VisHashmap);
  if (!h) return NULL;
  visual_hashmap_init(h, destroyer);
  visual_object_set_allocated(OBJ(h), TRUE);
  return h;
}
static VisHashmapChainEntry *lv_hm_find(VisHashmap *h, void *key, VisHashmapKeyType kt, VisListEntry **out)
{
  uint32_t idx, k = 0;
  VisListEntry *le = NULL;
  VisHashmapChainEntry *e;
  if (!h || !h->tablesize) return NULL;
  if (kt == VISUAL_HASHMAP_KEY_TYPE_INTEGER) k = *(uint32_t *)key;
  idx = (kt == VISUAL_HASHMAP_KEY_TYPE_INTEGER ? k : lv_hash_str((char *)key)) % (uint32_t)h->tablesize;
  while ((e = (VisHashmapChainEntry *)visual_list_next(&h->table[idx].list, &le))) {
    if (e->keytype != kt) continue;
    if (kt == VISUAL_HASHMAP_KEY_TYPE_INTEGER ? e->key.integer == k : !strcmp(e->key.string, (char *)key)) {
      if (out) *out = le;
      return e;
    }
  }
  return NULL;
}
API int visual_hashmap_put(VisHashmap *h, void *key, VisHashmapKeyType kt, void *data)
{
  VisHashmapChainEntry *e;
  uint32_t idx;
  if (!h) return -VISUAL_ERROR_HASHMAP_NULL;
  if (kt != VISUAL_HASHMAP_KEY_TYPE_INTEGER && kt != VISUAL_HASHMAP_KEY_TYPE_STRING) return -VISUAL_ERROR_HASHMAP_INVALID_KEY_TYPE;
  e = lv_hm_find(h, key, kt, NULL);
  if (e) {
    if (h->collection.destroyer && e->data && e->data != data) h->collection.destroyer(e->data);
    e->data = data;
    return VISUAL_OK;
  }
  e = NEW0(VisHashmapChainEntry);
  if (!e) return -VISUAL_ERROR_GENERAL;
  e->keytype = kt;
  e->data = data;
  if (kt == VISUAL_HASHMAP_KEY_TYPE_INTEGER) e->key.integer = *(uint32_t *)key;
  else e->key.string = strdup((char *)key);
  idx = (kt == VISUAL_HASHMAP_KEY_TYPE_INTEGER ? e->key.integer : lv_hash_str(e->key.string)) % (uint32_t)h->tablesize;
  visual_list_add(&h->table[idx].list, e);
  h->size++;
  return VISUAL_OK;
}
API int visual_hashmap_put_integer(VisHashmap *h, uint32_t key, void *data) { return visual_hashmap_put(h, &key, VISUAL_HASHMAP_KEY_TYPE_INTEGER, data); }
API int visual_hashmap_put_string(VisHashmap *h, char *key, void *data) { return visual_hashmap_put(h, key, VISUAL_HASHMAP_KEY_TYPE_STRING, data); }
API void *visual_hashmap_get(VisHashmap *h, void *key, VisHashmapKeyType kt)
{
  VisHashmapChainEntry *e = lv_hm_find(h, key, kt, NULL);
  return e ? e->data : NULL;
}
API void *visual_hashmap_get_integer(VisHashmap *h, uint32_t key) { return visual_hashmap_get(h, &key, VISUAL_HASHMAP_KEY_TYPE_INTEGER); }
API void *visual_hashmap_get_string(VisHashmap *h, char *key) { return visual_hashmap_get(h, key, VISUAL_HASHMAP_KEY_TYPE_STRING); }
API int visual_hashmap_remove(VisHashmap *h, void *key, VisHashmapKeyType kt, int destroy)
{
  VisListEntry *le = NULL;
  VisHashmapChainEntry *e = lv_hm_find(h, key, kt, &le);
  uint32_t idx;
  if (!e) return -VISUAL_ERROR_HASHMAP_NOT_IN_MAP;
  idx = (kt == VISUAL_HASHMAP_KEY_TYPE_INTEGER ? e->key.integer : lv_hash_str(e->key.string)) % (uint32_t)h->tablesize;
  visual_list_unchain(&h->table[idx].list, le);
  free(le);
  if (!destroy) e->data = NULL;
  lv_hm_chain_destroy(h, e);
  h->size--;
  return VISUAL_OK;
}
API int visual_hashmap_remove_integer(VisHashmap *h, uint32_t key, int destroy) { return visual_hashmap_remove(h, &key, VISUAL_HASHMAP_KEY_TYPE_INTEGER, destroy); }
API int visual_hashmap_remove_string(VisHashmap *h, char *key, int destroy) { return visual_hashmap_remove(h, key, VISUAL_HASHMAP_KEY_TYPE_STRING, destroy); }
API int visual_hashmap_set_table_size(VisHashmap *h, int size)
{
  VisHashmapEntry *nt;
  int i;
  if (!h) return -VISUAL_ERROR_HASHMAP_NULL;
  if (size < 1) size = 1;
  nt = (VisHashmapEntry *)calloc((size_t)size, sizeof *nt);
  if (!nt) return -VISUAL_ERROR_GENERAL;
  for (i = 0; i < size; i++) visual_list_init(&nt[i].list, NULL);
  for (i = 0; i < h->tablesize && h->table; i++) {
    VisListEntry *le = h->table[i].list.head;
    while (le) {
      VisListEntry *n = le->next;
      VisHashmapChainEntry *e = (VisHashmapChainEntry *)le->data;
      uint32_t idx = (e->keytype == VISUAL_HASHMAP_KEY_TYPE_INTEGER ? e->key.integer : lv_hash_str(e->key.string)) % (uint32_t)size;
      le->prev = le->next = NULL;
      visual_list_chain(&nt[idx].list, le);
      le = n;
    }
  }
  free(h->table);
  h->table = nt;
  h->tablesize = size;
  return VISUAL_OK;
}
API int visual_hashmap_get_table_size(VisHashmap *h) { return h ? h->tablesize : -VISUAL_ERROR_HASHMAP_NULL; }

/* ------------------------------------------------------------------ hashlist */
static int lv_hl_size(VisCollection *c) { return ((VisHashlist *)c)->size ? ((VisHashlist *)c)->list->count : 0; }
static int lv_hl_destroy(VisCollection *c)
{
  VisHashlist *h = (VisHashlist *)c;
  VisListEntry *le = h->list ? h->list->head : NULL;
  while (le) {
    VisListEntry *n = le->next;
    VisHashlistEntry *e = (VisHashlistEntry *)le->data;
    if (h->collection.destroyer && e->data) h->collection.destroyer(e->data);
    free(e->key);
    free(e);
    free(le);
    le = n;
  }
  if (h->list) h->list->head = h->list->tail = NULL, h->list->count = 0;
  if (h->index) lv_hm_destroy(VISUAL_COLLECTION(h->index));
  return VISUAL_OK;
}
static int lv_hl_dtor(VisObject *o)
{
  VisHashlist *h = (VisHashlist *)o;
  lv_hl_destroy(VISUAL_COLLECTION(h));
  if (h->list) visual_object_unref(OBJ(h->list));
  if (h->index) visual_object_unref(OBJ(h->index));
  h->list = NULL;
  h->index = NULL;
  return VISUAL_OK;
}
API int visual_hashlist_init(VisHashlist *h, VisCollectionDestroyerFunc destroyer, int size)
{
  if (!h) return -VISUAL_ERROR_HASHLIST_NULL;
  memset(h, 0, sizeof *h);
  visual_object_initialize(OBJ(h), FALSE, lv_hl_dtor);
  visual_collection_set_destroyer(VISUAL_COLLECTION(h), destroyer);
  visual_collection_set_destroy_func(VISUAL_COLLECTION(h), lv_hl_destroy);
  visual_collection_set_size_func(VISUAL_COLLECTION(h), lv_hl_size);
  h->size = size > 0 ? size : 1031;
  h->list = visual_list_new(NULL);
  h->index = visual_hashmap_new(NULL);
  visual_hashmap_set_table_size(h->index, h->size);
  return VISUAL_OK;
}
API VisHashlist *visual_hashlist_new(VisCollectionDestroyerFunc destroyer, int size)
{
  VisHashlist *h = NEW0(VisHashlist);
  if (!h) return NULL;
  visual_hashlist_init(h, destroyer, size);
  visual_object_set_allocated(OBJ(h), TRUE);
  return h;
}
API int visual_hashlist_set_size(VisHashlist *h, int size)
{
  if (!h) return -VISUAL_ERROR_HASHLIST_NULL;
  h->size = size;
  return visual_hashmap_set_table_size(h->index, size);
}
API int visual_hashlist_put(VisHashlist *h, char *key, void *data)
{
  VisHashlistEntry *e;
  if (!h || !key) return -VISUAL_ERROR_HASHLIST_NULL;
  visual_hashlist_remove(h, key);
  e = NEW0(VisHashlistEntry);
  if (!e) return -VISUAL_ERROR_GENERAL;
  e->key = strdup(key);
  e->data = data;
  visual_list_add(h->list, e);
  return visual_hashmap_put_string(h->index, key, h->list->tail);
}
API void *visual_hashlist_get(VisHashlist *h, char *key)
{
  VisListEntry *le = h ? (VisListEntry *)visual_hashmap_get_string(h->index, key) : NULL;
  return le ? ((VisHashlistEntry *)le->data)->data : NULL;
}
API int visual_hashlist_remove_list_entry(VisHashlist *h, VisListEntry *le)
{
  VisHashlistEntry *e;
  if (!h || !le) return -VISUAL_ERROR_HASHLIST_NULL;
  e = (VisHashlistEntry *)le->data;
  visual_hashmap_remove_string(h->index, e->key, FALSE);
  visual_list_unchain(h->list, le);
  if (h->collection.destroyer && e->data) h->collection.destroyer(e->data);
  free(e->key);
  free(e);
  free(le);
  return VISUAL_OK;
}
API int visual_hashlist_remove(VisHashlist *h, char *key)
{
  VisListEntry *le = h ? (VisListEntry *)visual_hashmap_get_string(h->index, key) : NULL;
  return le ? visual_hashlist_remove_list_entry(h, le) : -VISUAL_ERROR_HASHMAP_NOT_IN_MAP;
}
API int visual_hashlist_clear(VisHashlist *h)
{
  if (!h) return -VISUAL_ERROR_HASHLIST_NULL;
  return lv_hl_destroy(VISUAL_COLLECTION(h));
}
API VisList *visual_hashlist_get_list(VisHashlist *h) { return h ? h->list : NULL; }

/* ------------------------------------------------------------------ ring buffer */
static int lv_rbe_dtor(VisObject *o)
{
  VisRingBufferEntry *e = (VisRingBufferEntry *)o;
  if (e->type == VISUAL_RINGBUFFER_ENTRY_TYPE_BUFFER && e->buffer) visual_object_unref(OBJ(e->buffer));
  else if (e->type == VISUAL_RINGBUFFER_ENTRY_TYPE_FUNCTION && e->destroyfunc) e->destroyfunc(e);
  e->buffer = NULL;
  return VISUAL_OK;
}
API int visual_ringbuffer_entry_init(VisRingBufferEntry *e, VisBuffer *b)
{
  if (!e) return -VISUAL_ERROR_RINGBUFFER_ENTRY_NULL;
  memset(e, 0, sizeof *e);
  visual_object_initialize(OBJ(e), FALSE, lv_rbe_dtor);
  e->type = VISUAL_RINGBUFFER_ENTRY_TYPE_BUFFER;
  e->buffer = b;
  return VISUAL_OK;
}
API int visual_ringbuffer_entry_init_function(VisRingBufferEntry *e, VisRingBufferDataFunc df, VisRingBufferDestroyFunc dsf, VisRingBufferSizeFunc sf, void *fd)
{
  if (!e) return -VISUAL_ERROR_RINGBUFFER_ENTRY_NULL;
  memset(e, 0, sizeof *e);
  visual_object_initialize(OBJ(e), FALSE, lv_rbe_dtor);
  e->type = VISUAL_RINGBUFFER_ENTRY_TYPE_FUNCTION;
  e->datafunc = df;
  e->destroyfunc = dsf;
  e->sizefunc = sf;
  e->functiondata = fd;
  return VISUAL_OK;
}
API VisRingBufferEntry *visual_ringbuffer_entry_new(VisBuffer *b)
{
  VisRingBufferEntry *e = NEW0(VisRingBufferEntry);
  if (!e) return NULL;
  visual_ringbuffer_entry_init(e, b);
  visual_object_set_allocated(OBJ(e), TRUE);
  return e;
}
API VisRingBufferEntry *visual_ringbuffer_entry_new_function(VisRingBufferDataFunc df, VisRingBufferDestroyFunc dsf, VisRingBufferSizeFunc sf, void *fd)
{
  VisRingBufferEntry *e = NEW0(VisRingBufferEntry);
  if (!e) return NULL;
  visual_ringbuffer_entry_init_function(e, df, dsf, sf, fd);
  visual_object_set_allocated(OBJ(e), TRUE);
  return e;
}
API void *visual_ringbuffer_entry_get_functiondata(VisRingBufferEntry *e) { return e ? e->functiondata : NULL; }
static int lv_rb_dtor(VisObject *o)
{
  VisRingBuffer *r = (VisRingBuffer *)o;
  if (r->entries) visual_object_unref(OBJ(r->entries));
  r->entries = NULL;
  return VISUAL_OK;
}
API int visual_ringbuffer_init(VisRingBuffer *r)
{
  if (!r) return -VISUAL_ERROR_RINGBUFFER_NULL;
  memset(r, 0, sizeof *r);
  visual_object_initialize(OBJ(r), FALSE, lv_rb_dtor);
  r->entries = visual_list_new(visual_object_collection_destroyer);
  return VISUAL_OK;
}
API VisRingBuffer *visual_ringbuffer_new(void)
{
  VisRingBuffer *r = NEW0(VisRingBuffer);
  if (!r) return NULL;
  visual_ringbuffer_init(r);
  visual_object_set_allocated(OBJ(r), TRUE);
  return r;
}
API VisList *visual_ringbuffer_get_list(VisRingBuffer *r) { return r ? r->entries : NULL; }
API int visual_ringbuffer_add_entry(VisRingBuffer *r, VisRingBufferEntry *e)
{
  if (!r) return -VISUAL_ERROR_RINGBUFFER_NULL;
  if (!e) return -VISUAL_ERROR_RINGBUFFER_ENTRY_NULL;
  return visual_list_add(r->entries, e);
}
API int visual_ringbuffer_add_buffer(VisRingBuffer *r, VisBuffer *b)
{
  VisRingBufferEntry *e = visual_ringbuffer_entry_new(b);
  return e ? visual_ringbuffer_add_entry(r, e) : -VISUAL_ERROR_GENERAL;
}
API int visual_ringbuffer_add_buffer_by_data(VisRingBuffer *r, void *data, int nbytes)
{
  VisBuffer *b = visual_buffer_new_with_buffer(data, (visual_size_t)nbytes, NULL);
  return b ? visual_ringbuffer_add_buffer(r, b) : -VISUAL_ERROR_GENERAL;
}
API int visual_ringbuffer_add_function(VisRingBuffer *r, VisRingBufferDataFunc df, VisRingBufferDestroyFunc dsf, VisRingBufferSizeFunc sf, void *fd)
{
  VisRingBufferEntry *e = visual_ringbuffer_entry_new_function(df, dsf, sf, fd);
  return e ? visual_ringbuffer_add_entry(r, e) : -VISUAL_ERROR_GENERAL;
}
static int lv_rbe_size(VisRingBuffer *r, VisRingBufferEntry *e)
{
  if (e->type == VISUAL_RINGBUFFER_ENTRY_TYPE_BUFFER) return e->buffer ? (int)e->buffer->datasize : 0;
  return e->sizefunc ? e->sizefunc(r, e) : 0;
}
API int visual_ringbuffer_get_size(VisRingBuffer *r)
{
  VisListEntry *le = NULL;
  VisRingBufferEntry *e;
  int total = 0;
  if (!r) return -VISUAL_ERROR_RINGBUFFER_NULL;
  while ((e = (VisRingBufferEntry *)visual_list_next(r->entries, &le))) total += lv_rbe_size(r, e);
  return total;
}
/* copies nbytes starting at offset into data; wraps by repeating from the start unless nowrap */
static int lv_rb_copy(VisRingBuffer *r, uint8_t *dst, int offset, int nbytes, int wrap)
{
  int total = visual_ringbuffer_get_size(r), done = 0;
  if (total <= 0) return 0;
  if (!wrap && offset + nbytes > total) nbytes = total - offset;
  if (nbytes <= 0) return 0;
  offset %= total;
  while (done < nbytes) {
    VisListEntry *le = NULL;
    VisRingBufferEntry *e;
    int pos = 0;
    while (done < nbytes && (e = (VisRingBufferEntry *)visual_list_next(r->entries, &le))) {
      int sz = lv_rbe_size(r, e);
      VisBuffer *b = e->type == VISUAL_RINGBUFFER_ENTRY_TYPE_BUFFER ? e->buffer : (e->datafunc ? e->datafunc(r, e) : NULL);
      if (pos + sz > offset && b) {
        int from = offset > pos ? offset - pos : 0, n = sz - from;
        if (n > nbytes - done) n = nbytes - done;
        memcpy(dst + done, (uint8_t *)b->data + from, (size_t)n);
        done += n;
        offset = pos + from + n;
      }
      if (e->type == VISUAL_RINGBUFFER_ENTRY_TYPE_FUNCTION && b) visual_object_unref(OBJ(b));
      pos += sz;
    }
    offset = 0;
    if (!wrap) break;
  }
  return done;
}
API int visual_ringbuffer_get_data_offset(VisRingBuffer *r, VisBuffer *data, int offset, int nbytes)
{
  if (!r || !data) return -VISUAL_ERROR_RINGBUFFER_NULL;
  if (nbytes < 0 || (visual_size_t)nbytes > data->datasize) nbytes = (int)data->datasize;
  return lv_rb_copy(r, (uint8_t *)data->data, offset, nbytes, TRUE) == nbytes ? VISUAL_OK : -VISUAL_ERROR_GENERAL;
}
API int visual_ringbuffer_get_data(VisRingBuffer *r, VisBuffer *data, int nbytes) { return visual_ringbuffer_get_data_offset(r, data, 0, nbytes); }
API int visual_ringbuffer_get_data_without_wrap(VisRingBuffer *r, VisBuffer *data, int nbytes)
{
  if (!r || !data) return -VISUAL_ERROR_RINGBUFFER_NULL;
  if (nbytes < 0 || (visual_size_t)nbytes > data->datasize) nbytes = (int)data->datasize;
  return lv_rb_copy(r, (uint8_t *)data->data, 0, nbytes, FALSE) == nbytes ? VISUAL_OK : -VISUAL_ERROR_GENERAL;
}
API int visual_ringbuffer_get_data_from_end(VisRingBuffer *r, VisBuffer *data, int nbytes)
{
  int total;
  if (!r || !data) return -VISUAL_ERROR_RINGBUFFER_NULL;
  total = visual_ringbuffer_get_size(r);
  if (nbytes > total) nbytes = total;
  return visual_ringbuffer_get_data_offset(r, data, total - nbytes, nbytes);
}
API VisBuffer *visual_ringbuffer_get_data_new(VisRingBuffer *r, int nbytes)
{
  VisBuffer *b = visual_buffer_new_allocate((visual_size_t)nbytes, NULL);
  if (b && visual_ringbuffer_get_data(r, b, nbytes)) {
    visual_object_unref(OBJ(b));
    return NULL;
  }
  return b;
}
API VisBuffer *visual_ringbuffer_get_data_new_without_wrap(VisRingBuffer *r, int nbytes)
{
  VisBuffer *b = visual_buffer_new_allocate((visual_size_t)nbytes, NULL);
  if (b && visual_ringbuffer_get_data_without_wrap(r, b, nbytes)) {
    visual_object_unref(OBJ(b));
    return NULL;
  }
  return b;
}

/* ------------------------------------------------------------------ cache */
static int lv_cache_destroy_entries(VisCache *c)
{
  VisListEntry *le = c->list ? c->list->head : NULL;
  while (le) {
    VisListEntry *n = le->next;
    VisCacheEntry *e = (VisCacheEntry *)le->data;
    if (c->destroyer && e->data) c->destroyer(e->data);
    free(e->key);
    free(e);
    free(le);
    le = n;
  }
  if (c->list) c->list->head = c->list->tail = NULL, c->list->count = 0;
  if (c->index) lv_hm_destroy(VISUAL_COLLECTION(c->index));
  return VISUAL_OK;
}
static int lv_cache_dtor(VisObject *o)
{
  VisCache *c = (VisCache *)o;
  lv_cache_destroy_entries(c);
  if (c->list) visual_object_unref(OBJ(c->list));
  if (c->index) visual_object_unref(OBJ(c->index));
  c->list = NULL;
  c->index = NULL;
  return VISUAL_OK;
}
API int visual_cache_set_limits(VisCache *c, int size, VisTime *maxage)
{
  if (!c) return -VISUAL_ERROR_CACHE_NULL;
  c->size = size;
  c->withmaxage = maxage != NULL;
  if (maxage) visual_time_copy(&c->maxage, maxage);
  return VISUAL_OK;
}
API int visual_cache_init(VisCache *c, VisCollectionDestroyerFunc destroyer, int size, VisTime *maxage, int reqreset)
{
  if (!c) return -VISUAL_ERROR_CACHE_NULL;
  memset(c, 0, sizeof *c);
  visual_object_initialize(OBJ(c), FALSE, lv_cache_dtor);
  visual_time_init(&c->maxage);
  c->destroyer = destroyer;
  c->reqreset = reqreset;
  c->list = visual_list_new(NULL);
  c->index = visual_hashmap_new(NULL);
  return visual_cache_set_limits(c, size, maxage);
}
API VisCache *visual_cache_new(VisCollectionDestroyerFunc destroyer, int size, VisTime *maxage, int reqreset)
{
  VisCache *c = NEW0(VisCache);
  if (!c) return NULL;
  visual_cache_init(c, destroyer, size, maxage, reqreset);
  visual_object_set_allocated(OBJ(c), TRUE);
  return c;
}
static void lv_cache_drop(VisCache *c, VisListEntry *le)
{
  VisCacheEntry *e = (VisCacheEntry *)le->data;
  visual_hashmap_remove_string(c->index, e->key, FALSE);
  visual_list_unchain(c->list, le);
  if (c->destroyer && e->data) c->destroyer(e->data);
  free(e->key);
  free(e);
  free(le);
}
API int visual_cache_flush_outdated(VisCache *c)
{
  VisListEntry *le;
  if (!c) return -VISUAL_ERROR_CACHE_NULL;
  if (!c->withmaxage) return VISUAL_OK;
  le = c->list->head;
  while (le) {
    VisListEntry *n = le->next;
    VisCacheEntry *e = (VisCacheEntry *)le->data;
    if (visual_timer_has_passed(&e->timer, &c->maxage)) lv_cache_drop(c, le);
    le = n;
  }
  return VISUAL_OK;
}
API int visual_cache_remove(VisCache *c, char *key)
{
  VisListEntry *le = c ? (VisListEntry *)visual_hashmap_get_string(c->index, key) : NULL;
  if (!c) return -VISUAL_ERROR_CACHE_NULL;
  if (!le) return -VISUAL_ERROR_HASHMAP_NOT_IN_MAP;
  lv_cache_drop(c, le);
  return VISUAL_OK;
}
API int visual_cache_put(VisCache *c, char *key, void *data)
{
  VisCacheEntry *e;
  if (!c || !key) return -VISUAL_ERROR_CACHE_NULL;
  visual_cache_remove(c, key);
  visual_cache_flush_outdated(c);
  while (c->size > 0 && c->list->count >= c->size && c->list->head) lv_cache_drop(c, c->list->head);
  e = NEW0(VisCacheEntry);
  if (!e) return -VISUAL_ERROR_GENERAL;
  e->key = strdup(key);
  e->data = data;
  visual_timer_init(&e->timer);
  visual_timer_start(&e->timer);
  visual_list_add(c->list, e);
  return visual_hashmap_put_string(c->index, key, c->list->tail);
}
API void *visual_cache_get(VisCache *c, char *key)
{
  VisListEntry *le;
  VisCacheEntry *e;
  if (!c) return NULL;
  le = (VisListEntry *)visual_hashmap_get_string(c->index, key);
  if (!le) return NULL;
  e = (VisCacheEntry *)le->data;
  if (c->withmaxage && visual_timer_has_passed(&e->timer, &c->maxage)) {
    lv_cache_drop(c, le);
    return NULL;
  }
  if (c->reqreset) {
    visual_timer_reset(&e->timer);
    visual_timer_start(&e->timer);
  }
  return e->data;
}
API int visual_cache_clear(VisCache *c) { return c ? lv_cache_destroy_entries(c) : -VISUAL_ERROR_CACHE_NULL; }
API VisList *visual_cache_get_list(VisCache *c) { return c ? c->list : NULL; }

/* ------------------------------------------------------------------ config registry (text file: "[name]" then length-prefixed data) */
static int lv_cfg_sec_dtor(VisObject *o)
{
  VisConfigRegistrySection *s = (VisConfigRegistrySection *)o;
  free(s->name);
  free(s->data);
  s->name = s->data = NULL;
  return VISUAL_OK;
}
API VisConfigRegistrySection *visual_config_registry_section_new(void)
{
  VisConfigRegistrySection *s = NEW0(VisConfigRegistrySection);
  if (s) visual_object_initialize(OBJ(s), TRUE, lv_cfg_sec_dtor);
  return s;
}
static int lv_cfg_dtor(VisObject *o)
{
  VisConfigRegistry *r = (VisConfigRegistry *)o;
  visual_collection_destroy(VISUAL_COLLECTION(&r->sections));
  free(r->filename);
  r->filename = NULL;
  return VISUAL_OK;
}
API VisConfigRegistry *visual_config_registry_new(void)
{
  VisConfigRegistry *r = NEW0(VisConfigRegistry);
  if (!r) return NULL;
  visual_object_initialize(OBJ(r), TRUE, lv_cfg_dtor);
  visual_list_init(&r->sections, visual_object_collection_destroyer);
  return r;
}
API int visual_config_registry_add(VisConfigRegistry *r, VisConfigRegistrySection *s)
{
  if (!r) return -VISUAL_ERROR_CONFIG_REGISTRY_NULL;
  if (!s) return -VISUAL_ERROR_CONFIG_REGISTRY_SECTION_NULL;
  return visual_list_add(&r->sections, s);
}
API VisConfigRegistrySection *visual_config_registry_find(VisConfigRegistry *r, const char *name)
{
  VisListEntry *le = NULL;
  VisConfigRegistrySection *s;
  while (r && name && (s = (VisConfigRegistrySection *)visual_list_next(&r->sections, &le)))
    if (!strcmp(s->name, name)) return s;
  return NULL;
}
API int visual_config_registry_remove(VisConfigRegistry *r, const char *name)
{
  VisListEntry *le = NULL;
  VisConfigRegistrySection *s;
  while (r && name && (s = (VisConfigRegistrySection *)visual_list_next(&r->sections, &le)))
    if (!strcmp(s->name, name)) return visual_list_delete(&r->sections, &le);
  return -VISUAL_ERROR_CONFIG_REGISTRY_SECTION_NULL;
}
API int visual_config_registry_write_by_data(VisConfigRegistry *r, const char *name, const char *data, int len)
{
  VisConfigRegistrySection *s;
  if (!r || !name) return -VISUAL_ERROR_CONFIG_REGISTRY_NULL;
  s = visual_config_registry_find(r, name);
  if (!s) {
    s = visual_config_registry_section_new();
    if (!s) return -VISUAL_ERROR_GENERAL;
    s->name = strdup(name);
    visual_config_registry_add(r, s);
  }
  free(s->data);
  s->data = (char *)malloc((size_t)(len > 0 ? len : 1));
  if (len > 0) memcpy(s->data, data, (size_t)len);
  s->datalength = len;
  return VISUAL_OK;
}
API int visual_config_registry_write(VisConfigRegistry *r, VisConfigRegistrySection *s)
{
  if (!s) return -VISUAL_ERROR_CONFIG_REGISTRY_SECTION_NULL;
  return visual_config_registry_write_by_data(r, s->name, s->data, s->datalength);
}
API int visual_config_registry_sync(VisConfigRegistry *r)
{
  FILE *f;
  VisListEntry *le = NULL;
  VisConfigRegistrySection *s;
  if (!r || !r->filename) return -VISUAL_ERROR_CONFIG_REGISTRY_NULL;
  f = fopen(r->filename, "wb");
  if (!f) return -VISUAL_ERROR_GENERAL;
  fprintf(f, "%s\n", "LV CONFIG FILE  3");
  while ((s = (VisConfigRegistrySection *)visual_list_next(&r->sections, &le))) {
    fprintf(f, "%s\n%d\n", s->name, s->datalength);
    fwrite(s->data, 1, (size_t)s->datalength, f);
    fputc('\n', f);
  }
  fclose(f);
  return VISUAL_OK;
}
API VisConfigRegistry *visual_config_registry_open(const char *file)
{
  VisConfigRegistry *r = visual_config_registry_new();
  FILE *f;
  char line[512];
  if (!r) return NULL;
  r->filename = file ? strdup(file) : NULL;
  f = file ? fopen(file, "rb") : NULL;
  if (f) {
    if (fgets(line, sizeof line, f) && !strncmp(line, "LV CONFIG FILE", 14)) {
      char name[512];
      while (fgets(name, sizeof name, f) && fgets(line, sizeof line, f)) {
        int len = atoi(line);
        char *buf;
        name[strcspn(name, "\r\n")] = 0;
        if (len < 0 || len > (1 << 24)) break;
        buf = (char *)malloc((size_t)(len ? len : 1));
        if (!buf || fread(buf, 1, (size_t)len, f) != (size_t)len) {
          free(buf);
          break;
        }
        (void)fgetc(f);
        visual_config_registry_write_by_data(r, name, buf, len);
        free(buf);
      }
    }
    fclose(f);
  }
  return r;
}
API VisConfigRegistrySection *visual_config_registry_section_open(const char *name, const char *file)
{
  VisConfigRegistry *r = visual_config_registry_open(file);
  VisConfigRegistrySection *s = r ? visual_config_registry_find(r, name) : NULL, *c = NULL;
  if (s) {
    c = visual_config_registry_section_new();
    if (c) {
      c->name = strdup(s->name);
      c->data = (char *)malloc((size_t)(s->datalength ? s->datalength : 1));
      memcpy(c->data, s->data, (size_t)s->datalength);
      c->datalength = s->datalength;
    }
  }
  if (r) visual_object_unref(OBJ(r));
  return c;
}

/* ------------------------------------------------------------------ BMP loader (uncompressed 1/4/8/24/32 bit) */
static uint32_t lv_le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
API int visual_bitmap_load(VisVideo *video, const char *filename)
{
  FILE *f;
  uint8_t hdr[54];
  uint32_t off, hsz, w, h, comp, ncol;
  int bpp, topdown = 0, x, y, stride, bpp_out;
  uint8_t *pix = NULL, pal[256][4];
  uint8_t *src;
  if (!video || !filename) return -VISUAL_ERROR_BMP_NO_BMP;
  f = fopen(filename, "rb");
  if (!f) return -VISUAL_ERROR_BMP_NOT_FOUND;
  if (fread(hdr, 1, 54, f) != 54 || hdr[0] != 'B' || hdr[1] != 'M') {
    fclose(f);
    return -VISUAL_ERROR_BMP_NO_BMP;
  }
  off = lv_le32(hdr + 10);
  hsz = lv_le32(hdr + 14);
  w = lv_le32(hdr + 18);
  h = lv_le32(hdr + 22);
  bpp = hdr[28] | hdr[29] << 8;
  comp = lv_le32(hdr + 30);
  ncol = lv_le32(hdr + 46);
  if ((int32_t)h < 0) {
    topdown = 1;
    h = (uint32_t)-(int32_t)h;
  }
  if (comp != 0 || hsz < 40 || w == 0 || h == 0 || w > 16384 || h > 16384 || (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32)) {
    fclose(f);
    return -VISUAL_ERROR_BMP_NOT_SUPPORTED;
  }
  memset(pal, 0, sizeof pal);
  if (bpp <= 8) {
    uint32_t n = ncol ? ncol : 1u << bpp, i;
    if (n > 256) n = 256;
    fseek(f, (long)(14 + hsz), SEEK_SET);
    for (i = 0; i < n; i++)
      if (fread(pal[i], 1, 4, f) != 4) {
        fclose(f);
        return -VISUAL_ERROR_BMP_CORRUPTED;
      }
  }
  stride = (int)(((w * (uint32_t)bpp + 31) / 32) * 4);
  src = (uint8_t *)malloc((size_t)stride * h);
  fseek(f, (long)off, SEEK_SET);
  if (!src || fread(src, 1, (size_t)stride * h, f) != (size_t)stride * h) {
    free(src);
    fclose(f);
    return -VISUAL_ERROR_BMP_CORRUPTED;
  }
  fclose(f);
  bpp_out = bpp == 8 && 0 ? 1 : 3;
  visual_video_set_depth(video, VISUAL_VIDEO_DEPTH_24BIT);
  visual_video_set_dimension(video, (int)w, (int)h);
  if (visual_video_allocate_buffer(video)) {
    free(src);
    return -VISUAL_ERROR_GENERAL;
  }
  pix = (uint8_t *)visual_video_get_pixels(video);
  for (y = 0; y < (int)h; y++) {
    const uint8_t *row = src + (size_t)(topdown ? y : (int)h - 1 - y) * (size_t)stride;
    uint8_t *dst = pix + (size_t)y * (size_t)video->pitch;
    for (x = 0; x < (int)w; x++) {
      uint8_t b, g, r;
      if (bpp == 24 || bpp == 32) {
        b = row[x * (bpp / 8)];
        g = row[x * (bpp / 8) + 1];
        r = row[x * (bpp / 8) + 2];
      } else {
        int idx = bpp == 8 ? row[x] : bpp == 4 ? (x & 1 ? row[x / 2] & 15 : row[x / 2] >> 4) : (row[x / 8] >> (7 - (x & 7))) & 1;
        b = pal[idx][0];
        g = pal[idx][1];
        r = pal[idx][2];
      }
      dst[x * bpp_out] = b;
      dst[x * bpp_out + 1] = g;
      dst[x * bpp_out + 2] = r;
    }
  }
  free(src);
  return VISUAL_OK;
}
API VisVideo *visual_bitmap_load_new_video(const char *filename)
{
  VisVideo *v = visual_video_new();
  if (!v) return NULL;
  if (visual_bitmap_load(v, filename)) {
    visual_object_unref(OBJ(v));
    return NULL;
  }
  return v;
}

/* ------------------------------------------------------------------ events */
static int lv_event_dtor(VisObject *o)
{
  (void)o;
  return VISUAL_OK;
}
API int visual_event_init(VisEvent *e)
{
  if (!e) return -VISUAL_ERROR_EVENT_NULL;
  memset(e, 0, sizeof *e);
  visual_object_initialize(OBJ(e), FALSE, lv_event_dtor);
  e->type = VISUAL_EVENT_NOEVENT;
  return VISUAL_OK;
}
API VisEvent *visual_event_new(void)
{
  VisEvent *e = NEW0(VisEvent);
  if (!e) return NULL;
  visual_event_init(e);
  visual_object_set_allocated(OBJ(e), TRUE);
  return e;
}
API int visual_event_copy(VisEvent *d, VisEvent *s)
{
  if (!d || !s) return -VISUAL_ERROR_EVENT_NULL;
  d->type = s->type;
  d->event = s->event;
  return VISUAL_OK;
}
API int visual_event_queue_add(VisEventQueue *q, VisEvent *e)
{
  if (!q) return -VISUAL_ERROR_EVENT_QUEUE_NULL;
  if (!e) return -VISUAL_ERROR_EVENT_NULL;
  if (q->eventcount >= 128) {
    visual_object_unref(OBJ(e));
    return -VISUAL_ERROR_GENERAL;
  }
  if (e->type == VISUAL_EVENT_RESIZE) { /* only the newest resize matters */
    visual_event_copy(&q->lastresize, e);
    q->resizenew = TRUE;
    visual_object_unref(OBJ(e));
    return VISUAL_OK;
  }
  if (e->type == VISUAL_EVENT_MOUSEMOTION) {
    q->mousex = e->event.mousemotion.x;
    q->mousey = e->event.mousemotion.y;
  } else if (e->type == VISUAL_EVENT_MOUSEBUTTONDOWN || e->type == VISUAL_EVENT_MOUSEBUTTONUP) q->mousestate = e->event.mousebutton.state;
  q->eventcount++;
  return visual_list_add(&q->events, e);
}
API int visual_event_queue_poll_by_reference(VisEventQueue *q, VisEvent **event)
{
  VisEvent *e;
  if (!q || !event) return FALSE;
  *event = NULL;
  if (q->resizenew) {
    e = visual_event_new();
    if (e) {
      visual_event_copy(e, &q->lastresize);
      q->resizenew = FALSE;
      *event = e;
      return TRUE;
    }
  }
  if (!q->events.head) return FALSE;
  e = (VisEvent *)q->events.head->data;
  {
    VisListEntry *le = q->events.head;
    visual_list_unchain(&q->events, le);
    free(le);
  }
  q->eventcount--;
  *event = e;
  return TRUE;
}
API int visual_event_queue_poll(VisEventQueue *q, VisEvent *event)
{
  VisEvent *e = NULL;
  if (!event) return FALSE;
  if (!visual_event_queue_poll_by_reference(q, &e) || !e) return FALSE;
  visual_event_copy(event, e);
  visual_object_unref(OBJ(e));
  return TRUE;
}
#define EVQ_NEW(q, T)                    \
  VisEvent *ev;                          \
  if (!(q)) return -VISUAL_ERROR_EVENT_QUEUE_NULL; \
  ev = visual_event_new();               \
  if (!ev) return -VISUAL_ERROR_GENERAL; \
  ev->type = (T)
API int visual_event_queue_add_keyboard(VisEventQueue *q, VisKey key, int mod, VisKeyState st)
{
  EVQ_NEW(q, st == VISUAL_KEY_DOWN ? VISUAL_EVENT_KEYDOWN : VISUAL_EVENT_KEYUP);
  ev->event.keyboard.keysym.sym = key;
  ev->event.keyboard.keysym.mod = mod;
  return visual_event_queue_add(q, ev);
}
API int visual_event_queue_add_mousemotion(VisEventQueue *q, int x, int y)
{
  EVQ_NEW(q, VISUAL_EVENT_MOUSEMOTION);
  ev->event.mousemotion.state = q->mousestate;
  ev->event.mousemotion.x = x;
  ev->event.mousemotion.y = y;
  ev->event.mousemotion.xrel = x - q->mousex;
  ev->event.mousemotion.yrel = y - q->mousey;
  return visual_event_queue_add(q, ev);
}
API int visual_event_queue_add_mousebutton(VisEventQueue *q, int button, VisMouseState st, int x, int y)
{
  EVQ_NEW(q, st == VISUAL_MOUSE_DOWN ? VISUAL_EVENT_MOUSEBUTTONDOWN : VISUAL_EVENT_MOUSEBUTTONUP);
  ev->event.mousebutton.button = button;
  ev->event.mousebutton.state = st;
  ev->event.mousebutton.x = x;
  ev->event.mousebutton.y = y;
  return visual_event_queue_add(q, ev);
}
API int visual_event_queue_add_resize(VisEventQueue *q, VisVideo *video, int w, int h)
{
  EVQ_NEW(q, VISUAL_EVENT_RESIZE);
  ev->event.resize.video = video;
  ev->event.resize.width = w;
  ev->event.resize.height = h;
  return visual_event_queue_add(q, ev);
}
API int visual_event_queue_add_newsong(VisEventQueue *q, VisSongInfo *si)
{
  EVQ_NEW(q, VISUAL_EVENT_NEWSONG);
  ev->event.newsong.songinfo = si;
  return visual_event_queue_add(q, ev);
}
API int visual_event_queue_add_param(VisEventQueue *q, void *param)
{
  EVQ_NEW(q, VISUAL_EVENT_PARAM);
  ev->event.param.param = param;
  return visual_event_queue_add(q, ev);
}
API int visual_event_queue_add_visibility(VisEventQueue *q, int vis)
{
  EVQ_NEW(q, VISUAL_EVENT_VISIBILITY);
  ev->event.visibility.is_visible = vis;
  return visual_event_queue_add(q, ev);
}
API int visual_event_queue_add_quit(VisEventQueue *q, int pass_zero_please)
{
  EVQ_NEW(q, VISUAL_EVENT_QUIT);
  ev->event.quit.dummy = pass_zero_please;
  return visual_event_queue_add(q, ev);
}
API int visual_event_queue_add_generic(VisEventQueue *q, int eid, int pi, void *pp)
{
  EVQ_NEW(q, VISUAL_EVENT_GENERIC);
  ev->event.generic.event_id = eid;
  ev->event.generic.data_int = pi;
  ev->event.generic.data_ptr = pp;
  return visual_event_queue_add(q, ev);
}

/* ------------------------------------------------------------------ parameters */
static int lv_pcb_dtor(VisObject *o)
{
  (void)o;
  return VISUAL_OK;
}
static int lv_pe_dtor(VisObject *o)
{
  VisParamEntry *p = (VisParamEntry *)o;
  free(p->name);
  free(p->string);
  visual_palette_free_colors(&p->pal);
  if (p->objdata) visual_object_unref(p->objdata);
  visual_collection_destroy(VISUAL_COLLECTION(&p->callbacks));
  p->name = p->string = NULL;
  p->objdata = NULL;
  return VISUAL_OK;
}
API VisParamEntry *visual_param_entry_new(char *name)
{
  VisParamEntry *p = NEW0(VisParamEntry);
  if (!p) return NULL;
  visual_object_initialize(OBJ(p), TRUE, lv_pe_dtor);
  visual_palette_init(&p->pal);
  visual_list_init(&p->callbacks, visual_object_collection_destroyer);
  p->type = VISUAL_PARAM_ENTRY_TYPE_NULL;
  if (name) p->name = strdup(name);
  return p;
}
API int visual_param_entry_set_name(VisParamEntry *p, char *name)
{
  if (!p) return -VISUAL_ERROR_PARAM_NULL;
  free(p->name);
  p->name = name ? strdup(name) : NULL;
  return VISUAL_OK;
}
API char *visual_param_entry_get_name(VisParamEntry *p) { return p ? p->name : NULL; }
API int visual_param_entry_is(VisParamEntry *p, const char *name) { return p && p->name && name && !strcmp(p->name, name); }
API VisParamEntryType visual_param_entry_get_type(VisParamEntry *p) { return p ? p->type : VISUAL_PARAM_ENTRY_TYPE_NULL; }
API int visual_param_entry_add_callback(VisParamEntry *p, VisParamChangedCallbackFunc cb, void *priv)
{
  static int next_id = 1;
  VisParamEntryCallback *c;
  if (!p) return -VISUAL_ERROR_PARAM_NULL;
  if (!cb) return -VISUAL_ERROR_PARAM_CALLBACK_NULL;
  c = NEW0(VisParamEntryCallback);
  if (!c) return -VISUAL_ERROR_GENERAL;
  visual_object_initialize(OBJ(c), TRUE, lv_pcb_dtor);
  c->id = next_id++;
  c->callback = cb;
  c->priv = priv;
  visual_list_add(&p->callbacks, c);
  return c->id;
}
API int visual_param_entry_remove_callback(VisParamEntry *p, int id)
{
  VisListEntry *le = NULL;
  VisParamEntryCallback *c;
  if (!p) return -VISUAL_ERROR_PARAM_NULL;
  while ((c = (VisParamEntryCallback *)visual_list_next(&p->callbacks, &le)))
    if (c->id == id) return visual_list_delete(&p->callbacks, &le);
  return -VISUAL_ERROR_PARAM_CALLBACK_NULL;
}
API int visual_param_entry_notify_callbacks(VisParamEntry *p)
{
  VisListEntry *le = NULL;
  VisParamEntryCallback *c;
  if (!p) return -VISUAL_ERROR_PARAM_NULL;
  while ((c = (VisParamEntryCallback *)visual_list_next(&p->callbacks, &le))) c->callback(p, c->priv);
  return VISUAL_OK;
}
API int visual_param_entry_changed(VisParamEntry *p)
{
  if (!p) return -VISUAL_ERROR_PARAM_NULL;
  visual_param_entry_notify_callbacks(p);
  if (p->parent && p->parent->eventqueue) visual_event_queue_add_param(p->parent->eventqueue, p);
  return VISUAL_OK;
}
API int visual_param_entry_compare(VisParamEntry *a, VisParamEntry *b)
{
  if (!a || !b || a->type != b->type) return FALSE;
  switch (a->type) {
  case VISUAL_PARAM_ENTRY_TYPE_STRING: return (!a->string && !b->string) || (a->string && b->string && !strcmp(a->string, b->string));
  case VISUAL_PARAM_ENTRY_TYPE_INTEGER: return a->numeric.integer == b->numeric.integer;
  case VISUAL_PARAM_ENTRY_TYPE_FLOAT: return a->numeric.floating == b->numeric.floating;
  case VISUAL_PARAM_ENTRY_TYPE_DOUBLE: return a->numeric.doubleflt == b->numeric.doubleflt;
  case VISUAL_PARAM_ENTRY_TYPE_COLOR: return visual_color_compare(&a->color, &b->color);
  case VISUAL_PARAM_ENTRY_TYPE_PALETTE: {
    int i;
    if (a->pal.ncolors != b->pal.ncolors) return FALSE;
    for (i = 0; i < a->pal.ncolors; i++)
      if (!visual_color_compare(&a->pal.colors[i], &b->pal.colors[i])) return FALSE;
    return TRUE;
  }
  case VISUAL_PARAM_ENTRY_TYPE_OBJECT: return a->objdata == b->objdata;
  default: return TRUE;
  }
}
API int visual_param_entry_set_string(VisParamEntry *p, char *s)
{
  if (!p) return -VISUAL_ERROR_PARAM_NULL;
  if (p->type == VISUAL_PARAM_ENTRY_TYPE_STRING && p->string && s && !strcmp(p->string, s)) return VISUAL_OK;
  free(p->string);
  p->string = s ? strdup(s) : NULL;
  p->type = VISUAL_PARAM_ENTRY_TYPE_STRING;
  visual_param_entry_changed(p);
  return VISUAL_OK;
}
API int visual_param_entry_set_integer(VisParamEntry *p, int v)
{
  if (!p) return -VISUAL_ERROR_PARAM_NULL;
  if (p->type == VISUAL_PARAM_ENTRY_TYPE_INTEGER && p->numeric.integer == v) return VISUAL_OK;
  p->numeric.integer = v;
  p->type = VISUAL_PARAM_ENTRY_TYPE_INTEGER;
  visual_param_entry_changed(p);
  return VISUAL_OK;
}
API int visual_param_entry_set_float(VisParamEntry *p, float v)
{
  if (!p) return -VISUAL_ERROR_PARAM_NULL;
  if (p->type == VISUAL_PARAM_ENTRY_TYPE_FLOAT && p->numeric.floating == v) return VISUAL_OK;
  p->numeric.floating = v;
  p->type = VISUAL_PARAM_ENTRY_TYPE_FLOAT;
  visual_param_entry_changed(p);
  return VISUAL_OK;
}
API int visual_param_entry_set_double(VisParamEntry *p, double v)
{
  if (!p) return -VISUAL_ERROR_PARAM_NULL;
  if (p->type == VISUAL_PARAM_ENTRY_TYPE_DOUBLE && p->numeric.doubleflt == v) return VISUAL_OK;
  p->numeric.doubleflt = v;
  p->type = VISUAL_PARAM_ENTRY_TYPE_DOUBLE;
  visual_param_entry_changed(p);
  return VISUAL_OK;
}
API int visual_param_entry_set_color(VisParamEntry *p, uint8_t r, uint8_t g, uint8_t b)
{
  if (!p) return -VISUAL_ERROR_PARAM_NULL;
  if (p->type == VISUAL_PARAM_ENTRY_TYPE_COLOR && p->color.r == r && p->color.g == g && p->color.b == b) return VISUAL_OK;
  visual_color_set(&p->color, r, g, b);
  p->type = VISUAL_PARAM_ENTRY_TYPE_COLOR;
  visual_param_entry_changed(p);
  return VISUAL_OK;
}
API int visual_param_entry_set_color_by_color(VisParamEntry *p, VisColor *c) { return c ? visual_param_entry_set_color(p, c->r, c->g, c->b) : -VISUAL_ERROR_COLOR_NULL; }
API int visual_param_entry_set_palette(VisParamEntry *p, VisPalette *pal)
{
  int i;
  if (!p) return -VISUAL_ERROR_PARAM_NULL;
  if (!pal) return -VISUAL_ERROR_PALETTE_NULL;
  visual_palette_allocate_colors(&p->pal, pal->ncolors);
  for (i = 0; i < pal->ncolors; i++) visual_color_copy(&p->pal.colors[i], &pal->colors[i]);
  p->type = VISUAL_PARAM_ENTRY_TYPE_PALETTE;
  visual_param_entry_changed(p);
  return VISUAL_OK;
}
API int visual_param_entry_set_object(VisParamEntry *p, VisObject *o)
{
  if (!p) return -VISUAL_ERROR_PARAM_NULL;
  if (o) visual_object_ref(o);
  if (p->objdata) visual_object_unref(p->objdata);
  p->objdata = o;
  p->type = VISUAL_PARAM_ENTRY_TYPE_OBJECT;
  visual_param_entry_changed(p);
  return VISUAL_OK;
}
API char *visual_param_entry_get_string(VisParamEntry *p) { return p ? p->string : NULL; }
API int visual_param_entry_get_integer(VisParamEntry *p) { return p ? p->numeric.integer : 0; }
API float visual_param_entry_get_float(VisParamEntry *p) { return p ? p->numeric.floating : 0.0f; }
API double visual_param_entry_get_double(VisParamEntry *p) { return p ? p->numeric.doubleflt : 0.0; }
API VisColor *visual_param_entry_get_color(VisParamEntry *p) { return p ? &p->color : NULL; }
API VisPalette *visual_param_entry_get_palette(VisParamEntry *p) { return p ? &p->pal : NULL; }
API VisObject *visual_param_entry_get_object(VisParamEntry *p) { return p ? p->objdata : NULL; }
API int visual_param_entry_set_from_param(VisParamEntry *p, VisParamEntry *src)
{
  if (!p || !src) return -VISUAL_ERROR_PARAM_NULL;
  switch (src->type) {
  case VISUAL_PARAM_ENTRY_TYPE_STRING: return visual_param_entry_set_string(p, src->string);
  case VISUAL_PARAM_ENTRY_TYPE_INTEGER: return visual_param_entry_set_integer(p, src->numeric.integer);
  case VISUAL_PARAM_ENTRY_TYPE_FLOAT: return visual_param_entry_set_float(p, src->numeric.floating);
  case VISUAL_PARAM_ENTRY_TYPE_DOUBLE: return visual_param_entry_set_double(p, src->numeric.doubleflt);
  case VISUAL_PARAM_ENTRY_TYPE_COLOR: return visual_param_entry_set_color_by_color(p, &src->color);
  case VISUAL_PARAM_ENTRY_TYPE_PALETTE: return visual_param_entry_set_palette(p, &src->pal);
  case VISUAL_PARAM_ENTRY_TYPE_OBJECT: return visual_param_entry_set_object(p, src->objdata);
  default: return -VISUAL_ERROR_PARAM_INVALID_TYPE;
  }
}
API int visual_param_container_set_eventqueue(VisParamContainer *c, VisEventQueue *q)
{
  if (!c) return -VISUAL_ERROR_PARAM_CONTAINER_NULL;
  c->eventqueue = q;
  return VISUAL_OK;
}
API VisEventQueue *visual_param_container_get_eventqueue(VisParamContainer *c) { return c ? c->eventqueue : NULL; }
API VisParamEntry *visual_param_container_get(VisParamContainer *c, const char *name)
{
  VisListEntry *le = NULL;
  VisParamEntry *p;
  while (c && name && (p = (VisParamEntry *)visual_list_next(&c->entries, &le)))
    if (visual_param_entry_is(p, name)) return p;
  return NULL;
}
API int visual_param_container_add(VisParamContainer *c, VisParamEntry *p)
{
  if (!c) return -VISUAL_ERROR_PARAM_CONTAINER_NULL;
  if (!p) return -VISUAL_ERROR_PARAM_NULL;
  p->parent = c;
  return visual_list_add(&c->entries, p);
}
API int visual_param_container_add_many(VisParamContainer *c, VisParamEntry *params)
{
  int i;
  if (!c) return -VISUAL_ERROR_PARAM_CONTAINER_NULL;
  if (!params) return -VISUAL_ERROR_PARAM_NULL;
  for (i = 0; params[i].type != VISUAL_PARAM_ENTRY_TYPE_END; i++) {
    VisParamEntry *p = visual_param_entry_new(params[i].name);
    if (!p) return -VISUAL_ERROR_GENERAL;
    visual_param_entry_set_from_param(p, &params[i]);
    visual_param_container_add(c, p);
  }
  return VISUAL_OK;
}
API int visual_param_container_remove(VisParamContainer *c, const char *name)
{
  VisListEntry *le = NULL;
  VisParamEntry *p;
  if (!c) return -VISUAL_ERROR_PARAM_CONTAINER_NULL;
  while ((p = (VisParamEntry *)visual_list_next(&c->entries, &le)))
    if (visual_param_entry_is(p, name)) return visual_list_delete(&c->entries, &le);
  return -VISUAL_ERROR_PARAM_NOT_FOUND;
}
API int visual_param_container_copy(VisParamContainer *d, VisParamContainer *s)
{
  VisListEntry *le = NULL;
  VisParamEntry *p;
  if (!d || !s) return -VISUAL_ERROR_PARAM_CONTAINER_NULL;
  while ((p = (VisParamEntry *)visual_list_next(&s->entries, &le))) {
    VisParamEntry *n = visual_param_entry_new(p->name);
    if (!n) return -VISUAL_ERROR_GENERAL;
    visual_param_entry_set_from_param(n, p);
    visual_param_container_add(d, n);
  }
  return VISUAL_OK;
}
API int visual_param_container_copy_match(VisParamContainer *d, VisParamContainer *s)
{
  VisListEntry *le = NULL;
  VisParamEntry *p;
  if (!d || !s) return -VISUAL_ERROR_PARAM_CONTAINER_NULL;
  while ((p = (VisParamEntry *)visual_list_next(&s->entries, &le))) {
    VisParamEntry *m = visual_param_container_get(d, p->name);
    if (m) visual_param_entry_set_from_param(m, p);
  }
  return VISUAL_OK;
}

/* ------------------------------------------------------------------ song info */
API int visual_songinfo_free_strings(VisSongInfo *s)
{
  if (!s) return -VISUAL_ERROR_SONGINFO_NULL;
  free(s->songname);
  free(s->artist);
  free(s->album);
  free(s->song);
  s->songname = s->artist = s->album = s->song = NULL;
  return VISUAL_OK;
}
API int visual_songinfo_set_type(VisSongInfo *s, VisSongInfoType t)
{
  if (!s) return -VISUAL_ERROR_SONGINFO_NULL;
  s->type = t;
  return VISUAL_OK;
}
API int visual_songinfo_set_length(VisSongInfo *s, int v) { if (!s) return -VISUAL_ERROR_SONGINFO_NULL; s->length = v; return VISUAL_OK; }
API int visual_songinfo_set_elapsed(VisSongInfo *s, int v) { if (!s) return -VISUAL_ERROR_SONGINFO_NULL; s->elapsed = v; return VISUAL_OK; }
#define SI_SET(NAME, FIELD) \
  API int visual_songinfo_set_##NAME(VisSongInfo *s, char *v) { if (!s) return -VISUAL_ERROR_SONGINFO_NULL; free(s->FIELD); s->FIELD = v ? strdup(v) : NULL; return VISUAL_OK; }
SI_SET(simple_name, songname)
SI_SET(artist, artist)
SI_SET(album, album)
SI_SET(song, song)
API int visual_songinfo_set_cover(VisSongInfo *s, VisVideo *c)
{
  if (!s) return -VISUAL_ERROR_SONGINFO_NULL;
  if (c) visual_object_ref(OBJ(c));
  if (s->cover) visual_object_unref(OBJ(s->cover));
  s->cover = c;
  return VISUAL_OK;
}
API int visual_songinfo_mark(VisSongInfo *s)
{
  if (!s) return -VISUAL_ERROR_SONGINFO_NULL;
  visual_timer_start(&s->timer);
  return VISUAL_OK;
}
API long visual_songinfo_age(VisSongInfo *s) { return s ? visual_timer_elapsed_msecs(&s->timer) / 1000 : -VISUAL_ERROR_SONGINFO_NULL; }
API int visual_songinfo_copy(VisSongInfo *d, VisSongInfo *s)
{
  if (!d || !s) return -VISUAL_ERROR_SONGINFO_NULL;
  visual_songinfo_free_strings(d);
  d->type = s->type;
  d->length = s->length;
  d->elapsed = s->elapsed;
  d->songname = s->songname ? strdup(s->songname) : NULL;
  d->artist = s->artist ? strdup(s->artist) : NULL;
  d->album = s->album ? strdup(s->album) : NULL;
  d->song = s->song ? strdup(s->song) : NULL;
  visual_songinfo_set_cover(d, s->cover);
  return VISUAL_OK;
}
static int lv_si_str_eq(const char *a, const char *b) { return (!a && !b) || (a && b && !strcmp(a, b)); }
API int visual_songinfo_compare(VisSongInfo *a, VisSongInfo *b)
{
  if (!a || !b || a->type != b->type) return FALSE;
  if (a->type == VISUAL_SONGINFO_TYPE_SIMPLE) return lv_si_str_eq(a->songname, b->songname);
  if (a->type == VISUAL_SONGINFO_TYPE_ADVANCED) return lv_si_str_eq(a->artist, b->artist) && lv_si_str_eq(a->album, b->album) && lv_si_str_eq(a->song, b->song);
  return TRUE;
}

/* ------------------------------------------------------------------ audio extras */
extern int lv_channel_input(VisAudioSamplePoolChannel *c, VisBuffer *buf, VisAudioSampleFormatType fmt);
static int lv_as_dtor(VisObject *o)
{
  VisAudioSample *s = (VisAudioSample *)o;
  if (s->buffer) visual_object_unref(OBJ(s->buffer));
  if (s->processed) visual_object_unref(OBJ(s->processed));
  s->buffer = s->processed = NULL;
  return VISUAL_OK;
}
API int visual_audio_sample_init(VisAudioSample *s, VisBuffer *b, VisTime *ts, VisAudioSampleFormatType f, VisAudioSampleRateType r)
{
  if (!s) return -VISUAL_ERROR_AUDIO_SAMPLE_NULL;
  memset(s, 0, sizeof *s);
  visual_object_initialize(OBJ(s), FALSE, lv_as_dtor);
  visual_time_init(&s->timestamp);
  if (ts) visual_time_copy(&s->timestamp, ts);
  s->format = f;
  s->rate = r;
  s->buffer = b;
  return VISUAL_OK;
}
API VisAudioSample *visual_audio_sample_new(VisBuffer *b, VisTime *ts, VisAudioSampleFormatType f, VisAudioSampleRateType r)
{
  VisAudioSample *s = NEW0(VisAudioSample);
  if (!s) return NULL;
  visual_audio_sample_init(s, b, ts, f, r);
  visual_object_set_allocated(OBJ(s), TRUE);
  return s;
}
API int visual_audio_sample_has_internal(VisAudioSample *s) { return s && s->buffer != NULL; }
API int visual_audio_samplepool_channel_add(VisAudioSamplePoolChannel *c, VisAudioSample *s)
{
  int rc;
  if (!c) return -VISUAL_ERROR_AUDIO_SAMPLEPOOL_CHANNEL_NULL;
  if (!s || !s->buffer) return -VISUAL_ERROR_AUDIO_SAMPLE_NULL;
  rc = lv_channel_input(c, s->buffer, s->format);
  visual_object_unref(OBJ(s));
  return rc;
}
API int visual_audio_samplepool_add(VisAudioSamplePool *p, VisAudioSample *s, char *id)
{
  VisAudioSamplePoolChannel *c;
  if (!p) return -VISUAL_ERROR_AUDIO_SAMPLEPOOL_NULL;
  c = visual_audio_samplepool_get_channel(p, id);
  if (!c) {
    c = visual_audio_samplepool_channel_new(id);
    if (!c) return -VISUAL_ERROR_GENERAL;
    visual_audio_samplepool_add_channel(p, c);
  }
  return visual_audio_samplepool_channel_add(c, s);
}
static float lv_rd(const uint8_t *p, VisAudioSampleFormatType f)
{
  switch (f) {
  case VISUAL_AUDIO_SAMPLE_FORMAT_U8: return ((int)p[0] - 128) / 128.0f;
  case VISUAL_AUDIO_SAMPLE_FORMAT_S8: return (int8_t)p[0] / 128.0f;
  case VISUAL_AUDIO_SAMPLE_FORMAT_U16: { uint16_t v; memcpy(&v, p, 2); return ((int)v - 32768) / 32768.0f; }
  case VISUAL_AUDIO_SAMPLE_FORMAT_S16: { int16_t v; memcpy(&v, p, 2); return v / 32768.0f; }
  case VISUAL_AUDIO_SAMPLE_FORMAT_U32: { uint32_t v; memcpy(&v, p, 4); return (float)(((double)v - 2147483648.0) / 2147483648.0); }
  case VISUAL_AUDIO_SAMPLE_FORMAT_S32: { int32_t v; memcpy(&v, p, 4); return (float)(v / 2147483648.0); }
  case VISUAL_AUDIO_SAMPLE_FORMAT_FLOAT: { float v; memcpy(&v, p, 4); return v; }
  default: return 0;
  }
}
static float lv_clampf(float v) { return v > 1.0f ? 1.0f : v < -1.0f ? -1.0f : v; }
static void lv_wr(uint8_t *p, VisAudioSampleFormatType f, float v)
{
  v = lv_clampf(v);
  switch (f) {
  case VISUAL_AUDIO_SAMPLE_FORMAT_U8: p[0] = (uint8_t)(v * 127.0f + 128.0f); break;
  case VISUAL_AUDIO_SAMPLE_FORMAT_S8: p[0] = (uint8_t)(int8_t)(v * 127.0f); break;
  case VISUAL_AUDIO_SAMPLE_FORMAT_U16: { uint16_t x = (uint16_t)(v * 32767.0f + 32768.0f); memcpy(p, &x, 2); break; }
  case VISUAL_AUDIO_SAMPLE_FORMAT_S16: { int16_t x = (int16_t)(v * 32767.0f); memcpy(p, &x, 2); break; }
  case VISUAL_AUDIO_SAMPLE_FORMAT_U32: { uint32_t x = (uint32_t)((double)v * 2147483647.0 + 2147483648.0); memcpy(p, &x, 4); break; }
  case VISUAL_AUDIO_SAMPLE_FORMAT_S32: { int32_t x = (int32_t)((double)v * 2147483647.0); memcpy(p, &x, 4); break; }
  case VISUAL_AUDIO_SAMPLE_FORMAT_FLOAT: memcpy(p, &v, 4); break;
  default: break;
  }
}
API int visual_audio_sample_transform_format(VisAudioSample *d, VisAudioSample *s, VisAudioSampleFormatType f)
{
  int ss, ds, n, i;
  if (!d || !s || !s->buffer) return -VISUAL_ERROR_AUDIO_SAMPLE_NULL;
  ss = visual_audio_sample_format_get_size(s->format);
  ds = visual_audio_sample_format_get_size(f);
  if (ss <= 0 || ds <= 0) return -VISUAL_ERROR_GENERAL;
  n = (int)(s->buffer->datasize / (visual_size_t)ss);
  if (d->buffer) visual_object_unref(OBJ(d->buffer));
  d->buffer = visual_buffer_new_allocate((visual_size_t)n * (visual_size_t)ds, NULL);
  if (!d->buffer) return -VISUAL_ERROR_GENERAL;
  for (i = 0; i < n; i++) lv_wr((uint8_t *)d->buffer->data + (size_t)i * ds, f, lv_rd((uint8_t *)s->buffer->data + (size_t)i * ss, s->format));
  d->format = f;
  d->rate = s->rate;
  visual_time_copy(&d->timestamp, &s->timestamp);
  return VISUAL_OK;
}
API int visual_audio_sample_transform_rate(VisAudioSample *d, VisAudioSample *s, VisAudioSampleRateType r)
{
  int sz, n, m, i, rs, rd;
  if (!d || !s || !s->buffer) return -VISUAL_ERROR_AUDIO_SAMPLE_NULL;
  sz = visual_audio_sample_format_get_size(s->format);
  rs = visual_audio_sample_rate_get_length(s->rate);
  rd = visual_audio_sample_rate_get_length(r);
  if (sz <= 0 || rs <= 0 || rd <= 0) return -VISUAL_ERROR_GENERAL;
  n = (int)(s->buffer->datasize / (visual_size_t)sz);
  m = (int)((long long)n * rd / rs);
  if (d->buffer) visual_object_unref(OBJ(d->buffer));
  d->buffer = visual_buffer_new_allocate((visual_size_t)m * (visual_size_t)sz, NULL);
  if (!d->buffer) return -VISUAL_ERROR_GENERAL;
  for (i = 0; i < m; i++) {
    int si = (int)((long long)i * rs / rd);
    if (si >= n) si = n - 1;
    memcpy((uint8_t *)d->buffer->data + (size_t)i * sz, (uint8_t *)s->buffer->data + (size_t)si * sz, (size_t)sz);
  }
  d->format = s->format;
  d->rate = r;
  visual_time_copy(&d->timestamp, &s->timestamp);
  return VISUAL_OK;
}
API int visual_audio_sample_buffer_mix(VisBuffer *dest, VisBuffer *src, int divide, float mult)
{
  visual_size_t i, n;
  float *d, *s;
  if (!dest || !src) return -VISUAL_ERROR_BUFFER_NULL;
  n = (dest->datasize < src->datasize ? dest->datasize : src->datasize) / sizeof(float);
  d = (float *)dest->data;
  s = (float *)src->data;
  for (i = 0; i < n; i++) d[i] = (d[i] + s[i] * mult) * (divide ? 0.5f : 1.0f);
  return VISUAL_OK;
}
static int lv_mix_ids(VisAudio *a, VisBuffer *out, char **ids, int n, int divide)
{
  VisBuffer *tmp = visual_buffer_new_allocate(out->datasize, NULL);
  int k, rc = VISUAL_OK;
  visual_size_t i, cnt = out->datasize / sizeof(float);
  float *o = (float *)out->data;
  if (!tmp) return -VISUAL_ERROR_GENERAL;
  for (i = 0; i < cnt; i++) o[i] = 0;
  for (k = 0; k < n; k++) {
    if (visual_audio_get_sample(a, tmp, ids[k])) {
      rc = -VISUAL_ERROR_AUDIO_SAMPLEPOOL_CHANNEL_NULL;
      continue;
    }
    for (i = 0; i < cnt; i++) o[i] += ((float *)tmp->data)[i];
  }
  if (divide && n > 1)
    for (i = 0; i < cnt; i++) o[i] /= (float)n;
  visual_object_unref(OBJ(tmp));
  return rc;
}
API int visual_audio_get_sample_mixed(VisAudio *a, VisBuffer *buf, int divide, int channels, ...)
{
  char *ids[64];
  va_list va;
  int i;
  if (channels < 1 || channels > 64) return -VISUAL_ERROR_GENERAL;
  va_start(va, channels);
  for (i = 0; i < channels; i++) ids[i] = va_arg(va, char *);
  va_end(va);
  return lv_mix_ids(a, buf, ids, channels, divide);
}
API int visual_audio_get_sample_mixed_simple(VisAudio *a, VisBuffer *buf, int channels, ...)
{
  char *ids[64];
  va_list va;
  int i;
  if (channels < 1 || channels > 64) return -VISUAL_ERROR_GENERAL;
  va_start(va, channels);
  for (i = 0; i < channels; i++) ids[i] = va_arg(va, char *);
  va_end(va);
  return lv_mix_ids(a, buf, ids, channels, TRUE);
}
API int visual_audio_sample_buffer_mix_many(VisBuffer *dest, int divide, int channels, ...)
{
  va_list va;
  int i;
  visual_size_t k, cnt;
  float *d;
  if (!dest) return -VISUAL_ERROR_BUFFER_NULL;
  cnt = dest->datasize / sizeof(float);
  d = (float *)dest->data;
  for (k = 0; k < cnt; k++) d[k] = 0;
  va_start(va, channels);
  for (i = 0; i < channels; i++) {
    VisBuffer *b = va_arg(va, VisBuffer *);
    visual_size_t n = b ? b->datasize / sizeof(float) : 0;
    for (k = 0; k < cnt && k < n; k++) d[k] += ((float *)b->data)[k];
  }
  va_end(va);
  if (divide && channels > 1)
    for (k = 0; k < cnt; k++) d[k] /= (float)channels;
  return VISUAL_OK;
}
static int lv_mix_select(VisAudio *a, VisBuffer *out, const char *category, int divide)
{
  VisListEntry *le = NULL;
  VisAudioSamplePoolChannel *c;
  char *ids[64];
  int n = 0;
  if (!a || !a->samplepool) return -VISUAL_ERROR_AUDIO_NULL;
  while (n < 64 && (c = (VisAudioSamplePoolChannel *)visual_list_next(a->samplepool->channels, &le)))
    if (c->channelid && (!category || !strncmp(c->channelid, category, strlen(category)))) ids[n++] = c->channelid;
  if (!n) return -VISUAL_ERROR_AUDIO_SAMPLEPOOL_CHANNEL_NULL;
  return lv_mix_ids(a, out, ids, n, divide);
}
API int visual_audio_get_sample_mixed_category(VisAudio *a, VisBuffer *buf, char *cat, int divide) { return lv_mix_select(a, buf, cat, divide); }
API int visual_audio_get_sample_mixed_all(VisAudio *a, VisBuffer *buf, int divide) { return lv_mix_select(a, buf, NULL, divide); }

/* ------------------------------------------------------------------ palette / random extras */
API VisColor *visual_palette_color_cycle(VisPalette *pal, float rate)
{
  static VisColor out;
  float pos;
  int i, j;
  float t;
  if (!pal || pal->ncolors < 1) return NULL;
  pos = rate - floorf(rate);
  pos *= (float)pal->ncolors;
  i = (int)pos % pal->ncolors;
  j = (i + 1) % pal->ncolors;
  t = pos - floorf(pos);
  out.r = (uint8_t)((float)pal->colors[i].r * (1 - t) + (float)pal->colors[j].r * t);
  out.g = (uint8_t)((float)pal->colors[i].g * (1 - t) + (float)pal->colors[j].g * t);
  out.b = (uint8_t)((float)pal->colors[i].b * (1 - t) + (float)pal->colors[j].b * t);
  return &out;
}
API int visual_random_context_decide(VisRandomContext *r, float a) { return visual_random_context_float(r) < a; }
API double visual_random_context_double(VisRandomContext *r)
{
  uint32_t hi = visual_random_context_int(r) >> 5, lo = visual_random_context_int(r) >> 6;
  return ((double)hi * 67108864.0 + (double)lo) / 9007199254740992.0;
}

/* ------------------------------------------------------------------ video extras */
static uint32_t px_get(const uint8_t *p, int bpp)
{
  switch (bpp) {
  case 1: return p[0];
  case 2: { uint16_t v; memcpy(&v, p, 2); return v; }
  case 3: return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16;
  default: { uint32_t v; memcpy(&v, p, 4); return v; }
  }
}
static void px_put(uint8_t *p, int bpp, uint32_t v)
{
  switch (bpp) {
  case 1: p[0] = (uint8_t)v; break;
  case 2: { uint16_t x = (uint16_t)v; memcpy(p, &x, 2); break; }
  case 3: p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); break;
  default: memcpy(p, &v, 4); break;
  }
}
static void px_rgb(uint32_t v, int bpp, int *r, int *g, int *b)
{
  if (bpp == 2) {
    *r = (int)((v >> 11) & 31) << 3;
    *g = (int)((v >> 5) & 63) << 2;
    *b = (int)(v & 31) << 3;
  } else {
    *b = (int)(v & 255);
    *g = (int)((v >> 8) & 255);
    *r = (int)((v >> 16) & 255);
  }
}
static uint32_t px_pack(int bpp, int r, int g, int b, int a)
{
  r = r < 0 ? 0 : r > 255 ? 255 : r;
  g = g < 0 ? 0 : g > 255 ? 255 : g;
  b = b < 0 ? 0 : b > 255 ? 255 : b;
  if (bpp == 2) return (uint32_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
  return (uint32_t)b | (uint32_t)g << 8 | (uint32_t)r << 16 | (uint32_t)a << 24;
}
static uint8_t *vrow(VisVideo *v, int y) { return (uint8_t *)visual_video_get_pixels(v) + (size_t)y * (size_t)v->pitch; }

static int lv_blit(VisVideo *dest, int dx, int dy, VisVideo *src, int sx, int sy, int w, int h, VisVideoCompositeType type, VisVideoCustomCompositeFunc cf, int alpha)
{
  int y, x, bpp;
  if (!dest || !src) return -VISUAL_ERROR_VIDEO_NULL;
  if (dest->depth != src->depth) return -VISUAL_ERROR_VIDEO_NOT_INDENTICAL;
  if (!visual_video_get_pixels(dest) || !visual_video_get_pixels(src)) return -VISUAL_ERROR_VIDEO_PIXELS_NULL;
  if (sx < 0) { dx -= sx; w += sx; sx = 0; }
  if (sy < 0) { dy -= sy; h += sy; sy = 0; }
  if (dx < 0) { sx -= dx; w += dx; dx = 0; }
  if (dy < 0) { sy -= dy; h += dy; dy = 0; }
  if (sx + w > src->width) w = src->width - sx;
  if (sy + h > src->height) h = src->height - sy;
  if (dx + w > dest->width) w = dest->width - dx;
  if (dy + h > dest->height) h = dest->height - dy;
  if (w <= 0 || h <= 0) return -VISUAL_ERROR_VIDEO_OUT_OF_BOUNDS;
  bpp = src->bpp;
  if (type == VISUAL_VIDEO_COMPOSITE_TYPE_CUSTOM && cf) {
    VisVideo *d = visual_video_new(), *s = visual_video_new();
    int rc = -VISUAL_ERROR_GENERAL;
    if (d && s) {
      visual_video_region_sub_by_values(d, dest, dx, dy, w, h);
      visual_video_region_sub_by_values(s, src, sx, sy, w, h);
      rc = cf(d, s);
    }
    if (d) visual_object_unref(OBJ(d));
    if (s) visual_object_unref(OBJ(s));
    return rc;
  }
  for (y = 0; y < h; y++) {
    uint8_t *drow = vrow(dest, dy + y) + (size_t)dx * (size_t)bpp;
    const uint8_t *srow = vrow(src, sy + y) + (size_t)sx * (size_t)bpp;
    if (type == VISUAL_VIDEO_COMPOSITE_TYPE_NONE && alpha >= 255) {
      memcpy(drow, srow, (size_t)w * (size_t)bpp);
      continue;
    }
    for (x = 0; x < w; x++) {
      uint32_t sp = px_get(srow + x * bpp, bpp);
      int a = 255, skip = 0;
      if (type == VISUAL_VIDEO_COMPOSITE_TYPE_COLORKEY || type == VISUAL_VIDEO_COMPOSITE_TYPE_SURFACECOLORKEY) {
        int r, g, b;
        px_rgb(sp, bpp, &r, &g, &b);
        if (bpp == 1 ? sp == src->colorkey.b : (r == src->colorkey.r && g == src->colorkey.g && b == src->colorkey.b)) skip = 1;
      }
      if (type == VISUAL_VIDEO_COMPOSITE_TYPE_SRC && bpp == 4) a = (int)(sp >> 24);
      if (type == VISUAL_VIDEO_COMPOSITE_TYPE_SURFACE || type == VISUAL_VIDEO_COMPOSITE_TYPE_SURFACECOLORKEY) a = src->density;
      if (type == VISUAL_VIDEO_COMPOSITE_TYPE_NONE) a = alpha;
      if (skip || a <= 0) continue;
      if (a >= 255 || bpp == 1) px_put(drow + x * bpp, bpp, sp);
      else {
        uint32_t dp = px_get(drow + x * bpp, bpp);
        int sr, sg, sb, dr, dg, db;
        px_rgb(sp, bpp, &sr, &sg, &sb);
        px_rgb(dp, bpp, &dr, &dg, &db);
        px_put(drow + x * bpp, bpp, px_pack(bpp, dr + (sr - dr) * a / 255, dg + (sg - dg) * a / 255, db + (sb - db) * a / 255, 255));
      }
    }
  }
  return VISUAL_OK;
}
API int visual_video_blit_overlay_custom(VisVideo *dest, VisVideo *src, int x, int y, VisVideoCustomCompositeFunc cf)
{
  if (!dest || !src) return -VISUAL_ERROR_VIDEO_NULL;
  return lv_blit(dest, x, y, src, 0, 0, src->width, src->height, VISUAL_VIDEO_COMPOSITE_TYPE_CUSTOM, cf, 255);
}
API int visual_video_blit_overlay_rectangle(VisVideo *dest, VisRectangle *dr, VisVideo *src, VisRectangle *sr, int alpha)
{
  if (!dest || !src || !dr || !sr) return -VISUAL_ERROR_VIDEO_NULL;
  return lv_blit(dest, dr->x, dr->y, src, sr->x, sr->y, sr->width < dr->width ? sr->width : dr->width, sr->height < dr->height ? sr->height : dr->height, src->compositetype, src->compfunc, alpha ? 255 : 255);
}
API int visual_video_blit_overlay_rectangle_custom(VisVideo *dest, VisRectangle *dr, VisVideo *src, VisRectangle *sr, VisVideoCustomCompositeFunc cf)
{
  if (!dest || !src || !dr || !sr) return -VISUAL_ERROR_VIDEO_NULL;
  return lv_blit(dest, dr->x, dr->y, src, sr->x, sr->y, sr->width < dr->width ? sr->width : dr->width, sr->height < dr->height ? sr->height : dr->height, VISUAL_VIDEO_COMPOSITE_TYPE_CUSTOM, cf, 255);
}
static int lv_scale_region(VisVideo *dest, VisRectangle *dr, VisVideo *src, VisRectangle *sr, VisVideoScaleMethod m);
API int visual_video_blit_overlay_rectangle_scale(VisVideo *dest, VisRectangle *dr, VisVideo *src, VisRectangle *sr, int alpha, VisVideoScaleMethod m)
{
  VisVideo *tmp;
  int rc;
  (void)alpha;
  if (!dest || !src || !dr || !sr) return -VISUAL_ERROR_VIDEO_NULL;
  tmp = visual_video_new_with_buffer(dr->width, dr->height, src->depth);
  if (!tmp) return -VISUAL_ERROR_GENERAL;
  visual_video_composite_set_type(tmp, src->compositetype);
  visual_video_composite_set_colorkey(tmp, &src->colorkey);
  visual_video_composite_set_surface(tmp, src->density);
  {
    VisRectangle full;
    memset(&full, 0, sizeof full);
    full.width = tmp->width;
    full.height = tmp->height;
    rc = lv_scale_region(tmp, &full, src, sr, m);
  }
  if (!rc) rc = lv_blit(dest, dr->x, dr->y, tmp, 0, 0, tmp->width, tmp->height, tmp->compositetype, tmp->compfunc, 255);
  visual_object_unref(OBJ(tmp));
  return rc;
}
API int visual_video_blit_overlay_rectangle_scale_custom(VisVideo *dest, VisRectangle *dr, VisVideo *src, VisRectangle *sr, VisVideoScaleMethod m, VisVideoCustomCompositeFunc cf)
{
  VisVideo *tmp;
  int rc;
  VisRectangle full;
  if (!dest || !src || !dr || !sr) return -VISUAL_ERROR_VIDEO_NULL;
  tmp = visual_video_new_with_buffer(dr->width, dr->height, src->depth);
  if (!tmp) return -VISUAL_ERROR_GENERAL;
  memset(&full, 0, sizeof full);
  full.width = tmp->width;
  full.height = tmp->height;
  rc = lv_scale_region(tmp, &full, src, sr, m);
  if (!rc) rc = lv_blit(dest, dr->x, dr->y, tmp, 0, 0, tmp->width, tmp->height, VISUAL_VIDEO_COMPOSITE_TYPE_CUSTOM, cf, 255);
  visual_object_unref(OBJ(tmp));
  return rc;
}
static int lv_comp_src(VisVideo *d, VisVideo *s) { return lv_blit(d, 0, 0, s, 0, 0, s->width, s->height, VISUAL_VIDEO_COMPOSITE_TYPE_SRC, NULL, 255); }
static int lv_comp_colorkey(VisVideo *d, VisVideo *s) { return lv_blit(d, 0, 0, s, 0, 0, s->width, s->height, VISUAL_VIDEO_COMPOSITE_TYPE_COLORKEY, NULL, 255); }
static int lv_comp_surface(VisVideo *d, VisVideo *s) { return lv_blit(d, 0, 0, s, 0, 0, s->width, s->height, VISUAL_VIDEO_COMPOSITE_TYPE_SURFACE, NULL, 255); }
static int lv_comp_surfacecolorkey(VisVideo *d, VisVideo *s) { return lv_blit(d, 0, 0, s, 0, 0, s->width, s->height, VISUAL_VIDEO_COMPOSITE_TYPE_SURFACECOLORKEY, NULL, 255); }
static int lv_comp_none(VisVideo *d, VisVideo *s) { return lv_blit(d, 0, 0, s, 0, 0, s->width, s->height, VISUAL_VIDEO_COMPOSITE_TYPE_NONE, NULL, 255); }
API VisVideoCustomCompositeFunc visual_video_composite_get_function(VisVideo *dest, VisVideo *src, int alpha)
{
  (void)dest;
  (void)alpha;
  if (!src) return NULL;
  switch (src->compositetype) {
  case VISUAL_VIDEO_COMPOSITE_TYPE_SRC: return lv_comp_src;
  case VISUAL_VIDEO_COMPOSITE_TYPE_COLORKEY: return lv_comp_colorkey;
  case VISUAL_VIDEO_COMPOSITE_TYPE_SURFACE: return lv_comp_surface;
  case VISUAL_VIDEO_COMPOSITE_TYPE_SURFACECOLORKEY: return lv_comp_surfacecolorkey;
  case VISUAL_VIDEO_COMPOSITE_TYPE_CUSTOM: return src->compfunc;
  default: return lv_comp_none;
  }
}
API int visual_video_region_sub_by_values(VisVideo *dest, VisVideo *src, int x, int y, int w, int h)
{
  if (!dest || !src) return -VISUAL_ERROR_VIDEO_NULL;
  if (x < 0 || y < 0 || w < 0 || h < 0 || x + w > src->width || y + h > src->height) return -VISUAL_ERROR_VIDEO_OUT_OF_BOUNDS;
  if (dest->buffer && dest->buffer->allocated) visual_video_free_buffer(dest);
  dest->depth = src->depth;
  dest->bpp = src->bpp;
  dest->pitch = src->pitch;
  dest->width = w;
  dest->height = h;
  dest->pal = src->pal;
  dest->parent = src;
  dest->compositetype = src->compositetype;
  dest->compfunc = src->compfunc;
  dest->colorkey = src->colorkey;
  dest->density = src->density;
  if (visual_video_get_pixels(src)) {
    visual_buffer_set_data(dest->buffer, vrow(src, y) + (size_t)x * (size_t)src->bpp);
    visual_buffer_set_size(dest->buffer, (visual_size_t)(h * src->pitch));
  }
  free(dest->pixel_rows);
  dest->pixel_rows = NULL;
  return VISUAL_OK;
}
API int visual_video_region_sub(VisVideo *d, VisVideo *s, VisRectangle *r)
{
  if (!r) return -VISUAL_ERROR_RECTANGLE_NULL;
  return visual_video_region_sub_by_values(d, s, r->x, r->y, r->width, r->height);
}
API int visual_video_region_sub_all(VisVideo *d, VisVideo *s) { return s ? visual_video_region_sub_by_values(d, s, 0, 0, s->width, s->height) : -VISUAL_ERROR_VIDEO_NULL; }
API int visual_video_region_sub_with_boundary(VisVideo *d, VisRectangle *dr, VisVideo *s, VisRectangle *sr)
{
  VisRectangle c;
  if (!d || !s || !dr || !sr) return -VISUAL_ERROR_VIDEO_NULL;
  memset(&c, 0, sizeof c);
  c.width = s->width;
  c.height = s->height;
  if (visual_rectangle_clip(dr, &c, sr)) return -VISUAL_ERROR_VIDEO_OUT_OF_BOUNDS;
  return visual_video_region_sub(d, s, dr);
}
API int visual_video_fill_color_rectangle(VisVideo *v, VisColor *c, VisRectangle *r)
{
  int x, y;
  VisRectangle full, cl;
  uint32_t px;
  if (!v || !c) return -VISUAL_ERROR_VIDEO_NULL;
  if (!visual_video_get_pixels(v)) return -VISUAL_ERROR_VIDEO_PIXELS_NULL;
  memset(&full, 0, sizeof full);
  full.width = v->width;
  full.height = v->height;
  if (r) {
    if (visual_rectangle_clip(&cl, &full, r)) return VISUAL_OK;
  } else cl = full;
  px = v->bpp == 1 ? c->b : px_pack(v->bpp, c->r, c->g, c->b, 255);
  for (y = cl.y; y < cl.y + cl.height; y++)
    for (x = cl.x; x < cl.x + cl.width; x++) px_put(vrow(v, y) + x * v->bpp, v->bpp, px);
  return VISUAL_OK;
}
API int visual_video_fill_alpha_rectangle(VisVideo *v, uint8_t dens, VisRectangle *r)
{
  int x, y;
  VisRectangle full, cl;
  if (!v) return -VISUAL_ERROR_VIDEO_NULL;
  if (v->bpp != 4) return -VISUAL_ERROR_VIDEO_INVALID_DEPTH;
  if (!visual_video_get_pixels(v)) return -VISUAL_ERROR_VIDEO_PIXELS_NULL;
  memset(&full, 0, sizeof full);
  full.width = v->width;
  full.height = v->height;
  if (r) {
    if (visual_rectangle_clip(&cl, &full, r)) return VISUAL_OK;
  } else cl = full;
  for (y = cl.y; y < cl.y + cl.height; y++)
    for (x = cl.x; x < cl.x + cl.width; x++) vrow(v, y)[x * 4 + 3] = dens;
  return VISUAL_OK;
}
API int visual_video_fill_alpha(VisVideo *v, uint8_t dens) { return visual_video_fill_alpha_rectangle(v, dens, NULL); }
API int visual_video_fill_alpha_color(VisVideo *v, VisColor *c, uint8_t dens)
{
  int x, y;
  if (!v || !c) return -VISUAL_ERROR_VIDEO_NULL;
  if (v->bpp != 4) return -VISUAL_ERROR_VIDEO_INVALID_DEPTH;
  if (!visual_video_get_pixels(v)) return -VISUAL_ERROR_VIDEO_PIXELS_NULL;
  for (y = 0; y < v->height; y++)
    for (x = 0; x < v->width; x++) {
      uint8_t *p = vrow(v, y) + x * 4;
      if (p[0] == c->b && p[1] == c->g && p[2] == c->r) p[3] = dens;
    }
  return VISUAL_OK;
}
static VisVideo *lv_like(VisVideo *src, int w, int h)
{
  VisVideo *d = visual_video_new_with_buffer(w, h, src->depth);
  if (d) d->pal = src->pal;
  return d;
}
API int visual_video_mirror(VisVideo *dest, VisVideo *src, VisVideoMirrorOrient o)
{
  int x, y, bpp;
  if (!dest || !src) return -VISUAL_ERROR_VIDEO_NULL;
  if (!visual_video_compare_ignore_pitch(dest, src)) return -VISUAL_ERROR_VIDEO_NOT_INDENTICAL;
  bpp = src->bpp;
  for (y = 0; y < src->height; y++)
    for (x = 0; x < src->width; x++) {
      int sx = o == VISUAL_VIDEO_MIRROR_X ? src->width - 1 - x : x, sy = o == VISUAL_VIDEO_MIRROR_Y ? src->height - 1 - y : y;
      memcpy(vrow(dest, y) + x * bpp, vrow(src, sy) + sx * bpp, (size_t)bpp);
    }
  return VISUAL_OK;
}
API VisVideo *visual_video_mirror_new(VisVideo *src, VisVideoMirrorOrient o)
{
  VisVideo *d = src ? lv_like(src, src->width, src->height) : NULL;
  if (d && visual_video_mirror(d, src, o)) {
    visual_object_unref(OBJ(d));
    return NULL;
  }
  return d;
}
API int visual_video_rotate(VisVideo *dest, VisVideo *src, VisVideoRotateDegrees deg)
{
  int x, y, bpp;
  if (!dest || !src) return -VISUAL_ERROR_VIDEO_NULL;
  bpp = src->bpp;
  if (dest->depth != src->depth) return -VISUAL_ERROR_VIDEO_NOT_INDENTICAL;
  for (y = 0; y < src->height; y++)
    for (x = 0; x < src->width; x++) {
      int dx, dy;
      switch (deg) {
      case VISUAL_VIDEO_ROTATE_90: dx = src->height - 1 - y; dy = x; break;
      case VISUAL_VIDEO_ROTATE_180: dx = src->width - 1 - x; dy = src->height - 1 - y; break;
      case VISUAL_VIDEO_ROTATE_270: dx = y; dy = src->width - 1 - x; break;
      default: dx = x; dy = y; break;
      }
      if (dx >= dest->width || dy >= dest->height) return -VISUAL_ERROR_VIDEO_NOT_INDENTICAL;
      memcpy(vrow(dest, dy) + dx * bpp, vrow(src, y) + x * bpp, (size_t)bpp);
    }
  return VISUAL_OK;
}
API VisVideo *visual_video_rotate_new(VisVideo *src, VisVideoRotateDegrees deg)
{
  VisVideo *d;
  if (!src) return NULL;
  d = (deg == VISUAL_VIDEO_ROTATE_90 || deg == VISUAL_VIDEO_ROTATE_270) ? lv_like(src, src->height, src->width) : lv_like(src, src->width, src->height);
  if (d && visual_video_rotate(d, src, deg)) {
    visual_object_unref(OBJ(d));
    return NULL;
  }
  return d;
}
static int lv_scale_region(VisVideo *dest, VisRectangle *dr, VisVideo *src, VisRectangle *sr, VisVideoScaleMethod m)
{
  int x, y, bpp, c, nc;
  if (!dest || !src || !dr || !sr) return -VISUAL_ERROR_VIDEO_NULL;
  if (dest->depth != src->depth) return -VISUAL_ERROR_VIDEO_NOT_INDENTICAL;
  if (m != VISUAL_VIDEO_SCALE_NEAREST && m != VISUAL_VIDEO_SCALE_BILINEAR) return -VISUAL_ERROR_VIDEO_INVALID_SCALE_METHOD;
  if (!visual_video_get_pixels(dest) || !visual_video_get_pixels(src)) return -VISUAL_ERROR_VIDEO_PIXELS_NULL;
  if (sr->x < 0 || sr->y < 0 || sr->width <= 0 || sr->height <= 0 || sr->x + sr->width > src->width || sr->y + sr->height > src->height) return -VISUAL_ERROR_VIDEO_OUT_OF_BOUNDS;
  if (dr->x < 0 || dr->y < 0 || dr->x + dr->width > dest->width || dr->y + dr->height > dest->height) return -VISUAL_ERROR_VIDEO_OUT_OF_BOUNDS;
  bpp = src->bpp;
  nc = bpp == 3 || bpp == 4 ? bpp : 0; /* bilinear only on byte-per-channel formats */
  for (y = 0; y < dr->height; y++)
    for (x = 0; x < dr->width; x++) {
      uint8_t *dp = vrow(dest, dr->y + y) + (size_t)(dr->x + x) * (size_t)bpp;
      if (m == VISUAL_VIDEO_SCALE_BILINEAR && nc) {
        float fx = dr->width > 1 ? (float)x * (float)(sr->width - 1) / (float)(dr->width - 1) : 0, fy = dr->height > 1 ? (float)y * (float)(sr->height - 1) / (float)(dr->height - 1) : 0;
        int x0 = (int)fx, y0 = (int)fy, x1 = x0 + 1 < sr->width ? x0 + 1 : x0, y1 = y0 + 1 < sr->height ? y0 + 1 : y0;
        float tx = fx - (float)x0, ty = fy - (float)y0;
        for (c = 0; c < nc; c++) {
          float a = vrow(src, sr->y + y0)[(sr->x + x0) * bpp + c], b = vrow(src, sr->y + y0)[(sr->x + x1) * bpp + c];
          float cc = vrow(src, sr->y + y1)[(sr->x + x0) * bpp + c], d = vrow(src, sr->y + y1)[(sr->x + x1) * bpp + c];
          dp[c] = (uint8_t)((a * (1 - tx) + b * tx) * (1 - ty) + (cc * (1 - tx) + d * tx) * ty + 0.5f);
        }
      } else {
        int sx = sr->x + (int)((long long)x * sr->width / dr->width), sy = sr->y + (int)((long long)y * sr->height / dr->height);
        memcpy(dp, vrow(src, sy) + (size_t)sx * (size_t)bpp, (size_t)bpp);
      }
    }
  return VISUAL_OK;
}
API int visual_video_scale(VisVideo *dest, VisVideo *src, VisVideoScaleMethod m)
{
  VisRectangle d, s;
  if (!dest || !src) return -VISUAL_ERROR_VIDEO_NULL;
  memset(&d, 0, sizeof d);
  memset(&s, 0, sizeof s);
  d.width = dest->width;
  d.height = dest->height;
  s.width = src->width;
  s.height = src->height;
  return lv_scale_region(dest, &d, src, &s, m);
}
API VisVideo *visual_video_scale_new(VisVideo *src, int w, int h, VisVideoScaleMethod m)
{
  VisVideo *d = src ? lv_like(src, w, h) : NULL;
  if (d && visual_video_scale(d, src, m)) {
    visual_object_unref(OBJ(d));
    return NULL;
  }
  return d;
}
API int visual_video_depth_transform(VisVideo *dst, VisVideo *src)
{
  int x, y;
  if (!dst || !src) return -VISUAL_ERROR_VIDEO_NULL;
  if (dst->width != src->width || dst->height != src->height) return -VISUAL_ERROR_VIDEO_NOT_INDENTICAL;
  if (!visual_video_get_pixels(dst) || !visual_video_get_pixels(src)) return -VISUAL_ERROR_VIDEO_PIXELS_NULL;
  if (dst->bpp == src->bpp) {
    for (y = 0; y < src->height; y++) memcpy(vrow(dst, y), vrow(src, y), (size_t)src->width * (size_t)src->bpp);
    return VISUAL_OK;
  }
  if (dst->bpp == 1 || src->bpp == 0 || dst->bpp == 0) return -VISUAL_ERROR_VIDEO_INVALID_DEPTH;
  for (y = 0; y < src->height; y++)
    for (x = 0; x < src->width; x++) {
      uint32_t sp = px_get(vrow(src, y) + x * src->bpp, src->bpp);
      int r, g, b;
      if (src->bpp == 1) {
        VisPalette *pal = src->pal;
        if (!pal || (int)sp >= pal->ncolors) return -VISUAL_ERROR_PALETTE_NULL;
        r = pal->colors[sp].r;
        g = pal->colors[sp].g;
        b = pal->colors[sp].b;
      } else px_rgb(sp, src->bpp, &r, &g, &b);
      px_put(vrow(dst, y) + x * dst->bpp, dst->bpp, px_pack(dst->bpp, r, g, b, 255));
    }
  return VISUAL_OK;
}
API int visual_video_scale_depth(VisVideo *dest, VisVideo *src, VisVideoScaleMethod m)
{
  VisVideo *tmp;
  int rc;
  if (!dest || !src) return -VISUAL_ERROR_VIDEO_NULL;
  if (dest->depth == src->depth) return visual_video_scale(dest, src, m);
  tmp = visual_video_new_with_buffer(src->width, src->height, dest->depth);
  if (!tmp) return -VISUAL_ERROR_GENERAL;
  rc = visual_video_depth_transform(tmp, src);
  if (!rc) rc = visual_video_scale(dest, tmp, m);
  visual_object_unref(OBJ(tmp));
  return rc;
}
API VisVideo *visual_video_scale_depth_new(VisVideo *src, int w, int h, VisVideoDepth depth, VisVideoScaleMethod m)
{
  VisVideo *d = visual_video_new_with_buffer(w, h, depth);
  if (d && visual_video_scale_depth(d, src, m)) {
    visual_object_unref(OBJ(d));
    return NULL;
  }
  return d;
}
API int visual_video_zoom_double(VisVideo *dest, VisVideo *src)
{
  int x, y, bpp;
  if (!dest || !src) return -VISUAL_ERROR_VIDEO_NULL;
  if (dest->depth != src->depth || dest->width < src->width * 2 || dest->height < src->height * 2) return -VISUAL_ERROR_VIDEO_NOT_INDENTICAL;
  bpp = src->bpp;
  for (y = 0; y < src->height * 2; y++)
    for (x = 0; x < src->width * 2; x++) memcpy(vrow(dest, y) + x * bpp, vrow(src, y / 2) + (x / 2) * bpp, (size_t)bpp);
  return VISUAL_OK;
}

/* ------------------------------------------------------------------ input / morph / transform plugin types */
static VisList *lv_input_list, *lv_morph_list, *lv_transform_list;
static VisList *lv_typed(VisList **cache, const char *type)
{
  if (!*cache && visual_plugin_get_registry()) *cache = visual_plugin_registry_filter(visual_plugin_get_registry(), type);
  return *cache;
}
void lv_ext_quit(void)
{
  VisList **all[3] = {&lv_input_list, &lv_morph_list, &lv_transform_list};
  int i;
  for (i = 0; i < 3; i++)
    if (*all[i]) {
      visual_object_unref(OBJ(*all[i]));
      *all[i] = NULL;
    }
}
API VisList *visual_input_get_list(void) { return lv_typed(&lv_input_list, VISUAL_PLUGIN_TYPE_INPUT); }
API VisList *visual_morph_get_list(void) { return lv_typed(&lv_morph_list, VISUAL_PLUGIN_TYPE_MORPH); }
API VisList *visual_transform_get_list(void) { return lv_typed(&lv_transform_list, VISUAL_PLUGIN_TYPE_TRANSFORM); }
API const char *visual_input_get_next_by_name(const char *n) { return visual_plugin_get_next_by_name(visual_input_get_list(), n); }
API const char *visual_input_get_prev_by_name(const char *n) { return visual_plugin_get_prev_by_name(visual_input_get_list(), n); }
API const char *visual_morph_get_next_by_name(const char *n) { return visual_plugin_get_next_by_name(visual_morph_get_list(), n); }
API const char *visual_morph_get_prev_by_name(const char *n) { return visual_plugin_get_prev_by_name(visual_morph_get_list(), n); }
API const char *visual_transform_get_next_by_name(const char *n) { return visual_plugin_get_next_by_name(visual_transform_get_list(), n); }
API const char *visual_transform_get_prev_by_name(const char *n) { return visual_plugin_get_prev_by_name(visual_transform_get_list(), n); }
API int visual_input_valid_by_name(const char *n) { return visual_plugin_find(visual_input_get_list(), n) != NULL; }
API int visual_morph_valid_by_name(const char *n) { return visual_plugin_find(visual_morph_get_list(), n) != NULL; }
API int visual_transform_valid_by_name(const char *n) { return visual_plugin_find(visual_transform_get_list(), n) != NULL; }

static int lv_input_dtor(VisObject *o)
{
  VisInput *i = (VisInput *)o;
  if (i->plugin) visual_plugin_unload(i->plugin);
  if (i->audio) visual_object_unref(OBJ(i->audio));
  i->plugin = NULL;
  i->audio = NULL;
  return VISUAL_OK;
}
API int visual_input_init(VisInput *in, const char *name)
{
  VisPluginRef *ref;
  if (!in) return -VISUAL_ERROR_INPUT_NULL;
  if (!visual_is_initialized()) return -VISUAL_ERROR_LIBVISUAL_NOT_INITIALIZED;
  memset(in, 0, sizeof *in);
  visual_object_initialize(OBJ(in), FALSE, lv_input_dtor);
  in->audio = visual_audio_new();
  if (name) {
    ref = visual_plugin_find(visual_input_get_list(), name);
    if (!ref) return -VISUAL_ERROR_INPUT_PLUGIN_NULL;
    in->plugin = visual_plugin_load(ref);
    if (!in->plugin) return -VISUAL_ERROR_INPUT_PLUGIN_NULL;
  }
  return VISUAL_OK;
}
API VisInput *visual_input_new(const char *name)
{
  VisInput *in = NEW0(VisInput);
  if (!in) return NULL;
  if (visual_input_init(in, name) != VISUAL_OK) {
    lv_input_dtor(OBJ(in));
    free(in);
    return NULL;
  }
  visual_object_set_allocated(OBJ(in), TRUE);
  return in;
}
API VisPluginData *visual_input_get_plugin(VisInput *in) { return in ? in->plugin : NULL; }
API int visual_input_set_callback(VisInput *in, VisInputUploadCallbackFunc cb, void *priv)
{
  if (!in) return -VISUAL_ERROR_INPUT_NULL;
  in->callback = cb;
  visual_object_set_private(OBJ(in), priv);
  return VISUAL_OK;
}
API int visual_input_realize(VisInput *in)
{
  if (!in) return -VISUAL_ERROR_INPUT_NULL;
  if (!in->plugin) return VISUAL_OK;
  return visual_plugin_realize(in->plugin);
}
API int visual_input_run(VisInput *in)
{
  if (!in) return -VISUAL_ERROR_INPUT_NULL;
  if (in->callback) in->callback(in, in->audio, visual_object_get_private(OBJ(in)));
  else if (in->plugin) {
    VisInputPlugin *ip = (VisInputPlugin *)visual_plugin_get_specific(in->plugin);
    if (!ip || !ip->upload) return -VISUAL_ERROR_INPUT_PLUGIN_NULL;
    ip->upload(in->plugin, in->audio);
  } else return -VISUAL_ERROR_INPUT_PLUGIN_NULL;
  return visual_audio_analyze(in->audio);
}

static int lv_morph_dtor(VisObject *o)
{
  VisMorph *m = (VisMorph *)o;
  if (m->plugin) visual_plugin_unload(m->plugin);
  m->plugin = NULL;
  visual_palette_free_colors(&m->morphpal);
  return VISUAL_OK;
}
API int visual_morph_init(VisMorph *m, const char *name)
{
  VisPluginRef *ref;
  if (!m) return -VISUAL_ERROR_MORPH_NULL;
  if (!visual_is_initialized()) return -VISUAL_ERROR_LIBVISUAL_NOT_INITIALIZED;
  memset(m, 0, sizeof *m);
  visual_object_initialize(OBJ(m), FALSE, lv_morph_dtor);
  visual_palette_init(&m->morphpal);
  visual_palette_allocate_colors(&m->morphpal, 256);
  visual_time_init(&m->morphtime);
  visual_timer_init(&m->timer);
  m->mode = VISUAL_MORPH_MODE_SET;
  if (name) {
    ref = visual_plugin_find(visual_morph_get_list(), name);
    if (!ref) return -VISUAL_ERROR_MORPH_PLUGIN_NULL;
    m->plugin = visual_plugin_load(ref);
    if (!m->plugin) return -VISUAL_ERROR_MORPH_PLUGIN_NULL;
  }
  return VISUAL_OK;
}
API VisMorph *visual_morph_new(const char *name)
{
  VisMorph *m = NEW0(VisMorph);
  if (!m) return NULL;
  if (visual_morph_init(m, name) != VISUAL_OK) {
    lv_morph_dtor(OBJ(m));
    free(m);
    return NULL;
  }
  visual_object_set_allocated(OBJ(m), TRUE);
  return m;
}
API VisPluginData *visual_morph_get_plugin(VisMorph *m) { return m ? m->plugin : NULL; }
API int visual_morph_realize(VisMorph *m)
{
  if (!m) return -VISUAL_ERROR_MORPH_NULL;
  return visual_plugin_realize(m->plugin);
}
API int visual_morph_set_video(VisMorph *m, VisVideo *v) { if (!m) return -VISUAL_ERROR_MORPH_NULL; m->dest = v; return VISUAL_OK; }
API int visual_morph_set_rate(VisMorph *m, float r) { if (!m) return -VISUAL_ERROR_MORPH_NULL; m->rate = r < 0 ? 0 : r > 1 ? 1 : r; return VISUAL_OK; }
API int visual_morph_set_steps(VisMorph *m, int s) { if (!m) return -VISUAL_ERROR_MORPH_NULL; m->steps = s; m->stepsdone = 0; return VISUAL_OK; }
API int visual_morph_set_mode(VisMorph *m, VisMorphMode mode) { if (!m) return -VISUAL_ERROR_MORPH_NULL; m->mode = mode; return VISUAL_OK; }
API int visual_morph_set_time(VisMorph *m, VisTime *t)
{
  if (!m || !t) return -VISUAL_ERROR_MORPH_NULL;
  visual_time_copy(&m->morphtime, t);
  visual_timer_reset(&m->timer);
  return VISUAL_OK;
}
API VisPalette *visual_morph_get_palette(VisMorph *m) { return m ? &m->morphpal : NULL; }
API int visual_morph_requests_audio(VisMorph *m)
{
  VisMorphPlugin *p = m && m->plugin ? (VisMorphPlugin *)visual_plugin_get_specific(m->plugin) : NULL;
  return p ? p->requests_audio : FALSE;
}
API VisVideoAttributeOptions *visual_morph_get_video_attribute_options(VisMorph *m)
{
  VisMorphPlugin *p = m && m->plugin ? (VisMorphPlugin *)visual_plugin_get_specific(m->plugin) : NULL;
  return p ? &p->vidoptions : NULL;
}
API int visual_morph_get_supported_depth(VisMorph *m)
{
  VisVideoAttributeOptions *o = visual_morph_get_video_attribute_options(m);
  return o ? o->depth : -VISUAL_ERROR_MORPH_PLUGIN_NULL;
}
API int visual_morph_is_done(VisMorph *m)
{
  if (!m) return TRUE;
  switch (m->mode) {
  case VISUAL_MORPH_MODE_STEPS: return m->stepsdone >= m->steps;
  case VISUAL_MORPH_MODE_TIME: return visual_timer_has_passed(&m->timer, &m->morphtime);
  default: return m->rate >= 1.0f;
  }
}
API int visual_morph_run(VisMorph *m, VisAudio *audio, VisVideo *s1, VisVideo *s2)
{
  VisMorphPlugin *p;
  float rate;
  if (!m) return -VISUAL_ERROR_MORPH_NULL;
  if (!m->plugin) return -VISUAL_ERROR_MORPH_PLUGIN_NULL;
  p = (VisMorphPlugin *)visual_plugin_get_specific(m->plugin);
  if (!p || !p->apply) return -VISUAL_ERROR_MORPH_PLUGIN_NULL;
  if (!m->dest) return -VISUAL_ERROR_VIDEO_NULL;
  switch (m->mode) {
  case VISUAL_MORPH_MODE_STEPS:
    rate = m->steps > 0 ? (float)m->stepsdone / (float)m->steps : 1.0f;
    m->stepsdone++;
    break;
  case VISUAL_MORPH_MODE_TIME: {
    VisTime e;
    if (!visual_timer_is_active(&m->timer)) visual_timer_start(&m->timer);
    visual_time_init(&e);
    visual_timer_elapsed(&m->timer, &e);
    rate = (float)(e.tv_sec * 1000000 + e.tv_usec) / (float)(m->morphtime.tv_sec * 1000000 + m->morphtime.tv_usec + 1);
    break;
  }
  default: rate = m->rate; break;
  }
  rate = rate < 0 ? 0 : rate > 1 ? 1 : rate;
  m->rate = rate;
  if (m->dest->depth == VISUAL_VIDEO_DEPTH_8BIT && p->palette) p->palette(m->plugin, rate, audio, &m->morphpal, s1, s2);
  return p->apply(m->plugin, rate, audio, m->dest, s1, s2);
}

static int lv_transform_dtor(VisObject *o)
{
  VisTransform *t = (VisTransform *)o;
  if (t->plugin) visual_plugin_unload(t->plugin);
  t->plugin = NULL;
  return VISUAL_OK;
}
API int visual_transform_init(VisTransform *t, const char *name)
{
  VisPluginRef *ref;
  if (!t) return -VISUAL_ERROR_TRANSFORM_NULL;
  if (!visual_is_initialized()) return -VISUAL_ERROR_LIBVISUAL_NOT_INITIALIZED;
  memset(t, 0, sizeof *t);
  visual_object_initialize(OBJ(t), FALSE, lv_transform_dtor);
  if (name) {
    ref = visual_plugin_find(visual_transform_get_list(), name);
    if (!ref) return -VISUAL_ERROR_TRANSFORM_PLUGIN_NULL;
    t->plugin = visual_plugin_load(ref);
    if (!t->plugin) return -VISUAL_ERROR_TRANSFORM_PLUGIN_NULL;
  }
  return VISUAL_OK;
}
API VisTransform *visual_transform_new(const char *name)
{
  VisTransform *t = NEW0(VisTransform);
  if (!t) return NULL;
  if (visual_transform_init(t, name) != VISUAL_OK) {
    lv_transform_dtor(OBJ(t));
    free(t);
    return NULL;
  }
  visual_object_set_allocated(OBJ(t), TRUE);
  return t;
}
API VisPluginData *visual_transform_get_plugin(VisTransform *t) { return t ? t->plugin : NULL; }
API int visual_transform_realize(VisTransform *t)
{
  if (!t) return -VISUAL_ERROR_TRANSFORM_NULL;
  return visual_plugin_realize(t->plugin);
}
API int visual_transform_set_video(VisTransform *t, VisVideo *v) { if (!t) return -VISUAL_ERROR_TRANSFORM_NULL; t->video = v; return VISUAL_OK; }
API int visual_transform_set_palette(VisTransform *t, VisPalette *p) { if (!t) return -VISUAL_ERROR_TRANSFORM_NULL; t->pal = p; return VISUAL_OK; }
API VisVideoAttributeOptions *visual_transform_get_video_attribute_options(VisTransform *t)
{
  VisTransformPlugin *p = t && t->plugin ? (VisTransformPlugin *)visual_plugin_get_specific(t->plugin) : NULL;
  return p ? &p->vidoptions : NULL;
}
API int visual_transform_get_supported_depth(VisTransform *t)
{
  VisVideoAttributeOptions *o = visual_transform_get_video_attribute_options(t);
  return o ? o->depth : -VISUAL_ERROR_TRANSFORM_PLUGIN_NULL;
}
API int visual_transform_video_negotiate(VisTransform *t)
{
  if (!t) return -VISUAL_ERROR_TRANSFORM_NULL;
  if (!t->video) return -VISUAL_ERROR_TRANSFORM_VIDEO_NULL;
  return (visual_transform_get_supported_depth(t) & t->video->depth) ? VISUAL_OK : -VISUAL_ERROR_TRANSFORM_NEGOTIATE;
}
API int visual_transform_run_video(VisTransform *t, VisAudio *audio)
{
  VisTransformPlugin *p;
  if (!t) return -VISUAL_ERROR_TRANSFORM_NULL;
  p = t->plugin ? (VisTransformPlugin *)visual_plugin_get_specific(t->plugin) : NULL;
  if (!p || !p->video) return -VISUAL_ERROR_TRANSFORM_PLUGIN_NULL;
  if (!t->video) return -VISUAL_ERROR_TRANSFORM_VIDEO_NULL;
  return p->video(t->plugin, t->video, audio);
}
API int visual_transform_run_palette(VisTransform *t, VisAudio *audio)
{
  VisTransformPlugin *p;
  if (!t) return -VISUAL_ERROR_TRANSFORM_NULL;
  p = t->plugin ? (VisTransformPlugin *)visual_plugin_get_specific(t->plugin) : NULL;
  if (!p || !p->palette) return -VISUAL_ERROR_TRANSFORM_PLUGIN_NULL;
  if (!t->pal) return -VISUAL_ERROR_TRANSFORM_PALETTE_NULL;
  return p->palette(t->plugin, t->pal, audio);
}
API int visual_transform_run(VisTransform *t, VisAudio *audio)
{
  VisTransformPlugin *p = t && t->plugin ? (VisTransformPlugin *)visual_plugin_get_specific(t->plugin) : NULL;
  int rc = VISUAL_OK;
  if (!t) return -VISUAL_ERROR_TRANSFORM_NULL;
  if (p && p->palette && t->pal) rc = visual_transform_run_palette(t, audio);
  if (!rc && p && p->video && t->video) rc = visual_transform_run_video(t, audio);
  return rc;
}

/* built-in plugins of these types: "cats_alphablend" morph, "cats_silence" input */
static int lv_nb_init(VisPluginData *p) { (void)p; return VISUAL_OK; }
static int lv_nb_cleanup(VisPluginData *p) { (void)p; return VISUAL_OK; }
static int lv_nb_upload(VisPluginData *p, VisAudio *a)
{
  (void)p;
  (void)a;
  return VISUAL_OK; /* nothing to add: silence */
}
static int lv_nb_morph_apply(VisPluginData *p, float rate, VisAudio *audio, VisVideo *dest, VisVideo *s1, VisVideo *s2)
{
  int x, y, c, bpp = dest->bpp;
  (void)p;
  (void)audio;
  if (!s1 || !s2 || s1->depth != dest->depth || s2->depth != dest->depth) return -VISUAL_ERROR_VIDEO_NOT_INDENTICAL;
  for (y = 0; y < dest->height; y++)
    for (x = 0; x < dest->width; x++) {
      uint8_t *d = vrow(dest, y) + x * bpp;
      const uint8_t *a = vrow(s1, y) + x * bpp, *b = vrow(s2, y) + x * bpp;
      if (bpp >= 3)
        for (c = 0; c < bpp; c++) d[c] = (uint8_t)((float)a[c] * (1.0f - rate) + (float)b[c] * rate);
      else if (bpp == 2) {
        int r1, g1, b1, r2, g2, b2;
        px_rgb(px_get(a, 2), 2, &r1, &g1, &b1);
        px_rgb(px_get(b, 2), 2, &r2, &g2, &b2);
        px_put(d, 2, px_pack(2, (int)((float)r1 * (1 - rate) + (float)r2 * rate), (int)((float)g1 * (1 - rate) + (float)g2 * rate), (int)((float)b1 * (1 - rate) + (float)b2 * rate), 255));
      } else d[0] = rate < 0.5f ? a[0] : b[0];
    }
  return VISUAL_OK;
}
static VisMorphPlugin lv_b_morph;
static VisInputPlugin lv_b_input;
static VisPluginInfo lv_b_ext_info[2];
static void lv_reg(VisList *list, VisPluginInfo *pi, int idx, const char *type, const char *name, const char *about, VisObject *plugin)
{
  VisPluginRef *r = visual_plugin_ref_new();
  if (!r) return;
  memset(pi, 0, sizeof *pi);
  visual_object_initialize(OBJ(pi), FALSE, NULL);
  pi->type = (char *)type;
  pi->plugname = (char *)name;
  pi->name = (char *)name;
  pi->author = (char *)"Project cats-codec";
  pi->version = (char *)"1.0";
  pi->about = (char *)about;
  pi->help = (char *)about;
  pi->license = (char *)VISUAL_PLUGIN_LICENSE_LGPL;
  pi->init = lv_nb_init;
  pi->cleanup = lv_nb_cleanup;
  pi->plugin = plugin;
  r->index = idx;
  r->info = visual_plugin_info_new();
  visual_plugin_info_copy(r->info, pi);
  visual_list_add(list, r);
}
void lv_ext_register(VisList *registry)
{
  memset(&lv_b_morph, 0, sizeof lv_b_morph);
  visual_object_initialize(OBJ(&lv_b_morph), FALSE, NULL);
  lv_b_morph.apply = lv_nb_morph_apply;
  lv_b_morph.vidoptions.depth = VISUAL_VIDEO_DEPTH_8BIT | VISUAL_VIDEO_DEPTH_16BIT | VISUAL_VIDEO_DEPTH_24BIT | VISUAL_VIDEO_DEPTH_32BIT;
  memset(&lv_b_input, 0, sizeof lv_b_input);
  visual_object_initialize(OBJ(&lv_b_input), FALSE, NULL);
  lv_b_input.upload = lv_nb_upload;
  lv_reg(registry, &lv_b_ext_info[0], 0, VISUAL_PLUGIN_TYPE_MORPH, "cats_alphablend", "Cross-fades two pictures", OBJ(&lv_b_morph));
  lv_reg(registry, &lv_b_ext_info[1], 1, VISUAL_PLUGIN_TYPE_INPUT, "cats_silence", "Produces no audio", OBJ(&lv_b_input));
}

/* ------------------------------------------------------------------ VisBin */
static int lv_bin_dtor(VisObject *o)
{
  VisBin *b = (VisBin *)o;
  if (b->managed && b->actor) visual_object_unref(OBJ(b->actor));
  if (b->inputmanaged && b->input) visual_object_unref(OBJ(b->input));
  if (b->morphmanaged && b->morph) visual_object_unref(OBJ(b->morph));
  if (b->actmorphmanaged && b->actmorph) visual_object_unref(OBJ(b->actmorph));
  if (b->privvid) visual_object_unref(OBJ(b->privvid));
  if (b->actmorphvideo) visual_object_unref(OBJ(b->actmorphvideo));
  return VISUAL_OK;
}
API VisBin *visual_bin_new(void)
{
  VisBin *b = NEW0(VisBin);
  if (!b) return NULL;
  visual_object_initialize(OBJ(b), TRUE, lv_bin_dtor);
  visual_time_init(&b->morphtime);
  b->depthflag = VISUAL_VIDEO_DEPTH_ALL;
  b->depthpreferred = VISUAL_BIN_DEPTH_HIGHEST;
  b->morphstyle = VISUAL_SWITCH_STYLE_DIRECT;
  b->morphmode = VISUAL_MORPH_MODE_SET;
  b->morphsteps = 10;
  return b;
}
API int visual_bin_set_video(VisBin *b, VisVideo *v) { if (!b) return -VISUAL_ERROR_NULL; b->actvideo = v; return VISUAL_OK; }
API int visual_bin_set_supported_depth(VisBin *b, int flag) { if (!b) return -VISUAL_ERROR_NULL; b->depthflag = flag; return VISUAL_OK; }
API int visual_bin_set_preferred_depth(VisBin *b, VisBinDepth d) { if (!b) return -VISUAL_ERROR_NULL; b->depthpreferred = d; return VISUAL_OK; }
API int visual_bin_set_depth(VisBin *b, int depth)
{
  if (!b) return -VISUAL_ERROR_NULL;
  b->depthforced = depth;
  b->depthforcedmain = depth;
  return VISUAL_OK;
}
API int visual_bin_get_depth(VisBin *b) { return b ? b->depth : -VISUAL_ERROR_NULL; }
API int visual_bin_depth_changed(VisBin *b)
{
  int c;
  if (!b) return -VISUAL_ERROR_NULL;
  c = b->depthchanged;
  b->depthchanged = FALSE;
  return c;
}
API VisActor *visual_bin_get_actor(VisBin *b) { return b ? b->actor : NULL; }
API VisInput *visual_bin_get_input(VisBin *b) { return b ? b->input : NULL; }
API VisMorph *visual_bin_get_morph(VisBin *b) { return b ? b->morph : NULL; }
API int visual_bin_set_actor(VisBin *b, VisActor *a)
{
  if (!b) return -VISUAL_ERROR_NULL;
  if (b->managed && b->actor) visual_object_unref(OBJ(b->actor));
  b->actor = a;
  b->managed = FALSE;
  return VISUAL_OK;
}
API int visual_bin_set_input(VisBin *b, VisInput *i)
{
  if (!b) return -VISUAL_ERROR_NULL;
  if (b->inputmanaged && b->input) visual_object_unref(OBJ(b->input));
  b->input = i;
  b->inputmanaged = FALSE;
  return VISUAL_OK;
}
API int visual_bin_set_morph(VisBin *b, VisMorph *m)
{
  if (!b) return -VISUAL_ERROR_NULL;
  if (b->morphmanaged && b->morph) visual_object_unref(OBJ(b->morph));
  b->morph = m;
  b->morphmanaged = FALSE;
  return VISUAL_OK;
}
API int visual_bin_set_morph_by_name(VisBin *b, char *name)
{
  VisMorph *m;
  if (!b) return -VISUAL_ERROR_NULL;
  m = visual_morph_new(name);
  if (!m) return -VISUAL_ERROR_MORPH_PLUGIN_NULL;
  visual_bin_set_morph(b, m);
  b->morphmanaged = TRUE;
  return visual_morph_realize(m);
}
API int visual_bin_connect(VisBin *b, VisActor *a, VisInput *i)
{
  if (!b) return -VISUAL_ERROR_NULL;
  visual_bin_set_actor(b, a);
  visual_bin_set_input(b, i);
  return VISUAL_OK;
}
API int visual_bin_connect_by_names(VisBin *b, char *actname, char *inname)
{
  VisActor *a;
  VisInput *i;
  if (!b) return -VISUAL_ERROR_NULL;
  if (!actname || !visual_actor_valid_by_name(actname)) return -VISUAL_ERROR_ACTOR_PLUGIN_NULL;
  a = visual_actor_new(actname);
  if (!a) return -VISUAL_ERROR_ACTOR_PLUGIN_NULL;
  i = visual_input_new(inname ? inname : "cats_silence");
  if (!i) {
    visual_object_unref(OBJ(a));
    return -VISUAL_ERROR_INPUT_PLUGIN_NULL;
  }
  visual_bin_connect(b, a, i);
  b->managed = TRUE;
  b->inputmanaged = TRUE;
  return VISUAL_OK;
}
API int visual_bin_realize(VisBin *b)
{
  if (!b) return -VISUAL_ERROR_NULL;
  if (b->actor) visual_actor_realize(b->actor);
  if (b->input) visual_input_realize(b->input);
  if (b->morph) visual_morph_realize(b->morph);
  return VISUAL_OK;
}
API VisPalette *visual_bin_get_palette(VisBin *b)
{
  if (!b) return NULL;
  if (b->morphing && b->morph) return visual_morph_get_palette(b->morph);
  return b->actor ? visual_actor_get_palette(b->actor) : NULL;
}
static int lv_bin_pick_depth(VisBin *b, int supported)
{
  int usable = supported & b->depthflag;
  if (b->depthforced) return (supported & b->depthforced) ? b->depthforced : -1;
  if (b->actvideo && (usable & b->actvideo->depth)) return b->actvideo->depth;
  if (!usable) return -1;
  return b->depthpreferred == VISUAL_BIN_DEPTH_LOWEST ? (int)visual_video_depth_get_lowest(usable) : (int)visual_video_depth_get_highest(usable);
}
API int visual_bin_sync(VisBin *b, int noevent)
{
  int supported, depth;
  VisVideo *target;
  if (!b) return -VISUAL_ERROR_NULL;
  if (!b->actor) return -VISUAL_ERROR_ACTOR_NULL;
  if (!b->actvideo) return -VISUAL_ERROR_VIDEO_NULL;
  supported = visual_actor_get_supported_depth(b->actor);
  if (supported < 0) return supported;
  depth = lv_bin_pick_depth(b, supported);
  if (depth < 0) return -VISUAL_ERROR_VIDEO_INVALID_DEPTH;
  b->depthold = b->depth;
  b->depth = depth;
  b->depthchanged = b->depthold != 0 && b->depthold != depth;
  if (b->privvid) {
    visual_object_unref(OBJ(b->privvid));
    b->privvid = NULL;
  }
  if (depth == (int)b->actvideo->depth) target = b->actvideo;
  else {
    b->privvid = visual_video_new_with_buffer(b->actvideo->width, b->actvideo->height, (VisVideoDepth)depth);
    if (!b->privvid) return -VISUAL_ERROR_GENERAL;
    target = b->privvid;
  }
  visual_actor_set_video(b->actor, target);
  return visual_actor_video_negotiate(b->actor, depth, noevent, FALSE);
}
API int visual_bin_switch_set_style(VisBin *b, VisBinSwitchStyle s) { if (!b) return -VISUAL_ERROR_NULL; b->morphstyle = s; return VISUAL_OK; }
API int visual_bin_switch_set_automatic(VisBin *b, int a) { if (!b) return -VISUAL_ERROR_NULL; b->morphautomatic = a; return VISUAL_OK; }
API int visual_bin_switch_set_steps(VisBin *b, int s) { if (!b) return -VISUAL_ERROR_NULL; b->morphsteps = s; return VISUAL_OK; }
API int visual_bin_switch_set_mode(VisBin *b, VisMorphMode m) { if (!b) return -VISUAL_ERROR_NULL; b->morphmode = m; return VISUAL_OK; }
API int visual_bin_switch_set_rate(VisBin *b, float r) { if (!b) return -VISUAL_ERROR_NULL; b->morphrate = r; return VISUAL_OK; }
API int visual_bin_switch_set_time(VisBin *b, long sec, long usec) { if (!b) return -VISUAL_ERROR_NULL; return visual_time_set(&b->morphtime, sec, usec); }
API int visual_bin_switch_finalize(VisBin *b)
{
  if (!b) return -VISUAL_ERROR_NULL;
  if (!b->morphing || !b->actmorph) return VISUAL_OK;
  if (b->managed && b->actor) visual_object_unref(OBJ(b->actor));
  b->actor = b->actmorph;
  b->managed = b->actmorphmanaged;
  b->actmorph = NULL;
  b->actmorphmanaged = FALSE;
  if (b->actmorphvideo) {
    visual_object_unref(OBJ(b->actmorphvideo));
    b->actmorphvideo = NULL;
  }
  b->morphing = FALSE;
  return visual_bin_sync(b, TRUE);
}
API int visual_bin_switch_actor(VisBin *b, VisActor *a)
{
  if (!b || !a) return -VISUAL_ERROR_NULL;
  if (b->morphing) visual_bin_switch_finalize(b);
  visual_actor_realize(a);
  if (b->morphstyle == VISUAL_SWITCH_STYLE_MORPH && b->actor && b->actvideo) {
    if (!b->morph) visual_bin_set_morph_by_name(b, "cats_alphablend");
    if (b->morph) {
      int supported = visual_actor_get_supported_depth(a);
      b->actmorph = a;
      b->actmorphmanaged = FALSE;
      b->actmorphvideo = visual_video_new_with_buffer(b->actvideo->width, b->actvideo->height, b->actvideo->depth);
      if (b->actmorphvideo && (supported & b->actvideo->depth)) {
        visual_actor_set_video(a, b->actmorphvideo);
        visual_actor_video_negotiate(a, b->actvideo->depth, TRUE, FALSE);
        visual_morph_set_video(b->morph, b->actvideo);
        visual_morph_set_mode(b->morph, b->morphmode);
        visual_morph_set_steps(b->morph, b->morphsteps);
        visual_morph_set_rate(b->morph, b->morphrate);
        visual_morph_set_time(b->morph, &b->morphtime);
        b->morphing = TRUE;
        b->morphstepsdone = 0;
        return VISUAL_OK;
      }
      if (b->actmorphvideo) visual_object_unref(OBJ(b->actmorphvideo));
      b->actmorphvideo = NULL;
      b->actmorph = NULL;
    }
  }
  if (b->managed && b->actor) visual_object_unref(OBJ(b->actor));
  b->actor = a;
  b->managed = FALSE;
  return b->actvideo ? visual_bin_sync(b, TRUE) : VISUAL_OK;
}
API int visual_bin_switch_actor_by_name(VisBin *b, char *name)
{
  VisActor *a;
  int rc;
  if (!b) return -VISUAL_ERROR_NULL;
  if (!name || !visual_actor_valid_by_name(name)) return -VISUAL_ERROR_ACTOR_PLUGIN_NULL;
  a = visual_actor_new(name);
  if (!a) return -VISUAL_ERROR_ACTOR_PLUGIN_NULL;
  rc = visual_bin_switch_actor(b, a);
  if (b->morphing && b->actmorph == a) b->actmorphmanaged = TRUE;
  else if (b->actor == a) b->managed = TRUE;
  return rc;
}
API int visual_bin_run(VisBin *b)
{
  VisAudio *audio;
  int rc;
  if (!b) return -VISUAL_ERROR_NULL;
  if (!b->actor) return -VISUAL_ERROR_ACTOR_NULL;
  if (!b->input) return -VISUAL_ERROR_INPUT_NULL;
  if (!b->actvideo) return -VISUAL_ERROR_VIDEO_NULL;
  rc = visual_input_run(b->input);
  if (rc) return rc;
  audio = b->input->audio;
  rc = visual_actor_run(b->actor, audio);
  if (rc) return rc;
  if (b->privvid) {
    b->privvid->pal = visual_actor_get_palette(b->actor);
    rc = visual_video_depth_transform(b->actvideo, b->privvid);
    if (rc) return rc;
  }
  if (b->morphing && b->actmorph && b->morph) {
    rc = visual_actor_run(b->actmorph, audio);
    if (rc) return rc;
    rc = visual_morph_run(b->morph, audio, b->actvideo, b->actmorphvideo);
    if (rc) return rc;
    if (visual_morph_is_done(b->morph)) {
      if (b->morphautomatic) visual_bin_switch_finalize(b);
    }
  }
  return VISUAL_OK;
}

/* ------------------------------------------------------------------ UI description tree */
#define UINEW(T, WT, DT)                                                  \
  T *w = NEW0(T);                                                         \
  if (!w) return NULL;                                                    \
  visual_object_initialize(OBJ(w), TRUE, DT);                             \
  ((VisUIWidget *)w)->type = (WT)
static char *ui_dup(const char *s) { return s ? strdup(s) : NULL; }
static void ui_adopt(VisUIWidget *child, VisUIWidget *parent) { child->parent = parent; }
static int ui_widget_dtor(VisObject *o)
{
  VisUIWidget *w = (VisUIWidget *)o;
  free((void *)w->tooltip);
  w->tooltip = NULL;
  return VISUAL_OK;
}
static int ui_container_dtor(VisObject *o)
{
  VisUIContainer *c = (VisUIContainer *)o;
  if (c->child) visual_object_unref(OBJ(c->child));
  c->child = NULL;
  return ui_widget_dtor(o);
}
static int ui_box_dtor(VisObject *o)
{
  VisUIBox *b = (VisUIBox *)o;
  visual_collection_destroy(VISUAL_COLLECTION(&b->childs));
  return ui_container_dtor(o);
}
static int ui_tentry_dtor(VisObject *o)
{
  VisUITableEntry *e = (VisUITableEntry *)o;
  if (e->widget) visual_object_unref(OBJ(e->widget));
  e->widget = NULL;
  return VISUAL_OK;
}
static int ui_table_dtor(VisObject *o)
{
  VisUITable *t = (VisUITable *)o;
  visual_collection_destroy(VISUAL_COLLECTION(&t->childs));
  return ui_container_dtor(o);
}
static int ui_notebook_dtor(VisObject *o)
{
  VisUINotebook *n = (VisUINotebook *)o;
  visual_collection_destroy(VISUAL_COLLECTION(&n->childs));
  visual_collection_destroy(VISUAL_COLLECTION(&n->labels));
  return ui_container_dtor(o);
}
static int ui_frame_dtor(VisObject *o)
{
  free((void *)((VisUIFrame *)o)->name);
  return ui_container_dtor(o);
}
static int ui_label_dtor(VisObject *o)
{
  free((void *)((VisUILabel *)o)->text);
  return ui_widget_dtor(o);
}
static int ui_image_dtor(VisObject *o)
{
  VisUIImage *i = (VisUIImage *)o;
  if (i->image) visual_object_unref(OBJ(i->image));
  return ui_widget_dtor(o);
}
static int ui_mutator_dtor(VisObject *o) { return ui_widget_dtor(o); }
static int ui_centry_dtor(VisObject *o)
{
  VisUIChoiceEntry *e = (VisUIChoiceEntry *)o;
  free((void *)e->name);
  if (e->value) visual_object_unref(OBJ(e->value));
  return VISUAL_OK;
}
static int ui_choice_dtor(VisObject *o)
{
  visual_collection_destroy(VISUAL_COLLECTION(&((VisUIChoice *)o)->choices.choices));
  return ui_widget_dtor(o);
}
static int ui_checkbox_dtor(VisObject *o)
{
  free((void *)((VisUICheckbox *)o)->name);
  return ui_choice_dtor(o);
}

API VisUIWidget *visual_ui_widget_new(void)
{
  UINEW(VisUIWidget, VISUAL_WIDGET_TYPE_WIDGET, ui_widget_dtor);
  w->width = w->height = -1;
  return w;
}
API int visual_ui_widget_set_size_request(VisUIWidget *w, int width, int height)
{
  if (!w) return -VISUAL_ERROR_NULL;
  w->width = width;
  w->height = height;
  return VISUAL_OK;
}
API int visual_ui_widget_set_tooltip(VisUIWidget *w, const char *t)
{
  if (!w) return -VISUAL_ERROR_NULL;
  free((void *)w->tooltip);
  w->tooltip = ui_dup(t);
  return VISUAL_OK;
}
API const char *visual_ui_widget_get_tooltip(VisUIWidget *w) { return w ? w->tooltip : NULL; }
API VisUIWidget *visual_ui_widget_get_parent(VisUIWidget *w) { return w ? w->parent : NULL; }
API VisUIWidget *visual_ui_widget_get_top(VisUIWidget *w)
{
  while (w && w->parent) w = w->parent;
  return w;
}
API VisUIWidgetType visual_ui_widget_get_type(VisUIWidget *w) { return w ? w->type : VISUAL_WIDGET_TYPE_NULL; }

API int visual_ui_container_add(VisUIContainer *c, VisUIWidget *w)
{
  if (!c) return -VISUAL_ERROR_NULL;
  if (c->child) visual_object_unref(OBJ(c->child));
  c->child = w;
  if (w) ui_adopt(w, (VisUIWidget *)c);
  return VISUAL_OK;
}
API VisUIWidget *visual_ui_container_get_child(VisUIContainer *c) { return c ? c->child : NULL; }

API VisUIWidget *visual_ui_box_new(VisUIOrientType orient)
{
  UINEW(VisUIBox, VISUAL_WIDGET_TYPE_BOX, ui_box_dtor);
  w->orient = orient;
  visual_list_init(&w->childs, visual_object_collection_destroyer);
  return (VisUIWidget *)w;
}
API int visual_ui_box_pack(VisUIBox *b, VisUIWidget *w)
{
  if (!b || !w) return -VISUAL_ERROR_NULL;
  ui_adopt(w, (VisUIWidget *)b);
  return visual_list_add(&b->childs, w);
}
API VisList *visual_ui_box_get_childs(VisUIBox *b) { return b ? &b->childs : NULL; }
API VisUIOrientType visual_ui_box_get_orient(VisUIBox *b) { return b ? b->orient : VISUAL_ORIENT_TYPE_NONE; }

API VisUITableEntry *visual_ui_table_entry_new(VisUIWidget *w, int row, int col)
{
  VisUITableEntry *e = NEW0(VisUITableEntry);
  if (!e) return NULL;
  visual_object_initialize(OBJ(e), TRUE, ui_tentry_dtor);
  e->widget = w;
  e->row = row;
  e->col = col;
  return e;
}
API VisUIWidget *visual_ui_table_new(int rows, int cols)
{
  UINEW(VisUITable, VISUAL_WIDGET_TYPE_TABLE, ui_table_dtor);
  w->rows = rows;
  w->cols = cols;
  visual_list_init(&w->childs, visual_object_collection_destroyer);
  return (VisUIWidget *)w;
}
API int visual_ui_table_attach(VisUITable *t, VisUIWidget *w, int row, int col)
{
  VisUITableEntry *e;
  if (!t || !w) return -VISUAL_ERROR_NULL;
  e = visual_ui_table_entry_new(w, row, col);
  if (!e) return -VISUAL_ERROR_GENERAL;
  ui_adopt(w, (VisUIWidget *)t);
  return visual_list_add(&t->childs, e);
}
API VisList *visual_ui_table_get_childs(VisUITable *t) { return t ? &t->childs : NULL; }

API VisUIWidget *visual_ui_notebook_new(void)
{
  UINEW(VisUINotebook, VISUAL_WIDGET_TYPE_NOTEBOOK, ui_notebook_dtor);
  visual_list_init(&w->childs, visual_object_collection_destroyer);
  visual_list_init(&w->labels, visual_object_collection_destroyer);
  return (VisUIWidget *)w;
}
API int visual_ui_notebook_add(VisUINotebook *n, VisUIWidget *w, char *label)
{
  VisUIWidget *lab;
  if (!n || !w) return -VISUAL_ERROR_NULL;
  lab = visual_ui_label_new(label ? label : "", FALSE);
  if (!lab) return -VISUAL_ERROR_GENERAL;
  ui_adopt(w, (VisUIWidget *)n);
  visual_list_add(&n->labels, lab);
  return visual_list_add(&n->childs, w);
}
API VisList *visual_ui_notebook_get_childs(VisUINotebook *n) { return n ? &n->childs : NULL; }
API VisList *visual_ui_notebook_get_childlabels(VisUINotebook *n) { return n ? &n->labels : NULL; }

API VisUIWidget *visual_ui_frame_new(const char *name)
{
  UINEW(VisUIFrame, VISUAL_WIDGET_TYPE_FRAME, ui_frame_dtor);
  w->name = ui_dup(name);
  return (VisUIWidget *)w;
}
API VisUIWidget *visual_ui_label_new(const char *text, int bold)
{
  UINEW(VisUILabel, VISUAL_WIDGET_TYPE_LABEL, ui_label_dtor);
  w->text = ui_dup(text);
  w->bold = bold;
  return (VisUIWidget *)w;
}
API int visual_ui_label_set_text(VisUILabel *l, const char *t)
{
  if (!l) return -VISUAL_ERROR_NULL;
  free((void *)l->text);
  l->text = ui_dup(t);
  return VISUAL_OK;
}
API int visual_ui_label_set_bold(VisUILabel *l, int b) { if (!l) return -VISUAL_ERROR_NULL; l->bold = b; return VISUAL_OK; }
API const char *visual_ui_label_get_text(VisUILabel *l) { return l ? l->text : NULL; }
API VisUIWidget *visual_ui_image_new(VisVideo *v)
{
  UINEW(VisUIImage, VISUAL_WIDGET_TYPE_IMAGE, ui_image_dtor);
  w->image = v;
  return (VisUIWidget *)w;
}
API int visual_ui_image_set_video(VisUIImage *i, VisVideo *v)
{
  if (!i) return -VISUAL_ERROR_NULL;
  if (i->image && i->image != v) visual_object_unref(OBJ(i->image));
  i->image = v;
  return VISUAL_OK;
}
API VisVideo *visual_ui_image_get_video(VisUIImage *i) { return i ? i->image : NULL; }
API VisUIWidget *visual_ui_separator_new(VisUIOrientType o)
{
  UINEW(VisUISeparator, VISUAL_WIDGET_TYPE_SEPARATOR, ui_widget_dtor);
  w->orient = o;
  return (VisUIWidget *)w;
}
API VisUIOrientType visual_ui_separator_get_orient(VisUISeparator *s) { return s ? s->orient : VISUAL_ORIENT_TYPE_NONE; }

API int visual_ui_mutator_set_param(VisUIMutator *m, VisParamEntry *p)
{
  if (!m) return -VISUAL_ERROR_NULL;
  m->param = p;
  return VISUAL_OK;
}
API VisParamEntry *visual_ui_mutator_get_param(VisUIMutator *m) { return m ? m->param : NULL; }
API VisUIWidget *visual_ui_entry_new(void)
{
  UINEW(VisUIEntry, VISUAL_WIDGET_TYPE_ENTRY, ui_mutator_dtor);
  return (VisUIWidget *)w;
}
API int visual_ui_entry_set_length(VisUIEntry *e, int len) { if (!e) return -VISUAL_ERROR_NULL; e->length = len; return VISUAL_OK; }
API int visual_ui_range_set_min(VisUIRange *r, double v) { if (!r) return -VISUAL_ERROR_NULL; r->min = v; return VISUAL_OK; }
API int visual_ui_range_set_max(VisUIRange *r, double v) { if (!r) return -VISUAL_ERROR_NULL; r->max = v; return VISUAL_OK; }
API int visual_ui_range_set_step(VisUIRange *r, double v) { if (!r) return -VISUAL_ERROR_NULL; r->step = v; return VISUAL_OK; }
API int visual_ui_range_set_precision(VisUIRange *r, int v) { if (!r) return -VISUAL_ERROR_NULL; r->precision = v; return VISUAL_OK; }
API int visual_ui_range_set_properties(VisUIRange *r, double min, double max, double step, int prec)
{
  if (!r) return -VISUAL_ERROR_NULL;
  r->min = min;
  r->max = max;
  r->step = step;
  r->precision = prec;
  return VISUAL_OK;
}
API VisUIWidget *visual_ui_slider_new(int show)
{
  UINEW(VisUISlider, VISUAL_WIDGET_TYPE_SLIDER, ui_mutator_dtor);
  w->showvalue = show;
  return (VisUIWidget *)w;
}
API VisUIWidget *visual_ui_numeric_new(void)
{
  UINEW(VisUINumeric, VISUAL_WIDGET_TYPE_NUMERIC, ui_mutator_dtor);
  return (VisUIWidget *)w;
}
API VisUIWidget *visual_ui_color_new(void)
{
  UINEW(VisUIColor, VISUAL_WIDGET_TYPE_COLOR, ui_mutator_dtor);
  return (VisUIWidget *)w;
}
API VisUIWidget *visual_ui_colorbutton_new(void)
{
  UINEW(VisUIColorButton, VISUAL_WIDGET_TYPE_COLORBUTTON, ui_mutator_dtor);
  return (VisUIWidget *)w;
}
API VisUIWidget *visual_ui_colorpalette_new(void)
{
  UINEW(VisUIColorPalette, VISUAL_WIDGET_TYPE_COLORPALETTE, ui_table_dtor);
  visual_list_init(&w->table.childs, visual_object_collection_destroyer);
  return (VisUIWidget *)w;
}

API VisUIChoiceEntry *visual_ui_choice_entry_new(const char *name, VisParamEntry *value)
{
  VisUIChoiceEntry *e = NEW0(VisUIChoiceEntry);
  if (!e) return NULL;
  visual_object_initialize(OBJ(e), TRUE, ui_centry_dtor);
  e->name = ui_dup(name);
  e->value = value;
  return e;
}
static void ui_choice_init(VisUIChoice *c)
{
  visual_object_initialize(OBJ(&c->choices), FALSE, NULL);
  visual_list_init(&c->choices.choices, visual_object_collection_destroyer);
}
API int visual_ui_choice_add(VisUIChoice *c, const char *name, VisParamEntry *value)
{
  VisUIChoiceEntry *e;
  if (!c) return -VISUAL_ERROR_NULL;
  e = visual_ui_choice_entry_new(name, value);
  if (!e) return -VISUAL_ERROR_GENERAL;
  c->choices.count++;
  return visual_list_add(&c->choices.choices, e);
}
API int visual_ui_choice_add_many(VisUIChoice *c, VisParamEntry *params)
{
  int i;
  if (!c || !params) return -VISUAL_ERROR_NULL;
  for (i = 0; params[i].type != VISUAL_PARAM_ENTRY_TYPE_END; i++) {
    VisParamEntry *p = visual_param_entry_new(params[i].name);
    if (!p) return -VISUAL_ERROR_GENERAL;
    visual_param_entry_set_from_param(p, &params[i]);
    visual_ui_choice_add(c, params[i].name, p);
  }
  return VISUAL_OK;
}
API int visual_ui_choice_free_choices(VisUIChoice *c)
{
  if (!c) return -VISUAL_ERROR_NULL;
  visual_collection_destroy(VISUAL_COLLECTION(&c->choices.choices));
  c->choices.count = 0;
  return VISUAL_OK;
}
API int visual_ui_choice_set_active(VisUIChoice *c, int index)
{
  VisUIChoiceEntry *e;
  if (!c || !c->mutator.param) return -VISUAL_ERROR_NULL;
  e = visual_ui_choice_get_choice(c, index);
  if (!e || !e->value) return -VISUAL_ERROR_NULL;
  return visual_param_entry_set_from_param(c->mutator.param, e->value);
}
API int visual_ui_choice_get_active(VisUIChoice *c)
{
  VisListEntry *le = NULL;
  VisUIChoiceEntry *e;
  int i = 0;
  if (!c || !c->mutator.param) return -VISUAL_ERROR_NULL;
  while ((e = (VisUIChoiceEntry *)visual_list_next(&c->choices.choices, &le))) {
    if (e->value && visual_param_entry_compare(c->mutator.param, e->value)) return i;
    i++;
  }
  return -1;
}
API VisUIChoiceEntry *visual_ui_choice_get_choice(VisUIChoice *c, int index)
{
  VisListEntry *le = NULL;
  VisUIChoiceEntry *e;
  int i = 0;
  if (!c) return NULL;
  while ((e = (VisUIChoiceEntry *)visual_list_next(&c->choices.choices, &le)))
    if (i++ == index) return e;
  return NULL;
}
API VisUIChoiceList *visual_ui_choice_get_choices(VisUIChoice *c) { return c ? &c->choices : NULL; }
API VisUIWidget *visual_ui_popup_new(void)
{
  UINEW(VisUIPopup, VISUAL_WIDGET_TYPE_POPUP, ui_choice_dtor);
  ui_choice_init(&w->choice);
  return (VisUIWidget *)w;
}
API VisUIWidget *visual_ui_list_new(void)
{
  UINEW(VisUIList, VISUAL_WIDGET_TYPE_LIST, ui_choice_dtor);
  ui_choice_init(&w->choice);
  return (VisUIWidget *)w;
}
API VisUIWidget *visual_ui_radio_new(VisUIOrientType o)
{
  UINEW(VisUIRadio, VISUAL_WIDGET_TYPE_RADIO, ui_choice_dtor);
  ui_choice_init(&w->choice);
  w->orient = o;
  return (VisUIWidget *)w;
}
API VisUIWidget *visual_ui_checkbox_new(const char *name, int boolcheck)
{
  UINEW(VisUICheckbox, VISUAL_WIDGET_TYPE_CHECKBOX, ui_checkbox_dtor);
  ui_choice_init(&w->choice);
  w->name = ui_dup(name);
  {
    VisParamEntry *no = visual_param_entry_new((char *)"false"), *yes = visual_param_entry_new((char *)"true");
    if (no && yes) {
      visual_param_entry_set_integer(no, 0);
      visual_param_entry_set_integer(yes, 1);
      visual_ui_choice_add(&w->choice, "false", no);
      visual_ui_choice_add(&w->choice, "true", yes);
    }
  }
  (void)boolcheck;
  return (VisUIWidget *)w;
}

/* sizes (entry counts); these two exist in the original binary but not in its public headers */
API int visual_cache_get_size(VisCache *c) { return c && c->list ? c->list->count : -VISUAL_ERROR_CACHE_NULL; }
API int visual_hashlist_get_size(VisHashlist *h) { return h && h->list ? h->list->count : -VISUAL_ERROR_HASHLIST_NULL; }
