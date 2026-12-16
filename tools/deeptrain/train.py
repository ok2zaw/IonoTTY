#!/usr/bin/env python3
"""train.py — fine-tune decoder C (e04's DeepRTTY) on synthetic RTTY laid on
real band noise from your IQ recordings. Stop it any time (Ctrl+C, sleep,
restart): run the same command again and it goes on from the last checkpoint.

  python3 train.py --recordings "/Volumes/OL7M2/testovaci nahravky RTTY/more" \\
                   --calls calls.txt --out run1

Writes into --out:
  ckpt.pt                    the last checkpoint (model, optimiser, step)
  log.csv                    step, loss, validation error rate per SNR
  deeprtty-stepNNNNN.bin     the weights in IonoTTY's blob layout, every --export-every
  deeprtty-latest.bin        the newest of those
Try a blob in IonoTTY / decode_wav: IONOTTY_DEEP_BLOB=path/deeprtty-latest.bin

The front end (e04's int8 convolutions) stays as it is; the Conformer and
the classifier learn, held near e04's weights (L2-SP) so that what the model
already knows is not lost. Needs torch and numpy; uses Apple's GPU (mps) or
CUDA when there is one. GPL-3.0-or-later.
"""
import argparse
import csv
import math
import os
import random
import signal
import sys
import time

import numpy as np
import torch

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import drtty  # noqa: E402
import data  # noqa: E402

BLOB = os.path.join(HERE, "..", "..", "third_party", "drtty", "deeprtty.bin")
VAL_SNRS = (20, 5, 0, -4)


def edit_distance(a, b):
    d = list(range(len(b) + 1))
    for i, x in enumerate(a, 1):
        p, d[0] = d[0], i
        for j, y in enumerate(b, 1):
            p, d[j] = d[j], min(d[j] + 1, d[j - 1] + 1, p + (x != y))
    return d[-1]


class Windows(torch.utils.data.IterableDataset):
    def __init__(self, recordings, calls, seconds, seed, real=(), real_frac=0.0):
        self.recordings, self.calls, self.seconds, self.seed = recordings, calls, seconds, seed
        self.real, self.real_frac = list(real), real_frac

    def __iter__(self):
        wi = torch.utils.data.get_worker_info()
        seed = self.seed * 1000 + (wi.id if wi else 0)
        g = data.WindowGen(self.recordings, self.calls, self.seconds, seed=seed)
        rg = data.RealGen(self.real, self.recordings, seed=seed) if self.real else None
        rr = random.Random(seed)
        while True:
            if rg is not None and rr.random() < self.real_frac:
                tile, codes, _ = rg.window()
            else:
                tile, codes, _ = g.window()
            yield torch.from_numpy(tile), torch.tensor(codes, dtype=torch.long)


def collate(batch):
    tiles = torch.stack([b[0] for b in batch])
    lens = torch.tensor([len(b[1]) for b in batch], dtype=torch.long)
    targets = torch.cat([b[1] for b in batch]) if lens.sum() else torch.zeros(0, dtype=torch.long)
    return tiles, targets, lens


def validation_set(path, recordings, calls, seconds, n_per_snr=60):
    if os.path.exists(path):
        z = np.load(path, allow_pickle=True)
        return list(z["items"])
    g = data.WindowGen(recordings, calls, seconds, seed=12345)
    items = []
    for snr in VAL_SNRS:
        for _ in range(n_per_snr):
            tile, codes, _ = g.window(snr)
            items.append((snr, tile, np.array(codes, np.int64)))
    np.savez(path, items=np.array(items, dtype=object))
    return items


def real_validation_set(path, shards, recordings, n=80):
    """Held-out real windows, as they are (key 'r0') and 10 dB weaker ('r-10')."""
    if os.path.exists(path):
        z = np.load(path, allow_pickle=True)
        return list(z["items"])
    g = data.RealGen(shards, recordings, seed=4321, cache=len(shards))
    rr = random.Random(4321)
    items = []
    for key, drop in (("r0", 0.0), ("r-10", 10.0)):
        for _ in range(n):
            sh = g.cache[rr.randrange(len(g.cache))] if g.cache else g._shard()
            i = rr.randrange(len(sh["codes"]))
            zz = sh["z"][i].astype(np.float32).view(np.complex64)[:, 0]
            snr, n0 = float(sh["snr"][i, 0]), float(sh["snr"][i, 1])
            tile = g.make(zz, snr, n0, min(drop, max(0.0, snr + 9)), 0.0)
            items.append((key, tile, np.array(sh["codes"][i], np.int64)))
    np.savez(path, items=np.array(items, dtype=object))
    return items


def validate(net, items, device):
    net.eval()
    err = {s: [0, 0] for s in dict.fromkeys(c[0] for c in items)}
    with torch.no_grad():
        for i in range(0, len(items), 32):
            chunk = items[i:i + 32]
            tiles = torch.from_numpy(np.stack([c[1] for c in chunk])).to(device)
            lp = net(tiles).cpu()
            for (snr, _, codes), l in zip(chunk, lp):
                out = drtty.greedy(l)
                err[snr][0] += edit_distance(out, list(codes))
                err[snr][1] += max(1, len(codes))
    net.train()
    return {s: e / n for s, (e, n) in err.items()}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--recordings", help="folder of whole-band IQ WAVs (the band noise); none = white noise")
    ap.add_argument("--calls", nargs="*", default=[os.path.join(os.path.dirname(os.path.abspath(__file__)), "calls.txt")], help="text files of callsigns (one or more a line)")
    ap.add_argument("--out", required=True)
    ap.add_argument("--init", default=BLOB, help="weights to start from (a blob)")
    ap.add_argument("--steps", type=int, default=30000)
    ap.add_argument("--batch", type=int, default=32)
    ap.add_argument("--lr", type=float, default=1e-4)
    ap.add_argument("--l2sp", type=float, default=1e-2, help="pull towards the initial weights")
    ap.add_argument("--seconds", type=float, default=6.0)
    ap.add_argument("--workers", type=int, default=max(1, (os.cpu_count() or 2) - 2))
    ap.add_argument("--device", default="auto")
    ap.add_argument("--ckpt-every", type=int, default=200)
    ap.add_argument("--export-every", type=int, default=2000)
    ap.add_argument("--val-every", type=int, default=1000)
    ap.add_argument("--real", help="folder from prep_real.py: real stations labelled by decoder C")
    ap.add_argument("--real-frac", type=float, default=0.7, help="share of real windows in a batch")
    ap.add_argument("--no-cache", action="store_true", help="read band noise from the recordings all the time")
    ap.add_argument("--no-mirror", action="store_true", help="(not used yet: the recordings' IQ is conjugated)")
    a = ap.parse_args()

    os.makedirs(a.out, exist_ok=True)
    dev = a.device
    if dev == "auto":
        dev = "mps" if torch.backends.mps.is_available() else "cuda" if torch.cuda.is_available() else "cpu"
    device = torch.device(dev)
    calls = []
    for p in a.calls:
        with open(p, errors="ignore") as f:
            calls += [w for line in f for w in line.split() if any(ch.isdigit() for ch in w) and
                      any(ch.isalpha() for ch in w) and not line.startswith("#")]
    calls = sorted(set(c.upper() for c in calls)) or None
    print(f"device {dev}, {len(calls or [])} calls, recordings: {a.recordings or 'none (white noise)'}", flush=True)

    tensors, sha = drtty.read_blob(a.init)
    net = drtty.DrttyNet(tensors).to(device)
    init = {n: p.detach().clone() for n, p in net.named_parameters()}
    opt = torch.optim.AdamW(net.parameters(), lr=a.lr, weight_decay=0.0)
    step = 0
    ck = os.path.join(a.out, "ckpt.pt")
    if os.path.exists(ck):
        st = torch.load(ck, map_location=device, weights_only=False)
        net.load_state_dict(st["model"])
        opt.load_state_dict(st["opt"])
        step = st["step"]
        print(f"resumed at step {step}", flush=True)

    def lr_at(s):
        warm = 500
        if s < warm:
            return a.lr * (s + 1) / warm
        return a.lr * 0.5 * (1 + math.cos(math.pi * min(1.0, (s - warm) / max(1, a.steps - warm))))

    noise = a.recordings
    if a.recordings and not a.no_cache:
        # band noise copied once to the output folder: after that training
        # does not touch the recordings' disk (it may sleep or be unplugged)
        noise = os.path.join(a.out, data.BG_CACHE)
        if not data.build_bg_cache(a.recordings, noise):
            noise = None
    a.recordings = noise
    val = validation_set(os.path.join(a.out, "val.npz"), a.recordings, calls, a.seconds)
    train_real = []
    if a.real:
        shards = data.real_shards(a.real)
        vs = [p for p in shards if data.is_val_shard(p)]
        train_real = [p for p in shards if not data.is_val_shard(p)]
        print(f"real: {len(train_real)} stretches for training, {len(vs)} for validation", flush=True)
        if vs:
            val += real_validation_set(os.path.join(a.out, "val_real.npz"), vs, a.recordings)
    keys = list(dict.fromkeys(c[0] for c in val))
    logp = os.path.join(a.out, "log.csv")
    if not os.path.exists(logp):
        with open(logp, "w", newline="") as f:
            csv.writer(f).writerow(["step", "time", "loss"] + [f"err_{s}" + ("" if str(s).startswith("r") else "dB")
                                                               for s in keys])
        e = validate(net, val, device)
        with open(logp, "a", newline="") as f:
            csv.writer(f).writerow([step, time.strftime("%Y-%m-%d %H:%M:%S"), ""] + [f"{e[s]:.4f}" for s in keys])
        print("start:", " ".join(f"{s} {e[s]:.3f}" for s in keys), flush=True)

    def save():
        tmp = ck + ".tmp"
        torch.save({"model": net.state_dict(), "opt": opt.state_dict(), "step": step}, tmp)
        os.replace(tmp, ck)

    def export():
        p = os.path.join(a.out, f"deeprtty-step{step:06d}.bin")
        drtty.write_blob(p, net.tensors(), sha)
        latest = os.path.join(a.out, "deeprtty-latest.bin")
        drtty.write_blob(latest + ".tmp", net.tensors(), sha)
        os.replace(latest + ".tmp", latest)
        print(f"exported {p}", flush=True)

    stop = {"now": False}

    def on_signal(sig, frm):
        stop["now"] = True
    signal.signal(signal.SIGINT, on_signal)
    signal.signal(signal.SIGTERM, on_signal)

    ds = Windows(a.recordings, calls, a.seconds, seed=random.randrange(1 << 30), real=train_real, real_frac=a.real_frac)
    dl = torch.utils.data.DataLoader(ds, batch_size=a.batch, num_workers=a.workers, collate_fn=collate,
                                     persistent_workers=a.workers > 0, prefetch_factor=4 if a.workers else None)
    ctc = torch.nn.CTCLoss(blank=drtty.BLANK, zero_infinity=True)
    net.train()
    t0, losses = time.time(), []
    for tiles, targets, lens in dl:
        if step >= a.steps or stop["now"]:
            break
        for gp in opt.param_groups:
            gp["lr"] = lr_at(step)
        lp = net(tiles.to(device))                           # [B, T1, 33]
        T1 = lp.shape[1]
        loss = ctc(lp.transpose(0, 1).float().cpu(), targets, torch.full((lp.shape[0],), T1, dtype=torch.long), lens)
        reg = sum(((p - init[n]) ** 2).sum() for n, p in net.named_parameters())
        total = loss + a.l2sp * reg.cpu()
        opt.zero_grad()
        total.backward()
        torch.nn.utils.clip_grad_norm_(net.parameters(), 1.0)
        opt.step()
        step += 1
        losses.append(loss.item())
        if step % 50 == 0:
            print(f"step {step}  loss {np.mean(losses[-50:]):.4f}  reg {reg.item():.4f}  lr {lr_at(step):.2e}  "
                  f"{(time.time() - t0) / 50:.2f} s/step", flush=True)
            t0 = time.time()
        if step % a.ckpt_every == 0:
            save()
        if step % a.val_every == 0:
            e = validate(net, val, device)
            with open(logp, "a", newline="") as f:
                csv.writer(f).writerow([step, time.strftime("%Y-%m-%d %H:%M:%S"), f"{np.mean(losses[-a.val_every:]):.4f}"]
                                       + [f"{e[s]:.4f}" for s in keys])
            print("val:", " ".join(f"{s} {e[s]:.3f}" for s in keys), flush=True)
        if step % a.export_every == 0:
            export()
    save()
    export()
    print(f"stopped at step {step}" + ("" if step < a.steps else " (done)"), flush=True)
    os._exit(0)


if __name__ == "__main__":
    main()
