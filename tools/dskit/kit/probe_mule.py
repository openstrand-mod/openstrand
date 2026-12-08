#!/usr/bin/env python3
"""Probe of the MULE position sync's teleport (mod/enemy_poses.h: `share_enemy_positions`; `puppet.cargo muleat N`,
`mulemove CM`; `coop-partner --role host --mule ..`), one copy. Usage: probe_mule.py TAG [--steps a,b] [--dry] | --list
Steps 1 to 5 of the live checklist in mod/README.md, "MULEs in the same place", on the Episode 3 baseline at the camp share_smoke.py uses (`puppet.ride goto 1400 230 150`).
Read-only first: `muleat 12` near the camp, compared with the actor list read from the process (actors.py). Then the
native call, the MULE actor's own teleport behind `mulemove`, once and alone on a MULE out of sight (porter over 100 m
away, LOD not 2), the crash record read after it and the MULE read again 5 s later; then on a MULE with a body (porter
30 to 40 m away), with four 50 cm steps; then on an alerted camp (`mule 9`); last the whole guest path with the stand-in
as host sending one MULE 10 m east of where it stands.
Where the camp is, is read, not assumed: the porter is sent to the point 110 m (then 35 m) from the MULEs that `muleat`
listed, on the side he came from, 15 m above the nearest MULE's height for the game to put him on the ground
(PROBE_MULE_FAR / PROBE_MULE_MID "X Y Z" override the two points). A step whose precondition the next `muleat` does not
show (distance, LOD) is skipped, not forced.
The role is `guest` only when the `standin` step is selected (that step needs it); otherwise the copy keeps its role.
Unknown and only recorded: whether the game puts the MULE back, how far the navigation mesh shifts it, how the steps
look. Not automated: step 6 (the protections, with a mutant build), 7 to 9 (two copies, the fight, the link)."""
import os, re
from probekit import Probe, PLAY, FLOAT, XYZ, find, xyz, dist, toward

CAMP = ('1400', '230', '150')                                    # share_smoke.py: near a MULE camp of the Episode 3 save
POS = r'^(MULEPOS |MULE test|ENEMYPOS |ENEMY )'
HEAD = rf'MULEPOS test: (\d+) MULEs, porter at {XYZ}'
ROW = re.compile(rf'MULEPOS test: key ([0-9a-f]+) id ([0-9a-f]+) lod (\d+) state (\d+) at {XYZ} heading ({FLOAT}|\S+) ({FLOAT}) m')
MOVED = re.compile(rf'MULEPOS test: key ([0-9a-f]+) lod (\d+) ({FLOAT}) m away, from {XYZ} asked {XYZ} now {XYZ}( moved| REFUSED)')
ACTOR = re.compile(rf'^Mule id ([0-9a-f]+) lod (\d+) at {XYZ} entity (yes|no) uuid (\w+) state (\d+) flags (\w+)', re.M)

def muleat(p, what, stop=None):
    """`muleat 12`: (record, porter position, rows nearest first). Read-only."""
    rec, new = p.command(what, 'puppet.cargo', ['muleat', 12], HEAD, capture=r'^MULEPOS ', settle=1.5, stop=stop,
                         judge=lambda t: 'ok' if ROW.search(t) else 'unexpected', expected='MULEPOS test: <n> MULEs, porter at x,y,z and up to 12 rows: key, id, lod, state, position, heading, distance')
    here = find(HEAD, new); rows = [{'key': g[0], 'id': g[1], 'lod': int(g[2]), 'state': int(g[3]), 'at': xyz(g[4:7]), 'metres': float(g[8])} for g in ROW.findall(new)]
    rec['porter'] = xyz(here[1:]) if here else None; rec['rows'] = rows; p.flush()
    return rec, rec['porter'], rows
def actors(p, rows, what):
    """The same MULEs in the actor list read from the process: the largest distance between the two reads."""
    text = p.reader('actors.py')
    if p.dry: return
    got = {m.group(1): (int(m.group(2)), xyz(m.groups()[2:5]), int(m.group(8))) for m in ACTOR.finditer(text)}
    deltas = {r['id']: round(dist(r['at'], got[r['id']][1]), 2) for r in rows if r['id'] in got}
    lines = [l for l in text.splitlines() if l.startswith(('Mule ', 'MuleCP '))][:60]
    verdict = 'ok' if deltas and len(deltas) == len(rows) and max(deltas.values()) <= 3 else 'unexpected' if got else 'no line'
    p.record(what, 'actors.py PID', lines, verdict, stop=False, matched=len(deltas), of=len(rows), largest_metres=max(deltas.values()) if deltas else None, deltas=deltas,
             note='the two reads are about a second apart: a walking MULE differs by a metre or two')
    return got
def standing(rows): return [r for r in rows if r['state'] not in (3, 4, 5)]   # as share_smoke.py reads "down"; the mod's own test is on state and flags
def goto(p, point, what):
    p.ride('goto', *(f'{v:.1f}' if isinstance(v, float) else v for v in point), wait=3)   # short: a porter standing in a camp is attacked and wakes up at Lake Knot (run b9)
def move(p, what, cm, shots=None):
    """One `mulemove`: the line, how far `now` is from `asked`, and the same MULE read again 5 s later."""
    if shots: p.shot(f'{shots}-before')
    rec, new = p.command(what, 'puppet.cargo', ['mulemove', cm], r'MULEPOS test: key [0-9a-f]+ lod \d+ .* moved$', bad=r'REFUSED|MULEPOS test unavailable|MULEPOS test: none standing', capture=r'^(MULEPOS |ENEMYPOS )', kind='native', settle=1,
                         expected=f'MULEPOS test: key K lod L D m away, from .. asked .. now .. moved (now = asked within 0.5 m in x and y)')
    if shots:
        for i in range(3): p.shot(f'{shots}-after{i}'); p.sleep(1)
    m = MOVED.search(new)
    if p.dry: return '<key>', None
    if not m: return None
    g = m.groups(); was, asked, now = xyz(g[3:6]), xyz(g[6:9]), xyz(g[9:12])
    rec.update(key=g[0], lod=int(g[1]), metres_away=float(g[2]), moved_xy=round(dist(was, now, 2), 2), off_asked_xy=round(dist(asked, now, 2), 2), off_asked_z=round(now[2] - asked[2], 2)); p.flush()
    return g[0], now
def still_there(p, key, now, what):
    p.sleep(5)
    rec, here, rows = muleat(p, what)
    if p.dry: return actors(p, rows, 'the actor list after the move (alive, where)')
    row = next((r for r in rows if r['key'] == key), None)
    p.record('the moved MULE 5 s later (did the game put it back?)', None, [], 'ok' if row and dist(row['at'], now, 2) <= 4 else 'unexpected' if row else 'no line', stop=False,
             key=key, placed=now, read=row and row['at'], metres_from_placed=row and round(dist(row['at'], now, 2), 2), state=row and row['state'], lod=row and row['lod'])
    actors(p, rows, 'the actor list after the move (alive, where)')

def near(p):
    goto(p, CAMP, 'the camp of share_smoke.py'); p.sleep(1)
    rec, here, rows = muleat(p, 'the 12 nearest MULEs', stop=True)
    actors(p, rows, 'the same MULEs in the actor list (process state)')
    p.state = {'near': (here, rows)}
def far(p):
    st = getattr(p, 'state', {})
    if 'near' not in st and not p.dry: _, here, rows = muleat(p, 'the 12 nearest MULEs', stop=True); st = p.state = {'near': (here, rows)}
    if os.environ.get('PROBE_MULE_FAR'): point = os.environ['PROBE_MULE_FAR'].split()
    elif p.dry: point = ('<x: 110 m from the MULEs listed>', '<y>', '<nearest MULE z + 15>')
    else:
        here, rows = st['near']; centre = tuple(min(rows, key=lambda r: r['metres'])['at'])   # the nearest MULE (the 12 listed span several camps)
        x, y = toward(centre, here, 110); point = (x, y, min(rows, key=lambda r: r['metres'])['at'][2] + 15)
        p.record('the far point', None, [], 'ok', centre_of_listed_mules=centre, point=point)
    goto(p, point, 'far')
    rec, here, rows = muleat(p, 'the MULEs from the far point')
    p.state = dict(getattr(p, 'state', {}), far=(here, rows))
def move_far(p):
    rec, here, rows = muleat(p, 'the nearest standing MULE before the call')
    if not p.dry:
        up = standing(rows)
        if not up: return p.skip('one teleport out of sight', 'muleat lists no standing MULE')
        if up[0]['metres'] < 100 or up[0]['lod'] == 2:
            return p.skip('one teleport out of sight', f"the nearest standing MULE is {up[0]['metres']} m away with lod {up[0]['lod']}: the checklist wants over 100 m and no body (run the far step, or set PROBE_MULE_FAR)")
    got = move(p, 'mulemove 500: the MULE actor\'s teleport, once, out of sight', 500)
    if got: still_there(p, *got, 'the MULEs 5 s after the move')
def mid(p):
    rec, here, rows = muleat(p, 'the nearest standing MULE')
    if os.environ.get('PROBE_MULE_MID'): point = os.environ['PROBE_MULE_MID'].split()
    elif p.dry: point = ('<x: 35 m from the nearest standing MULE>', '<y>', '<its z + 15>')
    else:
        up = standing(rows)
        if not up: return p.skip('the point 35 m from a MULE', 'muleat lists no standing MULE')
        x, y = toward(up[0]['at'], here, 35); point = (x, y, up[0]['at'][2] + 15)
        p.record('the point 35 m from the nearest standing MULE', None, [], 'ok', mule=up[0], point=point)
    goto(p, point, 'mid')
    muleat(p, 'the MULEs from 35 m')
    camps = p.reader('actors.py')
    if not p.dry: p.record('camp phases (0 = unseen)', 'actors.py PID', [l for l in camps.splitlines() if l.startswith('MuleCP ')], 'ok' if 'MuleCP ' in camps else 'no line', stop=False)
def body_ok(p, what):
    rec, here, rows = muleat(p, 'the nearest standing MULE before the call')
    if p.dry: return True
    up = standing(rows)
    if not up or not (20 <= up[0]['metres'] <= 60) or up[0]['lod'] != 2:
        p.skip(what, f"the nearest standing MULE is {up[0]['metres'] if up else 'none'} m away with lod {up[0]['lod'] if up else '-'}: the checklist wants 30 to 40 m and lod 2 (run the mid step, or set PROBE_MULE_MID)"); return False
    return True
def move_body(p):
    if not body_ok(p, 'one teleport with a body'): return
    got = move(p, 'mulemove 500 on a MULE with a body', 500, shots='body')
    if got: still_there(p, *got, 'the MULEs 5 s after the move')
def steps(p):
    if not body_ok(p, 'four 50 cm steps'): return
    p.shot('steps-before')
    for i in range(4):
        got = move(p, f'mulemove 50, step {i + 1} of 4', 50); p.shot(f'steps-{i + 1}'); p.sleep(.5)
    if got: still_there(p, *got, 'the MULEs 5 s after the steps')
def alerted(p):
    if not body_ok(p, 'one teleport of an alerted MULE'): return
    p.command('every camp on alert (mule 9)', 'puppet.cargo', ['mule', 9], r'MULE test: \d+ camps, phases .*; all put on alert', bad=r'MULE test unavailable', capture=POS, kind='native', settle=1)
    p.sleep(6)
    got = move(p, 'mulemove 500 on an alerted MULE', 500, shots='alerted')
    if got: still_there(p, *got, 'the MULEs 5 s after the move')
def standin(p):
    rec, here, rows = muleat(p, 'the MULE the stand-in host will name')
    if p.dry: key, at = '<key>', ('<x + 10>', '<y>', '<z>')
    else:
        up = standing(rows)
        if not up: return p.skip('the guest path', 'muleat lists no standing MULE')
        key, at = up[0]['key'], (f"{up[0]['at'][0] + 10:.2f}", f"{up[0]['at'][1]:.2f}", f"{up[0]['at'][2]:.2f}")
        p.record('the pose the host will send (10 m east of the MULE)', None, [], 'ok', mule=up[0], pose=at)
    if not p.partner('mule', '--follow', '--offset', '2.5', '0', '0', '--mule', key, *at, '0', role='host', seconds=300): return
    start = p.end
    p.observe("the host's first sample", 30, POS, until=r"ENEMYPOS guest: the host's first sample, 1 MULEs", bad=r'ENEMYPOS unavailable', kind='native')
    p.observe('the first move', 20, POS, until=rf'ENEMYPOS guest: MULE {key} (teleported|stepped), it was', bad=r'ENEMYPOS unavailable|REFUSED', kind='native', offset=start)
    p.observe('twelve more seconds (a new move only after the MULE walked 4 m away, not sooner than 2 s)', 12, POS, bad=r'ENEMYPOS unavailable|REFUSED', kind='native', idle_ok=True)
    rec, here, rows = muleat(p, 'where that MULE is now')
    if not p.dry:
        row = next((r for r in rows if r['key'] == key), None); pose = tuple(map(float, at))
        p.record("the MULE is within 4 m of the host's pose", None, [], 'ok' if row and dist(row['at'], pose, 2) <= 4 else 'unexpected', stop=False, read=row and row['at'], pose=pose,
                 metres=row and round(dist(row['at'], pose, 2), 2))
    p.partner_stop(); p.sleep(2)
    if not p.dry: p.end = p.mark()
    p.observe('no move once the host is gone (5 s)', 5, r'^ENEMYPOS guest', quiet=True, stop=False)

STEPS = [
    ('near', 'read-only', '`goto 1400 230 150`, `muleat 12`, the same MULEs in actors.py (checklist 1)', near),
    ('far', 'read-only', 'the porter 110 m from the listed MULEs, `muleat 12`: distances and LODs', far),
    ('move_far', 'native', '`mulemove 500` once on a MULE over 100 m away without a body; read again after 5 s (checklist 2)', move_far),
    ('mid', 'read-only', 'the porter 35 m from the nearest standing MULE, `muleat 12`, camp phases', mid),
    ('move_body', 'native', '`mulemove 500` on a MULE with lod 2, pictures before and after (checklist 3)', move_body),
    ('steps', 'native', '`mulemove 50` four times, 0.5 s apart, a picture each (checklist 3: decides the pull)', steps),
    ('alerted', 'native', '`mule 9` (camps on alert), then `mulemove 500` (checklist 4)', alerted),
    ('standin', 'native', 'stand-in as host with `--mule KEY X+10 Y Z 0`, this copy as guest: first sample, one teleport, none after it leaves (checklist 5)', standin),
]
def config(selected):
    c = dict(PLAY, share_enemies=True, share_enemy_positions=True)
    if 'standin' in selected: c['role'] = 'guest'
    return c
PROBE = Probe('mule', __doc__, STEPS, 'ep3-28h', config)
if __name__ == '__main__': raise SystemExit(PROBE.main())
