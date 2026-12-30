/* fsk.h — EasyFSK / TinyFSK on a COM port (ok2zaw/EasyFSK-TinyFSK).
 *
 * The box takes ASCII at 9600 Bd 8-N-1, does Baudot, timing, FSK keying,
 * PTT and the PA sequencer itself:  '[' = TX now, text, ']' = back to RX
 * once the text is out, '\' = RX at once and drop the text, "~4"/"~5"/"~7"
 * = 45.45/50/75 Bd, "~0"/"~1" = polarity (mark HIGH / LOW), "~?" = show the
 * configuration; from firmware 2.2.0 also "~L<ms>\r", "~T<ms>\r" (PTT lead /
 * tail) and "~l<ms>\r", "~t<ms>\r" (PA lead / tail), each kept in EEPROM.
 * It echoes every character it has keyed and writes "cmd:" on a line of its
 * own when PTT drops (and at power-up). After a configuration command it
 * prints its whole configuration, which is parsed here (FskCfg).
 * GPL-3.0-or-later.
 */
/* The same interface also drives the FSK port of the microHAM Router (or a
 * UART that does 45.45 Bd 5N1.5) with no box, after a patch by SV1DPJ:
 * fsk_open_serial() runs an emulator of the box protocol above in its own
 * thread. Baudot (core/tx.c) is written as 5-bit UART characters, about one
 * character ahead of the air; PTT is RTS of the same port (tick "PTT" next
 * to the FSK port in the Router). A character is echoed when it is the next
 * to go to the port (rtx_report), so a logger that waits for the echo has
 * time to answer, and an abort leaves at most two echoed ones unsent. FSK_EV_RX carries the
 * number of '[' handled so far (see fsk_rx_stale).
 */
#ifndef FSK_H
#define FSK_H
#include <windows.h>

typedef struct Fsk Fsk;

/* Events, posted to hwnd as msg with wParam = FSK_EV_* (lParam = the
 * echoed character for FSK_EV_ECHO). */
enum { FSK_EV_ECHO = 1, FSK_EV_RX = 2, FSK_EV_OPEN = 3, FSK_EV_LOST = 4, FSK_EV_CFG = 5 };

/* What the box last reported of its configuration; -1 = not reported (the
 * PTT/PA times: firmware older than 2.2.0). serial counts the reports. */
typedef struct {
  int baud100;                    /* 4545, 5000, 7500                    */
  int mark_high;                  /* 1 mark = logical HIGH, 0 LOW        */
  int ptt_lead, ptt_tail;         /* ms                                  */
  int pa_lead, pa_tail;           /* ms                                  */
  unsigned serial;
} FskCfg;

/* Opens COMn (1..255) and starts its reader. NULL if the port can't open. */
Fsk  *fsk_open(int com, HWND hwnd, UINT msg);
/* Serial FSK (no box). NULL if the port can't open or refuses 5N1.5. */
Fsk  *fsk_open_serial(int com, HWND hwnd, UINT msg);
/* Serial FSK: speed (45.45/50/75/100), mark before the first character and
 * after the last (ms), PTT line (0 RTS, 1 DTR, 2 both). Taken at the next
 * '['. No effect on a box. */
void  fsk_serial_params(Fsk *f, double baud, int lead_ms, int tail_ms, int ptt_line);
/* Serial FSK: drop the text not sent yet, PTT stays. No effect on a box. */
void  fsk_clear(Fsk *f);
/* An FSK_EV_RX (its lParam) from before the last '[' was written: PTT is on
 * again or about to be. Always 0 for a box. */
int   fsk_rx_stale(const Fsk *f, LPARAM l);
void  fsk_close(Fsk *f);
int   fsk_write(Fsk *f, const char *s, int n);
int   fsk_ready(const Fsk *f);        /* "cmd:" seen since the port opened */
const char *fsk_banner(const Fsk *f); /* last non-echo line ("TinyFSK …") */
void  fsk_cfg(Fsk *f, FskCfg *out);   /* all -1 without a port           */

#endif
