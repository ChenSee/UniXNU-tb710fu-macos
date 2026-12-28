#!/usr/bin/env python3
"""Build the TB710FU akd Apple Account compatibility dylib for arm64e macOS.

The dylib is loaded only into akd by the kernel compatibility rule and gives its
GrandSlam requests the client app identity headers Apple began requiring on
2026-12-25 (error -20970). The ad-hoc signature CDHash is printed so the boot
trust cache can admit the module.

usage: build-tb710fu-auth-compat.py OUT_DIR
"""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys


def main() -> int:
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    out = Path(sys.argv[1]).resolve()
    out.mkdir(parents=True, exist_ok=True)
    root = Path(__file__).resolve().parent.parent
    source = root / 'package/Tb710fuAuthCompat.m'
    dylib = out / 'libTb710fuAuthCompat.dylib'
    command = [
        'xcrun', '--sdk', 'macosx', 'clang',
        '-target', 'arm64e-apple-macos15.0',
        '-dynamiclib', '-Os', '-fobjc-arc',
        '-Wall', '-Wextra', '-Werror',
        '-framework', 'Foundation',
        '-o', str(dylib), str(source),
    ]
    print(' '.join(command), flush=True)
    subprocess.run(command, check=True)
    subprocess.run(['codesign', '--force', '--sign', '-', '--timestamp=none', str(dylib)], check=True)
    check = subprocess.run(['codesign', '--verify', '--verbose=4', str(dylib)],
                           check=True, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT).stdout
    info = subprocess.run(['codesign', '-dvvv', str(dylib)],
                          check=True, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT).stdout
    match = re.search(r'(?:^|\s)CDHash=([0-9a-fA-F]{40})\b', info)
    if not match:
        raise SystemExit('codesign output has no 20-byte CDHash:\n' + info)
    cdhash = match.group(1).lower()
    digest = hashlib.sha256(dylib.read_bytes()).hexdigest()
    report = {
        'dylib': str(dylib),
        'sha256': digest,
        'cdhash': cdhash,
        'target': 'arm64e-apple-macos15.0',
        'codesign': info,
    }
    (out / 'report.json').write_text(json.dumps(report, indent=2) + '\n')
    print(f'dylib={dylib} bytes={dylib.stat().st_size} sha256={digest} cdhash={cdhash}')
    print(check)
    return 0


if __name__ == '__main__':
    sys.exit(main())
