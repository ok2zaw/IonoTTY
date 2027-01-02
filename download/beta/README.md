# IonoTTY beta versions

**These are test versions, not releases.** For normal use take the current
release from [windows/](../windows) or [macos/](../macos).
*Česky níže.*

| File | What is new |
|---|---|
| [ionotty-1.5.0-beta1-win64.zip](ionotty-1.5.0-beta1-win64.zip) | receives straight from the SDR **TRX-DUO** (Windows only) |
| [start.sh](start.sh) | for the SD card of the TRX-DUO: inputs IN1 and IN2 for both VFOs (the same file is in the package) |

Open the file and click **Download raw file**.

## 1.5.0-beta1

- Receives from the TRX-DUO over the network (HPSDR protocol 1), two VFOs with two
  antennas each, one antenna or Stereo RX. It only receives.
- Follows the frequency from TCI, N1MM or DXLog.
- **A + B**: the other VFO is decoded at the same time, with a DeepRTTY decoder of its own.
- **Band**: spectrum and waterfall of the whole 48 kHz; a click tunes.
- DXLog: new windows *IonoTTY SDR* (control), *IonoTTY other VFO* (text) and
  *IonoTTY waterfall VFO B*.
- Package updated 2027-01-01: DXLog text windows 1.7.0 and SDR windows 1.4.0, a clicked
  exchange item goes into the field of the contest. `ionotty.exe` is the same.

**Install**

1. SD card of the TRX-DUO: Pavel Demin's image
   `red-pitaya-alpine-3.22-armv7-20251012.zip` from his
   [red-pitaya-notes releases](https://github.com/pavel-demin/red-pitaya-notes/releases/tag/20251012),
   and [start.sh](start.sh) (in the package: `SD-card/start.sh`) to the top of the card.
   If you edit it, keep the Unix line ends (LF).
2. Unpack `ionotty.exe` to a **new folder**, the release stays as it is.
3. *Settings → Receive from: SDR (TRX-DUO, HPSDR)*, then *SDR…*.
4. DXLog: close it, copy the DLLs from `DXLog` to `%APPDATA%\DXLog.net\CustomForms`,
   the windows are in the menu *Custom*. The DLLs replace those of the release and
   work with it too; to go back, copy the release's DLLs there again and delete `DXLogExtSdr.dll`.

Details: [docs/TRX-DUO.md](https://github.com/ok2zaw/IonoTTY/blob/TRX-DUO/docs/TRX-DUO.md).
Source: branch [TRX-DUO](https://github.com/ok2zaw/IonoTTY/tree/TRX-DUO), commit `c03479b`, GPL-3.0.
The inputs of the TRX-DUO need protection when you transmit near its antennas.

## Česky

**Tohle jsou zkušební verze, ne ostré.** Pro běžné použití si vezmi aktuální vydání
z [windows/](../windows) nebo [macos/](../macos).

**1.5.0-beta1** přijímá přímo z SDR **TRX-DUO** (jen Windows): dvě VFO, dvě antény,
Stereo RX, dekódování obou VFO najednou (**A + B**), okno celého pásma a nová okna do DXLogu.
Rozbal ji do nové složky, ostrá verze zůstane beze změny. Celý postup je v balíčku
v souboru `CTI-ME.txt`. Od 1. 1. 2027 jsou v balíčku nová okna pro DXLog (textová 1.7.0, SDR 1.4.0),
`ionotty.exe` je stejný.

Soubor [start.sh](start.sh) patří do kořene SD karty v TRX-DUO (stejný je i v balíčku ve složce `SD-card`).
Pokud ho budeš upravovat, zachovej unixové konce řádků (LF).

Otevři soubor, který chceš stáhnout, a klikni na **Download raw file**.
