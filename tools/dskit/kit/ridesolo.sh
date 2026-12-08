#!/bin/bash
# s0 in the play config with partner_vehicle; the stand-in follows and rides vehicle KIND from ON to OFF s after connecting.
# ridesolo.sh TAG KIND ON OFF [GOTO "x y z"]   (leaves the game running; stop with playstop.sh TAG)
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
tag=${1:?tag}; kind=${2:-1}; on=${3:-10}; off=${4:-40}; at=${5:-}
cd $DS_LAB
M=$SLOTS/s0/redirect-data/mod; cp "$M/mod.json" "${EV:?}/$tag-mod.json.orig"
python3 -c "import json;p='$M/mod.json';c=json.load(open(p));c.update(partner='own',partner_gear=True,partner_vehicle=True,partner_marker=True);open(p,'w').write(json.dumps(c))"
D="python3 -B $T/ds.py 0 $tag"
DS_BACKGROUND_FPS=0 DS_EXTRA_ENV=COOP_CRASH_RECORD=2 $D launch | tail -c 40; echo
$D wait "AUTO in game" 240 | tail -1; sleep 12
[ -n "$at" ] && { $D cmd puppet.ride goto $at; sleep 5; }
session=$(python3 -c "import json;print(json.load(open('$M/mod.json'))['session'])"); rm -f "${EV:?}/${tag:?}-partner.stop"
(cd /mnt/c && setsid nohup $W/mod/build/coop-partner.exe --slot 1 --peer-slot 0 --role client --session $session --seconds 1800 --stop $(wslpath -w "$EV/$tag-partner.stop") --follow --offset 5 0 0 --vehicle $kind $on $off ${SEAT:+--seat $SEAT} > "$EV/$tag-partner.log" 2>&1 < /dev/null &)
echo started
