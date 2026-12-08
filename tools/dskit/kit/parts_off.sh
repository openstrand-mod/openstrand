#!/bin/bash
# parts_off.sh TAG on|off FROM TO : switch own-body art parts FROM..TO (inclusive) on or off, then screenshot NAME=TAG-pFROM-TO-state
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
cd $DS_LAB
v=$([ $2 = on ] && echo 1 || echo 0)
for i in $(seq $3 $4); do $T/cargo_cmd.sh $1 part $((i*2+v)) >/dev/null; done
sleep 2; python3 -B $T/ds.py 0 $1 log 3 | grep -c "failed"; for k in 1 2 3; do python3 -B $T/ds.py 0 $1 shot p$3-$4-$2-$k >/dev/null; sleep 1.5; done
