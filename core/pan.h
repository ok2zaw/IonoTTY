/* pan.h — the spectrum of everything an SDR receiver delivers: a complex
 * 8192-point FFT over its 48 kHz, 5.9 Hz bins, about 12 frames a second, for
 * the band window. GPL-3.0-or-later. */
#ifndef IONOTTY_PAN_H
#define IONOTTY_PAN_H
#ifdef __cplusplus
extern "C" {
#endif
#define PAN_N   8192
#define PAN_HOP 4096
typedef struct Pan Pan;
Pan *pan_new(void);
void pan_free(Pan *p);
void pan_reset(Pan *p);
/* n frames of re1, im1, re2, im2; ants: 1 the first receiver, 2 the second,
 * 3 the mean power of both. Returns 1 when db holds a new frame: hundredths
 * of a dBFS, lowest frequency first, the tuned one in db[PAN_N / 2]. */
int  pan_push(Pan *p, const float *z, int n, int ants, short *db);
/* The RTTY pair nearest to bin b in a frame of PAN_N dB values, no further
 * than reach bins; the tones are shift bins apart. Returns the bin of its
 * middle, or b when nothing there stands out of the noise. */
double pan_snap(const float *db, double b, double shift, double reach);
#ifdef __cplusplus
}
#endif
#endif
