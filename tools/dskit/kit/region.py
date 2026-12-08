import sys,importlib.util
spec=importlib.util.spec_from_file_location('pc',__import__('kitenv').TOOLS+'/pngcrop.py')
src=open(spec.origin).read().split('src,dst,x0')[0];ns={};exec(src,ns)
w,h,bpp,rows=ns['read'](sys.argv[1]);x0,y0,x1,y1=map(int,sys.argv[2:6]);n=0;white=0
for y in range(y0,y1,4):
    for x in range(x0,x1,4):
        r,g,b=rows[y][x*bpp:x*bpp+3];n+=1;white+=(r>230 and g>230 and b>230)
print(f'{white/n:.2f}')
