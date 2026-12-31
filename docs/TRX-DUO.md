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

## Tools

- `tools/hpsdr_emu.py WAV` acts as the SDR (written from his server's source).
- `sdr_rec` (Linux/macOS build) records a VFO's two antennas to a WAV.
- `tests/test_iqrx.c`: sidebands, folding, phase and level.

## Not done yet

Checked with the emulator only, not on a TRX-DUO. The DXLog window (frequency,
antenna, radio 1 / 2, STEREO) and the Mac version are still to come.
