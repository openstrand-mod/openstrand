"""Native Windows, read-only: dump the facial-rig components (ArtPartsData entity+180 -> +70) of two entities side by
side, 0x100 bytes, marking qwords that differ. Usage: facial.py PID E F"""
import ctypes,struct,sys
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);E=int(sys.argv[2],16);F=int(sys.argv[3],16);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if a and k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b'\0'*n
q=lambda a:struct.unpack('<Q',rd(a,8))[0]
for slot,name in ((0x70,'facial'),(0x60,'cover'),(0x68,'coveranim')):
    a=q(q(E+0x180)+slot);b=q(q(F+0x180)+slot);A=rd(a,0x100);B=rd(b,0x100)
    print('==',name,hex(a),hex(b))
    for o in range(0,0x100,8):
        x=struct.unpack_from('<Q',A,o)[0];y=struct.unpack_from('<Q',B,o)[0]
        if x!=y: print(f'  +{o:03x} {x:016x} {y:016x}')
