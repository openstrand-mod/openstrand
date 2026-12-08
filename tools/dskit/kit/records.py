"""Native Windows, read-only: DSBaggage2Manager inline records (manager+20, stride 0x240, 0x1e98 = 7832 records).
Prints record index, slot (+18), id (+20), item name (item+20 -> +20 string), hash (+c8) and any world-position
triple (3 f64 or 3 f32 within 50 m of REF x,y). Usage: records.py PID MANAGER RECORD_VT REFX REFY"""
import ctypes,struct,sys,re,math
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if a and k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b''
q=lambda a:struct.unpack('<Q',(rd(a,8) or b'\0'*8))[0]
mgr=int(sys.argv[2],16);rvt=int(sys.argv[3],16);rx,ry=float(sys.argv[4]),float(sys.argv[5])
def name(item):
    s=rd(q(q(item+0x20)+0x20),64).split(b'\0')[0] if item else b''
    return s.decode('latin1').encode('ascii','replace').decode() if s else ''
CARGO_RECORDS=0x1e98   # the table's size (fill loop cmp rdx,0x1e98); a tool that stopped at 511 never saw the rest
blk=rd(mgr+0x20,CARGO_RECORDS*0x240)   # one read for the whole table
n=0
for i in range(len(blk)//0x240):
    b=blk[i*0x240:(i+1)*0x240]
    if struct.unpack_from('<Q',b,0)[0]!=rvt:break
    slot,ident=struct.unpack_from('<Ii',b,0x18)[0],struct.unpack_from('<I',b,0x20)[0];item=struct.unpack_from('<Q',b,0x28)[0]
    if not item:continue
    n+=1;pos=[]
    for o in range(0,0x240-24,8):
        x,y,z=struct.unpack_from('<3d',b,o)
        if all(map(math.isfinite,(x,y,z))) and math.hypot(x-rx,y-ry)<50 and abs(z)<2000:pos.append(('d',hex(o),round(x,1),round(y,1),round(z,1)))
    for o in range(0,0x240-12,4):
        x,y,z=struct.unpack_from('<3f',b,o)
        if all(map(math.isfinite,(x,y,z))) and math.hypot(x-rx,y-ry)<50 and abs(z)<2000:pos.append(('f',hex(o),round(x,1),round(y,1),round(z,1)))
    print(i,slot,ident,name(item),hex(struct.unpack_from('<I',b,0xc8)[0]),pos[:2])
print('records with item',n)
