#!/bin/bash
# Two copies started the way the launcher configures them (partner own + partner_gear), NO test commands:
# play2.sh TAG [WATCH_S]. auto_continue (lab-only) gets them into the world. Restores both mod.json files.
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
tag=$1; watch=${2:-90}; cd $DS_LAB
for s in 0 1; do M=$SLOTS/s$s/redirect-data/mod; cp $M/mod.json $EV/$tag-s$s-mod.json.orig
python3 - "$M/mod.json" <<'PY'
import json,sys;p=sys.argv[1];c=json.load(open(p));c.update(partner='own',partner_gear=True,partner_marker=True);open(p,'w').write(json.dumps(c))
PY
done
export DS_EXTRA_ENV=COOP_CRASH_RECORD=2 DS_BACKGROUND_FPS=0
python3 -B $T/ds.py 0 $tag launch | tail -c 120; echo
python3 -B $T/ds.py 0 $tag wait "POSE available" 240 | tail -1
python3 -B $T/ds.py 1 $tag launch | tail -c 120; echo
python3 -B $T/ds.py 1 $tag wait "POSE available" 240 | tail -1
sleep $watch
for s in 0 1; do echo "== s$s alive $(python3 -B $T/ds.py $s $tag alive)"; python3 -B $T/ds.py $s $tag log 400 | grep -E "DOUBLE start|own body|GEAR|OUTFIT|STALL|failed" | cut -c1-170 | head -12; python3 -B $T/ds.py $s $tag shot end | tail -1 | grep -o '/home.*png'; done
for s in 0 1; do L=$(python3 -B $T/ds.py $s $tag log 400); P=$(echo "$L" | grep -o '"player":"0x[0-9a-f]*"' | tail -1 | grep -o '0x[0-9a-f]*'); B=$(echo "$L" | grep -o '"double":"0x[0-9a-f]*"' | tail -1 | grep -o '0x[0-9a-f]*'); RF=$EV/run-$tag.json; [ $s = 1 ] && RF=$EV/run-$tag-s1.json; PID=$(python3 -c "import json;print(json.load(open('$RF'))['pid'])"); echo "s$s porter/body masks:"; /mnt/c/Python311/python.exe 'C:\coop\partmask.py' $PID $P $B | cut -c1-80; done
for s in 1 0; do timeout 300 python3 -B $T/ds.py $s $tag stop | tail -c 120; echo; done
for s in 0 1; do M=$SLOTS/s$s/redirect-data/mod; cp $EV/$tag-s$s-mod.json.orig $M/mod.json; done; echo "mod.json restored"
python3 -B snapshot_saves.py --compare $SAVE_BEFORE --settle-seconds 0 | grep -E '"ok"' | head -1
for s in 0 1; do python3 -B prepare_instances.py --verify $SLOTS/s$s --peer-instance $SLOTS/s$((1-s)) >/dev/null 2>&1; echo "verify s$s $?"; done
for s in 0 1; do c=$(ls -t $SLOTS/s$s/redirect-data/crash-*.log | head -1); echo "s$s $(basename $c): $(iconv -f UTF-16LE -t UTF-8 $c | grep -c -E '^CRASH\b|^HANG\b') fault/hang records"; done
