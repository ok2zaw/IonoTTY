#!/usr/bin/env python3
"""
iq2audio.py - z IQ nahravky (WAV z rtty_rec.py) udela SSB audio WAV
(mono, 16 bit), ktere jde pustit do fldigi, MMTTY, 2Tone apod.

Priklad: RTTY stanice ma mark na 14083.585 kHz (space o 170 Hz niz).
Standardni tony 2125/2295 Hz bez "reverse" dostanes v LSB s dial = mark + 2.125 kHz:
    python3 iq2audio.py 20m_20261219_140000Z_14085kHz_RF.wav \\
        --mode lsb --dial 14085.71 -o stanice.wav

  --dial   kmitocet "potlaceneho nosneho" (displej TRXu) v kHz
  --mode   usb (vychozi) nebo lsb
  --center stredni kmitocet nahravky v kHz (jinak se vezme z nazvu souboru)
  --rate   vystupni vzorkovani (musi delit vstupni), vychozi 12000
  --start / --length   vyrez v sekundach
"""
import argparse
import re
import sys
import wave

import numpy as np


def kaiser_lowpass(cut: float, fs: float, ntaps: int) -> np.ndarray:
    n = np.arange(ntaps) - (ntaps - 1) / 2
    h = 2 * cut / fs * np.sinc(2 * cut / fs * n) * np.kaiser(ntaps, 8.0)
    return h / h.sum()


def read_iq(w: wave.Wave_read, nframes: int) -> np.ndarray:
    raw = w.readframes(nframes)
    sw = w.getsampwidth()
    if sw == 2:
        v = np.frombuffer(raw, "<i2").astype(np.float32) / 32768
    elif sw == 3:
        b = np.frombuffer(raw, np.uint8).reshape(-1, 3).astype(np.int32)
        v = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
        v = (np.where(v >= 1 << 23, v - (1 << 24), v)).astype(np.float32) / (1 << 23)
    elif sw == 4:
        v = np.frombuffer(raw, "<i4").astype(np.float32) / 2 ** 31
    else:
        sys.exit(f"nepodporovana sirka vzorku {sw} B")
    v = v.reshape(-1, 2)
    return v[:, 0] + 1j * v[:, 1]


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("input")
    ap.add_argument("--dial", type=float, required=True, help="kHz")
    ap.add_argument("--center", type=float, help="kHz, jinak z nazvu souboru")
    ap.add_argument("--mode", choices=["usb", "lsb"], default="usb")
    ap.add_argument("--rate", type=int, default=12000)
    ap.add_argument("--low", type=float, default=200, help="dolni hrana audia Hz")
    ap.add_argument("--high", type=float, default=3000, help="horni hrana audia Hz")
    ap.add_argument("--start", type=float, default=0)
    ap.add_argument("--length", type=float)
    ap.add_argument("--gain-db", type=float,
                    help="pevne zesileni; bez nej se vystup automaticky normalizuje")
    ap.add_argument("-o", "--output", required=True)
    a = ap.parse_args()

    center = a.center
    if center is None:
        m = re.search(r"_([\d.]+)kHz_RF", a.input)
        if not m:
            sys.exit("nelze zjistit stredni kmitocet z nazvu, zadej --center")
        center = float(m.group(1))

    w = wave.open(a.input, "rb")
    if w.getnchannels() != 2:
        sys.exit("ocekavam stereo IQ WAV")
    fs = w.getframerate()
    if fs % a.rate:
        sys.exit(f"--rate {a.rate} musi delit vstupni vzorkovani {fs}")
    D = fs // a.rate
    if a.high >= a.rate / 2:
        sys.exit("--high musi byt mensi nez polovina --rate")
    off = (a.dial - center) * 1000          # Hz, kde je "nosna" v IQ
    if abs(off) + a.high > fs / 2:
        sys.exit("pozadovane audio lezi mimo nahrany rozsah")

    # komplexni pasmova propust pro kladne (USB) kmitocty low..high
    bw2 = (a.high - a.low) / 2
    mid = (a.high + a.low) / 2
    ntaps = 1023
    h = kaiser_lowpass(bw2 + 50, fs, ntaps) * np.exp(
        2j * np.pi * mid / fs * (np.arange(ntaps) - (ntaps - 1) / 2))
    nfft = 1 << 16
    L = nfft - ntaps + 1
    H = np.fft.fft(h, nfft)

    w.setpos(int(a.start * fs))
    total = w.getnframes() - int(a.start * fs)
    if a.length:
        total = min(total, int(a.length * fs))

    chunks = []

    tail = np.zeros(ntaps - 1, complex)
    n0, done = 0, 0
    sign = 1 if a.mode == "usb" else -1
    while done < total:
        x = read_iq(w, min(L, total - done))
        if x.size == 0:
            break
        t = np.arange(n0, n0 + x.size)
        x = x * np.exp(-2j * np.pi * off / fs * t)     # nosna -> 0 Hz
        if sign < 0:
            x = np.conj(x)                              # LSB -> zrcadleni
        xe = np.concatenate([tail, x])
        y = np.fft.ifft(np.fft.fft(xe, nfft) * H)[ntaps - 1:ntaps - 1 + x.size]
        tail = xe[-(ntaps - 1):]
        first = (-n0) % D                               # zachovat fazi decimace
        chunks.append((np.real(y[first::D]) * 2).astype(np.float32))
        n0 += x.size
        done += x.size
    audio = np.concatenate(chunks) if chunks else np.zeros(0, np.float32)
    if a.gain_db is not None:
        g = 10 ** (a.gain_db / 20)
    else:   # normalizace: 99.99. percentil na -6 dBFS (jednotlive spicky se oriznou)
        ref = np.percentile(np.abs(audio), 99.99) if audio.size else 1
        g = 0.5 / max(ref, 1e-9)
    audio = audio * g
    clipped = np.count_nonzero(np.abs(audio) > 1)
    out = wave.open(a.output, "wb")
    out.setnchannels(1)
    out.setsampwidth(2)
    out.setframerate(a.rate)
    out.writeframes(np.clip(audio * 32767, -32768, 32767).astype("<i2").tobytes())
    out.close()
    print(f"Hotovo: {a.output}, {done / fs:.1f} s, {a.rate} Hz, zesileni "
          f"{20 * np.log10(g):.1f} dB, orezanych vzorku {clipped}")


if __name__ == "__main__":
    main()
