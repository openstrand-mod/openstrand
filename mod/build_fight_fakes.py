"""Build the fight .so mutants with the shared parallel mutant compiler (no game)."""
from pathlib import Path
import tempfile
from mutants import MacroBuilds, parallel

root=Path(__file__).resolve().parent
# Keep the same production sources and flags as fake.so's make recipe.
# SRC is set once and appended to (`SRC +=`) further down the Makefile: all of it, in order.
sources=[root/name for line in (root/'Makefile').read_text().splitlines() if line.startswith(('SRC = ','SRC += '))
         for name in line.split('=',1)[1].split()]
with tempfile.TemporaryDirectory(prefix='fight-fakes-') as folder:
    builds=MacroBuilds(folder,[root,root.parent/'core',root.parent/'world'],['-DMOD_FAKE_NETWORK','-fPIC'],link_flags=['-shared'])
    builds.prepare(sources)
    def one(item):
        macro,name=item
        builds.build(macro,sources,root/'build'/name)
    list(parallel(one,[('MUTANT_FIGHT_DOUBLE','fake-fight-double.so'),('MUTANT_FIGHT_NO_HANDOFF','fake-fight-no-handoff.so'),('MUTANT_FIGHT_TWO_OWNERS','fake-fight-two-owners.so'),('MUTANT_FIGHT_AREA_ZERO','fake-fight-area-zero.so')]))
