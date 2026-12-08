#!/usr/bin/env bash
# Build the SvelteKit webapp and stage its precompressed output into
# firmware/www, so that `idf.py build` (and therefore every "Build" task)
# produces a complete image without a separate manual webapp step.
#
# Skips the rebuild when the staged firmware/www is already newer than every
# webapp source/config/lockfile, so a manual webapp build (or a previous run)
# is reused and firmware-only builds stay fast.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
WEBAPP="$ROOT/webapp"
DEST="$ROOT/firmware/www"
# Marker produced by prepare_www.sh; its mtime tracks the last staging. This
# must not depend on a specific output file (the SPA fallback is 200.html).
MARKER="$DEST/.staged"

need_build=1
if [[ -f "$MARKER" ]]; then
	if [[ -z "$(find \
		"$WEBAPP/src" "$WEBAPP/static" \
		"$WEBAPP/package.json" "$WEBAPP/bun.lock" \
		"$WEBAPP/svelte.config.js" "$WEBAPP/vite.config.ts" "$WEBAPP/tsconfig.json" \
		-newer "$MARKER" -print -quit 2>/dev/null)" ]]; then
		need_build=0
	fi
fi

if [[ "$need_build" -eq 0 ]]; then
	echo "==> Webapp up to date; skipping rebuild"
	exit 0
fi

cd "$WEBAPP"

if command -v bun >/dev/null 2>&1; then
	run=(bun run build)
elif command -v npm >/dev/null 2>&1; then
	run=(npm run build)
else
	echo "webapp: neither 'bun' nor 'npm' found in PATH" >&2
	exit 1
fi

echo "==> Building webapp (${run[*]})"
"${run[@]}"

echo "==> Staging webapp into firmware/www"
bash "$ROOT/firmware/scripts/prepare_www.sh"
