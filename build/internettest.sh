#!/usr/bin/env bash
# internettest.sh -- the Internet server list of the modern build (docs/MODERN.md
# M-E6): does a dedicated server get on a master server's list, and does a
# client find it there, read its details and join it?
#
#   build/internettest.sh [gamedir] [seconds]     (default out/nolf2-modern-release, 15)
#
# Runs inside the build container (`make shell`). It is ext/tools/mptest.sh
# (its rules, its result.txt, its screenshots) with three changes: the server
# is not LAN only, both ask the master server on this machine
# (build/gamespy.py; "MasterServer" "127.0.0.1"), and the client goes through
# the Internet screens. Nothing goes to the Internet. Writes
# out/mptest/internet/, with master.log beside it (out/internettest/).
# Exit status 0 only if the client joined and the master listed the server.
set -u
cd "$(dirname "${BASH_SOURCE[0]}")/.." || exit 2
REPO=$PWD
GAME="$(realpath "${1:-out/nolf2-modern-release}")"
SECS="${2:-15}"
W=$REPO/out/internettest
rm -rf "$W"; mkdir -p "$W/game"
for f in "$GAME"/*; do ln -s "$f" "$W/game/"; done
rm "$W/game/autoexec.cfg.retail"
{ cat "$GAME/autoexec.cfg.retail"; printf '\r\n"MasterServer" "127.0.0.1"\r\n'; } > "$W/game/autoexec.cfg.retail"
sed -e "s|^source .*layout.sh\"|source \"$REPO/ext/tools/layout.sh\"|" \
    -e 's/LANOnly = TRUE/LANOnly = FALSE/' \
    -e 's/-profile srvtest /-profile srvtest -name "Internet Test" /' ext/tools/mptest.sh > "$W/mptest.sh"
grep -q 'LANOnly = FALSE' "$W/mptest.sh" || { echo "internettest.sh: ext/tools/mptest.sh has changed"; exit 2; }
python3 build/gamespy.py master --log "$W/master.log" >/dev/null 2>&1 & M=$!
trap 'kill $M 2>/dev/null' EXIT
MPTEST_NAME=internet MPTEST_SRVWAIT="${MPTEST_SRVWAIT:-12}" MPTEST_KEYS="${MPTEST_KEYS:-Down Return w2 Return w6 Down Down Down Return w4 Return w4 Return w20 space w10}" \
    bash "$W/mptest.sh" "$GAME/server.dll" "$GAME/Lithtech.exe" "$SECS" "$W/game"
rc=$?
echo "-- master:"; tail -n 12 "$W/master.log"
grep -q 'listed (' "$W/master.log" || { echo "NOT LISTED"; rc=1; }
grep -q 'list request\|LIST\|list ' "$W/master.log" || rc=1
exit $rc
