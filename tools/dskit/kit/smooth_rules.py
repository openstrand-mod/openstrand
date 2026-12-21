"""What the smooth smoke judges (pure; tests/test_smooth_smoke.py): what the mod draws as a player must move in every frame.

The mod's tick runs at most every 50 ms (redirect.cpp dispatch_game_thread), about 20 times a second. Whatever is moved only there is
drawn in steps beside a world that moves in every frame. At 20 frames a second nobody can see it, so a run that is not clearly faster
than the tick proves nothing: it FAILS as `too slow to tell`, it never passes."""
import math
import re

TICK_RATE = 20
MIN_RATE = 2 * TICK_RATE     # Sam's own moves a second, the frame rate of the run: below this the run cannot tell
MIN_SPEED = 1.5              # metres a second: he really walked or ran
MIN_STANDING = .3            # the part of the sample in which the character stood in for Sam (the camera not inside it)
EVERY_FRAME = .9             # a follower's moves against Sam's
TOO_OFTEN = 2.5              # ... a case is put twice in a frame with a tick in it; more often is two hands pulling at it
MAX_LAG = 2.5                # how far behind Sam, in Sam's own steps (frames)
LAG_SLACK = .03              # metres
SWAY = .25                   # metres a pack or a case may sway against Sam between the 10th and the 90th percentile (the spine bends), beside the lag
MAX_OWN_PACK = .05           # the part of the frames in which Sam's own backpack may stay unhidden beside its copy
FELL = .8                    # metres: a backpack nearer to its wearer than this in a tenth of the sample (p10) is on a Sam who fell or
                             # stumbled under his load: nothing to judge, one more sample (live 2026-12-21: median 0.43 m in his own game,
                             # 0.39 m on the other screen; 2026-12-22: p10 0.39 m in his own game, 0.52 m on the other; upright p10 0.94-1.0)


SELF = 18446744073709551615  # chargear::SelfGearKey: the player's own cases in the STACK rows


def body(log):
    """The entity (hex) of the character this player sees themself as, the last one made; None without one."""
    found = re.findall(r'^SELFVIEW CHARACTER spawned \S+ for player 0 in \d+ ms \(entity 0x([0-9a-f]+)\)', log, re.M)
    return found[-1] if found else None


def other(log, player):
    """The entity (hex) of the character PLAYER is drawn as in this copy."""
    found = re.findall(rf'^CHARACTER spawned \S+ for player {player} in \d+ ms \(entity 0x([0-9a-f]+)\)', log, re.M)
    return found[-1] if found else None


def sam_body(log):
    """The entity (hex) of the Sam body this copy draws another player as (others.h; one other player), the last one made."""
    found = re.findall(r'^OTHERS BODY own body 0x([0-9a-f]+) made', log, re.M)
    return found[-1] if found else None


def cases(log, player=SELF):
    found = re.findall(rf'^STACK player {player} meshes ?([0-9a-f ]*)$', log, re.M)
    return found[-1].split() if found else []


def let_go(answer, before, after, name='case'):
    """ANSWER (one half of the reader's) without the cases of the list BEFORE the sample that the mod let go during it (not in AFTER: a case
    put down). Their memory is the game's again, so what was read there says nothing. -> the names taken out."""
    gone = [f'{name}_{n}' for n, mesh in enumerate(before) if mesh not in after]
    for n in gone:
        answer['moves'].pop(n, None); answer['away'].pop(n, None)
    return gone


def followers(s, lead, skip, wrong):
    """What hangs on LEAD ('sam' or 'other') must move as often as this copy draws frames, and stay where it hangs."""
    frames, lag = s['moves']['sam'], MAX_LAG * s['step'] + LAG_SLACK
    for name, rate in s['moves'].items():
        if name in skip: continue
        if rate < EVERY_FRAME * frames: wrong.append(f'{name} moves {rate} times a second beside {frames} frames: it jerks')
        if rate > TOO_OFTEN * frames: wrong.append(f'{name} moves {rate} times a second beside {frames} frames: it is moved to and fro')
        if name.endswith('_pose'): continue   # a pose has no place: only how often a new one is drawn
        d = s['away'].get(name)
        if not d or not all(math.isfinite(d[k]) for k in ('p10', 'median', 'p90')): wrong.append(f'{name} is at no readable place')
        elif name == 'body':
            if d['p90'] > lag: wrong.append(f"body is {d['p90']} m from Sam, at most {lag:.3f}")
        elif name != lead and d['p90'] - d['p10'] > lag + SWAY:
            wrong.append(f"{name} swings {d['p90'] - d['p10']:.3f} m against {lead}, at most {lag + SWAY:.3f}")


def fell(away, name):
    """True when NAME (a backpack) came near its wearer in a tenth of the sample or more: he fell or stumbled with his load."""
    d = away.get(name)
    return bool(d and d.get('p10') is not None and d['p10'] < FELL)


def judge(s):
    """-> (what is wrong with this player's own character, empty when smooth). S: smooth_read.py's answer."""
    wrong, frames = [], s['moves'].get('sam', 0)
    if frames < MIN_RATE: wrong.append(f'too slow to tell: {frames} frames a second, at least {MIN_RATE} needed')
    if s['speed'] < MIN_SPEED: wrong.append(f"he did not run: {s['speed']} m/s, at least {MIN_SPEED} needed")
    if s['standing'] < MIN_STANDING: wrong.append(f"the character stood in for only {s['standing']:.0%} of the sample")
    if fell(s['away'], 'own_pack'): wrong.append(f"he fell or stumbled: his backpack {s['away']['own_pack']['p10']} m from him (p10), at least {FELL}")
    if wrong: return wrong
    if 'pack_copy' not in s['moves']: wrong.append('no backpack on the character')
    if 'body_pose' not in s['moves']: wrong.append("the character's pose was not read")
    followers(s, 'sam', ('sam', 'own_pack', 'sam_pose'), wrong)
    if 'own_pack' in s['moves']:
        if s['own_pack_frames'] is None: wrong.append('no whole frame was seen')
        elif s['own_pack_frames'] > MAX_OWN_PACK:
            wrong.append(f"Sam's own backpack is drawn beside its copy in {s['own_pack_frames']:.0%} of the frames")
    return wrong


def judge_other(s):
    """-> (what is wrong with the other player's character in this copy, empty when smooth)."""
    o = s.get('other')
    if not o: return ["the other player's character was not read"]
    wrong, frames = [], o['moves'].get('sam', 0)
    if frames < MIN_RATE: wrong.append(f'too slow to tell: {frames} frames a second, at least {MIN_RATE} needed')
    if o['speed'] < MIN_SPEED: wrong.append(f"the other player did not run: {o['speed']} m/s, at least {MIN_SPEED} needed")
    if fell(o['away'], 'other_pack'):
        wrong.append(f"the other player fell or stumbled: their backpack {o['away']['other_pack']['p10']} m from them (p10), at least {FELL}")
    if wrong: return wrong
    if 'other_pack' not in o['moves']: wrong.append("no backpack on the other player's character")
    if 'other_pose' not in o['moves']: wrong.append("the other player's character's pose was not read")
    followers(o, 'other', ('sam',), wrong)
    return wrong
