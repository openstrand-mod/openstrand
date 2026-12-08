#!/usr/bin/env python3
"""One game copy (s0) at full speed with the stand-in partner (coop-partner.exe) in slot 1.
Usage:
  solo.py TAG start [--unattended] [--body] [--replay FILE]   launch s0, peer mode, partner follows the porter
        --unattended  enter the game with keyboard automation (you away: it takes focus); otherwise you
                      enter the game and this waits for the porter, without input or focus changes
        --body        then run the own-body experiment once (create, watch 8 s, screenshot, remove)
  solo.py TAG stop                                             stop partner and game; save compare; slot verify
Deploy first (games stopped): deploy-mod.py TAG and, for a new proxy, deploy-proxy.py TAG + slot-probes.py."""
import json, subprocess, sys, time
from pathlib import Path
N = __import__('kitenv').N+''
DS = __import__('kitenv').DS+''
LAB = __import__('kitenv').LAB; EV = Path(N + '-live')
import os as _os
PARTNER = Path(_os.environ.get('PARTNER_EXE', __import__('kitenv').W+'/mod/build/coop-partner.exe'))
tag, cmd, opts = sys.argv[1], sys.argv[2], sys.argv[3:]
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
stopfile = EV / f'partner-{tag}.stop'; plog = EV / f'partner-{tag}.log'
def ds(*a, timeout=900):
    r = subprocess.run(['python3', '-B', __import__('kitenv').TOOLS + '/ds.py', '0', tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS)
    return (r.stdout + r.stderr).strip()
def say(*a): print(*a, flush=True)
if cmd == 'start':
    if '--no-launch' not in opts: say(ds('launch')[-200:])
    # auto_continue in mod.json loads the last save from the title screen (no input, no focus); AutoLogin 0 in the
    # copy's settings avoids the offline notices. Keyboard automation only as a fallback when nobody is at the keyboard.
    say('waiting for the game to load the last save by itself (no input is sent)')
    got = ds('wait', 'POSE available', '240')
    if not got or 'POSE available' not in got:
        if '--unattended' not in opts: raise SystemExit('not in the world after 4 minutes; see ds.py 0 TAG log / shot')
        say('fallback: keyboard automation'); say(ds('kenter', timeout=600)[-120:])
        got = ds('wait', 'POSE available', '600')
        if not got or 'POSE available' not in got: raise SystemExit('no porter: ' + str(got)[-200:])
    say('\n'.join(l for l in ds('log', '40').splitlines() if l.startswith('AUTO')))
    ds('double', 'peer')
    session = json.loads((LAB / 's0/redirect-data/mod/mod.json').read_text())['session']
    stopfile.unlink(missing_ok=True)
    args = [str(PARTNER), '--slot', '1', '--peer-slot', '0', '--role', 'client', '--session', str(session),
            '--seconds', '14400', '--stop', win(stopfile)]
    if '--replay' in opts: args += ['--replay', win(Path(opts[opts.index('--replay') + 1])), '--where-recorded']
    else: args += ['--follow']
    import os, shlex; args += shlex.split(os.environ.get('PARTNER_EXTRA', ''))
    subprocess.Popen(args, stdout=plog.open('w'), stderr=subprocess.STDOUT, cwd='/mnt/c')
    say('partner started; log', plog)
    got = ds('wait', '"event":"acquired"', '60'); say('double:', (got or 'not acquired in 60 s')[:120])
    if '--body' in opts:
        r = json.loads((EV / f'run-{tag}.json').read_text()); stamp = f"{r['pid']}-{r['created']:016x}"
        cmdf = LAB / 's0/redirect-data/mod/puppet.body'
        tmp = cmdf.with_suffix('.tmp'); tmp.write_text(f'create {stamp}\n'); tmp.replace(cmdf)
        time.sleep(8); say(ds('shot', 'body'))
        tmp.write_text(f'remove {stamp}\n'); tmp.replace(cmdf); time.sleep(2)
        say('\n'.join(l for l in ds('log', '200').splitlines() if l.startswith('BODY')))
    say('\n'.join(plog.read_text(errors='replace').splitlines()[-3:]))
elif cmd == 'stop':
    stopfile.write_text('stop\n'); time.sleep(2)
    say(ds('stop')[-200:])
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', _os.environ.get('DSKIT_SETTLE', '0')],
                           capture_output=True, text=True, cwd=DS)
    say('saves unchanged:', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')],
                           capture_output=True, cwd=DS)
        say(f'verify s{s}:', v.returncode == 0)
else:
    raise SystemExit(__doc__)
