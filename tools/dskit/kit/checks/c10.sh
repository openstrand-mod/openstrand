#!/bin/bash
# c10: an item taken from a MULE post by game 0 is removed in game 1 by the case ledger (two games, ep3-28h, the Lake Knot camp).
# the trio (TRIO_SLOTS=0,1) is always brought down at the end (trap).
#
# Usage: c10.sh WT TAG [POST_X POST_Y POST_Z]
#   WT   the mod worktree to deploy, e.g. a worktree of the OpenStrand checkout
#   TAG  a new run tag, letters and digits (tags cannot be reused); the launch tags are TAGa (s0) and TAGa-s1
#   post defaults to the MULE post (construction 562, slot 19) at 1452.823 209.095 133.752 (the `wcargo posts` rows' at=)
# Environment: the kit settings (dsconfig.py), or KITENV=file to source before the run.
#   C10_CAMP "1400 175 140"  where both porters first go      C10_WAIT (60)  seconds for the ledger to reach game 1
#   C10_SIDE (30)  metres west of the post where game 1 waits    C10_MANUAL=1  pause for you to take the item by hand in game 0
#   C10_TAKE_PAD  pad lines for the take, separated by ';' (default: none, the native `wcargo take INDEX` lab verb)
# Steps: deploy, up, wake, godmode, both to the camp, `wcargo posts near R` in both (before), game 0 placed at the post
# (`puppet.ride place`) and `key E 1500` (or your manual take), the posts again in both after the wait.
# PASS: game 0 loses exactly one post record (its hash is the item), game 1 loses a record of that same hash at the same post,
# no crash records or files. The ledger lines of game 1 (CASES ...) are printed as evidence; a missing one is a warning only
# (the verdict is from process state). Evidence: both mod logs and transcripts under $EV/c10-TAG/.
set -u
CHECK=c10
HERE="$(dirname "$(readlink -f "$0")")"
# shellcheck source=lib.sh
. "$HERE/lib.sh"
[ $# -ge 2 ] || { usage "$0"; exit 2; }
WT=$1; TAG=$2; PX=${3:-1452.823}; PY=${4:-209.095}; PZ=${5:-133.752}
CAMP=${C10_CAMP:-1400 175 140}; WAIT=${C10_WAIT:-60}; SIDE=${C10_SIDE:-30}
CHK_SLOTS=0,1
BASELINE_ARGS=(--baseline ep3-28h)
UP_ARGS=(--config "$(cat "$HERE/play-config-cag.json")" --server-args '--policy friends')
check_init
trap check_trap EXIT INT TERM

# posts_at SLOT: "HASH COUNT" lines of the post records lying at the post's place (within 2 m), from `wcargo posts near 80`.
posts_at() {
  send "$1" wcargo posts near 80 | grep 'row=post ' | awk -v px="$PX" -v py="$PY" -v pz="$PZ" '{
    h=""; a="";
    for(i=1;i<=NF;i++){ if($i~/^hash=/)h=substr($i,6); if($i~/^at=/)a=substr($i,4) }
    n=split(a,c,","); if(n<3) next;
    dx=c[1]-px; dy=c[2]-py; dz=c[3]-pz; if(dx*dx+dy*dy+dz*dz<=4) cnt[h]++ }
    END{ for(h in cnt) print h, cnt[h] }' | sort
}
count_of() { awk -v h="$2" '$1==h{print $2; f=1} END{if(!f)print 0}' <<<"$1"; }   # count_of "TABLE" HASH

trio_up
for s in 0 1; do send "$s" godmode on | tail -1 | cut -c1-160; done
# shellcheck disable=SC2086
for s in 0 1; do go_to "$s" $CAMP 3 || fail "s$s could not reach the camp (puppet.ride goto never said done)"; done
sleep 20
# game 1 waits SIDE m west of the post, game 0 stands on it
send 1 puppet.ride place "$(awk -v x="$PX" -v d="$SIDE" 'BEGIN{printf "%.3f", x-d}')" "$PY" "$PZ" 0 | tail -1 | cut -c1-160
send 0 puppet.ride place "$PX" "$PY" "$PZ" 0 | tail -1 | cut -c1-160
sleep 8

BEFORE0=$(posts_at 0); BEFORE1=$(posts_at 1)
{ echo "s0 before:"; echo "$BEFORE0"; echo "s1 before:"; echo "$BEFORE1"; } | tee "$OUT/posts-before.txt"
[ -n "$BEFORE0" ] || { fail "game 0 sees no post record at $PX $PY $PZ (check the coordinates against wcargo posts rows)"; exit 1; }
[ -n "$BEFORE1" ] || fail "game 1 sees no post record at the post (its records not loaded?)"

MARK1=$(logsize 1); MARK0=$(logsize 0)
if [ "${C10_MANUAL:-0}" = 1 ]; then
  echo "MANUAL STEP: in game 0 (s0) take one item from the MULE post at $PX $PY $PZ, then press Enter here."
  read -r _ < /dev/tty
elif [ -n "${C10_TAKE_PAD:-}" ]; then
  IFS=';' read -ra TAKE <<<"$C10_TAKE_PAD"
  pad 0 "${TAKE[@]}"
else
  # The native take (lab verb `wcargo take INDEX`, dev/posttake): the first post record at the post's place, onto game 0's back.
  # Pad presses at a post took nothing: a post is a terminal-like holder, not a pickup.
  IDX=$(send 0 wcargo posts near 80 | grep 'row=post ' | awk -v px="$PX" -v py="$PY" -v pz="$PZ" '{
    i=""; a=""; for(k=1;k<=NF;k++){ if($k~/^i=/)i=substr($k,3); if($k~/^at=/)a=substr($k,4) }
    n=split(a,c,","); if(n<3||i=="") next; dx=c[1]-px; dy=c[2]-py; dz=c[3]-pz; if(dx*dx+dy*dy+dz*dz<=4){print i; exit} }')
  [ -n "$IDX" ] || { fail "no post record index at the post for wcargo take"; exit 1; }
  say "wcargo take $IDX"
  send 0 wcargo take "$IDX" | grep -E 'WCARGO (row=take|take|refused)' | cut -c1-240 | tee "$OUT/take.txt"
fi
say "waiting ${WAIT}s for the ledger"; sleep "$WAIT"

AFTER0=$(posts_at 0); AFTER1=$(posts_at 1)
{ echo "s0 after:"; echo "$AFTER0"; echo "s1 after:"; echo "$AFTER1"; } | tee "$OUT/posts-after.txt"
logfrom 0 "$MARK0" > "$OUT/s0-after-take.log"; logfrom 1 "$MARK1" > "$OUT/s1-after-take.log"

# the item: the hash whose count dropped in game 0
ITEM=
while read -r h n; do
  [ -n "$h" ] || continue
  a=$(count_of "$AFTER0" "$h"); [ "$a" -lt "$n" ] && ITEM="$ITEM $h"
done <<<"$BEFORE0"
ITEM=${ITEM# }
say "item taken in game 0 (count dropped): ${ITEM:-none}"
NITEM=$(wc -w <<<"$ITEM")
expect "game 0 lost a record of exactly one item hash (${ITEM:-none})" [ "$NITEM" = 1 ]
if [ "$NITEM" = 1 ]; then
  b1=$(count_of "$BEFORE1" "$ITEM"); a1=$(count_of "$AFTER1" "$ITEM")
  expect "game 1 removed the item ($ITEM at the post: $b1 -> $a1)" [ "$a1" -lt "$b1" ]
fi

echo "---- ledger evidence ----"
echo "s0:"; grep -E '^CASES' "$OUT/s0-after-take.log" | tail -8 | cut -c1-240
echo "s1:"; L1=$(grep -E '^CASES' "$OUT/s1-after-take.log" | tail -12 | cut -c1-240); echo "$L1"
[ -n "$L1" ] || say "WARN game 1 logged no CASES line after the take (verdict is from the post records)"

save_logs
down_once
crash_check
verdict
