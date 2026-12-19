"""Native Windows, read-only: walk an entity's child list (+78 first, +80 next): vtable rva, flags, position."""
import ctypes,ctypes.wintypes as w,struct,sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');ps=ctypes.WinDLL('psapi');pid=int(sys.argv[1]);e=int(sys.argv[2],16);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t();k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g));return b.raw
q=lambda a:struct.unpack('<Q',rd(a,8))[0]
mods=(ctypes.c_void_p*4)();need=w.DWORD();ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3);base=imagemap.loaded(pid, mods[0])
def show(x,depth):
    pos=struct.unpack('<3d',rd(x+0xc8,24));print('  '*depth+f'{x:#x} vt={q(x)-base:#x} flags={q(x+0x88):#x} pos=({pos[0]:.2f},{pos[1]:.2f},{pos[2]:.2f})')
    c=q(x+0x78);n=0
    while c and n<32 and depth<3: show(c,depth+1);c=q(c+0x80);n+=1
show(e,0)
