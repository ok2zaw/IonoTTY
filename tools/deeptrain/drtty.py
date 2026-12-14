"""drtty.py — decoder C's network (e04's DeepRTTY, 8374bf8) in PyTorch, for
fine-tuning, and its weights blob (third_party/drtty/deeprtty.bin).

The forward pass is IonoSpotter's NumPy reference (tools/deeprtty_extract.py,
ok1hra/ionospotter, GPL-3.0-or-later) written in torch, on the same tensors
by the same names, so a trained model goes back into the blob the C kernel
reads without any other conversion:
  - front end: input and first ReLU quantised to uint8 and back, int8 conv
    weights with per-channel scales; conv 1->24 stride (2,2), GroupNorm 8,
    ReLU; conv 24->48 stride (1,2), GroupNorm 8, ReLU. Not trained: it is
    kept exactly as e04 quantised it;
  - projection 192->144, LayerNorm, sinusoidal position code;
  - 4 macaron Conformer blocks (d 144, 4 heads, FFN 288, depthwise k15);
  - LayerNorm, classifier 144->33, log-softmax. 33 = ITA2 codes 0..31 + blank.

The weights are e04's (MIT, Copyright (c) 2026 e04), see deeprtty.NOTICE;
a fine-tuned blob keeps that notice. GPL-3.0-or-later.
"""
import hashlib
import math
import struct

import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F

MAGIC = b"DRTTYNN1"
NAME_LEN = 48
LAYERS, D, FF, HEADS, HEAD_DIM, DW_K = 4, 144, 288, 4, 36, 15
BINS, GROUPS, CLASSES, BLANK = 13, 8, 33, 32
RATE, FFT, WIN, HOP, BIN0 = 3200, 128, 96, 24, 26
MARK_HZ, SPACE_HZ, BAUD = 715.0, 885.0, 45.45
FRONT = ("in_scale", "w", "w_scale", "w_zp", "gn_scale", "gn_bias", "gamma", "beta")


# ---- blob ---------------------------------------------------------------------

def read_blob(path):
    """[(name, np.ndarray)] in file order, and the source sha recorded in it."""
    buf = open(path, "rb").read()
    if buf[:8] != MAGIC:
        raise ValueError("not a DRTTYNN1 blob")
    _ver, count = struct.unpack("<II", buf[8:16])
    sha = buf[16:80].decode()
    out, p = [], 80
    for _ in range(count):
        name = buf[p:p + NAME_LEN].rstrip(b"\0").decode()
        dt, nd, d0, d1, d2, d3, off, nb = struct.unpack("<II4III", buf[p + NAME_LEN:p + NAME_LEN + 32])
        p += NAME_LEN + 32
        dtype = {0: "<f4", 1: "i1", 2: "u1"}[dt]
        arr = np.frombuffer(buf[off:off + nb], dtype=dtype).reshape([d0, d1, d2, d3][:nd]).copy()
        out.append((name, arr))
    return out, sha


def write_blob(path, tensors, sha):
    """IonoSpotter's write_blob; returns the new file's sha256."""
    header = 8 + 8 + 64
    entry = NAME_LEN + 4 * 2 + 4 * 4 + 4 * 2
    off = (header + entry * len(tensors) + 63) & ~63
    entries, chunks = [], []
    for name, arr in tensors:
        nb = name.encode()
        assert len(nb) < NAME_LEN and arr.ndim <= 4
        dt = {np.dtype(np.float32): 0, np.dtype(np.int8): 1, np.dtype(np.uint8): 2}[arr.dtype]
        dims = list(arr.shape) + [1] * (4 - arr.ndim)
        data = arr.astype({0: "<f4", 1: "i1", 2: "u1"}[dt]).tobytes()
        entries.append(nb.ljust(NAME_LEN, b"\0") + struct.pack("<II4III", dt, arr.ndim, *dims, off, len(data)))
        chunks.append((off, data))
        off = (off + len(data) + 63) & ~63
    buf = bytearray(off)
    buf[0:8] = MAGIC
    buf[8:16] = struct.pack("<II", 1, len(tensors))
    buf[16:80] = sha.encode()
    p = header
    for e in entries:
        buf[p:p + len(e)] = e
        p += len(e)
    for o, data in chunks:
        buf[o:o + len(data)] = data
    with open(path, "wb") as f:
        f.write(buf)
    return hashlib.sha256(buf).hexdigest()


# ---- the model ---------------------------------------------------------------------

def _ln(x, g, b):
    return F.layer_norm(x, (D,), g, b, 1e-5)


class DrttyNet(nn.Module):
    """Parameters named as the blob's tensors ('.' -> '__' for torch)."""

    def __init__(self, tensors):
        super().__init__()
        self.order = [n for n, _ in tensors]
        self.fixed = {}                       # front end, notice: buffers, not trained
        for name, arr in tensors:
            key = name.replace(".", "__")
            if name.startswith("fe") or arr.dtype != np.float32 or name == "pe.freq":
                self.register_buffer(key, torch.from_numpy(arr.copy()))
                self.fixed[name] = key
            else:
                setattr(self, key, nn.Parameter(torch.from_numpy(arr.copy())))

    def t(self, name):
        return getattr(self, name.replace(".", "__"))

    def front(self, tile):
        """tile [B, T, 13] -> features [B, T1, 192]; no gradient (frozen)."""
        with torch.no_grad():
            x = tile[:, None]                                       # [B, 1, T, 13]
            for i, stride in ((0, (2, 2)), (1, (1, 2))):
                s = self.t(f"fe{i}.in_scale")[0]
                x = torch.clamp(torch.round(x / s), 0, 255) * s
                w = (self.t(f"fe{i}.w").float() - self.t(f"fe{i}.w_zp").float()[:, None, None, None]) \
                    * self.t(f"fe{i}.w_scale")[:, None, None, None]
                x = F.conv2d(x, w, stride=stride, padding=1)
                B, C, T, Fq = x.shape
                xg = x.reshape(B, GROUPS, -1)
                m = xg.mean(-1, keepdim=True)
                v = ((xg - m) ** 2).mean(-1, keepdim=True)
                xg = (xg - m) / torch.sqrt(v + 1e-5)
                xg = xg * self.t(f"fe{i}.gn_scale")[None, :, None] + self.t(f"fe{i}.gn_bias")[None, :, None]
                x = xg.reshape(B, C, T, Fq) * self.t(f"fe{i}.gamma")[None, :, None, None] \
                    + self.t(f"fe{i}.beta")[None, :, None, None]
                x = torch.relu(x)
            B, C, T1, Fq = x.shape
            return x.permute(0, 2, 1, 3).reshape(B, T1, C * Fq)

    def encode(self, h):
        """features [B, T1, 192] -> log-probs [B, T1, 33]."""
        t = self.t
        h = h @ t("proj.w") + t("proj.b")
        h = _ln(h, t("proj_norm.g"), t("proj_norm.b"))
        T1 = h.shape[1]
        ang = torch.arange(T1, device=h.device, dtype=h.dtype)[:, None] * t("pe.freq")[None, :]
        pe = torch.stack((torch.sin(ang), torch.cos(ang)), dim=-1).reshape(T1, D)
        h = h + pe
        sc = HEAD_DIM ** -0.25
        B = h.shape[0]

        def ffn(h, k):
            y = _ln(h, t(k + ".norm.g"), t(k + ".norm.b"))
            y = F.silu(y @ t(k + ".w1") + t(k + ".b1"))
            return h + (y @ t(k + ".w2") + t(k + ".b2")) * 0.5

        for l in range(LAYERS):
            k = f"l{l}"
            h = ffn(h, k + ".ffn1")
            y = _ln(h, t(k + ".attn_norm.g"), t(k + ".attn_norm.b"))
            qkv = y @ t(k + ".qkv.w") + t(k + ".qkv.b")
            q, kk, v = qkv.split(D, dim=-1)
            q = q.reshape(B, T1, HEADS, HEAD_DIM).transpose(1, 2) * sc
            kk = kk.reshape(B, T1, HEADS, HEAD_DIM).transpose(1, 2) * sc
            v = v.reshape(B, T1, HEADS, HEAD_DIM).transpose(1, 2)
            att = torch.softmax(q @ kk.transpose(-1, -2), dim=-1) @ v
            att = att.transpose(1, 2).reshape(B, T1, D)
            h = h + att @ t(k + ".out.w") + t(k + ".out.b")
            y = _ln(h, t(k + ".conv.norm.g"), t(k + ".conv.norm.b"))
            y = y @ t(k + ".pw_in.w") + t(k + ".pw_in.b")
            y = y[..., :D] * torch.sigmoid(y[..., D:])
            # depthwise k15 along time: weight [15][D]
            y = F.conv1d(y.transpose(1, 2), t(k + ".dw.w").t()[:, None, :], t(k + ".dw.b"),
                         padding=DW_K // 2, groups=D).transpose(1, 2)
            y = F.silu(y)
            h = h + y @ t(k + ".pw_out.w") + t(k + ".pw_out.b")
            h = ffn(h, k + ".ffn2")
            h = _ln(h, t(k + ".final_norm.g"), t(k + ".final_norm.b"))
        h = _ln(h, t("out_norm.g"), t("out_norm.b"))
        return torch.log_softmax(h @ t("cls.w") + t("cls.b"), dim=-1)

    def forward(self, tile):
        return self.encode(self.front(tile))

    def tensors(self):
        """[(name, np.ndarray)] in the blob's order, trained values."""
        out = []
        for name in self.order:
            v = self.t(name).detach().cpu().numpy()
            out.append((name, np.ascontiguousarray(v)))
        return out


# ---- audio -> tile (e04's front end, model.onnx.json of 8374bf8) ----------------------

def spectrogram(audio):
    """[T][13] tile: torch.stft center=True reflect, periodic Hann 96 in 128,
    bins 26..38 (650..950 Hz), noise_q25_active_log1p."""
    hann = (0.5 - 0.5 * np.cos(2.0 * np.pi * np.arange(WIN) / WIN)).astype(np.float32)
    window = np.zeros(FFT, np.float32)
    window[(FFT - WIN) // 2:(FFT - WIN) // 2 + WIN] = hann
    padded = np.pad(audio, (FFT // 2, FFT // 2), mode="reflect")
    frames = np.lib.stride_tricks.sliding_window_view(padded, FFT)[::HOP]
    mag = np.abs(np.fft.rfft(frames * window, axis=-1)[:, BIN0:BIN0 + BINS]).astype(np.float32)
    rank = math.floor(0.25 * (BINS - 1))
    levels = np.partition(mag, rank, axis=1)[:, rank]
    rrank = math.floor(0.9 * (levels.size - 1))
    ref = np.partition(levels, rrank)[rrank]
    flat = mag[levels >= ref * 0.01].reshape(-1)
    q = np.partition(flat, math.floor(0.25 * (flat.size - 1)))[math.floor(0.25 * (flat.size - 1))]
    noise = max(float(q) / 0.7585276164409321, float(mag.max()) * 0.001, 1e-5)
    return np.log1p(mag / noise).astype(np.float32)


# ---- ITA2 ---------------------------------------------------------------------------

LETTERS = {1: "E", 3: "A", 5: "S", 6: "I", 7: "U", 9: "D", 10: "R", 11: "J", 12: "N", 13: "F",
           14: "C", 15: "K", 16: "T", 17: "Z", 18: "L", 19: "W", 20: "H", 21: "Y", 22: "P",
           23: "Q", 24: "O", 25: "B", 26: "G", 28: "M", 29: "X", 30: "V"}
FIGURES = {1: "3", 3: "-", 6: "8", 7: "7", 9: "$", 10: "4", 11: "'", 12: ",", 13: "!",
           14: ":", 15: "(", 16: "5", 17: '"', 18: ")", 19: "2", 20: "#", 21: "6", 22: "0",
           23: "1", 24: "9", 25: "?", 26: "&", 28: ".", 29: "/", 30: ";"}
BOTH = {2: "\n", 4: " ", 8: "\r"}
FIGS, LTRS = 27, 31


def ita2_encode(text, first_ltrs=True):
    lt = {v: k for k, v in LETTERS.items()}
    fg = {v: k for k, v in FIGURES.items()}
    codes, figs = ([LTRS] if first_ltrs else []), False
    for ch in text.upper():
        if ch == " ":
            codes.append(4)
            figs = False
        elif ch == "\r":
            codes.append(8)
        elif ch == "\n":
            codes.append(2)
        elif ch in lt:
            if figs:
                codes.append(LTRS)
                figs = False
            codes.append(lt[ch])
        elif ch in fg:
            if not figs:
                codes.append(FIGS)
                figs = True
            codes.append(fg[ch])
    return codes


def ita2_decode(codes, usos=True):
    out, figs = [], False
    for c in codes:
        if c == LTRS:
            figs = False
        elif c == FIGS:
            figs = True
        elif c in BOTH:
            out.append(BOTH[c])
            if c == 4 and usos:
                figs = False
        elif c:
            out.append((FIGURES if figs else LETTERS).get(c, "?"))
    return "".join(out)


def greedy(logp):
    """[T1][33] -> ITA2 codes (CTC collapse)."""
    path = logp.argmax(-1).tolist()
    out, prev = [], None
    for c in path:
        if c == BLANK:
            prev = None
        elif c != prev:
            out.append(c)
            prev = c
    return out
