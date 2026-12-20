/* test_resample.c — core/resample.c: pass band flat, folding ≥ 90 dB down,
 * the same output however the input is cut into blocks. GPL-3.0-or-later. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "../core/resample.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static double level_db(const float *y, int n, int ch, double f, double fs) {
  const int s = 2048, m = n - s - 16;
  double re = 0, im = 0, w = 0;
  for (int i = 0; i < m; i++) {
    const double h = 0.5 - 0.5 * cos(2 * M_PI * i / (m - 1));
    re += h * y[(size_t)ch * (s + i)] * cos(2 * M_PI * f * i / fs);
    im += h * y[(size_t)ch * (s + i)] * sin(2 * M_PI * f * i / fs);
    w += h;
  }
  return 20 * log10(2 * sqrt(re * re + im * im) / w + 1e-30);
}

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

int main(void) {
  const double rates[] = { 12000, 44100, 48000, 96000, 192000, 8000 };
  const double fo = 11025;
  for (unsigned r = 0; r < sizeof rates / sizeof rates[0]; r++) {
    const double fin = rates[r];
    const int n = (int)fin * 2;
    float *x = malloc(sizeof(float) * 2 * n), *y = malloc(sizeof(float) * 2 * (n * 2 + 16));
    const double top = fin < fo ? 0.38 * fin : 4200;
    /* pass band */
    for (double f = 300; f <= top; f += 300) {
      for (int i = 0; i < n; i++) x[2 * i] = x[2 * i + 1] = (float)sin(2 * M_PI * f * i / fin);
      Resampler *rs = rs_new(fin, fo, 2);
      const int k = rs_process(rs, x, n, y);
      const double d = level_db(y, k, 2, f, fo);
      CHECK(fabs(d) < 0.01, "%.0f -> %.0f: %.0f Hz at %+.3f dB", fin, fo, f, d);
      rs_free(rs);
    }
    /* folding: tones above 6.85 kHz must not land in 0..4.2 kHz */
    if (fin / 2 > 6950) {
      double worst = -300;
      for (double f = 6850; f < fin / 2 - 100; f += 397) {
        double g = fmod(f, fo);
        if (g > fo / 2) g = fo - g;
        if (g > 4200) continue;
        for (int i = 0; i < n; i++) x[2 * i] = x[2 * i + 1] = (float)sin(2 * M_PI * f * i / fin);
        Resampler *rs = rs_new(fin, fo, 2);
        const int k = rs_process(rs, x, n, y);
        const double d = level_db(y, k, 2, g, fo);
        if (d > worst) worst = d;
        rs_free(rs);
      }
      CHECK(worst < -90, "%.0f -> %.0f: folding only %.1f dB down", fin, fo, worst);
      printf("%6.0f -> 11025: folding into 0..4.2 kHz at most %.1f dB\n", fin, worst);
    }
    /* blocks: one call vs odd-sized pieces give the same samples */
    for (int i = 0; i < n; i++) { x[2 * i] = (float)sin(i * 0.37) * 0.5f; x[2 * i + 1] = (float)cos(i * 0.11) * 0.5f; }
    Resampler *a = rs_new(fin, fo, 2), *b = rs_new(fin, fo, 2);
    const int ka = rs_process(a, x, n, y);
    float *z = malloc(sizeof(float) * 2 * (n * 2 + 16));
    int kb = 0, at = 0;
    unsigned piece = 1;
    while (at < n) {
      int m = (int)(piece % 5000) + 1;
      if (m > n - at) m = n - at;
      kb += rs_process(b, x + 2 * at, m, z + 2 * kb);
      at += m;
      piece = piece * 7 + 13;
    }
    double md = 0;
    for (int i = 0; i < 2 * (ka < kb ? ka : kb); i++) if (fabs(y[i] - z[i]) > md) md = fabs(y[i] - z[i]);
    CHECK(ka == kb && md < 1e-6, "%.0f: blocks differ (%d vs %d samples, max diff %g)", fin, ka, kb, md);
    rs_free(a); rs_free(b);
    free(x); free(y); free(z);
  }
  printf(fails ? "%d failures\n" : "resampler OK\n", fails);
  return fails != 0;
}
