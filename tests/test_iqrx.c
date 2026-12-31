/* test_iqrx.c — I/Q to audio: which sideband, how clean, two receivers in step. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../core/iqrx.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define N 48000
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static float in[4 * N], out[2 * (N / 4 + IQ_LAG)];

/* a carrier f Hz from the dial, on receiver 2 at ratio and phase */
static int run(IqRx *q, double f, double amp, double ratio, double ph, int step) {
  for (int i = 0; i < N; i++) {
    const double a = 2 * M_PI * f * i / IQ_FIN;
    in[4 * i] = (float)(amp * cos(a));
    in[4 * i + 1] = (float)(amp * sin(a));
    in[4 * i + 2] = (float)(amp * ratio * cos(a + ph));
    in[4 * i + 3] = (float)(amp * ratio * sin(a + ph));
  }
  int o = 0;
  for (int i = 0; i < N; i += step) o += iq_process(q, in + 4 * i, N - i < step ? N - i : step, out + 2 * o);
  return o;
}
/* amplitude and phase of audio f in channel c, over the last whole half second */
static void tone(int n, int c, double f, double *amp, double *ph) {
  double s = 0, k = 0;
  const int m = IQ_FOUT / 2, i0 = n - m;
  for (int i = 0; i < m; i++) {
    const double a = 2 * M_PI * f * i / IQ_FOUT;
    k += out[2 * (i0 + i) + c] * cos(a);
    s -= out[2 * (i0 + i) + c] * sin(a);
  }
  *amp = 2 * hypot(k, s) / m;
  *ph = atan2(s, k);
}
static double rms(int n) {
  double s = 0;
  for (int i = n / 2; i < n; i++) s += (double)out[2 * i] * out[2 * i];
  return 10 * log10(s / (n - n / 2) * 2 + 1e-20);
}
static double level(int lsb, double f) {
  IqRx *q = iq_new();
  iq_set_lsb(q, lsb);
  iq_set_gain(q, 0, 0);
  const double v = rms(run(q, f, 0.5, 1, 0, 480));
  iq_free(q);
  return v - 20 * log10(0.5);
}

int main(void) {
  static const int F[] = { 400, 915, 1275, 2125, 2295, 3000, 4000 };
  for (int i = 0; i < 7; i++) {
    CHECK(fabs(level(0, F[i])) < 0.1, "USB +%d Hz: %.2f dB", F[i], level(0, F[i]));
    CHECK(fabs(level(1, -F[i])) < 0.1, "LSB -%d Hz: %.2f dB", F[i], level(1, -F[i]));
    CHECK(level(0, -F[i]) < -85, "USB, other side -%d Hz: %.1f dB", F[i], level(0, -F[i]));
    CHECK(level(1, F[i]) < -85, "LSB, other side +%d Hz: %.1f dB", F[i], level(1, F[i]));
  }
  double worst = -200;
  for (int f = 4500; f < 24000; f += 377) { const double v = level(0, f); if (v > worst) worst = v; }
  CHECK(worst < -85, "out of band: %.1f dB", worst);
  CHECK(level(0, 0) < -85, "on the dial: %.1f dB", level(0, 0));
  printf("out of band %.1f dB, other side at 915 Hz %.1f dB\n", worst, level(0, -915));

  /* the right audio tone, and the antennas' relation kept (LSB: turned round) */
  for (int lsb = 0; lsb < 2; lsb++) {
    IqRx *q = iq_new();
    iq_set_lsb(q, lsb);
    const int n = run(q, lsb ? -2125 : 2125, 1e-4, 0.5, 1.0, 72);     /* a weak signal, automatic level */
    double a, b, pa, pb;
    tone(n, 0, 2125, &a, &pa);
    tone(n, 1, 2125, &b, &pb);
    double d = pb - pa;
    while (d > M_PI) d -= 2 * M_PI;
    while (d < -M_PI) d += 2 * M_PI;
    CHECK(fabs(b / a - 0.5) < 1e-3, "ratio %.4f", b / a);
    CHECK(fabs(d - (lsb ? -1.0 : 1.0)) < 1e-3, "phase %.4f (lsb %d)", d, lsb);
    iq_free(q);
  }
  /* the level: never over 0.51, also when a strong station starts */
  IqRx *q = iq_new();
  for (int k = 0; k < 12; k++) run(q, 2125, 1e-5, 1, 0, 72);
  const double g = iq_gain_db(q);
  float pk = 0;
  const int n = run(q, 2125, 0.5, 1, 0, 72);
  for (int i = 0; i < 2 * n; i++) if (fabsf(out[i]) > pk) pk = fabsf(out[i]);
  CHECK(g > 78, "gain on a weak signal %.1f dB", g);
  CHECK(pk < 0.51f, "peak %.3f at the attack", pk);
  /* the same output however the input is cut */
  static float one[2 * (N / 4 + IQ_LAG)];
  IqRx *p1 = iq_new(), *p2 = iq_new();
  const int n1 = run(p1, 1500, 0.01, 1, 0.3, N);
  memcpy(one, out, sizeof one);
  const int n2 = run(p2, 1500, 0.01, 1, 0.3, 71);
  CHECK(n1 == n2 && !memcmp(one, out, sizeof(float) * 2 * (size_t)n1), "blocks change the output");
  iq_free(q); iq_free(p1); iq_free(p2);
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
