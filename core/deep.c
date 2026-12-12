/* deep.c — see deep.h. GPL-3.0-or-later. */
#include "deep.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "drtty_kernel.h"
#include "drtty_front.h"
#include "drtty_merge.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define D3     3          /* first decimation: 11025 → 3675            */
#define NTAP   96
#define RING   (DEEP_WINDOW * 2)

struct DeepDec {
  double  fs, fsd;        /* input, after the decimation by 3            */
  double  ph, dph;        /* mixer: the pair's centre to 0 Hz            */
  double  dph0, dph_hz;   /* the tuned centre's step; step per Hz off   */
  float   tap[NTAP];
  float   zr[NTAP], zi[NTAP];
  int     zpos, dcount;
  double  rt;             /* resampler: position in decimated samples   */
  float   pr, pi_, cr, ci;/* the last two decimated samples              */
  int64_t ndec;           /* decimated samples so far                    */
  int64_t nout;           /* 3200-S/s samples so far                      */
  float   ring[RING];
  int64_t next;           /* the next window's start                     */
  int64_t hop;
  int     win;            /* window, samples                              */
  double  lag_sum;
  long    lag_n;
  uint32_t windows;
  int     rev;
  SkimDrttyMerge *merge;
  SkimDrttyIta2   ita2;
};

struct DeepTokens { int64_t start; int len; GArray *tok; };

const char *deep_net_error(void) {
  const char *err = NULL;
  return skim_drtty_net_shared(&err) ? NULL : (err ? err : "no network");
}

DeepDec *deep_new(double fs, double mark, double space, int rev, double hop_s) {
  DeepDec *d = calloc(1, sizeof *d);
  if (!d) return NULL;
  d->fs = fs;
  d->fsd = fs / D3;
  d->dph = d->dph0 = 2.0 * M_PI * 0.5 * (mark + space) / fs;
  d->dph_hz = 2.0 * M_PI / fs;
  /* the model wants the mark low: a mark above the space is a reversal */
  d->rev = (rev != 0) ^ (mark > space);
  const double fc = 430.0 / fs;              /* the model sees ±150 Hz      */
  double sum = 0;
  for (int i = 0; i < NTAP; i++) {
    const double m = i - (NTAP - 1) / 2.0;
    const double s = m == 0 ? 2.0 * fc : sin(2.0 * M_PI * fc * m) / (M_PI * m);
    const double w = 0.54 - 0.46 * cos(2.0 * M_PI * i / (NTAP - 1));
    d->tap[i] = (float)(s * w);
    sum += s * w;
  }
  for (int i = 0; i < NTAP; i++) d->tap[i] = (float)(d->tap[i] / sum);
  if (hop_s < 0.5) hop_s = 0.5;
  if (hop_s > 10) hop_s = 10;
  d->win = DEEP_WINDOW;
  d->hop = (int64_t)llround(hop_s * DEEP_RATE / SKIM_DRTTY_OUT_HOP) * SKIM_DRTTY_OUT_HOP;
  d->next = 0;
  /* rtty_stream.py's StreamConfig: edge guard 0.5 s, 0.45 of a character */
  d->merge = skim_drtty_merge_new((int64_t)llround(0.5 * DEEP_RATE), 0.45 * (7.5 / 45.45 * DEEP_RATE));
  d->ita2.figs = FALSE;
  d->ita2.usos = TRUE;
  return d;
}

void deep_set_window(DeepDec *d, double win_s, double guard_s) {
  if (win_s < 4) win_s = 4;
  if (win_s > 12) win_s = 12;
  /* whole output frames, as the network's grid */
  d->win = (int)(llround(win_s * DEEP_RATE / SKIM_DRTTY_OUT_HOP) * SKIM_DRTTY_OUT_HOP);
  if (d->hop > d->win / 2) d->hop = d->win / 2 / SKIM_DRTTY_OUT_HOP * SKIM_DRTTY_OUT_HOP;
  skim_drtty_merge_free(d->merge);
  d->merge = skim_drtty_merge_new((int64_t)llround(guard_s * DEEP_RATE), 0.45 * (7.5 / 45.45 * DEEP_RATE));
}

int deep_window_len(const DeepDec *d) { return d->win; }
double deep_mean_lag(const DeepDec *d) { return d->lag_n ? d->lag_sum / d->lag_n : 0.0; }

void deep_set_offset(DeepDec *d, double hz) { d->dph = d->dph0 + hz * d->dph_hz; }

void deep_free(DeepDec *d) {
  if (!d) return;
  skim_drtty_merge_free(d->merge);
  free(d);
}

static void out_sample(DeepDec *d, float zr, float zi) {
  /* back up to 800 Hz: Re(z · e^{jπk/2}) */
  float v;
  switch (d->nout & 3) {
  case 0: v = zr; break;
  case 1: v = -zi; break;
  case 2: v = -zr; break;
  default: v = zi; break;
  }
  d->ring[d->nout % RING] = v;
  d->nout++;
}

void deep_push(DeepDec *d, const float *x, int n) {
  const double step = d->fsd / DEEP_RATE;    /* decimated samples per output */
  for (int i = 0; i < n; i++) {
    d->zr[d->zpos] = (float)(x[i] * cos(d->ph));
    d->zi[d->zpos] = (float)(-x[i] * sin(d->ph));
    d->ph += d->dph;
    if (d->ph > 2.0 * M_PI) d->ph -= 2.0 * M_PI;
    if (++d->zpos == NTAP) d->zpos = 0;
    if (++d->dcount < D3) continue;
    d->dcount = 0;
    float ar = 0, ai = 0;
    int p = d->zpos;
    for (int k = 0; k < NTAP; k++) {
      ar += d->tap[k] * d->zr[p];
      ai += d->tap[k] * d->zi[p];
      if (++p == NTAP) p = 0;
    }
    d->pr = d->cr; d->pi_ = d->ci;
    d->cr = ar; d->ci = ai;
    d->ndec++;
    /* outputs between the previous and this decimated sample */
    while (d->ndec >= 2 && d->rt <= (double)(d->ndec - 1)) {
      const double fr = d->rt - (double)(d->ndec - 2);
      out_sample(d, (float)(d->pr + fr * (d->cr - d->pr)), (float)(d->pi_ + fr * (d->ci - d->pi_)));
      d->rt += step;
    }
    if (d->ndec == 1) d->rt = 0.0 + 0.0;    /* the first output at sample 0 */
  }
}

int deep_take(DeepDec *d, float *win, int64_t *start, uint32_t *index) {
  if (d->next + d->win > d->nout) return 0;
  if (d->nout - d->next > RING) {             /* fell behind: skip ahead   */
    const int64_t late = d->nout - d->win - d->next;
    d->next += (late / d->hop + 1) * d->hop;
    if (d->next + d->win > d->nout) return 0;
  }
  for (int64_t i = 0; i < d->win; i++) {
    float v = d->ring[(d->next + i) % RING];
    if (d->rev && ((d->next + i) & 1)) v = -v;  /* mirror around 800 Hz */
    win[i] = v;
  }
  *start = d->next;
  *index = d->windows++;
  d->next += d->hop;
  return 1;
}

DeepTokens *deep_infer(const float *win, int len, int64_t start, uint32_t index) {
  const SkimDrttyNet *net = skim_drtty_net_shared(NULL);
  if (!net) return NULL;
  const guint T = 1 + (guint)len / SKIM_DRTTY_HOP;
  float *tile = malloc(sizeof(float) * (size_t)T * SKIM_DRTTY_BINS);
  const guint got = skim_drtty_spectrogram_ref(win, (guint)len, tile);
  if (got != T) { free(tile); return NULL; }
  skim_drtty_normalize(tile, T);
  const guint T1 = skim_drtty_output_frames(T);
  float *lp = malloc(sizeof(float) * (size_t)T1 * SKIM_DRTTY_CLASSES);
  skim_drtty_net_run(net, tile, T, lp, SKIM_DCW4_ISA_AUTO);
  DeepTokens *t = calloc(1, sizeof *t);
  t->start = start;
  t->len = len;
  t->tok = g_array_new(FALSE, FALSE, sizeof(SkimDrttyToken));
  skim_drtty_tokens(lp, T1, start, index, t->tok);
  free(lp);
  free(tile);
  return t;
}

void deep_tokens_free(DeepTokens *t) {
  if (!t) return;
  g_array_free(t->tok, TRUE);
  free(t);
}

int deep_merge(DeepDec *d, int64_t start, const DeepTokens *t, double min_p, RttyChar *out, int max) {
  GArray *done = g_array_new(FALSE, FALSE, sizeof(SkimDrttyToken));
  skim_drtty_merge_push(d->merge, start, t->len, (const SkimDrttyToken *)t->tok->data, t->tok->len, done);
  int n = 0;
  for (guint i = 0; i < done->len && n < max; i++) {
    const SkimDrttyToken *k = &g_array_index(done, SkimDrttyToken, i);
    d->lag_sum += (double)(start + t->len - k->sample) / DEEP_RATE;
    d->lag_n++;
    if (min_p > 0 && k->score < min_p) continue;
    const char c = skim_drtty_ita2_step(&d->ita2, k->code);
    if (!c || (c < 32 && c != '\r' && c != '\n') || c > 126) continue;
    RttyChar *o = &out[n++];
    memset(o, 0, sizeof *o);
    o->c = c;
    o->code = k->code;
    o->fig = (unsigned char)d->ita2.figs;
    double conf = k->score * 255.0;
    o->conf = (unsigned char)(conf < 0 ? 0 : conf > 255 ? 255 : conf);
  }
  g_array_free(done, TRUE);
  return n;
}
