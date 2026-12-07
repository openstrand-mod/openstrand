"""The parts of game-thread-test (mod/Makefile, GAME_THREAD_PARTS): every part is a target of its own, so tools/test_par.py
runs them side by side. This fails when a part is missing from GAME_THREAD_PARTS or from game-thread-test, a recipe
line runs in two parts (the same test twice) or two parts write the same mutant files (they run at the same time), a
part runs a binary it does not build, or the shards of test_game_thread_mutants.py are not all there exactly once.

  python3 test_game_thread_parts.py [MAKEFILE]
"""
import re
import sys
from pathlib import Path


def rules(text):
    """{target: (prerequisites, recipe lines)} of the rules whose target matches game-thread-test-N."""
    out, lines, i = {}, text.split('\n'), 0
    while i < len(lines):
        m = re.match(r'^(game-thread-test-\d+):(.*)$', lines[i])
        i += 1
        if m:
            recipe = []
            while i < len(lines) and lines[i].startswith('\t'):
                recipe.append(lines[i].strip())
                i += 1
            assert m[1] not in out, ('a part defined twice', m[1])
            out[m[1]] = (m[2].split(), recipe)
    return out


def check(text):
    parts = rules(text)
    listed = re.search(r'^GAME_THREAD_PARTS = (.*)$', text, re.M)
    assert listed, 'no GAME_THREAD_PARTS'
    listed = listed[1].split()
    assert sorted(listed) == sorted(parts) and len(set(listed)) == len(listed), ('GAME_THREAD_PARTS and the game-thread-test-N rules differ', listed, sorted(parts))
    aggregate = [w for line in re.findall(r'^game-thread-test:(.*)$', text, re.M) for w in line.split()]
    assert '$(GAME_THREAD_PARTS)' in aggregate and 'game-thread-test-parts' in aggregate, 'game-thread-test does not run every part'
    seen, prefixes, shards = {}, {}, []
    for part, (prereqs, recipe) in parts.items():
        assert recipe, ('an empty part', part)
        for line in recipe:
            assert line not in seen, ('a line runs in two parts', line, seen.get(line), part)
            seen[line] = part
            run = re.fullmatch(r'\./build/(\S+)', line)
            if run:
                assert 'build/' + run[1] in prereqs, ('a part runs a binary it does not build', part, run[1])
            for prefix in re.findall(r'--prefix (\S+)', line) + re.findall(r' -o (build/\S+)', line):
                assert prefix not in prefixes, ('two parts write the same mutant files', prefix, prefixes[prefix], part)
                prefixes[prefix] = part
            if 'test_game_thread_mutants.py' in line:
                shard = re.fullmatch(r'python3 -B test_game_thread_mutants\.py (\d+)/(\d+)', line)
                assert shard, ('the mutant sweep must run in shards i/n', line)
                shards.append((int(shard[1]), int(shard[2])))
    counts = {n for _, n in shards}
    assert len(counts) == 1, ('the mutant sweep shards do not agree on n', shards)
    n = counts.pop()
    assert sorted(i for i, _ in shards) == list(range(1, n + 1)), ('a mutant sweep shard is missing or twice', sorted(shards))
    return len(parts), len(seen), n


if __name__ == '__main__':
    makefile = Path(sys.argv[1] if len(sys.argv) > 1 else Path(__file__).resolve().parent / 'Makefile')
    parts, lines, shards = check(makefile.read_text())
    print(f'game-thread parts ok: {parts} parts, {lines} recipe lines once each, mutant sweep in {shards} shards')
