"""Build the fight .so mutants with the shared parallel mutant compiler (no game)."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
from mutants import MacroBuilds, parallel

root=Path(__file__).resolve().parent
# Keep the same production sources and flags as fake.so's make recipe: SRC as make expands it (appended to further
# down the Makefile, with variables such as $(SPAWNERS_PLAYER) and the lab-only part a lab build adds).
env={k:v for k,v in os.environ.items() if k not in ('MAKEFLAGS','MFLAGS','MAKELEVEL','MAKEOVERRIDES')}
listed=subprocess.run(['make','--no-print-directory','-s','-C',str(root),'-f','Makefile','-f','-','print-fight-sources'],
                      input='print-fight-sources:\n\t@echo $(SRC)\n',capture_output=True,text=True,env=env)
if listed.returncode or not listed.stdout.split():sys.exit('build_fight_fakes: could not read SRC from mod/Makefile: '+listed.stderr.strip())
sources=[root/name for name in listed.stdout.split()]
with tempfile.TemporaryDirectory(prefix='fight-fakes-') as folder:
    builds=MacroBuilds(folder,[root,root.parent/'core',root.parent/'world'],['-DMOD_FAKE_NETWORK','-fPIC'],link_flags=['-shared'])
    builds.prepare(sources)
    def one(item):
        macro,name=item
        builds.build(macro,sources,root/'build'/name)
    list(parallel(one,[('MUTANT_FIGHT_DOUBLE','fake-fight-double.so'),('MUTANT_FIGHT_NO_HANDOFF','fake-fight-no-handoff.so'),('MUTANT_FIGHT_TWO_OWNERS','fake-fight-two-owners.so'),('MUTANT_FIGHT_AREA_ZERO','fake-fight-area-zero.so')]))
