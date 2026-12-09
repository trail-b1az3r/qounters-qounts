#!/usr/bin/env bash
# The qpm package for qounters++ 1.1.5 has a broken soLink, so its headers and
# library are fetched straight from the matching GitHub release instead.
set -euo pipefail
VERSION="${QOUNTERS_VERSION:-1.1.5}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="$ROOT/vendor"
[ -f "$DEST/.version" ] && [ "$(cat "$DEST/.version")" = "$VERSION" ] && exit 0
rm -rf "$DEST" && mkdir -p "$DEST/includes/qounters++" "$DEST/libs"
TMP="$(mktemp -d)"
git -c advice.detachedHead=false clone -q --depth 1 -b "v$VERSION" https://github.com/Metalit/Qounters.git "$TMP/q"
cp -r "$TMP/q/shared" "$DEST/includes/qounters++/shared" && rm -rf "$TMP"
curl -fsSL -o "$DEST/libs/libqountersplusplus.so" \
  "https://github.com/Metalit/Qounters/releases/download/v$VERSION/libqountersplusplus.so"
echo "$VERSION" > "$DEST/.version"
