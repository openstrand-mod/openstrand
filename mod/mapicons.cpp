#include "codepins.h"
#include "image.h"
#include "mapicons.h"
#include "gamelayout.h"
#include "../common/hash.h"
#include "fast_timers.h"
#include "serverinfo.h"
#include "../world/json.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include "codepatch.h"
namespace mod::mapicons {
Answer parse(const std::string& body){
    Answer a;
    try{
        auto d=json::parse(body);if(d.get("format").integer()!=1)return a;
        a.on=d.get("on").boolean();{const auto w=d.get("wait_ms").integer();a.waitMs=w>0?uint64_t(w):0;}
        for(auto& p:d.get("players").items()){Player n;n.id=p.get("id").string();n.name=p.get("name").string();n.x=p.get("x").real(NAN);n.y=p.get("y").real(NAN);n.z=p.get("z").real(NAN);n.area=uint32_t(p.get("area").integer());a.players.push_back(std::move(n));}
        a.read=true;
    }catch(const std::exception&){a=Answer{};}
    return a;
}
void setName(Icon& n,const std::string& utf8){
    auto w=serverinfo::wide(utf8);size_t k=std::min(w.size(),NameChars);
#ifndef MUTANT_MAPICONS_SPLIT
    if(k&&k<w.size()&&w[k-1]>=0xd800&&w[k-1]<0xdc00)--k;
#endif
    std::memcpy(n.name,w.data(),k*sizeof(char16_t));n.name[k]=0;
}
std::vector<Icon> icons(const Answer& a,const std::string& self){
    std::vector<Icon> out;
#ifndef MUTANT_MAPICONS_OFF
    if(!a.read||!a.on)return out;
#endif
    for(auto& p:a.players){
#ifndef MUTANT_MAPICONS_SELF
        if(!self.empty()&&p.id==self)continue;
#endif
#ifndef MUTANT_MAPICONS_PLACE
        if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)||std::fabs(p.x)>100000||std::fabs(p.y)>100000||std::fabs(p.z)>100000)continue;
#endif
#ifndef MUTANT_MAPICONS_MANY
        if(out.size()==MaxIcons)break;
#endif
        const uint64_t h=common::fnv1a64(p.id,common::Fnv64ShortBasis);
        Icon n;try{size_t used=0;n.relayId=std::stoull(p.id,&used);if(used!=p.id.size())n.relayId=0;}catch(const std::exception&){}n.x=float(p.x);n.y=float(p.y);n.z=float(p.z);n.area=p.area;n.id=0x4d50000000000000ull|(h&0xffffffffffffull);setName(n,p.name);out.push_back(n);
    }
    return out;
}
void Board::publish(const std::vector<Icon>& v){
    const unsigned next=(current_.load(std::memory_order_relaxed)+1)%Slots;Picture& p=slots_[next];
    p.count=uint32_t(std::min(v.size(),MaxIcons));for(uint32_t i=0;i<p.count;++i)p.icons[i]=v[i];
    current_.store(next,std::memory_order_release);
}
void Board::read(Picture& out) const {out=slots_[current_.load(std::memory_order_acquire)];}
bool Board::nameOf(uint64_t id,char16_t (&out)[NameChars+1]) const {
    const Picture& p=slots_[current_.load(std::memory_order_acquire)];
    for(uint32_t i=0;i<p.count&&i<MaxIcons;++i)if(p.icons[i].id==id){
#ifndef MUTANT_MAPICONS_NAME
        std::memcpy(out,p.icons[i].name,sizeof out);
#else
        std::memcpy(out,p.icons[0].name,sizeof out);
#endif
        return out[0]!=0;}
    return false;
}
void fillItem(uint8_t (&item)[ItemSize],const Icon& n,uint8_t kind){
    std::memset(item,0,ItemSize);const float place[4]={n.x,n.y,n.z,0};const float alpha=1;
    std::memcpy(item,place,16);std::memcpy(item+0x10,place,16);item[0x20]=kind;std::memcpy(item+0x28,&n.id,8);std::memcpy(item+0x3c,&alpha,4);
}
uint64_t pollAfter(uint64_t own,uint64_t server){
#ifndef MUTANT_MAPICONS_WAIT
    return std::max(own,std::min(server,mod::activeTimers().mapIconsMaxWaitMs));
#else
    return own;
#endif
}
uint64_t delayAfter(bool good,unsigned& failures){const auto& t=mod::activeTimers();if(good){failures=0;return t.mapIconsPollMs;}return ++failures<3?t.mapIconsPollMs:t.mapIconsBackoffMs;}
Link::Link(Get get,Board& board,std::string self,Schedule schedule):get_(std::move(get)),board_(board),self_(std::move(self)),schedule_(std::move(schedule)){
    if(!schedule_)schedule_=delayAfter;
    thread_=std::thread([this]{run();});}
Link::~Link(){{std::lock_guard<std::mutex> g(lock_);stop_=true;}wake_.notify_all();thread_.join();}
void Link::setExtra(std::vector<Icon> v){{std::lock_guard<std::mutex> g(lock_);extra_=std::move(v);}wake_.notify_all();}
Link::Counters Link::counters() const {std::lock_guard<std::mutex> g(lock_);return counters_;}
void Link::run(){
    unsigned failures=0;std::unique_lock<std::mutex> g(lock_);
    while(!stop_){
        g.unlock();auto r=get_();g.lock();++counters_.reads;
        Answer a;if(r.status==200)a=parse(r.body);
        auto v=icons(a,self_);
#ifndef MUTANT_MAPICONS_STUCK
        if(a.read||failures>=2){
#else
        if(a.read&&a.on){
#endif
            counters_.on=a.read&&a.on;v.insert(v.end(),extra_.begin(),extra_.end());counters_.shown=unsigned(std::min(v.size(),MaxIcons));board_.publish(v);}
        const uint64_t wait=pollAfter(schedule_(a.read,failures),a.waitMs);
        auto seen=extra_.size();wake_.wait_for(g,std::chrono::milliseconds(wait),[&]{return stop_||extra_.size()!=seen;});
    }
}
// The game's code install() changes and calls, each build's bytes (the Xbox app's build: another compile,
// docs/design/xbox.md; its calls' displacements differ, so there the calls are checked by where they reach).
const codepins::Table& pins(){
    static const codepins::Table t={
        {"map update",CallSite,{0xe8,0x08,0x2e,0x00,0x00,0x48,0x8b,0xcb,0xe8,0xe0,0x6f,0x00,0x00},
         {{"xbox",{0xe8,-1,-1,-1,-1,0x48,0x8b,0xcb,0xe8,-1,-1,-1,-1}}}},
        {"map icon list",AddItem,{0x40,0x55,0x53,0x57,0x48,0x8d,0xac,0x24,0x60,0xff,0xff,0xff,0x48,0x81,0xec,0xa0},
         {{"xbox",{0x40,0x55,0x53,0x57,0x41,0x57,0x48,0x8d,0x6c,0x24,0x88,0x48,0x81,0xec,0x78,0x01}}}},
        {"map label",LabelSite,{0xe8,0xe5,0x99,0x02,0x00,0x48,0x8b,0x4d,0x10},{{"xbox",{0xe8,-1,-1,-1,-1,0x48,0x8b,0x4d,0x10}}}},
        {"string make",TextMake,{0x40,0x53,0x48,0x83,0xec,0x20},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48}}}},
        {"string assign",TextAssign,{0x48,0x89,0x5c,0x24,0x08}},
        {"string drop",TextDrop,{0x48,0x8b,0x09,0xb8,0xff}}};
    return t;
}
std::string checkCode(const discovery::Sampler& s){
    if(auto why=codepins::check(s,pins());!why.empty())return "map code differs: "+why;
#ifndef MUTANT_MAPICONS_NO_REACH
    if(auto why=codepins::reaches(s,"map update",CallSite,1,5,Gather);!why.empty())return why;
    if(auto why=codepins::reaches(s,"map label",LabelSite,1,5,Label);!why.empty())return why;
#endif
    return {};
}
#ifdef _WIN32
namespace {
using GatherFn=void(*)(void*,float);using AddFn=bool(*)(void*,void*);using Text=uint64_t;using LabelFn=void(*)(void*,Text*,Text*,uint8_t);
LabelFn labelOriginal=nullptr;void(*textMake)(Text*,const char16_t*)=nullptr;void(*textAssign)(Text*,const Text*)=nullptr;void(*textDrop)(Text*)=nullptr;
std::atomic<const Board*> board{nullptr},extraBoard{nullptr};std::atomic<uint8_t> kind{DefaultKind},extraKind{0};std::atomic<bool> hooked{false};GatherFn original=nullptr;AddFn addItem=nullptr;
std::atomic<uint64_t> updates{0},taken{0},refused{0},extraTaken{0},extraRefused{0};std::atomic<uint32_t> shownArea{0},mode{0};
// The map's own update, before it gathers its icons (sorting and slots are done in there). No allocation, no lock.
void hook(void* map,float dt){
    if(auto* b=board.load(std::memory_order_acquire)){
        auto* m=static_cast<uint8_t*>(map);uint32_t area=0;
        if(auto* shown=*reinterpret_cast<uint8_t**>(m+0x1d10))area=*reinterpret_cast<uint16_t*>(shown+0x20);
        shownArea.store(area,std::memory_order_relaxed);mode.store(m[0x1d1a],std::memory_order_relaxed);updates.fetch_add(1,std::memory_order_relaxed);
        unsigned no=0;auto add=[&](uint8_t* item){if(addItem(map,item))return true;++no;return false;};
        unsigned yes=addIcons(*b,area,kind.load(std::memory_order_relaxed),add);
        if(auto* e=extraBoard.load(std::memory_order_acquire)){const unsigned before=no,more=addIcons(*e,area,extraKind.load(std::memory_order_relaxed),add);yes+=more;
            extraTaken.fetch_add(more,std::memory_order_relaxed);extraRefused.fetch_add(no-before,std::memory_order_relaxed);}
        taken.fetch_add(yes,std::memory_order_relaxed);refused.fetch_add(no,std::memory_order_relaxed);
    }
    original(map,dt);
}
// The text of the icon under the cursor: the game's, then this player's name for an icon of the mod's.
void label(void* item,Text* title,Text* detail,uint8_t flag){
    labelOriginal(item,title,detail,flag);
    auto* b=board.load(std::memory_order_acquire);if(!b||!item||!title)return;
    uint64_t id=0;std::memcpy(&id,static_cast<uint8_t*>(item)+0x28,8);if((id>>56)!=0x4d)return;
    char16_t name[NameChars+1];
    if(!b->nameOf(id,name)){auto* e=extraBoard.load(std::memory_order_acquire);if(!e||!e->nameOf(id,name))return;}
    Text t=0;textMake(&t,name);textAssign(title,&t);textDrop(&t);
}
codepatch::Group patches("mapicons");
}
void install(discovery::Sampler& s,const Board& b){
    if(auto why=checkCode(s);!why.empty())throw std::runtime_error(why);
    uint8_t pad[12]{},labelPad[12]{};
    if(!s.read(s.base+Stub,pad,12)||!s.read(s.base+LabelStub,labelPad,12))throw std::runtime_error("map padding unreadable");
    for(int i=0;i<12;++i)if(pad[i]!=0xcc||labelPad[i]!=0xcc)throw std::runtime_error("map padding in use");
    labelOriginal=reinterpret_cast<LabelFn>(s.base+Label);textMake=reinterpret_cast<void(*)(Text*,const char16_t*)>(s.base+TextMake);textAssign=reinterpret_cast<void(*)(Text*,const Text*)>(s.base+TextAssign);textDrop=reinterpret_cast<void(*)(Text*)>(s.base+TextDrop);
    original=reinterpret_cast<GatherFn>(s.base+Gather);addItem=reinterpret_cast<AddFn>(s.base+AddItem);board.store(&b,std::memory_order_release);
    // Each padding becomes `mov rax, hook; jmp rax`, then the call's four displacement bytes (one store) point at it.
    using codepatch::Jump;using codepatch::jump;const mod::ImageBase B=s.base;
    const auto rel=codepatch::rel32(B+CallSite+5,B+Stub),rel2=codepatch::rel32(B+LabelSite+5,B+LabelStub);
    if(!rel||!rel2)throw std::runtime_error("map code cannot be written");
    const std::vector<codepatch::Item> items={
        codepatch::code("stub",B+Stub,jump(Jump::Rax12,B+Stub,reinterpret_cast<uint64_t>(hook))),
        codepatch::code("call",B+CallSite+1,codepatch::bytesOf(*rel)),
        codepatch::code("label stub",B+LabelStub,jump(Jump::Rax12,B+LabelStub,reinterpret_cast<uint64_t>(label))),   // the map is closed now: nothing runs the label call
        codepatch::code("label call",B+LabelSite+1,codepatch::bytesOf(*rel2))};
    std::string why;if(!patches.apply(items,why))throw std::runtime_error(why);
    hooked.store(true,std::memory_order_release);
}
void setKind(uint8_t k){kind.store(k,std::memory_order_relaxed);}
void attach(const Board& e,uint8_t k){extraKind.store(k,std::memory_order_relaxed);extraBoard.store(&e,std::memory_order_release);}
void setAttachedKind(uint8_t k){extraKind.store(k,std::memory_order_relaxed);}
bool installed(){return hooked.load(std::memory_order_acquire);}
Stats stats(){return {updates.load(std::memory_order_relaxed),taken.load(std::memory_order_relaxed),refused.load(std::memory_order_relaxed),shownArea.load(std::memory_order_relaxed),mode.load(std::memory_order_relaxed),extraTaken.load(std::memory_order_relaxed),extraRefused.load(std::memory_order_relaxed)};}
std::function<uint32_t()> nativeArea(discovery::Sampler& s){
    static const uint8_t want[12]={0x48,0x83,0xec,0x28,0x48,0x8b,0x05,0x7d,0xe8,0x4b,0x05,0x48};
    if(!mod::codepins::differs(s,"area function",game::GameModule::AreaId,want,12).empty())throw std::runtime_error("area function differs");
    auto* sp=&s;const mod::ImageBase base=s.base;
    return [sp,base]()->uint32_t{uint64_t module=0;if(!sp->read(base+game::GameModule::Slot,&module,8)||!module)return 0;const uint32_t a=reinterpret_cast<uint16_t(*)(uint64_t)>(base+game::GameModule::AreaId)(module);return a==0xffff?0:a;};
}
#else
void install(discovery::Sampler&,const Board&){throw std::runtime_error("the map needs the game");}
void setKind(uint8_t){}
void attach(const Board&,uint8_t){}
void setAttachedKind(uint8_t){}
bool installed(){return false;}
Stats stats(){return {};}
std::function<uint32_t()> nativeArea(discovery::Sampler&){throw std::runtime_error("the map needs the game");}
#endif
}
