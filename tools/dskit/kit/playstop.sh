#!/bin/bash
# Stop playsolo.sh TAG: stand-in, game, restore mod.json, crash records.
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
tag=${1:?tag}; cd $DS_LAB; M=$SLOTS/s0/redirect-data/mod
touch "${EV:?}/$tag-partner.stop"; timeout 300 python3 -B $T/ds.py 0 $tag stop | tail -c 100; echo
cp "$EV/$tag-mod.json.orig" "$M/mod.json" && echo "mod.json restored"
c=$(ls -t $SLOTS/s0/redirect-data/crash-*.log | head -1); echo "$(basename $c): $(iconv -f UTF-16LE -t UTF-8 $c | grep -c -E '^CRASH\b|^HANG\b') fault/hang records"
python3 -B prepare_instances.py --verify $SLOTS/s0 --peer-instance $SLOTS/s1 >/dev/null 2>&1; echo "verify s0 $?"
