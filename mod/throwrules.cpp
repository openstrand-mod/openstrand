#include "throwrules.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace mod::throwrules {
Kind kindOfWeapon(uint8_t w){
    switch(w){
        case 5:return Kind::Lethal;                                        // Grenade
        case 6:case 7:case 8:return Kind::Hematic;                         // BloodGrenade, Lv1Extend, Lv2
        case 9:case 10:case 11:return Kind::Electric;                      // ElectricalGrenadeLv1, Lv2, Place (the stun bombs)
        case 13:case 14:return Kind::Smoke;                                // SmokeGrenade, Lv2
        case 15:case 17:return Kind::Other;                                // FreezeGrenade, AmnioticFluidGrenade
        case 18:case 19:case 20:case 21:return Kind::Ex;                   // ExGrenade0, 1, 1Plus, 2
        case 39:case 40:case 62:return Kind::Shell;                        // Grenader, AirBurstGrenader, SlipGrenader (the launchers)
        case 66:case 75:case 83:case 84:case 85:case 88:return Kind::Enemy;   // Ww1 / Vietnam / Enemy / Ww2 / Afghan / Demens grenades
        default:return Kind::None;
    }
}
Kind kindOf(uint8_t weapon,bool javelin,bool warShell){
    if(warShell)return Kind::WarShell;
    if(javelin)return Kind::Spear;
    return kindOfWeapon(weapon);
}
bool drawn(Kind k){return k!=Kind::None;}
const char* kindName(Kind k){
    switch(k){
        case Kind::Lethal:return "grenade";
        case Kind::Hematic:return "blood grenade";
        case Kind::Electric:return "electric grenade";
        case Kind::Smoke:return "smoke grenade";
        case Kind::Ex:return "EX grenade";
        case Kind::Shell:return "launcher shell";
        case Kind::Spear:return "spear";
        case Kind::Enemy:return "enemy grenade";
        case Kind::Other:return "other grenade";
        case Kind::WarShell:return "war shell";
        default:return "none";
    }
}
const char* propKey(Kind k,bool* exact){
    bool e=true;const char* key=nullptr;
    switch(k){
        case Kind::Lethal:key="w_grenade";break;
        case Kind::Hematic:key="w_blood_grenade";break;
        case Kind::Electric:key="w_electric_grenade";break;
        case Kind::Smoke:key="w_smoke_grenade";break;
        case Kind::Spear:key="w_multi_rod";break;
        case Kind::Ex:key="w_blood_grenade";e=false;break;
        case Kind::Shell:case Kind::Enemy:case Kind::Other:case Kind::WarShell:key="w_grenade";e=false;break;
        default:key=nullptr;e=false;break;
    }
    if(exact)*exact=e;
    return key;
}
namespace {
void put16(uint8_t* b,uint16_t v){b[0]=uint8_t(v);b[1]=uint8_t(v>>8);}
uint16_t get16(const uint8_t* b){return uint16_t(b[0]|(b[1]<<8));}
void put32(uint8_t* b,uint32_t v){for(int i=0;i<4;++i)b[i]=uint8_t(v>>(8*i));}
uint32_t get32(const uint8_t* b){return uint32_t(b[0])|(uint32_t(b[1])<<8)|(uint32_t(b[2])<<16)|(uint32_t(b[3])<<24);}
void putF(uint8_t* b,float f){uint32_t u;std::memcpy(&u,&f,4);put32(b,u);}
float getF(const uint8_t* b){const uint32_t u=get32(b);float f;std::memcpy(&f,&u,4);return f;}
int16_t quant(float v){const float c=v<-1.0f?-1.0f:v>1.0f?1.0f:v;return int16_t(std::lround(c*32767.0f));}
bool finite3(const float (&v)[3],float bound){
    for(int k=0;k<3;++k){
#ifndef MUTANT_THROW_NAN
        if(!std::isfinite(v[k]))return false;
#endif
        if(std::fabs(v[k])>bound)return false;}
    return true;
}
}
uint16_t warTag(const Sample& m){return m.kind==Kind::WarShell?uint16_t(m.weapon|(m.ammo<<8)):0;}
void setWarTag(Sample& m,uint16_t tag){m.weapon=uint8_t(tag);m.ammo=uint8_t(tag>>8);}
uint16_t warTag(const Throw& t){return t.kind==Kind::WarShell?uint16_t(t.weapon|(t.ammo<<8)):0;}
bool valid(const Sample& m){
    if(m.type!=Type::Sample&&m.type!=Type::End)return false;
    if(!drawn(m.kind)||uint8_t(m.kind)>KindMax||(m.flags&~FlagMask)!=0)return false;
    return finite3(m.pos,MaxCoord)&&finite3(m.vel,MaxSpeed);
}
std::vector<uint8_t> encode(const Sample* s,size_t n){
    if(!s||n<1||n>MaxSamples)return {};
    for(size_t i=0;i<n;++i)if(!valid(s[i]))return {};
    std::vector<uint8_t> out(HeaderBytes+n*SampleBytes,0);
    out[0]='T';out[1]='H';out[2]=Version;out[3]=uint8_t(n);
    for(size_t i=0;i<n;++i){
        uint8_t* b=out.data()+HeaderBytes+i*SampleBytes;const Sample& m=s[i];
        b[0]=uint8_t(m.type);b[1]=uint8_t(m.kind);b[2]=m.flags;b[3]=m.weapon;put16(b+4,m.id);put16(b+6,m.seq);put16(b+8,m.ageMs);b[10]=m.ammo;
        for(int k=0;k<3;++k){putF(b+12+4*k,m.pos[k]);putF(b+24+4*k,m.vel[k]);}
        for(int k=0;k<4;++k)put16(b+36+2*k,uint16_t(quant(m.q[k])));
    }
    return out;
}
bool decode(const uint8_t* d,size_t n,std::vector<Sample>& out){
    if(!d||n<HeaderBytes||std::memcmp(d,"TH",2)!=0||d[2]!=Version)return false;
    const unsigned count=d[3];
    if(count<1||count>MaxSamples||n!=HeaderBytes+count*SampleBytes||get32(d+4)!=0)return false;
    std::vector<Sample> r;
    for(unsigned i=0;i<count;++i){
        const uint8_t* b=d+HeaderBytes+i*SampleBytes;Sample m;
        if((b[0]!=1&&b[0]!=2)||b[11]!=0)return false;
        m.type=Type(b[0]);m.kind=Kind(b[1]);m.flags=b[2];m.weapon=b[3];m.id=get16(b+4);m.seq=get16(b+6);m.ageMs=get16(b+8);m.ammo=b[10];
        for(int k=0;k<3;++k){m.pos[k]=getF(b+12+4*k);m.vel[k]=getF(b+24+4*k);}
        for(int k=0;k<4;++k)m.q[k]=float(int16_t(get16(b+36+2*k)))/32767.0f;
        if(!valid(m))return false;
        r.push_back(m);
    }
    out=std::move(r);return true;
}
SendWhy sendVerdict(Kind k,Thrower t,bool puppet,bool runsHere,double dist,unsigned live,unsigned liveMax){
    if(!drawn(k))return SendWhy::NoKind;
    if(t==Thrower::Unknown)return SendWhy::NotOurs;
#ifndef MUTANT_THROW_PUPPET
    if(t==Thrower::Enemy&&puppet)return SendWhy::Puppet;
#endif
    if(t==Thrower::Enemy&&!runsHere)return SendWhy::NotOurs;
    if(!(dist>=0)||dist>SendRangeM)return SendWhy::TooFar;
    if(live>=liveMax)return SendWhy::Full;
    return SendWhy::Send;
}
const char* sendWhyText(SendWhy w){
    switch(w){
        case SendWhy::Send:return "sent";
        case SendWhy::NoKind:return "not sent: not a kind drawn";
        case SendWhy::NotOurs:return "not sent: not this world's throw (another thrower, or an enemy this game does not run)";
        case SendWhy::Puppet:return "not sent: thrown by a puppet (its authority sends its own)";
        case SendWhy::TooFar:return "not sent: over 200 m from this Sam";
        default:return "not sent: the tracker is full";
    }
}
bool sampleDue(double last,double now,double moved){return now-last>=(moved>=MovedM?SampleMs:StillResendMs);}
void velocityFrom(const double (&p0)[3],double t0,const double (&p1)[3],double t1,float (&v)[3]){
    const double dt=(t1-t0)/1000.0;
    for(int k=0;k<3;++k)v[k]=dt>0.004?float((p1[k]-p0[k])/dt):0.0f;
}
uint16_t ageOf(double a){return a<=0?0:a>=65535.0?65535:uint16_t(a);}
void predict(const float (&pos)[3],const float (&vel)[3],double dt,double (&out)[3]){
#ifndef MUTANT_THROW_PREDICT_CAP
    const double t=dt<0?0:dt>PredictCapS?PredictCapS:dt;
#else
    const double t=dt<0?0:dt;
#endif
    const double sp=std::sqrt(double(vel[0])*vel[0]+double(vel[1])*vel[1]+double(vel[2])*vel[2]);
    for(int k=0;k<3;++k)out[k]=pos[k]+vel[k]*t;
    if(sp>=RestSpeed)out[2]-=0.5*Gravity*t*t;
}
bool drawnHere(double d){
#ifndef MUTANT_THROW_FAR
    return d>=0&&d<=DrawM;
#else
    return d>=0;
#endif
}
namespace {
void take(Throw& x,const Sample& m,double now){
    std::memcpy(x.pos,m.pos,sizeof x.pos);std::memcpy(x.vel,m.vel,sizeof x.vel);std::memcpy(x.q,m.q,sizeof x.q);x.rxMs=now;++x.samples;
}
}
Rx Table::endedFrame(const Source& s,uint16_t id,double now){
#ifdef MUTANT_THROW_TOMBSTONE
    (void)s;(void)id;(void)now;return Rx::None;
#else
    for(const auto& e:s.ends){
        if(!e.used||e.id!=id||now-e.at>=TombstoneMs)continue;
        return e.impact?Rx::Dup:Rx::Stale;
    }
    return Rx::None;
#endif
}
void Table::remember(Source& s,uint16_t id,double now,bool impact){
    Tomb& e=s.ends[s.next++%TombstonesMax];   // a bounded ring: with more than TombstonesMax ends in the window the oldest is forgotten
    e.used=true;e.id=id;e.at=now;e.impact=impact;
}
Rx Table::apply(uint64_t source,const Sample& m,double now,const Throw** touched){
    if(touched)*touched=nullptr;
#ifndef MUTANT_THROW_UNKNOWN_OWNER
    if(!source)return Rx::Dup;                              // owner 0: not a player, nothing to key the throw to
#endif
    auto it=by_.find(source);
    if(it==by_.end()){
        if(by_.size()>=SourcesMax)return Rx::Full;
        it=by_.emplace(source,Source{}).first;
    }
    Source& src=it->second;src.lastMs=now;
    const Rx ended=endedFrame(src,m.id,now);                // after impact (Dup) or after the throw went stale (Stale)
    if(ended!=Rx::None)return ended;
    auto& t=src.throws;int at=-1,free=-1;
    for(int i=0;i<int(PerSourceMax);++i){
        if(t[i].used&&t[i].id==m.id)at=i;
        if(!t[i].used&&free<0)free=i;
    }
    if(at>=0){
        Throw& x=t[at];if(touched)*touched=&x;
        if(x.ended)return Rx::Dup;
#ifndef MUTANT_THROW_DEDUPE
        if(int16_t(m.seq-x.lastSeq)<=0)return Rx::Dup;
#endif
        x.lastSeq=m.seq;take(x,m,now);
        if(m.type==Type::End){x.ended=true;x.gone=(m.flags&FlagGone)!=0;
#ifndef MUTANT_THROW_IMPACT
            x.impact=(m.flags&FlagImpact)!=0;
#endif
            x.endedMs=now;remember(src,x.id,now,true);return Rx::Ended;}
        return Rx::Updated;
    }
    if(m.type==Type::End)return Rx::Dup;                    // the end of a throw never seen: nothing to draw
    if(free<0)return Rx::Full;
    Throw& x=t[free];x=Throw{};x.used=true;x.id=m.id;x.lastSeq=m.seq;x.kind=m.kind;x.flags=m.flags;x.weapon=m.weapon;x.ammo=m.ammo;x.startMs=now;take(x,m,now);
    if(touched)*touched=&x;
    return Rx::Started;
}
unsigned Table::expire(double now){
    unsigned n=0;
    for(auto it=by_.begin();it!=by_.end();){
        Source& src=it->second;
        for(auto& x:src.throws){
#ifndef MUTANT_THROW_STALE
            if(x.used&&!x.ended&&now-x.rxMs>StaleMs){x.ended=true;x.gone=false;x.endedMs=now;remember(src,x.id,now,false);++n;}
#else
            (void)x;
#endif
        }
        // The final sample stays readable for RetainMs (a downstream drawer reads the end), then the slot is free even though no
        // prop drawer called drop().
        for(auto& x:src.throws){
#ifndef MUTANT_THROW_RETAIN
            if(x.used&&x.ended&&now-x.endedMs>=RetainMs)x=Throw{};
#else
            (void)x;
#endif
        }
        for(auto& e:src.ends)if(e.used&&now-e.at>=TombstoneMs)e=Tomb{};
#ifndef MUTANT_THROW_SOURCE_IDLE
        bool any=false;for(const auto& x:src.throws)if(x.used){any=true;break;}
        if(!any&&now-src.lastMs>=SourceIdleMs){it=by_.erase(it);continue;}   // a departed owner frees its SourcesMax slot
#endif
        ++it;
    }
    return n;
}
void Table::drop(uint64_t source,uint16_t id){
    auto it=by_.find(source);if(it==by_.end())return;
    for(auto& x:it->second.throws)if(x.used&&x.id==id)x=Throw{};
}
void Table::forget(uint64_t source){by_.erase(source);}
size_t Table::live() const {size_t n=0;for(auto& [s,src]:by_)for(auto& x:src.throws)if(x.used&&!x.ended)++n;return n;}
std::vector<std::pair<uint64_t,const Throw*>> Table::all() const {
    std::vector<std::pair<uint64_t,const Throw*>> v;
    for(auto& [s,src]:by_)for(auto& x:src.throws)if(x.used)v.push_back({s,&x});
    return v;
}
bool throwableAttack(uint16_t a){
    return (a>=0x0D&&a<=0x1D&&a!=0x14&&a!=0x18)||(a>=0x38&&a<=0x3D)||a==0x101||a==0x155||a==0x156||(a>=0x168&&a<=0x16A);
}
uint64_t creditedTo(uint16_t attack,bool attackerIsCargo,const std::vector<Candidate>& cs){
    bool cargo=cargoAttack(attack)&&attackerIsCargo;
    bool blast=throwableAttack(attack);
    if(!cargo&&!blast)return 0;
    const Candidate* best=nullptr;const Candidate* second=nullptr;
    for(const auto& c:cs){
        if(!(c.distM>=0))continue;
        if(cargo&&c.distM>CargoM)continue;
        if(blast&&!(c.distM<=BlastM&&c.msSince>=0&&c.msSince<=BlastMs))continue;
        if(!best||c.distM<best->distM||(c.distM==best->distM&&c.player<best->player)){second=best;best=&c;}
        else if(!second||c.distM<second->distM)second=&c;
    }
    if(!best)return 0;
#ifndef MUTANT_THROW_CREDIT_AMBIGUOUS
    if(second&&second->distM-best->distM<AmbiguousM)return 0;
#endif
    return best->player;
}
const char* warName(int a){return a==500?"WW1":a==510?"WW2":a==520?"Vietnam":"not a war section";}
uint64_t launcherAuthority(const std::vector<Porter>& ps,uint64_t current){
    const Porter* best=nullptr;const Porter* cur=nullptr;
    for(const auto& p:ps){
        if(!(p.distM>=0)||p.distM>LauncherRangeM)continue;
        if(p.player==current)cur=&p;
        if(!best||p.distM<best->distM||(p.distM==best->distM&&p.player<best->player))best=&p;
    }
    if(!best)return 0;
#ifndef MUTANT_THROW_HOLD
    if(cur&&best->distM+HoldM>cur->distM)return cur->player;
#endif
    return best->player;
}
Launcher launcherMode(bool on,bool hooked,int area,uint64_t authority,uint64_t self){
    if(!on||!hooked||!warArea(area)||!authority||!self)return Launcher::Native;
#ifndef MUTANT_THROW_FREEZE_AUTH
    return authority==self?Launcher::Own:Launcher::Frozen;
#else
    return Launcher::Frozen;
#endif
}
bool shellSent(uint64_t authority,uint64_t self,double dist,unsigned live,unsigned liveMax){
#ifndef MUTANT_THROW_SHELL_ANY
    if(!authority||authority!=self)return false;
#endif
    return dist>=0&&dist<=ShellSendM&&live<liveMax;
}
// ---- On the shot channel ----------------------------------------------------------------------------------------------------------------
bool isThrowPayload(const uint8_t* d,size_t n){
#ifndef MUTANT_THROW_CHAN_MAGIC
    return d&&n>=2&&d[0]=='T'&&d[1]=='H';
#else
    return d&&n>=1;
#endif
}
bool shotMaySend(bool throwWaiting,Sent last){
#ifndef MUTANT_THROW_CHAN_TURN
    return !(throwWaiting&&last==Sent::Shot);
#else
    (void)throwWaiting;(void)last;return true;
#endif
}
bool Channel::queue(const Sample& s){
#ifndef MUTANT_THROW_CHAN_CAP
    if(out_.size()>=OutMax){++c_.queueFull;return false;}
#endif
    out_.push_back(s);++c_.queued;return true;
}
std::vector<uint8_t> Channel::peek(size_t& samples) const {
    samples=std::min<size_t>(out_.size(),MaxSamples);
    if(!samples)return {};
    return encode(out_.data(),samples);
}
void Channel::sent(size_t n){
    n=std::min(n,out_.size());c_.sentSamples+=n;out_.erase(out_.begin(),out_.begin()+long(n));
}
void Channel::dropUnencodable(){
    const size_t n=std::min<size_t>(out_.size(),MaxSamples);out_.erase(out_.begin(),out_.begin()+long(n));
}
bool Channel::receive(uint64_t source,const uint8_t* d,size_t n,double now){
    std::vector<Sample> got;
    if(!isThrowPayload(d,n)||!decode(d,n,got)){++c_.badPayload;return false;}
    for(const auto& s:got){
        ++c_.heardSamples;
#ifndef MUTANT_THROW_CHAN_SOURCE
        const Rx r=table_.apply(source,s,now);
#else
        const Rx r=table_.apply(0,s,now);
#endif
        if(r==Rx::Started)++c_.started;else if(r==Rx::Ended)++c_.ended;else if(r==Rx::Dup)++c_.dups;else if(r==Rx::Full)++c_.full;else if(r==Rx::Stale)++c_.stale;
    }
    return true;
}
}
