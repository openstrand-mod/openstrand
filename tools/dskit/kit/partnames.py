"""Native Windows, read-only: for each art part of an entity, follow the qwords of the part object one level and print any
ASCII strings found (part/resource names). Usage: partnames.py PID ENTITY"""
import ctypes,struct,sys,re
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);e=int(sys.argv[2],16);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b''
q=lambda a:struct.unpack('<Q',(rd(a,8) or b'\0'*8))[0]
ap=q(e+0x180);n=struct.unpack('<I',rd(ap+0x100,4))[0];arr=q(ap+0x108)
for i in range(n):
    p=q(arr+8*i);body=rd(p,0x80);names=set()
    for (v,) in struct.iter_unpack('<Q',body):
        if 0x10000<v<1<<47:
            blob=rd(v,0x100)
            for m in re.findall(rb'[a-z][a-z0-9_/]{6,80}',blob): names.add(m.decode())
            for (w,) in struct.iter_unpack('<Q',blob[:0x80]):
                if 0x10000<w<1<<47:
                    for m in re.findall(rb'[a-z][a-z0-9_/]{6,80}',rd(w,0x80)): names.add(m.decode())
    print(i,body[0x2c],sorted(names)[:4])
