#!/usr/bin/env python3
"""gen_stereo.py — synthetic two-antenna (stereo) RTTY recordings for
STEREO RX (core/diversity.c). Left = antenna A, right = antenna B, one clock.

Every source reaches antenna k with its own complex gain (its "direction"):
the station h_k, a coherent noise source (a local PV inverter, a powerline)
g_k, a second RTTY station q_k; each antenna adds its own white noise.
Scenarios: equal antennas, independent fading on each, a coherent local
noise, a second station on or beside the frequency from elsewhere, the
phase between the receivers turning, receivers without a common LO, one
antenna much weaker.

SNR: the station's power on antenna A over all the noise on A in 3 kHz.

usage: gen_stereo.py OUTDIR [--fs 11025] [--seed 2027]
Writes NN_name.wav (16-bit stereo), NN_name.txt (reference) and
manifest.csv. Uses gen_testset.py's modulator. GPL-3.0-or-later."""
import argparse
import csv
import math
import os
import random
import sys
import wave

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_testset as gt  # noqa: E402


def analytic_noise(n, rng_np):
    """Complex white noise with positive frequencies only, E|w|² = 1."""
    w = rng_np.standard_normal(n) + 1j * rng_np.standard_normal(n)
    W = np.fft.fft(w)
    W[n // 2:] = 0
    w = np.fft.ifft(W)
    return w / np.sqrt(np.mean(np.abs(w) ** 2))


def render(cfg, fs, rng, rng_np):
    baud, mark, shift = 45.45, 2125.0, 170.0
    space = mark + shift
    me, overs = gt.make_overs(rng, cfg.get("overs", 12))
    pieces = [np.zeros(int(1.5 * fs), dtype=np.complex128)]
    for ov in overs:
        pieces.append(gt.fsk(gt.baudot_bits("\r\n" + ov + " \r\n", lead_bits=0.4 * baud), fs, baud, mark, space))
        pieces.append(np.zeros(int(2.0 * fs), dtype=np.complex128))
    sig = np.concatenate(pieces)
    n = len(sig)
    t = np.arange(n) / fs
    amp = 0.1
    h = cfg.get("h", (1.0, np.exp(1j * 1.0)))
    a = amp * sig * h[0]
    b = amp * sig * h[1]
    spread = cfg.get("fade")
    if spread:                                   # independent QSB on each antenna
        a = a * gt.gauss_process(n, fs, spread, rng_np)
        b = b * gt.gauss_process(n, fs, spread, rng_np)
    rot = cfg.get("rot", 0.0)                    # the receivers' phase turning
    lo = cfg.get("lo", 0.0)                      # B on its own LO, Hz off
    if rot or lo:
        b = b * np.exp(1j * (np.deg2rad(rot) * t + 2 * np.pi * lo * t))
    # a second station from another direction
    q = cfg.get("qrm")
    if q:
        df, rel_db, gq = q
        _, ov2 = gt.make_overs(rng, 14)
        s2 = gt.fsk(gt.baudot_bits("  ".join(ov2)), fs, baud, mark + df, space + df)
        s2 = np.concatenate([np.zeros(int(0.7 * fs), dtype=np.complex128), s2])
        s2 = np.resize(s2, n) if len(s2) < n else s2[:n]
        a2 = amp * 10 ** (rel_db / 20)
        a = a + a2 * gq[0] * s2
        b = b + a2 * gq[1] * s2 * (np.exp(1j * 2 * np.pi * lo * t) if lo else 1)
    # noise on A in 3 kHz from the SNR; part of it may be one coherent source
    ps = amp ** 2 / 2.0
    p_noise = ps / 10 ** (cfg["snr"] / 10) * (fs / 2) / 3000.0       # whole band
    coh_db = cfg.get("qrn_db")                   # coherent over independent
    p_ind, p_coh = p_noise, 0.0
    if coh_db is not None:
        p_coh = p_noise / (1 + 10 ** (-coh_db / 10))
        p_ind = p_noise - p_coh
    ra = np.real(a) + rng_np.standard_normal(n) * math.sqrt(p_ind)
    rb = np.real(b) + rng_np.standard_normal(n) * math.sqrt(p_ind * cfg.get("b_noise", 1.0))
    if p_coh > 0:
        w = analytic_noise(n, rng_np) * math.sqrt(p_coh)
        g = cfg.get("g", (1.0, 0.8 * np.exp(1j * 2.5)))
        ra = ra + np.real(g[0] * w)
        rb = rb + np.real(g[1] * w * (np.exp(1j * 2 * np.pi * lo * t) if lo else 1))
    peak = max(np.max(np.abs(ra)), np.max(np.abs(rb)))
    if peak > 0.95:
        ra *= 0.95 / peak
        rb *= 0.95 / peak
    return ra, rb, overs


ANG = np.exp(1j * 1.0)
SET = []
for s in (-6, -9, -12):
    SET.append((f"equal_{s:+d}dB", dict(snr=s, h=(1.0, ANG))))
for s in (0, -4, -8):
    SET.append((f"fade-indep_{s:+d}dB", dict(snr=s, fade=0.2)))
for s in (0, -6, -12):
    SET.append((f"local-qrn-15dB_{s:+d}dB", dict(snr=s, qrn_db=15.0)))
SET += [
    ("qrm-rtty_+40Hz_same-level_+10dB", dict(snr=10, qrm=(40.0, 0.0, (1.0, np.exp(1j * 2.6)))) ),
    ("qrm-rtty_+40Hz_+6dB-stronger_+10dB", dict(snr=10, qrm=(40.0, 6.0, (1.0, 0.9 * np.exp(1j * 2.6)))) ),
    ("qrm-rtty_+250Hz_+20dB-stronger_+3dB", dict(snr=3, qrm=(250.0, 20.0, (1.0, np.exp(1j * 2.0)))) ),
    ("phase-turning-10dps_-8dB", dict(snr=-8, rot=10.0)),
    ("no-common-lo-halfHz_-8dB", dict(snr=-8, lo=0.5)),
    ("b-10dB-weaker_-8dB", dict(snr=-8, h=(1.0, 0.316 * ANG))),
    ("b-deaf_-8dB", dict(snr=-8, h=(1.0, 0.0))),
]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("outdir")
    ap.add_argument("--fs", type=int, default=11025)
    ap.add_argument("--seed", type=int, default=2027)
    a = ap.parse_args()
    os.makedirs(a.outdir, exist_ok=True)
    rows = []
    for i, (name, cfg) in enumerate(SET, 1):
        rng = random.Random(a.seed * 1000 + i)
        rng_np = np.random.default_rng(a.seed * 1000 + i)
        ra, rb, overs = render(cfg, a.fs, rng, rng_np)
        base = f"{i:02d}_{name}"
        pcm = np.empty(2 * len(ra), dtype=np.int16)
        pcm[0::2] = np.clip(ra * 32767, -32768, 32767).astype(np.int16)
        pcm[1::2] = np.clip(rb * 32767, -32768, 32767).astype(np.int16)
        with wave.open(os.path.join(a.outdir, base + ".wav"), "wb") as w:
            w.setnchannels(2)
            w.setsampwidth(2)
            w.setframerate(a.fs)
            w.writeframes(pcm.tobytes())
        with open(os.path.join(a.outdir, base + ".txt"), "w") as f:
            f.write("\n".join(overs) + "\n")
        rows.append([base, f"{len(ra) / a.fs:.1f}", repr({k: (str(v) if not isinstance(v, (int, float)) else v)
                                                          for k, v in cfg.items()})])
        print(base)
    with open(os.path.join(a.outdir, "manifest.csv"), "w", newline="") as f:
        csv.writer(f).writerows([["file", "seconds", "config"]] + rows)


if __name__ == "__main__":
    main()
