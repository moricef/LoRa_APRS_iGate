#!/usr/bin/env python3
"""Repack the TTGO configuration offline for the P2 table. No serial access."""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile


def repack(backup, output, mkspiffs):
    flash = backup.read_bytes()
    if len(flash) != 0x400000:
        raise ValueError("expected a full 4 MiB backup")
    # Refuse to treat any other layout as the original min_spiffs.
    expected = [(1, 2, 0x9000, 0x5000), (1, 0, 0xe000, 0x2000),
                (0, 16, 0x10000, 0x1e0000), (0, 17, 0x1f0000, 0x1e0000),
                (1, 0x82, 0x3d0000, 0x20000), (1, 3, 0x3f0000, 0x10000)]
    for i, entry in enumerate(expected):
        if struct.unpack_from("<HBBII", flash, 0x8000 + 32*i) != (0x50aa, *entry):
            raise ValueError("unexpected source partition table")

    def run(size, *args):
        return subprocess.check_output([mkspiffs, "-s", str(size), *args], text=True)

    def unpack(image, dest, size):
        files = {}
        for line in run(size, "-l", image).splitlines():
            length, name = line.split()
            # Only flat files used by this firmware. Reject pending rollback.
            if name not in ("/igate_conf.json", "/aprs_tlm_meta.json") or name in files:
                raise ValueError("unexpected SPIFFS file or pending configuration")
            files[name] = int(length)
        if "/igate_conf.json" not in files:
            raise ValueError("missing configuration")
        dest.mkdir()
        run(size, "-u", dest, image)
        data = {"/" + f.name: f.read_bytes() for f in dest.iterdir()}
        if {k: len(v) for k, v in data.items()} != files:
            raise ValueError("incomplete SPIFFS extraction")
        config = json.loads(data["/igate_conf.json"])
        if not config.get("callsign"):
            raise ValueError("missing station identity")
        return data

    with tempfile.TemporaryDirectory() as work:
        root = Path(work)
        old, new = root / "old.bin", root / "new.bin"
        old.write_bytes(flash[0x3d0000:0x3f0000])
        before = unpack(old, root / "source", 0x20000)
        run(0x10000, "-c", root / "source", new)
        if new.stat().st_size != 0x10000 or unpack(new, root / "check", 0x10000) != before:
            raise ValueError("configuration did not survive repacking")
        with output.open("xb") as target:
            output.chmod(0o600)
            target.write(new.read_bytes())
        print(f"Verified {len(before)} files, {sum(map(len, before.values()))} bytes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("backup", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--mkspiffs", type=Path, default=Path.home() /
                        ".platformio/packages/tool-mkspiffs/mkspiffs_espressif32_arduino")
    args = parser.parse_args()
    repack(args.backup, args.output, args.mkspiffs)
