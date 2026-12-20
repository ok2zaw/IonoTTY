"""WinKeyer 3.1 (RTTY) emulator on a pty, for testing IonoTTY under Wine.
Links the pty to Wine's COMn and logs what it receives and keys.
usage: wk_emu.py com5 log.txt [seconds]
env WK_EMU_VER=30 answers as an older keyer (no RTTY); WK_EMU_NOECHO=1 ignores RYMON."""
import os, sys, time, select, tty
com, log = sys.argv[1], sys.argv[2]
secs = float(sys.argv[3]) if len(sys.argv) > 3 else 60
VER = int(os.environ.get("WK_EMU_VER", "31"))
m, s = os.openpty()
tty.setraw(m)
link = os.path.expanduser(f"~/.wine/dosdevices/{com}")
try: os.remove(link)
except FileNotFoundError: pass
os.symlink(os.ttyname(s), link)
L = open(log, "w", buffering=1)
t0 = time.time()
def ts(): return f"{time.time()-t0:6.2f}"
def w(b): os.write(m, bytes(b))
BAUDS = [45.45, 50.0, 75.0, 100.0]
host = False; rtty = False; rymon = False; baud = 45.45
buf = []; ptt = False; end = False; next_t = 0; keyed = ""; lead = 0.0; tail = 0.0
status = 0xC0; args = []; want = 0; cmd = None; admin = False
def set_status(v):
    global status
    if v != status:
        status = v; w([v]); L.write(f"{ts()} status {v:02X}\n")
def cur_status():
    v = 0xC0
    if ptt: v |= 0x04
    if len(buf) > 85: v |= 0x01
    return v
while time.time() - t0 < secs:
    r, _, _ = select.select([m], [], [], 0.005)
    if r:
        try: data = os.read(m, 256)
        except OSError: break
        for c in data:
            if want:
                args.append(c); want -= 1
                if want: continue
                if cmd == 0x13:
                    p1, p2 = args
                    rtty = bool(p1 & 0x80); rymon = bool(p1 & 0x08) and not os.environ.get("WK_EMU_NOECHO")
                    baud = BAUDS[p1 & 3]
                    L.write(f"{ts()} RTTY P1={p1:02X} P2={p2:02X} on={rtty} rymon={rymon} baud={baud}\n")
                elif cmd == 0x04:
                    lead, tail = args[0] / 100, args[1] / 100
                    L.write(f"{ts()} PTT lead {args[0]*10} tail {args[1]*10} ms\n")
                cmd = None; args = []
                continue
            if admin:
                admin = False
                if c == 0x02: host = True; w([VER]); L.write(f"{ts()} host open\n")
                elif c == 0x03: host = False; rtty = False; L.write(f"{ts()} host close\n")
                elif c == 0x17: w([2]); L.write(f"{ts()} minor\n")
                elif c == 0x13: cmd = 0x13; want = 2
                else: L.write(f"{ts()} admin {c:02X}\n")
                continue
            if c == 0x00: admin = True; continue
            if c == 0x04: cmd = 0x04; want = 2; continue
            if c == 0x15: w([cur_status()]); continue
            if c == 0x0A: buf = []; L.write(f"{ts()} clear buffer\n"); continue
            if c < 0x20: L.write(f"{ts()} cmd {c:02X}\n"); continue
            ch = chr(c)
            L.write(f"{ts()} rx {ch!r}\n")
            if not (host and rtty): continue
            if ch == "[":
                if not ptt:
                    ptt = True; end = False; next_t = time.time() + lead + 0.03
                    L.write(f"{ts()} PTT on\n")
                else: end = False
            elif ch == "]": end = True
            elif ch == "\\":
                buf = []
                if ptt: ptt = False; L.write(f"{ts()} PTT off (abort), keyed {keyed!r}\n"); keyed = ""
            elif ptt: buf.append(ch)
    if ptt and time.time() >= next_t:
        if buf:
            ch = buf.pop(0); keyed += ch
            n = 4 if ch == "}" else 1
            if rymon: w(b"\r\n" if ch == "}" else ch.encode())
            next_t = time.time() + n * 7.5 / baud
        elif end:
            time.sleep(tail); ptt = False
            L.write(f"{ts()} PTT off, keyed {keyed!r}\n"); keyed = ""
        else:
            next_t = time.time() + 7.5 / baud   # diddle
    if host: set_status(cur_status())
L.write(f"{ts()} done\n")
os.remove(link)
