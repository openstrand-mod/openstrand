#!/bin/bash
# part_scan.sh TAG : own body walking (walk-loop replay); reference frame with parts 0-25 off; then 0-19 on, 20-25 off;
# baseline 8 frames; then each of 20..25 on alone for 8 frames (2 s apart) and off again. Prints scores per frame.
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
L=$EV; tag=$1; cd $DS_LAB
DS_BACKGROUND_FPS=0 timeout 1000 python3 -B $T/solo.py $tag start --unattended --replay $L/walk-loop.jsonl 2>&1 | grep -E "AUTO in|double:"
python3 -B $T/ds.py 0 $tag double own
timeout 30 bash -c "until python3 -B $T/ds.py 0 $tag log 20 | grep -q 'made and parked'; do sleep 0.5; done"; sleep 3
p(){ $T/cargo_cmd.sh $tag part $(( $1*2+$2 )) >/dev/null; }
for i in $(seq 0 25); do p $i 0; done; sleep 2; python3 -B $T/ds.py 0 $tag shot ref >/dev/null
for i in $(seq 0 19); do p $i 1; done; sleep 2
frames(){ local s=""; for k in $(seq 1 8); do python3 -B $T/ds.py 0 $tag shot f >/dev/null; s="$s $($T/linediff $L/$tag-ref.png $L/$tag-f.png | cut -d' ' -f1)"; sleep 1.2; done; echo "$1:$s"; }
frames base
for c in 20 21 22 23 24 25; do p $c 1; sleep 1; frames "part$c"; p $c 0; sleep 1; done
frames base-end
timeout 600 python3 -B $T/solo.py $tag stop 2>&1 | tail -3
