#include "enemypose.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
namespace mod::enemypose {
namespace {
constexpr uint8_t Never=255;
constexpr double Rad2Deg=57.29577951308232;
constexpr float Sqrt1_2=0.70710678118f;
constexpr float HipsStep=0.0005f,HipsWire=32767*HipsStep;   // what 3 x i16 reach
bool unitQ(const Quat& q){
    double n=0;
    for(float c:q){if(!std::isfinite(c))return false;n+=double(c)*c;}
    return std::fabs(n-1)<=0.02;
}
bool finite3(const Vec3f& v,float max){for(float c:v)if(!std::isfinite(c)||std::fabs(c)>max)return false;return true;}
Quat normalised(const Quat& q){
    double n=std::sqrt(double(q[0])*q[0]+double(q[1])*q[1]+double(q[2])*q[2]+double(q[3])*q[3]);
    if(!(n>1e-9))return {0,0,0,1};
    return {float(q[0]/n),float(q[1]/n),float(q[2]/n),float(q[3]/n)};
}
double dot(const Quat& a,const Quat& b){return double(a[0])*b[0]+double(a[1])*b[1]+double(a[2])*b[2]+double(a[3])*b[3];}
// a rotation between two unit quaternions, u in 0..1 inside and beyond 1 past b; the short way round
Quat slerp(const Quat& a,Quat b,double u){
    double d=dot(a,b);
#ifndef MUTANT_ENEMYPOSE_SLERP_LONG
    if(d<0){for(auto& c:b)c=-c;d=-d;}
#endif
    double ka,kb;
    if(d>0.9995){ka=1-u;kb=u;}
    else{
        double th=std::acos(std::min(1.0,d)),s=std::sin(th);
        ka=std::sin((1-u)*th)/s;kb=std::sin(u*th)/s;
    }
    Quat r;
    for(int i=0;i<4;++i)r[i]=float(ka*a[i]+kb*b[i]);
    return normalised(r);
}
void put(std::vector<uint8_t>& o,uint64_t v,int n){for(int i=0;i<n;++i)o.push_back(uint8_t(v>>(8*i)));}
int16_t quantHips(float h){
    long v=std::lround(double(h)/HipsStep);
    return int16_t(std::max(-32767L,std::min(32767L,v)));
}
struct Reader {
    const uint8_t* p;size_t n,i=0;
    bool has(size_t k)const{return n-i>=k;}
    uint64_t get(int k){uint64_t v=0;for(int j=0;j<k;++j)v|=uint64_t(p[i++])<<(8*j);return v;}
};
}
uint64_t partKey(uint64_t key,unsigned part){
    if(part==0)return key;
#ifndef MUTANT_ENEMYPOSE_PART_SAME_KEY
    uint64_t x=key*0x9E3779B97F4A7C15ull+uint64_t(part)*0xD1B54A32D192ED03ull;
    x^=x>>29;x*=0xBF58476D1CE4E5B9ull;x^=x>>32;x&=KeyMax;return x?x:1;
#else
    return key;
#endif
}
uint32_t partLayout(uint32_t layout,unsigned part){return part==0?layout:layout^(0x9E3779B9u*part);}
std::optional<Pose> partOf(uint64_t key,uint32_t layout,const std::vector<Quat>& whole,const Vec3f& hips,uint8_t hipsJoint,uint32_t t,unsigned part){
    if(whole.empty()||whole.size()>JointsMax||part>=partsOf(whole.size())||hipsJoint>=whole.size())return std::nullopt;   // (hipsJoint, a u8, is always within part 0)
    Pose p;p.key=partKey(key,part);p.layout=partLayout(layout,part);p.t=t;p.hips=hips;
    const size_t from=size_t(part)*EntryJointsMax,to=std::min(whole.size(),from+EntryJointsMax);
    p.joints=uint16_t(to-from);p.q.assign(whole.begin()+std::ptrdiff_t(from),whole.begin()+std::ptrdiff_t(to));
    p.hipsJoint=part==0?hipsJoint:0;
    if(!valid(p))return std::nullopt;
    return p;
}
bool mergePart(Snapshot& s,unsigned part,const std::vector<Quat>& q,const std::vector<bool>& known){
#ifndef MUTANT_ENEMYPOSE_PART_AT_ZERO
    const size_t from=size_t(part)*EntryJointsMax;
#else
    const size_t from=0;
#endif
    if(s.joints>JointsMax||q.size()!=known.size()||from+q.size()>s.joints||q.size()>EntryJointsMax)return false;
    for(size_t j=0;j<q.size();++j)if(known[j]&&from+j>0)s.set(unsigned(from+j),q[j]);
    return true;
}
bool valid(const Pose& p){
    if(p.key==0||p.key>KeyMax||p.joints<1||p.joints>EntryJointsMax||p.q.size()!=p.joints||p.hipsJoint>=p.joints)return false;
    if(!finite3(p.hips,HipsMax))return false;
    for(const auto& q:p.q)if(!unitQ(q))return false;
    return true;
}
double angleDeg(const Quat& a,const Quat& b){
    // the chord between the two points of the unit sphere (the nearer of b and -b): exact for small angles too
    double sgn=dot(a,b)<0?-1:1,n=0;
    for(int i=0;i<4;++i){double d=double(a[i])-sgn*double(b[i]);n+=d*d;}
    return 4*std::asin(std::min(1.0,std::sqrt(n)/2))*Rad2Deg;
}
uint32_t pack(const Quat& in){
    Quat q=normalised(in);
    int big=0;
#ifndef MUTANT_ENEMYPOSE_NO_LARGEST
    for(int i=1;i<4;++i)if(std::fabs(q[i])>std::fabs(q[big]))big=i;
#endif
#ifndef MUTANT_ENEMYPOSE_NO_SIGN
    float sign=q[big]<0?-1.f:1.f;
#else
    float sign=1;
#endif
    uint32_t v=uint32_t(big);
    for(int i=0;i<4;++i){
        if(i==big)continue;
        float c=q[i]*sign/Sqrt1_2;   // -1..1 (a hair beyond is clamped)
        long n=std::lround((double(c)*0.5+0.5)*1023);
        n=std::max(0L,std::min(1023L,n));
        v=(v<<10)|uint32_t(n);
    }
    // the index sits in the top two bits: v is 2 + 30 bits
    return v;
}
Quat unpack(uint32_t v){
    unsigned big=v>>30;
    float c[3];
    for(int k=2;k>=0;--k){c[k]=float((double((v>>(10*(2-k)))&1023)/1023*2-1)*Sqrt1_2);}
    Quat q{};
    double sum=0;int k=0;
    for(unsigned i=0;i<4;++i){if(i==big)continue;q[i]=c[k];sum+=double(c[k])*c[k];++k;}
    q[big]=float(std::sqrt(std::max(0.0,1-sum)));
    return normalised(q);
}
size_t entryBytes(unsigned joints,unsigned set){return EntryHead+(joints+7)/8+4*size_t(set);}
std::vector<uint8_t> encodeEntries(const std::vector<Entry>& v){
    std::vector<uint8_t> o;
    for(const Entry& e:v){
        if(e.key==0||e.key>KeyMax||e.joints<1||e.joints>EntryJointsMax||e.set.size()!=e.joints||e.q.size()!=e.joints||e.hipsJoint>=e.joints||!finite3(e.hips,HipsWire))
            throw std::invalid_argument("enemypose: invalid entry");
        put(o,e.key,7);put(o,e.layout,4);o.push_back(uint8_t(e.joints-1));o.push_back(e.seq);put(o,e.tLow,2);o.push_back(e.full?1:0);
        for(float h:e.hips)put(o,uint16_t(quantHips(h)),2);
        o.push_back(e.hipsJoint);
        size_t at=o.size();
        o.insert(o.end(),(e.joints+7)/8,0);
        for(unsigned j=0;j<e.joints;++j){
            if(!e.set[j])continue;
            if(!unitQ(e.q[j]))throw std::invalid_argument("enemypose: invalid rotation");
            o[at+j/8]=uint8_t(o[at+j/8]|(1u<<(j%8)));
        }
        for(unsigned j=0;j<e.joints;++j)if(e.set[j])put(o,pack(e.q[j]),4);
    }
    return o;
}
std::optional<std::vector<Entry>> decodeEntries(const uint8_t* d,size_t n){
    if(n==0)return std::nullopt;
    Reader r{d,n,0};
    std::vector<Entry> out;
    while(r.i<r.n){
        if(!r.has(EntryHead))return std::nullopt;
        Entry e;
        e.key=r.get(7);e.layout=uint32_t(r.get(4));e.joints=uint16_t(r.get(1)+1);e.seq=uint8_t(r.get(1));e.tLow=uint16_t(r.get(2));
        unsigned flags=unsigned(r.get(1));
        bool hipsBad=false;
        for(float& h:e.hips){int16_t v=int16_t(uint16_t(r.get(2)));hipsBad|=v==INT16_MIN;h=float(v)*HipsStep;}
        e.hipsJoint=uint8_t(r.get(1));
        if(hipsBad||e.key==0||e.key>KeyMax||(flags&~1u)||e.hipsJoint>=e.joints)return std::nullopt;
        e.full=flags&1;
        size_t bm=(e.joints+7)/8;
        if(!r.has(bm))return std::nullopt;
        e.set.assign(e.joints,false);e.q.assign(e.joints,Quat{0,0,0,1});
        size_t at=r.i;r.i+=bm;
        size_t count=0;
        for(unsigned j=0;j<e.joints;++j)if(d[at+j/8]>>(j%8)&1){e.set[j]=true;++count;}
#ifndef MUTANT_ENEMYPOSE_DECODE_PAD
        if(e.joints%8&&(d[at+bm-1]>>(e.joints%8)))return std::nullopt;
#endif
        if(!r.has(4*count))return std::nullopt;
        for(unsigned j=0;j<e.joints;++j)if(e.set[j])e.q[j]=unpack(uint32_t(r.get(4)));
        out.push_back(std::move(e));
    }
    return out;
}

// ---- Encoder
bool Encoder::offer(const Pose& p,uint64_t now){
    (void)now;
    if(!valid(p))return false;
    auto it=s_.find(p.key);
    if(it==s_.end())it=s_.emplace(p.key,State{}).first;
    State& s=it->second;
    bool changed=s.pose.joints!=p.joints||s.pose.layout!=p.layout||s.sent.size()!=p.joints;
    s.pose=p;
    for(auto& q:s.pose.q)q=normalised(q);
    if(changed){
        s.everSent=false;s.sent.assign(p.joints,Quat{0,0,0,1});s.resend.assign(p.joints,Never);
    }
    return true;
}
void Encoder::setPriority(uint64_t key,float w){if(std::isfinite(w)&&w>0)prio_[key]=w;}
void Encoder::setImportance(uint32_t layout,const std::vector<uint8_t>& v){importance_[layout]=v;}
void Encoder::setIgnored(uint32_t layout,const std::vector<bool>& v){
    std::vector<uint8_t> m(v.size());
    for(size_t i=0;i<v.size();++i)m[i]=v[i]?2:0;
    importance_[layout]=m;
}
void Encoder::forget(uint64_t key){s_.erase(key);prio_.erase(key);}
uint8_t Encoder::importance(uint32_t layout,unsigned j) const {
#ifndef MUTANT_ENEMYPOSE_NO_IGNORE
    auto it=importance_.find(layout);
    if(it!=importance_.end()&&j<it->second.size())return std::min<uint8_t>(it->second[j],2);
#else
    (void)layout;(void)j;
#endif
    return 0;
}
std::vector<uint8_t> Encoder::build(size_t budget,uint64_t now,size_t* entries){
    if(entries)*entries=0;
    std::vector<Plan> plans;std::vector<double> score;
    for(auto& kv:s_){
        State& s=kv.second;const Pose& p=s.pose;
        if(p.joints==0)continue;
        Plan pl;pl.s=&s;
#ifndef MUTANT_ENEMYPOSE_NO_FULL
        pl.full=!s.everSent||(now>=s.lastFull&&now-s.lastFull>=FullMs);
#else
        pl.full=!s.everSent;
#endif
        for(unsigned j=0;j<p.joints;++j){
            uint8_t imp=importance(p.layout,j);
            if(imp>=2)continue;
#ifndef MUTANT_ENEMYPOSE_NO_DELTA
            bool due=pl.full||s.resend[j]>0||angleDeg(s.sent[j],p.q[j])>DeltaDeg;
#else
            bool due=true;
#endif
            if(due)(imp==0?pl.now:pl.room).push_back(uint16_t(j));
        }
        double dh=0;for(int i=0;i<3;++i)dh=std::max(dh,double(std::fabs(p.hips[i]-s.sentHips[i])));
        if(!pl.full&&pl.now.empty()&&pl.room.empty()&&dh<=0.002)continue;
        double w=1;
#ifndef MUTANT_ENEMYPOSE_NO_PRIORITY
        auto pr=prio_.find(kv.first);if(pr!=prio_.end())w=pr->second;
#endif
        double age=!s.everSent?1e12:double(now>=s.lastSent?now-s.lastSent:0);
#ifndef MUTANT_ENEMYPOSE_NO_ROUNDROBIN
        score.push_back((age+1)*w);
#else
        score.push_back(-double(kv.first));
#endif
        plans.push_back(std::move(pl));
    }
    std::vector<size_t> order(plans.size());
    for(size_t i=0;i<order.size();++i)order[i]=i;
    std::stable_sort(order.begin(),order.end(),[&](size_t a,size_t b){return score[a]>score[b];});
    size_t left=budget;
    std::vector<Plan*> picked;
    for(size_t i:order){
        Plan& pl=plans[i];
        size_t cost=entryBytes(pl.s->pose.joints,unsigned(pl.now.size()));
#ifndef MUTANT_ENEMYPOSE_BUDGET
        if(cost>left)continue;
#endif
        left-=std::min(left,cost);picked.push_back(&pl);
    }
    for(Plan* pl:picked){
        for(uint16_t j:pl->room){
#ifndef MUTANT_ENEMYPOSE_NO_ROOM
            if(left<4)break;
#endif
            left-=std::min<size_t>(left,4);pl->now.push_back(j);
        }
    }
    std::vector<Entry> es;
    for(Plan* pl:picked){
        State& s=*pl->s;const Pose& p=s.pose;
        Entry e;e.key=p.key;e.layout=p.layout;e.joints=p.joints;e.seq=s.seq++;e.tLow=uint16_t(p.t&0xffff);e.full=pl->full;
        e.hips=p.hips;e.hipsJoint=p.hipsJoint;e.set.assign(p.joints,false);e.q=p.q;
        for(uint16_t j:pl->now)e.set[j]=true;
        for(uint16_t j:pl->now){
            Quat sentNow=unpack(pack(p.q[j]));
            bool moved=s.resend[j]==Never||angleDeg(s.sent[j],p.q[j])>DeltaDeg;
            if(pl->full)s.resend[j]=0;
#ifndef MUTANT_ENEMYPOSE_NO_RESEND
            else if(moved)s.resend[j]=uint8_t(ResendEntries);
            else if(s.resend[j]>0)--s.resend[j];
#else
            else s.resend[j]=0;
#endif
            s.sent[j]=sentNow;
        }
        for(int i=0;i<3;++i)s.sentHips[i]=float(quantHips(p.hips[i]))*HipsStep;
        s.everSent=true;s.layoutSent=p.layout;s.jointsSent=p.joints;s.lastSent=now;
        if(pl->full)s.lastFull=now;
        es.push_back(std::move(e));
    }
    if(entries)*entries=es.size();
    if(es.empty())return {};
    return encodeEntries(es);
}

// ---- Player
bool Player::has(uint64_t key) const {auto it=k_.find(key);return it!=k_.end()&&!it->second.h.empty();}
void Player::forget(uint64_t key){k_.erase(key);}
void Player::hear(uint64_t from,const std::vector<Entry>& es,uint64_t now){
    for(const Entry& e:es){
        if(e.key==0||e.key>KeyMax||e.joints<1||e.joints>EntryJointsMax||e.set.size()!=e.joints||e.q.size()!=e.joints||e.hipsJoint>=e.joints)continue;
        auto it=k_.find(e.key);
        bool fresh=it==k_.end();
        if(!fresh){
            Key& k=it->second;
#ifndef MUTANT_ENEMYPOSE_NO_AUTHORITY
            bool restart=k.from!=from||(now>=k.heardAt&&int64_t(now-k.heardAt)>ForgetMs);
#else
            bool restart=false;
#endif
            if(!restart&&(k.layout!=e.layout||k.joints!=e.joints)&&e.full)restart=true;
            if(restart&&!e.full){   // another sender's difference means nothing before its full entry; a silent key is gone
                if(k.from==from)k_.erase(it);
                ++c_.noFull;continue;
            }
            if(restart){k_.erase(it);fresh=true;++c_.restarted;}
        }
        if(fresh){
#ifndef MUTANT_ENEMYPOSE_NO_FULL_GATE
            if(!e.full){++c_.noFull;continue;}
#endif
            it=k_.emplace(e.key,Key{}).first;
            Key& k=it->second;
            k.from=from;k.layout=e.layout;k.joints=e.joints;k.seq=uint8_t(e.seq-1);k.low=uint16_t(e.tLow);k.t=e.tLow;
            k.known.assign(e.joints,false);k.off=int64_t(now)-k.t;k.heardAt=now;k.fadeInAt=0;
        }
        Key& k=it->second;
        if(k.layout!=e.layout||k.joints!=e.joints){++c_.noFull;continue;}
        bool first=k.h.empty();
        int dt=0;
        if(!first){
#ifndef MUTANT_ENEMYPOSE_NO_SEQ
            bool seqNew=int8_t(uint8_t(e.seq-k.seq))>0;
#else
            bool seqNew=true;
#endif
#ifndef MUTANT_ENEMYPOSE_TIME_PLAIN
#ifndef MUTANT_ENEMYPOSE_NO_TIME
            dt=int16_t(uint16_t(e.tLow-k.low));
            bool timeNew=dt>=0;
#else
            dt=int16_t(uint16_t(e.tLow-k.low));if(dt<0)dt=0;
            bool timeNew=true;
#endif
#else
            dt=int(e.tLow)-int(k.low);   // the mutant: no wrap
            bool timeNew=dt>=0;
#endif
            if(!seqNew||!timeNew){++c_.old;continue;}
        }
        ++c_.heard;
        int64_t t=first?k.t:k.t+dt;
        Stamp st;
        if(first){st.q.assign(e.joints,Quat{0,0,0,1});}
        else st.q=k.h.back().q;
        for(unsigned j=0;j<e.joints;++j)if(e.set[j]){st.q[j]=e.q[j];k.known[j]=true;}
        st.hips=e.hips;st.hipsJoint=e.hipsJoint;st.t=t;
        if(!first&&dt==0)k.h.back()=st;
        else{
            k.h.push_back(std::move(st));
            if(k.h.size()>8)k.h.pop_front();
            if(!first)k.spacing+=(std::min<double>(dt,250)-k.spacing)/8;
        }
        k.seq=e.seq;k.low=e.tLow;k.t=t;
        // the offset to the authority's clock: the least arrival offset of the last OffsetWindow entries (the fastest
        // packet is the one that was not delayed), followed by at most 2 ms per entry up (8 down) so the shown time stays smooth
        k.offs.push_back(int64_t(now)-t);
        if(k.offs.size()>OffsetWindow)k.offs.pop_front();
        int64_t target=*std::min_element(k.offs.begin(),k.offs.end());
        if(first)k.off=target;
        else k.off+=std::max<int64_t>(-8,std::min<int64_t>(2,target-k.off));
        if(!first&&now>=k.heardAt&&int64_t(now-k.heardAt)>=StaleMs+FadeOutMs)k.fadeInAt=0;
        k.heardAt=now;
    }
}
int64_t Player::shown(const Key& k,uint64_t now){
#ifndef MUTANT_ENEMYPOSE_NO_DELAY
    int64_t delay=std::max(DelayMinMs,std::min(DelayMaxMs,int64_t(std::lround(k.spacing*1.2))));
#else
    int64_t delay=-100000;
#endif
    return int64_t(now)-k.off-delay;
}
std::optional<int64_t> Player::shownAt(uint64_t key,uint64_t now) const {
    auto it=k_.find(key);
    if(it==k_.end()||it->second.h.empty())return std::nullopt;
    return shown(it->second,now);
}
bool Player::sample(uint64_t key,uint64_t now,std::vector<Quat>& out,Vec3f& hips,float& weight,std::vector<bool>* known,uint8_t* hipsJoint){
    auto it=k_.find(key);
    if(it==k_.end()||it->second.h.empty())return false;
    Key& k=it->second;
    int64_t T=shown(k,now);
    const auto& h=k.h;
    const Stamp& newest=h.back();
    Stamp res;
    if(h.size()==1||T<=h.front().t){res=h.front();}
    else if(T>=newest.t){
        const Stamp& a=h[h.size()-2];
        double span=double(std::max<int64_t>(1,newest.t-a.t));
#ifndef MUTANT_ENEMYPOSE_EXTRAP
        double ext=double(std::min<int64_t>(T-newest.t,ExtrapolateMs));
#else
        double ext=double(T-newest.t);
#endif
        double u=1+ext/span;
        res=newest;
        for(size_t j=0;j<res.q.size();++j)res.q[j]=slerp(a.q[j],newest.q[j],u);
        for(int i=0;i<3;++i)res.hips[i]=float(a.hips[i]+(newest.hips[i]-a.hips[i])*u);
        if(!finite3(res.hips,1e6f))res.hips=newest.hips;
    }
    else{
        size_t i=1;
        while(i<h.size()&&h[i].t<T)++i;
        const Stamp& a=h[i-1];const Stamp& b=h[i];
        double u=double(T-a.t)/double(std::max<int64_t>(1,b.t-a.t));
        res=b;
        for(size_t j=0;j<res.q.size();++j)res.q[j]=slerp(a.q[j],b.q[j],u);
        for(int c=0;c<3;++c)res.hips[c]=float(a.hips[c]+(b.hips[c]-a.hips[c])*u);
    }
    out=std::move(res.q);hips=res.hips;
    if(hipsJoint)*hipsJoint=newest.hipsJoint;
    if(known)*known=k.known;
    int64_t age=now>=k.heardAt?int64_t(now-k.heardAt):0;
    double w=1;
#ifndef MUTANT_ENEMYPOSE_NO_FADE_OUT
    if(age>StaleMs)w=std::max(0.0,1-double(age-StaleMs)/FadeOutMs);
#endif
#ifndef MUTANT_ENEMYPOSE_NO_FADE_IN
    if(k.fadeInAt==0)k.fadeInAt=now?now:1;
    w=std::min(w,std::min(1.0,double(now>=k.fadeInAt?now-k.fadeInAt:0)/FadeInMs));
#endif
    weight=float(w);
    return true;
}

// ---- Board
namespace {
constexpr size_t WEntity=0,WMeta=2,WWeight=3,WMask=4,WHips=WMask+JointsMax/32,WQuat=WHips+3;
uint32_t bits(float f){uint32_t u;std::memcpy(&u,&f,4);return u;}
float unbits(uint32_t u){float f;std::memcpy(&f,&u,4);return f;}
constexpr int Retries=4;
}
Board::Board(){for(auto& s:slot_)for(auto& w:s.w)w.store(0,std::memory_order_relaxed);}
namespace {size_t startOf(uint64_t e){return size_t((e>>4)*0x9e3779b97f4a7c15ULL>>52)%BoardSlots;}}
bool Board::publish(uint64_t entity,const Snapshot& in){
    if(entity==0||in.joints<1||in.joints>JointsMax)return false;
    Slot* use=nullptr;Slot* spare=nullptr;
    for(size_t n=0,i=startOf(entity);n<BoardSlots;++n,i=(i+1)%BoardSlots){Slot& s=slot_[i];
        uint64_t e=uint64_t(s.w[WEntity].load(std::memory_order_relaxed))|(uint64_t(s.w[WEntity+1].load(std::memory_order_relaxed))<<32);
        if(e==entity){use=&s;break;}
        if(e==0){if(!spare)spare=&s;break;}                                                                 // an unused slot ends the chain
        if(!spare&&(s.w[WMeta].load(std::memory_order_relaxed)&0xffff)==0)spare=&s;                        // one that holds no snapshot may be taken over
    }
    if(!use)use=spare;
    if(!use)return false;
    uint32_t sq=use->seq.load(std::memory_order_relaxed);
    use->seq.store(sq+1,std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    auto W=[&](size_t i,uint32_t v){use->w[i].store(v,std::memory_order_relaxed);};
    W(WEntity,uint32_t(entity));W(WEntity+1,uint32_t(entity>>32));
    W(WMeta,uint32_t(in.joints)|(uint32_t(in.hipsJoint)<<16));
    W(WWeight,bits(in.weight));
    for(size_t i=0;i<JointsMax/32;++i){
        uint32_t m=0;for(int b=0;b<4;++b)m|=uint32_t(in.mask[i*4+b])<<(8*b);
        W(WMask+i,m);
    }
    for(int i=0;i<3;++i)W(WHips+i,bits(in.hips[i]));
    for(size_t j=0;j<in.joints;++j)for(int c=0;c<4;++c)W(WQuat+j*4+c,bits(in.q[j][c]));
    use->seq.store(sq+2,std::memory_order_release);
    return true;
}
void Board::clear(uint64_t entity){
    if(entity==0)return;
    for(size_t n=0,i=startOf(entity);n<BoardSlots;++n,i=(i+1)%BoardSlots){Slot& s=slot_[i];
        uint64_t e=uint64_t(s.w[WEntity].load(std::memory_order_relaxed))|(uint64_t(s.w[WEntity+1].load(std::memory_order_relaxed))<<32);
        if(e==0)return;
        if(e!=entity)continue;
        if((s.w[WMeta].load(std::memory_order_relaxed)&0xffff)==0)return;   // already empty
        uint32_t sq=s.seq.load(std::memory_order_relaxed);
        s.seq.store(sq+1,std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        s.w[WMeta].store(0,std::memory_order_relaxed);   // the entity stays (a chain through this slot stays whole); no joints: nothing to give
        s.seq.store(sq+2,std::memory_order_release);
        return;
    }
}
Board::Find Board::lookup(uint64_t entity,Snapshot& out,uint32_t* have) const {
    if(entity==0)return Find::No;
    bool busy=false;
    for(size_t n=0,i=startOf(entity);n<BoardSlots;++n,i=(i+1)%BoardSlots){
        const Slot& s=slot_[i];
        bool settled=false,end=false;
        for(int tries=0;tries<Retries&&!settled;++tries){
            uint32_t s1=s.seq.load(std::memory_order_acquire);
#ifndef MUTANT_ENEMYPOSE_BOARD_ODD
            if(s1&1)continue;
#endif
            auto R=[&](size_t k){return s.w[k].load(std::memory_order_relaxed);};
            uint64_t e=uint64_t(R(WEntity))|(uint64_t(R(WEntity+1))<<32);
            if(e!=entity){
                std::atomic_thread_fence(std::memory_order_acquire);
                if(s.seq.load(std::memory_order_relaxed)==s1){settled=true;end=e==0;}
                continue;
            }
#ifndef MUTANT_ENEMYPOSE_CACHE_STALE
            if(have&&*have==s1&&out.entity==entity){   // the copy `out` holds is of this very publication: nothing to copy
                std::atomic_thread_fence(std::memory_order_acquire);
                if(s.seq.load(std::memory_order_relaxed)!=s1)continue;
                return Find::Yes;}
#else
            if(have&&*have&&out.entity==entity)return Find::Yes;   // the mutant: a copy of the entity is current whatever was published since
#endif
            Snapshot t;
            t.entity=entity;
            uint32_t meta=R(WMeta);
            t.joints=uint16_t(meta&0xffff);t.hipsJoint=uint8_t(meta>>16);
            t.weight=unbits(R(WWeight));
            for(size_t k=0;k<JointsMax/32;++k){uint32_t m=R(WMask+k);for(int b=0;b<4;++b)t.mask[k*4+b]=uint8_t(m>>(8*b));}
            for(int k=0;k<3;++k)t.hips[k]=unbits(R(WHips+k));
            size_t cnt=std::min<size_t>(t.joints,JointsMax);
            for(size_t j=0;j<cnt;++j)for(int c=0;c<4;++c)t.q[j][c]=unbits(R(WQuat+j*4+c));
            std::atomic_thread_fence(std::memory_order_acquire);
#ifndef MUTANT_ENEMYPOSE_BOARD_NO_SEQ
            if(s.seq.load(std::memory_order_relaxed)!=s1)continue;
#endif
            if(t.joints==0)return Find::No;   // cleared (the slot keeps its entity)
            if(t.joints>JointsMax)continue;
            out=t;if(have)*have=s1;
            return Find::Yes;
        }
        if(!settled)busy=true;
        else if(end)break;   // an unused slot: the entity has none
    }
    return busy?Find::Busy:Find::No;
}

// ---- apply
bool applyTo(uint8_t* base,size_t count,const Snapshot& s){
#ifndef MUTANT_ENEMYPOSE_APPLY_COUNT
    if(!base||count!=s.joints)return false;
#else
    if(!base||count<s.joints)return false;
#endif
    if(!(s.weight>=0&&s.weight<=1)||s.joints<1||s.hipsJoint>=s.joints||!finite3(s.hips,HipsMax))return false;
    auto rec=[&](size_t j)->float*{return reinterpret_cast<float*>(base+j*JointRecord);};
    auto load=[&](size_t j){float f[4];std::memcpy(f,base+j*JointRecord,16);return Quat{f[0],f[1],f[2],f[3]};};
    if(count>JointsMax)return false;
#ifdef MUTANT_ENEMYPOSE_APPLY_HEAP
    std::vector<Quat> heap(count);Quat* next=heap.data();   // the mutant: an allocation per handler per frame
#else
    std::array<Quat,JointsMax> stack;Quat* next=stack.data();   // no heap on the animation workers; only the joints written are read back
#endif
    for(size_t j=0;j<count;++j){
#ifndef MUTANT_ENEMYPOSE_APPLY_ROOT
        if(j==0||!s.has(unsigned(j)))continue;
#else
        if(!s.has(unsigned(j)))continue;
#endif
#ifndef MUTANT_ENEMYPOSE_APPLY_NO_VALIDATE
        if(!unitQ(s.q[j]))return false;
#endif
        Quat cur=load(j);
        if(!unitQ(cur))return false;
        Quat tgt=s.q[j];
        if(dot(cur,tgt)<0)for(auto& c:tgt)c=-c;
        Quat r;
        for(int i=0;i<4;++i)r[i]=float(double(cur[i])*(1-s.weight)+double(tgt[i])*s.weight);
        next[j]=normalised(r);
    }
    float hipsNow[3];
    std::memcpy(hipsNow,base+s.hipsJoint*JointRecord+16,12);
    if(s.hipsJoint!=0)for(float c:hipsNow)if(!std::isfinite(c))return false;
    for(size_t j=0;j<count;++j){
#ifndef MUTANT_ENEMYPOSE_APPLY_ROOT
        if(j==0||!s.has(unsigned(j)))continue;
#else
        if(!s.has(unsigned(j)))continue;
#endif
        std::memcpy(rec(j),next[j].data(),16);
    }
    if(s.hipsJoint!=0){
        float* t=rec(s.hipsJoint)+4;
        for(int i=0;i<3;++i)t[i]=float(double(hipsNow[i])*(1-s.weight)+double(s.hips[i])*s.weight);
    }
    return true;
}
}
