#!/usr/bin/env python3
"""
rtty_rec.py - bezobsluzny nahravac IQ pro Red Pitaya STEMlab 125-14
s aplikaci "SDR receiver compatible with HPSDR" (Pavel Demin).

Mluvi protokolem HPSDR Protocol 1 (Metis/Hermes) po UDP, naladi az 8 prijimacu
(DDC) na zadane kmitocty a kazdy prijimac uklada jako 24bit stereo WAV
(levy kanal = I, pravy = Q). Soubory se deli na useky zarovnane na hodiny
(nebo jiny pocet minut), napr. 20m_20261219_140000Z_14085kHz_RF.wav.

Pouziti:
    python3 rtty_rec.py -c config.toml
    python3 rtty_rec.py -c config.toml --discover      # jen najde Red Pitayu
    python3 rtty_rec.py -c config.toml --duration 24h  # nahravat 24 hodin

Pozadavky: Python >= 3.11, numpy. Volitelne program "flac" pro kompresi.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import json
import logging
import math
import os
import shutil
import signal
import socket
import struct
import subprocess
import sys
import time
import tomllib
from dataclasses import dataclass
from datetime import datetime, timezone
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from preview import SpectrumSource, start_preview  # noqa: E402

PORT = 1024
RATE_CODES = {48000: 0, 96000: 1, 192000: 2}
# C0 (uz posunute o 1 bit doleva) registru kmitoctu NCO pro RX1..RX8
RX_FREQ_C0 = [0x04, 0x06, 0x08, 0x0A, 0x0C, 0x0E, 0x10, 0x24]
PKT_LEN = 1032
START_CMD = b"\xef\xfe\x04\x01" + bytes(60)
STOP_CMD = b"\xef\xfe\x04\x00" + bytes(60)
DISCOVERY = b"\xef\xfe\x02" + bytes(60)

log = logging.getLogger("rtty_rec")
STOP_REQUESTED = False   # Ctrl+C / ukonceni sluzby: nerestartovat


# --------------------------------------------------------------------------- #
# Konfigurace
# --------------------------------------------------------------------------- #
@dataclass
class RxCfg:
    name: str
    center_hz: int
    active: object = "always"   # "always" | "day" | "night" | [(od_min, do_min), ...] UTC
    start_off: float | None = None   # minuty k zacatku okna (den: k vychodu, noc: k zapadu)
    end_off: float | None = None     # minuty ke konci okna (den: k zapadu, noc: k vychodu)


def load_config(path: Path) -> dict:
    if not path.exists():
        sys.exit(f"Konfigurace {path} neexistuje")
    with open(path, "rb") as f:
        cfg = tomllib.load(f)
    radio = cfg.get("radio", {})
    out = cfg.get("output", {})
    rate = int(radio.get("sample_rate", 48000))
    if rate not in RATE_CODES:
        sys.exit(f"sample_rate musi byt jedna z {sorted(RATE_CODES)}, ne {rate}")
    rxs: list[RxCfg] = []
    for r in cfg.get("rx", []):
        if r.get("enabled", True) is False:
            continue
        name = str(r["name"])
        if "center_khz" in r:
            center = float(r["center_khz"]) * 1000
        elif "range_khz" in r:
            lo, hi = (float(x) * 1000 for x in r["range_khz"])
            center = (lo + hi) / 2
            if hi - lo > 0.9 * rate:
                log.warning("%s: rozsah %.1f kHz je sirsi nez 90 %% sirky pasma "
                            "(%.1f kHz), okraje budou utlumene nebo chybet",
                            name, (hi - lo) / 1e3, rate / 1e3)
        else:
            sys.exit(f"prijimac {name}: chybi center_khz nebo range_khz")
        if not 0 < center < 61.44e6:
            sys.exit(f"prijimac {name}: kmitocet {center} Hz mimo 0-61.44 MHz")
        rxs.append(RxCfg(name, int(round(center)), parse_active(name, r.get("active", "always")),
                          *rx_offsets(r)))
    if not 1 <= len(rxs) <= 8:
        sys.exit(f"potreba 1 az 8 zapnutych prijimacu, v konfiguraci je {len(rxs)}")
    if len({r.name for r in rxs}) != len(rxs):
        sys.exit("jmena prijimacu musi byt unikatni")
    return {
        "host": str(radio.get("host", "")).strip(),
        "bind": str(radio.get("bind", "")).strip(),
        "rate": rate,
        "dither": bool(radio.get("dither", False)),
        "random": bool(radio.get("random", False)),
        # relativni cesta se bere vuci slozce s config.toml (spusteni z Planovace uloh)
        "dir": (path.resolve().parent / Path(out.get("dir", "./nahravky")).expanduser()),
        "chunk_min": int(out.get("chunk_minutes", 60)),
        "compress": str(out.get("compress", "none")).lower(),
        "min_free_gb": float(out.get("min_free_gb", 10)),
        "rx": rxs,
        "preview_port": int(cfg.get("preview", {}).get("port", 8073)),
        "preview_bind": str(cfg.get("preview", {}).get("bind", "127.0.0.1")),
        "lat": float(cfg.get("schedule", {}).get("lat", 49.8)),
        "lon": float(cfg.get("schedule", {}).get("lon", 15.5)),
        "margin_min": float(cfg.get("schedule", {}).get("twilight_margin_minutes", 60)),
    }


def rx_offsets(r: dict) -> tuple[float | None, float | None]:
    m = r.get("twilight_margin_minutes")
    st = -float(m) if m is not None else None
    en = float(m) if m is not None else None
    if "start_offset_minutes" in r:
        st = float(r["start_offset_minutes"])
    if "end_offset_minutes" in r:
        en = float(r["end_offset_minutes"])
    return st, en


def parse_active(name: str, v) -> object:
    if isinstance(v, str) and v in ("always", "day", "night"):
        return v
    if isinstance(v, str):
        v = [v]
    if not isinstance(v, list):
        sys.exit(f"prijimac {name}: active musi byt always/day/night nebo seznam \"HH:MM-HH:MM\"")
    out = []
    for w in v:
        try:
            a, b = w.split("-")
            out.append(tuple(int(t.split(":")[0]) * 60 + int(t.split(":")[1]) for t in (a, b)))
        except Exception:
            sys.exit(f"prijimac {name}: spatne casove okno {w!r}, ocekavam \"HH:MM-HH:MM\" (UTC)")
    return out


# --------------------------------------------------------------------------- #
# Vychod / zapad slunce (algoritmus NOAA, presnost cca 1 min)
# --------------------------------------------------------------------------- #
def sun_times(day: datetime, lat: float, lon: float) -> tuple[float, float] | None:
    """Vrati (vychod, zapad) jako unix cas pro dany den UTC, None = polarni den/noc."""
    d0 = datetime(day.year, day.month, day.day, tzinfo=timezone.utc)
    n = d0.timetuple().tm_yday
    g = 2 * math.pi / 365 * (n - 1 + 0.5)
    eqt = 229.18 * (0.000075 + 0.001868 * math.cos(g) - 0.032077 * math.sin(g)
                    - 0.014615 * math.cos(2 * g) - 0.040849 * math.sin(2 * g))
    dec = (0.006918 - 0.399912 * math.cos(g) + 0.070257 * math.sin(g)
           - 0.006758 * math.cos(2 * g) + 0.000907 * math.sin(2 * g)
           - 0.002697 * math.cos(3 * g) + 0.00148 * math.sin(3 * g))
    la = math.radians(lat)
    c = (math.cos(math.radians(90.833)) / (math.cos(la) * math.cos(dec))
         - math.tan(la) * math.tan(dec))
    if abs(c) > 1:
        return None
    ha = math.degrees(math.acos(c))
    noon = 720 - 4 * lon - eqt                       # minuty UTC
    t0 = d0.timestamp()
    return t0 + (noon - 4 * ha) * 60, t0 + (noon + 4 * ha) * 60


def is_daylight(t: float, lat: float, lon: float, start_s: float, end_s: float,
                want_day: bool) -> bool:
    """den: vychod + start_s .. zapad + end_s
    noc: zapad + start_s .. vychod (dalsiho dne) + end_s"""
    for dd in (-1, 0, 1):
        st = sun_times(datetime.fromtimestamp(t + dd * 86400, timezone.utc), lat, lon)
        if st is None:
            continue
        rise, sset = st
        if want_day and rise + start_s <= t < sset + end_s:
            return True
        if not want_day:
            nxt = sun_times(datetime.fromtimestamp(t + (dd + 1) * 86400, timezone.utc), lat, lon)
            if nxt and sset + start_s <= t < nxt[0] + end_s:
                return True
    return False


def rx_offsets_eff(r: "RxCfg", cfg: dict) -> tuple[float, float]:
    st = -cfg["margin_min"] if r.start_off is None else r.start_off
    en = cfg["margin_min"] if r.end_off is None else r.end_off
    return st, en


def rx_active(r: "RxCfg", t: float, cfg: dict) -> bool:
    if r.active == "always":
        return True
    if r.active in ("day", "night"):
        st, en = rx_offsets_eff(r, cfg)
        return is_daylight(t, cfg["lat"], cfg["lon"], st * 60, en * 60, r.active == "day")
    m = (t % 86400) / 60
    for a, b in r.active:
        if (a <= m < b) if a <= b else (m >= a or m < b):
            return True
    return False


def print_plan(cfg: dict, days: int = 1) -> None:
    now = time.time()
    t0 = math.floor(now / 86400) * 86400
    for d in range(days):
        day = datetime.fromtimestamp(t0 + d * 86400, timezone.utc)
        st = sun_times(day, cfg["lat"], cfg["lon"])
        if st:
            print(f"{day:%Y-%m-%d}  vychod {datetime.fromtimestamp(st[0], timezone.utc):%H:%M} UTC,"
                  f" zapad {datetime.fromtimestamp(st[1], timezone.utc):%H:%M} UTC"
                  f" (lat {cfg['lat']}, lon {cfg['lon']}, rezerva {cfg['margin_min']:.0f} min)")
        for r in cfg["rx"]:
            wins, on, since = [], None, None
            for m in range(0, 24 * 60 + 1):
                t = t0 + d * 86400 + m * 60
                a = rx_active(r, t, cfg) if m < 24 * 60 else None
                if a != on:
                    if on:
                        wins.append(f"{since // 60:02d}:{since % 60:02d}-{m // 60:02d}:{m % 60:02d}")
                    on, since = a, m
            desc = r.active if isinstance(r.active, str) else "casova okna"
            if r.active in ("day", "night"):
                st, en = rx_offsets_eff(r, cfg)
                desc += f" {st:+.0f}/{en:+.0f}m"
            print(f"  {r.name:6s} {desc:12s} nahrava UTC: {', '.join(wins) or 'nikdy'}")


def parse_duration(s: str) -> float:
    s = s.strip().lower()
    mult = {"s": 1, "m": 60, "h": 3600, "d": 86400}
    if s[-1] in mult:
        return float(s[:-1]) * mult[s[-1]]
    return float(s)


# --------------------------------------------------------------------------- #
# HPSDR Protocol 1
# --------------------------------------------------------------------------- #
def discover(bind_ip: str = "", target: str = "255.255.255.255",
             timeout: float = 1.5) -> list[dict]:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    s.bind((bind_ip, 0))
    s.settimeout(0.2)
    s.sendto(DISCOVERY, (target, PORT))
    found, t_end = [], time.monotonic() + timeout
    while time.monotonic() < t_end:
        try:
            data, addr = s.recvfrom(2048)
        except socket.timeout:
            continue
        except OSError:          # Windows: ICMP "port unreachable" -> WSAECONNRESET
            time.sleep(0.05)
            continue
        if len(data) >= 11 and data[:2] == b"\xef\xfe" and data[2] in (2, 3):
            found.append({
                "ip": addr[0],
                "mac": ":".join(f"{b:02x}" for b in data[3:9]),
                "version": data[9],
                "board": data[10],
                "busy": data[2] == 3,
            })
    s.close()
    return found


def freq_bytes(c0: int, hz: int) -> bytes:
    return bytes([c0]) + struct.pack(">I", hz)


def control_words(cfg: dict) -> list[bytes]:
    """Seznam 5bajtovych C0..C4, ktere se cyklicky posilaji do Red Pitaye."""
    rxs = cfg["rx"]
    c3 = (0x08 if cfg["dither"] else 0) | (0x10 if cfg["random"] else 0)
    # C4: bit2 = duplex (RX1 ma vlastni kmitocet), bity 5..3 = pocet RX - 1
    c4 = 0x04 | ((len(rxs) - 1) << 3)
    words = [bytes([0x00, RATE_CODES[cfg["rate"]], 0x00, c3, c4]),
             freq_bytes(0x02, rxs[0].center_hz)]           # TX = RX1 (pro jistotu)
    for i, r in enumerate(rxs):
        words.append(freq_bytes(RX_FREQ_C0[i], r.center_hz))
    return words


class HostSender:
    """Posila ridici pakety Metis (EP2) s nulovym audiem."""

    def __init__(self, sock: socket.socket, addr: tuple, words: list[bytes]):
        self.sock, self.addr, self.words = sock, addr, words
        self.seq = 0
        self.idx = 0

    def _frame(self) -> bytes:
        w = self.words[self.idx % len(self.words)]
        self.idx += 1
        return b"\x7f\x7f\x7f" + w + bytes(504)

    def send(self, n: int = 1) -> None:
        for _ in range(n):
            pkt = (b"\xef\xfe\x01\x02" + struct.pack(">I", self.seq)
                   + self._frame() + self._frame())
            self.seq = (self.seq + 1) & 0xFFFFFFFF
            try:
                self.sock.sendto(pkt, self.addr)
            except OSError as e:     # vypadek site: nekoncit, jen zalogovat
                log.debug("sendto: %s", e)

    def send_all_words(self) -> None:
        self.send((len(self.words) + 1) // 2 + 1)


# --------------------------------------------------------------------------- #
# WAV 24 bit stereo s 'auxi' blokem (SpectraVue/HDSDR: stredni kmitocet)
# --------------------------------------------------------------------------- #
def systemtime(dt: datetime) -> bytes:
    return struct.pack("<8H", dt.year, dt.month, (dt.weekday() + 1) % 7, dt.day,
                       dt.hour, dt.minute, dt.second, dt.microsecond // 1000)


class IQWav:
    HDR = 12 + 24 + 8 + 164 + 8  # RIFF + fmt + auxi + data hlavicka

    def __init__(self, path: Path, rate: int, center_hz: int, start: datetime):
        self.path, self.rate, self.center, self.start = path, rate, center_hz, start
        self.nbytes = 0
        self.f = open(path, "wb", buffering=1 << 20)
        self.f.write(self._header(start))
        self.last_fix = time.monotonic()

    def _header(self, stop: datetime) -> bytes:
        fmt = struct.pack("<4sIHHIIHH", b"fmt ", 16, 1, 2, self.rate,
                          self.rate * 6, 6, 24)
        auxi = (systemtime(self.start) + systemtime(stop)
                + struct.pack("<9I", self.center, self.rate, 0, 0, 0, 0, 0, 0, 0)
                + bytes(96))
        assert len(auxi) == 164
        body = fmt + struct.pack("<4sI", b"auxi", 164) + auxi
        return (struct.pack("<4sI4s", b"RIFF", 4 + len(body) + 8 + self.nbytes, b"WAVE")
                + body + struct.pack("<4sI", b"data", self.nbytes))

    def write(self, b: bytes) -> None:
        self.f.write(b)
        self.nbytes += len(b)
        if time.monotonic() - self.last_fix > 10:   # aby byl soubor platny i po padu
            self._fix(datetime.now(timezone.utc))

    def _fix(self, stop: datetime) -> None:
        self.f.flush()
        pos = self.f.tell()
        self.f.seek(0)
        self.f.write(self._header(stop))
        self.f.seek(pos)
        self.last_fix = time.monotonic()

    def close(self) -> None:
        self._fix(datetime.now(timezone.utc))
        self.f.close()


# --------------------------------------------------------------------------- #
# Nahravac
# --------------------------------------------------------------------------- #
def fmt_khz(hz: int) -> str:
    k = hz / 1000
    return f"{k:.0f}" if k == int(k) else f"{k:g}"


class Recorder:
    BATCH = 64  # paketu na jedno zpracovani

    def __init__(self, cfg: dict, duration: float | None, record: bool = True):
        self.cfg = cfg
        self.rxs: list[RxCfg] = cfg["rx"]
        self.nrx = len(self.rxs)
        self.rate = cfg["rate"]
        self.stride = 6 * self.nrx + 2
        self.spf = 504 // self.stride            # vzorku na 512B ramec
        self.sp_pkt = 2 * self.spf               # vzorku na paket
        self.period = cfg["chunk_min"] * 60
        self.deadline = time.time() + duration if duration else None
        self.running = True
        self.files: dict[int, IQWav] = {}
        self.next_sched = 0.0
        self.record = record
        self.spec = SpectrumSource(self)
        self.next_boundary = 0.0
        self.expected_seq: int | None = None
        self.lost = 0
        self.overload = 0
        self.pkts = 0
        self.comp_pool = (concurrent.futures.ThreadPoolExecutor(max_workers=1)
                          if cfg["compress"] == "flac" else None)
        if self.comp_pool and not shutil.which("flac"):
            sys.exit("compress = \"flac\", ale program flac neni nainstalovany")
        self.host_credit = 0.0
        self.last_stats = time.monotonic()

    # ---- soubory ----------------------------------------------------------
    def open_files(self, now: float, which: list[int] | None = None) -> None:
        """Bez 'which': uzavre vse a otevre novy usek pro aktivni prijimace.
        S 'which': jen doplni soubory pro nove zapnute prijimace (do konce useku)."""
        if which is None:
            self.close_files()
            which = [k for k, r in enumerate(self.rxs) if rx_active(r, now, self.cfg)]
            self.next_boundary = (math.floor(now / self.period) + 1) * self.period
        if not which:
            return
        free_gb = shutil.disk_usage(self.cfg["dir"]).free / 1e9
        need_gb = len(which) * self.rate * 6 * self.period / 1e9
        if free_gb - need_gb < self.cfg["min_free_gb"]:
            log.error("Malo mista: volnych %.1f GB, dalsi usek potrebuje %.1f GB, "
                      "limit min_free_gb = %.1f. Koncim.", free_gb, need_gb,
                      self.cfg["min_free_gb"])
            self.running = False
            return
        start = datetime.fromtimestamp(now, timezone.utc)
        day = self.cfg["dir"] / start.strftime("%Y-%m-%d")
        for k in which:
            r = self.rxs[k]
            d = day / r.name
            d.mkdir(parents=True, exist_ok=True)
            fn = f"{r.name}_{start:%Y%m%d_%H%M%S}Z_{fmt_khz(r.center_hz)}kHz_RF.wav"
            self.files[k] = IQWav(d / fn, self.rate, r.center_hz, start)
            meta = {"receiver": r.name, "center_hz": r.center_hz,
                    "sample_rate": self.rate, "format": "WAV PCM 24bit stereo, L=I, R=Q",
                    "start_utc": start.isoformat(), "source": "Red Pitaya sdr_receiver_hpsdr"}
            (d / (fn[:-4] + ".json")).write_text(json.dumps(meta, indent=2))
        log.info("Otevreno %s: %s (volno %.1f GB)", start.strftime("%H:%M:%SZ"),
                 ", ".join(self.rxs[k].name for k in which), free_gb)

    def update_schedule(self, now: float) -> None:
        """Kazdou minutu: vypnout/zapnout pasma podle rozvrhu."""
        act = {k for k, r in enumerate(self.rxs) if rx_active(r, now, self.cfg)}
        off = [k for k in self.files if k not in act]
        if off:
            log.info("Rozvrh: konci %s", ", ".join(self.rxs[k].name for k in off))
            self.close_files(off)
        on = sorted(k for k in act if k not in self.files)
        if on:
            log.info("Rozvrh: zacina %s", ", ".join(self.rxs[k].name for k in on))
            self.open_files(now, on)

    def close_files(self, which: list[int] | None = None) -> None:
        for k in list(self.files if which is None else which):
            w = self.files.pop(k)
            w.close()
            secs = w.nbytes / 6 / self.rate
            log.info("Uzavren %s (%.1f min, %.0f MB)", w.path.name, secs / 60, w.nbytes / 1e6)
            if self.comp_pool:
                self.comp_pool.submit(compress_flac, w.path)

    # ---- zpracovani dat ---------------------------------------------------
    def process(self, batch: np.ndarray, gaps: list[tuple[int, int]]) -> None:
        """batch: (N, 1032) uint8. gaps: (index v batchi, pocet chybejicich paketu)."""
        n = batch.shape[0]
        fr = batch[:, 8:].reshape(n, 2, 512)
        # ADC overload: bit0 v C1, kdyz C0 adresa = 0
        c0 = fr[:, :, 3] >> 3
        self.overload += int(np.count_nonzero((c0 == 0) & (fr[:, :, 4] & 1)))
        smp = fr[:, :, 8:8 + self.spf * self.stride].reshape(n, 2 * self.spf, self.stride)
        iq = smp[:, :, :6 * self.nrx].reshape(n, 2 * self.spf, self.nrx, 2, 3)
        iq = iq[..., ::-1]                                  # big endian -> little endian
        iq = np.ascontiguousarray(iq.transpose(2, 0, 1, 3, 4))  # (rx, pkt, smp, IQ, 3)
        if gaps:
            # chybejici pakety nahradit nulami, aby sedela casova osa
            parts, prev = [], 0
            for idx, cnt in gaps:
                parts.append(iq[:, prev:idx])
                parts.append(np.zeros((self.nrx, cnt) + iq.shape[2:], np.uint8))
                prev = idx
            parts.append(iq[:, prev:])
            iq = np.concatenate(parts, axis=1)
        for k, w in self.files.items():
            w.write(iq[k].tobytes())
        self.spec.push(iq)
        if time.monotonic() - self.last_stats > 60:
            self.stats(iq)

    def stats(self, iq: np.ndarray) -> None:
        el = time.monotonic() - self.last_stats
        self.last_stats = time.monotonic()
        b = iq.reshape(self.nrx, -1, 3).astype(np.int32)
        v = (b[..., 0] | (b[..., 1] << 8) | (b[..., 2] << 16))
        v = np.where(v >= 1 << 23, v - (1 << 24), v).astype(np.float64) / (1 << 23)
        lv = []
        for k, r in enumerate(self.rxs):
            x = v[k]
            rms = 10 * math.log10(np.mean(x * x) + 1e-20)
            pk = 20 * math.log10(np.max(np.abs(x)) + 1e-12)
            lv.append(f"{r.name} {rms:.0f}/{pk:.0f}")
        log.info("%.0f pkt/s, ztraceno %d, ADC overload %d | uroven dBFS rms/peak: %s",
                 self.pkts / el, self.lost, self.overload, ", ".join(lv))
        self.pkts = 0

    # ---- hlavni smycka ----------------------------------------------------
    def run(self) -> None:
        cfg = self.cfg
        cfg["dir"].mkdir(parents=True, exist_ok=True)
        host = cfg["host"]
        if not host:
            log.info("Hledam Red Pitayu (HPSDR discovery)...")
            dev = discover(cfg["bind"])
            if not dev:
                sys.exit("Zadne HPSDR zarizeni nenalezeno. Bezi na Red Pitaye aplikace "
                         "'SDR receiver compatible with HPSDR'? Pripadne zadej host v konfiguraci.")
            host = dev[0]["ip"]
            log.info("Nalezeno: %s", dev[0])
        addr = (host, PORT)

        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 8 << 20)
        sock.bind((cfg["bind"], 0))
        sock.settimeout(0.5)
        srv = (start_preview(self.spec, cfg["preview_bind"], cfg["preview_port"])
               if cfg["preview_port"] > 0 else None)
        if not self.record:
            log.info("Rezim jen nahled: nic se neuklada.")
        sender = HostSender(sock, addr, control_words(cfg))


        for r in self.rxs:
            log.info("RX %-6s %10.3f kHz  (pokryti %.3f - %.3f kHz)", r.name,
                     r.center_hz / 1e3, (r.center_hz - self.rate / 2) / 1e3,
                     (r.center_hz + self.rate / 2) / 1e3)
        log.info("Vzorkovani %d S/s, %d RX, %.2f MB/s na disk", self.rate, self.nrx,
                 self.nrx * self.rate * 6 / 1e6)

        def start_stream():
            try:
                sock.sendto(STOP_CMD, addr)
            except OSError as e:
                log.warning("Red Pitaya neni dosazitelna (%s), zkousim dal", e)
            time.sleep(0.05)
            sender.send_all_words()
            try:
                sock.sendto(START_CMD, addr)
            except OSError:
                pass
            sender.send_all_words()
            self.expected_seq = None

        start_stream()
        buf = np.empty((self.BATCH, PKT_LEN), np.uint8)
        mv = memoryview(buf.reshape(-1))
        nb, gaps, last_rx = 0, [], time.monotonic()
        try:
            while self.running and not STOP_REQUESTED:
                if self.deadline and time.time() >= self.deadline:
                    log.info("Dosazena pozadovana delka nahravani.")
                    break
                try:
                    ln, src = sock.recvfrom_into(mv[nb * PKT_LEN:(nb + 1) * PKT_LEN])
                except (socket.timeout, ConnectionResetError, OSError) as e:
                    # Windows hlasi ICMP "port unreachable" jako ConnectionResetError
                    if not isinstance(e, socket.timeout):
                        log.debug("recv: %s", e)
                        time.sleep(0.05)
                    if time.monotonic() - last_rx > 3:
                        log.warning("Zadna data 3 s, posilam znovu START")
                        start_stream()
                        last_rx = time.monotonic()
                    continue
                if ln != PKT_LEN or buf[nb, 0] != 0xEF or buf[nb, 1] != 0xFE \
                        or buf[nb, 2] != 0x01 or buf[nb, 3] != 0x06:
                    continue
                last_rx = time.monotonic()
                seq = int.from_bytes(buf[nb, 4:8].tobytes(), "big")
                if self.expected_seq is not None and seq != self.expected_seq:
                    miss = (seq - self.expected_seq) & 0xFFFFFFFF
                    if 0 < miss < 2000:
                        gaps.append((nb, miss))
                        self.lost += miss
                    else:
                        log.warning("Skok v sekvenci (%d -> %d)", self.expected_seq, seq)
                self.expected_seq = (seq + 1) & 0xFFFFFFFF
                nb += 1
                self.pkts += 1
                # ridici pakety v tempu jako skutecny klient (126 vzorku audia @48k)
                self.host_credit += self.sp_pkt * 48000 / self.rate / 126
                if self.host_credit >= 1:
                    k = int(self.host_credit)
                    sender.send(k)
                    self.host_credit -= k
                if nb == self.BATCH:
                    now = time.time()
                    if not self.record:
                        pass
                    elif now >= self.next_boundary:
                        self.open_files(now)
                        self.next_sched = now + 60
                    elif now >= self.next_sched:
                        self.update_schedule(now)
                        self.next_sched = now + 60
                    if not self.running:
                        break
                    self.process(buf, gaps)
                    nb, gaps = 0, []
        finally:
            if nb:
                self.process(buf[:nb], gaps)
            try:
                sock.sendto(STOP_CMD, addr)
            except OSError:
                pass
            self.close_files()
            if self.comp_pool:
                log.info("Cekam na dokonceni komprese...")
                self.comp_pool.shutdown(wait=True)
            if srv:
                srv.shutdown()
                srv.server_close()
            log.info("Konec. Ztraceno paketu celkem: %d", self.lost)


def compress_flac(path: Path) -> None:
    out = path.with_suffix(".flac")
    base = ["flac", "-s", "-5", "-f", "-o", str(out)]
    nice = ["nice", "-n", "15"] if shutil.which("nice") else []
    for extra in (["--keep-foreign-metadata"], []):
        r = subprocess.run(nice + base + extra + [str(path)], capture_output=True)
        if r.returncode == 0:
            ratio = out.stat().st_size / path.stat().st_size
            path.unlink()
            log.info("FLAC %s (%.0f %% puvodni velikosti)", out.name, ratio * 100)
            return
    log.error("FLAC komprese %s selhala: %s", path.name, r.stderr.decode(errors="replace"))


def windows_keepalive() -> None:
    """Windows: vypnout QuickEdit v konzoli (klik do okna jinak program zastavi)
    a zabranit uspani PC, dokud nahravac bezi."""
    if os.name != "nt":
        return
    import ctypes
    k32 = ctypes.windll.kernel32
    # ES_CONTINUOUS | ES_SYSTEM_REQUIRED
    if k32.SetThreadExecutionState(0x80000000 | 0x00000001):
        log.info("Windows: uspani PC je po dobu nahravani zakazane")
    h = k32.GetStdHandle(-10)            # STD_INPUT_HANDLE
    mode = ctypes.c_uint32()
    if h and k32.GetConsoleMode(h, ctypes.byref(mode)):
        # ENABLE_EXTENDED_FLAGS, bez ENABLE_QUICK_EDIT_MODE (0x40)
        k32.SetConsoleMode(h, (mode.value & ~0x0040) | 0x0080)
        log.info("Windows: QuickEdit v konzoli vypnuty (klik do okna nahravani nezastavi)")


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-c", "--config", type=Path,
                    default=Path(__file__).resolve().parent / "config.toml")
    ap.add_argument("--log", type=Path, help="zapisovat log i do souboru")
    ap.add_argument("--forever", action="store_true",
                    help="pri chybe (sit, Red Pitaya vypnuta...) to zkouset znovu kazdych 30 s")
    ap.add_argument("--preview-only", action="store_true",
                    help="jen nahled pasma v prohlizeci, nic neukladat (kontrola anteny)")
    ap.add_argument("--discover", action="store_true", help="jen vyhledat zarizeni a skoncit")
    ap.add_argument("--duration", help="delka nahravani, napr. 90m, 24h, 2d")
    ap.add_argument("--plan", type=int, nargs="?", const=1, metavar="DNI",
                    help="vypsat rozvrh pasem na dnesek (nebo DNI dni) a skoncit")
    ap.add_argument("-v", "--verbose", action="store_true")
    a = ap.parse_args()
    # pythonw.exe nema konzoli (sys.stderr je None)
    handlers: list[logging.Handler] = [logging.StreamHandler()] if sys.stderr else []
    if a.log:
        a.log.parent.mkdir(parents=True, exist_ok=True)
        handlers.append(logging.FileHandler(a.log, encoding="utf-8"))
    logging.basicConfig(level=logging.DEBUG if a.verbose else logging.INFO,
                        format="%(asctime)sZ %(levelname)s %(message)s",
                        datefmt="%Y-%m-%d %H:%M:%S", handlers=handlers)
    logging.Formatter.converter = time.gmtime
    if a.discover:
        bind = ""
        if a.config.exists():
            bind = load_config(a.config)["bind"]
        print("Hledam HPSDR zarizeni...")
        devs = discover(bind)
        for d in devs:
            print(d)
        if not devs:
            print("Nic nenalezeno.")
        return
    cfg = load_config(a.config)
    if a.plan:
        print_plan(cfg, a.plan)
        return
    windows_keepalive()

    def stop(*_):
        global STOP_REQUESTED
        STOP_REQUESTED = True
    signal.signal(signal.SIGINT, stop)
    signal.signal(signal.SIGTERM, stop)
    if a.duration:
        log.info("Nahravani skonci za %s (parametr --duration)", a.duration)
    end = time.time() + parse_duration(a.duration) if a.duration else None
    while True:
        try:
            rem = None if end is None else max(1.0, end - time.time())
            Recorder(cfg, rem, record=not a.preview_only).run()
            return                       # radny konec: Ctrl+C, --duration, malo mista
        except SystemExit as e:
            if e.code in (None, 0) or STOP_REQUESTED:
                raise
            log.error("Chyba: %s", e.code)
        except Exception:
            log.exception("Neocekavana chyba")
        if not a.forever or STOP_REQUESTED or (end and time.time() >= end):
            sys.exit(1)
        log.info("Restart nahravace za 30 s...")
        for _ in range(300):
            if STOP_REQUESTED:
                return
            time.sleep(0.1)


if __name__ == "__main__":
    main()
