"""Static helpers on the pinned ds.exe (strings, qwords, pointers; import as a module too). Usage: pe.py q VA_HEX.. (find qword) | s RVA [n] (string at) | d RVA [nq] (dump qwords) | str TEXT (find ascii, print RVAs) | rtti VTABLE_RVA"""
import struct,sys
import kitenv
d=open(kitenv.LAB/'s0'/'ds.exe','rb').read()
pe=struct.unpack_from('<I',d,0x3c)[0];ns=struct.unpack_from('<H',d,pe+6)[0];so=struct.unpack_from('<H',d,pe+20)[0]
secs=[]
for i in range(ns):
    o=pe+24+so+40*i;vs,va,rs,rp=struct.unpack_from('<IIII',d,o+8);secs.append((va,vs,rs,rp,d[o:o+8].rstrip(b'\0').decode()))
B=0x140000000
def off(rva):
    for va,vs,rs,rp,n in secs:
        if va<=rva<va+rs: return rp+rva-va
    return None
def rva(o):
    for va,vs,rs,rp,n in secs:
        if rp<=o<rp+rs: return va+o-rp
    return None
def q(r): 
    o=off(r); return struct.unpack_from('<Q',d,o)[0] if o is not None else None
def cstr(r,n=120):
    o=off(r)
    if o is None: return None
    e=d.find(b'\0',o,o+n); return d[o:e if e>=0 else o+n].decode('latin1')
def rtti(vt):
    col=q(vt-8)
    if not col or not off(col-B): return None
    co=off(col-B); td=struct.unpack_from('<I',d,co+12)[0]
    return cstr(td+16)
if __name__=='__main__':
    c=sys.argv[1]
    if c=='q':
        for a in sys.argv[2:]:
            p=struct.pack('<Q',int(a,16)+(B if int(a,16)<B else 0));i=0
            while True:
                i=d.find(p,i)
                if i<0:break
                print(a,'at',hex(rva(i) or 0));i+=1
    elif c=='s': print(repr(cstr(int(sys.argv[2],16),int(sys.argv[3]) if len(sys.argv)>3 else 200)))
    elif c=='d':
        r=int(sys.argv[2],16)
        for k in range(int(sys.argv[3]) if len(sys.argv)>3 else 8):
            v=q(r+8*k);t=''
            if v and B<=v<B+0x8000000:
                s=cstr(v-B,60)
                if s and len(s)>3 and all(32<=ord(ch)<127 for ch in s): t=repr(s)
            print(hex(r+8*k),hex(v or 0),t)
    elif c=='str':
        p=sys.argv[2].encode();i=0
        while True:
            i=d.find(p,i)
            if i<0:break
            print(hex(rva(i) or 0),repr(cstr(rva(i),100)));i+=1
    elif c=='rtti':
        for a in sys.argv[2:]: print(a,rtti(int(a,16)))
