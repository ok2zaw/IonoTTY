/* hpsdr.c — see hpsdr.h. GPL-3.0-or-later. */
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include "../port/plat.h"
#include <ifaddrs.h>
#include <net/if.h>
#endif
#include "hpsdr.h"
#include "tci.h"              /* the shared log */
#include "../core/iqrx.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PORT   1024
#define PKT    1032
#define NRX    4              /* two inputs on each of two VFOs           */
#define STRIDE (6 * NRX + 2)
#define NF     (504 / STRIDE) /* samples in a 512-byte frame              */
#define NPKT   (2 * NF)
#define NDEV   8
#define NIF    16
#define NAUD   (NPKT / 4 + IQ_LAG)     /* audio frames out of one packet, at most */
#define SHARE_PORT 52065      /* 127.0.0.1: one IonoTTY to another        */

typedef struct {              /* one VFO: a pair of receivers             */
  IqRx *iq;
  long  hz_sent;
  int   lsb_set;
  DWORD t_tune;
  int   retuned;
  double acc[4];              /* |a|^2, |b|^2, re and im of a conj(b)     */
  int   nacc, nsame, same;
  double lev[2];
} Vfo;

/* between two IonoTTYs on one computer, so in the machine's own order */
typedef struct { char id[4]; int vfo, hz, lsb, pan; } Hello;
typedef struct { char id[4]; int vfo, hz; short db[PAN_N]; } SharePan;
typedef struct {
  char  id[4];
  int   vfo, state, hz, led, retuned, same, n;
  unsigned lost, packets;
  float lev[2], gain;
  char  ip[48];
  float lr[2 * NAUD];
} Share;

struct Sdr {
  char host[128];
  HWND hwnd;
  UINT msg;
  SdrAudioFn fn;
  void *user;
  HANDLE thread;
  volatile LONG stop, hz[2], lsb[2], swap, take, vfo, want;
  SOCKET s;
  struct sockaddr_in dev;
  unsigned txseq;
  CRITICAL_SECTION lk;        /* st */
  SdrStats st;
  SharePan pan;               /* the newest frame                         */
  unsigned pan_seq;
  /* network thread */
  Vfo   v[2];
  SOCKET sh;                  /* bound to SHARE_PORT: the SDR is ours     */
  struct sockaddr_in peer;    /* the other IonoTTY                        */
  int   peer_vfo, peer_pan;
  Pan  *p[2];                 /* for this window, for the other one      */
  int   p_of[2];              /* what each is of: VFO * 4 + antennas      */
  DWORD t_peer;               /* its last word; 0 = nobody                */
};

typedef struct { struct sockaddr_in a; int busy, board; unsigned char mac[6]; } Dev;

static void state(Sdr *t, int s) {
  EnterCriticalSection(&t->lk);
  const int was = t->st.state;
  t->st.state = s;
  if (s != SDR_RUN) { t->st.same_input = 0; t->st.shared = 0; t->st.led_hz = 0; t->st.lev_db[0] = t->st.lev_db[1] = -200; }
  LeaveCriticalSection(&t->lk);
  if (was != s) PostMessageW(t->hwnd, t->msg, (WPARAM)s, 0);
}

static int readable(SOCKET s, int ms) {
  fd_set r;
  FD_ZERO(&r);
  FD_SET(s, &r);
  struct timeval tv = { ms / 1000, (ms % 1000) * 1000 };
  return select((int)s + 1, &r, NULL, NULL, &tv) > 0;
}

static SOCKET udp_on(struct in_addr local) {
  SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
  if (s == INVALID_SOCKET) return s;
  struct sockaddr_in a;
  memset(&a, 0, sizeof a);
  a.sin_family = AF_INET;
  a.sin_addr = local;
  if (bind(s, (struct sockaddr *)&a, sizeof a) != 0) { closesocket(s); return INVALID_SOCKET; }
  return s;
}

/* This computer's IPv4 addresses: a broadcast leaves by one network only,
 * so each gets its own. */
static int local_addrs(struct in_addr *out, int max) {
  int n = 0;
#ifdef _WIN32
  char name[256];
  struct addrinfo h, *ai = NULL;
  memset(&h, 0, sizeof h);
  h.ai_family = AF_INET;
  if (gethostname(name, sizeof name) == 0 && getaddrinfo(name, NULL, &h, &ai) == 0) {
    for (struct addrinfo *a = ai; a && n < max; a = a->ai_next)
      out[n++] = ((struct sockaddr_in *)a->ai_addr)->sin_addr;
    freeaddrinfo(ai);
  }
#else
  struct ifaddrs *ia = NULL;
  if (getifaddrs(&ia) == 0) {
    for (struct ifaddrs *i = ia; i && n < max; i = i->ifa_next)
      if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && (i->ifa_flags & IFF_BROADCAST))
        out[n++] = ((struct sockaddr_in *)i->ifa_addr)->sin_addr;
    freeifaddrs(ia);
  }
#endif
  if (!n) out[n++].s_addr = htonl(INADDR_ANY);
  return n;
}

/* Ask who is there: the host given, or everybody. */
static int discover(Sdr *t, Dev *d) {
  unsigned char q[63] = { 0xef, 0xfe, 2 };
  struct sockaddr_in to;
  memset(&to, 0, sizeof to);
  to.sin_family = AF_INET;
  to.sin_port = htons(PORT);
  struct in_addr la[NIF];
  SOCKET s[NIF];
  int ns = 1, n = 0;
  if (t->host[0]) {
    struct addrinfo h, *ai = NULL;
    memset(&h, 0, sizeof h);
    h.ai_family = AF_INET;
    if (getaddrinfo(t->host, NULL, &h, &ai) != 0 || !ai) return 0;
    to.sin_addr = ((struct sockaddr_in *)ai->ai_addr)->sin_addr;
    freeaddrinfo(ai);
    la[0].s_addr = htonl(INADDR_ANY);
  } else {
    to.sin_addr.s_addr = htonl(INADDR_BROADCAST);
    ns = local_addrs(la, NIF);
  }
  for (int i = 0; i < ns; i++) {
    s[i] = udp_on(la[i]);
    if (s[i] == INVALID_SOCKET) continue;
    int one = 1;
    setsockopt(s[i], SOL_SOCKET, SO_BROADCAST, (const char *)&one, sizeof one);
    sendto(s[i], (const char *)q, sizeof q, 0, (struct sockaddr *)&to, sizeof to);
  }
  const DWORD t0 = GetTickCount();
  while (GetTickCount() - t0 < 600 && !t->stop) {
    for (int i = 0; i < ns; i++) {
      while (s[i] != INVALID_SOCKET && readable(s[i], 20 / ns)) {
        unsigned char b[PKT];
        struct sockaddr_in f;
        socklen_t fl = sizeof f;
        const int k = (int)recvfrom(s[i], (char *)b, sizeof b, 0, (struct sockaddr *)&f, &fl);
        if (k < 0) break;                      /* e.g. "port unreachable" */
        if (k < 11 || b[0] != 0xef || b[1] != 0xfe || (b[2] != 2 && b[2] != 3)) continue;
        int j = 0;
        while (j < n && d[j].a.sin_addr.s_addr != f.sin_addr.s_addr) j++;
        if (j < n || n == NDEV) continue;
        d[n].a = f;
        d[n].busy = b[2] == 3;
        d[n].board = b[10];
        memcpy(d[n].mac, b + 3, 6);
        n++;
      }
    }
  }
  for (int i = 0; i < ns; i++) if (s[i] != INVALID_SOCKET) closesocket(s[i]);
  return n;
}

static void to_dev(Sdr *t, const unsigned char *b, int n) {
  sendto(t->s, (const char *)b, n, 0, (struct sockaddr *)&t->dev, sizeof t->dev);
}

/* start (1) or stop (0) the stream */
static void run(Sdr *t, int on) {
  unsigned char b[64] = { 0xef, 0xfe, 4, (unsigned char)on };
  to_dev(t, b, sizeof b);
}

static void put_be(unsigned char *p, unsigned v) {
  p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v;
}

/* One EP2 packet, two commands; its transmit samples are zeros and C0's
 * lowest bit (MOX) stays 0. what: 0 / 1 = the frequency of VFO A / B to its
 * two receivers, 2 = setup */
static void control(Sdr *t, int what) {
  static const unsigned char C0[NRX] = { 4, 6, 8, 10 };
  unsigned char b[PKT];
  memset(b, 0, sizeof b);
  b[0] = 0xef; b[1] = 0xfe; b[2] = 1; b[3] = 2;
  put_be(b + 4, t->txseq++);
  for (int i = 0; i < 2; i++) {
    unsigned char *f = b + 8 + 512 * i;
    f[0] = f[1] = f[2] = 0x7f;
    /* setup: 48 kS/s; duplex, the number of receivers */
    if (what == 2) f[7] = (NRX - 1) << 3 | 0x04;
    else { f[3] = C0[2 * what + i]; put_be(f + 4, (unsigned)t->v[what].hz_sent); }
  }
  to_dev(t, b, sizeof b);
}

static float s24(const unsigned char *p) {
  return (float)((int)((unsigned)p[0] << 24 | (unsigned)p[1] << 16 | (unsigned)p[2] << 8) >> 8) / 8388608.0f;
}

static void share_out(Sdr *t, int vfo, const float *lr, int n, int retuned);

/* Levels, and whether the two receivers are one input: then they differ by
 * rounding alone, which two antennas (or two open inputs) never do. */
static void measure(Sdr *t, int vfo, const float *z, int n) {
  Vfo *v = &t->v[vfo];
  for (int i = 0; i < n; i++, z += 4) {
    v->acc[0] += z[0] * z[0] + z[1] * z[1];
    v->acc[1] += z[2] * z[2] + z[3] * z[3];
    v->acc[2] += z[0] * z[2] + z[1] * z[3];
    v->acc[3] += z[1] * z[2] - z[0] * z[3];
  }
  if ((v->nacc += n) < IQ_FIN / 2) return;
  const double a = v->acc[0] / v->nacc, b = v->acc[1] / v->nacc;
  const double c2 = (v->acc[2] * v->acc[2] + v->acc[3] * v->acc[3]) / ((double)v->nacc * v->nacc);
  const int same = a > 1e-13 && b > 1e-13 && c2 > 0.9999 * a * b && fabs(a / b - 1) < 0.005;
  v->nsame = same ? v->nsame + 1 : 0;
  v->same = v->nsame >= 4;                     /* 2 s of it */
  v->lev[0] = 10 * log10(a + 1e-20);
  v->lev[1] = 10 * log10(b + 1e-20);
  memset(v->acc, 0, sizeof v->acc);
  v->nacc = 0;
}

/* what the window shows of the VFO it listens to */
static void publish(Sdr *t, const double lev[2], double gain, int same, unsigned npk, unsigned lost, int shared, long led) {
  EnterCriticalSection(&t->lk);
  const int was = t->st.same_input;
  t->st.lev_db[0] = lev[0];
  t->st.lev_db[1] = lev[1];
  t->st.gain_db = gain;
  t->st.same_input = same;
  t->st.packets = npk;
  t->st.lost = lost;
  t->st.shared = shared;
  t->st.led_hz = led;
  LeaveCriticalSection(&t->lk);
  if (same == was) return;
  if (same) tci_log("SDR: ! oba prijimace ctou stejny vstup. Pro Stereo RX zmen v start.sh na SDR vstupy na 1 2 1 2 1 2 1 2");
  PostMessageW(t->hwnd, t->msg, SDR_RUN, 0);
}

static void pan_keep(Sdr *t, const SharePan *m) {
  EnterCriticalSection(&t->lk);
  t->pan = *m;
  t->pan_seq++;
  LeaveCriticalSection(&t->lk);
}

/* the spectrum of the whole band, for whoever has its window open */
static void pan_make(Sdr *t, int vfo, const float *z, int n) {
  static SharePan m;                           /* one network thread */
  const Vfo *v = &t->v[vfo];
  for (int i = 0; i < 2; i++) {
    const int ants = !i ? (int)t->want : t->t_peer ? t->peer_pan : 0;
    if (!t->p[i] || !ants || vfo != (i ? t->peer_vfo : (int)t->vfo)) continue;
    if (t->p_of[i] != vfo * 4 + ants || v->retuned) { t->p_of[i] = vfo * 4 + ants; pan_reset(t->p[i]); }
    if (v->retuned || !pan_push(t->p[i], z, n, ants, m.db)) continue;
    memcpy(m.id, "IoSP", 4);
    m.vfo = vfo;
    m.hz = (int)v->hz_sent;
    if (!i) pan_keep(t, &m);
    else sendto(t->sh, (const char *)&m, sizeof m, 0, (struct sockaddr *)&t->peer, sizeof t->peer);
  }
}

static void samples(Sdr *t, int vfo, const float *z, int n) {
  Vfo *v = &t->v[vfo];
  float lr[2 * NAUD];
  measure(t, vfo, z, n);
  pan_make(t, vfo, z, n);
  const int k = iq_process(v->iq, z, n, lr);
  if (k <= 0) return;
  int re = 0;
  if (v->retuned && GetTickCount() - v->t_tune > 60) { v->retuned = 0; re = 1; }   /* the old samples are through */
  t->fn(t->user, vfo, lr, k, IQ_FOUT, re);
  if (t->t_peer && t->peer_vfo == vfo) share_out(t, vfo, lr, k, re);
}

static void tune_now(Sdr *t, int vfo) {
  Vfo *v = &t->v[vfo];
  const long hz = t->hz[vfo];
  const int lsb = t->lsb[vfo] != 0;
  if (lsb != v->lsb_set) { iq_set_lsb(v->iq, lsb); v->lsb_set = lsb; v->retuned = 1; v->t_tune = GetTickCount(); }
  if (hz == v->hz_sent) return;
  v->hz_sent = hz;
  control(t, vfo);
  v->t_tune = GetTickCount();
  v->retuned = 1;
}

/* ---- one SDR, two IonoTTYs ---- */

static void share_out(Sdr *t, int vfo, const float *lr, int n, int retuned) {
  Share m;
  const Vfo *v = &t->v[vfo];
  memset(&m, 0, offsetof(Share, lr));
  memcpy(m.id, "IoSA", 4);
  m.vfo = vfo;
  m.state = t->st.state;                       /* only this thread writes it */
  m.hz = t->hz[vfo];
  m.led = t->vfo == vfo;
  m.retuned = retuned;
  m.same = v->same;
  m.n = n;
  m.lost = t->st.lost;
  m.packets = t->st.packets;
  m.lev[0] = (float)v->lev[0];
  m.lev[1] = (float)v->lev[1];
  m.gain = (float)iq_gain_db(v->iq);
  memcpy(m.ip, t->st.ip, sizeof m.ip);
  if (n) memcpy(m.lr, lr, sizeof(float) * 2 * (size_t)n);
  sendto(t->sh, (const char *)&m, (int)(offsetof(Share, lr) + sizeof(float) * 2 * (size_t)n), 0,
         (struct sockaddr *)&t->peer, sizeof t->peer);
}

/* The owner's side: what the other IonoTTY wants. It leads its VFO, unless
 * this window listens to the same one. */
static void share_in(Sdr *t) {
  while (readable(t->sh, 0)) {
    Hello h;
    struct sockaddr_in f;
    socklen_t fl = sizeof f;
    const int k = (int)recvfrom(t->sh, (char *)&h, sizeof h, 0, (struct sockaddr *)&f, &fl);
    if (k < 0) break;
    if (k != (int)sizeof h || memcmp(h.id, "IoSH", 4) || h.vfo < 0 || h.vfo > 1) continue;
    if (!t->t_peer) tci_log("SDR: druhe okno IonoTTY bere VFO %c", 'A' + h.vfo);
    t->peer = f;
    t->peer_vfo = h.vfo;
    t->peer_pan = h.pan & 3;
    t->t_peer = GetTickCount() | 1;
    if (h.vfo != t->vfo && h.hz > 0) { t->hz[h.vfo] = h.hz; t->lsb[h.vfo] = h.lsb != 0; }
    if (t->st.state != SDR_RUN) share_out(t, h.vfo, NULL, 0, 0);
  }
  if (t->t_peer && GetTickCount() - t->t_peer > 2000 && GetTickCount() - t->t_peer < 0x80000000u) {
    t->t_peer = 0;
    tci_log("SDR: druhe okno IonoTTY skoncilo");
  }
}

static struct sockaddr_in local_port(int port) {
  struct sockaddr_in a;
  memset(&a, 0, sizeof a);
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  a.sin_port = htons((unsigned short)port);
  return a;
}

/* Is the SDR ours to look after? Who holds the port does. */
static int share_own(Sdr *t) {
  t->sh = socket(AF_INET, SOCK_DGRAM, 0);
  if (t->sh == INVALID_SOCKET) return 0;
#ifdef _WIN32
  int one = 1;
  setsockopt(t->sh, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&one, sizeof one);
#endif
  const struct sockaddr_in a = local_port(SHARE_PORT);
  if (bind(t->sh, (const struct sockaddr *)&a, sizeof a) == 0) return 1;
  closesocket(t->sh);
  t->sh = INVALID_SOCKET;
  return 0;
}

/* Our VFO from the IonoTTY that has the SDR, until it says no more. */
static void guest(Sdr *t) {
  SOCKET s = udp_on(local_port(0).sin_addr);
  if (s == INVALID_SOCKET) return;
  const struct sockaddr_in to = local_port(SHARE_PORT);
  Hello h, last;
  memset(&last, 0, sizeof last);
  DWORD t_say = 0, t_rx = GetTickCount(), t_pub = 0;
  int said = 0, first = 1;
  while (!t->stop) {
    const DWORD now = GetTickCount();
    memset(&h, 0, sizeof h);
    memcpy(h.id, "IoSH", 4);
    h.vfo = t->vfo;
    h.hz = t->hz[h.vfo];
    h.lsb = t->lsb[h.vfo];
    h.pan = t->want;
    if (now - t_say > 300 || memcmp(&h, &last, sizeof h)) {
      sendto(s, (const char *)&h, sizeof h, 0, (const struct sockaddr *)&to, sizeof to);
      last = h;
      t_say = now;
    }
    if (now - t_rx > 2500) break;
    if (!readable(s, 20)) continue;
    static union { Share a; SharePan p; } u;
#define m u.a
    const int k = (int)recvfrom(s, (char *)&u, sizeof u, 0, NULL, NULL);
    if (k < 0) { Sleep(5); continue; }
    if (k == (int)sizeof u.p && !memcmp(u.p.id, "IoSP", 4)) { if (u.p.vfo == h.vfo) pan_keep(t, &u.p); continue; }
    if (k < (int)offsetof(Share, lr) || memcmp(m.id, "IoSA", 4) || m.n < 0 || m.n > NAUD ||
        k != (int)(offsetof(Share, lr) + sizeof(float) * 2 * (size_t)m.n)) continue;
    t_rx = now;
    if (!said) { said = 1; tci_log("SDR: beru VFO %c z jineho okna IonoTTY", 'A' + h.vfo); }
    if (m.vfo != h.vfo) continue;
    if (m.state != t->st.state || first || now - t_pub > 400) {
      const double lev[2] = { m.lev[0], m.lev[1] };
      EnterCriticalSection(&t->lk);
      memcpy(t->st.ip, m.ip, sizeof t->st.ip);
      t->st.ip[sizeof t->st.ip - 1] = 0;
      LeaveCriticalSection(&t->lk);
      state(t, m.state);
      if (m.state == SDR_RUN) publish(t, lev, m.gain, m.same, m.packets, m.lost, 1, m.led ? m.hz : 0);
      t_pub = now;
      first = 0;
    }
    if (m.n) t->fn(t->user, h.vfo, m.lr, m.n, IQ_FOUT, m.retuned);
#undef m
  }
  closesocket(s);
}

/* Receive until told to stop or the SDR goes quiet. */
static void session(Sdr *t) {
  struct in_addr any;
  any.s_addr = htonl(INADDR_ANY);
  t->s = udp_on(any);
  if (t->s == INVALID_SOCKET) { tci_log("SDR: UDP socket nejde otevrit"); return; }
  int rb = 1 << 20;
  setsockopt(t->s, SOL_SOCKET, SO_RCVBUF, (const char *)&rb, sizeof rb);
  for (int i = 0; i < 2; i++) {
    Vfo *v = &t->v[i];
    iq_reset(v->iq);
    v->hz_sent = -1;
    v->lsb_set = -1;
    v->nacc = v->nsame = v->same = 0;
    v->lev[0] = v->lev[1] = -200;
    memset(v->acc, 0, sizeof v->acc);
  }
  control(t, 2);                               /* before the start: 4 receivers from the first packet */
  tune_now(t, SDR_A);
  tune_now(t, SDR_B);
  run(t, 1);
  DWORD t_ctl = GetTickCount(), t_rx = t_ctl, t_pub = t_ctl;
  unsigned seq = 0, lost = 0, npk = 0;
  DWORD t_rep = t_ctl, gap_ms = 0;             /* for the log: outages of the last 10 s */
  unsigned rep_lost = 0;
  int have = 0, turn = 0;
  static const float zero[4 * NPKT];
  while (!t->stop) {
    const DWORD now = GetTickCount();
    share_in(t);
    tune_now(t, SDR_A);
    tune_now(t, SDR_B);
    if (now - t_ctl >= 50) { control(t, turn); turn = (turn + 1) % 3; t_ctl = now; }   /* also what was lost on the way */
    if (now - t_rx > 2000) {
      tci_log("SDR: data prestala chodit (%u paketu, %u ztraceno)", npk, lost);
      break;
    }
    if (have && now - t_pub >= 400) {
      const Vfo *v = &t->v[t->vfo];
      publish(t, v->lev, iq_gain_db(v->iq), v->same, npk, lost, t->t_peer ? 2 : 0, 0);
      t_pub = now;
    }
    if (now - t_rep >= 10000) {
      if (lost != rep_lost || gap_ms >= 200)
        tci_log("SDR: ! za %lu s ztraceno %u paketu z %u za cele spojeni, nejdelsi ticho %lu ms",
                (unsigned long)((now - t_rep) / 1000), lost - rep_lost, npk + lost, (unsigned long)gap_ms);
      rep_lost = lost;
      gap_ms = 0;
      t_rep = now;
    }
    if (!readable(t->s, 20)) continue;
    unsigned char b[PKT + 8];
    struct sockaddr_in f;
    socklen_t fl = sizeof f;
    const int k = (int)recvfrom(t->s, (char *)b, sizeof b, 0, (struct sockaddr *)&f, &fl);
    if (k < 0) { Sleep(5); continue; }
    if (k != PKT || f.sin_addr.s_addr != t->dev.sin_addr.s_addr) continue;
    if (b[0] != 0xef || b[1] != 0xfe || b[2] != 1 || b[3] != 6) continue;
    if (memcmp(b + 8, "\x7f\x7f\x7f", 3) || memcmp(b + 520, "\x7f\x7f\x7f", 3)) continue;
    const unsigned q = (unsigned)b[4] << 24 | (unsigned)b[5] << 16 | (unsigned)b[6] << 8 | b[7];
    if (have) {
      const unsigned gap = q - seq;            /* packets missing before this one */
      if (gap > 0x80000000u) continue;         /* late or twice: its place is filled already */
      if (gap) {
        lost += gap;
        /* silence in their place keeps the bits of the text in time */
        if (gap < 1000) for (unsigned i = 0; i < gap; i++) { samples(t, SDR_A, zero, NPKT); samples(t, SDR_B, zero, NPKT); }
      }
    }
    seq = q + 1;
    if (have && now - t_rx > gap_ms) gap_ms = now - t_rx;
    t_rx = now;
    npk++;
    float z[2][4 * NPKT];
    int n = 0;
    const int re = t->swap ? 0 : 3, im = 3 - re;       /* these SDRs send the sine arm first: the true signal is Q + jI */
    for (int i = 0; i < 2; i++) {
      const unsigned char *p = b + 16 + 512 * i;
      for (int j = 0; j < NF; j++, p += STRIDE, n++)
        for (int v = 0; v < 2; v++) {
          const unsigned char *w = p + 12 * v;
          z[v][4 * n] = s24(w + re);
          z[v][4 * n + 1] = s24(w + im);
          z[v][4 * n + 2] = s24(w + 6 + re);
          z[v][4 * n + 3] = s24(w + 6 + im);
        }
    }
    if (!have) {
      have = 1;
      tci_log("SDR: prijem bezi, VFO A %ld Hz %s, VFO B %ld Hz %s", t->v[0].hz_sent, t->v[0].lsb_set ? "LSB" : "USB",
              t->v[1].hz_sent, t->v[1].lsb_set ? "LSB" : "USB");
      state(t, SDR_RUN);
    }
    samples(t, SDR_A, z[0], n);
    samples(t, SDR_B, z[1], n);
  }
  run(t, 0);
  run(t, 0);                                   /* UDP: once more, it streams on for ever otherwise */
  closesocket(t->s);
  t->s = INVALID_SOCKET;
}

static DWORD WINAPI net(LPVOID arg) {
  Sdr *t = arg;
  int said = -1;
  while (!t->stop) {
    if (t->sh == INVALID_SOCKET && !share_own(t)) {
      guest(t);
      if (!t->stop) state(t, SDR_SEARCH);
      continue;
    }
    share_in(t);
    Dev d[NDEV];
    const int n = discover(t, d);
    int pick = -1;
    for (int i = 0; i < n && pick < 0; i++) if (!d[i].busy) pick = i;
    if (pick < 0 && n && t->take) pick = 0;
    if (n != said) {
      if (!n) tci_log("SDR: nikdo neodpovida (%s)", t->host[0] ? t->host : "hledam v siti");
      for (int i = 0; i < n; i++)
        tci_log("SDR: nalezeno %s, deska %d, MAC %02X:%02X:%02X:%02X:%02X:%02X%s", inet_ntoa(d[i].a.sin_addr), d[i].board,
                d[i].mac[0], d[i].mac[1], d[i].mac[2], d[i].mac[3], d[i].mac[4], d[i].mac[5],
                d[i].busy ? ", pouziva ho jiny program" : "");
      said = n;
    }
    if (n) {
      EnterCriticalSection(&t->lk);
      snprintf(t->st.ip, sizeof t->st.ip, "%s", inet_ntoa(d[pick < 0 ? 0 : pick].a.sin_addr));
      LeaveCriticalSection(&t->lk);
    }
    if (pick < 0) state(t, n ? SDR_BUSY : SDR_SEARCH);
    else {
      t->take = 0;
      t->dev = d[pick].a;
      t->dev.sin_port = htons(PORT);
      session(t);
      said = -1;
      if (!t->stop) state(t, SDR_SEARCH);
    }
    for (int i = 0; i < 10 && !t->stop && !t->take; i++) { share_in(t); Sleep(100); }
  }
  if (t->sh != INVALID_SOCKET) closesocket(t->sh);
  return 0;
}

Sdr *sdr_start(const char *host, int vfo, const long hz[2], const int lsb[2], int swap_iq,
               HWND hwnd, UINT msg, SdrAudioFn fn, void *user) {
  static int wsa;
  if (!wsa) {
    WSADATA w;
    if (WSAStartup(MAKEWORD(2, 2), &w)) return NULL;
    wsa = 1;
  }
  Sdr *t = calloc(1, sizeof *t);
  if (!t) return NULL;
  for (int i = 0; i < 2; i++) {
    t->v[i].iq = iq_new();
    t->hz[i] = hz[i];
    t->lsb[i] = lsb[i];
  }
  if (!t->v[0].iq || !t->v[1].iq) { iq_free(t->v[0].iq); iq_free(t->v[1].iq); free(t); return NULL; }
  snprintf(t->host, sizeof t->host, "%s", host ? host : "");
  t->p[0] = pan_new();                         /* without them there is only no band window */
  t->p[1] = pan_new();
  t->vfo = vfo == SDR_B;
  t->swap = swap_iq;
  t->hwnd = hwnd;
  t->msg = msg;
  t->fn = fn;
  t->user = user;
  t->s = t->sh = INVALID_SOCKET;
  t->st.lev_db[0] = t->st.lev_db[1] = -200;
  InitializeCriticalSection(&t->lk);
  tci_log("--- SDR start: %s ---", t->host[0] ? t->host : "hledam v siti");
  t->thread = CreateThread(NULL, 0, net, t, 0, NULL);
  if (!t->thread) { pan_free(t->p[0]); pan_free(t->p[1]); iq_free(t->v[0].iq); iq_free(t->v[1].iq); free(t); return NULL; }
  return t;
}

void sdr_stop(Sdr *t) {
  if (!t) return;
  t->stop = 1;
  WaitForSingleObject(t->thread, INFINITE);    /* every wait in it is short; the name lookup of a wrong host may take a while */
  CloseHandle(t->thread);
  DeleteCriticalSection(&t->lk);
  iq_free(t->v[0].iq);
  iq_free(t->v[1].iq);
  pan_free(t->p[0]);
  pan_free(t->p[1]);
  free(t);
  tci_log("--- SDR stop ---");
}
void sdr_tune(Sdr *t, int vfo, long hz, int lsb) { if (t) { t->hz[vfo == SDR_B] = hz; t->lsb[vfo == SDR_B] = lsb; } }
void sdr_listen(Sdr *t, int vfo) { if (t) t->vfo = vfo == SDR_B; }
void sdr_set_swap(Sdr *t, int swap_iq) { if (t) t->swap = swap_iq; }
void sdr_takeover(Sdr *t) { if (t) t->take = 1; }
void sdr_stats(Sdr *t, SdrStats *st) {
  EnterCriticalSection(&t->lk);
  *st = t->st;
  LeaveCriticalSection(&t->lk);
}
void sdr_pan_want(Sdr *t, int ants) { if (t) t->want = ants & 3; }
int sdr_pan(Sdr *t, unsigned *seq, short db[PAN_N], int *vfo, long *hz) {
  if (!t) return 0;
  EnterCriticalSection(&t->lk);
  const int fresh = t->pan_seq && t->pan_seq != *seq;
  if (fresh) {
    *seq = t->pan_seq;
    memcpy(db, t->pan.db, sizeof t->pan.db);
    *vfo = t->pan.vfo;
    *hz = t->pan.hz;
  }
  LeaveCriticalSection(&t->lk);
  return fresh;
}
