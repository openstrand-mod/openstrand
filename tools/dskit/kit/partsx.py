"""Native Windows, read-only: art-part objects of two ArtPartsData components A and B (+100 count, +108 array), side by
side (0x40 bytes each), only where they differ. Usage: partsx.py PID A B"""
import ctypes,struct,sys
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);A=int(sys.argv[2],16);B=int(sys.argv[3],16);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t();k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g));return b.raw
q=lambda a:struct.unpack('<Q',rd(a,8))[0]
def parts(c):
    n=struct.unpack('<I',rd(c+0x100,4))[0];arr=q(c+0x108);return [rd(q(arr+8*i),0x40) for i in range(n)]
pa,pb=parts(A),parts(B);print('counts',len(pa),len(pb))
for i,(x,y) in enumerate(zip(pa,pb)):
    d=[o for o in range(0,0x40,4) if x[o:o+4]!=y[o:o+4] and o not in (0x18,0x38,0x3c)]
    if d and 0x10 in d: print(i,'A+10',x[0x10:0x18].hex(),'B+10',y[0x10:0x18].hex(),'A+30',x[0x30:0x38].hex(),'B+30',y[0x30:0x38].hex())
