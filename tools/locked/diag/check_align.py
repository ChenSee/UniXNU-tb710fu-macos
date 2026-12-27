#!/usr/bin/env python3
"""Refuse a kernel whose page size needs more load alignment than the carrier's DarwinBoot gives.
usage: check_align.py KERNEL SYMS CARRIER
The page size is read from the kernel's own _arm_hardware_page_size constant. The carrier's alignment is the
"kernel_alignment_bytes" line of CARRIER.json (written by make_carrier.sh from the firmware build record, with the
carrier's SHA-256); a carrier without that file is one of the older 2 MiB builds.
"""
import hashlib, json, pathlib, pickle, struct, sys
kernel, syms, carrier = sys.argv[1:]
d = open(kernel, 'rb').read(); names = {v: k for k, v in pickle.load(open(syms, 'rb')).items()}
va, off, page = names['_arm_hardware_page_size'], 32, None
for _ in range(struct.unpack_from('<I', d, 16)[0]):
    cmd, size = struct.unpack_from('<II', d, off)
    if cmd == 0x19:
        base, _, f, fs = struct.unpack_from('<QQQQ', d, off + 24)
        if base <= va < base + fs: page = struct.unpack_from('<I', d, f + va - base)[0]
    off += size
need = {0x1000: 2 << 20, 0x4000: 32 << 20}.get(page)
if need is None: raise SystemExit(f'check_align: unexpected page size {page}')
have, side = 2 << 20, pathlib.Path(carrier + '.json')
if side.exists():
    j = json.loads(side.read_text())
    if j['sha256'] != hashlib.sha256(open(carrier, 'rb').read()).hexdigest():
        raise SystemExit(f'check_align: {side} describes another carrier')
    have = j['kernel_alignment_bytes']
text = f'{page >> 10} KiB pages need {need >> 20} MiB, carrier gives {have >> 20} MiB'
if have < need: raise SystemExit('ALIGN CHECK FAILED: ' + text + ' (this image would hang after hand-off)')
print('ALIGN CHECK PASS: ' + text)
