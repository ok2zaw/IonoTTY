# STEREO RX — two antennas, one clock (branch `stereo-rx`)

Status 2026-12-12: steps 1–9 of the plan done on the branch: the combiner,
its gate, synthetic stereo recordings with CER per mode, ionotty.exe
(Settings → Channel "Stereo RX", the Stereo RX window, right-click null in
the spectrum), "null the stronger station on the pair", the IQ-pair
converter, the guides. Not merged to main; not yet tried on a real radio. Design and plan:
the STEREO RX design document; the method is IonoSpotter's two-antenna
phasing (OK1HRA, `docs/PHASING.md` there), `third_party/ionospotter/phase2x2.h`.

## What it does

`core/diversity.c` turns the left and right audio channels (antenna A and B
of two receivers on one clock) into analytic signals and combines them with
one complex weight each, `y = Re(c_A·a_A + c_B·a_B)`, before the RTTY front
end. Decoders A/B/C see an ordinary mono signal.

The estimates come from the pair itself: in every moment the stronger tone
(mark or space) is the station and the other tone holds only noise and
interference at the same frequencies. A sample counts only when its tone was
on for a whole boxcar before and after it (the boxcar is k/shift long, so the
other tone sits in a null). Weights: max SINR, `w ∝ R_n⁻¹·v`.

| mode | weight |
| --- | --- |
| L, R, SUM | one antenna, or (L+R)/2 as the old "L+R" source |
| MANUAL | B turned by a phase and scaled by a ratio against A |
| MRC | `diag(R_n)⁻¹·v`, never a null |
| AUTO | MRC; R_n's correlation used (a null) once its coherence held 0.4 for 2 s, until under 0.3 |
| NULL:f | `R_q⁻¹·v`, R_q the band around f (a carrier, a station beside the pair) |
| OTHER | the minor eigenvector of R_s: the stronger station ON the pair is nulled, the weaker one stays (Linrad's "O") |

In MRC and AUTO the adaptive weight competes with A alone and B alone on the
same estimates (0.5 dB hysteresis), and loses to them when the station's own
coherence is under 0.5 (receivers without a common LO). Continuity as in
IonoSpotter: aligned to the previous weight, anchored on the reference
antenna by ≤ 10° an update, ramped (0.25 s a new direction), output noise at
A's level. A clipping input puts the other antenna alone for 1 s.

## Gate (`tests/test_div.c`)

Exact output SNR from the applied coefficients and the known gains.

```
STEREO RX combiner gate
  equal SNR, MRC                     gain  +2.98 dB  (est L  15.3 R  15.4 out  18.3, coh 0.00, null 0, pick 0, ref 0)
  equal SNR, AUTO                    gain  +2.99 dB  (est L  15.5 R  15.4 out  18.7, coh 0.01, null 0, pick 0, ref 1)
  equal SNR, L+R (reference)         gain  +1.34 dB  (est L -120.0 R -120.0 out -120.0, coh 0.00, null 0, pick 0, ref 0)
  B a copy of A, AUTO                gain  +0.00 dB  (est L  15.5 R  15.5 out  15.5, coh 1.00, null 1, pick 0, ref 0)
  B deaf, AUTO                       gain  +0.00 dB  (est L  15.7 R  -7.3 out  15.7, coh 0.00, null 0, pick 1, ref 0)
  B 6 dB weaker, AUTO                gain  +0.95 dB  (est L  15.6 R   9.3 out  16.5, coh 0.00, null 0, pick 0, ref 0)
  coherent wideband QRN +20 dB, AUTO gain +18.98 dB  (est L  12.4 R  14.5 out  36.0, coh 0.99, null 1, pick 0, ref 1)  SIR +43.1 dB
  coherent wideband QRN +20 dB, MRC  gain  +3.04 dB  (est L  12.1 R  13.9 out  17.4, coh 0.99, null 0, pick 0, ref 1)  SIR  +5.0 dB
  coherent wideband QRN +20 dB, NULL gain +18.97 dB  (est L  12.2 R  14.5 out  36.7, coh 0.99, null 0, pick 0, ref 1)  SIR +40.3 dB
  carrier 1500 Hz +14 dB, NULL       gain +16.65 dB  (est L  14.1 R  14.8 out  21.6, coh 0.64, null 0, pick 0, ref 0)  SIR +49.6 dB
  R turning 10 deg/s, AUTO           gain  +2.81 dB  (est L  15.7 R  15.1 out  18.2, coh 0.00, null 0, pick 0, ref 0)
  manual 0 deg 0 dB on in-phase      gain  +3.01 dB  (est L -120.0 R -120.0 out -120.0, coh 0.00, null 0, pick 0, ref 0)
all passed
```

## Synthetic stereo recordings (`tools/gen_stereo.py`, `tools/run_div.sh`)

16 recordings, 12 overs each (20 calls, 8 serials), 45.45 Bd / 170 Hz.
SNR = the station on antenna A over all noise on A in 3 kHz.
`python3 tools/gen_stereo.py DIR && tools/run_div.sh DIR build/decode_wav`
(`IONOTTY_DEC=C` for decoder C). CER %, calls copied.

### Decoder C (DeepRTTY)

```
file                                                      auto                       l                     mrc                       r                     sum
01_equal_-6dB                             0.0%  20/20    8/8       0.8%  20/20    8/8       0.0%  20/20    8/8       0.0%  20/20    8/8       0.0%  20/20    8/8   
02_equal_-9dB                             0.4%  19/20    8/8       2.0%  16/20    8/8       0.4%  19/20    8/8       2.8%  17/20    7/8       0.4%  19/20    8/8   
03_equal_-12dB                            0.4%  19/20    8/8      17.6%   6/20    2/8       0.4%  19/20    8/8      19.7%   6/20    3/8       3.0%  14/20    7/8   
04_fade-indep_+0dB                        2.4%  18/20    8/8       1.2%  20/20    8/8       2.4%  18/20    8/8       6.8%  16/20    7/8       2.8%  19/20    8/8   
05_fade-indep_-4dB                       11.2%  15/20    5/8      17.1%  14/20    4/8      11.2%  15/20    5/8       8.4%  16/20    7/8      13.1%  16/20    4/8   
06_fade-indep_-8dB                        8.4%  14/20    8/8      24.7%  10/20    4/8       8.4%  14/20    8/8      23.4%  12/20    6/8      10.5%  11/20    8/8   
07_local-qrn-15dB_+0dB                    0.0%  20/20    8/8       0.0%  20/20    8/8       0.0%  20/20    8/8       0.0%  20/20    8/8       0.0%  20/20    8/8   
08_local-qrn-15dB_-6dB                    2.0%  20/20    8/8       2.0%  20/20    8/8       2.0%  20/20    8/8       2.0%  20/20    8/8       2.0%  20/20    8/8   
09_local-qrn-15dB_-12dB                   0.0%  20/20    8/8       2.4%  16/20    7/8       0.0%  20/20    8/8       0.4%  19/20    8/8       0.0%  20/20    8/8   
10_qrm-rtty_+40Hz_same-level_+10dB        3.8%  20/20    8/8     100.0%   0/20    4/8      66.3%  15/20    8/8     111.1%   1/20    1/8      48.7%  20/20    8/8   
11_qrm-rtty_+40Hz_+6dB-stronger_+10dB   111.4%   0/20    0/8     111.4%   0/20    0/8     111.4%   0/20    0/8     111.4%   0/20    0/8      60.8%  16/20    8/8   
12_qrm-rtty_+250Hz_+20dB-stronger_+3dB    1.2%  20/20    8/8       1.2%  20/20    8/8       1.2%  20/20    8/8       1.2%  20/20    8/8       1.2%  20/20    8/8   
13_phase-turning-10dps_-8dB               0.0%  20/20    8/8       0.4%  19/20    8/8       0.0%  20/20    8/8       0.4%  19/20    8/8      25.1%  11/20    4/8   
14_no-common-lo-halfHz_-8dB               0.8%  18/20    8/8       0.0%  20/20    8/8       0.8%  18/20    8/8       0.8%  18/20    8/8      23.5%   4/20    3/8   
15_b-10dB-weaker_-8dB                     0.4%  19/20    8/8       0.4%  19/20    8/8       0.4%  19/20    8/8      77.0%   0/20    0/8       2.1%  19/20    7/8   
16_b-deaf_-8dB                            0.0%  20/20    8/8       0.0%  20/20    8/8       0.0%  20/20    8/8     100.0%   0/20    0/8       7.9%  11/20    6/8   
TOTAL (mean CER, calls, nrs)              8.9% 282/320 117/128    17.6% 240/320 101/128    12.8% 277/320 117/128    29.1% 204/320  87/128    12.6% 260/320 111/128 
```

### Decoder A

```
file                                                      auto                       l                     mrc                       r                     sum
01_equal_-6dB                            23.9%  18/20    8/8      22.6%  17/20    7/8      23.9%  18/20    8/8      19.8%  18/20    7/8      18.9%  18/20    8/8   
02_equal_-9dB                            22.5%  14/20    8/8      18.6%  13/20    2/8      22.5%  14/20    8/8      26.9%   7/20    5/8      17.4%  13/20    8/8   
03_equal_-12dB                           19.7%  15/20    6/8      64.4%   0/20    0/8      19.7%  15/20    6/8      65.2%   0/20    1/8      43.8%   2/20    2/8   
04_fade-indep_+0dB                       21.7%  16/20    8/8      16.5%  16/20    8/8      21.7%  16/20    8/8      24.1%  13/20    6/8      20.1%  15/20    7/8   
05_fade-indep_-4dB                       33.5%   9/20    2/8      43.4%   9/20    2/8      33.5%   9/20    2/8      25.1%  10/20    6/8      34.3%   9/20    2/8   
06_fade-indep_-8dB                       32.2%  11/20    8/8      51.0%   6/20    3/8      32.2%  11/20    8/8      44.4%   4/20    6/8      43.9%   7/20    4/8   
07_local-qrn-15dB_+0dB                    9.7%  20/20    8/8      15.9%  19/20    8/8      11.0%  20/20    8/8      10.6%  20/20    8/8       8.4%  20/20    8/8   
08_local-qrn-15dB_-6dB                    6.0%  20/20    8/8      10.8%  20/20    8/8      13.1%  20/20    8/8      18.3%  19/20    8/8       4.8%  20/20    8/8   
09_local-qrn-15dB_-12dB                  10.2%  20/20    8/8      22.0%  10/20    5/8      14.7%  19/20    8/8      13.9%  16/20    6/8      19.6%  18/20    8/8   
10_qrm-rtty_+40Hz_same-level_+10dB       11.5%  20/20    8/8     105.7%   0/20    0/8      73.6%   8/20    7/8     108.4%   0/20    0/8      27.2%  17/20    8/8   
11_qrm-rtty_+40Hz_+6dB-stronger_+10dB   115.9%   0/20    0/8     115.5%   0/20    0/8     116.3%   0/20    0/8     115.9%   0/20    0/8      64.9%  17/20    8/8   
12_qrm-rtty_+250Hz_+20dB-stronger_+3dB   28.5%  10/20    6/8      98.0%   0/20    0/8      98.0%   0/20    0/8      98.0%   0/20    0/8      85.5%   0/20    0/8   
13_phase-turning-10dps_-8dB              16.5%  20/20    8/8      13.7%  14/20    8/8      16.5%  20/20    8/8      20.0%  13/20    5/8      42.7%   7/20    4/8   
14_no-common-lo-halfHz_-8dB              17.6%   7/20    8/8      20.8%  11/20    8/8      17.6%   7/20    8/8      22.7%   9/20    5/8      52.2%   1/20    1/8   
15_b-10dB-weaker_-8dB                    16.6%  13/20    8/8      18.7%  15/20    7/8      16.6%  13/20    8/8     100.0%   0/20    0/8      31.5%   4/20    3/8   
16_b-deaf_-8dB                           18.1%  15/20    7/8      17.6%  15/20    7/8      18.1%  15/20    7/8     100.0%   0/20    0/8      42.7%   1/20    3/8   
TOTAL (mean CER, calls, nrs)             25.3% 228/320 109/128    41.0% 165/320  73/128    34.3% 205/320 102/128    50.8% 129/320  63/128    34.9% 169/320  82/128 
```

## Reading

- AUTO is the best mode overall with both decoders: decoder C 8.9 % CER and
  282/320 calls against 17.6 % / 240 for antenna A alone and 12.6 % / 260 for
  the old L+R; decoder A 25.3 % / 228 against 41.0 % / 165.
- Equal antennas at −12 dB: +3 dB of MRC turns 6/20 calls into 19/20 (C).
- A second station on the pair (+40 Hz, same level, from another direction):
  AUTO nulls it — C 3.8 % against 100 % on either antenna.
- Local coherent noise and a 20 dB stronger station 250 Hz away are handled
  by AUTO; decoder C alone already copes with the latter.
- One antenna much weaker or deaf, phase turning 10°/s, receivers without a
  common LO: AUTO stays at the better antenna's copy (never below it).
- A co-channel station STRONGER than ours (case 11): every adaptive mode
  steers onto it; mode OTHER (below) is the answer.
- Decoder A's CER is noisy between runs (one realisation a case); the
  decoder C table is the steadier picture.

## A stronger station on our frequency (mode OTHER)

The tone decision is by power, so a stronger station on the pair from another
direction becomes "the station" (case 11: 0/20 calls in every other mode).
OTHER takes the weight orthogonal to that station's signature:

| case | AUTO | OTHER |
| --- | --- | --- |
| 10: second station +40 Hz, same level — decoder A | 11.5 % / 20 calls | 114 % / 0 |
| 10: decoder C | 3.8 % / 20 | 111 % / 0 |
| 11: second station +40 Hz, 6 dB stronger — decoder A | 116 % / 0 | 31.8 % / 18 |
| 11: decoder C | 111 % / 0 | 45.7 % / 20 |

So OTHER is the operator's choice when the wrong station is copied; it is in
the Stereo RX window and in the spectrum's right-click menu. (Decoder-driven
weights, IonoSpotter's "layer 2", would not help here: the decoder itself
copies the stronger station. For a station as loud as ours, AUTO's
tone-by-tone estimates already work as layer 2 does.)

## In ionotty.exe

- Settings → Channel: "Stereo RX: L = ant. A, R = ant. B" (`source=3`).
  Sound card or TCI, whatever brings the two antennas on L and R. An MMTTY
  host's sound-source command leaves Stereo RX alone.
- Settings → Stereo RX (two antennas)…: mode, manual phase / ratio sliders,
  null frequency / width, averaging; SNR on A, B and the output, gain over
  the better antenna, what is in use, noise coherence, the weight as a
  phasor; Hold weight (the weight in use → Manual).
- Right-click in the spectrum: null the signal there, null the stronger
  station on the pair, Auto. The nulled band is drawn red.
- The tones follow decoder A's AFC. The status line shows the gain.
- ini: `div_mode` (0 Auto, 1 MRC, 2 Null, 3 Manual, 4 A+B, 5 A, 6 B,
  7 Other), `div_phase`, `div_ratio`, `div_null_hz`, `div_null_bw`, `div_tc`.
- Built with GCC/MinGW only (C99 complex); an MSVC build has no Stereo RX.

![The Stereo RX window](stereo-rx.png)

## Real recordings: IonoSpotter's IQ pairs

`tools/cf32_to_wav.py A.cf32 [B.cf32] --dial HZ OUT.wav` (or `--rtty MARK_HZ`)
turns a recorded pair (IonoSpotter `[record]` of a phased band: `A.cf32` and
`A-b.cf32`, rate / centre / pair from the `.meta`) into the stereo WAV a USB
receiver at the dial would give, one common scale for both. Then
`IONOTTY_DIV=AUTO decode_wav OUT.wav`, `tools/run_div.sh`, or
`ionotty.exe --wav OUT.wav` with the channel on Stereo RX.
