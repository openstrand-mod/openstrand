#!/usr/bin/env python3
"""B8 acceptance: two copies, one shared story order, the order gate and the wide lock (docs/reference/features/order-gate.md).

Usage: ordergate_smoke.py TAG [--dry|--plan]   (`dskit smoke ordergate TAG`; ORDERGATE_APPLY=off for the second run).

The run reuses the established C1 checkpoint and order key: the story order under way in the `story-20-order14-split`
save is native mission 120 (0x78), display order 14, at Port Knot City (kit/deliver_smoke.py and the established C1 checkpoint record).
No order is completed by this smoke: it reads the order table with the read-only `ordertimers_read.py`, and the only
game-state request it sends is the game's own order start/fail request through the supported lab verb
`puppet.cargo order` (the default run does not even need the start when the checkpoint already has the order under
way). It never writes raw memory or a save field.

What the default run (`ORDERGATE_APPLY=on`) does:

 1. both copies are launched to the title screen on the checkout's own server (friends preset, `story_save=on`,
    `cargo=on`); the titleflow Continue/Load gate is installed in both. The host holds `titleflow gate`, the guest's
    ordinary Continue through `pad.script` is refused (`TITLEFLOW refused title load slot 15 255 ...`), the host sends
    `titleflow allow continue`, and both copies enter the world with their own saves. This is the load refusal check
    (the titleflow smoke's live-proven recipe, reused here);
 2. with `order_gate` and `order_gate_apply` on in both, the shared order is in progress in each copy. The holder rule
    makes one copy log `ORDERGATE claimed order 120` and the other `ORDERGATE order 120 is held by ...: this game
    follows`. The claim is read back from the logs (and the follower's server event view when it answers);
 3. expiration (default) or release: the holder copy is stopped by its recorded identity only and, after the claim
    lease (`ClaimKeepSeconds`, 40 s), the follower claims the order itself (`ORDERGATE claimed order 120`); with
    `ORDERGATE_RELEASE=giveup` the holder instead gives the order up through the game's own fail request and the
    follower claims at once (`ORDERGATE let go of order ...`);
 4. the wide lock is captured, not driven: a followed cutscene opening it needs a different checkpoint (`order16`'s
    recipe: order 15 done and mission 130 not started) and a native story-order start/success call. On this checkpoint
    neither is known, so the capture records the exact missing proof instead of claiming the lock ran.

The second run (`ORDERGATE_APPLY=off`) launches the same copies with `order_gate` on and `order_gate_apply` off. The
log must say `ORDERGATE on: story order claims are said and counted (the detours are off: order_gate_apply)`: with no
detour installed, a native order call is never held back. Claims are still said and counted. No native call is made
there either; the capture names that as the missing proof rather than bypassing the save or the progression guard.

Ending: the standard checked ending (stop by recorded identity, restore configs, fault records, real-save comparison,
both slots verified, ep1 restored). The holder stopped for the expiration test is stopped once and never restarted.
"""
import json
import os
import re
import sys
import time
import traceback
from pathlib import Path

from feature_smoke import entry

MISSION_DEFAULT = 120              # 0x78: display order 14 in the story-20-order14-split save (C1 Port Knot)
DISPLAY_DEFAULT = 14
BASELINE_DEFAULT = 'story-20-order14-split'
WORLD_DEFAULT = 'story-22-order14-friends-done'
PORT = 48088
CONTINUE = (15, 255)               # world/orderflags.h TitleSaveContinueType/TitleSaveContinueIndex
CUT_DONE = re.compile(r'^CUTFOLLOW the followed cutscene .+ is over here$', re.M)
CLAIMED = re.compile(r'^ORDERGATE claimed order (?P<mission>\d+)$', re.M)
HELD = re.compile(r'^ORDERGATE order (?P<mission>\d+) is held by (?P<name>.+?): this game follows$', re.M)
RELEASED = re.compile(r'^ORDERGATE let go of order (?P<mission>\d+): it is no longer in progress here$', re.M)
ON = re.compile(r'^ORDERGATE on: (?P<what>.*)$', re.M)
REFUSED = re.compile(r'^ORDERGATE refused (?P<call>start|success) of order (?P<mission>\d+): (?P<why>.*)$', re.M)
TITLE_GATE = 'TITLEFLOW Continue/Load gate detour installed'
TITLE_REFUSED = re.compile(r'^TITLEFLOW refused title load slot (?P<type>\d+) (?P<index>\d+): (?P<why>.*)$', re.M)
TITLE_RELEASE = re.compile(r'^TITLEFLOW synchronized load nonce \d+ slot (?P<type>\d+) (?P<index>\d+): asked the game to load$', re.M)
STATUS = re.compile(r'^TITLEFLOW status: (.*)$', re.M)
BASELINE_RE = re.compile(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,63}')
NAME_RE = re.compile(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,63}')


def settings(env=os.environ):
    """The scenario's inputs and waits from the environment; invalid values are refused before any live action."""
    apply = str(env.get('ORDERGATE_APPLY', 'on')).strip().lower()
    if apply not in ('on', 'off'):
        raise ValueError('ORDERGATE_APPLY must be on or off')
    release = str(env.get('ORDERGATE_RELEASE', 'expiry')).strip().lower()
    if release not in ('expiry', 'giveup'):
        raise ValueError('ORDERGATE_RELEASE must be expiry or giveup')
    baseline = str(env.get('ORDERGATE_BASELINE', BASELINE_DEFAULT)).strip()
    world = str(env.get('ORDERGATE_WORLD', WORLD_DEFAULT)).strip()
    if not BASELINE_RE.fullmatch(baseline):
        raise ValueError('ORDERGATE_BASELINE must be a test save name')
    if not NAME_RE.fullmatch(world):
        raise ValueError('ORDERGATE_WORLD must be a test save name')
    try:
        mission = int(env.get('ORDERGATE_MISSION', MISSION_DEFAULT))
        display = int(env.get('ORDERGATE_DISPLAY', DISPLAY_DEFAULT))
        wide_s = int(env.get('ORDERGATE_WIDE_S', '30'))
        per_slot = str(env.get('ORDERGATE_PER_SLOT', '1')).strip()
        title_wait = float(env.get('ORDERGATE_TITLE_WAIT_S', '300'))
        world_wait = float(env.get('ORDERGATE_WORLD_WAIT_S', '300'))
        claim_wait = float(env.get('ORDERGATE_CLAIM_WAIT_S', '60'))
        expiry_wait = float(env.get('ORDERGATE_EXPIRY_WAIT_S', '90'))
    except (TypeError, ValueError):
        raise ValueError('ORDERGATE_MISSION/DISPLAY/WIDE_S and the waits must be numbers')
    if not 1 <= mission < (1 << 20):
        raise ValueError('ORDERGATE_MISSION must be 1..1048575 (native mission id)')
    if not 1 <= display <= 9999:
        raise ValueError('ORDERGATE_DISPLAY must be 1..9999')
    if not 0 <= wide_s <= 300:
        raise ValueError('ORDERGATE_WIDE_S must be 0..300')
    if per_slot not in ('0', '1'):
        raise ValueError('ORDERGATE_PER_SLOT must be 0 or 1')
    for name, value, low, high in (('TITLE_WAIT_S', title_wait, 30, 900), ('WORLD_WAIT_S', world_wait, 30, 900),
                                   ('CLAIM_WAIT_S', claim_wait, 10, 300), ('EXPIRY_WAIT_S', expiry_wait, 45, 300)):
        if not low <= value <= high:
            raise ValueError(f'ORDERGATE_{name} must be {low}..{high}')
    return dict(apply=apply, release=release, baseline=baseline, world=world, per_slot=per_slot == '1', mission=mission,
                mission_hex=format(mission, 'X'), display=display, wide_s=wide_s, title_wait_s=title_wait,
                world_wait_s=world_wait, claim_wait_s=claim_wait, expiry_wait_s=expiry_wait)


def baseline_args(s):
    return [s['baseline'], '--per-slot'] if s['per_slot'] else [s['baseline']]


def missing_seeds(state, s):
    base = Path(state) / 'save-baselines'
    needed = [base / s['baseline'], base / (s['baseline'] + '-s1') if s['per_slot'] else None,
              base / s['world'] / 'server-world.json']
    return [str(path) for path in needed if path is not None and not path.exists()]


def plan_extra():
    s = settings()
    return dict(copies=2, writes_game=True, live_verified=False,
                baseline=' '.join(baseline_args(s)),
                seed_baselines=[s['baseline']] + ([s['baseline'] + '-s1'] if s['per_slot'] else []) +
                               [s['world'] + '/server-world.json'],
                server=dict(port=PORT, policy='cargo=on'),
                order=dict(display=s['display'], mission=s['mission'], mission_hex=s['mission_hex'],
                           source='C1 Port Knot: story-20-order14-split, native mission 120 (0x78), display 14'),
                mode=s['apply'], release=s['release'], wide_s=s['wide_s'],
                steps=[
                    'both copies: savebase ' + ' '.join(baseline_args(s)) +
                    '; one loopback openstrand-server seeded with ' + s['world'] + '/server-world.json',
                    'both: order_gate on with order_gate_apply ' + ('on' if s['apply'] == 'on' else 'off') +
                    ', share_story_cases, case_ledger, group_orders, cutscene_follow',
                    ('both: launch to the title; title_flow_apply installs the Continue/Load gate in both' if s['apply'] == 'on'
                     else 'both: launch and load the save (no title gate in the apply-off run)'),
                    ('host titleflow gate; guest pad.script Continue refused; host titleflow allow continue; both enter the world'
                     if s['apply'] == 'on' else 'both: wait for AUTO in game and the world'),
                    'read the order table (ordertimers_read.py, read-only) and the ORDERGATE on line in both copies',
                    'wait for one copy to say ORDERGATE claimed order ' + str(s['mission']) +
                    ' and the other to say ORDERGATE order ' + str(s['mission']) + ' is held by NAME: this game follows',
                    ('expiration: stop the holder by its recorded identity only; wait for the follower to claim after the 40 s lease'
                     if s['release'] == 'expiry' else
                     "release: the holder gives the order up through the game's own fail request; wait for the follower to claim"),
                    ('apply off: the log must say the detours are off; claims are still said; no ORDERGATE refusal is possible'
                     if s['apply'] == 'off' else 'capture the wide lock read-only: a followed cutscene and a native order call are the missing proof'),
                    'ending: stop, configs restored, fault records, real saves compared, both slots verified, ep1 restored'],
                findings=['claims (holder copy, follower copy, the exact ORDERGATE lines)',
                          'expiration (the stopped holder, the follower\'s new claim and its delay)',
                          'server claim event in the follower\'s GET /coop/events when it answers',
                          'apply-off state (the exact detour-off line and any refusal lines)',
                          'wide-lock read-only capture (the configured window, any CUTFOLLOW end and ORDERGATE wide refusal, else the exact missing proof)'])


def gate_state(text):
    """The newest ORDERGATE on line: on, whether the detours are installed (None when unavailable)."""
    rows = ON.findall(text or '')
    if not rows:
        return None
    what = rows[-1]
    return dict(what=what, apply='detours installed' in what, off='detours are off' in what)


def claim_state(text, mission):
    """What one game's log says about MISSION: claimed, the holder it follows, and the release line."""
    return dict(claimed=any(int(m.group('mission')) == mission for m in CLAIMED.finditer(text or '')),
                held=next((m.group('name') for m in HELD.finditer(text or '') if int(m.group('mission')) == mission), None),
                released=any(int(m.group('mission')) == mission for m in RELEASED.finditer(text or '')))


def judge_claims(texts, mission):
    """The holder and follower slots of MISSION, or None while the claim is not observable in two copies.

    The holder is the copy that logged `claimed` without being the one that logged `is held by`; the follower is the
    copy that logged the held-by line. The two must differ. A copy that both claims and follows is a broken log, not a
    verdict (the Holder drops a claim when it learns of another holder)."""
    states = {slot: claim_state(text, mission) for slot, text in texts.items()}
    followers = [slot for slot, row in states.items() if row['held']]
    claimants = [slot for slot, row in states.items() if row['claimed']]
    if len(followers) != 1 or len(claimants) != 1 or followers[0] == claimants[0]:
        return None
    follower, holder = followers[0], claimants[0]
    return dict(holder=holder, follower=follower, holder_name=states[follower]['held'],
                states={str(slot): row for slot, row in states.items()})


def refusals(text, mission=None):
    """Every ORDERGATE refusal line, filtered to MISSION when given."""
    out = []
    for m in REFUSED.finditer(text or ''):
        if mission is None or int(m.group('mission')) == mission:
            out.append(dict(call=m.group('call'), mission=int(m.group('mission')), why=m.group('why'), line=m.group(0)))
    return out


def wide_capture(texts, wide_s):
    """Read-only verdict of the wide lock over the run's logs (never a claim that it ran).

    The lock opens when a followed cutscene ends (`CUTFOLLOW the followed cutscene ... is over here`), and a refusal
    names `the wide lock after a followed cutscene`. Without both lines the exact missing proof is returned."""
    ends = [m.group(0) for text in texts.values() for m in CUT_DONE.finditer(text or '')]
    wide = [row for text in texts.values() for row in refusals(text) if 'wide lock' in row['why']]
    if wide:
        return dict(status='observed', cutscene_ends=ends, refusals=wide)
    if ends:
        return dict(status='missing_native_call', cutscene_ends=ends, refusals=[],
                    missing='a native story-order start or success call in the follower\'s game inside the '
                            f'{wide_s} s wide window; the C1 deliver chain is the mod\'s own call (Bypass)')
    return dict(status='missing_trigger', cutscene_ends=[], refusals=[],
                missing=('a followed cutscene end and a native story-order start/success call. This checkpoint '
                         '(story-20-order14-split) has no followed-cutscene trigger; story-recipes order16 needs a '
                         'save with order 15 done and mission 130 not started, so the wide lock cannot be opened here '
                         'without changing the checkpoint'))


def order_row(data, mission):
    """The order row of MISSION in an ordertimers_read.py document (None when absent or unreadable)."""
    orders = (data or {}).get('orders') or {}
    return (orders.get('entries') or {}).get(format(mission, 'X'))


# ---- the live run (kit modules are imported only after entry() handled --dry) --------------------------------


def run():
    tag = sys.argv[1]
    s = settings()
    import kitenv
    from group_live import Live, until

    missing = missing_seeds(kitenv.STATE, s)
    if missing:
        print(json.dumps({'missing_inputs': missing,
                          'needed': 'ORDERGATE_BASELINE and its -s1 test save, and ORDERGATE_WORLD/server-world.json'},
                         indent=1))
        return 2
    live = Live('ordergate', tag, PORT)
    if live.warm:
        raise SystemExit('ordergate: run it cold: it stops a copy and loads a test checkout, so it must not leave a warm session changed')
    runtime, mods, originals, check, report = live.runtime, live.mods, live.originals, live.check, live.report
    mission = s['mission']
    report['settings'] = s

    def configure(c, slot):
        c.update(share_story_cases=True, case_ledger=True, group_orders=True, cutscene_follow=True,
                 order_gate=True, order_gate_wide_s=s['wide_s'], auto_load='', skip_logos=True)
        if s['apply'] == 'on':
            c.update(auto_continue=False, title_flow=True, title_flow_apply=True, title_flow_session='ordergate-smoke',
                     order_gate_apply=True)
        else:
            c.update(auto_continue=True, title_flow=False, title_flow_apply=False, order_gate_apply=False)

    def text(slot):
        return live.log(slot)

    def mark(slot):
        return len(text(slot))

    def wait_log(slot, pattern, timeout, start=0):
        return until(lambda: next((m for m in pattern.finditer(text(slot)[start:])), None), timeout, .5)

    def refresh(slot):
        try:
            return live.ui(slot)
        except Exception:
            return ''

    def title_menu(state):
        return bool(state) and state.startswith('UI state:') and ('page=8' in state or 'TitleMenu' in state)

    def in_world(state):
        return bool(state) and state.startswith('UI state: gameplay') and 'world=1' in state

    def pad_continue():
        return ['wait 800', 'tap ENTER', 'wait 4000']

    def read_status(slot, timeout=10):
        before = mark(slot)
        try:
            live.ds(slot, 'cmd', 'puppet.cargo', 'titleflow', 'status')
        except RuntimeError:
            return ''
        return until(lambda: next((m.group(1) for m in STATUS.finditer(text(slot)[before:])), None), timeout, .5) or ''

    def launch_title(slot):
        live.ds(slot, 'launch')
        state = live.wait_ui(slot, title_menu, s['title_wait_s'])
        report[f'title_s{slot}'] = (state or refresh(slot))[:200]
        return state

    def launch_world(slot):
        live.ds(slot, 'launch')
        asked = live.ds(slot, 'wait', 'AUTO in game', s['world_wait_s'])
        check(f'auto_in_game_s{slot}', 'AUTO in game' in asked)
        state = live.wait_ui(slot, in_world, s['world_wait_s'])
        report[f'world_s{slot}'] = (state or refresh(slot))[:200]
        return state

    def read_orders(slot):
        try:
            return runtime.reader(slot, 'ordertimers_read.py', '--mission', s['mission_hex'], '--all-orders')
        except Exception as error:
            report.setdefault('reader_errors', {})[f's{slot}'] = repr(error)[-300:]
            return {}

    def claims_now():
        return judge_claims({slot: text(slot) for slot in live.slots}, mission)

    def wait_claims():
        return until(claims_now, s['claim_wait_s'], 1)

    def ensure_claim_premise():
        """The C1 checkpoint has the order under way; if the claim is not seen, ask each game's own start once."""
        seen = claims_now()
        if seen:
            return seen
        report['claim_start_used'] = []
        for slot in live.slots:
            row = order_row(read_orders(slot), mission)
            report.setdefault('order_rows_before', {})[f's{slot}'] = row
            if not row or row.get('state') not in (4,):
                live.ds(slot, 'cmd', 'puppet.cargo', 'order', str(mission))
                report['claim_start_used'].append(slot)
        return wait_claims()

    started = time.monotonic()
    try:
        with live.stage('setup'):
            live.world_seed = Path(kitenv.STATE) / 'save-baselines' / s['world'] / 'server-world.json'
            live.setup(configure, ('--policy-set', 'story_save=on', '--policy-set', 'cargo=on'),
                       baseline=tuple(baseline_args(s)), launch=False)
            policy = live.http('GET', '/coop/policy')
            rules = {row.get('key'): row.get('value') for row in (policy or {}).get('settings', [])}
            report['server_policy'] = {'preset': (policy or {}).get('preset'), 'rules': rules}
            check('server_friends', (policy or {}).get('preset') == 'friends')
            check('story_save_on', rules.get('story_save') == 'on')
            check('cargo_on', rules.get('cargo') == 'on')

        with live.stage('load' if s['apply'] == 'on' else 'world'):
            if s['apply'] == 'on':
                title = {slot: launch_title(slot) for slot in (1, 0)}
                check('on_title_s1', bool(title[1]))
                check('on_title_s0', bool(title[0]))
                check('gate_installed_s0', bool(wait_log(0, re.compile(re.escape(TITLE_GATE)), 30)))
                check('gate_installed_s1', bool(wait_log(1, re.compile(re.escape(TITLE_GATE)), 30)))
                live.ds(0, 'cmd', 'puppet.cargo', 'titleflow', 'gate')
                check('host_gate_sent', bool(wait_log(0, re.compile(r'^TITLEFLOW lab gate:', re.M), 15)))
                def guest_gate():
                    status = read_status(1, 5)
                    if status:
                        report['guest_gate_status'] = status[:400]
                    return 'directive=gate_load#' in status
                check('guest_hears_gate', bool(until(guest_gate, 40, .5)))
                before = mark(1)
                live.pad_done(1, pad_continue(), timeout=40)
                refused = until(lambda: next((m for m in TITLE_REFUSED.finditer(text(1)[before:])), None), 40, .5)
                report['refusal'] = refused.group(0)[:240] if refused else None
                check('guest_continue_refused', bool(refused))
                check('refusal_is_continue', bool(refused and (int(refused.group('type')), int(refused.group('index'))) == CONTINUE))
                check('guest_not_in_world_before_release', not in_world(refresh(1)))
                live.ds(0, 'cmd', 'puppet.cargo', 'titleflow', 'allow', 'continue')
                check('host_allow_sent', bool(wait_log(0, re.compile(r'^TITLEFLOW lab allow:', re.M), 15)))
                released = wait_log(1, TITLE_RELEASE, 60)
                check('guest_release_load', bool(released))
                check('release_is_continue', bool(released and (int(released.group('type')), int(released.group('index'))) == CONTINUE))
                check('guest_world_after_release', bool(live.wait_ui(1, in_world, s['world_wait_s'])))
                live.pad_done(0, pad_continue(), timeout=40)
                check('host_world', bool(live.wait_ui(0, in_world, s['world_wait_s'])))
            else:
                for slot in (1, 0):
                    check(f'world_s{slot}', bool(launch_world(slot)))

        with live.stage('gate'):
            on = {slot: None for slot in live.slots}
            for slot in live.slots:
                on[slot] = wait_log(slot, ON, 40)
                report.setdefault('gate_lines', {})[f's{slot}'] = on[slot].group(0)[:200] if on[slot] else None
            check('ordergate_on_s0', bool(on[0]))
            check('ordergate_on_s1', bool(on[1]))
            if s['apply'] == 'on':
                check('apply_on_s0', bool(on[0] and 'detours installed' in on[0].group('what')))
                check('apply_on_s1', bool(on[1] and 'detours installed' in on[1].group('what')))
                premise = ensure_claim_premise()
                report['claims'] = premise
                check('claim_observed', bool(premise))
                check('claim_authority', bool(premise and premise['holder'] != premise['follower']))
                check('holder_name_reported', bool(premise and premise['holder_name']))
                if premise:
                    report['order_rows'] = {f's{slot}': order_row(read_orders(slot), mission) for slot in live.slots}
                    check('order_under_way', all((report['order_rows'].get(f's{slot}') or {}).get('state') == 4
                                                 for slot in live.slots))
                    try:
                        view = live.http('GET', '/coop/events', token=live.tokens[premise['follower']], header='X-Coop-Token')
                        served = [e for e in (view or {}).get('events', [])
                                  if e.get('kind') == 'orderclaim' and e.get('key') == mission]
                        report['server_claim_events'] = served[:4]
                        check('server_claim_served', bool(served))
                    except Exception as error:
                        report['server_claim_error'] = repr(error)[-300:]
                        live.skip('server_claim_served', 'the server event view did not answer: ' + report['server_claim_error'])
            else:
                check('detours_off_s0', bool(on[0] and 'detours are off' in on[0].group('what')))
                check('detours_off_s1', bool(on[1] and 'detours are off' in on[1].group('what')))
                premise = ensure_claim_premise()
                report['claims'] = premise
                check('claims_still_said', bool(premise))
                check('no_refusal_lines', not any(refusals(text(slot), mission) for slot in live.slots))
                reason = ('order_gate_apply is off, so the native start/success detours are not installed; no native '
                          'story-order call is available on this checkpoint (the C1 chain is the mod\'s own call), so '
                          'independent passage is shown by the detour-off line and the absence of any refusal, not by a '
                          'native call')
                live.skip('native_independent_passage', reason)
                live.skip('wide_lock', wide_capture({slot: text(slot) for slot in live.slots}, s['wide_s'])['missing'])

        if s['apply'] == 'on' and report.get('claims'):
            with live.stage('expiry' if s['release'] == 'expiry' else 'release'):
                holder, follower = report['claims']['holder'], report['claims']['follower']
                report['holder_slot'], report['follower_slot'] = holder, follower
                before = mark(follower)
                if s['release'] == 'giveup':
                    # The game's own fail request (the mod's `puppet.cargo order +2e9`): the order leaves the progress
                    # list and the holder lets the claim go (`ORDERGATE let go of order ...`). No save field is written.
                    holder_before = mark(holder)
                    live.ds(holder, 'cmd', 'puppet.cargo', 'order', str(mission + 2000000000))
                    released = until(lambda: next((m for m in RELEASED.finditer(text(holder)[holder_before:])
                                                   if int(m.group('mission')) == mission), None), s['expiry_wait_s'], 1)
                    report['release_line'] = released.group(0) if released else None
                    check('release_observed', bool(released))
                else:
                    live.ds(holder, 'stop')      # recorded identity only (ds.py stop); no other game is touched
                    report['holder_stopped'] = True
                def reclaim():
                    return next((m for m in CLAIMED.finditer(text(follower)[before:])
                                 if int(m.group('mission')) == mission), None)
                got = until(reclaim, s['expiry_wait_s'], 1)
                report['expiry_claim'] = got.group(0) if got else None
                if s['release'] == 'expiry':
                    check('claim_expired', bool(got))
                check('follower_reclaimed', bool(got))
                check('follower_alive', live.alive((follower,)))
        if s['apply'] == 'on':
            with live.stage('wide'):
                capture = wide_capture({slot: text(slot) for slot in live.slots}, s['wide_s'])
                report['wide_capture'] = capture
                if capture['status'] == 'observed':
                    check('wide_lock_observed', True)
                else:
                    live.skip('wide_lock', capture['missing'])
    except SystemExit:
        raise
    except Exception:
        live.ok = False
        report['error'] = traceback.format_exc()[-2000:]
    finally:
        runtime.cleanup(mods, originals, check)
        report['seconds'] = round(time.monotonic() - started, 1)
        live.finish()   # prints the report and exits 0 only when every check passed


if __name__ == '__main__':
    entry('ordergate', __doc__, __file__, extra=plan_extra)
    sys.exit(run())
