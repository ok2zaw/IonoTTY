"""TinyFSK (EasyFSK) emulator on a pty, for testing IonoTTY under Wine.
Links the pty to Wine's COMn and logs what it receives and keys.
Configuration menu as firmware 2.2.1: ~0/~1 polarity, ~4/~5/~7 speed, ~?,
~L/~T/~l/~t <ms> Enter (PTT/PA lead/tail). TINYFSK_EMU_OLD=1: firmware
before 2.2.0 (no times; their digits would be keyed as text)."""
import os, sys, time, select, tty
com, log = sys.argv[1], sys.argv[2]
secs = float(sys.argv[3]) if len(sys.argv) > 3 else 60
m, s = os.openpty()
tty.setraw(m)
name = os.ttyname(s)
link = os.path.expanduser(f"~/.wine/dosdevices/{com}")
try: os.remove(link)
except FileNotFoundError: pass
os.symlink(name, link)
L = open(log, "w", buffering=1)
def w(b): os.write(m, b)
t0 = time.time()
def ts(): return f"{time.time()-t0:6.2f}"
old = os.environ.get("TINYFSK_EMU_OLD") == "1"
st = {"baud": 45.45, "mark_high": True, "L": 150, "T": 25, "l": 80, "t": 80}
def dump():
    t = "\nTinyFSK " + ("2.1.0" if old else "2.2.1") + " - OK2ZAW mods.\nCurrent configuration:\n"
    t += f"   Speed (baud):  {st['baud']:.2f}\n   Polarity        mark = logical {'HIGH' if st['mark_high'] else 'LOW'}\n"
    if not old:
        t += f"   PTT lead (ms): {st['L']}\n   PTT tail (ms): {st['T']}\n   PA lead  (ms): {st['l']}\n   PA tail  (ms): {st['t']}\n"
    w(t.encode())
time.sleep(0.3)
if os.environ.get("TINYFSK_EMU_QUIET") != "1": dump()   # (a box whose port open does not reset it: nothing)
w(b"\ncmd:\n")
buf = []; ptt = False; end = False; cfg = False; num = None; next_t = 0; keyed = ""
while time.time() - t0 < secs:
    r, _, _ = select.select([m], [], [], 0.01)
    if r:
        try: data = os.read(m, 256)
        except OSError: break
        for c in data:
            ch = chr(c)
            L.write(f"{ts()} rx {ch!r}\n")
            if num is not None:
                k, v = num
                if ch.isdigit():
                    if v is None or v <= 999: num = (k, (v or 0) * 10 + int(ch)); w(ch.encode())
                elif ch in "\r\n":
                    if v is not None: st[k] = v
                    L.write(f"{ts()} config {k} = {v} -> {st[k]}\n"); num = None; dump()
                elif ch == "~": num = None; w(b"\nCancelled.\n")
            elif cfg:
                cfg = False
                if ch in "457": st["baud"] = {"4": 45.45, "5": 50.0, "7": 75.0}[ch]
                elif ch in "01": st["mark_high"] = ch == "0"
                elif ch in "LTlt" and not old:
                    num = (ch, None); w(b"\nEnter new value in ms (0-9999) and press Enter,\nor press Enter alone to view the current value: ")
                    continue
                elif ch != "?": w(b"\nNot a recognized command. Exiting configuration mode.\n")
                L.write(f"{ts()} config {ch!r} -> {st}\n")
                dump()
            elif ch == "~": cfg = True
            elif ch == "[":
                if not ptt:
                    ptt = True; end = False; next_t = time.time() + (st['l'] + st['L']) / 1000
                    L.write(f"{ts()} PTT on\n")
                else: end = False
            elif ch == "]": end = True
            elif ch == "\\":
                buf = []
                if ptt:
                    ptt = False; L.write(f"{ts()} PTT off (abort)\n"); w(b"\ncmd:\n")
            else: buf.append(ch)
    if ptt and time.time() >= next_t:
        if buf:
            ch = buf.pop(0); keyed += ch; w(ch.encode())
            next_t = time.time() + 7.5 / st['baud']
        elif end:
            time.sleep((st['t'] + st['T']) / 1000); ptt = False
            L.write(f"{ts()} PTT off, keyed {keyed!r}\n"); keyed = ""
            w(b"\ncmd:\n")
        else:
            next_t = time.time() + 7.5 / st['baud']   # diddle
L.write(f"{ts()} done, box {st}\n")
os.remove(link)
