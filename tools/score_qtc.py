#!/usr/bin/env python3
"""score_qtc.py — how many QTC lines of a WAE test recording reach DXLog.

  score_qtc.py DIR      every NN_name.<decoder>.txt in DIR against NN_name.qtc.csv

The decoder's copy (raw, with CR / LF as the decoder printed them) is turned
into the text the DXLog window shows, then each line is parsed like a
Shift+click in DXLogExtDecoder:

  old   DXLog decoder 1.1.0 + IonoTTY 1.0.0: win/dxlog.c drops CR (only LF
        starts a line) and the whole line must be exactly "time call nr"
  new   CR alone also starts a line; any time-call-nr triple in the line
        (the one under the mouse), a 2-digit time takes its hour from the
        QTC above, an IonoTTY suggestion " (CALL)" is skipped

Columns: ref = QTC lines sent; seen = lines whose call and nr are in the copy;
old / new = lines a Shift+click would put into the QTC window correctly.
GPL-3.0-or-later."""
import argparse
import csv
import glob
import os
import re

CALL = r"(?:[A-Z0-9]{1,3}/)?[A-Z0-9]{1,2}[0-9][A-Z0-9]{0,3}[A-Z](?:/[A-Z0-9]{1,4})?"
SEP = r"[ \t\-/.:=]+"
OLD = re.compile(r"^\s*([0-9QWERTYUIOP]{3,4})" + SEP + "(" + CALL + ")" + SEP + r"([0-9QWERTYUIOP]{1,4})\s*$")
NEW = re.compile(r"(?<![A-Z0-9/])([0-9QWERTYUIOP]{3,4}|[0-9]{2})" + SEP + "(" + CALL + ")" + SEP +
                 r"([0-9QWERTYUIOP]{1,4})(?![A-Z0-9])")
FULLTIME = re.compile(r"(?<![A-Z0-9/])([0-9QWERTYUIOP]{4})" + SEP + CALL + SEP + r"[0-9QWERTYUIOP]{1,4}(?![A-Z0-9])")
SUGG = re.compile(r"\([A-Z0-9/]+\)")


def blank_sugg(s):
    return SUGG.sub(lambda m: " " * len(m.group(0)), s)


def figs(s):
    return s.translate(str.maketrans("QWERTYUIOP", "1234567890"))


def dxlog_text(raw, cr_newline=False):
    """What the DXLog window holds: dxl_char() + AppendText() (upper case)."""
    out = []
    last_cr = False
    for c in raw:
        if c == "\r":
            if cr_newline:
                out.append("\n")
            last_cr = True
            continue
        if c == "\n":
            if not (cr_newline and last_cr):
                out.append("\n")
            last_cr = False
            continue
        last_cr = False
        out.append(c)
    return "".join(out).upper()


def parse_old(text):
    rows = []
    for ln in text.split("\n"):
        m = OLD.match(ln)
        if m:
            rows.append((figs(m.group(1)), m.group(2), figs(m.group(3))))
    return rows


def hour_above(text, pos):
    """the hour of the nearest full HHMM QTC time before pos"""
    best = None
    for m in FULLTIME.finditer(blank_sugg(text[max(0, pos - 4000):pos])):
        best = figs(m.group(1))[:2]
    return best


def parse_new(text):
    rows = []
    for m in NEW.finditer(blank_sugg(text)):
        t = figs(m.group(1))
        if len(t) == 2:
            h = hour_above(text, m.start())
            if h is None:
                continue
            t = h + t
        elif len(t) == 3:
            t = "0" + t
        rows.append((t, m.group(2), figs(m.group(3))))
    return rows


def norm_nr(s):
    return s.lstrip("0") or "0"


def score(ref, rows):
    want = {(r["time"], r["call"], norm_nr(r["nr"])) for r in ref}
    got = {(t, c, norm_nr(n)) for t, c, n in rows}
    return len(want & got)


def seen(ref, raw):
    t = re.sub(r"[^A-Z0-9]+", " ", raw.upper())
    toks = t.split()
    n = 0
    for r in ref:
        for i in range(len(toks) - 1):
            if toks[i] == r["call"] and norm_nr(figs(toks[i + 1])) == norm_nr(r["nr"]):
                n += 1
                break
    return n


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir")
    a = ap.parse_args()
    refs = sorted(glob.glob(os.path.join(a.dir, "*.qtc.csv")))
    print(f"{'file':34s} {'dec':3s} {'ref':>3s} {'seen':>4s} {'old':>3s} {'new':>3s}")
    tot = {}
    for rf in refs:
        base = rf[:-len(".qtc.csv")]
        with open(rf) as f:
            ref = list(csv.DictReader(f))
        for cp in sorted(glob.glob(base + ".*.txt")):
            dec = cp[len(base) + 1:-4]
            with open(cp, newline="") as f:
                raw = f.read()
            s = seen(ref, raw)
            o = score(ref, parse_old(dxlog_text(raw, False)))
            n = score(ref, parse_new(dxlog_text(raw, True)))
            t = tot.setdefault(dec, [0, 0, 0, 0])
            for i, v in enumerate((len(ref), s, o, n)):
                t[i] += v
            print(f"{os.path.basename(base):34s} {dec:3s} {len(ref):3d} {s:4d} {o:3d} {n:3d}")
    for dec, t in sorted(tot.items()):
        print(f"{'TOTAL':34s} {dec:3s} {t[0]:3d} {t[1]:4d} {t[2]:3d} {t[3]:3d}")


if __name__ == "__main__":
    main()
