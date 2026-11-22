#include "commands.h"
namespace mod::commands {
std::string line(const std::string& verbAndArgs,const std::string& stamp){
    size_t a=verbAndArgs.find_first_not_of(' '),b=verbAndArgs.find_last_not_of(' ');
    if(a==std::string::npos||stamp.empty())return {};
    std::string body=verbAndArgs.substr(a,b-a+1);
    for(unsigned char c:body)if(c<0x20||c==0x7f)return {};
    for(unsigned char c:stamp)if(c<=0x20||c==0x7f)return {};
    return body+" "+stamp+"\n";
}
bool fileName(const std::string& f){
    if(f.size()<8||f.size()>32||f.compare(0,7,"puppet.")!=0)return false;
    for(size_t i=7;i<f.size();++i)if(f[i]<'a'||f[i]>'z')return false;
    return true;
}
bool Inbox::post(const std::string& file,const std::string& text,uint64_t now){
    if(!fileName(file)||text.empty()||text.size()>MaxLine||text.back()!='\n')return false;
    std::lock_guard<std::mutex> l(lock_);
    if(queue_.size()>=MaxQueued)return false;
    queue_.push_back({file,text,now});++posted_;return true;
}
bool Inbox::pending(const std::string& file) const {
    std::lock_guard<std::mutex> l(lock_);
    for(auto& e:queue_)if(e.file==file)return true;
    return false;
}
std::optional<std::string> Inbox::peek(const std::string& file) const {
    std::lock_guard<std::mutex> l(lock_);
    for(auto& e:queue_)if(e.file==file)return e.text;
    return std::nullopt;
}
std::optional<std::string> Inbox::take(const std::string& file){
    std::lock_guard<std::mutex> l(lock_);
    for(auto it=queue_.begin();it!=queue_.end();++it)if(it->file==file){
        auto text=std::move(it->text);
#ifndef MUTANT_COMMANDS_KEEP
        queue_.erase(it);
#endif
        ++taken_;return text;}
    return std::nullopt;
}
std::vector<Dropped> Inbox::expire(uint64_t now){
    std::lock_guard<std::mutex> l(lock_);std::vector<Dropped> out;
    for(auto it=queue_.begin();it!=queue_.end();)
        if(now>=it->at+TakeWithinMs){out.push_back({it->file,it->text});it=queue_.erase(it);}else ++it;
    return out;
}
size_t Inbox::size() const {std::lock_guard<std::mutex> l(lock_);return queue_.size();}
uint64_t Inbox::posted() const {std::lock_guard<std::mutex> l(lock_);return posted_;}
uint64_t Inbox::taken() const {std::lock_guard<std::mutex> l(lock_);return taken_;}
}

#include <cmath>
#include <sstream>
#include <limits>
namespace mod::commands {
std::optional<DebugAction> parseDebug(const std::string& text,const std::string& stamp){
    std::istringstream in(text);std::vector<std::string> w;for(std::string s;in>>s;)w.push_back(s);
#ifndef MUTANT_DEBUGACTIONS_STAMP
    if(stamp.empty()||w.empty()||w.back()!=stamp)return {};
#endif
    if(w.empty())return {};
    w.pop_back();if(w.empty())return {};
    DebugAction a;size_t count=0;
    const auto& id=w[0];
    if(id=="porter.heal")a.kind=DebugKind::Heal;
    else if(id=="porter.health"){a.kind=DebugKind::Health;count=1;}
    else if(id=="porter.stamina")a.kind=DebugKind::Stamina;
    else if(id=="porter.battery")a.kind=DebugKind::Battery;
    else if(id=="porter.material"){a.kind=DebugKind::Material;count=1;}
    else if(id=="cargo.bytype"){a.kind=DebugKind::Cargo;count=1;}
    else if(id=="vehicles.truck"){a.kind=DebugKind::Truck;count=3;}
    else if(id=="vehicles.bike"){a.kind=DebugKind::Bike;count=3;}
    else if(id=="bosses.replay"){a.kind=DebugKind::Replay;count=1;}
    else if(id=="bosses.replay_here"){a.kind=DebugKind::ReplayHere;count=1;}
    else return {};
#ifndef MUTANT_DEBUGACTIONS_ARITY
    if(w.size()!=count+1)return {};
#else
    if(w.size()<count+1)return {};
#endif
    for(size_t i=0;i<count;++i){
        const auto& t=w[i+1];double n=0;
        try{size_t used=0;
            if(a.kind==DebugKind::Cargo){if(t.empty()||t[0]=='-'||t[0]=='+')return {};n=double(std::stoull(t,&used,t.size()>2&&t[0]=='0'&&t[1]=='x'?16:10));}
            else n=std::stod(t,&used);
            if(used!=t.size()||!std::isfinite(n))return {};
        }catch(...){return {};}
        if(count==3){
#ifndef MUTANT_DEBUGACTIONS_COORDS
            if(std::fabs(n)>200000)return {};
#endif
            a.at[i]=n;}else a.value=n;
    }
#ifndef MUTANT_DEBUGACTIONS_RANGE
    switch(a.kind){
    case DebugKind::Health:if(a.value<=0||a.value>1e6)return {};break;
    case DebugKind::Material:if(a.value<0||a.value>5||std::floor(a.value)!=a.value)return {};break;
    case DebugKind::Cargo:if(a.value<1||a.value>double(UINT32_MAX))return {};break;
    case DebugKind::Replay:case DebugKind::ReplayHere:if(a.value<31||a.value>35||std::floor(a.value)!=a.value)return {};break;
    default:break;
    }
#endif
    return a;
}
namespace {
std::string debugGate(const DebugState& s){
#ifndef MUTANT_DEBUGACTIONS_GATE
    if(!s.enabled)return "debug_menu and test mode are off";
#endif
#ifndef MUTANT_DEBUGACTIONS_THREAD
    if(!s.thread)return "not on the game thread";
#endif
#ifndef MUTANT_DEBUGACTIONS_HEALTHY
    if(!s.healthy||!s.identity)return "porter absent, unknown, dead or caught";
#endif
    return {};
}
}
std::string DebugActions::run(const DebugAction& a,const DebugState& s,const DebugApi& api,uint64_t now){
    if(auto why=debugGate(s);!why.empty())return "refused: "+why;
#ifndef MUTANT_DEBUGACTIONS_PENDING
    if(code_)return "refused: a room entry is pending";
#endif
    const bool boss=a.kind==DebugKind::Replay||a.kind==DebugKind::ReplayHere;
#ifndef MUTANT_DEBUGACTIONS_BUSY
    if(s.busy||(!s.world&&!(boss&&s.room&&s.controllable)))return "refused: game event, menu or world unavailable";
#endif
    if(boss){
#ifndef MUTANT_DEBUGACTIONS_RIDING
        if(s.riding)return "refused: dismount before starting a replay";
#endif
        if(s.room){
#ifndef MUTANT_DEBUGACTIONS_ROOM
            if(!s.controllable)return "refused: private room is not controllable";
#endif
            return api.replayCode&&api.replayCode(int(a.value)+256)?"queued: replay code+256 sent; observe loading/fact 12":"refused: replay signature, porter or blackboard unavailable";
        }
        if(a.kind==DebugKind::ReplayHere)return "refused: enter a private room and Examine Figures first";
        if(!api.enterRoom||!api.enterRoom())return "refused: UNVERIFIED room entry; facility, map, flow or signature unavailable";
        code_=int(a.value)+256;identity_=s.identity;until_=now+90000;
        return "queued: UNVERIFIED facility room entry; waiting up to 90 s for PrivateRoom+StayPrivateRoom";
    }
    return api.apply?api.apply(a):"refused: native action unavailable";
}
std::string DebugActions::poll(const DebugState& s,const DebugApi& api,uint64_t now){
    if(!code_)return {};
    std::string why=debugGate(s);
#ifndef MUTANT_DEBUGACTIONS_IDENTITY
    if(s.identity!=identity_)why="porter/world identity changed";
#endif
#ifndef MUTANT_DEBUGACTIONS_TIMEOUT
    if(now>=until_)why="room entry timed out; enter a room, Examine Figures, use bosses.replay_here";
#endif
    if(!why.empty()){code_=0;return "refused: "+why;}
    if(!s.room||!s.controllable||s.busy)return {};
    const int code=code_;code_=0;
    return api.replayCode&&api.replayCode(code)?"queued: room controllable; replay code+256 sent; observe loading/fact 12":"refused: replay trigger failed after room entry";
}
bool debugCatalogueKey(const DebugRead& read,uint64_t base,uint32_t key){
    using namespace debugoffsets;uint64_t manager=0,entries=0;uint32_t cap=0;
    if(!key||!read(base+Definitions,&manager,8)||!manager||!read(manager+Entries,&entries,8)||!entries||!read(manager+Capacity,&cap,4))return false;
#ifndef MUTANT_DEBUGACTIONS_CATALOGUE
    if(!cap||cap>(1u<<20))return false;
#endif
    for(uint32_t i=0;i<cap;++i){uint32_t k=0;uint64_t def=0;const auto e=entries+uint64_t(i)*EntryStride;
        if(!read(e+EntryKey,&k,4)||!read(e+EntryDefinition,&def,8))return false;
        if(k==key&&def){uint32_t name=0;
#ifndef MUTANT_DEBUGACTIONS_CATALOGUE_KEY
            return read(def+DefinitionName,&name,4)&&name==key;
#else
            (void)name;return true;
#endif
        }}
    return false;
}
bool debugVehicleRoom(size_t requests){
#ifndef MUTANT_DEBUGACTIONS_VEHICLE_CAP
    return requests<4;
#else
    (void)requests;return true;
#endif
}
uint64_t debugFacility(const DebugRead& read,uint64_t base,int32_t map,const std::array<double,3>& here){
    using namespace debugoffsets;uint64_t manager=0,table=0,best=0;uint32_t count=0;double distance=std::numeric_limits<double>::max();
    if(map<0||!read(base+Construction,&manager,8)||!manager||!read(manager+FacilityCount,&count,4))return 0;
#ifndef MUTANT_DEBUGACTIONS_FACILITY_LIMIT
    if(!count||count>4096)return 0;
#endif
    if(!read(manager+Facilities,&table,8)||!table)return 0;
    for(uint32_t i=0;i<count;++i){uint64_t obj=0,vt=0;int32_t area=-1;uint8_t type=255,owner=255;std::array<double,3> at{};uint32_t id=0;
        if(!read(table+uint64_t(i)*8,&obj,8)||!obj||!read(obj,&vt,8)
#ifndef MUTANT_DEBUGACTIONS_FACILITY_CLASS
            ||vt<base||vt>=base+0x8000000
#endif
            ||!read(obj+FacilityId,&id,4)||!id||!read(obj+FacilityType,&type,1)||!read(obj+FacilityOwner,&owner,1)||!read(obj+FacilityMap,&area,4)||!read(obj+FacilityPosition,at.data(),24))continue;
#ifndef MUTANT_DEBUGACTIONS_FACILITY
        if(type!=0||owner!=0||area!=map)continue; // conservative: delivery bases only
#endif
        double d=0;for(size_t k=0;k<3;++k)d+=(at[k]-here[k])*(at[k]-here[k]);
        if(std::isfinite(d)&&d<distance){distance=d;best=obj;}}
    return best;
}
}
