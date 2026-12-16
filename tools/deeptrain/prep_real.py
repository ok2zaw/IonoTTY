#!/usr/bin/env python3
"""prep_real.py — training windows cut from real signals in the whole-band IQ
recordings, labelled by the current decoder C where it is sure of itself.

For each recording it takes a few stretches (--chunk seconds), finds the RTTY
stations in them (a 170 Hz pair of tones), brings each one down to the
model's baseband (3200 S/s complex, mark at +85 Hz) and lets decoder C (the
--teacher weights) read it in 6 s windows every 3 s. A window is kept only
where every character came out with high confidence and the overlap with the
neighbouring windows reads the same. train.py --real then adds band noise and
an offset to these windows so the student learns to read the same text from
a weaker, messier signal.

  python3 prep_real.py --recordings ~/IonoRec --out ~/deeprtty-real

Run it again after any interruption: finished stretches are skipped.
The test hours (20m 12 Dec 13Z, 80m 12 Dec 18Z) are left out by default.
GPL-3.0-or-later.
"""
import argparse
import datetime as dt
import os
import re
import sys
import time

import numpy as np
import torch

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import drtty  # noqa: E402
from data import IQ_FS, CENTRE_HZ, _wav_data  # noqa: E402

RATE = drtty.RATE
DEC = IQ_FS // RATE                     # 15
BLOB = os.path.join(HERE, "..", "..", "third_party", "drtty", "deeprtty.bin")
EXCLUDE = ["20m 2026-12-12T13", "80m 2026-12-12T18"]


# ---- which recording, when -------------------------------------------------------------

def file_start(name):
    """(band, start datetime) from a file name, or (band, None)."""
    b = re.match(r"(\d+m)", name)
    band = b.group(1) if b else ""
    m = re.search(r"(\d{8})_(\d{6})Z", name)
    if m:
        return band, dt.datetime.strptime(m.group(1) + m.group(2), "%Y%m%d%H%M%S")
    m = re.search(r"_(\d{4})_(\d{4})(?:\D|$)", name)                # 80m_1212_1800.wav
    if m:
        return band, dt.datetime.strptime("2026" + m.group(1) + m.group(2), "%Y%m%d%H%M")
    return band, None


def excluded(band, t0, t1, rules):
    """rules: 'BAND YYYY-MM-DDTHH' = that clock hour on that band."""
    for r in rules:
        rb, rh = r.split()
        h0 = dt.datetime.strptime(rh, "%Y-%m-%dT%H")
        if band == rb and t0 < h0 + dt.timedelta(hours=1) and t1 > h0:
            return True
    return False


def read_iq(path, off, start, n):
    with open(path, "rb") as f:
        f.seek(off + 6 * start)
        b = np.frombuffer(f.read(6 * n), np.uint8)
    n = len(b) // 6
    b = b[:6 * n].reshape(-1, 3).astype(np.int32)
    v = (b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16))
    v = ((v << 8) >> 8).reshape(-1, 2).astype(np.float32)
    return (v[:, 0] - 1j * v[:, 1]).astype(np.complex64)          # conjugated: true RF order


# ---- stations ---------------------------------------------------------------------------

def find_pairs(X, n, min_db=8.0, edge=20500):
    """Centres (Hz) of 170 Hz tone pairs in the stretch's spectrum X."""
    df = IQ_FS / n
    P = np.abs(np.fft.fftshift(X)) ** 2
    per = int(round(2.0 / df))                                     # 2 Hz bins
    m = len(P) // per
    P2 = P[:m * per].reshape(m, per).sum(1)
    f2 = (np.arange(m) * per + per / 2) * df - IQ_FS / 2
    w = 201                                                        # +-200 Hz median
    pad = np.pad(P2, w // 2, mode="edge")
    med = np.median(np.lib.stride_tricks.sliding_window_view(pad, w)[::1], axis=1)
    s = 10 * np.log10(P2 / (med + 1e-20) + 1e-20)
    sh = 85
    both = np.minimum(s[:-sh], s[sh:])
    cand = np.where(both > min_db)[0]
    out, last = [], -10**9
    for k in cand:
        if k - last > 25:
            out.append(k)
        elif both[k] > both[out[-1]]:
            out[-1] = k
        last = k
    centres = [float(f2[k] + 85) for k in out]
    return [c for c in centres if abs(c) < edge]


def baseband(X, n, f0):
    """Complex baseband at RATE, f0 at 0 Hz, +-1500 Hz kept."""
    n_out = n // DEC
    df = IQ_FS / n
    bins = np.fft.fftfreq(n_out, 1 / n_out).astype(np.int64)
    k0 = int(round(f0 / df))
    Z = X[(k0 + bins) % n] * np.clip((1500 - np.abs(bins * df)) / 100, 0, 1)
    return (np.fft.ifft(Z) * (n_out / n)).astype(np.complex64)


def to_audio(z):
    t = np.arange(len(z)) / RATE
    return np.real(np.conj(z) * np.exp(2j * np.pi * CENTRE_HZ * t)).astype(np.float32)


def snr_est(z):
    """(SNR in 2500 Hz in dB, noise PSD) of one window."""
    Z = np.fft.fft(z)
    f = np.fft.fftfreq(len(z), 1 / RATE)
    P = np.abs(Z) ** 2 / len(z)
    N0 = np.median(P[(np.abs(f) > 200) & (np.abs(f) < 1400)])
    sig = P[np.abs(f) < 130].sum() - N0 * (np.abs(f) < 130).sum()
    return 10 * np.log10(max(sig, 1e-12) / (N0 * len(z) / RATE * 2500 + 1e-20)), float(N0)


# ---- the teacher ------------------------------------------------------------------------

def read_with_conf(lp):
    """[T][33] log-probs -> [(code, frame, prob)] (CTC collapse)."""
    p = lp.exp()
    best = p.argmax(-1).tolist()
    pm = p.max(-1).values.tolist()
    out, prev = [], None
    for i, c in enumerate(best):
        if c == drtty.BLANK:
            prev = None
        elif c != prev:
            out.append([c, i, pm[i]])
            prev = c
        else:
            out[-1][2] = max(out[-1][2], pm[i])
    return out


def keep_windows(reads, win_s, hop_s, min_chars, min_conf, mean_conf, frame_s):
    """Indices of windows that are sure and agree with their neighbours on the overlap."""
    def part(r, a, b):
        return [c for c, fr, _ in r if a <= fr * frame_s < b]
    ov = win_s - hop_s
    keep = []
    for i, r in enumerate(reads):
        if len(r) < min_chars:
            continue
        conf = [p for _, _, p in r]
        if min(conf) < min_conf or np.mean(conf) < mean_conf:
            continue
        ok, checked = True, 0
        if i > 0 and reads[i - 1]:
            a = part(r, 0.4, ov - 0.4)
            b = part(reads[i - 1], hop_s + 0.4, win_s - 0.4)
            ok &= a == b
            checked += 1
        if i + 1 < len(reads) and reads[i + 1]:
            a = part(r, hop_s + 0.4, win_s - 0.4)
            b = part(reads[i + 1], 0.4, ov - 0.4)
            ok &= a == b
            checked += 1
        if ok and checked:
            keep.append(i)
    return keep


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--recordings", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--teacher", default=BLOB)
    ap.add_argument("--chunk", type=float, default=120.0, help="seconds per stretch")
    ap.add_argument("--per-file", type=int, default=6, help="stretches taken from each file")
    ap.add_argument("--exclude", nargs="*", default=EXCLUDE)
    ap.add_argument("--min-chars", type=int, default=12)
    ap.add_argument("--min-conf", type=float, default=0.85)
    ap.add_argument("--mean-conf", type=float, default=0.95)
    ap.add_argument("--device", default="auto")
    ap.add_argument("--only", help="only files whose name contains this")
    a = ap.parse_args()

    dev = a.device
    if dev == "auto":
        dev = "mps" if torch.backends.mps.is_available() else "cuda" if torch.cuda.is_available() else "cpu"
    tensors, _ = drtty.read_blob(a.teacher)
    net = drtty.DrttyNet(tensors).to(dev).eval()
    os.makedirs(a.out, exist_ok=True)

    files = []
    for r, _, ns in os.walk(a.recordings):
        for nm in sorted(ns):
            if nm.lower().endswith(".wav") and not nm.startswith(".") and (not a.only or a.only in nm):
                d = _wav_data(os.path.join(r, nm))
                if d:
                    files.append((os.path.join(r, nm), nm, d[0], d[1]))
    print(f"{len(files)} recordings, teacher on {dev}", flush=True)

    win, hop = 6 * RATE, 3 * RATE
    n = int(a.chunk * IQ_FS) // DEC * DEC
    total = 0
    for path, nm, off, frames in sorted(files):
        band, t_file = file_start(nm)
        if frames < n:
            continue
        starts = np.linspace(0, frames - n, a.per_file).astype(np.int64) if a.per_file > 1 else [0]
        for st in starts:
            tag = f"{os.path.splitext(nm)[0]}_{int(st // IQ_FS):05d}s"
            shard = os.path.join(a.out, tag + ".npz")
            if os.path.exists(shard):
                continue
            if t_file is not None:
                c0 = t_file + dt.timedelta(seconds=int(st) / IQ_FS)
                if excluded(band, c0, c0 + dt.timedelta(seconds=a.chunk), a.exclude):
                    print(f"{tag}: test hour, left out", flush=True)
                    continue
            t0 = time.time()
            x = read_iq(path, off, int(st), n)
            if len(x) < n or not x.any():
                continue
            X = np.fft.fft(x)
            del x
            pairs = find_pairs(X, n)
            zs, ns_, codes, snrs, meta = [], [], [], [], []
            for f0 in pairs:
                z = baseband(X, n, f0)
                idx = list(range(0, len(z) - win + 1, hop))
                tiles = np.stack([drtty.spectrogram(to_audio(z[i:i + win])) for i in idx])
                with torch.no_grad():
                    lp = net(torch.from_numpy(tiles).to(dev)).cpu()
                reads = [read_with_conf(l) for l in lp]
                for k in keep_windows(reads, 6.0, 3.0, a.min_chars, a.min_conf, a.mean_conf, 6.0 / lp.shape[1]):
                    w = z[idx[k]:idx[k] + win]
                    snr, n0 = snr_est(w)
                    sc = float(np.abs(w.view(np.float32)).max()) / 32000 + 1e-20
                    zs.append(np.round(w.view(np.float32).reshape(-1, 2) / sc).astype(np.int16))
                    ns_.append(sc)
                    codes.append(np.array([c for c, _, _ in reads[k]], np.int8))
                    snrs.append((snr, n0 / sc ** 2))
                    meta.append(f"{tag} {f0:+.0f}Hz {idx[k] / RATE:.0f}s")
            np.savez(shard + ".tmp.npz", z=np.array(zs, np.int16).reshape(-1, win, 2),
                     scale=np.array(ns_, np.float32), snr=np.array(snrs, np.float32).reshape(-1, 2),
                     codes=np.array(codes + [None], dtype=object)[:-1], meta=np.array(meta))
            os.replace(shard + ".tmp.npz", shard)
            total += len(zs)
            ex = drtty.ita2_decode(codes[0]).replace("\r", "").replace("\n", " ") if codes else ""
            print(f"{tag}: {len(pairs)} stations, {len(zs)} windows kept ({time.time() - t0:.0f} s)  {ex[:40]}",
                  flush=True)
    print(f"done, {total} new windows in {a.out}", flush=True)


if __name__ == "__main__":
    main()
