"""Native Windows, read-only: every cargo list item (DSGameBaggageListItem) in a running copy: its name text, item
hash (+34, the id CreateBaggage takes: resins 0x0782598d is a 'Resins ({0})' item, weight 4) and the floats at +50 (weight?). The item type's vtable is learned from the live
cargo records (manager image+7bf4968, 0x1e98 = 7832 records at +20, stride 0x240, item pointer at +28); then committed memory is
scanned for objects with that vtable. Usage: listitems.py PID [FILTER-REGEX]"""
import ctypes,ctypes.wintypes as w,struct,sys,re
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');ps=ctypes.WinDLL('psapi');pid=int(sys.argv[1]);flt=re.compile(sys.argv[2],re.I) if len(sys.argv)>2 else None
h=k.OpenProcess(0x0410,False,pid)
class MBI(ctypes.Structure):_fields_=[('base',ctypes.c_uint64),('abase',ctypes.c_uint64),('aprot',w.DWORD),('pad',w.DWORD),('size',ctypes.c_uint64),('state',w.DWORD),('prot',w.DWORD),('type',w.DWORD),('pad2',w.DWORD)]
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if a and k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b''
q=lambda a:struct.unpack('<Q',(rd(a,8) or b'\0'*8).ljust(8,b'\0'))[0]
mods=(ctypes.c_void_p*1024)();need=w.DWORD();ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3);base=imagemap.loaded(pid, mods[0])
CARGO_RECORDS=0x1e98   # the table's size (fill loop cmp rdx,0x1e98); not 511
mgr=q(base+0x7bf4968);vts={}
TABLE=rd(mgr+0x20,CARGO_RECORDS*0x240)   # one read for the whole table
for i in range(len(TABLE)//0x240):
    it=struct.unpack_from('<Q',TABLE,i*0x240+0x28)[0]
    if it: vts[q(it)]=vts.get(q(it),0)+1
if not vts: sys.exit('no live cargo records (load a save first)')
vt=max(vts,key=vts.get);pat=struct.pack('<Q',vt)
if len(sys.argv)>2 and sys.argv[2]=='--records':   # the live records: name of their item, hash, world position (+38)
    def text0(res):
        for cand in (q(res+0x20),res+0x20,q(q(res+0x20))):
            s0=rd(cand,120).split(b'\0')[0]
            if re.fullmatch(rb'[ -~]{3,}',s0 or b'-'):return s0.decode()
        return '?'
    for i in range(len(TABLE)//0x240):
        r=mgr+0x20+i*0x240;it=struct.unpack_from('<Q',TABLE,i*0x240+0x28)[0]
        if not it:continue
        pos=struct.unpack('<3d',rd(r+0x38,24) or b'\0'*24);hsh=struct.unpack('<I',rd(it+0x34,4))[0]
        if any(pos):print(f'{i:3d} {hsh:#010x} {text0(q(it+0x20)):32s} {pos[0]:.1f} {pos[1]:.1f} {pos[2]:.1f}')
    sys.exit(0)
def text(res):
    for cand in (q(res+0x20),res+0x20,q(q(res+0x20))):
        s=rd(cand,120).split(b'\0')[0]
        if re.fullmatch(rb'[ -~]{3,}',s or b'-'):return s.decode()
    return '?'
a=0;m=MBI();seen=0;rows=[]
while k.VirtualQueryEx(h,ctypes.c_void_p(a),ctypes.byref(m),ctypes.sizeof(m)):
    if m.state==0x1000 and m.prot in (0x04,0x02) and m.type==0x20000 and m.size<512*1024*1024:
        buf=rd(m.base,m.size);i=buf.find(pat)
        while i>=0:
            if i%8==0:
                it=m.base+i;hsh=struct.unpack('<I',rd(it+0x34,4) or b'\0'*4)[0];fl=struct.unpack('<4f',rd(it+0x50,16) or b'\0'*16)
                rows.append((text(q(it+0x20)),hsh,fl,it))
                if len(sys.argv)>3 and text(q(it+0x20))==sys.argv[3]:
                    raw=rd(it,0x70);print('DUMP',hex(it),' '.join(f'+{o:02x}:{struct.unpack("<I",raw[o:o+4])[0]:08x}' for o in range(0,0x70,4)))
            i=buf.find(pat,i+8)
    a=m.base+m.size
    if a>=0x7fffffffffff:break
print(f'vtable {vt-base:#x} (image), {len(rows)} items')
for name,hsh,fl,it in sorted(rows):
    if flt and not flt.search(name):continue
    print(f'{hsh:#010x}  {name:40s}  ' + ' '.join(f'{x:.2f}' for x in fl))
