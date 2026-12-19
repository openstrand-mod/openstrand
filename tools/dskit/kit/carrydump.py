"""Native Windows, read-only: the porter's carrier slots, stacks and records. Usage: carrydump.py PID BASE PORTER"""
import ctypes,struct,sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);B=imagemap.loaded(pid, int(sys.argv[2], 16));P=int(sys.argv[3],16);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b''
q=lambda a:struct.unpack('<Q',rd(a,8))[0] if len(rd(a,8))==8 else 0
i32=lambda a:struct.unpack('<i',rd(a,4))[0]
mgr=q(B+0x7bf4968); comp=q(P+0x54d0); car=q(comp+0x50)
print('manager',hex(mgr),'component',hex(comp),'carrier',hex(car),'carrier id +38',i32(car+0x38))
n=i32(car+0x10); arr=q(car+0x18)
for i in range(min(n,48)):
    sl=q(arr+8*i); t=rd(sl+1,1)[0]; sc=i32(sl+0x18); sa=q(sl+0x20)
    if sc<=0: continue
    print(f' slot {i} @{sl:#x} type {t} stacks {sc} slot+28 {q(sl+0x28):#x} vol {i32(sl+4)} cnt {i32(sl+0xc)}')
    for c in range(min(sc,16)):
        st=q(sa+8*c); m=i32(st+0x10); ia=q(st+0x18)
        for l in range(min(m,32)):
            r=q(ia+8*l); idx=(r-mgr-0x20)/0x240 if mgr else -1
            print(f'   col {c} lvl {l} rec {r:#x} idx {idx:.2f} +90 {q(r+0x90):#x} +84 {i32(r+0x84)} hash {struct.unpack("<I",rd(r+0xc8,4))[0]:#x} +204 {struct.unpack("<I",rd(r+0x204,4))[0]:#x}')
