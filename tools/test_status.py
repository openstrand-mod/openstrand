#!/usr/bin/env python3
"""Game-free tests for status.py: the real data validates and its generated files are current; a small fixture
renders as expected; broken data (duplicate ids, broken links, contradicting statuses, bad grid cells) must fail;
--check catches a stale file; the fallback TOML parser reads what tomllib reads. A mutant of the link check must let
a broken link through, so the broken-link test can fail."""
import contextlib
import io
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT/'tools'))
import status  # noqa: E402

HEAD = '''
[[part]]
id = "story"
title = "Story mode"
intro = "Story intro."

[[part]]
id = "post-story"
title = "Post-story mode"
intro = "Post-story intro."

[[part]]
id = "both"
title = "Both parts"
intro = "Both intro."

[[part]]
id = "foundation"
title = "Foundation"
intro = "Foundation intro."

[[area]]
id = "meeting"
title = "Meeting other players"

[[area]]
id = "jobs"
title = "Jobs"

[[area]]
id = "tools"
title = "Player tools"

[[anchor]]
id = "two-player-link-legacy"
part = "story"
'''

FEATURES = {
    'partner-gear': '''
[[feature]]
id = "partner-gear"
name = "The partner's gear"
pillar = "story"
variant = ["shared"]
area = "meeting"
keys = ["partner_gear"]
legacy = true
status = "Supported"
verified = "2026-11-08"
record = "docs/VERIFICATION.md#a-section"
next = "none"
''',
    'others': '''
[[feature]]
id = "others"
name = "Other players near you"
pillar = "both"
area = "meeting"
keys = ["others"]
rules = ["map"]
status = "Experimental"
verified = "partly 2026-11-18"
record = "docs/VERIFICATION.md#a-section"
next = "live-test"
task = "Meet a player from another home."
test = "Setup: two PCs. Do: **Join group**. Expect: you see each other."
needs = "two-pcs"
''',
    'chat': '''
[[feature]]
id = "chat"
name = "Text chat"
pillar = "both"
area = "meeting"
status = "Supported"
verified = "2026-11-19"
next = "none"
''',
    'second': '''
[[feature]]
id = "second"
name = "A second feature to test"
pillar = "both"
area = "meeting"
priority = 1
status = "In development"
next = "live-test"
task = "Try it."
test = "Setup: x. Do: y. Expect: z."
needs = "game"
''',
    'job-cargo': '''
[[feature]]
id = "job-cargo"
name = "The job's own cargo"
pillar = "post-story"
area = "jobs"
status = "Planned"
record = "docs/VERIFICATION.md#anchored"
next = "build"
task = "Write the hand-in."
needs = "none"
''',
    'setup': '''
[[feature]]
id = "setup"
name = "Setup"
pillar = "foundation"
area = "tools"
status = "In development"
next = "research"
task = "Find the \\"wording\\"."
needs = "game"
''',
}

ENTITIES = '''
[columns]
spawn = "Spawns"
despawn = "Despawns"

[[entity]]
id = "mule"
name = "MULE"
category = "enemy"
verified = "2026-11-26"
record = "docs/VERIFICATION.md#a-section"
[entity.cells]
spawn = { state = "works", ref = "docs/VERIFICATION.md#a-section", note = "Many." }
despawn = "partly"
'''

STORY = '''
[[piece]]
id = "first-order"
episode = 0
kind = "order"
name = "The first order"
shared = { state = "works", ref = "docs/VERIFICATION.md#a-section" }
side_by_side = "unknown"
'''

VERIFICATION = '''# Verification

## A section

<a id="anchored"></a>
Text.

<a id="open-checks"></a>
### Open checks (the template links here)
'''


def features_text(**changes):
    """The fixture's features.toml; changes maps a feature id to new text (None drops it)."""
    blocks = dict(FEATURES)
    blocks.update(changes)
    return HEAD + ''.join(b for b in blocks.values() if b)


class Tree:
    """A throwaway copy of the repository's Markdown and templates with fixture data."""

    def __init__(self, base):
        self.root = Path(base)
        files = subprocess.run(['git', 'ls-files', '--cached', '--others', '--exclude-standard', '*.md'],
                               cwd=ROOT, capture_output=True, text=True).stdout.split()
        for f in files:
            if (ROOT/f).exists():
                (self.root/f).parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(ROOT/f, self.root/f)
        for f in ('STATUS.md', 'docs/TASKS.md', 'docs/status/entities.md', 'docs/status/story.md'):
            (self.root/f).unlink(missing_ok=True)
        for t in (ROOT/'docs'/'status').glob('*.md.in'):
            shutil.copyfile(t, self.root/'docs'/'status'/t.name)
        (self.root/'tools').mkdir(exist_ok=True)
        shutil.copyfile(ROOT/'tools'/'status.py', self.root/'tools'/'status.py')
        self.write('docs/VERIFICATION.md', VERIFICATION)
        self.write('docs/status/features.toml', features_text())
        self.write('docs/status/entities.toml', ENTITIES)
        self.write('docs/status/story.toml', STORY)

    def write(self, rel, text):
        (self.root/rel).parent.mkdir(parents=True, exist_ok=True)
        (self.root/rel).write_text(text, encoding='utf-8')

    def build(self):
        return status.build(self.root)

    def main(self, *args):
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()) as err:
            rc = status.main([*args, '--root', str(self.root)])
        return rc, err.getvalue()


class StatusTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.tree = Tree(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def errors_with(self, rel, text):
        self.tree.write(rel, text)
        outputs, errors = self.tree.build()
        return errors

    def assertFails(self, rel, text, fragment):
        errors = self.errors_with(rel, text)
        self.assertTrue(any(fragment in e for e in errors), f'expected an error with {fragment!r}, got {errors}')

    # ---------------------------------------------------------------------------------------------- the real data

    def test_real_data_is_valid_and_current(self):
        outputs, errors = status.build(ROOT)
        self.assertEqual(errors, [])
        for rel, text in outputs.items():
            self.assertEqual((ROOT/rel).read_text(encoding='utf-8'), text, f'{rel} is stale: run make status')

    def test_real_data_covers_every_part(self):
        data = status.load_toml(ROOT/'docs/status/features.toml')
        self.assertEqual({f['pillar'] for f in data['feature']}, {'story', 'post-story', 'both', 'foundation'})
        self.assertNotIn('Legacy', {f['status'] for f in data['feature']})  # legacy is a field, not a status
        groups = {status.group_of(f) for f in data['feature']}
        self.assertEqual(groups, {'new', 'working', 'dev', 'legacy'})

    # ------------------------------------------------------------------------------------------------- rendering

    def test_fixture_renders(self):
        outputs, errors = self.tree.build()
        self.assertEqual(errors, [])
        st = outputs['STATUS.md']
        self.assertTrue(st.startswith(status.GENERATED_MARK))
        self.assertIn('| [New — please test](#new--please-test) | 0 | 1 | 1 | 0 | 2 |', st)
        self.assertIn('| [Working](#working) | 1 | 0 | 0 | 0 | 1 |', st)
        self.assertIn('| [In development — not ready for testing](#in-development--not-ready-for-testing) | 0 | 0 | 1 | 1 | 2 |', st)
        self.assertIn('| [Legacy (kept, not developed)](#legacy-kept-not-developed) | 1 | 0 | 0 | 0 | 1 |', st)
        self.assertIn('| All | 2 | 1 | 2 | 1 | 6 |', st)
        self.assertLess(st.index('## New — please test'), st.index('## Working'))
        self.assertLess(st.index('## Working'), st.index('## In development'))
        self.assertLess(st.index('## In development'), st.index('## Legacy'))
        self.assertLess(st.index('A second feature'), st.index('Other players near you'))  # priority first
        self.assertIn('<a id="two-player-link-legacy"></a>', st)
        self.assertIn("| <a id=\"partner-gear\"></a>The partner's gear (`partner_gear`) | ", st)
        self.assertIn('Other players near you (`others`; rule `map`) | ', st)
        self.assertIn('| Experimental | Partly, 2026-11-18 |', st)
        self.assertIn('[record](docs/VERIFICATION.md#anchored)', st)
        self.assertIn('| <a id="setup"></a>Setup | ', st)
        self.assertIn('Foundation | In development | — | — |', st)
        self.assertIn('## Known gaps', st)
        tasks = outputs['docs/TASKS.md']
        self.assertIn('needs two PCs. [status](../STATUS.md#others) · [record](VERIFICATION.md#a-section)', tasks)
        self.assertIn('  - Test: Setup: two PCs.', tasks)
        self.assertIn('  - Task: Find the "wording".', tasks)
        self.assertNotIn('partner-gear', tasks)  # next = none: no task
        self.assertLess(tasks.index('### Live tests wanted'), tasks.index('## Working'))
        self.assertLess(tasks.index('id `others`'), tasks.index('## In development'))
        self.assertIn('### Research', tasks.split('## In development')[1])
        self.assertNotIn('  - Test: Setup: two PCs.', tasks.split('## In development')[1])
        self.assertIn('[CONTRIBUTING.md](../CONTRIBUTING.md)', tasks)
        (self.tree.root/'CONTRIBUTING.md').unlink()
        outputs, errors = self.tree.build()
        self.assertIn('CONTRIBUTING.md (not written yet)', outputs['docs/TASKS.md'])
        self.tree.write('CONTRIBUTING.md', '# Contributing\n')
        outputs, errors = self.tree.build()
        ent = outputs['docs/status/entities.md']
        self.assertIn('| <a id="mule"></a>MULE | [✅](../VERIFICATION.md#a-section) | 🟡 | '
                      '[2026-11-26](../VERIFICATION.md#a-section) |', ent)
        self.assertIn('- **MULE**, Spawns: Many.', ent)
        self.assertIn('| ✅ works | 1 | 0 |', ent)
        story = outputs['docs/status/story.md']
        self.assertIn('## Prologue', story)
        self.assertIn('| <a id="first-order"></a>The first order | order | [✅](../VERIFICATION.md#a-section) | ❔ |',
                      story)

    def test_keys_in_the_name(self):
        title = status.feature_title
        self.assertEqual(title({'name': 'Chat, Y', 'keys': ['chat'], 'rules': ['chat']}), 'Chat, Y (`chat`; rule `chat`)')
        self.assertEqual(title({'name': 'Voice', 'rules': ['voice', 'voice_range']}), 'Voice (rules `voice`, `voice_range`)')
        self.assertEqual(title({'name': 'MULEs (parked)', 'keys': ['a', 'b']}), 'MULEs (`a`, `b`; parked)')
        self.assertEqual(title({'name': 'Godmode (`godmode on`), ended (by exit)', 'keys': ['g']}),
                         'Godmode (`godmode on`), ended (`g`; by exit)')
        self.assertEqual(title({'name': 'Plain (x) y'}), 'Plain (x) y')

    def test_check_mode(self):
        self.assertEqual(self.tree.main('--check')[0], 1)  # nothing generated yet
        self.assertEqual(self.tree.main()[0], 0)
        self.assertEqual(self.tree.main('--check')[0], 0)
        path = self.tree.root/'STATUS.md'
        path.write_text(path.read_text(encoding='utf-8').replace('Supported', 'Supported!', 1), encoding='utf-8')
        rc, err = self.tree.main('--check')
        self.assertEqual(rc, 1)
        self.assertIn('STATUS.md is out of date', err)

    def test_invalid_data_writes_nothing(self):
        self.tree.write('docs/status/features.toml', features_text(setup=FEATURES['setup'].replace('"game"', '"pc"')))
        rc, err = self.tree.main()
        self.assertEqual(rc, 1)
        self.assertIn('needs must be one of', err)
        self.assertFalse((self.tree.root/'STATUS.md').exists())

    # -------------------------------------------------------------------------------------- broken data must fail

    def test_duplicate_feature_id(self):
        self.assertFails('docs/status/features.toml', features_text() + FEATURES['others'], 'duplicate id')

    def test_broken_record_anchor(self):
        bad = FEATURES['others'].replace('#a-section', '#no-such-section')
        self.assertFails('docs/status/features.toml', features_text(others=bad), 'no anchor #no-such-section')

    def test_record_to_missing_file(self):
        bad = FEATURES['others'].replace('docs/VERIFICATION.md', 'docs/NOPE.md')
        self.assertFails('docs/status/features.toml', features_text(others=bad), 'no such file')

    def test_status_contradictions(self):
        cases = [
            (FEATURES['setup'].replace('next = "research"', 'verified = "2026-11-20"\nnext = "research"'),
             'In development cannot be fully verified'),
            (FEATURES['partner-gear'].replace('verified = "2026-11-08"\n', ''), 'Supported needs verified'),
            (FEATURES['setup'].replace('next = "research"', 'next = "none"'), 'cannot have next = none'),
            (FEATURES['setup'].replace('status = "In development"', 'status = "Legacy"'), 'status must be one of'),
            (FEATURES['others'].replace('test = ', 'tset = '), 'missing test'),
            (FEATURES['others'].replace('needs = "two-pcs"\n', ''), 'needs must be one of'),
            (FEATURES['others'].replace('"partly 2026-11-18"', '"2026-13-01"'), 'not a real date'),
            (FEATURES['others'].replace('"partly 2026-11-18"', '"yesterday"'), 'verified must be'),
            (FEATURES['partner-gear'].replace('variant = ["shared"]\n', ''), 'a story feature needs variant'),
            (FEATURES['partner-gear'].replace('pillar = "story"', 'pillar = "lobby"'), 'pillar must be one of'),
            (FEATURES['others'].replace('id = "others"', 'id = "Others"'), 'kebab-case'),
            (FEATURES['others'].replace('next = ', 'colour = "red"\nnext = '), 'unknown fields'),
            (FEATURES['partner-gear'].replace('legacy = true', 'legacy = false'), 'legacy is only ever true'),
            (FEATURES['partner-gear'].replace('legacy = true', 'legacy = "yes"'), 'legacy must be true or false'),
            (FEATURES['others'].replace('area = "meeting"', 'area = "meeting"\nfocus = true'), 'focus is only ever false'),
            (FEATURES['partner-gear'].replace('legacy = true', 'legacy = true\nfocus = false'), 'already out of the testing focus'),
            (FEATURES['partner-gear'].replace('next = "none"', 'next = "build"\ntask = "x"\nneeds = "game"'),
             'a legacy feature is not developed'),
            (FEATURES['chat'].replace('area = "meeting"', 'area = "meeting"\npriority = 2'), 'priority only orders'),
            (FEATURES['second'].replace('priority = 1', 'priority = 0'), 'priority must be a positive integer'),
        ]
        for text, fragment in cases:
            with self.subTest(fragment=fragment):
                self.assertFails('docs/status/features.toml', features_text(**{text.split('"')[1]: text}), fragment)

    def test_feature_id_equal_to_a_heading(self):
        bad = FEATURES['job-cargo'].replace('id = "job-cargo"', 'id = "working"')
        self.assertFails('docs/status/features.toml', features_text(**{'job-cargo': bad}), 'also a heading')

    def test_broken_link_in_a_template(self):
        head = (ROOT/'docs/status/STATUS.head.md.in').read_text(encoding='utf-8')
        self.assertFails('docs/status/STATUS.head.md.in', head + '\nSee [nothing](docs/nothing.md).\n',
                         'STATUS.md: link docs/nothing.md')

    def test_bad_grid_cells(self):
        cases = [
            (ENTITIES.replace('despawn = "partly"', 'despawn = "fine"'), 'state must be one of'),
            (ENTITIES.replace('despawn = "partly"', 'teleport = "works"'), 'is not a column'),
            (ENTITIES.replace('category = "enemy"', 'category = "monster"'), 'category must be one of'),
            (ENTITIES.replace('#a-section", note', '#gone", note'), 'no anchor #gone'),
            (ENTITIES + '\n[[entity]]\nid = "mule"\nname = "MULE again"\ncategory = "enemy"\n', 'duplicate id'),
        ]
        for text, fragment in cases:
            with self.subTest(fragment=fragment):
                self.assertFails('docs/status/entities.toml', text, fragment)
        cases = [
            (STORY.replace('episode = 0', 'episode = "0"'), 'episode must be a whole number'),
            (STORY.replace('kind = "order"', 'kind = "quest"'), 'kind must be one of'),
            (STORY + STORY, 'duplicate id'),
            (STORY.replace('side_by_side = "unknown"', 'side_by_side = { state = "unknown", by = "me" }'),
             'unknown cell fields'),
        ]
        for text, fragment in cases:
            with self.subTest(fragment=fragment):
                self.assertFails('docs/status/story.toml', text, fragment)

    # ---------------------------------------------------------------------------------------------------- mutant

    def test_mutant_link_check_lets_broken_link_through(self):
        """With the link check gutted, the broken-anchor fixture validates: test_broken_record_anchor can fail."""
        bad = FEATURES['others'].replace('#a-section', '#no-such-section')
        with mock.patch.object(status.Links, 'problem', lambda self, target: None):
            errors = self.errors_with('docs/status/features.toml', features_text(others=bad))
        self.assertFalse(any('no-such-section' in e for e in errors), errors)


class TomlSubsetTest(unittest.TestCase):
    def test_reads_the_subset(self):
        data = status.parse_toml_subset('''
# comment
[columns]
a = "A \\"quoted\\" \\u00e9" # trailing comment
[[x]]
n = 3
b = true
l = ["p", "q",]
[x.cells]
c = { state = "works", note = "x # not a comment" }
[[x]]
n = -1
''')
        self.assertEqual(data['columns']['a'], 'A "quoted" é')
        self.assertEqual(data['x'][0], {'n': 3, 'b': True, 'l': ['p', 'q'],
                                        'cells': {'c': {'state': 'works', 'note': 'x # not a comment'}}})
        self.assertEqual(data['x'][1], {'n': -1})

    def test_refuses_outside_the_subset(self):
        for text in ('a = """x"""', "a = 'x'", 'a.b = "x"', 'a = "x"\na = "y"', 'a = [\n"x"]', 'a = 1.5',
                     'a = 2026-11-28', 'a = "x" y', '[t]\n[t]', 'a = "unterminated', 'a = { b = 1, }'):
            with self.subTest(text=text), self.assertRaises(status.TomlSubsetError):
                status.parse_toml_subset(text)

    @unittest.skipIf(status.tomllib is None, 'tomllib needs Python 3.11')
    def test_same_as_tomllib(self):
        for name in ('features', 'entities', 'story'):
            text = (ROOT/'docs/status'/f'{name}.toml').read_text(encoding='utf-8')
            self.assertEqual(status.parse_toml_subset(text), status.tomllib.loads(text), name)


if __name__ == '__main__':
    unittest.main()
