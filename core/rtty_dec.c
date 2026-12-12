/* rtty_dec.c — RTTY decoder, ported from IonoSpotter's decode_rtty.c
 * (ok1hra/ionospotter, GPL-3.0-or-later). The algorithm and its measured
 * constants are unchanged; see that file for the reasoning behind each.
 *
 *   pair finder   Hann 128-pt periodogram (hop 32), EMA-averaged; the best
 *                 mark/space pair `shift` apart within ±capture of the
 *                 nominal centre, scored by the WEAKER tone; then tracked.
 *   demodulator   two NCOs at centre ± shift/2, one-bit moving sums
 *                 (matched filter), per-tone peak trackers (ATC).
 *   UART ×2       start-bit anchored, normal and reversed polarity; the one
 *                 that sustains valid framing is elected.
 *   squelch       pair above floor AND anti-correlated tone envelopes AND
 *                 sustained valid-frame rate; tone presence per character.
 *
 * GPL-3.0-or-later.
 */
#include "rtty_dec.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define MAXD(a, b) ((a) > (b) ? (a) : (b))
#define MIND(a, b) ((a) < (b) ? (a) : (b))

#define RT_FFT      128
#define RT_LOG2FFT  7
#define RT_HOP      32
#define RT_TONE_WIN 2
#define RT_MS_MAX   256
#define RT_PEND     24

#define RT_ACQ_RATIO 8.0
/* tuned-mode AFC (0.11.1): its own PSD averaged over RT_AFC_TAU s, and the
 * centre moved RT_AFC_GAIN of the way each hop (~64 ms): a 40 Hz jump is
 * within 5 Hz in ~1 s (0.11.0: 0.8 s / 0.1, ~2 s, and ~4 Hz off) */
#define RT_AFC_TAU   0.25
#define RT_AFC_GAIN  0.2
#define RT_REL_RATIO 3.0
#define RT_REL_SECS  2.0

#define RT_OK_BAR     0.55
#define RT_OK_CLOSE   0.35
#define RT_CORR_BAR   (-0.35)
#define RT_CORR_CLOSE (-0.15)
#define RT_PRES_BAR   0.35
#define RT_ACQ_PROVE  1.2
#define RT_SETTLE     0.7

#define ITA2_FIGS 0x1B
#define ITA2_LTRS 0x1F
#define ITA2_SP   0x04
#define ITA2_CR   0x08
#define ITA2_LF   0x02

static const char ita2_ltrs[32] = {
  0,   'E', '\n', 'A', ' ', 'S', 'I', 'U',
  '\r','D', 'R',  'J', 'N', 'F', 'C', 'K',
  'T', 'Z', 'L',  'W', 'H', 'Y', 'P', 'Q',
  'O', 'B', 'G',  0,   'M', 'X', 'V', 0,
};
static const char ita2_figs[32] = {
  0,   '3', '\n', '-', ' ', '\a','8', '7',
  '\r','$', '4',  '\'', ',', '!', ':', '(',
  '5', '"', ')',  '2', '#', '6', '0', '1',
  '9', '?', '&',  0,   '.', '/', ';', 0,
};

/* --- UART -------------------------------------------------------------- */

typedef enum { UART_HUNT = 0, UART_START, UART_DATA, UART_WAIT } UartPhase;

typedef struct {
  UartPhase phase;
  double    t, next_pt;
  unsigned  bit, code;
  double    ok_ema;
  int       prev_mark;
} RtUart;

static int uart_step(RtUart *u, int mark, double bit_len, double stop_wait, unsigned *code) {
  int framed = 0;
  switch (u->phase) {
  case UART_WAIT:
    u->t += 1.0;
    if (u->t >= u->next_pt) u->phase = UART_HUNT;
    break;
  case UART_HUNT:
    if (u->prev_mark && !mark) { u->phase = UART_START; u->t = 0.0; }
    break;
  case UART_START:
    u->t += 1.0;
    if (u->t >= 0.5 * bit_len) {
      if (!mark) {
        u->phase = UART_DATA; u->bit = 0; u->code = 0;
        u->next_pt = 1.5 * bit_len;
      } else {
        u->phase = UART_HUNT;
      }
    }
    break;
  case UART_DATA:
    u->t += 1.0;
    if (u->t >= u->next_pt) {
      if (u->bit < 5) {
        if (mark) { u->code |= 1u << u->bit; }
        u->bit++;
        u->next_pt = (1.5 + u->bit) * bit_len;
      } else {
        if (mark) {
          u->ok_ema += 0.15 * (1.0 - u->ok_ema);
          *code = u->code;
          framed = 1;
          if (stop_wait > 0) {
            u->phase = UART_WAIT;
            u->next_pt = u->t + stop_wait * bit_len;
            break;
          }
        } else {
          u->ok_ema += 0.15 * (0.0 - u->ok_ema);
        }
        u->phase = UART_HUNT;
      }
    }
    break;
  }
  u->prev_mark = mark;
  return framed;
}

static void uart_reset(RtUart *u) { u->phase = UART_HUNT; u->prev_mark = 1; }

/* --- tiny radix-2 FFT (128 points) -------------------------------------- */

static void fft128(float *re, float *im, const float *cs, const float *sn) {
  const int n = RT_FFT;
  for (int i = 1, j = 0; i < n; i++) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) { j ^= bit; }
    j ^= bit;
    if (i < j) {
      float t = re[i]; re[i] = re[j]; re[j] = t;
      t = im[i]; im[i] = im[j]; im[j] = t;
    }
  }
  for (int len = 2; len <= n; len <<= 1) {
    const int step = n / len;
    for (int i = 0; i < n; i += len) {
      for (int k = 0; k < len / 2; k++) {
        const float wr = cs[k * step], wi = -sn[k * step];
        const int a = i + k, b = i + k + len / 2;
        const float xr = re[b] * wr - im[b] * wi;
        const float xi = re[b] * wi + im[b] * wr;
        re[b] = re[a] - xr; im[b] = im[a] - xi;
        re[a] += xr;        im[a] += xi;
      }
    }
  }
}

/* --- state --------------------------------------------------------------- */

struct RttyDec {
  RttyParams prm;
  double rate, baud, half, bit_len, capture;
  unsigned ms_len;

  float fre[RT_FFT], fim[RT_FFT], tw_c[RT_FFT], tw_s[RT_FFT];
  float win[RT_FFT];
  float wbuf[2 * RT_FFT];
  unsigned wpos, wfill, hop_fill;
  double psd[RT_FFT];
  double psd_afc[RT_FFT]; /* faster PSD the AFC reads (tuned mode)          */
  int primed;
  double alpha, alpha_afc;

  int acq;
  double center_hz, pair_q, lost_s;

  double ph_m, ph_s;
  float mr[RT_MS_MAX], mi[RT_MS_MAX], sr[RT_MS_MAX], si[RT_MS_MAX];
  unsigned ms_pos;
  double msum_r, msum_i, ssum_r, ssum_i;
  double mpk, spk, k_pk;

  double c_m, c_s, c_ms, c_mm, c_ss, k_corr, corr;
  double presence, k_pres, acq_samps;

  RtUart uart[2];
  unsigned elected, shift;
  int last_was_sp;

  RttyChar pend[RT_PEND];
  unsigned npend;
  int emitted, sq_open;

  /* soft frame sync */
  float  *yr;          /* ring of slicer values                           */
  unsigned yr_len;
  long   n;            /* samples seen since acquisition                 */
  double next_tau;     /* earliest start time still to examine           */
  int    locked;
  double q_ema;        /* smoothed pair_q (tuned squelch)                 */
  /* ML slicer: per tone power while keyed (p_on) and noise while not */
  double ml_pm, ml_ps, ml_nm, ml_ns, ml_ka, ml_kn;
  int    ml_init;
  double llr_ema;      /* running mean |LLR| per character               */
};

RttyDec *rtty_new(const RttyParams *p) {
  RttyDec *st = calloc(1, sizeof *st);
  if (!st) return NULL;
  st->prm     = *p;
  st->rate    = p->rate > 0 ? p->rate : 500.0;
  st->baud    = p->baud > 0 ? p->baud : 45.45;
  st->half    = (p->shift > 0 ? p->shift : 170.0) / 2.0;
  st->bit_len = st->rate / st->baud;
  {
    double ms = (p->sub > 1 && p->sync ? st->bit_len / p->sub : st->bit_len) + 0.5;
    if (ms < 2) ms = 2;
    if (ms > RT_MS_MAX) ms = RT_MS_MAX;
    st->ms_len = (unsigned)ms;
  }
  const double bin_hz = st->rate / RT_FFT;
  const double lim = st->rate / 2.0 - st->half - RT_TONE_WIN * bin_hz;
  st->capture = p->capture_hz > 0 ? MIND(p->capture_hz, lim) : lim;
  if (st->capture < bin_hz) st->capture = bin_hz;
  for (unsigned i = 0; i < RT_FFT; i++) {
    st->win[i]  = 0.5f - 0.5f * cosf(2.0f * (float)M_PI * i / (RT_FFT - 1));
    st->tw_c[i] = cosf(2.0f * (float)M_PI * i / RT_FFT);
    st->tw_s[i] = sinf(2.0f * (float)M_PI * i / RT_FFT);
  }
  st->alpha  = (double)RT_HOP / (st->rate * 0.8);
  st->alpha_afc = (double)RT_HOP / (st->rate * RT_AFC_TAU);
  if (st->alpha_afc > 1.0) st->alpha_afc = 1.0;
  st->k_pk   = 1.0 - exp(-1.0 / (st->rate * 2.5));
  st->k_corr = 1.0 - exp(-1.0 / (st->rate * 1.0));
  st->k_pres = 1.0 - exp(-1.0 / (st->rate * 0.06));
  st->elected = p->rev ? 1 : 0;
  uart_reset(&st->uart[0]);
  uart_reset(&st->uart[1]);
  st->ml_ka = 1.0 - exp(-1.0 / (st->rate * 0.15));   /* fading: ~0.15 s  */
  st->ml_kn = 1.0 - exp(-1.0 / (st->rate * 1.0));    /* noise: ~1 s      */
  st->yr_len = (unsigned)(st->bit_len * 24) + 64;
  st->yr = calloc(st->yr_len, sizeof(float));
  if (p->tuned) {
    st->acq = 1;
    st->center_hz = 0.0;
    st->c_m = st->c_s = 0.5;
    st->c_mm = st->c_ss = 0.30;
    st->c_ms = 0.25;
    st->presence = 1.0;
    st->acq_samps = 0.0;
  }
  return st;
}

void rtty_free(RttyDec *d) {
  if (d) free(d->yr);
  free(d);
}

static unsigned bin_at(const RttyDec *st, double hz) {
  const double bin_hz = st->rate / RT_FFT;
  int b = (int)floor(hz / bin_hz + 0.5);
  return (unsigned)((b % RT_FFT + RT_FFT) % RT_FFT);
}

static double tone_centroid(const RttyDec *st, double hz, double floor_p) {
  const unsigned c = bin_at(st, hz);
  const double bin_hz = st->rate / RT_FFT;
  double psum = 0.0, wsum = 0.0;
  for (int d = -RT_TONE_WIN; d <= RT_TONE_WIN; d++) {
    const unsigned b = (c + (unsigned)(d + RT_FFT)) % RT_FFT;
    const double w = MAXD(st->psd[b] - floor_p, 0.0);
    const double f = ((b <= RT_FFT / 2) ? (double)b : (double)b - RT_FFT) * bin_hz;
    psum += w;
    wsum += w * f;
  }
  return psum > 0.0 ? wsum / psum : hz;
}

/* A tone's frequency for the AFC: the strongest bin within ±RT_TONE_WIN
 * of hz, refined by a Gaussian fit through it and its neighbours. (A
 * centroid over a window that is not centred on the tone leans toward the
 * window's centre: the pair's search grid is not aligned with the tones,
 * so both tones leaned the same way and the AFC sat ~4 Hz off.) */
static double tone_peak(const RttyDec *st, const double *psd, double hz) {
  const double bin_hz = st->rate / RT_FFT;
  const unsigned c = bin_at(st, hz);
  int best = 0;
  double bp = -1.0;
  for (int d = -RT_TONE_WIN; d <= RT_TONE_WIN; d++) {
    const double p = psd[(c + (unsigned)(d + RT_FFT)) % RT_FFT];
    if (p > bp) { bp = p; best = d; }
  }
  const unsigned k = (c + (unsigned)(best + RT_FFT)) % RT_FFT;
  const double a = log(MAXD(psd[(k + RT_FFT - 1) % RT_FFT], 1e-30));
  const double b = log(MAXD(psd[k], 1e-30));
  const double g = log(MAXD(psd[(k + 1) % RT_FFT], 1e-30));
  const double den = a - 2.0 * b + g;
  double delta = den < -1e-12 ? 0.5 * (a - g) / den : 0.0;
  if (delta > 0.5) delta = 0.5;
  if (delta < -0.5) delta = -0.5;
  const double kb = (k <= RT_FFT / 2) ? (double)k : (double)k - RT_FFT;
  return (kb + delta) * bin_hz;
}

static double nth_smallest(double *v, unsigned n, unsigned k) {
  unsigned lo = 0, hi = n - 1;
  while (lo < hi) {
    const double pivot = v[(lo + hi) / 2];
    unsigned i = lo, j = hi;
    while (i <= j) {
      while (v[i] < pivot) { i++; }
      while (v[j] > pivot) { j--; }
      if (i <= j) {
        const double t = v[i]; v[i] = v[j]; v[j] = t;
        i++;
        if (j == 0) { break; }
        j--;
      }
    }
    if (k <= j) hi = j;
    else if (k >= i) lo = i;
    else break;
  }
  return v[k];
}

static void release(RttyDec *st) {
  st->acq = 0; st->npend = 0; st->sq_open = 0; st->shift = 0;
  st->uart[0].ok_ema *= 0.5;
  st->uart[1].ok_ema *= 0.5;
  uart_reset(&st->uart[0]);
  uart_reset(&st->uart[1]);
}

/* the strongest pair (weaker tone over floor) with its centre in [lo, hi] */
static double pair_best(const RttyDec *st, const double *psd, double floor_p,
                        double lo, double hi, double *at) {
  const double bin_hz = st->rate / RT_FFT;
  double best_q = 0.0, best_c = lo;
  for (double c = lo; c <= hi + 1e-9; c += bin_hz) {
    double pm = 0.0, ps = 0.0;
    for (int d = -RT_TONE_WIN; d <= RT_TONE_WIN; d++) {
      pm = MAXD(pm, psd[(bin_at(st, c + st->half) + (unsigned)(d + RT_FFT)) % RT_FFT]);
      ps = MAXD(ps, psd[(bin_at(st, c - st->half) + (unsigned)(d + RT_FFT)) % RT_FFT]);
    }
    const double q = MIND(pm, ps) / floor_p;
    if (q > best_q) { best_q = q; best_c = c; }
  }
  if (at) *at = best_c;
  return best_q;
}

static void pair_scan(RttyDec *st) {
  for (unsigned i = 0; i < RT_FFT; i++) {
    const unsigned idx = (st->wpos + i) % RT_FFT;
    st->fre[i] = st->wbuf[2 * idx] * st->win[i];
    st->fim[i] = st->wbuf[2 * idx + 1] * st->win[i];
  }
  fft128(st->fre, st->fim, st->tw_c, st->tw_s);
  for (unsigned i = 0; i < RT_FFT; i++) {
    const double p = (double)st->fre[i] * st->fre[i] + (double)st->fim[i] * st->fim[i];
    st->psd[i] = st->primed ? st->psd[i] + st->alpha * (p - st->psd[i]) : p;
    st->psd_afc[i] = st->primed ? st->psd_afc[i] + st->alpha_afc * (p - st->psd_afc[i]) : p;
  }
  st->primed = 1;

  if (st->prm.tuned) {
    /* the operator tuned it: keep the pair; AFC nudges the centre toward
     * the best pair within ±capture when it stands clear of the floor */
    double sorted[RT_FFT];
    memcpy(sorted, st->psd, sizeof sorted);
    const double floor_p = MAXD(nth_smallest(sorted, RT_FFT, RT_FFT / 2), 1e-30);
    st->pair_q = st->prm.afc ? pair_best(st, st->psd, floor_p, -st->capture, st->capture, NULL)
                             : pair_best(st, st->psd, floor_p, st->center_hz, st->center_hz, NULL);
    st->q_ema += (RT_HOP / (st->rate * 0.4)) * (st->pair_q - st->q_ema);
    if (st->prm.afc) {
      memcpy(sorted, st->psd_afc, sizeof sorted);
      const double fl = MAXD(nth_smallest(sorted, RT_FFT, RT_FFT / 2), 1e-30);
      double best_c;
      const double q = pair_best(st, st->psd_afc, fl, -st->capture, st->capture, &best_c);
      if (q >= RT_ACQ_RATIO) {
        const double c_ref = 0.5 * (tone_peak(st, st->psd_afc, best_c + st->half) +
                                    tone_peak(st, st->psd_afc, best_c - st->half));
        st->center_hz += RT_AFC_GAIN * (c_ref - st->center_hz);
        st->center_hz = MAXD(-st->capture, MIND(st->capture, st->center_hz));
      }
    }
    return;
  }

  double top = 0.0;
  if (!st->acq) {
    for (unsigned i = 0; i < RT_FFT; i++) top = MAXD(top, st->psd[i]);
    const double thr = top / (RT_ACQ_RATIO - 0.1);
    unsigned under = 0;
    for (unsigned i = 0; i < RT_FFT; i++) under += st->psd[i] < thr;
    if (under <= RT_FFT / 2) return;
  }
  double sorted[RT_FFT];
  memcpy(sorted, st->psd, sizeof sorted);
  const double floor_p = MAXD(nth_smallest(sorted, RT_FFT, RT_FFT / 2), 1e-30);
  if (!st->acq && top / floor_p < RT_ACQ_RATIO) return;

  const double bin_hz = st->rate / RT_FFT;
  const double lim = st->rate / 2.0 - st->half - RT_TONE_WIN * bin_hz;
  double lo = -st->capture, hi = st->capture;
  if (st->acq) {
    lo = st->center_hz - 3.0 * bin_hz;
    hi = st->center_hz + 3.0 * bin_hz;
  }
  double near_max[RT_FFT];
  for (unsigned b = 0; b < RT_FFT; b++) {
    double p = 0.0;
    for (int d = -RT_TONE_WIN; d <= RT_TONE_WIN; d++)
      p = MAXD(p, st->psd[(b + (unsigned)(d + RT_FFT)) % RT_FFT]);
    near_max[b] = p;
  }
  double best_q = 0.0, best_c = 0.0, best_sum = 0.0;
  for (double c = lo; c <= hi; c += bin_hz) {
    if (fabs(c) > lim) continue;
    const double pm = near_max[bin_at(st, c + st->half)];
    const double ps = near_max[bin_at(st, c - st->half)];
    const double q  = MIND(pm, ps) / floor_p;
    if (q > best_q || (q == best_q && pm + ps > best_sum)) {
      best_q = q; best_c = c; best_sum = pm + ps;
    }
  }
  st->pair_q = best_q;
  if (!st->acq && best_q < RT_ACQ_RATIO) return;

  const double c_ref = 0.5 * (tone_centroid(st, best_c + st->half, floor_p) +
                              tone_centroid(st, best_c - st->half, floor_p));
  if (!st->acq) {
    st->acq = 1;
    st->center_hz = c_ref;
    st->lost_s = 0.0;
    st->npend = 0;
    st->emitted = 0;
    st->sq_open = 0;
    st->shift = 0;
    st->acq_samps = 0.0;
    st->c_m = st->c_s = 0.5;
    st->c_mm = st->c_ss = 0.30;
    st->c_ms = 0.25;
    st->corr = 0.0;
    st->presence = 1.0;
    uart_reset(&st->uart[0]);
    uart_reset(&st->uart[1]);
    return;
  }
  st->center_hz += 0.3 * (c_ref - st->center_hz);
  if (best_q < RT_REL_RATIO) {
    st->lost_s += (double)RT_HOP / st->rate;
    if (st->lost_s > RT_REL_SECS) release(st);
  } else {
    st->lost_s = 0.0;
  }
}

typedef struct {
  char *buf; int sz, pos;          /* text (rtty_process)                 */
  RttyChar *cb; int csz, cpos;     /* chars (rtty_process_ex)             */
} Out;

static void emit_rc(Out *o, const RttyChar *rc) {
  if (o->buf && o->pos + 1 < o->sz) { o->buf[o->pos++] = rc->c; o->buf[o->pos] = 0; }
  if (o->cb && o->cpos < o->csz) o->cb[o->cpos++] = *rc;
}

static void emit_str(Out *o, const char *s) {
  RttyChar rc;
  memset(&rc, 0, sizeof rc);
  rc.conf = 255;
  for (; *s; s++) { rc.c = *s; emit_rc(o, &rc); }
}

static char ita2_decode(RttyDec *st, unsigned code) {
  if (code == ITA2_LTRS) { st->shift = 0; return 0; }
  if (code == ITA2_FIGS) { st->shift = 1; return 0; }
  char c = st->shift ? ita2_figs[code] : ita2_ltrs[code];
  if (code == ITA2_SP && st->prm.uos) st->shift = 0;
  if (!st->prm.raw) {
    if (c == '\n') c = ' ';
    else if (c == '\r' || c == '\a') c = 0;
  }
  return c;
}

static void take_char(RttyDec *st, const RttyChar *rc, Out *o) {
  const char c = rc->c;
  if (!c) return;
  if (!st->prm.raw) {
    if (c == ' ') {
      if (st->last_was_sp) return;
      st->last_was_sp = 1;
    } else {
      st->last_was_sp = 0;
    }
  }
  if (st->sq_open || st->prm.nosq) {
    emit_rc(o, rc);
    st->emitted = 1;
  } else if (st->npend < RT_PEND) {
    st->pend[st->npend++] = *rc;
  } else {
    memmove(st->pend, st->pend + 1, (RT_PEND - 1) * sizeof st->pend[0]);
    st->pend[RT_PEND - 1] = *rc;
  }
}

/* A framed code → RttyChar (shift state applied). */
static void make_char(RttyDec *st, unsigned code, const double *llr, double conf, RttyChar *rc) {
  memset(rc, 0, sizeof *rc);
  rc->fig = (unsigned char)st->shift;
  rc->code = (unsigned char)code;
  rc->c = ita2_decode(st, code);
  for (int k = 0; k < 5; k++)
    rc->llr[k] = llr ? (float)llr[k] : (float)(((code >> k) & 1) ? 4.0 : -4.0);
  const double c255 = conf * 255.0;
  rc->conf = (unsigned char)(c255 < 0 ? 0 : c255 > 255 ? 255 : c255);
}

/* ln I0(x), Abramowitz & Stegun 9.8.1/9.8.2 */
static double ln_i0(double x) {
  x = fabs(x);
  if (x < 3.75) {
    const double t = (x / 3.75) * (x / 3.75);
    return log(1.0 + t * (3.5156229 + t * (3.0899424 + t * (1.2067492 + t * (0.2659732 +
                     t * (0.0360768 + t * 0.0045813))))));
  }
  const double t = 3.75 / x;
  return x - 0.5 * log(x) + log(0.39894228 + t * (0.01328592 + t * (0.00225319 + t * (-0.00157565 +
                     t * (0.00916281 + t * (-0.02057706 + t * (0.02635537 + t * (-0.01647633 +
                     t * 0.00392377))))))));
}

/* Mark-vs-space log-likelihood ratio from the two tone magnitudes, each
 * tone with its own amplitude and noise (Rice vs Rayleigh per tone). */
static double ml_slice(RttyDec *st, double rm, double rs) {
  const double pm = rm * rm, ps = rs * rs;
  if (!st->ml_init) {
    st->ml_pm = st->ml_ps = MAXD(pm, ps);
    st->ml_nm = st->ml_ns = 0.1 * MAXD(pm + ps, 1e-20);
    st->ml_init = 1;
  }
  if (rm > rs) {                       /* mark keyed: learn it, and space's noise */
    st->ml_pm += st->ml_ka * (pm - st->ml_pm);
    st->ml_ns += st->ml_kn * (ps - st->ml_ns);
  } else {
    st->ml_ps += st->ml_ka * (ps - st->ml_ps);
    st->ml_nm += st->ml_kn * (pm - st->ml_nm);
  }
  const double nm = MAXD(st->ml_nm, 1e-20), ns = MAXD(st->ml_ns, 1e-20);
  const double am = sqrt(MAXD(st->ml_pm - nm, 0.0)), as = sqrt(MAXD(st->ml_ps - ns, 0.0));
  double l = (ln_i0(2.0 * am * rm / nm) - am * am / nm) - (ln_i0(2.0 * as * rs / ns) - as * as / ns);
  if (l > 30) l = 30;
  if (l < -30) l = -30;
  return l;
}

/* --- soft frame sync ------------------------------------------------------ */

/* y at absolute sample index i (must be within the ring) */
static double yat(const RttyDec *st, double i) {
  long k = (long)floor(i + 0.5);
  return st->yr[(unsigned long)k % st->yr_len];
}

/* A bit whose (last) window ends at e: with sub-windows, the sum of the
 * LLRs of the N windows that tile the bit. */
static double ybit(const RttyDec *st, double e) {
  const int nsub = st->prm.sub > 1 ? st->prm.sub : 1;
  if (nsub == 1) return yat(st, e);
  const double w = st->bit_len / nsub;
  double v = 0;
  for (int j = 0; j < nsub; j++) v += yat(st, e - j * w);
  return v;
}

/* Fit of a character starting at tau (polarity s): the windows of the
 * start (k = 0), data (1..5) and stop (6) bits end at tau + (k+1)·L. */
static double frame_metric(const RttyDec *st, double tau, double s, int *valid, unsigned *code) {
  const double L = st->bit_len;
  const double ys = s * ybit(st, tau + L), yp = s * ybit(st, tau + 7 * L);
  double m = yp - ys;
  unsigned c = 0;
  for (int k = 1; k <= 5; k++) {
    const double v = s * ybit(st, tau + (k + 1) * L);
    m += fabs(v);
    if (v >= 0) c |= 1u << (k - 1);
  }
  *valid = ys < 0 && yp > 0;
  *code = c;
  return m;
}

/* Examine start times in [a, b]; on the best valid one emit the char and
 * return 1. */
/* y → log-likelihood units: the ML slicer is one already; ATC's ±1 range
 * is scaled so a clean bit (|y| ≈ 1) reads like a sure one. */
static double llr_scale(const RttyDec *st) { return st->prm.ml ? 1.0 : 6.0; }

static double lse(double a, double b) { return a > b ? a + log1p(exp(b - a)) : b + log1p(exp(a - b)); }
static double ln_sig(double x) { return x > 0 ? -log1p(exp(-x)) : x - log1p(exp(x)); }

/* Timing-marginal bit LLRs around t0: P(tau) ∝ P(start = space, stop =
 * mark, data free | y at tau); each bit's posterior is the mixture. */
static void bayes_bits(const RttyDec *st, double t0, double s, double k, double *llr, unsigned *code) {
  const double L = st->bit_len;
  const int span = (int)(0.4 * L);
  double w[2 * 64 + 1], l1[5], l0[5];
  int nt = 0;
  for (int i = 0; i < 5; i++) l1[i] = l0[i] = -1e300;
  double wmax = -1e300;
  for (int dt = -span; dt <= span && nt < 129; dt++, nt++) {
    const double tau = t0 + dt;
    double ll = ln_sig(-k * s * ybit(st, tau + L)) + ln_sig(k * s * ybit(st, tau + 7 * L));
    for (int j = 1; j <= 5; j++) {
      const double y = k * s * ybit(st, tau + (j + 1) * L);
      ll += lse(ln_sig(y), ln_sig(-y));          /* = 0: data bits are free */
    }
    w[nt] = ll;
    if (ll > wmax) wmax = ll;
  }
  nt = 0;
  for (int dt = -span; dt <= span && nt < 129; dt++, nt++) {
    const double tau = t0 + dt, lw = w[nt] - wmax;
    for (int j = 1; j <= 5; j++) {
      const double y = k * s * ybit(st, tau + (j + 1) * L);
      l1[j - 1] = lse(l1[j - 1], lw + ln_sig(y));
      l0[j - 1] = lse(l0[j - 1], lw + ln_sig(-y));
    }
  }
  unsigned c = 0;
  for (int j = 0; j < 5; j++) {
    llr[j] = l1[j] - l0[j];
    if (llr[j] >= 0) c |= 1u << j;
  }
  *code = c;
}

static int sync_try(RttyDec *st, double a, double b, Out *o) {
  const double s = st->elected ? -1.0 : 1.0;
  double best = -1e30, best_tau = 0;
  unsigned best_code = 0;
  int found = 0;
  for (double tau = a; tau <= b + 1e-9; tau += 1.0) {
    int valid;
    unsigned code;
    const double m = frame_metric(st, tau, s, &valid, &code);
    if (valid && m > best) { best = m; best_tau = tau; best_code = code; found = 1; }
  }
  if (!found) return 0;
  int pass;
  if (st->prm.sq_llr > 0) {
    const double L = st->bit_len, k = llr_scale(st);
    double m = 0;
    for (int j = 0; j < 7; j++) m += fabs(k * ybit(st, best_tau + (j + 1) * L));
    m /= 7.0;
    st->llr_ema += 0.35 * (m - st->llr_ema);
    pass = st->llr_ema >= st->prm.sq_llr && (st->prm.sq_q <= 0 || st->q_ema >= st->prm.sq_q);
  } else if (st->prm.sq_q > 0) {
    pass = st->q_ema >= st->prm.sq_q && st->presence >= RT_PRES_BAR;
  } else {
    pass = st->prm.nosq || st->presence >= RT_PRES_BAR;
  }
  if (pass) {
    const double L = st->bit_len, k = llr_scale(st);
    double llr[5], weakest;
    weakest = fabs(s * ybit(st, best_tau + L));
    const double stp = fabs(s * ybit(st, best_tau + 7 * L));
    if (stp < weakest) weakest = stp;
    for (int j = 1; j <= 5; j++) {
      llr[j - 1] = k * s * ybit(st, best_tau + (j + 1) * L);
      if (fabs(llr[j - 1]) / k < weakest) weakest = fabs(llr[j - 1]) / k;
    }
    if (st->prm.bayes) bayes_bits(st, best_tau, s, k, llr, &best_code);
    RttyChar rc;
    /* LLR 8 → full; ATC reads about half the LLR units for the same certainty */
    make_char(st, best_code, llr, weakest * k / (st->prm.ml ? 8.0 : 4.0), &rc);
    take_char(st, &rc, o);
  }
  st->next_tau = best_tau;     /* caller adds the character length */
  return 1;
}

static void sync_step(RttyDec *st, Out *o) {
  const double L = st->bit_len;
  const double n = (double)st->n;
  if (st->locked) {
    /* next start expected 7..8 bits after this one (1–2 stop bits) */
    const double a = st->next_tau + 6.8 * L, b = st->next_tau + 8.2 * L;
    if (n < b + 7 * L + 1) return;
    if (sync_try(st, a, b, o)) return;
    st->locked = 0;
    st->next_tau = a;
    return;
  }
  /* hunting: half a bit of candidates at a time */
  const double a = st->next_tau, b = st->next_tau + 0.5 * L;
  if (n < b + 7 * L + 1) return;
  if (sync_try(st, a, b, o)) { st->locked = 1; return; }
  st->next_tau = b + 1.0;
}

static int process(RttyDec *st, const float *iq, int nframes, Out *op);

int rtty_process(RttyDec *st, const float *iq, int nframes, char *out, int outsz) {
  Out o = { out, outsz, 0, NULL, 0, 0 };
  if (outsz > 0) out[0] = 0;
  process(st, iq, nframes, &o);
  return o.pos;
}

int rtty_process_ex(RttyDec *st, const float *iq, int nframes, RttyChar *out, int maxout) {
  Out o = { NULL, 0, 0, out, maxout, 0 };
  process(st, iq, nframes, &o);
  return o.cpos;
}

static int process(RttyDec *st, const float *iq, int nframes, Out *op) {
  Out o = *op;
  for (int n = 0; n < nframes; n++) {
    const float xi = iq[2 * n], xq = iq[2 * n + 1];
    st->wbuf[2 * st->wpos] = xi;
    st->wbuf[2 * st->wpos + 1] = xq;
    st->wpos = (st->wpos + 1) % RT_FFT;
    if (st->wfill < RT_FFT) st->wfill++;
    st->hop_fill++;
    if (st->hop_fill >= RT_HOP && st->wfill == RT_FFT) {
      st->hop_fill = 0;
      const int was_acq = st->acq;
      pair_scan(st);
      if (was_acq && !st->acq && st->emitted) {
        if (!st->prm.raw) emit_str(&o, "\xC2\xB7 ");
        st->emitted = 0;
        st->last_was_sp = 1;
      }
    }
    if (!st->acq) continue;

    const double wm = 2.0 * M_PI * (st->center_hz + st->half) / st->rate;
    const double ws = 2.0 * M_PI * (st->center_hz - st->half) / st->rate;
    st->ph_m = fmod(st->ph_m + wm, 2.0 * M_PI);
    st->ph_s = fmod(st->ph_s + ws, 2.0 * M_PI);
    const float cm = (float)cos(st->ph_m), sm = (float)sin(st->ph_m);
    const float cs = (float)cos(st->ph_s), ss = (float)sin(st->ph_s);
    const float zmr = xi * cm + xq * sm, zmi = xq * cm - xi * sm;
    const float zsr = xi * cs + xq * ss, zsi = xq * cs - xi * ss;
    const unsigned p = st->ms_pos;
    st->msum_r += zmr - st->mr[p];
    st->msum_i += zmi - st->mi[p];
    st->ssum_r += zsr - st->sr[p];
    st->ssum_i += zsi - st->si[p];
    st->mr[p] = zmr; st->mi[p] = zmi; st->sr[p] = zsr; st->si[p] = zsi;
    st->ms_pos = (p + 1) % st->ms_len;
    const double mag_m = sqrt(st->msum_r * st->msum_r + st->msum_i * st->msum_i) / st->ms_len;
    const double mag_s = sqrt(st->ssum_r * st->ssum_r + st->ssum_i * st->ssum_i) / st->ms_len;

    st->mpk = mag_m > st->mpk ? mag_m : st->mpk + st->k_pk * (mag_m - st->mpk);
    st->spk = mag_s > st->spk ? mag_s : st->spk + st->k_pk * (mag_s - st->spk);
    const double mn = mag_m / MAXD(st->mpk, 1e-12);
    const double sn = mag_s / MAXD(st->spk, 1e-12);
    const double y = st->prm.ml ? ml_slice(st, mag_m, mag_s) : st->prm.no_atc ? mag_m - mag_s : mn - sn;
    st->acq_samps += 1.0;
    st->presence += st->k_pres * (MAXD(mn, sn) - st->presence);

    st->c_m  += st->k_corr * (mn - st->c_m);
    st->c_s  += st->k_corr * (sn - st->c_s);
    st->c_ms += st->k_corr * (mn * sn - st->c_ms);
    st->c_mm += st->k_corr * (mn * mn - st->c_mm);
    st->c_ss += st->k_corr * (sn * sn - st->c_ss);
    {
      const double vm = st->c_mm - st->c_m * st->c_m;
      const double vs = st->c_ss - st->c_s * st->c_s;
      st->corr = (st->c_ms - st->c_m * st->c_s) / sqrt(MAXD(vm * vs, 1e-20));
    }
    if (st->acq_samps < RT_SETTLE * st->rate) continue;
    if (st->prm.sync) {
      st->yr[(unsigned long)st->n % st->yr_len] = (float)y;
      st->n++;
      sync_step(st, &o);
    }
    for (unsigned f = 0; f < 2; f++) {
      unsigned code;
      const int mark = f ? (y < 0.0) : (y >= 0.0);
      if (uart_step(&st->uart[f], mark, st->bit_len, st->prm.stop_wait, &code) &&
          f == st->elected && !st->prm.sync && (st->prm.nosq || st->presence >= RT_PRES_BAR)) {
        RttyChar rc;
        make_char(st, code, NULL, 0.8, &rc);
        take_char(st, &rc, &o);
      }
    }
    if (st->uart[1 - st->elected].ok_ema > st->uart[st->elected].ok_ema + 0.2 &&
        st->uart[1 - st->elected].ok_ema > 0.5) {
      st->elected = 1 - st->elected;
      st->shift = 0;
      st->npend = 0;
    }
    if (st->sq_open && (st->uart[st->elected].ok_ema < RT_OK_CLOSE ||
                        st->corr > RT_CORR_CLOSE))
      st->sq_open = 0;
    if (!st->sq_open && st->acq_samps > RT_ACQ_PROVE * st->rate &&
        st->uart[st->elected].ok_ema >= RT_OK_BAR && st->corr < RT_CORR_BAR) {
      st->sq_open = 1;
      for (unsigned i = 0; i < st->npend; i++) emit_rc(&o, &st->pend[i]);
      if (st->npend) st->emitted = 1;
      st->npend = 0;
    }
  }
  *op = o;
  return 0;
}

void rtty_resync(RttyDec *st) {
  uart_reset(&st->uart[0]);
  uart_reset(&st->uart[1]);
  st->npend = 0;
  memset(st->mr, 0, sizeof st->mr);
  memset(st->mi, 0, sizeof st->mi);
  memset(st->sr, 0, sizeof st->sr);
  memset(st->si, 0, sizeof st->si);
  st->msum_r = st->msum_i = st->ssum_r = st->ssum_i = 0.0;
  st->ms_pos = 0;
}

void rtty_set_fig(RttyDec *st, int fig) { st->shift = fig ? 1 : 0; }

void rtty_status(const RttyDec *st, RttyStatus *s) {
  s->acquired  = st->acq;
  s->sq_open   = st->sq_open;
  s->centre_hz = st->acq ? st->center_hz : 0.0;
  s->snr_db    = 10.0 * log10(MAXD(st->pair_q, 1.0));
  s->quality   = st->uart[st->elected].ok_ema;
  s->reversed  = (int)st->elected;
  s->fig       = (int)st->shift;
}
