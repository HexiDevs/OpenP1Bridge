#!/usr/bin/env python3
"""Flash the CH32V203 rainbow app over USB-C.

The app is asked to reboot into the resident USB bootloader (no BOOT0
jumper needed).  If the board is already in the bootloader, it is used
directly.
"""
import argparse
import sys
import time

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    sys.exit("pyserial is required: python3 -m pip install -r tools/requirements.txt")

VID = 0x1209
PID_APP = 0x2030
PID_BOOT = 0x2031
PAGE_DEFAULT = 256
APP_MAX_DEFAULT = 0xC000


def find_port(pid: int):
    for port in list_ports.comports():
        if port.vid == VID and port.pid == pid:
            return port.device
    return None


def open_port(device: str):
    return serial.Serial(device, 115200, timeout=0.1, write_timeout=2.0)


def read_line(ser, timeout: float):
    end = time.time() + timeout
    buf = bytearray()

    while time.time() < end:
        byte = ser.read(1)
        if byte:
            if byte == b"\n":
                return buf.decode("ascii", "replace").strip()
            if byte != b"\r":
                buf += byte
        else:
            time.sleep(0.01)

    return None


def cmd(ser, text: str, timeout: float = 3.0):
    ser.reset_input_buffer()
    ser.write(text.encode("ascii") + b"\n")
    ser.flush()
    return read_line(ser, timeout)


def enter_bootloader():
    device = find_port(PID_BOOT)
    if device:
        print(f"Bootloader already running on {device}")
        return device

    print("Looking for the board (app or bootloader)...")
    deadline = time.time() + 8.0
    asked = set()

    while time.time() < deadline:
        device = find_port(PID_BOOT)
        if device:
            print(f"Bootloader running on {device}")
            return device

        device = find_port(PID_APP)
        if device and device not in asked:
            asked.add(device)
            print(f"App running on {device}; asking it to reboot into the bootloader...")
            try:
                with open_port(device) as ser:
                    ser.write(b"BOOT\n")
                    ser.flush()
                    time.sleep(0.2)
            except Exception as exc:  # the port disappears when the app resets
                print(f"  (BOOT request: {exc})")

        time.sleep(0.2)

    raise SystemExit(
        "No bootloader found. Press RESET or replug USB-C, then run this again."
    )


def flash(device: str, data: bytes) -> None:
    ser = open_port(device)

    info = cmd(ser, "I", 3.0)
    if not info or not info.startswith("BOOT1"):
        ser.close()
        raise SystemExit(f"Unexpected bootloader reply: {info!r}")

    parts = info.split()
    app_max = int(parts[1]) if len(parts) >= 2 else APP_MAX_DEFAULT
    page_size = int(parts[2]) if len(parts) >= 3 else PAGE_DEFAULT

    if len(data) > app_max:
        ser.close()
        raise SystemExit(f"Firmware is {len(data)} bytes, device max is {app_max}")

    padded = data + b"\xff" * ((page_size - len(data) % page_size) % page_size)
    pages = len(padded) // page_size

    print(f"Flashing {len(data)} bytes ({pages} pages of {page_size}) to {device}")

    reply = None
    for attempt in range(2):
        reply = cmd(ser, "E", 30.0)
        if reply == "OK":
            break
        print(f"\n  erase attempt {attempt + 1} failed: {reply!r}")

    if reply != "OK":
        ser.close()
        raise SystemExit(f"Erase failed: {reply!r}")

    for page in range(pages):
        chunk = padded[page * page_size:(page + 1) * page_size]
        line = f"W {page} {chunk.hex()}"

        ok = False
        for attempt in range(3):
            reply = cmd(ser, line, 5.0)
            if reply == "OK":
                ok = True
                break
            print(f"\n  page {page} attempt {attempt + 1} failed: {reply!r}")

        if not ok:
            ser.close()
            raise SystemExit(f"Write failed at page {page}")

        if (page + 1) % 8 == 0 or page + 1 == pages:
            print(f"\r  {page + 1}/{pages} pages", end="", flush=True)

    print()

    reply = cmd(ser, f"D {len(data)}", 5.0)
    ser.close()

    if reply != "OK":
        raise SystemExit(f"Finalize failed: {reply!r}")

    print("Done. The board should reboot into the app.")


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Flash the CH32V203 rainbow app over USB-C."
    )
    parser.add_argument("firmware", help="app .bin file")
    parser.add_argument(
        "--port",
        help="bootloader serial port (skips auto-detection)",
    )
    args = parser.parse_args()

    try:
        data = open(args.firmware, "rb").read()
    except OSError as exc:
        raise SystemExit(f"cannot read {args.firmware}: {exc}")

    attempts = 1 if args.port else 2
    last_error = None
    for attempt in range(attempts):
        device = args.port or enter_bootloader()
        try:
            flash(device, data)
            return 0
        except (SystemExit, OSError) as exc:
            last_error = exc
            if attempt + 1 < attempts:
                print(f"Flash attempt failed ({exc}); retrying...")

    raise SystemExit(str(last_error))


if __name__ == "__main__":
    raise SystemExit(main())
