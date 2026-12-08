#!/bin/bash
# One gear experiment on slot 0: gear_x.sh TAG MASK  -> prints ALIVE/HUNG, gear log lines, screenshot path
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
tag=$1; mask=$2; cd $DS_LAB
python3 -B $T/deploy-mod.py $tag >/dev/null 2>&1 || { echo deploy failed; exit 1; }
if [ -n "$REPLAY" ]; then PARTNER_EXE=$W/mod/build/coop-partner.exe timeout 900 python3 -B $T/solo.py $tag start --unattended --replay $REPLAY >/dev/null 2>&1
else PARTNER_EXTRA="--offset -3.3 0 -2.3" PARTNER_EXE=$W/mod/build/coop-partner.exe timeout 900 python3 -B $T/solo.py $tag start --unattended >/dev/null 2>&1; fi
D="python3 -B $T/ds.py 0 $tag"
$D cmd puppet.double own; sleep 12; $D cmd puppet.gear on$mask; sleep 10
$D shot g0 | tail -1 | grep -o '/[^ ]*png'
if [ -n "$MOVE" ]; then ( $D keys hold:W:6000 >/dev/null 2>&1 & ); sleep 1.5; fi
for k in 1 2 3; do $D shot g$k | tail -1 | grep -o '/[^ ]*png'; sleep 1.2; done; sleep 4
ok=1
for i in 1 2 3; do sleep 8; $D cmd puppet.vehicle read; sleep 4; M=$SLOTS/s0/redirect-data/mod; [ -e $M/puppet.vehicle ] && { ok=0; rm -f $M/puppet.vehicle; break; }; done
[ $ok = 1 ] && echo "ALIVE mask=$mask" || echo "HUNG mask=$mask"
$D log 40 | grep -E "GEAR|BODY own|refused"
timeout 300 python3 -B $T/solo.py $tag stop 2>&1 | grep -E "saves|verify" | tr '\n' ' '; echo
