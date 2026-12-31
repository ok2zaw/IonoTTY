"""Minimal TCI server (ExpertSDR-like) for testing IonoTTY: streams RX audio
from a WAV, answers TRX with TxChrono, records the TX audio to a WAV."""
import socket, struct, hashlib, base64, threading, time, sys, wave, array, math
wav_in, wav_out, log = sys.argv[1], sys.argv[2], sys.argv[3]
secs = float(sys.argv[4]) if len(sys.argv) > 4 else 60
L = open(log, "w", buffering=1)
t0 = time.time()
def lg(s): L.write(f"{time.time()-t0:6.2f} {s}\n")
# RX audio: WAV → 12 kS/s float
w = wave.open(wav_in); fs = w.getframerate(); ch = w.getnchannels()
raw = array.array("h", w.readframes(w.getnframes())); raw = raw[::ch]
rx = [raw[int(i * fs / 12000)] / 32768.0 for i in range(int(len(raw) * 12000 / fs) - 1)]
srv = socket.socket(); srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
srv.bind(("127.0.0.1", 40001)); srv.listen(1); srv.settimeout(secs)
c, _ = srv.accept(); lg("client connected")
req = b""
while b"\r\n\r\n" not in req: req += c.recv(4096)
key = [l.split(b":", 1)[1].strip() for l in req.split(b"\r\n") if l.lower().startswith(b"sec-websocket-key")][0]
acc = base64.b64encode(hashlib.sha1(key + b"258EAFA5-E914-47DA-95CA-C5AB0DC85B11").digest())
c.sendall(b"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + acc + b"\r\n\r\n")
lock = threading.Lock()
def send(op, data):
    n = len(data)
    h = bytes([0x80 | op]) + (bytes([n]) if n < 126 else bytes([126]) + struct.pack(">H", n) if n < 65536 else bytes([127]) + struct.pack(">Q", n))
    with lock: c.sendall(h + data)
import os
FMT = 0 if os.environ.get("TCI_EMU_FMT") == "int16" else 3        # TCI: 0 int16 … 3 float32
def hdr(rate, length, typ, fmt=3): return struct.pack("<16I", 0, rate, fmt, 0, 0, length, typ, 2, *([0] * 8))
MOD = os.environ.get("TCI_EMU_MOD", "digu").encode()   # e.g. digl to test the mirrored spectrum
VFO = os.environ.get("TCI_EMU_VFO", "14085000").encode()
OFFS = os.environ.get("TCI_EMU_OFFS")                 # e.g. 1500: the DIGL / DIGU offset
VER = os.environ.get("TCI_EMU_VER", "1.9").encode()
send(1, b"protocol:ExpertSDR3," + VER + b";device:SunSDR2PRO;trx_count:2;vfo:0,0," + VFO + b";modulation:0," + MOD + b";ready;")
state = {"audio": False, "tx": False, "stop": False}
# TCI_EMU_BUF=n: play TX audio n blocks late, as an SDR does; what is left
# when TRX goes off stays and plays at the next TRX on ("air" log lines)
BUF = int(os.environ.get("TCI_EMU_BUF", "0"))
LAT = float(os.environ.get("TCI_EMU_LAT", "0")) / 1000   # trx answers come that many ms late
def answer(b):
    if LAT: threading.Timer(LAT, send, (1, b)).start()
    else: send(1, b)
KICK = os.environ.get("TCI_EMU_KICK")   # a file: when it appears, PTT is dropped at the radio
fifo = []; air = {"on": 0.0, "run": False, "loud": None}
def play():
    if not air["run"] and len(fifo) < BUF: return
    air["run"] = True
    b = fifo.pop(0) if fifo else [0.0]
    loud = max(abs(v) for v in b) > 0.01
    if loud != air["loud"]:
        air["loud"] = loud; lg(f"air {'TONE' if loud else 'silence'} {time.time()-air['on']:.2f} s after TRX on, {len(fifo)} blocks held")
tx = []
def streamer():
    pos = 0; nxt = time.time()
    while not state["stop"]:
        nxt += 1024 / 12000.0
        time.sleep(max(0, nxt - time.time()))
        if KICK and os.path.exists(KICK):       # the operator (or the logger over CAT) drops PTT
            os.unlink(KICK); lg("kick")
            if state["tx"]: state["tx"] = False; answer(b"trx:0,false;")
        if state["tx"]:
            send(2, hdr(12000, 2048, 3))                     # TxChrono
            if BUF: play()
        elif state["audio"]:
            blk = rx[pos:pos + 1024]; pos = (pos + 1024) % (len(rx) - 1024)
            if FMT == 0: data = array.array("h", [int(v * 32767) for x in blk for v in (x, x)]).tobytes()
            else: data = array.array("f", [v for x in blk for v in (x, x)]).tobytes()
            send(2, hdr(12000, 2048, 1, FMT) + data)
threading.Thread(target=streamer, daemon=True).start()
def recv_n(n):
    b = b""
    while len(b) < n:
        k = c.recv(n - len(b))
        if not k: raise EOFError
        b += k
    return b
c.settimeout(None)
try:
    while time.time() - t0 < secs:
        h = recv_n(2); op = h[0] & 15; n = h[1] & 127
        if n == 126: n = struct.unpack(">H", recv_n(2))[0]
        elif n == 127: n = struct.unpack(">Q", recv_n(8))[0]
        mask = recv_n(4) if h[1] & 128 else b"\0\0\0\0"
        d = bytes(b ^ mask[i & 3] for i, b in enumerate(recv_n(n)))
        if op == 1:
            for cmd in d.decode().split(";"):
                if not cmd: continue
                lg(f"cmd {cmd}")
                lc = cmd.lower()
                if lc.startswith("audio_start"): state["audio"] = True
                elif OFFS and lc in ("digl_offset", "digu_offset"): answer((lc + ":" + OFFS + ";").encode())
                elif lc.startswith("trx:0,true"):
                    air.update(on=time.time(), run=False, loud=None); lg(f"held from before: {len(fifo)}, loud {sum(max(map(abs, b)) > 0.01 for b in fifo)}")
                    state["tx"] = True; answer( b"trx:0,true;")
                elif lc.startswith("trx:0,false"):
                    state["tx"] = False; answer( b"trx:0,false;")
        elif op == 2:
            f = struct.unpack("<16I", d[:64])
            if f[6] == 2:
                vals = array.array("f"); vals.frombytes(d[64:64 + 4 * f[5]])
                tx.extend(vals[::2])
                if BUF: fifo.append(vals[::2])
        elif op == 8: break
except (EOFError, ConnectionError, OSError) as e:
    lg(f"closed {e}")
state["stop"] = True
o = wave.open(wav_out, "wb"); o.setnchannels(1); o.setsampwidth(2); o.setframerate(12000)
o.writeframes(array.array("h", [max(-32767, min(32767, int(v * 32767))) for v in tx]).tobytes()); o.close()
peak = max((abs(v) for v in tx), default=0)
lg(f"tx samples {len(tx)} ({len(tx)/12000:.2f} s), peak {peak:.3f}")
