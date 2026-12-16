#include "commands.h"
#include "image.h"
namespace mod::commands {
std::string line(const std::string& verbAndArgs,const std::string& stamp){
    size_t a=verbAndArgs.find_first_not_of(' '),b=verbAndArgs.find_last_not_of(' ');
    if(a==std::string::npos||stamp.empty())return {};
    std::string body=verbAndArgs.substr(a,b-a+1);
    for(unsigned char c:body)if(c<0x20||c==0x7f)return {};
    for(unsigned char c:stamp)if(c<=0x20||c==0x7f)return {};
    return body+" "+stamp+"\n";
}
std::optional<std::string> arguments(const std::string& text,const std::string& verb,const std::string& stamp){
    const char* ws=" \t\r\n";
    const size_t start=text.find_first_not_of(ws),end=text.find_last_not_of(ws);
    if(start==std::string::npos||stamp.empty())return std::nullopt;
    const size_t last=text.find_last_of(ws,end);
    if(last==std::string::npos||text.substr(last+1,end-last)!=stamp)return std::nullopt;
    const size_t after=text.find_first_of(ws,start);
    if(after==std::string::npos||after>=last||text.substr(start,after-start)!=verb)return std::nullopt;
    const size_t from=text.find_first_not_of(ws,after),to=text.find_last_not_of(ws,last);
    if(from==std::string::npos||from>to)return std::nullopt;
#ifdef MUTANT_COMMAND_ARGUMENTS_SPACES
    std::string collapsed;for(size_t i=from;i<=to;++i)if(text[i]!=' '||collapsed.empty()||collapsed.back()!=' ')collapsed+=text[i];
    return collapsed;
#else
    return text.substr(from,to-from+1);
#endif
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
    case DebugKind::Replay:case DebugKind::ReplayHere:   // the unranked code 31..42, or the packed 287..298
        if(std::floor(a.value)!=a.value)return {};
        if(a.value>=ReplayFirst+ReplayPacked&&a.value<=ReplayLast+ReplayPacked)a.value-=ReplayPacked;
        if(a.value<ReplayFirst||a.value>ReplayLast)return {};
        break;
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
    if(code_)return "refused: a replay code is waiting for the figures view";
#endif
    const bool boss=a.kind==DebugKind::Replay||a.kind==DebugKind::ReplayHere;
    if(!boss){
#ifndef MUTANT_DEBUGACTIONS_BUSY
        if(s.busy||!s.world||s.room)return "refused: game event, menu, private room or world unavailable";
#endif
        return api.apply?api.apply(a):"refused: native action unavailable";
    }
    const int packed=int(a.value)+ReplayPacked;
#ifndef MUTANT_DEBUGACTIONS_REMOTE
    if(!s.room)return a.kind==DebugKind::Replay
        ?"refused: research-only: a replay from outside the private room is not verified and no room entry is made; enter the private room, press 4 Examine Figures, then bosses.replay_here"
        :"refused: enter the private room and press 4 Examine Figures first";
#endif
#ifndef MUTANT_DEBUGACTIONS_ROOM_BUSY
    if(s.busy)return "refused: loading, pause, menu or a fight in the private room";
#endif
#ifndef MUTANT_DEBUGACTIONS_SETTLED
    if(!s.settled)return "refused: the private room is not controllable yet (its entry cutscene)";
#endif
#ifndef MUTANT_DEBUGACTIONS_FIGURES
    if(!s.figures){code_=packed;identity_=s.identity;until_=now+ArmMs;
        return "queued: replay code "+std::to_string(packed)+" waits up to "+std::to_string(ArmMs/1000)+" s for the figures view (press 4 Examine Figures)";}
#endif
    return api.replayCode&&api.replayCode(packed)?"queued: replay code "+std::to_string(packed)+" sent in the figures view; observe loading and fact 12":"refused: replay signature, porter or blackboard unavailable";
}
std::string DebugActions::poll(const DebugState& s,const DebugApi& api,uint64_t now){
    if(!code_)return {};
    std::string why=debugGate(s);
#ifndef MUTANT_DEBUGACTIONS_IDENTITY
    if(why.empty()&&s.identity!=identity_)why="porter or world changed";
#endif
#ifndef MUTANT_DEBUGACTIONS_LEFT
    if(why.empty()&&!s.room)why="left the private room";
#endif
#ifndef MUTANT_DEBUGACTIONS_TIMEOUT
    if(why.empty()&&now>=until_)why="no figures view within "+std::to_string(ArmMs/1000)+" s; press 4 Examine Figures, then bosses.replay_here";
#endif
    if(!why.empty()){code_=0;return "refused: "+why;}
    if(s.busy||!s.figures)return {};
    const int code=code_;code_=0;
    return api.replayCode&&api.replayCode(code)?"queued: figures view open; replay code "+std::to_string(code)+" sent; observe loading and fact 12":"refused: replay trigger failed in the figures view";
}
bool debugCatalogueKey(const DebugRead& read,mod::ImageBase base,uint32_t key){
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
}
