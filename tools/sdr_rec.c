/* sdr_rec.c — receive from an HPSDR SDR (TRX-DUO) without the window and
 * record both antennas to a WAV (12 kS/s stereo) for decode_wav.
 * usage: sdr_rec HOST|- HZ_A usb|lsb SECONDS OUT.wav [RETUNE_HZ at half time]
 * env SDR_VFO=B HZ_B=…: listen to VFO B there (HZ_A is then VFO A's).
 * GPL-3.0-or-later. */
#include "../win/hpsdr.h"
#include "../win/tci.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int plat_post(HWND h, UINT m, WPARAM w, LPARAM l) { (void)h; (void)m; (void)l; printf("state %d\n", (int)w); return 1; }
void OutputDebugStringA(const char *s);

static FILE *fo;
static volatile int frames;
static void audio(void *u, int v, const float *lr, int n, int rate, int re) {
  (void)rate;
  if (v != *(const int *)u) return;
  short b[2 * 256];
  for (int i = 0; i < 2 * n; i++) b[i] = (short)(lr[i] * 32000.0f);
  fwrite(b, 4, (size_t)n, fo);
  if (re) printf("retuned at %.2f s\n", frames / 12000.0);
  frames += n;
}
static void le(FILE *f, unsigned v, int n) { while (n--) { fputc((int)(v & 255), f); v >>= 8; } }
static void head(FILE *f, unsigned n) {
  fwrite("RIFF", 1, 4, f); le(f, 36 + 4 * n, 4); fwrite("WAVEfmt ", 1, 8, f);
  le(f, 16, 4); le(f, 1, 2); le(f, 2, 2); le(f, 12000, 4); le(f, 48000, 4); le(f, 4, 2); le(f, 16, 2);
  fwrite("data", 1, 4, f); le(f, 4 * n, 4);
}
int main(int c, char **v) {
  if (c < 6) { fprintf(stderr, "usage: sdr_rec HOST|- HZ usb|lsb SECONDS OUT.wav [RETUNE_HZ]\n"); return 2; }
  setvbuf(stdout, NULL, _IOLBF, 0);
  fo = fopen(v[5], "wb");
  if (!fo) { perror(v[5]); return 1; }
  head(fo, 0);
  const int lsb = !strcmp(v[3], "lsb");
  const char *vb = getenv("SDR_VFO"), *hb = getenv("HZ_B");
  const int vfo = vb && *vb == 'B';
  const long hz[2] = { atol(v[2]), hb ? atol(hb) : atol(v[2]) };
  const int ls[2] = { lsb, lsb };
  Sdr *s = sdr_start(strcmp(v[1], "-") ? v[1] : "", vfo, hz, ls, 0, NULL, 0, audio, (void *)&vfo);
  const int ms = (int)(atof(v[4]) * 1000);
  Sleep((DWORD)ms / 2);
  if (c > 6) sdr_tune(s, vfo, atol(v[6]), lsb);
  Sleep((DWORD)ms / 2);
  SdrStats q;
  sdr_stats(s, &q);
  sdr_stop(s);
  printf("ip %s state %d levels %.1f %.1f dBFS gain %.1f dB same %d shared %d led %ld packets %u lost %u, %.2f s of audio\n", q.ip, q.state,
         q.lev_db[0], q.lev_db[1], q.gain_db, q.same_input, q.shared, q.led_hz, q.packets, q.lost, frames / 12000.0);
  fseek(fo, 0, SEEK_SET);
  head(fo, (unsigned)frames);
  fclose(fo);
  char *t = tci_log_text();
  if (t) { fputs(t, stdout); free(t); }
  return q.state != SDR_RUN;
}
