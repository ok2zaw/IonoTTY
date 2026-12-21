/* decode_wav.c — run the IonoTTY decoder over a WAV file (offline, as fast
 * as the CPU allows). usage: decode_wav file.wav [mark] [space] [baud] [afc]
 * Text goes to stdout. 16-bit PCM, mono or stereo (left used).
 * STEREO RX: IONOTTY_DIV=L|R|SUM|MRC|AUTO|OTHER|NULL:<Hz>[:<bw>]|MAN:<deg>:<dB>
 * combines a stereo file's two antennas first (core/diversity.c);
 * IONOTTY_DIV_TC=<s>, IONOTTY_DIV_STATS=1 (stats to stderr).
 * GPL-3.0-or-later. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/front.h"
#include "../core/lowcut.h"
#include "../core/rtty_dec.h"
#include "../core/words.h"
#ifdef IONOTTY_DEEP
#include "../core/deep.h"
#endif

#include <math.h>

#ifdef IONOTTY_DIV
#include "../core/diversity.h"
static Div *g_div;
#endif

/* n frames of 16-bit PCM → mono floats: the left channel, or STEREO RX */
static void to_mono1(const short *in, size_t n, int ch, float *x) {
#ifdef IONOTTY_DIV
  if (g_div && ch == 2) {
    static float l[4096], r[4096];
    for (size_t i = 0; i < n; i++) { l[i] = in[2 * i] / 32768.0f; r[i] = in[2 * i + 1] / 32768.0f; }
    div_process(g_div, l, r, x, (int)n);
    return;
  }
#endif
  for (size_t i = 0; i < n; i++) x[i] = in[i * ch] / 32768.0f;
}
/* … then the input's low cut, IONOTTY_LOWCUT=<Hz> (ionotty.exe: 300) */
static LowCut g_lowcut;
static void to_mono(const short *in, size_t n, int ch, float *x) {
  to_mono1(in, n, ch, x);
  lowcut_run(&g_lowcut, x, (int)n);
}

#ifdef IONOTTY_DIV
static void div_from_env(double rate, double mark, double space, double baud) {
  const char *m = getenv("IONOTTY_DIV");
  if (!m || !*m) return;
  g_div = div_new(rate);
  div_set_tones(g_div, mark, space, baud);
  if (getenv("IONOTTY_DIV_TC")) div_set_tc(g_div, atof(getenv("IONOTTY_DIV_TC")));
  DivMode md = DIV_AUTO;
  if (!strcmp(m, "L")) md = DIV_L;
  else if (!strcmp(m, "R")) md = DIV_R;
  else if (!strcmp(m, "SUM")) md = DIV_SUM;
  else if (!strcmp(m, "MRC")) md = DIV_MRC;
  else if (!strcmp(m, "AUTO")) md = DIV_AUTO;
  else if (!strcmp(m, "OTHER")) md = DIV_OTHER;
  else if (!strncmp(m, "NULL:", 5)) {
    md = DIV_NULL;
    const char *b = strchr(m + 5, ':');
    div_set_null(g_div, atof(m + 5), b ? atof(b + 1) : 100.0);
  } else if (!strncmp(m, "MAN:", 4)) {
    md = DIV_MANUAL;
    const char *b = strchr(m + 4, ':');
    div_set_manual(g_div, atof(m + 4), b ? atof(b + 1) : 0.0);
  } else { fprintf(stderr, "IONOTTY_DIV: unknown mode %s\n", m); exit(2); }
  div_set_mode(g_div, md);
}

static void div_report(void) {
  if (!g_div || !getenv("IONOTTY_DIV_STATS")) return;
  DivStats st;
  div_stats(g_div, &st);
  fprintf(stderr, "div: L %.1f R %.1f out %.1f dB (gain %+.1f), coh %.2f, null %d, pick %d, ref %d, w %.0f deg %+.1f dB\n",
          st.snr_l_db, st.snr_r_db, st.snr_out_db, st.gain_db, st.coh_noise, st.null_on, st.pick, st.ref,
          st.phase_deg, st.ratio_db);
}
#endif

int main(int argc, char **argv) {
  if (argc < 2) { fprintf(stderr, "usage: decode_wav file.wav [mark] [space] [baud] [afc 0/1]\n"); return 2; }
  double mark = argc > 2 ? atof(argv[2]) : 2125, space = argc > 3 ? atof(argv[3]) : 2295;
  double baud = argc > 4 ? atof(argv[4]) : 45.45;
  int afc = argc > 5 ? atoi(argv[5]) : 1;
  FILE *f = fopen(argv[1], "rb");
  if (!f) { perror(argv[1]); return 1; }
  unsigned char h[12];
  if (fread(h, 1, 12, f) != 12 || memcmp(h, "RIFF", 4)) { fprintf(stderr, "not WAV\n"); return 1; }
  int ch = 1, rate = 0, bits = 0;
  for (;;) {
    unsigned char c[8];
    if (fread(c, 1, 8, f) != 8) { fprintf(stderr, "no data\n"); return 1; }
    long len = c[4] | (c[5] << 8) | (c[6] << 16) | ((long)c[7] << 24);
    if (!memcmp(c, "fmt ", 4)) {
      unsigned char b[64];
      if (fread(b, 1, len < 64 ? len : 64, f) == 0) return 1;
      if (len > 64) fseek(f, len - 64, SEEK_CUR);
      ch = b[2] | (b[3] << 8);
      rate = b[4] | (b[5] << 8) | (b[6] << 16) | (b[7] << 24);
      bits = b[14] | (b[15] << 8);
    } else if (!memcmp(c, "data", 4)) break;
    else fseek(f, len + (len & 1), SEEK_CUR);
  }
  if (bits != 16) { fprintf(stderr, "16-bit PCM only\n"); return 1; }
#ifdef IONOTTY_DIV
  div_from_env(rate, mark, space, baud);
#endif
  const double cap = afc ? 60.0 : 20.0;
  Front *fr = front_new(rate, mark, space, front_min_rate(fabs(space - mark), cap));
  if (getenv("IONOTTY_LOWCUT")) lowcut_set(&g_lowcut, rate, lowcut_for(atof(getenv("IONOTTY_LOWCUT")), mark, space, cap));
  RttyParams p = { front_out_rate(fr), baud, fabs(space - mark), cap, 1, 1, 0, 0, 0, 0, 0.0, 0 };
  /* experiment switches: IONOTTY_OPTS="tuned,afc,nosq,wait,noatc" */
  /* default = what ionotty.exe 0.3 does; IONOTTY_OPTS="" = the 0.1 decoder */
  const char *o = getenv("IONOTTY_OPTS");
  /* IONOTTY_DEC=B: ionotty.exe's second window (ATC slicer, Bayes timing) */
  const int dec_b = getenv("IONOTTY_DEC") && (getenv("IONOTTY_DEC")[0] | 32) == 'b';
  if (!o) o = dec_b ? (afc ? "tuned,afc,sync,bayes,sl=2,sq=2.5" : "tuned,sync,bayes,sl=2,sq=2.5")
                    : (afc ? "tuned,afc,sync,ml,sl=5,sq=2.5" : "tuned,sync,ml,sl=5,sq=2.5");
  if (o) {
    p.tuned = strstr(o, "tuned") != NULL;
    p.afc = strstr(o, "afc") != NULL;
    p.nosq = strstr(o, "nosq") != NULL;
    { const char *w = strstr(o, "wait"); p.stop_wait = w ? (w[4] == '=' ? atof(w + 5) : 0.85) : 0.0; }
    p.no_atc = strstr(o, "noatc") != NULL;
    p.sync = strstr(o, "sync") != NULL;
    p.ml = strstr(o, "ml") != NULL;
    { const char *q = strstr(o, "sq="); if (q) { p.sq_q = atof(q + 3); p.nosq = 1; } }
    p.bayes = strstr(o, "bayes") != NULL;
    { const char *q = strstr(o, "sub="); if (q) p.sub = atoi(q + 4); }
    { const char *q = strstr(o, "sl="); if (q) { p.sq_llr = atof(q + 3); p.nosq = 1; } }
  }
  RttyDec *d = rtty_new(&p);
  /* IONOTTY_SCP=file: callsign list; IONOTTY_TEXT=raw|annot|apply */
  /* 0.10.0: IONOTTY_HIST=N1MM call history, IONOTTY_LOTW=csv (+ IONOTTY_LOTW_SINCE),
   * merged with IONOTTY_SCP; IONOTTY_CTY=cty.dat */
  Scp *scp = NULL;
  if (getenv("IONOTTY_SCP") || getenv("IONOTTY_HIST") || getenv("IONOTTY_LOTW")) {
    ScpBuild *sb = scpb_new();
    if (getenv("IONOTTY_SCP")) scpb_add_scp(sb, getenv("IONOTTY_SCP"));
    if (getenv("IONOTTY_HIST")) scpb_add_history(sb, getenv("IONOTTY_HIST"));
    if (getenv("IONOTTY_LOTW")) scpb_add_lotw(sb, getenv("IONOTTY_LOTW"), getenv("IONOTTY_LOTW_SINCE"));
    scp = scpb_finish(sb);
  }
  Cty *cty = getenv("IONOTTY_CTY") ? cty_load(getenv("IONOTTY_CTY")) : NULL;
  const char *tm = getenv("IONOTTY_TEXT") ? getenv("IONOTTY_TEXT") : "raw";
  WordsParams wp = { 8.0, 6.0, 1, 0, 1, 4, 6.0, 2.0, 2.0 };
  if (dec_b) { wp.max_cost = 4.0; wp.margin = 3.0; wp.max_char_cost = 3.0; wp.weak_cost = 1.0; wp.valid_margin = 1.0; }
  if (getenv("IONOTTY_WWEAK")) wp.weak_cost = atof(getenv("IONOTTY_WWEAK"));
  if (getenv("IONOTTY_WVALID")) wp.valid_margin = atof(getenv("IONOTTY_WVALID"));
  if (getenv("IONOTTY_WDIFF")) wp.max_diff = atoi(getenv("IONOTTY_WDIFF"));
  if (getenv("IONOTTY_WCHAR")) wp.max_char_cost = atof(getenv("IONOTTY_WCHAR"));
  if (getenv("IONOTTY_WCOST")) wp.max_cost = atof(getenv("IONOTTY_WCOST"));
  if (getenv("IONOTTY_WMARGIN")) wp.margin = atof(getenv("IONOTTY_WMARGIN"));
  if (getenv("IONOTTY_WREPEAT")) wp.repeat = atoi(getenv("IONOTTY_WREPEAT"));
  Words *w = words_new(&wp, scp);
  words_set_cty(w, cty);
#ifdef IONOTTY_DEEP
  /* IONOTTY_DEC=C: decoder C (DeepRTTY); IONOTTY_DEEP_HOP s, IONOTTY_DEEP_MINP */
  if (getenv("IONOTTY_DEC") && (getenv("IONOTTY_DEC")[0] | 32) == 'c') {
    if (deep_net_error()) { fprintf(stderr, "DeepRTTY: %s\n", deep_net_error()); return 1; }
    const double hop = getenv("IONOTTY_DEEP_HOP") ? atof(getenv("IONOTTY_DEEP_HOP")) : 4.0;
    const double minp = getenv("IONOTTY_DEEP_MINP") ? atof(getenv("IONOTTY_DEEP_MINP")) : 0.0;
    DeepDec *dd = deep_new(rate, mark, space, getenv("IONOTTY_DEEP_REV") != NULL, hop);
    /* 0.13.0: IONOTTY_DEEP_LEX=1 reads calls with the list (IONOTTY_SCP …);
     * IONOTTY_DEEP_TAU (4), IONOTTY_DEEP_DIST (2), IONOTTY_DEEP_BONUS (2) */
    DeepLex *lex = NULL;
    if (getenv("IONOTTY_DEEP_LEX") && atoi(getenv("IONOTTY_DEEP_LEX"))) {
      lex = deeplex_new(scp);
      deep_set_lexicon(dd, lex, getenv("IONOTTY_DEEP_TAU") ? atof(getenv("IONOTTY_DEEP_TAU")) : 4.0,
                       getenv("IONOTTY_DEEP_DIST") ? atoi(getenv("IONOTTY_DEEP_DIST")) : 2,
                       getenv("IONOTTY_DEEP_BONUS") ? atof(getenv("IONOTTY_DEEP_BONUS")) : 2.0);
    }
    if (getenv("IONOTTY_DEEP_WIN") || getenv("IONOTTY_DEEP_GUARD"))
      deep_set_window(dd, getenv("IONOTTY_DEEP_WIN") ? atof(getenv("IONOTTY_DEEP_WIN")) : 12.0,
                      getenv("IONOTTY_DEEP_GUARD") ? atof(getenv("IONOTTY_DEEP_GUARD")) : 0.5);
    static float win[DEEP_WINDOW];
    short sb[4096 * 2];
    float xb[4096];
    RttyChar oc[4096];
    static float xiq[8192 * 2];
    static RttyChar xrc[2048];
    long ndone = 0;
    size_t m;
    int tail = (int)(hop + 1.0) * rate;          /* silence after the file: the last window */
    for (;;) {
      m = fread(sb, 2 * ch, 4096, f);
      if (m > 0) to_mono(sb, m, ch, xb);
      else if (tail > 0) { m = 4096; memset(xb, 0, sizeof xb); tail -= 4096; }
      else break;
      deep_push(dd, xb, (int)m);
      if (afc && !getenv("IONOTTY_DEEP_NOAFC")) {
        /* as ionotty.exe: C's mixer follows decoder A's AFC centre */
        int k = front_process(fr, xb, (int)m, xiq, 8192);
        rtty_process_ex(d, xiq, k, xrc, 2048);
        RttyStatus rs;
        rtty_status(d, &rs);
        deep_set_offset(dd, rs.centre_hz * (mark > space ? 1.0 : -1.0));
        if (getenv("IONOTTY_AFC_LOG")) fprintf(stderr, "%.3f %.2f\n", (double)ndone / rate, rs.centre_hz);
      }
      ndone += (long)m;
      int64_t st; uint32_t ix;
      while (deep_take(dd, win, &st, &ix)) {
        DeepTokens *t = deep_infer(win, deep_window_len(dd), st, ix);
        if (!t) continue;
        int nc = deep_merge(dd, st, t, minp, oc, 4096);
        deep_tokens_free(t);
        if (getenv("IONOTTY_DEEP_CHUNKS")) fprintf(stderr, "w%u @%.2fs +%d '%.*s'\n", ix, st / 3200.0, nc, 0, "");
        if (getenv("IONOTTY_DEEP_CHUNKS")) { fputc('[', stderr); for (int i = 0; i < nc; i++) fputc(oc[i].c == '\r' || oc[i].c == '\n' ? '|' : oc[i].c, stderr); fputs("]\n", stderr); }
        for (int i = 0; i < nc; i++) putchar(oc[i].c);
      }
    }
    putchar('\n');
    if (getenv("IONOTTY_DEEP_LAG")) fprintf(stderr, "lag %.2f\n", deep_mean_lag(dd));
#ifdef IONOTTY_DIV
    div_report();
#endif
    if (getenv("IONOTTY_DEEP_LEXSTAT")) {
      long lw, lc;
      deep_lexicon_stats(dd, &lw, &lc);
      fprintf(stderr, "lex %d calls, words %ld, changed %ld\n", deeplex_count(lex), lw, lc);
    }
    deep_free(dd);
    deeplex_free(lex);
    return 0;
  }
#endif
  short in[4096 * 2];
  float x[4096], iq[8192];
  RttyChar rc[2048];
  static char text[1 << 20];
  int tlen = 0, wstart = 0;
  size_t n;
  const int blk = getenv("IONOTTY_AFC_LOG") ? 256 : 4096;
  long nin = 0;
  while ((n = fread(in, 2 * ch, blk, f)) > 0) {
    nin += (long)n;
    to_mono(in, n, ch, x);
    int k = front_process(fr, x, (int)n, iq, 4096);
    int nc = rtty_process_ex(d, iq, k, rc, 2048);
    if (getenv("IONOTTY_AFC_LOG")) { RttyStatus rs; rtty_status(d, &rs); fprintf(stderr, "%.3f %.2f\n", (double)nin / rate, rs.centre_hz); }
    for (int i = 0; i < nc && tlen < (int)sizeof text - 64; i++) {
      char sg[32], why;
      int has = words_feed(w, &rc[i], sg, sizeof sg, &why);
      if (has && !strcmp(tm, "apply")) {
        tlen = wstart;
        tlen += snprintf(text + tlen, 32, "%s", sg);
      } else if (has && !strcmp(tm, "annot")) {
        tlen += snprintf(text + tlen, 40, " (%s)", sg);
      }
      text[tlen++] = rc[i].c;
      if (rc[i].c == ' ' || rc[i].c == '\r' || rc[i].c == '\n') wstart = tlen;
    }
  }
  fwrite(text, 1, tlen, stdout);
  putchar('\n');
#ifdef IONOTTY_DIV
  div_report();
#endif
  return 0;
}
