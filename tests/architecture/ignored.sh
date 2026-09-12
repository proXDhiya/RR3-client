#!/bin/sh
# The player's game folder and the build output are never committed: git ignores every path in them.
set -u
cd "${1:-.}" || exit 2
failed=0
for path in game/real-racing-3.apk game/files/.depot/data.bin game/anything out/linux-x86_64/rr3-client; do
  if ! git check-ignore -q --no-index "$path"; then
    echo "not ignored: $path"
    failed=1
  fi
done
tracked=$(git ls-files game out)
[ -z "$tracked" ] || { echo "tracked game or build files: $tracked"; failed=1; }
[ "$failed" -eq 0 ] && echo "ignored: pass"
exit "$failed"
