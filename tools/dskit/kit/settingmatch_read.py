#!/usr/bin/env python3
"""Read-only native difficulty of a running game (build 13300582, config `setting_match`).

Usage (Windows Python): settingmatch_read.py PID

Prints one JSON document:
  difficulty  the value the game's own getter gives (0..4; a byte outside 0..4 reads as 2, as
              mod::settingsmatch::readDifficulty does), or null when the profile is not readable yet.
  source      forced (the test/campaign override) or profile (the profile byte table), else unreadable.
  forced      the override global, its flag byte and value byte, when that global is set.
  profile     the profile global, its byte-table pointer and the difficulty byte (type 6).
  why         the exact read that failed when no value could be read.

Offsets: mod/settingsmatch.h (`ForcedGlobalRva` 0x7bf83c0, flag +0x614, value +0x615; `ProfileGlobalRva`
0x7be6a48, byte table at +0x260+0xa0, difficulty byte 6). Read-only: OpenProcess with PROCESS_VM_READ|
PROCESS_QUERY_INFORMATION, no write of any kind. The decoder takes a reader so its failure cases can be
tested without Windows.
"""
import argparse
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from groupstate import Process

# mod/settingsmatch.h: the two ways the game's difficulty getter gets its value.
FORCED_GLOBAL_RVA = 0x7bf83c0
FORCED_ON, FORCED_VALUE = 0x614, 0x615
PROFILE_GLOBAL_RVA = 0x7be6a48
PROFILE_BLOCK, PROFILE_BYTES, TYPE_BYTE = 0x260, 0xa0, 6
MOST_DIFFICULTY = 4


def _qword(read, address):
    raw = read(address, 8)
    if len(raw) != 8:
        raise OSError(f'short qword read at {address:#x}')
    return struct.unpack('<Q', raw)[0]


def _byte(read, address):
    raw = read(address, 1)
    if len(raw) != 1:
        raise OSError(f'short byte read at {address:#x}')
    return raw[0]


def _difficulty(byte):
    """mod::settingsmatch::readDifficulty: 0..4, anything else 2."""
    return byte if byte <= MOST_DIFFICULTY else 2


def decode(read, base):
    """The native difficulty document. READ raises OSError (or ValueError) on an unreadable address."""
    out = dict(format=1, base=hex(base), difficulty=None, source='unreadable', why='',
               forced=dict(global_rva=hex(FORCED_GLOBAL_RVA), global_=None, on=None, value=None),
               profile=dict(global_rva=hex(PROFILE_GLOBAL_RVA), global_=None, bytes=None, byte=None),
               type_byte=TYPE_BYTE, most=MOST_DIFFICULTY)
    forced = 0
    try:
        forced = _qword(read, base + FORCED_GLOBAL_RVA)
    except (OSError, ValueError, struct.error) as error:
        out['why'] = f'the forced-difficulty global is unreadable: {error}'
    if forced:
        out['forced']['global_'] = hex(forced)
        try:
            on = _byte(read, forced + FORCED_ON)
            value = _byte(read, forced + FORCED_VALUE)
            out['forced'].update(on=on, value=value)
            if on:
                out.update(difficulty=_difficulty(value), source='forced', why='')
                return out
        except (OSError, ValueError, struct.error) as error:
            out['why'] = f'the forced-difficulty value is unreadable: {error}'
    profile = 0
    try:
        profile = _qword(read, base + PROFILE_GLOBAL_RVA)
    except (OSError, ValueError, struct.error) as error:
        out['why'] = f'the profile global is unreadable: {error}'
        return out
    if not profile:
        out['why'] = out['why'] or 'the profile global is null'
        return out
    out['profile']['global_'] = hex(profile)
    try:
        bytes_ = _qword(read, profile + PROFILE_BLOCK + PROFILE_BYTES)
        out['profile']['bytes'] = hex(bytes_) if bytes_ else None
        if not bytes_:
            out['why'] = 'the profile byte table is null'
            return out
        byte = _byte(read, bytes_ + TYPE_BYTE)
        out['profile']['byte'] = byte
        out.update(difficulty=_difficulty(byte), source='profile', why='')
        return out
    except (OSError, ValueError, struct.error) as error:
        out['why'] = f'the profile difficulty byte is unreadable: {error}'
        return out


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('pid', type=int)
    args = parser.parse_args(argv)
    process = Process(args.pid)
    try:
        document = decode(process.read, process.base)
        document.update(pid=args.pid)
        print(json.dumps(document))
    finally:
        process.close()


if __name__ == '__main__':
    main()
