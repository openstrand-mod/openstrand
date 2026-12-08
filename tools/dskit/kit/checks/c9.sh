#!/bin/bash
# c9: MULE loot fix does one replacement per MULE (one game, ep3-28h, the Lake Knot MULE camp). No game is
# started except through dskit's trio (TRIO_SLOTS=0), and the trio is always brought down at the end (trap).
#
# Usage: c9.sh WT TAG [CAMP_X CAMP_Y CAMP_Z]
#   WT   the mod worktree to deploy, e.g. a worktree of the OpenStrand checkout
#   TAG  a new run tag, letters and digits (tags cannot be reused); the game's launch tag is TAGa
#   camp defaults to the MULE camp near Lake Knot: 1400 175 140
# Environment: the kit settings (dsconfig.py), or KITENV=file to source before the run.
#   C9_RADIUS (120)  census/mule radius        C9_WAIT (90)  seconds to wait after the forced fix
#   C9_HASH_A (0x6171da8e)  C9_HASH_B (0x782598d)  the replacement item hashes (B when the MULE already carries A)
#   C9_AMOUNT (3)  the amount the new record must get (the ledger's amount; the mod writes it at record +0x100)
# Steps: deploy, up, wake, goto camp, `wcargo census used near R`, `wcargo mule near R`; the first MULE with a category 4
# record gets `wcargo mulefix UUID HASH AMOUNT STAMP` with a hash that differs from its own; wait 90 s; judge the log.
# PASS: exactly one `MULECARGO fix replaced` per MULE uuid (the target's included), no old item repeated for a MULE, `row=mulefix
# when=later ... records=1` for the target, no crash records or files. Evidence: the mod log and transcripts under $EV/c9-TAG/.
set -u
CHECK=c9
HERE="$(dirname "$(readlink -f "$0")")"
# shellcheck source=lib.sh
. "$HERE/lib.sh"
[ $# -ge 2 ] || { usage "$0"; exit 2; }
WT=$1; TAG=$2; CX=${3:-1400}; CY=${4:-175}; CZ=${5:-140}
RADIUS=${C9_RADIUS:-120}; WAIT=${C9_WAIT:-90}
HASH_A=${C9_HASH_A:-0x6171da8e}; HASH_B=${C9_HASH_B:-0x782598d}; AMOUNT=${C9_AMOUNT:-3}
CHK_SLOTS=0
BASELINE_ARGS=(--baseline ep3-28h)
UP_ARGS=(--config "$(cat "$HERE/play-config-cag.json")" --server-args '--policy friends')
check_init
trap check_trap EXIT INT TERM

trio_up
send 0 godmode on | tail -1 | cut -c1-160
go_to 0 "$CX" "$CY" "$CZ" 3 || fail "could not reach the camp (puppet.ride goto never said done)"
sleep 20
send 0 wcargo census used near "$RADIUS" > "$OUT/census.txt"
send 0 wcargo mule near "$RADIUS" > "$OUT/mule-near.txt"
grep -E 'row=(mule|mulecargo) ' "$OUT/mule-near.txt" | cut -c1-200

# the first MULE with a category 4 record: uuid and its item hash
UUID=; OLD=
read -r UUID OLD < <(awk '/row=mulecargo / && / cat=4 /{u="";h="";for(i=1;i<=NF;i++){if($i~/^uuid=/)u=substr($i,6);if($i~/^hash=/)h=substr($i,6)} if(u!=""){print u, h; exit}}' "$OUT/mule-near.txt")
if [ -z "$UUID" ]; then
  fail "no MULE with a category 4 record within $RADIUS m of $CX $CY $CZ (see $OUT/mule-near.txt)"
  exit 1
fi
NEW=$HASH_A; [ "$(printf '%d' "$OLD")" = "$(printf '%d' "$HASH_A")" ] && NEW=$HASH_B
say "target MULE $UUID carries $OLD; forcing $NEW"
MARK0=$(logsize 0)
send 0 wcargo mulefix "$UUID" "$NEW" "$AMOUNT" | grep -E 'MULECARGO|mulefix' | cut -c1-220
say "waiting ${WAIT}s"; sleep "$WAIT"
logfrom 0 "$MARK0" > "$OUT/after-fix.log"
send 0 wcargo mule near "$RADIUS" | grep -E 'row=(mule|mulecargo) ' > "$OUT/mule-after.txt"

echo "---- evidence (MULECARGO / mulefix lines since the fix) ----"
grep -E 'MULECARGO|row=mulefix|WCARGO mulefix' "$OUT/after-fix.log" | cut -c1-240

# replaced lines per MULE: "MULECARGO fix replaced UUID round K: item OLD -> NEW" (fields 4=uuid, 8=old item)
grep -oE 'MULECARGO fix replaced [0-9a-f]{32} round [0-9]+: item [0-9]+ -> [0-9]+' "$OUT/after-fix.log" > "$OUT/replaced.txt"
TARGET_N=$(grep -c "replaced $UUID " "$OUT/replaced.txt")
expect "target MULE $UUID: exactly one 'MULECARGO fix replaced' (saw $TARGET_N)" [ "$TARGET_N" = 1 ]
MULTI=$(awk '{c[$4]++} END{for(u in c) if(c[u]>1) printf "%s x%d ", u, c[u]}' "$OUT/replaced.txt")
expect "no MULE replaced more than once${MULTI:+ (saw: $MULTI)}" [ -z "$MULTI" ]
REPEAT=$(awk '{k=$4" "$8; c[k]++} END{for(k in c) if(c[k]>1) printf "%s x%d; ", k, c[k]}' "$OUT/replaced.txt")
expect "no old item repeated for one MULE${REPEAT:+ (saw: $REPEAT)}" [ -z "$REPEAT" ]
LATER=$(grep -E "row=mulefix when=later uuid=$UUID records=" "$OUT/after-fix.log" | tail -1)
expect "later dump says records=1 (${LATER:-no 'when=later' summary line})" grep -q "records=1\$" <<<"$LATER"
# The amount: set and read back, or the record already held it (an item whose default is AMOUNT).
# The lab's own fix (round "lab"); the ledger then restores the group's item with its own amount (another line, judged by the checks above).
AMT=$(grep -aE "MULECARGO fix amount (set m$UUID\.lab:|$UUID round lab:)" "$OUT/after-fix.log" | tail -1)
expect "amount $AMOUNT on the new record (${AMT:-no MULECARGO fix amount line})" grep -Eq "(-> ${AMOUNT}(\.0+)? \(read back|already holds ${AMOUNT}(\.0+)?;)" <<<"$AMT"
MULEAFTER=$(grep -c "row=mulecargo uuid=$UUID .* cat=4 " "$OUT/mule-after.txt")
say "census after: $MULEAFTER category 4 record(s) on the target (informational)"

save_logs
down_once
crash_check
verdict
