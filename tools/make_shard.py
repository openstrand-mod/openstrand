#!/usr/bin/env python3
"""make_shard: one shard of a make target's prerequisites, so CI can run a big suite as parallel jobs.

    python3 tools/make_shard.py DIR TARGET INDEX/COUNT     prints the prerequisites of shard INDEX (1 to COUNT)

`make -C mod $(python3 tools/make_shard.py mod test 2/4)` runs the second of four parts of the mod's tests. The
prerequisites are dealt out in turn in the order make lists them, so each one is in exactly one shard and the shards
together are the whole target. The target must have no recipe of its own (a recipe would run in no shard); the tool
refuses such a target.
"""
import re
import subprocess
import sys


def prerequisites(directory, target):
    # -p prints make's database, -q runs nothing. MAKE=true: a recipe line with $(MAKE) runs even under -q, and the
    # sub-make's database (another Makefile's `test:`) would come first.
    out = subprocess.run(['make', '--no-print-directory', '-C', directory, '-pq', target, 'MAKE=true'],
                         capture_output=True, text=True).stdout.splitlines()
    start = out.index('# Files') if '# Files' in out else 0  # rules follow; variables (and defines) come before
    for i, line in enumerate(out[start:], start):
        if line.startswith(target + ':') and not line.startswith(target + '::'):
            deps = line[len(target) + 1:].split()
            for rest in out[i + 1:]:
                if not rest.strip():
                    break
                if rest.startswith('\t'):
                    sys.exit(f'make_shard: {directory} {target} has a recipe; it cannot be split')
            return deps
    sys.exit(f'make_shard: no rule for {target} in {directory}')


def main():
    if len(sys.argv) != 4 or not re.fullmatch(r'\d+/\d+', sys.argv[3]):
        sys.exit(__doc__)
    index, count = map(int, sys.argv[3].split('/'))
    if not 1 <= index <= count:
        sys.exit('make_shard: INDEX must be 1 to COUNT')
    deps = prerequisites(sys.argv[1], sys.argv[2])
    shard = deps[index - 1::count]
    if not shard:
        sys.exit(f'make_shard: shard {index}/{count} of {sys.argv[1]} {sys.argv[2]} is empty')
    print(' '.join(shard))


if __name__ == '__main__':
    main()
