#!/bin/bash
# Play config (partner own + gear, no commands) on s0 with the stand-in ahead, then Return to Title and continue.
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
tag=$1; cd $DS_LAB
M=$SLOTS/s0/redirect-data/mod; cp $M/mod.json $EV/$tag-mod.json.orig
python3 -c "import json;p='$M/mod.json';c=json.load(open(p));c.update(partner='own',partner_gear=True);open(p,'w').write(json.dumps(c))"
D="python3 -B $T/ds.py 0 $tag"
DS_EXTRA_ENV=COOP_CRASH_RECORD=2 $D launch | tail -c 60; echo
$D wait "POSE available" 240 | tail -1
session=$(python3 -c "import json;print(json.load(open('$M/mod.json'))['session'])"); rm -f $EV/$tag-partner.stop
(cd /mnt/c && $W/mod/build/coop-partner.exe --slot 1 --peer-slot 0 --role client --session $session --seconds 1200 --stop $(wslpath -w $EV/$tag-partner.stop) --follow --offset -3.3 0 -2.3 > $EV/$tag-partner.log 2>&1 &)
sleep 25; $D shot before | tail -1 | grep -o '/home.*png'
echo "== before"; $D log 200 | grep -E "DOUBLE start|own body|GEAR [0-9]|\"acquired\"" | cut -c1-120
$D keys tap:ESC wait:2000 tap:DOWN:200 wait:800 tap:ENTER:200 wait:1500 tap:DOWN:200 wait:600 tap:DOWN:200 wait:600 tap:ENTER:200 wait:2000 | tail -1
$D shot confirm | tail -1 | grep -o '/home.*png'
