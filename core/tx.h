/* tx.h — RTTY transmit: text → ITA2 (Baudot) with shifts, and an AFSK
 * modulator for it.
 *
 * The shift rules follow TinyFSK (K0SM, as in ok2zaw/EasyFSK-TinyFSK), so
 * that AFSK from IonoTTY and FSK from an EasyFSK box read the same on the
 * other end: LTRS/FIGS sent when needed, an "MMTTY-compatible" USOS mode
 * that repeats FIGS after a space, idle (diddle) on the current shift when
 * the text runs out, 1.5 stop bits.
 *
 * GPL-3.0-or-later.
 */
#ifndef TX_H
#define TX_H

#ifdef __cplusplus
extern "C" {
#endif

enum { TX_USOS_OFF = 0, TX_USOS_ON = 1, TX_USOS_MMTTY = 2 };

/* ---- text → Baudot ------------------------------------------------------ */

typedef struct RttyTx RttyTx;

RttyTx *rtx_new(int usos);
void    rtx_free(RttyTx *t);
/* 1 = c can be sent (letters either case, digits, ITA2 punctuation, space,
 * CR, LF); anything else is dropped by rtx_put. */
int     rtx_sendable(int c);
/* Queue one ASCII character. Returns 1 if queued, 0 if dropped (not ITA2,
 * or the queue is full). */
int     rtx_put(RttyTx *t, int c);
void    rtx_clear(RttyTx *t);          /* drop the queued text            */
/* The echo for a logger that sends its next character on the echo of the
 * last one: each character once, when it is the next to be keyed (at once
 * into an empty queue), so about one character ahead of the air. Call it
 * before every rtx_next_code and after rtx_put. Returns how many (0 or 1). */
int     rtx_report(RttyTx *t, char *out);
int     rtx_count(const RttyTx *t);     /* queued characters not started   */
/* Start of a transmission: the shift state is unknown again. */
void    rtx_begin(RttyTx *t);
/* The next 5-bit code to key. *ascii = the text character it carries (0
 * for a shift or an idle code). When the queue is empty: -1 if end is set,
 * else an idle code (the current shift, LTRS at first). */
int     rtx_next_code(RttyTx *t, int end, int *ascii);

/* ---- AFSK ------------------------------------------------------------------- */

typedef struct {
  double rate;        /* output samples per second                         */
  double mark, space; /* Hz                                                 */
  double baud;        /* 45.45 …                                            */
  double stop_bits;   /* 1.5                                                */
  double lead_s;      /* mark before the first start bit                   */
  double tail_s;      /* mark after the last stop bit                      */
  double amp;         /* peak amplitude, 0..1                               */
  /* silence (no tone) with PTT on: before the lead and after the tail, so
   * the radio is keyed and settled before any RF and the tone ends before
   * PTT drops. 0 = none. */
  double quiet_lead_s;
  double quiet_tail_s;
} AfskParams;

typedef struct Afsk Afsk;

Afsk *afsk_new(const AfskParams *p);
void  afsk_free(Afsk *a);
/* Begin a transmission (lead, then text from t). */
void  afsk_start(Afsk *a);
/* Render n samples. end = finish once t is empty (else idle on). Text
 * characters whose stop bit has gone out are appended to echo (up to
 * echocap, *necho counts them). Returns 1 while transmitting, 0 once the
 * tail (and the quiet tail) has gone out (the rest of out is silence). */
int   afsk_render(Afsk *a, RttyTx *t, int end, float *out, int n,
                  char *echo, int *necho, int echocap);
/* Stop at once (abort): a 5 ms fade, then silence (no quiet tail). */
void  afsk_abort(Afsk *a);
int   afsk_active(const Afsk *a);
/* The characters of t due for the echo (rtx_report) since the last call (at
 * most cap; at most 64 are kept). Returns how many. */
int   afsk_reported(Afsk *a, RttyTx *t, char *out, int cap);

#ifdef __cplusplus
}
#endif
#endif
