#!/usr/bin/env python3
"""Host-side self-test: run tools/flash.py against a simulated bootloader.

This does not touch hardware.  It verifies the flasher's command framing,
page padding, erase/write/finalize sequence, and the final flash contents
using a PTY pair and a tiny fake bootloader that speaks the same protocol.
"""
import os
import pty
import select
import subprocess
import sys
import threading
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
APP = os.path.join(ROOT, "app", "app.bin")
FLASH = os.path.join(ROOT, "tools", "flash.py")

PAGE = 256
APP_MAX = 0xC000


def main() -> int:
    if sys.platform != "linux":
        print("selftest: PTY simulation is Linux-only; skipping")
        return 0

    app_data = open(APP, "rb").read()
    padded = app_data + b"\xff" * ((PAGE - len(app_data) % PAGE) % PAGE)

    master, slave = pty.openpty()
    slave_name = os.ttyname(slave)

    state = {"flash": bytearray(APP_MAX), "meta": None, "erased": False, "done": False}

    def device():
        buf = bytearray()
        while True:
            ready, _, _ = select.select([master], [], [], 0.1)
            if not ready:
                if state["done"]:
                    return
                continue

            chunk = os.read(master, 4096)
            if not chunk:
                return

            buf += chunk
            while b"\n" in buf:
                line, _, rest = buf.partition(b"\n")
                buf = bytearray(rest)
                text = line.decode("ascii", "replace").strip()

                if text == "I":
                    os.write(master, b"BOOT1 %d %d\n" % (APP_MAX, PAGE))
                elif text == "E":
                    state["flash"] = bytearray(APP_MAX)
                    state["meta"] = None
                    state["erased"] = True
                    os.write(master, b"OK\n")
                elif text.startswith("W "):
                    parts = text.split()
                    page = int(parts[1])
                    data = bytes.fromhex(parts[2])
                    if len(data) != PAGE:
                        os.write(master, b"ERR\n")
                        continue
                    state["flash"][page * PAGE:(page + 1) * PAGE] = data
                    os.write(master, b"OK\n")
                elif text.startswith("D "):
                    state["meta"] = int(text.split()[1])
                    state["done"] = True
                    os.write(master, b"OK\n")
                else:
                    os.write(master, b"ERR\n")

    thread = threading.Thread(target=device, daemon=True)
    thread.start()

    proc = subprocess.run(
        [sys.executable, FLASH, "--port", slave_name, APP],
        capture_output=True,
        text=True,
        timeout=60,
    )
    print(proc.stdout, end="")
    if proc.stderr:
        print(proc.stderr, end="", file=sys.stderr)

    ok = proc.returncode == 0
    if not state["erased"]:
        print("selftest: erase was not issued")
        ok = False
    if state["meta"] != len(app_data):
        print(f"selftest: meta length {state['meta']} != {len(app_data)}")
        ok = False
    if bytes(state["flash"][:len(padded)]) != padded:
        print("selftest: flash contents differ")
        ok = False
    if any(state["flash"][len(padded):]):
        print("selftest: data beyond the image was modified")
        ok = False

    print("selftest:", "PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
