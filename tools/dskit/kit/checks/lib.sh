#!/bin/bash
# Shared helpers of the live check drivers in this folder (sourced, never run).
# Needs the kit's settings (dsconfig.py: copies, Windows Python, state); DSKIT_SESSION names the run. The mod checkout is the
# worktree given as WT (DS_MOD). Evidence goes to $EV/CHECK-TAG/ (EV = the run's evidence folder, from kitenv.sh).
# Callers set: CHECK (name), WT, TAG, CHK_SLOTS (0 or 0,1: the copies the check uses), then call check_init, and register
# `trap check_trap EXIT INT TERM`. After check_init, $SLOTS is the folder of the copies (s0 s1 s2), from kitenv.sh.

CHK_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
KIT="$(dirname "$CHK_DIR")"
PLAY_CONFIG="${PLAY_CONFIG:-$CHK_DIR/play-config-cag.json}"

usage() { awk '/^# Usage/{p=1} p&&/^#/{sub(/^# ?/,"");print;next} p{exit}' "$1"; }
die() { echo "$CHECK: $*" >&2; exit 2; }

check_init() {   # check_init: environment, evidence folder. Call after WT/TAG/CHK_SLOTS are set.
  [ -n "${KITENV:-}" ] && { [ -f "$KITENV" ] || die "KITENV $KITENV not found"; . "$KITENV"; }
  [ -d "$WT" ] || die "worktree $WT does not exist"
  [[ "$TAG" =~ ^[A-Za-z0-9]+$ ]] || die "TAG must be letters and digits only (got '$TAG')"
  [ -f "$WT/mod/config.cpp" ] || die "WT $WT is not an OpenStrand checkout"
  export DS_MOD="$WT"
  export PATH="$KIT:$PATH"
  . "$KIT/kitenv.sh" || die "kitenv.sh failed"          # exports EV, DS_MOD (= WT), T, DS_LAB
  OUT="$EV/$CHECK-$TAG"; mkdir -p "$OUT"
  MARK="$OUT/.start"; : > "$MARK"
  UP=0; DOWN_DONE=0; RESULT_PRINTED=0
  FAILS=(); PASSES=()
  LAUNCH="${TAG}a"                                       # the launch tag of the trio session: ds.py SLOT $LAUNCH ...
  say "evidence folder: $OUT"
}

say() { echo "[$CHECK $(date +%T)] $*"; }
pass() { PASSES+=("$1"); say "ok   $1"; }
fail() { FAILS+=("$1"); say "FAIL $1"; }
expect() { local name=$1; shift; if "$@"; then pass "$name"; else fail "$name"; fi; }   # expect NAME CMD..

modlog() { ls -t "$SLOTS/s$1"/redirect-data/mod/mod-*.log 2>/dev/null | head -1; }   # newest mod log of slot $1
logsize() { local f; f=$(modlog "$1"); [ -n "$f" ] && stat -c %s "$f" || echo 0; }
logfrom() { local f; f=$(modlog "$1"); [ -n "$f" ] && tail -c +"$(( ${2:-0} + 1 ))" "$f" | tr -d '\r'; }   # log of slot $1 from byte offset $2

# send SLOT VERB..: one lab line through worldcargo_live1.py (300 s as the wc drivers use); transcript appended to $OUT/send.log.
send() {
  local slot=$1; shift
  echo ">>> s$slot $*" >> "$OUT/send.log"
  timeout 300 dskit worldcargo_live1.py "$TAG" send "$slot" "$@" 2>&1 | tee -a "$OUT/send.log"
}
# pad SLOT LINE..: scripted pad lines through ds.py (120 s).
pad() { local slot=$1; shift; echo ">>> s$slot pad $*" >> "$OUT/send.log"; timeout 120 python3 -B "$KIT/ds.py" "$slot" "$LAUNCH" pad "$@" >> "$OUT/send.log" 2>&1; }
wake() { pad "$1" 'tap C' 'wait 1500' 'tap C'; }
# shot SLOT NAME: screenshot through ds.py (100 s); prints the PNG path (kept in the evidence folder), returns 1 when none was made.
shot() {
  local out p
  out=$(timeout 100 python3 -B "$KIT/ds.py" "$1" "$LAUNCH" shot "$2" 2>&1); echo "$out" >> "$OUT/send.log"
  p=$(printf '%s\n' "$out" | tail -1 | awk '{print $NF}')
  [ -f "$p" ] && { echo "$p"; return 0; }
  return 1
}

# ui_state SLOT: the mod's `UI state:` line, asked now (puppet.ui state through ds.py cmd), read from the log; '' when none came in 8 s.
ui_state() {
  local mark i; mark=$(logsize "$1")
  timeout 60 python3 -B "$KIT/ds.py" "$1" "$LAUNCH" cmd puppet.ui state >> "$OUT/send.log" 2>&1 || return 0
  for i in 1 2 3 4 5 6 7 8; do
    sleep 1
    logfrom "$1" "$mark" | grep '^UI state: ' | tail -1 && return 0
  done
}

# go_to SLOT X Y Z [TRIES]: puppet.ride goto, waking the porter again while the game says refused.
go_to() {
  local slot=$1 x=$2 y=$3 z=$4 tries=${5:-3} i out
  for ((i = 1; i <= tries; i++)); do
    out=$(send "$slot" puppet.ride goto "$x" "$y" "$z")
    if grep -q 'RIDE goto done' <<<"$out"; then return 0; fi
    say "s$slot goto answered '$(grep -o 'RIDE goto [a-z]*' <<<"$out" | tail -1)', wake $i"
    wake "$slot"; sleep 5
  done
  return 1
}

# trio_up: deploy the worktree, bring the session up, wake every game. Uses TRIO_SLOTS=$CHK_SLOTS, BASELINE_ARGS, UP_ARGS (arrays).
trio_up() {
  export TRIO_SLOTS="$CHK_SLOTS"
  say "deploy $WT into slots $CHK_SLOTS (timeout 1800)"
  timeout 1800 dskit trio deploy "$TAG" > "$OUT/deploy.log" 2>&1 || { tail -5 "$OUT/deploy.log"; die "trio deploy failed"; }
  tail -1 "$OUT/deploy.log" | cut -c1-120
  UP=1   # from here the trap brings the trio down, also after a failed up (down is harmless when nothing runs)
  say "up (timeout 1800)"
  timeout 1800 dskit trio up "$TAG" "${BASELINE_ARGS[@]}" "${UP_ARGS[@]}" > "$OUT/up.log" 2>&1 || { tail -8 "$OUT/up.log" | cut -c1-300; die "trio up failed"; }
  tail -1 "$OUT/up.log" | cut -c1-160
  local s; for s in ${CHK_SLOTS//,/ }; do wake "$s"; done
  sleep 5
}

# save_logs: copy each slot's newest mod log (the whole file) into the evidence folder.
save_logs() {
  local s f
  for s in ${CHK_SLOTS//,/ }; do f=$(modlog "$s"); [ -n "$f" ] && cp "$f" "$OUT/s$s-$(basename "$f")" && say "log s$s -> $OUT/s$s-$(basename "$f")"; done
}

# crash_check: after the trio is down. Fails on a non-clean crash record in trio-TAG-down.json, a .dmp file, or a decoded crash log with a CRASH/HANG fault line.
crash_check() {
  local j="$EV/trio-$TAG-down.json" s bad n
  if [ -f "$j" ]; then
    bad=$(python3 -I - "$j" <<'PY'
import json, sys
r = json.load(open(sys.argv[1])); out = []
for slot, entries in (r.get('crash_records') or {}).items():
    for e in entries:
        if e.get('state') != 'clean': out.append(f"{slot}:{e.get('tag')}:{e.get('state')}")
print(' '.join(out))
PY
)
    if [ -z "$bad" ]; then pass "crash records clean ($j)"; else fail "crash records: $bad"; fi
  else
    fail "no $j (trio down did not write its report)"
  fi
  for s in ${CHK_SLOTS//,/ }; do
    n=$(find "$SLOTS/s$s" -maxdepth 5 -newer "$MARK" \( -iname '*.dmp' -o -iname '*.mdmp' \) -type f 2>/dev/null | head -5)
    if [ -z "$n" ]; then pass "no dump files in s$s"; else fail "dump files in s$s: $(echo "$n" | tr '\n' ' ')"; fi
    # crash-PID-STAMP.log is written at every start (UTF-16LE, CRASH_RECORD ... CRASH_DUMP_READY): a fault only when a decoded
    # line starts with CRASH or HANG as a word (crashlog.FAULT), which CRASH_RECORD does not.
    n=
    while IFS= read -r f; do
      [ -n "$f" ] || continue
      if iconv -f utf-16le -t utf-8 "$f" 2>/dev/null | tr -d '\r' | grep -Eq '^(CRASH|HANG)([^A-Za-z0-9_]|$)'; then n="$n $f"; fi
    done < <(find "$SLOTS/s$s/redirect-data" -maxdepth 1 -name 'crash-*.log' -newer "$MARK" -type f 2>/dev/null)
    if [ -z "$n" ]; then pass "no fault line in the crash logs of s$s"; else fail "fault line in:$n"; fi
  done
}

# down_once: bring the trio down (900 s), once.
down_once() {
  [ "$UP" = 1 ] && [ "$DOWN_DONE" = 0 ] || return 0
  DOWN_DONE=1
  say "trio down"
  TRIO_SLOTS="$CHK_SLOTS" timeout 900 dskit trio down > "$OUT/down.log" 2>&1 || say "trio down exited $? (see $OUT/down.log)"
  tail -3 "$OUT/down.log" | cut -c1-200
}

# verdict: print PASS/FAIL with the evidence; exit code 0 / 1.
verdict() {
  RESULT_PRINTED=1
  echo "================================================================"
  if [ ${#FAILS[@]} -eq 0 ] && [ ${#PASSES[@]} -gt 0 ]; then echo "$CHECK $TAG: PASS"; else echo "$CHECK $TAG: FAIL"; fi
  local x; for x in "${PASSES[@]}"; do echo "  ok    $x"; done; for x in "${FAILS[@]}"; do echo "  FAIL  $x"; done
  echo "evidence: $OUT"
  [ ${#FAILS[@]} -eq 0 ] && [ ${#PASSES[@]} -gt 0 ]
}

# check_trap: always run at exit, interrupt or error: logs saved, trio down, a verdict if none was printed.
check_trap() {
  local rc=$?
  trap - EXIT INT TERM
  [ -n "${OUT:-}" ] || exit "$rc"
  save_logs
  down_once
  if [ "$RESULT_PRINTED" = 0 ]; then FAILS+=("stopped early (exit $rc)"); verdict; rc=1; fi
  exit "$rc"
}
