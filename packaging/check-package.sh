#!/bin/sh
# No file of the game in the package, and the client, launcher, menu entry and metainfo in it.
# Usage: check-package.sh BUILD_DIR [PACKAGE.deb]   (without a .deb it builds the .tar.gz and lists it)
set -eu
build=$1
if [ $# -ge 2 ]; then
  list=$(dpkg-deb -c "$2" | awk '{print $NF}')
else
  out=$(mktemp -d)
  trap 'rm -rf "$out"' EXIT
  (cd "$build" && cpack -G TGZ -B "$out" >/dev/null)
  list=$(tar -tzf "$out"/*.tar.gz)
fi
bad=$(printf '%s\n' "$list" | grep -E '\.(apk|so|nct|pvr|dds|m3g|obb)$|/game/|\.depot/|libRealRacing3' || true)
if [ -n "$bad" ]; then
  echo "package: game files in the package:"
  echo "$bad"
  exit 1
fi
printf '%s\n' "$list" | grep -q 'bin/rr3-client$' || { echo "package: rr3-client missing"; exit 1; }
if [ -e "$build/rr3-launcher" ]; then
  for f in bin/rr3-launcher share/applications/rr3-launcher.desktop share/metainfo/rr3-launcher.metainfo.xml; do
    printf '%s\n' "$list" | grep -q "$f\$" || { echo "package: $f missing"; exit 1; }
  done
fi
echo "package: pass ($(printf '%s\n' "$list" | grep -c .) entries, no game file)"
