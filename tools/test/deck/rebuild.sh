#!/bin/bash
# PC side (Git Bash): packs this project's sources (tracked and new files plus
# generated/default; never game/, out/, the SDK or anything git ignores otherwise), sends them
# and these scripts to the Deck, then builds there in the aw-build distrobox as the user unit
# aw-rebuild (aw-build.sh), waits, and prints the errors and the tarball line. Creates the
# container first when it is missing (aw-setup.sh, unit aw-setup).
# Usage: tools/test/deck/rebuild.sh
# The Deck's address and SSH key: DECK_IP and DECK_KEY, or tools/test/deck/deck.env (git-ignored;
# README.md), so neither is ever committed.
P="$(cd "$(dirname "$0")/../../.." && pwd)"
B="$P/out/deck"
[ -f "$P/tools/test/deck/deck.env" ] && . "$P/tools/test/deck/deck.env"
: "${DECK_IP:?set DECK_IP, or DECK_IP=... in tools/test/deck/deck.env}"
D="deck@$DECK_IP"
K=(-o UserKnownHostsFile="$HOME/.ssh/known_hosts" -o BatchMode=yes -o ServerAliveInterval=30)
[ -n "${DECK_KEY:-}" ] && K=(-i "$DECK_KEY" "${K[@]}")
mkdir -p "$B"
cd "$P" || exit 1
{ git ls-files; git ls-files --others --exclude-standard; } |
  grep -v -E '^(rexglue-sdk|OVERNIGHT-AUDIT-REPORT\.md)$' | sort -u |
  while IFS= read -r f; do [ -f "$f" ] && printf '%s\n' "$f"; done > "$B/files.txt"
find generated/default -type f >> "$B/files.txt"
tar -czf "$B/aw-src.tar.gz" -T "$B/files.txt" || { echo "tar failed"; exit 1; }
echo "sources: $(wc -l < "$B/files.txt") files, $(du -h "$B/aw-src.tar.gz" | cut -f1)"
ssh "${K[@]}" "$D" 'mkdir -p ~/aw-build-home/bundles ~/aw-test' || { echo "ssh failed"; exit 1; }
scp -q "${K[@]}" "$B/aw-src.tar.gz" "$D:aw-build-home/bundles/" || { echo "scp failed"; exit 1; }
scp -q "${K[@]}" "$P/tools/test/deck/"*.sh "$D:aw-test/"
ssh "${K[@]}" "$D" 'bash -s' <<'EOF'
export XDG_RUNTIME_DIR=/run/user/1000 DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
chmod +x ~/aw-test/*.sh
wait_unit() { sleep 3; until ! systemctl --user is-active -q "$1"; do sleep 5; done
  echo "$1: $(systemctl --user show -p Result --value "$1")"; }
if ! podman container exists aw-build; then
  systemctl --user reset-failed aw-setup 2>/dev/null
  systemd-run --user --unit=aw-setup -q bash -c "$HOME/aw-test/aw-setup.sh > $HOME/aw-build-home/setup.log 2>&1"
  wait_unit aw-setup
  tail -3 ~/aw-build-home/setup.log
fi
systemctl --user reset-failed aw-rebuild 2>/dev/null
systemd-run --user --unit=aw-rebuild -q bash -c "distrobox enter aw-build -- bash /home/deck/aw-test/aw-build.sh > $HOME/aw-build-home/build.log 2>&1 < /dev/null"
wait_unit aw-rebuild
L=~/aw-build-home/build.log
grep -E "CMake Error|error:" "$L" | sed "s#/home/deck/aw-build-home/aegis-wing/##" | sort -u | head -40
grep -E "undefined (reference|symbol)|ld.lld: error" "$L" | sort -u | head -20
grep -E "^== |^AUDIT|^TAR:|^Size:|^Files:|^SHA256:|Release audit" "$L"
EOF
