"""Native Windows, read-only: an entity's model resource helpers (+b8 model, +30 resource, resource +40 array).
Prints the array header and any printable names reachable from each element (scanning element +0..+0x60 for string pointers).
Usage: helpers.py PID ENTITY_HEX"""
import ctypes,ctypes.wintypes as w,struct,sys
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);e=int(sys.argv[2],16);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    if not a or a>=0x800000000000 or not k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)):return b'\0'*n
    return b.raw
q=lambda a:struct.unpack('<Q',rd(a,8))[0]
def cstr(p):
    s=rd(p,64).split(b'\0')[0];return s.decode('latin1') if len(s)>=3 and all(32<=c<127 for c in s) else ''
model=q(e+0xb8);res=q(model+0x30)
print(f'model {model:#x} resource {res:#x}')
for off in range(0x18,0x58,8):print(f'  res+{off:#x} = {q(res+off):#x}')
for arrOff in (0x20,0x40):
    cnt=struct.unpack('<I',rd(res+arrOff,4))[0];data=q(res+arrOff+8)
    print(f'array at +{arrOff:#x}: count {cnt} data {data:#x}')
    for i in range(min(cnt,200)):
        el=q(data+8*i);names=[]
        for o in range(0,0x80,8):
            s=cstr(q(el+o))
            if s:names.append(f'+{o:x}:{s}')
        if names:print(f'   [{i}] {el:#x} '+' '.join(names[:3]))
