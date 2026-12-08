"""Game-free checks of kit/worldcargo_live1.py: the parsing of the mod's `wcargo` lines and the verdicts of W0, W1, G0 and C1.
No game, no Windows."""
import atexit
import json
import os
import shutil
import tempfile
_cfg = tempfile.mkdtemp(prefix='dskit-test-'); atexit.register(shutil.rmtree, _cfg, True)
with open(os.path.join(_cfg, 'dskit.json'), 'w') as _f: json.dump({'state': os.path.join(_cfg, 'state')}, _f)
os.environ['DSKIT_CONFIG'] = os.path.join(_cfg, 'dskit.json')   # the kit's settings: a temp state folder, never this PC's
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'kit'))
import worldcargo_live1 as w

G1, G2 = '0123456789abcdef0123456789abcdef', 'fedcba9876543210fedcba9876543210'


def row(i, guid, hash_='0x11', at='1.000,2.000,3.000', loc=1, mission='0x0', cat=0):
    return w.fields(f'WCARGO row=rec i={i} guid={guid} n=1 handle=0x10 kind=7 loc={loc} cat={cat} hash={hash_} at={at} mission={mission} unit=0')


def end(**kw):
    base = dict(mode='guid', scanned=7832, used=2, guid=2, shown=2, dup_guids=0, unreadable=0, truncated=0, guid_hash_digest='aa', guid_place_digest='bb')
    base.update(kw)
    return w.fields('WCARGO row=end ' + ' '.join(f'{k}={v}' for k, v in base.items()))


class Parse(unittest.TestCase):
    def test_fields_and_rows(self):
        lines = ['CARGO x', f'WCARGO row=rec i=3 guid={G1} at=1.000,2.000,3.000', 'WCARGO row=end mode=guid shown=1']
        self.assertEqual(w.rows(lines, 'rec')[0]['guid'], G1)
        self.assertEqual(w.place(w.rows(lines, 'rec')[0]), (1.0, 2.0, 3.0))
        self.assertEqual(w.end_of(lines)['shown'], '1')
        self.assertIsNone(w.end_of(['WCARGO row=rec i=1']))


class Verdicts(unittest.TestCase):
    def test_w0(self):
        order = [row(5, 'none', mission='0x372d7', cat=1), row(6, 'none', mission='0x372d7', cat=2), row(7, G1)]
        self.assertEqual(w.w0_verdict(order)[0], 'PASS')
        self.assertEqual(w.w0_verdict(order[:1] + [row(7, G1)])[0], 'FAIL')
        self.assertEqual(w.w0_verdict([row(5, 'none', mission='0x1', cat=7), row(6, 'none', mission='0x1', cat=7)])[0], 'FAIL')

    def test_w1(self):
        a = [row(1, G1), row(2, G2, at='5.000,5.000,5.000')]
        b = [row(9, G1), row(8, G2, at='5.004,5.000,5.000')]
        self.assertEqual(w.w1_verdict(a, end(), b, end())[0], 'PASS')
        self.assertEqual(w.w1_verdict(a, end(), b, end(guid_place_digest='cc'))[0], 'PASS_ROWS_DIGEST_DIFFERS')
        v, d = w.w1_verdict(a, end(), [row(9, G1, hash_='0x12'), b[1]], end())
        self.assertEqual((v, d['hash_differs']), ('PARTIAL', [G1]))                                    # a hash difference is not a pass
        v, d = w.w1_verdict(a, end(), [row(9, G1, at='1.000,2.500,3.000'), b[1]], end())
        self.assertEqual((v, len(d['moved'])), ('PARTIAL', 1))                                         # 50 cm apart
        self.assertEqual(w.w1_verdict(a, end(), [row(9, G1, loc=2, at='100,100,20'), b[1]], end())[0], 'PASS')   # a carried record has no place
        self.assertEqual(w.w1_verdict(a, end(), [row(3, 'ffffffffffffffffffffffffffffffff')], end())[0], 'GUIDS_DIFFER')
        self.assertTrue(w.w1_verdict([], end(guid=0), [row(1, 'none')], end(guid=0))[0].startswith('NO_GUIDS'))
        self.assertEqual(w.w1_verdict(a, end(), b[:1], end())[0], 'PARTIAL')

    def test_g0(self):
        good = w.fields('WCARGO row=end gen slots=900 rows=3 sorted=yes uid_seed_digest=aa state_digest=bb with_nodes=1 multi_node=0 node_mismatch=0 disabled=0 rec_found=1 rec_missing=0 unreadable=0 truncated=0 resources=read')
        self.assertEqual(w.g0_verdict(good, dict(good))[0], 'PASS')
        self.assertEqual(w.g0_verdict(good, dict(good, uid_seed_digest='zz'))[0], 'CHECK')
        self.assertEqual(w.g0_verdict(good, dict(good, sorted='no'))[0], 'CHECK')
        self.assertEqual(w.g0_verdict(good, dict(good, multi_node='1'))[0], 'CHECK')
        self.assertEqual(w.g0_verdict(good, dict(good, unreadable='2'))[0], 'CHECK')
        self.assertTrue(w.g0_verdict(good, None)[0].startswith('FAIL'))

    def test_c1(self):
        self.assertEqual(w.c1_verdict(1200, 1200)[0], 'SAVED')
        self.assertEqual(w.c1_verdict(1200, 1230)[0], 'SAVED')
        self.assertEqual(w.c1_verdict(1200, 0)[0], 'RESET')


if __name__ == '__main__':
    unittest.main()
