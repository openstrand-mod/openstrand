#!/usr/bin/env python3
"""Windows probe only: require actual marker bytes and unchanged real save roots.

The hooks-disabled mutant checks folder APIs before writing anything and fails
without placing a probe file in the real folders. Never runs ds.exe.
"""
import json
from pathlib import Path
import subprocess
import shutil
from common import digest, load_profile, parser, run, safe_destination, write_json
from redirect_support import Bridge, proxy_file, redirect_env, win, module_mode
from snapshot_saves import compare_now


def assert_report(report, instance, environment):
    if not report.get('ok') or report.get('hooks_active') is not True:
        raise ValueError('probe did not establish active hooks')
    expected = environment['COOP_REDIRECT_INSTANCE'].lower()+'\\local'
    if report['known'].lower() != expected or report['env'].lower() != expected:
        raise ValueError('folder and environment destinations differ')
    if any(report[k] != v for k, v in {'marker_error': 0, 'real_error': 0, 'denied_error': 5, 'traversal_error': 5}.items()):
        raise ValueError('write/error contract failed')
    # Verify actual file state, not logs or the executable's success bit.
    marker = report['marker'].lower()
    prefix = expected+'\\kojimaproductions\\_coop_probe\\'
    if not marker.startswith(prefix): raise ValueError('marker outside instance')
    name = marker[len(prefix):]
    if not name.startswith('marker-') or not name[7:].isdigit(): raise ValueError('invalid marker name')
    data = Path(instance)/'redirect-data/local/KojimaProductions'
    for p in (data/'_coop_probe'/name, data/'DeathStrandingDC/_coop_probe'/name):
        safe = safe_destination(p, load_profile())
        if safe.is_symlink() or safe.stat().st_nlink != 1 or safe.read_bytes() != b'coop redirect probe\n':
            raise ValueError('marker missing/shared/wrong content')
    return True


DECOY_DIR = '_coop_decoy'
DECOY_BYTES = b'only in the real tree\n'
ABSENT = (2, 3)  # ERROR_FILE_NOT_FOUND, ERROR_PATH_NOT_FOUND


def make_decoy(instance, profile):
    """A stand-in "real" Local folder holding a file the instance never wrote.

    The probe runs with COOP_REAL_LOCAL pointing here, so the actual save tree is not even named, yet the
    proxy sees the same kind of root it sees in a game launch. Returns (local_root, decoy_file)."""
    local = safe_destination(Path(instance)/'redirect-probe-decoy'/'local', profile)
    folder = safe_destination(local/'KojimaProductions'/'DeathStrandingDC'/DECOY_DIR, profile)
    folder.mkdir(parents=True, exist_ok=True)
    decoy = safe_destination(folder/'decoy.dat', profile)
    if decoy.exists():
        if decoy.is_symlink() or decoy.stat().st_nlink != 1 or decoy.read_bytes() != DECOY_BYTES:
            raise ValueError('decoy file changed/shared')
    else:
        with decoy.open('xb') as out: out.write(DECOY_BYTES)
    return local, decoy


def assert_query_report(report, instance, decoy):
    """Reads, existence checks and enumeration under the real-looking root answer from the instance copy only."""
    for key in ('decoy_read_error', 'decoy_attr_error', 'decoy_dir_error'):
        if report.get(key) not in ABSENT: raise ValueError('decoy file visible through the proxy: '+key)
    if report.get('decoy_attr_found') is not False or report.get('decoy_dir_found') is not False:
        raise ValueError('decoy attributes visible through the proxy')
    if report.get('readback_ok') is not True or report.get('readback_size') != len(b'coop redirect probe\n'):
        raise ValueError('written file not readable through the real-looking path')
    if report.get('root_find_error') != 0 or report.get('probe_find_error') != 0:
        raise ValueError('enumeration under the real-looking root failed')
    root, names = report.get('root_names'), report.get('probe_names')
    if not isinstance(root, list) or not isinstance(names, list): raise ValueError('enumeration missing')
    if DECOY_DIR in root or '_coop_probe' not in root: raise ValueError('root listing is not the instance copy')
    marker = report['marker'].rsplit('\\', 1)[1]
    # State, not the probe's word: the listing seen through the real-looking path must equal what is on disk in the
    # instance's probe folder (a reused slot keeps markers from earlier probes), and hold this run's marker.
    # The folder the probe lists (redirect_probe.cpp: real\KojimaProductions\DeathStrandingDC\_coop_probe). Its sibling above
    # can hold the same leftovers by chance (a slot seeded from another does not).
    on_disk = sorted(p.name for p in (Path(instance)/'redirect-data/local/KojimaProductions/DeathStrandingDC/_coop_probe').iterdir())
    if sorted(names) != on_disk or marker not in names:
        raise ValueError('probe folder listing is not exactly the instance copy')
    # State, not the probe's word: the decoy is untouched and the instance never received it.
    if Path(decoy).read_bytes() != DECOY_BYTES: raise ValueError('decoy file changed')
    if (Path(instance)/'redirect-data/local/KojimaProductions/DeathStrandingDC'/DECOY_DIR).exists():
        raise ValueError('decoy folder appeared in the instance copy')
    return True


def cleanup_probe(instance, report):
    """Remove the probe's own marker files and empty probe folders from the instance copy once they are verified,
    so a seeded save tree is not left holding probe leftovers."""
    data = Path(instance)/'redirect-data/local/KojimaProductions'
    name = report['marker'].rsplit('\\', 1)[1]
    for folder in (data/'_coop_probe', data/'DeathStrandingDC/_coop_probe'):
        marker = folder/name
        if marker.is_file() and not marker.is_symlink(): marker.unlink()
        try: folder.rmdir()
        except OSError: pass


def probe(profile, instance, executable, baseline, output, dll=None, bridge=None, module_probe=None):
    instance = safe_destination(instance, profile)
    output = safe_destination(output, profile)
    if output.exists(): raise ValueError('proof output exists; use a fresh path')
    before = json.loads(Path(baseline).read_text())
    if not compare_now(profile, before)['ok']: raise ValueError('baseline already changed')
    environment = redirect_env(profile, instance)
    decoy_local, decoy_file = make_decoy(instance, profile)
    environment = dict(environment, COOP_REAL_LOCAL=win(decoy_local))
    config = output.with_suffix('.probe-config.json')
    dll = Path(dll or proxy_file(instance))
    settings = {'exe': win(executable), 'dll': win(dll), 'env': environment}
    if module_probe is not None:
        module_probe = Path(module_probe)
        staged = safe_destination(instance/'redirect-data'/'probe-modules'/digest(module_probe)/'redirect_probe_module.dll', profile)
        staged.parent.mkdir(parents=True, exist_ok=True)
        if staged.exists():
            if staged.is_symlink() or staged.stat().st_nlink != 1 or digest(staged) != digest(module_probe):
                raise ValueError('staged module changed/shared')
        else:
            with module_probe.open('rb') as inp, staged.open('xb') as out: shutil.copyfileobj(inp, out)
        settings['module_probe'] = win(staged)
    write_json(config, settings, profile)
    bridge = bridge or Bridge()
    try:
        result = subprocess.run(bridge.command('probe', config), capture_output=True, text=True, timeout=180 if module_probe is not None else 45)
        if result.returncode: raise ValueError('probe failed: '+result.stdout+result.stderr)
        report = json.loads(result.stdout)
        assert_report(report, instance, environment)
        assert_query_report(report, instance, decoy_file)
        cleanup_probe(instance, report)
        if module_probe is not None: assert_module_reports(report.get('module_tests'))
    finally:
        unchanged = compare_now(profile, before)
        if not unchanged['ok']: raise ValueError('REAL saves changed: '+json.dumps(unchanged))
    proof = {'ok': True, 'query_redirect': True, 'instance': str(instance.resolve()), 'proxy_sha256': digest(dll),
             'module_matrix': module_probe is not None, 'module_policy': module_mode(profile, instance), 'probe_sha256': digest(executable), 'report': report, 'saves': unchanged}
    write_json(output, proof, profile)
    return proof


def assert_module_reports(reports):
    if not isinstance(reports, list) or len(reports) != 6:
        raise ValueError('six module policy probes required')
    expected = {(mode, kind) for mode in ('strict', 'allowlist', 'log-only') for kind in ('system', 'instance')}
    observed = set()
    for entry in reports:
        key = (entry['policy'], entry['kind'])
        if key not in expected or key in observed: raise ValueError('module matrix missing/duplicate case')
        observed.add(key)
        if entry['policy'] == 'strict':
            if entry['returncode'] != 125: raise ValueError('strict did not refuse late module')
        else:
            detail = entry.get('report') or {}
            if (entry['returncode'] != 0 or detail.get('module_loaded') is not True or
                detail.get('iat_patched') is not True or detail.get('iat_checked', 0) < 1 or
                detail.get('worker_thread') == detail.get('main_thread') or not detail.get('worker_thread')):
                raise ValueError('late module IAT/worker contract failed')
    return True


def main():
    p = parser(__doc__)
    p.add_argument('--instance', required=True, type=Path)
    p.add_argument('--exe', required=True, type=Path)
    p.add_argument('--baseline', required=True, type=Path)
    p.add_argument('--output', required=True, type=Path)
    p.add_argument('--module-probe', type=Path, help='same-source probe DLL; runs all six late-module cases')
    p.add_argument('--dll', type=Path, help='alternate library, e.g. hooks-disabled mutant')
    a = p.parse_args()
    return probe(load_profile(a.profile), a.instance, a.exe, a.baseline, a.output, a.dll, module_probe=a.module_probe)


if __name__ == '__main__': run(main)
