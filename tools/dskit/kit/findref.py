"""Native Windows, read-only: scan committed private read-write memory for 8-byte values.
Usage: findref.py PID VALUE_HEX... (prints address of each aligned hit, max 200)"""
import ctypes,ctypes.wintypes as w,struct,sys
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);vals={int(v,16) for v in sys.argv[2:]};h=k.OpenProcess(0x0410,False,pid)
class MBI(ctypes.Structure):_fields_=[('base',ctypes.c_void_p),('abase',ctypes.c_void_p),('aprot',w.DWORD),('pid',w.WORD),('size',ctypes.c_size_t),('state',w.DWORD),('prot',w.DWORD),('type',w.DWORD)]
pats={v:struct.pack('<Q',v) for v in vals};a=0x10000;hits=0
while a<1<<47 and hits<200:
    m=MBI()
    if not k.VirtualQueryEx(h,ctypes.c_void_p(a),ctypes.byref(m),ctypes.sizeof(m)):break
    base=m.base or 0;size=m.size
    if m.state==0x1000 and m.type==0x20000 and m.prot in (0x04,0x40):
        off=0
        while off<size:
            n=min(1<<24,size-off);b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
            if k.ReadProcessMemory(h,ctypes.c_void_p(base+off),b,n,ctypes.byref(g)):
                raw=b.raw[:g.value]
                for v,p in pats.items():
                    i=raw.find(p)
                    while i>=0:
                        if i%8==0:print(hex(v),hex(base+off+i));hits+=1
                        i=raw.find(p,i+1)
            off+=n
    a=base+size
