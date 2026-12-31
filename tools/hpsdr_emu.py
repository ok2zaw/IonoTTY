#!/usr/bin/env python3
"""hpsdr_emu.py — a stand-in for a TRX-DUO running Pavel Demin's
sdr_receiver_hpsdr: HPSDR protocol 1 on UDP 1024, after his server
(sdr-receiver-hpsdr.c) and FPGA code (rx.tcl, dds.v): inputs per receiver
fixed at the start, the sine arm first in each sample, a new random phase
of each receiver at each retune.

The "air" is a WAV of RTTY audio put on LSB at --rf: antenna 1 hears it at
--a dBFS, antenna 2 at --b dBFS and --phase degrees, each with its own noise.

usage: hpsdr_emu.py WAV [--inputs 12121212] [--rf 14085000] [--loss 0.001]
       [--busy] [--secs 60] [--host 0.0.0.0]
       [--also "14078:-10,14092.5:0"] more stations: kHz:dB from the first      GPL-3.0-or-later."""
import argparse, socket, struct, threading, time, wave
import numpy as np

ap = argparse.ArgumentParser()
ap.add_argument("wav")
ap.add_argument("--inputs", default="12121212")
ap.add_argument("--rf", type=float, default=14085000)
ap.add_argument("--a", type=float, default=-60)
ap.add_argument("--b", type=float, default=-63)
ap.add_argument("--phase", type=float, default=60)
ap.add_argument("--noise", type=float, default=-75, help="dBFS in 48 kHz, each antenna")
ap.add_argument("--loss", type=float, default=0)
ap.add_argument("--busy", action="store_true")
ap.add_argument("--secs", type=float, default=60)
ap.add_argument("--host", default="0.0.0.0")
ap.add_argument("--also", default="")
o = ap.parse_args()
FS = 48000
rng = np.random.default_rng(1)
w = wave.open(o.wav)
x = np.frombuffer(w.readframes(w.getnframes()), "<i2").astype(float)[::w.getnchannels()] / 32768
n = int(len(x) * FS / w.getframerate()) & ~1
X = np.fft.fft(x)[:len(x) // 2]                       # analytic, taken to 48 kS/s
Y = np.zeros(n, complex); Y[:min(len(X), n)] = X[:n]
s = np.conj(np.fft.ifft(Y))                           # LSB: RF = dial - audio
s /= np.sqrt(np.mean(np.abs(s) ** 2))
db = lambda v: 10 ** (v / 20)
s1 = s
for i, a in enumerate(filter(None, o.also.split(","))):      # the same text, shifted in time
    f, d = map(float, a.split(":"))
    s = s + np.roll(s1, (i + 1) * 77777) * db(d) * np.exp(2j * np.pi * (f * 1000 - o.rf) * np.arange(n) / FS)
nz = lambda: (rng.standard_normal(n) + 1j * rng.standard_normal(n)) * db(o.noise) / np.sqrt(2)
air = [s * db(o.a) + nz(), s * db(o.b) * np.exp(1j * np.radians(o.phase)) + nz()]

k = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
k.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
k.bind((o.host, 1024)); k.settimeout(0.5)
freq = [600000] * 8; ph = [0.0] * 8; nrx = [1]; on = [None]; gen = [0]; mox = [0]
log = lambda *a: print(f"{time.time() - t00:7.2f}", *a, flush=True)
t00 = time.time()

def cc(f):
    c0 = f[0]
    if c0 & 1 and not mox[0]: mox[0] = 1; log("!!! MOX set")
    c0 &= 0xFE
    if c0 == 0:
        if nrx[0] != ((f[4] >> 3) & 7) + 1 or f[1] & 3:
            nrx[0] = ((f[4] >> 3) & 7) + 1; log("receivers", nrx[0], "rate", f[1] & 3)
        return
    i = {4: 0, 6: 1, 8: 2, 10: 3, 12: 4, 14: 5, 16: 6, 36: 7}.get(c0)
    if i is None: return
    hz = struct.unpack(">I", f[1:5])[0]
    if hz != freq[i]: freq[i] = hz; ph[i] = rng.uniform(0, 2 * np.pi); log("rx", i + 1, hz, "Hz")

def stream(to, g):
    seq = 0; pos = 0; t0 = time.time(); head = 0
    while on[0] == to and gen[0] == g:
        R = nrx[0]; size = 6 * R + 2; m = 504 // size
        npk = 256 // m
        idx = np.arange(pos, pos + npk * 2 * m)
        rows = np.zeros((len(idx), size), np.uint8)
        for r in range(R):
            z = air[int(o.inputs[r]) - 1][idx % n] * np.exp(1j * (2 * np.pi * ((o.rf - freq[r]) % FS) * idx / FS + ph[r]))
            for q, arm in enumerate((z.imag, z.real)):          # the sine arm goes first
                v = np.round(arm * 8388607).astype(np.int64)
                for b in range(3): rows[:, 6 * r + 3 * q + b] = (v >> (16 - 8 * b)) & 255
        for p in range(npk):
            d = struct.pack(">HBBI", 0xEFFE, 1, 6, seq); seq += 1
            for h in range(2):
                a = (2 * p + h) * m
                d += bytes([127, 127, 127, 8 * head, 0, 0, 0, 0]) + rows[a:a + m].tobytes().ljust(504, b"\0")
                head = (head + 1) % 5
            if rng.random() >= o.loss: k.sendto(d, to)
        pos += len(idx)
        time.sleep(max(0, t0 + pos / FS - time.time()))
    log("stream ends")

busy = o.busy
while time.time() - t00 < o.secs:
    try: d, a = k.recvfrom(2048)
    except socket.timeout: continue
    if len(d) < 4 or d[:2] != b"\xef\xfe": continue
    if d[2] == 1 and d[3] == 2 and len(d) == 1032: cc(d[11:16]); cc(d[523:528])
    elif d[2] == 2:
        log("discovery from", a[0])
        k.sendto(bytes([0xEF, 0xFE, 3 if on[0] or busy else 2, 0, 0x1C, 0xC0, 1, 2, 3, 25, 1]) + b"R_PITAYA\x08".ljust(49, b"\0"), a)
    elif d[2] == 4:
        gen[0] += 1; busy = False
        on[0] = a if d[3] else None
        log("start" if d[3] else "stop", a[0])
        if d[3]: threading.Thread(target=stream, args=(a, gen[0]), daemon=True).start()
on[0] = None
log("end, mox", mox[0])
