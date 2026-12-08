#!/bin/bash
# pins: story case markers and map pins (mod config `case_markers`, on with `case_ledger`; docs/reference/features/story-case-markers.md).
# Two games, Episode 1 baseline `--only autosave1`, a shared story order (order 1 under way in both, as cards.sh brings it up).
# The DROPPER game puts one story case on the ground (the kit's recipe, storyledger/orderput: hold the grip `key LMB+RMB 5000`, 3.2 s
# later `puppet.cargo hand 7`); the OTHER game must then show it as a HUD marker "Case K . dropped by NAME" and a map pin
# "Order N case K (ground)"; the dropper picks it up again and the pin and marker must go. the trio
# (TRIO_SLOTS=0,1) is always brought down at the end (trap).
#
# Usage: pins.sh WT TAG
#   WT   the mod worktree to deploy, e.g. a worktree of the OpenStrand checkout
#   TAG  a new run tag, letters and digits (tags cannot be reused); the game's launch tag is TAGa
# Environment: the kit settings (dsconfig.py), or KITENV=file to source before the run.
#   PINS_CONFIG   optional JSON object merged over the config (play-config-cag.json + story_panel, story_dialogs, all true;
#                 case_markers true, player_hud true, player_map true)
#   PINS_DROPPER (0)  the slot that drops the case: the game that CARRIES the order's cases (the ledger gives them to one game, either)
#   PINS_WAIT (60)    seconds for the other game to show the case on the ground / to lose it after the pick-up
#   PINS_SKIP_PICKUP=1  do not pick the case up again (the pin-removed checks are then skipped, not passed)
#   PINS_PICKUP_PAD  pad lines (';' separated) of the pick-up: default "tap C;wait 1500;tap C;wait 2500;tap E 200;wait 3000"
#   PINS_MAP_PAD     pad lines that open the map: default "key TAB 300;wait 1500"   PINS_MAP_CLOSE: "key ESC 120;wait 300;key ESC 120;wait 300"
# Steps: deploy, up (--baseline ep1 --only autosave1), wake, godmode; wait for a shared order (STORYSTATE as cards.sh); before the
# drop the OTHER game's `case_markers` status shows no ground mark or pin; the dropper grips and `puppet.cargo hand 7` (up to 3
# tries); the ledger line `CASES put` in the dropper and `CASES create ... (unit of its order)` in the other game; the other game's
# status (mod_status export, read through group_play_read.py status: JSON key case_markers, marks/pins/friends) shows one mark
# "Case K ... dropped by ..." and one pin "Order N case K (ground)" at the case's place; pictures in the other game (HUD, then the
# map opened with TAB); the dropper walks to the case (puppet.ride place, 0.9 m) and presses E; the other game's marks and pins empty.
# PASS: ledger put + create lines, one mark labelled Case K with "dropped by", one pin labelled Order N case K (ground), the mark and
# pin within 3 m of each other, both pictures made, (unless skipped) the pick-up recorded and mark and pin gone, no crash records or
# files. NOT JUDGED: the mod writes NO log line for markers or pins (tickCaseMarkers and casemarkers.cpp never call note()); the
# verdict reads the mod's own status JSON from game memory (mod.cpp, "case_markers"), the nearest thing to a log. The pictures are
# kept for the record only; nothing is judged from their pixels. The friend tag ("carries case K, L") is printed, not judged
# (it needs the dropper to be a far player icon on the other game's map, not a drawn body).
# Evidence: the mod logs, the status JSON snapshots (status-*.json) and transcripts under $EV/pins-TAG/.
set -u
CHECK=pins
HERE="$(dirname "$(readlink -f "$0")")"
# shellcheck source=lib.sh
. "$HERE/lib.sh"
[ $# -ge 2 ] || { usage "$0"; exit 2; }
WT=$1; TAG=$2
D=${PINS_DROPPER:-0}; case "$D" in 0|1) ;; *) die "PINS_DROPPER must be 0 or 1" ;; esac
O=$((1 - D))
WAIT=${PINS_WAIT:-60}
PICKUP_PAD=${PINS_PICKUP_PAD:-tap C;wait 1500;tap C;wait 2500;tap E 200;wait 3000}
MAP_PAD=${PINS_MAP_PAD:-key TAB 300;wait 1500}
MAP_CLOSE=${PINS_MAP_CLOSE:-key ESC 120;wait 300;key ESC 120;wait 300}
CHK_SLOTS=0,1   # a shared story order needs two porters on it through the server
BASELINE_ARGS=(--baseline ep1 --only autosave1)
CONFIG=$(python3 -I - "$HERE/play-config-cag.json" "${PINS_CONFIG:-}" <<'PY'
import json, sys
c = json.load(open(sys.argv[1]))
c.update(story_panel=True, story_dialogs=True, case_markers=True, player_hud=True, player_map=True)
for k, v in dict(story_finish='each', story_early_finish='ask', cutscene_skip='majority', share_story_cases=True, case_ledger=True).items():
    c.setdefault(k, v)
if sys.argv[2]: c.update(json.loads(sys.argv[2]))
print(json.dumps(c))
PY
) || { echo "pins: config merge failed" >&2; exit 2; }
UP_ARGS=(--config "$CONFIG" --server-args '--policy friends')
check_init
trap check_trap EXIT INT TERM
SHOTS=()
GRIP=('wait 1300' 'key LMB+RMB 5000' 'wait 500')   # storyledger_smoke GRIP

padseq() { local slot=$1 lines; IFS=';' read -ra lines <<<"$2"; pad "$slot" "${lines[@]}"; }
take_shot() {   # take_shot SLOT NAME: a picture; recorded in SHOTS, failing when none or an empty (tiny) file
  local p
  if p=$(shot "$1" "$2") && [ "$(stat -c %s "$p")" -gt 20000 ]; then SHOTS+=("$p"); pass "picture $2: $p"; return 0; fi
  fail "picture $2 not made or empty (${p:-no path})"; return 1
}

# cm_status SLOT NAME: the mod's `case_markers` status object of that game, from the mod_status export through the Windows reader
# (group_play_read.py PID status CREATED_HEX, as the kit's python smokes do); saved to $OUT/status-NAME.json; prints it ('' on failure).
cm_status() {
  local slot=$1 rf out
  rf="$EV/run-$LAUNCH.json"; [ "$slot" = 0 ] || rf="$EV/run-$LAUNCH-s$slot.json"
  out=$(python3 -I - "$rf" <<'PY'
import json, sys
r = json.load(open(sys.argv[1])); print(r['pid'], '%x' % r['created'])
PY
) || return 0
  local pid created; read -r pid created <<<"$out"
  timeout 100 "$WINPY" -I "$(wslpath -w "$T/group_play_read.py")" "$pid" status "$created" 2>>"$OUT/send.log" \
    | python3 -I -c 'import json,sys
try: d=json.load(sys.stdin)
except ValueError: sys.exit(0)
print(json.dumps((d.get("status") or {}).get("case_markers", {})))' | tee "$OUT/status-$2.json"
}
# cm_field JSON PYEXPR: evaluate PYEXPR with d = the parsed JSON ('' when empty).
cm_field() { [ -n "$1" ] || return 0; python3 -I -c 'import json,sys; d=json.loads(sys.argv[1]); print(eval(sys.argv[2]))' "$1" "$2"; }
# cm_wait SLOT NAME PYEXPR SECS: poll the status until PYEXPR (over d) is true; prints the last JSON; returns 1 at the timeout.
cm_wait() {
  local end=$((SECONDS + $4)) js=
  while :; do
    js=$(cm_status "$1" "$2")
    if [ -n "$js" ] && [ "$(cm_field "$js" "$3")" = True ]; then echo "$js"; return 0; fi
    [ "$SECONDS" -lt "$end" ] || { echo "$js"; return 1; }
    sleep 4
  done
}

trio_up
for s in 0 1; do send "$s" godmode on | tail -1 | cut -c1-160; done
wake "$D"; wake "$O"; sleep 3

# shared_order: game D's STORYSTATE document holds an order with "shared":true and another player (cards.sh); up to 120 s
shared_order() {
  local mark i line
  for ((i = 0; i < 24; i++)); do
    mark=$(logsize "$D")
    timeout 60 python3 -B "$KIT/ds.py" "$D" "$LAUNCH" cmd puppet.storyview print 1 >> "$OUT/send.log" 2>&1
    sleep 3
    line=$(logfrom "$D" "$mark" | grep '^STORYSTATE {' | tail -1)
    if [ -n "$line" ] && python3 -I -c 'import json,sys
d=json.loads(sys.argv[1][len("STORYSTATE "):])
sys.exit(0 if len(d.get("players",[]))>=1 and any(o.get("shared") for o in d.get("orders",[])) else 1)' "$line"; then
      echo "$line" | cut -c1-600; return 0
    fi
    sleep 2
  done
  echo "last STORYSTATE: ${line:0:400}"
  return 1
}
say "waiting for the order to be shared (two players on it)"
expect "game $D shows a shared story order with another player" shared_order

# 0. before: the case markers are on in game O and show nothing on the ground (the order's cases are all carried)
sleep 20   # the ledger gives the order's cases to one game within about 40 s (storyledger)
BEFORE=$(cm_status "$O" before)
say "game $O case_markers before the drop: ${BEFORE:-no status}"
expect "case_markers on in game $O (status says on, ledger ready)" [ "$(cm_field "$BEFORE" "d.get('on')")" = True ]
BM=$(cm_field "$BEFORE" "len(d['marks'])"); BP=$(cm_field "$BEFORE" "len(d['pins'])")
say "before: ${BM:-?} marks, ${BP:-?} pins in game $O (informational: a case lying on the ground already would show here)"

# 1. the drop: grip, 3.2 s later the lab verb puts the top case of the back in the right hand, which drops when the grip ends
MARK_D=$(logsize "$D"); MARK_O=$(logsize "$O")
DROPPED=0
for attempt in 1 2 3; do
  wake "$D"; sleep 2
  say "drop attempt $attempt in game $D"
  pad "$D" "${GRIP[@]}" &
  GRIPPID=$!
  sleep 3.2
  timeout 60 python3 -B "$KIT/ds.py" "$D" "$LAUNCH" cmd puppet.cargo hand 7 >> "$OUT/send.log" 2>&1
  wait "$GRIPPID"
  sleep 6
  if logfrom "$D" "$MARK_D" | grep -aEq '^CASES put u[0-9a-f]+\.[0-9]+ '; then DROPPED=1; break; fi
done
logfrom "$D" "$MARK_D" > "$OUT/s$D-after-drop.log"
expect "ledger: game $D put a case (CASES put uMISSION.UNIT; $attempt attempt(s))" [ "$DROPPED" = 1 ]
grep -aE '^CASES (put|take|delete)' "$OUT/s$D-after-drop.log" | tail -4 | cut -c1-200
if [ "$DROPPED" != 1 ]; then
  say "no case was set down in game $D (PINS_DROPPER=$O if the other game carries the order's cases); stopping"
  save_logs; down_once; crash_check; echo "---- pictures ----"; printf '%s\n' "${SHOTS[@]}"; verdict; exit
fi

# 2. the ledger reports the case on the ground in game O: its copy is created (CASES create ... (unit of its order)); and the markers
say "waiting up to ${WAIT}s for game $O to show one ground case"
AFTER=$(cm_wait "$O" ground "len(d['marks'])>=1 and len(d['pins'])>=1" "$WAIT"); GOT=$?
logfrom "$O" "$MARK_O" > "$OUT/s$O-after-drop.log"
echo "---- ledger lines in game $O since the drop ----"
grep -aE '^CASES (create|move|arrive)' "$OUT/s$O-after-drop.log" | tail -6 | cut -c1-240
expect "ledger: game $O created the ground case (CASES create uMISSION.UNIT ... (unit of its order))" \
  grep -aEq '^CASES create u[0-9a-f]+\.[0-9]+ item [0-9]+ at .*\(unit of its order\)' "$OUT/s$O-after-drop.log"
say "game $O case_markers after the drop: ${AFTER:-no status}"
one_each() { [ "$GOT" = 0 ] && [ "$(cm_field "$AFTER" "len(d['marks'])==1 and len(d['pins'])==1")" = True ]; }
expect "game $O shows exactly one HUD mark and one map pin" one_each
MLABEL=$(cm_field "$AFTER" "d['marks'][0]['label'] if d['marks'] else ''"); PLABEL=$(cm_field "$AFTER" "d['pins'][0]['label'] if d['pins'] else ''")
say "mark label: '$MLABEL'   pin label: '$PLABEL'"
expect "mark label is 'Case K ... dropped by NAME' (was '$MLABEL')" grep -Eq '^Case [0-9]+ .{1,3} dropped by .' <<<"$MLABEL"
expect "pin label is 'Order N case K (ground)' (was '$PLABEL')" grep -Eq '^Order [0-9a-fA-F]+ case [0-9]+ \(ground\)$' <<<"$PLABEL"
expect "mark and pin are the same case: the case numbers agree and the places are within 3 m" \
  [ "$(cm_field "$AFTER" "bool(d['marks'] and d['pins']) and d['marks'][0]['label'].split()[1]==d['pins'][0]['label'].split()[3] and sum((a-b)**2 for a,b in zip(d['marks'][0]['at'],d['pins'][0]['at']))<9")" = True ]
echo "friends (informational, a carried case on a friend's marker):"; cm_field "$AFTER" "d.get('friends')"
CASEAT=$(cm_field "$AFTER" "' '.join('%.2f'%v for v in d['marks'][0]['at']) if d['marks'] else ''")

# 3. pictures in game O: the HUD, then the map (TAB), closed again with ESC
take_shot "$O" hud
padseq "$O" "$MAP_PAD"; sleep 2
take_shot "$O" map
padseq "$O" "$MAP_CLOSE"; sleep 2
for _ in 1 2 3 4 5; do case "$(ui_state "$O")" in 'UI state: gameplay'*) break ;; esac; pad "$O" 'tap ESC' 'wait 1500'; done
logfrom "$O" "$MARK_O" | grep -a '^MAP open:' | tail -2 | cut -c1-200   # the map half of the mod saw the map open (no pin count in it)

# 4. the dropper picks the case up again: placed 0.9 m from it (four sides tried), E; then the pin and the mark go from game O
if [ "${PINS_SKIP_PICKUP:-0}" = 1 ] || [ -z "$CASEAT" ]; then
  say "pick-up skipped (PINS_SKIP_PICKUP=${PINS_SKIP_PICKUP:-0}, case place '${CASEAT:-unknown}'); the pin-removed checks are not run"
else
  read -r CX CY CZ <<<"$CASEAT"
  MARK_D2=$(logsize "$D"); MARK_O2=$(logsize "$O"); GONE=0
  SIDES=("-0.9 0 0" "0.9 0 180" "0 -0.9 90" "0 0.9 270")
  for side in "${SIDES[@]}"; do
    read -r dx dy hd <<<"$side"
    say "game $D placed beside the case ($dx $dy, heading $hd), then E"
    send "$D" puppet.ride place "$(awk -v a="$CX" -v b="$dx" 'BEGIN{printf "%.2f", a+b}')" "$(awk -v a="$CY" -v b="$dy" 'BEGIN{printf "%.2f", a+b}')" "$CZ" "$hd" | tail -1 | cut -c1-160
    sleep 4
    padseq "$D" "$PICKUP_PAD"
    pad "$D" 'key S 1800' 'wait 500'   # a pick-up is reported once the porter walks on (storyledger)
    if logfrom "$D" "$MARK_D2" | grep -aq '^CASES picked up record'; then GONE=1; break; fi
  done
  logfrom "$D" "$MARK_D2" > "$OUT/s$D-after-pickup.log"
  expect "game $D picked the case up (CASES picked up record)" [ "$GONE" = 1 ]
  grep -aE '^CASES (picked up|take|delete)' "$OUT/s$D-after-pickup.log" | tail -4 | cut -c1-200
  say "waiting up to ${WAIT}s for the pin to go from game $O"
  FINAL=$(cm_wait "$O" removed "len(d['marks'])==0 and len(d['pins'])==0" "$WAIT"); RC=$?
  logfrom "$O" "$MARK_O2" > "$OUT/s$O-after-pickup.log"
  say "game $O case_markers after the pick-up: ${FINAL:-no status}"
  expect "the map pin and the HUD mark are gone from game $O after the pick-up" [ "$RC" = 0 ]
  echo "friends after the pick-up (informational, the dropper carries the case again):"; cm_field "$FINAL" "d.get('friends')"
fi

# The mod's own CASEMARK lines (dev/caselog and later): judged when present, otherwise the status reads above stand alone.
CM=$(logfrom "$O" 0 | grep -a '^CASEMARK' | cut -c1-220)
if [ -n "$CM" ]; then echo "---- CASEMARK lines of game $O ----"; echo "$CM"
  expect "game $O logged the pin added with its label (CASEMARK pin added ... (ground))" grep -q '^CASEMARK pin added [0-9a-f]* "Order .* case [0-9]* (ground)"' <<<"$CM"
  expect "game $O logged a marked case (CASEMARK marks 1: \"Case K ...\")" grep -q '^CASEMARK marks 1: "Case [0-9]' <<<"$CM"
else say "no CASEMARK lines in game $O (a mod without the case-marker log lines)"; fi

save_logs
down_once
crash_check
echo "---- pictures ----"
printf '%s\n' "${SHOTS[@]}"
verdict
