"""records.py, recdump.py and listitems.py read the whole cargo table (0x1e98 = 7,832 records), not the first 511.
The Windows tools run against a fake process: ctypes.WinDLL is replaced by an object that serves memory from a dict of regions."""
import contextlib, ctypes, io, runpy, struct, sys, unittest
from pathlib import Path
from unittest import mock
KIT = Path(__file__).resolve().parents[1] / 'kit'

BASE, MGR, VT, RECORDS = 0x10000000, 0x20000000, 0x30000000, 0x1e98
HASH_LOW, HASH_HIGH = 0x1111, 0x2222

def world():
    """A cargo table of 7,832 records; record 600 and record 7800 hold an item, none below 511 does."""
    regions = {}
    table = bytearray(0x20 + RECORDS * 0x240)
    items = {}
    for n, (idx, hsh, name) in enumerate([(600, HASH_LOW, b'LowResin'), (7800, HASH_HIGH, b'HighResin')]):
        item, holder, text = 0x40000000 + n * 0x1000, 0x41000000 + n * 0x1000, 0x42000000 + n * 0x1000
        regions[item] = bytearray(0x100); regions[holder] = bytearray(0x100); regions[text] = bytearray(name + b'\0' * 200)
        struct.pack_into('<QQ', regions[item], 0x20, holder, 0)           # item+0x20 -> holder
        struct.pack_into('<Q', regions[holder], 0x20, text)               # holder+0x20 -> name text
        struct.pack_into('<Q', regions[item], 0, 0x7000)                  # item vtable
        struct.pack_into('<I', regions[item], 0x34, hsh)
        items[idx] = item
    for i in range(RECORDS):
        o = 0x20 + i * 0x240
        struct.pack_into('<Q', table, o, VT)
        if i in items:
            struct.pack_into('<Q', table, o + 0x28, items[i]); struct.pack_into('<I', table, o + 0xc8, 0x1111 if i == 600 else 0x2222)
            struct.pack_into('<3d', table, o + 0x38, 10.0, 20.0, 5.0)
    regions[MGR] = table
    regions[BASE + 0x7bf4968] = bytearray(struct.pack('<Q', MGR))
    return regions

class Kernel:
    def __init__(self, regions): self.regions = regions; self.ReadProcessMemory = self.read; self.OpenProcess = lambda *a: 1
    def read(self, h, addr, buf, n, got):
        a = addr.value
        for start, data in self.regions.items():
            if start <= a and a + n <= start + len(data):
                chunk = bytes(data[a - start:a - start + n]); ctypes.memmove(buf, chunk, n); got._obj.value = n; return 1
        return 0
    def VirtualQueryEx(self, *a): return 0
    def EnumProcessModulesEx(self, h, mods, size, need, flag): mods[0] = BASE; return 1

def run(tool, *args):
    k = Kernel(world())
    out = io.StringIO()
    sys.path.insert(0, str(KIT)); import imagemap   # the fake process is the pinned build: its base as it is
    with mock.patch.object(imagemap, 'loaded', lambda pid, address: address), mock.patch.object(ctypes, 'WinDLL', lambda name: k, create=True), mock.patch.object(sys, 'argv', [tool, '1', *args]), contextlib.redirect_stdout(out):
        try: runpy.run_path(str(KIT / tool), run_name='__main__')
        except SystemExit: pass
    return out.getvalue()

class WholeTable(unittest.TestCase):
    def test_records_sees_records_above_511(self):
        out = run('records.py', hex(MGR), hex(VT), '10', '20')
        self.assertIn('LowResin', out); self.assertIn('HighResin', out)
        self.assertIn('records with item 2', out)
    def test_recdump_finds_a_record_above_511(self):
        out = run('recdump.py', '2222')
        self.assertIn('== record index 7800', out)
        self.assertIn('== record index 600', run('recdump.py', '1111'))
    def test_listitems_records_lists_both_ends_of_the_table(self):
        out = run('listitems.py', '--records')
        self.assertIn('LowResin', out); self.assertIn('HighResin', out)
    def test_table_size_is_named_once_per_tool(self):
        for tool in ('records.py', 'recdump.py', 'listitems.py'):
            text = (KIT / tool).read_text()
            self.assertIn('CARGO_RECORDS=0x1e98', text); self.assertNotIn('range(511)', text); self.assertNotIn('511*0x240', text)

if __name__ == '__main__': unittest.main()
