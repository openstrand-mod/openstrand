import sys,json
from pathlib import Path
sys.path.insert(0,__import__('kitenv').DS+'')
import launch_instance
from common import load_profile
original=launch_instance.redirect_env
# Only add the read-only trace observer flag; every existing launch/save/network gate is preserved.
launch_instance.redirect_env=lambda profile,instance:dict(original(profile,instance),COOP_THREAD_TRACE='1')
ev=Path(__import__('kitenv').N+'-live')
r=launch_instance.launch(load_profile(),__import__('kitenv').LAB/'s0',[__import__('kitenv').LAB/'s1'],Path(__import__('kitenv').N+'-save-before.json'),ev/'run3.json',supervised=True)
print(json.dumps(r),flush=True)
