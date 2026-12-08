"""Native Windows, read-only: ArtPartsData components (entity+180) of E and F, 0x180 bytes, differing qwords."""
import ctypes,struct,sys
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);E=int(sys.argv[2],16);F=int(sys.argv[3],16);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if a and k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b'\0'*n
q=lambda a:struct.unpack('<Q',rd(a,8))[0]
a=q(E+0x180);b=q(F+0x180);A=rd(a,0x180);B=rd(b,0x180);print('E',hex(a),'F',hex(b))
for o in range(0,0x180,8):
    x=struct.unpack_from('<Q',A,o)[0];y=struct.unpack_from('<Q',B,o)[0]
    print(f'  +{o:03x} {x:016x} {y:016x}'+('' if x==y else '  *'))

