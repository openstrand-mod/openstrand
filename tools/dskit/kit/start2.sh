#!/bin/bash
# Two copies in the launcher play config (partner own + gear + marker), left running: start2.sh TAG. Stop with stop2.sh TAG.
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
tag=${1:?TAG}; cd $DS_LAB
# A tag names one run: refuse before anything is changed (a reused tag once left the play setup in both copies).
for f in $EV/run-$tag.json $EV/run-$tag-s1.json $EV/$tag-s0-mod.json.orig; do [ -e $f ] && { echo "start2: tag '$tag' was used before ($f): pick a new tag" >&2; exit 2; }; done
for s in 0 1; do M=$SLOTS/s$s/redirect-data/mod; cp $M/mod.json $EV/$tag-s$s-mod.json.orig
per=EXTRA_JSON_S$s
python3 - "$M/mod.json" "${EXTRA_JSON:-{\}}" "${!per:-{\}}" <<'PY'
import json,sys;p=sys.argv[1];c=json.load(open(p));c.update(partner='own',partner_gear=True,partner_marker=True);c.update(json.loads(sys.argv[2]));c.update(json.loads(sys.argv[3]));open(p,'w').write(json.dumps(c))
PY
done
export DS_EXTRA_ENV=COOP_CRASH_RECORD=2 DS_BACKGROUND_FPS=${DS_BACKGROUND_FPS:-0}
python3 -B $T/ds.py 0 $tag launch | tail -c 120; echo
python3 -B $T/ds.py 0 $tag wait "AUTO in game" 240 | tail -1
python3 -B $T/ds.py 1 $tag launch | tail -c 120; echo
python3 -B $T/ds.py 1 $tag wait "AUTO in game" 240 | tail -1
