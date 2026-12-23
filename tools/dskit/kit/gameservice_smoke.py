#!/usr/bin/env python3
"""Co-op with the game's own online service (mod key game_service, docs/design/online-coop.md), with a stand-in for that service on this PC and the real one closed.

Two copies on openstrand-server, ep3-28h. A second openstrand-server plays the game's online service: both games sign in there, each as its own account, under the
proxy's list of calls (COOP_GAME_SERVICE=loopback). The host builds a generator. It is uploaded to the service once, by his game; the visitor's game shows it once, under the id
the service gave, and uploads nothing for it. He takes it down: gone in both. The group's own server never hears a call of a game, only the mods.
Usage: gameservice_smoke.py TAG [--dry|--plan].
"""
import json, os, re, shutil, subprocess, sys, time, traceback
from feature_smoke import entry
entry('gameservice', __doc__, __file__)
import smokelib
smokelib.DS_ENV['DS_EXTRA_ENV'] += ',COOP_GAME_SERVICE=loopback'
from group_live import Live, ACCOUNTS, NAMES, PY, until

live = Live('gameservice', sys.argv[1], 47983)
report, ds, log = live.report, live.ds, live.log
runtime, mods, originals, check = live.runtime, live.mods, live.originals, live.check
SERVICE = live.port + 6; folder = live.run / 'service'
ID, TYPE, OWNER, STATE, ONLINE = range(5)
WATCHED = ('createObject', 'updateObject', 'deleteObject', 'sendLike', 'addMissions', 'putWastedBaggages', 'setStrand', 'devoteHighwayResources')


def configure(c, slot):
    # As the launcher writes it for a group, and the one key: the mod itself leaves out what does not belong here.
    c.update(game_service=True, game_service_stand_in=f'http://127.0.0.1:{SERVICE}/svc/k/{ACCOUNTS[slot]}/auth/ds', build_received=True, build_social=True, group_signs=True,
             others_vehicles=True, parked_vehicles=True, group_enemies=True, group_orders=True, group_roads=True, group_materials=True, group_wear=True, group_footpaths=True,
             offer_strand=True, lost_cargo_notices=True, free_build=True, chat=True, player_map=True)


def stand_in():
    folder.mkdir(parents=True); shutil.copy(live.mod / 'world/build/openstrand-server.exe', folder / 'openstrand-server.exe')
    with open(folder / 'server.out', 'w') as out:
        runtime.spawn(['./openstrand-server.exe', '--port', str(SERVICE), '--data', 'world.json', '--log', 'events.log', '--trace', 'calls.log', '--prefix', 'svc', '--name', 'Service',
                            '--policy', 'public', '--policy-set', 'identity=none', '--policy-set', 'build=everyone', '--policy-set', 'accept_offers=auto', '--policy-set', 'rankings=on'],
                           cwd=folder, stdin=subprocess.DEVNULL, stdout=out, stderr=subprocess.STDOUT, start_new_session=True)
    live.require('stand_in_listening', until(lambda: 'listening' in (folder / 'server.out').read_text(), 15, .4))


def calls(path):
    """Every traced call: (name, body, answer)."""
    out = []
    for line in path.read_text(errors='replace').splitlines() if path.exists() else []:
        m = re.match(r'^\d+ (\S+) (\S+) (.*) -> (\d+) (.*)$', line)
        if m: out.append((m.group(2).split('?')[0].rsplit('/', 1)[-1] if '/gate/' in m.group(2) else m.group(2).split('?')[0], m.group(3), m.group(5)))
    return out


def records(slot):
    r = subprocess.run(PY + [smokelib.win(live.tools / 'world_records.py'), str(runtime.run(slot)['pid'])], capture_output=True, text=True, timeout=60)
    return json.loads(r.stdout)['records'] if r.stdout.strip() else []


def standing(slot, oid): return [r for r in records(slot) if r[ONLINE] == oid and r[STATE] != 0]


def audit(slot):
    """What the proxy let out and refused, from its own log: {kind: {what: times}}."""
    pid = runtime.run(slot)['pid']; seen = {}
    for path in (live.folder(slot) / 'redirect-data').glob(f'redirect-{pid}-*.log'):
        for line in path.read_text(encoding='utf-16-le', errors='replace').splitlines():
            row = line.split('\t')
            if row[0] in ('SERVICE_CALL', 'SERVICE_REFUSED', 'NET_DENY') and len(row) > 1: seen.setdefault(row[0], []).append(row[1])
    return {k: sorted(set(v)) for k, v in seen.items()}


try:
    live.entered = time.time(); live.setup(configure, before_launch=stand_in)
    for s in (0, 1):
        live.require(f'signed_in_s{s}', until(lambda: '(signed in)' in log(s), 90, 2))
        off = re.search(r"ONLINE the game's own service: left to the game; off here: (.*)", log(s)); report[f'off_s{s}'] = off and off.group(1)
        check(f'off_by_name_s{s}', bool(off) and all(k in off.group(1) for k in ('case_ledger', 'build_social', 'group_signs', 'parked_vehicles', 'group_roads', 'group_footpaths', 'offer_strand', 'free_build')))
        check(f'no_changed_pace_s{s}', 'native like history every 3 s' not in log(s) and 'FOOTPATH' not in log(s).upper().replace('GROUP_FOOTPATHS', ''))
    time.sleep(20)
    before = {s: summary for s, summary in ((s, dict(own=sum(r[OWNER] == 1 for r in records(s)), net=sum(r[OWNER] == 2 for r in records(s)))) for s in (0, 1))}; report['before'] = before
    began = len(calls(folder / 'calls.log'))
    known = {r[ID] for r in records(0)}; new = None
    def built():
        n = [r for r in records(0) if r[ID] not in known and r[OWNER] == 1 and r[STATE] != 0]; return n[0] if n else None
    for _ in range(6):
        refusals = log(0).count('CARGO refused command'); ds(0, 'cmd', 'puppet.cargo', 'request', '5015')
        new = until(lambda: built() or (log(0).count('CARGO refused command') > refusals and 'refused'), 90, 1)
        if new and new != 'refused': break
        new = None; time.sleep(5)
    report['built'] = new; live.require('generator_built', bool(new))
    oid = until(lambda: next((r[ONLINE] for r in records(0) if r[ID] == new[ID] and r[ONLINE]), None), 90, 1); report['online_id'] = oid
    live.require('uploaded_to_the_service', bool(oid)); at = time.time()
    got = until(lambda: standing(1, oid), 40, 1); report['copy_s1'] = got; report['copy_seconds'] = round(time.time() - at, 1)
    live.require('copy_in_the_visitors_game', bool(got) and got[0][OWNER] == 2)
    live.pictures('gameservice-copy')
    time.sleep(100)   # the service hands the visitor this area again and the game sends what it holds back for a while (it retries own structures every 120 s)
    check('one_copy_only', len(standing(1, oid)) == 1)
    trace = calls(folder / 'calls.log')
    made = [(b, a) for n, b, a in trace if n == 'createObject']
    ids = [m.group(1) for _, a in made for m in [re.search(r'"id":"(\w+)"', a)] if m]
    report['service_calls'] = {n: sum(c[0] == n for c in trace) for n in sorted({c[0] for c in trace})}
    minutes = (time.time() - live.entered) / 60
    busiest = max(((n, k) for n, k in report['service_calls'].items() if '/' not in n), key=lambda x: x[1], default=('', 0)); report['busiest_call'] = [*busiest, round(minutes, 1)]
    check('no_call_over_and_over', busiest[1] <= 2 * (4 + 4 * minutes))   # two games; the game's own pace is a few calls an area, then minutes apart
    report['uploads_since'] = [a[:160] for n, b, a in trace[began:] if n == 'createObject']
    check('uploaded_once', ids.count(oid) == 1 and len(ids) == len(set(ids)))
    places = [m.groups() for _, a in made for m in [re.search(r'"c":"([^"]+)","t":"(\w)".*?"l":\[(-?\d+),(-?\d+),(-?\d+)\]', a)] if m]
    host = [p[1:] for p in places if p[0] == live.ids[0]]; visitor = [p[1:] for p in places if p[0] == live.ids[1]]
    report['uploads'] = dict(host=len(host), visitor=len(visitor))
    mine = next((p for (b, a), p in zip(made, places) if f'"id":"{oid}"' in a), None)
    check('visitor_uploads_no_copy', bool(mine) and mine[0] == live.ids[0] and mine[1:] not in visitor)
    # Taken down by its builder: gone in both games, said once to each side.
    ds(0, 'cmd', 'puppet.cargo', 'unbuild', '1')
    check('builder_took_it_down', until(lambda: not standing(0, oid), 30, 1))
    check('gone_in_the_visitors_game', until(lambda: not standing(1, oid), 60, 2))
    trace = calls(folder / 'calls.log'); report['service_writes'] = [(n, b[:120]) for n, b, _ in trace[began:] if n in WATCHED][:60]
    check('taken_down_once', sum(n == 'deleteObject' and oid in b for n, b, _ in trace) == 1)
    group = calls(live.run / 'calls.log')
    report['group_calls'] = {n: sum(c[0] == n for c in group) for n in sorted({c[0] for c in group})}
    check('group_server_hears_no_game', not any('/gate/' in l for l in (live.run / 'calls.log').read_text(errors='replace').splitlines()))
    for s in (0, 1):
        report[f'proxy_s{s}'] = seen = audit(s); report[f'strandsay_s{s}'] = [l for l in log(s).splitlines() if l.startswith(('STRANDSAY', 'LIVEBUILD'))][-14:]
        check(f'only_ranking_and_roads_refused_s{s}', set(seen.get('SERVICE_REFUSED', [])) <= {'putRankingRecords', 'updateRankingRecords', 'deletePlayerRankingRecords', 'createRoad', 'reserveRoadUpload', 'refreshRoad', 'deleteRoads'})
        check(f'signed_in_under_the_list_s{s}', {'auth', 'getVersion'} <= set(seen.get('SERVICE_CALL', [])))
    check('alive', all(ds(s, 'alive') == 'True' for s in (0, 1)))
except BaseException:
    live.ok = False; report['error'] = traceback.format_exc()[-1500:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
