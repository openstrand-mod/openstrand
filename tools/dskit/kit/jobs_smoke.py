#!/usr/bin/env python3
"""One copy: the mod's jobs (the mod repository's docs/jobs-design.md, "Interfaces as built"), live. Needs a mod build
with the job runner and the spawner commands. Usage: jobs_smoke.py TAG [--dry|--plan]
(dskit smoke jobs TAG)

s0 on ep3-28h with game_thread, puppet_probe, jobs (job_actions boss) and notices. Every step is soft: it is recorded in
`steps` (and `soft_failed`) and the run goes on. Each step takes a picture (`<runtag>-NN-name.png`) and keeps the mod's
`JOB` and `SPAWN` lines it added. A job is a file the smoke writes into s0's mod folder (`jobs/NAME.dsjob.json`, the
presence axes: x, y up, z; the porter's place read in the game's axes x, y, z up) and loads with `puppet.job`.
Parts (JOBS_PARTS, default race,traps,server,board,story; they run in this order, spawn and arena before story):

race   goto JOBS_OPEN_AT (1145,295,165: open ground at Lake Knot; from the spawn W met a wall after 2.6 m); W
       for JOBS_PROBE_MS (1500) twice (no way: the camera turned, at most JOBS_TURNS times): the second leg's line is the way he walks (the first turns him to the
       camera's forward); a race job along it: start (8 m) where he stopped, checkpoints (10 m) Ridge at 20 m, Pass at
       40 m, End at 60 m, a circle area at 30 m whose
       trigger says a line and posts `rain 60`. `load smoke race`, `go` (alone and offline: the countdown in this game):
       states ready -> held -> running (picture of the caption); W for JOBS_WALK_MS (26000): Ridge and Pass reached,
       `puppet.cargo rain 60` posted and taken (`WEATHER test: rain`), `JOB result finished`. JOBS_MOVE=goto (or a porter
       that did not move) runs it as a convoy job of one with `puppet.ride goto` to each point instead (a race refuses
       teleports).
traps  goto JOBS_BT (668,252,175: the BT area; game axes); blood, craters (`voidout 0`) and cleared spheres
       (spawners_read); a convoy job of one: stage 1 survive JOBS_FIGHT_S (25) s with a boss trap at stage start (a
       catcher at JOBS_CATCHER, 728,252.5,159.8), stage 2 reach the camp checkpoint (JOBS_CAMP, 1370,216,150, 40 m),
       stage 3 survive JOBS_MULES_S (20) s with a MULE trap at stage start (2 MULEs at JOBS_MULES_AT, 1330,216,150).
       `load traps coop`, `go`: `catcherat ... 8` posted, `SPAWN catcher fight started` (or the refusal said as the trap's
       message), a fight record active; at the stage's end `catcherat_end 101` posted, the fight over and, JOBS_CLEAR_S
       (15) s later, no cleared sphere added; goto the camp: `mulereinforce 2 1330 216 150` posted, MULEs made; at the
       end `mulerelease 0` posted, those ids out of the reinforcement list; `JOB result finished`.
server the checkout's openstrand-server.exe on loopback (port JOBS_PORT, 47909, a prefix of its own), a job token that may
       publish for `porter0`, the mod's `online_server` and `job_token` set before the launch (so `JOBS server policy`
       is read); a race job along the way W takes him (as `race`) written as `jobs/srv.dsjob.json`, `publish srv`
       (`JOB published ID`), `fetch ID race`, `go`, W in legs of JOBS_LEG_MS once the run runs: `JOB report: run start`, `JOB verdict` (track-only or verified,
       place 1) and the verdict in the caption; `board` (`JOB board 1:`) and the server's own `job-board` lists the run.
board  the job board page (feature storyjobs; the server as for `server`, started for this part too): a community job
       published (the `server` part's, else `jobs/brd.dsjob.json` where he stands), `puppet.job page open` (JOBBOARD
       open, the server's list read: `JOB server list:` with the id; picture of the page), `page key enter` twice (the
       newest row's "Load as ..."): `JOB fetched ID`, ready; `page key down` twice, `enter` (its board): `JOB board`;
       back to the list, `right` (the story list), `enter`, `enter`: `JOB story boss-octopus` loaded (not started);
       `back` twice (closed), `unload`.
story  a story job, JOBS_STORY (default order-372d7: a standard order available on ep3-28h, as the
       orders smoke uses). An order: `puppet.job story ENTRY coop`, `JOB story ENTRY`, ready (the order read available,
       no "cannot start here"); `go`: `JOB posted puppet.cargo order N`, `JOB story order under way`; the order's
       success forced with the kit's `order N+1000000000`: `JOB story order completed`, `JOB result finished`. A Boss
       Battle entry (boss-octopus ...) from the world: `go` posts `privateroom 1`, then (if the room comes)
       `replaycode CODE`, the fight (arena step 3): soft, recorded, then `abandon`; it is the run's last part (the game
       stops after it). From the room's figures view (where the replays were proven) needs the room route of the bosses
       smoke (not ported here).
arena  (before story; only when asked, JOBS_PARTS=arena: not in the default list until it passed live) a titan or whale trap of a
       job through the arena load (mod feature bosstraps: mod/bosstrap.h, config job_arena_bosses, set by this part),
       JOBS_ARENA_BOSS (titan, or whale). Places (game axes): the start JOBS_ARENA_START (the open ground), the area
       JOBS_ARENA_AREA (JOBS_ARENA_METRES, 100, east of the start), the trap's place JOBS_ARENA_AT (JOBS_ARENA_GAP, 45,
       short of the area: the porter in the area is 45 m from the boss). Each stage a step:
       arena-preload  goto the area and the trap's place (their ground; the trap's height from it), then the start; a
                      convoy job of one, one stage: reach the checkpoint at the area and `defeat` t1 (the format's
                      objective for a boss trap's boss), t1 on entering the area: boss_trap at the place; `load arena
                      coop`: `ARENATRAP BOSS load: ok`, `ARENATRAP BOSS poll: ok`, `ARENATRAP loaded`, mod_status
                      arena_trap.phase `ready`, job.arena_preload BOSS, job.arena_fight 0, nothing fired: all before the trap.
       arena-go       at the start, `go`: held -> running.
       arena-fight    goto the area: the trap fires (`-> the arena driver`), `ARENATRAP BOSS spawn: ok`, `ARENATRAP
                      fighting`, `SPAWN far catcher fight started` within 30 m of the place; phase `fighting`,
                      job.arena_fight > 0; pictures at 3 s and 10 s with a `bossstate` readout each.
       arena-beat     (default) `bosshit JOBS_ARENA_HIT` (25) at once after the spawn and again until the floor (the
                      mod's 0.05 %; the runner's beaten is <= 0.5 %): `JOB Boss beaten.`, `JOB result finished`, the life
                      readings. A Game Over first (the boss kills the porter in about 45 s) is a finding: the Game Over
                      branch. JOBS_ARENA_AWAY_M (0) moves him that much farther from the boss after the spawn.
       arena-cleanup  `ARENATRAP BOSS end, dropfar, dropkept, unload: ok` in that order, `ARENATRAP released`,
                      `catcherkept`: 0 kept and nothing borrowed, phase `idle`.
       JOBS_ARENA_LOSE=1: no hits; after the spawn the porter goes JOBS_ARENA_NEAR_M (35; 0: stays) from the boss (the
                      trap's place while the boss is not read), on the area's side: in the job's layout the titan stayed
                      passive 3+ min 45 m off, and killed in 46 s from 40 m. arena-lost (`JOB result failed ...
                      (the BOSS won)`), arena-gameover (the menu, `Load Latest Save Data / Load / Return to Title
                      Screen`: JOBS_ARENA_GAMEOVER_DOWNS downs, 0, then ENTER; then as the bosses smoke: a confirm, a
                      loading screen's Resume, a cutscene's Skip (a click, then a held press), and the cutscene's Pause
                      dialog (Skip clicked into it; RIGHT to its Skip, ENTER) until open-world play),
                      arena-gameover-cleanup (once the world stayed in open-world play JOBS_ARENA_SETTLE_S (10; the
                      mod's driver waits 5 s) and `ARENATRAP released` came: no driver step between the failed result
                      and `ARENATRAP another world`, then dropfar, dropkept, unload ok, no `end`, released, 0 kept).
       JOBS_ARENA_ABANDON=1: after JOBS_ARENA_ABANDON_S (12) of the fight `puppet.job abandon` (arena-abandon:
                      result abandoned, `JOB cleanup of boss_trap`), then arena-cleanup.
       At the end `unload`; when an arena step failed, `arena.lines` keeps the last 80 ARENATRAP/ARENALOAD/SPAWN/JOB/BOSS
       lines. Waits: JOBS_ARENA_LOAD_S (150), JOBS_ARENA_FIGHT_S (60), JOBS_ARENA_LOSE_S (180), JOBS_ARENA_RELEASE_S (120).
spawn  (only when asked, JOBS_PARTS=spawn; after board, before arena; mod feature spawnreg: the job action `spawn`, format
       2, spawnreg.h; starts the server as `server`; job_arena_bosses set when a kind is a boss) the spawn registry's job
       traps. goto JOBS_SPAWN_START (the open ground), `godmode on` (GODMODE on; off at the end), goto each stage's spawn
       place for its ground. spawn-format1 (JOBS_SPAWN_FORMAT1, 1): a format-1 job (one checkpoint 25 m east, a message)
       published, the server's copy format 1 with no traps, fetched, `go`, goto the checkpoint: the message, `JOB result
       finished`, no spawn line. spawn-format-gate: the spawn job saying format 1 is refused at load (`a spawn action
       needs format 2`). spawn-load: the format-2 job (a convoy job of one; stage i reaches checkpoint i, JOBS_SPAWN_STEP
       (80) m apart east; at each stage's start a trigger spawns its groups JOBS_SPAWN_SIDE (40) m north of the stage's
       checkpoint) published (one publish a minute: tried again after it), the server's copy format 2 with traps
       [spawn] and its tier, fetched. JOBS_SPAWN_STAGES (`soldier 3;titan 2 hold,quad 1;soldier_ww2 2`: stages by `;`,
       groups by `,`, `KIND N [hold|roam|toward]`). For each stage: -alive (`JOB posted puppet.cargo spawn KIND N X Y Z
       BEHAVIOUR spread S tag K` for each group, `spawned` until each is placed, JOBS_SPAWN_WAIT_S (150): each group of
       tag K alive N/N, owner tag:K, no despawn yet), -despawn (goto its checkpoint: `JOB Stage i+1/n.`, or the last
       `JOB result finished`; JOBS_SPAWN_END=abandon: `puppet.job abandon` on the last, `JOB result abandoned` and
       `cleanup of spawn (stopped by the player)`; then `despawn tag K` posted for each, `SPAWNREG 1 group(s) of tag K
       to release`, each group gone within JOBS_SPAWN_GONE_S (60)). spawn-empty: `spawned` holds no group (queued,
       placing, alive, releasing) and no unit load; no `GODMODE blood 0`. At the end `unload`, `despawn all`, `godmode
       off`; a failed spawn step keeps the last 80 SPAWNREG/JOB/HUMANLOAD/BOSSAPI/GODMODE/SPAWN lines (`spawn.lines`).

Before and after the run: blood, craters and cleared spheres (`world_changes`). s0's saves are put back to ep1 at the
end and the real saves compared as always. Pass: in the world, the deployed mod has jobs (`JOBS on`), alive, no
fault record, saves unchanged, both slots verify. The findings are the steps."""
import argparse, json, math, os, re, shutil, subprocess, sys, time
import smokelib, obstacle_walk
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from spawnprobe_smoke import places, read_spawners, POS
from spawntest_smoke import spawn_lines, craters, crater_rows, made

BASELINE = 'ep3-28h'
CONFIG = dict(game_thread=True, puppet_probe=True, jobs=True, job_actions='boss', notices=True)
ARENA_CONFIG = dict(job_arena_bosses=True)   # the titan and whale traps (on in test mode only; set for the arena part)
PARTS = ('race', 'traps', 'server', 'board', 'story', 'arena', 'spawn')
DEFAULT_PARTS = ('race', 'traps', 'server', 'board', 'story')   # arena, spawn: only when asked, until they passed live
SERVER_PARTS = ('server', 'board', 'spawn')   # the parts that start the checkout's openstrand-server.exe before the launch
MOVES = ('walk', 'goto')
ARENA_BOSSES = ('titan', 'whale')
ARENA_ENDS = ('beat', 'lose', 'abandon')


def env_point(name, default=None):
    text = os.environ.get(name, default)
    return None if not text else list(places(f'p={text}')[0][1:])


def settings():
    parts = [p.strip() for p in os.environ.get('JOBS_PARTS', ','.join(DEFAULT_PARTS)).split(',') if p.strip()]
    if not parts or any(p not in PARTS for p in parts):
        raise ValueError(f'JOBS_PARTS: some of {",".join(PARTS)}')
    move = os.environ.get('JOBS_MOVE', 'walk')
    if move not in MOVES:
        raise ValueError('JOBS_MOVE: walk or goto')
    open_at = env_point('JOBS_OPEN_AT', '1145,295,165')
    return dict(parts=parts, move=move, bt=env_point('JOBS_BT', '668,252,175'), catcher=env_point('JOBS_CATCHER', '728,252.5,159.8'),
                camp=env_point('JOBS_CAMP', '1370,216,150'), mules_at=env_point('JOBS_MULES_AT', '1330,216,150'),
                probe_ms=int(os.environ.get('JOBS_PROBE_MS', '1500')), walk_ms=int(os.environ.get('JOBS_WALK_MS', '26000')),
                fight_s=int(os.environ.get('JOBS_FIGHT_S', '25')), mules_s=int(os.environ.get('JOBS_MULES_S', '20')),
                clear_s=int(os.environ.get('JOBS_CLEAR_S', '15')), settle_s=int(os.environ.get('JOBS_SETTLE', '20')),
                port=int(os.environ.get('JOBS_PORT', '47909')), open_at=open_at,
                turns=int(os.environ.get('JOBS_TURNS', '4')), leg_ms=int(os.environ.get('JOBS_LEG_MS', '5000')),
                story=os.environ.get('JOBS_STORY', 'order-372d7'), **arena_settings(open_at), **spawn_settings(open_at))


def arena_settings(open_at):
    """The arena part's switches (JOBS_ARENA_*): the boss, how the fight ends, the three places (game axes) and the
    waits. Default places: the start on the open ground, the area JOBS_ARENA_METRES (100) east of it, the trap's place
    JOBS_ARENA_GAP (45) short of the area (between the two: the porter in the area is 45 m from the boss)."""
    boss = os.environ.get('JOBS_ARENA_BOSS', 'titan')
    if boss not in ARENA_BOSSES:
        raise ValueError('JOBS_ARENA_BOSS: titan or whale')
    lose, abandon = os.environ.get('JOBS_ARENA_LOSE') == '1', os.environ.get('JOBS_ARENA_ABANDON') == '1'
    if lose and abandon:
        raise ValueError('JOBS_ARENA_LOSE and JOBS_ARENA_ABANDON: one at a time')
    metres, gap = float(os.environ.get('JOBS_ARENA_METRES', '100')), float(os.environ.get('JOBS_ARENA_GAP', '45'))
    if not 0 < gap < metres <= 450:
        raise ValueError('JOBS_ARENA_METRES and JOBS_ARENA_GAP: 0 < gap < metres <= 450 (the preload reaches 500 m)')
    near = float(os.environ.get('JOBS_ARENA_NEAR_M', '35'))
    if near and not 5 <= near <= 200:
        raise ValueError('JOBS_ARENA_NEAR_M: 0 (stay) or 5..200 m from the boss')
    hit = int(os.environ.get('JOBS_ARENA_HIT', '25'))
    if not 1 <= hit <= 100:
        raise ValueError('JOBS_ARENA_HIT: 1..100 (percentage points of full life per bosshit)')
    start = env_point('JOBS_ARENA_START') or open_at
    area, trap = arena_places(start, metres, gap)
    return dict(arena_boss=boss, arena_end='lose' if lose else 'abandon' if abandon else 'beat', arena_start=start,
                arena_area=env_point('JOBS_ARENA_AREA') or area, arena_at=env_point('JOBS_ARENA_AT') or trap,
                arena_radius=int(os.environ.get('JOBS_ARENA_RADIUS', '12')), arena_hit=hit,
                arena_load_s=int(os.environ.get('JOBS_ARENA_LOAD_S', '150')), arena_fight_s=int(os.environ.get('JOBS_ARENA_FIGHT_S', '60')),
                arena_lose_s=int(os.environ.get('JOBS_ARENA_LOSE_S', '180')), arena_release_s=int(os.environ.get('JOBS_ARENA_RELEASE_S', '120')),
                arena_abandon_s=int(os.environ.get('JOBS_ARENA_ABANDON_S', '12')), arena_away_m=float(os.environ.get('JOBS_ARENA_AWAY_M', '0')),
                arena_gameover_downs=int(os.environ.get('JOBS_ARENA_GAMEOVER_DOWNS', '0')), arena_near_m=near,
                arena_settle_s=int(os.environ.get('JOBS_ARENA_SETTLE_S', '10')))


def spawn_settings(open_at):
    """The spawn part's switches (JOBS_SPAWN_*): the stages' groups, how the run ends, the places and the waits."""
    end = os.environ.get('JOBS_SPAWN_END', 'finish')
    if end not in SPAWN_ENDS:
        raise ValueError('JOBS_SPAWN_END: finish or abandon')
    step, side = float(os.environ.get('JOBS_SPAWN_STEP', '80')), float(os.environ.get('JOBS_SPAWN_SIDE', '40'))
    if not 30 <= step <= 300 or not 0 <= side <= 200:
        raise ValueError('JOBS_SPAWN_STEP 30..300 and JOBS_SPAWN_SIDE 0..200 (metres)')
    wait, gone = int(os.environ.get('JOBS_SPAWN_WAIT_S', '150')), int(os.environ.get('JOBS_SPAWN_GONE_S', '60'))
    if not 10 <= wait <= 600 or not 5 <= gone <= 300:
        raise ValueError('JOBS_SPAWN_WAIT_S 10..600, JOBS_SPAWN_GONE_S 5..300')
    return dict(spawn_stages=spawn_stages(os.environ.get('JOBS_SPAWN_STAGES', DEFAULT_SPAWN_STAGES)), spawn_end=end,
                spawn_start=env_point('JOBS_SPAWN_START') or open_at, spawn_step=step, spawn_side=side, spawn_wait_s=wait, spawn_gone_s=gone,
                spawn_format1=os.environ.get('JOBS_SPAWN_FORMAT1', '1') != '0')


# -- game-free helpers (tests) ------------------------------------------------------------------------------------------
def presence(game):
    """A place in the game's axes (x, y on the ground, z up) in the job's presence axes (x, y up, z), quarter metres."""
    q = lambda v: round(v * 4) / 4
    return [q(game[0]), q(game[2]), q(game[1])]


def heading(before, after):
    """The unit ground direction from BEFORE to AFTER (game axes), or None when he moved less than 2 m."""
    dx, dy = after[0] - before[0], after[1] - before[1]; d = math.hypot(dx, dy)
    return None if d < 2 else [dx / d, dy / d]


def along(origin, direction, metres):
    return [origin[0] + direction[0] * metres, origin[1] + direction[1] * metres, origin[2]]


def race_job(origin, direction, mode='race'):
    """The race job (game axes in): start at ORIGIN, Ridge 20 m, Pass 40 m, End 60 m along DIRECTION, a 30 m area whose
    trigger says a line and posts a 60 s rain."""
    p = lambda m: presence(along(origin, direction, m))
    return dict(format=1, name='Smoke line', text='The kit smoke: two checkpoints and a rain.', modes=[mode], team=dict(min=1, max=8),
                start=dict(at=presence(origin), radius=8, countdown=True),
                checkpoints=[dict(id='c1', at=p(20), radius=10, name='Ridge'), dict(id='c2', at=p(40), radius=10, name='Pass'),
                             dict(id='c3', at=p(60), radius=10, name='End')],
                areas=[dict(id='a1', circle=dict(at=p(30), radius=8))],
                stages=[dict(id='s1', objectives=[dict(reach=['c1', 'c2', 'c3'], order=True)])],
                triggers=[dict(id='t1', when=dict(enter='a1'), do=[dict(message='Rain on the line.'), dict(rain=dict(seconds=60))])])


def traps_job(origin, catcher, camp, mules_at, fight_s, mules_s):
    """The trap job (game axes in): stage 1 a boss trap (a catcher at CATCHER) and survive FIGHT_S s; stage 2 reach the
    camp; stage 3 a MULE trap (2 at MULES_AT) and survive MULES_S s."""
    return dict(format=1, name='Smoke traps', text='The kit smoke: a boss trap and a MULE trap, each cleaned up.', modes=['coop'],
                team=dict(min=1, max=8), start=dict(at=presence(origin), radius=10, countdown=True),
                checkpoints=[dict(id='camp', at=presence(camp), radius=40, name='Camp')],
                stages=[dict(id='s1', objectives=[dict(survive=dict(seconds=fight_s))]),
                        dict(id='s2', objectives=[dict(reach=['camp'])]),
                        dict(id='s3', objectives=[dict(survive=dict(seconds=mules_s))])],
                triggers=[dict(id='t1', when=dict(stage='s1', at='start'), do=[dict(message='A catcher is coming.'), dict(boss_trap=dict(boss='catcher', at=presence(catcher)))]),
                          dict(id='t2', when=dict(stage='s3', at='start'), do=[dict(message='MULEs!'), dict(mule_trap=dict(count=2, at=presence(mules_at)))])])


def game_line(at):
    """A spawner line's place (game axes, as jobaction.h gamePlace writes it from the job's quarter metres)."""
    def d(v):
        s = f'{v:.2f}'.rstrip('0').rstrip('.')
        return '0' if s == '-0' else s
    p = presence(at)
    return f'{d(p[0])} {d(p[2])} {d(p[1])}'


def story_order(entry):
    """The native id of a story entry `order-HEX` (None for a Boss Battle entry)."""
    m = re.fullmatch(r'order-([0-9a-f]{1,8})', entry)
    return int(m.group(1), 16) if m else None


def listed(text):
    """`JOB server list: ID vN ...` rows: the ids, in the server's order."""
    return re.findall(r'^JOB server list: ([0-9a-z]{12}) v\d+', text, re.M)


def published(text):
    m = re.search(r'^JOB published ([0-9a-z]{12}) v(\d+) digest ([0-9a-f]{32})', text, re.M)
    return dict(id=m.group(1), version=int(m.group(2)), digest=m.group(3)) if m else None


def verdict(text):
    """`JOB verdict V place N likes L[ (reason)]`: dict or None."""
    m = re.search(r'^JOB verdict (\S+) place (\d+) likes (\d+)(?: \((.*)\))?$', text, re.M)
    return dict(verdict=m.group(1), place=int(m.group(2)), likes=int(m.group(3)), reason=m.group(4) or '') if m else None


def job_lines(text):
    return re.findall(r'^JOB [^\n]*', text, re.M)


def states(text):
    """`JOB state A -> B` rows: the states in order (the first's A, then every B)."""
    rows = re.findall(r'^JOB state (\w+) -> (\w+)', text, re.M)
    return ([rows[0][0]] + [b for _, b in rows]) if rows else []


def posted(text):
    return re.findall(r'^JOB posted (puppet\.\w+ [^\n]*)', text, re.M)


def result(text):
    """`JOB result STATE N ms[, ...][ (reason)]`: dict(state, ms, rest) or None."""
    m = re.search(r'^JOB result (\w+) (\d+) ms([^\n]*)', text, re.M)
    return dict(state=m.group(1), ms=int(m.group(2)), rest=m.group(3).strip()) if m else None


def said(text, words):
    return any(words in l for l in job_lines(text))


# -- the arena part (titan and whale traps through the arena load: the mod's bosstrap.h driver) -----------------------
def arena_places(start, metres, gap):
    """The default area (METRES east of START) and trap place (GAP m short of the area, between the two), game axes."""
    return along(start, [1.0, 0.0], metres), along(start, [1.0, 0.0], metres - gap)


def near_place(boss, area, metres):
    """The LOSE run's place for the porter (game axes): METRES from BOSS (the boss's place, else the trap's) towards AREA
    (where the porter is when the trap fires), the height between the two; AREA itself when they are one place."""
    d = math.dist(boss[:2], area[:2])
    if d < 1e-6: return list(area)
    f = metres / d
    return [round(boss[0] + (area[0] - boss[0]) * f, 1), round(boss[1] + (area[1] - boss[1]) * f, 1),
            round(boss[2] + (area[2] - boss[2]) * min(f, 1.0), 1)]


def arena_job(start, area, trap, boss, radius=12):
    """The arena job (game axes in): one stage whose objectives are the checkpoint at AREA reached and the boss beaten
    (the format's `defeat`: the trigger whose boss trap it is); entering the area (a circle there) fires a boss trap of
    BOSS at TRAP. A convoy job of one: `go` alone and offline is the countdown in this game, and goto is allowed."""
    return dict(format=1, name='Smoke arena', text=f'The kit smoke: a {boss} trap through the arena load.', modes=['coop'],
                team=dict(min=1, max=8), start=dict(at=presence(start), radius=10, countdown=True),
                checkpoints=[dict(id='c1', at=presence(area), radius=radius, name='Arena')],
                areas=[dict(id='a1', circle=dict(at=presence(area), radius=radius))],
                stages=[dict(id='s1', objectives=[dict(reach=['c1']), dict(defeat='t1')])],
                triggers=[dict(id='t1', when=dict(enter='a1'), do=[dict(message=f'The {boss} is coming.'),
                                                                     dict(boss_trap=dict(boss=boss, at=presence(trap)))])])


ARENA_STEP = re.compile(r'^ARENATRAP (titan|whale) (load|poll|spawn|end|dropfar|dropkept|unload): (ok|waiting|refused)(?: \((.*)\))?$', re.M)
ARENA_NEWS = re.compile(r'^ARENATRAP (loaded|load refused|fighting|fight refused|another world|released)(?: \(fight (\d+)\))?(?:: (.*))?$', re.M)
RELEASE = ('end', 'dropfar', 'dropkept', 'unload')
ACTOR = 0x1fffff   # the mod's NoActor mask: an actor id's own bits


def arena_steps(text):
    """The driver's step lines (mod.cpp tickArenaTrap: `ARENATRAP BOSS STEP: ok|waiting|refused[ (why)]`), in order."""
    return [dict(boss=m.group(1), step=m.group(2), result=m.group(3), why=m.group(4) or '') for m in ARENA_STEP.finditer(text or '')]


def arena_news(text):
    """The driver's news lines (`ARENATRAP loaded`, `fighting (fight N)`, `another world (fight N): why`, `released`..)."""
    return [dict(kind=m.group(1), fight=int(m.group(2)) if m.group(2) else 0, why=m.group(3) or '') for m in ARENA_NEWS.finditer(text or '')]


def release_order(text, boss):
    """The release steps that went through (ok), in order: a refused step is tried again and never skipped."""
    return [r['step'] for r in arena_steps(text) if r['boss'] == boss and r['step'] in RELEASE and r['result'] == 'ok']


def release_ok(text, boss, end=True):
    """The whole release in the driver's order: end (only for a fight it made in this world), dropfar, dropkept, unload."""
    return release_order(text, boss) == list(RELEASE if end else RELEASE[1:])


def first_index(text, pattern):
    m = re.search(pattern, text or '', re.M)
    return m.start() if m else None


def steps_between(text, start, stop):
    """The driver's step lines from the first line matching START up to the first line matching STOP after it (all of
    the rest when STOP never came); None when START never came. The Game Over check: no step while it is up."""
    a = first_index(text, start)
    if a is None: return None
    b = first_index(text[a:], stop)
    return arena_steps(text[a:] if b is None else text[a:a + b])


def far_started(text):
    """`SPAWN far catcher fight started: actor id 0xID, N active record(s), ..., catcher at X,Y,Z, M m from the point`:
    dict(actor, active, at, metres) of the last one (at and metres None when the actor was not readable yet), or None."""
    rows = re.findall(r'^SPAWN far catcher fight started: [^\n]*', text or '', re.M)
    if not rows: return None
    line = rows[-1]
    actor = re.search(r'actor id (0x[0-9a-f]+)', line); active = re.search(r', (\d+) active record', line)
    at = re.search(r'catcher at (-?[\d.]+),(-?[\d.]+),(-?[\d.]+), (\d+) m from the point', line)
    return dict(actor=int(actor.group(1), 16) if actor else None, active=int(active.group(1)) if active else None,
                at=[float(at.group(i)) for i in (1, 2, 3)] if at else None, metres=int(at.group(4)) if at else None, line=line[:300])


def bossstate_data(text):
    """The last `BOSSSTATE {json}` readout (mod.cpp runBossState), or None."""
    for line in reversed(re.findall(r'^BOSSSTATE \{[^\n]*', text or '', re.M)):
        try: return json.loads(line[len('BOSSSTATE '):])
        except ValueError: return None
    return None


def boss_life(data, actor=None):
    """[current, full, percent] of the boss in a readout: the actor ACTOR, else the only actor; None when not read."""
    actors = (data or {}).get('actors') or []
    mine = [a for a in actors if actor is not None and a.get('id') is not None and a['id'] & ACTOR == actor & ACTOR]
    a = mine[0] if mine else actors[0] if len(actors) == 1 else None
    life = (a or {}).get('life')
    if not isinstance(life, dict) or not life.get('full'): return None
    return [life.get('current'), life['full'], round(life['current'] / life['full'] * 100, 3) if life.get('current') is not None else None]


def hit_receipt(text, actor=None):
    """One `bosshit N`'s lines: `BOSSHIT actor 0xID 0xADDR life A -> B ...` (the writer ran), `BOSSHIT refused: WHY` (the
    floor: `life at floor`) or the gate's `BOSSSTATE refused: WHY`; the life read after it. landed: the life fell."""
    m = re.search(r'^BOSSHIT actor (0x[0-9a-f]+) (0x[0-9a-f]+) life (\S+) -> (\S+)', text or '', re.M)
    refused = re.findall(r'^(?:BOSSHIT (?:refused|unverified)|BOSSSTATE (?:refused|unavailable)): ([^\n]*)', text or '', re.M)
    def number(v):
        try: return float(v)
        except ValueError: return None
    before, after = (number(m.group(3)), number(m.group(4))) if m else (None, None)
    hit_actor = int(m.group(1), 16) if m else actor
    return dict(actor=hit_actor, mod_life=[before, after], refused=refused[-1] if refused else None, answered=bool(m or refused),
                landed=before is not None and after is not None and after < before, at_floor=any('life at floor' in r for r in refused),
                life=boss_life(bossstate_data(text), hit_actor))


def kept(text):
    """The last `SPAWN catcherkept: N kept[, a far fight's territory ...]`: dict(kept, borrowed) or None."""
    rows = re.findall(r'^SPAWN catcherkept: (\d+) kept([^\n]*)', text or '', re.M)
    return dict(kept=int(rows[-1][0]), borrowed='far fight' in rows[-1][1]) if rows else None


def arena_status(status):
    """The arena's fields of one mod_status: the driver (arena_trap) and the job's (arena_fight, arena_preload)."""
    if not isinstance(status, dict) or 'error' in status: return dict(error=(status or {}).get('error', 'no status'))
    trap, job = status.get('arena_trap') or {}, status.get('job') or {}
    return dict(phase=trap.get('phase'), boss=trap.get('boss'), mine=trap.get('mine'), serial=trap.get('serial'), releasing=trap.get('releasing'),
                why=trap.get('why'), loads=trap.get('loads'), spawns=trap.get('spawns'), releases=trap.get('releases'), worlds=trap.get('worlds'),
                job_state=job.get('state'), stage=job.get('stage'), arena_fight=job.get('arena_fight'), arena_preload=job.get('arena_preload'),
                fired=job.get('fired'), refused=job.get('refused'))


def arena_lines(text, n=80):
    """The last N ARENATRAP/ARENALOAD/SPAWN/JOB/BOSS lines (kept in the report when an arena step failed)."""
    return [l[:400] for l in re.findall(r'^(?:ARENATRAP|ARENALOAD|SPAWN|JOB|BOSS)[^\n]*', text or '', re.M)[-n:]]


# -- the spawn part (the spawn registry's job action, format 2: mod feature spawnreg, spawnkinds.h, jobaction.h) -----------
# The kinds this build runs (spawnkinds.h, its refused rows left out), the behaviours each takes and whether it is a
# boss (the boss tier; a boss kind needs job_arena_bosses). Live-proven through the test line (2026-11-24): titan, whale,
# octopus, quad, soldier, soldier_ww2, soldier_vn.
SPAWN_KINDS = {'titan': (('hold', 'roam', 'toward'), True), 'whale': (('hold', 'roam', 'toward'), True), 'octopus': (('hold', 'roam'), True),
               'quad': (('hold', 'roam'), True), 'gazer': (('roam',), False), 'jellyfish': (('roam',), False), 'btarea': (('roam',), False),
               'mule': (('hold', 'roam'), False), 'demens': (('hold', 'roam'), False), 'mule_friendly': (('hold', 'roam'), False),
               'soldier': (('hold', 'roam'), False), 'soldier_ww2': (('hold', 'roam'), False), 'soldier_vn': (('hold', 'roam'), False),
               'soldier_afg': (('hold', 'roam'), False), 'higgs': (('roam',), True), 'gun_ww1': (('roam',), False), 'gun_demens': (('roam',), False), 'gun_rubber': (('roam',), False), 'ghost': (('hold', 'roam'), True),
               'launcher': (('roam',), False), 'plane_ww1': (('roam',), False), 'plane_ww2': (('roam',), False), 'plane_vn': (('roam',), False)}
DEFAULT_SPAWN_STAGES = 'soldier 3;titan 2 hold,quad 1;soldier_ww2 2'
SPAWN_ENDS = ('finish', 'abandon')
SPAWN_LIVE = ('queued', 'placing', 'alive', 'releasing')   # spawnreg.cpp live(): a group the registry still holds
SPAWN_COUNT_MAX = 64
FORMAT1_MESSAGE = 'Format 1 still runs.'
ABANDON_WHY = 'stopped by the player'   # mod.cpp `puppet.job abandon`: Glue::abandon's reason, in each trap's cleanup line
SPAWN_POST = re.compile(r'^puppet\.cargo spawn (\w+) (\d+) (\S+) (\S+) (\S+) (hold|roam|toward) spread (\d+) tag (\d+)$')
SPAWN_ROW = re.compile(r'^SPAWNREG (\d+) (\w+) x(\d+) (queued|placing|alive|releasing|gone|refused)(?: (\d+)/(\d+) alive)? at (\S+) (\S+) (\S+) '
                       r'\((hold|roam|toward), spread ([^)]+)\) owner ([^:\s]+(?::\d+)?)(?:: (.*))?$', re.M)
SPAWN_LOAD = re.compile(r'^SPAWNREG (\w+): load (none|loading|ready)( \(the old world\'s\))? pool (\d+), (\d+) wanted$', re.M)
SPAWN_RELEASE = re.compile(r'^SPAWNREG (\d+) group\(s\) of tag (\d+) to release$', re.M)


def spawn_stages(text):
    """JOBS_SPAWN_STAGES: stages split by `;`, each a few groups split by `,`, a group `KIND N [hold|roam|toward]`
    (roam by default) -> [[dict(kind, count, behaviour)], ...]. ValueError for a kind this build does not run, a
    behaviour the kind does not take (spawnkinds.h), a count outside 1..64, 1..8 stages of 1..4 groups."""
    stages = []
    for part in (p.strip() for p in str(text).split(';')):
        groups = []
        for g in (g.strip() for g in part.split(',')):
            w = g.split()
            if not 2 <= len(w) <= 3 or w[0] not in SPAWN_KINDS or not w[1].isdigit():
                raise ValueError(f'JOBS_SPAWN_STAGES: "{g}" is not KIND N [behaviour] with KIND one of {", ".join(SPAWN_KINDS)}')
            behaviour = w[2] if len(w) == 3 else 'roam'
            if behaviour not in SPAWN_KINDS[w[0]][0]:
                raise ValueError(f'JOBS_SPAWN_STAGES: {w[0]} cannot {behaviour} (it takes {", ".join(SPAWN_KINDS[w[0]][0])})')
            if not 1 <= int(w[1]) <= SPAWN_COUNT_MAX:
                raise ValueError(f'JOBS_SPAWN_STAGES: {g}: a count 1..{SPAWN_COUNT_MAX}')
            groups.append(dict(kind=w[0], count=int(w[1]), behaviour=behaviour))
        if not 1 <= len(groups) <= 4:
            raise ValueError('JOBS_SPAWN_STAGES: 1 to 4 groups a stage')
        stages.append(groups)
    if not 1 <= len(stages) <= 8:
        raise ValueError('JOBS_SPAWN_STAGES: 1 to 8 stages')
    return stages


def spawn_boss(stages):
    return any(SPAWN_KINDS[g['kind']][1] for groups in stages for g in groups)


def spawn_places(start, n, step, side):
    """The checkpoints (one a stage, STEP m apart east of START) and each stage's spawn place (SIDE m north of its
    checkpoint), game axes: the porter at the previous checkpoint is sqrt(STEP^2 + SIDE^2) from the stage's groups."""
    cps = [along(start, [1.0, 0.0], step * (i + 1)) for i in range(n)]
    return cps, [[c[0], c[1] + side, c[2]] for c in cps]


def spawn_job(start, cps, places, stages, fmt=2, radius=15):
    """The spawn job (game axes in): a convoy job of one, stage i reaching checkpoint i; at each stage's start its
    groups are spawned at its place (the format's `spawn` action, format 2). FMT 1 is the format gate's mutant: the
    mod refuses it (`a spawn action needs format 2`)."""
    return dict(format=fmt, name='Smoke spawns', text='The kit smoke: spawn traps at each stage, each cleaned up.', modes=['coop'],
                team=dict(min=1, max=8), start=dict(at=presence(start), radius=10, countdown=True),
                checkpoints=[dict(id=f'c{i + 1}', at=presence(c), radius=radius, name=f'Spawn {i + 1}') for i, c in enumerate(cps)],
                stages=[dict(id=f's{i + 1}', objectives=[dict(reach=[f'c{i + 1}'])]) for i in range(len(stages))],
                triggers=[dict(id=f't{i + 1}', when=dict(stage=f's{i + 1}', at='start'),
                               do=[dict(message=f"Stage {i + 1}: " + ', '.join(f"{g['count']} {g['kind']}" for g in groups) + '.')] +
                                  [dict(spawn=dict(kind=g['kind'], count=g['count'], at=presence(places[i]), behaviour=g['behaviour'])) for g in groups])
                          for i, groups in enumerate(stages)])


def format1_job(start, metres=25):
    """The old format's regression: a format-1 convoy job of one (no spawn action), one checkpoint METRES east of
    START and a message at the stage's start."""
    return dict(format=1, name='Smoke format 1', text='The kit smoke: a format 1 job still runs.', modes=['coop'], team=dict(min=1, max=8),
                start=dict(at=presence(start), radius=10, countdown=True),
                checkpoints=[dict(id='c1', at=presence(along(start, [1.0, 0.0], metres)), radius=10, name='Old')],
                stages=[dict(id='s1', objectives=[dict(reach=['c1'])])],
                triggers=[dict(id='t1', when=dict(stage='s1', at='start'), do=[dict(message=FORMAT1_MESSAGE)])])


def spawn_posts(text):
    """The spawn lines the runner posted (`JOB posted puppet.cargo spawn KIND N X Y Z BEHAVIOUR spread S tag K`), in order."""
    out = []
    for line in posted(text or ''):
        m = SPAWN_POST.match(line)
        if m: out.append(dict(kind=m.group(1), count=int(m.group(2)), at=[float(m.group(i)) for i in (3, 4, 5)], behaviour=m.group(6),
                              spread=int(m.group(7)), tag=int(m.group(8))))
    return out


def despawn_posts(text):
    """The tags of the cleanups posted (`JOB posted puppet.cargo despawn tag K`), in order."""
    return [int(m.group(1)) for line in posted(text or '') for m in [re.match(r'^puppet\.cargo despawn tag (\d+)$', line)] if m]


def released_tags(text):
    """`SPAWNREG N group(s) of tag K to release` (the registry's answer to `despawn tag K`): {K: N}, the last of each."""
    return {int(m.group(2)): int(m.group(1)) for m in SPAWN_RELEASE.finditer(text or '')}


def spawned_groups(text):
    """The groups of `spawned` (spawnreg.cpp census: `SPAWNREG KEY KIND xN STATE[ A/M alive] at X Y Z (BEHAVIOUR, spread S)
    owner OWNER[: why]`): {key: dict}, the last row of each key; tag is K for the owner `tag:K` (a job trap's)."""
    out = {}
    for m in SPAWN_ROW.finditer(text or ''):
        owner = m.group(12); tag = re.fullmatch(r'tag:(\d+)', owner)
        out[int(m.group(1))] = dict(key=int(m.group(1)), kind=m.group(2), count=int(m.group(3)), state=m.group(4),
                                    alive=int(m.group(5)) if m.group(5) else 0, members=int(m.group(6)) if m.group(6) else 0,
                                    at=[float(m.group(i)) for i in (7, 8, 9)], behaviour=m.group(10), spread=m.group(11),
                                    owner=owner, tag=int(tag.group(1)) if tag else None, why=m.group(13) or '')
    return out


def spawned_loads(text):
    """The streamed units `spawned` lists (`SPAWNREG KIND: load STATE[ (the old world's)] pool N, W wanted`): the last row of each kind."""
    return list({m.group(1): dict(kind=m.group(1), state=m.group(2), stale=bool(m.group(3)), pool=int(m.group(4)), wanted=int(m.group(5)))
                 for m in SPAWN_LOAD.finditer(text or '')}.values())


def of_tags(groups, tags):
    """The groups of a stage's traps (by their tags), in the tags' order (None where the registry has no group of a tag)."""
    by = {g['tag']: g for g in sorted(groups.values(), key=lambda g: g['key']) if g['tag'] is not None}
    return [by.get(t) for t in tags]


def settled(rows):
    """Every group of a stage placed, refused or gone (the registry's queue and load are done with them)."""
    return bool(rows) and all(r and r['state'] not in ('queued', 'placing') for r in rows)


def matches(posts, groups):
    """The spawn lines posted are the stage's groups (kind, count, behaviour), in any order."""
    key = lambda x: (x['kind'], x['count'], x['behaviour'])
    return sorted(map(key, posts)) == sorted(map(key, groups))


def spawnreg_lines(text, n=80):
    """The last N SPAWNREG/JOB/HUMANLOAD/BOSSAPI/GODMODE/SPAWN lines (kept in the report when a spawn step failed)."""
    return [l[:400] for l in re.findall(r'^(?:SPAWNREG|JOB|HUMANLOAD|BOSSAPI|GODMODE|SPAWN)[^\n]*', text or '', re.M)[-n:]]


# The Game Over menu, as the bosses smoke drives it: the mod's `UI state:` line decides the next pad script.
RESUME = 'point 0.51 0.866 1500 LMB'   # a loading screen at 100 % waits on '<mouse> Resume Game'
SKIP = 'point 0.855 0.845 1500 LMB'    # a cutscene's '<mouse> Skip' prompt, bottom right
SKIP_HELD = 'point 0.855 0.845 3000 LMB'   # a click, then a held press, in turn (a first press may only show it)
PAUSE_SKIP = ['tap RIGHT', 'wait 600', 'tap ENTER', 'wait 1500']   # the cutscene's Pause dialog (Continue, Skip)


def game_over(state):
    return bool(state) and ('ui_game_over_menu_view' in state or bool(re.search(r' flags=\S*\bGameOver\b', state)))


def in_world(state):
    """Open-world play again: the controllable `gameplay` state, no Game Over, cutscene, room or boss battle."""
    return bool(state) and state.startswith('UI state: gameplay') and not any(w in state for w in ('Cutscene', 'GameOver', 'PrivateRoom', 'BossBattle'))


def gameover_action(state, downs=0, skips=0):
    """What the Game Over branch does at this UI state: 'done' (in the world), a pad script, or None (wait). The menu
    (`Load Latest Save Data / Load / Return to Title Screen`): DOWNS (JOBS_ARENA_GAMEOVER_DOWNS, 0: the first option)
    then ENTER. On the way back, as the bosses smoke: a confirm, a loading screen's Resume, a cutscene's Skip (SKIPS
    taken so far: a click, then a held press, in turn) and the cutscene's Pause dialog first (its state is also
    a Cutscene; clicking Skip's corner there did nothing for minutes): RIGHT to its Skip, ENTER."""
    if in_world(state): return 'done'
    if 'ui_demo_pause_menu_view' in state: return list(PAUSE_SKIP)
    if game_over(state): return ['tap DOWN', 'wait 700'] * downs + ['tap ENTER', 'wait 3000']
    if 'ui_common_dialogue' in state or 'CommonDialogue' in state or 'page=6' in state: return ['tap ENTER', 'wait 2000']
    if state.startswith('UI state: loading') and 'not ticking' not in state or 'ui_loading_screen_menu_view' in state: return [RESUME, 'wait 1000']
    if 'Cutscene' in state or state.startswith('UI state: cutscene'): return [SKIP if skips % 2 == 0 else SKIP_HELD, 'wait 1500']
    return None


def settled_since(reads, seconds):
    """READS: (time, UI state) in order. True once the last reads were open-world play (in_world) for SECONDS without a
    break: the mod's driver waits for the world after a Game Over to settle (5 s) before its release."""
    since = None
    for at, state in reads:
        if in_world(state): since = at if since is None else since
        else: since = None
    return since is not None and reads[-1][0] - since >= seconds


def plan():
    s = settings()
    steps = []
    if 'race' in s['parts']:
        steps += [f"goto {s['open_at']} (open ground)", 'pad W, muleat 1, pad W, muleat 1 (the second leg: which way W takes him; blocked: turn the camera, again)', 'write jobs/smoke.dsjob.json (Ridge 20 m, Pass 40 m, End 60 m, rain at 30 m)',
                  f"puppet.job load smoke {'race' if s['move'] == 'walk' else 'coop'}", 'puppet.job go (countdown here)', 'picture: the caption',
                  f"pad W {s['walk_ms']} ms" if s['move'] == 'walk' else 'goto Ridge, area, Pass, End',
                  'JOB lines: reached, posted rain 60, WEATHER test: rain, JOB result finished']
    if 'traps' in s['parts']:
        steps += [f"goto {s['bt']}", 'voidout 0; spawners_read; blood', 'write jobs/traps.dsjob.json', 'puppet.job load traps coop; go',
                  f"catcherat {game_line(s['catcher'])} 8 posted; SPAWN catcher fight started; a fight record active",
                  f"after {s['fight_s']} s: catcherat_end 101 posted; fight over; {s['clear_s']} s: no cleared sphere added",
                  f"goto {s['camp']}", f"mulereinforce 2 {game_line(s['mules_at'])} posted; MULEs made",
                  f"after {s['mules_s']} s: mulerelease 0 posted; ids out of the list; JOB result finished"]
    if any(p in s['parts'] for p in SERVER_PARTS):
        steps = [f"before the launch: openstrand-server.exe on 127.0.0.1:{s['port']}, a job token (publish) for porter0, online_server and job_token in mod.json"] + steps
    if 'server' in s['parts']:
        steps += ['JOBS server policy read', f"goto {s['open_at']} (open ground)", 'pad W twice (the second leg: which way; blocked: turn, again); write jobs/srv.dsjob.json (the race job)', 'puppet.job publish srv: JOB published ID',
                  'puppet.job fetch ID race; go; after held -> running: W in legs, where after each', 'JOB report: run start; JOB verdict (place 1); the caption', 'puppet.job board: JOB board 1; GET job-board lists the run']
    if 'board' in s['parts']:
        steps += ['a community job: the server part\'s, else jobs/brd.dsjob.json published', 'puppet.job page open: JOBBOARD open, JOB server list (picture)',
                  'page key enter, enter: JOB fetched ID (the newest row loaded)', 'page key down, down, enter: JOB board',
                  'page key back, right, enter, enter: JOB story boss-octopus loaded; back, back; unload']
    if 'spawn' in s['parts']:
        steps += spawn_plan(s)
    if 'arena' in s['parts']:
        steps += arena_plan(s)
    if 'story' in s['parts']:
        o = story_order(s['story'])
        steps += [f"puppet.job story {s['story']} coop: JOB story, ready", 'puppet.job go'] + (
            [f'JOB posted puppet.cargo order {o}; JOB story order under way', f'puppet.cargo order {o + 1000000000} (success forced): JOB story order completed; JOB result finished']
            if o is not None else ['JOB posted puppet.cargo privateroom 1; replaycode CODE if the room comes; the fight (soft)', 'puppet.job abandon (the last part)'])
    return dict(feature='jobs', copies=1, slot=0, baseline=BASELINE, config=config(s), settings=s, steps=steps, writes_game=True,
                live_verified=False, soft_steps=True, pictures='<runtag>-NN-name.png per step',
                pass_requires=['in_world', 'mod_has_jobs', 'alive', 'no_fault_records', 'verify_s0', 'verify_s1'])


def config(s):
    """s0's mod.json keys: the jobs' own, and job_arena_bosses for the arena part and for the spawn part when one of its
    kinds is a boss (gates.cpp: a boss kind's spawn needs it; off outside test mode)."""
    return dict(CONFIG, **(ARENA_CONFIG if 'arena' in s['parts'] or ('spawn' in s['parts'] and spawn_boss(s['spawn_stages'])) else {}))


def spawn_plan(s):
    stages, n = s['spawn_stages'], len(s['spawn_stages'])
    cps, places = spawn_places(s['spawn_start'], n, s['spawn_step'], s['spawn_side'])
    via = 'puppet.job publish NAME (JOB published ID; once more after a minute when the server says one publish a minute), GET job?id=ID, puppet.job fetch ID coop'
    steps = [f"spawn-start: goto {game_line(s['spawn_start'])} (open ground); puppet.cargo godmode on: GODMODE on",
             'spawn-place1..N: goto each stage\'s spawn place (its ground height): ' + '; '.join(game_line(p) for p in places)]
    if s['spawn_format1']:
        steps += [f"spawn-format1: write jobs/spawnold.dsjob.json (format 1, no spawn: one checkpoint 25 m east, a message); {via}; the server's job "
                  f"format 1, no traps; go, goto the checkpoint: '{FORMAT1_MESSAGE}', JOB result finished, no spawn line posted"]
    steps += ['spawn-format-gate: jobs/spawnbad.dsjob.json (the spawn job saying format 1): puppet.job load spawnbad coop: JOB not loaded: ... a spawn action needs format 2',
              f"spawn-load: write jobs/spawn.dsjob.json (format 2, a convoy job of one, {n} stage(s): reach the checkpoint "
              f"{s['spawn_step']:g} m apart east; at each stage's start its spawn actions); {via}: the server's job format 2, traps [spawn], tier "
              f"{'boss' if spawn_boss(stages) else 'enemies'}; ready",
              'spawn-go: at the start, puppet.job go: held -> running']
    for i, groups in enumerate(stages):
        last = i == n - 1
        what = '; '.join(f"JOB posted puppet.cargo spawn {g['kind']} {g['count']} {game_line(places[i])} {g['behaviour']} spread S tag K" for g in groups)
        steps += [f"spawn-stage{i + 1}-alive: {what} (a tag each); puppet.cargo spawned "
                  f"until each group is placed (up to {s['spawn_wait_s']} s): SPAWNREG KEY KIND xN alive N/N, owner tag:K; no despawn yet"]
        if not last or s['spawn_end'] == 'finish':
            end = f"JOB Stage {i + 2}/{n}." if not last else 'JOB result finished'
            steps += [f"spawn-stage{i + 1}-despawn: goto checkpoint c{i + 1} {game_line(cps[i])}: {end}; then JOB posted puppet.cargo despawn tag K "
                      f"for each of its tags, SPAWNREG 1 group(s) of tag K to release; spawned: each gone (up to {s['spawn_gone_s']} s)"]
        else:
            steps += [f"spawn-stage{i + 1}-despawn: puppet.job abandon (the groups alive): JOB result abandoned; JOB action cleanup of spawn "
                      f"({ABANDON_WHY}) -> puppet.cargo despawn tag K for each of its tags, SPAWNREG 1 group(s) of tag K to release; spawned: each gone"]
    steps += ['spawn-empty: puppet.cargo spawned: no group queued, placing, alive or releasing; no unit load left; no GODMODE blood 0',
              'puppet.job unload; puppet.cargo despawn all; godmode off; on any failed spawn step the last 80 SPAWNREG/JOB/HUMANLOAD/BOSSAPI/GODMODE/SPAWN lines in spawn.lines']
    return steps


def arena_plan(s):
    b, end = s['arena_boss'], s['arena_end']
    area, trap = game_line(s['arena_area']), game_line(s['arena_at'])
    steps = [f"arena-preload: goto {area} and {trap} (the ground's height there; the trap's height from it), then the start {game_line(s['arena_start'])}",
             f"write jobs/arena.dsjob.json: one stage (reach the checkpoint at {area}, defeat t1); t1 on entering the area "
             f"(radius {s['arena_radius']}): boss_trap {b} at {trap}",
             f"puppet.job load arena coop: ARENATRAP {b} load: ok, ARENATRAP {b} poll: ok, ARENATRAP loaded; mod_status arena_trap.phase "
             f"ready, job.arena_preload {b}, job.arena_fight 0, nothing fired (all before the trap fires; up to {s['arena_load_s']} s)",
             'arena-go: the porter at the start; puppet.job go: held -> running',
             f"arena-fight: puppet.ride goto {area}: the trap fires (-> the arena driver), ARENATRAP {b} spawn: ok, ARENATRAP fighting, "
             f"SPAWN far catcher fight started near {trap}; mod_status arena_trap.phase fighting, job.arena_fight > 0; bossstate; pictures at 3 s and 10 s"]
    if s['arena_away_m']:
        steps += [f"after the spawn: goto {s['arena_away_m']:g} m farther from the boss (the fight must go on)"]
    if end == 'lose' and s['arena_near_m']:
        steps += [f"after the spawn: goto {s['arena_near_m']:g} m from the boss (the trap's place while the boss is not read), on the area's side, so it engages"]
    if end == 'beat':
        steps += [f"arena-beat: bosshit {s['arena_hit']} at once after the spawn, again until the floor (0.05 %; beaten at <= 0.5 %): "
                  f"JOB {b.capitalize()} beaten., JOB result finished, the life readings; a Game Over first is a finding and goes to the Game Over branch"]
    elif end == 'abandon':
        steps += [f"arena-abandon: after {s['arena_abandon_s']} s of the fight puppet.job abandon: JOB result abandoned, JOB cleanup of boss_trap"]
    if end in ('beat', 'abandon'):
        steps += [f"arena-cleanup: ARENATRAP {b} end, dropfar, dropkept, unload: ok in that order, ARENATRAP released; catcherkept: 0 kept "
                  'and nothing borrowed; arena_trap.phase idle']
    steps += [f"arena-lost: no hits; up to {s['arena_lose_s']} s: JOB result failed (the {b} won)",
              f"arena-gameover: the Game Over menu ({s['arena_gameover_downs']} down(s), ENTER; confirm, Resume, Skip, the Pause dialog's Skip on the way) until the world",
              f"arena-gameover-cleanup: the world settled ({s['arena_settle_s']} s of open-world play) and ARENATRAP released; "
              f"no ARENATRAP step between JOB result failed and ARENATRAP another world; then {b} dropfar, dropkept, "
              'unload: ok in that order, no end, ARENATRAP released; catcherkept: 0 kept'] if end == 'lose' else [
        'Game Over before beaten: arena-lost, arena-gameover, arena-gameover-cleanup as JOBS_ARENA_LOSE=1'] if end == 'beat' else []
    steps += ['puppet.job unload; on any failed arena step the last 80 ARENATRAP/ARENALOAD/SPAWN/JOB/BOSS lines in arena.lines']
    return steps


# -- the live run -------------------------------------------------------------------------------------------------------
def live(tag):
    import kitenv
    N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS)
    LAB = kitenv.LAB; EV = Path(N + '-live')
    PY = list(kitenv.WINPY)
    s = settings()
    report = {'tag': tag, 'settings': s, 'steps': [], 'soft_failed': [], 'world_changes': {}}
    t0 = time.time(); ok = True; count = [0]
    MODDIR = LAB / 's0/redirect-data/mod'
    win = lambda p: smokelib.win(TOOLS / p)
    ds = smokelib.ds_runner(tag, slot=0)
    until = smokelib.until_every(1.0)
    def check(name, value):
        nonlocal ok
        report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # real saves: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
    log = smokelib.own_log(EV, lambda: tag)
    pid = created = None
    def windows(script, *args, timeout=90):
        try:
            r = subprocess.run(PY + [win(script), str(pid), *map(str, args)], capture_output=True, text=True, timeout=timeout)
            return r.stdout if r.returncode == 0 else dict(error=(r.stderr or r.stdout)[-300:])
        except subprocess.TimeoutExpired:
            return dict(error=f'timed out after {timeout} s')
    def blood():
        out = windows('bossprobe_read.py', 'actors', '30')
        try: r = out if isinstance(out, dict) else json.loads(out)
        except ValueError: return dict(error='not JSON')
        return dict(blood=r.get('porter_blood'), porter_at=r.get('porter_at')) if 'error' not in r else r
    def spawners(): return read_spawners(PY, win('spawners_read.py'), pid)
    def command(file, *words, wait=4.0, until_text=None):
        mark = len(log()); ds('cmd', file, *map(str, words))
        if until_text: until(lambda: until_text in log()[mark:], wait, 0.5)
        else: time.sleep(wait)
        return log()[mark:]
    def step(name, **record):
        count[0] += 1; record['step'] = name
        record['picture'] = ds('shot', f'{count[0]:02d}-{name}')[-120:]
        failed = [k for k, v in record.items() if k.startswith('ok_') and not v]
        record['ok'] = not failed
        report['steps'].append(record)
        report['soft_failed'] += [f'{name}.{k}' for k in failed]
        return record
    def where():
        mark = len(log()); ds('cmd', 'puppet.cargo', 'muleat', '1')
        m = until(lambda: POS.search(log()[mark:]), 10, 0.3)
        return [float(v) for v in m.groups()] if m else None
    def walk(ms):
        """W for MS ms; returns when the mod says the pad script finished (ds.py pad only writes the script)."""
        mark = len(log()); ds('pad', f'key W {ms}', 'wait 800')
        return bool(until(lambda: 'PAD script finished' in log()[mark:], ms / 1000 + 15, 0.5))
    def turn():
        mark = len(log()); ds('pad', 'mouse 1500 0 600', 'wait 500')
        until(lambda: 'PAD script finished' in log()[mark:], 15, 0.5)
    def probe(here):
        """Which way W takes him: a first leg (he turns to the camera's forward and gets going), then a second whose
        line is the way (one short leg from standing gave a heading the walk did not follow). When the second leg
        hardly moves him (2.6 m, then a wall), the camera is turned (mouse, as move2 does) and he tries again, at
        most JOBS_TURNS times. Returns the direction (None: blocked every way), where he stopped, and the legs."""
        legs = []; end = here
        for attempt in range(s['turns'] + 1):
            walk(s['probe_ms']); mid = where(); walk(s['probe_ms']); end = where() or mid or end
            direction = heading(mid, end) if mid and end else None
            legs.append(dict(start=here, mid=mid, end=end, direction=direction))
            if direction: return direction, end, legs
            here = end; turn()
        return None, end, legs
    def walk_line(start, direction, total_ms):
        """After Go: W in legs of JOBS_LEG_MS along DIRECTION, where he is after each; stops when a leg moved him less than
        1 m (stuck), or when rays (obstacle_walk.py) show a rock or wall in the way, or its stuck check fires: `stuck` then
        holds the evidence (why, the positions, the probe states). The legs (place, metres along the line, metres off it)."""
        legs = []; last = start; walked = 0; yaw = math.degrees(math.atan2(direction[0], direction[1]))
        def send(text): ds('cmd', 'puppet.cargo', 'ray', text)
        walker = obstacle_walk.Walker(lambda: (lambda p: p and (p[0], p[1], p[2], None))(where()),
                                      lambda batch: obstacle_walk.ask_rays(batch, send, log, time.sleep, time.monotonic),
                                      None, walk, lambda ms: ds('pad', f'key S {ms}', 'wait 300'), time.monotonic, time.sleep)
        while walked < total_ms:
            ms = min(s['leg_ms'], total_ms - walked)
            r = walker.line(yaw, ms, leg_ms=ms); walked += ms
            now = list(r['legs'][-1]) if r['legs'] else (list(last) if r['result'] == 'blocked' else None)
            if not now: break
            dx, dy = now[0] - start[0], now[1] - start[1]
            legs.append(dict(at=now, along=round(dx * direction[0] + dy * direction[1], 1), off=round(abs(-dx * direction[1] + dy * direction[0]), 1),
                             moved=round(math.dist(now[:2], last[:2]), 1)))
            if r['result'] != 'done':
                legs[-1]['stuck'] = dict(why=r['result'], probing=r['probes'], positions=r['evidence']['positions'], probes=r['evidence']['probes'][-2:]); break
            if math.dist(now[:2], last[:2]) < 1: break
            last = now
        return legs
    def at_start(start, name):
        """Before `go`: the porter within 4 m of START (where() again); else put him there with a goto. Recorded."""
        now = where(); off = round(math.dist(now[:2], start[:2]), 1) if now else None
        moved = False
        if off is None or off > 4:
            mark = len(log()); ds('cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in start))
            moved = bool(until(lambda: 'RIDE goto done' in log()[mark:], 60)); time.sleep(5); now = where()
            off = round(math.dist(now[:2], start[:2]), 1) if now else None
        step(f'{name}-at-start', start=start, at=now, metres_off=off, put_back=moved, ok_at_start=off is not None and off <= 6)
    def goto(name, at, settle=None):
        mark = len(log()); ds('cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in at))
        done = bool(until(lambda: 'RIDE goto done' in log()[mark:], 60))
        time.sleep(s['settle_s'] if settle is None else settle)
        landed = where(); near = bool(landed) and math.dist(landed[:2], at[:2]) < 30
        dz = round(landed[2] - at[2], 1) if landed and len(at) > 2 else None   # sr/jsp1: the porter landed 165 m below the asked height and 'near' still passed
        step(f'goto-{name}', asked=at, landed=landed, height_off=dz, ok_goto_done=done, ok_landed_near=near, ok_landed_height=dz is None or dz >= -40)   # a drop from an asked height above the ground is fine; 165 m below (jsp1) is not
        near = near and (dz is None or dz >= -40)
        return landed if near else None
    def write_job(name, doc):
        folder = MODDIR / 'jobs'; folder.mkdir(exist_ok=True)
        tmp = folder / f'{name}.tmp'; tmp.write_text(json.dumps(doc)); tmp.replace(folder / f'{name}.dsjob.json')
    def state(label):
        text = command('puppet.cargo', 'voidout', '0', wait=3, until_text='VOIDOUT test')
        read = spawners()
        row = dict(blood_now=blood(), craters=craters(text), crater_rows=crater_rows(text),
                   cleared=(read.get('catchers') or {}).get('cleared_spheres') if 'error' not in read else read,
                   fight_active=sum(1 for r in (read.get('catchers') or {}).get('records', []) if r.get('active')) if 'error' not in read else None,
                   reinforce_ids=(read.get('reinforce') or {}).get('ids') if 'error' not in read else None)
        report.setdefault('state', {})[label] = row
        return row
    # -- the arena part's live helpers --
    def status():
        """mod_status through the mod's export (group_play_read.py status; the process identity checked): the arena's fields."""
        out = windows('group_play_read.py', 'status', f'{created:x}', timeout=60)
        if isinstance(out, dict): return arena_status(out)
        try: return arena_status(json.loads(out).get('status'))
        except ValueError: return arena_status(dict(error='not JSON'))
    def shot(name):
        count[0] += 1
        return ds('shot', f'{count[0]:02d}-{name}')[-120:]
    def ui_state():
        mark = len(log()); out = ds('cmd', 'puppet.ui', 'state')
        if 'not ticking' in out: return 'UI state: loading (mod not ticking)'
        rows = until(lambda: re.findall(r'^UI state: .*$', log()[mark:], re.M), 8, 0.5)
        return rows[-1] if rows else ''
    def pad_script(lines):
        mark = len(log()); ds('pad', *lines)
        m = until(lambda: re.search(r'PAD script (finished|FAILED|refused)[^\n]*', log()[mark:]), 60, 0.5)
        return m.group(0) if m else 'no PAD line in 60 s'
    def lost(text):
        r = result(text); return bool(r) and r['state'] == 'failed'
    def arena():
        """The arena part: a titan or whale trap of a job, preloaded, fought, beaten (or lost, or abandoned), released."""
        b = s['arena_boss']; B = b.capitalize(); A = report['arena'] = dict(boss=b, end=s['arena_end'], findings=[]); part = len(log())
        def nothing_kept(k): return bool(k) and k['kept'] == 0 and not k['borrowed']
        def cleanup(mark):
            """The release after a beaten boss or an abandon: end, dropfar, dropkept, unload (ok, in that order), released."""
            until(lambda: 'ARENATRAP released' in log()[mark:], s['arena_release_s'], 1)
            text = log()[mark:]; rel = text[first_index(text, r'^SPAWN far catcher fight started') or 0:]
            k = kept(command('puppet.cargo', 'catcherkept', wait=5, until_text='SPAWN catcherkept:')); st = status()
            step('arena-cleanup', release=release_order(rel, b), refusals=[r for r in arena_steps(rel) if r['result'] == 'refused'][-6:],
                 news=arena_news(rel), kept=k, status=st, lines=[l for l in job_lines(rel) if 'cleanup' in l or 'result' in l],
                 ok_cleanup_said=bool(re.search(r'^JOB cleanup of boss_trap \(titan or whale', rel, re.M)),
                 ok_release_order=release_ok(rel, b, end=True), ok_released=any(n['kind'] == 'released' for n in arena_news(rel)),
                 ok_nothing_kept=nothing_kept(k), ok_phase_idle=st.get('phase') == 'idle')
        def game_over_branch(mark):
            """The boss won: the run failed, the Game Over menu back to the world, then the release without `end`."""
            until(lambda: lost(log()[mark:]), s['arena_lose_s'], 2)
            text = log()[mark:]; r = result(text)
            step('arena-lost', result=r, lines=job_lines(text)[-10:], ok_failed=lost(text), ok_boss_won=bool(r) and f'the {b} won' in r['rest'])
            seen, menu, skips = [], None, 0
            for _ in range(60):
                now = ui_state(); action = gameover_action(now, s['arena_gameover_downs'], skips)
                seen.append(dict(ui=now[:160], action=action))
                if action and any(SKIP_HELD in x or SKIP in x for x in action): skips += 1
                if action == 'done' and any(game_over(x['ui']) for x in seen): break   # back in the world after the Game Over
                if game_over(now) and menu is None: menu = shot('arena-gameover-menu')
                if action and action != 'done': seen[-1]['pad'] = pad_script(action)
                else: time.sleep(3)
            back = bool(seen) and seen[-1]['action'] == 'done' and any(game_over(x['ui']) for x in seen)
            step('arena-gameover', states=seen[-24:], menu_picture=menu, downs=s['arena_gameover_downs'],
                 ok_game_over_screen=any(game_over(x['ui']) for x in seen), ok_back_in_world=back)
            # The world settled (open-world play for arena_settle_s; the driver itself waits 5 s), then its release.
            reads, began_settle = [], time.time()
            while time.time() - began_settle < s['arena_release_s'] and not settled_since(reads, s['arena_settle_s']):
                reads.append((time.time(), ui_state())); time.sleep(2)
            settled = settled_since(reads, s['arena_settle_s']) if reads else False
            until(lambda: 'ARENATRAP released' in log()[mark:], s['arena_release_s'], 2)
            text = log()[mark:]; failed_at = first_index(text, r'^JOB result failed')
            during = steps_between(text, r'^JOB result failed', r'^ARENATRAP another world')
            wc = first_index(text, r'^ARENATRAP another world'); after = text[wc:] if wc is not None else ''
            ended = [x for x in arena_steps(text[failed_at:]) if x['step'] == 'end'] if failed_at is not None else None
            k = kept(command('puppet.cargo', 'catcherkept', wait=5, until_text='SPAWN catcherkept:')); st = status()
            step('arena-gameover-cleanup', during_game_over=during, after=arena_steps(after), news=arena_news(text), kept=k, status=st,
                 world=reads[-1][1][:160] if reads else None, ok_world_settled=settled, ok_no_step_in_game_over=during == [], ok_another_world=wc is not None, ok_no_end=ended == [],
                 ok_release_order=release_ok(after, b, end=False), ok_released=any(n['kind'] == 'released' for n in arena_news(after)),
                 ok_nothing_kept=nothing_kept(k), ok_phase_idle=st.get('phase') == 'idle')
        try:
            # 1. arena-preload: the ground at the area and the trap's place, the start, the job, its arena loaded ahead.
            survey = {n: goto(f'arena-{n}', at, settle=8) for n, at in (('area', s['arena_area']), ('trap', s['arena_at']))}
            trap = list(s['arena_at'])
            if survey['trap'] and math.dist(survey['trap'][:2], trap[:2]) < 10: trap[2] = survey['trap'][2]   # the ground's height there
            here = goto('arena-start', s['arena_start'], settle=8)
            A.update(survey=survey, trap=trap, start=here)
            if not here:
                step('arena-preload', ok_at_start=False); return
            write_job('arena', arena_job(here, s['arena_area'], trap, b, s['arena_radius']))
            mark = len(log()); ds('cmd', 'puppet.job', 'load', 'arena', 'coop')
            until(lambda: re.search(r'^ARENATRAP (loaded|load refused)', log()[mark:], re.M), s['arena_load_s'], 2)
            text = log()[mark:]; st = status(); seen = [x for x in arena_steps(text) if x['boss'] == b]; news = arena_news(text)
            step('arena-preload', lines=job_lines(text)[-10:], steps=seen[-12:], news=news, status=st, at=here, trap=trap, area=s['arena_area'],
                 metres_to_trap=round(math.dist(here[:2], trap[:2]), 1),
                 ok_loaded=said(text, 'loaded'), ok_load_asked=any(x['step'] == 'load' and x['result'] == 'ok' for x in seen),
                 ok_poll_ok=first_index(text, rf'^ARENATRAP {b} poll: ok') is not None, ok_loaded_news=any(n['kind'] == 'loaded' for n in news),
                 ok_phase_ready=st.get('phase') == 'ready', ok_preload_named=st.get('arena_preload') == b,
                 ok_before_trap=first_index(text, r'^JOB action .*-> the arena driver') is None and not st.get('arena_fight') and not st.get('fired'))
            # 2. arena-go: at the start, go (the countdown alone and offline), running.
            at_start(here, 'arena')
            text = command('puppet.job', 'go', wait=12, until_text='-> running')
            step('arena-go', lines=job_lines(text), states=states(text), ok_held='held' in states(text), ok_running='running' in states(text))
            if 'running' not in states(text): return
            # 3. arena-fight: into the area: the trap fires, the driver makes the fight at its place.
            mark = len(log()); ds('cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in s['arena_area']))
            until(lambda: re.search(r'^(?:SPAWN far catcher fight started|ARENATRAP fight refused)', log()[mark:], re.M) or result(log()[mark:]), s['arena_fight_s'], 0.5)
            began = time.time(); far = far_started(log()[mark:]); actor = far['actor'] if far else None
            hits, readouts, pictures = [], [], {}
            def bossread():
                t = command('puppet.cargo', 'bossstate', wait=6, until_text='BOSSSTATE ')
                data = bossstate_data(t); porter = (data or {}).get('porter') or {}
                return dict(life=boss_life(data, actor), porter_blood=porter.get('blood'),
                            refused=(re.findall(r'^BOSSSTATE (?:refused|unavailable): ([^\n]*)', t, re.M) or [None])[-1])
            def due(wait=False):
                for sec in (3, 10):
                    if sec in pictures: continue
                    if wait: time.sleep(max(0, began + sec - time.time()))
                    if time.time() - began >= sec: pictures[sec] = shot(f'arena-fight-{sec}s'); readouts.append(dict(at_s=sec, **bossread()))
            def hit():
                t = command('puppet.cargo', 'bosshit', str(s['arena_hit']), wait=8, until_text='BOSSSTATE ')
                r = hit_receipt(t, actor); r['at_s'] = round(time.time() - began, 1); hits.append(r); return r
            if far and s['arena_end'] == 'beat': hit()   # at once: the boss reaches and kills the porter in about 45 s
            if far and s['arena_away_m'] and far['at']:   # farther from the boss (does the fight go on? recorded)
                area = s['arena_area']; d = math.dist(far['at'][:2], area[:2]) or 1.0
                away = [round(area[i] + (area[i] - far['at'][i]) / d * s['arena_away_m'], 1) for i in (0, 1)] + [area[2]]
                ds('cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in away)); A['away'] = dict(at=away, boss_was_at=far['at'])
            if far and s['arena_end'] == 'lose' and s['arena_near_m']:   # close to the boss, so it engages (passive 45 m off)
                near = near_place(far['at'] or trap, s['arena_area'], s['arena_near_m'])
                ds('cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in near)); A['near'] = dict(at=near, boss_at=far['at'], trap=trap, metres=s['arena_near_m'])
            st = status()
            if far and s['arena_end'] == 'beat':
                for _ in range(-(-100 // s['arena_hit']) + 3):
                    t = log()[mark:]; last = hits[-1] if hits else None
                    if said(t, f'{B} beaten.') or lost(t): break
                    if last and (last['at_floor'] or (last['life'] and last['life'][2] is not None and last['life'][2] <= 0.5)): break
                    if last and last['refused'] and ('no settled loaded world' in last['refused'] or sum(1 for h in hits[-3:] if h['refused']) >= 3): break
                    hit(); due()
                until(lambda: said(log()[mark:], f'{B} beaten.') or result(log()[mark:]), 20, 0.5)
            if far: due(wait=True)
            text = log()[mark:]; news = arena_news(text)
            step('arena-fight', lines=job_lines(text)[-12:], far=far, status=st, readouts=readouts, pictures=pictures, trap=trap,
                 boss_from_trap_m=round(math.dist(far['at'][:2], trap[:2]), 1) if far and far['at'] else None,
                 ok_fired=bool(re.search(rf'^JOB action .*-> the arena driver: {b} at ', text, re.M)),
                 ok_spawn_ok=any(x['boss'] == b and x['step'] == 'spawn' and x['result'] == 'ok' for x in arena_steps(text)),
                 ok_fighting=any(n['kind'] == 'fighting' for n in news), ok_far_started=bool(far),
                 ok_near_trap=bool(far) and (far['metres'] if far['metres'] is not None else 1e9) <= 30,
                 ok_phase_fighting=st.get('phase') == 'fighting', ok_arena_fight=bool(st.get('arena_fight')),
                 ok_bossstate=any(r['life'] for r in readouts) or any(h['life'] for h in hits))
            if not far: return   # no fight: the release on unload (finally) and the lines
            # 4. how it ends: beaten (arena-beat), abandoned (arena-abandon) or lost (the Game Over branch).
            if s['arena_end'] == 'beat':
                text = log()[mark:]; r = result(text); killed = lost(text)
                step('arena-beat', hits=[{k: h[k] for k in ('at_s', 'mod_life', 'life', 'landed', 'at_floor', 'refused')} for h in hits],
                     result=r, lines=job_lines(text)[-12:], ok_hits_landed=any(h['landed'] for h in hits),
                     ok_floor=any(h['at_floor'] or (h['life'] and h['life'][2] is not None and h['life'][2] <= 0.5) for h in hits),
                     ok_beaten=said(text, f'{B} beaten.'), ok_finished=bool(r) and r['state'] == 'finished', ok_not_killed=not killed)
                if killed:
                    A['findings'].append(f"the {b} killed the porter before it was beaten ({len(hits)} bosshit {s['arena_hit']}): the Game Over branch")
                    game_over_branch(mark)
                else: cleanup(mark)
            elif s['arena_end'] == 'abandon':
                time.sleep(max(0, began + s['arena_abandon_s'] - time.time()))
                text = command('puppet.job', 'abandon', wait=8, until_text='JOB result'); r = result(text)
                step('arena-abandon', lines=job_lines(text), result=r, ok_abandoned=bool(r) and r['state'] == 'abandoned',
                     ok_cleanup_said=bool(re.search(r'^JOB cleanup of boss_trap \(titan or whale', text, re.M)))
                if lost(log()[mark:]): A['findings'].append(f'the {b} killed the porter before the abandon'); game_over_branch(mark)
                else: cleanup(mark)
            else:
                game_over_branch(mark)
        except BaseException as e:
            A['error'] = repr(e)[-300:]; raise
        finally:
            command('puppet.job', 'unload', wait=3)
            if A.get('error') or any(k.startswith(('arena-', 'goto-arena-')) for k in report['soft_failed']):
                A['lines'] = arena_lines(log()[part:])
    # -- the spawn part's live helpers --
    def spawn_part():
        """The spawn part: a format-1 job still runs, the format gate, then a format-2 job whose stages spawn groups of
        the registry's kinds (`spawn` actions), each group alive, then despawned at its stage's end and at the run's
        end (finished or abandoned), nothing left."""
        stages, n = s['spawn_stages'], len(s['spawn_stages'])
        P = report['spawn'] = dict(end=s['spawn_end'], stages=[], findings=[]); part = len(log()); last_pub = [0.0]
        def spawned():
            """`puppet.cargo spawned`: the registry's groups ({key: row}) and loads, read from its answer."""
            mark = len(log()); ds('cmd', 'puppet.cargo', 'spawned')
            until(lambda: re.search(r'^SPAWNREG ', log()[mark:], re.M), 10, 0.5); time.sleep(1)
            text = log()[mark:]
            return spawned_groups(text), spawned_loads(text)
        def god(verb):
            text = command('puppet.cargo', 'godmode', verb, wait=5, until_text='GODMODE ')
            return [l[:200] for l in text.splitlines() if l.startswith('GODMODE')][-3:]
        def server_job(pub):
            """The server's copy (GET job?id=ID): its format, traps and tier."""
            got = http(f"/coop/job?id={pub['id']}") if pub else {}
            return dict(format=(got.get('job') or {}).get('format'), traps=got.get('traps'), tier=got.get('tier')) if isinstance(got, dict) and 'job' in got else dict(error=str(got)[:200])
        def load(name, doc):
            """Through the server when it runs (`publish NAME`, the server's copy read, `fetch ID coop`), else the local
            file (`load NAME coop`). The server takes one publish a minute from an account: tried once more after it."""
            write_job(name, doc); text = ''; pub = None
            if extra:
                for attempt in range(2):
                    if last_pub[0]: time.sleep(max(0.0, last_pub[0] + 62 - time.time()))
                    text += command('puppet.job', 'publish', name, wait=10, until_text='JOB published'); last_pub[0] = time.time()
                    pub = published(text)
                    if pub: break
            if pub:
                text += command('puppet.job', 'fetch', pub['id'], 'coop', wait=10, until_text='JOB state')
                return dict(via='server', published=pub, server=server_job(pub), text=text, fetched=f"JOB fetched {pub['id']}" in text)
            text += command('puppet.job', 'load', name, 'coop', wait=6, until_text='JOB state')
            return dict(via='local', published=None, server=None, text=text, fetched=False)
        def wait_settled(tags):
            """`spawned` every few seconds until each tag's group is placed, refused or gone (up to JOBS_SPAWN_WAIT_S)."""
            end, rows, loads = time.time() + s['spawn_wait_s'], [], []
            if not tags: return [], spawned()[1]   # nothing posted (a refusal: the step keeps it)
            while True:
                groups, loads = spawned(); rows = of_tags(groups, tags)
                if settled(rows) or time.time() > end: return rows, loads
                time.sleep(4)
        def wait_gone(tags):
            end, rows = time.time() + s['spawn_gone_s'], []
            if not tags: return []
            while True:
                groups, _ = spawned(); rows = of_tags(groups, tags)
                if (rows and all(r and r['state'] == 'gone' for r in rows)) or time.time() > end: return rows
                time.sleep(3)
        try:
            start = goto('spawn-start', s['spawn_start'], settle=8)
            if not start: return
            on = god('on')
            step('spawn-godmode', lines=on, ok_godmode=any(l.startswith('GODMODE on') for l in on))
            cps, places = spawn_places(start, n, s['spawn_step'], s['spawn_side'])
            for i, at in enumerate(places):   # each place's ground (the groups are made at its height)
                landed = goto(f'spawn-place{i + 1}', at, settle=6)
                if landed and math.dist(landed[:2], at[:2]) < 10: places[i] = [at[0], at[1], landed[2]]
            P.update(start=start, checkpoints=cps, places=places)
            # 1. an old format-1 job still runs (no spawn action), through the server like the others.
            if s['spawn_format1']:
                here = goto('spawn-format1-start', start, settle=6) or start
                doc = format1_job(here); got = load('spawnold', doc)
                at_start(here, 'spawn-format1')
                mark = len(log()); ds('cmd', 'puppet.job', 'go')
                running = bool(until(lambda: '-> running' in log()[mark:], 15, 0.3))
                ds('cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in along(here, [1.0, 0.0], 25)))
                until(lambda: result(log()[mark:]), 30, 1)
                text = log()[mark:]; r = result(text); srv = got['server'] or {}
                step('spawn-format1', via=got['via'], published=got['published'], server_job=got['server'], lines=job_lines(got['text'] + text)[-16:], result=r,
                     ok_server=got['via'] == 'server' and got['fetched'], ok_server_format1=srv.get('format') == 1 and not srv.get('traps'),
                     ok_loaded=said(got['text'], 'Smoke format 1 loaded'), ok_running=running, ok_message=said(text, FORMAT1_MESSAGE),
                     ok_finished=bool(r) and r['state'] == 'finished', ok_no_spawn=not spawn_posts(text))
                command('puppet.job', 'unload', wait=2)
            # 2. the format gate: a spawn action in a document that says format 1 is refused.
            write_job('spawnbad', spawn_job(start, cps, places, stages, fmt=1))
            text = command('puppet.job', 'load', 'spawnbad', 'coop', wait=6, until_text='JOB not loaded')
            step('spawn-format-gate', lines=[l for l in text.splitlines() if l.startswith('JOB')][-4:], ok_refused='a spawn action needs format 2' in text)
            # 3. the format-2 job: published, fetched, at the start, go.
            here = goto('spawn-back', start, settle=6) or start
            got = load('spawn', spawn_job(start, cps, places, stages)); srv = got['server'] or {}
            step('spawn-load', via=got['via'], published=got['published'], server_job=got['server'], lines=job_lines(got['text'])[-10:],
                 ok_server=got['via'] == 'server' and got['fetched'], ok_server_format2=srv.get('format') == 2 and 'spawn' in (srv.get('traps') or []),
                 ok_tier=srv.get('tier') == ('boss' if spawn_boss(stages) else 'enemies'), ok_loaded=said(got['text'], 'Smoke spawns loaded'))
            at_start(here, 'spawn')
            mark0 = len(log()); ds('cmd', 'puppet.job', 'go')
            running = bool(until(lambda: '-> running' in log()[mark0:], 15, 0.3))
            step('spawn-go', lines=job_lines(log()[mark0:])[-8:], states=states(log()[mark0:]), ok_running=running)
            if not running: return
            seen = set()
            for i, groups in enumerate(stages):
                name, last = f'spawn-stage{i + 1}', i == n - 1
                new = lambda: [x for x in spawn_posts(log()[mark0:]) if x['tag'] not in seen]
                until(lambda: len(new()) >= len(groups) or result(log()[mark0:]), 20, 0.5)
                posts = new()[:len(groups)]; tags = [x['tag'] for x in posts]; seen.update(tags)
                rows, loads = wait_settled(tags)
                text = log()[mark0:]; early = [t for t in despawn_posts(text) if t in tags]
                refusals = [l for l in job_lines(text) if 'did not' in l and 'spawn' in l]
                st = dict(stage=i + 1, groups=groups, posts=posts, tags=tags, alive=rows, loads=loads, refusals=refusals[-6:])
                P['stages'].append(st)
                step(f'{name}-alive', posts=posts, groups=rows, loads=loads, refusals=refusals[-6:],
                     ok_posted=matches(posts, groups), ok_place=all(math.dist(x['at'][:2], places[i][:2]) < 1 for x in posts),
                     ok_owner=all(r and r['owner'] == f'tag:{t}' for r, t in zip(rows, tags)) and bool(rows),
                     ok_alive=bool(rows) and all(r and r['state'] == 'alive' and r['alive'] >= 1 for r in rows),
                     ok_counts=bool(rows) and all(r and r['alive'] == r['count'] for r in rows), ok_not_early=not early)
                # The stage's end: its checkpoint (the next stage, or the run finished), or the abandon on the last.
                mark = len(log())
                if last and s['spawn_end'] == 'abandon':
                    command('puppet.job', 'abandon', wait=8, until_text='JOB result')
                    over = lambda: result(log()[mark:])
                else:
                    ds('cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in cps[i]))
                    over = (lambda: result(log()[mark:])) if last else (lambda: said(log()[mark:], f'Stage {i + 2}/{n}.'))
                until(over, 40, 0.5)
                until(lambda: all(t in despawn_posts(log()[mark:]) for t in tags), 15, 0.5)
                gone = wait_gone(tags)
                text = log()[mark:]; r = result(text)
                # mod.cpp notes a tick's `JOB posted` lines before its JOB log (the stage's or the result's line): the
                # despawn's timing is no despawn of these tags before the stage end was set off (ok_not_early) and one after.
                ended = first_index(text, r'^JOB result ' if last else rf'^JOB Stage {i + 2}/{n}\.')
                why = f' ({ABANDON_WHY})' if last and s['spawn_end'] == 'abandon' else ''
                st.update(gone=gone, result=r)
                step(f'{name}-despawn', result=r, despawned=despawn_posts(text), released=released_tags(text), groups=gone,
                     lines=[l for l in job_lines(text) if 'spawn' in l or 'Stage' in l or 'result' in l][-12:],
                     ok_stage_over=ended is not None, ok_result=not last or (bool(r) and r['state'] == ('abandoned' if why else 'finished')),
                     ok_despawn_posted=bool(tags) and all(t in despawn_posts(text) for t in tags),
                     ok_cleanup_line=all(f'JOB action cleanup of spawn{why} -> puppet.cargo despawn tag {t}' in text for t in tags),
                     ok_released=all(released_tags(text).get(t, 0) >= 1 for t in tags),
                     ok_gone=bool(gone) and all(g and g['state'] == 'gone' for g in gone))
                if r: break   # the run is over (a last stage, or a failure before it)
            # 4. nothing left: no group the registry holds, no unit load (given back once nothing of it is wanted).
            end = time.time() + 30
            while True:
                groups, loads = spawned(); held = [g for g in groups.values() if g['state'] in SPAWN_LIVE]
                if (not held and not loads) or time.time() > end: break
                time.sleep(3)
            text = log()[part:]
            step('spawn-empty', held=held, loads=loads, groups=len(groups), deaths=[l for l in text.splitlines() if l.startswith('GODMODE blood 0')][:3],
                 ok_nothing_held=not held, ok_loads_given_back=not loads, ok_all_stages=len(P['stages']) == n,
                 ok_no_death='GODMODE blood 0' not in text)
        except BaseException as e:
            P['error'] = repr(e)[-300:]; raise
        finally:
            command('puppet.job', 'unload', wait=2)
            command('puppet.cargo', 'despawn', 'all', wait=3)
            P['godmode_off'] = god('off')
            check('spawn_all_stages', len(P['stages']) == len(s['spawn_stages']))   # jsp2: an early return must not pass
            if P.get('error') or any(k.startswith(('spawn-', 'goto-spawn-')) for k in report['soft_failed']):
                P['lines'] = spawnreg_lines(log()[part:])
    M = MODDIR / 'mod.json'; original = M.read_text()
    W = Path(kitenv.W); RUN = kitenv.run_dir(f'jobs-{tag}')
    PREFIX = 'jobs' + re.sub(r'\W', '', tag); URL = f"http://127.0.0.1:{s['port']}/{PREFIX}"
    def http(path, body=None, token=None):
        cmd = ['curl.exe', '-s', '-m', '10', URL + path, '-H', 'Content-Type: application/json']
        if token: cmd += ['-H', 'X-Coop-Job-Token: ' + token]
        if body is not None: cmd += ['-X', 'POST', '--data-binary', json.dumps(body)]
        out = subprocess.run(cmd, capture_output=True, text=True, timeout=30).stdout
        try: return json.loads(out)
        except ValueError: return {'raw': out[:200]}
    extra = {}; pub = None
    try:
        subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', BASELINE], check=True, capture_output=True)
        if any(p in s['parts'] for p in SERVER_PARTS):
            RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
            subprocess.Popen(['./openstrand-server.exe', '--port', str(s['port']), '--bind', '127.0.0.1', '--data', 'world.json', '--log', 'events.log', '--prefix', PREFIX],
                             cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
            listening = bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, 1))
            token = http('/coop/job-token', {'player': 'porter0', 'publish': True}).get('token', '') if listening else ''
            report['server'] = dict(listening=listening, token=bool(token))
            if token: extra = dict(online_server=f'{URL}/k/porter0/auth/ds', job_token=token)
        c = json.loads(original); c.update(config(s)); c.update(extra)
        tmp = M.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(M)
        report['launch'] = ds('launch')[-60:]
        check('in_world', 'AUTO in game' in (ds('wait', 'AUTO in game', '240') or ''))
        if not report['in_world']: raise SystemExit
        run = json.loads((EV / f'run-{tag}.json').read_text()); pid = run['pid']; created = run['created']
        time.sleep(8)
        check('mod_has_jobs', 'JOBS on' in log())
        if not report['mod_has_jobs']: raise SystemExit
        first = state('start')
        if 'race' in s['parts']:
            here = goto('race-open', s['open_at'], settle=8) if s['move'] == 'walk' else where()
            here = here or where(); mode = 'race'; direction = None
            if s['move'] == 'walk' and here:
                direction, here, legs = probe(here)
                report['race_probe'] = legs
            if not direction:
                direction = [1.0, 0.0]; mode = 'coop'   # goto from point to point: a race refuses teleports
            step('race-where', at=here, direction=direction, mode=mode, ok_where=bool(here))
            if here:
                write_job('smoke', race_job(here, direction, mode))
                text = command('puppet.job', 'load', 'smoke', mode, wait=6, until_text='JOB state')
                step('race-load', lines=job_lines(text), states=states(text), ok_loaded=said(text, 'loaded'), ok_ready='ready' in states(text))
                at_start(here, 'race')
                text = command('puppet.job', 'go', wait=9, until_text='-> running')
                step('race-caption', lines=job_lines(text), states=states(text), ok_held='held' in states(text), ok_running='running' in states(text))
                mark = len(log())
                if mode == 'race':
                    report['race_walk'] = walk_line(here, direction, s['walk_ms'])
                else:
                    for m in (20, 30, 40, 60):
                        ds('cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in along(here, direction, m))); time.sleep(6)
                until(lambda: result(log()[mark:]), 30)
                text = log()[mark:]; landed = where()
                r = result(text)
                step('race-run', lines=job_lines(text)[-30:], posted=posted(text), result=r, at_end=landed,
                     metres_walked=round(math.dist(landed[:2], here[:2]), 1) if landed else None,
                     ok_ridge=said(text, 'Ridge reached.'), ok_pass=said(text, 'Pass reached.'),
                     ok_rain_posted=any(p.startswith('puppet.cargo rain 60') for p in posted(text)),
                     ok_rain_taken='WEATHER test: rain' in text, ok_message=said(text, 'Rain on the line.'),
                     ok_finished=bool(r) and r['state'] == 'finished')
                command('puppet.job', 'unload', wait=2)
        if 'traps' in s['parts']:
            landed = goto('bt', s['bt'])
            before = state('traps-before')
            if landed:
                write_job('traps', traps_job(landed, s['catcher'], s['camp'], s['mules_at'], s['fight_s'], s['mules_s']))
                text = command('puppet.job', 'load', 'traps', 'coop', wait=6, until_text='JOB state')
                step('traps-load', lines=job_lines(text), ok_loaded=said(text, 'loaded'), ok_ready='ready' in states(text))
                mark = len(log()); ds('cmd', 'puppet.job', 'go')
                until(lambda: 'SPAWN catcher fight started' in log()[mark:] or 'The trap did not start' in log()[mark:], 20, 0.5)
                time.sleep(4)
                text = log()[mark:]; read = spawners()
                active = sum(1 for r in (read.get('catchers') or {}).get('records', []) if r.get('active')) if 'error' not in read else None
                line = f"puppet.cargo catcherat {game_line(s['catcher'])} 8"
                step('traps-boss', lines=job_lines(text)[-20:], spawn=spawn_lines(text), posted=posted(text), fight_active=active, porter=blood(),
                     refused=[l for l in job_lines(text) if 'The trap did not start' in l],
                     ok_posted=line in posted(text), ok_fight_started='SPAWN catcher fight started' in text, ok_fight_record=bool(active))
                until(lambda: 'catcherat_end 101' in log()[mark:], s['fight_s'] + 15, 1)
                text = log()[mark:]
                step('traps-boss-cleanup', lines=job_lines(text)[-10:], spawn=spawn_lines(text)[-10:],
                     ok_cleanup_posted='puppet.cargo catcherat_end 101' in posted(text))
                time.sleep(s['clear_s'])
                after = state('traps-boss-after')
                added = [x for x in (after['cleared'] or []) if isinstance(before['cleared'], list) and x not in before['cleared']] if isinstance(after['cleared'], list) else after['cleared']
                step('traps-boss-clear', cleared_added=added, fight_active=after['fight_active'],
                     ok_no_cleared_sphere=isinstance(added, list) and not added, ok_fight_over=after['fight_active'] == 0)
                goto('camp', s['camp'], settle=8)
                until(lambda: 'SPAWN mulereinforce made' in log()[mark:] or 'mule_trap' in ''.join(l for l in job_lines(log()[mark:]) if 'did not start' in l), 30, 1)
                text = log()[mark:]; got = made(text)
                line = f"puppet.cargo mulereinforce 2 {game_line(s['mules_at'])}"
                step('traps-mules', lines=job_lines(text)[-10:], spawn=spawn_lines(text)[-10:], made=got,
                     ok_posted=any(p == line or p.startswith(line + ' ') for p in posted(text)), ok_made=bool(got and got[0]))
                until(lambda: result(log()[mark:]), s['mules_s'] + 20, 1); time.sleep(4)
                text = log()[mark:]; mules = state('traps-mules-after')
                ids = got[0] if got else []
                still = [int(v, 16) for v in (mules['reinforce_ids'] or [])] if isinstance(mules['reinforce_ids'], list) else None
                r = result(text)
                step('traps-mules-cleanup', result=r, posted=posted(text)[-6:], listed_after=still,
                     ok_cleanup_posted=any(p == 'puppet.cargo mulerelease 0' or p.startswith('puppet.cargo mulerelease 0 ') for p in posted(text)),
                     ok_released=bool(ids) and all(f'SPAWN MULE {i:#x} released' in text for i in ids),
                     ok_out_of_list=still is not None and bool(ids) and not set(ids) & set(still),
                     ok_finished=bool(r) and r['state'] == 'finished')
        if 'server' in s['parts']:
            text = log()
            step('server-policy', server=report.get('server'), ok_token=bool(extra), ok_policy_read='JOBS server policy' in text)
            here = goto('server-open', s['open_at'], settle=8) or where()
            if extra and here:
                direction, here, legs = probe(here); report['server_probe'] = legs
                step('server-way', legs=legs, ok_way=bool(direction))
                direction = direction or [1.0, 0.0]
                write_job('srv', dict(race_job(here, direction, 'race'), name='Smoke server line'))
                text = command('puppet.job', 'publish', 'srv', wait=10, until_text='JOB published')
                pub = published(text)
                step('server-publish', lines=job_lines(text), published=pub, ok_published=bool(pub))
                if pub:
                    text = command('puppet.job', 'fetch', pub['id'], 'race', wait=10, until_text='JOB state')
                    step('server-fetch', lines=job_lines(text), ok_fetched=f"JOB fetched {pub['id']}" in text, ok_ready='ready' in states(text))
                    at_start(here, 'server')
                    mark = len(log()); ds('cmd', 'puppet.job', 'go')
                    running = bool(until(lambda: '-> running' in log()[mark:], 12, 0.3))   # the walk only once the run runs
                    report['server_walk'] = walk_line(here, direction, s['walk_ms']) if running else []
                    until(lambda: verdict(log()[mark:]), 30)
                    text = log()[mark:]; v = verdict(text); r = result(text); end_at = where()
                    step('server-run', lines=job_lines(text)[-20:], result=r, verdict=v, at_end=end_at, walk=report['server_walk'],
                         ok_walked=bool(report['server_walk']) and report['server_walk'][-1]['along'] >= 55,
                         to_checkpoints={n: round(math.dist(end_at[:2], along(here, direction, m)[:2]), 1) for n, m in (('start', 0), ('Ridge', 20), ('Pass', 40), ('End', 60))} if end_at else None,
                         ok_reported='JOB report: run start' in text, ok_finished=bool(r) and r['state'] == 'finished',
                         ok_verdict=bool(v) and v['verdict'] in ('track-only', 'verified') and v['place'] == 1)
                    text = command('puppet.job', 'board', wait=6, until_text='JOB board')
                    board = http(f"/coop/job-board?id={pub['id']}&digest={pub['digest']}")
                    step('server-board', lines=[l for l in job_lines(text) if 'board' in l], board=board,
                         ok_board_line='JOB board 1: ' in text, ok_server_board=bool(board.get('board')))
        if 'board' in s['parts']:
            pubs = [p for p in (pub,) if p]
            if extra and not pubs:
                here = where() or s['open_at']
                write_job('brd', dict(race_job(here, [1.0, 0.0], 'race'), name='Smoke board line'))
                text = command('puppet.job', 'publish', 'brd', wait=10, until_text='JOB published')
                pubs = [p for p in (published(text),) if p]
                step('board-publish', lines=job_lines(text), published=pubs, ok_published=bool(pubs))
            mark = len(log()); ds('cmd', 'puppet.job', 'page', 'open')
            until(lambda: 'JOB server list:' in log()[mark:] or 'JOBBOARD not now' in log()[mark:], 12, 0.5); time.sleep(2)
            text = log()[mark:]; ids = listed(text)
            step('board-open', lines=[l for l in text.splitlines() if l.startswith(('JOBBOARD', 'JOB server'))][-12:], listed=ids,
                 ok_open='JOBBOARD open' in text, ok_listed=bool(pubs) and pubs[0]['id'] in ids)
            text = command('puppet.job', 'page', 'key', 'enter', wait=1); text += command('puppet.job', 'page', 'key', 'enter', wait=10, until_text='JOB state')
            fetched = re.search(r'^JOB fetched ([0-9a-z]{12})', text, re.M)
            step('board-load', lines=job_lines(text), fetched=fetched.group(1) if fetched else None,
                 ok_fetched=bool(fetched) and bool(ids) and fetched.group(1) == ids[0], ok_ready='ready' in states(text) or 'loaded' in states(text) or bool(re.search(r'^JOB loaded ', text, re.M)))
            command('puppet.job', 'page', 'key', 'down', wait=1); command('puppet.job', 'page', 'key', 'down', wait=1)
            text = command('puppet.job', 'page', 'key', 'enter', wait=8, until_text='JOB board')
            step('board-board', lines=[l for l in job_lines(text) if 'board' in l], ok_board_asked='JOB server board asked' in text,
                 ok_board_line='JOB board 1: ' in text or 'JOB board: empty' in text)
            for k in ('back', 'right', 'enter'): command('puppet.job', 'page', 'key', k, wait=1)
            text = command('puppet.job', 'page', 'key', 'enter', wait=6, until_text='JOB story')
            step('board-story', lines=job_lines(text), ok_story_loaded='JOB story boss-octopus' in text)
            for k in ('back', 'back'): command('puppet.job', 'page', 'key', k, wait=1)
            command('puppet.job', 'unload', wait=2)
            step('board-closed', closed=True)
        if 'spawn' in s['parts']:
            spawn_part()
        if 'arena' in s['parts']:
            arena()
        if 'story' in s['parts']:
            entry = s['story']; o = story_order(entry)
            mark0 = len(log()); text = command('puppet.job', 'story', entry, 'coop', wait=8, until_text='JOB state')
            time.sleep(3); cannot = [l for l in job_lines(log()[mark0:]) if 'cannot start here' in l]
            step('story-load', lines=job_lines(text), cannot=cannot, ok_loaded=f'JOB story {entry}' in text, ok_ready='ready' in states(text), ok_startable=not cannot or o is None)
            mark = len(log()); ds('cmd', 'puppet.job', 'go')
            if o is not None:
                until(lambda: 'JOB story order under way' in log()[mark:] or 'JOB result' in log()[mark:], 40, 1)
                text = log()[mark:]
                step('story-start', lines=job_lines(text)[-12:], posted=posted(text), ok_running='running' in states(text),
                     ok_request_posted=f'puppet.cargo order {o}' in posted(text), ok_under_way='JOB story order under way' in text)
                mark2 = len(log()); ds('cmd', 'puppet.cargo', 'order', str(o + 1000000000))
                until(lambda: result(log()[mark2:]), 30, 1)
                text = log()[mark2:]; r = result(text)
                step('story-end', lines=job_lines(text)[-12:], result=r, ok_success_asked='ORDER test: request 2' in text,
                     ok_completed='JOB story order completed' in text, ok_finished=bool(r) and r['state'] == 'finished')
            else:
                until(lambda: 'replaycode' in ''.join(posted(log()[mark:])) or 'JOB result' in log()[mark:], 60, 1); time.sleep(20)
                text = log()[mark:]
                step('story-boss', lines=job_lines(text)[-20:], posted=posted(text), replay=[l for l in text.splitlines() if l.startswith('REPLAY')][-6:],
                     ok_room_asked='puppet.cargo privateroom 1' in posted(text), ok_code_posted=any(p.startswith('puppet.cargo replaycode') for p in posted(text)),
                     ok_code_written='written to the private room' in text, ok_not_failed='JOB result failed' not in text)
                command('puppet.job', 'abandon', wait=3)
        last = state('end')
        report['world_changes'] = dict(
            craters=[first['craters'], last['craters']], crater_rows_added=[r for r in last['crater_rows'] if r not in first['crater_rows']],
            cleared_spheres_added=[x for x in (last['cleared'] or []) if isinstance(first['cleared'], list) and x not in first['cleared']]
            if isinstance(last['cleared'], list) else last['cleared'],
            blood=[first['blood_now'], last['blood_now']])
        check('alive', ds('alive') == 'True')
    except SystemExit: pass
    except Exception as e: check('exception', False); report['error'] = repr(e)[-300:]
    finally:
        report['stop'] = ds('stop')[-100:]
        if any(p in s['parts'] for p in SERVER_PARTS):
            subprocess.run(['powershell.exe', '-NoProfile', '-Command',
                            "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\jobs-%s\\*' } | Stop-Process -Force" % tag], capture_output=True, timeout=60)
        tmp = M.with_suffix('.tmp'); tmp.write_text(original); tmp.replace(M)
        for name in ('smoke', 'traps', 'srv', 'brd', 'arena', 'spawn', 'spawnold', 'spawnbad'):
            try: (MODDIR / 'jobs' / f'{name}.dsjob.json').unlink()
            except OSError: pass
        faults = __import__('crashlog').run_faults(EV, 0, t0, missing=0)   # this run's launches only (crashlog.py)
        report['fault_records'] = faults; check('no_fault_records', faults == 0)
        saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')],
                               capture_output=True, text=True, cwd=DS)
        check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
        for slot in (0, 1):
            v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{slot}'), '--peer-instance', str(LAB / f's{1 - slot}')], capture_output=True, cwd=DS)
            check(f'verify_s{slot}', v.returncode == 0)
        subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep1'], capture_output=True)
    report['steps_ok'] = sum(1 for r in report['steps'] if r['ok']); report['steps_total'] = len(report['steps'])
    report['pass'] = ok; report['seconds'] = round(time.time() - t0)
    print(json.dumps(report, indent=1)); return 0 if ok else 1


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter,
                                epilog='--dry/--plan is game-free and needs no session.')
    p.add_argument('tag', nargs='?')
    p.add_argument('--dry', '--plan', action='store_true', dest='dry')
    a = p.parse_args(argv)
    try:
        current = plan()
    except ValueError as e:
        p.error(str(e))
    if a.dry:
        print(json.dumps(current, indent=2)); return 0
    if not a.tag or not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_-]{0,63}', a.tag):
        p.error('TAG (letters, digits, underscore, dash) is required for a live run')
    return live(a.tag)


if __name__ == '__main__':
    sys.exit(main())
