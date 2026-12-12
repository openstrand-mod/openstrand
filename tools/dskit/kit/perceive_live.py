#!/usr/bin/env python3
"""perceive_live.py TAG [--near M] [--far M] [--seconds S] [--pin] [--expect apply|pick|off] [--out FILE]   the live checks of enemies that perceive every Sam (D3 stage 1).

Runs in a running pair (`TRIO_SLOTS=0,1 dskit trio up TAG --baseline ep1 --only autosave1 --config JSON`, the JSON holding jobs,
job_actions=boss, job_arena_bosses, lab_godmode, group_enemies, group_enemy_authority, group_enemy_perceive and, for the checks,
group_enemy_perceive_apply and group_enemy_perceive_pick_apply; the launch tag is TAGa). It uses the mulesam smoke's job: a trap
that makes one authority MULE; s0 stands NEAR metres (default 40) east of it, s1 FAR metres west of the member (default 120, the
lab rule: well outside every weapon and area radius, and inside the 300 m the stimulus needs). Reads, never pictures:
  separation     both porters' places (`porterstate`) against the member's (`spawnmembers`), flat metres, asserted before and after;
  the member     `authority tag K` in both games: whose game runs it (mine yes) and which player it engages;
  the stimulus   the PERCEIVE lines of s0's mod log: resource life, stimuli held / made / released, the visual pool's node count,
                 the sensor's picks and swaps, the guard's calls;
  the target     s1's blood must not fall (the enemy cannot reach him), s0's godmode keeps him up.
Prints one JSON object (ok, values, checks) and writes it to --out. Nothing here is judged from a log line alone: the figures are
read from the game's state by the mod's own counters and the authority rows.
"""
import json
import math
import re
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from smokehead import load_head  # noqa: E402

M = load_head('mulesam_smoke.py')
CT = M.CT
STAGE = 'engage_s0'


def cmd(tag, slot, *words, timeout=120):
    import storyplay as sp
    return sp.ds(tag, slot, *words)


def mod_log_of(tag, slot):
    import storyplay as sp
    return sp._modlog(tag, slot)


def ask(tag, slot, line, end, secs=15):
    mark = len(mod_log_of(tag, slot))
    cmd(tag, slot, 'cmd', 'puppet.cargo', *line.split())
    end_at = time.monotonic() + secs
    while time.monotonic() < end_at:
        time.sleep(0.3)
        tail = mod_log_of(tag, slot)[mark:]
        if re.search(end, tail, re.M):
            return tail
    return ''


def flat(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


def porter(tag, slot):
    t = ask(tag, slot, 'porterstate', r'^PORTER \{')
    m = re.findall(r'^PORTER (\{.*\})', t, re.M)
    return json.loads(m[-1]) if m else None


def perceive_lines(text):
    return [l for l in text.splitlines() if l.startswith('PERCEIVE')]


NO_ACTOR = 0x1FFFFF   # the GameActorID the game's create leaves on a stimulus
FAR_BODY_PLAYER = 202  # the client (s1) in this trio's config, the body the host's game must notice (authority rows: p202)


def bucket_of(line):
    """The player channel the last sensor call read, from a `PERCEIVE stimuli` line: dict(count, self, records=[{player, dm,
    id}]) or None (the line predates the readout, or the detour never reached a bucket). The readout is bounded to the first
    four records, in the bucket's own order before the pick rearranges them."""
    m = re.search(r'\bbucket (\d+) self (\d+)((?: r\d+ p\d+@-?\d+dm id\d+)*)', line or '')
    if not m:
        return None
    recs = [dict(player=int(r.group(2)), dm=int(r.group(3)), id=int(r.group(4)))
            for r in re.finditer(r' r(\d+) p(\d+)@(-?\d+)dm id(\d+)', m.group(3) or '')]
    return dict(count=int(m.group(1)), self=int(m.group(2)), records=recs)


def main(argv):
    if not argv:
        print(__doc__)
        return 2
    base, far_m, near_m, secs, out, expect, pin = argv[0], 120.0, 40.0, 40.0, None, 'apply', False
    i = 1
    while i < len(argv):
        if argv[i] == '--far':
            far_m = float(argv[i + 1]); i += 2
        elif argv[i] == '--pin':
            pin = True; i += 1
        elif argv[i] == '--expect':
            expect = argv[i + 1]; i += 2
        elif argv[i] == '--near':
            near_m = float(argv[i + 1]); i += 2
        elif argv[i] == '--seconds':
            secs = float(argv[i + 1]); i += 2
        elif argv[i] == '--out':
            out = argv[i + 1]; i += 2
        else:
            print('unknown option ' + argv[i]); return 2
    tag = base + 'a'
    S = M.settings({})
    job = M.job_doc(STAGE, S)
    from dsconfig import COPIES
    for slot in (0, 1):
        folder = Path(COPIES) / f's{slot}' / 'redirect-data' / 'mod' / 'jobs'
        folder.mkdir(exist_ok=True)
        (folder / (M.JOBS[STAGE] + '.dsjob.json')).write_text(json.dumps(job))
    P = M.places(S)
    report = dict(checks={}, values={})
    chk = lambda n, ok: report['checks'].__setitem__(n, bool(ok))
    for who, f, line in [('both', 'puppet.job', 'unload'), ('both', 'puppet.ride', 'on')]:
        for s in ((0, 1) if who == 'both' else (int(who[1]),)):
            cmd(tag, s, 'cmd', f, *line.split())
    for s in (0, 1):   # the spawn registry given back (the smoke's mreset 60) so a second run in the same session starts clean
        ask(tag, s, 'mreset 60', r'^MRESET row=done\b', 75)
    cmd(tag, 1, 'cmd', 'puppet.cargo', 'godmode on')
    cmd(tag, 0, 'cmd', 'puppet.cargo', 'godmode on')
    for s, p in ((0, P['start0']), (1, P['start1'])):
        cmd(tag, s, 'cmd', 'puppet.ride', 'goto ' + CT.words(p))
    time.sleep(12)
    for s in (0, 1):
        cmd(tag, s, 'cmd', 'puppet.job', f'load {M.JOBS[STAGE]} coop')
    time.sleep(6)
    cmd(tag, 0, 'cmd', 'puppet.job', 'go')
    time.sleep(6)
    cmd(tag, 0, 'cmd', 'puppet.ride', 'goto ' + CT.words(P['area']))
    # the member's place from s0's game
    member, tags = None, [None, None]
    end = time.monotonic() + 45
    while time.monotonic() < end and not member:
        t = mod_log_of(tag, 0)
        posted = CT.pick(CT.posted(t), remote=False, games='all')
        if posted:
            tags[0] = posted['tag']
            mem = ask(tag, 0, f'spawnmembers tag {tags[0]}', r'^SPAWNMEMBERS ')
            ms = [m for m in (CT.spawned_members(mem) or []) if m.get('alive')]
            if ms:
                member = ms[0]['position']
        time.sleep(1.5)
    chk('member_listed', member)
    if not member:
        print(json.dumps(report)); return 1
    copy = CT.pick(CT.posted(mod_log_of(tag, 1)), remote=True, games='all')
    tags[1] = copy and copy['tag']
    report['values']['tags'] = tags
    if pin:   # the target Sam B (s1) NEAR metres from the member, the host A (s0) FAR metres the other way, the member pinned to A's game
        a_pos = [member[0] - far_m, member[1], member[2]]
        b_pos = [member[0] + near_m, member[1], member[2]]
        for s in (0, 1):
            cmd(tag, s, 'cmd', 'puppet.cargo', f'authority give tag {tags[s]} member 0 201')
        cmd(tag, 1, 'cmd', 'puppet.cargo', 'godmode off')
    else:
        a_pos = [member[0] + near_m, member[1], member[2]]
        b_pos = [member[0] - far_m, member[1], member[2]]
    near, farp = a_pos, b_pos
    cmd(tag, 0, 'cmd', 'puppet.ride', 'goto ' + CT.words(a_pos))
    cmd(tag, 1, 'cmd', 'puppet.ride', 'goto ' + CT.words(b_pos))
    time.sleep(10)
    rows = []
    end = time.monotonic() + secs
    bloods = []
    while time.monotonic() < end:
        p0, p1 = porter(tag, 0), porter(tag, 1)
        a0 = ask(tag, 0, f'authority tag {tags[0]}', r'^(?:\d+ \d+ [0-9a-fA-F]+ )?AUTHORITY \d+ member\(s\)', 8)
        a1 = ask(tag, 1, f'authority tag {tags[1]}', r'^(?:\d+ \d+ [0-9a-fA-F]+ )?AUTHORITY \d+ member\(s\)', 8) if tags[1] else ''
        alerts = M.attack_vars(ask(tag, 0, 'animvars', M.ANIMVARS_END, 8)) if pin else []
        ms = CT.spawned_members(ask(tag, 0, f'spawnmembers tag {tags[0]}', r'^SPAWNMEMBERS ')) or []
        mpos = ms[0]['position'] if ms else member
        d0 = flat(p0['position'], mpos) if p0 and p0.get('position') else None
        d1 = flat(p1['position'], mpos) if p1 and p1.get('position') else None
        dab = flat(p0['position'], p1['position']) if p0 and p1 and p0.get('position') and p1.get('position') else None
        rows.append(dict(t=round(secs - (end - time.monotonic()), 1), sam_a_to_member=d0 and round(d0, 1), sam_b_to_member=d1 and round(d1, 1),
                         a_to_b=dab and round(dab, 1), authority0=CT.authority_rows(a0), authority1=CT.authority_rows(a1),
                         blood_b=p1 and p1.get('blood'), blood_a=p0 and p0.get('blood'), alert_vars_host_game=alerts))
        bloods.append(p1 and p1.get('blood', {}).get('current'))
    report['values']['rows'] = rows
    held_line = [l for l in perceive_lines(mod_log_of(tag, 0)) if l.startswith('PERCEIVE stimuli')][-1:] or ['']
    report['values']['counters_while_held'] = held_line[0]
    # B goes away (400 m further west): A's game releases the stimulus (step 1 and 2) and the pool's node count falls by one
    cmd(tag, 1, 'cmd', 'puppet.ride', 'goto ' + CT.words([farp[0] - 400.0, farp[1], farp[2]]))
    time.sleep(40)
    t0 = mod_log_of(tag, 0)
    report['values']['perceive_lines_s0'] = perceive_lines(t0)[-12:]
    report['values']['perceive_lines_s1'] = perceive_lines(mod_log_of(tag, 1))[-4:]
    seps = [r['a_to_b'] for r in rows if r['a_to_b'] is not None]
    bs = [r['sam_b_to_member'] for r in rows if r['sam_b_to_member'] is not None]
    as_ = [r['sam_a_to_member'] for r in rows if r['sam_a_to_member'] is not None]
    chk('separation_ge_150m_every_read', bool(seps) and min(seps) >= 150.0)
    chk('sam_b_within_300m_of_member', bool(bs) and max(bs) <= 300.0)
    chk('authority_pinned_on_host', (not pin) or all(r['authority0'] and r['authority0'][0].get('mine') for r in rows))
    if pin:
        chk('host_far_from_member', bool(as_) and min(as_) >= far_m - 10.0)
        chk('target_near_member', bool(bs) and max(bs) <= near_m + 10.0)
        seen_alert = any(r['alert_vars_host_game'] for r in rows)
        report['values']['alert_seen_in_host_game'] = seen_alert
        chk('target_sam_took_no_damage', bool(bloods) and all(b is not None and b >= max(bloods) - 1e-6 for b in bloods))
    else:
        chk('sam_a_near_member', bool(as_) and max(as_) <= near_m + 10.0)
    chk('sam_b_blood_kept', bool(bloods) and all(b is not None for b in bloods) and min(bloods) >= max(bloods) - 1e-6)
    allp = perceive_lines(mod_log_of(tag, 0))
    res = [l for l in allp if l.startswith('PERCEIVE resource')]
    cnt = [l for l in allp if l.startswith('PERCEIVE stimuli')]
    num = lambda line, name: (lambda m: int(float(m.group(1))) if m else None)(re.search(name + r' (-?[0-9.]+)', line))
    last = cnt[-1] if cnt else ''
    report['values']['resource_line'] = res[:1]
    report['values']['last_counters'] = last
    report['values']['expect'] = expect
    channel = bucket_of(held_line[0] if held_line else '')   # the bucket while the far body was held (the last line may be after the release)
    report['values']['player_channel'] = channel
    report['values']['player_channel_after_release'] = bucket_of(last)
    if expect == 'off':   # the host-only mutant: the key is off, nothing is written, no stimulus is made
        chk('off_nothing_made', not cnt and not res and not any('ready' in l for l in allp))
        chk('off_no_player_channel_record', channel is None or channel['count'] == 0)   # the sensor detour never reaches our bucket
        if pin:
            chk('off_member_not_alerted_by_the_far_sams_body', not report['values']['alert_seen_in_host_game'])
    else:
        chk('resource_life_minus_1', bool(res) and num(res[0], 'life') == -1)
        chk('stimulus_made', num(last, 'made') is not None and num(last, 'made') >= 1)
        chk('stimulus_released_and_removed', num(last, 'removed') is not None and num(last, 'removed') >= 1 and num(last, 'held') == 0)
        chk('stimulus_made_while_held', num(held_line[0], 'held') == 1)
        held = held_line[0]
        chk('pool_count_falls_on_release', num(held, 'held') == 1 and num(last, 'held') == 0 and num(held, 'pool count') is not None
            and num(last, 'pool count') <= num(held, 'pool count') - 1)   # the game's own nodes (finite duration) come and go too: not an exact count
        chk('no_faults_or_lost', num(last, 'faults') == 0 and num(last, 'lost') == 0)
        if expect == 'pick':
            chk('sensor_called', (num(last, 'sensor calls') or 0) > 0)
            if pin:
                chk('sensor_picked_and_swapped_or_cleared', (num(last, 'picks') or 0) > 0 and ((num(last, 'swapped') or 0) + (num(last, 'cleared') or 0)) > 0)
                # D3 stage 1, the notice itself: the game's player channel holds a record attributed to the far client's body
                # (player 202 in this trio), not only this game's own porter. The raw id proves the thread-safe copy carried a
                # player id (not the create's "no actor"), which is the update the sensor reads.
                far = [r for r in (channel or {}).get('records', []) if r['player'] == FAR_BODY_PLAYER]
                chk('far_body_in_player_channel', bool(far))
                chk('far_body_stimulus_has_player_id', bool(far) and all(r['id'] != NO_ACTOR for r in far))
                chk('member_alerted_by_the_far_sams_body', report['values']['alert_seen_in_host_game'])
    ok = all(report['checks'].values())
    report['ok'] = ok
    text = json.dumps(report, indent=1, default=str)
    if out:
        Path(out).write_text(text)
    print(text)
    cmd(tag, 0, 'cmd', 'puppet.job', 'abandon'); cmd(tag, 1, 'cmd', 'puppet.job', 'abandon')
    cmd(tag, 0, 'cmd', 'puppet.job', 'unload'); cmd(tag, 1, 'cmd', 'puppet.job', 'unload')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
