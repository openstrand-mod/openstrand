#!/bin/bash
# Gear soak on slot 0: gear_soak.sh TAG
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
tag=$1; cd $DS_LAB
python3 -B $T/deploy-mod.py $tag >/dev/null 2>&1 || { echo deploy failed; exit 1; }
DS_EXTRA_ENV=COOP_CRASH_RECORD=2 PARTNER_EXTRA="--offset -3.3 0 -2.3" PARTNER_EXE=$W/mod/build/coop-partner.exe timeout 900 python3 -B $T/solo.py $tag start --unattended >/dev/null 2>&1
D="python3 -B $T/ds.py 0 $tag"; M=$SLOTS/s0/redirect-data/mod
alive(){ $D cmd puppet.vehicle read; sleep 4; if [ -e $M/puppet.vehicle ]; then rm -f $M/puppet.vehicle; echo "HUNG at $1"; return 1; fi; echo "alive $1"; }
step(){ echo "== $1"; }
$D cmd puppet.double own; sleep 12; $D cmd puppet.gear on; sleep 6; $D shot on | tail -1 | grep -o '/[^ ]*png'
alive gear-on || exit 0
( $D keys hold:W:5000 >/dev/null 2>&1 & ); sleep 2.5; $D shot walk | tail -1 | grep -o '/[^ ]*png'; sleep 4
for i in 1 2 3 4 5 6; do sleep 15; alive soak$i || break; done
$D cmd puppet.double off; sleep 5; $D shot parked | tail -1 | grep -o '/[^ ]*png'; alive parked
$D cmd puppet.double own; sleep 6; $D shot back | tail -1 | grep -o '/[^ ]*png'; alive back
$D cmd puppet.gear off; sleep 4; $D shot off | tail -1 | grep -o '/[^ ]*png'; alive off
$D cmd puppet.gear on; sleep 6; $D shot on2 | tail -1 | grep -o '/[^ ]*png'; alive on2
$D log 80 | grep -E "GEAR|BODY own|DOUBLE command"
timeout 300 python3 -B $T/solo.py $tag stop 2>&1 | grep -E "saves|verify" | tr '\n' ' '; echo
f=$(ls -t $SLOTS/s0/redirect-data/crash-*.log | head -1); echo $f; iconv -f UTF-16LE -t UTF-8 $f | grep -E "^CRASH\b|^HANG\b" | head -3 | cut -c1-200
