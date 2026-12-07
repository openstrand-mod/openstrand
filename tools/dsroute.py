#!/usr/bin/env python3
"""dsroute: the DSR1 (route) and DST1 (track) encoders written in Python, a second reading of the formats
(docs/reference/features/route-challenges.md) that the route tests use to make challenge strings and tracks of their own.

    import dsroute
    text, route_id = dsroute.route('Py ridge', [(0, 0, 0), (150, 20, 0)])   # 'DSR1-...', the id the server derives
    track = dsroute.track(route_id, claimed_ms, [(ms, (x, y, z)), ...], origin)
    dsroute.base32(data)                                                    # the launcher's base 32 with a dash every 5 characters

Tests outside tools/ put ../tools on sys.path (mod tests get it from fakeworld).
"""
import zlib

ALPHABET='0123456789ABCDEFGHJKMNPQRSTVWXYZ'
def base32(data):
    bits=''.join(f'{b:08b}' for b in data);bits+='0'*(-len(bits)%5)
    chars=[ALPHABET[int(bits[i:i+5],2)] for i in range(0,len(bits),5)]
    return '-'.join(''.join(chars[i:i+5]) for i in range(0,len(chars),5))
def var(z):
    out=bytearray()
    while True:
        c=z&0x7f;z>>=7
        out.append(c|(0x80 if z else 0))
        if not z:return bytes(out)
def zig(v):return var((v<<1) if v>=0 else ((-(v+1))<<1)|1)
def crc(b):return zlib.crc32(b).to_bytes(4,'little')
def route(name,points,width=10):
    b=bytearray([1,0,width,10,10,5,0])+(0).to_bytes(2,'little')+bytes([len(name)])+name.encode()+bytes([0])
    sx,sy,sz=(round(v*10) for v in points[0])
    for v in (sx,sy,sz):b+=v.to_bytes(4,'little',signed=True)
    b+=len(points).to_bytes(2,'little');ox,oy,oz=sx/10,sy/10,sz/10;prev=(0,0,0)
    for x,y,z in points[1:]:
        cell=(round((x-ox)/.25),round((z-oz)/.25),round((y-oy)/.5))
        for a,p in zip(cell,prev):b+=zig(a-p)
        prev=cell
    b+=crc(bytes(b));return 'DSR1-'+base32(bytes(b)),int.from_bytes(crc(bytes(b[:-4])),'little')
def track(route_id,claimed,points,origin):
    b=bytearray([1])+claimed.to_bytes(4,'little')+route_id.to_bytes(4,'little')+len(points).to_bytes(2,'little');pm=px=pz=py=0
    for ms,(x,y,z) in points:
        m=(ms+50)//100;cx,cz,cy=round((x-origin[0])/.5),round((z-origin[2])/.5),round(y-origin[1])
        b+=var((m-pm)<<1)+zig(cx-px)+zig(cz-pz)+zig(cy-py);pm,px,pz,py=m,cx,cz,cy
    b+=crc(bytes(b));return 'DST1-'+base32(bytes(b))
