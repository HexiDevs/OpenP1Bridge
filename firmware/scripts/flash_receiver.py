import os
import socket
import tempfile

srv = socket.socket()
srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
srv.bind(("127.0.0.1", 4445))
srv.listen(1)
print("Ready for remote ESP32-S3 flash on 127.0.0.1:4445...", flush=True)

while True:
    conn, _ = srv.accept()
    try:
        header = conn.recv(32).decode().strip()  # e.g. "0x10000 186464 reset"
        parts = header.split()
        if len(parts) < 2:
            # Reachability probes (or malformed clients) connect and disconnect
            # without sending a valid header. Ignore them and keep serving.
            print(f"Ignoring probe/malformed connection: {header!r}", flush=True)
            continue
        offset, size_str = parts[0], parts[1]
        # Optional third field: "noreset" skips the target reset after this
        # write, so a multi-part flash only resets once at the end.
        do_reset = not (len(parts) >= 3 and parts[2] == "noreset")
        expected_size = int(size_str)

        path = os.path.join(tempfile.gettempdir(), "remote_esp.bin").replace("\\", "/")
        received = 0
        with open(path, "wb") as f:
            while received < expected_size:
                chunk = conn.recv(min(65536, expected_size - received))
                if not chunk:
                    break
                f.write(chunk)
                received += len(chunk)

        with socket.create_connection(("127.0.0.1", 4444)) as ocd:
            ocd.settimeout(0.5)
            try:
                ocd.recv(1024)
            except socket.timeout:
                pass

            flags = "verify reset" if do_reset else "verify"
            ocd.sendall(f"program_esp {path} {offset} {flags}\n".encode())
            ocd.settimeout(20.0)
            out = b""
            while True:
                try:
                    chunk = ocd.recv(4096)
                except socket.timeout:
                    break
                if not chunk:
                    break
                out += chunk
                clean = bytes(b for b in chunk if b < 128)
                conn.sendall(clean)
                print(clean.decode(errors="ignore"), end="", flush=True)
                if (
                    b"** Resetting Target **" in out
                    or b"** Verified OK **" in out
                    or b"** Programming Finished **" in out
                    or b"Error:" in out
                    or b"failed" in out.lower()
                ):
                    break
    finally:
        conn.close()
