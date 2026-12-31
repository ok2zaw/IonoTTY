/* test_pan.c — level, place and side of a tone in the band spectrum, the two
 * antennas, and the snap to an RTTY pair. GPL-3.0-or-later. */
#include "../core/pan.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int bad;
static void ok(int c, const char *s) { printf("%s %s\n", c ? "ok  " : "FAIL", s); if (!c) bad = 1; }
static float z[4 * 48000];
static float rn(void) { return (float)rand() / (float)RAND_MAX - 0.5f; }

int main(void) {
  static short db[PAN_N];
  static float f[PAN_N];
  Pan *p = pan_new();
  const double hz = 7000.0, w = 6.283185307179586 / 48000.0;
  for (int i = 0; i < 48000; i++) {
    z[4 * i] = (float)(0.01 * cos(w * hz * i)); z[4 * i + 1] = (float)(0.01 * sin(w * hz * i));       /* 1: +7 kHz, -40 dBFS */
    z[4 * i + 2] = (float)(0.1 * cos(w * hz * i)); z[4 * i + 3] = (float)(-0.1 * sin(w * hz * i));    /* 2: -7 kHz, -20 dBFS */
  }
  int n = 0;
  for (int i = 0; i + 38 <= 48000; i += 38) n += pan_push(p, z + 4 * i, 38, 1, db);
  const int up = PAN_N / 2 + (int)lrint(hz * PAN_N / 48000), dn = PAN_N - up;
  int m = 0;
  for (int i = 0; i < PAN_N; i++) if (db[i] > db[m]) m = i;
  ok(n == 10, "a frame every 4096 samples");
  ok(abs(m - up) <= 1, "a tone above the dial is above it");
  ok(abs(db[m] + 4000) < 150, "its level");
  ok(db[dn] < -9000, "no image, and nothing of the other antenna");
  pan_reset(p);
  for (int i = 0; i + 38 <= 48000; i += 38) pan_push(p, z + 4 * i, 38, 3, db);
  ok(abs(db[up] + 4300) < 150 && abs(db[dn] + 2300) < 150, "both antennas: the mean power");
  /* a pair 170 Hz apart in noise, middle at -3000 Hz; a stronger one 500 Hz off */
  for (int i = 0; i < 48000; i++) {
    const int sp = i / 1060 & 1;
    const double a = w * (-3000 + (sp ? 85 : -85)) * i, b = w * (-2500 + (sp ? 85 : -85)) * i;
    z[4 * i] = (float)(0.01 * cos(a) + 0.05 * cos(b)) + 0.02f * rn();
    z[4 * i + 1] = (float)(0.01 * sin(a) + 0.05 * sin(b)) + 0.02f * rn();
  }
  pan_reset(p);
  int k = 0;
  for (int i = 0; i + 38 <= 48000; i += 38)
    if (pan_push(p, z + 4 * i, 38, 1, db)) { k++; for (int j = 0; j < PAN_N; j++) f[j] += (db[j] / 100.0f - f[j]) / (float)k; }
  const double B = 48000.0 / PAN_N;
  double worst = 0;
  for (int o = -150; o <= 150; o += 25) {
    const double at = (pan_snap(f, PAN_N / 2 + (-3000 + o) / B, 170 / B, 170 / B) - PAN_N / 2) * B + 3000;
    if (fabs(at) > worst) worst = fabs(at);
  }
  printf("     worst snap %.1f Hz\n", worst);
  ok(worst < 12, "a click up to 150 Hz off finds the pair");
  const double q = PAN_N / 2 + 9000 / B;
  ok(pan_snap(f, q, 170 / B, 170 / B) == q, "in bare noise the click stays");
  pan_free(p);
  return bad;
}
