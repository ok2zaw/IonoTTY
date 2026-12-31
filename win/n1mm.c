/* n1mm.c — see n1mm.h. GPL-3.0-or-later. */
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include "../port/plat.h"
#endif
#include "n1mm.h"
#include "tci.h"              /* the shared log */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define QUIET 25000           /* two of N1MM's 10 s, and some            */
static const char ASK[] = "IonoTTY: RadioInfo please";

struct N1mm {
  int    port;
  HWND   hwnd;
  UINT   msg;
  HANDLE thread;
  volatile LONG stop, state;
};

/* the number in <tag>…</tag>, -1 if there is none */
static long long num(const char *x, const char *tag) {
  char t[32];
  snprintf(t, sizeof t, "<%s>", tag);
  const char *p = strstr(x, t);
  if (!p) return -1;
  p += strlen(t);
  while (*p == ' ' || *p == '\r' || *p == '\n' || *p == '\t') p++;
  if (*p < '0' || *p > '9') return -1;
  return strtoll(p, NULL, 10);
}

int n1mm_parse(const char *x, int *radio, long *hz) {
  if (!strstr(x, "<RadioInfo>") && !strstr(x, "<RadioInfo ")) return 0;
  const long long r = num(x, "RadioNr"), f = num(x, "Freq");
  if (r < 1 || r > 2 || f < 1000 || f > 100000000) return 0;
  *radio = (int)r;
  *hz = (long)(f * 10);
  return 1;
}

static int same(const struct sockaddr_in *a, const struct sockaddr_in *b) {
  return a->sin_addr.s_addr == b->sin_addr.s_addr && a->sin_port == b->sin_port;
}

static DWORD WINAPI net(LPVOID arg) {
  N1mm *t = arg;
  int said = -1;
  while (!t->stop) {
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s == INVALID_SOCKET) { Sleep(500); continue; }
    struct sockaddr_in a, first;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons((unsigned short)t->port);
    first = a;
    first.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
#ifdef _WIN32
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&one, sizeof one);
#endif
    const int own = bind(s, (struct sockaddr *)&a, sizeof a) == 0;
    if (!own) {
      a.sin_port = 0;
      a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
      if (bind(s, (struct sockaddr *)&a, sizeof a) != 0) { closesocket(s); Sleep(500); continue; }
    }
    if (own != said) {
      tci_log(own ? "N1MM: posloucham na UDP portu %d" : "N1MM: port %d uz ma jiny program, ptam se ho (druhe okno IonoTTY?)", t->port);
      said = own;
    }
    struct sockaddr_in src, guest;             /* N1MM's sender; the other IonoTTY */
    memset(&src, 0, sizeof src);
    memset(&guest, 0, sizeof guest);
    char last[2][1500] = { "", "" };           /* each radio's last packet, for a newcomer */
    long hz[2] = { 0, 0 };
    DWORD t0 = GetTickCount(), t_rx = t0, t_ask = t0 - 5000, t_guest = 0;
    int heard = 0;
    while (!t->stop) {
      const DWORD now = GetTickCount();
      if (!own && now - t_ask >= 2000) {
        sendto(s, ASK, sizeof ASK, 0, (struct sockaddr *)&first, sizeof first);
        t_ask = now;
      }
      if (now - t_rx > QUIET) {
        if (heard) tci_log("N1MM: pakety RadioInfo prestaly chodit");
        heard = 0;
        src.sin_addr.s_addr = 0;
        t_rx = now;
        t->state = 0;
      }
      if (!own && now - t0 > 6000 && !heard) t->state = 2;
      if (!own && now - (heard ? t_rx : t0) > 12000) break;   /* is the port free by now? */
      fd_set r;
      FD_ZERO(&r);
      FD_SET(s, &r);
      struct timeval tv = { 0, 200000 };
      if (select((int)s + 1, &r, NULL, NULL, &tv) <= 0) continue;
      char b[8192];
      struct sockaddr_in f;
      socklen_t fl = sizeof f;
      const int k = (int)recvfrom(s, b, sizeof b - 1, 0, (struct sockaddr *)&f, &fl);
      if (k <= 0) { if (k < 0) Sleep(5); continue; }
      b[k] = 0;
      if (own && k == (int)sizeof ASK && !memcmp(b, ASK, sizeof ASK)) {
        if (f.sin_addr.s_addr != htonl(INADDR_LOOPBACK)) continue;
        const int fresh = !t_guest || !same(&f, &guest);
        guest = f;
        t_guest = now | 1;
        if (fresh)
          for (int i = 0; i < 2; i++)
            if (last[i][0]) sendto(s, last[i], (int)strlen(last[i]), 0, (struct sockaddr *)&guest, sizeof guest);
        continue;
      }
      if (!own && !same(&f, &first)) continue;
      int nr;
      long v;
      if (!n1mm_parse(b, &nr, &v)) continue;
      /* a subnet broadcast may bring other stations' radios too: keep to one computer */
      if (own && src.sin_addr.s_addr && src.sin_addr.s_addr != f.sin_addr.s_addr) continue;
      if (!heard) tci_log("N1MM: RadioInfo z %s, radio %d na %ld Hz", inet_ntoa(f.sin_addr), nr, v);
      src = f;
      heard = 1;
      t_rx = now;
      t->state = 1;
      if (own) {
        if (k < (int)sizeof last[0]) memcpy(last[nr - 1], b, (size_t)k + 1);
        if (t_guest && (LONG)(now - t_guest) < 6000) sendto(s, b, k, 0, (struct sockaddr *)&guest, sizeof guest);
      }
      if (v != hz[nr - 1]) {
        hz[nr - 1] = v;
        PostMessageW(t->hwnd, t->msg, (WPARAM)nr, (LPARAM)v);
      }
    }
    closesocket(s);
  }
  return 0;
}

N1mm *n1mm_start(int port, HWND hwnd, UINT msg) {
  static int wsa;
  if (!wsa) {
    WSADATA w;
    if (WSAStartup(MAKEWORD(2, 2), &w)) return NULL;
    wsa = 1;
  }
  N1mm *t = calloc(1, sizeof *t);
  if (!t) return NULL;
  t->port = port;
  t->hwnd = hwnd;
  t->msg = msg;
  tci_log("--- N1MM start: UDP %d ---", port);         /* also readies the log before the thread */
  t->thread = CreateThread(NULL, 0, net, t, 0, NULL);
  if (!t->thread) { free(t); return NULL; }
  return t;
}
void n1mm_stop(N1mm *t) {
  if (!t) return;
  t->stop = 1;
  WaitForSingleObject(t->thread, INFINITE);
  CloseHandle(t->thread);
  free(t);
}
int n1mm_state(const N1mm *t) { return t ? t->state : 0; }
