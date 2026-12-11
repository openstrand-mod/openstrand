"""Upgrade only the proxy in both stopped slots (backups kept). Usage: deploy-proxy.py TAG; then slot-probes.py 0/1.   (DS_SLOTS=0,1,2: those copies, trio.py)"""
from pathlib import Path
import sys,shutil,subprocess,os
sys.path.insert(0,__import__('kitenv').DS+'')
from common import load_profile
from redirect_support import upgrade_proxy,load_state
from prepare_instances import verify_sources
tag=sys.argv[1];source=Path(__import__('kitenv').W+'/redirect/build/d3dcompiler_47.dll')
profile=load_profile();nums=[int(n) for n in os.environ.get('DS_SLOTS','0,1').split(',')];slots=[__import__('kitenv').LAB/f's{i}' for i in nums]
evidence=Path(__import__('kitenv').N+'-live')
import winproc   # only a ds.exe inside the copies' folder blocks a deploy, not the real install's game
n=winproc.lab_ds_count()
assert n==0,f'test-copy ds.exe running: {n} (None: Windows could not be asked)'
for k,(i,slot) in enumerate(zip(nums,slots)):
 verify_sources(load_state(slot),profile,[load_state(o) for o in slots[:k]+slots[k+1:]])
 __import__('dllstore').archive(slot/'d3dcompiler_47.dll',evidence,f's{i}-proxy-before-{tag}.dll')   # stored once by content hash
 r=upgrade_proxy(profile,slot,source,slots[:k]+slots[k+1:],True,allow_current=True)
 print('proxy',i,r['deployment']['proxy_sha256'][:16],flush=True)
