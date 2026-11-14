#!/bin/sh
# The launcher is the game and its launcher only:
#   Pages: Home, Careers, Settings, Performance, Logs and Help, opened by Ctrl+1 to Ctrl+6
#   Code: no events scheduling, gifts or server settings in the client
set -u
cd "${1:-.}" || exit 2
failed=0
fail() { echo "launcher pages: $1"; failed=1; }
main=src/launcher/ui/qml/Main.qml

rail=$(grep -o '{ k: "[a-z]*"' "$main" | sed 's/{ k: "//; s/"//' | tr '\n' ' ')
[ "$rail" = "home careers settings performance logs help " ] || fail "the rail is: $rail"

keys=$(grep -o 'sequence: "Ctrl+[0-9]"; onActivated: win.page = "[a-z]*"' "$main" | sed 's/.*Ctrl+\([0-9]\).*"\([a-z]*\)"/\1:\2/' | tr '\n' ' ')
[ "$keys" = "1:home 2:careers 3:settings 4:performance 5:logs 6:help " ] || fail "the shortcuts are: $keys"

slots=$(grep -o 'PageSlot { key: "[a-z]*"' "$main" | sed 's/.*"\([a-z]*\)"/\1/' | sort | tr '\n' ' ')
[ "$slots" = "careers help home logs performance settings " ] || fail "the pages are: $slots"

admin=$(grep -rnE 'scheduleRound|scheduleSeries|resetRound|eventsList|saveServer|serverPreview|giftsInfo|giveGift|EventsPage|ServerPage|events\.json' \
  src --include='*.cpp' --include='*.h' --include='*.qml')
[ -z "$admin" ] || fail "server administration in the client:
$admin"

[ "$failed" -eq 0 ] && echo "launcher pages: pass"
exit "$failed"
