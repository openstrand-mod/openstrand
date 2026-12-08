"""Native Windows, read-only: dump an entity's art-part objects (entity+180 -> +100 count, +108 array). Usage: parts.py PID ENTITY [SIZE]"""
import ctypes,struct,sys
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);e=int(sys.argv[2],16);size=int(sys.argv[3],16) if len(sys.argv)>3 else 0x80
h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t();k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g));return b.raw
q=lambda a:struct.unpack('<Q',rd(a,8))[0]
ap=q(e+0x180);n=struct.unpack('<I',rd(ap+0x100,4))[0];arr=q(ap+0x108)
for i in range(n):
    p=q(arr+8*i);print(i,hex(p),rd(p,size).hex())
