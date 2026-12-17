/* scope.c — see scope.h. GPL-3.0-or-later. */
#include "scope.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SPEC_DB 2.5            /* spectrum units per dB (spectrum.c) */
#define RGBc(r, g, b) ((uint32_t)(((r) << 16) | ((g) << 8) | (b)))
#define OPAQ 0xFF000000u

/* the last frames, display-smoothed by the engine */
static float  g_disp[SPEC_N / 2];
static float  g_zd[ENG_ZB_MAX];
static int    g_zd_n;
static double g_zd_f0, g_zd_df;
static float  g_floor = -1;
static double g_sc_lo, g_sc_div = 10.0, g_agc_db = 10.0;
static int    g_sc_ndiv = 6;

typedef struct { uint32_t bg, band, notch, grid, dbl, fill, trace, mark, flab, frf; } SpecPal;
static const SpecPal g_sp_classic = {
  RGBc(14, 18, 26), RGBc(42, 40, 26), RGBc(70, 28, 32), RGBc(40, 48, 62), RGBc(90, 100, 120),
  RGBc(26, 72, 112), RGBc(130, 215, 255), RGBc(240, 190, 60), RGBc(150, 160, 180), RGBc(120, 200, 150) };
static const SpecPal g_sp_gold = {
  RGBc(0x12, 0x12, 0x12), RGBc(0x3b, 0x2e, 0x10), RGBc(0x3a, 0x23, 0x1f), RGBc(0x2a, 0x2a, 0x2a), RGBc(0x7a, 0x7a, 0x7a),
  RGBc(0x3a, 0x36, 0x2c), RGBc(0xe8, 0xe4, 0xda), RGBc(0xdb, 0xa4, 0x1c), RGBc(0x9a, 0x9a, 0x9a), RGBc(0xf0, 0xc3, 0x4e) };
#define SP(c) ((c)->theme ? &g_sp_gold : &g_sp_classic)

static const double g_wf_pals[8][6][4] = {
  { { 0 } },
  { { 0.00,   0,   0,  10 }, { 0.20,  10,  20, 120 }, { 0.40,   0, 150, 220 },
    { 0.60, 240, 230,  40 }, { 0.80, 250,  70,  20 }, { 1.00, 255, 255, 255 } },
  { { 0.00,  10,  10,  10 }, { 0.20,  62,  46,  18 }, { 0.40, 140, 100,  22 },
    { 0.60, 219, 164,  28 }, { 0.80, 245, 214, 120 }, { 1.00, 255, 255, 255 } },
  { { 0.00,   0,   0,   0 }, { 0.20,  40,  40,  40 }, { 0.40,  95,  95,  95 },
    { 0.60, 155, 155, 155 }, { 0.80, 210, 210, 210 }, { 1.00, 255, 255, 255 } },
  { { 0.00,   0,   0,   4 }, { 0.20,  50,  10,  94 }, { 0.40, 136,  34, 106 },
    { 0.60, 218,  72,  52 }, { 0.80, 251, 155,   6 }, { 1.00, 252, 255, 164 } },
  { { 0.00,  14,   6,  30 }, { 0.20,  59,  50, 120 }, { 0.40,  33, 145, 140 },
    { 0.60,  94, 201,  98 }, { 0.80, 190, 223,  38 }, { 1.00, 253, 231,  37 } },
  { { 0.00,   0,   6,   2 }, { 0.20,   6,  48,  20 }, { 0.40,  20, 110,  50 },
    { 0.60,  60, 190,  90 }, { 0.80, 150, 240, 160 }, { 1.00, 240, 255, 240 } },
  { { 0.00,   0,   2,  12 }, { 0.20,   6,  24,  70 }, { 0.40,  20,  70, 150 },
    { 0.60,  60, 140, 220 }, { 0.80, 150, 210, 250 }, { 1.00, 255, 255, 255 } },
};
static const char *g_wf_pal_names[8] = {
  "As the theme", "Classic (blue)", "Gold", "Grey", "Inferno", "Viridis", "Green phosphor", "Ocean" };
const char *scope_wf_pal_name(int i) { return i >= 0 && i < 8 ? g_wf_pal_names[i] : ""; }

static uint32_t wf_color(const ScopeCfg *c, double t) {
  const int pi = c->wf_pal ? c->wf_pal : c->theme ? 2 : 1;
  const double (*st)[4] = g_wf_pals[pi];
  if (t <= 0) t = 0;
  if (t >= 1) t = 1;
  int i = 0;
  while (i < 4 && t > st[i + 1][0]) i++;
  const double f = (t - st[i][0]) / (st[i + 1][0] - st[i][0]);
  const int r = (int)(st[i][1] + f * (st[i + 1][1] - st[i][1]));
  const int g = (int)(st[i][2] + f * (st[i + 1][2] - st[i][2]));
  const int b = (int)(st[i][3] + f * (st[i + 1][3] - st[i][3]));
  return OPAQ | RGBc(r, g, b);
}

uint32_t scope_col_flab(const ScopeCfg *c) { return SP(c)->flab; }
uint32_t scope_col_frf(const ScopeCfg *c) { return SP(c)->frf; }
uint32_t scope_col_dbl(const ScopeCfg *c) { return SP(c)->dbl; }
uint32_t scope_col_mark(const ScopeCfg *c) { return SP(c)->mark; }

double scope_view_f0(const ScopeCfg *c) {
  if (!c->span) return 0.0;
  double f = 0.5 * (c->mark + c->space) - 0.5 * c->span;
  return f < 0 ? 0 : f;
}
double scope_view_bw(const ScopeCfg *c) { return c->span ? (double)c->span : SCOPE_MAXHZ; }
double scope_x2hz(const ScopeCfg *c, double x, double w) {
  const double u = c->mirrored ? 1.0 - x / w : x / w;
  return scope_view_f0(c) + u * scope_view_bw(c);
}
double scope_hz2x(const ScopeCfg *c, double f, double w) {
  const double x = (f - scope_view_f0(c)) / scope_view_bw(c) * w;
  return c->mirrored ? w - x : x;
}
int scope_grid_step(const ScopeCfg *c) { return c->span ? (c->span <= 400 ? 50 : 100) : 500; }
void scope_scale(double *db_div, int *ndiv) { *db_div = g_sc_div; *ndiv = g_sc_ndiv; }
double scope_plot_bottom(const ScopeCfg *c, double h) { return h - (c->rf_row ? 32 : 18); }

static double spec_span(void) { return g_sc_div * g_sc_ndiv * SPEC_DB; }

static double spec_at(const ScopeCfg *c, double hz) {
  if (c->span && g_zd_n > 2) {
    const double zb = (hz - g_zd_f0) / g_zd_df;
    if (zb >= 0 && zb < g_zd_n - 1) {
      const int i = (int)zb;
      const double fr = zb - i;
      return g_zd[i] * (1.0 - fr) + g_zd[i + 1] * fr;
    }
  }
  const double b = hz / (ENG_FS / SPEC_N);
  int i = (int)b;
  if (i < 1) i = 1;
  if (i >= SPEC_N / 2 - 1) i = SPEC_N / 2 - 2;
  const double fr = b - i;
  return g_disp[i] * (1.0 - fr) + g_disp[i + 1] * fr;
}

static void scale_update(const ScopeCfg *c, float peak) {
  if (!c->agc) {
    g_sc_div = 10.0; g_sc_ndiv = 6;
    g_sc_lo = (g_floor < 0 ? 0.0 : g_floor) - 8.0 * SPEC_DB;
    return;
  }
  static double fl = -1;
  const double target = (peak - (fl < 0 ? g_floor : fl)) / SPEC_DB;
  if (target > g_agc_db) g_agc_db = target;
  else g_agc_db += 0.03 * (target - g_agc_db);
  static const double divs[] = { 1, 2, 3, 5, 10, 20 };
  double d = 20;
  for (int i = 0; i < 6; i++) if (4.5 * divs[i] >= g_agc_db * 1.1) { d = divs[i]; break; }
  g_sc_div = d; g_sc_ndiv = 6;
  g_sc_lo = g_floor - d * SPEC_DB;
  fl = g_floor;
}

static void floor_update(const ScopeCfg *c) {
  const int nb = (int)(SCOPE_MAXHZ / (ENG_FS / SPEC_N));
  static float t[ENG_ZB_MAX > SPEC_N / 2 ? ENG_ZB_MAX : SPEC_N / 2];
  int n = 0;
  float peak = -1e9f;
  const double vf0 = scope_view_f0(c), vbw = scope_view_bw(c);
  if (c->span && g_zd_n > 2) {
    const double f1 = vf0 + vbw;
    for (int i = 0; i < g_zd_n; i++) {
      const double f = g_zd_f0 + i * g_zd_df;
      if (f < vf0 || f > f1 || f < 200) continue;
      t[n++] = g_zd[i];
      if (g_zd[i] > peak) peak = g_zd[i];
    }
  } else {
    int i0 = (int)(200 / (ENG_FS / SPEC_N)), i1 = nb;
    if (c->agc) {
      const int a = (int)(vf0 / (ENG_FS / SPEC_N)), b = (int)((vf0 + vbw) / (ENG_FS / SPEC_N)) + 1;
      if (a > i0) i0 = a;
      if (b < i1) i1 = b;
    }
    for (int i = i0; i < i1; i++) { t[n++] = g_disp[i]; if (g_disp[i] > peak) peak = g_disp[i]; }
  }
  if (n < 10) return;
  const int k = n / 5;
  for (int i = 0; i <= k; i++) {
    int mi = i;
    for (int j = i + 1; j < n; j++) if (t[j] < t[mi]) mi = j;
    float v = t[i]; t[i] = t[mi]; t[mi] = v;
  }
  const float f = t[k];
  g_floor = g_floor < 0 ? f : g_floor + 0.1f * (f - g_floor);
  scale_update(c, peak);
}

/* ---- waterfall: one row per frame, at the size last rendered ---- */
static uint32_t *g_wf;
static int g_wf_w, g_wf_h;
void scope_wf_clear(void) { if (g_wf) memset(g_wf, 0, (size_t)g_wf_w * g_wf_h * 4); }

static void wf_push(const ScopeCfg *c) {
  const int w = g_wf_w, h = g_wf_h;
  if (!g_wf || w <= 0 || h <= 0) return;
  static double vf0 = -1, vbw = -1;
  static int mir = -1;
  if (scope_view_f0(c) != vf0 || scope_view_bw(c) != vbw || c->mirrored != mir) {
    vf0 = scope_view_f0(c); vbw = scope_view_bw(c); mir = c->mirrored;
    scope_wf_clear();
  }
  memmove(g_wf + w, g_wf, (size_t)w * (size_t)(h - 1) * 4);
  double cs = spec_span() * 0.8;
  if (cs < 12.0 * SPEC_DB) cs = 12.0 * SPEC_DB;
  const double lo = g_floor - 3.0 * SPEC_DB;
  for (int x = 0; x < w; x++) {
    const double v = spec_at(c, scope_x2hz(c, x + 0.5, w));
    g_wf[x] = wf_color(c, (v - lo) / cs);
  }
}

/* ---- XY ---- */
#define XY_UP   8
#define XY_TAPS 16
static float  g_xyd[ENG_XY_N][3];
static int    g_xyd_new;
static float  g_xyd_gref = 1;
static float *g_xyacc;
static int    g_xyacc_w, g_xyacc_h;
static float  g_xyscale = 1e-3f, g_xygain = 0;
static float  g_xyk[XY_UP][XY_TAPS];

static void xy_kernel(void) {
  for (int p = 0; p < XY_UP; p++) {
    const double t = (double)p / XY_UP;
    double sum = 0;
    for (int j = 0; j < XY_TAPS; j++) {
      const double x = j - (XY_TAPS / 2 - 1) - t;
      const double sinc = fabs(x) < 1e-9 ? 1.0 : sin(M_PI * x) / (M_PI * x);
      const double win = 0.5 + 0.5 * cos(M_PI * x / (XY_TAPS / 2 + 1));
      g_xyk[p][j] = (float)(sinc * win);
      sum += g_xyk[p][j];
    }
    for (int j = 0; j < XY_TAPS; j++) g_xyk[p][j] = (float)(g_xyk[p][j] / sum);
  }
}

static void xy_splat(float x, float y, float wgt) {
  const int w = g_xyacc_w, h = g_xyacc_h;
  const int x0 = (int)floorf(x), y0 = (int)floorf(y);
  if (x0 < 0 || y0 < 0 || x0 + 1 >= w || y0 + 1 >= h) return;
  const float fx = x - x0, fy = y - y0;
  float *a = g_xyacc + (size_t)y0 * w + x0;
  a[0]     += wgt * (1 - fx) * (1 - fy);
  a[1]     += wgt * fx * (1 - fy);
  a[w]     += wgt * (1 - fx) * fy;
  a[w + 1] += wgt * fx * fy;
}

static void xy_accumulate(void) {
  const int w = g_xyacc_w, h = g_xyacc_h;
  static int kinit;
  static float px = -1, py = -1;
  if (!kinit) { xy_kernel(); kinit = 1; }
  if (!g_xyacc || w <= 0 || h <= 0) return;
  enum { NSHOW = 1024 };
  double e = 0;
  for (int i = ENG_XY_N - NSHOW; i < ENG_XY_N; i++) e += g_xyd[i][2] * g_xyd[i][2];
  const float pk = (float)(sqrt(2.0 * e / NSHOW) / g_xyd_gref);
  if (pk > g_xyscale) g_xyscale = pk; else g_xyscale += 0.15f * (pk - g_xyscale);
  if (g_xyscale < 1e-6f) g_xyscale = 1e-6f;
  const size_t n = (size_t)w * h;
  for (size_t i = 0; i < n; i++) g_xyacc[i] *= 0.67f;
  const float cx = w / 2.0f, cy = h / 2.0f, rad = (w < h ? w : h) / 2.0f - 6;
  const float k = rad / g_xyscale;
  const int L = XY_TAPS / 2, nnew = g_xyd_new;
  int i0 = ENG_XY_N - L - nnew;
  if (i0 < XY_TAPS / 2 - 1) i0 = XY_TAPS / 2 - 1;
  for (int i = i0; i < ENG_XY_N - L; i++) {
    const float (*s)[3] = (const float (*)[3])&g_xyd[i - (XY_TAPS / 2 - 1)];
    for (int p = 0; p < XY_UP; p++) {
      float vx = 0, vy = 0;
      for (int j = 0; j < XY_TAPS; j++) { vx += g_xyk[p][j] * s[j][0]; vy += g_xyk[p][j] * s[j][1]; }
      const float x = cx + vx * k, y = cy - vy * k;
      if (px >= 0) {
        const float dx = x - px, dy = y - py;
        const int steps = 1 + (int)(sqrtf(dx * dx + dy * dy) * 1.5f);
        const float wgt = 1.0f / XY_UP / steps;
        for (int t = 1; t <= steps; t++) xy_splat(px + dx * t / steps, py + dy * t / steps, wgt);
      }
      px = x; py = y;
    }
  }
  double s1 = 0, s2 = 0;
  for (size_t i = 0; i < n; i++) { s1 += g_xyacc[i]; s2 += (double)g_xyacc[i] * g_xyacc[i]; }
  if (s1 > 1e-9) {
    const float g = (float)(s1 / s2);
    g_xygain = g_xygain > 0 ? g_xygain + 0.3f * (g - g_xygain) : g;
  }
}

void scope_feed(const ScopeCfg *c, const EngPoll *p) {
  if (p->have_bins) memcpy(g_disp, p->bins, sizeof g_disp);
  if (!p->zoom_n) g_zd_n = 0;
  else if (p->have_zoom) {
    g_zd_n = p->zoom_n; g_zd_f0 = p->zoom_f0; g_zd_df = p->zoom_df;
    memcpy(g_zd, p->zoom, sizeof(float) * (size_t)g_zd_n);
  }
  if (c->span && g_zd_n > 2 ? p->have_zoom : p->have_bins) {
    floor_update(c);
    if (c->wf) wf_push(c);
  }
  memcpy(g_xyd, p->xy, sizeof g_xyd);
  g_xyd_new = p->xy_new;
  g_xyd_gref = p->xy_gref;
  xy_accumulate();
}

/* ---- drawing into pixels ---- */
typedef struct { uint32_t *px; int w, h; } Img;
static void fill(Img *m, int x0, int y0, int x1, int y1, uint32_t c) {
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > m->w) x1 = m->w;
  if (y1 > m->h) y1 = m->h;
  c |= OPAQ;
  for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) m->px[(size_t)y * m->w + x] = c;
}
static void vline(Img *m, int x, int y0, int y1, uint32_t c, int dotted, int width) {
  for (int k = 0; k < width; k++) {
    const int xx = x + k - width / 2;
    if (xx < 0 || xx >= m->w) continue;
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < m->h; y++)
      if (!dotted || ((y / width) & 1)) m->px[(size_t)y * m->w + xx] = c | OPAQ;
  }
}
static void hline(Img *m, int y, int x0, int x1, uint32_t c, int width) {
  for (int k = 0; k < width; k++) {
    const int yy = y + k - width / 2;
    if (yy < 0 || yy >= m->h) continue;
    for (int x = x0 < 0 ? 0 : x0; x < x1 && x < m->w; x++) m->px[(size_t)yy * m->w + x] = c | OPAQ;
  }
}
static uint32_t blend(uint32_t a, uint32_t b, float t) {   /* a·(1−t) + b·t */
  const int r = (int)(((a >> 16) & 255) * (1 - t) + ((b >> 16) & 255) * t);
  const int g = (int)(((a >> 8) & 255) * (1 - t) + ((b >> 8) & 255) * t);
  const int bl = (int)((a & 255) * (1 - t) + (b & 255) * t);
  return OPAQ | RGBc(r, g, bl);
}

/* the spectrum plot, h pixels high; s = pixels per point */
static void draw_spec(const ScopeCfg *c, Img *m, int h, double s) {
  const SpecPal *sp = SP(c);
  const int w = m->w;
  fill(m, 0, 0, w, h, sp->bg);
  const int xm = (int)scope_hz2x(c, c->mark, w), xs = (int)scope_hz2x(c, c->space, w);
  const int half = (int)(c->baud * 0.8 / scope_view_bw(c) * w) + 1;
  fill(m, xm - half, 0, xm + half + 1, h, sp->band);
  fill(m, xs - half, 0, xs + half + 1, h, sp->band);
  if (c->null_on) {
    const int xn = (int)scope_hz2x(c, c->null_hz, w), hb = (int)(c->null_bw * 0.5 / scope_view_bw(c) * w) + 1;
    fill(m, xn - hb, 0, xn + hb + 1, h, sp->notch);
  }
  const int top = (int)(4 * s), bot = (int)(scope_plot_bottom(c, h / s) * s);
  const int lw = s >= 1.5 ? 2 : 1;
  const int step = scope_grid_step(c);
  const double vf0 = scope_view_f0(c), vbw = scope_view_bw(c);
  for (int f = ((int)vf0 / step + 1) * step; f < vf0 + vbw; f += step)
    vline(m, (int)scope_hz2x(c, f, w), 0, bot, sp->grid, 0, 1);
  const double span = spec_span(), lo = g_sc_lo;
  for (int k = 1; k < g_sc_ndiv; k++) {
    const int y = bot - (int)(k * g_sc_div * SPEC_DB / span * (bot - top));
    hline(m, y, 0, w, sp->grid, 1);
  }
  /* the trace: filled below, a line on top (antialiased vertically) */
  int prev = -1;
  for (int x = 0; x < w; x++) {
    const double v = spec_at(c, scope_x2hz(c, x + 0.5, w));
    double yf = bot - (v - lo) / span * (bot - top);
    if (yf < top) yf = top;
    if (yf > bot) yf = bot;
    const int y = (int)yf;
    for (int yy = y + 1; yy < bot && yy < m->h; yy++) m->px[(size_t)yy * w + x] = sp->fill | OPAQ;
    int a = y, b = y;
    if (prev >= 0) { if (prev < a) a = prev; if (prev > b) b = prev; }
    for (int yy = a; yy <= b + lw - 1 && yy < m->h; yy++) if (yy >= 0) m->px[(size_t)yy * w + x] = sp->trace | OPAQ;
    if (y + lw < m->h) {
      const float fr = (float)(yf - y);
      uint32_t *q = &m->px[(size_t)(y + lw) * w + x];
      *q = blend(*q, sp->trace, fr);
    }
    prev = y;
  }
  vline(m, xm, 0, bot, sp->mark, 0, lw);
  vline(m, xs, 0, bot, sp->mark, 1, lw);
}

void scope_render_spec(const ScopeCfg *c, uint32_t *px, int w, int h, double s) {
  Img m = { px, w, h };
  if (w <= 0 || h <= 0) return;
  if (c->wf) {
    const int sh = (int)(SCOPE_SPEC_TOP * s), gap = (int)(2 * s);
    if (sh + gap >= h) { draw_spec(c, &m, h, s); return; }
    draw_spec(c, &m, sh, s);
    fill(&m, 0, sh, w, sh + gap, 0);
    const int wh = h - sh - gap;
    if (!g_wf || g_wf_w != w || g_wf_h != wh) {
      free(g_wf);
      g_wf = calloc((size_t)w * (size_t)wh, 4);
      g_wf_w = w; g_wf_h = wh;
    }
    if (g_wf) {
      for (int y = 0; y < wh; y++)
        for (int x = 0; x < w; x++) {
          const uint32_t v = g_wf[(size_t)y * w + x];
          px[(size_t)(sh + gap + y) * w + x] = v ? v : OPAQ;
        }
    }
    const int xm = (int)scope_hz2x(c, c->mark, w), xs = (int)scope_hz2x(c, c->space, w);
    const int tick = (int)(7 * s), tw = (int)(1.5 * s) + 1;
    fill(&m, xm - tw / 2, sh + gap, xm - tw / 2 + tw, sh + gap + tick, SP(c)->mark);
    fill(&m, xs - tw / 2, sh + gap, xs - tw / 2 + tw, sh + gap + tick, SP(c)->mark);
  } else {
    draw_spec(c, &m, h, s);
  }
}

void scope_render_xy(uint32_t *px, int w, int h) {
  Img m = { px, w, h };
  if (w <= 0 || h <= 0) return;
  if (!g_xyacc || g_xyacc_w != w || g_xyacc_h != h) {
    free(g_xyacc);
    g_xyacc = calloc((size_t)w * (size_t)h, sizeof *g_xyacc);
    g_xyacc_w = g_xyacc ? w : 0; g_xyacc_h = g_xyacc ? h : 0;
  }
  fill(&m, 0, 0, w, h, RGBc(8, 14, 12));
  const int cx = w / 2, cy = h / 2, rad = (w < h ? w : h) / 2 - 6;
  const uint32_t gc = RGBc(30, 52, 44);
  for (int i = 0; i < 720; i++) {                       /* the circle */
    const double a = i * M_PI / 360;
    const int x = cx + (int)lround(rad * cos(a)), y = cy + (int)lround(rad * sin(a));
    if (x >= 0 && x < w && y >= 0 && y < h) px[(size_t)y * w + x] = gc | OPAQ;
  }
  hline(&m, cy, 2, w - 2, gc, 1);
  vline(&m, cx, 2, h - 2, gc, 0, 1);
  if (g_xyacc && g_xygain > 0) {
    for (int i = 0; i < w * h; i++) {
      const float a = g_xyacc[i] * g_xygain;
      if (a < 1e-3f) continue;
      const float v = 1.0f - expf(-1.1f * powf(a, 1.25f));
      const float hot = v * v * v;
      const uint32_t p = px[i];
      int b = (int)(p & 255) + (int)(v * 120 + hot * 80), g = (int)((p >> 8) & 255) + (int)(v * 240),
          r = (int)((p >> 16) & 255) + (int)(v * 90 + hot * 120);
      px[i] = OPAQ | RGBc(r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b);
    }
  }
}
