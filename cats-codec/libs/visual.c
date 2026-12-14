/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libvisual-0.4 compatible library (libvisual-0.4.so.0). The public structures come from the
 * libvisual-0.4 binary interface (header text rewritten in include/libvisual-0.4/libvisual/libvisual.h); this file is an
 * independent implementation of the commonly used core: VisObject, memory, log/error, lists,
 * buffers, colours/palettes, VisVideo, VisAudio (sample pool, analysis, spectrum), the plugin
 * registry (dlopen of third-party actor/input plugins plus built-in actors from cats_visual.h),
 * VisActor, VisTime/VisTimer and the random context. Not implemented (symbols are not exported):
 * VisBin, VisMorph, VisInput, VisUI, VisConfig, VisHashmap, depth/scale transforms, rotate/zoom.
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include <libvisual/libvisual.h>
#include <libvisual/lv_actor.h>
#include <libvisual/lv_error.h>
#include "cats_visual.h"
#include <math.h>

#define API __attribute__((visibility("default")))
#define LV_CALLOC(T) ((T *)calloc(1, sizeof(T)))

/* ------------------------------------------------------------------ object */
API int visual_object_initialize(VisObject *o, int allocated, VisObjectDtorFunc dtor)
{
  if (!o) return -VISUAL_ERROR_OBJECT_NULL;
  o->allocated = allocated;
  o->refcount = 1;
  o->dtor = dtor;
  o->priv = NULL;
  return VISUAL_OK;
}
API VisObject *visual_object_new(void)
{
  VisObject *o = LV_CALLOC(VisObject);
  if (o) visual_object_initialize(o, TRUE, NULL);
  return o;
}
API int visual_object_clear(VisObject *o)
{
  if (!o) return -VISUAL_ERROR_OBJECT_NULL;
  memset(o, 0, sizeof *o);
  return VISUAL_OK;
}
API int visual_object_destroy(VisObject *o)
{
  if (!o) return -VISUAL_ERROR_OBJECT_NULL;
  if (o->dtor && o->dtor(o) != VISUAL_OK) return -VISUAL_ERROR_OBJECT_DTOR_FAILED;
  return VISUAL_OK;
}
API int visual_object_free(VisObject *o)
{
  if (!o) return -VISUAL_ERROR_OBJECT_NULL;
  if (!o->allocated) return -VISUAL_ERROR_OBJECT_NOT_ALLOCATED;
  free(o);
  return VISUAL_OK;
}
API int visual_object_ref(VisObject *o)
{
  if (!o) return -VISUAL_ERROR_OBJECT_NULL;
  o->refcount++;
  return VISUAL_OK;
}
API int visual_object_unref(VisObject *o)
{
  if (!o) return -VISUAL_ERROR_OBJECT_NULL;
  o->refcount--;
  if (o->refcount > 0) return VISUAL_OK;
  visual_object_destroy(o);
  if (o->allocated) visual_object_free(o);
  return VISUAL_OK;
}
API int visual_object_set_dtor(VisObject *o, VisObjectDtorFunc d)
{
  if (!o) return -VISUAL_ERROR_OBJECT_NULL;
  o->dtor = d;
  return VISUAL_OK;
}
API int visual_object_set_allocated(VisObject *o, int a)
{
  if (!o) return -VISUAL_ERROR_OBJECT_NULL;
  o->allocated = a;
  return VISUAL_OK;
}
API int visual_object_set_refcount(VisObject *o, int r)
{
  if (!o) return -VISUAL_ERROR_OBJECT_NULL;
  o->refcount = r;
  return VISUAL_OK;
}
API int visual_object_set_private(VisObject *o, void *p)
{
  if (!o) return -VISUAL_ERROR_OBJECT_NULL;
  o->priv = p;
  return VISUAL_OK;
}
API void *visual_object_get_private(VisObject *o) { return o ? o->priv : NULL; }
API int visual_object_collection_destroyer(void *data) { return visual_object_unref(VISUAL_OBJECT(data)); }

/* ------------------------------------------------------------------ memory */
static void *lv_memcpy(void *d, const void *s, visual_size_t n) { return memcpy(d, s, n); }
static void *lv_memset8(void *d, int c, visual_size_t n) { return memset(d, c, n); }
static void *lv_memset16(void *d, int c, visual_size_t n)
{
  uint16_t *p = (uint16_t *)d;
  while (n--) *p++ = (uint16_t)c;
  return d;
}
static void *lv_memset32(void *d, int c, visual_size_t n)
{
  uint32_t *p = (uint32_t *)d;
  while (n--) *p++ = (uint32_t)c;
  return d;
}
API VisMemCopyFunc visual_mem_copy = lv_memcpy;
API VisMemSet8Func visual_mem_set = lv_memset8;
API VisMemSet16Func visual_mem_set16 = lv_memset16;
API VisMemSet32Func visual_mem_set32 = lv_memset32;
API int visual_mem_initialize(void) { return VISUAL_OK; }
API void *visual_mem_malloc(visual_size_t n) { return malloc(n ? n : 1); }
API void *visual_mem_malloc0(visual_size_t n) { return calloc(1, n ? n : 1); }
API void *visual_mem_realloc(void *p, visual_size_t n) { return realloc(p, n); }
API int visual_mem_free(void *p)
{
  if (!p) return -VISUAL_ERROR_MEM_NULL;
  free(p);
  return VISUAL_OK;
}

/* ------------------------------------------------------------------ log / error */
API char *__lv_progname = "libvisual";
static VisLogVerboseness lv_verbose = VISUAL_LOG_VERBOSENESS_MEDIUM;
static VisLogMessageHandlerFunc lv_h[5];
static void *lv_hp[5];
API void visual_log_set_verboseness(VisLogVerboseness v) { lv_verbose = v; }
API VisLogVerboseness visual_log_get_verboseness(void) { return lv_verbose; }
API void visual_log_set_info_handler(VisLogMessageHandlerFunc h, void *p) { lv_h[VISUAL_LOG_INFO] = h; lv_hp[VISUAL_LOG_INFO] = p; }
API void visual_log_set_warning_handler(VisLogMessageHandlerFunc h, void *p) { lv_h[VISUAL_LOG_WARNING] = h; lv_hp[VISUAL_LOG_WARNING] = p; }
API void visual_log_set_critical_handler(VisLogMessageHandlerFunc h, void *p) { lv_h[VISUAL_LOG_CRITICAL] = h; lv_hp[VISUAL_LOG_CRITICAL] = p; }
API void visual_log_set_error_handler(VisLogMessageHandlerFunc h, void *p) { lv_h[VISUAL_LOG_ERROR] = h; lv_hp[VISUAL_LOG_ERROR] = p; }
API void visual_log_set_all_messages_handler(VisLogMessageHandlerFunc h, void *p)
{
  int i;
  for (i = 0; i < 5; i++) {
    lv_h[i] = h;
    lv_hp[i] = p;
  }
}
static VisErrorHandlerFunc lv_errh;
static void *lv_errp;
API int visual_error_raise(void)
{
  if (lv_errh) return lv_errh(lv_errp);
  return VISUAL_OK;
}
API int visual_error_set_handler(VisErrorHandlerFunc h, void *p)
{
  lv_errh = h;
  lv_errp = p;
  return VISUAL_OK;
}
API const char *visual_error_to_string(int err)
{
  if (err < 0) err = -err;
  if (err == VISUAL_OK) return "No error";
  if (err >= VISUAL_ERROR_LIST_END) return "Unknown error";
  return "libvisual error";
}
API void _lv_log(VisLogSeverity sev, const char *file, int line, const char *func, const char *fmt, ...)
{
  static const char *names[5] = {"DEBUG", "INFO", "WARNING", "CRITICAL", "ERROR"};
  char msg[1024];
  va_list va;
  va_start(va, fmt);
  vsnprintf(msg, sizeof msg, fmt, va);
  va_end(va);
  if (sev < 0 || sev > VISUAL_LOG_ERROR) return;
  if (lv_h[sev]) lv_h[sev](msg, func ? func : "", lv_hp[sev]);
  else {
    int show = sev == VISUAL_LOG_DEBUG ? lv_verbose >= VISUAL_LOG_VERBOSENESS_HIGH : (sev == VISUAL_LOG_INFO || sev == VISUAL_LOG_WARNING) ? lv_verbose >= VISUAL_LOG_VERBOSENESS_MEDIUM : lv_verbose >= VISUAL_LOG_VERBOSENESS_LOW;
    if (show) fprintf(stderr, "libvisual %s: %s: %s [%s:%d]\n", names[sev], __lv_progname, msg, file ? file : "", line);
  }
  if (sev == VISUAL_LOG_ERROR) visual_error_raise();
}

/* ------------------------------------------------------------------ time */
API int visual_time_init(VisTime *t)
{
  if (!t) return -VISUAL_ERROR_TIME_NULL;
  visual_object_initialize(VISUAL_OBJECT(t), FALSE, NULL);
  t->tv_sec = t->tv_usec = 0;
  return VISUAL_OK;
}
API VisTime *visual_time_new(void)
{
  VisTime *t = LV_CALLOC(VisTime);
  if (t) {
    visual_time_init(t);
    visual_object_set_allocated(VISUAL_OBJECT(t), TRUE);
  }
  return t;
}
API int visual_time_get(VisTime *t)
{
  struct timeval tv;
  if (!t) return -VISUAL_ERROR_TIME_NULL;
  gettimeofday(&tv, NULL);
  t->tv_sec = tv.tv_sec;
  t->tv_usec = tv.tv_usec;
  return VISUAL_OK;
}
API int visual_time_set(VisTime *t, long s, long u)
{
  if (!t) return -VISUAL_ERROR_TIME_NULL;
  t->tv_sec = s;
  t->tv_usec = u;
  return VISUAL_OK;
}
API int visual_time_copy(VisTime *d, VisTime *s)
{
  if (!d || !s) return -VISUAL_ERROR_TIME_NULL;
  d->tv_sec = s->tv_sec;
  d->tv_usec = s->tv_usec;
  return VISUAL_OK;
}
API int visual_time_difference(VisTime *dest, VisTime *a, VisTime *b)
{
  if (!dest || !a || !b) return -VISUAL_ERROR_TIME_NULL;
  dest->tv_sec = b->tv_sec - a->tv_sec;
  dest->tv_usec = b->tv_usec - a->tv_usec;
  if (dest->tv_usec < 0) {
    dest->tv_sec--;
    dest->tv_usec += 1000000;
  }
  return VISUAL_OK;
}
API int visual_time_past(VisTime *t, VisTime *past)
{
  VisTime now;
  if (!t || !past) return FALSE;
  visual_time_init(&now);
  visual_time_get(&now);
  if (now.tv_sec > t->tv_sec + past->tv_sec) return TRUE;
  if (now.tv_sec == t->tv_sec + past->tv_sec && now.tv_usec >= t->tv_usec + past->tv_usec) return TRUE;
  return FALSE;
}
API int visual_time_usleep(unsigned long us)
{
  usleep((useconds_t)us);
  return VISUAL_OK;
}
API int visual_timer_init(VisTimer *t)
{
  if (!t) return -VISUAL_ERROR_TIMER_NULL;
  visual_object_initialize(VISUAL_OBJECT(t), FALSE, NULL);
  visual_time_init(&t->start);
  visual_time_init(&t->stop);
  t->active = FALSE;
  return VISUAL_OK;
}
API VisTimer *visual_timer_new(void)
{
  VisTimer *t = LV_CALLOC(VisTimer);
  if (t) {
    visual_timer_init(t);
    visual_object_set_allocated(VISUAL_OBJECT(t), TRUE);
  }
  return t;
}
API int visual_timer_reset(VisTimer *t)
{
  if (!t) return -VISUAL_ERROR_TIMER_NULL;
  visual_time_init(&t->start);
  visual_time_init(&t->stop);
  t->active = FALSE;
  return VISUAL_OK;
}
API int visual_timer_is_active(VisTimer *t) { return t ? t->active : FALSE; }
API int visual_timer_start(VisTimer *t)
{
  if (!t) return -VISUAL_ERROR_TIMER_NULL;
  visual_time_get(&t->start);
  t->active = TRUE;
  return VISUAL_OK;
}
API int visual_timer_stop(VisTimer *t)
{
  if (!t) return -VISUAL_ERROR_TIMER_NULL;
  visual_time_get(&t->stop);
  t->active = FALSE;
  return VISUAL_OK;
}
API int visual_timer_continue(VisTimer *t)
{
  VisTime now, d;
  if (!t) return -VISUAL_ERROR_TIMER_NULL;
  if (t->active) return VISUAL_OK;
  visual_time_init(&now);
  visual_time_init(&d);
  visual_time_get(&now);
  visual_time_difference(&d, &t->stop, &now);
  t->start.tv_sec += d.tv_sec;
  t->start.tv_usec += d.tv_usec;
  if (t->start.tv_usec >= 1000000) {
    t->start.tv_sec++;
    t->start.tv_usec -= 1000000;
  }
  t->active = TRUE;
  return VISUAL_OK;
}
API int visual_timer_elapsed(VisTimer *t, VisTime *out)
{
  VisTime now;
  if (!t || !out) return -VISUAL_ERROR_TIMER_NULL;
  visual_time_init(&now);
  if (t->active) visual_time_get(&now);
  else visual_time_copy(&now, &t->stop);
  return visual_time_difference(out, &t->start, &now);
}
API int visual_timer_elapsed_msecs(VisTimer *t)
{
  VisTime e;
  visual_time_init(&e);
  visual_timer_elapsed(t, &e);
  return (int)(e.tv_sec * 1000 + e.tv_usec / 1000);
}
API int visual_timer_elapsed_usecs(VisTimer *t)
{
  VisTime e;
  visual_time_init(&e);
  visual_timer_elapsed(t, &e);
  return (int)(e.tv_sec * 1000000 + e.tv_usec);
}
API int visual_timer_has_passed(VisTimer *t, VisTime *lim)
{
  VisTime e;
  visual_time_init(&e);
  visual_timer_elapsed(t, &e);
  return e.tv_sec > lim->tv_sec || (e.tv_sec == lim->tv_sec && e.tv_usec >= lim->tv_usec);
}
API int visual_timer_has_passed_by_values(VisTimer *t, long s, long u)
{
  VisTime l;
  visual_time_init(&l);
  visual_time_set(&l, s, u);
  return visual_timer_has_passed(t, &l);
}

/* ------------------------------------------------------------------ collection / list */
API int visual_collection_set_destroyer(VisCollection *c, VisCollectionDestroyerFunc f) { if (!c) return -VISUAL_ERROR_COLLECTION_NULL; c->destroyer = f; return VISUAL_OK; }
API VisCollectionDestroyerFunc visual_collection_get_destroyer(VisCollection *c) { return c ? c->destroyer : NULL; }
API int visual_collection_set_destroy_func(VisCollection *c, VisCollectionDestroyFunc f) { if (!c) return -VISUAL_ERROR_COLLECTION_NULL; c->destroyfunc = f; return VISUAL_OK; }
API VisCollectionDestroyFunc visual_collection_get_destroy_func(VisCollection *c) { return c ? c->destroyfunc : NULL; }
API int visual_collection_set_size_func(VisCollection *c, VisCollectionSizeFunc f) { if (!c) return -VISUAL_ERROR_COLLECTION_NULL; c->sizefunc = f; return VISUAL_OK; }
API VisCollectionSizeFunc visual_collection_get_size_func(VisCollection *c) { return c ? c->sizefunc : NULL; }
API int visual_collection_set_iter_func(VisCollection *c, VisCollectionIterFunc f) { if (!c) return -VISUAL_ERROR_COLLECTION_NULL; c->iterfunc = f; return VISUAL_OK; }
API VisCollectionIterFunc visual_collection_get_iter_func(VisCollection *c) { return c ? c->iterfunc : NULL; }
API int visual_collection_dtor(VisObject *o) { return visual_collection_destroy(VISUAL_COLLECTION(o)); }
API int visual_collection_destroy(VisCollection *c)
{
  if (!c) return -VISUAL_ERROR_COLLECTION_NULL;
  if (c->destroyfunc) return c->destroyfunc(c);
  return VISUAL_OK;
}
API int visual_collection_size(VisCollection *c)
{
  if (!c) return -VISUAL_ERROR_COLLECTION_NULL;
  return c->sizefunc ? c->sizefunc(c) : 0;
}
API VisCollectionIter *visual_collection_get_iter(VisCollection *c)
{
  if (!c || !c->iterfunc) return NULL;
  return c->iterfunc(c);
}
API int visual_collection_iter_init(VisCollectionIter *it, VisCollectionIterAssignFunc a, VisCollectionIterNextFunc n, VisCollectionIterHasMoreFunc h, VisCollectionIterGetDataFunc g, VisCollection *c, VisObject *ctx)
{
  if (!it) return -VISUAL_ERROR_COLLECTION_ITER_NULL;
  visual_object_initialize(VISUAL_OBJECT(it), FALSE, NULL);
  it->assignfunc = a;
  it->nextfunc = n;
  it->hasmorefunc = h;
  it->getdatafunc = g;
  it->collection = c;
  it->context = ctx;
  return VISUAL_OK;
}
static int lv_iter_dtor(VisObject *o)
{
  VisCollectionIter *it = (VisCollectionIter *)o;
  if (it->context) visual_object_unref(it->context);
  return VISUAL_OK;
}
API VisCollectionIter *visual_collection_iter_new(VisCollectionIterAssignFunc a, VisCollectionIterNextFunc n, VisCollectionIterHasMoreFunc h, VisCollectionIterGetDataFunc g, VisCollection *c, VisObject *ctx)
{
  VisCollectionIter *it = LV_CALLOC(VisCollectionIter);
  if (!it) return NULL;
  visual_collection_iter_init(it, a, n, h, g, c, ctx);
  visual_object_set_allocated(VISUAL_OBJECT(it), TRUE);
  visual_object_set_dtor(VISUAL_OBJECT(it), lv_iter_dtor);
  return it;
}
API void visual_collection_iter_assign(VisCollectionIter *it, int index) { if (it && it->assignfunc) it->assignfunc(it, it->collection, it->context, index); }
API void visual_collection_iter_next(VisCollectionIter *it) { if (it && it->nextfunc) it->nextfunc(it, it->collection, it->context); }
API int visual_collection_iter_has_more(VisCollectionIter *it) { return it && it->hasmorefunc ? it->hasmorefunc(it, it->collection, it->context) : FALSE; }
API void *visual_collection_iter_get_data(VisCollectionIter *it) { return it && it->getdatafunc ? it->getdatafunc(it, it->collection, it->context) : NULL; }

API void *visual_list_next(VisList *list, VisListEntry **le)
{
  if (!list || !le) return NULL;
  *le = *le == NULL ? list->head : (*le)->next;
  return *le ? (*le)->data : NULL;
}
API void *visual_list_prev(VisList *list, VisListEntry **le)
{
  if (!list || !le) return NULL;
  *le = *le == NULL ? list->tail : (*le)->prev;
  return *le ? (*le)->data : NULL;
}
API void *visual_list_get(VisList *list, int index)
{
  VisListEntry *le = NULL;
  int i = 0;
  void *d;
  if (!list || index < 0) return NULL;
  while ((d = visual_list_next(list, &le))) {
    if (i++ == index) return d;
  }
  return NULL;
}
API int visual_list_count(VisList *list) { return list ? list->count : -VISUAL_ERROR_LIST_NULL; }
static int lv_list_size(VisCollection *c) { return ((VisList *)c)->count; }
API int visual_list_chain_at_begin(VisList *l, VisListEntry *e)
{
  if (!l || !e) return -VISUAL_ERROR_LIST_NULL;
  e->prev = NULL;
  e->next = l->head;
  if (l->head) l->head->prev = e;
  else l->tail = e;
  l->head = e;
  l->count++;
  return VISUAL_OK;
}
API int visual_list_chain(VisList *l, VisListEntry *e)
{
  if (!l || !e) return -VISUAL_ERROR_LIST_NULL;
  e->next = NULL;
  e->prev = l->tail;
  if (l->tail) l->tail->next = e;
  else l->head = e;
  l->tail = e;
  l->count++;
  return VISUAL_OK;
}
API int visual_list_add_at_begin(VisList *l, void *data)
{
  VisListEntry *e = LV_CALLOC(VisListEntry);
  if (!l || !e) return -VISUAL_ERROR_LIST_NULL;
  e->data = data;
  return visual_list_chain_at_begin(l, e);
}
API int visual_list_add(VisList *l, void *data)
{
  VisListEntry *e = LV_CALLOC(VisListEntry);
  if (!l || !e) return -VISUAL_ERROR_LIST_NULL;
  e->data = data;
  return visual_list_chain(l, e);
}
API int visual_list_unchain(VisList *l, VisListEntry *e)
{
  if (!l || !e) return -VISUAL_ERROR_LIST_NULL;
  if (e->prev) e->prev->next = e->next;
  else l->head = e->next;
  if (e->next) e->next->prev = e->prev;
  else l->tail = e->prev;
  e->prev = e->next = NULL;
  l->count--;
  return VISUAL_OK;
}
API int visual_list_insert(VisList *l, VisListEntry **le, void *data)
{
  VisListEntry *e, *cur;
  if (!l || !le) return -VISUAL_ERROR_LIST_NULL;
  if (!*le) return visual_list_add(l, data);
  e = LV_CALLOC(VisListEntry);
  if (!e) return -VISUAL_ERROR_LIST_NULL;
  cur = *le;
  e->data = data;
  e->prev = cur;
  e->next = cur->next;
  if (cur->next) cur->next->prev = e;
  else l->tail = e;
  cur->next = e;
  l->count++;
  *le = e;
  return VISUAL_OK;
}
API int visual_list_delete(VisList *l, VisListEntry **le)
{
  VisListEntry *e, *prev;
  if (!l || !le || !*le) return -VISUAL_ERROR_LIST_ENTRY_NULL;
  e = *le;
  prev = e->prev;
  visual_list_unchain(l, e);
  if (l->collection.destroyer && e->data) l->collection.destroyer(e->data);
  free(e);
  *le = prev;
  return VISUAL_OK;
}
API int visual_list_destroy(VisList *l, VisListEntry **le)
{
  return visual_list_delete(l, le);
}
static int lv_list_dtor(VisCollection *c)
{
  VisList *l = (VisList *)c;
  VisListEntry *e = l->head;
  while (e) {
    VisListEntry *n = e->next;
    if (l->collection.destroyer && e->data) l->collection.destroyer(e->data);
    free(e);
    e = n;
  }
  l->head = l->tail = NULL;
  l->count = 0;
  return VISUAL_OK;
}
struct lv_list_ctx {
  VisObject object;
  VisListEntry *cur;
};
static void lv_li_assign(VisCollectionIter *it, VisCollection *c, VisObject *ctx, int index)
{
  struct lv_list_ctx *x = (struct lv_list_ctx *)ctx;
  VisListEntry *e = ((VisList *)c)->head;
  (void)it;
  while (e && index-- > 0) e = e->next;
  x->cur = e;
}
static void lv_li_next(VisCollectionIter *it, VisCollection *c, VisObject *ctx)
{
  struct lv_list_ctx *x = (struct lv_list_ctx *)ctx;
  (void)it;
  (void)c;
  if (x->cur) x->cur = x->cur->next;
}
static int lv_li_more(VisCollectionIter *it, VisCollection *c, VisObject *ctx)
{
  (void)it;
  (void)c;
  return ((struct lv_list_ctx *)ctx)->cur != NULL;
}
static void *lv_li_data(VisCollectionIter *it, VisCollection *c, VisObject *ctx)
{
  struct lv_list_ctx *x = (struct lv_list_ctx *)ctx;
  (void)it;
  (void)c;
  return x->cur ? x->cur->data : NULL;
}
static VisCollectionIter *lv_list_iter(VisCollection *c)
{
  struct lv_list_ctx *x = LV_CALLOC(struct lv_list_ctx);
  if (!x) return NULL;
  visual_object_initialize(&x->object, TRUE, NULL);
  x->cur = ((VisList *)c)->head;
  return visual_collection_iter_new(lv_li_assign, lv_li_next, lv_li_more, lv_li_data, c, &x->object);
}
API int visual_list_init(VisList *l, VisCollectionDestroyerFunc destroyer)
{
  if (!l) return -VISUAL_ERROR_LIST_NULL;
  memset(l, 0, sizeof *l);
  visual_object_initialize(VISUAL_OBJECT(l), FALSE, visual_collection_dtor);
  visual_collection_set_destroyer(VISUAL_COLLECTION(l), destroyer);
  visual_collection_set_destroy_func(VISUAL_COLLECTION(l), lv_list_dtor);
  visual_collection_set_size_func(VISUAL_COLLECTION(l), lv_list_size);
  visual_collection_set_iter_func(VISUAL_COLLECTION(l), lv_list_iter);
  return VISUAL_OK;
}
API VisList *visual_list_new(VisCollectionDestroyerFunc destroyer)
{
  VisList *l = LV_CALLOC(VisList);
  if (!l) return NULL;
  visual_list_init(l, destroyer);
  visual_object_set_allocated(VISUAL_OBJECT(l), TRUE);
  return l;
}

/* ------------------------------------------------------------------ buffer */
static int lv_buffer_dtor(VisObject *o) { return visual_buffer_destroy_content((VisBuffer *)o); }
API int visual_buffer_init(VisBuffer *b, void *data, visual_size_t size, VisBufferDestroyerFunc d)
{
  if (!b) return -VISUAL_ERROR_BUFFER_NULL;
  visual_object_initialize(VISUAL_OBJECT(b), FALSE, lv_buffer_dtor);
  b->allocated = FALSE;
  b->destroyer = d;
  b->data = data;
  b->datasize = size;
  return VISUAL_OK;
}
API VisBuffer *visual_buffer_new(void)
{
  VisBuffer *b = LV_CALLOC(VisBuffer);
  if (!b) return NULL;
  visual_buffer_init(b, NULL, 0, NULL);
  visual_object_set_allocated(VISUAL_OBJECT(b), TRUE);
  return b;
}
API VisBuffer *visual_buffer_new_with_buffer(void *data, visual_size_t size, VisBufferDestroyerFunc d)
{
  VisBuffer *b = visual_buffer_new();
  if (b) visual_buffer_init(b, data, size, d), visual_object_set_allocated(VISUAL_OBJECT(b), TRUE);
  return b;
}
API int visual_buffer_init_allocate(VisBuffer *b, visual_size_t size, VisBufferDestroyerFunc d)
{
  if (!b) return -VISUAL_ERROR_BUFFER_NULL;
  visual_buffer_init(b, NULL, size, d ? d : visual_buffer_destroyer_free);
  b->data = calloc(1, size ? size : 1);
  b->allocated = TRUE;
  return b->data ? VISUAL_OK : -VISUAL_ERROR_GENERAL;
}
API VisBuffer *visual_buffer_new_allocate(visual_size_t size, VisBufferDestroyerFunc d)
{
  VisBuffer *b = LV_CALLOC(VisBuffer);
  if (!b) return NULL;
  visual_buffer_init_allocate(b, size, d);
  visual_object_set_allocated(VISUAL_OBJECT(b), TRUE);
  return b;
}
API void visual_buffer_destroyer_free(VisBuffer *b)
{
  if (b) {
    free(b->data);
    b->data = NULL;
  }
}
API int visual_buffer_destroy_content(VisBuffer *b)
{
  if (!b) return -VISUAL_ERROR_BUFFER_NULL;
  if (b->destroyer) b->destroyer(b);
  b->data = NULL;
  return VISUAL_OK;
}
API int visual_buffer_set_destroyer(VisBuffer *b, VisBufferDestroyerFunc d) { if (!b) return -VISUAL_ERROR_BUFFER_NULL; b->destroyer = d; return VISUAL_OK; }
API VisBufferDestroyerFunc visual_buffer_get_destroyer(VisBuffer *b) { return b ? b->destroyer : NULL; }
API int visual_buffer_set_data_pair(VisBuffer *b, void *data, visual_size_t size) { if (!b) return -VISUAL_ERROR_BUFFER_NULL; b->data = data; b->datasize = size; return VISUAL_OK; }
API int visual_buffer_set_size(VisBuffer *b, visual_size_t size) { if (!b) return -VISUAL_ERROR_BUFFER_NULL; b->datasize = size; return VISUAL_OK; }
API int visual_buffer_set_data(VisBuffer *b, void *data) { if (!b) return -VISUAL_ERROR_BUFFER_NULL; b->data = data; return VISUAL_OK; }
API int visual_buffer_allocate_data(VisBuffer *b)
{
  if (!b) return -VISUAL_ERROR_BUFFER_NULL;
  b->data = calloc(1, b->datasize ? b->datasize : 1);
  b->allocated = TRUE;
  if (!b->destroyer) b->destroyer = visual_buffer_destroyer_free;
  return b->data ? VISUAL_OK : -VISUAL_ERROR_GENERAL;
}
API void *visual_buffer_get_data(VisBuffer *b) { return b ? b->data : NULL; }
API void *visual_buffer_get_data_offset(VisBuffer *b, int off) { return b && b->data ? (uint8_t *)b->data + off : NULL; }
API int visual_buffer_get_size(VisBuffer *b) { return b ? (int)b->datasize : -VISUAL_ERROR_BUFFER_NULL; }
API int visual_buffer_get_allocated(VisBuffer *b) { return b ? b->allocated : -VISUAL_ERROR_BUFFER_NULL; }
API int visual_buffer_clone(VisBuffer *d, VisBuffer *s)
{
  if (!d || !s) return -VISUAL_ERROR_BUFFER_NULL;
  visual_buffer_destroy_content(d);
  visual_buffer_init_allocate(d, s->datasize, NULL);
  if (s->data) memcpy(d->data, s->data, s->datasize);
  return VISUAL_OK;
}
API VisBuffer *visual_buffer_clone_new(VisBuffer *s)
{
  VisBuffer *b = visual_buffer_new();
  if (b) visual_buffer_clone(b, s);
  return b;
}
API int visual_buffer_copy_data_to(VisBuffer *s, void *dest) { if (!s || !dest) return -VISUAL_ERROR_BUFFER_NULL; memcpy(dest, s->data, s->datasize); return VISUAL_OK; }
API int visual_buffer_put_data(VisBuffer *d, void *data, visual_size_t size, int off)
{
  if (!d) return -VISUAL_ERROR_BUFFER_NULL;
  if (off < 0 || (visual_size_t)off + size > d->datasize) return -VISUAL_ERROR_BUFFER_OUT_OF_BOUNDS;
  memcpy((uint8_t *)d->data + off, data, size);
  return VISUAL_OK;
}
API int visual_buffer_put(VisBuffer *d, VisBuffer *s, int off) { if (!s) return -VISUAL_ERROR_BUFFER_NULL; return visual_buffer_put_data(d, s->data, s->datasize, off); }
API int visual_buffer_put_data_atomic(VisBuffer *d, void *data, visual_size_t size, int off) { return visual_buffer_put_data(d, data, size, off); }
API int visual_buffer_put_atomic(VisBuffer *d, VisBuffer *s, int off) { return visual_buffer_put(d, s, off); }
API int visual_buffer_append_data(VisBuffer *d, void *data, visual_size_t size)
{
  void *n;
  if (!d) return -VISUAL_ERROR_BUFFER_NULL;
  n = realloc(d->data, d->datasize + size ? d->datasize + size : 1);
  if (!n) return -VISUAL_ERROR_GENERAL;
  memcpy((uint8_t *)n + d->datasize, data, size);
  d->data = n;
  d->datasize += size;
  d->allocated = TRUE;
  if (!d->destroyer) d->destroyer = visual_buffer_destroyer_free;
  return VISUAL_OK;
}
API int visual_buffer_append(VisBuffer *d, VisBuffer *s) { if (!s) return -VISUAL_ERROR_BUFFER_NULL; return visual_buffer_append_data(d, s->data, s->datasize); }
API int visual_buffer_fill(VisBuffer *b, char v) { if (!b) return -VISUAL_ERROR_BUFFER_NULL; memset(b->data, v, b->datasize); return VISUAL_OK; }
API int visual_buffer_fill_with_pattern(VisBuffer *b, void *pat, visual_size_t n)
{
  visual_size_t i;
  if (!b || !pat || !n) return -VISUAL_ERROR_BUFFER_NULL;
  for (i = 0; i < b->datasize; i++) ((uint8_t *)b->data)[i] = ((uint8_t *)pat)[i % n];
  return VISUAL_OK;
}

/* ------------------------------------------------------------------ colour / palette */
API int visual_color_set(VisColor *c, uint8_t r, uint8_t g, uint8_t b)
{
  if (!c) return -VISUAL_ERROR_COLOR_NULL;
  c->r = r;
  c->g = g;
  c->b = b;
  return VISUAL_OK;
}
API VisColor *visual_color_new(void)
{
  VisColor *c = LV_CALLOC(VisColor);
  if (c) visual_object_initialize(VISUAL_OBJECT(c), TRUE, NULL);
  return c;
}
API int visual_color_compare(VisColor *a, VisColor *b) { return a && b && a->r == b->r && a->g == b->g && a->b == b->b; }
API int visual_color_copy(VisColor *d, VisColor *s)
{
  if (!d || !s) return -VISUAL_ERROR_COLOR_NULL;
  d->r = s->r;
  d->g = s->g;
  d->b = s->b;
  return VISUAL_OK;
}
API int visual_color_from_uint32(VisColor *c, uint32_t rgb) { return visual_color_set(c, (uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb); }
API int visual_color_from_uint16(VisColor *c, uint16_t rgb) { return visual_color_set(c, (uint8_t)((rgb >> 11) << 3), (uint8_t)(((rgb >> 5) & 63) << 2), (uint8_t)((rgb & 31) << 3)); }
API uint32_t visual_color_to_uint32(VisColor *c) { return c ? ((uint32_t)c->r << 16) | ((uint32_t)c->g << 8) | c->b : 0; }
API uint16_t visual_color_to_uint16(VisColor *c) { return c ? (uint16_t)(((c->r >> 3) << 11) | ((c->g >> 2) << 5) | (c->b >> 3)) : 0; }
API int visual_color_from_hsv(VisColor *c, float h, float s, float v)
{
  uint32_t p = cats_visual__hsv(h / 360.0f, s, v);
  return visual_color_from_uint32(c, p);
}
API int visual_color_to_hsv(VisColor *c, float *h, float *s, float *v)
{
  float r, g, b, mx, mn, d;
  if (!c) return -VISUAL_ERROR_COLOR_NULL;
  r = c->r / 255.0f;
  g = c->g / 255.0f;
  b = c->b / 255.0f;
  mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
  mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
  d = mx - mn;
  *v = mx;
  *s = mx > 0 ? d / mx : 0;
  if (d == 0) *h = 0;
  else if (mx == r) *h = 60 * fmodf((g - b) / d, 6);
  else if (mx == g) *h = 60 * ((b - r) / d + 2);
  else *h = 60 * ((r - g) / d + 4);
  if (*h < 0) *h += 360;
  return VISUAL_OK;
}
static VisColor lv_black, lv_white = {{0}, 255, 255, 255, 0};
API VisColor *visual_color_black(void) { return &lv_black; }
API VisColor *visual_color_white(void) { return &lv_white; }

static int lv_palette_dtor(VisObject *o) { return visual_palette_free_colors((VisPalette *)o); }
API int visual_palette_init(VisPalette *p)
{
  if (!p) return -VISUAL_ERROR_PALETTE_NULL;
  visual_object_initialize(VISUAL_OBJECT(p), FALSE, lv_palette_dtor);
  p->ncolors = 0;
  p->colors = NULL;
  return VISUAL_OK;
}
API int visual_palette_allocate_colors(VisPalette *p, int n)
{
  if (!p || n < 0) return -VISUAL_ERROR_PALETTE_NULL;
  free(p->colors);
  p->colors = (VisColor *)calloc((size_t)(n ? n : 1), sizeof(VisColor));
  p->ncolors = n;
  return p->colors ? VISUAL_OK : -VISUAL_ERROR_GENERAL;
}
API int visual_palette_free_colors(VisPalette *p)
{
  if (!p) return -VISUAL_ERROR_PALETTE_NULL;
  free(p->colors);
  p->colors = NULL;
  p->ncolors = 0;
  return VISUAL_OK;
}
API VisPalette *visual_palette_new(int n)
{
  VisPalette *p = LV_CALLOC(VisPalette);
  if (!p) return NULL;
  visual_palette_init(p);
  visual_object_set_allocated(VISUAL_OBJECT(p), TRUE);
  visual_palette_allocate_colors(p, n);
  return p;
}
API int visual_palette_copy(VisPalette *d, VisPalette *s)
{
  int i;
  if (!d || !s) return -VISUAL_ERROR_PALETTE_NULL;
  if (d->ncolors != s->ncolors) return -VISUAL_ERROR_PALETTE_SIZE;
  for (i = 0; i < s->ncolors; i++) visual_color_copy(&d->colors[i], &s->colors[i]);
  return VISUAL_OK;
}
API int visual_palette_blend(VisPalette *d, VisPalette *a, VisPalette *b, float rate)
{
  int i;
  if (!d || !a || !b) return -VISUAL_ERROR_PALETTE_NULL;
  if (d->ncolors != a->ncolors || a->ncolors != b->ncolors) return -VISUAL_ERROR_PALETTE_SIZE;
  for (i = 0; i < d->ncolors; i++) {
    d->colors[i].r = (uint8_t)(a->colors[i].r * (1 - rate) + b->colors[i].r * rate);
    d->colors[i].g = (uint8_t)(a->colors[i].g * (1 - rate) + b->colors[i].g * rate);
    d->colors[i].b = (uint8_t)(a->colors[i].b * (1 - rate) + b->colors[i].b * rate);
  }
  return VISUAL_OK;
}
API int visual_palette_find_color(VisPalette *p, VisColor *c)
{
  int i;
  if (!p || !c) return -VISUAL_ERROR_PALETTE_NULL;
  for (i = 0; i < p->ncolors; i++)
    if (visual_color_compare(&p->colors[i], c)) return i;
  return -1;
}

/* ------------------------------------------------------------------ video */
API int visual_video_depth_is_sane(VisVideoDepth d) { return d == VISUAL_VIDEO_DEPTH_8BIT || d == VISUAL_VIDEO_DEPTH_16BIT || d == VISUAL_VIDEO_DEPTH_24BIT || d == VISUAL_VIDEO_DEPTH_32BIT || d == VISUAL_VIDEO_DEPTH_GL; }
API int visual_video_depth_value_from_enum(VisVideoDepth d)
{
  switch (d) {
  case VISUAL_VIDEO_DEPTH_8BIT: return 8;
  case VISUAL_VIDEO_DEPTH_16BIT: return 16;
  case VISUAL_VIDEO_DEPTH_24BIT: return 24;
  case VISUAL_VIDEO_DEPTH_32BIT: return 32;
  default: return -VISUAL_ERROR_VIDEO_INVALID_DEPTH;
  }
}
API VisVideoDepth visual_video_depth_enum_from_value(int v)
{
  switch (v) {
  case 8: return VISUAL_VIDEO_DEPTH_8BIT;
  case 16: return VISUAL_VIDEO_DEPTH_16BIT;
  case 24: return VISUAL_VIDEO_DEPTH_24BIT;
  case 32: return VISUAL_VIDEO_DEPTH_32BIT;
  default: return VISUAL_VIDEO_DEPTH_ERROR;
  }
}
API int visual_video_bpp_from_depth(VisVideoDepth d)
{
  switch (d) {
  case VISUAL_VIDEO_DEPTH_8BIT: return 1;
  case VISUAL_VIDEO_DEPTH_16BIT: return 2;
  case VISUAL_VIDEO_DEPTH_24BIT: return 3;
  case VISUAL_VIDEO_DEPTH_32BIT: return 4;
  default: return -VISUAL_ERROR_VIDEO_INVALID_DEPTH;
  }
}
API int visual_video_depth_is_supported(int flag, VisVideoDepth d) { return (flag & d) ? TRUE : FALSE; }
API VisVideoDepth visual_video_depth_get_lowest(int flag)
{
  int d;
  for (d = 1; d < VISUAL_VIDEO_DEPTH_ENDLIST; d <<= 1)
    if (flag & d) return (VisVideoDepth)d;
  return VISUAL_VIDEO_DEPTH_NONE;
}
API VisVideoDepth visual_video_depth_get_highest(int flag)
{
  int d, best = VISUAL_VIDEO_DEPTH_NONE;
  for (d = 1; d < VISUAL_VIDEO_DEPTH_ENDLIST; d <<= 1)
    if (flag & d) best = d;
  return (VisVideoDepth)best;
}
API VisVideoDepth visual_video_depth_get_highest_nogl(int flag) { return visual_video_depth_get_highest(flag & ~VISUAL_VIDEO_DEPTH_GL); }
API VisVideoDepth visual_video_depth_get_next(int flag, VisVideoDepth cur)
{
  int d;
  if (cur == VISUAL_VIDEO_DEPTH_NONE) return visual_video_depth_get_lowest(flag);
  for (d = (int)cur << 1; d < VISUAL_VIDEO_DEPTH_ENDLIST; d <<= 1)
    if (flag & d) return (VisVideoDepth)d;
  return cur;
}
API VisVideoDepth visual_video_depth_get_prev(int flag, VisVideoDepth cur)
{
  int d;
  for (d = (int)cur >> 1; d > 0; d >>= 1)
    if (flag & d) return (VisVideoDepth)d;
  return cur;
}
static int lv_video_dtor(VisObject *o)
{
  VisVideo *v = (VisVideo *)o;
  if (v->buffer) {
    visual_object_unref(VISUAL_OBJECT(v->buffer));
    v->buffer = NULL;
  }
  free(v->pixel_rows);
  v->pixel_rows = NULL;
  return VISUAL_OK;
}
API int visual_video_init(VisVideo *v)
{
  if (!v) return -VISUAL_ERROR_VIDEO_NULL;
  memset(v, 0, sizeof *v);
  visual_object_initialize(VISUAL_OBJECT(v), FALSE, lv_video_dtor);
  v->buffer = visual_buffer_new();
  v->density = 255;
  return VISUAL_OK;
}
API VisVideo *visual_video_new(void)
{
  VisVideo *v = LV_CALLOC(VisVideo);
  if (!v) return NULL;
  visual_video_init(v);
  visual_object_set_allocated(VISUAL_OBJECT(v), TRUE);
  return v;
}
API int visual_video_set_palette(VisVideo *v, VisPalette *p) { if (!v) return -VISUAL_ERROR_VIDEO_NULL; v->pal = p; return VISUAL_OK; }
API int visual_video_get_size(VisVideo *v) { return v ? v->height * v->pitch : -VISUAL_ERROR_VIDEO_NULL; }
API void *visual_video_get_pixels(VisVideo *v) { return v && v->buffer ? v->buffer->data : NULL; }
API VisBuffer *visual_video_get_buffer(VisVideo *v) { return v ? v->buffer : NULL; }
API int visual_video_have_allocated_buffer(VisVideo *v) { return v && v->buffer ? v->buffer->allocated : FALSE; }
API int visual_video_free_buffer(VisVideo *v)
{
  if (!v) return -VISUAL_ERROR_VIDEO_NULL;
  if (!v->buffer || !v->buffer->allocated) return -VISUAL_ERROR_VIDEO_NO_ALLOCATED;
  visual_buffer_destroy_content(v->buffer);
  v->buffer->allocated = FALSE;
  free(v->pixel_rows);
  v->pixel_rows = NULL;
  return VISUAL_OK;
}
static void lv_video_rows(VisVideo *v)
{
  int y;
  free(v->pixel_rows);
  v->pixel_rows = NULL;
  if (!v->buffer || !v->buffer->data || v->height <= 0) return;
  v->pixel_rows = (void **)malloc((size_t)v->height * sizeof(void *));
  if (!v->pixel_rows) return;
  for (y = 0; y < v->height; y++) v->pixel_rows[y] = (uint8_t *)v->buffer->data + (size_t)y * (size_t)v->pitch;
}
API int visual_video_allocate_buffer(VisVideo *v)
{
  if (!v) return -VISUAL_ERROR_VIDEO_NULL;
  if (v->buffer && v->buffer->allocated) visual_video_free_buffer(v);
  if (visual_video_get_size(v) <= 0) return VISUAL_OK;
  visual_buffer_set_size(v->buffer, (visual_size_t)visual_video_get_size(v));
  if (visual_buffer_allocate_data(v->buffer)) return -VISUAL_ERROR_GENERAL;
  lv_video_rows(v);
  return VISUAL_OK;
}
API int visual_video_set_buffer(VisVideo *v, void *data)
{
  if (!v) return -VISUAL_ERROR_VIDEO_NULL;
  if (v->buffer && v->buffer->allocated) return -VISUAL_ERROR_VIDEO_HAS_ALLOCATED;
  visual_buffer_set_data(v->buffer, data);
  visual_buffer_set_size(v->buffer, (visual_size_t)(v->height > 0 ? v->height * v->pitch : 0));
  lv_video_rows(v);
  return VISUAL_OK;
}
API int visual_video_set_dimension(VisVideo *v, int w, int h)
{
  if (!v) return -VISUAL_ERROR_VIDEO_NULL;
  v->width = w;
  v->height = h;
  if (v->bpp > 0) v->pitch = v->width * v->bpp;
  if (v->buffer) visual_buffer_set_size(v->buffer, (visual_size_t)(h * v->pitch));
  lv_video_rows(v);
  return VISUAL_OK;
}
API int visual_video_set_pitch(VisVideo *v, int pitch)
{
  if (!v) return -VISUAL_ERROR_VIDEO_NULL;
  v->pitch = pitch;
  if (v->buffer) visual_buffer_set_size(v->buffer, (visual_size_t)(v->height * pitch));
  lv_video_rows(v);
  return VISUAL_OK;
}
API int visual_video_set_depth(VisVideo *v, VisVideoDepth d)
{
  if (!v) return -VISUAL_ERROR_VIDEO_NULL;
  if (!visual_video_depth_is_sane(d)) return -VISUAL_ERROR_VIDEO_INVALID_DEPTH;
  v->depth = d;
  v->bpp = d == VISUAL_VIDEO_DEPTH_GL ? 0 : visual_video_bpp_from_depth(d);
  v->pitch = v->width * v->bpp;
  if (v->buffer) visual_buffer_set_size(v->buffer, (visual_size_t)(v->height * v->pitch));
  lv_video_rows(v);
  return VISUAL_OK;
}
API int visual_video_set_attributes(VisVideo *v, int w, int h, int pitch, VisVideoDepth d)
{
  if (!v) return -VISUAL_ERROR_VIDEO_NULL;
  visual_video_set_depth(v, d);
  visual_video_set_dimension(v, w, h);
  return visual_video_set_pitch(v, pitch);
}
API VisVideo *visual_video_new_with_buffer(int w, int h, VisVideoDepth d)
{
  VisVideo *v = visual_video_new();
  if (!v) return NULL;
  visual_video_set_depth(v, d);
  visual_video_set_dimension(v, w, h);
  if (visual_video_allocate_buffer(v)) {
    visual_object_unref(VISUAL_OBJECT(v));
    return NULL;
  }
  return v;
}
API int visual_video_clone(VisVideo *d, VisVideo *s)
{
  if (!d || !s) return -VISUAL_ERROR_VIDEO_NULL;
  d->depth = s->depth;
  d->width = s->width;
  d->height = s->height;
  d->bpp = s->bpp;
  d->pitch = s->pitch;
  d->colorkey = s->colorkey;
  d->density = s->density;
  d->compositetype = s->compositetype;
  d->compfunc = s->compfunc;
  d->pal = s->pal;
  return VISUAL_OK;
}
API int visual_video_compare(VisVideo *a, VisVideo *b) { return a && b && a->depth == b->depth && a->width == b->width && a->height == b->height && a->pitch == b->pitch; }
API int visual_video_compare_ignore_pitch(VisVideo *a, VisVideo *b) { return a && b && a->depth == b->depth && a->width == b->width && a->height == b->height; }
API int visual_video_get_boundary(VisVideo *v, VisRectangle *r)
{
  if (!v || !r) return -VISUAL_ERROR_VIDEO_NULL;
  r->x = r->y = 0;
  r->width = v->width;
  r->height = v->height;
  return VISUAL_OK;
}
API int visual_video_composite_set_type(VisVideo *v, VisVideoCompositeType t) { if (!v) return -VISUAL_ERROR_VIDEO_NULL; v->compositetype = t; return VISUAL_OK; }
API int visual_video_composite_set_colorkey(VisVideo *v, VisColor *c) { if (!v || !c) return -VISUAL_ERROR_VIDEO_NULL; v->colorkey = *c; return VISUAL_OK; }
API int visual_video_composite_set_surface(VisVideo *v, uint8_t a) { if (!v) return -VISUAL_ERROR_VIDEO_NULL; v->density = a; return VISUAL_OK; }
API int visual_video_composite_set_function(VisVideo *v, VisVideoCustomCompositeFunc f) { if (!v) return -VISUAL_ERROR_VIDEO_NULL; v->compfunc = f; return VISUAL_OK; }
API int visual_video_fill_color(VisVideo *v, VisColor *c)
{
  int x, y;
  uint8_t *p;
  if (!v || !c) return -VISUAL_ERROR_VIDEO_NULL;
  p = (uint8_t *)visual_video_get_pixels(v);
  if (!p) return -VISUAL_ERROR_VIDEO_PIXELS_NULL;
  for (y = 0; y < v->height; y++) {
    uint8_t *row = p + (size_t)y * (size_t)v->pitch;
    for (x = 0; x < v->width; x++) {
      if (v->bpp == 1) row[x] = c->b;
      else if (v->bpp == 2) ((uint16_t *)row)[x] = visual_color_to_uint16(c);
      else {
        row[x * v->bpp] = c->b;
        row[x * v->bpp + 1] = c->g;
        row[x * v->bpp + 2] = c->r;
        if (v->bpp == 4) row[x * v->bpp + 3] = 255;
      }
    }
  }
  return VISUAL_OK;
}
API int visual_video_blit_overlay(VisVideo *dest, VisVideo *src, int x0, int y0, int alpha)
{
  int y, w, h;
  (void)alpha;
  if (!dest || !src) return -VISUAL_ERROR_VIDEO_NULL;
  if (dest->depth != src->depth) return -VISUAL_ERROR_VIDEO_NOT_INDENTICAL;
  if (!visual_video_get_pixels(dest) || !visual_video_get_pixels(src)) return -VISUAL_ERROR_VIDEO_PIXELS_NULL;
  w = src->width;
  h = src->height;
  if (x0 < 0 || y0 < 0 || x0 + w > dest->width || y0 + h > dest->height) {
    if (x0 >= dest->width || y0 >= dest->height) return -VISUAL_ERROR_VIDEO_OUT_OF_BOUNDS;
    if (x0 + w > dest->width) w = dest->width - x0;
    if (y0 + h > dest->height) h = dest->height - y0;
    if (x0 < 0 || y0 < 0) return -VISUAL_ERROR_VIDEO_OUT_OF_BOUNDS;
  }
  for (y = 0; y < h; y++)
    memcpy((uint8_t *)visual_video_get_pixels(dest) + (size_t)(y0 + y) * dest->pitch + (size_t)x0 * dest->bpp, (uint8_t *)visual_video_get_pixels(src) + (size_t)y * src->pitch, (size_t)w * src->bpp);
  return VISUAL_OK;
}
API int visual_video_color_bgr_to_rgb(VisVideo *dest, VisVideo *src)
{
  int x, y;
  if (!dest || !src) return -VISUAL_ERROR_VIDEO_NULL;
  if (!visual_video_compare_ignore_pitch(dest, src) || src->bpp < 3) return -VISUAL_ERROR_VIDEO_NOT_INDENTICAL;
  for (y = 0; y < src->height; y++) {
    const uint8_t *s = (uint8_t *)visual_video_get_pixels(src) + (size_t)y * src->pitch;
    uint8_t *d = (uint8_t *)visual_video_get_pixels(dest) + (size_t)y * dest->pitch;
    for (x = 0; x < src->width; x++) {
      uint8_t b = s[x * src->bpp], g = s[x * src->bpp + 1], r = s[x * src->bpp + 2];
      d[x * dest->bpp] = r;
      d[x * dest->bpp + 1] = g;
      d[x * dest->bpp + 2] = b;
      if (dest->bpp == 4) d[x * dest->bpp + 3] = src->bpp == 4 ? s[x * 4 + 3] : 255;
    }
  }
  return VISUAL_OK;
}

/* ------------------------------------------------------------------ audio */
#define LV_PCM_KEEP 4096
typedef struct {
  float v[LV_PCM_KEEP];
  int n; /* number of valid samples (newest last) */
} lv_pcm;
static int lv_audio_dtor(VisObject *o)
{
  VisAudio *a = (VisAudio *)o;
  if (a->samplepool) visual_object_unref(VISUAL_OBJECT(a->samplepool));
  a->samplepool = NULL;
  return VISUAL_OK;
}
static int lv_pool_dtor(VisObject *o)
{
  VisAudioSamplePool *p = (VisAudioSamplePool *)o;
  if (p->channels) visual_object_unref(VISUAL_OBJECT(p->channels));
  p->channels = NULL;
  return VISUAL_OK;
}
static int lv_channel_dtor(VisObject *o)
{
  VisAudioSamplePoolChannel *c = (VisAudioSamplePoolChannel *)o;
  free(c->samples); /* private lv_pcm, see samplepool_channel_init */
  c->samples = NULL;
  free(c->channelid);
  c->channelid = NULL;
  return VISUAL_OK;
}
API int visual_audio_samplepool_init(VisAudioSamplePool *p)
{
  if (!p) return -VISUAL_ERROR_AUDIO_SAMPLEPOOL_NULL;
  visual_object_initialize(VISUAL_OBJECT(p), FALSE, lv_pool_dtor);
  p->channels = visual_list_new(visual_object_collection_destroyer);
  return VISUAL_OK;
}
API VisAudioSamplePool *visual_audio_samplepool_new(void)
{
  VisAudioSamplePool *p = LV_CALLOC(VisAudioSamplePool);
  if (!p) return NULL;
  visual_audio_samplepool_init(p);
  visual_object_set_allocated(VISUAL_OBJECT(p), TRUE);
  return p;
}
API int visual_audio_samplepool_channel_init(VisAudioSamplePoolChannel *c, char *id)
{
  if (!c) return -VISUAL_ERROR_AUDIO_SAMPLEPOOL_CHANNEL_NULL;
  visual_object_initialize(VISUAL_OBJECT(c), FALSE, lv_channel_dtor);
  c->samples = (VisRingBuffer *)calloc(1, sizeof(lv_pcm)); /* repurposed: holds the newest samples as floats */
  c->channelid = id ? strdup(id) : NULL;
  c->factor = 1.0f;
  visual_time_init(&c->samples_timeout);
  return VISUAL_OK;
}
API VisAudioSamplePoolChannel *visual_audio_samplepool_channel_new(char *id)
{
  VisAudioSamplePoolChannel *c = LV_CALLOC(VisAudioSamplePoolChannel);
  if (!c) return NULL;
  visual_audio_samplepool_channel_init(c, id);
  visual_object_set_allocated(VISUAL_OBJECT(c), TRUE);
  return c;
}
API int visual_audio_samplepool_add_channel(VisAudioSamplePool *p, VisAudioSamplePoolChannel *c)
{
  if (!p) return -VISUAL_ERROR_AUDIO_SAMPLEPOOL_NULL;
  if (!c) return -VISUAL_ERROR_AUDIO_SAMPLEPOOL_CHANNEL_NULL;
  return visual_list_add(p->channels, c);
}
API VisAudioSamplePoolChannel *visual_audio_samplepool_get_channel(VisAudioSamplePool *p, char *id)
{
  VisListEntry *le = NULL;
  VisAudioSamplePoolChannel *c;
  if (!p || !id) return NULL;
  while ((c = (VisAudioSamplePoolChannel *)visual_list_next(p->channels, &le)))
    if (c->channelid && !strcmp(c->channelid, id)) return c;
  return NULL;
}
API int visual_audio_samplepool_flush_old(VisAudioSamplePool *p) { return p ? VISUAL_OK : -VISUAL_ERROR_AUDIO_SAMPLEPOOL_NULL; }
API int visual_audio_samplepool_channel_flush_old(VisAudioSamplePoolChannel *c) { return c ? VISUAL_OK : -VISUAL_ERROR_AUDIO_SAMPLEPOOL_CHANNEL_NULL; }
API int visual_audio_sample_format_get_size(VisAudioSampleFormatType f)
{
  switch (f) {
  case VISUAL_AUDIO_SAMPLE_FORMAT_U8: case VISUAL_AUDIO_SAMPLE_FORMAT_S8: return 1;
  case VISUAL_AUDIO_SAMPLE_FORMAT_U16: case VISUAL_AUDIO_SAMPLE_FORMAT_S16: return 2;
  case VISUAL_AUDIO_SAMPLE_FORMAT_U32: case VISUAL_AUDIO_SAMPLE_FORMAT_S32: case VISUAL_AUDIO_SAMPLE_FORMAT_FLOAT: return 4;
  default: return -VISUAL_ERROR_GENERAL;
  }
}
API int visual_audio_sample_format_is_signed(VisAudioSampleFormatType f) { return f == VISUAL_AUDIO_SAMPLE_FORMAT_S8 || f == VISUAL_AUDIO_SAMPLE_FORMAT_S16 || f == VISUAL_AUDIO_SAMPLE_FORMAT_S32 || f == VISUAL_AUDIO_SAMPLE_FORMAT_FLOAT; }
API int visual_audio_sample_rate_get_length(VisAudioSampleRateType r)
{
  static const int v[] = {0, 8000, 11250, 22500, 32000, 44100, 48000, 96000};
  return (int)r >= 0 && (int)r < 8 ? v[r] : -VISUAL_ERROR_GENERAL;
}
static float lv_sample_to_float(const uint8_t *p, VisAudioSampleFormatType f)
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
static void lv_pcm_push(VisAudioSamplePoolChannel *c, const float *x, int n, int stride)
{
  lv_pcm *p = (lv_pcm *)c->samples;
  int i;
  if (n > LV_PCM_KEEP) {
    x += (size_t)(n - LV_PCM_KEEP) * stride;
    n = LV_PCM_KEEP;
  }
  if (p->n + n > LV_PCM_KEEP) {
    int drop = p->n + n - LV_PCM_KEEP;
    memmove(p->v, p->v + drop, (size_t)(p->n - drop) * sizeof(float));
    p->n -= drop;
  }
  for (i = 0; i < n; i++) p->v[p->n + i] = x[(size_t)i * stride];
  p->n += n;
}
static VisAudioSamplePoolChannel *lv_get_or_add(VisAudioSamplePool *pool, char *id)
{
  VisAudioSamplePoolChannel *c = visual_audio_samplepool_get_channel(pool, id);
  if (!c) {
    c = visual_audio_samplepool_channel_new(id);
    if (c) visual_audio_samplepool_add_channel(pool, c);
  }
  return c;
}
API int visual_audio_samplepool_input_channel(VisAudioSamplePool *pool, VisBuffer *buf, VisAudioSampleRateType rate, VisAudioSampleFormatType fmt, char *id)
{
  VisAudioSamplePoolChannel *c;
  int sz, n, i;
  float *tmp;
  (void)rate;
  if (!pool) return -VISUAL_ERROR_AUDIO_SAMPLEPOOL_NULL;
  if (!buf) return -VISUAL_ERROR_BUFFER_NULL;
  sz = visual_audio_sample_format_get_size(fmt);
  if (sz <= 0) return -VISUAL_ERROR_GENERAL;
  c = lv_get_or_add(pool, id);
  if (!c) return -VISUAL_ERROR_AUDIO_SAMPLEPOOL_CHANNEL_NULL;
  n = (int)(buf->datasize / (visual_size_t)sz);
  tmp = (float *)malloc((size_t)(n ? n : 1) * sizeof(float));
  if (!tmp) return -VISUAL_ERROR_GENERAL;
  for (i = 0; i < n; i++) tmp[i] = lv_sample_to_float((uint8_t *)buf->data + (size_t)i * sz, fmt);
  lv_pcm_push(c, tmp, n, 1);
  free(tmp);
  return VISUAL_OK;
}
/* hidden helper for visual_ext.c: feed one channel with samples of the given format */
int lv_channel_input(VisAudioSamplePoolChannel *c, VisBuffer *buf, VisAudioSampleFormatType fmt)
{
  int sz = visual_audio_sample_format_get_size(fmt), n, i;
  float *tmp;
  if (!c || !buf || sz <= 0) return -VISUAL_ERROR_GENERAL;
  n = (int)(buf->datasize / (visual_size_t)sz);
  tmp = (float *)malloc((size_t)(n ? n : 1) * sizeof(float));
  if (!tmp) return -VISUAL_ERROR_GENERAL;
  for (i = 0; i < n; i++) tmp[i] = lv_sample_to_float((uint8_t *)buf->data + (size_t)i * sz, fmt);
  lv_pcm_push(c, tmp, n, 1);
  free(tmp);
  return VISUAL_OK;
}
API int visual_audio_samplepool_input(VisAudioSamplePool *pool, VisBuffer *buf, VisAudioSampleRateType rate, VisAudioSampleFormatType fmt, VisAudioSampleChannelType ch)
{
  int sz, n, i;
  float *tmp, *l, *r;
  VisAudioSamplePoolChannel *cl, *cr;
  (void)rate;
  if (!pool) return -VISUAL_ERROR_AUDIO_SAMPLEPOOL_NULL;
  if (!buf) return -VISUAL_ERROR_BUFFER_NULL;
  sz = visual_audio_sample_format_get_size(fmt);
  if (sz <= 0) return -VISUAL_ERROR_GENERAL;
  if (ch != VISUAL_AUDIO_SAMPLE_CHANNEL_STEREO) return visual_audio_samplepool_input_channel(pool, buf, rate, fmt, VISUAL_AUDIO_CHANNEL_LEFT);
  n = (int)(buf->datasize / (visual_size_t)sz) / 2;
  tmp = (float *)malloc((size_t)(n ? n : 1) * 2 * sizeof(float));
  if (!tmp) return -VISUAL_ERROR_GENERAL;
  l = tmp;
  r = tmp + n;
  for (i = 0; i < n; i++) {
    l[i] = lv_sample_to_float((uint8_t *)buf->data + (size_t)(2 * i) * sz, fmt);
    r[i] = lv_sample_to_float((uint8_t *)buf->data + (size_t)(2 * i + 1) * sz, fmt);
  }
  cl = lv_get_or_add(pool, VISUAL_AUDIO_CHANNEL_LEFT);
  cr = lv_get_or_add(pool, VISUAL_AUDIO_CHANNEL_RIGHT);
  if (cl) lv_pcm_push(cl, l, n, 1);
  if (cr) lv_pcm_push(cr, r, n, 1);
  free(tmp);
  return VISUAL_OK;
}
API int visual_audio_init(VisAudio *a)
{
  if (!a) return -VISUAL_ERROR_AUDIO_NULL;
  memset(a, 0, sizeof *a);
  visual_object_initialize(VISUAL_OBJECT(a), FALSE, lv_audio_dtor);
  a->samplepool = visual_audio_samplepool_new();
  return VISUAL_OK;
}
API VisAudio *visual_audio_new(void)
{
  VisAudio *a = LV_CALLOC(VisAudio);
  if (!a) return NULL;
  visual_audio_init(a);
  visual_object_set_allocated(VISUAL_OBJECT(a), TRUE);
  return a;
}
static void lv_latest(VisAudioSamplePoolChannel *c, float *out, int n)
{
  const lv_pcm *p = c ? (const lv_pcm *)c->samples : NULL;
  int i;
  for (i = 0; i < n; i++) {
    int idx = p ? p->n - n + i : -1;
    out[i] = idx >= 0 ? p->v[idx] : 0.0f;
  }
}
API int visual_audio_analyze(VisAudio *a)
{
  float l[512], r[512];
  VisAudioSamplePoolChannel *cl, *cr;
  int i;
  double e = 0;
  if (!a) return -VISUAL_ERROR_AUDIO_NULL;
  cl = visual_audio_samplepool_get_channel(a->samplepool, VISUAL_AUDIO_CHANNEL_LEFT);
  cr = visual_audio_samplepool_get_channel(a->samplepool, VISUAL_AUDIO_CHANNEL_RIGHT);
  lv_latest(cl, l, 512);
  lv_latest(cr ? cr : cl, r, 512);
  for (i = 0; i < 512; i++) {
    float x = l[i] * 32767.0f, y = r[i] * 32767.0f;
    a->plugpcm[0][i] = (short)(x > 32767 ? 32767 : x < -32768 ? -32768 : x);
    a->plugpcm[1][i] = (short)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
    e += (double)fabsf(l[i]) + (double)fabsf(r[i]);
  }
  a->energy = (int)(e * 256 / 1024);
  return VISUAL_OK;
}
API int visual_audio_get_sample(VisAudio *a, VisBuffer *buf, char *id)
{
  VisAudioSamplePoolChannel *c;
  int n, i;
  float *out;
  if (!a || !buf) return -VISUAL_ERROR_AUDIO_NULL;
  c = visual_audio_samplepool_get_channel(a->samplepool, id);
  if (!c) return -VISUAL_ERROR_AUDIO_SAMPLEPOOL_CHANNEL_NULL;
  n = (int)(buf->datasize / sizeof(float));
  out = (float *)buf->data;
  if (!out) return -VISUAL_ERROR_BUFFER_NULL;
  lv_latest(c, out, n);
  (void)i;
  return VISUAL_OK;
}
API int visual_audio_get_spectrum_for_sample(VisBuffer *buffer, VisBuffer *sample, int normalised)
{
  int n, bins, i;
  float *re, *im, *out;
  if (!buffer || !sample) return -VISUAL_ERROR_BUFFER_NULL;
  n = (int)(sample->datasize / sizeof(float));
  bins = (int)(buffer->datasize / sizeof(float));
  if (n < 2 || (n & (n - 1)) || bins < 1) return -VISUAL_ERROR_GENERAL;
  re = (float *)malloc((size_t)n * sizeof(float));
  im = (float *)calloc((size_t)n, sizeof(float));
  if (!re || !im) {
    free(re);
    free(im);
    return -VISUAL_ERROR_GENERAL;
  }
  for (i = 0; i < n; i++) re[i] = ((float *)sample->data)[i] * (0.5f - 0.5f * cosf(6.2831853f * (float)i / (float)(n - 1)));
  cats_visual__fft(re, im, (unsigned)n);
  out = (float *)buffer->data;
  for (i = 0; i < bins; i++) {
    int k = i < n / 2 ? i : n / 2 - 1;
    out[i] = sqrtf(re[k] * re[k] + im[k] * im[k]) * (2.0f / (float)n);
  }
  free(re);
  free(im);
  if (normalised) visual_audio_normalise_spectrum(buffer);
  return VISUAL_OK;
}
API int visual_audio_get_spectrum_for_sample_multiplied(VisBuffer *buffer, VisBuffer *sample, int normalised, float mul)
{
  int i, bins = (int)(buffer->datasize / sizeof(float));
  int rc = visual_audio_get_spectrum_for_sample(buffer, sample, normalised);
  for (i = 0; i < bins && !rc; i++) ((float *)buffer->data)[i] *= mul;
  return rc;
}
API int visual_audio_normalise_spectrum(VisBuffer *buffer)
{
  int i, n;
  float mx = 0, *f;
  if (!buffer) return -VISUAL_ERROR_BUFFER_NULL;
  f = (float *)buffer->data;
  n = (int)(buffer->datasize / sizeof(float));
  for (i = 0; i < n; i++)
    if (f[i] > mx) mx = f[i];
  if (mx > 0)
    for (i = 0; i < n; i++) f[i] /= mx;
  return VISUAL_OK;
}
API int visual_audio_get_spectrum(VisAudio *a, VisBuffer *buffer, int samplelen, char *id, int normalised)
{
  VisBuffer *s = visual_buffer_new_allocate((visual_size_t)samplelen * sizeof(float), NULL);
  int rc;
  if (!s) return -VISUAL_ERROR_GENERAL;
  rc = visual_audio_get_sample(a, s, id);
  if (!rc) rc = visual_audio_get_spectrum_for_sample(buffer, s, normalised);
  visual_object_unref(VISUAL_OBJECT(s));
  return rc;
}
API int visual_audio_get_spectrum_multiplied(VisAudio *a, VisBuffer *buffer, int samplelen, char *id, int normalised, float mul)
{
  int i, bins = (int)(buffer->datasize / sizeof(float));
  int rc = visual_audio_get_spectrum(a, buffer, samplelen, id, normalised);
  for (i = 0; i < bins && !rc; i++) ((float *)buffer->data)[i] *= mul;
  return rc;
}

/* ------------------------------------------------------------------ random */
API int visual_random_context_init(VisRandomContext *r, uint32_t seed)
{
  if (!r) return -VISUAL_ERROR_RANDOM_CONTEXT_NULL;
  visual_object_initialize(VISUAL_OBJECT(r), FALSE, NULL);
  r->seed = seed;
  r->seed_state = seed;
  return VISUAL_OK;
}
API uint32_t visual_random_context_int(VisRandomContext *r)
{
  r->seed_state = r->seed_state * 1664525u + 1013904223u;
  return r->seed_state;
}
API float visual_random_context_float(VisRandomContext *r) { return (float)(visual_random_context_int(r) >> 8) / 16777216.0f; }
API uint32_t visual_random_context_int_range(VisRandomContext *r, int min, int max) { return (uint32_t)min + (uint32_t)(visual_random_context_float(r) * (float)(max - min + 1)); }
API uint32_t visual_random_context_get_seed(VisRandomContext *r) { return r ? r->seed : 0; }
API uint32_t visual_random_context_get_seed_state(VisRandomContext *r) { return r ? r->seed_state : 0; }
API VisRandomContext *visual_random_context_new(uint32_t seed)
{
  VisRandomContext *r = LV_CALLOC(VisRandomContext);
  if (r) {
    visual_random_context_init(r, seed);
    visual_object_set_allocated(VISUAL_OBJECT(r), TRUE);
  }
  return r;
}
API int visual_random_context_set_seed(VisRandomContext *r, uint32_t seed)
{
  if (!r) return -VISUAL_ERROR_RANDOM_CONTEXT_NULL;
  r->seed = seed;
  r->seed_state = seed;
  return VISUAL_OK;
}

/* ------------------------------------------------------------------ misc containers used by plugins */
static int lv_songinfo_dtor(VisObject *o)
{
  VisSongInfo *s = (VisSongInfo *)o;
  visual_songinfo_free_strings(s);
  if (s->cover) visual_object_unref(VISUAL_OBJECT(s->cover));
  s->cover = NULL;
  return VISUAL_OK;
}
API int visual_songinfo_init(VisSongInfo *s, VisSongInfoType type)
{
  if (!s) return -VISUAL_ERROR_SONGINFO_NULL;
  memset(s, 0, sizeof *s);
  visual_object_initialize(VISUAL_OBJECT(s), FALSE, lv_songinfo_dtor);
  s->type = type;
  visual_timer_init(&s->timer);
  return VISUAL_OK;
}
API VisSongInfo *visual_songinfo_new(VisSongInfoType type)
{
  VisSongInfo *s = LV_CALLOC(VisSongInfo);
  if (s) {
    visual_songinfo_init(s, type);
    visual_object_set_allocated(VISUAL_OBJECT(s), TRUE);
  }
  return s;
}
static int lv_params_dtor(VisObject *o)
{
  VisParamContainer *c = (VisParamContainer *)o;
  return visual_collection_destroy(VISUAL_COLLECTION(&c->entries));
}
API VisParamContainer *visual_param_container_new(void)
{
  VisParamContainer *c = LV_CALLOC(VisParamContainer);
  if (!c) return NULL;
  visual_object_initialize(VISUAL_OBJECT(c), TRUE, lv_params_dtor);
  visual_list_init(&c->entries, visual_object_collection_destroyer);
  return c;
}
API int visual_event_queue_init(VisEventQueue *q)
{
  if (!q) return -VISUAL_ERROR_EVENT_QUEUE_NULL;
  memset(q, 0, sizeof *q);
  visual_object_initialize(VISUAL_OBJECT(q), FALSE, NULL);
  visual_list_init(&q->events, visual_object_collection_destroyer);
  return VISUAL_OK;
}
API VisEventQueue *visual_event_queue_new(void)
{
  VisEventQueue *q = LV_CALLOC(VisEventQueue);
  if (q) {
    visual_event_queue_init(q);
    visual_object_set_allocated(VISUAL_OBJECT(q), TRUE);
  }
  return q;
}

/* ------------------------------------------------------------------ plugin registry */
static VisList *lv_registry;
static int lv_initialized;
void lv_ext_register(VisList *registry);
void lv_ext_quit(void);
static char **lv_extra_paths;
static int lv_n_extra;

static int lv_info_dtor(VisObject *o)
{
  VisPluginInfo *i = (VisPluginInfo *)o;
  free(i->type);
  free(i->plugname);
  free(i->name);
  free(i->author);
  free(i->version);
  free(i->about);
  free(i->help);
  free(i->license);
  i->type = i->plugname = i->name = i->author = i->version = i->about = i->help = i->license = NULL;
  return VISUAL_OK;
}
API VisPluginInfo *visual_plugin_info_new(void)
{
  VisPluginInfo *i = LV_CALLOC(VisPluginInfo);
  if (i) visual_object_initialize(VISUAL_OBJECT(i), TRUE, lv_info_dtor);
  return i;
}
static char *lv_dup(const char *s) { return s ? strdup(s) : NULL; }
API int visual_plugin_info_copy(VisPluginInfo *d, VisPluginInfo *s)
{
  if (!d || !s) return -VISUAL_ERROR_PLUGIN_INFO_NULL;
  lv_info_dtor(VISUAL_OBJECT(d));
  d->type = lv_dup(s->type);
  d->plugname = lv_dup(s->plugname);
  d->name = lv_dup(s->name);
  d->author = lv_dup(s->author);
  d->version = lv_dup(s->version);
  d->about = lv_dup(s->about);
  d->help = lv_dup(s->help);
  d->license = lv_dup(s->license);
  d->init = s->init;
  d->cleanup = s->cleanup;
  d->events = s->events;
  d->flags = s->flags;
  d->plugin = s->plugin;
  return VISUAL_OK;
}
static int lv_ref_dtor(VisObject *o)
{
  VisPluginRef *r = (VisPluginRef *)o;
  free(r->file);
  r->file = NULL;
  if (r->info) visual_object_unref(VISUAL_OBJECT(r->info));
  r->info = NULL;
  return VISUAL_OK;
}
API VisPluginRef *visual_plugin_ref_new(void)
{
  VisPluginRef *r = LV_CALLOC(VisPluginRef);
  if (r) visual_object_initialize(VISUAL_OBJECT(r), TRUE, lv_ref_dtor);
  return r;
}
static int lv_data_dtor(VisObject *o)
{
  VisPluginData *p = (VisPluginData *)o;
  if (p->params) visual_object_unref(VISUAL_OBJECT(p->params));
  p->params = NULL;
  visual_object_unref(VISUAL_OBJECT(&p->eventqueue));
  visual_object_unref(VISUAL_OBJECT(&p->environment));
  return VISUAL_OK;
}
API VisPluginData *visual_plugin_new(void)
{
  VisPluginData *p = LV_CALLOC(VisPluginData);
  if (!p) return NULL;
  visual_object_initialize(VISUAL_OBJECT(p), TRUE, lv_data_dtor);
  visual_event_queue_init(&p->eventqueue);
  visual_list_init(&p->environment, visual_object_collection_destroyer);
  visual_random_context_init(&p->random, (uint32_t)time(NULL));
  p->params = visual_param_container_new();
  return p;
}
API VisPluginInfo *visual_plugin_get_info(VisPluginData *p) { return p ? p->info : NULL; }
API VisParamContainer *visual_plugin_get_params(VisPluginData *p) { return p ? p->params : NULL; }
API VisEventQueue *visual_plugin_get_eventqueue(VisPluginData *p) { return p ? &p->eventqueue : NULL; }
API VisRandomContext *visual_plugin_get_random_context(VisPluginData *p) { return p ? &p->random : NULL; }
API void *visual_plugin_get_specific(VisPluginData *p) { return p && p->info ? p->info->plugin : NULL; }
API VisUIWidget *visual_plugin_get_userinterface(VisPluginData *p) { return p ? p->userinterface : NULL; }
API int visual_plugin_set_userinterface(VisPluginData *p, VisUIWidget *w) { if (!p) return -VISUAL_ERROR_PLUGIN_NULL; p->userinterface = w; return VISUAL_OK; }
API int visual_plugin_events_pump(VisPluginData *p)
{
  if (!p || !p->info) return -VISUAL_ERROR_PLUGIN_NULL;
  if (!p->info->events) return -VISUAL_ERROR_PLUGIN_NO_EVENT_HANDLER;
  return p->info->events(p, &p->eventqueue);
}
API int visual_plugin_get_api_version(void) { return VISUAL_PLUGIN_API_VERSION; }
API VisList *visual_plugin_get_registry(void) { return lv_registry; }

/* type strings are "domain:package:type[:flags]" */
static const char *lv_type_part(const char *type, int idx, char *buf, size_t n)
{
  const char *p = type;
  int i;
  if (!type) return NULL;
  for (i = 0; i < idx; i++) {
    p = strchr(p, ':');
    if (!p) return NULL;
    p++;
  }
  {
    const char *e = strchr(p, ':');
    size_t l = e ? (size_t)(e - p) : strlen(p);
    if (l >= n) l = n - 1;
    memcpy(buf, p, l);
    buf[l] = 0;
  }
  return buf;
}
static char lv_tb[4][128];
API const char *visual_plugin_type_get_domain(const char *t) { return lv_type_part(t, 0, lv_tb[0], sizeof lv_tb[0]); }
API const char *visual_plugin_type_get_package(const char *t) { return lv_type_part(t, 1, lv_tb[1], sizeof lv_tb[1]); }
API const char *visual_plugin_type_get_type(const char *t) { return lv_type_part(t, 2, lv_tb[2], sizeof lv_tb[2]); }
API const char *visual_plugin_type_get_flags(const char *t) { return lv_type_part(t, 3, lv_tb[3], sizeof lv_tb[3]); }
API VisPluginTypeDepth visual_plugin_type_get_depth(const char *t)
{
  int n = 0;
  if (!t || !*t) return VISUAL_PLUGIN_TYPE_DEPTH_NONE;
  n = 1;
  while (*t)
    if (*t++ == ':') n++;
  return n > 3 ? VISUAL_PLUGIN_TYPE_DEPTH_TYPE : (VisPluginTypeDepth)n;
}
API int visual_plugin_type_member_of(const char *domain, const char *type)
{
  size_t n;
  if (!domain || !type) return FALSE;
  n = strlen(domain);
  return !strncmp(domain, type, n) && (type[n] == 0 || type[n] == ':');
}
API int visual_plugin_type_has_flag(const char *type, const char *flag)
{
  const char *f = visual_plugin_type_get_flags(type);
  return f && flag && strstr(f, flag) != NULL;
}
API VisList *visual_plugin_registry_filter(VisList *list, const char *domain)
{
  VisList *out = visual_list_new(NULL);
  VisListEntry *le = NULL;
  VisPluginRef *r;
  if (!out) return NULL;
  while (list && (r = (VisPluginRef *)visual_list_next(list, &le)))
    if (r->info && visual_plugin_type_member_of(domain, r->info->type)) visual_list_add(out, r);
  return out;
}
API VisPluginRef *visual_plugin_find(VisList *list, const char *name)
{
  VisListEntry *le = NULL;
  VisPluginRef *r;
  while (list && name && (r = (VisPluginRef *)visual_list_next(list, &le)))
    if (r->info && r->info->plugname && !strcmp(r->info->plugname, name)) return r;
  return NULL;
}
static const char *lv_neighbour(VisList *list, const char *name, int dir)
{
  VisListEntry *le = NULL;
  VisPluginRef *r;
  while ((r = (VisPluginRef *)visual_list_next(list, &le)))
    if (name == NULL || (r->info && !strcmp(r->info->plugname, name))) break;
  if (!r) return NULL;
  if (name == NULL) return dir > 0 ? r->info->plugname : NULL;
  r = (VisPluginRef *)(dir > 0 ? visual_list_next(list, &le) : visual_list_prev(list, &le));
  if (!r) return NULL;
  return r->info->plugname;
}
API const char *visual_plugin_get_next_by_name(VisList *l, const char *n) { return lv_neighbour(l, n, 1); }
API const char *visual_plugin_get_prev_by_name(VisList *l, const char *n)
{
  VisListEntry *le = NULL;
  VisPluginRef *r, *prev = NULL;
  while ((r = (VisPluginRef *)visual_list_next(l, &le))) {
    if (n && r->info && !strcmp(r->info->plugname, n)) return prev ? prev->info->plugname : NULL;
    prev = r;
  }
  return n ? NULL : (prev ? prev->info->plugname : NULL);
}

/* plugin files: get_plugin_info() returns an array of VisPluginInfo */
API VisPluginRef **visual_plugin_get_references(const char *path, int *count)
{
  void *h;
  VisPluginGetInfoFunc get;
  const int *ver;
  const VisPluginInfo *info;
  int cnt = 0, i;
  VisPluginRef **refs;
  if (count) *count = 0;
  h = dlopen(path, RTLD_LAZY);
  if (!h) return NULL;
  ver = (const int *)dlsym(h, VISUAL_PLUGIN_VERSION_TAG);
  get = (VisPluginGetInfoFunc)dlsym(h, "get_plugin_info");
  if (!ver || !get || *ver != VISUAL_PLUGIN_API_VERSION) {
    dlclose(h);
    return NULL;
  }
  info = get(&cnt);
  if (!info || cnt <= 0) {
    dlclose(h);
    return NULL;
  }
  refs = (VisPluginRef **)calloc((size_t)cnt, sizeof *refs);
  for (i = 0; refs && i < cnt; i++) {
    refs[i] = visual_plugin_ref_new();
    if (!refs[i]) break;
    refs[i]->file = strdup(path);
    refs[i]->index = i;
    refs[i]->info = visual_plugin_info_new();
    visual_plugin_info_copy(refs[i]->info, (VisPluginInfo *)&info[i]);
  }
  dlclose(h);
  if (count) *count = cnt;
  return refs;
}
static void lv_scan_dir(VisList *list, const char *dir)
{
  DIR *d = opendir(dir);
  struct dirent *e;
  if (!d) return;
  while ((e = readdir(d))) {
    size_t n = strlen(e->d_name);
    char path[1024];
    VisPluginRef **refs;
    int cnt = 0, i;
    if (n < 4 || strcmp(e->d_name + n - 3, ".so")) continue;
    snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
    refs = visual_plugin_get_references(path, &cnt);
    for (i = 0; refs && i < cnt; i++)
      if (refs[i]) visual_list_add(list, refs[i]);
    free(refs);
  }
  closedir(d);
}
API VisList *visual_plugin_get_list(const char **paths, int ignore_non_existing)
{
  VisList *list = visual_list_new(visual_object_collection_destroyer);
  int i;
  (void)ignore_non_existing;
  for (i = 0; paths && paths[i]; i++) lv_scan_dir(list, paths[i]);
  return list;
}

/* built-in actors (cats_visual.h renderers) */
typedef struct {
  cats_visual_video v;
  cats_visual_audio a;
  cats_visual_state st;
} lv_b_state;
static int lv_b_init(VisPluginData *p) { (void)p; return VISUAL_OK; }
static int lv_b_cleanup(VisPluginData *p)
{
  lv_b_state *s = (lv_b_state *)visual_object_get_private(VISUAL_OBJECT(p));
  if (s) {
    cats_visual_video_free(&s->v);
    cats_visual_state_free(&s->st);
    free(s);
  }
  visual_object_set_private(VISUAL_OBJECT(p), NULL);
  return VISUAL_OK;
}
static int lv_b_requisition(VisPluginData *p, int *w, int *h)
{
  (void)p;
  if (*w < 16) *w = 16;
  if (*h < 16) *h = 16;
  return VISUAL_OK;
}
static VisPalette *lv_b_palette(VisPluginData *p) { (void)p; return NULL; }
static int lv_b_render_with(VisPluginData *p, VisVideo *video, VisAudio *audio, const cats_visual_actor *act)
{
  lv_b_state *s = (lv_b_state *)visual_object_get_private(VISUAL_OBJECT(p));
  float x[512 * 2];
  int i, y, xx;
  uint8_t *dst;
  if (!video || !audio || video->bpp != 4) return -VISUAL_ERROR_VIDEO_INVALID_BPP;
  dst = (uint8_t *)visual_video_get_pixels(video);
  if (!dst) return -VISUAL_ERROR_VIDEO_PIXELS_NULL;
  if (!s) {
    s = (lv_b_state *)calloc(1, sizeof *s);
    if (!s) return -VISUAL_ERROR_GENERAL;
    cats_visual_audio_init(&s->a);
    cats_visual_state_init(&s->st);
    visual_object_set_private(VISUAL_OBJECT(p), s);
  }
  if (s->v.width != video->width || s->v.height != video->height) {
    cats_visual_video_free(&s->v);
    if (cats_visual_video_init(&s->v, video->width, video->height)) return -VISUAL_ERROR_GENERAL;
  }
  for (i = 0; i < 512; i++) {
    x[2 * i] = audio->plugpcm[0][i] / 32768.0f;
    x[2 * i + 1] = audio->plugpcm[1][i] / 32768.0f;
  }
  cats_visual_audio_analyze(&s->a, x, 512, 2, 44100);
  act->render(&s->v, &s->a, &s->st);
  for (y = 0; y < video->height; y++) {
    uint8_t *row = dst + (size_t)y * (size_t)video->pitch;
    for (xx = 0; xx < video->width; xx++) {
      uint32_t px = s->v.pixels[(size_t)y * video->width + xx];
      row[xx * 4] = (uint8_t)px;
      row[xx * 4 + 1] = (uint8_t)(px >> 8);
      row[xx * 4 + 2] = (uint8_t)(px >> 16);
      row[xx * 4 + 3] = 255;
    }
  }
  return VISUAL_OK;
}
#define LV_BUILTIN(IDX, NAME, LONG)                                                           \
  static int lv_b_render_##IDX(VisPluginData *p, VisVideo *v, VisAudio *a)                 \
  {                                                                                        \
    return lv_b_render_with(p, v, a, &cats_visual_actors[IDX]);                             \
  }
LV_BUILTIN(0, "cats_oscilloscope", "oscilloscope")
LV_BUILTIN(1, "cats_spectrum", "spectrum")
LV_BUILTIN(2, "cats_lissajous", "lissajous")
LV_BUILTIN(3, "cats_waterfall", "waterfall")
static VisPluginActorRenderFunc lv_b_render[4] = {lv_b_render_0, lv_b_render_1, lv_b_render_2, lv_b_render_3};
static const char *lv_b_names[4] = {"cats_oscilloscope", "cats_spectrum", "cats_lissajous", "cats_waterfall"};
static VisActorPlugin lv_b_actor[4];
static VisPluginInfo lv_b_info[4];

static void lv_builtin_register(VisList *list)
{
  int i;
  for (i = 0; i < 4; i++) {
    VisPluginRef *r = visual_plugin_ref_new();
    VisActorPlugin *ap = &lv_b_actor[i];
    VisPluginInfo *pi = &lv_b_info[i];
    if (!r) return;
    memset(ap, 0, sizeof *ap);
    visual_object_initialize(VISUAL_OBJECT(ap), FALSE, NULL);
    ap->requisition = lv_b_requisition;
    ap->palette = lv_b_palette;
    ap->render = lv_b_render[i];
    ap->vidoptions.depth = VISUAL_VIDEO_DEPTH_32BIT;
    memset(pi, 0, sizeof *pi);
    visual_object_initialize(VISUAL_OBJECT(pi), FALSE, NULL);
    pi->type = (char *)VISUAL_PLUGIN_TYPE_ACTOR;
    pi->plugname = (char *)lv_b_names[i];
    pi->name = (char *)lv_b_names[i];
    pi->author = (char *)"Project cats-codec";
    pi->version = (char *)"1.0";
    pi->about = (char *)"Built-in cats-codec visualiser";
    pi->help = (char *)"Renders the audio PCM as a picture";
    pi->license = (char *)VISUAL_PLUGIN_LICENSE_LGPL;
    pi->init = lv_b_init;
    pi->cleanup = lv_b_cleanup;
    pi->plugin = VISUAL_OBJECT(ap);
    r->index = i;
    r->file = NULL;
    r->info = visual_plugin_info_new();
    r->info->type = strdup(pi->type);
    r->info->plugname = strdup(pi->plugname);
    r->info->name = strdup(pi->name);
    r->info->author = strdup(pi->author);
    r->info->version = strdup(pi->version);
    r->info->about = strdup(pi->about);
    r->info->help = strdup(pi->help);
    r->info->license = strdup(pi->license);
    r->info->init = pi->init;
    r->info->cleanup = pi->cleanup;
    r->info->plugin = pi->plugin;
    visual_list_add(list, r);
  }
}

API VisPluginData *visual_plugin_load(VisPluginRef *ref)
{
  VisPluginData *p;
  if (!ref || !ref->info) return NULL;
  p = visual_plugin_new();
  if (!p) return NULL;
  p->ref = ref;
  if (ref->file) {
    VisPluginGetInfoFunc get;
    const VisPluginInfo *info;
    int cnt = 0;
    p->handle = dlopen(ref->file, RTLD_NOW);
    if (!p->handle) {
      visual_object_unref(VISUAL_OBJECT(p));
      return NULL;
    }
    get = (VisPluginGetInfoFunc)dlsym(p->handle, "get_plugin_info");
    info = get ? get(&cnt) : NULL;
    if (!info || ref->index >= cnt) {
      dlclose(p->handle);
      visual_object_unref(VISUAL_OBJECT(p));
      return NULL;
    }
    p->info = (VisPluginInfo *)&info[ref->index];
  } else {
    p->info = ref->info;
  }
  ref->usecount++;
  return p;
}
API int visual_plugin_realize(VisPluginData *p)
{
  if (!p || !p->info) return -VISUAL_ERROR_PLUGIN_NULL;
  if (p->realized) return -VISUAL_ERROR_PLUGIN_ALREADY_REALIZED;
  if (p->info->init) p->info->init(p);
  p->realized = TRUE;
  return VISUAL_OK;
}
API int visual_plugin_unload(VisPluginData *p)
{
  if (!p) return -VISUAL_ERROR_PLUGIN_NULL;
  if (p->realized && p->info && p->info->cleanup) p->info->cleanup(p);
  p->realized = FALSE;
  if (p->ref) p->ref->usecount--;
  if (p->handle) dlclose(p->handle);
  p->handle = NULL;
  visual_object_unref(VISUAL_OBJECT(p));
  return VISUAL_OK;
}
API VisPluginEnviron *visual_plugin_environ_new(const char *type, VisObject *env)
{
  VisPluginEnviron *e = LV_CALLOC(VisPluginEnviron);
  if (!e) return NULL;
  visual_object_initialize(VISUAL_OBJECT(e), TRUE, NULL);
  e->type = type;
  e->environment = env;
  return e;
}
API int visual_plugin_environ_add(VisPluginData *p, VisPluginEnviron *e)
{
  if (!p) return -VISUAL_ERROR_PLUGIN_NULL;
  if (!e) return -VISUAL_ERROR_PLUGIN_ENVIRON_NULL;
  return visual_list_add(&p->environment, e);
}
API VisObject *visual_plugin_environ_get(VisPluginData *p, const char *type)
{
  VisListEntry *le = NULL;
  VisPluginEnviron *e;
  while (p && (e = (VisPluginEnviron *)visual_list_next(&p->environment, &le)))
    if (!strcmp(e->type, type)) return e->environment;
  return NULL;
}
API int visual_plugin_environ_remove(VisPluginData *p, const char *type)
{
  VisListEntry *le = NULL;
  VisPluginEnviron *e;
  while (p && (e = (VisPluginEnviron *)visual_list_next(&p->environment, &le)))
    if (!strcmp(e->type, type)) return visual_list_delete(&p->environment, &le);
  return -VISUAL_ERROR_PLUGIN_ENVIRON_NULL;
}

/* ------------------------------------------------------------------ actor */
static VisList *lv_actor_list;
API VisList *visual_actor_get_list(void)
{
  if (!lv_actor_list && lv_registry) lv_actor_list = visual_plugin_registry_filter(lv_registry, VISUAL_PLUGIN_TYPE_ACTOR);
  return lv_actor_list;
}
API const char *visual_actor_get_next_by_name(const char *n) { return visual_plugin_get_next_by_name(visual_actor_get_list(), n); }
API const char *visual_actor_get_prev_by_name(const char *n) { return visual_plugin_get_prev_by_name(visual_actor_get_list(), n); }
static const char *lv_actor_filter(const char *name, int gl, int dir)
{
  VisList *l = visual_actor_get_list();
  const char *cur = name;
  int guard = 0;
  while (guard++ < 1000) {
    VisPluginRef *r;
    cur = dir > 0 ? visual_plugin_get_next_by_name(l, cur) : visual_plugin_get_prev_by_name(l, cur);
    if (!cur) return NULL;
    r = visual_plugin_find(l, cur);
    if (r && r->info && (visual_plugin_type_has_flag(r->info->type, "gl") ? gl : !gl)) return cur;
  }
  return NULL;
}
API const char *visual_actor_get_next_by_name_gl(const char *n) { return lv_actor_filter(n, 1, 1); }
API const char *visual_actor_get_prev_by_name_gl(const char *n) { return lv_actor_filter(n, 1, -1); }
API const char *visual_actor_get_next_by_name_nogl(const char *n) { return lv_actor_filter(n, 0, 1); }
API const char *visual_actor_get_prev_by_name_nogl(const char *n) { return lv_actor_filter(n, 0, -1); }
API int visual_actor_valid_by_name(const char *name) { return visual_plugin_find(visual_actor_get_list(), name) != NULL; }
static int lv_actor_dtor(VisObject *o)
{
  VisActor *a = (VisActor *)o;
  if (a->plugin) visual_plugin_unload(a->plugin);
  a->plugin = NULL;
  if (a->transform) visual_object_unref(VISUAL_OBJECT(a->transform));
  if (a->fitting) visual_object_unref(VISUAL_OBJECT(a->fitting));
  if (a->ditherpal) visual_object_unref(VISUAL_OBJECT(a->ditherpal));
  a->transform = a->fitting = NULL;
  a->ditherpal = NULL;
  visual_object_unref(VISUAL_OBJECT(&a->songcompare));
  return VISUAL_OK;
}
API int visual_actor_init(VisActor *a, const char *name)
{
  VisPluginRef *ref;
  if (!a) return -VISUAL_ERROR_ACTOR_NULL;
  if (!visual_is_initialized()) return -VISUAL_ERROR_LIBVISUAL_NOT_INITIALIZED;
  if (!name) {
    memset(a, 0, sizeof *a);
    visual_object_initialize(VISUAL_OBJECT(a), FALSE, lv_actor_dtor);
    visual_songinfo_init(&a->songcompare, VISUAL_SONGINFO_TYPE_NULL);
    return VISUAL_OK;
  }
  ref = visual_plugin_find(visual_actor_get_list(), name);
  if (!ref) return -VISUAL_ERROR_ACTOR_PLUGIN_NULL;
  memset(a, 0, sizeof *a);
  visual_object_initialize(VISUAL_OBJECT(a), FALSE, lv_actor_dtor);
  a->plugin = visual_plugin_load(ref);
  if (!a->plugin) return -VISUAL_ERROR_ACTOR_PLUGIN_NULL;
  visual_songinfo_init(&a->songcompare, VISUAL_SONGINFO_TYPE_NULL);
  return VISUAL_OK;
}
API VisActor *visual_actor_new(const char *name)
{
  VisActor *a = LV_CALLOC(VisActor);
  if (!a) return NULL;
  if (visual_actor_init(a, name) != VISUAL_OK) {
    free(a);
    return NULL;
  }
  visual_object_set_allocated(VISUAL_OBJECT(a), TRUE);
  return a;
}
API VisPluginData *visual_actor_get_plugin(VisActor *a) { return a ? a->plugin : NULL; }
API int visual_actor_realize(VisActor *a)
{
  if (!a) return -VISUAL_ERROR_ACTOR_NULL;
  return visual_plugin_realize(a->plugin);
}
API VisSongInfo *visual_actor_get_songinfo(VisActor *a)
{
  VisActorPlugin *ap;
  if (!a || !a->plugin) return NULL;
  ap = (VisActorPlugin *)visual_plugin_get_specific(a->plugin);
  return ap ? &ap->songinfo : NULL;
}
API VisPalette *visual_actor_get_palette(VisActor *a)
{
  VisActorPlugin *ap;
  if (!a || !a->plugin) return NULL;
  ap = (VisActorPlugin *)visual_plugin_get_specific(a->plugin);
  if (ap && ap->palette) return ap->palette(a->plugin);
  return a->video ? a->video->pal : NULL;
}
API VisVideoAttributeOptions *visual_actor_get_video_attribute_options(VisActor *a)
{
  VisActorPlugin *ap;
  if (!a || !a->plugin) return NULL;
  ap = (VisActorPlugin *)visual_plugin_get_specific(a->plugin);
  return ap ? &ap->vidoptions : NULL;
}
API int visual_actor_get_supported_depth(VisActor *a)
{
  VisVideoAttributeOptions *o = visual_actor_get_video_attribute_options(a);
  return o ? o->depth : -VISUAL_ERROR_ACTOR_PLUGIN_NULL;
}
API int visual_actor_set_video(VisActor *a, VisVideo *v)
{
  if (!a) return -VISUAL_ERROR_ACTOR_NULL;
  a->video = v;
  return VISUAL_OK;
}
API int visual_actor_video_negotiate(VisActor *a, int rundepth, int noevent, int forced)
{
  VisActorPlugin *ap;
  int w, h, supported;
  (void)noevent;
  (void)forced;
  if (!a) return -VISUAL_ERROR_ACTOR_NULL;
  if (!a->video) return -VISUAL_ERROR_ACTOR_VIDEO_NULL;
  if (!a->plugin) return -VISUAL_ERROR_ACTOR_PLUGIN_NULL;
  ap = (VisActorPlugin *)visual_plugin_get_specific(a->plugin);
  if (!ap) return -VISUAL_ERROR_ACTOR_PLUGIN_NULL;
  supported = ap->vidoptions.depth;
  if (rundepth && !(supported & rundepth)) return -VISUAL_ERROR_ACTOR_PLUGIN_NULL;
  if (!(supported & a->video->depth)) return -VISUAL_ERROR_VIDEO_INVALID_DEPTH;
  w = a->video->width;
  h = a->video->height;
  if (ap->requisition) ap->requisition(a->plugin, &w, &h);
  if (w != a->video->width || h != a->video->height) {
    if (visual_video_have_allocated_buffer(a->video)) return -VISUAL_ERROR_VIDEO_HAS_ALLOCATED;
    visual_video_set_dimension(a->video, w, h);
  }
  return VISUAL_OK;
}
API int visual_actor_run(VisActor *a, VisAudio *audio)
{
  VisActorPlugin *ap;
  if (!a) return -VISUAL_ERROR_ACTOR_NULL;
  if (!a->video) return -VISUAL_ERROR_ACTOR_VIDEO_NULL;
  if (!a->plugin) return -VISUAL_ERROR_ACTOR_PLUGIN_NULL;
  ap = (VisActorPlugin *)visual_plugin_get_specific(a->plugin);
  if (!ap || !ap->render) return -VISUAL_ERROR_ACTOR_PLUGIN_NULL;
  visual_plugin_events_pump(a->plugin);
  return ap->render(a->plugin, a->video, audio);
}

/* ------------------------------------------------------------------ init */
API const char *visual_get_version(void) { return "0.4.2-cats"; }
API int visual_get_api_version(void) { return VISUAL_API_VERSION; }
API VisParamContainer *visual_get_params(void) { return NULL; }
API VisUIWidget *visual_get_userinterface(void) { return NULL; }
API int visual_init_path_add(char *path)
{
  char **n;
  if (!path) return -VISUAL_ERROR_GENERAL;
  n = (char **)realloc(lv_extra_paths, (size_t)(lv_n_extra + 1) * sizeof *n);
  if (!n) return -VISUAL_ERROR_GENERAL;
  lv_extra_paths = n;
  lv_extra_paths[lv_n_extra++] = strdup(path);
  return VISUAL_OK;
}
API int visual_is_initialized(void) { return lv_initialized; }
API int visual_init(int *argc, char ***argv)
{
  const char *paths[48];
  static const char *const roots[] = {"/usr/lib64/libvisual-0.4", "/usr/lib/libvisual-0.4", "/usr/lib/x86_64-linux-gnu/libvisual-0.4", "/usr/lib/aarch64-linux-gnu/libvisual-0.4"};
  static const char *const kinds[] = {"actor", "input", "morph", "transform"};
  static char dirs[16][96];
  int np = 0, i, k;
  char *envp;
  if (lv_initialized) return -VISUAL_ERROR_LIBVISUAL_ALREADY_INITIALIZED;
  if (argc && argv && *argc > 0 && (*argv)[0]) __lv_progname = strdup((*argv)[0]);
  for (i = 0; i < lv_n_extra && np < 12; i++) paths[np++] = lv_extra_paths[i];
  envp = getenv("LIBVISUAL_PLUGINS_PATH");
  if (envp && np < 12) paths[np++] = envp;
  for (i = 0; i < 4; i++)
    for (k = 0; k < 4; k++) {
      snprintf(dirs[i * 4 + k], sizeof dirs[0], "%s/%s", roots[i], kinds[k]);
      paths[np++] = dirs[i * 4 + k];
    }
  paths[np] = NULL;
  lv_registry = visual_list_new(visual_object_collection_destroyer);
  lv_builtin_register(lv_registry);
  lv_ext_register(lv_registry);
  {
    VisList *found = visual_plugin_get_list(paths, TRUE);
    VisListEntry *le = NULL;
    VisPluginRef *r;
    if (found) {
      while ((r = (VisPluginRef *)visual_list_next(found, &le))) {
        visual_object_ref(VISUAL_OBJECT(r));
        visual_list_add(lv_registry, r);
      }
      visual_object_unref(VISUAL_OBJECT(found));
    }
  }
  lv_initialized = TRUE;
  return VISUAL_OK;
}
API int visual_quit(void)
{
  if (!lv_initialized) return -VISUAL_ERROR_LIBVISUAL_NOT_INITIALIZED;
  lv_ext_quit();
  if (lv_actor_list) visual_object_unref(VISUAL_OBJECT(lv_actor_list));
  lv_actor_list = NULL;
  if (lv_registry) visual_object_unref(VISUAL_OBJECT(lv_registry));
  lv_registry = NULL;
  lv_initialized = FALSE;
  return VISUAL_OK;
}
