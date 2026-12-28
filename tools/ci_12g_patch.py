#!/usr/bin/env python3
"""12 GiB SKU patch for the TB710FU macOS 27 payload (docs/MEMORY_MAP_12GB.md).

adt FILE  : rewrite /chosen dram-base, dram-size and darwinboot-memory-size in place
            (same 8-byte property sizes, so the ADT blob length does not change):
              dram-base                0x80000000
              dram-size                0xA6F600000
              darwinboot-memory-size   0x26F600000
toml FILE : prepend `outside-bs=0 outside-splash-tail=0` to every `args = "..."` line and
            drop `-noprogress` and `kern.maxvnodes=98304` (the 12 GiB kernel picks 98304
            vnodes at runtime), keeping the line within the 1020-byte DarwinBoot budget.

The framework pinned by the fork rejects owned_memory_size above 8 GiB, so the 12 GiB
window is applied after `unixnu build payload` and before ci_payload.py repacks the FAT.
"""
import argparse
import struct
import sys

ADT_FIELDS = {
    "dram-base": 0x80000000,
    "dram-size": 0xA6F600000,
    "darwinboot-memory-size": 0x26F600000,
}
ARGS_PREPEND = ["outside-bs=0", "outside-splash-tail=0"]
ARGS_DROP = {"-noprogress", "kern.maxvnodes=98304"}
LIMIT = 1020


def patch_adt(path):
    blob = bytearray(open(path, "rb").read())
    cur = [0]

    def node():
        start = cur[0]
        prop_count, child_count = struct.unpack_from("<II", blob, cur[0])
        cur[0] += 8
        props = {}
        for _ in range(prop_count):
            key = blob[cur[0]:cur[0] + 32].split(b"\0", 1)[0].decode("latin-1")
            cur[0] += 32
            (size,) = struct.unpack_from("<I", blob, cur[0])
            cur[0] += 4
            props[key] = (cur[0], size)
            cur[0] += size + (-size % 4)
        children = [node() for _ in range(child_count)]
        return {"start": start, "props": props, "children": children}

    root = node()
    if cur[0] != len(blob):
        raise SystemExit(f"ADT trailing bytes: parsed {cur[0]} of {len(blob)}")

    def name_of(n):
        off, size = n["props"].get("name", (None, 0))
        return blob[off:off + size].rstrip(b"\0").decode("latin-1") if off is not None else "?"

    chosen = [c for c in root["children"] if name_of(c) == "chosen"]
    if len(chosen) != 1:
        raise SystemExit(f"expected exactly one /chosen node, found {len(chosen)}")
    cp = chosen[0]["props"]
    for key, value in ADT_FIELDS.items():
        if key not in cp:
            raise SystemExit(f"/chosen has no {key}")
        off, size = cp[key]
        if size != 8:
            raise SystemExit(f"/chosen/{key} is {size} bytes, expected 8")
        old = struct.unpack_from("<Q", blob, off)[0]
        struct.pack_into("<Q", blob, off, value)
        print(f"ADT /chosen/{key}: {old:#x} -> {value:#x}")
    for key, size in (("darwinboot-memory-excluded", 64 * 16), ("darwinboot-memory-outside", 64 * 16)):
        if key not in cp or cp[key][1] != size:
            raise SystemExit(f"/chosen/{key} missing or not {size} bytes")
        print(f"ADT /chosen/{key}: present ({size} bytes)")
    open(path, "wb").write(blob)
    print(f"ADT patched in place: {len(blob)} bytes")


def patch_toml(path):
    text = open(path, "r", encoding="utf-8").read()
    out, count = [], 0
    for line in text.splitlines(keepends=True):
        stripped = line.strip()
        if stripped.startswith('args = "'):
            head, _, rest = line.partition('args = "')
            value, _, tail = rest.partition('"')
            tokens = [t for t in value.split() if t not in ARGS_DROP]
            tokens = ARGS_PREPEND + [t for t in tokens if t not in ARGS_PREPEND]
            new = " ".join(tokens)
            if len(new.encode("utf-8")) > LIMIT:
                raise SystemExit(f"args line is {len(new)} bytes, limit {LIMIT}")
            if set(ARGS_PREPEND) - set(tokens):
                raise SystemExit("outside args missing after patch")
            line = head + 'args = "' + new + '"' + tail
            count += 1
            print(f"toml args: {len(value)} -> {len(new)} bytes")
        out.append(line)
    if not count:
        raise SystemExit("no args line in unixnu.toml")
    open(path, "w", encoding="utf-8", newline="").write("".join(out))
    print(f"toml patched: {count} args line(s)")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("mode", choices=("adt", "toml"))
    ap.add_argument("path")
    args = ap.parse_args()
    (patch_adt if args.mode == "adt" else patch_toml)(args.path)


if __name__ == "__main__":
    main()
