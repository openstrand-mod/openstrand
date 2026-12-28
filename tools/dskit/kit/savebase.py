"""Switch a DS test copy (s0/s1) between save baselines. Never touches the real save folder.
savebase.py status | savebase.py SLOT ep1|full|NAME [--only SAVEDIR] | savebase.py capture SLOT NAME
Baselines live in <state>/save-baselines/<name>/ (dsconfig.STATE; checkpoint folders only; the copy keeps its own profile/).
ep1 = per-slot snapshot <slot>-ep1 (a copy without one, as s2, takes s0's, else the plain `ep1` baseline); full = the
baseline named `full`. A baseline that does not exist yet is made from what a copy has saved so far:
`savebase.py capture s0 ep1` copies the copy's current checkpoint folders to save-baselines/ep1 (play there to the point
you want first; it refuses a name that exists). --only keeps just one checkpoint folder from the set (so Continue has exactly
one choice); A,B keeps those (the bosses smoke's storyload route: the room save and an older world save to load by name)."""
import os, re, shutil, subprocess, sys, hashlib, json
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import dsconfig
LAB=str(dsconfig.COPIES); ACCT=dsconfig.STEAM_ACCOUNT   # ACCT: this PC's Steam account folder name; empty: the copy's only numeric one
BASE=str(dsconfig.STATE/'save-baselines')
SAVE=re.compile(r'^(auto|manual|quick)save\d+$')
def ep1_source(slot, base=None):
    """The ep1 set of a copy: its own snapshot, else s0's (the copies of a third Sam start from the host's save), else `ep1`."""
    base = base or BASE
    own = f'{base}/{slot}-ep1'
    if os.path.isdir(own): return own
    return f'{base}/s0-ep1' if os.path.isdir(f'{base}/s0-ep1') or not os.path.isdir(f'{base}/ep1') else f'{base}/ep1'
def acct(slot):
    root = f'{LAB}/{slot}/redirect-data/local/kojimaproductions/deathstrandingdc'
    if ACCT: return f'{root}/{ACCT}'
    found = sorted(n for n in os.listdir(root) if n.isdigit() and os.path.isdir(f'{root}/{n}')) if os.path.isdir(root) else []
    if len(found) > 1: sys.exit(f'{root}: several account folders ({" ".join(found)}): set steam_account in the kit settings')
    return f'{root}/{found[0]}' if found else f'{root}/0'   # none yet: switch() makes it when a copy never saved
def running():
    sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    import winproc   # a test copy's ds.exe only; the real install's game does not block a baseline switch
    n=winproc.lab_ds_count()
    return n is None or n>0   # Windows could not be asked: not safe to switch
def digest(d):
    h=hashlib.sha256()
    for n in sorted(os.listdir(d)):
        p=f'{d}/{n}/checkpoint.dat'
        if SAVE.match(n) and os.path.isfile(p): h.update(n.encode()); h.update(__import__('pathlib').Path(p).read_bytes())
    return h.hexdigest()[:16]
def sizes(d):
    """The checkpoint files' names and sizes: what digest() reads, told apart without reading them."""
    return [(n,os.path.getsize(f'{d}/{n}/checkpoint.dat')) for n in sorted(os.listdir(d)) if SAVE.match(n) and os.path.isfile(f'{d}/{n}/checkpoint.dat')]
def names():
    return os.listdir(BASE) if os.path.isdir(BASE) else []
def status():
    for s in [f's{n}' for n in os.environ.get('DS_SLOTS','0,1').split(',')]:
        a=acct(s)
        if not os.path.isdir(a): print(s, '(no account folder yet)'); continue
        cur=digest(a)
        match=[n for n in names() if digest(f'{BASE}/{n}')==cur]
        print(s, cur, 'baseline:', match[0] if match else '(unsaved changes / none)')
def capture(slot, name):
    """Save a copy's current checkpoint folders as the baseline NAME (a new name only)."""
    if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,60}', name): sys.exit('NAME: letters, digits, . _ - ')
    a=acct(slot); dest=f'{BASE}/{name}'
    if not os.path.isdir(a): sys.exit(f'{slot} has no saves yet ({a}): play it to the point you want first')
    if os.path.exists(dest): sys.exit(f'baseline {name} exists ({dest})')
    saves=[n for n in sorted(os.listdir(a)) if SAVE.match(n) and os.path.isfile(f'{a}/{n}/checkpoint.dat')]
    if not saves: sys.exit(f'{slot} has no checkpoint folders in {a}')
    os.makedirs(dest)
    for n in saves: shutil.copytree(f'{a}/{n}', f'{dest}/{n}')
    print(slot, '-> baseline', name, f'({len(saves)} checkpoint folders)', digest(dest))
def switch(slot, name, only=None):
    if running(): sys.exit('ds.exe is running: stop the copies first')
    src=ep1_source(slot) if name=='ep1' else f'{BASE}/{name}'
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import epiccopy
    if epiccopy.is_epic(slot[1:]):   # DS_EPIC_SLOT: the Epic copy takes the baseline re-signed for its account (epiccopy.py)
        if not os.path.isdir(src): sys.exit(f'no baseline {name} ({src})')
        print(slot, '(Epic) ->', os.path.basename(src), ' '.join(epiccopy.seed(src, only, profile_from=1 - int(slot[1:])))); return
    import xboxcopy
    if xboxcopy.is_xbox(slot[1:]):   # DS_XBOX_SLOT: the same for the Xbox copy (xboxcopy.py)
        if not os.path.isdir(src): sys.exit(f'no baseline {name} ({src})')
        print(slot, '(Xbox) ->', os.path.basename(src), ' '.join(xboxcopy.seed(src, only, profile_from=1 - int(slot[1:])))); return
    a=acct(slot)
    if not os.path.isdir(src): sys.exit(f'no baseline {name} ({src}): make it from a copy that has played there: savebase.py capture {slot} {name}')
    if not os.path.isdir(a) and os.path.isdir(os.path.dirname(a)):   # a copy that never saved: its account folder is made (a test copy's own redirect-data)
        os.makedirs(a); print('made the account folder of', slot, a)
    assert os.path.isdir(a), a
    cur=digest(a); mine=sizes(a)   # thousands of kept states: only those of the same sizes are read
    known=any(sizes(f'{BASE}/{n}')==mine and digest(f'{BASE}/{n}')==cur for n in names())
    if not known:  # never lose a state: keep it as its own baseline
        keep=f'{BASE}/{slot}-auto-{cur}'; os.makedirs(keep, exist_ok=True)
        for n in os.listdir(a):
            if SAVE.match(n): shutil.copytree(f'{a}/{n}', f'{keep}/{n}', dirs_exist_ok=True)
        print('kept current saves as', keep)
    for n in os.listdir(a):
        if SAVE.match(n): shutil.rmtree(f'{a}/{n}')
    for n in os.listdir(src):
        if SAVE.match(n) and (only is None or n in only.split(',')): shutil.copytree(f'{src}/{n}', f'{a}/{n}')
    print(slot, '->', os.path.basename(src), (only or ''), digest(a))
if __name__=='__main__':
    if sys.argv[1]=='status': status()
    elif sys.argv[1]=='capture' and len(sys.argv)==4: capture(sys.argv[2], sys.argv[3])
    else: switch(sys.argv[1], sys.argv[2], sys.argv[4] if len(sys.argv)>3 and sys.argv[3]=='--only' else None)
