#include "multiboss.h"
#include <algorithm>
#include <cmath>
#include <sstream>
namespace mod::multiboss {
namespace {
template<class T> std::optional<T> value(const discovery::Sampler& s,uint64_t at){T v{};if(!at||!s.read(at,&v,sizeof v))return std::nullopt;return v;}
uint64_t pointer(const discovery::Sampler& s,uint64_t at){return value<uint64_t>(s,at).value_or(0);}
std::string hex(uint64_t v){std::ostringstream o;o<<"0x"<<std::hex<<v;return o.str();}
}
// P(T): the territory's override parameter, else its unit resource's (the request's rule, 0x2a01d4e).
uint64_t parameterOf(const discovery::Sampler& s,uint64_t territory){
    if(!territory)return 0;
#ifdef MUTANT_MULTIBOSS_PARAMETER
    return pointer(s,territory+game::DSCatcherTerritoryLocator::Param);
#else
    if(uint64_t p=pointer(s,territory+game::DSCatcherTerritoryLocator::Param))return p;
    const uint64_t r=pointer(s,territory+game::DSCatcherTerritoryLocator::Resource);return r?pointer(s,r+game::BtUnitResource::Param):0;
#endif
}
const char* typeName(unsigned t){static const char* n[]={"octopus","quad","whale","titan","ghost"};return t<5?n[t]:t==AnyType?"any":"unknown";}
size_t Census::active() const {return size_t(std::count_if(fights.begin(),fights.end(),[](const Fight& f){return f.active;}));}
Census read(const discovery::Sampler& s){
    Census c;c.manager=pointer(s,s.base+game::DSCatcherManager::Slot);if(!c.manager)return c;
    const auto n=value<int32_t>(s,c.manager+game::DSCatcherManager::RecordCount);const uint64_t array=pointer(s,c.manager+game::DSCatcherManager::Records);
    const auto started=value<uint32_t>(s,c.manager+Started),newest=value<uint32_t>(s,c.manager+Newest),running=value<uint32_t>(s,c.manager+game::DSCatcherManager::Running);
    const auto first=value<uint64_t>(s,c.manager+game::DSCatcherManager::FirstParam);const auto free=value<int32_t>(s,c.manager+FreeSlots),listed=value<int32_t>(s,c.manager+game::DSCatcherManager::TerritoryCount);
    if(!n||*n<0||uint32_t(*n)>MaxRecords||(*n&&!array)||!started||!newest||!running||!first||!free||!listed)return c;
    c.started=*started;c.newest=*newest&game::GameActor::NoActor;c.running=*running;c.firstParameter=*first;c.freeSlots=uint32_t(std::max(0,*free));
    c.territories=uint32_t(std::max(0,*listed));
    for(int32_t i=0;i<*n;++i){
        const uint64_t at=array+game::CatcherRecord::Stride*uint64_t(i);Fight f;f.record=at;
        const auto weak=value<uint64_t>(s,at+game::CatcherRecord::Entity);const auto id=value<uint32_t>(s,at+game::CatcherRecord::Id);const auto type=value<uint8_t>(s,at+game::CatcherRecord::Type);
        const auto ended=value<uint8_t>(s,at+game::CatcherRecord::Ended);const auto territory=value<uint64_t>(s,at+game::CatcherRecord::Territory);const auto slot=value<int32_t>(s,at+game::CatcherRecord::Slot);
        if(!weak||!id||!type||!ended||!territory||!slot)return c;
        f.entity=*weak>=game::WeakPtrRTTITarget::Bias?*weak-game::WeakPtrRTTITarget::Bias:0;f.id=*id&game::GameActor::NoActor;f.type=*type;f.territory=*territory;f.slot=*slot;f.percent=value<float>(s,at+game::CatcherRecord::Percent);
        f.active=*ended==0;f.parameter=parameterOf(s,f.territory);c.fights.push_back(f);
    }
    for(size_t i=0;i<c.fights.size();++i)if(c.fights[i].active&&c.firstParameter&&c.fights[i].parameter==c.firstParameter){c.firstOwner=int32_t(i);break;}
    const uint64_t M=pointer(s,s.base+game::GameActorManager::Slot);const auto units=M?value<int32_t>(s,M+game::GameActorManager::UnitCount):std::nullopt;const uint64_t ua=M?pointer(s,M+game::GameActorManager::Units):0;
    if(!units||*units<0||uint32_t(*units)>MaxUnits||(*units&&!ua))return c;
    for(int32_t i=0;i<*units;++i){
        const uint64_t u=pointer(s,ua+8*uint64_t(i));if(!u||pointer(s,u)!=s.base+game::DSCatcherGameActorUnit::Vtable)continue;
        Unit x;x.unit=u;x.resource=pointer(s,u+game::GameActorUnit::Resource);const auto pool=value<uint32_t>(s,u+game::GameActorUnit::ActorCount);const uint64_t actors=pointer(s,u+game::GameActorUnit::Actors);
#ifndef MUTANT_MULTIBOSS_ODD_UNIT
        if(!x.resource||!pool||*pool>MaxPool||(*pool&&!actors)){++c.oddUnits;continue;}   // one odd unit: left out, the rest stands
#else
        if(!x.resource||!pool||*pool>MaxPool||(*pool&&!actors))return c;
#endif
        x.pool=*pool;x.type=value<uint8_t>(s,x.resource+game::BtUnitResource::CatcherType).value_or(255);x.resourcePool=value<uint32_t>(s,x.resource+game::BtUnitResource::Pool).value_or(0);
        for(uint32_t k=0;k<x.pool;++k){const uint64_t a=pointer(s,actors+8*uint64_t(k));if(a&&value<uint8_t>(s,a+game::GameActor::Live).value_or(0))++x.live;}
        x.resourceEntities=value<uint32_t>(s,x.resource+game::BtUnitResource::Entities).value_or(0);
        const auto slots=value<int32_t>(s,u+UnitSlots);const uint64_t sa=pointer(s,u+UnitSlotArray);
        if(slots&&*slots>=0&&uint32_t(*slots)<=MaxPool&&(!*slots||sa)){bool all=true;uint32_t used=0;
            for(int32_t k=0;k<*slots&&all;++k){const auto st=value<uint8_t>(s,sa+SlotSize*uint64_t(k)+SlotState);if(!st)all=false;else if(*st)++used;}
            if(all){x.slots=*slots;x.slotsUsed=used;}}
        c.units.push_back(x);
    }
    if(const uint64_t weak=pointer(s,s.base+game::DSCatcherTitanPath::Slot);weak>TitanPathWeak){
        TitanPath& p=c.titanPath;p.path=weak-TitanPathWeak;
        const auto n=value<int32_t>(s,p.path+TitanPathNodes);const uint64_t na=pointer(s,p.path+TitanPathNodeArray);
        if(pointer(s,p.path)==s.base+game::DSCatcherTitanPath::Vtable&&n&&*n>0&&uint32_t(*n)<=MaxPathNodes&&na){
            const uint64_t a=pointer(s,na),b=pointer(s,na+8*uint64_t(*n-1));
            p.known=a&&b&&s.read(a+NodePlace,p.first.data(),24)&&s.read(b+NodePlace,p.last.data(),24);p.nodes=uint32_t(*n);
            for(int32_t i=0;p.known&&i<*n;++i){Place at{};const uint64_t node=pointer(s,na+8*uint64_t(i));
                if(!node||!s.read(node+NodePlace,at.data(),24)){p.places.clear();break;}p.places.push_back(at);}}}
    for(auto& f:c.fights)if(f.active&&f.type==Titan&&f.entity)c.titans.push_back(titanMind(s,f.entity));
    c.known=true;return c;
}
TitanMind titanMind(const discovery::Sampler& s,uint64_t entity){
    TitanMind m;m.entity=entity;
    const auto n=value<int32_t>(s,entity+game::Entity::ComponentCount);const uint64_t list=pointer(s,entity+game::Entity::Components);
    if(!n||*n<0||uint32_t(*n)>MaxComponents||(*n&&!list))return m;
    for(int32_t i=0;i<*n;++i){const uint64_t c=pointer(s,list+8*uint64_t(i));
        if(!c||pointer(s,c)!=s.base+game::DSCatcherTitanComponent::Vtable)continue;
#ifndef MUTANT_MULTIBOSS_MIND_OWNER
        if(pointer(s,c+game::EntityComponent::Owner)!=entity)continue;
#endif
        if(m.component){m.component=0;return m;}   // two: not this one's to name
        m.component=c;}
    if(!m.component)return m;
    const auto d=value<float>(s,m.component+TitanTargetDistance);const auto f=value<uint32_t>(s,m.component+TitanFlags);
    if(!s.read(entity+game::Entity::Position,m.place.data(),24)||!s.read(m.component+TitanTarget,m.target.data(),24)||!d||!f)return m;
    m.distance=*d;m.flags=*f;m.known=true;
    if((m.parameter=pointer(s,m.component+TitanParameterSlot))){m.startMove=value<float>(s,m.parameter+StartMoveDistance);m.endMove=value<float>(s,m.parameter+EndMoveDistance);}
    const uint64_t v=m.component+TitanVariables,indices=pointer(s,v+VariableIndices),graph=pointer(s,v+VariableGraph),values=graph?pointer(s,graph+GraphValues):0;
    if(indices&&values)if(const auto k=value<int32_t>(s,indices);k&&*k>=0&&uint32_t(*k)<MaxVariable)
        if(const auto b=value<uint8_t>(s,values+ValueSize*uint64_t(*k)+ValueAt))m.moving=*b!=0;
    const auto h=moveHelper(s,entity);m.helper=h.helper;m.helperPath=h.path;m.helperWhy=h.why;
    if(m.helper&&m.helperPath){
        const uint64_t weak=pointer(s,s.base+game::DSCatcherTitanPath::Slot);m.own=m.helperPath!=(weak>TitanPathWeak?weak-TitanPathWeak:0);
        m.helperPlaces=routePlaces(s,m.helperPath);}
    return m;
}
std::vector<Place> routePlaces(const discovery::Sampler& s,uint64_t path){
    std::vector<Place> out;if(!path)return out;
    const auto n=value<int32_t>(s,path+TitanPathNodes);const uint64_t na=pointer(s,path+TitanPathNodeArray);
    if(!n||*n<1||uint32_t(*n)>MaxPathNodes||!na)return out;
    for(int32_t i=0;i<*n;++i){Place at{};const uint64_t node=pointer(s,na+8*uint64_t(i));
        if(!node||!s.read(node+NodePlace,at.data(),24)||!std::isfinite(at[0])||!std::isfinite(at[1])||!std::isfinite(at[2]))return {};
        out.push_back(at);}
    return out;
}
// The entity's component of the type, or of a type derived from it, as 0x22b2a60 finds it (0 none; why says why).
uint64_t componentOfType(const discovery::Sampler& s,uint64_t entity,uint64_t type,std::string& why){
    const auto id=value<uint16_t>(s,s.base+type+game::RTTI::TypeId);const auto range=value<uint16_t>(s,s.base+type+game::RTTI::TypeRange);
    if(!id||!range||*id==0xffff){why="the type's id at image+"+hex(type)+" is not given yet";return 0;}
    const auto n=value<int32_t>(s,entity+EntityComponentIdCount);const uint64_t ids=pointer(s,entity+EntityComponentIds),list=pointer(s,entity+game::Entity::Components);
    const auto listed=value<int32_t>(s,entity+game::Entity::ComponentCount);
    if(!n||*n<0||uint32_t(*n)>MaxComponents||(*n&&(!ids||!list))||!listed||*listed<*n){why="the entity's component ids are not readable";return 0;}
    for(int32_t i=0;i<*n;++i){const auto at=value<uint16_t>(s,ids+2*uint64_t(i));if(!at){why="the entity's component ids are not readable";return 0;}
#ifndef MUTANT_MULTIBOSS_HELPER_TYPE
        if(uint16_t(*at-*id)>*range)continue;   // the game's test: a derived type's id lies in the base's range
#else
        if(*at!=*id)continue;
#endif
        const uint64_t c=pointer(s,list+8*uint64_t(i));
        if(!c||pointer(s,c+game::EntityComponent::Owner)!=entity){why="the matching component does not name the entity";return 0;}
        return c;}
    why="no component of type id "+std::to_string(*id)+" (+"+std::to_string(*range)+")";return 0;
}
std::string componentVtables(const discovery::Sampler& s,uint64_t entity){
    const auto n=value<int32_t>(s,entity+game::Entity::ComponentCount);const uint64_t list=pointer(s,entity+game::Entity::Components);
    if(!n||*n<0||uint32_t(*n)>MaxComponents||(*n&&!list))return "unreadable";
    std::ostringstream o;
    for(int32_t i=0;i<*n;++i){const uint64_t c=pointer(s,list+8*uint64_t(i)),v=c?pointer(s,c):0;
        const uint64_t ids=pointer(s,entity+EntityComponentIds);const auto tid=ids?value<uint16_t>(s,ids+2*uint64_t(i)):std::nullopt;
        o<<(i?" ":"")<<(v>s.base?"image+"+hex(v-s.base):hex(v));if(tid)o<<"#"<<*tid;}
    return o.str();
}
MoveHelper moveHelper(const discovery::Sampler& s,uint64_t entity){
    MoveHelper h;std::string why;
    const uint64_t c=componentOfType(s,entity,AIIndividualType,why);
    if(!c){h.why="no AIIndividualComponent (type 0x4e096b0 or derived): "+why+"; components "+componentVtables(s,entity);return h;}
    uint64_t found=0;
    const uint64_t host=pointer(s,c+game::AIIndividualComponent::Ai),agent=host?pointer(s,host+HostAgent):0;
    if(!agent||pointer(s,agent)!=s.base+AgentClass){h.why="the AI component "+hex(c)+" has no agent (vtable 0x3dc37f8) at +0x50 -> +0x3c50";return h;}
    const auto count=value<int32_t>(s,agent+AgentHelpers);const uint64_t array=pointer(s,agent+AgentHelperArray);
    if(!count||*count<0||uint32_t(*count)>MaxHelpers||(*count&&!array)){h.why="the agent "+hex(agent)+"'s helpers are not readable";return h;}
    for(int32_t k=0;k<*count;++k){
        const uint64_t x=pointer(s,array+8*uint64_t(k));
        if(!x||pointer(s,x)!=s.base+MoveHelperClass)continue;
#ifndef MUTANT_MULTIBOSS_HELPER_ENTITY
        if(pointer(s,x+HelperEntity)!=entity)continue;   // another entity's helper is not this titan's to name
#endif
        if(found&&found!=x){h.why="two titan move helpers on the entity's AI agent";return h;}
        found=x;}
    if(!found){h.why="no titan move helper (vtable 0x3db1c50) on the agent "+hex(agent)+" yet ("+std::to_string(*count)+" helper(s))";return h;}
    const auto weak=value<uint64_t>(s,found+HelperPath);
    if(!weak){h.why="the move helper's path reference is not readable";return h;}
    if(*weak&&*weak<=TitanPathWeak){h.why="the move helper's path reference reads "+hex(*weak);return h;}
    h.helper=found;h.path=*weak?*weak-TitanPathWeak:0;return h;
}
namespace {
double gap(const Place& a,const Place& b){double d=0;for(size_t i=0;i<3;++i)d+=(a[i]-b[i])*(a[i]-b[i]);return std::sqrt(d);}
Place at(const std::vector<Place>& path,double t){
    if(path.empty())return {};
    if(t<=0)return path.front();
    const size_t i=size_t(t);if(i+1>=path.size())return path.back();
    const double f=t-double(i);Place p{};for(size_t k=0;k<3;++k)p[k]=path[i][k]+(path[i+1][k]-path[i][k])*f;return p;
}
std::string place(const Place& p){std::ostringstream q;q.setf(std::ios::fixed);q.precision(1);q<<p[0]<<","<<p[1]<<","<<p[2];return q.str();}
}
OnPath nearest(const std::vector<Place>& path,const Place& p){
    OnPath best;if(path.empty())return best;best.at=path.front();double bd=gap(p,path.front());
    for(size_t i=0;i+1<path.size();++i){
        Place d{};double dd=0,dot=0;for(size_t k=0;k<3;++k){d[k]=path[i+1][k]-path[i][k];dd+=d[k]*d[k];dot+=(p[k]-path[i][k])*d[k];}
        const double f=dd>0?std::clamp(dot/dd,0.0,1.0):0;const Place q=at(path,double(i)+f);const double g=gap(p,q);
        if(g<bd){bd=g;best.t=double(i)+f;best.at=q;}}
    return best;
}
Place along(const std::vector<Place>& path,double from,double to,double metres){
    if(path.empty())return {};
    double t=from,left=metres;const bool up=to>=from;
    while(t!=to){
        const double next=up?std::min(to,std::floor(t)+1):std::max(to,std::ceil(t)-1);
        const double step=gap(at(path,t),at(path,next));
        if(step>=left&&step>0)return at(path,t+(next-t)*left/step);
        left-=step;t=next;}
    return at(path,to);
}
std::string titanVerdict(const TitanMind& m,const TitanPath& global){
    if(!m.component)return "no DSCatcherTitanComponent on its entity";
    if(!m.known)return "its controller is not readable";
    TitanPath mine;const TitanPath* use=&global;
    if(m.helper){mine.path=m.helperPath;mine.places=m.helperPlaces;mine.known=!mine.places.empty();use=&mine;}
    const TitanPath& p=*use;
    if(!p.path)return std::string(m.helper?"its move helper names no path":"no titan path")+": the move action ends as it starts (0x2a47850), the titan does not walk";
    if(p.places.empty())return std::string(m.helper&&m.own?"its own path":"the titan path")+"'s nodes are not readable";
    const OnPath me=nearest(p.places,m.place),him=nearest(p.places,m.target);const Place steer=along(p.places,me.t,him.t,TitanSteerAhead);
    const double toHim=gap(m.place,m.target),toPoint=gap(m.place,him.at);
    std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
    o<<"porter "<<toHim<<" m away, his nearest path point "<<place(him.at)<<" "<<toPoint<<" m from the titan, steer point "<<place(steer)<<": ";
    if(m.flags&TitanNoMove)o<<"held (C+0x214 bit 3: tar level or an animation)";
    else if(toPoint<=TitanNearPath)o<<"stays (that point is within "<<TitanNearPath<<" m)";
    else if(m.startMove&&toHim<=*m.startMove)o<<"stays (porter within the start distance)";
    else if(!m.startMove)o<<"walks to the steer point when its AI moves (start distance unreadable)";
    else o<<"walks to the steer point when its AI moves";
    return o.str();
}
std::string refusal(const Census& c,const Ask& ask,const std::vector<uint64_t>& held,size_t limit){
    if(!c.known)return "the catcher manager or its records are not readable";
    const size_t active=c.active();
#ifndef MUTANT_MULTIBOSS_LIMIT
#ifndef MUTANT_MULTIBOSS_CAP_MAX
    limit=std::min<size_t>(limit,MaxFights);
#endif
    if(active>=limit)return std::to_string(active)+" fights active: the limit is "+std::to_string(limit);
#endif
#ifndef MUTANT_MULTIBOSS_ENDED
    // An ended record is removed by the manager's next update (it releases the actor first): wait for it, so ids and
    // the effect slot are the game's again before the next request.
    for(auto& f:c.fights)if(!f.active)return "fight "+hex(f.id)+" has ended and is not removed yet";
#endif
#ifndef MUTANT_MULTIBOSS_FIRST
    // C+0xc0 stays the first fight's parameter until every fight is gone; the rubble update reads it (0x2ac8439).
    if(active&&c.firstParameter){
        if(c.firstOwner<0)return "C+0xc0 names no active fight's parameter (its fight ended, the parameter may be gone)";
        const uint64_t t=c.fights[size_t(c.firstOwner)].territory;
        if(std::find(held.begin(),held.end(),t)==held.end())return "the first fight's territory "+hex(t)+" is not held by the mod";
    }
#endif
#ifndef MUTANT_MULTIBOSS_WHALE
    // 0x2a07b10 gives a new whale the parameter of the LAST active record: a whale may only be the newest fight.
    for(auto& f:c.fights)if(f.active&&f.type==Whale&&!f.entity)return "whale fight "+hex(f.id)+" has no entity yet: its controller has not taken its parameter";
#endif
    if(ask.type!=AnyType){
        const Unit* u=nullptr;
        for(auto& x:c.units)if(x.type==ask.type){u=&x;break;}
#ifndef MUTANT_MULTIBOSS_POOL
        if(!u)return std::string("no catcher unit of type ")+typeName(ask.type)+" is loaded";
        if(u->live>=u->pool)return std::string("the ")+typeName(ask.type)+" unit has no free actor (pool "+std::to_string(u->pool)+")";
#endif
#ifndef MUTANT_MULTIBOSS_ENTITIES
        // Each live actor holds an entity slot or has no entity (0x2a85f30): one more would stay a bodiless actor.
        if(u->slots<0)return std::string("the ")+typeName(ask.type)+" unit's entity slots (unit+0x250) are not readable";
        if(u->live>=uint32_t(u->slots))return std::string("the ")+typeName(ask.type)+" unit has "+std::to_string(u->slots)+" entity slot(s) (R+0x24 MaxEntityCount when it was made) for "
            +std::to_string(u->live)+" live actor(s): one more would never get an entity (arenaload ... pool N raises both before the listing)";
#endif
    }
    return {};
}
std::string text(const Census& c){
    std::ostringstream o;
    if(!c.manager)return "MULTIBOSS no catcher manager\n";
    o<<"MULTIBOSS manager "<<hex(c.manager)<<(c.known?"":" (incomplete read)")<<" records "<<c.fights.size()<<" active "<<c.active()
     <<" running "<<c.running<<" started "<<c.started<<" newest "<<hex(c.newest)<<" C+0xc0 "<<hex(c.firstParameter)
     <<" owner "<<(c.firstOwner<0?std::string("none"):"#"+std::to_string(c.firstOwner))<<" free effect slots "<<c.freeSlots
     <<" territories "<<c.territories<<(c.oddUnits?" catcher units not readable "+std::to_string(c.oddUnits):std::string())<<"\n";
    for(size_t i=0;i<c.fights.size();++i){auto& f=c.fights[i];
        o<<"MULTIBOSS fight #"<<i<<" id "<<hex(f.id)<<" "<<typeName(f.type)<<(f.active?" active":" ended")<<" entity "<<hex(f.entity)
         <<" territory "<<hex(f.territory)<<" parameter "<<hex(f.parameter)<<" slot "<<f.slot;
        if(f.percent)o<<" life "<<*f.percent;
        o<<"\n";}
    for(auto& u:c.units)o<<"MULTIBOSS unit "<<hex(u.unit)<<" "<<typeName(u.type)<<" resource "<<hex(u.resource)<<" pool "<<u.pool
        <<" (R+0x20 "<<u.resourcePool<<") live "<<u.live<<" entity slots "<<(u.slots<0?std::string("unreadable"):std::to_string(u.slots)+" used "+std::to_string(u.slotsUsed))
        <<" (R+0x24 "<<u.resourceEntities<<")\n";
    auto place=[](const std::array<double,3>& p){std::ostringstream q;q.setf(std::ios::fixed);q.precision(1);q<<p[0]<<","<<p[1]<<","<<p[2];return q.str();};
    if(!c.titanPath.path)o<<"MULTIBOSS titan path none\n";
    else if(!c.titanPath.known)o<<"MULTIBOSS titan path "<<hex(c.titanPath.path)<<" unreadable\n";
    else o<<"MULTIBOSS titan path "<<hex(c.titanPath.path)<<" nodes "<<c.titanPath.nodes<<" from "<<place(c.titanPath.first)<<" to "<<place(c.titanPath.last)<<"\n";
    for(auto& m:c.titans){
        o<<"MULTIBOSS titan controller entity "<<hex(m.entity)<<" component "<<hex(m.component);
        if(m.known){std::ostringstream q;q.setf(std::ios::fixed);q.precision(1);
            q<<" at "<<place(m.place)<<" follows "<<place(m.target)<<" (C+0xe0) "<<m.distance<<" m (C+0x22c) flags "<<hex(m.flags)<<(m.flags&TitanNoMove?" no-move":"")
             <<" move flag "<<(m.moving?(*m.moving?"on":"off"):"unreadable")<<" start/end move ";
            if(m.startMove)q<<*m.startMove;else q<<"?";q<<"/";if(m.endMove)q<<*m.endMove;else q<<"?";q<<" m";o<<q.str();}
        if(m.helper)o<<" move helper "<<hex(m.helper)<<" path "<<hex(m.helperPath)<<(!m.helperPath?" (none)":m.own?" (its own, "+std::to_string(m.helperPlaces.size())+" nodes)":" (the titan path)");
        else if(m.component)o<<" move helper not found ("<<m.helperWhy<<")";
        o<<": "<<titanVerdict(m,c.titanPath)<<"\n";}
    return o.str();
}
std::optional<Request> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);
    if(stamp.empty()||w.size()<2||w.size()>4||w[0]!="multiboss"||w.back()!=stamp)return std::nullopt;
    if(w.size()==2)return Request{};
    if(w[1]!="cap")return std::nullopt;
    Request r;r.cap=true;
    if(w.size()==4){if(w[2].empty()||w[2].size()>3||w[2].find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;r.value=uint32_t(std::stoul(w[2]));}
    return r;
}
bool Cap::world(uint64_t p){
    if(p==porter)return false;
    const bool had=porter!=0;porter=p;
#ifndef MUTANT_MULTIBOSS_CAP_WORLD
    if(had&&value!=EffectSlots){value=EffectSlots;return true;}
#else
    (void)had;
#endif
    return false;
}
std::string Cap::ask(const Request& r,bool lab){
    const std::string why=" (lab spawner lines; the job runner keeps its own)";
    if(!r.cap)return "MULTIBOSS keyed-fight limit "+std::to_string(value)+why+"\n";
#ifndef MUTANT_MULTIBOSS_CAP_LAB
    if(!lab)return "MULTIBOSS cap refused: needs puppet_probe and the game thread; the limit stays "+std::to_string(value)+"\n";
#else
    (void)lab;
#endif
    if(!r.value){value=EffectSlots;return "MULTIBOSS cap back to "+std::to_string(value)+why+"\n";}
#ifndef MUTANT_MULTIBOSS_CAP_RANGE
    if(*r.value<1||*r.value>MaxFights)
        return "MULTIBOSS cap "+std::to_string(*r.value)+" refused: 1.."+std::to_string(MaxFights)+"; the limit stays "+std::to_string(value)+"\n";
#endif
    value=*r.value;
    return "MULTIBOSS cap "+std::to_string(value)+why+(value>EffectSlots?"; fights beyond "+std::to_string(EffectSlots)+" get no effect slot (record+0x104 -1)":"")+"\n";
}
std::string firstData(const Census& c,uint64_t parameter){
    if(!c.manager)return {};   // no catcher manager: no fight can read it
    if(!c.known)return "the catcher manager or its records are not readable";
#ifndef MUTANT_MULTIBOSS_FIRST_DATA
    if(parameter&&c.firstParameter==parameter)
        return "C+0xc0 names its parameter "+hex(parameter)+" (the first fight of the run; "+std::to_string(c.fights.size())+" record(s), "+std::to_string(c.active())
              +" active): its data stays until the catcher manager has removed every record";
#else
    (void)parameter;
#endif
    return {};
}
std::string territoryBusy(const Census& c,uint64_t territory){
    if(!c.manager)return {};
    if(!c.known)return "the catcher manager or its records are not readable";
#ifndef MUTANT_MULTIBOSS_BUSY
    for(auto& f:c.fights)if(f.active&&f.territory==territory)return "fight "+hex(f.id)+" ("+typeName(f.type)+") still runs on territory "+hex(territory);
#else
    (void)territory;
#endif
    return {};
}
}
