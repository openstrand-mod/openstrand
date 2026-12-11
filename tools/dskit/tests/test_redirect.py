import copy
import json
import types
import os
from pathlib import Path
import shutil
import subprocess
import sys
import unittest
from unittest import mock
import testenv  # noqa: F401  (first: the settings the tests run under)
from test_gates import Fixture, HERE, pe_bytes
import common
import prepare_instances as prepare
import redirect_support as support
import dsconfig
import launch_instance
import stop_instance
import run_probe
import run_net_probe
import seed_saves
import snapshot_saves
sys.path.insert(0, str(HERE.parents[1]/'redirect'))   # the repository's proxy folder
import pe_loader


class FakeBridge:
    """Runs an actual harmless Python console executable, never a Windows/game PE."""
    def __init__(self, fail=False): self.events=[]; self.fail=fail
    def start(self, config):
        self.events.append('suspended')
        child = subprocess.Popen([sys.executable, '-c',
            'import sys,json; x=sys.stdin.readline().strip(); print(json.dumps({"resumed":x=="resume"}))'],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        return child, {'pid': child.pid, 'created': 123, 'image': 'fake.exe'}
    def resume(self, child):
        if self.fail: raise ValueError('fake resume failed')
        self.events.append('resumed'); out,_=child.communicate('resume\n', timeout=5)
        assert json.loads(out)['resumed']
    def abort(self, child):
        self.events.append('aborted')
        if child.poll() is None: child.communicate('abort\n', timeout=5)
    def stop(self, config): self.events.append(('stopped',json.loads(Path(config).read_text())['pid']))


class RedirectTests(Fixture):
    def setUp(self):
        super().setUp()
        (self.install/support.PROXY).write_bytes(pe_bytes())
        self.profile['files'][support.PROXY] = {'size':1024,'sha256':common.digest(self.install/support.PROXY),'pe':{}}
        inv=common.inventory(self.install)
        self.profile['install_file_count']=len(inv['files'])
        self.profile['install_size']=sum(f['size'] for f in inv['files'])
        self.profile['manifest']['SizeOnDisk']=str(self.profile['install_size'])
        self.app['SizeOnDisk']=str(self.profile['install_size']);self.save_manifest()
        self.state=self.make_plan(); prepare.create(self.profile,self.state)
        self.proxy=self.root/'proxy.dll';self.proxy.write_bytes(b'fake proxy')
        self.exports=mock.patch.object(pe_loader,'inspect',return_value={'exports':[{'name':'Test','ordinal':1}]})
        self.exports.start();self.addCleanup(self.exports.stop)
        self.win=mock.patch('redirect_support.win',side_effect=lambda p:'c:\\fixture\\'+Path(p).name)
        self.win.start();self.addCleanup(self.win.stop)
        self.launch_win=mock.patch('launch_instance.win',side_effect=lambda p:'c:\\fixture\\'+Path(p).name)
        self.launch_win.start();self.addCleanup(self.launch_win.stop)
        self.baseline=self.root/'baseline.json';self.baseline.write_text(json.dumps(snapshot_saves.snapshot(self.profile)))

    def deploy(self, peers=()):
        return support.deploy(self.profile,self.slot,self.proxy,peers)

    def proof(self):
        (self.slot/'.ds-probe.json').write_text(json.dumps({'ok':True,'query_redirect':True,'report':{'decoy_read_error':3},'instance':str(self.slot.resolve()),'proxy_sha256':common.digest(self.proxy)}))
        self.net_proof()

    def net_proof(self, mode='enforce', peers=()):
        (self.slot/'.ds-net-probe.json').write_text(json.dumps({'ok':True,'instance':str(self.slot.resolve()),'proxy_sha256':common.digest(self.proxy),
                                                                 'network_policy':mode,'peers':list(peers)}))

    # ---- outbound network policy (redirect/network_policy.h) ---------------------------------------------

    def test_network_policy_defaults_to_enforce_is_private_validated_and_reaches_the_environment(self):
        config=self.slot/'.ds-network-policy.json'
        self.assertEqual(support.network_policy(self.profile,self.slot),{'mode':'enforce','peers':[]})
        env=support.redirect_env(self.profile,self.slot)
        self.assertEqual((env['COOP_NETWORK_POLICY'],env['COOP_NETWORK_PEERS']),('enforce',''))
        config.write_text(json.dumps({'network_policy':'log-only'}))
        self.assertEqual(support.redirect_env(self.profile,self.slot)['COOP_NETWORK_POLICY'],'log-only')
        config.write_text(json.dumps({'network_policy':'enforce','peers':['192.168.1.20','100.64.0.7']}))
        self.assertEqual(support.redirect_env(self.profile,self.slot)['COOP_NETWORK_PEERS'],'192.168.1.20|100.64.0.7')
        for value in ({'network_policy':'off'},{'network_policy':'Enforce'},{},{'peers':[]},{'network_policy':'enforce','extra':1},[],
                      {'network_policy':'enforce','peers':'10.0.0.2'},{'network_policy':'enforce','peers':['example.com']},
                      {'network_policy':'enforce','peers':['127.0.0.2']},{'network_policy':'enforce','peers':['0.0.0.0']},
                      {'network_policy':'enforce','peers':['255.255.255.255']},{'network_policy':'enforce','peers':['224.0.0.1']},
                      {'network_policy':'enforce','peers':['10.0.0.01']},{'network_policy':'enforce','peers':['10.0.0.256']},
                      {'network_policy':'enforce','peers':['10.0.0.2','10.0.0.2']},
                      {'network_policy':'enforce','peers':['10.0.0.%d'%i for i in range(1,18)]},{'network_policy':'enforce','peers':[3]}):
            config.write_text(json.dumps(value))
            with self.assertRaises(ValueError,msg=repr(value)):support.network_policy(self.profile,self.slot)
        config.unlink();os.link(self.slot/'ds.exe',config)
        with self.assertRaises(ValueError):support.network_policy(self.profile,self.slot)
        config.unlink();config.symlink_to(self.slot/'ds.exe')
        with self.assertRaises(ValueError):support.network_policy(self.profile,self.slot)
        config.unlink()

    def test_launch_requires_a_network_probe_of_this_proxy_slot_and_policy(self):
        self.deploy();self.proof()
        net=self.slot/'.ds-net-probe.json';good=json.loads(net.read_text())
        cases={'missing':None,'failed':{'ok':False},'other proxy':{'proxy_sha256':'0'*64},'other slot':{'instance':'/elsewhere'},
               'log-only proof':{'network_policy':'log-only'},'peer proof':{'peers':['10.0.0.2']}}
        for name,change in cases.items():
            if change is None: net.unlink()
            else: net.write_text(json.dumps({**good,**change}))
            bridge=FakeBridge()
            with self.assertRaisesRegex(ValueError,'network probe',msg=name):
                launch_instance.launch(self.profile,self.slot,[],self.baseline,self.root/('run-%s.json'%name.replace(' ','')),bridge)
            self.assertEqual(bridge.events,[],msg=name)
        # A slot switched to log-only needs a log-only proof; the run record names the policy.
        (self.slot/'.ds-network-policy.json').write_text(json.dumps({'network_policy':'log-only'}))
        net.write_text(json.dumps(good));bridge=FakeBridge()
        with self.assertRaisesRegex(ValueError,'network probe policy differs'):
            launch_instance.launch(self.profile,self.slot,[],self.baseline,self.root/'run-mode.json',bridge)
        self.net_proof('log-only')
        result=launch_instance.launch(self.profile,self.slot,[],self.baseline,self.root/'run-ok.json',FakeBridge())
        self.assertEqual(result['network_policy'],'log-only')

    def net_report(self, mode='enforce'):
        source=run_net_probe.ENFORCE_EXPECTED if mode=='enforce' else run_net_probe.LOG_ONLY_EXPECTED
        return {**source,'mode':mode,'ok':True}

    def net_audit(self, mode='enforce'):
        rows=[['NETWORK',mode,'peers=0']]
        for kind,text in (run_net_probe.ENFORCE_AUDIT if mode=='enforce' else run_net_probe.LOG_ONLY_AUDIT):
            rows.append([kind,text+('5555' if text.endswith(':') else ''),'deny caller=net_probe.exe','id=%d'%len(rows)])
        return rows

    def test_network_report_and_audit_contracts_reject_each_mutant(self):
        for mode in ('enforce','log-only'):
            self.assertTrue(run_net_probe.assert_net_report(self.net_report(mode),mode))
            self.assertTrue(run_net_probe.assert_net_audit(self.net_audit(mode),mode))
        # The unhooked mutant: the external datagram goes out, WinHTTP hands out a connection, lookups reach DNS.
        unhooked={**self.net_report(),'external_sendto_error':0,'winhttp_connect_error':0,'external_lookup_error':0,'ok':False}
        reports={'unhooked':unhooked,'no sendto hook':{**self.net_report(),'external_sendto_error':10051},
                 'no winhttp hook':{**self.net_report(),'winhttp_connect_error':0},'no connectex wrap':{**self.net_report(),'connectex_error':10060},
                 'no dynamic hook':{**self.net_report(),'dynamic_sendto_error':0},'loopback broken':{**self.net_report(),'loopback_connect_error':10013},
                 'wrong mode':{**self.net_report(),'mode':'log-only'},'log-only refuses':{**self.net_report('log-only'),'external_sendto_error':10013}}
        for name,report in reports.items():
            mode='log-only' if name=='log-only refuses' else 'enforce'
            with self.assertRaises(ValueError,msg=name):run_net_probe.assert_net_report(report,mode)
        audit=self.net_audit()
        mutants={'no NETWORK record':audit[1:],'two NETWORK records':[audit[0]]+audit,'mode record wrong':[['NETWORK','log-only','peers=0']]+audit[1:],
                 'deny not recorded':[r for r in audit if r[1:2]!=['sendto 192.0.2.1:9']],
                 'log-only record under enforce':audit+[['NET_LOG','sendto 192.0.2.1:9','deny','id=99']]}
        for name,rows in mutants.items():
            with self.assertRaises(ValueError,msg=name):run_net_probe.assert_net_audit(rows,'enforce')
        with self.assertRaises(ValueError):run_net_probe.assert_net_audit(self.net_audit('log-only')+[['NET_DENY','x','deny','id=9']],'log-only')

    def test_network_probe_runner_reads_the_audit_log_and_checks_saves(self):
        class ConsoleBridge:
            def __init__(self, code): self.code=code
            def command(self, mode, config): return [sys.executable, '-c', self.code]
        self.deploy()
        data=self.slot/'redirect-data';data.mkdir(exist_ok=True)
        log_text='\r\n'.join('\t'.join(r) for r in self.net_audit())+'\r\n'
        def bridge(report, write_log=True, extra=''):
            code=('import json,pathlib;'+('pathlib.Path(%r).write_bytes(%r.encode("utf-16-le"));'%(str(data/'redirect-4242.log'),log_text) if write_log else '')
                  +extra+'print(json.dumps(%r))'%report)
            return ConsoleBridge(code)
        exe=self.root/'net_probe.exe';exe.write_bytes(b'fake probe')
        out=self.root/'net-proof.json'
        proof=run_net_probe.net_probe(self.profile,self.slot,exe,self.baseline,out,bridge=bridge(self.net_report()))
        self.assertEqual((proof['network_policy'],proof['audit_log']),('enforce','redirect-4242.log'))
        with self.assertRaisesRegex(ValueError,'proof output exists'):
            run_net_probe.net_probe(self.profile,self.slot,exe,self.baseline,out,bridge=bridge(self.net_report()))
        (data/'redirect-4242.log').unlink()
        with self.assertRaisesRegex(ValueError,'exactly one new audit log'):
            run_net_probe.net_probe(self.profile,self.slot,exe,self.baseline,self.root/'p2.json',bridge=bridge(self.net_report(),write_log=False))
        with self.assertRaisesRegex(ValueError,'network contract'):
            run_net_probe.net_probe(self.profile,self.slot,exe,self.baseline,self.root/'p3.json',bridge=bridge({**self.net_report(),'winhttp_connect_error':0}))
        # A probe that touches the real save tree fails even when its report is perfect.
        real=self.roots['kojima_dc']/'leak.txt'
        with self.assertRaisesRegex(ValueError,'REAL saves changed'):
            run_net_probe.net_probe(self.profile,self.slot,exe,self.baseline,self.root/'p4.json',
                                    bridge=bridge(self.net_report(),extra='pathlib.Path(%r).write_text("x");'%str(real)))

    def test_upgrade_replaces_only_private_proxy_and_invalidates_old_proof(self):
        self.deploy();self.proof()
        before=(self.install/support.PROXY).read_bytes()
        original=(self.slot/support.ORIGINAL).read_bytes()
        replacement=self.root/'replacement.dll';replacement.write_bytes(b'new proxy')
        plan=support.upgrade_proxy(self.profile,self.slot,replacement)
        self.assertNotEqual(plan['old_sha256'],plan['new_sha256'])
        self.assertEqual((self.slot/support.PROXY).read_bytes(),b'fake proxy')
        result=support.upgrade_proxy(self.profile,self.slot,replacement,apply=True)
        self.assertTrue(result['probe_invalidated'])
        self.assertEqual((self.slot/support.PROXY).read_bytes(),b'new proxy')
        self.assertEqual((self.install/support.PROXY).read_bytes(),before)
        self.assertEqual((self.slot/support.ORIGINAL).read_bytes(),original)
        with self.assertRaisesRegex(ValueError,'matching successful probe'):
            launch_instance.launch(self.profile,self.slot,[],self.baseline,self.root/'run.json',FakeBridge())
        with self.assertRaisesRegex(ValueError,'unchanged'):
            support.upgrade_proxy(self.profile,self.slot,replacement,apply=True)
        retry=support.upgrade_proxy(self.profile,self.slot,replacement,apply=True,allow_current=True)
        self.assertFalse(retry['probe_invalidated'])
        with self.assertRaisesRegex(ValueError,'matching successful probe'):
            launch_instance.validate_probe_evidence(self.profile,self.slot,retry['deployment'])

    def test_upgrade_refuses_changed_exports_and_shared_metadata(self):
        self.deploy();replacement=self.root/'replacement.dll';replacement.write_bytes(b'new proxy')
        with mock.patch.object(pe_loader,'inspect',side_effect=[{'exports':[]},{'exports':[1]}]):
            with self.assertRaisesRegex(ValueError,'exports'):
                support.upgrade_proxy(self.profile,self.slot,replacement,apply=True)
        os.link(self.slot/support.DEPLOY,self.root/'shared-record')
        with self.assertRaisesRegex(ValueError,'private|aliased'):
            support.upgrade_proxy(self.profile,self.slot,replacement,apply=True)
        self.assertEqual((self.slot/support.PROXY).read_bytes(),b'fake proxy')

    def test_module_config_defaults_modes_and_bad_evidence(self):
        config=self.slot/'.ds-module-policy.json'
        self.assertEqual(support.module_mode(self.profile,self.slot),'strict')
        for mode in ('strict','allowlist','log-only'):
            config.write_text(json.dumps({'module_policy':mode}))
            self.assertEqual(support.module_mode(self.profile,self.slot),mode)
            environment=support.redirect_env(self.profile,self.slot)
            self.assertEqual(environment['COOP_MODULE_POLICY'],mode)
            self.assertIn('COOP_MODULE_INSTANCE',environment)
        for value in ({'module_policy':'everything'}, {'module_policy':'strict','extra':1}, []):
            config.write_text(json.dumps(value))
            with self.assertRaises(ValueError):support.module_mode(self.profile,self.slot)
        config.unlink();os.link(self.slot/'ds.exe',config)
        with self.assertRaises(ValueError):support.module_mode(self.profile,self.slot)
        config.unlink();config.symlink_to(self.slot/'ds.exe')
        with self.assertRaises(ValueError):support.module_mode(self.profile,self.slot)

    def test_object_isolation_config_is_private_validated_and_reaches_the_environment(self):
        config=self.slot/'.ds-isolate-objects.json'
        self.assertEqual(support.isolate_objects(self.profile,self.slot),[])
        self.assertEqual(support.redirect_env(self.profile,self.slot)['COOP_ISOLATE_OBJECTS'],'')
        config.write_text(json.dumps({'objects':['GameGuard','Local\u0041'[:0]+'Other']}))
        self.assertEqual(support.redirect_env(self.profile,self.slot)['COOP_ISOLATE_OBJECTS'],'GameGuard|Other')
        for value in ({'objects':['a|b']},{'objects':['a\\b']},{'objects':['']},{'objects':['x'*201]},{'objects':['bad\x01']},
                      {'objects':'GameGuard'},{'objects':['a'],'extra':1},[]):
            config.write_text(json.dumps(value))
            with self.assertRaises(ValueError,msg=repr(value)):support.isolate_objects(self.profile,self.slot)
        config.unlink();os.link(self.slot/'ds.exe',config)
        with self.assertRaises(ValueError):support.isolate_objects(self.profile,self.slot)
        config.unlink()

    def test_a_stop_helper_that_keeps_failing_is_a_clean_refusal(self):
        failing=types.SimpleNamespace(returncode=1,stdout='',stderr='process 12 not found\n')
        bridge=support.Bridge();bridge.retry_delays=(0,)
        with mock.patch.object(support.subprocess,'run',return_value=failing):
            with self.assertRaisesRegex(ValueError,'stop refused: process 12 not found'):bridge.stop(self.root/'run.json')

    def test_launch_requires_matching_policy_and_module_matrix(self):
        self.deploy();self.proof()
        (self.slot/'.ds-module-policy.json').write_text('{"module_policy":"allowlist"}')
        bridge=FakeBridge()
        with self.assertRaisesRegex(ValueError,'policy differs'):
            launch_instance.launch(self.profile,self.slot,[],self.baseline,self.root/'run.json',bridge)
        proof=self.slot/'.ds-probe.json';data=json.loads(proof.read_text());data['module_policy']='allowlist'
        proof.write_text(json.dumps(data))
        with self.assertRaisesRegex(ValueError,'six-case'):
            launch_instance.launch(self.profile,self.slot,[],self.baseline,self.root/'run.json',bridge)
        self.assertEqual(bridge.events,[])
        data['module_matrix']=True;proof.write_text(json.dumps(data))
        result=launch_instance.launch(self.profile,self.slot,[],self.baseline,self.root/'run.json',bridge)
        self.assertEqual(bridge.events,['suspended','resumed'])

    def test_module_matrix_rejects_surviving_mutants(self):
        reports=[{'policy':mode,'kind':kind,'returncode':125 if mode=='strict' else 0,
                  'report':{'module_loaded':True,'iat_patched':True,'iat_checked':2,'worker_thread':2,'main_thread':1}}
                 for mode in ('strict','allowlist','log-only') for kind in ('system','instance')]
        self.assertTrue(run_probe.assert_module_reports(reports))
        for change in ('allow-everything','no-patch','zero-imports','main-thread','missing','duplicate','load-failure'):
            bad=copy.deepcopy(reports)
            if change=='allow-everything':bad[0]['returncode']=0
            if change=='no-patch':bad[2]['report']['iat_patched']=False
            if change=='zero-imports':bad[2]['report']['iat_checked']=0
            if change=='main-thread':bad[2]['report']['worker_thread']=1
            if change=='missing':bad.pop()
            if change=='duplicate':bad[1]=bad[0]
            if change=='load-failure':bad[2].update(returncode=12,report=None)
            with self.assertRaises(ValueError,msg=change):run_probe.assert_module_reports(bad)

    def test_plan_unlinks_before_exclusive_creation_mutants(self):
        d=support.deployment_plan(self.state,common.digest(self.proxy))
        self.assertEqual(d['operations'][0],{'action':'unlink-instance-entry','path':support.PROXY})
        self.assertEqual(d['source_link_delta'],-1)
        bad=copy.deepcopy(self.state)
        next(f for f in bad['files'] if f['path']==support.PROXY)['action']='copy'
        with self.assertRaises(ValueError):support.deployment_plan(bad,'hash')
        bad=copy.deepcopy(self.state);bad['files'].append({'path':support.ORIGINAL.upper()})
        with self.assertRaises(ValueError):support.deployment_plan(bad,'hash')
        with self.assertRaises(ValueError):prepare.assert_private_writes(self.state,[support.PROXY])

    def test_deploy_preserves_source_and_peer_verification(self):
        peer=self.root/'slots/s2';other=prepare.plan(self.profile,peer,0);prepare.create(self.profile,other)
        before=(self.install/support.PROXY).read_bytes()
        self.deploy([peer])
        prepare.verify_sources(support.load_state(self.slot),self.profile,[support.load_state(peer)])
        prepare.verify_sources(support.load_state(peer),self.profile,[support.load_state(self.slot)])
        support.deploy(self.profile,peer,self.proxy,[self.slot])
        prepare.verify_sources(support.load_state(self.slot),self.profile,[support.load_state(peer)])
        self.assertEqual((self.install/support.PROXY).read_bytes(),before)
        self.assertFalse(os.path.samefile(self.slot/support.PROXY,self.install/support.PROXY))
        self.assertFalse(os.path.samefile(self.slot/support.ORIGINAL,peer/support.ORIGINAL))

    def test_deploy_bad_exports_never_unlinks(self):
        with mock.patch.object(pe_loader,'inspect',side_effect=[{'exports':[]},{'exports':[{'name':'x','ordinal':1}]}]):
            with self.assertRaises(ValueError):self.deploy()
        self.assertTrue(os.path.samefile(self.slot/support.PROXY,self.install/support.PROXY))

    def test_relinked_proxy_and_modified_original_mutants(self):
        self.deploy()
        p=self.slot/support.PROXY;p.unlink();os.link(self.install/support.PROXY,p)
        with self.assertRaises(ValueError):prepare.verify_sources(support.load_state(self.slot),self.profile)
        p.unlink();p.write_bytes(b'fake proxy')
        (self.slot/support.ORIGINAL).write_bytes(b'broken')
        with self.assertRaises(ValueError):prepare.verify_sources(support.load_state(self.slot),self.profile)

    # ---- avrt variant: release proxy name, the game's own d3dcompiler_47.dll stays -----------------------

    def avrt_proxy(self):
        path=self.root/'avrt-proxy.dll';path.write_bytes(b'fake avrt proxy');return path

    def layout(self, slot=None):
        """Every file in the slot with its content hash, link count and whether it is the source's own file."""
        slot=Path(slot or self.slot);out={}
        for p in sorted(slot.rglob('*')):
            if p.is_file():
                src=self.install/p.relative_to(slot)
                out[p.relative_to(slot).as_posix()]=(common.digest(p),p.stat().st_nlink,src.exists() and os.path.samefile(p,src))
        return out

    def source_links(self): return (self.install/support.PROXY).stat().st_nlink

    def test_switch_to_avrt_then_verify_then_back_is_byte_identical(self):
        peer=self.root/'slots/s2';prepare.create(self.profile,prepare.plan(self.profile,peer,0))
        self.deploy([peer]);support.deploy(self.profile,peer,self.proxy,[self.slot])
        before=self.layout();record=(self.slot/support.DEPLOY).read_bytes();links=self.source_links()
        plan=support.switch_variant(self.profile,self.slot,self.avrt_proxy(),'avrt',[peer])   # dry run changes nothing
        self.assertEqual((plan['from'],plan['to']),('d3dcompiler_47','avrt'));self.assertEqual(self.layout(),before)
        result=support.switch_variant(self.profile,self.slot,self.avrt_proxy(),'avrt',[peer],apply=True)
        self.assertTrue(result['probe_invalidated'])
        # layout: the game's own DLL (linked to the source again), private avrt.dll, no renamed original
        now=self.layout()
        self.assertTrue(now[support.PROXY][2]);self.assertEqual(now[support.PROXY][0],common.digest(self.install/support.PROXY))
        self.assertEqual((self.slot/'avrt.dll').read_bytes(),b'fake avrt proxy');self.assertEqual(now['avrt.dll'][1:],(1,False))
        self.assertNotIn(support.ORIGINAL,now);self.assertEqual(self.source_links(),links+1)
        d=json.loads((self.slot/support.DEPLOY).read_text())
        self.assertEqual((d['variant'],d['proxy_sha256'],d['original_sha256']),
                         ('avrt',common.digest(self.avrt_proxy()),common.digest(self.install/support.PROXY)))
        self.assertEqual(d['previous_proxy_sha256'],common.digest(self.proxy))
        # verification from both sides, and the peer (still d3dcompiler_47) verifies against the avrt slot
        prepare.verify_sources(support.load_state(self.slot),self.profile,[support.load_state(peer)])
        prepare.verify_sources(support.load_state(peer),self.profile,[support.load_state(self.slot)])
        self.assertEqual(support.proxy_file(self.slot),self.slot/'avrt.dll')
        # back: exactly today's layout, the old record and the source link count
        support.switch_variant(self.profile,self.slot,self.proxy,'d3dcompiler_47',[peer],apply=True)
        self.assertEqual(self.layout(),before);self.assertEqual((self.slot/support.DEPLOY).read_bytes(),record)
        self.assertEqual(self.source_links(),links)
        prepare.verify_sources(support.load_state(self.slot),self.profile,[support.load_state(peer)])
        self.assertEqual(support.proxy_file(self.slot),self.slot/support.PROXY)

    def test_mutant_switch_back_leaving_avrt_dll_is_caught(self):
        self.deploy();before=self.layout()
        support.switch_variant(self.profile,self.slot,self.avrt_proxy(),'avrt',apply=True)
        real_unlink=Path.unlink
        def keep_avrt(path,*a,**k):
            if path.name=='avrt.dll': return
            return real_unlink(path,*a,**k)
        with mock.patch.object(Path,'unlink',keep_avrt):
            with self.assertRaisesRegex(ValueError,'both proxies present'):
                support.switch_variant(self.profile,self.slot,self.proxy,'d3dcompiler_47',apply=True)
        # and the layout comparison the other test relies on sees it, so that test cannot pass with this mutant
        self.assertNotEqual(self.layout(),before);self.assertIn('avrt.dll',self.layout())

    def test_switch_refusals(self):
        with self.assertRaisesRegex(ValueError,'requires a deployed'):
            support.switch_variant(self.profile,self.slot,self.avrt_proxy(),'avrt')
        self.deploy();before=self.layout()
        for bad in ('AVRT','d3dcompiler','','avrt.dll'):
            with self.assertRaisesRegex(ValueError,'unknown proxy variant',msg=bad):
                support.switch_variant(self.profile,self.slot,self.avrt_proxy(),bad,apply=True)
        with self.assertRaisesRegex(ValueError,'already variant'):
            support.switch_variant(self.profile,self.slot,self.proxy,'d3dcompiler_47',apply=True)
        with self.assertRaisesRegex(ValueError,'unknown proxy variant'):
            support.deploy(self.profile,self.slot,self.proxy,variant='bogus')
        with self.assertRaisesRegex(ValueError,'unknown proxy variant'):
            support.deployment_plan(self.state,'hash','bogus')
        # both proxies present (a stray avrt.dll next to the d3dcompiler_47 proxy) blocks the switch and verification
        (self.slot/'avrt.dll').write_bytes(b'stray')
        with self.assertRaisesRegex(ValueError,'both proxies present'):
            support.switch_variant(self.profile,self.slot,self.avrt_proxy(),'avrt',apply=True)
        with self.assertRaisesRegex(ValueError,'both proxies present'):
            prepare.verify_sources(support.load_state(self.slot),self.profile)
        (self.slot/'avrt.dll').unlink();self.assertEqual(self.layout(),before)
        # hash mismatch of the current deployment: nothing is changed
        (self.slot/support.PROXY).write_bytes(b'tampered')
        with self.assertRaisesRegex(ValueError,'changed'):
            support.switch_variant(self.profile,self.slot,self.avrt_proxy(),'avrt',apply=True)
        (self.slot/support.PROXY).write_bytes(b'fake proxy')
        # unfinished earlier switch
        (self.slot/'.ds-proxy-switch.tmp').write_bytes(b'x')
        with self.assertRaisesRegex(ValueError,'unfinished switch'):
            support.switch_variant(self.profile,self.slot,self.avrt_proxy(),'avrt',apply=True)
        (self.slot/'.ds-proxy-switch.tmp').unlink();self.assertEqual(self.layout(),before)

    def test_switch_refuses_a_stale_source_a_shared_record_and_a_different_proxy_on_the_way_back(self):
        self.deploy()
        os.link(self.slot/support.DEPLOY,self.root/'shared-record')
        with self.assertRaisesRegex(ValueError,'private|aliased'):
            support.switch_variant(self.profile,self.slot,self.avrt_proxy(),'avrt',apply=True)
        os.unlink(self.root/'shared-record')
        support.switch_variant(self.profile,self.slot,self.avrt_proxy(),'avrt',apply=True)
        other=self.root/'other.dll';other.write_bytes(b'some other build')
        with self.assertRaisesRegex(ValueError,'differs from the one'):
            support.switch_variant(self.profile,self.slot,other,'d3dcompiler_47',apply=True)
        self.assertTrue((self.slot/'avrt.dll').exists())

    def test_avrt_verification_accepts_exactly_that_layout(self):
        peer=self.root/'slots/s2';prepare.create(self.profile,prepare.plan(self.profile,peer,0))
        self.deploy([peer]);support.switch_variant(self.profile,self.slot,self.avrt_proxy(),'avrt',[peer],apply=True)
        def verify(): return prepare.verify_sources(support.load_state(self.slot),self.profile,[support.load_state(peer)])
        self.assertTrue(verify()['ok'])
        game=self.slot/support.PROXY;linked=game.read_bytes()
        # the game DLL as a private identical copy (not the linked source file)
        game.unlink();game.write_bytes(linked)
        with self.assertRaises(ValueError):verify()
        game.unlink();os.link(self.install/support.PROXY,game);self.assertTrue(verify()['ok'])
        # the d3dcompiler proxy in the game DLL slot
        game.unlink();game.write_bytes(b'fake proxy')
        with self.assertRaises(ValueError):verify()
        game.unlink();os.link(self.install/support.PROXY,game)
        # a leftover renamed original, a changed / shared / missing avrt.dll, a bad appid
        (self.slot/support.ORIGINAL).write_bytes(linked)
        with self.assertRaisesRegex(ValueError,'stale renamed original'):verify()
        (self.slot/support.ORIGINAL).unlink()
        avrt=self.slot/'avrt.dll'
        os.link(avrt,self.root/'avrt-alias')
        with self.assertRaises(ValueError):verify()
        os.unlink(self.root/'avrt-alias')
        avrt.write_bytes(b'changed')
        with self.assertRaises(ValueError):verify()
        avrt.write_bytes(b'fake avrt proxy');self.assertTrue(verify()['ok'])
        avrt.unlink()
        with self.assertRaises(ValueError):verify()
        avrt.write_bytes(b'fake avrt proxy')
        (self.slot/'steam_appid.txt').write_bytes(b'1\n')
        with self.assertRaises(ValueError):verify()
        (self.slot/'steam_appid.txt').write_bytes(b'1850570\n')
        # an unknown variant in the record is refused
        record=json.loads((self.slot/support.DEPLOY).read_text())
        (self.slot/support.DEPLOY).write_text(json.dumps({**record,'variant':'bogus'}))
        with self.assertRaisesRegex(ValueError,'unknown proxy variant'):verify()

    def test_fresh_avrt_deploy_keeps_the_game_dll_linked(self):
        links=self.source_links()
        result=support.deploy(self.profile,self.slot,self.avrt_proxy(),variant='avrt')
        self.assertEqual(result['deployment']['variant'],'avrt')
        self.assertTrue(os.path.samefile(self.slot/support.PROXY,self.install/support.PROXY))
        self.assertEqual(self.source_links(),links);self.assertFalse((self.slot/support.ORIGINAL).exists())
        with self.assertRaisesRegex(ValueError,'already deployed'):
            support.deploy(self.profile,self.slot,self.avrt_proxy(),variant='avrt')
        bad=copy.deepcopy(self.state);bad['files'].append({'path':'AVRT.dll'})
        with self.assertRaises(ValueError):support.deployment_plan(bad,'hash','avrt')

    def test_launch_and_probes_follow_the_avrt_proxy(self):
        self.deploy();support.switch_variant(self.profile,self.slot,self.avrt_proxy(),'avrt',apply=True)
        avrt_hash=common.digest(self.slot/'avrt.dll')
        # probes default to the deployed proxy, not d3dcompiler_47.dll
        seen=[]
        fake_win=lambda p:'c:\\fixture\\'+Path(p).name
        for mod in (run_probe,run_net_probe):
            patch=mock.patch.object(mod,'win',side_effect=fake_win);patch.start();self.addCleanup(patch.stop)
        class Bridge2(FakeBridge):
            def command(self,mode,config): seen.append(json.loads(Path(config).read_text())['dll']);return [sys.executable,'-c','raise SystemExit(3)']
        for fn,exe in ((run_probe.probe,'p1.json'),(run_net_probe.net_probe,'p2.json')):
            with self.assertRaises(ValueError):fn(self.profile,self.slot,self.root/'ds.exe',self.baseline,self.root/exe,bridge=Bridge2())
        self.assertEqual(seen,['c:\\fixture\\avrt.dll']*2)
        # launch needs proofs keyed to avrt.dll: proofs of the d3dcompiler proxy are refused, avrt ones accepted
        self.proof()   # keyed to the d3dcompiler proxy hash
        with self.assertRaisesRegex(ValueError,'matching successful probe'):
            launch_instance.launch(self.profile,self.slot,[],self.baseline,self.root/'r1.json',FakeBridge())
        (self.slot/'.ds-probe.json').write_text(json.dumps({'ok':True,'query_redirect':True,'report':{'decoy_read_error':3},
                                                             'instance':str(self.slot.resolve()),'proxy_sha256':avrt_hash}))
        with self.assertRaisesRegex(ValueError,'network probe'):
            launch_instance.launch(self.profile,self.slot,[],self.baseline,self.root/'r2.json',FakeBridge())
        (self.slot/'.ds-net-probe.json').write_text(json.dumps({'ok':True,'instance':str(self.slot.resolve()),'proxy_sha256':avrt_hash,
                                                                 'network_policy':'enforce','peers':[]}))
        result=launch_instance.launch(self.profile,self.slot,[],self.baseline,self.root/'r3.json',FakeBridge())
        self.assertEqual(result['proxy_variant'],'avrt')

    def test_upgrade_works_inside_the_avrt_variant(self):
        self.deploy();support.switch_variant(self.profile,self.slot,self.avrt_proxy(),'avrt',apply=True)
        new=self.root/'avrt2.dll';new.write_bytes(b'newer avrt')
        support.upgrade_proxy(self.profile,self.slot,new,apply=True)
        self.assertEqual((self.slot/'avrt.dll').read_bytes(),b'newer avrt')
        self.assertTrue(os.path.samefile(self.slot/support.PROXY,self.install/support.PROXY))
        prepare.verify_sources(support.load_state(self.slot),self.profile)

    def test_launch_resumes_fake_executable_and_stop_is_scoped(self):
        self.deploy();self.proof();bridge=FakeBridge();out=self.root/'run.json'
        result=launch_instance.launch(self.profile,self.slot,[],self.baseline,out,bridge)
        self.assertEqual(result['session'],dsconfig.SESSION);self.assertEqual(bridge.events,['suspended','resumed'])
        self.assertEqual(out.with_suffix('.pid').read_text().strip(),str(result['pid']))
        self.assertTrue(stop_instance.stop(self.profile,out,bridge)['ok'])
        with mock.patch.object(dsconfig,'SESSION','someone-else'):
            with self.assertRaises(ValueError):stop_instance.stop(self.profile,out,bridge)

    def test_a_deferred_stop_keeps_the_identity_kill_and_leaves_the_scans_to_the_grouped_ending(self):
        self.deploy();self.proof();out=self.root/'run-deferred.json'
        launched=launch_instance.launch(self.profile,self.slot,[],self.baseline,out,FakeBridge())
        scans=[]
        with mock.patch.object(stop_instance,'verify_sources',side_effect=lambda *a,**k:scans.append('source')), \
             mock.patch.object(stop_instance,'compare_now',side_effect=lambda *a,**k:scans.append('saves') or {'ok':True,'changes':[]}):
            bridge=FakeBridge()
            stopped=stop_instance.stop(self.profile,out,bridge,verify=False,compare_saves=False)
            self.assertEqual(scans,[])                                          # no scan inside either concurrent stop
            self.assertEqual(stopped['verification'],'deferred to the grouped ending')
            self.assertEqual(stopped['saves'],'deferred to the grouped ending')
            self.assertEqual(stopped['pid'],launched['pid'])                    # still the recorded process
            self.assertEqual(bridge.events[-1][0],'stopped')                    # killed by identity, not by name
            # The standalone stop (ds.py stop's default) still makes both checks, as before.
            stop_instance.stop(self.profile,out,FakeBridge())
            self.assertEqual(scans,['source','saves'])

    def test_launch_refuses_each_missing_gate_before_start(self):
        bridge=FakeBridge();out=self.root/'run.json'
        with self.assertRaises(ValueError):launch_instance.launch(self.profile,self.slot,[],self.baseline,out,bridge)
        self.deploy();self.proof()
        for target in (self.slot/support.PROXY,self.slot/'steam_appid.txt',self.slot/'.ds-probe.json'):
            saved=target.read_bytes();target.unlink()
            with self.assertRaises((ValueError,OSError)):launch_instance.launch(self.profile,self.slot,[],self.baseline,out,bridge)
            target.write_bytes(saved)
        self.assertEqual(bridge.events,[])

    def test_real_save_baseline_problems_warn_and_do_not_refuse_a_launch_or_a_stop(self):
        self.deploy();self.proof()
        # a baseline that no longer matches the real saves: launched, with a warning in the run record
        self.savefile.write_bytes(b'the player played')
        out=self.root/'run-w.json';bridge=FakeBridge()
        result=launch_instance.launch(self.profile,self.slot,[],self.baseline,out,bridge)
        self.assertEqual(bridge.events,['suspended','resumed']);self.assertIn('save baseline mismatch',result['warnings'][0])
        stopped=stop_instance.stop(self.profile,out,bridge)
        self.assertTrue(stopped['ok']);self.assertTrue(stopped['saves_changed']);self.assertIn('real saves changed',stopped['warnings'][0])
        # no baseline file at all: launched and stopped, with warnings
        saved=self.baseline.read_bytes();self.baseline.unlink()
        out2=self.root/'run-w2.json'
        result=launch_instance.launch(self.profile,self.slot,[],self.baseline,out2,FakeBridge())
        self.assertIn('no usable real-save baseline',result['warnings'][0])
        self.assertTrue(stop_instance.stop(self.profile,out2,FakeBridge())['ok'])
        self.baseline.write_bytes(saved)
        # the launcher takes no Steam Cloud flag
        import inspect
        self.assertNotIn('cloud',' '.join(inspect.signature(launch_instance.launch).parameters))
        self.assertNotIn('steam-cloud-disabled',inspect.getsource(launch_instance.main))

    def test_failed_resume_aborts_the_suspended_fake_and_stops_it_by_identity(self):
        self.deploy();self.proof();bridge=FakeBridge(fail=True)
        with self.assertRaises(ValueError):launch_instance.launch(self.profile,self.slot,[],self.baseline,self.root/'run.json',bridge)
        self.assertEqual(bridge.events[:2],['suspended','aborted']);self.assertEqual(bridge.events[2][0],'stopped')

    def test_probe_runner_disabled_mutant_and_finally_snapshot(self):
        class ConsoleBridge:
            def __init__(self, code): self.code=code
            def command(self, mode, config): return [sys.executable, '-c', self.code]
        with mock.patch('run_probe.win', return_value='c:\\fixture'), mock.patch('run_probe.redirect_env', return_value={}):
            with self.assertRaisesRegex(ValueError, 'active hooks'):
                run_probe.probe(self.profile,self.slot,self.proxy,self.baseline,self.root/'disabled.json',self.proxy,
                                ConsoleBridge('import json; print(json.dumps(dict(ok=False, hooks_active=False)))'))
            self.assertFalse((self.root/'disabled.json').exists())
            code='from pathlib import Path; Path('+repr(str(self.savefile))+').write_bytes(b"changed"); raise SystemExit(2)'
            with self.assertRaisesRegex(ValueError, 'REAL saves changed'):
                run_probe.probe(self.profile,self.slot,self.proxy,self.baseline,self.root/'changed.json',self.proxy,ConsoleBridge(code))
            self.assertFalse((self.root/'changed.json').exists())

    def test_probe_asserts_real_marker_bytes_and_rejects_disabled_hooks(self):
        env={'COOP_REDIRECT_INSTANCE':'c:\\copies\\s1\\redirect-data'}
        local=env['COOP_REDIRECT_INSTANCE']+'\\local'
        report={'ok':True,'hooks_active':True,'known':local,'env':local,
                'marker':local+'\\KojimaProductions\\_coop_probe\\marker-123',
                'marker_error':0,'real_error':0,'denied_error':5,'traversal_error':5}
        data=self.slot/'redirect-data/local/KojimaProductions'
        for rel in ('_coop_probe/marker-123','DeathStrandingDC/_coop_probe/marker-123'):
            p=data/rel;p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(b'coop redirect probe\n')
        self.assertTrue(run_probe.assert_report(report,self.slot,env))
        for mutation in ({'hooks_active':False},{'known':'c:\\real'},{'denied_error':0}):
            with self.assertRaises(ValueError):run_probe.assert_report({**report,**mutation},self.slot,env)
        (data/'_coop_probe/marker-123').unlink()
        with self.assertRaises(OSError):run_probe.assert_report(report,self.slot,env)

    # ---- t67: reads, existence checks and enumeration follow the save roots -------------------------------

    def query_report(self):
        self.local=self.slot/'redirect-data/local/KojimaProductions'
        for rel in ('_coop_probe','DeathStrandingDC/_coop_probe'):
            (self.local/rel).mkdir(parents=True,exist_ok=True)
        _,self.decoy=run_probe.make_decoy(self.slot,self.profile)
        (self.local/'_coop_probe/marker-77').write_text('x');(self.local/'DeathStrandingDC/_coop_probe/marker-77').write_text('x')
        return {'marker':'c:\\x\\local\\KojimaProductions\\_coop_probe\\marker-77','decoy_read_error':3,'decoy_attr_found':False,
                'decoy_attr_error':3,'decoy_dir_found':False,'decoy_dir_error':2,'readback_ok':True,'readback_size':20,
                'root_names':['_coop_probe'],'root_find_error':0,'probe_names':['marker-77'],'probe_find_error':0}

    def test_query_report_requires_instance_only_answers_and_each_mutant_fails(self):
        report=self.query_report()
        self.assertTrue(run_probe.assert_query_report(report,self.slot,self.decoy))
        for name,change in {'decoy readable':{'decoy_read_error':0},'decoy attributes':{'decoy_attr_found':True},
                'decoy folder attributes':{'decoy_dir_found':True},'decoy error wrong':{'decoy_attr_error':5},
                'no readback':{'readback_ok':False},'short readback':{'readback_size':3},
                'decoy listed':{'root_names':['_coop_probe','_coop_decoy']},'probe folder not listed':{'root_names':[]},
                'foreign file listed':{'probe_names':['marker-77','decoy.dat']},'wrong marker':{'probe_names':['marker-78']},
                'find failed':{'probe_find_error':2},'old report':{'root_names':None}}.items():
            with self.assertRaises(ValueError,msg=name):run_probe.assert_query_report({**report,**change},self.slot,self.decoy)
        # a reused slot: older markers on disk are listed too, and must be; a listing that hides one, or invents one, fails
        # A leftover in the sibling folder only is not in the listing; one in the listed folder is.
        (self.local/'_coop_probe/marker-5').write_text('old')
        self.assertTrue(run_probe.assert_query_report(report,self.slot,self.decoy))
        with self.assertRaises(ValueError):run_probe.assert_query_report({**report,'probe_names':['marker-5','marker-77']},self.slot,self.decoy)
        (self.local/'DeathStrandingDC/_coop_probe/marker-12').write_text('old')
        self.assertTrue(run_probe.assert_query_report({**report,'probe_names':['marker-12','marker-77']},self.slot,self.decoy))
        for bad in (['marker-77'],['marker-12','marker-77','marker-99'],['marker-12']):
            with self.assertRaises(ValueError,msg=str(bad)):run_probe.assert_query_report({**report,'probe_names':bad},self.slot,self.decoy)
        (self.local/'DeathStrandingDC/_coop_probe/marker-12').unlink()
        missing={k:v for k,v in report.items() if k!='readback_ok'}
        with self.assertRaises(ValueError):run_probe.assert_query_report(missing,self.slot,self.decoy)
        # state, not the probe's word
        (self.local/'DeathStrandingDC/_coop_decoy').mkdir()
        with self.assertRaisesRegex(ValueError,'appeared'):run_probe.assert_query_report(report,self.slot,self.decoy)
        (self.local/'DeathStrandingDC/_coop_decoy').rmdir()
        self.decoy.write_bytes(b'changed')
        with self.assertRaisesRegex(ValueError,'decoy file changed'):run_probe.assert_query_report(report,self.slot,self.decoy)
        with self.assertRaisesRegex(ValueError,'changed/shared'):run_probe.make_decoy(self.slot,self.profile)

    def test_decoy_stays_outside_every_real_root_and_cleanup_only_removes_probe_files(self):
        report=self.query_report()
        local,decoy=run_probe.make_decoy(self.slot,self.profile)
        self.assertFalse(common.within(decoy,self.roots['kojima_dc']))
        (self.local/'_coop_probe/marker-77').write_bytes(b'x');(self.local/'DeathStrandingDC/_coop_probe/marker-77').write_bytes(b'x')
        keep=self.local/'DeathStrandingDC/1000001';keep.mkdir()
        run_probe.cleanup_probe(self.slot,report)
        self.assertFalse((self.local/'_coop_probe').exists());self.assertFalse((self.local/'DeathStrandingDC/_coop_probe').exists())
        self.assertTrue(keep.is_dir())

    def test_launch_refuses_a_probe_from_before_query_redirection(self):
        self.deploy();self.proof()
        proof=self.slot/'.ds-probe.json';good=json.loads(proof.read_text())
        for name,change in {'no flag':{'query_redirect':None},'flag false':{'query_redirect':False},'no decoy fields':{'report':{}},'no report':{'report':None}}.items():
            data={**good,**change}
            if data.get('query_redirect') is None: data.pop('query_redirect')
            proof.write_text(json.dumps(data));bridge=FakeBridge()
            with self.assertRaisesRegex(ValueError,'fresh probe',msg=name):
                launch_instance.launch(self.profile,self.slot,[],self.baseline,self.root/('run-%s.json'%name.replace(' ','')),bridge)
            self.assertEqual(bridge.events,[])
        proof.write_text(json.dumps(good));bridge=FakeBridge()
        self.assertTrue(launch_instance.launch(self.profile,self.slot,[],self.baseline,self.root/'run-ok.json',bridge)['ok'])

    # ---- seed_saves --------------------------------------------------------------------------------------

    def real_tree(self):
        real=self.roots['kojima_dc']
        for rel,data in {'1000001/profile/profile.dat':b'profile','1000001/autosave0/data':b'auto0','1000001/manualsave1/data':b'manual',
                         '1000001/autosave0/sub/x.bin':b'x'}.items():
            f=real/rel;f.parent.mkdir(parents=True,exist_ok=True);f.write_bytes(data)
        self.baseline.unlink();self.baseline.write_text(json.dumps(snapshot_saves.snapshot(self.profile)))
        return real

    def seeded_root(self): return self.slot/'redirect-data/local/KojimaProductions/DeathStrandingDC'

    def assert_real_unchanged(self):
        self.assertTrue(snapshot_saves.compare_now(self.profile,json.loads(self.baseline.read_text()))['ok'])

    def test_seed_empty_creates_only_the_skeleton_once(self):
        self.real_tree()
        result=seed_saves.seed(self.profile,self.slot,'empty')
        self.assertEqual(result['account'],'1000001')
        root=self.seeded_root()
        self.assertEqual(sorted(p.relative_to(root).as_posix() for p in root.rglob('*')),['1000001','1000001/profile'])
        self.assertTrue(all(p.is_dir() for p in root.rglob('*')))
        self.assertEqual(json.loads((self.slot/seed_saves.SEED_RECORD).read_text())['mode'],'empty')
        self.assert_real_unchanged()
        with self.assertRaisesRegex(ValueError,'already seeded'):seed_saves.seed(self.profile,self.slot,'empty')

    def test_seed_account_discovery_and_refusals(self):
        real=self.roots['kojima_dc']
        self.assertEqual(seed_saves.account_id(self.profile),'1000001')              # from profile.json
        (real/'111111').mkdir()
        self.assertEqual(seed_saves.account_id(self.profile,'222222'),'222222')       # explicit wins
        with self.assertRaisesRegex(ValueError,'disagree'):seed_saves.account_id(self.profile)
        (real/'1000001').mkdir()
        with self.assertRaisesRegex(ValueError,'several'):seed_saves.account_id(self.profile)
        with self.assertRaisesRegex(ValueError,'digits'):seed_saves.account_id(self.profile,'..')
        with self.assertRaises(ValueError):seed_saves.seed(self.profile,self.slot,'bogus')

    def test_seed_copy_is_an_exclusive_hash_verified_copy_of_a_read_only_source(self):
        real=self.real_tree()
        before=common.inventory(real)
        result=seed_saves.seed(self.profile,self.slot,'copy')
        root=self.seeded_root()
        self.assertEqual(result['files'],len(before['files']))
        for entry in before['files']:
            copy=root/entry['path'];self.assertEqual(common.digest(copy),entry['sha256'])
            self.assertEqual(copy.stat().st_nlink,1);self.assertFalse(copy.samefile(real/entry['path']))
            self.assertEqual(copy.stat().st_mtime_ns,(real/entry['path']).stat().st_mtime_ns)
        self.assertEqual(common.inventory(real),before)                               # source untouched
        self.assert_real_unchanged()                                                    # the save baseline still passes
        (root/'1000001/autosave0/data').write_bytes(b'the instance plays on')          # the instance owns its copy
        self.assertEqual((real/'1000001/autosave0/data').read_bytes(),b'auto0')
        with self.assertRaisesRegex(ValueError,'already seeded'):seed_saves.seed(self.profile,self.slot,'copy')

    def test_seed_copy_destination_rules(self):
        self.real_tree();root=self.seeded_root()
        root.mkdir(parents=True);(root/'stray').write_bytes(b'x')
        with self.assertRaisesRegex(ValueError,'destination exists'):seed_saves.seed(self.profile,self.slot,'copy')
        self.assertEqual([p.name for p in root.iterdir()],['stray'])
        (root/'stray').unlink();(root/'_COOP_PROBE').mkdir()                              # an earlier probe leaves only this
        seed_saves.seed(self.profile,self.slot,'copy')
        self.assertTrue((root/'1000001/profile/profile.dat').is_file())

    def test_seed_copy_from_an_evidence_copy_and_overlap_refusal(self):
        self.real_tree()
        evidence=self.root/'evidence'/'DeathStrandingDC';(evidence/'7777/profile').mkdir(parents=True);(evidence/'7777/profile/profile.dat').write_bytes(b'ev')
        result=seed_saves.seed(self.profile,self.slot,'copy',evidence)
        self.assertEqual(result['files'],1);self.assertEqual((self.seeded_root()/'7777/profile/profile.dat').read_bytes(),b'ev')
        other=self.root/'slots/s2';other.mkdir(parents=True)
        with self.assertRaises((ValueError,OSError)):seed_saves.seed(self.profile,other,'copy',other/'redirect-data')   # not a prepared slot
        with self.assertRaisesRegex(ValueError,'source tree missing'):
            (self.slot/seed_saves.SEED_RECORD).unlink();shutil.rmtree(self.slot/'redirect-data/local/KojimaProductions');seed_saves.seed(self.profile,self.slot,'copy',self.root/'nothing')

    def test_seed_mutants_source_changes_links_and_writes_into_the_real_root(self):
        real=self.real_tree();before=common.inventory(real);original=seed_saves._copy_file
        def seeded_nothing(): self.assertFalse(self.seeded_root().exists() and any(self.seeded_root().iterdir()),'failed seed left files behind')
        # (a) the source changes while it is copied
        def changing(source,target):
            original(source,target);(real/'1000001/profile/profile.dat').write_bytes(b'profile!')
        with mock.patch.object(seed_saves,'_copy_file',changing):
            with self.assertRaises(ValueError):seed_saves.seed(self.profile,self.slot,'copy')
        seeded_nothing();(real/'1000001/profile/profile.dat').write_bytes(b'profile')
        os.utime(real/'1000001/profile/profile.dat',ns=(before_ns:=(real/'1000001/autosave0/data').stat().st_atime_ns,before_ns))
        self.baseline.unlink();self.baseline.write_text(json.dumps(snapshot_saves.snapshot(self.profile)));before=common.inventory(real)
        # (b) a hard link instead of a copy
        def linking(source,target): os.link(source,target)
        with mock.patch.object(seed_saves,'_copy_file',linking):
            with self.assertRaisesRegex(ValueError,'link'):seed_saves.seed(self.profile,self.slot,'copy')
        seeded_nothing();self.assertEqual(common.inventory(real),before);self.assertEqual((real/'1000001/autosave0/data').stat().st_nlink,1)
        # (c) a write into the real root while copying
        def leaking(source,target):
            original(source,target);(real/'leak.dat').write_bytes(b'leak')
        evidence=self.root/'evidence2';shutil.copytree(real,evidence)   # source untouched, so only the real-tree comparison can notice
        with mock.patch.object(seed_saves,'_copy_file',leaking):
            result=seed_saves.seed(self.profile,self.slot,'copy',evidence)   # reported, not fatal
        self.assertIn('real saves changed while seeding',result['warnings'][0])
        shutil.rmtree(seed_saves.instance_root(self.slot,self.profile));(self.slot/seed_saves.SEED_RECORD).unlink();(real/'leak.dat').unlink()
        seeded_nothing()
        # (d) a destination inside the real root is refused before anything is created
        inside=real/'slot';
        with self.assertRaises(ValueError):seed_saves.seed(self.profile,inside,'empty')
        self.assertFalse(inside.exists())
        # (e) a copy that is not byte-identical
        def corrupting(source,target):
            original(source,target);Path(target).write_bytes(b'bad')
        with mock.patch.object(seed_saves,'_copy_file',corrupting):
            with self.assertRaisesRegex(ValueError,'differs'):seed_saves.seed(self.profile,self.slot,'copy')
        seeded_nothing()
        self.assertEqual(common.inventory(real),before);self.assert_real_unchanged()
        self.assertFalse((self.slot/seed_saves.SEED_RECORD).exists())
        seed_saves.seed(self.profile,self.slot,'copy')   # after every failed attempt a clean seed still works


class DXCompilerCauseTests(unittest.TestCase):
    """The ds.exe probe LoadLibraryExW("DXCompiler.dll", NULL, LOAD_LIBRARY_SEARCH_APPLICATION_DIR) cannot find
    the DLL's own dependencies (MSVCP140, VCRUNTIME140_1) in the instance folder: error 126, with or without us."""
    def test_synthetic_dependency_resolution(self):
        imports = {'KERNEL32.dll': [], 'MSVCP140.dll': [], 'VCRUNTIME140.dll': [], 'VCRUNTIME140_1.dll': [],
                   'api-ms-win-crt-heap-l1-1-0.dll': [], 'dxil.dll': []}
        self.assertEqual(pe_loader.app_dir_only_missing(imports, ['dxil.dll'], ['VCRUNTIME140.dll']),
                         ['MSVCP140.dll', 'VCRUNTIME140_1.dll'])
        self.assertEqual(pe_loader.app_dir_only_missing(imports, ['dxil.dll', 'msvcp140.dll', 'vcruntime140_1.dll'],
                                                        ['VCRUNTIME140.dll']), [])
        # mutant: a model that ignores the flag restriction would call everything resolvable
        self.assertNotEqual(pe_loader.app_dir_only_missing(imports, [], []), [])


class PlanAdoptionTests(Fixture):
    def test_records_only_verified_new_state_and_rejects_mutant(self):
        from record_instance_plans import record
        state=self.make_plan();prepare.create(self.profile,state)
        (self.slot/prepare.STATE).unlink()
        plan=self.root/'plan.json';plan.write_text(json.dumps(state))
        self.assertTrue(record(self.profile,[plan])['ok'])
        with self.assertRaises(ValueError):record(self.profile,[plan])
        (self.slot/prepare.STATE).unlink()
        (self.install/'logs/runtime.log').write_bytes(b'changed')
        with self.assertRaises(ValueError):record(self.profile,[plan])
        self.assertFalse((self.slot/prepare.STATE).exists())
