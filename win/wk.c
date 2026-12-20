/* wk.c — see wk.h. GPL-3.0-or-later. */
#include "wk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ST_OPENING, ST_MINOR, ST_READY };
#define QN 1024                 /* text waiting for room in the keyer   */
#define WK_CHUNK 8              /* bytes written per pass while no XOFF */
#define WK_INFLIGHT 48          /* written, not echoed yet: at most so many */

struct Wk {
  HANDLE h, thread;
  HWND   hwnd;
  UINT   msg;
  volatile LONG stop;
  CRITICAL_SECTION lock;        /* the port writes and everything below */
  int    state;
  DWORD  t_state;               /* when the last open / 00 17 went out  */
  volatile LONG version, minor, ready, status;
  unsigned char q[QN];
  int    qh, qt;
  int    last_cr;
  int    baud100;
  /* after ']': wait for the keyer to go idle */
  int    wait_idle, seen_busy;
  DWORD  t_end, t_poll;
  int    sent_n, echo_n;        /* characters queued / echoed since '[' */
  int    wrote_n;               /* characters written to the keyer      */
  DWORD  t_echo, t_wrote;       /* the last echo / write                */
  int    no_echo;               /* the keyer does not echo: XOFF only   */
};

static void post(Wk *k, WPARAM ev, LPARAM l) { PostMessageW(k->hwnd, k->msg, ev, l); }

static void put_raw(Wk *k, const unsigned char *b, int n) {   /* lock held */
  DWORD w = 0;
  WriteFile(k->h, b, (DWORD)n, &w, NULL);
}

static void host_open(Wk *k) {                                 /* lock held */
  static const unsigned char OPEN[2] = { 0x00, 0x02 };
  PurgeComm(k->h, PURGE_RXCLEAR | PURGE_TXCLEAR);
  put_raw(k, OPEN, 2);
  k->state = ST_OPENING;
  k->t_state = GetTickCount();
}

static void become_ready(Wk *k) {                              /* lock held */
  k->state = ST_READY;
  if (k->version >= 31) InterlockedExchange(&k->ready, 1);
  post(k, WK_EV_OPEN, k->version);
}

static void on_byte(Wk *k, unsigned char c) {                  /* lock held */
  if (k->state == ST_OPENING) {
    if (c >= 0x80) return;        /* a status or pot byte left from before */
    InterlockedExchange(&k->version, c);
    if (c >= 30) {                /* WK3: ask for the minor revision        */
      static const unsigned char MINOR[2] = { 0x00, 0x17 };
      put_raw(k, MINOR, 2);
      k->state = ST_MINOR;
      k->t_state = GetTickCount();
    } else become_ready(k);
    return;
  }
  if (k->state == ST_MINOR && c < 0x80) {
    InterlockedExchange(&k->minor, c);
    become_ready(k);
    return;
  }
  if ((c & 0xE0) == 0xC0) {       /* status: 110x xxxx                      */
    if (c & 0x08) return;         /* WK2 mode: a pushbutton report          */
    if (c & 0x04) k->seen_busy = 1;
    if (k->status != c) { InterlockedExchange(&k->status, c); post(k, WK_EV_STATUS, c); }
    return;
  }
  if (c & 0x80) return;           /* speed pot                              */
  if (k->state != ST_READY) return;
  /* RYMON echo of a keyed character */
  if (c == '\r') return;
  if (c == '\n' || c == '}') { post(k, WK_EV_ECHO, '\n'); return; }
  k->echo_n++;
  k->t_echo = GetTickCount();
  k->no_echo = 0;
  post(k, WK_EV_ECHO, c);
}

static int counted(unsigned char c) { return c != '[' && c != ']' && c != '}'; }

/* the text queue into the keyer while it has room: no XOFF (buffer under
 * 2/3), and, while it echoes, not more than WK_INFLIGHT ahead of the echo,
 * as the status byte comes too late to stop a burst (lock held) */
static void flush(Wk *k) {
  if (k->state != ST_READY || (k->status >= 0 && (k->status & 0x01))) return;
  const DWORD now = GetTickCount();
  if (!k->no_echo && k->wrote_n - k->echo_n >= WK_INFLIGHT &&
      now - (k->t_echo > k->t_wrote ? k->t_echo : k->t_wrote) > 3000)
    k->no_echo = 1;               /* nothing came back: trust XOFF alone    */
  unsigned char b[WK_CHUNK];
  int n = 0;
  while (n < WK_CHUNK && k->qt != k->qh) {
    const unsigned char c = k->q[k->qt];
    if (counted(c) && !k->no_echo && k->wrote_n - k->echo_n >= WK_INFLIGHT) break;
    k->qt = (k->qt + 1) % QN;
    b[n++] = c;
    if (counted(c)) k->wrote_n++;
    if (c == '[') { k->wait_idle = 0; k->seen_busy = 0; }
    if (c == ']') { k->wait_idle = 1; k->t_end = k->t_poll = now; }
  }
  if (n) { put_raw(k, b, n); k->t_wrote = now; }
}

/* after ']': idle once the keyer says it is not busy, it has been busy or
 * has echoed all, and the ']' had time to arrive; at worst 5 s plus the
 * time the unechoed rest would take, counted from the last echo (lock held) */
static void check_idle(Wk *k) {
  if (!k->wait_idle || k->qt != k->qh) return;
  const DWORD now = GetTickCount();
  if (now - k->t_poll >= 250) {   /* ask for the status                     */
    static const unsigned char REQ = 0x15;
    put_raw(k, &REQ, 1);
    k->t_poll = now;
  }
  const int st = (int)k->status;
  const int left = k->sent_n > k->echo_n ? k->sent_n - k->echo_n : 0;
  const double ch_ms = 7500.0 / (k->baud100 > 0 ? k->baud100 / 100.0 : 45.45);
  const int busy_known_idle = st >= 0 && !(st & 0x04);
  if ((busy_known_idle && now - k->t_end >= 300 && (k->seen_busy || !left)) ||
      now - (k->t_echo - k->t_end < 0x80000000u ? k->t_echo : k->t_end) >= 5000 + (DWORD)(left * ch_ms)) {
    k->wait_idle = 0;
    post(k, WK_EV_IDLE, 0);
  }
}

static DWORD WINAPI worker(LPVOID arg) {
  Wk *k = arg;
  unsigned char b[256];
  EnterCriticalSection(&k->lock);
  host_open(k);
  LeaveCriticalSection(&k->lock);
  while (!k->stop) {
    DWORD got = 0;
    if (!ReadFile(k->h, b, sizeof b, &got, NULL)) {
      if (!k->stop) post(k, WK_EV_LOST, 0);
      break;
    }
    EnterCriticalSection(&k->lock);
    for (DWORD i = 0; i < got; i++) on_byte(k, b[i]);
    const DWORD now = GetTickCount();
    if (k->state == ST_OPENING && now - k->t_state > 2000) host_open(k);   /* not there yet */
    if (k->state == ST_MINOR && now - k->t_state > 500) become_ready(k);
    flush(k);
    check_idle(k);
    LeaveCriticalSection(&k->lock);
  }
  return 0;
}

Wk *wk_open(int com, HWND hwnd, UINT msg) {
  wchar_t name[32];
  swprintf(name, 32, L"\\\\.\\COM%d", com);
  HANDLE h = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
  if (h == INVALID_HANDLE_VALUE) return NULL;
  SetupComm(h, 256, 256);
  DCB dcb;
  memset(&dcb, 0, sizeof dcb);
  dcb.DCBlength = sizeof dcb;
  GetCommState(h, &dcb);
  dcb.BaudRate = 1200;
  dcb.ByteSize = 8;
  dcb.Parity = NOPARITY;
  dcb.StopBits = TWOSTOPBITS;
  dcb.fBinary = 1;
  dcb.fParity = 0;
  dcb.fOutxCtsFlow = dcb.fOutxDsrFlow = 0;
  dcb.fDsrSensitivity = 0;
  dcb.fDtrControl = DTR_CONTROL_DISABLE;   /* as WinKeyerMMTY: RTS and DTR low */
  dcb.fRtsControl = RTS_CONTROL_DISABLE;
  dcb.fOutX = dcb.fInX = 0;
  dcb.fNull = 0;
  SetCommState(h, &dcb);
  COMMTIMEOUTS to = { MAXDWORD, 0, 30, 0, 2000 };   /* reads return within 30 ms */
  SetCommTimeouts(h, &to);
  Wk *k = calloc(1, sizeof *k);
  k->h = h;
  k->hwnd = hwnd;
  k->msg = msg;
  k->status = -1;
  k->baud100 = 4545;
  InitializeCriticalSection(&k->lock);
  k->thread = CreateThread(NULL, 0, worker, k, 0, NULL);
  return k;
}

void wk_close(Wk *k) {
  if (!k) return;
  EnterCriticalSection(&k->lock);
  if (k->state == ST_READY && k->version >= 31) {
    static const unsigned char OFF[] = { 0x0A, '\\', 0x00, 0x03 };   /* clear, abort, Admin Close */
    put_raw(k, OFF, sizeof OFF);
  } else if (k->version) {
    static const unsigned char CLOSE[2] = { 0x00, 0x03 };
    put_raw(k, CLOSE, 2);
  }
  LeaveCriticalSection(&k->lock);
  k->stop = 1;
  WaitForSingleObject(k->thread, 1000);
  CloseHandle(k->thread);
  CloseHandle(k->h);
  DeleteCriticalSection(&k->lock);
  free(k);
}

int wk_version(const Wk *k) { return k ? (int)k->version : 0; }
int wk_minor(const Wk *k) { return k ? (int)k->minor : 0; }
int wk_ready(const Wk *k) { return k && k->ready; }
int wk_status(const Wk *k) { return k ? (int)k->status : -1; }

void wk_rtty_bytes(const WkParams *p, unsigned char out[4]) {
  const int b = p->baud100;
  unsigned char p1 = 0x80 | 0x08;              /* RTTY on, RYMON (echo)   */
  p1 |= b <= 4600 ? 0 : b <= 5100 ? 1 : b <= 7600 ? 2 : 3;
  if (p->reverse) p1 |= 0x04;
  if (p->fskmap) p1 |= 0x20;
  unsigned char p2 = 0;
  if (p->diddle) { p1 |= 0x40; if (p->diddle == 2) p2 |= 0x04; }
  if (p->stop15) p2 |= 0x08;                   /* as WinKeyerMMTY          */
  if (p->usos) p2 |= 0x01;
  out[0] = 0x00; out[1] = 0x13; out[2] = p1; out[3] = p2;
}

void wk_rtty(Wk *k, const WkParams *p) {
  if (!k) return;
  unsigned char b[7];
  wk_rtty_bytes(p, b);
  int lead = (p->lead_ms + 5) / 10, tail = (p->tail_ms + 5) / 10;
  if (lead < 0) lead = 0;
  if (lead > 250) lead = 250;
  if (tail < 0) tail = 0;
  if (tail > 250) tail = 250;
  b[4] = 0x04; b[5] = (unsigned char)lead; b[6] = (unsigned char)tail;   /* PTT lead-in / tail */
  EnterCriticalSection(&k->lock);
  k->baud100 = p->baud100;
  if (k->ready) put_raw(k, b, 7);
  LeaveCriticalSection(&k->lock);
}

static void enqueue(Wk *k, unsigned char c) {                  /* lock held */
  const int nx = (k->qh + 1) % QN;
  if (nx == k->qt) return;
  k->q[k->qh] = c;
  k->qh = nx;
}

void wk_begin(Wk *k) {
  if (!k) return;
  EnterCriticalSection(&k->lock);
  enqueue(k, '[');
  k->sent_n = k->echo_n = k->wrote_n = 0;
  k->t_echo = k->t_wrote = GetTickCount();
  k->wait_idle = 0;
  k->last_cr = 0;
  flush(k);
  LeaveCriticalSection(&k->lock);
}

int wk_char(Wk *k, int c) {
  if (!k) return 0;
  int counted = 0;
  EnterCriticalSection(&k->lock);
  if (c == '\r' || c == '\n') {    /* CR LF, CR or LF: one '}' (CR CR LF LTRS) */
    if (!(c == '\n' && k->last_cr)) enqueue(k, '}');
    k->last_cr = c == '\r';
  } else if (c >= ' ') {
    if (c != '[' && c != ']' && c != '\\' && c != '{' && c != '}' && c != '|' && c < 0x7F) {
      enqueue(k, (unsigned char)c);
      k->sent_n++;
      counted = 1;
    }
    k->last_cr = 0;
  }
  flush(k);
  LeaveCriticalSection(&k->lock);
  return counted;
}

void wk_end(Wk *k) {
  if (!k) return;
  EnterCriticalSection(&k->lock);
  enqueue(k, ']');
  flush(k);
  LeaveCriticalSection(&k->lock);
}

void wk_abort(Wk *k) {
  if (!k) return;
  static const unsigned char AB[2] = { 0x0A, '\\' };   /* Clear Buffer, abort RTTY */
  EnterCriticalSection(&k->lock);
  k->qt = k->qh;
  k->wait_idle = 0;
  if (k->ready) put_raw(k, AB, 2);
  LeaveCriticalSection(&k->lock);
}
