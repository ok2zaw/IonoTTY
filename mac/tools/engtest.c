/* engtest.c — the engine without a window: plays a WAV (fast) and prints
 * what A, B and C decoded. Checks the macOS build's receive chain.
 * GPL-3.0-or-later. */
#include "../engine.h"
#include "../scope.h"
#include "../../port/plat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int plat_post(HWND h, UINT m, WPARAM w, LPARAM l) { (void)h; (void)m; eng_tci_event((unsigned)w, (long)l); return 1; }

int main(int argc, char **argv) {
  if (argc < 2) { fprintf(stderr, "usage: engtest file.wav [mark]\n"); return 2; }
  eng_init();
  EngParams p;
  eng_get_params(&p);
  if (argc > 2) { p.mark = atof(argv[2]); p.space = p.mark + 170; }
  eng_set_params(&p);
  eng_start_wav(argv[1], getenv("ENGTEST_RT") != NULL);
  static char out[3][65536];
  int on[3] = { 0, 0, 0 }, idle = 0;
  EngPoll *ep = calloc(1, sizeof *ep);
  while (idle < 60) {
    Sleep(eng_wav_done() || getenv("ENGTEST_RT") ? 100 : 20);
    eng_poll(ep);
    int any = 0;
    for (int k = 0; k < 3; k++)
      for (int i = 0; i < ep->n[k] && on[k] < 65535; i++) { out[k][on[k]++] = ep->text[k][i].c; any = 1; }
    if (eng_wav_done() && !any) idle++;
    if (getenv("ENGTEST_PPM")) {             /* the pictures, for a look */
      static ScopeCfg sc = { 2125, 2295, 45.45, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0 };
      static uint32_t spx[900 * 360], xpx[160 * 160];
      scope_feed(&sc, ep);
      scope_render_spec(&sc, spx, 900, 360, 1.0);
      scope_render_xy(xpx, 160, 160);
      static int fr;
      if (++fr == 150 || (eng_wav_done() && idle == 1)) {
        FILE *f = fopen(getenv("ENGTEST_PPM"), "wb");
        fprintf(f, "P6 900 520 255\n");
        for (int y = 0; y < 520; y++)
          for (int x = 0; x < 900; x++) {
            uint32_t v = y < 360 ? spx[y * 900 + x] : (x < 160 && y < 520 ? xpx[(y - 360) * 160 + x] : 0);
            fputc((v >> 16) & 255, f); fputc((v >> 8) & 255, f); fputc(v & 255, f);
          }
        fclose(f);
      }
    }
  }
  for (int k = 0; k < 3; k++) printf("--- %c (%d)\n%.*s\n", 'A' + k, on[k], on[k], out[k]);
  printf("deep_state %d, err '%s'\n", ep->deep_state, eng_error());
  eng_shutdown();
  return 0;
}
