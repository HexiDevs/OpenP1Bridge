import json
import os
import socket
import sys

offset = sys.argv[1] if len(sys.argv) > 1 else "0x10000"

with open("build/project_description.json") as f:
    app_name = json.load(f)["project_name"]

bin_path = sys.argv[2] if len(sys.argv) > 2 else f"build/{app_name}.bin"
data = open(bin_path, "rb").read()
total = len(data)

print(f"Uploading {bin_path} ({total / 1024:.1f} KB) to {offset}...", flush=True)

with socket.create_connection(("127.0.0.1", 4445), timeout=30) as s:
    header = f"{offset} {total}".ljust(32).encode()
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
