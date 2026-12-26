#!/usr/bin/env python3
"""Every job the jobmatch smoke plays is one the game would take: read from the kit's file and given to the C++ parser (world/job_vectors.cpp).
A job it refuses costs a live run otherwise ("JOB not loaded: the job needs stages")."""
import json
import math
import os
import re
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
KIT = ROOT / 'tools' / 'dskit' / 'kit'
sys.path.insert(0, str(KIT))
from group_play_route import challenge


def jobs():
    """JOBS as the smoke has it before it starts: its helpers and tables, without the games."""
    text = (KIT / 'jobmatch_smoke.py').read_text(encoding='utf-8')
    scope = dict(json=json, math=math, os=os, re=re, challenge=challenge, AS=set(), PARTS=[], PLAYER=False, **dict(zip('XYZ', map(float, re.search(r'^X, Y, Z = ([\d.]+), ([\d.]+), ([\d.]+)', text, re.M).groups()))))
    exec(compile(text[text.index('\ndef at('):text.index('\nTOKENS = ')], 'jobmatch_smoke.py', 'exec'), scope)
    for late in re.findall(r"^JOBS\['saves'\] = .*$", text, re.M):
        exec(late, scope)
    return scope['JOBS']


def verdicts(docs):
    subprocess.run(['make', '-s', 'build/job-vectors'], cwd=ROOT / 'world', check=True, stdout=subprocess.DEVNULL)
    out = subprocess.run([str(ROOT / 'world' / 'build' / 'job-vectors')], input=json.dumps({'docs': [json.dumps(d) for d in docs], 'routes': [], 'pastes': [], 'decodes': []}), capture_output=True, text=True, check=True).stdout
    return json.loads(out)['docs']


class JobmatchJobs(unittest.TestCase):
    def test_the_game_takes_them(self):
        all_ = jobs()
        self.assertGreater(len(all_), 30)
        self.assertEqual({}, {name: v['why'] for name, v in zip(all_, verdicts(all_.values())) if not v['ok']})

    def test_one_without_a_goal_is_refused(self):
        bare = {k: v for k, v in jobs()['posts'].items() if k not in ('stages', 'checkpoints')}
        self.assertEqual([False], [v['ok'] for v in verdicts([bare])])


if __name__ == '__main__':
    unittest.main()
