"""Native Windows, read-only: dump construction manager records around an offset. Usage: conrec.py PID MGR FIRST STRIDE COUNT"""
import ctypes,struct,sys
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b''
mgr,first,stride,count=(int(v,16) for v in sys.argv[2:6])
for i in range(count):
    a=mgr+first+i*stride;b=rd(a-0x20,0x80)
    t=b[0x20];x,y,z=struct.unpack_from('<ddd',b,0x28)
    print(f'rec {i} mgr+{first+i*stride:x} pre:',b[0:0x20].hex(),'type',t,'b1..7',b[0x21:0x28].hex(),f'pos {x:.3f},{y:.3f},{z:.3f}','after',b[0x40:0x80].hex()[:64])
