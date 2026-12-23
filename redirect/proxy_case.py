"""One run of the avrt.dll proxy in a NEW synthetic fixture folder, for the native Windows tests (test_proxy_windows.py, test_service_windows.py):
the folder, the redirected roots, the environment, the fixture exe beside the proxy, and what came of it. Never launches ds.exe."""
import json
import os
import shutil
import subprocess
import uuid


def winpath(path):
    """Windows spelling of a path. Under WSL the child is a Windows process, so paths in its environment must be."""
    if os.name == 'nt':
        return str(path)
    return subprocess.run(['wslpath', '-w', str(path)], capture_output=True, text=True, check=True).stdout.strip()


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
