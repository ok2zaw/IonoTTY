#!/usr/bin/env python3
"""band_batch.py — run IonoTTY's decoders over whole-band IQ recordings.

  band_batch.py RECORDINGS_DIR OUT_DIR [--decoders ABC] [--minutes 20]
                [--jobs N] [--decode-wav PATH] [--no-mirror] [--only GLOB]

RECORDINGS_DIR holds the recorder's hourly files, in any subfolders, e.g.
  2026-12-12/20m/20m_20261212_140000Z_14085kHz_RF.wav
(Red Pitaya / HDSDR IQ WAV: PCM, 2 channels, 24-bit, 48 kS/s).

Each file is cut into pieces of --minutes. In each piece:
  1. find RTTY signals: 170 Hz tone pairs in 10-s spectra, gathered into
     channels by frequency (a channel = >= 30 s of activity);
  2. bring every channel to audio, mark 2125 / space 2295 Hz at 12 kS/s
     (one FFT per block shared by all channels);
  3. run decode_wav with decoder A, B and/or C on each channel.

OUT_DIR/<piece>/ch_<offset>.<dec>.txt   what each decoder printed
OUT_DIR/calls.csv                       piece, band, offset Hz, decoder, call, count
OUT_DIR/summary.csv                     per piece: channels and calls per decoder

Finished pieces are skipped, so it can be stopped and run again.

The recordings so far are spectrally mirrored (with L=I, R=Q the RTTY mark
comes out as the lower tone): the IQ is conjugated unless --no-mirror. The
true RF of a channel is then centre + offset.

Needs numpy, and decode_wav built from this repository (cmake; decoder C
needs the default IONOTTY_DEEP=ON). GPL-3.0-or-later.
"""
import argparse
import collections
import concurrent.futures as cf
import csv
import fnmatch
import os
import re
import struct
import subprocess
import sys
import wave

import numpy as np

FS = 48000          # IQ rate
AFS = 12000         # audio rate given to decode_wav
CALL = re.compile(r'(?<![A-Z0-9/])((?:[A-Z]{1,2}|[0-9][A-Z]|[A-Z][0-9])[0-9][A-Z]{1,4}'
                  r'(?:/[A-Z0-9]{1,3})?)(?![A-Z0-9])')


# ---- IQ WAV ---------------------------------------------------------------

def wav_data(path):
    """(offset of the data, frames, centre Hz or None) of an IQ WAV."""
    with open(path, 'rb') as f:
        h = f.read(12)
        if h[:4] != b'RIFF' or h[8:] != b'WAVE':
            raise ValueError('not a WAV')
        centre = None
        while True:
            c = f.read(8)
            if len(c) < 8:
                raise ValueError('no data chunk')
            cid, sz = c[:4], struct.unpack('<I', c[4:])[0]
            if cid == b'fmt ':
                fmt = struct.unpack('<HHIIHH', f.read(16))
                f.seek(sz - 16, 1)
                if fmt[1] != 2 or fmt[2] != FS or fmt[5] != 24:
                    raise ValueError('want 2 ch, 48 kS/s, 24-bit, got %r' % (fmt,))
            elif cid == b'auxi':
                d = f.read(sz)
                centre = struct.unpack('<I', d[32:36])[0]
            elif cid == b'data':
                return f.tell(), sz // 6, centre
            else:
                f.seek(sz + (sz & 1), 1)


def read_iq(path, off, start, n, mirror):
    with open(path, 'rb') as f:
        f.seek(off + 6 * start)
        b = np.frombuffer(f.read(6 * n), dtype=np.uint8)
    b = b[:len(b) // 6 * 6].reshape(-1, 3).astype(np.int32)
    v = (b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16))
    v = ((v << 8) >> 8).reshape(-1, 2).astype(np.float32)
    q = -v[:, 1] if mirror else v[:, 1]
    return (v[:, 0] + 1j * q).astype(np.complex64)


# ---- 1. signals -----------------------------------------------------------

def find_channels(x, min_snr=7.0, min_dip=3.0, edge=20800.0):
    """Offsets (Hz) of RTTY 170 Hz channels active for >= 30 s."""
    N = 24000                                   # 2 Hz bins
    w = np.hanning(N).astype(np.float32)
    hits = []
    for t0 in range(0, len(x) - 10 * FS + 1, 10 * FS):
        seg = x[t0:t0 + 10 * FS]
        P = np.zeros(N)
        k = 0
        for i in range(0, len(seg) - N, N // 2):
            P += np.abs(np.fft.fft(seg[i:i + N] * w)) ** 2
            k += 1
        S = 10 * np.log10(np.fft.fftshift(P / max(k, 1)) + 1e-9)
        fr = (np.arange(N) - N // 2) * 2.0
        S = np.convolve(S, np.ones(3) / 3, 'same')
        fl = np.median(S)
        M = np.maximum.reduce([np.roll(S, s) for s in range(-3, 4)])
        lo, hi = np.roll(M, 43), np.roll(M, -43)    # the tones 85 Hz either side
        sc = np.minimum(lo, hi) - fl
        dip = np.minimum(lo, hi) - S
        for i in np.where((sc > min_snr) & (dip > min_dip) & (np.abs(fr) < edge))[0]:
            if sc[i] == sc[max(0, i - 30):i + 31].max():
                hits.append(fr[i])
    tracks = []
    for c in sorted(hits):
        if tracks and c - tracks[-1][-1] <= 40:
            tracks[-1].append(c)
        else:
            tracks.append([c])
    return [float(np.median(t)) for t in tracks if len(t) >= 3]


# ---- 2. audio ---------------------------------------------------------------

def channel_audio(x, offsets, out_dir, group=8):
    """Write ch_<offset>.wav (mark 2125, space 2295 Hz) for each offset."""
    L, M, D = 1 << 20, 1 << 16, FS // AFS
    Lo, Mo = L // D, M // D
    df = FS / L
    f = np.fft.fftfreq(Lo, 1 / AFS)
    taper = np.clip((1100 - np.abs(f)) / 200, 0, 1)        # flat to 900 Hz
    taper = (0.5 - 0.5 * np.cos(np.pi * taper)).astype(np.float32)
    rel = np.fft.fftfreq(Lo, 1 / Lo).astype(np.int64)
    step, n12 = L - 2 * M, len(x) // D
    paths = []
    for g in range(0, len(offsets), group):
        cs = offsets[g:g + group]
        outs = {c: [] for c in cs}
        for n0 in range(-M, len(x) - M, step):
            blk = np.zeros(L, np.complex64)
            a, b = max(n0, 0), min(n0 + L, len(x))
            blk[a - n0:b - n0] = x[a:b]
            X = np.fft.fft(blk)
            for c in cs:
                bc = int(round(c / df))
                z = np.fft.ifft(X[(bc + rel) % L] * taper) / D
                z *= np.exp(-2j * np.pi * ((bc * n0 / L) % 1.0))
                outs[c].append(z[Mo:Lo - Mo].astype(np.complex64))
        for c in cs:
            z = np.concatenate(outs.pop(c))[:n12]
            t = np.arange(len(z))
            a = np.real(np.conj(z) * np.exp(2j * np.pi * ((2210 * t / AFS) % 1.0)))
            a *= 0.1 * 32767 / (np.sqrt(np.mean(a ** 2)) + 1e-9)
            p = os.path.join(out_dir, 'ch_%+06d.wav' % int(c))
            with wave.open(p, 'wb') as w:
                w.setnchannels(1)
                w.setsampwidth(2)
                w.setframerate(AFS)
                w.writeframes(np.clip(a, -32767, 32767).astype(np.int16).tobytes())
            paths.append(p)
    return paths


# ---- 3. decoders ------------------------------------------------------------

def decode(args):
    exe, wav, dec = args
    out = wav[:-4] + '.%s.txt' % dec
    if os.path.exists(out):
        return out
    env = dict(os.environ, IONOTTY_DEC=dec)
    with open(out + '.part', 'wb') as f:
        subprocess.run([exe, wav, '2125', '2295', '45.45', '1'], stdout=f,
                       stderr=subprocess.DEVNULL, env=env, check=False)
    os.replace(out + '.part', out)
    return out


def calls_in(path):
    with open(path, errors='ignore') as f:
        c = collections.Counter(CALL.findall(f.read()))
    return {k: n for k, n in c.items() if n >= 2}     # a call seen twice


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('recordings')
    ap.add_argument('out')
    ap.add_argument('--decoders', default='ABC')
    ap.add_argument('--minutes', type=float, default=20)
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 4)
    ap.add_argument('--decode-wav', default=os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                         '..', 'build', 'decode_wav'))
    ap.add_argument('--no-mirror', action='store_true')
    ap.add_argument('--only', default='*.wav', help='file name pattern, e.g. "40m_*"')
    ap.add_argument('--keep-audio', action='store_true')
    a = ap.parse_args()
    if not os.path.exists(a.decode_wav):
        sys.exit('decode_wav not found: %s (build it, or give --decode-wav)' % a.decode_wav)
    files = sorted(os.path.join(r, n) for r, _, ns in os.walk(a.recordings) for n in ns
                   if n.lower().endswith('.wav') and fnmatch.fnmatch(n, a.only))
    os.makedirs(a.out, exist_ok=True)
    per = int(a.minutes * 60 * FS)
    pool = cf.ThreadPoolExecutor(a.jobs)
    for path in files:
        try:
            off, frames, _ = wav_data(path)
        except ValueError as e:
            print('skip %s: %s' % (path, e))
            continue
        base = os.path.basename(path)[:-4]
        for i, start in enumerate(range(0, frames - FS * 60, per)):   # pieces >= 1 min
            name = '%s_p%02d' % (base, i)
            d = os.path.join(a.out, name)
            if os.path.exists(os.path.join(d, 'DONE')):
                continue
            os.makedirs(d, exist_ok=True)
            x = read_iq(path, off, start, min(per, frames - start), not a.no_mirror)
            offs = find_channels(x)
            todo = [p for p in (os.path.join(d, 'ch_%+06d.wav' % int(c)) for c in offs)]
            missing = [c for c, p in zip(offs, todo) if not os.path.exists(p)]
            if missing:
                channel_audio(x, missing, d)
            del x
            jobs = [(a.decode_wav, p, k) for p in todo for k in a.decoders]
            list(pool.map(decode, jobs))
            if not a.keep_audio:
                for p in todo:
                    os.remove(p)
            open(os.path.join(d, 'DONE'), 'w').close()
            print('%s: %d channels' % (name, len(offs)), flush=True)
    pool.shutdown()
    # tables
    with open(os.path.join(a.out, 'calls.csv'), 'w', newline='') as fc, \
         open(os.path.join(a.out, 'summary.csv'), 'w', newline='') as fs:
        wc, ws = csv.writer(fc), csv.writer(fs)
        wc.writerow(['piece', 'band', 'offset_hz', 'decoder', 'call', 'count'])
        ws.writerow(['piece', 'band', 'channels'] + ['calls_' + k for k in a.decoders])
        for name in sorted(os.listdir(a.out)):
            d = os.path.join(a.out, name)
            if not os.path.isdir(d):
                continue
            band = name.split('_')[0]
            got = {k: set() for k in a.decoders}
            chans = set()
            for fn in sorted(os.listdir(d)):
                m = re.match(r'ch_([+-]\d+)\.(\w)\.txt$', fn)
                if not m or m.group(2) not in got:
                    continue
                chans.add(m.group(1))
                for call, n in calls_in(os.path.join(d, fn)).items():
                    wc.writerow([name, band, int(m.group(1)), m.group(2), call, n])
                    got[m.group(2)].add(call)
            ws.writerow([name, band, len(chans)] + [len(got[k]) for k in a.decoders])
    print('done:', a.out)


if __name__ == '__main__':
    main()
