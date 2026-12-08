"""Deploy a mod DLL and/or proxy DLL into the stopped slots, as the old deploy-mod.py / deploy-proxy.py /
slot-probes.py did, with backups kept in the run folder. Refuses while a test copy's ds.exe runs (the real game does not count)."""
import os
import shutil
from pathlib import Path


def refuse_if_running(host):
    import winproc
    out = host.game_processes()
    if out is None: raise RuntimeError('cannot ask Windows which games run (process query failed); deploy needs every test copy stopped')
    running = [(pid, path) for pid, path in out if winproc.in_lab(path)]
    if running: raise RuntimeError(f"a test copy's ds.exe is running; deploy needs every test copy stopped: {running[:4]}")


def deploy_mod(env, host, profile, dll, slots=(0, 1)):
    from common import digest, safe_destination
    from prepare_instances import verify_sources
    from redirect_support import load_state
    dll = Path(dll)
    if not dll.is_file(): raise FileNotFoundError(f'--mod {dll}')
    refuse_if_running(host)
    done = []
    for i in slots:
        slot, peer = env.slot_dir(i), env.slot_dir(1 - i)
        verify_sources(load_state(slot), profile, [load_state(peer)])
        target = safe_destination(slot / 'redirect-data/mod/mod.dll', profile)
        assert target.is_file() and target.stat().st_nlink == 1 and not target.is_symlink(), 'mod.dll must be a private file'
        with (env.evidence / f's{i}-mod-before.dll').open('xb') as dst, target.open('rb') as src: shutil.copyfileobj(src, dst)
        temp = safe_destination(target.with_name('mod-upgrade.tmp'), profile)
        with temp.open('xb') as dst, dll.open('rb') as src: shutil.copyfileobj(src, dst)
        assert digest(temp) == digest(dll)
        os.replace(temp, target)
        done.append({'slot': i, 'sha256': digest(target)[:16]})
    return done


def deploy_proxy(env, host, profile, dll, slots=(0, 1)):
    """Proxy + fresh isolation and network probes (probe tools come from the proxy DLL's build folder)."""
    from common import safe_destination
    from prepare_instances import verify_sources
    from redirect_support import VARIANTS, load_state, proxy_file, switch_variant, upgrade_proxy, variant_of
    from run_net_probe import net_probe
    from run_probe import probe
    dll = Path(dll)
    if not dll.is_file(): raise FileNotFoundError(f'--proxy {dll}')
    # The proxy's file name picks the layout: avrt.dll = release variant, d3dcompiler_47.dll = the original one.
    variant = next((v for v, (name, _) in VARIANTS.items() if name == dll.name.lower()), None)
    if variant is None: raise ValueError(f'--proxy {dll.name}: expected one of {[n for n, _ in VARIANTS.values()]}')
    build = dll.parent
    for need in ('redirect_probe.exe', 'redirect_probe_module.dll', 'net_probe.exe'):
        if not (build / need).is_file(): raise FileNotFoundError(f'--proxy needs {need} beside {dll.name}')
    refuse_if_running(host)
    done = []
    for i in slots:
        slot, peer = env.slot_dir(i), env.slot_dir(1 - i)
        verify_sources(load_state(slot), profile, [load_state(peer)])
        with (env.evidence / f's{i}-proxy-before.dll').open('xb') as dst, proxy_file(slot).open('rb') as src: shutil.copyfileobj(src, dst)
        deployment = load_state(slot).get('redirect_deployment')
        if deployment and variant_of(deployment) != variant: r = switch_variant(profile, slot, dll, variant, [peer], True)
        else: r = upgrade_proxy(profile, slot, dll, [peer], True)
        regular, network = env.evidence / f's{i}-probe.json', env.evidence / f's{i}-net-probe.json'
        ok1 = probe(profile, slot, build / 'redirect_probe.exe', env.baseline(), regular, module_probe=build / 'redirect_probe_module.dll')['ok']
        ok2 = net_probe(profile, slot, build / 'net_probe.exe', env.baseline(), network)['ok']
        for output, target in ((regular, slot / '.ds-probe.json'), (network, slot / '.ds-net-probe.json')):
            target = safe_destination(target, profile)
            if target.exists():
                assert not target.is_symlink() and target.stat().st_nlink == 1
                with (env.evidence / f's{i}-old-{target.name}').open('xb') as dst, target.open('rb') as src: shutil.copyfileobj(src, dst)
            temp = target.with_suffix('.live-probe-tmp')
            with temp.open('xb') as dst, output.open('rb') as src: shutil.copyfileobj(src, dst)
            os.replace(temp, target)
        done.append({'slot': i, 'variant': variant, 'proxy': r['deployment']['proxy_sha256'][:16], 'probe_ok': bool(ok1), 'net_probe_ok': bool(ok2)})
    return done
