"""Native Windows, read-only: the per-area lists of online sync objects (manager candidates 7c1abf0 / 7c19940 / 7c1cb10,
map at +0x1e8: 24-byte entries with the value at +0x10; a value has three lists at +8/+0x10, +0x18/+0x20, +0x28/+0x30;
an element has its id string at +8, type at +0x10, state at +0x11: 0 Downloaded 1 Activating 2 Activated 3 Zombie 4 Fail
5 AlwaysFail 6 Removed). Usage: syncobj.py PID [IDTEXT | ALL (letter/type/state table) | ALLIDS (list, id, type, state)]"""
import ctypes,ctypes.wintypes as w,struct,sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');ps=ctypes.WinDLL('psapi');pid=int(sys.argv[1]);h=k.OpenProcess(0x0410,False,pid)
k.ReadProcessMemory.argtypes=[w.HANDLE,ctypes.c_void_p,ctypes.c_void_p,ctypes.c_size_t,ctypes.POINTER(ctypes.c_size_t)]
mods=(ctypes.c_void_p*4)();need=w.DWORD();ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3);B=imagemap.loaded(pid, mods[0])
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw if a and k.ReadProcessMemory(h,a,b,n,ctypes.byref(g)) and g.value==n else None
def q(a):
    b=rd(a,8);return struct.unpack('<Q',b)[0] if b else 0
def s(p):
    hd=rd(p-8,4) if p else None
    if not hd:return None
    n=struct.unpack('<I',hd)[0]
    return (rd(p,n) or b'').decode('latin1') if 0<n<200 else ''
for g in (0x7c1abf0,0x7c19940,0x7c1cb10):
    mgr=q(B+g);print('global %x -> %x'%(g,mgr))
    if not mgr:continue
    head=rd(mgr+0x1e8,0x18)
    if not head:continue
    table,cnt,cap=struct.unpack('<QII',head[:16]);print(' map table %x count %d cap %d'%(table,cnt,cap))
    if not table or cap>4096:continue
    for i in range(cap):
        e=rd(table+24*i,24)
        if not e:break
        hsh,key,val=struct.unpack('<IIQQ',e)[0],struct.unpack('<IIQQ',e)[2],struct.unpack('<IIQQ',e)[3]
        if not hsh or not val:continue
        v=rd(val,0x38)
        if not v:continue
        print('  entry',i,'hash %x key %x'%(hsh,key),'lists',[struct.unpack_from('<I',v,o)[0] for o in (8,0x18,0x28)])
        for li,(co,ao) in enumerate(((8,0x10),(0x18,0x20),(0x28,0x30))):
            n=struct.unpack_from('<I',v,co)[0];arr=struct.unpack_from('<Q',v,ao)[0]
            for j in range(min(n,400)):
                el=q(arr+8*j);name=s(q(el+8))
                if name is None:continue
                if len(sys.argv)>2 and sys.argv[2]=='ALLIDS':
                    b=rd(el,0x18);print('   I',li,repr(name),b[0x10],b[0x11]);continue
                if len(sys.argv)>2 and sys.argv[2]=='ALL':
                    b=rd(el,0x18);print('   T',hex(key),li,name[:1],len(name),b[0x10],b[0x11]);continue
                if len(sys.argv)>2 and sys.argv[2] not in name and j>2:continue
                body=rd(el,0x120)
                print('   list',li,j,'%x'%el,repr(name),body.hex() if body and (len(sys.argv)>2 and sys.argv[2] in name or j<2) else '')
