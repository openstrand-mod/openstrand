"""Native Windows, read-only: for each entity address: position, flags, resource name (via +58 -> +30 string)."""
import ctypes,struct,sys,re
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if a and k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b''
q=lambda a:struct.unpack('<Q',(rd(a,8) or b'\0'*8))[0]
for tok in open(sys.argv[2]).read().split():
    e=int(tok,16);pos=struct.unpack('<3d',rd(e+0xc8,24) or b'\0'*24);f=q(e+0x88);r=q(e+0x58);name=''
    for cand in (q(r+0x30),q(q(r)+0x30) if r else 0):
        s=rd(cand,96).split(b'\0')[0]
        if re.fullmatch(rb'[ -~]{4,}',s or b'-'):name=s.decode();break
    print(tok,'%.1f %.1f %.1f'%pos,hex(f),name)
