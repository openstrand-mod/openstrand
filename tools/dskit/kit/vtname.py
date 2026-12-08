"""Static, read-only: class name for vtable RVAs of the pinned ds.exe (slot 0 = `lea rax,[rip+desc]; ret`, name ptr at desc+0x40).
Usage: vtname.py RVA..."""
import struct,sys
import kitenv
IB=0x140000000
d=open(kitenv.LAB/'s0'/'ds.exe','rb').read()
pe=struct.unpack_from('<I',d,0x3c)[0]; ns=struct.unpack_from('<H',d,pe+6)[0]; so=struct.unpack_from('<H',d,pe+20)[0]
secs=[struct.unpack_from('<IIII',d,pe+24+so+40*i+8) for i in range(ns)]  # vsize, va, rawsize, rawptr
def off(rva):
    for vs,va,rs,rp in secs:
        if va<=rva<va+max(vs,rs): return rp+rva-va
    raise ValueError(hex(rva))
q=lambda rva:struct.unpack_from('<Q',d,off(rva))[0]
def name(vt):
    f=q(vt)-IB; b=d[off(f):off(f)+8]
    if b[:3]!=b'\x48\x8d\x05': return f'? slot0 {f:#x} {b.hex()}'
    desc=f+7+struct.unpack_from('<i',b,3)[0]; p=q(desc+0x40)-IB; s=d[off(p):off(p)+80].split(b'\0')[0]
    return s.decode(errors='replace')
for a in sys.argv[1:]:
    try: print(a, name(int(a,16)))
    except Exception as e: print(a,'?',e)
