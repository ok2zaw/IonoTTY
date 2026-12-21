/* engine.h — IonoTTY's receive chain without a window, for the macOS
 * version (and anything else that is not Win32): sound card (miniaudio) or
 * TCI or a WAV file → front end → decoders A and B (+ C, DeepRTTY, on its
 * own thread), the spectrum, the zoomed spectrum and the XY scope.
 * The same DSP as win/main.c. Thread-safe: audio/network threads feed it,
 * the GUI thread polls (eng_poll) ten times a second. GPL-3.0-or-later. */
#ifndef ENGINE_H
#define ENGINE_H
#include "../core/rtty_dec.h"
#include "../core/spectrum.h"
#ifdef __cplusplus
extern "C" {
#endif

#define ENG_FS    11025.0
#define ENG_NPANE 3
#define ENG_XY_N  2048
#define ENG_ZB_MAX 4096

typedef struct {
  double mark, space, baud;
  int    afc, rev, uos;
  int    source;            /* 0 mono (L+R), 1 left, 2 right, 3 STEREO RX */
  int    deep_on, deep_mode;/* C on; 0 fast, 1 low CPU                    */
  int    deep_lex;          /* C reads calls with the callsign list        */
  int    low_cut;           /* the input cut below this many Hz; 0 off     */
  int    span;              /* zoomed span around the pair, Hz; 0 = 0..3 kHz */
  /* STEREO RX */
  int    div_mode;          /* 0 Auto, 1 MRC, 2 Null, 3 Manual, 4 L+R, 5 A, 6 B, 7 Other */
  double div_phase, div_ratio, div_null_hz, div_null_bw, div_tc;
} EngParams;

void eng_default_params(EngParams *p);
int  eng_init(void);
void eng_shutdown(void);
/* new parameters; rebuilds the chain (decoders restart) */
void eng_set_params(const EngParams *p);
void eng_get_params(EngParams *p);
/* the callsign list for decoder C (may be NULL); kept by the caller */
struct DeepLex;
void eng_set_lexicon(const struct DeepLex *lex);

/* inputs: at most one runs */
int  eng_devices(char (*names)[256], int max);     /* capture devices */
int  eng_start_device(const char *name);           /* "" = default; 0 failed */
int  eng_start_wav(const char *path, int realtime);/* 16-bit PCM */
int  eng_start_tci(const char *host, int port, void *notify_hwnd, unsigned notify_msg);
void eng_stop(void);
const char *eng_error(void);                       /* "" when fine */
int  eng_wav_done(void);                           /* the file has ended */
/* TCI: 1 connected; the VFO (Hz, 0 = unknown); LSB/DIGL mode */
int  eng_tci_up(void);
long long eng_tci_vfo(void);
int  eng_tci_lsb(void);
void eng_tci_event(unsigned w, long l);            /* the GUI hands TCI events back */
const char *eng_tci_server(void);

/* pause decoding (while transmitting) */
void eng_set_tx(int tx);

/* GUI thread, ten times a second */
typedef struct {
  RttyChar   *text[ENG_NPANE];
  int         n[ENG_NPANE];
  int         have_bins;            /* bins[] is a new frame */
  float       bins[SPEC_N / 2];     /* full 0..5.5 kHz, display-smoothed */
  int         have_zoom;
  int         zoom_n;               /* 0 = no zoomed view */
  float       zoom[ENG_ZB_MAX];
  double      zoom_f0, zoom_df;
  float       peak;                 /* input peak since last poll, 0..1 */
  int         overflow;
  RttyStatus  st;                   /* decoder A */
  int         deep_state;           /* 0 off, 1 running, 2 not 45.45/170, 3 no network */
  float       xy[ENG_XY_N][3];      /* mark, space, wide reference; oldest first */
  int         xy_new;               /* samples new since the last poll */
  float       xy_gref;
} EngPoll;
void eng_poll(EngPoll *p);

/* the input level 0..1023 as MMTTY's (from decoder A's status) */
int  eng_level(const RttyStatus *st);

/* TCI log (win/tci.c), shared */
#ifdef __cplusplus
}
#endif
#endif
