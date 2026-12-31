#!/usr/bin/env python3
"""n1mm_emu.py — sends N1MM Logger+'s RadioInfo packets (field names after
its documentation). usage: n1mm_emu.py HOST:PORT "t radio kHz" ["t radio kHz" …]
Each radio's last frequency is repeated every 10 s. GPL-3.0-or-later."""
import socket, sys, time
h, p = sys.argv[1].split(":")
ev = sorted((float(a), int(b), float(c)) for a, b, c in (x.split() for x in sys.argv[2:]))
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
def send(nr, khz):
    f = round(khz * 100)
    s.sendto(f"""<?xml version="1.0" encoding="utf-8"?>
<RadioInfo>
  <app>N1MM</app>
  <StationName>SHACK</StationName>
  <RadioNr>{nr}</RadioNr>
  <Freq>{f}</Freq>
  <TXFreq>{f}</TXFreq>
  <Mode>RTTY</Mode>
  <mycall>N0CALL</mycall>
  <OpCall>N0CALL</OpCall>
  <IsRunning>False</IsRunning>
  <FocusRadioNr>1</FocusRadioNr>
  <IsStereo>False</IsStereo>
  <IsSplit>False</IsSplit>
  <ActiveRadioNr>1</ActiveRadioNr>
  <IsTransmitting>False</IsTransmitting>
  <IsConnected>True</IsConnected>
</RadioInfo>""".encode(), (h, int(p)))
t0 = time.time(); last = {}
while True:
    now = time.time()
    while ev and now - t0 >= ev[0][0]:
        _, nr, k = ev.pop(0); send(nr, k); last[nr] = (now, k)
    for nr, (t, k) in list(last.items()):
        if now - t >= 10: send(nr, k); last[nr] = (now, k)
    time.sleep(0.02)
