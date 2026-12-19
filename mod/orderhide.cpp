#include "orderhide.h"
#include "image.h"
#include "../world/orderflags.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>
namespace mod::orderhide {
std::vector<Local> readLocals(const orders::Table& t,const std::map<uint64_t,uint8_t>& details){
    std::vector<Local> out;
    if(!t.ok)return out;
    for(int32_t i=0;i<t.count;++i){
        const uint8_t* r=t.record(i);
        uint64_t id=0;uint16_t state=0;uint32_t flags=0;
        std::memcpy(&id,r+IdOff,8);std::memcpy(&state,r+StateOff,2);std::memcpy(&flags,r+FlagsOff,4);
        if(!id||id>uint64_t(world::orderflags::MissionMost)||state!=orders::Progress)continue;
        auto d=details.find(id);
#ifndef MUTANT_ORDERHIDE_MAIN
        if(d==details.end()||d->second==0)continue;   // unknown, or a main order: the cuff's toggle does not hide those
#else
        if(d==details.end())continue;
#endif
        out.push_back({id,(flags&HiddenBit)!=0,t.data+uint64_t(i)*orders::RecordBytes});
    }
    return out;
}
groupevents::Event toEvent(uint64_t mission,bool hidden){groupevents::Event e;e.kind="orderhide";e.key=int64_t(mission);e.value=hidden?1:0;return e;}
Heard fromEvent(const groupevents::Event& e){
    Heard h;
    if(e.kind!="orderhide"||e.own||e.party<=0||e.value<0||e.value>1||!world::orderflags::missionKey(e.key))return h;
    h.mission=uint64_t(e.key);h.hidden=e.value==1;h.party=e.party;h.stamp=e.stamp;h.ageMs=double(std::max<int64_t>(0,e.age))*1000.0;h.name=e.name;h.ok=true;
    return h;
}
void Follow::hear(const Heard& h,double now){
    if(!h.ok)return;
    auto& x=heard_[h.mission][h.party];
    if(x.stamp>h.stamp&&x.stamp!=0)return;   // an older read of the same player's change
    x.party=h.party;x.stamp=h.stamp;x.hidden=h.hidden;x.heardAt=now-h.ageMs;
    if(heard_.size()>4096)heard_.clear();
}
Out Follow::step(const std::vector<Local>& locals,double now,bool apply,bool share){
    Out out;
    std::set<uint64_t> here;
    for(const Local& l:locals){
        here.insert(l.mission);
        Order& o=orders_[l.mission];
        // This game's own change: said (not the game putting back what this game set a moment ago, and not the first look).
        if(!o.known){o.known=true;o.last=l.hidden;}
        else if(l.hidden!=o.last){
            const bool echo=
#ifndef MUTANT_ORDERHIDE_ECHO
                o.pending==int(l.hidden)&&now-o.setAt<SettleMs*3;
#else
                false;
#endif
            o.last=l.hidden;
#ifndef MUTANT_ORDERHIDE_SOLO_SAY
            if(!echo&&!share){o.pending=-1;o.tries=0;}   // not one shared story: this game's own list, nothing said
#else
            if(false){}
#endif
            else if(!echo){o.changedAt=now;o.pending=-1;o.tries=0;out.say.push_back(toEvent(l.mission,l.hidden));++said_;
                out.log.push_back(std::string("order ")+std::to_string(l.mission)+(l.hidden?" hidden":" shown")+" here: said to the group");}
            else{o.pending=-1;o.tries=0;}
        }
        // The group's latest change of this order from the others, when it is newer than this game's own.
#ifndef MUTANT_ORDERHIDE_SOLO
        if(!share)continue;
#endif
        auto h=heard_.find(l.mission);if(h==heard_.end())continue;
        std::vector<world::orderflags::Hide> hides;
        for(auto& p:h->second){
#ifndef MUTANT_ORDERHIDE_STALE
            if(p.second.heardAt<o.changedAt)continue;
#endif
            hides.push_back({p.second.party,p.second.stamp,p.second.hidden});
        }
        const int target=world::orderflags::latest(hides);
        if(target<0||(target==1)==l.hidden){if(target>=0)o.tries=0;continue;}
        if(!apply){
            if(!o.loggedWould){o.loggedWould=true;out.log.push_back(std::string("order ")+std::to_string(l.mission)+" would be "+(target?"hidden":"shown")+" here (order_hide_apply is off)");}
            continue;
        }
#ifndef MUTANT_ORDERHIDE_RETRY
        if(o.tries>=RetryMax||now-o.setAt<RetryMs)continue;
#else
        if(now-o.setAt<RetryMs)continue;
#endif
        o.setAt=now;++o.tries;o.pending=target;++sets_;
        out.set.push_back({l.mission,target==1,"the group's latest change"});
    }
    for(auto it=orders_.begin();it!=orders_.end();){if(!here.count(it->first))it=orders_.erase(it);else ++it;}   // an order that left the list forgets its state
    return out;
}
void Follow::applied(uint64_t mission,bool ok,double now){
    auto it=orders_.find(mission);if(it==orders_.end())return;
    if(!ok){it->second.pending=-1;it->second.setAt=now;}
}
// The Xbox app's build (docs/design/xbox.md) inlines the getter and the refresh: the getter's place there is its inlined copy in
// the cuff list's filter (0x14397E774, `mov eax,[rdx+0x30]; shr eax,0x13; test al,1`, where the pinned build's 0x1433C5527 calls
// it), the refresh's is its inlined body in the setter itself (0x14391F8F7, the same tests of +0x46, +0x74, +0x30 bit 4 and the
// same two calls). The setter is a function there too (0x14391F860, the same arguments: rcx the record, dl hide).
const codepins::Table& pins(){
    static const codepins::Table t={
        {"order hidden getter",GetRva,{0x8b,0x41,0x30,0xc1,0xe8,0x13,0x24,0x01,0xc3},
            {{"xbox",{0x8b,0x42,0x30,0xc1,0xe8,0x13,0xa8,0x01,0x75,0x14}}}},
        {"order hidden setter",SetRva,{0x44,0x8b,0x41,0x30,0x44,0x0f,0xb6,0xca,0x41,0x8b,0xc0,0x48,0x8b,0xd1,0xc1,0xe8,0x13,0x41,0xba,0x00,0x02,0x00,0x00,0x41,0xbb,0xff,0xfd,0x00,0x00,0xa8,0x01,0x75,0x1b,0x0f,0xb7,0x41,0x2c,0x66,0x41,0x2b,0xc2,0x66,0x41,0x85,0xc3,0x74,0x0d},
            {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x44,0x0f,0xb6,0xc2,0x8b,0x49,0x30,0x41,0xb9,0x00,0x02,0x00,0x00,0x8b,0xc1,0x41,0xba,0xff,0xfd,0x00,0x00,0xc1,0xe8,0x13,0xa8,0x01,0x75,0x1a,0x0f,0xb7,0x43,0x2c,0x66,0x41,0x2b,0xc1,0x66,0x41,0x85,0xc2,0x74,0x0c}}}},
        {"destination marker refresh",RefreshRva,{0x48,0x85,0xd2,0x74,0x53,0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x02,0x48,0x8b,0xda,0x48,0x8b,0xf9,0x48,0x85,0xc0,0x74,0x0f,0x80,0x78,0x46,0x01,0x75,0x09},
            {{"xbox",{0x48,0x8b,0x03,0x48,0x85,0xc0,0x74,0x0f,0x80,0x78,0x46,0x01,0x75,0x09,0xf7,0x40,0x74,0x00,0x00,0x40,0x00,0x75,0x22,0x48,0x8d,0x4b,0x10,0xe8,-1,-1,-1,-1,0x83,0x78,0x08,0x00,0x74,0x13,0x8b,0x43,0x30,0xc1,0xe8,0x04,0xa8,0x01,0x75,0x09,0x48,0x8b,0x4f,0x20,0xe8,-1,-1,-1,-1}}}},
    };
    return t;
}
std::string verify(const discovery::Sampler& s){static codepins::Once once;return once.verify(s,pins());}
std::function<void(uint64_t,bool)> nativeSet(const discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the order hide setter requires the game");
#else
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    const uint64_t at=s.base+SetRva;
    return [at](uint64_t info,bool hide){reinterpret_cast<void(*)(uint64_t,uint8_t)>(at)(info,hide?1:0);};
#endif
}
}
