# DXLog.net decoder windows for IonoTTY and GRITTY

Text windows **1.7.0** (GRITTY 1.3.0), waterfall windows **1.1.1**, SDR windows **1.4.0**. See the [changelog](CHANGELOG.md).

Custom Forms (plug-in windows) for the [DXLog.net](https://dxlog.net) contest logger. They show decoded RTTY text from an external decoder, and IonoTTY's waterfall and spectrum. Click a callsign or a number to put it into the DXLog entry line.

| Window (menu **Custom**) | Source | DLL | Settings file |
|---|---|---|---|
| Ext RTTY decoder (IonoTTY) | IonoTTY over UDP `127.0.0.1:52060` | `DXLogExtDecoder.dll` | `ExtDecoder.ini` |
| Ext RTTY decoder (GRITTY) | GRITTY over TCP `127.0.0.1:7500` | `DXLogExtDecoder_gritty.dll` | `ExtDecoder_gritty.ini` |
| IonoTTY UDP A | IonoTTY decoder A over UDP `127.0.0.1:52062` | `DXLogExtDecoder.dll` | `ExtDecoder_A.ini` |
| IonoTTY UDP B | IonoTTY decoder B over UDP `127.0.0.1:52063` | `DXLogExtDecoder.dll` | `ExtDecoder_B.ini` |
| IonoTTY waterfall | IonoTTY spectrum over UDP `127.0.0.1:52064` | `DXLogExtWaterfall.dll` | `ExtWaterfall.ini` |
| IonoTTY waterfall VFO B | the same of the SDR's VFO B over UDP `127.0.0.1:52069` | `DXLogExtWaterfall.dll` | `ExtWaterfallB.ini` |
| IonoTTY SDR | controls IonoTTY's SDR (TRX-DUO) over UDP `127.0.0.1:52066` | `DXLogExtSdr.dll` | `ExtSdr.ini` |
| IonoTTY other VFO | text of the SDR's other VFO over UDP `127.0.0.1:52068` | `DXLogExtSdr.dll` | `ExtVfo.ini` |

All windows can be open at the same time.

**IonoTTY on another computer (a Mac, another PC, a routed LAN):** right-click the IonoTTY window → *Receive from the network* (ini `lan=1`). The window then listens on all network interfaces, not only on `127.0.0.1`; allow the port (UDP 52060, A 52062, B 52063) for DXLog.net in the Windows firewall. In IonoTTY enter this PC's IP address as the DXLog address.

## Features
- **Click a callsign:** clears the entry line (Alt+W) and types the callsign.
- **Click an exchange item** (`015`, `14`, `NY`…): goes into the field where the open contest wants it: serial number, zone, state/province, time… The report (599) stays. The ≡ menu shows the recognised contest.
- **Ctrl+click any word:** replaces the current field with it (name, state, zone…).
- **WAE / QTC:** words split at special characters (`599-015`, `1300-DL1ABC-015`). Shift+click a QTC line fills Time, Call and Serial in the DXLog QTC window. RTTY letters/figures errors are fixed (`1T4` → `154`).
- **Callsign highlighting:** new call, already in the log, or not in MASTER.SCP (possible decoding error).
- **Callsign suggestions from DXLog's MASTER.SCP** (`%APPDATA%\DXLog.net\Database`): hover a call to see whether it is in the log and in the SCP. Right-click an unknown call to pick a similar call from the SCP and put it into the entry line.

  ![Callsign suggestions in the right-click menu](docs/img/dxlog_call.png)
- **Right-click menu:** background color, text color, color of your own transmitted text (IonoTTY windows), font and size, highlight colors, MASTER.SCP file, clear window. Ctrl+mouse wheel changes the font size.
- **Pause / Play:** the button in the top right corner (or Space) stops the text so you can read and select it calmly. New text is buffered and added when you press Play; the orange button shows how many characters are waiting.
- **Auto-scroll** with a blank line below the newest text. The window stays put while you scroll back to read older text.
- **GRITTY only:** late character corrections from GRITTY are applied live, and uncertain characters are shown in gray.

## Waterfall window
![IonoTTY waterfall window in DXLog](docs/img/dxlog_waterfall.png)

`DXLogExtWaterfall.dll` adds the window *IonoTTY waterfall*: waterfall, spectrum or both, with mark and space markers, an audio and radio frequency scale, and your own signal while transmitting. It is independent of the text windows. In IonoTTY turn on *Settings → DXLog waterfall → Send spectrum* (on by default, needs IonoTTY 1.4.0).
- **Right-click:** what to show, colours, brightness, contrast, refresh rate, UDP port, receive from the network.
- **Mouse wheel** changes the brightness, **Ctrl + wheel** the contrast. Drag the frequency scale to move the border between spectrum and waterfall, double-click it to reset.
- **Remote desktop:** choose a slower *Refresh*. The rows in between are averaged, so no signal is lost; the waterfall just runs slower and sends less data.

## SDR window
`DXLogExtSdr.dll` adds the window *IonoTTY SDR*: it works the TRX-DUO that IonoTTY receives from (VFO A / B, Stereo A / B, antenna), shows the frequencies and the gain of Stereo RX, and lets it follow DXLog's radios. See [TRX-DUO.md](../docs/TRX-DUO.md).

## Installation
Full guide with screenshots: **[English](docs/INSTALL.md)** ([PDF](docs/INSTALL.pdf)) · **[Česky](docs/INSTALL_cs.md)** ([PDF](docs/INSTALL_cs.pdf)) · **[Deutsch](docs/INSTALL_de.md)** ([PDF](docs/INSTALL_de.pdf)).

1. **Copy the ready-made DLL** from [`release/`](release/) into `%APPDATA%\DXLog.net\CustomForms\`. This is the quickest way.
2. **Build with .NET:** run `IonoTTY\build.bat` and/or `Gritty\build_gritty.bat` (needs .NET SDK 8). Use this if the ready-made DLL does not load in your DXLog version.

![DXLog with both windows](docs/img/dxlog1.png)

## Folder layout
```
DXlog/
  IonoTTY/   source, project and build.bat for the IonoTTY window
  Waterfall/ source, project and build.bat for the waterfall window
  Sdr/       source, project and build.bat for the SDR window
  Gritty/    source, project and build_gritty.bat for the GRITTY window
  release/   prebuilt DLLs (and optional .ini examples)
  docs/      INSTALL.md / INSTALL_cs.md / INSTALL_de.md (+ PDF/HTML), PROTOCOL.md, img/
```

## Known limitation
DXLog has no documented API for writing into the entry line, so the windows send keystrokes (SendKeys): Alt+W, then the callsign, or Home + Shift+End, then the text. Always click the callsign first and the number second, because Alt+W clears the whole line.
