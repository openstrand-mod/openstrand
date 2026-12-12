"""Game-free checks of perceive_live.py's D3 stage 1 readout: the player-channel bucket parser and the notice verdicts it feeds.
The live runner itself needs two games; these tests pin the line format the mod writes (PERCEIVE ... bucket N self P r0 p..@..dm id..)
and prove the verdict can fail: a bucket of this game's own porter only is not the far body, and an off run has no record."""
from pathlib import Path
import sys
import unittest

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import perceive_live as P  # noqa: E402


class Bucket(unittest.TestCase):
    def test_parses_the_readout_before_the_pick(self):
        line = ('PERCEIVE stimuli pool count 55 held 1 made 1 updated 242 released 0 removed 0 lost 0 refused 0 guarded 0 faults 0 '
                'guard calls 291 guard ns 14800 sensor detour calls 7995 ns 1368268300 max ns 2486300 sensor calls 3366 skipped 0 '
                'swapped 0 cleared 25 picks 426 changes 5 unknown records 0 no channels 155 no player channel 0 empty player channel 2785 '
                'channel types seen 2 faults 0 bucket 2 self 201 r0 p201@1302dm id2097151 r1 p202@250dm id0')
        b = P.bucket_of(line)
        self.assertEqual((b['count'], b['self']), (2, 201))
        self.assertEqual([r['player'] for r in b['records']], [201, 202])
        self.assertEqual([r['dm'] for r in b['records']], [1302, 250])
        self.assertEqual([r['id'] for r in b['records']], [P.NO_ACTOR, 0])

    def test_an_empty_bucket_and_an_old_line(self):
        self.assertEqual(P.bucket_of('PERCEIVE stimuli pool count 1 held 0 made 1 bucket 0 self 201'),
                         dict(count=0, self=201, records=[]))
        self.assertIsNone(P.bucket_of('PERCEIVE stimuli pool count 1 held 0 made 1'))   # a line from before the readout
        self.assertIsNone(P.bucket_of(''))

    def test_the_far_body_verdict_can_fail(self):
        """What the live checks ask: the far client (202) is in the channel with a player id; a channel of only this game's
        porter, or one where the stimulus still carries the create's no-actor id, does not pass (the host-only mutant is the
        apply-off run, which has no bucket at all)."""
        def far(line):
            b = P.bucket_of(line)
            return [r for r in (b or {}).get('records', []) if r['player'] == P.FAR_BODY_PLAYER]
        self.assertTrue(far('bucket 2 self 201 r0 p201@1300dm id2097151 r1 p202@250dm id0'))
        self.assertFalse(far('bucket 1 self 201 r0 p201@1300dm id2097151'))          # only the porter
        self.assertFalse(far('PERCEIVE stimuli pool count 1 held 0 made 1'))          # the off run: no bucket
        self.assertFalse(all(r['id'] != P.NO_ACTOR for r in far('bucket 1 self 201 r0 p202@250dm id2097151')))   # copy not updated


if __name__ == '__main__':
    unittest.main()
