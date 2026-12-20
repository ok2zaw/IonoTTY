/* resample.c — see resample.h. GPL-3.0-or-later. */
#include "resample.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define RS_HW    14.0     /* half-width, in periods of the lower rate      */
#define RS_PASS  0.380    /* flat to this × the lower rate                 */
#define RS_STOP  0.620    /* ≥ 100 dB down from here (folds onto RS_PASS)  */
#define RS_BETA  10.06    /* Kaiser β for 100 dB                           */
#define RS_TAB   1024     /* table points per unit of normalised time      */
#define RS_CHUNK 4096     /* input frames taken at a time                  */

struct Resampler {
  double fin, fout, step;   /* step: input frames per output frame         */
  double scale;             /* normalised time per input frame             */
  double gain;
  int ch, hw_in;            /* hw_in: half-width in input frames (ceil)    */
  int ntab;                 /* table: h(τ) for τ = 0 … RS_HW, RS_TAB/unit   */
  float *tab;
  float *buf;               /* 2·hw_in history + a chunk, interleaved      */
  int have;                 /* frames in buf                               */
  double pos;               /* next output time, in buf frames             */
  int pass;                 /* fin == fout                                 */
};

static double bessel_i0(double x) {
  double s = 1, t = 1;
  for (int k = 1; k < 50; k++) {
    t *= (x / (2 * k)) * (x / (2 * k));
    s += t;
    if (t < 1e-12 * s) break;
  }
  return s;
}

/* the prototype at normalised time τ (1 = a period of the lower rate):
 * cutoff halfway between RS_PASS and RS_STOP, Kaiser over ±RS_HW */
static double proto(double tau) {
  const double fc = 0.5 * (RS_PASS + RS_STOP);           /* = 0.5: Nyquist */
  const double a = M_PI * 2 * fc * tau;
  const double s = fabs(a) < 1e-12 ? 1.0 : sin(a) / a;
  const double u = tau / RS_HW;
  if (fabs(u) >= 1) return 0;
  return 2 * fc * s * bessel_i0(RS_BETA * sqrt(1 - u * u)) / bessel_i0(RS_BETA);
}

Resampler *rs_new(double fin, double fout, int ch) {
  if (fin <= 0 || fout <= 0 || ch < 1 || ch > 2) return NULL;
  Resampler *r = calloc(1, sizeof *r);
  if (!r) return NULL;
  r->fin = fin; r->fout = fout; r->ch = ch;
  r->step = fin / fout;
  r->pass = fabs(fin - fout) < 1e-9;
  const double flo = fin < fout ? fin : fout;
  r->scale = flo / fin;                    /* input frame → normalised time */
  r->gain = r->scale;                      /* unity DC gain                 */
  r->hw_in = (int)ceil(RS_HW / r->scale);
  r->ntab = (int)(RS_HW * RS_TAB) + 2;
  r->tab = malloc(sizeof(float) * (size_t)r->ntab);
  r->buf = malloc(sizeof(float) * (size_t)ch * (size_t)(2 * r->hw_in + RS_CHUNK + 2));
  if (!r->tab || !r->buf) { rs_free(r); return NULL; }
  for (int i = 0; i < r->ntab; i++) r->tab[i] = (float)proto((double)i / RS_TAB);
  /* the sum over the taps is not exactly 1/scale for every phase; take
   * the mean so the pass band sits at 0 dB */
  double sum = 0;
  const int ph = 64;
  for (int p = 0; p < ph; p++) {
    const double fr = (double)p / ph;
    for (int k = -r->hw_in; k <= r->hw_in; k++) sum += proto((k - fr) * r->scale);
  }
  r->gain = ph / sum;
  rs_reset(r);
  return r;
}

void rs_free(Resampler *r) {
  if (!r) return;
  free(r->tab);
  free(r->buf);
  free(r);
}

void rs_reset(Resampler *r) {
  /* start with a half-width of silence, so the first output is at t = 0 */
  r->have = r->hw_in;
  memset(r->buf, 0, sizeof(float) * (size_t)r->ch * (size_t)r->have);
  r->pos = r->hw_in;
}

double rs_fin(const Resampler *r) { return r->fin; }
double rs_delay(const Resampler *r) { return r->pass ? 0 : r->hw_in / r->step; }
int rs_max_out(const Resampler *r, int n) { return (int)(n / r->step) + 2; }

static inline float tap(const Resampler *r, double tau) {
  double a = fabs(tau) * RS_TAB;
  const int i = (int)a;
  if (i >= r->ntab - 1) return 0;
  const float f = (float)(a - i);
  return r->tab[i] + f * (r->tab[i + 1] - r->tab[i]);
}

int rs_process(Resampler *r, const float *in, int n, float *out) {
  const int ch = r->ch;
  if (r->pass) {
    memcpy(out, in, sizeof(float) * (size_t)ch * (size_t)n);
    return n;
  }
  int o = 0;
  while (n > 0) {
    const int m = n > RS_CHUNK ? RS_CHUNK : n;
    memcpy(r->buf + (size_t)ch * r->have, in, sizeof(float) * (size_t)ch * (size_t)m);
    r->have += m;
    in += (size_t)ch * m;
    n -= m;
    /* an output at pos needs frames floor(pos) - hw_in + 1 … floor(pos) + hw_in */
    while (r->pos + r->hw_in < r->have) {
      const int i0 = (int)floor(r->pos);
      const double fr = r->pos - i0;
      double a0 = 0, a1 = 0;
      for (int k = -r->hw_in + 1; k <= r->hw_in; k++) {
        const float h = tap(r, (k - fr) * r->scale);
        const float *x = r->buf + (size_t)ch * (i0 + k);
        a0 += h * x[0];
        if (ch == 2) a1 += h * x[1];
      }
      out[(size_t)ch * o] = (float)(a0 * r->gain);
      if (ch == 2) out[(size_t)ch * o + 1] = (float)(a1 * r->gain);
      o++;
      r->pos += r->step;
    }
    /* keep the frames the next outputs still need */
    int keep_from = (int)floor(r->pos) - r->hw_in + 1;
    if (keep_from < 0) keep_from = 0;
    if (keep_from > r->have) keep_from = r->have;
    memmove(r->buf, r->buf + (size_t)ch * keep_from, sizeof(float) * (size_t)ch * (size_t)(r->have - keep_from));
    r->have -= keep_from;
    r->pos -= keep_from;
  }
  return o;
}
