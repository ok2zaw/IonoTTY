/* hpsdr.h — receive from an SDR over the HPSDR protocol 1 ("Metis", UDP port
 * 1024), written for the TRX-DUO with Pavel Demin's sdr_receiver_hpsdr (his
 * *_122_88 twin for the Red Pitaya 122.88-16 speaks the same).
 *
 * Four receivers of the SDR run at once: 1 and 2 on VFO A, 3 and 4 on VFO B.
 * The odd ones read input IN1, the even ones IN2, sampled by one clock, so
 * each pair is coherent and Stereo RX can combine it. Which input a receiver
 * reads is NOT part of the protocol: the server on the SDR fixes it when it
 * starts (docs/TRX-DUO.md). We only ever receive: MOX is never set.
 *
 * The SDR serves one program. A second IonoTTY on the same computer (the
 * logger's radio 2) gets its VFO from the first one, over UDP on 127.0.0.1;
 * when the first closes, it takes the SDR itself. GPL-3.0-or-later. */
#ifndef HPSDR_H
#define HPSDR_H
#ifdef _WIN32
#include <windows.h>
#else
#include "../port/plat.h"
#endif
#include "../core/pan.h"

typedef struct Sdr Sdr;
enum { SDR_A = 0, SDR_B = 1 };
/* From the network thread, each VFO by itself (from another IonoTTY only the
 * one chosen by sdr_listen): n stereo frames, left = IN1. retuned is 1 once after the frequency changed: the phase
 * between the two is a new one. */
typedef void (*SdrAudioFn)(void *user, int vfo, const float *lr, int n, int rate, int retuned);

enum { SDR_SEARCH = 0,        /* nobody has answered yet                    */
       SDR_BUSY,              /* found, but it streams to another program   */
       SDR_RUN };             /* receiving                                  */

typedef struct {
  int    state;
  char   ip[48];
  double lev_db[2];           /* IN1, IN2 in the 48 kHz around our VFO, dBFS */
  double gain_db;
  int    same_input;          /* both receivers read the same input         */
  unsigned lost, packets;     /* UDP packets since the start of the stream  */
  int    shared;              /* 1 we get it from another IonoTTY, 2 another gets it from us */
  long   led_hz;              /* shared 1: the other window has our VFO and leads it, Hz; else 0 */
} SdrStats;

/* host "" = look for one on every network of this computer. vfo is the one
 * listened to. msg is posted to hwnd at each change of state (wParam =
 * SDR_*) and when same_input changes. */
Sdr *sdr_start(const char *host, int vfo, const long hz[2], const int lsb[2], int swap_iq,
               HWND hwnd, UINT msg, SdrAudioFn fn, void *user);
void sdr_stop(Sdr *s);
void sdr_tune(Sdr *s, int vfo, long hz, int lsb);
void sdr_listen(Sdr *s, int vfo);
void sdr_set_swap(Sdr *s, int swap_iq);
/* SDR_BUSY: take the SDR over from the program that has it. */
void sdr_takeover(Sdr *s);
void sdr_stats(Sdr *s, SdrStats *st);
/* The spectrum of the whole 48 kHz around the VFO listened to: ants 0 off, 1
 * IN1, 2 IN2, 3 both. sdr_pan gives the newest frame (pan.h) if it is not
 * number *seq, the frequency in its middle and its VFO, and returns 1. */
void sdr_pan_want(Sdr *s, int ants);
int  sdr_pan(Sdr *s, unsigned *seq, short db[PAN_N], int *vfo, long *hz);
#endif
