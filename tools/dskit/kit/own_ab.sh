#!/bin/bash
# own_ab.sh TAG MODE : s0 with the partner replaying walk-ahead, "double MODE" (e.g. own8, owna), 8 screenshots 4 s apart
# while it walks (sN), hang watch, stop (saves + verify). No input, focus only for the shots.
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
L=$EV; tag=$1; mode=$2
cd $DS_LAB
DS_BACKGROUND_FPS=0 timeout 1000 python3 -B $T/solo.py $tag start --unattended --replay ${REPLAY:-$L/walk-ahead.jsonl} 2>&1 | grep -E "AUTO in|double:"
python3 -B $T/ds.py 0 $tag double $mode; sleep 6
pid=$(python3 -c "import json;print(json.load(open('$L/run-$tag.json'))['pid'])")
for i in 1 2 3 4 5 6 7 8; do python3 -B $T/ds.py 0 $tag keys focus >/dev/null; python3 -B $T/ds.py 0 $tag shot s$i >/dev/null; sleep 4; done
st=$(/mnt/c/Windows/System32/tasklist.exe /FI "PID eq $pid" /V /FO LIST | grep Status | awk '{print $2,$3}'); echo "STATUS: $st"
d=$($WINPY -I $(wslpath -w $T/dialog.py) $pid); [ -n "$d" ] && { echo "$d" > $L/$tag-dialog.txt; echo "DIALOG saved: $L/$tag-dialog.txt"; }
python3 -B $T/ds.py 0 $tag log 60 | grep -E "BODY|STALL|PART" | cut -c1-120
timeout 600 python3 -B $T/solo.py $tag stop 2>&1 | tail -3
