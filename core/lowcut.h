/* lowcut.h — the input's low cut (1.2.x): a 10th-order inverse
 * Chebyshev high-pass (300 Hz: -60 dB up to 231 Hz) in front of the decoders, the spectrum and the XY scope. Hum,
 * rumble and DC steps under the voice band are hard to hear but show as a
 * wide, strong signal near 0-200 Hz. GPL-3.0-or-later. */
#ifndef RTTY_LOWCUT_H
#define RTTY_LOWCUT_H
#ifdef __cplusplus
extern "C" {
#endif
#define LOW_CUT_HZ 300           /* the default corner                    */
#define LOWCUT_NS  5
typedef struct {
  double fs, fc;                                  /* fc 0: off, passes through */
  double b0[LOWCUT_NS], b1[LOWCUT_NS], a1[LOWCUT_NS], a2[LOWCUT_NS];   /* b2 = b0 */
  double z1[LOWCUT_NS], z2[LOWCUT_NS];
} LowCut;
/* The corner (-3 dB) to use for a wanted one: lowered when a low tone of
 * the pair would get near it (the tone, AFC's reach and the keying stay
 * within 0.2 dB); 0 = off. */
double lowcut_for(double want, double mark, double space, double capture_hz);
/* Sets the corner; the filter's state stays when nothing changed. */
void lowcut_set(LowCut *l, double fs, double fc);
void lowcut_run(LowCut *l, float *x, int n);      /* in place */
#ifdef __cplusplus
}
#endif
#endif
