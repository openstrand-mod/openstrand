"""Native Windows, read-only: dump DSBaggage2 records whose item hash (+c8) is HASH. Usage: recdump.py PID HASH"""
import ctypes,struct,sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);want=int(sys.argv[2],16);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if a and k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b''
psapi=ctypes.WinDLL('psapi');mods=(ctypes.c_void_p*1024)();need=ctypes.c_ulong()
psapi.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3);base=imagemap.loaded(pid, mods[0])
mgr=struct.unpack('<Q',rd(base+0x7bf4968,8))[0];print('base',hex(base),'manager',hex(mgr))
CARGO_RECORDS=0x1e98   # the table's size (fill loop cmp rdx,0x1e98); not 511
blk=rd(mgr+0x20,CARGO_RECORDS*0x240)
for i in range(len(blk)//0x240):
    r=blk[i*0x240:(i+1)*0x240]
    if struct.unpack_from('<I',r,0xc8)[0]!=want or not struct.unpack_from('<Q',r,0x28)[0]:continue
    print('== record index',i,'addr',hex(mgr+0x20+i*0x240))
    for o in range(0,0x240,8):
        q=struct.unpack_from('<Q',r,o)[0]
        if q:print(f'+{o:03x} {q:016x} u32={struct.unpack_from("<I",r,o)[0]:#x},{struct.unpack_from("<I",r,o+4)[0]:#x}')
