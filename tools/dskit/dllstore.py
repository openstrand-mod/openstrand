"""Content-addressed store for the DLLs a deploy replaces.

Every deploy used to copy the old mod.dll or proxy next to the run's evidence (2,060 copies, 16.8 GB by 2026-12-07).
Now each distinct DLL is stored once as <state>/dll-store/<sha256 first 16>.dll and the run folder
keeps a small record, `<name>.dll.ref`, instead: {"sha256": full hash, "size": bytes, "store": "<hash16>.dll"}.

    archive(source, record_dir, name)   store source's bytes (once) and write record_dir/<name>.ref; returns the ref path
    resolve(path)                       the real DLL for a .dll or a .dll.ref path (verified against the recorded hash)
    python3 dllstore.py migrate [--apply] [--notes DIR]   fold the existing per-deploy copies into the store (see migrate)

The store root is $DS_DLL_STORE, else `dll-store` in the kit's state folder (dsconfig.STATE); the runs' evidence is in <state>/runs."""
import hashlib, json, os, shutil, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import dsconfig  # noqa: E402

CHUNK = 1 << 20

def sha256_of(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(CHUNK), b''): h.update(block)
    return h.hexdigest()

def store_root(hint=None):
    if os.environ.get('DS_DLL_STORE'): return Path(os.environ['DS_DLL_STORE'])
    return dsconfig.STATE / 'dll-store'

def put(source, root):
    """Store source's bytes under root once (written to a temp name, verified, then renamed). Returns (full hash, store path)."""
    root = Path(root); root.mkdir(parents=True, exist_ok=True)
    digest = sha256_of(source); target = root / f'{digest[:16]}.dll'
    if target.is_file():
        if target.stat().st_size != Path(source).stat().st_size or sha256_of(target) != digest:
            raise RuntimeError(f'dllstore: {target} exists with other bytes than its name says (16-hex collision or damage)')
        return digest, target
    temp = root / f'.{digest[:16]}.{os.getpid()}.tmp'
    shutil.copyfile(source, temp)
    if sha256_of(temp) != digest: temp.unlink(); raise RuntimeError(f'dllstore: copy of {source} differs from the original')
    os.replace(temp, target); return digest, target

def write_ref(record_dir, name, digest, size):
    ref = Path(record_dir) / f'{name}.ref'
    with ref.open('x') as f: json.dump({'sha256': digest, 'size': size, 'store': f'{digest[:16]}.dll'}, f)
    return ref

def archive(source, record_dir, name, root=None):
    """The replacement for copying `source` to record_dir/name: store once, leave record_dir/<name>.ref ('x': never overwrites)."""
    record_dir = Path(record_dir); record_dir.mkdir(parents=True, exist_ok=True)
    digest, target = put(source, root or store_root(record_dir))
    return write_ref(record_dir, name, digest, target.stat().st_size)

def resolve(path, root=None):
    path = Path(path)
    if path.suffix != '.ref':
        if path.is_file(): return path
        path = path.with_name(path.name + '.ref')
    rec = json.loads(path.read_text())
    target = Path(root or store_root(path)) / rec['store']
    if sha256_of(target) != rec['sha256']: raise RuntimeError(f'dllstore: {target} no longer matches {path}')
    return target

def collect(notes):
    """Every archived replaced DLL in the notes tree: <session>-live/<s0-mod-before-TAG.dll ...> and deeper run folders."""
    out = []
    for p in sorted(Path(notes).rglob('*.dll')):
        if p.is_file() and not p.is_symlink() and time.time() - p.stat().st_mtime > 300 and 'before' in p.name and p.parent.name != 'dll-store': out.append(p)
    return out

def migrate(notes, root, apply=False, log=print):
    """Keep one copy per distinct hash in root, replace every other archived DLL by its .ref. The manifest (old path -> full
    hash, size, and what happened) is written and flushed to disk before anything is removed. Only byte-identical files are
    ever replaced: each is re-hashed and compared with the store right before it is deleted. Returns a summary dict."""
    notes = Path(notes).resolve(); files = collect(notes); root = Path(root); root.mkdir(parents=True, exist_ok=True)
    entries, by_hash, total = [], {}, 0
    for p in files:
        d = sha256_of(p); size = p.stat().st_size; total += size
        entries.append({'path': str(p), 'sha256': d, 'size': size, 'ref': str(p) + '.ref'}); by_hash.setdefault(d, []).append(p)
    unique = sum(next(iter(set(e['size'] for e in entries if e['sha256'] == d))) for d in by_hash)
    summary = {'files': len(files), 'bytes': total, 'distinct': len(by_hash), 'bytes_distinct': unique, 'freed': total - unique,
               'applied': bool(apply)}
    manifest = root / f'manifest-{time.strftime("%Y%m%d-%H%M%S")}.json'
    if not apply or not files: log(json.dumps(summary)); return summary
    with manifest.open('x') as f: json.dump({'summary': summary, 'entries': entries}, f, indent=0); f.flush(); os.fsync(f.fileno())
    log(f'manifest written: {manifest}')
    done = 0
    for e in entries:
        p = Path(e['path']); ref = Path(e['ref'])
        digest, target = put(p, root)                                      # stores once; verifies the copy
        if digest != e['sha256']: raise RuntimeError(f'{p} changed since the manifest was written')
        if not ref.exists(): write_ref(p.parent, p.name, digest, e['size'])
        if sha256_of(target) != digest or sha256_of(p) != digest: raise RuntimeError(f'verify failed for {p}; nothing more removed')
        p.unlink(); done += 1
    summary['replaced'] = done; log(json.dumps(summary)); return summary

if __name__ == '__main__':
    a = sys.argv[1:]
    if not a or a[0] != 'migrate': sys.exit(__doc__)
    notes = Path(a[a.index('--notes') + 1]) if '--notes' in a else dsconfig.STATE / 'runs'
    migrate(notes, store_root(), apply='--apply' in a)
