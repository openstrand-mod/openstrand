import sys,json
from pathlib import Path
sys.path.insert(0,__import__('kitenv').DS+'')
from stop_instance import stop
from common import load_profile
print(json.dumps(stop(load_profile(),Path(__import__('kitenv').N+'-live/run3.json')),indent=1)[:3000])
