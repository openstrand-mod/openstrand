#!/bin/bash
# Stop start2.sh TAG: both copies, restore mod.json, saves compare, verify, crash records.
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
tag=$1; cd $DS_LAB
for s in 1 0; do timeout 300 python3 -B $T/ds.py $s $tag stop | tail -c 120; echo; done
for s in 0 1; do M=$SLOTS/s$s/redirect-data/mod; cp $EV/$tag-s$s-mod.json.orig $M/mod.json; done; echo "mod.json restored"
python3 -B snapshot_saves.py --compare $SAVE_BEFORE --settle-seconds 0 | grep -E '"ok"' | head -1
for s in 0 1; do python3 -B prepare_instances.py --verify $SLOTS/s$s --peer-instance $SLOTS/s$((1-s)) >/dev/null 2>&1; echo "verify s$s $?"; done
for s in 0 1; do c=$(ls -t $SLOTS/s$s/redirect-data/crash-*.log | head -1); echo "s$s $(basename $c): $(iconv -f UTF-16LE -t UTF-8 $c | grep -c -E '^CRASH\b|^HANG\b') fault/hang records"; done
