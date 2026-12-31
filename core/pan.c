/* pan.c — see pan.h. GPL-3.0-or-later. */
#include "pan.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

struct Pan {
  int   n;
  float in[PAN_N][4];
  float win[PAN_N], cs[PAN_N / 2], sn[PAN_N / 2];
  float re[PAN_N], im[PAN_N], pw[PAN_N];
};

Pan *pan_new(void) {
  Pan *p = calloc(1, sizeof *p);
  if (!p) return NULL;
  const double tp = 6.283185307179586;
  for (int i = 0; i < PAN_N; i++) p->win[i] = (float)((1.0 - cos(tp * i / PAN_N)) / PAN_N);   /* Hann; a tone of 1 gives 1 */
  for (int i = 0; i < PAN_N / 2; i++) { p->cs[i] = (float)cos(tp * i / PAN_N); p->sn[i] = (float)-sin(tp * i / PAN_N); }
  return p;
}
void pan_free(Pan *p) { free(p); }
void pan_reset(Pan *p) { p->n = 0; }

static void fft(Pan *p) {
  float *re = p->re, *im = p->im;
  for (int i = 1, j = 0; i < PAN_N; i++) {
    int b = PAN_N >> 1;
    for (; j & b; b >>= 1) j ^= b;
    j ^= b;
    if (i < j) {
      float t = re[i]; re[i] = re[j]; re[j] = t;
      t = im[i]; im[i] = im[j]; im[j] = t;
    }
  }
  for (int len = 2; len <= PAN_N; len <<= 1) {
    const int h = len / 2, st = PAN_N / len;
    for (int i = 0; i < PAN_N; i += len)
      for (int k = 0; k < h; k++) {
        const float c = p->cs[k * st], s = p->sn[k * st];
        const int a = i + k, b = a + h;
        const float xr = re[b] * c - im[b] * s, xi = re[b] * s + im[b] * c;
        re[b] = re[a] - xr; im[b] = im[a] - xi;
        re[a] += xr; im[a] += xi;
      }
  }
}

int pan_push(Pan *p, const float *z, int n, int ants, short *db) {
  int got = 0;
  while (n > 0) {
    int k = PAN_N - p->n;
    if (k > n) k = n;
    memcpy(p->in[p->n], z, sizeof(float) * 4 * (size_t)k);
    p->n += k; z += 4 * k; n -= k;
    if (p->n < PAN_N) break;
    const float g = (ants & 3) == 3 ? 0.5f : 1.0f;
    memset(p->pw, 0, sizeof p->pw);
    for (int a = 0; a < 2; a++) {
      if (!(ants >> a & 1)) continue;
      for (int i = 0; i < PAN_N; i++) { p->re[i] = p->in[i][2 * a] * p->win[i]; p->im[i] = p->in[i][2 * a + 1] * p->win[i]; }
      fft(p);
      for (int i = 0; i < PAN_N; i++) p->pw[i] += g * (p->re[i] * p->re[i] + p->im[i] * p->im[i]);
    }
    for (int i = 0; i < PAN_N; i++) db[i] = (short)lrintf(1000.0f * log10f(p->pw[(i + PAN_N / 2) & (PAN_N - 1)] + 1e-20f));
    memmove(p->in, p->in[PAN_HOP], sizeof(float) * 4 * (PAN_N - PAN_HOP));
    p->n = PAN_N - PAN_HOP;
    got = 1;
  }
  return got;
}

static double tone(const float *db, double b) {   /* the strongest bin within ~10 Hz */
  const int c = (int)floor(b + 0.5);
  double m = -300;
  for (int i = c - 2; i <= c + 2; i++) if (i >= 0 && i < PAN_N && db[i] > m) m = db[i];
  return m;
}

double pan_snap(const float *db, double b, double shift, double reach) {
  double mean = 0, best = -1e9, at = b;
  int n = 0;
  const int lo = (int)(b - 6 * reach), hi = (int)(b + 6 * reach);
  for (int i = lo; i <= hi; i++) if (i >= 0 && i < PAN_N) { mean += db[i]; n++; }
  if (!n) return b;
  mean /= n;
  for (double o = -reach; o <= reach; o += 0.5) {
    const double l = tone(db, b + o - shift / 2), r = tone(db, b + o + shift / 2);
    /* both tones are there; exactly on them; rather the near one than the strongest */
    const int il = (int)floor(b + o - shift / 2 + 0.5), ir = (int)floor(b + o + shift / 2 + 0.5);
    if (il < 0 || ir >= PAN_N) continue;
    const double q = (l < r ? l : r) + 0.25 * (db[il] + db[ir]) - 6.0 * fabs(o) / reach;
    if (q > best && (l < r ? l : r) > mean + 10) { best = q; at = b + o; }
  }
  return at;
}
