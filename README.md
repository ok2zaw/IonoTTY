# IonoTTY by OK2ZAW (1.4.0): RTTY for Windows with an MMTTY interface, and for macOS

IonoTTY takes audio from a sound card or over TCI, decodes RTTY and passes
the text to a logger exactly like **MMTTY in remote mode**. A logger
(N1MM Logger+, DXLog and other programs that support MMTTY) can therefore
start it in place of `MMTTY.EXE`, control its parameters, receive the
decoded text and **transmit**: FSK through an EasyFSK/TinyFSK box or a
K1EL WinKeyer 3.1, or AFSK over TCI or from a sound card.

![IonoTTY, wide window](docs/okno-siroke.png)

![IonoTTY, dark mode](docs/okno-tmave.png)

## Download

**[⬇ Download folder](https://github.com/ok2zaw/IonoTTY/tree/main/download)**, split by system:

- **Windows:** [download/windows](https://github.com/ok2zaw/IonoTTY/tree/main/download/windows):
  pick the newest `ionotty-X.Y.Z-win64.zip` there (older versions stay too),
  open it and click **Download raw file** (Windows 64-bit, about 17 MB). The
  zip holds `ionotty.exe`, `decode_wav.exe`, `testhost.exe`,
  README and the user guides as PDF (Czech, English, German). Unzip it to e.g.
  `C:\IonoTTY\` and run `ionotty.exe`. For DXLog as the main decoder rename
  `ionotty.exe` to `mmtty.exe`.
- **macOS** (11 or newer, Apple Silicon and Intel):
  [download/macos](https://github.com/ok2zaw/IonoTTY/tree/main/download/macos):
  `ionotty-X.Y.Z-macos.zip` with `IonoTTY.app`. Receive from a sound card or
  TCI, decoders A, B and C, the text to DXLog on a Windows PC over the network.
  No transmit and no MMTTY interface yet. See [the Mac notes](download/macos/README.md).

## User guide

| Language | Markdown | PDF | Web |
|---|---|---|---|
| English | [GUIDE.md](GUIDE.md) | [IonoTTY-guide.pdf](docs/IonoTTY-guide.pdf) | [guide.html](docs/guide.html) |
| Čeština | [NAVOD.md](NAVOD.md) | [IonoTTY-navod.pdf](docs/IonoTTY-navod.pdf) | [navod.html](docs/navod.html) |
| Deutsch | [ANLEITUNG.md](ANLEITUNG.md) | [IonoTTY-Anleitung.pdf](docs/IonoTTY-Anleitung.pdf) | [anleitung.html](docs/anleitung.html) |

**DXLog windows for IonoTTY and GRITTY, installation guide (PDF):**
[English](DXlog/docs/INSTALL.pdf) ·
[Čeština](DXlog/docs/INSTALL_cs.pdf) ·
[Deutsch](DXlog/docs/INSTALL_de.pdf)

The guide covers all functions, connecting to N1MM, DXLog, TCI and EasyFSK,
troubleshooting and examples of the protocol traffic.

## Highlights

- **Three decoders at once**, each in its own pane:
  - **C: DeepRTTY**, a neural network by e04 as run in C by IonoSpotter.
    Best on weak and disturbed signals; 45.45 Bd / 170 Hz only, text about
    1.5 s late.
  - **A: ML**, decides per tone by its SNR. Strong in noise, QRM and slow
    fading.
  - **B: ATC + Bayes**, ATC similar to MMTTY with character timing averaged
    over all likely positions. Strong in flutter and multipath.
- **MMTTY remote interface** for N1MM Logger+ and DXLog (text, parameters,
  spectrum, level, PTT).
- **Transmit**: FSK through **EasyFSK, EasyFSK PLUS and TinyFSK** or a
  **K1EL WinKeyer 3.1+**, or AFSK
  over **TCI** (ExpertSDR2/3 and others) or a **sound card** (PTT by COM
  RTS/DTR, VOX, the logger, or an EasyFSK box as PTT/PA sequencer).
  Receive from a sound card or TCI. While transmitting, the spectrum and
  waterfall show your own signal (View → Show the TX signal in spectrum
  and waterfall).
- **DXLog “Ext RTTY decoder” window** fed over UDP, with clickable callsigns
  (see below).
- Spectrum with waterfall, zoom FFT for narrow spans, auto AGC scale and an
  MMTTY-style **XY tuning scope**.
- Character colour shows decoder confidence; call suggestions shown as a
  blue `(CALL)` from merged **callsign databases**: MASTER.SCP, ARRL LoTW
  users, an N1MM call history file, with a **cty.dat** prefix check. Updates
  are offered at start-up (see below).
- Compact window that can be shrunk to 300 × 200 pixels; in a narrow window
  the panes stack. Drag the splitters to size the spectrum and each decoder
  pane (saved in `ionotty.ini`; double click or View → Reset pane sizes
  for automatic).
- **Dark mode** and **Always on top**; the controls bar's toggles are
  coloured buttons (on = filled, off = grey).
- **Mark presets** 915 (Elecraft K3) / 1275 / 1615 / 2125 or your own, with a **HAM** button to
  return to the preset after a click in the spectrum; click-to-tune can be
  turned off (View → Click in spectrum tunes).
- **Pause / play** on each decoder pane: stop the text to look something
  up while decoding goes on; Play writes the held text out.
- **Stereo RX**: two antennas on the left and right channel of one radio,
  combined before the decoders for better SNR and to null interference
  (see [Stereo RX](#stereo-rx-two-antennas)).
- No installation: one EXE, settings in `ionotty.ini` next to it.

<img src="docs/okno-uzke.png" alt="IonoTTY, narrow window" width="300">

The decoders come from the **IonoSpotter** project by Dan OK1HRA
([ok1hra/ionospotter](https://github.com/ok1hra/ionospotter), GPL-3.0). The
classic decoder (`src/engine/decode_rtty.c`) keeps its algorithm and
constants; changes are removal of the GLib and FFTW dependencies,
adjustable speed, shift and capture width, and passing CR/LF to the logger.

## Quick start

1. Unzip `ionotty-X.Y.Z-win64.zip` into its own folder, e.g. `C:\IonoTTY\`.
2. Run `ionotty.exe` on its own to check the audio
   (**Settings → Audio, TCI, TX…**), or let the logger start it.
3. At the first start IonoTTY offers to download the callsign databases
   (MASTER.SCP, cty.dat) for call suggestions; choose the sources in
   **Settings → Callsign databases…**.

For SO2R run two copies from different folders, one with the Left channel
and one with the Right channel.

## Callsign databases (0.10.0)

**Settings → Callsign databases…** chooses where the blue `(CALL)`
suggestions come from. Every source is optional; the enabled lists are
merged into one.

| Source | Use | File / URL |
|---|---|---|
| MASTER.SCP | calls from contest logs, last 24 months (~50,000) | `MASTER.SCP`, supercheckpartial.com |
| cty.dat | prefix check: a word that may be a real call (shape and prefix fit) is changed less readily | `cty.dat`, www.country-files.com/cty/cty.dat |
| LoTW users | ARRL LoTW users with an upload in the last N days (default 730); weighs less than SCP | `lotw-user-activity.csv`, lotw.arrl.org |
| Call history | one contest's N1MM call history file (e.g. `CQWWRTTY.txt`) | chosen with Browse… |

The downloaded files live next to the EXE. At start-up IonoTTY asks whether
to download enabled files that are missing or older than 7 days (both
adjustable). Defaults: MASTER.SCP and cty.dat on, LoTW and call history off.

<img src="docs/databaze.png" alt="Callsign databases window" width="460">

## Logger setup

**N1MM Logger+:** in *Config > Configure Ports, Mode Control, Winkey, etc.*,
tab *Digital Modes*, set the MMTTY path to `C:\IonoTTY\ionotty.exe`. Then
open *Window > Digital Interface* and choose *Interface > MMTTY*.

![IonoTTY as the N1MM Logger+ decoder](docs/n1mm.png)

**DXLog:** rename **`ionotty.exe` to `mmtty.exe`** (otherwise DXLog will not
use it as the main decoder), then in *Options > RTTY Configuration* choose
MMTTY and enter the path to `mmtty.exe`. Open the decoder window from the
*Windows* menu. Settings stay in `ionotty.ini`; the EXE name does not
matter.

![IonoTTY with DXLog, GRITTY and the Ext RTTY decoder windows](docs/dxlog.png)

Right-clicking a callsign that is not in MASTER.SCP in the Ext RTTY decoder
window offers similar calls from MASTER.SCP at the top of the menu; choosing
one puts it into the DXLog entry line.

![Ext RTTY decoder window: callsign suggestions after right-clicking a call](docs/dxlog-call.png)

> [!NOTE]
> Exact menu names differ between logger versions.

## DXLog decoder windows for IonoTTY and GRITTY

The [`DXlog/`](DXlog/) folder contains DXLog.net *Custom Forms*
(plug-in windows) that show decoded RTTY text, and IonoTTY's waterfall and
spectrum, directly in DXLog. Click a
callsign or a number in the text to put it into the DXLog entry line.

| Window (menu **Custom**) | Source | DLL |
|---|---|---|
| Ext RTTY decoder (IonoTTY) | IonoTTY over UDP `127.0.0.1:52060` | `DXLogExtDecoder.dll` |
| Ext RTTY decoder (GRITTY) | GRITTY over TCP `127.0.0.1:7500` | `DXLogExtDecoder_gritty.dll` |
| IonoTTY waterfall | spectrum from IonoTTY over UDP `127.0.0.1:52064` | `DXLogExtWaterfall.dll` |

- **Click a callsign:** clears the entry line (Alt+W) and types the call.
  **Click a serial number, zone, state…:** goes into the field where the open
  contest wants it (windows 1.7.0). **Ctrl+click** any word puts it into the
  field with the cursor.
- **Callsign highlighting:** blue = new, gray = already in the log,
  orange = not in MASTER.SCP (probably a decoding error).
- Colours, font and MASTER.SCP path in the right-click menu; settings in
  `%APPDATA%\DXLog.net\ExtDecoder.ini` / `ExtDecoder_gritty.ini`.
- GRITTY window: late character corrections from GRITTY are applied live,
  uncertain characters are gray, optional raw data log for troubleshooting.
- The text you transmit yourself is in another colour, which you can choose
  in the right-click menu (IonoTTY windows 1.6.0).
- All windows can be open at the same time, next to the DXLog main decoder
  or without it.

**Installation:** copy the ready-made DLL from
[`DXlog/release/`](DXlog/release/) to `%APPDATA%\DXLog.net\CustomForms\`,
or build it with `DXlog\IonoTTY\build.bat` / `DXlog\Gritty\build_gritty.bat` /
`DXlog\Waterfall\build.bat`
(.NET SDK 8).

| Installation guide | Markdown | PDF |
|---|---|---|
| English | [INSTALL.md](DXlog/docs/INSTALL.md) | [INSTALL.pdf](DXlog/docs/INSTALL.pdf) |
| Čeština | [INSTALL_cs.md](DXlog/docs/INSTALL_cs.md) | [INSTALL_cs.pdf](DXlog/docs/INSTALL_cs.pdf) |
| Deutsch | [INSTALL_de.md](DXlog/docs/INSTALL_de.md) | [INSTALL_de.pdf](DXlog/docs/INSTALL_de.pdf) |

Overview in
[DXlog/README.md](DXlog/README.md), protocol in
[DXlog/docs/PROTOCOL.md](DXlog/docs/PROTOCOL.md).

In IonoTTY turn on **Settings → DXLog UDP → Send text** (IP `127.0.0.1`,
port `52060`, stored as `dxlog_udp`, `dxlog_udp_host`, `dxlog_udp_port`).
IonoTTY sends the same text as to the logger (according to *Logger:
A/B/C/A+C/B+C*):

- `HELLO|IonoTTY 0.9.0` at start-up and when switched on,
- `TXT|…` running text, a new line inside as the two characters `\n`,
- `CALL|<call>` after a double-click on a call in any decoder pane,
- `CLR|` after clearing the pane that goes to the logger.

**Per decoder UDP** (0.9.0): each decoder (C, A, B) can also send its own
text to its own port (default 52061, 52062, 52063, off; ini `udp_c`,
`udp_a`, `udp_b` and `udp_*_port`), so more windows can connect, e.g.
one DXLog window per decoder.

Text is sent after a space or end of line, at the latest 150 ms after the
first waiting character, or when 200 characters are waiting. A separate
thread sends it; the queue holds 100 messages and drops the oldest on
overflow. Socket errors (DXLog not running) are written once to the log in
Settings. Code: `win/dxlog.c`.

Test without DXLog:

```
python -c "import socket;s=socket.socket(2,2);s.bind(('127.0.0.1',52060));[print(s.recv(2000)) for _ in iter(int,1)]"
```

### Waterfall and spectrum in DXLog

![IonoTTY waterfall window in DXLog: spectrum, audio and radio frequency scale, waterfall, mark and space markers](docs/dxlog-spektrum.png)

*The window while transmitting: IonoTTY's own signal.*

The window **Custom → IonoTTY waterfall** (since 1.4.0) shows IonoTTY's
spectrum and waterfall inside DXLog, so the IonoTTY window can stay out of
the way.

1. Copy [`DXLogExtWaterfall.dll`](DXlog/release/DXLogExtWaterfall.dll) to
   `%APPDATA%\DXLog.net\CustomForms\` and restart DXLog. It works next to the
   text windows or without them.
2. In DXLog open **Custom → IonoTTY waterfall**.
3. In IonoTTY, **Settings → DXLog waterfall → Send spectrum** must be on (it
   is by default), with the same UDP port as in the window (`52064`).

- It shows the same range and direction as the spectrum in IonoTTY, with the
  mark (M) and space (S) markers. The scale is the audio tone in Hz and, over
  TCI, the radio frequency in kHz below it. While you transmit it shows your
  own signal.
- **Right-click:** waterfall, spectrum or both, colours, brightness,
  contrast, refresh rate, UDP port. **Mouse wheel:** brightness, **Ctrl +
  wheel:** contrast. Drag the frequency scale to move the border between
  spectrum and waterfall.
- **Remote desktop:** choose a slower *Refresh*; the rows in between are
  averaged, so no signal is lost.
- **DXLog on another PC:** enter its IP address in IonoTTY (Settings → DXLog
  UDP), tick *Receive from the network* in the window's menu and allow the
  port in the Windows firewall.

Settings of the window: `%APPDATA%\DXLog.net\ExtWaterfall.ini`; in
`ionotty.ini`: `dxlog_waterfall`, `dxlog_waterfall_port`. The Mac version of
IonoTTY does not send the spectrum yet.

## Stereo RX (two antennas)

Two antennas pointing different ways, each on its own receiver, but both
receivers on **one clock** (a common LO): antenna A comes in on the left
audio channel, antenna B on the right. IonoTTY combines the two into one
signal **before** the decoders, so A, B and C decode the combined audio
and nothing else changes.

How it works:

- From the RTTY signal itself IonoTTY measures each antenna's signal and
  noise: while the mark tone is sent, the mark band holds the station and
  the space band holds only noise, and the other way round. Every 0.1 s it
  works out the phase and level of B against A.
- **Auto** (recommended) adds the antennas in phase for the best SNR
  (MRC). When the same noise reaches both antennas (a local PV inverter,
  powerline), it also turns B so that this noise cancels (a null). It never
  ends up worse than the better antenna alone: if combining doesn't help, it
  listens on one antenna. Phase changes are ramped, so the decoders see no
  jumps.
- **Null a signal**: right-click a station or carrier in the spectrum to
  null it. **Null the stronger station on the pair**: when a stronger
  station from another direction sits on our frequency, this removes it and
  leaves the weaker one. **Manual**, **A + B**, **A only** and **B only** are
  there too.
- The **Stereo RX** window (Settings → Stereo RX…) shows LED bars for the
  SNR on A, on B and at the output and the **gain** over the better
  antenna, B's weight against A as an arrow, and a **Hold weight** button.

What it needs: two receivers with a common clock and two ADCs, e.g.
**TRX-DUO** (Red Pitaya clone, 2× LTC2208, Thetis) or **Icom IC-7760**
(MAIN/SUB), brought in as one stereo L/R input (Settings → Channel =
*Stereo RX*). A radio with one ADC and an antenna switch (e.g. SunSDR2 DX)
gives the same antenna on both receivers, so there is nothing to gain. Two
separate sound cards work, but their clocks drift (the phase turns
slowly), so one stereo device is better. On simulated recordings the
combined signal is about +3 dB better than either antenna with equal
antennas, and with a local noise source or a co-channel station it can be
much more; real-world gains are usually smaller. Details:
[`docs/STEREO-RX.md`](docs/STEREO-RX.md); the combiner uses `phase2x2.h`
from IonoSpotter.

![Stereo RX with DXLog: the Stereo RX window with LED bars and the Ext RTTY decoder window](docs/stereo.png)

## Transmit

The logger transmits as with MMTTY: `RXM_PTT 2` switches TX on and
`RXM_CHAR` passes the text. `RXM_PTT 1` returns to receive once the text is
sent, `RXM_PTT 0` returns at once and drops the text. IonoTTY reports
`TXM_PTTEVENT 1/0` only when TX really starts or ends. The remaining text is
in `txBuffCount` in shared memory. Decoding pauses while transmitting.

- **EasyFSK/TinyFSK** (firmware
  [ok2zaw/EasyFSK-TinyFSK](https://github.com/ok2zaw/EasyFSK-TinyFSK)):
  IonoTTY sends `[` + text + `]` to the COM port, and `\` to abort. The box
  does Baudot, timing, FSK, PTT and the PA sequencer itself. The echo of
  characters shows what has gone out, a `cmd:` line the end of the
  transmission. Settings → **EasyFSK…** sets the box's FSK polarity
  (`~0`/`~1`) and, from firmware 2.2.0, its PTT and PA lead/tail times
  (`~L`/`~T`/`~l`/`~t` + ms + Enter). IonoTTY reads the configuration the
  box prints (`~?` if it has not printed it since the port opened) and
  sends a speed (`~4`/`~5`/`~7`), polarity or time only when the box
  reports another value, one command at a time, in RX only, because the
  box stores each in EEPROM. ini: `fsk_polarity`, `fsk_ptt_lead_ms`,
  `fsk_ptt_tail_ms`, `fsk_pa_lead_ms`, `fsk_pa_tail_ms` (empty = leave the
  box's own). The logger must not use the port for CAT or PTT.
- **WinKeyer 3.1+** (Settings → Transmit via → WinKeyer 3.1 (FSK), port
  in Box port (FSK), window **WinKeyer…**; after
  [RafalLukawiecki/WinKeyerMMTY](https://github.com/RafalLukawiecki/WinKeyerMMTY)
  and the K1EL WK3 datasheet): 1200 Bd 8-N-2, RTS/DTR low. Admin Open
  `00 02` (answer = version, 31+ for RTTY), `00 17` minor revision, then
  `00 13 P1 P2` RTTY mode (speed from the RTTY speed, RYMON echo on,
  diddle, RYREV, FSKMAP, 1.5/2 stop bits, USOS) and `04 lead tail` from PTT
  lead / tail, sent again in RX whenever they change; Admin Close `00 03`
  on exit. TX: `[` + text + `]`, a new line as `}` (CR CR LF LTRS), abort
  `0A` (clear buffer) + `\`. Text goes out while the status byte shows no
  XOFF and at most 48 characters ahead of the echo; the end of TX is the
  status BUSY bit going low after `]` (asked for with `15` every 250 ms).
  ini: `wk_diddle` (0 none, 1 blanks, 2 LTRS), `wk_stop15`, `wk_reverse`,
  `wk_fskmap`, `wk_usos`. The WinKeyer… window shows PTT lead / tail too
  (the same `tx_lead_ms`, `tx_tail_ms` as Settings). Wiring: the
  [K1EL WKUSB manual](https://k1elsystems.com/files/WKUSB_Manual_v1.3.pdf). Test: `tools/wk_emu.py com5 log.txt` (a WinKeyer
  on a pty for Wine), `IONOTTY_SHOW_WK=1` opens the window.
- **microHAM** (Settings → Transmit via → microHAM (FSK), the Router's FSK
  port in Box port (FSK); after a patch by Vasilis SV1DPJ): the port is
  opened at 45 (= 45.45) / 50 / 75 / 100 Bd, 5 data bits, 1.5 stop bits, and
  gets Baudot codes about one character ahead of the air; PTT is RTS of the
  same port, with PTT lead / tail (`tx_lead_ms`, `tx_tail_ms`). Polarity is
  set in the Router. Abort purges the port and drops RTS.
- While transmitting, the host gets the text back as `TXM_CHAR`, as from
  MMTTY: with TCI, the sound card and microHAM about one character
  ahead of the air (a logger that waits for it has time to answer),
  with EasyFSK and WinKeyer when the box echoes it. RX text that a decoder
  prints during the TX (C is late) goes to the host after it. ini
  `tx_host_echo=0` turns both off.
- **TCI** (ExpertSDR2/3 and others): one network connection. Receive:
  IonoTTY requests 12 kS/s audio (`AUDIO_START:0`) and decodes it instead
  of the sound card. Transmit: `TRX:0,true,tci;`, then every `TxChrono`
  frame is answered with `TxAudioStream` AFSK (continuous phase, Rev swaps
  the tones), and `TRX:0,false;` at the end. Mode (DIGU/DIGL) and power are
  set in the SDR software. TCI receive and transmit can be used separately.
- **Sound card AFSK** (Settings → Transmit via → Sound card (AFSK), then
  **Sound card…**): the playback device (miniaudio, WASAPI, 48 kS/s) stays
  open and plays silence in RX, so a TX has no opening delay or click. The
  same modulator as TCI (continuous phase, Rev swaps the tones; radio in
  LSB/DIGL). PTT lead / tail (ini `tx_lead_ms`, `tx_tail_ms`, also for TCI)
  are silence with PTT on: no tone before the first stop bit or after the
  last. Level −40…0 dBFS and a **Tune** button (steady mark, 15 s at
  most) for setting ALC. PTT: none (VOX or the logger over CAT), RTS, DTR
  or both on a COM port (opened with handshake off, lines low in RX), or the
  EasyFSK box: `[` keys it, the tones wait for its PA lead + PTT lead, `]`
  after the audio has played out, `\` on abort. PTT drops only after the
  device's buffers have played out. ini: `out_device`, `out_channel`,
  `out_level_db_neg`, `afsk_ptt` (0 none, 1 RTS, 2 DTR, 3 RTS+DTR, 4 EasyFSK),
  `ptt_com`, `out_vac` (Using VAC: a virtual cable holds audio the SDR reads only in TX;
  PTT stays 300 ms longer, also after an abort, which otherwise fades the
  tones and drops PTT after the device has played out). Tests: `IONOTTY_AUDIO_NULL=1` (null output device),
  `IONOTTY_TXRAW=file` (what goes out, raw float32 mono).
- **TCI log >>** in Settings shows connection attempts and errors, the
  WebSocket handshake, commands to and from the server and an audio summary
  every 5 s, with Reconnect, Copy and Clear buttons.
- Text follows the TinyFSK rules: upper case, LTRS/FIGS as needed, FIGS
  repeated after a space (MMTTY compatible), 1.5 stop bits. Characters ITA2
  does not have are skipped.

## Decoder and display details

- Sound card input (WASAPI via miniaudio) at 11 025 S/s, as MMTTY. Channel
  L+R, left or right (SO2R, also via `RXM_SOUNDSOURCE`).
- Any mark and space (also mark above space), 45.45, 50, 75 and 100 Bd,
  shifts 170, 200, 425 and 850 Hz.
- AFC capture ±60 Hz (±20 Hz without AFC), automatic polarity, UOS.
- Layered squelch: prints nothing on noise, a lone carrier or CW. MMTTY SQ
  and squelch level work as well.
- Decoder C: audio is shifted so the pair centre is at 800 Hz at 3200 S/s,
  and every 0.5 s the last 6 s go through the network (about 8 % of one
  AVX2 core). **Decode → C: low CPU** uses 8 s windows every 2 s (about
  4 s delay, 2 % CPU) with the same accuracy on the test sets. Overlaps are
  merged by the IonoSpotter merger. On test set 2 (−6 to −10 dB) C copies
  179/270 calls against 64 for A and B.
- **Logger: A+C / B+C**: live text from A (B), with words from C inserted
  on a line of their own between live words; when the live decoder has been
  silent for 1 s, C flows straight through.
- Spectrum: click on a signal to set the pair centre (off with **View →
  Click in spectrum tunes**); **HAM** (first in the controls bar, or on the
  first decoder pane when the bar is hidden) returns to the mark preset from Settings (915, 1275, 1615, 2125 or your own), shift 170,
  45.45 Bd; **View → Span**
  0–3000 Hz or 250–1000 Hz around the pair, with a zoom FFT (1.3–2.7 Hz per
  bin) for narrow spans; **View → Auto AGC** picks 1–20 dB per division from
  the noise floor and the strongest peak. The full-band spectrum also goes
  to the logger in `arrayFFT`.
- **XY scope**: X is a narrow mark filter, Y a narrow space filter; the
  scale comes from a wide filter over the pair, so mistuning shortens the
  arms. Since 0.11.0 it is drawn like a phosphor screen: the samples are
  upsampled ×8 (smooth curves instead of chords), drawn antialiased, and
  fade over about 0.25 s, so the shapes the trace keeps to stay bright and
  the noise is a faint haze.
- **Always on top** and **Dark mode** (Settings → Audio, TCI, TX…, or the
  View menu; saved in `ionotty.ini` as `always_on_top` and `dark_mode`).
  Dark mode colours the main window, the text panes, Settings, Callsign
  databases and About, and switches at once. The title bar, the menus and
  the menu bar turn dark on Windows 10 (1903 and newer) and 11.
- `--wav file.wav` plays a recording in real time instead of the sound card
  (16-bit PCM, mono or stereo, any sample rate).

## MMTTY interface

Implemented after the MMTTY 1.70 sources (`Main.h`, `Main.cpp`,
github.com/n5ac/mmtty) and the “MMTTY Engine” documentation (hamsoft.ca):

- Registered message `"MMTTY"`. Commands arrive as `wParam` via
  `PostMessage` to the window or `PostThreadMessage`.
- Switches `-r -u -s -t` (remote), `-m` (hidden window), `-h<hex HWND>`,
  `-C<shared memory name>` and `-T<seconds>` (handshake timeout). Others
  (`-f -d -p -n -a -Z`) are accepted and ignored.
- Handshake: `TXM_THREAD`, `TXM_HANDLE` and `TXM_START` repeat every 0.5 s
  until the logger sends `RXM_HANDLE`. Without an answer the program quits
  after 10 s, as MMTTY does.
- Handles `RXM_HANDLE, REQHANDLE, EXIT, PTT, WINPOS, WIDTH, REQPARA,
  SETBAUD, SETMARK, SETSPACE, SETSWITCH (AFC, SQ, Rev, UOS), SETHAM,
  SHOWSETUP, SETVIEW, SETSQLVL, SHOW, SETFIG, SETRESO, SETLPF, UPDATECOM,
  SUSPEND, NOTCH, SETDEFFREQ, SETLENGTH, ENBSHARED, SOUNDSOURCE`. Values this
  decoder does not use (MMTTY filters, view) are stored and returned
  unchanged.
- Sends `TXM_CHAR` (every character including CR/LF), `TXM_LEVEL` (every
  100 ms, squelch << 16 | level 0..1023), `TXM_BAUD, MARK, SPACE, SWITCH,
  VIEW, RESO, LPF, NOTCH, DEFSHIFT, HEIGHT, FIGEVENT` and `TXM_PTTEVENT`.
- Fills the shared memory `COMARRAY` (name `MMTTY`, created by the logger):
  `arrayFFT` (bin i = i·smpFreq/2048 Hz, scale 0 to ~256 as in MMTTY),
  `smpFreq`, `smpDemFreq`, `verMMTTY = "Ver1.70"` and `flagOverflow`.
- When the logger exits without `RXM_EXIT`, IonoTTY notices and quits too.

## Testing without a logger

Transmit can be tried with the **Send** button (View → TX bar). The
emulated logger `testhost.exe` creates the shared memory, starts the
engine, does the handshake, sets parameters, collects `TXM_*` and the
spectrum and finally sends `RXM_EXIT`:

```
testhost.exe ionotty.exe 40 --wav test-6dB.wav
testhost.exe ionotty.exe 40 --broadcast --wav test-6dB.wav   (no -h, handshake via HWND_BROADCAST)
TESTHOST_TX="CQ TEST OK2ZAW K" TESTHOST_TX_AT=4 testhost.exe ionotty.exe 20
```

It prints the received text and `PASS` or `FAIL`. `tools/` contains
emulators of the box (`tinyfsk_emu.py`, on a pty for Wine) and of a TCI
server (`tci_emu.py`, records the transmitted audio to WAV). `WAV-test/`
holds RTTY test recordings with reference text (`tools/gen_testset.py`,
`tools/score.py`).

## Building

Windows, Visual Studio 2022 or VS Code with CMake:

```
cmake -S . -B build
cmake --build build --config Release
```

Cross-compiling from Linux with MinGW-w64 (this is how the released EXE is
built):

```
cmake -S . -B build-win -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_BUILD_TYPE=Release
cmake --build build-win
```

Decoder tests (run anywhere, no sound card needed):

```
cmake -S . -B build && cmake --build build && ctest --test-dir build
```

Decoder C (`third_party/drtty`) builds only with GCC/Clang (MinGW, Linux),
because the weights are embedded with `.incbin`; in Visual Studio it is
switched off automatically. `decode_wav` runs it with `IONOTTY_DEC=C`.

The user guides are built with `python3 tools/build_navod.py --pdf`
(pandoc, headless Chrome, Lora and Montserrat fonts).

## Source layout

- `core/rtty_dec.c`: decoder (from IonoSpotter), plain C without dependencies
- `core/front.c`: audio → complex baseband (mix to pair centre, FIR, decimation)
- `core/spectrum.c`, `core/zoomfft.c`: FFT for the window and `arrayFFT`, zoom FFT
- `core/words.c`: combining repeated words and call suggestions by bit weights; the merged callsign list (SCP, call history, LoTW)
- `core/cty.c`: cty.dat reader, prefix lookup and the “could be a call” check
- `core/tx.c`: text → Baudot (TinyFSK rules) and AFSK modulator
- `core/deep.c`: decoder C, audio → DeepRTTY windows and back to characters
- `win/main.c`: Windows application, MMTTY interface and audio
- `win/mmtty_proto.h`: messages and `COMARRAY` after MMTTY 1.70
- `win/fsk.c`: EasyFSK/TinyFSK on a COM port
- `win/tci.c`: TCI client (WebSocket, RX/TX audio)
- `win/dxlog.c`: text to DXLog over UDP
- `win/testhost.c`: logger stand-in for tests
- `tests/`, `tools/`: offline tests, WAV decoder, test set generator and scorer
- `third_party/drtty/`: DeepRTTY from IonoSpotter unchanged (front end,
  network, merger; `SOURCE` = commit), `compat/` small GLib shim, `glue.c`
  weights and SHA-256
- `third_party/miniaudio.h`: audio (public domain / MIT-0)
- `DXlog/`: DXLog.net windows for IonoTTY and GRITTY (C#, see above)
- `docs/`: user guide HTML/PDF and screenshots
- `SDR-recorder/`: Red Pitaya (HPSDR) multi-band IQ recorder for collecting
  real RTTY traffic to test the decoder (Python, README in English and Czech)

## Licence

GPL-3.0-or-later (`LICENSE`), as IonoSpotter, where the decoder comes from.
The `COMARRAY` layout and message numbers come from MMTTY (LGPL). miniaudio
is public domain / MIT-0. The DeepRTTY code in `third_party/drtty` is from
IonoSpotter (GPL-3.0-or-later). The network weights (`deeprtty.bin`) are by
e04 under the MIT licence, see `third_party/drtty/deeprtty.NOTICE` (also
shipped with the EXE).

## Changelog

- **DXLog windows 1.7.0** (IonoTTY stays 1.4.0): a clicked serial number, zone,
  state/province or time goes into the field where the open contest wants it,
  after the report. Before, a number could overwrite the callsign or the 599.
- **1.4.0:** waterfall and spectrum in DXLog: IonoTTY sends its spectrum to
  the new DXLog window *IonoTTY waterfall* (`DXLogExtWaterfall.dll`) on a UDP
  port of its own (Settings → DXLog waterfall, default 52064, on). DXLog text
  windows 1.6.0: the colour of your own transmitted text can be chosen. The
  Windows zip holds the DXLog windows too (folder `DXLog`).
- **1.3.0:** FSK transmit through the microHAM Router's FSK port (Settings →
  Transmit via → microHAM (FSK), guide chapter 6.9), after a patch by
  Vasilis SV1DPJ; this version of it has not been on a real microHAM
  interface yet. The transmitted text goes back to the logger as `TXM_CHAR`,
  as from MMTTY (`tx_host_echo=0` in `ionotty.ini` turns that off). Pane C
  and its DXLog window show the transmitted text as it goes out; what C
  still prints of the text heard before goes in front of it (in DXLog on a
  line of its own). Settings: Receive from comes first, fields the chosen
  input or output does not use are greyed out.
  Fixed, TCI and sound card: a macro sent during the PTT tail of the one
  before was lost and the logger waited for its echo until Esc, now it goes
  on with PTT still on; the PTT tail runs after Stop / Esc too; after Stop
  over TCI, TRX went off while the SDR still held a rest of the text, which
  went out in the PTT lead of the next transmission. Fixed on all outputs:
  characters the logger still sent after Stop went out at the start of the
  next transmission.
- **1.2.3:** Mark preset 915 Hz (Elecraft K3) in Settings (Windows and
  macOS). The WinKeyer… window has the PTT lead / tail fields too (the same
  values as Settings, sent to the keyer) and explains USOS (sending) against
  UOS (receiving): both can be on, and with USOS off stations using UOS read
  “599 001” as “599 PPQ”. Guide chapter 6.8 links the K1EL WKUSB manual
  for the wiring. Thanks to a WinKeyer user for the test on real hardware
  (1.5 stop bits confirmed).
- **1.2.1:** the input is cut below 300 Hz (Decode → Cut the input below
  300 Hz, `low_cut` in `ionotty.ini`); own anti-alias resampling of the
  sound card, TCI and WAV input, so strong signals leave no ghosts in the
  spectrum; TCI stays connected when other settings change and closes
  cleanly (ExpertSDR2 could go down on the abrupt reconnect); no "RX audio"
  lines in the log when TCI is used for transmit only; the Settings button
  **Sound card…** opens its own window again.
- **1.2.0:** FSK transmit through a K1EL WinKeyer 3.1 or newer (Settings →
  Transmit via → WinKeyer 3.1 (FSK), window WinKeyer…: diddle none / blanks
  / LTRS, 1.5 or 2 stop bits, Reverse, FSKMAP, USOS; PTT lead / tail from
  Settings). Host mode with a version check, RTTY mode with echo of the
  keyed characters, text paced by the echo and XOFF, end of TX by the BUSY
  bit, Stop / Esc clears the keyer's buffer and aborts at once. The port
  field is now “Box port (FSK)”, shared by EasyFSK and WinKeyer.
  `tools/wk_emu.py`: a WinKeyer emulator for tests under Wine.
- **1.1.0:** AFSK from a sound card (Settings → Transmit via → Sound card
  (AFSK), window Sound card…: output device, channel, level, Tune; PTT by
  COM RTS/DTR, none (VOX / logger) or an EasyFSK box as PTT/PA sequencer;
  Using VAC keeps PTT 300 ms longer for a virtual cable into an SDR). TX
  lead/tail are silence with PTT on (TCI and sound card, 30 ms at least),
  no carrier before or after the text; Stop/Esc cuts the tones at once and
  drops PTT once the buffer has played out; over TCI, TRX goes off only
  after the SDR has played out its buffer (no rest of the text at the start
  of the next transmission). The spectrum, waterfall, zoom and XY scope
  show the transmitted signal (TCI and sound card: the audio that goes out;
  EasyFSK: the same text modulated alongside for the display) on a scale of
  its own, 10 dB/div; the receive floor and AGC come back after.
- **1.0.1:** decoder C prints its text sooner: about 0.9 s after the
  signal instead of 1.5 s (6-s windows every 0.25 s, edge guard 0.25 s;
  test sets: same copy on set1, CER 14.0 → 14.4 % on the hard set2, the
  same calls). C now takes about 15 % of a core instead of 8 %; C: low CPU
  stays at about 2 %.
- **1.0.0:** decoder C reads call-like words again with the callsign list
  (MASTER.SCP / call history) and the calls already copied twice on the
  channel, by the network's own CTC likelihood (Decode → C: read calls with
  the callsign list; contest recordings: +4..13 % calls right, −17..36 %
  wrong); Stereo RX: two antennas on L and R of one radio combined before
  the decoders (Settings → Stereo RX…, `docs/STEREO-RX.md`) with LED bars
  for SNR and gain; Gold theme (light and dark, on by default) and View →
  Waterfall colours.
  2026-12-17 rebuild (still 1.0.0): a CR without LF starts a new line in
  the DXLog window too, so QTC lines no longer run together.
- **0.13.0:** Settings → EasyFSK… sets the box's FSK polarity and PTT / PA
  lead and tail times (firmware 2.2.0+) and shows what the box reports;
  IonoTTY reads the box's configuration and sends a value only when it
  differs.
- **0.12.0:** the spectrum and waterfall turn round in LSB / DIGL like the
  radio's panorama (View → Spectrum direction: Auto from the TCI mode,
  Normal, Mirrored); optional RF kHz row under the audio scale (VFO and
  mode over TCI); version number in the title bar; View → Colour letters
  by confidence turns the confidence colours off.
- **0.11.0:** Always on top and Dark mode (Settings and View menu); XY
  scope drawn like a phosphor screen (smooth antialiased trace that fades);
  draggable splitters for the spectrum's height and the decoder panes' sizes;
  mark presets 1275 / 1615 / 2125 or own, HAM button, View → Click in
  spectrum tunes; the controls bar's toggles as coloured buttons; pause /
  play on each decoder pane (text held, then written out); application
  icon (spectrum with mark/space peaks over a waterfall).
- **0.10.0:** callsign databases (Settings → Callsign databases…):
  MASTER.SCP, cty.dat prefix check, ARRL LoTW users and an N1MM call
  history file, merged for the call suggestions; download buttons and an
  offer to update old files at start-up. “Get SCP” is now “Get DB”.
- **0.9.0:** per-decoder UDP output (C, A, B each on its own port);
  DeepRTTY (C) is the default logger decoder, once also for older settings;
  when C cannot run, the logger gets A.
- **0.8.5:** own About window with clickable links (web and e-mail).
- **0.8.4:** new text in Help → About.
- **0.8.3:** name “IonoTTY by OK2ZAW” in the window title, Settings and About.
- **0.8.2:** Logger A+C / B+C: C text goes out word by word, not only after
  a whole line or 60 characters; when the live decoder is silent for 1 s, C
  flows straight through. Warning in the Settings log when decoder C cannot
  keep up on this PC.
- **0.8.1:** DXLog UDP: a batch is also sent after every space, the 150 ms
  timer runs from the first character in the batch.
- **0.8.0:** decoded text to the DXLog “Ext RTTY decoder” window over UDP
  (`HELLO`/`TXT`/`CALL`/`CLR`, default 127.0.0.1:52060), settings in
  Settings, double-click on a call = `CALL`.
- **0.7.1:** TCI fix: float32 is 3 in TCI (4 is float64). IonoTTY used to
  accept RX audio only with 4, so real ExpertSDR audio was dropped, and
  labelled TX audio as 4. Now accepts int16/int24/int32/float32/float64 and
  mono. 3 s connect timeout. Expandable TCI log in Settings.
- **0.7.0:** compact window: TX bar and Controls bar only via View,
  mark/shift/speed in Settings, Decode menu (C, A, B), pane order C, A, B,
  window down to 300 × 200, status in the title.
- **0.6.1:** faster C (6 s windows every 0.5 s, ~1.5 s delay, same
  accuracy), C: low CPU, Logger A+C and B+C, per-pane font size (A−/A+).
- **0.6.0:** third decoder C (DeepRTTY from IonoSpotter), third pane,
  Logger A/B/C.
- **0.5.5:** zoom FFT for narrow spans: 2–4× finer spectrum and waterfall.
- **0.5.4:** Clear button above each decoder pane.
- **0.5.3:** spectrum Auto AGC (1–20 dB/div from noise and signal),
  waterfall with a firmer colour range.
- **0.5.2:** menus (File, View, Settings, Help); audio, TCI and TX settings
  in their own window; waterfall below the spectrum; display span centred
  on the RTTY pair.
- **0.5.1:** new spectrum (smoothing, fill, dB grid, M/S bands), optional
  waterfall and MMTTY-style XY tuning scope.
- **0.5.0:** transmit: EasyFSK/TinyFSK over a COM port, AFSK over TCI,
  receive over TCI, logger control via `RXM_PTT`/`RXM_CHAR` as with MMTTY.
  Tested with an emulated box and TCI server under Wine.
- **0.4.1:** program renamed to **IonoTTY** (formerly RTTYX): `ionotty.exe`,
  `ionotty.ini` (old `rttyx.ini` is taken over), `IONOTTY_*` variables.
- **0.4.0:** two decoders side by side (A and B), stricter SCP suggestions
  (only 1 weakly received character may change, length ≥ 4, repeated word
  is trusted). Test sets: set 1 A 195, B 178, either 204 of 220 calls;
  set 2 A 64, B 64, either 80 of 270; flutter +10 dB A 3/10, B 8/10.
- **0.3.0:** character colour by confidence, per-tone SNR decisions
  (Rice/Rayleigh likelihood instead of ATC), confidence squelch,
  MASTER.SCP call suggestions as blue `(CALL)`. Set 1 166 → 195 of 220,
  set 2 58 → 64 of 270.
- **0.2.0:** tuned mode, soft character sync with a flywheel, quality and
  presence squelch. Set 1 158 → 166 of 220, set 2 31 → 58 of 270.
- **0.1.1:** AFC capture ±60 Hz instead of ±120 Hz; tools `decode_wav`,
  `gen_testset.py` and `score.py`.

Contact and feedback: honza@ok2zaw.com · VY73 Jan OK2ZAW
