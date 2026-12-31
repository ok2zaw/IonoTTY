/* sdrctl.h — DXLog.net's "IonoTTY SDR" window (DXlog/Sdr) works the SDR of
 * this program over UDP on 127.0.0.1. One datagram each way, text:
 * "IONOSDR1;key=value;key=value…"; every one is answered with the state
 * (DXlog/docs/PROTOCOL.md). Port 52066, a second IonoTTY takes 52067.
 * GPL-3.0-or-later. */
#ifndef SDRCTL_H
#define SDRCTL_H
#include <windows.h>
#define SDRCTL_PORT 52066
/* The GUI thread gets msg when something came: call sdrctl_read until 0. */
int  sdrctl_start(HWND hwnd, UINT msg);         /* the port, 0 = none free */
void sdrctl_stop(void);
/* The next request, without its "IONOSDR1;"; answer it before the next. */
int  sdrctl_read(char *text, int max);
void sdrctl_answer(const char *text);
/* The value of key in "k=v;k=v": 1 and its text, else 0. */
int  sdrctl_get(const char *text, const char *key, char *val, int max);
#endif
