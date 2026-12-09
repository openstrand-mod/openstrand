"""The held-items tick (others_held, held.h) is declared, defined and has a row in the tick table that runs on the twin
tick, so a change that drops the row, the declaration or the definition fails here instead of silently drawing nothing.

  python3 test_tick_held.py            the test, then its mutants (each edit of the table must be caught)
  python3 test_tick_held.py --check TEXT   the check on the given tick table text (exit 1: it does not hold)
"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROW = re.compile(r'TICK_ROW\(tickHeld,Twin,tickHeld\(now\)\)')


def problems(table, header, source):
    found = []
    if not ROW.search(table):
        found.append('mod_runtime_tick.cpp has no Twin row calling tickHeld(now)')
    if table.count('tickHeld(') != 1:
        found.append('tickHeld is called %d times in the tick table, not once' % table.count('tickHeld('))
    if not re.search(r'void tickHeld\(uint64_t now\);', header):
        found.append('runtime.h does not declare tickHeld(uint64_t now)')
    if not re.search(r'void Runtime::tickHeld\(uint64_t now\)', source):
        found.append('mod_runtime_network.cpp does not define Runtime::tickHeld')
    if not re.search(r'!config\.othersHeld\b', source.split('void Runtime::tickHeld')[-1].split('void Runtime::tickBodies')[0]):
        found.append('tickHeld does not look at config.othersHeld')
    return found


def main():
    table = (HERE / 'mod_runtime_tick.cpp').read_text()
    header = (HERE / 'runtime.h').read_text()
    source = (HERE / 'mod_runtime_network.cpp').read_text()
    real = problems(table, header, source)
    if real:
        print('\n'.join(real))
        return 1
    mutants = {
        'row dropped': (table.replace('TICK_ROW(tickHeld,Twin,tickHeld(now)),', ''), header, source),
        'row on the game tick': (table.replace('TICK_ROW(tickHeld,Twin', 'TICK_ROW(tickHeld,Game'), header, source),
        'row twice': (table.replace('TICK_ROW(tickHeld,Twin,tickHeld(now)),', 'TICK_ROW(tickHeld,Twin,tickHeld(now)),TICK_ROW(tickHeld,Twin,tickHeld(now)),'), header, source),
        'declaration dropped': (table, header.replace('void tickHeld(uint64_t now);', ''), source),
        'setting ignored': (table, header, source.replace('!config.othersHeld||', '')),
    }
    for name, args in mutants.items():
        if not problems(*args):
            print('MUTANT SURVIVED: ' + name)
            return 1
    print('held tick: declared, defined, one Twin row, and %d mutants killed' % len(mutants))
    return 0


if __name__ == '__main__':
    sys.exit(main())
