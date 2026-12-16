"""data.py — training windows for decoder C: synthetic RTTY with known text,
put on real band noise cut from the whole-band IQ recordings.

A window: `seconds` of the model's audio (3200 S/s, mark 715 / space 885 Hz),
as its [T][13] tile, and the ITA2 codes sent in it (the CTC target).

The signal: continuous-phase FSK from contest-like text (calls from a list),
with what real stations and paths do to it: baud and shift a little off,
1, 1.5 or 2 stop bits, pauses between characters, centre off by tens of Hz
and drifting, soft or hard keying, two-path Rayleigh fading (Watterson) with
slow to fast Doppler, now and then one tone fading alone. The background: a
stretch of a recording at a frequency with no RTTY pair near it (so the
label stays true), with whatever else is there (noise, CW, carriers, other
modes, adjacent RTTY further out). Without recordings: white noise.

GPL-3.0-or-later.
"""
import math
import os
import random
import struct

import numpy as np

from drtty import RATE, MARK_HZ, SPACE_HZ, BAUD, ita2_encode, spectrogram

IQ_FS = 48000
CENTRE_HZ = (MARK_HZ + SPACE_HZ) / 2           # 800


# ---- text -----------------------------------------------------------------------------

DEFAULT_CALLS = ["OK1HRA", "OK2ZAW", "DL5XYZ", "JA1ABC", "OH8RA", "LZ1QV", "F5MMB", "S52W",
                 "SP2FNC", "UT0CK", "G0FGI", "IK8SV", "PA4O", "RA3TT", "YU3A", "9A7B"]


def random_call(rng):
    L = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    pre = rng.choice([rng.choice(L) + rng.choice(L), rng.choice(L), rng.choice(L) + str(rng.randint(2, 9)),
                      str(rng.randint(2, 9)) + rng.choice(L)])
    call = pre + str(rng.randint(0, 9)) + "".join(rng.choice(L) for _ in range(rng.randint(1, 3)))
    if rng.random() < 0.04:
        call += rng.choice(["/P", "/QRP", "/M", "/" + str(rng.randint(1, 9))])
    return call


class TextGen:
    def __init__(self, calls=None, seed=None):
        self.calls = list(calls) if calls else DEFAULT_CALLS
        self.rng = random.Random(seed)

    def call(self):
        r = self.rng
        return r.choice(self.calls) if r.random() < 0.8 else random_call(r)

    def line(self):
        r = self.rng
        me, him = self.call(), self.call()
        nr = str(r.randint(1, 1999)).zfill(3 if r.random() < 0.6 else 1)
        rst = "599" if r.random() < 0.9 else r.choice(["579", "589", "5NN"])
        test = r.choice(["TEST", "TRC", "TRC TEST", "WW", "RU", "DX", "CONTEST", "SP", "OK"])
        sep = r.choice([" ", " ", " ", "-", " - "])
        forms = [
            f"CQ {test} {me} {me} CQ",
            f"CQ CQ {test} {me} {me} K",
            f"{him} {rst}{sep}{nr}{sep}{nr} {him}",
            f"{him} {rst} {nr} {nr} TU",
            f"TU {me} {test}",
            f"{me} {me} K",
            f"DE {me} {me} PSE K",
            f"{him} TU 73 {me} QRZ?",
            f"QSL {rst} {nr} {nr} TU",
            f"{him} DE {me} {rst} {nr} {nr} {him} K",
            f"AGN AGN NR?",
            f"R {rst} {nr} TU GL",
            f"{him} {him} DE {me} {me} UR {rst} {rst} NAME " +
            "".join(r.choice("ABCDEFGHIJKLMNOPRSTUVZ") for _ in range(r.randint(3, 6))) + " BK",
        ]
        s = r.choice(forms)
        if r.random() < 0.08:        # random letters and figures, the alphabet's corners
            s = " ".join("".join(r.choice("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/?-.") for _ in range(r.randint(2, 7)))
                         for _ in range(r.randint(2, 6)))
        return s

    def text(self, chars):
        r = self.rng
        out = ""
        while len(out) < chars:
            out += r.choice([" ", "\r\n", "\r\n", " \r\n", "\n", ""]) + self.line()
        return out


# ---- signal ------------------------------------------------------------------------------

def keying(rng, codes, rate, baud, stops, gap_p):
    """Per-sample tone (1 mark, 0 space) and each code's (start, end) sample."""
    bit = rate / baud
    seq, spans, t = [], [], 0.0
    for c in codes:
        if rng.random() < gap_p:                     # idle mark between characters
            k = rng.uniform(0.3, 4.0) * bit
            seq.append((1, k))
            t += k
        st = t
        seq.append((0, bit))
        seq += [(((c >> i) & 1), bit) for i in range(5)]
        sb = stops if rng.random() > 0.1 else rng.choice([1.0, 1.5, 2.0])
        seq.append((1, sb * bit))
        t += (6 + sb) * bit
        spans.append((st, t))
    n = int(math.ceil(t))
    tone = np.ones(n, np.float32)
    acc = 0.0
    for b, k in seq:
        a, acc = int(round(acc)), acc + k
        tone[a:int(round(acc))] = b
    return tone, spans


def watterson(rng, n, rate, spread, delay_s):
    """Complex gain of a two-path Rayleigh channel (Gaussian Doppler spread)."""
    def path():
        m = max(8, int(n / rate * spread * 4) + 8)
        g = (rng.standard_normal(m) + 1j * rng.standard_normal(m)) / math.sqrt(2)
        return np.interp(np.arange(n), np.linspace(0, n - 1, m), g.real) + \
            1j * np.interp(np.arange(n), np.linspace(0, n - 1, m), g.imag)
    return path(), path(), int(delay_s * rate)


def rtty_baseband(rng, codes, n_win, start, params):
    """Complex baseband at RATE, centre 0, mark at +shift/2; window of n_win
    samples, the transmission starting at `start` (may be < 0). Returns
    (z, codes inside the window)."""
    p = params
    tone, spans = keying(rng, codes, RATE, p["baud"], p["stops"], p["gap_p"])
    # place in the window
    z = np.zeros(n_win, np.complex64)
    a0, a1 = max(0, start), min(n_win, start + len(tone))
    if a1 <= a0:
        return z, []
    tw = tone[a0 - start:a1 - start]
    if p["soft"]:                                     # transmitter shaping
        k = max(1, int(RATE / p["baud"] * p["soft"]))
        tw = np.convolve(tw, np.ones(k) / k, "same")
    t = np.arange(a0, a1) / RATE
    f = p["offset"] + p["drift"] * (t - t[0]) + (tw - 0.5) * p["shift"]      # mark (1) high
    ph = 2 * np.pi * np.cumsum(f) / RATE + rng.uniform(0, 2 * np.pi)
    s = np.exp(1j * ph).astype(np.complex64)
    if p["fade"]:
        g1, g2, d = watterson(rng, len(s), RATE, p["spread"], p["delay"])
        s2 = np.concatenate([np.zeros(d, np.complex64), s[:len(s) - d]]) if d else s
        s = (s * g1 + 0.7 * s2 * g2).astype(np.complex64)
    if p["sel"]:                                       # one tone fading on its own
        m = (tw > 0.5)
        g = 0.5 + 0.5 * np.cos(2 * np.pi * rng.uniform(0.1, 1.0) * t + rng.uniform(0, 6.3))
        s = s * np.where(m if rng.random() < 0.5 else ~m, g, 1.0)
    z[a0:a1] = s
    inside = []
    for c, (st, en) in zip(codes, spans):
        st, en = st + start, en + start
        if st >= -0.15 * (en - st) and en <= n_win + 0.15 * (en - st):     # >= ~85 % inside
            inside.append(c)
    return z, inside


def random_params(rng, rr):
    return dict(
        baud=BAUD * (1 + rr.uniform(-0.01, 0.01)),
        stops=rr.choices([1.5, 1.0, 2.0], [0.75, 0.15, 0.10])[0],
        gap_p=rr.choice([0.0, 0.0, 0.02, 0.1, 0.3]),
        shift=170.0 + rr.uniform(-8, 8),
        offset=rr.gauss(0, 15) if rr.random() < 0.8 else rr.uniform(-55, 55),
        drift=rr.choice([0.0, 0.0, rr.uniform(-3, 3)]),
        soft=rr.choice([0, 0, 0.1, 0.3]),
        fade=rr.random() < 0.6,
        spread=rr.choice([0.1, 0.5, 1.0, 2.0, 5.0, 10.0, 20.0]),
        delay=rr.choice([0.0, 0.0005, 0.001, 0.002, 0.004]),
        sel=rr.random() < 0.15,
    )


# ---- background from the recordings ---------------------------------------------------------

def _wav_data(path):
    with open(path, "rb") as f:
        if f.read(12)[8:] != b"WAVE":
            return None
        while True:
            c = f.read(8)
            if len(c) < 8:
                return None
            cid, sz = c[:4], struct.unpack("<I", c[4:])[0]
            if cid == b"fmt ":
                fmt = struct.unpack("<HHIIHH", f.read(16))
                f.seek(sz - 16, 1)
                if fmt[1] != 2 or fmt[2] != IQ_FS or fmt[5] != 24:
                    return None
            elif cid == b"data":
                return f.tell(), sz // 6
            else:
                f.seek(sz + (sz & 1), 1)


class Backgrounds:
    """Random stretches of band noise from IQ recordings, as complex baseband
    at RATE centred on a frequency with no RTTY within +-250 Hz."""

    def __init__(self, folder, mirror=True, seed=None):
        self.files = []
        for r, _, ns in os.walk(folder):
            for n in ns:
                if n.lower().endswith(".wav") and not n.startswith("."):
                    p = os.path.join(r, n)
                    d = _wav_data(p)
                    if d and d[1] > IQ_FS * 30:
                        self.files.append((p, d[0], d[1]))
        self.mirror = mirror
        self.rng = np.random.default_rng(seed)

    def __len__(self):
        return len(self.files)

    def get(self, n_out, tries=20):
        rng = self.rng
        for _ in range(tries):
            path, off, frames = self.files[rng.integers(len(self.files))]
            n_in = n_out * (IQ_FS // RATE)
            start = int(rng.integers(0, frames - n_in))
            try:
                with open(path, "rb") as f:
                    f.seek(off + 6 * start)
                    b = np.frombuffer(f.read(6 * n_in), np.uint8)
            except OSError:                       # disk gone (sleep, unplugged): try again later
                continue
            if len(b) < 6 * n_in:
                continue
            b = b.reshape(-1, 3).astype(np.int32)
            v = (b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16))
            v = ((v << 8) >> 8).reshape(-1, 2).astype(np.float32)
            if not v.any():
                continue
            x = v[:, 0] + 1j * (-v[:, 1] if self.mirror else v[:, 1])
            X = np.fft.fft(x)
            P = np.abs(X) ** 2
            df = IQ_FS / n_in
            fr = np.fft.fftfreq(n_in, 1 / IQ_FS)
            f0 = rng.uniform(-20000, 20000)
            if self._rtty_near(P, fr, df, f0):
                continue
            bins = np.fft.fftfreq(n_out, 1 / n_out).astype(np.int64)
            k0 = int(round(f0 / df))
            Z = X[(k0 + bins) % n_in]
            ff = bins * df
            Z = Z * np.clip((1500 - np.abs(ff)) / 100, 0, 1)
            z = np.fft.ifft(Z) * (n_out / n_in)
            return z.astype(np.complex64)
        return None

    @staticmethod
    def _rtty_near(P, fr, df, f0):
        """A 170 Hz pair (two peaks 8 dB over the local median) within 250 Hz."""
        sel = np.abs(fr - f0) < 450
        if not sel.any():
            return True
        idx = np.where(sel)[0]
        idx = idx[np.argsort(fr[idx])]
        p = P[idx]
        w = max(1, int(round(4 / df)))
        k = np.convolve(p, np.ones(w) / w, "same")
        med = np.median(k) + 1e-12
        s = 10 * np.log10(k / med + 1e-12)
        sh = int(round(170 / df))
        a, b = s[:-sh], s[sh:]
        cand = np.minimum(a, b) > 8
        if not cand.any():
            return False
        centres = fr[idx][:-sh][cand] + 85
        return bool((np.abs(centres - f0) < 250).any())


BG_CACHE = "bg_cache.npy"
BG_SECONDS = 12


def build_bg_cache(recordings, path, count=600, seed=99):
    """Save `count` stretches of band noise (BG_SECONDS each, complex baseband)
    so that training does not need the recordings' disk any more."""
    if os.path.exists(path):
        return True
    bg = Backgrounds(recordings, True, seed)
    if len(bg) == 0:
        print(f"WARNING: no IQ recordings readable in {recordings} (disk not connected?): "
              f"training goes on with white noise instead of band noise", flush=True)
        return False
    n = BG_SECONDS * RATE
    out = np.zeros((count, n), np.complex64)
    i = 0
    while i < count:
        z = bg.get(n)
        if z is None:
            continue
        out[i] = z
        i += 1
        if i % 50 == 0:
            print(f"band noise for training: {i}/{count}", flush=True)
    np.save(path + ".tmp.npy", out)
    os.replace(path + ".tmp.npy", path)
    return True


class CachedBackgrounds:
    """Band noise from build_bg_cache(): a random 6 s of a random stretch."""

    def __init__(self, path, seed=None):
        self.z = np.load(path, mmap_mode="r")
        self.rng = np.random.default_rng(seed)

    def __len__(self):
        return len(self.z)

    def get(self, n_out, tries=1):
        row = self.z[self.rng.integers(len(self.z))]
        st = int(self.rng.integers(0, len(row) - n_out + 1))
        z = np.array(row[st:st + n_out])
        return z if self.rng.random() < 0.5 else np.conj(z)


def backgrounds(src, mirror=True, seed=None):
    """Noise source: a bg_cache.npy (file or folder holding one), else a folder of recordings."""
    if not src:
        return None
    c = src if src.endswith(".npy") else os.path.join(src, BG_CACHE)
    if os.path.isfile(c):
        return CachedBackgrounds(c, seed)
    b = Backgrounds(src, mirror, seed)
    return b if len(b) else None


# ---- windows ----------------------------------------------------------------------------------

class WindowGen:
    def __init__(self, recordings=None, calls=None, seconds=6.0, seed=None, mirror=True):
        self.rr = random.Random(seed)
        self.rng = np.random.default_rng(seed)
        self.text = TextGen(calls, seed)
        self.n = int(seconds * RATE)
        self.bg = backgrounds(recordings, mirror, seed)

    def window(self, snr_db=None):
        """(tile [T][13] float32, codes list, info dict)."""
        rr, rng, n = self.rr, self.rng, self.n
        p = random_params(rng, rr)
        txt = self.text.text(int(n / RATE * BAUD / 7.5) + 12)
        codes = ita2_encode(txt)
        bit = RATE / p["baud"]
        # where the transmission starts: mostly running already, sometimes
        # beginning or ending inside the window, sometimes nothing
        r = rr.random()
        if r < 0.05:
            start, codes = n, []
        elif r < 0.2:
            start = int(rr.uniform(0.0, 0.6) * n)
        else:
            start = -int(rr.uniform(0, 6 * 7.5 * bit))
        if r >= 0.05 and rr.random() < 0.1:              # ends inside: cut the text
            keep = max(1, int(len(codes) * rr.uniform(0.2, 0.7)))
            codes = codes[:keep]
        z, inside = rtty_baseband(rng, codes, n, start, p)
        bg = self.bg.get(n) if self.bg is not None else None
        if bg is None:
            bg = (rng.standard_normal(n) + 1j * rng.standard_normal(n)).astype(np.complex64)
        # noise power in the model's band (650..950 Hz = -150..+150 around centre)
        Bz = np.fft.fft(bg)
        fz = np.fft.fftfreq(n, 1 / RATE)
        band = np.abs(fz) < 150
        pn = (np.abs(Bz[band]) ** 2).sum() / n / n      # power of the noise in 300 Hz
        if snr_db is None:
            snr_db = rr.choice([rr.uniform(-8, 25), rr.uniform(-3, 15), rr.uniform(5, 30)])
        # SNR quoted in 2500 Hz as usual: noise in 2500 Hz = pn * 2500/300
        ps = pn * 2500 / 300 * 10 ** (snr_db / 10)
        x = bg + z * math.sqrt(ps)                      # |z| ~ 1 -> power 1
        t = np.arange(n) / RATE
        audio = np.real(np.conj(x) * np.exp(2j * np.pi * CENTRE_HZ * t)).astype(np.float32)
        tile = spectrogram(audio)
        return tile, inside, dict(snr=snr_db, **p)


# ---- real windows (prep_real.py) --------------------------------------------------------------

def _noise_psd(z):
    P = np.abs(np.fft.fft(z)) ** 2 / len(z)
    f = np.fft.fftfreq(len(z), 1 / RATE)
    return float(np.median(P[(np.abs(f) > 200) & (np.abs(f) < 1400)]))


def real_shards(folder):
    out = []
    for r, _, ns in os.walk(folder):
        out += [os.path.join(r, n) for n in ns if n.endswith(".npz") and not n.endswith(".tmp.npz")]
    return sorted(out)


def is_val_shard(path):
    """About one stretch in 20 is kept apart for validation."""
    import zlib
    return zlib.crc32(os.path.basename(path).encode()) % 20 == 0


class RealGen:
    """Windows of real stations labelled by the teacher (prep_real.py), made
    harder: band noise added (SNR down by 0..20 dB, not below about -9 dB)
    and the whole window moved by up to +-20 Hz."""

    def __init__(self, shards, recordings=None, seed=None, cache=4):
        self.shards = shards
        self.rr = random.Random(seed)
        self.rng = np.random.default_rng(seed)
        self.bg = backgrounds(recordings, True, seed)
        self.cache, self.ncache, self.uses = [], cache, 0

    def _load(self, path):
        d = np.load(path, allow_pickle=True)
        if len(d["scale"]) == 0:
            return None
        return dict(z=d["z"], snr=d["snr"], codes=list(d["codes"]))

    def _shard(self):
        while len(self.cache) < self.ncache or self.uses > 64:
            if self.uses > 64 and self.cache:
                self.cache.pop(0)
            self.uses = 0
            s = self._load(self.shards[self.rr.randrange(len(self.shards))])
            if s is not None:
                self.cache.append(s)
        self.uses += 1
        return self.cache[self.rr.randrange(len(self.cache))]

    def make(self, z, snr, n0, drop, shift_hz):
        n = len(z)
        if drop > 0:
            bg = self.bg.get(n) if self.bg is not None else None
            if bg is None:
                bg = (self.rng.standard_normal(n) + 1j * self.rng.standard_normal(n)).astype(np.complex64)
            # noise power so that snr goes down by `drop`: N_add = N0 (10^(drop/10) - 1)
            k = n0 * (10 ** (drop / 10) - 1) / max(_noise_psd(bg), 1e-20)
            z = z + bg * math.sqrt(k)
        if shift_hz:
            z = z * np.exp(2j * np.pi * shift_hz * np.arange(n) / RATE)
        t = np.arange(n) / RATE
        audio = np.real(np.conj(z) * np.exp(2j * np.pi * CENTRE_HZ * t)).astype(np.float32)
        return spectrogram(audio)

    def window(self):
        s = self._shard()
        i = self.rr.randrange(len(s["codes"]))
        z = s["z"][i].astype(np.float32).view(np.complex64)[:, 0]
        snr, n0 = float(s["snr"][i, 0]), float(s["snr"][i, 1])
        drop = 0.0
        if self.rr.random() < 0.75:
            drop = min(self.rr.uniform(3, 20), max(0.0, snr + 9))
        tile = self.make(z, snr, n0, drop, self.rr.uniform(-20, 20))
        return tile, [int(c) for c in s["codes"][i]], dict(snr=snr - drop)
