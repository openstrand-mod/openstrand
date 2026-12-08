import ctypes,ctypes.wintypes as w,sys,struct
pid=int(sys.argv[1]);off=int(sys.argv[2],16)
k=ctypes.WinDLL('kernel32',use_last_error=True);ps=ctypes.WinDLL('psapi')
h=k.OpenProcess(0x0400|0x0010,False,pid)
mods=(ctypes.c_void_p*1024)();need=w.DWORD()
ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3)
name=ctypes.create_unicode_buffer(260)
for m in mods[:need.value//8]:
    ps.GetModuleBaseNameW(h,ctypes.c_void_p(m),name,260)
    if name.value.lower()=='mod.dll':
        buf=ctypes.create_string_buffer(160);n=ctypes.c_size_t()
        k.ReadProcessMemory(h,ctypes.c_void_p(m+off),buf,160,ctypes.byref(n))
        q=struct.unpack('<20Q',buf.raw)
        print(hex(m),[hex(x) for x in q])
