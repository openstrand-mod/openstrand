"""Native Windows, read-only: state byte (+2c) of art part 20 in the body's 52-part ArtPartsData. Usage: part20.py PID BODY"""
import ctypes,ctypes.wintypes as w,struct,sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');ps=ctypes.WinDLL('psapi');pid=int(sys.argv[1]);e=int(sys.argv[2],16);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t();k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g));return b.raw
q=lambda a:struct.unpack('<Q',rd(a,8))[0]
mods=(ctypes.c_void_p*4)();need=w.DWORD();ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3);base=imagemap.loaded(pid, mods[0])
n=struct.unpack('<I',rd(e+0x90,4))[0];arr=q(e+0x98)
for i in range(n):
    c=q(arr+8*i)
    if q(c)-base==0x3cf2b18 and struct.unpack('<I',rd(c+0x100,4))[0]==52:
        p=q(q(c+0x108)+8*20);print(hex(rd(p+0x2c,1)[0]));break
