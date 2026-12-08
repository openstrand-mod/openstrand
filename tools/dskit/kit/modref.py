"""Which mod checkout the game-free kit tools and tests read when nobody names one.

Order: 1. $DS_MOD (a checkout you chose; used as is, however far behind). 2. The git checkout of the current directory
(when it holds mod/config.cpp). 3. The checkout this kit is part of. kitenv.mod_checkout() has this order; modref gives it to
the tools and tests that read the mod's sources without launching anything (`dskit backlog check`, the smoke tests), and a
clear error (a SystemExit with the message) when there is none.

    from modref import mod_checkout     mod_checkout() -> Path, or raises ModRefError"""
import os
from pathlib import Path

class ModRefError(SystemExit): pass

def is_mod_checkout(p): return (Path(p) / 'mod' / 'config.cpp').is_file()

def mod_checkout(env=None):
    env = os.environ if env is None else env
    named = env.get('DS_MOD')
    if named:
        if not is_mod_checkout(named): raise ModRefError(f'modref: DS_MOD={named} has no mod/config.cpp: not a mod checkout')
        return Path(named).resolve()
    import kitenv
    return Path(kitenv.mod_checkout())
