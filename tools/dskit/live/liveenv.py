"""Identity and paths of one live run, from dsconfig (the settings file and DSKIT_SESSION). Nothing session-specific is stored here."""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
DS_DIR = HERE.parent
sys.path.insert(0, str(DS_DIR))
import dsconfig  # noqa: E402

TAG = re.compile(r'^[A-Za-z0-9][A-Za-z0-9_.-]{0,39}$')


class Env:
    def __init__(self, tag, session, state, copies):
        if not TAG.match(tag or ''): raise ValueError('--tag must be 1-40 letters, digits, . _ -')
        self.tag, self.session, self.state, self.copies = tag, session, Path(state), Path(copies)
        self.evidence = self.state / 'runs' / f'{session}-live' / tag

    @classmethod
    def load(cls, tag, profile=None):
        return cls(tag, dsconfig.SESSION, dsconfig.STATE, dsconfig.COPIES)

    def slot_dir(self, slot): return self.copies / f's{slot}'
    def run_file(self, slot): return self.evidence / (f'run-{self.tag}.json' if slot == 0 else f'run-{self.tag}-s{slot}.json')
    def baseline(self): return self.evidence / 'saves-before.json'
