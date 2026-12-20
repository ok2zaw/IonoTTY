/* resample.h — audio to the decoders' rate with a proper anti-alias
 * filter (1.2.x): a Kaiser-windowed sinc evaluated at each output time, so
 * any input rate works (44.1/48/96/192 kS/s sound cards, TCI's 12 kS/s,
 * WAV files). Pass band flat to 0.38 * the lower rate (4.2 kHz at
 * 11025 S/s), everything that would fold below that is down >= 100 dB.
 * Before this the sound card went through miniaudio's / Windows' own
 * converter (miniaudio: linear + 4th-order Butterworth, ~17 dB against
 * 8.9 kHz folding onto 2125 Hz) and TCI/WAV through plain linear
 * interpolation (~27 dB). GPL-3.0-or-later. */
#ifndef RTTY_RESAMPLE_H
#define RTTY_RESAMPLE_H
#ifdef __cplusplus
extern "C" {
#endif
typedef struct Resampler Resampler;
/* fin, fout: rates (S/s); ch: interleaved channels (1..2). */
Resampler *rs_new(double fin, double fout, int ch);
void       rs_free(Resampler *r);
void       rs_reset(Resampler *r);
double     rs_fin(const Resampler *r);
/* Takes all n input frames; writes the output frames now due to out and
 * returns how many. out must hold rs_max_out(r, n) frames. */
int        rs_process(Resampler *r, const float *in, int n, float *out);
int        rs_max_out(const Resampler *r, int n);
/* The filter's group delay, in output samples. */
double     rs_delay(const Resampler *r);
#ifdef __cplusplus
}
#endif
#endif
