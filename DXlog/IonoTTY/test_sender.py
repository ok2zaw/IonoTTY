# Test sender: simulates IonoTTY and sends text to a DXLog window.
# Usage: python test_sender.py [port]
#   52060 = Ext RTTY decoder (IonoTTY), 52062 = IonoTTY UDP A, 52063 = IonoTTY UDP B
import socket, sys, time
port = int(sys.argv[1]) if len(sys.argv) > 1 else 52060
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
addr = ("127.0.0.1", port)
for line in ["HELLO|IonoTTY test\n", "TXT|CQ TEST OK2ZAW OK2ZAW TEST\\n\n", "TXT|9A5K 599 15 15\\n\n", "CALL|DL1ABC\n"]:
    s.sendto(line.encode("utf-8"), addr)
    time.sleep(1)
