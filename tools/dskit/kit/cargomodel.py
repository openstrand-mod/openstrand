"""Native Windows, read-only: cargo config (*(*(base+7bf4968)+8)), its EntityResource (+180) and ModelResources array
(+198 count?, +1a0 data?), and for every DSBaggage2Entity under ROOT (depth 4): model resource and its index, mover helper.
Usage: cargomodel.py PID ROOT_HEX"""
import ctypes,ctypes.wintypes as w,struct,sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');ps=ctypes.WinDLL('psapi');pid=int(sys.argv[1]);root=int(sys.argv[2],16)
h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    if not a or a>=0x800000000000 or not k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)):return b'\0'*n
    return b.raw
q=lambda a:struct.unpack('<Q',rd(a,8))[0];d=lambda a:struct.unpack('<I',rd(a,4))[0]
mods=(ctypes.c_void_p*4)();need=w.DWORD();ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3);base=imagemap.loaded(pid, mods[0])
mgr=q(base+0x7bf4968);cfg=q(mgr+8)
print(f'manager {mgr:#x} config {cfg:#x} cfg.vt {q(cfg)-base:#x} EntityResource {q(cfg+0x180):#x}')
for o in (0x190,0x198,0x1a0,0x1a8):print(f'  cfg+{o:#x} = {q(cfg+o):#x}')
cnt=d(cfg+0x198);arr=q(cfg+0x1a0);models=[q(arr+8*i) for i in range(min(cnt,128))]
print('ModelResources count',cnt,'array',hex(arr),'first',[hex(m) for m in models[:6]])
def cstr(p):
    s=rd(p,64).split(b'\0')[0];return s.decode('latin1') if s and all(32<=c<127 for c in s) else ''
def walk(e,depth):
    vt=q(e)-base
    if vt==0x3dd8cc8:
        model=q(e+0xb8);mres=q(model+0x30);idx=models.index(mres) if mres in models else -1
        mv=q(e+0xb0);hl=cstr(q(mv+0xb0)) if mv else ''
        rec=q(e+0x330);loc=rd(rec+0x20,4) if rec else b''
        print('  '*depth+f'cargo {e:#x} parent {q(e+0x70):#x} model {mres:#x} index {idx} helper {hl!r} record {rec:#x} +20 {loc.hex()} hash {d(rec+0xc8) if rec else 0}')
    c=q(e+0x78);n=0
    while c and n<64 and depth<7:walk(c,depth+1);c=q(c+0x80);n+=1
walk(root,0)
