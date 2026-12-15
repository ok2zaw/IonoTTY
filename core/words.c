/* words.c — see words.h. GPL-3.0-or-later. */
#include "words.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WMAX  16               /* longest word handled                    */
#define HIST  10               /* words looked back for a repeat          */

static const char LT[32] = {
  0,   'E', '\n', 'A', ' ', 'S', 'I', 'U', '\r','D', 'R', 'J', 'N', 'F', 'C', 'K',
  'T', 'Z', 'L',  'W', 'H', 'Y', 'P', 'Q', 'O', 'B', 'G', 0,   'M', 'X', 'V', 0,
};
static const char FG[32] = {
  0,   '3', '\n', '-', ' ', 0,   '8', '7', '\r','$', '4', '\'', ',', '!', ':', '(',
  '5', '"', ')',  '2', '#', '6', '0', '1', '9', '?', '&', 0,   '.', '/', ';', 0,
};

/* char → ITA2 code (letters first), −1 if none */
static int code_of(char c) {
  for (int i = 1; i < 32; i++) if (LT[i] == c) return i;
  for (int i = 1; i < 32; i++) if (FG[i] == c) return i;
  return -1;
}

/* --- callsign list ---------------------------------------------------------- */

typedef struct { char s[WMAX]; unsigned char src; } Call;

struct Scp {
  Call *v;
  int   n;
  int   start[WMAX + 1], end[WMAX + 1];   /* by length, v sorted by (len, s) */
};

static int cmp_call(const void *a, const void *b) {
  const Call *x = a, *y = b;
  const size_t lx = strlen(x->s), ly = strlen(y->s);
  if (lx != ly) return lx < ly ? -1 : 1;
  return strcmp(x->s, y->s);
}

static Scp *scp_build(Call *v, int n) {
  Scp *s = calloc(1, sizeof *s);
  if (!s) { free(v); return NULL; }
  qsort(v, n, sizeof *v, cmp_call);
  /* drop duplicates, keeping every list's bit */
  int k = 0;
  for (int i = 0; i < n; i++)
    if (!k || strcmp(v[k - 1].s, v[i].s)) v[k++] = v[i];
    else v[k - 1].src |= v[i].src;
  s->v = v;
  s->n = k;
  for (int l = 0; l <= WMAX; l++) { s->start[l] = 0; s->end[l] = 0; }
  for (int i = 0; i < k; i++) {
    const int l = (int)strlen(v[i].s);
    if (!s->end[l]) s->start[l] = i;
    s->end[l] = i + 1;
  }
  return s;
}

static int norm_call(const char *in, char *out) {
  int n = 0;
  for (; *in && n < WMAX - 1; in++) {
    const char c = (char)toupper((unsigned char)*in);
    if (isalnum((unsigned char)c) || c == '/') out[n++] = c;
    else if (c == '#' || c == '\r' || c == '\n' || c == ' ' || c == '\t' || c == ',') break;
    else return 0;
  }
  out[n] = 0;
  return n >= 3;
}

/* --- merged list ------------------------------------------------------------ */

struct ScpBuild { Call *v; int n, cap; };

ScpBuild *scpb_new(void) { return calloc(1, sizeof(ScpBuild)); }

static int scpb_put(ScpBuild *b, const char *field, int src) {
  Call c;
  if (!norm_call(field, c.s)) return 0;
  c.src = (unsigned char)src;
  if (b->n == b->cap) {
    const int nc = b->cap ? b->cap * 2 : 65536;
    Call *nv = realloc(b->v, sizeof *nv * nc);
    if (!nv) return 0;
    b->v = nv;
    b->cap = nc;
  }
  b->v[b->n++] = c;
  return 1;
}

int scpb_add_scp(ScpBuild *b, const char *path) {
  FILE *f = b ? fopen(path, "r") : NULL;
  if (!f) return -1;
  char line[256];
  int n = 0;
  while (fgets(line, sizeof line, f))
    if (line[0] != '#') n += scpb_put(b, line, SCP_SRC_SCP);
  fclose(f);
  return n;
}

/* the field'th field of a ',' or ';' separated line, trimmed */
static void field_of(const char *line, int field, char *out, int cap) {
  const char *p = line;
  for (int i = 0; i < field && p; i++) {
    p += strcspn(p, ",;\r\n");
    p = (*p == ',' || *p == ';') ? p + 1 : NULL;
  }
  out[0] = 0;
  if (!p) return;
  while (*p == ' ' || *p == '\t') p++;
  int n = (int)strcspn(p, ",;\r\n");
  while (n > 0 && (p[n - 1] == ' ' || p[n - 1] == '\t')) n--;
  if (n > cap - 1) n = cap - 1;
  memcpy(out, p, (size_t)n);
  out[n] = 0;
}

static int ieq(const char *a, const char *b) {
  for (; *a && *b; a++, b++) if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return 0;
  return *a == *b;
}

int scpb_add_history(ScpBuild *b, const char *path) {
  FILE *f = b ? fopen(path, "r") : NULL;
  if (!f) return -1;
  char line[1024], fld[64];
  int n = 0, col = 0;
  while (fgets(line, sizeof line, f)) {
    if (line[0] == '#') continue;
    if (line[0] == '!' && line[1] == '!') {
      field_of(line, 0, fld, sizeof fld);
      if (ieq(fld, "!!Order!!"))
        for (int i = 1; i < 64; i++) {
          field_of(line, i, fld, sizeof fld);
          if (ieq(fld, "Call")) { col = i - 1; break; }
        }
      continue;
    }
    field_of(line, col, fld, sizeof fld);
    n += scpb_put(b, fld, SCP_SRC_HIST);
  }
  fclose(f);
  return n;
}

int scpb_add_lotw(ScpBuild *b, const char *path, const char *since) {
  FILE *f = b ? fopen(path, "r") : NULL;
  if (!f) return -1;
  char line[256], call[64], date[32];
  int n = 0;
  while (fgets(line, sizeof line, f)) {
    field_of(line, 0, call, sizeof call);
    if (since && *since) {
      field_of(line, 1, date, sizeof date);
      if (strcmp(date, since) < 0) continue;
    }
    n += scpb_put(b, call, SCP_SRC_LOTW);
  }
  fclose(f);
  return n;
}

Scp *scpb_finish(ScpBuild *b) {
  if (!b) return NULL;
  Call *v = b->v;
  const int n = b->n;
  free(b);
  if (!v || !n) { free(v); return NULL; }
  return scp_build(v, n);
}

int scp_count_src(const Scp *s, int src) {
  int k = 0;
  for (int i = 0; s && i < s->n; i++) k += (s->v[i].src & src) != 0;
  return k;
}

Scp *scp_load(const char *path) {
  ScpBuild *b = scpb_new();
  if (scpb_add_scp(b, path) <= 0) { free(b ? b->v : NULL); free(b); return NULL; }
  return scpb_finish(b);
}

Scp *scp_from_list(const char *const *calls, int n) {
  Call *v = malloc(sizeof *v * (n ? n : 1));
  int k = 0;
  for (int i = 0; v && i < n; i++)
    if (norm_call(calls[i], v[k].s)) v[k++].src = SCP_SRC_SCP;
  return scp_build(v, k);
}

int scp_count(const Scp *s) { return s ? s->n : 0; }

const char *scp_at(const Scp *s, int i, int *src) {
  if (!s || i < 0 || i >= s->n) return NULL;
  if (src) *src = s->v[i].src ? s->v[i].src : SCP_SRC_SCP;
  return s->v[i].s;
}

int scp_has(const Scp *s, const char *call) {
  if (!s) return 0;
  const int l = (int)strlen(call);
  if (l > WMAX - 1) return 0;
  int lo = s->start[l], hi = s->end[l] - 1;
  while (lo <= hi) {
    const int m = (lo + hi) / 2;
    const int c = strcmp(s->v[m].s, call);
    if (!c) return s->v[m].src ? s->v[m].src : SCP_SRC_SCP;
    if (c < 0) lo = m + 1; else hi = m - 1;
  }
  return 0;
}

void scp_free(Scp *s) {
  if (!s) return;
  free(s->v);
  free(s);
}

/* --- words -------------------------------------------------------------------- */

typedef struct { RttyChar ch[WMAX]; int n; } Word;

struct Words {
  WordsParams p;
  const Scp  *scp;
  const Cty  *cty;
  Word        cur;
  Word        hist[HIST];
  int         nhist, hpos;
};

Words *words_new(const WordsParams *p, const Scp *scp) {
  Words *w = calloc(1, sizeof *w);
  if (!w) return NULL;
  w->p = *p;
  w->scp = scp;
  return w;
}

void words_free(Words *w) { free(w); }

void words_set_cty(Words *w, const Cty *cty) { if (w) w->cty = cty; }

static void word_text(const RttyChar *ch, int n, char *out) {
  for (int i = 0; i < n; i++) out[i] = ch[i].c;
  out[n] = 0;
}

static int callish(const char *s) {
  int d = 0, a = 0, n = 0;
  for (; *s; s++, n++) {
    if (isdigit((unsigned char)*s)) d++;
    else if (isupper((unsigned char)*s)) a++;
    else if (*s != '/') return 0;
  }
  return n >= 3 && d && a;
}

/* Bit evidence against reading the word as `cand` (same length). */
static double cost_of(const float (*llr)[5], int n, const char *cand) {
  double c = 0.0;
  for (int i = 0; i < n; i++) {
    const int code = code_of(cand[i]);
    if (code < 0) return 1e30;
    for (int k = 0; k < 5; k++) {
      const int bit = (code >> k) & 1;
      const double l = llr[i][k];
      if ((bit && l < 0) || (!bit && l > 0)) c += fabs(l);
    }
  }
  return c;
}

int words_feed(Words *w, const RttyChar *c, char *sugg, int cap, char *why) {
  if (c->c != ' ' && c->c != '\r' && c->c != '\n') {
    if (w->cur.n < WMAX - 1) w->cur.ch[w->cur.n++] = *c;
    else w->cur.n = WMAX;                   /* too long: not a word for us */
    return 0;
  }
  Word cur = w->cur;
  w->cur.n = 0;
  if (cur.n <= 0 || cur.n >= WMAX) return 0;

  char text[WMAX], comb[WMAX];
  word_text(cur.ch, cur.n, text);
  float llr[WMAX][5];
  for (int i = 0; i < cur.n; i++) for (int k = 0; k < 5; k++) llr[i][k] = cur.ch[i].llr[k];
  strcpy(comb, text);
  int combined = 0;

  /* a repeat: the same length, at most half its characters different */
  if (w->p.repeat && cur.n >= 3) {
    for (int b = 0; b < w->nhist && b < 5 && !combined; b++) {
      const Word *h = &w->hist[(w->hpos - 1 - b + HIST) % HIST];
      if (h->n != cur.n) continue;
      int diff = 0, digits = 1;
      for (int i = 0; i < cur.n; i++) {
        diff += h->ch[i].c != cur.ch[i].c;
        if (!isdigit((unsigned char)cur.ch[i].c)) digits = 0;
      }
      /* a number repeats right after itself ("516 516"); a call may come
       * back a few words later ("K5VFY 599 516 516 K5VFY") */
      if (digits && b > 0) continue;
      if (diff > (digits ? 1 : cur.n / 2)) continue;
      /* never "599" with a serial, or a word with itself unchanged */
      char ht[WMAX];
      word_text(h->ch, h->n, ht);
      if (!strcmp(ht, "599") != !strcmp(text, "599")) continue;
      combined = 1;
      for (int i = 0; i < cur.n; i++) {
        int code = 0;
        for (int k = 0; k < 5; k++) {
          llr[i][k] += h->ch[i].llr[k];
          if (llr[i][k] > 0) code |= 1 << k;
        }
        const int fig = cur.ch[i].conf >= h->ch[i].conf ? cur.ch[i].fig : h->ch[i].fig;
        const char ch = fig ? FG[code] : LT[code];
        /* only where this copy was unsure, and only to a call character */
        int weak = 1;
        for (int k = 0; k < 5; k++)
          if (((code >> k) & 1) != ((cur.ch[i].code >> k) & 1) && fabs(cur.ch[i].llr[k]) >= 3.0) weak = 0;
        comb[i] = (ch && weak && (isalnum((unsigned char)ch) || ch == '/')) ? ch : text[i];
      }
    }
  }
  w->hist[w->hpos] = cur;
  w->hpos = (w->hpos + 1) % HIST;
  if (w->nhist < HIST) w->nhist++;

  /* the callsign list, on the (combined) bits */
  char best[WMAX] = "";
  /* a word received twice the same is taken as sent: no suggestion */
  int seen = 0;
  for (int b = 0; b < w->nhist - 1; b++) {
    const Word *h = &w->hist[(w->hpos - 2 - b + 2 * HIST) % HIST];
    char ht[WMAX];
    if (h->n != cur.n) continue;
    word_text(h->ch, h->n, ht);
    if (!strcmp(ht, text)) { seen = 1; break; }
  }
  if (w->scp && cur.n < WMAX && cur.n >= w->p.min_len && !seen &&
      (callish(text) || callish(comb)) && !scp_has(w->scp, text)) {
    double b1 = 1e30, b2 = 1e30;
    const Scp *s = w->scp;
    for (int i = s->start[cur.n]; i < s->end[cur.n]; i++) {
      double cst = cost_of((const float (*)[5])llr, cur.n, s->v[i].s);
      /* LoTW alone: many calls never heard in a contest, so a weaker hint */
      if (s->v[i].src == SCP_SRC_LOTW) cst += w->p.weak_cost;
      if (cst < b1) { b2 = b1; b1 = cst; strcpy(best, s->v[i].s); }
      else if (cst < b2) b2 = cst;
    }
    if (getenv("IONOTTY_WDEBUG") && best[0]) {
      int nd = 0; double mx = 0;
      for (int i = 0; i < cur.n; i++) if (best[i] != text[i]) {
        nd++; const double cc = cost_of((const float (*)[5])&llr[i], 1, &best[i]); if (cc > mx) mx = cc; }
      fprintf(stderr, "WD %s %s %.1f %.1f %d %.1f\n", text, best, b1, b2, nd, mx);
    }
    if (best[0]) {   /* only a small, weakly-received change */
      int nd = 0;
      for (int i = 0; i < cur.n; i++) if (best[i] != text[i]) {
        nd++;
        if (w->p.max_char_cost > 0 &&
            cost_of((const float (*)[5])&llr[i], 1, &best[i]) > w->p.max_char_cost) best[0] = 0;
      }
      if (w->p.max_diff > 0 && nd > w->p.max_diff) best[0] = 0;
    }
    /* the word read may be a real call missing from the lists: then it
     * takes more to change it */
    double margin = w->p.margin;
    if (w->cty && cty_plausible(w->cty, text)) margin += w->p.valid_margin;
    if (!(best[0] && b1 <= w->p.max_cost && b2 - b1 >= margin)) best[0] = 0;
  }

  const char *out = NULL;
  char tag = 0;
  if (best[0] && strcmp(best, text)) { out = best; tag = combined && !strcmp(best, comb) ? 'B' : 'S'; }
  else if (w->p.repeat_suggest && combined && strcmp(comb, text) && (!w->scp || !callish(comb) || scp_has(w->scp, comb) || !best[0])) {
    out = comb;
    tag = 'R';
  }
  if (!out) return 0;
  snprintf(sugg, cap, "%s", out);
  if (why) *why = tag;
  return 1;
}
