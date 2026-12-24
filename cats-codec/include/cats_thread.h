/* SPDX-License-Identifier: MPL-2.0
 * cats_thread.h - worker threads for the cats-codec video decoders (POSIX threads or Win32).
 * The decoders use it only when CATS_THREADS is defined before they are included. */
#ifndef CATS_THREAD_H
#define CATS_THREAD_H
#include <limits.h>
#include <stdint.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
typedef CRITICAL_SECTION cats_mutex;
typedef CONDITION_VARIABLE cats_cond;
typedef HANDLE cats_thread;
static inline void cats_mutex_init(cats_mutex *m) { InitializeCriticalSection(m); }
static inline void cats_mutex_free(cats_mutex *m) { DeleteCriticalSection(m); }
static inline void cats_lock(cats_mutex *m) { EnterCriticalSection(m); }
static inline void cats_unlock(cats_mutex *m) { LeaveCriticalSection(m); }
static inline void cats_cond_init(cats_cond *c) { InitializeConditionVariable(c); }
static inline void cats_cond_free(cats_cond *c) { (void)c; }
static inline void cats_cond_wait(cats_cond *c, cats_mutex *m) { SleepConditionVariableCS(c, m, INFINITE); }
static inline void cats_cond_wake(cats_cond *c) { WakeAllConditionVariable(c); }
static inline int cats_cpu_count(void) { SYSTEM_INFO s; GetSystemInfo(&s); return (int)s.dwNumberOfProcessors; }
#else
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
typedef pthread_mutex_t cats_mutex;
typedef pthread_cond_t cats_cond;
typedef pthread_t cats_thread;
static inline void cats_mutex_init(cats_mutex *m) { pthread_mutex_init(m, NULL); }
static inline void cats_mutex_free(cats_mutex *m) { pthread_mutex_destroy(m); }
static inline void cats_lock(cats_mutex *m) { pthread_mutex_lock(m); }
static inline void cats_unlock(cats_mutex *m) { pthread_mutex_unlock(m); }
static inline void cats_cond_init(cats_cond *c) { pthread_cond_init(c, NULL); }
static inline void cats_cond_free(cats_cond *c) { pthread_cond_destroy(c); }
static inline void cats_cond_wait(cats_cond *c, cats_mutex *m) { pthread_cond_wait(c, m); }
static inline void cats_cond_wake(cats_cond *c) { pthread_cond_broadcast(c); }
static inline int cats_cpu_count(void)
{
#ifdef _SC_NPROCESSORS_ONLN
  const long n = sysconf(_SC_NPROCESSORS_ONLN);
  return n > 0 && n < 4096 ? (int)n : 1;
#else
  return 1;
#endif
}
#endif

#define CATS_THREADS_MAX 16
struct cats_threads;
typedef struct {
  struct cats_threads *t;
  cats_thread id;
  void (*run)(void *);      /* NULL while the worker is idle */
  void *arg;
} cats_worker;
typedef struct cats_threads {
  int n, quit, waiting;
  cats_mutex m;
  cats_cond work, change;   /* a worker has something to do; progress was made or a worker is idle again */
  cats_worker w[CATS_THREADS_MAX];
} cats_threads;

static inline void cats_worker_loop(cats_worker *w)
{
  cats_threads *t = w->t;
  cats_lock(&t->m);
  for (;;) {
    while (!w->run && !t->quit) cats_cond_wait(&t->work, &t->m);
    if (!w->run) break;
    cats_unlock(&t->m);
    w->run(w->arg);
    cats_lock(&t->m);
    w->run = NULL;
    cats_cond_wake(&t->change);
  }
  cats_unlock(&t->m);
}
#ifdef _WIN32
static DWORD WINAPI cats_worker_main(LPVOID p) { cats_worker_loop((cats_worker *)p); return 0; }
#else
static void *cats_worker_main(void *p) { cats_worker_loop((cats_worker *)p); return NULL; }
#endif

/* Starts up to n workers; returns how many run. */
static inline int cats_threads_start(cats_threads *t, int n)
{
  memset(t, 0, sizeof *t);
  cats_mutex_init(&t->m);
  cats_cond_init(&t->work);
  cats_cond_init(&t->change);
  if (n > CATS_THREADS_MAX) n = CATS_THREADS_MAX;
#if !defined(_WIN32) && defined(SIG_BLOCK)
  sigset_t all, old;                      /* signals stay with the threads of the application */
  sigfillset(&all);
  pthread_sigmask(SIG_BLOCK, &all, &old);
#endif
  while (t->n < n) {
    cats_worker *w = &t->w[t->n];
    w->t = t;
#ifdef _WIN32
    w->id = CreateThread(NULL, 1 << 20, cats_worker_main, w, 0, NULL);
    if (!w->id) break;
#else
    pthread_attr_t a;
    int rc;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, (size_t)1 << 20);
    rc = pthread_create(&w->id, &a, cats_worker_main, w);
    pthread_attr_destroy(&a);
    if (rc) break;
#endif
    t->n++;
  }
#if !defined(_WIN32) && defined(SIG_BLOCK)
  pthread_sigmask(SIG_SETMASK, &old, NULL);
#endif
  return t->n;
}
/* Finishes the work that was given out, then ends the workers. */
static inline void cats_threads_stop(cats_threads *t)
{
  cats_lock(&t->m);
  t->quit = 1;
  cats_cond_wake(&t->work);
  cats_unlock(&t->m);
  for (int i = 0; i < t->n; i++) {
#ifdef _WIN32
    WaitForSingleObject(t->w[i].id, INFINITE);
    CloseHandle(t->w[i].id);
#else
    pthread_join(t->w[i].id, NULL);
#endif
  }
  cats_mutex_free(&t->m);
  cats_cond_free(&t->work);
  cats_cond_free(&t->change);
  t->n = 0;
}
static inline void cats_threads_run(cats_threads *t, int i, void (*run)(void *), void *arg)
{
  cats_lock(&t->m);
  t->w[i].arg = arg;
  t->w[i].run = run;
  cats_cond_wake(&t->work);
  cats_unlock(&t->m);
}
/* bit i: worker i is idle; waits until at least one bit of `want` is set (0: does not wait) */
static inline unsigned cats_threads_idle(cats_threads *t, unsigned want)
{
  unsigned idle;
  cats_lock(&t->m);
  for (;;) {
    idle = 0;
    for (int i = 0; i < t->n; i++) if (!t->w[i].run) idle |= 1u << i;
    if (!want || (idle & want)) break;
    cats_cond_wait(&t->change, &t->m);
  }
  cats_unlock(&t->m);
  return idle;
}
static inline void cats_threads_wait_all(cats_threads *t)
{
  for (int i = 0; i < t->n; i++) cats_threads_idle(t, 1u << i);
}

/* Progress counters: written by one worker, awaited by the others. What was stored before the counter moved is visible to those who saw it move. */
static inline int cats_progress_get(cats_threads *t, int *p)
{
#if defined(__GNUC__) || defined(__clang__)
  (void)t;
  return __atomic_load_n(p, __ATOMIC_ACQUIRE);
#else
  int v;
  cats_lock(&t->m);
  v = *p;
  cats_unlock(&t->m);
  return v;
#endif
}
static inline void cats_progress_set(cats_threads *t, int *p, int v)
{
  cats_lock(&t->m);
#if defined(__GNUC__) || defined(__clang__)
  __atomic_store_n(p, v, __ATOMIC_RELEASE);
#else
  *p = v;
#endif
  if (t->waiting) cats_cond_wake(&t->change);
  cats_unlock(&t->m);
}
static inline void cats_progress_wait(cats_threads *t, int *p, int v)
{
  if (cats_progress_get(t, p) >= v) return;
  cats_lock(&t->m);
  t->waiting++;
  while (*p < v) cats_cond_wait(&t->change, &t->m);
  t->waiting--;
  cats_unlock(&t->m);
}

/* Frame threads: worker i decodes one picture. Pictures live in a pool of at most 64, named by bits: those that a worker writes or
 * refers to, and those queued for output, must not be used again yet. All of this belongs to the thread that calls the decoder. */
typedef struct {
  cats_threads t;
  uint64_t hold[CATS_THREADS_MAX], queued;
  uint8_t queue[64];
  int nqueue, slot;         /* slot: the worker whose picture is being collected, or -1 */
} cats_frame_threads;

static inline uint64_t cats_frames_busy(cats_frame_threads *f)
{
  const unsigned idle = cats_threads_idle(&f->t, 0);
  uint64_t busy = f->queued;
  for (int i = 0; i < f->t.n; i++) {
    if ((idle >> i & 1) && i != f->slot) f->hold[i] = 0;
    busy |= f->hold[i];
  }
  return busy;
}
/* an idle worker for the next picture */
static inline int cats_frames_begin(cats_frame_threads *f)
{
  const unsigned idle = cats_threads_idle(&f->t, (1u << f->t.n) - 1);
  int i = 0;
  while (!(idle >> i & 1)) i++;
  f->hold[i] = 0;
  return f->slot = i;
}
static inline void cats_frames_queue(cats_frame_threads *f, int pic)
{
  f->queue[f->nqueue++] = (uint8_t)pic;
  f->queued |= (uint64_t)1 << pic;
}
static inline int cats_frames_dequeue(cats_frame_threads *f)
{
  const int pic = f->queue[0];
  memmove(f->queue, f->queue + 1, (size_t)--f->nqueue);
  f->queued &= ~((uint64_t)1 << pic);
  return pic;
}
#endif
