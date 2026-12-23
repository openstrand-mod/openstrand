#!/usr/bin/env python3
"""Two copies in one convoy job of two, its spawn traps made per the trap option `games` (the mod's
docs/reference/features/jobs.md "Spawn traps in a convoy (trapsync)" and "Trap members in the same place";
spawn-registry.md "Trap options"; mod/trapopts.h, mod/trapsteer.h, mod/jobrunner.h). Usage: convoytraps_smoke.py TAG [--dry|--plan] [--warm [--from STAGE]] (dskit smoke convoytraps TAG).

s0 + s1 on this PC (ep3-28h) through the real openstrand-server server and relay (group_live.Live: cold, or `--warm` on a
session made `--for convoytraps`). Both copies: jobs, job_actions boss, job_arena_bosses, lab_godmode (the porters
take no damage from the traps), nicknames HostSam / VisitSam (a trap option `player` is a name without spaces, so the
kit's "Host Sam" could never be named). Each stage writes its own format-3 job into both mod folders
(`jobs/ct*.dsjob.json`, after launch: `puppet.job load` reads the file then), gives back every registry group (`mreset`),
puts both porters at the start (CONVOYTRAPS_AT, default 1145,295,165, the matrix's and spawnprobe's place; s1 6 m
west), loads the job in both, s0 says `go`, then s0 walks into the trap's area (40 m east, radius 12): s0 sets every
trap off. Per copy the stage reads `mstate all` and `spawnmembers tag K` (K: the tag that copy's glue gave the trap,
from its `JOB action spawn ... tag K` line). Stages, each with its own values and checks in the report:

games_all     MULE group (2, roam) games=all owner=trigger 55 m east of the start: both copies list it (alive >= 1)
              (SB-MODE-007); a message trigger with who=each fires once in each copy (SB-TRIG-010, soft).
games_trigger the same with games=trigger: listed in s0 only, s1 logs `not made here` and lists no group.
games_player  games=player player=VisitSam: listed in s1 only (the trap set off by s0), s0 lists none (SB-PATH-008).
possync       one MULE games=all owner=trigger move.mode=follow (it follows the owner's porter): once it walks beside s0,
              s0 steps CONVOYTRAPS_MOVE_M (20) m east; once the owner's member has moved >= 75 % of that and stands,
              the follower's member is within 3 m of it within CONVOYTRAPS_SYNC_S (2) s (SB-MODE-010). With
              CONVOYTRAPS_ENEMIES=off (the server started with `--policy-set enemies=off`; mode enemies_off) the follower's
              member is NOT within 3 m and moved less than half the way to it for SYNC_S + 4 s (SB-SAFE-010).
shared_life   a CONVOYTRAPS_BOSS (octopus) games=all, hold, aware=calm, mercy, tar.encounter 400, 90 m east: both list
              it; `traplife K0 0 CONVOYTRAPS_LIFE_PCT` (55) in s0 (the kit's own life writer: no fight needed) reads
              <= 60 % there, then s1's copy reads <= 61 % within SYNC_S of that read (SB-MODE-008).
cleared       two traps games=all: a group of 2 MULEs and one soldier with until.far=80 (another kind: the job glue makes one spawn of a kind every 5 s) (s1 stays within 39 m of it).
              `killgroup tag K0` in s0 (CONVOYTRAPS_KILL auto: falls back to `despawn tag K0` when the build has no
              killgroup; a despawn is no clear, so the check is then skipped): none alive in s1 within SYNC_S of s0's
              read (SB-MODE-009, TrapCleared); then s0 goes 150 m further east: its until.far copy is given back (TrapGone)
              and s1's copy is gone within SYNC_S of that read although s1's porter stays near.
handover      (mod feature enemyanim, puppet_probe on) the possync setup with sync=authority forced (merged into
              CONVOYTRAPS_POSSYNC_OPTS), kind CONVOYTRAPS_HANDOVER_KIND (mule). (a) Once the member walks beside s0, `authority
              tag K` in both: s0 `mine yes`, s1 `puppet yes asleep yes`, the same epoch. (b) The natural hand-over: s1's porter
              3 m from the member's place as s0 reads it, s0's 40 m from it (both east of it, so the member walks past s1);
              `authority tag K` polled every second for up to CONVOYTRAPS_HANDOVER_S (20) s until s1 says `mine yes` and s0
              `puppet yes` with the same epoch, one higher than in (a). (c) Both porters still for CONVOYTRAPS_HOLD_S (20) s,
              a picture of each game at the start and end: each copy's last `ENEMYANIM` line (every 10 s) shows s1's `said` and s0's
              `heard`, `writes`, `places` grown. (d) enemypose.py (the kit tool) on s1's log as the authority and s0's as the
              puppet over the hold's window (`t` of the ENEMYPOSE lines, the mod's ms clock shared by both copies), and the
              reverse over (a)'s window (CONVOYTRAPS_HANDOVER_A_S, 4 s of samples); a MULE's median angle < 5 degrees is a
              check, another kind is recorded only. No pin is used. Needs the mod's `authority` command (older builds: the
              first read fails `handover_start_s0_owns`).

Timings (`values.STAGE`): each copy's listing after the trigger, the sync latencies, the read round trips. A "within
2 s" is measured from the answer of the read that showed the change in the first copy to the answer of the read
that showed it in the second (both copies read at once, every read's round trip recorded). CONVOYTRAPS_STAGES
(comma list, default all; enemies_off default possync) picks stages; the rest are skipped. Saves compared and slots
verified by the standard ending (cold), the between-smokes check (warm)."""
import shlex
import json
import math
import os
import re

STAGES = ('games_all', 'games_trigger', 'games_player', 'possync', 'shared_life', 'cleared', 'handover')
JOBS = dict(games_all='ctall', games_trigger='cttrig', games_player='ctplayer', possync='ctsync', shared_life='ctlife', cleared='ctclear', handover='cthand')
NICKS = ('HostSam', 'VisitSam')
EACH_TEXT = 'KITEACH convoytraps'
BOSSES = ('octopus', 'quad', 'whale')   # boss kinds with aware=calm, mercy and tar.encounter built (trapopts.h)
KILLS = ('auto', 'killgroup', 'despawn')
OWNER_MOVED_SHARE = .75   # the owner's member has moved when it went this share of CONVOYTRAPS_MOVE_M
STAND_MPS, STAND_DT = .6, .3   # ... and stands: slower than this (m/s) between two reads at least STAND_DT s apart
FOLLOW_M = 3.0            # SB-MODE-010: within 3 m
LIFE_A, LIFE_B = 60, 61   # SB-MODE-008: a hit to 60 % in copy A reads at most 61 % in copy B
HAND_AT_M, HAND_AWAY_M = 3.0, 40.0   # handover: s1's porter this far from the member, s0's this far (both east of it)
POSE_MEDIAN_DEG = 5.0     # handover: a MULE puppet's median angle to the authority's copy is below this
OFF_HOLD_S = 4            # enemies off: watched this long past SYNC_S
FAR_M = 80                # the cleared stage's until.far

def point(text):
    v = [float(x) for x in str(text).split(',')]
    if len(v) != 3 or not all(math.isfinite(x) for x in v):
        raise ValueError(f'a place is X,Y,Z (game axes): {text!r}')
    return v


def settings(env=os.environ):
    enemies = env.get('CONVOYTRAPS_ENEMIES', 'on')
    if enemies not in ('on', 'off'):
        raise ValueError('CONVOYTRAPS_ENEMIES: on or off (the server rule enemies)')
    stages = [s.strip() for s in env.get('CONVOYTRAPS_STAGES', 'possync' if enemies == 'off' else ','.join(STAGES)).split(',') if s.strip()]
    if not stages or any(s not in STAGES for s in stages):
        raise ValueError('CONVOYTRAPS_STAGES: some of ' + ','.join(STAGES))
    kill, boss = env.get('CONVOYTRAPS_KILL', 'auto'), env.get('CONVOYTRAPS_BOSS', 'octopus')
    if kill not in KILLS:
        raise ValueError('CONVOYTRAPS_KILL: ' + '|'.join(KILLS))
    if boss not in BOSSES:
        raise ValueError('CONVOYTRAPS_BOSS: ' + '|'.join(BOSSES))
    kind = env.get('CONVOYTRAPS_HANDOVER_KIND', 'mule')
    if not re.fullmatch(r'[a-z0-9_]+', kind):
        raise ValueError('CONVOYTRAPS_HANDOVER_KIND: a spawn kind (lowercase word)')
    S = dict(handover_kind=kind, handover_s=float(env.get('CONVOYTRAPS_HANDOVER_S', '20')), hold_s=float(env.get('CONVOYTRAPS_HOLD_S', '20')),
             handover_a_s=float(env.get('CONVOYTRAPS_HANDOVER_A_S', '4')),
             possync_opts=json.loads(env.get('CONVOYTRAPS_POSSYNC_OPTS', '{}')),   # an experiment's extra trap options (JSON)
             possync_kind=env.get('CONVOYTRAPS_POSSYNC_KIND', 'mule'),   # the possync trap's kind (an experiment)
             at=point(env.get('CONVOYTRAPS_AT', '1145,295,165')), enemies=enemies, stages=stages, kill=kill, boss=boss,
             sync_s=float(env.get('CONVOYTRAPS_SYNC_S', '2')), move_m=float(env.get('CONVOYTRAPS_MOVE_M', '20')),
             life_pct=int(env.get('CONVOYTRAPS_LIFE_PCT', '55')), settle_s=float(env.get('CONVOYTRAPS_SETTLE', '15')))
    if not 5 <= S['handover_s'] <= 120 or not 5 <= S['hold_s'] <= 120 or not 0 <= S['handover_a_s'] <= 30:
        raise ValueError('CONVOYTRAPS_HANDOVER_S, CONVOYTRAPS_HOLD_S: 5..120 s; CONVOYTRAPS_HANDOVER_A_S: 0..30 s')
    if not 10 <= S['move_m'] <= 40:
        raise ValueError('CONVOYTRAPS_MOVE_M: 10..40 (the acceptance moves a MULE 20 m)')
    if not 10 <= S['life_pct'] <= LIFE_A:
        raise ValueError(f'CONVOYTRAPS_LIFE_PCT: 10..{LIFE_A}')
    return S


def mode(S):
    return 'enemies_' + S['enemies']


def server_args(S):
    """The server's arguments: friends' preset has `enemies` on; off is set explicitly (and must be the warm server's)."""
    return ('--policy-set', 'enemies=off') if S['enemies'] == 'off' else ()


def places(S):
    """The stage's places in the game's axes (x east, y north, z up)."""
    x, y, z = S['at']
    at = lambda dx, dy: [x + dx, y + dy, z]
    return dict(start0=at(0, 0), start1=at(-6, 0), area=at(40, 0), mules=at(55, 0), mules2=at(30, 15), boss=at(90, 0),
                moved=at(40 + S['move_m'], 0), far=at(190, 0))


def presence(game):
    """A place in the game's axes (x, y on the ground, z up) in the job's presence axes (x, y up, z), quarter metres."""
    q = lambda v: round(v * 4) / 4
    return [q(game[0]), q(game[2]), q(game[1])]


def spawn(kind, count, at, behaviour, options):
    return dict(spawn=dict(kind=kind, count=count, at=presence(at), behaviour=behaviour, options=options))


def job_doc(stage, S):
    """The stage's job (format 3: spawn options): one stage kept 30 minutes, the traps set off by entering area a1."""
    P = places(S)
    enter = lambda tid, *do: dict(id=tid, when=dict(enter='a1'), do=list(do))
    all_ = dict(games='all', owner='trigger')
    triggers = {
        'games_all': [enter('t1', spawn('mule', 2, P['mules'], 'roam', dict(all_))),
                      dict(id='each', when=dict(after=2, since='start'), who='each', do=[dict(message=EACH_TEXT)])],
        'games_trigger': [enter('t1', spawn('mule', 1, P['mules'], 'roam', dict(games='trigger')))],
        'games_player': [enter('t1', spawn('mule', 1, P['mules'], 'roam', dict(games='player', player=NICKS[1])))],
        'possync': [enter('t1', spawn(S.get('possync_kind', 'mule'), 1, P['mules'], 'roam', dict(all_, move=dict(mode='follow'), **S.get('possync_opts', {}))))],
        'handover': [enter('t1', spawn(S['handover_kind'], 1, P['mules'], 'roam', {**all_, 'move': dict(mode='follow'), **S['possync_opts'], 'sync': 'authority'}))],
        'shared_life': [enter('t1', spawn(S['boss'], 1, P['boss'], 'hold', dict(all_, aware='calm', mercy=True, tar=dict(encounter=400))))],
        'cleared': [enter('t1', spawn('mule', 2, P['mules'], 'roam', dict(all_))),
                    enter('t2', spawn('soldier', 1, P['mules2'], 'roam', dict(all_, until=dict(far=FAR_M))))],
    }[stage]
    return dict(format=3, name='Kit convoy traps ' + stage.replace('_', ' '), text='The kit smoke convoytraps: ' + stage + '.',
                modes=['coop'], team=dict(min=2, max=8), start=dict(at=presence(P['start0']), radius=15, countdown=True),
                areas=[dict(id='a1', circle=dict(at=presence(P['area']), radius=12))],
                stages=[dict(id='s1', objectives=[dict(survive=dict(seconds=1800))])], triggers=triggers)


def words(p):
    return ' '.join(f'{v:g}' for v in p)


def script(stage, S):
    """The stage's commands, in order, as (who, file, line) with who s0, s1, both or read (a read asked of each copy as
    needed). {K0} and {K1}: the tag each copy's glue gave the trap (its `JOB action spawn ... tag K` line); {Kf}: the
    until.far trap's. The live run sends exactly these (tests check it); --dry prints them."""
    P, job = places(S), JOBS[stage]
    parts = dict(prelude=[('both', 'puppet.job', 'unload'), ('both', 'puppet.cargo', 'mreset 60'), ('both', 'puppet.ride', 'on'),
                          ('s0', 'puppet.ride', 'goto ' + words(P['start0'])), ('s1', 'puppet.ride', 'goto ' + words(P['start1'])),
                          ('both', 'puppet.job', f'load {job} coop'), ('s0', 'puppet.job', 'go')],
                 fire=[('s0', 'puppet.ride', 'goto ' + words(P['area']))],
                 reads=[('read', 'puppet.cargo', 'mstate all')],
                 end=[('both', 'puppet.job', 'abandon'), ('both', 'puppet.job', 'unload')])
    if stage == 'possync':
        parts['reads'].append(('read', 'puppet.cargo', 'spawnmembers tag {K}'))
        parts['act'] = [('s0', 'puppet.ride', 'goto ' + words(P['moved']))]
    if stage == 'handover':
        parts['reads'] = [('read', 'puppet.cargo', 'mstate all'), ('read', 'puppet.cargo', 'spawnmembers tag {K}'),
                          ('read', 'puppet.cargo', 'authority tag {K}')]
        # the porters' places come from where s0 reads the member ({P1}, {P0}: x y z in the game's axes)
        parts['act'] = [('s1', 'puppet.ride', 'goto {P1}'), ('s0', 'puppet.ride', 'goto {P0}')]
    if stage == 'shared_life':
        parts['act'] = [('s0', 'puppet.cargo', f"traplife {{K0}} 0 {S['life_pct']}")]
    if stage == 'cleared':
        parts['act'] = ([('s0', 'puppet.cargo', 'killgroup tag {K0}')] if S['kill'] != 'despawn' else []) + \
                       ([('s0', 'puppet.cargo', 'despawn tag {K0}')] if S['kill'] != 'killgroup' else [])
        parts['act2'] = [('s0', 'puppet.ride', 'goto ' + words(P['far']))]
    return parts


def flat(parts):
    return [c for k in ('prelude', 'fire', 'act', 'act2', 'end', 'reads') for c in parts.get(k, [])]


COMMON = [('STAGE_reset_clean', 'mreset answered clean in both (soft)'), ('STAGE_ready_both', 'the job loaded and ready in both'),
          ('STAGE_running_both', 'started together: running in both')]
CHECKS = {   # stage: [(check, what it judges)]; the plan prints them, the run makes every one (tests check both)
    'games_all': [('all_posted_s0', 's0 posts its spawn games=all'), ('all_posted_s1', 's1 posts the convoy\'s copy (from the convoy)'),
                  ('all_listed_s0', 's0 lists the trap group, alive >= 1 (SB-MODE-007)'), ('all_listed_s1', 's1 lists its copy, alive >= 1 (SB-MODE-007)'),
                  ('each_message_once_s0', 'who=each message once in s0 (SB-TRIG-010, soft)'), ('each_message_once_s1', 'once in s1 (soft)')],
    'games_trigger': [('trigger_posted_s0', 's0 posts its spawn games=trigger'), ('trigger_listed_s0', 's0 (who set it off) lists it'), ('trigger_not_made_s1', 's1 logs not made here (games trigger)'),
                      ('trigger_none_listed_s1', 's1 lists no group')],
    'games_player': [('player_posted_s1', 's1 posts the convoy\'s spawn games=player'), ('player_listed_s1', 's1 (the named player) lists it, set off by s0 (SB-PATH-008)'),
                     ('player_not_made_s0', 's0 logs not made here (games player)'), ('player_none_listed_s0', 's0 lists no group')],
    'possync': [('server_rule_enemies', 'GET coop/policy: enemies is the mode\'s'), ('sync_listed_both', 'both list the MULE'),
                ('sync_owner_follows_porter', 'the owner\'s member walks beside s0 (move.mode follow, soft)'),
                ('sync_owner_moved', 'the owner\'s member moved >= 75 % of CONVOYTRAPS_MOVE_M and stands'),
                ('sync_follower_within_3m', 'enemies on: the follower\'s member within 3 m of the owner\'s within SYNC_S (SB-MODE-010)'),
                ('sync_follower_walked', 'enemies on: the follower copy walked to the owner\'s place (sync_walks > 0) and was never snapped (sync_puts 0)'),
                ('sync_follower_not_moved', 'enemies off: never within 3 m, less than half the way (SB-SAFE-010)')],
    'handover': [('handover_listed_both', 'both list the trap\'s member'), ('handover_owner_follows_porter', 'the member walks beside s0 (soft)'),
                 ('handover_start_s0_owns', 'start: s0\'s `authority tag K` says mine yes'),
                 ('handover_start_s1_puppet', 'start: s1 says puppet yes asleep yes, the same epoch as s0'),
                 ('handover_placed', 'the member\'s place read in s0 (the porters placed by it)'),
                 ('handover_agreed', 'within CONVOYTRAPS_HANDOVER_S s: s1 mine yes, s0 puppet yes, the same epoch'),
                 ('handover_epoch_up', 'that epoch is one higher than at the start'),
                 ('handover_s1_says', 'hold: s1\'s ENEMYANIM `said` grew'),
                 ('handover_s0_animated', 'hold: s0\'s ENEMYANIM `heard`, `writes` and `places` grew'),
                 ('handover_pose_follows', 'hold: the MULE puppet\'s median angle to the authority (enemypose.py) < 5 degrees (another kind: recorded only)')],
    'shared_life': [('life_listed_both', 'both list the boss'), ('life_hit_s0', 's0\'s copy reads <= 60 %'),
                    ('life_s1_le61', 's1\'s copy reads <= 61 %'), ('life_synced_in_time', 'within SYNC_S of s0\'s read (SB-MODE-008)')],
    'cleared': [('clear_listed_both', 'both list both traps'), ('clear_killed_s0', 's0\'s group none alive after the kill'),
                ('cleared_s1_none_alive', 'killgroup (or CONVOYTRAPS_KILL=despawn: TrapDespawned): none alive in s1 (SB-MODE-009; skipped after an auto fallback despawn)'),
                ('cleared_in_time', 'within SYNC_S of s0\'s read'), ('gone_s0_expired', 's0 gave its until.far copy back (expired)'),
                ('gone_s1_given_back', 's1\'s copy gone (TrapGone) though its porter is near'), ('gone_in_time', 'within SYNC_S of s0\'s read')],
}


def plan(env=os.environ):
    """--dry: every stage's job, commands and checks; no session, game or Windows."""
    try:
        S = settings(env)
    except ValueError as e:
        return dict(convoytraps=dict(settings_error=str(e)))
    out = dict(mode=mode(S), server_args=list(server_args(S)), settings={k: v for k, v in S.items()}, places=places(S),
               every_stage=[f'{n}: {what}' for n, what in COMMON], stages={})
    for stage in STAGES:
        out['stages'][stage] = dict(selected=stage in S['stages'], job=JOBS[stage] + '.dsjob.json', document=job_doc(stage, S),
                                    commands=[f'{who}: {file} {line}' for who, file, line in flat(script(stage, S))],
                                    checks=[f'{n}: {what}' for n, what in CHECKS[stage]])
    return dict(convoytraps=out)


# -- reading the copies' lines (game-free) --------------------------------------------------------------------------------
SPAWN_RX = re.compile(r'^JOB action spawn( \(from the convoy\))? -> puppet\.cargo spawn (\S+) (\d+) (\S+) (\S+) (\S+) (\w+) spread (\d+) '
                      r'tag (\d+)((?: \S+)*?)\s*$', re.M)
NOT_MADE_RX = re.compile(r'^JOB trap spawn( \(from the convoy\))?: not made here \(([^)\n]*)\)', re.M)


def posted(text):
    """The spawn lines the glue posted: [{remote, kind, count, at, behaviour, tag, options}]."""
    out = []
    for m in SPAWN_RX.finditer(text):
        # Values may be quoted since 2026-11-27 (player="Ann D"): shlex keeps a quoted name with spaces in one word.
        try: words = shlex.split(m.group(10))
        except ValueError: words = m.group(10).split()
        opts = dict(w.split('=', 1) for w in words if '=' in w)
        out.append(dict(remote=bool(m.group(1)), kind=m.group(2), count=int(m.group(3)), at=[float(m.group(i)) for i in (4, 5, 6)],
                        behaviour=m.group(7), tag=int(m.group(9)), options=opts))
    return out


def pick(spawns, remote=None, **options):
    """The first posted spawn with these options (and remote or not), or None."""
    for s in spawns:
        if (remote is None or s['remote'] == remote) and all(s['options'].get(k) == v for k, v in options.items()):
            return s
    return None


def not_made(text):
    return [dict(remote=bool(m.group(1)), why=m.group(2)) for m in NOT_MADE_RX.finditer(text)]


def mstate_rows(text):
    """The MSTATE rows of one answer (the last `row=world` .. `row=end`), as dicts."""
    rows = []
    for line in text.splitlines():
        if line.startswith('MSTATE row=world'):
            rows = []
        if line.startswith('MSTATE '):
            rows.append(dict(w.split('=', 1) for w in line.split()[1:] if '=' in w))
    return rows


def num(v):
    try:
        x = float(v)
        return x if math.isfinite(x) else None
    except (TypeError, ValueError):
        return None


def groups(rows, tag=None):
    return [r for r in rows if r.get('row') == 'group' and (tag is None or r.get('owner') == f'tag:{tag}')]


def alive(rows, tag):
    """Members alive of the trap's groups (None: no group of it listed)."""
    g = groups(rows, tag)
    return sum(int(num(r.get('alive')) or 0) for r in g) if g else None


def members(rows, tag):
    keys = {r.get('group') for r in groups(rows, tag)}
    return [r for r in rows if r.get('row') == 'member' and r.get('group') in keys]


def life_pct(rows, tag):
    """The first boss member's life in percent of its full life (hp_pct, else life / life_full), or None."""
    for m in members(rows, tag):
        v = num(m.get('hp_pct'))
        if v is None and num(m.get('life')) is not None and (num(m.get('life_full')) or 0) > 0:
            v = 100 * num(m['life']) / num(m['life_full'])
        if v is not None:
            return v
    return None


def expired(rows, tag):
    return any(num(r.get('expired')) == 1 for r in groups(rows, tag))


def spawned_members(text):
    """The members of a `SPAWNMEMBERS {json}` answer (alive ones first), or None when there is no parsable answer."""
    doc = None
    for line in text.splitlines():
        if line.startswith('SPAWNMEMBERS {'):
            try:
                doc = json.loads(line[len('SPAWNMEMBERS '):])
            except ValueError:
                continue
    if not isinstance(doc, dict) or not isinstance(doc.get('members'), list):
        return None
    ms = [m for m in doc['members'] if isinstance(m, dict) and isinstance(m.get('position'), list) and len(m['position']) == 3
          and all(isinstance(v, (int, float)) for v in m['position'])]
    return sorted(ms, key=lambda m: (not m.get('alive'), m.get('member') if isinstance(m.get('member'), int) else 0))


AUTH_RX = re.compile(r'^(?:\d+ \d+ [0-9a-fA-F]+ )?AUTHORITY tag:(\d+) group (\d+) (\S+) member (\d+) key 0x([0-9a-fA-F]+)(.*)$', re.M)
AUTH_SUM_RX = re.compile(r'^(?:\d+ \d+ [0-9a-fA-F]+ )?AUTHORITY (\d+) member\(s\), this game player (\d+), poses ignored (\d+)\s*$', re.M)
ANIM_RX = re.compile(r'^(?:\d+ \d+ [0-9a-fA-F]+ )?ENEMYANIM mine (\d+) puppets (\d+) said (\d+) heard (\d+) refused (\d+) writes (\d+) places (\d+) '
                     r'layout_mismatch (\d+) stale (\d+)(?: [a-z_]+ \d+)*\s*$', re.M)   # later builds add fields (blocks_said N ..)
ANIM_KEYS = ('mine', 'puppets', 'said', 'heard', 'refused', 'writes', 'places', 'layout_mismatch', 'stale')
POSE_T_RX = re.compile(r'ENEMYPOSE key 0x[0-9a-fA-F]+ (?:mine|puppet) t (\d+) ')


def authority_rows(text):
    """The per-member lines of an `authority tag K` answer: `AUTHORITY tag:K group G KIND member M key 0x.. player P epoch E
    mine yes|no handovers N claims N pin P|- heard_ms N puppet yes|no asleep yes|no steps N snaps N sleeps N wakes N` (a
    member the game does not track: `untracked`, no walker: `walker none`; after `authority give`: `(pinned)`), as dicts
    (tag, group, kind, member, key; the numbers as ints, yes/no as bools, pin None for `-`)."""
    rows = []
    for m in AUTH_RX.finditer(text):
        row = dict(tag=int(m.group(1)), group=int(m.group(2)), kind=m.group(3), member=int(m.group(4)), key=int(m.group(5), 16))
        words, i = m.group(6).split(), 0
        while i < len(words):
            w = words[i]
            if w in ('untracked', '(pinned)'):
                row[w.strip('()')] = True; i += 1
            elif w == 'walker' and words[i + 1:i + 2] == ['none']:
                row['walker'] = False; i += 2
            elif i + 1 < len(words):
                v = words[i + 1]
                row[w] = True if v == 'yes' else False if v == 'no' else None if v == '-' else int(v) if re.fullmatch(r'-?\d+', v) else v
                i += 2
            else:
                i += 1
        rows.append(row)
    return rows


def authority_summary(text):
    """The last `AUTHORITY N member(s), this game player P, poses ignored N` line as a dict, or None."""
    last = None
    for m in AUTH_SUM_RX.finditer(text):
        last = dict(members=int(m.group(1)), player=int(m.group(2)), ignored=int(m.group(3)))
    return last


def enemyanim_last(text):
    """The last `ENEMYANIM mine N puppets N said N heard N refused N writes N places N layout_mismatch N stale N` line (every 10 s)
    as a dict of ints, or None."""
    last = None
    for m in ANIM_RX.finditer(text):
        last = dict(zip(ANIM_KEYS, (int(g) for g in m.groups())))
    return last


def pose_clock(text):
    """The `t` (the mod's ms clock, shared by both copies) of the last ENEMYPOSE line, or None."""
    at = text.rfind('ENEMYPOSE key ')
    m = POSE_T_RX.match(text, at) if at >= 0 else None
    return int(m.group(1)) if m else None


def agreed_epoch(s0, s1):
    """Authority rows of s0 and s1 after a hand-over to s1: s1 mine, s0 a puppet, one epoch (returned, else None)."""
    ok = bool(s0 and s1 and s1.get('mine') is True and s0.get('mine') is False and s0.get('puppet') is True
              and s0.get('epoch') is not None and s0.get('epoch') == s1.get('epoch'))
    return s1['epoch'] if ok else None


def start_epoch(s0, s1):
    """Authority rows at the start: s0 mine, s1 a sleeping puppet, one epoch (returned, else None)."""
    ok = bool(s0 and s1 and s0.get('mine') is True and s1.get('mine') is False and s1.get('puppet') is True and s1.get('asleep') is True
              and s0.get('epoch') is not None and s0.get('epoch') == s1.get('epoch'))
    return s0['epoch'] if ok else None


def grew(before, after, *keys):
    """Every counter of the ENEMYANIM dicts AFTER is above BEFORE's (None counts as zeros); False without AFTER."""
    return bool(after) and all(after[k] > (before or {}).get(k, 0) for k in keys)


def flat_m(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


def toward(base, now, target):
    """How much of the way from BASE to TARGET a member at NOW went (projection, 0 at base, 1 at target), on the ground."""
    dx, dy = target[0] - base[0], target[1] - base[1]
    d2 = dx * dx + dy * dy
    return 0.0 if d2 < 1e-9 else ((now[0] - base[0]) * dx + (now[1] - base[1]) * dy) / d2


def owner_arrived(base, prev, now, move_m, dt):
    """The owner's member moved >= OWNER_MOVED_SHARE of move_m from BASE and stands: slower than STAND_MPS since its
    read DT s before (DT >= STAND_DT)."""
    return (bool(base and prev and now) and dt >= STAND_DT and flat_m(base, now) >= OWNER_MOVED_SHARE * move_m
            and flat_m(prev, now) / dt <= STAND_MPS)


def follow_verdict(pairs, enemies, sync_s, follower_base, owner_base):
    """pairs: [(seconds after the owner's arrival read, owner place, follower place)] read at once. enemies on: the first
    pair with the follower within FOLLOW_M within sync_s (seconds, distance). off: never within FOLLOW_M and never past
    half the way from its own start to the owner's place."""
    if not pairs:
        return dict(ok=False, why='no pair read after the arrival')
    if enemies == 'on':
        for t, o, f in pairs:
            if t <= sync_s + 1e-9 and flat_m(o, f) <= FOLLOW_M:
                return dict(ok=True, seconds=round(t, 2), distance_m=round(flat_m(o, f), 2))
        best = min(pairs, key=lambda p: flat_m(p[1], p[2]))
        return dict(ok=False, why=f'nearest {flat_m(best[1], best[2]):.1f} m at {best[0]:.1f} s', distance_m=round(flat_m(best[1], best[2]), 2))
    near = [p for p in pairs if flat_m(p[1], p[2]) <= FOLLOW_M]
    went = max(toward(follower_base, f, o) for _, o, f in pairs) if follower_base else None
    ok = not near and went is not None and went < .5
    return dict(ok=ok, nearest_m=round(min(flat_m(o, f) for _, o, f in pairs), 2), share_toward=None if went is None else round(went, 2),
                why=None if ok else ('within 3 m at %.1f s' % near[0][0] if near else 'went %.0f %% of the way' % (100 * (went or 0))))


def synced(t_a, t_b, sync_s):
    """Both reads answered (monotonic seconds) and B's within sync_s of A's."""
    return t_a is not None and t_b is not None and t_b - t_a <= sync_s + 1e-9


def message_count(text, message=EACH_TEXT):
    return sum(1 for l in text.splitlines() if l.rstrip('\r') in ('JOB ' + message, 'JOB warning: ' + message))


def last_lines(text, n=60):
    return [l for l in text.splitlines() if l.startswith(('JOB', 'TRAPSYNC', 'TRAPSTEER', 'SPAWNREG', 'KILLGROUP', 'MRESET', 'AUTHORITY', 'ENEMYANIM'))][-n:]


def fill(line, tags):
    for k, v in tags.items():
        line = line.replace('{' + k + '}', str(v))
    return line


from feature_smoke import entry, parallel
entry('convoytraps', __doc__, __file__, plan)
import time
import traceback
from pathlib import Path
from group_live import Live, until
S = settings()
live = Live('convoytraps', __import__('sys').argv[1], 47955)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
report['mode'] = mode(S)
report['settings'] = {k: v for k, v in S.items()}
READ_S = 15
first_settle = [True]


def values(stage):
    """This stage's values in the report (a resumed run keeps the earlier stages' from the last report)."""
    return report.setdefault('values', {}).setdefault(stage, {})


def configure(c, slot):
    c.update(jobs=True, job_actions='boss', job_arena_bosses=True, lab_godmode=True, nickname=NICKS[slot])


def write_job(stage):
    text = json.dumps(job_doc(stage, S))
    for m in mods:
        folder = Path(m).parent / 'jobs'; folder.mkdir(exist_ok=True)
        tmp = folder / (JOBS[stage] + '.tmp'); tmp.write_text(text); tmp.replace(folder / (JOBS[stage] + '.dsjob.json'))


def send(commands, tags=None):
    for who, file, line in commands:
        for slot in ((0, 1) if who == 'both' else (int(who[1]),)):
            ds(slot, 'cmd', file, *fill(line, tags or {}).split())


def ask(slot, line, end, secs=READ_S):
    """A read: (its answer text, the monotonic time it was complete, its round trip in s); ('', None, secs) unanswered."""
    mark, asked = len(log(slot)), time.monotonic()
    ds(slot, 'cmd', 'puppet.cargo', *line.split())
    text = until(lambda: (lambda t: t if re.search(end, t, re.M) else '')(log(slot)[mark:]), secs)
    done = time.monotonic()
    return (text, done, round(done - asked, 2)) if text else ('', None, round(done - asked, 2))


def mstate(slot):
    text, at, rtt = ask(slot, 'mstate all', r'^MSTATE row=end\b')
    return mstate_rows(text), at, rtt


def both(read):
    return parallel([lambda: read(0), lambda: read(1)])


def new(slot, marks):
    return log(slot)[marks[slot]:]


def begin(stage):
    """The stage's start: the last job and every registry group given back, its job written, both at the start, loaded,
    started together; then s0 walks into the trap's area. Returns (log marks, the time of the area goto)."""
    parts = script(stage, S)
    marks = {s: len(log(s)) for s in (0, 1)}
    send(parts['prelude'][:1])
    resets = both(lambda slot: ask(slot, 'mreset 60', r'^MRESET row=done\b', 75)[0])
    report.setdefault('values', {})[stage] = v = dict(reset=[(re.findall(r'^MRESET row=done[^\n]*', r, re.M) or ['no answer'])[-1][:160] for r in resets])
    live.require(stage + '_reset_clean', all('state=clean' in r for r in resets), essential=False)
    write_job(stage)
    send(parts['prelude'][2:5])
    time.sleep(S['settle_s'] if first_settle[0] else 4); first_settle[0] = False
    send(parts['prelude'][5:6])
    live.require(stage + '_ready_both', until(lambda: all('JOB state loaded -> ready' in new(s, marks) for s in (0, 1)), 40))
    time.sleep(3)   # JobJoin every 2 s: s0 counts s1 at the start
    send(parts['prelude'][6:])
    live.require(stage + '_running_both', until(lambda: all('-> running' in new(s, marks) for s in (0, 1)), 30))
    started = time.monotonic()
    send(parts['fire'])
    v['fired_s'] = round(time.monotonic() - started, 2)
    return marks, time.monotonic()


def end(stage, marks):
    send(script(stage, S)['end'])
    values(stage)['lines'] = [last_lines(new(s, marks), 30) for s in (0, 1)]


def posts(marks, slot, secs=30, **want):
    """This copy's posted spawn with these options (a dict), or None after secs."""
    return until(lambda: pick(posted(new(slot, marks)), **want), secs)


def listed(slot, tag, secs, start, least=1):
    """Waits until this copy lists the trap with `least` alive: (rows, seconds after start or None)."""
    rows = []
    def got():
        nonlocal rows
        rows = mstate(slot)[0]
        return (alive(rows, tag) or 0) >= least
    ok = until(got, secs)
    return rows, (round(time.monotonic() - start, 2) if ok else None)


def skipped(stage):
    if stage in S['stages']:
        return False
    live.skip(stage, 'not in CONVOYTRAPS_STAGES')
    return True


def games_all():
    if skipped('games_all'): return
    marks, t0 = begin('games_all'); v = values('games_all')
    own = posts(marks, 0, remote=False, games='all'); live.require('all_posted_s0', own)
    copy = posts(marks, 1, 20, remote=True, games='all'); live.require('all_posted_s1', copy, essential=False)
    v['tags'] = [own['tag'], copy and copy['tag']]
    rows0, v['listed_s_s0'] = listed(0, own['tag'], 40, t0)
    check('all_listed_s0', v['listed_s_s0'] is not None)
    rows1, v['listed_s_s1'] = listed(1, copy['tag'], 40, t0) if copy else ([], None)
    check('all_listed_s1', v['listed_s_s1'] is not None)
    v['alive'] = [alive(rows0, own['tag']), alive(rows1, copy['tag']) if copy else None]
    until(lambda: all(message_count(new(s, marks)) for s in (0, 1)), 10)
    time.sleep(2)
    v['each_messages'] = [message_count(new(s, marks)) for s in (0, 1)]
    live.require('each_message_once_s0', v['each_messages'][0] == 1, essential=False)
    live.require('each_message_once_s1', v['each_messages'][1] == 1, essential=False)
    end('games_all', marks)


def listed_in(stage, slot, tag, t0):
    rows, values(stage)[f'listed_s_s{slot}'] = listed(slot, tag, 40, t0)
    return values(stage)[f'listed_s_s{slot}'] is not None


def not_made_in(stage, slot, marks, games):
    """This copy logged `not made here (games GAMES: ...)`."""
    line = until(lambda: [n for n in not_made(new(slot, marks)) if n['why'].startswith('games ' + games)], 20)
    values(stage)['not_made'] = line[0]['why'] if line else None
    return bool(line)


def none_in(stage, slot, marks):
    """Five seconds on, this copy posted no spawn and lists no group (all placed since the stage's mreset)."""
    time.sleep(5)
    v = values(stage); v['other_groups'] = len(groups(mstate(slot)[0])); v['other_posted'] = len(posted(new(slot, marks)))
    return v['other_groups'] == 0 and v['other_posted'] == 0


def games_trigger():
    """games=trigger: listed in s0 (who set it off) only."""
    if skipped('games_trigger'): return
    marks, t0 = begin('games_trigger')
    mine = live.require('trigger_posted_s0', posts(marks, 0, remote=False, games='trigger'))
    check('trigger_listed_s0', listed_in('games_trigger', 0, mine['tag'], t0))
    check('trigger_not_made_s1', not_made_in('games_trigger', 1, marks, 'trigger'))
    check('trigger_none_listed_s1', none_in('games_trigger', 1, marks))
    end('games_trigger', marks)


def games_player():
    """games=player player=VisitSam, set off by s0: listed in s1 only (SB-PATH-008)."""
    if skipped('games_player'): return
    marks, t0 = begin('games_player')
    mine = live.require('player_posted_s1', posts(marks, 1, remote=True, games='player', player=NICKS[1]))
    check('player_listed_s1', listed_in('games_player', 1, mine['tag'], t0))
    check('player_not_made_s0', not_made_in('games_player', 0, marks, 'player'))
    check('player_none_listed_s0', none_in('games_player', 0, marks))
    end('games_player', marks)


def member_place(slot, tag):
    text, at, rtt = ask(slot, f'spawnmembers tag {tag}', r'^SPAWNMEMBERS ')
    ms = spawned_members(text) or []
    m = next((m for m in ms if m.get('alive')), None)
    return (m['position'] if m else None), at, rtt, (m or {}).get('porter_m')


def possync():
    if skipped('possync'): return
    policy = live.http('GET', '/coop/policy')
    rule = next((s.get('value') for s in policy.get('settings', []) if s.get('key') == 'enemies'), None)
    marks, t0 = begin('possync'); v = values('possync'); v['server_rule_enemies'] = rule
    check('server_rule_enemies', rule == S['enemies'])
    own = posts(marks, 0, remote=False, games='all'); copy = posts(marks, 1, 20, remote=True, games='all')
    tags = (own and own['tag'], copy and copy['tag']); v['tags'] = list(tags)
    ok = bool(own and copy) and all(listed(s, tags[s], 40, t0)[1] is not None for s in (0, 1))
    live.require('sync_listed_both', ok)
    near = until(lambda: (lambda r: r[3] is not None and r[3] <= 8)(member_place(0, tags[0])), 40)
    live.require('sync_owner_follows_porter', near, essential=False)
    time.sleep(2)
    base = both(lambda s: member_place(s, tags[s]))
    v['base'] = [b[0] for b in base]; v['read_rtt_s'] = [b[2] for b in base]
    send(script('possync', S)['act'])
    moved_at = time.monotonic()
    prev, arrived, track = (base[0][0], base[0][1]), None, []
    while time.monotonic() - moved_at < 45:
        o = member_place(0, tags[0])
        if not (o[0] and o[1] and prev[1]):
            prev = (o[0], o[1]) if o[0] and o[1] else prev; continue
        track.append([round(o[1] - moved_at, 2), o[0]])
        if o[1] - prev[1] >= STAND_DT:
            if owner_arrived(base[0][0], prev[0], o[0], S['move_m'], o[1] - prev[1]):
                arrived = o; break
            prev = (o[0], o[1])
    v['owner_track'] = track[-12:]
    live.require('sync_owner_moved', arrived)
    v['owner_arrived'] = dict(at=arrived[0], seconds=round(arrived[1] - moved_at, 2), moved_m=round(flat_m(base[0][0], arrived[0]), 2))
    window = S['sync_s'] + (OFF_HOLD_S if S['enemies'] == 'off' else 0)
    pairs = []
    while True:
        o, f = both(lambda s: member_place(s, tags[s]))
        if o[0] and f[0] and o[1] and f[1]:
            pairs.append((round(max(o[1], f[1]) - arrived[1], 2), o[0], f[0]))
        if pairs and pairs[-1][0] > window or time.monotonic() - arrived[1] > window + 6:
            break
        if S['enemies'] == 'on' and pairs and pairs[-1][0] <= S['sync_s'] and flat_m(pairs[-1][1], pairs[-1][2]) <= FOLLOW_M:
            break
    verdict = follow_verdict(pairs, S['enemies'], S['sync_s'], base[1][0], base[0][0])
    v['pairs'] = [[t, o, f, round(flat_m(o, f), 2)] for t, o, f in pairs]; v['verdict'] = verdict
    v['steer_lines'] = [len(re.findall(r'^TRAPSTEER', new(s, marks), re.M)) for s in (0, 1)]
    if S['enemies'] == 'on':
        check('sync_follower_within_3m', verdict['ok'])
        # 2026-11-27: the follower copy walks to the owner's place (sync_walks) instead of the 12 m snap (sync_puts).
        text, _, _ = ask(1, f'spawnmembers tag {tags[1]}', r'^SPAWNMEMBERS ')
        fm = spawned_members(text) or []
        v['follower_sync'] = [dict(walks=m.get('sync_walks'), puts=m.get('sync_puts')) for m in fm]
        if fm and all(m.get('sync_walks') is None for m in fm):
            live.skip('sync_follower_walked', 'this build has no sync_walks/sync_puts (fix/followercopy not merged)')
        else:
            check('sync_follower_walked', bool(fm) and any(isinstance(m.get('sync_walks'), int) and m['sync_walks'] > 0 for m in fm)
                  and all(m.get('sync_puts') == 0 for m in fm))
        live.skip('sync_follower_not_moved', 'enemies on (CONVOYTRAPS_ENEMIES=off runs it)')
    else:
        check('sync_follower_not_moved', verdict['ok'])
        live.skip('sync_follower_within_3m', 'enemies off (the rule stops the STEERs)')
    end('possync', marks)


def shared_life():
    if skipped('shared_life'): return
    marks, t0 = begin('shared_life'); v = values('shared_life')
    own = posts(marks, 0, remote=False, games='all'); copy = posts(marks, 1, 20, remote=True, games='all')
    tags = (own and own['tag'], copy and copy['tag']); v['tags'] = list(tags)
    seen = [listed(s, tags[s], 90, t0) if tags[s] else ([], None) for s in (0, 1)]
    v['listed_s'] = [x[1] for x in seen]
    live.require('life_listed_both', all(x[1] is not None for x in seen))
    v['life_before'] = [life_pct(x[0], tags[s]) for s, x in enumerate(seen)]
    send(script('shared_life', S)['act'], dict(K0=tags[0]))
    hit = time.monotonic()
    a = {}
    def lowered_a():
        rows, at, rtt = mstate(0); a.update(life=life_pct(rows, tags[0]), at=at, rtt=rtt)
        return a['life'] is not None and a['life'] <= LIFE_A
    live.require('life_hit_s0', until(lowered_a, 15))
    v['s0'] = dict(life=a['life'], seconds=round(a['at'] - hit, 2), rtt=a['rtt'])
    b = {}
    def lowered_b():
        rows, at, rtt = mstate(1); b.update(life=life_pct(rows, tags[1]), at=at, rtt=rtt)
        return b['life'] is not None and b['life'] <= LIFE_B
    got = until(lowered_b, max(10, 3 * S['sync_s']))
    v['s1'] = dict(life=b.get('life'), seconds_after_s0=round(b['at'] - a['at'], 2) if got and b.get('at') else None, rtt=b.get('rtt'))
    check('life_s1_le61', bool(got))
    check('life_synced_in_time', bool(got) and synced(a['at'], b.get('at'), S['sync_s']))
    v['trapsync_lines'] = [re.findall(r'^(?:TRAPSYNC traplife[^\n]*|JOB action shared life[^\n]*)', new(s, marks), re.M)[-4:] for s in (0, 1)]
    end('shared_life', marks)


def cleared():
    if skipped('cleared'): return
    marks, t0 = begin('cleared'); v = values('cleared')
    def tag_of(slot, far):
        def one():
            for p in posted(new(slot, marks)):
                if p['remote'] == (slot == 1) and p['options'].get('games') == 'all' and ('until.far' in p['options']) == far:
                    return p['tag']
        return until(one, 30)
    T = dict(K0=tag_of(0, False), K1=tag_of(1, False), Kf0=tag_of(0, True), Kf1=tag_of(1, True)); v['tags'] = T
    live.require('clear_listed_both', all(T.values()) and all(listed(s, T[k], 40, t0)[1] is not None
                                                             for s, k in ((0, 'K0'), (1, 'K1'), (0, 'Kf0'), (1, 'Kf1'))))
    # Part 1: the group of 2 killed in s0; with killgroup the convoy's TrapCleared gives s1's copy back.
    act = script('cleared', S)['act']; how = None
    a = {}
    def none_alive(slot, tag, store):
        rows, at, rtt = mstate(slot); store.update(alive=alive(rows, tag), at=at, rtt=rtt, rows=rows)
        return at is not None and not store['alive']
    for who, file, line in act:
        mark = len(log(0))
        send([(who, file, line)], T)
        if until(lambda: none_alive(0, T['K0'], a), 8 if line.startswith('killgroup') else 15):
            how = line.split()[0]; break
        v[line.split()[0] + '_answer'] = [l[:200] for l in log(0)[mark:].splitlines() if 'killgroup' in l.lower() or 'despawn' in l.lower()][-4:]
    v['killed_by'] = how
    check('clear_killed_s0', how is not None)
    if how == 'killgroup' or (how == 'despawn' and S['kill'] == 'despawn'):
        # CONVOYTRAPS_KILL=despawn: the convoy's TrapDespawned (2026-11-27) gives s1's copy back as well (not cleared).
        b = {}
        got = until(lambda: none_alive(1, T['K1'], b), max(10, 3 * S['sync_s']))
        v['cleared'] = dict(s1_alive=b.get('alive'), seconds_after_s0=round(b['at'] - a['at'], 2) if got else None, rtt=[a.get('rtt'), b.get('rtt')])
        check('cleared_s1_none_alive', bool(got))
        check('cleared_in_time', bool(got) and synced(a['at'], b['at'], S['sync_s']))
        v['cleared_lines'] = [re.findall(r'^JOB (?:They are beaten[^\n]*|Trap despawned[^\n]*|action cleanup of spawn[^\n]*)', new(s, marks), re.M)[-3:] for s in (0, 1)]
    else:
        why = 'killgroup is not in this build: a despawn gives the group back without beating it, so no TrapCleared is sent'
        live.skip('cleared_s1_none_alive', why); live.skip('cleared_in_time', why)
        time.sleep(4); v['s1_alive_after_despawn'] = alive(mstate(1)[0], T['K1'])
    # Part 2: s0 goes far: its until.far copy is given back by its lifetime (TrapGone); s1's goes too.
    send(script('cleared', S)['act2'])
    left = time.monotonic(); a2 = {}
    def gone_a():
        rows, at, rtt = mstate(0); a2.update(alive=alive(rows, T['Kf0']), expired=expired(rows, T['Kf0']), at=at, rtt=rtt)
        return at is not None and a2['expired'] and not a2['alive']
    ok = until(gone_a, 40)
    v['gone_s0'] = dict(seconds=round(a2['at'] - left, 2) if ok else None, expired=a2.get('expired'), alive=a2.get('alive'))
    check('gone_s0_expired', bool(ok))
    b2 = {}
    got = ok and until(lambda: none_alive(1, T['Kf1'], b2), max(10, 3 * S['sync_s']))
    v['gone_s1'] = dict(alive=b2.get('alive'), seconds_after_s0=round(b2['at'] - a2['at'], 2) if got else None,
                        expired_here=expired(b2.get('rows') or [], T['Kf1']))
    check('gone_s1_given_back', bool(got))
    check('gone_in_time', bool(got) and synced(a2['at'], b2.get('at'), S['sync_s']))
    end('cleared', marks)


def authority(slot, tag):
    """`authority tag K` in one copy: (the first member's row or None, the time its answer was complete, its round trip)."""
    text, at, rtt = ask(slot, f'authority tag {tag}', r'^AUTHORITY \d+ member\(s\)')
    rows = authority_rows(text)
    return (rows[0] if rows else None), at, rtt


def hand_pose(authority_slot, t_from, t_to):
    """enemypose.compare over one window (the mod's `t`): the copy `authority_slot`'s `mine` lines against the other's `puppet` lines."""
    import enemypose
    return enemypose.compare(log(authority_slot), log(1 - authority_slot), t_from, t_to)


def best_member(result):
    """The compared member with the most samples (enemypose's per-member dict), or None."""
    ms = list((result or {}).get('members', {}).values())
    return max(ms, key=lambda m: m['samples']) if ms else None


def handover():
    """sync=authority: s0 owns the member, then the nearer Sam (s1) takes it over, and its copy animates s0's puppet."""
    if skipped('handover'): return
    marks, t0 = begin('handover'); v = values('handover')
    own = posts(marks, 0, remote=False, games='all'); copy = posts(marks, 1, 20, remote=True, games='all')
    tags = (own and own['tag'], copy and copy['tag']); v['tags'] = list(tags)
    live.require('handover_listed_both', bool(own and copy) and all(listed(s, tags[s], 40, t0)[1] is not None for s in (0, 1)))
    near = until(lambda: (lambda r: r[3] is not None and r[3] <= 8)(member_place(0, tags[0])), 40)
    live.require('handover_owner_follows_porter', near, essential=False)
    time.sleep(2)
    # a. the start: s0 owns it, s1 holds a sleeping puppet of the same epoch
    clock = lambda: max([c for c in (pose_clock(log(0)), pose_clock(log(1))) if c is not None], default=None)
    a0 = clock(); begun = time.monotonic(); time.sleep(S['handover_a_s'])
    state = {}
    def at_start():
        r = both(lambda s: authority(s, tags[s])); state['rows'] = [x[0] for x in r]; state['rtt'] = [x[2] for x in r]
        return start_epoch(*state['rows']) is not None
    until(at_start, 15)
    a1 = clock(); epoch_a = start_epoch(*state['rows'])
    v['start'] = dict(rows=state['rows'], rtt=state['rtt'], seconds=round(time.monotonic() - begun, 2), window_t=[a0, a1])
    live.require('handover_start_s0_owns', bool(state['rows'][0]) and state['rows'][0].get('mine') is True, essential=False)
    live.require('handover_start_s1_puppet', epoch_a is not None, essential=False)
    # b. s1's porter 3 m from the member (as s0 reads it), s0's 40 m from it, both east: the member walks past s1
    place = member_place(0, tags[0])[0]
    live.require('handover_placed', place)
    P1, P0 = [place[0] + HAND_AT_M, place[1], place[2]], [place[0] + HAND_AWAY_M, place[1], place[2]]
    v['member_at_placing'] = place; v['porters'] = dict(s1=P1, s0=P0, s1_m=HAND_AT_M, s0_m=HAND_AWAY_M)
    send(script('handover', S)['act'], dict(P1=words(P1), P0=words(P0)))
    b0 = time.monotonic(); seen = {}
    def handed():
        r = both(lambda s: authority(s, tags[s])); seen['rows'] = [x[0] for x in r]; seen['seconds'] = round(time.monotonic() - b0, 2)
        return agreed_epoch(*seen['rows']) is not None
    got = until(lambda: handed(), S['handover_s'], step=1.0)
    epoch_b = agreed_epoch(*seen['rows'])
    v['handover'] = dict(rows=seen['rows'], seconds=seen['seconds'] if got else None, epoch_before=epoch_a, epoch_after=epoch_b)
    check('handover_agreed', bool(got))
    check('handover_epoch_up', epoch_a is not None and epoch_b == epoch_a + 1)
    # c. hold: both porters still; each copy's ENEMYANIM counters (every 10 s) before and after, a picture at both ends
    anim0 = [enemyanim_last(log(s)) for s in (0, 1)]
    h0, wall0, mono0 = clock(), time.time(), time.monotonic()
    v['pictures_start'] = live.pictures('handover_hold_start')
    time.sleep(max(0.0, S['hold_s'] - (time.monotonic() - mono0)))
    h1, wall1 = clock(), time.time()
    v['pictures_end'] = live.pictures('handover_hold_end')
    anim1 = [enemyanim_last(log(s)) for s in (0, 1)]
    v['hold'] = dict(window_t=[h0, h1], window_wall=[round(wall0, 3), round(wall1, 3)], seconds=S['hold_s'], enemyanim_start=anim0, enemyanim_end=anim1,
                     rows_end=[x[0] for x in both(lambda s: authority(s, tags[s]))])
    check('handover_s1_says', grew(anim0[1], anim1[1], 'said'))
    check('handover_s0_animated', grew(anim0[0], anim1[0], 'heard', 'writes', 'places'))
    # d. enemypose.py: s1's copy as the authority, s0's as the puppet over the hold; the reverse over (a)
    result = hand_pose(1, h0, h1) if h0 is not None and h1 is not None else None
    v['pose_hold_s1_to_s0'] = result; best = best_member(result)
    reverse = hand_pose(0, a0, a1) if a0 is not None and a1 is not None else None
    v['pose_start_s0_to_s1'] = reverse if best_member(reverse) else dict(samples=0, result=reverse)
    follows = bool(best) and best['median'] < POSE_MEDIAN_DEG
    v['pose_follows'] = dict(kind=S['handover_kind'], median=best and best['median'], limit=POSE_MEDIAN_DEG, ok=follows)
    if S['handover_kind'] == 'mule':
        check('handover_pose_follows', follows)
    else:
        live.skip('handover_pose_follows', f"kind {S['handover_kind']}: recorded in values.handover.pose_follows only")
    end('handover', marks)


try:
    live.setup(configure, server_args(S))
    live.run_stages([('games_all', games_all), ('games_trigger', games_trigger), ('games_player', games_player),
                     ('possync', possync), ('shared_life', shared_life), ('cleared', cleared), ('handover', handover)])
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
    try:
        report['last_lines'] = [last_lines(log(s)) for s in (0, 1)]
    except Exception:
        pass
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
