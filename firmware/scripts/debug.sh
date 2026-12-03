#!/usr/bin/env bash
# Launch the target-appropriate GDB against the OpenOCD tunnel (127.0.0.1:3333).
# Usage: scripts/debug.sh <esp32|esp32s3>
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."

target="${1:-}"
case "$target" in
	esp32) gdb_bin="xtensa-esp32-elf-gdb" ;;
	esp32s3) gdb_bin="xtensa-esp32s3-elf-gdb" ;;
	*)
		echo "usage: $0 <esp32|esp32s3>" >&2
		exit 2
		;;
esac

app="$(python3 -c "import json; print(json.load(open('build/project_description.json'))['project_name'])")"

exec "$gdb_bin" \
	-ex 'target remote 127.0.0.1:3333' \
	-ex 'monitor reset halt' \
	-ex 'maintenance flush register-cache' \
	-ex 'thb app_main' \
	-ex 'c' \
	"build/${app}.elf"
