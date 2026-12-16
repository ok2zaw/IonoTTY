/* test_div.c — offline gate for STEREO RX (core/diversity.c).
 *
 * Synthetic two-antenna input: an RTTY station s(n) (analytic, keyed all the
 * time) reaches antenna k with a complex gain h_k, an interferer i(n) with
 * g_k, plus independent white noise σ_k. After the combiner settles, its
 * applied coefficients c give the output SNR exactly:
 *   S = |c0·h0 + c1·h1|²/2,  N = |c0|²σ0² + |c1|²σ1² + |c0·g0 + c1·g1|²·P_i
 * which is compared with the better antenna alone. GPL-3.0-or-later. */
#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/diversity.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define FS 11025.0

static unsigned long long rng = 88172645463325252ULL;
static double urand(void) {
  rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
  return ((rng >> 11) + 0.5) / 9007199254740992.0;
}
static double gauss(void) { return sqrt(-2.0 * log(urand())) * cos(2.0 * M_PI * urand()); }

enum { I_NONE, I_WIDE, I_CARRIER };

typedef struct {
  const char *name;
  DivMode mode;
  double complex h[2];
  double sigma[2];
  int    same_noise;        /* B's noise is A's                               */
  int    itype;
  double complex g[2];
  double i_amp;             /* interferer amplitude (per phasor sum)           */
  double i_f;               /* carrier frequency                               */
  double rot_dps;           /* h1 turns by this, degrees a second              */
  double secs;
} Case;

#define NW 200              /* phasors of the wideband interferer              */

static int fails;

/* Run a case; check at `nchk` moments in its last third, report the worst. */
static double run(const Case *k, double *worst_sir_gain) {
  Div *d = div_new(FS);
  div_set_tones(d, 2125, 2295, 45.45);
  div_set_mode(d, k->mode);
  if (k->mode == DIV_NULL) div_set_null(d, k->itype == I_CARRIER ? k->i_f : 1500.0, 100.0);
  const long n = (long)(k->secs * FS);
  const double sps = FS / 45.45;
  double ph = 0, bitpos = 0;
  int bit = 1;
  double complex wp[NW], wr[NW];
  for (int m = 0; m < NW; m++) {
    const double f = 300.0 + 2700.0 * m / NW + 5.0 * urand();
    wp[m] = cexp(I * 2.0 * M_PI * urand());
    wr[m] = cexp(I * 2.0 * M_PI * f / FS);
  }
  double complex cp = 1, cr = cexp(I * 2.0 * M_PI * k->i_f / FS);
  const double p_i = k->itype == I_WIDE ? k->i_amp * k->i_amp / 2.0 : k->itype == I_CARRIER ? k->i_amp * k->i_amp / 2.0 : 0;
  float l[512], r[512], o[512];
  double worst = 1e9, worst_sir = 1e9;
  long t = 0;
  while (t < n) {
    int m = 0;
    for (; m < 512 && t < n; m++, t++) {
      if ((bitpos += 1.0) >= sps) { bitpos -= sps; bit = urand() < 0.5; }
      ph += 2.0 * M_PI * (bit ? 2125.0 : 2295.0) / FS;
      if (ph > M_PI) ph -= 2.0 * M_PI;
      const double complex s = 0.1 * cexp(I * ph);
      const double rot = k->rot_dps * M_PI / 180.0 * t / FS;
      const double complex h1 = k->h[1] * cexp(I * rot);
      double complex iv = 0;
      if (k->itype == I_WIDE) {
        for (int q = 0; q < NW; q++) { iv += wp[q]; wp[q] *= wr[q]; }
        iv *= k->i_amp / sqrt(NW);
      } else if (k->itype == I_CARRIER) {
        iv = k->i_amp * cp;
        cp *= cr;
      }
      const double n0 = k->sigma[0] * gauss();
      const double n1 = k->same_noise ? n0 * k->sigma[1] / k->sigma[0] : k->sigma[1] * gauss();
      l[m] = (float)(creal(k->h[0] * s + k->g[0] * iv) + n0);
      r[m] = (float)(creal(h1 * s + k->g[1] * iv) + n1);
    }
    div_process(d, l, r, o, m);
    if ((t % 512) == 0 && t > n * 2 / 3) {
      double c4[4];
      div_coef(d, c4);
      const double complex c0 = c4[0] + I * c4[1], c1 = c4[2] + I * c4[3];
      const double rot = k->rot_dps * M_PI / 180.0 * t / FS;
      const double complex h1 = k->h[1] * cexp(I * rot);
      const double complex ch = c0 * k->h[0] + c1 * h1, cg = c0 * k->g[0] + c1 * k->g[1];
      double nind = cabs(c0) * cabs(c0) * k->sigma[0] * k->sigma[0] + cabs(c1) * cabs(c1) * k->sigma[1] * k->sigma[1];
      if (k->same_noise) {
        const double complex cn = c0 * k->sigma[0] + c1 * k->sigma[1];
        nind = creal(cn * conj(cn));
      }
      const double so = cabs(ch) * cabs(ch) * 0.005;
      const double no = nind + cabs(cg) * cabs(cg) * p_i;
      double best = -1e9;
      const double complex hk[2] = { k->h[0], h1 };
      for (int a = 0; a < 2; a++) {
        const double sa = cabs(hk[a]) * cabs(hk[a]) * 0.005;
        const double na = k->sigma[a] * k->sigma[a] + cabs(k->g[a]) * cabs(k->g[a]) * p_i;
        const double v = 10 * log10(sa / na);
        if (v > best) best = v;
      }
      const double gain = 10 * log10(so / no) - best;
      if (gain < worst) worst = gain;
      if (p_i > 0) {
        /* signal-to-interference against antenna A's */
        const double sir_o = so / (cabs(cg) * cabs(cg) * p_i + 1e-30);
        const double sir_a = cabs(k->h[0]) * cabs(k->h[0]) * 0.005 / (cabs(k->g[0]) * cabs(k->g[0]) * p_i);
        const double sg = 10 * log10(sir_o / sir_a);
        if (sg < worst_sir) worst_sir = sg;
      }
      if (!isfinite(c4[0] + c4[1] + c4[2] + c4[3])) { worst = -99; break; }
    }
  }
  DivStats st;
  div_stats(d, &st);
  printf("  %-34s gain %+6.2f dB  (est L %5.1f R %5.1f out %5.1f, coh %.2f, null %d, pick %d, ref %d)",
         k->name, worst, st.snr_l_db, st.snr_r_db, st.snr_out_db, st.coh_noise, st.null_on, st.pick, st.ref);
  if (worst_sir < 1e8) printf("  SIR %+5.1f dB", worst_sir);
  printf("\n");
  if (worst_sir_gain) *worst_sir_gain = worst_sir;
  div_free(d);
  return worst;
}

static void expect(const char *what, int ok) {
  if (!ok) { printf("FAIL: %s\n", what); fails++; }
}

int main(void) {
  const double sg = 0.096;            /* ≈ 0 dB SNR in 3 kHz for amplitude 0.1 */
  double sir;
  printf("STEREO RX combiner gate\n");

  Case eq = { "equal SNR, MRC", DIV_MRC, { 1, cexp(I * 1.2) }, { sg, sg }, 0, I_NONE, { 0, 0 }, 0, 0, 0, 20 };
  expect("MRC on equal antennas ≥ +2.5 dB", run(&eq, NULL) >= 2.5);
  eq.name = "equal SNR, AUTO"; eq.mode = DIV_AUTO;
  expect("AUTO on equal antennas ≥ +2.5 dB", run(&eq, NULL) >= 2.5);
  eq.name = "equal SNR, L+R (reference)"; eq.mode = DIV_SUM;
  run(&eq, NULL);

  Case cp = { "B a copy of A, AUTO", DIV_AUTO, { 1, 1 }, { sg, sg }, 1, I_NONE, { 0, 0 }, 0, 0, 0, 15 };
  const double gc = run(&cp, NULL);
  expect("B a copy of A: finite, within 0.3 dB", gc > -0.3 && gc < 0.3);

  Case deaf = { "B deaf, AUTO", DIV_AUTO, { 1, 0 }, { sg, sg }, 0, I_NONE, { 0, 0 }, 0, 0, 0, 15 };
  expect("B deaf: not below A by 0.3 dB", run(&deaf, NULL) >= -0.3);
  Case weak = { "B 6 dB weaker, AUTO", DIV_AUTO, { 1, 0.5 * cexp(I * 2.0) }, { sg, sg }, 0, I_NONE, { 0, 0 }, 0, 0, 0, 15 };
  expect("B 6 dB weaker: ≥ +0.7 dB (MRC theory +1.0)", run(&weak, NULL) >= 0.7);

  Case wide = { "coherent wideband QRN +20 dB, AUTO", DIV_AUTO, { 1, cexp(I * 0.7) }, { sg * 0.1, sg * 0.1 }, 0, I_WIDE,
                { 1, 0.8 * cexp(I * 2.5) }, sg * sqrt(2.0), 0, 0, 25 };
  expect("AUTO nulls a coherent noise: ≥ +10 dB", run(&wide, NULL) >= 10.0);
  wide.name = "coherent wideband QRN +20 dB, MRC"; wide.mode = DIV_MRC;
  run(&wide, NULL);
  wide.name = "coherent wideband QRN +20 dB, NULL"; wide.mode = DIV_NULL;
  expect("NULL on a coherent noise: ≥ +10 dB", run(&wide, NULL) >= 10.0);

  Case car = { "carrier 1500 Hz +14 dB, NULL", DIV_NULL, { 1, cexp(I * 0.4) }, { sg * 0.5, sg * 0.5 }, 0, I_CARRIER,
               { 1, 0.9 * cexp(I * 2.0) }, 0.5, 1500.0, 0, 15 };
  run(&car, &sir);
  expect("NULL takes a carrier down ≥ 25 dB against the station", sir >= 25.0);

  Case rot = { "R turning 10 deg/s, AUTO", DIV_AUTO, { 1, 1 }, { sg, sg }, 0, I_NONE, { 0, 0 }, 0, 0, 10.0, 40 };
  expect("AUTO follows 10°/s: ≥ +2.0 dB", run(&rot, NULL) >= 2.0);

  Case man = { "manual 0 deg 0 dB on in-phase", DIV_MANUAL, { 1, 1 }, { sg, sg }, 0, I_NONE, { 0, 0 }, 0, 0, 0, 5 };
  expect("manual in phase = +3 dB", fabs(run(&man, NULL) - 3.0) < 0.3);

  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails ? 1 : 0;
}
