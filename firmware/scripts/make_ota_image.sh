#!/usr/bin/env bash
# Assemble a single uploadable OTA image from the built app binary and the
# LittleFS web-asset image.
#
# Layout (little-endian), matching firmware/main/ota.c:
#   "OP1B" | u16 version | u16 reserved | u32 app_len | u32 fs_len | app | fs
#
# Usage:
#   make_ota_image.sh <app.bin> <littlefs.bin> <out.bin>
#
# The app binary is the normal ESP-IDF app image (build/<project>.bin). The
# LittleFS image is the one produced by littlefs_create_partition_image
# (build/storage.bin). Both are copied verbatim after the 16-byte header.
set -euo pipefail

APP="${1:?usage: make_ota_image.sh <app.bin> <littlefs.bin> <out.bin>}"
FS="${2:?usage: make_ota_image.sh <app.bin> <littlefs.bin> <out.bin>}"
OUT="${3:?usage: make_ota_image.sh <app.bin> <littlefs.bin> <out.bin>}"

for f in "$APP" "$FS"; do
	if [[ ! -f "$f" ]]; then
		echo "make_ota_image: missing input '$f'" >&2
		exit 1
	fi
done

app_len=$(stat -c %s "$APP")
fs_len=$(stat -c %s "$FS")

# Emit a 32-bit little-endian value as four raw bytes (octal escapes, which
# printf '%b' interprets portably).
le32() {
	local v=$1
	printf '%b' "$(printf '\\%03o\\%03o\\%03o\\%03o' \
		$((v & 0xff)) $(((v >> 8) & 0xff)) \
		$(((v >> 16) & 0xff)) $(((v >> 24) & 0xff)))"
}

{
	printf 'OP1B'
	# version (u16 LE) = 1, reserved (u16 LE) = 0
	printf '%b' '\001\000\000\000'
	le32 "$app_len"
	le32 "$fs_len"
	cat "$APP"
	cat "$FS"
} > "$OUT"

echo "make_ota_image: wrote $OUT (app=$app_len, fs=$fs_len, total=$((16 + app_len + fs_len)))"
