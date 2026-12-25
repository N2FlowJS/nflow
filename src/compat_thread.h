#ifndef NFLOW_COMPAT_THREAD_H
#define NFLOW_COMPAT_THREAD_H

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

typedef CRITICAL_SECTION nflow_mutex_t;
typedef CONDITION_VARIABLE nflow_cond_t;
typedef HANDLE nflow_thread_t;

typedef struct {
  void *(*fn)(void *);
  void *arg;
} nflow_thread_start_t;

static inline DWORD WINAPI nflow_win_thread_trampoline(LPVOID p) {
  nflow_thread_start_t *s = (nflow_thread_start_t *)p;
  void *(*fn)(void *) = s->fn;
  void *arg = s->arg;
  HeapFree(GetProcessHeap(), 0, s);
  fn(arg);
  return 0;
}

static inline void nflow_mutex_init(nflow_mutex_t *m) { InitializeCriticalSection(m); }
static inline void nflow_mutex_destroy(nflow_mutex_t *m) { DeleteCriticalSection(m); }
static inline void nflow_mutex_lock(nflow_mutex_t *m) { EnterCriticalSection(m); }
static inline void nflow_mutex_unlock(nflow_mutex_t *m) { LeaveCriticalSection(m); }

static inline void nflow_cond_init(nflow_cond_t *c) { InitializeConditionVariable(c); }
static inline void nflow_cond_destroy(nflow_cond_t *c) { (void)c; }
static inline void nflow_cond_wait(nflow_cond_t *c, nflow_mutex_t *m) {
  SleepConditionVariableCS(c, m, INFINITE);
}
static inline void nflow_cond_signal(nflow_cond_t *c) { WakeConditionVariable(c); }
static inline void nflow_cond_broadcast(nflow_cond_t *c) { WakeAllConditionVariable(c); }

static inline int nflow_thread_create(nflow_thread_t *t, void *(*fn)(void *), void *arg) {
  nflow_thread_start_t *s =
      (nflow_thread_start_t *)HeapAlloc(GetProcessHeap(), 0, sizeof(nflow_thread_start_t));
  if (!s) return -1;
  s->fn = fn;
  s->arg = arg;
  *t = CreateThread(NULL, 0, nflow_win_thread_trampoline, s, 0, NULL);
  if (!*t) {
    HeapFree(GetProcessHeap(), 0, s);
    return -1;
  }
  return 0;
}
static inline void nflow_thread_join(nflow_thread_t t) {
  WaitForSingleObject(t, INFINITE);
  CloseHandle(t);
}

#else
#include <pthread.h>

typedef pthread_mutex_t nflow_mutex_t;
typedef pthread_cond_t nflow_cond_t;
typedef pthread_t nflow_thread_t;

static inline void nflow_mutex_init(nflow_mutex_t *m) { pthread_mutex_init(m, NULL); }
static inline void nflow_mutex_destroy(nflow_mutex_t *m) { pthread_mutex_destroy(m); }
static inline void nflow_mutex_lock(nflow_mutex_t *m) { pthread_mutex_lock(m); }
static inline void nflow_mutex_unlock(nflow_mutex_t *m) { pthread_mutex_unlock(m); }

static inline void nflow_cond_init(nflow_cond_t *c) { pthread_cond_init(c, NULL); }
static inline void nflow_cond_destroy(nflow_cond_t *c) { pthread_cond_destroy(c); }
static inline void nflow_cond_wait(nflow_cond_t *c, nflow_mutex_t *m) {
  pthread_cond_wait(c, m);
}
static inline void nflow_cond_signal(nflow_cond_t *c) { pthread_cond_signal(c); }
static inline void nflow_cond_broadcast(nflow_cond_t *c) { pthread_cond_broadcast(c); }

static inline int nflow_thread_create(nflow_thread_t *t, void *(*fn)(void *), void *arg) {
  return pthread_create(t, NULL, fn, arg);
}
static inline void nflow_thread_join(nflow_thread_t t) { pthread_join(t, NULL); }
#endif

#endif /* NFLOW_COMPAT_THREAD_H */
