/* dxlog.h — decoded text to DXLog.net's "Ext RTTY decoder" window (a
 * Custom Form DLL) over UDP. Send only, fire and forget.
 *
 * Datagrams of lines "CMD|data\n" (ASCII), at most 1400 bytes:
 *   HELLO|IonoTTY 0.8.0   at start and when switched on
 *   TXT|<text>            decoded text; a new line inside is the two
 *                         characters '\' 'n'
 *   TX|<text>             the text IonoTTY transmits, coded as
 *                         TXT; DXLog windows from 1.5.0 show it in colour
 *   CALL|<call>           a call the user picked in IonoTTY
 *   CLR|                  the window was cleared
 * Text is batched: sent after a space or a line end, 150 ms after the
 * first waiting character, or when 200 characters wait (0.8.1). Spaces
 * are sent as they are, nothing is trimmed, an empty batch is not sent. A network thread does the sending, the queue holds
 * 100 messages and drops the oldest. GPL-3.0-or-later. */
#ifndef DXLOG_H
#define DXLOG_H

typedef struct Dxl Dxl;

/* host: IPv4/IPv6 address or name; port 1025–65535. NULL on failure. */
Dxl  *dxl_start(const char *host, int port, const char *hello);
void  dxl_stop(Dxl *d);                  /* flushes what waits, closes   */
void  dxl_char(Dxl *d, int c);           /* one decoded character        */
void  dxl_tx_char(Dxl *d, int c);        /* one transmitted character    */
void  dxl_cmd(Dxl *d, const char *cmd, const char *data);  /* CALL, CLR… */
unsigned dxl_sent(const Dxl *d);         /* datagrams sent               */

#endif
