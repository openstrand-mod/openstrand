"""Native Windows, read-only: watch the construction table for new records of a type; log each change of such a record
(offset: old->new bytes) and dump a reference record. Usage: watch.py PID TYPE SECONDS OUT [REF_ID]"""
import ctypes,ctypes.wintypes as w,struct,sys,time
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k=ctypes.WinDLL('kernel32');ps=ctypes.WinDLL('psapi');pid=int(sys.argv[1]);typ=int(sys.argv[2]);secs=float(sys.argv[3]);out=open(sys.argv[4],'w');ref=int(sys.argv[5]) if len(sys.argv)>5 else 0
h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b''
base=None
while not base:
    mods=(ctypes.c_void_p*1024)();need=w.DWORD();ps.EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3);base=imagemap.loaded(pid, mods[0])
    time.sleep(.2)
known={100327,100328,100329};last={};t0=time.time();refdone=False
while time.time()-t0<secs:
    mgr=struct.unpack('<Q',rd(base+0x7bf4960,8) or b'\0'*8)[0]
    if not mgr:time.sleep(.2);continue
    S=0x4d5bd8-0x710*600
    blob=rd(mgr+S,0x5c0000-S);cur={}
    for o in range(0,len(blob)-0x710,0x710):
        q0,q1,q2=struct.unpack_from('<QQQ',blob,o)
        if base<=q0<base+0x10000000 and q2==q0+0x10 and blob[o+0x1c]==typ:   # +8: a pointer once its menu was opened
            cur[struct.unpack_from('<I',blob,o+0x18)[0]]=(o,blob[o:o+0x710])
    if known is None:
        if len(blob)<0x90000 or not cur:time.sleep(.2);continue
        known=set(cur);out.write('baseline %s\n'%sorted(known))
    if ref in cur and not refdone:refdone=True;out.write('REF %d %x %s\n'%(ref,cur[ref][0],cur[ref][1].hex()))
    for rid,(o,rec) in cur.items():
        if rid in known:continue
        if rid not in last:out.write('%.2f NEW %d at %x %s\n'%(time.time()-t0,rid,o,rec.hex()))
        elif last[rid]!=rec:
            d=[(i,last[rid][i],rec[i]) for i in range(0x710) if last[rid][i]!=rec[i]]
            out.write('%.2f CHG %d %s\n'%(time.time()-t0,rid,' '.join('%x:%02x>%02x'%x for x in d[:120])))
        last[rid]=rec
    for rid in list(last):
        if rid not in cur:out.write('%.2f GONE %d\n'%(time.time()-t0,rid));del last[rid]
    out.flush();time.sleep(.05)
