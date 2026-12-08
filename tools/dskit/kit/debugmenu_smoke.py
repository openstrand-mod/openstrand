#!/usr/bin/env python3
"""The in-game debug menu (F7, `debug_menu`; mod docs/debug-menu.md) in real games, driven through `puppet.menu`.

Two copies on a smoke openstrand-server (ep3-28h, group play as the batch smokes set it up, group_pings on): s0 drives the
menu, s1 is the other player a ping and the stand-in reach. Every step is soft: it records what it saw and the run goes
on, so one run reports every step (a step that throws is `STEP_ran: false` with its error in `step_errors`).

 1. pad `key F7` opens it: debug_menu.open, a DEBUGMENU panel opened line, draws up; a picture (`menu-open`) of the
    telop for the record (whether the text is cut is for a person to see: `record.telop_*`).
 2. `run move.by 0 10 0`: DEBUGMENU -> puppet.ride goto, RIDE goto done, the porter 10 m north (vehicles2_read rider:
    game axes, y north) within 1.5 m, east unchanged within 1.5 m. A second picture (`menu-log`, the menu's log lines).
 3. `run world.rain 60`: DEBUGMENU -> puppet.cargo rain 60, WEATHER test ... placed, and the weather smoke's reader
    (puppet.environment read, rain_from_map) below -0.5 within 60 s.
 5. `run players.peer`: DOUBLE command peer, a DOUBLE acquired event, the double within 2 m of s1's porter (the double's
    pose read as the peer smoke does); `run players.off` after it.
 6. `run diag.ui`: a `UI state:` line after the menu's line.
 7. `run enemies.alarm` (an action the menu lists as not built yet, NOT_YET): refused "not yet", posted unchanged, refused +1.
 8. `run group.ping`: the menu closes (pressed key 0x42), PING sent on s0 and PING from Host Sam on s1 (groupextras).
 9. `key back` (to the categories), `key down`, `key enter`, `key back`: level and category in mod_status follow.
10. For the record only (`record.*`, no check): the pad script's keyboard arrows while open (no focus); with the window
    focused, a real F7 and real Down/Enter/Esc through the menu's keyboard hook (SendInput, DS_REAL_KEYS); the pad's
    D-pad and the L3+R3 chord (pad `press LS+RS`).
 4. Last, as they call the game's own functions: `run bosses.catcher` and `run enemies.muleknock`; each must be posted
    and answered (a BT test / MULE test line); what the line says is recorded (nothing near is a pass).
11. The `puppet.debug` actions (mod docs/debug-menu.md "New actions"), each through `puppet.menu run`, each answered by a
    `DEBUGACTION` line; blood read from the game (groupstate.py blood, as the rescue and pull-free smokes read it):
    `porter.health` to half the maximum (blood read back within 1), then `porter.heal` (observed full, blood read at
    its maximum); `porter.stamina` and `porter.battery` (observed full: the mod reads the gauge back); `porter.material`
    0..5 one by one, 6 s apart (the mod's 5 s gap), and `cargo.bytype` with Resins (40), 0x0782598d, the cargo smoke's
    crate (each: queued, then the mod's own new world record of that key; no material reader exists in the kit);
    `vehicles.truck` and `vehicles.bike` 8 m ahead of the porter's facing, 1 m up (`run vehicles.truck 8 0 1`, the
    menu's ahead/right/up; the asked X Y Z is read off the menu's posted line): queued, the mod's actor-and-entity line,
    the live count of that vehicle unit in the actor manager (bossprobe_read.py actors) one higher, that unit's actor
    nearest the asked spot within 4 m and more than 5 m from the porter (a spot behind him overlapped him), and that
    actor with a body (an entity, LOD 2; the actor stood at the spot with none and nothing was drawn).
    `porter.health` is asked again for up to 10 s while the mod still checks its blood setter. A picture
    after the crates and after each vehicle, for the record. Boss replays are the bosses smoke's.
Then: both alive, and the standard ending (stop, configs, fault records, saves, verify, ep1).

Before a run: `debug_menu` is a new config key, so deploy the build with it first (`dskit deploy TAG` rebuilds and puts
the proxy in too when it differs). Usage: debugmenu_smoke.py TAG [--dry|--plan].
"""
import feature_smoke
# Registered here, not in feature_smoke.py, so this smoke merges beside other kit work without touching shared tables.
feature_smoke.FEATURES.setdefault('debugmenu', ('debug_menu', 'F7 opens the debug menu; its actions reach the command '
                                  'files once (teleport, rain, stand-in, UI line, ping, porter gauges, crates, vehicles), '
                                  'not-yet entries post nothing.'))
feature_smoke.GROUP_BATCH.add('debugmenu')
feature_smoke.RECORD_SHOTS.add('debugmenu')
from feature_smoke import entry
# The puppet.debug lines of step 11 (vehicles: 8 m ahead of the porter's facing, 0 right, 1 up; HALF: half his
# maximum blood), for the plan: they go through debug_action, which the plan's ds() scan shows only once.
DEBUG_LINES = ['puppet.menu run porter.health HALF', 'puppet.menu run porter.heal', 'puppet.menu run porter.stamina',
               'puppet.menu run porter.battery'] + [f'puppet.menu run porter.material {i}' for i in range(6)] + [
               f'puppet.menu run cargo.bytype {0x0782598d}', 'puppet.menu run vehicles.truck 8 0 1', 'puppet.menu run vehicles.bike 8 0 1']
entry('debugmenu', __doc__, __file__, extra=lambda: dict(debug_actions=DEBUG_LINES))
import math
import os
import re
import time
import traceback
from group_live import Live, until
live = Live('debugmenu', __import__('sys').argv[1], 47943)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
record = report.setdefault('record', {})
RAIN_S = 60
NORTH_M = 10
# mod testmode.cpp Materials: chiral crystals, metals, ceramics, chemicals, special alloys, resins (the largest crates)
MATERIALS = (0x3325515b, 0x485b9f46, 0x09e6bb84, 0x2b555a36, 0x0f0cdc02, 0x0ae5c9ac)
RESINS = 0x0782598d   # Resins (40), made live by the cargo smoke
AHEAD_M, UP_M = 8, 1   # the menu's default: 8 m ahead of the porter's facing, 1 m up
HEALTH_RETRY_S = 10
BLOOD_REGEN = 60   # what blood regains between the mod's set and the reader's read (+30 in about a second)


def configure(c, slot):
    c.update(debug_menu=True, group_pings=True)


def menu(slot=0):
    r = runtime.run(slot)
    return runtime.reader(slot, 'group_play_read.py', 'status', f"{r['created']:x}")['status']['debug_menu']


def after(slot, mark, pattern, seconds=15):
    """The first line matching pattern written since mark, waited for."""
    m = until(lambda: re.search(pattern, log(slot)[mark:], re.M), seconds, .5)
    return m.group(0) if m else None


def where(slot, *entities):
    return runtime.reader(slot, 'vehicles2_read.py', 'rider', *entities)


def rain_here():
    """The weather smoke's reader: the game's map condition at the porter (puppet.environment read, newest row)."""
    before = len(re.findall(r'"rain_from_map":', log(0)))
    ds(0, 'cmd', 'puppet.environment', 'read')
    row = until(lambda: (lambda rows: rows[-1] if len(rows) > before else None)(re.findall(r'"rain_from_map":([-\d.e]+)', log(0))), 15, .5)
    return float(row) if row is not None else None


def picture(name):   # for the record only: never judged
    try: return ds(0, 'shot', name)[-200:]
    except Exception as e: return 'no picture: ' + str(e)[-160:]


def real_keys(*steps):
    """SendInput to this copy's window (keys.py through ds keys with DS_REAL_KEYS=1); it stops unless the game is in front."""
    os.environ['DS_REAL_KEYS'] = '1'
    try: return ds(0, 'keys', *steps)[-160:]
    finally: os.environ.pop('DS_REAL_KEYS', None)


def changed(before, keys=('level', 'category', 'action', 'open'), seconds=4):
    """The menu's status once it differs from before in one of keys (or the last one read)."""
    return until(lambda: (lambda s: s if any(s[k] != before[k] for k in keys) else None)(menu()), seconds, .5) or menu()


def step(name, body):
    try:
        body()
    except Exception:
        check(name + '_ran', False)
        report.setdefault('step_errors', {})[name] = traceback.format_exc()[-900:]


def open_menu():
    s = menu()
    if not s['open']:
        ds(0, 'cmd', 'puppet.menu', 'open')
        s = until(lambda: (lambda t: t if t['open'] else None)(menu()), 8, .5) or menu()
    return s


def to_categories():
    """Back to the category list (level 0) with the menu open."""
    s = open_menu()
    for _ in range(3):
        if not s['open'] or s['level'] == 0:
            break
        ds(0, 'cmd', 'puppet.menu', 'key', 'back')
        s = changed(s)
    return s


def opens_with_f7():
    before = menu()
    report['status_before'] = before
    mark = len(log(0))
    ds(0, 'pad', 'key F7 300', 'wait 400')
    check('f7_logged_open', after(0, mark, r'^DEBUGMENU panel opened'))
    now = until(lambda: (lambda s: s if s['open'] and s['draws'] > before['draws'] else None)(menu()), 10, .5) or menu()
    report['status_open'] = now
    check('f7_opens', now['open'])
    check('telop_drawn', now['draws'] > before['draws'])
    time.sleep(1.5)   # the caption fades in
    record['telop_picture'] = picture('menu-open')
    record['telop_cut'] = 'look at the pictures menu-open and menu-log: is the last log line or the status line cut?'


def move_by():
    start = where(0)['pos']
    mark = len(log(0))
    ds(0, 'cmd', 'puppet.menu', 'run', 'move.by', '0', str(NORTH_M), '0')
    check('moveby_posted', after(0, mark, r'^DEBUGMENU -> puppet\.ride goto [-\d. ]+$'))
    check('moveby_goto_done', after(0, mark, r'^RIDE goto done', 20))
    time.sleep(3)
    end = where(0)['pos']
    report['moveby'] = dict(start=start, end=end, east=end[0] - start[0], north=end[1] - start[1], up=end[2] - start[2])
    check('moveby_north', abs(end[1] - start[1] - NORTH_M) < 1.5 and abs(end[0] - start[0]) < 1.5)
    record['menu_open_after_teleport'] = menu()['open']
    record['log_picture'] = picture('menu-log')


def rain():
    report['rain_before'] = rain_here()
    mark = len(log(0))
    ds(0, 'cmd', 'puppet.menu', 'run', 'world.rain', str(RAIN_S))
    check('rain_posted', after(0, mark, rf'^DEBUGMENU -> puppet\.cargo rain {RAIN_S}$'))
    check('rain_placed', after(0, mark, rf'^WEATHER test: rain for {RAIN_S} s .* placed$'))
    readings = []
    def wet():
        v = rain_here(); readings.append(v); return v is not None and v < -0.5
    check('rain_map_wet', until(wet, RAIN_S, 3))
    report['rain_readings'] = readings[-8:]


def peer():
    mark = len(log(0))
    ds(0, 'cmd', 'puppet.menu', 'run', 'players.peer')
    check('peer_posted', after(0, mark, r'^DEBUGMENU -> puppet\.double peer$'))
    check('peer_taken', after(0, mark, r'^DOUBLE command peer'))
    acquired = after(0, mark, r'^DOUBLE \{"event":"acquired","double":"(0x[0-9a-f]+)".*$', 30)
    check('peer_acquired', acquired)
    if acquired:
        body = re.search(r'"double":"(0x[0-9a-f]+)"', acquired)[1]
        time.sleep(2)
        seen = where(0, body)['entities'][body]
        partner = where(1)['pos']
        report['peer'] = dict(double=seen.get('pos'), partner=partner, error=seen.get('error'))
        check('peer_at_partner', 'pos' in seen and math.dist(seen['pos'], partner) < 2.0)
    mark = len(log(0))
    ds(0, 'cmd', 'puppet.menu', 'run', 'players.off')
    report['peer_off'] = after(0, mark, r'^DOUBLE command off.*$')
    report['peer_events'] = re.findall(r'^DOUBLE \{"event":"([a-z_]+)"', log(0), re.M)


def ui_line():
    mark = len(log(0))
    ds(0, 'cmd', 'puppet.menu', 'run', 'diag.ui')
    posted = after(0, mark, r'^DEBUGMENU -> puppet\.ui state$')
    check('ui_posted', posted)
    at = log(0).find('DEBUGMENU -> puppet.ui state', mark)
    line = after(0, at if at >= 0 else mark, r'^UI state: .*$')
    report['ui_line'] = line
    check('ui_state_logged', line)


NOT_YET = 'enemies.alarm'   # a later(...) action of mod/debugmenu.cpp (enemies.spawnmule was one until spawn came, 11-24)


def not_yet():
    before = menu()
    mark = len(log(0))
    ds(0, 'cmd', 'puppet.menu', 'run', 'enemies.alarm')   # NOT_YET, written out for the plan
    check('notyet_refused', after(0, mark, rf'^DEBUGMENU refused {re.escape(NOT_YET)}: not yet'))
    now = until(lambda: (lambda s: s if s['refused'] > before['refused'] else None)(menu()), 8, .5) or menu()
    report['notyet'] = dict(before={k: before[k] for k in ('posted', 'refused', 'runs')}, after={k: now[k] for k in ('posted', 'refused', 'runs')})
    check('notyet_posted_nothing', now['posted'] == before['posted'])
    check('notyet_refused_counted', now['refused'] == before['refused'] + 1)


def ping():
    check('pings_ready', until(lambda: 'PINGS on' in log(0), 30))
    open_menu()
    mark0, mark1 = len(log(0)), len(log(1))
    ds(0, 'cmd', 'puppet.menu', 'run', 'group.ping')
    check('ping_pressed', after(0, mark0, r'^DEBUGMENU pressed key 0x42'))
    check('ping_menu_closed', until(lambda: not menu()['open'], 8, .5))
    sent = after(0, mark0, r'^PING sent at ([-\d.]+),([-\d.]+),([-\d.]+).*$')
    got = after(1, mark1, r'^PING from Host Sam at ([-\d.]+),([-\d.]+),([-\d.]+).*$')
    report['ping'] = dict(sent=sent, received=got)
    check('ping_sent', sent)
    check('ping_received', got)


def navigate():
    s = to_categories()
    report['nav_start'] = s
    check('nav_at_categories', s['open'] and s['level'] == 0)
    ds(0, 'cmd', 'puppet.menu', 'key', 'down')
    down = changed(s)
    ds(0, 'cmd', 'puppet.menu', 'key', 'enter')
    entered = changed(down)
    ds(0, 'cmd', 'puppet.menu', 'key', 'back')
    back = changed(entered)
    report['nav'] = dict(down=down, enter=entered, back=back)
    check('nav_down_next_category', down['level'] == 0 and down['category'] != s['category'])
    check('nav_enter_opens_category', entered['level'] == 1 and entered['category'] == down['category'])
    check('nav_back_to_categories', back['open'] and back['level'] == 0 and back['category'] == down['category'])


def keyboard_and_pad():
    # (a) the pad script's keyboard arrows while open, no focus: the proxy feeds them as raw input.
    s = to_categories()
    ds(0, 'pad', 'key DOWN 150', 'wait 500')
    t = changed(s)
    record['pad_keys_reach_menu'] = dict(moved=t['category'] != s['category'], before=s['category'], after=t['category'])
    # (b) real keys: the hook goes in when the menu opens with the window in front, so close, focus, open.
    if t['open']:
        ds(0, 'cmd', 'puppet.menu', 'close')
        until(lambda: not menu()['open'], 8, .5)
    record['focus'] = real_keys('focus', 'wait:500')
    record['real_f7'] = real_keys('focus', 'tap:76:200')   # F7 is virtual key 0x76 (keys.py reads two hex digits)
    s = changed(dict(menu(), open=False), keys=('open',))
    record['real_f7_opens'] = s['open']
    s = to_categories()   # puppet.menu open (focused) when the real F7 did not open it
    real = {}
    if s['open'] and s['level'] == 0:
        real['keys_down'] = real_keys('focus', 'tap:DOWN')
        d = changed(s)
        real['down_moved'] = d['category'] != s['category']
        if d['open'] and d['level'] == 0:
            real['keys_enter'] = real_keys('focus', 'tap:ENTER')
            e = changed(d)
            real['enter_opened'] = e['level'] == 1
            if e['open']:   # Esc only while the menu has the keyboard: otherwise the game would take it
                real['keys_esc'] = real_keys('focus', 'tap:ESC')
                real['esc_back'] = changed(e)['level'] == 0
    record['real_keys'] = real
    # (c) the virtual pad's D-pad and the L3+R3 chord: the mod reads xinput itself, only with the window in front.
    s = to_categories()
    real_keys('focus')
    ds(0, 'pad', 'press DOWN 150', 'wait 400')
    d = changed(s)
    record['pad_dpad_reaches_menu'] = dict(moved=d['category'] != s['category'], before=s['category'], after=d['category'])
    real_keys('focus')
    ds(0, 'pad', 'press LS+RS 300', 'wait 500')
    c = changed(d, keys=('open',))
    record['pad_chord_toggles'] = dict(open_before=d['open'], open_after=c['open'])
    if menu()['open']:
        ds(0, 'cmd', 'puppet.menu', 'close')


def game_functions():
    for action, verb, answer in (('bosses.catcher', 'catcher 0', r'^BT test: .*$'), ('enemies.muleknock', 'mule 0', r'^MULE test.*$')):
        name = action.split('.')[1]
        mark = len(log(0))
        ds(0, 'cmd', 'puppet.menu', 'run', action)
        check(name + '_posted', after(0, mark, rf'^DEBUGMENU -> puppet\.cargo {verb}$'))
        line = after(0, mark, answer)
        record[name] = line   # "no catcher" / "none standing" here is a pass: the line shows the handler ran it
        check(name + '_answered', line)


def debug_action(action, *values, seconds=15):
    """`puppet.menu run ACTION VALUES`: (posted line, first DEBUGACTION answer, mark)."""
    mark = len(log(0))
    ds(0, 'cmd', 'puppet.menu', 'run', action, *[str(v) for v in values])
    posted = after(0, mark, rf'^DEBUGMENU -> puppet\.debug {re.escape(action)}\b.*$')
    # the action's own answer, not a later line of an earlier crate or vehicle (those are waited for by name)
    answer = after(0, mark, r'^DEBUGACTION (?!observed: (?:cargo key|actor and entity)|refused: (?:cargo|vehicle) request timed out)'
                            r'(?:observed|queued|refused): .*$', seconds)
    return posted, answer, mark


def blood_now():
    try: return runtime.reader(0, 'groupstate.py', 'blood')
    except Exception as e: return dict(error=str(e)[-160:])


def porter_gauges():
    before = blood_now()
    report['blood_before'] = before
    check('blood_read', 'maximum' in before)
    target = int(before['maximum'] // 2) if 'maximum' in before else 100
    # the first ask came while the mod still checked its blood setter ("ask again in a second") and was refused.
    # A newer mod queues it ("queued: blood ... once the setter is checked") and logs `observed: blood` later; an older
    # one refuses: ask again, for up to HEALTH_RETRY_S.
    tries, set_line, deadline = [], None, time.time() + HEALTH_RETRY_S
    while set_line is None:
        posted, answer, mark = debug_action('porter.health', target)
        tries.append(answer)
        if answer and answer.startswith('DEBUGACTION queued: blood'):
            set_line = after(0, mark, r'^DEBUGACTION (?:observed: blood|refused: (?:blood not set|the game.s blood setter)).*$', 20) or ''
        elif answer and 'still being checked' in answer and time.time() < deadline:
            time.sleep(1)
        else:
            set_line = answer or ''
    low = blood_now()   # at once: blood comes back by itself (500 set, 530.1 read a moment later)
    report['health'] = dict(target=target, tries=tries, answer=set_line, blood=low)
    check('health_posted', posted)
    check('health_observed', set_line.startswith('DEBUGACTION observed: blood'))
    check('health_lowered', target - 1 <= low.get('value', -1e9) <= target + BLOOD_REGEN)
    posted, answer, _ = debug_action('porter.heal')
    healed = blood_now()
    report['heal'] = dict(answer=answer, blood=healed)
    check('heal_posted', posted)
    check('heal_observed', answer and answer.startswith('DEBUGACTION observed: gauge full'))
    check('heal_full', 'value' in healed and healed['value'] >= healed['maximum'] - 0.01 and healed['value'] > low.get('value', 1e9))
    for action, observed in (('porter.stamina', 'gauge full'), ('porter.battery', 'porter battery full')):
        name = action.split('.')[1]
        posted, answer, _ = debug_action(action)
        report[name] = answer
        check(name + '_posted', posted)
        check(name + '_observed', answer and answer.startswith('DEBUGACTION observed: ' + observed))


def crate(action, value, key):
    """One crate: queued for KEY, then the mod's line for a new world crate of that key (it reads the cargo table)."""
    posted, answer, mark = debug_action(action, value)
    made = after(0, mark, rf'^DEBUGACTION observed: cargo key {key} .*$', 15)
    return dict(posted=posted, answer=answer, made=made)


def crates():
    rows = {}
    for index, key in enumerate(MATERIALS):
        rows[index] = crate('porter.material', index, key)
        time.sleep(6)   # the mod's Dropper: one request every 5 s
    report['materials'] = rows
    check('materials_posted', all(r['posted'] for r in rows.values()))
    check('materials_queued', all((r['answer'] or '').startswith(f'DEBUGACTION queued: real cargo key {MATERIALS[i]}') for i, r in rows.items()))
    check('materials_made', all(r['made'] for r in rows.values()))
    resins = crate('cargo.bytype', RESINS, RESINS)
    report['bytype'] = resins
    check('bytype_posted', resins['posted'])
    check('bytype_queued', (resins['answer'] or '').startswith(f'DEBUGACTION queued: real cargo key {RESINS}'))
    check('bytype_made', resins['made'])
    record['crates_picture'] = picture('debug-crates')


def vehicle_units():
    """The porter's place, live actors per vehicle unit class of the actor manager, and those units' actors."""
    probe = runtime.reader(0, 'bossprobe_read.py', 'actors', '1')
    classes = {u['index']: u.get('cls') or '' for u in probe['units']}
    units = {}
    for u in probe['units']:
        if 'Vehicle' in classes[u['index']]: units[classes[u['index']]] = units.get(classes[u['index']], 0) + u['live']
    actors = [dict(a, unit_cls=classes.get(a['unit'], '')) for a in probe['actors'] if 'Vehicle' in classes.get(a['unit'], '')]
    return probe['porter_at'], units, actors


def vehicle(kind):
    """AHEAD_M ahead of the porter's facing, UP_M up (the menu's ahead/right/up); the asked spot is read off the menu's
    own posted line (it turns ahead into X Y Z from the porter's facing)."""
    at, units_before, _ = vehicle_units()
    posted, answer, mark = debug_action('vehicles.' + kind, AHEAD_M, 0, UP_M)
    spot = re.search(r'vehicles\.\w+ ([-\d.]+) ([-\d.]+) ([-\d.]+)', posted or '')
    target = [float(v) for v in spot.groups()] if spot else None
    made = after(0, mark, r'^DEBUGACTION (?:observed: actor and entity|refused: vehicle request timed out).*$', 30)
    time.sleep(2)
    _, units_after, actors = vehicle_units()
    mine = lambda cls: ('Truck' in cls) == (kind == 'truck')   # the bike unit's class name is recorded, not assumed
    grew = [cls for cls, live in units_after.items() if live > units_before.get(cls, 0) and mine(cls)]
    near = sorted(((math.dist(a['actor_at'], target), a) for a in actors if target and 'actor_at' in a and mine(a['unit_cls'])),
                  key=lambda pair: pair[0])
    clear = math.dist(near[0][1]['actor_at'][:2], at[:2]) if near else None   # the new vehicle from the porter, on the ground plane
    # the actor stood at the asked spot but nothing was drawn: its body (entity, LOD 2) is what makes a vehicle
    new = near[0][1] if near else {}
    body = new.get('body') or {}
    actor = dict(actor=new.get('actor'), lod=new.get('lod'), cls=new.get('actor_cls'), entity=body.get('entity'), body_error=body.get('error'))
    report['vehicle_' + kind] = dict(porter=at, target=target, answer=answer, made=made, units_before=units_before,
                                    units_after=units_after, grew=grew, nearest=near[0][0] if near else None, from_porter=clear,
                                    actor=actor)
    check(kind + '_posted', posted)
    check(kind + '_queued', (answer or '').startswith('DEBUGACTION queued: UNVERIFIED actor-backed vehicle ydebug-'))
    check(kind + '_actor_seen', made and 'observed' in made)
    check(kind + '_unit_live_grew', grew)
    check(kind + '_near_asked_spot', near and near[0][0] < 4.0)
    check(kind + '_clear_of_porter', clear is not None and clear > AHEAD_M - 3)   # east 4 north -9 overlapped him
    check(kind + '_has_body', actor['entity'] is not None and actor['lod'] == 2)
    record[kind + '_picture'] = picture('debug-' + kind)


def vehicles():
    vehicle('truck')
    vehicle('bike')


try:
    live.setup(configure)
    check('menu_ready', until(lambda: 'DEBUGMENU panel on: F7' in log(0), 60))
    first = menu()
    check('menu_on', first['on'] and first['ready'])
    for name, body in (('f7', opens_with_f7), ('moveby', move_by), ('rain', rain), ('peer', peer), ('ui', ui_line),
                       ('notyet', not_yet), ('ping', ping), ('nav', navigate), ('keyboard', keyboard_and_pad),
                       ('game_functions', game_functions), ('porter', porter_gauges), ('crates', crates),
                       ('vehicles', vehicles)):
        step(name, body)
    report['status_end'] = menu()
    report['menu_log'] = re.findall(r'^DEBUGMENU .*$', log(0), re.M)[-40:]
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
