"""Static: find E8/E9 rel32 call/jmp sites to target RVAs in the pinned ds.exe. Usage: callers.py RVA..."""
import struct,sys
import kitenv
d=open(kitenv.LAB/'s0'/'ds.exe','rb').read()
pe=struct.unpack_from('<I',d,0x3c)[0];ns=struct.unpack_from('<H',d,pe+6)[0];so=struct.unpack_from('<H',d,pe+20)[0]
for i in range(ns):
    o=pe+24+so+40*i;name=d[o:o+8].rstrip(b'\0');vs,va,rs,rp=struct.unpack_from('<IIII',d,o+8);ch=struct.unpack_from('<I',d,o+36)[0]
    if not ch&0x20000000: continue
    sec=d[rp:rp+rs]
    for t in sys.argv[1:]:
        tgt=int(t,16)
        for j in range(len(sec)-5):
            if sec[j] in (0xe8,0xe9):
                rel=struct.unpack_from('<i',sec,j+1)[0]
                if va+j+5+rel==tgt: print(t,hex(va+j),'call' if sec[j]==0xe8 else 'jmp')
