# IonoTTY for macOS

Native Cocoa version of IonoTTY (Apple Silicon and Intel, macOS 11 or newer).

**Install:** unzip, move `IonoTTY.app` to Applications. The app is not signed by
Apple: the first time, right-click it and choose **Open** (or System Settings →
Privacy & Security → Open Anyway).

**Receive:** IonoTTY → Settings… → *From*: Sound card (pick the radio's USB
audio; macOS asks for microphone access once) or TCI (ExpertSDR / SunSDR,
host and port). Click in the spectrum to put the mark/space pair on a signal,
HAM sets the preset mark, 170 Hz, 45.45 Bd.

**Decoders:** A (likelihood slicer), B (ATC slicer), C (DeepRTTY neural network,
45.45 Bd / 170 Hz). Decode menu turns panes on/off.

**DXLog:** DXLog runs on Windows. In Settings turn on *Send text to DXLog*, enter
the IP address of the Windows PC (or VM) and the port (52060); the IonoTTY DXLog
extension shows the text there. Double-click a call in a pane: it is copied and
sent to DXLog.

**Callsign lists:** downloaded at the first start (MASTER.SCP, cty.dat; LoTW users
optional) into `~/Library/Application Support/IonoTTY`.

**Test:** File → Play WAV File… → `test-6dB.wav` (in the zip).

Not (yet) in the Mac version: transmit (AFSK over TCI, EasyFSK box) and MMTTY's
remote interface (Windows-only; N1MM/DXLog use it on Windows).

---

**Česky:** rozbalit, `IonoTTY.app` přesunout do Aplikací, poprvé pravým tlačítkem →
Otevřít. Nastavení (⌘,): zvukovka nebo TCI, DXLog přes UDP na IP adresu PC s
Windows. Vysílání zatím ve verzi pro Mac není.
