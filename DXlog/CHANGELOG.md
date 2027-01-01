# Changelog: DXLog decoder windows

## SDR windows 1.4.0 (branch TRX-DUO)

- *IonoTTY other VFO*: a clicked item goes into its field by contest, as in text windows 1.7.0.

## SDR windows 1.3.0 (branch TRX-DUO)

- *IonoTTY SDR*: a stereo gain bar for each VFO, also the one not in use (IonoTTY's *A + B* on, that VFO left in Stereo).

## SDR windows 1.2.0, waterfall windows 1.1.1 (branch TRX-DUO)

- *IonoTTY SDR*: a LED bar with the gain of Stereo RX, + or −, and its value. What the VFOs follow is chosen in IonoTTY only; the window is one row lower.
- *IonoTTY other VFO* and the waterfall windows: a label in colour, VFO A blue, VFO B green.

## Waterfall windows 1.1.0 (branch TRX-DUO)

- Second window *IonoTTY waterfall VFO B* (UDP port 52069, ini `ExtWaterfallB.ini`) in the same `DXLogExtWaterfall.dll`: the SDR's VFO B while IonoTTY receives both (*A + B*). *IonoTTY waterfall* then stays on VFO A. The VFO is named in the corner.

## SDR windows 1.1.0 (branch TRX-DUO)

- New window *IonoTTY other VFO* (UDP 52068) in the same `DXLogExtSdr.dll`: the text of the VFO that IonoTTY's main decoders are not on. A click on a call changes DXLog to that VFO's radio and enters the call there. Turned on in IonoTTY (*A + B*) or in the right-click menu of *IonoTTY SDR*.

## SDR window 1.0.0 (branch TRX-DUO)

- New window *IonoTTY SDR* in a DLL of its own, `DXLogExtSdr.dll`: VFO A / B, Stereo A / B, antenna and frequency of the TRX-DUO in IonoTTY, which can follow DXLog's radio 1 / 2 (SO2V: VFO A / B). Needs IonoTTY from the branch TRX-DUO.
- Changing the radio in use in DXLog changes VFO A / B with it, each VFO as it was left (one antenna or Stereo); can be turned off in the right-click menu.

## 1.7.0 (2027-01-01)

- A clicked item goes into the field where the contest wants it. The window reads the definition file of the open contest (the same text file DXLog uses: fields, types, lengths, conditions per country). Zone and state/province in CQ WW RTTY, state/province or serial in the ARRL RTTY Roundup, serial in CQ WPX and SARTG, serial and time in BARTG, and so on. Click the callsign first, then each item in any order; a second click of the same kind corrects the field.
- States, provinces and names now need only a plain click. A word the contest does not use (`TEST`, a state from a DX station) does nothing; a number it does not use only beeps. Ctrl+click still writes any word into the field with the cursor.
- The settings menu (≡) shows the recognised contest. If it says *not recognised*, a number goes into the Rcvd field, and a US state or Canadian province there or into the next one.
- Fix: clicking a number right after a callsign overwrote the callsign or the report. DXLog keeps the report and the received exchange in one field (`599 ON`): the report now stays and the item is written after it, replacing an older or prefilled one. Ctrl+click keeps the report too.
- With `qtclog=1` the log lists the DXLog entry fields, the recognised contest and what was written.
- QTC clicks are unchanged.
- All text windows (IonoTTY, UDP A/B, GRITTY; GRITTY DLL 1.3.0).

## Waterfall window 1.0.0 (2026-12-31)

- New window *IonoTTY waterfall* in a DLL of its own, `DXLogExtWaterfall.dll`: IonoTTY's waterfall, spectrum or both, over UDP port 52064. The text windows are unchanged. Needs IonoTTY 1.4.0 or newer.

## 1.6.0 (2026-12-31)

- New menu items **My TX text color…** and **My TX text color – automatic**: choose the color of the text you transmit yourself (ini `txcolor=#RRGGBB`, empty = automatic: orange on a dark background, brown on a light one, as before). Text already in the window is recolored at once.
- IonoTTY windows only (main window, UDP A, UDP B), each has its own setting.

## 1.5.3 (2026-12-19)

- Fix: clicking a callsign could still keep the previous callsign in the DXLog Call field, now after the new one (`OK2XYZDL1ABC`). When DXLog misses Alt+W, the window now selects the whole Call field directly (no Shift+End keystroke, which DXLog sometimes missed too), so the new callsign replaces the old one. A number click fills the current field the same way.
- With `qtclog=1` the log also notes which DXLog field had the cursor when a callsign was sent.
- All windows (IonoTTY, UDP A/B, GRITTY; GRITTY DLL 1.2.2).

## 1.5.2 (2026-12-19)

- A callsign is now gray ("already in log") only if it is in the log **on the band you are on now**. A station worked only on another band stays blue, so you can see it is a new QSO here. The tooltip says "already in log on this band".
- The colours change as soon as you switch band in DXLog (the focused radio; in SO2V VFO A or B).
- If DXLog gives no frequency (e.g. no band set yet), the window falls back to the old behaviour: in the log on any band = gray.
- All windows (IonoTTY, UDP A/B, GRITTY; GRITTY DLL 1.2.1).

## 1.5.1 (2026-12-19)

- Fix: clicking a callsign sometimes added it after the previous one in the DXLog Call field (`DL1ABCOK2XYZ`), and a second click was needed. The click is now sent when the mouse button is released, and the Call field is selected before typing, so the new callsign replaces whatever is there even if DXLog missed Alt+W.
- Dragging the mouse to select text no longer sends anything to DXLog.
- All windows (IonoTTY, UDP A/B, GRITTY).

## 1.5.0 (2026-12-19)

- The text IonoTTY transmits now shows in every IonoTTY window too (main window, UDP A, UDP B), in its own colour (orange on a dark background, brown on a light one), on lines of its own. Needs IonoTTY built on 2026-12-19 or later, which sends it as `TX|…`.
- Transmitted text is for reading only: callsigns in it are not highlighted, and a click, a tooltip or the SCP suggestions do nothing on it, so your own call can't end up in the log.
- IonoTTY windows only.

## 1.4.0 (2026-12-17)

- New **≡ button** left of Pause opens the settings menu (colours, font, SCP, network, clear window).
- WAE / QTC: new menu option **QTC – mouse right button** (ini `qtcright=1`, off by default). When on, a right-click on a QTC line or on the series header (`QTC 3/10`) does the same as Shift+click (fills Time, Call, Nr or Gr/Num in the QTC window; with no active QTC window it only beeps). A right-click on an unknown callsign still shows the MASTER.SCP suggestions; the settings menu then opens only with the ≡ button. When off, the right button opens the menu as before.
- Fix: the second and later QTC lines went into the Gr/Num field of the next row (in DXLog's Receive QTC window every row starts with Gr/Num, and the Tab after Nr lands there). A QTC line now always starts in the Time field of the row the cursor is in.
- `qtclog=1` in the ini logs each QTC transfer (which DXLog field had the cursor) to `%APPDATA%\DXLog.net\ExtDecoder_qtc.log`, for troubleshooting.
- A suggested callsign picked inside a QTC goes only into the QTC window, never into the Call field.
- IonoTTY windows only.

## 1.3.0 (2026-12-17)

- IonoTTY windows: optional receive from the network (`lan=1` in the ini or the right-click menu), for IonoTTY on a Mac or another PC.

## 1.2.0 (2026-12-17)

QTC copy fixes, found with the WAE test recordings (`WAV-test/wae-qtc`).
- Shift+click finds the QTC under the mouse anywhere in the line: several QTCs sent on one line, noise characters before or after, an IonoTTY suggestion ` (CALL)` in the line. 1.1.0 took only a line that held exactly one QTC and nothing else.
- Shift+click the series header (`QTC 3/10`) fills Gr/Num in the QTC window with `3/10` (cursor in Gr/Num), then Tab.
- A short time (`19 DL1ABC 015`, sent when the hour does not change) gets the hour from the QTC above it. A 3-digit time gets a leading zero (`905` → `0905`).
- A callsign, time or number from a QTC never goes into the DXLog entry line. A click (plain, Shift or Ctrl) on a QTC while the QTC window is not the last active DXLog window only beeps, and a callsign double-clicked in IonoTTY is ignored when the window last saw it in a QTC. Before, a plain click on the call of a QTC line put it into the Call field (Alt+W) and a Shift+click typed the whole QTC into the entry line.
- Fix: opening a window could crash DXLog (NullReferenceException in KForm.InitializeLayout), seen in a new WAE log with a window font size of 15.75. The font size is now a whole number, and an error inside DXLog's layout code no longer takes DXLog down. Also in the GRITTY window.
- IonoTTY (win/dxlog.c): a CR without LF now starts a new line in the DXLog window, as it does in the IonoTTY pane. Before, a lost LF or a sender that sends CR only glued the QTC lines together (`1300 DL1ABC 0151301 OK1XYZ 123`).

## 1.1.0 (2026-12-16)

WAE contest and special characters.
- Words are split at special characters (`- = ' ? ! " ( )`), so each part of `599-015` or `1300-DL1ABC-015` can be clicked. A slash stays in callsigns (`OK2ZAW/P`), elsewhere it splits (`3/10`).
- Shift+click a QTC line (`1300 DL1ABC 015`, also with `-` or `/`) fills Time, Call and Serial in the DXLog QTC window.
- Clicks go back to the last active QTC window instead of the main window. A callsign click there fills only the current field (no Alt+W).
- RTTY letters/figures errors in numbers are fixed (`1T4` → `154`). Shift+click forces it (`TOO` → `599`).
- Fix: a callsign inside `599-DL1ABC` was sent with the whole word.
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
