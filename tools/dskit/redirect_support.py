"""Private proxy deployment and Windows bridge helpers; no games on import."""
import json
import re
import os
from pathlib import Path
import subprocess
import select
import sys
import time
import dsconfig
from common import base, digest, safe_destination, write_json
from prepare_instances import STATE, verify_sources, windows_path

PROXY = 'd3dcompiler_47.dll'
ORIGINAL = 'd3dcompiler_47_original.dll'
DEPLOY = '.ds-redirect.json'
GAME_DLL = 'd3dcompiler_47.dll'   # the game's own DLL (pinned in the profile)
AVRT = 'avrt.dll'                  # release proxy name: imported by ds.exe, not shipped with the game
DEFAULT_VARIANT = 'd3dcompiler_47'
# variant -> (proxy file, file holding the game's original). A record without a variant is the legacy d3dcompiler_47 one.
VARIANTS = {'d3dcompiler_47': (PROXY, ORIGINAL), 'avrt': (AVRT, GAME_DLL)}
HERE = Path(__file__).resolve().parent
REDIRECT = HERE.parents[1] / 'redirect'   # the repository's own proxy folder (pe_loader.py, windows_runner.py)


def win(path):
    result = windows_path(path)
    if result is None:
        # The bridge can read files in a WSL checkout using its UNC path.
        result = subprocess.check_output(['wslpath', '-w', str(Path(path).absolute())], text=True).strip()
    return result


def load_state(instance):
    state = json.loads((Path(instance)/STATE).read_text())
    if Path(state['destination']).resolve() != Path(instance).resolve():
        raise ValueError('instance state path mismatch')
    dep = Path(instance)/DEPLOY
    if dep.exists(): state['redirect_deployment'] = json.loads(dep.read_text())
    return state


def variant_of(deployment):
    variant = deployment.get('variant', DEFAULT_VARIANT)
    if variant not in VARIANTS: raise ValueError('unknown proxy variant: '+repr(variant))
    return variant


def proxy_name(deployment): return VARIANTS[variant_of(deployment)][0]


def original_name(deployment): return VARIANTS[variant_of(deployment)][1]


def proxy_file(instance):
    """The deployed proxy of an instance, named by its deployment record (legacy d3dcompiler_47 when none)."""
    record = Path(instance)/DEPLOY
    return Path(instance)/(proxy_name(json.loads(record.read_text())) if record.exists() else PROXY)


def _present(instance, name):
    return any(p.name.casefold() == name.casefold() for p in Path(instance).iterdir())


def deployment_plan(state, proxy_hash, variant=DEFAULT_VARIANT):
    if variant not in VARIANTS: raise ValueError('unknown proxy variant: '+repr(variant))
    entry = next(f for f in state['files'] if f['path'] == GAME_DLL)
    if entry['action'] != 'link' or not entry['sha256']:
        raise ValueError('proxy target must be a reviewed pinned linked DLL')
    if variant == 'avrt':
        if any(f['path'].casefold() == AVRT for f in state['files']):
            raise ValueError('avrt.dll name collision: the game ships it')
        return {'schema': 1, 'variant': 'avrt', 'proxy_sha256': proxy_hash, 'original_sha256': entry['sha256'],
                'operations': [{'action': 'keep-linked-source-entry', 'path': GAME_DLL},
                               {'action': 'exclusive-copy-proxy', 'path': AVRT},
                               {'action': 'exclusive-create', 'path': 'steam_appid.txt', 'content': '1850570\n'}],
                'source_link_delta': 0,
                'limitation': 'configurable IAT module policy; initializer/native write containment UNPROVEN'}
    if any(f['path'].casefold() == ORIGINAL.casefold() for f in state['files']):
        raise ValueError('original DLL name collision')
    return {'schema': 1, 'proxy_sha256': proxy_hash, 'original_sha256': entry['sha256'],
            'operations': [{'action': 'unlink-instance-entry', 'path': PROXY},
                           {'action': 'exclusive-copy-from-source', 'path': ORIGINAL},
                           {'action': 'exclusive-copy-proxy', 'path': PROXY},
                           {'action': 'exclusive-create', 'path': 'steam_appid.txt', 'content': '1850570\n'}],
            'source_link_delta': -1,
            'limitation': 'configurable IAT module policy; initializer/native write containment UNPROVEN'}


def verify_deployment(instance, deployment):
    instance = Path(instance)
    variant = variant_of(deployment)
    proxy, original = VARIANTS[variant]
    if variant == 'avrt':
        if deployment['proxy_sha256'] == deployment['original_sha256']: raise ValueError('proxy equals the game DLL')
        if _present(instance, ORIGINAL): raise ValueError('stale renamed original beside the avrt proxy: '+ORIGINAL)
        # The game's own DLL is a hard link to the source (shared by design), so only content is checked here;
        # verify_sources checks the link identity.
        g = instance/GAME_DLL
        if g.is_symlink() or not g.is_file() or digest(g) != deployment['original_sha256']:
            raise ValueError('game DLL missing or changed: '+GAME_DLL)
        p = instance/proxy
        if p.is_symlink() or not p.is_file() or p.stat().st_nlink != 1 or digest(p) != deployment['proxy_sha256']:
            raise ValueError('proxy missing, shared or changed: '+proxy)
    else:
        if _present(instance, AVRT): raise ValueError('both proxies present: avrt.dll beside the d3dcompiler_47 proxy')
        for name, sha in ((proxy, deployment['proxy_sha256']), (original, deployment['original_sha256'])):
            p = instance/name
            if p.is_symlink() or not p.is_file() or p.stat().st_nlink != 1 or digest(p) != sha:
                raise ValueError('proxy/original missing, shared or changed: '+name)
    appid = instance/'steam_appid.txt'
    if appid.is_symlink() or not appid.is_file() or appid.stat().st_nlink != 1 or appid.read_bytes() != b'1850570\n':
        raise ValueError('private steam_appid.txt missing or incorrect')


def deploy(profile, instance, proxy, peers=(), variant=DEFAULT_VARIANT):
    import shutil
    if variant not in VARIANTS: raise ValueError('unknown proxy variant: '+repr(variant))
    instance = safe_destination(instance, profile)
    state = load_state(instance)
    peer_states = [load_state(p) for p in peers]
    if 'redirect_deployment' in state: raise ValueError('already deployed')
    verify_sources(state, profile, peer_states)
    proxy = Path(proxy)
    # Validate proxy architecture and forwarding exports before touching a slot.
    sys.path.insert(0, str(REDIRECT))
    from pe_loader import inspect
    facts = inspect(proxy)
    source = Path(state['source'])/GAME_DLL
    if variant == 'avrt':
        if not facts['exports']: raise ValueError('proxy has no exports')
    else:
        expected = inspect(source)['exports']
        if facts['exports'] != expected or not expected:
            raise ValueError('proxy export/ordinal set differs from source')
    d = deployment_plan(state, digest(proxy), variant)
    names = (ORIGINAL, 'steam_appid.txt', DEPLOY) if variant != 'avrt' else (AVRT, 'steam_appid.txt', DEPLOY)
    for name in names:
        p = safe_destination(instance/name, profile)
        if p.exists() or _present(instance, name): raise ValueError('deployment output already exists: '+name)
    # Never write through the linked DLL. A failure leaves the slot closed for inspection.
    if variant == 'avrt':
        pairs = ((proxy, instance/AVRT),)
    else:
        (instance/PROXY).unlink()
        pairs = ((source, instance/ORIGINAL), (proxy, instance/PROXY))
    for src, dst in pairs:
        with dst.open('xb') as out, src.open('rb') as inp:
            shutil.copyfileobj(inp, out)
    with (instance/'steam_appid.txt').open('xb') as f: f.write(b'1850570\n')
    verify_deployment(instance, d)
    write_json(instance/DEPLOY, d, profile)
    verify_sources(load_state(instance), profile, peer_states)
    return {'ok': True, 'deployment': d}


def _private_copy(src, dst, expected_sha):
    import shutil
    with Path(src).open('rb') as inp, dst.open('xb') as out: shutil.copyfileobj(inp, out)
    if digest(dst) != expected_sha: raise ValueError('copy mismatch: '+dst.name)


def switch_variant(profile, instance, proxy, variant, peers=(), apply=False):
    """Switch a stopped, deployed instance between the d3dcompiler_47 and avrt proxy layouts.

    d3dcompiler_47 layout: private proxy as d3dcompiler_47.dll + private d3dcompiler_47_original.dll.
    avrt layout: the game's own d3dcompiler_47.dll (hard link to the source again) + private avrt.dll.
    Entries are replaced with os.replace, never written through a link. A crash in between leaves a layout
    verify_deployment refuses; no auto-repair. The proxy argument is the proxy of the TARGET variant.
    Switching back needs the proxy that was replaced (checked against the hash kept in the avrt record).
    """
    if variant not in VARIANTS: raise ValueError('unknown proxy variant: '+repr(variant))
    instance = safe_destination(instance, profile)
    state = load_state(instance)
    peer_states = [load_state(p) for p in peers]
    verify_sources(state, profile, peer_states)
    deployment = state.get('redirect_deployment')
    if not deployment: raise ValueError('switch requires a deployed proxy')
    current = variant_of(deployment)
    if current == variant: raise ValueError('already variant '+variant+'; use upgrade')
    verify_deployment(instance, deployment)
    sidecar = safe_destination(instance/DEPLOY, profile)
    if sidecar.is_symlink() or sidecar.stat().st_nlink != 1: raise ValueError('deployment record must be private')
    proxy = Path(proxy)
    sys.path.insert(0, str(REDIRECT))
    from pe_loader import inspect
    facts = inspect(proxy)
    source = Path(state['source'])/GAME_DLL
    if variant == 'avrt':
        if not facts['exports']: raise ValueError('proxy has no exports')
        record = dict(deployment_plan(state, digest(proxy), 'avrt'), previous_proxy_sha256=deployment['proxy_sha256'])
    else:
        if facts['exports'] != inspect(source)['exports'] or not facts['exports']:
            raise ValueError('proxy export/ordinal set differs from source')
        previous = deployment.get('previous_proxy_sha256')
        if previous and digest(proxy) != previous:
            raise ValueError('proxy differs from the one this instance had before the avrt switch')
        record = deployment_plan(state, digest(proxy), 'd3dcompiler_47')
    if record['original_sha256'] != deployment['original_sha256']: raise ValueError('original hash differs from record')
    if digest(source) != record['original_sha256']: raise ValueError('source DLL differs from pin')
    if not apply:
        return {'ok': True, 'from': current, 'to': variant, 'old_proxy_sha256': deployment['proxy_sha256'],
                'new_proxy_sha256': record['proxy_sha256'], 'operations': record['operations']}
    t_proxy = safe_destination(instance/'.ds-proxy-switch.tmp', profile)
    t_game = safe_destination(instance/'.ds-game-switch.tmp', profile)
    t_record = safe_destination(instance/'.ds-record-switch.tmp', profile)
    if any(t.exists() for t in (t_proxy, t_game, t_record)): raise ValueError('unfinished switch; inspect temporary files')
    _private_copy(proxy, t_proxy, record['proxy_sha256'])
    write_json(t_record, record, profile)
    if variant == 'avrt':
        os.link(source, t_game)                    # the game's own DLL, linked as provisioning made it
        if digest(t_game) != record['original_sha256']: raise ValueError('linked game DLL mismatch')
        os.replace(t_game, instance/GAME_DLL)      # replaces the private proxy entry, source untouched
        os.replace(t_proxy, instance/AVRT)
        (instance/ORIGINAL).unlink()
    else:
        _private_copy(source, t_game, record['original_sha256'])
        os.replace(t_game, instance/ORIGINAL)
        os.replace(t_proxy, instance/GAME_DLL)     # replaces the link entry, source untouched
        (instance/AVRT).unlink()
    os.replace(t_record, sidecar)
    verify_sources(load_state(instance), profile, peer_states)
    return {'ok': True, 'deployment': record, 'from': current, 'to': variant, 'probe_invalidated': True}


def upgrade_proxy(profile, instance, proxy, peers=(), apply=False, *, allow_current=False):
    """Replace only an already private deployed proxy, never its linked source.

    Requires the verifier to stop this instance first. A crash between the two
    replacements leaves a hash mismatch that blocks launch; no auto-repair.
    """
    instance = safe_destination(instance, profile)
    state = load_state(instance)
    peer_states = [load_state(p) for p in peers]
    verify_sources(state, profile, peer_states)
    deployment = state.get('redirect_deployment')
    if not deployment: raise ValueError('upgrade requires deployed proxy')
    verify_deployment(instance, deployment)
    sidecar = safe_destination(instance/DEPLOY, profile)
    if sidecar.is_symlink() or sidecar.stat().st_nlink != 1:
        raise ValueError('deployment record must be private')
    sys.path.insert(0, str(REDIRECT))
    from pe_loader import inspect
    proxy = Path(proxy)
    facts = inspect(proxy)
    if variant_of(deployment) == 'avrt':
        if not facts['exports']: raise ValueError('proxy has no exports')
    elif facts['exports'] != inspect(instance/ORIGINAL)['exports']:
        raise ValueError('upgrade exports differ from original')
    updated = dict(deployment, proxy_sha256=digest(proxy))
    if updated['proxy_sha256'] == deployment['proxy_sha256']:
        if apply and allow_current:
            return {'ok': True, 'deployment': deployment, 'probe_invalidated': False}
        raise ValueError('proxy hash unchanged')
    if not apply: return {'ok': True, 'old_sha256': deployment['proxy_sha256'], 'new_sha256': updated['proxy_sha256']}
    temp_proxy = safe_destination(instance/'.ds-proxy-upgrade.tmp', profile)
    temp_record = safe_destination(instance/'.ds-record-upgrade.tmp', profile)
    if temp_proxy.exists() or temp_record.exists(): raise ValueError('unfinished upgrade; inspect temporary files')
    with proxy.open('rb') as inp, temp_proxy.open('xb') as out:
        import shutil
        shutil.copyfileobj(inp, out)
    if digest(temp_proxy) != updated['proxy_sha256']: raise ValueError('upgrade copy mismatch')
    write_json(temp_record, updated, profile)
    # os.replace changes directory entries, never truncates either old file.
    os.replace(temp_proxy, instance/proxy_name(deployment))
    os.replace(temp_record, sidecar)
    verify_sources(load_state(instance), profile, peer_states)
    return {'ok': True, 'deployment': updated, 'probe_invalidated': True}


def module_mode(profile, instance):
    config = safe_destination(Path(instance)/'.ds-module-policy.json', profile)
    if not config.exists(): return 'strict'
    if config.is_symlink() or config.stat().st_nlink != 1:
        raise ValueError('module config must be private')
    value = json.loads(config.read_text())
    if not isinstance(value, dict) or set(value) != {'module_policy'} or value['module_policy'] not in ('strict', 'allowlist', 'log-only'):
        raise ValueError('invalid module policy config')
    return value['module_policy']


def isolate_objects(profile, instance):
    """Names of the game's kernel objects this slot isolates (redirect/objects.h), from a private
    single-link .ds-isolate-objects.json {"objects": [...]}. Absent: observe only (every name logged once)."""
    config = safe_destination(Path(instance)/'.ds-isolate-objects.json', profile)
    if not config.exists(): return []
    if config.is_symlink() or config.stat().st_nlink != 1:
        raise ValueError('object isolation config must be private')
    value = json.loads(config.read_text())
    if not isinstance(value, dict) or set(value) != {'objects'} or not isinstance(value['objects'], list):
        raise ValueError('invalid object isolation config')
    for name in value['objects']:
        if (not isinstance(name, str) or not 0 < len(name) <= 200 or '|' in name or '\\' in name
                or any(ord(c) < 0x20 or ord(c) == 0x7f for c in name)):
            raise ValueError('invalid object name: '+repr(name))
    if not re.fullmatch(r'[A-Za-z0-9_-]{1,32}', Path(instance).name):
        raise ValueError('instance folder name is not a valid object tag')
    return value['objects']


IPV4 = re.compile(r'(25[0-5]|2[0-4][0-9]|1[0-9][0-9]|[1-9]?[0-9])(\.(25[0-5]|2[0-4][0-9]|1[0-9][0-9]|[1-9]?[0-9])){3}')


def network_policy(profile, instance):
    """Outbound network policy for this slot (redirect/network_policy.h), from a private single-link
    .ds-network-policy.json {"network_policy": "enforce"|"log-only", "peers": ["a.b.c.d", ...]}.
    Absent: enforce with no peers, so the instance reaches loopback only and never the game's online service.
    log-only records the same verdicts without refusing, for discovery runs. Peers are the co-op partners' IPv4
    addresses (numeric only: host names are refused by the proxy); loopback is always allowed and is not listed."""
    config = safe_destination(Path(instance)/'.ds-network-policy.json', profile)
    if not config.exists(): return {'mode': 'enforce', 'peers': []}
    if config.is_symlink() or config.stat().st_nlink != 1:
        raise ValueError('network policy config must be private')
    value = json.loads(config.read_text())
    if (not isinstance(value, dict) or set(value) - {'network_policy', 'peers'} or 'network_policy' not in value
            or value['network_policy'] not in ('enforce', 'log-only')):
        raise ValueError('invalid network policy config')
    peers = value.get('peers', [])
    if not isinstance(peers, list) or len(peers) > 16 or len(set(peers)) != len(peers):
        raise ValueError('invalid network peer list')
    for peer in peers:
        if not isinstance(peer, str) or not IPV4.fullmatch(peer):
            raise ValueError('peer must be a numeric IPv4 address: '+repr(peer))
        first = int(peer.split('.')[0])
        if first == 127 or peer in ('0.0.0.0', '255.255.255.255') or 224 <= first <= 239:
            raise ValueError('peer must be a unicast, non-loopback address: '+peer)
    return {'mode': value['network_policy'], 'peers': peers}


def redirect_env(profile, instance):
    instance = Path(instance)
    data = safe_destination(instance/'redirect-data', profile)
    # Each subdirectory is a new writable namespace, never a game-file alias.
    for name in ('local', 'roaming', 'documents', 'savedgames', 'profile'):
        safe_destination(data/name, profile).mkdir(parents=True, exist_ok=True)
    local = base(profile, 'kojima_root').parent
    user = local.parent.parent
    net = network_policy(profile, instance)
    return {'COOP_MODULE_POLICY': module_mode(profile, instance), 'COOP_MODULE_INSTANCE': win(instance),
            'COOP_REDIRECT_INSTANCE': win(data), 'COOP_REDIRECT_STEAM': win(base(profile, 'steam_root')),
            'COOP_REAL_LOCAL': win(local), 'COOP_REAL_ROAMING': win(local.parent/'Roaming'),
            'COOP_REAL_DOCUMENTS': win(user/'Documents'), 'COOP_REAL_SAVEDGAMES': win(user/'Saved Games'),
            'COOP_ISOLATE_OBJECTS': '|'.join(isolate_objects(profile, instance)),
            'COOP_NETWORK_POLICY': net['mode'], 'COOP_NETWORK_PEERS': '|'.join(net['peers'])}


# The proxy switches that keep a disposable copy quiet and explain how it ends (redirect/test_run.h): the game's audio is
# flagged silent, and ExitProcess / TerminateProcess of the copy write the caller's stack to the proxy's audit log.
# Lab copies only; a player's session ignores both. DS_TEST_QUIET=0 leaves them off (to hear a copy).
QUIET_COPY = {'COOP_MUTE_AUDIO': '1', 'COOP_EXIT_TRACE': '1'}


def quiet_env(environ=None):
    value = (os.environ if environ is None else environ).get('DS_TEST_QUIET', '1')
    if value not in ('0', '1', ''):
        raise ValueError('DS_TEST_QUIET must be 0 or 1, not ' + repr(value))
    record = {'COOP_AUDIO_RECORD': '1'} if (os.environ if environ is None else environ).get('DS_AUDIO_RECORD') == '1' else {}   # the silenced sound, as audio.wav next to the audit log
    return {} if value == '0' else {**QUIET_COPY, **record}


class Bridge:
    def __init__(self, python=None):
        python = python or dsconfig.WINPY[:-1]   # the native Windows Python (WINPY without its -I)
        self.python = [python] if isinstance(python, str) else list(python)

    def command(self, mode, config):
        return [*self.python, '-I', win(REDIRECT/'windows_runner.py'), mode, win(config)]

    def start(self, config):
        child = subprocess.Popen(self.command('start', config), stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        try:
            # Windows helper prints identity while the primary thread is suspended.
            if not select.select([child.stdout], [], [], 15)[0]:
                raise ValueError('suspended process helper timed out')
            record = json.loads(child.stdout.readline())
        except Exception:
            child.communicate('abort\n', timeout=10)
            raise
        return child, record

    def resume(self, child):
        out, err = child.communicate('resume\n', timeout=15)
        if child.returncode or json.loads(out) != {'resumed': True}:
            raise ValueError('resume failed: '+err)

    def abort(self, child):
        if child.poll() is None: child.communicate('abort\n', timeout=10)

    # WSL interop can fail to start or finish a Windows program under load: such a run (no JSON line) is retried.
    retry_delays = (1, 2, 4)

    def helper(self, mode, config, timeout=30):
        """One JSON line from windows_runner MODE CONFIG, retried while the helper itself fails; None if it never ran."""
        last = ''
        for delay in (*self.retry_delays, None):
            try:
                r = subprocess.run(self.command(mode, config), capture_output=True, text=True, timeout=timeout)
                lines = r.stdout.strip().splitlines()
                if lines and lines[-1].startswith('{'): return json.loads(lines[-1])
                last = (r.stderr or r.stdout).strip()[-300:]
            except (OSError, subprocess.TimeoutExpired, ValueError) as error: last = str(error)[-300:]
            if delay is None: break
            time.sleep(delay)
        self.last_failure = last
        return None

    def stop(self, config):
        """Stop the recorded process (pid + creation time + image). A process that already exited is a clean result
        ('stopped': 'already exited ...'); a refusal or a helper that never ran raises."""
        r = self.helper('stop', config)
        if r is None: raise ValueError('stop refused: ' + (self.last_failure or 'Windows helper did not run'))
        if not r.get('ok'): raise ValueError('stop refused: ' + str(r.get('refused')))
        return r

    def status(self, config):
        """{'alive', 'state': running|exited|gone|reused} for the recorded process, or None if Windows could not be asked."""
        r = self.helper('status', config)
        return r if r and r.get('ok') else None
