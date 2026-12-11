#include "held.h"
#include "codepins.h"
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
Held read(const std::vector<gear::Node>& nodes,uint64_t image,const std::function<std::string(uint64_t)>& corePath){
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
std::vector<std::string> describeWeapons(const std::vector<gear::Node>& nodes,uint64_t image,const std::function<std::string(uint64_t)>& corePath){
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
Teardown teardownPlan(bool realized,bool alive,bool loaded,bool canRemove,bool* release){
    bool dummy=true;bool& r=release?*release:dummy;
    r=true;
    if(realized){
        if(!alive)return Teardown::Nothing;
        if(!canRemove){r=false;return Teardown::Leak;}
        return Teardown::RemoveEntity;
    }
    if(loaded){
        if(!canRemove){r=false;return Teardown::Leak;}
        return Teardown::RealizeAndRemove;
    }
    return Teardown::Cancel;
}
Api nativeApi(discovery::Sampler& s,std::function<uint64_t()> porter,std::function<void(const std::string&)> log){
#ifndef _WIN32
    (void)s;(void)porter;(void)log;throw std::runtime_error("native held-item API requires Windows");
#else
    // Every address was checked against the executable and in the RE atlas (game_offsets.md, "Held items and weapons on
    // other players' bodies"). The calls run without a guard (no structured exceptions here), so every pointer a call reads
    // is checked first, and the whole API is off until `others_held_apply` is set.
    static const codepins::Table entries={
        {"create spawner",0x2380870,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41,0x56,0x48,0x83,0xec,0x30,0x33,0xc0,0x48,0x8b,0xd9,0x48}},
        {"start spawner",0x237df80,{0x4c,0x8b,0xdc,0x53,0x41,0x56,0x48,0x83,0xec,0x58,0x48,0x8b,0x05,0x9f,0x30,0xbe,0x02,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x38,0x80,0xb9,0x6a,0x01,0x00,0x00,0x00}},
        {"realize spawner",0x2375ba0,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0xc2,0xbc,0xff,0xff,0x48,0x8b,0x8b,0x70,0x01,0x00,0x00,0x33,0xd2,0x48,0x85,0xc9,0x48,0x8d,0x41,0xe0,0x48,0x0f}},
        {"cancel spawner",0x2372cb0,{0x40,0x57,0x48,0x83,0xec,0x30,0x80,0xb9,0x69,0x01,0x00,0x00,0x00,0x48,0x8b,0xf9,0x0f,0x85,0x25,0x01,0x00,0x00,0x48,0x8b,0x81,0x50,0x01,0x00,0x00,0x48,0x85,0xc0}},
        {"remove entity",0x235b8f0,{0x48,0x8b,0xd1,0x45,0x33,0xc9,0x48,0x8b,0x0d,0x73,0x95,0x86,0x05,0x45,0x33,0xc0,0x48,0x8b,0x01,0x48,0xff,0x60,0x20}},
        {"string constructor",0x190aa00,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0xc7,0x01,0x00,0x00,0x00,0x00}},
        {"string destructor",0x190ad20,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x19,0x48,0x8d,0x05,0x70,0x7f,0xc5,0x02,0x48,0x83,0xeb,0x10,0x48,0x3b,0xd8,0x74,0x27,0xb8,0xff,0xff,0xff,0xff,0xf0,0x0f}},
        {"streaming reference copy",0x1ddb460,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x7c,0x24,0x18,0x41,0x56,0x48,0x83,0xec,0x20,0x48,0x8b,0x02,0x4c,0x8b,0xf2,0x48,0x8b,0xd9,0x48,0x8b,0x38,0x48,0x8b,0x01,0x48}},
        {"streaming register",0x1de3f30,{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x50,0x48,0x8d,0x59,0x68,0x48,0x8b,0xe9,0x48,0x8b,0xcb,0x4d,0x8b}},
        {"spawner constructor vtable",0x236cfce,{0x48,0x8d,0x05,-1,-1,-1,-1,0x44,0x89,0x71,0x18}},
        {"spawner constructor copies the reference",0x236d15c,{0x48,0x8d,0x8b,0x88,0x01,0x00,0x00,0xe8}},
        {"set parent and attach",0x234ceb0,{0x48,0x85,0xc9,0x0f,0x84,0xd8,0x00,0x00,0x00,0x53,0x56,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,0x69,0x41,0xc1,0x02,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x48,0x48}},
        {"set visible",0x2361e90,{0x48,0x85,0xc9,0x0f,0x85,0xa7,0xd7,0xff,0xff,0xc3}},
    };
    static codepins::Once checkedPins;checkedPins.require(s,entries,"held item functions");
    constexpr uint64_t WorldGlobal=game::World::Slot,SpawnerRefCount=0x18,SpawnerLoaded=0x168,StreamStop=0x99;
    {   // the spawner constructor's vtable store and the world global the removal reads
        int32_t disp=0;
        if(!s.readOnce(s.base+SpawnerCtorStore + 3,&disp,4)||uint64_t(SpawnerCtorStore + 7 + int64_t(disp))!=SpawnerVtable)throw std::runtime_error("held item functions: the spawner constructor stores another vtable");
        if(!s.readOnce(s.base+bosstrap::leave::RemoveEntity + 9,&disp,4)||uint64_t(bosstrap::leave::RemoveEntity + 13 + int64_t(disp))!=WorldGlobal)throw std::runtime_error("held item functions: the removal reads another world global");
    }
    using CreateFn=void*(*)(void**,const void*,void*,void*,const void*);using SpawnerFn=void(*)(void*,void*);using RealizeFn=void*(*)(void*);
    using EntityFn=void(*)(void*);using StrCtorFn=void(*)(void*,const char*);using StrDtorFn=void(*)(void*);using AttachFn=void(*)(uint64_t,uint64_t,const char*,bool);
    using VisibleFn=void(*)(uint64_t,bool);
    auto create=reinterpret_cast<CreateFn>(s.base+CreateSpawner);auto start=reinterpret_cast<SpawnerFn>(s.base+StartSpawner);auto realize=reinterpret_cast<RealizeFn>(s.base+RealizeSpawner);
    auto cancel=reinterpret_cast<EntityFn>(s.base+CancelSpawner);auto removeEntity=reinterpret_cast<EntityFn>(s.base+bosstrap::leave::RemoveEntity);
    auto strCtor=reinterpret_cast<StrCtorFn>(s.base+StrCtor);auto strDtor=reinterpret_cast<StrDtorFn>(s.base+StrDtor);
    auto attach=reinterpret_cast<AttachFn>(s.base+AttachToParent);auto visible=reinterpret_cast<VisibleFn>(s.base+SetVisible);
    auto* sp=&s;
    struct Made {bool realized=false;uint64_t entity=0,vtable=0,resourceRef=0;};
    auto made=std::make_shared<std::map<uint64_t,Made>>();   // by token (the spawner)
    auto say=[log](const std::string& row){if(log)log(row);};
    auto identity=[sp,made](uint64_t e){
        if(!e)return false;
        for(auto& [t,m]:*made)if(m.entity==e){uint64_t v=0,r=0;return q(*sp,e,v)&&v==m.vtable&&q(*sp,e+ResourceRef,r)&&r==m.resourceRef;}
        return false;};
    Api a;
    a.begin=[sp,porter,made,create,start,strCtor,strDtor,say](const Prop& p,const puppet::Transform& at)->uint64_t{
        uint8_t guid[16];
        if(!parseGuid(p.guid,guid)){say(std::string("HELD no GUID for ")+p.key+"\n");return 0;}
        // The streaming manager is the local porter's own resource reference's.
        uint64_t me=porter?porter():0,box=0,blk[2]{},mgr=0,vt=0;uint8_t stop=0;
        if(!me||!q(*sp,me+ResourceRef,box)||!box||!sp->readOnce(box,blk,sizeof blk))return 0;
        mgr=blk[1]&0xfffffffffffffull;
        if(!mgr||!q(*sp,mgr,vt)||vt!=sp->base+StreamManagerVtable||(sp->readOnce(mgr+StreamStop,&stop,1)&&stop))return 0;
        // A temporary entry {String path, i32 hash -1, GUID, object 0, count 0} and a handle {entry, manager | priority << 52}
        // that reads as registered and not loaded: the spawner's own reference copy registers the path and GUID with the
        // manager and queues the load. Priority 0: any other makes the spawn come back cancelled (partner, live).
        struct Entry {void* str;int32_t hash;uint32_t pad;uint8_t guid[16];uint64_t object;int32_t count;int32_t pad2;};
        static_assert(sizeof(Entry)==0x30,"entry layout");
        Entry entry{};entry.hash=-1;std::memcpy(entry.guid,guid,16);
        strCtor(&entry.str,p.path);
        if(!entry.str)return 0;
        uint64_t handle[2]={reinterpret_cast<uint64_t>(&entry),mgr};uint64_t field=reinterpret_cast<uint64_t>(handle);
        struct Xf {double position[3];float rotation[9];float pad;} xf{};
        for(unsigned i=0;i<3;++i)xf.position[i]=at.position[i];
        for(unsigned i=0;i<9;++i)xf.rotation[i]=at.rotation[i];
        static const uint8_t zeroGuid[16]={};
        void* spawner=nullptr;
        create(&spawner,&xf,&field,nullptr,zeroGuid);
        uint64_t token=reinterpret_cast<uint64_t>(spawner),svt=0;
        if(token&&(!q(*sp,token,svt)||svt!=sp->base+SpawnerVtable)){strDtor(&entry.str);return 0;}   // not the object we made: left alone
        if(token)start(spawner,nullptr);
        strDtor(&entry.str);   // the manager copied the string
        if(token)(*made)[token]=Made{};
        return token;};
    a.poll=[sp,made,realize,say](uint64_t token,uint64_t& entity)->Poll{
        auto it=made->find(token);if(it==made->end())return Poll::Failed;
        Made& m=it->second;
        if(m.realized){entity=m.entity;return Poll::Ready;}
        uint8_t flags[2]{};
        if(!sp->readOnce(token+SpawnerLoaded,flags,2))return Poll::Failed;
        if(flags[1])return Poll::Failed;      // the game cancelled the load
        if(!flags[0])return Poll::Loading;
        uint64_t e=reinterpret_cast<uint64_t>(realize(reinterpret_cast<void*>(token)));
        m.realized=true;
        uint64_t vt=0,res=0;
        if(!e||!q(*sp,e,vt)||!sp->region(vt,8,true)||!q(*sp,e+ResourceRef,res)){say("HELD a prop was loaded and realized no entity\n");return Poll::Failed;}
        m.entity=e;m.vtable=vt;m.resourceRef=res;entity=e;return Poll::Ready;};
    a.attach=[identity,attach](uint64_t e,uint64_t parent,const std::string& helper){
        if(!identity(e)||!parent)return false;
        attach(e,parent,helper.c_str(),false);return true;};
    a.visible=[identity,visible](uint64_t e,bool on){if(identity(e))visible(e,on);};
    a.alive=identity;
    a.forgetWorld=[made]{made->clear();};
    a.end=[sp,made,identity,realize,cancel,removeEntity,say](uint64_t token,uint64_t entity){
        auto it=made->find(token);if(it==made->end())return;
        const Made m=it->second;
        const bool alive=m.realized&&(entity?m.entity==entity:true)&&identity(m.entity);
        made->erase(it);
        uint64_t svt=0;int32_t rc=0;uint8_t flags[2]{};
        if(!q(*sp,token,svt)||svt!=sp->base+SpawnerVtable||!sp->readOnce(token+SpawnerRefCount,&rc,4)||rc<1){say("HELD a spawner no longer looks like ours: left alone\n");return;}
        sp->readOnce(token+SpawnerLoaded,flags,2);
        // RemoveEntity reads the world's vtable unchecked: only with a world and a code slot.
        uint64_t world=0,wvt=0,slot=0;
        using namespace bosstrap::leave;
        const bool canRemove=q(*sp,sp->base+WorldGlobal,world)&&world&&q(*sp,world,wvt)&&
            wvt==sp->base+WorldClass&&q(*sp,wvt+WorldRemove,slot)&&slot==sp->base+WorldRemoveImpl;
        bool release=true;
        const Teardown plan=teardownPlan(m.realized,alive,flags[0]!=0,canRemove,&release);
        switch(plan){
        case Teardown::RemoveEntity:{
            removeEntity(reinterpret_cast<void*>(m.entity));
            uint64_t flags=0;
            if(q(*sp,m.entity+EntityFlags,flags)&&!(flags&InWorld))say("HELD native entity left the world\n");
            else say("HELD native entity removal requested\n");
            break;}
        case Teardown::RealizeAndRemove:{
            void* e=realize(reinterpret_cast<void*>(token));uint64_t vt=0;
            if(e&&q(*sp,reinterpret_cast<uint64_t>(e),vt)&&sp->region(vt,8,true))removeEntity(e);
            break;}
        case Teardown::Cancel:cancel(reinterpret_cast<void*>(token));break;
        default:break;
        }
        if(!release){say("HELD a prop could not be removed: it and its spawner are left\n");return;}
        // Our one reference to the spawner: the last one destroys it.
        auto* count=reinterpret_cast<volatile LONG*>(token+SpawnerRefCount);
        const LONG prev=InterlockedExchangeAdd(count,-1);
        if(prev==1)(*reinterpret_cast<void(**)(void*,int)>(svt))(reinterpret_cast<void*>(token),1);};
    return a;
#endif
}
}
