/* deeplex.c — see deeplex.h. GPL-3.0-or-later. */
#include "deeplex.h"

#include <stdlib.h>
#include <string.h>

#define LMAX 16                /* longest call kept (with the NUL)        */

typedef struct { char k[LMAX]; int call; } Key;

struct DeepLex {
  char (*call)[LMAX];
  int   n;
  Key  *key;                   /* each call and its one-deletions, sorted */
  int   nk;
};

static int cmp_key(const void *a, const void *b) {
  return strcmp(((const Key *)a)->k, ((const Key *)b)->k);
}

static int cmp_str(const void *a, const void *b) {
  return strcmp((const char *)a, (const char *)b);
}

DeepLex *deeplex_new(const Scp *scp) {
  const int n = scp_count(scp);
  if (n <= 0) return NULL;
  DeepLex *x = calloc(1, sizeof *x);
  if (!x) return NULL;
  x->call = malloc(sizeof *x->call * (size_t)n);
  if (!x->call) { free(x); return NULL; }
  for (int i = 0; i < n; i++) {
    int src = 0;
    const char *c = scp_at(scp, i, &src);
    if (!c || !(src & (SCP_SRC_SCP | SCP_SRC_HIST))) continue;
    const size_t l = strlen(c);
    if (l < 3 || l >= LMAX) continue;
    memcpy(x->call[x->n++], c, l + 1);
  }
  if (!x->n) { deeplex_free(x); return NULL; }
  qsort(x->call, (size_t)x->n, LMAX, cmp_str);         /* for deeplex_has */
  size_t cap = 0;
  for (int i = 0; i < x->n; i++) cap += strlen(x->call[i]) + 1;
  x->key = malloc(sizeof *x->key * cap);
  if (!x->key) { deeplex_free(x); return NULL; }
  for (int i = 0; i < x->n; i++) {
    const char *c = x->call[i];
    const int l = (int)strlen(c);
    Key *k = &x->key[x->nk++];
    memcpy(k->k, c, (size_t)l + 1);
    k->call = i;
    for (int d = 0; d < l; d++) {
      if (d > 0 && c[d] == c[d - 1]) continue;            /* same deletion */
      k = &x->key[x->nk++];
      memcpy(k->k, c, (size_t)d);
      memcpy(k->k + d, c + d + 1, (size_t)(l - d));
      k->call = i;
    }
  }
  qsort(x->key, (size_t)x->nk, sizeof *x->key, cmp_key);
  return x;
}

void deeplex_free(DeepLex *x) {
  if (!x) return;
  free(x->call);
  free(x->key);
  free(x);
}

int deeplex_count(const DeepLex *x) { return x ? x->n : 0; }

int deeplex_has(const DeepLex *x, const char *call) {
  if (!x || strlen(call) >= LMAX) return 0;
  return bsearch(call, x->call, (size_t)x->n, LMAX, cmp_str) != NULL;
}

int deeplex_lev(const char *a, const char *b) {
  const int la = (int)strlen(a), lb = (int)strlen(b);
  int d[LMAX * 2 + 2];
  if (lb > LMAX * 2) return 99;
  for (int j = 0; j <= lb; j++) d[j] = j;
  for (int i = 1; i <= la; i++) {
    int p = d[0];
    d[0] = i;
    for (int j = 1; j <= lb; j++) {
      const int t = d[j];
      int v = p + (a[i - 1] != b[j - 1]);
      if (d[j] + 1 < v) v = d[j] + 1;
      if (d[j - 1] + 1 < v) v = d[j - 1] + 1;
      d[j] = v;
      p = t;
    }
  }
  return d[lb];
}

static void lookup(const DeepLex *x, const char *k, int *idx, int *n, int max) {
  int lo = 0, hi = x->nk;                      /* first key >= k */
  while (lo < hi) {
    const int m = (lo + hi) / 2;
    if (strcmp(x->key[m].k, k) < 0) lo = m + 1; else hi = m;
  }
  for (int i = lo; i < x->nk && !strcmp(x->key[i].k, k); i++) {
    const int c = x->key[i].call;
    int seen = 0;
    for (int j = 0; j < *n && !seen; j++) seen = idx[j] == c;
    if (!seen && *n < max) idx[(*n)++] = c;
  }
}

int deeplex_near(const DeepLex *x, const char *w, int dist, const char **out, int max) {
  const int l = (int)strlen(w);
  if (!x || l < 1 || l >= LMAX) return 0;
  int idx[512], n = 0;
  char a[LMAX], b[LMAX];
  lookup(x, w, idx, &n, 512);
  for (int i = 0; i < l; i++) {
    memcpy(a, w, (size_t)i);
    memcpy(a + i, w + i + 1, (size_t)(l - i));
    lookup(x, a, idx, &n, 512);
    if (dist >= 2)
      for (int j = 0; j < l - 1; j++) {
        memcpy(b, a, (size_t)j);
        memcpy(b + j, a + j + 1, (size_t)(l - 1 - j));
        lookup(x, b, idx, &n, 512);
      }
  }
  int k = 0;
  for (int i = 0; i < n && k < max; i++) {
    const char *c = x->call[idx[i]];
    if (strcmp(c, w) && deeplex_lev(c, w) <= dist) out[k++] = c;
  }
  return k;
}

/* ---- the shape of a call -------------------------------------------------- */

static int L(char c) { return c >= 'A' && c <= 'Z'; }
static int D(char c) { return c >= '0' && c <= '9'; }

/* (?:[A-Z]{1,2}|[0-9][A-Z]|[A-Z][0-9])[0-9][A-Z]{1,4}(?:/[A-Z0-9]{1,3})? */
static int shape_rest(const char *r) {           /* after the prefix */
  if (!D(r[0])) return 0;
  int k = 1;
  while (L(r[k]) && k <= 4) k++;
  if (k == 1) return 0;
  if (!r[k]) return 1;
  if (r[k] != '/') return 0;
  int m = 1;
  while ((L(r[k + m]) || D(r[k + m])) && m <= 3) m++;
  return m > 1 && !r[k + m];
}

int deeplex_call_shape(const char *w) {
  if (L(w[0]) && shape_rest(w + 1)) return 1;
  if (L(w[0]) && L(w[1]) && shape_rest(w + 2)) return 1;
  if (D(w[0]) && L(w[1]) && shape_rest(w + 2)) return 1;
  if (L(w[0]) && D(w[1]) && shape_rest(w + 2)) return 1;
  return 0;
}

/* ---- what this channel copied -------------------------------------------- */

#define MEMN 256
typedef struct { char s[LMAX]; int n; unsigned last; } Seen;
struct DeepMem { Seen v[MEMN]; int n; unsigned tick; char w[LMAX * 2]; int wl; };

DeepMem *deepmem_new(void) { return calloc(1, sizeof(DeepMem)); }
void deepmem_free(DeepMem *m) { free(m); }
void deepmem_clear(DeepMem *m) { if (m) memset(m, 0, sizeof *m); }

static void mem_add(DeepMem *m, const char *w) {
  m->tick++;
  for (int i = 0; i < m->n; i++)
    if (!strcmp(m->v[i].s, w)) { m->v[i].n++; m->v[i].last = m->tick; return; }
  int i = m->n < MEMN ? m->n++ : 0;
  if (i == 0 && m->n == MEMN)
    for (int j = 1; j < MEMN; j++) if (m->v[j].last < m->v[i].last) i = j;
  strcpy(m->v[i].s, w);
  m->v[i].n = 1;
  m->v[i].last = m->tick;
}

void deepmem_feed(DeepMem *m, char c) {
  if (!m) return;
  if (L(c) || D(c) || c == '/') {
    if (m->wl < (int)sizeof m->w - 1) m->w[m->wl++] = c;
    else m->wl = sizeof m->w;                     /* too long: not a call */
    return;
  }
  if (m->wl > 0 && m->wl < LMAX) {
    m->w[m->wl] = 0;
    if (deeplex_call_shape(m->w)) mem_add(m, m->w);
    else {                                        /* OK2ZAW/QRPP: the call */
      char *s = strchr(m->w, '/');
      if (s) { *s = 0; if (deeplex_call_shape(m->w)) mem_add(m, m->w); }
    }
  }
  m->wl = 0;
}

int deepmem_count(const DeepMem *m, const char *call) {
  if (!m) return 0;
  for (int i = 0; i < m->n; i++) if (!strcmp(m->v[i].s, call)) return m->v[i].n;
  return 0;
}

int deepmem_near(const DeepMem *m, const char *w, int dist, int min, const char **out, int max) {
  if (!m) return 0;
  int k = 0;
  const int l = (int)strlen(w);
  for (int i = 0; i < m->n && k < max; i++) {
    const Seen *s = &m->v[i];
    const int d = (int)strlen(s->s) - l;
    if (s->n >= min && strcmp(s->s, w) && d <= dist && -d <= dist && deeplex_lev(s->s, w) <= dist)
      out[k++] = s->s;
  }
  return k;
}
