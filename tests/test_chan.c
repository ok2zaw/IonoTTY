/* test_chan.c — two channels side by side (core/chan.c), each its own text.
 * GPL-3.0-or-later. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/chan.h"
#include "../core/tx.h"
#define FS 11025
#define N  (FS * 14)
static void make(const char *text, float *x) {
  AfskParams p = { FS, 2125, 2295, 45.45, 1.5, 0.5, 0.3, 0.3, 0, 0 };
  Afsk *a = afsk_new(&p);
  RttyTx *t = rtx_new(TX_USOS_ON);
  char e[256];
  rtx_begin(t);
  for (const char *c = text; *c; c++) rtx_put(t, *c);
  afsk_start(a);
  for (int i = 0; i < N; i += 441) {
    int ne = 0;
    if (afsk_active(a)) afsk_render(a, t, 1, x + i, 441, e, &ne, 256);
  }
  for (int i = 0; i < N; i++) x[i] += 0.02f * ((float)rand() / RAND_MAX - 0.5f);
  afsk_free(a);
  rtx_free(t);
}
int main(void) {
  static const char *const say[2] = { "CQ TEST OK2ZAW OK2ZAW CQ ", "DL1ABC DE W9XP 599 448 W9XP " };
  static float x[2][N + 441];
  RttyParams p;
  memset(&p, 0, sizeof p);
  p.baud = 45.45; p.shift = 170; p.capture_hz = 60; p.uos = 1; p.raw = 1;
  p.tuned = 1; p.afc = 1; p.sync = 1; p.ml = 1; p.sq_llr = 5; p.sq_q = 2.5;
  Chan *c[2];
  char out[2][256] = { "", "" };
  int n[2] = { 0, 0 }, bad = 0;
  for (int k = 0; k < 2; k++) { make(say[k], x[k]); c[k] = chan_new(&p, FS, 2125, 2295, 300); if (!c[k]) return 1; }
  for (int i = 0; i + 100 <= N; i += 100)
    for (int k = 0; k < 2; k++) {
      RttyChar r[16];
      const int m = chan_process(c[k], x[k] + i, 100, r, 16);
      for (int j = 0; j < m && n[k] < 255; j++) out[k][n[k]++] = r[j].c;
    }
  for (int k = 0; k < 2; k++) {
    const int ok = strstr(out[k], k ? "W9XP 599 448" : "OK2ZAW OK2ZAW") != NULL;
    printf("%d: %s  %s\n", k, ok ? "ok" : "BAD", out[k]);
    bad |= !ok;
    chan_free(c[k]);
  }
  return bad;
}
