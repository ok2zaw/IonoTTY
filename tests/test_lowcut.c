/* test_lowcut.c — the input's low cut: levels, low pairs, blocks. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../core/lowcut.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define FS 11025.0
#define N  22050
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static double level(double fc, double f) {
  static float x[N];
  LowCut l;
  memset(&l, 0, sizeof l);
  lowcut_set(&l, FS, fc);
  for (int i = 0; i < N; i++) x[i] = (float)sin(2 * M_PI * f * i / FS);
  lowcut_run(&l, x, N);
  double s = 0;
  for (int i = N / 2; i < N; i++) s += (double)x[i] * x[i];
  return 10 * log10(s / (N / 2) * 2 + 1e-20);
}

int main(void) {
  const double fc = lowcut_for(300, 2125, 2295, 60);
  CHECK(fc == 300, "corner %.1f for 2125/2295", fc);
  for (int f = 50; f <= 2000; f += f < 500 ? 50 : 500) printf("%5d Hz %7.1f dB\n", f, level(fc, f));
  for (int f = 10; f <= 230; f += 10) CHECK(level(fc, f) < -59, "%d Hz only %.1f dB", f, level(fc, f));
  CHECK(fabs(level(fc, 300) + 3.01) < 0.1, "corner %.2f dB", level(fc, 300));
  CHECK(fabs(level(fc, 400)) < 0.1, "400 Hz %.2f dB", level(fc, 400));
  /* a low pair pulls the corner down, so its tones pass */
  const double lo = lowcut_for(300, 595, 425, 60);
  CHECK(lo > 200 && lo < 300, "corner %.1f for 595/425", lo);
  CHECK(level(lo, 425 - 60 - 45) > -0.25, "425 Hz pair's edge %.2f dB", level(lo, 425 - 60 - 45));
  CHECK(lowcut_for(300, 270, 100, 60) == 0, "no cut for a pair at 100 Hz");
  CHECK(lowcut_for(0, 2125, 2295, 60) == 0, "0 is off");
  /* blocks and a repeated set give the same samples */
  static float a[N], b[N];
  for (int i = 0; i < N; i++) a[i] = b[i] = (float)(sin(i * 0.37) * 0.5 + 0.3);
  LowCut la, lb;
  memset(&la, 0, sizeof la); memset(&lb, 0, sizeof lb);
  lowcut_set(&la, FS, 300);
  lowcut_run(&la, a, N);
  for (int i = 0; i < N; i += 441) { lowcut_set(&lb, FS, 300); lowcut_run(&lb, b + i, N - i < 441 ? N - i : 441); }
  CHECK(!memcmp(a, b, sizeof a), "blocks differ");
  printf(fails ? "%d failures\n" : "low cut OK\n", fails);
  return fails != 0;
}
