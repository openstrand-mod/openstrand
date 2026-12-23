"""Native Windows, read-only: where a mesh instance keeps its model's own bounding box. Looks from each MESH address through the
pointers it holds (three deep) for six floats in a row, lowest and highest corner, whose sides are about those of a case of
that volume. Usage: meshbox.py PID MESH_HEX:VOLUME .. Prints JSON: per mesh the ways to such boxes (offsets) and their corners."""
import ctypes, json, struct, sys
k = ctypes.WinDLL('kernel32', use_last_error=True)
SIDES = {0: (.132, .274, .382), 1: (.132, .382, .548), 2: (.264, .382, .548), 3: (.382, .396, .548)}


def main(argv):
    h = k.OpenProcess(0x0410, False, int(argv[0]))
    if not h: raise SystemExit('meshbox: cannot open the process')

    def rd(a, n):
        b = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
        return b.raw if k.ReadProcessMemory(h, ctypes.c_void_p(a), b, n, ctypes.byref(got)) and got.value == n else None

    def boxes(raw, want):
        for at in range(0, len(raw) - 23, 4):
            f = struct.unpack_from('<6f', raw, at)
            if any(v != v or abs(v) > 1.2 for v in f): continue
            sides = sorted(f[i + 3] - f[i] for i in range(3))
            if all(s > .02 and abs(s - w) < .3 * w + .02 for s, w in zip(sides, want)): yield at, [round(v, 3) for v in f]
    out = {}
    for arg in argv[1:]:
        mesh, volume = arg.split(':'); mesh = int(mesh, 16); found = []; seen = {mesh}; ring = [(mesh, '')]
        for depth in range(4):
            after = []
            for a, way in ring:
                raw = rd(a, 0x300) or rd(a, 0x100)
                if not raw: continue
                found += [dict(way=f'{way}+{at:x}', box=b) for at, b in boxes(raw, SIDES[int(volume)])]
                for o in range(0, len(raw) - 7, 8):
                    q = struct.unpack_from('<Q', raw, o)[0]
                    if 0x10000 < q < 0x7ff000000000 and not q & 7 and q not in seen and len(seen) < 6000: seen.add(q); after.append((q, f'{way}+{o:x}>'))
            ring = after
        out[arg] = found[:12]
    print(json.dumps(out)); return 0


if __name__ == '__main__':
    if len(sys.argv) < 3: print(__doc__); sys.exit(2)
    sys.exit(main(sys.argv[1:]))
