/* iqrx.h — an SDR's I/Q to the audio the decoders read: two coherent
 * receivers (two antennas) through the same single-sideband filter, 48 kS/s
 * complex in, 12 kS/s real out, left = receiver 1, right = receiver 2.
 * Pass band 0.34..4.06 kHz of audio (-6 dB at 200 and 4200 Hz), the other
 * sideband and everything that would fold >= 85 dB down. One gain for both
 * channels, so their phase and amplitude relation (Stereo RX) is untouched.
 * GPL-3.0-or-later. */
#ifndef IONOTTY_IQRX_H
#define IONOTTY_IQRX_H
#ifdef __cplusplus
extern "C" {
#endif
#define IQ_FIN  48000
#define IQ_FOUT 12000
#define IQ_LAG  32            /* output samples the levelling looks ahead */
typedef struct IqRx IqRx;
IqRx  *iq_new(void);
void   iq_free(IqRx *q);
void   iq_reset(IqRx *q);
/* 0: audio f = RF - dial (USB); 1: audio f = dial - RF (LSB) */
void   iq_set_lsb(IqRx *q, int lsb);
/* Automatic level on (default) or a fixed gain in dB. */
void   iq_set_gain(IqRx *q, int automatic, double db);
double iq_gain_db(const IqRx *q);
/* n frames of re1, im1, re2, im2; writes stereo frames in blocks of IQ_LAG (at
 * most n / 4 + IQ_LAG), returns how many. */
int    iq_process(IqRx *q, const float *in, int n, float *lr);
#ifdef __cplusplus
}
#endif
#endif
