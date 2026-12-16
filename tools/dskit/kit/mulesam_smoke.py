#!/usr/bin/env python3
"""Two copies, one server, one MULE (or four) with `sync=authority`: which game's copy fights, and who takes over when
(mod docs/reference/features/jobs.md "Authority: the engaged Sam's game owns a member"; spawn-registry.md "Lab lines" and
"Trap options"; mod/authority.h, mod/enemyanim.h). Authored game-free; first live run pending.
Usage: mulesam_smoke.py TAG [--dry|--plan] [--warm [--from STAGE]] (dskit smoke mulesam TAG).

s0 + s1 on this PC (ep3-28h) through the real openstrand-server server and relay (group_live.Live, as convoytraps: cold, or
`--warm` on a session made `--for mulesam`). Each stage writes its own format-3 job (`jobs/ms*.dsjob.json`) whose one spawn
trap makes MULEs with games=all owner=trigger sync=authority (move.mode left at its default: not follow), behaviour roam;
s0 walks into the trap's area and sets it off; then the stage places the two porters by the member's place
(`puppet.ride goto`) and judges from state read: `authority tag K` (mine / puppet / asleep / epoch per member, both games at
once), `spawnmembers tag K` (place, distance to this game's porter), `porterstate` (the porter's place and blood), `animvars`
(the MULE's Posture_Alert and CombatID: nonzero = alert or fighting), `lifestate tag K` and `mstate all` (down, beaten).
Nothing is judged from a picture.

LAB RULE for a targeting stage: the Sam that is NOT targeted stands at least 25 m (LAB_FAR_MIN_M) from the fight, well outside
any attack reach, and that is asserted from process state (this game's `porterstate` place against its copy's place, and the
`porter_m` of its `spawnmembers`) before and during the fight: `<stage>_far_ge_25m`.

engage_s0     one MULE; s0's porter 8 m from it, s1's 40 m: authority agrees in both games = s0's game (s0 mine and awake, s1 a
engage_s1     sleeping puppet, one epoch); the copies within 1.5 m of each other for 10 s (read at once); the target's blood falls
              or the MULE's records show an attack (Posture_Alert / CombatID), the far Sam's blood does not fall. engage_s1 is the
              same with s1 near (a hand-over from the trap owner s0). MULESAM_GODMODE=off puts lab_godmode off in both copies so
              the blood can fall (the far Sam is out of reach); default on (a Game Over would end the later stages).
switch        engaged s0 (8 m), s1 40 m; then s1 is put 6 m from the member and s0 40 m away: authority passes to s1 within 4 s (plus
              SWITCH_ATTACK_HOLD_S: an attack begun ends in its game, held at most 8 s, mod/enemyattack.h) in
              both games, the woken copy shows an attack within 10 s, its pose is followed by s0's puppet (enemypose.py, median
              <= 6 degrees over 10 s).
threat        s0 engaged at 10 m, s1 at 30 m; s1 lands a simulated hit on its puppet (HIT_VERB `enemyhit tag K member M LIFE
              STAMINA KIND`, NOT yet in the mod: the stage is skipped, with the reason, when the mod answers unknown or nothing):
              authority passes to s1 within 2 s in both games (the mod's sight rule is off in both, `muleengage off`, given back
              after: with it a MULE that saw s0 charged him, and once it fights s0 in melee the rule rightly keeps it there, as
              s1 30 m off is never 8 m nearer even at the 4-point threat cap; full runs lsm1 and lsm3 2026-12-08), counted from the moment the hit's command is in s1's mod folder
              (the kit's own subprocess and the first wait are not the mod's); the copy s1's game woke starts from what s0's copy
              had left (the mod carries the old authority's last said life and stamina at a hand-over): s1's row life within 1% of
              full of s0's copy, not back to full.
hit           the same layout; the hit is a knock-out: the authority's copy (s0) is down within 2 s (`lifestate`), then both copies
              show down with the same condition and both groups count one beaten (`mstate`).
spread        4 MULEs, both Sams MULESAM_SPREAD_M (20) apart among them: after 15 s each Sam has at least one member (by each
              game's own `mine yes`), no member changes hands more than 6 times in 30 s, no two games both claim a member for more
              than 1 s (`authority` read in both games at once, every 0.2 s). NOTE the mod's rule moves a member only to a Sam more
              than 8 m nearer, and two Sams 6 m apart are never 8 m apart in their distances to a member (triangle inequality):
              at 6 m the split can only come from something else; MULESAM_SPREAD_M=20 makes it reachable.
unable        s0 engaged, s1 40 m (inside 80 m); UNABLE_VERB (`authority able no` in s0's game, NOT yet in the mod: skipped when it
              answers unknown) makes s0 unable: the members pass to s1 within 4 s in both games (`authority able yes` after).
lost          s1 engaged (hand-over first), s0 40 m; s1 leaves the server: s0 takes all members within 5 s. The kit has no way to
              drop one copy's relay link without stopping its game (and this smoke stops nothing): skipped, with the reason, unless
              MULESAM_DISCONNECT='FILE LINE' names a lab verb that does it (sent to s1's game).

vitals        s0 engaged (10 m), s1 30 m; s1 lands a simulated hit on its puppet (VITALS_HIT: LIFE STAMINA KIND; the mod's
              `group_enemy_vitals`): the authority's copy (s0) loses life and stamina, and within VITALS_S (3 s) of the command the
              puppet's copy in s1's game shows the same life and stamina (both read from the `authority` rows' now/full, within
              VITALS_FRACTION = 2% of full); then for VITALS_WINDOW_S (10 s) both games are read together and the two copies stay
              within that share in at least 90% of the reads (the MULE is fought meanwhile). Needs the `enemyhit` verb (else skipped).
vitalslost    the same setup and hit, then `authority mute 14` in s0's game (the mod sends nothing to the relay for 14 s, as a dropped
              link would; given back as `authority mute 0`): s1 takes the member within VITALS_TAKE_S (8 s) by the silence alone, and
              the member's life and stamina in s1's game stay within 2% of full of what the authority's copy had (not back to full,
              not lower: the old authority's last word survives its own expiry). With `group_enemy_vitals` off in both games
              (MULESAM_VITALS=off) this is the carry alone.
punch         (native hits: `mulehit stats`, `ENEMYHIT replayed`/`settled`; the stage is skipped, with the reason,
              when either copy answers `MULEHIT installed no` or nothing) one MULE (games=all sync=authority, roam); s0's porter 6 m
              from it, s1's 40 m; the MULE fights s0 (s0's `authority` row says `engaged fighting`); then s1's porter is put
              PUNCH_M (1.4 m) from the member's CURRENT place (s1's `spawnmembers`, the member walks: read again before every
              press and put again when more than 2 m off) facing it (`puppet.ride place X Y Z HEADING`) and presses the punch
              button (MULESAM_PUNCH_BUTTON, default V = the game's Melee key) 12 times, 120 ms each, 500 ms apart (`pad`).
              Live 2026-12-08 (lrw1): the scripted GAMEPAD does not reach s1's game (not the foreground window: a 4 s stick
              moved him 0.00 m while `key W` walked him), so X/RB/RT never struck; and an idle porter sits down and naps by
              himself (action flags TAKE_A_BREAK, _SLEEPING, _NAP), where the Melee key does nothing. So before the presses
              s1's action flags are read (group_features_read.py porter_action) and a resting porter is stood up: asleep,
              `tap C 150` wakes him to sitting (W does nothing then), sitting, `key W 800` stands him up (up to 4 steps);
              after each press the flags are read again: COMBO_* set = Sam struck. Before
              and after, in both copies: `mulehit stats` (`MULEHIT installed yes watched N builds N captured N rejected N passed
              N foreign N duplicates N mine N swings_cut N replayed N ...`, `MULEHIT last ..`), s0's `ENEMYHIT replayed` and
              `ENEMYHIT settled ... stamina a -> b` lines, the `AUTHORITY` rows (cond, life, threat_pP), pictures of the screens (live.pictures, s1's is the one to
              look at) at the start and the end of the punching. Checks: s1 stands before the presses; s1 struck (a combo
              flag after a press); s1 captured grew; s0 replayed grew and a replay is
              `from` s1's player id; the MULE lost life or stamina or is no longer up in the copy that counts, the authority's: each
              read's owner row (the game whose row says `mine yes`; rows carry `life` and `stamina` now/full) compared within one
              owner and epoch, or an `ENEMYHIT settled` fall in either game. With authority the copy that counts moves: s1's hits
              raise his threat and after about four presses s1's game takes the member (by design), so from then on his fists
              hit his own, awake copy, and a check that only reads s0's copy (lrm3, 2026-12-08) misses them; s0's copy also
              refuses some replayed fists while it fights s0 (the MULE's own reject predicate, lrm2-6: 4 of 15 landed). s1's own
              copy did not fall before s0's did; s1's threat above 0 in both games. Whether the authority passes to s1 is recorded.
swing         the MULE fights s0 at 2 m (engaged fighting); the authority is pinned on s0 in both copies (`authority give tag K
              member 0 <s0 player>`, given back at the end); s1's porter is put 1.5 m beside the MULE (north of it) and stands 20 s
              with `godmode off` in s1 (restored after; the stage records whether the mod said `GODMODE off`; without that only the
              counter is judged and the blood is recorded). Checks: the authority stays s0's in both games for the 20 s; s1's blood
              does not fall (godmode off confirmed); the puppet's swings are cut (`mulehit stats` swings_cut grew in s1) or nothing
              hurt s1.
camp          WORLD camp MULEs (only with MULESAM_CAMP=1: that run is camp only, its configs add group_enemies and
              group_enemy_authority, which needs relay_mode broadcast and others (group play); a mod without that key refuses the
              config at launch, so use a build that has it; otherwise the stage is skipped with the reason; also skipped when
              either copy answers nothing to `worldmules`). Format read (a guess until the verb is in a build): one line per camp
              member `WORLDMULE key 0xK player P|- epoch E mine yes|no asleep yes|no native yes|no at X Y Z`, any other line
              starting WORLDMULE ends/summarises. The porters stand MULESAM_CAMP_AT (1370,216,150, the census camp) -/+ 15 m east
              (30 m apart); every key listed in both has the same player in both within 10 s; each key's copies within 2 m for 15 s
              (pairs read at once); members clearly nearer (8 m) one Sam are that Sam's (mine there, not in the other game); none
              asleep in both games; then s1 goes 400 m east: within 8 s every member is s0's or native in s0's game and none is
              asleep in s1's. Before that final departure, MULESAM_CAMP_RETURN=1 moves s1 to a point computed from the followed
              members' places (beyond their KeepM plus a margin, inside the host's OtherM and the relay's leave distance, so
              the host keeps following and both games stay on each other's roster), requires a previously followed actor to
              disappear from s1's tracked list while s0 keeps its epoch, then returns s1 on s0's side and checks that it
              follows that actor at the unchanged epoch.
LAB RULE EXCEPTION: the far-Sam rule (25 m) is about targeting. punch and swing are about damage delivery (a Sam who hits or stands
beside a puppet), so s1 is put at the member on purpose and no `far_ge_25m` check is made; s1 is 40 m away only until the MULE
fights s0. The camp's copy and nearness verdicts describe a calm camp: a fighting camp moves its copies and its gate holds a
hand-over by rule, so those samples are recorded (`window.engaged`, `window.double_claim`, `window.calm_pairs`) and the two
verdicts are skipped when too few calm pairs were read (live 2026-12-12: every camp MULE read fighting from the first sample).

Environment: MULESAM_STAGES (comma list, default all; MULESAM_CAMP=1 makes it camp only), MULESAM_PUNCH_BUTTON (V, the Melee key; LMB
the mouse's left button; or a pad button / A+B list, which only a focused copy reads), MULESAM_CAMP_AT (X,Y,Z), MULESAM_AT (X,Y,Z start, default as convoytraps), MULESAM_GODMODE
(on|off), MULESAM_KIND (mule), MULESAM_AGREE_S (20: how long a stage waits for the first agreement), MULESAM_SETTLE (15),
MULESAM_SPREAD_M (20), MULESAM_HIT_THREAT ('300 0 0': LIFE STAMINA KIND of the plain hit), MULESAM_HIT_KO ('0 1500 0 knocked'), MULESAM_VITALS_HIT ('300 300 0': the hurt the vitals stages deal), MULESAM_VITALS (on|off:
`group_enemy_vitals` in both copies, for the carry alone),
MULESAM_DISCONNECT. The hit arguments are a guess at the verb until it exists: they are in the plan and the report.
Saves compared and slots verified by the standard ending (cold), the between-smokes check (warm)."""
import json
import math
import os
import re
from smokehead import load_head

CT = load_head('convoytraps_smoke.py')   # its readers and helpers (the smoke itself runs its scenario when imported)

STAGES = ('engage_s0', 'engage_s1', 'switch', 'threat', 'hit', 'vitals', 'vitalslost', 'spread', 'unable', 'punch', 'swing', 'relay', 'perceive', 'camp', 'lost')
JOBS = dict(engage_s0='msengage0', engage_s1='msengage1', switch='msswitch', threat='msthreat', hit='mshit', vitals='msvitals', vitalslost='msvitalslost', spread='msspread',
            unable='msunable', lost='mslost', punch='mspunch', swing='msswing', relay='msrelay', perceive='msperceive')   # camp has no job: the world's own camp
JOB_STAGES = tuple(s for s in STAGES if s in JOBS)
PAD_BUTTONS = ('A', 'B', 'X', 'Y', 'LB', 'RB', 'LS', 'RS', 'LT', 'RT')
MOUSE_PUNCH = {'LMB': 'click L', 'V': 'tap V'}   # keyboard and mouse presses (the pad script's raw-input path): the mouse's left
# button, and V = the copies' bindings.cfg Action_kDSFunctionAction_Melee (Sam's strike; the default)
WAKE = 'key W 800'               # stands a sitting porter up (live 2026-12-08: 'key W 150' did not, 'key W 800' and 1000 did)
WAKE_NAP = 'tap C 150'           # wakes a napping porter to sitting (W does nothing while he sleeps; C = take a break)
WAKE_TRIES, WAKE_S = 4, 4.0
PUNCHES, PUNCH_MS, PUNCH_EVERY_MS, RELEASE_GAP_MS = 12, 120, 500, 200   # presses, held ms, start to start, the pad's gap after a press
PUNCH_M, PUNCH_REPLACE_M = 1.4, 2.0     # where s1 is put from the member, and how far off he may drift before he is put again
BESIDE_M, STAND_S, SWING_FIGHT_M = 1.5, 20.0, 2.0
CAMP_SIDE_M, CAMP_AWAY_M, CAMP_NEAR_MARGIN_M = 15.0, 400.0, 8.0
CAMP_SAME_S, CAMP_COPY_M, CAMP_WINDOW_S, CAMP_LEAVE_S, CAMP_MIN_PAIRS = 10.0, 2.0, 15.0, 8.0, 6
CAMP_RETURN_M, CAMP_RETURN_S, CAMP_RETURN_POSITION_M = 45.0, 30.0, 8.0
CAMP_RETURN_PARTNER_M = 250.0       # worldmules::OtherM: reacquiring a retired key still needs a nearby player
CAMP_KEEP_M = 140.0                 # worldmules::KeepM: a followed world MULE is kept to this far and no farther
CAMP_DEPART_CLEAR_M = 20.0          # the guest goes past KeepM by this much, so it retires every followed key
CAMP_DEPART_LIMIT_M = 190.0         # and stays inside the relay's 200 m leave distance of the host (and OtherM)
CAMP_DEPART_STEP_M = 5.0
WORLD_VERB = 'worldmules'
NICKS = CT.NICKS
HIT_VERB = 'enemyhit'            # enemyhit tag K member M LIFE STAMINA KIND (not in the mod yet)
UNABLE_VERB = 'authority able no'   # (not in the mod yet) in the engaged Sam's game; ABLE_VERB gives it back
ABLE_VERB = 'authority able yes'
LAB_FAR_MIN_M = 25.0             # the Sam that is not targeted stands at least this far from the fight
COPY_M, COPY_WINDOW_S, COPY_MIN_PAIRS = 1.5, 10.0, 8   # the copies' places: pairs read at once for this long
SWITCH_S, SWITCH_ATTACK_S, POSE_WINDOW_S, POSE_MEDIAN_DEG = 4.0, 10.0, 10.0, 6.0
SWITCH_ATTACK_HOLD_S = 8.0       # the mod's enemyattack MaxHoldMs: an attacking enemy is handed over after its attack (a gunner after at most 8 s)
PERCEIVE_S = 24.0                # one side's window: the counters line comes every 10 s, the mod reads the sensor every 100 ms
PERCEIVE_SIDES = (('east', 1, 0), ('north', 0, 1), ('west', -1, 0), ('south', 0, -1))
THREAT_S, HIT_S, HIT_BOTH_S, UNABLE_S, LOST_S = 2.0, 2.0, 6.0, 4.0, 5.0
VITALS_S, VITALS_WINDOW_S, VITALS_TAKE_S, MUTE_S, VITALS_FRACTION, VITALS_AGREE_SHARE = 3.0, 10.0, 8.0, 14, 0.02, 0.9
CARRY_FRACTION = 0.01            # threat: the woken copy's life within this share of full of the old authority's copy
ASK_STEP_S = 0.05                # a read's answer is looked for in the log this often (a log read is cheap; 0.25 s made each read
                                 # ~0.35 s and the spread poll ~2 Hz, lrm3 2026-12-08)
SPREAD_SPLIT_S, SPREAD_WINDOW_S, MAX_HANDOVERS, DOUBLE_CLAIM_S, POLL_S = 15.0, 30.0, 6, 1.0, 0.2
POLL_GAP_P90_S = 0.75            # the double-claim check resolves one second only when most reads are this close
UNABLE_RANGE_M = 80.0            # the other Sam must be within this for a member to pass to him
ATTACK_VARS = ('Posture_Alert', 'CombatID')   # animation records that are nonzero while the MULE is alert or fighting
ROLES = {   # near: the targeted Sam's slot, far: the other; metres from the member
    'engage_s0': dict(near=0, far=1, near_m=8.0, far_m=40.0, count=1),
    'engage_s1': dict(near=1, far=0, near_m=8.0, far_m=40.0, count=1),
    'switch': dict(near=0, far=1, near_m=8.0, far_m=40.0, count=1, to_near_m=6.0, to_far_m=40.0),
    'threat': dict(near=0, far=1, near_m=10.0, far_m=30.0, count=1),
    'hit': dict(near=0, far=1, near_m=10.0, far_m=30.0, count=1),
    'vitals': dict(near=0, far=1, near_m=10.0, far_m=30.0, count=1),
    'vitalslost': dict(near=0, far=1, near_m=10.0, far_m=30.0, count=1),
    'spread': dict(near=None, far=None, count=4),
    'unable': dict(near=0, far=1, near_m=8.0, far_m=40.0, count=1),
    'lost': dict(near=1, far=0, near_m=8.0, far_m=40.0, count=1),
    'punch': dict(near=0, far=1, near_m=6.0, far_m=40.0, count=1),      # s1 is far only until the fight; the lab rule does not apply
    'swing': dict(near=0, far=1, near_m=SWING_FIGHT_M, far_m=40.0, count=1),
    # D2: the client (s1) fights the member its own game shows while the host (s0) holds the awake copy, 175 m apart. The host
    # is pinned the authority (the lab pin is never blocked), so the binding rule holds: the client and host stay >= 150 m apart,
    # asserted from the two porters' own places. The client is near the member on purpose: it hits its puppet.
    'relay': dict(near=1, far=0, near_m=25.0, far_m=150.0, count=1),
    # D3 stage 1: the host (s0) runs the enemy 160 m from its own Sam while the client's body (s1) stands 8 m from it, on each
    # side in turn (a calm MULE keeps its heading, so one side may be behind its back). The two stay at least 150 m apart, so a
    # notice of the body cannot be the host's own porter. The authority is pinned as in relay.
    'perceive': dict(near=1, far=0, near_m=8.0, far_m=160.0, count=1),
}
HIT_RX = re.compile(r'\d+(?:\.\d+)? \d+(?:\.\d+)? \d+(?: (?:up|knocked|fainted|asleep|dead))?(?: attack [0-9a-f]+)?')
DISCONNECT_RX = re.compile(r'(puppet\.(?:cargo|ride|job)) (\S+(?: \S+)*)')


def settings(env=os.environ):
    camp = env.get('MULESAM_CAMP', '') == '1'
    camp_return = env.get('MULESAM_CAMP_RETURN', '') == '1'
    if camp_return and not camp:
        raise ValueError('MULESAM_CAMP_RETURN=1 needs MULESAM_CAMP=1')
    stages = [s.strip() for s in env.get('MULESAM_STAGES', 'camp' if camp else ','.join(STAGES)).split(',') if s.strip()]
    if not stages or any(s not in STAGES for s in stages):
        raise ValueError('MULESAM_STAGES: some of ' + ','.join(STAGES))
    if camp and stages != ['camp']:
        raise ValueError('MULESAM_CAMP=1 is a camp-only run (its configs differ): MULESAM_STAGES=camp')
    button = env.get('MULESAM_PUNCH_BUTTON', 'V')
    if button not in MOUSE_PUNCH and not all(b in PAD_BUTTONS for b in button.split('+')):
        raise ValueError('MULESAM_PUNCH_BUTTON: ' + ' '.join(PAD_BUTTONS) + ' (A+B holds two), or ' + ' '.join(MOUSE_PUNCH))
    god = env.get('MULESAM_GODMODE', 'on')
    if god not in ('on', 'off'):
        raise ValueError('MULESAM_GODMODE: on or off (lab_godmode of both copies)')
    native = env.get('MULESAM_NATIVE', 'on')
    restrain = env.get('MULESAM_RESTRAIN', 'on')
    perceive = env.get('MULESAM_PERCEIVE', 'on')
    perceive_pick = env.get('MULESAM_PERCEIVE_PICK', 'on')
    for name, value in (('MULESAM_NATIVE', native), ('MULESAM_RESTRAIN', restrain),
                        ('MULESAM_PERCEIVE', perceive), ('MULESAM_PERCEIVE_PICK', perceive_pick)):
        if value not in ('on', 'off'):
            raise ValueError(name + ': on or off (the relay/perceive stages\' host config keys: the host-only mutant is off)')
    kind = env.get('MULESAM_KIND', 'mule')
    if not re.fullmatch(r'[a-z0-9_]+', kind):
        raise ValueError('MULESAM_KIND: a walking spawn kind (lowercase word)')
    threat, ko = env.get('MULESAM_HIT_THREAT', '300 0 0'), env.get('MULESAM_HIT_KO', '0 1500 0 knocked')
    for name, value in (('MULESAM_HIT_THREAT', threat), ('MULESAM_HIT_KO', ko)):
        if not HIT_RX.fullmatch(value):
            raise ValueError(name + ': LIFE STAMINA KIND [COND], three numbers and up|knocked|fainted|asleep|dead')
    vitals_hit, vitals = env.get('MULESAM_VITALS_HIT', '300 300 0'), env.get('MULESAM_VITALS', 'on')
    if not HIT_RX.fullmatch(vitals_hit):
        raise ValueError('MULESAM_VITALS_HIT: LIFE STAMINA KIND [COND], three numbers and up|knocked|fainted|asleep|dead')
    if vitals not in ('on', 'off'):
        raise ValueError('MULESAM_VITALS: on or off (group_enemy_vitals in both copies)')
    disconnect = env.get('MULESAM_DISCONNECT', '')
    if disconnect and not DISCONNECT_RX.fullmatch(disconnect):
        raise ValueError('MULESAM_DISCONNECT: FILE LINE, e.g. puppet.cargo VERB')
    S = dict(stages=stages, at=CT.point(env.get('MULESAM_AT', '1145,295,165')), godmode=god, kind=kind, camp=camp,
             camp_return=camp_return, punch_button=button, native=native, restrain=restrain, perceive=perceive, perceive_pick=perceive_pick,
             camp_at=CT.point(env.get('MULESAM_CAMP_AT', '1370,216,150')),
             agree_s=float(env.get('MULESAM_AGREE_S', '20')), settle_s=float(env.get('MULESAM_SETTLE', '15')),
             spread_m=float(env.get('MULESAM_SPREAD_M', '20')), hit_threat=threat, hit_ko=ko, vitals_hit=vitals_hit, vitals=vitals,
             disconnect=list(DISCONNECT_RX.fullmatch(disconnect).groups()) if disconnect else None)
    if not 5 <= S['agree_s'] <= 120:
        raise ValueError('MULESAM_AGREE_S: 5..120 s')
    if not 2 <= S['spread_m'] <= 60:
        raise ValueError('MULESAM_SPREAD_M: 2..60 m')
    return S


def places(S):
    """The stage's places in the game's axes (x east, y north, z up): both porters start at the job's start, s0 walks 40 m
    east into the trap's area (radius 12), the trap makes its MULEs 15 m beyond it."""
    x, y, z = S['at']
    at = lambda dx, dy: [x + dx, y + dy, z]
    cx, cy, cz = S['camp_at']
    camp = lambda dx: [cx + dx, cy, cz]
    return dict(start0=at(0, 0), start1=at(-6, 0), area=at(40, 0), mules=at(55, 0),
                camp0=camp(-CAMP_SIDE_M), camp1=camp(CAMP_SIDE_M), camp_away=camp(CAMP_AWAY_M),
                camp_return=camp(-CAMP_RETURN_M))   # the excursion point is computed live from the camp's members


def job_doc(stage, S):
    """The stage's job: one stage kept 30 minutes, one spawn trap set off by entering area a1."""
    P, R = places(S), ROLES[stage]
    options = dict(games='all', owner='trigger', sync='authority')
    trap = dict(id='t1', when=dict(enter='a1'), do=[CT.spawn(S['kind'], R['count'], P['mules'], 'roam', options)])
    return dict(format=3, name='Kit mule authority ' + stage.replace('_', ' '), text='The kit smoke mulesam: ' + stage + '.',
                modes=['coop'], team=dict(min=2, max=8), start=dict(at=CT.presence(P['start0']), radius=15, countdown=True),
                areas=[dict(id='a1', circle=dict(at=CT.presence(P['area']), radius=12))],
                stages=[dict(id='s1', objectives=[dict(survive=dict(seconds=1800))])], triggers=[trap])


def script(stage, S):
    """The stage's commands, in order, as (who, file, line) with who s0, s1, both or read. {K0} {K1}: the tag each copy's glue gave
    the trap; {NEAR} {FAR}: where the near and the far Sam go (x y z), {NEAR2} {FAR2} the switch's second placing, {A0} {A1} the
    spread's. The live run sends exactly these (tests check it); --dry prints them."""
    P, job, R = places(S), JOBS.get(stage), ROLES.get(stage)
    parts = dict(prelude=[('both', 'puppet.job', 'unload'), ('both', 'puppet.cargo', 'mreset 60'), ('both', 'puppet.ride', 'on'),
                          ('s0', 'puppet.ride', 'goto ' + CT.words(P['start0'])), ('s1', 'puppet.ride', 'goto ' + CT.words(P['start1'])),
                          ('both', 'puppet.job', f'load {job} coop'), ('s0', 'puppet.job', 'go')],
                 fire=[('s0', 'puppet.ride', 'goto ' + CT.words(P['area']))],
                 reads=[('read', 'puppet.cargo', 'authority tag {K}'), ('read', 'puppet.cargo', 'spawnmembers tag {K}'),
                        ('read', 'puppet.cargo', 'porterstate')],
                 end=[('both', 'puppet.job', 'abandon'), ('both', 'puppet.job', 'unload')])
    if stage == 'camp':
        return dict(prelude=[('both', 'puppet.job', 'unload'), ('both', 'puppet.ride', 'on')],
                    place=[('s0', 'puppet.ride', 'goto ' + CT.words(P['camp0'])), ('s1', 'puppet.ride', 'goto ' + CT.words(P['camp1']))],
                    act=[('s1', 'puppet.ride', 'goto ' + CT.words(P['camp_away']))],
                    reenter=[('s1', 'puppet.ride', 'goto ' + CT.words(P['camp_return']))] if S['camp_return'] else [],
                    end=[('both', 'puppet.job', 'unload')],
                    reads=[('read', 'puppet.cargo', WORLD_VERB), ('read', 'puppet.cargo', 'porterstate')])
    near, far = R['near'], R['far']
    if stage == 'spread':
        parts['place'] = [('s0', 'puppet.ride', 'goto {A0}'), ('s1', 'puppet.ride', 'goto {A1}')]
        return parts
    parts['place'] = [(f's{near}', 'puppet.ride', 'goto {NEAR}'), (f's{far}', 'puppet.ride', 'goto {FAR}')]
    parts['reads'] += [('read', 'puppet.cargo', 'animvars')]
    if stage == 'switch':
        parts['act'] = [('s1', 'puppet.ride', 'goto {NEAR2}'), ('s0', 'puppet.ride', 'goto {FAR2}')]
    if stage in ('threat', 'hit'):
        args = S['hit_threat'] if stage == 'threat' else S['hit_ko']
        parts['act'] = [('s1', 'puppet.cargo', f'{HIT_VERB} tag {{K1}} member 0 {args}')]
    if stage in ('vitals', 'vitalslost'):   # the authority is pinned on s0 while the hit lands (the simulated hit is also a threat: it would hand the member to s1)
        parts['pin'] = [('s0', 'puppet.cargo', 'authority give tag {K0} member 0 {ID0}'), ('s1', 'puppet.cargo', 'authority give tag {K1} member 0 {ID0}')]
        unpin = [('s0', 'puppet.cargo', 'authority give tag {K0} member 0 auto'), ('s1', 'puppet.cargo', 'authority give tag {K1} member 0 auto')]
        parts['act'] = [('s1', 'puppet.cargo', f"{HIT_VERB} tag {{K1}} member 0 {S['vitals_hit']}")]
        parts['restore'] = unpin
        if stage == 'vitalslost':   # the pin is lifted (the member stays with s0, 10 m against 30 m), then the authority's game goes silent toward the relay as a dropped link would; the mute ends by itself and is given back
            parts['unpin'] = unpin
            parts['mute'] = [('s0', 'puppet.cargo', f'authority mute {MUTE_S}')]
            parts['restore'] = unpin + [('s0', 'puppet.cargo', 'authority mute 0')]
    if stage == 'threat':   # the sight rule off while it runs: the MULE does not charge s0 and change the geometry the rule is judged in
        parts['quiet'] = [('both', 'puppet.cargo', 'muleengage off')]
        parts['restore'] = [('both', 'puppet.cargo', 'muleengage on')]
    if stage == 'hit':
        parts['reads'] += [('read', 'puppet.cargo', 'lifestate tag {K}'), ('read', 'puppet.cargo', 'mstate all')]
    if stage == 'unable':
        parts['act'] = [('s0', 'puppet.cargo', UNABLE_VERB)]
        parts['restore'] = [('s0', 'puppet.cargo', ABLE_VERB)]
    if stage == 'lost':
        parts['act'] = [('s1', *S['disconnect'])] if S['disconnect'] else []
    if stage in ('punch', 'swing', 'relay'):
        parts['reads'] += [('read', 'puppet.cargo', 'mulehit stats')]
    if stage == 'relay':   # D2: the host's record queue off (the lab control), the client's ordinary native hit, then a tied one
        parts['act'] = [('s0', 'puppet.cargo', 'mulehit replay off'),
                        ('s0', 'puppet.cargo', 'authority give tag {K0} member 0 {ID0}'),
                        ('s1', 'puppet.cargo', 'authority give tag {K1} member 0 {ID0}')]
        parts['act2'] = [('s1', 'puppet.cargo', f'{HIT_VERB} tag {{K1}} member 0 40 0 0 attack 47')]   # bare hex: the mod's parser refuses 0x without a word
        parts['act3'] = [('s1', 'puppet.cargo', f'{HIT_VERB} tag {{K1}} member 0 0 0 0 attack 1e')]
        parts['restore'] = [('s0', 'puppet.cargo', 'mulehit replay on'),
                            ('s0', 'puppet.cargo', 'authority give tag {K0} member 0 auto'),
                            ('s1', 'puppet.cargo', 'authority give tag {K1} member 0 auto')]
    if stage == 'perceive':   # D3: pin the host's copy awake and keep the client near it; the mod makes the body's stimulus
        parts['act'] = [('s0', 'puppet.cargo', 'authority give tag {K0} member 0 {ID0}'),
                        ('s1', 'puppet.cargo', 'authority give tag {K1} member 0 {ID0}')]
        parts['restore'] = [('s0', 'puppet.cargo', 'authority give tag {K0} member 0 auto'),
                            ('s1', 'puppet.cargo', 'authority give tag {K1} member 0 auto')]
        parts['side'] = [('s1', 'puppet.ride', 'goto {SIDE}')]
        parts['control'] = [('s1', 'puppet.ride', 'goto {FAR}'), ('s0', 'puppet.ride', 'goto {SIDE}')]   # the host's own Sam, the client far
    if stage == 'punch':
        wait = max(0, PUNCH_EVERY_MS - PUNCH_MS - RELEASE_GAP_MS)
        press = MOUSE_PUNCH.get(S['punch_button'], 'press ' + S['punch_button'])
        parts['act'] = [('s1', 'pad', WAKE_NAP), ('s1', 'pad', WAKE), ('s1', 'puppet.ride', 'place {PUNCHAT}'),
                        ('s1', 'pad', f"{press} {PUNCH_MS};wait {wait}")]
        parts['reads'] += [('read', 'reader', 'porter_action')]
    if stage == 'swing':
        pin = [('s0', 'puppet.cargo', 'authority give tag {K0} member 0 {ID0}'), ('s1', 'puppet.cargo', 'authority give tag {K1} member 0 {ID0}')]
        unpin = [('s0', 'puppet.cargo', 'authority give tag {K0} member 0 auto'), ('s1', 'puppet.cargo', 'authority give tag {K1} member 0 auto')]
        parts['act'] = pin + [('s1', 'puppet.cargo', 'godmode off'), ('s1', 'puppet.ride', 'place {BESIDE}')]
        parts['restore'] = unpin + ([('s1', 'puppet.cargo', 'godmode on')] if S['godmode'] == 'on' else [])
    return parts


def flat(parts):
    return [c for k in ('quiet', 'prelude', 'fire', 'place', 'depart', 'reenter', 'pin', 'act', 'unpin', 'mute', 'act2', 'act3', 'side', 'control', 'restore', 'end', 'reads')
            for c in parts.get(k, [])]


COMMON = [('STAGE_reset_clean', 'mreset answered clean in both (soft)'), ('STAGE_ready_both', 'the job loaded and ready in both'),
          ('STAGE_running_both', 'started together: running in both'), ('STAGE_listed_both', 'both copies list the trap\'s members alive')]
ENGAGE_CHECKS = [('engage_authority_agrees', 'authority agrees in both games on the near Sam\'s game: its members mine, the other a puppet, one epoch'),
                 ('engage_near_awake', 'the near Sam\'s copy is awake (mine yes, puppet no, asleep no)'),
                 ('engage_far_asleep', 'the other game\'s copy is a sleeping puppet'),
                 ('engage_copies_within_1_5m', 'the two copies within 1.5 m of each other in every pair read at once for 10 s (at least 8 pairs)'),
                 ('engage_target_hurt', 'the target\'s blood fell or the MULE\'s records show an attack (animvars Posture_Alert / CombatID)'),
                 ('engage_far_blood_kept', 'the far Sam\'s blood did not fall'),
                 ('engage_far_ge_25m', 'LAB RULE: the far Sam at least 25 m from the member in his own game, every read')]
CHECKS = {   # stage: [(check, what it judges)]; the plan prints them, the run makes every one (tests check both)
    'switch': [('switch_start_agrees', 'before: authority agrees on s0 (near 8 m), s1 40 m'),
               ('switch_authority_in_4s', 'after s1 is put 6 m away and s0 40 m: both games agree on s1 within 4 s, plus 8 s while the enemy attacks (mine / puppet asleep, one epoch)'),
               ('switch_epoch_up', 'the agreed epoch is higher than before'), ('switch_woken_attacks', 'the woken copy shows an attack within 10 s (animvars)'),
               ('switch_pose_follows', 'enemypose.py: s0\'s puppet within 6 degrees (median) of s1\'s copy over 10 s'),
               ('switch_far_ge_25m', 'LAB RULE: the Sam not targeted (s1, then s0) at least 25 m from the member, every read')],
    'threat': [('threat_start_agrees', 'before: authority on s0 (10 m), s1 30 m'), ('threat_hit_answered', 'the mod answers the hit verb (else the stage is skipped)'),
               ('threat_authority_in_2s', 'after s1\'s hit on its puppet: both games\' rows agree on s1, and within 2 s of the command by the games\' own lines (s1\'s threat claim and s0 hearing it, watched in the logs; the reads\' time when a line is missing)'),
               ('threat_damage_carried', 's1\'s woken copy starts from s0\'s copy\'s life (within 1% of full), not back to full'),
               ('threat_far_ge_25m', 'LAB RULE: s1 at least 25 m from the member before the hit')],
    'hit': [('hit_start_agrees', 'before: authority on s0 (10 m), s1 30 m'), ('hit_answered', 'the mod answers the hit verb (else the stage is skipped)'),
            ('hit_authority_down_in_2s', 'after s1\'s knock-out hit: the authority\'s copy (s0) reads down within 2 s'),
            ('hit_condition_same', 'both copies read down with the same condition'), ('hit_beaten_one_both', 'both games count one group beaten (mstate)'),
            ('hit_far_ge_25m', 'LAB RULE: s1 at least 25 m from the member before the hit')],
    'vitals': [('vitals_start_agrees', 'before: authority on s0 (10 m), s1 30 m'), ('vitals_hit_answered', 'the mod answers the hit verb (else the stage is skipped)'),
               ('vitals_hurt', 'the authority\'s copy (s0) lost life or stamina to s1\'s hit (its row below full)'),
               ('vitals_same_in_3s', 'within 3 s of the hit s1\'s puppet copy shows the same life and stamina as s0\'s (within 2% of full)'),
               ('vitals_same_while_fought', 'for 10 s both copies read together stay within 2% of full in at least 90% of the reads (at least 8 pairs)'),
               ('vitals_far_ge_25m', 'LAB RULE: s1 at least 25 m from the member before the hit')],
    'vitalslost': [('vitalslost_start_agrees', 'before: authority on s0 (10 m), s1 30 m'), ('vitalslost_hit_answered', 'the mod answers the hit verb (else the stage is skipped)'),
                   ('vitalslost_hurt', 'the authority\'s copy (s0) lost life or stamina to s1\'s hit before its game goes silent'),
                   ('vitalslost_mute_answered', 'the mod answers `authority mute` (else the stage is skipped)'),
                   ('vitalslost_s1_takes_in_8s', 'with s0\'s game silent s1 holds the member (mine yes) within 8 s'),
                   ('vitalslost_damage_kept', 's1\'s copy keeps the authority\'s life and stamina (within 2% of full of the last agreed read, below full): not back to full'),
                   ('vitalslost_far_ge_25m', 'LAB RULE: s1 at least 25 m from the member before the hit')],
    'spread': [('spread_split', 'after 15 s each Sam has at least one member'), ('spread_handovers_max_6', 'no member changed hands more than 6 times in 30 s'),
               ('spread_no_double_claim', 'no member claimed by both games for more than 1 s'),
               ('spread_polled', 'the authority reads were close enough (90th percentile gap <= 0.75 s) to resolve that second'),
               ('spread_porters_apart', 'the two porters stood MULESAM_SPREAD_M apart within 1.5 m of it (PORTER state)')],
    'unable': [('unable_start_agrees', 'before: authority on s0 (8 m), s1 40 m (inside 80 m)'), ('unable_answered', 'the mod answers the able verb (else the stage is skipped)'),
               ('unable_pass_in_4s', 'after s0 is made unable: both games agree on s1 within 4 s'),
               ('unable_far_ge_25m', 'LAB RULE: s1 at least 25 m from the member')],
    'lost': [('lost_start_agrees', 'before: authority on s1 (8 m), s0 40 m'), ('lost_verb_set', 'MULESAM_DISCONNECT names a verb (else the stage is skipped)'),
             ('lost_s0_takes_all_in_5s', 'after s1 leaves: every member mine in s0 within 5 s'),
             ('lost_far_ge_25m', 'LAB RULE: s0 at least 25 m from the member')],
}
CHECKS.update({
    'punch': [('punch_installed_both', 'both copies answer `mulehit stats` with MULEHIT installed yes (else the stage is skipped)'),
              ('punch_s0_fighting', 'before: s0\'s authority row says engaged fighting (the MULE fights s0)'),
              ('punch_s1_standing', 'before the presses s1\'s porter is not resting (action flags TAKE_A_BREAK* clear; woken with W if he was)'),
              ('punch_presses_sent', 'every press was sent (12 x the pad script) and every pad script finished'),
              ('punch_s1_struck', 's1\'s porter ran a melee combo (action flag COMBO_* read after a press): the press is Sam\'s strike'),
              ('punch_s1_captured_grew', 'MULEHIT captured grew in s1\'s game'), ('punch_s0_replayed_grew', 'MULEHIT replayed grew in s0\'s game'),
              ('punch_replayed_from_s1', 'an ENEMYHIT replayed line in s0\'s log is from s1\'s player id'),
              ('punch_member_hurt', 'the authority\'s copy (each read\'s `mine yes` row, within one owner and epoch) lost life or stamina or is no longer up, or an ENEMYHIT settled fall'),
              ('punch_s1_copy_not_early', 'the life of s1\'s own copy did not fall before s0\'s'),
              ('punch_threat_s1_both', 'threat_p<s1> above 0 in both games\' rows')],
    'swing': [('swing_installed_both', 'both copies answer `mulehit stats` with MULEHIT installed yes (else the stage is skipped)'),
              ('swing_s0_fighting', 'before: s0\'s authority row says engaged fighting (at 2 m)'),
              ('swing_authority_stays_s0', 'for 20 s with s1 1.5 m beside the MULE the authority is s0 in both games (pinned on s0)'),
              ('swing_s1_blood_kept', 'with godmode off in s1 (the mod said so) s1\'s blood did not fall'),
              ('swing_swings_cut_or_not_hurt', 'swings_cut grew in s1\'s game, or (godmode off) nothing hurt s1')],
    'relay': [('relay_authority_pinned', 'both games pin the host (s0, player 201) as the member\'s authority: its row is mine with pin 201'),
              ('relay_client_copy_frozen', 'the client game\'s copy (a mine no puppet) reads frozen yes: the game\'s own Occupied message holds it (D1)'),
              ('relay_separation_ge_150m_every_read', 'LAB RULE: the client (s1) and the host (s0) at least 150 m apart, from both porters\' own PORTER places, every read'),
              ('relay_far_ge_25m', 'LAB RULE: the host (the Sam not fighting here) at least 25 m from the member'),
              ('relay_native_answered', 'the host applied the client\'s ordinary native hit through the D2 DamageInfo path while `mulehit replay off`: an ENEMYHIT damageapply line from the client'),
              ('relay_native_attributed', 'that line names a nonzero attacker actor id, and it is not the host\'s own porter (the `local` id)'),
              ('relay_native_member_hurt', 'the host\'s awake copy lost the life the client\'s hit carried (its authority row\'s life fell or an ENEMYHIT applied line)'),
              ('relay_restrain_applied', 'the client\'s bola hit filled the host copy\'s tie gauge (ENEMYHIT restrain tie gauge X -> Y) and mulehit stats restrain_applied grew')],
    'perceive': [('perceive_authority_pinned', 'both games pin the host (s0, player 201) as the member\'s authority: its row is mine with pin 201'),
                 ('perceive_client_copy_frozen', 'the client game\'s copy (a mine no puppet) reads frozen yes: the game\'s own Occupied message holds it (D1)'),
                 ('perceive_separation_ge_150m_every_read', 'LAB RULE: the client (s1) and the host (s0) at least 150 m apart, from both porters\' own PORTER places, every read'),
                 ('perceive_far_ge_25m', 'LAB RULE: the host (the Sam not near the enemy) at least 25 m from the member while the client is near (it is 160 m)'),
                 ('perceive_resource_everlasting', 'the host\'s own visual stimulus resource reads life -1 (the game\'s remove takes only an everlasting node)'),
                 ('perceive_stimulus_made', 'the host made at least one stimulus for the client\'s drawn body (PERCEIVE stimuli made >= 1)'),
                 ('perceive_far_body_in_player_channel', 'the game\'s player channel holds a record attributed to the client body (player 202), read while the body was held: the enemy\'s sensor sees it'),
                 ('perceive_far_body_stimulus_has_player_id', 'that record\'s raw GameActorID is a player id, not the create\'s "no actor"')],
    'camp': [('camp_probe_answered', 'both copies answer worldmules with a WORLDMULE line (else the stage is skipped)'),
             ('camp_listed_both', 'at least one key is listed in both'),
             ('camp_same_player_in_10s', 'every key listed in both has the same player in both within 10 s'),
             ('camp_copies_within_2m_15s', 'each key\'s two copies within 2 m in every calm pair read at once for 15 s (a fighting camp moves them; skipped when too few calm pairs)'),
             ('camp_holders_by_nearness', 'in calm pairs, members 8 m nearer one Sam are that Sam\'s (mine there, not in the other game)'),
             ('camp_none_asleep_in_both', 'no key asleep in both games in any pair'),
             ('camp_followed_puppets_frozen', 'a copy another game holds is a sleeping puppet here AND held by the game\'s own Occupied message (frozen yes); a puppet not frozen for a second on end fails'),
             ('camp_puppets_released_on_leave', 'after s1 goes 400 m away the puppets it followed are released: no frozen copy in its list, though one was frozen during the window'),
             ('camp_alert_gate_logged', 'while the camp fought, the camp gate named the alert hold (a member in caution or alert) instead of handing it to a nearer Sam'),
             ('camp_leave_in_8s', 'after s1 goes 400 m away: within 8 s every member is s0\'s or native in s0\'s game and none is asleep in s1\'s')],
})
CAMP_RETURN_CHECK = ('camp_reentered_unchanged_epoch',
                     's1 returns and follows a host-held camp member at its unchanged epoch in two consecutive reads')
for _slot in (0, 1):
    CHECKS[f'engage_s{_slot}'] = [(n.replace('engage_', f'engage_s{_slot}_', 1), w) for n, w in ENGAGE_CHECKS]


def plan(env=os.environ):
    """--dry: every stage's job, commands and checks; no session, game or Windows."""
    try:
        S = settings(env)
    except ValueError as e:
        return dict(mulesam=dict(settings_error=str(e)))
    out = dict(settings=dict(S), places=places(S), roles=ROLES, hit_verb=HIT_VERB, unable_verb=UNABLE_VERB, lab_far_min_m=LAB_FAR_MIN_M,
               every_stage=[f'{n}: {what}' for n, what in COMMON], stages={})
    for stage in STAGES:
        out['stages'][stage] = dict(selected=stage in S['stages'], job=JOBS[stage] + '.dsjob.json' if stage in JOBS else None,
                                    document=job_doc(stage, S) if stage in JOBS else None,
                                    commands=[f'{who}: {file} {line}' for who, file, line in flat(script(stage, S))],
                                    checks=[f'{n}: {what}' for n, what in CHECKS[stage]])
    if S['camp_return']:
        out['stages']['camp']['checks'].append('%s: %s' % CAMP_RETURN_CHECK)
    return dict(mulesam=out)


# -- reading the copies' lines (game-free); the shared readers are convoytraps' ----------------------------------------------
PORTER_RX = re.compile(r'^(?:\d+ \d+ [0-9a-fA-F]+ )?PORTER (\{.*\})\s*$', re.M)
ANIMVAR_RX = re.compile(r'^(?:\d+ \d+ [0-9a-fA-F]+ )?ANIMVARS m(\d+) (\d+) (\S+) f=(\S+) b=(\d+)\s*$', re.M)
ANIMVARS_END = r'^(?:\d+ \d+ [0-9a-fA-F]+ )?ANIMVARS (?:row=end|no live|refused|group \d+ member \d+ no animation)'


def porter_state(text):
    """The last `PORTER {json}` line: dict(position [x, y, z] or None, blood current or None, alive), or None without one."""
    last = None
    for m in PORTER_RX.finditer(text):
        try:
            last = json.loads(m.group(1))
        except ValueError:
            continue
    if not isinstance(last, dict):
        return None
    pos = last.get('position')
    pos = pos if isinstance(pos, list) and len(pos) == 3 and all(isinstance(v, (int, float)) for v in pos) else None
    blood = last.get('blood')
    cur = blood.get('current') if isinstance(blood, dict) else None
    return dict(position=pos, blood=cur if isinstance(cur, (int, float)) else None, alive=last.get('alive'))


def attack_vars(text):
    """The names of ATTACK_VARS nonzero in an `animvars` answer (f or b), sorted: the MULE is alert or fighting."""
    names = set()
    for m in ANIMVAR_RX.finditer(text):
        name, f, b = m.group(3), CT.num(m.group(4)), int(m.group(5))
        if name in ATTACK_VARS and (b or (f is not None and abs(f) > 1e-6)):
            names.add(name)
    return sorted(names)


def kv_rows(text, prefix, row):
    """The `PREFIX row=ROW key=value ...` lines of an answer as dicts (lifestate, mstate)."""
    out = []
    for line in text.splitlines():
        words = line.split()
        if len(words) > 1 and words[0] == prefix and 'row=' + row in words:
            out.append(dict(w.split('=', 1) for w in words[1:] if '=' in w))
    return out


def life_of(text):
    """The life state (standing, down, dead, removed, unknown) of the first member row of a `lifestate` answer, or None."""
    rows = kv_rows(text, 'LIFESTATE', 'member')
    return rows[0].get('life') if rows else None


def beaten_count(rows, tag):
    """Groups of the trap read beaten in an MSTATE row list (the `beaten` column summed), None without a group of it."""
    g = CT.groups(rows, tag)
    return sum(int(CT.num(r.get('beaten')) or 0) for r in g) if g else None


def verb_answer(text, word):
    """Whether the mod answered a lab verb: its answer line starts with WORD (`ENEMYHIT`, `AUTHORITY able`); a line that says
    unknown or usage, or no line, is an unbuilt verb. dict(answered, line, why)."""
    lines = [l for l in text.splitlines() if re.match(r'^(?:\d+ \d+ [0-9a-fA-F]+ )?' + re.escape(word) + r'\b', l)]
    if not lines:
        return dict(answered=False, line=None, why='no answer line')
    bad = re.search(r'unknown|usage|unrecognis|not a command', lines[-1], re.I)
    return dict(answered=not bad, line=lines[-1][:200], why='the mod says unknown or usage' if bad else None)


def agreement(rows0, rows1, near, members):
    """Both games' `authority` rows on the near Sam's game: its members mine and awake, the other game's puppets asleep, every
    member in both with one epoch. dict(ok, near_mine, near_awake, far_puppet, far_asleep, epoch_same, epoch)."""
    out = dict(ok=False, near_mine=False, near_awake=False, far_puppet=False, far_asleep=False, epoch_same=False, epoch=None)
    rows = (rows0 or [], rows1 or [])
    bn, bf = ({r['member']: r for r in rs} for rs in (rows[near], rows[1 - near]))
    if len(bn) < members or set(bn) != set(bf):
        return out
    out['near_mine'] = all(r.get('mine') is True for r in bn.values())
    out['near_awake'] = all(r.get('puppet') is not True and r.get('asleep') is not True for r in bn.values())
    out['far_puppet'] = all(r.get('mine') is False and r.get('puppet') is True for r in bf.values())
    out['far_asleep'] = all(r.get('asleep') is True for r in bf.values())
    out['epoch_same'] = all(bn[m].get('epoch') is not None and bn[m].get('epoch') == bf[m].get('epoch') for m in bn)
    epochs = [r['epoch'] for r in bn.values() if r.get('epoch') is not None]
    out['epoch'] = min(epochs) if epochs else None
    out['ok'] = all(out[k] for k in ('near_mine', 'near_awake', 'far_puppet', 'far_asleep', 'epoch_same'))
    return out


def mine_counts(rows0, rows1):
    """How many members each game says are its own: (s0's, s1's)."""
    return tuple(sum(1 for r in rs or [] if r.get('mine') is True) for rs in (rows0, rows1))


def all_mine(rows, members):
    return len(rows or []) >= members and all(r.get('mine') is True for r in rows)


def series_of(rows, at):
    """One read as a series element: (time, {member: (mine, epoch)})."""
    return (at, {r['member']: (r.get('mine') is True, r.get('epoch')) for r in rows or []})


def double_claim_s(series0, series1):
    """The longest time (s) one member was `mine` in both games at once, sample and hold between reads: each series is
    [(time, {member: (mine, epoch)})] in time order."""
    times = sorted({t for t, _ in series0} | {t for t, _ in series1})
    cur, idx, run, best = [{}, {}], [0, 0], {}, 0.0
    for i, t in enumerate(times[:-1]):
        for s, series in enumerate((series0, series1)):
            while idx[s] < len(series) and series[idx[s]][0] <= t:
                cur[s] = series[idx[s]][1]; idx[s] += 1
        for m in set(cur[0]) | set(cur[1]):
            if cur[0].get(m, (False,))[0] and cur[1].get(m, (False,))[0]:
                run[m] = run.get(m, 0.0) + times[i + 1] - t
                best = max(best, run[m])
            else:
                run[m] = 0.0
    return round(best, 3)


def handovers(series0, series1):
    """Per member the epochs it climbed over the window (the highest epoch either game read less the lowest): {member: n}."""
    seen = {}
    for series in (series0, series1):
        for _, members in series:
            for m, (_, epoch) in members.items():
                if epoch is not None:
                    seen.setdefault(m, []).append(epoch)
    return {m: max(e) - min(e) for m, e in seen.items()}


def poll_quality(times):
    """The reads' times (s): dict(n, hz, p90_gap_s, max_gap_s)."""
    ts = sorted(times)
    gaps = sorted(b - a for a, b in zip(ts, ts[1:]))
    if not gaps:
        return dict(n=len(ts), hz=None, p90_gap_s=None, max_gap_s=None)
    p90 = gaps[min(len(gaps) - 1, math.ceil(.9 * len(gaps)) - 1)]
    return dict(n=len(ts), hz=round((len(ts) - 1) / max(1e-9, ts[-1] - ts[0]), 2), p90_gap_s=round(p90, 3), max_gap_s=round(gaps[-1], 3))


def far_ok(distances):
    """LAB RULE: at least one distance was read and every one is at least LAB_FAR_MIN_M."""
    ds = [d for d in distances if d is not None]
    return bool(ds) and len(ds) == len(distances) and min(ds) >= LAB_FAR_MIN_M


def copies_verdict(pairs):
    """pairs: [(a place, b place)] read at once (flat metres): at least COPY_MIN_PAIRS, every one within COPY_M."""
    ds = [CT.flat_m(a, b) for a, b in pairs]
    return dict(ok=len(ds) >= COPY_MIN_PAIRS and max(ds) <= COPY_M, pairs=len(ds), max_m=round(max(ds), 2) if ds else None,
                median_m=round(sorted(ds)[len(ds) // 2], 2) if ds else None)


def blood_fell(before, after):
    return before is not None and after is not None and after < before - 1e-6


def centroid(points):
    return [sum(p[i] for p in points) / len(points) for i in range(3)] if points else None


# -- native hits, replays and the world's camp (game-free readers) -----------------------------------------------------------
PFX = r'^(?:\d+ \d+ [0-9a-fA-F]+ )?'
MULEHIT_RX = re.compile(PFX + r'MULEHIT installed (yes|no)\b(.*)$', re.M)
MULEHIT_LAST_RX = re.compile(PFX + r'MULEHIT last (.*)$', re.M)
REPLAYED_RX = re.compile(PFX + r'ENEMYHIT replayed key (0x[0-9a-fA-F]+) from (\d+) seq (\d+) attack 0x([0-9a-fA-F]+)(?: joint (-?\d+))?'
                         r'(?: life (-?[\d.]+) stamina (-?[\d.]+))?', re.M)
SETTLED_RX = re.compile(PFX + r'ENEMYHIT settled key (0x[0-9a-fA-F]+) after ([\d.]+) ms life (-?[\d.]+) -> (-?[\d.]+) of (-?[\d.]+) '
                        r'stamina (-?[\d.]+) -> (-?[\d.]+) of (-?[\d.]+) cond (\S+)', re.M)
GODMODE_OFF_RX = re.compile(PFX + r'GODMODE off\b', re.M)
PLAYER_RX = re.compile(PFX + r'AUTHORITY \d+ member\(s\), this game player (\d+)', re.M)
WORLD_RX = re.compile(PFX + r'WORLDMULE key (0x[0-9a-fA-F]+)(.*)$', re.M)
PAD_DONE = 'PAD script finished'


def mulehit_stats(text):
    """The last `MULEHIT installed yes|no [why: ..] watched N builds N captured N rejected N passed N foreign N duplicates N mine N
    swings_cut N replayed N ...` line as dict(installed, why, counters {name: int}, last [the `MULEHIT last` lines]), or None."""
    last = None
    for m in MULEHIT_RX.finditer(text):
        last = m
    if last is None:
        return None
    rest = last.group(2)
    why = rest.split('why:', 1)[1].split(' watched ')[0].strip() if 'why:' in rest else None
    tail = rest.split(' watched ', 1)
    pairs = re.findall(r'([a-z_]+) (\d+)', 'watched ' + tail[1]) if len(tail) == 2 else []
    return dict(installed=last.group(1) == 'yes', why=why, counters={k: int(v) for k, v in pairs},
                last=[m.group(1)[:200] for m in MULEHIT_LAST_RX.finditer(text)][-6:])


def counter_grew(before, after, name):
    """The counter `name` of two mulehit_stats answers went up (False when either is missing)."""
    if not before or not after:
        return False
    a, b = before['counters'].get(name), after['counters'].get(name)
    return a is not None and b is not None and b > a


def replayed_lines(text):
    """The `ENEMYHIT replayed key 0x.. from P seq N attack 0x.. [joint J life L stamina S]` lines as dicts."""
    return [dict(key=m.group(1), source=int(m.group(2)), seq=int(m.group(3)), attack=m.group(4),
                 life=CT.num(m.group(6)), stamina=CT.num(m.group(7))) for m in REPLAYED_RX.finditer(text)]


def settled_lines(text):
    """The `ENEMYHIT settled key 0x.. after N ms life a -> b of F stamina a -> b of F cond C` lines as dicts."""
    return [dict(key=m.group(1), after_ms=float(m.group(2)), life=(float(m.group(3)), float(m.group(4))), full=float(m.group(5)),
                 stamina=(float(m.group(6)), float(m.group(7))), cond=m.group(9)) for m in SETTLED_RX.finditer(text)]


def settled_hurt(settles):
    """Some settled line shows life or stamina down, or a condition other than up."""
    return any(x['life'][1] < x['life'][0] - 1e-6 or x['stamina'][1] < x['stamina'][0] - 1e-6 or x['cond'] != 'up' for x in settles)


PERCEIVE_RESOURCE_RX = re.compile(r'^PERCEIVE resource (\d+) life (-?[0-9.]+) pool count at start (-?\d+)', re.M)
PERCEIVE_STIM_RX = re.compile(r'^PERCEIVE stimuli .*?\bmade (\d+)\b.*?\bbucket (\d+) self (\d+)((?: r\d+ p\d+@-?\d+dm id\d+)*)', re.M)
PERCEIVE_LINE = re.compile(r'^PERCEIVE ', re.M)
NO_ACTOR = 0x1FFFFF


def perceive_bucket(line):
    """The player channel the last sensor call read from a PERCEIVE stimuli line: dict(count, self, records=[{player, dm, id}]).
    None when the line has no bucket readout (the apply or pick key is off, or an older build)."""
    m = PERCEIVE_STIM_RX.search(line or '')
    if not m:
        return None
    recs = [dict(player=int(r.group(2)), dm=int(r.group(3)), id=int(r.group(4)))
            for r in re.finditer(r' r(\d+) p(\d+)@(-?\d+)dm id(\d+)', m.group(4) or '')]
    return dict(count=int(m.group(2)), self=int(m.group(3)), records=recs)


def perceive_picks(text, missing=0):
    """The sensor's count of player-channel reads with a record, from the newest counters line of TEXT (MISSING without one)."""
    found = re.findall(r'^PERCEIVE stimuli .*?\bpicks (\d+)', text or '', re.M)
    return int(found[-1]) if found else missing


def perceive_lines(text):
    """The mod's PERCEIVE lines (the resource once, then the counters every 10 s while a stimulus exists or is planned)."""
    return [l for l in (text or '').splitlines() if l.startswith('PERCEIVE ')]


DAMAGEAPPLY_RX = re.compile(r'^ENEMYHIT damageapply key 0x([0-9a-fA-F]+) from (\d+) seq (\d+) attack 0x([0-9a-fA-F]+) amount (-?[0-9.]+) '
                            r'serial 0x([0-9a-fA-F]+)(?: attacker 0x([0-9a-fA-F]+))? local 0x([0-9a-fA-F]+)', re.M)
RESTRAIN_RX = re.compile(r'^ENEMYHIT restrain key 0x([0-9a-fA-F]+): tie gauge (-?[0-9.]+) -> (-?[0-9.]+)', re.M)


def damageapply_lines(text):
    """The host's `ENEMYHIT damageapply` receipts of the D2 path: dict(source, seq, attack, amount, serial, attacker (None when the
    sender's body is not shown), local)."""
    return [dict(key=m.group(1), source=int(m.group(2)), seq=int(m.group(3)), attack=int(m.group(4), 16), amount=float(m.group(5)),
                 serial=m.group(6), attacker=(int(m.group(7), 16) if m.group(7) else None), local=int(m.group(8), 16))
            for m in DAMAGEAPPLY_RX.finditer(text)]


def restrain_lines(text):
    """The host's `ENEMYHIT restrain ... tie gauge a -> b` receipts: dict(key, before, after)."""
    return [dict(key=m.group(1), before=float(m.group(2)), after=float(m.group(3))) for m in RESTRAIN_RX.finditer(text)]


def row_life(row):
    """The copy's life of an `authority` row (`life 90.0/100`), or None."""
    v = (row or {}).get('life')
    return CT.num(str(v).split('/')[0]) if v is not None else None


def row_stamina(row):
    """The copy's stamina of an `authority` row (`stamina 1050.00/1500.00`, mods since 2026-12-08), or None."""
    v = (row or {}).get('stamina')
    return CT.num(str(v).split('/')[0]) if v is not None else None


def handover_lines(log0, log1):
    """Whether the games' own lines after a threat hit say the hand-over is done: s1's claim (`this game takes it
    (threat`) and s0 hearing it (`player P took it`). The mod log carries no clock, so the threat stage watches for them
    (a log read is cheap, every ASK_STEP_S) and takes the time it saw both; the rows' reads add 0.1-0.5 s per game."""
    pfx = r'^(?:\d+ \d+ [0-9a-fA-F]+ )?AUTHORITY '
    return bool(re.search(pfx + r'group \d+ \S+ member 0: this game takes it \(threat', log1, re.M)
                and re.search(pfx + r'member 0 of trap tag \d+: player \d+ took it', log0, re.M))


def owner_sample(rows0, rows1, member=0):
    """The member's row of the game that says it is the authority (`mine yes`) in one read of both games: dict(slot, epoch,
    life, stamina, cond), None when neither game (or both: a hand-over in flight) says mine."""
    rs = [next((r for r in rows or [] if r.get('member') == member), None) for rows in (rows0, rows1)]
    mine = [s for s in (0, 1) if rs[s] and rs[s].get('mine') is True]
    if len(mine) != 1:
        return None
    r = rs[mine[0]]
    return dict(slot=mine[0], epoch=r.get('epoch'), life=row_life(r), stamina=row_stamina(r), cond=r.get('cond'))


def owner_hurt(samples):
    """The authority's copy was hurt: within one owner and epoch (a hand-over wakes another copy, whose pools are its own) a
    later read shows less life or stamina than that owner's first, or any owner read is not up. dict(ok, by, at)."""
    first = {}
    for i, s in enumerate(x for x in samples if x):
        if s['cond'] not in (None, 'up'):
            return dict(ok=True, by='cond ' + str(s['cond']), at=i, slot=s['slot'])
        k = (s['slot'], s['epoch'])
        if k not in first:
            first[k] = s; continue
        f = first[k]
        for what in ('life', 'stamina'):
            if f[what] is not None and s[what] is not None and s[what] < f[what] - 1e-3:
                return dict(ok=True, by=f'{what} {f[what]:g} -> {s[what]:g}', at=i, slot=s['slot'])
    return dict(ok=False, by=None, at=None, slot=None)


def player_of(text, fallback):
    """This game's player id from an `authority` answer's summary line, else FALLBACK."""
    last = None
    for m in PLAYER_RX.finditer(text):
        last = int(m.group(1))
    return last if last is not None else fallback


def threat_max(rows, player):
    """The largest threat_p<player> of the rows' members, 0.0 when none."""
    return max([CT.num(r.get(f'threat_p{player}')) or 0.0 for r in rows or []] or [0.0])


def first_fall(series, base=None):
    """The index of the first value below BASE (default: the first value) in a list of lives (None entries skipped), or None."""
    base = base if base is not None else next((v for v in series if v is not None), None)
    for i, v in enumerate(series):
        if base is not None and v is not None and v < base - 1e-6:
            return i
    return None


def own_fall_not_early(lives0, lives1, base0=None, base1=None):
    """lives0 (the authority's copy) and lives1 (the puppet's copy) read at once: the puppet's copy did not fall before the
    authority's did (the same read is fine); a puppet that never fell passes. base: the life before the first press."""
    f1 = first_fall(lives1, base1)
    if f1 is None:
        return True
    f0 = first_fall(lives0, base0)
    return f0 is not None and f0 <= f1


def fighting(rows, member=0):
    return any(r.get('member') == member and r.get('engaged') == 'fighting' for r in rows or [])


def heading_deg(frm, to):
    """The heading (degrees, 0 = +x, 90 = +y, game axes) of a Sam at FROM facing TO, in [0, 360)."""
    return round(math.degrees(math.atan2(to[1] - frm[1], to[0] - frm[0])) % 360.0, 1)


def punch_place(member, from_pos, metres):
    """Where s1 is put to punch: METRES from the member on the side FROM_POS is (east when unknown or on top of it), at the
    member's height, facing it: [x, y, z, heading]."""
    dx, dy = (from_pos[0] - member[0], from_pos[1] - member[1]) if from_pos else (1.0, 0.0)
    n = math.hypot(dx, dy)
    dx, dy = (dx / n, dy / n) if n > 0.01 else (1.0, 0.0)
    at = [member[0] + dx * metres, member[1] + dy * metres, member[2]]
    return at + [heading_deg(at, member)]


def beside_place(member, fight_from, metres):
    """Where s1 stands beside the MULE: METRES from it at a right angle to the line to the fighting Sam, facing it."""
    dx, dy = fight_from[0] - member[0], fight_from[1] - member[1]
    n = math.hypot(dx, dy) or 1.0
    at = [member[0] - dy / n * metres, member[1] + dx / n * metres, member[2]]
    return at + [heading_deg(at, member)]


def worldmule_rows(text):
    """The `WORLDMULE key 0xK player P|- epoch E mine yes|no asleep yes|no native yes|no at X Y Z` lines as {key: dict(player, epoch,
    mine, asleep, native, at)} (a later line of a key replaces an earlier one)."""
    out = {}
    for m in WORLD_RX.finditer(text):
        words, row, i = m.group(2).split(), {}, 0
        while i < len(words):
            w = words[i]
            if w == 'at' and i + 3 < len(words) + 0 and all(CT.num(x) is not None for x in words[i + 1:i + 4]):
                row['at'] = [float(x) for x in words[i + 1:i + 4]]; i += 4
            elif i + 1 < len(words):
                v = words[i + 1]
                row[w] = True if v == 'yes' else False if v == 'no' else None if v == '-' else int(v) if re.fullmatch(r'-?\d+', v) else v
                i += 2
            else:
                i += 1
        out[m.group(1).lower()] = dict(player=row.get('player'), epoch=row.get('epoch'), mine=row.get('mine'), asleep=row.get('asleep'),
                                       native=row.get('native'), at=row.get('at'), heard_ms=row.get('heard_ms'), engaged=row.get('engaged'),
                                       puppet=row.get('puppet'), frozen=row.get('frozen'))
    return out


def world_same_player(rows0, rows1):
    """Keys in both: dict(ok, shared, differing). ok: at least one shared key, every one with a player and the same in both."""
    shared = sorted(set(rows0) & set(rows1))
    differing = [k for k in shared if rows0[k]['player'] is None or rows0[k]['player'] != rows1[k]['player']]
    return dict(ok=bool(shared) and not differing, shared=shared, differing=differing)


def world_copy_max_m(rows0, rows1, skip=()):
    """The largest flat distance (m) between the two copies of a shared key not in skip, None without a shared key with places."""
    ds = [CT.flat_m(rows0[k]['at'], rows1[k]['at']) for k in (set(rows0) & set(rows1)) - set(skip) if rows0[k]['at'] and rows1[k]['at']]
    return round(max(ds), 2) if ds else None


def world_double_claim(rows0, rows1):
    """Shared keys both games report as theirs (`mine yes` in both). Live 2026-12-12: a fighting camp's unheld MULEs were
    first claimed by both games at epoch 1, each ran an awake native copy until the id tie-break arrived (AUTHORITY ... took
    it, was ...), and the two copies stood 25-36 m apart. A split, not an asleep puppet left behind: the report records it."""
    return sorted(k for k in set(rows0) & set(rows1) if rows0[k]['mine'] is True and rows1[k]['mine'] is True)


def world_engaged(rows0, rows1):
    """The engaged words both games list (calm|suspicious|fighting) and whether every listed member is calm. A row without
    a word (an older mod, or an unreadable `-`) neither marks a camp calm nor fights it; only a real non-calm word takes a
    sample out of the copy and nearness verdicts (authority_camp.h gateFor holds a hand-over while a camp is alerted)."""
    words = sorted({r['engaged'] for r in list(rows0.values()) + list(rows1.values()) if r.get('engaged') not in (None, '-')})
    return words, all(w == 'calm' for w in words)


CAMP_ADOPT_READS = 2


def world_not_adopted(rows0, rows1, count):
    """Shared keys one game runs and the other has not followed yet (its own copy, native or named but not yet asleep: it just came into reach),
    for at most CAMP_ADOPT_READS reads in a row; count (kept between the reads) is each key's run. A third read counts as a copy."""
    untouched = lambda r: not r['mine'] and not r['asleep']   # native, or named but not yet asleep and placed
    new = {k for k in set(rows0) & set(rows1) if (rows0[k]['mine'] and untouched(rows1[k]) and rows1[k]['player'] in (None, rows0[k]['player']))
           or (rows1[k]['mine'] and untouched(rows0[k]) and rows0[k]['player'] in (None, rows1[k]['player']))}
    for k in list(count):
        if k not in new:
            del count[k]
    for k in new:
        count[k] = count.get(k, 0) + 1
    return {k for k in new if count[k] <= CAMP_ADOPT_READS}


def world_asleep_both(rows0, rows1):
    return sorted(k for k in set(rows0) & set(rows1) if rows0[k]['asleep'] and rows1[k]['asleep'])


def world_puppet_keys(rows0, rows1):
    """The keys one game holds (mine yes) while the other's copy is a puppet (puppet yes): the copies the freeze should hold."""
    keys = set()
    for a, b in ((rows0, rows1), (rows1, rows0)):
        for k in set(a) & set(b):
            if a[k].get('mine') is True and b[k].get('puppet') is True:
                keys.add(k)
    return sorted(keys)


def world_frozen_puppets(rows0, rows1):
    """(frozen, not_frozen): the keys one game holds (mine yes) while the other's copy is a puppet (puppet yes) that is
    held by the game's own Occupied message (frozen yes), or is a puppet that is not frozen. A read before the freeze
    lands counts as not frozen only when the copy is already a sleeping puppet."""
    frozen, not_frozen = set(), set()
    for a, b in ((rows0, rows1), (rows1, rows0)):
        for k in set(a) & set(b):
            if a[k].get('mine') is True and b[k].get('puppet') is True:
                (frozen if b[k].get('frozen') is True else not_frozen).add(k)
    return sorted(frozen), sorted(not_frozen)


FREEZE_S = 1.0   # a new puppet is frozen by a message the game handles on a later tick: a copy is unfrozen when it stays so this long


def world_unfrozen_long(thaw, since, now):
    """The keys of THAW (world_frozen_puppets' not_frozen of one read at NOW) not frozen for FREEZE_S on end. SINCE keeps
    when each was first read so; a key read frozen, or no longer a puppet, starts over."""
    for k in set(since) - set(thaw):
        del since[k]
    return {k for k in thaw if now - since.setdefault(k, now) >= FREEZE_S}


def world_by_nearness(rows0, rows1, p0, p1, margin=CAMP_NEAR_MARGIN_M, skip=()):
    """Shared keys outside skip by which Sam is clearly (margin m) nearer, using the place s0's copy shows: dict(near0, near1,
    wrong): wrong are those not mine in the near Sam's game or still mine in the other's. skip is the bounded adoption grace."""
    near0, near1, wrong = [], [], []
    for k in sorted((set(rows0) & set(rows1)) - set(skip)):
        at = rows0[k]['at'] or rows1[k]['at']
        if not at:
            continue
        d0, d1 = CT.flat_m(at, p0), CT.flat_m(at, p1)
        if d0 + margin < d1:
            near0.append(k)
            if not (rows0[k]['mine'] is True and rows1[k]['mine'] is not True):
                wrong.append(k)
        elif d1 + margin < d0:
            near1.append(k)
            if not (rows1[k]['mine'] is True and rows0[k]['mine'] is not True):
                wrong.append(k)
    return dict(near0=near0, near1=near1, wrong=wrong)


def world_after_leave(rows0, rows1):
    """s1 is far away: every member of s0's list is s0's (mine) or native there, and none is asleep in s1's game. dict(ok, not_s0,
    asleep_s1); no rows: both native (alone there)."""
    not_s0 = sorted(k for k, r in rows0.items() if not (r['mine'] is True or r['native'] is True))
    asleep = sorted(k for k, r in rows1.items() if r['asleep'])
    return dict(ok=not not_s0 and not asleep, not_s0=not_s0, asleep_s1=asleep)


def camp_departure(host_at, members, keep_m=CAMP_KEEP_M, clear_m=CAMP_DEPART_CLEAR_M, limit_m=CAMP_DEPART_LIMIT_M,
                   step_m=CAMP_DEPART_STEP_M):
    """The guest's camp excursion point, from the host porter's place and the places of the followed camp members: farther
    than keep_m+clear_m from every member (so the guest retires them all) and no farther than limit_m from the host (so it
    is still inside worldmules::OtherM and the relay's leave distance, the host keeps following and the two games stay on
    each other's roster). Directions are scanned in 5 degree steps and the nearest valid point on each is taken; the nearest
    overall wins. A fixed offset from the start point is wrong: a camp's members are not centred on it (live 2026-12-12, a
    camp 60-120 m east of the porters: 200 m east of the start was still inside a member's KeepM, so nothing retired).
    dict(at=[x,y,z], host_m, min_member_m, keep_m, limit_m) or dict(at=None, reason=...)."""
    if not host_at:
        return dict(at=None, reason='the host porter has no place')
    members = [m for m in members if m]
    if not members:
        return dict(at=None, reason='no followed camp member has a place')
    need = keep_m + clear_m
    best = None
    for i in range(72):
        angle = 2 * math.pi * i / 72.0
        ux, uy = math.cos(angle), math.sin(angle)
        d = step_m
        while d <= limit_m + 1e-9:
            at = [host_at[0] + ux * d, host_at[1] + uy * d, host_at[2]]
            clear = min(CT.flat_m(at, m) for m in members)
            if clear >= need:
                if best is None or d < best['host_m']:
                    best = dict(at=at, host_m=round(d, 2), min_member_m=round(clear, 2), keep_m=keep_m, limit_m=limit_m)
                break
            d += step_m
    if best is None:
        return dict(at=None, reason=f'no point within {limit_m:g} m of the host is {need:g} m from every followed member')
    return best


def retained_camp_epochs(rows):
    """Read positive ownership and its exact epoch from the host while the guest is out of range."""
    return {key: (row['player'], row['epoch']) for key, row in rows.items()
            if row['mine'] is True and row['asleep'] is False and row['player'] is not None and row['epoch'] is not None}


def camp_return_followed(retained, host, guest):
    """Return actors the host still owns and the guest has adopted at the pre-return epoch."""
    current = retained_camp_epochs(host)
    return {key for key, (player, epoch) in retained.items() if current.get(key) == (player, epoch)
            and key in guest and (guest[key]['player'], guest[key]['epoch']) == (player, epoch)
            and guest[key]['mine'] is False and guest[key]['asleep'] is True and guest[key]['native'] is False}


def camp_departed_epochs(before, host, guest):
    """An actor previously followed by the guest is absent there while its host keeps the exact owner and epoch."""
    current = retained_camp_epochs(host)
    return {key: owner for key, owner in before.items() if current.get(key) == owner and key not in guest}


from feature_smoke import entry, parallel
entry('mulesam', __doc__, __file__, plan)
import time
import traceback
from pathlib import Path
from group_live import Live, until
S = settings()
live = Live('mulesam', __import__('sys').argv[1], 48020)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
report['mode'] = 'godmode_' + S['godmode']
report['settings'] = {k: v for k, v in S.items()}
READ_S = 15
first_settle = [True]


class StageEnd(Exception):
    """A stage cannot go on (its check is recorded): leave it, clean up, run the next stage."""


def values(stage):
    return report.setdefault('values', {}).setdefault(stage, {})


def configure(c, slot):
    c.update(jobs=True, job_actions='boss', job_arena_bosses=True, lab_godmode=S['godmode'] == 'on', nickname=NICKS[slot])
    if S['vitals'] == 'off':   # the carry alone: the key is only written when it is off (a mod without it would refuse the config)
        c.update(group_enemy_vitals=False)
    if S['camp']:   # the camp-only run: the world's own camp MULEs under the authority scheme (needs group play: broadcast relay, others)
        c.update(group_enemies=True, group_enemy_authority=True)
    if not S['camp'] and 'relay' in S['stages']:
        # D2: the authority's D2 path and the tie gauge, on the host; the same two keys off are the host-only mutant runs.
        c.update(group_enemies=True, group_enemy_authority=True,
                 group_enemy_native_damage=S['native'] == 'on', group_enemy_restrain=S['restrain'] == 'on')
    if not S['camp'] and 'perceive' in S['stages']:
        # D3 stage 1: the host's stimulus and the sensor detour. Both off is the host-only control: no node, no bucket readout.
        c.update(group_enemies=True, group_enemy_authority=True, group_enemy_perceive=True,
                 group_enemy_perceive_apply=S['perceive'] == 'on',
                 group_enemy_perceive_pick_apply=S['perceive'] == 'on' and S['perceive_pick'] == 'on')


def write_job(stage):
    text = json.dumps(job_doc(stage, S))
    for m in mods:
        folder = Path(m).parent / 'jobs'; folder.mkdir(exist_ok=True)
        tmp = folder / (JOBS[stage] + '.tmp'); tmp.write_text(text); tmp.replace(folder / (JOBS[stage] + '.dsjob.json'))


def send(commands, tags=None):
    for who, file, line in commands:
        for slot in ((0, 1) if who == 'both' else (int(who[1]),)):
            if file == 'pad':   # the pad script: ';' between its lines
                ds(slot, 'pad', *[x.strip() for x in CT.fill(line, tags or {}).split(';')])
            else:
                ds(slot, 'cmd', file, *CT.fill(line, tags or {}).split())


def fillers(ctx):
    """The placeholders a stage's commands take from what the run has learnt: both tags and the first Sam's player id."""
    tags = ctx.get('tags') or (None, None)
    return dict(K0=tags[0], K1=tags[1], ID0=(ctx.get('ids') or [201, 202])[0])


def ask(slot, line, end, secs=READ_S):
    """A read: (its answer text, the monotonic time it was complete, its round trip in s); ('', None, secs) unanswered."""
    mark, asked = len(log(slot)), time.monotonic()
    ds(slot, 'cmd', 'puppet.cargo', *line.split())
    text = until(lambda: (lambda t: t if re.search(end, t, re.M) else '')(log(slot)[mark:]), secs, step=ASK_STEP_S)
    done = time.monotonic()
    return (text, done, round(done - asked, 2)) if text else ('', None, round(done - asked, 2))


def both(read):
    return parallel([lambda: read(0), lambda: read(1)])


def new(slot, marks):
    return log(slot)[marks[slot]:]


def members_read(slot, tag):
    """The alive members of this game's copy: ([{position, porter_m, ...}], when, round trip)."""
    text, at, rtt = ask(slot, f'spawnmembers tag {tag}', r'^SPAWNMEMBERS ')
    return [m for m in (CT.spawned_members(text) or []) if m.get('alive')], at, rtt


def authority_all(slot, tag):
    text, at, rtt = ask(slot, f'authority tag {tag}', r'^(?:\d+ \d+ [0-9a-fA-F]+ )?AUTHORITY \d+ member\(s\)')
    return CT.authority_rows(text), at, rtt


def action_read(slot):
    """The porter's action flags (group_features_read.py porter_action: flags, named, resting, striking), None unread."""
    try:
        return live.reader(slot, 'porter_action')
    except Exception as error:   # a failed read is recorded as nothing, never as a standing or striking porter
        report.setdefault('read_errors', []).append(f'porter_action s{slot}: {str(error)[-200:]}')
        return None


def porter_read(slot):
    text, at, rtt = ask(slot, 'porterstate', r'^(?:\d+ \d+ [0-9a-fA-F]+ )?PORTER ')
    return porter_state(text), at, rtt


def attack_read(slot):
    text, at, rtt = ask(slot, 'animvars', ANIMVARS_END)
    return attack_vars(text), at, rtt


def listed(slot, tag, secs, start, least=1):
    rows = []
    def got():
        nonlocal rows
        text, at, _ = ask(slot, 'mstate all', r'^MSTATE row=end\b')
        rows = CT.mstate_rows(text)
        return (CT.alive(rows, tag) or 0) >= least
    ok = until(got, secs)
    return rows, (round(time.monotonic() - start, 2) if ok else None)


def begin(stage, ctx):
    """The stage's start: the last job and every registry group given back, its job written, both at the start, loaded, started
    together; s0 walks into the trap's area. Fills ctx (log marks, the tag each copy gave the trap, the start time, the far
    Sam's distances). A setup that fails is recorded and ends the stage (StageEnd), not the run."""
    parts, R = script(stage, S), ROLES[stage]
    marks = ctx['marks'] = {s: len(log(s)) for s in (0, 1)}
    ctx['far'] = []
    send(parts['prelude'][:1])
    resets = both(lambda slot: ask(slot, 'mreset 60', r'^MRESET row=done\b', 75)[0])
    v = report.setdefault('values', {})[stage] = dict(reset=[(re.findall(r'^MRESET row=done[^\n]*', r, re.M) or ['no answer'])[-1][:160] for r in resets])
    check(stage + '_reset_clean', all('state=clean' in r for r in resets))
    write_job(stage)
    send(parts['prelude'][2:5])
    time.sleep(S['settle_s'] if first_settle[0] else 4); first_settle[0] = False
    send(parts['prelude'][5:6])
    ready = until(lambda: all('JOB state loaded -> ready' in new(s, marks) for s in (0, 1)), 40)
    if not check(stage + '_ready_both', ready):
        raise StageEnd()
    time.sleep(3)   # JobJoin every 2 s: s0 counts s1 at the start
    send(parts['prelude'][6:])
    running = until(lambda: all('-> running' in new(s, marks) for s in (0, 1)), 30)
    if not check(stage + '_running_both', running):
        raise StageEnd()
    t0 = time.monotonic()
    send(parts['fire'])
    own = until(lambda: CT.pick(CT.posted(new(0, marks)), remote=False, games='all'), 30)
    copy = until(lambda: CT.pick(CT.posted(new(1, marks)), remote=True, games='all'), 20)
    tags = (own and own['tag'], copy and copy['tag']); v['tags'] = list(tags)
    seen = [listed(s, tags[s], 40, t0, R['count']) if tags[s] else ([], None) for s in (0, 1)]
    v['listed_s'] = [x[1] for x in seen]
    if not check(stage + '_listed_both', all(x[1] is not None for x in seen)):
        raise StageEnd()
    ctx.update(tags=tags, t0=t0)


def member_at(ctx, slot=0):
    ms, at, _ = members_read(slot, ctx['tags'][slot])
    return (ms[0]['position'] if ms else None), (ms[0].get('porter_m') if ms else None)


def far_distance(ctx, slot):
    """LAB RULE read: this game's porter (`porterstate`) against its copy of the member (`spawnmembers`), flat metres, and the
    copy's own `porter_m`: the smaller of the two, or None when either was not read. Recorded in ctx['far']."""
    (p, _, _), (ms, _, _) = porter_read(slot), members_read(slot, ctx['tags'][slot])
    d = None
    if p and p['position'] and ms:
        d = CT.flat_m(p['position'], ms[0]['position'])
        if isinstance(ms[0].get('porter_m'), (int, float)):
            d = min(d, ms[0]['porter_m'])
    ctx['far'].append(None if d is None else round(d, 2))
    return d


def around_member(ctx, near, far, near_m, far_m, key='place', where=None):
    """Both porters placed by the member's place (read in s0, or WHERE): the near one near_m east of it, the far one far_m west."""
    place = where or member_at(ctx)[0]
    if not place:
        check(ctx['stage'] + '_listed_both', False); raise StageEnd()
    ctx['member'] = place
    send(script(ctx['stage'], S)[key], dict(NEAR=CT.words([place[0] + near_m, place[1], place[2]]), FAR=CT.words([place[0] - far_m, place[1], place[2]]),
                                            NEAR2=CT.words([place[0] + near_m, place[1], place[2]]), FAR2=CT.words([place[0] - far_m, place[1], place[2]])))
    return place


def poll_agreement(ctx, near, secs, members=1, since=None):
    """Both games' authority rows read at once until they agree on NEAR's game: (agreed, seconds after `since`, last state)."""
    since = since if since is not None else time.monotonic()
    state = {}
    def one():
        r = both(lambda s: authority_all(s, ctx['tags'][s]))
        rows = [x[0] for x in r]; at = max((x[1] for x in r if x[1] is not None), default=None)
        state.update(rows=rows, at=at, rtt=[x[2] for x in r], agree=agreement(rows[0], rows[1], near, members))
        return state['agree']['ok']
    ok = until(one, secs, step=POLL_S)
    seconds = round(state['at'] - since, 2) if ok and state.get('at') is not None else None
    return ok, seconds, state


def finish_stage(stage, ctx):
    """The stage's end, run whatever happened: the able flag given back, the job abandoned and unloaded, the lines kept."""
    parts = script(stage, S)
    if ctx.get('unable_sent') or ctx.get('restore_on'):
        send(parts.get('restore', []), fillers(ctx))
    if ctx.get('marks'):
        send(parts['end'])
        values(stage)['lines'] = [CT.last_lines(new(s, ctx['marks']), 30) for s in (0, 1)]


def stage_of(name, body):
    def go():
        if name not in S['stages']:
            live.skip(name, 'not in MULESAM_STAGES'); return
        ctx = dict(stage=name)
        try:
            body(ctx)
        except StageEnd:
            pass
        finally:
            finish_stage(name, ctx)
    return go


def skip_stage(ctx, why, *names):
    values(ctx['stage'])['skipped'] = why
    report.setdefault('skipped_stages', {})[ctx['stage']] = why
    for n in names:
        live.skip(n, why)


def setup_engaged(ctx, near_slot):
    """begin + place + wait for the agreement on NEAR's game; the far-distance read of the far Sam before the fight."""
    stage, R = ctx['stage'], ROLES[ctx['stage']]
    begin(stage, ctx)
    around_member(ctx, R['near'], R['far'], R['near_m'], R['far_m'])
    time.sleep(2)
    far_distance(ctx, R['far'])
    ok, secs, st = poll_agreement(ctx, near_slot, S['agree_s'], R['count'], since=ctx['t0'])
    values(stage)['agreed'] = dict(seconds=secs, rows=st.get('rows'), agreement=st.get('agree'))
    return ok, st


def engage(slot):
    stage = f'engage_s{slot}'

    def body(ctx):
        R = ROLES[stage]
        ok, st = setup_engaged(ctx, R['near']); v = values(stage)
        a = st.get('agree') or {}
        check(f'{stage}_authority_agrees', ok)
        check(f'{stage}_near_awake', a.get('near_mine') and a.get('near_awake'))
        check(f'{stage}_far_asleep', a.get('far_puppet') and a.get('far_asleep'))
        near, far = R['near'], R['far']
        before = both(lambda s: porter_read(s)[0]); pairs, attacks, limit = [], set(), time.monotonic() + COPY_WINDOW_S
        v['blood_before'] = [b and b['blood'] for b in before]
        def window(s):
            ms, at, rtt = members_read(s, ctx['tags'][s])
            extra = attack_read(s)[0] if s == near else []
            return ms, extra
        while time.monotonic() < limit:
            r = both(window)
            if r[0][0] and r[1][0]:
                pairs.append((r[0][0][0]['position'], r[1][0][0]['position']))
            attacks.update(r[near][1])
            pm = r[far][0][0].get('porter_m') if r[far][0] else None
            if isinstance(pm, (int, float)):
                ctx['far'].append(pm)
        after = both(lambda s: porter_read(s)[0])
        v['blood_after'] = [b and b['blood'] for b in after]
        v['copies'] = copies_verdict(pairs); v['attack_vars'] = sorted(attacks); v['far_m'] = ctx['far']; v['godmode'] = S['godmode']
        check(f'{stage}_copies_within_1_5m', v['copies']['ok'])
        v['blood_fell_near'] = blood_fell(v['blood_before'][near], v['blood_after'][near])
        check(f'{stage}_target_hurt', v['blood_fell_near'] or bool(attacks))
        check(f'{stage}_far_blood_kept', not blood_fell(v['blood_before'][far], v['blood_after'][far]) and v['blood_before'][far] is not None
              and v['blood_after'][far] is not None)
        check(f'{stage}_far_ge_25m', far_ok(ctx['far']))
    return body


def pose_window(authority_slot, t_from, t_to):
    import enemypose
    return enemypose.compare(log(authority_slot), log(1 - authority_slot), t_from, t_to)


def best_member(result):
    ms = list((result or {}).get('members', {}).values())
    return max(ms, key=lambda m: m['samples']) if ms else None


def switch(ctx):
    stage, R = 'switch', ROLES['switch']
    ok, st = setup_engaged(ctx, 0); v = values(stage)
    check('switch_start_agrees', ok)
    if not ok:
        raise StageEnd()
    epoch_before = (st['agree'] or {}).get('epoch')
    place = member_at(ctx)[0] or ctx['member']
    around_member(ctx, 1, 0, R['to_near_m'], R['to_far_m'], 'act', where=place)
    sent = time.monotonic()
    ok, secs, st = poll_agreement(ctx, 1, SWITCH_S + SWITCH_ATTACK_HOLD_S + 4, 1, since=sent)
    v['switched'] = dict(seconds=secs, rows=st.get('rows'), agreement=st.get('agree'), rtt=st.get('rtt'), epoch_before=epoch_before)
    check('switch_authority_in_4s', ok and secs is not None and secs <= SWITCH_S + SWITCH_ATTACK_HOLD_S)
    check('switch_epoch_up', ok and epoch_before is not None and st['agree']['epoch'] is not None and st['agree']['epoch'] > epoch_before)
    time.sleep(2); far_distance(ctx, 0)
    clock = lambda: max([c for c in (CT.pose_clock(log(0)), CT.pose_clock(log(1))) if c is not None], default=None)
    t_from, woke = clock(), set()
    got = until(lambda: woke.update(attack_read(1)[0]) or bool(woke), SWITCH_ATTACK_S, step=POLL_S)
    check('switch_woken_attacks', bool(got))
    v['woken_attack_vars'] = sorted(woke)
    end = time.monotonic() + POSE_WINDOW_S
    while time.monotonic() < end:
        time.sleep(1.0)
    t_to = clock()
    result = pose_window(1, t_from, t_to) if t_from is not None and t_to is not None else None
    best = best_member(result); v['pose'] = dict(window_t=[t_from, t_to], result=result, median=best and best['median'], limit=POSE_MEDIAN_DEG)
    check('switch_pose_follows', bool(best) and best['median'] <= POSE_MEDIAN_DEG)
    far_distance(ctx, 0)
    v['far_m'] = ctx['far']
    check('switch_far_ge_25m', far_ok(ctx['far']))


def hit_answer(ctx, stage):
    """Sends the stage's act (s1's hit on its puppet) and reads the mod's answer (verb_answer: unbuilt, or an ENEMYHIT line).
    Sets ctx['hit_at']: the moment the command was in s1's mod folder (send returned), the origin of the stage's timings."""
    mark = len(log(1)); ctx['hit_marks'] = (len(log(0)), mark)
    send(script(stage, S)['act'], dict(K1=ctx['tags'][1]))
    ctx['hit_at'] = time.monotonic()
    until(lambda: re.search(r'^(?:\d+ \d+ [0-9a-fA-F]+ )?ENEMYHIT\b', log(1)[mark:], re.M), 1.0, step=ASK_STEP_S)   # an unbuilt verb: the whole second, as before
    answer = verb_answer(log(1)[mark:], HIT_VERB.upper())
    values(stage)['verb_answer'] = answer
    return answer


def threat(ctx):
    stage = 'threat'
    ctx['restore_on'] = True; send(script(stage, S)['quiet'])   # given back by finish_stage, whatever happens
    ok, st = setup_engaged(ctx, 0)
    check('threat_start_agrees', ok)
    if not ok:
        raise StageEnd()
    check('threat_far_ge_25m', far_ok(ctx['far'])); values(stage)['far_m'] = ctx['far']
    sent = time.monotonic()
    answer = hit_answer(ctx, stage)
    if not answer['answered']:
        skip_stage(ctx, f"the mod does not know {HIT_VERB} yet ({answer['why']})", 'threat_hit_answered', 'threat_authority_in_2s', 'threat_damage_carried')
        return
    check('threat_hit_answered', True)
    def places(slot):   # where each game has the member and its porter: the threat rule weighs those distances (no check)
        ms = members_read(slot, ctx['tags'][slot])[0]
        return ms and dict(at=ms[0]['position'], porter_m=ms[0].get('porter_m'))
    m0, m1 = ctx['hit_marks']
    seen = until(lambda: handover_lines(log(0)[m0:], log(1)[m1:]), THREAT_S + 4, step=ASK_STEP_S)
    in_game = round(time.monotonic() - ctx['hit_at'], 2) if seen else None
    ok, secs, st = poll_agreement(ctx, 1, THREAT_S + 4, 1, since=ctx['hit_at'])
    values(stage)['places_after'] = both(places)
    values(stage)['passed_to_s1'] = dict(seconds=secs, rows=st.get('rows'), agreement=st.get('agree'), rtt=st.get('rtt'),
                                         seconds_from_send=round(ctx['hit_at'] - sent, 2), in_game=in_game)
    # Both games' rows must agree (read); the time is when the games' lines said it, else the reads' (slower).
    took = in_game if in_game is not None else secs
    check('threat_authority_in_2s', ok and took is not None and took <= THREAT_S)
    rows = st.get('rows') or [[], []]
    old, new_ = (next((r for r in rows[s] or [] if r.get('member') == 0), None) for s in (0, 1))
    full = CT.num(str((old or {}).get('life', '')).split('/')[-1]) if old else None
    carried = dict(s0_copy=row_life(old), s1_copy=row_life(new_), full=full)
    values(stage)['carried'] = carried
    check('threat_damage_carried', ok and None not in carried.values() and carried['s0_copy'] < full - 1e-3
          and carried['s1_copy'] <= carried['s0_copy'] + CARRY_FRACTION * full)


def vitals_pair(rows0, rows1, member=0):
    """Both games' `authority` rows of one member as (s0 life, s0 stamina, s1 life, s1 stamina, full life, full stamina), None when a row or
    value is missing. The copies' life and stamina are the rows' `now/full`."""
    out = [next((x for x in rows or [] if x.get('member') == member), None) for rows in (rows0, rows1)]
    full = lambda r, k: CT.num(str((r or {}).get(k, '')).split('/')[-1]) if r else None
    vals = (row_life(out[0]), row_stamina(out[0]), row_life(out[1]), row_stamina(out[1]), full(out[0], 'life'), full(out[0], 'stamina'))
    return vals if None not in vals and vals[4] and vals[5] else None


def vitals_gap(pair):
    """The two copies' difference as a share of full: (life, stamina); None for an unread pair."""
    if not pair:
        return None
    l0, s0, l1, s1, fl, fs = pair
    return (abs(l0 - l1) / fl, abs(s0 - s1) / fs)


def vitals_agree(pair, fraction=VITALS_FRACTION):
    gap = vitals_gap(pair)
    return bool(gap) and gap[0] <= fraction and gap[1] <= fraction


def vitals_hurt(pair, least=0.01):
    """The authority's copy (s0, for the stage) is below full by at least `least` of full in life or stamina."""
    return bool(pair) and (pair[0] <= pair[4] * (1 - least) or pair[1] <= pair[5] * (1 - least))


def vitals_kept(before, after, full, fraction=VITALS_FRACTION):
    """s1's copy after the takeover (life, stamina) is within `fraction` of full of the authority's copy before it (the pair's first two
    values), and still below full in one of them: the last word survived."""
    if not before or None in after or None in full or not all(full):
        return False
    close = all(abs(a - b) <= fraction * f for a, b, f in ((after[0], before[0], full[0]), (after[1], before[1], full[1])))
    return close and (after[0] <= full[0] * 0.99 or after[1] <= full[1] * 0.99)


def vitals_read(ctx):
    """Both games' rows read at once: (pair, when, round trips, rows)."""
    r = both(lambda s: authority_all(s, ctx['tags'][s]))
    rows = [x[0] for x in r]; at = max((x[1] for x in r if x[1] is not None), default=None)
    return vitals_pair(rows[0], rows[1]), at, [x[2] for x in r], rows


def pin_member(ctx, stage):
    """The authority pinned on s0 in both copies (given back by finish_stage); the pin shows on both rows before the hit."""
    ctx['restore_on'] = True
    ctx['ids'] = [x[3] for x in both(lambda s: authority_plus(s, ctx['tags'][s]))]
    send(script(stage, S)['pin'], fillers(ctx))
    pinned = until(lambda: (lambda r: r if all(x[0] and x[0][0].get('pin') == ctx['ids'][0] for x in r) else None)(
        both(lambda s: authority_plus(s, ctx['tags'][s]))), 8, step=0.5)
    values(stage)['pinned'] = bool(pinned)


def vitals(ctx):
    stage = 'vitals'
    ok, st = setup_engaged(ctx, 0); v = values(stage)
    check('vitals_start_agrees', ok)
    if not ok:
        raise StageEnd()
    check('vitals_far_ge_25m', far_ok(ctx['far'])); v['far_m'] = ctx['far']
    pin_member(ctx, stage)
    answer = hit_answer(ctx, stage)
    if not answer['answered']:
        skip_stage(ctx, f"the mod does not know {HIT_VERB} yet ({answer['why']})", 'vitals_hit_answered', 'vitals_hurt', 'vitals_same_in_3s', 'vitals_same_while_fought')
        return
    check('vitals_hit_answered', True)
    seen = {}
    def same():
        pair, at, rtt, rows = vitals_read(ctx); seen.update(pair=pair, at=at, rtt=rtt, rows=rows)
        return at is not None and vitals_hurt(pair) and vitals_agree(pair)
    got = until(same, VITALS_S + 4, step=POLL_S)
    secs = round(seen['at'] - ctx['hit_at'], 2) if got and seen.get('at') is not None else None
    v['agreed_after_hit'] = dict(seconds=secs, pair=seen.get('pair'), rows=seen.get('rows'), rtt=seen.get('rtt'))
    check('vitals_hurt', bool(seen.get('pair')) and vitals_hurt(seen['pair']))
    check('vitals_same_in_3s', bool(got) and secs is not None and secs <= VITALS_S)
    pairs, agree, end = [], 0, time.monotonic() + VITALS_WINDOW_S
    while time.monotonic() < end:
        pair = vitals_read(ctx)[0]
        if pair:
            pairs.append(pair); agree += 1 if vitals_agree(pair) else 0
    v['window'] = dict(pairs=len(pairs), agree=agree, worst=max((max(vitals_gap(p)) for p in pairs), default=None), last=pairs[-1] if pairs else None)
    check('vitals_same_while_fought', len(pairs) >= 8 and agree >= VITALS_AGREE_SHARE * len(pairs))


def vitalslost(ctx):
    stage = 'vitalslost'
    ok, st = setup_engaged(ctx, 0); v = values(stage)
    check('vitalslost_start_agrees', ok)
    if not ok:
        raise StageEnd()
    check('vitalslost_far_ge_25m', far_ok(ctx['far'])); v['far_m'] = ctx['far']
    pin_member(ctx, stage)
    answer = hit_answer(ctx, stage)
    names = ('vitalslost_hurt', 'vitalslost_mute_answered', 'vitalslost_s1_takes_in_8s', 'vitalslost_damage_kept')
    if not answer['answered']:
        skip_stage(ctx, f"the mod does not know {HIT_VERB} yet ({answer['why']})", 'vitalslost_hit_answered', *names)
        return
    check('vitalslost_hit_answered', True)
    seen = {}
    def hurt():   # the authority's copy has the damage (s0's row); with group_enemy_vitals off the follower still shows full
        pair, at, rtt, rows = vitals_read(ctx); seen.update(pair=pair)
        return vitals_hurt(pair)
    got = until(hurt, VITALS_S + 4, step=POLL_S)
    before = seen.get('pair'); v['before'] = before
    check('vitalslost_hurt', bool(got))
    if not got:
        raise StageEnd()
    mark = len(log(0)); ctx['restore_on'] = True
    send(script(stage, S)['unpin'], fillers(ctx)); time.sleep(1.0)   # the member stays with s0 (10 m against 30 m): the silence alone hands it over
    send(script(stage, S)['mute'])
    sent = time.monotonic()
    answered = until(lambda: re.search(r'^(?:\d+ \d+ [0-9a-fA-F]+ )?AUTHORITY mute', log(0)[mark:], re.M), 2.0, step=ASK_STEP_S)
    if not answered:
        skip_stage(ctx, 'the mod does not know `authority mute` (no AUTHORITY mute line)', *names[1:])
        return
    check('vitalslost_mute_answered', True)
    taken = {}
    def takes():
        rows, at, rtt = authority_all(1, ctx['tags'][1]); taken.update(rows=rows, at=at, rtt=rtt)
        return at is not None and all_mine(rows, 1)
    got = until(takes, VITALS_TAKE_S + 4, step=POLL_S)
    v['taken'] = dict(seconds=round(taken['at'] - sent, 2) if got and taken.get('at') else None, rows=taken.get('rows'), rtt=taken.get('rtt'))
    check('vitalslost_s1_takes_in_8s', bool(got) and taken['at'] - sent <= VITALS_TAKE_S)
    row = next((x for x in taken.get('rows') or [] if x.get('member') == 0), None)
    after = (row_life(row), row_stamina(row))
    full = [CT.num(str((row or {}).get(k, '')).split('/')[-1]) if row else None for k in ('life', 'stamina')]
    v['after'] = dict(life=after[0], stamina=after[1], full=full)
    check('vitalslost_damage_kept', bool(got) and vitals_kept(before, after, full))
    time.sleep(max(0.0, sent + MUTE_S + 1 - time.monotonic()))   # the mute ends by itself; the next stage starts with both games talking


def hit(ctx):
    stage = 'hit'
    ok, st = setup_engaged(ctx, 0); v = values(stage)
    check('hit_start_agrees', ok)
    if not ok:
        raise StageEnd()
    check('hit_far_ge_25m', far_ok(ctx['far'])); v['far_m'] = ctx['far']
    sent = time.monotonic()
    answer = hit_answer(ctx, stage)
    if not answer['answered']:
        skip_stage(ctx, f"the mod does not know {HIT_VERB} yet ({answer['why']})", 'hit_answered', 'hit_authority_down_in_2s', 'hit_condition_same', 'hit_beaten_one_both')
        return
    check('hit_answered', True)
    tags = ctx['tags']
    def lives(slot):
        text, at, rtt = ask(slot, f'lifestate tag {tags[slot]}', r'^LIFESTATE row=end')
        v.setdefault('lifestate_text', {}).setdefault(f's{slot}', text[-400:])   # the first answer, for the real format
        return life_of(text), at, rtt
    seen = {}
    def s0_down():
        r = lives(0); seen['s0'] = r
        return r[0] in ('down', 'dead') and r[1] is not None
    got = until(s0_down, HIT_S + 4, step=POLL_S)
    v['s0_down'] = dict(life=seen['s0'][0], seconds=round(seen['s0'][1] - sent, 2) if got else None, rtt=seen['s0'][2])
    check('hit_authority_down_in_2s', bool(got) and seen['s0'][1] - sent <= HIT_S)
    both_down = until(lambda: (lambda r: all(x[0] in ('down', 'dead') for x in r) and r[0][0] == r[1][0])(both(lives)), HIT_BOTH_S, step=POLL_S)
    final = both(lives); v['lives'] = [x[0] for x in final]
    check('hit_condition_same', bool(both_down) and final[0][0] == final[1][0])
    counts = [beaten_count(CT.mstate_rows(ask(s, 'mstate all', r'^MSTATE row=end\b')[0]), tags[s]) for s in (0, 1)]
    v['beaten'] = counts
    check('hit_beaten_one_both', counts == [1, 1])


def spread(ctx):
    stage, R = 'spread', ROLES['spread']
    begin(stage, ctx); v = values(stage)
    tags = ctx['tags']
    ms = until(lambda: (lambda m: m if len(m) >= R['count'] else None)(members_read(0, tags[0])[0]), 20) or members_read(0, tags[0])[0]
    centre = centroid([m['position'] for m in ms])
    if not centre:
        check('spread_split', False); raise StageEnd()
    half = S['spread_m'] / 2
    send(script(stage, S)['place'], dict(A0=CT.words([centre[0] - half, centre[1], centre[2]]), A1=CT.words([centre[0] + half, centre[1], centre[2]])))
    time.sleep(2)
    pos = both(lambda s: porter_read(s)[0])
    apart = CT.flat_m(pos[0]['position'], pos[1]['position']) if all(p and p['position'] for p in pos) else None
    v['porters_apart_m'] = apart and round(apart, 2); v['members_at_placing'] = [m['position'] for m in ms]
    check('spread_porters_apart', apart is not None and abs(apart - S['spread_m']) <= 1.5)
    series, snaps, started = ([], []), {}, time.monotonic()
    while time.monotonic() - started < SPREAD_WINDOW_S:
        tick = time.monotonic()
        r = both(lambda s: authority_all(s, tags[s]))
        for s in (0, 1):
            if r[s][1] is not None:
                series[s].append(series_of(r[s][0], r[s][1]))
                snaps[s] = r[s][0]
        if 'at15' not in snaps and time.monotonic() - started >= SPREAD_SPLIT_S:
            snaps['at15'] = mine_counts(r[0][0], r[1][0])
        time.sleep(max(0.0, POLL_S - (time.monotonic() - tick)))
    counts = snaps.get('at15')
    v['mine_counts_at_15s'] = counts; v['mine_counts_end'] = mine_counts(snaps.get(0), snaps.get(1))
    check('spread_split', bool(counts) and counts[0] >= 1 and counts[1] >= 1)
    per = handovers(*series); v['handovers'] = per
    check('spread_handovers_max_6', bool(per) and max(per.values()) <= MAX_HANDOVERS)
    v['double_claim_s'] = double_claim_s(*series)
    check('spread_no_double_claim', v['double_claim_s'] <= DOUBLE_CLAIM_S)
    v['poll'] = [poll_quality([t for t, _ in series[s]]) for s in (0, 1)]
    check('spread_polled', all(p['p90_gap_s'] is not None and p['p90_gap_s'] <= POLL_GAP_P90_S for p in v['poll']))


def unable(ctx):
    stage = 'unable'
    ok, st = setup_engaged(ctx, 0)
    check('unable_start_agrees', ok)
    if not ok:
        raise StageEnd()
    check('unable_far_ge_25m', far_ok(ctx['far'])); values(stage)['far_m'] = ctx['far']
    mark = len(log(0)); sent = time.monotonic()
    ctx['unable_sent'] = True
    send(script(stage, S)['act'])
    time.sleep(1.0)
    answer = verb_answer(log(0)[mark:], 'AUTHORITY able'); values(stage)['verb_answer'] = answer
    if not answer['answered']:
        ctx['unable_sent'] = False
        skip_stage(ctx, f"the mod does not know {UNABLE_VERB} yet ({answer['why']})", 'unable_answered', 'unable_pass_in_4s')
        return
    check('unable_answered', True)
    ok, secs, st = poll_agreement(ctx, 1, UNABLE_S + 4, 1, since=sent)
    values(stage)['passed'] = dict(seconds=secs, rows=st.get('rows'), agreement=st.get('agree'), rtt=st.get('rtt'))
    check('unable_pass_in_4s', ok and secs is not None and secs <= UNABLE_S)


def lost(ctx):
    stage = 'lost'
    ok, st = setup_engaged(ctx, 1)
    check('lost_start_agrees', ok)
    if not ok:
        raise StageEnd()
    check('lost_far_ge_25m', far_ok(ctx['far'])); values(stage)['far_m'] = ctx['far']
    if not S['disconnect']:
        skip_stage(ctx, 'the kit has no way to drop one copy\'s relay link without stopping its game; set MULESAM_DISCONNECT=\'FILE LINE\' '
                        'to a lab verb that does', 'lost_verb_set', 'lost_s0_takes_all_in_5s')
        return
    check('lost_verb_set', True)
    sent = time.monotonic()
    send(script(stage, S)['act'])
    seen = {}
    def taken():
        rows, at, rtt = authority_all(0, ctx['tags'][0]); seen.update(rows=rows, at=at, rtt=rtt)
        return at is not None and all_mine(rows, ROLES[stage]['count'])
    got = until(taken, LOST_S + 4, step=POLL_S)
    values(stage)['taken'] = dict(seconds=round(seen['at'] - sent, 2) if got else None, rows=seen.get('rows'), rtt=seen.get('rtt'))
    check('lost_s0_takes_all_in_5s', bool(got) and seen['at'] - sent <= LOST_S)


def authority_plus(slot, tag):
    """`authority tag K` of this game: (rows, when, round trip, this game's player id)."""
    text, at, rtt = ask(slot, f'authority tag {tag}', r'^(?:\d+ \d+ [0-9a-fA-F]+ )?AUTHORITY \d+ member\(s\)')
    return CT.authority_rows(text), at, rtt, player_of(text, 201 + slot)


def mulehit_read(slot):
    """`mulehit stats` of this game: mulehit_stats of its answer (the `MULEHIT last` lines follow the first line), None unanswered."""
    mark = len(log(slot))
    text, at, rtt = ask(slot, 'mulehit stats', PFX + r'MULEHIT installed\b')
    if not text:
        return None
    time.sleep(0.4)
    return mulehit_stats(log(slot)[mark:])


def mulehit_gate(ctx):
    """Both copies' `mulehit stats` before the stage sets anything up: the stats, or None after the stage was skipped (the mod's
    native hits not installed in a copy, or the verb unanswered) with the reason recorded."""
    stage = ctx['stage']
    st = both(mulehit_read)
    values(stage)['mulehit_gate'] = [x and dict(installed=x['installed'], why=x['why']) for x in st]
    if all(x and x['installed'] for x in st):
        check(stage + '_installed_both', True)
        return st
    why = '; '.join(f's{i}: ' + ('no answer to mulehit stats' if x is None else 'MULEHIT installed no' + (f" ({x['why']})" if x['why'] else ''))
                    for i, x in enumerate(st) if x is None or not x['installed'])
    skip_stage(ctx, 'native hits are not installed (' + why + ')', *[n for n, _ in CHECKS[stage]])
    return None


def first_life(rows, member=0):
    return row_life(next((r for r in rows or [] if r.get('member') == member), None))


def far_copy_frozen(rows, member=0):
    """The member's row says another game holds it (mine no) and this game's copy is held by the game's own Occupied message
    (frozen yes): the native puppet freeze, D1."""
    r = next((x for x in rows or [] if x.get('member') == member), None)
    return bool(r) and r.get('mine') is False and r.get('frozen') is True


def fight_ready(ctx, stage):
    """Wait until s0's authority row says engaged fighting (the MULE fights s0): records it; the stage goes on either way."""
    tags = ctx['tags']
    got = until(lambda: fighting(authority_plus(0, tags[0])[0]), S['agree_s'], step=1.0)
    check(stage + '_s0_fighting', got)
    return bool(got)


def s1_member_place(ctx):
    ms = members_read(1, ctx['tags'][1])[0]
    return ms[0]['position'] if ms else None


def punch(ctx):
    stage, R = 'punch', ROLES['punch']
    gate = mulehit_gate(ctx)
    if gate is None:
        return
    begin(stage, ctx); v = values(stage)
    around_member(ctx, R['near'], R['far'], R['near_m'], R['far_m'])
    tags = ctx['tags']
    fight_ready(ctx, stage)
    act = script(stage, S)['act']
    v['s1_action_before'], v['woken'] = action_read(1), 0
    rest = v['s1_action_before']
    while rest is not None and rest['resting'] and v['woken'] < WAKE_TRIES:   # an idle porter sits down and naps: no strike from there
        napping = rest.get('napping')                     # asleep: C wakes him to sitting; sitting: W stands him up
        send([act[0] if napping else act[1]]); v['woken'] += 1
        until(lambda: (lambda a: a is not None and not (a['napping'] if napping else a['resting']))(action_read(1)), WAKE_S, step=0.5)
        rest = action_read(1)
    v['s1_action_standing'] = rest
    first = both(lambda s: authority_plus(s, tags[s]))
    ctx['ids'] = ids = [x[3] for x in first]
    v['player_ids'] = ids
    marks = {s: len(log(s)) for s in (0, 1)}
    before = both(mulehit_read)
    v['mulehit_before'] = before; v['rows_before'] = [x[0] for x in first]; v['picture_start'] = live.pictures('mspunch-start')
    lives = ([first_life(first[0][0])], [first_life(first[1][0])]); threat = [0.0, 0.0]; owners = []; sent = finished = placed = strikes = 0
    samples = [owner_sample(first[0][0], first[1][0])]   # the authority's copy, read by read (it moves to s1 with his threat)
    for i in range(PUNCHES):
        member = s1_member_place(ctx)
        porter = porter_read(1)[0]
        here = porter['position'] if porter and porter['position'] else None
        if member is not None and (i == 0 or here is None or CT.flat_m(here, member) > PUNCH_REPLACE_M):
            send([act[2]], dict(PUNCHAT=CT.words(punch_place(member, here, PUNCH_M))))
            placed += 1; time.sleep(0.4)
        sent += 1
        done_before = log(1).count(PAD_DONE)
        send([act[3]])                                             # the press: the rows are read at once and again when the pad has ended
        hit = action_read(1)                                       # the combo flags last about 1.5 s from a quarter second after the key
        strikes += bool(hit and hit['striking'])
        for ended in (False, True):
            if ended:
                finished += bool(until(lambda: log(1).count(PAD_DONE) > done_before, 5, step=0.1))
            r = both(lambda s: authority_plus(s, tags[s]))
            for s in (0, 1):
                lives[s].append(first_life(r[s][0]))
                threat[s] = max(threat[s], threat_max(r[s][0], ids[1]))
            owners.append([next((x['player'] for x in r[s][0] if x.get('member') == 0), None) for s in (0, 1)])
            samples.append(owner_sample(r[0][0], r[1][0]))
    time.sleep(2.0)
    last = both(lambda s: authority_plus(s, tags[s])); after = both(mulehit_read)
    samples.append(owner_sample(last[0][0], last[1][0]))
    v['picture_end'] = live.pictures('mspunch-end')
    texts = [new(s, marks) for s in (0, 1)]
    rep, settles = replayed_lines(texts[0]), settled_lines(texts[0]) + settled_lines(texts[1])
    hurt = owner_hurt(samples)
    v.update(mulehit_after=after, rows_after=[x[0] for x in last], presses=sent, pads_finished=finished, replaced=placed, lives=lives, strikes_seen=strikes,
             threat_max=threat, owners=owners, replayed_s0=rep[-12:], settled_s0=settles[-12:], replayed_s1=replayed_lines(texts[1])[-6:],
             authority_after=owners[-1] if owners else None, passed_to_s1=bool(owners and owners[-1][1] == ids[1]),
             owner_samples=samples, owner_hurt=hurt, settled_hurt=settled_hurt(settles),
             s0_lines=[l for l in texts[0].splitlines() if l.startswith(('ENEMYHIT', 'MULEHIT'))][-30:])
    check('punch_s1_standing', rest is not None and not rest['resting'])
    check('punch_presses_sent', sent == PUNCHES and finished == PUNCHES)
    check('punch_s1_struck', strikes > 0)
    check('punch_s1_captured_grew', counter_grew(before[1], after[1], 'captured'))
    check('punch_s0_replayed_grew', counter_grew(before[0], after[0], 'replayed'))
    check('punch_replayed_from_s1', any(x['source'] == ids[1] for x in rep))
    check('punch_member_hurt', settled_hurt(settles) or hurt['ok'])
    check('punch_s1_copy_not_early', own_fall_not_early(*lives))
    check('punch_threat_s1_both', threat[0] > 0 and threat[1] > 0)


def swing(ctx):
    stage, R = 'swing', ROLES['swing']
    gate = mulehit_gate(ctx)
    if gate is None:
        return
    begin(stage, ctx); v = values(stage)
    around_member(ctx, R['near'], R['far'], R['near_m'], R['far_m'])
    tags = ctx['tags']
    fight_ready(ctx, stage)
    first = both(lambda s: authority_plus(s, tags[s]))
    ctx['ids'] = ids = [x[3] for x in first]
    before = both(mulehit_read)
    act = script(stage, S)['act']
    ctx['restore_on'] = True
    send(act[:2], fillers(ctx))                                   # the authority pinned on s0 in both copies
    mark = len(log(1)); send([act[2]]); time.sleep(0.6)           # godmode off in s1
    said = log(1)[mark:]
    god_off = verb_answer(said, 'GODMODE')['answered'] and bool(GODMODE_OFF_RX.search(said))
    member = s1_member_place(ctx)
    fighter = porter_read(0)[0]
    if member is None or not fighter or not fighter['position']:
        check('swing_authority_stays_s0', False); raise StageEnd()
    at = beside_place(member, fighter['position'], BESIDE_M)
    send([act[3]], dict(BESIDE=CT.words(at)))
    time.sleep(1.0)
    v.update(player_ids=ids, godmode_off_said=god_off, godmode_line=(GODMODE_OFF_RX.search(said) or [None])[0], mulehit_before=before)
    bloods, holds, reads, end = [], [], 0, time.monotonic() + STAND_S
    while time.monotonic() < end:
        tick = time.monotonic()
        r = both(lambda s: authority_plus(s, tags[s]))
        a = agreement(r[0][0], r[1][0], 0, 1); reads += 1
        holds.append(bool(a['near_mine'] and a['far_puppet']))
        mine = porter_read(1)[0]
        bloods.append(mine and mine['blood'])
        time.sleep(max(0.0, 1.0 - (time.monotonic() - tick)))
    after = both(mulehit_read)
    known = [b for b in bloods if b is not None]
    kept = bool(known) and len(known) == len(bloods) and min(known) >= known[0] - 1e-6
    cut = counter_grew(before[1], after[1], 'swings_cut')
    v.update(mulehit_after=after, blood_s1=bloods, reads=reads, holds=holds, swings_cut_grew=cut, blood_kept=kept, beside_at=at,
             beside_m=round(CT.flat_m(at, member), 2), fight_m=round(CT.flat_m(fighter['position'], member), 2))
    check('swing_authority_stays_s0', reads >= 8 and all(holds))
    if god_off:
        check('swing_s1_blood_kept', kept)
    else:
        live.skip('swing_s1_blood_kept', 'the mod did not say GODMODE off in s1: the blood is recorded only (godmode on keeps it), the counter is judged')
    check('swing_swings_cut_or_not_hurt', cut or (god_off and kept))


def relay(ctx):
    """D2: the client's hit relayed to the enemy's owner. The host (s0) is pinned the authority while 150 m from the member; the
    client (s1) stands 25 m from it, 175 m from the host, and hits its own game's puppet. The host's record queue is forced off
    (the lab control), so the ordinary hit takes the D2 DamageInfo path; a second, tied (bola) hit fills the tie gauge. Everything
    judged from the two games' rows, their logs' own named receipts and `mulehit stats`, never a picture."""
    stage, R = 'relay', ROLES['relay']
    begin(stage, ctx); v = values(stage)
    around_member(ctx, R['near'], R['far'], R['near_m'], R['far_m'])
    time.sleep(2)
    parts, tags = script(stage, S), ctx['tags']
    first = both(lambda s: authority_plus(s, tags[s]))
    ctx['ids'] = ids = [x[3] for x in first]
    v['player_ids'] = ids
    ctx['restore_on'] = True   # the lab replay switch and the pins are given back even when the stage ends early
    send(parts['act'], fillers(ctx))
    def pinned_rows(rows0, rows1):
        a = [r for r in rows0 or [] if r.get('member') == 0]
        b = [r for r in rows1 or [] if r.get('member') == 0]
        return bool(a and b) and a[0].get('mine') is True and b[0].get('mine') is False and a[0].get('player') == ids[0] \
            and b[0].get('player') == ids[0] and a[0].get('pin') == ids[0]
    def pinned():
        r = both(lambda s: authority_plus(s, tags[s]))
        return r if pinned_rows(r[0][0], r[1][0]) else None
    pr = until(pinned, 12, step=0.5)
    v['pinned_rows'] = [x[0] for x in (pr or [([],), ([],)])] if pr else []
    check('relay_authority_pinned', bool(pr))
    frz = until(lambda: (lambda r: r if far_copy_frozen(r[1][0]) else None)(both(lambda s: authority_plus(s, tags[s]))), 10, step=0.5)
    v['client_copy'] = [x[0] for x in frz] if frz else []
    check('relay_client_copy_frozen', bool(frz))
    before = both(mulehit_read)
    v['mulehit_before'] = before

    seps, far_m = [], []
    def sample_distance():
        ps = both(porter_read)
        positions = [x[0] and x[0]['position'] for x in ps]
        if all(positions):
            seps.append(round(CT.flat_m(positions[0], positions[1]), 2))
        ms = members_read(0, tags[0])[0]
        if ms and isinstance(ms[0].get('porter_m'), (int, float)):
            far_m.append(ms[0]['porter_m'])
    sample_distance()

    mark = len(log(0)); send(parts['act2'], fillers(ctx))
    dmg = until(lambda: damageapply_lines(log(0)[mark:]) or None, 15, step=0.25) or []
    sample_distance()
    v['damageapply'] = dmg[-4:]
    mine_hit = [d for d in dmg if d['source'] == ids[1]]
    uncredited = re.findall(r"^ENEMYHIT damageapply key [^\n]*from %d [^\n]*body or actor id is not readable here[^\n]*" % ids[1], log(0)[mark:], re.M)
    v['uncredited'] = uncredited[-2:]
    if uncredited and not mine_hit:
        # The mod's own bodies are entities, not game actors: there is no id to credit, and the hit takes the pools (judged below).
        for name in ('relay_native_answered', 'relay_native_attributed'):
            live.skip(name, 'the client\'s body has no actor id in the host\'s game: the mod refused the DamageInfo path and used the pools')
    else:
        check('relay_native_answered', bool(mine_hit))
    attributed = [d for d in mine_hit if d['attacker'] and d['attacker'] != d['local']]
    v['attributed'] = attributed[-2:]
    if mine_hit or not uncredited: check('relay_native_attributed', bool(attributed))

    mark2 = len(log(0)); send(parts['act3'], fillers(ctx))
    rest = until(lambda: restrain_lines(log(0)[mark2:]) or None, 15, step=0.25) or []
    sample_distance()
    after = both(mulehit_read)
    v['restrain'] = rest[-4:]
    check('relay_restrain_applied', bool(rest) and counter_grew(before[0], after[0], 'restrain_applied'))
    rows_after = both(lambda s: authority_plus(s, tags[s]))
    v['rows_after'] = [x[0] for x in rows_after]
    v['life_before'] = first_life(first[0][0]); v['life_after'] = first_life(rows_after[0][0])
    hurt = (v['life_after'] is not None and v['life_before'] is not None and v['life_after'] < v['life_before'] - 1e-3) \
        or bool(re.search(r'^ENEMYHIT applied key 0x[0-9a-fA-F]+ from %d ' % ids[1], log(0)[mark:], re.M))
    check('relay_native_member_hurt', hurt)
    v['separation_m'] = seps
    check('relay_separation_ge_150m_every_read', bool(seps) and min(seps) >= 150.0)
    v['far_m'] = far_m
    check('relay_far_ge_25m', bool(far_m) and min(far_m) >= LAB_FAR_MIN_M)


def perceive(ctx):
    """D3 stage 1: the host (s0) runs the member awake 160 m from its own Sam while the client's drawn body (s1) stands 8 m from
    it on each side in turn. When the MULE notices nobody, the host's own Sam takes the same spots as the control. The host's mod makes a stimulus for that body; the game's sensor player channel must then hold a
    record attributed to the client (the notice), with a player id on the node. Everything from the host's own PERCEIVE lines and
    the two porters' places; a picture is never read."""
    stage, R = 'perceive', ROLES['perceive']
    begin(stage, ctx); v = values(stage)
    member = around_member(ctx, R['near'], R['far'], R['near_m'], R['far_m'])
    time.sleep(2)
    parts, tags = script(stage, S), ctx['tags']
    first = both(lambda s: authority_plus(s, tags[s]))
    ctx['ids'] = ids = [x[3] for x in first]
    v['player_ids'] = ids
    ctx['restore_on'] = True
    send(parts['act'], fillers(ctx))
    def pinned_rows(rows0, rows1):
        a = [r for r in rows0 or [] if r.get('member') == 0]
        b = [r for r in rows1 or [] if r.get('member') == 0]
        return bool(a and b) and a[0].get('mine') is True and b[0].get('mine') is False and a[0].get('player') == ids[0] \
            and b[0].get('player') == ids[0] and a[0].get('pin') == ids[0]
    def pinned():
        r = both(lambda s: authority_plus(s, tags[s]))
        return r if pinned_rows(r[0][0], r[1][0]) else None
    pr = until(pinned, 12, step=0.5)
    check('perceive_authority_pinned', bool(pr))
    frz = until(lambda: (lambda r: r if far_copy_frozen(r[1][0]) else None)(both(lambda s: authority_plus(s, tags[s]))), 10, step=0.5)
    v['client_copy'] = [x[0] for x in frz] if frz else []
    check('perceive_client_copy_frozen', bool(frz))
    seps, far_m = [], []
    def watch(player, host_far):
        """One side's window: the channel's records of PLAYER the sensor read in it ([] when its read count did not grow)."""
        mark, seen = len(log(0)), []
        before = perceive_picks(log(0))
        end = time.monotonic() + PERCEIVE_S
        while time.monotonic() < end and not seen:
            ps = both(porter_read)
            positions = [x[0] and x[0]['position'] for x in ps]
            if all(positions):
                seps.append(round(CT.flat_m(positions[0], positions[1]), 2))
            ms = members_read(0, tags[0])[0]
            if host_far and ms and isinstance(ms[0].get('porter_m'), (int, float)):
                far_m.append(ms[0]['porter_m'])
            fresh = log(0)[mark:]
            if perceive_picks(fresh, before) > before:   # the readout keeps the last records: only a grown count is this side's
                seen = [r for l in perceive_lines(fresh) for r in (perceive_bucket(l) or dict(records=[]))['records'] if r['player'] == player]
            time.sleep(1.5)
        return seen
    def spot(dx, dy):
        return CT.words([member[0] + dx * R['near_m'], member[1] + dy * R['near_m'], member[2]])
    sides = v['sides'] = []
    far_recs = []
    for name, dx, dy in PERCEIVE_SIDES:
        send(parts['side'], dict(SIDE=spot(dx, dy)))
        time.sleep(2)
        far_recs = watch(ids[1], True)
        sides.append(dict(side=name, records=far_recs[-2:]))
        if far_recs:
            break
    control = None
    if not far_recs:   # nobody noticed on any side: is it the other player's body, or would this calm MULE notice nobody here?
        control = v['control'] = []
        for name, dx, dy in PERCEIVE_SIDES:
            send(parts['control'], dict(SIDE=spot(dx, dy), FAR=CT.words([member[0] - R['far_m'], member[1], member[2]])))
            time.sleep(2)
            own = watch(ids[0], False)
            control.append(dict(side=name, records=own[-2:]))
            if own:
                break
    text = log(0)
    res = PERCEIVE_RESOURCE_RX.findall(text)
    lines = perceive_lines(text)
    stim = [l for l in lines if l.startswith('PERCEIVE stimuli')]
    buckets = [b for b in (perceive_bucket(l) for l in stim) if b]
    v.update(resource=res[:2], perceive_lines=lines[-8:], buckets=buckets[-4:], far_records=far_recs[-4:],
             made=[int(m.group(1)) for m in PERCEIVE_STIM_RX.finditer('\n'.join(stim))][-4:])
    check('perceive_resource_everlasting', any(float(life) == -1.0 for _, life, _ in res))
    check('perceive_stimulus_made', any(int(m.group(1)) >= 1 for m in PERCEIVE_STIM_RX.finditer('\n'.join(stim))))
    if control is not None and not any(c['records'] for c in control):
        why = "the MULE noticed nobody: the host's own Sam at the same four spots gave no record either (see sides and control)"
        live.skip('perceive_far_body_in_player_channel', why)
        live.skip('perceive_far_body_stimulus_has_player_id', why)
    else:
        check('perceive_far_body_in_player_channel', bool(far_recs))
        check('perceive_far_body_stimulus_has_player_id', bool(far_recs) and all(r['id'] != NO_ACTOR for r in far_recs))
    v['separation_m'] = seps
    check('perceive_separation_ge_150m_every_read', bool(seps) and min(seps) >= 150.0)
    v['far_m'] = far_m
    check('perceive_far_ge_25m', bool(far_m) and min(far_m) >= LAB_FAR_MIN_M)


def world_read(slot):
    """`worldmules` of this game: (rows by key, when, verb_answer) or (None, None, answer) unanswered."""
    mark = len(log(slot))
    # A missing key proves retirement only after the complete list's final summary, never after its first actor line.
    text, at, rtt = ask(slot, WORLD_VERB, PFX + r'WORLDMULE (?:\d+ member\(s\)|row=end\b)', 8)
    if not text:
        return None, None, dict(answered=False, line=None, why='no answer line')
    text = log(slot)[mark:]
    return worldmule_rows(text), at, verb_answer(text, 'WORLDMULE')


def camp_reentry(parts, P, v):
    # Leaving the other player's presence radius makes BOTH copies native. Instead leave the actor's range while
    # staying near the host, then prove that a previously adopted key disappeared only from the guest's tracked list.
    # The excursion point is computed from the followed members' places: a fixed offset from the start can stay inside
    # a member's KeepM when the camp is not centred on the porters (live 2026-12-12: a camp 60-120 m east of them, 200 m
    # east of the start was 98-139 m from its members, inside KeepM, so the guest retired nothing).
    name = CAMP_RETURN_CHECK[0]
    v['return'] = result = dict(before={}, retained={}, followed=[])
    def ready():
        host, guest = both(world_read)
        if host[0] is None or guest[0] is None:
            return False
        owned = retained_camp_epochs(host[0])
        followed = camp_return_followed(owned, host[0], guest[0])
        result['before'] = {key: owned[key] for key in followed}
        if not followed:
            return False
        porter = porter_read(0)[0]
        result['host_position'] = porter['position'] if porter else None
        result['departure'] = camp_departure(result['host_position'],
                                             [host[0][key].get('at') for key in sorted(followed) if host[0][key].get('at')])
        return result['departure']['at'] is not None
    if not until(ready, CAMP_RETURN_S, step=POLL_S):
        check(name, False)
        return
    target = result['departure']['at']
    send([('s1', 'puppet.ride', 'goto ' + CT.words(target))])
    def departed():
        porters = both(porter_read)
        positions = [p[0] and p[0]['position'] for p in porters]
        at = positions[1]
        result['away_position'] = at
        result['departed_porters'] = positions
        result['apart_m'] = CT.flat_m(*positions) if all(positions) else None
        host, guest = both(world_read)
        if (result['apart_m'] is None or result['apart_m'] > CAMP_RETURN_PARTNER_M or not at
                or CT.flat_m(at, target) > CAMP_RETURN_POSITION_M or host[0] is None or guest[0] is None):
            return False
        result['retained'] = camp_departed_epochs(result['before'], host[0], guest[0])
        return bool(result['retained'])
    if not until(departed, CAMP_RETURN_S, step=POLL_S):
        check(name, False)
        return
    send(parts['reenter'])
    def returned_position():
        porter, _, _ = porter_read(1)
        at = porter and porter['position']
        return at if at and CT.flat_m(at, P['camp_return']) <= CAMP_RETURN_POSITION_M else None
    at = until(returned_position, CAMP_RETURN_S, step=POLL_S)
    result['position'] = at
    last = set()
    def followed_twice():
        nonlocal last
        host, guest = both(world_read)
        followed = camp_return_followed(result['retained'], host[0], guest[0]) if host[0] is not None and guest[0] is not None else set()
        confirmed = followed & last
        result['followed'] = sorted(confirmed)
        last = followed
        return bool(confirmed)
    check(name, bool(at) and bool(until(followed_twice, CAMP_RETURN_S, step=POLL_S)))


def camp(ctx):
    stage = 'camp'; names = [n for n, _ in CHECKS[stage]]
    if S['camp_return']:
        names.append(CAMP_RETURN_CHECK[0])
    if not S['camp']:
        skip_stage(ctx, 'the camp stage needs MULESAM_CAMP=1: its configs (group_enemies, group_enemy_authority) differ and a mod without '
                        'that key refuses them', *names)
        return
    parts, P = script(stage, S), places(S); v = values(stage)
    ctx['marks'] = {s: len(log(s)) for s in (0, 1)}
    send(parts['prelude']); send(parts['place'])
    time.sleep(S['settle_s'] if first_settle[0] else 4); first_settle[0] = False
    probe = both(world_read)
    v['probe'] = [x[2] for x in probe]
    if not all(x[2]['answered'] for x in probe):
        skip_stage(ctx, 'the mod does not answer ' + WORLD_VERB + ' with a WORLDMULE line (' +
                   '; '.join(f's{i}: ' + str(x[2]['why']) for i, x in enumerate(probe) if not x[2]['answered']) + ')', *names)
        return
    check('camp_probe_answered', True)
    rows_of = lambda r: [x[0] or {} for x in r]
    seen = {}
    def shared():
        r = both(world_read); rows = rows_of(r); seen.update(rows=rows)
        return bool(set(rows[0]) & set(rows[1]))
    listed = until(shared, 40, step=1.0)
    check('camp_listed_both', listed)
    if not listed:
        raise StageEnd()
    t_list = time.monotonic()
    def same():
        r = both(world_read); rows = rows_of(r)
        seen.update(rows=rows, at=max((x[1] for x in r if x[1] is not None), default=None), res=world_same_player(*rows))
        return seen['res']['ok']
    ok = until(same, CAMP_SAME_S + 4, step=POLL_S)
    secs = round(seen['at'] - t_list, 2) if ok and seen.get('at') is not None else None
    v['same_player'] = dict(seconds=secs, **{k: seen['res'][k] for k in ('shared', 'differing')})
    check('camp_same_player_in_10s', bool(ok) and secs is not None and secs <= CAMP_SAME_S)
    pos = both(porter_read)
    p0 = pos[0][0]['position'] if pos[0][0] and pos[0][0]['position'] else P['camp0']
    p1 = pos[1][0]['position'] if pos[1][0] and pos[1][0]['position'] else P['camp1']
    maxes, asleep, wrong, near0, near1, end = [], set(), set(), set(), set(), time.monotonic() + CAMP_WINDOW_S
    adopting, adopted = {}, set()
    double, engaged0, engaged1 = set(), set(), set()
    frozen_seen, frozen_missing, puppet_seen, thawed = set(), set(), set(), {}
    calm_pairs = pairs = 0
    any_alert = False
    v['samples'] = []
    while time.monotonic() < end:
        reads = both(world_read); rows = rows_of(reads)
        young = world_not_adopted(*rows, adopting); adopted |= young
        _, calm = world_engaged(*rows)
        froz, thaw = world_frozen_puppets(*rows)
        frozen_seen |= set(froz); frozen_missing |= world_unfrozen_long(thaw, thawed, time.monotonic()); puppet_seen |= set(world_puppet_keys(*rows))
        if not calm: any_alert = True
        pairs += 1; calm_pairs += 1 if calm else 0
        v['samples'].append(dict(rows=rows, at=[r[1] for r in reads], adopting=sorted(young), calm=calm))
        asleep |= set(world_asleep_both(*rows))
        double |= set(world_double_claim(*rows))
        engaged0 |= {r['engaged'] for r in rows[0].values() if r.get('engaged')}
        engaged1 |= {r['engaged'] for r in rows[1].values() if r.get('engaged')}
        if calm:   # a fighting camp's copies move and its gate holds a mere-nearer hand-over (authority_camp.h gateFor)
            m = world_copy_max_m(*rows, skip=young)
            if m is not None:
                maxes.append(m)
            nb = world_by_nearness(rows[0], rows[1], p0, p1, skip=young)
            near0 |= set(nb['near0']); near1 |= set(nb['near1']); wrong |= set(nb['wrong'])
    v['window'] = dict(pairs=len(maxes), max_copy_m=max(maxes) if maxes else None, calm_pairs=calm_pairs, reads=pairs,
                       asleep_both=sorted(asleep), near_s0=sorted(near0), near_s1=sorted(near1), wrong=sorted(wrong),
                       porters=[p0, p1], not_followed_yet=sorted(adopted), double_claim=sorted(double), engaged=[sorted(engaged0), sorted(engaged1)],
                       frozen=sorted(frozen_seen), not_frozen=sorted(frozen_missing), alert=any_alert)
    if calm_pairs >= CAMP_MIN_PAIRS:
        check('camp_copies_within_2m_15s', len(maxes) >= CAMP_MIN_PAIRS and max(maxes) <= CAMP_COPY_M)
        check('camp_holders_by_nearness', bool(near0 or near1) and not wrong)
    else:
        why = ('the camp was not calm (%d of %d pairs calm; engaged %s): a fighting camp moves its copies and its gate holds a '
               'hand-over by rule (authority_camp.h gateFor), so these verdicts describe a calm camp only'
               % (calm_pairs, pairs, ', '.join(sorted((engaged0 | engaged1) - {None, '-'})) or 'unknown'))
        live.skip('camp_copies_within_2m_15s', why)
        live.skip('camp_holders_by_nearness', why)
    check('camp_none_asleep_in_both', not asleep)
    # D1: the copy another game holds is frozen by the game's own Occupied message (not merely an AI-asleep puppet), and the
    # lease releases it when this game stops following the camp. The alert hold is the camp gate's own reason, logged while the
    # camp fought (a fighting camp's copies move, so the calm-only nearness verdicts above are skipped, not weakened).
    check('camp_followed_puppets_frozen', bool(frozen_seen) and not frozen_missing)
    if any_alert:
        gate_lines = [l for l in (new(0, ctx['marks']) + new(1, ctx['marks'])).splitlines() if 'a nearer Sam was not given the camp' in l]
        v['alert_gate_lines'] = gate_lines[-4:]
        if gate_lines:
            check('camp_alert_gate_logged', any('caution or alert' in l for l in gate_lines))
        else:   # the gate only speaks when it refuses a nearer Sam
            live.skip('camp_alert_gate_logged', 'no nearer Sam was ever refused the camp while it was alert: there was no hold to observe')
    else:
        live.skip('camp_alert_gate_logged', 'the camp was calm for the whole window: there was no alert hold to observe')
    if S['camp_return']:
        camp_reentry(parts, P, v)
    sent = time.monotonic(); send(parts['act']); left = {}
    def gone():
        r = both(world_read); rows = rows_of(r)
        left.update(res=world_after_leave(*rows), at=max((x[1] for x in r if x[1] is not None), default=None), rows=rows)
        return left['res']['ok']
    ok = until(gone, CAMP_LEAVE_S + 4, step=POLL_S)
    v['leave'] = dict(seconds=round(left['at'] - sent, 2) if ok and left.get('at') is not None else None, **left.get('res', {}))
    check('camp_leave_in_8s', bool(ok) and left.get('at') is not None and left['at'] - sent <= CAMP_LEAVE_S)
    guest_rows = (left.get('rows') or [{}, {}])[1]
    thawed = sorted(k for k, r in guest_rows.items() if r.get('frozen') is True)
    v['frozen_after_leave'] = thawed
    check('camp_puppets_released_on_leave', bool(puppet_seen) and not thawed)


try:
    live.setup(configure, ())
    live.run_stages([('engage_s0', stage_of('engage_s0', engage(0))), ('engage_s1', stage_of('engage_s1', engage(1))),
                     ('switch', stage_of('switch', switch)), ('threat', stage_of('threat', threat)), ('hit', stage_of('hit', hit)), ('vitals', stage_of('vitals', vitals)), ('vitalslost', stage_of('vitalslost', vitalslost)),
                     ('spread', stage_of('spread', spread)), ('unable', stage_of('unable', unable)),
                     ('punch', stage_of('punch', punch)), ('swing', stage_of('swing', swing)), ('relay', stage_of('relay', relay)),
                     ('perceive', stage_of('perceive', perceive)), ('camp', stage_of('camp', camp)),
                     ('lost', stage_of('lost', lost))])   # last: s1 leaves the server
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
    try:
        report['last_lines'] = [CT.last_lines(log(s)) for s in (0, 1)]
    except Exception:
        pass
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
