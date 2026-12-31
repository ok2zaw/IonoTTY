# TRX-DUO (HPSDR) as IonoTTY's receiver

Branch `TRX-DUO`. IonoTTY receives straight from the SDR over the network
(HPSDR protocol 1, UDP 1024): `win/hpsdr.c` (network), `core/iqrx.c`
(I/Q to audio), Settings: *Receive from: SDR*, window *SDR…*. Windows only so
far; it never transmits (MOX stays 0).

## The SD card

The TRX-DUO is a Zynq **7010** clocked at **125 MHz**. From Pavel Demin's image
(`red-pitaya-alpine-3.22-armv7-20251012.zip`) it needs `sdr_receiver_hpsdr`.
The `*_122_88` applications are built for the Zynq 7020 (Red Pitaya 122.88-16)
and do not load; IonoTTY speaks to both, the protocol is the same.

Which input a receiver reads is fixed when the server starts, and by default
**all of them read IN1**. Copy `apps/sdr_receiver_hpsdr/start.sh` to the top of
the card and change its last line to

    $apps_dir/sdr_receiver_hpsdr/sdr-receiver-hpsdr 1 2 1 2 1 2 1 2 &

IonoTTY notices when both receivers of a pair read one input and says so.

## Receivers

| SDR receiver | input | IonoTTY |
|---|---|---|
| 1, 2 | IN1, IN2 | VFO A (radio 1), left and right |
| 3, 4 | IN1, IN2 | VFO B (radio 2), left and right |

Both VFOs run all the time, 48 kS/s each. A window decodes one of them, from
IN1, IN2 or both (Stereo RX). For the other VFO start a second IonoTTY, as
loggers do for radio 2: the SDR serves one program only, so the second window
gets its VFO from the first over UDP 127.0.0.1:52065, and takes the SDR itself
when the first one closes. Each window leads the dial of the VFO it decodes.

The two oscillators of a pair have the same frequency but a new phase between
them after each retune; the combiner starts afresh then.

I/Q order: in his FPGA code the sine arm comes first in each sample, so the
signal is Q + jI. *Swap I and Q* is there for an SDR that does it otherwise.

## Frequency and what is decoded

With *Receive from: SDR* the main window has a row for it: **VFO A**, **VFO B**
(one antenna, **ANT 1 / 2** switches it), **Stereo A**, **Stereo B** (both
antennas, opens the Stereo RX window), and the two frequencies in kHz. Each VFO
takes its frequency from one of these (window *SDR…*):

- *set here*: typed in the row, Enter;
- *TCI*: VFO A or B of the radio's TCI server;
- *N1MM*: radio 1 (VFO A) or 2 (VFO B) from N1MM's RadioInfo (`win/n1mm.c`);
- *DXLog*: radio 1 or 2 from the DXLog window below (SO2V: VFO A or B).

N1MM: Configurer, Broadcast Data, tick *Radio*, address `127.0.0.1:12060`. With
one radio (SO2V) radio 1 is its VFO A and radio 2 its VFO B. It sends on every
change and every 10 s. Two IonoTTY windows share the port: the first passes the
packets on. Another program on the same port needs a port of its own; N1MM sends
to several, separated by a space (`127.0.0.1:12060 127.0.0.1:12061`).

A radio in FSK often shows the mark frequency instead of the carrier: tick
*N1MM's frequency is the mark* and the SDR is set so that it falls on the mark.

ExpertSDR's DIGL and DIGU are LSB and USB with the VFO moved by an *Offset*
(Options, Device, TX): the VFO shows the RF of that audio tone. With mark 2125,
shift 170 and Offset 1500 the pair's middle lies 710 Hz below the VFO; with
Offset 2125 the VFO shows the mark. The carrier = VFO + Offset in DIGL, VFO -
Offset in DIGU. IonoTTY reads it over TCI from protocol 1.9 on; for an older
one, and for N1MM with such a radio, type it into *DIGL/U offset*,
or tick *Offset = the mark in Settings*: it then moves with the mark.
Every VFO number in IonoTTY is then the radio's, also of a VFO that is *set
here*, so one station has one number on both. The band window's scale is true
RF, as the radio's panorama. Offset not known: tune both to one station with
the field at 0; IonoTTY's number minus the radio's is the Offset (DIGL).

IonoTTY only listens to N1MM, it does not tune the radio.

## The band window

**Band** in the main window's row (or View, *SDR band window*) opens the
spectrum and waterfall of all the 48 kHz the SDR sends around the VFO decoded
here, in RF kHz (`core/pan.c`: 8192 points, 5.9 Hz, 12 frames a second).

- A click tunes the VFO so that the RTTY pair under the pointer falls on the
  decoders' tones; it looks for the pair up to a few pixels around. Only when
  the VFO is *set here*: N1MM and TCI lead theirs, the radio is not tuned.
- The wheel zooms, 48 to 3 kHz, around the pointer.
- The shaded strip is the pair being decoded, the dotted lines A and B the two
  dials. With Stereo RX it shows the mean power of both antennas.
- Each IonoTTY window has a band window of its own VFO: two of them make a
  band view for VFO A and one for VFO B. Use the same build for both.
- *No data from the SDR* appears when nothing has come for 1.5 s. Settings, *TCI
  log* then has the time and length of it, and every 10 s the lost packets and
  the longest silence, if there were any.

## Both VFOs at once

**A + B** in the row (or Decode, *The other VFO too*) decodes the VFO that is
not chosen as well, in a fourth pane and in DXLog's window *IonoTTY other VFO*
(UDP 52068, `DXlog/release/DXLogExtSdr.dll`). It is read by a decoder C
of its own (at another speed or shift than 45.45 Bd / 170 Hz, by one like A,
`core/chan.c`), on the antenna chosen with ANT, or on both when that VFO was
left in Stereo RX. It pauses while IonoTTY transmits. The second C takes about
as much CPU as the first, 30 % of one 2.1 GHz Xeon core; Decode, *C low CPU*
is for both.

- When the VFO changes, the two change places, the two Cs with them, so C's
  text of both stations goes on. The Stereo RX combiners go along too, so none
  has to learn its antennas again. A line `[VFO B]` shows whose the
  text below it is.
- In DXLog a click on a call first changes to the radio of that VFO, then enters
  the call. If DXLog does not change, it beeps and enters nothing. A number is
  entered only when that radio is already the one in use.
- A second IonoTTY that gets its VFO from the first has only that one.
- DXLog's window *IonoTTY waterfall* shows VFO A and *IonoTTY waterfall VFO B*
  VFO B (UDP 52069, ini `dxlog_waterfall_port_b`), whichever is chosen, also
  while transmitting. Without A + B the first one shows the chosen VFO, as before,
  and the second nothing.

## The DXLog window

`DXlog/release/DXLogExtSdr.dll` adds *IonoTTY SDR* to DXLog's menu Custom. It
works this receiver from DXLog, IonoTTY must run on the same computer
(`win/sdrctl.c`, UDP 127.0.0.1:52066, the second IonoTTY 52067).

- **VFO A / B, Stereo A / B, ANT, Band** are the buttons of the main window's
  row; Stereo opens the Stereo RX window.
- Each VFO shows its frequency. Which dial it follows is set in IonoTTY only
  (*SDR…*, for DXLog *DXLog radio 1 / 2*); another one than DXLog is named beside
  it. *Set here* is typed (Enter) or turned with the wheel, 100 Hz a step, with
  Ctrl 1 kHz.
- Under each VFO a LED bar is the gain of its Stereo RX over the better antenna,
  with its value; for the VFO not chosen while A + B is on and it was left in Stereo:
  green right of the line is +, red left of it is −. The mode Auto goes back to one
  antenna rather than below it, so − comes up in the modes that null a signal.
- The window sends DXLog's frequencies all the time, so *DXLog radio 1 / 2* works
  only while it is open. Closed, the SDR stays where it was.
- Changing between radio 1 and 2 in DXLog (SO2V: VFO A and B) changes the VFO
  decoded here too. Each VFO comes back as it was left, with one antenna or
  Stereo RX, also after a restart; the antenna (ANT) is one for both. A VFO chosen by hand lasts until the next change. Off in
  the right-click menu, as for two IonoTTY windows with one VFO each.
- Right-click: SDR settings, which of two IonoTTY windows it works, colours.

## Tools

- `tools/hpsdr_emu.py WAV` acts as the SDR (written from his server's source).
- `tools/n1mm_emu.py` sends RadioInfo as N1MM does.
- `sdr_rec` (Linux/macOS build) records a VFO's two antennas to a WAV.
- `tests/test_iqrx.c`: sidebands, folding, phase and level.

## Not done yet

Reception and the frequencies were confirmed on a TRX-DUO; N1MM and the DXLog
window are checked with imitations only. The Mac version is still to come.
