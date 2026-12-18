#!/usr/bin/env bash
# Publish a version of the plugin to GitHub: build it for Windows, zip the .vst3, tag the commit
# and create a GitHub Release with the zip.
#
# Usage: scripts/release.sh [notes]       (notes: what changed, one line or more)
#
# The version is FJARU_VERSION in CMakeLists.txt (year month day + that day's count:
# 2612181 = 2026-12-18, the first). Bump it and commit before releasing; the tree must be clean.
# Needs gh logged in (gh auth login).

set -euo pipefail
REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO_DIR"
GH="$(command -v gh || echo "$HOME/.local/bin/gh")"

VERSION="$(sed -nE 's/^set\(FJARU_VERSION ([0-9]+)\).*/\1/p' CMakeLists.txt)"
NAME="$(sed -nE 's/.*PRODUCT_NAME "([^"]+)".*/\1/p' CMakeLists.txt)"
TAG="v$VERSION"
NOTES="${1:-}"
[[ -n "$VERSION" && -n "$NAME" ]] || { echo "!! No FJARU_VERSION / PRODUCT_NAME in CMakeLists.txt" >&2; exit 1; }
[[ -z "$(git status --porcelain)" ]] || { echo "!! Uncommitted changes: commit them first" >&2; git status --short >&2; exit 1; }
if "$GH" release view "$TAG" >/dev/null 2>&1; then
    echo "!! $TAG is already released: bump FJARU_VERSION (e.g. ${VERSION%?}$(( ${VERSION: -1} + 1 )))" >&2; exit 1
fi

echo ">> $NAME $VERSION"
bash scripts/build-win.sh Release --no-install

# The kit is a sibling folder, not part of this repo: note which state of it the build used.
KIT="$(git -C ../fjaru-ui rev-parse --short HEAD)$([[ -n "$(git -C ../fjaru-ui status --porcelain)" ]] && echo ' + local changes')"

WIN_DIR="${FJARU_WIN_DIR:-/mnt/c/dev/$NAME}"
BUNDLE="$(find "$WIN_DIR/build-win-release" -type d -path "*/Release/VST3/$NAME.vst3" | head -1)"
[[ -d "$BUNDLE" ]] || { echo "!! No built $NAME.vst3" >&2; exit 1; }
DIST="$REPO_DIR/build-dist"
ZIP="$DIST/$NAME-$VERSION-win64.zip"
rm -rf "$DIST" && mkdir -p "$DIST"
(cd "$(dirname "$BUNDLE")" && python3 -m zipfile -c "$ZIP" "$NAME.vst3")

BODY="$(printf '%s\n\nWindows 64-bit VST3: unzip %s.vst3 into C:\\Program Files\\Common Files\\VST3.\n\nBuilt from %s with fjaru-ui %s.' \
    "${NOTES:-$NAME $VERSION}" "$NAME" "$(git rev-parse --short HEAD)" "$KIT")"

# No GitHub repo yet: create it (public: plugin-rules.md, rule 27) under the logged-in account.
if ! git remote get-url origin >/dev/null 2>&1; then
    "$GH" repo create "$NAME" --public --source . --remote origin
fi
git tag -a "$TAG" -m "$NAME $VERSION" 2>/dev/null || true
# Big pushes (screenshots, audio) otherwise fail with HTTP 401 through gh's credential helper.
git config http.postBuffer 157286400
git push origin HEAD "$TAG"
"$GH" release create "$TAG" "$ZIP" --title "$NAME $VERSION" --notes "$BODY"
echo ">> Released: $("$GH" release view "$TAG" --json url --jq .url)"
