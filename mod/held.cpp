#include "held.h"
#include "image.h"
#include "codepins.h"
#include "entityspawn.h"
#include "bosstrap.h"
#include "puppet.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
static_assert(mod::held::WireType==mod::gear::GearWireType,"held items ride in the gear state");
namespace mod::held {
namespace {
bool q(const discovery::Sampler& s,uint64_t a,uint64_t& v){v=0;return a&&a<0x800000000000ULL&&s.read(a,&v,8);}
// A printable C string of 1..max characters ("" when any byte is not, or there is no end).
std::string cstr(const discovery::Sampler& s,uint64_t at,unsigned max){
    char text[MaxPath+1]{};if(max>MaxPath||!at||at>=0x800000000000ULL||!s.readOnce(at,text,max+1))return {};
    std::string out;
    for(unsigned i=0;i<=max;++i){if(!text[i])return out;if(text[i]<32||text[i]>126)return {};out+=text[i];}
    return {};
}
// The core table: the wire code of a core is its index + 1.
constexpr Core Cores[]={
    {"assault_rifle",Class::LongGun,PropAssaultRifle,true},{"blood_grenade",Class::Grenade,PropBloodGrenade,true},
    {"electrical_grenade",Class::Grenade,PropElectricGrenade,true},{"grenade",Class::Grenade,PropGrenade,true},
    {"smoke_grenade",Class::Grenade,PropSmokeGrenade,true},{"multi_rod",Class::Tool,PropMultiRod,true},
    {"hand_gun",Class::Handgun,PropHandgun,false},{"shot_gun",Class::LongGun,PropShotgun,false},
    {"maser_gun",Class::Maser,PropNone,false},{"sticky_gun",Class::Handgun,PropNone,false},
    {"amelie_hand_gun",Class::Handgun,PropNone,false},{"cliff_handgun",Class::Handgun,PropNone,false},
    {"bola_gun",Class::LongGun,PropNone,false},{"cliff_rifle",Class::LongGun,PropNone,false},
    {"demens_shotgun",Class::LongGun,PropNone,false},{"vietnam_assault",Class::LongGun,PropNone,false},
    {"vietnam_machinegun",Class::LongGun,PropNone,false},{"grenader",Class::Launcher,PropNone,false},
    {"four_consecutive_missile",Class::Launcher,PropNone,false},{"spread_missile",Class::Launcher,PropNone,false},
    {"ladder",Class::Tool,PropNone,false},{"builder",Class::Tool,PropNone,false},{"pile",Class::Tool,PropNone,false},
    {"coating_spray",Class::Tool,PropNone,false},{"strand",Class::Tool,PropNone,false},
    {"hologram_device",Class::Tool,PropNone,false},{"trekking_pole",Class::Tool,PropNone,false}};
constexpr size_t CoreCount=sizeof Cores/sizeof Cores[0];
static_assert(CoreCount<Other,"codes stay below Other");
// ds/entities/cinematics/*: cutscene entities with the player weapons' own art parts (from Stranded Together partner_gear.cpp kProps).
constexpr Prop Props[PropCount]={
    {"w_assault_rifle","ds/entities/cinematics/demo_apv_asr2_main_def_v04_def","d6215dea-4e9d-7e4c-8ef6-bd9f9751ab39"},
    {"w_blood_grenade","ds/entities/cinematics/demo_grbl_main_def","76840453-91d4-6746-a01c-fada1c6c8bbb"},
    {"w_electric_grenade","ds/entities/cinematics/demo_grdc_main_def","0ffe5ad6-2e4e-d34d-8ee2-86c28c78874b"},
    {"w_grenade","ds/entities/cinematics/demo_grfl_main_def","7b42becd-2980-9c46-8418-c27e17fe5255"},
    {"w_smoke_grenade","ds/entities/cinematics/demo_grsm_main_def","9f924eca-835d-434e-bd7e-5a06ed29c976"},
    {"w_multi_rod","ds/entities/cinematics/demo_mrod_main_def","e00d083a-7090-284b-aa9f-fca80353a2d4"},
    {"w_hand_gun","ds/entities/cinematics/demo_hag2_main_def","af940392-03bd-ea4f-a161-dcb1fe17a44e"},
    {"w_shot_gun","ds/entities/cinematics/demo_shg2_main_def","c739ae4a-1ed9-2d47-8c91-e237dab76b69"}};
int hex(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
bool startsWith(const std::string& s,const char* p){return s.rfind(p,0)==0;}
}
const Core* cores(size_t& n){n=CoreCount;return Cores;}
const Prop& prop(int id){
    if(id<0||id>=PropCount)throw std::out_of_range("no such held prop");
    return Props[id];
}
bool parseGuid(const char* text,uint8_t (&out)[16]){
    if(!text||std::strlen(text)!=36)return false;
    uint8_t raw[16]{};unsigned n=0;
    for(unsigned i=0;i<36;++i){
        if(i==8||i==13||i==18||i==23){if(text[i]!='-')return false;continue;}
        int hi=hex(text[i]),lo=i+1<36?hex(text[i+1]):-1;
        if(hi<0||lo<0||n>=16)return false;
        raw[n++]=uint8_t(hi*16+lo);++i;
    }
    if(n!=16)return false;
#ifndef MUTANT_HELD_GUID_ORDER
    const uint8_t order[16]={3,2,1,0,5,4,7,6,8,9,10,11,12,13,14,15};   // Data1, Data2, Data3 little-endian, Data4 as written
#else
    const uint8_t order[16]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
#endif
    for(unsigned i=0;i<16;++i)out[i]=raw[order[i]];
    return true;
}
std::optional<AssetCommand> parseAssetCommand(const std::string& line, const std::string& stamp) {
    if (stamp.empty()) return std::nullopt;
    std::istringstream in(line);
    std::string verb, given, extra;
    in >> verb;
    AssetCommand out;
    if (verb == "assetdrop") {
        out.drop = true;
    } else if (verb == "assetspawn") {
        auto& pos = out.at.position;
        uint8_t guid[16]{};
        if (!(in >> out.path >> out.guid >> pos[0] >> pos[1] >> pos[2]) ||
            !parseGuid(out.guid.c_str(), guid) ||
            std::none_of(std::begin(guid), std::end(guid), [](uint8_t byte) { return byte != 0; }))
            return std::nullopt;
        if (out.path.size() > 5 && out.path.compare(out.path.size() - 5, 5, ".core") == 0)
            out.path.resize(out.path.size() - 5);
#ifndef MUTANT_HELD_ASSET_PATH
        if (out.path.empty() || out.path.size() > 255 || out.path.front() == '/' || out.path.back() == '/' ||
            out.path.find('/') == std::string::npos || out.path.find("//") != std::string::npos ||
            out.path.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789/_-") != std::string::npos)
            return std::nullopt;
#endif
        if (!std::all_of(pos.begin(), pos.end(), [](double v) { return std::isfinite(v) && std::abs(v) < 1e6; }))
            return std::nullopt;
        out.at.rotation = {1,0,0,0,1,0,0,0,1};
    } else {
        return std::nullopt;
    }
#ifndef MUTANT_HELD_ASSET_STAMP
    if (!(in >> given) || given != stamp || (in >> extra)) return std::nullopt;
#endif
    return out;
}
bool AssetSpawn::begin(const AssetCommand& command, uint64_t now) {
    if (busy() || command.drop || !api_.begin) return false;
    const Prop asset{"asset", command.path.c_str(), command.guid.c_str()};
    token_ = api_.begin(asset, command.at);
    startedAt_ = now;
    return busy();
}
AssetSpawn::Step AssetSpawn::tick(uint64_t now) {
    if (!busy()) return Step::Idle;
    if (entity_) {
        if (api_.alive && api_.alive(entity_)) return Step::Idle;
        drop();
        return Step::Lost;
    }
    uint64_t entity = 0;
    const auto state = api_.poll ? api_.poll(token_, entity) : Poll::Failed;
    if (state == Poll::Ready && entity) {
        entity_ = entity;
        return Step::Realized;
    }
    if (state == Poll::Loading && now - startedAt_ < TimeoutMs) return Step::Loading;
    drop();
    return state == Poll::Loading ? Step::TimedOut : Step::Failed;
}
void AssetSpawn::drop() {
    if (busy() && api_.end) api_.end(token_, entity_);
    token_ = entity_ = 0;
}

Item classify(const std::string& path){
    if(!startsWith(path,CorePrefix))return {};
    const std::string name=path.substr(std::strlen(CorePrefix));
    if(name.empty()||name.size()>48)return {};
    for(char c:name)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'))return {};
#ifndef MUTANT_HELD_PROJECTILE
    if(startsWith(name,"projectile_")||name.find("parameter")!=std::string::npos||name.find("config")!=std::string::npos)return {};
#endif
    for(size_t i=0;i<CoreCount;++i){
        const std::string core=Cores[i].name;
        // The climbing anchor has a core for every level: pile, pile_lv2 ...
        if(name==core||(core=="pile"&&startsWith(name,"pile")))return {uint8_t(i+1),uint8_t(Cores[i].cls)};
    }
    if(name.find("grenade")!=std::string::npos)return {Other,uint8_t(Class::Grenade)};
    return {};
}
Class classOf(const Item& i){
    if(i.code==0)return Class::Unknown;
    if(i.code==Other)return i.cls>=1&&i.cls<=6?Class(i.cls):Class::Unknown;
    return i.code<=CoreCount?Cores[i.code-1].cls:Class::Unknown;
}
const char* className(Class c){
    switch(c){
    case Class::Handgun:return "handgun";case Class::LongGun:return "long gun";case Class::Launcher:return "launcher";
    case Class::Grenade:return "grenade";case Class::Maser:return "maser gun";case Class::Tool:return "tool";
    default:return "unknown";}
}
std::string describe(const Item& i){
    if(i.code==0)return "-";
    if(i.code==Other)return std::string("other (")+className(classOf(i))+")";
    if(i.code>CoreCount)return "unknown code "+std::to_string(i.code);
    return std::string(Cores[i.code-1].name)+" ("+className(Cores[i.code-1].cls)+")";
}
int propFor(const Item& i,bool fallback){
    if(i.code==0)return PropNone;
    if(i.code!=Other&&i.code<=CoreCount&&Cores[i.code-1].prop>=0)return Cores[i.code-1].prop;
    if(!fallback)return PropNone;
    switch(classOf(i)){
    case Class::Handgun:case Class::Maser:return PropHandgun;
    case Class::LongGun:case Class::Launcher:return PropAssaultRifle;
    case Class::Grenade:return PropGrenade;
    default:return PropNone;   // a tool: a gun in place of a ladder would mislead
    }
}
int handOf(const std::string& h){
    // "MTP_R_Hand_a" .. "MTP_L_Hand_c": the helpers the game hangs a drawn weapon on (WeaponInstance::AttachTo, 0x2911300).
    if(h.size()!=12||h[11]<'a'||h[11]>'c')return -1;
    if(h.compare(0,11,"MTP_R_Hand_")==0)return Right;
#ifndef MUTANT_HELD_LEFT_HAND
    if(h.compare(0,11,"MTP_L_Hand_")==0)return Left;
#endif
    return -1;
}
const char* handHelper(int hand){return hand==Left?"MTP_L_Hand_a":"MTP_R_Hand_a";}
Held read(const std::vector<gear::Node>& nodes,mod::ImageBase image,const std::function<std::string(uint64_t)>& corePath){
    Held out{};
    for(const auto& n:nodes){
#ifndef MUTANT_HELD_ANY_CHILD
        if(n.parent>=0||n.vtable!=image+gear::WeaponVtable)continue;
#else
        if(n.vtable!=image+gear::WeaponVtable)continue;
#endif
#ifndef MUTANT_HELD_HIDDEN
        if(!(n.flags&gear::FlagVisible))continue;   // a hidden weapon hangs on the backpack, or waits for the next draw
#endif
        int hand=handOf(n.helper);
        if(hand<0||out[hand].code)continue;
        out[hand]=classify(corePath?corePath(n.entity):std::string());
    }
    return out;
}
std::vector<std::string> describeWeapons(const std::vector<gear::Node>& nodes,mod::ImageBase image,const std::function<std::string(uint64_t)>& corePath){
    std::vector<std::string> rows;
    for(const auto& n:nodes){
        if(n.vtable!=image+gear::WeaponVtable)continue;
        char b[40];std::snprintf(b,sizeof b,"%llx",static_cast<unsigned long long>(n.entity));
        const int hand=handOf(n.helper);const std::string path=corePath?corePath(n.entity):std::string();
        rows.push_back(std::string("HELDREAD weapon ")+b+" helper "+(n.helper.empty()?"-":n.helper)+" hand "+(hand==Right?"right":hand==Left?"left":"none")
            +" visible "+((n.flags&gear::FlagVisible)?"1":"0")+" path "+(path.empty()?"-":path)+" item "+describe(classify(path)));
    }
    if(rows.empty())rows.push_back("HELDREAD no weapon entity among the porter's children");
    return rows;
}
std::optional<std::vector<gear::Node>> weapons(const discovery::Sampler& s,uint64_t porter){
    std::vector<gear::Node> out;uint64_t c=0;
    if(!porter||!q(s,porter+gear::FirstChild,c))return std::nullopt;
    for(unsigned n=0;c&&n<gear::MaxSiblings;++n){
        uint64_t vt=0,next=0;
        if(!q(s,c,vt)||!q(s,c+gear::NextSibling,next))return std::nullopt;
        if(vt==s.base+gear::WeaponVtable){
            gear::Node w;w.entity=c;w.vtable=vt;w.parent=-1;
            uint64_t mover=0,text=0;
            q(s,c+gear::Flags,w.flags);
            if(q(s,c+gear::Mover,mover)&&mover&&q(s,mover,w.moverVtable)&&q(s,mover+gear::HelperName,text))w.helper=cstr(s,text,gear::MaxHelper);
            out.push_back(w);
        }
        c=next;
    }
    return out;
}
std::string resourcePath(const discovery::Sampler& s,uint64_t entity){
    uint64_t box=0,entry=0,text=0;
    if(!q(s,entity+ResourceRef,box)||!box||!q(s,box,entry)||!entry||!q(s,entry+EntryString,text)||!text)return {};
    return cstr(s,text,MaxPath);
}
ds::CargoEvent encode(const Held& h){
    ds::CargoEvent e;e.type=WireType;
    e.item=uint32_t(h[Right].code)|uint32_t(h[Right].cls)<<8|uint32_t(h[Left].code)<<16|uint32_t(h[Left].cls)<<24;
    e.ref=WireMark;
    return e;
}
bool isHeld(const ds::CargoEvent& e){return e.type==WireType&&(e.ref>>32)==2;}
namespace {
bool itemValid(const Item& i){
    if(i.code==0)return i.cls==0;
    if(i.code==Other)return i.cls>=1&&i.cls<=6;
    return i.code<=CoreCount&&i.cls==uint8_t(Cores[i.code-1].cls);
}
}
std::optional<Held> decode(const ds::CargoEvent& e){
    if(!isHeld(e))return std::nullopt;
#ifndef MUTANT_HELD_RESERVED
    if(e.ref&0xffffffffull)return std::nullopt;   // a later version's fields: not understood
#endif
    Held h;
    h[Right]={uint8_t(e.item),uint8_t(e.item>>8)};h[Left]={uint8_t(e.item>>16),uint8_t(e.item>>24)};
#ifndef MUTANT_HELD_RANGE
    for(const auto& i:h)if(!itemValid(i))return std::nullopt;
#endif
    return h;
}
bool Sender::due(const std::optional<Held>& read,uint64_t now,bool resend){
    if(!read)return false;
    if(!candidate_||*read!=*candidate_){candidate_=read;since_=now;}
#ifndef MUTANT_HELD_STABLE
    if(now-since_<Stable)return false;
#endif
    const bool changed=!sent_||*candidate_!=*sent_;
    if(!resend&&!changed)return false;
#ifndef MUTANT_HELD_GAP
    if(!resend&&sentOnce_&&now-lastSend_<MinGap)return false;
#endif
    sent_=candidate_;lastSend_=now;sentOnce_=true;return true;
}
void Slot::clear(Api& api,Counters& n){
    if((token_||entity_)&&api.end){api.end(token_,entity_);++n.ended;}
    *this=Slot{};
}
void Slot::step(uint64_t key,int hand,uint64_t body,int want,bool shown,const puppet::Transform& at,Api& api,uint64_t now,unsigned* budget,
    const std::function<void(const std::string&)>& log,Counters& n){
    auto say=[&](const std::string& what){if(log)log("HELD player "+std::to_string(key)+(hand==Left?" left: ":" right: ")+what+"\n");};
    if(body!=body_){if(state_!=State::Idle||has_>=0)clear(api,n);body_=body;retryAt_=0;}
    if(!body)return;
#ifndef MUTANT_HELD_CHANGE
    if(has_>=0&&want!=has_){say("drops "+std::string(prop(has_).key));clear(api,n);body_=body;}
#endif
    switch(state_){
    case State::Idle:{
        if(want<0||now<retryAt_||(budget&&!*budget))return;
        const Prop& p=prop(want);
        uint64_t token=api.begin?api.begin(p,at):0;
        if(budget)--*budget;
        if(!token){retryAt_=now+RetryMs;++n.failed;say(std::string("the game refused ")+p.key+" (tried again in 30 s)");return;}
        token_=token;has_=want;state_=State::Loading;startedAt_=now;++n.begun;
        say(std::string("making ")+p.key);
        return;}
    case State::Loading:{
        uint64_t entity=0;
        Poll r=api.poll?api.poll(token_,entity):Poll::Failed;
        if(r==Poll::Loading&&now-startedAt_>=LoadTimeoutMs){r=Poll::Failed;++n.timeouts;say(std::string(prop(has_).key)+" did not load in 15 s");}
        if(r==Poll::Loading)return;
        if(r==Poll::Failed){
            if(api.end)api.end(token_,0);
            ++n.failed;token_=0;has_=-1;state_=State::Idle;retryAt_=now+RetryMs;return;}
        if(!entity||!api.attach||!api.attach(entity,body,handHelper(hand))){
            say(std::string("could not hang ")+prop(has_).key+" on the hand");
            if(api.end)api.end(token_,entity);
            ++n.failed;token_=0;has_=-1;state_=State::Idle;retryAt_=now+RetryMs;return;}
        entity_=entity;state_=State::Ready;shown_=shown;
        if(api.visible)api.visible(entity,shown);
        ++n.attached;say(std::string(prop(has_).key)+" is in the hand");
        return;}
    case State::Ready:
#ifndef MUTANT_HELD_ALIVE
        if(!api.alive||!api.alive(entity_)){
            ++n.lost;say(std::string(prop(has_).key)+" was taken away by the game");
            if(api.end)api.end(token_,entity_);
            token_=0;entity_=0;has_=-1;state_=State::Idle;retryAt_=now+2000;return;}
#endif
        if(shown!=shown_){if(api.visible)api.visible(entity_,shown);shown_=shown;}
        return;
    }
}
size_t Hangers::props() const {size_t k=0;for(auto& [key,b]:bodies_)for(auto& s:b.slots)k+=s.ready();return k;}
void Hangers::clear(){
    for(auto& [key,b]:bodies_)for(auto& s:b.slots)s.clear(api_,n_);
    bodies_.clear();
}
void Hangers::tick(uint64_t world,const std::vector<Wearer>& wearers,uint64_t now){
    if(world!=world_){
        // A new world: its entities replaced the old ones; ours are forgotten, never touched.
        for(auto& [key,b]:bodies_)for(auto& s:b.slots)s.forget();
        bodies_.clear();world_=world;
    }
    if(!world)return;
    for(auto it=bodies_.begin();it!=bodies_.end();){
        const bool listed=std::any_of(wearers.begin(),wearers.end(),[&](const Wearer& w){return w.key==it->first;});
#ifndef MUTANT_HELD_LEAVE
        if(!listed){for(auto& s:it->second.slots)s.clear(api_,n_);it=bodies_.erase(it);continue;}
#else
        (void)listed;
#endif
        ++it;
    }
    unsigned budget=PerTick;
    for(const auto& w:wearers){
        auto& b=bodies_[w.key];
        if(b.body!=w.body){for(auto& s:b.slots)s.clear(api_,n_);b.body=w.body;}
        if(!w.body)continue;
        auto site=look_?look_(w.body):std::optional<gear::Site>{};
        if(!site)continue;   // never act at an unreadable place
        for(int hand=0;hand<Hands;++hand){
#ifndef MUTANT_HELD_MIX
            const int want=w.held?propFor((*w.held)[hand],fallback_):PropNone;
#else
            const int want=w.held?propFor((*w.held)[Right],fallback_):PropNone;
#endif
            b.slots[hand].step(w.key,hand,w.body,want,site->shown,site->at,api_,now,&budget,log_,n_);
        }
    }
}
Api nativeApi(discovery::Sampler& s,std::function<uint64_t()> porter,std::function<void(const std::string&)> log){
#ifndef _WIN32
    (void)s;(void)porter;(void)log;throw std::runtime_error("native held-item API requires Windows");
#else
    // The spawner's pinned calls are entityspawn.cpp's; what stays here is the prop's own: hanging it on a hand and showing it.
    static const codepins::Table entries={
        {"set parent and attach",0x234ceb0,{0x48,0x85,0xc9,0x0f,0x84,0xd8,0x00,0x00,0x00,0x53,0x56,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,0x69,0x41,0xc1,0x02,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x48,0x48},
            // the Xbox app's build: the same exported function (SetParentAndAttachToHelper's binding thunk jumps to it), other registers and a
            // longer rel32 to the final ret; the same arguments (entity rcx, parent rdx, helper name r8, flag r9b)
            {{"xbox",{0x48,0x85,0xc9,0x0f,0x84,-1,-1,-1,-1,0x53,0x55,0x56,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x48,0x48}}}},
        {"set visible",0x2361e90,{0x48,0x85,0xc9,0x0f,0x85,0xa7,0xd7,0xff,0xff,0xc3}},
    };
    static codepins::Once checkedPins;checkedPins.require(s,entries,"held item functions");
    auto spawn=std::make_shared<entityspawn::Api>(entityspawn::nativeApi(s,std::move(porter),std::move(log),"HELD"));
    using AttachFn=void(*)(uint64_t,uint64_t,const char*,bool);using VisibleFn=void(*)(uint64_t,bool);
    auto attach=reinterpret_cast<AttachFn>(s.base+AttachToParent);auto visible=reinterpret_cast<VisibleFn>(s.base+SetVisible);
    auto identity=[spawn](uint64_t e){return spawn->alive(e);};
    Api a;
    a.begin=[spawn](const Prop& p,const puppet::Transform& at)->uint64_t{
        uint8_t guid[16];
        if(!parseGuid(p.guid,guid))return 0;
        return spawn->begin(p.path,guid,at);};
    a.poll=[spawn](uint64_t token,uint64_t& entity){return spawn->poll(token,entity);};
    a.attach=[identity,attach](uint64_t e,uint64_t parent,const std::string& helper){
        if(!identity(e)||!parent)return false;
        attach(e,parent,helper.c_str(),false);return true;};
    a.visible=[identity,visible](uint64_t e,bool on){if(identity(e))visible(e,on);};
    a.alive=identity;
    a.forgetWorld=[spawn]{spawn->forgetWorld();};
    a.end=[spawn](uint64_t token,uint64_t entity){spawn->end(token,entity);};
    return a;
#endif
}
}
