"""Native Windows, read-only: for each component class present on both entities E and F, diff the first 0x140 bytes,
skipping self/owner pointers. Usage: compcmp.py PID E F"""
import ctypes,ctypes.wintypes as w,struct,sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');ps=ctypes.WinDLL('psapi');pid=int(sys.argv[1]);E=int(sys.argv[2],16);F=int(sys.argv[3],16);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t();k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g));return b.raw
q=lambda a:struct.unpack('<Q',rd(a,8))[0]
mods=(ctypes.c_void_p*4)();need=w.DWORD();ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3);base=imagemap.loaded(pid, mods[0])
def comps(e):
    n=struct.unpack('<I',rd(e+0x90,4))[0];arr=q(e+0x98);out={}
    for i in range(n):
        c=q(arr+8*i);out.setdefault(q(c)-base,[]).append(c)
    return out
ce,cf=comps(E),comps(F)
for vt in sorted(set(ce)&set(cf)):
    a,b=ce[vt][-1],cf[vt][-1];A=rd(a,0x140);B=rd(b,0x140);diffs=[]
    for o in range(0,0x140,8):
        x=struct.unpack_from('<Q',A,o)[0];y=struct.unpack_from('<Q',B,o)[0]
        if x==y or (a<=x<a+0x1000 and b<=y<b+0x1000) or (x==E and y==F): continue
        # pointer into own entity's heap neighbourhood: report class-level (image) and null/non-null differences only
        img=lambda v: base<=v<base+0x10000000
        if (x==0)!=(y==0) or img(x) or img(y): diffs.append(f'+{o:03x} {x:016x} {y:016x}')
    if diffs: print(hex(vt),'E',hex(a),'F',hex(b));[print('  ',d) for d in diffs]
