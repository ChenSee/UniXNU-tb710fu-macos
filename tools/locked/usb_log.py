#!/usr/bin/env python3
"""Save the tablet's live kernel log from its USB serial port (needs tb710fu-cdc=1 and pyserial).

usage: usb_log.py OUTFILE [SECONDS]     with macOS running and the tablet connected by USB
The first connection replays the kernel's message buffer; new lines follow. It waits for the port and
connects again when the port disappears.
"""
import sys, time
import serial
from serial.tools import list_ports

out, seconds = sys.argv[1], float(sys.argv[2]) if len(sys.argv) > 2 else 30
end, total = time.time() + seconds, 0
with open(out, 'ab', buffering=0) as f:
    while time.time() < end:
        name = next((p.device for p in list_ports.comports() if (p.vid, p.pid) == (0x1209, 0x0001)), None)
        if not name:
            time.sleep(0.5)
            continue
        try:
            with serial.Serial(name, 115200, timeout=0.2) as port:
                port.dtr = port.rts = True
                print(time.strftime('%T'), name, 'connected', flush=True)
                while time.time() < end:
                    data = port.read(max(1, min(65536, port.in_waiting)))
                    f.write(data)
                    total += len(data)
        except (serial.SerialException, OSError) as error:
            print(time.strftime('%T'), 'port lost:', error, flush=True)
            time.sleep(0.5)
print(total, 'bytes')
sys.exit(0 if total else 1)
