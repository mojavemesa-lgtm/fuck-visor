#!/usr/bin/env python3
"""txoff_esp.py stop|start|status -> sends the fpv-bars-tx console command over USB serial, prints the first status line.
Reuses run11_espctl.Esp. Own ESP32 test transmitter only (colour bars at 5584 MHz, 3 inches from the goggles)."""
import sys, os, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from run11_espctl import Esp
a = sys.argv[1]
e = Esp()
if a in ('stop', 'start'):
    e.cmd('bars ' + a, 8)
    time.sleep(0.3)
st = e.cmd('bars status', 5).split('\n')
e.close()
print(next((l.strip() for l in st if l.startswith(('ON AIR', 'off', 'OFF', 'idle'))), 'NOSTATUS ' + ' '.join(st[:2])))
