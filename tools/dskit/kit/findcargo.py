"""Native Windows, read-only: scan committed private read-write memory for DSBaggage2Entity objects (vtable image+3dd8cc8)
and print record location/hash, parent (+70, its vtable), mover helper, position. Usage: findcargo.py PID"""
import ctypes,ctypes.wintypes as w,struct,sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');ps=ctypes.WinDLL('psapi');pid=int(sys.argv[1]);h=k.OpenProcess(0x0410,False,pid)
class MBI(ctypes.Structure):_fields_=[('base',ctypes.c_uint64),('abase',ctypes.c_uint64),('aprot',w.DWORD),('pad',w.DWORD),('size',ctypes.c_uint64),('state',w.DWORD),('prot',w.DWORD),('type',w.DWORD),('pad2',w.DWORD)]
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    if not a or a>=0x800000000000 or not k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)):return b'\0'*n
    return b.raw
q=lambda a:struct.unpack('<Q',rd(a,8))[0]
mods=(ctypes.c_void_p*4)();need=w.DWORD();ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3);base=imagemap.loaded(pid, mods[0])
vt=struct.pack('<Q',base+0x3dd8cc8);addr=0;found=[];m=MBI()
while addr<0x7fffffff0000:
    if not k.VirtualQueryEx(h,ctypes.c_void_p(addr),ctypes.byref(m),ctypes.sizeof(m)):break
    if m.state==0x1000 and m.type==0x20000 and m.prot in (0x04,) and m.size<=0x40000000:
        for off in range(0,m.size,0x400000):
            n=min(0x400000,m.size-off);b=rd(m.base+off,n);i=b.find(vt)
            while i>=0:
                if i%16==0:found.append(m.base+off+i)
                i=b.find(vt,i+8)
    addr=m.base+m.size
def cstr(p):
    s=rd(p,64).split(b'\0')[0];return s.decode('latin1') if s and all(32<=c<127 for c in s) else ''
print('found',len(found))
for e in found:
    rec=q(e+0x330);loc=rd(rec+0x20,4).hex() if rec else '-';hsh=struct.unpack('<I',rd(rec+0xc8,4))[0] if rec else 0
    par=q(e+0x70);pv=q(par)-base if par else 0;mv=q(e+0xb0);hl=cstr(q(mv+0xb0)) if mv else ''
    pos=struct.unpack('<3d',rd(e+0xc8,24));fl=q(e+0x88)
    print(f'{e:#x} flags {fl:#x} rec {rec:#x} +20 {loc} hash {hsh} parent {par:#x} (vt+{pv:#x}) helper {hl!r} pos ({pos[0]:.2f},{pos[1]:.2f},{pos[2]:.2f})')
