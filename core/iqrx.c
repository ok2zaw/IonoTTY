/* iqrx.c — see iqrx.h. GPL-3.0-or-later. */
#include "iqrx.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define NT   1023             /* taps at 48 kS/s: 10.6 ms delay          */
#define DEC  (IQ_FIN / IQ_FOUT)
#define F_LO 200.0
#define F_HI 4200.0
#define BLK  IQ_LAG
#define G_MAX 10000.0f        /* +80 dB                                   */

struct IqRx {
  float hr[NT], hi[NT];       /* the band pass, time reversed             */
  float buf[4][2 * NT];       /* re1, im1, re2, im2, each written twice   */
  int   pos, phase, lsb;
  int   agc;
  float g, fixed;             /* gain at the end of the last block        */
  int   hold;                 /* blocks left before the gain may rise     */
  float blk[2 * BLK];         /* the block being filled                   */
  float old[2 * BLK];         /* the one before it, going out             */
  float pk;
  int   nb;
};

static double bessel_i0(double x) {
  double s = 1, t = 1;
  for (int k = 1; k < 60; k++) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; if (t < 1e-12 * s) break; }
  return s;
}

void iq_reset(IqRx *q) {
  memset(q->buf, 0, sizeof q->buf);
  memset(q->blk, 0, sizeof q->blk);
  memset(q->old, 0, sizeof q->old);
  q->pos = q->phase = q->nb = q->hold = 0;
  q->pk = 0;
}

IqRx *iq_new(void) {
  IqRx *q = calloc(1, sizeof *q);
  if (!q) return NULL;
  const double beta = 9.0, fc = 0.5 * (F_HI - F_LO) / IQ_FIN, f0 = 0.5 * (F_HI + F_LO) / IQ_FIN;
  for (int i = 0; i < NT; i++) {
    const double t = i - (NT - 1) / 2, r = t / ((NT - 1) / 2);
    const double s = t == 0 ? 2 * fc : sin(2 * M_PI * fc * t) / (M_PI * t);
    const double h = s * bessel_i0(beta * sqrt(1 - r * r)) / bessel_i0(beta);
    q->hr[NT - 1 - i] = (float)(h * cos(2 * M_PI * f0 * t));
    q->hi[NT - 1 - i] = (float)(h * sin(2 * M_PI * f0 * t));
  }
  q->agc = 1;
  q->g = 100.0f;
  q->fixed = 100.0f;
  return q;
}
void iq_free(IqRx *q) { free(q); }
void iq_set_lsb(IqRx *q, int lsb) { q->lsb = lsb != 0; }
void iq_set_gain(IqRx *q, int automatic, double db) {
  q->agc = automatic != 0;
  q->fixed = (float)pow(10.0, db / 20.0);
}
double iq_gain_db(const IqRx *q) { return 20.0 * log10(q->g); }

/* A block is complete: send out the one before it, the gain moving so that
 * neither goes over. Down at once, up 6 dB/s after 2 s without a peak. */
static void level(IqRx *q, float *lr) {
  const float g0 = q->g;
  float g = g0;
  if (!q->agc) g = q->fixed;
  else {
    if (q->pk * g > 0.5f) { g = 0.35f / q->pk; q->hold = 2 * IQ_FOUT / BLK; }
    else if (q->pk * g > 0.25f) q->hold = 2 * IQ_FOUT / BLK;
    else if (q->hold > 0) q->hold--;
    else g *= 1.00184f;                        /* 6 dB in 375 blocks */
    if (g > G_MAX) g = G_MAX;
  }
  for (int i = 0; i < BLK; i++) {
    const float k = g0 + (g - g0) * (float)(i + 1) / BLK;
    lr[2 * i] = q->old[2 * i] * k;
    lr[2 * i + 1] = q->old[2 * i + 1] * k;
  }
  memcpy(q->old, q->blk, sizeof q->old);
  q->g = g;
  q->pk = 0;
  q->nb = 0;
}

int iq_process(IqRx *q, const float *in, int n, float *lr) {
  int o = 0;
  const float sg = q->lsb ? -1.0f : 1.0f;      /* LSB: the conjugate, then the same filter */
  for (int i = 0; i < n; i++, in += 4) {
    const int p = q->pos;
    for (int c = 0; c < 4; c++) q->buf[c][p] = q->buf[c][p + NT] = c & 1 ? sg * in[c] : in[c];
    q->pos = p + 1 == NT ? 0 : p + 1;
    if (++q->phase < DEC) continue;
    q->phase = 0;
    for (int c = 0; c < 2; c++) {
      const float *re = q->buf[2 * c] + q->pos, *im = q->buf[2 * c + 1] + q->pos;
      float a = 0;
      for (int k = 0; k < NT; k++) a += re[k] * q->hr[k] - im[k] * q->hi[k];
      q->blk[2 * q->nb + c] = a;
      if (fabsf(a) > q->pk) q->pk = fabsf(a);
    }
    if (++q->nb == BLK) { level(q, lr + 2 * o); o += BLK; }
  }
  return o;
}
