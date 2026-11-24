#!/usr/bin/env python3
"""The launcher's table of known damaged test saves (launcher/testsaves_repairs.inc), from two builds of one pack.

    python3 tools/pack_repairs.py OLD.zip NEW.zip > launcher/testsaves_repairs.inc

OLD is a test save pack as it was released, NEW the same sources built again by make_test_saves.py after the re-sign
was fixed (2026-11-24). Until then the re-sign encrypted a block's last n % 8 bytes with the wrong half of the key, so a
checkpoint whose source had been re-signed from an id of another length ends in up to seven wrong bytes. For each
checkpoint at the same path that differs only there, one C++ line: the SHA-256 of the old and the new file, the
differing bytes XORed (the mask over the file's last bytes) and the file's size. Any other difference is refused
(exit 2): the table is only for that damage, and the launcher changes a file only when the result is the new file
exactly.
"""
import hashlib
import json
import sys
import zipfile


def repairs(old_zip, new_zip):
    """[(path, old sha256, new sha256, mask hex, size)] for every checkpoint that differs; ValueError for anything else."""
    with zipfile.ZipFile(old_zip) as old, zipfile.ZipFile(new_zip) as new:
        before, after = json.loads(old.read('test-saves.json')), json.loads(new.read('test-saves.json'))
        paths = [f['path'] for s in before['sets'] for f in s['files']]
        if paths != [f['path'] for s in after['sets'] for f in s['files']]:
            raise ValueError('the two packs do not hold the same checkpoints')
        out = []
        for path in paths:
            a, b = old.read(path), new.read(path)
            if a == b:
                continue
            first = next(i for i in range(len(a)) if a[i] != b[i]) if len(a) == len(b) else -1
            if first < 0 or len(a) - first > 7:
                raise ValueError(f'{path}: differs in more than its last seven bytes')
            mask = bytes(x ^ y for x, y in zip(a[first:], b[first:]))
            out.append((path, hashlib.sha256(a).hexdigest(), hashlib.sha256(b).hexdigest(), mask.hex(), len(a)))
        return out


def main(argv):
    if len(argv) != 2:
        print(__doc__.strip().splitlines()[2].strip(), file=sys.stderr)
        return 2
    try:
        table = repairs(argv[0], argv[1])
    except (OSError, KeyError, ValueError, zipfile.BadZipFile) as e:
        print(f'pack_repairs: refused: {e}', file=sys.stderr)
        return 2
    print(f'// tools/pack_repairs.py {argv[0].rsplit("/", 1)[-1]} (as released) against the same sources rebuilt: '
          f'{len(table)} checkpoint(s).')
    for path, damaged, repaired, mask, size in table:
        print(f'{{"{damaged}","{repaired}","{mask}",{size}}},   // {path}')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
