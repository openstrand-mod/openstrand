// Shots in group play: the pure rules (shotrules.h).
#include "shotrules.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace mod::shotrules {
namespace {
constexpr double Pi=3.14159265358979323846,CoordMax=2.0e6;   // +-2000 km
void put16(uint8_t* p,uint16_t v){p[0]=uint8_t(v);p[1]=uint8_t(v>>8);}
void put32(uint8_t* p,uint32_t v){for(int i=0;i<4;++i)p[i]=uint8_t(v>>(8*i));}
uint16_t get16(const uint8_t* p){return uint16_t(p[0]|p[1]<<8);}
uint32_t get32(const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
void putF(uint8_t* p,float f){uint32_t u;std::memcpy(&u,&f,4);put32(p,u);}
float getF(const uint8_t* p){uint32_t u=get32(p);float f;std::memcpy(&f,&u,4);return f;}
int16_t clamp16(double v){const double r=std::round(v);return int16_t(r>32767?32767:r<-32768?-32768:r);}
int16_t q15(double v){return clamp16(v*32767.0);}
double unq15(int16_t v){return double(v)/32767.0;}
}
bool attackReplayable(uint16_t a,bool wide){
#ifdef MUTANT_SHOTRULES_ATTACK_ZERO
    if(a==0)return true;
#endif
    if(a==0)return false;
#ifndef MUTANT_SHOTRULES_ATTACK_ENTITY
    if(a==AttackEntityA||a==AttackEntityB)return false;
#endif
    return a<=(wide?WideAttackMax:NarrowAttackMax)&&a!=AttackPlaceholder;}
bool attackAllowed(uint16_t a,const uint8_t* listed){
    if(attackReplayable(a,false))return true;
#ifndef MUTANT_SHOTRULES_ATTACK_UNLISTED
    if(!listed)return false;
#endif
    return attackReplayable(a,true)&&a<0x200&&(!listed||((listed[a>>3]>>(a&7))&1u)!=0);}
uint16_t recordAttack(uint16_t rec5C,uint8_t rec5A,bool found,uint16_t at38,uint16_t at3A,uint8_t recD1){
    if(rec5C)return rec5C;
    if(!rec5A||!found)return 0;
    return (recD1&1)?at3A:at38;}
uint8_t maskD1(uint8_t d1){
#ifdef MUTANT_SHOTRULES_D1_MASK
    return d1;
#else
    return uint8_t(d1&D1Mask);
#endif
}
bool categoryOk(uint8_t rec5A,uint8_t recD1,bool listed){
#ifdef MUTANT_SHOTRULES_CATEGORY
    (void)rec5A;(void)recD1;(void)listed;return true;
#else
    return listed||(rec5A==0&&!(recD1&2));
#endif
}
D0Args unpackD0(uint8_t d0){D0Args a;a.p8=d0&1u;a.p9=(d0>>2)&1u;a.p12=(d0>>5)&1u;a.p11=(d0>>6)&1u;a.p10=(d0>>7)&1u;return a;}
uint8_t packD0(const D0Args& a,uint8_t old){
    return uint8_t((((((a.p10&1)*2|(a.p11&1))*2|(a.p12&1))<<3|(a.p9&1))<<2)|(old&0x1A)|(a.p8&1));}
uint8_t validId(uint8_t id,const IdCheck& c){return id&&c.listed&&c.childOk?id:0;}
// ---- wire ----------------------------------------------------------------------------------------------------------------------------
bool valid(const Shot& s){
    if(!(s.speed>0)||!std::isfinite(s.speed)||s.speed>6553.5f||!attackReplayable(s.attack,true))return false;
    double l2=0;
    for(int i=0;i<3;++i){
        if(!std::isfinite(s.dir[i])||!std::isfinite(s.origin[i])||std::fabs(s.origin[i])>CoordMax||!std::isfinite(s.anchor[i])||std::fabs(s.anchor[i])>32)return false;
        l2+=double(s.dir[i])*s.dir[i];}
    if(!std::isfinite(s.rec94)||!std::isfinite(s.yaw))return false;
    return l2>0.81&&l2<1.21&&(s.recD1&~D1Mask)==0;}
std::vector<uint8_t> encode(const Shot* shots,size_t n){
    if(!shots||n<1||n>MaxShots)return {};
    for(size_t i=0;i<n;++i)if(!valid(shots[i]))return {};
    std::vector<uint8_t> out(HeaderBytes+ShotBytes*n,0);
    out[0]='S';out[1]='H';out[2]=Version;out[3]=uint8_t(n);
    for(size_t i=0;i<n;++i){
        const Shot& s=shots[i];uint8_t* p=out.data()+HeaderBytes+ShotBytes*i;
        put32(p,s.id);put16(p+4,s.attack);p[6]=s.weapon;p[7]=s.magazine;
        for(int k=0;k<3;++k)put32(p+8+4*k,uint32_t(int32_t(std::llround(s.origin[k]*1000.0))));
        const double l=std::sqrt(double(s.dir[0])*s.dir[0]+double(s.dir[1])*s.dir[1]+double(s.dir[2])*s.dir[2]);
        for(int k=0;k<3;++k)put16(p+20+2*k,uint16_t(q15(s.dir[k]/l)));
        const double dm=std::round(double(s.speed)*10.0);put16(p+26,uint16_t(dm<1?1:dm>65535?65535:dm));
        p[28]=s.rec04;p[29]=s.rec05;p[30]=s.rec06;p[31]=s.rec58;p[32]=s.rec5A;p[33]=s.recD0;p[34]=s.recD1;p[35]=s.flags;
        put16(p+36,s.ageMs);put32(p+38,s.rec84);putF(p+42,s.rec94);
        for(int k=0;k<3;++k)put16(p+46+2*k,uint16_t(clamp16(double(s.anchor[k])*1000.0)));
        double turn=double(s.yaw)/(2*Pi);turn-=std::floor(turn);
        put16(p+52,uint16_t(uint32_t(std::llround(turn*65536.0))&0xFFFFu));put32(p+54,uint32_t(s.target));put32(p+58,uint32_t(s.target>>32));}
    return out;}
bool decode(const uint8_t* d,size_t n,std::vector<Shot>& out){
    if(!d||n<HeaderBytes||d[0]!='S'||d[1]!='H'
#ifndef MUTANT_SHOTRULES_DECODE_VERSION
       ||d[2]!=Version
#endif
       )return false;
    const unsigned count=d[3];
    if(count<1||count>MaxShots||n!=HeaderBytes+ShotBytes*count)return false;
#ifndef MUTANT_SHOTRULES_DECODE_RESERVED
    if(get32(d+4))return false;
#endif
    std::vector<Shot> v;v.reserve(count);
    for(unsigned i=0;i<count;++i){
        const uint8_t* p=d+HeaderBytes+ShotBytes*i;Shot s;
        s.id=get32(p);s.attack=get16(p+4);s.weapon=p[6];s.magazine=p[7];
        for(int k=0;k<3;++k)s.origin[k]=double(int32_t(get32(p+8+4*k)))/1000.0;
        for(int k=0;k<3;++k)s.dir[k]=float(unq15(int16_t(get16(p+20+2*k))));
        s.speed=float(get16(p+26))/10.0f;
        s.rec04=p[28];s.rec05=p[29];s.rec06=p[30];s.rec58=p[31];s.rec5A=p[32];s.recD0=p[33];s.recD1=p[34];s.flags=p[35];
        s.ageMs=get16(p+36);s.rec84=get32(p+38);s.rec94=getF(p+42);
        for(int k=0;k<3;++k)s.anchor[k]=float(int16_t(get16(p+46+2*k)))/1000.0f;
        s.yaw=float(get16(p+52)/65536.0*2*Pi);s.target=uint64_t(get32(p+54))|uint64_t(get32(p+58))<<32;
#ifndef MUTANT_SHOTRULES_DECODE_VALID
        if(!valid(s))return false;
#endif
        const double l=std::sqrt(double(s.dir[0])*s.dir[0]+double(s.dir[1])*s.dir[1]+double(s.dir[2])*s.dir[2]);
        if(l>0)for(int k=0;k<3;++k)s.dir[k]=float(s.dir[k]/l);
        v.push_back(s);}
    out=std::move(v);return true;}
// ---- the replay set -------------------------------------------------------------------------------------------------------------------
double ttlMs(float speed){
    if(!(speed>0.0f))return TtlMaxMs;
    const double t=RangeM/double(speed)*1000.0+1000.0;
    return t<TtlMinMs?TtlMinMs:t>TtlMaxMs?TtlMaxMs:t;}
bool ReplaySet::Entry::live(double now) const {
#ifdef MUTANT_SHOTRULES_SET_TTL
    return now>=t-1000;
#else
    return !(now-t>ttl||now<t-1000);
#endif
}
bool ReplaySet::hasRoom(double now) const {
#ifdef MUTANT_SHOTRULES_SET_ROOM
    (void)now;return true;
#else
    return !e[head].live(now);
#endif
}
void ReplaySet::clear(){for(Entry& x:e)x=Entry{};head=0;}
void ReplaySet::add(const uint64_t* refs,unsigned n,double t,uint64_t who,uint8_t kind,double ttl){
    Entry& x=e[head];head=(head+1)%SetSize;x=Entry{};
    for(unsigned i=0;i<n&&i<SetRefs;++i)x.ref[i]=refs[i];
    x.t=t;x.ttl=ttl;x.who=who;x.kind=kind;}
bool ReplaySet::find(uint64_t v,double now,uint64_t* who,uint8_t* kind,int* how) const {
    if(!v)return false;
    for(const Entry& x:e){
        if(!x.live(now))continue;
        for(unsigned i=0;i<SetRefs;++i){
            const uint64_t r=x.ref[i];if(!r)continue;
#ifdef MUTANT_SHOTRULES_SET_OFFSET
            const int h=v==r?0:-1;
#else
            const int h=v==r?0:v==r+RefDelta?1:r==v+RefDelta?2:-1;
#endif
            if(h<0)continue;
            if(who)*who=x.who;
            if(kind)*kind=x.kind;
            if(how)*how=h;
            return true;}}
    return false;}
unsigned ReplaySet::live(double now) const {unsigned n=0;for(const Entry& x:e)if(x.live(now)&&(x.ref[0]||x.ref[1]||x.ref[2]||x.ref[3]))++n;return n;}
bool replayHit(bool refMatch,uint64_t attacker,uint64_t dummy){
#ifdef MUTANT_SHOTRULES_REPLAY_HIT_DUMMY
    (void)attacker;(void)dummy;return refMatch;
#else
    return refMatch&&dummy!=0&&attacker!=0&&(attacker==dummy||attacker==dummy+RefDelta||attacker+RefDelta==dummy);
#endif
}
bool ownerIsDummy(uint64_t owner,uint64_t dummy){
#ifdef MUTANT_SHOTRULES_DUMMY_UNKNOWN
    return owner==dummy;
#else
    return dummy!=0&&owner==dummy;
#endif
}
BulletVerdict bulletRule(bool replay,bool ownerDummy,bool ourSam,bool keepTest){
#ifdef MUTANT_SHOTRULES_BULLET_OWN
    if(replay&&!ourSam&&!keepTest)return BulletVerdict::drop;
#endif
    if(!replay||!ownerDummy)return BulletVerdict::pass;
#ifndef MUTANT_SHOTRULES_BULLET_SAM
    if(ourSam)return BulletVerdict::pass;
#endif
    return keepTest?BulletVerdict::pass:BulletVerdict::drop;}
// ---- dedupe, rate, pulls ----------------------------------------------------------------------------------------------------------
bool Dedupe::bit(unsigned k) const {return (seen[k>>6]>>(k&63))&1u;}
void Dedupe::set(unsigned k){seen[k>>6]|=1ull<<(k&63);}
void Dedupe::shift(unsigned by){
    if(by>=256){seen[0]=seen[1]=seen[2]=seen[3]=0;return;}
    while(by>=64){seen[3]=seen[2];seen[2]=seen[1];seen[1]=seen[0];seen[0]=0;by-=64;}
    if(!by)return;
    for(int i=3;i>0;--i)seen[i]=(seen[i]<<by)|(seen[i-1]>>(64-by));
    seen[0]<<=by;}
bool Dedupe::accept(uint32_t id){
    if(!have){have=true;newest=id;seen[0]=1;seen[1]=seen[2]=seen[3]=0;return true;}
    const int32_t diff=int32_t(id-newest);
    if(diff>0){shift(unsigned(diff));newest=id;set(0);return true;}
    const unsigned back=unsigned(-diff);
    if(back>=256){
#ifdef MUTANT_SHOTRULES_DEDUPE_WINDOW
        return true;
#else
        return false;
#endif
    }
#ifndef MUTANT_SHOTRULES_DEDUPE_REPEAT
    if(bit(back))return false;
#endif
    set(back);return true;}
bool RateCap::take(double now){
    while(!t_.empty()&&now-t_.front()>=CapWindowMs)t_.pop_front();
#ifndef MUTANT_SHOTRULES_RATE
    if(t_.size()>=n_)return false;
#endif
    t_.push_back(now);return true;}
bool PullGroup::first(double now,uint8_t w){
    const bool f=!(now-last<=PullMs&&now>=last&&w==weapon);last=now;weapon=w;return f;}
// ---- the queue --------------------------------------------------------------------------------------------------------------------------
bool Pending::push(uint64_t source,const Shot& s,double now){
    auto it=by.find(source);
    if(it==by.end()){
        if(by.size()>=SourcesMax){++refusedSources;return false;}
        it=by.emplace(source,std::deque<Item>{}).first;order.push_back(source);}
    auto& q=it->second;bool ok=true;
    if(q.size()>=PerSourceMax){q.pop_front();++overflow;ok=false;}
    q.push_back({source,s,now});return ok;}
size_t Pending::size() const {size_t n=0;for(const auto& [k,q]:by)n+=q.size();return n;}
void Pending::forget(uint64_t source){by.erase(source);order.erase(std::remove(order.begin(),order.end(),source),order.end());if(turn>=order.size())turn=0;}
std::vector<Pending::Item> Pending::take(double now,size_t budget){
    std::vector<Item> out;
    // late ones first: they are not worth a replay and must not block a fresh shot behind them
    for(auto& [k,q]:by)while(!q.empty()&&now-q.front().rx>LateMs){q.pop_front();++late;}
    size_t n=order.size(),cur=n?turn%n:0,empty=0;
    while(out.size()<budget&&n&&empty<n){
        auto& q=by[order[cur]];
        if(q.empty())++empty;else{out.push_back(q.front());q.pop_front();empty=0;}
#ifndef MUTANT_SHOTRULES_PENDING_FAIR
        cur=(cur+1)%n;
#else
        if(q.empty())cur=(cur+1)%n;   // the mutant: one source is drained before the next is looked at
#endif
    }
    turn=cur;
    for(size_t i=0;i<order.size();){if(by[order[i]].empty()){by.erase(order[i]);order.erase(order.begin()+long(i));}else ++i;}
    if(turn>=order.size())turn=0;
    return out;}
// ---- admission --------------------------------------------------------------------------------------------------------------------------
const char* name(Admit a){
    static const char* n[]={"yes","off","dummy unknown","no body","far from us","origin far","attack","speed","category","set full","duplicate","stale"};
    return n[unsigned(a)<sizeof n/sizeof*n?unsigned(a):0];}
Admit admit(const AdmitIn& in){
    if(!in.on)return Admit::off;
#ifndef MUTANT_SHOTRULES_ADMIT_DUMMY
    if(!in.dummyKnown)return Admit::dummyUnknown;
#endif
#ifndef MUTANT_SHOTRULES_ADMIT_BODY
    if(!in.haveBody)return Admit::noBody;
#endif
#ifndef MUTANT_SHOTRULES_ADMIT_INTEREST
    if(!(in.bodyToUsM<=InterestM))return Admit::farFromUs;
#endif
#ifndef MUTANT_SHOTRULES_ADMIT_ORIGIN
    if(!(in.originToBodyM<=OriginMaxM))return Admit::originFar;
#endif
    if(!in.attackOk)return Admit::attack;
#ifndef MUTANT_SHOTRULES_ADMIT_SPEED
    if(!(in.speed>=MinSpeed))return Admit::speed;
#endif
    if(!in.categoryOk)return Admit::category;
    if(!in.setRoom)return Admit::setFull;
    if(in.duplicate)return Admit::duplicate;
    if(in.ageMs>LateMs)return Admit::stale;
    return Admit::yes;}
float yawOf(const float (&f)[3]){return float(std::atan2(f[1],f[0]));}
void toYawFrame(const double (&d)[3],float yaw,float (&out)[3]){
    const double c=std::cos(yaw),s=std::sin(yaw);
    out[0]=float(d[0]*c+d[1]*s);out[1]=float(-d[0]*s+d[1]*c);out[2]=float(d[2]);}
void fromYawFrame(const float (&r)[3],float yaw,const double (&b)[3],double (&out)[3]){
    const double c=std::cos(yaw),s=std::sin(yaw);
    out[0]=b[0]+r[0]*c-r[1]*s;out[1]=b[1]+r[0]*s+r[1]*c;out[2]=b[2]+r[2];}
bool anchored(const Shot& s,const double (&root)[3],float bodyYaw,double (&out)[3]){
    out[0]=s.origin[0];out[1]=s.origin[1];out[2]=s.origin[2];
    if(!(s.flags&Anchored))return false;
    double a[3];fromYawFrame(s.anchor,bodyYaw,root,a);
    const double dx=a[0]-s.origin[0],dy=a[1]-s.origin[1],dz=a[2]-s.origin[2];
#ifndef MUTANT_SHOTRULES_ANCHOR_CLAMP
    if(!(dx*dx+dy*dy+dz*dz<=AnchorMaxM*AnchorMaxM))return false;
#endif
    out[0]=a[0];out[1]=a[1];out[2]=a[2];return true;}
void targetOf(const Shot& s,double (&out)[3]){for(int k=0;k<3;++k)out[k]=s.origin[k]+double(s.dir[k])*RangeM;}
}
