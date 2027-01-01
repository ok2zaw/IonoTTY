# DXLog.net decoder windows: installation and settings

[English](INSTALL.md) · [Česky](INSTALL_cs.md) · [Deutsch](INSTALL_de.md)

Two plug-in windows (DXLog *Custom Forms*) that show decoded RTTY text from **IonoTTY** and **GRITTY** directly in DXLog.net. Click a callsign or a number to put it into the entry line.

![DXLog with the IonoTTY and GRITTY windows](img/dxlog1.png)

*Bottom right: Ext RTTY decoder (IonoTTY) and Ext RTTY decoder (GRITTY) next to the built-in MMTTY and 2Tone windows. Callsigns have a colored background: blue = new, gray = already in the log.*

## Two ways to install

| | Option 1: copy the DLL | Option 2: build with .NET |
|---|---|---|
| What you do | Copy the ready-made DLL from GitHub | Compile the DLL on your PC with `build.bat` |
| What you need | Nothing extra | .NET SDK 8 |
| Time | 1 minute | about 5 minutes the first time |
| When to use | Usually: same or similar DXLog version | The DLL does not load, or after a major DXLog update |

> [!TIP]
> Try **Option 1** first. Use Option 2 only if the window does not open in your DXLog version.

## Option 1: copy the ready-made DLL

The DLLs are in the GitHub folder [`DXlog/release`](https://github.com/ok2zaw/IonoTTY/tree/main/DXlog/release):

| File | Window in the Custom menu |
|---|---|
| `DXLogExtDecoder.dll` | Ext RTTY decoder (IonoTTY), IonoTTY UDP A, IonoTTY UDP B |
| `DXLogExtDecoder_gritty.dll` | Ext RTTY decoder (GRITTY) |
| `DXLogExtWaterfall.dll` | IonoTTY waterfall (waterfall and spectrum) |

1. **Close DXLog.**
2. Download one or both DLLs: open the file on GitHub and click **Download raw file**.
3. If Windows blocks the downloaded file, right-click it, choose **Properties** and tick **Unblock**.
4. Open `%APPDATA%\DXLog.net\` (type it into the Explorer address bar). Create a `CustomForms` subfolder if it does not exist.
5. Copy the DLL(s) into `%APPDATA%\DXLog.net\CustomForms\`.
6. Start DXLog. Open **Custom → Ext RTTY decoder (IonoTTY)** and/or **Custom → Ext RTTY decoder (GRITTY)**.

> [!NOTE]
> Moving to another PC? Copy also `ExtDecoder.ini` and `ExtDecoder_gritty.ini` from `%APPDATA%\DXLog.net\` to keep your colors, fonts, ports and the MASTER.SCP path.

## Option 2: build with .NET

Do this on the Windows PC where DXLog is installed. Visual Studio is not needed.

1. Install the [.NET SDK 8](https://dotnet.microsoft.com/download) (x64).
2. Download this repository (**Code → Download ZIP**) and unpack it.
3. **Close DXLog.**
4. Double-click `DXlog\IonoTTY\build.bat` and/or `DXlog\Gritty\build_gritty.bat`. Each script:
   - finds DXLog in `C:\Program Files (x86)\DXLog.net` (or `C:\Program Files\DXLog.net`),
   - builds the DLL (x86, .NET Framework 4.8) against your DXLog version,
   - copies it to `%APPDATA%\DXLog.net\CustomForms\`.
5. Start DXLog and open the windows from the **Custom** menu.

> [!NOTE]
> The first build downloads the .NET Framework 4.8 reference assemblies, so it needs internet access. If DXLog is installed elsewhere, edit the `set DXLOG=...` line in the BAT file.

## Connecting the decoders

| Window | Connection | How to set it up |
|---|---|---|
| IonoTTY | UDP `127.0.0.1:52060` | In IonoTTY, set the DXLog target to `127.0.0.1` and port `52060`. |
| IonoTTY UDP A | UDP `127.0.0.1:52062` | Decoder A in IonoTTY sends to port `52062`. |
| IonoTTY UDP B | UDP `127.0.0.1:52063` | Decoder B in IonoTTY sends to port `52063`. |
| GRITTY | TCP `127.0.0.1:7500` | Start GRITTY on the same PC. The window connects by itself and reconnects every 3 s. The title shows *connected* or *waiting for GRITTY*. |

**IonoTTY on another computer** (a Mac, another PC, also across a routed LAN): right-click the window and turn on **Receive from the network** (`lan=1` in its `.ini`). The window then listens on all network interfaces instead of `127.0.0.1` only. In IonoTTY enter this PC's IP address as the DXLog target. Allow the port (UDP 52060, 52062, 52063) for DXLog.net in the Windows firewall; if the computers are in different subnets, the rule must not be limited to the local subnet. Each window is switched on separately.

The windows **IonoTTY UDP A** and **B** work exactly like the IonoTTY window, each with its own port and its own settings file (`ExtDecoder_A.ini`, `ExtDecoder_B.ini`). The port is shown in the window title. A different port can be set with `port=` in the window's `.ini` file (see below).

## Working with the window

| Action | Result |
|---|---|
| **Click a callsign** | Clears the entry line (Alt+W) and types the callsign. |
| **Click a number** (e.g. `015`) | Enters the serial number. If the cursor is in the Call or RST field, it first moves to the next field; otherwise it replaces the field with the cursor (serial number, zone…). |
| **Ctrl+click any word** | Replaces the current field with that word (name, state…). |
| **Click a number with a typo** (e.g. `1T4`) | Fixes RTTY letters/figures errors (QWERTYUIOP = 1234567890) and fills the current field: `154`. |
| **Shift+click a QTC line** | Fills Time, Call and Serial in the DXLog QTC window (WAE), see below. |
| **Shift+click any other word** | Forces letters to figures (`TOO` → `599`) and fills the current field. |
| **Scroll up** | The window stops following new text so you can read. Scroll back to the bottom and it follows again. |
| **Pause button** (top right, or Space) | Stops the text so you can read and select it. New text waits in a buffer; the orange button shows how many characters are waiting. Click it again (Play) and the held text is added. |

> [!IMPORTANT]
> Alt+W clears the whole entry line. Always click the **callsign first** and the **number second**.

### Special characters and QTC (WAE)

Words are split at special characters such as `- = ' ? ! " ( )`, so you can click each part of `599-015` or `1300-DL1ABC-015`. A slash stays in a callsign (`OK2ZAW/P`). Elsewhere it splits too, so `QTC 3/10` gives `3` or `10`.

To receive QTCs in WAE, open the QTC window in DXLog (**Alt+L**) and put the cursor into the **Time** field of the first line. Then:

- With **QTC – mouse right button** on (right-click menu, or the **≡** button left of Pause): **right-click** a QTC line or the series header does the same as Shift+click. On an unknown callsign it shows the suggestions; the settings menu then opens only with the ≡ button.
- **Shift+click the series header** `QTC 3/10` with the cursor in **Gr/Num**: it types `3/10` and Tab.
- **Shift+click a QTC line** such as `1300 DL1ABC 015`, `1300-DL1ABC-015` or `1300/DL1ABC/015`. Click anywhere on the QTC: it is found even with noise on the same line, with several QTCs on one line (Shift+click the one you want) and with a short time (`19 DL1ABC 015` takes the hour from the QTC above it). The window types Time, Tab, Call, Tab, Serial, Tab, so DXLog moves to the next QTC line. Letters/figures errors in the time and serial are fixed. A QTC never goes into the entry line: with the QTC window closed (or the main window active) a click on a QTC only beeps.
- Or click the parts one by one. A callsign does not use Alt+W while the QTC window is open, it only fills the current field.

The window remembers the last active QTC window and gives the focus back to it. When you go back to the main DXLog window, clicks go to the entry line again.

## Callsign highlighting

Every callsign in the text gets a **colored background**:

| Background (default) | Meaning |
|---|---|
| **Blue** `#00468C` | New callsign (and found in MASTER.SCP when the check is on). |
| **Gray** `#6E6E6E` | Already in the current DXLog log **on the band you are on now** (a station worked only on another band stays blue). The window updates after every saved QSO and when you change band. |
| **Orange** `#965000` | Not in MASTER.SCP, probably a decoding error. |

In the GRITTY window, **uncertain characters** (GRITTY marks them as weak) are shown in gray text. Late corrections from GRITTY replace the characters that are already on screen.

**MASTER.SCP (callsign database):** the window uses the same file as DXLog. It looks in `%APPDATA%\DXLog.net\Database\` (where DXLog downloads its databases), then `%APPDATA%\DXLog.net\`, then the DXLog program folder, and finally for any `*.scp` file under `%APPDATA%\DXLog.net\`. Another file can be chosen with **Select MASTER.SCP file…**. The right-click menu shows a status line such as *SCP: 45,000 calls – path* or *MASTER.SCP not found*.

**Callsign suggestions:**
- **Hover** over a callsign: a tooltip says whether it is in the log and in MASTER.SCP. For an unknown call it lists similar calls from MASTER.SCP (*Did you mean…*).
- **Right-click** an unknown (orange) callsign: the suggestions appear at the top of the menu. Click one to put it into the entry line.

![Callsign suggestions from MASTER.SCP in the right-click menu](img/dxlog_call.png)

*Right-click on EA4PY: similar calls from MASTER.SCP at the top of the menu, the SCP status line (50,019 calls from `%APPDATA%\DXLog.net\Database\MASTER.SCP`) in the middle. In this example the colors were changed in the menu.*

## Appearance and settings

**Right-click** inside the window to open the menu:

| Menu item | What it does |
|---|---|
| Background color… | Window background color. |
| Text color… | Color of the decoded text. |
| My TX text color… | IonoTTY windows only: color of the text you transmit. |
| My TX text color – automatic | IonoTTY windows only: back to the default (orange on a dark background, brown on a light one). |
| Font and size… | Font face and size (a monospaced font such as Consolas works best). |
| Larger font / Smaller font | Font size one step up or down. **Ctrl + mouse wheel** does the same. |
| Highlight callsigns | Turns the colored callsign background on or off. |
| Check against MASTER.SCP | Turns the orange "not in SCP" marking on or off. |
| Select MASTER.SCP file… | Chooses the SCP file to check against. |
| Callsign color… | Background of new callsigns. |
| Callsign color – already in log… | Background of worked callsigns. |
| Callsign color – not in SCP… | Background of callsigns missing from MASTER.SCP. |
| Uncertain characters color… | GRITTY window only: text color of weak characters. |
| Log raw GRITTY data to file | GRITTY window only: writes everything GRITTY sends to `%APPDATA%\DXLog.net\ExtDecoder_gritty_raw.log` (for troubleshooting). |
| Show raw log file | GRITTY window only: opens the folder with the raw log. |
| Clear window | Deletes all text in the window. |

All settings are saved automatically, one file per window, in `%APPDATA%\DXLog.net\`:

```ini
port=52060
wipekey=%w
backcolor=#000000
forecolor=#90EE90
txcolor=
fontname=Consolas
fontsize=10
highlight=1
usescp=1
callback=#00468C
dupeback=#6E6E6E
unknownback=#965000
scpfile=
```

| Key | Meaning |
|---|---|
| `port` | IonoTTY: UDP port (52060). GRITTY: TCP port (7500). |
| `host` | GRITTY only: address of the PC running GRITTY (127.0.0.1). |
| `wipekey` | Key that clears the entry line, in SendKeys syntax (`%w` = Alt+W). |
| `backcolor`, `forecolor` | Window background and text color. |
| `txcolor` | IonoTTY only: color of the text you transmit (empty = automatic). |
| `fontname`, `fontsize` | Font face and size. |
| `highlight`, `usescp` | Callsign highlighting and MASTER.SCP check (1 = on, 0 = off). |
| `callback`, `dupeback`, `unknownback` | Background of new / already logged / not-in-SCP callsigns. |
| `scpfile` | Path to MASTER.SCP (empty = search automatically). |
| `weakcolor` | GRITTY only: text color of uncertain characters. |
| `rawlog` | GRITTY only: 1 = write raw GRITTY data to `ExtDecoder_gritty_raw.log`. |

Do not put comments on the same line as a value.

## Troubleshooting

| Problem | Solution |
|---|---|
| No **Custom** menu | The DLL is not in `%APPDATA%\DXLog.net\CustomForms\`, or DXLog was not restarted. |
| Error when opening a window | The DLL was built for a different DXLog version. Use **Option 2**. |
| IonoTTY window stays empty | Check that the port is the same in IonoTTY and in the window's `.ini` (52060, A = 52062, B = 52063). Check the firewall. |
| Title says *port … is busy* | Another program or window already uses that port. Change `port=` in the window's `.ini`. |
| GRITTY window shows *waiting for GRITTY* | GRITTY is not running, or uses a different TCP port than `ExtDecoder_gritty.ini`. |
| Callsigns are not highlighted | Turn on **Highlight callsigns** in the right-click menu. |
| No orange calls, no suggestions | The status line in the right-click menu says *MASTER.SCP not found*. Update the databases in DXLog (*Options → Data files → Update database*) or choose the file with **Select MASTER.SCP file…**. |
| GRITTY text looks wrong (doubled letters, short lines) | Turn on **Log raw GRITTY data to file**, let it run for a minute, and send `ExtDecoder_gritty_raw.log` to the author. |

> [!WARNING]
> DXLog has no documented API for the entry line, so the windows send keystrokes. If another program takes the keyboard focus at that moment, the text can land there instead.
