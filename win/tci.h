/* tci.h — TCI client (Expert Electronics' Transceiver Control Interface,
 * ExpertSDR2/3 and other SDR software): a WebSocket to ws://host:port
 * (40001 by default) carrying ASCII commands ("NAME:arg,arg;") and binary
 * audio frames (16 × uint32 header + float32 data, stereo interleaved).
 *
 * Receive: RxAudioStream frames → a callback with stereo float samples.
 * Transmit: after "TRX:0,true,tci;" the server sends TxChrono frames asking
 * for n samples; the callback fills them and they go back as one
 * TxAudioStream frame. GPL-3.0-or-later.
 */
#ifndef TCI_H
#define TCI_H
#ifdef _WIN32
#include <windows.h>
#else
#include "../port/plat.h"
#endif

typedef struct Tci Tci;

/* RX audio, from the network thread: n stereo frames (2n floats). */
typedef void (*TciAudioFn)(void *user, const float *lr, int n, int rate);
/* TX audio wanted, from the network thread: fill n stereo frames. */
typedef void (*TciTxFn)(void *user, float *lr, int n, int rate);

/* Events posted to hwnd as msg, wParam = TCI_EV_*. */
enum { TCI_EV_UP = 1, TCI_EV_DOWN = 2, TCI_EV_TRX = 3 /* lParam = 1 TX, 0 RX */,
       TCI_EV_MODE = 4 /* lParam = 1 LSB/DIGL (audio mirrored against RF), 0 other */,
       TCI_EV_VFO = 5  /* lParam = TRX 0 VFO A, Hz */,
       TCI_EV_VFOB = 6 /* lParam = TRX 0 VFO B, Hz */,
       /* The radio's Offset of DIGL / DIGU, Hz: its VFO shows the frequency of
        * that audio tone, not the carrier. lParam = -1 mode without it, -2 not
        * known (TCI before 1.9), else the offset. */
       TCI_EV_OFFS = 7 };

/* Starts the network thread; it connects, and reconnects every 3 s. */
Tci  *tci_start(const char *host, int port, int rx_audio, HWND hwnd, UINT msg,
                TciAudioFn audio, TciTxFn tx, void *user);
/* Says goodbye (AUDIO_STOP, WebSocket close) and ends the thread. */
void  tci_stop(Tci *t);
/* Is this the connection to host:port? Then nothing needs reconnecting. */
int   tci_same(const Tci *t, const char *host, int port);
/* RX audio wanted or not (TX only); the connection stays up. */
void  tci_set_rx_audio(Tci *t, int on);
/* Send a command, e.g. "TRX:0,true,tci;". 0 if not connected. */
int   tci_cmd(Tci *t, const char *cmd);
int   tci_up(const Tci *t);
/* "ExpertSDR3 1.9" once the server has said so */
const char *tci_server(const Tci *t);
/* TRX 0 modulation as the server reported it, lower case: "digl", "usb"… */
const char *tci_mode(const Tci *t);

/* Diagnostic log (0.7.1), shared by all instances, thread-safe.
 * tci_log_text returns malloc'd CRLF text (free it). */
void      tci_log(const char *fmt, ...);
char     *tci_log_text(void);
unsigned  tci_log_serial(void);
void      tci_log_clear(void);

#endif
