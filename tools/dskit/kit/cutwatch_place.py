#!/usr/bin/env python3
"""cutwatch_place.py TAG SLOT near|far|room|status [--metres M] [--from-log SLOT_OF_LEADER]

Puts the second copy where the watching choices of a cutscene (mod/cutwatch.h, docs/reference/features/cutscene-follow.md) can be
checked: the leader's own log gives the place of its last plan (`CUTFOLLOW ... plan for ROW (..) said to the others at area A (x, y, z)`).
  near     a point 20 m east of the leader's place, in the same area (inside any distance setting of 20 m or more)
  far      a point M + 80 m east (M is the distance setting, default 120; with M = 0 there is no far: refused)
  room     the private room: `puppet.cargo privateroom 1` (the guard holds while it is entered and for 10 s after leaving it)
  status   the follower's `cutwatch` answer (mode, server rule, guard, fade) from its log
TAG and SLOT as storyplay.py (TAG is the trio's tag; the launch tag is TAGa). The leader's slot is --from-log (default 1 - SLOT).
Prints one JSON object. Exit 0 on ok, 1 otherwise, 2 for usage. Nothing here writes game memory by itself: it sends the lab's own
commands (`puppet.ride place`, `puppet.cargo privateroom 1`, `puppet.cargo cutwatch status`)."""
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

PLAN = re.compile(r'plan for (\S+) .*said to the others at area (-?\d+) \((-?[\d.]+), (-?[\d.]+), (-?[\d.]+)\)')
STATUS = re.compile(r'^CUTWATCH mode=(\S+) server_rule=(\S+) own=(\S+) metres=(\d+) short_s=(\d+) follow=(\d) guard=(.+?) fade=(\S+) covers=(\d+)(?: undone=(\d+) retried=(\d+) ground=(\d) undo=(\d))?', re.M)
NEAR_M = 20.0
FAR_EXTRA_M = 80.0
DEFAULT_METRES = 120


def last_plan(log):
    """The last plan the leader said: {row, area, pos} or None."""
    found = None
    for m in PLAN.finditer(log):
        found = {'row': m.group(1), 'area': int(m.group(2)), 'pos': [float(m.group(3)), float(m.group(4)), float(m.group(5))]}
    return found


def parse_status(log):
    """The last `CUTWATCH mode=...` line as a dict (numbers as int), or None."""
    found = None
    for m in STATUS.finditer(log):
        found = {'mode': m.group(1), 'server_rule': m.group(2), 'own': m.group(3), 'metres': int(m.group(4)), 'short_s': int(m.group(5)),
                 'follow': m.group(6) == '1', 'guard': m.group(7), 'fade': m.group(8), 'covers': int(m.group(9)),
                 'undone': int(m.group(10) or 0), 'retried': int(m.group(11) or 0), 'ground': m.group(12) != '0', 'undo': m.group(13) != '0'}
    return found


def target(where, plan, metres=DEFAULT_METRES):
    """Where to place the second copy for `where` (near or far): [x, y, z, heading] east of the plan's place, or None when it cannot be
    (no plan; far with no distance limit). The height is the leader's own: the game puts a copy on the ground below it."""
    if not plan or where not in ('near', 'far'):
        return None
    if where == 'far' and metres <= 0:
        return None
    x, y, z = plan['pos']
    dx = NEAR_M if where == 'near' else float(metres) + FAR_EXTRA_M
    return [round(x + dx, 1), y, z, 0.0]


def commands(where, plan, metres=DEFAULT_METRES):
    """The lab commands (each a list of words after `cmd`) that place the copy; [] when it cannot be placed."""
    if where == 'room':
        return [['puppet.cargo', 'privateroom', '1']]
    t = target(where, plan, metres)
    return [['puppet.ride', 'place'] + [str(v) for v in t]] if t else []


def main(argv, read_log=None, send=None):
    argv = list(argv)
    metres, leader = DEFAULT_METRES, None
    for flag in ('--metres', '--from-log'):
        if flag in argv:
            i = argv.index(flag)
            try:
                value = int(argv[i + 1])
            except (IndexError, ValueError):
                print(__doc__)
                return 2
            del argv[i:i + 2]
            if flag == '--metres':
                metres = value
            else:
                leader = value
    if len(argv) != 3 or argv[2] not in ('near', 'far', 'room', 'status'):
        print(__doc__)
        return 2 if argv[:1] not in (['-h'], ['--help']) else 0
    tag, slot, where = argv[0] + 'a', int(argv[1]), argv[2]
    import storyplay as sp
    read = read_log or (lambda s: sp._modlog(tag, s))
    send = send or (lambda words: sp.ds(tag, slot, 'cmd', *words))
    if where == 'status':
        send(['puppet.cargo', 'cutwatch', 'status'])
        st = parse_status(read(slot))
        print(json.dumps({'ok': st is not None, 'status': st}))
        return 0 if st else 1
    plan = last_plan(read(1 - slot if leader is None else leader))
    cmds = commands(where, plan, metres)
    if not cmds:
        why = 'the leader has said no plan yet' if not plan and where != 'room' else 'far needs a distance above 0' if where == 'far' and metres <= 0 and plan else 'nothing to place'
        print(json.dumps({'ok': False, 'where': where, 'plan': plan, 'why': why}))
        return 1
    for c in cmds:
        send(c)
    print(json.dumps({'ok': True, 'where': where, 'plan': plan, 'sent': [' '.join(c) for c in cmds]}))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
