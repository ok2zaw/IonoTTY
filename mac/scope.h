/* scope.h — the spectrum, waterfall and XY scope drawn into 32-bit pixel
 * buffers (0xAARRGGBB in a uint32_t, rows top-down), so a window system
 * only has to show an image and put the text labels on top. The same
 * pictures as win/main.c (draw_spec, wf_push, xy_accumulate, paint_xy).
 * GUI thread only. GPL-3.0-or-later. */
#ifndef SCOPE_H
#define SCOPE_H
#include <stdint.h>
#include "engine.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  double mark, space, baud;
  int    span;            /* 0 = 0..3 kHz */
  int    agc;             /* auto scale 0/1 */
  int    mirrored;        /* LSB: high audio on the left */
  int    wf;              /* waterfall under the spectrum */
  int    theme;           /* 0 classic (blue), 1 gold */
  int    wf_pal;          /* 0 as the theme, 1..7 */
  int    rf_row;          /* room for the RF scale under the audio one */
  int    null_on;         /* STEREO RX null band */
  double null_hz, null_bw;
} ScopeCfg;

#define SCOPE_SPEC_TOP 90       /* spectrum height above the waterfall (points) */
#define SCOPE_MAXHZ 3000.0

/* a new engine frame (call on every poll) */
void   scope_feed(const ScopeCfg *c, const EngPoll *p);
/* spectrum (+ waterfall) of w × h pixels; scale = pixels per point */
void   scope_render_spec(const ScopeCfg *c, uint32_t *px, int w, int h, double scale);
/* the XY scope, w × h pixels */
void   scope_render_xy(uint32_t *px, int w, int h);

/* coordinates (in whatever unit w is) */
double scope_view_f0(const ScopeCfg *c);
double scope_view_bw(const ScopeCfg *c);
double scope_x2hz(const ScopeCfg *c, double x, double w);
double scope_hz2x(const ScopeCfg *c, double f, double w);
int    scope_grid_step(const ScopeCfg *c);   /* Hz between labels */
/* the vertical scale: dB per division and divisions; the label of the corner */
void   scope_scale(double *db_div, int *ndiv);
/* plot bottom (points from the top of the spectrum area) */
double scope_plot_bottom(const ScopeCfg *c, double h);
/* colours (0xRRGGBB) of the labels */
uint32_t scope_col_flab(const ScopeCfg *c);
uint32_t scope_col_frf(const ScopeCfg *c);
uint32_t scope_col_dbl(const ScopeCfg *c);
uint32_t scope_col_mark(const ScopeCfg *c);
/* clear the waterfall (direction or view changed) */
void   scope_wf_clear(void);
/* the waterfall colour scales' names (index 0..7) */
const char *scope_wf_pal_name(int i);

#ifdef __cplusplus
}
#endif
#endif
