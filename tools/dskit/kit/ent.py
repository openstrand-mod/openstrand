"""Native Windows, read-only: for each entity address print vtable rva, position (+c8 3xf64), mover (+b0), parent-ish qwords.
Usage: ent.py PID BASE ADDR..."""
import ctypes,struct,sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);B=imagemap.loaded(pid, int(sys.argv[2], 16));h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b''
for s in sys.argv[3:]:
    a=int(s,16);d=rd(a,0x100)
    if len(d)<0x100: print(s,'unreadable');continue
    vt=struct.unpack_from('<Q',d,0)[0];pos=struct.unpack_from('<3d',d,0xc8)
    print(s,'vt',hex(vt-B),'pos',' '.join(f'{v:.2f}' for v in pos),'mover',hex(struct.unpack_from('<Q',d,0xb0)[0]),'ncomp',struct.unpack_from('<I',d,0x90)[0])
