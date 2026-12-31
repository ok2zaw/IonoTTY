/* test_deep.c — two decoders C at once, each on a thread of its own, read
 * each their own text (core/deep.c). GPL-3.0-or-later. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/deep.h"
#include "../core/tx.h"
#define FS 11025
#define N  (FS * 14)
typedef struct { const char *say, *want; float x[N + 441]; char out[512]; int n; } Run;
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
static void *work(void *arg) {
  Run *r = arg;
  DeepDec *d = deep_new(FS, 2125, 2295, 0, 0.25);
  float *win = malloc(sizeof(float) * DEEP_WINDOW);
  deep_set_window(d, 6.0, 0.25);
  for (int i = 0; i + 100 <= N; i += 100) {
    int64_t start; uint32_t idx;
    RttyChar c[256];
    deep_push(d, r->x + i, 100);
    if (!deep_take(d, win, &start, &idx)) continue;
    DeepTokens *t = deep_infer(win, deep_window_len(d), start, idx);
    const int k = t ? deep_merge(d, start, t, 0.0, c, 256) : 0;
    for (int j = 0; j < k && r->n < 511; j++) r->out[r->n++] = c[j].c;
    deep_tokens_free(t);
  }
  free(win);
  deep_free(d);
  return NULL;
}
int main(void) {
  static Run r[2] = { { .say = "CQ TEST OK2ZAW OK2ZAW CQ ", .want = "TEST OK2ZAW OK2ZAW" },
                      { .say = "DL1ABC DE W9XP 599 448 W9XP ", .want = "DE W9XP 599 448 W9XP" } };
  pthread_t th[2];
  int bad = 0;
  if (deep_net_error()) { printf("no network: %s\n", deep_net_error()); return 1; }
  for (int k = 0; k < 2; k++) make(r[k].say, r[k].x);
  for (int k = 0; k < 2; k++) pthread_create(&th[k], NULL, work, &r[k]);
  for (int k = 0; k < 2; k++) {
    pthread_join(th[k], NULL);
    const int ok = strstr(r[k].out, r[k].want) != NULL;
    printf("%d: %s  %s\n", k, ok ? "ok" : "BAD", r[k].out);
    bad |= !ok;
  }
  return bad;
}
