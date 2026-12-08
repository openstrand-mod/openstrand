import sys
src=open(__import__('kitenv').TOOLS+'/pngcrop.py').read().split('src,dst,x0')[0];ns={};exec(src,ns)
for f in sys.argv[1:]:
    w,h,bpp,rows=ns['read'](f);n=0;dark=0
    for y in range(40,350,5):
        for x in range(330,700,5):
            r,g,b=rows[y][x*bpp:x*bpp+3];n+=1;dark+=(r<25 and g<25 and b<25)
    print(f.split('/')[-1],f'{dark/n:.2f}')
