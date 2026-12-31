/* glib.h — the small part of GLib that IonoSpotter's DeepRTTY files use,
 * so they build unchanged for IonoTTY (Windows, no GLib). Not GLib.
 * Part of IonoTTY. GPL-3.0-or-later. */
#ifndef IONOTTY_GLIB_SHIM_H
#define IONOTTY_GLIB_SHIM_H
#include <assert.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
#define G_BEGIN_DECLS extern "C" {
#define G_END_DECLS }
#else
#define G_BEGIN_DECLS
#define G_END_DECLS
#endif
typedef int gboolean;
typedef char gchar;
typedef int gint;
typedef unsigned int guint;
typedef int8_t gint8;
typedef uint8_t guint8;
typedef int16_t gint16;
typedef uint16_t guint16;
typedef int32_t gint32;
typedef uint32_t guint32;
typedef int64_t gint64;
typedef uint64_t guint64;
typedef size_t gsize;
typedef ptrdiff_t gssize;
typedef void *gpointer;
typedef float gfloat;
typedef double gdouble;
#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif
#define G_PI 3.1415926535897932384626433832795028841971693993751
#define G_N_ELEMENTS(a) (sizeof(a) / sizeof((a)[0]))
#ifndef MIN
#define MIN(a, b) (((a) < (b)) ? (a) : (b))
#define MAX(a, b) (((a) > (b)) ? (a) : (b))
#endif
#define g_assert(e) assert(e)

void  *ig_malloc0(size_t n);
void  *ig_realloc(void *p, size_t n);
#define g_new(T, n)     ((T *)ig_realloc(NULL, sizeof(T) * (size_t)(n)))
#define g_new0(T, n)    ((T *)ig_malloc0(sizeof(T) * (size_t)(n)))
#define g_renew(T, p, n) ((T *)ig_realloc((p), sizeof(T) * (size_t)(n)))
#define g_free(p)       free(p)
void  *g_aligned_alloc0(gsize n, gsize size, gsize align);
void   g_aligned_free(void *p);
char  *g_strdup(const char *s);
char  *g_strdup_printf(const char *fmt, ...);
#define g_snprintf snprintf
int    g_strcmp0(const char *a, const char *b);
#define g_getenv(n) getenv(n)

typedef struct { char *data; guint len; guint elt, cap; } GArray;
GArray *g_array_new(gboolean zero_terminated, gboolean clear, guint elt);
GArray *g_array_set_size(GArray *a, guint len);
GArray *g_array_append_vals(GArray *a, const void *v, guint n);
char   *g_array_free(GArray *a, gboolean free_segment);
#define g_array_append_val(a, v) g_array_append_vals((a), &(v), 1)
#define g_array_index(a, T, i) (((T *)(void *)(a)->data)[(i)])

typedef struct { guint32 domain; gint code; gchar *message; } GError;
#define G_IO_ERROR 1
enum { G_IO_ERROR_INVALID_DATA = 1, G_IO_ERROR_NOT_SUPPORTED = 2 };
void g_set_error(GError **err, guint32 domain, gint code, const char *fmt, ...);
void g_error_free(GError *e);

/* once: the network is first loaded under IonoTTY's audio lock (deep_net_error).
 * private: any thread may run it, so a GPrivate has to be declared __thread. */
#define g_once_init_enter(p) (*(p) == 0)
#define g_once_init_leave(p, v) (*(p) = (v))
typedef struct { void *p; void (*destroy)(void *); } GPrivate;
#define G_PRIVATE_INIT(f) { NULL, (void (*)(void *))(f) }
#define g_private_get(k) ((k)->p)
#define g_private_set(k, v) ((k)->p = (v))

typedef enum { G_CHECKSUM_SHA256 = 2 } GChecksumType;
gchar *g_compute_checksum_for_data(GChecksumType t, const guint8 *data, gsize len);
#endif
