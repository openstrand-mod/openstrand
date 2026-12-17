"""A feature whose game functions do not match the running build goes off alone; the mod keeps running (featureoff.h,
docs/design/feature-off.md). The real mod in the fake world (fake.so), a group config on the game thread with the lab
parts on; MOD_TEST_MISMATCH names the start-up parts whose pins refuse (the fake world has no game code).

- parts: the actor calls (puppet) and the gear calls refuse. mod_init succeeds; every tick succeeds; each part and each
  feature it serves or that depends on it is said once (FEATURE <name> off: <why>), listed in the status document's
  features_off and in the feature health as unavailable with the reason; the puppet probe is off; a later feature (the
  pad script) still runs; the double's part, not refused, stays on (its tick rows run).
- rows: the double's calls refuse: its tick rows (cullQuiet, tickBodies, tickCarry, tickHeld) are skipped, the puppet
  probe stays on.
- core: the game-thread dispatch refuses: mod_init still refuses the mod, with the pin's reason.

  python3 test_feature_off.py                     the test, then its mutant builds side by side
  python3 test_feature_off.py LIBRARY PROPERTY    one property against another build
"""
import ctypes as c
import json
import os
import shutil
import subprocess
import sys
import tempfile
from functools import partial
from pathlib import Path
import mutants
from fakeworld import ROOT, SoloGame, PIN, oracle_for

oracle = oracle_for('feature-off', say=True)
Game = partial(SoloGame, check=oracle)
ROWS = ['cullQuiet', 'tickBodies', 'tickCarry', 'tickHeld']


def mismatch(parts):
    os.environ['MOD_TEST_MISMATCH'] = parts


def parts(library):
    """Two parts off with their features; the mod, its ticks and the other parts go on."""
    mismatch('puppet,gear')
    with tempfile.TemporaryDirectory() as folder:
        game = Game(folder, library, extra=dict(others=4))   # other players' bodies asked for: their health says why they are off
        try:
            game.pump(1.5)
            s = game.status()
            off = {e['name']: e for e in s['features_off']}
            oracle(not s['failed'], ('failed', s.get('failed')))
            oracle({'puppet', 'gear', 'others_bodies', 'others_gear'} <= set(off), ('features_off', s['features_off']))
            oracle(off['others_bodies']['needs'] == 'puppet' and 'has no place in this game build' in off['puppet']['why'], off)
            oracle('double' not in off and 'case_ledger' not in off, ('a part that did not refuse is off', sorted(off)))
            oracle(not s['puppet']['enabled'], ('the puppet probe still runs', s['puppet']))
            oracle(s['stopped_features'] == 0, ('the double part is on: its rows must run', s['stopped_features']))
            h = s['health']['features']
            for key in ('others_bodies', 'others_gear'):
                oracle(h.get(key, {}).get('state') == 'unavailable' and 'game build' in h[key]['reason'], ('health', key, h.get(key)))
            log = game.log()
            oracle(log.count('FEATURE puppet off: puppet test pin (0x1000) has no place in this game build (fake)') == 1, log[-2000:])
            oracle(log.count('FEATURE others_bodies off: needs puppet') == 1 and log.count('FEATURE others_gear off:') == 1, log[-2000:])
            game.script('wait 100\n')
            oracle(game.pump(3, lambda: 'PAD script finished' in game.log()), ('a later feature did not run', game.log()[-1500:]))
        finally:
            game.close()


def rows(library):
    """The double's calls refuse: its tick rows are skipped; the puppet probe (another part) stays on."""
    mismatch('double')
    with tempfile.TemporaryDirectory() as folder:
        game = Game(folder, library)
        try:
            game.pump(.5)
            s = game.status()
            oracle(not s['failed'] and s['stopped_features'] == len(ROWS), ('rows', s['failed'], s['stopped_features']))
            oracle(s['puppet']['enabled'], ('the puppet probe went off with the double', s['puppet']))
            oracle({e['name'] for e in s['features_off']} >= {'double', 'others_bodies'}, s['features_off'])
            oracle(game.log().count('FEATURE double off:') == 1, game.log()[-1500:])
        finally:
            game.close()


def core(library):
    """The game-thread dispatch is the core: its refusal still refuses the mod, with the pin's reason."""
    mismatch('dispatch')
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder) / 'game'
        root.mkdir()
        shutil.copyfile(library, root / 'mod.so')
        lib = c.CDLL(str(root / 'mod.so'))
        lib.mod_init.argtypes = [c.c_char_p]
        lib.mod_last_error.restype = c.c_char_p
        (root / 'mod.json').write_text(json.dumps(dict(slot=0, server='127.0.0.1', nickname='Ann', provider='game', session=46,
                                                       required=True, game_thread=True, puppet_probe=True, virtual_pad=True, discovery_sha256=PIN)))
        ok = lib.mod_init(str(root / 'mod.json').encode())
        why = (lib.mod_last_error() or b'').decode()
        if ok == 1:
            lib.mod_shutdown()
        oracle(ok == 0 and 'dispatch test pin' in why and 'has no place in this game build' in why, ('the core did not refuse', ok, why))


PROPERTIES = dict(parts=parts, rows=rows, core=core)
MUTANTS = [('fake-featureoff-no-core.so', 'core'), ('fake-featureoff-rows-run.so', 'rows'), ('fake-featureoff-refuse-all.so', 'parts')]
if __name__ == '__main__':
    if len(sys.argv) == 3:
        PROPERTIES[sys.argv[2]](Path(sys.argv[1]).resolve())
    else:
        for name, check in PROPERTIES.items():
            check(ROOT / 'build/fake.so')

        def one(job):
            build, prop = job
            r = subprocess.run([sys.executable, '-B', __file__, str(ROOT / 'build' / build), prop], capture_output=True, text=True, timeout=300)
            assert r.returncode != 0 and 'feature-off oracle' in r.stderr, ('SURVIVED ' + build, r.returncode, r.stderr[-800:])
            return build
        for build in mutants.parallel(one, MUTANTS):
            print('KILLED ' + build)
        print('feature off (fake world): a part whose pins refuse goes off with the features it serves and their dependents, said once, '
              'in features_off and the feature health; its tick rows are skipped; the other parts and the ticks go on; the core still refuses passed')
