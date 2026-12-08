import ctypes,struct,sys
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b''
base=int(sys.argv[2],16);size=int(sys.argv[3],16);vals=[int(v,16) for v in sys.argv[4:]]
blob=rd(base,size)
for v in vals:
    for w,fmt in ((8,'<Q'),(4,'<I')):
        if v>=1<<32 and w==4:continue
        pat=struct.pack(fmt,v);i=blob.find(pat)
        while i>=0:
            if i%4==0:print(hex(v),'at +%#x'%i,w)
            i=blob.find(pat,i+1)
