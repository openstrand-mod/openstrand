"""DSKIT_ADD_CONFIG: extra mod.json keys for every copy a smoke launches (a JSON object of booleans, numbers, strings).

ds.py applies it at launch, after the smoke wrote its own config. A key the smoke already wrote keeps the smoke's value,
so a smoke's own apply-off control stays a control; the rest are added. It is how several features are run together in a
smoke that was written for one of them. The smoke's own ending puts the copy's clean mod.json back.

DSKIT_PLAYER=1 adds what a player has switched on: the settings the launcher wrote for Play online in the last
`dskit smoke mainserver`, without anything that says who or where the player is. A smoke turns on the few features it is
about; a player runs with all of them, and what two of them do to each other is only seen that way.
"""
import json
import os
from pathlib import Path

ENV = 'DSKIT_ADD_CONFIG'
PLAYER = 'DSKIT_PLAYER'
PLAYER_FILE = 'player-keys.json'   # in the run's evidence folder, written by mainserver_smoke.py
WHO = ('look_player', 'player_id', 'session', 'slot')                                         # numbers that are the player, not a setting
# What needs jobs: left out of a player's settings in a run without a job token (a trio's story), where the mod refuses them.
JOBS = ('hostile', 'hostile_damage', 'hostile_key', 'job_arena_bosses', 'job_finder', 'job_links', 'jobs', 'play_key', 'strandbox', 'strandbox_key')
CHOICES = ('cutscene_watch', 'hostile_damage', 'story_early_finish', 'story_finish', 'story_lead')   # the settings that are words


def player(config):
    """The settings in a mod.json the launcher wrote: what is on, the numbers and the choices; no address, name, id or token."""
    return {k: v for k, v in config.items()
            if v is True or (isinstance(v, int) and not isinstance(v, bool) and k not in WHO) or k in CHOICES}


def remember(config, folder):
    """Keeps a player's settings for DSKIT_PLAYER=1."""
    (Path(folder) / PLAYER_FILE).write_text(json.dumps(player(config), indent=1, sort_keys=True))


def wanted(env=None, folder=None):
    """The keys asked for ({} when nothing is asked for); SystemExit when DSKIT_ADD_CONFIG is not a flat JSON object, or a
    player's settings are asked for and none were ever written down."""
    env = os.environ if env is None else env
    keys = {}
    if env.get(PLAYER) == '1':
        known = Path(folder or '.') / PLAYER_FILE
        if not known.is_file():
            raise SystemExit(f"{PLAYER}: no player's settings are known yet ({known}): run dskit smoke mainserver once")
        keys = json.loads(known.read_text())
    return {**keys, **asked(env)}


def asked(env):
    text = env.get(ENV, '').strip()
    if not text:
        return {}
    try:
        keys = json.loads(text)
    except ValueError as e:
        raise SystemExit(f'{ENV} is not JSON: {e}')
    if not isinstance(keys, dict) or any(not isinstance(v, (bool, int, str)) for v in keys.values()):
        raise SystemExit(f'{ENV} must be a JSON object of booleans, whole numbers and strings')
    return keys


def apply(path, env=None, folder=None):
    """Adds the wanted keys to the mod.json at PATH (written whole, then moved into place): (added, kept as they were)."""
    keys = wanted(env, folder)
    if not keys:
        return {}, {}
    path = Path(path)
    c = json.loads(path.read_text())
    if not c.get('job_token'):
        said = asked(os.environ if env is None else env)
        keys = {k: v for k, v in keys.items() if k not in JOBS or k in said}
    added = {k: v for k, v in keys.items() if k not in c}
    kept = {k: c[k] for k in keys if k in c}
    if added:
        c.update(added)
        temp = path.with_name(path.name + '.add-tmp')
        temp.write_text(json.dumps(c))
        temp.replace(path)
    return added, kept
