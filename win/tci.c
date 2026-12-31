/* tci.c — see tci.h. Minimal RFC 6455 client over Winsock.
 * GPL-3.0-or-later. */
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include "../port/plat.h"
#endif
#include "tci.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TCI_RX_AUDIO 1
#define TCI_TX_AUDIO 2
#define TCI_TX_CHRONO 3
#define HDR 64
#define NCMDN 64

/* ---- diagnostic log (0.7.1): a ring of lines shared by all instances ---- */
#define LOG_LINES 800
static CRITICAL_SECTION g_lk;
static int   g_lk_init;
static char *g_log[LOG_LINES];
static int   g_lhead, g_lcount;
static volatile LONG g_lserial;

static void lk_init(void) {
  if (!g_lk_init) { InitializeCriticalSection(&g_lk); g_lk_init = 1; }
}

void tci_log(const char *fmt, ...) {
  lk_init();               /* first called from the GUI thread, before any network thread */
  char b[600];
  SYSTEMTIME st;
  GetLocalTime(&st);
  int n = snprintf(b, sizeof b, "%02d:%02d:%02d.%03d  ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b + n, sizeof b - n, fmt, ap);
  va_end(ap);
  OutputDebugStringA(b);
  EnterCriticalSection(&g_lk);
  const int i = (g_lhead + g_lcount) % LOG_LINES;
  if (g_lcount == LOG_LINES) { free(g_log[g_lhead]); g_lhead = (g_lhead + 1) % LOG_LINES; }
  else g_lcount++;
  g_log[i] = _strdup(b);
  InterlockedIncrement(&g_lserial);
  LeaveCriticalSection(&g_lk);
}

unsigned tci_log_serial(void) { return (unsigned)g_lserial; }

char *tci_log_text(void) {
  lk_init();
  EnterCriticalSection(&g_lk);
  size_t n = 1;
  for (int k = 0; k < g_lcount; k++) { const char *l = g_log[(g_lhead + k) % LOG_LINES]; n += (l ? strlen(l) : 0) + 2; }
  char *out = malloc(n), *o = out;
  if (out) {
    for (int k = 0; k < g_lcount; k++) {
      const char *l = g_log[(g_lhead + k) % LOG_LINES];
      if (!l) continue;
      const size_t m = strlen(l);
      memcpy(o, l, m);
      o += m;
      *o++ = '\r';
      *o++ = '\n';
    }
    *o = 0;
  }
  LeaveCriticalSection(&g_lk);
  return out;
}

void tci_log_clear(void) {
  lk_init();
  EnterCriticalSection(&g_lk);
  for (int k = 0; k < LOG_LINES; k++) { free(g_log[k]); g_log[k] = NULL; }
  g_lhead = g_lcount = 0;
  InterlockedIncrement(&g_lserial);
  LeaveCriticalSection(&g_lk);
}

static const char *wsa_text(int e) {
  switch (e) {
  case WSAECONNREFUSED: return "spojeni odmitnuto: na tom portu nic neposloucha (je v SDR zapnuty TCI server? spravny port?)";
  case WSAETIMEDOUT:    return "vyprsel cas: pocitac neodpovida (spatna IP? firewall?)";
  case WSAEHOSTUNREACH: return "pocitac je nedosazitelny (spatna IP/sit)";
  case WSAENETUNREACH:  return "sit je nedosazitelna";
  case WSAECONNRESET:   return "spojeni shozeno druhou stranou";
  case WSAECONNABORTED: return "spojeni preruseno";
  case WSAEACCES:       return "pristup odepren (firewall/antivir?)";
  case WSAHOST_NOT_FOUND: return "jmeno pocitace nenalezeno";
  case WSATRY_AGAIN:    return "DNS docasne nedostupne";
  case WSANO_DATA:      return "jmeno nema IP adresu";
  default:              return "";
  }
}

static const char *fmt_name(unsigned f) {
  static const char *n[] = { "int16", "int24", "int32", "float32", "float64" };
  return f < 5 ? n[f] : "?";
}

struct Tci {
  char   host[128];
  int    port;
  volatile LONG rx_audio;
  HWND   hwnd;
  UINT   msg;
  TciAudioFn audio;
  TciTxFn txfn;
  void  *user;
  HANDLE thread;
  volatile LONG stop;
  volatile LONG up;
  SOCKET s;
  CRITICAL_SECTION slock;
  char   server[64];
  char   mode[16];          /* MODULATION of TRX 0, lower case ("digl") */
  int    offs[2];           /* DIGL_OFFSET, DIGU_OFFSET + 1; 0 = not known */
  unsigned rng;
  /* incoming message being assembled */
  unsigned char *msgbuf;
  size_t msglen, msgcap;
  int    msgop;
  char   text[8192];      /* command text not yet ended by ';'           */
  int    ntext;
  /* diagnostics, network thread only */
  DWORD  t_up, t_stat;
  int    got_ready, warned_ready, warned_audio;
  unsigned rx_frames, rx_total, rx_rate, rx_fmt, rx_ch, rx_len, tx_frames, chrono, other_trx, bad;
  float  pk_l, pk_r;
  unsigned fmt_seen, type_seen;
  char   cmdn[NCMDN][24];
  int    cmdc[NCMDN];
  float *conv;
  size_t convcap;
};

static void post(Tci *t, WPARAM ev, LPARAM l) { PostMessageW(t->hwnd, t->msg, ev, l); }

static int send_all(SOCKET s, const void *p, int n) {
  const char *c = p;
  while (n > 0) {
    int k = send(s, c, n, 0);
    if (k <= 0) return 0;
    c += k;
    n -= k;
  }
  return 1;
}

/* One masked client frame (opcode 1 text, 2 binary, 10 pong, 8 close). */
static int ws_send(Tci *t, int op, const void *data, size_t n) {
  if (op == 1) tci_log("> %.*s", (int)(n > 300 ? 300 : n), (const char *)data);
  unsigned char h[14];
  int hn = 0;
  h[hn++] = (unsigned char)(0x80 | op);
  if (n < 126) h[hn++] = (unsigned char)(0x80 | n);
  else if (n < 65536) { h[hn++] = 0x80 | 126; h[hn++] = (unsigned char)(n >> 8); h[hn++] = (unsigned char)n; }
  else {
    h[hn++] = 0x80 | 127;
    for (int i = 7; i >= 0; i--) h[hn++] = (unsigned char)((unsigned long long)n >> (8 * i));
  }
  unsigned char mask[4];
  for (int i = 0; i < 4; i++) { t->rng = t->rng * 1103515245u + 12345u; mask[i] = (unsigned char)(t->rng >> 16); }
  memcpy(h + hn, mask, 4);
  hn += 4;
  unsigned char *b = malloc(hn + n);
  if (!b) return 0;
  memcpy(b, h, hn);
  for (size_t i = 0; i < n; i++) b[hn + i] = ((const unsigned char *)data)[i] ^ mask[i & 3];
  EnterCriticalSection(&t->slock);
  int ok = t->s != INVALID_SOCKET && send_all(t->s, b, (int)(hn + n));
  LeaveCriticalSection(&t->slock);
  free(b);
  return ok;
}

int tci_cmd(Tci *t, const char *cmd) {
  if (!t || !t->up) return 0;
  tci_log("> %s", cmd);
  return ws_send(t, 1, cmd, strlen(cmd));
}
int tci_same(const Tci *t, const char *host, int port) {
  return t && !strcmp(t->host, host && *host ? host : "localhost") && t->port == (port > 0 ? port : 40001);
}
void tci_set_rx_audio(Tci *t, int on) {
  if (!t || !t->rx_audio == !on) return;
  t->rx_audio = on != 0;
  tci_log("TCI zustava spojene, RX audio %s", on ? "ano" : "ne (jen TX)");
}
int tci_up(const Tci *t) { return t && t->up; }
const char *tci_server(const Tci *t) { return t ? t->server : ""; }
const char *tci_mode(const Tci *t) { return t ? t->mode : ""; }

/* lower sideband: the audio is mirrored against RF (higher RF = lower audio) */
static int mode_is_lsb(const char *m) { return !strcmp(m, "lsb") || !strcmp(m, "digl") || !strcmp(m, "cwl"); }

static void post_offs(Tci *t) {
  const int l = !strcmp(t->mode, "digl");
  post(t, TCI_EV_OFFS, !l && strcmp(t->mode, "digu") ? -1 : t->offs[!l] ? t->offs[!l] - 1 : -2);
}

static void tick(Tci *t);

static int recv_n(Tci *t, SOCKET s, void *p, size_t n) {
  volatile LONG *stop = &t->stop;
  char *c = p;
  while (n > 0) {
    fd_set rd;
    FD_ZERO(&rd);
    FD_SET(s, &rd);
    struct timeval tv = { 0, 200000 };
    int r = select((int)s + 1, &rd, NULL, NULL, &tv);
    if (*stop) return 0;
    if (t->up) tick(t);
    if (r == 0) continue;
    if (r < 0) { tci_log("select() chyba WSA %d", WSAGetLastError()); return 0; }
    int k = recv(s, c, (int)(n > 65536 ? 65536 : n), 0);
    if (k == 0) { tci_log("Server zavrel TCP spojeni"); return 0; }
    if (k < 0) { const int e = WSAGetLastError(); tci_log("Chyba prijmu: WSA %d %s", e, wsa_text(e)); return 0; }
    c += k;
    n -= (size_t)k;
  }
  return 1;
}

static void b64(const unsigned char *in, int n, char *out) {
  static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  int o = 0;
  for (int i = 0; i < n; i += 3) {
    unsigned v = in[i] << 16 | (i + 1 < n ? in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
    out[o++] = T[(v >> 18) & 63];
    out[o++] = T[(v >> 12) & 63];
    out[o++] = i + 1 < n ? T[(v >> 6) & 63] : '=';
    out[o++] = i + 2 < n ? T[v & 63] : '=';
  }
  out[o] = 0;
}

/* connect with a timeout (3 s), so a wrong address shows up quickly */
static int connect_to(Tci *t, SOCKET s, const struct sockaddr *a, int alen) {
  u_long nb = 1;
  ioctlsocket(s, FIONBIO, &nb);
  int r = connect(s, a, alen);
  int err = 0;
  if (r != 0) {
    err = WSAGetLastError();
    if (err == WSAEWOULDBLOCK) {
      err = WSAETIMEDOUT;
      for (int i = 0; i < 15 && !t->stop; i++) {
        fd_set wr, ex;
        FD_ZERO(&wr); FD_SET(s, &wr);
        FD_ZERO(&ex); FD_SET(s, &ex);
        struct timeval tv = { 0, 200000 };
        r = select((int)s + 1, NULL, &wr, &ex, &tv);
        if (r < 0) { err = WSAGetLastError(); break; }
        if (r == 0) continue;
#ifdef _WIN32
        if (FD_ISSET(s, &ex)) {
          int e = 0, el = sizeof e;
          getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&e, &el);
          err = e ? e : WSAECONNREFUSED;
        } else err = 0;
#else
        {                 /* POSIX: a failed connect is writable, SO_ERROR says */
          int e = 0;
          socklen_t el = sizeof e;
          getsockopt(s, SOL_SOCKET, SO_ERROR, &e, &el);
          err = e;
        }
#endif
        break;
      }
    }
  }
  nb = 0;
  ioctlsocket(s, FIONBIO, &nb);
  return err;
}

static int connect_ws(Tci *t) {
  char port[16];
  snprintf(port, sizeof port, "%d", t->port);
  struct addrinfo hints, *ai = NULL;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  tci_log("Pripojuji se k %s:%d ...", t->host, t->port);
  const int ge = getaddrinfo(t->host, port, &hints, &ai);
  if (ge != 0) {
    tci_log("Nelze prelozit adresu '%s': chyba %d %s", t->host, ge, wsa_text(ge));
    return 0;
  }
  SOCKET s = INVALID_SOCKET;
  for (struct addrinfo *a = ai; a; a = a->ai_next) {
    char ip[64] = "?";
    getnameinfo(a->ai_addr, (int)a->ai_addrlen, ip, sizeof ip, NULL, 0, NI_NUMERICHOST);
    s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
    if (s == INVALID_SOCKET) { tci_log("  socket() pro %s selhal: WSA %d", ip, WSAGetLastError()); continue; }
    const int e = connect_to(t, s, a->ai_addr, (int)a->ai_addrlen);
    if (e == 0) { tci_log("  TCP spojeno s %s:%d", ip, t->port); break; }
    tci_log("  TCP %s:%d selhalo: WSA %d %s", ip, t->port, e, wsa_text(e));
    closesocket(s);
    s = INVALID_SOCKET;
  }
  freeaddrinfo(ai);
  if (s == INVALID_SOCKET) return 0;
  int one = 1;
  setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
  /* a server that stops reading must not hold a send (and tci_stop) for ever */
#ifdef _WIN32
  const DWORD sto = 3000;
#else
  const struct timeval sto = { 3, 0 };
#endif
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&sto, sizeof sto);
  unsigned char key[16];
  for (int i = 0; i < 16; i++) { t->rng = t->rng * 1103515245u + 12345u; key[i] = (unsigned char)(t->rng >> 16); }
  char k64[32], req[512];
  b64(key, 16, k64);
  int n = snprintf(req, sizeof req,
                   "GET / HTTP/1.1\r\nHost: %s:%d\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                   "Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n\r\n",
                   t->host, t->port, k64);
  if (!send_all(s, req, n)) { tci_log("Odeslani WebSocket pozadavku selhalo: WSA %d", WSAGetLastError()); closesocket(s); return 0; }
  /* the response header, up to the blank line */
  char resp[2048];
  int got = 0;
  while (got < (int)sizeof resp - 1) {
    if (!recv_n(t, s, resp + got, 1)) {
      tci_log("Server neodpovedel na WebSocket handshake (%d bajtu). Je to opravdu TCI port?", got);
      closesocket(s);
      return 0;
    }
    got++;
    if (got >= 4 && !memcmp(resp + got - 4, "\r\n\r\n", 4)) break;
  }
  resp[got] = 0;
  char line[160];
  snprintf(line, sizeof line, "%s", resp);
  line[strcspn(line, "\r\n")] = 0;
  tci_log("HTTP odpoved: %s", line);
  if (strncmp(resp, "HTTP/1.1 101", 12)) {
    tci_log("Server neprijal WebSocket (cekano 'HTTP/1.1 101'). Hlavicka:");
    for (char *l = strtok(resp, "\r\n"); l; l = strtok(NULL, "\r\n")) tci_log("    %s", l);
    closesocket(s);
    return 0;
  }
  tci_log("WebSocket spojen, cekam na 'protocol' a 'ready' od serveru");
  EnterCriticalSection(&t->slock);
  t->s = s;
  LeaveCriticalSection(&t->slock);
  return 1;
}

static void log_rx_cmd(Tci *t, const char *c) {
  char name[24];
  size_t k = strcspn(c, ":");
  if (k >= sizeof name) k = sizeof name - 1;
  for (size_t i = 0; i < k; i++) name[i] = (char)tolower((unsigned char)c[i]);
  name[k] = 0;
  int i = 0;
  while (i < NCMDN && t->cmdn[i][0] && strcmp(t->cmdn[i], name)) i++;
  if (i < NCMDN && !t->cmdn[i][0]) snprintf(t->cmdn[i], sizeof t->cmdn[i], "%s", name);
  const int always = !strcmp(name, "protocol") || !strcmp(name, "ready") || !strcmp(name, "trx") ||
                     !strcmp(name, "start") || !strcmp(name, "stop") || !strcmp(name, "audio_samplerate") ||
                     !strcmp(name, "audio_stream_sample_type") || !strcmp(name, "audio_stream_channels") ||
                     !strcmp(name, "audio_start") || !strcmp(name, "audio_stop") || !strcmp(name, "device") ||
                     !strcmp(name, "modulation");
  const int cnt = i < NCMDN ? ++t->cmdc[i] : 99;
  if (always || cnt <= 8) tci_log("< %.300s;", c);
  else if (cnt == 9) tci_log("< %.300s;   (dalsi '%s' uz nevypisuji)", c, name);
}

static void on_command(Tci *t, char *c) {
  log_rx_cmd(t, c);
  for (char *p = c; *p; p++) *p = (char)tolower((unsigned char)*p);
  char *arg = strchr(c, ':');
  if (arg) *arg++ = 0;
  if (!strcmp(c, "protocol") && arg) {
    char *k = strchr(arg, ',');
    if (k) *k = ' ';
    snprintf(t->server, sizeof t->server, "%s", arg);
  } else if (!strcmp(c, "ready")) {
    t->got_ready = 1;
    /* audio: 12 kS/s float stereo; the stream also carries TX audio */
    ws_send(t, 1, "AUDIO_SAMPLERATE:12000;", 23);
    ws_send(t, 1, "AUDIO_STREAM_SAMPLE_TYPE:float32;", 33);
    ws_send(t, 1, "AUDIO_STREAM_CHANNELS:2;", 24);
    ws_send(t, 1, "AUDIO_START:0;", 14);
    ws_send(t, 1, "MODULATION:0;", 13);        /* ask, in case it was not sent yet */
    ws_send(t, 1, "VFO:0,0;", 8);
    ws_send(t, 1, "VFO:0,1;", 8);
    const char *v = strrchr(t->server, ' ');   /* "expertsdr3 1.9": older ones do not know these */
    if (v && atof(v + 1) >= 1.9) {
      ws_send(t, 1, "DIGL_OFFSET;", 12);
      ws_send(t, 1, "DIGU_OFFSET;", 12);
    }
  } else if (!strcmp(c, "vfo") && arg) {
    /* "vfo:0,0,14085000" — TRX 0, channel A (1 = B), Hz */
    if (arg[0] == '0' && arg[1] == ',' && (arg[2] == '0' || arg[2] == '1') && arg[3] == ',') {
      const long long hz = atoll(arg + 4);
      if (hz > 0) post(t, arg[2] == '0' ? TCI_EV_VFO : TCI_EV_VFOB, (LPARAM)hz);
    }
  } else if (!strcmp(c, "modulation") && arg) {
    /* "modulation:0,digl" — the RX audio is mirrored in LSB / DIGL */
    if (arg[0] == '0' && arg[1] == ',') {
      snprintf(t->mode, sizeof t->mode, "%s", arg + 2);
      post(t, TCI_EV_MODE, mode_is_lsb(t->mode));
      post_offs(t);
    }
  } else if ((!strcmp(c, "digl_offset") || !strcmp(c, "digu_offset")) && arg) {
    const int o = atoi(arg);
    if (o >= 0 && o <= 4000) { t->offs[c[3] == 'u'] = o + 1; post_offs(t); }
  } else if (!strcmp(c, "trx") && arg) {
    if (arg[0] == '0' && arg[1] == ',') post(t, TCI_EV_TRX, strncmp(arg + 2, "true", 4) == 0);
  }
}

static void on_text(Tci *t, const unsigned char *p, size_t n) {
  for (size_t i = 0; i < n; i++) {
    const char c = (char)p[i];
    if (c == ';') {
      t->text[t->ntext] = 0;
      char *s = t->text;
      while (*s == ' ' || *s == '\r' || *s == '\n') s++;
      if (*s) on_command(t, s);
      t->ntext = 0;
    } else if (t->ntext < (int)sizeof t->text - 1) {
      t->text[t->ntext++] = c;
    }
  }
}

static unsigned u32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }
static void put32(unsigned char *p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24); }

static void tick(Tci *t) {
  const DWORD now = GetTickCount();
  if (!t->got_ready && !t->warned_ready && now - t->t_up > 5000) {
    t->warned_ready = 1;
    tci_log("! Za 5 s neprisel 'ready;' – server neni TCI, nebo jeste nema zapnute radio (Start v SDR?)");
  }
  if (t->rx_audio && t->got_ready && !t->rx_total && !t->warned_audio && now - t->t_up > 6000) {
    t->warned_audio = 1;
    tci_log("! Prijimam prikazy, ale zadny RX audio ramec (typ 1). Je radio zapnute (Start)? "
            "Neni audio streamu blokovane jinym klientem?");
  }
  if (now - t->t_stat >= 5000) {
    /* TX only: RX frames still come (the stream must run for TX chrono),
     * but nobody listens to them, so report only while transmitting */
    if (t->rx_audio ? (t->rx_frames || t->tx_frames || t->chrono || t->other_trx || t->bad)
                    : (t->tx_frames || t->chrono || t->bad)) {
      const double ll = t->pk_l > 0 ? 20 * log10(t->pk_l) : -999, lr = t->pk_r > 0 ? 20 * log10(t->pk_r) : -999;
      tci_log("Audio za %u s: RX %u ramcu (%u Hz, %s, %u kan., %u hodnot), spicka L %.1f / R %.1f dBFS;"
              " TX chrono %u, TX audio %u; jine TRX %u, vadne %u",
              (unsigned)((now - t->t_stat + 500) / 1000), t->rx_frames, t->rx_rate, fmt_name(t->rx_fmt), t->rx_ch,
              t->rx_len, ll, lr, t->chrono, t->tx_frames, t->other_trx, t->bad);
      if (t->rx_audio && t->rx_frames && t->pk_l <= 0 && t->pk_r <= 0) tci_log("! RX audio je ticho (same nuly) – hlasitost/zisk TCI v SDR?");
    }
    t->rx_frames = t->tx_frames = t->chrono = t->other_trx = t->bad = 0;
    t->pk_l = t->pk_r = 0;
    t->t_stat = now;
  }
}

static float *conv_buf(Tci *t, size_t n) {
  if (n > t->convcap) {
    float *b = realloc(t->conv, n * sizeof *b);
    if (!b) return NULL;
    t->conv = b;
    t->convcap = n;
  }
  return t->conv;
}

/* RX audio data (any TCI sample type, mono or stereo) → float stereo */
static void rx_audio(Tci *t, const unsigned char *d, size_t bytes, unsigned fmt, unsigned ch, unsigned len, unsigned rate) {
  static const int bps[] = { 2, 3, 4, 4, 8 };
  if (fmt > 4) { t->bad++; if (!(t->fmt_seen & 0x80000000u)) { t->fmt_seen |= 0x80000000u; tci_log("! RX audio v neznamem formatu %u – ignoruji", fmt); } return; }
  if (!(t->fmt_seen & (1u << fmt))) {
    t->fmt_seen |= 1u << fmt;
    tci_log("Prvni RX audio: %u Hz, format %u (%s), kanalu %u, %u hodnot v ramci%s", rate, fmt, fmt_name(fmt), ch ? ch : 2, len,
            fmt == 3 ? "" : " – neni float32, prevadim");
  }
  size_t nv = bytes / bps[fmt];
  if (len && len < nv) nv = len;
  const int mono = ch == 1;
  const size_t nfr = mono ? nv : nv / 2;
  float *o = conv_buf(t, nfr * 2);
  if (!o || !nfr) return;
  for (size_t i = 0; i < (mono ? nfr : nfr * 2); i++) {
    float v;
    const unsigned char *q = d + i * bps[fmt];
    switch (fmt) {
    case 0: v = (short)(q[0] | q[1] << 8) / 32768.0f; break;
    case 1: v = (float)((int)((unsigned)(q[0] | q[1] << 8 | q[2] << 16) << 8) >> 8) / 8388608.0f; break;
    case 2: v = (float)((int)u32(q) / 2147483648.0); break;
    case 3: memcpy(&v, q, 4); break;
    default: { double dv; memcpy(&dv, q, 8); v = (float)dv; } break;
    }
    if (mono) o[2 * i] = o[2 * i + 1] = v;
    else o[i] = v;
  }
  for (size_t i = 0; i < nfr; i++) {
    const float a = fabsf(o[2 * i]), b = fabsf(o[2 * i + 1]);
    if (a > t->pk_l) t->pk_l = a;
    if (b > t->pk_r) t->pk_r = b;
  }
  if (t->audio) t->audio(t->user, o, (int)nfr, (int)rate);
}

static void on_binary(Tci *t, const unsigned char *p, size_t n) {
  if (n < HDR) { t->bad++; return; }
  const unsigned trx = u32(p), rate = u32(p + 4), fmt = u32(p + 8), len = u32(p + 20), type = u32(p + 24),
                 ch = u32(p + 28);
  if (trx != 0) { t->other_trx++; return; }
  if (type == TCI_RX_AUDIO) {
    t->rx_frames++;
    t->rx_total++;
    t->rx_rate = rate;
    t->rx_fmt = fmt;
    t->rx_ch = ch ? ch : 2;
    t->rx_len = len;
    if (t->rx_audio) rx_audio(t, p + HDR, n - HDR, fmt, ch, len, rate);
  } else if (type == TCI_TX_CHRONO && t->txfn) {
    if (len == 0 || len > 1 << 20) { t->bad++; return; }
    if (!t->chrono && !(t->type_seen & 8)) tci_log("TX chrono: server chce %u hodnot @ %u Hz", len, rate);
    t->type_seen |= 8;
    t->chrono++;
    unsigned char *b = calloc(1, HDR + (size_t)len * 4);
    if (!b) return;
    put32(b, 0);
    put32(b + 4, rate);
    put32(b + 8, 3);                  /* float32 (TCI: 0 int16, 1 int24, 2 int32, 3 float32) */
    put32(b + 20, len);
    put32(b + 24, TCI_TX_AUDIO);
    put32(b + 28, 2);                 /* channels (TCI 1.9+; reserved before) */
    t->txfn(t->user, (float *)(b + HDR), (int)(len / 2), (int)rate);
    if (ws_send(t, 2, b, HDR + (size_t)len * 4)) t->tx_frames++;
    free(b);
  } else if (type < 32 && !(t->type_seen & (1u << type))) {
    t->type_seen |= 1u << type;
    tci_log("Binarni ramec typu %u (%u Hz, format %u) – nepouzivam", type, rate, fmt);
  }
}

static void on_frame(Tci *t, int fin, int op, unsigned char *p, size_t n) {
  if (op == 9) { ws_send(t, 10, p, n); return; }      /* ping → pong      */
  if (op == 10) return;
  if (op == 1 || op == 2) { t->msgop = op; t->msglen = 0; }
  else if (op != 0) return;
  if (t->msglen + n > t->msgcap) {
    size_t cap = (t->msglen + n) * 2 + 4096;
    unsigned char *b = realloc(t->msgbuf, cap);
    if (!b) return;
    t->msgbuf = b;
    t->msgcap = cap;
  }
  memcpy(t->msgbuf + t->msglen, p, n);
  t->msglen += n;
  if (!fin) return;
  if (t->msgop == 1) on_text(t, t->msgbuf, t->msglen);
  else if (t->msgop == 2) on_binary(t, t->msgbuf, t->msglen);
  t->msglen = 0;
}

static void session(Tci *t) {
  unsigned char *buf = NULL;
  size_t cap = 0;
  for (;;) {
    unsigned char h[2];
    if (!recv_n(t, t->s, h, 2)) break;
    const int fin = h[0] >> 7, op = h[0] & 15, masked = h[1] >> 7;
    unsigned long long n = h[1] & 127;
    if (n == 126) {
      unsigned char e[2];
      if (!recv_n(t, t->s, e, 2)) break;
      n = (unsigned)e[0] << 8 | e[1];
    } else if (n == 127) {
      unsigned char e[8];
      if (!recv_n(t, t->s, e, 8)) break;
      n = 0;
      for (int i = 0; i < 8; i++) n = n << 8 | e[i];
    }
    unsigned char mask[4] = { 0, 0, 0, 0 };
    if (masked && !recv_n(t, t->s, mask, 4)) break;
    if (n > (64u << 20)) { tci_log("Ramec prilis velky (%llu B) – odpojuji", n); break; }
    if (n > cap) {
      unsigned char *b = realloc(buf, (size_t)n);
      if (!b) break;
      buf = b;
      cap = (size_t)n;
    }
    if (n && !recv_n(t, t->s, buf, (size_t)n)) break;
    if (masked) for (size_t i = 0; i < n; i++) buf[i] ^= mask[i & 3];
    if (op == 8) {
      tci_log("Server poslal WebSocket close%s%u", n >= 2 ? ", kod " : "", n >= 2 ? (unsigned)(buf[0] << 8 | buf[1]) : 0u);
      break;
    }
    on_frame(t, fin, op, buf, (size_t)n);
  }
  free(buf);
}

/* Our own end of a session. Cutting the TCP connection in the middle of
 * the audio stream, and coming back 20 ms later, was followed by a crash of
 * ExpertSDR2 (TCI 1.4): end the stream, send a WebSocket close, and read
 * on until the server hangs up (at most 0.7 s). */
static volatile DWORD g_bye;             /* when, 0 = never                */
static void bye(Tci *t) {
  ws_send(t, 1, "AUDIO_STOP:0;", 13);
  ws_send(t, 8, "\x03\xe8", 2);          /* 1000: normal closure           */
  shutdown(t->s, SD_SEND);
  const DWORD t0 = GetTickCount();
  int clean = 0;
  while (GetTickCount() - t0 < 700) {
    char junk[4096];
    fd_set rd;
    FD_ZERO(&rd);
    FD_SET(t->s, &rd);
    struct timeval tv = { 0, 50000 };
    const int r = select((int)t->s + 1, &rd, NULL, NULL, &tv);
    if (r < 0) break;
    if (r > 0 && recv(t->s, junk, sizeof junk, 0) <= 0) { clean = 1; break; }
  }
  if (!clean) tci_log("Server spojeni sam nezavrel, zaviram");
}

static DWORD WINAPI net(LPVOID arg) {
  Tci *t = arg;
  /* a moment for the server to clear up after the last connection */
  while (g_bye && GetTickCount() - g_bye < 1000 && !t->stop) Sleep(50);
  while (!t->stop) {
    if (connect_ws(t)) {
      t->ntext = 0;
      t->msglen = 0;
      t->t_up = t->t_stat = GetTickCount();
      t->got_ready = t->warned_ready = t->warned_audio = 0;
      t->rx_frames = t->rx_total = t->tx_frames = t->chrono = t->other_trx = t->bad = 0;
      t->fmt_seen = t->type_seen = 0;
      memset(t->cmdn, 0, sizeof t->cmdn);
      memset(t->cmdc, 0, sizeof t->cmdc);
      t->up = 1;
      post(t, TCI_EV_UP, 0);
      session(t);
      if (t->stop) bye(t);
      t->up = 0;
      EnterCriticalSection(&t->slock);
      closesocket(t->s);
      t->s = INVALID_SOCKET;
      LeaveCriticalSection(&t->slock);
      if (t->stop) { g_bye = GetTickCount(); if (!g_bye) g_bye = 1; }
      t->server[0] = 0;
      t->mode[0] = 0;
      t->offs[0] = t->offs[1] = 0;
      post(t, TCI_EV_DOWN, 0);
      if (!t->stop) tci_log("Odpojeno (RX audio ramcu celkem %u)", t->rx_total);
    }
    if (!t->stop) tci_log("Dalsi pokus za 3 s");
    for (int i = 0; i < 30 && !t->stop; i++) Sleep(100);
  }
  return 0;
}

Tci *tci_start(const char *host, int port, int rx_audio, HWND hwnd, UINT msg,
               TciAudioFn audio, TciTxFn tx, void *user) {
  static int wsa;
  if (!wsa) {
    WSADATA w;
    if (WSAStartup(MAKEWORD(2, 2), &w)) return NULL;
    wsa = 1;
  }
  lk_init();
  Tci *t = calloc(1, sizeof *t);
  if (!t) return NULL;
  snprintf(t->host, sizeof t->host, "%s", host && *host ? host : "localhost");
  t->port = port > 0 ? port : 40001;
  t->rx_audio = rx_audio;
  t->hwnd = hwnd;
  t->msg = msg;
  t->audio = audio;
  t->txfn = tx;
  t->user = user;
  t->s = INVALID_SOCKET;
  t->rng = GetTickCount() ^ (unsigned)(UINT_PTR)t;
  InitializeCriticalSection(&t->slock);
  tci_log("--- TCI start: %s:%d, RX audio %s ---", t->host, t->port, rx_audio ? "ano" : "ne (jen TX)");
  t->thread = CreateThread(NULL, 0, net, t, 0, NULL);
  return t;
}

void tci_stop(Tci *t) {
  if (!t) return;
  t->stop = 1;
  /* the thread notices within 0.2 s and says goodbye (bye) */
  if (WaitForSingleObject(t->thread, 2000) != WAIT_OBJECT_0) {
    const SOCKET s = t->s;
    if (s != INVALID_SOCKET) shutdown(s, SD_BOTH);          /* a hung server */
    if (WaitForSingleObject(t->thread, 3000) != WAIT_OBJECT_0) {
      tci_log("--- TCI stop (sitove vlakno jeste ceka) ---");
      return;                          /* still in use: t is not freed   */
    }
  }
  CloseHandle(t->thread);
  if (t->s != INVALID_SOCKET) closesocket(t->s);
  DeleteCriticalSection(&t->slock);
  free(t->msgbuf);
  free(t->conv);
  tci_log("--- TCI stop ---");
  free(t);
}
