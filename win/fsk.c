/* fsk.c — see fsk.h. GPL-3.0-or-later. */
#include "fsk.h"
#include "../core/tx.h"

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
  /* serial FSK (fsk_open_serial): box emulator in its own thread */
  int    serial;
  HANDLE wake;          /* auto-reset: fsk_write() put bytes in q          */
  char   q[4096];       /* box protocol bytes, written by fsk_write()      */
  int    qh, qt;        /* under wlock                                      */
  volatile LONG baud100, lead_ms, tail_ms, ptt_line;
  volatile LONG begins; /* '[' written by fsk_write()                      */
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

/* ---- serial FSK: the box protocol emulated on a plain UART ------------- */

static double now_s(void) {
  static LARGE_INTEGER fq;
  LARGE_INTEGER c;
  if (!fq.QuadPart) QueryPerformanceFrequency(&fq);
  QueryPerformanceCounter(&c);
  return (double)c.QuadPart / (double)fq.QuadPart;
}

/* 45.45 Bd is asked for as 45, as MMTTY does; the microHAM Router and most
 * FSK-capable UART drivers take 45 to mean 45.45. */
static int set_line(Fsk *f, int baud100) {
  DCB dcb;
  memset(&dcb, 0, sizeof dcb);
  dcb.DCBlength = sizeof dcb;
  if (!GetCommState(f->h, &dcb)) return 0;
  dcb.BaudRate = (DWORD)(baud100 / 100);
  dcb.ByteSize = 5;
  dcb.Parity = NOPARITY;
  dcb.StopBits = ONE5STOPBITS;
  dcb.fBinary = 1;
  dcb.fParity = 0;
  dcb.fOutxCtsFlow = dcb.fOutxDsrFlow = 0;
  dcb.fDsrSensitivity = 0;
  dcb.fDtrControl = DTR_CONTROL_DISABLE;
  dcb.fRtsControl = RTS_CONTROL_DISABLE;
  dcb.fOutX = dcb.fInX = 0;
  dcb.fNull = 0;
  dcb.fAbortOnError = 0;
  return SetCommState(f->h, &dcb) != 0;
}

static void set_ptt(Fsk *f, int on) {
  const int l = (int)f->ptt_line;
  if (l == 0 || l == 2) EscapeCommFunction(f->h, on ? SETRTS : CLRRTS);
  if (l == 1 || l == 2) EscapeCommFunction(f->h, on ? SETDTR : CLRDTR);
}

/* the driver has nothing left to send (a virtual port may report this as
 * soon as its router took the bytes; the tail covers the rest) */
static int tx_empty(Fsk *f) {
  COMSTAT cs;
  DWORD err = 0;
  if (!ClearCommError(f->h, &err, &cs)) return 1;
  return cs.cbOutQue == 0;
}

#define FSK_CLEAR 0x18

static int q_empty(Fsk *f) {
  EnterCriticalSection(&f->wlock);
  const int e = f->qt == f->qh;
  LeaveCriticalSection(&f->wlock);
  return e;
}

static DWORD WINAPI serial_worker(LPVOID arg) {
  Fsk *f = arg;
  RttyTx *rtx = rtx_new(TX_USOS_MMTTY);
  int ptt = 0, ending = 0, tilde = 0, mute = 0;
  LONG begins = 0;                      /* '[' handled                      */
  int line100 = 0;                      /* the speed the port is set to     */
  double ct = 7.5 / 45.45;              /* one character: 1 + 5 + 1.5 bits  */
  double air_free = 0;                  /* when the last written char ends  */
  double not_before = 0;                /* PTT lead                         */
  char in[512];

  while (!f->stop) {
    WaitForSingleObject(f->wake, 4);
    int n = 0;
    EnterCriticalSection(&f->wlock);
    while (f->qt != f->qh && n < (int)sizeof in) { in[n++] = f->q[f->qt]; f->qt = (f->qt + 1) % (int)sizeof f->q; }
    LeaveCriticalSection(&f->wlock);

    double t = now_s();
    for (int i = 0; i < n; i++) {
      const unsigned char b = (unsigned char)in[i];
      if (tilde) { tilde = 0; continue; }   /* box settings: not used here */
      switch (b) {
      case '[':
        begins++;
        mute = 0;
        if (!ptt) {
          const int baud100 = (int)f->baud100;
          if (baud100 != line100) {
            if (!set_line(f, baud100)) {  /* no such speed: do not key at all */
              line100 = 0;
              mute = 1;
              rtx_clear(rtx);
              post(f, FSK_EV_RX, begins);
              break;
            }
            line100 = baud100;
          }
          ct = 7.5 / (baud100 / 100.0);
          rtx_begin(rtx);
          set_ptt(f, 1);
          ptt = 1;
          not_before = t + f->lead_ms / 1000.0;
          air_free = not_before;
        }
        ending = 0;
        break;
      case ']':
        if (ptt) ending = 1;
        break;
      case '\\':                        /* abort: drop the text and PTT now */
        rtx_clear(rtx);
        PurgeComm(f->h, PURGE_TXABORT | PURGE_TXCLEAR);
        if (ptt) { set_ptt(f, 0); ptt = 0; post(f, FSK_EV_RX, begins); }
        ending = 0;
        break;
      case FSK_CLEAR:                    /* drop the text, PTT stays         */
        rtx_clear(rtx);
        break;
      case '~':
        tilde = 1;
        break;
      default:
        if (!mute) rtx_put(rtx, b);
        break;
      }
    }
    if (!ptt) continue;

    /* keep the port about one character ahead of the air, so an abort or
     * new text takes effect at once. While ending, text that still comes
     * before PTT drops goes out too, instead of waiting for the next TX. */
    int idle = 0;
    char e;
    if (rtx_report(rtx, &e)) post(f, FSK_EV_ECHO, (unsigned char)e);
    t = now_s();
    while (t >= not_before && air_free - t < ct + 0.02) {
      int a = 0;
      const int code = rtx_next_code(rtx, ending, &a);
      if (code < 0) { idle = 1; break; }
      const unsigned char by = (unsigned char)(code & 0x1F);
      DWORD put = 0;
      if (!WriteFile(f->h, &by, 1, &put, NULL) || put != 1) {
        set_ptt(f, 0); ptt = 0;
        rtx_clear(rtx);
        post(f, FSK_EV_LOST, 0);
        break;
      }
      air_free = (air_free > t ? air_free : t) + ct;
      if (rtx_report(rtx, &e)) post(f, FSK_EV_ECHO, (unsigned char)e);
      t = now_s();
    }
    if (ptt && idle && t >= air_free + f->tail_ms / 1000.0 && tx_empty(f) && q_empty(f)) {
      set_ptt(f, 0);
      ptt = 0;
      post(f, FSK_EV_RX, begins);
    }
  }
  if (ptt) set_ptt(f, 0);
  rtx_free(rtx);
  return 0;
}

Fsk *fsk_open_serial(int com, HWND hwnd, UINT msg) {
  wchar_t name[32];
  swprintf(name, 32, L"\\\\.\\COM%d", com);
  HANDLE h = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
  if (h == INVALID_HANDLE_VALUE) return NULL;
  Fsk *f = calloc(1, sizeof *f);
  f->h = h;
  f->hwnd = hwnd;
  f->msg = msg;
  f->serial = 1;
  f->baud100 = 4545;
  f->lead_ms = 100;
  f->tail_ms = 50;
  f->ptt_line = 0;
  if (!set_line(f, 4545)) { CloseHandle(h); free(f); return NULL; }
  set_ptt(f, 0);
  COMMTIMEOUTS to = { MAXDWORD, 0, 0, 0, 500 };     /* writes: at most 0.5 s */
  SetCommTimeouts(h, &to);
  snprintf(f->banner, sizeof f->banner, "serial FSK 5N1.5");
  f->ready = 1;
  InitializeCriticalSection(&f->wlock);
  InitializeCriticalSection(&f->clock);    /* fsk_close/fsk_cfg use it; no box config here */
  f->cfg.baud100 = f->cfg.mark_high = -1;
  f->cfg.ptt_lead = f->cfg.ptt_tail = f->cfg.pa_lead = f->cfg.pa_tail = -1;
  f->wake = CreateEventW(NULL, FALSE, FALSE, NULL);
  f->thread = CreateThread(NULL, 0, serial_worker, f, 0, NULL);
  post(f, FSK_EV_OPEN, 0);
  return f;
}

void fsk_serial_params(Fsk *f, double baud, int lead_ms, int tail_ms, int ptt_line) {
  if (!f || !f->serial) return;
  int b = (int)(baud * 100 + 0.5);
  b = b <= 4600 ? 4545 : b <= 5100 ? 5000 : b <= 7600 ? 7500 : 10000;
  InterlockedExchange(&f->baud100, b);
  InterlockedExchange(&f->lead_ms, lead_ms < 0 ? 0 : lead_ms > 2000 ? 2000 : lead_ms);
  InterlockedExchange(&f->tail_ms, tail_ms < 0 ? 0 : tail_ms > 2000 ? 2000 : tail_ms);
  InterlockedExchange(&f->ptt_line, ptt_line < 0 || ptt_line > 2 ? 0 : ptt_line);
}

void fsk_clear(Fsk *f) {
  const char c = FSK_CLEAR;
  if (f && f->serial) fsk_write(f, &c, 1);
}

int fsk_rx_stale(const Fsk *f, LPARAM l) { return f && f->serial && (LONG)l != f->begins; }

void fsk_close(Fsk *f) {
  if (!f) return;
  f->stop = 1;
  if (f->wake) SetEvent(f->wake);
  if (WaitForSingleObject(f->thread, 1000) != WAIT_OBJECT_0) {
    CancelSynchronousIo(f->thread);     /* a driver that sits on a write    */
    if (WaitForSingleObject(f->thread, 1000) != WAIT_OBJECT_0) {
      if (f->serial) set_ptt(f, 0);
      return;                           /* it still uses f: leave it to it  */
    }
  }
  CloseHandle(f->thread);
  if (f->serial) set_ptt(f, 0);
  CloseHandle(f->h);
  if (f->wake) CloseHandle(f->wake);
  DeleteCriticalSection(&f->wlock);
  DeleteCriticalSection(&f->clock);
  free(f);
}

int fsk_write(Fsk *f, const char *s, int n) {
  if (!f) return 0;
  if (f->serial) {
    int put = 0;
    EnterCriticalSection(&f->wlock);
    while (put < n && (f->qh + 1) % (int)sizeof f->q != f->qt) {
      if (s[put] == '[') f->begins++;
      f->q[f->qh] = s[put++];
      f->qh = (f->qh + 1) % (int)sizeof f->q;
    }
    LeaveCriticalSection(&f->wlock);
    SetEvent(f->wake);
    return put;
  }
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
