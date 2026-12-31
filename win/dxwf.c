/* dxwf.c — see dxwf.h. GPL-3.0-or-later. */
#include <winsock2.h>
#include <ws2tcpip.h>
#include "dxwf.h"
#include "tci.h"            /* tci_log(): the shared diagnostic log */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Dxwf {
  SOCKET   s;
  uint32_t seq;
  int      last_err;
};

Dxwf *dxwf_start(const char *host, int port) {
  static int wsa;
  if (!wsa) {
    WSADATA w;
    if (WSAStartup(MAKEWORD(2, 2), &w)) return NULL;
    wsa = 1;
  }
  if (!host || !*host) host = "127.0.0.1";
  char ps[16];
  snprintf(ps, sizeof ps, "%d", port);
  struct addrinfo hints, *ai = NULL;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_DGRAM;
  if (getaddrinfo(host, ps, &hints, &ai) || !ai) {
    tci_log("DXLog waterfall UDP: nelze prelozit adresu '%s'", host);
    return NULL;
  }
  Dxwf *d = calloc(1, sizeof *d);
  if (!d) { freeaddrinfo(ai); return NULL; }
  d->s = socket(ai->ai_family, SOCK_DGRAM, IPPROTO_UDP);
  if (d->s != INVALID_SOCKET) {
    /* called from the GUI thread: a full buffer drops the row, never waits */
    u_long nb = 1;
    ioctlsocket(d->s, FIONBIO, &nb);
    if (connect(d->s, ai->ai_addr, (int)ai->ai_addrlen)) { closesocket(d->s); d->s = INVALID_SOCKET; }
  }
  freeaddrinfo(ai);
  if (d->s == INVALID_SOCKET) {
    tci_log("DXLog waterfall UDP: socket chyba WSA %d", WSAGetLastError());
    free(d);
    return NULL;
  }
  tci_log("DXLog waterfall UDP: posilam na %s:%d", host, port);
  return d;
}

void dxwf_stop(Dxwf *d) {
  if (!d) return;
  closesocket(d->s);
  free(d);
}

static void put16(uint8_t *b, unsigned v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *b, uint32_t v) { put16(b, v & 0xffff); put16(b + 2, v >> 16); }
static void putf(uint8_t *b, double v) { const float f = (float)v; uint32_t u; memcpy(&u, &f, 4); put32(b, u); }

void dxwf_row(Dxwf *d, const DxwfRow *r, const float *v, int n) {
  if (!d || n < 2) return;
  if (n > DXWF_MAX) n = DXWF_MAX;
  uint8_t b[DXWF_HDR + DXWF_MAX];
  const double step = 0.5, base = r->floor_db - 25.0;   /* 25 dB under the noise .. 102 over */
  memcpy(b, "IWF1", 4);
  put16(b + 4, DXWF_HDR);
  put16(b + 6, r->flags);
  put32(b + 8, d->seq++);
  putf(b + 12, r->f0);       putf(b + 16, r->df);
  putf(b + 20, r->view_f0);  putf(b + 24, r->view_bw);
  putf(b + 28, r->mark);     putf(b + 32, r->space);
  putf(b + 36, r->baud);
  putf(b + 40, base);        putf(b + 44, step);
  putf(b + 48, r->floor_db);
  putf(b + 52, r->div_db);   putf(b + 56, r->lo_db);
  put16(b + 60, (unsigned)n); put16(b + 62, 0);
  uint64_t u;
  memcpy(&u, &r->vfo, 8);
  put32(b + 64, (uint32_t)u); put32(b + 68, (uint32_t)(u >> 32));
  for (int i = 0; i < n; i++) {
    const double q = (v[i] / r->units_per_db - base) / step + 0.5;
    b[DXWF_HDR + i] = q <= 0 ? 0 : q >= 255 ? 255 : (uint8_t)q;
  }
  if (send(d->s, (const char *)b, DXWF_HDR + n, 0) == SOCKET_ERROR) {
    const int e = WSAGetLastError();
    /* no window open yet (port unreachable) or a full buffer: normal */
    if (e != d->last_err && e != WSAECONNRESET && e != WSAECONNREFUSED && e != WSAEWOULDBLOCK)
      tci_log("DXLog waterfall UDP: send chyba WSA %d", e);
    d->last_err = e;
  } else {
    d->last_err = 0;
  }
}
