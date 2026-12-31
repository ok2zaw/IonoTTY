# IonoTTY by OK2ZAW: user guide

Program version 1.4.0. This guide describes what IonoTTY can do and how to
connect it to a logger and a radio. At the end it shows what the
communication with the DXLog windows and with the EasyFSK/TinyFSK box looks
like.

Other languages: [Čeština](NAVOD.md) · [Deutsch](ANLEITUNG.md)

**New in 1.4.0:**

- **Waterfall and spectrum in DXLog** (chapter 6.4): the new window *IonoTTY
  waterfall* shows IonoTTY's spectrum inside DXLog. Switched in Settings →
  DXLog waterfall (on by default, UDP port 52064).
- **DXLog text windows 1.6.0**: the colour of your own transmitted text can
  be chosen in the right-click menu.
- The Windows zip holds the DXLog windows too (folder `DXLog`).

**New in 1.3.0:**

- **FSK transmit through microHAM** (Settings → Transmit via → microHAM
  (FSK), chapter 6.9): FSK and PTT through the microHAM Router's virtual
  port. After a patch by Vasilis SV1DPJ.
- **The logger gets the transmitted text back** character by character, as
  from MMTTY. Pane C and its DXLog window show it as it goes out too.
- **A macro sent during the PTT tail** continues the transmission before it.
  Over TCI and the sound card it used to get lost, and the logger waited
  until Esc.
- **The PTT tail runs after Stop / Esc too** (TCI and sound card): the tones
  end at once and PTT stays on in silence for the time set. The rest of the
  stopped text no longer goes out at the start of the next transmission.
- **Settings**: Receive from comes first, and fields that the chosen input
  or output does not use are greyed out.

**New in 1.2.3:**

- **Mark 915 Hz** (Elecraft K3) in the preset list.
- The **WinKeyer…** window has the **PTT lead / tail** fields too (the same
  values as in Settings) and explains USOS (sending) against UOS
  (receiving).
- Chapter 6.8 links the K1EL manual for the wiring.

**New in 1.2.1:**

- **The input is cut below 300 Hz** (Decode → Cut the input below 300 Hz, on
  by default): hum and rumble below the voice band disturb neither the
  spectrum nor the decoders.
- **Cleaner resampling of the input** from the sound card, TCI and WAV
  files: strong stations no longer leave ghosts in the spectrum.
- **TCI stays connected** when other settings change, and disconnects
  properly. The abrupt disconnect and reconnect could bring ExpertSDR2 down.
- With TCI used for transmit only, the log no longer reports silent RX audio.
- Fixed: the **Sound card…** button in Settings opened the WinKeyer window.

**New in 1.2.0:**

- **FSK transmit through a WinKeyer 3.1** (Settings → Transmit via →
  WinKeyer 3.1 (FSK), window WinKeyer…): a K1EL WinKeyer with firmware 3.1
  or newer keys FSK and PTT itself, IonoTTY sends it the text. Diddle, stop
  bits, Reverse, FSKMAP, USOS; the keyed characters are echoed, Stop / Esc
  cuts at once (chapter 6.8). The port field is now **Box port (FSK)**,
  for the EasyFSK box and the WinKeyer alike.

**New in 1.1.0:**

- **AFSK from a sound card** (Settings → Transmit via → Sound card (AFSK),
  window Sound card…): output device and channel, level, Tune, PTT by COM
  RTS / DTR, VOX / the logger, or an EasyFSK box as PTT and PA sequencer,
  and **Using VAC** for a virtual cable into an SDR (chapter 6.7).
- **TX lead and tail as silence with PTT on** (TCI and sound card): no
  carrier before or after the text, 30 ms at least. Stop / Esc cuts the
  tones at once and drops PTT once the buffer has played out; over TCI the
  TRX goes off only after the SDR's buffer has played out, so no rest of
  the text leaks into the next transmission.
- **Your own signal on the spectrum and waterfall** while transmitting
  (View → Show the TX signal in spectrum and waterfall, on by default):
  TCI, sound card and EasyFSK, on a scale of its own (10 dB/div); the
  receive AGC comes back after.

**New in 1.0.1:**

- **Decoder C prints sooner**: the text is about 1 s late instead of 1.5 s.
  The copy on the test recordings is almost the same; CPU load is about
  15 % of a core instead of 8 % (C: low CPU stays at 2 %).

**New in 1.0.0:**

- **Decoder C reads calls with the callsign list** (Decode → C: read calls
  with the callsign list, on by default): on contest recordings 4–13 % more
  calls copied right and 17–36 % fewer wrong ones.
- **Stereo RX**: two antennas on the left and right channel of one radio
  (Settings → Stereo RX…, see the Settings menu chapter), with LED bars for
  SNR and gain.
- **Gold theme** (on by default) in light and dark mode, and **waterfall
  colours** (View → Waterfall colours).

**New in 0.13.0** (details in chapter 6.5):

- **EasyFSK box settings** (Settings → EasyFSK…): FSK polarity and the PTT
  and PA lead / tail times, and what the box reports.

**New in 0.12.0** (details in the View menu chapter):

- **Spectrum in LSB / DIGL** turns round like the radio's panorama (View →
  Spectrum direction; Auto from the TCI mode, or by hand).
- **RF frequencies** under the audio scale (View → RF frequencies under the
  audio scale), VFO and mode read over TCI.
- The version number is in the window's title bar.
- Colouring letters by confidence can be turned off (View → Colour
  letters by confidence).

**New in 0.11.0** (details in chapters 3 and 4):

- **Dark mode** and **Always on top**, in Settings and in the View menu.
- The **XY scope** is drawn like an oscilloscope screen.
- **Pane sizes**: splitters under the spectrum and between the decoder
  panes, View → Reset pane sizes.
- **Mark presets** 915 (Elecraft K3) / 1275 / 1615 / 2125 or your own value in Settings.
- **HAM** button returns the tuning to the preset (in the Controls bar, or
  on the first decoder pane).
- **View → Click in spectrum tunes** turns tuning by a click off.
- The **Controls bar** has coloured buttons instead of check boxes.
- **Pause** on each decoder pane: the text stops and is written out on
  Play.

## 1. What IonoTTY is

IonoTTY is an RTTY decoder and terminal for Windows. To the outside it
behaves like **MMTTY**, so contest loggers (N1MM Logger+, DXLog) can start
and control it in place of MMTTY. On top of that it adds:

- three decoders at once (C: DeepRTTY, A: ML, B: ATC + Bayes),
- FSK transmit through the **EasyFSK, EasyFSK PLUS and TinyFSK** boxes, or
  AFSK through **TCI** (ExpertSDR) or a **sound card** (PTT by RTS/DTR, VOX,
  the logger or an EasyFSK box),
- receive from a sound card or through TCI,
- sending text to its own **“Ext RTTY decoder” window in DXLog** (UDP).

The decoders are based on the IonoSpotter project by Dan OK1HRA
(https://ok1hra.github.io/ionospotter/). The DeepRTTY neural network is by
e04. The licence is GPL-3.0-or-later, the network weights are MIT (file
`deeprtty.NOTICE`).

## 2. Installation

1. Unzip `ionotty-X.Y.Z-win64.zip` into its own folder, e.g. `C:\IonoTTY\`.
2. Run `ionotty.exe`. Nothing gets installed and no extra libraries are
   needed.
3. Settings are stored in `ionotty.ini` next to the EXE. This also holds
   when you rename the EXE (e.g. to `mmtty.exe` for DXLog).
4. At the first start IonoTTY asks whether to download the callsign
   databases (MASTER.SCP and cty.dat) for call suggestions. The files are
   saved next to the EXE. Which databases are used is set in
   **Settings → Callsign databases…** (chapter 4).

For SO2R run two copies from different folders: one with the Left channel
and the other with the Right channel.

## 3. Main window

**Wide window:** spectrum with waterfall (View → Span 700 Hz), XY on the
right and the three decoder panes side by side. The text comes from a test
recording received over TCI.

![IonoTTY, wide window](docs/okno-siroke.png)

**Narrow window:** the same window made narrow and tall, for example next to
the logger. The decoder panes are stacked and the spectrum gets smaller.

<img src="docs/okno-uzke.png" alt="IonoTTY, narrow window" width="300">

**Dark mode** (Settings → Dark mode, since 0.11.0):

![IonoTTY, dark mode](docs/okno-tmave.png)

From top to bottom:

- **Menu**: File, View, Decode, Settings, Help.
- **Spectrum** with mark (M) and space (S) marked. **Click on a signal** to
  set the centre of the pair. The scale is shown top right (e.g.
  “AGC 2 dB/div”).
- **XY scope** to the right of the spectrum, as in MMTTY. A tuned signal
  draws a cross “+”, mistuning shortens the arms. Since 0.11.0 it is drawn
  like an oscilloscope screen: a smooth antialiased trace that glows for
  about 0.25 s. The shapes the trace keeps to are bright, noise is only a
  faint haze.
- **Waterfall** below the spectrum (View → Waterfall).
- **Decoder panes** in the order C, A, B. Above each is a label and the
  buttons **pause** (two vertical bars), **A−** / **A+** (font size) and **Clear** (clears
  that pane). **Pause** (since 0.11.0): the pane's text stops so you can
  look something up, and the button turns amber with ▶. Decoding goes on
  into a buffer, and the text still goes to the logger and over UDP. A
  click on ▶ writes the held text out and the pane runs again.
- **HAM** returns to the mark set in Settings (the preset), shift 170 and
  45.45 Bd, undoing a click in the spectrum (since 0.11.0). It is the first
  button of the Controls bar; with the bar hidden it is on the first
  decoder pane.
- **Window title** shows the status: COPY, SNR, AFC and so on.

The window can be shrunk down to 300 × 200 pixels. In a narrow window the
decoders are stacked.

**Pane sizes** (since 0.11.0): between the spectrum and the decoders, and
between the decoder panes, there is a splitter (two short lines). Grab it
with the mouse and drag: under the spectrum it sets the spectrum's height
(kept separately with and without the waterfall), between the decoders the
height (stacked) or width (side by side) of the two panes. The sizes are
saved in `ionotty.ini`. A double click on a splitter returns it to the
automatic size; View → Reset pane sizes resets them all.

The colour of a character shows how sure the decoder is: black is a sure
character, grey an unsure one. **A blue call in brackets** (e.g.
`(OK2ZAW)`) is a suggestion from the merged callsign databases (MASTER.SCP, LoTW, call history). Transmitted text is shown in
brown in every pane (A, B and C) as it goes out; words that C still prints during
the transmission go in before it in pane C. It also goes to the DXLog windows (1.5.0 or later), in its own colour.

**Double-clicking a call** in any pane sends it to the DXLog window
(`CALL|…`, see chapter 8).

## 4. Menus and functions

### File
- **Exit**: quits the program (settings are saved).

### View
- **Waterfall**: waterfall below the spectrum.
- **Span**: spectrum width. The whole band 0–3000 Hz, or 250, 350, 400,
  500, 600, 700 or 1000 Hz centred between mark and space. Narrower spans
  use a finer “zoom” FFT (1.3–2.7 Hz per bin).
- **Auto AGC**: spectrum scale from the noise floor and the strongest signal
  (1, 2, 3, 5, 10 or 20 dB per division), so weak signals are visible.
  Without AGC it is a fixed 10 dB per division.
- **Spectrum**: hides the spectrum (only the text panes remain).
- **TX bar**: row for manual transmit: text, **Send**, **Stop** and status.
- **Controls bar**: row with HAM, AFC, Rev, UOS, SQ, WF, SCP and the Logger
  choice. The toggles are coloured buttons: filled when on, grey when off
  (since 0.11.0). When the bar is hidden, these controls are in the
  Settings window.
- **Reset pane sizes**: the spectrum's height and the decoder panes' sizes
  back to automatic (since 0.11.0).
- **Click in spectrum tunes**: a click in the spectrum changes the
  frequency. Off, the spectrum only shows and cannot be retuned by mistake
  (since 0.11.0).
- **Cut the input below 300 Hz** (Decode menu, on by default): hum, rumble
  and DC steps below 300 Hz are removed ahead of the decoders and the
  spectrum. `low_cut=250` in `ionotty.ini` sets another limit (0 = off).
  For low tones the limit moves down by itself.
- **Show the TX signal in spectrum and waterfall** (on by default): while
  transmitting, the spectrum, waterfall, zoom and XY scope show what you
  send instead of the (usually muted) receiver; "TX signal" at the top
  right. With TCI and the sound card (AFSK, Tune too) it is the very audio
  that goes out. With the EasyFSK box, which keys FSK itself, IonoTTY
  modulates the same text alongside for the display only (after the box's
  PA + PTT lead). The scale and noise floor stay as in receive.
- **Spectrum direction**: in LSB / DIGL the radio's audio is mirrored
  against RF (higher on the band = lower tone). **Auto** (default) flips
  the spectrum and waterfall when TCI reports LSB or DIGL, so they look like
  the radio's panorama; "LSB mirrored" then shows top right. With a sound
  card and no TCI pick **Mirrored** by hand; **Normal** is plain 0–3 kHz
  left to right. The scale stays in audio Hz; decoding is not affected.
- **RF frequencies under the audio scale (TCI)**: adds a green row with
  the real frequency in kHz under the audio Hz (VFO − tone in LSB/DIGL,
  VFO + tone in USB/DIGU). VFO and mode come from TCI; without TCI the row
  is not shown.
- **Colour letters by confidence**: received letters coloured by how sure
  the decoder is (black sure, amber, red, grey a guess). Off, all text is
  black (light in dark mode); applies to newly received text.
- **Clear text**: clears all panes.
- **Always on top**: the IonoTTY window stays on top of all other windows
  (same as in Settings).
- **Dark mode**: dark colours (same as in Settings).
- **Gold theme**: gold colours (buttons, toggles, spectrum, waterfall) in
  light and dark mode; off = the original blue colours. Same as in Settings.
- **Waterfall colours**: as the theme, Classic (blue), Gold, Grey, Inferno,
  Viridis, Green phosphor, Ocean.

### Decode
- **C: DeepRTTY (neural)**: neural network. Best on weak and disturbed
  signals, but only 45.45 Bd / 170 Hz, and the text is about 1 s late.
- **A: ML decoder**: strong in noise, QRM and slow fading.
- **B: ATC + Bayes decoder**: strong in flutter and multipath.
- **C: low CPU**: C runs less often. Delay is about 4 s, CPU load about 2 %
  instead of 15 %. Good for slower PCs. When C cannot keep up on your PC, a
  warning appears in the log in Settings.
- **C: read calls with the callsign list** (on by default): when C reads a
  word that looks like a call but is not in the callsign list (MASTER.SCP,
  call history) and has not appeared twice on the channel yet, it compares
  it with similar calls (at most 2 characters different). If the network,
  by its own probabilities, rates a listed call almost as high as what it
  read, the listed call is printed. A clearly read word is never overridden
  by the list. On contest recordings: 4–13 % more calls copied right,
  17–36 % fewer wrong ones.

A decoder that is switched off disappears together with its pane.

### Settings → Audio, TCI, TX…

| Item | Meaning |
|---|---|
| Receive from | Sound card or TCI |
| Audio input | sound card for receive; greyed out with TCI |
| Channel | L+R, Left, Right (SO2R) or Stereo RX (two antennas, see below); greyed out with TCI |
| Transmit via | Off (receive only), TCI (AFSK), EasyFSK / TinyFSK, or Sound card (AFSK). The **Sound card…** button opens the AFSK settings (section 6.7) |
| Box port (FSK) | COM port of the EasyFSK box or the WinKeyer, or the FSK port of the microHAM Router |
| TCI server | address and port, default `localhost:40001` |
| TCI log >> | opens the diagnostic log (TCI, DXLog UDP, decoder C warnings), with Reconnect, Copy and Clear buttons |
| PTT lead / tail ms | AFSK (TCI and sound card): silence with PTT on before the first tone and after the last. The radio switches and settles without RF; no carrier before or after the text (default 150 / 50 ms, 30 ms at least) |
| Mark / shift / baud, HAM | Mark is the preset: pick 915, 1275, 1615 or 2125, or type your own. HAM (and the HAM button on the first decoder pane) sets preset / 170 / 45.45 |
| DXLog UDP | Send text (on/off), IP address and port of the DXLog window |
| Per decoder UDP | C, A, B: each decoder sends its own text to its own port (default 52061, 52062, 52063, off) |
| DXLog waterfall | sends the spectrum to the “IonoTTY waterfall” window in DXLog (section 6.4), to the DXLog UDP address and its own port (default 52064, on) |
| AFC, Rev, UOS, SQ, WF | are here when the Controls bar is hidden |
| SCP, -> logger, Get DB | call suggestions on/off; “-> logger” also sends them to the logger; Get DB downloads the enabled databases |
| Logger: A / B / C / A+C / B+C | which pane’s text goes to the logger |
| Always on top | the IonoTTY window stays on top, nothing covers it (since 0.11.0) |
| Dark mode | dark colours: main window, text panes, Settings, databases, About. Switches at once. The title bar and the menus turn dark on Windows 10 (1903 and newer) and 11 (since 0.11.0) |
| Gold theme | gold colours in light and dark mode (since 1.0.0, on by default) |

Short explanation of the switches:

- **AFC**: pulls in a signal up to ±60 Hz from the set frequency.
- **Rev**: swaps mark and space. IonoTTY also detects the polarity by
  itself.
- **UOS**: unshift on space, returns to letters after a space.
- **SQ**: squelch as in MMTTY. The level is set by the logger.

### Settings → Callsign databases… (since 0.10.0)

Where the blue call suggestions `(CALL)` come from. Each source can be
switched on separately; the enabled lists are merged into one.

<img src="docs/databaze.png" alt="Callsign databases window" width="460">

| Source | What it does | From |
|---|---|---|
| **MASTER.SCP** | calls from contest logs of the last 2 years (about 50,000) | supercheckpartial.com, new release twice a week |
| **cty.dat** | prefix check: could the word read be a call at all (shape and an existing prefix)? If so, IonoTTY is more careful about “correcting” it, as it may be a real station missing from the lists | country-files.com (AD1C) |
| **LoTW users** | ARRL LoTW users who uploaded QSOs within the last N days (default 730). A large list including non-contesters, so it weighs less than SCP | lotw.arrl.org, weekly |
| **Call history** | a file for one contest in N1MM format (e.g. `CQWWRTTY.txt`), pick it with **Browse…** | N1MM+ website → Downloads → Call History Files |

- **Download** gets one file, **Download all enabled** all enabled ones. The
  files are saved next to the EXE (`MASTER.SCP`, `cty.dat`,
  `lotw-user-activity.csv`). If a download fails, the old file stays.
- **At start, offer to download files older than N days**: at start-up
  IonoTTY asks whether to download enabled files that are missing or older
  than N days (default 7).
- Under each source: the number of calls read and the file date; at the
  bottom the total after merging.
- **Settings → Download callsign databases** and the **Get DB** button
  download all enabled sources.
- Defaults: MASTER.SCP and cty.dat on, LoTW and call history off.

### Settings → Stereo RX (two antennas)…

Two antennas into two receivers **on one clock** (one oscillator, e.g. a
TRX‑DUO / Red Pitaya with two ADCs): antenna A on the left channel, B on the
right. IonoTTY combines them with one complex weight per antenna before the
decoders, so decoders A, B and C and the spectrum get one better signal. The
method is IonoSpotter's two-antenna phasing (OK1HRA).

<img src="docs/stereo-rx.png" alt="The Stereo RX window" width="680">

- Switch it on in **Settings → Channel: Stereo RX** (or the tick box in the
  window). Works with the sound card and with TCI, as long as the left and
  right channels carry the two antennas.
- **Mode**:
  - **Auto** (recommended): adds the antennas for the best SNR (MRC) and,
    when the noise on both is one coherent source (local QRN), puts a null
    on it. Never worse than the better antenna alone.
  - **MRC**: adding only, never a null.
  - **Null a signal**: takes out the signal at the given frequency (width in
    Hz); easiest by **right-clicking it in the spectrum** → *null the signal
    at …*. The nulled signal is marked red in the spectrum.
  - **Manual**: sliders for B's phase against A and the B / A ratio, like an
    analogue phasing unit. Moving a slider switches to Manual.
  - **A + B**, **Antenna A only**, **Antenna B only**: for comparison.
  - **Null the stronger station on the pair**: when a stronger station from
    another direction sits on our frequency, this nulls it and leaves the
    weaker one (also in the spectrum's right-click menu).
- Meters: SNR on A, on B and at the output, the gain over the better
  antenna, what is in use (both / A / B), the noise coherence and B's weight
  against A, also as an arrow (phasor). The status line shows the gain too.
- **LED bars** SNR A, SNR B, SNR out and Gain: SNR −6 to +42 dB in 2 dB
  steps (red below 6 dB, amber 6–12 dB, green above 12 dB); Gain −6 to
  +12 dB from the white 0 dB mark (green to the right = combining helps,
  red to the left). One segment holds the peak for 2 s. SNR out and Gain
  light only while a station is on the pair.
- **Hold weight** copies the weight in use into Manual.
- **Averaging**: the estimates' time constant (default 1 s).
- Two separate sound cards each have their own clock and the phase between
  them turns; Auto notices and stays on the better antenna. One stereo input
  is best.
- Settings live in `ionotty.ini` (`div_mode`, `div_phase`, `div_ratio`,
  `div_null_hz`, `div_null_bw`, `div_tc`). Details and measurements:
  `docs/STEREO-RX.md`.

### Help
- **About**: version, (clickable) links and contact.

## 5. The “Logger” choice: which text goes out

The same text goes to the logger over the MMTTY interface and to the DXLog
window over UDP.

- **C** (the default, since 0.9.0 also for older settings): text from DeepRTTY. It flows
  smoothly, a few characters every half second.
- **A** or **B**: text of that decoder, character by character.
- **A+C**, **B+C**: live text from A (B), with words from C inserted
  between its words on a line of their own. When the live decoder has been
  silent for more than 1 s, the C text flows straight through.

When C cannot run (switched off, or set to anything other than 45.45 Bd /
170 Hz), the logger gets the text from A instead of C.

**Output from every decoder (since 0.9.0):** in Settings → **Per decoder
UDP** each decoder can send its own text to its own UDP port, independently
of the Logger choice. Another window can connect to each port, typically
another “Ext RTTY decoder” window in DXLog. The format is the same as for the
main output (`HELLO|IonoTTY 0.9.0 C`, `TXT|…`, `CALL|…`, `CLR|`); the IP
address is shared with DXLog UDP. Default ports: C 52061, A 52062, B 52063.

> [!TIP]
> For smooth text choose **C**. A+C is useful when you want to see the fast
> A and at the same time the more accurate copy from C.

## 6. Ways to connect

### 6.1 Receive only, no logger
Audio from the radio goes into the sound card, you run IonoTTY on its own
and read the decoded text in its panes. Manual transmit works through
View → TX bar.

### 6.2 N1MM Logger+ (in place of MMTTY)
1. *Config > Configure Ports, Mode Control, Winkey, etc.*, tab
   *Digital Modes*: enter `C:\IonoTTY\ionotty.exe` as the MMTTY path.
2. *Window > Digital Interface*, there *Interface > MMTTY*.
3. N1MM starts IonoTTY and controls it: it sets mark/space/speed and
   receives the text, the spectrum and the signal level. N1MM macros
   transmit through IonoTTY.

![IonoTTY as the N1MM Logger+ decoder (IonoTTY on the left, N1MM windows on the right)](docs/n1mm.png)

### 6.3 DXLog (in place of MMTTY)
1. **Rename `ionotty.exe` to `mmtty.exe`.** Without that DXLog will not use
   it as its main decoder.
2. *Options > RTTY Configuration*: choose MMTTY as the decoder and enter
   the path to `mmtty.exe`.
3. Open the decoder window from the *Windows* menu.

![IonoTTY with DXLog: IonoTTY and GRITTY at the top, DXLog windows below including “Ext RTTY decoder (IonoTTY)”](docs/dxlog.png)

### 6.4 DXLog + “Ext RTTY decoder” window (UDP)
This window (a Custom Form DLL from the `DXlog/` folder in the repository)
shows the text from IonoTTY, and clicking a call copies it into the log
entry line.

1. Install the DLL as described in `DXlog/docs/INSTALL.md`.
2. In DXLog open *Custom → Ext RTTY decoder*.
3. In IonoTTY: Settings → DXLog UDP → **Send text** on, IP `127.0.0.1`,
   port `52060`.
4. The port must match the one in `%APPDATA%\DXLog.net\ExtDecoder.ini`
   (`port=52060`). For DXLog on another PC enter that PC’s IP address.

Right-clicking a call that is not in MASTER.SCP offers similar calls from
MASTER.SCP at the top of the menu; the chosen one goes into the log entry
line.

**Waterfall and spectrum in DXLog:** a separate window from its own DLL
(`DXLogExtWaterfall.dll`), in DXLog *Custom → IonoTTY waterfall*. It shows
the same range as the spectrum in IonoTTY, with the mark and space markers,
and your own signal while transmitting. Right-click: waterfall, spectrum or
both, colours, brightness, contrast, refresh rate (choose a slower one over
remote desktop) and the UDP port. The wheel changes the brightness, Ctrl +
wheel the contrast; drag the scale between spectrum and waterfall to move
the border. In IonoTTY, Settings → DXLog waterfall → **Send spectrum** must
be on.

<img src="docs/dxlog-spektrum.png" alt="IonoTTY waterfall window in DXLog: the own signal while transmitting" width="427">

<img src="docs/dxlog-call.png" alt="Ext RTTY decoder window: callsign suggestions after right-clicking a call" width="460">

This window can be used next to the DXLog main decoder, or without it.

To see the text of every decoder separately in DXLog, turn on **Per decoder
UDP** in IonoTTY (C 52061, A 52062, B 52063) and connect a window to each
port.

### 6.5 FSK transmit through EasyFSK / TinyFSK / EasyFSK PLUS
1. Connect the box over USB. It keys the radio’s FSK and PTT by itself.
2. Settings → Transmit via: **EasyFSK / TinyFSK**, Box port (FSK): its COM
   port.
3. The logger must not have this COM port open (neither CAT nor PTT).
4. The logger transmits as it would with MMTTY. IonoTTY sends the text to
   the box, and the box itself does Baudot, timing, FSK, PTT and the PA
   sequencer.
5. The **EasyFSK…** button beside the port (or Settings → EasyFSK box…)
   opens the box’s settings: FSK polarity (mark = HIGH / LOW) and the PTT
   lead / tail and PA lead / tail times in ms. The top shows what the box
   reports now (firmware version, speed, polarity, times). **Read from box**
   puts the box’s values into the fields, **Write to box** saves them and
   sends them to the box. An empty field leaves the box’s own value. The
   box keeps the values in its EEPROM; when a box with other values
   connects, IonoTTY sets them again. The speed follows the RTTY speed
   (45.45 / 50 / 75 Bd). PTT / PA times need firmware 2.2.0 or newer.

### 6.6 SDR over TCI (ExpertSDR2/3 and others)
1. Enable the TCI server in the SDR software (default port 40001).
2. Settings → Receive from: **TCI** (audio from the SDR instead of the
   sound card), and/or Transmit via: **TCI (AFSK)**.
3. TCI server: `localhost:40001`, or the IP address of the PC running the
   SDR.
4. Set the mode (DIGU/DIGL) and power in the SDR software.
5. If the connection fails, open **TCI log >>**. It shows the connection
   error, the commands and an audio summary every 5 s.

Receive and transmit over TCI can also be used separately, for example
receive from the sound card and transmit over TCI.

### 6.7 AFSK from a sound card
1. Put the radio in **LSB** (DIGL, LSB-D or DATA-L, depending on the radio).
   It transmits on the receive tones: mark 2125, space 2295 Hz (or another
   preset). High tones are better: their harmonics fall outside the SSB
   filter. To transmit in USB, switch on **Rev** (it turns receive and
   transmit, as in MMTTY).
2. Settings → Transmit via: **Sound card (AFSK)**, then the **Sound card…**
   button beside it (or Settings → Sound card AFSK…).
3. **Audio output**: the radio's sound card (USB codec or interface).
   **Channel**: both sides, or left / right only.
4. **PTT**:
   - **None**: the radio's VOX, or the logger keys PTT. N1MM: Configurer →
     Hardware → the radio's port → Set → *PTT via Radio Command Digital Mode*.
   - **COM port RTS / DTR / RTS + DTR**: the radio's second virtual COM port
     (e.g. Yaesu FTdx101 “Standard”, Kenwood TS-890) or a USB-serial
     interface. The logger must not have the port open. Icom (IC-7300,
     IC-7610) has one COM port only, held by the logger for CAT: let the
     logger key PTT there.
   - **EasyFSK / TinyFSK box (PTT + PA)**: the box only keys PTT and the PA
     sequencer. Its port is in Settings (Box port (FSK)), the PTT / PA times in
     the EasyFSK window. The tones start after the box's PA lead + PTT lead.
     The box's FSK output need not be connected.
5. **Level** and **Tune**: Tune sends a steady mark (15 s at most). Set the
   level so that the radio shows no ALC, and the power with the radio's
   power control. In Windows, turn off sound effects (enhancements) on this
   output and keep its volume fixed.
6. Silence with PTT on before and after the tones: Settings (PTT lead / tail
   ms). The tone starts with one stop bit (1.5 bits of mark) and ends with
   the last stop bit.
7. PTT drops only once the buffered audio has played out (usually
   50–100 ms), so the last character is not cut. Stop, or Esc in the
   logger, cuts the tones at once; PTT stays on for the PTT tail and until
   the buffers have played out.
8. **Using VAC (PTT +300 ms)**: tick it when the audio goes through a
   virtual cable (VAC) into an SDR. The SDR reads the cable only in TX, so
   the end of the text would stay in it after PTT drops and go out at the
   start of the next transmission. PTT then stays 300 ms longer after the
   last tone, also after Stop / Esc.

### 6.8 FSK transmit through a WinKeyer 3.1
A K1EL WinKeyer with firmware **3.1 or newer** can key RTTY FSK (WKUSB,
WKmini, WK3 and others with the WK3 chip). The cable to the radio has
ground, **FSK** and **PTT**; the [K1EL WKUSB manual](https://k1elsystems.com/files/WKUSB_Manual_v1.3.pdf) shows the
wiring and pins.
1. Settings → Transmit via: **WinKeyer 3.1 (FSK)**, Box port (FSK): the
   WinKeyer's COM port. The logger must not have the port open (turn off
   CW through the WinKeyer in the logger).
2. IonoTTY opens the WinKeyer in host mode (1200 Bd), reads its version
   and turns RTTY on: the speed follows the RTTY speed (45.45 / 50 / 75 /
   100 Bd), the keyed characters are echoed back, and PTT lead / tail go to
   the keyer, which times them itself (10 ms steps, 2500 ms at most; the
   same values in Settings and in the WinKeyer… window). The line under the TX text
   shows the state (e.g. “WinKeyer COM5 ready, version 3.1 rev 2”).
3. The **WinKeyer…** button beside the port (or Settings → WinKeyer…):
   diddle (none / blanks / LTRS, LTRS by default), stop bits (1.5 or 2;
   WinKeyer has no 1 stop bit), **Reverse** (the radio keys mark and space
   the wrong way round), **FSKMAP** (PTT and FSK pins swapped in the cable),
   PTT lead / tail and **USOS**.
   USOS is for sending (FIGS again after a space), UOS in the main window
   for receiving: both can be on. Keep USOS on, or stations using UOS read
   “599 001” as “599 PPQ”.
4. The WinKeyer adds FIGS / LTRS itself and sends a new line as CR CR LF
   LTRS. Stop / Esc from the logger empties its buffer and ends the
   transmission at once.

### 6.9 FSK transmit through microHAM
microHAM interfaces (microKEYER, MK2R and others with an FSK channel) key FSK
through a virtual port made by the microHAM Router.
1. In the Router create a virtual port, assign it to the **FSK** channel and
   tick **PTT** beside it (PTT goes over the RTS line). Leave “Strict bps”
   off.
2. Settings → Transmit via: **microHAM (FSK)**, Box port (FSK): that port.
   The logger must not have it open.
3. PTT lead / tail come from Settings. The speed follows the RTTY speed,
   always 5 bits and 1.5 stop bits.
4. If the radio keys mark and space the wrong way round, change the polarity
   in the Router or in the radio. **Rev** in IonoTTY has no effect on FSK
   through microHAM.
5. Stop / Esc from the logger ends the transmission at once.

This option is meant for microHAM. Ordinary USB–COM adapters often cannot do
45 Bd with 5 bits; “cannot open” under the TX text means that the port is in
use or refused these settings.

## 7. Troubleshooting

| Problem | What to try |
|---|---|
| Nothing is decoded | check the sound card and channel; the signal must sit between M and S in the spectrum; turn on AFC |
| Text is reversed gibberish | try Rev |
| C writes nothing | C only handles 45.45 Bd / 170 Hz; check that it is enabled in the Decode menu |
| C writes late and in bursts | the PC cannot keep up: Decode → C: low CPU; the warning is in the log in Settings |
| TCI does not connect | TCI log >>; is the TCI server enabled in the SDR and does the port match? |
| DXLog window is empty | same port in IonoTTY and in `ExtDecoder.ini`, firewall, Send text on |
| DXLog does not use IonoTTY | rename it to `mmtty.exe` |
| EasyFSK does not transmit | correct COM port, port not open in the logger; the box sends `cmd:` after power-up |
| AFSK: the radio does not transmit | the status line at the bottom of the main window shows “cannot open” for the output or the PTT port; the logger must not hold the COM port |
| AFSK: the other station reads garbage | radio in USB: switch on Rev, or put the radio in LSB |
| AFSK: wide signal, ALC | lower the Level (Tune), turn off Windows sound effects and the radio's compressor |

## 8. Example of communication with the DXLog windows

### 8.1 “Ext RTTY decoder” window (UDP, port 52060)

IonoTTY sends UDP datagrams, waits for nothing and listens to nothing. Each
message is a line `COMMAND|data` ended by an LF character. A new line inside
the text is sent as the two characters `\` and `n`.

Text is sent after a space or at the end of a line, at the latest 150 ms
after the first waiting character, or when 200 characters are waiting.

Example sequence when IonoTTY decodes `CQ TEST OK2ZAW`, the user
double-clicks the call and then clears the pane:

```
time     datagram (what arrives on UDP port 52060)
0.000 s  HELLO|IonoTTY 0.10.0↵           ← program start / Send text on
2.400 s  TXT|CQ ↵                       ← after a space, the space is kept
2.550 s  TXT|TE↵                        ← 150 ms without a space
2.850 s  TXT|ST ↵
3.700 s  TXT|OK2ZAW\n↵                  ← end of line from decoder = chars \ and n
5.100 s  CALL|OK2ZAW↵                   ← double-click on the call in IonoTTY
7.000 s  CLR|↵                          ← Clear of the pane that goes to the logger
```

(`↵` is the LF byte that ends the message.)

The DXLog window appends the text, `\n` starts a new line, `CALL` puts the
call into the log entry line and `CLR` clears the window. `TX|…` carries the
transmitted text (coded like `TXT`); windows 1.5.0 or later show it in another
colour, older ones ignore it.

Check without DXLog: close the window in DXLog and run

```
python -c "import socket;s=socket.socket(2,2);s.bind(('127.0.0.1',52060));[print(s.recv(2000)) for _ in iter(int,1)]"
```

It prints e.g. `b'HELLO|IonoTTY 0.10.0\n'`, `b'TXT|CQ \n'` and so on.

### 8.2 DXLog / N1MM main decoder (MMTTY interface)

The logger and IonoTTY exchange Windows messages with the registered name
`"MMTTY"` and share the memory `COMARRAY` (spectrum, version, overflow).
Simplified sequence:

```
logger → starts  mmtty.exe -r -m -h<logger window> -C<shared memory>
IonoTTY → logger  TXM_THREAD, TXM_HANDLE, TXM_START     (every 0.5 s)
logger  → IonoTTY RXM_HANDLE                            (handshake done)
logger  → IonoTTY RXM_SETMARK 2125, RXM_SETSPACE 2295, RXM_SETBAUD 45.45
IonoTTY → logger  TXM_MARK, TXM_SPACE, TXM_BAUD          (confirmation)
IonoTTY → logger  TXM_LEVEL (every 100 ms), spectrum in arrayFFT
IonoTTY → logger  TXM_CHAR 'C', TXM_CHAR 'Q', TXM_CHAR ' ', …  (decoded text)

transmit (macro):
logger  → IonoTTY RXM_PTT 2                             (TX on)
logger  → IonoTTY RXM_CHAR 'C', 'Q', ' ', 'T', …
logger  → IonoTTY RXM_PTT 1                             (back to RX when sent)
IonoTTY → logger  TXM_PTTEVENT 1 … TXM_PTTEVENT 0        (TX started / ended)

exit:
logger  → IonoTTY RXM_EXIT
```

`RXM_PTT 0` (or 5) stops the transmission at once and drops the remaining
text. How much text is still waiting is in the shared memory
(`txBuffCount`).

## 9. Example of communication with EasyFSK / TinyFSK

The box is on a COM port at 9600 Bd, 8-N-1. IonoTTY sends it ASCII:

| IonoTTY sends | meaning |
|---|---|
| `[` | TX on (PTT) |
| text | characters to transmit (the box converts them to Baudot) |
| `]` | back to receive when the text has been sent |
| `\` | back to receive at once, drop the rest of the text |
| `~4` / `~5` / `~7` | speed 45.45 / 50 / 75 Bd (only when it changes; stored in EEPROM) |

The box returns an **echo** of every transmitted character, and after PTT
off it writes `cmd:` on a line of its own. It sends the same after power-up.
From the echo IonoTTY knows what has already gone out, and from `cmd:` it
detects the end of the transmission (it then sends `TXM_PTTEVENT 0` to the
logger).

Example when the logger transmits the macro `CQ TEST OK2ZAW` and then
switches to RX:

```
direction     data on the COM port
IonoTTY → box [                    ← RXM_PTT 2 from the logger: PTT on
IonoTTY → box CQ TEST OK2ZAW       ← RXM_CHAR from the logger
IonoTTY → box ]                    ← RXM_PTT 1: back to RX when sent
box → IonoTTY CQ TEST OK2ZAW       ← echo, character by character as it goes on air
box → IonoTTY ↵cmd:↵               ← PTT off, transmission finished
```

Abort in the middle (e.g. Esc in the logger, `RXM_PTT 0`):

```
IonoTTY → box [CQ TEST OK2Z…
IonoTTY → box \                    ← RX at once, the rest is dropped
box → IonoTTY CQ TE↵cmd:↵
```

Speed change to 50 Bd from the logger (`RXM_SETBAUD`):

```
IonoTTY → box ~5
```

The box skips characters that ITA2 does not have and converts lower case
to upper case. It handles LTRS/FIGS shifts and the 1.5 stop bits by itself.

## 10. Files

| File | Contents |
|---|---|
| `ionotty.exe` | the program |
| `ionotty.ini` | settings (next to the EXE) |
| `MASTER.SCP` | call list for suggestions (next to the EXE, optional) |
| `cty.dat` | country prefixes for the call check (next to the EXE, optional) |
| `lotw-user-activity.csv` | LoTW users (next to the EXE, optional) |
| `deeprtty.NOTICE` | licence of the DeepRTTY weights (MIT) |
| `testhost.exe` | emulated logger for testing without N1MM/DXLog |
| `decode_wav.exe` | decodes a WAV file from the command line (`IONOTTY_DEC=A/B/C`) |
| `WAV-test/` (on GitHub) | test recordings with reference text |

Contact and feedback: honza@ok2zaw.com, https://github.com/ok2zaw/IonoTTY

VY73 Jan OK2ZAW
