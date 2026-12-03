#!/usr/bin/env bash
# Monitor the OpenP1Bridge serial output, transparently choosing between:
#
#   1. the shared-rig serial tunnel (default 127.0.0.1:5555) — a teammate runs
#      the tunnel, and this streams it to your terminal
#   2. a board attached directly to this machine, monitored with idf.py monitor
#
# Usage: scripts/monitor.sh [auto|tunnel|local]   (default: auto)
#
# Environment:
#   PORT                serial port for local monitoring (default: auto-detect)
#   MONITOR_BAUD        baud rate for local monitoring (default: from sdkconfig)
#   MONITOR_TUNNEL_HOST tunnel host (default 127.0.0.1)
#   MONITOR_TUNNEL_PORT tunnel port (default 5555)
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."

mode="${1:-auto}"
host="${MONITOR_TUNNEL_HOST:-127.0.0.1}"
tunnel_port="${MONITOR_TUNNEL_PORT:-5555}"

tunnel_up() {
	python3 - "$host" "$tunnel_port" <<'PY'
import socket
import sys

s = socket.socket()
s.settimeout(0.5)
try:
    sys.exit(0 if s.connect_ex((sys.argv[1], int(sys.argv[2]))) == 0 else 1)
finally:
    s.close()
PY
}

use_tunnel=false
case "$mode" in
	tunnel) use_tunnel=true ;;
	local) use_tunnel=false ;;
	auto) if tunnel_up; then use_tunnel=true; fi ;;
	*)
		echo "invalid mode: $mode" >&2
		exit 2
		;;
esac

if $use_tunnel; then
	echo "==> Streaming serial over tunnel at ${host}:${tunnel_port} (Ctrl+C to exit)"
	exec python3 scripts/monitor_tunnel.py "$host" "$tunnel_port"
fi

echo "==> No tunnel at ${host}:${tunnel_port}; monitoring the directly attached board"
port_args=()
if [[ -n "${PORT:-}" ]]; then
	port_args=(-p "$PORT")
fi
baud_args=()
if [[ -n "${MONITOR_BAUD:-}" ]]; then
	baud_args=(-b "$MONITOR_BAUD")
fi

exec idf.py "${port_args[@]}" "${baud_args[@]}" monitor
