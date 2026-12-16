#!/usr/bin/env python3
"""gen_wae_qtc.py — RTTY test recordings of a WAE DX Contest with QTC traffic.

What a European station (OK2ZAW) hears from a DX station that works it and
then sends it a series of QTCs (time, call, serial of the DX station's own
earlier QSOs), as N1MM / DXLog macros send them:

  CQ WAE <dx> <dx> CQ
  OK2ZAW 599 123 123 OK2ZAW
  QTC 1/10 QRV?
  QTC 1/10 1/10
  1312 DL1ABC 015          <- ten lines, CR LF after each (default)
  ...
  END QTC 1/10 QSL?
  TU QSL QTC 1/10 73 <dx> TEST

Variants test the formats seen on the air (dashes, slashes, all lines on one
line, CR without LF, short times) and the usual channel impairments.
45.45 Bd, 170 Hz shift, mark 2125 Hz like set1/set2; mono 16-bit 11025 Hz.

Writes NN_name.wav, NN_name.txt (the exact text sent, one over a line),
NN_name.qtc.csv (series, line, time, call, nr as DXLog should log them) and
manifest.csv. Score with tools/score_qtc.py.

usage: gen_wae_qtc.py OUTDIR [--fs 11025] [--seed 2027]
GPL-3.0-or-later."""
import argparse
import csv
import os
import random
import sys
import wave

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_testset import baudot_bits, channel, fsk, make_overs, morse, rand_call  # noqa: E402

ME = "OK2ZAW"
EU = ["OK", "OL", "OM", "DL", "DK", "DJ", "G", "M", "F", "I", "IK", "IZ", "SP", "SQ", "HA", "S5",
      "9A", "YU", "LZ", "YO", "UR", "EA", "CT", "PA", "ON", "OH", "SM", "LA", "OZ", "ES", "LY", "YL"]
DX = ["K", "W", "N", "AA", "KB", "VE", "VA", "JA", "JH", "VK", "ZL", "PY", "LU", "4X", "A6",
      "UA0", "RA9", "BY", "HL", "ZS", "CE", "XE", "KP4"]


def call_from(rng, prefixes):
    p = rng.choice(prefixes)
    d = "" if p[-1].isdigit() else str(rng.randint(0, 9))
    s = "".join(rng.choice("ABCDEFGHIJKLMNOPQRSTUVWXYZ") for _ in range(rng.choice([1, 2, 2, 3, 3])))
    return p + d + s


def make_series(rng, n, t0):
    """n QTC lines: (HHMM, call, nr) of earlier European QSOs, time ascending."""
    t = t0
    nr = rng.randint(5, 400)
    out = []
    for _ in range(n):
        t += rng.choice([0, 1, 1, 2, 3, 4])
        nr += rng.randint(1, 4)
        hh, mm = divmod(t, 60)
        out.append((f"{hh % 24:02d}{mm:02d}", call_from(rng, EU), nr))
    return out


def qtc_line(time, call, nr, style, prev_time):
    snr = f"{nr:03d}" if style.get("pad", True) else str(nr)
    if style.get("short_time") and prev_time and prev_time[:2] == time[:2]:
        time = time[2:]                       # N1MM option: minutes only when the hour is the same
    sep = style.get("sep", " ")
    return f"{time}{sep}{call}{sep}{snr}"


def session(rng, style, n_series):
    """The DX station's overs. Returns (overs as sent, qtc rows, dx call)."""
    dx = call_from(rng, DX)
    nr_dx = rng.randint(100, 700)
    overs, rows = [], []
    nl = style.get("eol", "\r\n")
    t0 = rng.randint(12 * 60, 14 * 60)
    for s, n in enumerate(n_series, 1):
        overs.append(f"CQ WAE {dx} {dx} CQ")
        overs.append(f"{ME} 599 {nr_dx:03d} {nr_dx:03d} {ME}")
        nr_dx += 1
        ser = make_series(rng, n, t0)
        t0 = int(ser[-1][0][:2]) * 60 + int(ser[-1][0][2:]) + 3
        tag = f"{s}/{n}"
        overs.append(f"QTC {tag} QRV?")
        prev = None
        lines = []
        for i, (tm, call, nr) in enumerate(ser, 1):
            lines.append(qtc_line(tm, call, nr, style, prev))
            prev = tm
            rows.append(dict(series=tag, line=i, time=tm, call=call, nr=f"{nr:03d}"))
        if style.get("one_line"):
            body = "  ".join(lines)
        else:
            body = nl.join(lines)
        overs.append(f"QTC {tag} {tag}{nl}{body}")
        overs.append(f"END QTC {tag} QSL?")
        overs.append(f"TU QSL QTC {tag} 73 {dx} TEST")
    return overs, rows, dx


def render(cfg, fs, rng, rng_np):
    baud, mark, shift = 45.45, 2125.0, 170.0
    space = mark + shift
    style = cfg.get("style", {})
    overs, rows, dx = session(rng, style, cfg.get("series", (10,)))
    nl = style.get("eol", "\r\n")
    gap = 1.6
    pieces = [np.zeros(int(1.5 * fs), dtype=np.complex128)]
    for ov in overs:
        pieces.append(fsk(baudot_bits(nl + ov + " " + nl, lead_bits=0.4 * baud), fs, baud, mark, space))
        pieces.append(np.zeros(int(gap * fs), dtype=np.complex128))
    sig = np.concatenate(pieces)
    n = len(sig)
    sig = channel(sig, fs, cfg.get("delay_ms", 0.0), cfg.get("spread"), rng_np)
    amp = 0.2
    y = amp * sig
    qrm = cfg.get("qrm")
    if qrm:
        kind, df, rel_db = qrm
        a2 = amp * 10 ** (rel_db / 20)
        if kind == "rtty":
            _, ov2 = make_overs(rng, 40)
            s2 = fsk(baudot_bits("  ".join(ov2)), fs, baud, mark + df, space + df)
            s2 = np.concatenate([np.zeros(int(0.7 * fs), dtype=np.complex128), s2])
            s2 = np.concatenate([s2, np.zeros(max(0, n - len(s2)), dtype=np.complex128)])
            y = y + a2 * s2[:n] * np.exp(1j * 0.3)
        elif kind == "cw":
            y = y + a2 * morse("TEST " + rand_call(rng), fs, 28, (mark + space) / 2 + df, n, 0.4)
    ps = amp ** 2 / 2.0
    noise_var = ps / 10 ** (cfg["snr"] / 10) * (fs / 2) / 3000.0
    out = np.real(y) + rng_np.standard_normal(n) * np.sqrt(noise_var)
    peak = np.max(np.abs(out))
    if peak > 0.95:
        out *= 0.95 / peak
    return out, overs, rows, dx


SET = [
    ("clean_crlf", dict(snr=30, series=(10, 5))),
    ("awgn_+10dB", dict(snr=10)),
    ("awgn_+6dB", dict(snr=6)),
    ("awgn_+3dB", dict(snr=3)),
    ("awgn_0dB", dict(snr=0)),
    ("awgn_-3dB", dict(snr=-3)),
    ("ccir-moderate_+6dB", dict(snr=6, delay_ms=1.0, spread=0.5)),
    ("qsb-rayleigh_+6dB", dict(snr=6, delay_ms=0.0, spread=0.2)),
    ("flutter_+10dB", dict(snr=10, delay_ms=0.5, spread=10.0)),
    ("qrm-rtty_+250Hz_+10dB", dict(snr=10, qrm=("rtty", 250.0, 6.0))),
    ("format-dashes_+10dB", dict(snr=10, style=dict(sep="-"))),
    ("format-slashes_+10dB", dict(snr=10, style=dict(sep="/"))),
    ("format-one-line_+10dB", dict(snr=10, style=dict(one_line=True))),
    ("format-cr-only_+10dB", dict(snr=10, style=dict(eol="\r"))),
    ("format-short-time_+10dB", dict(snr=10, style=dict(short_time=True))),
    ("format-no-zero-pad_+10dB", dict(snr=10, style=dict(pad=False))),
]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("outdir")
    ap.add_argument("--fs", type=int, default=11025)
    ap.add_argument("--seed", type=int, default=2027)
    a = ap.parse_args()
    os.makedirs(a.outdir, exist_ok=True)
    man = []
    for i, (name, cfg) in enumerate(SET, 1):
        rng = random.Random(a.seed * 1000 + i)
        rng_np = np.random.default_rng(a.seed * 1000 + i)
        x, overs, rows, dx = render(cfg, a.fs, rng, rng_np)
        base = f"{i:02d}_{name}"
        pcm = np.clip(np.round(x * 32767), -32768, 32767).astype("<i2")
        with wave.open(os.path.join(a.outdir, base + ".wav"), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(a.fs)
            w.writeframes(pcm.tobytes())
        with open(os.path.join(a.outdir, base + ".txt"), "w", newline="\n") as f:
            for ov in overs:
                f.write(ov.replace("\r\n", "\n").replace("\r", "\n") + "\n")
        with open(os.path.join(a.outdir, base + ".qtc.csv"), "w", newline="") as f:
            w = csv.DictWriter(f, fieldnames=["series", "line", "time", "call", "nr"])
            w.writeheader()
            w.writerows(rows)
        st = cfg.get("style", {})
        man.append(dict(file=base + ".wav", dx=dx, snr_db_3khz=cfg["snr"], baud=45.45, mark_hz=2125.0,
                        space_hz=2295.0,
                        fading=(f"{cfg['delay_ms']} ms / {cfg['spread']} Hz" if cfg.get("spread") is not None else "none"),
                        qrm=(f"{cfg['qrm'][0]} {cfg['qrm'][1]:+.0f} Hz {cfg['qrm'][2]:+.0f} dB" if cfg.get("qrm") else "none"),
                        qtc_format=("one line" if st.get("one_line") else
                                    "CR only" if st.get("eol") == "\r" else
                                    f"sep '{st['sep']}'" if st.get("sep") else
                                    "short time" if st.get("short_time") else
                                    "nr without zeros" if st.get("pad") is False else "CR LF"),
                        series=" + ".join(str(s) for s in cfg.get("series", (10,))),
                        seconds=round(len(x) / a.fs, 1)))
        print(f"{base}: {len(x) / a.fs:.1f} s, {dx}, {len(rows)} QTC")
    with open(os.path.join(a.outdir, "manifest.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(man[0].keys()))
        w.writeheader()
        w.writerows(man)


if __name__ == "__main__":
    main()
