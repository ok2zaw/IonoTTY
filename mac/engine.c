/* engine.c — see engine.h. The DSP is win/main.c's (on_audio,
 * dsp_rebuild_locked, deep_thread, wav_thread, tci_audio), with pthreads.
 * GPL-3.0-or-later. */
#include "../port/plat.h"
#include "engine.h"
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#include "../third_party/miniaudio.h"

#include "../core/front.h"
#include "../core/zoomfft.h"
#include "../core/resample.h"
#include "../core/lowcut.h"
#ifdef IONOTTY_DEEP
#include "../core/deep.h"
#endif
#ifdef IONOTTY_DIV
#include "../core/diversity.h"
#endif
#include "../win/tci.h"

#define NDEC 2
#define SQSCALE 1024

static EngParams P;
static CRITICAL_SECTION g_lock;
static int g_inited;

static Front    *g_front;
static RttyDec  *g_dec[NDEC];
static Spectrum *g_spec;
static LowCut    g_lowcut;          /* on the receiver's audio, before everything */
static float     g_bins[SPEC_N / 2];
static int       g_bins_new;
static RttyChar  g_ring[ENG_NPANE][4096];
static unsigned  g_rhead[ENG_NPANE], g_rtail[ENG_NPANE];
static float     g_peak;
static int       g_tx;
static int       g_overflow;
static char      g_err[256];

/* XY tuning scope: mark and space band-passes, and a wide reference */
typedef struct { double b0, b1, b2, a1, a2, z1[2], z2[2]; int ns; } Bp2;
static Bp2       g_bpm, g_bps, g_bpr;
static float     g_xy_gref = 1.0f;
static float     g_xy[ENG_XY_N][3];
static unsigned  g_xyhead, g_xycnt;

static void bp_set(Bp2 *f, double fc, double bw, int ns) {
  f->ns = ns;
  const double w0 = 2.0 * M_PI * fc / ENG_FS, q = fc / bw, al = sin(w0) / (2.0 * q);
  const double a0 = 1.0 + al;
  f->b0 = al / a0; f->b1 = 0; f->b2 = -al / a0;
  f->a1 = -2.0 * cos(w0) / a0; f->a2 = (1.0 - al) / a0;
  memset(f->z1, 0, sizeof f->z1); memset(f->z2, 0, sizeof f->z2);
}
static float bp_run(Bp2 *f, float x) {
  double v = x;
  for (int k = 0; k < f->ns; k++) {
    const double y = f->b0 * v + f->z1[k];
    f->z1[k] = f->b1 * v - f->a1 * y + f->z2[k];
    f->z2[k] = f->b2 * v - f->a2 * y;
    v = y;
  }
  return (float)v;
}

#ifdef IONOTTY_DEEP
static DeepDec  *g_deep;
static unsigned  g_deep_gen;
static const DeepLex *g_lex;
static void deep_lex_apply(void) {
  if (g_deep) deep_set_lexicon(g_deep, P.deep_lex ? g_lex : NULL, 4.0, 2, P.deep_lex ? 2.0 : 0.0);
}
#endif
static int g_deep_state;

#ifdef IONOTTY_DIV
static Div *g_div;
static const DivMode g_div_modes[8] = { DIV_AUTO, DIV_MRC, DIV_NULL, DIV_MANUAL, DIV_SUM, DIV_L, DIV_R, DIV_OTHER };
static void div_apply_locked(void) {
  if (!g_div) g_div = div_new(ENG_FS);
  if (!g_div) return;
  div_set_tones(g_div, P.mark, P.space, P.baud);
  div_set_tc(g_div, P.div_tc);
  div_set_null(g_div, P.div_null_hz, P.div_null_bw);
  div_set_manual(g_div, P.div_phase, P.div_ratio);
  div_set_mode(g_div, g_div_modes[P.div_mode & 7]);
}
#endif

static double capture_hz(void) { return P.afc ? 60.0 : 20.0; }

/* zoomed spectrum of the shown span */
static ZoomFft *g_zoom;
static float    g_zb[ENG_ZB_MAX];
static int      g_zb_n, g_zb_new;
static double   g_zb_f0, g_zb_df;
static void zoom_rebuild_locked(void) {
  if (g_zoom) zoom_free(g_zoom);
  g_zoom = NULL;
  g_zb_new = 0;
  g_zb_n = 0;
  if (!P.span) return;
  double c = 0.5 * (P.mark + P.space);
  if (c - 0.5 * P.span < 0) c = 0.5 * P.span;
  g_zoom = zoom_new(ENG_FS, c, P.span);
}

static void dsp_rebuild_locked(void) {
  if (g_front) front_free(g_front);
  for (int i = 0; i < NDEC; i++) if (g_dec[i]) { rtty_free(g_dec[i]); g_dec[i] = NULL; }
  const double shift = fabs(P.space - P.mark);
  g_front = front_new(ENG_FS, P.mark, P.space, front_min_rate(shift, capture_hz()));
  lowcut_set(&g_lowcut, ENG_FS, lowcut_for(P.low_cut, P.mark, P.space, capture_hz()));
  {
    double bw = P.baud;
    if (bw > shift * 0.5) bw = shift * 0.5;
    if (bw < 30) bw = 30;
    bp_set(&g_bpm, P.mark, bw, 2);
    bp_set(&g_bps, P.space, bw, 2);
    const double bwr = shift + 4.0 * P.baud;
    bp_set(&g_bpr, 0.5 * (P.mark + P.space), bwr, 1);
    g_xy_gref = (float)(1.0 / sqrt(1.0 + (shift / bwr) * (shift / bwr)));
  }
  RttyParams p;
  memset(&p, 0, sizeof p);
  p.tuned = 1;
  p.afc = P.afc;
  p.sync = 1;
  p.ml = 1;
  p.sq_llr = 5.0;
  p.sq_q = 2.5;
  p.rate = front_out_rate(g_front);
  p.baud = P.baud;
  p.shift = shift;
  p.capture_hz = capture_hz();
  p.uos = P.uos;
  p.raw = 1;
  p.rev = P.rev;
  g_dec[0] = rtty_new(&p);
  p.ml = 0;
  p.bayes = 1;
  p.sq_llr = 2.0;
  g_dec[1] = rtty_new(&p);
  zoom_rebuild_locked();
#ifdef IONOTTY_DIV
  div_apply_locked();
#endif
  g_deep_state = 0;
#ifdef IONOTTY_DEEP
  if (g_deep) deep_free(g_deep);
  g_deep = NULL;
  g_deep_gen++;
  if (P.deep_on) {
    if (deep_net_error()) g_deep_state = 3;
    else if (fabs(P.baud - 45.45) > 3.0 || fabs(shift - 170.0) > 15.0) g_deep_state = 2;
    else {
      g_deep = deep_new(ENG_FS, P.mark, P.space, P.rev, P.deep_mode ? 2.0 : 0.25);
      if (g_deep) deep_set_window(g_deep, P.deep_mode ? 8.0 : 6.0, 0.25);
      deep_lex_apply();
      g_deep_state = g_deep ? 1 : 3;
    }
  }
#endif
}

#define RING_N (sizeof g_ring[0] / sizeof g_ring[0][0])
static void ring_put(int k, const RttyChar *c) {
  unsigned next = (g_rhead[k] + 1) % RING_N;
  if (next == g_rtail[k]) return;
  g_ring[k][g_rhead[k]] = *c;
  g_rhead[k] = next;
}

#ifdef IONOTTY_DEEP
static volatile LONG g_deep_quit;
static HANDLE g_deep_th;
static DWORD deep_thread(LPVOID arg) {
  (void)arg;
  static float win[DEEP_WINDOW];
  static RttyChar out[1024];
  while (!g_deep_quit) {
    int64_t start; uint32_t idx; unsigned gen = 0; int got = 0, wl = 0;
    EnterCriticalSection(&g_lock);
    if (g_deep && deep_take(g_deep, win, &start, &idx)) { got = 1; gen = g_deep_gen; wl = deep_window_len(g_deep); }
    LeaveCriticalSection(&g_lock);
    if (!got) { Sleep(10); continue; }
    const DWORD t0 = GetTickCount();
    DeepTokens *t = deep_infer(win, wl, start, idx);
    {
      static DWORD sum, n, t_log;
      sum += GetTickCount() - t0;
      if (++n >= 20) {
        const DWORD hop_ms = P.deep_mode ? 2000 : 250, avg = sum / n, now = GetTickCount();
        if (avg > hop_ms * 9 / 10 && now - t_log > 30000) {
          tci_log("! Dekoder C nestiha: okno trva %lu ms, krok je %lu ms. Zkus C low CPU.",
                  (unsigned long)avg, (unsigned long)hop_ms);
          t_log = now;
        }
        sum = n = 0;
      }
    }
    if (!t) continue;
    EnterCriticalSection(&g_lock);
    if (g_deep && gen == g_deep_gen) {
      const int nc = deep_merge(g_deep, start, t, 0.0, out, 1024);
      for (int i = 0; i < nc; i++) ring_put(2, &out[i]);
    }
    LeaveCriticalSection(&g_lock);
    deep_tokens_free(t);
  }
  return 0;
}
#endif

/* n stereo frames at ENG_FS */
static void feed(const float *x, unsigned n) {
  float mono[4096];
  float iq[4096 * 2];
  RttyChar text[512];
  while (n > 0) {
    unsigned m = n > 4096 ? 4096 : n;
    EnterCriticalSection(&g_lock);
#ifdef IONOTTY_DIV
    if (P.source == 3 && g_div) div_process_lr(g_div, x, mono, (int)m);
    else
#endif
    for (unsigned i = 0; i < m; i++) {
      const float l = x[2 * i], r = x[2 * i + 1];
      mono[i] = P.source == 1 ? l : P.source == 2 ? r : 0.5f * (l + r);
    }
    /* the level meter shows the input itself; everything after it gets the low cut */
    float pk = 0;
    for (unsigned i = 0; i < m; i++) if (fabsf(mono[i]) > pk) pk = fabsf(mono[i]);
    lowcut_run(&g_lowcut, mono, (int)m);
    if (g_front && g_dec[0]) {
      int k = front_process(g_front, mono, (int)m, iq, 4096);
      if (pk > g_peak) g_peak = pk;
      if (pk > 0.75f) g_overflow = 1;
#ifdef IONOTTY_DEEP
      if (!g_tx && g_deep) deep_push(g_deep, mono, (int)m);
#endif
      if (!g_tx) {
        for (int d = 0; d < NDEC; d++) {
          if (!g_dec[d]) continue;
          int nc = rtty_process_ex(g_dec[d], iq, k, text, 512);
          for (int i = 0; i < nc; i++) ring_put(d, &text[i]);
        }
        if (P.afc) {
          RttyStatus as;
          rtty_status(g_dec[0], &as);
          const double o = as.centre_hz * (P.mark > P.space ? 1.0 : -1.0);
#ifdef IONOTTY_DEEP
          if (g_deep) deep_set_offset(g_deep, o);
#endif
#ifdef IONOTTY_DIV
          if (g_div && P.source == 3) div_set_tones(g_div, P.mark + o, P.space + o, P.baud);
#endif
          (void)o;
        }
      }
    }
    for (unsigned i = 0; i < m; i++) {
      g_xy[g_xyhead][0] = bp_run(&g_bpm, mono[i]);
      g_xy[g_xyhead][1] = bp_run(&g_bps, mono[i]);
      g_xy[g_xyhead][2] = bp_run(&g_bpr, mono[i]);
      g_xyhead = (g_xyhead + 1) % ENG_XY_N;
    }
    g_xycnt += m;
    if (g_zoom && zoom_feed(g_zoom, mono, (int)m)) {
      int zn;
      const float *zb = zoom_bins(g_zoom, &zn, &g_zb_f0, &g_zb_df);
      if (zn > ENG_ZB_MAX) zn = ENG_ZB_MAX;
      memcpy(g_zb, zb, sizeof(float) * (size_t)zn);
      g_zb_n = zn;
      g_zb_new = 1;
    }
    if (g_spec && spectrum_feed(g_spec, mono, (int)m)) {
      memcpy(g_bins, spectrum_bins(g_spec), sizeof g_bins);
      g_bins_new = 1;
    }
    LeaveCriticalSection(&g_lock);
    x += 2 * m;
    n -= m;
  }
}

/* ---- inputs ------------------------------------------------------------------ */

static ma_context g_ctx;
static int        g_ctx_ok;
static ma_device  g_dev;
static int        g_dev_ok;

static Resampler *g_dev_rs;   /* device rate → ENG_FS (1.2.x; was miniaudio's linear + 4th order) */

static void on_audio(ma_device *dev, void *out, const void *in, ma_uint32 n) {
  (void)dev; (void)out;
  if (!g_dev_rs) { feed((const float *)in, n); return; }
  static float y[2 * 4096];
  const float *x = (const float *)in;
  while (n > 0) {
    const int m = n > 1024 ? 1024 : (int)n;
    const int k = rs_process(g_dev_rs, x, m, y);
    if (k > 0) feed(y, (unsigned)k);
    x += 2 * m;
    n -= (ma_uint32)m;
  }
}

static char   g_wav[1024];
static int    g_wav_rt;
static HANDLE g_wav_th;
static volatile LONG g_wav_stop, g_wav_done;

static DWORD wav_thread(LPVOID arg) {
  (void)arg;
  FILE *fp = fopen(g_wav, "rb");
  if (!fp) { snprintf(g_err, sizeof g_err, "wav: cannot open"); g_wav_done = 1; return 0; }
  unsigned char hdr[12];
  int ch = 1, rate = 11025, bits = 16;
  long data_len = -1;
  if (fread(hdr, 1, 12, fp) != 12 || memcmp(hdr, "RIFF", 4) || memcmp(hdr + 8, "WAVE", 4)) {
    fclose(fp); snprintf(g_err, sizeof g_err, "wav: not a WAV file"); g_wav_done = 1; return 0;
  }
  for (;;) {
    unsigned char c[8];
    if (fread(c, 1, 8, fp) != 8) break;
    long len = c[4] | (c[5] << 8) | (c[6] << 16) | ((long)c[7] << 24);
    if (!memcmp(c, "fmt ", 4)) {
      unsigned char f[64];
      long k = len < 64 ? len : 64;
      if (fread(f, 1, (size_t)k, fp) != (size_t)k) break;
      if (len > k) fseek(fp, len - k, SEEK_CUR);
      ch = f[2] | (f[3] << 8);
      rate = f[4] | (f[5] << 8) | (f[6] << 16) | (f[7] << 24);
      bits = f[14] | (f[15] << 8);
    } else if (!memcmp(c, "data", 4)) {
      data_len = len;
      break;
    } else fseek(fp, len + (len & 1), SEEK_CUR);
  }
  if (data_len < 0 || bits != 16 || ch < 1 || ch > 2 || rate < 4000) {
    fclose(fp); snprintf(g_err, sizeof g_err, "wav: needs 16-bit PCM, mono or stereo"); g_wav_done = 1; return 0;
  }
  /* to ENG_FS through core/resample.c, 40 ms of input at a time */
  Resampler *rs = rs_new(rate, ENG_FS, 2);
  const int block = (rate + 12) / 25;
  short *in = malloc(sizeof(short) * 2 * (size_t)block);
  float *x = malloc(sizeof(float) * 2 * (size_t)block);
  float *out = rs ? malloc(sizeof(float) * 2 * (size_t)rs_max_out(rs, block)) : NULL;
  if (!rs || !in || !x || !out) { snprintf(g_err, sizeof g_err, "wav: out of memory"); goto eof; }
  const DWORD t0 = GetTickCount();
  long done_blocks = 0;
  while (!g_wav_stop) {
    const size_t got = fread(in, (size_t)(2 * ch), (size_t)block, fp);
    if (!got) goto eof;
    for (size_t i = 0; i < got; i++) {
      x[2 * i] = in[i * ch] / 32768.0f;
      x[2 * i + 1] = in[i * ch + ch - 1] / 32768.0f;
    }
    const int k = rs_process(rs, x, (int)got, out);
    if (k > 0) feed(out, (unsigned)k);
    done_blocks++;
    if (g_wav_rt) {
      const DWORD due = t0 + (DWORD)(done_blocks * 40);
      const DWORD now = GetTickCount();
      if ((LONG)(due - now) > 0) Sleep(due - now);
    }
  }
eof:
  free(in); free(x); free(out);
  rs_free(rs);
  fclose(fp);
  if (strncmp(g_err, "wav:", 4)) snprintf(g_err, sizeof g_err, "wav: end of file");
  g_wav_done = 1;
  return 0;
}

static Tci *g_tci;
static volatile long long g_tci_vfo;
static volatile int g_tci_lsb;

static void tci_audio(void *user, const float *lr, int n, int rate) {
  (void)user;
  static Resampler *rs;
  static float out[2 * 4096];
  if (rate <= 0) return;
  if (!rs || rs_fin(rs) != rate) {
    rs_free(rs);
    rs = rs_new(rate, ENG_FS, 2);
    if (!rs) return;
  }
  while (n > 0) {
    const int m = n > 1024 ? 1024 : n;
    const int k = rs_process(rs, lr, m, out);
    if (k > 0) feed(out, (unsigned)k);
    lr += 2 * m;
    n -= m;
  }
}

void eng_stop(void) {
  if (g_wav_th) {
    g_wav_stop = 1;
    WaitForSingleObject(g_wav_th, 2000);
    CloseHandle(g_wav_th);
    g_wav_th = NULL;
  }
  if (g_dev_ok) { ma_device_uninit(&g_dev); g_dev_ok = 0; }
  rs_free(g_dev_rs);
  g_dev_rs = NULL;
  if (g_tci) { tci_stop(g_tci); g_tci = NULL; }
  g_tci_vfo = 0;
  g_tci_lsb = 0;
}

static int ctx_init(void) {
  if (g_ctx_ok) return 1;
  if (ma_context_init(NULL, 0, NULL, &g_ctx) != MA_SUCCESS) return 0;
  g_ctx_ok = 1;
  return 1;
}

int eng_devices(char (*names)[256], int max) {
  if (!ctx_init()) return 0;
  ma_device_info *infos = NULL;
  ma_uint32 count = 0;
  if (ma_context_get_devices(&g_ctx, NULL, NULL, &infos, &count) != MA_SUCCESS) return 0;
  int n = 0;
  for (ma_uint32 i = 0; i < count && n < max; i++) snprintf(names[n++], 256, "%s", infos[i].name);
  return n;
}

int eng_start_device(const char *name) {
  eng_stop();
  g_err[0] = 0;
  if (!ctx_init()) { snprintf(g_err, sizeof g_err, "audio: no backend"); return 0; }
  ma_device_config cfg = ma_device_config_init(ma_device_type_capture);
  cfg.capture.format = ma_format_f32;
  cfg.capture.channels = 2;
  cfg.sampleRate = 0;                       /* the device's own rate */
  cfg.periodSizeInMilliseconds = 40;
  cfg.dataCallback = on_audio;
  ma_device_info *infos = NULL;
  ma_uint32 count = 0;
  if (name && name[0] && ma_context_get_devices(&g_ctx, NULL, NULL, &infos, &count) == MA_SUCCESS)
    for (ma_uint32 i = 0; i < count; i++)
      if (!strcmp(infos[i].name, name)) { cfg.capture.pDeviceID = &infos[i].id; break; }
  if (ma_device_init(&g_ctx, &cfg, &g_dev) != MA_SUCCESS) {
    snprintf(g_err, sizeof g_err, "audio: cannot open the input");
    return 0;
  }
  if (g_dev.sampleRate != (ma_uint32)ENG_FS) g_dev_rs = rs_new(g_dev.sampleRate, ENG_FS, 2);
  if (ma_device_start(&g_dev) != MA_SUCCESS) {
    ma_device_uninit(&g_dev);
    rs_free(g_dev_rs);
    g_dev_rs = NULL;
    snprintf(g_err, sizeof g_err, "audio: cannot start the input (microphone permission?)");
    return 0;
  }
  g_dev_ok = 1;
  return 1;
}

int eng_start_wav(const char *path, int realtime) {
  eng_stop();
  g_err[0] = 0;
  snprintf(g_wav, sizeof g_wav, "%s", path);
  g_wav_rt = realtime;
  g_wav_stop = 0;
  g_wav_done = 0;
  g_wav_th = CreateThread(NULL, 0, wav_thread, NULL, 0, NULL);
  return g_wav_th != NULL;
}
int eng_wav_done(void) { return g_wav_done; }

int eng_start_tci(const char *host, int port, void *hwnd, unsigned msg) {
  eng_stop();
  g_err[0] = 0;
  g_tci = tci_start(host, port, 1, hwnd, msg, tci_audio, NULL, NULL);
  return g_tci != NULL;
}
int eng_tci_up(void) { return g_tci && tci_up(g_tci); }
long long eng_tci_vfo(void) { return g_tci_vfo; }
int eng_tci_lsb(void) { return g_tci_lsb; }
const char *eng_tci_server(void) { return g_tci ? tci_server(g_tci) : ""; }
void eng_tci_event(unsigned w, long l) {
  if (w == TCI_EV_VFO) g_tci_vfo = l;
  else if (w == TCI_EV_MODE) g_tci_lsb = (int)l;
  else if (w == TCI_EV_DOWN) { g_tci_vfo = 0; g_tci_lsb = 0; }
}

const char *eng_error(void) { return g_err; }

/* ---- control ------------------------------------------------------------------ */

void eng_default_params(EngParams *p) {
  memset(p, 0, sizeof *p);
  p->mark = 2125; p->space = 2295; p->baud = 45.45;
  p->afc = 1; p->uos = 1;
  p->deep_on = 1;
  p->deep_lex = 1;
  p->low_cut = LOW_CUT_HZ;
  p->div_tc = 1.0; p->div_null_bw = 100;
}

int eng_init(void) {
  if (g_inited) return 1;
  signal(SIGPIPE, SIG_IGN);           /* a dropped TCI socket must not kill us */
  InitializeCriticalSection(&g_lock);
  eng_default_params(&P);
  g_spec = spectrum_new(ENG_FS);
  EnterCriticalSection(&g_lock);
  dsp_rebuild_locked();
  LeaveCriticalSection(&g_lock);
#ifdef IONOTTY_DEEP
  g_deep_quit = 0;
  g_deep_th = CreateThread(NULL, 0, deep_thread, NULL, 0, NULL);
#endif
  g_inited = 1;
  return 1;
}

void eng_shutdown(void) {
  if (!g_inited) return;
  eng_stop();
#ifdef IONOTTY_DEEP
  g_deep_quit = 1;
  if (g_deep_th) { WaitForSingleObject(g_deep_th, 3000); CloseHandle(g_deep_th); g_deep_th = NULL; }
#endif
  if (g_ctx_ok) { ma_context_uninit(&g_ctx); g_ctx_ok = 0; }
  g_inited = 0;
}

void eng_set_params(const EngParams *p) {
  EnterCriticalSection(&g_lock);
  const int only_span = P.mark == p->mark && P.space == p->space && P.baud == p->baud && P.afc == p->afc &&
                        P.rev == p->rev && P.uos == p->uos && P.deep_on == p->deep_on &&
                        P.deep_mode == p->deep_mode && P.source == p->source;
  const int lex_changed = P.deep_lex != p->deep_lex;
  P = *p;
  if (only_span) {
    zoom_rebuild_locked();
#ifdef IONOTTY_DIV
    div_apply_locked();
#endif
#ifdef IONOTTY_DEEP
    if (lex_changed) deep_lex_apply();
#endif
  } else dsp_rebuild_locked();
  (void)lex_changed;
  LeaveCriticalSection(&g_lock);
}

void eng_get_params(EngParams *p) {
  EnterCriticalSection(&g_lock);
  *p = P;
  LeaveCriticalSection(&g_lock);
}

void eng_set_lexicon(const struct DeepLex *lex) {
#ifdef IONOTTY_DEEP
  EnterCriticalSection(&g_lock);
  g_lex = lex;
  deep_lex_apply();
  LeaveCriticalSection(&g_lock);
#else
  (void)lex;
#endif
}

void eng_set_tx(int tx) { g_tx = tx; }

int eng_level(const RttyStatus *st) {
  if (!st->acquired) return 0;
  int v = (int)(st->snr_db * 33.0);
  return v < 0 ? 0 : v > SQSCALE - 1 ? SQSCALE - 1 : v;
}

void eng_poll(EngPoll *o) {
  static RttyChar text[ENG_NPANE][4096];
  static float prev[SPEC_N / 2];
  static int primed;
  static float zd[ENG_ZB_MAX];
  static int zd_n;
  static double zd_f0, zd_df;
  static unsigned xy_last;
  float bins[SPEC_N / 2];
  EnterCriticalSection(&g_lock);
  for (int k = 0; k < ENG_NPANE; k++) {
    int n = 0;
    while (g_rtail[k] != g_rhead[k] && n < 4096) {
      text[k][n++] = g_ring[k][g_rtail[k]];
      g_rtail[k] = (g_rtail[k] + 1) % RING_N;
    }
    o->text[k] = text[k];
    o->n[k] = n;
  }
  o->have_bins = g_bins_new;
  if (g_bins_new) { memcpy(bins, g_bins, sizeof bins); g_bins_new = 0; }
  o->have_zoom = 0;
  if (!g_zoom) zd_n = 0;
  else if (g_zb_new) {
    const int same = zd_n == g_zb_n && zd_f0 == g_zb_f0 && zd_df == g_zb_df;
    for (int i = 0; i < g_zb_n; i++) {
      const float l = g_zb[i > 0 ? i - 1 : 0], r = g_zb[i < g_zb_n - 1 ? i + 1 : i];
      const float v = 0.25f * l + 0.5f * g_zb[i] + 0.25f * r;
      zd[i] = same ? zd[i] + 0.6f * (v - zd[i]) : v;
    }
    zd_n = g_zb_n; zd_f0 = g_zb_f0; zd_df = g_zb_df;
    g_zb_new = 0;
    o->have_zoom = 1;
  }
  o->zoom_n = zd_n;
  if (zd_n) memcpy(o->zoom, zd, sizeof(float) * (size_t)zd_n);
  o->zoom_f0 = zd_f0; o->zoom_df = zd_df;
  o->peak = g_peak; g_peak = 0;
  o->overflow = g_overflow; g_overflow = 0;
  if (g_dec[0]) rtty_status(g_dec[0], &o->st); else memset(&o->st, 0, sizeof o->st);
  o->deep_state = g_deep_state;
  o->xy_gref = g_xy_gref;
  {
    const unsigned d = g_xycnt - xy_last;
    xy_last = g_xycnt;
    o->xy_new = d > ENG_XY_N ? ENG_XY_N : (int)d;
  }
  for (int i = 0; i < ENG_XY_N; i++) {
    const unsigned j = (g_xyhead + (unsigned)i) % ENG_XY_N;
    o->xy[i][0] = g_xy[j][0]; o->xy[i][1] = g_xy[j][1]; o->xy[i][2] = g_xy[j][2];
  }
  LeaveCriticalSection(&g_lock);
  if (o->have_bins) {
    for (int i = 0; i < SPEC_N / 2; i++) {
      const float l = bins[i > 0 ? i - 1 : 0], r = bins[i < SPEC_N / 2 - 1 ? i + 1 : i];
      const float v = 0.25f * l + 0.5f * bins[i] + 0.25f * r;
      prev[i] = primed ? prev[i] + 0.6f * (v - prev[i]) : v;
    }
    primed = 1;
  }
  memcpy(o->bins, prev, sizeof prev);
}
