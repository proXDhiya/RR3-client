#!/bin/sh
# No file of the game in the package: builds the archive and lists it. Usage: check-package.sh BUILD_DIR
set -eu
build=$1
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
(cd "$build" && cpack -G TGZ -B "$out" >/dev/null)
list=$(tar -tzf "$out"/*.tar.gz)
bad=$(printf '%s\n' "$list" | grep -E '\.(apk|so|nct|pvr|dds|m3g|obb)$|/game/|\.depot/|libRealRacing3' || true)
if [ -n "$bad" ]; then
  echo "package: game files in the package:"
  echo "$bad"
  exit 1
fi
printf '%s\n' "$list" | grep -q 'bin/rr3-client$' || { echo "package: rr3-client missing"; exit 1; }
echo "package: pass ($(printf '%s\n' "$list" | grep -c .) entries, no game file)"
