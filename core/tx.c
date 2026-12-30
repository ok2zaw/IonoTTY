/* tx.c — see tx.h. GPL-3.0-or-later. */
#include "tx.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define LTRS 0x1F
#define FIGS 0x1B
#define SPACE_CODE 0x04
#define QMAX 4096

static const char LT[32] = {
  0,   'E', '\n', 'A', ' ', 'S', 'I', 'U',
  '\r','D', 'R',  'J', 'N', 'F', 'C', 'K',
  'T', 'Z', 'L',  'W', 'H', 'Y', 'P', 'Q',
  'O', 'B', 'G',  0,   'M', 'X', 'V', 0,
};
static const char FG[32] = {
  0,   '3', '\n', '-', ' ', '\a','8', '7',
  '\r','$', '4',  '\'', ',', '!', ':', '(',
  '5', '"', ')',  '2', '#', '6', '0', '1',
  '9', '?', '&',  0,   '.', '/', ';', 0,
};

/* code of c, and whether it needs LTRS (1), FIGS (2) or either (0) */
static int code_of(int c, int *need) {
  if (c >= 'a' && c <= 'z') c -= 32;
  if (c <= 0 || c > 127) return -1;
  for (int i = 0; i < 32; i++) if (LT[i] == c) {
    *need = (c >= 'A' && c <= 'Z') ? 1 : 0;
    return i;
  }
  for (int i = 0; i < 32; i++) if (FG[i] == c) { *need = 2; return i; }
  return -1;
}

int rtx_sendable(int c) { int n; return code_of(c, &n) >= 0; }

struct RttyTx {
  int usos;
  unsigned char q[QMAX];
  int head, tail;
  int rep;            /* 1: the character at tail has been reported        */
  int shift;          /* 0 unknown, LTRS, FIGS                              */
  int last;           /* code last keyed                                    */
};

RttyTx *rtx_new(int usos) {
  RttyTx *t = calloc(1, sizeof *t);
  if (t) { t->usos = usos; t->last = LTRS; }
  return t;
}
void rtx_free(RttyTx *t) { free(t); }

int rtx_put(RttyTx *t, int c) {
  if (!rtx_sendable(c)) return 0;
  const int nx = (t->head + 1) % QMAX;
  if (nx == t->tail) return 0;
  t->q[t->head] = (unsigned char)c;
  t->head = nx;
  return 1;
}
void rtx_clear(RttyTx *t) { t->tail = t->head; t->rep = 0; }
int rtx_report(RttyTx *t, char *out) {
  if (t->rep || t->head == t->tail) return 0;
  *out = (char)t->q[t->tail];
  t->rep = 1;
  return 1;
}
int  rtx_count(const RttyTx *t) { return (t->head - t->tail + QMAX) % QMAX; }
void rtx_begin(RttyTx *t) { t->shift = 0; t->last = LTRS; }

int rtx_next_code(RttyTx *t, int end, int *ascii) {
  *ascii = 0;
  int code;
  if (t->head == t->tail) {
    if (end) return -1;
    code = t->shift ? t->shift : LTRS;          /* idle: diddle             */
  } else {
    int need;
    const int c = t->q[t->tail];
    const int k = code_of(c, &need);
    if (need == 1 && t->shift != LTRS) code = LTRS;
    else if (need == 2 && t->shift != FIGS) code = FIGS;
    else if (need == 2 && t->usos == TX_USOS_MMTTY && t->last == SPACE_CODE) code = FIGS;
    else {
      code = k;
      *ascii = c >= 'a' && c <= 'z' ? c - 32 : c;
      t->tail = (t->tail + 1) % QMAX;
      t->rep = 0;
    }
  }
  /* the shift state after this code */
  if (code == LTRS || (t->usos == TX_USOS_ON && code == SPACE_CODE)) t->shift = LTRS;
  else if (code == FIGS) t->shift = FIGS;
  t->last = code;
  return code;
}

/* ---- AFSK ------------------------------------------------------------------- */

enum { A_IDLE = 0, A_LEAD, A_CHAR, A_TAIL, A_FADE, A_QLEAD, A_QTAIL };

struct Afsk {
  AfskParams p;
  int    state;
  double t;           /* samples into the current state / symbol          */
  double bit;         /* samples per bit                                  */
  int    code, ascii; /* character on air                                 */
  double phase;
  double f1, f2;      /* frequency smoothing (two one-pole stages)        */
  double kf;
  double env, kenv;   /* envelope 0..1, its ramp per sample               */
  int    aborted;     /* only the fade and the quiet tail are left        */
  char   st[64];      /* for afsk_reported()                              */
  int    nst;
};

Afsk *afsk_new(const AfskParams *p) {
  Afsk *a = calloc(1, sizeof *a);
  if (!a) return NULL;
  a->p = *p;
  if (a->p.stop_bits <= 0) a->p.stop_bits = 1.5;
  if (a->p.amp <= 0) a->p.amp = 0.5;
  a->bit = a->p.rate / (a->p.baud > 0 ? a->p.baud : 45.45);
  /* keying edges ~1/8 bit: the spectrum stays near 2 × the shift */
  a->kf = 1.0 - exp(-1.0 / (a->bit / 16.0));
  a->kenv = 1.0 / (0.005 * a->p.rate);
  a->f1 = a->f2 = a->p.mark;
  return a;
}
void afsk_free(Afsk *a) { free(a); }

void afsk_start(Afsk *a) {
  a->nst = 0;
  a->state = a->p.quiet_lead_s > 0 ? A_QLEAD : A_LEAD;
  a->aborted = 0;
  a->phase = 0;
  a->t = 0;
  a->env = 0;
  a->f1 = a->f2 = a->p.mark;
}
void afsk_abort(Afsk *a) {
  if (a->state == A_IDLE) return;
  a->aborted = 1;
  if (a->state == A_QLEAD) a->state = A_IDLE;     /* no tone yet: no tail     */
  else if (a->state != A_QTAIL) a->state = A_FADE;
}
int  afsk_active(const Afsk *a) { return a->state != A_IDLE; }

/* mark (1) or space (0) at sample t of a character */
static int char_level(const Afsk *a, double t) {
  const int k = (int)(t / a->bit);
  if (k == 0) return 0;                         /* start bit                */
  if (k <= 5) return (a->code >> (k - 1)) & 1;  /* data, LSB first          */
  return 1;                                     /* stop                     */
}

static void report(Afsk *a, RttyTx *t) {
  char c;
  if (rtx_report(t, &c) && a->nst < (int)sizeof a->st) a->st[a->nst++] = c;
}
int afsk_reported(Afsk *a, RttyTx *t, char *out, int cap) {
  report(a, t);
  const int n = a->nst < cap ? a->nst : cap;
  for (int i = 0; i < n; i++) out[i] = a->st[i];
  for (int i = n; i < a->nst; i++) a->st[i - n] = a->st[i];
  a->nst -= n;
  return n;
}
int afsk_render(Afsk *a, RttyTx *t, int end, float *out, int n,
                char *echo, int *necho, int echocap) {
  for (int i = 0; i < n; i++) {
    int mark = 1;
    /* TX was asked for again while the tail ran: PTT is still on, go on */
    if (!end && !a->aborted && (a->state == A_TAIL || a->state == A_FADE || a->state == A_QTAIL)) {
      a->state = A_LEAD;
      a->t = 0;
    }
    switch (a->state) {
    case A_IDLE:
      out[i] = 0.0f;
      continue;
    case A_QLEAD:                                 /* PTT on, no tone yet    */
      out[i] = 0.0f;
      if (++a->t >= a->p.quiet_lead_s * a->p.rate) { a->state = A_LEAD; a->t = 0; }
      continue;
    case A_QTAIL:                                 /* tone ended, PTT still on */
      out[i] = 0.0f;
      if (++a->t >= a->p.quiet_tail_s * a->p.rate) a->state = A_IDLE;
      continue;
    case A_LEAD:
      if (a->t >= a->p.lead_s * a->p.rate) {
        report(a, t);
        a->code = rtx_next_code(t, end, &a->ascii);
        if (a->code < 0) { a->state = A_TAIL; a->t = 0; break; }
        a->state = A_CHAR;
        a->t = 0;
        mark = char_level(a, 0);
      }
      break;
    case A_CHAR:
      if (a->t >= (6.0 + a->p.stop_bits) * a->bit) {
        if (a->ascii && echo && *necho < echocap) echo[(*necho)++] = (char)a->ascii;
        a->t -= (6.0 + a->p.stop_bits) * a->bit;
        report(a, t);
        a->code = rtx_next_code(t, end, &a->ascii);
        if (a->code < 0) { a->state = A_TAIL; a->t = 0; break; }
      }
      mark = char_level(a, a->t);
      break;
    case A_TAIL:
      if (a->t >= a->p.tail_s * a->p.rate) a->state = A_FADE;
      break;
    case A_FADE:
      break;
    }
    const double target = mark ? a->p.mark : a->p.space;
    a->f1 += a->kf * (target - a->f1);
    a->f2 += a->kf * (a->f1 - a->f2);
    a->phase += 2.0 * M_PI * a->f2 / a->p.rate;
    if (a->phase > 2.0 * M_PI) a->phase -= 2.0 * M_PI;
    if (a->state == A_FADE) {
      a->env -= a->kenv;
      if (a->env <= 0) {
        a->env = 0;
        a->state = a->p.quiet_tail_s > 0 ? A_QTAIL : A_IDLE;
        a->t = 0;
      }
    } else if (a->env < 1.0) {
      a->env += a->kenv;
      if (a->env > 1.0) a->env = 1.0;
    }
    out[i] = (float)(a->p.amp * a->env * sin(a->phase));
    a->t += 1.0;
  }
  return a->state != A_IDLE;
}
