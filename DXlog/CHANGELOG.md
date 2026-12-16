# Changelog: DXLog decoder windows

## 1.1.0 (2026-12-16)

- **Pause / Play** in all windows (IonoTTY, IonoTTY UDP A/B, GRITTY): a small button in the top right corner, the Space or Pause key in the window, or the first item of the right-click menu. While paused the text stands still, so you can read and select it. New text is held in a buffer (GRITTY: characters and their late corrections) and the orange button shows how many characters are waiting. Play adds the held text and jumps to the newest line.

## 1.0.0 (2026-12-11)

First release of the DXLog.net Custom Forms for IonoTTY and GRITTY.

**Windows** (menu **Custom**):
- **Ext RTTY decoder (IonoTTY)**: UDP `127.0.0.1:52060` (`DXLogExtDecoder.dll`)
- **IonoTTY UDP A**: UDP `127.0.0.1:52062`, decoder A (`DXLogExtDecoder.dll`)
- **IonoTTY UDP B**: UDP `127.0.0.1:52063`, decoder B (`DXLogExtDecoder.dll`)
- **Ext RTTY decoder (GRITTY)**: TCP `127.0.0.1:7500` (`DXLogExtDecoder_gritty.dll`)

**Features**
- Click a callsign to put it into the DXLog entry line (Alt+W first), click a number to fill the current field, Ctrl+click any word.
- Callsign highlighting: new (blue), already in the log (gray), not in MASTER.SCP (orange).
- Uses DXLog's own MASTER.SCP from `%APPDATA%\DXLog.net\Database\`. The SCP status is shown in the right-click menu.
- Callsign suggestions: hover a call for log/SCP info and similar calls. Right-click an unknown call to pick a suggestion.
- Right-click menu for background, text and highlight colors, font and size (also Ctrl+mouse wheel). Settings are saved per window in `%APPDATA%\DXLog.net\*.ini`.
- Auto-scroll with a blank line under the newest text. The window stays put while you read older text.
- GRITTY: live character corrections, uncertain characters in gray, automatic reconnect, optional raw data log.
- A busy UDP port is shown in the window title instead of an error.

**Install:** copy the DLLs into `%APPDATA%\DXLog.net\CustomForms\`, or build them with `build.bat`. See [docs/INSTALL.md](docs/INSTALL.md) ([Česky](docs/INSTALL_cs.md), [Deutsch](docs/INSTALL_de.md)).
