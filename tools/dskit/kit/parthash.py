"""Native Windows, read-only: entity+180 ArtPartsData -> +30 resource; read the resource and every block it points to
(two levels) and report which known part-name hashes (CRCFILE: one `CRC32 name` per line, made from your own copy of the game) occur. Usage: parthash.py PID ENTITY CRCFILE"""
import ctypes,struct,sys
k=ctypes.WinDLL('kernel32');pid=int(sys.argv[1]);e=int(sys.argv[2],16);h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t()
    return b.raw[:g.value] if a and k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(g)) else b''
q=lambda a:struct.unpack('<Q',(rd(a,8) or b'\0'*8))[0]
names={}
for l in open(sys.argv[3]):
    v,n=l.split();names[int(v,16)]=n
res=q(q(e+0x180)+0x30);seen={};blocks=[(res,0x400,'res')]
for (v,) in struct.iter_unpack('<Q',rd(res,0x400)[:0x400]):
    if 0x10000<v<1<<47:
        blocks.append((v,0x2000,'L1 '+hex(v)))
for base,size,tag in list(blocks):
    blob=rd(base,size)
    for o in range(0,len(blob)-3,4):
        x=struct.unpack_from('<I',blob,o)[0]
        if x in names:seen.setdefault(names[x],[]).append(f'{tag}+{o:#x}')
print('resource',hex(res),'matches',len(seen))
for n,where in sorted(seen.items()):print(n,where[:2])
