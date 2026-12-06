#!/usr/bin/env python3
"""Patch ch32fun's generated linker script for the bootloader/app split."""
import re
import sys


def main() -> int:
    if len(sys.argv) != 4:
        print("usage: patch_ld.py <boot|app> <in.ld> <out.ld>", file=sys.stderr)
        return 2

    mode, src, dst = sys.argv[1:4]
    text = open(src, encoding="utf-8").read()

    match = re.search(
        r"FLASH \(rx\) : ORIGIN = 0x([0-9A-Fa-f]+), LENGTH = (\d+)K", text
    )
    if not match:
        print("could not find FLASH region in linker script", file=sys.stderr)
        return 1

    total = int(match.group(2)) * 1024

    if mode == "boot":
        origin = 0x00000000
        length = 0x3F00          # control page at 0x3F00..0x3FFF
    elif mode == "app":
        origin = 0x00004000
        length = total - origin
    else:
        print("mode must be boot or app", file=sys.stderr)
        return 2

    if length <= 0 or origin + length > total:
        print(f"bad layout: origin=0x{origin:X} length=0x{length:X} total=0x{total:X}",
              file=sys.stderr)
        return 1

    replacement = f"FLASH (rx) : ORIGIN = 0x{origin:08X}, LENGTH = {length}"
    text = text[: match.start()] + replacement + text[match.end():]
    open(dst, "w", encoding="utf-8").write(text)

    print(f"{mode}: FLASH origin=0x{origin:08X} length={length} "
          f"({length // 1024}K) of {total // 1024}K")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
