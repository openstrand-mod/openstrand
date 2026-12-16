#!/usr/bin/env python3
"""Character tour (character choice, stage 6): every body of the character table spawned in turn on a warm pair, with the numbers recorded (with others_gear, the gear on each body too).

Usage: chartour.py TAG [--keys a,b,..] [--from KEY] [--dwell S] [--poses-wait S] [--timeout S] [--shots] [--front D[,SIDE]] [--sam-layout HEX] [--dry]
  TAG            the launch tag of the running pair (dskit warm status); slot 0 gets the commands and is read, slot 1 is watched alive
  --keys a,b     only these keys (table order); --from KEY  start at KEY (resume after a crash: relaunch, new TAG, --from the key after the one that died)
  --dwell S      seconds to wait for the pose latch after the body validated (default 8)
  --poses-wait S seconds to wait for the `CHARACTER poses:` status line, written every 30 s (default 32; 0 = do not wait)
  --timeout S    seconds to wait for the validation line before the verdict is `timeout` (default 90)
  --shots        a picture of slot 0 per body (ds.py shot chartour-KEY)
  --front D[,S]  close-ups from the front (implies --shots): before each picture slot 1's porter is put D metres in front of
                 slot 0's camera (S metres to its right, default 0) on slot 0's ground, facing the camera (puppet.ride
                 place), so the body stands whole in the picture with its hands and its name tag in view
  --dry          print the keys the tour would visit and stop (no game is asked)

For each key of common/characters.cpp (Sam's row is the clearing key and is not toured) it writes `character all KEY` to
puppet.character on slot 0, reads the mod log lines after the command (begun, spawned, validation, census, memory, latch,
poses; with others_gear the gear pieces made on the body and the GEARFIT check), optionally takes a picture, clears with `sam`, waits for `removed` and checks both games are alive. It stops at the
first dead game and records the key. Record: <notes>-chartour-TAG.json and .md (written after every key; a run with --from
keeps the rows of the earlier run of the same TAG). Verdicts: ok, refused (validation, load or latch failed), timeout, crash.
Needs `puppet_probe` in the game's mod config. Never starts, deploys or stops a game."""
import math
import json, re, sys, time
from pathlib import Path

CHARACTERS = Path(__file__).resolve().parents[3] / 'common' / 'characters.cpp'
ROW = re.compile(r'^\s*\{(\d+|CHAR_LAST_ID),\s*"([^"]*)",\s*"([^"]*)",\s*"([^"]*)",\s*"([^"]*)",\s*(true|false),\s*([^}]*)\}', re.M)
SAM_LAYOUT = 'bc98a3ec'


def table(path=CHARACTERS):
    """The rows of the character table, in table order: id, key, label, path, guid, porter_suit, flags."""
    text = Path(path).read_text()
    last = re.findall(r'^#define CHAR_LAST_ID (\d+)', text, re.M)   # the last row names its id by a macro (a mutant changes it)
    rows = [dict(id=int(m[1]) if m[1].isdigit() else int(last[-1]), key=m[2], label=m[3], path=m[4], guid=m[5],
                 porter_suit=m[6] == 'true', flags=m[7].strip())
            for m in ROW.finditer(text)]
    if not rows: raise SystemExit(f'chartour: no rows found in {path}')
    return rows


def pick(rows, keys=None, start=None):
    """The rows to tour: Sam's row is the clearing key, never a body; KEYS filters (unknown key: SystemExit); START resumes."""
    names = [r['key'] for r in rows]
    for k in (keys or []) + ([start] if start else []):
        if k not in names: raise SystemExit(f'chartour: no key {k!r} in the table')
    out = [r for r in rows if r['key'] != 'sam' and (not keys or r['key'] in keys)]
    if start:
        if start == 'sam': raise SystemExit("chartour: 'sam' clears the lab command and is not toured")
        at = [r['key'] for r in out].index(start) if start in [r['key'] for r in out] else None
        if at is None: raise SystemExit(f'chartour: --from {start!r} is not among the keys to tour')
        out = out[at:]
    return out


def front_spot(cam_pos, rows, ground, dist, side=0.0):
    """Where slot 1's porter stands for a close-up from the front, in game axes (z up): DIST metres along the camera's
    view (its second rotation row, flattened to the ground) and SIDE metres along its first row, at height GROUND, facing
    back at the camera. -> (x, y, z, heading degrees; 0 = +x, 90 = +y, as `puppet.ride place` takes it)."""
    def flat(v):
        n = math.hypot(v[0], v[1])
        if not n or not math.isfinite(n): raise ValueError('the camera row has no horizontal part')
        return v[0] / n, v[1] / n
    fx, fy = flat(rows[1]); rx, ry = flat(rows[0])
    x = cam_pos[0] + fx * dist + rx * side; y = cam_pos[1] + fy * dist + ry * side
    return x, y, ground, math.degrees(math.atan2(-fy, -fx)) % 360


def num(m, i=1, kind=float):
    return kind(m.group(i)) if m else None


def parse(text, key):
    """What the mod log lines (already cut to those after the command) say of one body. Fields are None until their line shows."""
    k = re.escape(key)
    f = dict(begun=bool(re.search(rf'CHARACTER begun {k} for ', text)), spawned_ms=None, validation=None, validation_text=None, joints=None,
             layout=None, names_match=None, handlers=None, physics=None, collision_flag=None, memory_before_mb=None, memory_after_mb=None,
             memory_delta_mb=None, latch=None, latch_frames=None, latch_ratio=None, poses_written=None, poses_refused=None,
             poses_published=None, poses_mismatched=None, refused=None, removed=False, gear_pieces=None, gear_unplaced=[],
             gear_checks=0, gear_off_mm=None)
    f['spawned_ms'] = num(re.search(rf'CHARACTER spawned {k} for player \d+ in (\d+) ms', text), 1, int)
    m = re.search(rf'CHARACTER validation {k} for player \d+: (\w+) \(([^;)]*); joints (\d+), layout ([0-9a-f]+), names (match Sam\'s|differ)\)', text)
    if m: f.update(validation=m[1], validation_text=m[2], joints=int(m[3]), layout=m[4], names_match=m[5].startswith('match'))
    m = re.search(rf'CHARACTER census {k} for player \d+: MsgModifyAnimatedPose handlers (\d+), physics instances (-?\d+), collision flag (-?\d+)', text)
    if m: f.update(handlers=int(m[1]), physics=int(m[2]), collision_flag=int(m[3]))
    m = re.search(rf'CHARACTER memory {k} for player \d+: private memory ([\d.]+) MB before, ([\d.]+) MB after \(([+-][\d.]+) MB\)', text)
    if m: f.update(memory_before_mb=float(m[1]), memory_after_mb=float(m[2]), memory_delta_mb=float(m[3]))
    m = re.search(r"CHARACTER pose: player \d+'s body latched over (\d+) frames, hips ratio ([\d.]+)", text)
    if m: f.update(latch='ok', latch_frames=int(m[1]), latch_ratio=float(m[2]))
    elif re.search(r"CHARACTER pose: [^\n]*could not be latched", text): f['latch'] = 'failed'
    m = re.search(r'CHARACTER poses: [^\n]*?fitted poses (\d+) refused (\d+)[^\n]*?published (\d+), mismatched (\d+)', text)
    if m: f.update(poses_written=int(m[1]), poses_refused=int(m[2]), poses_published=int(m[3]), poses_mismatched=int(m[4]))
    m = re.search(rf'CHARACTER refused {k} for player \d+: ([^\n]*)', text)
    if m: f['refused'] = m[1]
    f['removed'] = bool(re.search(rf'CHARACTER removed {k} for player \d+', text))
    # Gear on the body (stage 7; the games need others_gear): only the lines while it was shown (after the `sam` command
    # the Sam body gets its copies again). Pieces made, pieces with no place, and the lab check of each copy against this
    # porter's own piece in the same joint's frame (GEARFIT, written with puppet_probe; the largest distance).
    shown = re.split(rf'CHARACTER removed {k} for player \d+', text)[0]
    m = re.findall(r'GEAR player \d+ (\d+) pieces on the body', shown)
    if m: f['gear_pieces'] = int(m[-1])
    f['gear_unplaced'] = sorted(set(re.findall(r'GEAR player \d+ (\S+): this body has no place for it', shown)))
    offs = [float(x) for x in re.findall(r'GEARFIT player \d+ [^\n]*?, off ([\d.]+) mm', shown)]
    f['gear_checks'] = len(offs); f['gear_off_mm'] = max(offs) if offs else None
    return f


def verdict(f, alive=True, timed_out=False):
    """crash (a game died), refused (the mod refused or the validation or latch failed), timeout (no validation line), else ok."""
    if not alive: return 'crash'
    if f['refused'] or f['validation'] == 'refused' or f['latch'] == 'failed': return 'refused'
    if timed_out or f['validation'] is None: return 'timeout'
    return 'ok'


class Tour:
    """The tour over injected pieces (tests give fakes): ds(slot, *words) -> text, log(slot) -> whole mod log so far, sleep, clock."""
    def __init__(self, ds, log, rows, out_json, dwell=8, poses_wait=32, timeout=90, shots=False, sam_layout=SAM_LAYOUT,
                 sleep=time.sleep, clock=time.monotonic, say=print, step=1.0, slots=(0, 1), removed_wait=30, front=None, front_settle=3.0):
        self.ds, self.log, self.rows, self.out = ds, log, rows, Path(out_json)
        self.dwell, self.poses_wait, self.timeout, self.shots, self.sam_layout = dwell, poses_wait, timeout, shots, sam_layout
        self.sleep, self.clock, self.say, self.step, self.slots, self.removed_wait = sleep, clock, say, step, slots, removed_wait
        self.records, self.crashed = [], None
        self.front, self.front_settle = front, front_settle   # front(): puts slot 1 before slot 0's camera, -> what it did (text)

    def alive(self):
        """The slots whose game is gone (ds.py alive prints True only when Windows confirmed the game runs)."""
        return [s for s in self.slots if not str(self.ds(s, 'alive')).strip().endswith('True')]

    def after(self, mark):
        return self.log(0)[mark:].replace('\r', '')

    def wait(self, mark, ready, secs):
        """Poll the log after MARK until READY(text) holds or SECS pass; a dead game ends the wait. -> (text, dead slots)."""
        end = self.clock() + secs; asked = self.clock()
        while True:
            text = self.after(mark)
            if ready(text): return text, []
            if self.clock() >= end: return text, []
            if self.clock() - asked >= 5:
                asked = self.clock(); dead = self.alive()
                if dead: return self.after(mark), dead
            self.sleep(self.step)

    def one(self, row):
        key = row['key']; mark = len(self.log(0)); dead = []
        self.ds(0, 'cmd', 'puppet.character', 'character', 'all', key)
        done = lambda t: f'CHARACTER validation {key} ' in t or f'CHARACTER refused {key} ' in t
        text, dead = self.wait(mark, done, self.timeout)
        f = parse(text, key); timed_out = not dead and not done(text)
        if not dead and f['validation'] == 'ok':
            text, dead = self.wait(mark, lambda t: 'CHARACTER pose:' in t and re.search(r"latched over|could not be latched", t), self.dwell)
            f = parse(text, key)
        if not dead and f['validation'] == 'ok' and f['latch'] == 'ok' and self.poses_wait:
            text, dead = self.wait(mark, lambda t: 'CHARACTER poses:' in t, self.poses_wait); f = parse(text, key)
        shot = None
        placed = None
        if (self.shots or self.front) and not dead and f['validation'] == 'ok':
            if self.front:
                try: placed = self.front()
                except (OSError, ValueError, KeyError, IndexError) as e: placed = f'not placed: {e}'
                self.sleep(self.front_settle)   # the body follows its player's presence and settles in its stance
            shot = f'chartour-{key}' + ('-front' if self.front else ''); self.ds(0, 'shot', shot)
        if not dead:
            self.ds(0, 'cmd', 'puppet.character', 'character', 'all', 'sam')
            if not f['removed']:   # a refused body was removed already; a good one goes when the player is Sam again
                text, dead = self.wait(mark, lambda t: f'CHARACTER removed {key} ' in t, self.removed_wait)
                missing = not dead and f'CHARACTER removed {key} ' not in text
                f = dict(parse(text, key), removed_missing=missing)
        if not dead: dead = self.alive()
        v = verdict(f, alive=not dead, timed_out=timed_out)
        rec = dict(row, **{'removed_missing': False, **f}, verdict=v, layout_same=bool(f['names_match'] and f['layout'] == self.sam_layout) if f['layout'] else None,
                   shot=shot, placed=placed, dead_slots=dead)
        self.records.append(rec)
        return rec

    def run(self):
        for row in self.rows:
            rec = self.one(row)
            self.say(f"chartour: {rec['key']}: {rec['verdict']}" + (f" ({rec['refused']})" if rec['refused'] else ''))
            if rec['verdict'] == 'crash': self.crashed = rec['key']
            self.save()
            if rec['verdict'] == 'crash':
                self.say(f"chartour: game of slot(s) {rec['dead_slots']} died on {rec['key']}: stopped"); break
        return self.records

    def save(self, prior=()):
        """JSON and markdown after every key, with the rows of an earlier run that this run did not repeat."""
        merged = merge(list(prior) or self.prior(), self.records, [r['key'] for r in self.rows_all()])
        self.out.parent.mkdir(parents=True, exist_ok=True)
        self.out.write_text(json.dumps(dict(records=merged, crashed=self.crashed, summary=summary(merged)), indent=1) + '\n')
        self.out.with_suffix('.md').write_text(markdown(merged))

    def rows_all(self): return getattr(self, 'all_rows', None) or self.rows
    prior_records = ()
    def prior(self): return list(self.prior_records)


def merge(prior, fresh, order):
    by = {r['key']: r for r in prior}; by.update({r['key']: r for r in fresh})
    return [by[k] for k in order if k in by]


def fmt(v, spec=''):
    return '' if v is None else format(v, spec)


def markdown(records):
    head = ['key', 'label', 'spawned ms', 'validation', 'joints', 'layout = Sam', 'handlers', 'physics', 'memory MB', 'latch ratio', 'poses written', 'poses refused',
            'gear pieces', 'gear off mm', 'verdict']
    lines = ['| ' + ' | '.join(head) + ' |', '|' + '---|' * len(head)]
    for r in records:
        lay = '' if r.get('layout_same') is None else ('y' if r['layout_same'] else 'n')
        lines.append('| ' + ' | '.join([r['key'], r['label'], fmt(r.get('spawned_ms')), r.get('validation') or '', fmt(r.get('joints')), lay,
                                         fmt(r.get('handlers')), fmt(r.get('physics')), fmt(r.get('memory_delta_mb'), '+.1f'),
                                         fmt(r.get('latch_ratio'), '.4f'), fmt(r.get('poses_written')), fmt(r.get('poses_refused')),
                                         fmt(r.get('gear_pieces')), fmt(r.get('gear_off_mm'), '.0f'), r['verdict']]) + ' |')
    return '\n'.join(lines) + '\n'


def summary(records):
    n = {}
    for r in records: n[r['verdict']] = n.get(r['verdict'], 0) + 1
    return f"{len(records)} bodies: " + ', '.join(f'{c} {v}' for v, c in sorted(n.items()))


def ground_of(slot):
    """Slot SLOT's porter on the ground, game axes (z up), from the newest `local` record of its presence log (y up)."""
    import glob, os, kitenv
    f = max(glob.glob(f'{kitenv.LAB}/s{slot}/redirect-data/mod/presence-*.jsonl'), key=os.path.getmtime)
    for line in reversed(open(f, errors='replace').read().splitlines()[-80:]):
        try: l = json.loads(line)['local']
        except (ValueError, KeyError): continue
        if l.get('available'): return l['x'], l['z'], l['y']
    raise ValueError(f'no position of slot {slot} in {f}')


def place_front(run_ds, run, dist, side):
    """Slot 1's porter before slot 0's camera, facing it (front_spot), on slot 0's ground. -> the place, as text."""
    import camyaw
    pos, rows, _ = camyaw.cam(run(0)['pid'])
    x, y, z, h = front_spot(pos, rows, ground_of(0)[2] + 0.15, dist, side)
    run_ds(1, 'cmd', 'puppet.ride', 'place', f'{x:.2f}', f'{y:.2f}', f'{z:.2f}', f'{h:.1f}')
    return f'{x:.2f} {y:.2f} {z:.2f} heading {h:.1f}'


def main(argv):
    import argparse
    p = argparse.ArgumentParser(prog='chartour.py', description=__doc__.split('\n')[0])
    p.add_argument('tag'); p.add_argument('--keys'); p.add_argument('--from', dest='start')
    p.add_argument('--dwell', type=float, default=8); p.add_argument('--poses-wait', type=float, default=32)
    p.add_argument('--timeout', type=float, default=90); p.add_argument('--shots', action='store_true')
    p.add_argument('--sam-layout', default=SAM_LAYOUT); p.add_argument('--dry', action='store_true')
    p.add_argument('--front', help='D[,SIDE]: close-ups from the front, slot 1 put D m before slot 0\'s camera')
    a = p.parse_args(argv)
    rows = table(); todo = pick(rows, a.keys.split(',') if a.keys else None, a.start)
    if a.dry:
        print(f'chartour: {len(todo)} bodies: ' + ' '.join(r['key'] for r in todo)); return 0
    import kitenv, smokelib
    ev = kitenv.N + '-live'
    logs = smokelib.Logs(smokelib.run_reader(ev, a.tag))
    out = Path(kitenv.N + f'-chartour-{a.tag}.json')
    run_ds = lambda slot, *w: smokelib.run_ds(slot, a.tag, *w, timeout=120)
    front = None
    if a.front:
        dist, side = (float(v) for v in (a.front.split(',') + ['0'])[:2])
        front = lambda: place_front(run_ds, smokelib.run_reader(ev, a.tag), dist, side)
    t = Tour(run_ds, logs, todo, out, a.dwell, a.poses_wait, a.timeout, a.shots or bool(front), a.sam_layout, front=front)
    t.all_rows = [r for r in rows if r['key'] != 'sam']
    if a.start and out.exists(): t.prior_records = json.loads(out.read_text())['records']
    dead = t.alive()
    if dead: print(f'chartour: the game of slot(s) {dead} is not running (TAG {a.tag}: see dskit warm status)'); return 2
    t.run(); t.save()
    merged = merge(t.prior(), t.records, [r['key'] for r in t.all_rows])
    nxt = ''
    if t.crashed:
        keys = [r['key'] for r in t.all_rows]; i = keys.index(t.crashed)
        nxt = f"; relaunch, then --from {keys[i + 1] if i + 1 < len(keys) else t.crashed} (the crash key is {t.crashed})"
    print(f'chartour: {summary(merged)}{nxt}; record {out} and {out.with_suffix(".md")}')
    return 1 if t.crashed else 0


if __name__ == '__main__':
    if len(sys.argv) < 2 or sys.argv[1] in ('-h', '--help'):
        print(__doc__); sys.exit(0 if len(sys.argv) > 1 else 2)
    sys.exit(main(sys.argv[1:]))
