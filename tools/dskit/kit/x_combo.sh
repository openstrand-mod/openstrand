#!/bin/bash
# x_combo.sh TAG : s0 as guest with join_at_host + carry_visual; coop-partner as host 600 m away carrying cargo;
# then map markers on, a ping, partner stop (marker removed). No input. Restores mod.json afterwards.
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
L=$EV; tag=$1; M=$SLOTS/s0/redirect-data/mod
P=$L/coop-partner-head.exe; DS=$DS_LAB
cp $M/mod.json $L/$tag-mod.json.orig
python3 - "$M/mod.json" <<'PY'
import json,sys;p=sys.argv[1];c=json.load(open(p));c.update(role='guest',join_at_host=True,carry_visual=True);import os;c.update(json.loads(os.environ.get('MODJSON_EXTRA','{}')));open(p,'w').write(json.dumps(c))
PY
cd $DS
DS_BACKGROUND_FPS=0 python3 -B $T/ds.py 0 $tag launch | tail -c 200; echo
python3 -B $T/ds.py 0 $tag wait "POSE available" 240 | tail -1
python3 -B $T/ds.py 0 $tag double peer
session=$(python3 -c "import json;print(json.load(open('$M/mod.json'))['session'])")
rm -f $L/$tag-partner.stop
(cd /mnt/c && $P --slot 1 --peer-slot 0 --role host --session $session --seconds 400 --stop $(wslpath -w $L/$tag-partner.stop) --follow --offset 600 0 0 --carry 125983117:1:2 > $L/$tag-partner.log 2>&1 &)
sleep 30
python3 -B $T/ds.py 0 $tag cmd puppet.marker on; sleep 8
python3 -B $T/ds.py 0 $tag shot m1 >/dev/null
python3 -B $T/ds.py 0 $tag cmd puppet.marker ping; sleep 6
touch $L/$tag-partner.stop; sleep 10
st=$(/mnt/c/Windows/System32/tasklist.exe /FI "PID eq $(python3 -c "import json;print(json.load(open('$L/run-$tag.json'))['pid'])")" /V /FO LIST | grep Status | awk '{print $2,$3}'); echo "STATUS: $st"
python3 -B $T/ds.py 0 $tag log 400 | grep -E "HANDSHAKE|PROGRESS|JOIN|CARRY|MARKER|STALL|ENV|unknown config" | cut -c1-200
grep -E "CARRY|carry|HANDSHAKE|refused" $L/$tag-partner.log | head -8 | cut -c1-200
timeout 600 python3 -B $T/solo.py $tag stop 2>&1 | tail -3
cp $L/$tag-mod.json.orig $M/mod.json && echo "mod.json restored"
