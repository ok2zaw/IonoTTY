/* deeplex.h — decoder C reads calls with the help of a callsign list
 * (0.14.0). In each window, a word that looks like a call but is in
 * neither the list nor the calls this channel already copied twice is
 * compared with the calls one or two characters away from it: the
 * network's own probabilities (CTC) over the stretch of the window where
 * the word was read decide. A candidate replaces the word when it is
 * almost as likely as what was read (within tau nats); a call copied twice
 * on this channel gets a bonus. The network's evidence must allow the
 * change: a clear reading is never overridden by the list.
 *
 * Measured on whole-band contest recordings (20m/80m, 70 channels):
 * +5..13 % correct call copies, −17..−36 % wrong ones.
 * GPL-3.0-or-later. */
#ifndef RTTY_DEEPLEX_H
#define RTTY_DEEPLEX_H

#include "words.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct DeepLex DeepLex;

/* The calls of scp that come from MASTER.SCP or a call history (LoTW-only
 * calls are too many to guess from). NULL when there are none. */
DeepLex *deeplex_new(const Scp *scp);
void     deeplex_free(DeepLex *x);
int      deeplex_count(const DeepLex *x);
int      deeplex_has(const DeepLex *x, const char *call);
/* Calls at edit distance 1..dist from w (dist 2: what one or two deletions
 * from w and one from the call bring together). Writes up to max call
 * pointers; returns how many. */
int      deeplex_near(const DeepLex *x, const char *w, int dist, const char **out, int max);

/* Calls this channel copied, and how often (a small table, oldest out). */
typedef struct DeepMem DeepMem;
DeepMem *deepmem_new(void);
void     deepmem_free(DeepMem *m);
void     deepmem_clear(DeepMem *m);
/* one character of the channel's text */
void     deepmem_feed(DeepMem *m, char c);
int      deepmem_count(const DeepMem *m, const char *call);
/* the calls copied at least min times, at edit distance 1..dist from w */
int      deepmem_near(const DeepMem *m, const char *w, int dist, int min, const char **out, int max);

/* 1 if w has the shape of a call (as tools score it): a prefix, a digit,
 * a suffix of 1–4 letters, an optional /portable. */
int      deeplex_call_shape(const char *w);
int      deeplex_lev(const char *a, const char *b);

#ifdef __cplusplus
}
#endif
#endif
