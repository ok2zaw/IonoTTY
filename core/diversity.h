/* diversity.h — STEREO RX: two coherent receivers (two antennas, one clock)
 * combined into one audio stream before the RTTY front end.
 *
 * The two real audio channels become analytic signals (Hilbert FIR); one
 * complex weight per antenna combines them, y = Re(c_L·a_L + c_R·a_R), so
 * everything downstream (decoders A/B/C, zoom, XY) is unchanged. The
 * weights follow IonoSpotter's two-antenna phasing (OK1HRA, docs/PHASING.md,
 * phase2x2.h): max SINR, w ∝ R_n⁻¹·v. Here R_s and R_n come from the RTTY
 * pair itself: at each moment the stronger tone (mark or space) is the
 * station, the other one holds only noise and interference at the very same
 * frequencies. See docs/STEREO-RX.md. GPL-3.0-or-later. */
#ifndef IONOTTY_DIVERSITY_H
#define IONOTTY_DIVERSITY_H
#ifdef __cplusplus
extern "C" {
#endif

typedef struct Div Div;

typedef enum {
  DIV_L = 0,     /* left alone                                             */
  DIV_R,         /* right alone                                            */
  DIV_SUM,       /* (L+R)/2, what the "L+R" source always did              */
  DIV_MANUAL,    /* R turned by phase and scaled by ratio against L        */
  DIV_MRC,       /* maximal-ratio combining, never a null                  */
  DIV_AUTO,      /* MRC; a null once the noise is one coherent source      */
  DIV_NULL,      /* null the signal at div_set_null()'s frequency          */
  DIV_OTHER      /* null the strongest station ON the pair (a stronger one
                    on our frequency from another direction): what is left
                    is the weaker one — Linrad's "O", the orthogonal weight */
} DivMode;

typedef struct {
  double snr_l_db, snr_r_db;   /* station over noise on each antenna (tone band) */
  double snr_out_db;           /* the same for the weight in use                */
  double gain_db;              /* snr_out − the better antenna                  */
  double coh_noise;            /* |γ|² of the noise in the pair (0..1)          */
  double coh_sig;              /* |γ|² of the station's covariance              */
  double phase_deg;            /* weight of R against L: phase …                */
  double ratio_db;             /* … and amplitude                               */
  int    ref;                  /* reference antenna: 0 L, 1 R                   */
  int    pick;                 /* in use: 0 the adaptive weight, 1 L, 2 R      */
  int    null_on;              /* AUTO: the noise taken as one source           */
  int    steered;              /* a station is held (R_s learnt)                */
  int    overload;             /* an input clipped within the last second       */
} DivStats;

Div  *div_new(double fs);
void  div_free(Div *d);
void  div_set_mode(Div *d, DivMode m);
DivMode div_mode(const Div *d);
/* The pair the decoders listen to (audio Hz) and its baud rate. */
void  div_set_tones(Div *d, double mark, double space, double baud);
/* DIV_NULL: the interferer's audio frequency and the band taken around it. */
void  div_set_null(Div *d, double f_hz, double bw_hz);
/* DIV_MANUAL: R against L. */
void  div_set_manual(Div *d, double phase_deg, double ratio_db);
/* Averaging time constant of the covariances, seconds (default 1). */
void  div_set_tc(Div *d, double tc_s);
/* n stereo frames: l[i], r[i] (or interleaved: div_process_lr). out may
 * alias l. The output is delayed by div_delay() samples. */
void  div_process(Div *d, const float *l, const float *r, float *out, int n);
void  div_process_lr(Div *d, const float *lr, float *out, int n);
int   div_delay(const Div *d);
void  div_stats(const Div *d, DivStats *s);
/* The applied coefficients (y = Re(c0·a_L + c1·a_R)), for tests. */
void  div_coef(const Div *d, double c[4]);
/* Restart the estimates (after a retune). */
void  div_reset(Div *d);

#ifdef __cplusplus
}
#endif
#endif
