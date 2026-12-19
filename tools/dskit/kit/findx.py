"""Native Windows, read-only: for entity E, list components and any component whose +60/+68/+70 point to components
of E, plus that component class's vtable rva; then for entity F, the components with the same vtable and their +60..+70.
Usage: findx.py PID E F"""
import ctypes,ctypes.wintypes as w,struct,sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');ps=ctypes.WinDLL('psapi');pid=int(sys.argv[1]);E=int(sys.argv[2],16);F=int(sys.argv[3],16);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if a and k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b'\0'*n
q=lambda a:struct.unpack('<Q',rd(a,8))[0]
mods=(ctypes.c_void_p*4)();need=w.DWORD();ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3);base=imagemap.loaded(pid, mods[0])
def comps(e):
    n=struct.unpack('<I',rd(e+0x90,4))[0];arr=q(e+0x98);return [q(arr+8*i) for i in range(min(n,512))]
ce=comps(E);cs=set(ce);vts=set()
for c in ce:
    hits=[(o,q(c+o)) for o in range(0x40,0x200,8) if q(c+o) in cs]
    if hits: vts.add(q(c)-base);print('E comp',hex(c),'vt',hex(q(c)-base),'points to comps at',[(hex(o),hex(v-0) ) for o,v in hits],'owner+48',hex(q(c+0x48)))
for c in comps(F):
    if q(c)-base in vts: print('F comp',hex(c),'vt',hex(q(c)-base),'+60',hex(q(c+0x60)),'+68',hex(q(c+0x68)),'+70',hex(q(c+0x70)),'owner+48',hex(q(c+0x48)))
print('E entity+180',hex(q(E+0x180)),'F entity+180',hex(q(F+0x180)))
