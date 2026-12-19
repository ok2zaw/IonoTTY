/* dxlog.c — see dxlog.h. GPL-3.0-or-later. */
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include "../port/plat.h"
#endif
#include "dxlog.h"
#include "tci.h"            /* tci_log(): the shared diagnostic log */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define QMAX     100
#define BATCH_MS 150
#define BATCH_N  200
#define DGRAM    1400
#define MSGMAX   512

struct Dxl {
  char   host[128];
  int    port;
  SOCKET s;
  struct sockaddr_storage to;
  int    tolen;
  HANDLE thread, ev;
  volatile LONG stop;
  CRITICAL_SECTION lk;
  char   q[QMAX][MSGMAX];       /* messages, each "CMD|data\n"            */
  int    qh, qn;
  char   txt[BATCH_N * 2 + 8];  /* text not yet in the queue (encoded)    */
  int    ntxt, nchars;
  DWORD  t_first;               /* when the first waiting character came  */
  int    flush_now;
  volatile LONG sent;
  int    last_err;
  int    last_cr;               /* the previous character was CR          */
  int    tx;                    /* the waiting text is transmitted text   */
};

/* with d->lk held: append one message, dropping the oldest when full */
static void q_push(Dxl *d, const char *m) {
  if (d->qn == QMAX) { d->qh = (d->qh + 1) % QMAX; d->qn--; }
  snprintf(d->q[(d->qh + d->qn) % QMAX], MSGMAX, "%s", m);
  d->qn++;
}

/* with d->lk held: the waiting text becomes a TXT message */
static void txt_to_q(Dxl *d) {
  if (!d->ntxt) return;
  char m[MSGMAX];
  snprintf(m, sizeof m, "%s|%.*s\n", d->tx ? "TX" : "TXT", d->ntxt, d->txt);
  q_push(d, m);
  d->ntxt = d->nchars = 0;
}

static void send_dgram(Dxl *d, const char *b, int n) {
  if (!n) return;
  if (sendto(d->s, b, n, 0, (const struct sockaddr *)&d->to, d->tolen) == n) {
    InterlockedIncrement(&d->sent);
    if (d->last_err) { tci_log("DXLog UDP: odesilani zase jde"); d->last_err = 0; }
  } else {
    const int e = WSAGetLastError();
    if (e != d->last_err) {                /* log a change only, never retry */
      char t[64];
      snprintf(t, sizeof t, "DXLog UDP: sendto chyba WSA %d", e);
      tci_log("%s", t);
      OutputDebugStringA(t);
      d->last_err = e;
    }
  }
}

static DWORD WINAPI net(LPVOID arg) {
  Dxl *d = arg;
  static char out[QMAX][MSGMAX];
  for (;;) {
    const int stop = d->stop;
    DWORD wait = BATCH_MS;
    EnterCriticalSection(&d->lk);
    const DWORD now = GetTickCount();
    if (d->ntxt && (d->flush_now || stop || now - d->t_first >= BATCH_MS)) txt_to_q(d);
    d->flush_now = 0;
    int n = 0;
    while (d->qn) {
      memcpy(out[n++], d->q[d->qh], MSGMAX);
      d->qh = (d->qh + 1) % QMAX;
      d->qn--;
    }
    /* the 150 ms timer runs from the first waiting character, here, so the
     * last letters go out even when no further character comes */
    if (d->ntxt) { const DWORD el = now - d->t_first; wait = el >= BATCH_MS ? 1 : BATCH_MS - el; }
    else wait = INFINITE;
    LeaveCriticalSection(&d->lk);
    if (n) {
      char b[DGRAM];
      int bn = 0;
      for (int i = 0; i < n; i++) {
        int m = (int)strlen(out[i]);
        if (m > DGRAM) m = DGRAM;
        if (bn + m > DGRAM) { send_dgram(d, b, bn); bn = 0; }
        memcpy(b + bn, out[i], m);
        bn += m;
      }
      send_dgram(d, b, bn);
    }
    if (stop) break;
    WaitForSingleObject(d->ev, wait);
  }
  return 0;
}

Dxl *dxl_start(const char *host, int port, const char *hello) {
  static int wsa;
  if (!wsa) {
    WSADATA w;
    if (WSAStartup(MAKEWORD(2, 2), &w)) return NULL;
    wsa = 1;
  }
  if (port < 1025 || port > 65535) { tci_log("DXLog UDP: neplatny port %d", port); return NULL; }
  char ps[16];
  snprintf(ps, sizeof ps, "%d", port);
  struct addrinfo hints, *ai = NULL;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_DGRAM;
  if (getaddrinfo(host && *host ? host : "127.0.0.1", ps, &hints, &ai) || !ai) {
    tci_log("DXLog UDP: nelze prelozit adresu '%s'", host ? host : "");
    return NULL;
  }
  Dxl *d = calloc(1, sizeof *d);
  if (!d) { freeaddrinfo(ai); return NULL; }
  snprintf(d->host, sizeof d->host, "%s", host && *host ? host : "127.0.0.1");
  d->port = port;
  d->s = socket(ai->ai_family, SOCK_DGRAM, IPPROTO_UDP);
  memcpy(&d->to, ai->ai_addr, ai->ai_addrlen);
  d->tolen = (int)ai->ai_addrlen;
  freeaddrinfo(ai);
  if (d->s == INVALID_SOCKET) { tci_log("DXLog UDP: socket() chyba WSA %d", WSAGetLastError()); free(d); return NULL; }
  InitializeCriticalSection(&d->lk);
  d->ev = CreateEventW(NULL, FALSE, FALSE, NULL);
  char m[MSGMAX];
  snprintf(m, sizeof m, "HELLO|%s\n", hello ? hello : "IonoTTY");
  q_push(d, m);
  tci_log("DXLog UDP: posilam na %s:%d", d->host, port);
  d->thread = CreateThread(NULL, 0, net, d, 0, NULL);
  SetEvent(d->ev);
  return d;
}

void dxl_stop(Dxl *d) {
  if (!d) return;
  d->stop = 1;
  SetEvent(d->ev);
  WaitForSingleObject(d->thread, 2000);
  CloseHandle(d->thread);
  CloseHandle(d->ev);
  closesocket(d->s);
  DeleteCriticalSection(&d->lk);
  free(d);
}

static void add_char(Dxl *d, int c, int tx) {
  if (!d) return;
  /* CR LF → one new line; CR alone (LF lost in QRN, or a sender that
   * sends CR only) is a new line too, as in the IonoTTY pane (rx_char).
   * Without it QTC lines ran together: "1300 DL1ABC 0151301 OK1XYZ …" */
  if (c == '\r') { d->last_cr = 1; c = '\n'; }
  else if (c == '\n') { if (d->last_cr) { d->last_cr = 0; return; } }
  else d->last_cr = 0;
  if (c != '\n' && (c < 32 || c > 126)) return;  /* ASCII only          */
  EnterCriticalSection(&d->lk);
  if (d->tx != tx) { txt_to_q(d); d->tx = tx; }  /* RX and TX apart      */
  int wake = d->ntxt == 0;                       /* the thread was idle  */
  if (wake) d->t_first = GetTickCount();
  if (c == '\n') { d->txt[d->ntxt++] = '\\'; d->txt[d->ntxt++] = 'n'; d->flush_now = 1; }
  else {
    d->txt[d->ntxt++] = (char)c;
    if (c == ' ') d->flush_now = 1;              /* a word is complete   */
  }
  if (d->flush_now) wake = 1;
  if (++d->nchars >= BATCH_N) { txt_to_q(d); wake = 1; }
  LeaveCriticalSection(&d->lk);
  if (wake) SetEvent(d->ev);
}

void dxl_char(Dxl *d, int c) { add_char(d, c, 0); }
void dxl_tx_char(Dxl *d, int c) { add_char(d, c, 1); }

void dxl_cmd(Dxl *d, const char *cmd, const char *data) {
  if (!d) return;
  char m[MSGMAX];
  snprintf(m, sizeof m, "%s|%s\n", cmd, data ? data : "");
  for (char *p = m + strlen(cmd) + 1; *p && p[1]; p++)
    if (*p == '\r' || *p == '\n') *p = ' ';
  EnterCriticalSection(&d->lk);
  txt_to_q(d);                                   /* keep the order       */
  q_push(d, m);
  LeaveCriticalSection(&d->lk);
  SetEvent(d->ev);
}

unsigned dxl_sent(const Dxl *d) { return d ? (unsigned)d->sent : 0; }
