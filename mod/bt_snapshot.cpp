#include "bt_snapshot.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <stdexcept>
namespace mod::bt_snapshot {
namespace {
constexpr float Pi=3.14159265358979323846f;
void put(std::vector<uint8_t>& b,uint64_t u,unsigned n){for(unsigned i=0;i<n;++i)b.push_back(uint8_t(u>>(8*i)));}
void putFloat(std::vector<uint8_t>& b,float f){uint32_t u;std::memcpy(&u,&f,4);put(b,u,4);}
struct Reader {
    const uint8_t* p;size_t i=0;
    uint64_t get(unsigned n){uint64_t u=0;for(unsigned j=0;j<n;++j)u|=uint64_t(p[i++])<<(8*j);return u;}
    float number(){uint32_t u=uint32_t(get(4));float f;std::memcpy(&f,&u,4);return f;}
};
bool current(uint64_t from,const State& s,const authority::Table& table){
#ifndef MUTANT_BT_SNAP_AUTHORITY
    auto e=table.find(s.key);return from&&e&&e->player==from&&e->epoch==s.epoch;
#else
    (void)from;(void)s;(void)table;return true;
#endif
}
float cycle(float a,float b,double f){double d=b-a;if(d>0.5)d-=1;if(d<-0.5)d+=1;double r=a+d*f;r-=std::floor(r);return float(r);}
}
bool valid(const State& s){
#ifndef MUTANT_BT_SNAP_VALID
    if(!bt_identity::validKey(s.key)||!bt_identity::valid(s.kind)||s.layout!=LayoutVersion)return false;
    for(auto c:s.cm)if(c<-PositionMaxCm||c>PositionMaxCm)return false;
    if(!std::isfinite(s.heading)||s.heading<-Pi||s.heading>Pi||s.visibility>3||s.alert>3||(s.children&~ChildMask))return false;
    for(auto f:s.phase)if(!std::isfinite(f)||f<0||f>=1)return false;
#else
    (void)s;
#endif
    return true;
}
std::vector<uint8_t> encode(const std::vector<State>& states){
    if(states.empty()||states.size()>EntriesMax)throw std::invalid_argument("bt snapshot: count");
    std::set<uint64_t> keys;std::vector<uint8_t> b{Version,uint8_t(states.size())};
    for(const auto& s:states){
        if(!valid(s)||!keys.insert(s.key).second)throw std::invalid_argument("bt snapshot: state");
        put(b,authority::withEpoch(s.key,s.epoch),7);put(b,uint8_t(s.kind),1);put(b,s.layout,1);put(b,s.seq,2);put(b,s.t,4);
        for(auto c:s.cm)put(b,uint32_t(c),4);
        put(b,uint16_t(int16_t(std::lround(s.heading*32767/Pi))),2);
        put(b,s.visibility,1);put(b,s.alert,1);put(b,s.suspicion,1);
        for(auto f:s.phase)putFloat(b,f);
        put(b,s.action,2);put(b,s.children,1);
    }
    return b;
}
std::optional<std::vector<State>> decode(const uint8_t* data,size_t n){
    if(!data||n<HeaderBytes||data[0]!=Version||!data[1]||data[1]>EntriesMax||n!=HeaderBytes+data[1]*EntryBytes)return std::nullopt;
    Reader r{data,HeaderBytes};std::vector<State> out;std::set<uint64_t> keys;
    for(unsigned i=0;i<data[1];++i){
        State s;const uint64_t key=r.get(7);s.key=authority::bare(key);s.epoch=authority::epochOf(key);
        s.kind=bt_identity::Kind(r.get(1));s.layout=uint8_t(r.get(1));s.seq=uint16_t(r.get(2));s.t=uint32_t(r.get(4));
        for(auto& c:s.cm){uint32_t u=uint32_t(r.get(4));std::memcpy(&c,&u,4);}
        uint16_t u=uint16_t(r.get(2));int16_t h;std::memcpy(&h,&u,2);if(h==INT16_MIN)return std::nullopt;
        s.heading=float(h)*Pi/32767;s.visibility=uint8_t(r.get(1));s.alert=uint8_t(r.get(1));s.suspicion=uint8_t(r.get(1));
        for(auto& f:s.phase)f=r.number();
        s.action=uint16_t(r.get(2));s.children=uint8_t(r.get(1));
        if(!valid(s))return std::nullopt;
#ifndef MUTANT_BT_SNAP_DUP_KEYS
        if(!keys.insert(s.key).second)return std::nullopt;
#endif
        out.push_back(s);
    }
    return out;
}
bool Encoder::offer(const State& s,double distance){
    if(!valid(s)||!std::isfinite(distance)||distance<0)return false;
    auto& p=states_[s.key];
    if(p.sent&&(p.state.epoch!=s.epoch||p.state.layout!=s.layout||p.state.kind!=s.kind))p=Pending{};
    p.state=s;p.distance=distance;return true;
}
std::vector<uint8_t> Encoder::build(size_t budget,uint64_t now){
#ifdef MUTANT_BT_SNAP_BUDGET
    budget=HeaderBytes+EntryBytes*EntriesMax;
#endif
    if(budget<HeaderBytes+EntryBytes)return {};
    size_t count=std::min(EntriesMax,(budget-HeaderBytes)/EntryBytes);
    std::vector<Pending*> due;
    for(auto& kv:states_)if(!kv.second.sent
#ifndef MUTANT_BT_SNAP_LOSS
        ||(now>=kv.second.sentAt&&now-kv.second.sentAt>=SendMs)
#endif
        )due.push_back(&kv.second);
    auto priority=[&](const Pending* p){
        double age=double(now>=p->sentAt?now-p->sentAt:0)+SendMs;
#ifndef MUTANT_BT_SNAP_PRIORITY
        return age/(1+std::min(200.0,p->distance)/20);
#else
        return age;
#endif
    };
    std::stable_sort(due.begin(),due.end(),[&](const Pending* a,const Pending* b){
        if(a->sent!=b->sent)return !a->sent;
        double x=priority(a),y=priority(b);return x!=y?x>y:a->state.key<b->state.key;
    });
    std::vector<State> out;
    for(auto p:due){if(out.size()==count)break;State s=p->state;s.seq=p->seq++;
        out.push_back(s);p->sent=true;p->sentAt=now;}
    return out.empty()?std::vector<uint8_t>{}:encode(out);
}
void Player::hear(uint64_t from,const std::vector<State>& states,const authority::Table& table,uint64_t now){
    for(const auto& s:states){
        if(!valid(s)||!current(from,s,table)){++rejected;continue;}
        auto it=states_.find(s.key);bool fresh=it==states_.end()||it->second.from!=from||it->second.last.epoch!=s.epoch;
#ifndef MUTANT_BT_SNAP_KIND
        if(!fresh&&(it->second.last.kind!=s.kind||it->second.last.layout!=s.layout)){++rejected;continue;}
#endif
        if(!fresh){
            uint16_t seq=uint16_t(s.seq-it->second.last.seq);uint32_t dt=uint32_t(s.t-it->second.last.t);
#ifndef MUTANT_BT_SNAP_ORDER
            if(!seq||seq>=0x8000||!dt||dt>=0x80000000u){++rejected;continue;}
#endif
            (void)seq;
            auto& k=it->second;k.before=k.last;k.a=k.b;k.last=s;k.b+=dt;k.pair=true;k.heardAt=now;
            // The least observed arrival offset removes constant clock skew without chasing delayed packets.
            k.offset=std::min(k.offset,int64_t(now)-k.b);
        }else{
            Track k;k.from=from;k.heardAt=now;k.before=k.last=s;k.a=k.b=s.t;k.offset=int64_t(now)-k.b;states_[s.key]=k;
        }
    }
}
std::optional<Frame> Player::sample(uint64_t key,const authority::Table& table,uint64_t now) const {
    auto it=states_.find(key);if(it==states_.end())return std::nullopt;const auto& k=it->second;
    if(!current(k.from,k.last,table)||now<k.heardAt)return std::nullopt;
#ifndef MUTANT_BT_SNAP_STALE
    if(now-k.heardAt>StaleMs)return std::nullopt;
#endif
    int64_t delay=std::clamp<int64_t>(int64_t(double(k.b-k.a)*1.2),DelayMinMs,DelayMaxMs);
#ifdef MUTANT_BT_SNAP_DELAY
    delay=0;
#endif
    const int64_t t=std::clamp(int64_t(now)-k.offset-delay,k.a,k.b);
    const double f=k.pair&&k.b>k.a?double(t-k.a)/double(k.b-k.a):1;
    Frame frame;frame.discrete=t<k.b?k.before:k.last;frame.shownAt=t;
    for(unsigned j=0;j<3;++j){frame.cm[j]=k.before.cm[j]+(double(k.last.cm[j])-k.before.cm[j])*f;
        frame.phase[j]=cycle(k.before.phase[j],k.last.phase[j],f);}
    double d=k.last.heading-k.before.heading;
#ifndef MUTANT_BT_SNAP_HEADING
    if(d>Pi)d-=2*Pi;
    if(d<-Pi)d+=2*Pi;
#endif
    double heading=k.before.heading+d*f;
    if(heading>Pi)heading-=2*Pi;
    if(heading<-Pi)heading+=2*Pi;
    frame.heading=float(heading);return frame;
}
}
