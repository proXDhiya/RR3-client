#!/bin/sh
# Clean code, Leftovers: no comment or name refers to another project; the help groups say what they hold.
set -u
cd "${1:-.}" || exit 2
failed=0
bad=$(grep -rniIE 'the reference|reference.s|as the reference|the port\b|rr3-port|have always|has always|always kept' \
  src tests CMakeLists.txt packaging README.md | grep -v '^tests/launcher/help.sh:' | grep -v '^tests/architecture/leftovers.sh:')
[ -z "$bad" ] || { echo "leftovers: another project named:
$bad"; failed=1; }
grep -q '"Reference"' src/launcher/ui/Backend.cpp src/launcher/ui/qml/HelpPage.qml && { echo "leftovers: a help group is still called Reference"; failed=1; }
[ "$failed" -eq 0 ] && echo "leftovers: pass"
exit "$failed"
