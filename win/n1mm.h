/* n1mm.h — the radios' frequencies from N1MM Logger+: its RadioInfo UDP
 * broadcast (Configurer → Broadcast Data → Radio), an XML packet per radio
 * at each change and every 10 s. RadioNr 1 / 2 = radio 1 / 2 (SO2R) or
 * VFO A / B (SO2V); Freq in tens of Hz.
 *
 * One program only gets what is sent to a port of this computer. A second
 * IonoTTY (radio 2) therefore asks the first, which passes the packets on.
 * GPL-3.0-or-later. */
#ifndef N1MM_H
#define N1MM_H
#ifdef _WIN32
#include <windows.h>
#else
#include "../port/plat.h"
#endif
typedef struct N1mm N1mm;
#define N1MM_PORT 12060
/* Each frequency is posted to hwnd: msg, wParam = RadioNr (1, 2), lParam = Hz. */
N1mm *n1mm_start(int port, HWND hwnd, UINT msg);
void  n1mm_stop(N1mm *t);
/* 0 no packet for 25 s, 1 packets come, 2 the port belongs to another program */
int   n1mm_state(const N1mm *t);
/* A packet: 1 and the radio's number and Hz, or 0 if it is not a RadioInfo. */
int   n1mm_parse(const char *xml, int *radio, long *hz);
#endif
