#!/usr/bin/env python3
"""Build factory.bin: bootloader + metadata page + app, for the first BOOT0 flash."""
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

BOOT_BIN = os.path.join(ROOT, "bootloader", "bootloader.bin")
APP_BIN = os.path.join(ROOT, "app", "app.bin")
OUT_BIN = os.path.join(ROOT, "factory.bin")
OUT_HEX = os.path.join(ROOT, "factory.hex")

BOOT_MAX = 0x3F00
APP_MAX = int(os.environ.get("APP_MAX", "0xC000"), 0)
META_MAGIC = 0x41505031  # "APP1"

# WCHISPTool converts HEX to BIN itself and expects a 0-based image.
# Keep the HEX 0-based; factory.bin is still the raw flash image.
HEX_BASE = 0x00000000


def hex_record(addr: int, rtype: int, data: bytes) -> str:
    checksum = (-(len(data) + (addr >> 8) + (addr & 0xFF) + rtype + sum(data))) & 0xFF
    return f":{len(data):02X}{addr & 0xFFFF:04X}{rtype:02X}{data.hex().upper()}{checksum:02X}"


def intel_hex(data: bytes, base: int) -> str:
    lines = []
    upper = None

    for offset in range(0, len(data), 16):
        chunk = data[offset:offset + 16]
        absolute = base + offset
        new_upper = (absolute >> 16) & 0xFFFF
        if new_upper != upper:
            # Omit the extended-address record for a 0-based image; some
            # WCH tools fail to parse type-04 records.
            if new_upper != 0:
                lines.append(hex_record(0, 0x04, bytes([new_upper >> 8, new_upper & 0xFF])))
            upper = new_upper
        lines.append(hex_record(absolute, 0x00, chunk))

    lines.append(":00000001FF")
    return "\n".join(lines) + "\n"


def main() -> int:
    for path in (BOOT_BIN, APP_BIN):
        if not os.path.exists(path):
            print(f"missing {path}; run 'make' first", file=sys.stderr)
            return 1

    boot = open(BOOT_BIN, "rb").read()
    app = open(APP_BIN, "rb").read()

    if len(boot) > BOOT_MAX:
        print(f"bootloader is {len(boot)} bytes, max {BOOT_MAX}", file=sys.stderr)
        return 1
    if len(app) > APP_MAX:
        print(f"app is {len(app)} bytes, max {APP_MAX}", file=sys.stderr)
        return 1

    meta = struct.pack("<IIII", META_MAGIC, len(app), 0, 0).ljust(256, b"\xff")
    image = boot.ljust(BOOT_MAX, b"\xff") + meta + app

    open(OUT_BIN, "wb").write(image)
    open(OUT_HEX, "w", encoding="ascii", newline="\n").write(
        intel_hex(image, HEX_BASE)
    )
    print(
        f"factory.bin: bootloader {len(boot)} B, app {len(app)} B, "
        f"total {len(image)} B"
    )
    print(f"factory.hex: {len(image)} B, 0-based (WCHISPTool-friendly)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
