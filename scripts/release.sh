#!/usr/bin/env bash
#
# Create and push an annotated release tag.
#
# Pushing the tag triggers .github/workflows/release.yml, which builds/tests the
# firmware and hardware exports, then publishes the versioned firmware, PCB and
# enclosure assets on GitHub.
#
# Usage:
#   bash scripts/release.sh
#   bash scripts/release.sh --version v0.2.0
#   bash scripts/release.sh --version v0.2.0 --dry-run
#
set -euo pipefail

usage() {
	cat <<'EOF'
Usage: bash scripts/release.sh [options]

Options:
  -v, --version VERSION  Release tag, for example v0.2.0.
                         Prompted for when omitted.
      --dry-run          Validate and print the tag/push commands without
                         creating or pushing the tag.
  -h, --help             Show this help.
EOF
}

ROOT="$(git rev-parse --show-toplevel)"
cd "$ROOT"

version=""
dry_run=false

while [[ $# -gt 0 ]]; do
	case "$1" in
	-v | --version)
		if [[ $# -lt 2 ]]; then
			echo "Missing value for $1" >&2
			exit 1
		fi
		version="$2"
		shift 2
		;;
	--dry-run)
		dry_run=true
		shift
		;;
	-h | --help)
		usage
		exit 0
		;;
	*)
		echo "Unknown argument: $1" >&2
		usage >&2
		exit 1
		;;
	esac
done

if [[ -z "$version" ]]; then
	read -r -p "Release version (for example v0.2.0): " version
fi

if [[ ! "$version" =~ ^v[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.-]+)?$ ]]; then
	echo "Invalid version '$version'." >&2
	echo "Expected vMAJOR.MINOR.PATCH, optionally followed by -PRERELEASE." >&2
	exit 1
fi

if [[ -n "$(git status --porcelain)" ]]; then
	echo "Working tree is not clean. Commit or stash your changes before releasing." >&2
	echo >&2
	git status --short >&2
	exit 1
fi

if git rev-parse --verify --quiet "refs/tags/$version" >/dev/null; then
	echo "Tag '$version' already exists locally." >&2
	exit 1
fi

if ! remote_tag="$(git ls-remote --tags origin "refs/tags/$version" 2>/dev/null)"; then
	echo "Could not query 'origin'. Check your network/remote access." >&2
	exit 1
fi
if [[ -n "$remote_tag" ]]; then
	echo "Tag '$version' already exists on origin." >&2
	exit 1
fi

branch="$(git branch --show-current || true)"
sha="$(git rev-parse --short HEAD)"

echo "Repository: $ROOT"
echo "Branch:     ${branch:-detached HEAD}"
echo "Commit:     $sha"
echo "Tag:        $version"
echo
echo "Pushing this tag triggers .github/workflows/release.yml and publishes"
echo "GitHub release assets for firmware, PCB manufacturing, STEP models and"
echo "the enclosure (OpenP1Bridge-${version}-*)."
echo

read -r -p "Create and push tag '$version'? [y/N] " answer
if [[ ! "$answer" =~ ^[Yy]$ ]]; then
	echo "Aborted."
	exit 1
fi

if [[ "$dry_run" == true ]]; then
	echo
	echo "Dry run: git tag -a \"$version\" -m \"OpenP1Bridge $version\""
	echo "Dry run: git push origin \"$version\""
	exit 0
fi

git tag -a "$version" -m "OpenP1Bridge $version"
if ! git push origin "$version"; then
	echo "Push failed; removing local tag '$version'." >&2
	git tag -d "$version" >/dev/null
	exit 1
fi

remote_url="$(git remote get-url origin)"
case "$remote_url" in
git@github.com:*)
	repo="${remote_url#git@github.com:}"
	repo="${repo%.git}"
	;;
https://github.com/*)
	repo="${remote_url#https://github.com/}"
	repo="${repo%.git}"
	;;
*)
	repo=""
	;;
esac

echo
echo "Pushed $version. GitHub Actions is building and publishing the release."
if [[ -n "$repo" ]]; then
	echo "Watch: https://github.com/$repo/actions"
	echo "Release: https://github.com/$repo/releases/tag/$version"
fi
