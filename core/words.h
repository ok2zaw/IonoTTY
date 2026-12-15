/* words.h — word-level help for the operator on top of rtty_dec's soft
 * characters:
 *   - a repeated word (calls and serials go twice: "K5VFY K5VFY",
 *     "516 516") is read again from both copies' bits summed;
 *   - a call-like word is matched against a callsign list (MASTER.SCP) by
 *     the likelihood of its bits, not by its letters.
 * The result is a suggestion shown beside the word, never a rewrite of the
 * text itself.
 * GPL-3.0-or-later. */
#ifndef RTTY_WORDS_H
#define RTTY_WORDS_H

#include "rtty_dec.h"
#include "cty.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Scp Scp;
/* Load a MASTER.SCP-style list (one call a line, '#' comments). NULL on
 * failure. */
Scp  *scp_load(const char *path);
Scp  *scp_from_list(const char *const *calls, int n);
int   scp_count(const Scp *s);
/* the i-th call (0..scp_count−1) and its SCP_SRC_* bits */
const char *scp_at(const Scp *s, int i, int *src);
/* 0 when the call is not in the list, else where it came from (SCP_SRC_*) */
int   scp_has(const Scp *s, const char *call);
void  scp_free(Scp *s);

/* 0.10.0: one list merged from several callsign databases. Each call keeps
 * the bits of the lists it was found in. */
enum { SCP_SRC_SCP = 1,    /* MASTER.SCP (Super Check Partial)              */
       SCP_SRC_HIST = 2,   /* a call history file (N1MM format)            */
       SCP_SRC_LOTW = 4 }; /* ARRL LoTW users (lotw-user-activity.csv)     */
typedef struct ScpBuild ScpBuild;
ScpBuild *scpb_new(void);
/* Each returns the calls read, −1 when the file can't be opened. */
int   scpb_add_scp(ScpBuild *b, const char *path);
/* N1MM call history: "!!Order!!,Call,Name,…" picks the Call column (else
 * the first), '#' lines are comments, ',' or ';' between fields. */
int   scpb_add_history(ScpBuild *b, const char *path);
/* "CALL,YYYY-MM-DD,HH:MM:SS"; only uploads on or after `since`
 * ("YYYY-MM-DD", NULL = all). */
int   scpb_add_lotw(ScpBuild *b, const char *path, const char *since);
/* The merged list (b is freed); NULL when no call was added. */
Scp  *scpb_finish(ScpBuild *b);
/* calls that carry the bit src */
int   scp_count_src(const Scp *s, int src);

typedef struct Words Words;

typedef struct {
  double max_cost;    /* a suggestion may disagree with at most this much
                       * bit evidence (sum of |LLR| of the bits it flips)   */
  double margin;      /* … and must beat the next candidate by this much    */
  int    repeat;      /* combine repeated words' bits before the list match */
  int    repeat_suggest; /* also suggest a repeat's reading on its own (off:
                       * on the test sets it was right as often as wrong)  */
  int    max_diff;       /* most characters a suggestion may change (0 = any) */
  int    min_len;        /* shortest word looked up                          */
  double max_char_cost;  /* most bit evidence against any one changed char   */
  /* 0.10.0 */
  double weak_cost;      /* added to a candidate known only from LoTW         */
  double valid_margin;   /* more margin when the word read is itself a likely
                          * call by cty.dat (a real call not in the lists)   */
} WordsParams;

Words *words_new(const WordsParams *p, const Scp *scp /* may be NULL */);
void   words_free(Words *w);
/* cty.dat for the check above (may be NULL; not owned) */
void   words_set_cty(Words *w, const Cty *cty);

/* Feed one character. When it ends a word (space, CR, LF) and there is a
 * suggestion for that word, it is written to sugg (NUL-terminated, at most
 * cap-1 chars) and 1 is returned; why gets 'S' (SCP), 'R' (repeat) or 'B'
 * (both agree). */
int    words_feed(Words *w, const RttyChar *c, char *sugg, int cap, char *why);

#ifdef __cplusplus
}
#endif
#endif
