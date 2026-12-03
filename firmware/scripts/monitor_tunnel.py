import socket
import sys

# Stream serial output from the shared-rig tunnel to stdout until the
# connection closes or the user presses Ctrl+C.
host = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
port = int(sys.argv[2]) if len(sys.argv) > 2 else 5555

s = socket.create_connection((host, port))
try:
    while True:
        data = s.recv(1024)
        if not data:
            break
        sys.stdout.buffer.write(data)
        sys.stdout.buffer.flush()
except (KeyboardInterrupt, OSError):
    pass
finally:
    s.close()
