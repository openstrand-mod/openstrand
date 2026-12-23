#include "codepins.h"
#include "image.h"
#include "hudmarkers.h"
#include "../common/hash.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include "codepatch.h"
namespace mod::hudmarkers {
uint64_t iconId(uint64_t player){
    const uint64_t h=common::fnv1a64(std::to_string(player),common::Fnv64ShortBasis);
    return 0x4d50000000000000ull|(h&0xffffffffffffull);
}
std::vector<Mark> marks(const mapicons::Board::Picture& p,uint32_t area,const std::set<uint64_t>& drawn,const std::array<double,3>* here,size_t limit){
    std::vector<std::pair<double,Mark>> found;
    for(uint32_t i=0;i<p.count&&i<mapicons::MaxIcons;++i){const auto& n=p.icons[i];
#ifndef MUTANT_HUDMARKERS_DRAWN
        if(drawn.count(n.id))continue;
#else
        (void)drawn;
#endif
        if(area&&n.area&&n.area!=area)continue;
        if(!std::isfinite(n.x)||!std::isfinite(n.y)||!std::isfinite(n.z))continue;
        Mark m;m.player=n.relayId;m.x=n.x;m.y=n.y;m.z=n.z;m.id=(n.id&0xffffffffffffull)|0x4855000000000000ull;
        double d=0;if(here){const double dx=n.x-(*here)[0],dy=n.y-(*here)[1],dz=n.z-(*here)[2];d=dx*dx+dy*dy+dz*dz;}
        found.push_back({d,m});}
#ifndef MUTANT_HUDMARKERS_FARTHEST
    std::stable_sort(found.begin(),found.end(),[](const auto& a,const auto& b){return a.first<b.first;});
#endif
    std::vector<Mark> out;for(auto& f:found){if(out.size()>=std::min(limit,MaxMarks))break;out.push_back(f.second);}
    return out;
}
void Board::publish(const std::vector<Mark>& v){
    const unsigned next=(current_.load(std::memory_order_relaxed)+1)%Slots;auto& p=slots_[next];
    p.count=uint32_t(std::min(v.size(),MaxMarks));for(uint32_t i=0;i<p.count;++i)p.marks[i]=v[i];
    current_.store(next,std::memory_order_release);
}
void Board::read(Picture& out) const {out=slots_[current_.load(std::memory_order_acquire)];}
uint8_t scaleAlias(uint8_t k){
    // 0x3089aa0's table at 0x3089bf8 (kind-9 for kinds 9..0x2d): the kind whose item it reads next; 0x1a reads none.
    static const uint8_t alias[0x25]={0x33,0x3b,0x39,0x34,0x3c,0x3a,0x4d,0x4e,0x4f,0x50,0x51,0x52,0x53,0x54,0x55,0x56,0x57,0x1a,
                                      0x6b,0x7a,0x87,0x6c,0x7b,0x88,0x59,0x5a,0x5b,0x5c,0x5d,0x5e,0x5f,0x61,0x62,0x63,0x64,0x66,0x67};
    return k>=9&&k<=0x2d?alias[k-9]:k;
}
bool safeSource(uint8_t k){
#ifndef MUTANT_HUDMARKERS_SOURCE
    return k>=1&&k<=LastKind&&k!=0xaf&&k!=DefaultKind;
#else
    return k>=1&&k<=LastKind;
#endif
}
bool Restyle::due(size_t i,const SlotState& s,uint8_t mark,uint8_t target,uint64_t frame){
    if(i>=HudSlots)return false;
    auto& m=seen_[i];
#ifndef MUTANT_HUDMARKERS_GAMESLOT
    if(s.kind!=mark||!ownId(s.id)){m=Seen{};return false;}   // free, the game's own or another kind: never touched
#else
    if(s.kind!=mark){m=Seen{};return false;}
#endif
    if(s.state!=SlotAssigned){if(m.valid)m.lapsed=true;return false;}   // the game assigns it again when it is back in 2
    bool same=m.valid&&m.id==s.id;   // still the slot as the mod left it: the game has not assigned it since
#ifndef MUTANT_HUDMARKERS_INDEX
    same=same&&m.index==s.index;
#endif
#ifndef MUTANT_HUDMARKERS_LAPSE
    same=same&&!m.lapsed;
#endif
    if(target==mark){
#ifndef MUTANT_HUDMARKERS_BACK
        if(same&&m.target!=mark)return true;   // it shows the mod's look: the kind's own again
#endif
        m=Seen{};return false;                 // the game's own look already
    }
    if(!same||m.target!=target)return true;
#ifndef MUTANT_HUDMARKERS_RETRY
    return s.other&&frame>=m.frame+RetryFrames;
#else
    (void)frame;return s.other;
#endif
}
void Restyle::done(size_t i,const SlotState& s,uint8_t mark,uint8_t target,uint64_t frame){
    if(i>=HudSlots)return;
    auto& m=seen_[i];if(target==mark){m=Seen{};return;}
    m.valid=true;m.lapsed=false;m.target=target;m.index=s.index;m.id=s.id;m.frame=frame;
}
namespace {
template<class T> bool get(const Read& read,uint64_t at,T& v){return at&&read(at,&v,sizeof v);}
// A counted string's bytes (the field points at them): printable ASCII, at most 96.
std::string text(const Read& read,uint64_t at){
    std::string s;if(!at)return s;
    auto put=[&](char c){if(!c)return false;s.push_back(c>=0x20&&c<0x7f?c:'?');return true;};
    for(size_t done=0;done<96;done+=16){
        char chunk[16];
        if(read(at+done,chunk,sizeof chunk)){for(char c:chunk)if(!put(c))return s;continue;}
        for(size_t k=0;k<sizeof chunk;++k){char c=0;if(!read(at+done+k,&c,1)||!put(c))return s;}   // a page ends inside
    }
    return s;
}
std::string hex(uint64_t v,int width=0){char b[24];std::snprintf(b,sizeof b,"0x%0*llx",width,static_cast<unsigned long long>(v));return b;}
}
std::vector<std::string> iconTable(const Read& read,uint64_t icons){
    std::vector<std::string> rows;std::string none;unsigned with=0;
    for(unsigned k=0;k<=LastKind;++k){
        uint64_t item=0,icon=0;
        if(!get(read,icons+0x20+8*uint64_t(k),item)){rows.push_back("HUD icon table unreadable at kind "+hex(k,2)+"\n");return rows;}
        if(!item){none+=" "+hex(k,2);continue;}
        ++with;get(read,item+0x20,icon);
        float height=0,scale=0;int32_t count=0;uint64_t data=0;
        if(icon){get(read,icon+0x38,height);get(read,icon+0x40,scale);get(read,icon+0x20,count);get(read,icon+0x28,data);}
        char head[200];std::snprintf(head,sizeof head,"HUD icon %s item %s icon %s height %.2f scale %.2f textures %d",hex(k,2).c_str(),hex(item).c_str(),hex(icon).c_str(),double(height),double(scale),int(count));
        std::string row=head;
        for(int32_t t=0;data&&t<count&&t<8;++t){
            uint64_t texture=0,name=0;int32_t size[2]{};get(read,data+8*uint64_t(t),texture);
            if(texture){get(read,texture+0x48,size);get(read,texture+0x40,name);}
            row+=" | "+hex(texture)+" "+std::to_string(size[0])+"x"+std::to_string(size[1])+" '"+text(read,name)+"'";
        }
        rows.push_back(row+"\n");
    }
    rows.push_back("HUD icons: "+std::to_string(with)+" kinds with an item; none:"+none+"\n");
    return rows;
}
std::vector<FarName> farNames(const mapicons::Board::Picture& p,const std::vector<Mark>& marks,size_t most){
    std::vector<FarName> out;
#ifndef MUTANT_HUDMARKERS_NAMES_LIMIT
    most=std::min(most,MaxFarNames);
#endif
    for(const auto& m:marks){
        if(out.size()>=most)break;
        const mapicons::Icon* icon=nullptr;
        for(uint32_t i=0;i<p.count&&i<mapicons::MaxIcons;++i)if(((p.icons[i].id^m.id)&0xffffffffffffull)==0){icon=&p.icons[i];break;}
        if(!icon)continue;
        std::u16string name;
        for(size_t k=0;k<mapicons::NameChars&&icon->name[k];++k){const char16_t c=icon->name[k];
#ifndef MUTANT_HUDMARKERS_MARKUP
            if(c=='<'||c=='>'||c=='{'||c=='}')continue;   // the UI's markup characters (as nametag::fromUtf8)
#endif
            name.push_back(c);}
        if(name.empty())continue;
        FarName f;f.player=m.player;f.key=m.id;f.at={m.x,m.y,double(m.z)+NameHeight};f.name=std::move(name);out.push_back(std::move(f));
    }
    return out;
}
namespace {
std::atomic<uint8_t> source{DefaultIconSource};std::atomic<bool> styled{DefaultIconSource!=NoIcon};   // styled: a source was ever set
}
bool setIconSource(uint8_t k){
    if(k!=NoIcon&&!safeSource(k))return false;
    source.store(k,std::memory_order_relaxed);if(k!=NoIcon)styled.store(true,std::memory_order_relaxed);return true;
}
uint8_t iconSource(){return source.load(std::memory_order_relaxed);}
namespace {
// The game's code the markers use (build 13300582 RVAs): the call of the HUD's sort in the world-marker producer, the sort, the
// record adder, the slot assignment, the layer's texture getter, and twelve bytes of padding after the producer for the stub.
constexpr uint64_t CallSite=0x3096571,Sort=0x30934b0,Add=0x308ea00,Stub=0x309694c,Assign=0x3091090,Shown=0x1dde990,CameraGetter=0x3703ab0;
constexpr size_t CameraBytes=0x3c;   // what the readers of the camera use: the place (3 x f64) and the rotation (9 x f32) at +0x18
}
const codepins::Table& codePins(){
    // The Xbox app's build (docs/design/xbox.md) compiled each of them to other bytes (read in both builds): the call's argument
    // is in r13 there (rcx = the list, as the producer's own first argument), the adder keeps rbp/rsi/rdi and has a 0x70 frame, the
    // slot assignment keeps r13 for r14/r15 and a 0x70 frame, and the texture getter does not spill rbx or keep rdi.
    static const codepins::Table pins={
        {"HUD marker sort call",CallSite-3,{0x48,0x8b,0xce,0xe8,0x3a,0xcf,0xff,0xff},{{"xbox",{0x49,0x8b,0xcd,0xe8,-1,-1,-1,-1}}}},
        {"HUD marker adder",Add,{0x4c,0x89,0x44,0x24,0x18,0x53,0x55,0x56,0x41,0x55,0x41,0x57,0x48,0x83,0xec,0x40},
            {{"xbox",{0x4c,0x89,0x44,0x24,0x18,0x55,0x56,0x57,0x48,0x83,0xec,0x70,0xc5,0xf8,0x10,0x41,0x40}}}},
        {"HUD marker sort",Sort,{0x48,0x89,0x7c,0x24,0x18,0x55,0x48,0x8b,0xec,0x48,0x83,0xec,0x50,0x48,0x8b,0x05}},
        // The slot assignment (its first test reads the slot's kind at +0xac against 0xaf) and the layer's texture getter.
        {"HUD slot assignment",Assign,{0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x58,0x80,0xba,0xac,0x00,0x00,0x00,0xaf},
            {{"xbox",{0x40,0x53,0x55,0x56,0x57,0x41,0x55,0x48,0x83,0xec,0x70,0x80,0xba,0xac,0x00,0x00,0x00,0xaf,0x41,0x0f,0xb6,0xf8}}}},
        {"HUD texture getter",Shown,{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x01,0x33,0xc9,0x89},
            {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x01,0x48,0x8b,0x18,0x48,0x85,0xdb,0x74,0x2f}}}}};
    return pins;}
// The projector's camera getter (menu+8, then +0xd0, then +0x20, each tested for null; then the camera's virtual +0x98 fills the
// camera). Optional: without it the HUD works and an aimed ping falls back to the porter's place.
const codepins::Table& cameraPins(){
    static const codepins::Table pins={
        {"HUD camera getter",CameraGetter,{0x40,0x53,0x48,0x81,0xec,0x90,0x00,0x00,0x00,0x48,0x8b,0x41,0x08,0x48,0x8b,0xda,0x48,0x85,0xc0,0x0f},
            {{"xbox",{}}}}};   // no function there: its projector (0x3862af0) has the getter inlined (cameraOnXbox below)
    return pins;}
// The Xbox build's inlined getter, in its projector: menu (rdx) +8, +0xd0, +0x20, each tested; then `call [rax+0x98]`.
const std::vector<codepins::OnlyPin>& xboxCameraPins(){
    static const std::vector<codepins::OnlyPin> pins={
        {"HUD camera chain start (menu+8)",image::BuildOnly{"xbox",0x3862b78},{0x48,0x8b,0x4a,0x08}},
        {"HUD camera chain (+0xd0, +0x20, the camera's vtable)",image::BuildOnly{"xbox",0x3862ba5},
            {0x48,0x85,0xc9,0x0f,0x84,-1,-1,-1,-1,0x48,0x8b,0x89,0xd0,0x00,0x00,0x00,0x48,0x85,0xc9,0x0f,0x84,-1,-1,-1,-1,0x48,0x8b,0x49,0x20,0x48,0x85,0xc9,0x0f,0x84,-1,-1,-1,-1,0x48,0x8b,0x01}},
        {"HUD camera fill call (vtable +0x98)",image::BuildOnly{"xbox",0x3862beb},{0xff,0x90,0x98,0x00,0x00,0x00}}};
    return pins;}
bool xboxBuild(const discovery::Sampler& s){return codepins::buildName(s)=="xbox";}
// The twelve padding bytes the jump stub goes in: after the producer on the pinned build, after the sort on the Xbox build.
uint64_t stubAddress(const discovery::Sampler& s){
#ifndef MUTANT_HUDMARKERS_STUB_PINNED
    return xboxBuild(s)?s.base.only(XboxStub):s.base+Stub;
#else
    return s.base+Stub;
#endif
}
std::string checkCode(const discovery::Sampler& s){
    for(const auto& p:codePins())if(auto why=codepins::differs(s,p);!why.empty())return why;
#ifndef MUTANT_HUDMARKERS_NO_REACH
    if(auto why=codepins::reaches(s,"HUD marker sort call",CallSite,1,5,Sort);!why.empty())return why;   // the call is the sort's
#endif
    uint8_t pad[12]{};
    if(!s.read(stubAddress(s),pad,12))return "HUD padding unreadable";
    for(auto x:pad)if(x!=0xcc)return "HUD padding in use";
    return {};}
std::string checkCamera(const discovery::Sampler& s){
    if(xboxBuild(s)){
        for(const auto& p:xboxCameraPins())if(auto why=codepins::compare(s,p);!why.empty())return why;
        return {};}
    for(const auto& p:cameraPins())if(auto why=codepins::differs(s,p);!why.empty())return why;
    return {};}
bool cameraOnXbox(void* menu,void* out){
    auto at=[](const void* p,uint64_t off){void* v=nullptr;std::memcpy(&v,static_cast<const uint8_t*>(p)+off,sizeof v);return v;};
    if(!menu||!out)return false;
    void* a=at(menu,8);if(!a)return false;
#ifndef MUTANT_HUDMARKERS_CAMERA_CHAIN
    void* b=at(a,0xd0);if(!b)return false;
#else
    void* b=at(a,0xd8);if(!b)return false;
#endif
    void* cam=at(b,0x20);if(!cam)return false;
    void* vt=at(cam,0);if(!vt)return false;
    using Fill=const uint8_t*(*)(void*,void*,void*);
    alignas(16) uint8_t scratch[0x60]{},zero[16]{};
    const Fill fill=reinterpret_cast<Fill>(at(vt,0x98));if(!fill)return false;
    const uint8_t* got=fill(cam,scratch,zero);if(!got)return false;
    std::memcpy(out,got,CameraBytes);return true;}
#ifdef _WIN32
namespace {
constexpr uint64_t LogicVtable=0x3e53b50;
// The marker HUD logic L: the list at +0x1a3c0, the icon resource at +0x1a358, 256 slots of 0x130 from +0x80. A slot:
// layer count +0x10 and array +0x18, kind +0xac, id +0xb0, record index +0xbc, state +0xca. A layer's texture binding +0x158.
constexpr uint64_t ListInLogic=0x1a3c0,IconsInLogic=0x1a358,FirstSlot=0x80,SlotSize=0x130,SlotLayers=0x10,SlotLayerArray=0x18,
                   SlotKind=0xac,SlotId=0xb0,SlotIndex=0xbc,SlotStateAt=0xca,LayerTexture=0x158;
using SortFn=void(*)(void*);using AddFn=void(*)(void*,uint8_t,const float*,void*,uint64_t,uint8_t);
using AssignFn=void(*)(void*,void*,uint8_t);using ShownFn=void*(*)(void*);using CameraFn=bool(*)(void*,void*);
std::atomic<const Board*> board{nullptr},pings{nullptr},help{nullptr},cases{nullptr};std::atomic<uint8_t> kind{DefaultKind};SortFn sort=nullptr;AddFn add=nullptr;
AssignFn assign=nullptr;ShownFn shown=nullptr;CameraFn cameraOf=nullptr;mod::ImageBase imageBase={};
constexpr uint64_t MenuInLogic=0x18;
std::atomic<bool> cameraWanted{false};std::array<Camera,8> cameras{};std::atomic<unsigned> cameraCurrent{0};std::atomic<bool> cameraRead{false};
std::atomic<uint64_t> frames{0},added{0},kept{0},restyled{0},lastLogic{0};
Restyle restyle;   // the HUD job's own
template<class T> T at(const uint8_t* p,uint64_t offset){T v;std::memcpy(&v,p+offset,sizeof v);return v;}
// The camera the HUD is about to project with, read the way its projector does (0x3703ab0 on menu = *(L+0x18)).
void readCamera(uint8_t* logic,uint64_t frame){
    if(!cameraWanted.load(std::memory_order_relaxed)||!cameraOf)return;
    void* menu=at<void*>(logic,MenuInLogic);if(!menu)return;
    alignas(16) uint8_t out[0x60]{};
    if(!cameraOf(menu,out))return;
    const unsigned next=(cameraCurrent.load(std::memory_order_relaxed)+1)%cameras.size();Camera& c=cameras[next];
    std::memcpy(c.at.data(),out,24);std::memcpy(c.rot.data(),out+0x18,36);c.frame=frame;
    cameraCurrent.store(next,std::memory_order_release);cameraRead.store(true,std::memory_order_release);
}
// The mod's slots get the look of the source kind (or their own back), with the game's own assignment 0x3091090.
// The textures of one look: none when it is the mark's own (nothing to set), or when the kind has nothing to draw with
// or its scale would read a missing item (the slot is then left as it is).
struct Look {uint8_t kind=0;bool usable=false;void* want[MaxLayers]{};int32_t wanted=0;};
Look lookAt(uint8_t* icons,uint8_t target,uint8_t mark){
    Look l;l.kind=target;
    if(target==mark){l.usable=true;return l;}
    auto item=[icons](uint8_t k){return at<uint8_t*>(icons,0x20+8*uint64_t(k));};
    uint8_t* it=item(target);uint8_t* icon=it?at<uint8_t*>(it,0x20):nullptr;
    if(!icon||!item(scaleAlias(target)))return l;
    const int32_t n=at<int32_t>(icon,0x20);auto* data=at<void**>(icon,0x28);if(n<=0||!data)return l;
    l.wanted=std::min<int32_t>(n,int32_t(MaxLayers));for(int32_t j=0;j<l.wanted;++j)l.want[j]=data[j];
    l.usable=true;return l;
}
void restyleSlots(uint8_t* logic,uint8_t mark,uint64_t frame){
    const uint8_t from=source.load(std::memory_order_relaxed);
    auto* icons=at<uint8_t*>(logic,IconsInLogic);if(!icons)return;
    // At most three looks a frame (the source's, down, caught), each read once.
    Look looks[3];size_t known=0;
    auto lookFor=[&](uint8_t target)->const Look&{
        for(size_t k=0;k<known;++k)if(looks[k].kind==target)return looks[k];
        if(known==3)return looks[2];   // three targets at most (the source's or the mark's, down, caught)
        looks[known]=lookAt(icons,target,mark);return looks[known++];};
    for(size_t i=0;i<HudSlots;++i){
        uint8_t* slot=logic+FirstSlot+SlotSize*i;
        SlotState s;s.kind=slot[SlotKind];s.state=slot[SlotStateAt];s.id=at<uint64_t>(slot,SlotId);s.index=at<uint32_t>(slot,SlotIndex);
        const uint8_t target=lookOf(s.id,mark,from);const Look& look=lookFor(target);
        if(!look.usable)continue;   // nothing to draw with: the slot keeps its look
        void* const* want=look.want;const int32_t wanted=look.wanted;
        const int32_t layers=at<int32_t>(slot,SlotLayers);auto* layer=at<uint8_t**>(slot,SlotLayerArray);
        const bool usable=layer&&layers>0&&layers<=int32_t(MaxLayers);
        if(usable&&target!=mark&&s.kind==mark&&ownId(s.id)&&s.state==SlotAssigned)
            for(int32_t j=0;j<layers&&j<wanted;++j){uint8_t* e=layer[j];if(!e||!at<void*>(e,LayerTexture))continue;
                void* now=shown(e+LayerTexture);if(now&&now!=want[j]){s.other=true;break;}}
        if(!restyle.due(i,s,mark,target,frame)||!usable)continue;
        slot[SlotKind]=target;assign(logic,slot,1);slot[SlotKind]=s.kind;
        restyle.done(i,s,mark,target,frame);restyled.fetch_add(1,std::memory_order_relaxed);
    }
}
// The HUD's sort, after the game has added its own records: the mod's first. No allocation of the mod's, no lock.
void addAll(void* list,const Board* b,uint8_t k){
    Board::Picture p;b->read(p);
    const int32_t before=*reinterpret_cast<const int32_t*>(static_cast<uint8_t*>(list)+8);   // the list's count
    for(uint32_t i=0;i<p.count&&i<MaxMarks;++i){alignas(16) const float to[4]={p.marks[i].x,p.marks[i].y,p.marks[i].z,0};add(list,k,to,nullptr,p.marks[i].id,0);}
    const int32_t after=*reinterpret_cast<const int32_t*>(static_cast<uint8_t*>(list)+8);
    added.fetch_add(p.count,std::memory_order_relaxed);if(after>before)kept.fetch_add(uint64_t(after-before),std::memory_order_relaxed);
}
std::atomic<const cargolabels::Board*> labels{nullptr};std::atomic<uint32_t> labelRecords{0},labelCargo{0},labelHidden{0};
void hook(void* list){
    if(auto* l=labels.load(std::memory_order_acquire)){
        const auto* p=static_cast<const uint8_t*>(list);const auto c=cargolabels::apply(at<uint8_t*>(p,0x10),at<int32_t>(p,8),l->now());
        labelRecords.store(c.records,std::memory_order_relaxed);labelCargo.store(c.cargo,std::memory_order_relaxed);labelHidden.store(c.hidden,std::memory_order_relaxed);}
    if(auto* b=board.load(std::memory_order_acquire)){
        const uint8_t k=kind.load(std::memory_order_relaxed);
        addAll(list,b,k);
        if(auto* q=pings.load(std::memory_order_acquire))addAll(list,q,k);
        const Board* h=help.load(std::memory_order_acquire);
        if(h)addAll(list,h,k);
        if(auto* c=cases.load(std::memory_order_acquire))addAll(list,c,k);
        const uint64_t frame=frames.fetch_add(1,std::memory_order_relaxed);
        auto* logic=static_cast<uint8_t*>(list)-ListInLogic;
        if(at<uint64_t>(logic,0)==imageBase+LogicVtable){
            lastLogic.store(reinterpret_cast<uint64_t>(logic),std::memory_order_relaxed);
            // Far players and pings: never before a source was set. Help marks: their states' icons from the start.
            if(styled.load(std::memory_order_relaxed)||h)restyleSlots(logic,k,frame);
            readCamera(logic,frame);
        }
    }
    sort(list);
}
codepatch::Group patches("hudmarkers");
}
void install(discovery::Sampler& s,const Board& b){
    if(auto why=checkCode(s);!why.empty())throw std::runtime_error("HUD marker code: "+why);
    // The camera getter is optional: without it the HUD works and an aimed ping falls back to the porter's place.
    if(checkCamera(s).empty())cameraOf=xboxBuild(s)?reinterpret_cast<CameraFn>(&cameraOnXbox):reinterpret_cast<CameraFn>(s.base+CameraGetter);
    imageBase=s.base;sort=reinterpret_cast<SortFn>(s.base+Sort);add=reinterpret_cast<AddFn>(s.base+Add);
    assign=reinterpret_cast<AssignFn>(s.base+Assign);shown=reinterpret_cast<ShownFn>(s.base+Shown);board.store(&b,std::memory_order_release);
    const uint64_t stub=stubAddress(s);
    const auto rel=codepatch::rel32(s.base+CallSite+5,stub);if(!rel)throw std::runtime_error("HUD code cannot be written");
    std::string why;   // the call's four displacement bytes: one store inside one cache line
    if(!patches.apply({codepatch::code("HUD stub",stub,codepatch::jump(codepatch::Jump::Rax12,stub,reinterpret_cast<uint64_t>(hook))),
        codepatch::code("HUD call",s.base+CallSite+1,codepatch::bytesOf(*rel))},why))throw std::runtime_error(why);
}
void attach(const Board& b){pings.store(&b,std::memory_order_release);}
void attachHelp(const Board& b){help.store(&b,std::memory_order_release);}
void attachLabels(const cargolabels::Board& b){labels.store(&b,std::memory_order_release);}
cargolabels::Counts labelCounts(){return {labelRecords.load(std::memory_order_relaxed),labelCargo.load(std::memory_order_relaxed),labelHidden.load(std::memory_order_relaxed)};}
void attachCases(const Board& b){cases.store(&b,std::memory_order_release);}
void wantCamera(bool on){if(on&&!cameraWanted.load(std::memory_order_relaxed))cameraRead.store(false,std::memory_order_release);cameraWanted.store(on,std::memory_order_relaxed);}
bool camera(Camera& out){if(!cameraRead.load(std::memory_order_acquire))return false;out=cameras[cameraCurrent.load(std::memory_order_acquire)];return true;}
void setKind(uint8_t k){if(safeKind(k))kind.store(k,std::memory_order_relaxed);}
std::vector<std::string> iconTableNow(discovery::Sampler& s){
    const uint64_t logic=lastLogic.load(std::memory_order_relaxed);uint64_t vtable=0,icons=0;
    if(!logic)return {"HUD icons: no HUD seen yet (player_hud on, in the world)\n"};
    if(!s.read(logic,&vtable,8)||vtable!=s.base+LogicVtable||!s.read(logic+IconsInLogic,&icons,8)||!icons)return {"HUD icons: the HUD logic is gone or unreadable\n"};
    return iconTable([&s](uint64_t a,void* p,size_t n){return s.read(a,p,n);},icons);
}
Stats stats(){return {frames.load(std::memory_order_relaxed),added.load(std::memory_order_relaxed),kept.load(std::memory_order_relaxed),restyled.load(std::memory_order_relaxed)};}
#else
void install(discovery::Sampler&,const Board&){throw std::runtime_error("the HUD needs the game");}
void attach(const Board&){}
void attachHelp(const Board&){}
void attachCases(const Board&){}
void attachLabels(const cargolabels::Board&){}
cargolabels::Counts labelCounts(){return {};}
void wantCamera(bool){}
bool camera(Camera&){return false;}
void setKind(uint8_t){}
std::vector<std::string> iconTableNow(discovery::Sampler&){return {"HUD icons: the HUD needs the game\n"};}
Stats stats(){return {};}
#endif
}
