"""group_smoke.py against the mod's relay since 0.3.5: broadcast is the only mode (the mod refuses relay_mode pairs) and
coop-swarm takes no --only/--session; the smoke's stand-in command must use only options coop-swarm accepts and put
the stand-ins in s0's map area (live fk2, 2026-12-07: without --area they were in area 0, s0 in 200, never near)."""
import re, sys, unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'kit'))
import modref
SMOKE = (Path(__file__).resolve().parent.parent / 'kit/group_smoke.py').read_text()
SWARM = modref.mod_checkout() / 'mod/swarm.cpp'

class GroupSmokeTest(unittest.TestCase):
    def test_broadcast_is_the_default_mode_and_pairs_is_refused(self):
        self.assertRegex(SMOKE, r"MODE = os\.environ\.get\('GROUP_MODE', 'broadcast'\)")
        self.assertIn("if MODE != 'broadcast': raise SystemExit", SMOKE)

    @unittest.skipUnless(SWARM.exists(), 'no mod checkout with mod/swarm.cpp')
    def test_the_stand_ins_get_only_options_coop_swarm_takes(self):
        accepted = set(re.findall(r'a=="(--[\w-]+)"', SWARM.read_text()))
        call = SMOKE[SMOKE.index("['./coop-swarm.exe'"):]; call = call[:call.index('cwd=RUN')]
        used = set(re.findall(r"'(--[a-z][\w-]*)'", call))
        self.assertTrue(used and accepted)
        self.assertEqual(sorted(used - accepted), [])
        self.assertIn('--mode', used)
        self.assertIn('--area', used)   # broadcast puts players near per area: without s0's area the stand-ins are never near it

    def test_the_stand_ins_take_s0s_map_area(self):
        self.assertIn("re.findall(r'^MAP area (\\d+)$', modlog(0), re.M)", SMOKE)

if __name__ == '__main__':
    unittest.main()
