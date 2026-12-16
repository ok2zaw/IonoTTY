#!/usr/bin/env python3
"""cf32_to_wav.py — a two-antenna IQ recording (IonoSpotter's [record] pair,
A.cf32 + A-b.cf32, or any two coherent complex float32 files) to a stereo
WAV for STEREO RX: left = antenna A, right = antenna B, as a USB receiver
tuned to DIAL would hear them (0 … 3.2 kHz audio, 11025 Hz).

  cf32_to_wav.py A.cf32 [B.cf32] --dial 14080000 OUT.wav
  cf32_to_wav.py A.cf32 --rtty 14082125 OUT.wav     # the mark at 2125 Hz audio

B is taken from A's .meta (pair_b:) when not given; the rate and the centre
from the .meta too (rate_hz:, center_hz:; "RF-inverted" conjugates), or
--rate / --centre. Both channels get ONE common scale, so the antennas keep
their real level difference. --start / --secs cut a part.

numpy only. GPL-3.0-or-later."""
import argparse
import os
import re
import sys
import wave

import numpy as np

FS_OUT = 11025
CHUNK_S = 20.0
GUARD_S = 0.5


def meta(path):
    try:
        return open(path + ".meta", encoding="utf-8", errors="replace").read()
    except OSError:
        return ""


def meta_num(text, *keys):
    for k in keys:
        m = re.search(re.escape(k) + r"\s*([-+0-9.eE]+)", text)
        if m:
            return float(m.group(1))
    return None


def to_audio(x, rate, f_rel, n_out):
    """Complex IQ at `rate`, the dial `f_rel` Hz from its centre → n_out real
    audio samples at FS_OUT (the band dial … dial + 3.2 kHz)."""
    n = len(x)
    X = np.fft.fft(x)
    df = rate / n
    k0 = int(round(f_rel / df))
    kb = int(3200.0 / df)
    taper = max(1, int(100.0 / df))
    Y = np.zeros(n_out, dtype=np.complex128)
    idx = (k0 + np.arange(kb)) % n
    w = np.ones(kb)
    w[:taper] = 0.5 - 0.5 * np.cos(np.pi * np.arange(taper) / taper)
    w[-taper:] = w[:taper][::-1]
    if kb >= n_out // 2:
        kb = n_out // 2 - 1
    Y[:kb] = X[idx[:kb]] * w[:kb]
    y = np.fft.ifft(Y) * (n_out / n)
    return np.real(y)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("files", nargs="+", help="A.cf32 [B.cf32] OUT.wav")
    ap.add_argument("--dial", type=float, help="USB dial frequency, Hz")
    ap.add_argument("--rtty", type=float, help="the mark's RF frequency, Hz (dial = mark − --mark)")
    ap.add_argument("--mark", type=float, default=2125.0)
    ap.add_argument("--rate", type=float)
    ap.add_argument("--centre", type=float)
    ap.add_argument("--conj", action="store_true")
    ap.add_argument("--start", type=float, default=0.0)
    ap.add_argument("--secs", type=float)
    a = ap.parse_intermixed_args()
    if len(a.files) not in (2, 3) or not a.files[-1].lower().endswith(".wav"):
        ap.error("A.cf32 [B.cf32] OUT.wav")
    a.a, a.b, a.out = a.files[0], a.files[1] if len(a.files) == 3 else None, a.files[-1]
    m = meta(a.a)
    b = a.b
    if not b:
        hit = re.search(r"^pair_b:\s*(.+)$", m, re.M)
        if not hit:
            ap.error("no B file and no pair_b in A's .meta")
        b = os.path.join(os.path.dirname(a.a), hit.group(1).strip())
    rate = a.rate or meta_num(m, "rate_hz:", "rate=")
    centre = a.centre if a.centre is not None else meta_num(m, "center_hz:", "center_hz=")
    if not rate or centre is None:
        ap.error("no rate/centre: give --rate and --centre")
    conj = a.conj or "RF-inverted" in m
    if a.dial is None and a.rtty is None:
        ap.error("give --dial or --rtty")
    dial = a.dial if a.dial is not None else a.rtty - a.mark
    f_rel = dial - centre
    if abs(f_rel) > rate / 2:
        ap.error(f"the dial is {f_rel:+.0f} Hz from the centre, outside ±{rate / 2:.0f}")
    xa = np.memmap(a.a, dtype=np.complex64, mode="r")
    xb = np.memmap(b, dtype=np.complex64, mode="r")
    n_all = min(len(xa), len(xb))
    s0 = int(a.start * rate)
    s1 = n_all if a.secs is None else min(n_all, s0 + int(a.secs * rate))
    if s1 <= s0:
        ap.error("nothing to convert")
    step = int(CHUNK_S * rate)
    g = int(GUARD_S * rate)
    outs = [[], []]
    pos = s0
    while pos < s1:
        lo, hi = max(s0, pos - g), min(s1, pos + step + g)
        for ch, x in enumerate((xa, xb)):
            seg = np.asarray(x[lo:hi], dtype=np.complex128)
            if conj:
                seg = np.conj(seg)
            n_out = int(round(len(seg) * FS_OUT / rate))
            y = to_audio(seg, rate, f_rel, n_out)
            c0 = int(round((pos - lo) * FS_OUT / rate))
            c1 = c0 + int(round((min(pos + step, s1) - pos) * FS_OUT / rate))
            outs[ch].append(y[c0:c1])
        pos += step
    ya, yb = np.concatenate(outs[0]), np.concatenate(outs[1])
    n = min(len(ya), len(yb))
    ya, yb = ya[:n], yb[:n]
    peak = max(np.max(np.abs(ya)), np.max(np.abs(yb)), 1e-30)
    sc = 0.7 / peak                     # one scale for both antennas
    pcm = np.empty(2 * n, dtype=np.int16)
    pcm[0::2] = np.clip(ya * sc * 32767, -32768, 32767).astype(np.int16)
    pcm[1::2] = np.clip(yb * sc * 32767, -32768, 32767).astype(np.int16)
    with wave.open(a.out, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(FS_OUT)
        w.writeframes(pcm.tobytes())
    ra = 10 * np.log10(np.mean(ya ** 2) + 1e-30)
    rb = 10 * np.log10(np.mean(yb ** 2) + 1e-30)
    print(f"{a.out}: {n / FS_OUT:.1f} s, dial {dial:.0f} Hz ({f_rel:+.0f} from the centre), "
          f"B against A {rb - ra:+.1f} dB{' (conjugated)' if conj else ''}", file=sys.stderr)


if __name__ == "__main__":
    main()
