import ctypes,ctypes.wintypes as w,sys
k=ctypes.WinDLL('kernel32');ps=ctypes.WinDLL('psapi');h=k.OpenProcess(0x0410,False,int(sys.argv[1]))
mods=(ctypes.c_void_p*2048)();need=w.DWORD();ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3)
name=ctypes.create_unicode_buffer(260)
for m in mods[:need.value//8]:
    ps.GetModuleBaseNameW(h,ctypes.c_void_p(m),name,260)
    if name.value.lower()==sys.argv[2].lower():print(hex(m))
