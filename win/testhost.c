/* testhost.c — a stand-in for an MMTTY host (N1MM+, DXLog): creates the
 * shared memory, starts the engine in remote mode, does the handshake,
 * sets the parameters, collects TXM_* and the spectrum, then RXM_EXIT.
 *
 * usage: testhost <engine.exe> [seconds] [extra engine args…]
 *   e.g. testhost ionotty.exe 40 --wav test.wav
 * Exit code 0 when the handshake worked, text arrived and the FFT flowed.
 * GPL-3.0-or-later. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "mmtty_proto.h"

static UINT MSG_MMTTY;
static HWND g_engine;
static HWND g_me;
static char g_text[65536];
static int  g_ntext;
static int  g_counts[64];
static LONG g_last[64];
static int  g_handshake;
/* TX test (env TESTHOST_TX="text", TESTHOST_TX_AT=seconds) */
static DWORD g_t0;
static double g_tx_on = -1, g_tx_off = -1;
static int  g_ptt_events;

static const char *txm_name(int i) {
  static const char *n[] = { "HANDLE", "REQHANDLE", "START", "CHAR", "PTTEVENT", "HEIGHT", "BAUD",
                             "MARK", "SPACE", "SWITCH", "VIEW", "LEVEL", "FIGEVENT", "RESO", "LPF",
                             "THREAD", "PROFILE", "NOTCH", "DEFSHIFT", "RADIOFREQ", "SHOWSETUP",
                             "SHOWPROFILE" };
  return i >= 0 && i < (int)(sizeof n / sizeof n[0]) ? n[i] : "?";
}

static void send_engine(WPARAM w, LPARAM l) { PostMessageA(g_engine, MSG_MMTTY, w, l); }

static void on_mmtty(WPARAM w, LPARAM l) {
  const int i = (int)(w - TXM_HANDLE);
  if (i >= 0 && i < 64) { g_counts[i]++; g_last[i] = (LONG)l; }
  switch (w) {
  case TXM_HANDLE:
    g_engine = (HWND)(DWORD_PTR)l;
    if (!g_handshake) {
      g_handshake = 1;
      printf("host: TXM_HANDLE from engine %p, answering RXM_HANDLE\n", (void *)g_engine);
      send_engine(RXM_HANDLE, (LPARAM)(DWORD_PTR)g_me);
      /* what a logger does next: its parameters */
      send_engine(RXM_SETBAUD, 4545);
      send_engine(RXM_SETMARK, 2125);
      send_engine(RXM_SETSPACE, 2295);
      send_engine(RXM_SETSWITCH, SW_AFC | SW_ATC | SW_UOS | 1);
      send_engine(RXM_SETSQLVL, 100);
      send_engine(RXM_REQPARA, 0);
    }
    break;
  case TXM_CHAR:
    if (g_ntext < (int)sizeof g_text - 1) g_text[g_ntext++] = (char)l;
    break;
  case TXM_PTTEVENT:
    g_ptt_events++;
    printf("host: %.2f s TXM_PTTEVENT %ld\n", (GetTickCount() - g_t0) / 1000.0, (long)l);
    if (l && g_tx_on < 0) g_tx_on = (GetTickCount() - g_t0) / 1000.0;
    if (!l && g_tx_on >= 0 && g_tx_off < 0) g_tx_off = (GetTickCount() - g_t0) / 1000.0;
    break;
  default:
    break;
  }
}

static LRESULT CALLBACK wp(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == MSG_MMTTY && MSG_MMTTY) { on_mmtty(w, l); return 0; }
  return DefWindowProcA(h, m, w, l);
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: testhost <engine.exe> [seconds] [engine args...]\n");
    return 2;
  }
  const int secs = argc > 2 ? atoi(argv[2]) : 30;
  MSG_MMTTY = RegisterWindowMessageA("MMTTY");

  HANDLE map = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(COMARRAY), "MMTTY");
  COMARRAY *pm = (COMARRAY *)MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, 0);
  if (!pm) { fprintf(stderr, "host: no shared memory\n"); return 1; }
  memset(pm, 0, sizeof *pm);
  strcpy(pm->title, "IonoTTY test host");
  pm->smpFFT = 0;

  WNDCLASSA wc = { 0 };
  wc.lpfnWndProc = wp;
  wc.hInstance = GetModuleHandleA(NULL);
  wc.lpszClassName = "TestHost";
  RegisterClassA(&wc);
  /* a hidden top-level window: it hears HWND_BROADCAST too */
  g_me = CreateWindowA("TestHost", "TestHost", WS_OVERLAPPED, 0, 0, 100, 100, NULL, NULL, wc.hInstance, NULL);

  char cmd[2048];
  int first = 3, broadcast = 0;
  if (argc > 3 && !strcmp(argv[3], "--broadcast")) { broadcast = 1; first = 4; }
  /* -m: the engine's window stays hidden, as loggers start it; TESTHOST_VISIBLE=1 shows it */
  const char *mflag = getenv("TESTHOST_VISIBLE") ? "" : " -m";
  if (broadcast) snprintf(cmd, sizeof cmd, "\"%s\" -r%s", argv[1], mflag);
  else snprintf(cmd, sizeof cmd, "\"%s\" -r%s -h%lX", argv[1], mflag, (unsigned long)(DWORD_PTR)g_me);
  for (int i = first; i < argc; i++) {
    strncat(cmd, " \"", sizeof cmd - strlen(cmd) - 1);
    strncat(cmd, argv[i], sizeof cmd - strlen(cmd) - 1);
    strncat(cmd, "\"", sizeof cmd - strlen(cmd) - 1);
  }
  printf("host: starting %s\n", cmd);
  STARTUPINFOA si = { sizeof si };
  PROCESS_INFORMATION pi;
  if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
    fprintf(stderr, "host: cannot start the engine (%lu)\n", GetLastError());
    return 1;
  }

  int fft_frames = 0, fft_peak = 0, fft_peak_bin = 0;
  const DWORD t0 = GetTickCount();
  g_t0 = t0;
  const char *tx = getenv("TESTHOST_TX");
  const double tx_at = getenv("TESTHOST_TX_AT") ? atof(getenv("TESTHOST_TX_AT")) : 3.0;
  const double abort_at = getenv("TESTHOST_ABORT_AT") ? atof(getenv("TESTHOST_ABORT_AT")) : -1;
  int tx_sent = 0, abort_sent = 0;
  long max_buf = 0;
  int exit_sent = 0;
  for (;;) {
    MSG m;
    while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) {
      if (m.message == MSG_MMTTY) on_mmtty(m.wParam, m.lParam);
      else { TranslateMessage(&m); DispatchMessageA(&m); }
    }
    if (pm->flagFFT) {
      fft_frames++;
      for (int i = 50; i < 600; i++)
        if (pm->arrayFFT[i] > fft_peak) { fft_peak = pm->arrayFFT[i]; fft_peak_bin = i; }
      pm->flagFFT = 0;
    }
    const DWORD el = GetTickCount() - t0;
    /* TESTHOST_TX_PACED=1: as DXLog does it, one character whenever txBuffCount
     * reads 0 (polled every 100 ms), RXM_PTT 1 after the last */
    static const char *paced;
    static DWORD last_poll;
    if (tx && !tx_sent && g_handshake && el > tx_at * 1000 && getenv("TESTHOST_TX_PACED")) {
      tx_sent = 1;
      printf("host: %.2f s RXM_PTT 2, then %d chars paced by txBuffCount\n", el / 1000.0, (int)strlen(tx));
      send_engine(RXM_PTT, 2);
      paced = tx;
      last_poll = el;
    }
    if (paced && el - last_poll >= 100) {
      last_poll = el;
      if (pm->txBuffCount == 0) {
        if (*paced) send_engine(RXM_CHAR, (unsigned char)*paced++);
        else { printf("host: %.2f s RXM_PTT 1\n", el / 1000.0); send_engine(RXM_PTT, 1); paced = NULL; }
      }
    }
    if (tx && !tx_sent && g_handshake && el > tx_at * 1000) {
      tx_sent = 1;
      printf("host: %.2f s RXM_PTT 2, %d chars, RXM_PTT 1\n", el / 1000.0, (int)strlen(tx));
      send_engine(RXM_PTT, 2);
      for (const char *c = tx; *c; c++) send_engine(RXM_CHAR, (unsigned char)*c);
      send_engine(RXM_PTT, 1);
    }
    if (tx_sent && abort_at > 0 && !abort_sent && el > abort_at * 1000) {
      abort_sent = 1;
      printf("host: %.2f s RXM_PTT 0 (abort)\n", el / 1000.0);
      send_engine(RXM_PTT, 0);
    }
    if (pm->txBuffCount > max_buf) max_buf = pm->txBuffCount;
    if (!exit_sent && el > (DWORD)secs * 1000) {
      printf("host: RXM_EXIT\n");
      if (g_engine) send_engine(RXM_EXIT, 0);
      exit_sent = 1;
    }
    if (WaitForSingleObject(pi.hProcess, 20) == WAIT_OBJECT_0) break;
    if (exit_sent && el > (DWORD)secs * 1000 + 5000) {
      printf("host: engine did not exit, killing it\n");
      TerminateProcess(pi.hProcess, 1);
      break;
    }
  }
  g_text[g_ntext] = 0;
  printf("host: engine exited after %.1f s\n", (GetTickCount() - t0) / 1000.0);
  printf("host: verMMTTY \"%.16s\"  smpFreq %ld  smpDemFreq %ld\n", pm->verMMTTY, pm->smpFreq, pm->smpDemFreq);
  printf("host: FFT frames %d, strongest bin %d = %.0f Hz (value %d)\n", fft_frames, fft_peak_bin,
         fft_peak_bin * pm->smpFreq / 2048.0, fft_peak);
  for (int i = 0; i < 22; i++)
    if (g_counts[i]) printf("host:   TXM_%-10s ×%-4d last %ld (0x%lX)\n", txm_name(i), g_counts[i], g_last[i], g_last[i]);
  printf("host: text (%d chars):\n----\n", g_ntext);
  for (int i = 0; i < g_ntext; i++) putchar(g_text[i] == '\r' ? '\n' : g_text[i] == '\n' ? ' ' : g_text[i]);
  printf("\n----\n");
  int ok = g_handshake && g_ntext > 20 && fft_frames > 0;
  if (tx) {
    printf("host: TX on at %.2f s, off at %.2f s (%.2f s on air), max txBuffCount %ld\n",
           g_tx_on, g_tx_off, g_tx_off - g_tx_on, max_buf);
    ok = g_handshake && g_tx_on >= 0 && g_tx_off > g_tx_on;
  }
  printf("host: %s\n", ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}
