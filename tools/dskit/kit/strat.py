import ctypes,struct,sys,re
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if a and k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b''
a=int(sys.argv[2],16);blob=rd(a,0x100)
for o in range(0,len(blob)//8*8,8):
    v=struct.unpack_from('<Q',blob,o)[0]
    if 0x10000<v<1<<47:
        s=rd(v,80).split(b'\0')[0]
        if re.fullmatch(rb'[ -~]{3,}',s or b'-'):print(hex(o),'->',s[:70].decode())
