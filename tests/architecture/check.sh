#!/bin/sh
# The architecture rules of the client, checked on its sources:
#   1. no operating system API outside src/platform (platforms rule)
#   2. a domain includes only its own domain and the standard library
#   3. an application never includes infrastructure, and no layer but app includes app
#   4. a module includes only the modules it may depend on
set -u
root="${1:-.}"
cd "$root" || exit 2
failed=0
fail() { echo "architecture: $1"; failed=1; }

os=$(grep -rnE '#include <(unistd\.h|dlfcn\.h|fcntl\.h|pthread\.h|signal\.h|sys/|windows\.h|linux/|X11/)|[^"_a-z]getenv *\(|\bpopen\(|\bsystem\(' \
  src --include='*.cpp' --include='*.h' | grep -v '^src/platform/')
[ -z "$os" ] || fail "operating system call outside src/platform:
$os"

for header in $(find src -path '*/domain/*' \( -name '*.h' -o -name '*.cpp' \)); do
  module=$(echo "$header" | cut -d/ -f2)
  bad=$(grep -n '#include "' "$header" | grep -v "#include \"$module/domain/")
  [ -z "$bad" ] || fail "$header includes outside its domain: $bad"
done

bad=$(grep -rn '#include ".*/infrastructure/' src --include='*.h' --include='*.cpp' | grep '/application/')
[ -z "$bad" ] || fail "an application includes infrastructure: $bad"

bad=$(grep -rn '#include "app/' src --include='*.h' --include='*.cpp' | grep -v '^src/app/')
[ -z "$bad" ] || fail "a module includes the app: $bad"

# 4. each module includes only itself and the modules it may depend on (the table of the
#    architecture skill)
allowed() {
  case "$1" in
    platform | gamefiles | offline) echo "" ;;
    engine | diagnostics | saves) echo "platform" ;;
    bridge) echo "platform offline" ;;
    launcher) echo "platform bridge gamefiles saves" ;;
    app) echo "platform bridge diagnostics engine gamefiles offline saves" ;;
    *) echo "unknown" ;;
  esac
}
for dir in src/*/; do
  module=$(basename "$dir")
  deps=$(allowed "$module")
  [ "$deps" = "unknown" ] && { fail "src/$module is not in the module table"; continue; }
  for used in $(grep -rhoE '#include "[a-z]+/' "$dir" | sed 's/#include "//;s/\///' | sort -u); do
    [ "$used" = "$module" ] && continue
    case " $deps " in
      *" $used "*) ;;
      *) fail "src/$module includes $used, which it may not depend on" ;;
    esac
  done
done

[ "$failed" -eq 0 ] && echo "architecture: pass"
exit "$failed"
