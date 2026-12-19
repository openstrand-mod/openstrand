"""Native Windows, read-only: find f64 (x,y) pairs within TOL of X,Y in private committed memory. For each hit,
report the address and, as an entity guess, the qword at hit-0xc8 (vtable rva when inside the image).
Usage: findpos.py PID X Y [TOL]"""
import ctypes,ctypes.wintypes as w,struct,sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');ps=ctypes.WinDLL('psapi')
pid=int(sys.argv[1]);X=float(sys.argv[2]);Y=float(sys.argv[3]);tol=float(sys.argv[4]) if len(sys.argv)>4 else .02
h=k.OpenProcess(0x0410,False,pid)
mods=(ctypes.c_void_p*1024)();need=w.DWORD();ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3);base=imagemap.loaded(pid, mods[0])
class MBI(ctypes.Structure):_fields_=[('Base',ctypes.c_uint64),('Alloc',ctypes.c_uint64),('AP',w.DWORD),('pad',w.DWORD),('Size',ctypes.c_uint64),('State',w.DWORD),('Protect',w.DWORD),('Type',w.DWORD),('pad2',w.DWORD)]
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b''
import array
pats=sorted({struct.pack('<d',v)[5:] for v in (X-tol,X,X+tol)});addr=0;m=MBI();hits=0
while k.VirtualQueryEx(h,ctypes.c_void_p(addr),ctypes.byref(m),ctypes.sizeof(m)) and addr<0x7fffffffffff:
    if m.State==0x1000 and m.Type==0x20000 and m.Protect in (4,0x40) and m.Size<1<<31:
        for off in range(0,m.Size,1<<24):
            n=min(1<<24,m.Size-off);buf=rd(m.Base+off,n)
            for lo in pats:
             i=buf.find(lo,5)
             while i!=-1:
                j=i-5
                if j%8==0 and j+16<=len(buf):
                    x,y=struct.unpack_from('<dd',buf,j)
                    if abs(x-X)<tol and abs(y-Y)<tol:
                        a=m.Base+off+j;vt=struct.unpack('<Q',rd(a-0xc8,8) or b'\0'*8)[0]
                        vr=hex(vt-base) if base<=vt<base+0x10000000 else '-'
                        z=struct.unpack('<d',rd(a+16,8) or b'\0'*8)[0]
                        print(hex(a),f'{x:.3f},{y:.3f},{z:.3f}','entity? vt',vr);hits+=1
                i=buf.find(lo,i+1)
    addr=m.Base+m.Size
print('hits',hits,'base',hex(base))
