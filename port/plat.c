/* plat.c — see plat.h. GPL-3.0-or-later. */
#ifndef _WIN32
#include "plat.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>
#include <time.h>

struct PlatObj {
  int kind;                 /* 1 thread, 2 event */
  pthread_t th;
  DWORD (*fn)(LPVOID);
  LPVOID arg;
  pthread_mutex_t mu;
  pthread_cond_t cv;
  int set, manual;
};

void InitializeCriticalSection(CRITICAL_SECTION *c) {
  pthread_mutexattr_t a;
  pthread_mutexattr_init(&a);
  pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);   /* as Windows' */
  pthread_mutex_init(c, &a);
  pthread_mutexattr_destroy(&a);
}

static void *thread_main(void *p) {
  HANDLE h = p;
  h->fn(h->arg);
  return NULL;
}

HANDLE CreateThread(void *sa, size_t stack, DWORD (*fn)(LPVOID), LPVOID arg, DWORD flags, DWORD *id) {
  (void)sa; (void)stack; (void)flags;
  HANDLE h = calloc(1, sizeof *h);
  if (!h) return NULL;
  h->kind = 1;
  h->fn = fn;
  h->arg = arg;
  if (pthread_create(&h->th, NULL, thread_main, h)) { free(h); return NULL; }
  if (id) *id = 0;
  return h;
}

HANDLE CreateEventW(void *sa, BOOL manual, BOOL initial, const void *name) {
  (void)sa; (void)name;
  HANDLE h = calloc(1, sizeof *h);
  if (!h) return NULL;
  h->kind = 2;
  h->manual = manual;
  h->set = initial;
  pthread_mutex_init(&h->mu, NULL);
  pthread_cond_init(&h->cv, NULL);
  return h;
}

BOOL SetEvent(HANDLE h) {
  if (!h || h->kind != 2) return FALSE;
  pthread_mutex_lock(&h->mu);
  h->set = 1;
  pthread_cond_broadcast(&h->cv);
  pthread_mutex_unlock(&h->mu);
  return TRUE;
}

DWORD WaitForSingleObject(HANDLE h, DWORD ms) {
  if (!h) return 0xFFFFFFFFu;
  if (h->kind == 1) {          /* the threads here all end when told to stop */
    if (h->th) { pthread_join(h->th, NULL); h->th = 0; }
    return 0;
  }
  pthread_mutex_lock(&h->mu);
  int r = 0;
  if (ms == INFINITE) {
    while (!h->set) pthread_cond_wait(&h->cv, &h->mu);
  } else {
    struct timespec ts;
    struct timeval tv;
    gettimeofday(&tv, NULL);
    long long ns = (long long)tv.tv_usec * 1000 + (long long)(ms % 1000) * 1000000;
    ts.tv_sec = tv.tv_sec + ms / 1000 + (time_t)(ns / 1000000000);
    ts.tv_nsec = (long)(ns % 1000000000);
    while (!h->set && r == 0) r = pthread_cond_timedwait(&h->cv, &h->mu, &ts);
  }
  const int got = h->set;
  if (got && !h->manual) h->set = 0;
  pthread_mutex_unlock(&h->mu);
  return got ? 0 : 0x102;     /* WAIT_OBJECT_0 / WAIT_TIMEOUT */
}

BOOL CloseHandle(HANDLE h) {
  if (!h) return FALSE;
  if (h->kind == 1 && h->th) pthread_detach(h->th);
  if (h->kind == 2) { pthread_mutex_destroy(&h->mu); pthread_cond_destroy(&h->cv); }
  free(h);
  return TRUE;
}

DWORD GetTickCount(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (DWORD)((uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u);
}

void Sleep(DWORD ms) {
  struct timespec ts = { (time_t)(ms / 1000), (long)(ms % 1000) * 1000000L };
  nanosleep(&ts, NULL);
}

void OutputDebugStringA(const char *s) {
  if (getenv("IONOTTY_DEBUG")) fprintf(stderr, "%s\n", s);
}

void GetLocalTime(SYSTEMTIME *st) {
  struct timeval tv;
  gettimeofday(&tv, NULL);
  struct tm tm;
  time_t t = tv.tv_sec;
  localtime_r(&t, &tm);
  st->wYear = tm.tm_year + 1900; st->wMonth = tm.tm_mon + 1; st->wDayOfWeek = tm.tm_wday;
  st->wDay = tm.tm_mday; st->wHour = tm.tm_hour; st->wMinute = tm.tm_min; st->wSecond = tm.tm_sec;
  st->wMilliseconds = (int)(tv.tv_usec / 1000);
}

int ioctlsocket(SOCKET s, long cmd, u_long *arg) {
  int v = (int)*arg;
  return ioctl(s, (unsigned long)cmd, &v);
}
#endif
