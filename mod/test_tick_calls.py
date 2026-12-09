"""Every tick the Runtime declares is called from somewhere (mod_runtime_tick.cpp's table or another Runtime part).

A feature whose tick was written and declared but never put in the table never runs: the mod logs nothing and the feature
is silently dead. It happened to the shot sync when two branches were merged (found in a live run); the sound sync has its own row here too. The test reads the
sources; its mutant takes a table row out of the text and the check must fail.
"""
import re
import unittest
from pathlib import Path

HERE = Path(__file__).parent
# Declared with no caller and no body, from before this test: not a live feature (remove the declaration when touched).
ALLOWED_UNCALLED = {'tickPassenger'}

def declared():
    text = (HERE / 'runtime.h').read_text()
    return sorted(set(re.findall(r'\bvoid (tick[A-Za-z0-9]*)\(', text)))

def callers(name, texts):
    """Call sites of NAME outside its own definition."""
    n = 0
    for t in texts:
        for m in re.finditer(r'(?<![A-Za-z0-9_])' + name + r'\(', t):
            before = t[max(0, m.start() - 20):m.start()]
            if before.rstrip().endswith('Runtime::'):
                continue   # the definition
            n += 1
    return n

def sources():
    return [p.read_text() for p in sorted(HERE.glob('mod_runtime_*.cpp'))] + [(HERE / 'mod.cpp').read_text()]

def uncalled(texts):
    return [d for d in declared() if d not in ALLOWED_UNCALLED and callers(d, texts) == 0]

class TickCalls(unittest.TestCase):
    def test_every_declared_tick_is_called(self):
        self.assertEqual(uncalled(sources()), [])

    def test_mutant_a_row_taken_out_is_found(self):
        for name in ('tickSound', 'tickShots'):
            if not any('TICK_ROW(%s,' % name in t for t in sources()):
                continue   # a tick another branch adds
            texts = [re.sub(r'TICK_ROW\(%s,Game,%s\(now\)\),' % (name, name), '', t) for t in sources()]
            self.assertEqual(uncalled(texts), [name])

    def test_the_scan_sees_ticks(self):
        self.assertGreater(len(declared()), 20)

if __name__ == '__main__':
    unittest.main()
