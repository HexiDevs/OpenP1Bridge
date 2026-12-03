import json
import os
import re
import socket
import struct
import sys


def resolve_offset(arg):
    """Resolve a CLI argument to a hex flash offset.

    Accepts a literal offset ("0x290000" or "2695168") or a partition label
    ("storage"), in which case the offset is read from the built partition
    table so it stays correct across flash sizes and partition layouts.
    """
    if re.fullmatch(r"0x[0-9a-fA-F]+", arg) or arg.isdigit():
        return arg

    path = os.path.join("build", "partition_table", "partition-table.bin")
    if not os.path.exists(path):
        sys.exit(
            f"cannot resolve partition '{arg}': {path} not found "
            "(run 'idf.py build' first)"
        )

    data = open(path, "rb").read()
    for i in range(0, len(data), 32):
        entry = data[i : i + 32]
        if entry[0:2] != b"\xaa\x50":
            continue
        label = entry[12:28].split(b"\x00", 1)[0].decode(errors="ignore")
        if label == arg:
            offset = struct.unpack("<I", entry[4:8])[0]
            return f"0x{offset:x}"

    sys.exit(f"partition '{arg}' not found in {path}")


if len(sys.argv) >= 3 and sys.argv[1] == "--print-offset":
    print(resolve_offset(sys.argv[2]))
    sys.exit(0)

# Optional trailing --no-reset: skip the target reset after this write so a
# multi-part flash (e.g. app + otadata) only resets once, at the end.
args = [a for a in sys.argv[1:] if a != "--no-reset"]
no_reset = "--no-reset" in sys.argv[1:]

offset = resolve_offset(args[0]) if len(args) > 0 else "0x10000"

with open("build/project_description.json") as f:
    app_name = json.load(f)["project_name"]

bin_path = args[1] if len(args) > 1 else f"build/{app_name}.bin"
data = open(bin_path, "rb").read()
total = len(data)

print(f"Uploading {bin_path} ({total / 1024:.1f} KB) to {offset}...", flush=True)

with socket.create_connection(("127.0.0.1", 4445), timeout=30) as s:
    reset_flag = "noreset" if no_reset else "reset"
    header = f"{offset} {total} {reset_flag}".ljust(32).encode()
    s.sendall(header)

    sent = 0
    chunk_size = 32768
    while sent < total:
        chunk = data[sent : sent + chunk_size]
        s.sendall(chunk)
        sent += len(chunk)
        pct = int(sent * 100 / total)
        print(f"\rTransfer: {sent}/{total} bytes ({pct}%)", end="", flush=True)

    print("\nWaiting for OpenOCD flash & verify...\n", flush=True)

    while True:
        resp = s.recv(4096)
        if not resp:
            break
        sys.stdout.write(resp.decode(errors="ignore"))
        sys.stdout.flush()
