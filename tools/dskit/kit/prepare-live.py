from pathlib import Path
import sys,json,shutil,os,subprocess
sys.path.insert(0,__import__('kitenv').DS+'')
from common import load_profile,digest,safe_destination
from redirect_support import upgrade_proxy,load_state
from prepare_instances import verify_sources
source=Path(__import__('kitenv').W+'')
profile=load_profile();slots=[__import__('kitenv').LAB/f's{i}' for i in (0,1)]
evidence=Path(__import__('kitenv').N+'-live')
evidence.mkdir(exist_ok=True)
import winproc   # the copies only (the real install's game does not count)
n=winproc.lab_ds_count()
assert n==0,f'test-copy ds.exe running: {n} (None: Windows could not be asked)'
for i,slot in enumerate(slots):
 verify_sources(load_state(slot),profile,[load_state(slots[1-i])])
 for name in ('d3dcompiler_47.dll','.ds-redirect.json'):
  path=slot/name
  if path.exists():
   if name.endswith('.dll'):__import__('dllstore').archive(path,evidence,f's{i}-before-'+name)   # stored once by content hash
   else:
    with (evidence/(f's{i}-before-'+name)).open('xb') as dst,path.open('rb') as src:shutil.copyfileobj(src,dst)
 result=upgrade_proxy(profile,slot,source/'redirect/build/d3dcompiler_47.dll',[slots[1-i]],True)
 print('proxy upgraded',i,result['deployment']['proxy_sha256'],flush=True)
 target=safe_destination(slot/'redirect-data/mod/mod.dll',profile)
 assert target.is_file() and target.stat().st_nlink==1 and not target.is_symlink()
 __import__('dllstore').archive(target,evidence,f's{i}-mod-before.dll')
 temp=safe_destination(target.with_name('mod-pad-upgrade.tmp'),profile)
 with temp.open('xb') as dst,(source/'mod/build/mod.dll').open('rb') as src:shutil.copyfileobj(src,dst)
 assert digest(temp)==digest(source/'mod/build/mod.dll')
 os.replace(temp,target)
 print('mod upgraded',i,digest(target),flush=True)
# Mod config: game thread + double + virtual pad (proxy env COOP_VIRTUAL_PAD=1 and COOP_THREAD_TRACE=1 at launch).
for i,slot in enumerate(slots):
 target=safe_destination(slot/'redirect-data/mod/mod.json',profile)
 c=json.loads(target.read_text())
 with (evidence/f's{i}-mod-before.json').open('x') as f:f.write(target.read_text())
 c.pop('self_tick',None);c.update(game_thread=True,puppet_probe=True,virtual_pad=True,required=True)
 temp=safe_destination(target.with_name('mod-json-upgrade.tmp'),profile)
 with temp.open('x') as f:f.write(json.dumps(c,separators=(',',':')))
 os.replace(temp,target);print('mod config',i,target.read_text(),flush=True)
