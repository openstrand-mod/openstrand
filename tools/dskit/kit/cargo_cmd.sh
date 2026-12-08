#!/bin/bash
# cargo_cmd.sh TAG VERB ARG : write one puppet.cargo command for the running s0 copy and wait until the mod consumed it
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
L=$EV; M=$SLOTS/s0/redirect-data/mod
stamp=$(python3 -c "import json;r=json.load(open('$L/run-$1.json'));print(f\"{r['pid']}-{r['created']:016x}\")")
printf '%s %s %s\n' "$2" "$3" "$stamp" > $M/puppet.cargo.tmp && mv $M/puppet.cargo.tmp $M/puppet.cargo
for i in $(seq 1 50); do [ -e $M/puppet.cargo ] || break; sleep 0.2; done
[ -e $M/puppet.cargo ] && echo "not consumed" || echo "consumed"
