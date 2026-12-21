/* lowcut.c — see lowcut.h. GPL-3.0-or-later. */
#include "lowcut.h"

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

double lowcut_for(double want, double mark, double space, double capture_hz) {
  if (want <= 0) return 0;
  const double low = (mark < space ? mark : space) - capture_hz - 45.0;
  const double top = low / 1.17;                  /* -0.2 dB at 1.17 × the corner */
  if (want > top) want = top;
  return want < 30 ? 0 : want;
}

void lowcut_set(LowCut *l, double fs, double fc) {
  if (l->fs == fs && l->fc == fc) return;
  memset(l, 0, sizeof *l);
  l->fs = fs;
  l->fc = fc;
  if (fc <= 0) return;
  /* inverse Chebyshev, 60 dB: the stop edge is fc / cosh(acosh(1000) / 10)
   * (231 Hz for 300); s-plane sections (s² + z²) / (s² + 2σs + p²),
   * bilinear with the stop edge prewarped */
  const int N = 2 * LOWCUT_NS;
  const double om = tan(M_PI * fc / cosh(acosh(1000.0) / N) / fs);
  const double a = asinh(1000.0) / N;
  for (int i = 0; i < LOWCUT_NS; i++) {
    const double th = M_PI * (2 * i + 1) / (2.0 * N);
    const double sg = om * sinh(a) * sin(th), wi = om * cosh(a) * cos(th), z = om * cos(th);
    const double p2 = sg * sg + wi * wi, a0 = 1.0 + 2.0 * sg + p2;
    l->b0[i] = (1.0 + z * z) / a0;
    l->b1[i] = 2.0 * (z * z - 1.0) / a0;
    l->a1[i] = 2.0 * (p2 - 1.0) / a0;
    l->a2[i] = (1.0 - 2.0 * sg + p2) / a0;
  }
}

void lowcut_run(LowCut *l, float *x, int n) {
  if (l->fc <= 0) return;
  for (int k = 0; k < n; k++) {
    double v = x[k];
    for (int i = 0; i < LOWCUT_NS; i++) {
      const double y = l->b0[i] * v + l->z1[i];
      l->z1[i] = l->b1[i] * v - l->a1[i] * y + l->z2[i];
      l->z2[i] = l->b0[i] * v - l->a2[i] * y;
      v = y;
    }
    x[k] = (float)v;
  }
  /* no denormals in a long silence */
  for (int i = 0; i < LOWCUT_NS; i++) {
    if (fabs(l->z1[i]) < 1e-30) l->z1[i] = 0;
    if (fabs(l->z2[i]) < 1e-30) l->z2[i] = 0;
  }
}
