"""Replace only mod.dll in both stopped slots (backup kept). Usage: deploy-mod.py TAG   (DS_SLOTS=0,1,2: those copies, trio.py)"""
from pathlib import Path
import sys,shutil,os,subprocess
sys.path.insert(0,__import__('kitenv').DS+'')
import dllstore
from common import load_profile,digest,safe_destination
from redirect_support import load_state
from prepare_instances import verify_group
tag=sys.argv[1];source=Path(os.environ.get('MOD_SRC',__import__('kitenv').W+'/mod/build/mod.dll'))
profile=load_profile();nums=[int(n) for n in os.environ.get('DS_SLOTS','0,1').split(',')];slots=[__import__('kitenv').LAB/f's{i}' for i in nums]
evidence=Path(__import__('kitenv').N+'-live')
import winproc   # only a ds.exe inside the copies' folder blocks a deploy, not the real install's game
n=winproc.lab_ds_count()
assert n==0,f'test-copy ds.exe running: {n} (None: Windows could not be asked)'
verify_group([load_state(slot) for slot in slots],profile)   # both slots, one shared source scan, before either is touched
for i,slot in zip(nums,slots):
 target=safe_destination(slot/'redirect-data/mod/mod.dll',profile)
 assert target.is_file() and target.stat().st_nlink==1 and not target.is_symlink()
 dllstore.archive(target,evidence,f's{i}-mod-before-{tag}.dll')   # stored once by content hash; the run folder keeps a .ref record
 temp=safe_destination(target.with_name('mod-upgrade.tmp'),profile)
 with temp.open('xb') as dst,source.open('rb') as src:shutil.copyfileobj(src,dst)
 assert digest(temp)==digest(source);os.replace(temp,target);print('mod',i,digest(target)[:16],flush=True)
