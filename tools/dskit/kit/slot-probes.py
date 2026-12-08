from pathlib import Path
import sys,json,shutil,os
sys.path.insert(0,__import__('kitenv').DS+'')
from common import load_profile,safe_destination
from run_probe import probe
from run_net_probe import net_probe
source=Path(__import__('kitenv').W+'/redirect/build')
profile=load_profile()
evidence=Path(__import__('kitenv').N+'-live')
baseline=Path(__import__('kitenv').N+'-save-before.json')
tag=sys.argv[2] if len(sys.argv)>2 else 'x'
for i in (int(sys.argv[1]),):
 slot=__import__('kitenv').LAB/f's{i}'
 regular=evidence/f's{i}-probe-{tag}.json';network=evidence/f's{i}-net-probe-{tag}.json'
 result=probe(profile,slot,source/'redirect_probe.exe',baseline,regular,module_probe=source/'redirect_probe_module.dll')
 print('slot',i,'isolation/module probe',result['ok'],flush=True)
 result=net_probe(profile,slot,source/'net_probe.exe',baseline,network)
 print('slot',i,'enforced network probe',result['ok'],flush=True)
 for output,target in ((regular,slot/'.ds-probe.json'),(network,slot/'.ds-net-probe.json')):
  target=safe_destination(target,profile)
  if target.exists():
   assert not target.is_symlink() and target.stat().st_nlink==1
   with (evidence/(f's{i}-old-{tag}-'+target.name)).open('xb') as dst,target.open('rb') as src:shutil.copyfileobj(src,dst)
  temp=target.with_suffix('.pad-probe-tmp')
  with temp.open('xb') as dst,output.open('rb') as src:shutil.copyfileobj(src,dst)
  os.replace(temp,target)
