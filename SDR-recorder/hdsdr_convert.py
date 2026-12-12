#!/usr/bin/env python3
"""
hdsdr_convert.py - prevede IQ nahravku z rtty_rec.py do formatu pro HDSDR/SDR#
a jine programy, ktere neumi 24bit WAV v zakladnim tvaru.

Formaty:
  s16   16 bit PCM (nejkompatibilnejsi), zesileni se nastavi automaticky
  s24x  24 bit PCM s hlavickou WAVE_FORMAT_EXTENSIBLE (bezztratove)
  f32   32 bit float (bezztratove, IEEE float)

Priklad (prvni 2 minuty ve vsech formatech, kvuli zkouseni v HDSDR):
    py hdsdr_convert.py 20m_20261210_100000Z_14085kHz_RF.wav --length 120

Vystup je ve slozkach hdsdr_s16/, hdsdr_s24x/, hdsdr_f32/ vedle puvodniho
souboru, se stejnym jmenem (HDSDR z nej cte kmitocet) a s blokem 'auxi'.
"""
import argparse
import struct
import sys
import wave
from datetime import datetime, timedelta, timezone
from pathlib import Path

import numpy as np

PCM_GUID = bytes.fromhex("0100000000001000800000aa00389b71")
FLOAT_GUID = bytes.fromhex("0300000000001000800000aa00389b71")


def systemtime(dt):
    return struct.pack("<8H", dt.year, dt.month, (dt.weekday() + 1) % 7, dt.day,
                       dt.hour, dt.minute, dt.second, dt.microsecond // 1000)


def read_auxi(path: Path):
    """Vrati (start datetime, center_hz) z bloku auxi, pokud existuje."""
    with open(path, "rb") as f:
        f.seek(12)
        while True:
            h = f.read(8)
            if len(h) < 8:
                return None, None
            cid, size = struct.unpack("<4sI", h)
            if cid == b"auxi":
                d = f.read(size)
                y, mo, _, da, hh, mi, ss, ms = struct.unpack("<8H", d[:16])
                center = struct.unpack("<I", d[32:36])[0]
                return datetime(y, mo, da, hh, mi, ss, ms * 1000, timezone.utc), center
            f.seek(size + (size & 1), 1)


def header(fmt: str, rate: int, nbytes: int, auxi: bytes) -> bytes:
    if fmt == "s16":
        fmtc = struct.pack("<HHIIHH", 1, 2, rate, rate * 4, 4, 16)
    elif fmt == "s24x":
        fmtc = struct.pack("<HHIIHHHHI", 0xFFFE, 2, rate, rate * 6, 6, 24, 22, 24, 3) + PCM_GUID
    else:  # f32
        fmtc = struct.pack("<HHIIHHHHI", 0xFFFE, 2, rate, rate * 8, 8, 32, 22, 32, 3) + FLOAT_GUID
    body = struct.pack("<4sI", b"fmt ", len(fmtc)) + fmtc
    if auxi:
        body += struct.pack("<4sI", b"auxi", len(auxi)) + auxi
    return (struct.pack("<4sI4s", b"RIFF", 4 + len(body) + 8 + nbytes, b"WAVE")
            + body + struct.pack("<4sI", b"data", nbytes))


def to_float(raw: bytes, sw: int) -> np.ndarray:
    if sw == 3:
        b = np.frombuffer(raw, np.uint8).reshape(-1, 3).astype(np.int32)
        v = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
        return np.where(v >= 1 << 23, v - (1 << 24), v).astype(np.float32) / (1 << 23)
    if sw == 2:
        return np.frombuffer(raw, "<i2").astype(np.float32) / 32768
    sys.exit("vstup musi byt 16 nebo 24 bit PCM")


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("input", type=Path)
    ap.add_argument("--format", choices=["s16", "s24x", "f32", "all"], default="all")
    ap.add_argument("--start", type=float, default=0, help="zacatek v sekundach")
    ap.add_argument("--length", type=float, help="delka v sekundach (jinak cely soubor)")
    ap.add_argument("--no-auxi", action="store_true",
                    help="bez bloku auxi (kmitocet pak HDSDR bere jen z nazvu souboru)")
    ap.add_argument("--gain-db", type=float, help="jen s16: pevne zesileni misto automatiky")
    a = ap.parse_args()

    w = wave.open(str(a.input), "rb")
    rate, sw = w.getframerate(), w.getsampwidth()
    if w.getnchannels() != 2:
        sys.exit("ocekavam stereo IQ WAV")
    start_dt, center = read_auxi(a.input)
    n_total = w.getnframes()
    s0 = int(a.start * rate)
    n = n_total - s0 if a.length is None else min(int(a.length * rate), n_total - s0)
    if n <= 0:
        sys.exit("vyrez je mimo soubor")
    print(f"Vstup: {n_total / rate:.1f} s, {sw * 8} bit, {rate} Hz; prevadim {n / rate:.1f} s")
    st = (start_dt or datetime.now(timezone.utc)) + timedelta(seconds=a.start)
    auxi = (systemtime(st) + systemtime(st + timedelta(seconds=n / rate))
            + struct.pack("<9I", center or 0, rate, 0, 0, 0, 0, 0, 0, 0) + bytes(96))
    if a.no_auxi:
        auxi = b""

    fmts = ["s16", "s24x", "f32"] if a.format == "all" else [a.format]
    gain = None
    if "s16" in fmts:
        if a.gain_db is not None:
            gain = 10 ** (a.gain_db / 20)
        else:   # projit vyrez a nastavit spicky na -3 dBFS
            w.setpos(s0)
            pk, left = 1e-9, n
            while left:
                k = min(left, 1 << 20)
                pk = max(pk, float(np.max(np.abs(to_float(w.readframes(k), sw)))))
                left -= k
            gain = 0.7 / pk
        print(f"s16: zesileni {20 * np.log10(gain):+.1f} dB")

    bps = {"s16": 4, "s24x": 6, "f32": 8}
    outs = {}
    for fm in fmts:
        d = a.input.parent / (f"hdsdr_{fm}" + ("_noauxi" if a.no_auxi else ""))
        d.mkdir(exist_ok=True)
        f = open(d / a.input.name, "wb")
        f.write(header(fm, rate, n * bps[fm], auxi))
        outs[fm] = f
    w.setpos(s0)
    left = n
    while left:
        k = min(left, 1 << 20)
        raw = w.readframes(k)
        x = to_float(raw, sw)
        for fm, f in outs.items():
            if fm == "s16":
                f.write(np.clip(np.round(x * gain * 32767), -32768, 32767).astype("<i2").tobytes())
            elif fm == "f32":
                f.write(x.astype("<f4").tobytes())
            else:
                f.write(raw if sw == 3 else np.frombuffer(
                    (np.clip(np.round(x * (1 << 23)), -(1 << 23), (1 << 23) - 1)
                     .astype("<i4").view(np.uint8).reshape(-1, 4)[:, :3]).tobytes(), np.uint8))
        left -= k
    for fm, f in outs.items():
        f.close()
        print(f"  {fm}: {Path(f.name)}")


if __name__ == "__main__":
    main()
