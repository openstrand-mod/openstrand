"""Native Windows, read-only: list an entity's components (+90 count, +98 array): address, vtable rva, +30/+38/+40 qwords."""
import ctypes,ctypes.wintypes as w,struct,sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');ps=ctypes.WinDLL('psapi');pid=int(sys.argv[1]);e=int(sys.argv[2],16);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if a and k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b'\0'*n
q=lambda a:struct.unpack('<Q',rd(a,8))[0]
mods=(ctypes.c_void_p*4)();need=w.DWORD();ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3);base=imagemap.loaded(pid, mods[0])
n=struct.unpack('<I',rd(e+0x90,4))[0];arr=q(e+0x98)
for i in range(min(n,512)):
    c=q(arr+8*i);v=q(c)
    print(hex(c),hex(v-base),hex(q(c+0x30)),hex(q(c+0x38)),hex(q(c+0x40)))
