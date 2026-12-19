#include "join.h"
#include "codepins.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <vector>
namespace mod::join {
namespace {
std::string fixed(double v){std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<v;return o.str();}
double metres(const std::array<double,3>& a,const std::array<double,3>& b){double d=0;for(unsigned i=0;i<3;++i)d+=(a[i]-b[i])*(a[i]-b[i]);return std::sqrt(d);}
bool finite(const Porter& p){for(auto x:p.position)if(!std::isfinite(x))return false;for(auto x:p.rotation)if(!std::isfinite(x))return false;return true;}
}
std::string Mover::start(const Plan& plan,uint64_t now) {
#ifndef MUTANT_MOVE_ONCE
    if(stage_!=Stage::Ready)return {};
#endif
    stage_=Stage::Refused; // whatever happens below, this session's one opportunity is consumed
    auto refuse=[](const std::string& why){return "JOIN native move refused: "+why+"; no move performed\n";};
    const auto& p=plan.position;
    bool known=std::isfinite(p[0])&&std::isfinite(p[1])&&std::isfinite(p[2]);
#ifndef MUTANT_MOVE_BOUNDS
    if(!known||std::abs(p[0])>bounds_.horizontal||std::abs(p[2])>bounds_.horizontal||p[1]<bounds_.low||p[1]>bounds_.high)
        return refuse("target outside the world sanity box");
#else
    (void)known;
#endif
    if(!api_.porter||!api_.gameplay||!api_.riding||!api_.teleport)return refuse("native API incomplete");
#ifndef MUTANT_MOVE_EVENT
    if(!api_.gameplay())return refuse("not in normal gameplay (event, cutscene, private room or loading)");
#endif
    auto riding=api_.riding();
#ifndef MUTANT_MOVE_VEHICLE
    if(!riding)return refuse("vehicle state unknown");
    if(*riding)return refuse("porter is on a vehicle");
#else
    (void)riding;
#endif
    auto before=api_.porter();
    if(!before.readable||!before.player||!before.entity||!finite(before))return refuse("local porter unreadable");
    // The game's own world-map teleport keeps the porter's rotation and replaces the position; so does this.
    puppet::Transform goal;goal.position={p[0],p[2],p[1]};goal.rotation=before.rotation; // adapter -> game axes
    player_=before.player;entity_=before.entity;target_=goal.position;
    api_.teleport(before.player,goal);
    std::string line="JOIN native move called: PlayerGame teleport mode 2 from "+fixed(before.position[0])+","+fixed(before.position[1])+","+fixed(before.position[2])
        +" to "+fixed(goal.position[0])+","+fixed(goal.position[1])+","+fixed(goal.position[2])+" (game axes, distance "+fixed(metres(before.position,goal.position))+" m)\n";
#ifndef MUTANT_MOVE_READBACK
    auto after=api_.porter();
    if(!after.readable||after.player!=player_||after.entity!=entity_||!finite(after)){stage_=Stage::Failed;return line+"JOIN readback failed: porter unreadable or replaced after the move; stopping\n";}
    double off=metres(after.position,target_);
    if(off>ArriveMetres){stage_=Stage::Failed;return line+"JOIN readback failed: porter "+fixed(off)+" m from the target (limit 5 m); stopping\n";}
    arrived_=after.position;
#else
    double off=0;arrived_=target_;
#endif
    stage_=Stage::Settling;settleAt_=now+SettleMs;
    return line+"JOIN moved local porter: readback "+fixed(off)+" m from the target\n";
}
std::string Mover::tick(uint64_t now) {
    if(stage_!=Stage::Settling||now<settleAt_)return {};
    stage_=Stage::Done;
    auto p=api_.porter?api_.porter():Porter{};
#ifndef MUTANT_MOVE_SETTLE
    if(!p.readable||p.player!=player_||p.entity!=entity_||!finite(p)){stage_=Stage::Failed;return "JOIN settle check failed: porter unreadable or replaced (load or death?)\n";}
#endif
    double drop=arrived_[2]-p.position[2];
    if(drop>ArriveMetres){stage_=Stage::Failed;return "JOIN settle check failed: porter dropped "+fixed(drop)+" m after the move (ground not streamed in?)\n";}
    return "JOIN settle check: porter holding, "+fixed(metres(p.position,target_))+" m from the target after "+std::to_string(SettleMs/1000)+" s\n";
}
// Pinned prefixes (40 bytes, each unique in the pinned image's code, proven offline): see game_offsets.md, "Moving the
// porter". Literal pins, so that tools/buildmap.py --check counts them in both builds. The Xbox app's build has the same three
// functions with other registers: its player teleport (0x26d30e0) keeps the player in rdi/rbx and the mode in esi/r8d, takes the
// stack frame at +0x18 and has the dismount message's send inlined (the same arguments: player, transform, mode); its entity
// teleport (0x23af3c0) and ground placement (0x336f4a0) are the same functions with other frames (docs/design/xbox.md).
const codepins::Table& vehiclePlaceCode(){
    static const codepins::Table t={
        {"vehicle place thunk",0x2361c00,{0x48,0x85,0xc9,0x74,0x08,0x45,0x33,0xc9,0xe9,-1,-1,-1,-1}},
        moveCode()[1]};
    return t;
}
std::string vehiclePlaceWhy(const discovery::Sampler& s){
    if(auto why=codepins::check(s,vehiclePlaceCode());!why.empty())return why;
#ifndef MUTANT_MOVE_PLACE_NO_REACH
    // the thunk's jump (at +8) lands in the entity teleport, in this build's own place for it
    return codepins::reaches(s,"vehicle place thunk jump",PlaceThunkJump,1,5,EntityTeleport);
#else
    return {};
#endif
}
const codepins::Table& moveCode(){static const codepins::Table t={
    {"PlayerGame teleport",0x2634f00,{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,0x1d,0xc1,0x92,0x02,0x48,
        0x33,0xc4,0x48,0x89,0x44,0x24,0x38,0x48,0x8b,0x79,0x70,0x41,0x8b,0xd8,0x48,0x8b,0xea,0x48,0x8b,0xf1},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,
        0x33,0xc4,0x48,0x89,0x44,0x24,0x38,0x48,0x8b,0x59,0x70,0x41,0x8b,0xf0,0x48,0x8b,0xea,0x48,0x8b,0xf9}}}},
    {"entity teleport",0x235a010,{0x48,0x8b,0xc4,0x48,0x89,0x58,0x18,0x48,0x89,0x70,0x20,0x55,0x57,0x41,0x56,0x48,0x8d,0xa8,0x48,0xff,
        0xff,0xff,0x48,0x81,0xec,0xa0,0x01,0x00,0x00,0xc5,0xf8,0x29,0x70,0xd8,0xc5,0xf8,0x29,0x78,0xc8,0xc5},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x55,0x57,0x41,0x56,0x48,0x8d,0x6c,0x24,0xb9,0x48,
        0x81,0xec,0xd0,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x45,0x37}}}},
    {"porter ground placement",0x3737930,{0x40,0x53,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0x10,0x02,0x00,0x00,0x48,0x8b,0x05,0xea,0x96,
        0x82,0x01,0x48,0x33,0xc4,0x48,0x89,0x84,0x24,0x00,0x02,0x00,0x00,0xc5,0xf8,0x10,0x15,0x07,0x0a,0x48},
        {{"xbox",{0x4c,0x8b,0xdc,0x49,0x89,0x5b,0x20,0x56,0x57,0x41,0x56,0x48,0x81,0xec,0x40,0x02,0x00,0x00,0xc4,0xc1,0x78,0x29,0x73,0xd8,
        0xc4,0xc1,0x78,0x29,0x7b,0xc8,0xc4,0x41,0x78,0x29,0x43,0xb8,0x48,0x8b,0x05,-1,-1,-1,-1}}}}};return t;}
namespace {
// The same pin at this call's own place (the tests lay the code out at other addresses).
codepins::Pin at(const codepins::Pin& p,uint64_t rva){
    codepins::Pin q=p;q.rva=rva;
#ifdef MUTANT_MOVE_XBOX_BYTES
    q.builds.clear();   // the mutant: every build is held to the pinned build's bytes
#endif
    return q;}
bool slot(const discovery::Sampler& s,uint64_t at,uint64_t& v){return s.readStrict(at,&v,8);}
}
std::string verifyMoveCode(const discovery::Sampler& s,const MoveSites& m) {
    // The three prefixes are read at their pinned addresses (codepins.h): 120 bytes, where a search of the whole code
    // section cost about 135 ms on the game thread at each `ride on` and each native move (live 2026-12-07).
    const auto& code=moveCode();
    const codepins::Table pins={at(code[0],m.playerTeleport),at(code[1],m.entityTeleport),at(code[2],m.placeOnGround)};
#ifndef MUTANT_MOVE_SIGNATURE
    if(auto why=codepins::check(s,pins);!why.empty())return why;
#endif
    // The override calls the entity teleport directly (mode 2 path).
    // (the Xbox app's build calls it from the same place of the mode-2 path, +0xe3 in its function: the map's site hint)
    if(auto why=codepins::direct(s,"PlayerGame teleport call",m.playerTeleport+m.callAt,0xe8,m.entityTeleport);!why.empty())
        return why.find("does not reach")!=std::string::npos?"PlayerGame teleport calls something else":"PlayerGame teleport call site differs";
    uint64_t v=0;
    if(!slot(s,s.base+m.playerVtable,v)||v!=s.base+m.playerType||!slot(s,s.base+m.playerVtable+m.playerSlot,v)||v!=s.base+m.playerTeleport)return "PlayerGame vtable differs";
    if(!slot(s,s.base+m.entityVtable,v)||v!=s.base+m.entityType||!slot(s,s.base+m.entityVtable+m.entitySlot,v)||v!=s.base+m.placeOnGround)return "DSPlayerEntity vtable differs";
    return {};
}
Porter readPorter(const discovery::Sampler& s) {   // nothing is read through an unvalidated sampler
    return readPorter(s,s.signatures.size()==6?localplayer::resolve(s):localplayer::Local{});}
Porter readPorter(const discovery::Sampler& s,const localplayer::Local& local) {
    namespace g=game;
    Porter p;
    try {
        if(s.signatures.size()!=6)return p;
        if(!local.found()||!local.entity)return p;
        const uint64_t entity=local.entity;
        Porter a,b;
        for(Porter* r:{&a,&b})if(!s.readStrict(entity+g::Entity::Position,r->position.data(),24)||!s.readStrict(entity+g::Entity::Rotation,r->rotation.data(),36))return p;
        if(!localplayer::same(s,local)||a.position!=b.position||a.rotation!=b.rotation)return p;
        p=a;p.player=local.record;p.entity=entity;p.readable=finite(p);
        if(!p.readable)p.player=p.entity=0;
    } catch(const std::exception&) {return Porter{};}
    return p;
}
bool movableIdentity(const discovery::Sampler& s,uint64_t player,uint64_t entity,const MoveSites& m) {
    uint64_t v=0,e=0;
    if(!player||player>=0x0000800000000000ull||!entity||entity>=0x0000800000000000ull)return false;
#ifndef MUTANT_MOVE_IDENTITY
    if(!slot(s,player,v)||v!=s.base+m.playerVtable||!slot(s,player+game::Player::Entity,e)||e!=entity||!slot(s,entity,v)||v!=s.base+m.entityVtable)return false;
#endif
    return true;
}
#ifdef _WIN32
std::function<void(uint64_t,const puppet::Transform&)> nativeTeleport(const discovery::Sampler& s) {
    auto why=verifyMoveCode(s);if(!why.empty())throw std::runtime_error("join move: "+why);
    // PlayerGame::vfunc(+0xa8)(player, const WorldTransform*, int mode): MsgDismount to the entity, then the entity
    // teleport with ground placement (mode 2), as the game's world-map debug teleport calls it.
    using TeleportFn=void(*)(uint64_t,const puppet::Transform*,int,int);
    auto teleport=reinterpret_cast<TeleportFn>(s.base+MoveSites{}.playerTeleport);
    return [&s,teleport](uint64_t player,const puppet::Transform& t){
        uint64_t entity=0;
        if(!slot(s,player+game::Player::Entity,entity)||!movableIdentity(s,player,entity))throw std::runtime_error("join move: player identity changed");
        alignas(16) puppet::Transform copy=t;teleport(player,&copy,2,0);
    };
}
std::function<void(uint64_t,const puppet::Transform&)> nativeTeleportExact(const discovery::Sampler& s) {
    auto why=verifyMoveCode(s);if(!why.empty())throw std::runtime_error("join move: "+why);
    // Mode 0: the same call without ground placement, so the porter is put exactly where asked (indoors too). Tests only.
    using TeleportFn=void(*)(uint64_t,const puppet::Transform*,int,int);
    auto teleport=reinterpret_cast<TeleportFn>(s.base+MoveSites{}.playerTeleport);
    return [&s,teleport](uint64_t player,const puppet::Transform& t){
        uint64_t entity=0;
        if(!slot(s,player+game::Player::Entity,entity)||!movableIdentity(s,player,entity))throw std::runtime_error("join move: player identity changed");
        alignas(16) puppet::Transform copy=t;teleport(player,&copy,0,0);
    };
}
#endif
namespace {
using UUID=std::array<unsigned char,16>;
uint32_t hash(const UUID& id) { // x86 CRC32 instruction, seed zero, no final XOR
    uint32_t crc=0;for(auto b:id){crc^=b;for(unsigned i=0;i<8;++i)crc=(crc>>1)^((crc&1)?0x82f63b78u:0);}return crc;
}
template<class T> T load(const unsigned char* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
struct ReadFailure {};
class Observation {
    const discovery::Sampler& s_;
    struct Span {uint64_t at;std::vector<unsigned char> data;};
    std::vector<Span> reads_;
public:
    explicit Observation(const discovery::Sampler& s):s_(s) {}
    std::vector<unsigned char> bytes(uint64_t at,size_t n) {
        std::vector<unsigned char> data(n);
        if(!s_.readStrict(at,data.data(),n))throw ReadFailure{};
        reads_.push_back({at,data});return data;
    }
    template<class T> T get(uint64_t at) {auto b=bytes(at,sizeof(T));return load<T>(b.data());}
    uint64_t pointer(uint64_t at) {
        auto p=get<uint64_t>(at);if(!p||p>=0x0000800000000000ull)throw ReadFailure{};return p;
    }
    bool coherent() const {
#ifndef MUTANT_PROGRESS_COHERENT
        for(const auto& r:reads_){std::vector<unsigned char> b(r.data.size());if(!s_.readStrict(r.at,b.data(),b.size())||b!=r.data)return false;}
#endif
        return true;
    }
    // The native tables are open-addressed. A bounded complete copy avoids reproducing their mutation/probe logic.
    std::optional<std::vector<unsigned char>> row(uint64_t header,size_t stride,const UUID& key) {
        auto h=bytes(header,16);auto table=load<uint64_t>(h.data());auto capacity=load<uint32_t>(h.data()+12);
#ifndef MUTANT_PROGRESS_BOUNDS
        if(!table||table>=0x0000800000000000ull||!capacity||capacity>4096||(capacity&(capacity-1)))throw ReadFailure{};
#else
        if(!capacity||capacity>8192)throw ReadFailure{};
#endif
        auto rows=bytes(table,capacity*stride);std::optional<std::vector<unsigned char>> match;
        const size_t keyAt=stride==32?8:4;
        for(unsigned i=0;i<capacity;++i){auto p=rows.data()+i*stride;
#ifndef MUTANT_PROGRESS_KEY
            if(load<uint32_t>(p)!=(hash(key)|0x80000000u)||std::memcmp(p+keyAt,key.data(),16))continue;
#else
            if(!load<uint32_t>(p))continue;
#endif
#ifndef MUTANT_PROGRESS_UNIQUE
            if(match)throw ReadFailure{};
#endif
            match=std::vector<unsigned char>(p,p+stride);
        }
        return match;
    }
};
}
// The two code prefixes the progress slots belong to: the goals resource's ClearEpisode (reads the mission system +0x28 ->
// owner +0x1f0 -> fact +0x68 / +0xa0; the Xbox build's 0x391b8a0 reads the same fields, with a bigger frame) and the fact
// database's integer lookup (the same bytes in both builds: the tables at +0x20 (32-byte rows) and +0x50 (24-byte rows)).
const codepins::Table& progressCode(){static const codepins::Table t={
    {"mission code",0x335f0f0,{0x40,0x53,0x48,0x83,0xec,0x20},{{"xbox",{0x40,0x53,0x48,0x83,0xec,0x30}}}},
    {"integer code",0x1afc710,{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57}}};return t;}
ProgressObservation ProgressReader::read() const {
    ProgressObservation result;auto& s=memory_;const auto& p=sites_;
    try {
#ifndef MUTANT_PROGRESS_IDENTITY
        // Hash/section validation was performed by Sampler::scan; reject unvalidated/foreign images.
        if(s.signatures.size()!=6||!s.region(s.base+p.missionSlot,8,true)||!s.region(s.base+p.factsSlot,8,true)||!s.region(s.base+p.scope,16,true))throw ReadFailure{};
        if(!codepins::differs(s,at(progressCode()[0],p.missionCode)).empty()||!codepins::differs(s,at(progressCode()[1],p.integerCode)).empty())throw ReadFailure{};
#endif
        Observation o(s);
        auto mission=o.pointer(s.base+p.missionSlot),owner=o.pointer(mission+0x28),goals=o.pointer(owner+0x1f0);
        auto db=o.pointer(s.base+p.factsSlot);UUID scope{};auto raw=o.bytes(s.base+p.scope,16);std::copy(raw.begin(),raw.end(),scope.begin());
        auto world=o.row(db+0x20,32,scope);if(!world)throw ReadFailure{};
        auto values=load<uint64_t>(world->data()+24);if(!values||values>=0x0000800000000000ull)throw ReadFailure{};
        auto fact=o.pointer(goals+0x68);UUID key{};raw=o.bytes(fact+8,16);std::copy(raw.begin(),raw.end(),key.begin());
        auto current=o.row(values+0x50,24,key);if(!current)throw ReadFailure{};
        result.episodeHash=load<uint32_t>(current->data()+20);
#ifndef MUTANT_PROGRESS_ZERO
        if(!result.episodeHash)throw ReadFailure{}; // ClearEpisode writes zero; never infer an active episode from it.
#endif
        // SetEpisode (335f3a0) writes CRC32(UUID) for one of this resource's Episodes entries.
        auto count=o.get<int32_t>(goals+0x40);if(count<1||count>64)throw ReadFailure{};
        auto episodes=o.pointer(goals+0x48);raw=o.bytes(episodes,size_t(count)*8);bool matched=false;
        for(int32_t i=0;i<count;++i){auto resource=load<uint64_t>(raw.data()+8*i);if(!resource||resource>=0x0000800000000000ull)throw ReadFailure{};
            UUID uuid{};auto b=o.bytes(resource+8,16);std::copy(b.begin(),b.end(),uuid.begin());
            if(hash(uuid)!=result.episodeHash)continue;
            if(matched)throw ReadFailure{};
            matched=true;result.value.episode=uint32_t(i);
        }
        if(!matched)throw ReadFailure{};
        if(!o.coherent())throw ReadFailure{};
        result.reason="episode resource index (UI numbering unverified); main-order unknown";
        return result;
    } catch(const ReadFailure&) {return {};}
}
}
