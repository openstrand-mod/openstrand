#include "spawners.h"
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
namespace mod::spawners {
static_assert(bodypool::ActorManagerSlot==game::GameActorManager::Slot&&bodypool::ActorById==game::GameActorManager::ActorById&&bodypool::ActorBody==game::GameActor::EntityWeak&&bodypool::ActorLive==game::GameActor::Live&&bodypool::ActorUnit==game::GameActor::Unit,"bodypool reads the actors as the spawners do");
namespace {
template<class T> T get(const discovery::Sampler& s,uint64_t at,T fallback=T{}){T v{};return s.read(at,&v,sizeof v)?v:fallback;}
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
std::vector<Unit> readUnits(const discovery::Sampler& s,uint64_t base){
    std::vector<Unit> out;const uint64_t M=get<uint64_t>(s,base+game::GameActorManager::Slot);if(!M)return out;
    const int32_t n=get<int32_t>(s,M+game::GameActorManager::UnitCount);const uint64_t array=get<uint64_t>(s,M+game::GameActorManager::Units);
    if(n<=0||!array)return out;
    for(int32_t i=0;i<n&&i<int32_t(MaxUnits);++i){
        Unit u;u.address=get<uint64_t>(s,array+8*uint64_t(i));if(!u.address)continue;
        u.index=uint32_t(i);u.vtable=get<uint64_t>(s,u.address);if(u.vtable)u.vtable-=base;u.first=get<uint32_t>(s,u.address+game::GameActorUnit::FirstId);u.pool=std::min(get<uint32_t>(s,u.address+game::GameActorUnit::ActorCount),MaxPool);
        const uint64_t actors=get<uint64_t>(s,u.address+game::GameActorUnit::Actors);
        for(uint32_t j=0;j<u.pool&&actors;++j){uint64_t a=get<uint64_t>(s,actors+8*uint64_t(j));if(a&&get<uint8_t>(s,a+game::GameActor::Live))++u.live;}
        u.resource=get<uint64_t>(s,u.address+game::GameActorUnit::Resource);
        if(u.resource){s.read(u.resource+game::BtUnitResource::Original,u.uuid.data(),16);u.isDefault=get<uint8_t>(s,u.resource+ResourceDefault)!=0;u.reinforceMax=get<int32_t>(s,u.resource+ResourceReinforceMax,-1);}
        u.reinforced=get<int32_t>(s,u.address+UnitReinforced);
        out.push_back(u);
    }
    return out;
}
std::vector<Territory> readTerritories(const discovery::Sampler& s,uint64_t base,const std::vector<Unit>& units){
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
Fight readFight(const discovery::Sampler& s,uint64_t base){
    Fight f;f.manager=get<uint64_t>(s,base+game::DSCatcherManager::Slot);if(!f.manager)return f;
    const int32_t n=get<int32_t>(s,f.manager+game::DSCatcherManager::RecordCount);const uint64_t records=get<uint64_t>(s,f.manager+game::DSCatcherManager::Records);
    for(int32_t i=0;i<n&&i<16&&records;++i){++f.records;
        if(get<uint8_t>(s,records+game::CatcherRecord::Stride*uint64_t(i)+game::CatcherRecord::Ended,1)==0){++f.active;f.ids.push_back(get<uint32_t>(s,records+game::CatcherRecord::Stride*uint64_t(i)+game::CatcherRecord::Id,game::GameActor::NoActor)&game::GameActor::NoActor);}}
    const int32_t k=get<int32_t>(s,f.manager+game::DSCatcherManager::ClearedCount);const uint64_t spheres=get<uint64_t>(s,f.manager+game::DSCatcherManager::Cleared);
    for(int32_t i=0;i<k&&i<64&&spheres;++i){std::array<float,4> v{};if(s.read(spheres+16*uint64_t(i),v.data(),16))f.cleared.push_back(v);}
    f.picked=get<uint64_t>(s,f.manager+game::DSCatcherManager::Picked);
    return f;
}
uint64_t actorOf(const discovery::Sampler& s,uint64_t base,uint32_t id){
    const uint64_t M=get<uint64_t>(s,base+game::GameActorManager::Slot);if(!M||(id&game::GameActor::NoActor)==game::GameActor::NoActor)return 0;
    const uint32_t unitIndex=(id>>13)&0xff,index=id&0x1fff;
    if(int32_t(unitIndex)>=get<int32_t>(s,M+game::GameActorManager::UnitCount))return 0;
    const uint64_t unit=get<uint64_t>(s,get<uint64_t>(s,M+game::GameActorManager::Units)+8*uint64_t(unitIndex));if(!unit)return 0;
    const uint32_t first=get<uint32_t>(s,unit+game::GameActorUnit::FirstId),pool=get<uint32_t>(s,unit+game::GameActorUnit::ActorCount);
    if(index<first||index-first>=pool||pool>MaxPool)return 0;
    const uint64_t actor=get<uint64_t>(s,get<uint64_t>(s,unit+game::GameActorUnit::Actors)+8*uint64_t(index-first));
    return actor&&get<uint8_t>(s,actor+game::GameActor::Live)?actor:0;
}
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
namespace {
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
namespace {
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
CatcherResult catcherAt(const discovery::Sampler& s,uint64_t base,const Command& c,const CatcherApi& api,const Log& log){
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
bool catcherEnd(const discovery::Sampler& s,uint64_t base,const Command& c,const CatcherApi& api,const CatcherResult* last,const Vec3* lastAt,const Log& log){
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

std::vector<Sphere> clearedSpheres(const discovery::Sampler& s,uint64_t base){
    std::vector<Sphere> out;const uint64_t C=get<uint64_t>(s,base+game::DSCatcherManager::Slot);if(!C)return out;
    const int32_t n=get<int32_t>(s,C+game::DSCatcherManager::ClearedCount);const uint64_t data=get<uint64_t>(s,C+game::DSCatcherManager::Cleared);
    for(int32_t i=0;i<n&&i<256&&data;++i){Sphere v{};if(s.read(data+16*uint64_t(i),v.data(),16))out.push_back(v);}
    return out;
}
size_t removeNewSpheres(const discovery::Sampler& s,uint64_t base,const std::vector<Sphere>& before,const Poke& poke){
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
namespace {
std::array<uint8_t,16> uuidAt(const discovery::Sampler& s,uint64_t at){std::array<uint8_t,16> u{};s.read(at,u.data(),16);return u;}
uint64_t rvaOf(const discovery::Sampler& s,uint64_t base,uint64_t object){const uint64_t v=get<uint64_t>(s,object);return v?v-base:0;}
uint32_t refs(const discovery::Sampler& s,uint64_t object){return get<uint32_t>(s,object+RefCount)&RefMask;}
// A scene record as the log shows it: address, vtable RVA, place (+0x20) and radius (+0x22c); "null" when 0.
std::string sceneText(const discovery::Sampler& s,uint64_t base,uint64_t record){
    if(!record)return "null";
    Vec3 p{};s.read(record+SceneRecordPosition,p.data(),24);
    return hex(record)+" vtable "+hex(rvaOf(s,base,record))+" at "+text(p)+" r "+std::to_string(int(get<float>(s,record+SceneRecordRadius)));}
std::string keptText(const Kept& k){
    return uuidText(k.uuid)+" ("+typeName(k.type)+", "+hex(k.territory)+", resource "+hex(k.resource)+")";}
// The catcher unit made from the territory's resource (matched by its OriginalUUID, as 0x22fac00): its free actors, or -1.
int64_t unitFree(const discovery::Sampler& s,uint64_t base,const Kept& k){
    for(auto& u:readUnits(s,base))if(u.resource&&u.uuid==k.resourceUuid)return int64_t(u.pool>u.live?u.pool-u.live:0);
    return -1;}
}
std::string intact(const discovery::Sampler& s,uint64_t base,const Kept& k){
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
uint32_t listings(const discovery::Sampler& s,uint64_t base,uint64_t territory){
    const uint64_t C=get<uint64_t>(s,base+game::DSCatcherManager::Slot);if(!C)return 0;
    const int32_t n=get<int32_t>(s,C+game::DSCatcherManager::TerritoryCount);const uint64_t array=get<uint64_t>(s,C+game::DSCatcherManager::Territories);uint32_t found=0;
    for(int32_t i=0;i<n&&i<int32_t(MaxTerritories)&&array;++i)if(get<uint64_t>(s,array+8*uint64_t(i))==territory)++found;
    return found;
}
void catcherKeep(const discovery::Sampler& s,uint64_t base,const Command& c,const std::optional<Vec3>& porter,FarState& state,const FarApi& api,const Log& log){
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
void catcherKeepNear(const discovery::Sampler& s,uint64_t base,const Command& c,const std::optional<Vec3>& porter,FarState& state,const FarApi& api,const Log& log){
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
namespace {
constexpr uint64_t SceneVtable=0x3d161d0,ArenaCollectionVtable=0x3ba7b40,BodyDataVtable=0x3cfbc38;
constexpr uint64_t CatcherSlots=0x250,CatcherSlotArray=0x258,CatcherSlotSize=0x38,CatcherSlotActor=0x28;
constexpr uint32_t CatcherUnitKind=7; // unit vt[+0x38] = 0x19be0d0, returns 7 (not its manager-array index)
struct BossPool { uint64_t unit=0; uint32_t first=0; std::vector<uint64_t> actors; std::vector<uint32_t> live; };
// Unlike the diagnostic reader, an unreadable slot is never counted as dead here.
std::optional<BossPool> bossPool(const discovery::Sampler& s,uint64_t base,const Kept& k){
    uint64_t m=0,array=0;int32_t n=0;BossPool out;
    if(!s.read(base+game::GameActorManager::Slot,&m,8)||!m||!s.read(m+game::GameActorManager::UnitCount,&n,4)||n<=0||n>int32_t(MaxUnits)
       ||!s.read(m+game::GameActorManager::Units,&array,8)||!array)return {};
    for(int32_t i=0;i<n;++i){
        uint64_t u=0,r=0;if(!s.read(array+8*uint64_t(i),&u,8))return {};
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
bool arenaDataOnly(const discovery::Sampler& s,uint64_t base,const Kept& k,const BossPool& pool){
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
bool bodyLoaded(const discovery::Sampler& s,uint64_t base,uint64_t resource){
    const uint64_t body=bodyData(s,resource);
#ifdef MUTANT_SPAWNERS_FAR_BODY_OBJECT
    (void)base;return body!=0;
#else
    return body&&rvaOf(s,base,body)==BodyDataVtable&&refs(s,body);
#endif
}
// The arena hold of an object, while it is still that object with a reference.
bool heldNow(const discovery::Sampler& s,uint64_t base,const FarState& state,uint64_t object){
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
bool slotOwned(const discovery::Sampler& s,uint64_t base,const FarState& state,const Kept& k,const ParamLink& l){
    return l.owner==ParamLink::InParameter?heldNow(s,base,state,k.parameter):intact(s,base,k).empty();
}
// arenarestore: each reference the boss's parameter had in its arena that is null again gets its held object back, with
// a reference of its own (the slot is an engine Ref: whoever clears it later gives one back).
void restoreLinks(const discovery::Sampler& s,uint64_t base,FarState& state,Kept& k,const FarApi& api,const Log& log){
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
void arenaKeep(const discovery::Sampler& s,uint64_t base,const Command& c,FarState& state,const FarApi& api,const Log& log){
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
uint64_t listedTwin(const discovery::Sampler& s,uint64_t base,const Kept& k){
    const uint64_t C=get<uint64_t>(s,base+game::DSCatcherManager::Slot);if(!C)return 0;
    const int32_t n=get<int32_t>(s,C+game::DSCatcherManager::TerritoryCount);const uint64_t array=get<uint64_t>(s,C+game::DSCatcherManager::Territories);
    for(int32_t i=0;i<n&&i<int32_t(MaxTerritories)&&array;++i){
        const uint64_t t=get<uint64_t>(s,array+8*uint64_t(i));
        if(t&&t!=k.territory&&uuidAt(s,t+game::DSCatcherTerritoryLocator::UUID)==k.uuid)return t;}
    return 0;
}
bool farWorld(const discovery::Sampler& s,uint64_t base,FarState& state,bool loaded,uint64_t porter,uint64_t manager,const Log& log,const FarApi* api){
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
void arenaRestore(const discovery::Sampler& s,uint64_t base,FarState& state,const FarApi& api,const Log& log){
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
void arenaDrop(const discovery::Sampler& s,uint64_t base,FarState& state,const FarApi& api,const Log& log){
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
void catcherKept(const discovery::Sampler& s,uint64_t base,const FarState& state,const Log& log){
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
namespace {
// The titan path the AI reads now (spawners.h, PathMove): the slot's path, its node pointers and their places.
struct TitanPathNow { uint64_t path=0; std::vector<uint64_t> nodes; std::vector<Vec3> places; std::string why; };
TitanPathNow titanPathNow(const discovery::Sampler& s,uint64_t base){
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
void movePath(const discovery::Sampler& s,uint64_t base,const Kept& k,const Vec3& from,const Vec3& to,PathMode mode,const FarState& st,const FarApi& api,PathMove& m,const Log& log){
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
             <<" to "<<text(placed.back())<<" ("<<distance(placed.back(),*porter)<<" m past him)";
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
void pathBack(const discovery::Sampler& s,uint64_t base,const PathMove& m,const FarApi& api,const Log& log){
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
bool fightOf(const discovery::Sampler& s,uint64_t base,uint32_t id,uint64_t& entity,uint8_t& type){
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
void holdStep(const discovery::Sampler& s,uint64_t base,FarState& state,const HoldApi& api,bool loaded,uint64_t porter,uint64_t now,const Log& log){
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
std::string holdText(const discovery::Sampler& s,uint64_t base,const FarState& state,const HoldApi& api){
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
CatcherResult catcherFar(const discovery::Sampler& s,uint64_t base,const Command& c,const CatcherApi& api,const FarApi& farApi,FarState& state,const Log& log){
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
namespace {
// A borrowed territory back: its own centre, unlisted when catcherfar listed it (and it is still listed), the stand-in
// record null again.
void putBack(const discovery::Sampler& s,uint64_t base,const FarApi& farApi,const Far& f,const Log& log){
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
bool keyedDrop(const discovery::Sampler& s,uint64_t base,const Command& c,const FarApi& farApi,FarState& state,const Log& log){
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
bool catcherFarDrop(const discovery::Sampler& s,uint64_t base,const Command& c,const FarApi& farApi,FarState& state,const Log& log){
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
uint64_t ghostResource(const discovery::Sampler& s,uint64_t base,std::string& why,uint32_t* live){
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
std::string emptyPathPins(const discovery::Sampler& s){
    std::array<uint8_t,5> call{};std::array<uint8_t,16> head{};
    if(!s.read(s.base+PathSampleCall,call.data(),call.size())||call!=PathSampleCallBytes)return "the emitter path call 0x32d51a3 differs from the pinned image";
    if(!s.read(s.base+PathSample,head.data(),head.size())||head!=PathSampleBytes)return "the emitter path sampler 0x32d5440 differs from the pinned image";
    return {};
}
#ifdef _WIN32
std::string installEmptyPathGuard(const discovery::Sampler& s){
    static bool done=false;if(done)return {};
    if(auto no=emptyPathPins(s);!no.empty())return no;
    // An executable page within 2 GB of the call site, above the image.
    uint8_t* page=nullptr;
    for(uint64_t at=(s.base+0x8200000+0xffff)&~0xffffull;at<s.base+0x7f000000&&!page;at+=0x10000)
        page=static_cast<uint8_t*>(VirtualAlloc(reinterpret_cast<void*>(at),0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE));
    if(!page)return "no executable page near the image";
    const auto stub=emptyPathStub(s.base+PathSample);std::memcpy(page,stub.data(),stub.size());
    FlushInstructionCache(GetCurrentProcess(),page,stub.size());
    const int64_t rel=int64_t(uint64_t(page))-int64_t(s.base+PathSampleCall+5);
    if(rel<INT32_MIN||rel>INT32_MAX)return "the stub is out of reach";
    const int32_t to=int32_t(rel);const uint64_t at=s.base+PathSampleCall+1;DWORD old=0,back=0;
    if(!VirtualProtect(reinterpret_cast<void*>(at),4,PAGE_EXECUTE_READWRITE,&old))return "the call site cannot be written";
    __atomic_store_n(reinterpret_cast<uint32_t*>(at),uint32_t(to),__ATOMIC_SEQ_CST);
    VirtualProtect(reinterpret_cast<void*>(at),4,old,&back);FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(at),4);
    done=true;return {};
}
#else
std::string installEmptyPathGuard(const discovery::Sampler&){return "the emitter path guard needs the game (Windows)";}
#endif
bool ghostKeep(const discovery::Sampler& s,uint64_t base,FarState& state,const FarApi& api,const Log& log){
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
size_t giveBack(const discovery::Sampler& s,uint64_t base,FarState& state,const FarApi& farApi,uint8_t type,const Log& log,size_t* held){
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

// ---- Mission scene facts ----
bool sceneFact(const discovery::Sampler& s,uint64_t base,const Command& c,const FactApi& api,const Log& log){
    auto refuse=[&](const std::string& why){log("SPAWN scenefact refused: "+why+"\n");return false;};
    if(c.verb!=Verb::SceneFact||!c.address)return refuse("not a scene fact command");
#ifndef MUTANT_SPAWNERS_SCENE_VTABLE
    if(rvaOf(s,base,c.address)!=MissionSceneVtable)return refuse(hex(c.address)+" is not a DSMissionSceneResource (vtable "+hex(rvaOf(s,base,c.address))+")");
#endif
    const uint64_t fact=get<uint64_t>(s,c.address+ActivationFact);
#ifndef MUTANT_SPAWNERS_SCENE_FACT
    if(!fact||rvaOf(s,base,fact)!=BooleanFactVtable)return refuse("its activation fact "+hex(fact)+" is not a BooleanFact");
#endif
    const std::array<uint8_t,16> scene=uuidAt(s,c.address+MissionScene),id=uuidAt(s,fact+game::DSCatcherTerritoryLocator::UUID);
    std::ostringstream o;o<<std::hex<<std::setfill('0');for(auto b:scene)o<<std::setw(2)<<int(b);
    std::ostringstream f;f<<std::hex<<std::setfill('0');for(auto b:id)f<<std::setw(2)<<int(b);
    const bool before=api.get(fact);
    log("SPAWN scenefact "+hex(c.address)+": scene "+o.str()+", activation fact "+hex(fact)+" uuid "+f.str()+" is "+(before?"1":"0")+"\n");
    if(c.mode==2)return true;
    api.set(fact,c.mode==1);
    log("SPAWN scenefact "+hex(c.address)+": set to "+std::to_string(c.mode)+", reads "+(api.get(fact)?"1":"0")+" now\n");
    return true;
}

// ---- The mission start check ----
MissionVerdict missionCheck(const discovery::Sampler& s,uint64_t base,const Command& c,const MissionApi& api,const Log& log){
    MissionVerdict v;const uint32_t id=uint32_t(c.address);const bool flag=c.mode==1;
    const std::string head="SPAWN missioncheck "+std::to_string(id)+" flag "+std::to_string(int(flag))+": ";
    if(c.verb!=Verb::MissionCheck||!get<uint64_t>(s,base+game::DSMissionSystem::Slot)){log(head+"refused: no mission system\n");return v;}
    const uint64_t rec=api.lookup(id);v.found=rec!=0;
    if(!rec){log(head+"no record (0x333b210)\n");v.canStart=api.canStart(id,flag);log(head+"the game's check says "+(v.canStart?"yes":"no")+"\n");return v;}
    const uint64_t res=get<uint64_t>(s,rec);const uint64_t r38=get<uint64_t>(s,rec+0x38);
    v.kind=res?get<uint8_t>(s,res+0x46):2;
    // Kind 0 skips the running-kind refusal for the replay ids (0x33cb020) and, for 320/500/615/630 (0x33cfa10), when
    // rec+0x2a is 4; the refusal itself depends on what 0x3355ee0 / 0x3355cb0 gather (not read).
    const bool listed=(id==320||id==500||id==615||id==630),replay=api.replayId?api.replayId(id):false;const uint8_t r2a=get<uint8_t>(s,rec+0x2a);
    v.kindGated=!flag&&(v.kind<=3||v.kind==5)&&!(v.kind==0&&((listed&&r2a==4)||(!listed&&replay)));
    const uint16_t r44=res?get<uint16_t>(s,res+0x44):0;const uint8_t r48=res?get<uint8_t>(s,res+0x48):0;const uint32_t r74=res?get<uint32_t>(s,res+0x74):0;
    const unsigned low=res?(r48<16?1u<<r48:0u):1u;
    const bool bit7=res?((r74>>7)&1):((r38>>62)&1),bit12=res?((r74>>12)&1):((r38>>61)&1);
    // 0x33b0d8e: jb (kind < 2) and je (+0x44 == 4) both go to the allowed branch (mc1 logged the inverse).
#ifdef MUTANT_SPAWNERS_MISSION_RULE
    v.allowed=(res&&v.kind>=2&&r44!=4)||(flag?(low&1)!=0:(bit7||(low&3)!=0||bit12));
#else
    v.allowed=(res&&(v.kind<2||r44==4))||(flag?(low&1)!=0:(bit7||(low&3)!=0||bit12));
#endif
    const uint64_t r8=get<uint64_t>(s,rec+0x8);
    if(r8){const uint64_t x=get<uint64_t>(s,r8+0x10);v.versionValue=x?get<uint16_t>(s,x+0x2c):0;v.version=v.versionValue==1;}else v.version=true;
    v.busy=api.busy(id);v.canStart=api.canStart(id,flag);
    // ms1: started from the world, the id stayed "running or queued" with fact 12 0: where it stands. The start (0x33b80a0)
    // queues {id, u8 1, u8 flags} (16 bytes) at S+0x814f0 (count, +8 data), or at S+0x81530 while the porter is in a
    // facility whose +0xa9 bit 0 is set (and *(image+0x7c0d6c0)+0x58 bit 0); running ones are at S+0x81500 (16 bytes).
    const uint64_t S=get<uint64_t>(s,base+game::DSMissionSystem::Slot);
    auto where=[&](uint64_t list)->std::string{
        const int32_t n=get<int32_t>(s,S+list);const uint64_t data=get<uint64_t>(s,S+list+8);
        for(int32_t i=0;i<n&&i<512&&data;++i)if(get<uint64_t>(s,data+16*uint64_t(i))==id){
            std::ostringstream o;o<<"at "<<i<<"/"<<n<<" (+8 "<<int(get<uint8_t>(s,data+16*uint64_t(i)+8))<<", +9 "<<hex(get<uint8_t>(s,data+16*uint64_t(i)+9))<<")";return o.str();}
        return "no ("+std::to_string(n)+" listed)";};
    log(head+"running list "+where(0x81500)+", queue "+where(0x814f0)+", deferred list "+where(0x81530)+"\n");
    std::ostringstream o;o<<head<<"record "<<hex(rec)<<", resource "<<hex(res)<<", kind "<<v.kind<<(v.kindGated?" (refused while a mission of this kind runs)":"")
     <<", +0x44 "<<r44<<", +0x48 "<<int(r48)<<", +0x74 "<<hex(r74)<<", rec+0x38 "<<hex(r38)<<", rec+0x28 "<<int(get<uint8_t>(s,rec+0x28))<<", +0x29 "<<int(get<uint8_t>(s,rec+0x29))
     <<", +0x2a "<<int(r2a)<<", +0x2c "<<get<uint16_t>(s,rec+0x2c)<<", +0x30 "<<hex(get<uint32_t>(s,rec+0x30))<<", replay id "<<(replay?"yes":"no")
     <<"; flags rule "<<(v.allowed?"passes":"REFUSES")<<", version "<<v.versionValue<<(v.version?" (ok)":" (REFUSES: not 1)")<<", running or queued "<<(v.busy?"YES (refuses)":"no")
     <<"; the game's check says "<<(v.canStart?"yes":"no")<<"\n";
    log(o.str());
    return v;
}

namespace {
std::string recordText(const discovery::Sampler& s,uint64_t rec){
    std::ostringstream o;o<<"rec+0x28 "<<int(get<uint8_t>(s,rec+0x28))<<", +0x29 "<<int(get<uint8_t>(s,rec+0x29))<<", +0x2a "<<int(get<uint8_t>(s,rec+0x2a))
     <<", +0x2c "<<get<uint16_t>(s,rec+0x2c)<<", +0x30 "<<hex(get<uint32_t>(s,rec+0x30));return o.str();}
}
bool missionStart(const discovery::Sampler& s,uint64_t base,const Command& c,const MissionApi& api,const Log& log){
    const uint32_t id=uint32_t(c.address);const std::string head="SPAWN missionstart "+std::to_string(id)+": ";
    auto refuse=[&](const std::string& why){log(head+"refused: "+why+"\n");return false;};
    if(c.verb!=Verb::MissionStart)return refuse("not a mission start");
    if(!get<uint64_t>(s,base+game::DSMissionSystem::Slot))return refuse("no mission system");
#ifndef MUTANT_SPAWNERS_MISSION_REPLAY
    if(!api.replayId(id))return refuse("not one of the Boss Battle replay ids (0x33cb020)");
#endif
    if(api.replayRuns()==1)return refuse("a boss replay runs already (fact 12)");
    const uint64_t rec=api.lookup(id);if(!rec)return refuse("no mission record for it in this save (0x333b210)");
#ifndef MUTANT_SPAWNERS_MISSION_CHECK
    if(!api.canStart(id,false))return refuse("the game's start check (0x33b0bc0) says no; missioncheck "+std::to_string(id)+" names the part");
#endif
    log(head+"record "+hex(rec)+" before the reset: "+recordText(s,rec)+"\n");
    api.reset(rec);
    log(head+"after the record reset (0x3348020): "+recordText(s,rec)+"; the check says "+(api.canStart(id,false)?"yes":"no")+"\n");
    api.start(id);
    log(head+"started (0x33b80a0(S, id, 0, 0)): "+recordText(s,rec)+", running or queued "+(api.busy(id)?"yes":"no")+", fact 12 "+std::to_string(api.replayRuns())+"\n");
    return true;
}

// ---- MULE reinforcements ----
std::vector<uint32_t> request(ReinforceFn fn,FreeFn release,uint64_t path,uint32_t n,uint64_t resource,uint64_t config,uint64_t variation,const char* identifier){
    IdList list;
#ifdef MUTANT_SPAWNERS_NULL_IDS
    fn(path,n,false,false,0.f,resource,config,0,identifier,variation,TimerLow,TimerHigh,nullptr);
#else
    fn(path,n,false,false,0.f,resource,config,0,identifier,variation,TimerLow,TimerHigh,&list);
#endif
    std::vector<uint32_t> ids;
    for(int32_t i=0;i<list.count&&list.data;++i)ids.push_back(list.data[i]);
#ifndef MUTANT_SPAWNERS_FREE
    if(list.data)release(list.data);
#endif
    return ids;
}
std::optional<Path> nearestPath(const discovery::Sampler& s,const std::vector<uint64_t>& paths,const Vec3& to){
    std::optional<Path> best;double bestD=1e300;
    for(auto p:paths){
        Path x;x.address=p;x.nodes=get<uint32_t>(s,p+PathNodes);if(!x.nodes||x.nodes>4096)continue;
        const uint64_t node=get<uint64_t>(s,get<uint64_t>(s,p+PathNodeArray));if(!node||!s.read(node+NodePosition,x.first.data(),24)||!finite(x.first))continue;
        const double d=distance(x.first,to);if(d<bestD){bestD=d;best=x;}}
    return best;
}
Room room(const std::vector<Unit>& units){
    Room r;
    for(auto& u:units)if(u.isDefault&&u.resource&&!r.unit&&u.vtable==game::DSMuleGameActorUnit::Vtable)r.unit=&u;
    if(!r.unit){r.refused="no default MULE unit loaded";return r;}
    uint32_t free=r.unit->pool>r.unit->live?r.unit->pool-r.unit->live:0;
#ifndef MUTANT_SPAWNERS_ROOM
    if(r.unit->reinforceMax>=0)free=std::min<uint32_t>(free,r.unit->reinforced>=r.unit->reinforceMax?0:uint32_t(r.unit->reinforceMax-r.unit->reinforced));
#endif
    r.free=free;if(!free)r.refused="the default MULE unit takes no more reinforcements (free "+std::to_string(r.unit->pool-r.unit->live)+", made "+std::to_string(r.unit->reinforced)+" of "+std::to_string(r.unit->reinforceMax)+")";
    return r;
}
std::vector<uint32_t> muleReinforce(const discovery::Sampler& s,uint64_t base,const Command& c,const MuleApi& api,const std::optional<Vec3>& porter,const Log& log){
    auto refuse=[&](const std::string& why){log("SPAWN mulereinforce refused: "+why+"\n");return std::vector<uint32_t>{};};
    if(c.verb!=Verb::MuleReinforce||!c.count||c.count>MaxMules)return refuse("count 1.."+std::to_string(MaxMules));
    if(!get<uint64_t>(s,base+game::GameActorManager::Slot))return refuse("no actor manager (not in the world)");
    const Vec3 to=c.hasAt?c.at:porter?*porter:Vec3{};
    if(!c.hasAt&&!porter)return refuse("no place: give X Y Z, or stand in the world");
    const auto units=readUnits(s,base);const Room room_=room(units);
    if(!room_.unit||!room_.free)return refuse(room_.refused);
    const uint32_t n=std::min(c.count,room_.free);
    log("SPAWN mulereinforce: default MULE unit "+std::to_string(room_.unit->index)+" pool "+std::to_string(room_.unit->pool)+" live "+std::to_string(room_.unit->live)
        +" made "+std::to_string(room_.unit->reinforced)+" of "+std::to_string(room_.unit->reinforceMax)+"; asked "+std::to_string(c.count)+", making "+std::to_string(n)+"\n");
    const auto paths=api.paths();const auto path=nearestPath(s,paths,to);
    if(!path)return refuse(std::to_string(paths.size())+" loaded patrol paths, none with nodes");
    log("SPAWN patrol path "+hex(path->address)+" ("+std::to_string(paths.size())+" loaded): "+std::to_string(path->nodes)+" nodes, first at "+text(path->first)+", "+std::to_string(int(distance(path->first,to)))+" m from "+(c.hasAt?"the point":"the porter")+"\n");
    const int32_t before=get<int32_t>(s,base+ReinforceIds);
    const auto ids=api.reinforce(path->address,n);
    std::ostringstream o;o<<"SPAWN mulereinforce made "<<ids.size()<<" MULE(s):";for(auto id:ids)o<<" "<<hex(id);
    o<<"; reinforcement list "<<before<<" -> "<<get<int32_t>(s,base+ReinforceIds)<<"\n";log(o.str());
    for(size_t i=0;i<ids.size();++i){
        const uint64_t actor=actorOf(s,base,ids[i]);Vec3 p{};
        if(!actor){log("SPAWN MULE "+hex(ids[i])+": no live actor\n");continue;}
        s.read(actor+game::GameActor::Place,p.data(),24);
        if(!c.hasAt){log("SPAWN MULE "+hex(ids[i])+" at "+text(p)+"\n");continue;}
        // A ring around the point, so they do not stand in one another.
        const double a=6.283185307179586*double(i)/double(ids.size());Vec3 at=c.at;
        if(ids.size()>1){at[0]+=RingMetres*std::cos(a);at[1]+=RingMetres*std::sin(a);}
        const bool ok=api.move(actor,at);Vec3 now{};s.read(actor+game::GameActor::Place,now.data(),24);
        log("SPAWN MULE "+hex(ids[i])+" from "+text(p)+" to "+text(at)+(ok?" moved, now ":" NOT moved, at ")+text(now)+"\n");
    }
    return ids;
}
int32_t listed(const discovery::Sampler& s,uint64_t base,uint32_t id){
    const int32_t n=get<int32_t>(s,base+ReinforceIds);const uint64_t data=get<uint64_t>(s,base+ReinforceIds+8);
    for(int32_t i=0;i<n&&i<4096&&data;++i)if(get<uint32_t>(s,data+4*uint64_t(i),game::GameActor::NoActor)==id)return i;
    return -1;
}
uint32_t mapHash(uint32_t id){
    // The crc32 instruction (CRC-32C, no inversion) from 0 over the id's four bytes, as the game hashes the key.
    uint32_t crc=0;
    for(int b=0;b<4;++b){crc^=(id>>(8*b))&0xff;for(int k=0;k<8;++k)crc=(crc>>1)^(0x82f63b78u&(0u-(crc&1u)));}
#ifdef MUTANT_SPAWNERS_HASH
    return crc;
#else
    return crc|0x80000000u;
#endif
}
int32_t mapSlot(const discovery::Sampler& s,uint64_t map,uint64_t entrySize,uint32_t id){
    const uint64_t entries=get<uint64_t>(s,map);const int32_t capacity=get<int32_t>(s,map+0xc);
    if(!entries||capacity<=0||(capacity&(capacity-1))||capacity>(1<<20))return -1;
    const uint32_t mask=uint32_t(capacity-1),h=mapHash(id),home=h&mask;
    auto hashAt=[&](uint32_t i){return get<uint32_t>(s,entries+entrySize*i);};
    // The game's probe (0x2b2a41e..0x2b2a4c3): past the entries that belong further on, then along the run.
    uint32_t i=home;
    if(hashAt(i)){
        for(;;){if((hashAt(i)&mask)<=home)break;i=(i+1)&mask;if(i==home)return -1;if(!hashAt(i))break;}}
    for(uint32_t e=hashAt(i);e;e=hashAt(i)){
        if((e&mask)>home)return -1;
        if(e==h&&get<uint32_t>(s,entries+entrySize*i+4)==id)return int32_t(i);
        i=(i+1)&mask;if(i==home)return -1;}
    return -1;
}
std::vector<uint32_t> muleRelease(const discovery::Sampler& s,uint64_t base,const Command& c,const MuleApi& api,const std::vector<uint32_t>& ids,const Log& log){
    std::vector<uint32_t> kept;
    if(ids.empty()){log("SPAWN mulerelease: no MULEs made here\n");return kept;}
    for(auto id:ids){
        const int32_t i=listed(s,base,id);
        if(i<0){log("SPAWN MULE "+hex(id)+": not in the reinforcement list any more (gone)\n");continue;}
        if(c.mode==1){
            // The game's own expiry: a lifetime of a tick; its MULE update (0x2b2a0f0) releases it and clears every list.
            const uint64_t lifetimes=get<uint64_t>(s,base+ReinforceLifetimes+8);
            if(get<int32_t>(s,base+ReinforceLifetimes)<=i||!lifetimes){log("SPAWN MULE "+hex(id)+": the lifetime list is shorter: left\n");kept.push_back(id);continue;}
            const float t=ExpireSeconds;api.poke(lifetimes+4*uint64_t(i),&t,4);
            log("SPAWN MULE "+hex(id)+": lifetime set to "+std::to_string(t)+" s (the game's expiry takes it while it is not held)\n");kept.push_back(id);continue;}
#ifndef MUTANT_SPAWNERS_CAMP
        if(mapSlot(s,base+ReinforceCamps,CampEntry,id)>=0){log("SPAWN MULE "+hex(id)+": belongs to a camp: left (mulerelease 1 lets the game do it)\n");kept.push_back(id);continue;}
#endif
        const int32_t n=get<int32_t>(s,base+ReinforceIds);
        if(get<int32_t>(s,base+ReinforceHashes)!=n||get<int32_t>(s,base+ReinforceLifetimes)!=n){log("SPAWN MULE "+hex(id)+": the reinforcement lists disagree in length: left\n");kept.push_back(id);continue;}
        // As the game's expiry: release, the id->route map entry, then the three lists (the last entry moved into the gap).
        const bool released=api.release(id);
#ifndef MUTANT_SPAWNERS_ROUTE
        const int32_t slot=mapSlot(s,base+ReinforceRoutes,RouteEntry,id);if(slot>=0)api.erase(base+ReinforceRoutes,slot);
#else
        const int32_t slot=-1;
#endif
#ifndef MUTANT_SPAWNERS_LISTS
        for(uint64_t list:{ReinforceIds,ReinforceHashes,ReinforceLifetimes}){
            const uint64_t data=get<uint64_t>(s,base+list+8);uint32_t lastValue=0;
            if(i!=n-1&&s.read(data+4*uint64_t(n-1),&lastValue,4))api.poke(data+4*uint64_t(i),&lastValue,4);
            const int32_t less=n-1;api.poke(base+list,&less,4);}
#endif
        log("SPAWN MULE "+hex(id)+(released?" released":" NOT released (0x22fbd10 found no unit)")+(slot>=0?", route entry removed":", no route entry")+", lists "+std::to_string(n)+" -> "+std::to_string(get<int32_t>(s,base+ReinforceIds))+"\n");
    }
    return kept;
}

// ---- Human inventory and owned warrior experiments ----
namespace {
uint64_t tableType(const discovery::Sampler& s,uint64_t base,uint64_t vt){
    uint64_t fn=0;uint8_t code[8]{};int32_t displacement=0;
    if(vt<base||vt-base>=0x8000000||!s.read(vt,&fn,8)
       ||fn<base||fn-base>=0x8000000||!s.read(fn,code,8)
       ||code[0]!=0x48||code[1]!=0x8d||code[2]!=0x05||code[7]!=0xc3)return 0;
    std::memcpy(&displacement,code+3,4);
    const uint64_t type=uint64_t(int64_t(fn)+7+displacement);
    return type>=base&&type-base<0x8000000?type-base:0;
}
}
uint64_t reflectedType(const discovery::Sampler& s,uint64_t base,uint64_t object){
    uint64_t vt=0;return object&&s.read(object,&vt,8)?tableType(s,base,vt):0;
}
namespace {
struct WarriorPool {Unit unit;std::vector<uint64_t> actors;std::vector<uint32_t> ids;std::vector<uint8_t> live;uint64_t config=0,variation=0;};
// Strict read: never count an unreadable slot as free. UUID uniqueness matters because native unit selection uses it.
WarriorPool warriorPool(const discovery::Sampler& s,uint64_t base,uint64_t resource){
    auto fail=[](const char* why)->void{throw std::runtime_error(why);};
    uint64_t m=0,array=0;int32_t count=0;WarriorPool p;
    if(!s.read(base+game::GameActorManager::Slot,&m,8)||!m||!s.read(m+game::GameActorManager::UnitCount,&count,4)||count<=0||count>int32_t(MaxUnits)
       ||!s.read(m+game::GameActorManager::Units,&array,8)||!array)fail("actor manager/unit list unreadable");
    if(!resource)fail("no selected resource");
    std::array<uint8_t,16> uuid{};
    if(!s.read(resource+game::BtUnitResource::Original,uuid.data(),16)||uuid==std::array<uint8_t,16>{})fail("resource UUID unreadable or empty");
    for(int32_t i=0;i<count;++i){
        uint64_t u=0,r=0;std::array<uint8_t,16> id{};
        if(!s.read(array+8*uint64_t(i),&u,8))fail("unit list unreadable");
        if(!u)continue;
        if(!s.read(u+game::GameActorUnit::Resource,&r,8)||!r||!s.read(r+game::BtUnitResource::Original,id.data(),16))fail("unit resource identity unreadable");
        if(id!=uuid)continue;
#ifndef MUTANT_WARRIOR_AMBIGUOUS
        if(p.unit.address||r!=resource)fail("ambiguous resource UUID/unit");
#endif
        p.unit.address=u;p.unit.resource=r;p.unit.uuid=id;p.unit.index=uint32_t(i);
    }
    if(!p.unit.address)fail("selected resource has no loaded unit");
    uint64_t vt=0;uint8_t type=0xff;
#ifndef MUTANT_WARRIOR_CLASS
    if(!s.read(p.unit.address,&vt,8)||vt!=base+game::DSMuleGameActorUnit::Vtable||reflectedType(s,base,resource)!=MuleResourceType)fail("not an exact MULE unit/resource class");
#else
    (void)vt;
#endif
#ifndef MUTANT_WARRIOR_TYPE
    if(!s.read(resource+0x58,&type,1)||type!=4)fail("resource is not Warriors_Battle (MuleType 4)");
#else
    (void)type;
#endif
    uint64_t unitConfig=0;
#ifndef MUTANT_WARRIOR_CONFIG
    if(!s.read(resource+MuleConfig,&p.config,8)||!p.config||!reflectedType(s,base,p.config)
       ||!s.read(resource+MuleUnitConfig,&unitConfig,8)||!unitConfig||!reflectedType(s,base,unitConfig)
       ||!s.read(resource+MuleVariation,&p.variation,8)||(p.variation&&!reflectedType(s,base,p.variation)))fail("config/unit config/variation unreadable");
#else
    (void)unitConfig;p.config=get<uint64_t>(s,resource+MuleConfig);p.variation=get<uint64_t>(s,resource+MuleVariation);
#endif
#ifndef MUTANT_WARRIOR_BODY
    const uint64_t body=bodyData(s,resource);uint64_t entity=0;
    if(!body||rvaOf(s,base,body)!=BodyDataVtable||!s.read(body+BodyStream,&entity,8)||!entity||!reflectedType(s,base,entity))fail("body stream or entity resource is not loaded/readable");
#endif
#ifndef MUTANT_WARRIOR_LOWLOD
    // 0x2aa42e0 (the actor's necrosis effect) reads *(resource+0x70)+0x28 with no test; an unload clears the slot.
    uint64_t lowLod=0;
    if(!s.read(resource+MuleLowLod,&lowLod,8)||!lowLod||!rvaOf(s,base,lowLod)||rvaOf(s,base,lowLod)>=0x10000000)fail("low-LOD data (resource+0x70) is null or unreadable");
#endif
    uint64_t actors=0;
    if(!s.read(p.unit.address+game::GameActorUnit::FirstId,&p.unit.first,4)||!s.read(p.unit.address+game::GameActorUnit::ActorCount,&p.unit.pool,4)
       ||!p.unit.pool||p.unit.pool>MaxPool||p.unit.first>=MaxPool||p.unit.pool>MaxPool-p.unit.first
       ||!s.read(p.unit.address+game::GameActorUnit::Actors,&actors,8)||!actors
       ||!s.read(p.unit.address+UnitReinforced,&p.unit.reinforced,4)||p.unit.reinforced<0
       ||!s.read(resource+ResourceReinforceMax,&p.unit.reinforceMax,4))fail("pool/capacity unreadable or invalid");
    for(uint32_t i=0;i<p.unit.pool;++i){uint64_t actor=0,avt=0;uint32_t id=game::GameActor::NoActor;uint8_t live=0;
        if(!s.read(actors+8*i,&actor,8)||!actor||!s.read(actor,&avt,8)
#ifndef MUTANT_WARRIOR_POOL
           ||avt!=base+game::DSMuleGameActor::Vtable
#endif
           ||!s.read(actor+8,&id,4)||(id&game::GameActor::NoActor)!=((1u<<13)|(p.unit.first+i))
           ||!s.read(actor+game::GameActor::Live,&live,1)||live>1)fail("pool actor/class/id/live unreadable or inconsistent");
        p.actors.push_back(actor);p.ids.push_back(id);p.live.push_back(live);p.unit.live+=live;
    }
    return p;
}
uint32_t warriorFree(const WarriorPool& p){
    auto free=p.unit.pool-p.unit.live;
    if(p.unit.reinforceMax>=0)free=std::min(free,p.unit.reinforced>=p.unit.reinforceMax?0u:uint32_t(p.unit.reinforceMax-p.unit.reinforced));
    return free;
}
void warriorPath(const discovery::Sampler& s,uint64_t base,uint64_t path){
#ifndef MUTANT_WARRIOR_PATH
    uint32_t n=0;uint64_t nodes=0;
    if(reflectedType(s,base,path)!=PatrolPathType||!s.read(path+PathNodes,&n,4)||!n||n>4096
       ||!s.read(path+PathNodeArray,&nodes,8)||!nodes)throw std::runtime_error("not a loaded exact patrol path with nodes");
    for(uint32_t i=0;i<n;++i){uint64_t node=0;Vec3 at{};
        if(!s.read(nodes+8*i,&node,8)||!node||!s.read(node+NodePosition,at.data(),24)||!finite(at))throw std::runtime_error("patrol node unreadable/invalid");}
#else
    (void)s;(void)base;(void)path;
#endif
}
template<class T> std::string field(const discovery::Sampler& s,uint64_t at){T v{};if(!at||!s.read(at,&v,sizeof v))return "unknown";std::ostringstream o;o<<+v;return o.str();}
std::string pointerField(const discovery::Sampler& s,uint64_t at){uint64_t v=0;return s.read(at,&v,8)?hex(v):"unknown";}
std::string fullUuid(const discovery::Sampler& s,uint64_t at){std::array<uint8_t,16> id{};if(!s.read(at,id.data(),16))return "unknown";std::ostringstream o;o<<std::hex<<std::setfill('0');for(auto b:id)o<<std::setw(2)<<unsigned(b);return o.str();}
}
bool WarriorState::world(uint64_t p,uint64_t m,bool loaded){
    bool changed=false;
#ifndef MUTANT_WARRIOR_WORLD
    if(!loaded||!p||!m||p!=porter||m!=manager){changed=!owned.empty();owned.clear();}
#endif
    porter=loaded?p:0;manager=loaded?m:0;return changed;
}
namespace {
// One owned warrior: released and taken off the reinforcement lists and the route map; throws before anything is
// changed when its identity or a list cannot be verified, and after the release when the release is not confirmed.
void releaseOwned(const discovery::Sampler& s,uint64_t base,const MuleApi& api,const WarriorOwned& o){
    const auto pool=warriorPool(s,base,o.resource);
    const auto member=std::find(pool.ids.begin(),pool.ids.end(),o.id);
#ifndef MUTANT_WARRIOR_OWNED
    if(pool.unit.address!=o.unit||pool.unit.uuid!=o.uuid||member==pool.ids.end()||pool.actors[size_t(member-pool.ids.begin())]!=o.actor
       ||!api.findActor||api.findActor(o.id)!=o.actor)throw std::runtime_error("owned actor identity changed; nothing released");
#else
    (void)member;
#endif
    const int32_t index=listed(s,base,o.id),n=get<int32_t>(s,base+ReinforceIds,-1);
    if(index<0||n<=0||n>4096
#ifndef MUTANT_WARRIOR_CAMP
       ||mapSlot(s,base+ReinforceCamps,CampEntry,o.id)>=0
#endif
      )throw std::runtime_error("owned reinforcement missing or now belongs to a camp");
    // Validate every list/map before calling release; a failed read must not look like an empty map.
#ifndef MUTANT_WARRIOR_LISTS
    for(auto list:{ReinforceIds,ReinforceHashes,ReinforceLifetimes}){uint64_t data=0;int32_t count=0,capacity=0;uint32_t value=0;
        if(!s.read(base+list,&count,4)||count!=n||!s.read(base+list+4,&capacity,4)||capacity<n
           ||!s.read(base+list+8,&data,8)||!data||!s.read(data+4*uint64_t(n-1),&value,4)||!s.read(data+4*uint64_t(index),&value,4))throw std::runtime_error("reinforcement lists unreadable/inconsistent");}
    for(auto map:{ReinforceCamps,ReinforceRoutes}){uint64_t data=0;int32_t count=0,capacity=0;
        if(!s.read(base+map,&data,8)||!s.read(base+map+8,&count,4)||!s.read(base+map+12,&capacity,4)
           ||count<0||capacity<0||count>capacity||(capacity&&(capacity&(capacity-1)))||capacity>4096||(capacity&&!data))throw std::runtime_error("reinforcement map unreadable/invalid");
        for(int32_t j=0;j<capacity;++j){uint8_t entry[24]{};const auto stride=map==ReinforceCamps?CampEntry:RouteEntry;
            if(!s.read(data+stride*uint64_t(j),entry,size_t(stride)))throw std::runtime_error("reinforcement map entries unreadable");}}
#endif
    if(!api.release||!api.erase||!api.poke||!api.findActor)throw std::runtime_error("cleanup callbacks unavailable");
#ifndef MUTANT_WARRIOR_RELEASE
    if(!api.release(o.id)||api.findActor(o.id)||get<uint8_t>(s,o.actor+game::GameActor::Live,1))throw std::runtime_error("native release not confirmed; bookkeeping retained");
#else
    api.release(o.id);
#endif
    const auto slot=mapSlot(s,base+ReinforceRoutes,RouteEntry,o.id);if(slot>=0)api.erase(base+ReinforceRoutes,slot);
    for(auto list:{ReinforceIds,ReinforceHashes,ReinforceLifetimes}){const auto data=get<uint64_t>(s,base+list+8);
        if(index!=n-1){const auto last=get<uint32_t>(s,data+4*uint64_t(n-1));api.poke(data+4*uint64_t(index),&last,4);}
        const int32_t less=n-1;api.poke(base+list,&less,4);}
    if(listed(s,base,o.id)>=0||mapSlot(s,base+ReinforceRoutes,RouteEntry,o.id)>=0)throw std::runtime_error("cleanup verification failed");
}
// An Array<u8> of the game (i32 count, i32 capacity, data at +8) of at most MaxWeaponIds bytes.
std::optional<std::vector<uint8_t>> byteArray(const discovery::Sampler& s,uint64_t at){
    int32_t n=0;uint64_t data=0;
    if(!at||!s.read(at,&n,4)||n<0||uint32_t(n)>MaxWeaponIds||!s.read(at+8,&data,8))return std::nullopt;
    std::vector<uint8_t> v(static_cast<size_t>(n));
    if(n&&(!data||!s.read(data,v.data(),v.size())))return std::nullopt;
    return v;
}
std::string idsText(const std::vector<uint8_t>& ids){std::string o="[";for(size_t i=0;i<ids.size();++i)o+=(i?" ":"")+hex(ids[i]);return o+"]";}
// The first id of the list without a valid, complete parameter, as text; empty when each has one. An empty list makes
// the weapon component ask for id 0 in every slot, and a list shorter than its slots in the others (0x2bafb21).
std::string unknownWeapon(const std::vector<uint8_t>& ids,const WarriorNeeds& n){
    auto bad=[&](uint8_t id)->std::string{
        if(std::find(n.table.begin(),n.table.end(),id)==n.table.end())return "names no weapon parameter";
        const auto it=n.bad.find(id);return it==n.bad.end()?std::string():"has an incomplete weapon parameter: "+it->second;};
    if(ids.empty()){const auto b=bad(0);return b.empty()?b:"the list is empty and id 0x0 "+b;}
    for(size_t i=0;i<ids.size();++i)if(const auto b=bad(ids[i]);!b.empty())return "weapon id "+hex(ids[i])+" (slot "+std::to_string(i)+") "+b;
#ifndef MUTANT_WARRIOR_WEAPON_ZERO
    if(n.zero)if(const auto b=bad(0);!b.empty())return "weapon id 0x0 (asked for in every weapon slot past the list, 0x2bafb21; it had a parameter at the keep) "+b;
#endif
    return {};
}
// A new actor's own weapon id list against the table; with needs.set it is first set to the kept ids in place (the
// list has the config's length, which did not change). Empty when every id has a parameter.
std::string actorWeapons(const discovery::Sampler& s,uint64_t actor,const WarriorNeeds& needs,const std::function<void(uint64_t,const void*,size_t)>& poke){
    auto ids=byteArray(s,actor+ActorWeaponIds);
    if(!ids)return "actor+0x378 (weapon ids) unreadable or over "+std::to_string(MaxWeaponIds);
    if(needs.set&&*ids!=needs.want){
        if(ids->size()!=needs.want.size())return "actor+0x378 holds "+std::to_string(ids->size())+" weapon id(s), the keep recorded "+std::to_string(needs.want.size())+": not set in place";
#ifndef MUTANT_WARRIOR_WEAPON_SET
        if(!poke)return "no write available for actor+0x378";
        if(!needs.want.empty())poke(get<uint64_t>(s,actor+ActorWeaponIds+8),needs.want.data(),needs.want.size());
#else
        (void)poke;
#endif
        ids=byteArray(s,actor+ActorWeaponIds);
        if(!ids||*ids!=needs.want)return "actor+0x378 does not read back the weapon ids "+idsText(needs.want);
    }
    if(const auto bad=unknownWeapon(*ids,needs);!bad.empty())return "actor+0x378 "+idsText(*ids)+": "+bad;
    return {};
}
// The game's LOD pass leaves an actor with the byte +0x1086 set alone (0x2ad13b0): no body is made for it.
bool holdUnrealized(const discovery::Sampler& s,uint64_t actor,const std::function<void(uint64_t,const void*,size_t)>& poke){
#ifndef MUTANT_WARRIOR_WEAPON_HOLD
    if(!poke)return false;
    const uint8_t one=1;poke(actor+ActorNoLod,&one,1);
#else
    (void)poke;
#endif
    return get<uint8_t>(s,actor+ActorNoLod)==1;
}
// What the MULE actor's setup must have left in a new actor; empty when all of it is there.
std::string badActor(const discovery::Sampler& s,const WarriorPool& pool,uint64_t actor){
    uint64_t unit=0,stream=0,config=0,unitConfig=0,wantUnitConfig=0,pending=0;
    if(!s.read(actor+game::GameActor::Unit,&unit,8)||!s.read(actor+ActorStream,&stream,8)||!s.read(actor+ActorConfig,&config,8)
       ||!s.read(actor+ActorUnitConfig,&unitConfig,8)||!s.read(actor+ActorPending,&pending,8)
       ||!s.read(pool.unit.resource+MuleUnitConfig,&wantUnitConfig,8))return "actor fields unreadable";
    if(unit!=pool.unit.address)return "actor+0x10 is not the selected unit";
    if(stream!=pool.unit.resource+BodyStream)return "actor+0xb0 is not the resource's body stream";
    if(!config||config!=pool.config)return "actor+0xb8 is not the resource's config";
    if(!unitConfig||unitConfig!=wantUnitConfig)return "actor+0xc0 is not the resource's unit config";
    if(!pending)return "actor+0xe58 (pending spawn record) is null";
    return {};
}
}
const char* weaponName(uint8_t id){
    static const char* const names[]={"None","AssaultRifle","AssaultRifleLv2","AssaultRifleLv3","AssaultRifleLv4","Grenade","BloodGrenade","BloodGrenadeLv1Extend",
        "BloodGrenadeLv2","ElectricalGrenadeLv1","ElectricalGrenadeLv2","ElectricalGrenadePlace","CoatingSpray","SmokeGrenade","SmokeGrenadeLv2","FreezeGrenade",
        "TranquilizerGun","AmnioticFluidGrenade","ExGrenade0","ExGrenade1","ExGrenade1Plus","ExGrenade2","BolaGun","BolaGunLv2","ShotGun","ShotGunLv2","ShotGunLv3",
        "HandGun","HandGunLv2","HandGunLv3","BloodHandGun","BloodHandGunLv2","AmelieHandGun","C4","GazerBalloon","SamBall","SamBallLv2","Builder","BuilderLv2",
        "Grenader","AirBurstGrenader","Strand","RubberAssaultRifle","RubberAssaultRifleLv2","RubberAssaultRifleLv3","RubberAssaultRifleLv4","RubberShotGun",
        "RubberShotGunLv2","RubberShotGunLv3","Ladder","LadderLv2","Rope","RopeLv2","RopeLv3","StickyGun","FourConsecutiveMissile","SpreadMissile","HologramDevice",
        "Urination","EnemyAssaultRifle","HiggsAssaultRifle","MultiRod","SlipGrenader","EnemyRubberAssaultRifle","Ww1Rifle","Ww1ShotGun","Ww1Grenade","Ww1MachineGun",
        "Ww2SubmachineGun","Ww2Rifle","Ww2Missile","Ww2SmokeGrenade","VietnamAssault","VietnamAssaultWithGrenader","VietnamMachinegun","VietnamGrenade","CliffRifle",
        "AfghanRifle","HiggsKnife","DemensAssaultRifle","DemensShotGun","TrekkingPole","Ww2MissileType2","EnemyGrenade","Ww2Grenade","AfghanGrenade",
        "Ww2AirPlaneMachinegun","Ww2HeavyMachinegun","DemensElectricalGrenade","_","MaserGun","CliffHandGun","RubberFixedGun"};
    return id<sizeof names/sizeof *names?names[id]:"unknown";
}
namespace {
std::string weaponText(uint16_t id){return hex(id)+" ("+weaponName(uint8_t(id))+")";}
uint64_t weaponFind(const std::vector<std::pair<uint16_t,uint64_t>>& table,uint16_t id){
    for(const auto& e:table)if(e.first==id)return e.second;   // the first match, as the game's walks take it
    return 0;
}
}
WeaponTables weaponTables(const discovery::Sampler& s,uint64_t base){
    WeaponTables t;
    if(!s.read(base+WeaponSystemSlot,&t.system,8)||!t.system){t.why="no weapon system (*(image+0x7beb0f8))";return t;}
    struct One{uint64_t at,type;std::vector<std::pair<uint16_t,uint64_t>>* out;const char* what;bool wide;};
    for(const auto& o:{One{WeaponTableCount,WeaponParameterType,&t.weapons,"weapon",false},One{WeaponMagazineTable,MagazineParameterType,&t.magazines,"magazine",false},
        One{WeaponProjectileTable,ProjectileParameterType,&t.projectiles,"projectile",false},One{WeaponPartsTable,PartsParameterType,&t.parts,"parts",false},
        One{WeaponAttackTable,AttackParameterType,&t.attacks,"attack",true}}){
        int32_t n=0;uint64_t data=0;
        if(!s.read(t.system+o.at,&n,4)||n<0||uint32_t(n)>MaxWeaponTable||!s.read(t.system+o.at+8,&data,8)||(n&&!data)||(!n&&o.at==WeaponTableCount)){
            t.why=std::string("the ")+o.what+" parameter table (system+"+hex(o.at)+") is empty, unreadable or over "+std::to_string(MaxWeaponTable);return t;}
        for(int32_t i=0;i<n;++i){uint64_t parameter=0;uint16_t id=0;
            if(!s.read(data+8*uint64_t(i),&parameter,8)||!parameter
#ifndef MUTANT_WARRIOR_WEAPON_TABLE
               ||reflectedType(s,base,parameter)!=o.type
#endif
               ||!s.read(parameter+WeaponParameterId,&id,o.wide?2:1)){t.why=std::string("entry ")+std::to_string(i)+" of the "+o.what+" parameter table is not a "+o.what+" parameter";return t;}
            o.out->push_back({id,parameter});}}
    t.read=true;return t;
}
std::string weaponIncomplete(const discovery::Sampler& s,const WeaponTables& t,uint8_t id){
    const uint64_t parameter=weaponFind(t.weapons,id);
    if(!parameter)return "names no weapon parameter";
#ifndef MUTANT_WARRIOR_WEAPON_COMPLETE
    const auto magazines=byteArray(s,parameter+ParameterMagazines),sub=byteArray(s,parameter+ParameterSubMagazines),parts=byteArray(s,parameter+ParameterParts);
    if(!magazines||!sub||!parts)return "its magazine or parts lists (+0x148, +0x158, +0xa8) are unreadable";
    if(magazines->size()+sub->size()>MaxMagazines)return "it lists "+std::to_string(magazines->size()+sub->size())+" magazines, a weapon slot holds "+std::to_string(MaxMagazines);
    for(const auto* list:{&*magazines,&*sub})for(const auto m:*list){
        const uint64_t magazine=weaponFind(t.magazines,m);uint8_t projectile=0;uint16_t attack=0;
        if(!magazine)return "magazine id "+hex(m)+" has no magazine parameter";
        if(!s.read(magazine+MagazineProjectile,&projectile,1))return "magazine "+hex(m)+" is unreadable";
        const uint64_t p=weaponFind(t.projectiles,projectile);
        if(!p)return "projectile id "+hex(projectile)+" of magazine "+hex(m)+" has no projectile parameter";
        if(!s.read(p+ProjectileAttack,&attack,2))return "projectile "+hex(projectile)+" is unreadable";
        if(!weaponFind(t.attacks,attack))return "attack id "+hex(attack)+" of projectile "+hex(projectile)+" has no attack parameter";}
    for(const auto part:*parts)if(!weaponFind(t.parts,part))return "weapon part id "+hex(part)+" has no parts parameter";
#endif
    return {};
}
std::string weaponsMissing(const discovery::Sampler& s,uint64_t base,const std::vector<uint8_t>& ids){
    const auto t=weaponTables(s,base);
    if(!t.read)return "the weapon system's parameter tables are unreadable or not of weapon parameters: "+t.why;
    for(const auto id:ids)if(const auto bad=weaponIncomplete(s,t,id);!bad.empty())return "weapon id "+weaponText(id)+" "+(bad=="names no weapon parameter"?bad:"has an incomplete weapon parameter: "+bad);
    return {};
}
namespace {
// The component resources of an entity resource (Array at +0x90): empty when the array is sound (no element null
// or uncounted). A weapon entity resource has no model of its own (live 2026-11-24: +0x48, +0x58 and +0x68 read
// null on the soldiers' rifle while the replay used it); its components are what an entity is made of.
std::string entityComponentsBad(const discovery::Sampler& s,uint64_t base,uint64_t entity){
    uint32_t count=0;uint64_t data=0;
    if(!s.read(entity+EntityComponents,&count,4)||!s.read(entity+EntityComponents+8,&data,8)||count>MaxComponents||(count&&!data))return "its component array (+0x90) is unreadable or over "+std::to_string(MaxComponents);
    for(uint32_t i=0;i<count;++i){uint64_t c=0;uint32_t n=0;
        const bool ok=s.read(data+8*uint64_t(i),&c,8)&&c&&rvaOf(s,base,c)&&rvaOf(s,base,c)<0x10000000&&s.read(c+RefCount,&n,4)&&n;
        if(!ok)return "its component resource "+std::to_string(i)+" of "+std::to_string(count)+" is null or not a counted object (cleared by an unload)";}
    return {};
}
// One line about an entity resource: vtable, references, components.
std::string entityText(const discovery::Sampler& s,uint64_t base,uint64_t entity){
    if(!entity)return "0x0";
    const auto bad=entityComponentsBad(s,base,entity);
    return hex(entity)+" vtable "+hex(rvaOf(s,base,entity))+" references "+field<uint32_t>(s,entity+RefCount)+" components "+field<uint32_t>(s,entity+EntityComponents)+(bad.empty()?std::string(" (sound)"):" ("+bad+")")+" model (+0x58) "+pointerField(s,entity+EntityModel);
}
// Why the object a stream loaded cannot stand in for the held entity resource; empty when it can: a counted object
// of the held one's class with its ObjectUUID and sound components.
std::string streamedBad(const discovery::Sampler& s,uint64_t base,uint64_t loaded,uint64_t held){
    std::array<uint8_t,16> a{},b{};
    if(!rvaOf(s,base,loaded)||rvaOf(s,base,loaded)>=0x10000000||!refs(s,loaded))return "it is not a counted engine object";
#ifndef MUTANT_WARRIOR_WEAPON_STREAM_CLASS
    if(rvaOf(s,base,loaded)!=rvaOf(s,base,held))return "its class (vtable "+hex(rvaOf(s,base,loaded))+") is not the held entity resource's ("+hex(rvaOf(s,base,held))+")";
    if(!s.read(loaded+8,a.data(),16)||!s.read(held+8,b.data(),16)||a!=b)return "its ObjectUUID is not the held entity resource's";
#else
    (void)a;(void)b;(void)held;
#endif
    return entityComponentsBad(s,base,loaded);
}
}
uint64_t streamLoaded(const discovery::Sampler& s,uint64_t ref){
    uint64_t h=0,entry=0,flags=0,object=0;
    if(!ref||!s.read(ref,&h,8)||!h||!s.read(h,&entry,8)||!entry||!s.read(h+8,&flags,8)||!((flags>>52)&0x80)||!s.read(entry+0x20,&object,8))return 0;
    return object;
}
std::string weaponEntityBad(const discovery::Sampler& s,uint64_t base,const WeaponTables& t,const KeptWarrior* kept,uint8_t id){
    if(!id)return {};   // the equip does nothing for a slot whose id is 0 (0x2bac8f1)
    const uint64_t parameter=weaponFind(t.weapons,id);uint64_t entity=0;uint32_t count=0;
    if(!parameter)return "names no weapon parameter";
    if(!s.read(parameter+ParameterEntity,&entity,8))return "its entity resource (+0x80) is unreadable";
    if(!entity)return "its entity resource (+0x80) is null: no weapon entity would be made and the MULE weapon component reads it untested (0x2af28f2)";
    const uint64_t vt=rvaOf(s,base,entity);
    if(!vt||vt>=0x10000000||!s.read(entity+RefCount,&count,4)||!count)return "its entity resource "+hex(entity)+" is not a counted engine object";
    if(const auto bad=entityComponentsBad(s,base,entity);!bad.empty())return "its entity resource "+hex(entity)+": "+bad;
    // A parameter the restore registered: its file is not loaded, so only the object the mod's stream loaded is
    // known to the streaming manager (0x291b0b0 reads the new entity's resolved resource untested).
    if(kept)for(const auto& w:kept->weapons)if(!w.projectile&&w.object==parameter&&w.registered){
        for(const auto& stream:kept->weaponStreams)if(stream.parameter==parameter&&stream.set==entity&&streamLoaded(s,stream.ref)==entity)return {};
        return "its entity resource "+hex(entity)+" is not the object a stream of the restore has loaded (a new weapon entity's resource would not resolve, 0x291b0b0)";}
    return {};
}
WarriorNeeds warriorNeeds(const discovery::Sampler& s,uint64_t base,uint64_t config,const KeptWarrior* kept,int weapon){
    WarriorNeeds n;
    if(const auto t=weaponTables(s,base);t.read){n.tableRead=true;
        for(const auto& e:t.weapons){const auto id=uint8_t(e.first);
            if(std::find(n.table.begin(),n.table.end(),id)!=n.table.end())continue;
            n.table.push_back(id);
            if(const auto bad=weaponIncomplete(s,t,id);!bad.empty())n.bad[id]=bad;
#ifndef MUTANT_WARRIOR_WEAPON_ENTITY_GUARD
            else if(const auto entity=weaponEntityBad(s,base,t,kept,id);!entity.empty())n.bad[id]=entity;
#endif
            }}
    else n.missing.push_back("the weapon system's parameter tables (*(image+0x7beb0f8)+0x10..+0x60) are unreadable or not of weapon parameters: "+t.why);
    if(const auto ids=config?byteArray(s,config+ConfigWeaponIds):std::nullopt){n.config=*ids;n.configRead=true;}
    else n.missing.push_back("the config's weapon ids (config+0x20) are unreadable or over "+std::to_string(MaxWeaponIds));
    if(!n.tableRead||!n.configRead)return n;
    n.want=n.config;
    const bool recorded=kept&&kept->weaponIdsRead&&kept->config==config;
    n.zero=recorded&&kept->zeroAtKeep;
    // One weapon id for every slot of the list: only a list of the config's length can be set in place.
    auto forced=[&](int id,const std::string& whose){
        if(id<0||id>0xff||n.config.empty()){n.missing.push_back(whose+" weapon "+hex(uint32_t(id))+" cannot be set: the config lists no weapon id (an actor's list is set in place)");return false;}
        const std::vector<uint8_t> want(n.config.size(),uint8_t(id));
#ifndef MUTANT_WARRIOR_WEAPON_FORCED
        if(const auto bad=unknownWeapon(want,n);!bad.empty()){n.missing.push_back(whose+" weapon "+weaponText(uint16_t(id))+": "+bad);return false;}
#endif
        n.want=want;n.set=n.forced=true;return true;};
    if(weapon>=0){forced(weapon,"the given");return n;}
    if(recorded&&kept->weaponIds!=n.config){
        // The actor's list is made with the config's count, so only a list of the same length can be set in place.
        const auto bad=unknownWeapon(kept->weaponIds,n);
        if(kept->weaponIds.size()!=n.config.size())n.missing.push_back("the config's weapon ids read "+idsText(n.config)+" and were "+idsText(kept->weaponIds)+" at the keep: another length, an actor's list cannot be set in place");
        else if(!bad.empty())n.missing.push_back("the weapon ids recorded at the keep "+idsText(kept->weaponIds)+": "+bad+" here");
        else{n.set=true;n.want=kept->weaponIds;}
    }
    else if(const auto bad=unknownWeapon(n.config,n);!bad.empty())n.missing.push_back("the config's weapon ids "+idsText(n.config)+": "+bad);
    // The keep's fallback (warriorkeep weapon=0xNN): used only when the unit's own weapon cannot be made here.
    if(!n.missing.empty()&&kept&&kept->fallback>=0&&kept->config==config){
        const auto own=n.missing;n.missing.clear();
        if(!forced(kept->fallback,"the keep's fallback"))n.missing.insert(n.missing.begin(),own.begin(),own.end());}
    // A kept unit in the world whose own weapon cannot be made: a weapon the world's table holds, complete and with
    // a loaded entity resource (the first of DefaultWorldWeapons), unless a weapon was named here or at the keep.
#ifndef MUTANT_WARRIOR_WEAPON_DEFAULT
    if(!n.missing.empty()&&recorded&&kept->fallback<0&&!n.config.empty())for(const auto id:DefaultWorldWeapons){
        const std::vector<uint8_t> want(n.config.size(),id);
        if(!unknownWeapon(want,n).empty())continue;
        n.missing.clear();n.want=want;n.set=n.forced=n.chosen=true;break;}
#endif
    return n;
}
std::string warriorNeedsText(uint64_t config,const KeptWarrior* kept,const WarriorNeeds& n){
    std::string o="weapon ids of config "+hex(config)+" "+(n.configRead?idsText(n.config):std::string("unreadable"));
    if(kept&&kept->weaponIdsRead)o+=", at the keep "+idsText(kept->weaponIds)+(n.configRead?(kept->weaponIds==n.config?" (the same)":" (CHANGED)"):"");
    o+=", weapon parameters "+(n.tableRead?std::to_string(n.table.size()):std::string("unreadable"));
    if(n.set)o+="; each new actor's list (actor+0x378) is set to "+(n.forced?idsText(n.want)+" "+weaponName(n.want.empty()?0:n.want[0])+(n.chosen?" (a world weapon chosen because the unit's own cannot be made here)":" (weapon=0xNN, here or at the keep)"):std::string("the kept ids"))+" before it can be realized";
    if(n.missing.empty())return o+"; nothing missing";
    o+="; MISSING: ";for(size_t i=0;i<n.missing.size();++i)o+=(i?"; ":"")+n.missing[i];
    return o;
}
std::vector<uint32_t> requestWarriors(const discovery::Sampler& s,uint64_t base,ReinforceFn fn,FreeFn free,uint64_t path,uint32_t n,uint64_t resource){
    const auto p=warriorPool(s,base,resource);warriorPath(s,base,path);
#ifndef MUTANT_WARRIOR_NATIVE_ROOM
    if(!n||n>MaxWarriors||n>warriorFree(p))throw std::runtime_error("selected warrior unit no longer has requested capacity");
#endif
#ifdef MUTANT_WARRIOR_FORWARD
    resource=0;
#endif
    return request(fn,free,path,n,resource,p.config,p.variation,"coop-warrior");
}
void warriorAt(const discovery::Sampler& s,uint64_t base,const Command& c,const MuleApi& api,WarriorState& state,const Log& log){
    auto refuse=[&](const std::string& why){log("SPAWN warriorat refused: "+why+"\n");};
    try{
#ifndef MUTANT_WARRIOR_INPUT
        if(c.verb!=Verb::WarriorAt||!c.hasAt||!finite(c.at)||!c.count||c.count>MaxWarriors)throw std::runtime_error("count 1.."+std::to_string(MaxWarriors)+" and finite X Y Z required");
#endif
        if(!api.paths||!api.reinforceSelected||!api.findActor||!api.move)throw std::runtime_error("validated native callbacks unavailable");
#ifndef MUTANT_WARRIOR_LIMIT
        if(state.owned.size()+c.count>MaxWarriors)throw std::runtime_error("owned warrior limit "+std::to_string(MaxWarriors)+"; warriorrelease first");
#endif
        uint64_t resource=c.address;
        // Without an address: the kept resource (humanloaded hands each era's load over as the keep for its call; live
        // hm1: with WW1 soldiers out, the WW2 load's call found two battle resources and was refused), else the only one.
#ifndef MUTANT_WARRIOR_AT_SCAN
        if(!resource&&state.kept)resource=state.kept->resource;
#endif
        if(!resource){for(const auto& u:readUnits(s,base)){
            if(u.vtable!=game::DSMuleGameActorUnit::Vtable||reflectedType(s,base,u.resource)!=MuleResourceType||get<uint8_t>(s,u.resource+0x58,0xff)!=4)continue;
            if(resource)throw std::runtime_error("multiple battle warrior resources; select a humaninv resource address");
            resource=u.resource;}}
#ifndef MUTANT_WARRIOR_AT_KEPT
        // A kept resource must still be the kept object: its unit may be one warriorrestore made from it.
        if(state.kept&&resource==state.kept->resource)if(auto why=warriorIntact(s,base,*state.kept);!why.empty())throw std::runtime_error("the kept warrior resource cannot be used: "+why);
#endif
        const auto pool=warriorPool(s,base,resource);
        log("SPAWN warriorat resource "+hex(resource)+" UUID "+fullUuid(s,resource+game::BtUnitResource::Original)+" unit "+hex(pool.unit.address)+" pool "+std::to_string(pool.unit.pool)+" live "+std::to_string(pool.unit.live)+" free "+std::to_string(warriorFree(pool))+" config "+hex(pool.config)+" variation "+hex(pool.variation)+" body loaded\n");
#ifndef MUTANT_WARRIOR_ROOM
        if(c.count>warriorFree(pool))throw std::runtime_error("selected warrior unit lacks requested capacity");
#endif
        // What the body's realization reads untested (0x2ac07c0): no request while any of it is missing.
        const KeptWarrior* kept=state.kept&&resource==state.kept->resource?&*state.kept:nullptr;
        const auto needs=warriorNeeds(s,base,pool.config,kept,c.weapon);
        log("SPAWN warriorat realization: "+warriorNeedsText(pool.config,kept,needs)+"\n");
#ifndef MUTANT_WARRIOR_WEAPON_CONFIG
        if(!needs.missing.empty())throw std::runtime_error("the body's weapon component would fault (0x293a5c1): "+needs.missing.front());
#endif
        uint64_t usePath=0;
        struct Borrowed {uint64_t node=0;Vec3 was{};};std::vector<Borrowed> borrowed;
#ifndef MUTANT_WARRIOR_OWN_PATH_BORROWS
        if(c.patrolPath){
            warriorPath(s,base,c.patrolPath);
            uint32_t n=0;uint64_t array=0,n0=0;Vec3 first{};
            if(!s.read(c.patrolPath+PathNodes,&n,4)||n<2||!s.read(c.patrolPath+PathNodeArray,&array,8)||!array
               ||!s.read(array,&n0,8)||!n0||!s.read(n0+NodePosition,first.data(),24)||!finite(first))
                throw std::runtime_error("mod-owned patrol path lacks readable nodes");
            usePath=c.patrolPath;
            log("SPAWN warriorat mod-owned patrol "+hex(usePath)+" nodes "+std::to_string(n)+" first "+text(first)+"; no world path borrowed; guards passed, requesting "+std::to_string(c.count)+"\n");
        } else
#endif
        {
            const auto paths=api.paths();const auto path=nearestPath(s,paths,c.at);
            if(!path)throw std::runtime_error("no loaded patrol path with readable first node");
            warriorPath(s,base,path->address);
            usePath=path->address;
            log("SPAWN warriorat patrol "+hex(usePath)+" first "+text(path->first)+"; native creates at node 0 before move; guards passed, requesting "+std::to_string(c.count)+"\n");
            // Made at the point (live sc4/pr1: made at the nearest path's first node, 200 m off, then moved): the request
            // takes its spawn transform from node 0 (and 1) of the path, read once in the call (game_offsets.md "Loaded
            // patrol paths"); those nodes are put at the point for the call and put back right after it, read back.
            uint64_t array=0;uint32_t n=0;
            if(api.poke&&s.read(usePath+PathNodes,&n,4)&&n&&s.read(usePath+PathNodeArray,&array,8)&&array)
                for(uint32_t i=0;i<std::min<uint32_t>(n,2);++i){Borrowed b;if(s.read(array+8*i,&b.node,8)&&b.node&&s.read(b.node+NodePosition,b.was.data(),24))borrowed.push_back(b);}
        }
        auto giveBack=[&]{
#ifndef MUTANT_WARRIOR_NODES_KEPT
            for(const auto& b:borrowed)api.poke(b.node+NodePosition,b.was.data(),24);
#endif
            bool back=true;for(const auto& b:borrowed){Vec3 now{};back=back&&s.read(b.node+NodePosition,now.data(),24)&&now==b.was;}
            if(!back)log("SPAWN warriorat: the patrol path's first nodes did NOT read back as they were\n");};
#ifndef MUTANT_WARRIOR_NODES_FAR
        for(size_t i=0;i<borrowed.size();++i){Vec3 at=c.at;at[0]+=2.0*double(i);api.poke(borrowed[i].node+NodePosition,at.data(),24);}
#endif
        if(!borrowed.empty())log("SPAWN warriorat: the patrol path's node 0"+std::string(borrowed.size()>1?" and 1":"")+" put at the point for the request (put back after it)\n");
        std::vector<uint32_t> ids;
        try{ids=api.reinforceSelected(usePath,c.count,resource);}catch(...){giveBack();throw;}
        giveBack();
        // Every new id is recorded before any is moved: a failure on one must leave all of them to warriorrelease.
        std::vector<WarriorOwned> fresh;
        for(auto id:ids){
            auto it=std::find(pool.ids.begin(),pool.ids.end(),id);
            if(it==pool.ids.end()||pool.live[size_t(it-pool.ids.begin())]){refuse("returned ID was not a free slot of the selected unit, not owned here: "+hex(id));continue;}
            if(std::any_of(state.owned.begin(),state.owned.end(),[&](const WarriorOwned& o){return o.id==id;}))continue;
            fresh.push_back({id,pool.actors[size_t(it-pool.ids.begin())],pool.unit.address,resource,pool.unit.uuid});
#ifndef MUTANT_WARRIOR_LEDGER
            state.owned.push_back(fresh.back());
#endif
        }
        for(size_t i=0;i<fresh.size();++i){const auto id=fresh[i].id;const auto actor=fresh[i].actor;
            try{
#ifndef MUTANT_WARRIOR_LOOKUP
                if(api.findActor(id)!=actor||get<uint8_t>(s,actor+game::GameActor::Live)!=1||listed(s,base,id)<0){refuse("new ID lookup/live/reinforcement list mismatch; not moved, retained for cleanup: "+hex(id));continue;}
#endif
                // Never leave an actor the game's own update would fault on: released at once, and when the release
                // fails held without a LOD, so the unit's update makes no body for it.
                auto discard=[&](const std::string& bad){
                    try{releaseOwned(s,base,api,fresh[i]);
                        state.owned.erase(std::remove_if(state.owned.begin(),state.owned.end(),[&](const WarriorOwned& o){return o.id==id;}),state.owned.end());
                        refuse("id "+hex(id)+" made in a bad state ("+bad+"): released at once");}
                    catch(const std::exception& e){
                        const bool held=holdUnrealized(s,actor,api.poke);
                        refuse("id "+hex(id)+" made in a bad state ("+bad+") and NOT released ("+e.what()+"): "+(held?"held without a LOD (actor+0x1086 = 1), ":"NOT held without a LOD, ")+"retained for warriorrelease");}};
#ifndef MUTANT_WARRIOR_POINTERS
                // Its setup pointers must be the resource's: its body and AI read them every frame.
                if(const auto bad=badActor(s,pool,actor);!bad.empty()){discard(bad);continue;}
#endif
#ifndef MUTANT_WARRIOR_WEAPON_ACTOR
                // Each id of its weapon list must have a weapon parameter before the unit's update can make its body.
                if(const auto bad=actorWeapons(s,actor,needs,api.poke);!bad.empty()){discard(bad);continue;}
#endif
                auto at=c.at;
                if(fresh.size()>1){const double a=6.283185307179586*double(i)/double(fresh.size());at[0]+=RingMetres*std::cos(a);at[1]+=RingMetres*std::sin(a);}
                const bool moved=api.move(actor,at);
#ifdef MUTANT_WARRIOR_LEDGER
                state.owned.push_back(fresh[i]);
#endif
                log("SPAWN warriorat id "+hex(id)+" kind "+std::to_string((id>>13)&0xff)+" actor "+hex(actor)+" moved "+std::to_string(moved)+" LOD "+field<uint32_t>(s,actor+game::GameActor::Lod)+" weak body "+pointerField(s,actor+game::GameActor::EntityWeak)+" config "+pointerField(s,actor+ActorConfig)+" unit config "+pointerField(s,actor+ActorUnitConfig)+" weapon ids "+idsText(byteArray(s,actor+ActorWeaponIds).value_or(std::vector<uint8_t>{}))+(needs.chosen?" (set to a world weapon)":needs.forced?" (set to the given weapon)":needs.set?" (set to the kept ids)":"")+"; the unit's own update realizes it within 680 m (236 m while a catcher fight runs): warriorbody after a few seconds\n");
            }catch(const std::exception& e){refuse("id "+hex(id)+" not moved ("+e.what()+"); retained for cleanup");}
        }
        log("SPAWN warriorat requested "+std::to_string(c.count)+" returned "+std::to_string(ids.size())+"; owned key coop-warrior count "+std::to_string(state.owned.size())+"\n");
    }catch(const std::exception& e){refuse(e.what());}
}
void warriorRelease(const discovery::Sampler& s,uint64_t base,const MuleApi& api,WarriorState& state,const Log& log){
    if(state.owned.empty()){log("SPAWN warriorrelease: no owned warriors\n");return;}
    for(auto it=state.owned.begin();it!=state.owned.end();){
        try{
            const auto o=*it;releaseOwned(s,base,api,o);
            log("SPAWN warriorrelease id "+hex(o.id)+": native lookup gone, route/camp/list entries gone\n");
            it=state.owned.erase(it);
        }catch(const std::exception& e){log("SPAWN warriorrelease refused id "+hex(it->id)+": "+e.what()+"\n");++it;}
    }
}
// ---- Warriors in the open world: keep, restore, drop, realization ----
int bodyStream(const discovery::Sampler& s,uint64_t resource){
    uint64_t h=0,entry=0,a=0,b=0;
    if(!resource||!s.read(resource+BodyStream,&h,8)||!h||!s.read(h,&entry,8)||!entry)return 0;
    if(bodyData(s,resource))return 2;
    // 0x1de1350: no link while both the entry's +0x10 and +0x18 are null.
    if(!s.read(entry+0x10,&a,8)||!s.read(entry+0x18,&b,8))return 0;
    return a||b?1:0;
}
namespace {
// The unit made from exactly this resource object (0x22facd0 and 0x22fb000 compare unit+0x80 by address), and how
// many units carry its UUID (0x22fac00, the reinforcement request's lookup, matches by UUID). False when unreadable.
struct WarriorUnits { uint64_t unit=0;uint32_t sameUuid=0,pool=0,live=0; };
bool warriorUnits(const discovery::Sampler& s,uint64_t base,uint64_t resource,const std::array<uint8_t,16>& uuid,WarriorUnits& out){
    uint64_t m=0,array=0;int32_t count=0;out={};
    if(!s.read(base+game::GameActorManager::Slot,&m,8)||!m||!s.read(m+game::GameActorManager::UnitCount,&count,4)||count<0||count>int32_t(MaxUnits)
       ||!s.read(m+game::GameActorManager::Units,&array,8)||(count&&!array))return false;
    for(int32_t i=0;i<count;++i){
        uint64_t u=0,r=0;std::array<uint8_t,16> id{};
        if(!s.read(array+8*uint64_t(i),&u,8))return false;
        if(!u)continue;
        if(!s.read(u+game::GameActorUnit::Resource,&r,8))return false;
        if(!r)continue;
        if(!s.read(r+game::BtUnitResource::Original,id.data(),16))return false;
        if(id==uuid)++out.sameUuid;
        if(r!=resource)continue;
        if(out.unit)return false;
        uint64_t actors=0;out.unit=u;
        if(!s.read(u+game::GameActorUnit::ActorCount,&out.pool,4)||out.pool>MaxPool||!s.read(u+game::GameActorUnit::Actors,&actors,8)||(out.pool&&!actors))return false;
        for(uint32_t j=0;j<out.pool;++j){uint64_t a=0;uint8_t live=0;
            if(!s.read(actors+8*uint64_t(j),&a,8)||!a||!s.read(a+game::GameActor::Live,&live,1))return false;
            if(live)++out.live;}
    }
    return true;
}
bool imageObject(const discovery::Sampler& s,uint64_t base,uint64_t object){const uint64_t vt=rvaOf(s,base,object);return vt&&vt<0x10000000;}
// A held object that is still that object with a reference.
bool heldWarrior(const discovery::Sampler& s,uint64_t base,const KeptWarrior& k,uint64_t object){
    if(!object)return false;
    for(const auto& h:k.held)if(h.object==object&&rvaOf(s,base,object)==h.vtable&&refs(s,object))return true;
    return false;
}
// One reference of the kept resource against the keep: as kept, null with its object still held (the unload cleared
// it: restorable), null with the object gone, another object, or unreadable.
// Gone: an array element whose array no longer has the storage it had (nothing to write to; never a refusal).
enum class SlotNow:uint8_t {Kept,Restorable,Unheld,Other,Unreadable,Gone};
// The object that holds a slot is still the object it was: the kept resource, or a held object.
bool slotOwner(const discovery::Sampler& s,uint64_t base,const KeptWarrior& k,const WarriorSlot& l){
    return l.owner==k.resource?rvaOf(s,base,k.resource)==k.resourceVtable&&refs(s,k.resource)!=0:heldWarrior(s,base,k,l.owner);
}
SlotNow slotNow(const discovery::Sampler& s,uint64_t base,const KeptWarrior& k,const WarriorSlot& l,uint64_t& now){
    now=0;
    if(!slotOwner(s,base,k,l))return SlotNow::Unreadable;
#ifndef MUTANT_WARRIOR_SLOT_ARRAY
    if(l.array)
#else
    if(false)
#endif
    {uint32_t count=0;uint64_t data=0;
        if(!s.read(l.owner+l.array,&count,4)||!s.read(l.owner+l.array+8,&data,8))return SlotNow::Unreadable;
        if(count!=l.arrayCount||data!=l.arrayData)return SlotNow::Gone;}
    if(!s.read(l.at,&now,8))return SlotNow::Unreadable;
    if(now==l.object)return SlotNow::Kept;
    if(now)return SlotNow::Other;
    return heldWarrior(s,base,k,l.object)?SlotNow::Restorable:SlotNow::Unheld;
}
std::string slotText(const discovery::Sampler& s,uint64_t base,const KeptWarrior& k,const WarriorSlot& l){
    uint64_t now=0;
    switch(slotNow(s,base,k,l,now)){
        case SlotNow::Kept:return {};
        case SlotNow::Restorable:return l.what+" is null and its object "+hex(l.object)+" is held";
        case SlotNow::Unheld:return l.what+" is null and its object "+hex(l.object)+" is no longer held";
        case SlotNow::Other:return l.what+" names another object "+hex(now)+" ("+hex(l.object)+" at the keep)";
        case SlotNow::Gone:return l.what+" is in an array that changed (its storage is not the kept one): left alone";
        default:return l.what+" is unreadable";}
}
}
std::string warriorSame(const discovery::Sampler& s,uint64_t base,const KeptWarrior& k){
    if(!k.resource)return "nothing kept";
    if(rvaOf(s,base,k.resource)!=k.resourceVtable||reflectedType(s,base,k.resource)!=MuleResourceType)return "the unit resource's vtable changed (freed or reused)";
    if(uuidAt(s,k.resource+game::BtUnitResource::Original)!=k.uuid)return "the unit resource's UUID changed";
    if(get<uint8_t>(s,k.resource+0x58,0xff)!=4)return "the unit resource is no longer Warriors_Battle";
    if(!refs(s,k.resource))return "the unit resource's reference count is 0";
    for(const auto& h:k.held)if(rvaOf(s,base,h.object)!=h.vtable||!refs(s,h.object))return h.what+" changed or lost its references";
    return {};
}
std::string warriorIntact(const discovery::Sampler& s,uint64_t base,const KeptWarrior& k){
#ifdef MUTANT_WARRIOR_KEPT_INTACT
    (void)s;(void)base;(void)k;return {};
#else
    if(auto why=warriorSame(s,base,k);!why.empty())return why;
    // A reference that names another object, or a cleared one whose object is gone, is a change; cleared ones whose
    // objects are all held are what the replay's unload leaves: warriorrestore sets them again.
    std::string cleared;size_t nested=0;
    for(const auto& l:k.slots){uint64_t now=0;const auto state=slotNow(s,base,k,l,now);
        if(state==SlotNow::Kept||state==SlotNow::Gone)continue;
        if(state!=SlotNow::Restorable)return (l.owner==k.resource?"the unit resource's ":"")+slotText(s,base,k,l);
        if(l.owner==k.resource)cleared+=(cleared.empty()?"":", ")+l.what;else ++nested;}
    if(!cleared.empty()||nested)return "restorable: "+(cleared.empty()?std::to_string(nested)+" reference(s) of the held objects":cleared)
        +" null after the unload, the object(s) still held (warriorrestore sets them again)"
        +(!cleared.empty()&&nested?"; "+std::to_string(nested)+" reference(s) of the held objects null as well":"");
    return {};
#endif
}

// ---- Weapon parameters of a kept unit: shared by the warrior and the Higgs commands ----
namespace {
bool weaponHeld(const KeptWarrior& k,uint64_t object){return std::any_of(k.held.begin(),k.held.end(),[&](const ArenaHold& h){return h.object==object;});}
// One reference on a counted engine object, read back; false when it is not one or the count did not move.
bool weaponHold(const discovery::Sampler& s,uint64_t base,KeptWarrior& k,const WarriorApi& api,uint64_t object,const std::string& what){
    if(weaponHeld(k,object))return true;
    if(!imageObject(s,base,object)||!refs(s,object)||!api.addRef)return false;
    const uint32_t before=refs(s,object);
#ifndef MUTANT_WARRIOR_WEAPON_KEEP_REF
    api.addRef(object);
#endif
    if(refs(s,object)!=before+1)return false;
    k.held.push_back({object,rvaOf(s,base,object),what});return true;
}
// The references of owner at these offsets, and those of an array of references: each held and its slot recorded.
uint32_t weaponRefs(const discovery::Sampler& s,uint64_t base,KeptWarrior& k,const WarriorApi& api,uint64_t owner,const std::string& what,std::initializer_list<uint64_t> offsets,std::initializer_list<uint64_t> arrays){
    uint32_t n=0;
    auto one=[&](uint64_t at,const std::string& name,uint64_t array,uint64_t data,uint32_t count,bool entity){
        const uint64_t object=get<uint64_t>(s,at);
        if(!object||!weaponHold(s,base,k,api,object,name))return;
        WarriorSlot l;l.owner=owner;l.at=at;l.object=object;l.what=name;l.array=array;l.arrayData=data;l.arrayCount=count;l.entity=entity;k.weaponSlots.push_back(l);++n;};
    for(const auto off:offsets)one(owner+off,what+"'s reference +"+hex(off),0,0,0,false);
    for(const auto array:arrays){uint32_t count=0;uint64_t data=0;
        if(!s.read(owner+array,&count,4)||!s.read(owner+array+8,&data,8)||!count||count>MaxComponents||!data)continue;
        for(uint32_t i=0;i<count;++i)one(data+8*uint64_t(i),what+"'s array +"+hex(array)+" element "+std::to_string(i),array,data,count,false);}
    return n;
}
uint32_t weaponCount(const std::vector<std::pair<uint16_t,uint64_t>>& table,uint64_t object){
    return uint32_t(std::count_if(table.begin(),table.end(),[&](const std::pair<uint16_t,uint64_t>& e){return e.second==object;}));
}
const std::vector<std::pair<uint16_t,uint64_t>>& weaponTableOf(const WeaponTables& t,const KeptWeapon& w){return w.projectile?t.projectiles:t.weapons;}
std::string weaponKind(const KeptWeapon& w){return std::string(w.projectile?"projectile parameter ":"weapon parameter ")+(w.projectile?hex(w.id):weaponText(w.id));}
}
void weaponsKeep(const discovery::Sampler& s,uint64_t base,KeptWarrior& k,const std::vector<uint8_t>& ids,const WarriorApi& api,const Log& log,const std::string& tag){
    auto say=[&](const std::string& row){log("SPAWN "+tag+": "+row+"\n");};
    const auto t=weaponTables(s,base);
    if(!t.read){say("the weapon parameters are NOT held: "+t.why);return;}
    k.zeroAtKeep=weaponFind(t.weapons,0)!=0;
    say("weapon tables: "+std::to_string(t.weapons.size())+" weapon, "+std::to_string(t.magazines.size())+" magazine, "+std::to_string(t.projectiles.size())+" projectile, "+std::to_string(t.parts.size())+" parts, "+std::to_string(t.attacks.size())+" attack parameters");
    std::vector<uint8_t> done;
    for(const auto id:ids){
        if(std::find(done.begin(),done.end(),id)!=done.end())continue;
        done.push_back(id);
        const uint64_t parameter=weaponFind(t.weapons,id);const std::string what="weapon parameter "+weaponText(id);
        if(!parameter){say(what+": none in the table, nothing held");continue;}
        const uint32_t before=refs(s,parameter);
        if(!weaponHold(s,base,k,api,parameter,what)){say(what+" "+hex(parameter)+" is not a counted object or its reference was not verified: not held");continue;}
        if(std::none_of(k.weapons.begin(),k.weapons.end(),[&](const KeptWeapon& w){return w.object==parameter;}))k.weapons.push_back({parameter,id,false,false});
        // Its own references (texts, list item, entity resources, sounds, animation; the extra sounds array).
        uint32_t own=weaponRefs(s,base,k,api,parameter,what,{0x28,0x30,0x38,0x40,0x48,0x58,0x60,0x70,ParameterEntity,0xb8,0xc0,0xc8,0xd0,0xd8,0xe0,0xe8,ParameterInCase},{ParameterExSounds}),deep=0,projectiles=0;
        for(auto& l:k.weaponSlots)if(l.owner==parameter&&(l.at==parameter+ParameterEntity||l.at==parameter+ParameterInCase)){
            l.entity=true;const uint64_t entity=l.object;
            // What a weapon entity resource names: the EntityResource part, then DSWeaponEntityResource's own.
            deep+=weaponRefs(s,base,k,api,entity,what+"'s entity resource",{0x48,0x58,0x68},{EntityComponents});
            if(reflectedType(s,base,entity)==WeaponEntityType)deep+=weaponRefs(s,base,k,api,entity,what+"'s entity resource",{0x110,0x168,0x170,0x178,0x180,0x188,0x190,0x198},{0x100});}
        // The projectile parameters of its magazines come and go with a file as the weapon parameters do.
        const auto magazines=byteArray(s,parameter+ParameterMagazines),sub=byteArray(s,parameter+ParameterSubMagazines);
        if(magazines&&sub)for(const auto* list:{&*magazines,&*sub})for(const auto m:*list){
            const uint64_t magazine=weaponFind(t.magazines,m);uint8_t pid=0;
            if(!magazine||!s.read(magazine+MagazineProjectile,&pid,1))continue;
            const uint64_t projectile=weaponFind(t.projectiles,pid);const std::string name="projectile parameter "+hex(pid);
            if(!projectile||std::any_of(k.weapons.begin(),k.weapons.end(),[&](const KeptWeapon& w){return w.object==projectile;}))continue;
            if(!weaponHold(s,base,k,api,projectile,name))continue;
            k.weapons.push_back({projectile,pid,true,false});++projectiles;
            deep+=weaponRefs(s,base,k,api,projectile,name,{0x28,0x30,0x40,0x48,0x50,0x58,0x60,0x68,0x70},{});}
        const auto bad=weaponIncomplete(s,t,id);
        say(what+" "+hex(parameter)+" held, references "+std::to_string(before)+" -> "+std::to_string(refs(s,parameter))+"; "+std::to_string(own)+" of its references held, entity resource (+0x80) "+pointerField(s,parameter+ParameterEntity)
            +", "+std::to_string(projectiles)+" projectile parameter(s), "+std::to_string(deep)+" reference(s) one level down; "+(bad.empty()?std::string("complete"):"INCOMPLETE here: "+bad));}
}
std::string weaponsRestore(const discovery::Sampler& s,uint64_t base,KeptWarrior& k,const WarriorApi& api,WeaponEntity mode,const Log& log,const std::string& tag){
    const bool entity=mode==WeaponEntity::Held;
    auto say=[&](const std::string& row){log("SPAWN "+tag+": "+row+"\n");};
    if(k.weapons.empty())return {};
    auto t=weaponTables(s,base);
    if(!t.read)return "the weapon parameter tables are unreadable ("+t.why+"): nothing registered";
    // What the table lacks and the mod still holds as the object it kept.
    std::vector<KeptWeapon*> add;
    for(auto& w:k.weapons){
        if(!heldWarrior(s,base,k,w.object)){say(weaponKind(w)+" "+hex(w.object)+" is no longer the held object: not registered");continue;}
        const uint64_t now=weaponFind(weaponTableOf(t,w),w.id);
#ifndef MUTANT_WARRIOR_WEAPON_REGISTER_TWICE
        if(now){say(weaponKind(w)+": the table has "+(now==w.object?std::string("the held object"):"another object "+hex(now))+" ("+(w.registered&&now==w.object?"registered here before":"registered by the game")+"): nothing to register");continue;}
#else
        (void)now;
#endif
        add.push_back(&w);}
    auto adding=[&](uint64_t object){return std::any_of(add.begin(),add.end(),[&](const KeptWeapon* w){return w->object==object;});};
    // The recorded references. Entity resources of a parameter registered here are not used unless asked for:
    // the game makes no weapon entity while the reference is null (0x291af79), and reads a new entity's
    // resource stream untested when it is set (0x291b0b0).
    for(auto& l:k.weaponSlots){uint64_t now=0;const auto slot=slotNow(s,base,k,l,now);
#ifndef MUTANT_WARRIOR_WEAPON_ENTITY
        if(l.entity&&!entity&&adding(l.owner)){
            if(slot==SlotNow::Restorable){say(l.what+" (an entity resource) is null after the unload and stays null: no weapon entity is made (restore with the word entity to set it)");continue;}
            if(slot==SlotNow::Kept&&!l.set&&!l.taken&&api.poke){
                const uint64_t none=0;api.poke(l.at,&none,8);
                if(get<uint64_t>(s,l.at)){say(l.what+" (an entity resource) could not be taken out");continue;}
                l.taken=true;say(l.what+" (an entity resource) taken out of the parameter, its reference kept here: no weapon entity is made (the drop puts it back)");continue;}
            continue;}
#endif
        if(l.entity&&std::any_of(k.weaponStreams.begin(),k.weaponStreams.end(),[&](const WeaponStream& x){return x.set&&x.set==now&&l.at==x.parameter+ParameterEntity;}))continue;   // the streamed object
        if(slot!=SlotNow::Restorable){if(slot!=SlotNow::Kept&&slot!=SlotNow::Gone)say(slotText(s,base,k,l)+": left alone");continue;}
        if(!api.poke||!api.addRef)continue;
        const uint32_t before=refs(s,l.object);
        api.poke(l.at,&l.object,8);api.addRef(l.object);
        const bool written=get<uint64_t>(s,l.at)==l.object,counted=refs(s,l.object)==before+1;
        if(!written||!counted){
            if(written&&!counted){const uint64_t none=0;api.poke(l.at,&none,8);}
            if(!written&&counted&&api.release)api.release(l.object);
            say(l.what+" could not be set to the held "+hex(l.object)+": left null");continue;}
        l.set=true;}
    {size_t set=0,null=0;for(const auto& l:k.weaponSlots){uint64_t now=0;if(l.set)++set;if(slotNow(s,base,k,l,now)==SlotNow::Restorable)++null;}
     say("weapon references: "+std::to_string(k.weaponSlots.size())+" recorded, "+std::to_string(set)+" set again by this command, "+std::to_string(null)+" null");}
    // The weapon entity resource of a parameter registered here: streamed again through a reference of the mod's
    // own, and the loaded object set into the parameter. Until it has loaded the parameter is not registered.
    bool waiting=false;
    if(mode==WeaponEntity::Stream)for(auto it=add.begin();it!=add.end();){
        auto& w=**it;
        if(w.projectile){++it;continue;}
        const auto slot=std::find_if(k.weaponSlots.begin(),k.weaponSlots.end(),[&](const WarriorSlot& l){return l.entity&&l.owner==w.object&&l.at==w.object+ParameterEntity;});
        auto wait=[&](const std::string& why){say(weaponKind(w)+" is NOT registered yet: "+why);it=add.erase(it);waiting=true;};
        if(slot==k.weaponSlots.end()){wait("no entity resource was held for it at the keep (a soldier's weapon needs one: weapon=0xNN instead)");continue;}
        auto stream=std::find_if(k.weaponStreams.begin(),k.weaponStreams.end(),[&](const WeaponStream& x){return x.parameter==w.object;});
        if(stream==k.weaponStreams.end()){
            if(!heldWarrior(s,base,k,slot->object)){wait("its entity resource "+hex(slot->object)+" is no longer the held object");continue;}
            if(!api.streamOpen){wait("the stream natives are missing");continue;}
            const uint64_t ref=api.streamOpen(slot->object);
            if(!ref){wait("no stream could be opened for its entity resource "+hex(slot->object));continue;}
            k.weaponStreams.push_back({ref,w.object,slot->object,0});stream=k.weaponStreams.end()-1;
            say(weaponKind(w)+": entity resource "+hex(slot->object)+" requested again through a stream of its own (linked to the held object, level 7)");}
        const uint64_t loaded=streamLoaded(s,stream->ref);uint64_t now=0;
#ifndef MUTANT_WARRIOR_WEAPON_STREAM_LOADED
        if(!loaded){wait("its entity resource has not streamed yet (the kept readout shows `stream loaded`; then restore again)");continue;}
        if(const auto bad=streamedBad(s,base,loaded,stream->held);!bad.empty()){wait("the streamed object "+entityText(s,base,loaded)+" cannot be used: "+bad);continue;}
#endif
        if(!s.read(slot->at,&now,8)||(now&&now!=loaded)){wait("its entity resource reference names "+hex(now)+": left alone");continue;}
        if(!now){
            if(!api.poke||!api.addRef){wait("the write natives are missing");continue;}
            const uint32_t before=refs(s,loaded);
            api.poke(slot->at,&loaded,8);api.addRef(loaded);
            if(get<uint64_t>(s,slot->at)!=loaded||refs(s,loaded)!=before+1){
                if(get<uint64_t>(s,slot->at)==loaded){const uint64_t none=0;api.poke(slot->at,&none,8);}
                else if(refs(s,loaded)==before+1&&api.release)api.release(loaded);
                wait("the streamed entity resource could not be set");continue;}
            stream->set=loaded;
            say(weaponKind(w)+": entity resource (+0x80) set to the streamed "+hex(loaded)+(loaded==stream->held?" (the held object)":" (a new object)")+": "+entityText(s,base,loaded));}
        ++it;}
    const std::string pending=waiting?"waiting for the weapon entity resource stream(s)":"";
    if(add.empty())return pending;
    // Only a weapon parameter that will be complete is registered: with the projectiles registered beside it.
    {auto after=t;for(const auto* w:add)(w->projectile?after.projectiles:after.weapons).push_back({w->id,w->object});
     for(auto it=add.begin();it!=add.end();){
        const auto bad=(*it)->projectile?std::string():weaponIncomplete(s,after,uint8_t((*it)->id));
        if(bad.empty()){++it;continue;}
        say(weaponKind(**it)+" is NOT registered: it would be incomplete here: "+bad);it=add.erase(it);}}
    if(add.empty())return "no held weapon parameter can be registered complete";
    if(!api.registerWeapons)return "the weapon registration native is missing";
    std::vector<uint64_t> objects;for(auto* w:add){objects.push_back(w->object);w->registered=true;}   // cleanup ownership before the native runs
    k.weaponSystem=t.system;
    const size_t weaponsBefore=t.weapons.size(),projectilesBefore=t.projectiles.size();
    api.registerWeapons(objects);
    t=weaponTables(s,base);
    if(!t.read)return "the weapon parameter tables are unreadable after the registration ("+t.why+")";
    std::string failed;
    for(auto* w:add){const auto n=weaponCount(weaponTableOf(t,*w),w->object);
#ifndef MUTANT_WARRIOR_WEAPON_REGISTER_VERIFY
        if(n!=1){if(!n)w->registered=false;failed+=(failed.empty()?"":", ")+weaponKind(*w)+" is in the table "+std::to_string(n)+" times";continue;}
#else
        (void)n;
#endif
        say(weaponKind(*w)+" "+hex(w->object)+" registered with the game's loaded-objects handler (0x29281f0)");}
    say("weapon parameters "+std::to_string(weaponsBefore)+" -> "+std::to_string(t.weapons.size())+", projectile parameters "+std::to_string(projectilesBefore)+" -> "+std::to_string(t.projectiles.size()));
    return failed.empty()?pending:"registration not verified: "+failed;
}
std::string weaponsDrop(const discovery::Sampler& s,uint64_t base,KeptWarrior& k,const WarriorApi& api,const Log& log,const std::string& tag){
    auto say=[&](const std::string& row){log("SPAWN "+tag+": "+row+"\n");};
    std::vector<uint64_t> objects;
    const bool any=std::any_of(k.weapons.begin(),k.weapons.end(),[](const KeptWeapon& w){return w.registered;});
#ifndef MUTANT_WARRIOR_WEAPON_UNREGISTER_OURS
    if(any)
#else
    if(!k.weapons.empty())
#endif
    {
        auto t=weaponTables(s,base);
        if(!t.read)return "the weapon parameter tables are unreadable ("+t.why+"): the registered parameters and the holds stay";
        if(t.system!=k.weaponSystem&&any){say("the weapon system is another object than at the registration: nothing to unregister");for(auto& w:k.weapons)w.registered=false;}
        else for(auto& w:k.weapons){
#ifndef MUTANT_WARRIOR_WEAPON_UNREGISTER_OURS
            if(!w.registered)continue;
#endif
            if(weaponCount(weaponTableOf(t,w),w.object))objects.push_back(w.object);else{say(weaponKind(w)+" is no longer in the table: nothing to unregister");w.registered=false;}}
        if(!objects.empty()){
            if(!api.unregisterWeapons)return "the weapon unregistration native is missing: the holds stay";
#ifndef MUTANT_WARRIOR_WEAPON_UNREGISTER
            api.unregisterWeapons(objects);
#endif
            t=weaponTables(s,base);
            if(!t.read)return "the weapon parameter tables are unreadable after the unregistration: the holds stay";
            for(auto& w:k.weapons)if(std::find(objects.begin(),objects.end(),w.object)!=objects.end()){
                if(weaponCount(weaponTableOf(t,w),w.object))return weaponKind(w)+" is still in the table after 0x292b820: the holds stay";
                w.registered=false;say(weaponKind(w)+" "+hex(w.object)+" unregistered with the game's removed-objects handler (0x292b820)");}}
    }
    // The streamed entity resources: out of their parameters, their reference given back, the streams closed.
    for(auto& x:k.weaponStreams){
        if(x.set&&api.poke&&api.release&&get<uint64_t>(s,x.parameter+ParameterEntity)==x.set&&refs(s,x.set)){
            const uint64_t none=0;api.poke(x.parameter+ParameterEntity,&none,8);api.release(x.set);}
#ifndef MUTANT_WARRIOR_WEAPON_STREAM_CLOSE
        if(api.streamClose){api.streamClose(x.ref);say("weapon entity resource stream of "+hex(x.held)+" closed (0x1dda190)");}
#endif
    }
    k.weaponStreams.clear();
    for(auto& l:k.weaponSlots){uint64_t now=0;const auto slot=slotNow(s,base,k,l,now);
        if(l.set){
            const bool ours=api.poke&&api.release&&slot==SlotNow::Kept&&refs(s,l.object);
            if(ours){const uint64_t none=0;api.poke(l.at,&none,8);api.release(l.object);}
            l.set=false;}
        if(l.taken){
            // The reference the slot held came with the pointer: back into the slot, or given back.
            if(api.poke&&slot==SlotNow::Restorable){api.poke(l.at,&l.object,8);say(l.what+" put back");}
            else if(api.release&&heldWarrior(s,base,k,l.object)){api.release(l.object);say(l.what+" could not be put back: its reference given back");}
            l.taken=false;}}
    k.weapons.clear();k.weaponSlots.clear();k.weaponSystem=0;
    return {};
}
void weaponsReport(const discovery::Sampler& s,uint64_t base,const KeptWarrior& k,const std::vector<uint8_t>& ids,const Log& log,const std::string& tag,bool entity){
    auto say=[&](const std::string& row){log("SPAWN "+tag+" "+row+"\n");};
    const auto t=weaponTables(s,base);
    if(!t.read){say("weapon tables unreadable: "+t.why);return;}
    std::string all,usable;
    for(const auto& e:t.weapons){all+=(all.empty()?"":", ")+hex(e.first)+" "+weaponName(uint8_t(e.first));
        if(e.first&&weaponIncomplete(s,t,uint8_t(e.first)).empty()&&(!entity||weaponEntityBad(s,base,t,&k,uint8_t(e.first)).empty()))usable+=(usable.empty()?"":" ")+hex(e.first);}
    say("weapon table: "+std::to_string(t.weapons.size())+" weapon parameters ["+all+"]; "+std::to_string(t.magazines.size())+" magazine, "+std::to_string(t.projectiles.size())+" projectile, "+std::to_string(t.parts.size())+" parts, "+std::to_string(t.attacks.size())+" attack parameters");
    say(std::string("weapon ids with a complete parameter")+(entity?" and a loaded entity resource":"")+" here (usable as weapon=0xNN): ["+usable+"]");
    // Every entry of the table: what a weapon entity would be made from, and the verdict of warriorat's check.
    if(entity)for(const auto& e:t.weapons){if(!e.first)continue;
        const auto incomplete=weaponIncomplete(s,t,uint8_t(e.first)),bad=incomplete.empty()?weaponEntityBad(s,base,t,&k,uint8_t(e.first)):incomplete;
        say("weapon entry "+weaponText(e.first)+" "+hex(e.second)+": entity resource (+0x80) "+entityText(s,base,get<uint64_t>(s,e.second+ParameterEntity))+"; "+(bad.empty()?std::string("usable"):"NOT usable: "+bad));}
    for(const auto id:ids)if(std::none_of(k.weapons.begin(),k.weapons.end(),[&](const KeptWeapon& w){return !w.projectile&&w.id==id;})){
        const auto bad=weaponIncomplete(s,t,id);
        say("weapon id "+weaponText(id)+": no parameter held; in the table: "+(weaponFind(t.weapons,id)?(bad.empty()?std::string("yes, complete"):"yes, INCOMPLETE: "+bad):std::string("MISSING")));}
    for(const auto& w:k.weapons){
        const bool same=heldWarrior(s,base,k,w.object);const uint64_t now=weaponFind(weaponTableOf(t,w),w.id);
        size_t recorded=0,null=0,taken=0;
        for(const auto& l:k.weaponSlots)if(l.owner==w.object){uint64_t at=0;++recorded;if(l.taken)++taken;else if(slotNow(s,base,k,l,at)==SlotNow::Restorable)++null;}
        const auto bad=w.projectile?std::string():weaponIncomplete(s,t,uint8_t(w.id));
        say(weaponKind(w)+" "+hex(w.object)+": "+(same?"same object, references "+std::to_string(refs(s,w.object)):std::string("CHANGED (freed or reused)"))
            +"; in the table: "+(!now?std::string("MISSING (the restore registers the held one)"):now!=w.object?"another object "+hex(now)+" (registered by the game)":w.registered?std::string("registered by the restore"):std::string("registered by the game"))
            +(w.projectile?std::string():"; "+(bad.empty()?std::string("complete"):bad=="names no weapon parameter"?std::string("not checked while missing"):"INCOMPLETE: "+bad))
            +(w.projectile||!same?std::string():"; entity resource (+0x80) "+[&]{
                const uint64_t e=get<uint64_t>(s,w.object+ParameterEntity);std::string o=hex(e);
                const auto stream=std::find_if(k.weaponStreams.begin(),k.weaponStreams.end(),[&](const WeaponStream& x){return x.parameter==w.object;});
                const auto held=std::find_if(k.weaponSlots.begin(),k.weaponSlots.end(),[&](const WarriorSlot& l){return l.entity&&l.at==w.object+ParameterEntity;});
                if(e)o+=std::string(stream!=k.weaponStreams.end()&&stream->set==e?" (the streamed object)":held!=k.weaponSlots.end()&&held->object==e?" (the held object)":" (the game's)")+": "+entityText(s,base,e);
                else if(held!=k.weaponSlots.end())o+=" (held: "+entityText(s,base,held->object)+")";
                if(stream!=k.weaponStreams.end()){const uint64_t l=streamLoaded(s,stream->ref);
                    if(l){const auto bad=streamedBad(s,base,l,stream->held);o+=", stream loaded "+hex(l)+(l==stream->held?" (the held object)":" (a new object)")+": "+entityText(s,base,l)+(bad.empty()?std::string(", usable"):", NOT usable: "+bad);}
                    else o+=", stream requested, not loaded";}
                else o+=", no stream";
                if(entity&&w.id){const auto bad=weaponEntityBad(s,base,t,&k,uint8_t(w.id));o+=bad.empty()?std::string("; weapon entity can be made"):bad=="names no weapon parameter"?std::string():"; NO weapon entity: "+bad;}
                return o;}())
            +"; references recorded "+std::to_string(recorded)+", null "+std::to_string(null)+", taken out "+std::to_string(taken));}
}
namespace {
const char* streamText(int stream){return stream==2?"loaded":stream==1?"linked, not loaded":"no link";}
}
void warriorKeep(const discovery::Sampler& s,uint64_t base,const Command& c,WarriorState& state,const WarriorApi& api,const Log& log){
    auto refuse=[&](const std::string& why){log("SPAWN warriorkeep refused: "+why+"; nothing is held, do not rely on it after the replay\n");};
    if(c.verb!=Verb::WarriorKeep||!api.addRef||!api.release)return refuse("not a keep or the reference natives are missing");
    if(state.kept){
        const auto why=warriorIntact(s,base,*state.kept);
        log("SPAWN warriorkeep: resource "+hex(state.kept->resource)+" is kept already ("+(why.empty()?std::string("intact"):why)+"); warriordrop first for another\n");return;}
    try{
        uint64_t resource=c.address;
        if(!resource){for(const auto& u:readUnits(s,base)){
            if(u.vtable!=game::DSMuleGameActorUnit::Vtable||reflectedType(s,base,u.resource)!=MuleResourceType||get<uint8_t>(s,u.resource+0x58,0xff)!=4)continue;
            if(resource)throw std::runtime_error("multiple battle warrior resources; give a humaninv resource address");
            resource=u.resource;}}
        // The same strict read warriorat makes: exact classes, type 4, config, unit config, variation, loaded body
        // data with its entity resource, a readable pool.
        const auto pool=warriorPool(s,base,resource);
        KeptWarrior k;k.resource=resource;k.resourceVtable=rvaOf(s,base,resource);k.uuid=pool.unit.uuid;
        uint64_t unitConfig=0,lowLod=0,body=bodyData(s,resource),entity=0,second=0;
        if(!s.read(resource+MuleUnitConfig,&unitConfig,8)||!unitConfig||!s.read(resource+MuleLowLod,&lowLod,8)
           ||!body||!s.read(body+BodyEntityResource,&entity,8)||!entity||!s.read(body+BodySecondResource,&second,8))
            throw std::runtime_error("unit config, low-LOD data or body data unreadable");
        // What is held, and the slot that names it (owner 0: no slot). Nested: one level down in a held object; such
        // an object that is not a counted engine object is left out, never a refusal.
        struct Want{uint64_t object;std::string what;bool required;uint64_t owner,at;bool nested;uint64_t array,arrayData;uint32_t arrayCount;};
        std::vector<Want> wants={{resource,"unit resource",true,0,0,false,0,0,0},
            {pool.config,"config (+0x60)",true,resource,resource+MuleConfig,false,0,0,0},{unitConfig,"unit config (+0x68)",true,resource,resource+MuleUnitConfig,false,0,0,0},
            {lowLod,"low-LOD data (+0x70)",true,resource,resource+MuleLowLod,false,0,0,0},{pool.variation,"variation (+0x80)",false,resource,resource+MuleVariation,false,0,0,0},
            {body,"body data",true,0,0,false,0,0,0},
            {entity,"body entity resource (+0x38)",true,body,body+BodyEntityResource,false,0,0,0},{second,"body second resource (+0x40)",false,body,body+BodySecondResource,false,0,0,0}};
        auto nest=[&](uint64_t owner,uint64_t offset,const std::string& what){wants.push_back({get<uint64_t>(s,owner+offset),what,false,owner,owner+offset,true,0,0,0});};
        nest(lowLod,0x20,"low-LOD data's annihilation effect (+0x20)");nest(lowLod,0x28,"low-LOD data's necrosis effect (+0x28)");
        nest(entity,0x48,"entity resource's activation policy (+0x48)");nest(entity,0x58,"entity resource's model (+0x58)");nest(entity,0x68,"entity resource's default faction (+0x68)");
        if(rvaOf(s,base,entity)==ControlledEntityVtable){
            nest(entity,0x138,"entity resource's aim resource (+0x138)");nest(entity,0x140,"entity resource's impact effect (+0x140)");nest(entity,0x148,"entity resource's updater (+0x148)");}
        else log("SPAWN warriorkeep: the body entity resource is not a DSControlledEntityResource (vtable "+hex(rvaOf(s,base,entity))+"): its +0x138..+0x148 are not held\n");
        {uint32_t count=0;uint64_t data=0;
            if(s.read(entity+EntityComponents,&count,4)&&s.read(entity+EntityComponents+8,&data,8)&&count&&count<=MaxComponents&&data)
                for(uint32_t c=0;c<count;++c)wants.push_back({get<uint64_t>(s,data+8*uint64_t(c)),"entity resource's component "+std::to_string(c),false,entity,data+8*uint64_t(c),true,EntityComponents,data,count});
            else if(count)log("SPAWN warriorkeep: the entity resource's "+std::to_string(count)+" component resource(s) are not held (over "+std::to_string(MaxComponents)+", or unreadable)\n");}
        // Everything is checked before the first reference is taken.
        auto counted=[&](uint64_t o){return imageObject(s,base,o)&&refs(s,o);};
#ifndef MUTANT_WARRIOR_KEEP_MISSING
        for(const auto& w:wants){
            if(w.nested)continue;
            if(!w.object){if(w.required)throw std::runtime_error(w.what+" is null");continue;}
            if(!counted(w.object))throw std::runtime_error(w.what+" "+hex(w.object)+" has no image vtable or no references");}
#endif
        bool failed=false;
        for(const auto& w:wants){
            if(!w.object){log("SPAWN warriorkeep: "+w.what+" is null: not held (the game allows it)\n");continue;}
#ifndef MUTANT_WARRIOR_KEEP_NESTED
            if(w.nested&&!counted(w.object)){log("SPAWN warriorkeep: "+w.what+" "+hex(w.object)+" has no image vtable or no references: not held\n");continue;}
#endif
            if(std::any_of(k.held.begin(),k.held.end(),[&](const ArenaHold& h){return h.object==w.object;}))log("SPAWN warriorkeep: "+w.what+" "+hex(w.object)+" is held already (shared)\n");
            else{
                const uint32_t before=refs(s,w.object);
#ifndef MUTANT_WARRIOR_KEEP_REF
                api.addRef(w.object);
#endif
                const uint32_t after=refs(s,w.object);
                if(after!=before+1){log("SPAWN warriorkeep: "+w.what+" reference increment not verified ("+std::to_string(before)+" -> "+std::to_string(after)+")\n");failed=true;break;}
                k.held.push_back({w.object,rvaOf(s,base,w.object),w.what});
                log("SPAWN warriorkeep: "+w.what+" "+hex(w.object)+" vtable "+hex(k.held.back().vtable)+", references "+std::to_string(before)+" -> "+std::to_string(after)+"\n");}
            // The slot that names it, as it is now: an unload clears it, warriorrestore sets it again.
            if(w.owner){WarriorSlot l;l.owner=w.owner;l.at=w.at;l.object=w.object;l.what=w.what;l.array=w.array;l.arrayData=w.arrayData;l.arrayCount=w.arrayCount;k.slots.push_back(l);}}
        if(failed){
            for(auto it=k.held.rbegin();it!=k.held.rend();++it)if(rvaOf(s,base,it->object)==it->vtable&&refs(s,it->object))api.release(it->object);
            return refuse("hold incomplete (the new references were given back)");}
        k.body=body;
        // The config's weapon ids as they read while the replay's files are loaded: a new body needs a weapon
        // parameter for each (0x2ac07c0), and warriorat compares the config with this record in the world.
        k.config=pool.config;
        if(const auto ids=byteArray(s,pool.config+ConfigWeaponIds)){k.weaponIds=*ids;k.weaponIdsRead=true;}
        {const auto needs=warriorNeeds(s,base,pool.config,nullptr);
         log("SPAWN warriorkeep: "+warriorNeedsText(pool.config,nullptr,needs)+(k.weaponIdsRead?"; recorded":"; NOT recorded")+"\n");}
        // The weapon parameters of those ids (and of id 0, asked for in the slots past the list) come and go with
        // the replay's file: held here with what they reference, registered again by warriorrestore.
        {auto ids=k.weaponIds;ids.push_back(0);weaponsKeep(s,base,k,ids,api,log,"warriorkeep");}
        if(c.weapon>=0){k.fallback=c.weapon;
            const auto bad=weaponsMissing(s,base,{uint8_t(c.weapon)});
            log("SPAWN warriorkeep: fallback weapon "+weaponText(uint16_t(c.weapon&0xff))+" recorded (used by warriorat when the unit's own weapon has no complete parameter); here: "+(bad.empty()?std::string("complete"):bad)+"\n");}
        state.kept=k;
        log("SPAWN warriorkeep ready: resource "+hex(resource)+" UUID "+fullUuid(s,resource+game::BtUnitResource::Original)+", "+std::to_string(k.held.size())+" objects held, "+std::to_string(k.slots.size())+" references recorded; the replay may end (warriorrelease first)\n");
    }catch(const std::exception& e){refuse(e.what());}
}
void warriorKeptRead(const discovery::Sampler& s,uint64_t base,const WarriorState& state,const Log& log){
    if(!state.kept){log("SPAWN warriorkept: nothing kept\n");return;}
    const auto& k=*state.kept;const auto why=warriorIntact(s,base,k);
    WarriorUnits u;const bool read=warriorUnits(s,base,k.resource,k.uuid,u);
    // The stream is read whenever the resource is still the kept object (its references may be cleared).
    const bool same=warriorSame(s,base,k).empty();
    const int stream=same?bodyStream(s,k.resource):0;const uint64_t body=same?bodyData(s,k.resource):0;
    const bool heldBody=std::any_of(k.held.begin(),k.held.end(),[&](const ArenaHold& h){return h.object==body;});
    const bool relink=same&&!stream&&heldWarrior(s,base,k,k.body);
    log("SPAWN warriorkept: resource "+hex(k.resource)+" "+(why.empty()?std::string("intact"):why)+", references "+std::to_string(refs(s,k.resource))
        +", unit "+(!read?std::string("unreadable"):u.unit?hex(u.unit)+" pool "+std::to_string(u.pool)+" live "+std::to_string(u.live):std::string("not loaded"))
        +", units with its UUID "+(read?std::to_string(u.sameUuid):std::string("unknown"))+(k.listed?", listed by warriorrestore":"")
        +", body stream "+(stream==2?"loaded "+hex(body)+(heldBody?" (the held object)":" (a new object)"):stream==1?std::string("linked, not loaded"):!same?std::string("not read"):relink?std::string("no link (warriorrestore links it again from the held body data)"):std::string("no link"))
        +", owned warriors "+std::to_string(state.owned.size())+"\n");
    for(const auto& h:k.held){
        const bool object=rvaOf(s,base,h.object)==h.vtable;
        log("SPAWN warrior held "+h.what+" "+hex(h.object)+": "+(object?"same object, references "+std::to_string(refs(s,h.object)):std::string("vtable changed (freed or reused)"))+"\n");}
    if(!same)return;
    for(const auto& l:k.slots){
        const auto text=slotText(s,base,k,l);
        log("SPAWN warrior reference "+(text.empty()?l.what+" names "+hex(l.object)+" as kept":text)+(l.set?" (set by warriorrestore)":"")+"\n");}
    {auto ids=k.weaponIds;ids.push_back(0);if(k.fallback>=0)ids.push_back(uint8_t(k.fallback));weaponsReport(s,base,k,ids,log,"warrior",true);}
    // The body the game would use: the stream's loaded data and the entity resource it names (a held one had its own
    // references cleared by the unload; only one level of them is held and set again).
    const uint64_t entity=body?get<uint64_t>(s,body+BodyEntityResource):0;
    if(body){
        log("SPAWN warrior loaded body data "+hex(body)+": entity resource (+0x38) "+hex(entity)+(entity&&heldWarrior(s,base,k,entity)?" (the held object: deeper references than those listed are not held)":entity?" (a new object)":" (NULL: no body can be made)")
            +", second resource (+0x40) "+pointerField(s,body+BodySecondResource)+"\n");}
    // What a body's realization needs and what of it is missing now: warriorat refuses on the same reads.
    const auto needs=warriorNeeds(s,base,k.config,&k);
    std::vector<std::string> missing;
    if(!why.empty())missing.push_back("the kept resource is "+why);
    if(!read||!u.unit)missing.push_back("no unit (warriorrestore makes it)");
    if(stream!=2)missing.push_back("the body stream is not loaded");
    else if(!entity)missing.push_back("the loaded body data names no entity resource");
    missing.insert(missing.end(),needs.missing.begin(),needs.missing.end());
    log("SPAWN warrior realization needs: a unit, a loaded body stream with an entity resource, config, unit config and low-LOD data, a weapon parameter for each weapon id of a new actor (0x2ac07c0), a pending record per actor\n");
    log("SPAWN warrior realization: "+warriorNeedsText(k.config,&k,needs)+"\n");
    std::string all;for(size_t i=0;i<missing.size();++i)all+=(i?"; ":"")+missing[i];
    log("SPAWN warrior realization "+(missing.empty()?std::string("ready: warriorat would not be refused for any of these"):"NOT ready: "+all)+"\n");
}
void warriorRestore(const discovery::Sampler& s,uint64_t base,WarriorState& state,const WarriorApi& api,const Log& log){
    auto refuse=[&](const std::string& why){log("SPAWN warriorrestore refused: "+why+"\n");};
    if(!state.kept)return refuse("nothing kept (warriorkeep inside the Cliff replay first)");
    if(!api.list||!api.poke||!api.addRef)return refuse("the listing or reference natives are missing");
#ifndef MUTANT_WARRIOR_STREAMED
    if(state.kept->streamed)return refuse("the warrior unit was streamed by humanload: nothing to restore (humanunload gives it back)");
#endif
    auto& k=*state.kept;
#ifndef MUTANT_WARRIOR_RESTORE_INTACT
    if(const auto why=warriorSame(s,base,k);!why.empty())return refuse(why);
#endif
    // Every refusal comes before the first write. A reference the unload cleared is set again below; one that names
    // another object, or whose object is no longer held, is never written.
    for(const auto& l:k.slots){uint64_t now=0;const auto slot=slotNow(s,base,k,l,now);
        if(slot==SlotNow::Kept||slot==SlotNow::Restorable||slot==SlotNow::Gone)continue;
#ifdef MUTANT_WARRIOR_RESTORE_OTHER
        if(slot==SlotNow::Other)continue;
#endif
#ifdef MUTANT_WARRIOR_RESTORE_UNHELD
        if(slot==SlotNow::Unheld)continue;
#endif
        return refuse((l.owner==k.resource?"the unit resource's ":"")+slotText(s,base,k,l)+": nothing written");}
#ifndef MUTANT_WARRIOR_RESTORE_HANDLE
    // The unit's start (0x22f70c0) reads the body stream's handle with no test.
    if(!get<uint64_t>(s,k.resource+BodyStream))return refuse("the body stream's handle (resource+0x38) is null or unreadable: the unit's start reads it untested");
#endif
    uint64_t manager=0;WarriorUnits u;
    if(!s.read(base+game::GameActorManager::Slot,&manager,8)||!manager||!warriorUnits(s,base,k.resource,k.uuid,u))return refuse("the current world's actor manager or unit list is unreadable");
#ifndef MUTANT_WARRIOR_RESTORE_UUID
    // The request finds its unit by UUID: a second unit with it (the replay loaded again) would be ambiguous.
    if(!u.unit&&u.sameUuid)return refuse("another loaded unit resource carries the kept UUID (the replay runs?); warriordrop, then keep that one");
#endif
    // The references first: the actor setup reads config and unit config, and the necrosis effect the low-LOD data,
    // with no test. Each slot is an engine reference: it gets a reference of its own, which warriordrop gives back.
    for(auto& l:k.slots){uint64_t now=0;const auto slot=slotNow(s,base,k,l,now);
        if(slot==SlotNow::Gone){log("SPAWN warriorrestore: "+slotText(s,base,k,l)+"\n");continue;}
        bool write=slot==SlotNow::Restorable;
#ifdef MUTANT_WARRIOR_RESTORE_OTHER
        write=write||slot==SlotNow::Other;
#endif
#ifdef MUTANT_WARRIOR_RESTORE_UNHELD
        write=write||slot==SlotNow::Unheld;
#endif
#ifdef MUTANT_WARRIOR_RESTORE_NESTED
        write=write&&l.owner==k.resource;
#endif
        if(!write)continue;
        const uint32_t before=refs(s,l.object);
#ifndef MUTANT_WARRIOR_RESTORE_SLOTS
        api.poke(l.at,&l.object,8);
#endif
#ifndef MUTANT_WARRIOR_RESTORE_SLOT_REF
        api.addRef(l.object);
#endif
        const bool written=get<uint64_t>(s,l.at)==l.object,counted=refs(s,l.object)==before+1;
        if(!written||!counted){
            // Never leave a slot naming an object without its reference, or a reference without its slot.
            if(written&&!counted){const uint64_t none=0;api.poke(l.at,&none,8);}
            if(!written&&counted&&api.release)api.release(l.object);
            return refuse(l.what+" could not be set to the held "+hex(l.object)+" (write or reference not verified): no unit made");}
        l.set=true;
        log("SPAWN warriorrestore: "+l.what+" was null after the replay's unload: set to the held "+hex(l.object)+", references "+std::to_string(before)+" -> "+std::to_string(refs(s,l.object))+"\n");}
    // The body link: a stream without a link never loads (the request is a no-op) and the unit would make no body.
    // The streaming manager links a reference to a target object from that object's Location and UUID.
    int stream=bodyStream(s,k.resource);
#ifndef MUTANT_WARRIOR_RESTORE_LINK_ANY
    if(!stream)
#endif
    {
        const bool held=heldWarrior(s,base,k,k.body);
#ifndef MUTANT_WARRIOR_RESTORE_LINK
        if(held&&api.link){api.link(k.resource+BodyStream,k.body);stream=bodyStream(s,k.resource);
            log("SPAWN warriorrestore: the body stream had no link after the replay's unload: linked again from the held body data "+hex(k.body)+", now "+(stream?streamText(stream):"STILL NO LINK")+"\n");}
        else
#endif
            log(std::string("SPAWN warriorrestore: the body stream has no link and ")+(held?"the link native is missing":"the body data is no longer held")+": a unit made now gets no body\n");
    }
    // The weapon parameters before the unit: no actor can be made while one is missing (warriorat's guard).
    // A soldier's weapon needs its entity: the parameter is registered once its entity resource has streamed again.
    if(const auto why=weaponsRestore(s,base,k,api,WeaponEntity::Stream,log,"warriorrestore");!why.empty())
        log("SPAWN warriorrestore: weapons: "+why+"; until then warriorat arms a warrior with a world weapon (weapon=0xNN, the keep's, or the first usable of 0x3b 0x4f 0x3f) or refuses\n");
    if(u.unit){log("SPAWN warriorrestore: the unit "+hex(u.unit)+" of the kept resource is loaded already (the replay's, or restored before): nothing to do\n");return;}
#ifndef MUTANT_WARRIOR_RESTORE_RECEIPT
    k.listed=true;k.manager=manager;   // cleanup ownership before the native runs
#endif
    api.list(k.resource);
    k.listed=true;k.manager=manager;
    WarriorUnits after;
    if(!warriorUnits(s,base,k.resource,k.uuid,after)||!after.unit||rvaOf(s,base,after.unit)!=game::DSMuleGameActorUnit::Vtable){
        if(warriorUnits(s,base,k.resource,k.uuid,after)&&!after.unit)k.listed=false;
        return refuse("the handler made no MULE unit for the kept resource (MaxInstanceCount over the id range, or the list is unreadable)");}
    stream=bodyStream(s,k.resource);
    log("SPAWN warriorrestore: unit "+hex(after.unit)+" made from the kept resource "+hex(k.resource)+", pool "+std::to_string(after.pool)+" live "+std::to_string(after.live)
        +", body stream "+(stream==2?"loaded "+hex(bodyData(s,k.resource)):stream==1?std::string("linked, not loaded yet (it streams: warriorkept until loaded)"):std::string("NO LINK: the body cannot stream here"))+"\n");
}
void warriorDrop(const discovery::Sampler& s,uint64_t base,WarriorState& state,const WarriorApi& api,const Log& log){
    auto refuse=[&](const std::string& why){log("SPAWN warriordrop refused: "+why+"\n");};
    if(!state.kept){log("SPAWN warriordrop: nothing kept\n");return;}
    if(!api.release||!api.unlist)return refuse("the release natives are missing");
#ifndef MUTANT_WARRIOR_STREAMED
    if(state.kept->streamed)return refuse("the warrior unit was streamed by humanload: humanunload gives it back");
#endif
    auto& k=*state.kept;
#ifndef MUTANT_WARRIOR_DROP_OWNED
    if(!state.owned.empty())return refuse(std::to_string(state.owned.size())+" owned warrior(s) still live on this resource: warriorrelease first");
#endif
    if(k.listed){
        uint64_t manager=0;WarriorUnits u;const auto why=warriorSame(s,base,k);
        if(!s.read(base+game::GameActorManager::Slot,&manager,8)||!warriorUnits(s,base,k.resource,k.uuid,u))return refuse("the actor manager or unit list is unreadable: the restored unit stays, nothing given back");
        if(manager!=k.manager||!u.unit){log("SPAWN warriordrop: the unit warriorrestore made is gone (another actor manager or unit list): nothing to unlist\n");k.listed=false;}
        else{
            // The unit reads the resource every frame: it goes before the references, and only as the kept object.
            if(!why.empty())return refuse("the restored unit is listed but the kept resource changed ("+why+"): left alone");
#ifndef MUTANT_WARRIOR_DROP_LIVE
            if(u.live)return refuse("the restored unit has "+std::to_string(u.live)+" live actor(s): warriorrelease first");
#endif
#ifndef MUTANT_WARRIOR_DROP_UNLIST
            api.unlist(k.resource);
#endif
            WarriorUnits after;
            if(!warriorUnits(s,base,k.resource,k.uuid,after)||after.unit)return refuse("the unit is still listed after 0x22fb000: the references stay");
            k.listed=false;log("SPAWN warriordrop: restored unit "+hex(u.unit)+" taken away (0x22fb000)\n");}
    }
    // The weapon parameters registered here leave the table before anything they name is given back.
    if(const auto why=weaponsDrop(s,base,k,api,log,"warriordrop");!why.empty())return refuse(why);
    // The references warriorrestore set: null again and their reference given back, while the slot's owner is still
    // the object it was and the slot still names what was set (a freed owner released them itself).
    for(auto& l:k.slots)if(l.set){
        uint64_t now=0;const bool ours=api.poke&&slotNow(s,base,k,l,now)==SlotNow::Kept&&refs(s,l.object);
#ifndef MUTANT_WARRIOR_DROP_SLOTS
        if(ours){const uint64_t none=0;api.poke(l.at,&none,8);api.release(l.object);}
#endif
        log("SPAWN warriordrop: "+l.what+(ours?" null again, its reference on "+hex(l.object)+" given back":std::string(" changed: left alone"))+"\n");
        l.set=false;}
    for(auto it=k.held.rbegin();it!=k.held.rend();++it){
#ifndef MUTANT_WARRIOR_DROP_CHANGED
        if(rvaOf(s,base,it->object)!=it->vtable||!refs(s,it->object)){log("SPAWN warriordrop: "+it->what+" "+hex(it->object)+" changed: left alone\n");continue;}
#endif
        api.release(it->object);log("SPAWN warriordrop: "+it->what+" "+hex(it->object)+" given back\n");}
    state.kept.reset();
}
void warriorBody(const discovery::Sampler& s,uint64_t base,const MuleApi& api,const WarriorApi& wapi,WarriorState& state,const Log& log){
    if(state.owned.empty()){log("WARRIORBODY: no owned warriors\n");return;}
    auto line=[&](uint64_t actor){
        const uint64_t weak=get<uint64_t>(s,actor+game::GameActor::EntityWeak);
        return "LOD "+field<uint32_t>(s,actor+game::GameActor::Lod)+" weak body "+hex(weak)+" body class "+hex(rvaOf(s,base,weak>=game::WeakPtrRTTITarget::Bias?weak-game::WeakPtrRTTITarget::Bias:0))+" flags "+hex(get<uint32_t>(s,actor+ActorFlags))+" state "+field<uint32_t>(s,actor+0xea0);};
    for(const auto& o:state.owned){
        try{
            const auto pool=warriorPool(s,base,o.resource);const auto member=std::find(pool.ids.begin(),pool.ids.end(),o.id);
#ifndef MUTANT_WARRIOR_BODY_OWNED
            if(pool.unit.address!=o.unit||member==pool.ids.end()||pool.actors[size_t(member-pool.ids.begin())]!=o.actor||!api.findActor||api.findActor(o.id)!=o.actor
               ||get<uint8_t>(s,o.actor+game::GameActor::Live)!=1)throw std::runtime_error("owned actor identity changed or not live");
#else
            (void)member;
#endif
            const int stream=bodyStream(s,o.resource);uint32_t lod=0xff,flags=0;uint64_t weak=0;uint8_t noLod=1;
            if(!s.read(o.actor+game::GameActor::Lod,&lod,4)||!s.read(o.actor+game::GameActor::EntityWeak,&weak,8)||!s.read(o.actor+ActorFlags,&flags,4)||!s.read(o.actor+ActorNoLod,&noLod,1))throw std::runtime_error("actor LOD/body unreadable");
            log("WARRIORBODY id "+hex(o.id)+" actor "+hex(o.actor)+" before: "+line(o.actor)+" stream "+(stream==2?"loaded":stream==1?"linked, not loaded":"no link")+"\n");
            // What the body's realization reads untested: printed, and an actor that lacks it is never promoted and
            // is held without a LOD so that the unit's update makes no body for it either.
            const KeptWarrior* kept=state.kept&&o.resource==state.kept->resource?&*state.kept:nullptr;
            auto needs=warriorNeeds(s,base,pool.config,kept);needs.set=false;   // read only here: warriorat set the list
            log("WARRIORBODY id "+hex(o.id)+" realization: "+warriorNeedsText(pool.config,kept,needs)+", actor's own "+idsText(byteArray(s,o.actor+ActorWeaponIds).value_or(std::vector<uint8_t>{}))+"\n");
#ifndef MUTANT_WARRIOR_BODY_ONCE
            if(weak||lod!=0){log("WARRIORBODY id "+hex(o.id)+(weak&&lod==2?" realized by the game: nothing to do\n":" not at LOD 0 without a body: left to the game\n"));continue;}
#endif
            // Before the stream test: an actor waiting for its stream would get its body when the stream loads.
#ifndef MUTANT_WARRIOR_WEAPON_BODY
            if(!needs.tableRead)throw std::runtime_error("the weapon parameters are unreadable: no promotion");
            if(const auto bad=actorWeapons(s,o.actor,needs,nullptr);!bad.empty()){
                const bool held=holdUnrealized(s,o.actor,api.poke);
                throw std::runtime_error(bad+": no promotion, the body's weapon component would fault (0x293a5c1); "+(held?"held without a LOD (actor+0x1086 = 1)":"NOT held without a LOD")+": warriorrelease now");}
#endif
#ifndef MUTANT_WARRIOR_BODY_STREAM
            // The game's LOD pass skips these itself (0x2ae2040 without a loaded stream; 0x2ad13b0 for flag bits 0
            // and 12 and the byte +0x1086): promoting one would go against it.
            if(stream!=2)throw std::runtime_error("the body stream is not loaded: no promotion (the game's unit update makes none either)");
            if((flags&0x1001)||noLod)throw std::runtime_error("the game keeps this actor without a LOD (flags bit 0/12 or +0x1086): no promotion");
            if(const auto bad=badActor(s,pool,o.actor);!bad.empty())throw std::runtime_error(bad+": no promotion");
#endif
            if(!wapi.promote)throw std::runtime_error("the promotion native is missing");
            wapi.promote(o.actor);
            const uint64_t now=get<uint64_t>(s,o.actor+game::GameActor::EntityWeak);
            log("WARRIORBODY id "+hex(o.id)+" after 0x22f6e90: "+line(o.actor)+(now&&get<uint32_t>(s,o.actor+game::GameActor::Lod)==2?"; promoted":"; NOT realized (the body creation returned nothing: entity pool or resource)")+"\n");
        }catch(const std::exception& e){log("WARRIORBODY refused id "+hex(o.id)+": "+e.what()+"\n");}
    }
}
// ---- Higgs retention and single-phase creation ----
bool higgsCommand(Verb v){return v>=Verb::HiggsInv&&v<=Verb::HiggsRelease;}
std::string higgsGate(const HiggsContext& c,Verb v){
    Command command;command.verb=v;
#ifndef MUTANT_HIGGS_GATE
    if(auto why=gate(c.gate,command);!why.empty())return why;
#else
    (void)command;
#endif
#ifndef MUTANT_HIGGS_REPLAY
    if(v!=Verb::HiggsKept&&v!=Verb::HiggsRelease&&v!=Verb::HiggsDrop&&!c.missionKnown)return "mission 20615 state unknown";
    // Live (replay 34): the mission lists do not show 20615 as running during its replay; the replay fact is the gate, and the keep itself needs the live Higgs actor.
    if(v==Verb::HiggsKeep&&c.replay!=1)return "higgskeep needs the Higgs replay (34) running";
    if((v==Verb::HiggsRestore||v==Verb::HiggsAt)&&(!c.settledWorld||c.replay!=0||c.replayPending||c.mission20615))
        return "needs settled open world, no replay running/armed, mission 20615 idle";
#endif
    return {};
}
bool HiggsState::world(uint64_t p,uint64_t m,bool loaded){
    bool changed=false;
#ifndef MUTANT_HIGGS_WORLD
    if(!loaded||!p||!m||p!=porter||m!=manager){changed=!owned.empty();owned.clear();}
#endif
    porter=loaded?p:0;manager=loaded?m:0;return changed;
}
namespace {
void higgsRequire(bool yes,const std::string& why){if(!yes)throw std::runtime_error(why);}
// A released Higgs whose private unit still holds the body he gave back (pending on unit+0x68): the unit is unlisted
// only once that body is given back and destroyed (bodypool.h), so he stays owned until then (higgsUnitSweep).
struct HiggsUnitWaiting:std::runtime_error {using std::runtime_error::runtime_error;};
struct HiggsSlot { uint64_t actor=0;uint32_t id=game::GameActor::NoActor;uint8_t live=0; };
struct HiggsPool { WarriorUnits units;std::vector<HiggsSlot> slots;
    const HiggsSlot* free()const{for(const auto& x:slots)if(!x.live)return &x;return nullptr;}
    const HiggsSlot* alive()const{for(const auto& x:slots)if(x.live)return &x;return nullptr;}
    const HiggsSlot* of(uint64_t actor)const{for(const auto& x:slots)if(x.actor==actor)return &x;return nullptr;}
    uint32_t live()const{uint32_t n=0;for(const auto& x:slots)n+=x.live;return n;} };
// Every actor of the Higgs unit's pool (1 for the replay's unit, N after humanload ... pool N), each checked: its class,
// its id (kind 20, first + slot), its live byte and its unit.
HiggsPool higgsPool(const discovery::Sampler& s,uint64_t b,const KeptWarrior& k){
    HiggsPool p;uint64_t actors=0,r=0,unit=0;uint32_t first=0;
    higgsRequire(warriorUnits(s,b,k.resource,k.uuid,p.units)&&p.units.unit&&p.units.sameUuid==1,"missing/ambiguous Higgs unit or UUID");
    unit=p.units.unit;
#ifndef MUTANT_HIGGS_POOL
    higgsRequire(rvaOf(s,b,unit)==HiggsUnitVtable&&p.units.pool>=1&&p.units.pool<=MaxHiggsPool&&s.read(unit+game::GameActorUnit::Resource,&r,8)&&r==k.resource
        &&s.read(unit+game::GameActorUnit::FirstId,&first,4)&&first+p.units.pool<=8192&&s.read(unit+game::GameActorUnit::Actors,&actors,8)&&actors,"Higgs unit/pool contract differs");
    for(uint32_t i=0;i<p.units.pool;++i){HiggsSlot x;
        higgsRequire(s.read(actors+8*uint64_t(i),&x.actor,8)&&rvaOf(s,b,x.actor)==HiggsActorVtable
            &&s.read(x.actor+8,&x.id,4)&&(x.id&game::GameActor::NoActor)==((20u<<13)|(first+i))
            &&s.read(x.actor+game::GameActor::Live,&x.live,1)&&x.live<=1&&get<uint64_t>(s,x.actor+game::GameActor::Unit)==unit,
            "Higgs pool actor "+std::to_string(i)+" class/id/live contract differs");
        p.slots.push_back(x);}
#else
    (void)r;(void)first;actors=get<uint64_t>(s,unit+game::GameActorUnit::Actors);
    for(uint32_t i=0;i<p.units.pool&&i<MaxHiggsPool;++i){HiggsSlot x;x.actor=get<uint64_t>(s,actors+8*uint64_t(i));x.id=get<uint32_t>(s,x.actor+8);x.live=get<uint8_t>(s,x.actor+game::GameActor::Live);p.slots.push_back(x);}
#endif
    return p;
}
void higgsSame(const discovery::Sampler& s,uint64_t b,const KeptHiggs& h,bool slots){
    const auto& k=h.refs;
#ifndef MUTANT_HIGGS_SAME
    higgsRequire(reflectedType(s,b,k.resource)==HiggsResourceType&&rvaOf(s,b,k.resource)==k.resourceVtable
        &&uuidAt(s,k.resource+game::BtUnitResource::Original)==k.uuid&&refs(s,k.resource),"held Higgs resource identity changed");
    for(const auto& hold:k.held)higgsRequire(rvaOf(s,b,hold.object)==hold.vtable&&refs(s,hold.object),hold.what+" changed or lost references");
    higgsRequire(reflectedType(s,b,h.config)==HiggsConfigType,"held config class changed");
#endif
    for(const auto& l:k.slots){uint64_t now=0;auto state=slotNow(s,b,k,l,now);
        higgsRequire(state==SlotNow::Kept||(!slots&&state==SlotNow::Restorable),slotText(s,b,k,l));}
    for(const auto& a:h.arrays){uint32_t n=0;uint64_t data=0;
        higgsRequire(s.read(a.owner+a.offset,&n,4)&&s.read(a.owner+a.offset+8,&data,8),"held array unreadable");
        if(!slots&&!n&&!data)continue; // destructor cleared/freed it: restore allocates new engine storage
#ifndef MUTANT_HIGGS_ARRAY
        higgsRequire(n==a.count&&data==a.data,"held array storage changed/ambiguous");
#endif
        std::vector<uint8_t> now(a.bytes.size());
        higgsRequire(now.empty()||s.read(data,now.data(),now.size()),"held array contents unreadable");
        if(a.pointers){for(uint32_t i=0;i<n;++i){uint64_t got=0,want=0;std::memcpy(&got,now.data()+8*i,8);std::memcpy(&want,a.bytes.data()+8*i,8);
            higgsRequire(got==want||(!slots&&!got&&heldWarrior(s,b,k,want)),"array reference changed or no longer held");}}
        else higgsRequire(now==a.bytes,"config scalar array changed");
    }
    std::array<float,3> lives{};
    higgsRequire(s.read(h.config+0x40,lives.data(),12)&&lives==h.lives,"held phase lives changed");
}
void higgsHold(const discovery::Sampler& s,uint64_t b,KeptHiggs& h,const HiggsApi& api,uint64_t object,const std::string& what,uint64_t owner=0,uint64_t at=0){
    if(!object)return;
    auto& k=h.refs;
#ifndef MUTANT_HIGGS_HOLD_OBJECT
    higgsRequire(imageObject(s,b,object)&&refs(s,object)&&refs(s,object)<0xfffffffe,what+" is not a counted image object");
#endif
    if(!heldWarrior(s,b,k,object)){
        const auto before=refs(s,object);
#ifndef MUTANT_HIGGS_HOLD_REF
        api.resources.addRef(object);
#endif
        if(refs(s,object)==before+1)k.held.push_back({object,rvaOf(s,b,object),what});
        higgsRequire(refs(s,object)==before+1,what+" reference increment not verified");
    }
    if(owner)k.slots.push_back({owner,at,object,what,false,0,0,0});
}
void higgsArray(const discovery::Sampler& s,uint64_t b,KeptHiggs& h,const HiggsApi& api,uint64_t owner,uint64_t offset,bool pointers){
    HiggsArray a;a.owner=owner;a.offset=offset;a.pointers=pointers;a.stride=pointers?8:4;
    int32_t cap=0;
    higgsRequire(s.read(owner+offset,&a.count,4)&&a.count<=MaxComponents&&s.read(owner+offset+4,&cap,4)&&cap>=int32_t(a.count)
        &&s.read(owner+offset+8,&a.data,8)&&(!a.count||a.data),"array count/capacity/data invalid");
    a.bytes.resize(a.count*a.stride);higgsRequire(a.bytes.empty()||s.read(a.data,a.bytes.data(),a.bytes.size()),"array contents unreadable");
    if(pointers)for(uint32_t i=0;i<a.count;++i){uint64_t object=0;std::memcpy(&object,a.bytes.data()+8*i,8);
        higgsRequire(object!=0,"required array reference is null");higgsHold(s,b,h,api,object,"array object "+hex(offset)+"["+std::to_string(i)+"]");}
    h.arrays.push_back(std::move(a));
}
// One restored reference owns one increment. On a rejected write the increment is given back; callers
// record a receipt only after both the write and the count are verified.
void higgsSetSlot(const discovery::Sampler& s,const WarriorApi& api,uint64_t at,uint64_t object){
    const auto before=refs(s,object);
#ifndef MUTANT_HIGGS_RESTORE_REF
    api.addRef(object);
#endif
    higgsRequire(refs(s,object)==before+1,"slot reference increment not verified");
#ifndef MUTANT_HIGGS_RESTORE_SLOT
    api.poke(at,&object,8);
#endif
    if(get<uint64_t>(s,at)!=object){api.release(object);throw std::runtime_error("slot write not verified (reference returned)");}
}
void higgsBody(const discovery::Sampler& s,uint64_t b,uint64_t resource){
    const auto body=bodyData(s,resource);const auto entity=get<uint64_t>(s,body+BodyEntityResource);
#ifndef MUTANT_HIGGS_BODY
    higgsRequire(body&&rvaOf(s,b,body)==BodyDataVtable&&refs(s,body)&&entity&&rvaOf(s,b,entity)==ControlledEntityVtable&&refs(s,entity),
        "body stream/entity resource not loaded as exact counted objects");
    for(auto off:{0x48u,0x58u,0x68u,0x138u,0x148u}){
        // A null reference is the game's own (live: Higgs's entity resource has none at +0x48); one that is set must be a counted image object.
        auto o=get<uint64_t>(s,entity+off);higgsRequire(!o||(imageObject(s,b,o)&&refs(s,o)),"body entity dependency at "+hex(off)+" is not a counted image object");}
    uint32_t count=0;uint64_t data=0;
    higgsRequire(s.read(entity+EntityComponents,&count,4)&&count&&count<=MaxComponents&&s.read(entity+EntityComponents+8,&data,8)&&data,"body component array invalid");
    for(uint32_t i=0;i<count;++i){const auto component=get<uint64_t>(s,data+8*i);
        higgsRequire(component&&imageObject(s,b,component)&&refs(s,component),"body component resource missing");}
#else
    (void)b;(void)entity;
#endif
}
// The actor's own locator after the actor is gone: bookkeeping cleared (as the game's release leaves it) and its
// reference given back, only while it is still the locator made for it (class, UUIDs).
void higgsLocatorGone(const discovery::Sampler& s,uint64_t b,WarriorOwned& o,const HiggsApi& api){
    if(!o.locator)return;
    const uint64_t loc=o.locator;
    if(reflectedType(s,b,loc)!=0x4cac610||uuidAt(s,loc+8)!=o.locatorKey||uuidAt(s,loc+LocatorOriginal)!=o.locatorKey||!refs(s,loc)){o.locator=0;return;}
    const uint32_t none=game::GameActor::NoActor;const uint8_t zero=0;api.resources.poke(loc+LocatorActorId,&none,4);api.resources.poke(loc+LocatorLive,&zero,1);
    if(api.destroyLocator)api.destroyLocator(loc);
    o.locator=0;
}
// The actor's private cloned unit (pool 1) after its actor is gone: its body pool emptied (a body still pending is
// waited for: HiggsUnitWaiting), unlisted via 0x22fb000 (verified absent from M+0x448), then the cloned resource's
// reference is released so its destructor (0x2646eb0) gives back its StreamingRef.
void higgsPrivateUnitGone(const discovery::Sampler& s,uint64_t b,WarriorOwned& o,const HiggsApi& api){
    if(!o.privateUnit||!o.resource)return;
    higgsRequire(reflectedType(s,b,o.resource)==HiggsResourceType&&uuidAt(s,o.resource+8)==o.uuid
        &&uuidAt(s,o.resource+game::BtUnitResource::Original)==o.uuid&&refs(s,o.resource),"private Higgs unit resource identity changed");
    WarriorUnits u;higgsRequire(warriorUnits(s,b,o.resource,o.uuid,u),"unreadable unit list");
    if(u.unit){
        higgsRequire(u.unit==o.unit&&u.live==0&&api.resources.unlist,"private Higgs unit still has a live actor or changed");
#ifndef MUTANT_HIGGS_CLONE_PENDING
        // His release gives his body back through the unit's pending list (+0x68) first. Whether the unit's teardown
        // (0x22fb000 -> vt[+0x50]) handles a pending body is not known: the unit goes only with no body left in it (free
        // bodies destroyed the verified way, bodypool::clear), as the game's own units are torn down after a load.
        {const auto pool=bodypool::clear(s,u.unit,api.find,api.destroyBody,{},"private Higgs unit");
         if(pool.room==bodypool::Room::Coming)throw HiggsUnitWaiting("his body is not given back to his private unit yet ("+pool.why+"): unlisted once it is");
         higgsRequire(pool.room==bodypool::Room::Ready,"private Higgs unit's body pool: "+pool.why+"; unit kept");
         const auto left=bodypool::read(s,u.unit,api.find);
         higgsRequire(left.read&&left.bodies.empty(),"private Higgs unit still holds a body ("+bodypool::text(left)+"); unit kept");}
#endif
#ifndef MUTANT_HIGGS_CLONE_UNLIST
        api.resources.unlist(o.resource);
#endif
        WarriorUnits after;
        higgsRequire(warriorUnits(s,b,o.resource,o.uuid,after)&&!after.unit,"private Higgs unit removal not verified (0x22fb000); clone retained");
    }
#ifndef MUTANT_HIGGS_CLONE_RELEASE
    if(api.destroyUnit)api.destroyUnit(o.resource);
    else if(api.resources.release)api.resources.release(o.resource);
#endif
    o.privateUnit=false;o.resource=0;o.unit=0;
}
// Releases one owned Higgs, verified; throws (ownership kept) when its identity changed or the release did not hold.
void higgsReleaseOne(const discovery::Sampler& s,uint64_t b,WarriorOwned& o,const HiggsApi& api){
    higgsRequire(api.find&&api.release,"release/lookup callbacks missing");
#ifndef MUTANT_HIGGS_OWN_LOCATOR
    // Already gone: the game released him (no lookup, not live) or his slot holds another Higgs now (the same id, another
    // locator: live mx4, a gone group's member read the next group's Higgs). Nothing of ours is left to release: the
    // locator made for him is given back (no actor holds it), his private unit unlisted if empty, and he is forgotten.
    {const bool reused=o.locator&&get<uint64_t>(s,o.actor+game::GameActor::Locator)!=o.locator;
     const bool gone=!api.find(o.id)&&get<uint8_t>(s,o.actor+game::GameActor::Live,1)==0;
     if(reused||gone){
         higgsLocatorGone(s,b,o,api);
         if(o.privateUnit&&gone&&!reused)higgsPrivateUnitGone(s,b,o,api);
         return;}}
#endif
#ifndef MUTANT_HIGGS_OWNED
    KeptWarrior k;k.resource=o.resource;k.uuid=o.uuid;const auto p=higgsPool(s,b,k);const auto* x=p.of(o.actor);
    higgsRequire(p.units.unit==o.unit&&x&&x->id==o.id&&x->live==1&&api.find(o.id)==o.actor,"owned identity changed; nothing released");
#endif
#ifndef MUTANT_HIGGS_LOCATOR_SET
    // His release erases his rows of the game's locator set unchecked (bodypool.h, live mx4): all must be there.
    if(const auto why=bodypool::releasable(s,o.actor);!why.empty())higgsRequire(false,why+"; nothing released, ownership kept");
#endif
    const bool released=api.release(o.id);
#ifndef MUTANT_HIGGS_RELEASE
    higgsRequire(released&&!api.find(o.id)&&get<uint8_t>(s,o.actor+game::GameActor::Live,1)==0&&!get<uint64_t>(s,o.actor+game::GameActor::EntityWeak),"native release not verified; ownership retained");
#else
    (void)released;
#endif
    higgsLocatorGone(s,b,o,api);
    if(o.privateUnit)higgsPrivateUnitGone(s,b,o,api);
}
// Every owned Higgs, newest first; one that cannot be released stays owned (and the error is thrown after the rest).
void higgsReleaseOwned(const discovery::Sampler& s,uint64_t b,HiggsState& state,const HiggsApi& api){
    std::string failed;
    for(size_t i=state.owned.size();i-->0;){
        try{higgsReleaseOne(s,b,state.owned[i],api);state.owned.erase(state.owned.begin()+std::ptrdiff_t(i));}
        catch(const HiggsUnitWaiting&){}   // released; his private unit goes once his body is given back (higgsUnitSweep)
        catch(const std::exception& e){failed+=(failed.empty()?"":"; ")+hex(state.owned[i].id)+": "+e.what();}}
    higgsRequire(failed.empty(),failed);
}
size_t higgsUnitsWaiting(const discovery::Sampler& s,const HiggsState& state,const HiggsApi& api){
    size_t n=0;for(const auto& o:state.owned)if(o.privateUnit&&api.find&&!api.find(o.id)&&get<uint8_t>(s,o.actor+game::GameActor::Live,1)==0)++n;return n;
}
}
std::string higgsUnitSweep(const discovery::Sampler& s,uint64_t b,HiggsState& state,const HiggsApi& api){
    std::string out;if(!api.find)return out;
    for(size_t i=state.owned.size();i-->0;){
        auto& o=state.owned[i];
        if(!o.privateUnit||api.find(o.id)||get<uint8_t>(s,o.actor+game::GameActor::Live,1)!=0)continue;   // only a Higgs already gone
        const uint32_t id=o.id;const uint64_t unit=o.unit;
        try{higgsReleaseOne(s,b,o,api);state.owned.erase(state.owned.begin()+std::ptrdiff_t(i));
            out+="SPAWN Higgs "+hex(id)+": his body given back, his private unit "+hex(unit)+" unlisted and its resource released\n";}
        catch(const HiggsUnitWaiting&){}
        catch(const std::exception& e){out+="SPAWN Higgs "+hex(id)+": his private unit "+hex(unit)+" NOT unlisted: "+e.what()+"\n";}}
    return out;
}
void higgsInventory(const discovery::Sampler& s,uint64_t b,const MuleApi& api,const MissionApi& missions,const Log& log){
    humanInventory(s,b,api,missions,log);
    for(const auto& u:readUnits(s,b))if(u.vtable==HiggsUnitVtable){
        const auto actors=get<uint64_t>(s,u.address+game::GameActorUnit::Actors);
        for(uint32_t i=0;i<u.pool;++i){const auto actor=get<uint64_t>(s,actors+8*i),config=get<uint64_t>(s,actor+0x180),locator=get<uint64_t>(s,actor+game::GameActor::Locator);
            log("HIGGSINV actor "+hex(actor)+" locator "+hex(locator)+" locatorConfig "+pointerField(s,locator+0xb0)+" config "+hex(config)+" type "+hex(reflectedType(s,b,config))
                +" P1/P2/P3 "+field<float>(s,config+0x40)+","+field<float>(s,config+0x44)+","+field<float>(s,config+0x48)+"\n");
            for(auto offset:{0x20u,0x30u,0x50u,0x78u,0x88u})log("HIGGSINV config array "+hex(offset)+" count "+field<int32_t>(s,config+offset)+" data "+pointerField(s,config+offset+8)+"\n");
            const auto n=get<uint32_t>(s,actor+0x130);const auto data=get<uint64_t>(s,actor+0x138);
            for(uint32_t j=0;j<std::min(n,uint32_t(MaxComponents));++j){Vec3 v{};log("HIGGSINV candidate "+std::to_string(j)+" "+(s.read(data+24*j,v.data(),24)?text(v):"unknown")+"\n");}
        }}
}
void higgsRun(const discovery::Sampler& s,uint64_t b,const Command& c,const HiggsContext& context,HiggsState& state,const HiggsApi& api,const Log& log){
    const char* name=c.verb==Verb::HiggsKeep?HiggsKeep:c.verb==Verb::HiggsKept?HiggsKept:c.verb==Verb::HiggsRestore?HiggsRestore:c.verb==Verb::HiggsDrop?HiggsDrop:c.verb==Verb::HiggsAt?HiggsAt:HiggsRelease;
    auto say=[&](const std::string& row){log("SPAWN "+std::string(name)+": "+row+"\n");};
    auto& rapi=api.resources;
    try{
        higgsRequire(higgsCommand(c.verb)&&c.verb!=Verb::HiggsInv,"unsupported operation");
        higgsRequire(higgsGate(context,c.verb).empty(),higgsGate(context,c.verb));
        if(c.verb==Verb::HiggsKept){
            if(!state.kept){say("nothing kept");return;}
            const auto& h=*state.kept;const auto& k=h.refs;
            try{higgsSame(s,b,h,true);say("intact");}catch(const std::exception& e){say(e.what());}
            say("resource "+hex(k.resource)+" config "+hex(h.config)+" body stream "+streamText(bodyStream(s,k.resource))+" body "+hex(bodyData(s,k.resource))+" owned "+std::to_string(state.owned.size())+(k.streamed?" (streamed by humanload: no reference held)":""));
            for(const auto& hold:k.held)say("held "+hold.what+" "+hex(hold.object)+" references "+std::to_string(refs(s,hold.object)));
            for(const auto& l:k.slots)say("reference "+l.what+" "+pointerField(s,l.at)+(l.set?" (set by higgsrestore)":""));
            weaponsReport(s,b,k,{HiggsRifle,HiggsKnife,0},log,"higgs");
            {const auto missing=weaponsMissing(s,b,{HiggsRifle,HiggsKnife,0});
             say("realization: weapon ids [0x3c 0x4e 0x0] (the Higgs weapon component lists them itself, 0x2fcf7e0)"+(missing.empty()?std::string("; nothing missing"):"; MISSING: "+missing));
             say(missing.empty()?"realization ready: higgsat would not be refused for the weapons":"realization NOT ready: "+missing);}
            return;}
        if(c.verb==Verb::HiggsRelease){
            // Each owned Higgs is released only while live with its lookup naming it (higgsReleaseOne), so "released N"
            // means N were alive until this command (live sk1 read the old line as the game having removed him).
            const size_t before=state.owned.size();
            if(!before){say("no owned Higgs");return;}
            higgsReleaseOwned(s,b,state,api);
            const size_t waiting=higgsUnitsWaiting(s,state,api);
            say("released "+std::to_string(before)+" live Higgs: native lookup gone, live 0, body null"
                +(waiting?"; "+std::to_string(waiting)+" private unit(s) unlisted once his body is given back (owned until then)":std::string()));return;}
        higgsRequire(rapi.addRef&&rapi.release&&rapi.poke&&api.allocate&&api.free,"reference/memory callbacks missing");
        if(c.verb==Verb::HiggsKeep){
            higgsRequire(!state.kept&&state.owned.empty(),"something kept/owned already; release and drop first");
            KeptHiggs h;auto& k=h.refs;
            for(const auto& u:readUnits(s,b))if(u.vtable==HiggsUnitVtable){higgsRequire(!k.resource,"multiple Higgs resources");k.resource=u.resource;k.uuid=u.uuid;}
            higgsRequire(k.resource&&reflectedType(s,b,k.resource)==HiggsResourceType,"no exact loaded Higgs resource");
            k.resourceVtable=rvaOf(s,b,k.resource);const auto p=higgsPool(s,b,k);
            const auto* mission=p.alive();
            higgsRequire(mission&&api.find&&api.find(mission->id)==mission->actor,"keep needs the replay's live native Higgs actor");
            h.config=get<uint64_t>(s,mission->actor+0x180);h.locator=get<uint64_t>(s,mission->actor+game::GameActor::Locator);
            higgsRequire(reflectedType(s,b,h.config)==HiggsConfigType&&rvaOf(s,b,h.config)==HiggsConfigVtable,"no exact arena config");
            higgsRequire(s.read(h.config+0x40,h.lives.data(),12)&&s.read(mission->actor+0x16c,&h.stamina,4)&&h.stamina>0&&h.stamina<100000000,"phase life/stamina unreadable");
            for(auto life:h.lives)higgsRequire(std::isfinite(life)&&life>0&&life<1e8,"invalid phase life");
            higgsBody(s,b,k.resource);k.body=bodyData(s,k.resource);
            try{
                higgsHold(s,b,h,api,k.resource,"unit resource");higgsHold(s,b,h,api,h.config,"config");higgsHold(s,b,h,api,k.body,"body data");
                for(auto off:{BodyEntityResource,BodySecondResource})higgsHold(s,b,h,api,get<uint64_t>(s,k.body+off),"body resource "+hex(off),k.body,k.body+off);
                const auto entity=get<uint64_t>(s,k.body+BodyEntityResource);
                for(auto off:{0x48u,0x58u,0x68u,0x138u,0x140u,0x148u})higgsHold(s,b,h,api,get<uint64_t>(s,entity+off),"entity dependency "+hex(off),entity,entity+off);
                higgsArray(s,b,h,api,entity,EntityComponents,true);
                for(auto off:{0x20u,0x30u,0x50u})higgsArray(s,b,h,api,h.config,off,true);
                for(auto off:{0x78u,0x88u})higgsArray(s,b,h,api,h.config,off,false);
                higgsSame(s,b,h,true);
            }catch(...){for(auto it=k.held.rbegin();it!=k.held.rend();++it)rapi.release(it->object);throw;}
            // His weapon parameters come and go with the replay's file: held with what they reference.
#ifndef MUTANT_HIGGS_WEAPON_KEEP
            weaponsKeep(s,b,k,{HiggsRifle,HiggsKnife,0},rapi,log,HiggsKeep);
#endif
            state.kept=std::move(h);say("ready: "+std::to_string(state.kept->refs.held.size())+" objects held, "+std::to_string(state.kept->refs.slots.size())+" reference slots, "+std::to_string(state.kept->arrays.size())+" arrays; mission actor untouched");return;}
        higgsRequire(state.kept.has_value(),"nothing kept; higgskeep in replay 34 first, or humanload higgs");
        auto& h=*state.kept;auto& k=h.refs;
#ifndef MUTANT_HIGGS_STREAMED
        // humanload's objects hold no reference and need no restore; humanunload gives them back.
        higgsRequire(!k.streamed||c.verb==Verb::HiggsAt,"the Higgs unit was streamed by humanload: humanunload gives it back");
#endif
        if(c.verb==Verb::HiggsDrop){
#ifndef MUTANT_HIGGS_DROP_LIVE
            higgsRequire(state.owned.empty(),"owned actor remains; higgsrelease first");
#endif
            higgsSame(s,b,h,false);
            WarriorUnits units;higgsRequire(warriorUnits(s,b,k.resource,k.uuid,units),"unreadable unit list");
            // Restored references are shared with the unit: even a foreign live actor prevents clearing them.
#ifndef MUTANT_HIGGS_DROP_LIVE
            higgsRequire(!units.live,"a live Higgs still uses this resource");
#endif
            if(k.listed&&units.unit){
                higgsRequire(rapi.unlist&&get<uint64_t>(s,b+game::GameActorManager::Slot)==k.manager,"restored unit manager changed");higgsSame(s,b,h,true);
                rapi.unlist(k.resource);WarriorUnits after;
#ifndef MUTANT_HIGGS_UNLIST
                higgsRequire(warriorUnits(s,b,k.resource,k.uuid,after)&&!after.unit,"unit removal not verified; holds retained");
#endif
            }
            // The weapon parameters registered here leave the table before anything they name is given back.
#ifndef MUTANT_HIGGS_WEAPON_DROP
            if(const auto why=weaponsDrop(s,b,k,rapi,log,HiggsDrop);!why.empty())throw std::runtime_error(why);
#endif
            for(auto& a:h.arrays)if(a.set){
                higgsRequire(get<uint64_t>(s,a.owner+a.offset+8)==a.data&&get<uint32_t>(s,a.owner+a.offset)==a.count,"restored array changed; holds retained");
                uint8_t empty[16]{};rapi.poke(a.owner+a.offset,empty,16);
                higgsRequire(!get<uint64_t>(s,a.owner+a.offset+8)&&!get<uint32_t>(s,a.owner+a.offset),"array clear not verified");
                if(a.pointers)for(uint32_t i=0;i<a.count;++i){uint64_t o=0;std::memcpy(&o,a.bytes.data()+8*i,8);rapi.release(o);}
                api.free(a.data);a.set=false;a.data=0;a.count=0;a.bytes.clear();}
            for(auto& l:k.slots)if(l.set){uint64_t now=0;const auto status=slotNow(s,b,k,l,now);
                if(status==SlotNow::Restorable){l.set=false;continue;}
                higgsRequire(status==SlotNow::Kept,"restored slot changed; holds retained");
                const uint64_t none=0;rapi.poke(l.at,&none,8);higgsRequire(!get<uint64_t>(s,l.at),"slot clear not verified");rapi.release(l.object);l.set=false;}
            for(auto it=k.held.rbegin();it!=k.held.rend();++it){
                higgsRequire(rvaOf(s,b,it->object)==it->vtable&&refs(s,it->object),"held object changed; left alone");rapi.release(it->object);it->object=0;}
            state.kept.reset();say("unit removed, restored references/arrays undone, holds returned");return;}
        higgsSame(s,b,h,c.verb==Verb::HiggsAt);
        if(c.verb==Verb::HiggsRestore){
            higgsRequire(state.owned.empty()&&rapi.list&&rapi.link,"owned actor or missing listing/link callback");
            WarriorUnits units;higgsRequire(warriorUnits(s,b,k.resource,k.uuid,units),"unreadable unit list");
#ifndef MUTANT_HIGGS_UUID
            higgsRequire(units.sameUuid==(units.unit?1u:0u),"another resource has the held UUID");
#endif
            higgsRequire(get<uint64_t>(s,k.resource+BodyStream),"null body stream handle");
            // Arrays first: mandatory inputs use new engine storage after the replay frees the old storage.
            for(auto& a:h.arrays){const auto n=get<uint32_t>(s,a.owner+a.offset);const auto data=get<uint64_t>(s,a.owner+a.offset+8);
                if(!n&&!data&&a.count){
                    const auto buffer=api.allocate(a.bytes.size());higgsRequire(buffer,"array allocation failed");
                    std::vector<uint64_t> added;bool installed=false;
                    try{
                        rapi.poke(buffer,a.bytes.data(),a.bytes.size());std::vector<uint8_t> read(a.bytes.size());
                        higgsRequire(s.read(buffer,read.data(),read.size())&&read==a.bytes,"array buffer write not verified");
                        if(a.pointers)for(uint32_t i=0;i<a.count;++i){uint64_t o=0;std::memcpy(&o,a.bytes.data()+8*i,8);
                            const auto before=refs(s,o);rapi.addRef(o);higgsRequire(refs(s,o)==before+1,"array element reference not verified");added.push_back(o);}
                        struct {uint32_t count,capacity;uint64_t data;} header{a.count,a.count,buffer};
                        rapi.poke(a.owner+a.offset,&header,16);
                        installed=get<uint64_t>(s,a.owner+a.offset+8)==buffer&&get<uint32_t>(s,a.owner+a.offset)==a.count;
                        higgsRequire(installed,"array header write not verified");a.data=buffer;a.set=true;
                    }catch(...){if(!installed){for(auto it=added.rbegin();it!=added.rend();++it)rapi.release(*it);api.free(buffer);}throw;}
                    say("array "+hex(a.offset)+" rebuilt in engine storage, count "+std::to_string(a.count));
                }else if(a.pointers)for(uint32_t i=0;i<a.count;++i){uint64_t o=0;std::memcpy(&o,a.bytes.data()+8*i,8);
                    if(get<uint64_t>(s,data+8*i)==o)continue;
                    higgsSetSlot(s,rapi,data+8*i,o);k.slots.push_back({a.owner,data+8*i,o,"restored array element",true,a.offset,a.data,a.count});}}
            for(auto& l:k.slots){uint64_t now=0;if(slotNow(s,b,k,l,now)!=SlotNow::Restorable)continue;
                higgsSetSlot(s,rapi,l.at,l.object);l.set=true;say(l.what+" restored");}
            higgsSame(s,b,h,true);
            if(!bodyStream(s,k.resource))rapi.link(k.resource+BodyStream,k.body);
            higgsRequire(bodyStream(s,k.resource)!=0,"body relink not verified; no unit listed");
            // His weapon parameters before the unit: higgsat refuses while one is missing.
#ifndef MUTANT_HIGGS_WEAPON_RESTORE
            if(const auto why=weaponsRestore(s,b,k,rapi,c.mode==1?WeaponEntity::Held:WeaponEntity::None,log,HiggsRestore);!why.empty())say("weapons: "+why+"; higgsat refuses while a weapon id has no complete parameter");
#endif
            if(!units.unit){k.listed=true;k.manager=get<uint64_t>(s,b+game::GameActorManager::Slot);rapi.list(k.resource);}
            const auto p=higgsPool(s,b,k);say("unit "+hex(p.units.unit)+" pool "+std::to_string(p.units.pool)+" live "+std::to_string(p.live())+" body stream "+streamText(bodyStream(s,k.resource))+"; higgskept until loaded");return;}
        higgsRequire(c.verb==Verb::HiggsAt&&c.hasAt&&finite(c.at),"finite X Y Z required");
        // Lifted above the point (HiggsLift): placed or teleported below the terrain he falls through it (live sc4/sh1).
        Vec3 at=c.at;bool grounded=false;
        if(api.ground)if(const auto z=api.ground(at[0],at[1],c.at[2])){at[2]=*z+GroundLift;grounded=true;}
        // Hold (path=hold, the registry's `hold`): his battle ring, the points he teleports to, kept close to the point.
#ifndef MUTANT_HIGGS_HOLD_RING
        const double ringM=c.ring>0?double(c.ring):c.path==PathMode::Hold?HiggsHoldRingM:HiggsRingM;
#else
        const double ringM=HiggsRingM;
#endif
#ifndef MUTANT_HIGGS_LIFT
        if(!grounded)at[2]+=HiggsLift;
#endif
#ifndef MUTANT_HIGGS_PHASE
        higgsRequire(c.mode<=1,"phase 2/final finish and scripted transitions are gated; select 0 or 1");
#endif
        higgsBody(s,b,k.resource);
#ifndef MUTANT_HIGGS_FRESH
        // A counted old body can survive unload with deeper streamed references cleared. Hold it only to relink
        // the stream: creating from it would mistake an object reference for a streaming lease.
        const auto currentBody=bodyData(s,k.resource),currentEntity=get<uint64_t>(s,currentBody+BodyEntityResource);
        const auto oldEntity=std::find_if(k.slots.begin(),k.slots.end(),[&](const WarriorSlot& l){return l.owner==k.body&&l.at==k.body+BodyEntityResource;});
        // A streamed unit's body data was never retained: the stream the listing asked for loaded it now.
        if(!k.streamed)higgsRequire(currentBody!=k.body&&oldEntity!=k.slots.end()&&currentEntity!=oldEntity->object,
            "body/entity still the retained objects; wait for a fresh stream load, do not use cleared deep dependencies");
#endif
        // The body's weapon component asks the weapon system for these three ids and reads the answer untested
        // (0x2fcf7e0 -> 0x2bafaa0 -> 0x293a580; crash of 2026-11-24): no actor while one has no complete parameter.
        auto weapons=[&]{return weaponsMissing(s,b,{HiggsRifle,HiggsKnife,0});};
#ifndef MUTANT_HIGGS_WEAPON_AT
        higgsRequire(weapons().empty(),"the body's weapon component would fault (0x293a5c1): "+weapons());
#endif
        bool privateUnit=false;uint64_t unitRes=k.resource;std::array<uint8_t,16> unitUuid=k.uuid;HiggsPool p;
        auto dropClone=[&](uint64_t clone){if(!clone)return;if(api.destroyUnit)api.destroyUnit(clone);else if(rapi.release)rapi.release(clone);};
        auto unwindClone=[&](uint64_t clone,const std::array<uint8_t,16>& uuid,uint64_t unit){
            if(!clone)return;
            WarriorUnits u;
            if(warriorUnits(s,b,clone,uuid,u)&&u.unit){
                if(u.unit!=unit||u.live!=0||!rapi.unlist)return;
                rapi.unlist(clone);
                WarriorUnits after;if(!warriorUnits(s,b,clone,uuid,after)||after.unit)return;}
            dropClone(clone);};
        if(api.cloneUnit){
            higgsRequire(rapi.list&&rapi.unlist,"unit list/unlist callbacks missing");
#ifndef MUTANT_HIGGS_CLONE_LIMIT
            // Released ones still waiting for their unit count too: each holds a unit and a body's weapon slots until then.
            higgsRequire(state.owned.size()<MaxHiggsUnits,std::to_string(state.owned.size())+" Higgs owned: at most "+std::to_string(MaxHiggsUnits)+" at once (each his own unit, 3 weapon slots per body)");
#endif
            const auto units=readUnits(s,b);
            higgsRequire(units.size()<MaxUnits,"actor manager unit list full ("+std::to_string(units.size())+" of "+std::to_string(MaxUnits)+")");
            uint32_t end=0;
            for(const auto& u:units)if(u.vtable==HiggsUnitVtable)end=std::max(end,u.first+u.pool);
#ifndef MUTANT_HIGGS_CLONE_RANGE
            higgsRequire(end+1u<=0x2000u,"Higgs 13-bit actor id range exhausted (units end at "+std::to_string(end)+")");
#endif
            const uint64_t body=bodyData(s,k.resource);
            const uint64_t clone=api.cloneUnit(k.resource,body);
            const uint64_t tmplHandle=get<uint64_t>(s,k.resource+BodyStream);
            const uint64_t cloneHandle=clone?get<uint64_t>(s,clone+BodyStream):0;
            const auto cloneUuid=clone?uuidAt(s,clone+8):std::array<uint8_t,16>{};
            bool uuidTaken=false;
            for(const auto& u:units)if(u.resource==clone||u.uuid==cloneUuid)uuidTaken=true;
            bool ok=clone&&clone!=k.resource&&reflectedType(s,b,clone)==HiggsResourceType&&refs(s,clone)
                &&cloneHandle&&cloneHandle!=tmplHandle&&bodyStream(s,clone)==2&&bodyData(s,clone)==body;
#ifndef MUTANT_HIGGS_CLONE_POOL
            ok=ok&&get<uint32_t>(s,clone+0x20)==1&&get<uint32_t>(s,clone+0x24)==1;
#endif
#ifndef MUTANT_HIGGS_CLONE_DEFAULT
            ok=ok&&get<uint8_t>(s,clone+ResourceDefault)==0;
#endif
#ifndef MUTANT_HIGGS_CLONE_UUID
            ok=ok&&cloneUuid!=std::array<uint8_t,16>{}&&uuidAt(s,clone+game::BtUnitResource::Original)==cloneUuid&&cloneUuid!=k.uuid&&!uuidTaken;
#endif
            if(!ok){dropClone(clone);higgsRequire(false,"private Higgs unit clone contract invalid (pool 1, IsDefaultUnit 0, unique UUIDs, own loaded body stream)");}
            rapi.list(clone);
            try{
                KeptWarrior ck;ck.resource=clone;ck.uuid=cloneUuid;
                p=higgsPool(s,b,ck);
#ifndef MUTANT_HIGGS_CLONE_POOL
                higgsRequire(p.units.pool==1,"private Higgs unit did not list as pool 1");
#endif
                higgsRequire(p.live()==0,"private Higgs unit did not list empty");
                higgsBody(s,b,clone);
            }catch(...){unwindClone(clone,cloneUuid,p.units.unit);throw;}
            privateUnit=true;unitRes=clone;unitUuid=cloneUuid;
        }else{
            p=higgsPool(s,b,k);
#ifndef MUTANT_HIGGS_CLONE_POOL
            higgsRequire(p.units.pool==1,"multiple Higgs in one unit (pool "+std::to_string(p.units.pool)+") are unsafe (0x2ff01a0 makes fresh bodies only for actors[0]): use one private clone per Higgs");
#endif
        }
        WarriorOwned o{};
        try{
#ifndef MUTANT_HIGGS_BODY_POOL
            // No body another Higgs of this unit had: the game's reuse of one moves it before linking it, and his body
            // component then reads a null actor (0x2fd8a6b, live sc4 and mx1; bodypool.h). Free ones are destroyed now (he
            // gets a fresh body, at once); one not given back yet makes this wait ("coming").
            {const auto pool=bodypool::clear(s,p.units.unit,api.find,api.destroyBody,[&](const std::string& row){log("SPAWN "+row);},HiggsAt);
             higgsRequire(pool.room==bodypool::Room::Ready,pool.why);}
#endif
            const auto* slot=p.free();
#ifndef MUTANT_HIGGS_ROOM
            higgsRequire(slot,"Higgs pool of "+std::to_string(p.units.pool)+" fully occupied ("+std::to_string(state.owned.size())+" owned); mission actors are never released here");
#else
            if(!slot)slot=&p.slots.at(0);
#endif
            higgsRequire(api.find&&api.release&&api.insert,"native callbacks missing");
#ifndef MUTANT_HIGGS_ROOM
            higgsRequire(!api.find(slot->id),"free ID still resolves");
#endif
            // Unique setup+0 (actor+0xc) verified absent from S+0x38 and S+0x68 (research/multi-higgs.md): prevents
            // 0x2b91549's duplicate-serial short-circuit and S+0x68 key aliasing at release.
            uint32_t serial=0;
#ifdef MUTANT_HIGGS_SERIAL_FIXED
            serial=0x68696767u;
#elif defined(MUTANT_HIGGS_SERIAL_UNCHECKED)
            serial=((slot->id*0x9e3779b1u)^((++state.serialCounter)*0xc2b2ae35u))|1u;
#else
            const auto alloc=bodypool::allocateSerial(s,slot->id,0x68696767u,state.serialCounter);
            higgsRequire(alloc.value!=0,alloc.why);
            serial=alloc.value;
#endif
            // Reserve ownership before insertion: a native exception may already have set live. Cleanup uses the known
            // free pool identity, never a returned ID that could name a mission actor.
            // The unit's insertion (0x2dcff20) takes the first actor whose live byte is 0: the slot chosen here.
            o=WarriorOwned{slot->id,slot->actor,p.units.unit,unitRes,unitUuid,0,{},privateUnit,serial};
            // His own locator (the story's Higgs always has one): made before the insertion, given back with the actor.
            if(api.locator){o.locator=api.locator(at,h.config);
#ifndef MUTANT_HIGGS_LOCATOR
                if(!(o.locator&&reflectedType(s,b,o.locator)==0x4cac610&&get<uint64_t>(s,o.locator+HiggsLocatorConfigSlot)==h.config
                    &&uuidAt(s,o.locator+LocatorOriginal)==uuidAt(s,o.locator+8)&&uuidAt(s,o.locator+8)!=std::array<uint8_t,16>{})){
                    if(o.locator&&api.destroyLocator)api.destroyLocator(o.locator);
                    higgsRequire(false,"Higgs locator not made as asked (class, config, OriginalUUID = ObjectUUID): given back, no actor");}
#endif
                o.locatorKey=uuidAt(s,o.locator+8);}
        }catch(...){if(privateUnit)unwindClone(unitRes,unitUuid,p.units.unit);throw;}
        state.owned.push_back(o);
        auto forget=[&]{state.owned.erase(std::remove_if(state.owned.begin(),state.owned.end(),[&](const WarriorOwned& x){return x.id==o.id&&x.actor==o.actor;}),state.owned.end());};
        try{
            uint32_t id=game::GameActor::NoActor;const bool inserted=api.insert(p.units.unit,at,o.locator,o.serial,id);
            higgsRequire(inserted&&id==o.id&&api.find(id)==o.actor&&get<uint8_t>(s,o.actor+game::GameActor::Live)==1&&get<uint32_t>(s,o.actor+bodypool::ActorSerial)==o.serial,"insert/out-ID/serial/native lookup mismatch");
#ifndef MUTANT_HIGGS_WEAPON_AFTER
            // Checked again with the actor made, before the game's update can realize it: the catch releases it.
            higgsRequire(weapons().empty(),"the body's weapon component would fault (0x293a5c1): "+weapons());
#endif
            const auto fallback=get<uint64_t>(s,o.actor+0x180);
#ifndef MUTANT_HIGGS_POINTERS
            higgsRequire(get<uint64_t>(s,o.actor+game::GameActor::Unit)==o.unit&&get<uint64_t>(s,o.actor+game::GameActor::Locator)==o.locator
                &&fallback&&reflectedType(s,b,fallback)==HiggsConfigType&&(!o.locator||fallback==h.config),"initializer left invalid unit/locator/config");
#endif
            // Without a locator the initializer made a default config: the arena's replaces it. With one it took the
            // locator's config (the arena's) itself (0x2fc2668..0x2fc26a6).
            if(!o.locator){higgsSetSlot(s,rapi,o.actor+0x180,h.config);rapi.release(fallback);}
            else{const uint32_t id32=o.id;const uint8_t one=1;rapi.poke(o.locator+LocatorActorId,&id32,4);rapi.poke(o.locator+LocatorLive,&one,1);
                higgsRequire(get<uint32_t>(s,o.locator+LocatorActorId)==o.id&&get<uint8_t>(s,o.locator+LocatorLive)==1,"locator actor bookkeeping did not read back");}
            // life (%): his three phase lives scaled; his life is his phase's (HTN reads life / max life, both per actor).
            auto lives=h.lives;
#ifndef MUTANT_HIGGS_LIFE_SCALE
            if(c.life>0&&std::isfinite(c.life)&&c.life!=1)for(auto& l:lives)l*=c.life;
#endif
            rapi.poke(o.actor+0x160,lives.data(),12);rapi.poke(o.actor+0x16c,&h.stamina,4);
            // Real engine arrays: actor destructor/reinitialization owns their storage. Generate both arrays at the
            // caller's Z, replacing authored arena positions. No stack/vector address escapes this call.
            for(auto offset:{0x130u,0x140u}){
                std::array<Vec3,8> ring{};for(size_t i=0;i<ring.size();++i){double angle=6.283185307179586*double(i)/ring.size();ring[i]={at[0]+ringM*std::cos(angle),at[1]+ringM*std::sin(angle),at[2]};
#ifndef MUTANT_HIGGS_GROUND_RING
                    if(api.ground)if(const auto z=api.ground(ring[i][0],ring[i][1],c.at[2]))ring[i][2]=*z+GroundLift;   // each point on the ground under it
#endif
                    higgsRequire(finite(ring[i]),"ring exceeds coordinate bounds");}
                const auto buffer=api.allocate(sizeof ring);higgsRequire(buffer,"ring allocation failed");rapi.poke(buffer,ring.data(),sizeof ring);
                const auto old=get<uint64_t>(s,o.actor+offset+8);struct {uint32_t count,capacity;uint64_t data;} header{8,8,buffer};
#ifndef MUTANT_HIGGS_RING
                rapi.poke(o.actor+offset,&header,16);
#endif
                const bool installed=get<uint32_t>(s,o.actor+offset)==8&&get<uint64_t>(s,o.actor+offset+8)==buffer;
                if(!installed)api.free(buffer);
                higgsRequire(installed,"ring write not verified");
                if(old)api.free(old);}
            const uint8_t phase=uint8_t(c.mode),pending=3,zero=0;
            rapi.poke(o.actor+0x154,&phase,1);rapi.poke(o.actor+0x188,&pending,1);rapi.poke(o.actor+0x172,&zero,1);
            rapi.poke(o.actor+0x158,&lives.at(c.mode),4);rapi.poke(o.actor+0x15c,&h.stamina,4);
            higgsRequire(get<uint64_t>(s,o.actor+0x180)==h.config&&get<uint8_t>(s,o.actor+0x154)==phase
                &&get<float>(s,o.actor+0x158)==lives.at(c.mode),"config/phase/life write not verified");
            say("created id "+hex(o.id)+" actor "+hex(o.actor)+" serial "+hex(o.serial)+(privateUnit?" private unit "+hex(o.unit):"")+" phase "+std::to_string(phase)+" life "+field<float>(s,o.actor+0x158)+" ring 8 radius "+std::to_string(int(ringM))+" Z "+std::to_string(at[2])+(grounded?" (on the ground under the point, +"+std::to_string(GroundLift)+" m)":" (the point's "+std::to_string(c.at[2])+" lifted "+std::to_string(at[2]-c.at[2])+" m: no ground read)")+"; owned "+std::to_string(state.owned.size())+"; LOD/body/AI/damage unverified");
        }catch(...){
            const auto original=std::current_exception();
            auto& entry=state.owned.back();
            if(!get<uint8_t>(s,o.actor+game::GameActor::Live)){higgsLocatorGone(s,b,entry,api);
                // Owned until his unit can go (higgsUnitSweep); the creation's own error is what is said.
                try{higgsPrivateUnitGone(s,b,entry,api);}catch(const HiggsUnitWaiting&){say("his private unit goes once its body is given back");std::rethrow_exception(original);}
                forget();throw;}
            // Repair the mandatory config root before cleanup too: a native allocation failure must not leave a
            // live actor with null +0x180 even if its release is subsequently refused.
            if(!get<uint64_t>(s,o.actor+0x180))higgsSetSlot(s,rapi,o.actor+0x180,h.config);
            // A malformed output or half-initializer must never return a live actor to the update loop unchecked.
            try{higgsReleaseOne(s,b,entry,api);}
            catch(const HiggsUnitWaiting&){say("creation failed: actor released before update; his private unit goes once his body is given back");std::rethrow_exception(original);}
            forget();say("creation failed: actor released before update");throw;}
    }catch(const std::exception& e){log("SPAWN "+std::string(name)+" refused: "+e.what()+"\n");}
}

std::string higgsFallGuard(const discovery::Sampler& s,uint64_t b,HiggsState& state,const HiggsApi& api){
    std::string out;
    state.startZ.erase(std::remove_if(state.startZ.begin(),state.startZ.end(),[&](const auto& z){
        return std::none_of(state.owned.begin(),state.owned.end(),[&](const WarriorOwned& o){return o.id==z.first;});}),state.startZ.end());
    for(size_t i=state.owned.size();i-->0;){
        auto& o=state.owned[i];Vec3 at{};if(!s.read(o.actor+game::GameActor::Place,at.data(),24)||!std::isfinite(at[2]))continue;
        auto z=std::find_if(state.startZ.begin(),state.startZ.end(),[&](const auto& p){return p.first==o.id;});
        if(z==state.startZ.end()){state.startZ.push_back({o.id,at[2]});continue;}
#ifndef MUTANT_HIGGS_FALL
        if(at[2]>=z->second-HiggsFallM)continue;
#else
        if(at[2]>=z->second-HiggsFallM*1000)continue;
#endif
        const double from=z->second;const uint32_t id=o.id;
        try{higgsReleaseOne(s,b,o,api);state.owned.erase(state.owned.begin()+std::ptrdiff_t(i));
            out+="SPAWN Higgs "+hex(id)+" fell through the world (z "+std::to_string(int(at[2]))+", first seen at "+std::to_string(int(from))+"): released before the game unlinks his body\n";}
        catch(const std::exception& e){z->second=at[2];   // said again only after another HiggsFallM
            out+="SPAWN Higgs "+hex(id)+" fell through the world (z "+std::to_string(int(at[2]))+") and was NOT released: "+e.what()+"\n";}}
    return out;
}
std::string higgsWatch(const discovery::Sampler& s,uint64_t b,const HiggsState& state){
    std::string out;
    if(state.owned.empty())return "SPAWN higgswatch: no owned Higgs\n";
    for(const auto& o:state.owned){Vec3 at{};s.read(o.actor+game::GameActor::Place,at.data(),24);
        out+="SPAWN higgswatch: id "+hex(o.id)+" actor "+hex(o.actor)+" class "+hex(rvaOf(s,b,o.actor))+" id now "+hex(get<uint32_t>(s,o.actor+8))+" live "+std::to_string(get<uint8_t>(s,o.actor+game::GameActor::Live,0xff))
            +" LOD "+std::to_string(get<uint32_t>(s,o.actor+game::GameActor::Lod,0xffffffff))+" body "+hex(get<uint64_t>(s,o.actor+game::GameActor::EntityWeak))+" life "+field<float>(s,o.actor+0x158)
            +" phase "+std::to_string(get<uint8_t>(s,o.actor+0x154,0xff))+" pending "+std::to_string(get<uint8_t>(s,o.actor+0x188,0xff))+" at "+text(at)
            +" locator "+hex(get<uint64_t>(s,o.actor+game::GameActor::Locator))+(o.locator?" (ours "+hex(o.locator)+": actor id "+hex(get<uint32_t>(s,o.locator+LocatorActorId))+" live "+std::to_string(get<uint8_t>(s,o.locator+LocatorLive,0xff))+")":std::string(" (none)"))+"\n";}
    return out;
}
void humanInventory(const discovery::Sampler& s,uint64_t base,const MuleApi& api,const MissionApi& missions,const Log& log,const std::vector<WarriorOwned>* owned){
    // Deliberately independent of storyboss::readLocal: no BossBattle/replay early-return, no sharing or writes.
    const auto units=readUnits(s,base);size_t found=0;
    for(const auto& u:units){
        const auto type=reflectedType(s,base,u.resource);const auto muleType=get<uint8_t>(s,u.resource+0x58,0xff);
        if(u.vtable!=HiggsUnitVtable&&u.vtable!=CliffUnitVtable&&!(u.vtable==game::DSMuleGameActorUnit::Vtable&&(muleType==3||muleType==4)))continue;
        ++found;
        log("HUMANINV resource "+hex(u.resource)+" type "+hex(type)+" UUID "+fullUuid(s,u.resource+game::BtUnitResource::Original)+" unit "+hex(u.address)+" unitClass "+hex(u.vtable)+" MuleType "+(u.vtable==game::DSMuleGameActorUnit::Vtable?std::to_string(muleType):"n/a")+" pool "+std::to_string(u.pool)+" live "+std::to_string(u.live)+" bodyHandle "+pointerField(s,u.resource+0x38)+" streamFlags "+pointerField(s,get<uint64_t>(s,u.resource+0x38)+8)+" bodyData "+hex(bodyData(s,u.resource))+" bodyDataClass "+hex(rvaOf(s,base,bodyData(s,u.resource)))+" config "+(u.vtable==game::DSMuleGameActorUnit::Vtable?pointerField(s,u.resource+0x60):"n/a")+" variation "+(u.vtable==game::DSMuleGameActorUnit::Vtable?pointerField(s,u.resource+0x80):"n/a")+" scene/nav unknown\n");
        const auto actors=get<uint64_t>(s,u.address+game::GameActorUnit::Actors);
        for(uint32_t i=0;i<u.pool;++i){const auto a=get<uint64_t>(s,actors+8*i);if(!a)continue;
            const auto id=get<uint32_t>(s,a+8,game::GameActor::NoActor);const auto live=field<uint8_t>(s,a+game::GameActor::Live);
            std::string lookup="unknown";
#ifndef MUTANT_WARRIOR_INVENTORY_LOOKUP
            if(api.findActor)lookup=hex(api.findActor(id));
#else
            lookup=hex(actorOf(s,base,id));
#endif
            log("HUMANINV actor "+hex(a)+" class "+hex(rvaOf(s,base,a))+" id "+hex(id)+" kind "+std::to_string((id>>13)&0xff)+" poolSlot "+std::to_string(i)+" live "+live+" nativeLookup "+lookup+" matchesPool "+(lookup==hex(a)?"yes":"no/unknown")+" LOD "+field<uint32_t>(s,a+0x24)+" locator "+pointerField(s,a+0x18)+" weakBody "+pointerField(s,a+0x68)+" bodyClass "+hex(rvaOf(s,base,get<uint64_t>(s,a+0x68)>=0x20?get<uint64_t>(s,a+0x68)-0x20:0))+" components/weapon/target/AI unknown\n");
            if(u.vtable==HiggsUnitVtable)log("HUMANINV higgs "+hex(a)+" config "+pointerField(s,a+0x180)+" phase "+field<uint8_t>(s,a+0x154)+" life "+field<float>(s,a+0x158)+" pending "+field<int32_t>(s,a+0x188)+" fullLives "+field<float>(s,a+0x160)+","+field<float>(s,a+0x164)+","+field<float>(s,a+0x168)+" candidates "+field<int32_t>(s,a+0x130)+" marks "+field<int32_t>(s,a+0x140)+"\n");
            if(u.vtable==game::DSMuleGameActorUnit::Vtable)log("HUMANINV warrior "+hex(a)+" state "+field<uint32_t>(s,a+0xea0)+" flags "+field<uint32_t>(s,a+0xea4)+" reinforcementIndex "+std::to_string(listed(s,base,id))+" campMapSlot "+std::to_string(mapSlot(s,base+ReinforceCamps,CampEntry,id))+" routeMapSlot "+std::to_string(mapSlot(s,base+ReinforceRoutes,RouteEntry,id))+" (-1 means absent or unreadable)\n");
            // Actor fields the setup 0x2aae2d0 and the request 0x2b2dce0 write, and those the LOD pass 0x2ad13b0 reads.
            if(u.vtable==game::DSMuleGameActorUnit::Vtable&&get<uint8_t>(s,a+game::GameActor::Live))log("HUMANINV warrior "+hex(a)+" ai state11c "+field<uint32_t>(s,a+0x11c)+" flags120 "+pointerField(s,a+0x120)+" config "+pointerField(s,a+ActorConfig)+" unitConfig "+pointerField(s,a+ActorUnitConfig)+" variation "+pointerField(s,a+ActorVariation)+" stream "+pointerField(s,a+ActorStream)
                +" campEntry "+pointerField(s,a+0x350)+" campActor "+field<uint32_t>(s,a+0x374)+" timer "+field<float>(s,a+0x39c)+" lifetime "+field<float>(s,a+0x3a0)+" lodRank "+field<int32_t>(s,a+0x36c)+" noLod "+field<uint8_t>(s,a+ActorNoLod)+" pending "+pointerField(s,a+ActorPending)
                +" owned "+(owned&&std::any_of(owned->begin(),owned->end(),[&](const WarriorOwned& o){return o.actor==a&&o.id==id;})?"yes":"no")+"; target/weapon: no actor offset established (the entity's AI holds them)\n");
            if(u.vtable==CliffUnitVtable)log("HUMANINV cliff "+hex(a)+" locator "+pointerField(s,a+0xb0)+" config "+pointerField(s,a+0xb8)+" battlePoint "+pointerField(s,a+0x170)+" nextPoint "+pointerField(s,a+0x178)+" camp "+pointerField(s,a+0xd8)+" life "+field<float>(s,a+0x160)+" escapes "+field<int32_t>(s,a+0x210)+"\n");
        }
    }
    log("HUMANINV registered human/warrior resources "+std::to_string(found)+"; unregistered resources unknown (no heap scan)\n");
    const auto flags=get<uint64_t>(s,base+game::DSGameState::Slot);
    log("HUMANINV gameFlags "+pointerField(s,flags+8)+" initialHiggsPhase "+field<int8_t>(s,base+0x7bff310)+" replayFact12 "+(missions.replayRuns?std::to_string(missions.replayRuns()):"unknown")+"\n");
    for(uint32_t id:{20615u,25320u}){Command c;c.verb=Verb::MissionCheck;c.address=id;
        if(missions.lookup&&missions.canStart&&missions.busy)missionCheck(s,base,c,missions,log);
        else log("HUMANINV mission "+std::to_string(id)+" gates unknown\n");}
    if(api.objects&&tableType(s,base,base+MissionSceneVtable)){const auto scenes=api.objects(tableType(s,base,base+MissionSceneVtable));
        log("HUMANINV registry mission scenes "+std::to_string(scenes.size())+"; completeness/arena match unknown\n");
        for(const auto scene:scenes){if(rvaOf(s,base,scene)!=MissionSceneVtable){log("HUMANINV scene "+hex(scene)+" class mismatch\n");continue;}
            log("HUMANINV scene "+hex(scene)+" UUID "+fullUuid(s,scene+MissionScene)+" activation "+pointerField(s,scene+ActivationFact)+" unloading "+pointerField(s,scene+UnloadingFact)+" fact values unknown (scenefact ADDRESS 2)\n");}}
    else log("HUMANINV scene registry unavailable\n");
}

// ---- Natives ----
#ifdef _WIN32
namespace {
void check(discovery::Sampler& s,uint64_t rva,std::initializer_list<uint8_t> want,const char* what){
    std::vector<uint8_t> got(want.size());
    if(!s.read(s.base+rva,got.data(),got.size())||!std::equal(got.begin(),got.end(),want.begin()))throw std::runtime_error(std::string(what)+" differs from the pinned image");
}
}
#endif
CatcherApi nativeCatcher(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the catcher natives need the game (Windows)");
#else
    check(s,game::CatcherNative::Request,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},"the fight request 0x29fafb0");
    check(s,game::CatcherNative::FightRuns,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x99,0xe8,0x00,0x00},"the running-fight guard 0x2a15050");
    check(s,game::CatcherNative::InSphere,{0xc5,0xfb,0x10,0x52,0x10,0xc5,0xfb,0x10,0x4a,0x08,0xc5,0xfb,0x10,0x02,0x48,0x8b},"the cleared-sphere guard 0x2a158e0");
    check(s,game::CatcherNative::Command,{0x40,0x55,0x48,0x8d,0x6c,0x24,0xa9,0x48,0x81,0xec,0xd0,0x00,0x00,0x00,0x48,0x8b},"the catcher command 0x2a928c0");
    check(s,game::CatcherNative::Eligible,{0x48,0x8b,0xc4,0x48,0x89,0x58,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56},"the territory check 0x2a15c00");
    check(s,game::GameActorManager::ActorById,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83},"the actor lookup 0x22fa980");
    check(s,KindOf,{0x80,0x79,0x04,0x04,0x75,0x1e,0x80,0x7a,0x04,0x04,0x75,0x18,0x80,0x79,0x06,0x00},"the kind check 0x19f4770");
    const uint64_t B=s.base;CatcherApi a;
    auto manager=[B]{return *reinterpret_cast<uint64_t*>(B+game::DSCatcherManager::Slot);};
    a.running=[B,manager]{const uint64_t C=manager();return C&&reinterpret_cast<bool(*)(uint64_t)>(B+game::CatcherNative::FightRuns)(C);};
    a.cleared=[B,manager](const Vec3& p){const uint64_t C=manager();return !C||reinterpret_cast<bool(*)(uint64_t,const double*)>(B+game::CatcherNative::InSphere)(C,p.data());};
    a.usable=[B,manager](uint64_t territory){const uint64_t C=manager();return C&&territory&&reinterpret_cast<bool(*)(uint64_t,uint64_t)>(B+game::CatcherNative::Eligible)(C,territory);};
    a.request=[B,manager](const Vec3& p,uint8_t type)->uint32_t{
        const uint64_t C=manager();if(!C)return game::GameActor::NoActor;
        // puppet::Transform: 3 f64 and 9 f32; command 0 passes the identity rotation (image+0x4591d70).
        alignas(16) uint8_t t[0x40]{};std::memcpy(t,p.data(),24);const float identity[9]={1,0,0,0,1,0,0,0,1};std::memcpy(t+24,identity,36);
        return reinterpret_cast<uint32_t(*)(uint64_t,const uint8_t*,uint8_t,uint64_t,uint32_t)>(B+game::CatcherNative::Request)(C,t,type,0,1);};
    a.mark=[B,manager](uint32_t id){
        // Catcher command 0 after its request (0x2a92b85..0x2a92c0e): the actor's flag bit 47 at +0xe0 when it is of the
        // catcher kind (image+0x4c00660), then C+0x112 = 1, and C+0x111 = 1 while C+0x110 is set.
        const uint64_t M=*reinterpret_cast<uint64_t*>(B+game::GameActorManager::Slot);
        if(M)if(uint64_t actor=reinterpret_cast<uint64_t(*)(uint64_t,uint32_t)>(B+game::GameActorManager::ActorById)(M,id&game::GameActor::NoActor)){
            auto* vt=*reinterpret_cast<uint64_t**>(actor);const uint64_t info=reinterpret_cast<uint64_t(*)(uint64_t)>(vt[0])(actor);
            const uint16_t mine=*reinterpret_cast<uint16_t*>(info),lo=*reinterpret_cast<uint16_t*>(B+CatcherKind),span=*reinterpret_cast<uint16_t*>(B+CatcherKind+2);
            const bool kind=int16_t(mine|lo)<0?reinterpret_cast<bool(*)(uint64_t,uint64_t)>(B+KindOf)(info,B+CatcherKind):uint16_t(mine-lo)<=span;
            if(kind)*reinterpret_cast<uint64_t*>(actor+0xe0)|=0x800000000000ull;}
        const uint64_t C=manager();
        if(C){*reinterpret_cast<uint8_t*>(C+0x112)=1;if(*reinterpret_cast<uint8_t*>(C+0x110))*reinterpret_cast<uint8_t*>(C+0x111)=1;}};
    a.command=[B](uint8_t k){reinterpret_cast<void(*)(uint8_t)>(B+game::CatcherNative::Command)(k);};
    check(s,ActorRelease,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},"the actor release 0x22fbd10");
    a.find=[B](uint32_t id){const uint64_t M=*reinterpret_cast<uint64_t*>(B+game::GameActorManager::Slot);return M?reinterpret_cast<uint64_t(*)(uint64_t,uint32_t)>(B+game::GameActorManager::ActorById)(M,id&game::GameActor::NoActor):0;};
    a.release=[B](uint32_t id){const uint64_t M=*reinterpret_cast<uint64_t*>(B+game::GameActorManager::Slot);return M&&reinterpret_cast<bool(*)(uint64_t,const uint32_t*)>(B+ActorRelease)(M,&id);};
    // The end message to one fight (catcher command 1 calls it with id -1 at 0x2a92aa4): rcx C, edx the id, r8 a u32
    // reason, r9d 0, [rsp+0x20] 0; it takes the manager's lock C+0xe8 itself.
    check(s,game::CatcherNative::EndReason,{0x4c,0x8b,0xdc,0x55,0x53,0x49,0x8d,0x6b,0xa9,0x48,0x81,0xec,0xb8,0x00,0x00,0x00},"the fight end message 0x2a6cf20");
    a.endOne=[B,manager](uint32_t id){
        const uint64_t C=manager();if(!C||!id||id==0xffffffffu)return;   // never 0 (the newest) or -1 (every fight)
        const uint32_t reason=EndReason;
        reinterpret_cast<void(*)(uint64_t,uint32_t,const uint32_t*,uint32_t,uint32_t)>(B+game::CatcherNative::EndReason)(C,id,&reason,0,0);};
    a.poke=[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);};
    return a;
#endif
}
MuleApi nativeMules(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the MULE natives need the game (Windows)");
#else
    check(s,Reinforce,{0x4c,0x8b,0xdc,0x49,0x89,0x73,0x18,0x49,0x89,0x7b,0x20,0x41,0x55,0x41,0x56,0x41},"the reinforcement request 0x2b2dce0");
    check(s,ActorRelease,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},"the actor release 0x22fbd10");
    check(s,game::Engine::Free,{0x48,0x83,0xec,0x28,0x4c,0x8b,0xc1,0x48,0x85,0xc9,0x0f,0x84,0xbb,0x00,0x00,0x00},"the game's free 0x19d5870");
    check(s,RegistryQuery,{0x48,0x8b,0xc4,0x57,0x48,0x81,0xec,0x90,0x00,0x00,0x00,0x48,0x89,0x58,0x20,0x48},"the registry query 0x1a8fab0");
    check(s,MapErase,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},"the map erase 0x1982ef0");
    check(s,game::GameActorManager::ActorById,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83},"the actor lookup 0x22fa980");
    auto teleport=mod::enemyposes::nativeTeleport(s);
    const uint64_t B=s.base;MuleApi a;
    a.objects=[B](uint64_t type){
        // As 0x2b2dce0 finds them: a query {type, 0, 0, 1} on the world registry, an Array<ptr> freed with the game's free.
        std::vector<uint64_t> out;const uint64_t registry=*reinterpret_cast<uint64_t*>(B+RegistrySlot);if(!registry)return out;
        struct {uint64_t type,a,b;uint32_t one,pad;} query{B+type,0,0,1,0};
        struct {int32_t count,capacity;uint64_t* data;} array{0,0,nullptr};
        reinterpret_cast<void(*)(uint64_t,void*,void*,uint32_t)>(B+RegistryQuery)(registry,&query,&array,1);
        for(int32_t i=0;i<array.count&&array.data;++i)out.push_back(array.data[i]);
        if(array.data)reinterpret_cast<void(*)(void*)>(B+game::Engine::Free)(array.data);
        return out;};
    a.paths=[objects=a.objects]{return objects(PatrolPathType);};
    a.findActor=[B](uint32_t id){const auto M=*reinterpret_cast<uint64_t*>(B+game::GameActorManager::Slot);
        return M?reinterpret_cast<uint64_t(*)(uint64_t,uint32_t)>(B+game::GameActorManager::ActorById)(M,id):0;};
    a.reinforceSelected=[B,&s](uint64_t path,uint32_t n,uint64_t resource){
        return requestWarriors(s,B,reinterpret_cast<ReinforceFn>(B+Reinforce),reinterpret_cast<FreeFn>(B+game::Engine::Free),path,n,resource);};
    a.reinforce=[B](uint64_t path,uint32_t n){return request(reinterpret_cast<ReinforceFn>(B+Reinforce),reinterpret_cast<FreeFn>(B+game::Engine::Free),path,n);};
    a.move=[teleport](uint64_t actor,const Vec3& at){mod::enemyposes::Place p;p.position=at;p.rotation={1,0,0,0,1,0,0,0,1};return teleport(actor,p);};
    a.release=[B](uint32_t id){const uint64_t M=*reinterpret_cast<uint64_t*>(B+game::GameActorManager::Slot);return M&&reinterpret_cast<bool(*)(uint64_t,const uint32_t*)>(B+ActorRelease)(M,&id);};
    a.erase=[B](uint64_t map,int32_t slot){reinterpret_cast<void(*)(uint64_t,int32_t)>(B+MapErase)(map,slot);};
    a.poke=[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);};
    return a;
#endif
}
WarriorApi nativeWarriors(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the warrior natives need the game (Windows)");
#else
    check(s,ListUnits,{0x40,0x53,0x55,0x56,0x57,0x48,0x83,0xec,0x78,0x48,0x8b,0x05,0x50,0x63,0xc6,0x02},"the actor manager's loaded-objects handler 0x22facd0");
    check(s,UnlistUnits,{0x4c,0x8b,0xdc,0x53,0x55,0x56,0x57,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec},"the actor manager's removed-objects handler 0x22fb000");
    check(s,LodFinish,{0x40,0x53,0x48,0x83,0xec,0x20,0x80,0x79,0x20,0x00,0x48,0x8b,0xd9,0x74,0x14,0x48},"the LOD finish 0x22f6e90");
    check(s,MuleBodyCreate,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57},"the MULE actor's body creation 0x2ab4db0");
    check(s,CollectionAdd,{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48,0x89,0x74,0x24,0x38,0x48},"the collection add 0x1c17b40");
    check(s,CollectionIndex,{0x40,0x55,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x70,0x48,0x8d},"the collection index 0x1907da0");
    check(s,CollectionDestroy,{0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48},"the collection destructor 0x19064f0");
    check(s,ObjectRelease,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xb8,0xff,0xff,0xff,0xff,0xf0,0x0f},"the engine release 0x19f5e50");
    check(s,StreamLink,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},"the streaming manager's link 0x1ddb370");
    check(s,StreamRequest,{0x48,0x8b,0x02,0x4c,0x8b,0x08,0x4d,0x85,0xc9,0x74,0x20,0x49,0x83,0x79,0x10,0x00},"the streaming manager's request 0x1ddf0f0");
    check(s,StreamRefDestroy,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0x82,0xa1,0x00,0x00,0x48,0x8b},"the streaming reference's teardown 0x1dda190");
    check(s,StreamHandleAlloc,{0xe9,0x7b,0x7c,0xfc,0xff,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc},"the streaming handle's allocator 0x1a0d9d0");
    if(get<uint64_t>(s,s.base+StreamManagerVtable+0x38)!=s.base+StreamRequest)throw std::runtime_error("the streaming manager's request slot changed");
    check(s,WeaponRegister,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57},"the weapon system's loaded-objects handler 0x29281f0");
    check(s,WeaponUnregister,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x6c,0x24,0x20,0x56,0x57,0x41,0x54,0x41,0x56},"the weapon system's removed-objects handler 0x292b820");
    if(*reinterpret_cast<uint64_t*>(s.base+CollectionVtable)!=s.base+0x1906230)throw std::runtime_error("the object collection's vtable differs from the pinned image");
    if(get<uint64_t>(s,s.base+game::DSMuleGameActor::Vtable+0x100)!=s.base+MuleBodyCreate)throw std::runtime_error("the MULE actor's body creation slot changed");
    if(get<uint64_t>(s,s.base+StreamManagerVtable+0x18)!=s.base+StreamLink)throw std::runtime_error("the streaming manager's link slot changed");
    const uint64_t B=s.base;WarriorApi a;
    a.addRef=[](uint64_t object){__atomic_fetch_add(reinterpret_cast<uint32_t*>(object+RefCount),1u,__ATOMIC_SEQ_CST);};
    a.release=[B](uint64_t object){reinterpret_cast<void(*)(uint64_t)>(B+ObjectRelease)(object);};
    // A collection holding the unit resource, handed to the actor manager's handler as its file's load (or unload) does
    // (the catcher manager's handler passes its collection on the same way, 0x2a1cf47 / 0x2a27700).
    auto handle=[B](uint64_t handler,uint64_t resource){
        const uint64_t M=*reinterpret_cast<uint64_t*>(B+game::GameActorManager::Slot);if(!M)return;
        struct Collection{uint64_t vtable,index0,index1;int32_t count,capacity;uint64_t data;} c{B+CollectionVtable,0,0,0,0,0};
        reinterpret_cast<void(*)(Collection*,uint64_t)>(B+CollectionAdd)(&c,resource);
        reinterpret_cast<void(*)(Collection*)>(B+CollectionIndex)(&c);
        try{reinterpret_cast<void(*)(uint64_t,Collection*)>(B+handler)(M,&c);}
        catch(...){reinterpret_cast<void(*)(Collection*)>(B+CollectionDestroy)(&c);throw;}
        reinterpret_cast<void(*)(Collection*)>(B+CollectionDestroy)(&c);};
    // The same for the weapon system: its handlers take the weapon and projectile parameters of a collection
    // (0x366b38b / 0x366b75a hand every loaded and removed collection to them).
    auto weapons=[B](uint64_t handler,const std::vector<uint64_t>& objects){
        const uint64_t system=*reinterpret_cast<uint64_t*>(B+WeaponSystemSlot);if(!system||objects.empty())return;
        struct Collection{uint64_t vtable,index0,index1;int32_t count,capacity;uint64_t data;} c{B+CollectionVtable,0,0,0,0,0};
        for(const auto object:objects)reinterpret_cast<void(*)(Collection*,uint64_t)>(B+CollectionAdd)(&c,object);
        reinterpret_cast<void(*)(Collection*)>(B+CollectionIndex)(&c);
        try{reinterpret_cast<void(*)(uint64_t,Collection*)>(B+handler)(system,&c);}
        catch(...){reinterpret_cast<void(*)(Collection*)>(B+CollectionDestroy)(&c);throw;}
        reinterpret_cast<void(*)(Collection*)>(B+CollectionDestroy)(&c);};
    // A StreamingRef as its type's constructor 0x1dd55f0 makes it (a zeroed 16-byte handle from 0x1a0d9d0), in a
    // cell of the mod's own: linked to the object (mode 0), then requested as a unit's start requests its body.
    a.streamOpen=[B](uint64_t object)->uint64_t{
        const uint64_t manager=*reinterpret_cast<uint64_t*>(B+StreamManagerSlot);
        if(!manager||*reinterpret_cast<uint64_t*>(manager)!=B+StreamManagerVtable||!object)return 0;
        auto* handle=reinterpret_cast<uint64_t*>(reinterpret_cast<uint64_t(*)(size_t)>(B+StreamHandleAlloc)(0x10));
        if(!handle)return 0;
        handle[0]=handle[1]=0;auto* cell=new uint64_t(reinterpret_cast<uint64_t>(handle));
        reinterpret_cast<void(*)(uint64_t,uint64_t*,uint64_t,uint8_t)>(B+StreamLink)(manager,cell,object,0);
        reinterpret_cast<void(*)(uint64_t,uint64_t*,uint8_t)>(B+StreamRequest)(manager,cell,7);
        return reinterpret_cast<uint64_t>(cell);};
    a.streamClose=[B](uint64_t ref){if(!ref)return;
        auto* cell=reinterpret_cast<uint64_t*>(ref);
        if(*cell)reinterpret_cast<void(*)(uint64_t*)>(B+StreamRefDestroy)(cell);
        delete cell;};
    a.registerWeapons=[weapons](const std::vector<uint64_t>& objects){weapons(WeaponRegister,objects);};
    a.unregisterWeapons=[weapons](const std::vector<uint64_t>& objects){weapons(WeaponUnregister,objects);};
    a.list=[handle](uint64_t r){handle(ListUnits,r);};
    a.unlist=[handle](uint64_t r){handle(UnlistUnits,r);};
    a.promote=[B](uint64_t actor){reinterpret_cast<void(*)(uint64_t)>(B+LodFinish)(actor);};
    a.poke=[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);};
    // vt[+0x18](manager, ref, object, mode): links the reference to the object's stream entry; mode 0 requests nothing.
    a.link=[B](uint64_t ref,uint64_t object){
        const uint64_t manager=*reinterpret_cast<uint64_t*>(B+StreamManagerSlot);
        if(!manager||*reinterpret_cast<uint64_t*>(manager)!=B+StreamManagerVtable)return;
        reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,uint8_t)>(B+StreamLink)(manager,ref,object,0);};
    return a;
#endif
}
bool higgsPins(const discovery::Sampler& s,uint64_t b){
#ifndef MUTANT_HIGGS_PINS
    struct Pin {uint64_t rva;std::array<uint8_t,16> bytes;};
    static const Pin pins[]={
        {0x2fc58e0,{{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0xe8,0xc2,0x23,0x33,0xff,0x48,0x8b}}},
        {0x22f8aa0,{{0xc5,0xf8,0x10,0x2,0xc5,0xf8,0x11,0x41,0x28,0xc5,0xfb,0x10,0x4a,0x10,0xc5,0xfb}}},
        {0x2fdd890,{{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x5,0x8f,0x37,0xf8}}},
        {0x2dcffb0,{{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x41,0x48,0x48,0x8b}}},
        {0x2dc9ed0,{{0x48,0x63,0x81,0x20,0x2,0x0,0x0,0x4c,0x8b,0xd1,0x85,0xc0,0x74,0x58,0x4c,0x8b}}},
        {0x18e9b10,{{0xc2,0x0,0x0,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc}}},
        {0x2dcff20,{{0x48,0x89,0x5c,0x24,0x8,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48}}},
        {0x2fc2610,{{0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x50,0x4c,0x89,0x6c,0x24,0x48}}},
        {0x2dc9210,{{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0x82,0xe9,0x52,0xff,0x48,0x8b}}},
        {0x22f7ba0,{{0x48,0x89,0x5c,0x24,0x8,0x57,0x48,0x83,0xec,0x20,0x8b,0x2,0x48,0x8b,0xda,0x89}}},
        {0x2dc9f40,{{0x40,0x53,0x48,0x83,0xec,0x20,0x83,0xb9,0x20,0x2,0x0,0x0,0x0,0x48,0x8b,0xda}}},
        {0x2fc90d0,{{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0x32,0xa,0x92,0xfe,0x48,0x8b}}},
        {0x2ff0010,{{0x40,0x56,0x48,0x83,0xec,0x30,0x80,0xb9,0x54,0x1,0x0,0x0,0x3,0x48,0x8b,0xf1}}},
        {0x2fe3320,{{0x48,0x83,0xec,0x28,0x88,0x91,0x54,0x1,0x0,0x0,0xc6,0x81,0x72,0x1,0x0,0x0}}},
        {0x19d5770,{{0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x65,0x48,0x8b,0x4,0x25,0x58}}},
        {0x19d5870,{{0x48,0x83,0xec,0x28,0x4c,0x8b,0xc1,0x48,0x85,0xc9,0xf,0x84,0xbb,0x0,0x0,0x0}}},
        {0x22fbd10,{{0x48,0x89,0x5c,0x24,0x8,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48}}},
        {0x22fa980,{{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83}}},
        {0x19f12f0,{{0x40,0x53,0x48,0x83,0xec,0x20,0xf,0xb6,0x51,0x4,0x33,0xdb,0x83,0xfa,0x6,0x77}}},
        {0x2e3e130,{{0x48,0x89,0x5c,0x24,0x8,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48}}},
        {0x2b914b0,{{0x48,0x8b,0xc4,0x48,0x83,0xec,0x78,0x48,0x89,0x58,0xf8,0x41,0x8b,0xd8,0x48,0x89}}},
        {0x2afa9c0,{{0x48,0x8d,0x41,0x50,0xb9,0x4,0x0,0x0,0x0,0xf,0x1f,0x80,0x0,0x0,0x0,0x0}}},
        {0x19f4830,{{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x44,0x0f,0xb6,0x49,0x04,0x4c}}},
        {HiggsResourceCtor,{{0x48,0x85,0xd2,0x74,0x1f,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xca,0x48,0x8b,0xda}}},
        {HiggsResourceDtor,{{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8d,0x4a,0x38,0x48,0x8b,0xda,0xe8,0xce,0x32}}},
    };
    for(const auto& p:pins){std::array<uint8_t,16> got{};if(!s.read(b+p.rva,got.data(),got.size())||got!=p.bytes)return false;}
    for(auto slot:{std::pair<uint64_t,uint64_t>{HiggsUnitVtable+0x28,HiggsInsert},{HiggsUnitVtable+0x130,0x2dc9f40},
        {HiggsActorVtable+0xb8,HiggsInit},{HiggsActorVtable+0xb0,0x2fc90d0},{HiggsActorVtable+0xe0,0x2ff0010},{HiggsActorVtable+0x10,0x22f8aa0},
        {HiggsActorVtable+0x48,0x2fc58e0},{HiggsActorVtable+0x50,0x2fdd890},{HiggsUnitVtable+0x100,0x18e9b10},
        {HiggsUnitVtable+0x30,0x2dcffb0},{HiggsUnitVtable+0x138,0x2dc9ed0},
        {HiggsResourceType+0x20,HiggsResourceCtor},{HiggsResourceType+0x28,HiggsResourceDtor}})
        if(get<uint64_t>(s,b+slot.first)!=b+slot.second)return false;
#else
    (void)s;(void)b;
#endif
    return true;
}
HiggsApi nativeHiggs(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("Higgs natives need Windows");
#else
    if(!higgsPins(s,s.base))throw std::runtime_error("Higgs native prologue/vtable pins differ");
    const auto b=s.base;HiggsApi a;a.resources=nativeWarriors(s);a.destroyBody=bodypool::native(s);
    a.find=[&s,b](uint32_t id){if(!higgsPins(s,b))throw std::runtime_error("Higgs lookup pins changed");
        const auto m=get<uint64_t>(s,b+game::GameActorManager::Slot);return m?reinterpret_cast<uint64_t(*)(uint64_t,uint32_t)>(b+game::GameActorManager::ActorById)(m,id):0;};
    a.release=[&s,b](uint32_t id){if(!higgsPins(s,b))throw std::runtime_error("Higgs release pins changed");
        const auto m=get<uint64_t>(s,b+game::GameActorManager::Slot);return m&&reinterpret_cast<bool(*)(uint64_t,const uint32_t*)>(b+ActorRelease)(m,&id);};
    a.allocate=[&s,b](size_t n){if(!higgsPins(s,b))throw std::runtime_error("Higgs allocation pins changed");
        return reinterpret_cast<uint64_t(*)(uint64_t,size_t)>(b+GameRealloc)(0,n);};
    a.free=[&s,b](uint64_t p){if(!higgsPins(s,b))throw std::runtime_error("Higgs free pins changed");reinterpret_cast<void(*)(uint64_t)>(b+game::Engine::Free)(p);};
    a.insert=[&s,b](uint64_t unit,const Vec3& at,uint64_t locator,uint32_t serial,uint32_t& id){
        if(!higgsPins(s,b))throw std::runtime_error("Higgs insertion pins changed");
        for(auto rva:{0x7bf29b8u,0x7bf9a48u,uint32_t(game::MuleManager::Slot),uint32_t(game::DSGameState::Slot)})
            if(!get<uint64_t>(s,b+rva)||!imageObject(s,b,get<uint64_t>(s,b+rva)))throw std::runtime_error("Higgs initializer/update singleton missing");
        KeptWarrior k;k.resource=get<uint64_t>(s,unit+game::GameActorUnit::Resource);k.uuid=uuidAt(s,k.resource+game::BtUnitResource::Original);
        const auto p=higgsPool(s,b,k);higgsBody(s,b,k.resource);
        const auto* freeSlot=p.free();
        if(p.units.unit!=unit||!freeSlot||!finite(at))throw std::runtime_error("Higgs pool changed (no free actor) at native boundary");
        if(const auto why=bodypool::serialAvailable(s,freeSlot->id,serial);!why.empty())throw std::runtime_error("Higgs serial invalid at native boundary: "+why);
        alignas(16) std::array<uint8_t,0x58> setup{};
        std::memcpy(setup.data(),&serial,4);std::memcpy(setup.data()+8,at.data(),24);
        const float rotation[9]={1,0,0,0,1,0,0,0,1};std::memcpy(setup.data()+0x20,rotation,36);
        // +0x48 the actor's own counted locator (higgsat made it), or null; +0x50 = 0.
        std::memcpy(setup.data()+0x48,&locator,8);
        return reinterpret_cast<bool(*)(uint64_t,const void*,uint32_t*)>(b+HiggsInsert)(unit,setup.data(),&id);};
    // One private DSHiggsGameActorUnitResource clone per Higgs (0x19f4830 + 0x4cac490, ctor 0x2faa840): pool 1,
    // IsDefaultUnit 0, unique ObjectUUID (+0x8) and OriginalUUID (+0x40), its own StreamingRef (+0x38) linked and
    // requested at level 8 to Higgs's loaded body data (never memcpy'd from the template).
    {auto wa=a.resources;
     a.cloneUnit=[&s,b,wa](uint64_t source,uint64_t body)->uint64_t{
         if(!higgsPins(s,b))throw std::runtime_error("Higgs clone pins changed");
         const uint64_t sm=get<uint64_t>(s,b+StreamManagerSlot);
         if(!sm||get<uint64_t>(s,sm)!=b+StreamManagerVtable||!source||!body)return 0;
         const uint64_t r=reinterpret_cast<uint64_t(*)(uint64_t)>(b+0x19f4830)(b+HiggsResourceType);if(!r)return 0;
         wa.addRef(r);
         try{
             // "higgsunt" and the new object's own address: unique among live objects, also after a hot reload
             // (a counter restarts there while units listed before it still carry its UUIDs).
             std::array<uint8_t,16> id{{0x68,0x69,0x67,0x67,0x73,0x75,0x6e,0x74}};std::memcpy(id.data()+8,&r,8);
             wa.poke(r+8,id.data(),16);wa.poke(r+game::BtUnitResource::Original,id.data(),16);
             const uint32_t one=1,impostors=get<uint32_t>(s,source+0x28),initial=get<uint32_t>(s,source+0x2c);
             const uint8_t noDefault=0;
             wa.poke(r+0x20,&one,4);wa.poke(r+0x24,&one,4);wa.poke(r+0x28,&impostors,4);wa.poke(r+0x2c,&initial,4);
             wa.poke(r+ResourceDefault,&noDefault,1);
             wa.link(r+BodyStream,body);
             reinterpret_cast<void(*)(uint64_t,uint64_t,uint8_t)>(b+StreamRequest)(sm,r+BodyStream,8);
             return r;
         }catch(...){wa.release(r);throw;}};
     a.destroyUnit=[wa](uint64_t r){if(r)wa.release(r);};}
    // His own locator: the type factory 0x19f4830 with DSHiggsGameActorLocator (descriptor 0x4cac610, constructor
    // 0x2faaec0 in its +0x20), counted once (the mod's reference), a new id in +0x8 and +0x88, the place, the config.
    if(get<uint64_t>(s,b+0x4cac610+0x20)==b+0x2faaec0){
         auto wa=a.resources;
         a.locator=[b,wa](const Vec3& at,uint64_t config)->uint64_t{
             static uint64_t serial=0;std::array<uint8_t,16> id{{0x68,0x75,0x6d,0x61,0x6e,0x6c,0x6f,0x63}};const uint64_t n=++serial;std::memcpy(id.data()+8,&n,8);
             const uint64_t p=reinterpret_cast<uint64_t(*)(uint64_t)>(b+0x19f4830)(b+0x4cac610);if(!p)return 0;
             wa.addRef(p);wa.poke(p+8,id.data(),16);wa.poke(p+LocatorOriginal,id.data(),16);wa.poke(p+LocatorPlace,at.data(),24);
             wa.addRef(config);wa.poke(p+HiggsLocatorConfigSlot,&config,8);
             const uint32_t none=game::GameActor::NoActor;wa.poke(p+LocatorActorId,&none,4);return p;};
         a.destroyLocator=[wa](uint64_t p){wa.release(p);};}
    return a;
#endif
}

MissionApi nativeMissions(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the mission natives need the game (Windows)");
#else
    check(s,MissionCanStart,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57},"the mission start check 0x33b0bc0");
    check(s,MissionLookup,{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,0x0f,0x5e,0xc2},"the mission lookup 0x333b210");
    check(s,MissionBusy,{0x4c,0x63,0x81,0x00,0x15,0x08,0x00,0x45,0x85,0xc0,0x74,0x22,0x48,0x8b,0x81,0x08},"the running/queued check 0x33a1890");
    const uint64_t B=s.base;MissionApi a;
    auto S=[B]{return *reinterpret_cast<uint64_t*>(B+game::DSMissionSystem::Slot);};
    a.lookup=[B,S](uint32_t id){const uint64_t s_=S();return s_?reinterpret_cast<uint64_t(*)(uint64_t,uint64_t,uint8_t)>(B+MissionLookup)(s_+game::DSMissionSystem::Records,uint64_t(id),0xff):0;};
    a.canStart=[B,S](uint32_t id,bool flag){const uint64_t s_=S();return s_&&reinterpret_cast<bool(*)(uint64_t,uint64_t,bool)>(B+MissionCanStart)(s_,uint64_t(id),flag);};
    a.busy=[B,S](uint32_t id){const uint64_t s_=S();return s_&&reinterpret_cast<bool(*)(uint64_t,uint64_t)>(B+MissionBusy)(s_,uint64_t(id));};
    check(s,0x33cb020,{0x48,0x81,0xf9,0xa0,0x50,0x00,0x00},"the replay id table 0x33cb020");
    a.replayId=[B](uint32_t id){return reinterpret_cast<bool(*)(uint64_t)>(B+0x33cb020)(uint64_t(id));};
    check(s,MissionReset,{0x40,0x53,0x48,0x83,0xec,0x20,0x66,0x83,0x79,0x2c,0x40,0x48,0x8b,0xd9,0x0f,0x84},"the mission record reset 0x3348020");
    check(s,MissionStartCall,{0x40,0x53,0x56,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x48,0x45,0x0f,0xb6,0xf8,0x45},"the mission start 0x33b80a0");
    check(s,MissionFact,{0x48,0x83,0xec,0x28,0x0f,0xb6,0xc2,0xff,0xc8,0x83,0xf8,0x0c,0x0f,0x87,0xd3,0x01},"the mission fact read 0x33acd40");
    a.reset=[B](uint64_t rec){reinterpret_cast<void(*)(uint64_t)>(B+MissionReset)(rec);};
    a.start=[B,S](uint32_t id){const uint64_t s_=S();if(s_)reinterpret_cast<void(*)(uint64_t,uint64_t,uint8_t,uint8_t)>(B+MissionStartCall)(s_,uint64_t(id),0,0);};
    a.replayRuns=[B,S]{const uint64_t s_=S();return s_?(reinterpret_cast<bool(*)(uint64_t,uint8_t)>(B+MissionFact)(s_,12)?1:0):-1;};
    return a;
#endif
}
FactApi nativeFacts(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the fact natives need the game (Windows)");
#else
    check(s,FactGet,{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x59,0x18},"the fact read 0x1afcc10");
    check(s,FactSet,{0x40,0x53,0x55,0x56,0x41,0x56,0x48,0x83,0xec,0x58,0x48,0x8b,0x05,0xbf,0x3d,0x46},"the fact write 0x1afd260");
    check(s,0x1b0a700,{0x48,0x8d,0x05,0xa9,0xe0,0xd7,0x02,0xc3},"the current fact context 0x1b0a700");
    const uint64_t B=s.base;FactApi a;
    a.get=[B](uint64_t fact){const uint64_t db=*reinterpret_cast<uint64_t*>(B+game::FactDatabase::Slot);
        return db&&reinterpret_cast<bool(*)(uint64_t,uint64_t,uint64_t)>(B+FactGet)(db,B+FactContext,fact);};
    a.set=[B](uint64_t fact,bool v){const uint64_t db=*reinterpret_cast<uint64_t*>(B+game::FactDatabase::Slot);
        if(db)reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,uint8_t)>(B+FactSet)(db,B+FactContext,fact,v?1:0);};
    return a;
#endif
}
FarApi nativeFar(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the far-fight natives need the game (Windows)");
#else
    check(s,game::CatcherNative::List,{0x4c,0x8b,0xdc,0x53,0x48,0x81,0xec,0xb0,0x00,0x00,0x00,0x48,0x8b,0x05,0xce,0x43},"the catcher manager's loaded-objects handler 0x2a1cc50");
    check(s,game::CatcherNative::Unlist,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57},"the catcher manager's removed-objects handler 0x2a270c0");
    check(s,CollectionAdd,{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48,0x89,0x74,0x24,0x38,0x48},"the collection add 0x1c17b40");
    check(s,CollectionIndex,{0x40,0x55,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x70,0x48,0x8d},"the collection index 0x1907da0");
    check(s,CollectionDestroy,{0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48},"the collection destructor 0x19064f0");
    check(s,ObjectRelease,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xb8,0xff,0xff,0xff,0xff,0xf0,0x0f},"the engine release 0x19f5e50");
    // The spawn-point query the territory check and the request make (0x2e69f10 jumps to 0x2e69c10).
    check(s,0x2e69c10,{0x40,0x53,0x55,0x56,0x57,0x41,0x57,0x48,0x83,0xec,0x60,0x4c,0x89,0x44,0x24,0x30},"the spawn-point query 0x2e69c10");
    if(*reinterpret_cast<uint64_t*>(s.base+CollectionVtable)!=s.base+0x1906230)throw std::runtime_error("the object collection's vtable differs from the pinned image");
    check(s,ActorRelease,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},"the actor release 0x22fbd10");
    check(s,game::GameActorManager::ActorById,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83},"the actor lookup 0x22fa980");
    check(s,0x19be0d0,{0xb8,0x07,0x00,0x00,0x00,0xc3},"the catcher unit kind 7");
    if(get<uint64_t>(s,s.base+game::DSCatcherGameActorUnit::Vtable+0x38)!=s.base+0x19be0d0)throw std::runtime_error("catcher unit kind vtable changed");
    const uint64_t B=s.base;FarApi a;
    a.findActor=[B](uint32_t id){const uint64_t M=*reinterpret_cast<uint64_t*>(B+game::GameActorManager::Slot);return M?reinterpret_cast<uint64_t(*)(uint64_t,uint32_t)>(B+game::GameActorManager::ActorById)(M,id):0;};
    a.releaseActor=[B](uint32_t id){const uint64_t M=*reinterpret_cast<uint64_t*>(B+game::GameActorManager::Slot);return M&&reinterpret_cast<bool(*)(uint64_t,const uint32_t*)>(B+ActorRelease)(M,&id);};
    a.addRef=[](uint64_t object){__atomic_fetch_add(reinterpret_cast<uint32_t*>(object+RefCount),1u,__ATOMIC_SEQ_CST);};
    a.release=[B](uint64_t object){reinterpret_cast<void(*)(uint64_t)>(B+ObjectRelease)(object);};
    // A collection holding the territory, handed to the catcher manager's handler as its file's load (or unload) does.
    auto handle=[B](uint64_t handler,uint64_t territory){
        const uint64_t C=*reinterpret_cast<uint64_t*>(B+game::DSCatcherManager::Slot);if(!C)return;
        struct Collection{uint64_t vtable,index0,index1;int32_t count,capacity;uint64_t data;} c{B+CollectionVtable,0,0,0,0,0};
        reinterpret_cast<void(*)(Collection*,uint64_t)>(B+CollectionAdd)(&c,territory);
        reinterpret_cast<void(*)(Collection*)>(B+CollectionIndex)(&c);
        try{reinterpret_cast<void(*)(uint64_t,Collection*)>(B+handler)(C,&c);}
        catch(...){reinterpret_cast<void(*)(Collection*)>(B+CollectionDestroy)(&c);throw;}
        reinterpret_cast<void(*)(Collection*)>(B+CollectionDestroy)(&c);};
    a.list=[handle](uint64_t t){handle(game::CatcherNative::List,t);};
    a.unlist=[handle](uint64_t t){handle(game::CatcherNative::Unlist,t);};
    // One spawn-point group of one point, the manager's group array swapped for a copy with it for the call. Nothing of
    // the game's is allocated or freed here; the game reads a group's name hash, count and points, and a point's transform
    // and radius only (0x2e69c10, 0x2a01b00, 0x2a0db30).
    struct Added{uint64_t manager=0,oldArray=0;int32_t oldCount=0;std::vector<uint64_t> array;alignas(16) uint8_t group[GroupSize]{},point[PointSize]{},name[32]{};uint64_t points[1]{};};
    auto added=std::make_shared<std::optional<Added>>();
    a.addPoint=[B,added](const Vec3& at){
        const uint64_t Q=*reinterpret_cast<uint64_t*>(B+SpawnPointManagerSlot);if(!Q||*added)return;
        added->emplace();Added& x=**added;x.manager=Q;
        // The name String: text at +0x10, its hash cached 0xc before it, length 0.
        const uint32_t hash=SpawnPointKey;std::memcpy(x.name+4,&hash,4);
        const uint64_t text=uint64_t(x.name+0x10);std::memcpy(x.group+GroupName,&text,8);
        std::memcpy(x.point+PointPosition,at.data(),24);const float identity[9]={1,0,0,0,1,0,0,0,1};std::memcpy(x.point+PointRotation,identity,36);
        x.points[0]=uint64_t(x.point);const int32_t one=1;std::memcpy(x.group+GroupPoints,&one,4);std::memcpy(x.group+GroupPoints+4,&one,4);
        const uint64_t pts=uint64_t(x.points);std::memcpy(x.group+GroupPointArray,&pts,8);
        x.oldCount=*reinterpret_cast<int32_t*>(Q+GroupCount);x.oldArray=*reinterpret_cast<uint64_t*>(Q+GroupArray);
        x.array.assign(reinterpret_cast<uint64_t*>(x.oldArray),reinterpret_cast<uint64_t*>(x.oldArray)+std::max(x.oldCount,0));
        x.array.push_back(uint64_t(x.group));
        *reinterpret_cast<uint64_t*>(Q+GroupArray)=uint64_t(x.array.data());*reinterpret_cast<int32_t*>(Q+GroupCount)=int32_t(x.array.size());};
    a.removePoint=[added]{
        if(!*added)return;
        Added& x=**added;
        *reinterpret_cast<uint64_t*>(x.manager+GroupArray)=x.oldArray;*reinterpret_cast<int32_t*>(x.manager+GroupCount)=x.oldCount;
        added->reset();};
    // One stand-in scene record at a time (a far fight's territory holds it until catcherfar_drop): zeroed, the place and
    // the radius where 0x29fb820's null path would read them.
    a.standIn=[](const Vec3& at,float radius)->uint64_t{
        alignas(16) static uint8_t record[StandInSize];
        std::memset(record,0,sizeof record);std::memcpy(record+SceneRecordPosition,at.data(),24);std::memcpy(record+SceneRecordRadius,&radius,4);
        return uint64_t(record);};
    a.poke=[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);};
    // ghostkeep's copy: pages of the mod's own (zeroed), given back with VirtualFree (its bytes are not touched).
    a.allocate=[](size_t n)->uint64_t{return uint64_t(VirtualAlloc(nullptr,n,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));};
    a.freeCopy=[](uint64_t at){if(at)VirtualFree(reinterpret_cast<void*>(at),0,MEM_RELEASE);};
    return a;
#endif
}
HoldApi nativeHold(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the hold natives need the game (Windows)");
#else
    check(s,WeakLink,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09,0x48,0x85,0xc9,0x74},"the weak reference link 0x191c790");
    check(s,WeakUnlink,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09,0x48,0x85,0xc9,0x0f},"the weak reference unlink 0x191c810");
    if(get<uint64_t>(s,s.base+multiboss::MoveHelperClass)!=s.base+0x29f9960||get<uint64_t>(s,s.base+multiboss::MoveHelperClass+8)!=s.base+0x2a0e010)
        throw std::runtime_error("the titan move helper's vtable differs from the pinned image");
    // The routes: memory of the mod's own, never freed, and not the DLL's image, so it stays mapped after a lab reload
    // unloads the DLL (a helper's destructor unlinks itself from it at any time; a live titan reads it every update).
    static const uint64_t routes=uint64_t(VirtualAlloc(nullptr,HoldBlocks*HoldBlockSize,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    if(!routes)throw std::runtime_error("no memory for the hold routes");
    const uint64_t B=s.base;HoldApi a;a.blocks=routes;
    a.weakSet=[B](uint64_t ref,uint64_t target){   // as the helper's init 0x2a0e010 does it
        reinterpret_cast<void(*)(uint64_t)>(B+WeakUnlink)(ref);
        *reinterpret_cast<uint64_t*>(ref)=target;
        reinterpret_cast<void(*)(uint64_t)>(B+WeakLink)(ref);};
    a.poke=[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);};
    return a;
#endif
}
}
