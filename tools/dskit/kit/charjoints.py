"""Native Windows, read-only: where an entity's joints stand in its model space (the current pose record's model matrices),
by joint name. Usage: charjoints.py PID ENTITY_HEX [NAME_PART..]
Prints JSON: the record index, the joint count and, per joint (all, or those whose name contains one of NAME_PART), its
index, name, model-space position in metres (z up) and the rotation rows of its model matrix (`rows`: its local x, y
and z axes in model space). For a character body, compare its hands with its chest (a hand
inside the torso is not drawn) and with the porter's own hands (`porter` as ENTITY_HEX reads the local porter).
Layout (mod/gamelayout.h SkinnedModel, mod/charbody.h): model +b8, record index +250, records +170 + 70*k (skeleton +20,
joints +30, model matrices +40, 0x40 each, translation at +30); skeleton +20 count, +28 joint array (0x10 each, name
pointer at +0); the local porter from the player system global 0x7be7980 is not read here: pass its address."""
import ctypes, json, struct, sys
k = ctypes.WinDLL('kernel32', use_last_error=True)


def main(argv):
    pid = int(argv[0]); ent = int(argv[1], 16); parts = [p.lower() for p in argv[2:]]
    h = k.OpenProcess(0x0410, False, pid)
    if not h: raise SystemExit(f'charjoints: cannot open {pid}')

    def rd(a, n):
        b = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
        if not k.ReadProcessMemory(h, ctypes.c_void_p(a), b, n, ctypes.byref(got)) or got.value != n: raise OSError(hex(a))
        return b.raw
    q = lambda a: struct.unpack('<Q', rd(a, 8))[0]

    def text(a):
        raw = rd(a, 64); s = raw.split(b'\0', 1)[0]
        return s.decode('ascii', 'replace')
    model = q(ent + 0xb8); idx = struct.unpack('<i', rd(model + 0x250, 4))[0]
    if idx not in (0, 1): raise SystemExit(f'charjoints: record index {idx}')
    rec = model + 0x170 + 0x70 * idx
    skel = q(rec + 0x20); mats = q(rec + 0x40); n = struct.unpack('<i', rd(skel + 0x20, 4))[0]
    names = q(skel + 0x28)
    if not (0 < n <= 512) or not mats or not names: raise SystemExit('charjoints: not a posed skinned model')
    out = []
    for j in range(n):
        name = text(q(names + 0x10 * j))
        if parts and not any(p in name.lower() for p in parts): continue
        m = struct.unpack('<16f', rd(mats + 0x40 * j, 64)); x, y, z = m[12:15]
        out.append(dict(index=j, name=name, at=[round(x, 4), round(y, 4), round(z, 4)],
                        rows=[[round(v, 4) for v in m[4 * r:4 * r + 3]] for r in range(3)]))
    print(json.dumps(dict(entity=hex(ent), record=idx, joints=n, found=out)))
    return 0


if __name__ == '__main__':
    if len(sys.argv) < 3: print(__doc__); sys.exit(2)
    sys.exit(main(sys.argv[1:]))
