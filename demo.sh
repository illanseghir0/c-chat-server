#!/usr/bin/env bash
# Scripted session: one server and three clients (alice, bob, Admin) on localhost.
# Prints the interleaved conversation, then checks the expected results (also used as the CI test).
set -euo pipefail
export LC_ALL=C  # awk must print "0.2", not "0,2"
cd "$(dirname "$0")"
PORT=${PORT:-7777}

make -s
rm -rf files history demo_out && mkdir -p demo_out/alice demo_out/bob demo_out/admin
echo "Meeting notes from Alice" > demo_out/alice/notes.txt

./server "$PORT" > demo_out/server.log 2>&1 &
SERVER_PID=$!
trap 'kill $SERVER_PID 2>/dev/null || true' EXIT
sleep 0.5
kill -0 $SERVER_PID 2>/dev/null || { echo "Server failed to start on port $PORT (already in use?)"; cat demo_out/server.log; exit 1; }

# client <name> "<time in s> <command>"...: types each command at its time, then stays connected until the end
client() {
  local name=$1; shift
  {
    local prev=0
    for item in "$@"; do
      local t=${item%% *}
      sleep "$(awk "BEGIN { print $t - $prev }")"
      echo "${item#* }"
      prev=$t
    done
    sleep "$(awk "BEGIN { print 12 - $prev }")"
  } | (cd "demo_out/$name" && ../../client 127.0.0.1 "$PORT" 2>&1) | tee "demo_out/$name.log" | sed -u -e "/^$/d" -e "s/^/[$name] /"
}

client alice "0.2 /login alice secret1" "2 /msgall Hello everyone!" "4 /sendfile notes.txt" "11 /quit" & A=$!
client bob   "1 /login bob secret2" "3 /who" "5 /msg alice Thanks, I'll read your notes" "6 /listfiles" "7 /getfile notes.txt" & B=$!
client admin "8 /login Admin Admin123" "9 /ban bob" "11 /quit" & C=$!
wait $A $B $C || true

# Checks
fail() { echo "FAIL: $1"; exit 1; }
grep -q "Hello everyone!" demo_out/bob.log                     || fail "bob did not receive alice's broadcast"
grep -q "Thanks, I'll read your notes" demo_out/alice.log      || fail "alice did not receive bob's private message"
cmp -s demo_out/alice/notes.txt demo_out/bob/notes.txt         || fail "file downloaded by bob differs from alice's upload"
grep -qi "banned" demo_out/bob.log                             || fail "bob was not banned"
echo "All checks passed."
