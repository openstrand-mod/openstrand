#!/usr/bin/env python3
"""What is in comfort.dll (docs/design/comfort-mode.md): it runs while the game is on its own online service, so it may import nothing that opens a
connection, offers only its three entries, and carries nothing of the co-op code. Run by the rule that links it: a build that fails here is no build.

  comfort_audit.py FILE          0 as it should be, 1 with the reasons
  comfort_audit.py --self-test   each rule refuses what it is for (a made-up image)"""
import struct
import sys
from pathlib import Path

IMPORTS = {'kernel32.dll', 'msvcrt.dll', 'bcrypt.dll'}   # the proxy asks the same (redirect/startup_policy.h comfort_import)
EXPORTS = {'comfort_start', 'comfort_frame', 'comfort_error'}
# Names that only co-op code has: its parts, its servers, its files.
FOREIGN = [b'WSAStartup', b'WinHttp', b'getaddrinfo', b'online_server', b'relay', b'puppet.', b'mod.json', b'strand_token', b'SPAWNREG', b'crowd', b'/world/', b'openstrand-server']


def read(data):
    """(imported DLLs, exported names) of a 64-bit PE file."""
    pe = struct.unpack_from('<I', data, 0x3c)[0]
    if data[pe:pe + 4] != b'PE\0\0' or struct.unpack_from('<H', data, pe + 24)[0] != 0x20b:
        raise ValueError('no 64-bit PE file')
    sections = [struct.unpack_from('<IIII', data, pe + 24 + struct.unpack_from('<H', data, pe + 20)[0] + 40 * i + 8) for i in range(struct.unpack_from('<H', data, pe + 6)[0])]

    def at(rva):
        for size, start, raw, where in sections:
            if start <= rva < start + max(size, raw):
                return where + rva - start
        raise ValueError('an address outside the file')

    def text(rva):
        begin = at(rva)
        return data[begin:data.index(b'\0', begin)].decode('ascii')

    folder = lambda n: struct.unpack_from('<I', data, pe + 24 + 112 + 8 * n)[0]
    dlls, names = [], []
    if folder(1):
        row = at(folder(1))
        while struct.unpack_from('<I', data, row + 12)[0]:
            dlls.append(text(struct.unpack_from('<I', data, row + 12)[0]).lower())
            row += 20
    if folder(13):
        dlls.append('a delayed import')
    if folder(0):
        table = at(folder(0))
        count, _, first = struct.unpack_from('<III', data, table + 24)
        names = [text(struct.unpack_from('<I', data, at(struct.unpack_from('<I', data, table + 32)[0]) + 4 * i)[0]) for i in range(count)]
    return dlls, names


def judge(dlls, names, data):
    out = ['imports ' + d for d in dlls if d not in IMPORTS]
    if set(names) != EXPORTS:
        out.append('exports ' + ', '.join(sorted(names)))
    return out + ['holds ' + repr(w.decode()) for w in FOREIGN if w in data or w.decode().encode('utf-16le') in data]


def self_test():
    good = (sorted(IMPORTS), sorted(EXPORTS), b'comfort')
    assert not judge(*good)
    assert judge(good[0] + ['ws2_32.dll'], *good[1:]) and judge(good[0] + ['a delayed import'], *good[1:])
    assert judge(good[0], good[1] + ['mod_init'], good[2]) and judge(good[0], [], good[2])
    assert judge(good[0], good[1], b'..online_server..') and judge(good[0], good[1], 'WinHttp'.encode('utf-16le'))
    print('comfort audit: each rule refuses what it is for')


if __name__ == '__main__':
    if sys.argv[1:] == ['--self-test']:
        self_test()
        sys.exit()
    data = Path(sys.argv[1]).read_bytes()
    bad = judge(*read(data), data)
    print('\n'.join('comfort.dll ' + b for b in bad) if bad else 'comfort.dll: %d imports, no network, nothing of co-op' % len(read(data)[0]))
    sys.exit(1 if bad else 0)
