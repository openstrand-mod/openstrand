#!/bin/bash
# own_try.sh TAG CMD... : launch s0 with the partner replaying a walk, send double commands in order (e.g. still own-cover),
# watch 90 s for a hang (presence log stale > 15 s or Not Responding), screenshot, stop (saves + verify).
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
L=$EV; tag=$1; shift
cd $DS_LAB
DS_BACKGROUND_FPS=0 timeout 1000 python3 -B $T/solo.py $tag start --unattended --replay $L/walk-ahead.jsonl 2>&1 | grep -E "AUTO in|double:"
for c in "$@"; do python3 -B $T/ds.py 0 $tag double $c; sleep 2; done
pid=$(python3 -c "import json;print(json.load(open('$L/run-$tag.json'))['pid'])")
hung=no
for i in $(seq 1 9); do
  sleep 10
  f=$(ls $SLOTS/s0/redirect-data/mod/presence-$pid-*.jsonl); age=$(( $(date +%s) - $(stat -c %Y $f) ))
  st=$(/mnt/c/Windows/System32/tasklist.exe /FI "PID eq $pid" /V /FO LIST | grep Status | awk '{print $2,$3}')
  [ $i -le 2 ] && python3 -B $T/ds.py 0 $tag shot try$i >/dev/null
  if [ $age -gt 15 ] || [ "$st" = "Not Responding" ]; then hung="yes after $((i*10)) s (log age $age, $st)"; break; fi
done
echo "HUNG: $hung"
python3 -B $T/ds.py 0 $tag log 30 | grep -E "BODY|STALL|\"acquired\"|\"released\"" | cut -c1-110
timeout 600 python3 -B $T/solo.py $tag stop 2>&1 | tail -3
