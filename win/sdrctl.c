/* sdrctl.c — see sdrctl.h. GPL-3.0-or-later. */
#include <winsock2.h>
#include <ws2tcpip.h>
#include "sdrctl.h"
#include "tci.h"              /* the shared log */

#include <stdio.h>
#include <string.h>

static const char MAGIC[] = "IONOSDR1;";
#define NMAGIC ((int)sizeof MAGIC - 1)
static SOCKET g_s = INVALID_SOCKET;
static struct sockaddr_in g_from;

int sdrctl_start(HWND hwnd, UINT msg) {
  WSADATA w;
  if (g_s != INVALID_SOCKET || WSAStartup(MAKEWORD(2, 2), &w)) return 0;
  for (int port = SDRCTL_PORT; port <= SDRCTL_PORT + 1; port++) {
    g_s = socket(AF_INET, SOCK_DGRAM, 0);
    if (g_s == INVALID_SOCKET) return 0;
    int one = 1;
    setsockopt(g_s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&one, sizeof one);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);   /* this computer only: it moves the receiver */
    a.sin_port = htons((unsigned short)port);
    if (bind(g_s, (struct sockaddr *)&a, sizeof a) == 0 && WSAAsyncSelect(g_s, hwnd, msg, FD_READ) == 0) {
      tci_log("SDR: okno v DXLogu me ovlada na UDP portu %d", port);
      return port;
    }
    closesocket(g_s);
    g_s = INVALID_SOCKET;
  }
  tci_log("SDR: UDP porty %d a %d pro okno v DXLogu jsou obsazene", SDRCTL_PORT, SDRCTL_PORT + 1);
  return 0;
}

void sdrctl_stop(void) {
  if (g_s != INVALID_SOCKET) closesocket(g_s);
  g_s = INVALID_SOCKET;
}

int sdrctl_read(char *text, int max) {
  char b[1024];
  if (g_s == INVALID_SOCKET) return 0;
  for (int i = 0; i < 64; i++) {
    int fl = sizeof g_from;
    const int k = recvfrom(g_s, b, sizeof b - 1, 0, (struct sockaddr *)&g_from, &fl);
    if (k == SOCKET_ERROR) {
      if (WSAGetLastError() == WSAECONNRESET) continue;     /* an answer to a window just closed */
      return 0;
    }
    b[k] = 0;
    if (k < NMAGIC || memcmp(b, MAGIC, NMAGIC)) continue;
    snprintf(text, (size_t)max, "%.*s", max - 1, b + NMAGIC);
    return 1;
  }
  return 0;
}

void sdrctl_answer(const char *text) {
  char b[1024];
  if (g_s == INVALID_SOCKET) return;
  const int n = snprintf(b, sizeof b, "%s%.900s", MAGIC, text);
  sendto(g_s, b, n, 0, (struct sockaddr *)&g_from, sizeof g_from);
}

int sdrctl_get(const char *t, const char *key, char *val, int max) {
  const size_t n = strlen(key);
  while (t && *t) {
    if (!strncmp(t, key, n) && t[n] == '=') {
      int i = 0;
      for (t += n + 1; *t && *t != ';' && i < max - 1; ) val[i++] = *t++;
      val[i] = 0;
      return 1;
    }
    t = strchr(t, ';');
    if (t) t++;
  }
  return 0;
}
