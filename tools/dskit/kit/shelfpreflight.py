#!/usr/bin/env python3
"""Read-only preflight for the cargo menu's move (C2): the pinned RVAs, the lab verb, the ledger's shelf/post mapping and
the verified pads, checked in the checkout and, when given, in a copy's ds.exe. It launches nothing and writes nothing.

Usage: shelfpreflight.py [--mod CHECKOUT] [--exe DS.EXE] [--json]
  --mod  the mod checkout (default $DS_MOD, else the checkout this kit is in)
  --exe  a disposable copy's ds.exe (default $DS_LAB/s0/ds.exe when DS_LAB is set)
Exit 0 when every source check passes and, if an image was given, every pin matches; 1 otherwise. With no image the
run is source-only and says so: that is the bounded diagnostic for a host without a game copy, never a live verdict.
"""
import argparse
import ast
import json
import os
from pathlib import Path
import re
import struct
import sys

PIN_RE = re.compile(r'\{"([^"]+)",\s*(\w+),\s*\{([^}]*)\}\}', re.S)
RVA_RE = re.compile(r'\b([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(0x[0-9a-fA-F]+)')
PAD_LINE = re.compile(r'(tap|key|press) [A-Z0-9+]+( \d{1,4})?|click [LRM]( \d{1,4})?|wait \d{1,5}|point (0(\.\d+)?|1(\.0+)?) (0(\.\d+)?|1(\.0+)?) \d{1,5}( [A-Z0-9+]+)?')


def checkout(arg=None, env=os.environ):
    """The mod checkout to read: --mod, $DS_MOD, else the checkout this kit is in (tools/dskit/kit -> root)."""
    if arg:
        return Path(arg)
    if env.get('DS_MOD'):
        return Path(env['DS_MOD'])
    return Path(__file__).resolve().parents[3]


def pins_from_source(mod):
    """[(name, rva, [int16, ...])] from shelfmove.cpp's pin table and shelfmove.h's RVAs (-1 is a wildcard)."""
    header = (mod / 'mod/shelfmove.h').read_text()
    rvas = {name: int(value, 16) for name, value in RVA_RE.findall(header)}
    source = (mod / 'mod/shelfmove.cpp').read_text()
    out = []
    for name, var, body in PIN_RE.findall(source):
        if var not in rvas:
            raise ValueError('pin %r names %r, which shelfmove.h does not define' % (name, var))
        values = [int(v, 0) for v in (x.strip() for x in body.split(',')) if v]
        out.append((name, rvas[var], values))
    return out


class Image:
    """A PE image's read-only RVA view: no Windows, no game, no writes."""
    def __init__(self, data, sections, base, path):
        self.data, self.sections, self.base, self.path = data, sections, base, path

    def read(self, rva, n):
        for va, size, raw in self.sections:
            if va <= rva and rva - va + n <= size:
                at = raw + (rva - va)
                return self.data[at:at + n] if at + n <= len(self.data) else None
        return None


def load_image(path):
    """The sections and base of a PE32+ image; raises ValueError with the reason otherwise."""
    data = Path(path).read_bytes()
    if len(data) < 0x40 or data[:2] != b'MZ':
        raise ValueError('not a PE file (no MZ header)')
    pe = struct.unpack_from('<I', data, 0x3c)[0]
    if data[pe:pe + 4] != b'PE\0\0':
        raise ValueError('not a PE file (no PE signature)')
    count = struct.unpack_from('<H', data, pe + 6)[0]
    optional = struct.unpack_from('<H', data, pe + 20)[0]
    magic = struct.unpack_from('<H', data, pe + 24)[0]
    if magic == 0x20b:
        base = struct.unpack_from('<Q', data, pe + 24 + 24)[0]
    elif magic == 0x10b:
        base = struct.unpack_from('<I', data, pe + 24 + 28)[0]
    else:
        raise ValueError('unknown optional-header magic 0x%x' % magic)
    table = pe + 24 + optional
    sections = []
    for i in range(count):
        at = table + i * 40
        if at + 40 > len(data):
            raise ValueError('section table is truncated')
        vsize, va, rsize, raw = struct.unpack_from('<IIII', data, at + 8)
        sections.append((va, max(vsize, rsize), raw))
    return Image(data, sections, base, str(path))


def check_pins(pins, image):
    """One dict per pin: name, rva, ok and where the first differing byte is."""
    out = []
    for name, rva, want in pins:
        got = image.read(rva, len(want))
        if got is None:
            out.append(dict(name=name, rva=hex(rva), ok=False, detail='not in an image section'))
            continue
        bad = next((i for i, (w, g) in enumerate(zip(want, got)) if w >= 0 and w != g), None)
        if bad is None:
            out.append(dict(name=name, rva=hex(rva), ok=True))
        else:
            out.append(dict(name=name, rva=hex(rva), ok=False,
                            detail='byte +%d is 0x%02x, pin says 0x%02x' % (bad, got[bad], want[bad])))
    return out


def pad_lines(text):
    return [m.strip() for m in text.split(';') if m.strip()]


def source_checks(mod):
    """The lab/ledger/pad wiring this scenario uses, each read from the sources (all must be true)."""
    read = lambda name: (mod / name).read_text() if (mod / name).is_file() else ''
    shelfmove = read('mod/shelfmove.cpp')
    h = read('mod/shelfmove.h')
    caseledger = read('mod/caseledger.cpp')
    worldpost = read('mod/worldpost.h')
    layout = read('mod/gamelayout.h')
    labverbs = read('mod/labverbs.cpp')
    runtime = read('mod/mod_runtime_lab.cpp')
    cases = read('mod/mod_runtime_cases.cpp')
    tick = read('mod/mod_runtime_tick.cpp')
    abi = read('mod/modfeat_abi.h')
    ledger_pads = read('tools/dskit/kit/ledgerstorage_smoke.py')
    storyplay = read('tools/dskit/kit/storyplay.py')
    pads = {}
    try:
        tree = ast.parse(ledger_pads)
        scope = {'_downs': lambda n, ms: ';'.join(['tap DOWN;wait %d' % ms] * n),
                 'CONFIRM': 'point 0.234 0.80 1500 LMB'}
        for node in tree.body:
            if isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == 'DEFAULT_PADS' for t in node.targets):
                for key, value in zip(node.value.keys, node.value.values):
                    if isinstance(key, ast.Constant) and isinstance(key.value, str):
                        try:
                            pads[key.value] = eval(compile(ast.Expression(value), '<pad>', 'eval'), scope)
                        except Exception:
                            pass
    except SyntaxError:
        pass
    locker = pads.get('LEDGERSTORAGE_LOCKER_PAD', '')
    return dict(
        move_hook='Move=0x2d1a590' in h.replace(' ', ''),
        post_add='AddToPost=0x2cd1350' in h.replace(' ', '') and 'AddToPostBody=0x2cd6270' in h.replace(' ', ''),
        lab_verb='{"shelfmove",Lab::ShelfMove}' in labverbs.replace(' ', ''),
        lab_handler='case Lab::ShelfMove' in runtime,
        verify_read_only='cmd=="verify"' in shelfmove.replace(' ', ''),
        ledger_observer='mod::shelfmove::observe(*sampler)' in cases,
        ledger_menu_reports=0 <= cases.find('caseCore->storageMoves(storage)') < cases.find('if(!cache.available||cache.gated||inEvent)return;'),
        observer_shutdown='mod::shelfmove::uninstall()' in tick,
        ledger_post_shelf='case9:returnOnShelf;' in caseledger.replace(' ', ''),
        ledger_post_carrier='worldpost::carrier(r)' in caseledger,
        post_carrier_type='CarrierMulePost=9' in worldpost.replace(' ', ''),
        post_slots='SlotPrivate=19' in worldpost.replace(' ', '') and 'SlotPublic=20' in worldpost.replace(' ', '') and 'SlotSupply=22' in worldpost.replace(' ', ''),
        baggage_fields='Handle=0x18' in layout.replace(' ', '') and 'CarrierSlot=0x90' in layout.replace(' ', ''),
        modfeat_abi=bool(re.search(r'#define\s+MODFEAT_ABI\s+2u', abi)),
        locker_pad=bool(locker) and all(PAD_LINE.fullmatch(m) for m in pad_lines(locker)),
        post_pad="key F 9000" in storyplay and "point 0.234 0.803 1500 LMB" in storyplay,
    )


def report(mod, exe=None):
    pins = pins_from_source(mod)
    checks = source_checks(mod)
    image = None
    exe_part = dict(path=None, reason='no --exe or DS_LAB given: source-only preflight')
    ok = all(checks.values())
    if exe:
        try:
            image = load_image(exe)
            exe_part = dict(path=str(exe), base=hex(image.base), pins=check_pins(pins, image))
            ok = ok and all(p['ok'] for p in exe_part['pins'])
        except (OSError, ValueError) as error:
            exe_part = dict(path=str(exe), error=str(error))
            ok = False
    return dict(ok=ok, mod=str(mod), exe=exe_part,
                pins=[dict(name=n, rva=hex(r), bytes=len(v), wildcards=sum(1 for x in v if x < 0)) for n, r, v in pins],
                checks=checks)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--mod', help='the mod checkout to read (default $DS_MOD, else this kit\'s)')
    parser.add_argument('--exe', help='a disposable copy\'s ds.exe (default $DS_LAB/s0/ds.exe when DS_LAB is set)')
    parser.add_argument('--json', action='store_true', help='the whole report as JSON')
    args = parser.parse_args(argv)
    mod = checkout(args.mod)
    exe = Path(args.exe) if args.exe else (Path(os.environ['DS_LAB']) / 's0' / 'ds.exe' if os.environ.get('DS_LAB') else None)
    try:
        result = report(mod, exe)
    except (OSError, ValueError) as error:
        print('shelfpreflight: %s' % error, file=sys.stderr)
        return 1
    if args.json:
        print(json.dumps(result, indent=2))
    else:
        print('shelfpreflight: %s' % ('PASS' if result['ok'] else 'FAIL'))
        for name, value in result['checks'].items():
            print('  %-22s %s' % (name, 'ok' if value else 'MISSING'))
        if 'base' in result['exe']:
            for pin in result['exe']['pins']:
                print('  pin %-20s %s %s' % (pin['name'], 'ok' if pin['ok'] else 'MISMATCH', pin.get('detail', '')))
        else:
            print('  image                  %s' % (result['exe'].get('reason') or result['exe'].get('error')))
    return 0 if result['ok'] else 1


if __name__ == '__main__':
    sys.exit(main())
