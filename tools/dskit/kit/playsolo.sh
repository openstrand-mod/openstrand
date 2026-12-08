#!/bin/bash
# s0 in the play config (partner own + gear) with the stand-in ahead; prints porter and body addresses. playsolo.sh TAG
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
tag=${1:?tag}; cd $DS_LAB
M=$SLOTS/s0/redirect-data/mod; cp "$M/mod.json" "${EV:?}/$tag-mod.json.orig"
python3 -c "import json;p='$M/mod.json';c=json.load(open(p));c.update(partner='own',partner_gear=True);open(p,'w').write(json.dumps(c))"
D="python3 -B $T/ds.py 0 $tag"
DS_EXTRA_ENV=COOP_CRASH_RECORD=2 $D launch | tail -c 40; echo
$D wait "POSE available" 240 | tail -1
session=$(python3 -c "import json;print(json.load(open('$M/mod.json'))['session'])"); rm -f "${EV:?}/${tag:?}-partner.stop"
(cd /mnt/c && $W/mod/build/coop-partner.exe --slot 1 --peer-slot 0 --role client --session $session --seconds 1800 --stop $(wslpath -w "$EV/$tag-partner.stop") --follow --offset -3.3 0 -2.3 > "$EV/$tag-partner.log" 2>&1 &)
sleep 25; L=$($D log 300)
echo "P=$(echo "$L" | grep -o '"player":"0x[0-9a-f]*"' | tail -1 | grep -o '0x[0-9a-f]*') B=$(echo "$L" | grep -o 'own body 0x[0-9a-f]*' | tail -1 | grep -o '0x[0-9a-f]*') PID=$(python3 -c "import json;print(json.load(open('$EV/run-$tag.json'))['pid'])")"
