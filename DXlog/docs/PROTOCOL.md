# IonoTTY → DXLog window protocol

- **Transport:** UDP unicast to `127.0.0.1`, default port **52060** (do not use 12060, which N1MM/DXLog UDP broadcasts use). IonoTTY only sends and expects no reply.
- **Encoding:** UTF-8 (ASCII in practice).
- **Messages:** one message per line, `COMMAND|data`, terminated by `\n`. One datagram may carry several messages (max. 1400 bytes). A line break inside decoded text is encoded as the two characters `\` `n`.

| Command | When | Example |
|---|---|---|
| `HELLO|<name version>` | at start | `HELLO|IonoTTY 1.2` |
| `TXT|<text>` | decoded text | `TXT|CQ TEST OK2ZAW OK2ZAW\n` |
| `TX|<text>` | text IonoTTY transmits (DXLog windows 1.5.0+ show it in another colour, older ones ignore it) | `TX|\nDL1ABC 599 001\n` |
| `CALL|<callsign>` | optional, put a call directly into the log | `CALL|DL1ABC` |
| `CLR|` | clear the window | `CLR|` |
| `VFO|<A or B> <kHz> <LSB or USB>` | only on port 52068 (window *IonoTTY other VFO*): the VFO the next text is from; at each change and every 2 s | `VFO|B 14092.50 LSB` |

**Sending:** buffer the characters and send after each space or line end, and at the latest 150 ms after the first buffered character (driven by a separate timer). Do not trim spaces. Socket errors are ignored (fire and forget).

# IonoTTY → DXLog waterfall window
UDP unicast, default port **52064** (**52069** for the SDR's VFO B while both are received), one binary datagram per spectrum frame (about 5 to 10 per second, up to 1272 bytes). A lost datagram is a missing row. Little endian; the layout is also in `win/dxwf.h`.

| Offset | Type | Meaning |
|---|---|---|
| 0 | 4 bytes | `IWF1` |
| 4 | u16 | header length, 72 (the values start there; it may grow) |
| 6 | u16 | flags: 1 = transmitted signal, 2 = mirrored (high audio left), 4 = LSB (RF = VFO − audio), 8 / 16 = of the SDR's VFO A / B |
| 8 | u32 | sequence number |
| 12, 16 | f32 | audio frequency of the first value, step (Hz) |
| 20, 24 | f32 | shown range: lower edge, width (Hz) |
| 28, 32, 36 | f32 | mark, space (Hz), baud |
| 40, 44 | f32 | dB of a value 0, dB per step |
| 48 | f32 | noise floor (dB) |
| 52, 56 | f32 | spectrum scale: dB per division (6 divisions), dB at the bottom |
| 60, 62 | u16 | number of values, reserved |
| 64 | f64 | VFO (Hz), 0 = not known |
| 72 | u8 × n | values, audio frequency rising |

# DXLog SDR window ↔ IonoTTY
UDP on `127.0.0.1`, port **52066** (a second IonoTTY **52067**), ASCII text `IONOSDR1;key=value;key=value;…`. IonoTTY answers every datagram with its state, to the sender's port. The window sends at least twice a second and at once when DXLog's frequency changes. Frequencies are in Hz as the radio shows them.

Requests (any number in one datagram):

| Key | Value |
|---|---|
| `dx1`, `dx2` | DXLog's radio 1 / 2 (SO2V: VFO A / B), 0 = not known |
| `src1`, `src2` | what VFO A / B follows: `here`, `tci`, `n1mm`, `dxlog` |
| `hz1`, `hz2` | sets VFO A / B; ignored while it follows something |
| `mode` | `A`, `B`, `AS`, `BS` (S = Stereo RX, opens its window) |
| `vfo` | `A`, `B`: that VFO as it was left, with one antenna or Stereo RX; no window comes up |
| `ant` | `1`, `2` |
| `both` | `1`, `0`: decode the other VFO too |
| `show` | `band`, `sdr`, `main`: brings that window up |

State: `ver`, `rx` (`off`, `search`, `busy`, `run`), `ip`, `mode`, `ant`, `in1`, `in2` (dBFS), `same` (1 = both receivers have one input), `both`, for each VFO `hz1`, `sb1` (`LSB`, `USB`), `src1`, `led1` (1 = it has a frequency from its source), `st1` (1 = Stereo RX runs on it) and `gain1` (dB, with a station); `gain` is that of the VFO in use. With `rx=off` nothing else is certain.

# GRITTY interface (used by the GRITTY window)
GRITTY is a TCP server (default port 7500) that sends JSON lines. After a line containing `mtSystemInfo`, the client sends
`{"Command":"cmdRequestMessageTypes","Arguments":["mtCorrChar"]}` + CRLF.
Each `mtCorrChar` message contains `Ch`, `NewLine`, `Weak`, `WordKind` (`ctCall`, `ctExchange`, `ctDe`, `ctCQ`…) and `DeleteCount` (the number of previously shown characters to delete before appending). Source: the GrittyClient demo on [dxatlas.com/gritty](https://www.dxatlas.com/gritty/).
