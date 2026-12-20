/* resample_bench.c — how much of what lies above the decoders' band folds
 * into it on the way to 11025 S/s: plain linear interpolation (TCI/WAV
 * before 1.2.x), miniaudio's linear resampler with its default 4th-order
 * low-pass (the sound card on macOS before 1.2.x), and core/resample.c.
 * usage: resample_bench [fin]   (default 48000)
 *        resample_bench -f lin|mini|new fin in.f32 out.wav
 *          (raw mono float32 at fin → 16-bit WAV at 11025, for decode_wav)
 * GPL-3.0-or-later. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MA_NO_DEVICE_IO
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MINIAUDIO_IMPLEMENTATION
#include "../third_party/miniaudio.h"
#include "../core/resample.h"

#define FOUT 11025.0

static int lin(const float *x, int n, double fin, float *y) {
  const double step = fin / FOUT;
  int o = 0;
  for (double pos = 0; pos < n - 1; pos += step) {
    const int i = (int)pos;
    const double fr = pos - i;
    y[o++] = (float)(x[i] + fr * (x[i + 1] - x[i]));
  }
  return o;
}

static int mini(const float *x, int n, double fin, float *y, int order) {
  ma_linear_resampler_config c = ma_linear_resampler_config_init(ma_format_f32, 1, (ma_uint32)fin, (ma_uint32)FOUT);
  c.lpfOrder = (ma_uint32)order;
  ma_linear_resampler r;
  ma_linear_resampler_init(&c, NULL, &r);
  ma_uint64 ni = (ma_uint64)n, no = (ma_uint64)(n / (fin / FOUT)) + 4;
  ma_linear_resampler_process_pcm_frames(&r, x, &ni, y, &no);
  ma_linear_resampler_uninit(&r, NULL);
  return (int)no;
}

static int ours(const float *x, int n, double fin, float *y) {
  Resampler *r = rs_new(fin, FOUT, 1);
  int o = rs_process(r, x, n, y);
  rs_free(r);
  return o;
}

/* power at frequency f (Hz) in y, by a Hann-windowed DFT bin, skipping the start */
static double tone_db(const float *y, int n, double f) {
  const int s = 2048, m = n - s - 16;
  double re = 0, im = 0, w = 0;
  for (int i = 0; i < m; i++) {
    const double h = 0.5 - 0.5 * cos(2 * M_PI * i / (m - 1));
    re += h * y[s + i] * cos(2 * M_PI * f * i / FOUT);
    im += h * y[s + i] * sin(2 * M_PI * f * i / FOUT);
    w += h;
  }
  return 20 * log10(2 * sqrt(re * re + im * im) / w + 1e-30);
}

static void put32(FILE *f, unsigned v) { fputc(v & 255, f); fputc(v >> 8 & 255, f); fputc(v >> 16 & 255, f); fputc(v >> 24, f); }
static int file_mode(const char *how, double fin, const char *src, const char *dst) {
  FILE *f = fopen(src, "rb");
  if (!f) { perror(src); return 1; }
  fseek(f, 0, SEEK_END);
  const int n = (int)(ftell(f) / 4);
  fseek(f, 0, SEEK_SET);
  float *x = malloc(sizeof(float) * n), *y = malloc(sizeof(float) * n);
  if (fread(x, 4, n, f) != (size_t)n) return 1;
  fclose(f);
  const int k = !strcmp(how, "lin") ? lin(x, n, fin, y) : !strcmp(how, "mini") ? mini(x, n, fin, y, 4) : ours(x, n, fin, y);
  f = fopen(dst, "wb");
  fwrite("RIFF", 1, 4, f); put32(f, 36 + 2 * k); fwrite("WAVEfmt ", 1, 8, f);
  put32(f, 16); put32(f, 1 | 1 << 16); put32(f, 11025); put32(f, 22050); put32(f, 2 | 16 << 16);
  fwrite("data", 1, 4, f); put32(f, 2 * k);
  for (int i = 0; i < k; i++) {
    double v = y[i] * 32767.0;
    short s = (short)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    fwrite(&s, 2, 1, f);
  }
  fclose(f);
  return 0;
}

int main(int argc, char **argv) {
  if (argc == 6 && !strcmp(argv[1], "-f")) return file_mode(argv[2], atof(argv[3]), argv[4], argv[5]);
  const double fin = argc > 1 ? atof(argv[1]) : 48000;
  const int n = (int)(fin * 2);
  float *x = malloc(sizeof(float) * n), *y = malloc(sizeof(float) * n);
  printf("input %.0f S/s -> 11025 S/s; a 0 dBFS tone at f lands (folded) at the RTTY tone shown\n", fin);
  printf("%-10s %-10s %10s %10s %10s %10s\n", "in (Hz)", "lands at", "linear", "mini LPF4", "mini LPF8", "new");
  const double land[] = { 2125, 2295, 1275, 1445, 1615, 1785, 500, 3000, 4000 };
  for (int fold = 1; fold <= 3; fold++)
    for (unsigned j = 0; j < sizeof land / sizeof land[0]; j++) {
      const double f = fold * FOUT + ((fold & 1) ? -land[j] : land[j]);
      if (f >= fin / 2) continue;
      for (int i = 0; i < n; i++) x[i] = (float)sin(2 * M_PI * f * i / fin);
      double r[4];
      int k;
      k = lin(x, n, fin, y);      r[0] = tone_db(y, k, land[j]);
      k = mini(x, n, fin, y, 4);  r[1] = tone_db(y, k, land[j]);
      k = mini(x, n, fin, y, 8);  r[2] = tone_db(y, k, land[j]);
      k = ours(x, n, fin, y);     r[3] = tone_db(y, k, land[j]);
      printf("%-10.0f %-10.0f %10.1f %10.1f %10.1f %10.1f\n", f, land[j], r[0], r[1], r[2], r[3]);
    }
  printf("\npass band (tone in = tone out), dB:\n");
  const double pb[] = { 300, 1000, 2125, 3000, 4000, 4200 };
  for (unsigned j = 0; j < sizeof pb / sizeof pb[0]; j++) {
    double r[4];
    int k;
    for (int i = 0; i < n; i++) x[i] = (float)sin(2 * M_PI * pb[j] * i / fin);
    k = lin(x, n, fin, y);      r[0] = tone_db(y, k, pb[j]);
    k = mini(x, n, fin, y, 4);  r[1] = tone_db(y, k, pb[j]);
    k = mini(x, n, fin, y, 8);  r[2] = tone_db(y, k, pb[j]);
    k = ours(x, n, fin, y);     r[3] = tone_db(y, k, pb[j]);
    printf("%-10.0f %-10s %10.2f %10.2f %10.2f %10.2f\n", pb[j], "", r[0], r[1], r[2], r[3]);
  }
  /* an in-band tone's interpolation images (fin ± f), folded back:
   * with linear interpolation from 12 kS/s, 2125 Hz leaves a ghost at 1150 */
  printf("\nghosts of an in-band 0 dBFS tone (its images at fin - f, fin + f, folded), dB:\n");
  const double tt[] = { 1275, 1445, 2125, 2295 };
  for (unsigned j = 0; j < sizeof tt / sizeof tt[0]; j++) {
    for (int i = 0; i < n; i++) x[i] = (float)sin(2 * M_PI * tt[j] * i / fin);
    for (int sg = -1; sg <= 1; sg += 2) {
      double g = fmod(fin + sg * tt[j], FOUT);
      if (g > FOUT / 2) g = FOUT - g;
      if (fabs(g - tt[j]) < 50 || g > 4200) continue;
      double r[4];
      int k;
      k = lin(x, n, fin, y);      r[0] = tone_db(y, k, g);
      k = mini(x, n, fin, y, 4);  r[1] = tone_db(y, k, g);
      k = mini(x, n, fin, y, 8);  r[2] = tone_db(y, k, g);
      k = ours(x, n, fin, y);     r[3] = tone_db(y, k, g);
      printf("%-10.0f %-10.0f %10.1f %10.1f %10.1f %10.1f\n", tt[j], g, r[0], r[1], r[2], r[3]);
    }
  }
  /* white noise over the whole input band: how much ends up in 1–2.5 kHz
   * compared with the ideal (only the noise that was there to begin with) */
  srand(1);
  for (int i = 0; i < n; i++) {
    double u1 = (rand() + 1.0) / (RAND_MAX + 2.0), u2 = (rand() + 1.0) / (RAND_MAX + 2.0);
    x[i] = (float)(0.1 * sqrt(-2 * log(u1)) * cos(2 * M_PI * u2));
  }
  printf("\nwhite noise 0..%.0f Hz: noise in 1000..2500 Hz vs the ideal, dB (0 = no folding)\n", fin / 2);
  const char *nm[4] = { "linear", "mini LPF4", "mini LPF8", "new" };
  for (int a = 0; a < 4; a++) {
    int k = a == 0 ? lin(x, n, fin, y) : a == 1 ? mini(x, n, fin, y, 4) : a == 2 ? mini(x, n, fin, y, 8) : ours(x, n, fin, y);
    double p = 0; int cnt = 0;
    for (double f = 1000; f <= 2500; f += 25) { double d = tone_db(y, k, f); p += pow(10, d / 10); cnt++; }
    /* white Gaussian σ=0.1 over fin/2: density σ²/(fin/2); in the output the in-band part is the same density */
    const double m = k - 2048 - 16;
    const double enbw = 1.5;                       /* Hann, bins */
    const double ideal = 0.01 / (fin / 2) * (FOUT / m) * enbw * 4 / 2;  /* |2X/W|² of a noise bin */
    printf("%-10s %+6.1f\n", nm[a], 10 * log10(p / cnt / ideal));
  }
  return 0;
}
