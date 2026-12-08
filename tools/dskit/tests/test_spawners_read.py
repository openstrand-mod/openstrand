"""Offline coverage for spawners_read.py: the reads against a synthetic process image."""
import struct
import subprocess
import sys
import unittest
from pathlib import Path

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import spawners_read as sr  # noqa: E402

BASE = 0x140000000


class FakeMemory:
    def __init__(self):
        self.mem = {}

    def put(self, a, data):
        for i, b in enumerate(data):
            self.mem[a + i] = b

    def q(self, a, v): self.put(a, struct.pack('<Q', v))
    def i(self, a, v): self.put(a, struct.pack('<i', v))
    def f(self, a, v): self.put(a, struct.pack('<f', v))
    def d3(self, a, v): self.put(a, struct.pack('<ddd', *v))

    def rd(self, a, n):
        if not a or a not in self.mem:
            return b''
        out = bytearray()
        for k in range(n):
            if a + k not in self.mem:
                break
            out.append(self.mem[a + k])
        return bytes(out)

    def regions(self):
        return iter(())


def world(catcher_unit_loaded=True):
    m = FakeMemory()
    M, units = 0x10000000, 0x10001000
    m.q(BASE + sr.ACTOR_MANAGER, M); m.i(M + 0x440, 2); m.q(M + 0x448, units)
    # unit 0: MULE, pool 3 (two live), resource with ReinforceMaxCount 6
    mule, mres, mact = 0x10002000, 0x10003000, 0x10004000
    m.q(units, mule); m.q(mule, BASE + 0x3db71b8); m.i(mule + 0x30, 0); m.i(mule + 0x40, 3); m.q(mule + 0x48, mact)
    m.q(mule + 0x80, mres); m.i(mule + 0x250, 2); m.i(mres + 0x20, 3); m.put(mres + 0x30, b'\x01'); m.i(mres + 0x78, 6)
    for j, live in enumerate((1, 1, 0)):
        a = 0x10005000 + 0x100 * j; m.q(mact + 8 * j, a); m.put(a + 0x20, bytes([live]))
    # unit 1: catcher, pool 1, free, resource type quad
    cat, cres, cact = 0x10006000, 0x10007000, 0x10008000
    m.q(units + 8, cat); m.q(cat, BASE + 0x3daf530); m.i(cat + 0x40, 1); m.q(cat + 0x48, cact)
    m.q(cact, 0x10009000); m.put(0x10009000 + 0x20, b'\x00')
    m.q(cat + 0x80, cres); m.put(cres + 0x58, b'\x01'); m.put(cres + 0x40, b'\x11' * 16)
    tres = cres if catcher_unit_loaded else 0x1000f000  # another resource object: same address never needed, UUID decides
    m.put(0x1000f000 + 0x58, b'\x01'); m.put(0x1000f000 + 0x40, b'\x22' * 16)
    # catcher manager: one territory using cres, one cleared sphere, no record
    C, tarr, t = 0x1000a000, 0x1000b000, 0x1000c000
    m.q(BASE + sr.CATCHER_MANAGER, C); m.i(C + 0x308, 1); m.q(C + 0x310, tarr); m.q(tarr, t)
    m.put(t + 8, bytes(range(16))); m.d3(t + 0x20, (668.0, 252.0, 30.0)); m.f(t + 0x80, 230.0); m.f(t + 0x84, 75.0)
    m.q(t + 0x70, tres); m.i(C + 0x88, 0); m.i(C + 0xa8, 1); m.q(C + 0xb0, 0x1000d000); m.put(0x1000d000, struct.pack('<4f', 1, 2, 280, 300))
    # reinforcement list: one id
    m.i(BASE + sr.REINFORCE_COUNT, 1); m.q(BASE + sr.REINFORCE_IDS, 0x1000e000); m.i(0x1000e000, 0x2005); m.i(BASE + sr.REINFORCE_NAME_COUNTER, 4)
    return m


class SpawnersRead(unittest.TestCase):
    def test_units_pool_live_and_reinforce_capacity(self):
        s = sr.summary(world(), BASE)
        mule = s['units'][0]
        self.assertEqual((mule['class'], mule['pool'], mule['live'], mule['free']), ('Mule', 3, 2, 1))
        self.assertEqual((mule['reinforce_max'], mule['reinforce_used'], mule['default_unit']), (6, 2, True))
        self.assertEqual(s['units'][1]['catcher_type'], 'quad')

    def test_territory_spawnable_only_with_its_unit_loaded(self):
        s = sr.summary(world(), BASE)
        t = s['catchers']['territories'][0]
        self.assertEqual((t['type'], t['centre'], t['encounter_radius'], t['unit_loaded']), ('quad', [668.0, 252.0, 30.0], 230.0, True))
        self.assertEqual(s['catcher_types_spawnable_here'], ['quad'])
        self.assertEqual(s['catchers']['cleared_spheres'], [[1.0, 2.0, 280.0, 300.0]])
        s2 = sr.summary(world(catcher_unit_loaded=False), BASE)
        self.assertFalse(s2['catchers']['territories'][0]['unit_loaded'])
        self.assertEqual(s2['catcher_types_spawnable_here'], [])

    def test_reinforce_list(self):
        self.assertEqual(sr.summary(world(), BASE)['reinforce'], {'count': 1, 'ids': ['0x2005'], 'name_counter': 4})

    def test_patrol_path_row(self):
        m = FakeMemory(); p, nodes, node = 0x20000000, 0x20001000, 0x20002000
        m.put(p + 8, b'\xaa' * 16); m.i(p + 0x80, 2); m.q(p + 0x88, nodes); m.q(nodes, node); m.d3(node + 0x20, (1.5, 2.5, 3.5))
        self.assertEqual(sr.path_row(m, p), {'path': hex(p), 'uuid': 'aa' * 16, 'nodes': 2, 'first': [1.5, 2.5, 3.5]})

    def test_help_runs_offline(self):
        r = subprocess.run([sys.executable, '-B', str(KIT / 'spawners_read.py'), '--help'], capture_output=True, text=True, timeout=10)
        self.assertEqual(r.returncode, 0, r.stderr); self.assertIn('--paths', r.stdout)


if __name__ == '__main__':
    unittest.main()
