/* test_tx.c — IonoTTY's transmitter against its own receiver, and the
 * shift rules against TinyFSK's documented examples. GPL-3.0-or-later. */
#include "../core/front.h"
#include "../core/rtty_dec.h"
#include "../core/tx.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;

/* the Baudot stream of a text, written as <L>/<F> for shifts */
static void codes(int usos, const char *txt, char *out) {
  static const char LT[33] = "\0E\nA SIU\rDRJNFCKTZLWHYPQOBG\0MXV";
  static const char FG[33] = "\0003\n- \a87\r$4',!:(5\")2#6019?&\0./;";
  RttyTx *t = rtx_new(usos);
  rtx_begin(t);
  for (const char *s = txt; *s; s++) rtx_put(t, *s);
  int asc, c, fig = 0;
  *out = 0;
  while ((c = rtx_next_code(t, 1, &asc)) >= 0) {
    char b[8];
    if (c == 0x1F) { strcat(out, "<L>"); fig = 0; continue; }
    if (c == 0x1B) { strcat(out, "<F>"); fig = 1; continue; }
    b[0] = fig ? FG[c] : LT[c]; b[1] = 0;
    strcat(out, b);
    if (usos == TX_USOS_ON && c == 0x04) fig = 0;   /* the receiver's USOS */
  }
  rtx_free(t);
}

static void check_codes(int usos, const char *txt, const char *want) {
  char got[512];
  codes(usos, txt, got);
  const int ok = !strcmp(got, want);
  if (!ok) fails++;
  printf("%-6s usos %d  %-22s %s\n", ok ? "PASS" : "FAIL", usos, txt, got);
}

/* AFSK at rate, plus noise, through the receiver; returns the copy */
static void loop(double rate, double baud, double snr_db, const char *txt, char *copy, int cap,
                 char *echo, int *necho) {
  AfskParams ap = { rate, 2125, 2295, baud, 1.5, 0.15, 0.05, 0.5 };
  Afsk *a = afsk_new(&ap);
  RttyTx *t = rtx_new(TX_USOS_MMTTY);
  rtx_begin(t);
  for (const char *s = txt; *s; s++) rtx_put(t, *s);
  afsk_start(a);
  Front *f = front_new(rate, 2125, 2295, front_min_rate(170, 60));
  RttyParams p = { front_out_rate(f), baud, 170, 60, 1, 1, 0 };
  p.tuned = 1; p.afc = 1; p.sync = 1; p.ml = 1; p.sq_llr = 5.0; p.sq_q = 2.5;
  RttyDec *d = rtty_new(&p);
  float x[512], iq[2048];
  char out[512];
  /* noise power in 3 kHz relative to the signal's (amp² / 2) */
  const double sig = 0.5 * 0.5 * 0.5, nvar = sig / pow(10, snr_db / 10) * (rate / 2) / 3000.0;
  unsigned seed = 1;
  copy[0] = 0;
  *necho = 0;
  int active = 1, tailn = 0;
  while (active || tailn < 40) {
    active = afsk_render(a, t, 1, x, 512, echo, necho, 1000);
    if (!active) tailn++;
    for (int i = 0; i < 512; i++) {
      double u1, u2;
      seed = seed * 1103515245u + 12345u; u1 = ((seed >> 8) + 1.0) / 16777217.0;
      seed = seed * 1103515245u + 12345u; u2 = ((seed >> 8) + 1.0) / 16777217.0;
      x[i] += (float)(sqrt(-2 * log(u1)) * cos(2 * M_PI * u2) * sqrt(nvar));
    }
    int k = front_process(f, x, 512, iq, 1024);
    if (rtty_process(d, iq, k, out, sizeof out) > 0 && (int)(strlen(copy) + strlen(out)) < cap) strcat(copy, out);
  }
  echo[*necho] = 0;
  rtty_free(d); front_free(f); rtx_free(t); afsk_free(a);
}

static void check_loop(const char *name, double rate, double baud, double snr) {
  const char *T = "CQ TEST OK2ZAW OK2ZAW K\r\nK0SM 599 05 NY NY\r\nTU 5NN 1234 OK2ZAW/P ?.,-\r\n"
                  "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG 0123456789\r\n";
  char copy[4096], echo[1024], a[4096], b[4096];
  int ne;
  loop(rate, baud, snr, T, copy, sizeof copy, echo, &ne);
  /* compare without CR/LF/space runs; the receiver needs a moment to lock */
  int q = 0;
  for (const char *s = T; *s; s++) if (*s != '\r' && *s != '\n') a[q++] = *s;
  a[q] = 0;
  q = 0;
  for (const char *s = copy; *s; s++) if (*s != '\r' && *s != '\n') b[q++] = *s;
  b[q] = 0;
  const char *want = a + 24;           /* from the second line on */
  const int ok = strstr(b, want) != NULL && ne == (int)strlen(T);
  if (!ok) fails++;
  printf("%-6s %-26s echo %d/%d  copy: %.70s\n", ok ? "PASS" : "FAIL", name, ne, (int)strlen(T), b);
}

int main(void) {
  /* TinyFSK's own examples (firmware comments) */
  check_codes(TX_USOS_OFF,   "K0SM 599 05 NY NY", "<L>K<F>0<L>SM <F>599 05 <L>NY NY");
  check_codes(TX_USOS_ON,    "K0SM 599 05 NY NY", "<L>K<F>0<L>SM <F>599 <F>05 NY NY");
  check_codes(TX_USOS_MMTTY, "K0SM 599 05 NY NY", "<L>K<F>0<L>SM <F>599 <F>05 <L>NY NY");
  check_codes(TX_USOS_MMTTY, "cq de ok2zaw", "<L>CQ DE OK<F>2<L>ZAW");
  check_codes(TX_USOS_MMTTY, "A~B{C}", "<L>ABC");
  check_loop("11025 S/s, 45.45 Bd, clean", 11025, 45.45, 40);
  check_loop("12000 S/s (TCI), 45.45 Bd", 12000, 45.45, 20);
  check_loop("48000 S/s (TCI), 45.45 Bd", 48000, 45.45, 20);
  check_loop("11025 S/s, 75 Bd", 11025, 75, 30);
  check_loop("11025 S/s, 45.45 Bd, 0 dB", 11025, 45.45, 0);
  /* abort: fades out within 10 ms */
  {
    AfskParams ap = { 12000, 2125, 2295, 45.45, 1.5, 0.1, 0.05, 0.5 };
    Afsk *a = afsk_new(&ap);
    RttyTx *t = rtx_new(TX_USOS_MMTTY);
    rtx_put(t, 'X');
    afsk_start(a);
    float x[1200];
    afsk_render(a, t, 0, x, 1200, NULL, NULL, 0);
    afsk_abort(a);
    int act = afsk_render(a, t, 0, x, 120, NULL, NULL, 0);
    const int ok = !act;
    if (!ok) fails++;
    printf("%-6s abort fades out in 10 ms\n", ok ? "PASS" : "FAIL");
    afsk_free(a); rtx_free(t);
  }
  /* abort: the quiet tail still runs, silent and in full */
  {
    AfskParams ap = { 12000, 2125, 2295, 45.45, 1.5, 0.033, 0, 0.5, 0, 0.5 };
    Afsk *a = afsk_new(&ap);
    RttyTx *t = rtx_new(TX_USOS_MMTTY);
    float x[120];
    int n = 0, loud = 0;
    rtx_put(t, 'X');
    afsk_start(a);
    for (int i = 0; i < 10; i++) afsk_render(a, t, 0, x, 120, NULL, NULL, 0);
    rtx_clear(t);
    afsk_abort(a);
    while (n < 200 && afsk_render(a, t, 1, x, 120, NULL, NULL, 0)) {
      for (int i = 0; i < 120; i++) if (n > 0 && x[i] != 0) loud = 1;
      n++;
    }
    const int ok = n >= 50 && n <= 51 && !loud;
    if (!ok) fails++;
    printf("%-6s abort keeps the quiet tail (%d ms)\n", ok ? "PASS" : "FAIL", n * 10);
    afsk_free(a); rtx_free(t);
  }
  /* a new text while the quiet tail runs goes out, wherever it comes */
  {
    int ok = 1;
    for (int at = 0; at < 60; at++) {
      AfskParams ap = { 12000, 2125, 2295, 45.45, 1.5, 0.033, 0, 0.5, 0.1, 0.5 };
      Afsk *a = afsk_new(&ap);
      RttyTx *t = rtx_new(TX_USOS_MMTTY);
      float x[120];
      char e[8];
      int ne = 0, on = 1;
      rtx_put(t, 'X');
      afsk_start(a);
      while (on && !ne) on = afsk_render(a, t, 1, x, 120, e, &ne, 8);
      for (int i = 0; i < at && on; i++) on = afsk_render(a, t, 1, x, 120, e, &ne, 8);
      if (on) {                       /* tail not over yet: TX again */
        rtx_put(t, 'Y');
        for (int i = 0; i < 100 && ne < 2; i++) afsk_render(a, t, 0, x, 120, e, &ne, 8);
        ok &= ne == 2 && e[1] == 'Y';
        while (on) on = afsk_render(a, t, 1, x, 120, e, &ne, 8);
      } else ok &= at > 45;
      afsk_free(a); rtx_free(t);
    }
    if (!ok) fails++;
    printf("%-6s text during the quiet tail goes out\n", ok ? "PASS" : "FAIL");
  }
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
