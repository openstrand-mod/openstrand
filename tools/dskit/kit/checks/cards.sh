#!/bin/bash
# cards: two games (the cards need a shared order). Screenshots of a terminal's delivery page and of a story cutscene (one game, Episode 1 baseline `--only autosave1`,
# where order 1 is under way and the porter can be placed at its terminal). the trio (TRIO_SLOTS=0) is
# always brought down at the end (trap). The pictures are kept for the record: nothing is judged from their pixels, only that
# they were made, are not empty, and that the mod's own UI line said Cutscene when the second one was taken.
#
# Usage: cards.sh WT TAG
#   WT   the mod worktree to deploy, e.g. a worktree of the OpenStrand checkout
#   TAG  a new run tag, letters and digits (tags cannot be reused); the game's launch tag is TAGa
# Environment: the kit settings (dsconfig.py), or KITENV=file to source before the run.
#   CARDS_CONFIG   optional JSON object merged over the config (play-config-cag.json + story_panel, story_dialogs,
#                  story_card_terminal, story_card_cutscene, all true)
#   CARDS_STANCE   "X Y Z HEADING" of the terminal stance (default "-128.13 -330.06 131.2 266", the cutvote/storycases value); WALKED to
#                  with walkto.py (facing 90-HEADING), never placed
#   CARDS_OPEN_PAD pad lines (';' separated) that open the terminal: default "tap C;wait 800;tap C;wait 800;key F 2000;wait 3500",
#                  tried up to 3 times until the UI state names TerminalOperation
#   CARDS_PAGE_PAD pad lines that go to the delivery page: default "tap DOWN;wait 500;tap ENTER;wait 2500"
#   CARDS_SCENE_PAD pad lines pressed (up to CARDS_PRESSES, 3) to start the cutscene: default "key ENTER 1500;wait 3500"
#   CARDS_SCENE_WAIT (240) seconds to wait for a cutscene UI line      CARDS_MANUAL=1  pause for you at each manual step
# Two games (TRIO_SLOTS=0,1), both ep1 autosave1: order 1 is shared through the server; game 1 idles. PASS: a shared order seen in game 0's STORYSTATE,
# `STORYPANEL cards` with hand=shown, vote=shown when both games entered the same cutscene, both pictures made, no crash records or files.
# Prints the picture paths (under $EV, named TAGa-NAME.png). Evidence: the mod log and transcripts under $EV/cards-TAG/.
set -u
CHECK=cards
HERE="$(dirname "$(readlink -f "$0")")"
# shellcheck source=lib.sh
. "$HERE/lib.sh"
[ $# -ge 2 ] || { usage "$0"; exit 2; }
WT=$1; TAG=$2
STANCE=${CARDS_STANCE:--128.13 -330.06 131.2 266}
OPEN_PAD=${CARDS_OPEN_PAD:-tap C;wait 800;tap C;wait 800;key F 2000;wait 3500}
PAGE_PAD=${CARDS_PAGE_PAD:-tap DOWN;wait 500;tap ENTER;wait 2500}
SCENE_PAD=${CARDS_SCENE_PAD:-key ENTER 1500;wait 3500}
PRESSES=${CARDS_PRESSES:-3}; SCENE_WAIT=${CARDS_SCENE_WAIT:-240}
CHK_SLOTS=0,1   # two games: the cards need a SHARED story order (two porters on order 1 through the server)
BASELINE_ARGS=(--baseline ep1 --only autosave1)
# the play config plus the story panel and cards (the base config has no story_panel key)
CONFIG=$(python3 -I - "$HERE/play-config-cag.json" "${CARDS_CONFIG:-}" <<'PY'
import json, sys
c = json.load(open(sys.argv[1]))
c.update(story_panel=True, story_dialogs=True, story_card_terminal=True, story_card_cutscene=True)
for k, v in dict(story_finish='each', story_early_finish='ask', cutscene_skip='majority', share_story_cases=True, case_ledger=True).items():
    c.setdefault(k, v)
if sys.argv[2]: c.update(json.loads(sys.argv[2]))
print(json.dumps(c))
PY
) || { echo "cards: config merge failed" >&2; exit 2; }
UP_ARGS=(--config "$CONFIG" --server-args '--policy friends')
check_init
trap check_trap EXIT INT TERM
SHOTS=()

manual() { [ "${CARDS_MANUAL:-0}" = 1 ] || return 0; echo "MANUAL STEP: $1 then press Enter here."; read -r _ < /dev/tty; }
padseq() { local lines; IFS=';' read -ra lines <<<"$1"; pad 0 "${lines[@]}"; }
take_shot() {   # take_shot NAME: a picture; recorded in SHOTS, failing when none or an empty (tiny) file
  local p
  if p=$(shot 0 "$1") && [ "$(stat -c %s "$p")" -gt 20000 ]; then SHOTS+=("$p"); pass "picture $1: $p"; return 0; fi
  fail "picture $1 not made or empty (${p:-no path})"; return 1
}
# A real scene: the mod's CUTSCENE entered line, or a real cutscene flag (every terminal menu also carries the plain Cutscene flag).
in_cutscene() { logfrom 0 "$1" | grep -Eq '^CUTSCENE [0-9a-f]+ entered|flags=[^ ]*(Movie|InGameCutscene|InGameActing|HeavyCutscene)'; }
# The mod's cards line: hand=shown / vote=shown since storycards2 (hand_shown=1 / vote_shown=1 before).
HAND_RE='^STORYPANEL cards .*(hand=shown|hand_shown=1)'; VOTE_RE='^STORYPANEL cards .*(vote=shown|vote_(shown|scene)=1)'

trio_up
for s in 0 1; do send "$s" godmode on | tail -1 | cut -c1-160; done
read -r SX SY _ SH <<<"$STANCE"
FACE=$(awk -v h="$SH" 'BEGIN{f=(90-h)%360; if(f<0)f+=360; printf "%.1f", f}')
wake 0; sleep 3   # trio_up woke both; game 1 stays idle near the start, online and on the order

# shared_order: game 0's STORYSTATE document (puppet.storyview print 1) holds an order with "shared":true and another player; up to 120 s
shared_order() {
  local mark i line
  for ((i = 0; i < 24; i++)); do
    mark=$(logsize 0)
    timeout 60 python3 -B "$KIT/ds.py" 0 "$LAUNCH" cmd puppet.storyview print 1 >> "$OUT/send.log" 2>&1
    sleep 3
    line=$(logfrom 0 "$mark" | grep '^STORYSTATE {' | tail -1)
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
expect "game 0 shows a shared story order with another player" shared_order

# open_terminal: walked (never placed), woken, F held; verified by the UI state naming TerminalOperation; up to 3 tries
open_terminal() {
  local i st
  for i in 1 2 3; do
    say "walk to the stance $SX $SY facing $FACE (try $i)"
    timeout 240 python3 -B "$KIT/walkto.py" 0 "$LAUNCH" "$SX" "$SY" 0.4 "$FACE" 2>&1 | tail -1 | tee -a "$OUT/send.log"; sleep 2
    padseq "$OPEN_PAD"
    st=$(ui_state 0); say "$st"
    if [[ "$st" == *TerminalOperation* ]]; then return 0; fi
    for _ in 1 2 3 4 5; do case "$(ui_state 0)" in 'UI state: gameplay'*) break ;; esac; pad 0 'tap ESC' 'wait 1500'; done
  done
  return 1
}

# 1. the terminal's delivery page
manual "open the terminal in game 0 yourself if you prefer (CARDS_MANUAL=1 skips the script's opening)"
if [ "${CARDS_MANUAL:-0}" = 1 ]; then OPENED=1; else open_terminal && OPENED=1 || OPENED=0; fi
expect "terminal open (UI state names TerminalOperation)" [ "$OPENED" = 1 ]
logfrom 0 0 | grep '^STORYPANEL cards' | tail -2 | cut -c1-220
padseq "$PAGE_PAD"
manual "show the delivery page in game 0"
logfrom 0 0 | grep '^STORYPANEL cards terminal=' | tail -1 | cut -c1-220
for _ in $(seq 20); do logfrom 0 0 | grep -Eq "$HAND_RE" && break; sleep 1; done   # the hand card shown, or 20 s
take_shot delivery
UIMARK=$(logsize 0)
logfrom 0 0 | grep -E '^UI .*page=' | tail -2 | cut -c1-200   # the page the mod saw, informational

# 2. a cutscene: confirm presses (the hand-in's chain, cutvote) until the mod's UI line says Cutscene
manual "start the cutscene in game 0 (hand in the order), or let the script press confirm"
n=0; seen=0; end=$((SECONDS + SCENE_WAIT))
while [ "$SECONDS" -lt "$end" ]; do
  if in_cutscene "$UIMARK" || logfrom 0 0 | grep -Eq "$VOTE_RE"; then seen=1; break; fi
  if [ "$n" -lt "$PRESSES" ] && [ "${CARDS_MANUAL:-0}" != 1 ]; then n=$((n + 1)); say "confirm press $n"; padseq "$SCENE_PAD"; fi
  sleep 5
done
LASTFLAGS=$(logfrom 0 "$UIMARK" | grep -oE 'flags=[^ ]+' | tail -1); say "last UI flags seen: ${LASTFLAGS:-none}"
expect "a story cutscene in game 0 (CUTSCENE entered, a real cutscene flag or the vote card; waited up to ${SCENE_WAIT}s, $n confirm presses)" [ "$seen" = 1 ]
sleep 3
take_shot cutscene1
sleep 5
take_shot cutscene2
logfrom 0 "$UIMARK" | grep -E 'flags=[^ ]*Cutscene|^CUTSCENE|^CUTVOTE' | tail -6 | cut -c1-220

echo "---- STORYPANEL cards lines (game 0, then game 1) ----"
for s in 0 1; do echo "s$s:"; logfrom "$s" 0 | grep '^STORYPANEL cards' | cut -c1-220; done
LOG0=$(modlog 0)
expect "a STORYPANEL cards line has hand=shown" grep -aEq "$HAND_RE" "$LOG0"
# The vote card counts only a scene two or more players are in (the mod's tally.total>1): required when game 1 entered the same
# cutscene as game 0, otherwise its hidden reason is shown for information (one player in the scene: no vote, by design).
LOG1=$(modlog 1); SHARED=$(comm -12 <(grep -aoE '^CUTSCENE [0-9a-f]+ entered' "$LOG0" | sort -u) <(grep -aoE '^CUTSCENE [0-9a-f]+ entered' "$LOG1" | sort -u) | head -1)
if [ -n "$SHARED" ]; then expect "vote card shown in a scene both games entered ($SHARED)" grep -aEq "$VOTE_RE" "$LOG0"
else say "vote card not required: game 1 entered no cutscene game 0 did (one player in the scene); last reason: $(grep -aoE '^STORYPANEL cards .* vote=[^ ]+' "$LOG0" | tail -1 | grep -oE 'vote=[^ ]+')"; fi

save_logs
down_once
crash_check
echo "---- pictures ----"
printf '%s\n' "${SHOTS[@]}"
verdict
