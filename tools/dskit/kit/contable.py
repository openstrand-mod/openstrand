"""Native Windows, read-only: every construction record in the construction manager (global 7bf4960): records are
0x710 apart; a record starts with a pointer into the image and has id +18 (u32), type +1c, category +1d, state +1e,
position +28 (3 f64). Usage: contable.py PID"""
import ctypes,ctypes.wintypes as w,struct,sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');ps=ctypes.WinDLL('psapi');pid=int(sys.argv[1]);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b''
mods=(ctypes.c_void_p*1024)();need=w.DWORD();ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3);base=imagemap.loaded(pid, mods[0])
mgr=struct.unpack('<Q',rd(base+0x7bf4960,8))[0];blob=rd(mgr,0x570000);print('manager',hex(mgr),'read',hex(len(blob)))
vt=base+0x3ddd290;found=[]
# From the table's phase, record by record: on the Xbox app's copy two image pointers alone do not tell a record
for o in range(0x4d5bd8%0x710,len(blob)-0x710,0x710):
    q0,q1,q2=struct.unpack_from('<QQQ',blob,o)
    if imagemap.class_pair(base,q0,q2):   # +8 holds a pointer once the structure menu was opened
        rid,=struct.unpack_from('<I',blob,o+0x18);ty,cat,st=blob[o+0x1c],blob[o+0x1d],blob[o+0x1e];x,y,z=struct.unpack_from('<ddd',blob,o+0x28)
        found.append((o,rid,ty,cat,st,x,y,z,q0-base,blob[o+0x90:o+0x9a].hex(),struct.unpack_from('<Q',blob,o+0x348)[0],struct.unpack_from('<f',blob,o+0xc0)[0],struct.unpack_from('<I',blob,o+0x6c)[0]))
print('records with the vtable',len(found))
offs=[f[0] for f in found];print('first',hex(offs[0]) if offs else '-','last',hex(offs[-1]) if offs else '-','strides',sorted({b-a for a,b in zip(offs,offs[1:])})[:6])
for f in found:
    if f[1]: print(f'mgr+{f[0]:x} vt {f[8]:x} id {f[1]} type {f[2]} cat {f[3]} state {f[4]} at {f[5]:.1f},{f[6]:.1f},{f[7]:.1f} flags {f[9]} effect {f[10]:x} durability {f[11]:.0f} level {f[12]}')
import collections
print('by vtable:',dict(collections.Counter(hex(f[8]) for f in found)))
