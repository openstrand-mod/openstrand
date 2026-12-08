"""Native Windows, read-only: enabled-part masks (+2c bit 0) of the ArtPartsData at entity+180 for each entity given.
Usage: partmask.py PID ENTITY_HEX [ENTITY_HEX...]"""
import ctypes,struct,sys
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    if not a or a>=0x800000000000 or not k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)):return b'\0'*n
    return b.raw
q=lambda a:struct.unpack('<Q',rd(a,8))[0]
for a in sys.argv[2:]:
    e=int(a,16);c=q(e+0x180);n=struct.unpack('<I',rd(c+0x100,4))[0];arr=q(c+0x108);bits=''
    states=[rd(q(arr+8*i)+0x2c,1)[0] for i in range(min(n,128))]
    print(f'{e:#x} parts {n} enabled '+''.join('1' if s&1 else '0' for s in states)+'  states '+' '.join(f'{s:02x}' for s in states))
