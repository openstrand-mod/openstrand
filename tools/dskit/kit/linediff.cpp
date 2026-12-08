// linediff REF.png FRAME.png [THRESH]: count pixels that differ from the reference (sum of |dRGB| > THRESH, default 60)
// outside the excluded boxes (porter, HUD, the partner's walking corridor), for a fixed camera. Prints the count and
// the bounding box of changed pixels. Read-only research aid; 8-bit RGB/RGBA non-interlaced PNG only.
#include <zlib.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
struct Img{int w=0,h=0,bpp=0;std::vector<unsigned char> px;};
static unsigned be(const unsigned char* p){return (unsigned(p[0])<<24)|(unsigned(p[1])<<16)|(unsigned(p[2])<<8)|p[3];}
static bool load(const char* path,Img& im){
    std::ifstream f(path,std::ios::binary);std::string b((std::istreambuf_iterator<char>(f)),{});
    if(b.size()<8)return false;size_t p=8;std::string idat;int ct=0;
    while(p+8<=b.size()){unsigned n=be((const unsigned char*)&b[p]);std::string t=b.substr(p+4,4);
        if(t=="IHDR"){im.w=be((const unsigned char*)&b[p+8]);im.h=be((const unsigned char*)&b[p+12]);ct=(unsigned char)b[p+17];}
        else if(t=="IDAT")idat+=b.substr(p+8,n);p+=12+n;}
    im.bpp=ct==6?4:ct==2?3:0;if(!im.bpp)return false;
    size_t stride=size_t(im.w)*im.bpp;std::vector<unsigned char> raw((stride+1)*im.h);uLongf len=raw.size();
    if(uncompress(raw.data(),&len,(const Bytef*)idat.data(),idat.size())!=Z_OK)return false;
    im.px.assign(stride*im.h,0);std::vector<unsigned char> prev(stride,0);
    for(int y=0;y<im.h;++y){unsigned char ft=raw[y*(stride+1)];unsigned char* line=&raw[y*(stride+1)+1];
        for(size_t i=0;i<stride;++i){int a=i>=size_t(im.bpp)?line[i-im.bpp]:0,up=prev[i],c=i>=size_t(im.bpp)?prev[i-im.bpp]:0,v=line[i];
            if(ft==1)v+=a;else if(ft==2)v+=up;else if(ft==3)v+=(a+up)/2;
            else if(ft==4){int pp=a+up-c,pa=abs(pp-a),pb=abs(pp-up),pc=abs(pp-c);v+=(pa<=pb&&pa<=pc)?a:(pb<=pc?up:c);}
            line[i]=(unsigned char)v;}
        memcpy(&im.px[y*stride],line,stride);memcpy(prev.data(),line,stride);}
    return true;
}
int main(int argc,char** argv){
    if(argc<3){fprintf(stderr,"usage: linediff REF FRAME [THRESH]\n");return 2;}
    Img a,b;if(!load(argv[1],a)||!load(argv[2],b)||a.w!=b.w||a.h!=b.h){fprintf(stderr,"bad images\n");return 2;}
    int th=argc>3?atoi(argv[3]):60;double sx=a.w/1280.,sy=a.h/720.;
    // Excluded (in 1280x720 units): the porter (170..620 x 160..720), the HUD (0..560 x 60..140, 70..200 x 540..660,
    // 960..1060 x 130..200), the frame-rate readout (1200..1280 x 0..20), the partner's corridor (600..820 x 180..520).
    struct Box{int x0,y0,x1,y1;};const Box ex[]={{170,160,620,720},{0,60,560,140},{70,540,200,660},{960,130,1060,200},{1200,0,1280,20},{600,180,820,520}};
    long n=0;int x0=1e9,y0=1e9,x1=-1,y1=-1;
    for(int y=0;y<a.h;++y)for(int x=0;x<a.w;++x){
        double ux=x/sx,uy=y/sy;bool skip=false;for(auto& e:ex)if(ux>=e.x0&&ux<e.x1&&uy>=e.y0&&uy<e.y1){skip=true;break;}
        if(skip)continue;size_t i=(size_t(y)*a.w+x)*a.bpp;int d=abs(a.px[i]-b.px[i])+abs(a.px[i+1]-b.px[i+1])+abs(a.px[i+2]-b.px[i+2]);
        if(d>th){++n;if(x<x0)x0=x;if(y<y0)y0=y;if(x>x1)x1=x;if(y>y1)y1=y;}}
    printf("%ld %d,%d-%d,%d\n",n,x0,y0,x1,y1);return 0;
}
