/* diversity.c — see diversity.h and docs/STEREO-RX.md. GPL-3.0-or-later.
 *
 * Signal path, per stereo frame:
 *   L, R  → Hilbert FIR → a_L, a_R (analytic, delayed by (HN−1)/2)
 *   y     = Re(c_L·a_L + c_R·a_R)               (c ramps between updates)
 * Estimates, every DEC frames:
 *   each tone (mark, space, null) mixed to 0 Hz on both antennas and low-pass
 *   filtered to about the baud rate: x = [a, b]ᵀ per tone;
 *   the stronger tone (summed over both antennas) is the station: R_s, while
 *   it stands GATE over the noise; the weaker one: R_n (noise + whatever
 *   interferes at the pair's own frequencies); the null tone: R_q.
 * Weights, every UPD seconds (IonoSpotter's combiner, cut down to one pair):
 *   v = principal eigenvector of R_s − R_n (or the reference antenna while no
 *   station is held); MRC w = diag(R_n)⁻¹v, AUTO adds R_n's correlation once
 *   its coherence held COH_ON for COH_ON_S, NULL w = R_q⁻¹v. The adaptive
 *   weight competes with L alone and R alone on the same estimates (never
 *   below the better antenna), is phase-aligned to the previous one, anchored
 *   on the reference antenna by at most TURN_MAX an update, and scaled so the
 *   output noise is L's. */
#include "diversity.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../third_party/ionospotter/phase2x2.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define HN        127      /* Hilbert FIR taps (odd)                          */
#define DEC       8        /* frames per estimate sample                      */
#define BMAX      1024     /* longest tone boxcar, samples                    */
#define QN        (BMAX / DEC + 2)
#define UPD_S     0.1      /* weight update interval                          */
#define RAMP_S    0.25     /* a new direction is reached in this              */
#define GATE      4.0      /* station: active tone power over the noise (6 dB)*/
#define HOLD_S    5.0      /* R_s forgotten this long after the last station  */
#define COH_ON    0.4      /* AUTO: noise coherence that turns the null on …  */
#define COH_ON_S  2.0      /*       … held this long                          */
#define COH_OFF   0.3      /*       and off under this                        */
#define HYST_DB   0.5      /* the contest: a challenger must win by this      */
#define COH_SIG   0.5      /* the station's own coherence under this: the two
                            receivers do not share a clock/LO — no combining */
#define REF_HYST  1.0      /* reference antenna: other side past ±1 dB        */
#define TURN_MAX  (10.0 * M_PI / 180.0)
#define LOAD      1e-3     /* diagonal loading, of each antenna's own noise   */
#define CLIP      0.95f

typedef double complex cplx;

typedef struct {
  double f;                /* audio Hz                                        */
  double ph, dph;
  int    len, pos;         /* boxcar length, ring position                    */
  cplx   sum[2];           /* per antenna, the boxcar's running sum           */
  cplx   ring[2][BMAX];
} Tone;

struct Div {
  double  fs;
  DivMode mode;
  float   h[HN];
  float   ring[2][2 * HN];
  int     rpos;
  Tone    t[3];            /* mark, space, null                               */
  double  baud;
  int     settle;          /* estimate samples a tone must stay on (or off)   */
  double  tc;
  int     dec_cnt;
  int     last_act, run_act; /* the active tone, for how many samples       */
  cplx    hz[QN][3][2];    /* estimate samples held back: a sample is used    */
  int     hpos;            /* only once its tone held `settle` before & after */
  long    nest;            /* estimate samples so far                         */
  P2Cov   rs, rn, rq;
  long    ns, nn, nq;      /* their counts (warm-up: 1/n averaging)           */
  double  since_sig;       /* seconds since R_s last learnt                   */
  double  upd_acc, coh_t;
  int     null_on, ref, pick, steered;
  double  man_ph, man_ratio;
  double  null_bw;
  p2_cplx w[2];            /* the last adaptive weight (wᴴx form)             */
  int     have_w;
  cplx    c[2], cstep[2];  /* applied coefficients, ramp                      */
  int     ramp_n;
  double  ovl_t;           /* seconds of overload left                        */
  int     ovl_ant;         /* the antenna that did not clip (−1 both)         */
  double  snr_a, snr_b, snr_y;
};

static void tone_set(Div *d, Tone *t, double f) {
  t->f = f;
  t->dph = 2.0 * M_PI * f / d->fs;
}

static void box_len(Div *d, Tone *t, double secs) {
  int n = (int)lround(secs * d->fs);
  if (n < DEC) n = DEC;
  if (n > BMAX) n = BMAX;
  if (n != t->len) {
    t->len = n;
    t->pos = 0;
    memset(t->sum, 0, sizeof t->sum);
    memset(t->ring, 0, sizeof t->ring);
  }
}

/* The tones' boxcar: a whole number of periods of the shift, so the other
 * tone of the pair falls exactly in a null, and at most ~0.55 bit long, so a
 * window fully inside one bit exists (the samples R_s and R_n take). */
static void lp_set(Div *d) {
  const double baud = d->baud > 1 ? d->baud : 45.45;
  const double shift = fabs(d->t[1].f - d->t[0].f) > 10 ? fabs(d->t[1].f - d->t[0].f) : 170.0;
  int k = (int)floor(0.55 * shift / baud);
  if (k < 1) k = 1;
  box_len(d, &d->t[0], k / shift);
  box_len(d, &d->t[1], k / shift);
  d->settle = (d->t[0].len + DEC - 1) / DEC;
}

Div *div_new(double fs) {
  Div *d = calloc(1, sizeof *d);
  if (!d) return NULL;
  d->fs = fs;
  d->mode = DIV_SUM;
  d->tc = 1.0;
  d->man_ratio = 1.0;
  d->null_bw = 100.0;
  /* Hilbert transformer: 2/(πk) at odd k, Blackman window. */
  const int m = HN - 1;
  for (int i = 0; i < HN; i++) {
    const int k = i - m / 2;
    const double w = 0.42 - 0.5 * cos(2.0 * M_PI * i / m) + 0.08 * cos(4.0 * M_PI * i / m);
    d->h[i] = (k & 1) ? (float)(2.0 / (M_PI * k) * w) : 0.0f;
  }
  d->baud = 45.45;
  tone_set(d, &d->t[0], 2125.0);
  tone_set(d, &d->t[1], 2295.0);
  tone_set(d, &d->t[2], 1500.0);
  lp_set(d);
  box_len(d, &d->t[2], 1.0 / d->null_bw);
  d->c[0] = 0.5;
  d->c[1] = 0.5;
  d->ovl_ant = -1;
  return d;
}

void div_free(Div *d) { free(d); }

void div_reset(Div *d) {
  memset(&d->rs, 0, sizeof d->rs);
  memset(&d->rn, 0, sizeof d->rn);
  memset(&d->rq, 0, sizeof d->rq);
  d->ns = d->nn = d->nq = 0;
  d->since_sig = 1e9;
  d->steered = d->null_on = d->have_w = d->pick = 0;
  d->coh_t = 0;
}

static void ramp_to(Div *d, cplx c0, cplx c1, double secs) {
  int n = (int)(secs * d->fs);
  if (n < 1) n = 1;
  d->cstep[0] = (c0 - d->c[0]) / n;
  d->cstep[1] = (c1 - d->c[1]) / n;
  d->ramp_n = n;
}

/* The coefficients of the fixed modes. */
static int fixed_coef(const Div *d, cplx c[2]) {
  switch (d->mode) {
  case DIV_L: c[0] = 1; c[1] = 0; return 1;
  case DIV_R: c[0] = 0; c[1] = 1; return 1;
  case DIV_SUM: c[0] = 0.5; c[1] = 0.5; return 1;
  case DIV_MANUAL: c[0] = 1; c[1] = d->man_ratio * cexp(I * d->man_ph); return 1;
  default: return 0;
  }
}

void div_set_mode(Div *d, DivMode m) {
  if (m == d->mode) return;
  d->mode = m;
  cplx c[2];
  if (fixed_coef(d, c)) ramp_to(d, c[0], c[1], 0.05);
  d->have_w = 0;
  d->null_on = 0;
  d->coh_t = 0;
}

DivMode div_mode(const Div *d) { return d->mode; }

void div_set_tones(Div *d, double mark, double space, double baud) {
  const int moved = fabs(mark - d->t[0].f) > 30.0 || fabs(space - d->t[1].f) > 30.0;
  tone_set(d, &d->t[0], mark);
  tone_set(d, &d->t[1], space);
  if (baud > 1) d->baud = baud;
  lp_set(d);
  if (moved) div_reset(d);     /* a retune: another station */
}

void div_set_null(Div *d, double f_hz, double bw_hz) {
  tone_set(d, &d->t[2], f_hz);
  d->null_bw = bw_hz > 10 ? bw_hz : 10;
  box_len(d, &d->t[2], 1.0 / d->null_bw);
  memset(&d->rq, 0, sizeof d->rq);
  d->nq = 0;
}

void div_set_manual(Div *d, double phase_deg, double ratio_db) {
  d->man_ph = phase_deg * M_PI / 180.0;
  d->man_ratio = pow(10.0, ratio_db / 20.0);
  if (d->mode == DIV_MANUAL) {
    cplx c[2];
    fixed_coef(d, c);
    ramp_to(d, c[0], c[1], 0.05);
  }
}

void div_set_tc(Div *d, double tc_s) { d->tc = tc_s > 0.05 ? tc_s : 0.05; }

int div_delay(const Div *d) { (void)d; return (HN - 1) / 2; }

static void cov_add(P2Cov *r, long *n, double alpha, cplx a, cplx b) {
  ++*n;
  const double k = 1.0 / *n > alpha ? 1.0 / *n : alpha;
  r->r11 += k * (creal(a * conj(a)) - r->r11);
  r->r22 += k * (creal(b * conj(b)) - r->r22);
  r->r12 += k * (a * conj(b) - r->r12);
}

static P2Cov loaded(const P2Cov *r, const P2Cov *noise) {
  P2Cov q = *r;
  q.r11 += LOAD * noise->r11 + 1e-30;
  q.r22 += LOAD * noise->r22 + 1e-30;
  return q;
}

/* SNR of weight w: station wᴴSw over noise wᴴR_n w. */
static double snr_of(const P2Cov *s, const P2Cov *n, const p2_cplx w[2]) {
  const double q = p2_quad(n, w);
  const double p = p2_quad(s, w);
  return q > 0 && p > 0 ? p / q : 1e-6;
}

static double db(double x) { return 10.0 * log10(x > 1e-12 ? x : 1e-12); }

static void update_weights(Div *d) {
  cplx cf[2];
  if (fixed_coef(d, cf)) return;            /* fixed: set by the mode itself */
  if (d->nn < 8) return;                    /* no noise estimate yet          */
  const P2Cov rn = loaded(&d->rn, &d->rn);
  /* the station, R_s − R_n */
  P2Cov s = d->rs;
  s.r11 -= d->rn.r11;
  s.r22 -= d->rn.r22;
  s.r12 -= d->rn.r12;
  if (s.r11 < 0) s.r11 = 0;
  if (s.r22 < 0) s.r22 = 0;
  d->steered = d->ns >= 8 && d->since_sig < HOLD_S && s.r11 + s.r22 > 0;
  if (d->steered) {
    d->snr_a = s.r11 / rn.r11;
    d->snr_b = s.r22 / rn.r22;
    const double ab = db(d->snr_b) - db(d->snr_a);
    if (ab > REF_HYST) d->ref = 1;
    else if (ab < -REF_HYST) d->ref = 0;
  }
  p2_cplx v[2];
  if (d->steered) p2_principal(&s, v);
  else { v[0] = d->ref == 0; v[1] = d->ref == 1; }
  /* AUTO: the noise as one source once its coherence holds */
  const double coh = p2_coherence(&d->rn);
  if (d->mode == DIV_AUTO) {
    d->coh_t = coh >= COH_ON ? d->coh_t + UPD_S : 0;
    if (!d->null_on && d->coh_t >= COH_ON_S) d->null_on = 1;
    else if (d->null_on && coh < COH_OFF) d->null_on = 0;
  }
  P2Cov rw = rn;                            /* the matrix the weight inverts  */
  if (d->mode == DIV_MRC || (d->mode == DIV_AUTO && !d->null_on)) rw.r12 = 0;
  if (d->mode == DIV_NULL) rw = loaded(&d->rq, &d->rq);
  p2_cplx w[2];
  if (d->mode == DIV_OTHER) {
    /* the station R_s learnt is the stronger one: take it out; the weight
     * orthogonal to its signature keeps everything else on the pair */
    if (d->steered) p2_minor(&s, w);
    else { w[0] = d->have_w ? d->w[0] : 1; w[1] = d->have_w ? d->w[1] : 0; }
  } else if (!p2_solve(&rw, v, w)) { w[0] = v[0]; w[1] = v[1]; }
  /* never below the better antenna (adaptive modes, with a station held) */
  int pick = 0;
  if (d->steered && d->mode != DIV_NULL && d->mode != DIV_OTHER) {
    const p2_cplx ea[2] = { 1, 0 }, eb[2] = { 0, 1 };
    double sw = db(snr_of(&s, &rn, w));
    const double sa = db(snr_of(&s, &rn, ea)), sb = db(snr_of(&s, &rn, eb));
    if (p2_coherence(&s) < COH_SIG) sw = -1e9;     /* not coherent: no sum */
    double best = sw;
    const double cur = d->pick == 1 ? sa : d->pick == 2 ? sb : sw;
    if (sa > best) { best = sa; pick = 1; }
    if (sb > best) { best = sb; pick = 2; }
    if (pick != d->pick && best < cur + HYST_DB) pick = d->pick;   /* hysteresis */
  }
  if (d->ovl_t > 0 && d->ovl_ant >= 0) pick = d->ovl_ant + 1;     /* one clipped */
  d->pick = pick;
  if (pick == 1) { w[0] = 1; w[1] = 0; }
  if (pick == 2) { w[0] = 0; w[1] = 1; }
  /* continuity: the same phase as the weight in use, then towards the anchor */
  if (d->have_w) {
    const p2_cplx p = conj(d->w[0]) * w[0] + conj(d->w[1]) * w[1];
    if (cabs(p) > 0) { w[0] *= conj(p) / cabs(p); w[1] *= conj(p) / cabs(p); }
  }
  const int anc = pick == 2 ? 1 : pick == 1 ? 0 : d->ref;
  if (cabs(w[anc]) > 0) {
    double th = carg(w[anc]);
    if (th > TURN_MAX) th = TURN_MAX;
    if (th < -TURN_MAX) th = -TURN_MAX;
    w[0] *= cexp(-I * th);
    w[1] *= cexp(-I * th);
  }
  /* the output's noise at L's level */
  const double q = p2_quad(&rn, w);
  const double sc = q > 0 ? sqrt(rn.r11 / q) : 1.0;
  w[0] *= sc;
  w[1] *= sc;
  double turn = 1.0;
  if (d->have_w) {
    const p2_cplx p = conj(d->w[0]) * w[0] + conj(d->w[1]) * w[1];
    const double n0 = creal(conj(d->w[0]) * d->w[0] + conj(d->w[1]) * d->w[1]);
    const double n1 = creal(conj(w[0]) * w[0] + conj(w[1]) * w[1]);
    turn = n0 > 0 && n1 > 0 ? creal(p * conj(p)) / (n0 * n1) : 0;
  }
  d->w[0] = w[0];
  d->w[1] = w[1];
  d->snr_y = d->steered ? snr_of(&s, &rn, w) : 0;
  ramp_to(d, conj(w[0]), conj(w[1]), !d->have_w || turn < 0.9 ? RAMP_S : UPD_S);
  d->have_w = 1;
}

static void estimate(Div *d, const cplx z[3][2]) {
  const double alpha = DEC / (d->tc * d->fs);
  const double pm = creal(z[0][0] * conj(z[0][0])) + creal(z[0][1] * conj(z[0][1]));
  const double ps = creal(z[1][0] * conj(z[1][0])) + creal(z[1][1] * conj(z[1][1]));
  const int act = pm >= ps ? 0 : 1;
  /* The boxcar holds the other tone for a whole window after a shift, and
   * takes the next one in for half a window before the decision flips. So a
   * sample counts only with the same tone on for `settle` samples before it
   * and after it: it is used `settle` samples late, from hz[]. */
  if (act == d->last_act) d->run_act++;
  else { d->last_act = act; d->run_act = 0; }
  memcpy(d->hz[d->hpos], z, sizeof d->hz[0]);
  const int q = (d->hpos - d->settle + QN) % QN;
  d->hpos = (d->hpos + 1) % QN;
  const int settled = d->run_act >= 2 * d->settle;
  const cplx(*y)[2] = d->hz[q];
  const int ina = 1 - act;
  const double pa = creal(y[act][0] * conj(y[act][0])) + creal(y[act][1] * conj(y[act][1]));
  const int sig = d->nn > 8 && pa > GATE * (d->rn.r11 + d->rn.r22);
  if (settled || d->since_sig > 0.5) cov_add(&d->rn, &d->nn, alpha, y[ina][0], y[ina][1]);
  if (sig && settled) {
    cov_add(&d->rs, &d->ns, alpha, y[act][0], y[act][1]);
    d->since_sig = 0;
  } else if (!sig) {
    d->since_sig += DEC / d->fs;
    if (d->since_sig > HOLD_S) { memset(&d->rs, 0, sizeof d->rs); d->ns = 0; }
  }
  if (d->mode == DIV_NULL) cov_add(&d->rq, &d->nq, alpha, z[2][0], z[2][1]);
  d->upd_acc += DEC / d->fs;
  if (d->upd_acc >= UPD_S) {
    d->upd_acc -= UPD_S;
    if (d->ovl_t > 0) d->ovl_t -= UPD_S;
    update_weights(d);
  }
}

void div_process(Div *d, const float *l, const float *r, float *out, int n) {
  const int mid = (HN - 1) / 2;
  const int adaptive = d->mode >= DIV_MRC;
  for (int i = 0; i < n; i++) {
    const float xl = l[i], xr = r[i];
    if (fabsf(xl) > CLIP || fabsf(xr) > CLIP) {
      const int cl = fabsf(xl) > CLIP, cr = fabsf(xr) > CLIP;
      d->ovl_ant = cl && cr ? -1 : cl ? 1 : 0;
      d->ovl_t = 1.0;
    }
    d->ring[0][d->rpos] = d->ring[0][d->rpos + HN] = xl;
    d->ring[1][d->rpos] = d->ring[1][d->rpos + HN] = xr;
    d->rpos = (d->rpos + 1) % HN;
    cplx an[2];
    for (int k = 0; k < 2; k++) {
      const float *b = d->ring[k] + d->rpos;    /* oldest … newest */
      double im = 0;
      for (int j = 0; j < HN; j += 2) im += b[j] * d->h[HN - 1 - j];
      an[k] = b[mid] + I * im;
    }
    if (d->ramp_n > 0) {
      d->c[0] += d->cstep[0];
      d->c[1] += d->cstep[1];
      d->ramp_n--;
    }
    out[i] = (float)creal(d->c[0] * an[0] + d->c[1] * an[1]);
    if (!adaptive) continue;
    /* the tones on both antennas, at 0 Hz, through the boxcar */
    for (int t = 0; t < 3; t++) {
      if (t == 2 && d->mode != DIV_NULL) continue;
      Tone *tn = &d->t[t];
      const cplx lo = cexp(-I * tn->ph);
      tn->ph += tn->dph;
      if (tn->ph > M_PI) tn->ph -= 2.0 * M_PI;
      for (int k = 0; k < 2; k++) {
        const cplx v = an[k] * lo;
        tn->sum[k] += v - tn->ring[k][tn->pos];
        tn->ring[k][tn->pos] = v;
      }
      if (++tn->pos == tn->len) {
        tn->pos = 0;                 /* the running sum, exact again */
        for (int k = 0; k < 2; k++) {
          cplx sm = 0;
          for (int j = 0; j < tn->len; j++) sm += tn->ring[k][j];
          tn->sum[k] = sm;
        }
      }
    }
    if (++d->dec_cnt == DEC) {
      d->dec_cnt = 0;
      cplx z[3][2];
      for (int t = 0; t < 3; t++)
        for (int k = 0; k < 2; k++) z[t][k] = d->t[t].sum[k] / d->t[t].len;
      estimate(d, z);
    }
  }
}

void div_process_lr(Div *d, const float *lr, float *out, int n) {
  float l[1024], r[1024];
  while (n > 0) {
    const int m = n > 1024 ? 1024 : n;
    for (int i = 0; i < m; i++) { l[i] = lr[2 * i]; r[i] = lr[2 * i + 1]; }
    div_process(d, l, r, out, m);
    lr += 2 * m;
    out += m;
    n -= m;
  }
}

void div_stats(const Div *d, DivStats *s) {
  memset(s, 0, sizeof *s);
  s->snr_l_db = db(d->snr_a);
  s->snr_r_db = db(d->snr_b);
  /* the weight in use, measured on the same estimates */
  P2Cov st = d->rs;
  st.r11 -= d->rn.r11; st.r22 -= d->rn.r22; st.r12 -= d->rn.r12;
  if (st.r11 < 0) st.r11 = 0;
  if (st.r22 < 0) st.r22 = 0;
  const p2_cplx w[2] = { conj(d->c[0]), conj(d->c[1]) };
  s->snr_out_db = d->steered ? db(snr_of(&st, &d->rn, w)) : db(0);
  s->gain_db = s->snr_out_db - (s->snr_l_db > s->snr_r_db ? s->snr_l_db : s->snr_r_db);
  s->coh_noise = p2_coherence(&d->rn);
  s->coh_sig = p2_coherence(&d->rs);
  if (cabs(d->c[0]) > 1e-6) {
    const cplx q = d->c[1] / d->c[0];
    s->phase_deg = carg(q) * 180.0 / M_PI;
    s->ratio_db = 20.0 * log10(cabs(q) > 1e-9 ? cabs(q) : 1e-9);
  } else {
    s->phase_deg = 0;
    s->ratio_db = 99;
  }
  s->ref = d->ref;
  s->pick = d->pick;
  s->null_on = d->null_on;
  s->steered = d->steered;
  s->overload = d->ovl_t > 0;
}

void div_coef(const Div *d, double c[4]) {
  c[0] = creal(d->c[0]);
  c[1] = cimag(d->c[0]);
  c[2] = creal(d->c[1]);
  c[3] = cimag(d->c[1]);
}
