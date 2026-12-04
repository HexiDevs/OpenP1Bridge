#!/usr/bin/env bash
# Flash the OpenP1Bridge board, transparently choosing between two setups:
#
#   1. the OpenOCD flash tunnel (default 127.0.0.1:4445) used on the shared rig
#      — a teammate runs scripts/flash_receiver.py, and this client uploads to it
#   2. a board attached directly to this machine, flashed with idf.py/esptool
#
# Usage: scripts/flash.sh [app|storage|all]   (default: app)
#   app      application image only
#   storage  LittleFS web-asset partition only
#   all      bootloader + partition table + app + storage
#
# Environment:
#   PORT                 serial port for direct flashing (default: auto-detect)
#   FLASH_TUNNEL_HOST    tunnel host (default 127.0.0.1)
#   FLASH_TUNNEL_PORT    tunnel port (default 4445)
#   FLASH_MODE           force "tunnel" or "direct" (default: auto)
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."

mode="${1:-app}"
host="${FLASH_TUNNEL_HOST:-127.0.0.1}"
tunnel_port="${FLASH_TUNNEL_PORT:-4445}"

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
case "${FLASH_MODE:-auto}" in
	tunnel) use_tunnel=true ;;
	direct) use_tunnel=false ;;
	auto) if tunnel_up; then use_tunnel=true; fi ;;
	*)
		echo "invalid FLASH_MODE: ${FLASH_MODE:-}" >&2
		exit 2
		;;
esac

if $use_tunnel; then
	echo "==> Flashing over OpenOCD tunnel at ${host}:${tunnel_port}"
	case "$mode" in
		app)
			# Write the app without resetting, then reset the boot slot to ota_0
			# (the last write resets once). Without the otadata write a device that
			# last booted from ota_1 keeps running the old app.
			python3 scripts/flash_client.py 0x10000 --no-reset
			python3 scripts/flash_client.py otadata build/ota_data_initial.bin
			;;
		storage) python3 scripts/flash_client.py storage build/storage.bin ;;
		all)
			python3 scripts/flash_client.py 0x0 build/bootloader/bootloader.bin --no-reset
			python3 scripts/flash_client.py 0x8000 build/partition_table/partition-table.bin --no-reset
			python3 scripts/flash_client.py 0x10000 --no-reset
			python3 scripts/flash_client.py storage build/storage.bin --no-reset
			# otadata last: it resets the target once, booting the new app.
			python3 scripts/flash_client.py otadata build/ota_data_initial.bin
			;;
		*)
			echo "invalid mode: $mode" >&2
			exit 2
			;;
	esac
	exit 0
fi

echo "==> No OpenOCD tunnel at ${host}:${tunnel_port}; flashing the directly attached board"
port_args=()
if [[ -n "${PORT:-}" ]]; then
	port_args=(-p "$PORT")
fi

case "$mode" in
	app)
		idf.py "${port_args[@]}" app-flash
		;;
	all)
		idf.py "${port_args[@]}" flash
		;;
	storage)
		offset="$(python3 scripts/flash_client.py --print-offset storage)"
		esptool --chip auto "${port_args[@]}" write-flash "$offset" build/storage.bin
		;;
	*)
		echo "invalid mode: $mode" >&2
		exit 2
		;;
esac
