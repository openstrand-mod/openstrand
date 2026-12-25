import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'kit'))
import addconfig


class AddConfig(unittest.TestCase):
    def run_on(self, config, text):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / 'mod.json'
            p.write_text(json.dumps(config))
            out = addconfig.apply(p, {addconfig.ENV: text} if text is not None else {})
            self.assertEqual([x.name for x in Path(d).iterdir()], ['mod.json'])
            return out, json.loads(p.read_text())

    def test_adds_only_what_the_smoke_left_out(self):
        out, c = self.run_on({'a': False, 'b': 1}, '{"a": true, "c": true, "d": "x"}')
        self.assertEqual(out, ({'c': True, 'd': 'x'}, {'a': False}))
        self.assertEqual(c, {'a': False, 'b': 1, 'c': True, 'd': 'x'})

    def test_unset_changes_nothing(self):
        for text in (None, '', ' '):
            self.assertEqual(self.run_on({'a': 1}, text), (({}, {}), {'a': 1}))

    def test_refuses_what_is_not_a_flat_object(self):
        for text in ('{', '[1]', '{"a": {"b": 1}}', '{"a": null}'):
            with self.assertRaises(SystemExit):
                addconfig.wanted({addconfig.ENV: text})

    def test_a_players_settings_without_the_player(self):
        wrote = {'parked_vehicles': True, 'others': 15, 'story_lead': 'host', 'nickname': 'Sam', 'player_id': 7, 'job_token': 'secret', 'server': '1.2.3.4', 'off': False}
        with tempfile.TemporaryDirectory() as d:
            env = {addconfig.PLAYER: '1'}
            with self.assertRaises(SystemExit):
                addconfig.wanted(env, d)
            addconfig.remember(wrote, d)
            self.assertEqual(addconfig.wanted(env, d), {'parked_vehicles': True, 'others': 15, 'story_lead': 'host'})
            self.assertEqual(addconfig.wanted({}, d), {})
            both = dict(env, **{addconfig.ENV: '{"others": 3, "more": true}'})
            self.assertEqual(addconfig.wanted(both, d), {'parked_vehicles': True, 'others': 3, 'story_lead': 'host', 'more': True})
            p = Path(d) / 'mod.json'
            p.write_text('{"others": 2}')
            addconfig.apply(p, env, d)
            self.assertEqual(json.loads(p.read_text()), {'others': 2, 'parked_vehicles': True, 'story_lead': 'host'})

    def test_the_launch_applies_it_before_the_game_starts(self):
        text = (Path(__file__).resolve().parents[1] / 'kit/ds.py').read_text()
        self.assertLess(text.index('addconfig.apply('), text.index('launch_instance.launch('))


if __name__ == '__main__':
    unittest.main()
