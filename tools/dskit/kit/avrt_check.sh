#!/bin/bash
# avrt_check.sh TAG : ds6a/ds13 live check on s1 only. Switch s1 to the avrt release layout, probe, launch s1 alone,
# check the redirect log, stop, saves, switch back, probe, verify both.
set -u
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
L=$EV; tag=$1; P=$L/avrt-build
LABDS=$DS_LAB; S0=$SLOTS/s0; S1=$SLOTS/s1
cd $LABDS
echo "== verify before"; python3 -B prepare_instances.py --verify $S0 --peer-instance $S1 >/dev/null && python3 -B prepare_instances.py --verify $S1 --peer-instance $S0 >/dev/null && echo "verify OK" || { echo "verify FAILED before; stop"; exit 1; }
python3 -B snapshot_saves.py --output $L/$tag-base.json >/dev/null && echo "baseline $L/$tag-base.json"
echo "== switch s1 to avrt"; python3 -B deploy_redirect.py --switch --variant avrt --proxy $P/avrt.dll --instance $S1 --peer-instance $S0 | tail -2
python3 -B deploy_redirect.py --switch --variant avrt --proxy $P/avrt.dll --instance $S1 --peer-instance $S0 --apply | tail -2 || exit 1
ls $S1 | grep -i "avrt\|d3dcompiler"
echo "== probes s1"; PROBE_SRC=$P PROBE_BASE=$L/$tag-base.json python3 -B $T/slot-probes-lab.py 1 $tag || { echo "probe failed"; FAIL=1; }
if [ -z "${FAIL:-}" ]; then
  echo "== launch s1"; DS_LAB=$LABDS DS_BACKGROUND_FPS=0 python3 -B $T/ds.py 1 $tag launch | tail -c 200; echo
  DS_LAB=$LABDS python3 -B $T/ds.py 1 $tag wait "POSE available" 240 | tail -1; sleep 20
  R=$(ls -t $S1/redirect-data/redirect-*.log | head -1); echo "redirect log $R"
  iconv -f UTF-16LE -t UTF-8 "$R" | grep -a -E "MODULE_STARTUP.*AVRT|MOD_STARTED|MOD_ABSENT|avrt.dll" | head -6 | cut -c1-200
  DS_LAB=$LABDS python3 -B $T/ds.py 1 $tag log 40 | grep -E "POSE|AUTO" | head -4
  echo "== stop"; DS_LAB=$LABDS python3 -B $T/ds.py 1 $tag stop | tail -c 300; echo
  python3 -B snapshot_saves.py --compare $L/$tag-base.json --settle-seconds 30 | grep -E '"ok"' | head -2
fi
echo "== switch s1 back"; python3 -B deploy_redirect.py --switch --variant d3dcompiler_47 --proxy $P/d3dcompiler_47.dll --instance $S1 --peer-instance $S0 --apply | tail -2
ls $S1 | grep -i "avrt\|d3dcompiler"
PROBE_SRC=$P PROBE_BASE=$L/$tag-base.json python3 -B $T/slot-probes-lab.py 1 ${tag}b
echo "== verify after"; python3 -B prepare_instances.py --verify $S0 --peer-instance $S1 >/dev/null && python3 -B prepare_instances.py --verify $S1 --peer-instance $S0 >/dev/null && echo "verify OK" || echo "verify FAILED after"
