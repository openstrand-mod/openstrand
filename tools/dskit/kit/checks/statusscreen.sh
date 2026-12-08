#!/bin/bash
# statusscreen: the mod status screen (F5) opens, turns its pages and closes; the feature health says no problem in a clean
# session (one game, ep3-28h, group play through the trio). the trio is always brought down (trap).
#
# Usage: statusscreen.sh WT TAG
#   WT   the mod worktree to deploy;  TAG  a new run tag (letters and digits); the launch tag is TAGa
# Environment: the kit settings (dsconfig.py), or KITENV=file to source before the run.
#   SS_KEY (F5)  the status key's pad name     SS_CONFIG  JSON merged over the config
# Steps: deploy, up, godmode, wake, 20 s; status before (health, status_screen); F5 x3 with a picture and a status read after
# each until it closes; F5 then Escape (closed).
# PASS: health lists features and has 0 problems (the problems are printed when not); each press turns the page (status_screen
# page index 0, 1, ... of its pages, at least 3), the press after the last closes it; Escape closes it; a picture per page; no crash records or files.
set -u
CHECK=statusscreen
HERE="$(dirname "$(readlink -f "$0")")"
# shellcheck source=lib.sh
. "$HERE/lib.sh"
[ $# -ge 2 ] || { usage "$0"; exit 2; }
WT=$1; TAG=$2; KEY=${SS_KEY:-F5}
CHK_SLOTS=0
BASELINE_ARGS=(--baseline ep3-28h)
CONFIG=$(python3 -I - "$HERE/play-config-cag.json" "${SS_CONFIG:-}" <<'PY'
import json, sys
c = json.load(open(sys.argv[1])); c.update(status_screen=True)
if sys.argv[2]: c.update(json.loads(sys.argv[2]))
print(json.dumps(c))
PY
) || { echo "statusscreen: config merge failed" >&2; exit 2; }
UP_ARGS=(--config "$CONFIG" --server-args '--policy friends')
check_init
trap check_trap EXIT INT TERM
SHOTS=()

# st SLOT NAME: the mod's whole status object (mod_status export through the Windows reader), saved to $OUT/status-NAME.json.
st() {
  local rf out pid created
  rf="$EV/run-$LAUNCH.json"; [ "$1" = 0 ] || rf="$EV/run-$LAUNCH-s$1.json"
  out=$(python3 -I -c 'import json,sys; r=json.load(open(sys.argv[1])); print(r["pid"], "%x" % r["created"])' "$rf") || return 0
  read -r pid created <<<"$out"
  timeout 100 "$WINPY" -I "$(wslpath -w "$T/group_play_read.py")" "$pid" status "$created" 2>>"$OUT/send.log" \
    | python3 -I -c 'import json,sys
try: d=json.load(sys.stdin)
except ValueError: sys.exit(0)
print(json.dumps(d.get("status") or {}))' > "$OUT/status-$2.json"
  cat "$OUT/status-$2.json"
}
field() { [ -n "$1" ] || { echo ""; return 0; }; python3 -I -c 'import json,sys; d=json.loads(sys.argv[1]); print(eval(sys.argv[2]))' "$1" "$2" 2>/dev/null; }
take_shot() {
  local p
  if p=$(shot 0 "$1") && [ "$(stat -c %s "$p")" -gt 20000 ]; then SHOTS+=("$p"); pass "picture $1: $p"; return 0; fi
  fail "picture $1 not made or empty (${p:-no path})"; return 1
}

trio_up
send 0 godmode on | tail -1 | cut -c1-160
wake 0; sleep 20

S0=$(st 0 before)
[ -n "$S0" ] || { fail "no status document from game 0"; exit 1; }
N=$(field "$S0" "len((d.get('health') or {}).get('features',{}))"); P=$(field "$S0" "(d.get('health') or {}).get('problems')")
say "health: ${N:-?} features, ${P:-?} problems"
field "$S0" "'\n'.join(k+': '+v['state']+' - '+v.get('reason','') for k,v in sorted((d.get('health') or {}).get('features',{}).items()) if v['state']!='on')"
expect "health lists the features (${N:-none})" [ "${N:-0}" -gt 0 ]
expect "no problems in a clean session (problems=${P:-?})" [ "${P:-x}" = 0 ]

# The pages: page 0 after the first press, one more each press, closed after the last (status_screen.pages of them).
PAGES=; i=0
while :; do
  pad 0 "key $KEY 150" 'wait 1200'
  S=$(st 0 "press$((i + 1))"); O=$(field "$S" "(d.get('status_screen') or {}).get('open')"); G=$(field "$S" "(d.get('status_screen') or {}).get('page')")
  [ -n "$PAGES" ] || PAGES=$(field "$S" "(d.get('status_screen') or {}).get('pages')")
  if [ "$i" -lt "${PAGES:-0}" ]; then
    field "$S" "'\\n'.join((d.get('status_screen') or {}).get('rows',[]))" | cut -c1-160
    expect "press $((i + 1)): open on page $((i + 1)) of ${PAGES:-?} (open=$O page index=$G)" [ "$O|$G" = "True|$i" ]
    take_shot "page$((i + 1))"
  else
    expect "the press after the last page (${PAGES:-?}) closes it (open=$O)" [ "$O" = False ]; break
  fi
  i=$((i + 1)); [ "$i" -le 8 ] || { fail "more than 8 pages"; break; }
done
expect "at least 3 pages: summary, problems, on (${PAGES:-none})" [ "${PAGES:-0}" -ge 3 ]

# Escape: judged from the mod's own STATUS lines (Escape also opens the game's pause menu, and the status document is not
# refreshed while the game is paused: a read once showed a stale open=True after the screen had closed).
MARKE=$(logsize 0)
pad 0 "key $KEY 150" 'wait 1000' 'key ESC 120' 'wait 1200'
st 0 escape > /dev/null
ESC_LINES=$(logfrom 0 "$MARKE" | grep -a '^STATUS ' | tr '\n' ' ')
say "STATUS lines after F5 + Escape: ${ESC_LINES:-none}"
expect "F5 then Escape: opened, then closed (${ESC_LINES:-no STATUS lines})" grep -q 'STATUS opened STATUS closed' <<<"$ESC_LINES"
pad 0 'key ESC 120' 'wait 800'   # out of the pause menu Escape opened
logfrom 0 0 | grep -aE '^(STATUS|MODSTATUS|OpenStrand:)' | tail -6 | cut -c1-200

save_logs
down_once
crash_check
echo "---- pictures ----"; printf '%s\n' "${SHOTS[@]}"
verdict
