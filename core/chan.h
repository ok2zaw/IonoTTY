/* chan.h — one whole RTTY channel, for text beside the main decoders: real
 * audio in, characters out. Low cut, front end and one decoder of its own,
 * no globals, so any number of them can run side by side (today the SDR's
 * other VFO; made so that the stations of a whole band can follow).
 * GPL-3.0-or-later. */
#ifndef RTTY_CHAN_H
#define RTTY_CHAN_H
#include "rtty_dec.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct Chan Chan;
/* p as for rtty_new; its rate is filled in here. low_cut: Hz, as lowcut_for. */
Chan *chan_new(const RttyParams *p, double fs, double mark, double space, double low_cut);
void  chan_free(Chan *c);
/* n samples, changed in place; at most max characters are written. */
int   chan_process(Chan *c, float *x, int n, RttyChar *out, int max);
void  chan_resync(Chan *c);                    /* after a gap */
void  chan_status(const Chan *c, RttyStatus *s);
#ifdef __cplusplus
}
#endif
#endif
