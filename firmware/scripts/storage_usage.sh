#!/usr/bin/env bash
# Print a clear LittleFS storage-partition usage breakdown after a build.
#
# The LittleFS image is always padded to the partition size, so comparing
# storage.bin to the partition size is not useful. Instead this script reports
# the staged web files (what actually goes into LittleFS) against the active
# storage partition size.
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."

IMAGE="build/storage.bin"
ASSETS="www"

if [[ ! -f "$IMAGE" ]]; then
	echo "storage image not found: $IMAGE" >&2
	exit 1
fi

if [[ ! -d "$ASSETS" ]]; then
	echo "web assets not found: $ASSETS" >&2
	exit 1
fi

# The image is created with --fs-size=<partition size>, so its size is the
# active storage partition size for this target.
partition_bytes=$(stat -c %s "$IMAGE")
used_bytes=$(find "$ASSETS" -type f -printf '%s\n' | awk '{ sum += $1 } END { print sum + 0 }')
if (( used_bytes > partition_bytes )); then
	free_bytes=0
else
	free_bytes=$(( partition_bytes - used_bytes ))
fi

used_pct=$(awk -v used="$used_bytes" -v total="$partition_bytes" \
	'BEGIN { if (total > 0) printf "%.1f", used * 100 / total; else printf "0.0" }')
free_pct=$(awk -v used="$used_bytes" -v total="$partition_bytes" \
	'BEGIN { if (total > 0) printf "%.1f", (total - used) * 100 / total; else printf "0.0" }')

bar=$(awk -v used="$used_bytes" -v total="$partition_bytes" 'BEGIN {
	width = 40;
	filled = (total > 0) ? int((used * width + total - 1) / total) : 0;
	if (filled > width) filled = width;
	for (i = 0; i < filled; i++) printf "#";
	for (i = filled; i < width; i++) printf "-";
}')

mib() { awk -v bytes="$1" 'BEGIN { printf "%.2f MiB", bytes / 1048576 }'; }
bytes_fmt() { awk -v bytes="$1" 'BEGIN { printf "%'"'"'d", bytes }'; }

echo "LittleFS storage partition"
echo "  Partition : $(mib "$partition_bytes") ($(bytes_fmt "$partition_bytes") bytes)"
echo "  Used      : $(mib "$used_bytes") ($(bytes_fmt "$used_bytes") bytes, ${used_pct}%) web files"
echo "  Free      : $(mib "$free_bytes") ($(bytes_fmt "$free_bytes") bytes, ${free_pct}%) approx."
echo "  Usage     : [${bar}]"
echo "  Image     : $IMAGE (padded to the full partition)"

if (( used_bytes > partition_bytes )); then
	echo "  WARNING: web assets exceed the storage partition!" >&2
fi
