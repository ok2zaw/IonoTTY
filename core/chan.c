/* chan.c — see chan.h. GPL-3.0-or-later. */
#include <stdlib.h>
#include "chan.h"
#include "front.h"
#include "lowcut.h"

#define BLK 1024
struct Chan { LowCut lc; Front *f; RttyDec *d; float iq[2 * BLK]; };

Chan *chan_new(const RttyParams *p, double fs, double mark, double space, double low_cut) {
  Chan *c = calloc(1, sizeof *c);
  if (!c) return NULL;
  RttyParams q = *p;
  lowcut_set(&c->lc, fs, lowcut_for(low_cut, mark, space, q.capture_hz));
  c->f = front_new(fs, mark, space, front_min_rate(q.shift, q.capture_hz));
  if (c->f) { q.rate = front_out_rate(c->f); c->d = rtty_new(&q); }
  if (!c->d) { chan_free(c); return NULL; }
  return c;
}
void chan_free(Chan *c) {
  if (!c) return;
  if (c->d) rtty_free(c->d);
  if (c->f) front_free(c->f);
  free(c);
}
int chan_process(Chan *c, float *x, int n, RttyChar *out, int max) {
  int k = 0;
  while (n > 0) {
    const int m = n > BLK ? BLK : n;
    lowcut_run(&c->lc, x, m);
    const int z = front_process(c->f, x, m, c->iq, BLK);
    k += rtty_process_ex(c->d, c->iq, z, out + k, max - k);
    x += m;
    n -= m;
  }
  return k;
}
void chan_resync(Chan *c) { rtty_resync(c->d); }
void chan_status(const Chan *c, RttyStatus *s) { rtty_status(c->d, s); }
