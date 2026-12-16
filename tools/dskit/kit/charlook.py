#!/usr/bin/env python3
"""Character close-ups in chosen poses: one body of the character table on a warm pair, slot 1's porter put before slot 0's
camera, then for each pose a pad script on slot 1 (the sender), a picture of slot 0 while it runs, and the body's joints read
from slot 0's memory (charjoints.py: arms, hands, spine, in the body's model space).

Usage: charlook.py TAG KEY [--front D[,SIDE]] [--turn DEG] [--pose NAME=LINE;LINE..].. [--at S] [--parts a,b] [--keep]
  TAG          the launch tag of the warm pair (dskit warm status); KEY a key of common/characters.cpp
  --front      slot 1 put D metres before slot 0's camera, SIDE to its right (default 3.2,0.3), facing it
  --turn       DEG added to the heading that faces the camera (90: a view from the body's side)
  --pose       NAME=pad lines for slot 1 separated by ';' (ds.py pad syntax, mod/pad.h), e.g. straps='hold LT+RT 9000';
               `idle=wait 4000` when none is given. The picture and the joints are taken --at S seconds into the script (2.5)
  --parts      joint name parts read (default hand,arm,clav,spine,neck)
  --keep       leave the body (default: back to Sam at the end)
Record: <notes>-charlook-TAG-KEY.json. Never starts, deploys or stops a game; needs `puppet_probe` in slot 0's mod config."""
import json, re, subprocess, sys, time
from pathlib import Path


def entity_of(text, key):
    m = re.search(rf'CHARACTER spawned {re.escape(key)} for player \d+ in \d+ ms \(entity 0x([0-9a-f]+)\)', text)
    return m.group(1) if m else None


def hands(found):
    """Per hand joint (JNT_R_B_003_Hand, JNT_L_B_003_Hand; not the fingers or the MTP_ helpers): its height and its horizontal
    distance from the highest spine joint (JNT_C_B_00N_Spine), with its side (x) and forward (y) parts, metres, model space (z up)."""
    spine = [j for j in found if re.fullmatch(r'JNT_C_B_\d+_Spine', j['name'])]
    if not spine: return {}
    chest = max(spine, key=lambda j: j['at'][2])['at']
    out = {}
    for j in found:
        if re.fullmatch(r'JNT_[LR]_B_\d+_Hand', j['name']):
            x, y, z = j['at']
            out[j['name']] = dict(height=round(z, 3), from_chest=round(((x - chest[0]) ** 2 + (y - chest[1]) ** 2) ** .5, 3),
                                  forward=round(y - chest[1], 3), side=round(x - chest[0], 3))
    return out


def main(argv):
    import argparse
    p = argparse.ArgumentParser(prog='charlook.py'); p.add_argument('tag'); p.add_argument('key')
    p.add_argument('--front', default='3.2,0.3'); p.add_argument('--pose', action='append', default=[])
    p.add_argument('--at', type=float, default=2.5); p.add_argument('--parts', default='hand,arm,clav,spine,neck')
    p.add_argument('--turn', type=float, default=0); p.add_argument('--keep', action='store_true'); p.add_argument('--timeout', type=float, default=90)
    a = p.parse_args(argv)
    import kitenv, smokelib, chartour
    ev = kitenv.N + '-live'; run = smokelib.run_reader(ev, a.tag); logs = smokelib.Logs(run)
    ds = lambda slot, *w: smokelib.run_ds(slot, a.tag, *w, timeout=120)
    poses = [(s.split('=', 1)[0], s.split('=', 1)[1].split(';')) for s in a.pose] or [('idle', ['wait 4000'])]
    mark = len(logs(0)); ds(0, 'cmd', 'puppet.character', 'character', 'all', a.key)
    end = time.time() + a.timeout; ent = None
    while time.time() < end and not ent:
        ent = entity_of(logs(0)[mark:], a.key); time.sleep(1) if not ent else None
    if not ent: raise SystemExit(f'charlook: no spawned line for {a.key} with its entity')
    end = time.time() + 30
    while time.time() < end and not re.search(r'CHARACTER pose:.*(latched over|could not be latched)', logs(0)[mark:]): time.sleep(1)
    dist, side = (float(v) for v in (a.front.split(',') + ['0'])[:2])
    placed = chartour.place_front(ds, run, dist, side)
    if a.turn:   # the same place, turned: a view from the side (the place line is 'X Y Z heading H')
        x, y, z, _, h = placed.split(); h = (float(h) + a.turn) % 360
        ds(1, 'cmd', 'puppet.ride', 'place', x, y, z, f'{h:.1f}'); placed = f'{x} {y} {z} heading {h:.1f}'
    time.sleep(3)
    reader = subprocess.check_output(['wslpath', '-w', str(Path(kitenv.TOOLS) / 'charjoints.py')], text=True).strip()
    rec = dict(key=a.key, entity=ent, placed=placed, poses=[])
    for name, lines in poses:
        ds(1, 'pad', *lines); time.sleep(a.at)
        r = subprocess.run([*kitenv.WINPY, reader, str(run(0)['pid']), ent, *a.parts.split(',')], capture_output=True, text=True, timeout=60)
        joints = json.loads(r.stdout) if r.returncode == 0 and r.stdout.strip() else dict(error=(r.stdout + r.stderr)[-300:])
        shot = f'charlook-{a.key}-{name}'; ds(0, 'shot', shot)
        row = dict(pose=name, pad=lines, shot=shot, hands=hands(joints.get('found', [])), joints=joints)
        rec['poses'].append(row); print(f"charlook: {a.key} {name}: {json.dumps(row['hands'])}", flush=True)
        time.sleep(max(0.0, 6 - a.at))
    if not a.keep: ds(0, 'cmd', 'puppet.character', 'character', 'all', 'sam')
    out = Path(kitenv.N + f'-charlook-{a.tag}-{a.key}.json'); out.write_text(json.dumps(rec, indent=1) + '\n')
    print(f'charlook: record {out}')
    return 0


if __name__ == '__main__':
    if len(sys.argv) < 3 or sys.argv[1] in ('-h', '--help'): print(__doc__); sys.exit(0 if len(sys.argv) > 1 else 2)
    sys.exit(main(sys.argv[1:]))
