#include "bt_layout.h"
#include "groupscan.h"
#include "fast_timers.h"
#include "nametag.h"
#include "signals.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace mod::groupscan {
namespace {
bool q(const discovery::Sampler& s,uint64_t a,uint64_t& v){v=0;return a&&a<0x800000000000ULL&&s.read(a,&v,8);}
bool finite(const std::array<double,3>& a){for(double x:a)if(!std::isfinite(x))return false;return true;}
double distance2(const std::array<double,3>& a,const std::array<double,3>& b){double d=0;for(int i=0;i<3;++i)d+=(a[i]-b[i])*(a[i]-b[i]);return d;}
}

// --- Readers ------------------------------------------------------------------------------------------------------------
std::vector<uint32_t> readRevealed(const discovery::Sampler& s,uint64_t entity,uint32_t pulse){
    std::vector<uint32_t> out;uint64_t state=0,owner=0,list=0;int32_t count=0;
    if(!entity||!q(s,entity+signals::PlayerState,state)||!state||!q(s,state+signals::StateOwner,owner))return out;
#ifndef MUTANT_GROUPSCAN_OWNER
    if(owner!=entity)return out;
#endif
    if(!s.read(state+RevealCount,&count,4)||count<=0||count>RevealMax||!q(s,state+RevealList,list)||!list)return out;
    std::vector<uint8_t> block(size_t(count)*RevealStride);
    if(!s.read(list,block.data(),block.size()))return out;
    for(int32_t i=0;i<count;++i){
        const uint8_t* e=block.data()+size_t(i)*RevealStride;uint32_t id=0,at=0;std::memcpy(&id,e,4);std::memcpy(&at,e+RevealPulse,4);
#ifndef MUTANT_GROUPSCAN_STALE
        if(e[RevealPoint]||!e[RevealScanned]||at!=pulse)continue;   // a script point, not reached, or another pulse's
#else
        (void)at;(void)pulse;if(e[RevealPoint])continue;
#endif
        if(std::find(out.begin(),out.end(),id)==out.end())out.push_back(id);
    }
    return out;
}
std::optional<float> readRange(const discovery::Sampler& s,uint64_t base){
    uint64_t system=0;float r=0;
    if(!q(s,base+game::DSPlayerSystem::Slot,system)||!system||!s.read(system+ScanRange,&r,4)||!std::isfinite(r)||r<1||r>1000)return std::nullopt;
    return r;
}
std::vector<Gazer> readGazers(const discovery::Sampler& s,uint64_t base){
    std::vector<Gazer> out;uint64_t manager=0,units=0;int32_t count=0;
    if(!q(s,base+game::GameActorManager::Slot,manager)||!manager||!s.read(manager+game::GameActorManager::UnitCount,&count,4)||!q(s,manager+game::GameActorManager::Units,units)||!units||count<=0||count>256)return out;
    for(int32_t i=0;i<count;++i){
        uint64_t unit=0,vtable=0,array=0;uint32_t n=0,first=0;
        if(!q(s,units+8*uint64_t(i),unit)||!unit||!q(s,unit,vtable)||vtable!=base+game::DSGazerGameActorUnit::Vtable)continue;   // the gazer unit (bts.h)
        if(!s.read(unit+game::GameActorUnit::FirstId,&first,4)||!s.read(unit+game::GameActorUnit::ActorCount,&n,4)||!q(s,unit+game::GameActorUnit::Actors,array)||!array||n>1024)continue;
        std::vector<uint64_t> actors(n);if(n&&!s.read(array,actors.data(),size_t(n)*8))continue;
        for(uint32_t j=0;j<n;++j){
            uint8_t block[0x40];uint64_t locator=0;Gazer g;
            if(!actors[j]||!s.read(actors[j],block,sizeof block)||!block[game::GameActor::Live])continue;   // +0x20: live
            std::memcpy(&locator,block+game::GameActor::Locator,8);std::memcpy(g.at.data(),block+game::GameActor::Place,24);
            if(!locator||!finite(g.at)||!s.read(locator+8,g.uuid.data(),16))continue;
            if(g.uuid==std::array<uint8_t,16>{})continue;   // no identity the other games could find it by
            g.id=(uint32_t(i)<<13)|((first+j)&0x1fff);out.push_back(g);
        }
    }
    return out;
}

// --- Sending ------------------------------------------------------------------------------------------------------------
std::optional<Pending> Sender::observe(uint64_t now,const std::optional<uint32_t>& pulse,const std::optional<std::array<double,3>>& here){
    if(!pulse){known_=false;pending_.reset();return std::nullopt;}   // the world changed: learn again
#ifndef MUTANT_GROUPSCAN_LEARN
    if(!known_||*pulse<count_){known_=true;count_=*pulse;pending_.reset();return std::nullopt;}
#else
    if(!known_){known_=true;count_=0;}
#endif
    if(*pulse!=count_){count_=*pulse;
        if(here&&finite(*here))pending_=Pending{*pulse,*here,now};   // a newer pulse replaces one that waits
        else pending_.reset();}
#ifndef MUTANT_GROUPSCAN_SETTLE
    if(!pending_||now<pending_->firedAt+SettleMs)return std::nullopt;
#else
    if(!pending_)return std::nullopt;
#endif
#ifndef MUTANT_GROUPSCAN_GAP
    if(sent_&&now<sentAt_+mod::activeTimers().groupScanSendGapMs)return std::nullopt;   // waits until the gap is over
#endif
    auto p=*pending_;pending_.reset();sent_=true;sentAt_=now;return p;
}
uint16_t rangeOf(const std::optional<float>& r){
    if(!r||!std::isfinite(*r))return DefaultRange;
    return uint16_t(std::clamp<long>(std::lround(*r),1,long(bc::ScanRangeMax)));
}
std::vector<bc::ScanMark> compose(const std::array<double,3>& origin,uint16_t range,const std::vector<Found>& found){
    std::vector<std::pair<double,const Found*>> bts,cargo;const double reach=double(range)+bc::ScanSlackMetres;
    for(auto& f:found){
        if(!finite(f.at))continue;
        const double d=distance2(f.at,origin);
#ifndef MUTANT_GROUPSCAN_REACH
        if(d>reach*reach)continue;
#endif
        (f.kind==bc::ScanMarkKind::Bt?bts:cargo).push_back({d,&f});
    }
    auto closer=[](const std::pair<double,const Found*>& a,const std::pair<double,const Found*>& b){return a.first<b.first;};
    std::stable_sort(bts.begin(),bts.end(),closer);std::stable_sort(cargo.begin(),cargo.end(),closer);
    std::vector<bc::ScanMark> out;
    auto add=[&](const Found& f){
        if(out.size()>=bc::ScanMarksMax)return;
        for(auto& k:out){
            if(k.kind!=f.kind)continue;
#ifndef MUTANT_GROUPSCAN_TWICE
            if(f.kind==bc::ScanMarkKind::Bt&&k.id==f.id)return;
            if(f.kind==bc::ScanMarkKind::Cargo&&distance2(k.place,f.at)<0.01)return;
#endif
        }
        bc::ScanMark k;k.kind=f.kind;k.place=f.at;k.id=f.id;out.push_back(k);};
#ifndef MUTANT_GROUPSCAN_ORDER
    for(auto& b:bts)add(*b.second);
    for(auto& c:cargo)add(*c.second);
#else
    for(auto& c:cargo)add(*c.second);
    for(auto& b:bts)add(*b.second);
#endif
    return out;
}

// --- Receiving ----------------------------------------------------------------------------------------------------------
uint64_t markId(uint64_t sender,uint32_t serial,size_t index){
    uint64_t h=1469598103934665603ull;
    for(unsigned i=0;i<8;++i){h^=uint8_t(sender>>(8*i));h*=1099511628211ull;}
    for(unsigned i=0;i<4;++i){h^=uint8_t(serial>>(8*i));h*=1099511628211ull;}
    h^=0x53;h*=1099511628211ull;   // 'S': never the ping's own hash of the same sender and serial
    for(unsigned i=0;i<2;++i){h^=uint8_t(index>>(8*i));h*=1099511628211ull;}
    return 0x5047000000000000ull|(h&0xffffffffffffull);
}
void Shown::expire(uint64_t now){
#ifndef MUTANT_GROUPSCAN_LIFE
    while(!live_.empty()&&(now<live_.front().since||now-live_.front().since>=ShowMs))live_.pop_front();
#else
    (void)now;
#endif
}
bool Shown::take(const Scan& s,uint64_t now){
    if(!finite(s.origin))return false;
#ifndef MUTANT_GROUPSCAN_OWN
    if(self_&&s.sender==self_)return false;
#endif
    const auto key=std::make_pair(s.sender,s.serial);
#ifndef MUTANT_GROUPSCAN_DEDUPE
    if(std::find(seen_.begin(),seen_.end(),key)!=seen_.end())return false;
#endif
    seen_.push_back(key);if(seen_.size()>Remembered)seen_.pop_front();
    expire(now);
    if(s.marks.empty())return true;   // told, nothing to show
    // A sender's newer scan replaces his older one: what his Odradek shows now.
    live_.erase(std::remove_if(live_.begin(),live_.end(),[&](const Scan& o){return o.sender==s.sender;}),live_.end());
    Scan k=s;k.since=now;live_.push_back(std::move(k));
    while(live_.size()>MaxScans)live_.pop_front();
    return true;
}
std::vector<hudmarkers::Mark> Shown::marks(uint64_t now,const std::function<std::optional<std::array<double,3>>(const bc::ScanMark&)>& place){
    expire(now);std::vector<hudmarkers::Mark> out;
    for(auto it=live_.rbegin();it!=live_.rend();++it)
        for(size_t i=0;i<it->marks.size()&&out.size()<hudmarkers::MaxMarks;++i){
            const auto& k=it->marks[i];
            std::array<double,3> at{k.place[0],k.place[2],k.place[1]};   // the core's State axes (y up) -> game axes (z up)
#ifndef MUTANT_GROUPSCAN_LOCAL
            if(place){if(auto here=place(k);here&&finite(*here))at=*here;}
#endif
            hudmarkers::Mark m;m.x=float(at[0]);m.y=float(at[1]);m.z=float(at[2]);m.id=markId(it->sender,it->serial,i);out.push_back(m);}
    return out;
}
size_t Shown::shown(uint64_t now){expire(now);return live_.size();}
Tally tally(const std::vector<bc::ScanMark>& marks,const std::array<double,3>& origin,uint16_t range,const std::optional<std::array<double,3>>& here){
    Tally t;
    for(auto& k:marks)(k.kind==bc::ScanMarkKind::Bt?t.bts:t.cargo)+=1;
    if(here&&finite(*here)){t.metres=std::sqrt(distance2(*here,origin));
#ifndef MUTANT_GROUPSCAN_NEAR
        t.close=t.metres<=double(range)+NearMetres;
#else
        t.close=true;
#endif
    }
    return t;
}
std::u16string scanLine(const std::string& name,const Tally& t){
    auto n=nametag::fromUtf8(name);
    while(!n.empty()&&n.back()==u' ')n.pop_back();
    if(n.empty())n=u"A player";
    auto num=[](size_t v){auto s=std::to_string(v);return std::u16string(s.begin(),s.end());};
    std::u16string what;
    if(t.bts)what+=num(t.bts)+(t.bts==1?u" BT":u" BTs");
    if(t.cargo){if(!what.empty())what+=u", ";what+=num(t.cargo)+u" cargo";}
    std::u16string where;
    if(!t.close&&t.metres>=0&&std::isfinite(t.metres)){
        std::string d=t.metres<1000?std::to_string(long(std::lround(t.metres)))+" m":std::to_string(long(std::lround(t.metres/100)))+" km";
        if(t.metres>=1000)d.insert(d.size()-4,".");
        where=u" "+std::u16string(d.begin(),d.end())+u" away";}
    if(what.empty())return n+u" scanned"+where+u": nothing found.";
    return n+u" scanned"+where+u": "+what+(t.close?u" near you.":u".");
}
uint64_t uuidKey(const std::array<uint8_t,16>& uuid){uint64_t v=0;std::memcpy(&v,uuid.data(),8);return v&((uint64_t(1)<<52)-1);}
}
