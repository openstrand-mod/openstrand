#include "silhouette.h"
namespace mod::silhouette {
Joints find(const std::vector<std::string>& names){
    Joints j;auto has=[](const std::string& s,const char* what){return s.find(what)!=std::string::npos;};
    for(size_t i=0;i<names.size();++i){const auto& s=names[i];const int n=int(i);if(s.rfind("JNT_",0)!=0||s.size()<12||s.compare(5,3,"_B_")!=0)continue;
        if(s[4]=='C'){if(has(s,"_Hips"))j.hips=n;else if(has(s,"_Spine"))j.chest=n;else if(has(s,"_Neck")){if(j.neck<0)j.neck=n;}else if(has(s,"_Head")){if(j.head<0)j.head=n;}continue;}   // the last of the spine, the first of the neck
        if(s[4]!='L'&&s[4]!='R')continue;
        auto& k=j.side[s[4]=='L'?0:1];
        if(has(s,"_001_Arm"))k.arm=n;else if(has(s,"_002_Arm"))k.elbow=n;else if(has(s,"_003_Hand"))k.hand=n;
        else if(has(s,"_100_Leg"))k.thigh=n;else if(has(s,"_101_Leg"))k.knee=n;else if(has(s,"_102_Foot"))k.foot=n;else if(has(s,"_103_Toe"))k.toe=n;}
    return j;
}
Vec3 world(const puppet::Transform& b,const Vec3& m){
    Vec3 out=b.position;for(size_t i=0;i<3;++i)for(size_t k=0;k<3;++k)out[i]+=m[k]*double(b.rotation[3*k+i]);
    return out;
}
std::vector<Part> person(const Joints& j,const std::vector<Vec3>& at){
    std::vector<Part> out;if(!j.person())return out;
    auto have=[&](int i){return i>=0&&size_t(i)<at.size();};
    auto limb=[&](int a,int b,float round){if(have(a)&&have(b))out.push_back({{at[size_t(a)],at[size_t(b)]},round});};
    if(have(j.head)){   // the joint is where the skull begins: the head goes on past it, away from the neck
        const Vec3 h=at[size_t(j.head)];Vec3 up{0,0,1};if(have(j.neck)){const auto& n=at[size_t(j.neck)];double l=0;for(size_t i=0;i<3;++i){up[i]=h[i]-n[i];l+=up[i]*up[i];}l=std::sqrt(l);if(l>.01)for(auto& u:up)u/=l;else up={0,0,1};}
        out.push_back({{h,{h[0]+up[0]*.12,h[1]+up[1]*.12,h[2]+up[2]*.12}},.13f});}
    limb(j.chest,have(j.neck)?j.neck:j.head,.1f);
    // Chest and belly: between both shoulders and both hips, so that he is as broad as he is turned.
    {Part t;t.round=.13f;for(auto& s:j.side)for(int i:{s.arm,s.thigh})if(have(i))t.at.push_back(at[size_t(i)]);for(int i:{j.hips,j.chest})if(have(i))t.at.push_back(at[size_t(i)]);out.push_back(std::move(t));}
    for(auto& s:j.side){limb(s.arm,s.elbow,.085f);limb(s.elbow,s.hand,.075f);if(have(s.hand)&&have(s.elbow))out.push_back({{at[size_t(s.hand)]},.1f});
        limb(s.thigh,s.knee,.12f);limb(s.knee,s.foot,.095f);limb(s.foot,s.toe,.08f);}
    return out;
}
std::vector<Part> standing(const Vec3& f){
    auto up=[&](double z){return Vec3{f[0],f[1],f[2]+z};};
    return {{{up(1.62),up(1.72)},.14f},{{up(.95),up(1.4)},.27f},{{up(.1),up(.95)},.2f}};
}
Part box(const puppet::Transform& at,const Vec3& half,float round){
    Part p;p.round=round;for(int i=0;i<8;++i)p.at.push_back(world(at,{i&1?half[0]:-half[0],i&2?half[1]:-half[1],i&4?half[2]:-half[2]}));
    return p;
}
Part pod(const puppet::Transform& at){const auto& p=at.position;return {{{p[0],p[1],p[2]-.1},{p[0],p[1],p[2]+.1}},.15f};}
Vec3 caseHalf(uint8_t v){return {.191,v==3?.198:v<2?.066:.132,v==0?.137:.274};}
std::vector<Part> load(const puppet::Transform& pack,const std::vector<carryplace::Placed>& cases){
    std::vector<Part> out{box(pack,{.2,.1,.3},.05f)};
    auto cell=[&](const Vec3& low,const Vec3& high){puppet::Transform t=pack;t.position=world(pack,{(low[0]+high[0])/2,(low[1]+high[1])/2,(low[2]+high[2])/2});out.push_back(box(t,{(high[0]-low[0])/2,(high[1]-low[1])/2,(high[2]-low[2])/2},.01f));};
    for(auto& c:cases){
        const Vec3 half=caseHalf(c.volume);const auto& q=c.rel.position;const auto& r=c.rel.rotation;const bool back=c.slot==1&&c.volume!=0&&std::fabs(q[0])<.25;
        if(back&&std::fabs(r[4])>.8)cell({-half[0],q[1]-half[1],GridLow},{half[0],q[1]+half[1],GridHigh});           // its thickness away from the back
        else if(back&&std::fabs(r[5])>.8)cell({-half[0],GridFar,q[2]-half[1]},{half[0],GridNear,q[2]+half[1]});    // on top of the others
        else out.push_back(box(carryplace::compose(pack,c.rel),half,.01f));}
    return out;
}
}
