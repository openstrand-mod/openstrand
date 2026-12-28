// The backpack under its load (packlook.h): read from fake memory laid out like the game's, what a copy lacks, the frame over the
// copy's own joints, how close two looks are, and the events it goes out in (gearlook.h).
#define TEST_LABEL "packlook"
#include "gamelayout.h"
#include "gearlook.h"
#include "packlook.h"
#include "../common/test_support.h"
#include <cmath>
using namespace mod;using namespace mod::packlook;
namespace {
constexpr uint64_t Image=0x140000000;
struct Mem : testsup::FlatMemory {
    uint64_t next=0x1000;
    Mem():FlatMemory(0x10000000,0x200000){}
    uint64_t alloc(size_t n){uint64_t a=base+next;next+=(n+15)&~size_t(15);return a;}
    uint64_t text(const std::string& t){const uint64_t a=alloc(t.size()+32);put_bytes(a,t.c_str(),t.size()+1);return a;}
    discovery::Sampler sampler{reader(),Image};
    // An entity with an ArtPartsData of `n` parts of which those in `on` are drawn.
    uint64_t entity(uint64_t vtable,unsigned n,uint32_t on,bool shown){
        const uint64_t e=alloc(0x400);put(e,Image+vtable);put<uint64_t>(e+gear::Flags,shown?gear::FlagVisible:0);
        if(n){const uint64_t apd=alloc(0x200),arr=alloc(8*n);put(e+charlooks::EntityApd,apd);put(apd,Image+charlooks::ApdVtable);put(apd+charlooks::ApdOwner,e);
            put<int32_t>(apd+charlooks::ApdParts,int32_t(n));put(apd+charlooks::ApdPartArray,arr);
            for(unsigned i=0;i<n;++i){const uint64_t p=alloc(0x40);put(arr+8*i,p);put<uint8_t>(p+charlooks::PartFlags,uint8_t(on>>i&1));}}
        return e;}
    void hang(uint64_t parent,const std::vector<std::pair<uint64_t,std::string>>& kids){
        uint64_t at=parent+gear::FirstChild;
        for(const auto& [k,helper]:kids){put(at,k);at=k+gear::NextSibling;put(k+gear::ParentOffset,parent);
            if(!helper.empty()){const uint64_t m=alloc(0x100);put(k+gear::Mover,m);put(m+gear::HelperName,text(helper));}}}
};
std::array<float,4> turn(float a,unsigned axis){std::array<float,4> q{0,0,0,std::cos(a/2)};q[axis]=std::sin(a/2);return q;}
charfit::Frame joints(float out){charfit::Frame f(Joints);for(unsigned j=0;j<Joints;++j){f[j].q=turn(0.05f*float(j%9),j%3);f[j].t={0.01f*float(j),0.02f,0.03f};}
    f[2].t={0,-out,-0.14f};f[15].t={0,-out,-0.14f};f[7].t={-0.17f,0.004f,0.017f};f[11].t={0.17f,0,0.017f};return f;}
void skin(Mem& m,uint64_t e,const charfit::Frame& f,int k=1){
    const uint64_t model=m.alloc(0x400),sk=m.alloc(0x40),rec=m.alloc(48*f.size());m.put(e+game::Entity::Model,model);
    m.put<int32_t>(model+game::SkinnedModel::PoseIndex,k);m.put(model+game::SkinnedModel::skeletonOf(k),sk);m.put(model+game::SkinnedModel::jointsOf(k),rec);
    m.put<int32_t>(sk+game::Skeleton::JointCount,int32_t(f.size()));
    for(size_t j=0;j<f.size();++j){const float r[12]={f[j].q[0],f[j].q[1],f[j].q[2],f[j].q[3],f[j].t[0],f[j].t[1],f[j].t[2],0,1,1,1,0};m.put_bytes(rec+48*j,r,48);}}
bool near(float a,float b,float by){return std::fabs(a-b)<=by;}
}
int main(){
    // The porter's pack as it stood live (gs62) and the copy of it: the cover's size 10 against 13, the tools' piece hidden, the frame folded.
    Mem m;
    const uint64_t pack=m.entity(gear::BackpackVtable,24,0x044413u,false),gun=m.entity(0x3d9c860,5,31,true),belt=m.entity(gear::EntityVtable,5,11,true),
        tools=m.entity(gear::EntityVtable,10,0x41,true),cover=m.entity(gear::EntityVtable,9,1,false),item=m.entity(gear::EntityVtable,1,1,true);
    m.hang(pack,{{gun,"HLP_WeaponGpcs"},{belt,""},{tools,"HLP_WeaponGpcs"},{cover,"HLP_RainCover"},{item,"HLP_Item_a"}});
    skin(m,pack,joints(0.47f));
    const uint64_t copy=m.entity(gear::BackpackVtable,24,0x046013u,true),tools2=m.entity(gear::EntityVtable,10,3,false),cover2=m.entity(gear::EntityVtable,9,1,false),
        item2=m.entity(gear::EntityVtable,2,1,true);
    m.hang(copy,{{tools2,"HLP_WeaponGpcs"},{cover2,"HLP_RainCover"},{item2,"HLP_Item_a"}});skin(m,copy,joints(0.164f),0);
    const auto real=read(m.sampler,pack),have=read(m.sampler,copy);
    CHECK(real&&have);if(!real||!have)return 1;
    CHECK(real->pack.n==24&&real->pack.on==0x044413u&&real->child[Tools]==(Parts{10,0x41,true}));   // the stowed weapon at the same helper is not the tools' piece
    CHECK(real->child[Belt].n==5&&real->child[Cover]==(Parts{9,1,false})&&real->child[PodPouch].n==0);
    CHECK(real->frame&&near(real->frame->t[0][1],-0.47f,1e-6f)&&sane(*real));
    CHECK(!read(m.sampler,cover));                                  // no backpack
    // ---- what the copy lacks
    {
        const auto c=changes(*have,*real);
        const auto has=[&](unsigned piece,int part,bool on){for(const auto& x:c)if(x.piece==piece&&x.part==part&&x.on==on)return true;return false;};
        CHECK(c.size()==6&&has(Cover,0,false)&&has(Children,10,true)&&has(Children,13,false));
        CHECK(has(Tools,1,false)&&has(Tools,6,true)&&has(Tools,-1,true));
        for(const auto& x:c)CHECK(x.piece!=ItemPouch&&x.piece!=Belt);   // another number of parts, or not there: another model
        Look done=*real;done.child[Cover].on=0;CHECK(changes(done,*real).empty());}   // hidden on the porter: no part of it
    // ---- the frame
    {
        Body b;const auto own=readJoints(m.sampler,copy,b);CHECK(own&&b.model&&b.skeleton);
        const auto f=over(*own,*real->frame);
        CHECK(near(f[2].t[1],-0.47f,1e-6f)&&near(f[15].t[1],-0.47f,1e-6f)&&f[30].t==(*own)[30].t&&f[3].t==(*own)[3].t);
        CHECK(moved(f,*own)&&!moved(f,f));
        const auto s=snapshot(copy,f);CHECK(s.entity==copy&&s.joints==Joints&&s.weight==1&&!s.has(0)&&s.has(1)&&s.has(41)&&s.hips==f[1].t);
        auto few=joints(0.3f);few.resize(30);const uint64_t other=m.entity(gear::BackpackVtable,24,1,true);skin(m,other,few);
        const auto l=read(m.sampler,other);CHECK(l&&!l->frame);}    // another skeleton: only its parts
    // ---- the harness: the straps' joints on the wearer's own, however he sits
    {
        const auto named=[&](uint64_t e,const std::vector<std::string>& names){
            uint64_t model=0,sk=0;m.sampler.read(e+game::Entity::Model,&model,8);int32_t k=0;m.sampler.read(model+game::SkinnedModel::PoseIndex,&k,4);
            m.sampler.read(model+game::SkinnedModel::skeletonOf(k),&sk,8);const uint64_t arr=m.alloc(game::Skeleton::JointBytes*names.size());m.put(sk+game::Skeleton::Joints,arr);
            for(size_t j=0;j<names.size();++j)m.put(arr+game::Skeleton::JointBytes*j,m.text(names[j]));};
        std::vector<std::string> strap(HarnessNames.begin(),HarnessNames.end());
        // the porter seated, as read live (gs77): his spine and shoulders, and where the game had his own harness' hips
        charfit::Frame body(12);const std::vector<std::string> bodyNames{"JNT_C_B_000_Root","JNT_C_B_001_Hips","JNT_C_B_002_Spine","JNT_C_B_003_Spine","JNT_C_B_004_Spine","JNT_C_B_005_Spine",
            "JNT_R_B_000_Shoulder","JNT_R_B_001_Arm","JNT_R_B_002_Hand","JNT_C_B_006_Neck","JNT_L_B_000_Shoulder","JNT_L_B_001_Arm"};
        const auto unitOf=[](std::array<float,4> q){float n=0;for(float x:q)n+=x*x;for(float& x:q)x/=std::sqrt(n);return q;};
        body[2].q=unitOf({0.268f,0.042f,0.024f,0.962f});body[2].t={0,0.03f,0};body[3].q=unitOf({0.108f,0.011f,-0.005f,0.994f});body[3].t={0,0.07f,0};
        body[4].q=unitOf({0.103f,0.022f,-0.003f,0.994f});body[4].t={0,0.07f,0};body[5].q=unitOf({0.081f,0,0.003f,0.997f});body[5].t={0,0.07f,0};
        body[6].q=unitOf({-0.097f,-0.127f,0.618f,0.770f});body[6].t={-0.02f,0.2f,0.06f};body[10].q=unitOf({0.738f,-0.652f,-0.149f,0.093f});body[10].t={0.02f,0.2f,0.06f};
        charfit::Frame stands(HarnessJoints);stands[1].t={0,0,1};stands[1].q=unitOf({0,0.707f,0.707f,0});for(unsigned j=2;j<6;++j)stands[j].t={0,j==2?0.03f:0.07f,0};
        stands[8].t={0.005f,0.0118f,-0.1363f};stands[8].q=unitOf({0,0.688f,0.7255f,0});
        const uint64_t man=m.entity(gear::EntityVtable,1,1,true),straps=m.entity(gear::EntityVtable,5,11,true);
        skin(m,man,body);named(man,bodyNames);skin(m,straps,stands,0);named(straps,strap);
        const auto h=harnessOf(m.sampler,straps,man);CHECK(h&&h->at[0]==2&&h->at[4]==6&&h->at[5]==10&&h->own.size()==HarnessJoints);if(!h)return 1;
        const auto f=harnessPose(m.sampler,*h);CHECK(f&&f->size()==HarnessJoints);if(!f)return 1;
        CHECK(near((*f)[1].t[0],0.008f,0.01f)&&near((*f)[1].t[1],0.212f,0.01f)&&near((*f)[1].t[2],-0.150f,0.01f));
        const auto& r=(*f)[1].q;const float side=r[2]<0?-1.f:1.f;
        CHECK(near(side*r[0],0.046f,0.02f)&&near(side*r[1],0.272f,0.02f)&&near(side*r[2],0.959f,0.02f)&&near(side*r[3],0.067f,0.02f));
        CHECK((*f)[2].q==body[2].q&&(*f)[7].q==body[10].q&&(*f)[7].t==body[10].t&&(*f)[8].t==stands[8].t);
        const auto snap=snapshot(straps,*f);CHECK(snap.joints==HarnessJoints&&snap.hips==(*f)[1].t&&snap.has(8));
        // a skeleton without these joints, another piece, and a wearer whose model has changed since
        const uint64_t beast=m.entity(gear::EntityVtable,1,1,true);auto other=bodyNames;other[4]="JNT_C_B_004_Tail";skin(m,beast,body);named(beast,other);
        CHECK(!harnessOf(m.sampler,straps,beast)&&!harnessOf(m.sampler,man,man)&&!harnessOf(m.sampler,straps,0));
        const uint64_t odd=m.entity(gear::EntityVtable,5,11,true);auto wrong=strap;std::swap(wrong[6],wrong[7]);skin(m,odd,stands,0);named(odd,wrong);CHECK(!harnessOf(m.sampler,odd,man));
        skin(m,man,body);CHECK(!harnessPose(m.sampler,*h));}
    // ---- close
    {
        Look a=*real;CHECK(close(a,*real));
        for(auto& x:a.frame->q[4])x=-x;CHECK(close(a,*real));       // the same rotation
        a.frame->t[0][1]=-0.40f;CHECK(!close(a,*real));
        a=*real;a.frame->q[3]=turn(0.6f,0);CHECK(!close(a,*real));
        a=*real;a.pack.on^=1;CHECK(!close(a,*real));a=*real;a.frame.reset();CHECK(!close(a,*real));}
    // ---- the wire
    {
        gearlook::Looks l;l.pack=*real;
        auto ev=gearlook::encode(l,40);CHECK(ev.size()==1+gearlook::PackFrameEvents);
        for(const auto& e:ev)CHECK(gearlook::isEvent(e));
        auto back=gearlook::decode(ev,0);CHECK(back&&back->pack&&back->pack->frame);
        if(back&&back->pack&&back->pack->frame){
            CHECK(back->pack->pack==real->pack&&back->pack->child==real->child&&close(*back->pack,*real));
            for(unsigned j=0;j<SentJoints;++j)for(unsigned i=0;i<4;++i)CHECK(near(std::fabs(back->pack->frame->q[j][i]),std::fabs(real->frame->q[j][i]),0.002f));
            CHECK(near(back->pack->frame->t[0][1],-0.47f,0.0002f)&&near(back->pack->frame->t[1][0],-0.17f,0.0002f));}
        // no room for the whole frame: the parts alone, never half a frame
        ev=gearlook::encode(l,8);CHECK(ev.size()==1);back=gearlook::decode(ev,0);CHECK(back&&back->pack&&!back->pack->frame);
        ev=gearlook::encode(l,40);auto torn=ev;torn.pop_back();CHECK(!gearlook::decode(torn,0));
        torn=ev;torn.push_back(ev[3]);CHECK(!gearlook::decode(torn,0));torn=ev;torn.erase(torn.begin());CHECK(!gearlook::decode(torn,0));
        Look bad=*real;bad.child[Cover].on=1u<<9;CHECK(!sane(bad));l.pack=bad;CHECK(gearlook::encode(l,40).empty());
        bad=*real;bad.frame->t[1][0]=1.6f;CHECK(!sane(bad));bad=*real;bad.frame->q[0]={0,0,0,0};CHECK(!sane(bad));
        gearlook::Looks a,b;a.pack=*real;CHECK(!gearlook::close(a,b)&&!a.empty());b=a;CHECK(gearlook::close(a,b));b.pack->frame->t[0][1]=-0.2f;CHECK(!gearlook::close(a,b));}
    if(failures)return 1;
    std::puts("packlook: ok");return 0;
}
