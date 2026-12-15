/* fsk.c — see fsk.h. GPL-3.0-or-later. */
#include "fsk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Fsk {
  HANDLE h, thread;
  HWND   hwnd;
  UINT   msg;
  volatile LONG stop;
  volatile LONG ready;
  CRITICAL_SECTION wlock;
  char   line[96];      /* the current line, while it may still be "cmd:" */
  int    nline, at_bol;
  char   banner[96];
  char   text[96];      /* the current non-echo line                      */
  int    ntext, tbad;
  char   cl[128];       /* the whole current line, for the configuration  */
  int    ncl;
  CRITICAL_SECTION clock;
  FskCfg cfg;
};

static void post(Fsk *f, WPARAM ev, LPARAM l) { PostMessageW(f->hwnd, f->msg, ev, l); }

static void flush_line(Fsk *f) {
  for (int i = 0; i < f->nline; i++) post(f, FSK_EV_ECHO, (unsigned char)f->line[i]);
  f->nline = 0;
}

/* A line of the box's configuration dump, e.g. "   PTT lead (ms): 150" */
static void cfg_line(Fsk *f, const char *s) {
  static const struct { const char *key; int which; } K[] = {
    { "Speed (baud):", 0 }, { "mark = logical ", 1 }, { "PTT lead (ms):", 2 }, { "PTT tail (ms):", 3 },
    { "PA lead  (ms):", 4 }, { "PA tail  (ms):", 5 },
  };
  for (unsigned i = 0; i < sizeof K / sizeof K[0]; i++) {
    const char *p = strstr(s, K[i].key);
    if (!p) continue;
    p += strlen(K[i].key);
    while (*p == ' ') p++;
    EnterCriticalSection(&f->clock);
    switch (K[i].which) {
    case 0: { const double b = atof(p); if (b > 10 && b < 1000) f->cfg.baud100 = (int)(b * 100 + 0.5); break; }
    case 1: f->cfg.mark_high = !strncmp(p, "HIGH", 4) ? 1 : !strncmp(p, "LOW", 3) ? 0 : f->cfg.mark_high; break;
    default: {
      if (*p < '0' || *p > '9') break;
      const int v = atoi(p);
      int *d[4] = { &f->cfg.ptt_lead, &f->cfg.ptt_tail, &f->cfg.pa_lead, &f->cfg.pa_tail };
      *d[K[i].which - 2] = v;
    }
    }
    f->cfg.serial++;
    LeaveCriticalSection(&f->clock);
    post(f, FSK_EV_CFG, 0);
    return;
  }
}

/* One byte from the box. "cmd:" at the start of a line = PTT is off. */
static void on_byte(Fsk *f, unsigned char c) {
  static const char CMD[] = "cmd:";
  if (c == '\n' || c == '\r') {
    f->cl[f->ncl] = 0;
    if (f->ncl) cfg_line(f, f->cl);
    f->ncl = 0;
    if (f->nline == 4 && !memcmp(f->line, CMD, 4)) {
      f->nline = 0;
      if (!f->ready) { f->ready = 1; post(f, FSK_EV_OPEN, 0); }
      post(f, FSK_EV_RX, 0);
    } else {
      flush_line(f);
      post(f, FSK_EV_ECHO, c);
    }
    if (!f->tbad && f->ntext >= 7) { memcpy(f->banner, f->text, f->ntext); f->banner[f->ntext] = 0; }
    f->ntext = 0;
    f->tbad = 0;
    f->at_bol = 1;
    return;
  }
  if (f->ncl < (int)sizeof f->cl - 1) f->cl[f->ncl++] = (char)c;
  /* remember a line that starts "TinyFSK" (the version banner) */
  if (!f->tbad && f->ntext < (int)sizeof f->text - 1 && c >= 32 && c < 127 &&
      (f->ntext >= 7 || c == (unsigned char)"TinyFSK"[f->ntext]))
    f->text[f->ntext++] = (char)c;
  else f->tbad = 1;
  if (f->at_bol && f->nline < 4 && c == (unsigned char)CMD[f->nline]) {
    f->line[f->nline++] = (char)c;
    return;
  }
  flush_line(f);
  f->at_bol = 0;
  post(f, FSK_EV_ECHO, c);
}

static DWORD WINAPI reader(LPVOID arg) {
  Fsk *f = arg;
  unsigned char b[256];
  while (!f->stop) {
    DWORD got = 0;
    if (!ReadFile(f->h, b, sizeof b, &got, NULL)) {
      if (!f->stop) post(f, FSK_EV_LOST, 0);
      break;
    }
    for (DWORD i = 0; i < got; i++) on_byte(f, b[i]);
  }
  return 0;
}

Fsk *fsk_open(int com, HWND hwnd, UINT msg) {
  wchar_t name[32];
  swprintf(name, 32, L"\\\\.\\COM%d", com);
  HANDLE h = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
  if (h == INVALID_HANDLE_VALUE) return NULL;
  DCB dcb;
  memset(&dcb, 0, sizeof dcb);
  dcb.DCBlength = sizeof dcb;
  GetCommState(h, &dcb);
  dcb.BaudRate = 9600;
  dcb.ByteSize = 8;
  dcb.Parity = NOPARITY;
  dcb.StopBits = ONESTOPBIT;
  dcb.fBinary = 1;
  dcb.fParity = 0;
  dcb.fOutxCtsFlow = dcb.fOutxDsrFlow = 0;
  dcb.fDtrControl = DTR_CONTROL_ENABLE;
  dcb.fRtsControl = RTS_CONTROL_ENABLE;
  dcb.fOutX = dcb.fInX = 0;
  dcb.fNull = 0;
  SetCommState(h, &dcb);
  COMMTIMEOUTS to = { MAXDWORD, 0, 30, 0, 500 };   /* reads return within 30 ms */
  SetCommTimeouts(h, &to);
  Fsk *f = calloc(1, sizeof *f);
  f->h = h;
  f->hwnd = hwnd;
  f->msg = msg;
  f->at_bol = 1;
  InitializeCriticalSection(&f->wlock);
  InitializeCriticalSection(&f->clock);
  f->cfg.baud100 = f->cfg.mark_high = -1;
  f->cfg.ptt_lead = f->cfg.ptt_tail = f->cfg.pa_lead = f->cfg.pa_tail = -1;
  f->thread = CreateThread(NULL, 0, reader, f, 0, NULL);
  return f;
}

void fsk_close(Fsk *f) {
  if (!f) return;
  f->stop = 1;
  WaitForSingleObject(f->thread, 1000);
  CloseHandle(f->thread);
  CloseHandle(f->h);
  DeleteCriticalSection(&f->wlock);
  DeleteCriticalSection(&f->clock);
  free(f);
}

int fsk_write(Fsk *f, const char *s, int n) {
  if (!f) return 0;
  DWORD put = 0;
  EnterCriticalSection(&f->wlock);
  WriteFile(f->h, s, (DWORD)n, &put, NULL);
  LeaveCriticalSection(&f->wlock);
  return (int)put;
}

int fsk_ready(const Fsk *f) { return f && f->ready; }
const char *fsk_banner(const Fsk *f) { return f ? f->banner : ""; }

void fsk_cfg(Fsk *f, FskCfg *out) {
  if (!f) {
    const FskCfg none = { -1, -1, -1, -1, -1, -1, 0 };
    *out = none;
    return;
  }
  EnterCriticalSection(&f->clock);
  *out = f->cfg;
  LeaveCriticalSection(&f->clock);
}
