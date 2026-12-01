#include "bt_identity.h"
#include <algorithm>
namespace mod::bt_identity {
bool valid(Kind k){return k>=Kind::Gazer&&k<=Kind::Whale;}
bool validKey(uint64_t k){
#ifndef MUTANT_BT_ID_KEY
    constexpr uint64_t trapMask=TrapBit|((uint64_t(1)<<38)-1);
    return k&&(((k&~(KeyBit|HashMask))==0&&(k&KeyBit)) || ((k&~trapMask)==0&&(k&TrapBit)));
#else
    return k!=0;
#endif
}
uint64_t memberKey(const UUID& id){
    if(std::all_of(id.begin(),id.end(),[](uint8_t b){return b==0;}))return 0;
    uint64_t h=14695981039346656037ull;
    for(size_t i=0;i<id.size();++i){
#ifdef MUTANT_BT_ID_TRUNCATE
        if(i>=8)break;
#endif
        h=(h^id[i])*1099511628211ull;
    }
    return KeyBit|(h&HashMask);
}
bool compatible(const Record& a,const Record& b){
    return a.key()!=0&&a.key()==b.key()&&a.locator==b.locator&&a.trapKey==b.trapKey&&a.area==b.area&&a.kind==b.kind&&a.generation==b.generation;
}
bool Manifest::update(uint32_t revision,const std::vector<Record>& v){
#ifndef MUTANT_BT_ID_REVISION
    if(primed_&&(revision==revision_||uint32_t(revision-revision_)>=0x80000000u))return false;
#endif
    std::map<uint64_t,Record> next;std::set<uint64_t> bad;std::set<uint64_t> actors;
    for(const auto& r:v){
        const auto key=r.key();
#ifndef MUTANT_BT_ID_VALID
        if(!valid(r.kind)||!validKey(key)||!r.actor||!actors.insert(r.actor).second)return false;
#endif
        if(r.trapKey&&(!(r.trapKey&TrapBit)||r.locator!=UUID{}))return false;
        if(next.count(key))bad.insert(key);
        else next[key]=r;
    }
#ifndef MUTANT_BT_ID_COLLISION
    for(auto k:bad)next.erase(k);
#endif
    records_=std::move(next);collisions_=std::move(bad);revision_=revision;primed_=true;return true;
}
void Manifest::excludeConflicts(const Manifest& peer){
#ifndef MUTANT_BT_ID_PEER
    std::set<uint64_t> bad;
    for(const auto& kv:records_){auto other=peer.find(kv.first);
        if(peer.collisions_.count(kv.first)||(other&&!compatible(kv.second,*other)))bad.insert(kv.first);}
    for(auto key:bad){records_.erase(key);collisions_.insert(key);}
#else
    (void)peer;
#endif
}
Presence Manifest::presence(uint64_t key) const {
    if(collisions_.count(key))return Presence::Collision;
    auto r=find(key);
#ifndef MUTANT_BT_ID_ABSENT_DEAD
    if(!r)return Presence::Absent;
#else
    if(!r)return Presence::Dead;
#endif
    return r->dead?Presence::Dead:Presence::Present;
}
const Record* Manifest::find(uint64_t key) const {auto i=records_.find(key);return i==records_.end()?nullptr:&i->second;}
}
