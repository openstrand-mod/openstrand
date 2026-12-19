#include "spawners.h"
#include "codepins.h"
#include "image.h"
#include "codepatch.h"
#include "census.h"
#include "bodypool.h"
#include "multiboss.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#include "enemy_poses.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include "spawners_internal.h"
namespace mod::spawners {
using namespace detail;
static_assert(bodypool::ActorManagerSlot==game::GameActorManager::Slot&&bodypool::ActorById==game::GameActorManager::ActorById&&bodypool::ActorBody==game::GameActor::EntityWeak&&bodypool::ActorLive==game::GameActor::Live&&bodypool::ActorUnit==game::GameActor::Unit,"bodypool reads the actors as the spawners do");
namespace detail {
double distance(const Vec3& a,const Vec3& b){double d=0;for(int i=0;i<3;++i)d+=(a[size_t(i)]-b[size_t(i)])*(a[size_t(i)]-b[size_t(i)]);return std::sqrt(d);}
std::string text(const Vec3& v){std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);o<<v[0]<<","<<v[1]<<","<<v[2];return o.str();}
std::string hex(uint64_t v){std::ostringstream o;o<<"0x"<<std::hex<<v;return o.str();}
bool finite(const Vec3& v){for(auto x:v)if(!std::isfinite(x)||std::fabs(x)>MaxCoordinate)return false;return true;}
bool typeOk(unsigned t){
#ifdef MUTANT_SPAWNERS_TYPE
    return t<=8;
#else
    return t<=4||t==AnyType;
#endif
}
// A whole number in range, or nothing.
std::optional<uint32_t> whole(const std::string& w,uint32_t most){
    if(w.empty()||w.size()>10||w.find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;
    auto v=std::stoull(w);if(v>most)return std::nullopt;return uint32_t(v);
}
std::optional<double> number(const std::string& w){
    if(w.empty()||w.size()>24||w.find_first_not_of("0123456789.-+eE")!=std::string::npos)return std::nullopt;
    try{size_t used=0;double v=std::stod(w,&used);if(used!=w.size()||!std::isfinite(v)||std::fabs(v)>MaxCoordinate)return std::nullopt;return v;}catch(...){return std::nullopt;}
}
}
const char* pathName(PathMode m){return m==PathMode::Keep?"keep":m==PathMode::Toward?"toward":m==PathMode::Hold?"hold":m==PathMode::Route?"route":m==PathMode::Follow?"follow":"move";}
const char* typeName(int type){
    switch(type){case 0:return "octopus";case 1:return "quad";case 2:return "whale";case 3:return "titan";case 4:return "ghost";case AnyType:return "any";default:return "unknown";}
}
std::string uuidText(const std::array<uint8_t,16>& u){std::ostringstream o;o<<std::hex<<std::setfill('0');for(size_t i=0;i<6;++i)o<<std::setw(2)<<int(u[i]);return o.str();}

std::optional<Command> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string x;in>>x;)w.push_back(x);
    if(w.size()<2||w.back()!=stamp)return std::nullopt;
    w.pop_back();const std::string verb=w[0];w.erase(w.begin());
    Command c;
    auto position=[&](size_t from)->bool{
        for(size_t i=0;i<3;++i){auto v=number(w[from+i]);if(!v)return false;c.at[i]=*v;}
        c.hasAt=finite(c.at);return c.hasAt;};
    if(verb==HiggsAt){
        if((w.size()!=3&&w.size()!=4)||!position(0))return std::nullopt;
        c.verb=Verb::HiggsAt;
        if(w.size()==4){auto phase=whole(w[3],2);if(!phase)return std::nullopt;c.mode=*phase;}
        return c;}
    // weapon=0xNN as the last word (warriorat, warriorkeep): one EDSWeaponId for every slot of a new warrior's list.
    auto weapon=[&]()->bool{
        if(w.empty()||w.back().compare(0,7,"weapon="))return true;
        const auto a=w.back().substr(7);
        if(a.size()<3||a.size()>4||a.compare(0,2,"0x")||a.find_first_not_of("0123456789abcdefABCDEF",2)!=std::string::npos)return false;
        c.weapon=int(std::stoul(a.substr(2),nullptr,16));w.pop_back();return true;};
    // entity as the only word (higgsrestore): the held weapon entity resources are set back as well.
    if(verb==HiggsRestore&&w.size()==1&&w[0]=="entity"){c.mode=1;w.clear();}
    for(auto entry:{std::pair<const char*,Verb>{HiggsInv,Verb::HiggsInv},{HiggsKeep,Verb::HiggsKeep},
        {HiggsKept,Verb::HiggsKept},{HiggsRestore,Verb::HiggsRestore},{HiggsDrop,Verb::HiggsDrop},{HiggsRelease,Verb::HiggsRelease}})
        if(verb==entry.first){if(!w.empty())return std::nullopt;c.verb=entry.second;return c;}
    if(verb==HumanInv||verb==WarriorRelease){
        if(!w.empty())return std::nullopt;
        c.verb=verb==HumanInv?Verb::HumanInv:Verb::WarriorRelease;return c;}
    if(verb==WarriorKept||verb==WarriorDrop||verb==WarriorRestore||verb==WarriorBody){
        if(!w.empty())return std::nullopt;
        c.verb=verb==WarriorKept?Verb::WarriorKept:verb==WarriorDrop?Verb::WarriorDrop:verb==WarriorRestore?Verb::WarriorRestore:Verb::WarriorBody;return c;}
    if(verb==WarriorKeep){
        c.verb=Verb::WarriorKeep;if(!weapon()||w.size()>1)return std::nullopt;
        if(w.size()==1){const auto& a=w[0];
            if(a.size()<3||a.size()>18||a.compare(0,2,"0x")||a.find_first_not_of("0123456789abcdefABCDEF",2)!=std::string::npos)return std::nullopt;
            c.address=std::stoull(a.substr(2),nullptr,16);if(!c.address)return std::nullopt;}
        return c;}
    if(verb==WarriorAt){
        c.verb=Verb::WarriorAt;if(!weapon()||(w.size()!=4&&w.size()!=5))return std::nullopt;
        auto n=whole(w[0],MaxWarriors);if(!n||!*n||!position(1))return std::nullopt;c.count=*n;
        if(w.size()==5){const auto& a=w[4];
            if(a.size()<3||a.size()>18||a.compare(0,2,"0x")||a.find_first_not_of("0123456789abcdefABCDEF",2)!=std::string::npos)return std::nullopt;
            c.address=std::stoull(a.substr(2),nullptr,16);if(!c.address)return std::nullopt;}
        return c;}
    // K (1..MaxTrapKey) as a keyed fight's last word (catcherat, catcherfar, catcherfar_drop).
    auto fightKey=[&](size_t at)->bool{auto k=whole(w[at],MaxTrapKey);if(!k||!*k)return false;c.trap=*k;c.keyed=true;return true;};
    if(verb==CatcherAt||verb==CatcherAtMove){
        c.verb=verb==CatcherAt?Verb::CatcherAt:Verb::CatcherAtMove;
        if(w.size()!=3&&w.size()!=4&&!(w.size()==5&&verb==CatcherAt))return std::nullopt;
        if(!position(0))return std::nullopt;
        if(w.size()>=4){auto t=whole(w[3],255);if(!t||!typeOk(*t))return std::nullopt;c.type=uint8_t(*t);}
        if(w.size()==5&&!fightKey(4))return std::nullopt;
        return c;}
    if(verb==CatcherAtEnd){
        c.verb=Verb::CatcherAtEnd;if(w.size()!=1&&w.size()!=2)return std::nullopt;
        auto m=whole(w[0],255);
#ifdef MUTANT_SPAWNERS_END_MODE
        if(!m||*m>4)return std::nullopt;
#else
        if(!m||(*m!=0&&*m!=1&&*m!=4&&*m!=EndOne&&*m!=EndRelease&&*m!=NoSphere+1&&*m!=NoSphere+4&&*m!=NoSphere+EndOne&&*m!=NoSphere+EndRelease))return std::nullopt;
#endif
        c.mode=*m;const uint32_t k=*m%NoSphere;
        // ID: one fight's catcher actor id (hex 0x.. or decimal), never 0 (the newest) or -1 (all); 2 / 102 need one.
        if(w.size()==2){
            if(k!=EndOne&&k!=EndRelease)return std::nullopt;
            const std::string& a=w[1];uint64_t v=0;
            if(a.size()>2&&!a.compare(0,2,"0x")){if(a.size()>8||a.find_first_not_of("0123456789abcdefABCDEF",2)!=std::string::npos)return std::nullopt;v=std::stoull(a.substr(2),nullptr,16);}
            else{auto d=whole(a,game::GameActor::NoActor);if(!d)return std::nullopt;v=*d;}
            if(!v||v>=game::GameActor::NoActor)return std::nullopt;
            c.id=uint32_t(v);}
        else if(k==EndOne)return std::nullopt;
        return c;}
    if(verb==CatcherFar){
        c.verb=Verb::CatcherFar;
        // path=keep|move|toward|hold anywhere after the verb, once.
        bool pathGiven=false;
        for(size_t i=0;i<w.size();){
            if(w[i].compare(0,5,"path=")){++i;continue;}
            const std::string m=w[i].substr(5);
#ifndef MUTANT_SPAWNERS_PATH_WORD
            if(pathGiven)return std::nullopt;
            if(m=="keep")c.path=PathMode::Keep;else if(m=="move")c.path=PathMode::Move;else if(m=="toward")c.path=PathMode::Toward;else if(m=="hold")c.path=PathMode::Hold;
            else if(m=="follow")c.path=PathMode::Follow;
            else if(m.rfind("route:",0)==0){   // path=route:X,Y,Z/X,Y,Z... (the registry's route.points form), 2..RouteNodesMax points
                std::stringstream pts(m.substr(6));std::string one;c.path=PathMode::Route;
                while(std::getline(pts,one,'/')){std::stringstream xyz(one);std::string v;Vec3 q{};int k=0;
                    while(std::getline(xyz,v,',')){if(k>2)return std::nullopt;char* end=nullptr;q[size_t(k)]=std::strtod(v.c_str(),&end);if(v.empty()||*end||!std::isfinite(q[size_t(k)]))return std::nullopt;++k;}
                    if(k!=3)return std::nullopt;c.route.push_back(q);}
                if(c.route.size()<2||c.route.size()>RouteNodesMax)return std::nullopt;}
            else return std::nullopt;
#else
            c.path=m=="keep"?PathMode::Keep:m=="move"?PathMode::Move:m=="hold"?PathMode::Hold:PathMode::Toward;
#endif
            pathGiven=true;w.erase(w.begin()+long(i));}
        if(w.size()<3||w.size()>6)return std::nullopt;
        if(!position(0))return std::nullopt;
        if(w.size()>=4){auto t=whole(w[3],255);if(!t||!typeOk(*t))return std::nullopt;c.type=uint8_t(*t);}
        if(w.size()>=5){auto m=whole(w[4],2);if(!m)return std::nullopt;c.mode=*m;}
        if(w.size()==6&&!fightKey(5))return std::nullopt;
        return c;}
    if(verb==CatcherKeep){
        c.verb=Verb::CatcherKeep;if(w.size()>1)return std::nullopt;
        if(w.size()==1){auto t=whole(w[0],255);if(!t||!typeOk(*t))return std::nullopt;c.type=uint8_t(*t);}
        return c;}
    if(verb==MissionStart){
        c.verb=Verb::MissionStart;if(w.size()!=1)return std::nullopt;
        auto id=whole(w[0],0xffffff);if(!id)return std::nullopt;c.address=*id;return c;}
    if(verb==MissionCheck){
        c.verb=Verb::MissionCheck;if(w.empty()||w.size()>2)return std::nullopt;
        auto id=whole(w[0],0xffffff);if(!id)return std::nullopt;c.address=*id;
        if(w.size()==2){auto f=whole(w[1],1);if(!f)return std::nullopt;c.mode=*f;}
        return c;}
    if(verb==SceneFact){
        c.verb=Verb::SceneFact;if(w.size()!=2)return std::nullopt;
        const std::string& a=w[0];
        if(a.size()<3||a.size()>18||a.compare(0,2,"0x")||a.find_first_not_of("0123456789abcdefABCDEF",2)!=std::string::npos)return std::nullopt;
        c.address=std::stoull(a.substr(2),nullptr,16);if(!c.address)return std::nullopt;
        auto m=whole(w[1],2);if(!m)return std::nullopt;c.mode=*m;return c;}
    if(verb==ArenaKeep&&w.size()==1){auto m=whole(w[0],1);if(!m)return std::nullopt;c.verb=Verb::ArenaKeep;c.mode=*m;return c;}
    if(verb==CatcherKeepNear||verb==ArenaKeep||verb==ArenaDrop||verb==ArenaRestore){
        if(!w.empty())return std::nullopt;
        c.verb=verb==CatcherKeepNear?Verb::CatcherKeepNear:verb==ArenaKeep?Verb::ArenaKeep:verb==ArenaDrop?Verb::ArenaDrop:Verb::ArenaRestore;return c;}
    if(verb==CatcherKept){c.verb=Verb::CatcherKept;return w.empty()?std::optional<Command>(c):std::nullopt;}
    if(verb==GhostKeep){c.verb=Verb::GhostKeep;return w.empty()?std::optional<Command>(c):std::nullopt;}
    if(verb==CatcherFarDrop){
        c.verb=Verb::CatcherFarDrop;if(w.size()>2)return std::nullopt;
        if(w.size()>=1){auto m=whole(w[0],1);if(!m)return std::nullopt;c.mode=*m;}
        if(w.size()==2&&!fightKey(1))return std::nullopt;
        return c;}
    auto trapKey=[&](size_t at)->bool{
        auto k=whole(w[at],MaxTrapKey);if(!k)return false;
#ifndef MUTANT_SPAWNERS_TRAP_KEY
        c.trap=*k;
#endif
        return true;};
    if(verb==MuleReinforce){
        c.verb=Verb::MuleReinforce;if(w.size()!=1&&w.size()!=4&&w.size()!=5)return std::nullopt;
        auto n=whole(w[0],MaxMules);if(!n||!*n)return std::nullopt;c.count=*n;
        if(w.size()>=4&&!position(1))return std::nullopt;
        if(w.size()==5&&!trapKey(4))return std::nullopt;
        return c;}
    if(verb==MuleRelease){
        c.verb=Verb::MuleRelease;if(w.size()>2)return std::nullopt;
        if(w.size()>=1){auto m=whole(w[0],1);if(!m)return std::nullopt;c.mode=*m;}
        if(w.size()==2&&!trapKey(1))return std::nullopt;
        return c;}
    return std::nullopt;
}

std::string gate(const Gate& g){
    if(!g.puppetProbe)return "needs puppet_probe (the lab's command files)";
    if(!g.gameThread)return "not on the game thread";
    if(!g.inWorld)return "not in the world";
#ifndef MUTANT_SPAWNERS_GATE
    if(g.inEvent)return "a game event runs";
    if(g.riding)return "riding a vehicle";
#endif
    return {};
}
bool cleanup(const Command& c){return c.verb==Verb::CatcherAtEnd||c.verb==Verb::MuleRelease||c.verb==Verb::WarriorRelease;}
bool labOnly(Verb v){
    switch(v){
    case Verb::HumanInv:case Verb::HiggsInv:case Verb::SceneFact:case Verb::MissionCheck:case Verb::MissionStart:
    case Verb::WarriorKeep:case Verb::WarriorKept:case Verb::WarriorDrop:case Verb::WarriorRestore:case Verb::WarriorBody:
    case Verb::HiggsKeep:case Verb::HiggsKept:case Verb::HiggsRestore:
#ifndef MUTANT_SPAWNERS_LAB_ONLY
    case Verb::HiggsDrop:
#endif
        return true;
    default:return false;}}
std::string gate(const Gate& g,const Command& c){
    if(higgsCommand(c.verb)){
        if(!g.puppetProbe)return "needs puppet_probe (the lab command files)";
        if(!g.gameThread)return "not on the game thread";
        if(!g.loaded)return "Higgs experiment needs a loaded world";
        if(c.verb==Verb::HiggsInv||c.verb==Verb::HiggsKept||c.verb==Verb::HiggsRelease||c.verb==Verb::HiggsDrop)return {};
        return gate(g);}
    const bool keeping=c.verb==Verb::WarriorKeep||c.verb==Verb::WarriorKept||c.verb==Verb::WarriorDrop||c.verb==Verb::WarriorRestore||c.verb==Verb::WarriorBody;
    if(c.verb==Verb::WarriorAt||c.verb==Verb::HumanInv||c.verb==Verb::WarriorRelease||keeping){
#ifdef MUTANT_WARRIOR_LAB
        if(!g.puppetProbe){auto r=g;r.puppetProbe=true;return gate(r,c);}
#endif
#ifdef MUTANT_WARRIOR_THREAD
        if(!g.gameThread){auto r=g;r.gameThread=true;return gate(r,c);}
#endif
#ifndef MUTANT_WARRIOR_LOADED
        if(!g.loaded)return "human experiment needs a loaded world";
#endif
        if(c.verb==Verb::HumanInv||c.verb==Verb::WarriorKept){auto r=g;r.inWorld=true;r.inEvent=false;r.riding=false;return gate(r);}
#ifndef MUTANT_WARRIOR_KEEP_GATE
        // warriordrop is a cleanup: any loaded world (also an event). The others change the game: the full gate below.
        if(c.verb==Verb::WarriorDrop){auto r=g;r.inWorld=true;r.inEvent=false;r.riding=false;return gate(r);}
#else
        if(keeping){auto r=g;r.inWorld=true;r.inEvent=false;r.riding=false;return gate(r);}
#endif
    }
#ifndef MUTANT_SPAWNERS_CLEANUP_GATE
    if(cleanup(c)){
        if(!g.puppetProbe)return "needs puppet_probe (the lab's command files)";
        if(!g.gameThread)return "not on the game thread";
        if(!g.loaded)return "not in a loaded world (a load, a Game Over or a cutscene)";
        return {};}
#else
    (void)c;
#endif
    return gate(g);
}

// ---- Reads ----
std::vector<Unit> readUnits(const discovery::Sampler& s,mod::ImageBase base){
    std::vector<Unit> out;const auto list=census::Census::take(s,base);   // the actor census's one walk and bound (census.h)
    for(size_t i=0;i<list.units().size();++i){const auto& e=list.units()[i];
        Unit u;u.address=e.address;if(!u.address)continue;
        u.index=uint32_t(i);u.vtable=e.vtableKnown?e.vtable:0;if(u.vtable)u.vtable-=base;u.first=get<uint32_t>(s,u.address+game::GameActorUnit::FirstId);u.pool=std::min(get<uint32_t>(s,u.address+game::GameActorUnit::ActorCount),MaxPool);
        const uint64_t actors=get<uint64_t>(s,u.address+game::GameActorUnit::Actors);
        for(uint32_t j=0;j<u.pool&&actors;++j){uint64_t a=get<uint64_t>(s,actors+8*uint64_t(j));if(a&&get<uint8_t>(s,a+game::GameActor::Live))++u.live;}
        u.resource=get<uint64_t>(s,u.address+game::GameActorUnit::Resource);
        if(u.resource){s.read(u.resource+game::BtUnitResource::Original,u.uuid.data(),16);u.isDefault=get<uint8_t>(s,u.resource+ResourceDefault)!=0;u.reinforceMax=get<int32_t>(s,u.resource+ResourceReinforceMax,-1);}
        u.reinforced=get<int32_t>(s,u.address+UnitReinforced);
        out.push_back(u);
    }
    return out;
}
std::vector<Territory> readTerritories(const discovery::Sampler& s,mod::ImageBase base,const std::vector<Unit>& units){
    std::vector<Territory> out;const uint64_t C=get<uint64_t>(s,base+game::DSCatcherManager::Slot);if(!C)return out;
    const int32_t n=get<int32_t>(s,C+game::DSCatcherManager::TerritoryCount);const uint64_t array=get<uint64_t>(s,C+game::DSCatcherManager::Territories);
    if(n<=0||!array)return out;
    for(int32_t i=0;i<n&&i<int32_t(MaxTerritories);++i){
        Territory t;t.address=get<uint64_t>(s,array+8*uint64_t(i));if(!t.address)continue;
        s.read(t.address+game::DSCatcherTerritoryLocator::UUID,t.uuid.data(),16);s.read(t.address+game::DSCatcherTerritoryLocator::Centre,t.centre.data(),24);t.radius=get<float>(s,t.address+game::DSCatcherTerritoryLocator::Radius);
        t.resource=get<uint64_t>(s,t.address+game::DSCatcherTerritoryLocator::Resource);
        { uint64_t param=get<uint64_t>(s,t.address+game::DSCatcherTerritoryLocator::Param);if(!param&&t.resource)param=get<uint64_t>(s,t.resource+game::BtUnitResource::Param);
          t.parameter=param;t.pointRange=param?get<float>(s,param+ParamRange):t.radius; }
        if(t.resource){
            t.type=get<uint8_t>(s,t.resource+game::BtUnitResource::CatcherType,0xff);
            std::array<uint8_t,16> want{};s.read(t.resource+game::BtUnitResource::Original,want.data(),16);
            // 0x22fac00 matches a unit by its resource's OriginalUUID, not by address.
            for(auto& u:units)if(u.resource&&u.uuid==want){
#ifndef MUTANT_SPAWNERS_UNLOADED
                t.unitLoaded=true;
#endif
                t.unitFree=u.pool>u.live?u.pool-u.live:0;break;}
#ifdef MUTANT_SPAWNERS_UNLOADED
            t.unitLoaded=true;t.unitFree=std::max<uint32_t>(t.unitFree,1);
#endif
        }
        out.push_back(t);
    }
    return out;
}
Fight readFight(const discovery::Sampler& s,mod::ImageBase base){
    Fight f;f.manager=get<uint64_t>(s,base+game::DSCatcherManager::Slot);if(!f.manager)return f;
    const int32_t n=get<int32_t>(s,f.manager+game::DSCatcherManager::RecordCount);const uint64_t records=get<uint64_t>(s,f.manager+game::DSCatcherManager::Records);
    for(int32_t i=0;i<n&&i<16&&records;++i){++f.records;
        if(get<uint8_t>(s,records+game::CatcherRecord::Stride*uint64_t(i)+game::CatcherRecord::Ended,1)==0){++f.active;f.ids.push_back(get<uint32_t>(s,records+game::CatcherRecord::Stride*uint64_t(i)+game::CatcherRecord::Id,game::GameActor::NoActor)&game::GameActor::NoActor);}}
    const int32_t k=get<int32_t>(s,f.manager+game::DSCatcherManager::ClearedCount);const uint64_t spheres=get<uint64_t>(s,f.manager+game::DSCatcherManager::Cleared);
    for(int32_t i=0;i<k&&i<64&&spheres;++i){std::array<float,4> v{};if(s.read(spheres+16*uint64_t(i),v.data(),16))f.cleared.push_back(v);}
    f.picked=get<uint64_t>(s,f.manager+game::DSCatcherManager::Picked);
    return f;
}
// The id's upper part is the unit class's index, not the unit's list position: found as the game's ActorById finds it.
uint64_t actorOf(const discovery::Sampler& s,mod::ImageBase base,uint32_t id){return census::Census::take(s,base).actorById(id);}
uint64_t territoryParameter(const discovery::Sampler& s,uint64_t territory,uint64_t resource){
    uint64_t p=0;
    if(!territory||!s.read(territory+game::DSCatcherTerritoryLocator::Param,&p,8))return 0;
    if(!p&&(!resource||!s.read(resource+game::BtUnitResource::Param,&p,8)))return 0;
    return p;
}
std::string parameterGap(const discovery::Sampler& s,uint64_t territory,uint64_t resource,int type){
    if(type!=2&&type!=3)return {};
    uint64_t own=0,units=0;
    if(!territory||!s.read(territory+game::DSCatcherTerritoryLocator::Param,&own,8))return "its parameter reference (T+0x88) is not readable";
    if(!own&&(!resource||!s.read(resource+game::BtUnitResource::Param,&units,8)))return "its unit resource's parameter reference (R+0x60) is not readable";
    const uint64_t p=own?own:units;
    if(!p)return std::string("the ")+typeName(type)+" territory names no parameter resource (T+0x88 and R+0x60 are null): the game would make its actor with "
                 "a null actor+0xf0 (0x2a0db30), which its own components read unchecked (live re3: crash at 0x29be135)";
    if(type==2){uint64_t strand=0;
        if(!s.read(p+ParamStrandObject,&strand,8)||!strand)return "the whale's parameter resource "+hex(p)+" has no strand-object parameter (P+0x28), which its "
                                                                  "strand-object controller reads unchecked (0x2ac6a17; live sf4)";}
    return {};
}

// ---- Catcher fights ----
namespace detail {
bool ofType(const Territory& t,uint8_t type,bool movableOnly){
    if(type==AnyType)return movableOnly?(t.type==0||t.type==1):t.type>=0;
    return t.type==int(type);
}
}
const Territory* containing(const std::vector<Territory>& all,const Vec3& at,uint8_t type){
    const Territory* best=nullptr;double bestD=1e300;
    for(auto& t:all){
        const double d=distance(t.centre,at);
        if(d>double(t.radius)||!ofType(t,type,false)||!t.unitLoaded||!t.unitFree)continue;
        if(d<bestD){bestD=d;best=&t;}}
    return best;
}
namespace detail {
// A keyed request's census rules (multiboss::refusal) for one more fight of the type: empty when allowed. `held`: the
// territories listed now and those the mod keeps (their data stays loaded while the first fight runs on one).
std::string room(const discovery::Sampler& s,const Command& c,uint8_t type,std::vector<uint64_t> held,const Log& log){
    const auto census=multiboss::read(s);
    multiboss::Ask ask;ask.type=type;
    const std::string no=multiboss::refusal(census,ask,held,c.fights);
    log("SPAWN keyed fight "+std::to_string(c.trap)+": "+std::to_string(census.active())+" fight(s) active of at most "+std::to_string(int(c.fights))
        +", C+0xc0 "+hex(census.firstParameter)+(census.firstOwner<0?" (no active owner)":" (fight #"+std::to_string(census.firstOwner)+")")+", "
        +std::to_string(census.freeSlots)+" free effect slot(s): "+(no.empty()?std::string("one more allowed"):"refused: "+no)+"\n");
    return no;
}
bool has(const std::vector<uint32_t>& ids,uint32_t id){return std::find(ids.begin(),ids.end(),id&game::GameActor::NoActor)!=ids.end();}
}
const Territory* movable(const std::vector<Territory>& all,const Vec3& at,uint8_t type){
    const Territory* best=nullptr;double bestD=1e300;
    for(auto& t:all){
        if(!ofType(t,type,true)||!t.unitLoaded||!t.unitFree)continue;
        const double d=distance(t.centre,at);if(d<bestD){bestD=d;best=&t;}}
    return best;
}
CatcherResult catcherAt(const discovery::Sampler& s,mod::ImageBase base,const Command& c,const CatcherApi& api,const Log& log){
    CatcherResult r;const bool move=c.verb==Verb::CatcherAtMove;const char* verb=move?CatcherAtMove:CatcherAt;
    auto refuse=[&](const std::string& why){r.refused=why;log(std::string("SPAWN ")+verb+" refused: "+why+"\n");return r;};
    if(c.verb!=Verb::CatcherAt&&!move)return refuse("not a catcher request");
    if(!c.hasAt||!finite(c.at))return refuse("no point");
    if(!typeOk(c.type))return refuse("catcher type "+std::to_string(c.type));
    const uint64_t C=get<uint64_t>(s,base+game::DSCatcherManager::Slot);
    if(!C)return refuse("no catcher manager (not in the world)");
    log(std::string("SPAWN ")+verb+" at "+text(c.at)+" type "+typeName(c.type)+": guards\n");
#ifdef MUTANT_SPAWNERS_ORDER
    { const uint32_t early=api.request(c.at,c.type);(void)early; }
#endif
    std::vector<uint32_t> before;   // keyed: the fights active before the request
    if(c.keyed){
        std::vector<uint64_t> held;for(auto& t:readTerritories(s,base,readUnits(s,base)))held.push_back(t.address);
#ifndef MUTANT_SPAWNERS_KEYED_ROOM
        if(auto no=room(s,c,c.type,held,log);!no.empty())return refuse("no fight beside the others: "+no);
#endif
        before=readFight(s,base).ids;}
#ifndef MUTANT_SPAWNERS_RUNNING
    else if(api.running())return refuse("a catcher fight already runs (0x2a15050)");
#endif
#ifndef MUTANT_SPAWNERS_CLEARED
    if(api.cleared(c.at))return refuse("the point is inside a cleared sphere (0x2a158e0)");
#endif
    const auto units=readUnits(s,base);const auto all=readTerritories(s,base,units);
    unsigned loaded=0;for(auto& t:all)if(t.unitLoaded)++loaded;
    log("SPAWN "+std::to_string(all.size())+" territories, "+std::to_string(loaded)+" with their catcher unit loaded\n");
    for(auto& t:all)log("SPAWN territory "+uuidText(t.uuid)+" "+typeName(t.type)+" centre "+text(t.centre)+" r "+std::to_string(int(t.radius))
                        +" points within "+std::to_string(int(t.pointRange))+" m, "+std::to_string(int(distance(t.centre,c.at)))+" m from the point"+(t.unitLoaded?" unit loaded, free "+std::to_string(t.unitFree):" unit not loaded")+"\n");
    const Territory* chosen=containing(all,c.at,c.type);
#ifdef MUTANT_SPAWNERS_OUTSIDE
    if(!chosen&&!move&&!all.empty())chosen=&all.front();
#endif
    if(chosen)log("SPAWN the point is inside territory "+uuidText(chosen->uuid)+" ("+typeName(chosen->type)+")"+(move?": no move needed":"")+"\n");
    else if(!move)return refuse("outside every territory of type "+std::string(typeName(c.type))+" whose catcher unit is loaded (catcherat_move moves one)");
    else{
        chosen=movable(all,c.at,c.type);
        if(!chosen)return refuse(all.empty()?std::string("no territory is loaded here (they stream in only near a BT area; st1: none at Lake Knot)")
                                            :"no territory of type "+std::string(typeName(c.type))+" with its catcher unit loaded and free to move");
        r.original=chosen->centre;r.moved=true;
        log("SPAWN moving territory "+uuidText(chosen->uuid)+" ("+typeName(chosen->type)+") from "+text(r.original)+" to "+text(c.at)+" for the call\n");
        api.poke(chosen->address+game::DSCatcherTerritoryLocator::Centre,c.at.data(),24);
    }
    r.territory=chosen->address;
    auto restore=[&]{
        if(!r.moved||r.restored)return;
        api.poke(chosen->address+game::DSCatcherTerritoryLocator::Centre,r.original.data(),24);
        Vec3 now{};r.restored=s.read(chosen->address+game::DSCatcherTerritoryLocator::Centre,now.data(),24)&&now==r.original;
        log(std::string("SPAWN territory centre put back to ")+text(r.original)+(r.restored?"":" (READ BACK DIFFERS)")+"\n");};
    // A titan or whale is made only on a territory that names its parameter resource (the game's init stores a null one).
#ifndef MUTANT_SPAWNERS_AT_PARAMETER
    if(const std::string gap=parameterGap(s,chosen->address,chosen->resource,chosen->type);!gap.empty()){restore();return refuse(gap);}
#endif
    // The game's own check of a territory in its pick (0x2a15c00; live st2: a territory moved 350 m outside its BT area
    // was picked by nobody): no crater on its shape, at least one catcher spawn point (spatial key 0x2e8bd95a) within its
    // point range of the centre, and that place streamed. Spawn points are world data of the BT areas.
    bool usable=true;
#ifndef MUTANT_SPAWNERS_USABLE
    try{usable=api.usable(chosen->address);}catch(...){restore();throw;}
#endif
    if(!usable){restore();
        return refuse("the game's territory check (0x2a15c00) refuses it "+std::string(r.moved?"at the point":"there")+": no catcher spawn point within "
                      +std::to_string(int(chosen->pointRange))+" m of it (they lie in the BT areas), a crater on it, or the place not streamed");}
    try{r.id=api.request(c.at,c.type);}
    catch(...){restore();throw;}
#ifdef MUTANT_SPAWNERS_RESTORE
    if((r.id&game::GameActor::NoActor)!=game::GameActor::NoActor)
#endif
    restore();
    const Fight f=readFight(s,base);r.picked=f.picked;
    log(std::string("SPAWN the game's request picked territory ")+(f.picked==r.territory?"the chosen one":f.picked?hex(f.picked)+" (not the chosen one)":"none")+"\n");
    // A fight started only when the request picked a territory and a record is active (st2: a refused pick returned id 0);
    // a keyed one only with a record of its own (a new id, not one of the fights before).
    bool own=true;
#ifndef MUTANT_SPAWNERS_KEYED_RECORD
    if(c.keyed)own=has(f.ids,r.id)&&!has(before,r.id);
#endif
    if((r.id&game::GameActor::NoActor)==game::GameActor::NoActor||!f.picked||!f.active||!own){
        log("SPAWN no fight: the request made no catcher (id "+hex(r.id&game::GameActor::NoActor)+", "+std::to_string(f.active)+" active record(s))\n");r.id=game::GameActor::NoActor;
#ifndef MUTANT_SPAWNERS_NO_FIGHT_RAN
        r.refused="the game's request made no catcher fight";
#endif
        return r;}
    if(chosen->type==2||chosen->type==3){
        // Before the game updates the new actor: its parameter resource must be there (0x2a54210 hands it on unchecked).
        const uint32_t id=r.id&game::GameActor::NoActor;const uint64_t actor=api.find?api.find(id):0;uint64_t parameter=0;
        const bool known=actor&&s.read(actor+ActorParameter,&parameter,8);
        log(std::string("SPAWN ")+verb+": "+typeName(chosen->type)+" actor "+hex(actor)+" parameter resource (actor+0xf0) "+(known?hex(parameter):std::string("not readable"))+"\n");
#ifndef MUTANT_SPAWNERS_AT_ACTOR
        if(api.find&&(!known||!parameter)){
            const bool released=actor&&api.release&&api.release(id);
            log(std::string("SPAWN ")+verb+": the new actor has no parameter resource: released at once (0x22fbd10) returned "+std::to_string(released)
                +", id resolves now to "+hex(api.find(id))+"\n");
            return refuse(std::string("the game made the ")+typeName(chosen->type)+" without its parameter resource (actor+0xf0 null); the actor was "
                          +(released?"released":"NOT released (no release call, or it failed)")+", its fight record is the game's to end");}
#endif
    }
    api.mark(r.id&game::GameActor::NoActor);
    std::ostringstream o;o<<"SPAWN catcher fight started: actor id "<<hex(r.id&game::GameActor::NoActor)<<", "<<f.active<<" active record(s)";
    if(uint64_t actor=actorOf(s,base,r.id&game::GameActor::NoActor)){Vec3 p{};if(s.read(actor+game::GameActor::Place,p.data(),24))o<<", catcher at "<<text(p)<<", "<<int(distance(p,c.at))<<" m from the point";}
    else o<<", the actor is not readable yet";
    log(o.str()+"\n");
    return r;
}
bool catcherEnd(const discovery::Sampler& s,mod::ImageBase base,const Command& c,const CatcherApi& api,const CatcherResult* last,const Vec3* lastAt,const Log& log){
    auto say=[&](const char* when,const Fight& f){
        std::ostringstream o;o<<"SPAWN catcherat_end "<<when<<": "<<f.records<<" record(s), "<<f.active<<" active";
        for(auto id:f.ids)o<<" (catcher "<<hex(id)<<")";
        o<<", "<<f.cleared.size()<<" cleared sphere(s)\n";log(o.str());};
    const Fight before=readFight(s,base);say("before",before);
    if(!before.manager){log("SPAWN catcherat_end refused: no catcher manager (not in the world)\n");return false;}
    const uint32_t k=c.mode%NoSphere;bool sent=false;
    // With an ID the caller looked the fight up among those made here: `last` must be that one.
    if(c.id!=game::GameActor::NoActor&&(!last||(last->id&game::GameActor::NoActor)!=c.id)){log("SPAWN catcherat_end refused: catcher "+hex(c.id)+" is not a fight the spawner lines made here; the game's fights are left alone\n");return false;}
    if(k==1||k==4){
#ifndef MUTANT_SPAWNERS_END_MANY
        // Command 1 sends 0x2a6cf20 with id -1 and command 4 messages the manager's entity: each ends EVERY fight.
        if(before.active>1){log("SPAWN catcherat_end refused: "+std::to_string(before.active)+" fight records are active and command "+std::to_string(k)
                                 +" ends every one of them; catcherat_end 2 ID (or 7 ID) ends one\n");return false;}
#endif
        // Only the fight the mod started: the game's command ends whatever catcher fight runs.
        const uint32_t mine=last?last->id&game::GameActor::NoActor:NoActor;
        bool ours=mine!=game::GameActor::NoActor&&std::find(before.ids.begin(),before.ids.end(),mine)!=before.ids.end();
#ifdef MUTANT_SPAWNERS_END_ANY
        ours=true;
#endif
        if(!ours){log("SPAWN catcherat_end refused: "+std::string(mine==game::GameActor::NoActor?"no catcher fight made here":"the fight made here (catcher "+hex(mine)+") is not running")
                      +"; the game's fights are left alone\n");return false;}
        api.command(uint8_t(k));sent=true;log("SPAWN catcher command "+std::to_string(k)+(k==1?" (send it back)":" (force off, untested)")+" sent to catcher "+hex(mine)
                                               +(c.mode>=NoSphere?"; new cleared spheres are taken out for "+std::to_string(KeepClearMs/1000)+" s":"")+"\n");}
    if(k==EndOne){
        // 0x2a6cf20(C, id, &reason, 0, 0) with one fight's id: the record of that id (0x2a08960) gets the end message
        // command 1 gives every fight (reason 0x3dc0213f); id 0 would be the newest fight and -1 all of them.
        const uint32_t mine=last?last->id&game::GameActor::NoActor:NoActor;
        if(mine==game::GameActor::NoActor||!mine){log("SPAWN catcherat_end refused: no catcher fight made here; the game's fights are left alone\n");return false;}
#ifndef MUTANT_SPAWNERS_END_ONE_OURS
        if(!has(before.ids,mine)){log("SPAWN catcherat_end refused: the fight made here (catcher "+hex(mine)+") has no active record\n");return false;}
#endif
        if(!api.endOne){log("SPAWN catcherat_end refused: the end message 0x2a6cf20 is unavailable\n");return false;}
#ifndef MUTANT_SPAWNERS_END_ONE_ALL
        api.endOne(mine);
#else
        api.endOne(0xffffffffu);
#endif
        sent=true;log("SPAWN catcherat_end: end message (0x2a6cf20, reason 0x3dc0213f) sent to fight "+hex(mine)+" only"
                      +(c.mode>=NoSphere?"; new cleared spheres are taken out for "+std::to_string(KeepClearMs/1000)+" s":"")+"\n");}
    if(k==EndRelease){
        // The game's own end of a fight whose catcher goes away: 0x22fbd10(M, &id) -> 0x22f8df0 -> the catcher unit's
        // slot cleanup (0x2a02650) -> the actor's cleanup 0x29ff390, which marks the fight record of that actor ended
        // (0x2a6ad30(C, actor id): record +0xf0 = 1). For a boss whose AI does not answer command 1 (live re4, re5:
        // a recreated titan stayed at life 100 and its record active).
        auto refuse=[&](const std::string& why){log("SPAWN catcherat_end release refused: "+why+"\n");return false;};
        const uint32_t mine=last?last->id&game::GameActor::NoActor:NoActor;
        if(mine==game::GameActor::NoActor)return refuse("no catcher fight made here; the game's fights are left alone");
#ifndef MUTANT_SPAWNERS_END_KIND
        if(((mine>>13)&0xff)!=CatcherUnitKind)return refuse("id "+hex(mine)+" is not a catcher unit's actor");
#endif
#ifndef MUTANT_SPAWNERS_END_OURS
        if(std::find(before.ids.begin(),before.ids.end(),mine)==before.ids.end())return refuse("the fight made here (catcher "+hex(mine)+") has no active record");
#endif
        if(!api.find||!api.release)return refuse("the actor lookup or release is unavailable");
        const uint64_t actor=api.find(mine);
#ifndef MUTANT_SPAWNERS_END_RESOLVE
        if(!actor)return refuse("catcher "+hex(mine)+" names no actor; nothing released (its record is left to the game)");
#endif
        const bool released=api.release(mine);
        log("SPAWN catcherat_end release: catcher "+hex(mine)+" actor "+hex(actor)+" through 0x22fbd10 returned "+std::to_string(released)+"\n");
        const Fight ended=readFight(s,base);say("after",ended);
        bool verified=released&&ended.manager==before.manager;
#ifndef MUTANT_SPAWNERS_END_VERIFY
        verified=verified&&!api.find(mine)&&std::find(ended.ids.begin(),ended.ids.end(),mine)==ended.ids.end();
#endif
        if(!verified){log("SPAWN catcherat_end release NOT verified: catcher "+hex(mine)+" still resolves or its record is still active; the fight is kept for another end\n");return false;}
        log("SPAWN catcherat_end release verified: catcher "+hex(mine)+" gone, its fight record inactive, "+std::to_string(ended.active)+" active record(s) left; no cleared sphere is made by this end\n");
        return true;}
    const Fight after=readFight(s,base);say("after",after);
    for(size_t i=before.cleared.size();i<after.cleared.size();++i){
        // {x, y, radius, seconds left} (0x2a1c526: the record's territory centre, its encounter radius, 300 s; live st1).
        const auto& k=after.cleared[i];std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
        auto flat=[&](const Vec3& p){return std::hypot(double(k[0])-p[0],double(k[1])-p[1]);};
        o<<"SPAWN new cleared sphere at "<<k[0]<<","<<k[1]<<" r "<<k[2]<<", "<<k[3]<<" s left";
        if(lastAt)o<<", "<<int(flat(*lastAt))<<" m from the last catcherat point";
        if(last&&last->moved)o<<", "<<int(flat(last->original))<<" m from the moved territory's own centre";
        log(o.str()+"\n");}
    return sent;
}
KeepClear::Step KeepClear::step(const Look& l,uint64_t now){
    if(!until_)return Step::Off;
    bool gone=now>=until_;
#ifndef MUTANT_SPAWNERS_KEEP_WORLD
    gone=gone||!l.loaded||l.porter!=porter_||l.manager!=manager_;
#endif
    if(gone){until_=0;return Step::Ended;}
    return l.inWorld?Step::Write:Step::Wait;
}
bool Made::world(uint64_t p){
    if(p==porter)return false;
    const bool had=porter!=0;porter=p;
    if(!had)return false;
#ifndef MUTANT_SPAWNERS_MULES_LOAD
    mules.clear();fight.reset();sent.reset();point.reset();keep.stop();
#endif
#ifndef MUTANT_SPAWNERS_KEYED_WORLD
    fights.clear();   // a Game Over or a load: every keyed fight's id names another actor there
#endif
    return true;
}
const Keyed* Made::byId(uint32_t id) const {
    for(auto& [k,f]:fights)if((f.fight.id&game::GameActor::NoActor)==(id&game::GameActor::NoActor))return &f;
    return nullptr;
}
void Made::forget(uint32_t id){
    for(auto it=fights.begin();it!=fights.end();++it)if((it->second.fight.id&game::GameActor::NoActor)==(id&game::GameActor::NoActor)){fights.erase(it);return;}
}
void Made::addMules(uint32_t key,const std::vector<uint32_t>& ids){if(!ids.empty()){auto& v=mules[key];v.insert(v.end(),ids.begin(),ids.end());}}
std::vector<uint32_t> Made::takeMules(uint32_t key){
#ifdef MUTANT_SPAWNERS_MULES_ALL
    std::vector<uint32_t> all;for(auto& [k,v]:mules)all.insert(all.end(),v.begin(),v.end());mules.clear();return all;
#endif
    auto it=mules.find(key);if(it==mules.end())return {};
    auto v=std::move(it->second);mules.erase(it);return v;
}
size_t Made::muleCount() const {size_t n=0;for(auto& [k,v]:mules)n+=v.size();return n;}

std::vector<Sphere> clearedSpheres(const discovery::Sampler& s,mod::ImageBase base){
    std::vector<Sphere> out;const uint64_t C=get<uint64_t>(s,base+game::DSCatcherManager::Slot);if(!C)return out;
    const int32_t n=get<int32_t>(s,C+game::DSCatcherManager::ClearedCount);const uint64_t data=get<uint64_t>(s,C+game::DSCatcherManager::Cleared);
    for(int32_t i=0;i<n&&i<256&&data;++i){Sphere v{};if(s.read(data+16*uint64_t(i),v.data(),16))out.push_back(v);}
    return out;
}
size_t removeNewSpheres(const discovery::Sampler& s,mod::ImageBase base,const std::vector<Sphere>& before,const Poke& poke){
    const uint64_t C=get<uint64_t>(s,base+game::DSCatcherManager::Slot);if(!C)return 0;
    const uint64_t data=get<uint64_t>(s,C+game::DSCatcherManager::Cleared);const auto now=clearedSpheres(s,base);
    if(!data||now.size()!=size_t(std::max(get<int32_t>(s,C+game::DSCatcherManager::ClearedCount),0)))return 0;   // unread entries: leave the list alone
    std::vector<Sphere> keep;
    for(auto& v:now){
#ifdef MUTANT_SPAWNERS_SPHERES
        keep.push_back(v);
#else
        // The same sphere has the same place and radius; its fourth float counts down.
        if(std::any_of(before.begin(),before.end(),[&](const Sphere& b){return b[0]==v[0]&&b[1]==v[1]&&b[2]==v[2];}))keep.push_back(v);
#endif
    }
    if(keep.size()==now.size())return 0;
    for(size_t i=0;i<keep.size();++i)poke(data+16*i,keep[i].data(),16);
    const int32_t n=int32_t(keep.size());poke(C+game::DSCatcherManager::ClearedCount,&n,4);
    return now.size()-keep.size();
}

// ---- Far fights ----
namespace detail {
std::array<uint8_t,16> uuidAt(const discovery::Sampler& s,uint64_t at){std::array<uint8_t,16> u{};s.read(at,u.data(),16);return u;}
uint64_t rvaOf(const discovery::Sampler& s,mod::ImageBase base,uint64_t object){const uint64_t v=get<uint64_t>(s,object);return v?v-base:0;}
uint32_t refs(const discovery::Sampler& s,uint64_t object){return get<uint32_t>(s,object+RefCount)&RefMask;}
// A scene record as the log shows it: address, vtable RVA, place (+0x20) and radius (+0x22c); "null" when 0.
std::string sceneText(const discovery::Sampler& s,mod::ImageBase base,uint64_t record){
    if(!record)return "null";
    Vec3 p{};s.read(record+SceneRecordPosition,p.data(),24);
    return hex(record)+" vtable "+hex(rvaOf(s,base,record))+" at "+text(p)+" r "+std::to_string(int(get<float>(s,record+SceneRecordRadius)));}
std::string keptText(const Kept& k){
    return uuidText(k.uuid)+" ("+typeName(k.type)+", "+hex(k.territory)+", resource "+hex(k.resource)+")";}
// The catcher unit made from the territory's resource (matched by its OriginalUUID, as 0x22fac00): its free actors, or -1.
int64_t unitFree(const discovery::Sampler& s,mod::ImageBase base,const Kept& k){
    for(auto& u:readUnits(s,base))if(u.resource&&u.uuid==k.resourceUuid)return int64_t(u.pool>u.live?u.pool-u.live:0);
    return -1;}
}
std::string intact(const discovery::Sampler& s,mod::ImageBase base,const Kept& k){
#ifdef MUTANT_SPAWNERS_FAR_INTACT
    (void)s;(void)base;(void)k;return {};
#else
    if(!k.territory||!k.resource)return "nothing kept";
    if(rvaOf(s,base,k.territory)!=k.vtable)return "the territory's vtable changed (freed or reused)";
    if(uuidAt(s,k.territory+game::DSCatcherTerritoryLocator::UUID)!=k.uuid)return "the territory's UUID changed";
    if(get<uint64_t>(s,k.territory+game::DSCatcherTerritoryLocator::Resource)!=k.resource)return "the territory names another unit resource";
    if(rvaOf(s,base,k.resource)!=k.resourceVtable)return "the unit resource's vtable changed";
    if(uuidAt(s,k.resource+game::BtUnitResource::Original)!=k.resourceUuid)return "the unit resource's UUID changed";
    if(!refs(s,k.territory)||!refs(s,k.resource))return "a reference count is 0";
    return {};
#endif
}
uint32_t listings(const discovery::Sampler& s,mod::ImageBase base,uint64_t territory){
    const uint64_t C=get<uint64_t>(s,base+game::DSCatcherManager::Slot);if(!C)return 0;
    const int32_t n=get<int32_t>(s,C+game::DSCatcherManager::TerritoryCount);const uint64_t array=get<uint64_t>(s,C+game::DSCatcherManager::Territories);uint32_t found=0;
    for(int32_t i=0;i<n&&i<int32_t(MaxTerritories)&&array;++i)if(get<uint64_t>(s,array+8*uint64_t(i))==territory)++found;
    return found;
}
void catcherKeep(const discovery::Sampler& s,mod::ImageBase base,const Command& c,const std::optional<Vec3>& porter,FarState& state,const FarApi& api,const Log& log){
    auto refuse=[&](const std::string& why){log("SPAWN catcherkeep refused: "+why+"\n");};
    if(c.verb!=Verb::CatcherKeep)return refuse("not a keep");
    if(!porter)return refuse("the porter's place is not readable");
    if(!get<uint64_t>(s,base+game::DSCatcherManager::Slot))return refuse("no catcher manager (not in the world)");
    const auto units=readUnits(s,base);const auto all=readTerritories(s,base,units);
    const Territory* best=nullptr;double bestD=1e300;
    for(auto& t:all){
        if(!t.unitLoaded||!t.resource||(c.type!=AnyType&&t.type!=int(c.type)))continue;
        const double d=distance(t.centre,*porter);if(d<bestD){bestD=d;best=&t;}}
    if(!best)return refuse(std::to_string(all.size())+" territories loaded, none of type "+typeName(c.type)+" with its catcher unit loaded");
    for(auto& k:state.kept)if(k.territory==best->address){log("SPAWN catcherkeep: "+keptText(k)+" is kept already\n");return;}
    if(state.kept.size()>=MaxKept)return refuse(std::to_string(MaxKept)+" kept already (catcherfar_drop 1 gives them back)");
    Kept k;k.territory=best->address;k.resource=best->resource;k.vtable=rvaOf(s,base,k.territory);k.resourceVtable=rvaOf(s,base,k.resource);
    k.uuid=best->uuid;k.resourceUuid=uuidAt(s,k.resource+game::BtUnitResource::Original);k.type=best->type;k.centre=best->centre;k.radius=best->radius;
    k.scene=get<uint64_t>(s,k.territory+game::DSCatcherTerritoryLocator::Scene);
    const uint32_t before=refs(s,k.territory),beforeR=refs(s,k.resource);
#ifndef MUTANT_SPAWNERS_KEEP_REF
    api.addRef(k.territory);api.addRef(k.resource);
#endif
    state.kept.push_back(k);
    log("SPAWN catcherkeep: kept territory "+keptText(k)+" centre "+text(k.centre)+" r "+std::to_string(int(k.radius))+", "+std::to_string(int(bestD))
        +" m from the porter; references "+std::to_string(before)+" -> "+std::to_string(refs(s,k.territory))+", resource "+std::to_string(beforeR)+" -> "+std::to_string(refs(s,k.resource))+"\n");
    log("SPAWN catcherkeep: scene record (T+0x1e0) "+sceneText(s,base,k.scene)+"\n");
}
uint64_t bodyData(const discovery::Sampler& s,uint64_t resource){
    const uint64_t h=get<uint64_t>(s,resource+BodyStream);if(!h)return 0;
    const uint64_t entry=get<uint64_t>(s,h);const uint8_t flags=uint8_t(get<uint64_t>(s,h+8)>>52);
    return entry&&(flags&0x80)?get<uint64_t>(s,entry+0x20):0;
}
void catcherKeepNear(const discovery::Sampler& s,mod::ImageBase base,const Command& c,const std::optional<Vec3>& porter,FarState& state,const FarApi& api,const Log& log){
    if(c.verb!=Verb::CatcherKeepNear){log("SPAWN catcherkeep_near refused: not a keep\n");return;}
    for(auto& k:state.kept)if((k.type==0||k.type==1)&&intact(s,base,k).empty()){
#ifndef MUTANT_SPAWNERS_KEEP_NEAR
        log("SPAWN catcherkeep_near: "+keptText(k)+" is kept already: nothing to do\n");return;
#endif
    }
    if(!porter){log("SPAWN catcherkeep_near refused: the porter's place is not readable\n");return;}
    const auto units=readUnits(s,base);const auto all=readTerritories(s,base,units);
    const Territory* best=nullptr;double bestD=1e300;
    for(auto& t:all){if(!t.unitLoaded||!t.resource||(t.type!=0&&t.type!=1))continue;const double d=distance(t.centre,*porter);if(d<bestD){bestD=d;best=&t;}}
    if(!best){log("SPAWN catcherkeep_near: no octopus or quad territory with its catcher unit loaded here ("+std::to_string(all.size())+" loaded)\n");return;}
    Command k=c;k.verb=Verb::CatcherKeep;k.type=uint8_t(best->type);
    catcherKeep(s,base,k,porter,state,api,log);
}
namespace detail {
// Unlike the diagnostic reader, an unreadable slot is never counted as dead here.
std::optional<BossPool> bossPool(const discovery::Sampler& s,mod::ImageBase base,const Kept& k){
    BossPool out;const auto list=census::Census::take(s,base);   // census.h
    if(!list.readable()||list.units().empty())return {};
    for(const auto& e:list.units()){
        const uint64_t u=e.address;uint64_t r=0;
        if(!u)continue;
        if(!s.read(u+game::GameActorUnit::Resource,&r,8))return {};
        if(r!=k.resource)continue;
        if(out.unit||rvaOf(s,base,u)!=game::DSCatcherGameActorUnit::Vtable)return {};
        out.unit=u;
    }
    uint32_t count=0;uint64_t actors=0;
    if(!out.unit||!s.read(out.unit+game::GameActorUnit::FirstId,&out.first,4)||!s.read(out.unit+game::GameActorUnit::ActorCount,&count,4)
       ||!count||count>MaxPool||out.first>=MaxPool||count>MaxPool-out.first
       ||!s.read(out.unit+game::GameActorUnit::Actors,&actors,8)||!actors)return {};
    for(uint32_t i=0;i<count;++i){
        uint64_t a=0;uint8_t live=0;
        if(!s.read(actors+8*i,&a,8)||!a||!s.read(a+game::GameActor::Live,&live,1))return {};
        out.actors.push_back(a);if(live)out.live.push_back((CatcherUnitKind<<13)|(out.first+i));
    }
    return out;
}
// Runtime actors are owned by their unit, not the scene's ObjectCollection. Refuse a collection which contains a
// runtime actor or its entity anyway. No arbitrary pointer graph is followed; the retained roots are data objects.
bool arenaDataOnly(const discovery::Sampler& s,mod::ImageBase base,const Kept& k,const BossPool& pool){
    uint64_t scene=0,collection=0;int32_t n=0;uint64_t data=0;
    if(!s.read(k.territory+game::DSCatcherTerritoryLocator::Scene,&scene,8)||!scene||scene!=k.scene||rvaOf(s,base,scene)!=SceneVtable
       ||!s.read(scene+SceneCollection,&collection,8)||rvaOf(s,base,collection)!=ArenaCollectionVtable
       ||!s.read(collection+0x38,&n,4)||n<0||n>100000||!s.read(collection+0x40,&data,8)||(n&&!data))return false;
    const uint64_t body=bodyData(s,k.resource);if(!body||rvaOf(s,base,body)!=BodyDataVtable)return false;
    std::vector<uint64_t> forbidden=pool.actors;
    for(auto a:pool.actors){uint64_t weak=0;if(!s.read(a+game::GameActor::EntityWeak,&weak,8))return false;
        if(weak){if(weak<game::WeakPtrRTTITarget::Bias)return false;forbidden.push_back(weak-game::WeakPtrRTTITarget::Bias);forbidden.push_back(weak);}}
    auto bad=[&](uint64_t x){return std::find(forbidden.begin(),forbidden.end(),x)!=forbidden.end();};
    for(auto x:{k.territory,k.resource,scene,collection,body})if(bad(x))return false;
    // GameActorSpecificData owns two resources (+0x38/+0x40), not the pooled runtime actor (0x22f6550).
    for(uint64_t offset:{0x38,0x40}){uint64_t x=0;if(!s.read(body+offset,&x,8)||bad(x))return false;}
    for(int32_t i=0;i<n;++i){uint64_t x=0;if(!s.read(data+8*uint64_t(i),&x,8)||bad(x))return false;}
    // All three roots must be retainable before doing the irreversible actor release.
    for(auto x:{scene,collection,body})if(!refs(s,x)||!rvaOf(s,base,x)||rvaOf(s,base,x)>0x10000000)return false;
    return true;
}
// A boss's body data as the game needs it: the link loaded and what it names a GameActorSpecificData with a reference
// (a handle read after a load is only as good as the object behind it).
bool bodyLoaded(const discovery::Sampler& s,mod::ImageBase base,uint64_t resource){
    const uint64_t body=bodyData(s,resource);
#ifdef MUTANT_SPAWNERS_FAR_BODY_OBJECT
    (void)base;return body!=0;
#else
    return body&&rvaOf(s,base,body)==BodyDataVtable&&refs(s,body);
#endif
}
// The arena hold of an object, while it is still that object with a reference.
bool heldNow(const discovery::Sampler& s,mod::ImageBase base,const FarState& state,uint64_t object){
    if(!object)return false;
    for(auto& h:state.arena)if(h.object==object&&rvaOf(s,base,object)==h.vtable&&refs(s,object))return true;
    return false;
}
const char* slotName(const Kept& k,const ParamLink& l){
    static const char* own[]={"strand-object parameter (P+0x28)","hunter parameter (P+0x30)","very easy parameter (P+0x38)","easy parameter (P+0x40)",
                              "normal parameter (P+0x48)","hard parameter (P+0x50)","very hard parameter (P+0x58)"};
    if(l.owner==ParamLink::InTerritory)return "territory's parameter reference (T+0x88)";
    if(l.owner==ParamLink::InResource)return "unit resource's parameter reference (R+0x60)";
    const uint64_t at=l.slot-k.parameter;return at>=ParamStrandObject&&at<=0x58&&at%8==0?own[(at-ParamStrandObject)/8]:"parameter reference";
}
// Whether the object that holds the slot is still the one it was (the kept territory and resource, or the held P).
bool slotOwned(const discovery::Sampler& s,mod::ImageBase base,const FarState& state,const Kept& k,const ParamLink& l){
    return l.owner==ParamLink::InParameter?heldNow(s,base,state,k.parameter):intact(s,base,k).empty();
}
// arenarestore: each reference the boss's parameter had in its arena that is null again gets its held object back, with
// a reference of its own (the slot is an engine Ref: whoever clears it later gives one back).
void restoreLinks(const discovery::Sampler& s,mod::ImageBase base,FarState& state,Kept& k,const FarApi& api,const Log& log){
    if(k.type!=2&&k.type!=3)return;
    if(!heldNow(s,base,state,k.parameter)){log("SPAWN arenarestore: "+keptText(k)+" has no held parameter resource: its references are left as they are\n");return;}
    for(auto& l:k.links){
        uint64_t now=0;const std::string name=slotName(k,l);
        if(!slotOwned(s,base,state,k,l)||!s.read(l.slot,&now,8)){log("SPAWN arenarestore: "+name+" is not readable: left alone\n");continue;}
        if(now==l.object){log("SPAWN arenarestore: "+name+" still names "+hex(l.object)+"\n");continue;}
        if(now){log("SPAWN arenarestore: "+name+" names another object "+hex(now)+" (was "+hex(l.object)+"): left alone\n");continue;}
        if(!heldNow(s,base,state,l.object)){log("SPAWN arenarestore: "+name+" is null and its object "+hex(l.object)+" is no longer held: left null\n");continue;}
        const uint32_t before=refs(s,l.object);
        api.poke(l.slot,&l.object,8);api.addRef(l.object);l.set=true;
        log("SPAWN arenarestore: "+name+" was null after the arena's unload: set to the held "+hex(l.object)+", references "+std::to_string(before)+" -> "+std::to_string(refs(s,l.object))+"\n");}
}
bool noCatcherLinks(const discovery::Sampler& s,const BossPool& pool){
    int32_t n=0;uint64_t slots=0;
    if(!s.read(pool.unit+CatcherSlots,&n,4)||n<0||n>int32_t(MaxPool)||!s.read(pool.unit+CatcherSlotArray,&slots,8)||(n&&!slots))return false;
    for(int32_t i=0;i<n;++i){uint64_t actor=0;
        if(!s.read(slots+CatcherSlotSize*uint64_t(i)+CatcherSlotActor,&actor,8))return false;
        if(std::find(pool.actors.begin(),pool.actors.end(),actor)!=pool.actors.end())return false;}
    return true;
}
}
void arenaKeep(const discovery::Sampler& s,mod::ImageBase base,const Command& c,FarState& state,const FarApi& api,const Log& log){
    if(state.kept.empty()){log("SPAWN arenakeep refused: nothing kept (catcherkeep in the arena first)\n");return;}
    auto refuse=[&](const std::string& why){log("SPAWN arenakeep refused: "+why+"; do not end/unload the replay with an arena hold\n");};
    if(c.verb!=Verb::ArenaKeep||state.borrowed.active)return refuse("not an arena keep or a far territory is borrowed");
    // Preflight every boss before changing any actor or retaining any arena object.
    for(auto& k:state.kept)if(k.type==2||k.type==3){
#ifndef MUTANT_SPAWNERS_ARENA_BOSS
        if(c.mode!=1)return refuse("whale/titan release needs arenakeep 1 (lab only)");
#endif
        auto pool=bossPool(s,base,k);
#ifndef MUTANT_SPAWNERS_ARENA_SOURCE
        if(!intact(s,base,k).empty()||listings(s,base,k.territory)!=1||!pool||!api.findActor||!api.releaseActor)
            return refuse("boss territory/unit is not intact, uniquely listed and readable in its arena, or release API missing");
#endif
        if(!pool)return refuse("boss pool unavailable");
#ifndef MUTANT_SPAWNERS_ARENA_DATA
        if(!arenaDataOnly(s,base,k,*pool))return refuse("arena data missing/unreadable or retained collection contains a runtime actor/entity");
#endif
        if(pool->live.empty()&&!k.arenaReleased)return refuse("no live boss to release and no verified release receipt");
        for(auto id:pool->live){const auto actor=pool->actors[(id&0x1fff)-pool->first];
            if(api.findActor(id)!=actor)return refuse("native actor lookup disagrees with the boss pool");
#ifndef MUTANT_SPAWNERS_ARENA_PARAMETER
            uint64_t parameter=0;
            if(k.type==3&&(!s.read(actor+0xf0,&parameter,8)||!parameter))return refuse("titan parameter resource is already gone; release must happen before unload");
#endif
        }
    }
    for(auto& k:state.kept)if(k.type==2||k.type==3){
        auto pool=bossPool(s,base,k);if(!pool)return refuse("boss pool changed before release");
        // The parameter resource the game stored on the boss actor (actor+0xf0), read before the release; else the one
        // the territory names. A repeated command with no live actor keeps what the first one read.
        for(auto id:pool->live){uint64_t parameter=0;
            if(s.read(pool->actors[(id&0x1fff)-pool->first]+ActorParameter,&parameter,8)&&parameter&&parameter!=k.parameter){k.parameter=parameter;k.links.clear();}}
        if(!k.parameter){k.parameter=territoryParameter(s,k.territory,k.resource);k.links.clear();}
        log("SPAWN arenakeep: "+std::string(typeName(k.type))+" parameter resource "+hex(k.parameter)+" (actor+0xf0; the territory's T+0x88 "+hex(get<uint64_t>(s,k.territory+game::DSCatcherTerritoryLocator::Param))
            +", the unit resource's R+0x60 "+hex(get<uint64_t>(s,k.resource+game::BtUnitResource::Param))+")\n");
        // Invalidate the receipt before each attempt; failed verification never authorizes an arena hold.
        k.arenaReleased=false;
#ifdef MUTANT_SPAWNERS_ARENA_ORDER
        api.addRef(k.scene); // broken: retain data before releasing the actor
#endif
        for(auto id:pool->live){
            log("SPAWN arenakeep release: "+std::string(typeName(k.type))+" actor id "+hex(id)+" through 0x22fbd10, unit "+hex(pool->unit)+"\n");
            bool released=false;
#ifndef MUTANT_SPAWNERS_ARENA_RELEASE
            released=api.releaseActor(id);
#else
            released=true;
#endif
            log("SPAWN arenakeep release returned "+std::to_string(released)+"\n");
            if(!released)return refuse("native boss release failed");
        }
        const auto after=bossPool(s,base,k);
#ifndef MUTANT_SPAWNERS_ARENA_VERIFY
        if(!after||after->unit!=pool->unit||after->actors!=pool->actors||!after->live.empty())return refuse("release not verified: boss unit missing/unreadable/changed or still live");
        for(auto id:pool->live)if(api.findActor(id))return refuse("released boss still resolves by id");
#endif
#ifndef MUTANT_SPAWNERS_ARENA_LINKS
        if(!noCatcherLinks(s,*pool))return refuse("catcher unit still references the released actor or its slots are unreadable");
#endif
        k.arenaReleased=true;
        log("SPAWN arenakeep release verified: "+std::string(typeName(k.type))+" unit live 0, native ids gone, no catcher slot links; holding data only\n");
    }
    const auto start=state.arena.size();bool failed=false;
    auto hold=[&](uint64_t object,const std::string& what){
        if(!object){log("SPAWN arenakeep: "+what+" is null: not held\n");failed=true;return false;}
        for(auto& h:state.arena)if(h.object==object){
            const bool same=rvaOf(s,base,object)==h.vtable&&refs(s,object);if(!same)failed=true;
            log("SPAWN arenakeep: "+what+" "+hex(object)+" is held already\n");return same;}
        const uint64_t vt=rvaOf(s,base,object);
        if(!vt||vt>0x10000000){log("SPAWN arenakeep: "+what+" "+hex(object)+" has no image vtable: not held\n");failed=true;return false;}
        const uint32_t before=refs(s,object);
#ifndef MUTANT_SPAWNERS_ARENA_REF
        api.addRef(object);
#endif
        const uint32_t after=refs(s,object);
        if(!before||after!=before+1){log("SPAWN arenakeep: "+what+" reference increment not verified\n");failed=true;return false;}
        state.arena.push_back({object,vt,what});
        log("SPAWN arenakeep: "+what+" "+hex(object)+" vtable "+hex(vt)+", references "+std::to_string(before)+" -> "+std::to_string(after)+"\n");return true;};
    // A boss's parameter resource and what it names: held like the scene, with the slots that named them (ParamLink).
    auto holdParameter=[&](Kept& k){
        if(k.type==3&&!k.parameter){log("SPAWN arenakeep: the titan has no parameter resource to hold\n");failed=true;return;}
        if(!k.parameter){log("SPAWN arenakeep: the "+std::string(typeName(k.type))+" names no parameter resource: none held\n");return;}
        const uint64_t P=k.parameter;
        if(!hold(P,"parameter resource of "+keptText(k))||!k.links.empty())return;
        uint64_t v=0;
        if(s.read(k.territory+game::DSCatcherTerritoryLocator::Param,&v,8)&&v==P)k.links.push_back({k.territory+game::DSCatcherTerritoryLocator::Param,P,ParamLink::InTerritory,false});
        else if(s.read(k.resource+game::BtUnitResource::Param,&v,8)&&v==P)k.links.push_back({k.resource+game::BtUnitResource::Param,P,ParamLink::InResource,false});
        else log("SPAWN arenakeep: neither T+0x88 nor R+0x60 names the actor's parameter resource: no reference to restore after an unload\n");
        for(uint64_t at=ParamStrandObject;at<ParamDifficulty+8*uint64_t(ParamDifficulties);at+=8){
            v=0;if(!s.read(P+at,&v,8)||!v)continue;
            ParamLink l{P+at,v,ParamLink::InParameter,false};
            if(hold(v,std::string("its ")+slotName(k,l)))k.links.push_back(l);}
    };
    for(auto& k:state.kept){
        if(!intact(s,base,k).empty())continue;
        if((k.type==2||k.type==3)&&!k.arenaReleased)return refuse("boss actor release was not verified");
        const uint64_t scene=get<uint64_t>(s,k.territory+game::DSCatcherTerritoryLocator::Scene);
        hold(scene,"scene of "+keptText(k));
        if(scene)hold(get<uint64_t>(s,scene+SceneCollection),"its object collection");
        hold(bodyData(s,k.resource),"body data of resource "+hex(k.resource));
#ifndef MUTANT_SPAWNERS_ARENA_PARAM_HOLD
        if(k.type==2||k.type==3)holdParameter(k);
#endif
    }
    if(failed){
        // Only newly verified references belong to this attempt. Never roll back somebody else's hold.
        while(state.arena.size()>start){const auto h=state.arena.back();state.arena.pop_back();
            if(rvaOf(s,base,h.object)==h.vtable&&refs(s,h.object))api.release(h.object);}
        for(auto& k:state.kept)if(!heldNow(s,base,state,k.parameter))k.links.clear();
        return refuse("arena hold incomplete (new verified references rolled back; released actors stay released)");}
    log("SPAWN arenakeep ready: actor release verified where required, arena data held; replay may end\n");
}

// Another object of the catcher manager's list with the kept territory's UUID: this world loaded that arena itself.
uint64_t listedTwin(const discovery::Sampler& s,mod::ImageBase base,const Kept& k){
    const uint64_t C=get<uint64_t>(s,base+game::DSCatcherManager::Slot);if(!C)return 0;
    const int32_t n=get<int32_t>(s,C+game::DSCatcherManager::TerritoryCount);const uint64_t array=get<uint64_t>(s,C+game::DSCatcherManager::Territories);
    for(int32_t i=0;i<n&&i<int32_t(MaxTerritories)&&array;++i){
        const uint64_t t=get<uint64_t>(s,array+8*uint64_t(i));
        if(t&&t!=k.territory&&uuidAt(s,t+game::DSCatcherTerritoryLocator::UUID)==k.uuid)return t;}
    return 0;
}
bool farWorld(const discovery::Sampler& s,mod::ImageBase base,FarState& state,bool loaded,uint64_t porter,uint64_t manager,const Log& log,const FarApi* api){
    if(state.kept.empty()&&state.arena.empty()){state.porter=state.manager=0;state.between=false;state.worlds=0;return false;}
    if(!loaded||!porter||!manager){
#ifndef MUTANT_SPAWNERS_FAR_WORLD
        state.between=state.between||state.porter!=0;   // a load may give the new world the old addresses
#endif
        return false;}
    const bool changed=state.porter&&(state.between||porter!=state.porter||manager!=state.manager);
    state.porter=porter;state.manager=manager;state.between=false;
    if(!changed)return false;
    ++state.worlds;
    // A ghostkeep copy was the old world's: out of the held set with the far fights that borrow it, never touched again.
    for(auto it=state.kept.begin();it!=state.kept.end();){
        if(!it->copy){++it;continue;}
        const uint64_t copy=it->territory;
#ifndef MUTANT_SPAWNERS_GHOST_WORLD
        for(auto f=state.keyed.begin();f!=state.keyed.end();)f=f->second.territory==copy?state.keyed.erase(f):std::next(f);
        if(state.borrowed.active&&state.borrowed.territory==copy)state.borrowed=Far{};
#endif
        if(api&&api->release)api->release(it->resource);   // the reference the mod holds on the ghost resource
        if(api&&api->freeCopy)api->freeCopy(copy);
        log("SPAWN the ghost territory "+hex(copy)+" was the old world's: forgotten with its far fights and freed, not read or written\n");
        it=state.kept.erase(it);}
    // Keyed far fights: their ids were the old world's (the territories stay borrowed for catcherfar_drop K).
    for(auto& [k,f]:state.keyed)f.id=game::GameActor::NoActor;
    size_t same=0;for(auto& h:state.arena)if(rvaOf(s,base,h.object)==h.vtable&&refs(s,h.object))++same;
    size_t stale=0;for(auto& r:state.restored)if(!listings(s,base,r.territory))++stale;
    log("SPAWN held set after world change "+std::to_string(state.worlds)+" (a load): "+std::to_string(state.kept.size())+" kept, "+std::to_string(same)+" of "
        +std::to_string(state.arena.size())+" held arena object(s) the same objects with references"
        +(state.restored.empty()?std::string():", "+std::to_string(stale)+" of "+std::to_string(state.restored.size())+" arenarestore listing(s) gone with the old world (arenarestore lists again; arenadrop keeps their cleanup)")
        +(state.borrowed.active?", a far fight's territory "+hex(state.borrowed.territory)+" is still borrowed: its fight was the old world's (catcherfar_drop 0 puts it back)":std::string())
        +(state.keyed.empty()?std::string():", "+std::to_string(state.keyed.size())+" keyed far fight(s) still borrow their territories: their fights were the old world's (catcherfar_drop 0 K)")+"\n");
    catcherKept(s,base,state,log);
    return true;
}
void arenaRestore(const discovery::Sampler& s,mod::ImageBase base,FarState& state,const FarApi& api,const Log& log){
    if(state.kept.empty()||state.arena.empty()){log("SPAWN arenarestore refused: nothing kept and held (catcherkeep and arenakeep in the arena first)\n");return;}
#ifndef MUTANT_SPAWNERS_RESTORE_MANAGERS
    uint64_t manager=0,actors=0,array=0;int32_t count=0;
    if(!s.read(base+game::DSCatcherManager::Slot,&manager,8)||!manager||!s.read(base+game::GameActorManager::Slot,&actors,8)||!actors||
       !s.read(manager+game::DSCatcherManager::TerritoryCount,&count,4)||count<0||count>int32_t(MaxTerritories)||
       !s.read(manager+game::DSCatcherManager::Territories,&array,8)||(count&&!array)){
        log("SPAWN arenarestore refused: current world's managers/list unavailable\n");return;}
#endif
#ifndef MUTANT_SPAWNERS_RESTORE_BUSY
    const uint64_t fightManager=get<uint64_t>(s,base+game::DSCatcherManager::Slot);int32_t records=0;uint64_t data=0;
    bool idle=fightManager&&s.read(fightManager+game::DSCatcherManager::RecordCount,&records,4)&&records>=0&&records<=16&&
        s.read(fightManager+game::DSCatcherManager::Records,&data,8)&&(!records||data);
    for(int32_t i=0;idle&&i<records;++i){uint8_t inactive=0;
        idle=s.read(data+game::CatcherRecord::Stride*uint64_t(i)+game::CatcherRecord::Ended,&inactive,1)&&inactive!=0;}
    if(state.borrowed.active||!idle){log("SPAWN arenarestore refused: a borrowed territory/fight is active or fight state unreadable\n");return;}
#endif
#ifndef MUTANT_SPAWNERS_RESTORE_ROOTS
    for(const auto& h:state.arena)if(rvaOf(s,base,h.object)!=h.vtable||!refs(s,h.object)){
        log("SPAWN arenarestore refused: held arena data changed or lost its references\n");return;}
#endif
    for(auto& k:state.kept){
        const std::string why=intact(s,base,k);
        if(!why.empty()){log("SPAWN arenarestore: "+keptText(k)+" left alone: "+why+"\n");continue;}
        bool held=false;for(auto& h:state.arena)if(h.object==k.scene&&rvaOf(s,base,h.object)==h.vtable)held=true;
#ifndef MUTANT_SPAWNERS_RESTORE_HELD
        if(!k.scene||!held){log("SPAWN arenarestore: "+keptText(k)+" has no held arena scene: left alone\n");continue;}
#endif
        if(listings(s,base,k.territory)){log("SPAWN arenarestore: "+keptText(k)+" is listed already\n");continue;}
#ifndef MUTANT_SPAWNERS_RESTORE_TWIN
        if(const uint64_t twin=listedTwin(s,base,k)){
            log("SPAWN arenarestore: "+keptText(k)+" left alone: this world lists its own territory "+hex(twin)+" with that UUID (its arena is loaded here; never two of one)\n");continue;}
#endif
        uint64_t record=0;
#ifndef MUTANT_SPAWNERS_RESTORE_RECORD
        if(!s.read(k.territory+game::DSCatcherTerritoryLocator::Scene,&record,8)||(record&&record!=k.scene)){
            log("SPAWN arenarestore refused: scene record unreadable or belongs to another scene\n");continue;}
#else
        record=get<uint64_t>(s,k.territory+game::DSCatcherTerritoryLocator::Scene);
#endif
        // A listing made before a load is gone with that world's manager: its receipt is used again, never doubled.
        Restored* old=nullptr;
#ifndef MUTANT_SPAWNERS_RESTORE_STALE
        for(auto& x:state.restored)if(x.territory==k.territory)old=&x;
#endif
        Restored r;if(old)r=*old;r.territory=k.territory;
        if(old)log("SPAWN arenarestore: "+keptText(k)+" was listed before another world (a load) and is not listed in this one: listed again\n");
        if(!record){const uint64_t scene=k.scene;api.poke(k.territory+game::DSCatcherTerritoryLocator::Scene,&scene,8);r.sceneSet=true;}
#ifndef MUTANT_SPAWNERS_RESTORE_PARAMETER
        restoreLinks(s,base,state,k,api,log);
#endif
#ifndef MUTANT_SPAWNERS_RESTORE_RECEIPT
        if(old)*old=r;else state.restored.push_back(r); // retain cleanup ownership even if the native listing throws
#endif
        api.list(k.territory);
#ifdef MUTANT_SPAWNERS_RESTORE_RECEIPT
        state.restored.push_back(r);
#endif
        const int64_t free=unitFree(s,base,k);const uint64_t body=bodyData(s,k.resource);
        log("SPAWN arenarestore: "+keptText(k)+" scene record "+hex(get<uint64_t>(s,k.territory+game::DSCatcherTerritoryLocator::Scene))+(r.sceneSet?" (set to the held scene)":"")
            +", listed "+std::to_string(listings(s,base,k.territory))+", unit "+(free<0?std::string("not loaded"):"loaded, free "+std::to_string(free))
            +", body link "+(body?"loaded "+hex(body):std::string("not loaded yet"))+(state.worlds?", world change "+std::to_string(state.worlds)+" since the keep":std::string())+"\n");}
}
void arenaDrop(const discovery::Sampler& s,mod::ImageBase base,FarState& state,const FarApi& api,const Log& log){
    // ar3: after arenakeep released the boss, the arena's own fight record stays active; it only matters while a territory
    // arenarestore listed is still listed (a fight could stand on it). A borrowed far territory always refuses.
#ifndef MUTANT_SPAWNERS_DROP_FIGHT
    if(state.borrowed.active||(!state.restored.empty()&&readFight(s,base).active)){log("SPAWN arenadrop refused: a far fight or a catcher fight on a restored territory runs (catcherat_end, then catcherfar_drop)\n");return;}
#else
    if(state.borrowed.active||readFight(s,base).active){log("SPAWN arenadrop refused: a far fight or a catcher fight runs\n");return;}
#endif
    for(auto& r:state.restored){   // what arenarestore listed: unlisted first, the scene record back to null
        // Only while it is still the kept object: a freed territory is neither unlisted nor written.
        std::string why="no longer kept";
        for(auto& k:state.kept)if(k.territory==r.territory)why=intact(s,base,k);
#ifndef MUTANT_SPAWNERS_RESTORE_INTACT
        if(!why.empty()){log("SPAWN arenadrop: territory "+hex(r.territory)+" left alone: "+why+"\n");continue;}
#endif
#ifndef MUTANT_SPAWNERS_RESTORE_UNLIST
        if(listings(s,base,r.territory))api.unlist(r.territory);
#endif
        if(r.sceneSet){const uint64_t none=0;api.poke(r.territory+game::DSCatcherTerritoryLocator::Scene,&none,8);}
        log("SPAWN arenadrop: territory "+hex(r.territory)+" unlisted (listed now "+std::to_string(listings(s,base,r.territory))+")"+(r.sceneSet?", its scene record back to null":"")+"\n");}
    state.restored.clear();
    // The parameter references arenarestore set: null again and their reference given back, while the slot's owner is
    // still the object it was and the slot still names what was set (a freed owner released it itself).
    for(auto& k:state.kept)for(auto& l:k.links)if(l.set){
        uint64_t now=0;const bool ours=slotOwned(s,base,state,k,l)&&s.read(l.slot,&now,8)&&now==l.object&&refs(s,l.object);
#ifndef MUTANT_SPAWNERS_DROP_PARAMETER
        if(ours){const uint64_t none=0;api.poke(l.slot,&none,8);api.release(l.object);}
#endif
        log(std::string("SPAWN arenadrop: ")+slotName(k,l)+(ours?" null again, its reference on "+hex(l.object)+" given back":std::string(" changed: left alone"))+"\n");
        l.set=false;}
    if(state.arena.empty()){log("SPAWN arenadrop: nothing held\n");return;}
    for(auto& h:state.arena){
#ifndef MUTANT_SPAWNERS_ARENA_DROP
        if(rvaOf(s,base,h.object)!=h.vtable||!refs(s,h.object)){log("SPAWN arenadrop: "+h.what+" "+hex(h.object)+" changed: left alone\n");continue;}
#endif
        api.release(h.object);log("SPAWN arenadrop: "+h.what+" "+hex(h.object)+" given back\n");}
    state.arena.clear();
    for(auto& k:state.kept){k.parameter=0;k.links.clear();}
}
void catcherKept(const discovery::Sampler& s,mod::ImageBase base,const FarState& state,const Log& log){
    log("SPAWN catcherkept: "+std::to_string(state.kept.size())+" kept"+(state.borrowed.active?", a far fight's territory "+hex(state.borrowed.territory)+" is at "+text(state.borrowed.at)+(state.borrowed.listedHere?" (listed by catcherfar)":""):"")+"\n");
    for(auto& [key,f]:state.keyed)log("SPAWN catcherkept: keyed far fight "+std::to_string(key)+" catcher "+hex(f.id)+" on territory "+hex(f.territory)+" at "+text(f.at)
                                     +(f.shared?" (shares it with another keyed fight)":f.listedHere?" (listed by catcherfar)":"")+(f.standIn?", stand-in scene record":"")+"\n");
    for(auto& k:state.kept){
        const std::string why=intact(s,base,k);
        std::ostringstream o;o<<"SPAWN kept "<<keptText(k)<<": "<<(why.empty()?"intact":why);
        if(why.empty()){const int64_t free=unitFree(s,base,k);
            o<<", references "<<refs(s,k.territory)<<"/"<<refs(s,k.resource)<<", listed "<<listings(s,base,k.territory)<<", unit "<<(free<0?std::string("not loaded"):"loaded, free "+std::to_string(free))
             <<", scene record "<<sceneText(s,base,get<uint64_t>(s,k.territory+game::DSCatcherTerritoryLocator::Scene))<<" (kept with "<<hex(k.scene)<<")";}
        if(k.type==2||k.type==3)o<<", arena release verified "<<k.arenaReleased;
        log(o.str()+"\n");
        const uint64_t body=bodyData(s,k.resource);
        log("SPAWN kept body link of "+uuidText(k.uuid)+": "+(body?"loaded, "+hex(body)+" vtable "+hex(rvaOf(s,base,body))+", references "+std::to_string(refs(s,body)):std::string("not loaded"))+"\n");
        if(k.type==2||k.type==3){
            size_t set=0,lost=0;
            for(auto& l:k.links){uint64_t now=0;if(l.set)++set;if(!slotOwned(s,base,state,k,l)||!s.read(l.slot,&now,8)||now!=l.object)++lost;}
            const std::string gap=why.empty()?parameterGap(s,k.territory,k.resource,k.type):std::string("territory not intact");
            log("SPAWN kept parameter of "+uuidText(k.uuid)+": "+(k.parameter?hex(k.parameter)+(heldNow(s,base,state,k.parameter)?" held, references "+std::to_string(refs(s,k.parameter)):std::string(" NOT held")):std::string("none recorded"))
                +", T+0x88 "+hex(get<uint64_t>(s,k.territory+game::DSCatcherTerritoryLocator::Param))+", R+0x60 "+hex(get<uint64_t>(s,k.resource+game::BtUnitResource::Param))+", "+std::to_string(k.links.size())+" reference(s) recorded, "
                +std::to_string(lost)+" not as in the arena, "+std::to_string(set)+" set by arenarestore; a fight "+(gap.empty()?"can be made":"would be refused: "+gap)+"\n");}}
    if(state.worlds)log("SPAWN catcherkept: "+std::to_string(state.worlds)+" world change(s) (loads) since the first keep\n");
    for(auto& h:state.arena){
        const bool same=rvaOf(s,base,h.object)==h.vtable;
        log("SPAWN arena held "+h.what+" "+hex(h.object)+": "+(same?"same object, references "+std::to_string(refs(s,h.object)):std::string("vtable changed (freed or reused)"))+"\n");}
}
namespace detail {
// The titan path the AI reads now (spawners.h, PathMove): the slot's path, its node pointers and their places.
TitanPathNow titanPathNow(const discovery::Sampler& s,mod::ImageBase base){
    TitanPathNow p;uint64_t weak=0,vtable=0,array=0;int32_t n=0;
    if(!s.read(base+game::DSCatcherTitanPath::Slot,&weak,8)){p.why="the titan path slot (image+0x7befe48) is unreadable";return p;}
    if(!weak){p.why="no titan path is registered (image+0x7befe48 is 0)";return p;}
    if(weak<=TitanPathWeak){p.why="the titan path slot reads "+hex(weak);return p;}
    const uint64_t path=weak-TitanPathWeak;
    if(!s.read(path,&vtable,8)||vtable!=base+game::DSCatcherTitanPath::Vtable){p.why="the titan path slot names "+hex(path)+", not a DSCatcherTitanPath";return p;}
    if(!s.read(path+TitanPathNodes,&n,4)||n<1||uint32_t(n)>MaxTitanPathNodes||!s.read(path+TitanPathNodeArray,&array,8)||!array){
        p.why="the titan path "+hex(path)+"'s nodes are unreadable or implausible";return p;}
    for(int32_t i=0;i<n;++i){uint64_t node=0;Vec3 at{};
        if(!s.read(array+8*uint64_t(i),&node,8)||!node||!s.read(node+TitanNodePlace,at.data(),24)||!finite(at)){
            p.why="node "+std::to_string(i)+" of the titan path "+hex(path)+" is unreadable";p.nodes.clear();p.places.clear();return p;}
        p.nodes.push_back(node);p.places.push_back(at);}
    p.path=path;return p;
}
Vec3 plus(const Vec3& a,const Vec3& b){return {a[0]+b[0],a[1]+b[1],a[2]+b[2]};}
bool pathTaken(const FarState& st){
    if(st.borrowed.active&&st.borrowed.path.path)return true;
    for(auto& [key,f]:st.keyed)if(f.path.path)return true;
    return false;
}
// A titan's territory moved from `from` to `to` for a fight at `to`: the titan path moved as the command's path mode
// says when it is this arena's; `m` stays empty when it was not moved (the line says why). Nothing else of the fight
// depends on it.
void movePath(const discovery::Sampler& s,mod::ImageBase base,const Kept& k,const Vec3& from,const Vec3& to,PathMode mode,const FarState& st,const FarApi& api,PathMove& m,const Log& log){
    m=PathMove{};
    if(k.type!=3)return;
    auto no=[&](const std::string& why){log("SPAWN catcherfar: the titan path is not moved: "+why+"\n");};
#ifndef MUTANT_SPAWNERS_PATH_KEEP
    if(mode==PathMode::Keep)return no("path=keep (it stays where the game has it)");
#endif
#ifndef MUTANT_SPAWNERS_HOLD_GLOBAL
    if(mode==PathMode::Hold||mode==PathMode::Route||mode==PathMode::Follow)return no(std::string("path=")+pathName(mode)+" (it stays where the game has it; the titan gets its own path)");
#endif
    if(pathTaken(st))return no("another far fight moved it already");
    const auto p=titanPathNow(s,base);
    if(!p.path)return no(p.why);
    double reach=0;for(auto& at:p.places)reach=std::max(reach,distance(at,from));
#ifndef MUTANT_SPAWNERS_PATH_NEAR
    if(reach>double(k.radius)+TitanPathMargin)return no("path "+hex(p.path)+"'s nodes reach "+std::to_string(int(reach))+" m from the territory's own centre "+text(from)
                                                        +" (radius "+std::to_string(int(k.radius))+"): not this arena's path");
#endif
    const Vec3 by{to[0]-from[0],to[1]-from[1],to[2]-from[2]};
    std::vector<Vec3> placed;for(auto& at:p.places)placed.push_back(plus(at,by));
    std::string how="moved with it by "+text(by);
    m.mode=PathMode::Move;
    if(mode==PathMode::Toward){
        // The template's line (first to last node, flat) turned onto the line from the point to the porter, from
        // TitanPathBehind m behind the point to at least TitanPathBeyond m past him; each node keeps its place along the
        // line and its height above the first node's.
        const Vec3& a=p.places.front();const Vec3& b=p.places.back();
        const double lx=b[0]-a[0],ly=b[1]-a[1],length=std::hypot(lx,ly);
        std::optional<Vec3> porter=api.porter;
#ifdef MUTANT_SPAWNERS_PATH_PORTER
        if(!porter)porter=Vec3{};
#endif
        const double ux=porter?(*porter)[0]-to[0]:0,uy=porter?(*porter)[1]-to[1]:0,away=std::hypot(ux,uy);
        if(!porter)how+=" (path=toward: the porter's place is not readable)";
        else if(away<1)how+=" (path=toward: the porter stands on the point)";
        else if(length<1)how+=" (path=toward: the path's ends are "+std::to_string(length)+" m apart)";
        else{
            double stretch=1;
#ifndef MUTANT_SPAWNERS_PATH_BEYOND
            stretch=std::max(1.0,(TitanPathBehind+away+TitanPathBeyond)/length);
#endif
            const double turn=std::atan2(uy,ux)-std::atan2(ly,lx),c=std::cos(turn),sn=std::sin(turn);
            const Vec3 start{to[0]-TitanPathBehind*ux/away,to[1]-TitanPathBehind*uy/away,to[2]};
            placed.clear();
            for(auto& at:p.places){const double dx=(at[0]-a[0])*stretch,dy=(at[1]-a[1])*stretch;
                placed.push_back(Vec3{start[0]+c*dx-sn*dy,start[1]+sn*dx+c*dy,start[2]+(at[2]-a[2])});}
            m.mode=PathMode::Toward;m.turn=turn*180/3.14159265358979323846;m.stretch=stretch;
            std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
            o<<"laid towards the porter at "<<text(*porter)<<" ("<<away<<" m from the point): turned "<<m.turn<<" deg, stretched x"<<stretch<<", from "<<text(placed.front())
             <<" to "<<text(placed.back())<<" ("<<distance(placed.back(),*porter)<<" m past them)";
            how=o.str();}
    }
#ifndef MUTANT_SPAWNERS_PATH_FOLLOW
    for(size_t i=0;i<p.nodes.size();++i)api.poke(p.nodes[i]+TitanNodePlace,placed[i].data(),24);
#endif
    m.path=p.path;m.nodes=p.nodes;m.original=p.places;m.placed=placed;
    m.by={placed[0][0]-p.places[0][0],placed[0][1]-p.places[0][1],placed[0][2]-p.places[0][2]};
    size_t moved=0;for(size_t i=0;i<p.nodes.size();++i){Vec3 now{};if(s.read(p.nodes[i]+TitanNodePlace,now.data(),24)&&now==placed[i])++moved;}
    log("SPAWN catcherfar: titan path "+hex(p.path)+" ("+std::to_string(p.nodes.size())+" nodes within "+std::to_string(int(reach))+" m of the territory's own centre) "+how
        +": "+std::to_string(moved)+" of "+std::to_string(p.nodes.size())+" read back (its first node now "+text(placed[0])+")\n");
}
// The titan path back where it was, only while it is still the path that was moved and every node is where the move
// put it (a load may have freed it and the slot names another, or nothing).
void pathBack(const discovery::Sampler& s,mod::ImageBase base,const PathMove& m,const FarApi& api,const Log& log){
    if(!m.path)return;
    const auto p=titanPathNow(s,base);
    bool same=p.path==m.path&&p.nodes==m.nodes&&p.places.size()==m.original.size();
    for(size_t i=0;same&&i<p.places.size();++i)same=p.places[i]==m.placed[i];
#ifndef MUTANT_SPAWNERS_PATH_STALE
    if(!same){log("SPAWN catcherfar_drop: the titan path "+hex(m.path)+" is no longer as it was moved ("+(p.path?"slot names "+hex(p.path)+", nodes or places differ":p.why)+"): left alone\n");return;}
#endif
#ifndef MUTANT_SPAWNERS_PATH_BACK
    for(size_t i=0;i<m.nodes.size();++i)api.poke(m.nodes[i]+TitanNodePlace,m.original[i].data(),24);
#endif
    size_t back=0;for(size_t i=0;i<m.nodes.size();++i){Vec3 now{};if(s.read(m.nodes[i]+TitanNodePlace,now.data(),24)&&now==m.original[i])++back;}
    log("SPAWN catcherfar_drop: titan path "+hex(m.path)+" put back: "+std::to_string(back)+" of "+std::to_string(m.nodes.size())+" node(s) read back"+(back==m.nodes.size()?"":" (READ BACK DIFFERS)")+"\n");
}
// The active catcher fight record of that catcher actor: its entity (0 none yet) and type; false when none is active.
bool fightOf(const discovery::Sampler& s,mod::ImageBase base,uint32_t id,uint64_t& entity,uint8_t& type){
    const uint64_t C=get<uint64_t>(s,base+game::DSCatcherManager::Slot);if(!C||(id&game::GameActor::NoActor)==game::GameActor::NoActor)return false;
    const int32_t n=get<int32_t>(s,C+game::DSCatcherManager::RecordCount,-1);const uint64_t records=get<uint64_t>(s,C+game::DSCatcherManager::Records);
    if(n<0||n>int32_t(multiboss::MaxRecords)||(n&&!records))return false;
    for(int32_t i=0;i<n;++i){const uint64_t at=records+game::CatcherRecord::Stride*uint64_t(i);
        if(get<uint8_t>(s,at+game::CatcherRecord::Ended,1)!=0||(get<uint32_t>(s,at+game::CatcherRecord::Id,game::GameActor::NoActor)&game::GameActor::NoActor)!=(id&game::GameActor::NoActor))continue;
        const uint64_t weak=get<uint64_t>(s,at+multiboss::RecordEntity);entity=weak>=game::WeakPtrRTTITarget::Bias?weak-game::WeakPtrRTTITarget::Bias:0;type=get<uint8_t>(s,at+multiboss::RecordType,255);return true;}
    return false;
}
std::vector<std::pair<std::string,Far*>> farFights(FarState& st){
    std::vector<std::pair<std::string,Far*>> out;
    if(st.borrowed.active)out.push_back({"unkeyed",&st.borrowed});
    for(auto& [key,f]:st.keyed)out.push_back({"key "+std::to_string(key),&f});
    return out;
}
uint64_t holdRoute(const HoldApi& api,int block){return api.blocks+HoldBlockSize*uint64_t(block);}
}
int nextRoutePoint(size_t points,int target,int& step,uint8_t mode){
    const int n=int(points);if(n<2)return 0;
    int next=target+step;
    if(mode==1){if(next>=n||next<0){step=-step;next=target+step;}}
    else if(mode==2){if(next>=n)next=n-1;}
#ifndef MUTANT_SPAWNERS_ROUTE_WRAP
    else if(next>=n)next=0;
#endif
    return std::max(0,std::min(n-1,next));
}
std::vector<Vec3> followLine(const Vec3& from,const Vec3& to){
    std::vector<Vec3> line;
    for(uint32_t i=0;i<FollowNodes;++i){const double t=double(i)/double(FollowNodes-1);
#ifndef MUTANT_SPAWNERS_FOLLOW_LINE
        line.push_back({from[0]+(to[0]-from[0])*t,from[1]+(to[1]-from[1])*t,from[2]+(to[2]-from[2])*t});
#else
        line.push_back(from);
#endif
    }
    return line;
}
std::vector<Vec3> holdRing(const Vec3& at,double z){
    std::vector<Vec3> ring;
    for(uint32_t i=0;i<HoldRingNodes;++i){const double a=6.283185307179586*double(i%(HoldRingNodes-1))/double(HoldRingNodes-1);
        ring.push_back({at[0]+HoldRing*std::cos(a),at[1]+HoldRing*std::sin(a),z});}
    return ring;
}
bool holding(const FarState& st){
    if(st.borrowed.active&&st.borrowed.hold.on&&!st.borrowed.hold.gone)return true;
    for(auto& [key,f]:st.keyed)if(f.hold.on&&!f.hold.gone)return true;
    return false;
}
void holdStep(const discovery::Sampler& s,mod::ImageBase base,FarState& state,const HoldApi& api,bool loaded,uint64_t porter,uint64_t now,const Log& log){
    const auto fights=farFights(state);
    for(auto& [who,fp]:fights){
        Far& f=*fp;Hold& h=f.hold;
        if(!h.on||h.gone||now<h.next)continue;
        h.next=now+HoldEveryMs;
        const std::string head="SPAWN hold "+who+" (titan "+hex(f.id)+"): ";
        auto wait=[&](const std::string& why){if(why!=h.waiting)log(head+why+"; waiting\n");h.waiting=why;};
        auto over=[&](const std::string& why){h.gone=true;log(head+why+": the hold is over, nothing is written for it again (its route stays the mod's until no titan links it)\n");};
        if(!loaded||!porter){wait("a load, a Game Over or no porter");continue;}
        const uint64_t C=get<uint64_t>(s,base+game::DSCatcherManager::Slot);
#ifndef MUTANT_SPAWNERS_HOLD_WORLD
        if(state.between||state.worlds!=h.worlds||C!=h.manager||(h.porter&&porter!=h.porter)){over("another world (a load, a Game Over or another porter)");continue;}
        if((f.id&game::GameActor::NoActor)==game::GameActor::NoActor){over("its fight was another world's");continue;}
#endif
        if(!h.porter)h.porter=porter;
        uint64_t entity=0;uint8_t type=255;
        const bool active=fightOf(s,base,f.id,entity,type);
#ifndef MUTANT_SPAWNERS_HOLD_RECORD
        if(!active){over("no active fight record of it (it ended)");continue;}
        if(type!=3){over("its fight record is not a titan's (type "+std::to_string(type)+")");continue;}
#endif
        if(!entity){wait("its fight record has no entity yet");continue;}
        const auto helper=multiboss::moveHelper(s,entity);
        if(!helper.helper){wait("entity "+hex(entity)+": "+helper.why);continue;}
        Vec3 place{};
        if(!s.read(entity+multiboss::EntityPlace,place.data(),24)||!std::isfinite(place[0])||!std::isfinite(place[1])||!std::isfinite(place[2])){wait("entity "+hex(entity)+"'s place is not readable");continue;}
        if(h.block<0){
            // A route nobody else holds and no titan links (its list head 0): only then is it laid.
            for(int i=0;i<int(HoldBlocks)&&h.block<0;++i){
                bool taken=false;for(auto& [w2,g]:fights)taken=taken||(g!=fp&&g->hold.block==i);
                if(taken)continue;
#ifndef MUTANT_SPAWNERS_HOLD_FREE
                if(get<uint64_t>(s,holdRoute(api,i)+HoldHead,1)!=0)continue;
#endif
                h.block=i;}
            if(h.block<0){wait("no free route (every one is held or still linked by a titan)");continue;}
            const uint64_t R=holdRoute(api,h.block);
            std::vector<uint8_t> route(HoldBlockSize,0);
            auto put=[&](uint64_t at,const void* v,size_t n){std::memcpy(route.data()+at,v,n);};
            // Its nodes: the drawn route (path=route), the line to the porter (path=follow), else the ring (path=hold).
            Vec3 porterAt{};const bool porterKnown=s.read(porter+multiboss::EntityPlace,porterAt.data(),24);
            // route: the ring around the route point nearest the titan first (the patrol starts there).
            if(!h.route.empty()&&h.target<0){size_t best=0;for(size_t i=1;i<h.route.size();++i)if(std::hypot(h.route[i][0]-place[0],h.route[i][1]-place[1])<std::hypot(h.route[best][0]-place[0],h.route[best][1]-place[1]))best=i;h.target=int(best);}
            const auto nodes=!h.route.empty()?holdRing(h.route[size_t(h.target)],h.route[size_t(h.target)][2]):h.follow?followLine(place,porterKnown?porterAt:place):holdRing(f.at,place[2]);
            const uint32_t n=uint32_t(std::min<size_t>(nodes.size(),RouteNodesMax));
            const int32_t count=int32_t(n);const uint64_t array=R+HoldArray;put(TitanPathNodes,&count,4);put(TitanPathNodeArray,&array,8);
            for(uint32_t i=0;i<n;++i){const uint64_t node=R+HoldNodes+HoldNodeSize*i;put(HoldArray+8*i,&node,8);put(HoldNodes+HoldNodeSize*i+TitanNodePlace,nodes[i].data(),24);}
            api.poke(R,route.data(),route.size());h.z=place[2];h.laid=true;h.nodes=n;h.relay=now+FollowEveryMs;
            log(head+"route "+std::to_string(h.block)+" at "+hex(R)+" laid: "+std::to_string(n)+" nodes, "
                +(!h.route.empty()?"a ring at route point "+std::to_string(h.target)+" of "+std::to_string(h.route.size())+" ("+text(h.route[size_t(h.target)])+"), the patrol's first":h.follow?"a line from the titan to the porter":"a ring of "+std::to_string(int(HoldRing))+" m around "+text({f.at[0],f.at[1],place[2]}))+"\n");}
        const uint64_t R=holdRoute(api,h.block),target=R+TitanPathWeak;
        if(!h.route.empty()&&h.target>=0){   // path=route: arrived at its route point: the ring moved to the next one
            const Vec3& at=h.route[size_t(h.target)];
#ifndef MUTANT_SPAWNERS_ROUTE_STAY
            if(std::hypot(at[0]-place[0],at[1]-place[1])<=RouteArriveM){
                const int from=h.target;h.target=nextRoutePoint(h.route.size(),h.target,h.step,h.routeMode);
                if(h.target!=from){const Vec3& to=h.route[size_t(h.target)];const auto ring=holdRing(to,to[2]);
                    for(uint32_t i=0;i<h.nodes&&i<ring.size();++i)api.poke(R+HoldNodes+HoldNodeSize*i+TitanNodePlace,ring[i].data(),24);
                    log(head+"at route point "+std::to_string(from)+": heading for point "+std::to_string(h.target)+" of "+std::to_string(h.route.size())+" at "+text(to)+"\n");}}
#endif
        }
        if(h.follow&&now>=h.relay){   // path=follow: the line laid again from the titan to the porter
            h.relay=now+FollowEveryMs;Vec3 porterAt{};
            if(s.read(porter+multiboss::EntityPlace,porterAt.data(),24)&&std::isfinite(porterAt[0])){
                const auto line=followLine(place,porterAt);
                for(uint32_t i=0;i<h.nodes&&i<line.size();++i)api.poke(R+HoldNodes+HoldNodeSize*i+TitanNodePlace,line[i].data(),24);}}
        if(h.route.empty()&&!h.follow&&std::fabs(place[2]-h.z)>HoldFollowZ){   // the ring at the titan's height: the leash stays a horizontal one
            for(uint32_t i=0;i<HoldRingNodes;++i)api.poke(R+HoldNodes+HoldNodeSize*i+TitanNodePlace+16,&place[2],8);
            h.z=place[2];}
        if(helper.path==R){h.waiting.clear();continue;}
#ifdef MUTANT_SPAWNERS_HOLD_AGAIN
        if(h.links)continue;
#endif
        api.weakSet(helper.helper+multiboss::HelperPath,target);
        ++h.links;h.helper=helper.helper;h.waiting.clear();
        const uint64_t named=get<uint64_t>(s,helper.helper+multiboss::HelperPath),linked=get<uint64_t>(s,R+HoldHead);
        const double away=std::hypot(place[0]-f.at[0],place[1]-f.at[1]);
        std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
        o<<head<<"entity "<<hex(entity)<<" move helper "<<hex(helper.helper)<<": its path reference set from "<<(helper.path?hex(helper.path):std::string("none"))
         <<" to its own route "<<hex(R)<<(named==target&&linked?" (read back, linked)":" (READ BACK DIFFERS)")<<", link "<<h.links<<"; the titan is "<<away<<" m from its point\n";
        log(o.str());}
}
std::string holdText(const discovery::Sampler& s,mod::ImageBase base,const FarState& state,const HoldApi& api){
    std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
    auto line=[&](const std::string& who,const Far& f){
        const Hold& h=f.hold;if(!h.on)return;
        o<<"MULTIBOSS mod hold "<<who<<" titan "<<hex(f.id)<<" point "<<text(f.at);
        if(h.block>=0)o<<" route "<<h.block<<" "<<hex(holdRoute(api,h.block))<<" linked "<<(get<uint64_t>(s,holdRoute(api,h.block)+HoldHead)?"yes":"no");
        else o<<" no route yet";
        o<<" set "<<h.links<<" time(s)"<<(h.gone?" (over)":"");
        uint64_t entity=0;uint8_t type=255;Vec3 place{};
        if(!h.gone&&fightOf(s,base,f.id,entity,type)&&entity&&s.read(entity+multiboss::EntityPlace,place.data(),24)){
            const auto m=multiboss::moveHelper(s,entity);
            o<<"; titan at "<<text(place)<<" "<<std::hypot(place[0]-f.at[0],place[1]-f.at[1])<<" m from its point, move helper "
             <<(m.helper?hex(m.helper)+" path "+hex(m.path)+(h.block>=0&&m.path==holdRoute(api,h.block)?" (its own)":" (not its own)"):"not found ("+m.why+")");}
        else if(!h.waiting.empty())o<<"; "<<h.waiting;
        o<<"\n";};
    if(state.borrowed.active)line("unkeyed",state.borrowed);
    for(auto& [key,f]:state.keyed)line("key "+std::to_string(key),f);
    return o.str();
}
CatcherResult catcherFar(const discovery::Sampler& s,mod::ImageBase base,const Command& c,const CatcherApi& api,const FarApi& farApi,FarState& state,const Log& log){
    CatcherResult r;auto refuse=[&](const std::string& why){r.refused=why;log("SPAWN catcherfar refused: "+why+"\n");return r;};
    if(c.verb!=Verb::CatcherFar)return refuse("not a far request");
    if(!c.hasAt||!finite(c.at))return refuse("no point");
    if(!get<uint64_t>(s,base+game::DSCatcherManager::Slot))return refuse("no catcher manager (not in the world)");
#ifndef MUTANT_SPAWNERS_FAR_BUSY
    if(!c.keyed&&state.borrowed.active)return refuse("a far fight's territory is still borrowed (catcherfar_drop first)");
    if(!c.keyed&&!state.keyed.empty())return refuse("keyed far fights borrow territories (catcherfar_drop 0 K first)");
    if(c.keyed&&state.keyed.count(c.trap))return refuse("key "+std::to_string(c.trap)+" already borrows a territory (catcherfar_drop 0 "+std::to_string(c.trap)+" first)");
#endif
    log("SPAWN catcherfar at "+text(c.at)+" type "+typeName(c.type)+(c.keyed?" key "+std::to_string(c.trap):std::string())+": guards\n");
#ifndef MUTANT_SPAWNERS_RUNNING
    if(!c.keyed&&api.running())return refuse("a catcher fight already runs (0x2a15050)");
#endif
#ifndef MUTANT_SPAWNERS_CLEARED
    if(api.cleared(c.at))return refuse("the point is inside a cleared sphere (0x2a158e0)");
#endif
    const Kept* k=nullptr;std::string reasons;
    for(auto& x:state.kept){
        if(c.type!=AnyType&&x.type!=int(c.type))continue;
        const std::string why=intact(s,base,x);
        if(why.empty()){k=&x;break;}
        reasons+="; "+keptText(x)+": "+why;}
    if(!k)return refuse("no intact kept territory of type "+std::string(typeName(c.type))+(state.kept.empty()?" (catcherkeep one in a BT area or a replay arena first)":reasons));
    r.territory=k->territory;
    Far f;f.territory=k->territory;f.at=c.at;
    auto keep=[&](const Far& x){if(c.keyed)state.keyed[c.trap]=x;else state.borrowed=x;};
    std::vector<uint32_t> before;   // keyed: the fights active before the request
    if(c.keyed){
        std::vector<uint64_t> held;for(auto& t:readTerritories(s,base,readUnits(s,base)))held.push_back(t.address);
        for(auto& x:state.kept)held.push_back(x.territory);
#ifndef MUTANT_SPAWNERS_KEYED_ROOM
        if(auto no=room(s,c,uint8_t(k->type>=0&&k->type<=4?k->type:AnyType),held,log);!no.empty())return refuse("no fight beside the others: "+no);
#endif
        before=readFight(s,base).ids;
        // A territory another far fight borrows is shared: never moved again, listed or put back for this one.
        if(state.borrowed.active&&state.borrowed.territory==k->territory)f.shared=true;
        for(auto& [key,x]:state.keyed)if(!x.shared&&x.territory==k->territory)f.shared=true;
        if(f.shared&&k->arenaReleased)return refuse("the held-arena route makes one fight per territory (its idle pool is checked before the request)");}
    // Listed again the game's way when its file is gone (the handler also makes the catcher unit from the resource).
    if(!f.shared&&!listings(s,base,k->territory)){
        log("SPAWN territory "+keptText(*k)+" is not listed: listing it as its file's load would (0x2a1cc50)\n");
        farApi.list(k->territory);f.listedHere=true;}
    auto unlist=[&]{
        if(!f.listedHere)return;
#ifndef MUTANT_SPAWNERS_UNLIST_GUARD
        if(!listings(s,base,k->territory)){log("SPAWN territory no longer listed: not unlisted again\n");return;}
#endif
#ifndef MUTANT_SPAWNERS_FAR_UNLIST
        farApi.unlist(k->territory);
#endif
        log("SPAWN territory unlisted (0x2a270c0): listed "+std::to_string(listings(s,base,k->territory))+"\n");};
    const uint32_t listed=listings(s,base,k->territory);const int64_t free=unitFree(s,base,*k);
    log("SPAWN territory listed "+std::to_string(listed)+", its catcher unit "+(free<0?std::string("not loaded"):"loaded, free "+std::to_string(free))+"\n");
    if(!listed||free<=0){unlist();return refuse(!listed?"the catcher manager did not list it":free<0?"no catcher unit from its resource (0x22facd0 made none)":"its catcher unit has no free actor");}
    // The game's pick (0x29fb820) reads the scene record of every listed territory around the point when T+0x1e0 is null.
    const uint64_t scene=get<uint64_t>(s,k->territory+game::DSCatcherTerritoryLocator::Scene);
    log("SPAWN territory scene record (T+0x1e0) "+sceneText(s,base,scene)+"\n");
    auto clearStandIn=[&]{if(f.standIn){const uint64_t none=0;farApi.poke(k->territory+game::DSCatcherTerritoryLocator::Scene,&none,8);f.standIn=false;
        log("SPAWN territory scene record back to null\n");}};
#ifndef MUTANT_SPAWNERS_FAR_SCENE
    if(!scene){
        // sf4: a titan (3) or whale (2) territory away from its arena started a fight, then the game crashed in its own
        // code: the titan's damage component (DSCatcherTitanDamageComponent, MsgDsNotify 0x2a301f0 -> 0x29be0f0 reading a
        // null difficulty-parameter resource at +0x48) and the whale's strand-object controller (MsgEntityUpdate 0x2ac6880
        // reading +0x2c of a null resource at *(component+0xd8)+0x28). Their entity data comes from the arena's file, gone
        // here. Refused unless S is 2 (lab: try anyway).
#ifndef MUTANT_SPAWNERS_FAR_BOSS
        if((k->type==2||k->type==3)&&c.mode!=2){unlist();return refuse(std::string("a ")+typeName(k->type)+" away from its arena: its entity data went with the arena's file "
                                             "(live sf4: the game crashed in the "+(k->type==3?"titan's damage component":"whale's strand-object controller")+" after the fight began); catcherfar X Y Z T 2 tries anyway");}
#endif
        if(c.mode==0){unlist();return refuse("the territory's scene record (T+0x1e0) is null (its BT area is gone) and the game's pick 0x29fb820 would read it "
                                             "(live sf1: crash at 0x29fb885); catcherfar X Y Z T 1 sets a stand-in record while it is listed");}
#ifndef MUTANT_SPAWNERS_FAR_STANDIN
        // One stand-in record at a time (FarApi::standIn): another far fight's territory may still point at it.
        bool taken=state.borrowed.active&&state.borrowed.standIn;for(auto& [key,x]:state.keyed)taken=taken||x.standIn;
        if(taken){unlist();return refuse("the one stand-in scene record is another far fight's (catcherfar_drop it first)");}
#endif
        const uint64_t record=farApi.standIn(c.at,k->radius);
        if(!record){unlist();return refuse("no stand-in scene record");}
        farApi.poke(k->territory+game::DSCatcherTerritoryLocator::Scene,&record,8);f.standIn=true;
        log("SPAWN territory scene record set to a stand-in "+sceneText(s,base,record)+" while it is listed\n");}
#endif
    // ak2: a whale or titan fights only with its body data loaded (arenarestore re-streams it; sf4 crashed without it).
#ifndef MUTANT_SPAWNERS_FAR_BODY
    if((k->type==2||k->type==3)&&c.mode!=2&&!bodyLoaded(s,base,k->resource)){unlist();clearStandIn();
        return refuse(std::string("the ")+typeName(k->type)+"'s body data is not loaded (its unit resource's link R+0x38): arenarestore and wait for it, or S 2 (lab)");}
#endif
    // re3: a titan made on a territory that names no parameter resource gets a null actor+0xf0 and the game crashes on
    // its first update; the whale's controller reads the territory's own. Nothing is requested without it (also S 2).
    const bool boss=k->type==2||k->type==3;
    const uint64_t heldParameter=boss&&heldNow(s,base,state,k->parameter)?k->parameter:0;
    if(boss){
        const uint64_t named=territoryParameter(s,k->territory,k->resource);const std::string gap=parameterGap(s,k->territory,k->resource,k->type);
        log("SPAWN catcherfar: "+std::string(typeName(k->type))+" parameter resource: the territory names "+hex(named)+" (T+0x88 "+hex(get<uint64_t>(s,k->territory+game::DSCatcherTerritoryLocator::Param))
            +", R+0x60 "+hex(get<uint64_t>(s,k->resource+game::BtUnitResource::Param))+"), arenakeep holds "+hex(heldParameter)+"\n");
#ifndef MUTANT_SPAWNERS_FAR_PARAMETER
        if(!gap.empty()&&!(k->type==3&&heldParameter&&!named)){unlist();clearStandIn();return refuse(gap+(k->parameter?"; arenarestore sets the held one again":"; arenakeep 1 in its arena holds it"));}
#endif
#ifndef MUTANT_SPAWNERS_FAR_LINKS
        if(heldParameter)for(auto& l:k->links){uint64_t now=0;
            if(l.owner!=ParamLink::InParameter||(s.read(l.slot,&now,8)&&now==l.object&&heldNow(s,base,state,l.object)))continue;
            unlist();clearStandIn();
            return refuse(std::string("the held parameter resource lost its ")+slotName(*k,l)+" (now "+hex(now)+", "+hex(l.object)+" in the arena): the game reads it; arenarestore sets it again");}
#endif
    }
    // The held-arena route must create a new live actor from a restored, idle pool. A stale fight/pool is never reused.
    if(k->arenaReleased){
        const auto pool=bossPool(s,base,*k);
#ifndef MUTANT_SPAWNERS_FAR_RELEASED
        bool heldScene=false;
        for(auto& h:state.arena)if(h.object==k->scene&&rvaOf(s,base,h.object)==h.vtable&&refs(s,h.object))heldScene=true;
        if(!pool||!pool->live.empty()||!farApi.findActor||!bodyLoaded(s,base,k->resource)||scene!=k->scene||!heldScene){
            unlist();clearStandIn();return refuse("released boss needs a readable idle unit, its held scene and loaded body data before recreation (S 2 cannot bypass)");}
#endif
        log("SPAWN catcherfar: released boss, restored unit "+hex(pool?pool->unit:0)+", requesting a fresh actor (0x29fafb0)\n");
    }
    s.read(k->territory+game::DSCatcherTerritoryLocator::Centre,f.original.data(),24);
    bool move=!f.shared;
#ifdef MUTANT_SPAWNERS_FAR_SHARED_MOVE
    move=true;
#endif
    r.original=f.original;r.moved=move;
    auto restore=[&]{
        if(!move)return;
        pathBack(s,base,f.path,farApi,log);f.path=PathMove{};
#ifndef MUTANT_SPAWNERS_FAR_RESTORE
        farApi.poke(k->territory+game::DSCatcherTerritoryLocator::Centre,f.original.data(),24);
#endif
        Vec3 now{};r.restored=s.read(k->territory+game::DSCatcherTerritoryLocator::Centre,now.data(),24)&&now==f.original;
        log(std::string("SPAWN territory centre put back to ")+text(f.original)+(r.restored?"":" (READ BACK DIFFERS)")+"\n");};
    if(!move){
        // The research's rule 7: the other fight's spawn point and area are around the moved centre; this one's point
        // must lie inside the territory as it is.
        if(distance(c.at,f.original)>double(k->radius)){clearStandIn();
            return refuse("the territory is shared with another far fight and never moved again: the point is "+std::to_string(int(distance(c.at,f.original)))
                          +" m from its centre "+text(f.original)+", outside its radius "+std::to_string(int(k->radius)));}
        log("SPAWN catcherfar: territory "+keptText(*k)+" is shared with another far fight: not moved (its centre stays at "+text(f.original)+")\n");}
    else{
    log("SPAWN moving territory "+keptText(*k)+" from "+text(f.original)+" to "+text(c.at)+" for the fight\n");
    farApi.poke(k->territory+game::DSCatcherTerritoryLocator::Centre,c.at.data(),24);
    movePath(s,base,*k,f.original,c.at,c.path,state,farApi,f.path,log);}
    // A catcher spawn point at the point while the game checks and makes the catcher, then taken out again.
    bool pointIn=false;
    auto dropPoint=[&]{
#ifndef MUTANT_SPAWNERS_FAR_POINT
        if(pointIn){farApi.removePoint();pointIn=false;}
#endif
    };
    // Unlisted before its stand-in goes: while listed its record is never null.
    auto undo=[&]{dropPoint();restore();unlist();clearStandIn();};
    bool usable=false;
    try{farApi.addPoint(c.at);pointIn=true;usable=api.usable(k->territory);}catch(...){undo();throw;}
    if(!usable){undo();return refuse("the game's territory check (0x2a15c00) refuses it at the point even with a spawn point there: a crater on it, or the place not streamed");}
    const uint8_t type=uint8_t(k->type>=0&&k->type<=4?k->type:AnyType);
    try{r.id=api.request(c.at,type);}catch(...){undo();throw;}
    dropPoint();
    const Fight fight=readFight(s,base);r.picked=fight.picked;
    log(std::string("SPAWN the game's request picked territory ")+(fight.picked==k->territory?"the kept one":fight.picked?hex(fight.picked)+" (not the kept one)":"none")+"\n");
    bool own=true;
#ifndef MUTANT_SPAWNERS_KEYED_RECORD
    if(c.keyed)own=has(fight.ids,r.id)&&!has(before,r.id);
#endif
    if((r.id&game::GameActor::NoActor)==game::GameActor::NoActor||fight.picked!=k->territory||!fight.active||!own){
        log("SPAWN no fight: the request made no catcher (id "+hex(r.id&game::GameActor::NoActor)+", "+std::to_string(fight.active)+" active record(s))\n");
        r.id=game::GameActor::NoActor;r.refused="the game's request made no catcher fight";restore();unlist();clearStandIn();return r;}
    if(k->arenaReleased){
        const auto pool=bossPool(s,base,*k);
        const uint32_t id=r.id&game::GameActor::NoActor;
        const uint64_t actor=farApi.findActor?farApi.findActor(id):0;
        const bool created=pool&&pool->live.size()==1&&pool->live[0]==id&&actor&&
            pool->actors[(id&0x1fff)-pool->first]==actor;
#ifndef MUTANT_SPAWNERS_FAR_RECREATE
        if(!created){
            // A request can already have side effects: keep the territory/data borrowed for ordinary end/drop cleanup.
            f.active=true;f.id=id;keep(f);
            return refuse("boss request returned without a verified new live actor; territory retained for catcherat_end/catcherfar_drop");}
#endif
        log("SPAWN catcherfar recreated boss: actor id "+hex(id)+", actor "+hex(actor)+", unit live "+std::to_string(pool?pool->live.size():0)+"\n");
    }
    if(boss&&farApi.findActor){
        // Still inside the command, so before the game's next update of the new actor (its activation 0x22f6e90 hands
        // actor+0xf0 on unchecked): the parameter resource must be there.
        const uint32_t id=r.id&game::GameActor::NoActor;const uint64_t actor=farApi.findActor(id);uint64_t parameter=0;
        bool known=actor&&s.read(actor+ActorParameter,&parameter,8);
        log("SPAWN catcherfar: new "+std::string(typeName(k->type))+" actor "+hex(actor)+" parameter resource (actor+0xf0) "+(known?hex(parameter):std::string("not readable"))+"\n");
        // Null, and the territory names none: what the game stored on this boss's actor in its arena is the held P.
        if(known&&!parameter&&k->type==3&&heldParameter&&!territoryParameter(s,k->territory,k->resource)){
#ifndef MUTANT_SPAWNERS_FAR_SET
            farApi.poke(actor+ActorParameter,&heldParameter,8);
#endif
            known=s.read(actor+ActorParameter,&parameter,8);
            log("SPAWN catcherfar: the game left actor+0xf0 null: set to the held parameter resource "+hex(heldParameter)+", reads "+(known?hex(parameter):std::string("not readable"))+"\n");}
#ifndef MUTANT_SPAWNERS_FAR_ACTOR
        if(!known||!parameter){
            const bool released=actor&&farApi.releaseActor&&farApi.releaseActor(id);
            const uint64_t still=farApi.findActor(id);
            log("SPAWN catcherfar: the new actor has no valid parameter resource: released at once (0x22fbd10) returned "+std::to_string(released)+", id resolves now to "+hex(still)+"\n");
            // The request's fight record and listing are the game's: the territory stays borrowed for the ordinary cleanup.
            f.active=true;f.id=id;keep(f);r.id=game::GameActor::NoActor;
            return refuse(std::string("the new ")+typeName(k->type)+" actor has no parameter resource (actor+0xf0) and none could be set; the actor was "
                          +(released&&!still?"released":"NOT verified released")+"; territory retained for catcherfar_drop");}
#endif
    }
    api.mark(r.id&game::GameActor::NoActor);
    f.active=true;f.id=r.id&game::GameActor::NoActor;
    if((c.path==PathMode::Hold||c.path==PathMode::Route||c.path==PathMode::Follow)&&k->type==3){
        // path=hold|route|follow: this fight's titan gets its own path once its entity is made (holdStep), in this world only.
        f.hold.on=true;f.hold.worlds=state.worlds;f.hold.manager=get<uint64_t>(s,base+game::DSCatcherManager::Slot);
        if(c.path==PathMode::Route){f.hold.route=c.route;f.hold.routeMode=c.routeMode;}
        f.hold.follow=c.path==PathMode::Follow;
        log("SPAWN catcherfar: path="+std::string(pathName(c.path))+": titan "+hex(f.id)+" gets its own path, "
            +(c.path==PathMode::Route?"the drawn route of "+std::to_string(c.route.size())+" points":c.path==PathMode::Follow?"a line to the porter laid again every "+std::to_string(FollowEveryMs/1000)+" s":"a ring of "+std::to_string(int(HoldRing))+" m around "+text(c.at))
            +", once its entity and move helper exist (holdStep)\n");}
    keep(f);
    std::ostringstream o;o<<"SPAWN far catcher fight started: actor id "<<hex(r.id&game::GameActor::NoActor)<<", "<<fight.active<<" active record(s), the territory stays at the point until catcherfar_drop";
    if(uint64_t actor=actorOf(s,base,r.id&game::GameActor::NoActor)){Vec3 p{};if(s.read(actor+game::GameActor::Place,p.data(),24))o<<", catcher at "<<text(p)<<", "<<int(distance(p,c.at))<<" m from the point";}
    else o<<", the actor is not readable yet";
    log(o.str()+"\n");
    return r;
}
namespace detail {
// A borrowed territory back: its own centre, unlisted when catcherfar listed it (and it is still listed), the stand-in
// record null again.
void putBack(const discovery::Sampler& s,mod::ImageBase base,const FarApi& farApi,const Far& f,const Log& log){
    pathBack(s,base,f.path,farApi,log);
    Vec3 now{};farApi.poke(f.territory+game::DSCatcherTerritoryLocator::Centre,f.original.data(),24);
    const bool back=s.read(f.territory+game::DSCatcherTerritoryLocator::Centre,now.data(),24)&&now==f.original;
    log("SPAWN catcherfar_drop: territory "+hex(f.territory)+" centre put back to "+text(f.original)+(back?"":" (READ BACK DIFFERS)")+"\n");
    bool listedNow=true;
#ifndef MUTANT_SPAWNERS_UNLIST_GUARD
    listedNow=listings(s,base,f.territory)!=0;
#endif
    if(f.listedHere&&!listedNow)log("SPAWN catcherfar_drop: no longer listed: not unlisted again\n");
    if(f.listedHere&&listedNow){
#ifndef MUTANT_SPAWNERS_FAR_UNLIST
        farApi.unlist(f.territory);
#endif
        log("SPAWN catcherfar_drop: unlisted (0x2a270c0), listed now "+std::to_string(listings(s,base,f.territory))+"\n");}
    if(f.standIn){const uint64_t none=0;farApi.poke(f.territory+game::DSCatcherTerritoryLocator::Scene,&none,8);log("SPAWN catcherfar_drop: scene record back to null\n");}
}
// catcherfar_drop [0|1] K: one keyed far fight's territory.
bool keyedDrop(const discovery::Sampler& s,mod::ImageBase base,const Command& c,const FarApi& farApi,FarState& state,const Log& log){
    const std::string head="SPAWN catcherfar_drop "+std::to_string(c.mode)+" "+std::to_string(c.trap);
    auto refuse=[&](const std::string& why){log(head+" refused: "+why+"; nothing written\n");return false;};
    auto it=state.keyed.find(c.trap);
    if(it==state.keyed.end())log(head+": no far fight's territory borrowed under that key\n");
    else{
        const Far& f=it->second;const auto census=multiboss::read(s);
#ifndef MUTANT_SPAWNERS_DROP_BUSY
        if(auto no=multiboss::territoryBusy(census,f.territory);!no.empty())return refuse(no+" (catcherat_end 2 or 7 ID, then wait for the record to go)");
#endif
        if(!f.shared){
#ifndef MUTANT_SPAWNERS_DROP_SHARED
            for(auto& [key,x]:state.keyed)if(key!=c.trap&&x.shared&&x.territory==f.territory)
                return refuse("keyed fight "+std::to_string(key)+" shares the territory (catcherfar_drop 0 "+std::to_string(key)+" first)");
#endif
#ifndef MUTANT_SPAWNERS_DROP_FIRST
            if(auto no=multiboss::firstData(census,multiboss::parameterOf(s,f.territory));!no.empty())return refuse(no);
#endif
            putBack(s,base,farApi,f,log);}
        else log(head+": the territory was shared with another far fight: nothing of it to put back\n");
        state.keyed.erase(it);}
    if(c.mode!=1)return true;
    if(state.borrowed.active||!state.keyed.empty())return refuse("1 gives back every kept reference: other far fights still borrow territories");
    size_t held=0;giveBack(s,base,state,farApi,AnyType,log,&held);
    return held==0;
}
}
bool catcherFarDrop(const discovery::Sampler& s,mod::ImageBase base,const Command& c,const FarApi& farApi,FarState& state,const Log& log){
#ifndef MUTANT_SPAWNERS_DROP_RESTORED
    // arenarestore's listing lives on the kept reference: giving it back first would leave a freed territory listed.
    if(c.mode==1&&!state.restored.empty()){log("SPAWN catcherfar_drop 1 refused: arenarestore has "+std::to_string(state.restored.size())+" territory(ies) listed (arenadrop first)\n");return false;}
#endif
    if(c.keyed)return keyedDrop(s,base,c,farApi,state,log);
    if(state.borrowed.active){
        Far& f=state.borrowed;
#ifndef MUTANT_SPAWNERS_FAR_FIGHT
        if(readFight(s,base).active){log("SPAWN catcherfar_drop refused: a catcher fight still runs (catcherat_end 1 or 101, then wait for it to end; a boss that does not leave: catcherat_end 7)\n");return false;}
#endif
        // The centre back, then unlisted the game's way when catcherfar listed it.
        putBack(s,base,farApi,f,log);
        state.borrowed=Far{};}
    else log("SPAWN catcherfar_drop: no far fight's territory borrowed\n");
    if(c.mode==1){
        if(!state.keyed.empty()){log("SPAWN catcherfar_drop 1: keyed far fights still borrow territories: the kept references stay (catcherfar_drop 1 K)\n");return false;}
        size_t held=0;giveBack(s,base,state,farApi,AnyType,log,&held);return held==0;}
    return true;
}
uint64_t ghostResource(const discovery::Sampler& s,mod::ImageBase base,std::string& why,uint32_t* live){
    uint64_t found=0;size_t n=0;
    for(const auto& u:readUnits(s,base)){
        if(u.vtable!=game::DSCatcherGameActorUnit::Vtable||!u.resource||get<uint8_t>(s,u.resource+game::BtUnitResource::CatcherType,0xff)!=GhostType)continue;
        ++n;found=u.resource;if(live)*live=u.live;}
#ifndef MUTANT_SPAWNERS_GHOST_ONE
    if(n!=1){why=std::to_string(n)+" catcher unit(s) of type 4 (the ghost's) are loaded, not one";return 0;}
#else
    if(!n){why="none";return 0;}
#endif
    if(!bodyData(s,found)){why="the ghost unit's body data is not loaded";return 0;}
    if(!get<uint64_t>(s,found+game::BtUnitResource::Param)){why="the ghost resource has no parameter (R+0x60)";return 0;}
    return found;
}
std::vector<uint8_t> emptyPathStub(uint64_t target){
    std::vector<uint8_t> b={
        0x83,0xb9,0x90,0x00,0x00,0x00,0x00,                 // cmp dword [rcx+0x90],0
        0x0f,0x85,0x21,0x00,0x00,0x00,                      // jne +0x21 (the jump to the original)
        0x48,0x8b,0x44,0x24,0x28,                           // mov rax,[rsp+0x28] (the fifth argument)
        0x48,0x85,0xc0,                                     // test rax,rax
        0x74,0x06,                                          // je +6
        0xc7,0x00,0x00,0x00,0x00,0x00,                      // mov dword [rax],0
        0xc5,0xf8,0x57,0xc0,                                // vxorps xmm0,xmm0,xmm0
        0xc5,0xf8,0x11,0x02,                                // vmovups [rdx],xmm0
        0xc4,0xc1,0x78,0x11,0x01,                           // vmovups [r9],xmm0
        0x48,0x89,0xd0,                                     // mov rax,rdx
        0xc3,                                               // ret
        0xff,0x25,0x00,0x00,0x00,0x00};                     // jmp [rip+0] -> target
#ifdef MUTANT_SPAWNERS_PATH_GUARD
    b[2]=0x98;   // the mutant: tests the points' pointer's low word instead of the count
#endif
    for(int i=0;i<8;++i)b.push_back(uint8_t(target>>(8*i)));
    return b;
}
namespace detail{const codepins::Table& emptyPathTable(){
    // The emitter's path sampler (the Xbox build's own function begins differently but takes the same four arguments, the point
    // count at +0x90, the points at +0x98 and the fifth on the stack as the stub reads them).
    #ifndef MUTANT_SPAWNERS_PIN_STEAM_BYTES
    static const codepins::Table t={
        {"emitter path sampler",PathSample,{0x40,0x53,0x44,0x8b,0x91,0x90,0x00,0x00,0x00,0x45,0x33,0xc0,0x41,0xff,0xca,0x48},
         {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x10,0x44}}}},
    };
#else
    static const codepins::Table t={{"emitter path sampler",PathSample,{0x40,0x53,0x44,0x8b,0x91,0x90,0x00,0x00,0x00,0x45,0x33,0xc0,0x41,0xff,0xca,0x48}}};
#endif
    return t;}}
std::string emptyPathPins(const discovery::Sampler& s){
    // The call's target is checked where it goes: the call's displacement differs on every build.
    if(auto why=codepins::direct(s,"emitter path call",PathSampleCall,0xe8,PathSample);!why.empty())return "the emitter path call 0x32d51a3 differs from the pinned image";
    if(!compareAll(s,emptyPathTable()).empty())return "the emitter path sampler 0x32d5440 differs from the pinned image";
    return {};
}
#ifdef _WIN32
std::string installEmptyPathGuard(const discovery::Sampler& s){
    static bool done=false;if(done)return {};
    if(auto no=emptyPathPins(s);!no.empty())return no;
    // The stub in an executable piece within 2 GB of the call site (codepatch's arena, above the image), then the call's
    // displacement to it: four bytes, one store.
    uint8_t* stub=codepatch::arena().put(emptyPathStub(s.base+PathSample));
    if(!stub)return "no executable page near the image";
    const auto rel=codepatch::rel32(s.base+PathSampleCall+5,reinterpret_cast<uint64_t>(stub));
    if(!rel)return "the stub is out of reach";
    static codepatch::Group group("spawners empty path guard");
    if(std::string why;!group.apply({codepatch::code("path sample call",s.base+PathSampleCall+1,codepatch::bytesOf(*rel))},why))return why;
    done=true;return {};
}
#else
std::string installEmptyPathGuard(const discovery::Sampler&){return "the emitter path guard needs the game (Windows)";}
#endif
bool ghostKeep(const discovery::Sampler& s,mod::ImageBase base,FarState& state,const FarApi& api,const Log& log){
    auto refuse=[&](const std::string& why){log("SPAWN ghostkeep refused: "+why+"; nothing written\n");return false;};
    for(auto& k:state.kept)if(k.copy){log("SPAWN ghostkeep: the ghost territory "+hex(k.territory)+" is kept already\n");return true;}
    if(state.kept.size()>=MaxKept)return refuse(std::to_string(MaxKept)+" kept already (catcherfar_drop 1 gives them back)");
    const Kept* src=nullptr;
    for(auto& k:state.kept)if(!k.copy&&(k.type==0||k.type==1)&&intact(s,base,k).empty()){src=&k;break;}
    if(!src)return refuse("no intact kept octopus or quad territory to copy (arenaload octopus template, arenaloaded, catcherkeep 0 first)");
    std::string why;uint32_t live=0;const uint64_t R=ghostResource(s,base,why,&live);
    if(!R)return refuse(why);
#ifndef MUTANT_SPAWNERS_GHOST_LIVE
    if(live)return refuse("the ghost unit has a live actor (a ghost fight of the game's runs)");
#endif
    if(!api.allocate||!api.poke||!api.addRef||!api.freeCopy)return refuse("no adapter for mod memory");
    std::array<uint8_t,CopyBytes> bytes{};
    if(!s.readStrict(src->territory,bytes.data(),bytes.size()))return refuse("the source territory "+hex(src->territory)+" is not readable for "+hex(CopyBytes)+" bytes");
    auto put=[&](uint64_t at,const void* v,size_t n){std::memcpy(bytes.data()+at,v,n);};
    const uint64_t zero=0;
    put(game::DSCatcherTerritoryLocator::Resource,&R,8);put(game::DSCatcherTerritoryLocator::Param,&zero,8);put(game::DSCatcherTerritoryLocator::Scene,&zero,8);
    bytes[game::DSCatcherTerritoryLocator::UUID+15]^=0x47;
    uint32_t count=0;std::memcpy(&count,bytes.data()+RefCount,4);count=(count&~RefMask)|CopyRefs;put(RefCount,&count,4);
    const uint64_t copy=api.allocate(CopyAlloc);
    if(!copy)return refuse("no mod memory for the copy");
    api.poke(copy,bytes.data(),bytes.size());
    if(get<uint64_t>(s,copy+game::DSCatcherTerritoryLocator::Resource)!=R||rvaOf(s,base,copy)!=src->vtable){api.freeCopy(copy);return refuse("the copy does not read back");}
    api.addRef(R);
    Kept k;k.territory=copy;k.resource=R;k.vtable=src->vtable;k.resourceVtable=rvaOf(s,base,R);k.uuid=uuidAt(s,copy+game::DSCatcherTerritoryLocator::UUID);k.resourceUuid=uuidAt(s,R+game::BtUnitResource::Original);
    k.type=GhostType;k.centre=get<Vec3>(s,copy+game::DSCatcherTerritoryLocator::Centre,Vec3{});k.radius=get<float>(s,copy+game::DSCatcherTerritoryLocator::Radius,0.f);k.scene=0;k.copy=true;k.source=src->territory;
    state.kept.push_back(k);
    log("SPAWN ghostkeep: territory "+hex(copy)+" (mod memory) copied from "+keptText(*src)+", naming the ghost resource "+hex(R)+" (parameter "+hex(get<uint64_t>(s,R+game::BtUnitResource::Param))
        +"); catcherfar X Y Z 4 1 [K] fights it; catcherfar_drop 1 frees it\n");
    return true;
}
size_t giveBack(const discovery::Sampler& s,mod::ImageBase base,FarState& state,const FarApi& farApi,uint8_t type,const Log& log,size_t* held){
    size_t n=0;std::vector<Kept> keep;
    if(held)*held=0;
    const auto census=multiboss::read(s);
    for(auto& k:state.kept){
#ifndef MUTANT_SPAWNERS_GIVEBACK_TYPE
        if(type!=AnyType&&k.type!=int(type)){keep.push_back(k);continue;}
#endif
        // The research's rule 3: a far fight's territory, or the first fight's data (C+0xc0), stays held.
        std::string stays;
        if(state.borrowed.active&&state.borrowed.territory==k.territory)stays="a far fight borrows it";
        for(auto& [key,f]:state.keyed)if(f.territory==k.territory)stays="keyed far fight "+std::to_string(key)+" borrows it";
#ifndef MUTANT_SPAWNERS_GHOST_SOURCE
        for(auto& x:state.kept)if(x.copy&&x.source==k.territory&&stays.empty())stays="the ghost territory "+hex(x.territory)+" was copied from it";
#endif
        if(k.copy&&stays.empty()&&listings(s,base,k.territory))stays="the catcher manager still lists it";
        if(k.copy&&stays.empty()){
            // Mod memory: freed, never released to the engine (its count is the mod's). The resource reference given back.
            if(intact(s,base,k).empty()||!refs(s,k.resource))farApi.release(k.resource);
            if(farApi.freeCopy)farApi.freeCopy(k.territory);
            ++n;log("SPAWN catcherfar_drop: the ghost territory "+hex(k.territory)+" freed, the ghost resource's reference given back\n");continue;}
#ifndef MUTANT_SPAWNERS_GIVEBACK_FIRST
        if(stays.empty()&&intact(s,base,k).empty())stays=multiboss::firstData(census,multiboss::parameterOf(s,k.territory));
#endif
        if(!stays.empty()){keep.push_back(k);if(held)++*held;log("SPAWN catcherfar_drop: "+keptText(k)+" stays kept: "+stays+"\n");continue;}
        const std::string why=intact(s,base,k);
        if(!why.empty()){log("SPAWN catcherfar_drop: "+keptText(k)+" left alone: "+why+"\n");continue;}
        farApi.release(k.territory);farApi.release(k.resource);++n;
        log("SPAWN catcherfar_drop: references on "+keptText(k)+" given back\n");}
    state.kept=keep;return n;
}
}
