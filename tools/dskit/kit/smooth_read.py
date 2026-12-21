"""Read-only, Windows Python: how often and how far things move in one running copy, read many thousand times a second.

Usage: smooth_read.py PID PORTER BODY SECONDS [MESH..] [--other BODY [MESH..]] [--raw PATH]
(--raw: every reading with its time, as JSON, into PATH too: for looking into a failure)
(hex addresses; MESH: the cargo cases of the log's `STACK .. meshes` line; --other: the character another player is drawn as here)
Prints one JSON line: for `sam` (the porter's entity), `own_pack` (his own backpack), `body` (the character standing in for him),
`pack_copy` (the backpack on it) and each `case_N`: moves a second (how many different places were read), and against Sam: the
distance (`away`: median, 10th and 90th percentile), only while the body stands in (not under the ground, where the mod puts it while the camera is
inside it). `own_pack_frames` is the part of the frames (from one of Sam's moves to the next) in which his own backpack was never hidden
while a copy stands in for it: the game shows it again in every frame, so part of each frame it always reads as visible.
`other` (with --other): the same for that player's character, its backpack and its cases, measured against the character itself; `sam`'s moves
beside them are the frames this copy drew, so this copy's porter must run too."""
import ctypes as C
import json
import struct
import sys
import time

sys.path.insert(0, __file__.replace('\\', '/').rsplit('/', 1)[0])
import imagemap  # noqa: E402

POSITION, FIRST_CHILD, NEXT_SIBLING, FLAGS, VISIBLE, BACKPACK_VTABLE = 0xc8, 0x78, 0x80, 0x88, 1 << 1, 0x3dcb9e0   # mod/gear.h, mod/gamelayout.h
AWAY = 30.0      # a body this far off is the one the mod holds under the ground (charbody.h SpawnBelowMetres 60)
MODEL, POSES, POSE_BYTES, POSE_INDEX, POSE_MATRICES, MATRIX_BYTES, JOINTS = 0xb8, 0x170, 0x70, 0x250, 0x40, 0x40, 77   # mod/gamelayout.h SkinnedModel
MESH_VTABLE, MESH_PLACE = 0x3dd91c8, 0xf0   # cargo_stack.cpp: a DSAnimatingSkinnedMeshInstance, and where its placement is kept (read live)


def distance(a, b):
    return sum((x - y) ** 2 for x, y in zip(a, b)) ** .5


def part(values, share):
    v = sorted(values)
    return round(v[min(len(v) - 1, int(len(v) * share))], 4) if v else None


def motion(rows, names, anchor, seconds):
    """How NAMES move in ROWS (places by name, in time order, SECONDS together; None: a break): moves a second, and the distance from ANCHOR.
    `hop`: the 99th percentile of ANCHOR's steps against its median step (an even run is near 1, a body that stops and catches up is not)."""
    last, moves, far, steps = {}, {n: 0 for n in names}, {n: [] for n in names}, []
    for places in rows:
        if places is None:
            last = {}
            continue
        for name in names:
            p = places.get(name)
            if not p:
                continue
            if name in last and last[name] != p:
                moves[name] += 1
                if name == anchor: steps.append(distance(last[name], p))
            last[name] = p
            if places.get(anchor) and not name.endswith('_pose'): far[name].append(distance(p, places[anchor]))
    middle = part(steps, .5)
    return dict(speed=round(sum(steps) / seconds, 2) if seconds else 0, step=round(sum(steps) / len(steps), 4) if steps else 0,
                hop=round(part(steps, .99) / middle, 2) if middle else None, moves={n: round(m / seconds, 1) if seconds else 0 for n, m in moves.items()},
                away={n: dict(median=part(v, .5), p90=part(v, .9), p10=part(v, .1)) for n, v in far.items() if v})


def own_pack_frames(rows):
    """The part of the frames (from one of Sam's moves to the next) in which his own pack was never seen hidden. ROWS: (places or None, visible)."""
    last, hidden, frames, bare = None, None, 0, 0    # hidden None: no whole frame yet
    for places, shown in rows:
        if places is None:
            last = hidden = None
            continue
        sam = places['sam']
        if last is not None and last != sam:
            if hidden is not None:
                frames += 1; bare += not hidden
            hidden = False
        last = sam
        if hidden is not None and not shown: hidden = True
    return round(bare / frames, 3) if frames else None


def summary(rows, names, seconds):
    """ROWS: (places by name or None, own pack visible) in time order. The reader's answer (pure: the tests run it)."""
    names = names + [n + '_pose' for n in ('sam', 'body', 'other') if any(n + '_pose' in p for p, _ in rows)]
    mine = [n for n in names if not n.startswith('other')]
    in_place = lambda p: bool(p.get('sam') and p.get('body')) and distance(p['sam'], p['body']) <= AWAY
    stood = [(p if in_place(p) else None, shown) for p, shown in rows]
    standing = sum(p is not None for p, _ in stood) / len(rows) if rows else 0
    out = dict(samples=len(rows), seconds=seconds, standing=round(standing, 3), own_pack_frames=own_pack_frames(stood),
               **motion([p for p, _ in stood], mine, 'sam', seconds * standing))
    if 'other' in names:
        out['other'] = motion([p for p, _ in rows], ['sam'] + [n for n in names if n.startswith('other')], 'other', seconds)
    return out


def main(argv):
    k, psapi = C.WinDLL('kernel32'), C.WinDLL('psapi')
    k.OpenProcess.restype = C.c_void_p
    handle = C.c_void_p(k.OpenProcess(0x410, False, int(argv[0])))
    buffer, got = C.create_string_buffer(0x40 * 77), C.c_size_t()

    def read(at, n):
        return buffer.raw[:n] if k.ReadProcessMemory(handle, C.c_void_p(at), buffer, n, C.byref(got)) and got.value == n else None

    def q(at):
        r = read(at, 8)
        return struct.unpack('<Q', r)[0] if r else 0

    def xyz(at):
        r = read(at, 24) if at else None
        return struct.unpack('<3d', r) if r else None

    module, needed = (C.c_void_p * 1)(), C.c_ulong()
    psapi.EnumProcessModules(handle, module, 8, C.byref(needed))
    base = imagemap.loaded(int(argv[0]), module[0])

    def pack(entity):
        child, n = q(entity + FIRST_CHILD), 0
        while child and n < 200:
            if q(child) == base + BACKPACK_VTABLE:
                return child
            child, n = q(child + NEXT_SIBLING), n + 1
        return 0

    raw = None
    if '--raw' in argv:
        i = argv.index('--raw'); raw = argv[i + 1]; del argv[i:i + 2]
    cut = argv.index('--other') if '--other' in argv else len(argv)
    porter, body, seconds = int(argv[1], 16), int(argv[2], 16), float(argv[3])
    at, gone = dict(sam=porter + POSITION, body=body + POSITION), 0

    def worn(entity, pack_name, case_name, meshes):
        nonlocal gone
        copy = pack(entity)
        if copy: at[pack_name] = copy + POSITION
        for n, mesh in enumerate(int(a, 16) for a in meshes):
            if q(mesh) == base + MESH_VTABLE: at[f'{case_name}_{n}'] = mesh + MESH_PLACE
            else: gone += 1   # let go since the log's line (he put a case down)

    own = pack(porter)
    if own: at['own_pack'] = own + POSITION
    worn(body, 'pack_copy', 'case', argv[4:cut])
    if cut < len(argv):
        other = int(argv[cut + 1], 16)
        at['other'] = other + POSITION
        worn(other, 'other_pack', 'other_case', argv[cut + 2:])
    def matrices(entity):   # where the model's drawn pose is (the joint matrices of its current pose buffer)
        model = q(entity + MODEL)
        k = read(model + POSE_INDEX, 4) if model else None
        k = struct.unpack('<i', k)[0] if k else -1
        return q(model + POSES + POSE_BYTES * k + POSE_MATRICES) if k in (0, 1) else 0
    poses = {f'{n}_pose': e for n, e in (('sam', porter), ('body', body)) + ((('other', other),) if cut < len(argv) else ())}

    def pose(entity):   # the drawn pose as one value (its hash): a change is a new pose drawn
        m = matrices(entity)
        raw = read(m, MATRIX_BYTES * JOINTS) if m else None
        return (hash(raw),) if raw else None
    rows, times, start = [], [], time.perf_counter()
    while time.perf_counter() - start < seconds:
        times.append(time.perf_counter() - start)
        places = {n: xyz(a) for n, a in at.items()}
        for n, e in poses.items(): places[n] = pose(e)
        rows.append((places, bool(own) and bool(q(own + FLAGS) & VISIBLE)))
    if raw:
        with open(raw, 'w') as f:
            json.dump(dict(names=list(at), rows=[[round(t, 6), places, shown] for t, (places, shown) in zip(times, rows)]), f)
    print(json.dumps(dict(summary(rows, list(at), seconds), cases_gone=gone)))


if __name__ == '__main__':
    main(sys.argv[1:])
