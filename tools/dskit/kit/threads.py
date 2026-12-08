"""Native Windows: every thread of OUR process, suspended briefly: RIP and the code addresses found on the top of its
stack (module+offset), for threads whose RIP or stack touch the named modules. Usage: threads.py PID [MODSUBSTR...]"""
import ctypes,ctypes.wintypes as w,struct,sys
k=ctypes.WinDLL('kernel32',use_last_error=True);ps=ctypes.WinDLL('psapi')
pid=int(sys.argv[1]);want=[s.lower() for s in sys.argv[2:]] or ['ds.exe','mod','d3dcompiler','avrt']
h=k.OpenProcess(0x0410|0x0008,False,pid)
mods=(ctypes.c_void_p*1024)();need=w.DWORD();ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3)
class MI(ctypes.Structure):_fields_=[('base',ctypes.c_void_p),('size',w.DWORD),('entry',ctypes.c_void_p)]
ranges=[]
for i in range(need.value//8):
    m=mods[i];nm=ctypes.create_unicode_buffer(260);ps.GetModuleBaseNameW(h,ctypes.c_void_p(m),nm,260);mi=MI();ps.GetModuleInformation(h,ctypes.c_void_p(m),ctypes.byref(mi),ctypes.sizeof(mi))
    ranges.append((m,m+mi.size,nm.value))
def where(a):
    for b,e,n in ranges:
        if b<=a<e:return n,a-b
    return None
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t();k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g));return b.raw[:g.value]
class TE(ctypes.Structure):_fields_=[('size',w.DWORD),('usage',w.DWORD),('tid',w.DWORD),('owner',w.DWORD),('base',ctypes.c_long),('delta',ctypes.c_long),('flags',w.DWORD)]
snap=k.CreateToolhelp32Snapshot(4,0);te=TE();te.size=ctypes.sizeof(te);ok=k.Thread32First(snap,ctypes.byref(te));tids=[]
while ok:
    if te.owner==pid:tids.append(te.tid)
    ok=k.Thread32Next(snap,ctypes.byref(te))
buf=ctypes.create_string_buffer(1232+16);
off=(16-ctypes.addressof(buf)%16)%16
for t in tids:
    th=k.OpenThread(0x0002|0x0008|0x0040,False,t)
    if not th:continue
    k.SuspendThread(th)
    ctx=(ctypes.c_char*1232).from_buffer(buf,off);struct.pack_into('<I',buf,off+0x30,0x100003)
    okc=k.GetThreadContext(th,ctypes.byref(ctx))
    rip=struct.unpack_from('<Q',buf,off+0xf8)[0];rsp=struct.unpack_from('<Q',buf,off+0x98)[0]
    stack=rd(rsp,0x1800) if okc else b''
    k.ResumeThread(th);k.CloseHandle(th)
    frames=[]
    for o in range(0,len(stack)-7,8):
        v=struct.unpack_from('<Q',stack,o)[0];x=where(v)
        if x and x[0].lower().endswith(('.exe','.dll')) and x[0].lower()!='ntdll.dll':frames.append(f'{x[0]}+{x[1]:#x}')
    r=where(rip);rs=f'{r[0]}+{r[1]:#x}' if r else hex(rip)
    text=' '.join([rs]+frames[:14])
    if any(wn in text.lower() for wn in want):print(t,text)
    if str(t) in want:print('ALL',' '.join([rs]+frames[:60]))
