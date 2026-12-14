#!/bin/sh
# More settings:
#   MSAA: Settings has a toggle, it is on by default and the game gets it as RR3_MSAA
#   Controls: Settings shows every key and gamepad control the game window reads
set -u
cd "${1:-.}" || exit 2
failed=0
fail() { echo "launcher settings: $1"; failed=1; }
page=src/launcher/ui/qml/SettingsPage.qml
backend=src/launcher/ui/Backend.cpp

grep -q 'objectName: "msaaToggle"' "$page" || fail "no MSAA toggle"
grep -q 'page.set("msaa"' "$page" || fail "the MSAA toggle does not change the setting"
grep -q '{"msaa", true}' "$backend" || fail "MSAA is not on by default"
grep -q 'env.insert("RR3_MSAA", s\["msaa"\]' "$backend" || fail "the game does not get the MSAA setting"
grep -q 'aid("RR3_MSAA")' src/app/Session.cpp || fail "the game does not read RR3_MSAA"

grep -q 'objectName: "controlsSection"' "$page" || fail "no Controls section"
keys=$(sed -n '/readonly property var keyboard/,/readonly property var gamepad/p' "$page")
for k in '"Left and Right, or A and D"' '"Up or W"' '"Down or S"' '"Enter"' '"Backspace"' '"Space, Tab"' '"Q, E"' '"P"' '"Esc"' '"Mouse"' '"F11"'; do
  echo "$keys" | grep -qF "$k" || fail "keyboard control missing: $k"
done
pads=$(sed -n '/readonly property var gamepad/,/Repeater/p' "$page")
for k in '"Left stick"' '"Right trigger"' '"Left trigger"' '"D-pad"' '"A"' '"B"' '"X, Y"' '"Bumpers"' '"Start"' '"Back"'; do
  echo "$pads" | grep -qF "$k" || fail "gamepad control missing: $k"
done
# every key the game window reads is shown
for sdl in UP DOWN LEFT RIGHT w a s d RETURN BACKSPACE SPACE TAB p q e ESCAPE F11; do
  grep -q "case SDLK_$sdl:" src/platform/linux/SdlWindow.cpp || fail "the window no longer reads SDLK_$sdl: update the Controls section"
done

[ "$failed" -eq 0 ] && echo "launcher settings: pass"
exit "$failed"
