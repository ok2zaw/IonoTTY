#!/usr/bin/env python3
"""
fake_hermes.py - jednoduchy simulator Red Pitaya sdr_receiver_hpsdr (HPSDR P1)
pro otestovani rtty_rec.py bez hardwaru. Generuje RTTY signaly (45.45 Bd,
posuv 170 Hz) na zadanych absolutnich kmitoctech + sum.

    python3 fake_hermes.py --signals 14083500,7047000 [--drop 0.001]
Pak v config.toml nastav host = "127.0.0.1".
"""
import argparse
import socket
import struct
import time

import numpy as np

RATES = [48000, 96000, 192000, 384000]
RX_FREQ_C0 = [0x04, 0x06, 0x08, 0x0A, 0x0C, 0x0E, 0x10, 0x24]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=1024)
    ap.add_argument("--signals", default="3590000,7047000,10141000,14083500,21085000,28095000")
    ap.add_argument("--drop", type=float, default=0.0, help="podil zahozenych paketu")
    a = ap.parse_args()
    sigs = [float(x) for x in a.signals.split(",") if x]

    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("0.0.0.0", a.port))
    s.setblocking(False)
    rate, nrx, freqs = 48000, 1, [0] * 8
    running, client, seq = False, None, 0
    rng = np.random.default_rng(1)
    phase = np.zeros((8, len(sigs)))
    bitclock = 0.0
    bits = rng.integers(0, 2, len(sigs))
    t_next = time.monotonic()
    print(f"fake_hermes na portu {a.port}, signaly {sigs}")
    while True:
        # --- prijem prikazu
        while True:
            try:
                d, addr = s.recvfrom(2048)
            except BlockingIOError:
                break
            if d[:3] == b"\xef\xfe\x02":
                s.sendto(b"\xef\xfe\x02" + bytes.fromhex("00112233aabb") + bytes([32, 1])
                         + bytes(49), addr)
            elif d[:3] == b"\xef\xfe\x04":
                running, client = bool(d[3] & 1), addr
                print("START" if running else "STOP", addr, "rate", rate, "nrx", nrx,
                      "freqs", freqs[:nrx])
                t_next = time.monotonic()
            elif d[:4] == b"\xef\xfe\x01\x02" and len(d) == 1032:
                for off in (8, 520):
                    c = d[off + 3:off + 8]
                    a0 = c[0] & 0xFE
                    if a0 == 0:
                        rate = RATES[c[1] & 3]
                        nrx = ((c[4] >> 3) & 7) + 1
                    elif a0 in RX_FREQ_C0:
                        freqs[RX_FREQ_C0.index(a0)] = struct.unpack(">I", c[1:5])[0]
        if not running:
            time.sleep(0.005)
            continue
        # --- generovani dat v realnem case
        stride = 6 * nrx + 2
        spf = 504 // stride
        npk = max(1, int(rate * 0.01 / (2 * spf)))
        now = time.monotonic()
        if now < t_next:
            time.sleep(min(0.005, t_next - now))
            continue
        t_next += npk * 2 * spf / rate
        n = npk * 2 * spf
        out = (rng.standard_normal((nrx, n)) + 1j * rng.standard_normal((nrx, n))) * 10 ** (-75 / 20)
        # RTTY: kazdy signal ma bit, ktery se meni rychlosti 45.45 Bd (zjednodusene, po davkach)
        bitclock += n / rate * 45.45
        if bitclock >= 1:
            bitclock %= 1
            bits = rng.integers(0, 2, len(sigs))
        for k in range(nrx):
            for j, fs in enumerate(sigs):
                off = fs + (85 if bits[j] else -85) - freqs[k]
                if abs(off) < rate / 2:
                    ph = phase[k, j] + 2 * np.pi * off / rate * np.arange(1, n + 1)
                    out[k] += 10 ** (-40 / 20) * np.exp(1j * ph)
                    phase[k, j] = ph[-1] % (2 * np.pi)
        v = np.stack([out.real, out.imag], -1)                 # (nrx, n, 2)
        v = np.clip(np.round(v * (1 << 23)), -(1 << 23), (1 << 23) - 1).astype(np.int32)
        v = v.transpose(1, 0, 2).reshape(npk, 2, spf, nrx * 2)  # (pkt, frame, smp, nrx*2)
        b = np.stack([(v >> 16) & 255, (v >> 8) & 255, v & 255], -1).astype(np.uint8)
        b = b.reshape(npk, 2, spf, nrx * 6)
        frame = np.zeros((npk, 2, 512), np.uint8)
        frame[:, :, 0:3] = 0x7F
        body = np.zeros((npk, 2, spf, stride), np.uint8)
        body[..., :nrx * 6] = b
        frame[:, :, 8:8 + spf * stride] = body.reshape(npk, 2, -1)
        for p in range(npk):
            hdr = b"\xef\xfe\x01\x06" + struct.pack(">I", seq)
            seq = (seq + 1) & 0xFFFFFFFF
            if a.drop and rng.random() < a.drop:
                continue
            s.sendto(hdr + frame[p].tobytes(), client)


if __name__ == "__main__":
    main()
