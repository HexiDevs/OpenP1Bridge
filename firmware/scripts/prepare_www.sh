#!/usr/bin/env bash
# Copy the precompressed webapp build into firmware/www.
# Only the gzip versions are uploaded; the firmware serves them with
# Content-Encoding: gzip (see open_asset() in main/http_server.c).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
SRC="$ROOT/webapp/build"
DEST="$ROOT/firmware/www"

rm -rf "$DEST"
mkdir -p "$DEST"

cd "$SRC"

# Copy the gzip-precompressed files, keeping the .gz suffix.
find . -type f -name '*.gz' | while IFS= read -r file; do
	mkdir -p "$DEST/$(dirname "$file")"
	cp "$file" "$DEST/$file"
done

# Copy any files that were not precompressed (e.g. already-compressed assets).
find . -type f ! -name '*.gz' ! -name '*.br' | while IFS= read -r file; do
	if [ ! -f "$file.gz" ]; then
		mkdir -p "$DEST/$(dirname "$file")"
		cp "$file" "$DEST/$file"
	fi
done

# Freshness marker used by build_webapp.sh to avoid rebuilding a webapp that
# was just staged by a manual task. It lives inside www, which is git-ignored.
touch "$DEST/.staged"
