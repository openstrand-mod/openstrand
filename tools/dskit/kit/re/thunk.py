"""Resolve jump thunks of the pinned ds.exe: `E9 rel32` (jmp) and `FF 25 rel32` (jmp [rip+rel32]). Static; reads only the
section table and the few bytes asked for, so it is cheap on the 60 MB exe. Used by code.py (name, who, func) and re.py (type).
Loaded by path (kit/re holds re.py, which must never be on sys.path)."""
import os
import struct


class Exe:
    def __init__(self, path):
        self.path = path
        self.f = open(path, "rb")
        d = self.f.read(0x1000)
        pe = struct.unpack_from("<I", d, 0x3c)[0]
        ns = struct.unpack_from("<H", d, pe + 6)[0]
        so = struct.unpack_from("<H", d, pe + 20)[0]
        self.base = struct.unpack_from("<Q", d, pe + 48)[0]
        self.secs = []
        for i in range(ns):
            o = pe + 24 + so + 40 * i
            vs, va, rs, rp = struct.unpack_from("<IIII", d, o + 8)
            self.secs.append((va, vs, rs, rp))
        self.image_end = max(va + vs for va, vs, rs, rp in self.secs)

    def read(self, rva, n):
        for va, vs, rs, rp in self.secs:
            if va <= rva < va + rs:
                self.f.seek(rp + rva - va)
                return self.f.read(min(n, va + rs - rva))
        return b""

    def close(self):
        self.f.close()


def open_exe(path=None):
    if not path:
        import sys
        sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")))
        import dsconfig
        path = os.environ.get("DS_EXE") or str(dsconfig.slot(0) / "ds.exe")
    try:
        return Exe(path)
    except (OSError, struct.error):
        return None


def step(exe, rva):
    """One thunk hop at rva: (target RVA, 'jmp'|'jmp [mem]', slot RVA or None) or None when rva is not a thunk.
    For `jmp [rip+X]` the target is the 8 bytes stored at X (None when they are not an image address, e.g. an import)."""
    b = exe.read(rva, 6)
    if len(b) >= 5 and b[0] == 0xE9:
        return (rva + 5 + struct.unpack_from("<i", b, 1)[0]) & 0xFFFFFFFF, "jmp", None
    if len(b) >= 6 and b[0] == 0xFF and b[1] == 0x25:
        slot = (rva + 6 + struct.unpack_from("<i", b, 2)[0]) & 0xFFFFFFFF
        v = exe.read(slot, 8)
        t = struct.unpack("<Q", v)[0] - exe.base if len(v) == 8 else None
        return (t if t is not None and 0 <= t < exe.image_end else None), "jmp [mem]", slot
    return None


def chain(exe, rva, depth=4):
    """[(from, to, kind, slot)] for up to depth thunk hops starting at rva; [] when rva is not a thunk."""
    out = []
    while len(out) < depth:
        s = step(exe, rva)
        if s is None:
            break
        out.append((rva, s[0], s[1], s[2]))
        if s[0] is None:
            break
        rva = s[0]
    return out
