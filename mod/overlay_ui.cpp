#if defined(_WIN32) || defined(OVERLAY_SHOT)   // the drawing library is in the Windows build and the pictures (overlay_shot.cpp) only
#include "overlay_ui.h"
#include "widefonts.h"
#include "tether.h"
#include "../common/tongue.h"
#include "../common/utf8.h"
#include "signkinds.h"
#include "icons.h"
#include "../vendor/imgui/imgui.h"
#include "../vendor/imgui/imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
namespace mod::overlay {
namespace ui {
namespace {
constexpr double Near=0.3;
constexpr ImU32 rgb(uint32_t v,float a=1){return ImU32(a*255.f+.5f)<<24|(v&0xff)<<16|(v&0xff00)|(v>>16&0xff);}
ImU32 fade(ImU32 c,float a){return (c&0xffffff)|ImU32(std::clamp(float(c>>24)*a,0.f,255.f))<<24;}
ImU32 mix(ImU32 a,ImU32 b,float t){ImU32 o=0;for(int s=0;s<32;s+=8){const float x=float((a>>s)&255),y=float((b>>s)&255);o|=ImU32(x+(y-x)*t+.5f)<<s;}return o;}
constexpr ImU32 Ink=rgb(0x0A0F14),Glass=rgb(0x0D131A,.90f),Raised=rgb(0x18212B,.96f),Hair=rgb(0xCFE8F5,.12f),Text=rgb(0xF3F8FB),Soft=rgb(0xA9BAC6),Faint=rgb(0x6F818E),Accent=rgb(0x8BE0FF),Gold=rgb(0xFFCF5C),Good=rgb(0x8CE99A),Bad=rgb(0xFF7A78);
struct Pen {
    ImDrawList* d;const Fonts& f;float k,w,h;double t;float dt;
    static std::map<std::string,float>& eased(){static std::map<std::string,float> m;return m;}
    // A value on its way to its goal; the first time it is there already unless `from` says where it begins.
    float ease(const std::string& id,float goal,float speed=14,float from=-1e9f) const {
        auto& m=eased();auto i=m.find(id);if(i==m.end())i=m.emplace(id,from>-1e8f?from:goal).first;
        i->second+=(goal-i->second)*(1-std::exp(-speed*dt));if(std::fabs(goal-i->second)<.002f)i->second=goal;return i->second;}
    ImVec2 measure(ImFont* font,float size,const std::string& s,float wrap=0) const {
        if(const auto* l=widefonts::lines(font,size*k,wrap*k,s))return font->CalcTextSizeA(size*k,4096,0,l->c_str());
        return font->CalcTextSizeA(size*k,4096,wrap*k,s.c_str());}
    float wide(ImFont* font,float size,const std::string& s) const {return measure(font,size,s).x;}
    // Sizes in points of a 1080-line picture; places in pixels.
    void text(ImFont* font,float size,float x,float y,ImU32 c,const std::string& s,float align=0,float wrap=0,bool shadow=false) const {
        if(s.empty())return;
        if(align>0)x-=measure(font,size,s,wrap).x*align;
        if(const auto* l=widefonts::lines(font,size*k,wrap*k,s)){text(font,size,x,y,c,*l,0,0,shadow);return;}
        x=std::floor(x);y=std::floor(y);
        if(shadow)d->AddText(font,size*k,{x+1,y+1.5f*k},rgb(0x000000,.6f*float(c>>24)/255),s.c_str(),nullptr,wrap*k);
        d->AddText(font,size*k,{x,y},c,s.c_str(),nullptr,wrap*k);}
    std::string fit(ImFont* font,float size,std::string s,float most) const {if(wide(font,size,s)<=most)return s;while(s.size()>1&&wide(font,size,s+"...")>most){s=unicode::cut(s,s.size()-1);}while(!s.empty()&&s.back()==' ')s.pop_back();return s+"...";}
    void box(float x,float y,float W,float H,ImU32 c,float r) const {d->AddRectFilled({x,y},{x+W,y+H},c,r);}
    void edge(float x,float y,float W,float H,ImU32 c,float r,float t=1) const {d->AddRect({x,y},{x+W,y+H},c,r,0,t);}
    // Dark around a panel, one mesh of rings, so it fades without steps.
    void shadow(float x,float y,float W,float H,float r,float a=1) const {
        constexpr int Arc=8,N=4*(Arc+1),Rings=5;const float far=24*k,in=std::min({r,W/2,H/2});y+=4*k;const ImVec2 white=ImGui::GetFontTexUvWhitePixel();
        d->PrimReserve(N*(Rings-1)*6,N*Rings);const auto first=ImDrawIdx(d->_VtxCurrentIdx);const ImVec2 mid[4]={{x+W-in,y+in},{x+W-in,y+H-in},{x+in,y+H-in},{x+in,y+in}};
        for(int g=0;g<Rings;++g){const float s=float(g)/(Rings-1),o=g?far*s*(.6f+.4f*s):-4*k,left=(1-s)*(1-s);
            for(int q=0;q<4;++q)for(int i=0;i<=Arc;++i){const float an=(float(q)-1+float(i)/Arc)*1.5707963f;d->PrimWriteVtx({mid[q].x+std::cos(an)*(in+o-1),mid[q].y+std::sin(an)*(in+o-1)},white,rgb(0,.26f*a*left));}}
        for(int g=0;g+1<Rings;++g)for(int i=0;i<N;++i){const int j=(i+1)%N,A=g*N;for(int v:{A+i,A+j,A+N+j,A+i,A+N+j,A+N+i})d->PrimWriteIdx(ImDrawIdx(first+v));}}
    // Dark in the middle and clear at the rim, the same way.
    void dusk(float cx,float cy,float rx,float ry,float a) const {
        constexpr int N=64,Rings=5;const ImVec2 white=ImGui::GetFontTexUvWhitePixel();d->PrimReserve(N*(Rings-1)*6,N*Rings);const auto first=ImDrawIdx(d->_VtxCurrentIdx);
        for(int g=0;g<Rings;++g){const float s=float(g)/(Rings-1),left=(1-s)*(1-s)*(1+2*s);for(int i=0;i<N;++i){const float an=float(i)*6.2832f/N;d->PrimWriteVtx({cx+std::cos(an)*rx*s,cy+std::sin(an)*ry*s},white,rgb(0x04070A,a*left));}}
        for(int g=0;g+1<Rings;++g)for(int i=0;i<N;++i){const int j=(i+1)%N,A=g*N;for(int v:{A+i,A+j,A+N+j,A+i,A+N+j,A+N+i})d->PrimWriteIdx(ImDrawIdx(first+v));}}
    void glass(float x,float y,float W,float H,float r,float a=1) const {
        shadow(x,y,W,H,r,a);box(x,y,W,H,fade(Glass,a),r);edge(x,y,W,H,fade(Hair,a),r,1);
        d->AddLine({x+r,y+.5f},{x+W-r,y+.5f},fade(rgb(0xDDF3FF,.22f),a),1);}
    void icon(uint16_t i,float cx,float cy,float size,ImU32 c) const {   // size: its height in points
        if(i>=0xE000){char u[4]={char(0xe0|i>>12),char(0x80|((i>>6)&63)),char(0x80|(i&63)),0};const auto m=measure(f.icons,size,u);d->AddText(f.icons,size*k,{std::floor(cx-m.x/2),std::floor(cy-m.y/2)},c,u);return;}
        const char* p=icons::drawing(i);const float s=size*k/32,x0=cx-16*s,y0=cy-16*s,line=std::max(1.2f,1.9f*s);
        auto num=[&]{char* e=nullptr;const float v=std::strtof(p,&e);p=e;return v;};auto at=[&]{const float x=num(),y=num();return ImVec2(x0+x*s,y0+y*s);};
        while(*p){const char o=*p++;
            if(o=='m'){d->PathStroke(c,0,line);d->PathLineTo(at());}
            else if(o=='l')d->PathLineTo(at());
            else if(o=='q'){const auto a=at(),b=at();d->PathBezierQuadraticCurveTo(a,b,12);}
            else if(o=='z')d->PathStroke(c,ImDrawFlags_Closed,line);
            else if(o=='o'){d->PathStroke(c,0,line);const auto a=at();d->AddCircle(a,num()*s,c,0,line);}
            else if(o=='d'){d->PathStroke(c,0,line);const auto a=at();d->AddCircleFilled(a,num()*s,c);}}
        d->PathStroke(c,0,line);}
    // An icon on a tile of its own colour.
    void tile(uint16_t i,float x,float y,float side,ImU32 tint,float a=1,float r=10) const {box(x,y,side,side,fade((tint&0xffffff)|0x2c000000,a),r*k);icon(i,x+side/2,y+side/2,side/k*.56f,fade(tint,a));}
    float cap(const std::string& s,float x,float y,float a=1) const {   // a button; gives its width
        const float W=std::max(26*k,wide(f.bold,15,s)+14*k),H=26*k;box(x,y,W,H,rgb(0xEAF6FC,.94f*a),6*k);d->AddLine({x+5*k,y+H-1.5f*k},{x+W-5*k,y+H-1.5f*k},rgb(0x7D98A8,.7f*a),2*k);text(f.bold,15,x+W/2,y+3.5f*k,rgb(0x0E161D,a),s,.5f);return W;}
};
struct World {
    Pen& p;const Camera& c;Cover cover{c,p.w,p.h};   // cover: the people in front of the camera; what is behind them is left out
    double depth(const Vec3& q) const {return (q[0]-c.at[0])*c.rotation[3]+(q[1]-c.at[1])*c.rotation[4]+(q[2]-c.at[2])*c.rotation[5];}
    bool cut(Vec3& a,Vec3& b) const {const double da=depth(a),db=depth(b);if(da<Near&&db<Near)return false;
        auto to=[&](Vec3& m,const Vec3& n,double dm,double dn){const double u=(Near-dm)/(dn-dm);for(int i=0;i<3;++i)m[size_t(i)]+=(n[size_t(i)]-m[size_t(i)])*u;};
        if(da<Near)to(a,b,da,db);else if(db<Near)to(b,a,db,da);
        return true;}
    ImVec2 on(const Vec3& q) const {const auto s=project(c,q,p.w,p.h);return {float(s[0]),float(s[1])};}
    static float far(double metres){return float(std::clamp(1.25-metres/1400,.35,1.0));}
    void line(Vec3 a,Vec3 b,ImU32 col,float width) const {
        if(!cut(a,b))return;
        const ImVec2 from=on(a),to=on(b);auto at=[&](double u){return ImVec2{float(from.x+(to.x-from.x)*u),float(from.y+(to.y-from.y)*u)};};
        auto draw=[&](double u,double v,float much){if(v>u)p.d->AddLine(at(u),at(v),much<1?fade(col,much):col,width*p.k);};
        const auto [lo,hi]=cover.along({from.x,from.y},{to.x,to.y});if(lo>=hi){draw(0,1,1);return;}
        // Only the stretch near somebody is looked at piece by piece: whole where he does not cover it, nothing where he does.
        const double za=1/depth(a),zb=1/depth(b),length=std::hypot(to.x-from.x,to.y-from.y)*(hi-lo);const int n=std::clamp(int(length/2.5),1,600);double open=0;
        for(int i=0;i<n;++i){const double u=lo+(hi-lo)*i/n,v=lo+(hi-lo)*(i+1)/n,m=(u+v)/2;const auto q=at(m);const float much=cover.clear(q.x,q.y,1/(za+(zb-za)*m));
            if(much>.99f)continue;
            draw(open,u,1);if(much>.01f)draw(u,v,much);open=v;}
        draw(open,1,1);}
    // A strip of light from the ground up, gone at its top.
    void wall(Vec3 a,Vec3 b,float high,ImU32 col) const {
        if(!cut(a,b))return;
        Vec3 u=a,v=b;u[2]+=high;v[2]+=high;if(depth(u)<Near||depth(v)<Near)return;
        const auto uv=ImGui::GetFontTexUvWhitePixel();auto* d=p.d;const ImVec2 q[4]={on(a),on(b),on(v),on(u)};
        const auto [left,right]=std::minmax({q[0].x,q[1].x,q[2].x,q[3].x});const auto [top,low]=std::minmax({q[0].y,q[1].y,q[2].y,q[3].y});
        if(cover.touches(left,top,right,low)){   // the same strip as a fine net, each knot as clear as it is
            const int n=std::clamp(int((std::min(right,p.w)-std::max(left,0.f))/4),1,120),rows=std::clamp(int((low-top)/12),4,24);d->PrimReserve(n*rows*6,(n+1)*(rows+1));const auto first=ImDrawIdx(d->_VtxCurrentIdx);
            for(int j=0;j<=rows;++j)for(int i=0;i<=n;++i){const double s=double(i)/n,t=double(j)/rows;const Vec3 m{a[0]+(b[0]-a[0])*s,a[1]+(b[1]-a[1])*s,a[2]+(b[2]-a[2])*s+high*t};const auto o=on(m);d->PrimWriteVtx(o,uv,fade(col,float(1-t)*cover.clear(o.x,o.y,depth(m))));}
            for(int j=0;j<rows;++j)for(int i=0;i<n;++i){const int k=j*(n+1)+i;for(int o:{k,k+1,k+n+2,k,k+n+2,k+n+1})d->PrimWriteIdx(ImDrawIdx(first+o));}
            return;}
        d->PrimReserve(6,4);const auto n=ImDrawIdx(d->_VtxCurrentIdx);for(int i:{0,1,2,0,2,3})d->PrimWriteIdx(ImDrawIdx(n+i));for(int i=0;i<4;++i)d->PrimWriteVtx(q[i],uv,i<2?col:(col&0xffffff));}
    // A strand: a thread of light, never quite still, with a knot of light where it holds and sparks that run there.
    void cord(const Cord& q) const {
        if(q.metres>0){const auto v=tether::drawn(q.from,q.to,q.metres);for(const auto& [k,much]:{std::pair<float,float>{2.6f,.3f},{1.f,1.f}})for(size_t i=1;i<v.size();++i)line(v[i-1],v[i],fade(much==1?q.color:0xff101418,much),q.width*k);return;}
        const Vec3 way{q.to[0]-q.from[0],q.to[1]-q.from[1],q.to[2]-q.from[2]};const double length=std::sqrt(way[0]*way[0]+way[1]*way[1]+way[2]*way[2]);if(length<.2)return;
        const double flat=std::max(.01,std::hypot(way[0],way[1])),wide=std::min(.16,.02+length*.0016);const Vec3 side{way[1]/flat,-way[0]/flat,0};constexpr int N=28;
        const auto at=[&](double u){const double w=std::sin(u*3.14159265)*wide*(std::sin(u*length*.55-p.t*17)+.5*std::sin(u*length*1.3+p.t*11));return Vec3{q.from[0]+way[0]*u+side[0]*w,q.from[1]+way[1]*u+side[1]*w,q.from[2]+way[2]*u+w*.6};};
        for(const auto& [k,much]:{std::pair<float,float>{4.2f,.16f},{2.f,.4f},{.9f,1.f}}){Vec3 last=at(0);for(int i=1;i<=N;++i){const Vec3 next=at(double(i)/N);line(last,next,fade(much==1?0xfff2fbff:q.color,much),q.width*k);last=next;}}
        for(int i=0;i<4;++i){const double u=std::fmod(p.t*1.7+i*.25,1.);line(at(u),at(std::min(1.,u+.6/length)),0xffffffff,q.width*2.2f);}
        for(const double r:{.18,.34}){Vec3 last{q.to[0]+r,q.to[1],q.to[2]};for(int i=1;i<=10;++i){const double a=i*.62831853;const Vec3 next{q.to[0]+std::cos(a)*r,q.to[1]+std::sin(a)*r*.7,q.to[2]+std::sin(a)*r*.7};line(last,next,fade(q.color,r<.2?1.f:.4f),q.width);last=next;}}}
    // A soft tongue of light: bright along its middle, nothing at its edges and its tip, and never still.
    void flame(const Flame& f) const {
        const double flicker=.86+.09*std::sin(p.t*61+f.at[0]*7)+.05*std::sin(p.t*97+f.at[1]*5);double length=double(f.length)*flicker;if(length<.05)return;
        Vec3 tip=f.at,mouth=f.at;for(size_t i=0;i<3;++i)tip[i]+=f.back[i]*length;
        const double za=depth(mouth);double zb=depth(tip);if(za<Near*2)return;
        // It blows at whoever follows: the tongue ends well before his eye (live w6: none was drawn at all).
        if(const double least=za*.45;zb<least){length*=(za-least)/(za-zb);for(size_t i=0;i<3;++i)tip[i]=f.at[i]+f.back[i]*length;zb=depth(tip);}
        const ImVec2 a=on(mouth),b=on(tip);const float dx=b.x-a.x,dy=b.y-a.y,l=std::hypot(dx,dy);const double focal=p.w/2/std::tan(double(c.fov)*3.14159265358979/360);const float wa=float(double(f.wide)*focal/za);if(wa<.4f)return;
        // Seen from behind it is a round light, from the side a tongue.
        const float nx=l>1e-3f?-dy/l:0,ny=l>1e-3f?dx/l:1;const auto uv=ImGui::GetFontTexUvWhitePixel();constexpr int N=12;
        auto tongue=[&](float wide,float reach,ImU32 col,float much){
            p.d->PrimReserve(N*12,(N+1)*3);const auto first=ImDrawIdx(p.d->_VtxCurrentIdx);
            for(int i=0;i<=N;++i){const float t=float(i)/N,s=t*reach,z=float(za+(zb-za)*double(s)),w=wa*wide*float(za)/z*(1+.55f*t)*std::pow(1-t,.55f)+.5f,x=a.x+dx*s,y=a.y+dy*s,v=much*(1-t)*(1-t*.4f)*cover.clear(x,y,double(z));
                p.d->PrimWriteVtx({x+nx*w,y+ny*w},uv,col&0xffffff);p.d->PrimWriteVtx({x,y},uv,fade(col,v));p.d->PrimWriteVtx({x-nx*w,y-ny*w},uv,col&0xffffff);}
            for(int i=0;i<N;++i)for(int side:{0,1})for(int k:{0,1,4,0,4,3})p.d->PrimWriteIdx(ImDrawIdx(first+i*3+side+k));};
        const float seen=cover.clear(a.x,a.y,za);
        auto glow=[&](float radius,ImU32 col,float much){constexpr int M=24;p.d->PrimReserve(M*3,M+1);const auto first=ImDrawIdx(p.d->_VtxCurrentIdx);p.d->PrimWriteVtx(a,uv,fade(col,much));
            for(int i=0;i<M;++i){const float q=float(i)*6.2831853f/M;p.d->PrimWriteVtx({a.x+std::cos(q)*radius,a.y+std::sin(q)*radius},uv,col&0xffffff);}
            for(int i=0;i<M;++i)for(int k:{0,1+i,1+(i+1)%M})p.d->PrimWriteIdx(ImDrawIdx(first+k));};
        if(seen>.02f){glow(wa*5,f.color,.30f*seen);glow(wa*1.9f,0xffffe6c8,.55f*seen);}
        tongue(2.1f,1,f.color,.45f);tongue(1.15f,.8f,0xffffd9a8,.8f);tongue(.6f,.5f,0xffffffff,.95f);}
    void ring(const Ring& r) const {
        std::vector<Vec3> flat;const auto* l=&r.rim;const size_t known=r.rim.size();size_t fine=1;
        if(!l->empty()){   // round between the places looked at, and the ground's height eased from one to the next
            const size_t n=l->size(),m=std::max<size_t>(1,std::min<size_t>(4,192/n));fine=m;if(m>1){for(size_t i=0;i<n;++i)for(size_t j=0;j<m;++j){const double u=double(j)/double(m),e=u*u*(3-2*u),a=(double(i)+u)*6.283185307179586/double(n);flat.push_back({r.at[0]+r.radius*std::sin(a),r.at[1]+r.radius*std::cos(a),(*l)[i][2]+((*l)[(i+1)%n][2]-(*l)[i][2])*e});}l=&flat;}}
        if(l->empty()){const int n=r.radius<8?32:r.radius<60?64:96;for(int i=0;i<n;++i){const double a=i*6.283185307179586/n;flat.push_back({r.at[0]+r.radius*std::sin(a),r.at[1]+r.radius*std::cos(a),r.at[2]+.1});}l=&flat;}
        const float near=far(std::sqrt(std::pow(r.at[0]-c.at[0],2)+std::pow(r.at[1]-c.at[1],2)+std::pow(r.at[2]-c.at[2],2)));const float pulse=r.strong?.82f+.18f*float(std::sin(p.t*4)):1;
        const size_t n=l->size();
        auto open=[&](size_t i){if(r.open.empty())return 1.f;if(r.open.size()!=known||!known)return r.open[0];const float u=float(i%fine)+.5f;const size_t k=i/fine%known;return r.open[k]+(r.open[(k+1)%known]-r.open[k])*u/float(fine);};
        for(size_t i=0;i<n;++i){const auto &a=(*l)[i],&b=(*l)[(i+1)%n];if(r.wall>0)wall(a,b,r.wall*(r.strong?1.25f:1),fade((r.color&0xffffff)|0x70000000,near*pulse*open(i)*float(r.color>>24)/255));}
        for(size_t i=0;i<n;++i){const auto &a=(*l)[i],&b=(*l)[(i+1)%n];line(a,b,fade(r.color,.20f*near*open(i)),r.width*3.4f);}
        for(size_t i=0;i<n;++i){const auto &a=(*l)[i],&b=(*l)[(i+1)%n];line(a,b,fade(r.color,near*pulse*open(i)),r.width);}}
    // Where he is now, a column of light; his way fades out behind him.
    void racer(const Racer& r,std::vector<Label>& names) const {
        if(r.path.size()<2||p.t<r.path.front().first||p.t>r.path.back().first+.5)return;
        auto to=[](const Vec3& a,const Vec3& b,double u){return Vec3{a[0]+(b[0]-a[0])*u,a[1]+(b[1]-a[1])*u,a[2]+(b[2]-a[2])*u};};
        // Right in front of the camera he would fill the picture.
        auto close=[&](const Vec3& q){return float(std::clamp((std::sqrt(std::pow(q[0]-c.at[0],2)+std::pow(q[1]-c.at[1],2)+std::pow(q[2]-c.at[2],2))-3)/7,0.,1.));};
        Vec3 here=r.path.back().second,last=r.path.front().second;const double from=r.path.front().first;
        for(size_t i=1;i<r.path.size();++i){const auto &a=r.path[i-1],&b=r.path[i];const bool now=p.t<b.first;const double u=now?std::clamp((p.t-a.first)/std::max(.001,b.first-a.first),0.,1.):1;const Vec3 q=to(a.second,b.second,u);
            const float age=float(std::clamp((b.first-from)/std::max(.1,p.t-from),0.,1.));Vec3 x=last,y=q;x[2]+=.12;y[2]+=.12;const float a2=age*age*close(y);line(x,y,fade(r.color,.55f*a2),3.4f*age);line(x,y,fade(r.color,.16f*a2),13*age);
            last=here=q;if(now)break;}
        const float seen_=close(here);if(seen_<.02f)return;auto thin=[&](uint32_t v){return (v&0xffffff)|uint32_t(float(v>>24)*seen_)<<24;};
        Ring body;body.at=here;body.radius=.34f;body.color=thin(r.color);body.width=2.2f;body.wall=1.5f;body.strong=true;ring(body);
        {const double far_=std::sqrt(std::pow(here[0]-c.at[0],2)+std::pow(here[1]-c.at[1],2));Vec3 x=here,y=here;x[2]+=1.7;y[2]+=1.7+std::clamp(far_*.09,.0,22.);if(far_>12)line(x,y,(r.color&0xffffff)|0x80000000,2);}   // to be found from afar
        Ring core=body;core.radius=.12f;core.color=thin(0xffffffff);core.wall=1.1f;core.width=1;ring(core);
        Label l;l.at={here[0],here[1],here[2]+2.35};l.text=r.name;l.sub=r.sub;l.color=r.color;l.icon=icons::Trophy;l.weight=1;names.push_back(std::move(l));}
    void path(const Line& l) const {
        std::vector<Vec3> q=l.points;if(l.closed&&q.size()>2)q.push_back(q.front());
        if(q.size()<2)return;
        auto tint=[&](size_t i){return l.open.size()==l.points.size()?fade(l.color,(l.open[i-1]+l.open[i%l.open.size()])/2):ImU32(l.color);};   // of the piece that ends at this point
        auto length=[](const Vec3& a,const Vec3& b){return std::sqrt(std::pow(a[0]-b[0],2)+std::pow(a[1]-b[1],2)+std::pow(a[2]-b[2],2));};
        if(!l.flows)for(size_t i=1;i<q.size();++i){line(q[i-1],q[i],fade(tint(i),.2f),l.width*3);line(q[i-1],q[i],tint(i),l.width);}
        else{double all=0;for(size_t i=1;i<q.size();++i)all+=length(q[i-1],q[i]);
            const double dash=std::max(1.6,all/90),step=dash*1.8;double at=std::fmod(p.t*dash*1.6,step)-step;   // it runs the way the line goes
            for(size_t i=1;i<q.size();++i){line(q[i-1],q[i],fade(tint(i),.22f),l.width);
                const double len=length(q[i-1],q[i]);if(len<.01)continue;
                auto part=[&](double u){Vec3 v;for(size_t n=0;n<3;++n)v[n]=q[i-1][n]+(q[i][n]-q[i-1][n])*std::clamp(u/len,0.,1.);return v;};
                double u=at;for(;u<len;u+=step)if(u+dash>0)line(part(u),part(u+dash),tint(i),l.width);
                at=u-len;if(at>0)at-=step;}}
        if(l.arrow){const auto &b=q.back(),&a=q[q.size()-2];const double x=b[0]-a[0],y=b[1]-a[1],n=std::hypot(x,y);if(n<.1)return;const double ux=x/n,uy=y/n,s=std::clamp(n*.25,.8,3.);
            line(b,{b[0]-ux*s-uy*s*.55,b[1]-uy*s+ux*s*.55,b[2]},l.color,l.width);line(b,{b[0]-ux*s+uy*s*.55,b[1]-uy*s-ux*s*.55,b[2]},l.color,l.width);}}
    // A mesh of rings round a place of the picture, each with its own share of the colour; what somebody stands in front of is left out.
    template<size_t R> void rings(const ImVec2& o,float r,double z,ImU32 col,const float (&far_)[R],const float (&a)[R],float much,float squeeze=1) const {
        const int n=r>40?40:r>14?28:16;const auto uv=ImGui::GetFontTexUvWhitePixel();const bool near=cover.touches(o.x-r*far_[R-1],o.y-r*far_[R-1],o.x+r*far_[R-1],o.y+r*far_[R-1]);
        p.d->PrimReserve(n*int(R-1)*6,n*int(R));const auto first=ImDrawIdx(p.d->_VtxCurrentIdx);
        for(size_t g=0;g<R;++g)for(int i=0;i<n;++i){const float an=float(i)*6.2831853f/float(n),x=o.x+std::cos(an)*r*far_[g]*squeeze,y=o.y+std::sin(an)*r*far_[g];p.d->PrimWriteVtx({x,y},uv,fade(col,a[g]*much*(near?cover.clear(x,y,z):1)));}
        for(size_t g=0;g+1<R;++g)for(int i=0;i<n;++i){const int j=(i+1)%n,A=int(g)*n;for(int v:{A+i,A+j,A+n+j,A+i,A+n+j,A+n+i})p.d->PrimWriteIdx(ImDrawIdx(first+v));}}
    // A crystal in its colour, in front of the game's own ones, which are all of one gold: six sides, a point at each end, turning.
    void facets(const Vec3& at,float radius,uint32_t col,float much) const {
        const double turn=p.t*.75+at[0]*.6+at[1]*.35;Vec3 q[8];for(int i=0;i<6;++i){const double a=turn+i*1.0471975512;q[i]={at[0]+radius*.62*std::cos(a),at[1]+radius*.62*std::sin(a),at[2]+radius*.12*(i%2?1:-1)};}
        q[6]={at[0],at[1],at[2]+radius*1.25};q[7]={at[0],at[1],at[2]-radius*1.15};
        const auto uv=ImGui::GetFontTexUvWhitePixel();for(int s=0;s<2;++s)for(int i=0;i<6;++i){const Vec3 &a=q[i],&b=q[(i+1)%6],&t=q[6+s];Vec3 u,v;for(size_t k=0;k<3;++k){u[k]=b[k]-a[k];v[k]=t[k]-a[k];}
            Vec3 n{u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]};double l=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);if(l<1e-9)continue;if(s)l=-l;for(auto& x:n)x/=l;
            if((c.at[0]-a[0])*n[0]+(c.at[1]-a[1])*n[1]+(c.at[2]-a[2])*n[2]<=0)continue;                                 // its far side
            const float shine=float(std::clamp(.35+.5*(n[0]*.35+n[1]*-.45+n[2]*.82)+.25*std::pow(std::max(0.,n[0]*std::cos(p.t*.4)+n[1]*std::sin(p.t*.4)),6),.12,1.));const ImU32 k=shine>.6f?mix(col|0xff000000,rgb(0xFFFFFF),(shine-.6f)*1.5f):mix(rgb(0x1A1408),col|0xff000000,shine/.6f);
            const Vec3* e[3]={&a,&b,&t};p.d->PrimReserve(3,3);const auto first=ImDrawIdx(p.d->_VtxCurrentIdx);for(auto* x:e){const auto o=on(*x);p.d->PrimWriteVtx(o,uv,fade(k,much*cover.clear(o.x,o.y,depth(*x))));}for(int x=0;x<3;++x)p.d->PrimWriteIdx(ImDrawIdx(first+x));}}
    void gem(const Gem& g) const {
        Vec3 at=g.at;at[2]+=.07*std::sin(p.t*1.9+at[0]*.7+at[1]*.9);const double z=depth(at),away=std::sqrt(std::pow(at[0]-c.at[0],2)+std::pow(at[1]-c.at[1],2)+std::pow(at[2]-c.at[2],2));if(z<Near*2||away>GemsFar)return;
        const auto o=on(at);if(o.x<-200||o.x>p.w+200||o.y<-200||o.y>p.h+200)return;
        const double focal=p.w/2/std::tan(double(c.fov)*3.14159265358979/360);const float much=g.open*float(std::clamp((GemsFar-away)/90,0.,1.))*float(std::clamp((away-.6)/.8,0.,1.)),r=float(g.radius*focal/z);if(much<.01f)return;
        if(g.crystal){
            if(r>3*p.k)facets(at,g.radius,g.color,much);   // seen live pk1: the game's crystals alone do not tell one colour from another
            // Its own light, and from afar a spark that can still be seen.
            {static constexpr float F[4]={0,.3f,.65f,1},A[4]={.34f,.2f,.07f,0};rings(o,std::max(r*2.1f,9*p.k),z,g.color,F,A,much*(g.drawn?1.f:.8f));}
            if(r<9*p.k){static constexpr float F[3]={0,.45f,1},A[3]={1,.85f,0};rings(o,std::max(r*.9f,2.6f*p.k),z,mix(g.color|0xff000000,rgb(0xFFFFFF),.45f),F,A,much);}
            for(int i=0;i<2;++i){const double q=p.t*.8+at[0]*1.3+at[1]*.9+i*1.7,on_=std::pow(std::max(0.,std::sin(q*2.1)),10);if(on_<.02)continue;   // glints
                const float sx=o.x+r*.55f*float(std::sin(q*5.3+i*2)),sy=o.y-r*(.2f+.6f*float(std::cos(q*3.1+i))),s=std::clamp(r*.55f,4*p.k,17*p.k)*float(on_);const float a=much*cover.clear(sx,sy,z);
                for(int k=0;k<2;++k){const float dx=k?0:s,dy=k?s*1.35f:0,w=s*.13f;const ImVec2 v[4]={{sx-dx,sy-dy},{sx+(k?w:0),sy+(k?0:-w)},{sx+dx,sy+dy},{sx-(k?w:0),sy-(k?0:-w)}};p.d->AddConvexPolyFilled(v,4,fade(rgb(0xFFFDF4),a));}}
            return;}
        const float R=std::max(r,7*p.k)*(1+.03f*float(std::sin(p.t*2.6+at[0])));static constexpr float F[7]={0,.55f,.86f,.95f,1.f,1.05f,1.35f};const float A[7]={.12f,.09f,.22f,.75f,.95f,.42f,0};
        rings(o,R,z,g.color,F,A,much);
        if(R>16*p.k){const float a=much*cover.clear(o.x-R*.5f,o.y-R*.55f,z);p.d->PathArcTo(o,R*.8f,3.6f,4.35f,14);p.d->PathStroke(fade(rgb(0xFFFFFF),.55f*a),0,std::max(1.5f,R*.05f));}
        // Its sign: in the bubble, or a small one under it where the thing itself is in there and near.
        const float in=g.drawn?float(std::clamp((away-16)/8,0.,1.)):1,seen=much*cover.clear(o.x,o.y,z);
        if(in>.01f&&R>9*p.k){const float s=std::clamp(R*1.05f/p.k,9.f,74.f);p.icon(g.icon,o.x+1.2f*p.k,o.y+1.6f*p.k,s,rgb(0x05080B,.5f*in*seen));p.icon(g.icon,o.x,o.y,s,fade(mix(g.color|0xff000000,rgb(0xFFFFFF),.55f),in*seen));}
        if(in<.99f&&R>9*p.k){const float y=o.y+R*1.02f,a=(1-in)*much*cover.clear(o.x,y,z),b=std::clamp(R*.34f,11*p.k,17*p.k);p.d->AddCircleFilled({o.x,y},b,rgb(0x0D131A,.92f*a),24);p.d->AddCircle({o.x,y},b,fade(g.color,a),24,1.6f*p.k);p.icon(g.icon,o.x,y,b*1.15f/p.k,fade(g.color,a));}}
    // Words on a plane of their own: written flat first, then every corner of every letter is put where it is in the world.
    void sign(const Sign& s) const {
        const double dx=s.at[0]-c.at[0],dy=s.at[1]-c.at[1],flat=std::hypot(dx,dy),z=depth(s.at),away=std::sqrt(flat*flat+std::pow(s.at[2]-c.at[2],2));if(z<Near*3)return;
        const double focal=p.w/2/std::tan(double(c.fov)*3.14159265358979/360),a=s.yaw*3.14159265358979/180,fx=std::sin(a),fy=std::cos(a);
        double rx=dy/std::max(flat,.01),ry=-dx/std::max(flat,.01);if(!s.turns){rx=-fy;ry=fx;if(fx*dx+fy*dy>0){rx=-rx;ry=-ry;}}                       // its right, as whoever looks sees it: from behind it reads as well
        const float px=float(double(s.letter)*focal/z),much=s.open*std::clamp((px-5)/4,0.f,1.f)*float(std::clamp((away-1.2)/1.5,0.,1.));if(much<.01f)return;   // px: how high a letter is in the picture
        double low=s.at[2];
        if(s.look==2){   // three arrowheads that run
            const double h=double(s.letter)*.8;const Vec3 mid{s.at[0],s.at[1],s.at[2]+h};const float w=std::clamp(px*.13f,1.5f*p.k,14*p.k)/p.k;
            for(int i=0;i<3;++i){const double on_=(i-1)*h*1.5+h*.6;const Vec3 tip{mid[0]+fx*on_,mid[1]+fy*on_,mid[2]};const float beat=much*(.35f+.65f*float(std::pow(std::max(0.,std::cos(p.t*3.2-i*1.1)),2)));
                for(int k=0;k<4;++k){const double up=k==0?h*.8:k==1?-h*.8:0,side=k==2?h*.8:k==3?-h*.8:0;const Vec3 end{tip[0]-fx*h+fy*side,tip[1]-fy*h-fx*side,tip[2]+up};line(tip,end,rgb(0x081018,.35f*beat),w*2.1f);line(tip,end,fade(s.color,.25f*beat),w*3);line(tip,end,fade(mix(s.color|0xff000000,rgb(0xFFFFFF),.25f),beat),w);}}
            low+=h*2.6;}
        const auto lines=signkinds::lines(s.text);if(lines.empty())return;
        // As large as it is written, so that the letters are sharp: capitals are seven tenths of a line's size.
        float size=120;for(float q:{20.f,32.f,50.f,80.f})if(q*.7f>=px*.9f){size=q;break;}
        const double metre=double(s.letter)/(size*.7);const float row=size*1.2f,high=row*float(lines.size());float wide=0;for(auto& l:lines)wide=std::max(wide,p.wide(p.f.bold,size/p.k,l));
        const auto there=[&](float x,float y){const double u=x*metre,v=(high-y)*metre;return Vec3{s.at[0]+rx*u,s.at[1]+ry*u,low+v};};
        if(s.look==1){const float m=size*.45f,x=wide/2+m;const Vec3 q[4]={there(-x,-m*.6f),there(x,-m*.6f),there(x,high+m*.5f),there(-x,high+m*.5f)};bool all=true;for(auto& v:q)all=all&&depth(v)>Near;
            if(all){constexpr int N=16;const auto uv=ImGui::GetFontTexUvWhitePixel();p.d->PrimReserve(N*6,(N+1)*2);const auto first=ImDrawIdx(p.d->_VtxCurrentIdx);   // in strips, so that a person before it is left out finely enough
                for(int i=0;i<=N;++i)for(int j:{0,1}){const Vec3 v=there(-x+2*x*float(i)/N,j?high+m*.5f:-m*.6f);const auto o=on(v);p.d->PrimWriteVtx(o,uv,rgb(0x0B1016,.86f*much*cover.clear(o.x,o.y,depth(v))));}
                for(int i=0;i<N;++i)for(int k:{0,1,3,0,3,2})p.d->PrimWriteIdx(ImDrawIdx(first+i*2+k));
                for(int i=0;i<4;++i)line(q[i],q[(i+1)%4],fade(s.color,.8f*much),std::clamp(px*.05f,1.f*p.k,5*p.k)/p.k);}}
        const int first=p.d->VtxBuffer.Size;p.d->PushClipRect({-30000,-30000},{30000,30000},false);
        const ImU32 main=mix(s.color|0xff000000,rgb(0xFFFFFF),s.look==1?.55f:.4f);const float glow=size*.045f;
        for(size_t i=0;i<lines.size();++i){const float y=row*float(i);
            if(s.look!=1)for(int g=0;g<8;++g){const float q=float(g)*.7853982f;p.text(p.f.bold,size/p.k,std::cos(q)*glow*1.25f,y+std::sin(q)*glow*1.25f,rgb(0x081018,.17f),lines[i],.5f);}   // a dark edge: light letters before a bright sky
            if(px>12&&s.look!=1)for(int g=0;g<(px>20?16:8);++g){const float q=float(g)*.7853982f+(g>7?.39f:0),far_=glow*(g>7?3.4f:1.6f);p.text(p.f.bold,size/p.k,std::cos(q)*far_,y+std::sin(q)*far_,fade(s.color,g>7?.05f:.10f),lines[i],.5f);}   // it shines
            p.text(p.f.bold,size/p.k,0,y,main,lines[i],.5f);}
        p.d->PopClipRect();
        for(int i=first;i+3<p.d->VtxBuffer.Size;i+=4){bool all=true;Vec3 q[4];for(int k=0;k<4;++k){const auto& v=p.d->VtxBuffer[i+k].pos;q[k]=there(v.x,v.y);all=all&&depth(q[k])>Near;}
            for(int k=0;k<4;++k){auto& v=p.d->VtxBuffer[i+k];if(!all){v.pos={-9000,-9000};v.col&=0xffffff;continue;}v.pos=on(q[k]);v.col=fade(v.col,much*cover.clear(v.pos.x,v.pos.y,depth(q[k])));}}}
    void pop(const Pop& q) const {
        const float u=float((p.t-q.when)/PopSeconds);if(u<0||u>1)return;
        const double z=depth(q.at);if(z<Near)return;const auto o=on(q.at);const float a=(1-u)*(1-u),e=1-(1-u)*(1-u),k=p.k,s=float(std::clamp(9/z,.35,1.3));
        p.d->AddCircle(o,(16+92*e)*k*s,fade(q.color,.9f*a),48,(6*(1-u)+1)*k);p.d->AddCircle(o,(8+60*e)*k*s,fade(rgb(0xFFFFFF),.5f*a),40,(3*(1-u)+.6f)*k);
        for(int i=0;i<9;++i){const float an=float(i)*.698f+float(q.at[0]);const float d0=(14+78*e)*k*s,d1=d0+(16*(1-u))*k*s;p.d->AddLine({o.x+std::cos(an)*d0,o.y+std::sin(an)*d0},{o.x+std::cos(an)*d1,o.y+std::sin(an)*d1},fade(q.color,a),2.2f*k);}
        if(!q.text.empty())p.text(p.f.bold,25,o.x,std::clamp(o.y-(54+46*e)*k,70*k,p.h-220*k),fade(mix(q.color,Text,.55f),std::min(1.f,(1-u)*2.2f)),q.text,.5f,0,true);}
    void labels(const std::vector<Label>& all) const {
        struct At { const Label* l;ImVec2 q;double z;ImVec4 r; };std::vector<At> v;
        for(auto& l:all){const auto s=project(c,l.at,p.w,p.h);if(s[2]<Near||s[0]<-200||s[0]>p.w+200||s[1]<-100||s[1]>p.h+100)continue;v.push_back({&l,{float(s[0]),float(s[1])},s[2],{}});}
        std::sort(v.begin(),v.end(),[](const At& a,const At& b){return a.l->weight!=b.l->weight?a.l->weight>b.l->weight:a.z<b.z;});
        const float k=p.k;std::vector<ImVec4> taken{{p.w/2-90*k,p.h/2-30*k,p.w/2+90*k,p.h/2+70*k}};std::vector<At> shown;   // the middle is the hand's
        for(auto& a:v){const auto& l=*a.l;const bool small=l.weight==0;const float size=l.weight==2?19.f:17.f,H=(small?26.f:34.f)*k;const std::string text=p.fit(p.f.bold,size,l.text,260*k);
            const float W=H+(small&&l.text.size()>3?p.wide(p.f.bold,15,text)+14*k:small?0:p.wide(p.f.bold,size,text)+14*k+(l.sub.empty()?0:p.wide(p.f.text,15,l.sub)+8*k));
            a.r={a.q.x-W/2,a.q.y-H-6*k,a.q.x+W/2,a.q.y-6*k};bool hit=false;for(auto& t:taken)hit|=a.r.x<t.z+4*k&&a.r.z>t.x-4*k&&a.r.y<t.w+2*k&&a.r.w>t.y-2*k;
            if(l.weight==2&&a.r.x<p.w/2+40*k&&a.r.z>p.w/2-40*k&&a.r.w>p.h/2-26*k&&a.r.y<p.h/2+30*k){const float up=a.r.w-(p.h/2-26*k);a.r.y-=up;a.r.w-=up;}   // not over the hand
            if(hit&&l.weight<2){a.r={a.q.x-7*k,a.q.y-20*k,a.q.x+7*k,a.q.y-6*k};a.z=-a.z;}   // no room: only a dot
            else taken.push_back(a.r);
            shown.push_back(a);}
        for(auto i=shown.rbegin();i!=shown.rend();++i){const auto& a=*i;const auto& l=*a.l;const float near=l.weight==2?1:far(std::fabs(a.z));
            if(a.z<0){p.d->AddCircleFilled({a.q.x,a.q.y-13*k},6*k,fade(Glass,near));p.d->AddCircleFilled({a.q.x,a.q.y-13*k},3.5f*k,fade(l.color,near));continue;}
            const float H=a.r.w-a.r.y,W=a.r.z-a.r.x;const bool small=l.weight==0;
            p.d->AddTriangleFilled({a.q.x-5*k,a.r.w-1},{a.q.x+5*k,a.r.w-1},{a.q.x,a.r.w+6*k},fade(Glass,near));
            p.box(a.r.x,a.r.y,W,H,fade(Glass,near),H/2);p.edge(a.r.x,a.r.y,W,H,fade(l.color,near*(l.weight==2?1:.35f)),H/2,l.weight==2?2*k:1);
            p.d->AddCircleFilled({a.r.x+H/2,a.r.y+H/2},H/2-4*k,fade((l.color&0xffffff)|0x38000000,near));
            if(small&&l.text.size()<=3){p.text(p.f.bold,15,a.r.x+H/2,a.r.y+3*k,fade(l.color,near),l.text,.5f);continue;}
            p.icon(l.icon,a.r.x+H/2,a.r.y+H/2,small?13:17,fade(l.color,near));const float size=small?15.f:l.weight==2?19.f:17.f;const std::string text=p.fit(p.f.bold,size,l.text,260*k);
            const float tx=a.r.x+H+1*k,ty=a.r.y+(H-size*1.33f*k)/2-.5f*k;p.text(p.f.bold,size,tx,ty,fade(Text,near),text);
            if(!small&&!l.sub.empty())p.text(p.f.text,15,tx+p.wide(p.f.bold,size,text)+8*k,a.r.y+(H-20*k)/2,fade(Soft,near),l.sub);}}
};
// Where he has to go next while it is out of the picture: its name at the edge, and an arrow the way he has to turn.
void goal(const Pen& p,const Camera& c,const std::optional<Goal>& g){
    const auto at=g?pointer(c,g->at,p.w,p.h):std::nullopt;const float in=p.ease("goal",at?1.f:0.f,9,0);if(!at||in<.02f)return;
    const float k=p.k,H=34*k;const std::string text=p.fit(p.f.bold,19,g->text,240*k);const float W=H+p.wide(p.f.bold,19,text)+14*k+(g->sub.empty()?0:p.wide(p.f.text,15,g->sub)+8*k);
    const float dx=float(at->dx),dy=float(at->dy),x=std::clamp(float(at->x),W/2+44*k,p.w-W/2-44*k),y=float(at->y),beat=.5f+.5f*float(std::sin(p.t*4));
    // The arrow stands beyond the name on the way there, with a dark edge: it has to be seen before a bright sky as well.
    const float reach=std::min(std::fabs(dx)>.01f?W/2/std::fabs(dx):1e9f,std::fabs(dy)>.01f?H/2/std::fabs(dy):1e9f)+(16+3*beat)*k,ax=x+dx*reach,ay=y+dy*reach;
    auto arrow=[&](float s,ImU32 col){auto at_=[&](float f,float w){return ImVec2{ax+(dx*f-dy*w)*s,ay+(dy*f+dx*w)*s};};   // notched behind, so that one sees which of its corners goes ahead
        p.d->AddTriangleFilled(at_(1.35f,0),at_(-.75f,.95f),at_(-.25f,0),col);p.d->AddTriangleFilled(at_(1.35f,0),at_(-.25f,0),at_(-.75f,-.95f),col);};
    arrow(21*k,fade(Glass,in*.8f));arrow(14.5f*k,fade(g->color,in));
    p.box(x-W/2,y-H/2,W,H,fade(Glass,in),H/2);p.edge(x-W/2,y-H/2,W,H,fade(g->color,in),H/2,2*k);
    p.d->AddCircleFilled({x-W/2+H/2,y},H/2-4*k,fade((g->color&0xffffff)|0x38000000,in));p.icon(g->icon,x-W/2+H/2,y,17,fade(g->color,in));
    const float tx=x-W/2+H+1*k;p.text(p.f.bold,19,tx,y-13*k,fade(Text,in),text);if(!g->sub.empty())p.text(p.f.text,15,tx+p.wide(p.f.bold,19,text)+8*k,y-10*k,fade(Soft,in),g->sub);}
void job(const Pen& p,const Scene& s){
    const float k=p.k,x=40*k,y=36*k;float chips=0;for(auto& c:s.chips)chips+=p.wide(p.f.text,16,c.text)+44*k;
    const float W=std::max({chips+32*k-8*k,p.wide(p.f.bold,28,s.title)+48*k,p.wide(p.f.text,17,s.status)+70*k,300*k}),H=136*k;
    p.glass(x,y,W,H,14*k);p.text(p.f.bold,28,x+22*k,y+12*k,Text,s.title);
    float cx=x+20*k;for(auto& c:s.chips){const float w=p.wide(p.f.text,16,c.text)+36*k;p.box(cx,y+56*k,w,28*k,(c.tint&0xffffff)|0x22000000,14*k);p.icon(c.icon,cx+15*k,y+70*k,14,c.tint);p.text(p.f.text,16,cx+27*k,y+59.5f*k,mix(c.tint,Text,.45f),c.text);cx+=w+8*k;}
    const ImU32 c=s.ready?Good:Gold;const float beat=s.ready?1:.6f+.4f*float(std::sin(p.t*3));p.d->AddCircleFilled({x+28*k,y+110*k},5*k,c);p.d->AddCircle({x+28*k,y+110*k},9*k,fade(c,.45f*beat),0,2*k);p.text(p.f.text,17,x+46*k,y+99*k,s.ready?mix(Good,Text,.5f):mix(Gold,Text,.55f),s.status);}
void keys(const Pen& p,const Scene& s,float y,float mid){
    const float k=p.k;float all=0;for(auto& b:s.keys)all+=std::max(26*k,p.wide(p.f.bold,15,b.first)+14*k)+p.wide(p.f.text,16,b.second)+30*k;
    float x=mid-(all-22*k)/2;for(auto& b:s.keys){x+=p.cap(b.first,x,y)+8*k;p.text(p.f.text,16,x,y+2*k,rgb(0xDCE8EF),b.second,0,0,true);x+=p.wide(p.f.text,16,b.second)+22*k;}}
// Every key, on one card in the middle.
void sheets(const Pen& p,const Scene& s){
    static std::vector<Sheet> last;static std::pair<std::string,std::string> foot;const float in=p.ease("sheets",s.sheets.empty()?0.f:1.f,18,0);if(!s.sheets.empty()){last=s.sheets;foot=s.sheetsEnd;}if(in<.01f||last.empty())return;
    const float k=p.k,row=33*k,head=46*k,gap=20*k;float cap=0,col=0;for(auto& g:last)for(auto& r:g.rows)cap=std::max(cap,p.wide(p.f.bold,15,r.first)+34*k);for(auto& g:last)for(auto& r:g.rows)col=std::max(col,cap+p.wide(p.f.text,17,r.second)+14*k);
    // Two columns as even as the groups allow, in their order.
    auto tall=[&](size_t a,size_t b){float h=0;for(size_t i=a;i<b;++i)h+=head+float(last[i].rows.size())*row+(i+1<b?gap:0);return h;};
    size_t cut=1;for(size_t i=1;i<last.size();++i)if(std::max(tall(0,i),tall(i,last.size()))<std::max(tall(0,cut),tall(cut,last.size())))cut=i;
    const float H=std::max(tall(0,cut),tall(cut,last.size()))+100*k,W=2*col+110*k,x=(p.w-W)/2,y=std::max(20*k,(p.h-H)/2)+(1-in)*14*k;
    p.d->AddRectFilled({0,0},{p.w,p.h},rgb(0x04070A,.55f*in));p.glass(x,y,W,H,20*k,in);
    for(int c=0;c<2;++c){float cx=x+32*k+float(c)*(col+46*k),cy=y+26*k;
        for(size_t i=c?cut:0;i<(c?last.size():cut);++i){p.text(p.f.bold,20,cx,cy,fade(Accent,in),last[i].title);cy+=head;
            for(auto& r:last[i].rows){p.cap(r.first,cx,cy-4*k,in);p.text(p.f.text,17,cx+cap,cy-2*k,fade(rgb(0xDCE8EF),in),r.second);cy+=row;}cy+=gap;}}
    p.d->AddLine({x+W/2,y+30*k},{x+W/2,y+H-62*k},fade(Hair,in),1);
    const std::string& end=foot.second;const float w=p.wide(p.f.bold,15,foot.first)+14*k+8*k+p.wide(p.f.text,16,end),ex=p.w/2-w/2,ey=y+H-42*k;const float c=p.cap(foot.first,ex,ey,in);p.text(p.f.text,16,ex+c+8*k,ey+2.5f*k,fade(Soft,in),end);}
// The first flights: what to try, under the job, ticked off as he does it. How much room it takes there.
float steps(const Pen& p,const Scene& s){
    static Steps last;const float in=p.ease("steps",s.steps.rows.empty()?0.f:1.f,10,0);if(!s.steps.rows.empty())last=s.steps;if(in<.01f||last.rows.empty())return 0;
    const float k=p.k,row=34*k,y=(last.right?64:190)*k;float cap=0,wide=0;for(auto& r:last.rows){cap=std::max(cap,p.wide(p.f.bold,15,r.key)+14*k);wide=std::max(wide,p.wide(p.f.text,17,r.text));}
    const float W=std::max(cap+wide+82*k,p.wide(p.f.bold,20,last.title)+48*k),H=float(last.rows.size())*row+58*k,x=last.right?p.w-W-40*k+(1-in)*24*k:40*k-(1-in)*24*k;p.glass(x,y,W,H,16*k,in);p.text(p.f.bold,20,x+22*k,y+13*k,fade(Accent,in),last.title);
    float ry=y+49*k;for(size_t i=0;i<last.rows.size();++i){const auto& r=last.rows[i];const float on=p.ease("step"+std::to_string(i)+(last.rows.size()>1?"":"end"),r.done?1.f:0.f,9,0);
        p.d->AddCircle({x+31*k,ry+11*k},8.5f*k,fade(mix(Faint,Good,on),in),0,1.8f*k);if(on>.02f)p.icon(0xE73E,x+31*k,ry+11*k,12,fade(Good,in*on));
        p.cap(r.key,x+52*k,ry-1*k,in*(1-.55f*on));p.text(p.f.text,17,x+52*k+cap+10*k,ry,fade(mix(Text,Soft,on),in*(1-.35f*on)),r.text);ry+=row;}
    return last.right?0:(H+14*k)*in;}
// What the others say and do while he builds, under the job: the newest below, each gone after a while.
void news(const Pen& p,const Scene& s){
    const float k=p.k;float y=190*k+steps(p,s);
    for(auto& n:s.news){const float age=float(p.t-n.at),left=float(NewsSeconds)-age;if(age<0||left<=0)continue;const float in=std::min(1.f,age*6),out=std::min(1.f,left*2),a=in*out;
        const auto m=p.measure(p.f.text,17,n.text,380);const float W=m.x+38*k,H=m.y+16*k,x=40*k-(1-in)*16*k;
        p.box(x,y,W,H,fade(rgb(0x0D131A,.78f),a),10*k);p.box(x,y+7*k,3.5f*k,H-14*k,fade(n.color|0xff000000,a),1.7f*k);p.text(p.f.text,17,x+18*k,y+7.5f*k,fade(Text,a),n.text,0,380);y+=(H+7*k)*out;}}
void bar(const Pen& p,const Scene& s){
    if(s.bar.empty())return;
    const float k=p.k,side=66*k,gap=8*k,pad=12*k;const float W=side*float(s.bar.size())+gap*float(s.bar.size()-1)+pad*2,H=side+pad*2,x=(p.w-W)/2,y=p.h-68*k-H;
    p.glass(x,y,W,H,18*k);
    for(size_t i=0;i<s.bar.size();++i){const auto& c=s.bar[i];const bool on=i==s.slot;const float up=p.ease("slot"+std::to_string(i),on?1.f:0.f,18);const float g=up*5*k,sx=x+pad+float(i)*(side+gap)-g,sy=y+pad-g-up*4*k,S=side+2*g;
        p.box(sx,sy,S,S,mix(rgb(0x1A242E,.9f),mix(rgb(0x1A242E),c.tint|0xff000000,.26f),up),12*k);if(up>.02f)p.edge(sx,sy,S,S,fade(c.tint,up),12*k,2.2f*k);
        p.icon(c.icon,sx+S/2,sy+S/2+2*k,30+up*4,mix(fade(c.tint,.85f),c.tint,up));p.text(p.f.bold,12,sx+7*k,sy+4*k,on?c.tint:Faint,std::to_string(i+1));}
    const auto& c=s.bar[std::min(s.slot,s.bar.size()-1)];
    if(!s.panel.open){p.text(p.f.bold,20,p.w/2,y-58*k,Text,c.name,.5f,0,true);p.text(p.f.text,16,p.w/2,y-31*k,rgb(0xC6D5DE),c.text,.5f,0,true);}}
void reticle(const Pen& p,const Scene& s){
    const float k=p.k,x=p.w/2,y=p.h/2;const float on=p.ease("able",s.able?1.f:0.f,16);const ImU32 c=mix(rgb(0xFFFFFF,.55f),Accent,on);const float r=(9+3*on)*k;
    p.d->AddCircle({x,y},r+1.5f*k,rgb(0,.45f),0,4*k);p.d->AddCircle({x,y},r,c,0,2*k);p.d->AddCircleFilled({x,y},2.4f*k,c);
    for(int i=0;i<4;++i){const float a=float(i)*1.5707963f,ca=std::cos(a),sa=std::sin(a),i0=r+4*k,i1=r+(8+4*on)*k;p.d->AddLine({x+ca*i0,y+sa*i0},{x+ca*i1,y+sa*i1},c,2*k);}
    if(!s.action.empty()){const float w=p.wide(p.f.bold,18,s.action);p.box(x-w/2-14*k,y+34*k,w+28*k,32*k,rgb(0x0D131A,.72f),16*k);p.text(p.f.bold,18,x,y+37.5f*k,s.able?Text:Soft,s.action,.5f);}}
void panel(const Pen& p,const Panel& given){
    static Panel last;const float in=p.ease("panel",given.open?1.f:0.f,16,0);if(given.open)last=given;if(in<.01f)return;
    const Panel& s=last;const float k=p.k,W=390*k,row=54*k;const size_t shown=std::min<size_t>(s.rows.size(),std::max(3,int((p.h/k-520)/54)));
    const float help=s.help.empty()?0:p.measure(p.f.text,16,s.help,330).y+34*k;const float H=104*k+float(shown)*row+help+(s.rows.empty()?0:6*k),x=p.w-(40*k+W)*in+(1-in)*40*k,y=std::max(150*k,(p.h-H)/2-60*k);
    p.glass(x,y,W,H,16*k,in);p.tile(s.icon,x+22*k,y+22*k,56*k,s.tint,in,14);p.text(p.f.bold,24,x+94*k,y+20*k,fade(Text,in),p.fit(p.f.bold,24,s.title,W-116*k));p.text(p.f.text,16,x+94*k,y+52*k,fade(Soft,in),s.sub);
    const float top=y+100*k;p.d->AddLine({x+22*k,top},{x+W-22*k,top},fade(Hair,in),1);
    const size_t first=s.rows.size()<=shown?0:std::min(s.row>=shown-1?s.row-(shown-1)+(s.row+1<s.rows.size()?1:0):size_t(0),s.rows.size()-shown);
    const float ay=p.ease("panelrow"+s.title,float(s.row-first),22);
    if(!s.rows.empty()){const float ry=top+3*k+ay*row;p.box(x+10*k,ry+2*k,W-20*k,row-4*k,fade((s.tint&0xffffff)|0x24000000,in),10*k);p.box(x+10*k,ry+14*k,3.5f*k,row-28*k,fade(s.tint,in),2*k);}
    for(size_t i=0;i<shown;++i){const auto& r=s.rows[first+i];const bool on=first+i==s.row;const float ry=top+3*k+float(i)*row,right=x+W-26*k;
        const bool slider=r.part>=0;p.text(on?p.f.bold:p.f.text,18,x+28*k,ry+(slider?7:14)*k,fade(on?Text:rgb(0xC9D7E0),in),r.label);
        if(r.toggle){const float a=p.ease("sw"+s.title+r.label,r.on?1.f:0.f,20),w=46*k,h=25*k,sx=right-w,sy=ry+(row-h)/2;p.box(sx,sy,w,h,fade(mix(rgb(0x33404C),s.tint|0xff000000,a*.85f),in),h/2);p.d->AddCircleFilled({sx+h/2+a*(w-h),sy+h/2},h/2-3.5f*k,fade(Text,in));continue;}
        const ImU32 vc=fade(r.changed||on?mix(s.tint|0xff000000,Text,.35f):Text,in);const std::string shown_=p.fit(p.f.bold,18,r.value,right-x-28*k-p.wide(p.f.bold,18,r.label)-(on?52:18)*k);const float vw=p.wide(p.f.bold,18,shown_);   // what somebody says may be longer than its row
        if(slider){p.text(p.f.bold,18,right,ry+7*k,vc,r.value,1);const float bx=x+28*k,bw=right-bx,by=ry+37*k,f=p.ease("bar"+s.title+r.label,r.part,20);p.box(bx,by,bw,4*k,fade(rgb(0x33404C),in),2*k);p.box(bx,by,std::max(4*k,bw*f),4*k,fade(on?s.tint:rgb(0x8FA3B0),in),2*k);if(on)p.d->AddCircleFilled({bx+std::max(4*k,bw*f),by+2*k},7*k,fade(s.tint,in));}
        else{const float r0=right-(on?20*k:0);p.text(p.f.bold,18,r0,ry+14*k,vc,shown_,1);if(on){p.text(p.f.bold,18,right,ry+14*k,fade(s.tint,in),">",1);p.text(p.f.bold,18,r0-vw-10*k,ry+14*k,fade(s.tint,in),"<",1);}}}
    if(s.rows.size()>shown){const float th=float(shown)*row-12*k,f=float(shown)/float(s.rows.size());p.box(x+W-9*k,top+9*k+th*float(first)/float(s.rows.size()),3*k,th*f,fade(rgb(0x8FA3B0,.7f),in),2*k);}
    if(help>0){const float hy=y+H-help;if(!s.rows.empty())p.d->AddLine({x+22*k,hy},{x+W-22*k,hy},fade(Hair,in),1);p.text(p.f.text,16,x+28*k,hy+14*k,fade(Soft,in),s.help,0,334);}}
void toast(const Pen& p,const Scene& s){
    static std::string words;static bool good=false;static uint64_t of=0;const bool on=!s.say.empty();if(on){if(of!=s.saidAt||words!=s.say){Pen::eased()["toast"]=std::min(Pen::eased()["toast"],.35f);of=s.saidAt;}words=s.say;good=s.good;}
    const float a=p.ease("toast",on?1.f:0.f,13,0);if(a<.01f||words.empty())return;
    std::string t=words;t[0]=char(t[0]>='a'&&t[0]<='z'?t[0]-32:t[0]);const float k=p.k,w=std::min(900*k,p.wide(p.f.text,18,t))+72*k,x=(p.w-w)/2,y=(24+22*a)*k;const ImU32 c=good?Good:Bad;t=p.fit(p.f.text,18,t,900*k);
    p.glass(x,y,w,46*k,23*k,a);p.d->AddCircleFilled({x+25*k,y+23*k},13*k,fade((c&0xffffff)|0x30000000,a));p.icon(good?icons::Tick:icons::Warn,x+25*k,y+23*k,14,fade(c,a));p.text(p.f.text,18,x+50*k,y+10.5f*k,fade(Text,a),t);}
// A job's places from above.
void plan(const Pen& p,const Plan& m,float x,float y,float w,float in){
    const float k=p.k,h=w/PlanWide;auto& d=*p.d;auto at=[&](float a,float b){return ImVec2{x+a*w,y+b*h};};
    p.box(x,y,w,h,fade(rgb(0x0C131A),in),12*k);d.PushClipRect({x,y},{x+w,y+h},true);
    for(int i=1;i<6;++i)d.AddLine(at(float(i)/6,0),at(float(i)/6,1),fade(0x10ffffff,in),1);
    for(int i=1;i<4;++i)d.AddLine(at(0,float(i)/4),at(1,float(i)/4),fade(0x10ffffff,in),1);
    for(auto& b:m.blocks){const ImVec2 q[4]={at(b[0][0],b[0][1]),at(b[1][0],b[1][1]),at(b[2][0],b[2][1]),at(b[3][0],b[3][1])};d.AddConvexPolyFilled(q,4,fade(rgb(0x6F7F8B,.55f),in));d.AddPolyline(q,4,fade(rgb(0xA9B8C2,.8f),in),ImDrawFlags_Closed,1*k);}
    for(auto& q:m.dots)if(q.zone){d.AddCircleFilled(at(q.x,q.y),q.r*w,fade((q.color&0xffffff)|0x30000000,in),48);d.AddCircle(at(q.x,q.y),q.r*w,fade((q.color&0xffffff)|0xC0000000,in),48,1.6f*k);}
    for(size_t i=0;i+1<m.way.size();++i)d.AddLine(at(m.way[i][0],m.way[i][1]),at(m.way[i+1][0],m.way[i+1][1]),fade(rgb(0x8BE0FF,.6f),in),2*k);
    for(auto& q:m.dots)if(!q.zone){const auto c=at(q.x,q.y);if(q.mark){d.AddCircleFilled(c,7.5f*k,fade(rgb(0x0C131A),in),24);d.AddCircleFilled(c,5.5f*k,fade(q.color,in),24);}else d.AddCircleFilled(c,std::max(3.2f*k,q.r*w),fade(q.color,in),20);}
    d.PopClipRect();p.edge(x,y,w,h,fade(Hair,in),12*k,1);
    if(!m.across.empty())p.text(p.f.text,13,x+w-10*k,y+h-22*k,fade(Soft,in),common::tongue::say(m.across),1);
    p.text(p.f.bold,12,x+w/2,y+5*k,fade(Faint,in),"N",.5f);}
// A card's words as far as two lines hold them, "..." where they were cut: at a word where there are words. Measured once for a text: it is asked for in every frame.
const std::string& twoLines(const Pen& p,const std::string& text,float wrap){
    static std::map<std::string,std::string> kept;static float of=0;if(of!=p.k||kept.size()>400){kept.clear();of=p.k;}
    const auto key=std::to_string(int(wrap*8))+"|"+text;if(const auto i=kept.find(key);i!=kept.end())return i->second;
    auto fits=[&](const std::string& t){return p.measure(p.f.text,15,t+"...",wrap).y<=42*p.k;};
    std::string t=text;
    if(!fits(t)){size_t least=0,most=unicode::characters(text);while(least+1<most){const size_t m=(least+most)/2;(fits(unicode::first(text,m))?least:most)=m;}   // the longest beginning that fits
        t=unicode::first(text,least);if(const auto space=t.find_last_of(' ');space!=std::string::npos&&space+24>t.size())t.resize(space);t+="...";}
    return kept.emplace(key,t).first->second;}
void mouse(const Pen& p,float x,float y,float a){const float k=p.k;const ImVec2 q[]={{x,y},{x,y+24*k},{x+6*k,y+18.5f*k},{x+10.5f*k,y+27*k},{x+14*k,y+25*k},{x+9.8f*k,y+17*k},{x+17*k,y+16.5f*k}};p.d->AddConcavePolyFilled(q,7,fade(Text,a));p.d->AddPolyline(q,7,fade(Ink,a),ImDrawFlags_Closed,1.6f*k);}
void catalogue(const Pen& p,const Scene& s){
    static Catalogue last;const auto& given=s.catalogue;const float in=p.ease("catalogue",given.open?1.f:0.f,18,0);if(given.open)last=given;if(in<.01f)return;
    const auto& c=last;const auto l=Layout::of(p.w,p.h,c.shelves.size());const float k=p.k;const float dy=(1-in)*18*k;auto& d=*p.d;
    const float clear=p.ease("through",c.through&&given.open?1.f:0.f,7);
    d.AddRectFilled({0,0},{p.w,p.h},rgb(0x04070A,.62f*in*(1-clear)));p.glass(l.window.x,l.window.y+dy,l.window.w,l.window.h,22*k,in*(1-.72f*clear));
    if(clear>.01f)p.box(l.shelves.x-12*k,l.window.y+12*k+dy,l.shelves.w+24*k,l.shelves.y-l.window.y+float(c.shelves.size())*l.shelfH-2*k,fade(rgb(0x0B1218,.88f),in*clear),16*k);   // the names of the shelves read over a bright sky too
    p.text(p.f.bold,30,l.shelves.x+2*k,l.window.y+26*k+dy,fade(Text,in),c.title);
    // The search.
    {const bool on=!c.search.empty();const auto& b=l.search;p.box(b.x,b.y+dy,b.w,b.h,fade(rgb(0x060A0E,.7f),in),12*k);p.edge(b.x,b.y+dy,b.w,b.h,fade(on?Accent:Hair,in),12*k,on?1.6f*k:1);p.icon(icons::Search,b.x+23*k,b.y+b.h/2+dy,16,fade(on?Accent:Soft,in));
     p.text(p.f.text,18,b.x+44*k,b.y+9.5f*k+dy,fade(on?Text:Faint,in),on?c.search+(std::fmod(p.t,1.)<.5?"|":""):common::tongue::say("Type to search"));}
    // The shelves.
    if(c.shelf<c.shelves.size()){const float sy=p.ease("shelf",float(c.shelf),22);const auto t=c.shelves[c.shelf].tint;p.box(l.shelves.x,l.shelves.y+sy*l.shelfH+dy,l.shelves.w,l.shelfH-4*k,fade((t&0xffffff)|0x2a000000,in),12*k);}
    for(size_t i=0;i<c.shelves.size();++i){const auto& x=c.shelves[i];const auto b=l.shelf(i);const bool on=i==c.shelf;const float my=b.y+(l.shelfH-4*k)/2+dy;p.icon(x.icon,b.x+26*k,my,21,fade(on?x.tint:mix(x.tint,Soft,.55f),in));
        p.text(on?p.f.bold:p.f.text,18,b.x+52*k,my-12.5f*k,fade(on?Text:rgb(0xBCCBD5),in),x.name);p.text(p.f.text,15,b.x+b.w-14*k,my-10.5f*k,fade(on?x.tint:Faint,in),std::to_string(x.count),1);}
    // The cards.
    const size_t first=l.firstRow(c.card,c.cards.size());
    if(c.cards.empty()){p.icon(icons::Search,l.grid.x+l.grid.w/2,l.grid.y+l.grid.h/2-50*k+dy,48,fade(Faint,in));p.text(p.f.text,20,l.grid.x+l.grid.w/2,l.grid.y+l.grid.h/2+dy,fade(Soft,in),common::tongue::say(c.search.empty()?"Nothing here right now":"Nothing is called that"),.5f);}
    for(size_t i=0;i<c.cards.size();++i){auto b=l.card(i,first);if(b.w<=0)continue;const auto& x=c.cards[i];const bool on=i==c.card;const float up=on?1.f:0.f,g=up*3*k;b.x-=g;b.y+=dy-g;b.w+=2*g;b.h+=2*g;
        if(on)p.shadow(b.x,b.y,b.w,b.h,16*k,in*.8f);
        p.box(b.x,b.y,b.w,b.h,fade(on?mix(rgb(0x1B2530),x.tint|0xff000000,.16f):rgb(0x151D26,.92f),in),16*k);p.edge(b.x,b.y,b.w,b.h,fade(on?x.tint:Hair,in),16*k,on?2.2f*k:1);
        const float side=64*k;p.tile(x.icon,b.x+16*k,b.y+16*k,side,x.tint,in,14);
        if(!x.tag.empty()){const float w=p.wide(p.f.bold,13,x.tag)+16*k;p.box(b.x+b.w-w-12*k,b.y+14*k,w,21*k,fade((x.tint&0xffffff)|0x34000000,in),10*k);p.text(p.f.bold,13,b.x+b.w-w/2-12*k,b.y+15.5f*k,fade(x.tint,in),x.tag,.5f);}
        p.text(p.f.bold,18,b.x+16*k,b.y+91*k,fade(Text,in),p.fit(p.f.bold,18,x.name,b.w-30*k));
        p.text(p.f.text,15,b.x+16*k,b.y+117*k,fade(Soft,in),twoLines(p,x.text,(b.w-30*k)/k),0,(b.w-30*k)/k);}
    const size_t all=c.cards.empty()?0:(c.cards.size()-1)/l.columns+1;if(all>l.rows){const float th=float(l.rows)*(l.cardH+l.gap)-l.gap;p.box(l.grid.x+l.grid.w+9*k,l.grid.y+th*float(first)/float(all)+dy,4*k,th*float(l.rows)/float(all),fade(rgb(0x8FA3B0,.6f),in),2*k);}
    // The one looked at.
    {const auto& b=l.detail;p.box(b.x,b.y+dy,b.w,b.h,fade(rgb(0x070B10,.62f),in),16*k);p.edge(b.x,b.y+dy,b.w,b.h,fade(Hair,in),16*k,1);
     if(c.card<c.cards.size()){const auto& x=c.cards[c.card];const float side=150*k,cx=b.x+b.w/2,top=b.y+34*k+dy;if(x.plan)plan(p,*x.plan,b.x+18*k,b.y+18*k+dy,b.w-36*k,in);
        else for(int i=4;i>=1;--i)d.AddCircleFilled({cx,top+side/2},side/2+float(i)*11*k,fade((x.tint&0xffffff)|0x10000000,in),64);if(!x.plan){d.AddCircleFilled({cx,top+side/2},side/2,fade((x.tint&0xffffff)|0x26000000,in),64);p.icon(x.icon,cx,top+side/2,86,fade(x.tint,in));}
        float y=top+side+(x.plan?46:34)*k;p.text(p.f.bold,25,cx,y,fade(Text,in),x.name,.5f);y+=44*k;const auto m=p.measure(p.f.text,18,x.text,272);p.text(p.f.text,18,b.x+(b.w-m.x)/2,y,fade(rgb(0xC4D3DD),in),x.text,0,272);
        if(!x.facts.empty()&&y+m.y+(26+44+27)*k<b.y+b.h-90*k+dy){y+=m.y+26*k;d.AddLine({b.x+30*k,y},{b.x+b.w-30*k,y},fade(Hair,in),1);const float wide_=(b.w-60*k)/k,extra=std::max(0.f,p.measure(p.f.bold,14,x.about,wide_).y-p.measure(p.f.bold,14,"A",0).y);p.text(p.f.bold,14,b.x+30*k,y+16*k,fade(x.tint,in),x.about,0,wide_);float fx=b.x+30*k,fy=y+44*k+extra;size_t from=0;
            while(from<x.facts.size()){size_t to=x.facts.find('|',from);if(to==std::string::npos)to=x.facts.size();const auto w=x.facts.substr(from,to-from);from=to+1;const float fw=p.wide(p.f.text,15,w)+20*k;if(fx+fw>b.x+b.w-24*k){fx=b.x+30*k;fy+=33*k;}
                if(fy>b.y+b.h-140*k)break;
                p.box(fx,fy+dy,fw,27*k,fade(rgb(0x1C2732),in),13.5f*k);p.text(p.f.text,15,fx+10*k,fy+3*k+dy,fade(rgb(0xD5E2EA),in),w);fx+=fw+7*k;}}
        if(!x.also.second.empty()){const float cw=std::max(26*k,p.wide(p.f.bold,15,x.also.first)+14*k),all=cw+9*k+p.wide(p.f.text,15,x.also.second),ax=cx-all/2,ay=b.y+b.h-107*k+dy;p.cap(x.also.first,ax,ay,in);p.text(p.f.text,15,ax+cw+9*k,ay+2.5f*k,fade(rgb(0xC4D3DD),in),x.also.second);}
        const float by=b.y+b.h-72*k+dy;p.box(b.x+24*k,by,b.w-48*k,48*k,fade(x.tint|0xff000000,in),12*k);p.text(p.f.bold,19,cx,by+10*k,fade(Ink,in),x.verb,.5f);}
     else if(!c.nothing.empty()){const auto m=p.measure(p.f.text,18,c.nothing,272);p.text(p.f.text,18,b.x+(b.w-m.x)/2,b.y+60*k+dy,fade(Soft,in),c.nothing,0,272);}}
    {static std::string said;static bool good=false;const float on=p.ease("cataloguesay",given.open&&!given.say.empty()&&!c.cards.empty()?1.f:0.f,13,0);if(!given.say.empty()){said=given.say;good=given.good;}
     if(on>.01f){const float wrap=std::min(760.f,(l.window.w/k)-120);const auto m=p.measure(p.f.text,18,said,wrap);const float W=m.x+76*k,H=m.y+24*k,x=(p.w-W)/2,y=l.window.y+l.window.h-H-18*k+(1-on)*12*k;
        p.glass(x,y,W,H,18*k,on);p.icon(good?0xE73E:icons::Warn,x+30*k,y+H/2,17,fade(good?Good:rgb(0xF2CE84),on));p.text(p.f.text,18,x+52*k,y+11*k,fade(Text,on),said,0,wrap);}}
    if(s.cursor)mouse(p,s.cx,s.cy,in);}
std::string dotted(std::string t){for(size_t i;(i=t.find('|'))!=std::string::npos;)t.replace(i,1,"  \xC2\xB7  ");return t;}
// The group's menu: pages, list, and what is known of the chosen row or what an action would do.
void menu(const Pen& p,const Scene& s){
    static Menu last;const auto& given=s.menu;const float in=p.ease("menu",given.open?1.f:0.f,18,0);if(given.open)last=given;if(in<.01f)return;
    const auto& m=last;const auto l=MenuLayout::of(p.w,p.h);const float k=p.k,dy=(1-in)*18*k;auto& d=*p.d;auto at=[&](Box b){b.y+=dy;return b;};
    d.AddRectFilled({0,0},{p.w,p.h},rgb(0x04070A,.66f*in));p.glass(l.window.x,l.window.y+dy,l.window.w,l.window.h,22*k,in);
    p.text(p.f.bold,30,l.pages.x+2*k,l.window.y+26*k+dy,fade(Text,in),m.title);
    p.text(p.f.text,17,l.detail.x+l.detail.w,l.window.y+36*k+dy,fade(Soft,in),p.fit(p.f.text,17,m.under,l.window.w*.5f),1);
    // The pages.
    if(m.page<m.pages.size()){const float y=p.ease("menupage",float(m.page),22);p.box(l.pages.x,l.pages.y+y*l.pageH+dy,l.pages.w,l.pageH-6*k,fade((m.pages[m.page].tint&0xffffff)|0x2a000000,in),12*k);}
    for(size_t i=0;i<m.pages.size();++i){const auto& x=m.pages[i];const auto b=at(l.page(i));const bool on=i==m.page;const float my=b.y+(l.pageH-6*k)/2;p.icon(x.icon,b.x+26*k,my,21,fade(on?x.tint:mix(x.tint,Soft,.55f),in));
        const std::string n=x.count?std::to_string(x.count):std::string();const float nw=n.empty()?0:p.wide(p.f.bold,15,n)+16*k;
        p.text(on?p.f.bold:p.f.text,18,b.x+52*k,my-12.5f*k,fade(on?Text:rgb(0xBCCBD5),in),p.fit(on?p.f.bold:p.f.text,18,x.name,b.w-62*k-nw));
        if(!n.empty()){if(x.news)p.box(b.x+b.w-nw-6*k,my-11*k,nw,22*k,fade(x.tint|0xff000000,in),11*k);p.text(p.f.bold,15,b.x+b.w-nw/2-6*k,my-10*k,fade(x.news?Ink:on?x.tint:Faint,in),n,.5f);}}
    // The list.
    for(size_t i=0;i<m.rows.size();++i){const auto b=at(l.row(m,i));if(b.w<=0)continue;const auto& x=m.rows[i];const bool on=i==m.row;const float a=in*(x.quiet&&!on?.62f:1);
        if(!x.head.empty()){const float hy=b.y-27*k;p.text(p.f.bold,15,b.x+4*k,hy,fade(Accent,in*.9f),x.head);const float w=p.wide(p.f.bold,15,x.head);d.AddLine({b.x+w+16*k,hy+10.5f*k},{b.x+b.w,hy+10.5f*k},fade(Hair,in),1);}
        p.box(b.x,b.y,b.w,b.h,fade(on?mix(rgb(0x1B2530),x.tint|0xff000000,.16f):rgb(0x151D26,.82f),in),12*k);if(on)p.edge(b.x,b.y,b.w,b.h,fade(x.tint,in),12*k,2*k);
        p.tile(x.icon,b.x+10*k,b.y+9*k,38*k,x.tint,a,10);
        const std::string side=x.on<0?x.side:std::string();const float sw=x.on<0?(side.empty()?0:p.wide(p.f.text,15,side)+14*k):58*k,tx=b.x+60*k,most=b.w-60*k-16*k-sw;const auto under=dotted(x.sub);
        if(under.empty())p.text(p.f.bold,18,tx,b.y+b.h/2-12.5f*k,fade(Text,a),p.fit(p.f.bold,18,x.text,most));
        else{p.text(p.f.bold,18,tx,b.y+7*k,fade(Text,a),p.fit(p.f.bold,18,x.text,most));p.text(p.f.text,15,tx,b.y+31*k,fade(Soft,a),p.fit(p.f.text,15,under,most));}
        if(x.fresh)d.AddCircleFilled({b.x+48*k,b.y+10*k},4.5f*k,fade(Accent,in));
        if(x.on<0)p.text(p.f.text,15,b.x+b.w-14*k,b.y+b.h/2-10.5f*k,fade(on?Text:Faint,a),side,1);
        else{const float t=p.ease("menuon"+x.text,x.on?1.f:0.f,18),W=44*k,H=24*k,X=b.x+b.w-W-14*k,Y=b.y+(b.h-H)/2;p.box(X,Y,W,H,fade(mix(rgb(0x2A3641),Good,t),in),H/2);d.AddCircleFilled({X+H/2+t*(W-H),Y+H/2},H/2-3.5f*k,fade(mix(Soft,Ink,t),in));}}
    if(m.rows.empty()){const float cx=l.list.x+l.list.w/2,cy=l.list.y+l.list.h/2+dy;p.icon(m.page<m.pages.size()?m.pages[m.page].icon:uint16_t(icons::Tick),cx,cy-56*k,48,fade(Faint,in));const float wrap=std::min(420.f,l.list.w/k-40);const auto z=p.measure(p.f.text,19,m.nothing,wrap);p.text(p.f.text,19,cx-z.x/2,cy-10*k,fade(Soft,in),m.nothing,0,wrap);}
    // How much there is over and under what is in view.
    {float all=0,over=0,seen=0;for(size_t i=0;i<m.rows.size();++i){const float h=MenuLayout::high(m.rows[i]);all+=h;if(i<m.first)over+=h;else if(l.row(m,i).w>0)seen+=h;}
     if(seen<all){const float X=l.list.x+l.list.w+9*k,H=l.list.h;p.box(X,l.list.y+dy,4*k,H,fade(rgb(0x8FA3B0,.14f),in),2*k);p.box(X,l.list.y+dy+H*over/all,4*k,H*seen/all,fade(rgb(0x8FA3B0,.7f),in),2*k);}}
    // The chosen one.
    {const auto b=at(l.detail);const auto& x=m.detail;const float ask=p.ease("menuask",x.ask?1.f:0.f,16,0);p.box(b.x,b.y,b.w,b.h,fade(mix(rgb(0x070B10,.62f),rgb(0x101C25,.95f),ask),in),16*k);p.edge(b.x,b.y,b.w,b.h,fade(mix(Hair,x.tint,ask),in),16*k,1+ask*k);
     if(!x.title.empty()){const float left=b.x+24*k,wide=(b.w-48*k)/k,low=x.acts.empty()?b.y+b.h-20*k:at(l.act(x,x.acts.size()-1)).y-14*k;float y=b.y+24*k;
        const float side=54*k,tw=(b.w-48*k-side-16*k)/k;const auto tz=p.measure(p.f.bold,22,x.title,tw);p.tile(x.icon,left,y,side,x.tint,in,14);p.text(p.f.bold,22,left+side+16*k,y+std::max(0.f,(side-tz.y)/2),fade(Text,in),x.title,0,tw);y+=std::max(side,tz.y)+20*k;
        d.PushClipRect({b.x,b.y},{b.x+b.w,low},true);
        if(!x.text.empty()){p.text(p.f.text,18,left,y,fade(rgb(0xC4D3DD),in),x.text,0,wide);y+=p.measure(p.f.text,18,x.text,wide).y+16*k;}
        if(!x.facts.empty()){d.AddLine({left,y},{b.x+b.w-24*k,y},fade(Hair,in),1);y+=12*k;
            for(auto& [what,is]:x.facts){const float ww=p.wide(p.f.text,16,what),room=(b.w-48*k-ww-18*k)/k;const auto z=p.measure(p.f.bold,16,is,std::max(80.f,room));p.text(p.f.text,16,left,y,fade(Faint,in),what);p.text(p.f.bold,16,b.x+b.w-24*k-z.x,y,fade(rgb(0xD5E2EA),in),is,0,std::max(80.f,room));y+=std::max(22*k,z.y)+7*k;}
            y+=6*k;}
        for(auto q:x.points){
            // A long list ("Blue, Orange, ...") ends with whole words where the room does.
            for(size_t c;y+p.measure(p.f.text,17,q,wide-20).y>low&&(c=std::max(q.rfind(", ")==std::string::npos?0:q.rfind(", "),q.rfind("\u3001")==std::string::npos?0:q.rfind("\u3001")))>0;)q=q.substr(0,c)+" \u2026";
            d.AddCircleFilled({left+6*k,y+11*k},3.5f*k,fade(x.tint,in));p.text(p.f.text,17,left+20*k,y,fade(rgb(0xD5E2EA),in),q,0,wide-20);y+=p.measure(p.f.text,17,q,wide-20).y+9*k;}
        d.PopClipRect();
        for(size_t i=0;i<x.acts.size();++i){const auto& a=x.acts[i];const auto q=at(l.act(x,i));
            if(!i){p.box(q.x,q.y,q.w,q.h,fade(a.able?x.tint|0xff000000:rgb(0x27323C),in),12*k);
                // Its key at the left; the words in the middle of the button, or of what is left of it.
                const float cw=std::max(26*k,p.wide(p.f.bold,15,a.key)+14*k),from=q.x+12*k+cw+8*k,room=q.x+q.w-12*k-from;const std::string t=p.fit(p.f.bold,19,a.text,room);const float half=p.wide(p.f.bold,19,t)/2;
                p.cap(a.key,q.x+12*k,q.y+(q.h-26*k)/2,in*(a.able?1:.5f));p.text(p.f.bold,19,std::max(q.x+q.w/2,from+half),q.y+(q.h-27*k)/2,fade(a.able?Ink:Faint,in),t,.5f);}
            else{const float cw=std::max(26*k,p.wide(p.f.bold,15,a.key)+14*k);p.cap(a.key,q.x+2*k,q.y+4*k,in*(a.able?1:.5f));p.text(p.f.text,16,q.x+cw+12*k,q.y+6*k,fade(a.able?rgb(0xC4D3DD):Faint,in),p.fit(p.f.text,16,a.text,q.w-cw-14*k));}}}}
    // The keys, and what became of the last thing he did.
    {float x=l.pages.x+4*k;const float y=l.window.y+l.window.h-46*k+dy;for(auto& q:m.keys){x+=p.cap(q.first,x,y,in)+8*k;p.text(p.f.text,16,x,y+2*k,fade(Soft,in),q.second);x+=p.wide(p.f.text,16,q.second)+24*k;}}
    {static std::string said;static bool good=false;const float on=p.ease("menusay",given.open&&!given.say.empty()?1.f:0.f,13,0)*in;if(!given.say.empty()){said=given.say;good=given.good;}
     if(on>.01f){const float wrap=std::min(720.f,l.window.w/k-160);const auto z=p.measure(p.f.text,18,said,wrap);const float W=z.x+76*k,H=z.y+24*k,x=(p.w-W)/2,y=l.window.y+l.window.h-H-70*k+(1-on)*12*k;
        p.box(x,y,W,H,fade(rgb(0x16202A),on),18*k);p.glass(x,y,W,H,18*k,on);p.icon(good?0xE73E:icons::Warn,x+30*k,y+H/2,17,fade(good?Good:rgb(0xF2CE84),on));p.text(p.f.text,18,x+52*k,y+11*k,fade(Text,on),said,0,wrap);}}
    if(s.cursor){const auto at=cursorNow();mouse(p,at.first>=0?at.first:s.cx,at.first>=0?at.second:s.cy,in);}}
// What happened while he was away: once after a start, on the right, clear of the game's own lists.
void tidings(const Pen& p,const Tidings& t){
    static Tidings last;const float in=p.ease("tidings",t.on?1.f:0.f,9,0);if(t.on)last=t;if(in<.01f||last.title.empty())return;
    const float k=p.k,row=50*k,most=440*k;float wide=std::max(p.wide(p.f.bold,20,last.title)+48*k,300*k);for(auto& r:last.rows)wide=std::max(wide,std::min(most,std::max(p.wide(p.f.bold,17,r.text),p.wide(p.f.text,15,dotted(r.sub)))+88*k));
    const float cap=last.key.empty()?0:std::max(26*k,p.wide(p.f.bold,15,last.key)+14*k);if(cap>0)wide=std::max(wide,cap+p.wide(p.f.text,16,last.more)+62*k);
    const float H=float(last.rows.size())*row+(cap>0?104:64)*k,x=p.w-wide-40*k+(1-in)*30*k,y=p.h*.24f;p.glass(x,y,wide,H,16*k,in);p.text(p.f.bold,20,x+22*k,y+14*k,fade(Accent,in),last.title);
    float ry=y+52*k;for(auto& r:last.rows){p.tile(r.icon,x+20*k,ry+3*k,36*k,r.tint,in,10);const float room=wide-88*k;const auto sub=dotted(r.sub);
        if(sub.empty())p.text(p.f.bold,17,x+68*k,ry+9*k,fade(Text,in),p.fit(p.f.bold,17,r.text,room));else{p.text(p.f.bold,17,x+68*k,ry,fade(Text,in),p.fit(p.f.bold,17,r.text,room));p.text(p.f.text,15,x+68*k,ry+21*k,fade(Soft,in),p.fit(p.f.text,15,sub,room));}
        ry+=row;}
    if(cap>0){p.cap(last.key,x+22*k,ry+7*k,in);p.text(p.f.text,16,x+22*k+cap+10*k,ry+9*k,fade(rgb(0xC4D3DD),in),last.more);}}
std::string broken(const Pen& p,ImFont* font,float size,const std::string& s,float wrap);
// A row of a note, word by word from x to x+most, on more lines where it is longer. Gives how wide and how high it is; a: 0 only measures.
ImVec2 flow(const Pen& p,const std::vector<Bit>& row,float x,float y,float most,float size,bool title,float a){
    using Is=Bit::Is;const float k=p.k,side=22*k,line=(size+(title?10:9))*k;float cx=0,cy=0,wide=0;
    const auto next=[&]{cx=0;cy+=line;};
    for(size_t i=0;i<row.size();++i){const auto& b=row[i];
        if(b.is>=Is::Mine){
            if(cx>0&&cx+side>most)next();
            if(a>0){const ImU32 c=b.is==Is::Mine?Accent:b.is==Is::Friend?rgb(0xC09BF4):b.is==Is::Ground?Gold:b.is==Is::Delivered?Good:b.is==Is::Lost?Bad:Faint;const float X=x+cx,Y=y+cy+1*k,m=side/2;const bool full=b.is==Is::Mine||b.is==Is::Friend||b.is==Is::Delivered;
                p.box(X,Y,side,side,fade(full?c:(c&0xffffff)|0x24000000,a),6*k);if(!full)p.edge(X,Y,side,side,fade(c,a*(b.is==Is::Open?.6f:.9f)),6*k,1.4f*k);
                if(b.is==Is::Friend)p.text(p.f.bold,15,X+m,Y+.5f*k,fade(Ink,a),b.text,.5f);
                else if(b.is==Is::Mine)p.icon(icons::Person,X+m,Y+m,14,fade(Ink,a));else if(b.is==Is::Delivered)p.icon(icons::Tick,X+m,Y+m,13,fade(Ink,a));
                else if(b.is==Is::Ground)p.icon(icons::Down,X+m,Y+m,13,fade(c,a));else if(b.is==Is::Stored)p.icon(icons::Crate,X+m,Y+m,14,fade(Soft,a));else if(b.is==Is::Lost)p.icon(icons::Shut,X+m,Y+m,12,fade(c,a));}
            cx+=side+5*k;wide=std::max(wide,cx-5*k);continue;}
        ImFont* font=title||b.is!=Is::Text?p.f.bold:p.f.text;const ImU32 c=b.is==Is::Call?Gold:b.is==Is::Number?Accent:title?Text:rgb(0xC9D7E0);
        for(size_t at=0;at<b.text.size();){size_t e=at;while(e<b.text.size()&&b.text[e]==' ')++e;const size_t from=e;while(e<b.text.size()&&b.text[e]!=' ')++e;
            const std::string gap(b.text,at,from-at),word(b.text,from,e-from);at=e;float g=p.wide(font,size,gap);const float w=p.wide(font,size,word);
            if(cx>0&&cx+g+w>most&&!word.empty()){next();g=0;}
            if(w>most){const auto lines=broken(p,font,size,word,most/k);const auto m=p.measure(font,size,lines);if(a>0)p.text(font,size,x+cx+g,y+cy,fade(c,a),lines);cy+=m.y-size*1.33f*k;cx=most;wide=most;continue;}   // no spaces to part it at
            if(a>0)p.text(font,size,x+cx+g,y+cy,fade(c,a),word);
            cx+=g+w;wide=std::max(wide,cx);}}
    const bool marked=std::any_of(row.begin(),row.end(),[](auto& b){return b.is>=Is::Mine;});return {wide,cy+line+(marked?5*k:0)};}
// What the story needs to be seen: the order he is on, what is handed in here, the group's vote on a scene. right: at the right edge, else at the left; y: its upper edge.
void note(const Pen& p,const char* id,Note& last,const Note& s,bool right,float y,float wide){
    const float in=p.ease(id,s.on?1.f:0.f,11,0);if(s.on)last=s;if(in<.01f||last.rows.empty())return;
    const float k=p.k,most=std::min(wide*k,p.w-120*k);float W=0,H=30*k;std::vector<float> high;
    for(size_t i=0;i<last.rows.size();++i){const auto m=flow(p,last.rows[i],0,0,most,i?17.f:20.f,!i,0);W=std::max(W,m.x);high.push_back(m.y+(i?0:3*k));H+=high.back();}
    W+=48*k;y=std::max(20*k,std::min(y,p.h-H-24*k));const float x=right?p.w-W-48*k+(1-in)*24*k:40*k-(1-in)*24*k;p.glass(x,y,W,H,14*k,in);p.box(x,y+16*k,3.5f*k,high[0]-6*k,fade(Accent,in),2*k);
    float ry=y+15*k;for(size_t i=0;i<last.rows.size();++i){flow(p,last.rows[i],x+24*k,ry,most,i?17.f:20.f,!i,in);ry+=high[i];}}
void notes(const Pen& p,const Scene& s){
    static Note story,hand,vote;const bool free=!s.menu.open&&!s.catalogue.open&&!s.run.on&&!s.score.on;Note off;
    note(p,"story",story,free?s.story:off,false,36*p.k,640);note(p,"handin",hand,s.handIn,true,p.h*((s.handIn.on?s.handIn:hand).low?.755f:.54f),640);note(p,"vote",vote,s.vote,true,p.h*.055f,640);}
// A question: what it is about, what is asked, the answers under it with the one Enter gives lit, and what to press.
void question(const Pen& p,const Scene& s){
    static Question last;const float in=p.ease("question",s.question.on?1.f:0.f,18,0);if(s.question.on)last=s.question;if(in<.01f||last.rows.empty())return;
    const auto& q=last;const auto l=QuestionLayout::of(p.w,p.h,q.rows.size());const float k=p.k,wrap=l.w/k-60,size=q.text.size()>260?18.f:21.f,left=q.left.empty()?0:p.wide(p.f.bold,18,q.left)+28*k;
    // A line that stands alone is the question itself and is written as such.
    const bool alone=q.head.empty();ImFont* font=alone?p.f.bold:p.f.text;const std::string lines=broken(p,font,size,q.text,alone&&left>0?wrap-left/k-12:wrap);
    const float head=alone?0:p.measure(p.f.bold,24,q.head,wrap-left/k).y+12*k,high=q.text.empty()?0:p.measure(font,size,lines).y,y=l.y-22*k-high-head-26*k+(1-in)*14*k,H=l.foot()-y+(1-in)*14*k;
    p.d->AddRectFilled({0,0},{p.w,p.h},rgb(0x04070A,.42f*in));p.glass(l.x,y,l.w,H,18*k,in);p.box(l.x,y+22*k,4*k,head+high,fade(Accent,in),2*k);
    if(!alone)p.text(p.f.bold,24,l.x+30*k,y+22*k,fade(Text,in),q.head,0,wrap-left/k);
    p.text(font,size,l.x+30*k,y+24*k+head,fade(alone?Text:rgb(0xC9D7E0),in),lines);
    if(left>0){p.box(l.x+l.w-26*k-left,y+20*k,left,30*k,fade((Gold&0xffffff)|0x26000000,in),15*k);p.text(p.f.bold,18,l.x+l.w-26*k-left/2,y+22*k,fade(Gold,in),q.left,.5f);}
    for(size_t i=0;i<q.rows.size();++i){const auto b=l.row(i);const float by=b.y+(1-in)*14*k,lit=p.ease("question"+std::to_string(i),i==q.row?1.f:0.f,24,i==q.row?1.f:0.f);
        p.box(b.x,by,b.w,b.h,fade(mix(rgb(0x1C2630,.92f),Accent,lit),in),11*k);p.edge(b.x,by,b.w,b.h,fade(mix(Hair,Accent,lit),in),11*k,k);
        p.text(p.f.bold,15,b.x+22*k,by+15.5f*k,fade(mix(Faint,Ink,lit*.75f),in),std::to_string(i+1),.5f);p.text(p.f.bold,20,b.x+42*k,by+11.5f*k,fade(mix(Text,Ink,lit),in),p.fit(p.f.bold,20,q.rows[i],b.w-60*k));}
    float x=l.x+30*k;const float ky=l.foot()-37*k+(1-in)*14*k;for(auto& c:q.keys){x+=p.cap(c.first,x,ky,in)+8*k;p.text(p.f.text,16,x,ky+2*k,fade(Soft,in),c.second);x+=p.wide(p.f.text,16,c.second)+22*k;}
    if(s.cursor){const auto at=cursorNow();mouse(p,at.first>=0?at.first:s.cx,at.first>=0?at.second:s.cy,in);}}
// What the players say: over the game's own display at the left, the newest at the bottom; what he types himself stands under it.
void chat(const Pen& p,const Scene& s){
    static Chat last;const float in=p.ease("chat",s.chat.typing?1.f:0.f,18,0);if(s.chat.on)last=s.chat;else if(in<.01f){last={};return;}
    const float k=p.k,x=40*k,W=560*k,low=p.h*.76f;float y=low;
    if(in>.01f){
        const bool caret=s.chat.typing&&std::fmod(p.t,1.)<.55;const std::string typed=broken(p,p.f.text,19,last.text,W/k-52);const float high=std::max(24*k,p.measure(p.f.text,19,typed.empty()?"X":typed).y);
        const float H=high+66*k;y=low-H+(1-in)*10*k;p.glass(x,y,W,H,14*k,in);p.edge(x+12*k,y+12*k,W-24*k,high+16*k,fade(Accent,in),9*k,1.5f*k);
        p.text(p.f.text,19,x+26*k,y+19*k,fade(Text,in),typed);
        if(caret){const auto at=typed.rfind('\n');const float cx=x+27*k+p.wide(p.f.text,19,at==std::string::npos?typed:typed.substr(at+1)),cy=y+19*k+high-22*k;p.box(cx,cy,2*k,20*k,fade(Accent,in),1);}
        float kx=x+14*k;const float ky=y+high+35*k;for(auto& c:last.keys){kx+=p.cap(c.first,kx,ky,in)+8*k;p.text(p.f.text,15,kx,ky+2.5f*k,fade(Soft,in),c.second);kx+=p.wide(p.f.text,15,c.second)+20*k;}
        if(last.left<=40)p.text(p.f.bold,15,x+W-16*k,ky+2.5f*k,fade(last.left<=10?Gold:Soft,in),std::to_string(last.left),1);
        y-=10*k;}
    for(size_t i=last.lines.size();i--;){const auto& l=last.lines[i];const float age=float(p.t-l.at),left=float(ChatSeconds)-age,a=std::max(in,std::min(1.f,std::max(0.f,left)))*std::min(1.f,std::max(0.f,age*6));if(a<=.01f)continue;
        const float nameW=p.wide(p.f.bold,17,l.name)+10*k;const bool beside=nameW<W*.45f;const std::string t=broken(p,p.f.text,17,l.text,(beside?W-nameW:W)/k-34);const auto m=p.measure(p.f.text,17,t);
        const float H=m.y+(beside?0:22*k)+15*k,w=(beside?nameW+m.x:std::max(nameW,m.x))+32*k;y-=H+5*k;if(y<p.h*.3f)break;
        p.box(x,y,w,H,fade(rgb(0x0D131A,.8f),a),10*k);p.box(x,y+7*k,3.5f*k,H-14*k,fade(l.color|0xff000000,a),1.7f*k);
        p.text(p.f.bold,17,x+16*k,y+7*k,fade(l.color|0xff000000,a),l.name);p.text(p.f.text,17,x+16*k+(beside?nameW:0),y+7*k+(beside?0:22*k),fade(Text,a),t);}}
void writing(const Pen& p,const Scene& s){
    static std::string asks,typed;static std::vector<std::pair<std::string,std::string>> keys;if(!s.asks.empty()){asks=s.asks;typed=s.typed;keys=s.keys;}
    const float a=p.ease("writing",s.asks.empty()?0.f:1.f,18,0);if(a<.01f)return;
    const float k=p.k,W=std::max(620*k,p.wide(p.f.text,26,typed)+90*k),H=150*k,x=(p.w-W)/2,y=p.h/2-H-70*k+(1-a)*14*k;p.d->AddRectFilled({0,0},{p.w,p.h},rgb(0x04070A,.4f*a));p.glass(x,y,W,H,18*k,a);
    p.text(p.f.text,17,x+30*k,y+18*k,fade(Accent,a),asks);p.box(x+24*k,y+48*k,W-48*k,50*k,fade(rgb(0x060A0E,.8f),a),12*k);p.edge(x+24*k,y+48*k,W-48*k,50*k,fade(Accent,a),12*k,1.6f*k);p.text(p.f.text,26,x+42*k,y+55*k,fade(Text,a),typed+(std::fmod(p.t,1.)<.55?"|":""));
    float cx=x+28*k;for(auto& q:keys){cx+=p.cap(q.first,cx,y+110*k,a)+8*k;p.text(p.f.text,16,cx,y+112*k,fade(Soft,a),q.second);cx+=p.wide(p.f.text,16,q.second)+20*k;}}
void greeting(const Pen& p,const Greeting& g){
    const float k=p.k,W=450*k,pad=26*k,wrap=(W-2*pad)/k-16;float H=88*k;std::vector<float> high;
    for(auto& r:g.rows){high.push_back(34*k+p.measure(p.f.text,18,r.text,wrap).y+16*k);H+=high.back();}
    std::string here;for(auto& n:g.here)here+=(here.empty()?"":", ")+n;
    const float hereH=here.empty()?0:p.measure(p.f.text,16,common::tongue::say("Here too:")+" "+here,wrap).y+16*k,tipH=g.tip.empty()?0:p.measure(p.f.text,15,g.tip,wrap+16).y+22*k;H+=hereH+tipH+8*k;
    const float in=p.ease("greeting",1,6,0),x=64*k-(1-in)*30*k,y=p.h-64*k-H;p.glass(x,y,W,H,16*k,in);
    p.text(p.f.bold,14,x+pad,y+20*k,fade(Accent,in),"OPENSTRAND");p.text(p.f.bold,26,x+pad,y+38*k,fade(Text,in),p.fit(p.f.bold,26,g.title,W-2*pad));
    if(g.waits)for(int i=0;i<3;++i)p.d->AddCircleFilled({x+W-pad-float(2-i)*13*k,y+29*k},3.6f*k,fade(Accent,in*(.25f+.75f*std::max(0.f,float(std::sin(p.t*3.2-i*.8))))));
    float at=y+88*k;for(size_t i=0;i<g.rows.size();++i){const auto& r=g.rows[i];const float on=p.ease("greet"+r.name,r.now||g.waits?1.f:0.f,14);
        if(on>.01f){p.box(x+12*k,at-4*k,W-24*k,high[i]-6*k,fade((Accent&0xffffff)|0x20000000,in*on),10*k);p.box(x+12*k,at+4*k,3.5f*k,high[i]-22*k,fade(Accent,in*on),2*k);}
        p.text(p.f.bold,20,x+pad+4*k,at+2*k,fade(Text,in),r.name);p.text(p.f.text,18,x+pad+4*k,at+30*k,fade(rgb(0xC4D3DD),in),r.text,0,wrap);at+=high[i];}
    if(!here.empty()){p.text(p.f.text,16,x+pad+4*k,at+4*k,fade(mix(Good,Text,.45f),in),common::tongue::say("Here too:")+" "+here,0,wrap);at+=hereH;}
    if(!g.tip.empty()){p.d->AddLine({x+pad,at+4*k},{x+W-pad,at+4*k},fade(Hair,in),1);p.text(p.f.text,15,x+pad+4*k,at+12*k,fade(Soft,in),g.tip,0,wrap+16);}}
void hint(const Pen& p,const Hint& s,bool under){
    static Hint last;const float in=p.ease("hint",s.on?1.f:0.f,10,0);if(s.on)last=s;if(in<.01f)return;
    const Hint& h=last;const float k=p.k,tw=std::max(p.wide(p.f.bold,20,h.text),p.wide(p.f.text,16,h.sub)),kw=h.key.empty()?0:std::max(26*k,p.wide(p.f.bold,15,h.key)+14*k)+14*k;
    const float W=tw+kw+52*k,H=(h.sub.empty()?44:64)*k,x=(p.w-W)/2,y=(under?148:26)*k-(1-in)*18*k,beat=h.ask?.55f+.45f*float(std::sin(p.t*4)):1;
    p.glass(x,y,W,H,14*k,in);p.edge(x,y,W,H,fade(h.color,in*(h.ask?beat:.45f)),14*k,(h.ask?2.f:1.2f)*k);
    if(kw>0)p.cap(h.key,x+24*k,y+(H-26*k)/2,in);
    p.text(p.f.bold,20,x+24*k+kw,y+(h.sub.empty()?8:7)*k,fade(Text,in),h.text);p.text(p.f.text,16,x+24*k+kw,y+34*k,fade(rgb(0xC4D3DD),in),h.sub);}
// The quick chat: what he can say, around the middle; the one his hand points at is lit, and a strand runs to it.
void wheel(const Pen& p,const Wheel& s){
    static Wheel last;const float in=p.ease("wheel",s.on?1.f:0.f,20,0);if(s.on)last=s;if(in<.01f||last.words.empty())return;
    const float k=p.k,cx=p.w/2,cy=p.h*.47f,open=.86f+.14f*in;const size_t n=last.words.size();
    p.dusk(cx,cy,560*k,400*k,.62f*in);
    for(int g=3;g>0;--g)p.d->AddCircleFilled({cx,cy},38*k+float(g)*7*k,fade(rgb(0x8BE0FF,.045f),in),48);
    for(size_t i=0;i<n;++i){const float a=float(i)*6.2832f/float(n),lit=p.ease("wheel"+std::to_string(i),int(i)==last.chosen&&s.on?1.f:0.f,22,0);
        const float x=cx+std::sin(a)*310*k*open,y=cy-std::cos(a)*176*k*open,tw=p.wide(p.f.bold,19,last.words[i]),W=tw+62*k,H=48*k;
        if(lit>.01f)p.d->AddLine({cx+std::sin(a)*48*k,cy-std::cos(a)*48*k},{cx+(x-cx)*.93f,cy+(y-cy)*.93f},fade(Accent,in*lit*.8f),2.4f*k);
        if(lit>.01f)for(int g=3;g>0;--g)p.box(x-W/2-float(g)*4*k,y-H/2-float(g)*4*k,W+float(g)*8*k,H+float(g)*8*k,fade(Accent,in*lit*.07f),(24+float(g)*4)*k);
        p.glass(x-W/2,y-H/2,W,H,24*k,in);p.box(x-W/2,y-H/2,W,H,fade(Accent,in*lit*.92f),24*k);p.edge(x-W/2,y-H/2,W,H,fade(mix(Hair,Accent,lit),in),24*k,(1+lit)*k);
        p.text(p.f.bold,14,x-W/2+20*k,y-9*k,fade(mix(Faint,Ink,lit),in),std::to_string(i+1),.5f);p.text(p.f.bold,19,x-tw/2+9*k,y-13*k,fade(mix(Text,Ink,lit),in),last.words[i]);}
    p.d->AddCircleFilled({cx,cy},38*k,fade(rgb(0x0D131A,.94f),in),48);p.d->AddCircle({cx,cy},38*k,fade(mix(Hair,Accent,last.chosen>=0?1.f:0.f),in),48,1.6f*k);p.icon(icons::Message,cx,cy,26,fade(last.chosen>=0?Accent:Soft,in));
    const std::string how=common::tongue::say(last.chosen>=0?"let go to say it":"point with the mouse or press 1 to 8"),no=common::tongue::say("say nothing");
    const float a1=std::max(26*k,p.wide(p.f.bold,15,last.key)+14*k),a2=std::max(26*k,p.wide(p.f.bold,15,"Esc")+14*k),all=a1+8*k+p.wide(p.f.text,16,how)+26*k+a2+8*k+p.wide(p.f.text,16,no);float x=cx-all/2;const float y=cy+176*k+58*k;
    x+=p.cap(last.key,x,y,in)+8*k;p.text(p.f.text,16,x,y+2*k,fade(rgb(0xDCE8EF),in),how,0,0,true);x+=p.wide(p.f.text,16,how)+26*k;x+=p.cap("Esc",x,y,in)+8*k;p.text(p.f.text,16,x,y+2*k,fade(rgb(0xDCE8EF),in),no,0,0,true);}
// Where a line of text is broken when it is `wrap` wide, told once: a letter more never moves the ones before it.
std::string broken(const Pen& p,ImFont* font,float size,const std::string& s,float wrap){
    if(const auto* l=widefonts::lines(font,size*p.k,wrap*p.k,s))return *l;
    std::string o;const char *b=s.c_str(),*e=b+s.size();while(b<e){const char* c=font->CalcWordWrapPosition(size*p.k,b,e,wrap*p.k);if(c<=b)c=std::min(b+1,e);o.append(b,c);if(c<e){o+='\n';if(*c==' ')++c;}b=c;}return o;}
// The first `n` letters of a line that was broken from `whole`: a break that took no space's place is no letter.
std::string first(const std::string& lines,const std::string& whole,size_t n){
    size_t at=0,w=0;auto step=[](const std::string& t,size_t i){const auto c=static_cast<unsigned char>(t[i]);return i+(c>=0xF0?4:c>=0xE0?3:c>=0xC0?2:1);};
    while(at<lines.size()&&n){if(lines[at]=='\n'&&!(w<whole.size()&&whole[w]==' ')){++at;continue;}at=step(lines,at);w=w<whole.size()?step(whole,w):w;--n;}return lines.substr(0,std::min(at,lines.size()));}
// Somebody speaks to him: the picture between two dark edges, who it is and the line at the bottom, and under it what he can answer.
void speech(const Pen& p,const Speech& s){
    static Speech last;const float in=p.ease("speech",s.on?1.f:0.f,s.on?7.f:10.f,0);if(s.on)last=s;if(in<.01f)return;
    const Speech& t=last;const float k=p.k,W=std::min(1000*k,p.w-160*k),x=(p.w-W)/2;auto& d=*p.d;
    d.AddRectFilled({0,0},{p.w,58*k*in},rgb(0x000000));{const ImU32 c=rgb(0x05080B,.93f*in),none=rgb(0x05080B,0);const float y=p.h-(t.answers.empty()?330:450)*k;d.AddRectFilledMultiColor({0,y},{p.w,p.h-150*k},none,none,c,c);d.AddRectFilled({0,p.h-150*k},{p.w,p.h},c);}
    const size_t shown=size_t(std::upper_bound(t.when.begin(),t.when.end(),float(p.t-t.at))-t.when.begin());const bool whole=shown>=t.when.size();
    constexpr float Size=29;const std::string lines=broken(p,p.f.text,Size,t.text,W/k);const float high=p.measure(p.f.text,Size,lines).y,row=48*k,room=t.answers.empty()?0:float(t.answers.size())*row+16*k;
    const float y=p.h-66*k-room-std::max(high,2*Size*1.33f*k)-(1-in)*-14*k;
    p.text(p.f.bold,20,x,y-36*k,fade(t.color,in),t.who,0,0,true);
    p.text(p.f.text,Size,x,y,fade(Text,in),whole?lines:first(lines,t.text,shown),0,0,true);
    const float on=p.ease("speechask",whole&&!t.answers.empty()&&s.on?1.f:0.f,9,0);
    for(size_t i=0;i<t.answers.size()&&on>.01f;++i){const float a=in*std::clamp(on*1.6f-float(i)*.2f,0.f,1.f),lit=p.ease("speech"+std::to_string(i),int(i)==t.chosen?1.f:0.f,20,int(i)==t.chosen?1.f:0.f),ry=p.h-66*k-room+16*k+float(i)*row+(1-a)*8*k,w=std::max(420*k,p.wide(p.f.bold,21,t.answers[i])+96*k);
        p.box(x-14*k,ry,w,row-6*k,fade(rgb(0x0D131A,.72f),a),10*k);p.box(x-14*k,ry,w,row-6*k,fade((t.color&0xffffff)|0x38000000,a*lit),10*k);p.box(x-14*k,ry+9*k,4*k,row-24*k,fade(t.color,a*lit),2*k);
        p.text(p.f.bold,16,x+12*k,ry+11*k,fade(mix(Faint,t.color,lit),a),std::to_string(i+1),.5f);p.text(lit>.5f?p.f.bold:p.f.text,21,x+34*k,ry+7*k,fade(mix(rgb(0xC9D7E0),Text,lit),a),t.answers[i]);}
    // What to press, on the right under it; quiet while the line is still written.
    float all=0;for(auto& q:t.keys)all+=std::max(26*k,p.wide(p.f.bold,15,q.first)+14*k)+8*k+p.wide(p.f.text,16,q.second)+24*k;float kx=x+W-all+24*k;const float a=in*p.ease("speechkeys",whole?1.f:.45f,8);
    for(auto& q:t.keys){kx+=p.cap(q.first,kx,p.h-44*k,a)+8*k;p.text(p.f.text,16,kx,p.h-42*k,fade(rgb(0xDCE8EF),a),q.second);kx+=p.wide(p.f.text,16,q.second)+24*k;}}
void song(const Pen& p,const Song& s);
// The picture is a camera's: dark edges above and below, the words between them and the picture, and dark from one to the other.
void film(const Pen& p,const Film& s){
    if(!s.on)return;
    const float k=p.k,bar=p.h*.105f;const double t=p.t,D=.26;auto& d=*p.d;auto ramp=[](double x,double a,double b){return float(std::clamp((x-a)/std::max(1e-6,b-a),0.,1.));};
    if(t>=s.cut&&t<s.end){
        d.AddRectFilled({0,0},{p.w,bar},rgb(0));d.AddRectFilled({0,p.h-bar},{p.w,p.h},rgb(0));
        const float in=ramp(t,s.textAt+.3,s.textAt+.7)*(1-ramp(t,s.textTo-.35,s.textTo-.05));
        if(!s.text.empty()&&in>.01f){const float W=1180;const std::string lines=broken(p,p.f.text,29,s.text,W);const auto m=p.measure(p.f.text,29,lines);float y=p.h-bar-m.y-26*k;size_t at=0;const float row=m.y/float(1+std::count(lines.begin(),lines.end(),'\n'));
            while(at<=lines.size()){const size_t e=std::min(lines.find('\n',at),lines.size());const auto one=lines.substr(at,e-at);p.text(p.f.text,29,p.w/2,y,fade(Text,in),one,.5f,0,true);p.text(p.f.text,29,p.w/2,y,fade(Text,in),one,.5f,0,true);y+=row;at=e+1;}}
        if(!s.title.empty())song(p,{t<s.end-1&&t<s.cut+6.5,s.title,s.sub});
        float x=p.w-40*k;for(auto q=s.keys.rbegin();q!=s.keys.rend();++q){x-=p.wide(p.f.text,16,q->second);p.text(p.f.text,16,x,p.h-bar/2-9*k,rgb(0xA9BAC6,.8f),q->second);x-=std::max(26*k,p.wide(p.f.bold,15,q->first)+14*k)+8*k;p.cap(q->first,x,p.h-bar/2-13*k,.75f);x-=22*k;}}
    const float dark=std::max(t<s.cut?ramp(t,s.from,s.cut):1-ramp(t,s.cut,s.cut+D),t<s.end?ramp(t,s.end-D,s.end):1-ramp(t,s.end,s.end+D));
    if(dark>.003f&&(t<s.cut+D||t>=s.end-D))d.AddRectFilled({0,0},{p.w,p.h},rgb(0,dark));}
// Whoever seeks waits in the dark: what the others do meanwhile, and how long still.
void blind(const Pen& p,const Blind& s){
    static Blind last;const float in=p.ease("blind",s.on?1.f:0.f,s.on?9.f:3.f,0);if(s.on)last=s;if(in<.01f)return;
    const float k=p.k,x=p.w/2,y=p.h*.45f;auto& d=*p.d;d.AddRectFilled({0,0},{p.w,p.h},rgb(0x04070A,.985f*in));if(!s.on)return;
    const double left=std::max(0.,s.until-p.t);const int secs=int(std::ceil(left));const float round=float(std::fmod(left,1.));
    d.PathArcTo({x,y},86*k,-1.5708f,-1.5708f+6.2832f*round,64);d.PathStroke(rgb(0xFF8178,.85f*in),0,4*k);d.AddCircle({x,y},86*k,rgb(0xCFE8F5,.12f*in),64,2*k);
    p.text(p.f.bold,72,x,y-46*k,fade(Text,in),std::to_string(secs),.5f);p.text(p.f.text,26,x,y+118*k,fade(Text,in),last.text,.5f,0,true);}
// The name of a song as it begins, the way the game does it: low on the left, nothing around it.
void song(const Pen& p,const Song& s){
    static Song last;const float in=p.ease("song",s.on?1.f:0.f,s.on?2.2f:3.f,0);if(s.on)last=s;if(in<.01f)return;
    const float k=p.k,x=96*k+(1-in)*-24*k,y=p.h*.62f;
    p.box(x,y+4*k,3*k,58*k*in,fade(rgb(0xF2F7FA),in),1.5f*k);
    p.text(p.f.bold,30,x+20*k,y,fade(Text,in),last.title,0,0,true);p.text(p.f.text,20,x+20*k,y+40*k,fade(rgb(0xC4D3DD),in),last.artist,0,0,true);}
// What was reached and how it went, in the middle for a while: the end of a match or of a run.
float beside=0;                                            // the end of a job with him in the picture: what is said of it stands beside him, so far over the middle to the left
void verdict(const Pen& p,const char* id,const std::string& big,const std::string& small,uint32_t color){
    const float k=p.k,in=p.ease(id,big.empty()?0.f:1.f,9,0);if(big.empty())return;
    const float W=std::max(p.wide(p.f.bold,40,big),p.wide(p.f.text,19,small))+90*k,H=(small.empty()?84:116)*k,mid=std::max(p.w/2-beside*p.w,W/2+50*k*std::min(1.f,beside*10)),x=mid-W/2,y=p.h*.25f-(1-in)*18*k;
    p.glass(x,y,W,H,20*k,in);p.edge(x,y,W,H,fade(color,.75f*in),20*k,2*k);p.text(p.f.bold,40,mid,y+16*k,fade(Text,in),big,.5f);p.text(p.f.text,19,mid,y+72*k,fade(mix(color,Text,.6f),in),small,.5f);}
// He has hit somebody: a small cross at the middle of the picture. He is hit: a red arc on the side it came from, and the rim of the picture for a moment.
void fire(const Pen& p,const Fire& f){
    const float k=p.k,cx=p.w/2,cy=p.h/2;
    if(const float t=float(p.t-f.hit);f.hit>0&&t>=0&&t<.22f){const float a=1-t/.22f,in=9*k,out=(19+6*a)*k;for(int x:{-1,1})for(int y:{-1,1}){p.d->AddLine({cx+x*in,cy+y*in},{cx+x*out,cy+y*out},rgb(0x0A1016,.55f*a),5*k);p.d->AddLine({cx+x*in,cy+y*in},{cx+x*out,cy+y*out},rgb(0xF3F8FB,a),2.4f*k);}}
    if(const float t=float(p.t-f.hurt);f.hurt>0&&t>=0&&t<1.1f){const float a=(1-t/1.1f)*(1-t/1.1f),R=210*k,at=f.turn-1.5708f,wide=.32f+.5f*std::clamp(f.part*4,0.f,1.f);
        p.d->PathArcTo({cx,cy},R,at-wide,at+wide,40);p.d->PathStroke(fade(Bad,.9f*a),0,(9+16*std::clamp(f.part*4,0.f,1.f))*k);
        const ImU32 c=fade(rgb(0xD8262B),.5f*a),none=fade(rgb(0xD8262B),0);const float e=130*k;p.d->AddRectFilledMultiColor({0,0},{p.w,e},c,c,none,none);p.d->AddRectFilledMultiColor({0,p.h-e},{p.w,p.h},none,none,c,c);p.d->AddRectFilledMultiColor({0,0},{e,p.h},c,none,none,c);p.d->AddRectFilledMultiColor({p.w-e,0},{p.w,p.h},none,c,c,none);}}
// Three, two, one, go: each number comes large and settles, its second runs round it; the start flies apart.
void countdown(const Pen& p,double go){
    const double left=go-p.t;if(go<=0||left>9||left<-1.1)return;
    const float k=p.k,cx=p.w/2,cy=p.h*.36f;
    if(left>0){const int n=int(std::ceil(left));const float u=float(double(n)-left),in=std::min(1.f,u*5),big=1+.45f*(1-in)*(1-in),out=u>.85f?(1-u)/.15f:1.f,a=in*(.35f+.65f*out),R=86*k;const ImU32 c=n<=3?rgb(0xFFD27A):Accent;
        p.d->AddCircleFilled({cx,cy},R,rgb(0x0A1016,.62f*a),64);p.d->AddCircle({cx,cy},R,fade(rgb(0xCFE8F5),.16f*a),64,5*k);
        p.d->PathArcTo({cx,cy},R,-1.5708f,-1.5708f+6.28318f*(1-u),64);p.d->PathStroke(fade(c,a),0,6*k);
        const float size=96*big;const auto m=p.measure(p.f.bold,size,std::to_string(n),0);p.text(p.f.bold,size,cx,cy-m.y/2,fade(Text,a),std::to_string(n),.5f);return;}
    const float u=float(-left/1.1),a=(1-u)*(1-u),size=110*(1+.5f*u);const auto m=p.measure(p.f.bold,size,"GO",0);
    p.d->AddCircle({cx,cy},(86+190*u)*k,fade(rgb(0x7EE08A),.8f*a),64,7*k*(1-u));p.text(p.f.bold,size,cx,cy-m.y/2,fade(rgb(0xD9FFE0),a),"GO",.5f,0,true);}
// Everyone of a race under its end, one after the other.
void field(const Pen& p,const std::vector<Run::Row>& rows){
    static std::vector<Run::Row> last;const float on=p.ease("field",rows.empty()?0.f:1.f,5,0);if(!rows.empty())last=rows;if(on<.02f)return;
    const float k=p.k,W=440*k,h=42*k,x=std::max((p.w-W)/2-beside*p.w,50*k*std::min(1.f,beside*10));float y=p.h*.25f+134*k;
    for(size_t i=0;i<last.size();++i){const auto& r=last[i];const float in=std::clamp(on*2.4f-float(i)*.16f,0.f,1.f);if(in<=0)break;const ImU32 c=r.quiet?fade(Soft,.7f*in):fade(Text,in);
        p.glass(x,y+(1-in)*12*k,W,h-6*k,9*k,in);if(r.mine)p.edge(x,y+(1-in)*12*k,W,h-6*k,fade(Accent,.8f*in),9*k,1.6f*k);
        const float ty=y+(1-in)*12*k+6*k;p.text(p.f.bold,18,x+18*k,ty,i==0&&!r.quiet?fade(rgb(0xF5C85C),in):c,r.place);p.text(p.f.bold,18,x+52*k,ty,c,p.fit(p.f.bold,18,r.name,W-190*k));p.text(p.f.text,18,x+W-18*k,ty,c,r.text,1);y+=h;}}
void run(const Pen& p,const Run& s,bool hinted){
    static Run last;const float in=p.ease("run",s.on?1.f:0.f,8,0);if(s.on)last=s;verdict(p,"runend",s.big,s.small,s.bigColor);field(p,s.field);if(in<.01f)return;
    const Run& r=last;const float k=p.k,mid=168*k,H=66*k,gap=8*k,y=26*k-(1-in)*20*k,left=340*k,right=150*k;
    const bool step=!r.step.empty(),place=!r.place.empty();const float x=(p.w-mid)/2;
    if(!r.clock.empty()){p.glass(x,y,mid,H,13*k,in);const float beat=r.hurry?.65f+.35f*float(std::sin(p.t*6)):1;
        p.text(p.f.bold,31,x+mid/2,y+(r.under.empty()?14:4)*k,fade(r.hurry?Bad:Text,in*beat),r.clock,.5f);p.text(p.f.text,15.5f,x+mid/2,y+41*k,fade(rgb(0xC4D3DD),in),p.fit(p.f.text,15.5f,r.under,mid-20*k),.5f);}
    if(step){const float sx=x-gap-left;p.glass(sx,y,left,H,13*k,in);p.box(sx+12*k,y+12*k,42*k,42*k,fade((r.stepColor&0xffffff)|0x30000000,in),11*k);p.icon(r.icon,sx+33*k,y+33*k,22,fade(r.stepColor,in));
        const bool alive=r.life>=0;const float w=left-(alive?140:80)*k;
        if(alive){const float f=p.ease("bosslife",r.life,4,0),bw=left-80*k;p.box(sx+66*k,y+55*k,bw,5*k,rgb(0xCFE8F5,.16f*in),2.5f*k);p.box(sx+66*k,y+55*k,bw*f,5*k,fade(Bad,in),2.5f*k);
            p.text(p.f.bold,16,sx+left-14*k,y+33*k,fade(mix(Bad,Text,.55f),in),std::to_string(int(std::ceil(r.life*100)))+"%",1);}
        if(r.sub.empty()&&!alive)p.text(p.f.bold,19,sx+66*k,y+20*k,fade(Text,in),p.fit(p.f.bold,19,r.step,w));else{const float up=alive?3*k:0;p.text(p.f.bold,19,sx+66*k,y+9*k-up,fade(Text,in),p.fit(p.f.bold,19,r.step,left-80*k));p.text(p.f.text,16,sx+66*k,y+35*k-up,fade(rgb(0xC4D3DD),in),p.fit(p.f.text,16,r.sub,w));}}
    if(place){const float px=x+mid+gap;p.glass(px,y,right,H,13*k,in);p.text(p.f.bold,30,px+18*k,y+11*k,fade(Text,in),r.place);p.text(p.f.text,17,px+24*k+p.wide(p.f.bold,30,r.place),y+25*k,fade(rgb(0xC4D3DD),in),r.of);}
    float under=y+H+8*k;
    if(r.all>1){const unsigned n=std::min(r.all,40u);const float W=step?left+gap+mid+(place?gap+right:0):mid,bx=step?x-gap-left:x,g=std::min(4*k,W/float(n)*.25f),w=(W-g*float(n-1))/float(n);
        for(unsigned i=0;i<n;++i){const unsigned at=i*r.all/n;const float f=p.ease("leg"+std::to_string(i),at<r.done?1.f:0.f,7);const float lx=bx+float(i)*(w+g);p.box(lx-1*k,under-1*k,w+2*k,7*k,rgb(0x0A1016,.6f*in),3.5f*k);p.box(lx,under,w,5*k,fade(rgb(0xCFE8F5,at==r.done?.42f+.2f*float(std::sin(p.t*3)):.16f),in),2.5f*k);if(f>.01f)p.box(lx,under,w*f,5*k,fade(Accent,in),2.5f*k);}
        under+=14*k;}
    if(!r.peril.empty()){   // what comes after him
        const float d=p.ease("peril",r.near,6,0),beat=d>.55f?.6f+.4f*float(std::sin(p.t*(6+6*d))):1,W=p.wide(p.f.bold,23,r.peril)+66*k,px=(p.w-W)/2;const ImU32 c=mix(rgb(0xB79BFF),Bad,std::clamp(d*1.6f-.3f,0.f,1.f));
        p.glass(px,under+4*k,W,44*k,22*k,in);p.edge(px,under+4*k,W,44*k,fade(c,(.35f+.55f*d)*in*beat),22*k,2*k);p.icon(icons::Drop,px+27*k,under+26*k,20,fade(c,in*beat));p.text(p.f.bold,23,px+47*k,under+12*k,fade(mix(c,Text,.6f),in),r.peril);under+=52*k;}
    static std::string was;static uint32_t tint=0;const float g=p.ease("gap",s.gap.empty()?0.f:1.f,s.gap.empty()?4.f:11.f,0);if(!s.gap.empty()){was=s.gap;tint=s.gapColor;}
    if(g>.01f&&in>.5f){const float W=p.wide(p.f.bold,22,was)+56*k,gx=(p.w-W)/2,gy=(hinted?224*k:under+6*k)+(1-g)*10*k;p.glass(gx,gy,W,44*k,22*k,g);p.edge(gx,gy,W,44*k,fade(tint,.8f*g),22*k,1.8f*k);p.d->AddCircleFilled({gx+22*k,gy+22*k},5*k,fade(tint,g));p.text(p.f.bold,22,gx+36*k,gy+7*k,fade(mix(tint,Text,.45f),g),was);}}
void score(const Pen& p,const Score& s){
    const float k=p.k,H=62*k,cell=236*k,mid=s.clock.empty()&&!s.to?0:128*k,gap=8*k,y=26*k;const size_t n=s.sides.size();
    // His own side to the left of the clock, the others to the right.
    auto side=[&](const Score::Side& e,float x){
        p.glass(x,y,cell,H,12*k);if(e.mine)p.edge(x,y,cell,H,fade(e.color,.85f),12*k,1.8f*k);
        const float up=p.ease("score"+e.name,float(e.points),10);p.text(p.f.bold,20,x+16*k,y+14*k,mix(e.color,Text,.35f),p.fit(p.f.bold,20,e.name,cell-(e.crate?130:100)*k));
        if(e.crate)p.icon(icons::Crate,x+cell-94*k,y+25*k,19,e.crate==1?e.color:fade(e.crate==2?Bad:e.color,.45f+.45f*float(std::sin(p.t*(e.crate==2?7:3)))));   // his crate: there, or gone
        p.text(p.f.bold,32,x+cell-16*k,y+6*k,Text,std::to_string(int(up+.5f)),1);
        const float w=cell-32*k,part=s.to?std::clamp(up/float(s.to),0.f,1.f):0;p.box(x+16*k,y+H-11*k,w,4*k,rgb(0xCFE8F5,.14f),2*k);if(part>0)p.box(x+16*k,y+H-11*k,std::max(4*k,w*part),4*k,e.color,2*k);};
    const float all=float(n)*cell+mid+float(n)*gap;float x=n<=2?p.w/2-mid/2-gap-cell:(p.w-all)/2;
    for(size_t i=0;i<n;++i){side(s.sides[i],x);x+=cell+gap;
        if(i==0&&mid>0){p.glass(x,y,mid,H,12*k);const float beat=s.hurry?.65f+.35f*float(std::sin(p.t*6)):1;
            if(s.clock.empty())p.text(p.f.bold,24,x+mid/2,y+7*k,Text,std::to_string(s.to),.5f);else p.text(p.f.bold,28,x+mid/2,y+3*k,fade(s.hurry?Bad:Text,beat),s.clock,.5f);
            p.text(p.f.text,16,x+mid/2,y+36*k,rgb(0xC4D3DD),s.clock.empty()?"points to win":s.to?"first to "+std::to_string(s.to):std::string("seconds free"),.5f);x+=mid+gap;}}
    if(!s.zone.empty()){const float w=p.wide(p.f.bold,17,s.zone)+46*k,zx=(p.w-w)/2,zy=y+H+10*k,beat=s.beat?.55f+.45f*float(std::sin(p.t*7)):1;p.glass(zx,zy,w,32*k,16*k);
        p.d->AddCircleFilled({zx+18*k,zy+16*k},5*k,fade(s.zoneColor,beat));p.text(p.f.bold,17,zx+31*k,zy+4.5f*k,mix(s.zoneColor,Text,.5f),s.zone);}
    const float in=p.ease("big",s.big.empty()?0.f:1.f,9,0);if(s.big.empty())return;
    const float bw=std::max(p.wide(p.f.bold,34,s.big),p.wide(p.f.text,18,s.small))+(s.count?150*k:80*k),bh=(s.count?104:86)*k,bx=std::max((p.w-bw)/2-beside*p.w,50*k*std::min(1.f,beside*10)),by=p.h*.27f-(1-in)*16*k;
    p.glass(bx,by,bw,bh,18*k,in);p.edge(bx,by,bw,bh,fade(s.bigColor,.7f*in),18*k,2*k);
    if(s.count){const ImVec2 c{bx+58*k,by+bh/2};p.d->AddCircle(c,32*k,fade(rgb(0xCFE8F5,.18f),in),48,5*k);p.d->PathArcTo(c,32*k,-1.5708f,-1.5708f+6.28318f*p.ease("part",s.part,6,1),48);p.d->PathStroke(fade(s.bigColor,in),0,5*k);
        p.text(p.f.bold,30,c.x,c.y-20*k,fade(Text,in),std::to_string(s.count),.5f);p.text(p.f.bold,32,bx+112*k,by+18*k,fade(Text,in),s.big);p.text(p.f.text,18,bx+112*k,by+60*k,fade(Soft,in),s.small);}
    else p.text(p.f.bold,34,bx+bw/2,by+18*k,fade(Text,in),s.big,.5f);}
}
void widen(const Fonts& f,const std::string& folder,unsigned scripts,unsigned& have,const std::string& code){widefonts::add(f.text,f.bold,folder,scripts,have,code);}
Fonts fonts(const std::string& folder){
    auto& io=ImGui::GetIO();Fonts f;auto load=[&](const char* n)->ImFont*{const auto path=folder+n;FILE* x=std::fopen(path.c_str(),"rb");if(!x)return nullptr;std::fclose(x);return io.Fonts->AddFontFromFileTTF(path.c_str(),20);};
    f.text=load("segoeui.ttf");if(!f.text)f.text=io.Fonts->AddFontDefault();
    f.bold=load("seguisb.ttf");if(!f.bold)f.bold=f.text;
    f.icons=load("segmdl2.ttf");if(!f.icons)f.icons=load("SegoeIcons.ttf");if(!f.icons)f.icons=f.text;   // Windows 11's name for it
    return f;}
// What he has of what he picked up, and how many crystals there are: a row of discs over the bottom of the picture, what is left of each running round it.
void boons(const Pen& p,const std::vector<Boon>& all,bool higher){
    static std::vector<Boon> last;const float in=p.ease("boons",all.empty()?0.f:1.f,9,0);if(!all.empty())last=all;if(in<.01f||last.empty())return;
    const float k=p.k,R=25*k;std::vector<float> w;float W=0;for(auto& b:last){w.push_back(2*R+12*k+p.wide(p.f.bold,21,b.text)+18*k);W+=w.back()+10*k;}W-=10*k;
    float x=(p.w-W)/2;const float y=p.h-(higher?262:158)*k+(1-in)*14*k;
    for(size_t i=0;i<last.size();++i){const auto& b=last[i];const float beat=b.hurry?.55f+.45f*float(std::sin(p.t*8)):1;const ImVec2 o{x+R,y};
        p.glass(x-3*k,y-R-3*k,w[i]+3*k,2*R+6*k,R+3*k,in);p.d->AddCircle(o,R-2*k,fade(rgb(0xCFE8F5,.18f),in),48,4*k);
        const float part=std::clamp(b.part,0.f,1.f);if(part>.002f){p.d->PathArcTo(o,R-2*k,-1.5708f,-1.5708f+6.28318f*part,48);p.d->PathStroke(fade(b.color,in*beat),0,4*k);}
        p.icon(b.icon,o.x,o.y,23,fade(b.color,in*beat));p.text(p.f.bold,21,x+2*R+10*k,y-14*k,fade(mix(b.color,Text,.6f),in),b.text);x+=w[i]+10*k;}}
// While he plays: what he can do that the game never let him, on one line at the bottom, and over it how fast and how high his machine is.
void deeds(Pen& p,const Scene& s){
    const float k=p.k,mid=p.w/2;static std::vector<std::pair<std::string,std::string>> keys;if(!s.keys.empty())keys=s.keys;
    const float in=p.ease("deeds",s.keys.empty()?0.f:1.f,7,0);
    if(in>.01f&&!keys.empty()){float all=0;for(auto& b:keys)all+=std::max(26*k,p.wide(p.f.bold,15,b.first)+14*k)+p.wide(p.f.text,17,b.second)+34*k;
        // Between the game's spoken lines and its marks for what lies outside the picture, on glass so that it reads over grass and snow too.
        float x=mid-(all-25*k)/2;const float y=p.h-96*k;p.glass(x-16*k,y-6*k,all-25*k+32*k,38*k,19*k,in);
        for(auto& b:keys){x+=p.cap(b.first,x,y,in)+9*k;p.text(p.f.text,17,x,y+2.5f*k,fade(rgb(0xE6F0F6),in),b.second,0,0,true);x+=p.wide(p.f.text,17,b.second)+25*k;}}
    const float on=p.ease("gauge",s.gauge.on?1.f:0.f,6,0);static Gauge g;if(s.gauge.on)g=s.gauge;if(on<.01f)return;
    const float speed=p.ease("kmh",float(g.kmh),9),y=p.h-198*k;const std::string n=std::to_string(int(speed+.5f));
    const float wide=p.wide(p.f.bold,52,n);p.text(p.f.bold,52,mid,y,fade(mix(rgb(0xF2F7FA),rgb(0xFFC27A),std::clamp(g.heat,0.f,1.f)),on),n,.5f,0,true);p.text(p.f.text,17,mid+wide/2+9*k,y+31*k,fade(rgb(0xA9BBC6),on),"km/h",0,0,true);
    if(g.metres>=0)p.text(p.f.text,18,mid,y+60*k,fade(rgb(0xCFE8F5),on),std::to_string(g.metres)+" m",.5f,0,true);
    // A thin line under it that fills as the jets burn.
    const float W=150*k,hy=y+58*k-4*k;p.d->AddLine({mid-W/2,hy},{mid+W/2,hy},fade(rgb(0xFFFFFF,.16f),on),2*k);const float heat=p.ease("heat",g.heat,10,0);if(heat>.01f)p.d->AddLine({mid-W/2*heat,hy},{mid+W/2*heat,hy},fade(rgb(0xFFB45E),on),3*k);}
void drawn(Pen& p,const Scene& s,const Camera& c,float w,float h,const Fonts& f,double seconds);
void draw(const Scene& s,const Camera& c,float w,float h,const Fonts& f,double seconds){
    static double last=0;const float dt=float(std::clamp(seconds-last,0.,.1));last=seconds;
    static bool played=s.play;if(played!=s.play){played=s.play;Pen::eased().clear();}   // from building to playing and back: nothing of the one fades out over the other (the catalogue a job was begun from)
    Pen p{ImGui::GetBackgroundDrawList(),f,scale(h),w,h,seconds,dt};
    const bool his=!s.film.on||seconds<s.film.cut||seconds>=s.film.end;if(his)drawn(p,s,c,w,h,f,seconds);   // else the picture is the camera's, and nothing else is in it
    blind(p,s.blind);film(p,s.film);if(!his&&s.film.through){beside=.26f;Run r=s.run;r.on=false;run(p,r,false);if(s.score.on)score(p,s.score);beside=0;}}
void drawn(Pen& p,const Scene& s,const Camera& c,float w,float h,const Fonts& f,double seconds){
    World world{p,c};
    if(c.outline)for(auto& o:world.cover.outlines())for(size_t i=0;i<o.size();++i){const auto &a=o[i],&b=o[(i+1)%o.size()];p.d->AddLine({float(a[0]),float(a[1])},{float(b[0]),float(b[1])},0xffff40ff,1);}
    if(s.greeting.on){greeting(p,s.greeting);return;}
    speech(p,s.speech);if(s.speech.on||s.speech.alone)return;   // nothing else while somebody speaks to him
    if(!s.catalogue.open&&!s.menu.open)song(p,s.song);
    if(s.play)for(auto& f:c.flames)world.flame(f);
    if(s.play)for(auto& q:c.cords)world.cord(q);
    if(s.play&&!s.catalogue.open&&!s.menu.open){for(auto& l:s.lines)world.path(l);for(auto& r:s.rings)world.ring(r);auto names=s.labels;for(auto& q:s.signs)world.sign(q);for(auto& g:s.gems)world.gem(g);for(auto& r:s.racers)world.racer(r,names);world.labels(names);for(auto& q:s.pops)world.pop(q);goal(p,c,s.goal);}   // the places of the job he plays (arena.h)
    if(s.play)fire(p,s.fire);   // under the cards: they keep their colours
    if(s.score.on)score(p,s.score);
    if(s.play){run(p,s.run,s.hint.on);countdown(p,s.go);}
    if(s.play){if(s.catalogue.open)catalogue(p,s);else if(s.menu.open)menu(p,s);else{menu(p,s);tidings(p,s.tidings);hint(p,s.hint,s.score.on||s.run.on);steps(p,s);deeds(p,s);boons(p,s.boons,s.gauge.on);wheel(p,s.wheel);}notes(p,s);if(!s.catalogue.open&&!s.menu.open)chat(p,s);sheets(p,s);question(p,s);return;}   // not the editor
    for(auto& l:s.lines)world.path(l);
    for(auto& r:s.rings)world.ring(r);
    for(auto& q:s.signs)world.sign(q);for(auto& g:s.gems)world.gem(g);
    world.labels(s.labels);
    if(!s.waiting.empty()){const float k=p.k,W=p.wide(f.bold,22,s.waiting)+100*k,x=(w-W)/2,y=h/2-35*k;p.glass(x,y,W,70*k,35*k);for(int i=0;i<8;++i){const float a=float(i)*.7853982f;const float on=float(std::fmod(8-std::fmod(seconds*9,8.)+i,8.))/8;p.d->AddCircleFilled({x+38*k+std::cos(a)*13*k,y+35*k+std::sin(a)*13*k},2.6f*k,fade(Accent,.2f+.8f*on));}
        p.text(f.bold,22,x+68*k,y+19*k,Text,s.waiting);return;}
    if(!s.catalogue.open)job(p,s);
    if(s.barOn&&s.asks.empty()){reticle(p,s);bar(p,s);}
    panel(p,s.catalogue.open?Panel{}:s.panel);catalogue(p,s);
    if(s.asks.empty())keys(p,s,h-44*p.k,w/2);
    if(!s.catalogue.open)news(p,s);
    sheets(p,s);chat(p,s);writing(p,s);question(p,s);toast(p,s);
}
}
}
#endif
