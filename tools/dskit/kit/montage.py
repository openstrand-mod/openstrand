import zlib,struct,sys
P=sys.argv[1];ks=sys.argv[2:] or ['0','1','2','3']
def read(p):
    d=open(p,'rb').read();i=8;idat=b''
    while i<len(d):
        n=struct.unpack('>I',d[i:i+4])[0];t=d[i+4:i+8];c=d[i+8:i+8+n]
        if t==b'IHDR':w,h,bd,ct=struct.unpack('>IIBB',c[:10])
        if t==b'IDAT':idat+=c
        i+=12+n
    raw=zlib.decompress(idat);bpp=4 if ct==6 else 3;stride=w*bpp;rows=[];prev=bytearray(stride);o=0
    for y in range(h):
        f=raw[o];o+=1;line=bytearray(raw[o:o+stride]);o+=stride
        for x in range(stride):
            a=line[x-bpp] if x>=bpp else 0;b=prev[x];c=prev[x-bpp] if x>=bpp else 0
            if f==1:line[x]=(line[x]+a)&255
            elif f==2:line[x]=(line[x]+b)&255
            elif f==3:line[x]=(line[x]+(a+b)//2)&255
            elif f==4:
                p=a+b-c;pa,pb,pc=abs(p-a),abs(p-b),abs(p-c);line[x]=(line[x]+(a if pa<=pb and pa<=pc else b if pb<=pc else c))&255
        rows.append(bytes(line));prev=line
    return w,h,bpp,rows
imgs=[read(f'{P}-g{k}.png') for k in ks]
w,h,bpp,_=imgs[0];W,H=w//2,h//2;out=[]
for gy in range(2):
    for y in range(H):
        line=b''
        for gx in range(2):
            _,_,b,rows=imgs[gy*2+gx];r=rows[2*y];line+=b''.join(r[2*x*b:2*x*b+3] for x in range(W))
        out.append(b'\0'+line)
def chunk(t,c):return struct.pack('>I',len(c))+t+c+struct.pack('>I',zlib.crc32(t+c)&0xffffffff)
open(f'{P}-montage.png','wb').write(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',2*W,2*H,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(b''.join(out)))+chunk(b'IEND',b''))
