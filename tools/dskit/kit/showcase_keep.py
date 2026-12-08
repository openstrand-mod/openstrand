"""Higgs and Cliff's WW1 soldiers for the showcase probe (probe_showcase.py): kept in their Boss Battle replays,
carried into the showcase's world save, restored, made beside the porter, counted and taken away again.

The route is the bosses smoke's, proven live one kind at a time (game_offsets.md "Higgs lab creation", "Warriors in
the open world"; bosses_smoke.py BOSSES_HIGGS=world, BOSSES_WARRIORS=world): Higgs (id 0x28000 alive 45 s) and
soldiers (one realized, alive 45 s). Its functions are bosses_smoke.py's own, taken from its source (the way its
tests take them, `route_scope`) and run against the probe's one copy; nothing of the smoke changes.

Interface (the probe calls these; `p` is the probekit Probe):
  needs(bosses)            {'titan': 6, 'whale': 1, 'soldier': 4, 'higgs': 1} -> the keeps, in keep order: ['soldier', 'higgs']
                           (ValueError above the limits: 8 soldiers, the mod's owned limit and the pool; 1 Higgs, the game's)
  baseline(kinds)          the probe's savebase arguments: 'ep3-28h' without keeps, else the full baseline's room save and the
                           world save ('full --only autosave6,manualsave0'; probekit splits the words)
  spawn_order(bosses)      the order the probe spawns in: catcher fights first (titans, the whale last), then soldiers, then Higgs
  keep_and_load(p, kinds)  before the showcase's ground step (stand-ins not started yet): from the room save the launch
                           took, each replay in turn (soldiers: code 36 -> 292; Higgs: code 34 -> 290): the private room
                           (terminal, Examine Figures), the replay, the keep (`warriorkeep` / `higgskeep`), the pause
                           menu's Return to Title Screen, the title's Load Game of the next save: between two replays the
                           room save again (autosave6, 2 UPs), after the last the world save (manualsave0 = ep3-28h, 1 UP);
                           the settled world, the porter at the save's place, `puppet.ride goto` AT (the showcase's open
                           ground, 1145 295 165) with the ground check. Both kept: soldiers first, then Higgs, and the
                           soldiers' `warriorkept` read after each load and in the world (`two_keeps`). Inside a replay
                           only the keep and its read, no listing or picture, then out at once (Higgs killed the
                           porter 20 s into play). Killed after the keep: the Game Over menu's Load row (2 DOWNs,
                           SHOWKEEP_GAMEOVER_DOWNS) and the same save row; the keep is judged in the world. A failed stage ends the probe (Stop: the world may be the replay's or
                           another save's; stopping the copy drops everything); a keep that arrives unusable in the right
                           world is recorded and left out (`usable`), the showcase goes on with the rest.
  restore(p, kinds)        in the settled world: `warriorrestore` (twice when the Ww1Rifle entity re-streams) and
                           `warriorkept` until the body stream is loaded; `higgsrestore` and `higgskept` until a fresh body.
                           {kind: ok}; spawn only the kinds that restored.
  spawn(p, kind, at, index) one soldier (`warriorat 1 X Y Z`, then `warriorbody`) or Higgs (`higgsat X Y Z 0`, index 0
                           only): ids, the place asked, the patrol path the mod took and how far it is; never raises
                           on a refusal (the answer is in the dict).
  census(p)                `humaninv` / `higgsinv`, `warriorbody`, and the boss probe (bossprobe_read actors): per owned id
                           live, LOD, position, distance from the porter, life where readable.
  cleanup(p, kinds)        only in a settled world: after a world change (a load, a Game Over, the mod's identities reset)
                           the ids are read again first and only the still-listed ones released; then `warriorrelease`,
                           `warriordrop`, `higgsrelease`, `higgsdrop` (each drop asked again while refused, three times).

In the probe: Probe(..., baseline(KINDS), ...); a first step `keeps` = keep_and_load + restore (before `ground`; the
stand-ins start in `crowd` as now); after the titans and the whale, spawn the soldiers, then Higgs, then census; at the
end cleanup(p, KINDS) before the catchers' own cleanup. Expected time: about 3.5 to 5 min
from the launch to the showcase's ground for one kind, 7 to 9 min for both; restore 0.5 to 2.5 min (body waits <= 120 s).

Facts this rests on (static and live):
- Patrol paths: `warriorat` takes the NEAREST loaded DSPatrolPath of the world registry to the point, at any distance
  (spawners.cpp nearestPath; no explicit path argument), creates the soldier at its node 0 and moves him to X Y Z. The
  heap read at this very spot (spawnprobe, 1145,295,165 on ep3-28h) listed 148 paths, the nearest first node at
  1276,110,137 (227 m), the MULE camp's at 1401,204 (272 m). So a soldier can be asked for at the showcase; what his
  patrol AI does with a route 230 m away is unknown (he may walk back to it). Realization needs the porter within 680 m
  (236 m while a catcher fight runs): he stands beside the porter. If the mod refuses with 'no loaded patrol path', the
  proven place is the MULE camp checkpoint 1370,216,150 (ground 138.1; MULEs 40 m west attack the porter there).
- Two keeps: the mod holds them in two separate states (spawners.cpp WarriorState / HiggsState); neither keep refuses
  while the other is held and a world change resets only owned actors, never a keep. Whether the held soldier objects
  stay intact through a second replay's load and unload is not known: the route reads them after each load.
- Group play: the proven runs ran with openstrand-server and its relay up and s0 configured for group play
  (group_live standard config: server, online_server, relay broadcast, others 32), s0 alone. The showcase's server and
  relay may run from the launch on; the stand-ins (coop-swarm) start only after keep_and_load (the crowd step).
"""
import ast, json, math, os, re, time
from pathlib import Path

KIT = Path(__file__).resolve().parent
SOURCE = KIT / 'bosses_smoke.py'
ROOM_SAVE, WORLD_SAVE = 'autosave6', 'manualsave0'   # the full baseline: the facility beside a terminal (every boss beaten); ep3-28h byte for byte
ROOM_SAVE_PLACE = (-439.58, 264.16, 136.52)          # the porter after the room save's load (warriors-world, before the room)
SHOWCASE_AT = (1145.0, 295.0, 165.0)                  # probekit OUTDOORS: the open ground by Lake Knot (he lands at 148.9)
CAMP_AT = (1370.0, 216.0, 150.0)                      # the proven soldier place: MULE camp checkpoint, ground 138.1
CODES = {'soldier': '36', 'higgs': '34'}              # Boss Battle rows: Cliff WW1 (mission 25320), Higgs (20615)
KEEP_ORDER = ('soldier', 'higgs')
LIMITS = {'soldier': 8, 'higgs': 1}
HIGGS_ID = '0x28000'
ACTOR_ID = 0x1fffff

# ---- what the probe asks before anything runs (game-free) ---------------------------------------------------------
def parse_bosses(text):
    """'titan:6,whale:1,soldier:4,higgs:1' -> {kind: count} (SHOWCASE_BOSSES' form)."""
    out = {}
    for part in filter(None, (p.strip() for p in (text or '').split(','))):
        kind, _, n = part.partition(':')
        out[kind.strip()] = int(n) if n.strip() else 1
    return out


def needs(bosses):
    """The keeps BOSSES (kind -> count) needs, in keep order (soldiers first, then Higgs). ValueError above a limit."""
    for kind, most in LIMITS.items():
        if int(bosses.get(kind) or 0) > most:
            raise ValueError(f'{kind}: at most {most} ({"one Higgs at a time: the game" if kind == "higgs" else "the mod owns 8 warriors, the pool has 8"})')
    return [k for k in KEEP_ORDER if int(bosses.get(k) or 0) > 0]


def baseline(kinds):
    """savebase arguments for s0: the showcase's own world, or the room save with the world save beside it (older, so
    the launch's Continue takes the room save; the route loads the world save by name)."""
    return f'full --only {ROOM_SAVE},{WORLD_SAVE}' if kinds else 'ep3-28h'


def spawn_order(bosses):
    """Kinds in spawn order: catcher fights first (titans and any other catcher, the whale last), then soldiers, then Higgs."""
    kinds = [k for k, n in bosses.items() if n]
    catchers = [k for k in kinds if k not in ('whale', 'soldier', 'higgs')]
    return catchers + [k for k in ('whale', 'soldier', 'higgs') if k in kinds]


def plan(kinds, at=SHOWCASE_AT):
    """The route as (leg, what, command) rows, game-free: what --dry prints and the tests check."""
    rows = [('start', 'the watcher of fact 12 and boss lives (map mode)', c) for c in ('replaylog 1', 'replay 0', 'bosslife 1')]
    rows.append(('start', 'until the room save is played (UI state gameplay, world)', 'puppet.ui state'))
    for i, kind in enumerate(kinds):
        last = i == len(kinds) - 1
        code = CODES[kind]
        rows += [(kind, 'private room: terminal, Private Room, Examine Figures', 'pad terminal + room + tap 4'),
                 (kind, f'the replay (code {code}, sent as {int(code) + 256} first)', f'replaycode {int(code) + 256}'),
                 (kind, 'its load, Resume Game, skips', 'pad Resume Game / Skip')]
        if kind == 'soldier':
            rows += [(kind, 'the battlefield inventory: the MuleType 4 resource', 'humaninv'),
                     (kind, 'keep the battle warriors\' resource', 'warriorkeep 0xRESOURCE'), (kind, 'intact (a Game Over may refuse it)', 'warriorkept')]
        else:   # no inventory listing: Higgs kills the porter about 20 s into play
            rows += [(kind, 'keep Higgs', 'higgskeep'), (kind, 'intact (a Game Over may refuse it)', 'higgskept')]
        save = WORLD_SAVE if last else ROOM_SAVE
        rows += [(kind, 'at once: pause menu: System, Return to Title Screen, OK', 'pad quit recipe'),
                 (kind, f'title: Load Game, {save} ({"1 UP: the last row" if last else "2 UPs"}), ENTER', 'pad Load Game'),
                 (kind, f'or, killed after the keep: Game Over menu Load ({GAMEOVER_LOAD_DOWNS} DOWNs), the same row, ENTER', 'pad Game Over Load'),
                 (kind, 'the settled world, fact 12 zero', 'puppet.ui state'), (kind, f'the porter at {save}\'s place', 'muleat 1')]
        if not last and kind == 'soldier':
            rows.append((kind, 'two keeps: the soldiers after the room save\'s load', 'warriorkept'))
    if kinds:
        rows += [('ground', 'the showcase\'s open ground', 'puppet.ride goto ' + ' '.join(f'{v:g}' for v in at)), ('ground', 'standing on it', 'muleat 1')]
        rows += [('world', 'kept in the world', 'warriorkept' if k == 'soldier' else 'higgskept') for k in kinds]
    return rows


# ---- the bosses smoke's route functions, run against the probe ----------------------------------------------------
FUNCTIONS = (
    'steps', 'settle', 'ui', 'pad_done', 'picture', 'room_step', 'enter_room', 'controllable', 'menu_up', 'through_loading', 'started',
    'probe_brief', 'room_settled', 'settle_room', 'game_over_screen', 'back_to_room', 'world_settled', 'replay_state', 'replay_idle',
    'roomexit_receipt', 'roomexit_leave', 'loading_now', 'roomload_receipt', 'storyload_receipt', 'ground_verdict', 'porter_place',
    'porter_ground', 'storyload_title', 'storyload_picked', 'storyload_ask', 'storyload_place', 'save_number', 'save_time', 'list_ups',
    'bossstate_read', 'bossstate_brief', 'human_inventory', 'warrior_resource', 'warriorat_receipt', 'warriorrelease_receipt', 'warrior_gone',
    'warriors_command', 'warriors_health', 'warriors_step', 'warriors_inventory', 'inventory_brief', 'warriors_leave', 'warriors_choose', 'warriors_arrive',
    'warriorkeep_receipt', 'warriorkept_receipt', 'warriorrestore_receipt', 'warriorbody_receipt', 'warriordrop_receipt', 'warworld_step',
    'warworld_kept', 'warworld_keep', 'warworld_exit', 'warworld_restore', 'higgs_end', 'higgs_receipt', 'higgsinv_read', 'higgskeep_receipt',
    'higgskept_receipt', 'higgsrestore_receipt', 'higgsat_receipt', 'higgsrelease_receipt', 'higgsdrop_receipt', 'higgs_vitals', 'higgs_step',
    'higgs_command', 'higgs_inventory', 'higgs_kept', 'higgs_arrive', 'higgs_look', 'higgs_keep', 'higgs_exit', 'higgs_landed', 'higgs_restore')
CONSTANTS = (   # in the smoke's source order; the environment is not read (BOSSES_* never changes the showcase)
    'WARRIORS_M', 'WARWORLD_AT', 'WARWORLD_OBSERVE', 'WARWORLD_SHOTS', 'WARWORLD_BODY_WAIT', 'WORLD_PLACES', 'OPEN_GROUND', 'STORYLOAD_SAVE',
    'STORYLOAD_VIA', 'STORYLOAD_TITLE_ROW', 'STORYLOAD_TAKEN', 'GROUND_TOL', 'GROUND_RADIUS', 'GROUND_WAIT', 'GROUND_HOP', 'BASELINE_DIR',
    'ROOMEXIT_SETTLE', 'ROOMEXIT_WAIT', 'ROOMEXIT_TRIES', 'HIGGS_M', 'HIGGS_PHASE', 'HIGGS_OBSERVE', 'HIGGS_SHOTS', 'HIGGS_AT', 'HIGGS_BODY_WAIT',
    'ARENAKEEP_QUIT', 'TITLE_ROW', 'ROOM_PATH', 'ROOM_DISCOVER', 'ROOM_ENTRY', 'ROOM_SUB', 'ROOM_STEPS', 'DISCOVER_STEPS', 'ROOM_MENU', 'SKIP',
    'SKIP_TRIES', 'RESUME', 'LOAD_TRIES', 'NOT_TICKING_TRIES', 'WAITUI', 'ROOM_BUSY', 'ROUTE_LOG', 'ROOMEXIT_RETRY', 'BOSSSTATE_END',
    'BOSSHIT_END', 'ACTOR_ID', 'WARRIOR_LOG', 'HUMANINV_END', 'WARRIORAT_END', 'WARRIORRELEASE_END', 'WARWORLD_LOG', 'WARRIOR_GATE',
    'WARRIORKEEP_END', 'WARRIORKEPT_END', 'WARRIORRESTORE_END', 'WARRIORDROP_END', 'WARRIORBODY_END', 'WARWORLD_MILESTONES', 'HIGGS_LOG',
    'HIGGS_GATE', 'HIGGSINV_END', 'HIGGS_ENDS', 'HIGGS_MILESTONES', 'HIGGS_KIND', 'HIGGS_CONFIG', 'DEATH')


class _Os:   # the smoke's `os` for its constants: real paths, no environment
    path = os.path
    environ = {}
    sep = os.sep


def route_scope(primitives, source=None):
    """bosses_smoke.py's route FUNCTIONS and CONSTANTS, compiled from its source into one namespace with PRIMITIVES
    (ds, log, until, time, runtime, live, probe_read ...) for the names the smoke takes from its own run. KeyError when
    the smoke no longer has one of them (renamed: update FUNCTIONS)."""
    tree = ast.parse(source if source is not None else SOURCE.read_text())
    s = dict(re=re, os=_Os, __builtins__=__builtins__)
    s.update(primitives)
    found = set()
    for node in tree.body:   # functions first (constants call `steps`), then the constants in source order
        if isinstance(node, ast.FunctionDef) and node.name in FUNCTIONS:
            exec(compile(ast.Module([node], []), str(SOURCE), 'exec'), s); found.add(node.name)
    for node in tree.body:
        if isinstance(node, ast.Assign) and any(getattr(t, 'id', '') in CONSTANTS for t in node.targets):
            exec(compile(ast.Module([node], []), str(SOURCE), 'exec'), s); found.update(getattr(t, 'id', '') for t in node.targets)
    # the title route's target (keep_and_load points it at each save in turn): the world save by default
    s.setdefault('STORYLOAD_LIST', ['tap UP', 'wait 700']); s.setdefault('STORYLOAD_NEAR', list(s['WORLD_PLACES'][WORLD_SAVE]) + [60.0])
    missing = sorted(set(FUNCTIONS + CONSTANTS) - found)
    if missing: raise KeyError(f'bosses_smoke.py no longer has {missing}')
    s.update(primitives)   # the probe's own primitives win over anything of the same name
    return s


def unresolved(scope):
    """Global names the loaded functions read that the scope does not hold (a wiring check, game-free)."""
    import builtins, dis
    names = set()
    def walk(code):
        for ins in dis.get_instructions(code):
            if ins.opname in ('LOAD_GLOBAL', 'LOAD_NAME'): names.add(ins.argval)
        for c in code.co_consts:
            if hasattr(c, 'co_code'): walk(c)
    for name in FUNCTIONS: walk(scope[name].__code__)
    return sorted(n for n in names if n not in scope and not hasattr(builtins, n))


class _Runtime:
    def __init__(self, p): self.p = p; self.active = {0: getattr(p, 'run_tag', 'run')}
    def no_faults(self, slot, launches): return self.p.faults() == 0


class _Live:
    def __init__(self, ui): self._ui = ui
    def wait_ui(self, slot, predicate, timeout, step=.25):
        end = time.monotonic() + timeout
        while True:
            state = self._ui(slot)
            if state and predicate(state): return state
            if time.monotonic() >= end: return None
            time.sleep(1.5)


def scope_for(p):
    """The route namespace for probe P's copy s0 (made once per probe)."""
    if getattr(p, '_showkeep_scope', None) is not None: return p._showkeep_scope
    from group_live import until, NOT_TICKING, NOT_TICKING_MARK
    def ds(slot, *args):
        if slot != 0: raise RuntimeError('showcase_keep drives one copy, s0')
        out = p.ds(*args, timeout=120 if args and args[0] == 'shot' else 600) or ''
        if 'still pending' in out: raise RuntimeError(f'{out[-200:]} ({NOT_TICKING_MARK})')
        return out
    def log(slot=0): return p.log()
    def probe_read(kind, *args):
        try: return json.loads(p.reader('bossprobe_read.py', kind, *args).strip().splitlines()[-1])
        except Exception as e: return dict(error=str(e)[-400:])
    s = route_scope(dict(ds=ds, log=log, until=until, time=time, NOT_TICKING=NOT_TICKING, NOT_TICKING_MARK=NOT_TICKING_MARK,
                         runtime=_Runtime(p), probe_read=probe_read, WARWORLD_LOAD=True, HIGGSWORLD=True))
    s['live'] = _Live(s['ui'])
    p._showkeep_scope = s
    return s


def state_of(p):
    st = p.report.setdefault('keeps', {})
    return st


# ---- keep_and_load -------------------------------------------------------------------------------------------------
def _target(s, save, near, radius=60.0):
    """Point the smoke's title route at SAVE: its row in Load Game's list (list_ups over the seeded saves) and where the
    porter must stand after it."""
    ups, why = s['list_ups'](save, [ROOM_SAVE, WORLD_SAVE])
    if 'unread' in why:   # no headers here: the known order, manualsave0 older than autosave6
        ups, why = {ROOM_SAVE: 2, WORLD_SAVE: 1}[save], why + '; the known order taken'
    s['STORYLOAD_SAVE'] = save; s['STORYLOAD_LIST'] = ['tap UP', 'wait 700'] * ups
    s['STORYLOAD_NEAR'] = list(near) + [radius]
    return dict(save=save, ups=ups, order=why)


def _replay(s, kind, seen):
    """Into the room and the replay of KIND (map_code's own sequence): whether the replay is in play."""
    code = CODES[kind]
    seen['room_entered'] = s['enter_room'](0, seen)
    seen['room_lines'] = re.findall(r'^REPLAY[^\n]*', s['log'](0), re.M)[-6:]
    if not seen['room_entered']: seen['started_with'] = None; seen['in_play'] = False; return False
    for asked in (str(int(code) + 256), code):
        mark = len(s['log'](0))
        s['ds'](0, 'cmd', 'puppet.cargo', 'replaycode', asked)
        if s['until'](lambda: s['started'](0, mark), 60):
            seen['started_with'] = asked; break
    else:
        seen['started_with'] = None
    seen['in_play'] = bool(seen['started_with']) and s['through_loading'](0, seen)
    return seen['in_play']


GAMEOVER_LOAD_DOWNS = int(os.environ.get('SHOWKEEP_GAMEOVER_DOWNS', '2'))   # a replay's Game Over menu: Return to Private Room,
# Load Latest Save Data (the replay's own checkpoint again), Load (its save list, the title's order), ...
DYING = ('GameOver', 'PlayerDied', 'Annihilation')


def _note(out, name, **fields):
    """A step of the record without the UI read and picture warriors_step / higgs_step take (seconds the boss uses):
    an `ok_` field that is false fails it, the first failure names `failed`."""
    failed = [k for k, v in fields.items() if k.startswith('ok_') and not v]
    out['steps'].append(dict(step=name, **fields, ok=not failed, failed=failed))
    if failed and 'failed' not in out: out['failed'] = name
    return not failed


def _fast_keep(s, kind, out):
    """The keep inside the replay, nothing else: soldiers `humaninv` (the battle resource), `warriorkeep`, `warriorkept`
    (an owned warrior released); Higgs `higgskeep`, `higgskept`. A kept read the Game Over refuses is fine: the keep is
    read again in the world, which is what counts. The keep's facts."""
    if kind == 'soldier':
        inventory = s['warriors_inventory'](out, 'battlefield'); chosen = s['warrior_resource'](inventory)
        out['findings']['battle_resource'] = chosen and dict(resource=chosen['resource'], uuid=chosen['UUID'], free=chosen['free'])
        keep = out['keep'] = s['warriorkeep_receipt'](s['warriors_command'](out, 'warriorkeep', *([chosen['resource']] if chosen else []),
                                                                            wait=20, until_text=s['WARRIORKEEP_END']))
        kept = s['warworld_kept'](out) if keep['ok'] else None
        if kept and kept['owned']: s['warriors_command'](out, 'warriorrelease', wait=20, until_text=s['WARRIORRELEASE_END'])
        out['findings']['kept'] = keep['ok']
        return dict(resource=keep['resource'], objects=keep['objects'], refusal=keep['refused'], lines=keep['lines'][-12:], ready=keep['ok'],
                    kept_state=kept and kept['state'], kept_refused=kept and kept['refused'], game_over=None)
    keep = out['keep'] = s['higgskeep_receipt'](s['higgs_command'](out, 'higgskeep'))
    kept = s['higgs_kept'](out) if keep['ready'] else None
    if kept and kept['body']: out['kept_body'] = kept['body']   # a fresh stream after the restore has another object
    out['findings'].update(kept=keep['ready'], keep_refusal=keep['refused'] or None)
    return dict(objects=keep['objects'], slots=keep['slots'], arrays=keep['arrays'], refusal=keep['refused'], lines=keep['lines'][-12:],
                ready=keep['ready'], kept_state=kept and kept['state'], kept_refused=kept and kept['refused'], game_over=None)


def gameover_load(s, seen):
    """The smoke's back_to_room, here: a Game Over in the replay after the keep. The menu's Load row
    (GAMEOVER_LOAD_DOWNS, SHOWKEEP_GAMEOVER_DOWNS), the save list's row as the title's (STORYLOAD_LIST), ENTER; then a
    confirm, the loading screen's Resume Game and cutscenes until the world. True in the world; a settled private room
    is left to the caller (the smoke's own from-the-room load); a Game Over or the title again is a failure."""
    ui, step = s['ui'], s['room_step']
    route = seen.setdefault('gameover', dict(downs=GAMEOVER_LOAD_DOWNS, save=s['STORYLOAD_SAVE']))
    state = step(0, route, 'gameover-menu-load', ['tap DOWN', 'wait 700'] * GAMEOVER_LOAD_DOWNS + ['tap ENTER', 'wait 3000'], 'Game Over menu: Load')
    if s['room_settled'](state) or 'BossBattle' in state and 'GameOver' not in state:   # not the save list: no more keys
        route['landed'] = state[:240]
        if not s['room_settled'](state): route['refused'] = 'the replay again: ' + state[:120]
        return 'refused' not in route
    step(0, route, 'gameover-list', s['STORYLOAD_LIST'] + ['wait 800'], f"save list: {s['STORYLOAD_SAVE']} expected")
    step(0, route, 'gameover-pick', ['tap ENTER', 'wait 2500'], 'save list: ENTER')
    states = route['after'] = []; dialogs = 0; state = ''
    for _ in range(s['LOAD_TRIES'] + s['NOT_TICKING_TRIES']):
        state = ui(0)
        if s['controllable'](state) and not any(f in state for f in ('PrivateRoom', 'BossBattle') + DYING): break
        if s['room_settled'](state): break
        if 'BossBattle' in state and s['controllable'](state): states.append(state[:160]); route['refused'] = 'the replay again: ' + state[:120]; break
        if 'ui_game_over_menu_view' in state or 'TitleMenu' in state or ' page=8' in state: states.append(state[:160]); route['refused'] = state[:160]; break
        if 'ui_common_dialogue' in state or 'CommonDialogue' in state or ' page=6' in state:
            step(0, route, f'gameover-confirm-{dialogs}', ['tap ENTER', 'wait 2500'] if dialogs == 0 else ['tap LEFT', 'wait 600', 'tap ENTER', 'wait 2500'],
                 'confirm (ENTER, then LEFT+ENTER)')
            dialogs += 1
        elif 'ui_demo_pause_menu_view' in state: s['pad_done'](0, ['tap RIGHT', 'wait 600', 'tap ENTER', 'wait 1500'])
        elif state.startswith('UI state: loading') or 'ui_loading_screen_menu_view' in state: s['pad_done'](0, [s['RESUME'], s['settle'](1000, '!loading')])
        elif 'Cutscene' in state or state.startswith('UI state: cutscene'): s['pad_done'](0, [s['SKIP'].format(1500), s['settle'](1000, '!cutscene')])
        else: s['time'].sleep(3)
        states.append(state[:160])
    route['landed'] = state[:240]
    return 'refused' not in route


def _leave(s, kind, out, step):
    """From the replay to the settled world of the save the title route was pointed at: the quit, Load Game (or, after
    a Game Over, the menu's Load: gameover_load), the world, fact 12, the porter at its place. Whether it held."""
    state = s['ui'](0)
    if any(f in state for f in DYING):   # dying: no key until the Game Over menu itself is up
        out['game_over_in_replay'] = state[:160]
        s['until'](lambda: 'ui_game_over_menu_view' in s['ui'](0), 60, 2)
    where = (s['warworld_exit'] if kind == 'soldier' else s['higgs_exit'])(out)
    if not where: return False
    command = lambda *words, **how: s['warriors_command'](out, *words, **how)
    if not (s['storyload_ask'](out, where, command, step) and s['roomexit_leave'](out, 'world', command, step)): return False
    stand = s['storyload_place'](out)
    return step(f'{kind}-landed-{s["STORYLOAD_SAVE"]}', **stand, save=s['STORYLOAD_SAVE'], world_state=s['ui'](0)[:240],
                ok_place_read=bool(stand['here']), ok_still=stand['still'], ok_near=stand['near'] is not False, ok_level=stand['level'] is not False)


def _kept_row(s, kind, out, where):
    """One read of a keep. `held`: what the restore needs, as the smoke judges it after a load (soldiers: intact, or
    restorable with every held object the same; Higgs: every held object still referenced)."""
    if kind == 'soldier':
        k = s['warworld_kept'](out); state = str(k['state'] or '')
        usable = k['intact'] or state.startswith('restorable') or 'names another config or unit config' in state
        return dict(where=where, held=usable and k['held_same'] and not k['nothing_kept'], intact=k['intact'], state=k['state'], held_same=k['held_same'],
                    objects=k['held_count'], stream=k['stream'], refused=k['refused'], lines=k['lines'][:12])
    k = s['higgs_kept'](out)
    return dict(where=where, held=k['held_referenced'] and not k['nothing_kept'], intact=k['intact'], state=k['state'], objects=k['held_count'],
                stream=k['stream'], refused=k['refused'], lines=k['lines'][:12])


def keep_and_load(p, kinds, at=SHOWCASE_AT):
    """See the module text. Returns the keeps' record (also p.report['keeps']); a failed stage raises probekit.Stop."""
    from probekit import Stop
    kinds = [k for k in KEEP_ORDER if k in kinds]
    st = state_of(p); st.update(kinds=kinds, at=list(at), plan=[list(r) for r in plan(kinds, at)])
    if not kinds: return st
    if p.dry:
        print(f'  (showcase_keep: {", ".join(kinds)} kept through their replays, then {WORLD_SAVE} loaded by name; '
              f'baseline {baseline(kinds)})')
        for leg, what, command in plan(kinds, at):
            if command.split()[0] in ('replaylog', 'replay', 'bosslife', 'replaycode', 'humaninv', 'warriorkeep', 'warriorkept', 'higgsinv',
                                      'higgskeep', 'higgskept', 'muleat'):
                p.ds('cmd', 'puppet.cargo', *command.split())
            elif command.startswith('puppet.'):
                file, *verb = command.split(); p.ds('cmd', file, *verb)
            else: print(f'  ({leg}: {what}: {command})')
        return st
    s = scope_for(p); t0 = time.monotonic()
    s['back_to_room'] = lambda slot, seen: gameover_load(s, seen)   # warriors_leave's Game Over branch: to the next save, not the room
    outs = st['routes'] = {}
    two = st['two_keeps'] = [] if len(kinds) == 2 else None
    failed = None
    try:
        for c in (('replaylog', '1'), ('replay', '0'), ('bosslife', '1')):
            s['ds'](0, 'cmd', 'puppet.cargo', *c); time.sleep(2)
        st['playing'] = bool(s['until'](lambda: s['world_settled'](s['ui'](0)), 120, 3))   # recorded, not judged (the smoke's launch)
        for i, kind in enumerate(kinds):
            last = i == len(kinds) - 1
            st.setdefault('targets', {})[kind] = _target(s, WORLD_SAVE if last else ROOM_SAVE,
                                                         s['WORLD_PLACES'][WORLD_SAVE] if last else ROOM_SAVE_PLACE)
            seen = st.setdefault('rooms', {}).setdefault(kind, {})
            in_play = _replay(s, kind, seen)
            out = outs[kind] = dict(code=CODES[kind], prefix='warriors' if kind == 'soldier' else 'higgs', steps=[], findings={}, inventories={})
            if kind == 'soldier':
                step = lambda name, **f: s['warworld_step'](outs['soldier'], name, **{k: v for k, v in f.items() if k != 'fault_records'})
            else:
                step = lambda name, **f: s['higgs_step'](outs['higgs'], name, **f)
            # Inside the replay the boss fights the porter (Higgs killed him 20 s into play): only the keep, at once.
            keep = _fast_keep(s, kind, out) if in_play else None
            _note(out, f"{out['prefix']}-replay", started_with=seen.get('started_with'), play_state=seen.get('play_state'),
                  ok_room_entered=bool(seen.get('room_entered')), ok_replay_started=bool(seen.get('started_with')), ok_in_play=in_play)
            if not in_play: failed = f"{out['prefix']}-replay"; break
            if not _note(out, f"{out['prefix']}-keep", **keep, ok_ready=keep['ready']): failed = f"{out['prefix']}-keep"; break
            if not _leave(s, kind, out, step): failed = out.get('failed') or f'{kind}: the way out'; break
            if two is not None: two.append(_kept_row(s, 'soldier', outs['soldier'], f'after the load of {s["STORYLOAD_SAVE"]}'))
            p.flush()
        if not failed:
            out = outs[kinds[-1]]
            step = (lambda name, **f: s['warworld_step'](outs['soldier'], name, **f)) if kinds[-1] == 'soldier' else \
                   (lambda name, **f: s['higgs_step'](outs['higgs'], name, **f))
            ground = s['porter_ground'](out, list(at), goto=True)
            state = s['ui'](0)
            if not step('keeps-ground', **{k: v for k, v in ground.items() if k not in ('goto',)}, at=list(at), world_state=state[:240],
                        ok_goto_done=bool(ground['goto'] and ground['goto']['done']), ok_on_the_ground=ground['grounded'],
                        ok_world_settled=s['world_settled'](state)): failed = 'keeps-ground'
            st['porter'] = ground['here']
            st['kept_world'] = {k: _kept_row(s, k, outs[k], 'the world') for k in kinds}
            if two is not None: two.append(st['kept_world']['soldier'])
    except Exception as e:
        failed = f'showcase_keep error: {e!r}'[-300:]
    st['seconds'] = round(time.monotonic() - t0); st['failed'] = failed
    st['landed_mark'] = len(s['log'](0))
    if two is not None:
        st['two_keeps_answer'] = None if not two else ('both held: the soldiers\' objects stayed held through the Higgs replay and both loads'
                                                        if all(r['held'] for r in two) else
                                                        'the second replay changed the soldier keep: ' + '; '.join(f"{r['where']}: {r['state']}" for r in two))
    st['usable'] = [k for k, r in (st.get('kept_world') or {}).items() if r['held']] if not failed else []
    # A failed route ends the probe (the world may be the replay's or another save's); a keep that came out unusable in
    # the right world does not: the showcase goes on without that kind (st['usable']).
    p.record('keeps kept and the world loaded', 'showcase_keep.keep_and_load ' + ','.join(kinds),
             [f'{k}: ' + str(r['state']) for k, r in (st.get('kept_world') or {}).items()] + ([f'failed: {failed}'] if failed else []),
             'ok' if not failed and st['usable'] == kinds else 'unexpected', kind='native', stop=True if failed else False)
    return st


# ---- restore, spawn, census, cleanup -------------------------------------------------------------------------------
def restore(p, kinds):
    """In the settled world after keep_and_load: the soldiers' unit (and their weapon) and Higgs's unit and a fresh
    body. {kind: ok}, recorded; a kind that did not restore is the probe's to leave out (the mod refuses its spawn)."""
    kinds = [k for k in KEEP_ORDER if k in kinds and (p.dry or k in (state_of(p).get('usable') or []))]; st = state_of(p); done = st['restored'] = {}
    if not kinds: return done
    if p.dry:
        for k in kinds:
            for c in (['warriorkept', 'warriorrestore', 'warriorkept', 'humaninv'] if k == 'soldier' else ['higgskept', 'higgsinv', 'higgsrestore', 'higgskept']):
                p.ds('cmd', 'puppet.cargo', c)
        return {k: True for k in kinds}
    s = scope_for(p)
    for k in kinds:
        out = st['routes'][k]
        try:
            if k == 'soldier':
                ok, live = s['warworld_restore'](out); st['live_before'] = sorted(live)
                done[k] = bool(ok)
            else:
                if not out.get('kept_body'):   # the replay's read was refused (a Game Over): the held body, read here before the restore
                    out['kept_body'] = s['higgs_kept'](out)['body']
                done[k] = bool(s['higgs_restore'](out)) and bool(out['findings'].get('body_loaded'))
        except Exception as e:
            out['error'] = repr(e)[-300:]; done[k] = False
    p.flush()
    bad = [k for k, ok in done.items() if not ok]
    p.record('keeps restored in the world', 'showcase_keep.restore ' + ','.join(kinds),
             [f"{k}: {'restored' if ok else (st['routes'][k].get('failed') or 'not restored')}" for k, ok in done.items()],
             'unexpected' if bad else 'ok', kind='native', stop=False)
    return done


PATROL = re.compile(r'^SPAWN warriorat patrol (0x[0-9a-f]+) first (-?[\d.]+),(-?[\d.]+),(-?[\d.]+)', re.M)


def patrol_finding(text, point):
    """The patrol path `warriorat` took (its node 0 is where the native made the soldier before the move) and its
    distance from the asked point, or None."""
    m = PATROL.search(text or '')
    if not m: return None
    first = [float(v) for v in m.groups()[1:]]
    return dict(path=m.group(1), first=first, metres=round(math.dist(first[:2], point[:2]), 1) if point else None)


def spawn(p, kind, at, index=0):
    """One soldier or Higgs at AT (X, Y, Z: the ground there). A dict: kind, index, at, made, id(s), the refusal, the
    patrol path (soldiers), realized (soldiers, `warriorbody` 3 s after), life (Higgs). Never raises on a refusal."""
    st = state_of(p); rows = st.setdefault('spawned', []); at = [round(float(v), 2) for v in at]
    row = dict(kind=kind, index=index, at=at, made=False, ids=[], id=None)
    words = (['warriorat', 1, *at] if kind == 'soldier' else ['higgsat', *at, 0])
    if kind == 'higgs' and (index or any(r['kind'] == 'higgs' and r['made'] for r in rows)):
        row.update(refused='one Higgs at a time (the game): not asked'); rows.append(row); return row
    if kind not in KEEP_ORDER: raise ValueError(f'showcase_keep.spawn: {kind} is not a kept kind')
    if p.dry:
        p.ds('cmd', 'puppet.cargo', *map(lambda v: f'{v:g}' if isinstance(v, float) else str(v), words))
        if kind == 'soldier': p.sleep(3); p.ds('cmd', 'puppet.cargo', 'warriorbody')
        row['made'] = None; rows.append(row); return row
    if kind not in (st.get('routes') or {}):
        row.update(refused=f'{kind} was not kept'); rows.append(row); return row
    s = scope_for(p); out = st['routes'][kind]
    try:
        if kind == 'soldier':
            ask = lambda: s['warriors_command'](out, *map(lambda v: f'{v:g}' if isinstance(v, float) else str(v), words), wait=30, until_text=s['WARRIORAT_END'])
            text = ask(); r = s['warriorat_receipt'](text); waits = 0
            while waits < 5 and r['clean_refusal'] and any('no loaded patrol path' in l for l in r['refused']):   # streaming after a move (ww6)
                waits += 1; time.sleep(15); text = ask(); r = s['warriorat_receipt'](text)
            row.update(ids=r['ids'], id=r['ids'][0] if r['ids'] else None, made=r['made'], refused=r['refused'] or None, bad_state=r['bad_state'],
                       patrol=patrol_finding(text, at), patrol_waits=waits, lines=r['lines'][-8:])
            if r['ids']:
                time.sleep(3)
                body = s['warriorbody_receipt'](s['warriors_command'](out, 'warriorbody', wait=15, until_text=s['WARRIORBODY_END']))
                row.update(realized=body['realized'], promoted=body['promoted'], body_lines=body['lines'][-6:])
        else:
            r = s['higgsat_receipt'](s['higgs_command'](out, 'higgsat', *(f'{v:g}' for v in at), 0, wait=30))
            row.update(ids=[r['id']] if r['id'] else [], id=r['id'], made=r['created'], refused=r['refused'] or None, life=r['life'], phase=r['phase'],
                       creation_failed=r['creation_failed'], lines=r['lines'][-8:])
    except Exception as e:
        row['error'] = repr(e)[-300:]
    rows.append(row); p.flush()
    return row


def census(p):
    """Every owned soldier and Higgs: live in its pool, realized, position and distance (the boss probe's actor rows),
    life where readable. {'soldiers': [...], 'higgs': {...} or None, 'porter_blood'}."""
    st = state_of(p); kinds = st.get('kinds') or []
    if p.dry:
        for c in (['humaninv'] if 'soldier' in kinds else []) + (['warriorbody'] if 'soldier' in kinds else []) + (['higgsinv'] if 'higgs' in kinds else []):
            p.ds('cmd', 'puppet.cargo', c)
        p.reader('bossprobe_read.py', 'actors'); return {}
    if not st.get('routes'): return {}
    kinds = [k for k in kinds if k in st['routes']]
    s = scope_for(p); out = st['routes'].get('soldier') or st['routes'].get('higgs')
    # `higgsinv` is `humaninv` and his own lines: every actor of both kinds is in its HUMANINV rows
    inv = s['human_inventory'](s['higgs_command'](st['routes']['higgs'], 'higgsinv', wait=15) if 'higgs' in kinds else
                               s['warriors_command'](out, 'humaninv', wait=15, until_text=s['HUMANINV_END']))
    body = s['warriorbody_receipt'](s['warriors_command'](out, 'warriorbody', wait=15, until_text=s['WARRIORBODY_END'])) if 'soldier' in kinds else None
    probe = s['probe_read']('actors')
    actors = {int(a['id'], 16) & ACTOR_ID: a for a in probe.get('actors') or [] if str(a.get('id', '')).startswith('0x')}
    def row(i, kind):
        listed = [a for a in (inv.get('actors') or []) if a['id'] == i]
        a = actors.get(int(i, 16) & ACTOR_ID) or {}
        health = ((a.get('body') or {}).get('health') or {})
        boss = ((a.get('body') or {}).get('boss_health') or {})
        return dict(id=i, kind=kind, live=listed[0]['live'] if listed else None, lod=a.get('lod'), at=a.get('actor_at'), metres=a.get('actor_distance'),
                    life=health.get('current'), full=health.get('full'), boss=boss or None,
                    realized=(i in body['by_game'] or i in body['promoted']) if body and kind == 'soldier' else None)
    ids = [(i, r['kind']) for r in st.get('spawned', []) if r['made'] for i in r['ids']]
    result = dict(soldiers=[row(i, k) for i, k in ids if k == 'soldier'], higgs=next((row(i, k) for i, k in ids if k == 'higgs'), None),
                  porter_blood=(probe.get('porter_blood') or {}).get('value'), probe_error=probe.get('error'))
    st.setdefault('censuses', []).append(dict(result, t=round(time.time()))); p.flush()
    return result


def world_changed(s, mark):
    """What says the world changed since MARK (the landing): a load, a Game Over, the mod's identities reset, a replay."""
    text = s['log'](0)[mark:]
    return [l for l in re.findall(r'^(?:SPAWN warrior identities reset[^\n]*|UI state: loading[^\n]*|UI state: [^\n]*GameOver[^\n]*|REPLAY boss replay runs 1[^\n]*)', text, re.M)][:6]


def cleanup(p, kinds):
    """Release what was made and give the keeps back, only in a settled world (see the module text). {kind: outcome}."""
    kinds = [k for k in KEEP_ORDER if k in kinds]; st = state_of(p); done = st['cleanup'] = {}
    if not kinds: return done
    if p.dry:
        for c in (['higgsrelease', 'higgsinv', 'higgsdrop', 'higgskept'] if 'higgs' in kinds else []) + \
                 (['warriorrelease', 'humaninv', 'warriordrop', 'warriorkept'] if 'soldier' in kinds else []):
            p.ds('cmd', 'puppet.cargo', c)
        return {k: 'dry' for k in kinds}
    kinds = [k for k in kinds if k in (st.get('routes') or {})]
    if not kinds: return done
    s = scope_for(p)
    state = s['ui'](0)
    if not s['world_settled'](state):
        done.update({k: 'not asked: no settled world (' + state[:120] + ')' for k in kinds}); p.flush(); return done
    changed = st['world_changes'] = world_changed(s, st.get('landed_mark', 0))
    for k in reversed(kinds):   # Higgs first: made last
        out = st['routes'][k]; ids = [i for r in st.get('spawned', []) if r['kind'] == k and r['made'] for i in r['ids']]
        try:
            if changed and ids:   # the mod resets its ledger on a world change: release only what it still lists as live
                listed = (s['higgsinv_read'](s['higgs_command'](out, 'higgsinv', wait=15)) if k == 'higgs' else
                          s['human_inventory'](s['warriors_command'](out, 'humaninv', wait=15, until_text=s['HUMANINV_END'])))
                ids = [i for i in ids if any(a['id'] == i and a['live'] == '1' for a in listed['actors'])]
            if k == 'higgs':
                rel = s['higgsrelease_receipt'](s['higgs_command'](out, 'higgsrelease')) if ids or not changed else None
                drops = []
                for attempt in range(3):
                    if attempt: time.sleep(5)
                    drops.append(s['higgsdrop_receipt'](s['higgs_command'](out, 'higgsdrop')))
                    if not drops[-1]['refused']: break
                kept = s['higgs_kept'](out)
                done[k] = dict(released=rel and rel['released'], release_lines=rel and rel['lines'][-4:], dropped=drops[-1]['dropped'] or drops[-1]['nothing_kept'],
                               drop_refused=drops[-1]['refused'], nothing_kept=kept['nothing_kept'], ids=ids)
            else:
                rel = s['warriorrelease_receipt'](s['warriors_command'](out, 'warriorrelease', wait=20, until_text=s['WARRIORRELEASE_END'])) if ids or not changed else None
                drops = []
                for attempt in range(3):
                    if attempt: time.sleep(5)
                    drops.append(s['warriordrop_receipt'](s['warriors_command'](out, 'warriordrop', wait=20, until_text=s['WARRIORDROP_END'])))
                    if not drops[-1]['refused']: break
                kept = s['warworld_kept'](out)
                done[k] = dict(released=rel and set(ids) <= set(rel['released']), release_lines=rel and rel['lines'][-4:], given_back=drops[-1]['given'],
                               left_alone=drops[-1]['left_alone'], drop_refused=drops[-1]['refused'], nothing_kept=kept['nothing_kept'], ids=ids)
        except Exception as e:
            done[k] = dict(error=repr(e)[-300:])
    p.flush()
    return done
