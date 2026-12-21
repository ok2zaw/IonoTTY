/* plat.h — the few Win32 calls tci.c, dxlog.c and fsk.c make, on POSIX
 * (macOS, Linux), so the same files build for the Mac version.
 * Threads are pthreads, events a mutex + condition, sockets BSD sockets.
 * PostMessageW goes to plat_post(), which the application provides
 * (on the Mac: hand the event to the main thread). GPL-3.0-or-later. */
#ifndef PLAT_H
#define PLAT_H
#ifdef _WIN32
#include <windows.h>
#else
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <stdint.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

typedef void          *HWND;
typedef unsigned int   UINT;
typedef uint32_t       DWORD;
typedef int32_t        LONG;
typedef uintptr_t      WPARAM;
typedef intptr_t       LPARAM;
typedef uintptr_t      UINT_PTR;
typedef void          *LPVOID;
#ifndef __OBJC__                   /* Objective-C has its own BOOL */
typedef int            BOOL;
#endif
typedef struct PlatObj *HANDLE;    /* a thread or an event */
typedef pthread_mutex_t CRITICAL_SECTION;

#define WINAPI
#define INFINITE 0xFFFFFFFFu
#ifndef FALSE
#define FALSE 0
#endif
#ifndef TRUE
#define TRUE 1
#endif

/* the application's: deliver (msg, w, l) to hwnd on its main thread */
int  plat_post(HWND hwnd, UINT msg, WPARAM w, LPARAM l);   /* returns 1 */
#define PostMessageW(h, m, w, l) plat_post((h), (m), (WPARAM)(w), (LPARAM)(l))

void   InitializeCriticalSection(CRITICAL_SECTION *c);
#define EnterCriticalSection(c)  pthread_mutex_lock(c)
#define LeaveCriticalSection(c)  pthread_mutex_unlock(c)
#define DeleteCriticalSection(c) pthread_mutex_destroy(c)

HANDLE CreateThread(void *sa, size_t stack, DWORD (*fn)(LPVOID), LPVOID arg, DWORD flags, DWORD *id);
HANDLE CreateEventW(void *sa, BOOL manual, BOOL initial, const void *name);
BOOL   SetEvent(HANDLE e);
#ifndef WAIT_OBJECT_0
#define WAIT_OBJECT_0  0
#endif
DWORD  WaitForSingleObject(HANDLE h, DWORD ms);  /* thread: join (ms ignored) */
BOOL   CloseHandle(HANDLE h);
DWORD  GetTickCount(void);
void   Sleep(DWORD ms);
void   OutputDebugStringA(const char *s);
#define InterlockedIncrement(p) __sync_add_and_fetch((p), 1)

typedef struct { int wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME;
void   GetLocalTime(SYSTEMTIME *st);
#define _strdup strdup

/* sockets */
typedef int SOCKET;
typedef unsigned long u_long;
#define INVALID_SOCKET (-1)
#define SOCKET_ERROR   (-1)
#define SD_BOTH        SHUT_RDWR
#define SD_SEND        SHUT_WR
#define closesocket    close
#define WSAGetLastError() errno
int    ioctlsocket(SOCKET s, long cmd, u_long *arg);
typedef struct { int unused; } WSADATA;
#define WSAStartup(v, w) ((void)(v), (void)(w), 0)
#define MAKEWORD(a, b) ((a) | ((b) << 8))
#define WSAECONNREFUSED  ECONNREFUSED
#define WSAETIMEDOUT     ETIMEDOUT
#define WSAEHOSTUNREACH  EHOSTUNREACH
#define WSAENETUNREACH   ENETUNREACH
#define WSAECONNRESET    ECONNRESET
#define WSAECONNABORTED  ECONNABORTED
#define WSAEACCES        EACCES
#define WSAEWOULDBLOCK   EINPROGRESS     /* what a non-blocking connect() says */
#define WSAHOST_NOT_FOUND (10000 + EAI_NONAME)
#define WSATRY_AGAIN      (10000 + EAI_AGAIN)
#define WSANO_DATA        (10000 + EAI_FAIL)
#endif
#endif
