"""Native Windows, read-only: the game's online/login state. Usage: online.py PID"""
import ctypes,ctypes.wintypes as w,sys,struct
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32',use_last_error=True);ps=ctypes.WinDLL('psapi');pid=int(sys.argv[1]);h=k.OpenProcess(0x0410,False,pid)
k.ReadProcessMemory.argtypes=[w.HANDLE,ctypes.c_void_p,ctypes.c_void_p,ctypes.c_size_t,ctypes.POINTER(ctypes.c_size_t)]
mods=(ctypes.c_void_p*4)();need=w.DWORD();ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3);B=imagemap.loaded(pid, mods[0])
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw if k.ReadProcessMemory(h,a,b,n,ctypes.byref(g)) and g.value==n else None
def q(a):
    b=rd(a,8);return struct.unpack('<Q',b)[0] if b else 0
def s(p):
    if not p:return None
    hd=rd(p-8,8)
    if not hd:return None
    n=struct.unpack('<I',hd[:4])[0]
    return (rd(p,min(n,200)) or b'').decode('latin1') if n<4096 else '?'
print("base",hex(B or 0))
m=q(B+0x7c192f0);print('online mgr',hex(m))
if m:
    b=rd(m,0xb0);print(' +58..5b',b[0x58:0x5c].hex(),'state40',b[0x40],'a8',b[0xa8])
    for o in (0x8,0x10,0x20,0x28,0x48,0x50,0x98,0xa0):print('  str+%x'%o,repr(s(struct.unpack_from('<Q',b,o)[0])))
t=q(B+0x7c16740);print('login task',hex(t))
if t:
    b=rd(t,0x780);print(' task state +8',struct.unpack_from('<I',b,8)[0],'sub +38',b[0x38],'+290',b[0x290],'err +2a8',hex(struct.unpack_from('<I',b,0x2a8)[0]),'+2f0',struct.unpack_from('<II',b,0x2f0),'+308',b[0x308],'+309',b[0x309],'+30c',struct.unpack_from('<I',b,0x30c)[0],'+318',hex(struct.unpack_from('<Q',b,0x318)[0]),'+320',hex(struct.unpack_from('<Q',b,0x320)[0]),'ticketlen',struct.unpack_from('<I',b,0x760)[0])
    print(' head',b[:0x60].hex())
t2=q(B+0x7c141e0);print('task 7c141e0',hex(t2))
if t2:
    b=rd(t2,0x100);print(' state +8',struct.unpack_from('<I',b,8)[0],'+e0',struct.unpack_from('<I',b,0xe0)[0]);print(' head',b[:0x40].hex())
sv=q(B+0x7c1ea48);print('svc map',hex(sv))
if sv:
    tb=q(sv+0x38);cap=struct.unpack('<I',rd(sv+0x44,4))[0];print(' table',hex(tb),'cap',cap)
    if tb and 0<cap<=4096:
        for i in range(cap):
            e=rd(tb+24*i,24)
            if not e:break
            hsh,key,val=struct.unpack('<IxxxxQQ',e)
            if hsh:
                vb=rd(val,0x30) if val else None
                print('  entry',i,hex(hsh),repr(s(key)),hex(val),'val+20',vb[0x20] if vb else None,'head',vb.hex() if vb else None)
