#!/usr/bin/env python3
"""Unit census across places and Boss Battle replays (spawn atlas, "Live probes that unblock the most" 1 to 3): the
mod's read-only `unitcensus json` (every actor unit: class, resource UUID and file Location, MuleType, pool R+0x20,
entity cap R+0x24, reinforcement limit R+0x78, live count; catcher fight records and territories) at each stop, each
answer stored in the report keyed by stop, with the process read `spawners_read.py --json` beside it. One copy, read
only apart from the BT area's rain. Usage: probe_census.py TAG [--steps a,b] [--dry] | --list  (`dskit probe census TAG`)

Stops (CENSUS_STOPS, default all; names or 1..5; run in the order replays, open, camp, demens, bt):
  1 open     the regressions' open ground CENSUS_OPEN_AT (1145 295 165), the census.
  2 bt       the BT area CENSUS_BT_AT (668 252 175); CENSUS_ARRIVE_S, `rain 900`, bt.py read until `active areas` > 0
             (CENSUS_BT_WAIT s, 60), the census, then `arenascene UUID` for each scene UUID the census names in its
             territory rows (or CENSUS_BT_SCENE=UUID32[,UUID32]); none known: skipped with the reason. Last: a catch
             there ends nothing else.
  3 camp     the kit's MULE camp CENSUS_CAMP_AT (1370 216 150, MULEs 40 m west attack the porter), `muleat 12`, census.
  4 demens   a Homo Demens camp: the kit knows none, so skipped with that
             note unless CENSUS_DEMENS_AT="X Y Z" names one; then as the camp.
  5 replays  each code of CENSUS_CODES (default 287-298; commas and ranges, game codes 287..319 or menu rows 31..63;
             290 (Higgs) and 292 (Cliff WW1) always first, the most needed) in turn, the bosses smoke's map route through kit/showcase_keep.py's namespace (its functions compiled
             from bosses_smoke.py): from the room save's facility the terminal, Private Room, Examine Figures,
             `replaycode CODE` (then the menu row CODE-256 when nothing starts in 60 s), the load, Resume Game and skips
             until the fight is controllable; in 290 `humanscene higgs`, in 292 `humanscene soldier` then `humanscene cliff`
             at once, before anything else (every `humanload |HUMANSCENE|HUMANLOAD` line stored whole in the
             entry's `humanscenes` by kind, the first read also as `humanscene`: the file Locations of their units and
             weapons; Cliff's locator file is the open question of the registry's `cliff` kinds); CENSUS_REPLAY_WAIT s (8), the census, `arenascene` for each territory
             scene UUID it names (CENSUS_SCENES_MAX, 2), the process read; then out at once: the pause menu's System,
             Return to Title Screen, OK, the title's Load Game of the room save (autosave6; after the last code the world
             save manualsave0 = ep3-28h when a world stop follows), or after a Game Over its menu's Load and the same row;
             the settled world and the porter at the save's place. A replay that does not start, or a way out that does
             not land there, is recorded and the copy is launched again (a new run tag TAG-census-rN, at most
             CENSUS_RELAUNCHES, 3) on the room save, or on ep3-28h when only world stops are left; then the next code.
CENSUS_ONLY_HUMANS=1: only replays 290 and 292, then the open ground (CENSUS_STOPS and CENSUS_CODES ignored; ~15 min).
CENSUS_ONLY_CLIFF=1: only replay 292 (code 36, Cliff WW1) with its reads (`humanscene soldier`, `humanscene cliff`) and
the census, then the copy is stopped (CENSUS_STOPS and CENSUS_CODES ignored; not with CENSUS_ONLY_HUMANS; ~9 min).
Baseline: `full --only autosave6,manualsave0` with replays (Continue takes the room save), else `ep3-28h`.
Config: start2's play keys, game_thread, puppet_probe; with replays group_bosses and group_boss_replays (map mode's).

Each census: `cmd puppet.cargo unitcensus json lines=2000` (CENSUS_COMMAND; the mod takes [json] [noloc] [lines=N]
[muletype=N] [catcher=N] [WORD], the helper adds the stamp), the lines matching CENSUS_CAPTURE (^UNITCENSUS),
read until the first one and CENSUS_SETTLE s (3) more, CENSUS_SECS (20) at most. The JSON is taken from each line (the
text from its first { or [), else from the lines joined; how long each census and humanscene took to answer is
recorded (`answer_s`, `total_s` in the record, `answer_s` in the entry and the summary); a summary is made either way (text fallback: class, MuleType,
Location words). CENSUS_READER=0 leaves out the process read.
Report `<evidence>/probe-TAG-census.json`: `census` {stop: entry} (replays: {code: entry}); an entry holds `at`,
`ground` (porter_ground's verdict), `census` (verdict, parse, data, record index), `process_read`, `arenascene`, and
for a replay `room`, `left`; `summary` {stop: compact} with units, classes (units, live), mule_types, locations,
territories, scene_uuids, process (classes, territories) and for a replay started/in_play; `relaunches`; `plan`.
Expected time: about 2.5 min launch, 1.5 min a world stop (BT 2.5), 5 min a replay, 1.5 min ending: the default about
70 min (dskit's probe timeout for census is 6600 s; DSKIT_PROBE_TIMEOUT overrides)."""
import json, os, re, subprocess, sys, time
from probekit import Probe, Stop, PLAY, OUTDOORS
import showcase_keep as keep

STOPS = ('open', 'bt', 'camp', 'demens', 'replays')   # the task's numbering 1..5
RUN_ORDER = ('replays', 'open', 'camp', 'demens', 'bt')
ROOM_BASELINE = keep.baseline(['soldier'])            # 'full --only autosave6,manualsave0'
WORLD_BASELINE = 'ep3-28h'
UUID32 = re.compile(r'^[0-9a-f]{32}$')
HUMANS = {'290': ('higgs',), '292': ('soldier', 'cliff', 'plane')}
if os.environ.get('CENSUS_READS'):   # CENSUS_READS='290=higgs weapons;293=launcher': replaces HUMANS (each `humanscene WORDS`, in order)
    HUMANS = {c.strip(): tuple(w.strip() for w in ws.split(',') if w.strip())
              for c, ws in (part.split('=', 1) for part in os.environ['CENSUS_READS'].split(';') if '=' in part)}   # `humanscene KIND` first in these replays, in this order (plane: its locator file)
CLIFF = '292'                                          # replay 292 (code 36): Cliff's WW1 battle (CENSUS_ONLY_CLIFF)
HUMANSCENE = r'^(humanload |HUMANSCENE|HUMANLOAD)'


def _point(name, default, env=os.environ):
    text = env.get(name, default).replace(',', ' ').split()
    if not text: return None
    if len(text) != 3: raise ValueError(f'{name}: X Y Z')
    return tuple(float(v) for v in text)


def code_list(text):
    """'287-298' / '31-42' / '287,290,33' -> game codes as strings ('287' ..), in order, no repeats. ValueError."""
    out = []
    for part in filter(None, (p.strip() for p in str(text).split(','))):
        a, _, b = part.partition('-')
        lo, hi = int(a), int(b or a)
        if hi < lo: raise ValueError(f'CENSUS_CODES: {part} runs backwards')
        for c in range(lo, hi + 1):
            if 31 <= c <= 63: c += 256
            if not 287 <= c <= 319: raise ValueError(f'CENSUS_CODES: {c} is no Boss Battle code (287..319 or rows 31..63)')
            if str(c) not in out: out.append(str(c))
    if not out or len(out) > 33: raise ValueError('CENSUS_CODES: 1 to 33 codes')
    return out


def stop_names(text):
    """CENSUS_STOPS -> step names in run order ('all', names, or 1..5)."""
    want = []
    for w in filter(None, (w.strip().lower() for w in str(text).split(','))):
        if w == 'all': want += STOPS; continue
        if w.isdigit() and 1 <= int(w) <= len(STOPS): w = STOPS[int(w) - 1]
        if w not in STOPS: raise ValueError(f"CENSUS_STOPS: '{w}' (open, bt, camp, demens, replays, 1..5 or all)")
        want.append(w)
    if not want: raise ValueError('CENSUS_STOPS: empty')
    return [s for s in RUN_ORDER if s in want]


def options(env=os.environ):
    """Every option, checked (ValueError)."""
    humans, cliff = env.get('CENSUS_ONLY_HUMANS', '0') == '1', env.get('CENSUS_ONLY_CLIFF', '0') == '1'
    if humans and cliff: raise ValueError('CENSUS_ONLY_HUMANS and CENSUS_ONLY_CLIFF: one at a time')
    codes = [CLIFF] if cliff else list(HUMANS) if humans else code_list(env.get('CENSUS_CODES', '287-298'))
    codes = [c for c in HUMANS if c in codes] + [c for c in codes if c not in HUMANS]   # Higgs and the WW1 soldiers first
    o = dict(codes=codes, only_humans=humans, only_cliff=cliff,
             command=env.get('CENSUS_COMMAND', 'unitcensus json lines=2000').split(),
             capture=env.get('CENSUS_CAPTURE', r'^UNITCENSUS\b'),
             secs=int(env.get('CENSUS_SECS', '20')), settle=float(env.get('CENSUS_SETTLE', '3')),
             reader=env.get('CENSUS_READER', '1') != '0',
             open_at=_point('CENSUS_OPEN_AT', ' '.join(OUTDOORS), env), bt_at=_point('CENSUS_BT_AT', '668 252 175', env),
             camp_at=_point('CENSUS_CAMP_AT', '1370 216 150', env), demens_at=_point('CENSUS_DEMENS_AT', '', env),
             arrive_s=float(env.get('CENSUS_ARRIVE_S', '10')), bt_wait=float(env.get('CENSUS_BT_WAIT', '60')),
             bt_scene=[u.strip().lower() for u in env.get('CENSUS_BT_SCENE', '').split(',') if u.strip()],
             replay_wait=float(env.get('CENSUS_REPLAY_WAIT', '8')), scenes_max=int(env.get('CENSUS_SCENES_MAX', '2')),
             relaunches=int(env.get('CENSUS_RELAUNCHES', '3')))
    re.compile(o['capture'])
    bad = [u for u in o['bt_scene'] if not UUID32.match(u)]
    if bad: raise ValueError(f'CENSUS_BT_SCENE: 32 hex digits each ({bad})')
    if not o['command'] or not (1 <= o['secs'] <= 300) or not (0 <= o['settle'] <= 30) or not (0 <= o['relaunches'] <= 10):
        raise ValueError('CENSUS_COMMAND words, CENSUS_SECS 1..300, CENSUS_SETTLE 0..30, CENSUS_RELAUNCHES 0..10')
    return o


def baseline(selected):
    return ROOM_BASELINE if 'replays' in selected else WORLD_BASELINE


def minutes(selected, codes):
    """The expected run time in minutes (launch, stops, replays, ending)."""
    if os.environ.get('CENSUS_ONLY_HUMANS') == '1': selected, codes = ['replays', 'open'], list(HUMANS)
    if os.environ.get('CENSUS_ONLY_CLIFF') == '1': selected, codes = ['replays'], [CLIFF]
    world = sum({'bt': 2.5, 'demens': 1.5 if os.environ.get('CENSUS_DEMENS_AT') else 0}.get(s, 1.5) for s in selected if s != 'replays')
    return round(2.5 + world + (5 * len(codes) if 'replays' in selected else 0) + 1.5)


# ---- the census's lines: JSON, else words (game-free) ---------------------------------------------------------------
def _norm(k): return re.sub(r'[^a-z0-9]', '', str(k).lower())
def _walk(o):
    if isinstance(o, dict):
        yield o
        for v in o.values(): yield from _walk(v)
    elif isinstance(o, list):
        for v in o: yield from _walk(v)
def _values(v):
    """V itself, or every value inside it (dicts and lists, any depth)."""
    if isinstance(v, dict): return [y for d in _walk(v) for y in d.values()]
    if isinstance(v, list): return list(v) + [y for d in _walk(v) for y in d.values()]
    return [v]
def _hex32(v):
    t = str(v).lower().replace('-', '').removeprefix('0x') if isinstance(v, str) else ''
    return t if UUID32.match(t) else None


def parse_census(lines, capture=r'^UNITCENSUS\b'):
    """{'parse': 'json'|'json joined'|'none', 'objects': [...], 'error'}: one JSON value per line (the text from its first
    { or [), else the lines' payloads joined (a census split over several log lines)."""
    rx = re.compile(capture); dec = json.JSONDecoder(); payloads, objects, bad = [], [], 0
    for line in lines:
        m = rx.search(line); rest = line[m.end():] if m else line
        payloads.append(rest)
        at = min([i for i in (rest.find('{'), rest.find('[')) if i >= 0], default=-1)
        if at < 0: continue
        try: objects.append(dec.raw_decode(rest[at:])[0])
        except ValueError: bad += 1
    if objects and not bad: return dict(parse='json', objects=objects)
    # Joined: each later line's chunk marker (`json`, `N/M`, a colon) dropped, then one value from the first { or [.
    parts = [re.sub(r'^\s*(json\b)?\s*(\d+/\d+)?\s*:?\s?', '', p) for p in payloads]
    joined = ''.join(parts)
    at = min([i for i in (joined.find('{'), joined.find('[')) if i >= 0], default=-1)
    if at >= 0:
        try: return dict(parse='json joined', objects=[dec.raw_decode(joined[at:])[0]])
        except ValueError as e: return dict(parse='none', objects=objects, error=f'{bad} line(s) not JSON; joined: {e}'[:300])
    return dict(parse='none', objects=objects, error='no JSON in the lines' if lines else 'no line')


CLASS_KEYS = {'class', 'cls', 'unitclass', 'classname', 'actorclass'}
MULE_KEYS = {'muletype', 'mule'}
LOCATION_KEYS = {'location', 'file', 'filelocation', 'resourcelocation', 'resourcefile', 'path', 'resourcepath', 'core'}
LIVE_KEYS = {'live', 'livecount', 'liveactors', 'actors'}


def summarise(parsed, lines=()):
    """The compact summary of one census: units, classes {class: {units, live}}, mule_types, locations, territories,
    scene_uuids (from territory rows), parse. Without JSON, the words of the lines (class X, MuleType N, Location P)."""
    classes, mules, locations, scenes, territories, units = {}, set(), set(), [], 0, 0
    objects = parsed.get('objects') or []
    for d in _walk(objects):
        keys = {_norm(k): v for k, v in d.items()}
        for k, v in d.items():
            if 'territor' in _norm(k) and isinstance(v, list):
                rows = [t for t in v if isinstance(t, dict)]; territories += len(rows)
                for t in rows:
                    for tk, tv in t.items():
                        if 'scene' not in _norm(tk): continue
                        for cand in _values(tv):
                            u = _hex32(cand)
                            if u and u not in scenes: scenes.append(u)
        for k, v in keys.items():
            if k in LOCATION_KEYS and isinstance(v, str) and v: locations.add(v)
        cls = next((v for k, v in keys.items() if k in CLASS_KEYS and isinstance(v, str)), None)
        if cls is None: continue
        units += 1
        live = next((v for k, v in keys.items() if k in LIVE_KEYS and isinstance(v, (int, float)) and not isinstance(v, bool)), 0)
        row = classes.setdefault(cls, dict(units=0, live=0)); row['units'] += 1; row['live'] += live
        mule = next((v for k, v in keys.items() if k in MULE_KEYS and isinstance(v, (int, str)) and not isinstance(v, bool)), None)
        if mule is not None and mule != -1: mules.add(str(mule))
    if not objects:   # words: what the lines say without JSON
        text = '\n'.join(lines)
        for c in re.findall(r'\bclass[ =:]+"?([A-Za-z_]\w*)', text):
            row = classes.setdefault(c, dict(units=0, live=0)); row['units'] += 1; units += 1
        mules.update(re.findall(r'\bmule ?type[ =:]+"?(-?\d+)', text, re.I))
        locations.update(re.findall(r'\blocation[ =:]+"?([^\s",]+)', text, re.I))
    locs = sorted(locations)
    return dict(parse=parsed.get('parse'), lines=len(lines), units=units, classes=dict(sorted(classes.items())),
                mule_types=sorted(mules, key=lambda m: (len(m), m)), locations=locs[:60], location_count=len(locs),
                territories=territories, scene_uuids=scenes)


def process_summary(read):
    """spawners_read --json in short: classes {class: live/pool}, the spawner summary (territories, catcher and MULE units)."""
    if not isinstance(read, dict) or 'error' in read: return dict(error=str((read or {}).get('error', read))[-200:])
    from spawnprobe_smoke import summary
    classes = {}
    for u in read.get('units') or []:
        row = classes.setdefault(u.get('class') or u.get('vtable'), dict(units=0, live=0, pool=0))
        row['units'] += 1; row['live'] += u.get('live') or 0; row['pool'] += u.get('pool') or 0
    s = summary(read)
    return dict(classes=dict(sorted(classes.items(), key=lambda kv: str(kv[0]))), territories=s['territories'], loaded=s['loaded'],
                catcher_units=s['catcher_units'], mule_units=s['mule_units'], fight_active=s['fight_active'])


# ---- the probe's moves ----------------------------------------------------------------------------------------------
O = None   # options(), set in main


def _entry(p, stop, code=None):
    c = p.report.setdefault('census', {}).setdefault(stop, {})
    return c.setdefault(code, {}) if code else c


def _summary(p, stop, code, value):
    s = p.report.setdefault('summary', {})
    if code: s.setdefault(stop, {})[code] = value
    else: s[stop] = value
    p.flush()


def answered(p, rec, t0, settle):
    """How long the mod took to answer: probekit's wait ends at the first matching line (log polled every 0.5 s), then
    reads once more after SETTLE s; `total_s` is the send to that last read, `answer_s` that minus SETTLE (to within the
    polling and one log read). None without an answer or in a dry run. Both also go in the record."""
    if p.dry or rec.get('verdict') not in ('ok', 'unexpected'): return None
    rec['total_s'] = round(time.time() - t0, 1); rec['answer_s'] = round(max(0.0, rec['total_s'] - settle), 1); p.flush()
    return rec['answer_s']


def humanscene(p, entry, kind, label):
    """`humanscene KIND` (read only): the file Locations of Higgs's, the soldiers' or Cliff's units and
    weapons; every line it logs, stored whole in the entry's `humanscenes` by kind (the first read also as `humanscene`)."""
    t0 = time.time()
    rec, _ = p.command(f'{label}: humanscene {kind}', 'puppet.cargo', ['humanscene', kind], HUMANSCENE, capture=HUMANSCENE,
                       bad=r'^(HUMANSCENE|HUMANLOAD|humanload )\S*[^\n]*\b(refused|unavailable)\b', secs=O['secs'], settle=O['settle'], stop=False)
    read = dict(kind=kind, verdict=rec['verdict'], record=len(p.report['steps']) - 1, answer_s=answered(p, rec, t0, O['settle']),
                lines=rec.get('lines') or [])
    entry.setdefault('humanscene', read); entry.setdefault('humanscenes', {})[kind] = read
    p.flush()
    return dict(verdict=rec['verdict'], lines=len(read['lines']), answer_s=read['answer_s'])


def human_reads(p, entry, code, label):
    """Every `humanscene` of a replay (HUMANS[code], in order: 292 the soldiers, then Cliff), at once in the fight; the
    compact summary of the first read (`humanscene`) and of each by kind (`humanscenes`)."""
    reads = {kind: humanscene(p, entry, kind, label) for kind in HUMANS[code]}
    return dict(humanscene=next(iter(reads.values())), humanscenes=reads)


def take_census(p, entry, label):
    """The census and the process read at this place, into ENTRY; the compact summary."""
    t0 = time.time()
    rec, _ = p.command(f'{label}: {" ".join(O["command"])}', 'puppet.cargo', O['command'], O['capture'], capture=O['capture'],
                       bad=r'^UNITCENSUS\b[^{\[\n]*\b(refused|unavailable)\b', secs=O['secs'], settle=O['settle'], stop=False)
    answer_s = answered(p, rec, t0, O['settle'])
    lines = rec.get('lines') or []
    parsed = parse_census(lines, O['capture'])
    data = parsed['objects'][0] if len(parsed['objects']) == 1 else parsed['objects']
    entry['census'] = dict(verdict=rec['verdict'], record=len(p.report['steps']) - 1, answer_s=answer_s, parse=parsed['parse'], data=data, error=parsed.get('error'))
    summary = summarise(parsed, lines); summary['answer_s'] = answer_s
    if O['reader']:
        try:
            text = p.reader('spawners_read.py', '--json')
            read = {} if p.dry else json.loads(text.strip().splitlines()[-1]) if text.strip() else dict(error='no output')
        except Exception as e: read = dict(error=repr(e)[-300:])
        if not p.dry:
            entry['process_read'] = read; summary['process'] = process_summary(read)
            p.record(f'{label}: spawners_read --json (process read)', 'spawners_read.py PID --json', [], 'unexpected' if 'error' in read else 'ok', stop=False,
                     classes=summary['process'].get('classes'))
    p.flush()
    return summary


def arenascene(p, entry, uuids, label):
    """`arenascene UUID` (read only) for each of UUIDS: the registered scenes with that UUID, their chains and links."""
    rows = entry.setdefault('arenascene', {})
    for u in (uuids if label == 'bt' and O['bt_scene'] else uuids[:max(0, O['scenes_max'])]):
        rec, text = p.command(f'{label}: arenascene {u}', 'puppet.cargo', ['arenascene', u], r'^ARENASCENE ', capture=r'^ARENASCENE ',
                              bad=r'^ARENASCENE \S+: refused', secs=20, settle=2, stop=False)
        m = re.search(r'(\d+) registered scene\(s\) with UUID', text or '')
        rows[u] = dict(verdict=rec['verdict'], record=len(p.report['steps']) - 1, matches=int(m.group(1)) if m else None)
    p.flush()


def scope(p):
    """showcase_keep's namespace of the bosses smoke's route (one per probe), its Game Over way out pointed at the save
    the title route loads."""
    s = keep.scope_for(p)
    s['back_to_room'] = lambda slot, seen: keep.gameover_load(s, seen)
    return s


def ground(p, entry, at, label):
    """porter_ground: `puppet.ride goto` AT (retried as the smoke does), then `muleat 1` reads until he stands; the verdict."""
    entry['at'] = list(at)
    if p.dry:
        p.ds('cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in at)); p.ds('cmd', 'puppet.cargo', 'muleat', '1'); return True
    s = scope(p)
    v = s['porter_ground'](entry, list(at), 40.0, goto=True, label=label)
    p.record(f'{label}: goto {" ".join(f"{x:g}" for x in at)} and standing', 'puppet.ride goto; muleat 1', [], 'ok' if v.get('here') and v.get('near') else 'unexpected',
             stop=False, here=v.get('here'), why=v.get('why'))
    return bool(v.get('here') and v.get('near'))


def world_stop(p, stop, at, mules=False):
    entry = _entry(p, stop)
    if not ground(p, entry, at, stop):
        entry['skipped'] = 'the porter did not reach the place: no census here'
        return _summary(p, stop, None, dict(skipped=entry['skipped']))
    p.sleep(O['arrive_s'])
    if mules:
        rec, text = p.command(f'{stop}: muleat 12 (the MULEs around)', 'puppet.cargo', ['muleat', 12], r'MULEPOS test: \d+ MULEs', capture=r'^MULEPOS ', settle=1.5, stop=False)
        m = re.search(r'MULEPOS test: (\d+) MULEs', text or ''); entry['mules'] = int(m.group(1)) if m else None
    _summary(p, stop, None, take_census(p, entry, stop))


def open_ground(p): world_stop(p, 'open', O['open_at'])
def camp(p): world_stop(p, 'camp', O['camp_at'], mules=True)


def demens(p):
    if not O['demens_at']:
        entry = _entry(p, 'demens'); entry['skipped'] = ('no Homo Demens camp is known to the kit: '
                                                         'set CENSUS_DEMENS_AT="X Y Z" to census one')
        p.skip('demens: a Homo Demens camp', entry['skipped'])
        return _summary(p, 'demens', None, dict(skipped=entry['skipped']))
    world_stop(p, 'demens', O['demens_at'], mules=True)


def bt_active(p):
    """bt.py's area and gazer lines: (registered, active, live gazers, the lines)."""
    text = p.reader('bt.py')
    get = lambda rx: (lambda m: int(m.group(1)) if m else None)(re.search(rx, text, re.M))
    lines = [l for l in text.splitlines() if re.match(r'(registered|active) areas|live gazers|catcher manager', l)]
    return get(r'^registered areas (\d+)'), get(r'^active areas (\d+)'), get(r'^live gazers (\d+)'), lines


def bt(p):
    entry = _entry(p, 'bt')
    if not ground(p, entry, O['bt_at'], 'bt'):
        entry['skipped'] = 'the porter did not reach the BT area: no census here'
        return _summary(p, 'bt', None, dict(skipped=entry['skipped']))
    p.sleep(max(O['arrive_s'], 20))   # bt_smoke: 20 s at the area before the rain
    p.command('bt: rain 900 (the BT area active)', 'puppet.cargo', ['rain', 900], r'^WEATHER test: rain for', capture=r'^WEATHER ',
              bad=r'^WEATHER test (refused|unavailable)', secs=20, stop=False)
    if p.dry: print(f"  (bt.py read every 3 s until active areas > 0, {O['bt_wait']:g} s at most)")
    else:
        end = time.time() + O['bt_wait']; reads = 0
        while True:
            registered, active, gazers, lines = bt_active(p); reads += 1
            if (active or 0) > 0 or time.time() >= end: break
            time.sleep(3)
        entry['area'] = dict(registered=registered, active=active, gazers=gazers, reads=reads)
        p.record('bt: the BT area active (bt.py)', 'bt.py PID', lines[:8], 'ok' if (active or 0) > 0 else 'unexpected', stop=False, **entry['area'])
    summary = take_census(p, entry, 'bt')
    summary['area'] = entry.get('area')
    uuids = O['bt_scene'] or summary['scene_uuids']
    entry['scene_source'] = 'CENSUS_BT_SCENE' if O['bt_scene'] else 'the census territory rows' if uuids else None
    if uuids: arenascene(p, entry, uuids, 'bt')
    elif p.dry: print("  (arenascene UUID for each territory scene UUID the census names, or CENSUS_BT_SCENE; none: skipped)")
    else:
        entry['arenascene_skipped'] = ('no scene UUID: the census named none in its territory rows; CENSUS_BT_SCENE=UUID32 '
                                       '(the territory scene record T+0x1e0\'s OriginalUUID) asks for one')
        p.skip('bt: arenascene of the BT area territory scene', entry['arenascene_skipped'])
    _summary(p, 'bt', None, summary)


# ---- replays ------------------------------------------------------------------------------------------------------
PRELUDE = (('replaylog', '1'), ('replay', '0'), ('bosslife', '1'))


def prelude(p, s, where):
    for c in PRELUDE: s['ds'](0, 'cmd', 'puppet.cargo', *c); time.sleep(2)
    playing = bool(s['until'](lambda: s['world_settled'](s['ui'](0)), 120, 3))
    p.report.setdefault('prelude', []).append(dict(where=where, playing=playing))
    return playing


def savebase(p, base):
    return subprocess.run(['python3', str(p.TOOLS / 'savebase.py'), 's0', *base.split()], capture_output=True, text=True).returncode == 0


def relaunch(p, base, why):
    """Stop the copy (by identity), put BASE in s0, launch again with run tag TAG-census-rN, wait for the world."""
    done = p.report.setdefault('relaunches', [])
    if len(done) >= O['relaunches']: raise Stop(f'{why}; no relaunch left (CENSUS_RELAUNCHES {O["relaunches"]})')
    faults = p.faults()
    if faults: raise Stop(f'{faults} fault record(s) before the relaunch ({why})')
    row = dict(why=why, baseline=base, from_tag=p.run_tag, stop=p.ds('stop')[-120:]); done.append(row)
    ok, end = False, time.time() + 60
    while not ok and time.time() < end:   # savebase refuses while ds.exe still shows in the task list
        ok = savebase(p, base)
        if not ok: time.sleep(3)
    row['savebase'] = ok
    if not ok: raise Stop(f'{why}; savebase s0 {base} refused for 60 s')
    p.run_tag = f'{p.tag}-{p.name}-r{len(done)}'; row['tag'] = p.run_tag
    p.launched_at = time.time(); row['launch'] = p.ds('launch')[-120:]
    row['in_world'] = 'AUTO in game' in (p.ds('wait', 'AUTO in game', '240') or '')
    p.flush()
    if not row['in_world']: raise Stop(f'{why}; the relaunch did not reach the world (no AUTO in game in 240 s)')
    time.sleep(8)


def start(s, code, seen):
    """Into the room and replay CODE (map_code's own sequence: CODE, then the menu row CODE-256): whether it is in play."""
    seen['room_entered'] = s['enter_room'](0, seen)
    seen['room_lines'] = re.findall(r'^REPLAY[^\n]*', s['log'](0), re.M)[-6:]
    seen['started_with'] = None
    if not seen['room_entered']: seen['in_play'] = False; return False
    for asked in (code, str(int(code) - 256)):
        mark = len(s['log'](0))
        s['ds'](0, 'cmd', 'puppet.cargo', 'replaycode', asked)
        if s['until'](lambda: s['started'](0, mark), 60): seen['started_with'] = asked; break
    seen['in_play'] = bool(seen['started_with']) and s['through_loading'](0, seen)
    return seen['in_play']


def leave(p, s, code, entry, save):
    """Out of replay CODE to SAVE (the title's Load Game, or the Game Over menu's Load): the settled world and the porter
    at the save's place. True when he stands there."""
    place = keep.ROOM_SAVE_PLACE if save == keep.ROOM_SAVE else s['WORLD_PLACES'][keep.WORLD_SAVE]
    target = keep._target(s, save, place)
    out = dict(code=code, prefix=f'census-{code}', steps=[], findings={}, inventories={})
    state = s['ui'](0)
    if any(f in state for f in keep.DYING):   # dying: no key until the Game Over menu is up
        out['game_over_in_replay'] = state[:160]
        s['until'](lambda: 'ui_game_over_menu_view' in s['ui'](0), 60, 2)
    landed = s['warriors_leave'](out)
    settled = s['until'](lambda: s['world_settled'](s['ui'](0)), 90, 3)
    stand = s['storyload_place'](out) if settled else {}
    ok = bool(settled) and bool(stand.get('here')) and stand.get('near') is not False
    entry['left'] = dict(target, landed=landed[:240], world_settled=bool(settled), here=stand.get('here'), near=stand.get('near'),
                         game_over=out.get('game_over'), ok=ok, quit=[dict(name=r['name'], ui=r['ui'][:120]) for r in (out.get('quit') or {}).get('room_steps', [])])
    p.record(f'replay {code}: out to {save}', 'pause menu quit, Load Game', [], 'ok' if ok else 'unexpected', stop=False,
             landed=landed[:160], here=stand.get('here'))
    return ok


def replays(p):
    codes, world_after = O['codes'], any(s in p.selected for s in ('open', 'camp', 'demens', 'bt'))
    if p.dry:
        for c in PRELUDE: p.ds('cmd', 'puppet.cargo', *c)
        for i, code in enumerate(codes):
            last = i == len(codes) - 1; entry = _entry(p, 'replays', code)
            print(f'  ({code}: from the facility: terminal, Private Room, Examine Figures)')
            p.ds('cmd', 'puppet.cargo', 'replaycode', code); print(f'  (no replay in 60 s: replaycode {int(code) - 256}; then the load, Resume Game, skips until play)')
            if code in HUMANS: human_reads(p, entry, code, f'replay {code}')
            print(f'  (wait {O["replay_wait"]:g} s)')
            take_census(p, entry, f'replay {code}')
            print(f'  (arenascene UUID for each territory scene UUID the census names, at most {O["scenes_max"]})')
            if last and not world_after: print('  (the last replay: the copy is stopped at the end)')
            else:
                save = keep.WORLD_SAVE if last else keep.ROOM_SAVE
                print(f'  (out: pause menu System, Return to Title Screen, OK; Load Game, {save}; or the Game Over menu Load, {save}; the settled world, muleat 1 at its place)')
                print(f'  (a replay that did not start or a way out that failed: stop, savebase s0 {ROOM_BASELINE if not last else WORLD_BASELINE}, launch as {p.tag}-{p.name}-rN)')
        return
    s = scope(p)
    prelude(p, s, 'launch')
    for i, code in enumerate(codes):
        last = i == len(codes) - 1; entry = _entry(p, 'replays', code); seen = entry.setdefault('room', {})
        p.step = f'replays {code}'
        try: in_play = start(s, code, seen)
        except RuntimeError as e: in_play = False; seen['error'] = str(e)[-200:]
        p.record(f'replay {code}: started and controllable', f'replaycode {code}', seen.get('room_lines', [])[-3:], 'ok' if in_play else 'unexpected',
                 stop=False, started_with=seen.get('started_with'), play_state=(seen.get('play_state') or '')[:160])
        summary = dict(started=bool(seen.get('started_with')), in_play=in_play)
        if in_play:
            if code in HUMANS: summary.update(human_reads(p, entry, code, f'replay {code}'))   # before anything else
            time.sleep(O['replay_wait'])
            summary.update(take_census(p, entry, f'replay {code}'))
            if summary['scene_uuids']: arenascene(p, entry, summary['scene_uuids'], f'replay {code}')
        _summary(p, 'replays', code, summary)
        if last and not world_after: break
        save = keep.WORLD_SAVE if last else keep.ROOM_SAVE
        left = False
        if seen.get('started_with'):
            try: left = leave(p, s, code, entry, save)
            except RuntimeError as e: entry.setdefault('left', {})['error'] = str(e)[-200:]
        if left: continue   # the watcher of the launch still runs (showcase_keep asks it once too)
        why = f'replay {code}: ' + ('it did not start' if not seen.get('started_with') else f'the way out did not land at {save}')
        if last: relaunch(p, WORLD_BASELINE, why)
        else: relaunch(p, ROOM_BASELINE, why); prelude(p, s, f'relaunch after {code}')


STEPS = [
    ('replays', 'read-only', 'Boss Battle replays CENSUS_CODES (287-298): room, replaycode, census in the fight, out by the title', replays),
    ('open', 'read-only', 'open ground CENSUS_OPEN_AT (1145 295 165): census', open_ground),
    ('camp', 'read-only', 'MULE camp CENSUS_CAMP_AT (1370 216 150): muleat 12, census', camp),
    ('demens', 'read-only', 'Homo Demens camp CENSUS_DEMENS_AT (none known: skipped)', demens),
    ('bt', 'input', 'BT area CENSUS_BT_AT (668 252 175): rain 900, active area, census, arenascene', bt),
]


def config(selected):
    c = dict(PLAY, game_thread=True, puppet_probe=True)
    # group_bosses/group_boss_replays left out: the mod refuses them without group play (relay broadcast, others, a server)
    return c


class Census(Probe):
    def run(self):
        self.baseline = baseline(self.selected)
        self.report_plan = dict(stops=self.selected, codes=O['codes'] if 'replays' in self.selected else [], expected_minutes=minutes(self.selected, O['codes']),
                                options={k: v for k, v in O.items() if k != 'codes'})
        if self.dry: print(f"census: stops {', '.join(self.selected)}; codes {' '.join(self.report_plan['codes']) or '-'}; "
                           f"baseline {self.baseline}; expected about {self.report_plan['expected_minutes']} min")
        return super().run()

    def flush(self):
        if self.report is not None and 'plan' not in self.report and getattr(self, 'report_plan', None): self.report['plan'] = self.report_plan
        super().flush()


PROBE = Census('census', __doc__, STEPS, f'{WORLD_BASELINE} (with replays: {ROOM_BASELINE})', config)


def main(argv=None):
    global O
    argv = list(sys.argv[1:] if argv is None else argv)
    try:
        O = options()
        if (O['only_humans'] or O['only_cliff']) and '--list' not in argv:   # replays 290 and 292, then the open ground; or 292 alone
            if '--steps' in argv: i = argv.index('--steps'); del argv[i:i + 2]
            argv += ['--steps', 'replays' if O['only_cliff'] else 'replays,open']
        elif '--steps' not in argv and '--list' not in argv and os.environ.get('CENSUS_STOPS'):
            argv += ['--steps', ','.join(stop_names(os.environ['CENSUS_STOPS']))]
        elif '--steps' in argv:
            i = argv.index('--steps'); argv[i + 1] = ','.join(stop_names(argv[i + 1]))
    except ValueError as e:
        print(f'probe census: {e}', file=sys.stderr); return 2
    return PROBE.main(argv)


if __name__ == '__main__': raise SystemExit(main())
