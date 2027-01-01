#!/usr/bin/env python3
"""gen_contest.py — RTTY test recordings of contest exchanges.

What OK2ZAW hears while running: one caller after another, each with the
exchange of that contest. NN_name.csv lists what belongs in DXLog's entry
fields: call, rcvd, recinfo (the first and second exchange field of DXLog's
contest definition file, named in the column "definition" of manifest.csv).

Each contest twice: "clean" (30 dB, plain format) and "mixed" (+6 dB in
3 kHz; dashes, exchange sent once or three times, call at the end, zeros
left out where operators do so).
45.45 Bd, mark 2125 Hz, space 2295 Hz, 16-bit mono 11025 Hz.

usage: gen_contest.py OUTDIR [--fs 11025] [--seed 2027] [--qsos 8]
GPL-3.0-or-later."""
import argparse
import csv
import os
import random
import sys
import wave

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_testset import baudot_bits, fsk  # noqa: E402

ME = "OK2ZAW"
# prefix, state or province, CQ zone
NA = [("K1", "MA", "05"), ("W2", "NY", "05"), ("N3", "PA", "05"), ("K4", "FL", "05"), ("W5", "TX", "04"),
      ("N6", "CA", "03"), ("K7", "WA", "03"), ("W8", "OH", "04"), ("AA9", "IL", "04"), ("K0", "MN", "04"),
      ("VE1", "NS", "05"), ("VE2", "QC", "05"), ("VE3", "ON", "04"), ("VA7", "BC", "03")]
DX = [("DL1", "14"), ("G4", "14"), ("UA9", "17"), ("JA1", "25"), ("LZ2", "20"), ("PY2", "11"), ("OH2", "15"), ("VK2", "30")]
EA = [("EA4", "M"), ("EA3", "B"), ("EA5", "V"), ("EA7", "SE"), ("EA1", "LU"), ("EA8", "TF")]


def suffix(rng):
    return "".join(rng.choice("ABCDEFGHIJKLMNOPQRSTUVWXYZ") for _ in range(rng.choice([2, 3])))


def nr(rng, mixed):
    n = rng.randint(3, 1400)
    return str(n) if mixed and rng.random() < 0.5 else f"{n:03d}"


def na(rng):
    p, sp, z = rng.choice(NA)
    return p + suffix(rng), sp, z


def dx(rng):
    p, z = rng.choice(DX)
    return p + suffix(rng), z


def cqww(rng, i, m):
    if i % 2 == 0:
        c, sp, z = na(rng)
        return c, [z, sp]
    c, z = dx(rng)
    return c, [z]


def arrl(rng, i, m):
    if i % 2 == 0:
        c, sp, _ = na(rng)
        return c, [sp]
    return dx(rng)[0], [nr(rng, m)]


def wpx(rng, i, m):
    return (na(rng)[0] if i % 2 else dx(rng)[0]), [nr(rng, m)]


def bartg(rng, i, m):
    t = 13 * 60 + 5 + 2 * i
    return dx(rng)[0], [nr(rng, m), f"{t // 60:02d}{t % 60:02d}"]


def ea(rng, i, m):
    if i % 2 == 0:
        p, prov = rng.choice(EA)
        return p + suffix(rng), [prov]
    return dx(rng)[0], [nr(rng, m)]


def jarts(rng, i, m):
    return dx(rng)[0], ["00" if i == 3 else str(rng.randint(18, 88))]


CONTESTS = [("cqww-rtty", "CQWWR.txt", cqww), ("arrl-roundup", "ARRL_RTTY.txt", arrl), ("cqwpx-rtty", "CQWPXR.txt", wpx),
            ("bartg-hf", "BARTG_HF.txt", bartg), ("ea-rtty", "EA_RTTY.txt", ea), ("jarts", "JARTS.txt", jarts),
            ("sartg-ww", "SARTG.txt", wpx)]


def exchange(rng, call, ex, mixed):
    if not mixed:
        return f"{ME} 599 {' '.join(ex)} {' '.join(ex)} DE {call}"
    k = rng.randrange(4)
    if k == 0:
        return f"599-{'-'.join(ex)}-{'-'.join(ex)} {call}"
    if k == 1:
        return f"TU 599 {' '.join(ex)} {call}"
    if k == 2:
        return f"{ME} {call} 599 {' '.join(' '.join([e] * 3) for e in ex)}"
    return f"{call} 599 {' '.join(ex)} {' '.join(ex)} {call}"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("outdir")
    ap.add_argument("--fs", type=int, default=11025)
    ap.add_argument("--seed", type=int, default=2027)
    ap.add_argument("--qsos", type=int, default=8)
    a = ap.parse_args()
    os.makedirs(a.outdir, exist_ok=True)
    fs, mark, space, amp, man = a.fs, 2125.0, 2295.0, 0.2, []
    jobs = [(c, m) for c in CONTESTS for m in (False, True)]
    for i, ((name, definition, make), mixed) in enumerate(jobs, 1):
        rng = random.Random(a.seed * 1000 + i)
        rng_np = np.random.default_rng(a.seed * 1000 + i)
        overs, rows = [], []
        for q in range(a.qsos):
            call, ex = make(rng, q, mixed)
            overs += [f"{call} {call}", exchange(rng, call, ex, mixed)]
            rows.append([call, ex[0], ex[1] if len(ex) > 1 else ""])
        pieces = [np.zeros(int(1.5 * fs), dtype=np.complex128)]
        for ov in overs:
            pieces += [fsk(baudot_bits("\r\n" + ov + " \r\n", lead_bits=0.4 * 45.45), fs, 45.45, mark, space),
                       np.zeros(int(1.2 * fs), dtype=np.complex128)]
        x = amp * np.real(np.concatenate(pieces))
        snr = 6 if mixed else 30
        x += rng_np.standard_normal(len(x)) * np.sqrt(amp ** 2 / 2 / 10 ** (snr / 10) * (fs / 2) / 3000)
        base = f"{i:02d}_{name}_{'mixed' if mixed else 'clean'}"
        with wave.open(os.path.join(a.outdir, base + ".wav"), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(fs)
            w.writeframes(np.clip(np.round(x * 32767), -32768, 32767).astype("<i2").tobytes())
        with open(os.path.join(a.outdir, base + ".txt"), "w", newline="\n") as f:
            f.write("\n".join(overs) + "\n")
        with open(os.path.join(a.outdir, base + ".csv"), "w", newline="") as f:
            csv.writer(f).writerows([["call", "rcvd", "recinfo"]] + rows)
        man.append([base + ".wav", definition, snr, len(rows), round(len(x) / fs, 1)])
        print(*man[-1])
    with open(os.path.join(a.outdir, "manifest.csv"), "w", newline="") as f:
        csv.writer(f).writerows([["file", "definition", "snr_db_3khz", "qsos", "seconds"]] + man)


if __name__ == "__main__":
    main()
