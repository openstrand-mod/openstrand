#include "catchfeed.h"
#include "image.h"
#include "codepatch.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <utility>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::catchfeed {
std::optional<Kind> kindOf(uint32_t hash){
    switch(hash){
#ifndef MUTANT_CATCHFEED_HASH_SWAPPED
    case SpawnHash:return Kind::Spawn;
    case GoneHash:return Kind::Gone;
#else
    case SpawnHash:return Kind::Gone;
    case GoneHash:return Kind::Spawn;
#endif
    case DefeatHash:return Kind::Defeat;
    case AnnihilateHash:return Kind::Annihilate;
    default:return std::nullopt;
    }
}
const char* name(Kind k){
    switch(k){case Kind::Spawn:return "spawn";case Kind::Defeat:return "defeat";case Kind::Annihilate:return "annihilate";case Kind::Gone:return "gone";}
    return "?";
}

Rec parseRecord(const uint8_t* r){
    Rec c;std::memcpy(&c.id,r+game::CatcherRecord::Id,4);c.type=r[game::CatcherRecord::Type];c.active=r[game::CatcherRecord::Ended]==0;return c;
}
std::optional<std::vector<Rec>> readRecords(const discovery::Sampler& s,mod::ImageBase base){
    uint64_t manager=0,records=0;int32_t n=0;
    if(!s.read(base+game::DSCatcherManager::Slot,&manager,8)||!manager||!s.read(manager+game::DSCatcherManager::RecordCount,&n,4)||n<0||n>64)return std::nullopt;
    std::vector<Rec> out;
    if(n==0)return out;
    if(!s.read(manager+game::DSCatcherManager::Records,&records,8)||!records)return std::nullopt;
    for(int32_t i=0;i<n;++i){
        uint8_t r[game::CatcherRecord::Stride];
        if(!s.read(records+game::CatcherRecord::Stride*uint64_t(i),r,sizeof r))return std::nullopt;
        Rec c=parseRecord(r);uint64_t t=0;
        std::memcpy(&t,r+game::CatcherRecord::Territory,8);
        if(c.active&&t>=0x10000&&!s.read(t+game::DSCatcherTerritoryLocator::UUID,c.territory.data(),16))c.territory={};
        out.push_back(c);
    }
    return out;
}

Feed::Track* Feed::find(uint32_t id){for(auto& t:tracks_)if(t.id==id)return &t;return nullptr;}
size_t Feed::live() const {size_t n=0;for(auto& t:tracks_)n+=t.emitted;return n;}
bool Feed::tracking(uint32_t id) const {for(auto& t:tracks_)if(t.id==id)return true;return false;}
void Feed::rememberEnded(uint32_t id){
    if(ended_.size()>=Recent)ended_.erase(ended_.begin());
    ended_.push_back(id);
}
bool Feed::recentlyEnded(uint32_t id) const {return std::find(ended_.begin(),ended_.end(),id)!=ended_.end();}
void Feed::emit(Kind kind,Source source,const Track& t,uint32_t hash,uint64_t now,bool late){
    Edge e;e.kind=kind;e.source=source;e.id=t.id;e.type=t.type;e.late=late;e.defeated=t.defeated;e.annihilated=t.annihilated;
#ifdef MUTANT_CATCHFEED_GONE_FORGETS_REASON
    if(kind==Kind::Gone)e.defeated=e.annihilated=false;
#endif
    e.hash=hash;e.atMs=now;e.territory=t.territory;
    edges_.push_back(e);
    for(auto& l:listeners_)l(e);
}

void Feed::step(const std::vector<Event>& events,const std::vector<Rec>* recs,uint64_t now){
    for(const Event& ev:events){
        ++c_.notifies;
        const auto kind=kindOf(ev.hash);
        if(!kind){++c_.others;c_.lastOther=ev.hash;continue;}
        Track* t=find(ev.id);
        if(*kind==Kind::Spawn){
#ifndef MUTANT_CATCHFEED_DUPLICATE_SPAWN
            if(t){++c_.duplicates;continue;}
#else
            if(t&&t->emitted){emit(Kind::Spawn,Source::Notify,*t,ev.hash,now);continue;}
            if(t)continue;
#endif
            if(tracks_.size()>=MaxTracks){++c_.overflow;continue;}
            Track n;n.id=ev.id;
#ifdef MUTANT_CATCHFEED_SPAWN_UNCONFIRMED
            n.emitted=true;tracks_.push_back(n);emit(Kind::Spawn,Source::Notify,n,ev.hash,now);++c_.spawns;
            ended_.erase(std::remove(ended_.begin(),ended_.end(),ev.id),ended_.end());
            continue;
#endif
            tracks_.push_back(n);
            ended_.erase(std::remove(ended_.begin(),ended_.end(),ev.id),ended_.end());   // a respawn of an id is a new life
            continue;
        }
        if(!t){
            // The spawn was never seen: the feed started in the fight, or the track was dropped. A key that ended a moment ago is
            // the same end again.
#ifndef MUTANT_CATCHFEED_NO_RECENT
            if(recentlyEnded(ev.id)){++c_.duplicates;continue;}
#endif
            Track ghost;ghost.id=ev.id;ghost.defeated=*kind==Kind::Defeat;ghost.annihilated=*kind==Kind::Annihilate;
            ++c_.late;
#ifndef MUTANT_CATCHFEED_LATE_DROPPED
            emit(*kind,Source::Notify,ghost,ev.hash,now,true);
#endif
            if(*kind==Kind::Gone)rememberEnded(ev.id);
            (*kind==Kind::Defeat?c_.defeats:*kind==Kind::Annihilate?c_.annihilates:c_.gones)++;
            continue;
        }
        if(*kind==Kind::Defeat||*kind==Kind::Annihilate){
            if(*kind==Kind::Defeat)t->defeated=true;else t->annihilated=true;
            if(t->emitted){emit(*kind,Source::Notify,*t,ev.hash,now);(*kind==Kind::Defeat?c_.defeats:c_.annihilates)++;}
            continue;   // still pending: the mark is said when the record confirms the track
        }
        // Gone
        if(!t->emitted){++c_.ignored;tracks_.erase(tracks_.begin()+(t-tracks_.data()));continue;}   // ended before its record was ever seen
        emit(Kind::Gone,Source::Notify,*t,ev.hash,now);++c_.gones;rememberEnded(ev.id);
        tracks_.erase(tracks_.begin()+(t-tracks_.data()));
    }
    if(!recs){
        // No records to confirm against: a Spawn notify is taken as it is.
        for(auto& t:tracks_)if(!t.emitted){
            t.emitted=true;emit(Kind::Spawn,Source::Notify,t,SpawnHash,now);++c_.spawns;
            if(t.defeated){emit(Kind::Defeat,Source::Notify,t,DefeatHash,now);++c_.defeats;}
            if(t.annihilated){emit(Kind::Annihilate,Source::Notify,t,AnnihilateHash,now);++c_.annihilates;}
        }
        return;
    }
    for(const Rec& r:*recs){
        if(!r.active){ended_.erase(std::remove(ended_.begin(),ended_.end(),r.id),ended_.end());continue;}   // its end is complete: the id may be used again
        Track* t=find(r.id);
        if(!t){
            // The notify ended it but the game's own cleanup has not marked the record yet: not a new fight.
#ifndef MUTANT_CATCHFEED_ENDED_RESPAWNS
            if(recentlyEnded(r.id))continue;
#endif
            if(tracks_.size()>=MaxTracks){++c_.overflow;continue;}
            Track n;n.id=r.id;n.type=r.type;n.territory=r.territory;n.emitted=true;tracks_.push_back(n);
            ended_.erase(std::remove(ended_.begin(),ended_.end(),r.id),ended_.end());
            emit(Kind::Spawn,Source::Records,tracks_.back(),0,now);++c_.spawns;++c_.recordSpawns;
            continue;
        }
        t->type=r.type;t->territory=r.territory;t->passes=0;
        if(!t->emitted){
            t->emitted=true;emit(Kind::Spawn,Source::Notify,*t,SpawnHash,now);++c_.spawns;
            if(t->defeated){emit(Kind::Defeat,Source::Notify,*t,DefeatHash,now);++c_.defeats;}
            if(t->annihilated){emit(Kind::Annihilate,Source::Notify,*t,AnnihilateHash,now);++c_.annihilates;}
        }
    }
    for(size_t i=0;i<tracks_.size();){
        Track& t=tracks_[i];
        bool running=false;for(const Rec& r:*recs)if(r.id==t.id&&r.active)running=true;
        if(running){++i;continue;}
        if(t.emitted){
            // A running fight whose record ended or went: it is gone, whether or not the notify said so.
#ifndef MUTANT_CATCHFEED_RECORD_GONE_SILENT
            emit(Kind::Gone,Source::Records,t,0,now);
#endif
            ++c_.gones;++c_.recordGones;rememberEnded(t.id);
            tracks_.erase(tracks_.begin()+i);continue;
        }
#ifndef MUTANT_CATCHFEED_PENDING_KEPT
        if(++t.passes>=PendingPasses){++c_.ignored;tracks_.erase(tracks_.begin()+i);continue;}
#endif
        ++i;
    }
}

namespace {
uint32_t validActorId21(uint32_t id){
    if(!id)return 0;
    const uint32_t id21=id&game::GameActor::NoActor;
    return (!id21||id21==game::GameActor::NoActor)?0:id21;
}
}
OutcomeTracker::Entry* OutcomeTracker::find(uint32_t id21){
    for(auto& e:entries_)if(e.id21==id21)return &e;
    return nullptr;
}
const OutcomeTracker::Entry* OutcomeTracker::find(uint32_t id21) const {
    for(auto& e:entries_)if(e.id21==id21)return &e;
    return nullptr;
}
void OutcomeTracker::prune(uint64_t nowMs){
    entries_.erase(std::remove_if(entries_.begin(),entries_.end(),[nowMs](const Entry& e){
        return e.gone&&nowMs>=e.atMs&&nowMs-e.atMs>=GoneKeepMs;
    }),entries_.end());
}
OutcomeTracker::Entry& OutcomeTracker::upsert(uint32_t id21,uint64_t nowMs){
    if(Entry* e=find(id21))return *e;
    if(entries_.size()>=MaxEntries)prune(nowMs);
    if(entries_.size()>=MaxEntries){
        auto it=std::find_if(entries_.begin(),entries_.end(),[](const Entry& e){return e.gone;});
        entries_.erase(it!=entries_.end()?it:entries_.begin());
    }
    entries_.push_back(Entry{id21,Outcome::Unknown,false,nowMs});
    return entries_.back();
}
void OutcomeTracker::onEdge(const Edge& edge){
    const uint32_t id21=validActorId21(edge.id);
    if(!id21)return;
    if(edge.kind==Kind::Spawn){
#ifndef MUTANT_CATCHFEED_OUTCOME_STALE_RESPAWN
        entries_.erase(std::remove_if(entries_.begin(),entries_.end(),[id21](const Entry& e){return e.id21==id21;}),entries_.end());
#endif
        return;
    }
    if(edge.kind==Kind::Annihilate||(edge.kind==Kind::Gone&&edge.annihilated)){
        Entry& e=upsert(id21,edge.atMs);
        e.outcome=Outcome::Annihilated;
        if(edge.kind==Kind::Gone)e.gone=true;
        e.atMs=edge.atMs;
        return;
    }
    if(edge.kind==Kind::Defeat||(edge.kind==Kind::Gone&&edge.defeated)){
        Entry& e=upsert(id21,edge.atMs);
#ifndef MUTANT_CATCHFEED_ANNIHILATE_OVERRIDDEN
        if(e.outcome!=Outcome::Annihilated)e.outcome=Outcome::Defeated;
#else
        e.outcome=Outcome::Defeated;
#endif
        if(edge.kind==Kind::Gone)e.gone=true;
        e.atMs=edge.atMs;
        return;
    }
    if(edge.kind==Kind::Gone){
#ifdef MUTANT_CATCHFEED_PLAIN_GONE_DEFEATS
        Entry& e=upsert(id21,edge.atMs);
        e.outcome=Outcome::Defeated;e.gone=true;e.atMs=edge.atMs;
#else
        if(Entry* e=find(id21)){e->gone=true;e->atMs=edge.atMs;}
#endif
    }
}
Outcome OutcomeTracker::outcome(uint32_t id,uint64_t nowMs) const {
    const uint32_t id21=validActorId21(id);
    if(!id21)return Outcome::Unknown;
    const Entry* e=find(id21);
    if(!e)return Outcome::Unknown;
#ifndef MUTANT_CATCHFEED_OUTCOME_EXPIRE_KEPT
    if(e->gone&&nowMs>=e->atMs&&nowMs-e->atMs>=GoneKeepMs)return Outcome::Unknown;
#endif
    return e->outcome;
}

// ---- The hook ---------------------------------------------------------------------------------------------------------
codepins::Table pins(){
    codepins::Table t={
        // The entry (38 bytes; the rip displacement of the stack cookie is any), where the 12 bytes are stolen.
        {"catcher notify",NotifyRva,{0x40,0x55,0x53,0x41,0x56,0x41,0x57,0x48,0x8d,0x6c,0x24,0x88,0x48,0x81,0xec,0x78,0x01,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,
                                     0x48,0x33,0xc4,0x48,0x89,0x45,0x48,0x48,0x63,0x81,0x88,0x00,0x00,0x00},
            // The Xbox build: the same function (manager, id, hash, extra; the 0x88 record count, +0x90 records, +0x110 stride, the
            // four hash compares) with other registers: the hash lives in edi, so the 12 stolen bytes are other whole instructions.
            {{"xbox",{0x40,0x55,0x57,0x41,0x56,0x41,0x57,0x48,0x8d,0x6c,0x24,0xc9,0x48,0x81,0xec,0x88,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,
                      0x48,0x33,0xc4,0x48,0x89,0x45,0xff,0x48,0x63,0x81,0x88,0x00,0x00,0x00}}}},
        // The record search by id (record +0x20, stride 0x110) and the id the posted message carries.
        {"catcher notify record search",0x2a1c11f,{0x4d,0x8b,0x8f,0x90,0x00,0x00,0x00,0x48,0x8b,0xd0,0x41,0x8b,0xca,0x49,0x8d,0x41,0x20,0x44,0x39,0x30,0x74,0x16,0x41,0xff,0xc0,0x48,0xff,0xc1,0x48,0x05,0x10,0x01,0x00,0x00}},
        {"catcher notify DEFEAT",0x2a1c1ce,{0x81,0xfb,0x9d,0x5a,0x8f,0x4c,0x0f,0x87,0x6e,0x01,0x00,0x00,0x74,0x23},
            {{"xbox",{0x81,0xff,0x9d,0x5a,0x8f,0x4c,0x0f,0x87,-1,-1,-1,-1,0x74,0x23}}}},   // with the branch after it: the compare alone is in 3 places
        {"catcher notify ANNIHILATE",0x2a1c1dc,{0x81,0xfb,0x80,0xb8,0x3d,0x03},{{"xbox",{0x81,0xff,0x80,0xb8,0x3d,0x03}}}},
        {"catcher notify GONE",0x2a1c1f4,{0x81,0xfb,0x93,0x73,0xc5,0x2f,0xe9,0x63,0x01,0x00,0x00},
            {{"xbox",{0x81,0xff,0x93,0x73,0xc5,0x2f,0xe9,-1,-1,-1,-1}}}},   // the compare alone is in 6 places
        {"catcher notify SPAWN",0x2a1c35c,{0x81,0xfb,0xd5,0x9e,0xdb,0x63},{{"xbox",{0x81,0xff,0xd5,0x9e,0xdb,0x63}}}},
    };
#ifdef MUTANT_CATCHFEED_XBOX_BYTES
    for(auto& p:t)p.builds.clear();   // the mutant: the Xbox build is held to the pinned bytes
#endif
    return t;
}
std::string verify(const discovery::Sampler& s){
    static codepins::Once once;
#ifndef MUTANT_CATCHFEED_PINS_UNCHECKED
    const auto why=once.verify(s,pins());
#else
    const std::string why;(void)s;
#endif
    return why.empty()?std::string():"the catcher notify: "+why;
}

namespace {
Ring<64> ring;
std::atomic<bool> armedFlag{false},hooked{false};
std::atomic<uint64_t> callCount{0};
}
bool installed(){return hooked.load();}
void arm(bool on){armedFlag.store(on);}
std::vector<Event> drain(){std::vector<Event> out;Event e;while(ring.pop(e))out.push_back(e);return out;}
uint64_t calls(){return callCount.load();}
unsigned lost(){return ring.lost();}

#ifdef _WIN32
namespace {
uint8_t* trampoline=nullptr;
codepatch::Group entry("catchfeed");
using NotifyFn=uint64_t(*)(uint64_t,uint64_t,uint64_t,uint64_t);
// Any game thread, any time: nothing here may block, allocate or touch the game.
uint64_t detour(uint64_t manager,uint64_t id,uint64_t hash,uint64_t extra){
    if(armedFlag.load(std::memory_order_relaxed))
    {callCount.fetch_add(1,std::memory_order_relaxed);ring.push(Event{uint32_t(id),uint32_t(hash)});}
    return reinterpret_cast<NotifyFn>(trampoline)(manager,id,hash,extra);
}
}
void install(discovery::Sampler& s){
    if(installed())return;
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    const uint64_t at=s.base+NotifyRva;
    uint8_t stolen[Stolen];
    if(!s.readStrict(at,stolen,Stolen))throw std::runtime_error("the catcher notify's entry is not readable");
    // The stolen bytes, then `jmp [rip]` to the rest of the function. A piece taken once and rewritten on each install: a game
    // thread can still be returning through it after shutdown put the entry back.
    if(!trampoline)trampoline=codepatch::arena().take(32);
    if(!trampoline)throw std::runtime_error("no memory for the catcher notify trampoline");
    std::memcpy(trampoline,stolen,Stolen);
    const auto back=codepatch::jump(codepatch::Jump::Ind14,reinterpret_cast<uint64_t>(trampoline)+Stolen,at+Stolen);
    std::memcpy(trampoline+Stolen,back.data(),back.size());codepatch::process().flush(trampoline,Stolen+back.size());
    // mov rax,detour; jmp rax: rax is free at a function's entry (it is not an argument register).
    std::string why;
    if(!entry.apply({codepatch::code("notify entry",at,codepatch::jump(codepatch::Jump::Rax12,at,reinterpret_cast<uint64_t>(&detour)),std::vector<uint8_t>(stolen,stolen+Stolen))},why))
        throw std::runtime_error(why);
    hooked=true;
}
void uninstall(){
    if(!hooked.exchange(false))return;
    armedFlag=false;entry.restore();
}
#else
void install(discovery::Sampler&){throw std::runtime_error("the catcher notify hook requires the game");}
void uninstall(){hooked=false;armedFlag=false;}
#endif
}
