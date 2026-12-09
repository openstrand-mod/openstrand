#!/usr/bin/env python3
"""Native Windows, game-free: the avrt.dll proxy in a NEW synthetic fixture folder.

A fixture exe that imports avrt.dll statically (as ds.exe does) runs from a temporary folder holding the proxy. Checks:
the proxy loaded first (the module bound to the exe's import is the folder's avrt.dll, not System32's), calls forward
to the real System32 DLL (same results as calling it directly, including a 5-argument call), the redirect initialised
(known-folder environment and a file under the "real" folder land in the instance) and the first forwarded call started
the mod bootstrap. The proxy works the same from a folder named outside ASCII (a player's C:\\Users\\José: accented
Latin, Greek, Cyrillic, CJK, an emoji and spaces). Negative controls: no proxy in the folder, and a mutant proxy with
broken forwarding, must fail.
Never launches ds.exe or touches a game or save root. --work-dir must be an existing disposable drive folder.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import uuid


def winpath(path):
    """Windows spelling of a path. Under WSL the child is a Windows process, so paths in its environment must be."""
    if os.name == 'nt':
        return str(path)
    return subprocess.run(['wslpath', '-w', str(path)], capture_output=True, text=True, check=True).stdout.strip()


UNICODE_NAME = 'Jos\u00e9 M\u00fcller \u03a9\u03bc\u03ad\u03b3\u03b1 \u041c\u0438\u0440 \u4e2d\u6587 \U0001F600'


def run_case(work, fixture, proxy, name='', args=(), extra_env=None):
    root = work/('avrt-proxy-'+uuid.uuid4().hex+(' '+name if name else ''))
    instance = root/'instance'
    data = instance/'redirect-data'
    (data/'mod').mkdir(parents=True)
    for name in ('local', 'roaming', 'documents', 'savedgames', 'profile'):
        (data/name).mkdir()
    env = {k: v for k, v in os.environ.items() if not k.startswith('COOP_')}
    env.update(COOP_REDIRECT_INSTANCE=winpath(data), COOP_MODULE_INSTANCE=winpath(instance), COOP_MODULE_POLICY='allowlist',
               COOP_NETWORK_POLICY='enforce')
    env.update(extra_env or {})
    reals = {}
    for key in ('LOCAL', 'ROAMING', 'DOCUMENTS', 'SAVEDGAMES'):
        reals[key] = root/('real-'+key.lower())
        reals[key].mkdir()
        env['COOP_REAL_'+key] = winpath(reals[key])
    (root/'fixture-steam').mkdir()
    env['COOP_REDIRECT_STEAM'] = winpath(root/'fixture-steam')
    if os.name != 'nt':  # WSL passes only the variables listed in WSLENV to Windows processes
        env['WSLENV'] = ':'.join(k for k in env if k.startswith('COOP_'))
    shutil.copyfile(fixture, instance/'fixture.exe')
    if proxy:
        shutil.copyfile(proxy, instance/'avrt.dll')
    r = subprocess.run([str(instance/'fixture.exe'), *args], cwd=instance, env=env, capture_output=True, text=True, timeout=60)
    out = dict(fixture=str(root), exit=r.returncode, stderr=r.stderr[-300:])
    logs = list(data.glob('redirect-*.log'))
    out['log'] = logs[0].read_text(encoding='utf-16-le', errors='replace') if logs else ''
    out['stdout'] = r.stdout
    if r.returncode == 0:
        out['report'] = json.loads(r.stdout.strip().splitlines()[-1])
        logs = list(data.glob('redirect-*.log'))
        out['mod_bootstrap'] = bool(logs) and 'MOD_ABSENT' in logs[0].read_text(encoding='utf-16-le', errors='replace')
        out['marker_in_instance'] = (data/'local'/'proxy-fixture-marker.txt').exists()
        out['marker_in_real'] = (reals['LOCAL']/'proxy-fixture-marker.txt').exists()
    return out


def passes(case):
    rep = case.get('report')
    return bool(case['exit'] == 0 and rep and rep['proxy_first'] and rep['real_distinct'] and rep['forwarded']
                and rep['env_redirected'] and rep['marker_error'] == 0 and case['mod_bootstrap']
                and case['marker_in_instance'] and not case['marker_in_real'])


def test_run_cases(a, proxy=None):
    """Quiet, explained test copies (test_run.h): the exit tracer, the audio mute and the refused option value."""
    problems = []
    proxy = proxy or a.proxy
    env = dict(COOP_EXIT_TRACE='1', COOP_MUTE_AUDIO='0')
    for how, code in (('exit-terminate', 7), ('exit-process', 9)):
        on = run_case(a.work_dir, a.fixture, proxy, args=(how,), extra_env=env)
        off = run_case(a.work_dir, a.fixture, proxy, args=(how,))
        word = 'TerminateProcess' if how == 'exit-terminate' else 'ExitProcess'
        line = [l for l in on['log'].splitlines() if l.startswith('EXIT_TRACE\tprocess end\t')]
        if on['exit'] != code or len(line) != 1 or f'{word}({code} = 0x{code:08x}) on thread ' not in line[0] or ' fixture.exe+0x' not in line[0]:
            problems.append(f'{how}: no trace of the process end (exit {on["exit"]}, lines {line})')
        if off['exit'] != code or 'EXIT_TRACE' in off['log']:
            problems.append(f'{how}: traced without COOP_EXIT_TRACE (exit {off["exit"]})')
        shutil.rmtree(on['fixture'], ignore_errors=True)
        shutil.rmtree(off['fixture'], ignore_errors=True)
    bad = run_case(a.work_dir, a.fixture, proxy, extra_env=dict(COOP_EXIT_TRACE='2'))
    if bad['exit'] == 0:
        problems.append('COOP_EXIT_TRACE=2 did not refuse startup')
    shutil.rmtree(bad['fixture'], ignore_errors=True)
    bad = run_case(a.work_dir, a.fixture, proxy, extra_env=dict(COOP_MUTE_AUDIO='yes'))
    if bad['exit'] == 0:
        problems.append('COOP_MUTE_AUDIO=yes did not refuse startup')
    shutil.rmtree(bad['fixture'], ignore_errors=True)
    mute = run_case(a.work_dir, a.fixture, proxy, args=('audio',), extra_env=dict(COOP_MUTE_AUDIO='1'))
    quiet = run_case(a.work_dir, a.fixture, proxy, args=('audio',))
    device = '"device":true' in mute['stdout']
    if device:
        if 'AUDIO_MUTE\tmuted\t' not in mute['log'] or 'AUDIO_MUTE\tfirst buffer silenced\t' not in mute['log']:
            problems.append('audio: the buffer the fixture played did not pass through the muting hook')
    elif 'AUDIO_MUTE\tnot muted\t' not in mute['log']:
        problems.append('audio: no endpoint, and no "not muted" record either')
    if 'AUDIO_MUTE' in quiet['log']:
        problems.append('audio: muted without COOP_MUTE_AUDIO')
    for c in (mute, quiet):
        shutil.rmtree(c['fixture'], ignore_errors=True)
    return problems, device


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--work-dir', type=Path, required=True)
    p.add_argument('--fixture', type=Path, required=True)
    p.add_argument('--proxy', type=Path, required=True)
    p.add_argument('--mutant', type=Path, required=True, help='proxy with broken forwarding; must fail')
    p.add_argument('--test-run-mutants', type=Path, nargs='*', default=[], help='proxies whose exit trace or audio mute is broken; each must fail the test-run cases')
    a = p.parse_args()
    if not a.work_dir.is_dir():
        raise SystemExit('existing disposable --work-dir required')
    good = run_case(a.work_dir, a.fixture, a.proxy)
    unicode = run_case(a.work_dir, a.fixture, a.proxy, UNICODE_NAME)
    no_proxy = run_case(a.work_dir, a.fixture, None)
    broken = run_case(a.work_dir, a.fixture, a.mutant)
    problems, device = test_run_cases(a)
    survived = [str(m) for m in a.test_run_mutants if not test_run_cases(a, m)[0]]
    if survived:
        problems.append('test-run mutants survived: ' + ', '.join(survived))
    ok = passes(good) and passes(unicode) and not passes(no_proxy) and not passes(broken) and not problems
    if not device:
        print('note: no audio render endpoint on this machine; the mute hook was checked only to report "not muted"')
    if ok:  # keep the fixture folders of a failing run for inspection
        for case in (good, unicode, no_proxy, broken):
            shutil.rmtree(case['fixture'], ignore_errors=True)
    for case in (good, unicode, no_proxy, broken):
        case.pop('log', None); case.pop('stdout', None)
    print(json.dumps(dict(ok=ok, test_run_problems=problems, good=good, unicode_folder=unicode, no_proxy_must_fail=no_proxy, mutant_must_fail=broken), indent=1))
    return 0 if ok else 1


if __name__ == '__main__':
    raise SystemExit(main())
