"""
preview.py - lehky webovy nahled (spektrum + vodopad) pro rtty_rec.py.
Bezi uvnitr nahravace ve vlastnim vlakne, takze nahled jde i behem nahravani.
Otevri v prohlizeci http://127.0.0.1:8073/ (port lze zmenit v config.toml).
Zadne dalsi zavislosti, jen standardni knihovna + numpy.
"""
from __future__ import annotations

import json
import logging
import threading
from collections import deque
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

import numpy as np

log = logging.getLogger("rtty_rec")
NFFT = 2048


class SpectrumSource:
    """Drzi posledni davky IQ (vsech prijimacu) a na pozadani spocita spektrum."""

    def __init__(self, rec):
        self.rec = rec
        self.buf: deque = deque(maxlen=12)

    def push(self, iq: np.ndarray) -> None:      # iq: (nrx, pkt, smp, 2, 3) uint8, LE
        self.buf.append(iq)

    def spectrum(self, k: int) -> dict:
        r = self.rec.rxs[k]
        frames = list(self.buf)
        out = {"name": r.name, "center_hz": r.center_hz, "rate": self.rec.rate,
               "recording": k in self.rec.files, "preview_only": not self.rec.record, "overload": self.rec.overload,
               "lost": self.rec.lost, "nfft": NFFT, "db": []}
        if not frames:
            return out
        raw = np.concatenate([f[k].reshape(-1, 3) for f in frames]).astype(np.int32)
        v = raw[:, 0] | (raw[:, 1] << 8) | (raw[:, 2] << 16)
        v = np.where(v >= 1 << 23, v - (1 << 24), v).astype(np.float32) / (1 << 23)
        x = v[0::2] + 1j * v[1::2]
        nseg = len(x) // NFFT
        if nseg == 0:
            return out
        x = x[-nseg * NFFT:].reshape(nseg, NFFT)
        w = np.hanning(NFFT).astype(np.float32)
        p = np.mean(np.abs(np.fft.fft(x * w, axis=1)) ** 2, axis=0)
        p = np.fft.fftshift(p) / (w.sum() ** 2)
        out["db"] = np.round(10 * np.log10(p + 1e-20), 1).tolist()
        out["rms_dbfs"] = round(float(10 * np.log10(np.mean(np.abs(x) ** 2) + 1e-20)), 1)
        out["peak_dbfs"] = round(float(20 * np.log10(np.max(np.abs(x)) + 1e-12)), 1)
        return out


PAGE = r"""<!DOCTYPE html>
<html lang="cs"><head><meta charset="utf-8"><title>RTTY nahled</title>
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
body{margin:0;background:#111;color:#ddd;font:14px system-ui,sans-serif}
header{display:flex;gap:16px;align-items:center;padding:8px 12px;flex-wrap:wrap}
select,input{background:#222;color:#ddd;border:1px solid #444;padding:3px}
.st{color:#9c9}.warn{color:#f77}
canvas{display:block;width:100%;background:#000}
#info{font-variant-numeric:tabular-nums}
</style></head><body>
<header>
 <label>Pásmo <select id="rx"></select></label>
 <label>Rozsah dB <input id="lo" type="number" value="-140" style="width:60px"> až
  <input id="hi" type="number" value="-60" style="width:60px"></label>
 <label><input id="auto" type="checkbox" checked> auto</label>
 <span id="info"></span><span id="cur"></span>
</header>
<canvas id="sp" height="220"></canvas>
<canvas id="wf" height="400"></canvas>
<script>
const sp=document.getElementById('sp'),wf=document.getElementById('wf');
const spc=sp.getContext('2d'),wfc=wf.getContext('2d');
let last=null,aLo=null,aHi=null;
function size(){for(const c of [sp,wf]){c.width=c.clientWidth;}}
window.onresize=size;size();
fetch('api/rx').then(r=>r.json()).then(l=>{const s=document.getElementById('rx');
 l.forEach((r,i)=>{const o=document.createElement('option');o.value=i;
 o.textContent=r.name+' ('+(r.center_hz/1e3)+' kHz)';s.appendChild(o);});
 s.onchange=()=>wfc.clearRect(0,0,wf.width,wf.height);tick();});
function col(t){t=Math.max(0,Math.min(1,t));
 const r=Math.round(255*Math.min(1,Math.max(0,1.5*t-0.5))),
 g=Math.round(255*Math.min(1,Math.max(0,t<0.5?2*t:2-2*t+0.4))),
 b=Math.round(255*Math.min(1,Math.max(0,t<0.3?0.3+2*t:1.2-1.5*t)));return [r,g,b];}
function draw(d){
 const n=d.db.length;if(!n)return;
 const W=sp.width,H=sp.height;
 const lo=document.getElementById('lo'),hi=document.getElementById('hi');
 if(document.getElementById('auto').checked){
  const s=[...d.db].sort((a,b)=>a-b);const fl=s[Math.floor(n*0.2)];
  const tl=fl-10,th=Math.max(s[n-1],fl+30)+5;
  aLo=aLo===null?tl:aLo*0.9+tl*0.1;aHi=aHi===null?th:aHi*0.9+th*0.1;
  lo.value=Math.round(aLo);hi.value=Math.round(aHi);}
 const L=+lo.value,Hd=+hi.value;
 spc.fillStyle='#111';spc.fillRect(0,0,W,H);
 spc.strokeStyle='#333';spc.fillStyle='#888';spc.font='11px sans-serif';
 const f0=d.center_hz-d.rate/2,step=5000;
 for(let f=Math.ceil(f0/step)*step;f<f0+d.rate;f+=step){const x=(f-f0)/d.rate*W;
  spc.beginPath();spc.moveTo(x,0);spc.lineTo(x,H);spc.stroke();spc.fillText((f/1e3).toFixed(0),x+2,H-3);}
 for(let db=Math.ceil(L/10)*10;db<Hd;db+=10){const y=H-(db-L)/(Hd-L)*H;
  spc.beginPath();spc.moveTo(0,y);spc.lineTo(W,y);spc.stroke();spc.fillText(db+' dB',2,y-2);}
 spc.strokeStyle='#6cf';spc.beginPath();
 for(let x=0;x<W;x++){const i0=Math.floor(x*n/W),i1=Math.max(i0+1,Math.floor((x+1)*n/W));
  let m=-999;for(let i=i0;i<i1;i++)m=Math.max(m,d.db[i]);
  const y=H-(m-L)/(Hd-L)*H;x?spc.lineTo(x,y):spc.moveTo(x,y);}
 spc.stroke();
 wfc.drawImage(wf,0,0,wf.width,wf.height-1,0,1,wf.width,wf.height-1);
 const row=wfc.createImageData(wf.width,1);
 for(let x=0;x<wf.width;x++){const i0=Math.floor(x*n/wf.width),i1=Math.max(i0+1,Math.floor((x+1)*n/wf.width));
  let m=-999;for(let i=i0;i<i1;i++)m=Math.max(m,d.db[i]);
  const c=col((m-L)/(Hd-L));row.data.set([c[0],c[1],c[2],255],x*4);}
 wfc.putImageData(row,0,0);
 document.getElementById('info').innerHTML=
  '<span class="st">'+(d.preview_only?'jen náhled':d.recording?'● nahrává':'○ mimo rozvrh, nenahrává')+'</span>'+
  ' &nbsp; úroveň '+d.rms_dbfs+' dBFS rms, špička '+d.peak_dbfs+' dBFS'+
  ' &nbsp; <span class="'+(d.overload?'warn':'')+'">ADC overload: '+d.overload+'</span>'+
  ' &nbsp; ztracené pakety: '+d.lost;}
sp.onmousemove=e=>{if(!last)return;const f=last.center_hz-last.rate/2+e.offsetX/sp.clientWidth*last.rate;
 document.getElementById('cur').textContent=(f/1e3).toFixed(2)+' kHz';};
async function tick(){
 try{const k=document.getElementById('rx').value;
  const d=await (await fetch('api/spec?rx='+k)).json();last=d;draw(d);}
 catch(e){document.getElementById('info').innerHTML='<span class="warn">nahrávač neběží</span>';}
 setTimeout(tick,250);}
</script></body></html>"""


def start_preview(src: SpectrumSource, host: str, port: int) -> ThreadingHTTPServer | None:
    rec = src.rec

    class H(BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def _send(self, body: bytes, ctype: str):
            self.send_response(200)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            u = urlparse(self.path)
            try:
                if u.path == "/":
                    self._send(PAGE.encode(), "text/html; charset=utf-8")
                elif u.path == "/api/rx":
                    self._send(json.dumps([{"name": r.name, "center_hz": r.center_hz}
                                           for r in rec.rxs]).encode(), "application/json")
                elif u.path == "/api/spec":
                    k = int(parse_qs(u.query).get("rx", ["0"])[0])
                    if not 0 <= k < len(rec.rxs):
                        k = 0
                    self._send(json.dumps(src.spectrum(k)).encode(), "application/json")
                else:
                    self.send_error(404)
            except (BrokenPipeError, ConnectionResetError):
                pass

    try:
        srv = ThreadingHTTPServer((host, port), H)
    except OSError as e:
        log.error("Nahled nejde spustit na %s:%d (%s)", host, port, e)
        return None
    srv.daemon_threads = True
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    shown = "127.0.0.1" if host in ("", "0.0.0.0") else host
    log.info("Nahled pasma: http://%s:%d/", shown, port)
    return srv
