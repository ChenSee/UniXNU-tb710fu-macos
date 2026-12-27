#!/usr/bin/env bash
# Put the UEFI of an uefi-lzma.yml run into the proven boot carrier.  Writes nothing to the tablet.
# usage: make_carrier.sh FIRMWARE_DIR NAME      (FIRMWARE_DIR: the run's unpacked artifact)
# Output: $PRIV/tools/carrier-NAME/boot-carrier.img and .json; build with CARRIER=<that file>.
set -euo pipefail
. "$(dirname "$0")/env.sh"
FWDIR=$1 OUT=$PRIV/tools/carrier-$2; mkdir -p "$OUT"
$PY -I - "$CARRIER" "$FWDIR" "$OUT/boot-carrier.img" "$FORK/tools/repack_handoff_boot.py" <<'PY'
import hashlib, json, pathlib, subprocess, sys, zlib, struct
src, fw, out, tool = map(pathlib.Path, sys.argv[1:]); sha = lambda b: hashlib.sha256(b).hexdigest()
rep = json.loads((fw / 'firmware-result.json').read_text()); fd = (fw / 'SILICIUM_UEFI.fd').read_bytes()
assert sha(fd) == rep['sha256'], 'FD does not match its build record'
s = src.read_bytes(); n = struct.unpack_from('<I', s, 8)[0]
old = zlib.decompressobj(31).decompress(s[4096:4096 + n])[192:]
subprocess.run([sys.executable, '-I', str(tool), '--source', str(src), '--source-sha256', sha(s), '--source-fd-sha256', sha(old),
                '--fd', str(fw / 'SILICIUM_UEFI.fd'), '--fd-sha256', rep['sha256'], '--output', str(out)], check=True)
h = rep['handoff_stages']
pathlib.Path(str(out) + '.json').write_text(json.dumps({'sha256': sha(out.read_bytes()), 'fd_sha256': rep['sha256'],
    'kernel_alignment_bytes': h['kernel_alignment_bytes'], 'darwinboot_commit': h['darwinboot_commit'],
    'device_source_commit': rep['device_source_commit']}, indent=2) + '\n')
PY
echo "CARRIER READY: $OUT/boot-carrier.img"
