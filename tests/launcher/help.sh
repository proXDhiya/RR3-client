#!/bin/sh
# Help for the client:
#   Topics: no install scripts, server administration or other projects, and a "Playing online" topic
#   that explains connect, sign in, create account and sign out
set -u
cd "${1:-.}" || exit 2
failed=0
fail() { echo "launcher help: $1"; failed=1; }
docs=src/launcher/ui/docs

bad=$(grep -rniE 'bin/rr3-|rr3-install|rr3-saves|rr3-import|`etc/|var/lib|var/log|\*Events\*|\*Server\*|admin|rr3-port|the port\b|the reference|python|\.venv' "$docs")
[ -z "$bad" ] || fail "topics mention what is not this client:
$bad"

online="$docs/06-playing-online.md"
if [ ! -f "$online" ]; then
  fail "no Playing online topic"
else
  [ "$(head -1 "$online")" = "# Playing online" ] || fail "the online topic is not titled Playing online"
  for part in "## Connect a career to a server" "## Sign in" "## Create an account" "## Sign out"; do
    grep -qx "$part" "$online" || fail "Playing online lacks: $part"
  done
fi

# every *Topic* named in a topic is a topic's title
titles=$(for f in "$docs"/*.md; do head -1 "$f" | sed 's/^# //'; done)
for ref in $(grep -ohE '\(see \*[^*]+\*' "$docs"/*.md | sed 's/(see \*//; s/\*$//; s/ /_/g' | sort -u); do
  name=$(echo "$ref" | tr '_' ' ')
  echo "$titles" | grep -qxF "$name" || fail "a topic points to a missing topic: $name"
done

[ "$failed" -eq 0 ] && echo "launcher help: pass"
exit "$failed"
