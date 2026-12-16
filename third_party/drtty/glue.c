/* glue.c — the GLib shim's bodies, the DeepRTTY weights built in, and the
 * CPU checks dcw4_kernel.c would give. Part of IonoTTY. GPL-3.0-or-later. */
#include <glib.h>
#include <gio/gio.h>
#include "dcw4_kernel.h"
#ifdef _WIN32
#include <malloc.h>
#endif

void *ig_malloc0(size_t n) { void *p = calloc(1, n ? n : 1); if (!p) abort(); return p; }
void *ig_realloc(void *p, size_t n) { p = realloc(p, n ? n : 1); if (!p) abort(); return p; }

void *g_aligned_alloc0(gsize n, gsize size, gsize align) {
  const size_t bytes = n * size ? n * size : 1;
#ifdef _WIN32
  void *p = _aligned_malloc(bytes, align);
#else
  void *p = NULL;
  if (posix_memalign(&p, align, bytes)) p = NULL;
#endif
  if (!p) abort();
  memset(p, 0, bytes);
  return p;
}
void g_aligned_free(void *p) {
#ifdef _WIN32
  _aligned_free(p);
#else
  free(p);
#endif
}
char *g_strdup(const char *s) {
  if (!s) return NULL;
  size_t n = strlen(s) + 1;
  char *d = ig_realloc(NULL, n);
  memcpy(d, s, n);
  return d;
}
char *g_strdup_printf(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(NULL, 0, fmt, ap);
  va_end(ap);
  char *s = ig_realloc(NULL, (size_t)(n < 0 ? 0 : n) + 1);
  va_start(ap, fmt);
  vsnprintf(s, (size_t)(n < 0 ? 0 : n) + 1, fmt, ap);
  va_end(ap);
  return s;
}
int g_strcmp0(const char *a, const char *b) {
  if (!a) return -(a != b);
  if (!b) return 1;
  return strcmp(a, b);
}

GArray *g_array_new(gboolean zt, gboolean clear, guint elt) {
  (void)zt; (void)clear;
  GArray *a = ig_malloc0(sizeof *a);
  a->elt = elt;
  return a;
}
static void arr_reserve(GArray *a, guint n) {
  if (n <= a->cap) return;
  guint c = a->cap ? a->cap : 16;
  while (c < n) c *= 2;
  a->data = ig_realloc(a->data, (size_t)c * a->elt);
  memset(a->data + (size_t)a->cap * a->elt, 0, (size_t)(c - a->cap) * a->elt);
  a->cap = c;
}
GArray *g_array_set_size(GArray *a, guint len) { arr_reserve(a, len); a->len = len; return a; }
GArray *g_array_append_vals(GArray *a, const void *v, guint n) {
  arr_reserve(a, a->len + n);
  memcpy(a->data + (size_t)a->len * a->elt, v, (size_t)n * a->elt);
  a->len += n;
  return a;
}
char *g_array_free(GArray *a, gboolean free_seg) {
  char *d = a->data;
  if (free_seg) { free(d); d = NULL; }
  free(a);
  return d;
}

void g_set_error(GError **err, guint32 domain, gint code, const char *fmt, ...) {
  if (!err) return;
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(NULL, 0, fmt, ap);
  va_end(ap);
  GError *e = ig_malloc0(sizeof *e);
  e->domain = domain; e->code = code;
  e->message = ig_realloc(NULL, (size_t)(n < 0 ? 0 : n) + 1);
  va_start(ap, fmt);
  vsnprintf(e->message, (size_t)(n < 0 ? 0 : n) + 1, fmt, ap);
  va_end(ap);
  *err = e;
}
void g_error_free(GError *e) { if (e) { free(e->message); free(e); } }

/* ---- SHA-256 (FIPS 180-4), for the weights' check ---- */
static const guint32 K[64] = {
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
  0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
  0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
  0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
static void sha_block(guint32 h[8], const guint8 *p) {
  guint32 w[64];
  for (int i = 0; i < 16; i++) w[i] = (guint32)p[4*i] << 24 | (guint32)p[4*i+1] << 16 | (guint32)p[4*i+2] << 8 | p[4*i+3];
  for (int i = 16; i < 64; i++) {
    const guint32 s0 = ROR(w[i-15], 7) ^ ROR(w[i-15], 18) ^ (w[i-15] >> 3);
    const guint32 s1 = ROR(w[i-2], 17) ^ ROR(w[i-2], 19) ^ (w[i-2] >> 10);
    w[i] = w[i-16] + s0 + w[i-7] + s1;
  }
  guint32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
  for (int i = 0; i < 64; i++) {
    const guint32 t1 = hh + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
    const guint32 t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
    hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
  }
  h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}
gchar *g_compute_checksum_for_data(GChecksumType t, const guint8 *data, gsize len) {
  (void)t;
  guint32 h[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
  gsize i = 0;
  for (; i + 64 <= len; i += 64) sha_block(h, data + i);
  guint8 tail[128];
  memset(tail, 0, sizeof tail);
  const gsize r = len - i;
  memcpy(tail, data + i, r);
  tail[r] = 0x80;
  const gsize tl = r + 9 <= 64 ? 64 : 128;
  const guint64 bits = (guint64)len * 8;
  for (int k = 0; k < 8; k++) tail[tl - 1 - k] = (guint8)(bits >> (8 * k));
  sha_block(h, tail);
  if (tl == 128) sha_block(h, tail + 64);
  gchar *s = ig_realloc(NULL, 65);
  for (int k = 0; k < 8; k++) snprintf(s + 8 * k, 9, "%08x", (unsigned)h[k]);
  return s;
}

/* ---- the weights, built in (the blob beside this file) ---- */
#define STR2(x) #x
#define STR(x) STR2(x)
#ifdef __APPLE__
/* Mach-O: its own section syntax, and C symbols carry a leading '_' */
#define DRTTY_SYM(x) "_" #x
#define DRTTY_RODATA ".const_data\n"
#elif defined(_WIN32)
#define DRTTY_SYM(x) #x
#define DRTTY_RODATA ".section .rdata,\"dr\"\n"
#else
#define DRTTY_SYM(x) #x
#define DRTTY_RODATA ".section .rodata\n"
#endif
__asm__(
  DRTTY_RODATA
  ".balign 64\n"
  ".globl " DRTTY_SYM(drtty_blob) "\n"
  DRTTY_SYM(drtty_blob) ":\n"
  ".incbin \"" STR(DRTTY_BLOB_PATH) "\"\n"
  ".globl " DRTTY_SYM(drtty_blob_end) "\n"
  DRTTY_SYM(drtty_blob_end) ":\n"
  ".byte 0\n"
  ".text\n");
extern const guint8 drtty_blob[], drtty_blob_end[];

GResource *skim_drtty_weights_get_resource(void) { return NULL; }
static GBytes the_bytes;
GBytes *g_resource_lookup_data(GResource *r, const char *path, int flags, GError **error) {
  (void)r; (void)path; (void)flags; (void)error;
  the_bytes.data = drtty_blob;
  the_bytes.len = (gsize)(drtty_blob_end - drtty_blob);
  return &the_bytes;
}
const void *g_bytes_get_data(GBytes *b, gsize *len) { if (len) *len = b->len; return b->data; }
void g_bytes_unref(GBytes *b) { (void)b; }

/* ---- the instruction sets (dcw4_kernel.c's, without DeepCW) ---- */
const char *skim_dcw4_isa_name(SkimDcw4Isa isa) {
  switch (isa) {
  case SKIM_DCW4_ISA_AUTO: return "auto";
  case SKIM_DCW4_ISA_SSE:  return "sse";
  case SKIM_DCW4_ISA_AVX2: return "avx2";
  default:                 return "generic";
  }
}
gboolean skim_dcw4_isa_from_name(const char *name, SkimDcw4Isa *isa) {
  static const SkimDcw4Isa all[] = { SKIM_DCW4_ISA_AUTO, SKIM_DCW4_ISA_GENERIC, SKIM_DCW4_ISA_SSE, SKIM_DCW4_ISA_AVX2 };
  for (guint i = 0; name && i < G_N_ELEMENTS(all); i++)
    if (g_strcmp0(name, skim_dcw4_isa_name(all[i])) == 0) { *isa = all[i]; return TRUE; }
  return FALSE;
}
extern const int skim_drtty_avx2_built;   /* drtty_enc_avx2.c */

guint skim_dcw4_isas_available(SkimDcw4Isa out[3]) {
  guint n = 0;
#if defined(__x86_64__) || defined(__i386__)
  __builtin_cpu_init();
  if (skim_drtty_avx2_built && __builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma")) out[n++] = SKIM_DCW4_ISA_AVX2;
  out[n++] = SKIM_DCW4_ISA_SSE;
#endif
  /* elsewhere (arm64: Apple M, Raspberry Pi) the portable encoder only */
  out[n++] = SKIM_DCW4_ISA_GENERIC;
  return n;
}
