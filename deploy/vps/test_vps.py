"""The deployment without a server to rent (README.md in this folder, "Checks"): the Linux openstrand-server started on
loopback with exactly the command line of the unit install.sh writes (only the address, the port and the data path
changed), then what a tester's launcher and game do through it, and what the owner's openstrand-admin does to them.

  - the unit has every hardening line the README promises; a unit missing one is caught (mutant); systemd-analyze
    verify takes it where it is installed;
  - the invite the deploy prints reads back, through the launcher's own recogniser, as the server's key and port;
  - the server runs Public rules with identity keys: a sign-in by name is refused, a launcher's ticket signs in;
  - two players, each with his own key and relay token, see each other through the relay (coop-swarm, broadcast);
  - a stand-in that brings the group's key instead of a relay token is not answered (identity keys);
  - openstrand-admin lists the players, bans one (his relay presence ends, his launcher's calls and passes are refused),
    lifts the ban, kicks the other; a wrong prefix finds nothing;
  - no Steam id is written to the world file;
  - a server installed under the project's earlier name (coop-world) is taken over by install.sh: the world, the
    configuration with the group's key and the owner's key move to the new places, the old unit and binary go, a second
    run changes nothing, and both places existing is refused with nothing changed (mutants: a move that loses the
    world, a move without the refusal).

usage: test_vps.py OPENSTRAND_SERVER_LINUX COOP_SWARM VPS_INVITE"""
import json, os, re, shutil, subprocess, sys, tempfile, time, urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
REQUIRED = ['User=openstrand', 'Restart=always', 'NoNewPrivileges=yes', 'ProtectSystem=strict', 'PrivateTmp=yes',
            'ReadWritePaths=/var/lib/openstrand-server', 'MemoryMax=', 'LimitNOFILE=', 'CapabilityBoundingSet=',
            'ProtectHome=yes', '--policy public', '--policy-set identity=keys', '--bind 0.0.0.0',
            '--relay-key w${COOP_KEY}', '--prefix w${COOP_KEY}', '--ip-connections', '--ip-rate', '--ip-strikes']
failures = []


def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what, flush=True)
    if not ok: failures.append(what)


def missing(unit):
    return [r for r in REQUIRED if r not in unit]


sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools'))
import servertest  # noqa: E402



def http(port, path, method='GET', body=None):
    req = urllib.request.Request(f'http://127.0.0.1:{port}{path}', data=body, method=method)
    try:
        with urllib.request.urlopen(req, timeout=5) as r: return r.status, r.read().decode()
    except urllib.error.HTTPError as e:
        return e.code, e.read().decode()


def tree(root):
    return {str(p.relative_to(root)): (p.read_bytes() if p.is_file() else None) for p in sorted(root.rglob('*'))}


def migration(script, d):
    """install.sh --migrate-only below a scratch root; returns the failed check or None."""
    def run(root):
        return subprocess.run(['sh', str(script), '--migrate-only'], env={**os.environ, 'OPENSTRAND_TEST_ROOT': str(root)}, capture_output=True, text=True)
    root = d / 'earlier'
    shutil.rmtree(root, ignore_errors=True)
    files = {'var/lib/coop-world/world.json': b'{"objects":[]}', 'var/lib/coop-world/world.json.bak': b'backup',
             'etc/coop-world/coop-world.conf': b'COOP_PORT=49100\nCOOP_KEY=42\n', 'etc/coop-world/owner.key': b'secret key',
             'opt/coop-world/coop-world': b'old binary', 'etc/systemd/system/coop-world.service': b'[Unit]',
             'etc/systemd/journald.conf.d/coop-world.conf': b'[Journal]'}
    for name, data in files.items():
        (root / name).parent.mkdir(parents=True, exist_ok=True); (root / name).write_bytes(data)
    r = run(root)
    if r.returncode != 0: return 'the move runs: ' + r.stderr
    want = {'var/lib/openstrand-server/world.json': b'{"objects":[]}', 'var/lib/openstrand-server/world.json.bak': b'backup',
            'etc/openstrand-server/openstrand-server.conf': b'COOP_PORT=49100\nCOOP_KEY=42\n', 'etc/openstrand-server/owner.key': b'secret key'}
    for name, data in want.items():
        if not (root / name).is_file() or (root / name).read_bytes() != data: return 'moved to its new place: ' + name
    for gone in ('var/lib/coop-world', 'etc/coop-world', 'opt/coop-world', 'etc/systemd/system/coop-world.service', 'etc/systemd/journald.conf.d/coop-world.conf'):
        if (root / gone).exists(): return 'the earlier one is gone: ' + gone
    before = tree(root)
    if run(root).returncode != 0 or tree(root) != before: return 'a second run changes nothing'
    (root / 'var/lib/coop-world').mkdir(); (root / 'var/lib/coop-world/world.json').write_bytes(b'another world')
    before = tree(root)
    r = run(root)
    if r.returncode == 0 or tree(root) != before: return 'both places existing: refused, nothing changed'
    return None


def main():
    exe, swarm, invite_tool = (os.path.abspath(a) for a in sys.argv[1:4])
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        port = servertest.group_port()    # a free port among the launcher's group ports, TCP and UDP
        owner_key = d / 'owner.key'
        owner_pub = subprocess.run([exe, 'keygen', '--out', str(owner_key)], capture_output=True, text=True, check=True).stdout.strip()
        group = 3141592653
        conf = d / 'openstrand-server.conf'
        conf.write_text(f'COOP_PORT={port}\nCOOP_KEY={group}\nCOOP_NAME=Alpha\nCOOP_OWNER={owner_pub}\n')
        unit = subprocess.run(['sh', str(HERE / 'install.sh'), '--print-unit', '--conf', str(conf)], capture_output=True, text=True, check=True).stdout
        check(missing(unit) == [], f'the unit has every hardening line ({missing(unit)})')
        check(missing(unit.replace('ProtectSystem=strict\n', '')) == ['ProtectSystem=strict'], 'a unit without ProtectSystem=strict is caught')
        # Open to everyone: another door and the rules for it, only when the configuration says so.
        open_conf = d / 'open.conf'; open_conf.write_text(conf.read_text() + 'COOP_OPEN=yes\n')
        opened = subprocess.run(['sh', str(HERE / 'install.sh'), '--print-unit', '--conf', str(open_conf)], capture_output=True, text=True, check=True).stdout
        check('--public-prefix public' in opened and '--policy-set open_play=on' in opened and '--policy-set chat=on' in opened and '--max-connections 256' in opened and missing(opened) == [], 'an open server has its public door and rules')
        check('public-prefix' not in unit and 'open_play' not in unit, 'without COOP_OPEN=yes it has neither')
        bad = d / 'bad.conf'; bad.write_text(conf.read_text().replace('COOP_NAME=Alpha', 'COOP_NAME=Al pha --trace /x'))
        refused = subprocess.run(['sh', str(HERE / 'install.sh'), '--print-unit', '--conf', str(bad)], capture_output=True, text=True)
        check(refused.returncode != 0 and refused.stdout == '', 'a configuration that would add options is refused')
        # Any port 1024..65535 (the launcher's invite carries it), nothing below or above, nothing written oddly.
        def unit_for(text, script=HERE / 'install.sh'):
            c = d / 'port.conf'; c.write_text(conf.read_text().replace(f'COOP_PORT={port}', f'COOP_PORT={text}'))
            return subprocess.run(['sh', str(script), '--print-unit', '--conf', str(c)], capture_output=True, text=True)
        check(all(unit_for(p).returncode == 0 for p in ('1024', '49115', '65535')), 'the ports 1024, 49115 and 65535 are taken')
        check(all(unit_for(p).returncode != 0 for p in ('1023', '65536', '0', '01024', '12x4', '')), 'a port below 1024, above 65535 or oddly written is refused')
        loose = d / 'install-loose.sh'; loose.write_text((HERE / 'install.sh').read_text().replace('"$port" -ge 1024 ] && [ "$port" -le 65535 ] || die "COOP_PORT', 'true ] && [ true ] || die "COOP_PORT'))
        check(unit_for('1023', loose).returncode == 0, 'the loosened script takes 1023, so the refusal above is its range check')
        # systemd's own reading of the unit, where systemd-analyze is installed (the installed paths replaced by this test's).
        if shutil.which('systemd-analyze'):
            u = d / 'openstrand-server.service'
            u.write_text(unit.replace('/opt/openstrand-server/openstrand-server', exe).replace('EnvironmentFile=/etc/openstrand-server/openstrand-server.conf', f'EnvironmentFile={conf}'))
            v = subprocess.run(['systemd-analyze', 'verify', str(u)], capture_output=True, text=True)
            said = [l for l in (v.stdout + v.stderr).splitlines() if 'openstrand-server' in l]
            check(v.returncode == 0 and said == [], f'systemd-analyze verify takes the unit ({said})')
        else:
            print('skip systemd-analyze not installed', flush=True)
        # ExecStart as systemd runs it: continuation lines joined, ${VAR} from the configuration.
        text = re.search(r'^ExecStart=((?:.*\\\n)*.*)$', unit, re.M).group(1).replace('\\\n', ' ')
        env = dict(l.split('=', 1) for l in conf.read_text().splitlines())
        argv = re.sub(r'\$\{(\w+)\}', lambda m: env[m.group(1)], text).split()
        check(argv[0] == '/opt/openstrand-server/openstrand-server', 'the unit starts the installed binary')
        argv[0] = exe
        argv[argv.index('--bind') + 1] = '127.0.0.1'
        argv[argv.index('--data') + 1] = str(d / 'world.json')
        server = servertest.start(*argv, port=port)
        swarms = []
        try:
            prefix = f'w{group}'
            status, body = http(port, f'/{prefix}/coop/policy')
            policy = json.loads(body) if status == 200 else {}
            settings = {s['key']: s['value'] for s in policy.get('settings', [])}
            check(status == 200 and policy.get('preset') == 'public' and settings.get('identity') == 'keys' and policy.get('owner') is True,
                  'the server runs Public rules with identity keys and the owner key')
            # The invite the deploy prints, read back as the launcher reads it.
            code = subprocess.run([invite_tool, str(group), str(port), '203.0.113.7'], capture_output=True, text=True).stdout.strip()
            read = subprocess.run([invite_tool, '--read', code], capture_output=True, text=True).stdout.strip()
            check(code.startswith('DSG-') and read == f'key {group} port {port} route 3:203.0.113.7', f'the invite reads back ({code}: {read})')
            for p, ok in ((1024, True), (65535, True), (1023, False), (65536, False)):
                made = subprocess.run([invite_tool, str(group), str(p), '203.0.113.7'], capture_output=True, text=True)
                check((made.returncode == 0 and subprocess.run([invite_tool, '--read', made.stdout.strip()], capture_output=True, text=True).stdout.strip() == f'key {group} port {p} route 3:203.0.113.7') if ok else made.returncode == 2 and made.stdout == '',
                      f'an invite for port {p} is {"made and read back" if ok else "refused"}')
            check(subprocess.run([invite_tool, str(group), str(port), '10.11.12.13'], capture_output=True).returncode == 2,
                  'an invite with a home (private) address is refused')
            # A sign-in by name (or a Steam ticket) is refused; a launcher's ticket signs in.
            check(http(port, f'/{prefix}/k/ann/auth/ds?provider=steam&display_name=&code=00')[0] == 403, 'a sign-in by name is refused')
            steam = http(port, f'/{prefix}/auth/ds?provider=steam&display_name=&code=7656119800000000')[0]
            check(steam in (400, 403), f'a Steam sign-in is refused ({steam})')
            check(http(port, f'/w1/coop/policy')[0] == 404, 'a wrong prefix finds nothing')
            players = {}
            for who in ('ann', 'bea'):
                key = d / f'{who}.key'
                pub = subprocess.run([exe, 'keygen', '--out', str(key)], capture_output=True, text=True, check=True).stdout.strip()
                call = lambda *a, key=key: subprocess.run([exe, 'call', '--key', str(key), '--port', str(port), '--prefix', prefix, *a],
                                                          capture_output=True, text=True)
                account = 'ed25519-' + pub
                ticket = call('POST', 'ticket', json.dumps({'player': account}))
                relay = call('POST', 'relay-token', json.dumps({'player': account}))
                check(ticket.returncode == 0 and relay.returncode == 0, f'{who}: the launcher takes a ticket and a relay token')
                t = json.loads(ticket.stdout)['ticket']; r = json.loads(relay.stdout)
                status, body = http(port, f'/{prefix}/t/{t}/auth/ds?provider=steam&display_name=&code=7656119812345678')
                check(status == 200, f'{who}: the game signs in with the ticket')
                players[who] = dict(call=call, account=account, token=r['token'], relay_id=r['relay_id'],
                                    id=json.loads(body)['user']['id'] if status == 200 else '')
            # Two players near each other through the relay, each with his own token (broadcast, as the mod).
            def stand_in(p, seconds, token=None, out=None):
                return subprocess.Popen([swarm, '--relay', f'127.0.0.1:{port}', '--mode', 'broadcast', '--count', '1',
                                         '--first-id', str(p['relay_id']), '--key', token or p['token'], '--centre', '0', '0', '0',
                                         '--radius', '2', '--seconds', str(seconds), '--require-connected'],
                                        stdout=out or subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            a, b = stand_in(players['ann'], 6), stand_in(players['bea'], 6)
            swarms += [a, b]
            out_a, out_b = a.communicate(timeout=30)[0], b.communicate(timeout=30)[0]
            last = lambda out: (out.strip().splitlines() or [''])[-1]
            check(a.returncode == 0 and b.returncode == 0 and 'near=1' in last(out_a) and 'near=1' in last(out_b),
                  f'two players see each other through the relay ({last(out_a)} | {last(out_b)})')
            # The group's key is no relay token under identity keys.
            c = stand_in(players['ann'], 3, token=prefix); swarms.append(c)
            out_c = c.communicate(timeout=30)[0]
            check(c.returncode != 0 and 'online=0/1' in last(out_c), f'the group key alone is not answered ({last(out_c)})')
            # openstrand-admin, as on the server, with this test's paths.
            admin_env = dict(os.environ, COOP_CONF=str(conf), COOP_BIN=exe, COOP_OWNER_KEY=str(owner_key))
            admin = lambda *a: subprocess.run(['sh', str(HERE / 'openstrand-admin.sh'), *a], capture_output=True, text=True, env=admin_env)
            listed = admin('players')
            ids = sorted(p['id'] for p in json.loads(listed.stdout)['players']) if listed.returncode == 0 else []
            check(ids == sorted(p['id'] for p in players.values()), 'openstrand-admin lists the two players')
            info = admin('info').stdout.strip()
            check(info == f'COOP_INVITE_INFO port={port} key={group} name=Alpha', 'openstrand-admin info gives the invite line')
            check(admin('ban', 'zygo_x;rm').returncode == 2, 'openstrand-admin refuses an argument with shell characters')
            check(admin('policy-set', 'identity=none').returncode == 2, 'openstrand-admin keeps identity keys')
            check(admin('member', 'zygo_x').returncode == 2 and admin('kick').returncode == 2, 'openstrand-admin refuses a command missing its arguments')
            # Ban Ann while she is on the relay: she is gone from it, and her launcher gets nothing more.
            a = stand_in(players['ann'], 12); b = stand_in(players['bea'], 12); swarms += [a, b]
            time.sleep(4)
            banned = admin('ban', players['ann']['id'])
            check(banned.returncode == 0, f'openstrand-admin bans a player ({banned.stdout.strip()} {banned.stderr.strip()})')
            out_a, out_b = a.communicate(timeout=40)[0], b.communicate(timeout=40)[0]
            check('near=0' in last(out_b), f'the banned player has left the others\' view ({last(out_b)})')
            ann = players['ann']
            check(ann['call']('POST', 'ticket', json.dumps({'player': ann['account']})).returncode == 3, 'the banned player\'s launcher gets no ticket')
            check(ann['call']('POST', 'relay-token', json.dumps({'player': ann['account']})).returncode == 3, '... and no relay token')
            check(admin('unban', players['ann']['id']).returncode == 0, 'openstrand-admin lifts the ban')
            check(ann['call']('POST', 'ticket', json.dumps({'player': ann['account']})).returncode == 0, 'then her launcher gets a ticket again')
            kicked = admin('kick', players['bea']['id'])
            check(kicked.returncode == 0 and json.loads(kicked.stdout).get('ended', 0) >= 1, f'openstrand-admin kicks a player ({kicked.stdout.strip()})')
            c = stand_in(players['bea'], 3); swarms.append(c)
            out_c = c.communicate(timeout=30)[0]
            check(c.returncode != 0, f'the kicked player\'s relay token no longer works ({last(out_c)})')
            check(admin('reports').returncode == 0 and json.loads(admin('reports').stdout).get('reports') == [] and json.loads(admin('done', 'r1').stdout).get('done') is False, 'openstrand-admin reads what players reported')
            check(admin('policy').returncode == 0 and admin('review').returncode == 0, 'openstrand-admin reads the rules and the review list')
        finally:
            for s in swarms:
                if s.poll() is None: s.kill()
            server.terminate(); log = server.communicate(timeout=30)[0]   # as systemd stops it: the last changes are saved
        world = (d / 'world.json').read_text()
        check('7656119' not in world and '7656119' not in log, 'no Steam id in the world file or the log')
        check('relay: player' in log, 'the server log records relay joins (on the server only)')
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        failed = migration(HERE / 'install.sh', d)
        check(failed is None, f'a server installed under the earlier name is taken over ({failed})')
        source = (HERE / 'install.sh').read_text()
        for what, before, after in (('loses the world', 'then mv "$OLD_STATE" "$STATE"; fi', 'then mkdir -p "$STATE"; rm -rf "$OLD_STATE"; fi'),
                                    ('moves into an existing place', '[ -d "$OLD_STATE" ] && [ -e "$STATE" ]', 'false')):
            if source.count(before) != 1:
                check(False, f'install.sh mutant drift: {what}'); continue
            mutant = d / 'install-mutant.sh'; mutant.write_text(source.replace(before, after))
            check(migration(mutant, d) is not None, f'a move that {what} is caught (mutant)')
    if failures: print(f'{len(failures)} deployment checks failed'); sys.exit(1)
    print('deployment smoke: ok')


main()
