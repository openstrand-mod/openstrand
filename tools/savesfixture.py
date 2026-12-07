#!/usr/bin/env python3
"""savesfixture: the synthetic saves of launcher/saves_vectors.h and the source folder of two sets that the test-saves
tests (tools/test_make_test_saves.py, launcher/test_testsaves.py) build packs from. No game data.

    import savesfixture
    savesfixture.V['VectorA']                    # a synthetic checkpoint
    savesfixture.source_tree(folder, extra=None) # a source folder with two sets; extra(folder) adds what a case needs
"""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def vectors():
    """The synthetic saves of launcher/saves_vectors.h (no game data)."""
    text = (ROOT/'launcher'/'saves_vectors.h').read_text()
    return {name: bytes(int(h, 16) for h in re.findall(r'\\x([0-9a-f]{2})', body))
            for name, body in re.findall(r'static const char (\w+)\[\]="([^"]*)"', text)}


V = vectors()
USER_A, USER_B = 'steam_76561197960265729', 'steam_76561198000000000'


def big(extra, seed):
    """A valid checkpoint with `extra` bytes more in its block (like saves_test.cpp)."""
    a = V['VectorA']
    meta, picture = int(a[0:8].split(b'\0')[0]), int(a[8:16].split(b'\0')[0])
    block = a[24 + meta + picture:] + bytes((seed * 7 + i * 13) & 255 for i in range(extra))
    head = b''.join(str(v).encode().ljust(8, b'\0') for v in (meta, picture, len(block)))
    return head + a[24:24 + meta + picture] + block


def block_of(data):
    return data[24 + int(data[0:8].split(b'\0')[0]) + int(data[8:16].split(b'\0')[0]):]


def source_tree(folder, extra=None):
    """A source folder with two sets; `extra(folder)` adds whatever a case needs."""
    folder = Path(folder)
    (folder/'ep1'/'manualsave0').mkdir(parents=True)
    (folder/'ep1'/'AutoSave2').mkdir(parents=True)
    (folder/'late'/'quicksave1').mkdir(parents=True)
    (folder/'ep1'/'manualsave0'/'checkpoint.dat').write_bytes(V['VectorA'])
    (folder/'ep1'/'AutoSave2'/'checkpoint.dat').write_bytes(big(3000, 4))
    (folder/'late'/'quicksave1'/'checkpoint.dat').write_bytes(V['VectorB'])
    sets = [dict(id='ep1', title='Episode one', description='Synthetic.\nTwo lines.', episode=1, play_time='2 h',
                 credit='test', **{'continue': 'manualsave0'}),
            dict(id='late', title='Late game', episode=14, play_time=80)]
    (folder/'sets.json').write_text(json.dumps(dict(sets=sets)))
    if extra:
        extra(folder)
    return folder
