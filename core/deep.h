/* deep.h — decoder C (0.6.0): e04's DeepRTTY network as IonoSpotter
 * runs it (third_party/drtty), on IonoTTY's audio. The tuned pair is
 * moved to the model's 800 Hz at 3200 S/s; windows of 12 s every hop
 * (4 s) go through the network; the overlap merger keeps one copy of
 * each character. 45.45 Bd / 170 Hz only (the model's).
 *
 * Threads: deep_push and deep_take/deep_merge on the caller's lock (cheap);
 * deep_infer (≈0.1–0.8 s a window) outside it, on any number of threads,
 * once deep_net_error() has loaded the network.
 * GPL-3.0-or-later. */
#ifndef RTTY_DEEP_H
#define RTTY_DEEP_H
#include <stdint.h>
#include "rtty_dec.h"
#include "deeplex.h"
#ifdef __cplusplus
extern "C" {
#endif
#define DEEP_RATE   3200
#define DEEP_WINDOW (12 * DEEP_RATE)

typedef struct DeepDec DeepDec;
typedef struct DeepTokens DeepTokens;

/* NULL message = the network is ready (loaded once, shared). */
const char *deep_net_error(void);
/* fs: input rate; mark/space: the tuned tones (Hz); rev: polarity flipped;
 * hop_s: seconds between windows (0.1..10). */
DeepDec *deep_new(double fs, double mark, double space, int rev, double hop_s);
/* the window (s, 4..12) and the merger's edge guard (s); before any take */
void     deep_set_window(DeepDec *d, double win_s, double guard_s);
/* A transmission starts here in the audio: characters heard before the last
 * mark come out with RttyChar.before = 1 (no mark: 0). */
void     deep_mark(DeepDec *d);
int      deep_window_len(const DeepDec *d);       /* samples               */
/* mean seconds from a character's middle to its window's end, so far */
double   deep_mean_lag(const DeepDec *d);
/* AFC (0.11.1): the pair's centre is hz above the tuned one (audio Hz,
 * + = higher); the mixer follows it from the next sample on */
void     deep_set_offset(DeepDec *d, double hz);
void     deep_free(DeepDec *d);
void     deep_push(DeepDec *d, const float *x, int n);
/* A window due? Copies it (deep_window_len floats) and its start sample. */
int      deep_take(DeepDec *d, float *win, int64_t *start, uint32_t *index);
/* The network over one window: its tokens (free with deep_tokens_free). */
DeepTokens *deep_infer(const float *win, int len, int64_t start, uint32_t index);
void     deep_tokens_free(DeepTokens *t);
/* Merge a window's tokens; the characters now final go to out. min_p:
 * tokens under this probability are dropped (0 = keep all). */
/* 1.0.0: read call-like words again with a callsign list (deeplex.h).
 * lex may be NULL (only the calls this channel copied twice, if bonus > 0).
 * tau: how much less likely (nats) a listed call may be than what was read;
 * dist: 1 or 2 characters changed; bonus: for calls copied twice here.
 * Caller's lock, as deep_merge. */
void     deep_set_lexicon(DeepDec *d, const DeepLex *lex, double tau, int dist, double bonus);
void     deep_lexicon_stats(const DeepDec *d, long *words, long *changed);
int      deep_merge(DeepDec *d, int64_t start, const DeepTokens *t, double min_p,
                    RttyChar *out, int max);
#ifdef __cplusplus
}
#endif
#endif
