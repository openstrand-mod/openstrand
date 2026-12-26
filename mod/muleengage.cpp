#include "muleengage.h"
#include "image.h"
#include "buildsel.h"
#include "codepins.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>
#include <vector>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::muleengage {
namespace {
constexpr double Pi=3.14159265358979323846;
bool pointerLike(uint64_t p){return p>=0x10000&&p<0x0000800000000000ULL&&!(p&7);}
double planar(const Vec3& a,const Vec3& b){return std::hypot(a[0]-b[0],a[1]-b[1]);}
double distance(const Vec3& a,const Vec3& b){return std::sqrt((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]));}
bool finite(const Vec3& v){return std::isfinite(v[0])&&std::isfinite(v[1])&&std::isfinite(v[2]);}
template<class T> void put(Notice& n,size_t at,T v){std::memcpy(n.data()+at,&v,sizeof v);}
}
const char* name(State s){return s==State::Fighting?"fighting":s==State::Suspicious?"suspicious":"calm";}
std::optional<State> fromByte(uint8_t b){
#ifndef MUTANT_MULEENGAGE_BYTE
    if(b>2)return std::nullopt;
#endif
    return State(b>2?2:b);}
State stateOf(const Fields& f){
#ifndef MUTANT_MULEENGAGE_DOWN
    if(f.life&&*f.life>=3&&*f.life<=5)return State::Calm;   // dead, down, removed: not engaged
#endif
    auto on=[](const std::optional<float>& v){return v&&std::isfinite(*v)&&std::fabs(*v)>0.5f;};
#ifndef MUTANT_MULEENGAGE_PHASE
    if(f.phase&&*f.phase==PhaseAlert)return State::Fighting;
#endif
#ifndef MUTANT_MULEENGAGE_COMBAT
    if(on(f.combat)||on(f.combatId))return State::Fighting;
#else
    if(on(f.combat))return State::Fighting;
#endif
    if(f.phase&&*f.phase>=PhasePreCaution&&*f.phase<=PhaseEvasion)return State::Suspicious;
    if(on(f.postureAlert))return State::Suspicious;
    return State::Calm;}
Notice buildNotice(Kind kind,const Vec3& place,mod::ImageBase base){
    Notice n{};
    put<uint64_t>(n,0x00,base+NoticeVtable);
    put<uint64_t>(n,0x10,~uint64_t(0));
    put<uint32_t>(n,0x18,uint32_t(kind));
    put<uint32_t>(n,0x1c,0xffffffffu);
    for(size_t i=0;i<3;++i)put<double>(n,0x20+8*i,place[i]);
    put<float>(n,0x44,kind==PlayerVisual?-1.0f:0.0f);
    put<float>(n,0x64,1.0f);
    put<uint32_t>(n,0x68,kind==PlayerVisual?0u:NoActor);
#ifndef MUTANT_MULEENGAGE_FLAGS
    n[0x78]=1;
#endif
    return n;}
Stimulus stimulus(const Input& in){
    Stimulus s;
    const auto& ps=in.porterState;
#ifndef MUTANT_MULEENGAGE_PORTER_DOWN
    if(ps.down)return s;
#endif
    if(!finite(in.member)||!finite(in.porter))return s;
    const double d=distance(in.member,in.porter);
    // Sound: a radius, no cone, no line of sight.
    double hear=ps.inVehicle?HearVehicleM:ps.moving?(ps.crouching?HearCrouchM:HearM):HearStillM;
#ifdef MUTANT_MULEENGAGE_HEAR_CROUCH
    hear=ps.inVehicle?HearVehicleM:ps.moving?HearM:HearStillM;
#endif
    if(d<=hear){s.rate=1.0;s.heard=true;}
    // Sight: in the front cone, not behind terrain.
    const double dx=in.porter[0]-in.member[0],dy=in.porter[1]-in.member[1];
    double angle=0;
    if(planar(in.member,in.porter)>1e-6){angle=std::fabs(std::remainder(std::atan2(dy,dx)-in.heading,2*Pi));}
    const bool cone=angle<=ConeDeg*Pi/180.0;
    const bool clear=!in.lineOfSight||*in.lineOfSight;
#ifdef MUTANT_MULEENGAGE_LOS
    const bool visible=cone;
#else
    const bool visible=cone&&clear;
#endif
#ifdef MUTANT_MULEENGAGE_CONE
    if(true){
#else
    if(visible){
#endif
        const double k=ps.crouching?CrouchScale:1.0;
        const double full=FullM*k,none=NoneM*k,instant=InstantM*k;
        double rate=0;
#ifndef MUTANT_MULEENGAGE_INSTANT
        if(d<=instant){s.instant=true;rate=1e9;}
        else
#endif
        if(d<=full)rate=full/d;
        else if(d<none)rate=(none-d)/(none-full);
        if(rate>0){s.seen=true;s.rate=std::max(s.rate,rate);}
    }
    return s;}
Event Sight::step(const Input& in,uint64_t now){
    uint64_t dt=0;
    if(started_&&now>last_)dt=std::min<uint64_t>(now-last_,MaxStepMs);
    started_=true;last_=now;
    Event ev=Event::None;
#ifndef MUTANT_MULEENGAGE_ALERT
    if(o_.alert&&!alerted_){alerted_=true;if(notice(now)==Event::Noticed)ev=Event::Noticed;}
#endif
#ifndef MUTANT_MULEENGAGE_HIT
    if(in.hit&&notice(now)==Event::Noticed)ev=Event::Noticed;
#endif
    Stimulus st;
#ifndef MUTANT_MULEENGAGE_SEES
    if(o_.sees)
#endif
        st=stimulus(in);
    const bool sensed=st.rate>0;
    if(st.instant)suspicion_=1.0;
    else if(sensed)suspicion_=std::min(1.0,suspicion_+st.rate*double(dt)/1000.0);
#ifndef MUTANT_MULEENGAGE_FADE
    else if(!noticed_)suspicion_=std::max(0.0,suspicion_-double(dt)/double(FadeMs));
#endif
    if(suspicion_>=1.0&&!noticed_){noticed_=true;unseenMs_=0;ev=Event::Noticed;}
    if(noticed_){
        const bool within=finite(in.member)&&finite(in.porter)&&distance(in.member,in.porter)<=LoseM;
#ifndef MUTANT_MULEENGAGE_LOSE_NEAR
        if(sensed||within)unseenMs_=0;else unseenMs_+=dt;
#else
        if(sensed)unseenMs_=0;else unseenMs_+=dt;
#endif
        if(unseenMs_>=LoseAfterMs){calm();return Event::Lost;}}
    return ev;}
Event Sight::notice(uint64_t now){
    (void)now;
    suspicion_=1.0;unseenMs_=0;
    if(noticed_)return Event::None;
    noticed_=true;return Event::Noticed;}
void Sight::calm(){suspicion_=0;noticed_=false;unseenMs_=0;}
std::optional<bool> terrainBlocks(const std::function<std::optional<double>(double,double,double)>& ground,const Vec3& from,const Vec3& to){
    if(!ground||!finite(from)||!finite(to))return std::nullopt;
    const double len=distance(from,to);
    const int n=std::max(1,int(std::ceil(len/SampleStepM)));
    bool read=false;
    for(int i=1;i<n;++i){const double t=double(i)/n;
        const double x=from[0]+(to[0]-from[0])*t,y=from[1]+(to[1]-from[1])*t,z=from[2]+(to[2]-from[2])*t+EyeM;
        const auto g=ground(x,y,z);if(!g||!std::isfinite(*g))continue;
        read=true;
#ifndef MUTANT_MULEENGAGE_TERRAIN
        if(*g>z+MarginM)return true;
#endif
    }
    if(!read)return std::nullopt;
    return false;}
bool Keeper::due(bool noticed,State native,uint64_t now){
    if(!noticed){reset();return false;}
#ifndef MUTANT_MULEENGAGE_KICK
    if(kickAt_&&now>=kickAt_){kickAt_=0;last_=now;have_=true;return true;}
#endif
#ifndef MUTANT_MULEENGAGE_PERIOD
    const uint64_t period=native==State::Fighting?FightingMs:ReinjectMs;
#else
    const uint64_t period=ReinjectMs;
#endif
    if(!have_||now<last_||now-last_>=period){have_=true;last_=now;return true;}
    return false;}
void Keeper::kick(uint64_t now){have_=false;kickAt_=now+KickGapMs;}
void Keeper::reset(){have_=false;last_=0;kickAt_=0;}
AtWake atWake(std::optional<State> said,bool threatClaim){
#ifndef MUTANT_MULEENGAGE_THREAT
    if(threatClaim)return AtWake::Noticed;
#endif
#ifndef MUTANT_MULEENGAGE_SUSPICIOUS
    if(said&&*said!=State::Calm)return AtWake::Noticed;
#else
    if(said&&*said==State::Fighting)return AtWake::Noticed;
#endif
    return AtWake::Calm;}
std::optional<Ask> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string x;in>>x;)w.push_back(x);
    if(stamp.empty()||w.size()<3||w.front()!="muleengage"||w.back()!=stamp)return std::nullopt;
    w.pop_back();
    Ask a;
    if(w.size()==2){if(w[1]=="off")a.verb=Ask::Off;else if(w[1]=="on")a.verb=Ask::On;else return std::nullopt;return a;}
    if(w.size()!=6||w[2]!="tag"||w[4]!="member")return std::nullopt;
    if(w[1]=="notice")a.verb=Ask::Notice;else if(w[1]=="calm")a.verb=Ask::Calm;else return std::nullopt;
    auto num=[](const std::string& s,uint64_t max)->std::optional<uint64_t>{if(s.empty()||s.size()>10)return std::nullopt;uint64_t v=0;
        for(char ch:s){if(ch<'0'||ch>'9')return std::nullopt;v=v*10+uint64_t(ch-'0');}return v<=max?std::optional<uint64_t>(v):std::nullopt;};
#ifndef MUTANT_MULEENGAGE_PARSE_RANGE
    const auto tag=num(w[3],0xffffff),member=num(w[5],255);
#else
    const auto tag=num(w[3],0xffffffff),member=num(w[5],0xffffffff);
#endif
    if(!tag||!member)return std::nullopt;
    a.tag=uint32_t(*tag);a.member=unsigned(*member);return a;
}
size_t removeKind(const discovery::Sampler& s,uint64_t store,uint8_t kind,const Walk& w){
    if(!pointerLike(store)||!w.list||!w.forget||!w.drop)return 0;
    const uint64_t list=w.list(store+NoticeLists,kind);int32_t count=0;uint64_t at=0;
    if(!pointerLike(list)||!s.read(list,&count,4)||!s.read(list+8,&at,8)||count<=0||count>MaxKindNotices||!pointerLike(at))return 0;
    size_t removed=0;
    for(int32_t i=0;i<count;++i,at+=NoticeBytes){
        uint8_t flags=0;uint64_t id=0;
        if(!s.read(at+NoticeFlags,&flags,1)||!(flags&1))continue;
        w.forget(store,at);
#ifndef MUTANT_MULEENGAGE_DROP_ID
        if(!s.read(at+NoticeId,&id,8))continue;
#endif
        w.drop(store+NoticeLists,id);++removed;}
    return removed;}
std::vector<Known> known(const discovery::Sampler& s,uint64_t store,size_t max){
    std::vector<Known> out;int32_t lists=0;uint64_t first=0;
    if(!pointerLike(store)||!s.read(store+NoticeLists+ListCount,&lists,4)||!s.read(store+NoticeLists+ListItems,&first,8)||lists<=0||lists>MaxLists||!pointerLike(first))return out;
    for(int32_t l=0;l<lists;++l){
        int32_t count=0;uint64_t at=0;
        if(!s.read(first+ListBytes*uint64_t(l),&count,4)||!s.read(first+ListBytes*uint64_t(l)+8,&at,8)||count<=0||count>MaxKindNotices||!pointerLike(at))continue;
        for(int32_t i=0;i<count&&out.size()<max;++i,at+=NoticeBytes){
            uint8_t flags=0;Known k;double p[3]={};
#ifndef MUTANT_MULEENGAGE_KNOWN_ACTIVE
            if(!s.read(at+NoticeFlags,&flags,1)||!(flags&1))continue;
#else
            (void)flags;
#endif
            if(!s.read(at+NoticeKind,&k.kind,1)||!s.read(at+NoticeActor,&k.actor,4)||!s.read(at+NoticePlace,p,sizeof p))continue;
            k.at={p[0],p[1],p[2]};out.push_back(k);}}
    return out;}
std::string check(const discovery::Sampler& s){
    static const codepins::Table addPin={{"AddNotice",AddNotice,{0x48,0x89,0x5c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x60},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x60,0x48,0x8b,0xda}}}}};
    static const codepins::Table removePin={{"the notice removal",RemoveNotice,{0x4c,0x89,0x4c,0x24,0x20,0x55,0x57,0x41,0x54,0x41,0x55,0x41,0x57,0x48,0x83,0xec,0x20},
        {{"xbox",{}}}}};   // no function on the Xbox build: every caller has the walk inlined (removeKind)
    static const codepins::Table walkPin={{"the notice kind list",KindList,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x40,0x48},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x40,0x48}}}},
        {"the notice drop",DropNotice,{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0x05,-1,-1,-1,-1},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0x05,-1,-1,-1,-1}}}}};
#ifndef MUTANT_MULEENGAGE_PIN
    if(const auto why=codepins::check(s,addPin);!why.empty())return "AddNotice differs from the pinned image: "+why;
#endif
#ifndef MUTANT_MULEENGAGE_XBOX_WALK
    if(buildsel::xbox(s)){
        if(const auto why=codepins::check(s,walkPin);!why.empty())return "the notice walk differs from the pinned image: "+why;
        return "";}
#endif
    if(const auto why=codepins::check(s,removePin);!why.empty())return "the notice removal differs from the pinned image: "+why;
    return "";}
Api bind(const discovery::Sampler& s,const Calls& calls){
    if(!calls.add||!calls.remove)throw std::runtime_error("no AI notice calls");
    if(const auto why=check(s);!why.empty())throw std::runtime_error(why);
    // The AI's store: a pointer whose vtable is DSAINoticeAndKnowledge's with the pinned create function.
    auto store=[s](uint64_t ai)->uint64_t{
        uint64_t n=0,vt=0,create=0;
        if(!pointerLike(ai)||!s.read(ai+AiNotices,&n,8)||!pointerLike(n)||!s.read(n,&vt,8)||!pointerLike(vt))return 0;
#ifndef MUTANT_MULEENGAGE_VTABLE
        if(!s.read(vt+StoreCreateSlot,&create,8)||create!=s.base+StoreCreate)return 0;
#else
        (void)create;
#endif
        return n;};
    Api a;const mod::ImageBase base=s.base;const Calls c=calls;
    a.inject=[store,base,c](uint64_t ai,const Vec3& place)->std::string{
        if(!finite(place))return "place not finite";
        const uint64_t n=store(ai);if(!n)return "the AI has no notice store of the pinned class";
        const Notice visual=buildNotice(PlayerVisual,place,base),combat=buildNotice(InCombat,place,base);
        c.add(n,visual.data());c.add(n,combat.data());
        return "";};
    a.calm=[store,c](uint64_t ai,uint64_t actor)->std::string{
        const uint64_t n=store(ai);if(!n)return "the AI has no notice store of the pinned class";
        for(uint8_t k:CalmKinds)c.remove(n,k);
        // The actor side (research note section 4, inferred): plain writable memory only.
#ifndef MUTANT_MULEENGAGE_CALM_POKE
        if(actor&&c.poke&&c.writable&&c.writable(actor+ActorPhase,12)&&c.writable(actor+ActorTarget,4)){
            const int32_t phase=0;const float timer=0;const uint32_t target=NoActor;
            c.poke(actor+ActorPhase,&phase,4);c.poke(actor+ActorPhaseTimer,&timer,4);c.poke(actor+ActorTarget,&target,4);}
#endif
        return "";};
    a.drop=[store,c](uint64_t ai,uint8_t kind)->std::string{
        const uint64_t n=store(ai);if(!n)return "the AI has no notice store of the pinned class";
        c.remove(n,kind);return "";};
    return a;}
Api native(const discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the AI notice calls need Windows");
#else
    const mod::ImageBase b=s.base;Calls c;
    c.add=[b](uint64_t n,const uint8_t* notice){reinterpret_cast<void*(*)(uint64_t,const uint8_t*)>(b+AddNotice)(n,notice);};
    if(buildsel::xbox(s)){
        Walk w;
        w.list=[b](uint64_t lists,uint32_t kind){return reinterpret_cast<uint64_t(*)(uint64_t,uint32_t)>(b+KindList)(lists,kind);};
        w.forget=[](uint64_t n,uint64_t notice){uint64_t vt=*reinterpret_cast<const uint64_t*>(n);
            reinterpret_cast<void(*)(uint64_t,uint64_t)>(*reinterpret_cast<const uint64_t*>(vt+ForgetSlot))(n,notice);};
        w.drop=[b](uint64_t lists,uint64_t id){reinterpret_cast<bool(*)(uint64_t,uint64_t)>(b+DropNotice)(lists,id);};
        const discovery::Sampler* sp=&s;
        c.remove=[sp,w](uint64_t n,uint64_t kind){removeKind(*sp,n,uint8_t(kind),w);};
    }else
        c.remove=[b](uint64_t n,uint64_t kind){reinterpret_cast<void(*)(uint64_t,uint64_t,const double*,const float*,int,const int*)>(b+RemoveNotice)(n,kind,nullptr,nullptr,int(NoActor),nullptr);};
    c.writable=[](uint64_t at,size_t n){MEMORY_BASIC_INFORMATION info{};
        return at&&at<0x800000000000ULL&&n&&n<=0x800000000000ULL-at&&VirtualQuery(reinterpret_cast<void*>(at),&info,sizeof info)==sizeof info
            &&info.State==MEM_COMMIT&&info.Protect==PAGE_READWRITE&&n<=info.RegionSize&&at-reinterpret_cast<uint64_t>(info.BaseAddress)<=info.RegionSize-n;};
    c.poke=[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);};
    return bind(s,c);
#endif
}
}
