"""Native Windows, read-only (query+VM_READ): qword dump. Usage: memread.py PID ADDR SIZE [ADDR SIZE...]"""
import ctypes,ctypes.wintypes as w,sys,struct
k=ctypes.WinDLL('kernel32',use_last_error=True);pid=int(sys.argv[1]);h=k.OpenProcess(0x0400|0x0010,False,pid)
a=sys.argv[2:]
for i in range(0,len(a),2):
    addr=int(a[i],16);size=int(a[i+1],16);buf=ctypes.create_string_buffer(size);n=ctypes.c_size_t()
    ok=k.ReadProcessMemory(h,ctypes.c_void_p(addr),buf,size,ctypes.byref(n))
    print('==',hex(addr),'ok' if ok else 'FAIL')
    for o in range(0,n.value,8):
        q=struct.unpack_from('<Q',buf.raw,o)[0];d=struct.unpack_from('<d',buf.raw,o)[0];f=struct.unpack_from('<ff',buf.raw,o)
        print(f'+{o:03x} {q:016x}  d={d:.6g}  f={f[0]:.5g},{f[1]:.5g}')
