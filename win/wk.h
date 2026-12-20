/* wk.h — K1EL WinKeyer 3.1+ as an RTTY FSK keyer on a COM port.
 *
 * WinKeyer speaks 1200 Bd 8-N-2. In host mode (Admin Open 00 02, answered
 * by one byte: the firmware version, 31 or more for RTTY) the Admin RTTY
 * command 00 13 P1 P2 turns RTTY on; then, as with EasyFSK, '[' = TX, the
 * text, ']' = back to RX once the text is out, '\' = stop at once. The
 * keyer does Baudot, FIGS / LTRS, timing, diddle and PTT itself; '}' sends
 * CR CR LF LTRS (a single CR or LF does not exist). With RYMON (P1 bit 3)
 * it echoes what it has keyed. Status bytes (110x xxxx) report BUSY and
 * XOFF (buffer more than 2/3 full); 0x15 asks for one. Admin Close 00 03.
 * See K1EL "WK3 Datasheet" and RafalLukawiecki/WinKeyerMMTY. GPL-3.0-or-later.
 */
#ifndef WK_H
#define WK_H
#include <windows.h>

typedef struct Wk Wk;

/* Events, posted to hwnd as msg with wParam = WK_EV_* (lParam = the echoed
 * character for WK_EV_ECHO, the status byte for WK_EV_STATUS). */
enum { WK_EV_ECHO = 1, WK_EV_IDLE = 2, WK_EV_OPEN = 3, WK_EV_LOST = 4, WK_EV_STATUS = 5 };

typedef struct {
  int baud100;      /* 4545, 5000, 7500, 10000                        */
  int diddle;       /* 0 none, 1 blanks, 2 LTRS                       */
  int stop15;       /* 1 = 1.5 stop bits, 0 = 2                       */
  int reverse;      /* RYREV: mark and space swapped                  */
  int fskmap;       /* FSK on the PTT pin and PTT on KEY1             */
  int usos;         /* unshift on space                               */
  int lead_ms, tail_ms;   /* PTT lead-in / tail (10 ms steps, max 2500) */
} WkParams;

/* Opens COMn (1..255) and starts its thread, which opens host mode
 * (and tries again every few seconds until the keyer answers). */
Wk   *wk_open(int com, HWND hwnd, UINT msg);
void  wk_close(Wk *k);                 /* Admin Close, then the port   */
int   wk_version(const Wk *k);         /* 0 = no answer yet            */
int   wk_minor(const Wk *k);           /* WK3 firmware minor revision  */
int   wk_ready(const Wk *k);           /* host mode, version >= 31     */
void  wk_rtty(Wk *k, const WkParams *p);   /* RTTY mode + PTT times    */
void  wk_begin(Wk *k);                 /* '['                          */
int   wk_char(Wk *k, int c);           /* 1 if it will be echoed (counts as pending) */
void  wk_end(Wk *k);                   /* ']', then WK_EV_IDLE when done */
void  wk_abort(Wk *k);                 /* clear the buffer and '\'     */
int   wk_status(const Wk *k);          /* last status byte, -1 none    */

/* the bytes of 00 13 P1 P2 for p (for tests) */
void  wk_rtty_bytes(const WkParams *p, unsigned char out[4]);

#endif
