#!/bin/bash
# c11 (world-cargo P2): a ground case a MULE takes keeps its record when the MULE delivers it to its post (two games, ep3-28h,
# the Lake Knot camp). the trio (TRIO_SLOTS=0,1) is always brought down at the end (trap).
#
# Usage: c11.sh WT TAG
#   WT   the mod worktree to deploy;  TAG  a new run tag (letters and digits); launch tags TAGa (s0) and TAGa-s1
# Environment: the kit settings (dsconfig.py), or KITENV=file to source before the run.
#   C11_CAMP "1400 175 140"  where both porters go      C11_RADIUS (80)  census radius
#   C11_WAIT (480)  seconds to follow the record         C11_STEP (20)   seconds between reads
#   C11_SIDE (40)  metres west of the camp where game 0 waits after the gather (MULEs go home when the porter is not on them)
# Steps: deploy, up, godmode, wake, both to the camp; game 0: `wcargo mule near R` (a MULE's uuid), `wcargo census used near R`
# (a ground record: loc=1 carrier=0, the nearest to that MULE); `wcargo gather UUID INDEX` (C8's native take onto the MULE);
# game 0 steps aside; every STEP s `wcargo census used near R` follows that handle (loc, carrier, cid, at) and `wcargo posts`
# lists the post rows of its hash in both games; the ledger's CASES lines of game 0 are kept.
# PASS: the gather put it on the MULE (loc 2 carrier 8, same handle); within WAIT the same handle is on a post (carrier 9); game 1
# shows no new post record of that hash (another account's shelf); no crash records or files.
# Not delivered within WAIT (still carrier 8) is a FAIL that says so: the MULE's errand, not the record, is then the open question.
set -u
CHECK=c11
HERE="$(dirname "$(readlink -f "$0")")"
# shellcheck source=lib.sh
. "$HERE/lib.sh"
[ $# -ge 2 ] || { usage "$0"; exit 2; }
WT=$1; TAG=$2
CAMP=${C11_CAMP:-1400 175 140}; RADIUS=${C11_RADIUS:-80}; WAIT=${C11_WAIT:-480}; STEP=${C11_STEP:-20}; SIDE=${C11_SIDE:-40}
CHK_SLOTS=0,1
BASELINE_ARGS=(--baseline ep3-28h)
UP_ARGS=(--config "$(cat "$HERE/play-config-cag.json")" --server-args '--policy friends')
check_init
trap check_trap EXIT INT TERM

field_of() { awk -v k="$1" '{for(i=1;i<=NF;i++) if(index($i,k"=")==1){print substr($i,length(k)+2); exit}}'; }   # field_of KEY < line
row_of() { send 0 wcargo census used near "$RADIUS" | grep 'row=rec ' | grep -- " handle=$1 " | head -1; }          # row_of HANDLE
post_count() { send "$1" wcargo posts near "$RADIUS" | grep 'row=post ' | grep -c -- " hash=$2 "; }                 # post_count SLOT HASH

trio_up
for s in 0 1; do send "$s" godmode on | tail -1 | cut -c1-160; done
# shellcheck disable=SC2086
for s in 0 1; do go_to "$s" $CAMP 3 || fail "s$s could not reach the camp (puppet.ride goto never said done)"; done
sleep 20

send 0 wcargo mule near "$RADIUS" > "$OUT/mule-near.txt"
MROW=$(grep 'row=mule ' "$OUT/mule-near.txt" | head -1)
UUID=$(field_of uuid <<<"$MROW"); MAT=$(field_of at <<<"$MROW")
[ -n "$UUID" ] || { fail "no MULE within $RADIUS m (see $OUT/mule-near.txt)"; exit 1; }
send 0 wcargo census used near "$RADIUS" > "$OUT/census-before.txt"
# the ground record (loc 1, carrier 0) nearest to that MULE
read -r IDX HANDLE HASH < <(awk -v m="$MAT" 'BEGIN{split(m,c,",")} /row=rec / && / loc=1 / && / carrier=0 /{
    i="";h="";x="";a="";for(k=1;k<=NF;k++){if($k~/^i=/)i=substr($k,3);if($k~/^handle=/)h=substr($k,8);if($k~/^hash=/)x=substr($k,6);if($k~/^at=/)a=substr($k,4)}
    split(a,p,",");d=(p[1]-c[1])^2+(p[2]-c[2])^2+(p[3]-c[3])^2; if(best==""||d<best){best=d;out=i" "h" "x} } END{print out}' "$OUT/census-before.txt")
[ -n "${IDX:-}" ] || { fail "no ground record within $RADIUS m (see $OUT/census-before.txt)"; exit 1; }
say "MULE $UUID at $MAT; ground record i=$IDX handle=$HANDLE hash=$HASH"
B1=$(post_count 1 "$HASH")

MARK0=$(logsize 0)
send 0 wcargo gather "$UUID" "$IDX" | grep -E 'WCARGO (row=gather|refused)' | cut -c1-260 | tee "$OUT/gather.txt"
AFTER=$(grep 'row=gather .* after:' "$OUT/gather.txt")
expect "gather: on the MULE, same handle (loc=2 carrier=8 handle=$HANDLE)" \
  grep -q -- "after: handle=$HANDLE loc=2 carrier=8 " <<<"$AFTER"
# game 0 steps aside so the MULE is not chasing the porter
read -r SX SY SZ <<<"$CAMP"
send 0 puppet.ride place "$(awk -v x="$SX" -v d="$SIDE" 'BEGIN{printf "%.3f", x-d}')" "$SY" "$SZ" 0 | tail -1 | cut -c1-160

say "following handle $HANDLE for up to ${WAIT}s"
: > "$OUT/follow.txt"; ONPOST=; t=0
while [ "$t" -lt "$WAIT" ]; do
  sleep "$STEP"; t=$((t + STEP))
  R=$(row_of "$HANDLE")
  L=$(field_of loc <<<"$R"); C=$(field_of carrier <<<"$R"); A=$(field_of at <<<"$R"); CID=$(field_of cid <<<"$R")
  echo "t=$t loc=${L:-?} carrier=${C:-?} cid=${CID:-?} at=${A:-?}" | tee -a "$OUT/follow.txt"
  [ "${C:-}" = 9 ] && { ONPOST=$t; break; }
  [ -n "$R" ] || say "handle $HANDLE not in the census (deleted, or out of $RADIUS m)"
done
logfrom 0 "$MARK0" > "$OUT/s0-after-gather.log"
expect "delivered: the same handle on a post (carrier 9) after ${ONPOST:-never} s" [ -n "$ONPOST" ]
if [ -z "$ONPOST" ]; then
  N=$(send 0 wcargo posts near "$RADIUS" | grep 'row=post ' | grep -c -- " hash=$HASH ")
  say "post rows of hash $HASH in game 0 now: $N (a new handle there would mean the post made its own record)"
fi
A1=$(post_count 1 "$HASH")
expect "game 1 has no new post record of $HASH ($B1 -> $A1)" [ "$A1" -le "$B1" ]

echo "---- ledger (game 0, since the gather) ----"
grep -E '^CASES' "$OUT/s0-after-gather.log" | tail -12 | cut -c1-240
save_logs
down_once
crash_check
verdict
