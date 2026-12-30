/* rtty_dec.h — RTTY (Baudot/ITA2 FSK) channel decoder.
 *
 * Ported from IonoSpotter's src/engine/decode_rtty.c (ok1hra/ionospotter,
 * GPL-3.0-or-later): GLib and FFTW removed, baud rate, shift and capture
 * width made parameters, raw CR/LF output added for MMTTY hosts.
 *
 * Input: complex baseband (interleaved float I/Q) with the pair's nominal
 * centre at 0 Hz and the MARK tone at +shift/2 (the front end flips the
 * spectrum when mark sits below space in the audio).
 *
 * GPL-3.0-or-later.
 */
#ifndef RTTY_DEC_H
#define RTTY_DEC_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  double rate;        /* complex sample rate (S/s)                         */
  double baud;        /* 45.45, 50, 75 …                                   */
  double shift;       /* Hz, |space − mark|                                */
  double capture_hz;  /* how far from the nominal centre a pair may be
                       * acquired (AFC on ≈ 100+, off ≈ 15)                */
  int    uos;         /* unshift on space                                  */
  int    raw;         /* 1 = CR/LF passed through, no space collapsing,
                       * no over-separator (MMTTY host); 0 = skimmer style */
  int    rev;         /* start with reversed polarity elected              */
  int    tuned;       /* the operator tuned the pair: no acquisition, the
                       * pair is assumed at the nominal centre (AFC tracks
                       * it within capture_hz when afc is set)              */
  int    afc;         /* tuned mode: follow the pair's centre              */
  int    nosq;        /* print every framed character (MMTTY-like)         */
  double stop_wait;   /* bits to wait after a good stop before hunting the
                       * next start edge (0 = hunt at once; 1.5-stop
                       * senders: ~0.85)                                    */
  int    no_atc;      /* slicer on raw tone magnitudes instead of ATC      */
  int    ml;          /* slicer: per-tone likelihood ratio (amplitude and
                       * noise of each tone tracked) instead of ATC — a
                       * faded tone counts for less instead of being
                       * amplified to full scale                            */
  double sq_q;        /* tuned mode squelch: the pair's smoothed weaker-tone
                       * to floor ratio must reach this (0 = off)          */
  double sq_llr;      /* sync mode squelch on the characters themselves:
                       * the running mean |LLR| of their bits must reach
                       * this (0 = off; needs ml)                           */
  int    sync;        /* soft frame sync: each character's timing is the
                       * best fit of start, 5 data and stop bit windows,
                       * tracked from character to character (flywheel)   */
  int    sub;         /* 0/1 = one coherent window per bit; N ≥ 2 = the
                       * bit is N shorter windows whose per-window LLRs are
                       * added (non-coherent post-detection integration:
                       * holds up when flutter or multipath turn the tone's
                       * phase within a bit; needs sync)                   */
  int    bayes;       /* sync mode: each data bit's LLR is averaged over the
                       * character's timing hypotheses (±0.4 bit), weighted
                       * by how well each frames as start-5-stop, instead of
                       * read at the single best timing                     */
} RttyParams;

typedef struct RttyDec RttyDec;

/* One decoded character with its soft information. */
typedef struct {
  char          c;        /* printable ASCII, '\r' or '\n'                 */
  unsigned char code;     /* the 5-bit ITA2 code                            */
  unsigned char fig;      /* 1 = read in the figures shift                  */
  unsigned char conf;     /* 0..255: the weakest of its 7 bit decisions     */
  unsigned char before;   /* decoder C: 1 = heard before deep_mark()        */
  float         llr[5];   /* data bits, first sent first; > 0 = mark (1),
                           * in log-likelihood units (≈ ln P(1)/P(0))       */
} RttyChar;

RttyDec *rtty_new(const RttyParams *p);
void     rtty_free(RttyDec *d);
/* Feed n complex frames; decoded characters are appended to out (NUL
 * terminated, at most outsz−1). Returns the number of characters. */
int      rtty_process(RttyDec *d, const float *iq, int n, char *out, int outsz);
/* As rtty_process, with the soft information: fills up to maxout chars
 * (the over separator of skimmer mode comes as plain chars, conf 255). */
int      rtty_process_ex(RttyDec *d, const float *iq, int n, RttyChar *out, int maxout);
/* Drop bit-level state (after TX / a gap), keep acquisition. */
void     rtty_resync(RttyDec *d);
void     rtty_set_fig(RttyDec *d, int fig);

typedef struct {
  int    acquired;    /* a pair is held                                    */
  int    sq_open;     /* text is flowing                                   */
  double centre_hz;   /* tracked centre offset from nominal                */
  double snr_db;      /* weaker tone over the floor, dB                     */
  double quality;     /* valid-frame rate 0..1                             */
  int    reversed;    /* elected polarity                                  */
  int    fig;         /* shift state                                       */
} RttyStatus;
void     rtty_status(const RttyDec *d, RttyStatus *s);

#ifdef __cplusplus
}
#endif
#endif
