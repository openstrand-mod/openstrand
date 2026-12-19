#!/usr/bin/env python3
"""A carried case moves from giver to receiver once; server handover is done.

Two group-play copies on openstrand-server, ep3-28h. State assertions use memory readers,
server responses and game-thread state reads. Usage: handover_smoke.py TAG [--dry|--plan].
"""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
from feature_smoke import entry, Runtime
entry('handover', __doc__, __file__)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
N = __import__('kitenv').N + ''; DS = __import__('kitenv').DS + ''; TOOLS = Path(__import__('kitenv').TOOLS); W = Path(__import__('kitenv').W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); PY = list(__import__('kitenv').WINPY)
base = sys.argv[1]; report = {'tag': base}; ok = True; t0 = time.time()
PORT = 47941; RPORT = 47942; KEY = 'ho' + re.sub(r'\W', '', base)
RUN = __import__('kitenv').run_dir(f'ho-{base}')
RESINS = 0x0782598d
tag = base + 'a'
def check(name, value):
    global ok
    report[name] = value if isinstance(value, (bool, int, float, str, list, dict)) else bool(value); ok = ok and bool(value)
import smokelib
ds = smokelib.ds_runner(lambda: tag, runtime=lambda: runtime)
until = smokelib.until_every(2)
run = lambda slot: runtime.run(slot)
log = smokelib.Logs(run)
def http(method, path, body=None, token='', header='Authorization'):
    code = ("import json,sys,urllib.request as u\nb=sys.argv[3].encode() if sys.argv[3] else None\nr=u.Request(sys.argv[2],data=b,method=sys.argv[1])\n"
            "sys.argv[4] and r.add_header(sys.argv[5],('Bearer ' if sys.argv[5]=='Authorization' else '')+sys.argv[4])\nprint(u.urlopen(r,timeout=5).read().decode())")
    r = subprocess.run(PY + ['-c', code, method, f'http://127.0.0.1:{PORT}/{KEY}{path}', json.dumps(body) if body is not None else '', token or '', header], capture_output=True, text=True, timeout=20)
    return json.loads(r.stdout) if r.stdout.strip() else {}
def carried(slot):
    return {int(k): v for k, v in runtime.reader(slot, 'groupstate.py', 'carry').items()}
def server_log(): return (RUN / 'events.log').read_text(errors='replace') if (RUN / 'events.log').exists() else ''
runtime = Runtime('handover', base, N, DS, TOOLS, W, LAB, RUN)
import epiccopy   # DS_EPIC_SLOT, DS_XBOX_SLOT: a store copy's data folder in that copy's place
mods = [epiccopy.folder(s) / 'redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
tokens = [None, None]; session = 0
ACCOUNTS = ('hostsam', 'visitsam')
def configure(i):
    global session
    c = runtime.config(originals[i]); session = session or c['session']
    c.update(server='127.0.0.1', session=session, game_thread=True, puppet_probe=True, partner_tag=True, others=32, relay=f'127.0.0.1:{RPORT}', relay_key=KEY, relay_mode='broadcast', player_id=201 + i,
             nickname=('Host Sam', 'Visiting Sam')[i], online_server=f'http://127.0.0.1:{PORT}/{KEY}/k/{ACCOUNTS[i]}/auth/ds', virtual_pad=True, strand_token=tokens[i], strand_notices=True,
             group_handover=True, others_gear=True, others_carry=4)
    t = mods[i].with_suffix('.tmp'); t.write_text(json.dumps(c)); t.replace(mods[i])
def launch(slot):
    report[f'launch{slot}-{tag}'] = ds(slot, 'launch')[-60:]
    return 'AUTO in game' in (ds(slot, 'wait', 'AUTO in game', '240') or '')
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    runtime.spawn(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY, '--name', 'Camp', '--policy', 'friends'],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, .4)))
    for i, (who, shown) in enumerate(zip(ACCOUNTS, ('Host%20Sam', 'Visiting%20Sam'))):
        http('GET', f'/k/{who}/auth/ds?provider=steam&display_name={shown}&code=00'); tokens[i] = http('POST', '/coop/notice-token', {'player': who}).get('token')
    check('tokens', all(tokens))
    tag = base + 'b'; configure(0); configure(1)
    for s in (1, 0): check(f'in_world_s{s}', launch(s))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('handover_on', bool(until(lambda: all('HANDOVER on' in log(s) for s in (0, 1)), 90)))
    check('see_each_other', bool(until(lambda: all(re.search(r'OTHERS near 1 connected 1 bodies made 1 shown 1', log(s)) for s in (0, 1)), 60)))
    # The visitor stands west of the host, within the 4 m reach and off the spot where the crate lands.
    ds(0, 'cmd', 'puppet.ride', 'place', '1058', '410', '143.63', '180'); ds(1, 'cmd', 'puppet.ride', 'place', '1056', '410', '143.63', '0')
    time.sleep(15)
    # An ordinary crate on the host's back: the kit's create (a kind-7 world record 2 m behind him, about 1060,410), then
    # the game's own E pick-up (as orderput). The kit's give made nothing on the porter in ep3-28h.
    ds(0, 'cmd', 'puppet.cargo', 'create', str(RESINS))
    check('host_given', bool(until(lambda: 'CARGO create id=' in log(0), 20))); time.sleep(4)
    got = False
    for x, y, h in (('1059.10', '410', '0'), ('1060.90', '410', '180'), ('1060', '409.10', '90'), ('1060', '410.90', '270')):
        ds(0, 'cmd', 'puppet.ride', 'place', x, y, '143.63', h); time.sleep(3)
        ds(0, 'pad', 'tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 3000')
        if until(lambda: RESINS in (carried(0) or {}), 8, 2): got = True; break
    check('setup_case_on_host', got)
    if not got: raise SystemExit
    ds(0, 'cmd', 'puppet.ride', 'place', '1058', '410', '143.63', '180'); time.sleep(4)
    before = [until(lambda: carried(s), 30, 2) or {} for s in (0, 1)]; report['carried_before'] = [{hex(k): v for k, v in b.items()} for b in before]
    # The host's H: an offer to the visitor (the nearest within 4 m).
    ds(0, 'pad', 'key H 250', 'wait 500')
    offer = until(lambda: re.search(r'^HANDOVER offer (\w+) item (\d+) \(record (\d+)\) to (\w+)', log(0), re.M), 20, 1)
    check('offer_sent', bool(offer)); item = int(offer.group(2)) if offer else 0; report['item'] = hex(item)
    check('offer_on_server', bool(until(lambda: re.search(r'^HANDOVER offer \w+ is (h\w+)', log(0), re.M), 20, 1)))
    report['offer_info_s1'] = until(lambda: [line for line in runtime.reader(1, 'groupstate.py', 'info') if 'Host Sam offers' in line], 15)
    check('offer_in_game_info', any('Host Sam' in line and 'offer' in line.lower() for line in (report['offer_info_s1'] or [])))
    check('offer_shown_s1', bool(until(lambda: re.search(r'^HANDOVER offer h\w+ from Host Sam shown', log(1), re.M), 20, 1)))

    # The visitor's H: taken; out of the host's load, into the visitor's.
    ds(1, 'pad', 'key H 250', 'wait 500')
    check('accepted_s1', bool(until(lambda: 'HANDOVER accepted ' in log(1), 20, 1)))
    check('removed_s0', bool(until(lambda: re.search(r'^HANDOVER h\w+: removed, released', log(0), re.M), 30, 1)))
    check('handed_s0', bool(until(lambda: 'HANDOVER handed ' in log(0), 20, 1)))
    check('received_s1', bool(until(lambda: 'HANDOVER received ' in log(1), 30, 1)))
    check('set_down_at_feet', 'down at their feet' in log(1))   # the taker's case is a crate at his feet
    time.sleep(5)
    # The visitor picks the crate at his feet up with the game's own E (as the host did), then both loads are read.
    if item:
        for _ in range(3):
            ds(1, 'pad', 'tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 3000')
            if until(lambda: (carried(1) or {}).get(item, 0) > before[1].get(item, 0), 8, 2): break
    after = [carried(s) or {} for s in (0, 1)]; report['carried_after'] = [{hex(k): v for k, v in a.items()} for a in after]
    # the host's count by item, or in all when the reader gave the handed record no hash before (i1/b2: listed as 0x0, then gone)
    check('host_lost_one', bool(item) and (after[0].get(item, 0) == before[0].get(item, 0) - 1
          or (before[0].get(item, 0) == 0 and before[0].get(0, 0) >= 1 and sum(after[0].values()) == sum(before[0].values()) - 1)))
    check('visitor_gained_one', bool(item) and after[1].get(item, 0) == before[1].get(item, 0) + 1)
    mine = http('GET', '/coop/handover?relay=' + format(201, '016x'), token=tokens[0], header='X-Coop-Token').get('mine', [])
    report['server_mine'] = mine; check('server_done', any(e.get('id') == (re.search(r'^HANDOVER offer \w+ is (h\w+)', log(0), re.M).group(1)) and e.get('state') == 'done' for e in mine))
    check('server_log', bool(re.search(r'handover h\w+ released by Host Sam', server_log())) and bool(re.search(r'handover h\w+ received by Visiting Sam', server_log())))

    report['lines_s0'] = [l for l in log(0).splitlines() if l.startswith(('HANDOVER', 'CARGO give'))][-10:]
    report['lines_s1'] = [l for l in log(1).splitlines() if l.startswith('HANDOVER')][-10:]
    check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: ok = False
except Exception as error:
    import traceback; ok = False; report['error'] = traceback.format_exc()[-600:]
finally:
    runtime.cleanup(mods, originals, check)
    report['pass'] = ok; report['seconds'] = round(time.time() - t0)
    print(json.dumps(report, indent=1, ensure_ascii=False)); sys.exit(0 if ok else 1)
