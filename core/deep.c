/* deep.c — see deep.h. GPL-3.0-or-later. */
#include "deep.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drtty_kernel.h"
#include "drtty_front.h"
#include "drtty_merge.h"
#include "deeplex.h"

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
  int64_t mark;           /* deep_mark(): nout then                       */
  double  lag_sum;
  long    lag_n;
  uint32_t windows;
  int     rev;
  SkimDrttyMerge *merge;
  SkimDrttyIta2   ita2;
  /* 1.0.0: calls read with the callsign list (deeplex.h) */
  const DeepLex  *lex;
  DeepMem        *mem;
  double          tau, bonus;
  int             dist;
  long            lex_words, lex_changed;
};

struct DeepTokens { int64_t start; int len; GArray *tok; float *lp; guint T1; };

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
  if (hop_s < 0.1) hop_s = 0.1;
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

void deep_mark(DeepDec *d) { d->mark = d->nout; }

int deep_window_len(const DeepDec *d) { return d->win; }
double deep_mean_lag(const DeepDec *d) { return d->lag_n ? d->lag_sum / d->lag_n : 0.0; }

void deep_set_offset(DeepDec *d, double hz) { d->dph = d->dph0 + hz * d->dph_hz; }

void deep_free(DeepDec *d) {
  if (!d) return;
  skim_drtty_merge_free(d->merge);
  deepmem_free(d->mem);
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
  t->lp = lp;
  t->T1 = T1;
  if (getenv("IONOTTY_DEEP_DUMP")) {          /* testing: every window's log-probs */
    FILE *f = fopen(getenv("IONOTTY_DEEP_DUMP"), "ab");
    if (f) {
      const int64_t s64 = start;
      const int32_t t32 = (int32_t)T1;
      fwrite(&s64, sizeof s64, 1, f);
      fwrite(&t32, sizeof t32, 1, f);
      fwrite(lp, sizeof(float), (size_t)T1 * SKIM_DRTTY_CLASSES, f);
      fclose(f);
    }
  }
  free(tile);
  return t;
}

void deep_tokens_free(DeepTokens *t) {
  if (!t) return;
  g_array_free(t->tok, TRUE);
  free(t->lp);
  free(t);
}

/* ---- 1.0.0: words read again with the callsign list --------------------- */

void deep_set_lexicon(DeepDec *d, const DeepLex *lex, double tau, int dist, double bonus) {
  d->lex = lex;
  d->tau = tau;
  d->dist = dist;
  d->bonus = bonus;
  if (!d->mem) d->mem = deepmem_new();
}

void deep_lexicon_stats(const DeepDec *d, long *words, long *changed) {
  if (words) *words = d->lex_words;
  if (changed) *changed = d->lex_changed;
}

/* ITA2 as the model's labels (drtty.py), '?' where a shift has no glyph */
static const char ITA_LT[32] = {
  '?', 'E', '\n', 'A', ' ', 'S', 'I', 'U', '\r', 'D', 'R', 'J', 'N', 'F', 'C', 'K',
  'T', 'Z', 'L', 'W', 'H', 'Y', 'P', 'Q', 'O', 'B', 'G', '?', 'M', 'X', 'V', '?',
};
static const char ITA_FG[32] = {
  '?', '3', '\n', '-', ' ', '?', '8', '7', '\r', '$', '4', '\'', ',', '!', ':', '(',
  '5', '"', ')', '2', '#', '6', '0', '1', '9', '?', '&', '?', '.', '/', ';', '?',
};
#define C_LTRS 31
#define C_FIGS 27
static int is_sep(guint8 c) { return c == 4 || c == 8 || c == 2; }

/* text -> codes, shifts only where needed from the state figs */
static int encode(const char *w, int figs, guint8 *out, int max) {
  int n = 0;
  for (; *w && n < max - 1; w++) {
    const int fig = (*w >= '0' && *w <= '9') || *w == '/';
    const char *tab = fig ? ITA_FG : ITA_LT;
    int code = -1;
    for (int k = 1; k < 32 && code < 0; k++) if (tab[k] == *w && k != 4 && k != 2 && k != 8) code = k;
    if (code < 0) return -1;
    if (fig != figs) { out[n++] = fig ? C_FIGS : C_LTRS; figs = fig; }
    out[n++] = (guint8)code;
  }
  return *w ? -1 : n;
}

static double lse(double a, double b) {
  if (a == -INFINITY) return b;
  if (b == -INFINITY) return a;
  return a > b ? a + log1p(exp(b - a)) : b + log1p(exp(a - b));
}

/* −log P(codes | frames f0..f1−1) by CTC; INFINITY when it can't be read there */
static double ctc_nll(const float *lp, int f0, int f1, const guint8 *c, int n) {
  const int S = 2 * n + 1;
  if (n <= 0 || f1 - f0 < n || S > 128) return INFINITY;
  double a[128], b[128];
  for (int s = 0; s < S; s++) a[s] = -INFINITY;
  const float *row = lp + (size_t)f0 * SKIM_DRTTY_CLASSES;
  a[0] = row[SKIM_DRTTY_BLANK];
  a[1] = row[c[0]];
  for (int t = f0 + 1; t < f1; t++) {
    row = lp + (size_t)t * SKIM_DRTTY_CLASSES;
    for (int s = 0; s < S; s++) {
      double v = a[s];
      if (s > 0) v = lse(v, a[s - 1]);
      if (s > 1 && (s & 1) && c[s / 2] != c[s / 2 - 1]) v = lse(v, a[s - 2]);
      b[s] = v == -INFINITY ? v : v + row[(s & 1) ? c[s / 2] : SKIM_DRTTY_BLANK];
    }
    memcpy(a, b, sizeof(double) * (size_t)S);
  }
  const double r = lse(a[S - 1], S > 1 ? a[S - 2] : -INFINITY);
  return r == -INFINITY ? INFINITY : -r;
}

static void lex_correct(DeepDec *d, const DeepTokens *t, GArray *out) {
  const SkimDrttyToken *tk = (const SkimDrttyToken *)t->tok->data;
  const int n = (int)t->tok->len;
  int figs = 0;
  for (int i = 0; i < n;) {
    if (is_sep(tk[i].code)) {
      g_array_append_val(out, tk[i]);
      if (tk[i].code == 4) figs = 0;
      i++;
      continue;
    }
    int j = i;
    while (j < n && !is_sep(tk[j].code)) j++;
    const int figs0 = figs;
    char text[24];
    int tl = 0, bad = 0, dig = 0, alpha = 0;
    for (int k = i; k < j; k++) {
      const guint8 c = tk[k].code;
      if (c == C_LTRS) figs = 0;
      else if (c == C_FIGS) figs = 1;
      else {
        const char ch = (figs ? ITA_FG : ITA_LT)[c & 31];
        if (tl < 20) text[tl++] = ch;
        bad |= ch == '?';
        dig |= ch >= '0' && ch <= '9';
        alpha |= ch >= 'A' && ch <= 'Z';
      }
    }
    text[tl] = 0;
    if (i > 0 && j < n && tl >= 3 && tl <= 12 && !bad && dig && alpha && !deeplex_has(d->lex, text) &&
        !(d->bonus > 0 && deepmem_count(d->mem, text) >= 2)) {
      d->lex_words++;
      const int f0 = tk[i - 1].frame1 + 1, f1 = tk[j].frame0;
      guint8 g[32];
      int gn = 0;
      for (int k = i; k < j && gn < 32; k++) g[gn++] = tk[k].code;
      const double gl = ctc_nll(t->lp, f0, f1, g, gn);
      const char *cand[160];
      int nc = deeplex_near(d->lex, text, d->dist, cand, 128);
      if (d->bonus > 0) nc += deepmem_near(d->mem, text, d->dist, 2, cand + nc, 160 - nc);
      double best = INFINITY;
      guint8 bc[32];
      int bn = 0;
      for (int q = 0; q < nc; q++) {
        int dup = 0;
        for (int r = 0; r < q && !dup; r++) dup = !strcmp(cand[r], cand[q]);
        if (dup) continue;
        guint8 v[2][32];
        int vn[2];
        vn[0] = encode(cand[q], figs0, v[0], 32);
        vn[1] = -1;
        if (g[0] == C_LTRS || g[0] == C_FIGS) {
          v[1][0] = g[0];
          const int e = encode(cand[q], g[0] == C_FIGS, v[1] + 1, 31);
          vn[1] = e < 0 ? -1 : e + 1;
        }
        const double bon = d->bonus > 0 && deepmem_count(d->mem, cand[q]) >= 2 ? d->bonus : 0.0;
        for (int e = 0; e < 2; e++) {
          if (vn[e] <= 0) continue;
          const double l = ctc_nll(t->lp, f0, f1, v[e], vn[e]) - bon;
          if (l < best) { best = l; bn = vn[e]; memcpy(bc, v[e], (size_t)bn); }
        }
      }
      if (bn > 0 && gl < INFINITY && best - gl < d->tau) {
        d->lex_changed++;
        double sc = 0;
        for (int k = i; k < j; k++) sc += tk[k].score;
        sc /= (double)(j - i);
        const double a = (double)tk[i].sample, b = (double)tk[j - 1].sample;
        for (int k = 0; k < bn; k++) {
          SkimDrttyToken x = tk[i];
          const double f = bn > 1 ? (double)k / (bn - 1) : 0.0;
          x.sample = (gint64)llround(a + (b - a) * f);
          x.code = bc[k];
          x.score = (float)sc;
          g_array_append_val(out, x);
        }
        for (int k = 0; k < bn; k++) {
          if (bc[k] == C_LTRS) figs = 0;
          else if (bc[k] == C_FIGS) figs = 1;
        }
        i = j;
        continue;
      }
    }
    for (int k = i; k < j; k++) g_array_append_val(out, tk[k]);
    i = j;
  }
}

int deep_merge(DeepDec *d, int64_t start, const DeepTokens *t, double min_p, RttyChar *out, int max) {
  GArray *done = g_array_new(FALSE, FALSE, sizeof(SkimDrttyToken));
  GArray *fixed = NULL;
  if ((d->lex || d->bonus > 0) && t->lp) {
    fixed = g_array_new(FALSE, FALSE, sizeof(SkimDrttyToken));
    lex_correct(d, t, fixed);
  }
  const GArray *use = fixed ? fixed : t->tok;
  skim_drtty_merge_push(d->merge, start, t->len, (const SkimDrttyToken *)use->data, use->len, done);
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
    o->before = k->sample < d->mark;
    o->fig = (unsigned char)d->ita2.figs;
    double conf = k->score * 255.0;
    o->conf = (unsigned char)(conf < 0 ? 0 : conf > 255 ? 255 : conf);
    deepmem_feed(d->mem, c);
  }
  if (fixed) g_array_free(fixed, TRUE);
  g_array_free(done, TRUE);
  return n;
}
