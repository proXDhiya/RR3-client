#!/bin/sh
# Open source repository and releases:
#   Files: CONTRIBUTING, SECURITY and CHANGELOG exist (the LICENSE is the owner's choice),
#          the menu entry and metainfo are packaged
#   Builds: CI builds and tests, a pushed tag builds, checks the .deb for game files and releases it
set -u
cd "${1:-.}" || exit 2
failed=0
fail() { echo "repository: $1"; failed=1; }

for f in README.md CONTRIBUTING.md SECURITY.md CHANGELOG.md packaging/rr3-launcher.desktop packaging/rr3-launcher.metainfo.xml; do
  [ -s "$f" ] || fail "$f missing"
done
version=$(sed -n 's/^project(rr3-client VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
pre=$(sed -n 's/^set(RR3_PRERELEASE "\(.*\)")/\1/p' CMakeLists.txt)
release=$version${pre:+-$pre}
grep -qF "## [$release]" CHANGELOG.md || fail "CHANGELOG.md has no section for $release"
package=$version${pre:+~$pre}
grep -q "<release version=\"$package\"" packaging/rr3-launcher.metainfo.xml || fail "the metainfo has no release $package"
grep -q 'metainfo' CMakeLists.txt || fail "the metainfo is not installed"

ci=.github/workflows/ci.yml
release=.github/workflows/release.yml
[ -f "$ci" ] || fail "no CI workflow"
[ -f "$release" ] || fail "no release workflow"
for step in 'cmake --preset linux' 'cmake --build --preset linux' 'ctest --preset linux'; do
  grep -qF "$step" "$ci" || fail "CI does not run: $step"
  grep -qF "$step" "$release" 2>/dev/null || fail "the release does not run: $step"
done
grep -qE "tags: \['v\*'\]" "$release" 2>/dev/null || fail "the release does not run on tags"
grep -q 'check-package.sh .*\.deb' "$release" 2>/dev/null || fail "the release does not check the .deb for game files"
grep -q 'gh release create' "$release" 2>/dev/null || fail "the release does not publish"
uses=$(grep -h 'uses:' .github/workflows/*.yml | grep -vE '@[0-9a-f]{40}( |$)' || true)
[ -z "$uses" ] || fail "actions not pinned to a commit:
$uses"

[ "$failed" -eq 0 ] && echo "repository: pass"
exit "$failed"
