"""Native Windows, read-only: the porter's attached children with type names (MSVC RTTI), resource, mover, helper.
Usage: gear.py PID ENTITY_HEX [DEPTH]"""
import ctypes,ctypes.wintypes as w,struct,sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');ps=ctypes.WinDLL('psapi');pid=int(sys.argv[1]);root=int(sys.argv[2],16);maxd=int(sys.argv[3]) if len(sys.argv)>3 else 3
h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    if not a or not k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)): return b'\0'*n
    return b.raw
q=lambda a:struct.unpack('<Q',rd(a,8))[0]
d=lambda a:struct.unpack('<I',rd(a,4))[0]
mods=(ctypes.c_void_p*4)();need=w.DWORD();ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3);base=imagemap.loaded(pid, mods[0])
cache={}
def tname(obj):
    vt=q(obj)
    if not vt: return '-'
    if vt in cache: return cache[vt]
    col=q(vt-8);n='?'
    if col and d(col)==1:
        td=base+d(col+12);s=rd(td+16,120).split(b'\0')[0].decode('latin1');n=s.replace('.?AV','').replace('@@','')
    cache[vt]=f'{n}(vt+{vt-base:#x})';return cache[vt]
def cstr(p):
    s=rd(p,96).split(b'\0')[0]
    return s.decode('latin1') if s and all(32<=c<127 for c in s) else ''
def helper(m):
    # look for a string pointer in the mover between +0x90 and +0xd0
    out=[]
    for o in range(0x90,0xd8,8):
        p=q(m+o);s=cstr(p)
        if len(s)>=3: out.append(f'+{o:x}={s!r}')
    return ' '.join(out)
def show(x,depth):
    res=q(x+0x58);mv=q(x+0xb0);pos=struct.unpack('<3d',rd(x+0xc8,24))
    line='  '*depth+f'{x:#x} {tname(x)} flags={q(x+0x88):#x} res={res:#x} {tname(res) if res else ""}'
    if mv: line+=f' mover={tname(mv)} {helper(mv)}'
    line+=f' pos=({pos[0]:.2f},{pos[1]:.2f},{pos[2]:.2f})'
    print(line,flush=True)
    c=q(x+0x78);n=0
    while c and n<64 and depth<maxd: show(c,depth+1);c=q(c+0x80);n+=1
show(root,0)
