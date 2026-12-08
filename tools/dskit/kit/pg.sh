#!/bin/bash
# Two copies, own mode, partner_gear on both: pg.sh TAG [extra run.py args]. Restores both mod.json files.
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
tag=$1; shift
for s in 0 1; do M=$SLOTS/s$s/redirect-data/mod; cp $M/mod.json $EV/$tag-s$s-mod.json.orig
python3 - "$M/mod.json" <<'PY'
import json,sys;p=sys.argv[1];c=json.load(open(p));c.update(partner_gear=True);open(p,'w').write(json.dumps(c))
PY
done
cd $DS_LAB
PARTNER_EXE=$W/mod/build/coop-partner.exe python3 -B live/run.py peer_free --tag $tag --mode own --mod $W/mod/build/mod.dll --env COOP_CRASH_RECORD=2 "$@" > $EV/$tag-verdict.json 2> $EV/$tag-run.err; echo "run exit $?"
for s in 0 1; do M=$SLOTS/s$s/redirect-data/mod; cp $EV/$tag-s$s-mod.json.orig $M/mod.json; done; echo "mod.json restored"
python3 -c "import json;v=json.load(open('$EV/$tag-verdict.json'));print({k:v[k] for k in v if k in ('verdict','pass','ok','reasons','failures','summary')})" 2>/dev/null || tail -c 600 $EV/$tag-verdict.json
