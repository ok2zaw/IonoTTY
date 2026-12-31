/* main.c — IonoTTY: an RTTY terminal for Windows that speaks MMTTY's remote
 * ("engine") interface, so N1MM Logger+, DXLog and other MMTTY hosts can
 * use it in place of MMTTY.EXE.
 *
 * Sound card (miniaudio, 11025 S/s) or TCI → front end → two RTTY decoders
 * → TXM_CHAR to the host. Parameters come from the host's RXM_* messages or
 * from the window; the spectrum goes to the shared memory's arrayFFT.
 * Transmit (0.5): RXM_PTT/RXM_CHAR drive an EasyFSK/TinyFSK box on a COM
 * port (FSK), AFSK over TCI, or AFSK to a sound card (PTT by COM RTS/DTR,
 * the EasyFSK box, or none: VOX / the logger).
 *
 * GPL-3.0-or-later.
 */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <stdint.h>
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#include "../third_party/miniaudio.h"

#include "../core/front.h"
#include "../core/rtty_dec.h"
#include "../core/spectrum.h"
#include "../core/zoomfft.h"
#include "../core/resample.h"
#include "../core/lowcut.h"
#include "../core/chan.h"
#ifdef IONOTTY_DEEP
#include "../core/deep.h"
#endif
#include "../core/words.h"
#include "../core/cty.h"
#include "../core/tx.h"
#ifdef IONOTTY_DIV
#include "../core/diversity.h"
#endif
#include "fsk.h"
#include "wk.h"
#include "tci.h"
#include "dxlog.h"
#include "dxwf.h"
#include <richedit.h>
#include <urlmon.h>
#include <wininet.h>
#include <commdlg.h>
#include <time.h>
#include "mmtty_proto.h"
#include "hpsdr.h"
#include "n1mm.h"
#include "sdrctl.h"

#define APP_NAME    L"IonoTTY by OK2ZAW"
#define APP_VERSION "1.5.0-beta1"
#define APP_VERSION_W L"1.5.0-beta1"
#define VERID       "Ver1.70"        /* what hosts read from verMMTTY      */
#define AUDIO_FS    11025.0
#define TICK_MS     100
#define SDR_HZ_MIN  10000
#define SDR_HZ_MAX  61000000
#define TX_LEADTAIL_MIN 30           /* ms: PTT lead / tail never shorter */

/* ---- settings ------------------------------------------------------------ */

typedef struct {
  wchar_t device[256];   /* capture device name, "" = default             */
  int     source;        /* 0 = mono (L+R), 1 = left, 2 = right, 3 = STEREO RX */
  double  mark, space;   /* Hz                                             */
  double  baud;
  int     afc, rev, uos, sq;
  int     sqlvl;         /* 0..1023                                        */
  int     bits;          /* 5..8 (only 5 decodes)                          */
  int     def_mark, def_shift;
  /* echoed back to the host unchanged (no meaning for this decoder) */
  DWORD   switch_extra;  /* RXM_SETSWITCH bits not handled here            */
  DWORD   view, reso, lpf, notch;
  int     win_x, win_y, win_w, win_h;
  int     scp_on;        /* suggest calls from MASTER.SCP                  */
  int     sugg_to_app;   /* also send " (CALL)" to the logger              */
  int     to_app;        /* which decoder's text goes to the logger: 0 A, 1 B */
  /* 0.5.0: TCI and EasyFSK */
  int     rx_in;         /* 0 sound card, 1 TCI, 2 SDR (HPSDR protocol)     */
  int     tx_out;        /* 0 off (receive only), 1 TCI (AFSK), 2 EasyFSK, 3 sound card, 4 WinKeyer,
                            5 microHAM Router FSK port (serial, 5N1.5) */
  int     fsk_com;       /* COM port number of the EasyFSK box              */
  int     fsk_baud;      /* the speed last set in the box (×100, 0 = never) */
  wchar_t tci_host[128];
  int     tci_port;
  int     tx_lead_ms, tx_tail_ms;   /* AFSK: silence with PTT on before / after the tones */
  int     wf;            /* waterfall under the spectrum (0.5.1/0.5.2)       */
  int     span;          /* spectrum span around the pair, Hz; 0 = 0..3 kHz */
  int     agc;           /* auto scale of the spectrum, 1..20 dB/div (0.5.3) */
  int     deep_on;       /* decoder C (DeepRTTY) and its window (0.6.0)      */
  int     deep_mode;     /* C: 0 fast (6-s windows every 0.25 s), 1 low CPU  */
  int     fsize[4];      /* the panes' font size, pt (0.6.1)                 */
  /* 0.7.0: a compact window */
  int     show_tx, show_ctl, show_spec;  /* TX bar, controls bar, spectrum  */
  int     dec_a, dec_b;  /* panes A and B shown (C: deep_on)                 */
  /* 0.8.0: decoded text to DXLog's "Ext RTTY decoder" window over UDP */
  int     dxl_on, dxl_port;
  wchar_t dxl_host[64];
  /* 0.9.0: each decoder's own text on its own UDP port (by pane: A, B, C) */
  int     dxp_on[4], dxp_port[4];
  /* the spectrum to DXLog's waterfall window, on a port of its own */
  int     dxw_on, dxw_port, dxw_port_b;
  /* 0.10.0: callsign databases merged for the suggestions */
  int     db_scp, db_cty, db_lotw, db_hist;
  int     db_lotw_days;          /* LoTW: users who uploaded within so many days */
  wchar_t db_hist_path[MAX_PATH];/* N1MM call history file                       */
  int     db_ask, db_ask_days;   /* at start, offer files older than so many days */
  /* 0.11.0 */
  int     topmost;               /* the main window always on top          */
  int     dark;                  /* dark colours                           */
  int     theme;                 /* 1.0.x: 1 = gold (Band Magic) colours, 0 = classic */
  int     wf_pal;                /* waterfall colours: 0 = as the theme, 1.. g_wf_pals */
  /* splitters: the spectrum's height (without / with the waterfall) and the
   * panes' sizes, one under another (h) or side by side (w); 0 = automatic */
  int     spec_h[2], pane_h[4], pane_w[4];
  int     mark_preset;           /* HAM returns the mark here (915, 1275, 1615, 2125 or own) */
  int     click_tune;            /* a click in the spectrum tunes          */
  int     low_cut;               /* the input cut below this many Hz; 0 off */
  int     tx_spec;               /* in TX the spectrum shows what goes out */
  /* STEREO RX: two antennas on L and R of one clock (core/diversity.c) */
  int     div_mode;              /* 0 Auto, 1 MRC, 2 Null, 3 Manual, 4 L+R, 5 A, 6 B, 7 Other */
  double  div_phase, div_ratio;  /* Manual: B against A, degrees and dB    */
  double  div_null_hz, div_null_bw;
  double  div_tc;                /* averaging, seconds                     */
  /* the SDR (win/hpsdr.c): S.source 1 = its receiver 1, 2 = receiver 2, 3 = both */
  wchar_t sdr_host[64];          /* "" = look for it in the network        */
  int     sdr_vfo;               /* the VFO decoded here: 0 A, 1 B         */
  int     sdr_hz[2], sdr_lsb[2]; /* each VFO's dial when nothing leads it  */
  int     sdr_follow[2];         /* who leads it: 0 nobody, 1 the radio's same VFO over TCI, 2 N1MM's radio 1 / 2, 3 DXLog's, from its SDR window */
  int     sdr_ant;               /* the antenna outside Stereo RX: 1 IN1, 2 IN2 */
  int     sdr_both;              /* the VFO not chosen is decoded too, in a pane of its own (PV) */
  int     sdr_stereo[2];         /* what a VFO was left in: 1 = Stereo RX (the current one: see source) */
  int     n1mm_port;             /* where N1MM's RadioInfo comes (UDP)     */
  int     dig_offs;              /* the radio's Offset in DIGL / DIGU, Hz; -1 = as TCI says */
  int     dig_mark;              /* the Offset is the mark of Settings, whatever that is */
  int     n1mm_mark;             /* N1MM's frequency is the mark (radio in FSK), not the carrier */
  int     pan_open, pan_zoom;    /* the band window: open, index into g_pan_spans */
  int     pan_x, pan_y, pan_w, pan_h;
  int     sdr_swap;              /* I and Q the other way round            */
  int     spec_dir;              /* spectrum direction: 0 auto (TCI mode), 1 normal, 2 mirrored (LSB) */
  int     rf_scale;              /* RF kHz under the audio Hz (VFO from TCI) */
  int     conf_col;              /* received letters coloured by confidence */
  /* EasyFSK box settings kept in its EEPROM (-1 = leave the box's own) */
  int     fsk_pol;               /* 0 mark = HIGH ("~0"), 1 mark = LOW ("~1") */
  int     fsk_ms[4];             /* PTT lead, PTT tail, PA lead, PA tail (ms) */
  int     deep_lex;              /* C reads calls with the callsign list (1.0.0) */
  /* AFSK from a sound card (tx_out 3) */
  wchar_t out_device[256];       /* playback device name, "" = default     */
  int     out_chan;              /* 0 L+R, 1 left only, 2 right only       */
  int     out_level_db;          /* -40..0 dBFS, the tones' peak           */
  int     afsk_ptt;              /* PTT_*                                  */
  int     ptt_com;               /* COM port for RTS / DTR PTT             */
  int     out_vac;               /* output is a virtual audio cable: it holds
                                  * audio the SDR reads only in TX, so PTT
                                  * stays VAC_HOLD_MS longer after the last
                                  * tone, also after an abort                 */
  /* WinKeyer 3.1 RTTY (tx_out 4), on the box port fsk_com */
  int     wk_diddle;             /* 0 none, 1 blanks, 2 LTRS               */
  int     wk_stop15;             /* 1.5 stop bits (else 2)                 */
  int     wk_rev, wk_fskmap, wk_usos;
  int     host_echo;     /* the transmitted text to the MMTTY host (TXM_CHAR) */
} Settings;

/* how AFSK from the sound card keys the radio */
enum { PTT_NONE = 0, PTT_RTS, PTT_DTR, PTT_RTSDTR, PTT_EASYFSK, PTT_N };

static Settings S = {
  L"", 0, 2125, 2295, 45.45, 1, 0, 1, 0, 300, 5, 2125, 170,
  SW_ATC | 1, 0, 60 | (48 << 16), 70 | (100 << 16), 2125, CW_USEDEFAULT, CW_USEDEFAULT, 1040, 520,
  1, 0, 2,                  /* 0.7.0: C to the logger by default */
  0, 0, 3, 0, L"localhost", 40001, 150, 50, 0, 0, 1, 1, 0, { 11, 11, 11 }, 0, 0, 1, 1, 1,
};

static wchar_t g_ini[MAX_PATH];

/* we make the AFSK ourselves: over TCI (1) or to a sound card (3) */
static int afsk_tx(void) { return S.tx_out == 1 || S.tx_out == 3; }
/* the EasyFSK box is in use: for FSK (2), or only for PTT and the PA
 * sequencer while the AFSK comes from the sound card (3) */
static int fsk_box_used(void) { return S.tx_out == 2 || (S.tx_out == 3 && S.afsk_ptt == PTT_EASYFSK); }
/* serial FSK (5): our own box emulator on a plain FSK port (microHAM Router
 * FSK port, 5N1.5), PTT on its RTS; it takes the same fsk_* calls as the box */
static int fsk_serial(void) { return S.tx_out == 5; }
static int fsk_text(void) { return S.tx_out == 2 || S.tx_out == 5; }   /* our text via fsk_write */
static int box_port_used(void) { return fsk_box_used() || S.tx_out == 4 || fsk_serial(); }
static int fsk_keyer(void) { return S.tx_out == 2 || S.tx_out == 4 || fsk_serial(); }   /* FSK keyed from our text */

static void ini_path(void) {
  /* ionotty.ini beside the EXE, whatever the EXE is called (it may be
   * renamed MMTTY.EXE for a host that insists on that name) */
  GetModuleFileNameW(NULL, g_ini, MAX_PATH);
  wchar_t *sl = wcsrchr(g_ini, L'\\');
  if (sl) sl[1] = 0; else g_ini[0] = 0;
  wcscat(g_ini, L"ionotty.ini");
}

/* settings of the program's earlier name (RTTYX 0.1–0.4): read once from
 * rttyx.ini, then saved to ionotty.ini */
static const wchar_t *g_sec = L"ionotty";
static const wchar_t *const SDR_KEY[2][3] = { { L"sdr_freq_a", L"sdr_lsb_a", L"sdr_follow_a" },
                                              { L"sdr_freq_b", L"sdr_lsb_b", L"sdr_follow_b" } };
static wchar_t g_ini_new[MAX_PATH];
static void ini_migrate_begin(void) {
  if (GetFileAttributesW(g_ini) != INVALID_FILE_ATTRIBUTES) return;
  wchar_t old[MAX_PATH];
  wcscpy(old, g_ini);
  wchar_t *sl = wcsrchr(old, L'\\');
  if (sl) sl[1] = 0; else old[0] = 0;
  wcscat(old, L"rttyx.ini");
  if (GetFileAttributesW(old) == INVALID_FILE_ATTRIBUTES) return;
  wcscpy(g_ini_new, g_ini);
  wcscpy(g_ini, old);
  g_sec = L"rttyx";
}
static void ini_migrate_end(void) {
  if (!g_ini_new[0]) return;
  wcscpy(g_ini, g_ini_new);
  g_sec = L"ionotty";
}

static double ini_get_d(const wchar_t *k, double def) {
  wchar_t b[64];
  GetPrivateProfileStringW(g_sec, k, L"", b, 64, g_ini);
  return b[0] ? _wtof(b) : def;
}
static int ini_get_i(const wchar_t *k, int def) {
  return (int)GetPrivateProfileIntW(g_sec, k, def, g_ini);
}
static void ini_set_d(const wchar_t *k, double v) {
  wchar_t b[64];
  swprintf(b, 64, L"%.2f", v);
  WritePrivateProfileStringW(g_sec, k, b, g_ini);
}
static void ini_set_i(const wchar_t *k, int v) {
  wchar_t b[32];
  swprintf(b, 32, L"%d", v);
  WritePrivateProfileStringW(g_sec, k, b, g_ini);
}
/* a value that may be unset: empty in the ini = -1 (GetPrivateProfileInt
 * cannot read negatives) */
static int ini_get_opt(const wchar_t *k, int lo, int hi) {
  wchar_t b[32];
  GetPrivateProfileStringW(g_sec, k, L"", b, 32, g_ini);
  if (!b[0]) return -1;
  const int v = _wtoi(b);
  return v < lo || v > hi ? -1 : v;
}
static void ini_set_opt(const wchar_t *k, int v) {
  wchar_t b[32] = L"";
  if (v >= 0) swprintf(b, 32, L"%d", v);
  WritePrivateProfileStringW(g_sec, k, b, g_ini);
}
static const wchar_t *const FSK_MS_KEY[4] = { L"fsk_ptt_lead_ms", L"fsk_ptt_tail_ms", L"fsk_pa_lead_ms", L"fsk_pa_tail_ms" };

static void settings_load(void) {
  GetPrivateProfileStringW(g_sec, L"device", L"", S.device, 256, g_ini);
  S.source = ini_get_i(L"source", S.source);
  S.mark   = ini_get_d(L"mark", S.mark);
  S.space  = ini_get_d(L"space", S.space);
  S.baud   = ini_get_d(L"baud", S.baud);
  S.afc    = ini_get_i(L"afc", S.afc);
  S.rev    = ini_get_i(L"rev", S.rev);
  S.uos    = ini_get_i(L"uos", S.uos);
  S.sq     = ini_get_i(L"sq", S.sq);
  S.wf     = ini_get_i(L"waterfall", S.wf);
  S.span   = ini_get_i(L"span", S.span);
  S.agc    = ini_get_i(L"spectrum_agc", S.agc);
  S.sqlvl  = ini_get_i(L"sqlvl", S.sqlvl);
  S.win_x  = ini_get_i(L"x", S.win_x);
  S.win_y  = ini_get_i(L"y", S.win_y);
  S.win_w  = ini_get_i(L"w", S.win_w);
  S.win_h  = ini_get_i(L"h", S.win_h);
  S.scp_on = ini_get_i(L"scp", S.scp_on);
  S.sugg_to_app = ini_get_i(L"scp_to_logger", S.sugg_to_app);
  S.to_app = ini_get_i(L"logger_decoder", S.to_app);
  if (S.to_app < 0 || S.to_app > 4) S.to_app = 0;
  S.deep_on = ini_get_i(L"decoder_c", S.deep_on);
  S.deep_mode = ini_get_i(L"decoder_c_mode", S.deep_mode) ? 1 : 0;
  S.deep_lex = ini_get_i(L"decoder_c_lex", 1) ? 1 : 0;
  S.show_tx = ini_get_i(L"show_tx_bar", S.show_tx) != 0;
  S.show_ctl = ini_get_i(L"show_controls_bar", S.show_ctl) != 0;
  S.show_spec = ini_get_i(L"show_spectrum", S.show_spec) != 0;
  S.dec_a = ini_get_i(L"decoder_a", S.dec_a) != 0;
  S.dec_b = ini_get_i(L"decoder_b", S.dec_b) != 0;
  S.dxl_on = ini_get_i(L"dxlog_udp", 1) != 0;
  S.dxl_port = ini_get_i(L"dxlog_udp_port", 52060);
  if (S.dxl_port < 1025 || S.dxl_port > 65535) S.dxl_port = 52060;
  GetPrivateProfileStringW(g_sec, L"dxlog_udp_host", L"127.0.0.1", S.dxl_host, 64, g_ini);
  S.dxw_on = ini_get_i(L"dxlog_waterfall", 1) != 0;
  S.dxw_port = ini_get_i(L"dxlog_waterfall_port", 52064);
  if (S.dxw_port < 1025 || S.dxw_port > 65535) S.dxw_port = 52064;
  S.dxw_port_b = ini_get_i(L"dxlog_waterfall_port_b", 52069);
  if (S.dxw_port_b < 1025 || S.dxw_port_b > 65535) S.dxw_port_b = 52069;
  {
    static const wchar_t *on[3] = { L"udp_a", L"udp_b", L"udp_c" }, *po[3] = { L"udp_a_port", L"udp_b_port", L"udp_c_port" };
    static const int def[3] = { 52062, 52063, 52061 };
    for (int k = 0; k < 3; k++) {
      S.dxp_on[k] = ini_get_i(on[k], 0) != 0;
      S.dxp_port[k] = ini_get_i(po[k], def[k]);
      if (S.dxp_port[k] < 1025 || S.dxp_port[k] > 65535) S.dxp_port[k] = def[k];
    }
  }
  /* 0.9.0: DeepRTTY (C) becomes the logger's decoder once, also for older
   * settings; later choices stay */
  if (!ini_get_i(L"default_c_090", 0)) { S.to_app = 2; S.deep_on = 1; }
  S.fsize[0] = ini_get_i(L"font_a", S.fsize[0]);
  S.fsize[1] = ini_get_i(L"font_b", S.fsize[1]);
  S.fsize[2] = ini_get_i(L"font_c", S.fsize[2]);
  S.fsize[3] = ini_get_i(L"font_vfo", S.fsize[0]);
  for (int i = 0; i < 4; i++) if (S.fsize[i] < 7 || S.fsize[i] > 36) S.fsize[i] = 11;
  S.rx_in = ini_get_i(L"rx_input", S.rx_in);
  if (S.rx_in < 0 || S.rx_in > 2) S.rx_in = 0;
  GetPrivateProfileStringW(g_sec, L"sdr_host", L"", S.sdr_host, 64, g_ini);
  S.sdr_vfo = ini_get_i(L"sdr_vfo", 0) == 1;
  for (int v = 0; v < 2; v++) {
    S.sdr_hz[v] = ini_get_i(SDR_KEY[v][0], 14085000);
    if (S.sdr_hz[v] < SDR_HZ_MIN || S.sdr_hz[v] > SDR_HZ_MAX) S.sdr_hz[v] = 14085000;
    S.sdr_lsb[v] = ini_get_i(SDR_KEY[v][1], 1) != 0;
    S.sdr_follow[v] = ini_get_i(SDR_KEY[v][2], 0);
    if (S.sdr_follow[v] < 0 || S.sdr_follow[v] > 3) S.sdr_follow[v] = 0;
  }
  S.sdr_ant = ini_get_i(L"sdr_antenna", S.source == 2 ? 2 : 1) == 2 ? 2 : 1;
  S.sdr_both = ini_get_i(L"sdr_other_vfo", 0) != 0;
  S.dxp_on[3] = ini_get_i(L"udp_other_vfo", 1) != 0;
  S.dxp_port[3] = ini_get_i(L"udp_other_vfo_port", 52068);
  if (S.dxp_port[3] < 1025 || S.dxp_port[3] > 65535) S.dxp_port[3] = 52068;
  S.sdr_stereo[0] = ini_get_i(L"sdr_stereo_a", 0) != 0;
  S.sdr_stereo[1] = ini_get_i(L"sdr_stereo_b", 0) != 0;
  S.n1mm_port = ini_get_i(L"n1mm_port", N1MM_PORT);
  if (S.n1mm_port < 1025 || S.n1mm_port > 65535) S.n1mm_port = N1MM_PORT;
  S.dig_offs = ini_get_i(L"radio_dig_offset", -1);
  if (S.dig_offs < -1 || S.dig_offs > 4000) S.dig_offs = -1;
  S.dig_mark = ini_get_i(L"radio_dig_offset_is_mark", 0) != 0;
  S.n1mm_mark = ini_get_i(L"n1mm_freq_is_mark", 0) != 0;
  S.sdr_swap = ini_get_i(L"sdr_swap_iq", 0) != 0;
  S.pan_open = ini_get_i(L"sdr_band_open", 0) != 0;
  S.pan_zoom = ini_get_i(L"sdr_band_zoom", 0);
  if (S.pan_zoom < 0 || S.pan_zoom > 4) S.pan_zoom = 0;
  S.pan_x = ini_get_i(L"sdr_band_x", 0);
  S.pan_y = ini_get_i(L"sdr_band_y", 0);
  S.pan_w = ini_get_i(L"sdr_band_w", 0);
  S.pan_h = ini_get_i(L"sdr_band_h", 0);
  S.tx_out = ini_get_i(L"tx_output", S.tx_out);
  if (S.tx_out < 0 || S.tx_out > 5) S.tx_out = 0;
  S.host_echo = ini_get_i(L"tx_host_echo", 1) != 0;
  S.wk_diddle = ini_get_i(L"wk_diddle", 2);
  if (S.wk_diddle < 0 || S.wk_diddle > 2) S.wk_diddle = 2;
  S.wk_stop15 = ini_get_i(L"wk_stop15", 1) != 0;
  S.wk_rev = ini_get_i(L"wk_reverse", 0) != 0;
  S.wk_fskmap = ini_get_i(L"wk_fskmap", 0) != 0;
  S.wk_usos = ini_get_i(L"wk_usos", 1) != 0;
  GetPrivateProfileStringW(g_sec, L"out_device", L"", S.out_device, 256, g_ini);
  S.out_chan = ini_get_i(L"out_channel", 0);
  if (S.out_chan < 0 || S.out_chan > 2) S.out_chan = 0;
  {
    const int lv = ini_get_opt(L"out_level_db_neg", 0, 40);   /* stored as a positive number */
    S.out_level_db = lv < 0 ? -6 : -lv;
  }
  S.afsk_ptt = ini_get_i(L"afsk_ptt", PTT_NONE);
  if (S.afsk_ptt < 0 || S.afsk_ptt >= PTT_N) S.afsk_ptt = PTT_NONE;
  S.ptt_com = ini_get_i(L"ptt_com", 1);
  S.out_vac = ini_get_i(L"out_vac", 0) != 0;
  if (S.ptt_com < 1 || S.ptt_com > 32) S.ptt_com = 1;
  S.fsk_com = ini_get_i(L"fsk_com", S.fsk_com);
  S.fsk_baud = ini_get_i(L"fsk_baud", S.fsk_baud);
  S.fsk_pol = ini_get_opt(L"fsk_polarity", 0, 1);
  for (int i = 0; i < 4; i++) S.fsk_ms[i] = ini_get_opt(FSK_MS_KEY[i], 0, 9999);
  GetPrivateProfileStringW(g_sec, L"tci_host", S.tci_host, S.tci_host, 128, g_ini);
  S.tci_port = ini_get_i(L"tci_port", S.tci_port);
  S.tx_lead_ms = ini_get_i(L"tx_lead_ms", S.tx_lead_ms);
  S.tx_tail_ms = ini_get_i(L"tx_tail_ms", S.tx_tail_ms);
  /* PTT lead / tail: at least 30 ms of silence (the relays switch without RF) */
  if (S.tx_lead_ms < TX_LEADTAIL_MIN) S.tx_lead_ms = TX_LEADTAIL_MIN;
  if (S.tx_tail_ms < TX_LEADTAIL_MIN) S.tx_tail_ms = TX_LEADTAIL_MIN;
  if (S.tx_lead_ms > 3000) S.tx_lead_ms = 3000;
  if (S.tx_tail_ms > 3000) S.tx_tail_ms = 3000;
  S.db_scp = ini_get_i(L"db_scp", 1) != 0;
  S.db_cty = ini_get_i(L"db_cty", 1) != 0;
  S.db_lotw = ini_get_i(L"db_lotw", 0) != 0;
  S.db_hist = ini_get_i(L"db_history", 0) != 0;
  S.db_lotw_days = ini_get_i(L"db_lotw_days", 730);
  if (S.db_lotw_days < 0 || S.db_lotw_days > 36500) S.db_lotw_days = 730;
  GetPrivateProfileStringW(g_sec, L"db_history_file", L"", S.db_hist_path, MAX_PATH, g_ini);
  S.db_ask = ini_get_i(L"db_ask_update", 1) != 0;
  S.db_ask_days = ini_get_i(L"db_ask_days", 7);
  S.topmost = ini_get_i(L"always_on_top", 0) != 0;
  S.dark = ini_get_i(L"dark_mode", 0) != 0;
  S.theme = ini_get_i(L"ui_theme", 1) ? 1 : 0;
  S.wf_pal = ini_get_i(L"waterfall_palette", 0);
  if (S.wf_pal < 0 || S.wf_pal > 7) S.wf_pal = 0;
  if (S.db_ask_days < 1 || S.db_ask_days > 365) S.db_ask_days = 7;
  S.mark_preset = ini_get_i(L"mark_preset", (int)(S.mark + 0.5));
  if (S.mark_preset <= 100 || S.mark_preset >= 3000) S.mark_preset = 2125;
  S.click_tune = ini_get_i(L"click_tune", 1) != 0;
  S.low_cut = ini_get_i(L"low_cut", LOW_CUT_HZ);
  if (S.low_cut < 0 || S.low_cut > 1000) S.low_cut = LOW_CUT_HZ;
  S.tx_spec = ini_get_i(L"tx_spectrum", 1) != 0;
  S.div_mode = ini_get_i(L"div_mode", 0);
  if (S.div_mode < 0 || S.div_mode > 7) S.div_mode = 0;
  S.div_phase = ini_get_d(L"div_phase", 0.0);
  S.div_ratio = ini_get_d(L"div_ratio", 0.0);
  S.div_null_hz = ini_get_d(L"div_null_hz", 1500.0);
  S.div_null_bw = ini_get_d(L"div_null_bw", 100.0);
  S.div_tc = ini_get_d(L"div_tc", 1.0);
  if (S.div_tc < 0.2 || S.div_tc > 10) S.div_tc = 1.0;
  if (S.source < 0 || S.source > 3) S.source = 0;
  S.spec_dir = ini_get_i(L"spectrum_dir", 0);
  S.rf_scale = ini_get_i(L"rf_scale", 0) != 0;
  S.conf_col = ini_get_i(L"confidence_colours", 1) != 0;
  if (S.spec_dir < 0 || S.spec_dir > 2) S.spec_dir = 0;
  S.spec_h[0] = ini_get_i(L"spectrum_h", 0);
  S.spec_h[1] = ini_get_i(L"spectrum_wf_h", 0);
  {
    static const wchar_t *hk[4] = { L"pane_a_h", L"pane_b_h", L"pane_c_h", L"pane_vfo_h" }, *wk[4] = { L"pane_a_w", L"pane_b_w", L"pane_c_w", L"pane_vfo_w" };
    for (int k = 0; k < 4; k++) { S.pane_h[k] = ini_get_i(hk[k], 0); S.pane_w[k] = ini_get_i(wk[k], 0); }
  }
  for (int i = 0; i < 2; i++) if (S.spec_h[i] < 0 || S.spec_h[i] > 4000) S.spec_h[i] = 0;
  for (int k = 0; k < 4; k++) {
    if (S.pane_h[k] < 0 || S.pane_h[k] > 10000) S.pane_h[k] = 0;
    if (S.pane_w[k] < 0 || S.pane_w[k] > 10000) S.pane_w[k] = 0;
  }
}

static void settings_save(void) {
  WritePrivateProfileStringW(g_sec, L"device", S.device, g_ini);
  ini_set_i(L"source", S.source);
  ini_set_d(L"mark", S.mark);
  ini_set_d(L"space", S.space);
  ini_set_d(L"baud", S.baud);
  ini_set_i(L"afc", S.afc);
  ini_set_i(L"rev", S.rev);
  ini_set_i(L"uos", S.uos);
  ini_set_i(L"sq", S.sq);
  ini_set_i(L"waterfall", S.wf);
  ini_set_i(L"span", S.span);
  ini_set_i(L"spectrum_agc", S.agc);
  ini_set_i(L"sqlvl", S.sqlvl);
  ini_set_i(L"x", S.win_x);
  ini_set_i(L"y", S.win_y);
  ini_set_i(L"w", S.win_w);
  ini_set_i(L"h", S.win_h);
  ini_set_i(L"scp", S.scp_on);
  ini_set_i(L"scp_to_logger", S.sugg_to_app);
  ini_set_i(L"logger_decoder", S.to_app);
  ini_set_i(L"decoder_c", S.deep_on);
  ini_set_i(L"decoder_c_mode", S.deep_mode);
  ini_set_i(L"decoder_c_lex", S.deep_lex);
  ini_set_i(L"show_tx_bar", S.show_tx);
  ini_set_i(L"show_controls_bar", S.show_ctl);
  ini_set_i(L"show_spectrum", S.show_spec);
  ini_set_i(L"decoder_a", S.dec_a);
  ini_set_i(L"decoder_b", S.dec_b);
  ini_set_i(L"dxlog_udp", S.dxl_on);
  ini_set_i(L"dxlog_udp_port", S.dxl_port);
  ini_set_i(L"dxlog_waterfall", S.dxw_on);
  ini_set_i(L"dxlog_waterfall_port", S.dxw_port);
  ini_set_i(L"dxlog_waterfall_port_b", S.dxw_port_b);
  ini_set_i(L"default_c_090", 1);
  {
    static const wchar_t *on[3] = { L"udp_a", L"udp_b", L"udp_c" }, *po[3] = { L"udp_a_port", L"udp_b_port", L"udp_c_port" };
    for (int k = 0; k < 3; k++) { ini_set_i(on[k], S.dxp_on[k]); ini_set_i(po[k], S.dxp_port[k]); }
  }
  WritePrivateProfileStringW(g_sec, L"dxlog_udp_host", S.dxl_host, g_ini);
  ini_set_i(L"font_a", S.fsize[0]);
  ini_set_i(L"font_b", S.fsize[1]);
  ini_set_i(L"font_c", S.fsize[2]);
  ini_set_i(L"font_vfo", S.fsize[3]);
  ini_set_i(L"rx_input", S.rx_in);
  WritePrivateProfileStringW(g_sec, L"sdr_host", S.sdr_host, g_ini);
  ini_set_i(L"sdr_vfo", S.sdr_vfo);
  ini_set_i(L"sdr_antenna", S.sdr_ant);
  ini_set_i(L"sdr_other_vfo", S.sdr_both);
  ini_set_i(L"udp_other_vfo", S.dxp_on[3]);
  ini_set_i(L"udp_other_vfo_port", S.dxp_port[3]);
  ini_set_i(L"sdr_stereo_a", S.sdr_vfo == 0 ? S.source == 3 : S.sdr_stereo[0]);
  ini_set_i(L"sdr_stereo_b", S.sdr_vfo == 1 ? S.source == 3 : S.sdr_stereo[1]);
  ini_set_i(L"n1mm_port", S.n1mm_port);
  ini_set_i(L"n1mm_freq_is_mark", S.n1mm_mark);
  ini_set_i(L"radio_dig_offset", S.dig_offs);
  ini_set_i(L"radio_dig_offset_is_mark", S.dig_mark);
  for (int v = 0; v < 2; v++) {
    ini_set_i(SDR_KEY[v][0], S.sdr_hz[v]);
    ini_set_i(SDR_KEY[v][1], S.sdr_lsb[v]);
    ini_set_i(SDR_KEY[v][2], S.sdr_follow[v]);
  }
  ini_set_i(L"sdr_swap_iq", S.sdr_swap);
  ini_set_i(L"sdr_band_open", S.pan_open);
  ini_set_i(L"sdr_band_zoom", S.pan_zoom);
  ini_set_i(L"sdr_band_x", S.pan_x);
  ini_set_i(L"sdr_band_y", S.pan_y);
  ini_set_i(L"sdr_band_w", S.pan_w);
  ini_set_i(L"sdr_band_h", S.pan_h);
  ini_set_i(L"tx_output", S.tx_out);
  ini_set_i(L"tx_host_echo", S.host_echo);
  WritePrivateProfileStringW(g_sec, L"out_device", S.out_device, g_ini);
  ini_set_i(L"out_channel", S.out_chan);
  ini_set_i(L"out_level_db_neg", -S.out_level_db);
  ini_set_i(L"afsk_ptt", S.afsk_ptt);
  ini_set_i(L"ptt_com", S.ptt_com);
  ini_set_i(L"out_vac", S.out_vac);
  ini_set_i(L"wk_diddle", S.wk_diddle);
  ini_set_i(L"wk_stop15", S.wk_stop15);
  ini_set_i(L"wk_reverse", S.wk_rev);
  ini_set_i(L"wk_fskmap", S.wk_fskmap);
  ini_set_i(L"wk_usos", S.wk_usos);
  ini_set_i(L"fsk_com", S.fsk_com);
  ini_set_i(L"fsk_baud", S.fsk_baud);
  ini_set_opt(L"fsk_polarity", S.fsk_pol);
  for (int i = 0; i < 4; i++) ini_set_opt(FSK_MS_KEY[i], S.fsk_ms[i]);
  WritePrivateProfileStringW(g_sec, L"tci_host", S.tci_host, g_ini);
  ini_set_i(L"tci_port", S.tci_port);
  ini_set_i(L"tx_lead_ms", S.tx_lead_ms);
  ini_set_i(L"tx_tail_ms", S.tx_tail_ms);
  ini_set_i(L"db_scp", S.db_scp);
  ini_set_i(L"db_cty", S.db_cty);
  ini_set_i(L"db_lotw", S.db_lotw);
  ini_set_i(L"db_history", S.db_hist);
  ini_set_i(L"db_lotw_days", S.db_lotw_days);
  WritePrivateProfileStringW(g_sec, L"db_history_file", S.db_hist_path, g_ini);
  ini_set_i(L"db_ask_update", S.db_ask);
  ini_set_i(L"db_ask_days", S.db_ask_days);
  ini_set_i(L"always_on_top", S.topmost);
  ini_set_i(L"dark_mode", S.dark);
  ini_set_i(L"ui_theme", S.theme);
  ini_set_i(L"waterfall_palette", S.wf_pal);
  ini_set_i(L"mark_preset", S.mark_preset);
  ini_set_i(L"click_tune", S.click_tune);
  ini_set_i(L"low_cut", S.low_cut);
  ini_set_i(L"tx_spectrum", S.tx_spec);
  ini_set_i(L"div_mode", S.div_mode);
  ini_set_d(L"div_phase", S.div_phase);
  ini_set_d(L"div_ratio", S.div_ratio);
  ini_set_d(L"div_null_hz", S.div_null_hz);
  ini_set_d(L"div_null_bw", S.div_null_bw);
  ini_set_d(L"div_tc", S.div_tc);
  ini_set_i(L"spectrum_dir", S.spec_dir);
  ini_set_i(L"rf_scale", S.rf_scale);
  ini_set_i(L"confidence_colours", S.conf_col);
  ini_set_i(L"spectrum_h", S.spec_h[0]);
  ini_set_i(L"spectrum_wf_h", S.spec_h[1]);
  {
    static const wchar_t *hk[4] = { L"pane_a_h", L"pane_b_h", L"pane_c_h", L"pane_vfo_h" }, *wk[4] = { L"pane_a_w", L"pane_b_w", L"pane_c_w", L"pane_vfo_w" };
    for (int k = 0; k < 4; k++) { ini_set_i(hk[k], S.pane_h[k]); ini_set_i(wk[k], S.pane_w[k]); }
  }
}

/* ---- DSP (audio thread) ---------------------------------------------------- */

static CRITICAL_SECTION g_lock;
static Front    *g_front;
/* two decoders on the same audio (0.4.0):
 *   A: per-tone likelihood slicer (ML), best fit timing — strong in noise,
 *      QRM and slow fading;
 *   B: ATC slicer (MMTTY-like) with timing-marginal (Bayes) bits — holds up
 *      in flutter and multipath, where A's tone tracking falls behind. */
#define NDEC 2
#define NPANE 4          /* A, B, C (DeepRTTY, 0.6.0) and PV              */
#define PV    3          /* the SDR's other VFO                            */
static RttyDec  *g_dec[NDEC];
static Chan     *g_chan;            /* the SDR's other VFO: decoder A, for the tuning and where C can't run */
static RttyParams g_chan_p;
/* a receiver's spectra as the audio thread makes them (g_lock) */
#define ZB_MAX 4096
typedef struct {
  Spectrum *spec;
  float     bins[SPEC_N / 2];
  int       bins_new;
  ZoomFft  *zoom;                     float     zb[ZB_MAX];
  int       zb_n, zb_new;
  double    zb_f0, zb_df;
} VisIn;
static VisIn     g_vi[2];           /* what is heard here; the SDR's other VFO */
static LowCut    g_lowcut;          /* on the receiver's audio, before everything */
static RttyChar  g_ring[NPANE][4096];
static unsigned  g_rhead[NPANE], g_rtail[NPANE];
static float     g_peak;
static int       g_tx;              /* host keyed "TX": decoding paused  */
/* TX on the spectrum: while set, the spectrum, waterfall, zoom and XY
 * scope are fed what we transmit (txmon_push), not the receiver */
static volatile LONG g_txmon;
static int       g_overflow;
/* XY tuning scope (0.5.1): the audio through a mark and a space band-pass
 * (two cascaded RBJ biquads each); X = mark, Y = space, like MMTTY's
 * "XY scope": a tuned signal draws a '+' cross, mistuning tilts it. */
typedef struct { double b0, b1, b2, a1, a2, z1[2], z2[2]; int ns; } Bp2;
static Bp2       g_bpm, g_bps, g_bpr;   /* mark, space, wide reference */
static float     g_xy_gref = 1.0f;     /* reference filter's gain at the tones */
#define XY_N 2048
static float     g_xy[XY_N][3];
static unsigned  g_xyhead;
static unsigned  g_xycnt;              /* samples written, ever (0.11.0) */
static void bp_set(Bp2 *f, double fc, double bw, int ns) {
  f->ns = ns;
  const double w0 = 2.0 * M_PI * fc / AUDIO_FS, q = fc / bw, al = sin(w0) / (2.0 * q);
  const double a0 = 1.0 + al;
  f->b0 = al / a0; f->b1 = 0; f->b2 = -al / a0;
  f->a1 = -2.0 * cos(w0) / a0; f->a2 = (1.0 - al) / a0;
  memset(f->z1, 0, sizeof f->z1); memset(f->z2, 0, sizeof f->z2);
}
static float bp_run(Bp2 *f, float x) {
  double v = x;
  for (int k = 0; k < f->ns; k++) {    /* transposed direct form II */
    const double y = f->b0 * v + f->z1[k];
    f->z1[k] = f->b1 * v - f->a1 * y + f->z2[k];
    f->z2[k] = f->b2 * v - f->a2 * y;
    v = y;
  }
  return (float)v;
}

/* decoder C: fed here, run on its own thread (deep_thread) */
#ifdef IONOTTY_DEEP
typedef struct { DeepDec *d; unsigned gen; int busy; } DeepRun;   /* busy: its worker has a window */
static DeepRun   g_dc[2];           /* the main one, the SDR's other VFO's */
static DeepLex  *g_lex;             /* the callsign list as C reads it (1.0.0) */
/* tools/decode_wav on 70 channels of contest recordings (1.0.0): tau 4 nats,
 * up to 2 characters, calls copied twice here 2 nats more likely */
static void deep_drop(int k) {
  if (g_dc[k].d) deep_free(g_dc[k].d);
  memset(&g_dc[k], 0, sizeof g_dc[k]);
}
/* Decoder C number k anew for the current S (g_lock held): its state, as g_deep_state */
static int deep_make(int k) {
  static unsigned gen;
  deep_drop(k);
  if (deep_net_error()) return 3;
  if (fabs(S.baud - 45.45) > 3.0 || fabs(fabs(S.space - S.mark) - 170.0) > 15.0) return 2;   /* all the model reads */
  /* fast: 6-s windows every 0.25 s, edge guard 0.25 s, text ~0.9 s
   * late, ~15 % of a core with AVX2; low CPU: 8-s windows every 2 s,
   * ~3.6 s late, ~2 %. 1.0.1: was 0.5 s / 0.5 s (~1.45 s): set1 the
   * same copy, set2 CER 14.0 -> 14.4 %, calls 177/270 both. */
  DeepDec *d = deep_new(AUDIO_FS, S.mark, S.space, S.rev, S.deep_mode ? 2.0 : 0.25);
  if (!d) return 3;
  deep_set_window(d, S.deep_mode ? 8.0 : 6.0, 0.25);
  if (S.deep_lex) deep_set_lexicon(d, g_lex, 4.0, 2, 2.0);
  g_dc[k].d = d;
  g_dc[k].gen = ++gen;
  return 1;
}
#endif
static int       g_deep_state;      /* 0 off, 1 running, 2 not 45.45/170, 3 no network */

static double capture_hz(void) { return S.afc ? 60.0 : 20.0; }

/* STEREO RX: the combiner, built with the chain, fed in on_audio (g_lock) */
#ifdef IONOTTY_DIV
static Div *g_div;
static const DivMode g_div_modes[8] = { DIV_AUTO, DIV_MRC, DIV_NULL, DIV_MANUAL, DIV_SUM, DIV_L, DIV_R, DIV_OTHER };
static void div_apply_locked(void) {
  if (!g_div) g_div = div_new(AUDIO_FS);
  if (!g_div) return;
  div_set_tones(g_div, S.mark, S.space, S.baud);
  div_set_tc(g_div, S.div_tc);
  div_set_null(g_div, S.div_null_hz, S.div_null_bw);
  div_set_manual(g_div, S.div_phase, S.div_ratio);
  div_set_mode(g_div, g_div_modes[S.div_mode]);
}
#endif

/* The other VFO's chain; swap: the VFOs have just changed places (caller holds g_lock). */
#ifdef IONOTTY_DIV
static Div *g_div2;
#endif
static void zoom_rebuild_locked(void);
static void chan_rebuild_locked(int swap) {
#ifdef IONOTTY_DEEP
  /* At a change of VFO the two Cs change places: each keeps the station it
   * reads, and its text goes on without the 6 s a new one needs to fill. */
  if (swap && g_dc[0].d && g_dc[1].d) {
    const DeepRun t = g_dc[0];
    g_dc[0] = g_dc[1];
    g_dc[1] = t;
  } else if (S.sdr_both) deep_make(1);
  else deep_drop(1);
#endif
  chan_free(g_chan);
  g_chan = S.sdr_both ? chan_new(&g_chan_p, AUDIO_FS, S.mark, S.space, S.low_cut) : NULL;
  if (swap && S.sdr_both) {
    const VisIn t = g_vi[0];                   /* the spectra too: each goes on in its DXLog window */
    g_vi[0] = g_vi[1];
    g_vi[1] = t;
  } else zoom_rebuild_locked();
  g_rtail[PV] = g_rhead[PV];                 /* what waits is the VFO before */
#ifdef IONOTTY_DIV
  if (!g_div2 && S.sdr_both) g_div2 = div_new(AUDIO_FS);
  /* the combiners change places too: what one has learnt of its VFO's antennas
   * still holds, unless that VFO was on one antenna */
  const int keep = swap && S.sdr_both && g_div && g_div2;
  if (keep) {
    Div *t = g_div;
    g_div = g_div2;
    g_div2 = t;
    div_apply_locked();
  }
  if (g_div && swap && !(keep && S.sdr_stereo[S.sdr_vfo])) div_reset(g_div);
  if (g_div2) {
    div_set_tones(g_div2, S.mark, S.space, S.baud);
    div_set_tc(g_div2, S.div_tc);
    div_set_mode(g_div2, DIV_AUTO);
    if (!(keep && S.sdr_stereo[!S.sdr_vfo])) div_reset(g_div2);
  }
#endif
}

static void zoom_rebuild_locked(void);
/* Rebuild the chain for the current S (caller holds g_lock). */
static void dsp_rebuild_locked(void) {
  if (g_front) front_free(g_front);
  for (int i = 0; i < NDEC; i++) if (g_dec[i]) rtty_free(g_dec[i]);
  const double shift = fabs(S.space - S.mark);
  g_front = front_new(AUDIO_FS, S.mark, S.space, front_min_rate(shift, capture_hz()));
  lowcut_set(&g_lowcut, AUDIO_FS, lowcut_for(S.low_cut, S.mark, S.space, capture_hz()));
  {
    /* narrow tone filters, so mistuning shortens the arms; the scale
     * comes from a wide filter over the pair, so it does not follow */
    double bw = S.baud;
    if (bw > shift * 0.5) bw = shift * 0.5;
    if (bw < 30) bw = 30;
    bp_set(&g_bpm, S.mark, bw, 2);
    bp_set(&g_bps, S.space, bw, 2);
    const double bwr = shift + 4.0 * S.baud;
    bp_set(&g_bpr, 0.5 * (S.mark + S.space), bwr, 1);
    g_xy_gref = (float)(1.0 / sqrt(1.0 + (shift / bwr) * (shift / bwr)));
  }
  RttyParams p;
  memset(&p, 0, sizeof p);
  /* MMTTY mode: the host/operator tunes the pair; soft frame sync with
   * a flywheel; the pair-quality + presence squelch (0.2.0) */
  p.tuned = 1;
  p.afc = S.afc;
  p.sync = 1;
  p.ml = 1;          /* per-tone likelihood slicer (0.3.0)               */
  p.sq_llr = 5.0;    /* squelch on the characters' bit certainty …       */
  p.sq_q = 2.5;      /* … and on the pair standing above the noise       */
  p.rate = front_out_rate(g_front);
  p.baud = S.baud;
  p.shift = shift;
  p.capture_hz = capture_hz();
  p.uos = S.uos;
  p.raw = 1;
  p.rev = S.rev;
  g_dec[0] = rtty_new(&p);
  g_chan_p = p;
  chan_rebuild_locked(0);
  /* B: ATC slicer, Bayes timing; its squelch on ATC's own LLR scale */
  p.ml = 0;
  p.bayes = 1;
  p.sq_llr = 2.0;
  g_dec[1] = rtty_new(&p);
  zoom_rebuild_locked();
#ifdef IONOTTY_DIV
  div_apply_locked();
#endif
#ifdef IONOTTY_DEEP
  /* C: the model reads 45.45 Bd and a 170 Hz shift only */
  deep_drop(0);
  g_deep_state = S.deep_on ? deep_make(0) : 0;
#endif
}

/* fine spectrum of the shown span (0.5.5); NULL at the full 0..3 kHz view */
static void zoom_rebuild_locked(void) {
  for (int k = 0; k < 2; k++) {
    if (g_vi[k].zoom) zoom_free(g_vi[k].zoom);
    g_vi[k].zoom = NULL;
    g_vi[k].zb_new = 0;
  }
  if (!S.span) return;
  double c = 0.5 * (S.mark + S.space);
  if (c - 0.5 * S.span < 0) c = 0.5 * S.span;    /* as view_f0() clamps */
  for (int k = 0; k < 2; k++) if (!k || S.sdr_both) g_vi[k].zoom = zoom_new(AUDIO_FS, c, S.span);
}
static void zoom_rebuild(void) {
  EnterCriticalSection(&g_lock);
  zoom_rebuild_locked();
  LeaveCriticalSection(&g_lock);
}

static void dsp_rebuild(void) {
  EnterCriticalSection(&g_lock);
  dsp_rebuild_locked();
  LeaveCriticalSection(&g_lock);
}

#define RING_N (sizeof g_ring[0] / sizeof g_ring[0][0])
static void ring_put(int k, const RttyChar *c) {
  unsigned next = (g_rhead[k] + 1) % RING_N;
  if (next == g_rtail[k]) return;       /* full: drop */
  g_ring[k][g_rhead[k]] = *c;
  g_rhead[k] = next;
}

#ifdef IONOTTY_DEEP
/* Decoder C's worker: a 12-s window every 4 s through the network
 * (≈0.1 s with AVX2), outside the audio lock; the merge back under it,
 * dropped if the chain was rebuilt meanwhile (retune, Rev, …). Worker 1
 * does the SDR's other VFO, after the main one where the PC is short of time. */
static volatile LONG g_deep_quit;
static DWORD WINAPI deep_thread(LPVOID arg) {
  const int me = arg != NULL;
  static float wins[2][DEEP_WINDOW];
  float *const win = wins[me];
  DWORD sum = 0, cnt = 0, t_log = 0;
  if (me) SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
  RttyChar out[1024];
  while (!g_deep_quit) {
    int64_t start; uint32_t idx; unsigned gen = 0; int got = 0, wl = 0;
    EnterCriticalSection(&g_lock);
    DeepRun *c = &g_dc[me];       /* busy: just swapped, the other worker still has its last window */
    if (c->d && !c->busy && deep_take(c->d, win, &start, &idx)) { got = c->busy = 1; gen = c->gen; wl = deep_window_len(c->d); }
    LeaveCriticalSection(&g_lock);
    if (!got) { Sleep(10); continue; }
    const DWORD t0 = GetTickCount();
    DeepTokens *t = deep_infer(win, wl, start, idx);
    {                     /* 0.8.2: does this PC keep up? (to the Settings log) */
      sum += GetTickCount() - t0;
      if (++cnt >= 20) {
        const DWORD hop_ms = S.deep_mode ? 2000 : 250, avg = sum / cnt, now = GetTickCount();
        if (avg > hop_ms * 9 / 10 && now - t_log > 30000) {
          tci_log("! Dekoder C%s nestiha: okno trva %lu ms, krok je %lu ms. Text C pak chodi pozde a po davkach."
                  " Zkus Decode -> C low CPU.", me ? " na druhem VFO" : "", (unsigned long)avg, (unsigned long)hop_ms);
          t_log = now;
        }
        sum = cnt = 0;
      }
    }
    EnterCriticalSection(&g_lock);
    for (int k = 0; k < 2; k++) {
      if (!g_dc[k].d || g_dc[k].gen != gen) continue;
      g_dc[k].busy = 0;
      const int nc = t ? deep_merge(g_dc[k].d, start, t, 0.0, out, 1024) : 0;
      for (int i = 0; i < nc; i++) ring_put(k ? PV : 2, &out[i]);
    }
    LeaveCriticalSection(&g_lock);
    deep_tokens_free(t);
  }
  return 0;
}
#endif

static void vis_in(VisIn *v, const float *mono, int m) {
  if (v->zoom && zoom_feed(v->zoom, mono, m)) {
    int zn;
    const float *zb = zoom_bins(v->zoom, &zn, &v->zb_f0, &v->zb_df);
    if (zn > ZB_MAX) zn = ZB_MAX;
    memcpy(v->zb, zb, sizeof(float) * zn);
    v->zb_n = zn;
    v->zb_new = 1;
  }
  if (v->spec && spectrum_feed(v->spec, mono, m)) {
    memcpy(v->bins, spectrum_bins(v->spec), sizeof v->bins);
    v->bins_new = 1;
  }
}
/* the spectrum, the zoom and the XY scope get m samples at AUDIO_FS (g_lock held) */
static void vis_feed(const float *mono, int m) {
  for (int i = 0; i < m; i++) {
    g_xy[g_xyhead][0] = bp_run(&g_bpm, mono[i]);
    g_xy[g_xyhead][1] = bp_run(&g_bps, mono[i]);
    g_xy[g_xyhead][2] = bp_run(&g_bpr, mono[i]);
    g_xyhead = (g_xyhead + 1) % XY_N;
  }
  g_xycnt += (unsigned)m;
  vis_in(&g_vi[0], mono, m);
}

/* What we transmit, to the spectrum (the TX threads, or the main thread
 * for EasyFSK): n mono samples at rate, times scale, taken to AUDIO_FS by
 * a windowed sinc (16 taps). Linear interpolation folded the tones'
 * images (12 kS/s - 2125 Hz …) back in as ghosts near 1.2 kHz. One source
 * sends at a time; st keeps the resampler's place (TXM_H samples late). */
#define TXM_H 8
typedef struct { double pos; float hist[2 * TXM_H]; } TxMon;
static void txmon_out(const float *y, int o) {
  EnterCriticalSection(&g_lock);
  if (g_txmon) vis_feed(y, o);
  LeaveCriticalSection(&g_lock);
}
static void txmon_push(TxMon *st, const float *x, int n, int rate, float scale) {
  if (!g_txmon || n <= 0 || rate <= 0) return;
  float y[1024];
  int o = 0;
  if (rate == (int)AUDIO_FS) {
    for (int i = 0; i < n; i++) {
      y[o++] = x[i] * scale;
      if (o == 1024) { txmon_out(y, o); o = 0; }
    }
    if (o) txmon_out(y, o);
    return;
  }
  const double step = rate / AUDIO_FS;
  const double fc = (step > 1.0 ? 1.0 / step : 1.0) * 0.95;
  float b[2 * TXM_H + 2048];
  while (n > 0) {
    const int len = n > 2048 ? 2048 : n;
    memcpy(b, st->hist, sizeof st->hist);
    for (int i = 0; i < len; i++) b[2 * TXM_H + i] = x[i] * scale;
    /* b[2H + i] is x[i]; an output at pos needs x[floor(pos) - H + 1 … floor(pos) + H] */
    while (st->pos < len - TXM_H) {
      const int i0 = (int)floor(st->pos);
      const double fr = st->pos - i0;
      double acc = 0;
      for (int k = -TXM_H + 1; k <= TXM_H; k++) {
        const double t = k - fr;                      /* the tap's distance from pos */
        const double a = M_PI * fc * t;
        const double sn = fabs(a) < 1e-9 ? 1.0 : sin(a) / a;
        const double wn = 0.5 + 0.5 * cos(M_PI * t / TXM_H);
        acc += b[2 * TXM_H + i0 + k] * fc * sn * wn;
      }
      y[o++] = (float)acc;
      if (o == 1024) { txmon_out(y, o); o = 0; }
      st->pos += step;
    }
    st->pos -= len;
    memcpy(st->hist, b + len, sizeof st->hist);
    x += len;
    n -= len;
  }
  if (o) txmon_out(y, o);
}

static wchar_t g_wav[MAX_PATH];             /* --wav: a file instead of the input */

static void on_audio(ma_device *dev, void *out, const void *in, ma_uint32 n) {
  (void)dev; (void)out;
  const float *x = (const float *)in;
  float mono[4096];
  float iq[4096 * 2];
  RttyChar text[512];
  /* Left / Right belong to the sound card: Settings greys the channel out
   * with TCI, so one left over from the card must not pick a side there */
  int side = S.rx_in == 1 && !g_wav[0] ? 0 : S.source;
  /* the SDR's two antennas have any phase between them: never their plain sum */
  if (S.rx_in == 2 && !g_wav[0] && side == 0) side = S.sdr_ant;
  while (n > 0) {
    ma_uint32 m = n > 4096 ? 4096 : n;
    EnterCriticalSection(&g_lock);
#ifdef IONOTTY_DIV
    if (S.source == 3 && g_div) div_process_lr(g_div, x, mono, (int)m);   /* STEREO RX */
    else
#endif
    for (ma_uint32 i = 0; i < m; i++) {
      const float l = x[2 * i], r = x[2 * i + 1];
      mono[i] = side == 1 ? l : side == 2 ? r : 0.5f * (l + r);
    }
    /* the level meter shows the input itself; everything after it gets the low cut */
    float pk = 0;
    for (ma_uint32 i = 0; i < m; i++) if (fabsf(mono[i]) > pk) pk = fabsf(mono[i]);
    lowcut_run(&g_lowcut, mono, (int)m);
    if (g_front && g_dec[0]) {
      int k = front_process(g_front, mono, (int)m, iq, 4096);
      if (pk > g_peak) g_peak = pk;
      if (pk > 0.75f) g_overflow = 1;
#ifdef IONOTTY_DEEP
      if (!g_tx && g_dc[0].d) deep_push(g_dc[0].d, mono, (int)m);
#endif
      if (!g_tx) {
        for (int d = 0; d < NDEC; d++) {
          if (!g_dec[d]) continue;
          int nc = rtty_process_ex(g_dec[d], iq, k, text, 512);
          for (int i = 0; i < nc; i++) ring_put(d, &text[i]);
        }
#ifdef IONOTTY_DEEP
        /* AFC for C: its mixer follows the centre decoder A tracks (A's
         * centre is + toward the mark; audio + = higher) */
        if (g_dc[0].d && S.afc) {
          RttyStatus as;
          rtty_status(g_dec[0], &as);
          deep_set_offset(g_dc[0].d, as.centre_hz * (S.mark > S.space ? 1.0 : -1.0));
        }
#endif
#ifdef IONOTTY_DIV
        /* STEREO RX: the pair's tones where decoder A's AFC has them */
        if (g_div && S.source == 3) {
          double o = 0;
          if (S.afc) {
            RttyStatus as;
            rtty_status(g_dec[0], &as);
            o = as.centre_hz * (S.mark > S.space ? 1.0 : -1.0);
          }
          div_set_tones(g_div, S.mark + o, S.space + o, S.baud);
        }
#endif
      }
    }
    if (!g_txmon) vis_feed(mono, (int)m);
    LeaveCriticalSection(&g_lock);
    x += 2 * m;
    n -= m;
  }
}

/* ---- audio device ------------------------------------------------------------ */

static ma_context g_ctx;
static int        g_ctx_ok;
static ma_device  g_dev;
static int        g_dev_ok;
static wchar_t    g_audio_err[256];
static Resampler *g_dev_rs;                 /* device rate → AUDIO_FS        */

/* The sound card at its own rate (1.2.x): we take it down to AUDIO_FS
 * ourselves (core/resample.c, ≥ 100 dB against folding) instead of asking
 * for 11025 S/s and leaving it to Windows' or miniaudio's converter,
 * which let a strong signal at 8.9 kHz through onto 2125 Hz at -20 dB. */
static void dev_audio(ma_device *dev, void *out, const void *in, ma_uint32 n) {
  (void)out;
  if (!g_dev_rs) { on_audio(dev, NULL, in, n); return; }
  static float y[2 * 4096];                         /* 1024 in → ≤ 4096 out: fin ≥ 2.8 k */
  const float *x = (const float *)in;
  while (n > 0) {
    const int m = n > 1024 ? 1024 : (int)n;
    const int k = rs_process(g_dev_rs, x, m, y);
    if (k > 0) on_audio(dev, NULL, y, (ma_uint32)k);
    x += 2 * m;
    n -= (ma_uint32)m;
  }
}

static void utf8_to_w(const char *s, wchar_t *w, int n) {
  MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
}


/* --wav <file>: play a WAV file into the decoder in real time instead of
 * the sound card (testing, decoding recordings). 16-bit PCM, any rate. */
static HANDLE  g_wav_thread;
static volatile LONG g_wav_stop;

static DWORD WINAPI wav_thread(LPVOID arg) {
  (void)arg;
  FILE *fp = _wfopen(g_wav, L"rb");
  if (!fp) { wcscpy(g_audio_err, L"wav: cannot open"); return 0; }
  unsigned char hdr[12];
  int ch = 1, rate = 11025, bits = 16;
  long data_len = -1;
  if (fread(hdr, 1, 12, fp) != 12 || memcmp(hdr, "RIFF", 4) || memcmp(hdr + 8, "WAVE", 4)) {
    fclose(fp); wcscpy(g_audio_err, L"wav: not a WAV file"); return 0;
  }
  for (;;) {
    unsigned char c[8];
    if (fread(c, 1, 8, fp) != 8) break;
    long len = c[4] | (c[5] << 8) | (c[6] << 16) | ((long)c[7] << 24);
    if (!memcmp(c, "fmt ", 4)) {
      unsigned char f[64];
      long k = len < 64 ? len : 64;
      if (fread(f, 1, k, fp) != (size_t)k) break;
      if (len > k) fseek(fp, len - k, SEEK_CUR);
      ch = f[2] | (f[3] << 8);
      rate = f[4] | (f[5] << 8) | (f[6] << 16) | (f[7] << 24);
      bits = f[14] | (f[15] << 8);
    } else if (!memcmp(c, "data", 4)) {
      data_len = len;
      break;
    } else {
      fseek(fp, len + (len & 1), SEEK_CUR);
    }
  }
  if (data_len < 0 || bits != 16 || ch < 1 || ch > 2 || rate < 4000) {
    fclose(fp); wcscpy(g_audio_err, L"wav: needs 16-bit PCM, mono or stereo"); return 0;
  }
  /* to 11025 through core/resample.c, 40 ms of input at a time, paced by the clock */
  Resampler *rs = rs_new(rate, AUDIO_FS, 2);
  if (!rs) { fclose(fp); wcscpy(g_audio_err, L"wav: out of memory"); return 0; }
  const int block = (rate + 12) / 25;                /* 40 ms of input frames */
  short *in = malloc(sizeof(short) * 2 * (size_t)block);
  float *x = malloc(sizeof(float) * 2 * (size_t)block);
  float *out = malloc(sizeof(float) * 2 * (size_t)rs_max_out(rs, block));
  if (!in || !x || !out) { wcscpy(g_audio_err, L"wav: out of memory"); goto eof; }
  DWORD t0 = GetTickCount();
  long done_blocks = 0;
  while (!g_wav_stop) {
    const size_t got = fread(in, 2 * ch, block, fp);
    if (!got) goto eof;
    for (size_t i = 0; i < got; i++) {
      x[2 * i] = in[i * ch] / 32768.0f;
      x[2 * i + 1] = in[i * ch + ch - 1] / 32768.0f;
    }
    const int k = rs_process(rs, x, (int)got, out);
    if (k > 0) on_audio(NULL, NULL, out, (ma_uint32)k);
    done_blocks++;
    const DWORD due = t0 + (DWORD)(done_blocks * 40);
    const DWORD now = GetTickCount();
    if ((LONG)(due - now) > 0) Sleep(due - now);
  }
eof:
  free(in); free(x); free(out);
  rs_free(rs);
  fclose(fp);
  if (wcsncmp(g_audio_err, L"wav: out", 8)) wcscpy(g_audio_err, L"wav: end of file");
  return 0;
}

/* ---- the SDR (HPSDR protocol, win/hpsdr.c) ---- */
#define WM_SDR (WM_APP + 41)
static Sdr *g_sdr;
static int  g_sdr_hz[2], g_sdr_lsb[2];      /* where its VFOs are tuned      */
static long long g_tci_vfob;                /* TRX 0 VFO B from TCI, Hz      */
static int       g_tci_lsb;                 /* TCI says TRX 0 is in LSB / DIGL */
static long long g_tci_vfo;                 /* TRX 0 VFO A from TCI, Hz; 0 = not known */
static int       g_tci_offs = -1;           /* TCI_EV_OFFS                   */
/* ExpertSDR's DIGL / DIGU are LSB / USB with the VFO moved by an Offset
 * (Options, Device, TX), so that a click on a station puts it at that tone:
 * the carrier, which all our sums start from, is this much above the VFO. */
static int dig_offset(void) {
  return S.dig_mark ? S.mark_preset : S.dig_offs >= 0 ? S.dig_offs : g_tci_offs > 0 ? g_tci_offs : 0;
}
static int tci_shift(void) {
  if (g_tci_offs == -1) return 0;
  const int o = dig_offset();
  return g_tci_lsb ? o : -o;
}

/* The VFO not chosen: one antenna, or Stereo RX when it was left in it. Not
 * during our TX: it would read our own signal. */
static void other_audio(const float *lr, int n, int retuned) {
  static float mono[4096];
  RttyChar text[256];
  EnterCriticalSection(&g_lock);
  if (g_chan) {
#ifdef IONOTTY_DIV
    if (retuned && g_div2) div_reset(g_div2);
    if (g_div2 && S.sdr_stereo[!S.sdr_vfo]) {
      double o = 0;
      if (S.afc) {
        RttyStatus as;
        chan_status(g_chan, &as);
        o = as.centre_hz * (S.mark > S.space ? 1.0 : -1.0);
      }
      div_set_tones(g_div2, S.mark + o, S.space + o, S.baud);
      div_process_lr(g_div2, lr, mono, n);
    } else
#endif
    for (int i = 0; i < n; i++) mono[i] = lr[2 * i + (S.sdr_ant == 2)];
    if (g_tx) {                                /* the waterfall goes on, the decoder waits */
      vis_in(&g_vi[1], mono, n);
      LeaveCriticalSection(&g_lock);
      return;
    }
    const int k = chan_process(g_chan, mono, n, text, 256);
    vis_in(&g_vi[1], mono, n);
#ifdef IONOTTY_DEEP
    if (g_dc[1].d) {                           /* the text is C's; A here only finds the pair's centre */
      if (S.afc) {
        RttyStatus as;
        chan_status(g_chan, &as);
        deep_set_offset(g_dc[1].d, as.centre_hz * (S.mark > S.space ? 1.0 : -1.0));
      }
      deep_push(g_dc[1].d, mono, n);
    } else
#endif
    for (int i = 0; i < k; i++) ring_put(PV, &text[i]);
  }
  LeaveCriticalSection(&g_lock);
}

/* network thread: 12 kS/s stereo, left = IN1 */
static void sdr_audio(void *user, int vfo, const float *lr, int n, int rate, int retuned) {
  (void)user;
  static Resampler *rsv[2];
  static float out[2 * 4096];
  if (S.rx_in != 2 || g_wav[0]) return;
  const int other = vfo != S.sdr_vfo;
  if (other && !S.sdr_both) return;
  if (!rsv[vfo]) rsv[vfo] = rs_new(rate, AUDIO_FS, 2);
  Resampler *const rs = rsv[vfo];
  if (!rs) return;
  if (other) {
    const int k = rs_process(rs, lr, n, out);
    if (k > 0) other_audio(out, k, retuned);
    return;
  }
#ifdef IONOTTY_DIV
  if (retuned) {                            /* the antennas' phase is a new one */
    EnterCriticalSection(&g_lock);
    if (g_div) div_reset(g_div);
    LeaveCriticalSection(&g_lock);
  }
#endif
  const int k = rs_process(rs, lr, n, out);      /* n is a few dozen */
  if (k > 0) on_audio(NULL, NULL, out, (ma_uint32)k);
}

/* The dials: the radio's, over TCI or from N1MM, once known and if asked
 * for, else our own. */
#define WM_N1MM (WM_APP + 42)
static N1mm *g_n1mm;
static HWND g_hwnd;
#define WM_SDRCTL (WM_APP + 43)
static long  g_dxl_hz[2];                   /* radio 1 / 2 (SO2V: VFO A / B) as DXLog says, Hz */
static DWORD g_dxl_t;                       /* when it last said so           */
static long  g_n1mm_hz[2];                  /* radio 1 / 2 as N1MM says, Hz; 0 = not known */
/* How far VFO v's carrier lies above the number the radio shows for it. All
 * the numbers here are the radio's, also of a VFO that nothing leads: one
 * station has one frequency on both. The SDR and the sums use the carrier. */
static int sdr_shift(int v) {
  if (S.sdr_follow[v] == 1 && (v ? g_tci_vfob : g_tci_vfo)) return tci_shift();
  const int o = S.sdr_follow[v] == 2 && S.n1mm_mark ? S.mark_preset : dig_offset();
  return S.sdr_lsb[v] ? o : -o;
}
static double sdr_shown(int v) { return g_sdr_hz[v] - sdr_shift(v); }
static long long sdr_lead(int v) {
  long long hz = 0;
  if (S.sdr_follow[v] == 1) hz = v ? g_tci_vfob : g_tci_vfo;
  else if (S.sdr_follow[v] == 2) hz = g_n1mm_hz[v];
  else if (S.sdr_follow[v] == 3) hz = g_dxl_hz[v];
  if (hz) hz += sdr_shift(v);
  return hz >= SDR_HZ_MIN && hz <= SDR_HZ_MAX ? hz : 0;
}
static int sdr_led(int v) { return sdr_lead(v) != 0; }
static void sdr_win_dial(void);
static void sdr_dial(void) {
  for (int v = 0; v < 2; v++) {
    const long long hz = sdr_lead(v);
    g_sdr_hz[v] = hz ? (int)hz : S.sdr_hz[v];
    g_sdr_lsb[v] = hz && S.sdr_follow[v] == 1 ? g_tci_lsb : S.sdr_lsb[v];
  }
}
/* N1MM's packets are listened to only while a VFO wants them */
static void n1mm_apply(int restart) {
  const int want = S.rx_in == 2 && (S.sdr_follow[0] == 2 || S.sdr_follow[1] == 2);
  if (g_n1mm && (!want || restart)) { n1mm_stop(g_n1mm); g_n1mm = NULL; g_n1mm_hz[0] = g_n1mm_hz[1] = 0; }
  if (want && !g_n1mm) g_n1mm = n1mm_start(S.n1mm_port, g_hwnd, WM_N1MM);
}
static void sdr_err(int state) {
  if (S.rx_in != 2 || g_wav[0]) return;
  wcscpy(g_audio_err, state == SDR_RUN ? L"" : state == SDR_BUSY ? L"SDR: in use by another program" : L"SDR: looking for it\x2026");
}

static void audio_stop(void) {
  if (g_sdr) { sdr_stop(g_sdr); g_sdr = NULL; }
  if (g_wav_thread) {
    g_wav_stop = 1;
    WaitForSingleObject(g_wav_thread, 2000);
    CloseHandle(g_wav_thread);
    g_wav_thread = NULL;
  }
  if (g_dev_ok) {
    ma_device_uninit(&g_dev);
    g_dev_ok = 0;
  }
  rs_free(g_dev_rs);
  g_dev_rs = NULL;
}

static int audio_start(void) {
  audio_stop();
  if (S.rx_in == 1 && !g_wav[0]) { g_audio_err[0] = 0; return 1; }   /* audio comes over TCI */
  if (S.rx_in == 2 && !g_wav[0]) {
    char host[200];
    WideCharToMultiByte(CP_UTF8, 0, S.sdr_host, -1, host, sizeof host, NULL, NULL);
    sdr_dial();
    sdr_err(SDR_SEARCH);
    n1mm_apply(0);
    const long hz[2] = { g_sdr_hz[0], g_sdr_hz[1] };
    g_sdr = sdr_start(host, S.sdr_vfo, hz, g_sdr_lsb, S.sdr_swap, g_hwnd, WM_SDR, sdr_audio, NULL);
    sdr_win_dial();                          /* the fields show the dials from the start */
    return g_sdr != NULL;
  }
  if (g_wav[0]) {
    g_wav_stop = 0;
    g_wav_thread = CreateThread(NULL, 0, wav_thread, NULL, 0, NULL);
    return g_wav_thread != NULL;
  }
  g_audio_err[0] = 0;
  if (!g_ctx_ok) {
    if (ma_context_init(NULL, 0, NULL, &g_ctx) != MA_SUCCESS) {
      wcscpy(g_audio_err, L"audio: no backend");
      return 0;
    }
    g_ctx_ok = 1;
  }
  ma_device_config cfg = ma_device_config_init(ma_device_type_capture);
  cfg.capture.format = ma_format_f32;
  cfg.capture.channels = 2;
  cfg.sampleRate = 0;                       /* the device's own rate */
  cfg.periodSizeInMilliseconds = 40;
  cfg.dataCallback = dev_audio;
  ma_device_info *infos = NULL;
  ma_uint32 count = 0;
  if (S.device[0] && ma_context_get_devices(&g_ctx, NULL, NULL, &infos, &count) == MA_SUCCESS) {
    for (ma_uint32 i = 0; i < count; i++) {
      wchar_t w[256];
      utf8_to_w(infos[i].name, w, 256);
      if (!wcscmp(w, S.device)) { cfg.capture.pDeviceID = &infos[i].id; break; }
    }
  }
  if (ma_device_init(&g_ctx, &cfg, &g_dev) != MA_SUCCESS) {
    wcscpy(g_audio_err, L"audio: cannot open the input");
    return 0;
  }
  if (g_dev.sampleRate != (ma_uint32)AUDIO_FS) g_dev_rs = rs_new(g_dev.sampleRate, AUDIO_FS, 2);
  if (ma_device_start(&g_dev) != MA_SUCCESS) {
    ma_device_uninit(&g_dev);
    rs_free(g_dev_rs);
    g_dev_rs = NULL;
    wcscpy(g_audio_err, L"audio: cannot start the input");
    return 0;
  }
  g_dev_ok = 1;
  return 1;
}

/* ---- MMTTY remote ------------------------------------------------------------- */

static UINT      MSG_MMTTY;
static HWND      g_app = HWND_BROADCAST;   /* the host                      */
static int       g_remote;                 /* started with -r/-u/-s/-t/-m   */
static int       g_showoff;                /* -m: stay hidden               */
static int       g_rem_timer;              /* ticks left for the handshake  */
static int       g_rem_timeout = 100;      /* -T<sec> × 10                  */
static wchar_t   g_shm_name[64] = L"MMTTY";
static HANDLE    g_map;
static COMARRAY *g_pmap;
static int       g_disshared;
static int       g_fig;
/* last values sent (MMTTY's InitRemoteStat/RemoteStat: changes only) */
static LONG r_height = -1, r_baud = -1, r_mark = -1, r_space = -1, r_switch = -1,
            r_view = -1, r_reso = -1, r_lpf = -1, r_notch = -1, r_defshift = -1;

static void post_app(WPARAM w, LPARAM l) {
  if (g_app != HWND_BROADCAST && g_app) PostMessageW(g_app, MSG_MMTTY, w, l);
}

static DWORD switch_word(void) {
  DWORD d = S.switch_extra & ~(DWORD)(SW_AFC | SW_SQ | SW_REV | SW_UOS);
  if (S.afc) d |= SW_AFC;
  if (S.sq)  d |= SW_SQ;
  if (S.rev) d |= SW_REV;
  if (S.uos) d |= SW_UOS;
  return d;
}

static void remote_init_stat(void) {
  r_height = r_baud = r_mark = r_space = r_switch = r_view = r_reso = r_lpf = r_notch = r_defshift = -1;
}

static void remote_stat(void) {
  if (!g_remote) return;
  RECT rc;
  GetWindowRect(g_hwnd, &rc);
  LONG d = (rc.right - rc.left) + ((rc.bottom - rc.top) << 16);
  if (d != r_height) { post_app(TXM_HEIGHT, d); r_height = d; }
  d = (LONG)(S.baud * 100.0 + 0.5);
  if (d != r_baud) { post_app(TXM_BAUD, d); r_baud = d; }
  d = (LONG)(S.mark + 0.5);
  if (d != r_mark) { post_app(TXM_MARK, d); r_mark = d; }
  d = (LONG)(S.space + 0.5);
  if (d != r_space) { post_app(TXM_SPACE, d); r_space = d; }
  d = (LONG)S.notch;
  if (d != r_notch) { post_app(TXM_NOTCH, d); r_notch = d; }
  d = S.def_shift;
  if (d != r_defshift) { post_app(TXM_DEFSHIFT, d); r_defshift = d; }
  d = (LONG)switch_word();
  if (d != r_switch) { post_app(TXM_SWITCH, d); r_switch = d; }
  d = (LONG)S.view;
  if (d != r_view) { post_app(TXM_VIEW, d); r_view = d; }
  d = (LONG)S.reso;
  if (d != r_reso) { post_app(TXM_RESO, d); r_reso = d; }
  d = (LONG)S.lpf;
  if (d != r_lpf) { post_app(TXM_LPF, d); r_lpf = d; }
}

static void shm_open(void) {
  if (g_pmap || !g_remote) return;
  g_map = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, g_shm_name);
  if (!g_map) return;
  g_pmap = (COMARRAY *)MapViewOfFile(g_map, FILE_MAP_ALL_ACCESS, 0, 0, 0);
  if (!g_pmap) { CloseHandle(g_map); g_map = NULL; return; }
  g_pmap->smpFreq = g_pmap->smpFFT ? 8000 : 11025;
  g_pmap->flagFFT = 0;
  g_pmap->flagXY = 0;
  strcpy(g_pmap->verMMTTY, VERID);
  g_pmap->errorClock = 0;
  g_pmap->smpDemFreq = (LONG)(AUDIO_FS + 0.5);
  g_pmap->txBuffCount = 0;
  if (g_pmap->title[0]) SetWindowTextA(g_hwnd, g_pmap->title);
}

static void shm_close(void) {
  if (g_pmap) UnmapViewOfFile(g_pmap);
  if (g_map) CloseHandle(g_map);
  g_pmap = NULL;
  g_map = NULL;
}

static void shm_fft(const float *bins) {
  if (!g_pmap || g_disshared || g_pmap->flagFFT) return;
  const double smp = g_pmap->smpFFT ? 8000.0 : 11025.0;
  for (int i = 0; i < 2048; i++) {
    /* arrayFFT[i] is i·smp/2048 Hz */
    const int x = (int)(i * smp / AUDIO_FS + 0.5);
    g_pmap->arrayFFT[i] = x < SPEC_N / 2 ? (LONG)bins[x] : 0;
  }
  g_pmap->smpFreq = (LONG)smp;
  EnterCriticalSection(&g_lock);
  g_pmap->flagOverflow = g_overflow;
  g_overflow = 0;
  LeaveCriticalSection(&g_lock);
  g_pmap->flagFFT = 1;
}

/* Signal level on MMTTY's 0..1023 scale: the held pair's SNR, 9 dB (the
 * acquisition bar) ≈ 300. */
static int sig_level(RttyStatus *st) {
  if (!st->acquired) return 0;
  int v = (int)(st->snr_db * 33.0);
  return v < 0 ? 0 : v > SQSCALE - 1 ? SQSCALE - 1 : v;
}

/* ---- callsign databases (0.10.0) ---------------------------------------------
 * MASTER.SCP, cty.dat, ARRL's LoTW user list and an N1MM call history file,
 * each optional; the lists are merged into one for the suggestions, cty.dat
 * keeps a word that may be a real call (shape and prefix fit) from being
 * "corrected" too easily. The downloadable ones live beside the EXE. */

enum { DB_SCP, DB_CTY, DB_LOTW, DB_NDL };   /* downloadable */
static const struct { const wchar_t *file, *url, *name; } g_dbs[DB_NDL] = {
  { L"MASTER.SCP", L"https://www.supercheckpartial.com/MASTER.SCP", L"MASTER.SCP" },
  { L"cty.dat", L"https://www.country-files.com/cty/cty.dat", L"cty.dat" },
  { L"lotw-user-activity.csv", L"https://lotw.arrl.org/lotw-user-activity.csv", L"LoTW users" },
};
static int *db_on(int i) { return i == DB_SCP ? &S.db_scp : i == DB_CTY ? &S.db_cty : &S.db_lotw; }

static wchar_t g_scp_msg[160];
static Scp   *g_scp;
static Cty   *g_cty;
static Words *g_words[NPANE];   /* C: none (no bit LLRs from the network) */
static int    g_db_n[4];        /* calls read: SCP, LoTW, history; cty entities */
static volatile LONG g_dl_busy;
static void db_win_refresh(void);

static void db_path(int i, wchar_t *p) {
  GetModuleFileNameW(NULL, p, MAX_PATH);
  wchar_t *sl = wcsrchr(p, L'\\');
  if (sl) sl[1] = 0; else p[0] = 0;
  wcscat(p, g_dbs[i].file);
}

static void to_acp(const wchar_t *w, char *a, int cap) {
  WideCharToMultiByte(CP_ACP, 0, w, -1, a, cap, NULL, NULL);
}

/* the file's age in days, −1 when there is none */
static int db_age_days(const wchar_t *path) {
  WIN32_FILE_ATTRIBUTE_DATA fa;
  if (!GetFileAttributesExW(path, GetFileExInfoStandard, &fa)) return -1;
  FILETIME now;
  GetSystemTimeAsFileTime(&now);
  const ULONGLONG t = ((ULONGLONG)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime;
  const ULONGLONG n = ((ULONGLONG)now.dwHighDateTime << 32) | now.dwLowDateTime;
  return n > t ? (int)((n - t) / (10000000ULL * 86400ULL)) : 0;
}

static void scp_reload(void) {
  wchar_t wp[MAX_PATH];
  char path[MAX_PATH * 3];
  for (int i = 0; i < 2; i++) if (g_words[i]) words_free(g_words[i]);
  g_words[0] = g_words[1] = NULL;
  if (g_scp) scp_free(g_scp);
  if (g_cty) cty_free(g_cty);
  g_scp = NULL;
  g_cty = NULL;
  memset(g_db_n, 0, sizeof g_db_n);
  ScpBuild *b = scpb_new();
  if (S.db_scp) { db_path(DB_SCP, wp); to_acp(wp, path, sizeof path); g_db_n[0] = scpb_add_scp(b, path); }
  if (S.db_lotw) {
    db_path(DB_LOTW, wp);
    to_acp(wp, path, sizeof path);
    char since[16] = "";
    if (S.db_lotw_days > 0) {
      const time_t t = time(NULL) - (time_t)S.db_lotw_days * 86400;
      const struct tm *g = gmtime(&t);
      if (g) strftime(since, sizeof since, "%Y-%m-%d", g);
    }
    g_db_n[1] = scpb_add_lotw(b, path, since);
  }
  if (S.db_hist && S.db_hist_path[0]) { to_acp(S.db_hist_path, path, sizeof path); g_db_n[2] = scpb_add_history(b, path); }
  g_scp = scpb_finish(b);
#ifdef IONOTTY_DEEP
  {                       /* C's copy of the list, swapped under the audio lock */
    DeepLex *nl = deeplex_new(g_scp), *old;
    EnterCriticalSection(&g_lock);
    old = g_lex;
    g_lex = nl;
    for (int k = 0; k < 2; k++) if (g_dc[k].d) deep_set_lexicon(g_dc[k].d, S.deep_lex ? g_lex : NULL, 4.0, 2, S.deep_lex ? 2.0 : 0.0);
    LeaveCriticalSection(&g_lock);
    deeplex_free(old);
  }
#endif
  if (S.db_cty) {
    db_path(DB_CTY, wp);
    to_acp(wp, path, sizeof path);
    g_cty = cty_load(path);
    g_db_n[3] = g_cty ? cty_entities(g_cty) : -1;
  }
  /* weak_cost / valid_margin: tools/decode_wav on WAV-test (0.10.0) */
  WordsParams p = { 8.0, 6.0, 1, 0, 1, 4, 6.0, 2.0, 2.0 };
  g_words[0] = words_new(&p, g_scp);
  /* B's ATC bits read about half as many LLR units for the same certainty */
  WordsParams pb = { 4.0, 3.0, 1, 0, 1, 4, 3.0, 1.0, 1.0 };
  g_words[1] = words_new(&pb, g_scp);
  g_words[PV] = words_new(&p, g_scp);        /* a decoder like A */
  for (int i = 0; i < NPANE; i++) if (g_words[i]) words_set_cty(g_words[i], g_cty);
  if (g_scp) swprintf(g_scp_msg, 160, L"%d calls (merged)%ls", scp_count(g_scp), g_cty ? L" + cty.dat" : L"");
  else wcscpy(g_scp_msg, L"no callsign list");
  db_win_refresh();
}

static HWND g_dl_hwnd;
/* downloads the sources in the mask one after another; WM_APP + 1 with
 * w = the ones that came, l = the ones that failed */
static DWORD WINAPI scp_dl_thread(LPVOID arg) {
  const int mask = (int)(INT_PTR)arg;
  int ok = 0, bad = 0;
  for (int i = 0; i < DB_NDL; i++) {
    if (!(mask & (1 << i))) continue;
    wchar_t dst[MAX_PATH], tmp[MAX_PATH];
    db_path(i, dst);
    wcscpy(tmp, dst);
    wcscat(tmp, L".new");
    DeleteUrlCacheEntryW(g_dbs[i].url);        /* never the browser cache's copy */
    HRESULT hr = URLDownloadToFileW(NULL, g_dbs[i].url, tmp, 0, NULL);
    int good = SUCCEEDED(hr);
    if (good) {                                /* not an error page */
      FILE *f = _wfopen(tmp, L"rb");
      char head[64] = "";
      size_t n = f ? fread(head, 1, sizeof head - 1, f) : 0;
      long size = 0;
      if (f) { fseek(f, 0, SEEK_END); size = ftell(f); fclose(f); }
      head[n] = 0;
      if (size < 1000 || strstr(head, "<!") || strstr(head, "<html") || strstr(head, "<HTML")) good = 0;
    }
    if (good) good = MoveFileExW(tmp, dst, MOVEFILE_REPLACE_EXISTING) != 0;
    else DeleteFileW(tmp);
    if (good) ok |= 1 << i; else bad |= 1 << i;
  }
  InterlockedExchange(&g_dl_busy, 0);
  PostMessageW(g_dl_hwnd, WM_APP + 1, ok, bad);
  return 0;
}

/* mask 0: every enabled downloadable source */
static void scp_download(int mask) {
  if (!mask) for (int i = 0; i < DB_NDL; i++) if (*db_on(i)) mask |= 1 << i;
  if (!mask) { wcscpy(g_scp_msg, L"no database enabled (Settings > Callsign databases)"); db_win_refresh(); return; }
  if (InterlockedExchange(&g_dl_busy, 1)) return;
  wcscpy(g_scp_msg, L"downloading callsign databases…");
  g_dl_hwnd = g_hwnd;
  HANDLE t = CreateThread(NULL, 0, scp_dl_thread, (LPVOID)(INT_PTR)mask, 0, NULL);
  if (t) CloseHandle(t);
  else InterlockedExchange(&g_dl_busy, 0);
  db_win_refresh();
}

/* at start: the enabled files that are missing or older than db_ask_days;
 * the user is asked whether to download them */
static void db_offer_update(void) {
  if (!S.db_ask) return;
  int mask = 0;
  wchar_t list[512] = L"";
  for (int i = 0; i < DB_NDL; i++) {
    if (!*db_on(i)) continue;
    wchar_t p[MAX_PATH];
    db_path(i, p);
    const int age = db_age_days(p);
    if (age >= 0 && age < S.db_ask_days) continue;
    mask |= 1 << i;
    wchar_t line[128];
    if (age < 0) swprintf(line, 128, L"  •  %ls (missing)\n", g_dbs[i].name);
    else swprintf(line, 128, L"  •  %ls (%d days old)\n", g_dbs[i].name, age);
    wcscat(list, line);
  }
  if (!mask) return;
  wchar_t msg[800];
  swprintf(msg, 800, L"Callsign databases for the call suggestions:\n\n%ls\nDownload the current files now?\n\n"
                     L"(Settings > Callsign databases: which ones, and this question)", list);
  if (MessageBoxW(g_hwnd, msg, L"IonoTTY by OK2ZAW", MB_YESNO | MB_ICONQUESTION) == IDYES) scp_download(mask);
}

/* ---- UI ------------------------------------------------------------------------ */

enum {
  ID_DEVICE = 100, ID_SOURCE, ID_MARK, ID_SHIFT, ID_BAUD,
  ID_AFC, ID_REV, ID_UOS, ID_SQ, ID_HAM, ID_CLEAR, ID_RX, ID_TIMER,
  ID_SCP, ID_SCP2APP, ID_SCPDL, ID_RXB, ID_TOAPP,
  ID_RXIN, ID_TXOUT, ID_COM, ID_TCIADDR, ID_TXTEXT, ID_TXSEND, ID_TXSTOP, ID_WF,
  ID_LEAD, ID_TAIL, ID_SETCLOSE, ID_CLRA, ID_CLRB, ID_CLRC, ID_RXC,
  ID_TCILOG, ID_TCILOGCOPY, ID_TCILOGCLR, ID_TCIRECON, ID_DXL, ID_DXLHOST, ID_DXLPORT,
  ID_TOPMOST, ID_DARK, ID_THEME, ID_DXW, ID_DXWPORT, ID_SDRWIN, ID_SDRPAN,
  ID_DXP0 = 940, ID_DXPP0 = 950,      /* + pane: per-decoder UDP on / port */
  ID_FMINUS = 260, ID_FPLUS = 270,   /* + pane */
  ID_PANEHAM = 280,
  ID_PAUSE = 290,                     /* + pane: pause / play the text */
  /* menu (0.5.2) */
  ID_M_EXIT = 300, ID_M_WF, ID_M_SETTINGS, ID_M_SCPDL, ID_M_ABOUT, ID_M_CLEAR, ID_M_AGC, ID_M_DEEP, ID_M_DEEPLOW, ID_M_DECA, ID_M_DECB, ID_M_TXBAR, ID_M_CTLBAR, ID_M_SPEC, ID_M_DB, ID_M_TOP, ID_M_DARK, ID_M_THEME, ID_M_RESETSZ, ID_M_CLICKTUNE,
  ID_M_RFSCALE = 335, ID_M_CONFCOL = 336, ID_M_DEEPLEX = 337, ID_M_TXSPEC = 338, ID_M_LOWCUT = 339,
  ID_M_DIR0 = 330,                    /* + 0 auto, 1 normal, 2 mirrored */
  ID_M_WFP0 = 350,                    /* + 0 as the theme, 1..7 the palettes */
  ID_M_DIV = 340, ID_M_DIVNULL, ID_M_DIVAUTO, ID_M_DIVOTHER,   /* STEREO RX (clear of ID_M_SPAN0..) */
  ID_M_SDR = 344, ID_M_PAN = 345, ID_M_BOTH = 346,
  ID_SBAR0 = 910 /* + 0 VFO A, 1 VFO B, 2 Stereo A, 3 Stereo B */, ID_SANT = 914, ID_SBOTH = 915, ID_SKHZ0 = 916 /* + VFO */, ID_CLRV = 918, ID_RXV = 919,
  ID_M_SPAN0 = 320,                   /* + index into g_spans */
};
static const int g_spans[] = { 0, 250, 350, 400, 500, 600, 700, 1000 };
#define NSPANS ((int)(sizeof g_spans / sizeof g_spans[0]))
static HWND  g_set;                 /* the Settings window (hidden when closed) */
static HWND  g_parent;              /* mk() creates the controls here         */
static HMENU g_menu;

static HWND h_device, h_source, h_mark, h_shift, h_baud, h_afc, h_rev, h_uos, h_sq,
            h_rx[NPANE], h_lab[NPANE], h_status, h_ham, h_clear, h_scp, h_scp2app, h_scpdl, h_toapp,
            h_rxin, h_sdr, h_sbar[4], h_sant, h_skhz[2], h_sby[2], h_ssdr, h_span, h_sboth, h_txout, h_com, h_efsk, h_afsk, h_tciaddr, h_txtext, h_txsend, h_txstop, h_txstat, h_wf,
            h_lead, h_tail, h_clr[NPANE], h_fm[NPANE], h_fp[NPANE], h_paneham, h_ctlham, h_pause[NPANE], h_ctlnote,
            h_tcilog, h_tcilogbtn, h_tcilogcopy, h_tcilogclr, h_tcirecon,
            h_dxl, h_dxlhost, h_dxlport, h_dxp[3], h_dxpp[3], h_dxw, h_dxwport, h_top, h_dark, h_theme;
static int      g_tcilog_open;          /* 0.7.1: Settings → TCI log expanded */
static unsigned g_tcilog_serial = ~0u;
static HFONT    g_logfont;
static HFONT g_font, g_mono;
/* the spectra as shown (main thread), index as g_vi; zd_n = 0 until the first zoom frame */
typedef struct {
  float  disp[SPEC_N / 2];
  int    primed;
  float  zd[ZB_MAX];
  int    zd_n;
  double zd_f0, zd_df;
  float  floor;                     /* tracked noise floor, spectrum units; < 0 not yet */
  double fl;                        /* the floor one frame before */
  double sc_lo, sc_div, agc_db;     /* the vertical scale: spec_scale_update */
  int    sc_ndiv;
} SpecView;
static SpecView g_sv[2] = { { .floor = -1, .fl = -1, .sc_div = 10, .sc_ndiv = 6, .agc_db = 10 },
                            { .floor = -1, .fl = -1, .sc_div = 10, .sc_ndiv = 6, .agc_db = 10 } };
static int   g_ui_busy;
static RECT  g_spec_rc, g_level_rc, g_xy_rc;
static float g_xyd[XY_N][3];
static float g_xyd_gref = 1.0f;
static unsigned g_xyd_new;      /* samples in g_xyd new since the last snapshot */
static RttyStatus g_st;
static int   g_level;

/* ---- dark mode and always on top (0.11.0) ------------------------------------
 * Without a manifest the controls are the classic ones, so WM_CTLCOLOR*
 * colours labels, check boxes, edits and lists; push buttons turn owner
 * drawn while dark. The title bar (DWM), the menus (uxtheme's dark app
 * mode, Windows 10 1903+) and the menu bar (drawn here through the
 * undocumented WM_UAHDRAWMENU*) follow where Windows has them; elsewhere
 * they stay light. The spectrum, waterfall and XY were dark already. */
/* Gold theme (1.0.x): the colours of the Band Magic web UI, light and dark:
 * warm gold accent #dba41c, navy text on light grey, charcoal when dark.
 * Classic light leaves everything to Windows; the other three palettes
 * colour the windows through the same code as dark mode always did. */
typedef struct {
  COLORREF bg, ctl, rx, txt, txt2, dim, bar, hot, hot_txt, border;
  COLORREF btn, btn_down, btn_edge, focus, accent, accent_bg, accent_txt, on_accent;
  int gold;
} Pal;
static const Pal g_pal_classic_dark = {
  RGB(32, 34, 38), RGB(44, 47, 53), RGB(22, 24, 28), RGB(222, 225, 230), RGB(222, 225, 230),
  RGB(150, 155, 163), RGB(38, 40, 45), RGB(64, 68, 77), RGB(222, 225, 230), RGB(88, 93, 103),
  RGB(54, 58, 66), RGB(74, 79, 90), RGB(88, 94, 106), RGB(110, 150, 215),
  RGB(110, 150, 215), RGB(64, 68, 77), RGB(222, 225, 230), RGB(222, 225, 230), 0 };
static const Pal g_pal_gold_light = {
  RGB(0xfa, 0xfa, 0xfa), RGB(0xff, 0xff, 0xff), RGB(0xff, 0xff, 0xff), RGB(0x12, 0x0d, 0x38),
  RGB(0x51, 0x51, 0x51), RGB(0x7a, 0x7a, 0x7a), RGB(0xff, 0xff, 0xff), RGB(0xfb, 0xf0, 0xd8),
  RGB(0x8a, 0x65, 0x10), RGB(0xd9, 0xd9, 0xd9),
  RGB(0xff, 0xff, 0xff), RGB(0xee, 0xee, 0xee), RGB(0xcc, 0xcc, 0xcc), RGB(0xdb, 0xa4, 0x1c),
  RGB(0xdb, 0xa4, 0x1c), RGB(0xfb, 0xf0, 0xd8), RGB(0x8a, 0x65, 0x10), RGB(0x12, 0x0d, 0x38), 1 };
static const Pal g_pal_gold_dark = {
  RGB(0x0e, 0x0e, 0x0e), RGB(0x1f, 0x1f, 0x1f), RGB(0x1a, 0x1a, 0x1a), RGB(0xf5, 0xf5, 0xf4),
  RGB(0xcc, 0xcc, 0xcc), RGB(0x7a, 0x7a, 0x7a), RGB(0x1a, 0x1a, 0x1a), RGB(0x3b, 0x2e, 0x10),
  RGB(0xf0, 0xc3, 0x4e), RGB(0x3f, 0x3f, 0x3f),
  RGB(0x1f, 0x1f, 0x1f), RGB(0x2a, 0x2a, 0x2a), RGB(0x3f, 0x3f, 0x3f), RGB(0xdb, 0xa4, 0x1c),
  RGB(0xdb, 0xa4, 0x1c), RGB(0x3b, 0x2e, 0x10), RGB(0xf0, 0xc3, 0x4e), RGB(0x14, 0x14, 0x14), 1 };
static Pal g_pal = { 0 };
static int th_on(void) { return S.dark || S.theme; }   /* our colours, not Windows' */
/* which of the four palettes: 0 classic light, 1 classic dark, 2 gold light, 3 gold dark */
static int th_idx(void) { return (S.theme ? 2 : 0) + (S.dark ? 1 : 0); }
#define DK_BG    (g_pal.bg)           /* window face      */
#define DK_CTL   (g_pal.ctl)          /* edits, lists     */
#define DK_RX    (g_pal.rx)           /* the text panes   */
#define DK_TXT   (g_pal.txt)
#define DK_DIM   (g_pal.dim)
#define DK_BAR   (g_pal.bar)          /* menu bar         */
#define DK_HOT   (g_pal.hot)
static HBRUSH g_dk_bg, g_dk_ctl, g_dk_rx, g_dk_bar, g_dk_hot;
static int g_dk_idx = -1;             /* the palette the brushes are of */

/* the panes' colours are kept as the classic light ones and mapped when shown */
static const COLORREF g_dk_map[][4] = {
  /* classic light       classic dark          gold light                  gold dark */
  { RGB(0, 0, 0),       RGB(222, 225, 230), RGB(0x12, 0x0d, 0x38), RGB(0xf5, 0xf5, 0xf4) },  /* sure  */
  { RGB(190, 120, 0),   RGB(240, 178, 64),  RGB(0xb0, 0x7a, 0x00), RGB(0xf0, 0xc3, 0x4e) },  /* fair  */
  { RGB(210, 40, 30),   RGB(255, 102, 92),  RGB(0xb2, 0x3b, 0x2f), RGB(0xe2, 0x76, 0x6a) },  /* weak  */
  { RGB(160, 160, 160), RGB(112, 117, 125), RGB(0xa8, 0xa8, 0xa8), RGB(0x6a, 0x6a, 0x6a) },  /* guess */
  { RGB(20, 80, 220),   RGB(110, 165, 255), RGB(20, 80, 220),      RGB(110, 165, 255) },     /* (CALL)*/
  { RGB(150, 60, 0),    RGB(255, 145, 80),  RGB(0xc9, 0x7a, 0x2b), RGB(0xe8, 0x9a, 0x4e) },  /* sent  */
};
#define NDKMAP ((int)(sizeof g_dk_map / sizeof g_dk_map[0]))
static COLORREF dk_col2(COLORREF c, int from, int to) {
  for (int i = 0; i < NDKMAP; i++) if (g_dk_map[i][from] == c) return g_dk_map[i][to];
  return c;
}
static COLORREF dk_col(COLORREF c, int to_dark) { (void)to_dark; return dk_col2(c, 0, th_idx()); }

static void dk_brushes(void) {
  const int idx = th_idx();
  if (g_dk_bg && g_dk_idx == idx) return;
  g_pal = idx == 1 ? g_pal_classic_dark : idx == 2 ? g_pal_gold_light : idx == 3 ? g_pal_gold_dark : g_pal_classic_dark;
  HBRUSH old[5] = { g_dk_bg, g_dk_ctl, g_dk_rx, g_dk_bar, g_dk_hot };
  g_dk_bg = CreateSolidBrush(DK_BG);
  g_dk_ctl = CreateSolidBrush(DK_CTL);
  g_dk_rx = CreateSolidBrush(DK_RX);
  g_dk_bar = CreateSolidBrush(DK_BAR);
  g_dk_hot = CreateSolidBrush(DK_HOT);
  g_dk_idx = idx;
  /* the old ones may still be a window class's background: swapped in
   * dk_window() right after; deleting a class brush in use is harmless */
  for (int i = 0; i < 5; i++) if (old[i]) DeleteObject(old[i]);
}

static int is_class(HWND h, const wchar_t *cls) {
  wchar_t b[32];
  return GetClassNameW(h, b, 32) && !_wcsicmp(b, cls);
}

/* WM_CTLCOLOR* of any of our windows; NULL = not handled (light) */
static HBRUSH dk_ctlcolor(UINT msg, HDC dc, HWND ctl) {
  if (!th_on()) return NULL;
  switch (msg) {
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORLISTBOX:
    SetTextColor(dc, DK_TXT);
    SetBkColor(dc, DK_CTL);
    return g_dk_ctl;
  case WM_CTLCOLORSTATIC:
    if (is_class(ctl, L"Edit")) {                  /* read-only edits */
      const int rx = ctl == h_rx[0] || ctl == h_rx[1] || ctl == h_rx[2] || ctl == h_rx[PV];
      SetTextColor(dc, DK_TXT);
      SetBkColor(dc, rx ? DK_RX : DK_CTL);
      return rx ? g_dk_rx : g_dk_ctl;
    }
    SetTextColor(dc, IsWindowEnabled(ctl) ? DK_TXT : DK_DIM);
    SetBkColor(dc, DK_BG);
    return g_dk_bg;
  case WM_CTLCOLORBTN:
  case WM_CTLCOLORDLG:
    SetTextColor(dc, DK_TXT);
    SetBkColor(dc, DK_BG);
    return g_dk_bg;
  }
  return NULL;
}

/* owner-drawn push button while dark */
static int dk_drawitem(const DRAWITEMSTRUCT *d) {
  if (d->CtlType != ODT_BUTTON) return 0;
  HDC dc = d->hDC;
  RECT r = d->rcItem;
  const int down = (d->itemState & ODS_SELECTED) != 0, off = (d->itemState & ODS_DISABLED) != 0;
  const int def = GetPropW(d->hwndItem, L"IonoBS") == (HANDLE)(INT_PTR)(BS_DEFPUSHBUTTON + 1);
  const int foc = (d->itemState & ODS_FOCUS) && !(d->itemState & ODS_NOFOCUSRECT);
  COLORREF fill = down ? g_pal.btn_down : g_pal.btn, edge = foc || def ? g_pal.focus : g_pal.btn_edge;
  COLORREF tc = off ? g_pal.dim : DK_TXT;
  if (g_pal.gold && def) {                 /* the primary button: solid gold */
    fill = down ? RGB(0xc0, 0x91, 0x0f) : g_pal.accent;
    edge = foc ? g_pal.txt : fill;
    tc = off ? g_pal.txt2 : g_pal.on_accent;
  }
  HBRUSH fb = CreateSolidBrush(DK_BG);
  FillRect(dc, &r, fb);
  DeleteObject(fb);
  HBRUSH b = CreateSolidBrush(fill);
  HPEN p = CreatePen(PS_SOLID, 1, edge);
  HGDIOBJ op = SelectObject(dc, p), ob = SelectObject(dc, b);
  if (g_pal.gold) RoundRect(dc, r.left, r.top, r.right, r.bottom, 7, 7);   /* 6 px radius */
  else Rectangle(dc, r.left, r.top, r.right, r.bottom);
  SelectObject(dc, op); SelectObject(dc, ob);
  DeleteObject(p); DeleteObject(b);
  wchar_t t[64];
  GetWindowTextW(d->hwndItem, t, 64);
  HGDIOBJ of = SelectObject(dc, (HFONT)SendMessageW(d->hwndItem, WM_GETFONT, 0, 0));
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, tc);
  if (down) OffsetRect(&r, 1, 1);
  DrawTextW(dc, t, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE |
                         ((d->itemState & ODS_NOACCEL) ? DT_HIDEPREFIX : 0));
  SelectObject(dc, of);
  return 1;
}

/* Controls bar toggles as rounded "pill" buttons (0.11.0): the check boxes
 * stay check boxes (BM_GETCHECK etc. as before), only their painting is ours.
 * On: filled in the toggle's own colour; off: grey. */
static COLORREF mixc(COLORREF a, COLORREF b, int pa) {   /* pa % of a */
  return RGB((GetRValue(a) * pa + GetRValue(b) * (100 - pa)) / 100,
             (GetGValue(a) * pa + GetGValue(b) * (100 - pa)) / 100,
             (GetBValue(a) * pa + GetBValue(b) * (100 - pa)) / 100);
}
static HFONT g_font_b;
static int g_paused[NPANE];       /* pane k's text held (pause / play)    */
static void pill_draw(HWND h, HDC dc) {
  RECT r;
  GetClientRect(h, &r);
  const int w = r.right, ht = r.bottom;
  HDC mem = CreateCompatibleDC(dc);
  HBITMAP bmp = CreateCompatibleBitmap(dc, w, ht);
  HGDIOBJ ob = SelectObject(mem, bmp);
  const int dark = S.dark != 0;
  const COLORREF face = th_on() ? DK_BG : GetSysColor(COLOR_BTNFACE);
  HBRUSH fb = CreateSolidBrush(face);
  FillRect(mem, &r, fb);
  DeleteObject(fb);
  const LONG_PTR type = GetWindowLongPtrW(h, GWL_STYLE) & BS_TYPEMASK;
  const int toggle = type == BS_AUTOCHECKBOX || type == BS_CHECKBOX;
  const int icon = (int)(INT_PTR)GetPropW(h, L"IonoIcon");   /* pane + 1: pause / play */
  const int on = icon ? g_paused[icon - 1] : toggle && SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED;
  const int down = (SendMessageW(h, BM_GETSTATE, 0, 0) & BST_PUSHED) != 0;
  const int en = IsWindowEnabled(h), foc = GetFocus() == h;
  const COLORREF c = (COLORREF)(UINT_PTR)GetPropW(h, L"IonoPill") & 0xFFFFFF;
  COLORREF fill, edge, txt;
  if (on) {
    fill = dark ? mixc(c, DK_BG, 38) : mixc(c, RGB(255, 255, 255), 30);
    edge = dark ? mixc(c, DK_BG, 85) : mixc(c, RGB(0, 0, 0), 80);
    txt  = dark ? mixc(c, RGB(255, 255, 255), 45) : mixc(c, RGB(0, 0, 0), 45);
  } else {
    fill = dark ? RGB(48, 51, 58) : RGB(232, 232, 234);
    edge = dark ? RGB(78, 83, 94) : RGB(182, 184, 190);
    txt  = toggle ? (dark ? RGB(140, 145, 155) : RGB(110, 112, 118)) : (dark ? DK_TXT : RGB(30, 30, 30));
  }
  if (S.theme) {         /* gold: on = the active tab of the web UI */
    if (on) { fill = g_pal.accent_bg; edge = g_pal.accent; txt = g_pal.accent_txt; }
    else {
      fill = g_pal.btn;
      edge = g_pal.btn_edge;
      txt = toggle ? g_pal.dim : g_pal.txt;
    }
  }
  if (down) fill = mixc(fill, dark ? RGB(255, 255, 255) : RGB(0, 0, 0), 85);
  if (!en) txt = mixc(txt, fill, 45);
  /* the focus edge only with keyboard cues (Tab), not after a mouse click */
  if (foc && !(SendMessageW(h, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS))
    edge = S.theme ? (on ? g_pal.txt : g_pal.accent) : dark ? RGB(110, 150, 215) : RGB(0, 102, 204);
  HBRUSH b = CreateSolidBrush(fill);
  HPEN pen = CreatePen(PS_SOLID, 1, edge);
  HGDIOBJ op = SelectObject(mem, pen), obr = SelectObject(mem, b);
  RoundRect(mem, 0, 0, w, ht, 9, 9);
  SelectObject(mem, op); SelectObject(mem, obr);
  DeleteObject(pen); DeleteObject(b);
  if (icon) {                       /* paused: a play triangle, else two bars */
    HBRUSH ib = CreateSolidBrush(txt);
    HGDIOBJ oib = SelectObject(mem, ib), oip = SelectObject(mem, GetStockObject(NULL_PEN));
    const int cx = w / 2, cy = ht / 2 + (down ? 1 : 0);
    if (on) {
      POINT tri[3] = { { cx - 3, cy - 5 }, { cx - 3, cy + 6 }, { cx + 5, cy } };
      Polygon(mem, tri, 3);
    } else {
      RECT a = { cx - 4, cy - 5, cx - 1, cy + 6 }, bb = { cx + 2, cy - 5, cx + 5, cy + 6 };
      FillRect(mem, &a, ib);
      FillRect(mem, &bb, ib);
    }
    SelectObject(mem, oib); SelectObject(mem, oip);
    DeleteObject(ib);
    BitBlt(dc, 0, 0, w, ht, mem, 0, 0, SRCCOPY);
    SelectObject(mem, ob);
    DeleteObject(bmp);
    DeleteDC(mem);
    return;
  }
  wchar_t t[64];
  GetWindowTextW(h, t, 64);
  HGDIOBJ of = SelectObject(mem, on && g_font_b ? g_font_b : (HFONT)SendMessageW(h, WM_GETFONT, 0, 0));
  SetBkMode(mem, TRANSPARENT);
  SetTextColor(mem, txt);
  if (down) OffsetRect(&r, 0, 1);
  DrawTextW(mem, t, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
  SelectObject(mem, of);
  BitBlt(dc, 0, 0, w, ht, mem, 0, 0, SRCCOPY);
  SelectObject(mem, ob);
  DeleteObject(bmp);
  DeleteDC(mem);
}
static LRESULT CALLBACK pill_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  WNDPROC old = (WNDPROC)GetPropW(h, L"IonoPillOld");
  if (m == WM_PAINT) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    pill_draw(h, dc);
    EndPaint(h, &ps);
    return 0;
  }
  if (m == WM_ERASEBKGND) return 1;
  if (m == WM_NCDESTROY) { RemovePropW(h, L"IonoPill"); RemovePropW(h, L"IonoPillOld"); }
  /* the button control paints itself outside WM_PAINT on these: paint over */
  const LRESULT r = CallWindowProcW(old, h, m, w, l);
  switch (m) {
  case BM_SETCHECK: case BM_SETSTATE: case BM_CLICK: case WM_LBUTTONDOWN: case WM_LBUTTONUP:
  case WM_LBUTTONDBLCLK: case WM_MOUSEMOVE: case WM_KEYDOWN: case WM_KEYUP: case WM_SETFOCUS:
  case WM_KILLFOCUS: case WM_ENABLE: case WM_SETTEXT: case WM_CAPTURECHANGED: case WM_UPDATEUISTATE: {
    HDC dc = GetDC(h);
    pill_draw(h, dc);
    ReleaseDC(h, dc);
    break;
  }
  }
  return r;
}
static void pill_make(HWND h, COLORREF c) {
  SetPropW(h, L"IonoPill", (HANDLE)(UINT_PTR)(c | 0x1000000));
  SetPropW(h, L"IonoPillOld", (HANDLE)SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)pill_proc));
  InvalidateRect(h, NULL, TRUE);
}

/* uxtheme / dwmapi, loaded by hand: missing on old Windows and in Wine */
typedef HRESULT (WINAPI *SetWindowThemeFn)(HWND, LPCWSTR, LPCWSTR);
typedef int     (WINAPI *SetPreferredAppModeFn)(int);      /* uxtheme #135 */
typedef BOOL    (WINAPI *AllowDarkModeForWindowFn)(HWND, BOOL); /* #133 */
typedef void    (WINAPI *FlushMenuThemesFn)(void);         /* #136 */
typedef HRESULT (WINAPI *DwmSetWindowAttributeFn)(HWND, DWORD, LPCVOID, DWORD);
static SetWindowThemeFn         p_SetWindowTheme;
static SetPreferredAppModeFn    p_SetPreferredAppMode;
static AllowDarkModeForWindowFn p_AllowDarkModeForWindow;
static FlushMenuThemesFn        p_FlushMenuThemes;
static DwmSetWindowAttributeFn  p_DwmSetWindowAttribute;

static void dk_load(void) {
  static int done;
  if (done) return;
  done = 1;
  dk_brushes();
  HMODULE ux = LoadLibraryW(L"uxtheme.dll"), dwm = LoadLibraryW(L"dwmapi.dll");
  if (ux) p_SetWindowTheme = (SetWindowThemeFn)(void *)GetProcAddress(ux, "SetWindowTheme");
  if (dwm) p_DwmSetWindowAttribute = (DwmSetWindowAttributeFn)(void *)GetProcAddress(dwm, "DwmSetWindowAttribute");
  /* the ordinals mean these functions from Windows 10 1903 (build 18362) */
  typedef LONG (WINAPI *RtlGetVersionFn)(OSVERSIONINFOW *);
  HMODULE nt = GetModuleHandleW(L"ntdll.dll");
  RtlGetVersionFn rgv = nt ? (RtlGetVersionFn)(void *)GetProcAddress(nt, "RtlGetVersion") : NULL;
  OSVERSIONINFOW vi = { sizeof vi };
  if (ux && rgv && !rgv(&vi) && vi.dwMajorVersion >= 10 && vi.dwBuildNumber >= 18362 &&
      !GetProcAddress(nt, "wine_get_version")) {
    p_SetPreferredAppMode = (SetPreferredAppModeFn)(void *)GetProcAddress(ux, MAKEINTRESOURCEA(135));
    p_AllowDarkModeForWindow = (AllowDarkModeForWindowFn)(void *)GetProcAddress(ux, MAKEINTRESOURCEA(133));
    p_FlushMenuThemes = (FlushMenuThemesFn)(void *)GetProcAddress(ux, MAKEINTRESOURCEA(136));
  }
}

/* an edit's flat 1 px border in the palette's colour, not the black of WS_BORDER */
static LRESULT CALLBACK edge_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  WNDPROC old = (WNDPROC)GetPropW(h, L"IonoEdgeOld");
  const LRESULT r = CallWindowProcW(old, h, m, w, l);
  if (m == WM_NCPAINT && th_on() && GetPropW(h, L"IonoEX")) {
    HDC dc = GetWindowDC(h);
    RECT wr;
    GetWindowRect(h, &wr);
    OffsetRect(&wr, -wr.left, -wr.top);
    HBRUSH b = CreateSolidBrush(GetFocus() == h && g_pal.gold ? g_pal.accent : g_pal.btn_edge);
    FrameRect(dc, &wr, b);
    DeleteObject(b);
    ReleaseDC(h, dc);
  } else if ((m == WM_SETFOCUS || m == WM_KILLFOCUS) && th_on()) {
    SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
  } else if (m == WM_NCDESTROY) {
    RemovePropW(h, L"IonoEdgeOld");
  }
  return r;
}

/* a top-level window: background, title bar, its push buttons;
 * the parameter: bit 0 our colours at all, bit 1 dark */
static BOOL CALLBACK dk_child(HWND c, LPARAM mode) {
  const int dark = (mode & 1) != 0;          /* ours (the name kept from 0.11.0) */
  const int realdark = (mode & 2) != 0;
  if (is_class(c, L"Button")) {
    LONG_PTR st = GetWindowLongPtrW(c, GWL_STYLE);
    const LONG_PTR type = st & BS_TYPEMASK;
    INT_PTR keep = (INT_PTR)GetPropW(c, L"IonoBS");
    if (dark && (type == BS_PUSHBUTTON || type == BS_DEFPUSHBUTTON)) {
      SetPropW(c, L"IonoBS", (HANDLE)(INT_PTR)(type + 1));
      SetWindowLongPtrW(c, GWL_STYLE, (st & ~BS_TYPEMASK) | BS_OWNERDRAW);
    } else if (!dark && keep && type == BS_OWNERDRAW) {
      SetWindowLongPtrW(c, GWL_STYLE, (st & ~BS_TYPEMASK) | (keep - 1));
      RemovePropW(c, L"IonoBS");
    }
  }
  /* the sunken 3-D edge is drawn in light system colours: a flat one */
  if (is_class(c, L"Edit") || is_class(c, MSFTEDIT_CLASS)) {
    const LONG_PTR ex = GetWindowLongPtrW(c, GWL_EXSTYLE), st = GetWindowLongPtrW(c, GWL_STYLE);
    if (!GetPropW(c, L"IonoEdgeOld"))
      SetPropW(c, L"IonoEdgeOld", (HANDLE)SetWindowLongPtrW(c, GWLP_WNDPROC, (LONG_PTR)edge_proc));
    if (dark && (ex & WS_EX_CLIENTEDGE)) {
      SetPropW(c, L"IonoEX", (HANDLE)1);
      SetWindowLongPtrW(c, GWL_EXSTYLE, ex & ~WS_EX_CLIENTEDGE);
      SetWindowLongPtrW(c, GWL_STYLE, st | WS_BORDER);
    } else if (!dark && GetPropW(c, L"IonoEX")) {
      RemovePropW(c, L"IonoEX");
      SetWindowLongPtrW(c, GWL_EXSTYLE, ex | WS_EX_CLIENTEDGE);
      SetWindowLongPtrW(c, GWL_STYLE, st & ~WS_BORDER);
    }
    SetWindowPos(c, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
  }
  if (p_SetWindowTheme && (c == h_rx[0] || c == h_rx[1] || c == h_rx[2] || c == h_rx[PV] || c == h_tcilog || is_class(c, L"ComboBox"))) {
    if (p_AllowDarkModeForWindow) p_AllowDarkModeForWindow(c, (BOOL)realdark);
    p_SetWindowTheme(c, realdark ? L"DarkMode_Explorer" : NULL, NULL);   /* the scroll bars */
  }
  InvalidateRect(c, NULL, TRUE);
  return TRUE;
}

static void dk_window(HWND h) {
  if (!h) return;
  dk_load();
  dk_brushes();
  const BOOL dark = S.dark != 0;
  SetClassLongPtrW(h, GCLP_HBRBACKGROUND, th_on() ? (LONG_PTR)g_dk_bg : (LONG_PTR)(COLOR_BTNFACE + 1));
  if (p_AllowDarkModeForWindow) p_AllowDarkModeForWindow(h, dark);
  if (p_DwmSetWindowAttribute &&   /* 20 from Windows 10 2004, 19 before */
      FAILED(p_DwmSetWindowAttribute(h, 20, &dark, sizeof dark)))
    p_DwmSetWindowAttribute(h, 19, &dark, sizeof dark);
  EnumChildWindows(h, dk_child, (th_on() ? 1 : 0) | (dark ? 2 : 0));
  SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
  RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}

/* the text already in a pane: recolour runs of one colour, halving a
 * range until it is one colour */
static void dk_recolor(HWND hr, LONG a, LONG b, int from, int to) {
  CHARRANGE cr = { a, b };
  SendMessageW(hr, EM_EXSETSEL, 0, (LPARAM)&cr);
  CHARFORMAT2W cf;
  memset(&cf, 0, sizeof cf);
  cf.cbSize = sizeof cf;
  SendMessageW(hr, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
  if ((cf.dwMask & CFM_COLOR) || b - a <= 1) {
    const COLORREF c = (cf.dwEffects & CFE_AUTOCOLOR) ? RGB(0, 0, 0) : cf.crTextColor;
    const COLORREF n = (cf.dwEffects & CFE_AUTOCOLOR) ? g_dk_map[0][to] : dk_col2(c, from, to);
    if (n == c && !(cf.dwEffects & CFE_AUTOCOLOR)) return;
    memset(&cf, 0, sizeof cf);
    cf.cbSize = sizeof cf;
    cf.dwMask = CFM_COLOR;
    cf.crTextColor = n;
    SendMessageW(hr, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
    return;
  }
  const LONG m = a + (b - a) / 2;
  dk_recolor(hr, a, m, from, to);
  dk_recolor(hr, m, b, from, to);
}

static void rx_flush(int k);
static int g_pane_idx;                 /* the palette the panes' text is in */
static void dk_panes(void) {
  const int from = g_pane_idx, to = th_idx();
  g_pane_idx = to;
  for (int k = 0; k < NPANE; k++) {
    HWND hr = h_rx[k];
    if (!hr || !is_class(hr, MSFTEDIT_CLASS)) continue;
    rx_flush(k);
    SendMessageW(hr, EM_SETBKGNDCOLOR, 0, th_on() ? DK_RX : RGB(255, 255, 255));
    const LONG n = GetWindowTextLengthW(hr);
    if (n > 0 && from != to) {
      SendMessageW(hr, WM_SETREDRAW, FALSE, 0);
      dk_recolor(hr, 0, n, from, to);
      SendMessageW(hr, EM_SETSEL, n, n);
      SendMessageW(hr, WM_SETREDRAW, TRUE, 0);
      SendMessageW(hr, WM_VSCROLL, SB_BOTTOM, 0);
    }
    InvalidateRect(hr, NULL, TRUE);
  }
}

static HWND g_sdr_w, g_about_w, g_db_w, g_ef_w, g_div_w, g_af_w, g_wk_w, g_pan_w;
static void af_win_refresh(void);
/* dark mode on or off, in every window there is */
static void dk_apply(void) {
  dk_load();
  if (p_SetPreferredAppMode) p_SetPreferredAppMode(S.dark ? 2 : 0);   /* ForceDark / Default */
  if (p_FlushMenuThemes) p_FlushMenuThemes();
  dk_window(g_hwnd);
  dk_window(g_set);
  dk_window(g_about_w);
  dk_window(g_db_w);
  dk_window(g_ef_w);
  dk_window(g_af_w);
  dk_window(g_wk_w);
  dk_window(g_div_w);
  dk_window(g_sdr_w);
  dk_window(g_pan_w);
  dk_panes();
  DrawMenuBar(g_hwnd);
}

/* the undocumented messages Windows 10/11 draw the menu bar with */
#define WM_UAHDRAWMENU     0x0091
#define WM_UAHDRAWMENUITEM 0x0092
typedef union { struct { DWORD cx, cy; } rgsizeBar[2]; struct { DWORD cx, cy; } rgsizePopup[4]; } UAHMENUITEMMETRICS;
typedef struct { DWORD rgcx[4]; DWORD fUpdateMaxWidths : 2; } UAHMENUPOPUPMETRICS;
typedef struct { HMENU hmenu; HDC hdc; DWORD dwFlags; } UAHMENU;
typedef struct { int iPosition; UAHMENUITEMMETRICS umim; UAHMENUPOPUPMETRICS umpm; } UAHMENUITEM;
typedef struct { DRAWITEMSTRUCT dis; UAHMENU um; UAHMENUITEM umi; } UAHDRAWMENUITEM;

static int dk_menubar(HWND h, UINT msg, LPARAM l) {
  if (!th_on()) return 0;
  if (msg == WM_UAHDRAWMENU) {
    const UAHMENU *m = (const UAHMENU *)l;
    MENUBARINFO mb = { sizeof mb };
    if (!GetMenuBarInfo(h, OBJID_MENU, 0, &mb)) return 0;
    RECT wr, r = mb.rcBar;
    GetWindowRect(h, &wr);
    OffsetRect(&r, -wr.left, -wr.top);
    r.top -= 1;
    FillRect(m->hdc, &r, g_dk_bar);
    return 1;
  }
  if (msg == WM_UAHDRAWMENUITEM) {
    const UAHDRAWMENUITEM *d = (const UAHDRAWMENUITEM *)l;
    wchar_t t[64] = L"";
    MENUITEMINFOW mi = { sizeof mi };
    mi.fMask = MIIM_STRING;
    mi.dwTypeData = t;
    mi.cch = 63;
    GetMenuItemInfoW(d->um.hmenu, d->umi.iPosition, TRUE, &mi);
    const UINT st = d->dis.itemState;
    RECT r = d->dis.rcItem;
    FillRect(d->um.hdc, &r, (st & (ODS_HOTLIGHT | ODS_SELECTED)) ? g_dk_hot : g_dk_bar);
    SetBkMode(d->um.hdc, TRANSPARENT);
    SetTextColor(d->um.hdc, (st & (ODS_INACTIVE | ODS_GRAYED | ODS_DISABLED)) ? DK_DIM :
                            (st & (ODS_HOTLIGHT | ODS_SELECTED)) ? g_pal.hot_txt : DK_TXT);
    DrawTextW(d->um.hdc, t, -1, &r, DT_CENTER | DT_SINGLELINE | DT_VCENTER | ((st & ODS_NOACCEL) ? DT_HIDEPREFIX : 0));
    return 1;
  }
  return 0;
}

/* the light line Windows leaves under a menu bar */
static void dk_menuline(HWND h) {
  if (!th_on() || !GetMenu(h)) return;
  MENUBARINFO mb = { sizeof mb };
  if (!GetMenuBarInfo(h, OBJID_MENU, 0, &mb)) return;
  RECT wr, r = mb.rcBar;
  GetWindowRect(h, &wr);
  OffsetRect(&r, -wr.left, -wr.top);
  r.top = r.bottom;
  r.bottom = r.top + 1;
  HDC dc = GetWindowDC(h);
  HBRUSH lb = CreateSolidBrush(g_pal.gold ? g_pal.border : DK_BAR);   /* gold: the header's bottom border */
  FillRect(dc, &r, lb);
  DeleteObject(lb);
  ReleaseDC(h, dc);
}

static void topmost_apply(void) {
  SetWindowPos(g_hwnd, S.topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
               SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void ui_fill_devices(void) {
  SendMessageW(h_device, CB_RESETCONTENT, 0, 0);
  SendMessageW(h_device, CB_ADDSTRING, 0, (LPARAM)L"(default input)");
  int sel = 0;
  ma_device_info *infos = NULL;
  ma_uint32 count = 0;
  if (g_ctx_ok && ma_context_get_devices(&g_ctx, NULL, NULL, &infos, &count) == MA_SUCCESS) {
    for (ma_uint32 i = 0; i < count; i++) {
      wchar_t w[256];
      utf8_to_w(infos[i].name, w, 256);
      int idx = (int)SendMessageW(h_device, CB_ADDSTRING, 0, (LPARAM)w);
      if (!wcscmp(w, S.device)) sel = idx;
    }
  }
  SendMessageW(h_device, CB_SETCURSEL, sel, 0);
}

/* Settings: only what the chosen input and output use. The sound card's
 * device and channel mean nothing while the audio comes over TCI; the box
 * window is for EasyFSK (also as the PTT of the sound card) and WinKeyer. */
static int want_tci(void) { return S.tx_out == 1 || S.rx_in == 1 || (S.rx_in == 2 && (S.sdr_follow[0] == 1 || S.sdr_follow[1] == 1)); }
static void settings_enable(void) {
  EnableWindow(h_device, S.rx_in == 0);
  EnableWindow(h_sdr, S.rx_in == 2);
  EnableWindow(h_source, S.rx_in != 1);
  EnableWindow(h_tciaddr, want_tci());
  EnableWindow(h_afsk, S.tx_out == 3);
  EnableWindow(h_com, box_port_used());
  EnableWindow(h_efsk, fsk_box_used() || S.tx_out == 4);
  SetWindowTextW(h_efsk, S.tx_out == 4 ? L"WinKeyer\x2026" : L"EasyFSK\x2026");
}

static void sdr_win_values(void);
static void sdr_follow_vfo(void);
static void sdr_redial(void);
static void ui_sync(void) {
  wchar_t b[32];
  g_ui_busy = 1;
  swprintf(b, 32, L"%d", S.mark_preset);   /* the preset; the spectrum shows the tuning */
  SetWindowTextW(h_mark, b);
  swprintf(b, 32, L"%.0f", S.space - S.mark);
  SetWindowTextW(h_shift, b);
  swprintf(b, 32, L"%.2f", S.baud);
  SetWindowTextW(h_baud, b);
  SendMessageW(h_afc, BM_SETCHECK, S.afc ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(h_rev, BM_SETCHECK, S.rev ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(h_wf, BM_SETCHECK, S.wf ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(h_uos, BM_SETCHECK, S.uos ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(h_sq, BM_SETCHECK, S.sq ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(h_source, CB_SETCURSEL, S.source, 0);
  SendMessageW(h_scp, BM_SETCHECK, S.scp_on ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(h_scp2app, BM_SETCHECK, S.sugg_to_app ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(h_toapp, CB_SETCURSEL, S.to_app, 0);
  SendMessageW(h_rxin, CB_SETCURSEL, S.rx_in, 0);
  SendMessageW(h_txout, CB_SETCURSEL, S.tx_out, 0);
  sdr_win_values();
  SendMessageW(h_com, CB_SETCURSEL, S.fsk_com >= 1 && S.fsk_com <= 32 ? S.fsk_com - 1 : 0, 0);
  settings_enable();
  SendMessageW(h_dxl, BM_SETCHECK, S.dxl_on ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(h_top, BM_SETCHECK, S.topmost ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(h_dark, BM_SETCHECK, S.dark ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(h_theme, BM_SETCHECK, S.theme ? BST_CHECKED : BST_UNCHECKED, 0);
  for (int k = 0; k < 3; k++) {
    wchar_t pb[16];
    SendMessageW(h_dxp[k], BM_SETCHECK, S.dxp_on[k] ? BST_CHECKED : BST_UNCHECKED, 0);
    swprintf(pb, 16, L"%d", S.dxp_port[k]);
    SetWindowTextW(h_dxpp[k], pb);
  }
  {
    wchar_t b[160];
    SetWindowTextW(h_dxlhost, S.dxl_host);
    swprintf(b, 160, L"%d", S.dxl_port);
    SetWindowTextW(h_dxlport, b);
    SendMessageW(h_dxw, BM_SETCHECK, S.dxw_on ? BST_CHECKED : BST_UNCHECKED, 0);
    swprintf(b, 160, L"%d", S.dxw_port);
    SetWindowTextW(h_dxwport, b);
    swprintf(b, 160, L"%ls:%d", S.tci_host, S.tci_port);
    SetWindowTextW(h_tciaddr, b);
    swprintf(b, 160, L"%d", S.tx_lead_ms);
    SetWindowTextW(h_lead, b);
    swprintf(b, 160, L"%d", S.tx_tail_ms);
    SetWindowTextW(h_tail, b);
  }
  SendMessageW(h_wf, BM_SETCHECK, S.wf ? BST_CHECKED : BST_UNCHECKED, 0);
  if (g_menu) {
    CheckMenuItem(g_menu, ID_M_WF, S.wf ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(g_menu, ID_M_CLICKTUNE, S.click_tune ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(g_menu, ID_M_LOWCUT, S.low_cut ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(g_menu, ID_M_TXSPEC, S.tx_spec ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(g_menu, ID_M_RFSCALE, S.rf_scale ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(g_menu, ID_M_CONFCOL, S.conf_col ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuRadioItem(g_menu, ID_M_DIR0, ID_M_DIR0 + 2, ID_M_DIR0 + S.spec_dir, MF_BYCOMMAND);
    CheckMenuRadioItem(g_menu, ID_M_WFP0, ID_M_WFP0 + 7, ID_M_WFP0 + S.wf_pal, MF_BYCOMMAND);
    CheckMenuItem(g_menu, ID_M_AGC, S.agc ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(g_menu, ID_M_DEEP, S.deep_on ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(g_menu, ID_M_DEEPLOW, S.deep_mode ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(g_menu, ID_M_DEEPLEX, S.deep_lex ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(g_menu, ID_M_DECA, S.dec_a ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(g_menu, ID_M_BOTH, S.sdr_both ? MF_CHECKED : MF_UNCHECKED);
    EnableMenuItem(g_menu, ID_M_BOTH, S.rx_in == 2 ? MF_ENABLED : MF_GRAYED);
    CheckMenuItem(g_menu, ID_M_DECB, S.dec_b ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(g_menu, ID_M_TXBAR, S.show_tx ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(g_menu, ID_M_CTLBAR, S.show_ctl ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(g_menu, ID_M_SPEC, S.show_spec ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(g_menu, ID_M_TOP, S.topmost ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(g_menu, ID_M_DARK, S.dark ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(g_menu, ID_M_THEME, S.theme ? MF_CHECKED : MF_UNCHECKED);
    int k = 0;
    for (int i = 0; i < NSPANS; i++) if (g_spans[i] == S.span) k = i;
    CheckMenuRadioItem(g_menu, ID_M_SPAN0, ID_M_SPAN0 + NSPANS - 1, ID_M_SPAN0 + k, MF_BYCOMMAND);
  }
  af_win_refresh();
  g_ui_busy = 0;
  InvalidateRect(g_hwnd, &g_spec_rc, FALSE);
}

static double ctl_num(HWND h) {
  wchar_t b[32];
  GetWindowTextW(h, b, 32);
  return _wtof(b);
}

/* Parameters changed from the window: apply, tell the host. */
static int g_mark_pick;   /* the mark field itself changed: tune to it */
static void ui_apply(void) {
  const int pick = g_mark_pick;
  g_mark_pick = 0;
  if (g_ui_busy) return;
  const double mark = ctl_num(h_mark), shift = ctl_num(h_shift), baud = ctl_num(h_baud);
  /* the mark field is the preset: a new value there tunes to it; else the
   * tuning (a click in the spectrum, the host) stays */
  const double sh = (shift != 0 && fabs(shift) < 1000) ? shift : S.space - S.mark;
  if (mark > 100 && mark < 3000 && (pick || (int)(mark + 0.5) != S.mark_preset)) {
    const int was[2] = { sdr_shift(0), sdr_shift(1) };
    S.mark_preset = (int)(mark + 0.5);
    S.mark = S.mark_preset;
    if (S.dig_mark || S.n1mm_mark) {           /* the numbers stay, and the station on the mark with them */
      for (int v = 0; v < 2; v++) S.sdr_hz[v] += sdr_shift(v) - was[v];
      sdr_redial();
      sdr_win_values();
    }
  }
  S.space = S.mark + sh;
  if (baud > 10 && baud < 1200) S.baud = baud;
  S.afc = SendMessageW(h_afc, BM_GETCHECK, 0, 0) == BST_CHECKED;
  S.rev = SendMessageW(h_rev, BM_GETCHECK, 0, 0) == BST_CHECKED;
  S.uos = SendMessageW(h_uos, BM_GETCHECK, 0, 0) == BST_CHECKED;
  S.sq  = SendMessageW(h_sq, BM_GETCHECK, 0, 0) == BST_CHECKED;
  dsp_rebuild();
  remote_stat();
  InvalidateRect(g_hwnd, &g_spec_rc, FALSE);
}

/* RX window: a RichEdit; each character coloured by its certainty, a
 * callsign-list suggestion after its word as (CALL) in blue. Runs of one
 * colour are appended together. */
typedef struct {
  wchar_t  run[2048];
  int      run_n;
  COLORREF run_col;
  int      last_cr;
  int      run_before;         /* pane C: heard before the last TX (g_txc_*) */
} Pane;
static Pane g_pane[NPANE];

static COLORREF conf_color(int conf) {
  if (!S.conf_col) return RGB(0, 0, 0);           /* View: colours off  */
  if (conf >= 150) return RGB(0, 0, 0);          /* sure            */
  if (conf >= 70)  return RGB(190, 120, 0);      /* fair: amber     */
  if (conf >= 25)  return RGB(210, 40, 30);      /* weak: red       */
  return RGB(160, 160, 160);                     /* a guess: grey   */
}

/* font size of pane k, step ±1 pt (0.6.1); the colours stay */
static void pane_font(int k, int step) {
  int v = S.fsize[k] + step;
  if (v < 7) v = 7;
  if (v > 36) v = 36;
  S.fsize[k] = v;
  CHARFORMAT2W cf;
  memset(&cf, 0, sizeof cf);
  cf.cbSize = sizeof cf;
  cf.dwMask = CFM_SIZE;
  cf.yHeight = v * 20;
  SendMessageW(h_rx[k], EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
  SendMessageW(h_rx[k], WM_VSCROLL, SB_BOTTOM, 0);
}

static const COLORREF TX_COLOR = RGB(150, 60, 0);
/* C prints what it heard 1-4 s late, so also during a TX and after it. What
 * it heard before the last TX started (RttyChar.before) goes into pane C in
 * front of the TX text. Kept for that: how much stands in the pane since
 * that start (positions of the edit control), and in the held text while
 * the pane is paused. */
static int g_txc_on, g_txc_len, g_txc_hold;

/* Pause (0.11.0): while pane k is paused its text goes here, with each
 * character's colour, and is written out on Play. The newest HOLD_N kept. */
#define HOLD_N 60000
static wchar_t  g_hold_t[NPANE][HOLD_N];
static COLORREF g_hold_c[NPANE][HOLD_N];
static int      g_hold_n[NPANE];
static void hold_add(int k, const wchar_t *t, int n, COLORREF col) {
  if (n <= 0 || n > 2048) return;             /* one run (Pane.run) */
  if (g_hold_n[k] + n > HOLD_N) {
    const int drop = g_hold_n[k] + n - HOLD_N;
    memmove(g_hold_t[k], g_hold_t[k] + drop, (g_hold_n[k] - drop) * sizeof(wchar_t));
    memmove(g_hold_c[k], g_hold_c[k] + drop, (g_hold_n[k] - drop) * sizeof(COLORREF));
    g_hold_n[k] -= drop;
  }
  int at = g_hold_n[k];
  if (k == 2 && g_txc_on) {           /* C's late words before the TX text   */
    if (!g_pane[2].run_before) g_txc_hold += n;
    else {
      const int mv = g_txc_hold < at ? g_txc_hold : at;
      at -= mv;
      memmove(g_hold_t[k] + at + n, g_hold_t[k] + at, mv * sizeof(wchar_t));
      memmove(g_hold_c[k] + at + n, g_hold_c[k] + at, mv * sizeof(COLORREF));
    }
  }
  for (int i = 0; i < n; i++) { g_hold_t[k][at + i] = t[i]; g_hold_c[k][at + i] = col; }
  g_hold_n[k] += n;
}

static void rx_write(int k, const wchar_t *text, COLORREF col) {
  HWND hr = h_rx[k];
  int len = GetWindowTextLengthW(hr);
  if (len > 60000) {
    SendMessageW(hr, EM_SETSEL, 0, 20000);
    SendMessageW(hr, EM_REPLACESEL, FALSE, (LPARAM)L"");
    len = GetWindowTextLengthW(hr);
  }
  SendMessageW(hr, EM_SETSEL, len, len);
  const int block = k == 2 && g_txc_on;
  CHARRANGE e0 = { 0, 0 }, e1;
  if (block) {                       /* the real end: len counts CR LF pairs */
    SendMessageW(hr, EM_EXGETSEL, 0, (LPARAM)&e0);
    if (g_pane[2].run_before && g_txc_len > 0) {
      const LONG at = e0.cpMin > g_txc_len ? e0.cpMin - g_txc_len : 0;
      e1.cpMin = e1.cpMax = at;
      SendMessageW(hr, EM_EXSETSEL, 0, (LPARAM)&e1);
    }
  }
  CHARFORMAT2W cf;
  memset(&cf, 0, sizeof cf);
  cf.cbSize = sizeof cf;
  cf.dwMask = CFM_COLOR | CFM_SIZE;
  cf.crTextColor = dk_col(col, S.dark);
  cf.yHeight = S.fsize[k] * 20;
  SendMessageW(hr, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
  SendMessageW(hr, EM_REPLACESEL, FALSE, (LPARAM)text);
  if (block && !g_pane[2].run_before) {
    SendMessageW(hr, EM_EXGETSEL, 0, (LPARAM)&e1);
    if (e1.cpMax > e0.cpMin) g_txc_len += e1.cpMax - e0.cpMin;
  }
  SendMessageW(hr, WM_VSCROLL, SB_BOTTOM, 0);
}

static void rx_flush(int k) {
  Pane *P = &g_pane[k];
  if (!P->run_n) return;
  P->run[P->run_n] = 0;
  if (g_paused[k]) hold_add(k, P->run, P->run_n, P->run_col);
  else rx_write(k, P->run, P->run_col);
  P->run_n = 0;
}

/* Play: the held text into the pane, in runs of one colour */
static void hold_release(int k) {
  static wchar_t b[2049];
  int i = 0;
  /* pane C: first what was heard before the last TX, for the place in front
   * of the TX text that may stand in the pane already (rx_write) */
  const int n0 = k == 2 && g_txc_on ? g_hold_n[k] - g_txc_hold : 0, was = g_pane[k].run_before;
  while (i < g_hold_n[k]) {
    const COLORREF col = g_hold_c[k][i];
    int n = 0;
    const int end = i < n0 ? n0 : g_hold_n[k];
    g_pane[k].run_before = i < n0;
    while (i < end && g_hold_c[k][i] == col && n < 2048) b[n++] = g_hold_t[k][i++];
    b[n] = 0;
    rx_write(k, b, col);
  }
  g_pane[k].run_before = was;
  if (k == 2) g_txc_hold = 0;
  g_hold_n[k] = 0;
}

/* the next text of pane C was heard before the last TX (1) or not (0) */
static void rx_before(int k, int before) {
  if (g_pane[k].run_before != before) rx_flush(k);
  g_pane[k].run_before = before;
}

static void rx_put(int k, wchar_t c, COLORREF col) {
  Pane *P = &g_pane[k];
  if (P->run_n && (col != P->run_col || P->run_n >= 2000)) rx_flush(k);
  P->run_col = col;
  P->run[P->run_n++] = c;
}

static void rx_char(int k, const RttyChar *rc) {
  Pane *P = &g_pane[k];
  const unsigned char c = (unsigned char)rc->c;
  if (c == '\r') { rx_put(k, L'\r', RGB(0, 0, 0)); P->last_cr = 1; return; }
  if (c == '\n') { if (!P->last_cr) rx_put(k, L'\r', RGB(0, 0, 0)); P->last_cr = 0; return; }
  P->last_cr = 0;
  if (c >= 32 && c < 127) rx_put(k, (wchar_t)c, conf_color(rc->conf));
}

static void rx_suggest(int k, const char *call) {
  const COLORREF blue = RGB(20, 80, 220);
  rx_put(k, L' ', blue);
  rx_put(k, L'(', blue);
  for (const char *p = call; *p; p++) rx_put(k, (wchar_t)(unsigned char)*p, blue);
  rx_put(k, L')', blue);
}

#define SPEC_MAXHZ 3000.0
/* the shown range: 0..3 kHz, or S.span Hz centred on the pair (0.5.2) */
static double view_f0(void) {
  if (!S.span) return 0.0;
  double f = 0.5 * (S.mark + S.space) - 0.5 * S.span;
  return f < 0 ? 0 : f;
}
static double view_bw(void) { return S.span ? (double)S.span : SPEC_MAXHZ; }
/* In LSB (and DIGL) the radio's audio is mirrored against RF: a signal
 * higher on the band comes out as a lower audio tone. Mirrored, the
 * spectrum and waterfall run like the radio's panorama, high audio on the
 * left. Auto follows the mode TCI reports; with a sound card set it by hand. */
/* the dial and sideband of what we listen to: the SDR's, or the radio's from TCI */
static int rx_sdr(void) { return S.rx_in == 2 && !g_wav[0]; }
static long long rx_vfo(void) { return rx_sdr() ? g_sdr_hz[S.sdr_vfo] : g_tci_vfo ? g_tci_vfo + tci_shift() : 0; }
static int rx_lsb(void) { return rx_sdr() ? g_sdr_lsb[S.sdr_vfo] : g_tci_lsb; }
static int rf_row(void) { return S.rf_scale && rx_vfo() > 0; }
/* the RF frequency of an audio tone: VFO − tone in LSB, VFO + tone in USB */
static double rf_of(double hz) { return (double)rx_vfo() + (rx_lsb() ? -hz : hz); }
static int spec_mirrored(void) { return S.spec_dir == 2 || (S.spec_dir == 0 && rx_lsb()); }
static double x2hz(double x, int w) {
  const double u = spec_mirrored() ? 1.0 - x / w : x / w;
  return view_f0() + u * view_bw();
}
static int hz2x(double f, int w) {
  const int x = (int)((f - view_f0()) / view_bw() * w);
  return spec_mirrored() ? w - x : x;
}
#define SPEC_DB    2.5        /* spectrum units per dB (spectrum.c)      */

/* Noise floor (20th percentile of the band), tracked slowly so the
 * display does not breathe with every frame. */
static void spec_scale_update(SpecView *v, float peak);
static void spec_floor_update(SpecView *v) {
  const int nb = (int)(SPEC_MAXHZ / (AUDIO_FS / SPEC_N));
  static float t[ZB_MAX > SPEC_N / 2 ? ZB_MAX : SPEC_N / 2];
  int n = 0;
  float peak = -1e9f;
  if (S.span && v->zd_n > 2) {         /* the zoom frame, over the view */
    const double f1 = view_f0() + view_bw();
    for (int i = 0; i < v->zd_n; i++) {
      const double f = v->zd_f0 + i * v->zd_df;
      if (f < view_f0() || f > f1 || f < 200) continue;
      t[n++] = v->zd[i];
      if (v->zd[i] > peak) peak = v->zd[i];
    }
  } else {
    int i0 = (int)(200 / (AUDIO_FS / SPEC_N)), i1 = nb;
    if (S.agc) {                      /* the band on screen only */
      const int a = (int)(view_f0() / (AUDIO_FS / SPEC_N)), b = (int)((view_f0() + view_bw()) / (AUDIO_FS / SPEC_N)) + 1;
      if (a > i0) i0 = a;
      if (b < i1) i1 = b;
    }
    for (int i = i0; i < i1; i++) { t[n++] = v->disp[i]; if (v->disp[i] > peak) peak = v->disp[i]; }
  }
  if (n < 10) return;
  /* partial selection of the 20th percentile */
  const int k = n / 5;
  for (int i = 0; i <= k; i++) {
    int mi = i;
    for (int j = i + 1; j < n; j++) if (t[j] < t[mi]) mi = j;
    const float x = t[i]; t[i] = t[mi]; t[mi] = x;
  }
  const float f = t[k];
  v->floor = v->floor < 0 ? f : v->floor + 0.1f * (f - v->floor);
  spec_scale_update(v, peak);
}

/* The vertical scale: bottom (lo), dB per division and divisions.
 * Fixed: 10 dB/div, 6 div from 8 dB under the noise. Auto AGC (0.5.3):
 * the shown band's noise sits one division up, its strongest peak fits
 * in the rest; 1, 2, 3, 5, 10 or 20 dB/div, so plain noise is spread
 * over the whole height and a weak trace stands out. Widens at once,
 * narrows slowly. */
static void spec_scale_update(SpecView *v, float peak) {
  if (!S.agc) {
    v->sc_div = 10.0; v->sc_ndiv = 6;
    v->sc_lo = (v->floor < 0 ? 0.0 : v->floor) - 8.0 * SPEC_DB;
    return;
  }
  const double target = (peak - (v->fl < 0 ? v->floor : v->fl)) / SPEC_DB;
  if (target > v->agc_db) v->agc_db = target;
  else v->agc_db += 0.03 * (target - v->agc_db);
  static const double divs[] = { 1, 2, 3, 5, 10, 20 };
  double d = 20;
  for (int i = 0; i < 6; i++) if (4.5 * divs[i] >= v->agc_db * 1.1) { d = divs[i]; break; }
  v->sc_div = d; v->sc_ndiv = 6;
  v->sc_lo = v->floor - d * SPEC_DB;
  v->fl = v->floor;
}
/* TX on the spectrum (g_txmon): a scale of its own, 10 dB/div with the
 * strongest tone half a division under the top, and the waterfall's floor
 * 32 dB under it, so the tones are not burnt out against the receiver's
 * floor; the receive floor, scale and AGC come back after. Main thread,
 * before spec_floor_update. */
static void spec_tx_scale(void) {
  static int on, sv_ndiv;
  static float sv_floor;
  static double sv_lo, sv_div, sv_agc, pk;
  if (g_txmon && !on) {
    sv_floor = g_sv[0].floor; sv_lo = g_sv[0].sc_lo; sv_div = g_sv[0].sc_div; sv_ndiv = g_sv[0].sc_ndiv; sv_agc = g_sv[0].agc_db;
    on = 1; pk = -1;
  } else if (!g_txmon && on) {
    g_sv[0].floor = sv_floor; g_sv[0].sc_lo = sv_lo; g_sv[0].sc_div = sv_div; g_sv[0].sc_ndiv = sv_ndiv; g_sv[0].agc_db = sv_agc;
    on = 0;
  }
  if (!on) return;
  float peak = -1e9f;
  const double f0 = view_f0(), f1 = view_f0() + view_bw();
  if (S.span && g_sv[0].zd_n > 2) {
    for (int i = 0; i < g_sv[0].zd_n; i++) {
      const double f = g_sv[0].zd_f0 + i * g_sv[0].zd_df;
      if (f >= f0 && f <= f1 && g_sv[0].zd[i] > peak) peak = g_sv[0].zd[i];
    }
  } else {
    const double df = AUDIO_FS / SPEC_N;
    for (int i = (int)(f0 / df); i <= (int)(f1 / df) + 1 && i < SPEC_N / 2; i++)
      if (i >= 0 && g_sv[0].disp[i] > peak) peak = g_sv[0].disp[i];
  }
  if (peak <= 0) return;              /* nothing out yet (PTT lead): keep the last */
  pk = pk < 0 || peak > pk ? peak : pk + 0.1 * (peak - pk);
  g_sv[0].sc_div = 10.0; g_sv[0].sc_ndiv = 6;
  g_sv[0].sc_lo = pk - 55.0 * SPEC_DB;
  g_sv[0].floor = (float)(pk - 32.0 * SPEC_DB);   /* the tones ~3/4 up the colours */
}
static double spec_lo(void) { return g_sv[0].sc_lo; }
static double spec_span(void) { return g_sv[0].sc_div * g_sv[0].sc_ndiv * SPEC_DB; }

static double spec_at(double hz) {               /* linear interpolation */
  if (S.span && g_sv[0].zd_n > 2) {
    const double zb = (hz - g_sv[0].zd_f0) / g_sv[0].zd_df;
    if (zb >= 0 && zb < g_sv[0].zd_n - 1) {
      const int i = (int)zb;
      const double fr = zb - i;
      return g_sv[0].zd[i] * (1.0 - fr) + g_sv[0].zd[i + 1] * fr;
    }
  }
  const double b = hz / (AUDIO_FS / SPEC_N);
  int i = (int)b;
  if (i < 1) i = 1;
  if (i >= SPEC_N / 2 - 1) i = SPEC_N / 2 - 2;
  const double fr = b - i;
  return g_sv[0].disp[i] * (1.0 - fr) + g_sv[0].disp[i + 1] * fr;
}

/* ---- waterfall: a top-down 32-bit DIB, one row per FFT frame ---- */
static HBITMAP   g_wf_bmp;
static uint32_t *g_wf_px;
static int       g_wf_w, g_wf_h;

/* the spectrum's colours: classic (blue) and gold (Band Magic, neutral
 * charcoal with the gold accent); the spectrum is dark in both modes */
typedef struct { COLORREF bg, band, notch, grid, dbl, fill, trace, mark, flab, frf; } SpecPal;
static const SpecPal g_sp_classic = {
  RGB(14, 18, 26), RGB(42, 40, 26), RGB(70, 28, 32), RGB(40, 48, 62), RGB(90, 100, 120),
  RGB(26, 72, 112), RGB(130, 215, 255), RGB(240, 190, 60), RGB(150, 160, 180), RGB(120, 200, 150) };
static const SpecPal g_sp_gold = {
  RGB(0x12, 0x12, 0x12), RGB(0x3b, 0x2e, 0x10), RGB(0x3a, 0x23, 0x1f), RGB(0x2a, 0x2a, 0x2a), RGB(0x7a, 0x7a, 0x7a),
  RGB(0x3a, 0x36, 0x2c), RGB(0xe8, 0xe4, 0xda), RGB(0xdb, 0xa4, 0x1c), RGB(0x9a, 0x9a, 0x9a), RGB(0xf0, 0xc3, 0x4e) };
#define SP (S.theme ? &g_sp_gold : &g_sp_classic)

/* the waterfall's colour scales, 6 stops each (View -> Waterfall colours) */
static const double g_wf_pals[8][6][4] = {
  { { 0 } },                                                          /* 0: as the theme */
  { { 0.00,   0,   0,  10 }, { 0.20,  10,  20, 120 }, { 0.40,   0, 150, 220 },   /* 1 classic */
    { 0.60, 240, 230,  40 }, { 0.80, 250,  70,  20 }, { 1.00, 255, 255, 255 } },
  { { 0.00,  10,  10,  10 }, { 0.20,  62,  46,  18 }, { 0.40, 140, 100,  22 },   /* 2 gold */
    { 0.60, 219, 164,  28 }, { 0.80, 245, 214, 120 }, { 1.00, 255, 255, 255 } },
  { { 0.00,   0,   0,   0 }, { 0.20,  40,  40,  40 }, { 0.40,  95,  95,  95 },   /* 3 grey */
    { 0.60, 155, 155, 155 }, { 0.80, 210, 210, 210 }, { 1.00, 255, 255, 255 } },
  { { 0.00,   0,   0,   4 }, { 0.20,  50,  10,  94 }, { 0.40, 136,  34, 106 },   /* 4 inferno */
    { 0.60, 218,  72,  52 }, { 0.80, 251, 155,   6 }, { 1.00, 252, 255, 164 } },
  { { 0.00,  14,   6,  30 }, { 0.20,  59,  50, 120 }, { 0.40,  33, 145, 140 },   /* 5 viridis */
    { 0.60,  94, 201,  98 }, { 0.80, 190, 223,  38 }, { 1.00, 253, 231,  37 } },
  { { 0.00,   0,   6,   2 }, { 0.20,   6,  48,  20 }, { 0.40,  20, 110,  50 },   /* 6 green phosphor */
    { 0.60,  60, 190,  90 }, { 0.80, 150, 240, 160 }, { 1.00, 240, 255, 240 } },
  { { 0.00,   0,   2,  12 }, { 0.20,   6,  24,  70 }, { 0.40,  20,  70, 150 },   /* 7 ocean */
    { 0.60,  60, 140, 220 }, { 0.80, 150, 210, 250 }, { 1.00, 255, 255, 255 } },
};
static const wchar_t *g_wf_pal_names[8] = {
  L"As the &theme", L"&Classic (blue)", L"&Gold", L"G&rey", L"&Inferno", L"&Viridis", L"Green &phosphor", L"&Ocean" };
static int wf_pal_now(void) { return S.wf_pal ? S.wf_pal : S.theme ? 2 : 1; }
static uint32_t wf_color(double t) {
  const double (*st)[4] = g_wf_pals[wf_pal_now()];
  if (t <= 0) t = 0;
  if (t >= 1) t = 1;
  int i = 0;
  while (i < 4 && t > st[i + 1][0]) i++;
  const double f = (t - st[i][0]) / (st[i + 1][0] - st[i][0]);
  const int r = (int)(st[i][1] + f * (st[i + 1][1] - st[i][1]));
  const int g = (int)(st[i][2] + f * (st[i + 1][2] - st[i][2]));
  const int b = (int)(st[i][3] + f * (st[i + 1][3] - st[i][3]));
  return (uint32_t)(r << 16 | g << 8 | b);
}

static int wf_top(void);
static void wf_push(void) {
  const int w = g_spec_rc.right - g_spec_rc.left;
  const int h = g_spec_rc.bottom - g_spec_rc.top - wf_top();
  if (w <= 0 || h <= 0) return;
  static double vf0 = -1, vbw = -1;
  if (view_f0() != vf0 || view_bw() != vbw) {   /* new view: old rows no longer fit */
    vf0 = view_f0(); vbw = view_bw();
    if (g_wf_px && w == g_wf_w && h == g_wf_h) memset(g_wf_px, 0, (size_t)w * h * 4);
  }
  if (!g_wf_bmp || w != g_wf_w || h != g_wf_h) {
    if (g_wf_bmp) DeleteObject(g_wf_bmp);
    BITMAPINFO bi;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;                  /* top-down */
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    g_wf_bmp = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    g_wf_px = (uint32_t *)bits;
    g_wf_w = w; g_wf_h = h;
    if (g_wf_px) memset(g_wf_px, 0, (size_t)w * h * 4);
  }
  if (!g_wf_px) return;
  GdiFlush();
  memmove(g_wf_px + w, g_wf_px, (size_t)w * (h - 1) * 4);
  /* colours: the noise dark blue, ~20 dB up to white; with AGC
   * only narrower when a strong signal widens the scale */
  double cs = spec_span() * 0.8;
  if (cs < 12.0 * SPEC_DB) cs = 12.0 * SPEC_DB;
  const double lo = g_sv[0].floor - 3.0 * SPEC_DB;
  for (int x = 0; x < w; x++) {
    const double v = spec_at(x2hz(x + 0.5, w));
    g_wf_px[x] = wf_color((v - lo) / cs);
  }
}

/* the same frame to DXLog's waterfall window: the FFT's own values over
 * the shown range, not pixels, so that window can have any width */
static Dxwf *g_dxw[2];              /* the window, and the one of VFO B */
/* k as g_sv. With the SDR's both VFOs received here each has a window of its
 * own, whichever is chosen: a waterfall that changed places with the other at
 * every change of radio could not be followed. */
static void dxw_push(int k) {
  const int both = rx_sdr() && S.sdr_both, vfo = k ? !S.sdr_vfo : S.sdr_vfo;
  Dxwf *const w = g_dxw[both && vfo];
  if (!w || (k && !both)) return;
  const SpecView *s = &g_sv[k];
  const int z = S.span && s->zd_n > 2;
  const float *v = z ? s->zd : s->disp;
  const int n = z ? s->zd_n : SPEC_N / 2;
  const double f0 = z ? s->zd_f0 : 0.0, df = z ? s->zd_df : AUDIO_FS / SPEC_N;
  int a = (int)((view_f0() - f0) / df) - 1, b = (int)((view_f0() + view_bw() - f0) / df) + 2;
  if (a < 0) a = 0;
  if (b > n - 1) b = n - 1;
  if (b <= a) return;
  const int lsb = k ? g_sdr_lsb[vfo] : rx_lsb();
  const long long dial = k ? g_sdr_hz[vfo] : rx_vfo();
  DxwfRow r;
  r.flags = (g_txmon && !k ? DXWF_TX : 0) | (S.spec_dir == 2 || (S.spec_dir == 0 && lsb) ? DXWF_MIRR : 0) | (lsb ? DXWF_LSB : 0)
          | (!rx_sdr() ? 0 : vfo ? DXWF_VFOB : DXWF_VFOA);
  r.f0 = f0 + a * df; r.df = df;
  r.view_f0 = view_f0(); r.view_bw = view_bw();
  r.mark = S.mark; r.space = S.space; r.baud = S.baud;
  r.units_per_db = SPEC_DB;
  r.floor_db = (s->floor < 0 ? 0.0 : s->floor) / SPEC_DB;
  r.div_db = s->sc_div; r.lo_db = s->sc_lo / SPEC_DB;
  r.vfo = dial > 0 ? (double)dial : 0.0;
  dxwf_row(w, &r, v + a, b - a + 1);
}

static void freq_labels(HDC mem, int w, int h, int boxed) {
  SetTextColor(mem, SP->flab);
  SelectObject(mem, g_font);
  const int step = S.span ? (S.span <= 400 ? 50 : 100) : 500;
  for (int f = ((int)view_f0() / step + 1) * step; f < view_f0() + view_bw(); f += step) {
    const int x = hz2x(f, w);
    wchar_t b[16];
    swprintf(b, 16, L"%d", f);
    if (boxed) { SetBkMode(mem, OPAQUE); SetBkColor(mem, RGB(0, 0, 0)); }
    else SetBkMode(mem, TRANSPARENT);
    TextOutW(mem, x + 2, h - (rf_row() ? 29 : 15), b, (int)wcslen(b));
    if (rf_row()) {
      SetTextColor(mem, SP->frf);
      swprintf(b, 16, L"%.3f", rf_of(f) / 1000.0);
      TextOutW(mem, x + 2, h - 15, b, (int)wcslen(b));
      SetTextColor(mem, SP->flab);
    }
  }
  SetBkMode(mem, TRANSPARENT);
}

/* the plot inside the spectrum area: with the waterfall on, the spectrum
 * takes the top SPEC_TOP_H pixels and the waterfall the rest (0.5.2) */
#define SPEC_TOP_H 90
static int wf_top(void) { return S.wf ? SPEC_TOP_H + 2 : 0; }

static void draw_spec(HDC mem, int w, int h, int small) {
  RECT r = { 0, 0, w, h };
  const int xm = hz2x(S.mark, w), xs = hz2x(S.space, w);
  const int half = (int)(S.baud * 0.8 / view_bw() * w) + 1;
  HBRUSH bg = CreateSolidBrush(SP->bg);
  FillRect(mem, &r, bg);
  DeleteObject(bg);
  HBRUSH band = CreateSolidBrush(SP->band);
  RECT a = { xm - half, 0, xm + half + 1, h }, b = { xs - half, 0, xs + half + 1, h };
  FillRect(mem, &a, band);
  FillRect(mem, &b, band);
  DeleteObject(band);
#ifdef IONOTTY_DIV
  if (S.source == 3 && S.div_mode == 2) {      /* STEREO RX: the nulled signal */
    const int xn = hz2x(S.div_null_hz, w), hb = (int)(S.div_null_bw * 0.5 / view_bw() * w) + 1;
    HBRUSH nb = CreateSolidBrush(SP->notch);
    RECT q = { xn - hb, 0, xn + hb + 1, h };
    FillRect(mem, &q, nb);
    DeleteObject(nb);
  }
#endif
  const int top = 4, bot = h - (rf_row() ? 32 : 18);
  const double lo = spec_lo();
  HPEN grid = CreatePen(PS_SOLID, 1, SP->grid);
  SelectObject(mem, grid);
  const int step = S.span ? (S.span <= 400 ? 50 : 100) : 500;
  for (int f = ((int)view_f0() / step + 1) * step; f < view_f0() + view_bw(); f += step) {
    const int x = hz2x(f, w);
    MoveToEx(mem, x, 0, NULL); LineTo(mem, x, bot);
  }
  SetBkMode(mem, TRANSPARENT);
  SetTextColor(mem, SP->dbl);
  SelectObject(mem, g_font);
  const double span = spec_span();
  for (int k = 1; k < g_sv[0].sc_ndiv; k++) {
    const int y = bot - (int)(k * g_sv[0].sc_div * SPEC_DB / span * (bot - top));
    MoveToEx(mem, 0, y, NULL); LineTo(mem, w, y);
    if (small && k % 2) continue;              /* labels would overlap */
    wchar_t t[16];
    swprintf(t, 16, L"%g dB", k * g_sv[0].sc_div);
    TextOutW(mem, 2, y - 14, t, (int)wcslen(t));
  }
  {
    wchar_t t[64];
    swprintf(t, 64, S.agc ? L"%ls%lsAGC %g dB/div" : L"%ls%ls%g dB/div", g_txmon ? L"TX signal · " : L"",
             spec_mirrored() ? L"LSB mirrored · " : L"", g_sv[0].sc_div);
    SIZE sz;
    GetTextExtentPoint32W(mem, t, (int)wcslen(t), &sz);
    TextOutW(mem, w - sz.cx - 4, 1, t, (int)wcslen(t));
  }
  static POINT pts[4100];
  int n = 0;
  const int ww = w > 4096 ? 4096 : w;
  pts[n].x = 0; pts[n++].y = bot;
  for (int x = 0; x < ww; x++) {
    const double v = spec_at(x2hz(x + 0.5, w));
    int y = bot - (int)((v - lo) / span * (bot - top));
    if (y < top) y = top;
    if (y > bot) y = bot;
    pts[n].x = x; pts[n++].y = y;
  }
  pts[n].x = ww - 1; pts[n++].y = bot;
  HBRUSH fill = CreateSolidBrush(SP->fill);
  SelectObject(mem, fill);
  SelectObject(mem, GetStockObject(NULL_PEN));
  Polygon(mem, pts, n);
  HPEN pt = CreatePen(PS_SOLID, 1, SP->trace);
  SelectObject(mem, pt);
  Polyline(mem, pts + 1, n - 2);
  HPEN pm = CreatePen(PS_SOLID, 1, SP->mark);
  HPEN ps = CreatePen(PS_DOT, 1, SP->mark);
  SelectObject(mem, pm);
  MoveToEx(mem, xm, 0, NULL); LineTo(mem, xm, bot);
  SelectObject(mem, ps);
  MoveToEx(mem, xs, 0, NULL); LineTo(mem, xs, bot);
  SetTextColor(mem, SP->mark);
  TextOutW(mem, xm + 3, 0, L"M", 1);
  TextOutW(mem, xs + 3, 0, L"S", 1);
  SelectObject(mem, GetStockObject(BLACK_PEN));
  SelectObject(mem, GetStockObject(WHITE_BRUSH));
  DeleteObject(fill); DeleteObject(pt); DeleteObject(grid); DeleteObject(pm); DeleteObject(ps);
  freq_labels(mem, w, h, 0);
}

static void draw_wf(HDC mem, HDC dc, int y0, int w, int h) {
  RECT r = { 0, y0, w, y0 + h };
  if (g_wf_bmp && g_wf_w == w && g_wf_h == h) {
    HDC src = CreateCompatibleDC(dc);
    HGDIOBJ o2 = SelectObject(src, g_wf_bmp);
    BitBlt(mem, 0, y0, w, h, src, 0, 0, SRCCOPY);
    SelectObject(src, o2);
    DeleteDC(src);
  } else {
    FillRect(mem, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
  }
  const int xm = hz2x(S.mark, w), xs = hz2x(S.space, w);
  HBRUSH tb = CreateSolidBrush(SP->mark);
  RECT a = { xm - 1, y0, xm + 2, y0 + 7 }, b = { xs - 1, y0, xs + 2, y0 + 7 };
  FillRect(mem, &a, tb);
  FillRect(mem, &b, tb);
  DeleteObject(tb);
}

/* the direction flipped: the waterfall's history is the other way round */
static void spec_dir_changed(void) {
  if (g_wf_px) memset(g_wf_px, 0, (size_t)g_wf_w * g_wf_h * 4);
  if (g_hwnd) InvalidateRect(g_hwnd, &g_spec_rc, FALSE);
}

static void paint_spectrum(HDC dc) {
  const int w = g_spec_rc.right - g_spec_rc.left, h = g_spec_rc.bottom - g_spec_rc.top;
  if (w <= 0 || h <= 0) return;
  HDC mem = CreateCompatibleDC(dc);
  HBITMAP bmp = CreateCompatibleBitmap(dc, w, h);
  HGDIOBJ old = SelectObject(mem, bmp);
  if (S.wf) {
    const int t = wf_top();
    draw_spec(mem, w, SPEC_TOP_H, 1);
    RECT gap = { 0, SPEC_TOP_H, w, t };
    FillRect(mem, &gap, (HBRUSH)GetStockObject(BLACK_BRUSH));
    draw_wf(mem, dc, t, w, h - t);
  } else {
    draw_spec(mem, w, h, 0);
  }
  BitBlt(dc, g_spec_rc.left, g_spec_rc.top, w, h, mem, 0, 0, SRCCOPY);
  SelectObject(mem, old);
  DeleteObject(bmp);
  DeleteDC(mem);
}

/* XY scope: X = mark filter, Y = space filter, AGC'd.
 * In tune: a '+' cross (mark draws the horizontal line, space the
 * vertical one). Tilted or elliptic arms: mistuned or wrong shift.
 * 0.11.0: drawn like a phosphor screen. The new samples are upsampled
 * ×8 (windowed sinc, so the trace is smooth curves, not chords between
 * samples 70° of a tone apart), splatted antialiased into an intensity
 * buffer that fades between frames, and shown through a soft curve: the
 * shapes the trace keeps to stay bright, noise stays a faint haze. */
#define XY_UP   8              /* upsampling */
#define XY_TAPS 16             /* sinc taps per output point */
static float *g_xyacc;         /* intensity, w × h */
static int    g_xyacc_w, g_xyacc_h;
static float  g_xyscale = 1e-3f, g_xygain = 0;
static float  g_xyk[XY_UP][XY_TAPS];

static void xy_kernel(void) {
  for (int p = 0; p < XY_UP; p++) {
    const double t = (double)p / XY_UP;
    double sum = 0;
    for (int j = 0; j < XY_TAPS; j++) {
      const double x = j - (XY_TAPS / 2 - 1) - t;           /* taps -7..8 */
      const double sinc = fabs(x) < 1e-9 ? 1.0 : sin(M_PI * x) / (M_PI * x);
      const double win = 0.5 + 0.5 * cos(M_PI * x / (XY_TAPS / 2 + 1));   /* Hann */
      g_xyk[p][j] = (float)(sinc * win);
      sum += g_xyk[p][j];
    }
    for (int j = 0; j < XY_TAPS; j++) g_xyk[p][j] = (float)(g_xyk[p][j] / sum);
  }
}

static void xy_splat(float x, float y, float wgt) {
  const int w = g_xyacc_w, h = g_xyacc_h;
  const int x0 = (int)floorf(x), y0 = (int)floorf(y);
  if (x0 < 0 || y0 < 0 || x0 + 1 >= w || y0 + 1 >= h) return;
  const float fx = x - x0, fy = y - y0;
  float *a = g_xyacc + (size_t)y0 * w + x0;
  a[0]     += wgt * (1 - fx) * (1 - fy);
  a[1]     += wgt * fx * (1 - fy);
  a[w]     += wgt * (1 - fx) * fy;
  a[w + 1] += wgt * fx * fy;
}

/* GUI timer: fade, then add the samples that came since the last frame */
static void xy_accumulate(void) {
  const int w = g_xy_rc.right - g_xy_rc.left, h = g_xy_rc.bottom - g_xy_rc.top;
  static int kinit;
  static float px = -1, py = -1;             /* the last point drawn */
  if (!kinit) { xy_kernel(); kinit = 1; }
  if (w <= 0 || h <= 0) return;
  if (!g_xyacc || w != g_xyacc_w || h != g_xyacc_h) {
    free(g_xyacc);
    g_xyacc = calloc((size_t)w * h, sizeof *g_xyacc);
    g_xyacc_w = w; g_xyacc_h = h;
    px = py = -1;
    if (!g_xyacc) return;
  }
  /* AGC over the last ~90 ms, fast attack, slow release */
  enum { NSHOW = 1024 };
  double e = 0;
  for (int i = XY_N - NSHOW; i < XY_N; i++) e += g_xyd[i][2] * g_xyd[i][2];
  /* a tone's peak as the tuned tone filter would pass it */
  const float pk = (float)(sqrt(2.0 * e / NSHOW) / g_xyd_gref);
  if (pk > g_xyscale) g_xyscale = pk; else g_xyscale += 0.15f * (pk - g_xyscale);
  if (g_xyscale < 1e-6f) g_xyscale = 1e-6f;
  /* fade: ~1/e in 0.25 s */
  const size_t n = (size_t)w * h;
  for (size_t i = 0; i < n; i++) g_xyacc[i] *= 0.67f;
  const float cx = w / 2.0f, cy = h / 2.0f, rad = (w < h ? w : h) / 2.0f - 6;
  const float k = rad / g_xyscale;
  /* the samples [XY_N - new - L, XY_N - L): L = the taps' look-ahead */
  const int L = XY_TAPS / 2, nnew = (int)g_xyd_new;
  int i0 = XY_N - L - nnew;
  if (i0 < XY_TAPS / 2 - 1) i0 = XY_TAPS / 2 - 1;
  for (int i = i0; i < XY_N - L; i++) {
    const float (*s)[3] = (const float (*)[3])&g_xyd[i - (XY_TAPS / 2 - 1)];
    for (int p = 0; p < XY_UP; p++) {
      float vx = 0, vy = 0;
      for (int j = 0; j < XY_TAPS; j++) { vx += g_xyk[p][j] * s[j][0]; vy += g_xyk[p][j] * s[j][1]; }
      const float x = cx + vx * k, y = cy - vy * k;
      if (px >= 0) {
        /* a segment's share is its time (1/XY_UP sample), spread along it */
        const float dx = x - px, dy = y - py;
        const int steps = 1 + (int)(sqrtf(dx * dx + dy * dy) * 1.5f);
        const float wgt = 1.0f / XY_UP / steps;
        for (int t = 1; t <= steps; t++) xy_splat(px + dx * t / steps, py + dy * t / steps, wgt);
      }
      px = x; py = y;
    }
  }
  /* the level where the trace's energy is: sum(a^2)/sum(a) */
  double s1 = 0, s2 = 0;
  for (size_t i = 0; i < n; i++) { s1 += g_xyacc[i]; s2 += (double)g_xyacc[i] * g_xyacc[i]; }
  if (s1 > 1e-9) {
    const float g = (float)(s1 / s2);
    g_xygain = g_xygain > 0 ? g_xygain + 0.3f * (g - g_xygain) : g;
  }
}

static void paint_xy(HDC dc) {
  const int w = g_xy_rc.right - g_xy_rc.left, h = g_xy_rc.bottom - g_xy_rc.top;
  if (w <= 0 || h <= 0) return;
  HDC mem = CreateCompatibleDC(dc);
  BITMAPINFO bi;
  memset(&bi, 0, sizeof bi);
  bi.bmiHeader.biSize = sizeof bi.bmiHeader;
  bi.bmiHeader.biWidth = w;
  bi.bmiHeader.biHeight = -h;                  /* top-down */
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  bi.bmiHeader.biCompression = BI_RGB;
  void *bits = NULL;
  HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
  if (!bmp || !bits) { DeleteDC(mem); return; }
  HGDIOBJ old = SelectObject(mem, bmp);
  RECT r = { 0, 0, w, h };
  HBRUSH bg = CreateSolidBrush(RGB(8, 14, 12));
  FillRect(mem, &r, bg);
  DeleteObject(bg);
  const int cx = w / 2, cy = h / 2, rad = (w < h ? w : h) / 2 - 6;
  HPEN grid = CreatePen(PS_SOLID, 1, RGB(30, 52, 44));
  HGDIOBJ oldpen = SelectObject(mem, grid);
  SelectObject(mem, GetStockObject(NULL_BRUSH));
  Ellipse(mem, cx - rad, cy - rad, cx + rad + 1, cy + rad + 1);
  MoveToEx(mem, 2, cy, NULL); LineTo(mem, w - 2, cy);
  MoveToEx(mem, cx, 2, NULL); LineTo(mem, cx, h - 2);
  GdiFlush();
  if (g_xyacc && g_xyacc_w == w && g_xyacc_h == h && g_xygain > 0) {
    /* phosphor: v = 1 - exp(-1.1 (a·g)^1.25): where the trace keeps to is
     * bright, the haze of the mark/space transitions stays dim */
    unsigned char *px = bits;
    for (int i = 0; i < w * h; i++, px += 4) {
      const float a = g_xyacc[i] * g_xygain;
      if (a < 1e-3f) continue;
      const float v = 1.0f - expf(-1.1f * powf(a, 1.25f));
      const float hot = v * v * v;
      int b = px[0] + (int)(v * 120 + hot * 80), g = px[1] + (int)(v * 240), rr = px[2] + (int)(v * 90 + hot * 120);
      px[0] = (unsigned char)(b > 255 ? 255 : b);
      px[1] = (unsigned char)(g > 255 ? 255 : g);
      px[2] = (unsigned char)(rr > 255 ? 255 : rr);
    }
  }
  SetBkMode(mem, TRANSPARENT);
  SetTextColor(mem, RGB(90, 140, 110));
  HGDIOBJ oldfont = SelectObject(mem, g_font);
  TextOutW(mem, w - 12, cy - 15, L"M", 1);
  TextOutW(mem, cx + 3, 0, L"S", 1);
  TextOutW(mem, 3, 0, L"XY", 2);
  BitBlt(dc, g_xy_rc.left, g_xy_rc.top, w, h, mem, 0, 0, SRCCOPY);
  SelectObject(mem, oldfont);
  SelectObject(mem, oldpen);
  SelectObject(mem, old);
  DeleteObject(bmp); DeleteObject(grid);
  DeleteDC(mem);
}

static void paint_level(HDC dc) {
  RECT r = g_level_rc;
  HBRUSH bg = CreateSolidBrush(!S.theme ? RGB(40, 44, 52) : S.dark ? RGB(0x2a, 0x2a, 0x2a) : RGB(0xe4, 0xe4, 0xe4));
  FillRect(dc, &r, bg);
  DeleteObject(bg);
  const int w = r.right - r.left;
  RECT b = r;
  b.right = r.left + w * g_level / SQSCALE;
  HBRUSH fg = CreateSolidBrush(g_st.sq_open ? RGB(80, 200, 120) : RGB(200, 160, 60));
  FillRect(dc, &b, fg);
  DeleteObject(fg);
  if (S.sq) {
    const int x = r.left + w * S.sqlvl / SQSCALE;
    HPEN p = CreatePen(PS_SOLID, 2, RGB(240, 80, 80));
    HGDIOBJ o = SelectObject(dc, p);
    MoveToEx(dc, x, r.top, NULL);
    LineTo(dc, x, r.bottom);
    SelectObject(dc, o);
    DeleteObject(p);
  }
}

static HWND mk(const wchar_t *cls, const wchar_t *txt, DWORD style, int id) {
  HWND h = CreateWindowExW(!wcscmp(cls, L"EDIT") ? WS_EX_CLIENTEDGE : 0, cls, txt,
                           WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, g_parent ? g_parent : g_hwnd,
                           (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
  SendMessageW(h, WM_SETFONT, (WPARAM)g_font, TRUE);
  return h;
}

/* the controls bar's controls: in the main window with View → Controls
 * bar, else in the Settings window (0.7.0) */
static HWND *const g_ctl[] = { &h_afc, &h_rev, &h_uos, &h_sq, &h_wf, &h_scp, &h_scp2app, &h_scpdl, &h_toapp };
#define NCTL ((int)(sizeof g_ctl / sizeof g_ctl[0]))
static const int g_ctl_w[NCTL] = { 50, 50, 50, 44, 44, 46, 72, 58, 100 };
#define SET_CTL_Y 396
static void ctl_place(void) {
  HWND par = S.show_ctl ? g_hwnd : g_set;
  int x = 12, y = SET_CTL_Y;
  for (int i = 0; i < NCTL; i++) {
    HWND h = *g_ctl[i];
    if (GetParent(h) != par) SetParent(h, par);
    if (!S.show_ctl) {                     /* Settings: two rows */
      if (i == 5) { x = 12; y += 30; }
      MoveWindow(h, x, y, g_ctl_w[i], i == 8 ? 200 : 22, TRUE);
      x += g_ctl_w[i] + (i == 7 ? 8 : 4);
    }
  }
  ShowWindow(h_ctlnote, S.show_ctl ? SW_SHOW : SW_HIDE);
  ShowWindow(h_status, S.show_ctl ? SW_SHOW : SW_HIDE);
  if (!S.show_ctl) SetRect(&g_level_rc, 0, 0, 0, 0);
}

/* splitters (0.11.0): drag the spectrum's lower edge, and the edges between
 * the panes; a double click on one returns to the automatic sizes */
#define SPL 6                 /* the splitter's thickness, px            */
#define PANE_MIN_H 60         /* a pane's least height when dragging     */
#define PANE_MIN_W 140        /* ... and width (side by side)            */
typedef struct { RECT rc; int kind, a, b, vert; } Splitter;   /* kind: 0 spectrum, 1 panes a|b */
static Splitter g_spl[NPANE];
static int g_spl_n, g_pane_stack, g_pane_sz[NPANE], g_spec_sz, g_spec_max;
static int g_drag = -1, g_drag_p0, g_drag_a0, g_drag_b0;

static int spl_hit(POINT p) {
  for (int i = 0; i < g_spl_n; i++) if (PtInRect(&g_spl[i].rc, p)) return i;
  return -1;
}

/* a short double line across the splitter's middle */
static void paint_splitters(HDC dc) {
  HPEN pen = CreatePen(PS_SOLID, 1, th_on() ? (g_pal.gold ? g_pal.btn_edge : RGB(88, 93, 103)) : GetSysColor(COLOR_BTNSHADOW));
  HGDIOBJ op = SelectObject(dc, pen);
  for (int i = 0; i < g_spl_n; i++) {
    const RECT *r = &g_spl[i].rc;
    const int cx = (r->left + r->right) / 2, cy = (r->top + r->bottom) / 2;
    if (g_spl[i].vert) {
      for (int d = -1; d <= 1; d += 2) {
        MoveToEx(dc, cx + d, cy - 16, NULL); LineTo(dc, cx + d, cy + 16);
      }
    } else {
      for (int d = -1; d <= 1; d += 2) {
        MoveToEx(dc, cx - 20, cy + d, NULL); LineTo(dc, cx + 20, cy + d);
      }
    }
  }
  SelectObject(dc, op);
  DeleteObject(pen);
}

static void layout(void) {
  RECT rc;
  GetClientRect(g_hwnd, &rc);
  const int W = rc.right, H = rc.bottom, m = 4, rowh = 24;
  int x = m, y = m;
  ShowWindow(h_txtext, S.show_tx ? SW_SHOW : SW_HIDE);
  ShowWindow(h_txsend, S.show_tx ? SW_SHOW : SW_HIDE);
  ShowWindow(h_txstop, S.show_tx ? SW_SHOW : SW_HIDE);
  ShowWindow(h_txstat, S.show_tx ? SW_SHOW : SW_HIDE);
  if (S.show_tx) {
    int tw = W - 3 * m - 52 - 52 - 200;
    if (tw > 320) tw = 320;
    if (tw < 80) tw = 80;
    MoveWindow(h_txtext, x, y, tw, rowh - 2, TRUE); x += tw + 4;
    MoveWindow(h_txsend, x, y, 48, rowh - 2, TRUE); x += 52;
    MoveWindow(h_txstop, x, y, 48, rowh - 2, TRUE); x += 56;
    MoveWindow(h_txstat, x, y + 3, W - x - m > 0 ? W - x - m : 1, rowh - 4, TRUE);
    y += rowh + 2;
  }
  {
    /* the SDR bar: only with the SDR; its right part goes when there is no room */
    const int on = S.rx_in == 2, bh = rowh - 4, rw = W >= 768 ? 152 : 100;   /* narrow: A+B is in the menu */
    static const int bw[4] = { 52, 52, 64, 64 };
    x = m;
    for (int i = 0; i < 4; i++) {
      ShowWindow(h_sbar[i], on ? SW_SHOW : SW_HIDE);
      MoveWindow(h_sbar[i], x, y, bw[i], bh, TRUE);
      x += bw[i] + 4;
    }
    ShowWindow(h_sant, on ? SW_SHOW : SW_HIDE);
    MoveWindow(h_sant, x, y, 52, bh, TRUE);
    x += 60;
    for (int v = 0; v < 2; v++) {
      const int fit = x + 72 + 70 <= W - m - rw - 4;
      ShowWindow(h_skhz[v], on && fit ? SW_SHOW : SW_HIDE);
      ShowWindow(h_sby[v], on && fit ? SW_SHOW : SW_HIDE);
      MoveWindow(h_skhz[v], x, y - 1, 70, bh + 2, TRUE);
      MoveWindow(h_sby[v], x + 74, y + 2, 72, bh, TRUE);
      x += 150;
    }
    ShowWindow(h_ssdr, on && W - m - 100 >= 304 ? SW_SHOW : SW_HIDE);
    ShowWindow(h_span, on && W - m - 100 >= 304 ? SW_SHOW : SW_HIDE);
    ShowWindow(h_sboth, on && rw > 100 ? SW_SHOW : SW_HIDE);
    x = W - m - rw < x ? W - m - rw : x;
    MoveWindow(h_sboth, x + 104, y, 48, bh, TRUE);
    MoveWindow(h_ssdr, x, y, 48, bh, TRUE);
    MoveWindow(h_span, x + 52, y, 48, bh, TRUE);
    if (on) y += rowh + 2;
  }
  ShowWindow(h_ctlham, S.show_ctl ? SW_SHOW : SW_HIDE);
  if (S.show_ctl) {
    x = m;
    MoveWindow(h_ctlham, x, y, 46, rowh - 4, TRUE);    /* HAM: back to the preset */
    x += 50;
    for (int i = 0; i < NCTL; i++) {
      MoveWindow(*g_ctl[i], x, i == 7 ? y - 1 : y, g_ctl_w[i], i == 8 ? 200 : (i == 7 ? rowh - 2 : rowh - 4), TRUE);
      x += g_ctl_w[i] + (i == 7 ? 6 : 4);
    }
    const int lw = W - x - m > 240 ? 140 : 60;
    g_level_rc.left = x; g_level_rc.top = y + 4; g_level_rc.right = x + lw; g_level_rc.bottom = y + rowh - 6;
    x += lw + 8;
    MoveWindow(h_status, x, y + 2, W - x - m > 0 ? W - x - m : 1, rowh - 4, TRUE);
    y += rowh + 2;
  }
  /* the panes shown, in the order C, A, B; side by side, or one under
   * another when the window is narrow */
  const int order[NPANE] = { 2, 0, 1, PV };
  const int on[NPANE] = { S.dec_a, S.dec_b, S.deep_on, S.sdr_both && S.rx_in == 2 };
  int vis[NPANE], np = 0;
  for (int i = 0; i < NPANE; i++) if (on[order[i]]) vis[np++] = order[i];
  const int stack = np > 1 && (W - (np + 1) * m) / np < (np > 3 ? 200 : 260);
  g_spl_n = 0;
  g_pane_stack = stack;
  /* spectrum + XY: smaller in a small window; View → Spectrum hides it.
   * Its height can be dragged (the splitter under it). */
  if (S.show_spec) {
    const int pmin = np ? (stack ? np * PANE_MIN_H + (np - 1) * SPL : PANE_MIN_H) + SPL + m : m;
    int sh = S.spec_h[S.wf ? 1 : 0];
    int room;
    if (sh <= 0) { sh = S.wf ? 210 : 120; room = (H - y) / 2; }
    else room = H - y - pmin;
    if (sh > room) sh = room < 50 ? 50 : room;
    g_spec_max = H - y - pmin > 50 ? H - y - pmin : 50;
    g_spec_sz = sh;
    const int xw = sh < 120 ? sh : 120;
    g_xy_rc.right = W - m; g_xy_rc.left = W - m - xw; g_xy_rc.top = y; g_xy_rc.bottom = y + sh;
    g_spec_rc.left = m; g_spec_rc.top = y; g_spec_rc.right = g_xy_rc.left - 4; g_spec_rc.bottom = y + sh;
    y += sh;
    if (np) {
      Splitter *sp = &g_spl[g_spl_n++];
      SetRect(&sp->rc, m, y, W - m, y + SPL);
      sp->kind = 0; sp->a = sp->b = -1; sp->vert = 0;
      y += SPL;
    } else y += 4;
  } else {
    SetRect(&g_spec_rc, 0, 0, 0, 0);
    SetRect(&g_xy_rc, 0, 0, 0, 0);
  }
  {
    const int lh = 18, bw = 46, bh = 22, fb = 24, hb = 40;
    ShowWindow(h_paneham, np && !S.show_ctl ? SW_SHOW : SW_HIDE);   /* else in the bar */
    /* the panes' sizes along the split: in proportion to their saved sizes
     * (dragged on the splitters between them), else equal */
    const int along = stack ? H - y - m : W - 2 * m;
    const int net = along - (np > 1 ? (np - 1) * SPL : 0);
    int wt[NPANE], sum = 0, eq = 0;
    memcpy(wt, stack ? S.pane_h : S.pane_w, sizeof wt);
    if (on[PV] && wt[PV] <= 0 && np > 1) {     /* a new pane beside dragged ones: their mean */
      for (int j = 0; j < np - 1; j++) sum += wt[vis[j]];
      wt[PV] = sum / (np - 1);
      sum = 0;
    }
    for (int j = 0; j < np; j++) { if (wt[vis[j]] <= 0) eq = 1; sum += wt[vis[j]]; }
    if (eq || sum <= 0) sum = np;
    int pos = 0, used = 0;
    for (int i = 0; i < NPANE; i++) {
      const int k = order[i], v = on[k] != 0;
      ShowWindow(h_lab[k], v ? SW_SHOW : SW_HIDE);
      ShowWindow(h_clr[k], v ? SW_SHOW : SW_HIDE);
      ShowWindow(h_rx[k], v ? SW_SHOW : SW_HIDE);
      ShowWindow(h_fm[k], v ? SW_SHOW : SW_HIDE);
      ShowWindow(h_fp[k], v ? SW_SHOW : SW_HIDE);
      ShowWindow(h_pause[k], v ? SW_SHOW : SW_HIDE);
    }
    for (int j = 0; j < np; j++) {
      const int k = vis[j];
      int sz = j == np - 1 ? net - used : (int)((long long)net * (eq ? 1 : wt[k]) / sum);
      if (sz < 1) sz = 1;
      used += sz;
      g_pane_sz[k] = sz;
      const int x0 = stack ? m : m + pos, cw = stack ? W - 2 * m : sz;
      const int y0 = stack ? y + pos : y, ph = stack ? sz : H - y - m;
      const int pw = fb + 4;                       /* pause / play */
      MoveWindow(h_pause[k], x0 + cw - bw - 2 * fb - 4 - pw, y0, fb, bh, TRUE);
      const int hw = (j == 0 && !S.show_ctl ? hb + 4 : 0) + pw;   /* HAM on the first pane */
      if (j == 0) MoveWindow(h_paneham, x0 + cw - bw - 2 * fb - 4 - hw, y0, hb, bh, TRUE);
      MoveWindow(h_lab[k], x0, y0 + 3, cw - bw - 2 * fb - 8 - hw > 10 ? cw - bw - 2 * fb - 8 - hw : 10, lh, TRUE);
      MoveWindow(h_fm[k], x0 + cw - bw - 2 * fb - 4, y0, fb, bh, TRUE);   /* font size (0.6.1) */
      MoveWindow(h_fp[k], x0 + cw - bw - fb - 4, y0, fb, bh, TRUE);
      MoveWindow(h_clr[k], x0 + cw - bw, y0, bw, bh, TRUE);
      MoveWindow(h_rx[k], x0, y0 + bh + 2, cw, ph - bh - 2 > 20 ? ph - bh - 2 : 20, TRUE);
      pos += sz;
      if (j < np - 1) {
        Splitter *sp = &g_spl[g_spl_n++];
        if (stack) SetRect(&sp->rc, m, y + pos, W - m, y + pos + SPL);
        else SetRect(&sp->rc, m + pos, y, m + pos + SPL, H - m);
        sp->kind = 1; sp->a = k; sp->b = vis[j + 1]; sp->vert = !stack;
        pos += SPL;
      }
    }
  }
  InvalidateRect(g_hwnd, NULL, TRUE);
}

static LRESULT CALLBACK wndproc(HWND h, UINT msg, WPARAM w, LPARAM l);

/* Settings (0.5.2): a tool window owned by the main one; its controls'
 * notifications go to the main window procedure as before. */
static LRESULT CALLBACK set_proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
  case WM_COMMAND:
    if (LOWORD(w) == ID_SETCLOSE || LOWORD(w) == IDCANCEL || LOWORD(w) == IDOK) {
      SetFocus(g_hwnd);                     /* commits a pending edit */
      ShowWindow(h, SW_HIDE);
      return 0;
    }
    return SendMessageW(g_hwnd, msg, w, l);
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORLISTBOX:
  case WM_CTLCOLORBTN:
  case WM_CTLCOLORSTATIC: {
    HBRUSH b = dk_ctlcolor(msg, (HDC)w, (HWND)l);
    if (b) return (LRESULT)b;
    break;
  }
  case WM_DRAWITEM:
    if (dk_drawitem((const DRAWITEMSTRUCT *)l)) return TRUE;
    break;
  case WM_CLOSE:
    SetFocus(g_hwnd);
    ShowWindow(h, SW_HIDE);
    return 0;
  }
  return DefWindowProcW(h, msg, w, l);
}

/* The application icon (resource 1, win/ionotty.rc): small for title bars, large for Alt+Tab. */
static HICON app_icon(int small) {
  static HICON ic[2];
  if (!ic[small])
    ic[small] = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1), IMAGE_ICON,
                                  GetSystemMetrics(small ? SM_CXSMICON : SM_CXICON),
                                  GetSystemMetrics(small ? SM_CYSMICON : SM_CYICON), LR_DEFAULTCOLOR);
  return ic[small];
}

static void settings_create(void) {
  WNDCLASSEXW wc = { sizeof wc };
  wc.lpfnWndProc = set_proc;
  wc.hInstance = GetModuleHandleW(NULL);
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
  wc.lpszClassName = L"IonoTTYSettings";
  wc.hIcon = app_icon(0);
  wc.hIconSm = app_icon(1);
  RegisterClassExW(&wc);
  RECT r = { 0, 0, 432, SET_CTL_Y + 110 };
  const DWORD st = WS_POPUP | WS_CAPTION | WS_SYSMENU, ex = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
  AdjustWindowRectEx(&r, st, FALSE, ex);
  g_set = CreateWindowExW(ex, L"IonoTTYSettings", L"IonoTTY by OK2ZAW — Settings", st, CW_USEDEFAULT, CW_USEDEFAULT,
                          r.right - r.left, r.bottom - r.top, g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
}

#define TCILOG_H 270
/* 0.7.1: expand/collapse the TCI log at the bottom of Settings */
static void tcilog_layout(void) {
  RECT r = { 0, 0, 432, SET_CTL_Y + 110 + (g_tcilog_open ? TCILOG_H : 0) };
  const DWORD st = (DWORD)GetWindowLongPtrW(g_set, GWL_STYLE), ex = (DWORD)GetWindowLongPtrW(g_set, GWL_EXSTYLE);
  AdjustWindowRectEx(&r, st, FALSE, ex);
  SetWindowPos(g_set, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
  const int y = SET_CTL_Y + 108, sw = g_tcilog_open ? SW_SHOW : SW_HIDE;
  MoveWindow(h_tcilog, 12, y, 408, TCILOG_H - 44, TRUE);
  MoveWindow(h_tcirecon, 12, y + TCILOG_H - 38, 100, 26, TRUE);
  MoveWindow(h_tcilogcopy, 230, y + TCILOG_H - 38, 90, 26, TRUE);
  MoveWindow(h_tcilogclr, 330, y + TCILOG_H - 38, 90, 26, TRUE);
  ShowWindow(h_tcilog, sw);
  ShowWindow(h_tcirecon, sw);
  ShowWindow(h_tcilogcopy, sw);
  ShowWindow(h_tcilogclr, sw);
  SetWindowTextW(h_tcilogbtn, g_tcilog_open ? L"TCI log <<" : L"TCI log >>");
  g_tcilog_serial = ~0u;
}

/* refresh the log view when something new was logged (GUI timer) */
static void tcilog_refresh(void) {
  if (!g_tcilog_open || !IsWindowVisible(g_set)) return;
  const unsigned ser = tci_log_serial();
  if (ser == g_tcilog_serial) return;
  g_tcilog_serial = ser;
  char *t = tci_log_text();
  if (!t) return;
  const int n = MultiByteToWideChar(CP_UTF8, 0, t, -1, NULL, 0);
  wchar_t *w = malloc((size_t)n * sizeof *w);
  if (w) {
    MultiByteToWideChar(CP_UTF8, 0, t, -1, w, n);
    SendMessageW(h_tcilog, WM_SETREDRAW, FALSE, 0);
    SetWindowTextW(h_tcilog, w);
    SendMessageW(h_tcilog, EM_SETSEL, (WPARAM)(n - 1), (LPARAM)(n - 1));
    SendMessageW(h_tcilog, EM_SCROLLCARET, 0, 0);
    SendMessageW(h_tcilog, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(h_tcilog, NULL, TRUE);
    free(w);
  }
  free(t);
}

static void tcilog_copy(void) {
  char *t = tci_log_text();
  if (!t) return;
  const int n = MultiByteToWideChar(CP_UTF8, 0, t, -1, NULL, 0);
  HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (size_t)n * sizeof(wchar_t));
  if (g) {
    MultiByteToWideChar(CP_UTF8, 0, t, -1, GlobalLock(g), n);
    GlobalUnlock(g);
    if (OpenClipboard(g_set)) {
      EmptyClipboard();
      if (!SetClipboardData(CF_UNICODETEXT, g)) GlobalFree(g);
      CloseClipboard();
    } else GlobalFree(g);
  }
  free(t);
}

static void set_label(int y, const wchar_t *t) {
  HWND h = mk(L"STATIC", t, SS_LEFT, 0);
  MoveWindow(h, 12, y + 3, 124, 20, TRUE);
}

static void settings_show(void) {
  RECT m, r;
  GetWindowRect(g_hwnd, &m);
  GetWindowRect(g_set, &r);
  SetWindowPos(g_set, NULL, m.left + 60, m.top + 60, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
  ShowWindow(g_set, SW_SHOW);
  SetForegroundWindow(g_set);
  (void)r;
}

/* ---- About (0.8.5): own window, the links open in the browser / mail ---- */
static const struct { const wchar_t *text, *url; int gap; } g_about[] = {
  { L"IonoTTY by OK2ZAW, version " APP_VERSION_W, NULL, 0 },
  { L"RTTY decoder with MMTTY compatible API. Support for FSK TNC - TinyFSK and EasyFSK, "
    L"EasyFSK PLUS. Including interface for N1MM+ and DXlog.", NULL, 12 },
  { L"Inspired by Dan OK1HRA and", NULL, 12 },
  { L"https://ok1hra.github.io/ionospotter/", L"https://ok1hra.github.io/ionospotter/", 0 },
  { L"Please visit", NULL, 8 },
  { L"https://github.com/ok2zaw/IonoTTY", L"https://github.com/ok2zaw/IonoTTY", 0 },
  { L"and", NULL, 0 },
  { L"https://hamparts.shop", L"https://hamparts.shop", 0 },
  { L"Thanks to DeepRTTY.", NULL, 8 },
  { L"Any comments are welcome at", NULL, 12 },
  { L"honza@ok2zaw.com", L"mailto:honza@ok2zaw.com", 0 },
  { L"VY73 Jan OK2ZAW", NULL, 12 },
  { L"GPL-3.0-or-later. DeepRTTY model weights: MIT (see deeprtty.NOTICE).", NULL, 12 },
};
#define NABOUT ((int)(sizeof g_about / sizeof g_about[0]))
#define ID_ABOUT0 900
static HFONT g_linkfont, g_boldfont;

static LRESULT CALLBACK about_proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
  case WM_COMMAND: {
    const int id = LOWORD(w);
    if (id == IDOK || id == IDCANCEL) { DestroyWindow(h); return 0; }
    if (id >= ID_ABOUT0 && id < ID_ABOUT0 + NABOUT && HIWORD(w) == STN_CLICKED && g_about[id - ID_ABOUT0].url)
      ShellExecuteW(h, L"open", g_about[id - ID_ABOUT0].url, NULL, NULL, SW_SHOWNORMAL);
    return 0;
  }
  case WM_CTLCOLORSTATIC: {
    const int id = GetDlgCtrlID((HWND)l);
    HBRUSH b = dk_ctlcolor(msg, (HDC)w, (HWND)l);
    SetBkMode((HDC)w, TRANSPARENT);
    if (id >= ID_ABOUT0 && id < ID_ABOUT0 + NABOUT && g_about[id - ID_ABOUT0].url)
      SetTextColor((HDC)w, S.theme ? g_pal.accent_txt : S.dark ? RGB(110, 165, 255) : RGB(0, 70, 200));
    return (LRESULT)(b ? b : GetSysColorBrush(COLOR_BTNFACE));
  }
  case WM_CTLCOLORBTN: {
    HBRUSH b = dk_ctlcolor(msg, (HDC)w, (HWND)l);
    if (b) return (LRESULT)b;
    break;
  }
  case WM_DRAWITEM:
    if (dk_drawitem((const DRAWITEMSTRUCT *)l)) return TRUE;
    break;
  case WM_SETCURSOR: {
    const int id = GetDlgCtrlID((HWND)w);
    if (id >= ID_ABOUT0 && id < ID_ABOUT0 + NABOUT && g_about[id - ID_ABOUT0].url) {
      SetCursor(LoadCursor(NULL, IDC_HAND));
      return TRUE;
    }
    break;
  }
  case WM_CLOSE:
    DestroyWindow(h);
    return 0;
  case WM_DESTROY:
    g_about_w = NULL;
    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
    return 0;
  }
  return DefWindowProcW(h, msg, w, l);
}

static void about_show(void) {
  if (g_about_w) { SetForegroundWindow(g_about_w); return; }
  static int reg;
  if (!reg) {
    WNDCLASSEXW wc = { sizeof wc };
    wc.lpfnWndProc = about_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"IonoTTYAbout";
    wc.hIcon = app_icon(0);
    wc.hIconSm = app_icon(1);
    RegisterClassExW(&wc);
    reg = 1;
  }
  if (!g_linkfont) {
    LOGFONTW lf;
    GetObjectW(g_font, sizeof lf, &lf);
    lf.lfUnderline = TRUE;
    g_linkfont = CreateFontIndirectW(&lf);
    lf.lfUnderline = FALSE;
    lf.lfWeight = FW_BOLD;
    g_boldfont = CreateFontIndirectW(&lf);
  }
  const int W = 420, M = 16, TW = W - 2 * M;
  const DWORD st = WS_POPUP | WS_CAPTION | WS_SYSMENU, ex = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
  g_about_w = CreateWindowExW(ex, L"IonoTTYAbout", L"About IonoTTY by OK2ZAW", st, 0, 0, 100, 100, g_hwnd, NULL,
                              GetModuleHandleW(NULL), NULL);
  HDC dc = GetDC(g_about_w);
  int y = M;
  for (int i = 0; i < NABOUT; i++) {
    y += g_about[i].gap;
    HFONT f = i == 0 ? g_boldfont : g_about[i].url ? g_linkfont : g_font;
    HGDIOBJ old = SelectObject(dc, f);
    RECT r = { 0, 0, TW, 0 };
    DrawTextW(dc, g_about[i].text, -1, &r, DT_CALCRECT | DT_WORDBREAK);
    SelectObject(dc, old);
    /* a link is only as wide as its text, so the hand cursor fits it */
    const int w = g_about[i].url ? r.right + 2 : TW;
    HWND c = CreateWindowExW(0, L"STATIC", g_about[i].text,
                             WS_CHILD | WS_VISIBLE | SS_LEFT | (g_about[i].url ? SS_NOTIFY : 0), M, y, w, r.bottom,
                             g_about_w, (HMENU)(INT_PTR)(ID_ABOUT0 + i), GetModuleHandleW(NULL), NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
    y += r.bottom + 2;
  }
  ReleaseDC(g_about_w, dc);
  y += 12;
  HWND ok = CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                            W - M - 80, y, 80, 26, g_about_w, (HMENU)IDOK, GetModuleHandleW(NULL), NULL);
  SendMessageW(ok, WM_SETFONT, (WPARAM)g_font, TRUE);
  y += 26 + M;
  RECT r = { 0, 0, W, y };
  AdjustWindowRectEx(&r, st, FALSE, ex);
  RECT m;
  GetWindowRect(g_hwnd, &m);
  const int ww = r.right - r.left, wh = r.bottom - r.top;
  int x = m.left + (m.right - m.left - ww) / 2, yy = m.top + (m.bottom - m.top - wh) / 2;
  if (x < 0) x = 0;
  if (yy < 0) yy = 0;
  SetWindowPos(g_about_w, NULL, x, yy, ww, wh, SWP_NOZORDER);
  EnableWindow(g_hwnd, FALSE);           /* modal, like the message box was */
  if (th_on()) dk_window(g_about_w);
  ShowWindow(g_about_w, SW_SHOW);
  SetFocus(ok);
}

#define ID_EFSK      1113         /* Settings: the EasyFSK window              */
#define ID_M_EFSK    1114         /* Settings → EasyFSK…                       */
#define ID_M_WK      1115         /* Settings → WinKeyer…                      */
#define ID_AFSKWIN   1117         /* Settings: the sound card AFSK window      */
#define ID_M_AFSK    1116         /* Settings → Sound card AFSK…               */

/* ---- Callsign databases window (0.10.0) ------------------------------------ */
#define ID_DB_CHK0   1000         /* + 0 SCP, 1 cty, 2 LoTW, 3 history */
#define ID_DB_DL0    1010         /* + DB_SCP / DB_CTY / DB_LOTW        */
#define ID_DB_ST0    1020         /* status lines, as ID_DB_CHK0        */
#define ID_DB_LDAYS  1030
#define ID_DB_HPATH  1031
#define ID_DB_BROWSE 1032
#define ID_DB_ASK    1033
#define ID_DB_ADAYS  1034
#define ID_DB_ALL    1035
#define ID_DB_SUM    1036

static void db_file_date(const wchar_t *path, wchar_t *out, int cap) {
  WIN32_FILE_ATTRIBUTE_DATA fa;
  SYSTEMTIME st;
  if (!GetFileAttributesExW(path, GetFileExInfoStandard, &fa) || !FileTimeToSystemTime(&fa.ftLastWriteTime, &st)) {
    swprintf(out, cap, L"no file");
    return;
  }
  swprintf(out, cap, L"file of %04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
}

static void db_win_refresh(void) {
  if (!g_db_w) return;
  for (int i = 0; i < 4; i++) {
    const int on = i == 0 ? S.db_scp : i == 1 ? S.db_cty : i == 2 ? S.db_lotw : S.db_hist;
    wchar_t t[200], d[64], p[MAX_PATH];
    if (i < 3) { db_path(i == 0 ? DB_SCP : i == 1 ? DB_CTY : DB_LOTW, p); db_file_date(p, d, 64); }
    else if (S.db_hist_path[0]) db_file_date(S.db_hist_path, d, 64);
    else wcscpy(d, L"no file chosen");
    const int n = i == 0 ? g_db_n[0] : i == 1 ? g_db_n[3] : i == 2 ? g_db_n[1] : g_db_n[2];
    if (!on) swprintf(t, 200, L"off (%ls)", d);
    else if (n < 0 || (i == 1 && !g_cty && n == 0)) swprintf(t, 200, L"%ls — cannot be read%ls", d, i < 3 ? L", use Download" : L"");
    else if (i == 1) swprintf(t, 200, L"%d entities, %ls", n, d);
    else swprintf(t, 200, L"%d calls, %ls", n, d);
    SetDlgItemTextW(g_db_w, ID_DB_ST0 + i, t);
  }
  wchar_t sum[260];
  swprintf(sum, 260, L"In use: %ls", g_scp_msg);
  SetDlgItemTextW(g_db_w, ID_DB_SUM, sum);
  EnableWindow(GetDlgItem(g_db_w, ID_DB_ALL), !g_dl_busy);
  for (int i = 0; i < DB_NDL; i++) EnableWindow(GetDlgItem(g_db_w, ID_DB_DL0 + i), !g_dl_busy);
}

static int db_get_int(int id, int def, int lo, int hi) {
  wchar_t b[32];
  GetDlgItemTextW(g_db_w, id, b, 32);
  const int v = _wtoi(b);
  return v < lo || v > hi ? def : v;
}

static LRESULT CALLBACK db_proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
  case WM_COMMAND: {
    const int id = LOWORD(w), code = HIWORD(w);
    if (id == IDOK || id == IDCANCEL) { SetFocus(h); DestroyWindow(h); return 0; }
    if (id >= ID_DB_CHK0 && id < ID_DB_CHK0 + 4 && code == BN_CLICKED) {
      const int on = IsDlgButtonChecked(h, id) == BST_CHECKED;
      int *v[4] = { &S.db_scp, &S.db_cty, &S.db_lotw, &S.db_hist };
      *v[id - ID_DB_CHK0] = on;
      scp_reload();
      return 0;
    }
    if (id >= ID_DB_DL0 && id < ID_DB_DL0 + DB_NDL) { scp_download(1 << (id - ID_DB_DL0)); return 0; }
    if (id == ID_DB_ALL) { scp_download(0); return 0; }
    if (id == ID_DB_ASK && code == BN_CLICKED) { S.db_ask = IsDlgButtonChecked(h, id) == BST_CHECKED; return 0; }
    if (id == ID_DB_LDAYS && code == EN_KILLFOCUS) {
      const int d = db_get_int(id, S.db_lotw_days, 0, 36500);
      if (d != S.db_lotw_days) { S.db_lotw_days = d; scp_reload(); }
      return 0;
    }
    if (id == ID_DB_ADAYS && code == EN_KILLFOCUS) { S.db_ask_days = db_get_int(id, S.db_ask_days, 1, 365); return 0; }
    if (id == ID_DB_HPATH && code == EN_KILLFOCUS) {
      wchar_t b[MAX_PATH];
      GetDlgItemTextW(h, id, b, MAX_PATH);
      if (wcscmp(b, S.db_hist_path)) { wcscpy(S.db_hist_path, b); scp_reload(); }
      return 0;
    }
    if (id == ID_DB_BROWSE) {
      wchar_t f[MAX_PATH];
      wcscpy(f, S.db_hist_path);
      OPENFILENAMEW of = { sizeof of };
      of.hwndOwner = h;
      of.lpstrFilter = L"Call history (*.txt)\0*.txt\0All files\0*.*\0";
      of.lpstrFile = f;
      of.nMaxFile = MAX_PATH;
      of.lpstrTitle = L"Call history file (N1MM format)";
      of.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
      if (GetOpenFileNameW(&of)) {
        wcscpy(S.db_hist_path, f);
        SetDlgItemTextW(h, ID_DB_HPATH, f);
        S.db_hist = 1;
        CheckDlgButton(h, ID_DB_CHK0 + 3, BST_CHECKED);
        scp_reload();
      }
      return 0;
    }
    return 0;
  }
  case WM_CTLCOLORSTATIC: {
    const int id = GetDlgCtrlID((HWND)l);
    HBRUSH b = dk_ctlcolor(msg, (HDC)w, (HWND)l);
    if (b && is_class((HWND)l, L"Edit")) return (LRESULT)b;
    SetBkMode((HDC)w, TRANSPARENT);
    if (id >= ID_DB_ST0 && id < ID_DB_ST0 + 4) SetTextColor((HDC)w, th_on() ? DK_DIM : RGB(90, 90, 90));
    return (LRESULT)(b ? b : GetSysColorBrush(COLOR_BTNFACE));
  }
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORLISTBOX:
  case WM_CTLCOLORBTN: {
    HBRUSH b = dk_ctlcolor(msg, (HDC)w, (HWND)l);
    if (b) return (LRESULT)b;
    break;
  }
  case WM_DRAWITEM:
    if (dk_drawitem((const DRAWITEMSTRUCT *)l)) return TRUE;
    break;
  case WM_CLOSE:
    SetFocus(h);
    DestroyWindow(h);
    return 0;
  case WM_DESTROY:
    g_db_w = NULL;
    SetForegroundWindow(g_hwnd);
    return 0;
  }
  return DefWindowProcW(h, msg, w, l);
}

static HWND db_ctl(const wchar_t *cls, const wchar_t *txt, DWORD style, int id, int x, int y, int w, int hh) {
  HWND c = CreateWindowExW(!wcscmp(cls, L"EDIT") ? WS_EX_CLIENTEDGE : 0, cls, txt, WS_CHILD | WS_VISIBLE | style,
                           x, y, w, hh, g_db_w, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
  SendMessageW(c, WM_SETFONT, (WPARAM)g_font, TRUE);
  return c;
}

static void db_show(void) {
  if (g_db_w) { SetForegroundWindow(g_db_w); return; }
  static int reg;
  if (!reg) {
    WNDCLASSEXW wc = { sizeof wc };
    wc.lpfnWndProc = db_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"IonoTTYDb";
    RegisterClassExW(&wc);
    reg = 1;
  }
  const int W = 470, M = 12, BX = W - M - 86;
  const DWORD st = WS_POPUP | WS_CAPTION | WS_SYSMENU, ex = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
  g_db_w = CreateWindowExW(ex, L"IonoTTYDb", L"IonoTTY by OK2ZAW — Callsign databases", st, 0, 0, 100, 100, g_hwnd,
                           NULL, GetModuleHandleW(NULL), NULL);
  const DWORD CB = BS_AUTOCHECKBOX | WS_TABSTOP, BT = BS_PUSHBUTTON | WS_TABSTOP, ED = ES_AUTOHSCROLL | WS_TABSTOP;
  int y = M;
  db_ctl(L"STATIC", L"Calls from these lists are suggested in blue (CALL). Each one is optional; "
                    L"the enabled lists are merged.", SS_LEFT, 0, M, y, W - 2 * M, 32);
  y += 38;
  db_ctl(L"BUTTON", L"MASTER.SCP: calls from contest logs (supercheckpartial.com)", CB, ID_DB_CHK0, M, y, BX - M - 6, 22);
  db_ctl(L"BUTTON", L"Download", BT, ID_DB_DL0 + DB_SCP, BX, y, 86, 24);
  db_ctl(L"STATIC", L"", SS_LEFT, ID_DB_ST0, M + 18, y + 24, BX - M - 24, 18);
  y += 48;
  db_ctl(L"BUTTON", L"cty.dat: prefix check of the calls read (country-files.com)", CB, ID_DB_CHK0 + 1, M, y, BX - M - 6, 22);
  db_ctl(L"BUTTON", L"Download", BT, ID_DB_DL0 + DB_CTY, BX, y, 86, 24);
  db_ctl(L"STATIC", L"", SS_LEFT, ID_DB_ST0 + 1, M + 18, y + 24, BX - M - 24, 18);
  y += 48;
  db_ctl(L"BUTTON", L"LoTW users (ARRL) who uploaded within", CB, ID_DB_CHK0 + 2, M, y, 236, 22);
  wchar_t b[32];
  swprintf(b, 32, L"%d", S.db_lotw_days);
  db_ctl(L"EDIT", b, ED | ES_NUMBER, ID_DB_LDAYS, M + 240, y, 52, 22);
  db_ctl(L"STATIC", L"days", SS_LEFT, 0, M + 298, y + 3, 40, 18);
  db_ctl(L"BUTTON", L"Download", BT, ID_DB_DL0 + DB_LOTW, BX, y, 86, 24);
  db_ctl(L"STATIC", L"", SS_LEFT, ID_DB_ST0 + 2, M + 18, y + 24, BX - M - 24, 18);
  y += 48;
  db_ctl(L"BUTTON", L"Call history file of the contest (N1MM format, e.g. CQWWRTTY.txt)", CB, ID_DB_CHK0 + 3, M, y,
         W - 2 * M, 22);
  y += 26;
  db_ctl(L"EDIT", S.db_hist_path, ED, ID_DB_HPATH, M + 18, y, BX - M - 24, 22);
  db_ctl(L"BUTTON", L"Browse…", BT, ID_DB_BROWSE, BX, y - 1, 86, 24);
  db_ctl(L"STATIC", L"", SS_LEFT, ID_DB_ST0 + 3, M + 18, y + 26, BX - M - 24, 18);
  y += 54;
  db_ctl(L"BUTTON", L"At start, offer to download files older than", CB, ID_DB_ASK, M, y, 270, 22);
  swprintf(b, 32, L"%d", S.db_ask_days);
  db_ctl(L"EDIT", b, ED | ES_NUMBER, ID_DB_ADAYS, M + 274, y, 40, 22);
  db_ctl(L"STATIC", L"days", SS_LEFT, 0, M + 320, y + 3, 40, 18);
  y += 32;
  db_ctl(L"STATIC", L"", SS_LEFT, ID_DB_SUM, M, y, W - 2 * M, 18);
  y += 28;
  db_ctl(L"BUTTON", L"Download all enabled", BT, ID_DB_ALL, M, y, 150, 26);
  HWND ok = db_ctl(L"BUTTON", L"Close", BT | BS_DEFPUSHBUTTON, IDOK, W - M - 86, y, 86, 26);
  y += 26 + M;
  CheckDlgButton(g_db_w, ID_DB_CHK0, S.db_scp ? BST_CHECKED : BST_UNCHECKED);
  CheckDlgButton(g_db_w, ID_DB_CHK0 + 1, S.db_cty ? BST_CHECKED : BST_UNCHECKED);
  CheckDlgButton(g_db_w, ID_DB_CHK0 + 2, S.db_lotw ? BST_CHECKED : BST_UNCHECKED);
  CheckDlgButton(g_db_w, ID_DB_CHK0 + 3, S.db_hist ? BST_CHECKED : BST_UNCHECKED);
  CheckDlgButton(g_db_w, ID_DB_ASK, S.db_ask ? BST_CHECKED : BST_UNCHECKED);
  RECT r = { 0, 0, W, y };
  AdjustWindowRectEx(&r, st, FALSE, ex);
  RECT m;
  GetWindowRect(g_hwnd, &m);
  const int ww = r.right - r.left, wh = r.bottom - r.top;
  int x = m.left + 60, yy = m.top + 60;
  if (x < 0) x = 0;
  if (yy < 0) yy = 0;
  SetWindowPos(g_db_w, NULL, x, yy, ww, wh, SWP_NOZORDER);
  db_win_refresh();
  if (th_on()) dk_window(g_db_w);
  ShowWindow(g_db_w, SW_SHOW);
  SetFocus(ok);
}

/* ---- STEREO RX window: two antennas on L and R (core/diversity.c) ---- */
#ifdef IONOTTY_DIV
#define ID_DIV_MODE   1200
#define ID_DIV_PH     1201
#define ID_DIV_RA     1202
#define ID_DIV_PHV    1203
#define ID_DIV_RAV    1204
#define ID_DIV_NF     1205
#define ID_DIV_NBW    1206
#define ID_DIV_TC     1207
#define ID_DIV_HOLD   1208
#define ID_DIV_ST0    1210       /* + 0..3 the meter lines */
#define ID_DIV_POLAR  1220
#define ID_DIV_SRC    1221
#define ID_DIV_LED    1222       /* the LED bars: SNR A, B, output, gain */
static DivStats g_divst;
static int      g_divst_ok;

static void div_apply(void) {
  EnterCriticalSection(&g_lock);
  div_apply_locked();
  LeaveCriticalSection(&g_lock);
}

/* the weight as a phasor: B against A, length by the ratio (0 dB = ring) */
static LRESULT CALLBACK div_polar_proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  if (msg == WM_PAINT) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    RECT r;
    GetClientRect(h, &r);
    HBRUSH bg = CreateSolidBrush(RGB(14, 18, 26));
    FillRect(dc, &r, bg);
    DeleteObject(bg);
    const int cx = (r.right) / 2, cy = (r.bottom) / 2, R = (r.right < r.bottom ? r.right : r.bottom) / 2 - 6;
    HPEN pg = CreatePen(PS_SOLID, 1, RGB(60, 70, 86)), o = SelectObject(dc, pg);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Ellipse(dc, cx - R, cy - R, cx + R + 1, cy + R + 1);
    Ellipse(dc, cx - R / 2, cy - R / 2, cx + R / 2 + 1, cy + R / 2 + 1);
    MoveToEx(dc, cx - R, cy, NULL); LineTo(dc, cx + R + 1, cy);
    MoveToEx(dc, cx, cy - R, NULL); LineTo(dc, cx, cy + R + 1);
    SelectObject(dc, ob);
    SelectObject(dc, o);
    DeleteObject(pg);
    if (g_divst_ok && g_divst.ratio_db < 90) {
      /* radius: R/2 at 0 dB, R at +20 dB, the centre at −20 dB */
      double rr = (g_divst.ratio_db + 20.0) / 40.0;
      if (rr < 0) rr = 0;
      if (rr > 1) rr = 1;
      const double a = g_divst.phase_deg * M_PI / 180.0;
      const int x = cx + (int)(rr * R * cos(a)), y = cy - (int)(rr * R * sin(a));
      HPEN pw = CreatePen(PS_SOLID, 3, g_divst.pick ? RGB(150, 155, 163) : RGB(240, 190, 60));
      o = SelectObject(dc, pw);
      MoveToEx(dc, cx, cy, NULL);
      LineTo(dc, x, y);
      SelectObject(dc, o);
      DeleteObject(pw);
    }
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(150, 155, 163));
    SelectObject(dc, g_font);
    TextOutW(dc, 4, 2, L"B / A", 5);
    EndPaint(h, &ps);
    return 0;
  }
  return DefWindowProcW(h, msg, w, l);
}

/* LED bars: SNR of A, B and the output, and the gain over the better antenna.
   Segments light up to the value; a peak marker holds 2 s, then falls. */
enum { LED_N = 4 };
static double g_led_v[LED_N], g_led_pk[LED_N];
static int    g_led_ok[LED_N], g_led_hold[LED_N];

static void div_led_update(void) {
  const DivStats *t = &g_divst;
  const int on = g_divst_ok;
  const double v[LED_N] = { t->snr_l_db, t->snr_r_db, t->snr_out_db, t->gain_db };
  const int ok[LED_N] = { on, on, on && t->steered, on && t->steered };
  for (int i = 0; i < LED_N; i++) {
    g_led_ok[i] = ok[i] && isfinite(v[i]) && v[i] > -90;
    if (!g_led_ok[i]) { g_led_pk[i] = -1e9; g_led_hold[i] = 0; continue; }
    g_led_v[i] = v[i];
    if (v[i] >= g_led_pk[i]) { g_led_pk[i] = v[i]; g_led_hold[i] = 20; }
    else if (g_led_hold[i] > 0) g_led_hold[i]--;
    else g_led_pk[i] -= 0.5;                                  /* 5 dB/s at 100 ms */
  }
}

static COLORREF led_col(int gain, double x, int lit) {
  COLORREF c;
  if (gain) c = x < -0.01 ? RGB(235, 80, 60) : x < 2.99 ? RGB(120, 200, 90) : RGB(60, 230, 110);
  else c = x < 6 ? RGB(235, 80, 60) : x < 12 ? RGB(240, 190, 60) : RGB(60, 230, 110);
  if (!lit) c = RGB(GetRValue(c) / 5 + 12, GetGValue(c) / 5 + 14, GetBValue(c) / 5 + 20);
  return c;
}

static LRESULT CALLBACK div_led_proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  if (msg != WM_PAINT) return DefWindowProcW(h, msg, w, l);
  PAINTSTRUCT ps;
  HDC wdc = BeginPaint(h, &ps);
  RECT r;
  GetClientRect(h, &r);
  HDC dc = CreateCompatibleDC(wdc);
  HBITMAP bm = CreateCompatibleBitmap(wdc, r.right, r.bottom), obm = SelectObject(dc, bm);
  HBRUSH bg = CreateSolidBrush(RGB(14, 18, 26));
  FillRect(dc, &r, bg);
  DeleteObject(bg);
  SetBkMode(dc, TRANSPARENT);
  HGDIOBJ of = SelectObject(dc, g_font);
  static const wchar_t *lab[LED_N] = { L"SNR A", L"SNR B", L"SNR out", L"Gain" };
  const int LW = 62, VW = 70, rows = LED_N, rh = (r.bottom - 4) / rows;
  const int x0 = LW, x1 = r.right - VW, NS = 24;
  const double seg = (double)(x1 - x0) / NS;
  for (int i = 0; i < rows; i++) {
    const int gain = i == 3, y = 2 + i * rh, bh = rh - 6;
    const double lo = -6.0, hi = gain ? 12.0 : 42.0;     /* gain 0.75 dB, SNR 2 dB a segment */
    SetTextColor(dc, RGB(150, 155, 163));
    RECT tr = { 4, y, LW - 4, y + rh - 2 };
    DrawTextW(dc, lab[i], -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    const double vv = g_led_ok[i] ? g_led_v[i] : -1e9;
    int pk = -1;
    if (g_led_ok[i]) {
      pk = (int)floor((g_led_pk[i] - lo) / (hi - lo) * NS);
      if (pk >= NS) pk = NS - 1;
    }
    for (int k = 0; k < NS; k++) {
      const double a = lo + (hi - lo) * k / NS, b = lo + (hi - lo) * (k + 1) / NS, mid = 0.5 * (a + b);
      int lit;
      if (gain) lit = g_led_ok[i] && (vv >= 0 ? (a >= -1e-9 && a < vv) : (b <= 1e-9 && b > vv));
      else lit = vv > a;
      if (k == pk && pk >= 0 && !(gain && g_led_pk[i] < 0)) lit = 1;
      HBRUSH sb = CreateSolidBrush(led_col(gain, mid, lit));
      RECT sr = { x0 + (int)(k * seg) + 1, y + 3, x0 + (int)((k + 1) * seg) - 1, y + 3 + bh };
      FillRect(dc, &sr, sb);
      DeleteObject(sb);
    }
    if (gain) {                                                   /* the 0 dB mark */
      const int zx = x0 + (int)((0 - lo) / (hi - lo) * NS * seg);
      HPEN pz = CreatePen(PS_SOLID, 1, RGB(200, 205, 213)), op = SelectObject(dc, pz);
      MoveToEx(dc, zx, y, NULL);
      LineTo(dc, zx, y + bh + 6);
      SelectObject(dc, op);
      DeleteObject(pz);
    }
    wchar_t b[24];
    if (g_led_ok[i]) swprintf(b, 24, gain ? L"%+.1f dB" : L"%.1f dB", vv);
    else wcscpy(b, L"\x2013");
    SetTextColor(dc, g_led_ok[i] ? RGB(225, 228, 233) : RGB(110, 115, 123));
    RECT vr = { x1 + 6, y, r.right - 4, y + rh - 2 };
    DrawTextW(dc, b, -1, &vr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
  }
  BitBlt(wdc, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY);
  SelectObject(dc, of);
  SelectObject(dc, obm);
  DeleteObject(bm);
  DeleteDC(dc);
  EndPaint(h, &ps);
  return 0;
}

static void div_win_values(void) {
  if (!g_div_w) return;
  wchar_t b[32];
  SendDlgItemMessageW(g_div_w, ID_DIV_MODE, CB_SETCURSEL, S.div_mode, 0);
  SendDlgItemMessageW(g_div_w, ID_DIV_PH, TBM_SETPOS, TRUE, (LPARAM)lround(S.div_phase));
  SendDlgItemMessageW(g_div_w, ID_DIV_RA, TBM_SETPOS, TRUE, (LPARAM)lround(S.div_ratio * 2.0));
  swprintf(b, 32, L"%+.0f\x00b0", S.div_phase);
  SetDlgItemTextW(g_div_w, ID_DIV_PHV, b);
  swprintf(b, 32, L"%+.1f dB", S.div_ratio);
  SetDlgItemTextW(g_div_w, ID_DIV_RAV, b);
  swprintf(b, 32, L"%.0f", S.div_null_hz);
  SetDlgItemTextW(g_div_w, ID_DIV_NF, b);
  swprintf(b, 32, L"%.0f", S.div_null_bw);
  SetDlgItemTextW(g_div_w, ID_DIV_NBW, b);
  swprintf(b, 32, L"%.1f", S.div_tc);
  SetDlgItemTextW(g_div_w, ID_DIV_TC, b);
  CheckDlgButton(g_div_w, ID_DIV_SRC, S.source == 3 ? BST_CHECKED : BST_UNCHECKED);
}

/* GUI timer: the meters */
static void div_win_refresh(void) {
  if (!g_div) return;
  EnterCriticalSection(&g_lock);
  div_stats(g_div, &g_divst);
  LeaveCriticalSection(&g_lock);
  g_divst_ok = S.source == 3;
  div_led_update();
  if (!g_div_w) return;
  InvalidateRect(GetDlgItem(g_div_w, ID_DIV_LED), NULL, FALSE);
  wchar_t b[160];
  const DivStats *t = &g_divst;
  if (S.source != 3) {
    SetDlgItemTextW(g_div_w, ID_DIV_ST0, L"Off: the channel in use is not \"Stereo RX\".");
    SetDlgItemTextW(g_div_w, ID_DIV_ST0 + 1, L"");
    SetDlgItemTextW(g_div_w, ID_DIV_ST0 + 2, L"");
    SetDlgItemTextW(g_div_w, ID_DIV_ST0 + 3, L"");
  } else if (!t->steered) {
    SetDlgItemTextW(g_div_w, ID_DIV_ST0, L"No station on the pair yet: listening on the reference antenna.");
    swprintf(b, 160, L"Noise coherence %.2f%ls", t->coh_noise, t->null_on ? L" \x00b7 null ON" : L"");
    SetDlgItemTextW(g_div_w, ID_DIV_ST0 + 1, b);
    SetDlgItemTextW(g_div_w, ID_DIV_ST0 + 2, t->overload ? L"Input clipping: one antenna alone" : L"");
    SetDlgItemTextW(g_div_w, ID_DIV_ST0 + 3, L"");
  } else {
    swprintf(b, 160, L"SNR  A %.1f dB   B %.1f dB   output %.1f dB", t->snr_l_db, t->snr_r_db, t->snr_out_db);
    SetDlgItemTextW(g_div_w, ID_DIV_ST0, b);
    swprintf(b, 160, L"Gain over the better antenna %+.1f dB", t->gain_db);
    SetDlgItemTextW(g_div_w, ID_DIV_ST0 + 1, b);
    swprintf(b, 160, L"Using: %ls \x00b7 reference %ls \x00b7 noise coherence %.2f%ls",
             t->pick == 1 ? L"A alone" : t->pick == 2 ? L"B alone" : L"both", t->ref ? L"B" : L"A",
             t->coh_noise, t->null_on ? L" \x00b7 null ON" : L"");
    SetDlgItemTextW(g_div_w, ID_DIV_ST0 + 2, b);
    if (t->ratio_db < 90) swprintf(b, 160, L"Weight: B against A %+.0f\x00b0 %+.1f dB%ls", t->phase_deg, t->ratio_db,
                                   t->overload ? L" \x00b7 input clipping" : L"");
    else swprintf(b, 160, L"Weight: B alone");
    SetDlgItemTextW(g_div_w, ID_DIV_ST0 + 3, b);
  }
  InvalidateRect(GetDlgItem(g_div_w, ID_DIV_POLAR), NULL, FALSE);
}

static double div_get_d(int id, double def, double lo, double hi) {
  wchar_t b[32];
  GetDlgItemTextW(g_div_w, id, b, 32);
  wchar_t *e;
  const double v = wcstod(b, &e);
  if (e == b || v < lo || v > hi) return def;
  return v;
}

static LRESULT CALLBACK div_proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
  case WM_COMMAND: {
    const int id = LOWORD(w), code = HIWORD(w);
    if (id == IDOK || id == IDCANCEL) { SetFocus(h); DestroyWindow(h); return 0; }
    if (id == ID_DIV_MODE && code == CBN_SELCHANGE) {
      S.div_mode = (int)SendDlgItemMessageW(h, id, CB_GETCURSEL, 0, 0);
      div_apply();
      return 0;
    }
    if (id == ID_DIV_SRC && code == BN_CLICKED) {
      S.source = IsDlgButtonChecked(h, id) == BST_CHECKED ? 3 : 0;
      ui_sync();
      return 0;
    }
    if ((id == ID_DIV_NF || id == ID_DIV_NBW || id == ID_DIV_TC) && code == EN_KILLFOCUS) {
      S.div_null_hz = div_get_d(ID_DIV_NF, S.div_null_hz, 100, 4000);
      S.div_null_bw = div_get_d(ID_DIV_NBW, S.div_null_bw, 20, 1000);
      S.div_tc = div_get_d(ID_DIV_TC, S.div_tc, 0.2, 10);
      div_apply();
      div_win_values();
      return 0;
    }
    if (id == ID_DIV_HOLD) {
      /* the weight in use becomes the manual one */
      if (g_divst_ok && g_divst.ratio_db < 90) {
        S.div_phase = g_divst.phase_deg;
        S.div_ratio = g_divst.ratio_db < -20 ? -20 : g_divst.ratio_db > 20 ? 20 : g_divst.ratio_db;
        S.div_mode = 3;
        div_apply();
        div_win_values();
      }
      return 0;
    }
    return 0;
  }
  case WM_HSCROLL: {
    const HWND c = (HWND)l;
    if (c == GetDlgItem(h, ID_DIV_PH) || c == GetDlgItem(h, ID_DIV_RA)) {
      S.div_phase = (double)SendDlgItemMessageW(h, ID_DIV_PH, TBM_GETPOS, 0, 0);
      S.div_ratio = 0.5 * (double)SendDlgItemMessageW(h, ID_DIV_RA, TBM_GETPOS, 0, 0);
      if (S.div_mode != 3) S.div_mode = 3;     /* turning the knob = manual */
      div_apply();
      div_win_values();
    }
    return 0;
  }
  case WM_CTLCOLORSTATIC: {
    HBRUSH b = dk_ctlcolor(msg, (HDC)w, (HWND)l);
    if (b && is_class((HWND)l, L"Edit")) return (LRESULT)b;
    SetBkMode((HDC)w, TRANSPARENT);
    return (LRESULT)(b ? b : GetSysColorBrush(COLOR_BTNFACE));
  }
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORLISTBOX:
  case WM_CTLCOLORBTN: {
    HBRUSH b = dk_ctlcolor(msg, (HDC)w, (HWND)l);
    if (b) return (LRESULT)b;
    break;
  }
  case WM_DRAWITEM:
    if (dk_drawitem((const DRAWITEMSTRUCT *)l)) return TRUE;
    break;
  case WM_CLOSE:
    SetFocus(h);
    DestroyWindow(h);
    return 0;
  case WM_DESTROY:
    g_div_w = NULL;
    settings_save();
    SetForegroundWindow(g_hwnd);
    return 0;
  }
  return DefWindowProcW(h, msg, w, l);
}

static HWND div_ctl(const wchar_t *cls, const wchar_t *txt, DWORD style, int id, int x, int y, int w, int hh) {
  HWND c = CreateWindowExW(!wcscmp(cls, L"EDIT") ? WS_EX_CLIENTEDGE : 0, cls, txt, WS_CHILD | WS_VISIBLE | style,
                           x, y, w, hh, g_div_w, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
  SendMessageW(c, WM_SETFONT, (WPARAM)g_font, TRUE);
  return c;
}

static void div_show(void) {
  if (g_div_w) { SetForegroundWindow(g_div_w); return; }
  static int reg;
  if (!reg) {
    WNDCLASSEXW wc = { sizeof wc };
    wc.lpfnWndProc = div_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"IonoTTYDiv";
    wc.hIcon = app_icon(0);
    wc.hIconSm = app_icon(1);
    RegisterClassExW(&wc);
    wc.lpfnWndProc = div_polar_proc;
    wc.lpszClassName = L"IonoTTYPolar";
    wc.hbrBackground = NULL;
    RegisterClassExW(&wc);
    wc.lpfnWndProc = div_led_proc;
    wc.lpszClassName = L"IonoTTYLed";
    RegisterClassExW(&wc);
    INITCOMMONCONTROLSEX ic = { sizeof ic, ICC_BAR_CLASSES };
    InitCommonControlsEx(&ic);
    reg = 1;
  }
  const int W = 470, M = 12, P = 120, LX = M, CX = M + 112;
  const DWORD st = WS_POPUP | WS_CAPTION | WS_SYSMENU, ex = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
  g_div_w = CreateWindowExW(ex, L"IonoTTYDiv", L"IonoTTY by OK2ZAW \x2014 Stereo RX", st, 0, 0, 100, 100, g_hwnd,
                            NULL, GetModuleHandleW(NULL), NULL);
  const DWORD ED = ES_AUTOHSCROLL | WS_TABSTOP;
  int y = M;
  div_ctl(L"STATIC", L"Two receivers on one clock, antenna A on the left channel and B on the right. "
                     L"The two are combined before the decoders.", SS_LEFT, 0, M, y, W - 2 * M, 32);
  y += 38;
  div_ctl(L"BUTTON", L"Use Stereo RX (the same as Settings: Channel)", BS_AUTOCHECKBOX | WS_TABSTOP, ID_DIV_SRC, M, y,
          W - 2 * M - P - 8, 22);
  y += 30;
  div_ctl(L"STATIC", L"Mode:", SS_LEFT, 0, LX, y + 3, 100, 20);
  HWND cb = div_ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, ID_DIV_MODE, CX, y, 200, 200);
  static const wchar_t *mn[8] = { L"Auto (recommended)", L"MRC (never a null)", L"Null a signal", L"Manual",
                                  L"A + B (sum)", L"Antenna A only", L"Antenna B only",
                                  L"Null the stronger station on the pair" };
  for (int i = 0; i < 8; i++) SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)mn[i]);
  y += 32;
  div_ctl(L"STATIC", L"Manual phase:", SS_LEFT, 0, LX, y + 3, 100, 20);
  HWND tp = div_ctl(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, ID_DIV_PH, CX - 4, y, 150, 26);
  SendMessageW(tp, TBM_SETRANGE, TRUE, MAKELPARAM(-180, 180));
  SendMessageW(tp, TBM_SETPAGESIZE, 0, 10);
  div_ctl(L"STATIC", L"", SS_LEFT, ID_DIV_PHV, CX + 150, y + 3, 64, 20);
  y += 30;
  div_ctl(L"STATIC", L"Manual B / A:", SS_LEFT, 0, LX, y + 3, 100, 20);
  HWND tr = div_ctl(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, ID_DIV_RA, CX - 4, y, 150, 26);
  SendMessageW(tr, TBM_SETRANGE, TRUE, MAKELPARAM(-40, 40));
  SendMessageW(tr, TBM_SETPAGESIZE, 0, 2);
  div_ctl(L"STATIC", L"", SS_LEFT, ID_DIV_RAV, CX + 150, y + 3, 64, 20);
  y += 32;
  div_ctl(L"STATIC", L"Null at / width:", SS_LEFT, 0, LX, y + 3, 110, 20);
  div_ctl(L"EDIT", L"", ED | ES_NUMBER, ID_DIV_NF, CX, y, 56, 22);
  div_ctl(L"STATIC", L"Hz", SS_LEFT, 0, CX + 60, y + 3, 20, 20);
  div_ctl(L"EDIT", L"", ED | ES_NUMBER, ID_DIV_NBW, CX + 86, y, 48, 22);
  div_ctl(L"STATIC", L"Hz", SS_LEFT, 0, CX + 138, y + 3, 20, 20);
  y += 30;
  div_ctl(L"STATIC", L"Averaging:", SS_LEFT, 0, LX, y + 3, 100, 20);
  div_ctl(L"EDIT", L"", ED, ID_DIV_TC, CX, y, 56, 22);
  div_ctl(L"STATIC", L"s", SS_LEFT, 0, CX + 60, y + 3, 20, 20);
  /* the phasor, right of the controls */
  CreateWindowExW(0, L"IonoTTYPolar", L"", WS_CHILD | WS_VISIBLE, W - M - P, M + 38, P, P, g_div_w,
                  (HMENU)(INT_PTR)ID_DIV_POLAR, GetModuleHandleW(NULL), NULL);
  y += 36;
  CreateWindowExW(0, L"IonoTTYLed", L"", WS_CHILD | WS_VISIBLE, M, y, W - 2 * M, 4 + 4 * 20, g_div_w,
                  (HMENU)(INT_PTR)ID_DIV_LED, GetModuleHandleW(NULL), NULL);
  y += 4 + 4 * 20 + 8;
  for (int i = 0; i < 4; i++) div_ctl(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, ID_DIV_ST0 + i, M, y + 20 * i, W - 2 * M, 18);
  y += 84;
  div_ctl(L"STATIC", L"Right-click a signal in the spectrum to null it.", SS_LEFT, 0, M, y + 4, 300, 18);
  div_ctl(L"BUTTON", L"Hold weight", BS_PUSHBUTTON | WS_TABSTOP, ID_DIV_HOLD, W - M - 86 - 96, y, 90, 26);
  HWND ok = div_ctl(L"BUTTON", L"Close", BS_PUSHBUTTON | BS_DEFPUSHBUTTON | WS_TABSTOP, IDOK, W - M - 86, y, 86, 26);
  y += 26 + M;
  RECT r = { 0, 0, W, y };
  AdjustWindowRectEx(&r, st, FALSE, ex);
  RECT m;
  GetWindowRect(g_hwnd, &m);
  int x = m.left + 60, yy = m.top + 60;
  if (x < 0) x = 0;
  if (yy < 0) yy = 0;
  SetWindowPos(g_div_w, NULL, x, yy, r.right - r.left, r.bottom - r.top, SWP_NOZORDER);
  div_win_values();
  div_win_refresh();
  if (th_on()) dk_window(g_div_w);
  ShowWindow(g_div_w, SW_SHOW);
  SetFocus(ok);
}
#endif

static void tune_cancel(void);
static void tx_abort_now(void);
static void backends_open(void);
static void tx_status(void);
static void sdr_follow_vfo(void);

/* ---- the SDR window: address, dial, antenna ---- */
enum { ID_SDR_HOST = 860, ID_SDR_VFO, ID_SDR_ANT, ID_SDR_DIV, ID_SDR_SWAP, ID_SDR_TAKE, ID_SDR_ST0 /* + 0..3 */,
       ID_SDR_V0 = 880 /* + 10 * VFO: */, SV_KHZ = 0, SV_DN, SV_UP, SV_LSB, SV_FOL,
       ID_SDR_NPORT = 900, ID_SDR_NMARK, ID_SDR_NST, ID_SDR_OFFS, ID_SDR_OFFST, ID_SDR_OFFM };

/* a frequency field: not under the user's hands while it is being typed in */
static void sdr_khz_show(HWND e, int v) {
  wchar_t b[32], old[32];
  if (GetFocus() == e && !sdr_led(v)) return;
  swprintf(b, 32, L"%.2f", sdr_shown(v) / 1000.0);
  GetWindowTextW(e, old, 32);
  if (wcscmp(b, old)) SetWindowTextW(e, b);
}

/* the SDR bar of the main window: which VFO, one antenna or Stereo RX */
static void sdr_bar_values(void) {
  for (int i = 0; i < 4; i++) {
    const int on = S.sdr_vfo == (i & 1) && (S.source == 3) == (i >= 2);
    if ((SendMessageW(h_sbar[i], BM_GETCHECK, 0, 0) == BST_CHECKED) != on)
      SendMessageW(h_sbar[i], BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
  }
  if ((SendMessageW(h_sboth, BM_GETCHECK, 0, 0) == BST_CHECKED) != S.sdr_both)
    SendMessageW(h_sboth, BM_SETCHECK, S.sdr_both ? BST_CHECKED : BST_UNCHECKED, 0);
  static const wchar_t *const AN[] = { L"ANT 1", L"ANT 2" };
  wchar_t old[16];
  GetWindowTextW(h_sant, old, 16);
  if (wcscmp(old, AN[S.sdr_ant - 1])) SetWindowTextW(h_sant, AN[S.sdr_ant - 1]);
  if (IsWindowEnabled(h_sant) != (S.source != 3)) EnableWindow(h_sant, S.source != 3);
  static const wchar_t *const BY[] = { L"", L" TCI", L" N1MM", L" DXLog" };
  for (int v = 0; v < 2; v++) {
    wchar_t t[24], o[24];
    sdr_khz_show(h_skhz[v], v);
    if (IsWindowEnabled(h_skhz[v]) == sdr_led(v)) EnableWindow(h_skhz[v], !sdr_led(v));
    swprintf(t, 24, L"%ls%ls%ls", g_sdr_lsb[v] ? L"LSB" : L"USB", BY[S.sdr_follow[v]], S.sdr_follow[v] && (!sdr_led(v) || (S.sdr_follow[v] == 3 && GetTickCount() - g_dxl_t > 5000)) ? L"?" : L"");
    GetWindowTextW(h_sby[v], o, 24);
    if (wcscmp(t, o)) SetWindowTextW(h_sby[v], t);
  }
}

static void sdr_win_dial(void) {
  sdr_bar_values();
  if (!g_sdr_w) return;
  for (int v = 0; v < 2; v++) {
    const int id = ID_SDR_V0 + 10 * v;
    sdr_khz_show(GetDlgItem(g_sdr_w, id + SV_KHZ), v);
    SendDlgItemMessageW(g_sdr_w, id + SV_LSB, CB_SETCURSEL, g_sdr_lsb[v] ? 0 : 1, 0);
    SendDlgItemMessageW(g_sdr_w, id + SV_FOL, CB_SETCURSEL, S.sdr_follow[v], 0);
    for (int i = SV_KHZ; i <= SV_UP; i++) EnableWindow(GetDlgItem(g_sdr_w, id + i), !sdr_led(v));
    EnableWindow(GetDlgItem(g_sdr_w, id + SV_LSB), !(sdr_led(v) && S.sdr_follow[v] == 1));   /* N1MM does not say */
  }
}

/* a dial moved: the SDR, the RF scale and the spectrum's direction follow */
static void sdr_redial(void) {
  const int was = spec_mirrored();
  const long long f = rx_vfo();
  sdr_dial();
  for (int v = 0; v < 2; v++) sdr_tune(g_sdr, v, g_sdr_hz[v], g_sdr_lsb[v]);
  if (spec_mirrored() != was) spec_dir_changed();
  if (S.rf_scale && rx_vfo() != f) InvalidateRect(g_hwnd, &g_spec_rc, FALSE);
  sdr_win_dial();
  if (S.rx_in == 2) tx_status();
}
static void sdr_follow_vfo(void) { if (S.sdr_follow[0] || S.sdr_follow[1]) sdr_redial(); }

static void sdr_win_values(void) {
  if (S.source == 1 || S.source == 2) S.sdr_ant = S.source;
  sdr_bar_values();
  if (!g_sdr_w) return;
  SetDlgItemTextW(g_sdr_w, ID_SDR_HOST, S.sdr_host);
  SendDlgItemMessageW(g_sdr_w, ID_SDR_VFO, CB_SETCURSEL, S.sdr_vfo, 0);
  SendDlgItemMessageW(g_sdr_w, ID_SDR_ANT, CB_SETCURSEL, S.source == 3 ? 2 : S.sdr_ant - 1, 0);
  {
    wchar_t b[16];
    swprintf(b, 16, L"%d", S.n1mm_port);
    SetDlgItemTextW(g_sdr_w, ID_SDR_NPORT, b);
    swprintf(b, 16, S.dig_mark || S.dig_offs >= 0 ? L"%d" : L"", S.dig_mark ? S.mark_preset : S.dig_offs);
    SetDlgItemTextW(g_sdr_w, ID_SDR_OFFS, b);
    EnableWindow(GetDlgItem(g_sdr_w, ID_SDR_OFFS), !S.dig_mark);
    CheckDlgButton(g_sdr_w, ID_SDR_OFFM, S.dig_mark ? BST_CHECKED : BST_UNCHECKED);
  }
  CheckDlgButton(g_sdr_w, ID_SDR_NMARK, S.n1mm_mark ? BST_CHECKED : BST_UNCHECKED);
  CheckDlgButton(g_sdr_w, ID_SDR_SWAP, S.sdr_swap ? BST_CHECKED : BST_UNCHECKED);
  sdr_win_dial();
}

static void sdr_line(int i, const wchar_t *t) {
  wchar_t old[200];
  GetDlgItemTextW(g_sdr_w, ID_SDR_ST0 + i, old, 200);
  if (wcscmp(old, t)) SetDlgItemTextW(g_sdr_w, ID_SDR_ST0 + i, t);
}
static void sdr_win_refresh(void) {
  if (!g_sdr_w) return;
  wchar_t b[4][200] = { L"", L"", L"", L"" };
  SdrStats q;
  memset(&q, 0, sizeof q);
  if (g_sdr) sdr_stats(g_sdr, &q);
  if (S.rx_in != 2) wcscpy(b[0], L"Off: Settings \x2192 Receive from is not the SDR.");
  else if (!g_sdr) wcscpy(b[0], L"Stopped.");
  else if (q.state == SDR_BUSY) {
    swprintf(b[0], 200, L"%hs is in use by another program.", q.ip);
    wcscpy(b[1], L"Take over ends the reception there.");
  } else if (q.state == SDR_SEARCH) {
    wcscpy(b[0], L"Looking for the SDR\x2026");
    wcscpy(b[1], L"Is the HPSDR receiver running on it, in the same network?");
  } else {
    swprintf(b[0], 200, L"Receiving from %hs%ls, %u packets, %u lost.", q.ip,
             q.shared == 1 ? L" through the other IonoTTY" : q.shared == 2 ? L", shared with another IonoTTY" : L"", q.packets, q.lost);
    swprintf(b[1], 200, L"VFO %c, 48 kHz: IN1 %.0f dBFS, IN2 %.0f dBFS. Gain %.0f dB.", L'A' + S.sdr_vfo, q.lev_db[0], q.lev_db[1], q.gain_db);
    if (q.led_hz) {
      swprintf(b[2], 200, L"The other IonoTTY has VFO %c too and keeps it on %.2f kHz.", L'A' + S.sdr_vfo, (q.led_hz - sdr_shift(S.sdr_vfo)) / 1000.0);
      wcscpy(b[3], L"Choose the other VFO in one of the two windows.");
    } else if (q.same_input) {
      wcscpy(b[2], L"IN1 and IN2 are the same input here: no Stereo RX this way.");
      wcscpy(b[3], L"Set the inputs in start.sh on the SDR to 1 2 1 2 1 2 1 2.");
    }
  }
  for (int i = 0; i < 4; i++) sdr_line(i, b[i]);
  {
    wchar_t t[80], o[80];
    const int st = n1mm_state(g_n1mm);
    if (!g_n1mm) wcscpy(t, L"not used");
    else if (st == 2) wcscpy(t, L"port taken by another program");
    else if (st != 1) wcscpy(t, L"no packets yet");
    else swprintf(t, 80, L"1: %.2f   2: %.2f", g_n1mm_hz[0] / 1000.0, g_n1mm_hz[1] / 1000.0);
    GetDlgItemTextW(g_sdr_w, ID_SDR_NST, o, 80);
    if (wcscmp(t, o)) SetDlgItemTextW(g_sdr_w, ID_SDR_NST, t);
    if (S.dig_mark) wcscpy(t, L"Hz, the mark in Settings");
    else if (S.dig_offs >= 0) wcscpy(t, L"Hz, the radio's setting (empty = from TCI)");
    else if (g_tci_offs >= 0) swprintf(t, 80, L"Hz: %d from TCI", g_tci_offs);
    else wcscpy(t, g_tci_offs == -2 ? L"Hz: TCI does not say, copy it from the radio" : L"Hz (empty = from TCI)");
    GetDlgItemTextW(g_sdr_w, ID_SDR_OFFST, o, 80);
    if (wcscmp(t, o)) SetDlgItemTextW(g_sdr_w, ID_SDR_OFFST, t);
  }
  EnableWindow(GetDlgItem(g_sdr_w, ID_SDR_TAKE), g_sdr && q.state == SDR_BUSY);
}

static void sdr_khz_set(int v, double khz) {
  const double hz = floor(khz * 1000.0 + 0.5);
  if (hz >= SDR_HZ_MIN && hz <= SDR_HZ_MAX) S.sdr_hz[v] = (int)hz;
  sdr_redial();
}
static void sdr_khz_read(HWND f, int v) {
  if (sdr_led(v)) return;                    /* the field shows the radio's dial */
  wchar_t b[32], *e;
  GetWindowTextW(f, b, 32);
  for (wchar_t *c = b; *c; c++) if (*c == L',') *c = L'.';
  const double k = wcstod(b, &e);
  if (e != b) sdr_khz_set(v, k + sdr_shift(v) / 1000.0);
  swprintf(b, 32, L"%.2f", sdr_shown(v) / 1000.0);
  SetWindowTextW(f, b);
}

/* What is decoded here: a VFO, from antenna 1, 2 or both (source 3). */
static int g_sdr_quiet;                      /* the choice is DXLog's, not a click: no window comes up */
static void sdr_choose(int vfo, int source) {
  const int was = spec_mirrored(), stereo = source == 3 && S.source != 3;
  if (vfo != S.sdr_vfo) {
    S.sdr_stereo[S.sdr_vfo] = S.source == 3;
    S.sdr_vfo = vfo;
    sdr_listen(g_sdr, vfo);
    rx_flush(PV);
    EnterCriticalSection(&g_lock);
    chan_rebuild_locked(1);
    LeaveCriticalSection(&g_lock);
    if (S.sdr_both && !g_txmon) { static SpecView t; t = g_sv[0]; g_sv[0] = g_sv[1]; g_sv[1] = t; }
  }
  S.source = source;
  ui_sync();
  if (spec_mirrored() != was) spec_dir_changed();
  if (S.rf_scale) InvalidateRect(g_hwnd, &g_spec_rc, FALSE);
  tx_status();
  sdr_win_refresh();
#ifdef IONOTTY_DIV
  div_win_values();
  if (stereo && !g_div_w && !g_sdr_quiet) div_show();
#else
  (void)stereo;
#endif
}

static void sdr_follow_set(int v, int who) {
  const int had = want_tci();
  if (!who && sdr_led(v)) { S.sdr_hz[v] = g_sdr_hz[v]; S.sdr_lsb[v] = g_sdr_lsb[v]; }   /* stay where the radio left it */
  S.sdr_follow[v] = who;
  if (want_tci() != had) {                   /* TCI is there for the dial alone */
    tune_cancel();
    tx_abort_now();
    backends_open();
  }
  n1mm_apply(0);
  settings_enable();
  sdr_redial();
  sdr_win_refresh();
}

static void sdr_host_read(void) {
  wchar_t b[64], *c = b;
  GetDlgItemTextW(g_sdr_w, ID_SDR_HOST, b, 64);
  while (*c == L' ') c++;
  for (size_t n = wcslen(c); n && c[n - 1] == L' '; ) c[--n] = 0;
  if (!wcscmp(c, S.sdr_host)) return;
  wcscpy(S.sdr_host, c);
  if (S.rx_in == 2) audio_start();
}

static LRESULT CALLBACK sdr_proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
  case WM_COMMAND: {
    const int id = LOWORD(w), code = HIWORD(w);
    if (id == IDOK) {                /* Enter in a field takes the field */
      const HWND f = GetFocus();
      for (int v = 0; v < 2; v++)
        if (f && f == GetDlgItem(h, ID_SDR_V0 + 10 * v + SV_KHZ)) { sdr_khz_read(f, v); SendMessageW(f, EM_SETSEL, 0, -1); return 0; }
      if (f && f == GetDlgItem(h, ID_SDR_HOST)) { sdr_host_read(); return 0; }
    }
    if (id == IDOK || id == IDCANCEL) { SetFocus(h); DestroyWindow(h); return 0; }
    if (id == ID_SDR_HOST && code == EN_KILLFOCUS) sdr_host_read();
    else if (id >= ID_SDR_V0 && id < ID_SDR_V0 + 20) {
      const int v = (id - ID_SDR_V0) / 10, k = (id - ID_SDR_V0) % 10;
      if (k == SV_KHZ && code == EN_KILLFOCUS) sdr_khz_read((HWND)l, v);
      else if (k == SV_DN || k == SV_UP) sdr_khz_set(v, (S.sdr_hz[v] + (k == SV_UP ? 100 : -100)) / 1000.0);
      else if (k == SV_LSB && code == CBN_SELCHANGE) {
        const int was = sdr_shift(v);        /* the number stays */
        S.sdr_lsb[v] = SendDlgItemMessageW(h, id, CB_GETCURSEL, 0, 0) == 0;
        S.sdr_hz[v] += sdr_shift(v) - was;
        sdr_redial();
      } else if (k == SV_FOL && code == CBN_SELCHANGE) sdr_follow_set(v, (int)SendDlgItemMessageW(h, id, CB_GETCURSEL, 0, 0));
    } else if (id == ID_SDR_NPORT && code == EN_KILLFOCUS) {
      const int p = (int)GetDlgItemInt(h, id, NULL, FALSE);
      if (p >= 1025 && p <= 65535 && p != S.n1mm_port) { S.n1mm_port = p; n1mm_apply(1); sdr_redial(); }
      SetDlgItemInt(h, id, (UINT)S.n1mm_port, FALSE);
    } else if (id == ID_SDR_OFFM && code == BN_CLICKED) {
      S.dig_mark = IsDlgButtonChecked(h, id) == BST_CHECKED;
      sdr_redial();
      sdr_win_values();
      if (S.rf_scale) InvalidateRect(g_hwnd, &g_spec_rc, FALSE);
      sdr_win_refresh();
    } else if (id == ID_SDR_OFFS && code == EN_KILLFOCUS && !S.dig_mark) {
      BOOL ok = FALSE;
      const int o = (int)GetDlgItemInt(h, id, &ok, FALSE);
      S.dig_offs = ok && o <= 4000 ? o : -1;
      if (!ok || o > 4000) SetDlgItemTextW(h, id, L"");
      sdr_redial();
      if (S.rf_scale) InvalidateRect(g_hwnd, &g_spec_rc, FALSE);
      sdr_win_refresh();
    } else if (id == ID_SDR_NMARK && code == BN_CLICKED) {
      S.n1mm_mark = IsDlgButtonChecked(h, id) == BST_CHECKED;
      sdr_redial();
    } else if (id == ID_SDR_VFO && code == CBN_SELCHANGE) {
      sdr_choose(SendDlgItemMessageW(h, id, CB_GETCURSEL, 0, 0) == 1, S.source);
    } else if (id == ID_SDR_ANT && code == CBN_SELCHANGE) {
      sdr_choose(S.sdr_vfo, (int)SendDlgItemMessageW(h, id, CB_GETCURSEL, 0, 0) + 1);
#ifdef IONOTTY_DIV
    } else if (id == ID_SDR_DIV) {
      div_show();
#endif
    } else if (id == ID_SDR_SWAP && code == BN_CLICKED) {
      S.sdr_swap = IsDlgButtonChecked(h, id) == BST_CHECKED;
      sdr_set_swap(g_sdr, S.sdr_swap);
    } else if (id == ID_SDR_TAKE) sdr_takeover(g_sdr);
    return 0;
  }
  case WM_CTLCOLORSTATIC: {
    HBRUSH b = dk_ctlcolor(msg, (HDC)w, (HWND)l);
    if (b && is_class((HWND)l, L"Edit")) return (LRESULT)b;
    SetBkMode((HDC)w, TRANSPARENT);
    return (LRESULT)(b ? b : GetSysColorBrush(COLOR_BTNFACE));
  }
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORLISTBOX:
  case WM_CTLCOLORBTN: {
    HBRUSH b = dk_ctlcolor(msg, (HDC)w, (HWND)l);
    if (b) return (LRESULT)b;
    break;
  }
  case WM_DRAWITEM:
    if (dk_drawitem((const DRAWITEMSTRUCT *)l)) return TRUE;
    break;
  case WM_CLOSE:
    SetFocus(h);
    DestroyWindow(h);
    return 0;
  case WM_DESTROY:
    g_sdr_w = NULL;
    settings_save();
    SetForegroundWindow(g_hwnd);
    return 0;
  }
  return DefWindowProcW(h, msg, w, l);
}

static HWND sdr_ctl(const wchar_t *cls, const wchar_t *txt, DWORD style, int id, int x, int y, int w, int hh) {
  HWND c = CreateWindowExW(!wcscmp(cls, L"EDIT") ? WS_EX_CLIENTEDGE : 0, cls, txt, WS_CHILD | WS_VISIBLE | style,
                           x, y, w, hh, g_sdr_w, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
  SendMessageW(c, WM_SETFONT, (WPARAM)g_font, TRUE);
  return c;
}

static void sdr_show(void) {
  if (g_sdr_w) { SetForegroundWindow(g_sdr_w); return; }
  static int reg;
  if (!reg) {
    WNDCLASSEXW wc = { sizeof wc };
    wc.lpfnWndProc = sdr_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"IonoTTYSdr";
    wc.hIcon = app_icon(0);
    wc.hIconSm = app_icon(1);
    RegisterClassExW(&wc);
    reg = 1;
  }
  const int W = 462, M = 12, CX = M + 112;
  const DWORD st = WS_POPUP | WS_CAPTION | WS_SYSMENU, ex = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
  g_sdr_w = CreateWindowExW(ex, L"IonoTTYSdr", L"IonoTTY by OK2ZAW \x2014 SDR", st, 0, 0, 100, 100, g_hwnd,
                            NULL, GetModuleHandleW(NULL), NULL);
  int y = M;
  sdr_ctl(L"STATIC", L"SDR address:", SS_LEFT, 0, M, y + 3, 108, 20);
  sdr_ctl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, ID_SDR_HOST, CX, y, 140, 22);
  sdr_ctl(L"STATIC", L"(empty = find it)", SS_LEFT, 0, CX + 150, y + 3, 140, 20);
  y += 32;
  for (int v = 0; v < 2; v++) {
    const int id = ID_SDR_V0 + 10 * v;
    sdr_ctl(L"STATIC", v ? L"VFO B kHz:" : L"VFO A kHz:", SS_LEFT, 0, M, y + 3, 108, 20);
    sdr_ctl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, id + SV_KHZ, CX, y, 80, 22);
    sdr_ctl(L"BUTTON", L"\x2212", BS_PUSHBUTTON | WS_TABSTOP, id + SV_DN, CX + 84, y - 1, 24, 24);
    sdr_ctl(L"BUTTON", L"+", BS_PUSHBUTTON | WS_TABSTOP, id + SV_UP, CX + 110, y - 1, 24, 24);
    HWND m = sdr_ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, id + SV_LSB, CX + 140, y - 1, 62, 120);
    SendMessageW(m, CB_ADDSTRING, 0, (LPARAM)L"LSB");
    SendMessageW(m, CB_ADDSTRING, 0, (LPARAM)L"USB");
    HWND fo = sdr_ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, id + SV_FOL, CX + 210, y - 1, 116, 120);
    SendMessageW(fo, CB_ADDSTRING, 0, (LPARAM)L"set here");
    SendMessageW(fo, CB_ADDSTRING, 0, (LPARAM)(v ? L"TCI VFO B" : L"TCI VFO A"));
    SendMessageW(fo, CB_ADDSTRING, 0, (LPARAM)(v ? L"N1MM radio 2" : L"N1MM radio 1"));
    SendMessageW(fo, CB_ADDSTRING, 0, (LPARAM)(v ? L"DXLog radio 2" : L"DXLog radio 1"));
    y += 30;
  }
  sdr_ctl(L"STATIC", L"N1MM UDP port:", SS_LEFT, 0, M, y + 3, 108, 20);
  sdr_ctl(L"EDIT", L"", ES_NUMBER | ES_AUTOHSCROLL | WS_TABSTOP, ID_SDR_NPORT, CX, y, 60, 22);
  sdr_ctl(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, ID_SDR_NST, CX + 70, y + 3, 260, 20);
  y += 30;
  sdr_ctl(L"STATIC", L"DIGL/U offset:", SS_LEFT, 0, M, y + 3, 108, 20);
  sdr_ctl(L"EDIT", L"", ES_NUMBER | ES_AUTOHSCROLL | WS_TABSTOP, ID_SDR_OFFS, CX, y, 60, 22);
  sdr_ctl(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, ID_SDR_OFFST, CX + 70, y + 3, 266, 20);
  y += 26;
  sdr_ctl(L"BUTTON", L"Offset = the mark in Settings", BS_AUTOCHECKBOX | WS_TABSTOP, ID_SDR_OFFM, CX, y, 320, 22);
  y += 24;
  sdr_ctl(L"BUTTON", L"N1MM's frequency is the mark (radio in FSK)", BS_AUTOCHECKBOX | WS_TABSTOP, ID_SDR_NMARK, CX, y, 320, 22);
  y += 34;
  sdr_ctl(L"STATIC", L"Decode here:", SS_LEFT, 0, M, y + 3, 108, 20);
  HWND dv = sdr_ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, ID_SDR_VFO, CX, y - 1, 190, 120);
  SendMessageW(dv, CB_ADDSTRING, 0, (LPARAM)L"VFO A (radio 1)");
  SendMessageW(dv, CB_ADDSTRING, 0, (LPARAM)L"VFO B (radio 2)");
  y += 30;
  sdr_ctl(L"STATIC", L"Antenna:", SS_LEFT, 0, M, y + 3, 108, 20);
  HWND a = sdr_ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, ID_SDR_ANT, CX, y - 1, 190, 160);
  SendMessageW(a, CB_ADDSTRING, 0, (LPARAM)L"1 (IN1)");
  SendMessageW(a, CB_ADDSTRING, 0, (LPARAM)L"2 (IN2)");
#ifdef IONOTTY_DIV
  SendMessageW(a, CB_ADDSTRING, 0, (LPARAM)L"Stereo RX (IN1 + IN2)");
  sdr_ctl(L"BUTTON", L"Stereo RX\x2026", BS_PUSHBUTTON | WS_TABSTOP, ID_SDR_DIV, CX + 198, y - 2, 94, 24);
#endif
  y += 30;
  sdr_ctl(L"BUTTON", L"Swap I and Q (stations mirrored)", BS_AUTOCHECKBOX | WS_TABSTOP, ID_SDR_SWAP, CX, y, 260, 22);
  y += 34;
  for (int i = 0; i < 4; i++) sdr_ctl(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, ID_SDR_ST0 + i, M, y + 20 * i, W - 2 * M, 18);
  y += 88;
  sdr_ctl(L"BUTTON", L"Take over", BS_PUSHBUTTON | WS_TABSTOP, ID_SDR_TAKE, W - M - 86 - 96, y, 90, 26);
  HWND ok = sdr_ctl(L"BUTTON", L"Close", BS_PUSHBUTTON | BS_DEFPUSHBUTTON | WS_TABSTOP, IDOK, W - M - 86, y, 86, 26);
  y += 26 + M;
  RECT r = { 0, 0, W, y }, mr;
  AdjustWindowRectEx(&r, st, FALSE, ex);
  GetWindowRect(g_hwnd, &mr);
  const int x = mr.left + 90 < 0 ? 0 : mr.left + 90, yy = mr.top + 90 < 0 ? 0 : mr.top + 90;
  SetWindowPos(g_sdr_w, NULL, x, yy, r.right - r.left, r.bottom - r.top, SWP_NOZORDER);
  sdr_dial();
  sdr_win_values();
  sdr_win_refresh();
  if (th_on()) dk_window(g_sdr_w);
  ShowWindow(g_sdr_w, SW_SHOW);
  SetFocus(ok);
}

/* ---- the band window: spectrum and waterfall of all the SDR receives ----
 * 48 kHz around the VFO decoded here, in RF frequencies. The history keeps
 * each frame with its own frequency, so it stays right when the dial moves.
 * A click tunes a VFO that is set here; the wheel zooms. */
#define PAN_ROWS 600
#define PAN_BIN  (48000.0 / PAN_N)
static const int g_pan_spans[] = { 48000, 24000, 12000, 6000, 3000 };
static short   (*g_pan_hist)[PAN_N];
static long     *g_pan_rhz;                 /* the frequency in the middle of each row */
static int       g_pan_head, g_pan_cnt, g_pan_ants;
static unsigned  g_pan_seq;
static float     g_pan_avg[PAN_N];
static double    g_pan_floor, g_pan_top;    /* dBFS: the noise, the scale's top */
static double    g_pan_off;                 /* middle of the view from the dial, Hz */
static DWORD     g_pan_t, g_pan_tmsg;       /* when the SDR last sent something; the last hint */
static int       g_pan_live;                /* it did within PAN_QUIET ms       */
#define PAN_QUIET 1500
static int       g_pan_mx = -1;             /* the pointer over the window      */
static wchar_t   g_pan_msg[120];
static HBITMAP   g_pan_bmp;
static uint32_t *g_pan_px;
static int       g_pan_bw, g_pan_bh;
enum { PAN_TITLE = 18, PAN_SCALE = 18 };

static int pan_span(void) { return g_pan_spans[S.pan_zoom]; }
static double pan_x2f(double x, int w) { return g_sdr_hz[S.sdr_vfo] + g_pan_off + (x / w - 0.5) * pan_span(); }
static int pan_f2x(double f, int w) { return (int)floor(((f - g_sdr_hz[S.sdr_vfo] - g_pan_off) / pan_span() + 0.5) * w); }
static int pan_spec_h(int h) { const int s = (h - PAN_SCALE) * 2 / 5; return s < 60 ? 60 : s; }
static void pan_clamp(void) {
  const double m = 24000 - pan_span() / 2.0;
  if (g_pan_off > m) g_pan_off = m;
  if (g_pan_off < -m) g_pan_off = -m;
}

static void pan_row(uint32_t *px, int w, const short *db, long hz) {
  const double lo = g_pan_floor + 2, f0 = pan_x2f(0, w), df = (double)pan_span() / w;
  for (int x = 0; x < w; x++) {
    const double b = (f0 + x * df - hz) / PAN_BIN + PAN_N / 2;
    int a = (int)ceil(b), e = (int)ceil(b + df / PAN_BIN) - 1;
    if (e < a) e = a;
    int m = -32768;
    for (; a <= e; a++) if (a >= 0 && a < PAN_N && db[a] > m) m = db[a];
    px[x] = m == -32768 ? 0 : wf_color((m / 100.0 - lo) / 38.0);
  }
}
static void pan_redraw_wf(void) {
  if (!g_pan_px) return;
  GdiFlush();
  for (int y = 0; y < g_pan_bh; y++) {
    uint32_t *p = g_pan_px + (size_t)y * g_pan_bw;
    if (y < g_pan_cnt) {
      const int r = (g_pan_head - y + PAN_ROWS) % PAN_ROWS;
      pan_row(p, g_pan_bw, g_pan_hist[r], g_pan_rhz[r]);
    } else memset(p, 0, (size_t)g_pan_bw * 4);
  }
}
static void pan_size(int w, int h) {
  if (w < 1) w = 1;
  if (h < 1) h = 1;
  if (g_pan_bmp && w == g_pan_bw && h == g_pan_bh) return;
  if (g_pan_bmp) DeleteObject(g_pan_bmp);
  BITMAPINFO bi;
  memset(&bi, 0, sizeof bi);
  bi.bmiHeader.biSize = sizeof bi.bmiHeader;
  bi.bmiHeader.biWidth = w;
  bi.bmiHeader.biHeight = -h;
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  bi.bmiHeader.biCompression = BI_RGB;
  void *bits = NULL;
  g_pan_bmp = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
  g_pan_px = g_pan_bmp ? (uint32_t *)bits : NULL;
  g_pan_bw = w; g_pan_bh = h;
  pan_redraw_wf();
}

static int pan_cmp(const void *a, const void *b) { return *(const short *)a - *(const short *)b; }
/* A new frame from the network thread, if there is one. */
static void pan_tick(HWND h) {
  static short db[PAN_N];
  static long view_hz;
  static int view_vfo = -1;
  const int ants = S.source == 3 ? 3 : S.sdr_ant;
  int vfo;
  long hz;
  sdr_pan_want(g_sdr, ants);
  const int fresh = S.rx_in == 2 && sdr_pan(g_sdr, &g_pan_seq, db, &vfo, &hz) && vfo == S.sdr_vfo;
  int all = 0;
  if (view_vfo != S.sdr_vfo) { view_vfo = S.sdr_vfo; g_pan_cnt = 0; all = 1; }
  if (view_hz != g_sdr_hz[S.sdr_vfo]) { view_hz = g_sdr_hz[S.sdr_vfo]; all = 1; }
  if (fresh) {
    const int first = !g_pan_cnt || hz != g_pan_rhz[g_pan_head] || ants != g_pan_ants;
    short s[1024];
    for (int i = 0; i < 1024; i++) s[i] = db[PAN_N / 16 + i * 7];   /* not the filter's edges */
    qsort(s, 1024, sizeof s[0], pan_cmp);
    const double fl = s[512] / 100.0;
    if (!g_pan_cnt || fabs(fl - g_pan_floor) > 10) { g_pan_floor = fl; all = 1; }
    else g_pan_floor += 0.05 * (fl - g_pan_floor);
    g_pan_ants = ants;
    g_pan_head = (g_pan_head + 1) % PAN_ROWS;
    if (g_pan_cnt < PAN_ROWS) g_pan_cnt++;
    memcpy(g_pan_hist[g_pan_head], db, sizeof db);
    g_pan_rhz[g_pan_head] = hz;
    double pk = -300;
    for (int i = 0; i < PAN_N; i++) {
      const float d = db[i] / 100.0f;
      g_pan_avg[i] = first ? d : g_pan_avg[i] + 0.35f * (d - g_pan_avg[i]);
      if (g_pan_avg[i] > pk) pk = g_pan_avg[i];
    }
    double top = pk + 6;
    if (top < g_pan_floor + 40) top = g_pan_floor + 40;
    if (top > g_pan_top || g_pan_cnt == 1) g_pan_top = top;       /* up at once, down slowly */
    else g_pan_top += 0.03 * (top - g_pan_top);
    if (!all && g_pan_px) {
      GdiFlush();
      memmove(g_pan_px + g_pan_bw, g_pan_px, (size_t)g_pan_bw * (g_pan_bh - 1) * 4);
      pan_row(g_pan_px, g_pan_bw, db, hz);
    }
  }
  if (all) pan_redraw_wf();
  /* "No data" is for the SDR falling silent, not for the 0.2 s a frame takes
   * after a change of VFO or while the dial turns */
  static unsigned pk;
  const DWORD now = GetTickCount();
  SdrStats q;
  memset(&q, 0, sizeof q);
  if (g_sdr && S.rx_in == 2) sdr_stats(g_sdr, &q);
  if (fresh || (q.state == SDR_RUN && q.packets != pk)) { pk = q.packets; g_pan_t = now; }
  const int live = S.rx_in == 2 && now - g_pan_t < PAN_QUIET, was = g_pan_live;
  if (live != was) {
    static DWORD t_off;
    g_pan_live = live;
    if (!live) { t_off = g_pan_t; if (S.rx_in == 2) tci_log("SDR: ! okno Band: %d ms nic neprislo (paketu %u, ztraceno %u)", PAN_QUIET, q.packets, q.lost); }
    else if (t_off) tci_log("SDR: okno Band: data zase chodi, mezera %lu ms", (unsigned long)(now - t_off));
  }
  if (all || fresh || live != was || (g_pan_tmsg && now - g_pan_tmsg > 5000)) {
    if (g_pan_tmsg && now - g_pan_tmsg > 5000) g_pan_tmsg = 0;
    InvalidateRect(h, NULL, FALSE);
  }
}

static void pan_draw(HDC mem, int w, int h) {
  const SpecPal *p = SP;
  const int v = S.sdr_vfo, hs = pan_spec_h(h), top = PAN_TITLE, bot = hs - 1, yw = hs + PAN_SCALE, hw = h - yw;
  const double dial = g_sdr_hz[v], sd = g_sdr_lsb[v] ? -1 : 1;
  const int live = g_pan_live;
  RECT r = { 0, 0, w, h };
  HBRUSH bg = CreateSolidBrush(p->bg);
  FillRect(mem, &r, bg);
  DeleteObject(bg);
  SetBkMode(mem, TRANSPARENT);
  SelectObject(mem, g_font);
  /* what the decoders hear: the pair they are on */
  const double fm = dial + sd * S.mark, fs = dial + sd * S.space;
  const double wd = S.baud * 0.8;
  int xa = pan_f2x((fm < fs ? fm : fs) - wd, w), xb = pan_f2x((fm < fs ? fs : fm) + wd, w) + 1;
  if (xb - xa < 5) { xa = (xa + xb) / 2 - 2; xb = xa + 5; }
  RECT q = { xa, top, xb, hs };
  HBRUSH bb = CreateSolidBrush(p->band);
  FillRect(mem, &q, bb);
  DeleteObject(bb);
  /* the grid */
  HPEN grid = CreatePen(PS_SOLID, 1, p->grid), trace = CreatePen(PS_SOLID, 1, p->trace);
  HPEN mark = CreatePen(PS_SOLID, 1, p->mark), dot = CreatePen(PS_DOT, 1, p->dbl);
  const HGDIOBJ pen0 = SelectObject(mem, grid);
  static const int st[] = { 200, 500, 1000, 2000, 5000, 10000 };
  int k = 0;
  while (k < 5 && (double)st[k] / pan_span() * w < 64) k++;
  SetTextColor(mem, p->frf);
  for (double f = ceil(pan_x2f(0, w) / st[k]) * st[k]; f < pan_x2f(w, w); f += st[k]) {
    const int x = pan_f2x(f, w);
    wchar_t t[24];
    MoveToEx(mem, x, top, NULL); LineTo(mem, x, hs + 3);
    swprintf(t, 24, st[k] < 1000 ? L"%.1f" : L"%.0f", f / 1000.0);
    SIZE z;
    GetTextExtentPoint32W(mem, t, (int)wcslen(t), &z);
    if (x - z.cx / 2 >= 0 && x + z.cx / 2 < w) TextOutW(mem, x - z.cx / 2, hs + 2, t, (int)wcslen(t));
  }
  if (g_pan_cnt) {
    const double lo = g_pan_floor - 6, span = g_pan_top - lo;
    SetTextColor(mem, p->dbl);
    const int ds = span / (bot - top) * 16 > 10 ? 20 : 10;
    for (double d = ceil(lo / ds) * ds; d < g_pan_top; d += ds) {
      const int y = bot - (int)((d - lo) / span * (bot - top));
      wchar_t t[16];
      MoveToEx(mem, 0, y, NULL); LineTo(mem, w, y);
      swprintf(t, 16, L"%.0f", d);
      if (y - 14 >= top) TextOutW(mem, 2, y - 14, t, (int)wcslen(t));
    }
    static POINT pt[4100];
    const int ww = w > 4096 ? 4096 : w;
    const double f0 = pan_x2f(0, w), df = (double)pan_span() / w;
    const long hz = g_pan_rhz[g_pan_head];
    int n = 0;
    pt[n].x = 0; pt[n++].y = bot;
    for (int x = 0; x < ww; x++) {
      const double b = (f0 + x * df - hz) / PAN_BIN + PAN_N / 2;
      int a = (int)ceil(b), e = (int)ceil(b + df / PAN_BIN) - 1;
      if (e < a) e = a;
      double m = lo;
      for (; a <= e; a++) if (a >= 0 && a < PAN_N && g_pan_avg[a] > m) m = g_pan_avg[a];
      int y = bot - (int)((m - lo) / span * (bot - top));
      if (y < top) y = top;
      pt[n].x = x; pt[n++].y = y;
    }
    pt[n].x = ww - 1; pt[n++].y = bot;
    HBRUSH fill = CreateSolidBrush(p->fill);
    const HGDIOBJ br0 = SelectObject(mem, fill);
    SelectObject(mem, GetStockObject(NULL_PEN));
    Polygon(mem, pt, n);
    SelectObject(mem, br0);
    DeleteObject(fill);
    SelectObject(mem, trace);
    Polyline(mem, pt + 1, n - 2);
  }
  if (g_pan_bmp && hw > 0) {
    HDC src = CreateCompatibleDC(mem);
    const HGDIOBJ o = SelectObject(src, g_pan_bmp);
    BitBlt(mem, 0, yw, w, hw, src, 0, 0, SRCCOPY);
    SelectObject(src, o);
    DeleteDC(src);
  }
  /* mark and space, the dial, the other VFO, the pointer */
  SelectObject(mem, mark);
  for (int i = 0; i < 2; i++) {
    const int x = pan_f2x(i ? fs : fm, w);
    MoveToEx(mem, x, top, NULL); LineTo(mem, x, top + 6);
    MoveToEx(mem, x, hs - 6, NULL); LineTo(mem, x, hs + 1);
    MoveToEx(mem, x, yw, NULL); LineTo(mem, x, yw + 6);
  }
  SelectObject(mem, dot);
  SetTextColor(mem, p->flab);
  for (int i = 0; i < 2; i++) {
    const int o = i ? !v : v;
    if (i && g_sdr_hz[o] == g_sdr_hz[v]) break;
    const int x = pan_f2x(sdr_shown(o), w);
    wchar_t t[2] = { (wchar_t)(L'A' + o), 0 };
    MoveToEx(mem, x, top, NULL); LineTo(mem, x, hs);
    TextOutW(mem, x + 3, top, t, 1);
  }
  if (g_pan_mx >= 0) {
    SelectObject(mem, grid);
    MoveToEx(mem, g_pan_mx, top, NULL); LineTo(mem, g_pan_mx, h);
  }
  /* the title row */
  wchar_t t[160];
  swprintf(t, 160, L"VFO %c  %.2f kHz %ls  \x00b7  mark %.2f  \x00b7  %ls", L'A' + v, sdr_shown(v) / 1000.0, g_sdr_lsb[v] ? L"LSB" : L"USB", fm / 1000.0,
           S.source == 3 ? L"IN1 + IN2" : S.sdr_ant == 2 ? L"IN2" : L"IN1");
  SetTextColor(mem, p->mark);
  TextOutW(mem, 4, 1, t, (int)wcslen(t));
  SIZE zl, z;
  GetTextExtentPoint32W(mem, t, (int)wcslen(t), &zl);
  t[0] = 0;
  if (g_pan_tmsg) wcscpy(t, g_pan_msg);
  else if (g_pan_mx >= 0) swprintf(t, 160, L"%.2f kHz", pan_x2f(g_pan_mx + 0.5, w) / 1000.0);
  if (t[0]) {
    GetTextExtentPoint32W(mem, t, (int)wcslen(t), &z);
    SetTextColor(mem, p->trace);
    TextOutW(mem, w - z.cx - 4 > zl.cx + 14 ? w - z.cx - 4 : zl.cx + 14, 1, t, (int)wcslen(t));
  }
  if (!live) {
    const wchar_t *m = S.rx_in != 2 ? L"The SDR is not in use: Settings \x2192 Receive from" : L"No data from the SDR";
    GetTextExtentPoint32W(mem, m, (int)wcslen(m), &z);
    SetTextColor(mem, p->mark);
    TextOutW(mem, (w - z.cx) / 2, (top + hs) / 2 - 8, m, (int)wcslen(m));
  }
  SelectObject(mem, pen0);
  DeleteObject(grid); DeleteObject(trace); DeleteObject(mark); DeleteObject(dot);
}

/* Tune so that the pair under the pointer falls on the decoders' tones. */
static void pan_click(HWND h, int x, int w) {
  const int v = S.sdr_vfo;
  if (S.sdr_follow[v] && sdr_led(v)) {
    swprintf(g_pan_msg, 120, L"VFO %c follows %ls. To tune by a click: SDR\x2026, \"set here\"", L'A' + v, S.sdr_follow[v] == 3 ? L"DXLog" : S.sdr_follow[v] == 2 ? L"N1MM" : L"TCI");
    g_pan_tmsg = GetTickCount();
    if (!g_pan_tmsg) g_pan_tmsg = 1;
    InvalidateRect(h, NULL, FALSE);
    return;
  }
  double f = pan_x2f(x + 0.5, w);
  if (g_pan_cnt) {
    const long hz = g_pan_rhz[g_pan_head];
    double reach = 6.0 * pan_span() / w;              /* some pixels, a pair's width at least */
    if (reach < 100) reach = 100;
    if (reach > 300) reach = 300;
    f = hz + (pan_snap(g_pan_avg, (f - hz) / PAN_BIN + PAN_N / 2, fabs(S.space - S.mark) / PAN_BIN, reach / PAN_BIN) - PAN_N / 2) * PAN_BIN;
  }
  const double c = 0.5 * (S.mark + S.space);
  const int sh = sdr_shift(v);
  sdr_khz_set(v, floor((f + (g_sdr_lsb[v] ? c : -c) - sh) / 10 + 0.5) / 100 + sh / 1000.0);
  pan_tick(h);
}

static LRESULT CALLBACK pan_proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  RECT r;
  GetClientRect(h, &r);
  switch (msg) {
  case WM_ERASEBKGND: return 1;
  case WM_GETMINMAXINFO:
    ((MINMAXINFO *)l)->ptMinTrackSize.x = 360;
    ((MINMAXINFO *)l)->ptMinTrackSize.y = 200;
    return 0;
  case WM_SIZE:
    if (w != SIZE_MINIMIZED) pan_size(r.right, r.bottom - pan_spec_h(r.bottom) - PAN_SCALE);
    InvalidateRect(h, NULL, FALSE);
    return 0;
  case WM_TIMER: pan_tick(h); return 0;
  case WM_PAINT: {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps), mem = CreateCompatibleDC(dc);
    HBITMAP bm = CreateCompatibleBitmap(dc, r.right, r.bottom);
    const HGDIOBJ o = SelectObject(mem, bm), f = SelectObject(mem, g_font);
    pan_draw(mem, r.right, r.bottom);
    BitBlt(dc, 0, 0, r.right, r.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, f);
    SelectObject(mem, o);
    DeleteObject(bm);
    DeleteDC(mem);
    EndPaint(h, &ps);
    return 0;
  }
  case WM_MOUSEMOVE: {
    TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 };
    if (g_pan_mx < 0) TrackMouseEvent(&t);
    g_pan_mx = (short)LOWORD(l);
    InvalidateRect(h, NULL, FALSE);
    return 0;
  }
  case WM_MOUSELEAVE:
    g_pan_mx = -1;
    InvalidateRect(h, NULL, FALSE);
    return 0;
  case WM_LBUTTONDOWN: pan_click(h, (short)LOWORD(l), r.right); return 0;
  case WM_MOUSEWHEEL: {                     /* zoom, the frequency under the pointer stays there */
    POINT p = { (short)LOWORD(l), (short)HIWORD(l) };
    ScreenToClient(h, &p);
    const double f = pan_x2f(p.x + 0.5, r.right);
    const int z = S.pan_zoom + ((short)HIWORD(w) > 0 ? 1 : -1);
    if (z < 0 || z >= (int)(sizeof g_pan_spans / sizeof g_pan_spans[0])) return 0;
    S.pan_zoom = z;
    g_pan_off += f - pan_x2f(p.x + 0.5, r.right);
    pan_clamp();
    pan_redraw_wf();
    InvalidateRect(h, NULL, FALSE);
    return 0;
  }
  case WM_KEYDOWN:
    if (w == VK_ESCAPE) PostMessageW(h, WM_CLOSE, 0, 0);
    return 0;
  case WM_CLOSE:
    S.pan_open = 0;
    DestroyWindow(h);
    return 0;
  case WM_DESTROY: {
    WINDOWPLACEMENT p = { sizeof p };
    if (GetWindowPlacement(h, &p)) {
      S.pan_x = p.rcNormalPosition.left;
      S.pan_y = p.rcNormalPosition.top;
      S.pan_w = p.rcNormalPosition.right - p.rcNormalPosition.left;
      S.pan_h = p.rcNormalPosition.bottom - p.rcNormalPosition.top;
    }
    KillTimer(h, 1);
    sdr_pan_want(g_sdr, 0);
    g_pan_w = NULL;
    if (g_pan_bmp) DeleteObject(g_pan_bmp);
    g_pan_bmp = NULL;
    g_pan_px = NULL;
    free(g_pan_hist);
    free(g_pan_rhz);
    g_pan_hist = NULL;
    g_pan_rhz = NULL;
    g_pan_cnt = 0;
    g_pan_mx = -1;
    settings_save();
    return 0;
  }
  }
  return DefWindowProcW(h, msg, w, l);
}

static void pan_show(void) {
  if (g_pan_w) { SetForegroundWindow(g_pan_w); return; }
  static int reg;
  if (!reg) {
    WNDCLASSEXW wc = { sizeof wc };
    wc.lpfnWndProc = pan_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_CROSS);
    wc.lpszClassName = L"IonoTTYPan";
    wc.hIcon = app_icon(0);
    wc.hIconSm = app_icon(1);
    RegisterClassExW(&wc);
    reg = 1;
  }
  g_pan_hist = malloc(sizeof *g_pan_hist * PAN_ROWS);
  g_pan_rhz = calloc(PAN_ROWS, sizeof *g_pan_rhz);
  if (!g_pan_hist || !g_pan_rhz) { free(g_pan_hist); free(g_pan_rhz); g_pan_hist = NULL; g_pan_rhz = NULL; return; }
  pan_clamp();
  RECT at = { S.pan_x, S.pan_y, S.pan_x + S.pan_w, S.pan_y + S.pan_h }, mr;
  if (S.pan_w < 100 || !MonitorFromRect(&at, MONITOR_DEFAULTTONULL)) {   /* the first time, or its screen is gone */
    GetWindowRect(g_hwnd, &mr);
    at.left = mr.left + 40; at.top = mr.top + 120;
    at.right = at.left + 900; at.bottom = at.top + 380;
  }
  g_pan_w = CreateWindowExW(0, L"IonoTTYPan", L"IonoTTY by OK2ZAW \x2014 SDR band", WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MAXIMIZEBOX,
                            at.left, at.top, at.right - at.left, at.bottom - at.top, g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
  if (!g_pan_w) { free(g_pan_hist); free(g_pan_rhz); g_pan_hist = NULL; g_pan_rhz = NULL; return; }
  S.pan_open = 1;
  if (th_on()) dk_window(g_pan_w);
  SetTimer(g_pan_w, 1, 40, NULL);
  ShowWindow(g_pan_w, SW_SHOWNOACTIVATE);
}

/* ---- DXLog's SDR window (sdrctl.h) ---- */

/* A window asked for from DXLog: in front of it, the keyboard stays there. */
static void ctl_raise(HWND w) {
  if (!w) return;
  if (IsIconic(g_hwnd)) ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
  SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  if (!S.topmost) SetWindowPos(w, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void sdr_both_set(int on);
static void ctl_do(const char *t) {
  static const char *const SRC[] = { "here", "tci", "n1mm", "dxlog" };
  char b[64], k[8];
  int moved = 0;
  for (int v = 0; v < 2; v++) {              /* DXLog's dials, Hz: with every packet */
    snprintf(k, sizeof k, "dx%d", v + 1);
    if (!sdrctl_get(t, k, b, sizeof b)) continue;
    const long hz = atol(b);
    g_dxl_t = GetTickCount();
    if (hz >= SDR_HZ_MIN && hz <= SDR_HZ_MAX && hz != g_dxl_hz[v]) { g_dxl_hz[v] = hz; moved |= S.sdr_follow[v] == 3; }
  }
  if (moved) sdr_redial();
  if (S.rx_in != 2) return;
  int chosen = 0;
  for (int v = 0; v < 2; v++) {
    snprintf(k, sizeof k, "src%d", v + 1);
    if (sdrctl_get(t, k, b, sizeof b))
      for (int i = 0; i < 4; i++) if (!strcmp(b, SRC[i]) && S.sdr_follow[v] != i) { sdr_follow_set(v, i); chosen = 1; }
    snprintf(k, sizeof k, "hz%d", v + 1);
    if (sdrctl_get(t, k, b, sizeof b) && !sdr_led(v)) { sdr_khz_set(v, (atof(b) + sdr_shift(v)) / 1000.0); chosen = 1; }
  }
  if (sdrctl_get(t, "ant", b, sizeof b) && (b[0] == '1' || b[0] == '2')) {
    S.sdr_ant = b[0] - '0';
    sdr_choose(S.sdr_vfo, S.sdr_ant);
    chosen = 1;
  }
  if (sdrctl_get(t, "mode", b, sizeof b) && (b[0] == 'A' || b[0] == 'B')) {
    sdr_choose(b[0] == 'B', b[1] == 'S' ? 3 : S.sdr_ant);
#ifdef IONOTTY_DIV
    if (b[1] == 'S') { if (!g_div_w) div_show(); ctl_raise(g_div_w); }
#endif
    chosen = 1;
  }
  if (sdrctl_get(t, "vfo", b, sizeof b) && (b[0] == 'A' || b[0] == 'B') && S.sdr_vfo != (b[0] == 'B')) {
    g_sdr_quiet = 1;                         /* DXLog changed radios: the other VFO as it was left */
    sdr_choose(b[0] == 'B', S.sdr_stereo[b[0] == 'B'] ? 3 : S.sdr_ant);
    g_sdr_quiet = 0;
    chosen = 1;
  }
  if (sdrctl_get(t, "both", b, sizeof b) && (b[0] == '1') != S.sdr_both) sdr_both_set(b[0] == '1');
  if (sdrctl_get(t, "show", b, sizeof b)) {
    if (!strcmp(b, "band")) { if (!g_pan_w) pan_show(); ctl_raise(g_pan_w); }
    else if (!strcmp(b, "sdr")) { if (!g_sdr_w) sdr_show(); ctl_raise(g_sdr_w); }
    else if (!strcmp(b, "main")) ctl_raise(g_hwnd);
  }
  if (chosen) settings_save();
}

static void ctl_state(char *o, size_t max) {
  static const char *const SRC[] = { "here", "tci", "n1mm", "dxlog" };
  SdrStats q;
  memset(&q, 0, sizeof q);
  if (g_sdr) sdr_stats(g_sdr, &q);
  int n = snprintf(o, max, "ver=" APP_VERSION ";rx=%s;ip=%s;mode=%s%s;ant=%d;in1=%.0f;in2=%.0f;same=%d;both=%d;",
                   S.rx_in != 2 ? "off" : !g_sdr || q.state == SDR_SEARCH ? "search" : q.state == SDR_BUSY ? "busy" : "run",
                   q.ip, S.sdr_vfo ? "B" : "A", S.source == 3 ? "S" : "", S.sdr_ant, q.lev_db[0], q.lev_db[1], q.same_input, S.sdr_both);
  for (int v = 0; v < 2; v++)
    n += snprintf(o + n, max - (size_t)n, "hz%d=%.0f;sb%d=%s;src%d=%s;led%d=%d;", v + 1, sdr_shown(v), v + 1,
                  g_sdr_lsb[v] ? "LSB" : "USB", v + 1, SRC[S.sdr_follow[v]], v + 1, sdr_led(v));
#ifdef IONOTTY_DIV
  if (S.source == 3 && g_divst_ok && g_divst.steered) n += snprintf(o + n, max - (size_t)n, "gain=%.1f;", g_divst.gain_db);
  /* each VFO: st 1 = Stereo RX is on it, gain while it holds a station; the
   * other VFO only while it is decoded too */
  const int other = !S.sdr_vfo, on2 = S.sdr_both && q.shared != 1 && S.sdr_stereo[other];
  n += snprintf(o + n, max - (size_t)n, "st%d=%d;st%d=%d;", S.sdr_vfo + 1, S.source == 3, other + 1, on2);
  if (S.source == 3 && g_divst_ok && g_divst.steered) n += snprintf(o + n, max - (size_t)n, "gain%d=%.1f;", S.sdr_vfo + 1, g_divst.gain_db);
  if (on2 && g_div2) {
    DivStats d;
    EnterCriticalSection(&g_lock);
    div_stats(g_div2, &d);
    LeaveCriticalSection(&g_lock);
    if (d.steered) snprintf(o + n, max - (size_t)n, "gain%d=%.1f;", other + 1, d.gain_db);
  }
#endif
}

static void ctl_event(void) {
  char t[1024], o[700];
  while (sdrctl_read(t, sizeof t)) {
    ctl_do(t);
    ctl_state(o, sizeof o);
    sdrctl_answer(o);
  }
}

static void menu_create(void) {
  g_menu = CreateMenu();
  HMENU f = CreatePopupMenu(), v = CreatePopupMenu(), st = CreatePopupMenu(), hp = CreatePopupMenu();
  AppendMenuW(f, MF_STRING, ID_M_EXIT, L"E&xit");
  AppendMenuW(v, MF_STRING, ID_M_WF, L"&Waterfall");
  {
    HMENU wp = CreatePopupMenu();
    for (int i = 0; i < 8; i++) {
      AppendMenuW(wp, MF_STRING, ID_M_WFP0 + i, g_wf_pal_names[i]);
      if (i == 0) AppendMenuW(wp, MF_SEPARATOR, 0, NULL);
    }
    AppendMenuW(v, MF_POPUP, (UINT_PTR)wp, L"Waterfall c&olours");
  }
  AppendMenuW(v, MF_SEPARATOR, 0, NULL);
  for (int i = 0; i < NSPANS; i++) {
    wchar_t b[48];
    if (g_spans[i]) swprintf(b, 48, L"Span %d Hz (centred on the pair)", g_spans[i]);
    else wcscpy(b, L"Span 0 – 3000 Hz");
    AppendMenuW(v, MF_STRING, ID_M_SPAN0 + i, b);
  }
  AppendMenuW(v, MF_SEPARATOR, 0, NULL);
  AppendMenuW(v, MF_STRING, ID_M_AGC, L"Auto &AGC (spectrum scale)");
  {
    HMENU d = CreatePopupMenu();
    AppendMenuW(d, MF_STRING, ID_M_DIR0 + 0, L"&Auto (LSB/DIGL from TCI or SDR = mirrored)");
    AppendMenuW(d, MF_STRING, ID_M_DIR0 + 1, L"&Normal (USB, low tones left)");
    AppendMenuW(d, MF_STRING, ID_M_DIR0 + 2, L"&Mirrored (LSB, like the radio's panorama)");
    AppendMenuW(v, MF_POPUP, (UINT_PTR)d, L"Spectrum &direction");
  }
  AppendMenuW(v, MF_SEPARATOR, 0, NULL);
  AppendMenuW(v, MF_STRING, ID_M_SPEC, L"S&pectrum");
  AppendMenuW(v, MF_STRING, ID_M_TXBAR, L"&TX bar");
  AppendMenuW(v, MF_STRING, ID_M_CTLBAR, L"C&ontrols bar");
  AppendMenuW(v, MF_STRING, ID_M_RESETSZ, L"&Reset pane sizes");
  AppendMenuW(v, MF_STRING, ID_M_CLICKTUNE, L"Click in spectrum t&unes");
  AppendMenuW(v, MF_STRING, ID_M_TXSPEC, L"Show the T&X signal in spectrum and waterfall");
  AppendMenuW(v, MF_STRING, ID_M_RFSCALE, L"RF &frequencies under the audio scale (TCI, SDR)");
  AppendMenuW(v, MF_SEPARATOR, 0, NULL);
  AppendMenuW(v, MF_STRING, ID_M_PAN, L"SDR &band window (48 kHz)\x2026");
  AppendMenuW(v, MF_STRING, ID_M_CONFCOL, L"C&olour letters by confidence");
  AppendMenuW(v, MF_STRING, ID_M_CLEAR, L"&Clear text");
  AppendMenuW(v, MF_SEPARATOR, 0, NULL);
  AppendMenuW(v, MF_STRING, ID_M_TOP, L"Always on to&p");
  AppendMenuW(v, MF_STRING, ID_M_DARK, L"&Dark mode");
  AppendMenuW(v, MF_STRING, ID_M_THEME, L"&Gold theme");
  AppendMenuW(st, MF_STRING, ID_M_SETTINGS, L"&Audio, TCI, TX…");
  AppendMenuW(st, MF_STRING, ID_M_EFSK, L"&EasyFSK box…");
  AppendMenuW(st, MF_STRING, ID_M_WK, L"&WinKeyer…");
  AppendMenuW(st, MF_STRING, ID_M_AFSK, L"Sound card &AFSK…");
  AppendMenuW(st, MF_STRING, ID_M_DB, L"&Callsign databases…");
#ifdef IONOTTY_DIV
  AppendMenuW(st, MF_STRING, ID_M_DIV, L"&Stereo RX (two antennas)…");
#endif
  AppendMenuW(st, MF_STRING, ID_M_SDR, L"S&DR receiver (TRX-DUO, HPSDR)…");
  AppendMenuW(st, MF_STRING, ID_M_SCPDL, L"&Download callsign databases");
  AppendMenuW(hp, MF_STRING, ID_M_ABOUT, L"&About IonoTTY");
  AppendMenuW(g_menu, MF_POPUP, (UINT_PTR)f, L"&File");
  AppendMenuW(g_menu, MF_POPUP, (UINT_PTR)v, L"&View");
  HMENU dm = CreatePopupMenu();
  AppendMenuW(dm, MF_STRING, ID_M_DEEP, L"&C: DeepRTTY (neural)");
  AppendMenuW(dm, MF_STRING, ID_M_DECA, L"&A: ML decoder");
  AppendMenuW(dm, MF_STRING, ID_M_DECB, L"&B: ATC + Bayes decoder");
  AppendMenuW(dm, MF_STRING, ID_M_BOTH, L"The &other VFO too (SDR)");
  AppendMenuW(dm, MF_SEPARATOR, 0, NULL);
  AppendMenuW(dm, MF_STRING, ID_M_LOWCUT, L"Cut the &input below 300 Hz");
  AppendMenuW(dm, MF_SEPARATOR, 0, NULL);
  AppendMenuW(dm, MF_STRING, ID_M_DEEPLOW, L"C: &low CPU (text ~4 s late)");
  AppendMenuW(dm, MF_STRING, ID_M_DEEPLEX, L"C: read calls with the callsign &list");
  AppendMenuW(g_menu, MF_POPUP, (UINT_PTR)dm, L"&Decode");
  AppendMenuW(g_menu, MF_POPUP, (UINT_PTR)st, L"&Settings");
  AppendMenuW(g_menu, MF_POPUP, (UINT_PTR)hp, L"&Help");
  SetMenu(g_hwnd, g_menu);
}

static void ui_create(void) {
  NONCLIENTMETRICSW ncm = { sizeof ncm };
  SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0);
  g_font = CreateFontIndirectW(&ncm.lfMessageFont);
  g_mono = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY,
                       FIXED_PITCH, L"Consolas");
  settings_create();
  g_parent = g_set;
  set_label(12, L"Receive from:");
  h_rxin = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, ID_RXIN);
  SendMessageW(h_rxin, CB_ADDSTRING, 0, (LPARAM)L"Sound card");
  SendMessageW(h_rxin, CB_ADDSTRING, 0, (LPARAM)L"TCI");
  SendMessageW(h_rxin, CB_ADDSTRING, 0, (LPARAM)L"SDR (TRX-DUO, HPSDR)");
  h_sdr = mk(L"BUTTON", L"SDR\x2026", BS_PUSHBUTTON | WS_TABSTOP, ID_SDRWIN);
  set_label(44, L"Audio input:");
  h_device = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, ID_DEVICE);
  set_label(76, L"Channel:");
  h_source = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, ID_SOURCE);
  SendMessageW(h_source, CB_ADDSTRING, 0, (LPARAM)L"L+R");
  SendMessageW(h_source, CB_ADDSTRING, 0, (LPARAM)L"Left");
  SendMessageW(h_source, CB_ADDSTRING, 0, (LPARAM)L"Right");
#ifdef IONOTTY_DIV
  SendMessageW(h_source, CB_ADDSTRING, 0, (LPARAM)L"Stereo RX: L = ant. A, R = ant. B");
#endif
  set_label(236, L"Mark / shift / baud:");
  h_mark = mk(L"COMBOBOX", L"", CBS_DROPDOWN | WS_TABSTOP, ID_MARK);   /* presets or own */
  const wchar_t *marks[] = { L"915", L"1275", L"1615", L"2125" };   /* 915: Elecraft K3 */
  for (int i = 0; i < 4; i++) SendMessageW(h_mark, CB_ADDSTRING, 0, (LPARAM)marks[i]);
  h_shift = mk(L"COMBOBOX", L"", CBS_DROPDOWN | WS_TABSTOP, ID_SHIFT);
  const wchar_t *shifts[] = { L"170", L"200", L"425", L"850", L"-170" };
  for (int i = 0; i < 5; i++) SendMessageW(h_shift, CB_ADDSTRING, 0, (LPARAM)shifts[i]);
  h_baud = mk(L"COMBOBOX", L"", CBS_DROPDOWN | WS_TABSTOP, ID_BAUD);
  const wchar_t *bauds[] = { L"45.45", L"50.00", L"75.00", L"100.00" };
  for (int i = 0; i < 4; i++) SendMessageW(h_baud, CB_ADDSTRING, 0, (LPARAM)bauds[i]);
  h_ham = mk(L"BUTTON", L"HAM", BS_PUSHBUTTON | WS_TABSTOP, ID_HAM);
  h_clear = mk(L"BUTTON", L"Clear", BS_PUSHBUTTON, ID_CLEAR);     /* View → Clear text now */
  ShowWindow(h_clear, SW_HIDE);
  set_label(268, L"DXLog UDP:");
  h_dxl = mk(L"BUTTON", L"Send text", BS_AUTOCHECKBOX | WS_TABSTOP, ID_DXL);
  h_dxlhost = mk(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, ID_DXLHOST);
  h_dxlport = mk(L"EDIT", L"", ES_NUMBER | WS_TABSTOP, ID_DXLPORT);
  MoveWindow(h_dxl, 140, 266, 78, 24, TRUE);
  MoveWindow(h_dxlhost, 222, 267, 130, 22, TRUE);
  MoveWindow(h_dxlport, 358, 267, 62, 22, TRUE);
  set_label(300, L"Per decoder UDP:");
  {
    static const int order[3] = { 2, 0, 1 };      /* shown as C, A, B */
    static const wchar_t *nm[3] = { L"A", L"B", L"C" };
    for (int j = 0; j < 3; j++) {
      const int k = order[j];
      h_dxp[k] = mk(L"BUTTON", nm[k], BS_AUTOCHECKBOX | WS_TABSTOP, ID_DXP0 + k);
      h_dxpp[k] = mk(L"EDIT", L"", ES_NUMBER | WS_TABSTOP, ID_DXPP0 + k);
      MoveWindow(h_dxp[k], 140 + j * 96, 298, 34, 24, TRUE);
      MoveWindow(h_dxpp[k], 176 + j * 96, 299, 54, 22, TRUE);
    }
  }
  set_label(332, L"DXLog waterfall:");        /* to the address above, its own port */
  h_dxw = mk(L"BUTTON", L"Send spectrum, UDP port:", BS_AUTOCHECKBOX | WS_TABSTOP, ID_DXW);
  h_dxwport = mk(L"EDIT", L"", ES_NUMBER | WS_TABSTOP, ID_DXWPORT);
  MoveWindow(h_dxw, 140, 330, 180, 24, TRUE);
  MoveWindow(h_dxwport, 358, 331, 62, 22, TRUE);
  MoveWindow(h_mark, 140, 232, 60, 200, TRUE);
  MoveWindow(h_shift, 204, 232, 58, 200, TRUE);
  MoveWindow(h_baud, 266, 232, 70, 200, TRUE);
  MoveWindow(h_ham, 340, 232, 48, 22, TRUE);
  set_label(SET_CTL_Y - 26, L"Decoding, SCP, logger:");
  h_ctlnote = mk(L"STATIC", L"(now in the main window: View \x2192 Controls bar)", SS_LEFT, 0);
  MoveWindow(h_ctlnote, 12, SET_CTL_Y + 2, 400, 20, TRUE);
  g_parent = NULL;
  h_afc = mk(L"BUTTON", L"AFC", BS_AUTOCHECKBOX | WS_TABSTOP, ID_AFC);
  h_rev = mk(L"BUTTON", L"Rev", BS_AUTOCHECKBOX | WS_TABSTOP, ID_REV);
  h_uos = mk(L"BUTTON", L"UOS", BS_AUTOCHECKBOX | WS_TABSTOP, ID_UOS);
  h_sq = mk(L"BUTTON", L"SQ", BS_AUTOCHECKBOX | WS_TABSTOP, ID_SQ);
  h_wf = mk(L"BUTTON", L"WF", BS_AUTOCHECKBOX | WS_TABSTOP, ID_WF);
  h_status = mk(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, 0);
  LoadLibraryW(L"Msftedit.dll");
  h_lab[0] = mk(L"STATIC", L"A: ML decoder (noise, QRM, slow fading)", SS_LEFT | SS_ENDELLIPSIS, 0);
  h_lab[1] = mk(L"STATIC", L"B: ATC + Bayes decoder (flutter, multipath)", SS_LEFT | SS_ENDELLIPSIS, 0);
  h_clr[0] = mk(L"BUTTON", L"Clear", BS_PUSHBUTTON | WS_TABSTOP, ID_CLRA);
  h_clr[1] = mk(L"BUTTON", L"Clear", BS_PUSHBUTTON | WS_TABSTOP, ID_CLRB);
  h_lab[2] = mk(L"STATIC", L"C: DeepRTTY (neural, text ~5 s late)", SS_LEFT | SS_ENDELLIPSIS, 0);
  h_clr[2] = mk(L"BUTTON", L"Clear", BS_PUSHBUTTON | WS_TABSTOP, ID_CLRC);
  h_lab[PV] = mk(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, 0);
  h_clr[PV] = mk(L"BUTTON", L"Clear", BS_PUSHBUTTON | WS_TABSTOP, ID_CLRV);
  for (int k = 0; k < NPANE; k++) {
    h_fm[k] = mk(L"BUTTON", L"A\x2212", BS_PUSHBUTTON, ID_FMINUS + k);
    h_fp[k] = mk(L"BUTTON", L"A+", BS_PUSHBUTTON, ID_FPLUS + k);
  }
  h_paneham = mk(L"BUTTON", L"HAM", BS_PUSHBUTTON, ID_PANEHAM);   /* back to the preset */
  h_ctlham = mk(L"BUTTON", L"HAM", BS_PUSHBUTTON | WS_TABSTOP, ID_PANEHAM);   /* the same in the controls bar */
  pill_make(h_ctlham, RGB(128, 128, 128));
  {
    static const wchar_t *const sn[4] = { L"VFO A", L"VFO B", L"Stereo A", L"Stereo B" };
    for (int i = 0; i < 4; i++) {
      h_sbar[i] = mk(L"BUTTON", sn[i], BS_CHECKBOX | WS_TABSTOP, ID_SBAR0 + i);
      pill_make(h_sbar[i], i < 2 ? RGB(96, 140, 220) : RGB(76, 175, 80));
    }
    h_sant = mk(L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, ID_SANT);
    pill_make(h_sant, RGB(128, 128, 128));
    for (int v = 0; v < 2; v++) {
      h_skhz[v] = mk(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, ID_SKHZ0 + v);
      h_sby[v] = mk(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, 0);
    }
    h_ssdr = mk(L"BUTTON", L"SDR\x2026", BS_PUSHBUTTON | WS_TABSTOP, ID_SDRWIN);
    pill_make(h_ssdr, RGB(128, 128, 128));
    h_span = mk(L"BUTTON", L"Band", BS_PUSHBUTTON | WS_TABSTOP, ID_SDRPAN);   /* the band window */
    pill_make(h_span, RGB(128, 128, 128));
    h_sboth = mk(L"BUTTON", L"A + B", BS_CHECKBOX | WS_TABSTOP, ID_SBOTH);      /* decode both VFOs */
    pill_make(h_sboth, RGB(236, 168, 40));
  }
  for (int k = 0; k < NPANE; k++) {          /* pause / play: amber while paused */
    h_pause[k] = mk(L"BUTTON", L"", BS_PUSHBUTTON, ID_PAUSE + k);
    SetPropW(h_pause[k], L"IonoIcon", (HANDLE)(INT_PTR)(k + 1));
    pill_make(h_pause[k], RGB(236, 168, 40));
  }
  for (int k = 0; k < NPANE; k++) {
    const int id = k == PV ? ID_RXV : k == 2 ? ID_RXC : k ? ID_RXB : ID_RX;
    h_rx[k] = CreateWindowExW(WS_EX_CLIENTEDGE, MSFTEDIT_CLASS, L"",
                              WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL,
                              0, 0, 10, 10, g_hwnd, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    if (!h_rx[k])   /* no RichEdit: a plain edit, no colours */
      h_rx[k] = mk(L"EDIT", L"", ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL, id);
    SendMessageW(h_rx[k], WM_SETFONT, (WPARAM)g_mono, TRUE);
    SendMessageW(h_rx[k], EM_EXLIMITTEXT, 0, 1 << 20);
    SendMessageW(h_rx[k], EM_SETBKGNDCOLOR, 0, RGB(255, 255, 255));
    SendMessageW(h_rx[k], EM_SETEVENTMASK, 0, ENM_MOUSEEVENTS);   /* double-click → CALL */
  }
  h_scp = mk(L"BUTTON", L"SCP", BS_AUTOCHECKBOX | WS_TABSTOP, ID_SCP);
  h_scp2app = mk(L"BUTTON", L"-> logger", BS_AUTOCHECKBOX | WS_TABSTOP, ID_SCP2APP);
  h_scpdl = mk(L"BUTTON", L"Get DB", BS_PUSHBUTTON | WS_TABSTOP, ID_SCPDL);
  {
    LOGFONTW lf;
    if (GetObjectW(g_font, sizeof lf, &lf)) { lf.lfWeight = FW_BOLD; g_font_b = CreateFontIndirectW(&lf); }
    pill_make(h_afc, RGB(76, 175, 80));      /* green  */
    pill_make(h_rev, RGB(232, 140, 60));     /* orange */
    pill_make(h_uos, RGB(96, 140, 220));     /* blue   */
    pill_make(h_sq, RGB(220, 90, 90));       /* red    */
    pill_make(h_wf, RGB(156, 120, 220));     /* violet */
    pill_make(h_scp, RGB(196, 186, 70));     /* olive  */
    pill_make(h_scp2app, RGB(64, 184, 176)); /* teal   */
    pill_make(h_scpdl, RGB(128, 128, 128));  /* a plain button */
  }
  h_toapp = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, ID_TOAPP);
  g_parent = g_set;
  set_label(108, L"Transmit via:");
  h_txout = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, ID_TXOUT);
  SendMessageW(h_txout, CB_ADDSTRING, 0, (LPARAM)L"Off (receive only)");
  SendMessageW(h_txout, CB_ADDSTRING, 0, (LPARAM)L"TCI (AFSK)");
  SendMessageW(h_txout, CB_ADDSTRING, 0, (LPARAM)L"EasyFSK / TinyFSK");
  SendMessageW(h_txout, CB_ADDSTRING, 0, (LPARAM)L"Sound card (AFSK)");
  SendMessageW(h_txout, CB_ADDSTRING, 0, (LPARAM)L"WinKeyer 3.1 (FSK)");
  SendMessageW(h_txout, CB_ADDSTRING, 0, (LPARAM)L"microHAM (FSK)");
  h_afsk = mk(L"BUTTON", L"Sound card\x2026", BS_PUSHBUTTON | WS_TABSTOP, ID_AFSKWIN);
  set_label(140, L"Box port (FSK):");
  h_com = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, ID_COM);
  for (int i = 1; i <= 32; i++) {
    wchar_t b[16];
    swprintf(b, 16, L"COM%d", i);
    SendMessageW(h_com, CB_ADDSTRING, 0, (LPARAM)b);
  }
  h_efsk = mk(L"BUTTON", L"EasyFSK\x2026", BS_PUSHBUTTON | WS_TABSTOP, ID_EFSK);
  set_label(172, L"TCI server:");
  h_tciaddr = mk(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, ID_TCIADDR);
  h_tcilogbtn = mk(L"BUTTON", L"TCI log >>", BS_PUSHBUTTON | WS_TABSTOP, ID_TCILOG);
  h_tcilog = mk(L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, 0);
  SendMessageW(h_tcilog, EM_SETLIMITTEXT, 4 << 20, 0);
  g_logfont = CreateFontW(-12, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY,
                          FIXED_PITCH | FF_MODERN, L"Consolas");
  SendMessageW(h_tcilog, WM_SETFONT, (WPARAM)g_logfont, TRUE);
  h_tcirecon = mk(L"BUTTON", L"Reconnect", BS_PUSHBUTTON | WS_TABSTOP, ID_TCIRECON);
  h_tcilogcopy = mk(L"BUTTON", L"Copy", BS_PUSHBUTTON | WS_TABSTOP, ID_TCILOGCOPY);
  h_tcilogclr = mk(L"BUTTON", L"Clear", BS_PUSHBUTTON | WS_TABSTOP, ID_TCILOGCLR);
  set_label(204, L"PTT lead / tail ms:");
  h_lead = mk(L"EDIT", L"", ES_NUMBER | WS_TABSTOP, ID_LEAD);
  h_tail = mk(L"EDIT", L"", ES_NUMBER | WS_TABSTOP, ID_TAIL);
  HWND hc = mk(L"BUTTON", L"Close", BS_DEFPUSHBUTTON | WS_TABSTOP, ID_SETCLOSE);
  h_top = mk(L"BUTTON", L"Always on top", BS_AUTOCHECKBOX | WS_TABSTOP, ID_TOPMOST);   /* 0.11.0 */
  h_dark = mk(L"BUTTON", L"Dark mode", BS_AUTOCHECKBOX | WS_TABSTOP, ID_DARK);
  h_theme = mk(L"BUTTON", L"Gold theme", BS_AUTOCHECKBOX | WS_TABSTOP, ID_THEME);
  {
    const int cx = 140;
    MoveWindow(h_rxin, cx, 8, 160, 200, TRUE);
    MoveWindow(h_sdr, cx + 170, 7, 110, 24, TRUE);
    MoveWindow(h_device, cx, 40, 280, 300, TRUE);
    MoveWindow(h_source, cx, 72, 100, 200, TRUE);
    MoveWindow(h_txout, cx, 104, 160, 200, TRUE);
    MoveWindow(h_afsk, cx + 170, 103, 110, 24, TRUE);
    MoveWindow(h_com, cx, 136, 100, 300, TRUE);
    MoveWindow(h_efsk, cx + 110, 135, 90, 24, TRUE);
    MoveWindow(h_tciaddr, cx, 168, 180, 22, TRUE);
    MoveWindow(h_tcilogbtn, cx + 190, 167, 90, 24, TRUE);
    MoveWindow(h_lead, cx, 200, 60, 22, TRUE);
    MoveWindow(h_tail, cx + 70, 200, 60, 22, TRUE);
    MoveWindow(hc, 340, SET_CTL_Y + 72, 80, 26, TRUE);
    MoveWindow(h_top, 12, SET_CTL_Y + 73, 110, 24, TRUE);
    MoveWindow(h_dark, 122, SET_CTL_Y + 73, 90, 24, TRUE);
    MoveWindow(h_theme, 216, SET_CTL_Y + 73, 100, 24, TRUE);
  }
  tcilog_layout();
  g_parent = NULL;
  menu_create();
  h_txtext = mk(L"EDIT", L"CQ TEST", ES_AUTOHSCROLL | ES_UPPERCASE | WS_TABSTOP, ID_TXTEXT);
  h_txsend = mk(L"BUTTON", L"Send", BS_PUSHBUTTON | WS_TABSTOP, ID_TXSEND);
  h_txstop = mk(L"BUTTON", L"Stop", BS_PUSHBUTTON | WS_TABSTOP, ID_TXSTOP);
  h_txstat = mk(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, 0);
  SendMessageW(h_toapp, CB_ADDSTRING, 0, (LPARAM)L"Logger: A");
  SendMessageW(h_toapp, CB_ADDSTRING, 0, (LPARAM)L"Logger: B");
  SendMessageW(h_toapp, CB_ADDSTRING, 0, (LPARAM)L"Logger: C");
  SendMessageW(h_toapp, CB_ADDSTRING, 0, (LPARAM)L"Logger: A+C");
  SendMessageW(h_toapp, CB_ADDSTRING, 0, (LPARAM)L"Logger: B+C");
  ui_fill_devices();
  ui_sync();
  for (int k = 0; k < NPANE; k++) pane_font(k, 0);
  ctl_place();
  layout();
}

static void update_status(void) {
  wchar_t b[256];
  const double shift = S.space - S.mark;
  if (g_audio_err[0]) {
    swprintf(b, 256, L"%ls", g_audio_err);
  } else if (g_tx) {
    swprintf(b, 256, L"TX (receive paused)");
  } else if (g_st.acquired) {
    swprintf(b, 256, L"%ls  %+.0f Hz  SNR %.0f dB  %ls%ls%ls", g_st.sq_open ? L"COPY" : L"pair",
             g_st.centre_hz * (shift < 0 ? 1 : -1), g_st.snr_db, g_st.reversed ? L"rev " : L"",
             g_st.fig ? L"FIG " : L"", g_app != HWND_BROADCAST ? L"· host linked" : L"");
  } else {
    swprintf(b, 256, L"listening%ls", g_app != HWND_BROADCAST ? L"  · host linked" :
                                      g_remote ? L"  · waiting for the host" : L"");
  }
#ifdef IONOTTY_DIV
  if (S.source == 3 && g_divst_ok && !g_audio_err[0]) {
    wchar_t d[64];
    if (S.div_mode == 2) swprintf(d, 64, L"  \x00b7 Stereo RX null %.0f Hz", S.div_null_hz);
    else if (g_divst.steered) swprintf(d, 64, L"  \x00b7 Stereo RX %+.1f dB%ls", g_divst.gain_db,
                                       g_divst.pick == 1 ? L" (A)" : g_divst.pick == 2 ? L" (B)" : L"");
    else swprintf(d, 64, L"  \x00b7 Stereo RX");
    wcsncat(b, d, 255 - wcslen(b));
  }
#endif
  if (!S.show_ctl) {                  /* no controls bar: the state in the title */
    static wchar_t last[300];
    wchar_t t[300];
    swprintf(t, 300, L"IonoTTY by OK2ZAW \x2014 RTTY " APP_VERSION_W L" \x2014 %ls", b);
    if (wcscmp(t, last)) { wcscpy(last, t); SetWindowTextW(g_hwnd, t); }
    return;
  }
  if (g_scp_msg[0]) {
    wchar_t t[300];
    swprintf(t, 300, L"%ls   [%ls]", b, g_scp_msg);
    SetWindowTextW(h_status, t);
    return;
  }
  SetWindowTextW(h_status, b);
}

/* ---- remote commands ------------------------------------------------------------ */

static void do_ham(void) {
  S.baud = 45.45;
  /* the preset from Settings (915 / 1275 / 1615 / 2125 or own) */
  S.mark = S.mark_preset > 100 && S.mark_preset < 3000 ? S.mark_preset : 2125;
  S.space = S.mark + (S.def_shift ? S.def_shift : 170);
  S.rev = 0;
  dsp_rebuild();
  ui_sync();
  remote_stat();
}

static void show_window(int show) {
  if (show) {
    ShowWindow(g_hwnd, SW_SHOWNORMAL);
    SetForegroundWindow(g_hwnd);
  } else {
    ShowWindow(g_hwnd, SW_HIDE);
  }
}

static void set_tx(int tx) {
  EnterCriticalSection(&g_lock);
#ifdef IONOTTY_DEEP
  if (!g_tx && tx) for (int k = 0; k < 2; k++) if (g_dc[k].d) deep_mark(g_dc[k].d);
#endif
  if (g_tx && !tx) for (int i = 0; i < NDEC; i++) if (g_dec[i]) rtty_resync(g_dec[i]);
  if (g_tx && !tx && g_chan) chan_resync(g_chan);
  g_tx = tx;
  InterlockedExchange(&g_txmon, tx && S.tx_spec && S.tx_out != 0);
  LeaveCriticalSection(&g_lock);
}


/* ---- transmit (0.5.0) --------------------------------------------------------
 * The host keys us as it keys MMTTY: RXM_PTT 2 = TX, RXM_CHAR = text,
 * RXM_PTT 1 = back to RX once the text is out, 0/5 = RX at once, 4 = drop
 * the text. TXM_PTTEVENT 1/0 tells it when we really are on air / back.
 * Two ways to the radio: EasyFSK (the box keys FSK and PTT, we only pass
 * text) and TCI (we make AFSK and the SDR software transmits it). */

#define WM_FSK  (WM_APP + 3)
#define WM_TCI  (WM_APP + 4)
#define WM_PICKCALL (WM_APP + 9)
#define WM_TXUP (WM_APP + 5)       /* TCI: w = 1 the tail has gone out, 2 an echoed char (l) */

enum { TXS_RX = 0, TXS_ON, TXS_DRAIN };
static int    g_txs;                /* main thread                         */
static int    g_tx_pending;         /* chars handed over, not yet keyed    */
#define TX_ABORT_DROP_MS 250
static int    g_aborting;           /* AFSK stopped, PTT until the tones held downstream are out */
static int    g_trx_off_wait;       /* TCI: our TRX off not confirmed by the SDR yet */
static DWORD  g_trx_off_t;
static DWORD  g_abort_t;            /* the last abort, or character dropped after it; 0 none */
static char   g_boxq[4096];         /* EasyFSK: characters not echoed yet  */
static int    g_boxn;
static char   g_held[2048];         /* RX text for the host that came during TX */
static int    g_heldn;
static Fsk   *g_fsk;
static Wk    *g_wk;                   /* WinKeyer (tx_out 4) */
#define WM_WK   (WM_APP + 40)
static Tci   *g_tci;
static Dxl   *g_dxl;                /* 0.8.0: text to DXLog over UDP */
static Dxl   *g_dxp[NPANE];         /* 0.9.0: each decoder on its own port */

static void dxp_open(int k) {
  if (g_dxp[k]) { dxl_stop(g_dxp[k]); g_dxp[k] = NULL; }
  if (!S.dxp_on[k] || (k == PV && !(S.sdr_both && S.rx_in == 2))) return;
  char host[128], hello[64];
  WideCharToMultiByte(CP_UTF8, 0, S.dxl_host, -1, host, sizeof host, NULL, NULL);
  snprintf(hello, sizeof hello, "IonoTTY " APP_VERSION " %s", k == PV ? "other VFO" : k == 2 ? "C" : k ? "B" : "A");
  g_dxp[k] = dxl_start(host, S.dxp_port[k], hello);
}

static void dxl_open(void) {
  if (g_dxl) { dxl_stop(g_dxl); g_dxl = NULL; }
  if (!S.dxl_on) return;
  char host[128];
  WideCharToMultiByte(CP_UTF8, 0, S.dxl_host, -1, host, sizeof host, NULL, NULL);
  g_dxl = dxl_start(host, S.dxl_port, "IonoTTY " APP_VERSION);
}
static void dxw_open(void) {
  for (int k = 0; k < 2; k++) if (g_dxw[k]) { dxwf_stop(g_dxw[k]); g_dxw[k] = NULL; }
  if (!S.dxw_on) return;
  char host[128];
  WideCharToMultiByte(CP_UTF8, 0, S.dxl_host, -1, host, sizeof host, NULL, NULL);
  g_dxw[0] = dxwf_start(host, S.dxw_port);
  if (S.dxw_port_b != S.dxw_port) g_dxw[1] = dxwf_start(host, S.dxw_port_b);
}
static void dxl_open_all(void) {
  dxl_open();
  dxw_open();
  for (int k = 0; k < NPANE; k++) dxp_open(k);
}

/* The DXLog windows get the TX text as it goes out. Text a decoder still
 * prints during the TX (C is late) goes on a line of its own, whole words,
 * between two words of the TX text; what is left follows after the TX. */
typedef struct { char b[1024]; int n; char last; } LateQ;
static LateQ g_late_dxl, g_late_c;    /* the logger's stream, C's own        */
static void late_flush(LateQ *q, Dxl *d, int all) {
  int k = q->n, i = 0;
  if (!all) {
    if (q->last != ' ' && q->last != '\r') return;
    while (k && q->b[k - 1] != ' ') k--;
  }
  if (!k) return;
  while (i < k && q->b[i] == ' ') i++;
  if (i < k) {
    if (q->last != '\r') dxl_char(d, '\r');
    for (; i < k; i++) dxl_char(d, (unsigned char)q->b[i]);
    if (!all) { dxl_tx_char(d, '\r'); q->last = '\r'; }
  }
  q->n -= k;
  memmove(q->b, q->b + k, (size_t)q->n);
}
static void late_rx(LateQ *q, Dxl *d, int c) {
  if (g_txs == TXS_RX) { dxl_char(d, c); return; }
  if (c == '\r' || c == '\n') c = ' ';
  if (c == ' ' && q->n && q->b[q->n - 1] == ' ') return;
  if (q->n < (int)sizeof q->b) q->b[q->n++] = (char)c;
  if (c == ' ') late_flush(q, d, 0);
}
static void late_tx(LateQ *q, Dxl *d, int c) {
  dxl_tx_char(d, c);
  q->last = (char)c;
  if (g_txs == TXS_RX) late_flush(q, d, 1);   /* the TX has ended */
  else if (c == ' ') late_flush(q, d, 0);
}

/* a character of the logger's text: to the MMTTY host and to DXLog */
static void logger_char(int c) {
  /* C prints 1-4 s late: not into the middle of the text we transmit, which
   * the host gets back too (host_echo); it follows after the TX */
  if (g_txs != TXS_RX && !g_aborting && S.host_echo) {
    if (g_heldn < (int)sizeof g_held) g_held[g_heldn++] = (char)c;
  } else post_app(TXM_CHAR, c);
  late_rx(&g_late_dxl, g_dxl, c);
}

/* the pane whose text goes to the logger was cleared */
static void logger_clr(void) { dxl_cmd(g_dxl, "CLR", ""); }

/* a double-clicked word in a pane: a call → CALL|… to DXLog */
static void pick_call(int k) {
  wchar_t w[64] = L"";
  CHARRANGE cr;
  SendMessageW(h_rx[k], EM_EXGETSEL, 0, (LPARAM)&cr);
  if (cr.cpMax <= cr.cpMin || cr.cpMax - cr.cpMin > 60) return;
  SendMessageW(h_rx[k], EM_GETSELTEXT, 0, (LPARAM)w);
  char c[64];
  int n = 0, dig = 0, let = 0;
  for (const wchar_t *p = w; *p && n < 20; p++) {
    wchar_t ch = towupper(*p);
    if (ch == L' ' || ch == L'(' || ch == L')' || ch == L'\r' || ch == L'\n' || ch == L',' || ch == L'.') continue;
    if (ch >= L'0' && ch <= L'9') dig++;
    else if (ch >= L'A' && ch <= L'Z') let++;
    else if (ch != L'/') return;
    c[n++] = (char)ch;
  }
  c[n] = 0;
  if (n < 3 || n > 15 || !dig || !let) return;
  if (k != PV) dxl_cmd(g_dxl, "CALL", c);   /* PV: only its own window knows the radio */
  dxl_cmd(g_dxp[k], "CALL", c);
}
static CRITICAL_SECTION g_txlock;   /* g_rtx, g_afsk, g_tx_end (TCI / audio thread) */
static RttyTx *g_rtx;
static Afsk  *g_afsk;
static int    g_afsk_rate, g_afsk_started, g_tx_end, g_tx_done_posted;
static int    g_afsk_hold_ms;       /* silence before the AFSK (EasyFSK box: PA + PTT lead) */
static int    g_afsk_hold;          /* the same in samples, counting down  */
static volatile LONG g_tci_tx;      /* the TCI / audio thread may render   */
/* TX timing log (TCI): where the time of a transmission goes */
static DWORD  g_txt_ptt, g_txt_first, g_txt_char1, g_txt_charN;
static unsigned g_txt_chrono, g_txt_frames, g_txt_chars, g_txt_len, g_txt_rate;
static wchar_t g_txmsg[160];

/* txBuffCount in the MMTTY shared memory. DXLog hands over its text one
 * character at a time, each when it reads 0 there (polled ~every 100 ms).
 * It must therefore count only characters that have not started to go out,
 * less one that may wait: the next character then arrives while the one
 * before is still being keyed, and no idle (diddle) slips in between.
 * (Counting until the stop bit had gone out, refreshed on the 100 ms
 * tick, made DXLog's text ~2x slower than MMTTY's over TCI.) */
static void tx_bufcount(void) {
  if (!g_pmap || !afsk_tx()) return;
  const int q = g_rtx ? rtx_count(g_rtx) : 0;
  InterlockedExchange(&g_pmap->txBuffCount, q > 1 ? q - 1 : 0);
}


/* the same for the microHAM port; its echo has left out the one that may wait */
static void fsk_bufcount(void) {
  if (g_pmap && fsk_serial()) InterlockedExchange(&g_pmap->txBuffCount, g_tx_pending);
}

/* ---- AFSK to a sound card (tx_out 3) -----------------------------------------
 * The playback device stays open while this output is chosen and plays
 * silence in RX: no click and no opening delay at each TX. PTT: RTS and/or
 * DTR of a COM port, the EasyFSK box ('[' … ']', its PTT / PA sequencer),
 * or none (VOX, or the logger keys the radio over CAT). PTT drops only
 * once the device has played out what it holds. */
#define WM_TXDRAIN   (WM_APP + 6)      /* audio thread: the AFSK tail has been rendered */
#define ID_T_DRAIN   1290              /* timers: the device has played out the tail */
#define ID_T_BOXEND  1291              /* the box did not answer ']' */
#define ID_T_TUNE    1292              /* Tune: the longest it keys      */
#define ID_T_TUNEOFF 1293              /* Tune: played out, PTT off      */
#define ID_T_TCIEND  1294              /* TCI: the SDR has played out what it holds, TRX off */
#define TUNE_MAX_MS  15000
#define VAC_HOLD_MS  300               /* "Using VAC": PTT held this much longer */

static ma_context g_nctx;            /* the null backend (IONOTTY_AUDIO_NULL: tests) */
static int        g_nctx_ok;
static ma_device  g_odev;
static int        g_odev_ok;
static HANDLE     g_ptt_h = INVALID_HANDLE_VALUE;
static int        g_ptt_on;
static volatile LONG g_tune;         /* Tune: a steady mark          */
static double     g_tune_ph, g_tune_env;
static FILE      *g_txraw;           /* IONOTTY_TXRAW: what goes out (mono, level applied) as raw float32 */

static double out_gain(void) { return pow(10.0, S.out_level_db / 20.0); }

/* AFSK for TCI or the sound card (their threads): n mono samples. done_msg
 * is posted to the main window once the tail has gone out. */
static void afsk_fill(float *mono, int n, int rate, double amp, UINT done_msg, WPARAM done_w) {
  char echo[64];
  int ne = 0;
  memset(mono, 0, sizeof(float) * (size_t)n);
  EnterCriticalSection(&g_txlock);
  if (g_tci_tx) {
    if (!g_afsk || g_afsk_rate != rate) {
      if (g_afsk) afsk_free(g_afsk);
      const int rv = S.rev;
      /* lead / tail: silence with PTT on (no tone before the text or after
       * it); the tone starts with one stop bit's worth of mark, so the
       * first start bit has an edge, and ends with the last stop bit */
      const double bd = S.baud > 0 ? S.baud : 45.45;
      AfskParams ap = { rate, rv ? S.space : S.mark, rv ? S.mark : S.space, S.baud, 1.5,
                        1.5 / bd, 0.0, amp, S.tx_lead_ms / 1000.0, S.tx_tail_ms / 1000.0 };
      g_afsk = afsk_new(&ap);
      g_afsk_rate = rate;
      g_afsk_started = 0;
    }
    if (!g_afsk_started) {
      afsk_start(g_afsk); g_afsk_started = 1;
      g_afsk_hold = (int)((double)g_afsk_hold_ms * rate / 1000.0);
      g_txt_first = GetTickCount(); g_txt_chrono = g_txt_frames = 0; g_txt_len = (unsigned)n; g_txt_rate = (unsigned)rate;
      tci_log("TX: 1. TX chrono %u ms po PTT (%d Hz, %d vzorku/kanal)", (unsigned)(g_txt_first - g_txt_ptt), rate, n);
    }
    int k = 0;
    if (g_afsk_hold > 0) { k = g_afsk_hold < n ? g_afsk_hold : n; g_afsk_hold -= k; }
    const int on = afsk_render(g_afsk, g_rtx, g_tx_end, mono + k, n - k, echo, &ne, (int)sizeof echo);
    g_txt_chrono++; g_txt_frames += (unsigned)n;
    tx_bufcount();
    if (ne) { if (!g_txt_char1) g_txt_char1 = GetTickCount(); g_txt_charN = GetTickCount(); g_txt_chars += (unsigned)ne; }
    /* the echoes before "the tail has gone out": with both in one block
     * the last character came after tx_finish and was never shown */
    char st[64];
    const int ns = afsk_reported(g_afsk, g_rtx, st, (int)sizeof st);
    for (int i = 0; i < ns; i++) PostMessageW(g_hwnd, WM_TXUP, 3, (unsigned char)st[i]);
    for (int i = 0; i < ne; i++) PostMessageW(g_hwnd, WM_TXUP, 2, (unsigned char)echo[i]);
    if (!on && !g_tx_done_posted) {
      g_tx_done_posted = 1; g_tci_tx = 0;
      const DWORD now = GetTickCount();
      const double wall = (now - g_txt_first) / 1000.0, aud = rate > 0 ? (double)g_txt_frames / rate : 0;
      tci_log("TX: konec AFSK %.2f s po PTT; %u chrono za %.2f s = %.2f s zvuku (pomer %.2f), %u znaku textu "
              "(1. za %.2f s, posledni za %.2f s po PTT)",
              (now - g_txt_ptt) / 1000.0, g_txt_chrono, wall, aud, aud > 0 ? wall / aud : 0, g_txt_chars,
              g_txt_char1 ? (g_txt_char1 - g_txt_ptt) / 1000.0 : -1.0, g_txt_charN ? (g_txt_charN - g_txt_ptt) / 1000.0 : -1.0);
      PostMessageW(g_hwnd, done_msg, done_w, 0);
    }
  }
  LeaveCriticalSection(&g_txlock);
}

/* the playback device wants n frames (audio thread) */
static void out_cb(ma_device *dev, void *outp, const void *inp, ma_uint32 n) {
  (void)inp;
  static float mono[4096];
  float *o = outp;
  const int rate = (int)dev->sampleRate;
  const float g = (float)out_gain();
  const int ch = (int)dev->playback.channels;
  while (n > 0) {
    const int m = n > 4096 ? 4096 : (int)n;
    if (g_tci_tx) afsk_fill(mono, m, rate, 1.0, WM_TXDRAIN, 0);
    else if (g_tune || g_tune_env > 0) {        /* Tune: the mark, 5 ms ramps */
      const double f = S.rev ? S.space : S.mark, ke = 1.0 / (0.005 * rate);
      for (int i = 0; i < m; i++) {
        if (g_tune) { g_tune_env += ke; if (g_tune_env > 1) g_tune_env = 1; }
        else { g_tune_env -= ke; if (g_tune_env < 0) g_tune_env = 0; }
        g_tune_ph += 2.0 * M_PI * f / rate;
        if (g_tune_ph > 2.0 * M_PI) g_tune_ph -= 2.0 * M_PI;
        mono[i] = (float)(g_tune_env * sin(g_tune_ph));
      }
    } else memset(mono, 0, sizeof(float) * (size_t)m);
    {
      static TxMon tm;
      txmon_push(&tm, mono, m, rate, 0.25f);    /* before the level: -12 dBFS on the spectrum */
    }
    for (int i = 0; i < m; i++) {
      const float v = mono[i] *= g;
      if (ch >= 2) {
        o[0] = S.out_chan == 2 ? 0.0f : v;
        o[1] = S.out_chan == 1 ? 0.0f : v;
        for (int c = 2; c < ch; c++) o[c] = 0.0f;
      } else o[0] = v;
      o += ch;
    }
    if (g_txraw) fwrite(mono, sizeof(float), (size_t)m, g_txraw);
    n -= (ma_uint32)m;
  }
}

/* what the device still holds when the tail has been rendered, plus the
 * Windows mixer and a USB codec */
static int out_drain_ms(void) {
  if (!g_odev_ok) return 0;
  const double r = g_odev.playback.internalSampleRate ? g_odev.playback.internalSampleRate : 48000.0;
  const double p = g_odev.playback.internalPeriods ? g_odev.playback.internalPeriods : 3;
  return (int)(1000.0 * g_odev.playback.internalPeriodSizeInFrames * p / r) + 60 + (S.out_vac ? VAC_HOLD_MS : 0);
}

static void out_close(void) {
  if (g_odev_ok) { ma_device_uninit(&g_odev); g_odev_ok = 0; }
  if (g_txraw) { fclose(g_txraw); g_txraw = NULL; }
}

static void out_open(void) {
  out_close();
  if (S.tx_out != 3) return;
  ma_context *ctx = g_ctx_ok ? &g_ctx : NULL;
  if (GetEnvironmentVariableW(L"IONOTTY_AUDIO_NULL", NULL, 0)) {   /* tests: no sound card needed */
    if (!g_nctx_ok) {
      ma_backend b[1] = { ma_backend_null };
      if (ma_context_init(b, 1, NULL, &g_nctx) == MA_SUCCESS) g_nctx_ok = 1;
    }
    ctx = g_nctx_ok ? &g_nctx : NULL;
  }
  if (!ctx) { tci_log("AFSK: zadny zvukovy backend"); return; }
  ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
  cfg.playback.format = ma_format_f32;
  cfg.playback.channels = 2;
  cfg.sampleRate = 48000;
  cfg.periodSizeInMilliseconds = 10;
  cfg.performanceProfile = ma_performance_profile_low_latency;
  cfg.dataCallback = out_cb;
  ma_device_info *infos = NULL;
  ma_uint32 count = 0;
  if (S.out_device[0] && ma_context_get_devices(ctx, &infos, &count, NULL, NULL) == MA_SUCCESS) {
    for (ma_uint32 i = 0; i < count; i++) {
      wchar_t w[256];
      utf8_to_w(infos[i].name, w, 256);
      if (!wcscmp(w, S.out_device)) { cfg.playback.pDeviceID = &infos[i].id; break; }
    }
  }
  if (ma_device_init(ctx, &cfg, &g_odev) != MA_SUCCESS) { tci_log("AFSK: vystup nejde otevrit"); return; }
  if (ma_device_start(&g_odev) != MA_SUCCESS) { ma_device_uninit(&g_odev); tci_log("AFSK: vystup nejde spustit"); return; }
  g_odev_ok = 1;
  {
    wchar_t raw[MAX_PATH];
    if (GetEnvironmentVariableW(L"IONOTTY_TXRAW", raw, MAX_PATH)) g_txraw = _wfopen(raw, L"wb");
  }
  tci_log("AFSK: vystup %d Hz, perioda %u x %u vzorku, doznivani %d ms", (int)g_odev.playback.internalSampleRate,
          (unsigned)g_odev.playback.internalPeriods, (unsigned)g_odev.playback.internalPeriodSizeInFrames, out_drain_ms());
}

static int ptt_com_used(void) { return S.tx_out == 3 && S.afsk_ptt >= PTT_RTS && S.afsk_ptt <= PTT_RTSDTR; }

static void ptt_close(void) {
  if (g_ptt_h != INVALID_HANDLE_VALUE) {
    EscapeCommFunction(g_ptt_h, CLRRTS);
    EscapeCommFunction(g_ptt_h, CLRDTR);
    CloseHandle(g_ptt_h);
    g_ptt_h = INVALID_HANDLE_VALUE;
  }
  g_ptt_on = 0;
}

static void ptt_open(void) {
  ptt_close();
  if (!ptt_com_used()) return;
  wchar_t n[32];
  swprintf(n, 32, L"\\\\.\\COM%d", S.ptt_com);
  g_ptt_h = CreateFileW(n, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
  if (g_ptt_h == INVALID_HANDLE_VALUE) { tci_log("AFSK: PTT port COM%d nejde otevrit", S.ptt_com); return; }
  DCB d = { 0 };
  d.DCBlength = sizeof d;
  if (GetCommState(g_ptt_h, &d)) {   /* the lines stay ours: no handshake */
    d.fRtsControl = RTS_CONTROL_DISABLE;
    d.fDtrControl = DTR_CONTROL_DISABLE;
    d.fOutxCtsFlow = d.fOutxDsrFlow = FALSE;
    SetCommState(g_ptt_h, &d);
  }
  EscapeCommFunction(g_ptt_h, CLRRTS);
  EscapeCommFunction(g_ptt_h, CLRDTR);
}

/* PTT for the sound card (main thread). The box: '[' here; it drops PTT
 * on ']' (after the text) or '\' (abort), sent by the callers. */
static void ptt_set(int on) {
  if (S.tx_out != 3) return;
  if (ptt_com_used() && g_ptt_h != INVALID_HANDLE_VALUE) {
    if (S.afsk_ptt == PTT_RTS || S.afsk_ptt == PTT_RTSDTR) EscapeCommFunction(g_ptt_h, on ? SETRTS : CLRRTS);
    if (S.afsk_ptt == PTT_DTR || S.afsk_ptt == PTT_RTSDTR) EscapeCommFunction(g_ptt_h, on ? SETDTR : CLRDTR);
  } else if (S.afsk_ptt == PTT_EASYFSK && on && g_fsk) fsk_write(g_fsk, "[", 1);
  if (on != g_ptt_on) tci_log("AFSK: PTT %s", on ? "ON" : "off");
  g_ptt_on = on;
}

/* the box's PA lead + PTT lead, as it last reported them */
/* how long after the last tone the SDR may still play what it holds */
static UINT tci_drain_ms(void) {
  return g_txt_rate ? (UINT)(4000.0 * g_txt_len / g_txt_rate) + 150 : 300;
}

static int box_lead_ms(void) {
  if (S.afsk_ptt != PTT_EASYFSK || !g_fsk) return 0;
  FskCfg c;
  fsk_cfg(g_fsk, &c);
  return (c.pa_lead > 0 ? c.pa_lead : 0) + (c.ptt_lead > 0 ? c.ptt_lead : 0);
}

static void tx_status(void) {
  wchar_t b[200];
  const wchar_t *st = g_tune ? L"TUNE" : g_txs == TXS_ON ? L"TX" : g_txs == TXS_DRAIN ? L"TX (ending)" : L"RX";
  if (fsk_serial()) {
    if (!g_fsk) swprintf(b, 200, L"%ls · microHAM COM%d: cannot open (in use, or not an FSK port)", st, S.fsk_com);
    else swprintf(b, 200, L"%ls · microHAM COM%d %.2f Bd, PTT on RTS", st, S.fsk_com, S.baud);
  } else if (S.tx_out == 2) {
    if (!g_fsk) swprintf(b, 200, L"%ls · EasyFSK COM%d: cannot open", st, S.fsk_com);
    else {
      wchar_t bn[100];
      MultiByteToWideChar(CP_UTF8, 0, fsk_banner(g_fsk), -1, bn, 100);
      swprintf(b, 200, L"%ls · EasyFSK COM%d %ls %ls", st, S.fsk_com,
               fsk_ready(g_fsk) ? L"ready" : L"(waiting for the box)", bn);
    }
  } else if (S.tx_out == 4) {
    if (!g_wk) swprintf(b, 200, L"%ls · WinKeyer COM%d: cannot open", st, S.fsk_com);
    else if (!wk_version(g_wk)) swprintf(b, 200, L"%ls · WinKeyer COM%d (waiting for the keyer)", st, S.fsk_com);
    else if (!wk_ready(g_wk))
      swprintf(b, 200, L"%ls · WinKeyer COM%d version %d: RTTY needs 3.1 or newer", st, S.fsk_com, wk_version(g_wk));
    else swprintf(b, 200, L"%ls · WinKeyer COM%d ready, version %d.%d rev %d", st, S.fsk_com,
                  wk_version(g_wk) / 10, wk_version(g_wk) % 10, wk_minor(g_wk));
  } else if (S.tx_out == 3) {
    static const wchar_t *const LN[] = { L"", L"RTS", L"DTR", L"RTS+DTR" };
    wchar_t pt[80];
    if (ptt_com_used())
      swprintf(pt, 80, L"PTT COM%d %ls%ls", S.ptt_com, LN[S.afsk_ptt], g_ptt_h == INVALID_HANDLE_VALUE ? L": cannot open" : L"");
    else if (S.afsk_ptt == PTT_EASYFSK)
      swprintf(pt, 80, L"PTT EasyFSK COM%d %ls", S.fsk_com, !g_fsk ? L": cannot open" : fsk_ready(g_fsk) ? L"ready" : L"(waiting for the box)");
    else swprintf(pt, 80, L"PTT: VOX / logger");
    swprintf(b, 200, L"%ls · AFSK %ls · %ls", st, !g_odev_ok ? L"output: cannot open" :
             S.out_device[0] ? S.out_device : L"default output", pt);
  } else if (S.tx_out == 1 || S.rx_in == 1) {
    wchar_t sv[64];
    MultiByteToWideChar(CP_UTF8, 0, tci_server(g_tci), -1, sv, 64);
    wchar_t md[16];
    MultiByteToWideChar(CP_UTF8, 0, tci_mode(g_tci), -1, md, 16);
    CharUpperW(md);
    swprintf(b, 200, L"%ls · TCI %ls:%d %ls %ls %ls", S.tx_out ? st : L"", S.tci_host, S.tci_port,
             tci_up(g_tci) ? L"connected" : L"not connected", sv, md);
  } else if (S.rx_in == 2) {
    swprintf(b, 200, L"receive only · SDR VFO %c %.2f kHz %ls", L'A' + S.sdr_vfo, sdr_shown(S.sdr_vfo) / 1000.0, g_sdr_lsb[S.sdr_vfo] ? L"LSB" : L"USB");
  } else {
    swprintf(b, 200, L"receive only");
  }
  if (wcscmp(b, g_txmsg)) { wcscpy(g_txmsg, b); SetWindowTextW(h_txstat, b); }
}

/* TCI audio in (network thread): 12 kS/s stereo → 11025 for the decoders.
 * Linear interpolation left each tone a ghost (2125 Hz → 1150 Hz at
 * -28 dB); core/resample.c takes it down cleanly (1.2.x). */
static void tci_audio(void *user, const float *lr, int n, int rate) {
  (void)user;
  static Resampler *rs;
  static float out[2 * 4096];
  if (S.rx_in != 1 || g_wav[0] || rate <= 0) return;
  if (!rs || rs_fin(rs) != rate) {
    rs_free(rs);
    rs = rs_new(rate, AUDIO_FS, 2);
    if (!rs) return;
  }
  while (n > 0) {
    const int m = n > 1024 ? 1024 : n;               /* ≤ 4096 out for rate ≥ 2.8 k */
    const int k = rs_process(rs, lr, m, out);
    if (k > 0) on_audio(NULL, NULL, out, (ma_uint32)k);
    lr += 2 * m;
    n -= m;
  }
}

/* TCI wants n stereo TX frames (network thread) */
static void tci_txfill(void *user, float *lr, int n, int rate) {
  (void)user;
  static float mono[1 << 16];
  memset(lr, 0, sizeof(float) * 2 * (size_t)n);
  if (n > (int)(sizeof mono / sizeof mono[0])) n = sizeof mono / sizeof mono[0];
  if (!g_tci_tx || S.tx_out != 1) return;
  afsk_fill(mono, n, rate, 0.5, WM_TXUP, 1);
  for (int i = 0; i < n; i++) lr[2 * i] = lr[2 * i + 1] = mono[i];
  static TxMon tm;
  txmon_push(&tm, mono, n, rate, 0.5f);

}

static void ef_win_refresh(void);
static void fsk_sync_reset(void);

static void wk_sync_reset(void);
static void wk_win_refresh(void);

static void sdr_follow_vfo(void);
static void backends_close(int keep_tci) {
  if (g_fsk) { fsk_close(g_fsk); g_fsk = NULL; }
  if (g_wk) { wk_close(g_wk); g_wk = NULL; }
  out_close();
  ptt_close();
  if (keep_tci) return;
  if (g_tci) { tci_stop(g_tci); g_tci = NULL; }
  g_tci_vfo = g_tci_vfob = 0;
  g_tci_offs = -1;
  sdr_win_dial();
  if (g_tci_lsb) { g_tci_lsb = 0; spec_dir_changed(); }
  sdr_follow_vfo();
}

/* (Re)open what the settings ask for. A TCI connection to the same server
 * stays up (another output, port or input does not concern it), unless
 * reconnect asks for a new one. */
static void backends_reopen(int reconnect) {
  const int want = want_tci();
  char host[256];
  WideCharToMultiByte(CP_UTF8, 0, S.tci_host, -1, host, sizeof host, NULL, NULL);
  backends_close(want && !reconnect && tci_same(g_tci, host, S.tci_port));
  if (fsk_box_used()) g_fsk = fsk_open(S.fsk_com, g_hwnd, WM_FSK);
  if (S.tx_out == 4) g_wk = wk_open(S.fsk_com, g_hwnd, WM_WK);
  fsk_sync_reset();
  if (fsk_serial()) {
    g_fsk = fsk_open_serial(S.fsk_com, g_hwnd, WM_FSK);
    fsk_serial_params(g_fsk, S.baud, S.tx_lead_ms, S.tx_tail_ms, 0);
  }
  wk_sync_reset();
  if (want && g_tci) tci_set_rx_audio(g_tci, S.rx_in == 1);
  else if (want) {
    g_tci = tci_start(host, S.tci_port, S.rx_in == 1, g_hwnd, WM_TCI, tci_audio, tci_txfill, NULL);
  } else tci_log("TCI se nepouziva: v Settings nastav 'Receive from' nebo 'Transmit via' na TCI");
  out_open();
  ptt_open();
  g_txmsg[0] = 0;
  tx_status();
  ef_win_refresh();
  af_win_refresh();
}
static void backends_open(void) { backends_reopen(0); }

/* What goes out on the air, at once in every pane (A, B and C) and to
 * every DXLog window ("TX|"); the MMTTY host gets it from host_echo().
 * '\r' = a new line. C's late words: rx_write (pane C), LateQ (DXLog). */
static void tx_show(int c) {
  rx_before(2, 0);
  for (int k = 0; k < PV; k++) rx_put(k, c == '\r' ? L'\r' : (wchar_t)c, TX_COLOR);
  late_tx(&g_late_dxl, g_dxl, c);
  for (int k = 0; k < 2; k++) dxl_tx_char(g_dxp[k], c);
  late_tx(&g_late_c, g_dxp[2], c);
}
/* a TX starts: a new block in pane C */
static void tx_c_begin(void) {
  rx_flush(2);
  g_txc_on = 1;
  g_txc_len = g_txc_hold = 0;
}
static void tune_stop(int now);
static void tune_cancel(void);

/* EasyFSK on the spectrum: the box keys the radio itself and sends us no
 * audio, so the spectrum gets the same text keyed by our own modulator,
 * paced by the clock: started with '[' after the box's PA + PTT lead, fed
 * as the text goes to the box, ended with ']' (main thread, on_tick). */
static Afsk   *g_mafsk;
static RttyTx *g_mrtx;
static int     g_mon_on, g_mon_end, g_mon_hold;
static DWORD   g_mon_t0;
static long long g_mon_done;          /* samples rendered since g_mon_t0 */

static void fskmon_begin(void) {
  if (!fsk_keyer() || !S.tx_spec) return;
  if (g_mon_on) { g_mon_end = 0; return; }
  if (!g_mrtx) g_mrtx = rtx_new(TX_USOS_MMTTY);
  if (!g_mrtx) return;
  rtx_begin(g_mrtx);
  if (g_mafsk) afsk_free(g_mafsk);
  const int rv = S.rev;
  AfskParams ap = { AUDIO_FS, rv ? S.space : S.mark, rv ? S.mark : S.space, S.baud, 1.5, 0.02, 0.02, 0.25 };
  g_mafsk = afsk_new(&ap);
  if (!g_mafsk) return;
  afsk_start(g_mafsk);
  FskCfg c;
  fsk_cfg(g_fsk, &c);
  const int lead = S.tx_out == 4 || fsk_serial() ? S.tx_lead_ms : (c.pa_lead > 0 ? c.pa_lead : 0) + (c.ptt_lead > 0 ? c.ptt_lead : 0);
  g_mon_hold = (int)(lead * AUDIO_FS / 1000.0);
  g_mon_t0 = GetTickCount();
  g_mon_done = 0;
  g_mon_end = 0;
  g_mon_on = 1;
}
static void fskmon_char(int c) { if (g_mon_on) rtx_put(g_mrtx, c); }
static void fskmon_end(void) { g_mon_end = 1; }
static void fskmon_stop(void) { g_mon_on = 0; }
static void fskmon_tick(void) {
  if (!g_mon_on || !g_mafsk) return;
  long long due = (long long)((GetTickCount() - g_mon_t0) * AUDIO_FS / 1000.0) - g_mon_done;
  if (due > (long long)AUDIO_FS) {    /* the window was held up: skip, keep in step */
    g_mon_done += due - (long long)AUDIO_FS;
    due = (long long)AUDIO_FS;
  }
  static TxMon tm;
  float buf[1024];
  char echo[64];
  while (due > 0 && g_mon_on) {
    const int k = due > 1024 ? 1024 : (int)due;
    int ne = 0, h = g_mon_hold < k ? g_mon_hold : k;
    memset(buf, 0, sizeof buf);
    g_mon_hold -= h;
    if (!afsk_render(g_mafsk, g_mrtx, g_mon_end, buf + h, k - h, echo, &ne, (int)sizeof echo)) g_mon_on = 0;
    txmon_push(&tm, buf, k, (int)AUDIO_FS, 1.0f);
    g_mon_done += k;
    due -= k;
  }
}

/* The host is back in RX: the event, then the RX text held for it. After an
 * abort at once, not when PTT has dropped: a logger may start its next text
 * meanwhile, and one that takes us for still in TX sends no new RXM_PTT. */
static void host_rx(void) {
  post_app(TXM_PTTEVENT, 0);
  if (g_heldn) {
    post_app(TXM_CHAR, '\r'); post_app(TXM_CHAR, '\n');
    for (int i = 0; i < g_heldn; i++) post_app(TXM_CHAR, (unsigned char)g_held[i]);
    g_heldn = 0;
  }
}

/* TRX off. The SDR confirms it, maybe only after the next TX has begun:
 * that answer must not end the new one (WM_TCI). */
static void tci_trx_off(void) {
  if (tci_up(g_tci)) { g_trx_off_wait = 1; g_trx_off_t = GetTickCount(); }
  tci_cmd(g_tci, "TRX:0,false;");
}

static void tx_finish(void) {
  fskmon_stop();
  EnterCriticalSection(&g_txlock);
  g_tci_tx = 0;
  if (g_rtx) rtx_clear(g_rtx);
  LeaveCriticalSection(&g_txlock);
  KillTimer(g_hwnd, ID_T_DRAIN);
  KillTimer(g_hwnd, ID_T_BOXEND);
  KillTimer(g_hwnd, ID_T_TCIEND);
  if (S.tx_out == 3 && g_ptt_on && !g_tune) ptt_set(0);
  const int was = g_txs != TXS_RX;
  const int told = g_aborting;        /* the host knows since the abort */
  g_txs = TXS_RX;
  g_aborting = 0;
  g_tx_pending = 0;
  if (!g_tune) set_tx(0);
  if (was) {
    if (!told) host_rx();
    tx_show('\r');
    for (int k = 0; k < NPANE; k++) rx_flush(k);
  }
  tx_status();
}

/* the AFSK from the start: lead, then the queued text (g_txlock held) */
static void afsk_begin_locked(int hold_ms) {
  if (!g_rtx) g_rtx = rtx_new(TX_USOS_MMTTY);
  rtx_begin(g_rtx);
  g_tx_end = 0;
  g_tx_done_posted = 0;
  g_afsk_started = 0;
  g_afsk_hold_ms = hold_ms;
  g_txt_ptt = GetTickCount(); g_txt_char1 = g_txt_charN = 0; g_txt_chars = 0;
  if (g_afsk) { afsk_free(g_afsk); g_afsk = NULL; }  /* tones and speed as now */
  g_tci_tx = 1;
}

/* the microHAM port, also again after the Router was restarted or the USB
 * link dropped (at the next TX, at most once a second) */
static int serial_open(void) {
  static DWORD last;
  const DWORD now = GetTickCount();
  if (last && now - last < 1000) return 0;
  last = now ? now : 1;
  g_fsk = fsk_open_serial(S.fsk_com, g_hwnd, WM_FSK);
  if (g_fsk) last = 0;
  return g_fsk != NULL;
}

static void tx_begin(void) {
  if (g_txs == TXS_ON) return;
  if (g_tune) tune_stop(1);           /* the text takes over Tune's PTT */
  if (g_txs == TXS_DRAIN) {
    g_txs = TXS_ON;
    EnterCriticalSection(&g_txlock);
    g_tx_end = 0;
    /* the tail may be out already (the SDR or the sound card playing out
     * what it holds, or the box ending): start again, PTT stays */
    const int restart = afsk_tx() && (!g_tci_tx || g_aborting);
    const int again = g_aborting;
    if (again) { g_aborting = 0; g_abort_t = 0; g_tx_pending = 0; }
    if (restart) afsk_begin_locked(0);
    LeaveCriticalSection(&g_txlock);
    if (again) {                      /* for the host and the panes a new TX */
      post_app(TXM_PTTEVENT, 1);
      tx_c_begin();
      tx_show('\r');
    }
    if (restart) {
      KillTimer(g_hwnd, ID_T_TCIEND);
      KillTimer(g_hwnd, ID_T_DRAIN);
      KillTimer(g_hwnd, ID_T_BOXEND);
      if (S.afsk_ptt == PTT_EASYFSK) ptt_set(1);   /* '[' again, in case ']' went */
    }
    if (fsk_text()) { fsk_write(g_fsk, "[", 1); fskmon_begin(); }
    if (S.tx_out == 4) { wk_begin(g_wk); fskmon_begin(); }
    tx_status();
    return;
  }
  if (fsk_serial() && !g_fsk && !serial_open()) {   /* no port: no TX, and the host knows */
    post_app(TXM_PTTEVENT, 0);
    tx_status();
    return;
  }
  g_txs = TXS_ON;
  g_abort_t = 0;
  g_boxn = 0;
  g_tx_pending = 0;
  set_tx(1);
  post_app(TXM_PTTEVENT, 1);
  tx_c_begin();
  tx_show('\r');
  if (fsk_text()) {
    if (fsk_serial()) fsk_serial_params(g_fsk, S.baud, S.tx_lead_ms, S.tx_tail_ms, 0);
    fsk_write(g_fsk, "[", 1);
    fskmon_begin();
  } else if (S.tx_out == 4) {
    wk_begin(g_wk);
    fskmon_begin();
  } else if (S.tx_out == 1) {
    EnterCriticalSection(&g_txlock);
    afsk_begin_locked(0);
    LeaveCriticalSection(&g_txlock);
    tci_cmd(g_tci, "TRX:0,true,tci;");
  } else if (S.tx_out == 3) {
    const int was_on = g_ptt_on;
    ptt_set(1);                       /* PTT first, then the tones */
    EnterCriticalSection(&g_txlock);
    afsk_begin_locked(was_on ? 0 : box_lead_ms());
    LeaveCriticalSection(&g_txlock);
  }
  tx_status();
}

static void tx_char(int c) {
  if (c >= 'a' && c <= 'z') c -= 32;
  if (!rtx_sendable(c) || g_aborting) return;
  /* the rest of a text the host was still sending when it was stopped: not
   * kept for the start of the next transmission. A pause ends it. */
  if (g_txs == TXS_RX && g_abort_t) {
    const DWORD now = GetTickCount();
    if (now - g_abort_t < TX_ABORT_DROP_MS) { g_abort_t = now ? now : 1; return; }
    g_abort_t = 0;
  }
  if (fsk_text()) {
    char b = (char)c;
    if (fsk_write(g_fsk, &b, 1) == 1) {
      g_tx_pending++;
      if (S.tx_out == 2 && g_boxn < (int)sizeof g_boxq) g_boxq[g_boxn++] = b;
      fsk_bufcount();
      fskmon_char(c);
    }
  } else if (S.tx_out == 4) {
    if (g_wk) { if (wk_char(g_wk, c)) g_tx_pending++; fskmon_char(c); }
  } else if (afsk_tx()) {
    EnterCriticalSection(&g_txlock);
    if (!g_rtx) g_rtx = rtx_new(TX_USOS_MMTTY);
    if (rtx_put(g_rtx, c)) g_tx_pending++;
    tx_bufcount();
    LeaveCriticalSection(&g_txlock);
  }
}

/* RX once the text is out */
static void tx_end(void) {
  if (g_txs == TXS_RX) return;
  if (S.tx_out == 0 || (fsk_serial() && !g_fsk)) { tx_finish(); return; }
  g_txs = TXS_DRAIN;
  if (fsk_text()) { fsk_write(g_fsk, "]", 1); fskmon_end(); }
  else if (S.tx_out == 4) { if (g_wk) { wk_end(g_wk); fskmon_end(); } else tx_finish(); }
  else {
    EnterCriticalSection(&g_txlock);
    g_tx_end = 1;
    LeaveCriticalSection(&g_txlock);
    if (S.tx_out == 1 ? !tci_up(g_tci) : !g_odev_ok) tx_finish();
  }
  tx_status();
}

/* sound card: the tail has been rendered (WM_TXDRAIN), then played out
 * (ID_T_DRAIN): PTT off, or ']' to the box, which drops PTT after its
 * PTT / PA tail and answers "cmd:" (WM_FSK → tx_finish) */
static void tx_drained(void) {
  if (g_txs == TXS_RX || g_tci_tx) return;
  if (S.afsk_ptt == PTT_EASYFSK && g_fsk) {
    fsk_write(g_fsk, "]", 1);
    SetTimer(g_hwnd, ID_T_BOXEND, 3000, NULL);
  } else tx_finish();
}

static void tx_abort(void) {
  if (g_aborting) return;             /* stopped already, PTT about to drop */
  if (g_txs != TXS_RX) { g_abort_t = GetTickCount(); if (!g_abort_t) g_abort_t = 1; }
  tune_cancel();                      /* Stop, or the logger's abort, ends Tune too */
  if (fsk_text() && g_fsk) fsk_write(g_fsk, "\\", 1);
  if (S.tx_out == 4 && g_wk) wk_abort(g_wk);
  fskmon_stop();
  if (afsk_tx()) {
    EnterCriticalSection(&g_txlock);
    if (g_rtx) rtx_clear(g_rtx);
    if (g_afsk) afsk_abort(g_afsk);
    LeaveCriticalSection(&g_txlock);
  }
  /* AFSK: the tones fade out at once, but PTT stays for the PTT tail (the
   * sequencer's time between signal and PTT), and until what the output
   * (WM_TXDRAIN, then ID_T_DRAIN) or the SDR (WM_TXUP 1, then ID_T_TCIEND)
   * holds has played out. Dropped earlier, the rest of the text waited in a
   * virtual cable, the driver or the SDR and went out at the start of the
   * next TX, in its PTT lead. */
  if (afsk_tx() && g_txs != TXS_RX && (S.tx_out == 1 ? tci_up(g_tci) : g_odev_ok)) {
    g_aborting = 1;
    EnterCriticalSection(&g_txlock);
    g_tx_end = 1;
    const int rendering = g_tci_tx && g_afsk && g_afsk_started;
    if (!rendering) g_tci_tx = 0;
    tx_bufcount();
    LeaveCriticalSection(&g_txlock);
    g_tx_pending = 0;
    g_txs = TXS_DRAIN;
    host_rx();
    if (S.tx_out == 1) {
      /* while rendering: only in case no chrono comes any more */
      SetTimer(g_hwnd, ID_T_TCIEND, rendering ? 1500 + (UINT)(S.tx_tail_ms > 0 ? S.tx_tail_ms : 0) : tci_drain_ms(), NULL);
      tci_log("AFSK: abort, TRX off po dohrani");
    } else {
      if (!rendering) SetTimer(g_hwnd, ID_T_DRAIN, (UINT)out_drain_ms(), NULL);
      tci_log("AFSK: abort, PTT po dohrani (%d ms)", out_drain_ms());
    }
    tx_status();
    return;
  }
  tx_finish();
}

/* the output is about to change or close: no waiting for what it holds */
static void tx_abort_now(void) {
  tx_abort();
  if (g_txs == TXS_RX) return;
  if (S.tx_out == 1) tci_trx_off();
  if (S.tx_out == 3 && S.afsk_ptt == PTT_EASYFSK && g_fsk) fsk_write(g_fsk, "\\", 1);
  tx_finish();
}

static void tx_clear(void) {          /* RXM_PTT 4 */
  if (afsk_tx()) {
    EnterCriticalSection(&g_txlock);
    if (g_rtx) { g_tx_pending -= rtx_count(g_rtx); rtx_clear(g_rtx); }
    LeaveCriticalSection(&g_txlock);
    if (g_tx_pending < 0) g_tx_pending = 0;
  }
  if (fsk_serial()) {
    fsk_clear(g_fsk);
    if (g_mrtx) rtx_clear(g_mrtx);
    g_tx_pending = 0;
    fsk_bufcount();
  }
  /* EasyFSK can only drop its text together with PTT ('\'): left alone */
}

/* Tune (sound card): a steady mark at the TX level, PTT on, for setting the
 * radio's ALC; ends by itself after TUNE_MAX_MS. */
static void tune_start(void) {
  if (S.tx_out != 3 || g_txs != TXS_RX || g_tune) return;
  set_tx(1);
  ptt_set(1);
  KillTimer(g_hwnd, ID_T_TUNEOFF);
  InterlockedExchange(&g_tune, 1);
  SetTimer(g_hwnd, ID_T_TUNE, TUNE_MAX_MS, NULL);
  tx_status();
  af_win_refresh();
}
/* now = a transmission takes over (PTT stays); else fade, play out, PTT off */
static void tune_stop(int now) {
  if (!g_tune) return;
  InterlockedExchange(&g_tune, 0);
  KillTimer(g_hwnd, ID_T_TUNE);
  if (!now) SetTimer(g_hwnd, ID_T_TUNEOFF, out_drain_ms() + 10, NULL);
  tx_status();
  af_win_refresh();
}
/* Tune off at once: PTT off now (the output or PTT is about to change) */
static void tune_cancel(void) {
  if (!g_tune) return;
  InterlockedExchange(&g_tune, 0);
  KillTimer(g_hwnd, ID_T_TUNE);
  KillTimer(g_hwnd, ID_T_TUNEOFF);
  if (g_txs != TXS_RX) return;
  if (S.afsk_ptt == PTT_EASYFSK && g_fsk) fsk_write(g_fsk, "\\", 1);
  ptt_set(0);
  set_tx(0);
  tx_status();
  af_win_refresh();
}
static void tune_off(void) {          /* ID_T_TUNEOFF */
  KillTimer(g_hwnd, ID_T_TUNEOFF);
  if (g_tune || g_txs != TXS_RX) return;
  if (S.afsk_ptt == PTT_EASYFSK && g_fsk) fsk_write(g_fsk, "\\", 1);
  ptt_set(0);
  set_tx(0);
  tx_status();
}

/* As MMTTY: the host gets the transmitted text back (TXM_CHAR), each
 * character when it is the next to be keyed (rtx_report), with a box when
 * the box echoes it. ini tx_host_echo=0 turns it off. */
static void host_echo(int c) { if (S.host_echo) post_app(TXM_CHAR, c); }

/* The EasyFSK box prints more than echoes (the newline before "cmd:", its
 * configuration): the host gets only characters we handed to the box, in
 * their order. The box may skip one, so look a little ahead. */
static int box_echoed(int c) {
  for (int i = 0; i < 3 && i < g_boxn; i++)
    if (g_boxq[i] == (char)c) {
      g_boxn -= i + 1;
      memmove(g_boxq, g_boxq + i + 1, (size_t)g_boxn);
      return 1;
    }
  return 0;
}

static void tx_echo(int c) {
  if (g_tx_pending > 0) g_tx_pending--;
  /* AFSK: already before it started */
  if (S.tx_out == 2 ? box_echoed(c) : !afsk_tx()) host_echo(c);
  fsk_bufcount();
  if (c == '\r') return;
  tx_show(c == '\n' ? '\r' : c);
}

/* EasyFSK: bring the box to the settings, one command at a time and only
 * in RX. The box keeps each in its EEPROM and answers with its whole
 * configuration (FskCfg), so a value goes out only when the box reports
 * another one, and the same command at most once per connection (EEPROM
 * wear, a box that clamps a value). Speed: the RTTY speed; polarity and
 * the PTT/PA times: the EasyFSK window (-1 = leave the box's own). */
static unsigned g_fsk_wait_ser;      /* waiting for the answer to a command */
static DWORD    g_fsk_wait_t;
static int      g_fsk_waiting, g_fsk_asked;
static int      g_fsk_sent[6];        /* per item: the value sent, -2 none   */
static void fsk_sync_reset(void) {
  g_fsk_waiting = g_fsk_asked = 0;
  for (int i = 0; i < 6; i++) g_fsk_sent[i] = -2;
}
static int fsk_send_once(int item, int value, const char *cmd) {
  if (g_fsk_sent[item] == value) return 0;
  g_fsk_sent[item] = value;
  fsk_write(g_fsk, cmd, (int)strlen(cmd));
  tci_log("EasyFSK: posilam %.*s", (int)strcspn(cmd, "\r"), cmd);
  return 1;
}
static void fsk_sync(void) {
  if (!fsk_box_used() || !g_fsk || !fsk_ready(g_fsk) || g_txs != TXS_RX || g_tune) return;
  FskCfg c;
  fsk_cfg(g_fsk, &c);
  if (g_fsk_waiting) {   /* the answer, or 2 s */
    if (c.serial == g_fsk_wait_ser && GetTickCount() - g_fsk_wait_t < 2000) return;
    g_fsk_waiting = 0;
    fsk_cfg(g_fsk, &c);
  }
  int sent = 0;
  if (c.baud100 < 0 && !g_fsk_asked) {   /* no report since the port opened */
    g_fsk_asked = 1;
    fsk_write(g_fsk, "~?", 2);
    sent = 1;
  }
  const int want = (int)(S.baud * 100 + 0.5);
  const char *bc = want <= 4600 ? "~4" : want <= 5100 ? "~5" : want <= 7600 ? "~7" : NULL;
  const int bwant = want <= 4600 ? 4545 : want <= 5100 ? 5000 : 7500;
  if (!sent && bc) {
    if (c.baud100 >= 0) { if (c.baud100 != bwant) sent = fsk_send_once(0, bwant, bc); }
    else if (want != S.fsk_baud) sent = fsk_send_once(0, bwant, bc);   /* the box did not answer "~?" */
    if (c.baud100 >= 0 || sent) S.fsk_baud = want;
  }
  if (!sent && S.fsk_pol >= 0 && c.mark_high >= 0 && c.mark_high != (S.fsk_pol == 0))
    sent = fsk_send_once(1, S.fsk_pol, S.fsk_pol ? "~1" : "~0");
  if (c.ptt_lead >= 0) {     /* firmware 2.2.0+ */
    static const char L[4] = { 'L', 'T', 'l', 't' };
    const int box[4] = { c.ptt_lead, c.ptt_tail, c.pa_lead, c.pa_tail };
    for (int i = 0; i < 4 && !sent; i++) {
      if (S.fsk_ms[i] < 0 || S.fsk_ms[i] == box[i]) continue;
      char cmd[16];
      snprintf(cmd, sizeof cmd, "~%c%d\r", L[i], S.fsk_ms[i]);
      sent = fsk_send_once(2 + i, S.fsk_ms[i], cmd);
    }
  }
  if (sent) { g_fsk_waiting = 1; g_fsk_wait_ser = c.serial; g_fsk_wait_t = GetTickCount(); }
}

/* ---- EasyFSK window: the box's polarity and PTT/PA times ------------------ */
#define ID_EF_INFO   1100
#define ID_EF_NOW    1101
#define ID_EF_POL    1102
#define ID_EF_MS0    1103         /* + 0..3: PTT lead, PTT tail, PA lead, PA tail */
#define ID_EF_READ   1110
#define ID_EF_WRITE  1111
#define ID_EF_NOTE   1112

static void ef_win_refresh(void) {
  if (!g_ef_w) return;
  wchar_t a[200], b[200];
  FskCfg c;
  fsk_cfg(g_fsk, &c);
  if (!fsk_box_used()) swprintf(a, 200, L"Not in use: Settings \x2192 Transmit via \x2192 EasyFSK / TinyFSK (or Sound card with EasyFSK PTT).");
  else if (!g_fsk) swprintf(a, 200, L"COM%d: cannot open the port.", S.fsk_com);
  else if (!fsk_ready(g_fsk)) swprintf(a, 200, L"COM%d: waiting for the box\x2026", S.fsk_com);
  else {
    wchar_t bn[100];
    MultiByteToWideChar(CP_UTF8, 0, fsk_banner(g_fsk), -1, bn, 100);
    swprintf(a, 200, L"COM%d: %ls", S.fsk_com, bn[0] ? bn : L"box ready");
  }
  if (c.baud100 < 0) swprintf(b, 200, L"The box has not reported its configuration yet.");
  else {
    wchar_t t[100] = L" \x00b7 no PTT / PA times (firmware before 2.2.0)";
    if (c.ptt_lead >= 0)
      swprintf(t, 100, L" \x00b7 PTT %d / %d ms \x00b7 PA %d / %d ms", c.ptt_lead, c.ptt_tail, c.pa_lead, c.pa_tail);
    swprintf(b, 200, L"Box now: %.2f Bd \x00b7 mark = %ls%ls", c.baud100 / 100.0,
             c.mark_high < 0 ? L"?" : c.mark_high ? L"HIGH" : L"LOW", t);
  }
  SetDlgItemTextW(g_ef_w, ID_EF_INFO, a);
  SetDlgItemTextW(g_ef_w, ID_EF_NOW, b);
  const int no_times = c.baud100 >= 0 && c.ptt_lead < 0;
  for (int i = 0; i < 4; i++) EnableWindow(GetDlgItem(g_ef_w, ID_EF_MS0 + i), !no_times);
  EnableWindow(GetDlgItem(g_ef_w, ID_EF_READ), c.baud100 >= 0);
}

static void ef_fill(int pol, const int ms[4]) {
  SendDlgItemMessageW(g_ef_w, ID_EF_POL, CB_SETCURSEL, pol < 0 ? 0 : pol + 1, 0);
  for (int i = 0; i < 4; i++) {
    wchar_t b[16] = L"";
    if (ms[i] >= 0) swprintf(b, 16, L"%d", ms[i]);
    SetDlgItemTextW(g_ef_w, ID_EF_MS0 + i, b);
  }
}

static LRESULT CALLBACK ef_proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
  case WM_COMMAND: {
    const int id = LOWORD(w);
    if (id == IDOK || id == IDCANCEL) { SetFocus(h); DestroyWindow(h); return 0; }
    if (id == ID_EF_READ) {          /* the box's values into the fields */
      FskCfg c;
      fsk_cfg(g_fsk, &c);
      if (c.baud100 < 0) return 0;
      const int ms[4] = { c.ptt_lead, c.ptt_tail, c.pa_lead, c.pa_tail };
      ef_fill(c.mark_high < 0 ? -1 : !c.mark_high, ms);
      return 0;
    }
    if (id == ID_EF_WRITE) {         /* the fields into the settings, then to the box */
      const int p = (int)SendDlgItemMessageW(h, ID_EF_POL, CB_GETCURSEL, 0, 0);
      S.fsk_pol = p <= 0 ? -1 : p - 1;
      for (int i = 0; i < 4; i++) {
        wchar_t b[16];
        GetDlgItemTextW(h, ID_EF_MS0 + i, b, 16);
        int v = b[0] ? _wtoi(b) : -1;
        if (v > 9999) v = 9999;
        S.fsk_ms[i] = v;
      }
      ef_fill(S.fsk_pol, S.fsk_ms);
      settings_save();
      fsk_sync_reset();
      fsk_sync();
      return 0;
    }
    return 0;
  }
  case WM_CTLCOLORSTATIC: {
    const int id = GetDlgCtrlID((HWND)l);
    HBRUSH b = dk_ctlcolor(msg, (HDC)w, (HWND)l);
    if (b && is_class((HWND)l, L"Edit")) return (LRESULT)b;
    SetBkMode((HDC)w, TRANSPARENT);
    if (id == ID_EF_NOTE) SetTextColor((HDC)w, th_on() ? DK_DIM : RGB(90, 90, 90));
    return (LRESULT)(b ? b : GetSysColorBrush(COLOR_BTNFACE));
  }
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORLISTBOX:
  case WM_CTLCOLORBTN: {
    HBRUSH b = dk_ctlcolor(msg, (HDC)w, (HWND)l);
    if (b) return (LRESULT)b;
    break;
  }
  case WM_DRAWITEM:
    if (dk_drawitem((const DRAWITEMSTRUCT *)l)) return TRUE;
    break;
  case WM_CLOSE:
    SetFocus(h);
    DestroyWindow(h);
    return 0;
  case WM_DESTROY:
    g_ef_w = NULL;
    return 0;
  }
  return DefWindowProcW(h, msg, w, l);
}

static HWND ef_ctl(const wchar_t *cls, const wchar_t *txt, DWORD style, int id, int x, int y, int w, int hh) {
  HWND c = CreateWindowExW(!wcscmp(cls, L"EDIT") ? WS_EX_CLIENTEDGE : 0, cls, txt, WS_CHILD | WS_VISIBLE | style,
                           x, y, w, hh, g_ef_w, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
  SendMessageW(c, WM_SETFONT, (WPARAM)g_font, TRUE);
  return c;
}

static void ef_show(void) {
  if (g_ef_w) { SetForegroundWindow(g_ef_w); return; }
  static int reg;
  if (!reg) {
    WNDCLASSEXW wc = { sizeof wc };
    wc.lpfnWndProc = ef_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"IonoTTYEasyFsk";
    wc.hIcon = app_icon(0);
    wc.hIconSm = app_icon(1);
    RegisterClassExW(&wc);
    reg = 1;
  }
  const int W = 470, M = 12, LX = 150;
  const DWORD st = WS_POPUP | WS_CAPTION | WS_SYSMENU, ex = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
  g_ef_w = CreateWindowExW(ex, L"IonoTTYEasyFsk", L"IonoTTY by OK2ZAW \x2014 EasyFSK", st, 0, 0, 100, 100,
                           g_set && IsWindowVisible(g_set) ? g_set : g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
  const DWORD BT = BS_PUSHBUTTON | WS_TABSTOP, ED = ES_NUMBER | WS_TABSTOP;
  int y = M;
  ef_ctl(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, ID_EF_INFO, M, y, W - 2 * M, 18);
  y += 20;
  ef_ctl(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, ID_EF_NOW, M, y, W - 2 * M, 18);
  y += 30;
  ef_ctl(L"STATIC", L"FSK polarity:", SS_LEFT, 0, M, y + 3, LX - M, 18);
  HWND pc = ef_ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, ID_EF_POL, LX, y, 220, 200);
  SendMessageW(pc, CB_ADDSTRING, 0, (LPARAM)L"Leave as the box has it");
  SendMessageW(pc, CB_ADDSTRING, 0, (LPARAM)L"Mark = HIGH (+V on FSK out)");
  SendMessageW(pc, CB_ADDSTRING, 0, (LPARAM)L"Mark = LOW (0 V on FSK out)");
  y += 32;
  ef_ctl(L"STATIC", L"PTT lead / tail, ms:", SS_LEFT, 0, M, y + 3, LX - M, 18);
  ef_ctl(L"EDIT", L"", ED, ID_EF_MS0, LX, y, 60, 22);
  ef_ctl(L"EDIT", L"", ED, ID_EF_MS0 + 1, LX + 70, y, 60, 22);
  ef_ctl(L"STATIC", L"before the 1st bit / after the last", SS_LEFT, ID_EF_NOTE, LX + 138, y + 3, W - LX - 138 - M, 18);
  y += 30;
  ef_ctl(L"STATIC", L"PA lead / tail, ms:", SS_LEFT, 0, M, y + 3, LX - M, 18);
  ef_ctl(L"EDIT", L"", ED, ID_EF_MS0 + 2, LX, y, 60, 22);
  ef_ctl(L"EDIT", L"", ED, ID_EF_MS0 + 3, LX + 70, y, 60, 22);
  ef_ctl(L"STATIC", L"before PTT / after PTT", SS_LEFT, ID_EF_NOTE, LX + 138, y + 3, W - LX - 138 - M, 18);
  y += 34;
  ef_ctl(L"STATIC",
         L"Speed follows the RTTY speed (45.45, 50 or 75 Bd). An empty field leaves the box's own value. "
         L"The box keeps the values in its memory; IonoTTY sets them again whenever a box with other "
         L"values connects. PTT / PA times need firmware 2.2.0 or newer.",
         SS_LEFT, ID_EF_NOTE, M, y, W - 2 * M, 64);
  y += 70;
  ef_ctl(L"BUTTON", L"Read from box", BT, ID_EF_READ, M, y, 110, 26);
  ef_ctl(L"BUTTON", L"Write to box", BT, ID_EF_WRITE, M + 118, y, 110, 26);
  HWND ok = ef_ctl(L"BUTTON", L"Close", BT | BS_DEFPUSHBUTTON, IDOK, W - M - 86, y, 86, 26);
  y += 26 + M;
  ef_fill(S.fsk_pol, S.fsk_ms);
  RECT r = { 0, 0, W, y };
  AdjustWindowRectEx(&r, st, FALSE, ex);
  RECT m;
  GetWindowRect(g_set && IsWindowVisible(g_set) ? g_set : g_hwnd, &m);
  int x = m.left + 40, yy = m.top + 40;
  if (x < 0) x = 0;
  if (yy < 0) yy = 0;
  SetWindowPos(g_ef_w, NULL, x, yy, r.right - r.left, r.bottom - r.top, SWP_NOZORDER);
  ef_win_refresh();
  if (th_on()) dk_window(g_ef_w);
  ShowWindow(g_ef_w, SW_SHOW);
  SetFocus(ok);
}

/* ---- WinKeyer 3.1 RTTY (tx_out 4) --------------------------------------------
 * The keyer keeps nothing of RTTY between host sessions: RTTY mode, speed and
 * PTT times go to it after each Admin Open, and again in RX whenever they
 * change here. */
static unsigned char g_wk_sent[7];
static int g_wk_sent_ok;
static void wk_params(WkParams *p) {
  p->baud100 = (int)(S.baud * 100 + 0.5);
  p->diddle = S.wk_diddle;
  p->stop15 = S.wk_stop15;
  p->reverse = S.wk_rev;
  p->fskmap = S.wk_fskmap;
  p->usos = S.wk_usos;
  p->lead_ms = S.tx_lead_ms;
  p->tail_ms = S.tx_tail_ms;
}
static void wk_sync_reset(void) { g_wk_sent_ok = 0; }
static void wk_sync(void) {
  if (S.tx_out != 4 || !wk_ready(g_wk) || g_txs != TXS_RX) return;
  WkParams p;
  wk_params(&p);
  unsigned char b[7];
  wk_rtty_bytes(&p, b);
  b[4] = 0x04; b[5] = (unsigned char)(p.lead_ms / 10); b[6] = (unsigned char)(p.tail_ms / 10);
  if (g_wk_sent_ok && !memcmp(b, g_wk_sent, 7)) return;
  wk_rtty(g_wk, &p);
  memcpy(g_wk_sent, b, 7);
  g_wk_sent_ok = 1;
  tci_log("WinKeyer: RTTY 00 13 %02X %02X, PTT lead %d tail %d ms", b[2], b[3], p.lead_ms, p.tail_ms);
}

#define ID_WK_INFO   1300
#define ID_WK_DID    1301
#define ID_WK_STOP   1302
#define ID_WK_REV    1303
#define ID_WK_MAP    1304
#define ID_WK_USOS   1305
#define ID_WK_NOTE   1306
#define ID_WK_LEAD   1307
#define ID_WK_TAIL   1308

static void wk_win_refresh(void) {
  if (!g_wk_w) return;
  wchar_t a[200];
  if (S.tx_out != 4) swprintf(a, 200, L"Not in use: Settings \x2192 Transmit via \x2192 WinKeyer 3.1 (FSK).");
  else if (!g_wk) swprintf(a, 200, L"COM%d: cannot open the port.", S.fsk_com);
  else if (!wk_version(g_wk)) swprintf(a, 200, L"COM%d: waiting for the keyer\x2026", S.fsk_com);
  else if (!wk_ready(g_wk)) swprintf(a, 200, L"COM%d: WinKeyer version %d \x2014 RTTY needs 3.1 or newer.", S.fsk_com, wk_version(g_wk));
  else swprintf(a, 200, L"COM%d: WinKeyer %d.%d rev %d, RTTY on.", S.fsk_com,
                wk_version(g_wk) / 10, wk_version(g_wk) % 10, wk_minor(g_wk));
  SetDlgItemTextW(g_wk_w, ID_WK_INFO, a);
}

/* PTT lead / tail typed in the Settings or the WinKeyer window: the same
 * values (tx_lead_ms, tx_tail_ms), shown in both */
static void leadtail_set(int tail, const wchar_t *txt) {
  int v = _wtoi(txt);
  if (v < TX_LEADTAIL_MIN) v = TX_LEADTAIL_MIN;   /* PTT lead / tail: 30 ms at least */
  if (v > 3000) v = 3000;
  if (tail) S.tx_tail_ms = v; else S.tx_lead_ms = v;
  wchar_t b[32];
  swprintf(b, 32, L"%d", v);                      /* a clamped value shows */
  if (h_lead && h_tail) SetWindowTextW(tail ? h_tail : h_lead, b);
  if (g_wk_w) SetDlgItemTextW(g_wk_w, tail ? ID_WK_TAIL : ID_WK_LEAD, b);
}

static void wk_win_read(HWND h) {
  S.wk_diddle = (int)SendDlgItemMessageW(h, ID_WK_DID, CB_GETCURSEL, 0, 0);
  S.wk_stop15 = SendDlgItemMessageW(h, ID_WK_STOP, CB_GETCURSEL, 0, 0) == 0;
  S.wk_rev = IsDlgButtonChecked(h, ID_WK_REV) == BST_CHECKED;
  S.wk_fskmap = IsDlgButtonChecked(h, ID_WK_MAP) == BST_CHECKED;
  S.wk_usos = IsDlgButtonChecked(h, ID_WK_USOS) == BST_CHECKED;
  settings_save();
  wk_sync();
}

static LRESULT CALLBACK wk_proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
  case WM_COMMAND: {
    const int id = LOWORD(w), code = HIWORD(w);
    if (id == IDOK || id == IDCANCEL) {
      wchar_t b[32];                 /* PTT lead / tail typed, then Enter or Esc */
      GetDlgItemTextW(h, ID_WK_LEAD, b, 32);
      leadtail_set(0, b);
      GetDlgItemTextW(h, ID_WK_TAIL, b, 32);
      leadtail_set(1, b);
      settings_save();
      wk_sync();
      SetFocus(h);
      DestroyWindow(h);
      return 0;
    }
    if ((id == ID_WK_DID || id == ID_WK_STOP) && code == CBN_SELCHANGE) wk_win_read(h);
    if (id >= ID_WK_REV && id <= ID_WK_USOS && code == BN_CLICKED) wk_win_read(h);
    if ((id == ID_WK_LEAD || id == ID_WK_TAIL) && code == EN_KILLFOCUS) {
      wchar_t b[32];
      GetDlgItemTextW(h, id, b, 32);
      leadtail_set(id == ID_WK_TAIL, b);
      settings_save();
      wk_sync();
    }
    return 0;
  }
  case WM_CTLCOLORSTATIC: {
    const int id = GetDlgCtrlID((HWND)l);
    HBRUSH b = dk_ctlcolor(msg, (HDC)w, (HWND)l);
    if (b && is_class((HWND)l, L"Edit")) return (LRESULT)b;
    SetBkMode((HDC)w, TRANSPARENT);
    if (id == ID_WK_NOTE) SetTextColor((HDC)w, th_on() ? DK_DIM : RGB(90, 90, 90));
    return (LRESULT)(b ? b : GetSysColorBrush(COLOR_BTNFACE));
  }
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORLISTBOX:
  case WM_CTLCOLORBTN: {
    HBRUSH b = dk_ctlcolor(msg, (HDC)w, (HWND)l);
    if (b) return (LRESULT)b;
    break;
  }
  case WM_DRAWITEM:
    if (dk_drawitem((const DRAWITEMSTRUCT *)l)) return TRUE;
    break;
  case WM_CLOSE:
    SetFocus(h);
    DestroyWindow(h);
    return 0;
  case WM_DESTROY:
    g_wk_w = NULL;
    return 0;
  }
  return DefWindowProcW(h, msg, w, l);
}

static HWND wk_ctl(const wchar_t *cls, const wchar_t *txt, DWORD style, int id, int x, int y, int w, int hh) {
  HWND c = CreateWindowExW(!wcscmp(cls, L"EDIT") ? WS_EX_CLIENTEDGE : 0, cls, txt, WS_CHILD | WS_VISIBLE | style,
                           x, y, w, hh, g_wk_w, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
  SendMessageW(c, WM_SETFONT, (WPARAM)g_font, TRUE);
  return c;
}

static void wk_show(void) {
  if (g_wk_w) { SetForegroundWindow(g_wk_w); return; }
  static int reg;
  if (!reg) {
    WNDCLASSEXW wc = { sizeof wc };
    wc.lpfnWndProc = wk_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"IonoTTYWinKeyer";
    wc.hIcon = app_icon(0);
    wc.hIconSm = app_icon(1);
    RegisterClassExW(&wc);
    reg = 1;
  }
  const int W = 470, M = 12, LX = 150;
  const DWORD st = WS_POPUP | WS_CAPTION | WS_SYSMENU, ex = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
  g_wk_w = CreateWindowExW(ex, L"IonoTTYWinKeyer", L"IonoTTY by OK2ZAW \x2014 WinKeyer", st, 0, 0, 100, 100,
                           g_set && IsWindowVisible(g_set) ? g_set : g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
  const DWORD CB = BS_AUTOCHECKBOX | WS_TABSTOP;
  int y = M;
  wk_ctl(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, ID_WK_INFO, M, y, W - 2 * M, 18);
  y += 30;
  wk_ctl(L"STATIC", L"Diddle (idle):", SS_LEFT, 0, M, y + 3, LX - M, 18);
  HWND dc = wk_ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, ID_WK_DID, LX, y, 220, 200);
  SendMessageW(dc, CB_ADDSTRING, 0, (LPARAM)L"None");
  SendMessageW(dc, CB_ADDSTRING, 0, (LPARAM)L"Blanks");
  SendMessageW(dc, CB_ADDSTRING, 0, (LPARAM)L"LTRS");
  SendMessageW(dc, CB_SETCURSEL, S.wk_diddle, 0);
  y += 32;
  wk_ctl(L"STATIC", L"Stop bits:", SS_LEFT, 0, M, y + 3, LX - M, 18);
  HWND sc = wk_ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, ID_WK_STOP, LX, y, 220, 200);
  SendMessageW(sc, CB_ADDSTRING, 0, (LPARAM)L"1.5");
  SendMessageW(sc, CB_ADDSTRING, 0, (LPARAM)L"2");
  SendMessageW(sc, CB_SETCURSEL, S.wk_stop15 ? 0 : 1, 0);
  y += 32;
  {
    wchar_t b[32];
    wk_ctl(L"STATIC", L"PTT lead / tail, ms:", SS_LEFT, 0, M, y + 3, LX - M, 18);
    swprintf(b, 32, L"%d", S.tx_lead_ms);
    wk_ctl(L"EDIT", b, ES_NUMBER | WS_TABSTOP, ID_WK_LEAD, LX, y, 60, 22);
    swprintf(b, 32, L"%d", S.tx_tail_ms);
    wk_ctl(L"EDIT", b, ES_NUMBER | WS_TABSTOP, ID_WK_TAIL, LX + 70, y, 60, 22);
    wk_ctl(L"STATIC", L"set in the keyer, 10 ms steps", SS_LEFT, ID_WK_NOTE, LX + 138, y + 3, W - LX - 138 - M, 18);
  }
  y += 34;
  HWND c1 = wk_ctl(L"BUTTON", L"Reverse (mark and space swapped)", CB, ID_WK_REV, M, y, W - 2 * M, 22);
  y += 26;
  HWND c2 = wk_ctl(L"BUTTON", L"FSKMAP: FSK on the PTT pin, PTT on KEY1", CB, ID_WK_MAP, M, y, W - 2 * M, 22);
  y += 26;
  HWND c3 = wk_ctl(L"BUTTON", L"USOS: FIGS again after a space (keep on)", CB, ID_WK_USOS, M, y, W - 2 * M, 22);
  SendMessageW(c1, BM_SETCHECK, S.wk_rev ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(c2, BM_SETCHECK, S.wk_fskmap ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(c3, BM_SETCHECK, S.wk_usos ? BST_CHECKED : BST_UNCHECKED, 0);
  y += 32;
  wk_ctl(L"STATIC",
         L"Speed follows the RTTY speed (45.45, 50, 75 or 100 Bd). PTT lead / tail go to the keyer "
         L"(at most 2500 ms) and are the same as in Settings. The keyer adds FIGS / LTRS itself, sends a "
         L"new line as CR CR LF LTRS and needs firmware 3.1 or newer. If the radio keys mark and space "
         L"the wrong way round, try Reverse; if PTT and FSK are swapped in the cable, try FSKMAP.\n"
         L"USOS is for sending and UOS (main window) for receiving: both can be on. With USOS off, "
         L"stations using UOS read \u201c599 001\u201d as \u201c599 PPQ\u201d.",
         SS_LEFT, ID_WK_NOTE, M, y, W - 2 * M, 112);
  y += 118;
  HWND ok = wk_ctl(L"BUTTON", L"Close", BS_PUSHBUTTON | WS_TABSTOP | BS_DEFPUSHBUTTON, IDOK, W - M - 86, y, 86, 26);
  y += 26 + M;
  RECT r = { 0, 0, W, y };
  AdjustWindowRectEx(&r, st, FALSE, ex);
  RECT m;
  GetWindowRect(g_set && IsWindowVisible(g_set) ? g_set : g_hwnd, &m);
  int x = m.left + 40, yy = m.top + 40;
  if (x < 0) x = 0;
  if (yy < 0) yy = 0;
  SetWindowPos(g_wk_w, NULL, x, yy, r.right - r.left, r.bottom - r.top, SWP_NOZORDER);
  wk_win_refresh();
  if (th_on()) dk_window(g_wk_w);
  ShowWindow(g_wk_w, SW_SHOW);
  SetFocus(ok);
}

/* ---- Sound card AFSK window: output, level, Tune, PTT ------------------------- */
#define ID_AF_INFO   1200
#define ID_AF_DEV    1201
#define ID_AF_CHAN   1202
#define ID_AF_LEVEL  1203
#define ID_AF_LVTXT  1204
#define ID_AF_TUNE   1205
#define ID_AF_PTT    1206
#define ID_AF_COM    1207
#define ID_AF_NOTE   1208
#define ID_AF_TONES  1209
#define ID_AF_VAC    1210

static void af_fill_devices(void) {
  HWND c = GetDlgItem(g_af_w, ID_AF_DEV);
  SendMessageW(c, CB_RESETCONTENT, 0, 0);
  SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"(default output)");
  int sel = 0;
  ma_device_info *infos = NULL;
  ma_uint32 count = 0;
  if (g_ctx_ok && ma_context_get_devices(&g_ctx, &infos, &count, NULL, NULL) == MA_SUCCESS) {
    for (ma_uint32 i = 0; i < count; i++) {
      wchar_t w[256];
      utf8_to_w(infos[i].name, w, 256);
      const int idx = (int)SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)w);
      if (!wcscmp(w, S.out_device)) sel = idx;
    }
  }
  SendMessageW(c, CB_SETCURSEL, sel, 0);
}

static void af_win_refresh(void) {
  if (!g_af_w) return;
  wchar_t a[200], t[120];
  if (S.tx_out != 3) swprintf(a, 200, L"Not in use: Settings \x2192 Transmit via \x2192 Sound card (AFSK).");
  else if (!g_odev_ok) swprintf(a, 200, L"The output cannot be opened.");
  else swprintf(a, 200, L"Output open: %u Hz, about %d ms of audio in the buffers.",
                (unsigned)g_odev.playback.internalSampleRate, out_drain_ms());
  SetDlgItemTextW(g_af_w, ID_AF_INFO, a);
  const double mk = S.rev ? S.space : S.mark, sp = S.rev ? S.mark : S.space;
  swprintf(t, 120, L"Tones now: mark %.0f Hz, space %.0f Hz%ls (radio in LSB / DIGL; USB: Rev)",
           mk, sp, S.rev ? L" \x00b7 Rev" : L"");
  SetDlgItemTextW(g_af_w, ID_AF_TONES, t);
  swprintf(t, 120, L"%d dB", S.out_level_db);
  SetDlgItemTextW(g_af_w, ID_AF_LVTXT, t);
  SetDlgItemTextW(g_af_w, ID_AF_TUNE, g_tune ? L"Stop tune" : L"Tune");
  EnableWindow(GetDlgItem(g_af_w, ID_AF_TUNE), S.tx_out == 3 && g_odev_ok && (g_tune || g_txs == TXS_RX));
  EnableWindow(GetDlgItem(g_af_w, ID_AF_COM), S.afsk_ptt >= PTT_RTS && S.afsk_ptt <= PTT_RTSDTR);
}

static LRESULT CALLBACK af_proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
  case WM_COMMAND: {
    const int id = LOWORD(w), code = HIWORD(w);
    if (id == IDOK || id == IDCANCEL) { SetFocus(h); DestroyWindow(h); return 0; }
    if (id == ID_AF_TUNE) { if (g_tune) tune_stop(0); else tune_start(); return 0; }
    if (id == ID_AF_VAC && code == BN_CLICKED) {
      S.out_vac = SendDlgItemMessageW(h, ID_AF_VAC, BM_GETCHECK, 0, 0) == BST_CHECKED;
      settings_save();
      af_win_refresh();
      return 0;
    }
    if (code != CBN_SELCHANGE) return 0;
    if (id == ID_AF_CHAN) {
      S.out_chan = (int)SendDlgItemMessageW(h, ID_AF_CHAN, CB_GETCURSEL, 0, 0);
      if (S.out_chan < 0 || S.out_chan > 2) S.out_chan = 0;
    } else if (id == ID_AF_DEV || id == ID_AF_PTT || id == ID_AF_COM) {
      tune_cancel();
      tx_abort_now();
      if (id == ID_AF_DEV) {
        const int sel = (int)SendDlgItemMessageW(h, ID_AF_DEV, CB_GETCURSEL, 0, 0);
        if (sel <= 0) S.out_device[0] = 0;
        else SendDlgItemMessageW(h, ID_AF_DEV, CB_GETLBTEXT, sel, (LPARAM)S.out_device);
      } else if (id == ID_AF_PTT) {
        S.afsk_ptt = (int)SendDlgItemMessageW(h, ID_AF_PTT, CB_GETCURSEL, 0, 0);
        if (S.afsk_ptt < 0 || S.afsk_ptt >= PTT_N) S.afsk_ptt = PTT_NONE;
      } else {
        S.ptt_com = (int)SendDlgItemMessageW(h, ID_AF_COM, CB_GETCURSEL, 0, 0) + 1;
      }
      ptt_set(0);
      set_tx(0);
      backends_open();
      ui_sync();
    }
    settings_save();
    af_win_refresh();
    return 0;
  }
  case WM_HSCROLL:
    if ((HWND)l == GetDlgItem(h, ID_AF_LEVEL)) {
      S.out_level_db = (int)SendMessageW((HWND)l, TBM_GETPOS, 0, 0) - 40;
      if (LOWORD(w) == TB_ENDTRACK) settings_save();
      af_win_refresh();
    }
    return 0;
  case WM_CTLCOLORSTATIC: {
    const int id = GetDlgCtrlID((HWND)l);
    HBRUSH b = dk_ctlcolor(msg, (HDC)w, (HWND)l);
    if (b && is_class((HWND)l, L"Edit")) return (LRESULT)b;
    SetBkMode((HDC)w, TRANSPARENT);
    if (id == ID_AF_NOTE) SetTextColor((HDC)w, th_on() ? DK_DIM : RGB(90, 90, 90));
    return (LRESULT)(b ? b : GetSysColorBrush(COLOR_BTNFACE));
  }
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORLISTBOX:
  case WM_CTLCOLORBTN: {
    HBRUSH b = dk_ctlcolor(msg, (HDC)w, (HWND)l);
    if (b) return (LRESULT)b;
    break;
  }
  case WM_DRAWITEM:
    if (dk_drawitem((const DRAWITEMSTRUCT *)l)) return TRUE;
    break;
  case WM_CLOSE:
    SetFocus(h);
    DestroyWindow(h);
    return 0;
  case WM_DESTROY:
    g_af_w = NULL;
    settings_save();
    return 0;
  }
  return DefWindowProcW(h, msg, w, l);
}

static HWND af_ctl(const wchar_t *cls, const wchar_t *txt, DWORD style, int id, int x, int y, int w, int hh) {
  HWND c = CreateWindowExW(!wcscmp(cls, L"EDIT") ? WS_EX_CLIENTEDGE : 0, cls, txt, WS_CHILD | WS_VISIBLE | style,
                           x, y, w, hh, g_af_w, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
  SendMessageW(c, WM_SETFONT, (WPARAM)g_font, TRUE);
  return c;
}

static void af_show(void) {
  if (g_af_w) { SetForegroundWindow(g_af_w); return; }
  static int reg;
  if (!reg) {
    WNDCLASSEXW wc = { sizeof wc };
    wc.lpfnWndProc = af_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"IonoTTYAfsk";
    wc.hIcon = app_icon(0);
    wc.hIconSm = app_icon(1);
    RegisterClassExW(&wc);
    INITCOMMONCONTROLSEX ic = { sizeof ic, ICC_BAR_CLASSES };
    InitCommonControlsEx(&ic);
    reg = 1;
  }
  const int W = 500, M = 12, LX = 130;
  const DWORD st = WS_POPUP | WS_CAPTION | WS_SYSMENU, ex = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
  g_af_w = CreateWindowExW(ex, L"IonoTTYAfsk", L"IonoTTY by OK2ZAW \x2014 Sound card AFSK", st, 0, 0, 100, 100,
                           g_set && IsWindowVisible(g_set) ? g_set : g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
  const DWORD CB = CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP;
  int y = M;
  af_ctl(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, ID_AF_INFO, M, y, W - 2 * M, 18);
  y += 28;
  af_ctl(L"STATIC", L"Audio output:", SS_LEFT, 0, M, y + 3, LX - M, 18);
  af_ctl(L"COMBOBOX", L"", CB, ID_AF_DEV, LX, y, W - LX - M, 300);
  y += 32;
  af_ctl(L"STATIC", L"Channel:", SS_LEFT, 0, M, y + 3, LX - M, 18);
  HWND ch = af_ctl(L"COMBOBOX", L"", CB, ID_AF_CHAN, LX, y, 120, 200);
  SendMessageW(ch, CB_ADDSTRING, 0, (LPARAM)L"Left + Right");
  SendMessageW(ch, CB_ADDSTRING, 0, (LPARAM)L"Left only");
  SendMessageW(ch, CB_ADDSTRING, 0, (LPARAM)L"Right only");
  SendMessageW(ch, CB_SETCURSEL, S.out_chan, 0);
  HWND vc = af_ctl(L"BUTTON", L"Using VAC (PTT +300 ms)", BS_AUTOCHECKBOX | WS_TABSTOP, ID_AF_VAC, LX + 140, y, 200, 22);
  SendMessageW(vc, BM_SETCHECK, S.out_vac ? BST_CHECKED : BST_UNCHECKED, 0);
  y += 32;
  af_ctl(L"STATIC", L"Level:", SS_LEFT, 0, M, y + 5, LX - M, 18);
  HWND tb = af_ctl(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_AUTOTICKS | WS_TABSTOP, ID_AF_LEVEL, LX - 4, y, 210, 28);
  SendMessageW(tb, TBM_SETRANGE, TRUE, MAKELPARAM(0, 40));
  SendMessageW(tb, TBM_SETTICFREQ, 5, 0);
  SendMessageW(tb, TBM_SETPAGESIZE, 0, 3);
  SendMessageW(tb, TBM_SETPOS, TRUE, S.out_level_db + 40);
  af_ctl(L"STATIC", L"", SS_LEFT, ID_AF_LVTXT, LX + 212, y + 5, 50, 18);
  af_ctl(L"BUTTON", L"Tune", BS_PUSHBUTTON | WS_TABSTOP, ID_AF_TUNE, W - M - 90, y + 1, 90, 26);
  y += 34;
  af_ctl(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, ID_AF_TONES, M, y, W - 2 * M, 18);
  y += 30;
  af_ctl(L"STATIC", L"PTT:", SS_LEFT, 0, M, y + 3, LX - M, 18);
  HWND pc = af_ctl(L"COMBOBOX", L"", CB, ID_AF_PTT, LX, y, 250, 200);
  SendMessageW(pc, CB_ADDSTRING, 0, (LPARAM)L"None (VOX, or the logger keys PTT)");
  SendMessageW(pc, CB_ADDSTRING, 0, (LPARAM)L"COM port RTS");
  SendMessageW(pc, CB_ADDSTRING, 0, (LPARAM)L"COM port DTR");
  SendMessageW(pc, CB_ADDSTRING, 0, (LPARAM)L"COM port RTS + DTR");
  SendMessageW(pc, CB_ADDSTRING, 0, (LPARAM)L"EasyFSK / TinyFSK box (PTT + PA)");
  SendMessageW(pc, CB_SETCURSEL, S.afsk_ptt, 0);
  HWND cc = af_ctl(L"COMBOBOX", L"", CB, ID_AF_COM, LX + 260, y, 90, 300);
  for (int i = 1; i <= 32; i++) {
    wchar_t b[16];
    swprintf(b, 16, L"COM%d", i);
    SendMessageW(cc, CB_ADDSTRING, 0, (LPARAM)b);
  }
  SendMessageW(cc, CB_SETCURSEL, S.ptt_com - 1, 0);
  y += 34;
  af_ctl(L"STATIC",
         L"Silence with PTT on before / after the tones: Settings \x2192 PTT lead / tail. The EasyFSK box uses the port "
         L"in Settings and its own PTT / PA times (EasyFSK window); the tones wait for its leads. "
         L"Set the level with Tune so that the radio shows no ALC, and the power with the radio's power "
         L"control. Turn off Windows sound effects (enhancements) on this output. Using VAC: a virtual "
         L"cable holds audio the SDR reads only in TX; PTT stays on 300 ms longer, also after Stop / Esc.",
         SS_LEFT, ID_AF_NOTE, M, y, W - 2 * M, 80);
  y += 86;
  HWND ok = af_ctl(L"BUTTON", L"Close", BS_PUSHBUTTON | WS_TABSTOP | BS_DEFPUSHBUTTON, IDOK, W - M - 86, y, 86, 26);
  y += 26 + M;
  af_fill_devices();
  RECT r = { 0, 0, W, y };
  AdjustWindowRectEx(&r, st, FALSE, ex);
  RECT m;
  GetWindowRect(g_set && IsWindowVisible(g_set) ? g_set : g_hwnd, &m);
  int x = m.left + 40, yy = m.top + 40;
  if (x < 0) x = 0;
  if (yy < 0) yy = 0;
  SetWindowPos(g_af_w, NULL, x, yy, r.right - r.left, r.bottom - r.top, SWP_NOZORDER);
  af_win_refresh();
  if (th_on()) dk_window(g_af_w);
  ShowWindow(g_af_w, SW_SHOW);
  SetFocus(ok);
}

static void tx_send_text(void) {      /* the Send button */
  wchar_t w[512];
  GetWindowTextW(h_txtext, w, 512);
  if (S.tx_out == 0) { SetWindowTextW(h_txstat, L"choose TX first: TCI, EasyFSK, sound card, WinKeyer or microHAM"); g_txmsg[0] = 0; return; }
  tx_begin();
  tx_char('\r'); tx_char('\n');
  for (wchar_t *p = w; *p; p++) if (*p < 128) tx_char(*p);
  tx_char(' ');
  tx_end();
}

static int   g_hc_n;                  /* host chars since its last RXM_PTT */
static DWORD g_hc_first, g_hc_last;
static void handle_remote(WPARAM w, LPARAM l) {
  int di;
  switch (w) {
  case RXM_HANDLE:
    g_rem_timer = 0;
    g_app = (HWND)l;
    if (g_app != HWND_BROADCAST) {
      remote_init_stat();
      remote_stat();
      post_app(TXM_PTTEVENT, g_tx);
      post_app(TXM_FIGEVENT, g_fig);
    }
    break;
  case RXM_REQHANDLE:
    PostMessageW(g_app, MSG_MMTTY, TXM_HANDLE, (LPARAM)(DWORD_PTR)g_hwnd);
    break;
  case RXM_EXIT:
    shm_close();
    DestroyWindow(g_hwnd);
    break;
  case RXM_PTT: {
    /* TX timing log: what the host sent since its last PTT command */
    static DWORD last;
    const DWORD now = GetTickCount();
    if (g_hc_n) tci_log("host: %d znaku textu (1. za %u ms, posledni za %u ms po predchozim PTT)",
                        g_hc_n, (unsigned)(g_hc_first - last), (unsigned)(g_hc_last - last));
    tci_log("host: RXM_PTT %ld (%u ms od predchoziho PTT)", (long)l, last ? (unsigned)(now - last) : 0u);
    last = now; g_hc_n = 0;
  }
    if (S.tx_out == 0) {       /* receive only: pause, acknowledge */
      switch (l) {
      case 0: case 1: case 5:
        set_tx(0); post_app(TXM_PTTEVENT, 0); break;
      case 2: case 3:
        set_tx(1); post_app(TXM_PTTEVENT, 1); break;
      default: break;
      }
      break;
    }
    switch (l) {
    case 0: case 5: tx_abort(); break;       /* RX now, drop the text      */
    case 1: tx_end(); break;                 /* RX when the text is out    */
    case 2: case 3: tx_begin(); break;
    case 4: tx_clear(); break;
    default: break;
    }
    break;
  case RXM_CHAR:
    if (!g_hc_n++) g_hc_first = GetTickCount();
    g_hc_last = GetTickCount();
    if (S.tx_out != 0 && l != '#') tx_char((int)(l & 0xFF));   /* MMTTY skips '#' too */
    break;
  case RXM_WINPOS:
    SetWindowPos(g_hwnd, NULL, (int)(l & 0xFFFF), (int)(short)(l >> 16), 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    break;
  case RXM_WIDTH: {
    RECT rc;
    GetWindowRect(g_hwnd, &rc);
    int wd = (int)(l & 0xFFFF), ht = (int)((l >> 16) & 0xFFFF);
    if (wd <= 10) wd = rc.right - rc.left;
    if (ht <= 10) ht = rc.bottom - rc.top;
    SetWindowPos(g_hwnd, NULL, 0, 0, wd, ht, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    break;
  }
  case RXM_REQPARA:
    remote_init_stat();
    remote_stat();
    break;
  case RXM_SETBAUD:
    if (l > 10 && l <= 120000) { S.baud = l / 100.0; dsp_rebuild(); ui_sync(); }
    remote_stat();
    break;
  case RXM_SETMARK:
    if (l > 100 && l < 3000) { S.mark = (double)l; dsp_rebuild(); ui_sync(); }
    remote_stat();
    break;
  case RXM_SETSPACE:
    if (l > 100 && l < 3000) { S.space = (double)l; dsp_rebuild(); ui_sync(); }
    remote_stat();
    break;
  case RXM_SETSWITCH:
    S.switch_extra = (DWORD)l;
    S.afc = (l & SW_AFC) != 0;
    S.sq  = (l & SW_SQ) != 0;
    S.rev = (l & SW_REV) != 0;
    S.uos = (l & SW_UOS) != 0;
    dsp_rebuild();
    ui_sync();
    remote_stat();
    break;
  case RXM_SETHAM:
    do_ham();
    break;
  case RXM_SHOWSETUP:
    show_window(1);
    break;
  case RXM_SETVIEW:
    S.view = (DWORD)l;
    remote_stat();
    break;
  case RXM_SETSQLVL:
    S.sqlvl = l >= SQSCALE ? SQSCALE - 1 : l < 0 ? 0 : (int)l;
    break;
  case RXM_SHOW:
    if (l) { if (!g_showoff) show_window(1); }
    else show_window(0);
    break;
  case RXM_SETFIG:
    g_fig = l ? 1 : 0;
    EnterCriticalSection(&g_lock);
    for (int i = 0; i < NDEC; i++) if (g_dec[i]) rtty_set_fig(g_dec[i], g_fig);
    LeaveCriticalSection(&g_lock);
    post_app(TXM_FIGEVENT, g_fig);
    break;
  case RXM_SETRESO:
    di = (int)(l & 0xFFFF);
    if (di > 0 && di < 500) S.reso = (S.reso & 0xFFFF0000u) | (DWORD)di;
    di = (int)((l >> 16) & 0xFFFF);
    if (di > 0 && di <= 512) S.reso = (S.reso & 0xFFFFu) | ((DWORD)di << 16);
    remote_stat();
    break;
  case RXM_SETLPF:
    di = (int)(l & 0xFFFF);
    if (di > 10 && di < 1000) S.lpf = (S.lpf & 0xFFFF0000u) | (DWORD)di;
    di = (int)((l >> 16) & 0xFFFF);
    if (di > 10 && di <= 1000) S.lpf = (S.lpf & 0xFFFFu) | ((DWORD)di << 16);
    remote_stat();
    break;
  case RXM_UPDATECOM:
    if (g_pmap && g_pmap->title[0]) SetWindowTextA(g_hwnd, g_pmap->title);
    break;
  case RXM_SUSPEND:
    if (l) { audio_stop(); if (!g_showoff) show_window(0); }
    else { audio_start(); if (!g_showoff) show_window(1); }
    break;
  case RXM_NOTCH:
    S.notch = (DWORD)(l & 0xFFFF);
    remote_stat();
    break;
  case RXM_SETDEFFREQ:
    S.def_mark = (int)(l & 0xFFFF);
    S.def_shift = (int)((l >> 16) & 0xFFFF);
    remote_stat();
    break;
  case RXM_SETLENGTH:
    if (l >= 5 && l <= 8) S.bits = (int)l;
    break;
  case RXM_ENBSHARED:
    g_disshared = l ? 0 : 1;
    break;
  case RXM_SOUNDSOURCE:
    /* the host knows L+R / left / right only: it leaves Stereo RX and the SDR's antenna alone */
    if (S.rx_in != 2 && S.source != 3 && (l & 3) != S.source) { S.source = (int)(l & 3) % 3; ui_sync(); }
    break;
  default:                     /* SETTXDELAY, PROFILE, TIMER, ENBFOCUS, PTTFSK */
    break;
  }
}

/* ---- timer --------------------------------------------------------------------- */

/* "A+C"/"B+C" to the logger (0.6.1): C's characters wait here and go
 * as a line of their own — at a line end in C's text, after C has been
 * quiet 1.2 s, or 60 characters (whole words) — and only when the live
 * window is between words (its last character a space or line end, or
 * nothing from it for 1 s), so no word of either is cut. */
static char  g_mix_buf[512];
static int   g_mix_n;
static DWORD g_mix_c_t, g_mix_live_t;
static char  g_mix_last = '\n';
static void mix_c_add(const RttyChar *c, int n) {
  for (int i = 0; i < n; i++) {
    if (g_mix_n >= (int)sizeof g_mix_buf - 1) break;
    g_mix_buf[g_mix_n++] = c[i].c;
    g_mix_c_t = GetTickCount();
  }
}
/* 0.8.2: C goes out word by word, not a line (or 60 characters) at a time.
 * While the live decoder is quiet (> 1 s), C's text simply flows on; while
 * both decode, C's finished words go in between the live words on a line
 * of their own. */
static int g_mix_src;                /* 1: the last text out was C's */
static void mix_c_flush(void) {
  if (S.to_app < 3) { g_mix_n = 0; return; }
  if (!g_mix_n) return;
  const DWORD now = GetTickCount();
  const int live_quiet = now - g_mix_live_t > 1000;
  const int between = g_mix_last == ' ' || g_mix_last == '\r' || g_mix_last == '\n' || live_quiet;
  if (!between) return;
  if (live_quiet) {                  /* C alone: straight through */
    for (int i = 0; i < g_mix_n; i++) {
      const char c = g_mix_buf[i];
      if (c == '\n' && g_mix_last == '\r') { g_mix_last = c; continue; }
      if (c == '\r' || c == '\n') { logger_char('\r'); logger_char('\n'); g_mix_last = '\n'; continue; }
      if (c == ' ' && (g_mix_last == ' ' || g_mix_last == '\n')) continue;
      if (!g_mix_src && g_mix_last != '\n' && g_mix_last != '\r') { logger_char('\r'); logger_char('\n'); }
      g_mix_src = 1;
      logger_char((unsigned char)c);
      g_mix_last = c;
    }
    g_mix_n = 0;
    return;
  }
  /* both decode: C's finished words (up to its last space or line end) */
  int send = 0;
  for (int i = g_mix_n - 1; i >= 0; i--)
    if (g_mix_buf[i] == '\n' || g_mix_buf[i] == '\r' || g_mix_buf[i] == ' ') { send = i + 1; break; }
  if (!send && now - g_mix_c_t >= 1200) send = g_mix_n;
  if (!send) return;
  char line[520];
  int ln = 0;
  for (int i = 0; i < send; i++) {
    char c = g_mix_buf[i];
    if (c == '\r' || c == '\n') c = ' ';
    if (c == ' ' && (ln == 0 || line[ln - 1] == ' ')) continue;
    line[ln++] = c;
  }
  while (ln && line[ln - 1] == ' ') ln--;
  memmove(g_mix_buf, g_mix_buf + send, (size_t)(g_mix_n - send));
  g_mix_n -= send;
  if (!ln) return;
  if (g_mix_last != '\r' && g_mix_last != '\n') { logger_char('\r'); logger_char('\n'); }
  for (int i = 0; i < ln; i++) logger_char((unsigned char)line[i]);
  logger_char('\r');
  logger_char('\n');
  g_mix_last = '\n';
  g_mix_src = 0;
}

static int other_c(void) {                    /* C reads it, not A in its place */
#ifdef IONOTTY_DEEP
  return g_dc[1].d != NULL;
#else
  return 0;
#endif
}
/* The other VFO's name in its pane and in DXLog's window: a line of its own
 * where the text changes to another VFO, so an older call above it still tells
 * whose it is; the frequency goes on top. */
static void other_tick(void) {
  static int was = -1;
  static DWORD t_said;
  static char said[48];
  if (!(S.sdr_both && S.rx_in == 2)) { was = -1; said[0] = 0; return; }
  const int v = !S.sdr_vfo;
  char d[48];
  wchar_t lab[96];
  SdrStats q;
  memset(&q, 0, sizeof q);
  if (g_sdr) sdr_stats(g_sdr, &q);
  if (v != was) {
    const COLORREF c = RGB(20, 80, 220);
    if (GetWindowTextLengthW(h_rx[PV])) rx_put(PV, L'\r', c);
    for (const char *p = v ? "[VFO B]\r" : "[VFO A]\r"; *p; p++) rx_put(PV, (wchar_t)*p, c);
    rx_flush(PV);
    was = v;
  }
  snprintf(d, sizeof d, "%c %.2f %s", 'A' + v, sdr_shown(v) / 1000.0, g_sdr_lsb[v] ? "LSB" : "USB");
  const DWORD now = GetTickCount();
  if (g_dxp[PV] && q.shared != 1 && (strcmp(d, said) || now - t_said > 2000)) {   /* again and again: the window may open later */
    dxl_cmd(g_dxp[PV], "VFO", d);
    strcpy(said, d);
    t_said = now;
  }
  if (q.shared == 1) swprintf(lab, 96, L"VFO %c: only in the IonoTTY that has the SDR", 'A' + v);
  else swprintf(lab, 96, L"%ls: VFO %hs%ls", other_c() ? L"C" : L"A", d, S.sdr_stereo[v] ? L" (Stereo RX)" : S.sdr_ant == 2 ? L" (ANT 2)" : L" (ANT 1)");
  wchar_t old[96];
  GetWindowTextW(h_lab[PV], old, 96);
  if (wcscmp(old, lab)) SetWindowTextW(h_lab[PV], lab);
}
static void sdr_both_set(int on) {
  S.sdr_both = on;
  EnterCriticalSection(&g_lock);
  chan_rebuild_locked(0);
  LeaveCriticalSection(&g_lock);
  dxp_open(PV);
  ui_sync();
  sdr_bar_values();
  layout();
  settings_save();
}

/* The new frames of g_vi[k] for the main thread (g_lock held): the full one to
 * bins, for disp_smooth; 1 = a zoom frame, smoothed here into zd (±1 bin, then
 * time; from anew when the band changes). */
static int vis_take(int k, float *bins, int *have) {
  VisIn *const i = &g_vi[k];
  SpecView *const v = &g_sv[k];
  if (i->bins_new) { memcpy(bins, i->bins, sizeof i->bins); i->bins_new = 0; *have = 1; }
  if (!i->zoom) { v->zd_n = 0; return 0; }
  if (!i->zb_new) return 0;
  const int same = v->zd_n == i->zb_n && v->zd_f0 == i->zb_f0 && v->zd_df == i->zb_df;
  for (int j = 0; j < i->zb_n; j++) {
    const float l = i->zb[j > 0 ? j - 1 : 0], r = i->zb[j < i->zb_n - 1 ? j + 1 : j];
    const float x = 0.25f * l + 0.5f * i->zb[j] + 0.25f * r;
    v->zd[j] = same ? v->zd[j] + 0.6f * (x - v->zd[j]) : x;
  }
  v->zd_n = i->zb_n; v->zd_f0 = i->zb_f0; v->zd_df = i->zb_df;
  i->zb_new = 0;
  return 1;
}
static void disp_smooth(SpecView *v, const float *bins) {   /* ±1 bin, then time */
  for (int i = 0; i < SPEC_N / 2; i++) {
    const float l = bins[i > 0 ? i - 1 : 0], r = bins[i < SPEC_N / 2 - 1 ? i + 1 : i];
    const float x = 0.25f * l + 0.5f * bins[i] + 0.25f * r;
    v->disp[i] = v->primed ? v->disp[i] + 0.6f * (x - v->disp[i]) : x;
  }
  v->primed = 1;
}

static void on_tick(void) {
  /* handshake: re-announce until the host answers, give up after the timeout */
  if (g_remote && g_rem_timer) {
    g_rem_timer--;
    if (!g_rem_timer) { DestroyWindow(g_hwnd); return; }
    if (!(g_rem_timer % 5)) {
      shm_open();
      PostMessageW(g_app, MSG_MMTTY, TXM_THREAD, (LPARAM)GetCurrentThreadId());
      PostMessageW(g_app, MSG_MMTTY, TXM_HANDLE, (LPARAM)(DWORD_PTR)g_hwnd);
    }
  }
  /* the host died: nobody will send RXM_EXIT */
  if (g_remote && g_app != HWND_BROADCAST && !IsWindow(g_app)) { DestroyWindow(g_hwnd); return; }
  if (g_remote && !g_pmap) shm_open();
  if (g_pmap) {
    if (S.tx_out == 1) { EnterCriticalSection(&g_txlock); tx_bufcount(); LeaveCriticalSection(&g_txlock); }
    else if (fsk_serial()) fsk_bufcount();
    else g_pmap->txBuffCount = g_tx_pending;
  }
  fsk_sync();
  wk_sync();
  {
    static int k;
    if (++k % 5 == 0) tcilog_refresh();
  }
  tx_status();
  other_tick();

  fskmon_tick();
  static RttyChar text[NPANE][4096];
  int n[NPANE] = { 0 };
  float bins[SPEC_N / 2];
  int have_bins = 0;
  EnterCriticalSection(&g_lock);
  for (int k = 0; k < NPANE; k++)
    while (g_rtail[k] != g_rhead[k] && n[k] < 4096) {
      text[k][n[k]++] = g_ring[k][g_rtail[k]];
      g_rtail[k] = (g_rtail[k] + 1) % RING_N;
    }
  int have_z = vis_take(0, bins, &have_bins), have_o = 0;
  static float bins_o[SPEC_N / 2];
  const int have_zo = vis_take(1, bins_o, &have_o);
  g_xyd_gref = g_xy_gref;
  {
    static unsigned last;
    const unsigned d = g_xycnt - last;
    last = g_xycnt;
    g_xyd_new = d > XY_N ? XY_N : d;
  }
  for (int i = 0; i < XY_N; i++) {              /* oldest first */
    const unsigned j = (g_xyhead + i) % XY_N;
    g_xyd[i][0] = g_xy[j][0]; g_xyd[i][1] = g_xy[j][1]; g_xyd[i][2] = g_xy[j][2];
  }
  if (g_dec[0]) rtty_status(g_dec[0], &g_st);
  LeaveCriticalSection(&g_lock);

  g_level = sig_level(&g_st);
  {                                   /* decoder C's label tells why it is idle */
    static int shown = -1;
    if (shown != g_deep_state) {
      shown = g_deep_state;
      SetWindowTextW(h_lab[2], g_deep_state == 2 ? L"C: DeepRTTY reads 45.45 Bd / 170 Hz only"
                             : g_deep_state == 3 ? L"C: DeepRTTY not available (network)"
                             : S.deep_mode ? L"C: DeepRTTY (neural, ~4 s late)"
                             : L"C: DeepRTTY (neural, ~1 s late)");
    }
  }
  /* to the logger: one window live (A, B or C), or with "A+C"/"B+C" the
   * live one plus C's copy on lines of its own, put in between the live
   * text's words (mix_c) */
  int live = S.to_app <= 2 ? S.to_app : S.to_app - 3;
  /* 0.9.0: "Logger: C" while C can't run (off, not 45.45/170, no network):
   * A goes to the logger instead */
  if (live == 2 && g_deep_state != 1) live = 0;
  for (int k = 0; k < NPANE; k++) {
    /* MMTTY's SQ; not on C, whose text is seconds behind the level */
    if (k < NDEC && n[k] && S.sq && g_level < S.sqlvl) n[k] = 0;
    const int to_app = k == live;
    if (S.to_app >= 3 && k == 2) mix_c_add(text[k], n[k]);
    for (int i = 0; i < n[k]; i++) {
      if (k == 2) {
        /* after a TX: what C heard before it, then what it hears now, on a
         * new line (pane C has them on both sides of the TX text) */
        static int before, last;
        if (before && !text[k][i].before && last != '\r' && last != '\n') {
          late_rx(&g_late_c, g_dxp[2], '\r');
          if (to_app) { logger_char('\r'); logger_char('\n'); g_mix_last = '\n'; }
        }
        before = text[k][i].before;
        last = text[k][i].c;
        rx_before(2, before);
      }
      char sg[32], why;
      if (g_words[k] && words_feed(g_words[k], &text[k][i], sg, sizeof sg, &why) && S.scp_on) {
        rx_suggest(k, sg);
        if (S.sugg_to_app && to_app) {
          char b[40];
          snprintf(b, sizeof b, " (%s)", sg);
          for (char *q = b; *q; q++) logger_char((unsigned char)*q);
        }
      }
      rx_char(k, &text[k][i]);
      if (k == 2) late_rx(&g_late_c, g_dxp[k], text[k][i].c);
      else dxl_char(g_dxp[k], text[k][i].c);   /* the decoder's own output */
      if (to_app) {
        /* back from C flowing alone: the live text on a new line */
        if (S.to_app >= 3 && g_mix_src && g_mix_last != '\r' && g_mix_last != '\n') { logger_char('\r'); logger_char('\n'); }
        g_mix_src = 0;
        logger_char((unsigned char)text[k][i].c);
        g_mix_last = text[k][i].c;
        g_mix_live_t = GetTickCount();
      }
    }
    rx_flush(k);
  }
  mix_c_flush();
  if (g_st.fig != g_fig) { g_fig = g_st.fig; post_app(TXM_FIGEVENT, g_fig); }
  post_app(TXM_LEVEL, ((LPARAM)S.sqlvl << 16) + g_level);
  if (have_bins) {
    disp_smooth(&g_sv[0], bins);
    shm_fft(bins);
  }
  /* the view's frames: the zoom FFT when it runs, else the full one */
  if (S.span && g_sv[0].zd_n > 2 ? have_z : have_bins) {
    spec_tx_scale();
    if (!g_txmon) spec_floor_update(&g_sv[0]);  /* the TX signal has no noise: keep RX's floor and scale */
    wf_push();
    dxw_push(0);
    if (IsWindowVisible(g_hwnd)) InvalidateRect(g_hwnd, &g_spec_rc, FALSE);
  }
  if (have_o) disp_smooth(&g_sv[1], bins_o);
  if (S.span && g_sv[1].zd_n > 2 ? have_zo : have_o) {
    spec_floor_update(&g_sv[1]);
    dxw_push(1);
  }
  xy_accumulate();
  if (IsWindowVisible(g_hwnd)) InvalidateRect(g_hwnd, &g_xy_rc, FALSE);
  if (IsWindowVisible(g_hwnd)) {
    InvalidateRect(g_hwnd, &g_level_rc, FALSE);
    update_status();
  }
}

/* ---- window ------------------------------------------------------------------------ */

static LRESULT CALLBACK wndproc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
  case WM_CREATE:
    g_hwnd = h;
    ui_create();
    scp_reload();
    SetTimer(h, ID_TIMER, TICK_MS, NULL);
    sdrctl_start(h, WM_SDRCTL);
    PostMessageW(h, WM_APP + 2, 0, 0);     /* 0.10.0: offer database updates */
    return 0;
  case WM_SIZE:
    layout();
    return 0;
  case WM_GETMINMAXINFO:
    ((MINMAXINFO *)l)->ptMinTrackSize.x = 300;    /* 0.7.0: compact */
    ((MINMAXINFO *)l)->ptMinTrackSize.y = 200;
    return 0;
  case WM_TIMER:
    if (w == ID_T_DRAIN) { KillTimer(h, ID_T_DRAIN); tx_drained(); return 0; }
    if (w == ID_T_BOXEND) { KillTimer(h, ID_T_BOXEND); if (g_txs != TXS_RX) tx_finish(); return 0; }
    if (w == ID_T_TUNE) { tune_stop(0); return 0; }
    if (w == ID_T_TUNEOFF) { tune_off(); return 0; }
    if (w == ID_T_TCIEND) {
      KillTimer(h, ID_T_TCIEND);
      if (g_txs != TXS_RX && (!g_tci_tx || g_aborting)) { tci_trx_off(); tx_finish(); }
      return 0;
    }
    on_tick();
#ifdef IONOTTY_DIV
    div_win_refresh();
#endif
    sdr_win_refresh();
    if (S.rx_in == 2) sdr_bar_values();        /* DXLog gone quiet shows as "?" */
    return 0;
#ifdef IONOTTY_DIV
  case WM_RBUTTONUP: {
    /* STEREO RX: null the signal under the mouse */
    POINT p = { (short)LOWORD(l), (short)HIWORD(l) };
    if (!PtInRect(&g_spec_rc, p)) break;
    const double f = x2hz(p.x - g_spec_rc.left, g_spec_rc.right - g_spec_rc.left);
    HMENU pm = CreatePopupMenu();
    wchar_t b[96];
    swprintf(b, 96, L"Stereo RX: null the signal at %.0f Hz", f);
    AppendMenuW(pm, MF_STRING, ID_M_DIVNULL, b);
    AppendMenuW(pm, MF_STRING | (S.div_mode == 7 && S.source == 3 ? MF_CHECKED : 0), ID_M_DIVOTHER,
                L"Stereo RX: null the stronger station on the pair");
    AppendMenuW(pm, MF_STRING | (S.div_mode == 0 && S.source == 3 ? MF_CHECKED : 0), ID_M_DIVAUTO, L"Stereo RX: Auto");
    AppendMenuW(pm, MF_SEPARATOR, 0, NULL);
    AppendMenuW(pm, MF_STRING, ID_M_DIV, L"Stereo RX window\x2026");
    POINT sp = p;
    ClientToScreen(h, &sp);
    const int cmd = TrackPopupMenu(pm, TPM_RETURNCMD | TPM_RIGHTBUTTON, sp.x, sp.y, 0, h, NULL);
    DestroyMenu(pm);
    if (cmd == ID_M_DIVNULL || cmd == ID_M_DIVAUTO || cmd == ID_M_DIVOTHER) {
      if (cmd == ID_M_DIVNULL) { S.div_null_hz = floor(f + 0.5); S.div_mode = 2; }
      else S.div_mode = cmd == ID_M_DIVOTHER ? 7 : 0;
      S.source = 3;
      div_apply();
      ui_sync();
      div_win_values();
      settings_save();
    } else if (cmd == ID_M_DIV) div_show();
    return 0;
  }
#endif
  case WM_FSK:
    if (w == FSK_EV_ECHO) { if (g_txs != TXS_RX && fsk_text()) tx_echo((int)l); }   /* 3: PTT only, no text */
    else if (w == FSK_EV_RX) { if (g_txs != TXS_RX && !fsk_rx_stale(g_fsk, l)) tx_finish(); }
    else if (w == FSK_EV_LOST) { fsk_close(g_fsk); g_fsk = NULL; tx_finish(); }
    else if (w == FSK_EV_CFG) fsk_sync();
    tx_status();
    ef_win_refresh();
    return 0;
  case WM_WK:
    if (w == WK_EV_ECHO) {
      if (g_txs != TXS_RX && S.tx_out == 4) {
        if (l == '\n') {                /* the keyer's new line: not a counted char */
          tx_show('\r');
          host_echo('\r'); host_echo('\n');
        }
        else tx_echo((int)l);
      }
    } else if (w == WK_EV_IDLE) { if (g_txs != TXS_RX) tx_finish(); }
    else if (w == WK_EV_LOST) { wk_close(g_wk); g_wk = NULL; tx_finish(); }
    else if (w == WK_EV_OPEN) {
      wk_sync_reset();
      wk_sync();
      tci_log("WinKeyer: verze %d.%d rev %d%s", (int)l / 10, (int)l % 10, wk_minor(g_wk),
              wk_ready(g_wk) ? "" : " (RTTY az od 3.1)");
    }
    tx_status();
    wk_win_refresh();
    return 0;
  case WM_PICKCALL:
    if (w < NPANE) pick_call((int)w);
    return 0;
  case WM_NOTIFY: {
    const NMHDR *nh = (const NMHDR *)l;
    if (nh->code == EN_MSGFILTER) {
      const MSGFILTER *mf = (const MSGFILTER *)l;
      for (int k = 0; k < NPANE; k++)
        if (nh->hwndFrom == h_rx[k] && mf->msg == WM_LBUTTONDBLCLK) PostMessageW(h, WM_PICKCALL, k, 0);
    }
    return 0;
  }
  case WM_N1MM:
    if (g_n1mm && (w == 1 || w == 2)) {
      g_n1mm_hz[w - 1] = (long)l;
      sdr_follow_vfo();
      sdr_win_refresh();
    }
    return 0;
  case WM_SDRCTL: ctl_event(); return 0;
  case WM_SDR:
    if (g_sdr) {                     /* the state as it is now, not a late message */
      SdrStats q;
      sdr_stats(g_sdr, &q);
      sdr_err(q.state);
    }
    tx_status();
    sdr_win_refresh();
    return 0;
  case WM_TCI:
    if (w == TCI_EV_VFOB) {
      g_tci_vfob = (long long)l;
      sdr_follow_vfo();
      return 0;
    }
    if (w == TCI_EV_VFO) {
      g_tci_vfo = (long long)l;
      sdr_follow_vfo();
      if (S.rf_scale) InvalidateRect(h, &g_spec_rc, FALSE);
      return 0;
    }
    if (w == TCI_EV_OFFS) {
      g_tci_offs = (int)l;
      sdr_redial();
      if (S.rf_scale) InvalidateRect(h, &g_spec_rc, FALSE);
      return 0;
    }
    if (w == TCI_EV_MODE) {
      const int was = spec_mirrored();
      g_tci_lsb = l != 0;
      sdr_follow_vfo();
      if (spec_mirrored() != was) spec_dir_changed();
      tx_status();
      return 0;
    }
    if (w == TCI_EV_TRX && g_trx_off_wait) {
      g_trx_off_wait = 0;
      if (!l && GetTickCount() - g_trx_off_t < 2000) {   /* the answer to our own TRX off */
        if (g_txs != TXS_RX) tci_log("TRX off: pozdni potvrzeni predchoziho vysilani");
        tx_status();
        return 0;
      }
    }
    if (w == TCI_EV_TRX && !l && g_txs != TXS_RX && S.tx_out == 1) tx_finish();  /* dropped at the radio */
    if (w == TCI_EV_DOWN && g_txs != TXS_RX && S.tx_out == 1) tx_finish();
    tx_status();
    return 0;
  case WM_TXDRAIN:                   /* sound card: the tail is rendered, let it play out */
    if (g_txs != TXS_RX && !g_tci_tx) SetTimer(h, ID_T_DRAIN, (UINT)out_drain_ms(), NULL);
    return 0;
  case WM_TXUP:
    if (w == 1 && g_txs != TXS_RX && !g_tci_tx) {
      /* TCI: the SDR asks for audio ahead of what it plays. TRX off right
       * after the last block cut the end of the text, and the SDR played the
       * cut-off rest at the start of the next TX. Silence answers the
       * chronos meanwhile. */
      const UINT ms = tci_drain_ms();
      tci_log("TX: TRX off za %u ms (SDR dohraje buffer)", ms);
      SetTimer(h, ID_T_TCIEND, ms, NULL);
    }
    else if (w == 2 && g_txs != TXS_RX) tx_echo((int)l);
    else if (w == 3 && g_txs != TXS_RX && !g_aborting) host_echo((int)l);
    return 0;
  case WM_APP + 1:          /* database downloads finished (w = ok, l = failed) */
    scp_reload();
    if (l) {
      wchar_t b[160] = L"download failed:";
      for (int i = 0; i < DB_NDL; i++) if (l & (1 << i)) { wcscat(b, L" "); wcscat(b, g_dbs[i].name); }
      wcscpy(g_scp_msg, b);
      db_win_refresh();
    }
    return 0;
  case WM_APP + 2:
    db_offer_update();
    return 0;
  case WM_PAINT: {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    paint_spectrum(dc);
    paint_xy(dc);
    paint_level(dc);
    paint_splitters(dc);
    EndPaint(h, &ps);
    return 0;
  }
  case WM_SETCURSOR:
    if ((HWND)w == h && LOWORD(l) == HTCLIENT) {
      POINT p;
      GetCursorPos(&p);
      ScreenToClient(h, &p);
      const int i = g_drag >= 0 ? g_drag : spl_hit(p);
      if (i >= 0) { SetCursor(LoadCursor(NULL, g_spl[i].vert ? IDC_SIZEWE : IDC_SIZENS)); return TRUE; }
    }
    break;
  case WM_MOUSEMOVE:
    if (g_drag >= 0) {
      const Splitter *sp = &g_spl[g_drag];
      const int d = (sp->vert ? (short)LOWORD(l) : (short)HIWORD(l)) - g_drag_p0;
      if (sp->kind == 0) {
        int v = g_drag_a0 + d;
        if (v > g_spec_max) v = g_spec_max;
        if (v < (S.wf ? SPEC_TOP_H + 30 : 50)) v = S.wf ? SPEC_TOP_H + 30 : 50;
        S.spec_h[S.wf ? 1 : 0] = v;
      } else {
        int *wt = g_pane_stack ? S.pane_h : S.pane_w;
        const int mn = g_pane_stack ? PANE_MIN_H : PANE_MIN_W, tot = g_drag_a0 + g_drag_b0;
        int v = g_drag_a0 + d;
        if (v > tot - mn) v = tot - mn;
        if (v < mn) v = mn;
        if (tot < 2 * mn) v = tot / 2;
        wt[sp->a] = v;
        wt[sp->b] = tot - v;
      }
      layout();
      UpdateWindow(h);
    }
    return 0;
  case WM_LBUTTONUP:
    if (g_drag >= 0) { ReleaseCapture(); settings_save(); }
    return 0;
  case WM_CAPTURECHANGED:
    g_drag = -1;
    return 0;
  case WM_LBUTTONDBLCLK: {
    POINT p = { (short)LOWORD(l), (short)HIWORD(l) };
    const int i = spl_hit(p);
    if (i >= 0) {                          /* back to the automatic size */
      if (g_spl[i].kind == 0) S.spec_h[S.wf ? 1 : 0] = 0;
      else {
        int *wt = g_pane_stack ? S.pane_h : S.pane_w;
        for (int k = 0; k < NPANE; k++) wt[k] = 0;
      }
      layout();
      settings_save();
      return 0;
    }
  }
    /* fall through: a quick second click on the spectrum tunes too */
  case WM_LBUTTONDOWN: {
    POINT p = { (short)LOWORD(l), (short)HIWORD(l) };
    const int si = msg == WM_LBUTTONDOWN ? spl_hit(p) : -1;
    if (si >= 0) {
      const Splitter *sp = &g_spl[si];
      g_drag_p0 = sp->vert ? p.x : p.y;
      if (sp->kind == 0) g_drag_a0 = g_spec_sz;
      else {
        /* the panes keep their present sizes; the drag moves one edge */
        int *wt = g_pane_stack ? S.pane_h : S.pane_w;
        for (int k = 0; k < NPANE; k++) wt[k] = g_pane_sz[k] > 0 ? g_pane_sz[k] : 1;
        g_drag_a0 = g_pane_sz[sp->a];
        g_drag_b0 = g_pane_sz[sp->b];
      }
      SetCapture(h);
      g_drag = si;
      return 0;
    }
    if (S.click_tune && PtInRect(&g_spec_rc, p)) {
      /* click = the centre of the pair, like tuning on its middle */
      const double f = x2hz(p.x - g_spec_rc.left, g_spec_rc.right - g_spec_rc.left);
      const double sh = S.space - S.mark;
      S.mark = floor(f - sh / 2.0 + 0.5);
      S.space = S.mark + sh;
      dsp_rebuild();
      ui_sync();
      remote_stat();
    }
    return 0;
  }
  case WM_COMMAND: {
    const int id = LOWORD(w), code = HIWORD(w);
    if (id == ID_DEVICE && code == CBN_SELCHANGE) {
      int sel = (int)SendMessageW(h_device, CB_GETCURSEL, 0, 0);
      if (sel <= 0) S.device[0] = 0;
      else SendMessageW(h_device, CB_GETLBTEXT, sel, (LPARAM)S.device);
      audio_start();
    } else if (id == ID_SOURCE && code == CBN_SELCHANGE) {
      S.source = (int)SendMessageW(h_source, CB_GETCURSEL, 0, 0);
    } else if ((id == ID_MARK || id == ID_SHIFT || id == ID_BAUD) && code == CBN_SELCHANGE) {
      wchar_t b[32];
      HWND c = (HWND)l;
      SendMessageW(c, CB_GETLBTEXT, SendMessageW(c, CB_GETCURSEL, 0, 0), (LPARAM)b);
      SetWindowTextW(c, b);
      g_mark_pick = id == ID_MARK;      /* picking the preset again re-tunes to it */
      ui_apply();
    } else if ((id == ID_MARK || id == ID_SHIFT || id == ID_BAUD) && code == CBN_KILLFOCUS) {
      ui_apply();
    } else if ((id == ID_AFC || id == ID_REV || id == ID_UOS || id == ID_SQ) && code == BN_CLICKED) {
      ui_apply();
    } else if ((id == ID_WF && code == BN_CLICKED) || id == ID_M_WF) {
      S.wf = id == ID_M_WF ? !S.wf : SendMessageW(h_wf, BM_GETCHECK, 0, 0) == BST_CHECKED;
      ui_sync();
      layout();
    } else if (id >= ID_M_SPAN0 && id < ID_M_SPAN0 + NSPANS) {
      S.span = g_spans[id - ID_M_SPAN0];
      zoom_rebuild();
      ui_sync();
    } else if (id == ID_M_SETTINGS) {
      settings_show();
    } else if (id == ID_M_SCPDL) {
      scp_download(0);
    } else if (id == ID_M_DB) {
      db_show();
    } else if (id == ID_EFSK && S.tx_out == 4) {
      wk_show();
    } else if (id == ID_M_WK) {
      wk_show();
    } else if (id == ID_M_EFSK || id == ID_EFSK) {
      ef_show();
    } else if (id == ID_M_AFSK || id == ID_AFSKWIN) {
      af_show();
    } else if (id >= ID_SBAR0 && id < ID_SBAR0 + 4 && code == BN_CLICKED) {
      const int k = id - ID_SBAR0;
      sdr_choose(k & 1, k >= 2 ? 3 : S.sdr_ant);
    } else if (id == ID_M_BOTH || (id == ID_SBOTH && code == BN_CLICKED)) {
      sdr_both_set(!S.sdr_both);
    } else if (id == ID_SANT && code == BN_CLICKED) {
      sdr_choose(S.sdr_vfo, 3 - S.sdr_ant);
    } else if ((id == ID_SKHZ0 || id == ID_SKHZ0 + 1) && code == EN_SETFOCUS) {
      PostMessageW((HWND)l, EM_SETSEL, 0, -1);   /* a click, then type the new one */
    } else if ((id == ID_SKHZ0 || id == ID_SKHZ0 + 1) && code == EN_KILLFOCUS) {
      sdr_khz_read((HWND)l, id - ID_SKHZ0);
    } else if (id == IDOK && GetFocus() && (GetFocus() == h_skhz[0] || GetFocus() == h_skhz[1])) {
      const HWND f = GetFocus();
      sdr_khz_read(f, f == h_skhz[1]);
      SetFocus(h);   /* so that the next click selects all again */
    } else if (id == ID_M_SDR || id == ID_SDRWIN) {
      sdr_show();
    } else if (id == ID_M_PAN || id == ID_SDRPAN) {
      pan_show();
#ifdef IONOTTY_DIV
    } else if (id == ID_M_DIV) {
      div_show();
#endif
    } else if (id >= ID_M_WFP0 && id <= ID_M_WFP0 + 7) {
      const int was = wf_pal_now();
      S.wf_pal = id - ID_M_WFP0;
      if (wf_pal_now() != was && g_wf_px) memset(g_wf_px, 0, (size_t)g_wf_w * g_wf_h * 4);
      ui_sync();
      settings_save();
    } else if (id >= ID_M_DIR0 && id <= ID_M_DIR0 + 2) {
      const int was = spec_mirrored();
      S.spec_dir = id - ID_M_DIR0;
      if (spec_mirrored() != was) spec_dir_changed();
      ui_sync();
      settings_save();
    } else if (id == ID_M_CONFCOL) {
      S.conf_col = !S.conf_col;
      ui_sync();
      settings_save();
    } else if (id == ID_M_RFSCALE) {
      S.rf_scale = !S.rf_scale;
      ui_sync();
      settings_save();
      InvalidateRect(h, &g_spec_rc, FALSE);
    } else if (id == ID_M_CLICKTUNE) {
      S.click_tune = !S.click_tune;
      ui_sync();
      settings_save();
    } else if (id == ID_M_LOWCUT) {
      S.low_cut = S.low_cut ? 0 : LOW_CUT_HZ;
      EnterCriticalSection(&g_lock);
      lowcut_set(&g_lowcut, AUDIO_FS, lowcut_for(S.low_cut, S.mark, S.space, capture_hz()));
      LeaveCriticalSection(&g_lock);
      ui_sync();
      settings_save();
    } else if (id == ID_M_TXSPEC) {
      S.tx_spec = !S.tx_spec;
      set_tx(g_tx);                   /* g_txmon follows */
      ui_sync();
      settings_save();
    } else if (id == ID_M_RESETSZ) {
      S.spec_h[0] = S.spec_h[1] = 0;
      for (int k = 0; k < NPANE; k++) S.pane_h[k] = S.pane_w[k] = 0;
      layout();
      settings_save();
    } else if (id == ID_M_DECA || id == ID_M_DECB || id == ID_M_TXBAR || id == ID_M_CTLBAR || id == ID_M_SPEC) {
      int *f = id == ID_M_DECA ? &S.dec_a : id == ID_M_DECB ? &S.dec_b : id == ID_M_TXBAR ? &S.show_tx
             : id == ID_M_CTLBAR ? &S.show_ctl : &S.show_spec;
      *f = !*f;
      if (id == ID_M_CTLBAR) ctl_place();
      ui_sync();
      layout();
    } else if (id == ID_M_DEEPLOW) {
      S.deep_mode = !S.deep_mode;
      dsp_rebuild();
      ui_sync();
    } else if (id == ID_M_DEEPLEX) {
      S.deep_lex = !S.deep_lex;
      dsp_rebuild();
      ui_sync();
    } else if (id >= ID_FMINUS && id < ID_FMINUS + NPANE) {
      pane_font(id - ID_FMINUS, -1);
    } else if (id >= ID_FPLUS && id < ID_FPLUS + NPANE) {
      pane_font(id - ID_FPLUS, +1);
    } else if (id == ID_M_DEEP) {
      S.deep_on = !S.deep_on;
      if (!S.deep_on && S.to_app >= 2) S.to_app = S.to_app == 4 ? 1 : 0;
      dsp_rebuild();
      ui_sync();
      layout();
    } else if (id == ID_M_AGC) {
      S.agc = !S.agc;
      g_sv[0].agc_db = 10.0;
      ui_sync();
    } else if (id == ID_CLRA || id == ID_CLRB || id == ID_CLRC || id == ID_CLRV) {
      const int k = id == ID_CLRV ? PV : id - ID_CLRA;
      SetWindowTextW(h_rx[k], L"");
      g_pane[k].run_n = 0;
      g_hold_n[k] = 0;
      if (k == 2) g_txc_len = g_txc_hold = 0;
      if (k == (S.to_app <= 2 ? S.to_app : S.to_app - 3) || (k == 2 && S.to_app >= 3)) logger_clr();
      dxl_cmd(g_dxp[k], "CLR", "");
    } else if (id >= ID_PAUSE && id < ID_PAUSE + NPANE) {
      const int k = id - ID_PAUSE;
      rx_flush(k);
      g_paused[k] = !g_paused[k];
      if (!g_paused[k]) hold_release(k);
      InvalidateRect(h_pause[k], NULL, FALSE);
      SetFocus(g_hwnd);
    } else if (id == ID_M_CLEAR) {
      for (int k = 0; k < NPANE; k++) { SetWindowTextW(h_rx[k], L""); g_pane[k].run_n = 0; g_hold_n[k] = 0; }
      g_txc_len = g_txc_hold = 0;
      logger_clr();
      for (int j = 0; j < NPANE; j++) dxl_cmd(g_dxp[j], "CLR", "");
    } else if (id == ID_M_EXIT) {
      PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
    } else if (id == ID_M_ABOUT) {
      about_show();
    } else if ((id == ID_LEAD || id == ID_TAIL) && code == EN_KILLFOCUS) {
      wchar_t b[32];
      GetWindowTextW(id == ID_LEAD ? h_lead : h_tail, b, 32);
      leadtail_set(id == ID_TAIL, b);
    } else if ((id == ID_SCP || id == ID_SCP2APP) && code == BN_CLICKED) {
      S.scp_on = SendMessageW(h_scp, BM_GETCHECK, 0, 0) == BST_CHECKED;
      S.sugg_to_app = SendMessageW(h_scp2app, BM_GETCHECK, 0, 0) == BST_CHECKED;
    } else if ((id == ID_RXIN || id == ID_TXOUT || id == ID_COM) && code == CBN_SELCHANGE) {
      tune_cancel();
      tx_abort_now();
      {
        const int was = spec_mirrored(), in = (int)SendMessageW(h_rxin, CB_GETCURSEL, 0, 0);
        S.rx_in = in < 0 ? 0 : in;
        sdr_dial();
        if (spec_mirrored() != was) spec_dir_changed();
        n1mm_apply(0);
        layout();
        InvalidateRect(h, NULL, TRUE);
      }
      S.tx_out = (int)SendMessageW(h_txout, CB_GETCURSEL, 0, 0);
      S.fsk_com = (int)SendMessageW(h_com, CB_GETCURSEL, 0, 0) + 1;
      audio_start();
      backends_open();
      dxp_open(PV);
      ui_sync();
      settings_enable();
      af_win_refresh();
      wk_win_refresh();
      sdr_win_values();
    } else if (id >= ID_DXP0 && id < ID_DXP0 + 3 && code == BN_CLICKED) {
      const int k = id - ID_DXP0;
      S.dxp_on[k] = SendMessageW(h_dxp[k], BM_GETCHECK, 0, 0) == BST_CHECKED;
      dxp_open(k);
    } else if (id >= ID_DXPP0 && id < ID_DXPP0 + 3 && code == EN_KILLFOCUS) {
      const int k = id - ID_DXPP0;
      wchar_t b[16];
      GetWindowTextW(h_dxpp[k], b, 16);
      const int port = _wtoi(b);
      if (port >= 1025 && port <= 65535 && port != S.dxp_port[k]) {
        S.dxp_port[k] = port;
        dxp_open(k);
      }
      swprintf(b, 16, L"%d", S.dxp_port[k]);
      SetWindowTextW(h_dxpp[k], b);
    } else if ((id == ID_TOPMOST && code == BN_CLICKED) || id == ID_M_TOP) {
      S.topmost = id == ID_M_TOP ? !S.topmost : SendMessageW(h_top, BM_GETCHECK, 0, 0) == BST_CHECKED;
      topmost_apply();
      ui_sync();
      settings_save();
    } else if ((id == ID_DARK && code == BN_CLICKED) || id == ID_M_DARK) {
      S.dark = id == ID_M_DARK ? !S.dark : SendMessageW(h_dark, BM_GETCHECK, 0, 0) == BST_CHECKED;
      dk_apply();
      ui_sync();
      settings_save();
    } else if ((id == ID_THEME && code == BN_CLICKED) || id == ID_M_THEME) {
      S.theme = id == ID_M_THEME ? !S.theme : SendMessageW(h_theme, BM_GETCHECK, 0, 0) == BST_CHECKED;
      if (g_wf_px && !S.wf_pal) memset(g_wf_px, 0, (size_t)g_wf_w * g_wf_h * 4);   /* the old colours */
      dk_apply();
      ui_sync();
      settings_save();
    } else if (id == ID_DXL && code == BN_CLICKED) {
      S.dxl_on = SendMessageW(h_dxl, BM_GETCHECK, 0, 0) == BST_CHECKED;
      dxl_open();
    } else if ((id == ID_DXLHOST || id == ID_DXLPORT) && code == EN_KILLFOCUS) {
      wchar_t h[64], b[16];
      GetWindowTextW(h_dxlhost, h, 64);
      GetWindowTextW(h_dxlport, b, 16);
      const int port = _wtoi(b);
      if (h[0] && port >= 1025 && port <= 65535 && (wcscmp(h, S.dxl_host) || port != S.dxl_port)) {
        wcsncpy(S.dxl_host, h, 63);
        S.dxl_port = port;
        dxl_open_all();
      }
      SetWindowTextW(h_dxlhost, S.dxl_host);     /* a bad value reverts */
      swprintf(b, 16, L"%d", S.dxl_port);
      SetWindowTextW(h_dxlport, b);
    } else if (id == ID_DXW && code == BN_CLICKED) {
      S.dxw_on = SendMessageW(h_dxw, BM_GETCHECK, 0, 0) == BST_CHECKED;
      dxw_open();
    } else if (id == ID_DXWPORT && code == EN_KILLFOCUS) {
      wchar_t b[16];
      GetWindowTextW(h_dxwport, b, 16);
      const int port = _wtoi(b);
      if (port >= 1025 && port <= 65535 && port != S.dxw_port) {
        S.dxw_port = port;
        dxw_open();
      }
      swprintf(b, 16, L"%d", S.dxw_port);     /* a bad value reverts */
      SetWindowTextW(h_dxwport, b);
    } else if (id == ID_TCILOG && code == BN_CLICKED) {
      g_tcilog_open = !g_tcilog_open;
      tcilog_layout();
      tcilog_refresh();
    } else if (id == ID_TCILOGCOPY && code == BN_CLICKED) {
      tcilog_copy();
    } else if (id == ID_TCILOGCLR && code == BN_CLICKED) {
      tci_log_clear();
      tcilog_refresh();
    } else if (id == ID_TCIRECON && code == BN_CLICKED) {
      SetFocus(g_hwnd);               /* commits an edited address first */
      tx_abort_now();
      backends_reopen(1);
    } else if (id == ID_TCIADDR && code == EN_KILLFOCUS) {
      wchar_t b[160];
      GetWindowTextW(h_tciaddr, b, 160);
      wchar_t *c = wcsrchr(b, L':');
      int port = 40001;
      if (c) { *c = 0; port = _wtoi(c + 1); }
      if (b[0] && port > 0 && (wcscmp(b, S.tci_host) || port != S.tci_port)) {
        wcsncpy(S.tci_host, b, 127);
        S.tci_port = port;
        if (want_tci()) backends_open();
      }
    } else if (id == ID_TXSEND) {
      tx_send_text();
    } else if (id == ID_TXSTOP) {
      tx_abort();
    } else if (id == ID_TOAPP && code == CBN_SELCHANGE) {
      S.to_app = (int)SendMessageW(h_toapp, CB_GETCURSEL, 0, 0);
      if (S.to_app < 0 || S.to_app > 4) S.to_app = 0;
    } else if (id == ID_SCPDL) {
      scp_download(0);
    } else if (id == ID_HAM || id == ID_PANEHAM) {
      do_ham();
    } else if (id == ID_CLEAR) {
      for (int k = 0; k < NPANE; k++) { SetWindowTextW(h_rx[k], L""); g_pane[k].run_n = 0; }
      g_txc_len = g_txc_hold = 0;
      logger_clr();
      for (int j = 0; j < NPANE; j++) dxl_cmd(g_dxp[j], "CLR", "");
    }
    return 0;
  }
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORLISTBOX:
  case WM_CTLCOLORBTN: {
    HBRUSH b = dk_ctlcolor(msg, (HDC)w, (HWND)l);
    if (b) return (LRESULT)b;
    break;
  }
  case WM_DRAWITEM:
    if (dk_drawitem((const DRAWITEMSTRUCT *)l)) return TRUE;
    break;
  case WM_UAHDRAWMENU:
  case WM_UAHDRAWMENUITEM:
    if (dk_menubar(h, msg, l)) return 0;
    break;
  case WM_NCPAINT:
  case WM_NCACTIVATE: {
    const LRESULT r = DefWindowProcW(h, msg, w, l);
    dk_menuline(h);
    return r;
  }
  case WM_CTLCOLORSTATIC:
    {
      HBRUSH b = dk_ctlcolor(msg, (HDC)w, (HWND)l);
      if (b) return (LRESULT)b;
    }
    if ((HWND)l == h_rx[0] || (HWND)l == h_rx[1] || (HWND)l == h_rx[2] || (HWND)l == h_rx[PV]) {
      SetBkColor((HDC)w, RGB(255, 255, 255));
      return (LRESULT)GetStockObject(WHITE_BRUSH);
    }
    break;
  case WM_CLOSE:
    if (g_remote) { ShowWindow(h, SW_HIDE); return 0; }   /* the host closes us */
    DestroyWindow(h);
    return 0;
  case WM_DESTROY: {
#ifdef IONOTTY_DEEP
    g_deep_quit = 1;
#endif
    tx_abort_now();
    backends_close(0);
    if (g_dxl) { dxl_stop(g_dxl); g_dxl = NULL; }
    sdrctl_stop();
    for (int k = 0; k < 2; k++) if (g_dxw[k]) { dxwf_stop(g_dxw[k]); g_dxw[k] = NULL; }
    for (int k = 0; k < NPANE; k++) if (g_dxp[k]) { dxl_stop(g_dxp[k]); g_dxp[k] = NULL; }
    WINDOWPLACEMENT wp = { sizeof wp };
    if (GetWindowPlacement(h, &wp)) {
      S.win_x = wp.rcNormalPosition.left;
      S.win_y = wp.rcNormalPosition.top;
      S.win_w = wp.rcNormalPosition.right - wp.rcNormalPosition.left;
      S.win_h = wp.rcNormalPosition.bottom - wp.rcNormalPosition.top;
    }
    KillTimer(h, ID_TIMER);
    PostQuitMessage(0);
    return 0;
  }
  }
  return DefWindowProcW(h, msg, w, l);
}

/* ---- command line ------------------------------------------------------------------ */

static void parse_args(void) {
  int argc = 0;
  wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  for (int i = 1; argv && i < argc; i++) {
    const wchar_t *a = argv[i];
    if (!wcscmp(a, L"-r") || !wcscmp(a, L"-u") || !wcscmp(a, L"-s") || !wcscmp(a, L"-t")) {
      g_remote = 1;
    } else if (!wcscmp(a, L"-m")) {
      g_remote = 1;
      g_showoff = 1;
    } else if (!wcsncmp(a, L"-h", 2)) {
      HWND hw = (HWND)(DWORD_PTR)wcstoul(a + 2, NULL, 16);
      g_app = hw ? hw : HWND_BROADCAST;
    } else if (!wcsncmp(a, L"-C", 2) && a[2]) {
      wcsncpy(g_shm_name, a + 2, 63);
    } else if (!wcsncmp(a, L"-T", 2) && a[2]) {
      int t = _wtoi(a + 2);
      if (t > 0) g_rem_timeout = t * 10;
    }
    else if (!wcscmp(a, L"--wav") && i + 1 < argc) {
      wcsncpy(g_wav, argv[++i], MAX_PATH - 1);
    }
    /* -f -d -p -n -a -Z: window/COM options that do not apply here */
  }
  if (argv) LocalFree(argv);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
  (void)prev; (void)cmd;
  InitializeCriticalSection(&g_lock);
  InitializeCriticalSection(&g_txlock);
  ini_path();
  ini_migrate_begin();
  settings_load();
  ini_migrate_end();
  parse_args();
  MSG_MMTTY = RegisterWindowMessageW(L"MMTTY");

  WNDCLASSEXW wc = { sizeof wc };
  wc.style = CS_DBLCLKS;                 /* a double click resets a splitter */
  wc.lpfnWndProc = wndproc;
  wc.hInstance = inst;
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  wc.hIcon = app_icon(0);
  wc.hIconSm = app_icon(1);
  wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
  wc.lpszClassName = L"IonoTTY";
  RegisterClassExW(&wc);

  EnterCriticalSection(&g_lock);
  for (int k = 0; k < 2; k++) g_vi[k].spec = spectrum_new(AUDIO_FS);
  dsp_rebuild_locked();
  LeaveCriticalSection(&g_lock);

  /* the audio context first: the window lists its devices */
  if (ma_context_init(NULL, 0, NULL, &g_ctx) == MA_SUCCESS) g_ctx_ok = 1;

  HWND h = CreateWindowExW(0, L"IonoTTY", g_remote ? L"IonoTTY by OK2ZAW — RTTY " APP_VERSION_W L" (MMTTY mode)" : L"IonoTTY by OK2ZAW — RTTY " APP_VERSION_W,
                           WS_OVERLAPPEDWINDOW, S.win_x, S.win_y, S.win_w, S.win_h,
                           NULL, NULL, inst, NULL);
  if (!h) return 1;
  audio_start();
  backends_open();
  dxl_open_all();
#ifdef IONOTTY_DEEP
  CreateThread(NULL, 0, deep_thread, NULL, 0, NULL);
  CreateThread(NULL, 0, deep_thread, (LPVOID)1, 0, NULL);
#endif
  topmost_apply();
  if (th_on()) dk_apply();
  if (!g_showoff) ShowWindow(h, show);
  if (GetEnvironmentVariableW(L"IONOTTY_SHOW_SETTINGS", NULL, 0)) settings_show();   /* screenshots */
  if (GetEnvironmentVariableW(L"IONOTTY_SHOW_EASYFSK", NULL, 0)) { settings_show(); ef_show(); }
  if (GetEnvironmentVariableW(L"IONOTTY_SHOW_WK", NULL, 0)) { settings_show(); wk_show(); }
  if (GetEnvironmentVariableW(L"IONOTTY_SHOW_AFSK", NULL, 0)) { settings_show(); af_show(); }
#ifdef IONOTTY_DIV
  if (GetEnvironmentVariableW(L"IONOTTY_SHOW_DIV", NULL, 0)) div_show();             /* screenshots */
#endif
  if (GetEnvironmentVariableW(L"IONOTTY_SHOW_SDR", NULL, 0)) sdr_show();
  if ((S.pan_open && S.rx_in == 2) || GetEnvironmentVariableW(L"IONOTTY_SHOW_PAN", NULL, 0)) pan_show();
  if (GetEnvironmentVariableW(L"IONOTTY_SHOW_TCILOG", NULL, 0)) { g_tcilog_open = 1; tcilog_layout(); }

  if (g_remote) {
    shm_open();
    g_rem_timer = g_rem_timeout;
    PostMessageW(g_app, MSG_MMTTY, TXM_THREAD, (LPARAM)GetCurrentThreadId());
    PostMessageW(g_app, MSG_MMTTY, TXM_HANDLE, (LPARAM)(DWORD_PTR)h);
    PostMessageW(g_app, MSG_MMTTY, TXM_START, 0);
  }

  MSG m;
  while (GetMessageW(&m, NULL, 0, 0) > 0) {
    if (MSG_MMTTY && m.message == MSG_MMTTY) {   /* window or thread message */
      handle_remote(m.wParam, m.lParam);
      continue;
    }
    if (g_set && IsWindowVisible(g_set) && IsDialogMessageW(g_set, &m)) continue;
    if (g_about_w && IsDialogMessageW(g_about_w, &m)) continue;
    if (g_ef_w && IsDialogMessageW(g_ef_w, &m)) continue;
    if (g_af_w && IsDialogMessageW(g_af_w, &m)) continue;
    if (g_sdr_w && IsDialogMessageW(g_sdr_w, &m)) continue;
    if (g_wk_w && IsDialogMessageW(g_wk_w, &m)) continue;
    if (!IsDialogMessageW(h, &m)) {
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
  }
  tune_cancel();
  if (g_n1mm) { n1mm_stop(g_n1mm); g_n1mm = NULL; }
  audio_stop();
  out_close();
  ptt_close();
  if (g_ctx_ok) ma_context_uninit(&g_ctx);
  shm_close();
  settings_save();
  return 0;
}
