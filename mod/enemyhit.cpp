#include "enemyhit.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>
#include <stdexcept>
namespace mod::enemyhit {
namespace {
constexpr size_t AckBytes=8+7+2,SayBytes=7+1+2+2+1+1;
bool conditionOk(uint8_t c){return c<=enemies::Dead||c==enemies::Up;}
bool amount(float f){
#ifndef MUTANT_ENEMYHIT_RANGE
    return std::isfinite(f)&&f>=0&&f<=LifeMax;
#else
    return std::isfinite(f);   // the mutant: no range
#endif
}
}
bool Native::operator==(const Native& o) const {
    return attackId==o.attackId&&joint==o.joint&&reaction==o.reaction&&conscious==o.conscious&&posCm[0]==o.posCm[0]&&posCm[1]==o.posCm[1]&&posCm[2]==o.posCm[2]
        &&normal[0]==o.normal[0]&&normal[1]==o.normal[1]&&normal[2]==o.normal[2]&&impulse[0]==o.impulse[0]&&impulse[1]==o.impulse[1]&&impulse[2]==o.impulse[2]
        &&impulseMag==o.impulseMag&&attackFlag==o.attackFlag;}
bool Hit::operator==(const Hit& o) const {
    return key==o.key&&seq==o.seq&&life==o.life&&stamina==o.stamina&&kind==o.kind&&condition==o.condition&&direction==o.direction&&flags==o.flags&&ageMs==o.ageMs
        &&((flags&FlagNative)==0||native==o.native);}
size_t wireBytes(const Hit& h){return PlainHitBytes+((h.flags&FlagNative)?NativeBytes:0);}
bool Ack::operator==(const Ack& o) const {return toPlayer==o.toPlayer&&key==o.key&&seq==o.seq;}
bool Say::operator==(const Say& o) const {return key==o.key&&condition==o.condition&&life==o.life&&stamina==o.stamina&&rev==o.rev&&engaged==o.engaged;}
bool Action::operator==(const Action& o) const {return kind==o.kind&&(kind!=Down||down==o.down);}
bool valid(const Hit& h){
    if(h.key==0||h.key>KeyMax)return false;
    if(!amount(h.life)||!amount(h.stamina))return false;
    if(!conditionOk(h.condition)||h.direction==INT16_MIN||(h.flags&~(FlagTied|FlagHeavy|FlagThreatOnly|FlagNative))||h.ageMs>AgeMax)return false;
#ifndef MUTANT_ENEMYHIT_NATIVE_VALID
    if(h.flags&FlagNative){const Native& n=h.native;
        if(!std::isfinite(n.reaction)||std::fabs(n.reaction)>LifeMax||!amount(n.conscious)||!std::isfinite(n.impulseMag)||n.impulseMag<0||n.impulseMag>LifeMax)return false;
        if(n.joint<-1||n.joint>JointMax||n.normal[0]==INT16_MIN||n.normal[1]==INT16_MIN||n.normal[2]==INT16_MIN||n.impulse[0]==INT16_MIN||n.impulse[1]==INT16_MIN||n.impulse[2]==INT16_MIN)return false;}
#endif
    return true;
}
bool valid(const Ack& a){return a.key!=0&&a.key<=KeyMax&&a.toPlayer!=0;}
bool valid(const Say& s){
#ifndef MUTANT_ENEMYHIT_ENGAGED_RANGE
    if(s.engaged>EngagedMax)return false;
#endif
    return s.key!=0&&s.key<=KeyMax&&conditionOk(s.condition)&&s.life<=1000&&s.stamina<=1000;}
double points(const Hit& h){
    double p=0.5;
    if(std::isfinite(h.life)&&h.life>0)p+=std::min<double>(h.life,LifeMax)/50;
    if(h.flags&FlagHeavy)p+=1;
    if(h.flags&FlagTied)p+=0.5;
#ifndef MUTANT_ENEMYHIT_POINTS_CLAMP
    return std::max(0.5,std::min(4.0,p));
#else
    return p;
#endif
}
}
namespace mod::enemyact {
namespace {
using namespace mod::enemyhit;
constexpr size_t SectionHead=3;
void put(std::vector<uint8_t>& o,uint64_t v,int n){for(int i=0;i<n;++i)o.push_back(uint8_t(v>>(8*i)));}
void putF(std::vector<uint8_t>& o,float f){uint32_t u;std::memcpy(&u,&f,4);put(o,u,4);}
void head(std::vector<uint8_t>& o,uint8_t id,size_t len){o.push_back(id);put(o,len,2);}
struct Reader {
    const uint8_t* p;size_t n,i=0;
    bool has(size_t k)const{return n-i>=k;}
    uint64_t get(int k){uint64_t v=0;for(int j=0;j<k;++j)v|=uint64_t(p[i++])<<(8*j);return v;}
    float getF(){uint32_t u=uint32_t(get(4));float f;std::memcpy(&f,&u,4);return f;}
};
std::vector<uint8_t> hitsSection(const std::vector<Hit>& v){
    std::vector<uint8_t> b{uint8_t(v.size())};
    for(const auto& h:v){put(b,h.key,7);put(b,h.seq,2);putF(b,h.life);putF(b,h.stamina);b.push_back(h.kind);b.push_back(h.condition);put(b,uint16_t(h.direction),2);b.push_back(h.flags);put(b,h.ageMs,4);
        if((h.flags&FlagNative)
#ifdef MUTANT_ENEMYHIT_NATIVE_ALWAYS
        ||true   // the mutant: a plain hit carries the native part too
#endif
        ){const Native& n=h.native;put(b,n.attackId,2);put(b,uint16_t(n.joint),2);putF(b,n.reaction);putF(b,n.conscious);
            for(int i=0;i<3;++i){put(b,uint32_t(n.posCm[i]),4);}
            for(int i=0;i<3;++i){put(b,uint16_t(n.normal[i]),2);}
            for(int i=0;i<3;++i){put(b,uint16_t(n.impulse[i]),2);}
            putF(b,n.impulseMag);put(b,n.attackFlag,8);}}
    return b;
}
std::vector<uint8_t> acksSection(const std::vector<Ack>& v){
    std::vector<uint8_t> b{uint8_t(v.size())};
    for(const auto& a:v){put(b,a.toPlayer,8);put(b,a.key,7);put(b,a.seq,2);}
    return b;
}
std::vector<uint8_t> saysSection(const std::vector<Say>& v,size_t n){
    std::vector<uint8_t> b{uint8_t(n)};
    for(size_t i=0;i<n;++i){const Say& s=v[i];put(b,s.key,7);b.push_back(s.condition);put(b,s.life,2);put(b,s.stamina,2);b.push_back(s.rev);b.push_back(s.engaged);}
    return b;
}
bool readHits(Reader r,std::vector<Hit>& out){
    if(!r.has(1))return false;
    size_t n=r.get(1);
    if(n<1||n>HitsMax)return false;
    for(size_t k=0;k<n;++k){
        if(!r.has(PlainHitBytes))return false;
        Hit h;h.key=r.get(7);h.seq=uint16_t(r.get(2));h.life=r.getF();h.stamina=r.getF();h.kind=uint8_t(r.get(1));h.condition=uint8_t(r.get(1));
        h.direction=int16_t(uint16_t(r.get(2)));h.flags=uint8_t(r.get(1));h.ageMs=uint32_t(r.get(4));
        if(h.flags&FlagNative){if(!r.has(NativeBytes))return false;Native& m=h.native;
            m.attackId=uint16_t(r.get(2));m.joint=int16_t(uint16_t(r.get(2)));m.reaction=r.getF();m.conscious=r.getF();
            for(int i=0;i<3;++i){m.posCm[i]=int32_t(uint32_t(r.get(4)));}
            for(int i=0;i<3;++i){m.normal[i]=int16_t(uint16_t(r.get(2)));}
            for(int i=0;i<3;++i){m.impulse[i]=int16_t(uint16_t(r.get(2)));}
            m.impulseMag=r.getF();m.attackFlag=r.get(8);}
        if(!valid(h))return false;
        out.push_back(h);
    }
    return r.i==r.n;
}
bool readAcks(Reader r,std::vector<Ack>& out){
    if(!r.has(1))return false;
    size_t n=r.get(1);
    if(n<1||n>AcksMax||r.n-r.i!=n*AckBytes)return false;
    for(size_t k=0;k<n;++k){Ack a;a.toPlayer=r.get(8);a.key=r.get(7);a.seq=uint16_t(r.get(2));if(!valid(a))return false;out.push_back(a);}
    return true;
}
bool readSays(Reader r,std::vector<Say>& out){
    if(!r.has(1))return false;
    size_t n=r.get(1);
    if(n<1||n>SaysMax||r.n-r.i!=n*SayBytes)return false;
    for(size_t k=0;k<n;++k){Say s;s.key=r.get(7);s.condition=uint8_t(r.get(1));s.life=uint16_t(r.get(2));s.stamina=uint16_t(r.get(2));s.rev=uint8_t(r.get(1));s.engaged=uint8_t(r.get(1));
#ifdef MUTANT_ENEMYHIT_ENGAGED_LOST
        s.engaged=0;
#endif
        if(!valid(s))return false;out.push_back(s);}
    return true;
}
}
std::vector<uint8_t> encodeAct(const Payload& p,size_t budget,size_t* saysSent){
    if(saysSent)*saysSent=0;
    budget=std::min(budget,enemyanim::PayloadMax);
    if(p.hits.size()>HitsMax||p.acks.size()>AcksMax)throw std::invalid_argument("enemyact: too many hits or acks");
    for(const auto& h:p.hits)if(!valid(h))throw std::invalid_argument("enemyact: invalid hit");
    for(const auto& a:p.acks)if(!valid(a))throw std::invalid_argument("enemyact: invalid ack");
    for(const auto& s:p.says)if(!valid(s))throw std::invalid_argument("enemyact: invalid condition");
    std::vector<uint8_t> out{Magic};
    auto section=[&](uint8_t id,const std::vector<uint8_t>& b){head(out,id,b.size());out.insert(out.end(),b.begin(),b.end());};
    if(!p.hits.empty()){
        auto b=hitsSection(p.hits);
#ifndef MUTANT_ENEMYHIT_HITS_BYTES
        if(b.size()>HitsBytesMax)throw std::invalid_argument("enemyact: too many bytes of hits");
#endif
        section(SectionHits,b);}
    if(!p.acks.empty())section(SectionAcks,acksSection(p.acks));
    if(p.able<-1||p.able>1)throw std::invalid_argument("enemyact: invalid able");
    if(p.able>=0)section(SectionAble,std::vector<uint8_t>{uint8_t(p.able)});
    if(!p.hunt.empty()){if(p.hunt.size()>HuntBytesMax)throw std::invalid_argument("enemyact: a hunt of too many bytes");section(SectionHunt,p.hunt);}
    if(out.size()>budget)throw std::invalid_argument("enemyact: hits and acks exceed the budget");
    size_t n=0;
    if(!p.says.empty()&&budget>=out.size()+SectionHead+1){
        n=std::min({p.says.size(),SaysMax,(budget-out.size()-SectionHead-1)/SayBytes});
        if(n)section(SectionConditions,saysSection(p.says,n));
    }
    if(saysSent)*saysSent=n;
    if(!p.btStates.empty()){
#ifndef MUTANT_BT_ACT_BUDGET
        if(out.size()+SectionHead+p.btStates.size()<=budget&&p.btStates.size()<=0xffff)section(SectionBtStates,p.btStates);
#else
        section(SectionBtStates,p.btStates);
#endif
    }
    if(!p.anim.empty()){
#ifndef MUTANT_ENEMYHIT_BUDGET
        size_t left=budget>out.size()+SectionHead?budget-out.size()-SectionHead:0;
#else
        size_t left=budget;   // the mutant: the animation gets the whole budget
#endif
        auto a=left?enemyanim::encode(p.anim,left):std::vector<uint8_t>{};
        if(!a.empty())section(SectionAnim,a);
    }
    if(!p.poses.empty()){
#ifndef MUTANT_ENEMYHIT_POSES_BUDGET
        if(out.size()+SectionHead+p.poses.size()<=budget&&p.poses.size()<=0xffff)section(SectionPoses,p.poses);
#else
        section(SectionPoses,p.poses);   // the mutant: no budget
#endif
    }
    if(out.size()==1)return {};
    return out;
}
size_t poseRoom(const Payload& p,size_t budget){
    Payload q=p;q.poses.clear();
    budget=std::min(budget,enemyanim::PayloadMax);
    size_t used=0;
    try{auto b=encodeAct(q,budget);used=b.empty()?1:b.size();}catch(const std::invalid_argument&){return 0;}
    return budget>used+SectionHead?std::min<size_t>(budget-used-SectionHead,0xffff):0;
}
size_t btStateRoom(const Payload& p,size_t budget){
    Payload q=p;q.btStates.clear();q.anim.clear();q.poses.clear();
    budget=std::min(budget,enemyanim::PayloadMax);
    try{auto b=encodeAct(q,budget);const size_t used=b.empty()?1:b.size();
        return budget>used+SectionHead?budget-used-SectionHead:0;
    }catch(const std::invalid_argument&){return 0;}
}
std::optional<Payload> decodeAct(const uint8_t* d,size_t n){
    if(n==0)return std::nullopt;
    Payload out;
    if(d[0]<0x40){
#ifndef MUTANT_ENEMYHIT_LEGACY
        auto a=enemyanim::decode(d,n);
        if(!a)return std::nullopt;
        out.anim=std::move(*a);
        return out;
#else
        return std::nullopt;   // the mutant: a legacy payload is not understood
#endif
    }
    if(d[0]!=Magic)return std::nullopt;
    Reader r{d,n,1};
    bool got[SectionHunt+1]={};
    while(r.i<r.n){
        if(!r.has(SectionHead))return std::nullopt;
        uint8_t id=uint8_t(r.get(1));size_t len=size_t(r.get(2));
        if(!r.has(len))return std::nullopt;
        Reader body{d+r.i,len,0};r.i+=len;
        if(id>=1&&id<=SectionHunt){
#ifndef MUTANT_BT_ACT_DUPLICATE
            if(got[id])return std::nullopt;
#endif
            got[id]=true;}
        bool ok=true;
        switch(id){
        case SectionAnim:{auto a=len?enemyanim::decode(body.p,len):std::nullopt;if(a)out.anim=std::move(*a);else ok=false;break;}
        case SectionHits:ok=readHits(body,out.hits);break;
        case SectionAcks:ok=readAcks(body,out.acks);break;
        case SectionConditions:ok=readSays(body,out.says);break;
        case SectionPoses:ok=len>0;if(ok)out.poses.assign(body.p,body.p+len);break;
        case SectionBtStates:ok=len>0;if(ok)out.btStates.assign(body.p,body.p+len);break;
        case SectionHunt:ok=len>0&&len<=HuntBytesMax;if(ok)out.hunt.assign(body.p,body.p+len);break;
        case SectionAble:
#ifndef MUTANT_ENEMYHIT_ABLE_RANGE
            ok=len==1&&body.p[0]<=1;
#else
            ok=len==1;
#endif
            if(ok){out.able=int8_t(body.p[0]);}
            break;
        default:
#ifndef MUTANT_ENEMYHIT_UNKNOWN
            break;   // a section of a later version: skipped
#else
            ok=false;
#endif
        }
        if(!ok)return std::nullopt;
    }
    return out;
}
}
namespace mod::enemyhit {
std::optional<uint16_t> Sender::add(const Hit& in,uint64_t now){
    if(!valid(in)){++c_.rejected;return std::nullopt;}
    for(auto it=q_.rbegin();it!=q_.rend();++it){
        Entry& e=*it;
#ifndef MUTANT_ENEMYHIT_MERGE_KIND
        bool sameKind=e.hit.kind==in.kind;
#else
        bool sameKind=true;
#endif
#ifndef MUTANT_ENEMYHIT_MERGE_SENT
        bool unsent=!e.sent;
#else
        bool unsent=true;
#endif
#ifndef MUTANT_ENEMYHIT_MERGE_THREAT
        bool sameThreat=(e.hit.flags&FlagThreatOnly)==(in.flags&FlagThreatOnly);
#else
        bool sameThreat=true;
#endif
#ifndef MUTANT_ENEMYHIT_MERGE_NATIVE
        bool plain=!((e.hit.flags|in.flags)&FlagNative);   // a native record is one blow: never added to another
#else
        bool plain=true;
#endif
        if(e.hit.key==in.key&&sameKind&&sameThreat&&unsent&&plain&&now>=e.addedAt&&now-e.addedAt<=MergeMs){
            e.hit.life=std::min(LifeMax,e.hit.life+in.life);e.hit.stamina=std::min(LifeMax,e.hit.stamina+in.stamina);
            e.hit.flags|=in.flags;e.hit.condition=in.condition;e.hit.direction=in.direction;
            ++c_.merged;return e.hit.seq;
        }
    }
    Entry e;e.hit=in;e.hit.seq=next_++;e.addedAt=now;
    q_.push_back(e);++c_.added;
    if(q_.size()>PendingMax){q_.pop_front();++c_.dropped;}
    return e.hit.seq;
}
std::vector<Hit> Sender::pending(uint64_t now){
#ifndef MUTANT_ENEMYHIT_NO_EXPIRE
    for(size_t i=0;i<q_.size();){
        if(now>=q_[i].addedAt&&now-q_[i].addedAt>=ExpireMs){q_.erase(q_.begin()+long(i));++c_.expired;}else ++i;
    }
#endif
#ifndef MUTANT_ENEMYHIT_THREAT_FOREVER
    for(size_t i=0;i<q_.size();){   // a threat-only hit is not acked: gone after its last send
        if((q_[i].hit.flags&FlagThreatOnly)&&q_[i].sends>=ThreatSends){q_.erase(q_.begin()+long(i));++c_.acked;}else ++i;
    }
#endif
    std::vector<Hit> out;size_t bytes=1;
    for(auto& e:q_){
        if(out.size()>=HitsMax)break;
#if defined(MUTANT_ENEMYHIT_NO_RESEND)
        bool due=!e.sent;
#elif defined(MUTANT_ENEMYHIT_RESEND_EARLY)
        bool due=true;
#else
        bool due=!e.sent||now<e.sentAt||now-e.sentAt>=ResendMs;
#endif
        if(!due)continue;
#ifndef MUTANT_ENEMYHIT_PENDING_BYTES
        if(bytes+wireBytes(e.hit)>HitsBytesMax)break;   // the rest waits for the next payload (oldest first)
#endif
        bytes+=wireBytes(e.hit);
        e.sent=true;e.sentAt=now;++e.sends;
        Hit h=e.hit;uint64_t age=(now>=e.addedAt?now-e.addedAt:0)+h.ageMs;h.ageMs=uint32_t(std::min<uint64_t>(age,AgeMax));
        out.push_back(h);++c_.sent;
    }
    return out;
}
bool Sender::ack(uint64_t from,uint64_t key,uint16_t seq,const std::function<bool(uint64_t,uint64_t)>& authority){
#ifndef MUTANT_ENEMYHIT_ACK_ANY_SOURCE
    if(!authority||!authority(from,key))return false;
#else
    (void)from;(void)authority;
#endif
#ifdef MUTANT_ENEMYHIT_NO_ACK
    (void)key;(void)seq;return false;
#else
    for(auto it=q_.begin();it!=q_.end();++it)if(it->hit.key==key&&it->hit.seq==seq){q_.erase(it);++c_.acked;return true;}
    return false;
#endif
}
bool Sender::inFlight(uint64_t key) const {for(const auto& e:q_)if(e.hit.key==key)return true;return false;}
bool Receiver::seen(const Peer& p,uint16_t seq) const {
#ifndef MUTANT_ENEMYHIT_SEQ_ORDER
    return p.seen.count(seq)!=0;
#else
    return !p.order.empty()&&seq<=*std::max_element(p.order.begin(),p.order.end());   // the mutant: plain order, wrong across a wrap
#endif
}
void Receiver::remember(Peer& p,uint16_t seq){
    if(p.seen.insert(seq).second)p.order.push_back(seq);
    while(p.order.size()>SeenMax){p.seen.erase(p.order.front());p.order.pop_front();}
}
void Receiver::owe(const Ack& a,uint64_t now){
    for(auto& o:owed_)if(o.ack==a){o.at=now;return;}
    owed_.push_back({a,now});
}
void Receiver::prune(uint64_t now,uint64_t keep){
#ifndef MUTANT_ENEMYHIT_NO_FORGET
    for(auto it=peers_.begin();it!=peers_.end();){
        if(it->first!=keep&&now>=it->second.last&&now-it->second.last>=ForgetMs){it=peers_.erase(it);++c_.forgotten;}else ++it;
    }
#endif
#ifndef MUTANT_ENEMYHIT_PEERS_UNBOUNDED
    while(peers_.size()>PeersMax){auto old=peers_.end();
        for(auto it=peers_.begin();it!=peers_.end();++it)if(it->first!=keep&&(old==peers_.end()||it->second.last<old->second.last))old=it;
        if(old==peers_.end())break;
        peers_.erase(old);++c_.forgotten;}
#endif
}
void Receiver::observe(uint64_t key,bool mine,uint64_t now){
    const auto it=wasMine_.find(key);
    if(it!=wasMine_.end()&&!it->second&&mine)gained(key,now);
    wasMine_[key]=mine;
}
bool Receiver::acknowledged(uint64_t sender,uint64_t key,uint16_t seq) const {
#ifndef MUTANT_ENEMYHIT_NO_RECHECK
    return elsewhere_.count({sender,key,seq})!=0;
#else
    (void)sender;(void)key;(void)seq;return false;
#endif
}
std::vector<Applied> Receiver::take(uint64_t from,const std::vector<Hit>& hits,const std::function<bool(uint64_t)>& isMine,uint64_t now,const std::function<bool(const Hit&)>& admit){
    std::vector<Applied> out;
    Peer& p=peers_[from];p.last=now;prune(now,from);
    for(const auto& h:hits){
        ++c_.taken;
        if(!valid(h))continue;
#ifndef MUTANT_ENEMYHIT_NO_OBSERVE
        observe(h.key,isMine(h.key),now);   // a member that just became ours settles before this hit is judged
#endif
#ifndef MUTANT_ENEMYHIT_THREAT_APPLIED
        if(h.flags&FlagThreatOnly){++c_.threatOnly;continue;}   // threat only: counted by witness(), never applied or acked
#endif
#ifndef MUTANT_ENEMYHIT_NO_DEDUPE
        if(seen(p,h.seq)){
            ++c_.duplicates;
#ifndef MUTANT_ENEMYHIT_NO_REACK
            owe({from,h.key,h.seq},now);
#endif
            continue;
        }
#endif
#ifndef MUTANT_ENEMYHIT_ACK_NOT_MINE
        if(!isMine(h.key)){++c_.notMine;continue;}
#else
        if(!isMine(h.key)){++c_.notMine;remember(p,h.seq);owe({from,h.key,h.seq},now);continue;}
#endif
#ifndef MUTANT_ENEMYHIT_NO_SETTLE
        auto g=gained_.find(h.key);
        if(g!=gained_.end()){
            if(now<g->second+SettleMs){++c_.settling;continue;}
            gained_.erase(g);
        }
#endif
#ifndef MUTANT_ENEMYHIT_NO_ADMIT
        if(admit&&!admit(h))continue;
#endif
        remember(p,h.seq);owe({from,h.key,h.seq},now);
        out.push_back({from,h});++c_.applied;
    }
    return out;
}
std::vector<Applied> Receiver::witness(uint64_t from,const std::vector<Hit>& hits,uint64_t now){
    std::vector<Applied> out;
    for(auto it=witnessed_.begin();it!=witnessed_.end();){
        if(it->first!=from&&now>=it->second.last&&now-it->second.last>=ForgetMs)it=witnessed_.erase(it);else ++it;
    }
    Peer& p=witnessed_[from];p.last=now;
    for(const auto& h:hits){
        if(!valid(h))continue;
#ifndef MUTANT_ENEMYHIT_WITNESS_TWICE
        if(seen(p,h.seq))continue;
#endif
        remember(p,h.seq);out.push_back({from,h});++c_.witnessed;
    }
    return out;
}
std::vector<Ack> Receiver::acks(uint64_t now){
    std::vector<Owed> live;
    for(const auto& o:owed_)
#ifndef MUTANT_ENEMYHIT_ACK_ONCE
        if(now>=o.at&&now-o.at<AckKeepMs)live.push_back(o);
#else
        if(!o.sent)live.push_back(o);   // the mutant: an ack is sent once
#endif
    std::stable_sort(live.begin(),live.end(),[](const Owed& a,const Owed& b){return a.at>b.at;});
    owed_=live;
    std::vector<Ack> out;
    for(const auto& o:live){if(out.size()>=AcksMax)break;out.push_back(o.ack);}
#ifdef MUTANT_ENEMYHIT_ACK_ONCE
    for(auto& o:owed_)o.sent=true;
#endif
    return out;
}
void Receiver::heard(uint64_t from,const std::vector<Ack>& acks,const std::function<bool(uint64_t,uint64_t)>& authority,const std::function<bool(uint64_t)>& player,uint64_t now){
#ifdef MUTANT_ENEMYHIT_NO_HEARD
    (void)from;(void)acks;(void)authority;(void)player;(void)now;
#else
    prune(now,from);
    for(const auto& a:acks){if(!valid(a))continue;
#ifndef MUTANT_ENEMYHIT_HEARD_ANY_SOURCE
        if(!authority||!authority(from,a.key))continue;   // only the member's authority says a hit was applied
#endif
#ifndef MUTANT_ENEMYHIT_HEARD_ANY_TARGET
        if(!player||!player(a.toPlayer))continue;
#endif
        Peer& p=peers_[a.toPlayer];p.last=now;remember(p,a.seq);
        const auto t=std::make_tuple(a.toPlayer,a.key,a.seq);
        if(elsewhere_.insert(t).second){elsewhereOrder_.push_back(t);while(elsewhereOrder_.size()>ElsewhereMax){elsewhere_.erase(elsewhereOrder_.front());elsewhereOrder_.pop_front();}}
        prune(now,from);}
#endif
}
void Receiver::gained(uint64_t key,uint64_t now){gained_[key]=now;}
void Speaker::set(uint64_t key,uint8_t condition,uint16_t life,uint16_t stamina){
    life=std::min<uint16_t>(life,1000);stamina=std::min<uint16_t>(stamina,1000);
    auto it=m_.find(key);
    if(it==m_.end()){Entry e;e.say={key,condition,life,stamina,0};m_[key]=e;return;}
    Say& s=it->second.say;
    if(s.condition!=condition||s.life!=life||s.stamina!=stamina){s.condition=condition;s.life=life;s.stamina=stamina;++s.rev;it->second.dirty=true;}
}
void Speaker::engaged(uint64_t key,uint8_t engaged){
    engaged=std::min(engaged,EngagedMax);
    auto it=m_.find(key);
    if(it==m_.end()){Entry e;e.say={key,enemies::Up,1000,1000,0,engaged};m_[key]=e;return;}
    Say& s=it->second.say;
    if(s.engaged!=engaged){s.engaged=engaged;
#ifndef MUTANT_ENEMYHIT_ENGAGED_REV
        ++s.rev;
#endif
        it->second.dirty=true;}
}
void Speaker::forget(uint64_t key){m_.erase(key);}
std::vector<Say> Speaker::due(uint64_t now,size_t max){
    std::vector<Entry*> v;
    for(auto& kv:m_){
        Entry& e=kv.second;
#ifndef MUTANT_ENEMYHIT_SAY_ONLY_CHANGES
        bool d=e.dirty||now<e.saidAt||now-e.saidAt>=SayEveryMs;
#else
        bool d=e.dirty;
#endif
        if(d)v.push_back(&e);
    }
    std::stable_sort(v.begin(),v.end(),[](const Entry* a,const Entry* b){return a->dirty!=b->dirty?a->dirty:a->saidAt<b->saidAt;});
    std::vector<Say> out;
    for(Entry* e:v){if(out.size()>=std::min(max,SaysMax))break;out.push_back(e->say);e->saidAt=now;e->dirty=false;}
    return out;
}
Action wanted(uint8_t local,uint8_t heard){
    Action a;
    if(heard==enemies::Up){
#ifndef MUTANT_ENEMYHIT_UP_DEAD
        if(local!=enemies::Up&&local!=enemies::Dead)a.kind=Action::Up;
#else
        if(local!=enemies::Up)a.kind=Action::Up;
#endif
        return a;
    }
    if(local==enemies::Dead)return a;
    if(local==enemies::Up||heard==enemies::Dead){a.kind=Action::Down;a.down=heard;}
    return a;
}
void Conditions::hear(uint64_t from,const std::vector<Say>& says,const std::function<uint64_t(uint64_t)>& authorityOf,uint64_t now){
    for(const auto& s:says){
        if(!valid(s))continue;
#ifndef MUTANT_ENEMYHIT_ANY_AUTHORITY
        if(authorityOf(s.key)!=from)continue;
#endif
        auto it=m_.find(s.key);
        if(it==m_.end()||it->second.h.from!=from){Entry e;e.h={from,s,now};m_[s.key]=e;continue;}
        Entry& e=it->second;
        uint8_t d=uint8_t(s.rev-e.h.say.rev);
#ifndef MUTANT_ENEMYHIT_REV_PLAIN
        bool newer=d!=0&&d<128;
#else
        bool newer=s.rev>e.h.say.rev;
#endif
        if(newer){e.h.say=s;e.h.at=now;}
        else if(d==0)e.h.at=now;
    }
}
std::optional<Heard> Conditions::latest(uint64_t key,uint64_t now) const {
    auto it=m_.find(key);
    if(it==m_.end()||now<it->second.h.at||now-it->second.h.at>HeardMaxAgeMs)return std::nullopt;
    return it->second.h;
}
std::optional<Heard> Conditions::lastWord(uint64_t key,uint64_t now) const {
    auto it=m_.find(key);
#ifndef MUTANT_ENEMYHIT_LAST_WORD_GATED
    constexpr uint64_t maxAge=LastWordMaxMs;
#else
    constexpr uint64_t maxAge=HeardMaxAgeMs;   // the mutant: the word expires as latest() does, just before the hand-over
#endif
#ifndef MUTANT_ENEMYHIT_LAST_WORD_FOREVER
    if(it==m_.end()||now<it->second.h.at||now-it->second.h.at>maxAge)return std::nullopt;
#else
    if(it==m_.end())return std::nullopt;
#endif
    return it->second.h;
}
Action Conditions::decide(uint64_t key,uint8_t local,uint64_t now,bool hitsInFlight){
    auto it=m_.find(key);
    if(it==m_.end())return {};
    Entry& e=it->second;
    if(now<e.h.at||now-e.h.at>HeardMaxAgeMs){e.differs=false;return {};}
    Action w=wanted(local,e.h.say.condition);
#ifndef MUTANT_ENEMYHIT_IN_FLIGHT
    if(hitsInFlight&&w.kind==Action::Up)w.kind=Action::None;
#else
    (void)hitsInFlight;
#endif
    if(w.kind==Action::None){e.differs=false;return {};}
    if(!e.differs||e.differsFor!=e.h.say.condition){e.differs=true;e.differsFor=e.h.say.condition;e.since=now;}
#ifndef MUTANT_ENEMYHIT_NO_GRACE
    if(now-e.since<GraceMs)return {};
#endif
    return w;
}
void Conditions::forget(uint64_t key){m_.erase(key);}
}
namespace mod::enemyhit {
const char* conditionName(uint8_t c){
    switch(c){case enemies::Up:return "up";case enemies::Knocked:return "knocked";case enemies::Fainted:return "fainted";case enemies::Asleep:return "asleep";case enemies::Dead:return "dead";}
    return "?";
}
std::optional<Ask> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string x;in>>x;)w.push_back(x);
    if(stamp.empty()||w.size()<9||w.front()!="enemyhit"||w.back()!=stamp)return std::nullopt;
    w.pop_back();
    auto num=[](const std::string& s,uint64_t max)->std::optional<uint64_t>{if(s.empty()||s.size()>10)return std::nullopt;uint64_t v=0;
        for(char ch:s){if(ch<'0'||ch>'9')return std::nullopt;v=v*10+uint64_t(ch-'0');}return v<=max?std::optional<uint64_t>(v):std::nullopt;};
    auto amountOf=[](const std::string& s)->std::optional<float>{
        if(s.empty()||s.size()>12)return std::nullopt;char* end=nullptr;const double v=std::strtod(s.c_str(),&end);
        if(*end||!std::isfinite(v)||v<0||v>LifeMax)return std::nullopt;return float(v);};
    Ask a;
    if(w.size()>=10&&w[w.size()-2]=="attack"){   // `attack HEX`: the blow carries the game's own record of that attack id
        const std::string& x=w.back();if(x.empty()||x.size()>5)return std::nullopt;uint32_t v=0;
        for(char ch:x){int d=ch>='0'&&ch<='9'?ch-'0':ch>='a'&&ch<='f'?ch-'a'+10:ch>='A'&&ch<='F'?ch-'A'+10:-1;if(d<0)return std::nullopt;v=v*16+uint32_t(d);}
        if(v==0||v>0xffff)return std::nullopt;
        a.attack=int32_t(v);w.pop_back();w.pop_back();}
    if(w.size()!=8&&w.size()!=9)return std::nullopt;
    if(w[1]!="tag"||w[3]!="member")return std::nullopt;
    #ifndef MUTANT_ENEMYHIT_PARSE_RANGE
    auto tag=num(w[2],0xffffff),member=num(w[4],255),kind=num(w[7],255);
#else
    auto tag=num(w[2],0xffffff),member=num(w[4],0xffffff),kind=num(w[7],0xffffff);
#endif
    auto life=amountOf(w[5]),stamina=amountOf(w[6]);
    if(!tag||!member||!kind||!life||!stamina)return std::nullopt;
    a.tag=uint32_t(*tag);a.member=unsigned(*member);a.kind=uint8_t(*kind);a.life=*life;a.stamina=*stamina;
    if(w.size()==9){
        static const std::pair<const char*,uint8_t> names[]={{"up",enemies::Up},{"knocked",enemies::Knocked},{"fainted",enemies::Fainted},{"asleep",enemies::Asleep},{"dead",enemies::Dead}};
        bool found=false;for(const auto& [n,v]:names)if(w[8]==n){a.condition=v;found=true;}
        if(!found)return std::nullopt;}
    return a;
}
}
namespace mod::enemyhit {
std::optional<Hit> detect(Seen& s,uint64_t key,float life,float stamina,uint8_t condition){
    if(!std::isfinite(life)||!std::isfinite(stamina)||!conditionOk(condition))return std::nullopt;
    if(!s.primed){s={true,life,stamina,condition};return std::nullopt;}
    const float dl=std::min(LifeMax,std::max(0.f,s.life-life)),ds=std::min(LifeMax,std::max(0.f,s.stamina-stamina));
#ifndef MUTANT_ENEMYHIT_DETECT_DOWN
    const bool down=s.condition==enemies::Up&&condition!=enemies::Up;
#else
    const bool down=false;   // the mutant: a MULE that went down without losing life is no hit
#endif
#ifndef MUTANT_ENEMYHIT_DETECT_NOISE
    const bool dropped=dl>DropMin||ds>DropMin;
#else
    const bool dropped=dl>0||ds>0;
#endif
    s.life=life;s.stamina=stamina;s.condition=condition;
    if(!dropped&&!down)return std::nullopt;
    Hit h;h.key=key;h.life=dl;h.stamina=ds;h.condition=condition;
    return h;
}
Plan plan(float life,float stamina,const Hit& h){
    Plan p;p.life=life;p.stamina=stamina;
    auto lower=[](float cur,float by){
#ifndef MUTANT_ENEMYHIT_PLAN_RAISE
        const float floor=std::min(cur,Epsilon);   // never raised, never below Epsilon unless it was
        return std::max(floor,cur-by);
#else
        return std::max(Epsilon,cur-by);
#endif
    };
    const bool lifeOut=h.life>0&&life-h.life<=0,staminaOut=h.stamina>0&&stamina-h.stamina<=0;
    p.life=lower(life,h.life);p.stamina=lower(stamina,h.stamina);
    const bool down=h.condition!=enemies::Up;
    p.defeat=down||lifeOut||staminaOut;
    p.kind=down?h.condition:lifeOut?enemies::Dead:enemies::Knocked;
    return p;
}
uint16_t permille(float value,float full){
    if(!(full>0)||!std::isfinite(value))return 1000;
    return uint16_t(std::lround(std::max(0.f,std::min(1.f,value/full))*1000));
}
Carry carried(float life,float full,float stamina,float fullStamina,const Say& said){
    Carry c;c.life=life;c.stamina=stamina;
    auto to=[](float cur,float fullAmount,uint16_t per){
        if(!(fullAmount>0)||!std::isfinite(cur)||!std::isfinite(fullAmount))return cur;
        const float want=float(std::min<uint16_t>(per,1000))/1000.f*fullAmount;
#ifndef MUTANT_ENEMYHIT_CARRY_RAISE
        return std::min(cur,std::max(want,std::min(cur,Epsilon)));   // never raised, never below Epsilon unless it was
#else
        return std::max(want,Epsilon);   // the mutant: the old authority's word raises a copy that stood lower
#endif
    };
    c.life=to(life,full,said.life);c.stamina=to(stamina,fullStamina,said.stamina);
    c.changed=c.life!=life||c.stamina!=stamina;
    return c;
}
}
namespace mod::enemyhit {
Follow follow(const Say& said,uint8_t localCondition,float life,float full,float stamina,float fullStamina){
    Follow f;f.life=life;f.stamina=stamina;
    if(!std::isfinite(life)||!std::isfinite(stamina)||!std::isfinite(full)||!std::isfinite(fullStamina)||!(full>FollowFloor)||!(fullStamina>FollowFloor))return f;
#ifndef MUTANT_ENEMYHIT_FOLLOW_DOWN
    if(localCondition!=enemies::Up||said.condition!=enemies::Up)return f;   // down, asleep or dead: the condition's
#else
    (void)localCondition;
#endif
#ifndef MUTANT_ENEMYHIT_FOLLOW_FLOOR
    if(said.life==0||said.stamina==0)return f;   // the authority's pool is at the floor: a defeat the condition says
#endif
    auto to=[](float cur,float fullAmount,uint16_t per){
        const float want=float(std::min<uint16_t>(per,1000))/1000.f*fullAmount;
#ifndef MUTANT_ENEMYHIT_FOLLOW_CLAMP
        const float t=std::min(fullAmount,std::max(FollowFloor,want));
#else
        const float t=want;   // the mutant: no clamp, a word of 0 writes 0 (the game takes it as a defeat)
#endif
#ifndef MUTANT_ENEMYHIT_FOLLOW_TOLERANCE
        return std::fabs(cur-t)<=FollowTolerance?cur:t;
#else
        return t;
#endif
    };
    f.life=to(life,full,said.life);f.stamina=to(stamina,fullStamina,said.stamina);
    f.write=f.life!=life||f.stamina!=stamina;
    return f;
}
void FollowPin::note(bool took){
    if(off_)return;
#ifndef MUTANT_ENEMYHIT_FOLLOW_PIN
    if(took){stuck_=0;return;}
    if(++stuck_>=FollowStuckMax)off_=true;
#else
    (void)took;
#endif
}
const char* name(Refused r){
    switch(r){case Refused::None:return "ok";case Refused::Stranger:return "an unknown player";case Refused::Far:return "too far from the member";case Refused::Unplaced:return "no known place and not near";
        case Refused::Amount:return "an amount out of range";case Refused::Down:return "a down condition without a blow";case Refused::Rate:return "too many hits a second";}
    return "?";}
Refused Admission::screen(const Hit& h,const Origin& o) const {
#ifndef MUTANT_ENEMYHIT_ADMIT_STRANGER
    if(!o.known)return Refused::Stranger;
#endif
    if(o.placeKnown){
#ifndef MUTANT_ENEMYHIT_ADMIT_FAR
        if(!(o.metres<=ReachM))return Refused::Far;
#endif
    }else{
#ifndef MUTANT_ENEMYHIT_ADMIT_UNPLACED
        if(!o.nearby)return Refused::Unplaced;
#endif
    }
#ifndef MUTANT_ENEMYHIT_ADMIT_AMOUNT
    if(!std::isfinite(h.life)||!std::isfinite(h.stamina)||h.life>AmountCap||h.stamina>AmountCap)return Refused::Amount;
#endif
    return Refused::None;}
Refused Admission::admit(uint64_t from,const Hit& h,const Origin& o,uint64_t now){
    Refused r=screen(h,o);
#ifndef MUTANT_ENEMYHIT_ADMIT_DOWN
    if(r==Refused::None&&h.condition!=enemies::Up&&!(h.life>0||h.stamina>0||(h.flags&FlagNative)))r=Refused::Down;   // defeat comes with a blow
#endif
    if(r==Refused::None){
        auto& t=times_[from];
        while(!t.empty()&&(now<t.front()||now-t.front()>=1000))t.pop_front();
#ifndef MUTANT_ENEMYHIT_ADMIT_RATE
        if(t.size()>=PerSecondMax)r=Refused::Rate;else
#endif
        t.push_back(now);
        for(auto it=times_.begin();it!=times_.end()&&times_.size()>PeersMax;){if(it->first!=from&&(it->second.empty()||now<it->second.back()||now-it->second.back()>=1000))it=times_.erase(it);else ++it;}}
    switch(r){case Refused::None:++c_.admitted;break;case Refused::Stranger:++c_.stranger;break;case Refused::Far:++c_.distant;break;case Refused::Unplaced:++c_.unplaced;break;
        case Refused::Amount:++c_.amount;break;case Refused::Down:++c_.down;break;case Refused::Rate:++c_.rate;break;}
    return r;}
}
