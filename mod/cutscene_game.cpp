#include "cutscene_game.h"
#include "../common/hash.h"
#include "codepins.h"
#include <algorithm>
#include <cstring>
#include <cmath>
namespace mod::cutscene {
namespace {
uint64_t hash(const void* bytes,size_t n,uint64_t h=common::Fnv64Basis){
    return common::fnv1a64Bytes(bytes,n,h);
}
uint64_t number(uint64_t h,uint64_t v){for(unsigned i=0;i<8;++i){uint8_t b=uint8_t(v>>(i*8));h=hash(&b,1,h);}return h;}
uint64_t key(uint64_t h,bool fallback){
    // The domain bit survives keyOf's 62-bit wire mask. UUID and fallback keys cannot collide.
    h&=(uint64_t(1)<<61)-1;if(!h)h=1;
#ifndef MUTANT_CUTGAME_DOMAIN
    if(fallback)h|=uint64_t(1)<<61;
#else
    (void)fallback;
#endif
    return h;
}
bool safe(const Scene& s){return s.active&&s.id&&s.skippable&&!s.loading&&!s.choice;}
}
const char* sourceName(IdSource s){switch(s){case IdSource::MovieUuid:return "movie-uuid";case IdSource::SequenceUuid:return "sequence-uuid";
    case IdSource::StorySegment:return "story-order-segment-fallback";default:return "unknown";}}
void GroupView::hear(const groupevents::Answer& a,double nowMs){
    if(!a.read)return;
    std::set<int64_t> present;
    for(auto& e:a.events){if(e.kind!="cutscene"||e.party<=0||e.data.size()!=4)continue;
        const double flags=e.data[1];if(!std::isfinite(flags)||std::floor(flags)!=flags||flags<0||flags>127)continue;
#ifndef MUTANT_CUTGAME_VIEW
        if(e.own)host=(int(flags)&world::cutscene::FlagHost)!=0;
#else
        host=(int(flags)&world::cutscene::FlagHost)!=0;
#endif
        present.insert(e.party);gone.erase(e.party);
        // In the cutscene (in, voted, waiting, skipping): a member of the together view; left: out of it.
        if(!e.own&&e.key>0){
            const bool in=e.value>=1&&e.value<=4;
#ifdef MUTANT_CUTGAME_TOGETHER_IN
            if(!in||true)
#else
            if(in)
#endif
            {auto& f=first_[e.party];if(f.first!=uint64_t(e.key))f={uint64_t(e.key),nowMs};
                cutstate::Together::Member m;m.party=e.party;m.key=uint64_t(e.key);m.firstMs=f.second;m.heardMs=nowMs;
                const int kind=int(flags)&3;m.kind=kind==0?cutstate::Kind::Movie:cutstate::Kind::Cutscene;
                together.say(m);}
            else{together.leave(e.party);first_.erase(e.party);}
        }
    }
    if(a.full){for(auto party:parties_)if(!present.count(party)){gone.insert(party);together.leave(party);first_.erase(party);}parties_=present;}
    else parties_.insert(present.begin(),present.end());
    while(gone.size()>PeersMax)gone.erase(gone.begin());
}
uint64_t sequenceId(const std::array<uint8_t,16>& uuid,Kind kind){return key(number(hash(uuid.data(),uuid.size()),unsigned(kind)),false);}
void Identify::root(const std::array<uint8_t,16>* guid){
    bool zero=true;if(guid)for(auto b:*guid)if(b)zero=false;
    // A zero or missing root keeps the last one while the scene lasts (the resource is not loaded for a moment); sample() drops it with the scene.
    if(guid&&!zero){root_=*guid;rootKnown_=true;}
#ifdef MUTANT_CUTGAME_ROOT_ZERO
    else if(guid){root_=*guid;rootKnown_=true;}
#endif
}
void Identify::expectRoot(uint64_t waitMs){rootWaitMs_=waitMs;}
void Identify::orders(const std::vector<mod::orders::Order>& rows){
    // Stable row order for simultaneous changes, independent of native table iteration order.
    std::map<uint64_t,mod::orders::Order> sorted;for(auto& o:rows)if(mod::orders::story(o))sorted[o.id]=o;
    for(auto& [id,o]:sorted){auto f=orders_.find(id);
        if(f!=orders_.end()&&(f->second.state!=o.state||f->second.result!=o.result)){
            story_=number(number(number(common::Fnv64Basis,id),o.state),o.result);
        }
        orders_[id]=o;
    }
}
Scene Identify::sample(const State& s,uint64_t now){
    Scene out;const auto flags=s.ui.flags|s.ui.next;
    out.loading=!s.ui.flagsKnown||bool(flags&ui::LoadingMask);
    out.choice=s.ui.menuKnown&&s.ui.page&&s.ui.pageId==6;
    const auto scene=s.ui.flags&(ui::bit(18)|ui::bit(19)|ui::bit(20)|ui::bit(6));
    // The terminal, the cuff links and the results set the Cutscene bit too (live, two games): a screen the player works in is no scene.
    // The hand-in animation at the terminal has no page and no screen flag of its own, and is one.
    bool screen=flags&(ui::bit(5)|ui::bit(11));
    if(s.ui.menuKnown&&s.ui.page&&s.ui.pageId!=2&&s.ui.pageId!=4&&s.ui.pageId!=5&&s.ui.pageId!=6)screen=true;
#ifdef MUTANT_CUTGAME_SCREEN
    screen=false;
#endif
#ifndef MUTANT_CUTGAME_PERSONAL
    screen=screen||bool(flags&(ui::bit(31+11)|ui::bit(31+12)|ui::bit(9)|ui::bit(14)|ui::bit(13)));
#endif
    out.active=s.ui.flagsKnown&&scene&&!out.loading&&!screen;
    out.kind=(scene&ui::bit(18))?Kind::Movie:(scene&ui::bit(20))?Kind::Acting:Kind::Realtime;
    out.pageReady=s.ui.menuKnown&&s.ui.page&&(s.ui.pageId==2||(s.ui.pageId==5&&s.fast.bits&&(*s.fast.bits&1)));
    out.paused=(flags&ui::PausedMask)&&!out.pageReady;
#ifdef MUTANT_CUTGAME_PAGE
    out.pageReady=s.ui.menuKnown&&s.ui.page&&(s.ui.pageId==2||s.ui.pageId==5);
#endif
    if(!out.active){
        if(!out.loading&&s.ui.flagsKnown&&!(flags&(ui::StoppingMask|ui::CutsceneMask)))segment_=0;
        rootKnown_=false;previous_=out;resourceKnown_=false;loading_=out.loading;pending_=false;return out;
    }
    const Identity* resource=nullptr;
    // The identity a scene carries: a movie's resource, or (a real-time scene) the root of the sequence behind the player's entity
    // when the reader (cutstate.h) gave one this tick. Everything else is the labelled fallback.
    const std::array<uint8_t,16>* uuid=nullptr;
    if(out.kind==Kind::Movie){
        // GameMovie's resource was readable throughout the observed Movie intervals. Current direct request wins
        // when present; the menu's resource covers MovieMenu playback; requested is the direct GameMovie fallback.
        resource=s.requested.known?&s.requested:s.current.known?&s.current:s.menuMovie.known?&s.menuMovie:nullptr;
        if(resource){out.source=IdSource::MovieUuid;uuid=&resource->uuid;}
    }
    if(out.kind==Kind::Movie&&!resource){out.active=false;previous_=out;pending_=false;return out;}
    // The conditional master is not a verified scene/player root listing all playing sequences. Do not select a
    // seemingly playing child from it: real-time identity uses the player's own root (cutstate.h) when it is known, and
    // else the explicitly labelled fallback.
#ifndef MUTANT_CUTGAME_ROOT_IGNORED
    if(out.kind!=Kind::Movie&&rootKnown_){uuid=&root_;out.source=IdSource::SequenceUuid;}
#endif
    if(!uuid)out.source=IdSource::StorySegment;
    std::set<std::array<uint8_t,16>> seen;
    for(auto& seq:s.sequences)if(seq.playing&&*seq.playing&&seq.resource.known)seen.insert(seq.resource.uuid);
    uint64_t fingerprint=0;for(auto& uuid:seen)fingerprint=hash(uuid.data(),uuid.size(),fingerprint);
    bool changed=!previous_.active||previous_.kind!=out.kind||previous_.source!=out.source||resourceKnown_!=bool(uuid)
        ||(uuid&&resource_!=*uuid)||(!uuid&&fingerprint_!=fingerprint)||loading_;
#ifdef MUTANT_CUTGAME_SEGMENT
    changed=!previous_.active;
#endif
    out.skippable=!(flags&(ui::bit(52)|ui::LoadingMask))&&!out.choice;
    for(auto& p:s.policies)if(p.behavior&&*p.behavior==2)out.skippable=false;
#ifdef MUTANT_CUTGAME_POLICY
    out.skippable=true;
#endif
    // The fallback id numbers the segments of a chain, so both games must count the same ones. A state that lasts one
    // frame (live: between the load after a skipped scene and the next movie, sampled by one game of two) would take a
    // number in that game only, and every later fallback id of the chain would differ: no vote could be counted. A new
    // fallback segment therefore counts once it held settleMs_; until then the scene before it (or none) stays.
    if(changed&&!uuid&&settleMs_){
        const uint64_t sig=number(number(fingerprint,unsigned(out.kind)),story_);
        if(!pending_||pendingSig_!=sig){pending_=true;pendingSig_=sig;pendingAt_=now;}
#ifndef MUTANT_CUTGAME_SETTLE
        if(now-pendingAt_<settleMs_+rootWaitMs_){
            if(previous_.active){out.id=previous_.id;out.occurrence=previous_.occurrence;out.kind=previous_.kind;out.source=previous_.source;}
            else{out.active=false;out.source=IdSource::None;}
            return out;
        }
#endif
    }
    pending_=false;
    if(changed){++segment_;++occurrence_;}
    out.occurrence=occurrence_;resourceKnown_=bool(uuid);fingerprint_=fingerprint;if(uuid)resource_=*uuid;
    if(uuid)out.id=sequenceId(*uuid,out.kind);
    else out.id=key(number(number(story_,segment_),unsigned(out.kind)),true);
#ifdef MUTANT_CUTGAME_STORY
    if(!uuid)out.id=key(number(number(0,segment_),unsigned(out.kind)),true);
#endif
    previous_=out;loading_=false;return out;
}
bool MenuHook::valid(const Memory& m) const {
    uint64_t vt=0;return object_&&m.read(object_,&vt,8)&&vt==copy();
}
bool MenuHook::install(const Memory& m,uint64_t obj,uint64_t vt,uint64_t update,uint64_t destroy,uint64_t thunk,uint64_t dying){
    if(object_){if(object_==obj)return valid(m);if(!restore(m))return false;}
    uint64_t seen=0;if(!obj||!m.read(obj,&seen,8))return false;
#ifndef MUTANT_CUTGAME_VTABLE
    if(seen!=vt)return false;
#endif
    if(vt<8||!m.read(vt-8,table_.data(),sizeof table_)||table_[Update+1]!=update||table_[Destroy+1]!=destroy)return false;
    for(size_t i=1;i<table_.size();++i)if(!m.executable(table_[i],1))return false;
    vtable_=vt;object_=obj;
    // Preserve native entries separately: copy lives in this object, originals needed by both thunks.
    originalUpdate_=table_[Update+1];originalDestroy_=table_[Destroy+1];
    table_[Update+1]=thunk;table_[Destroy+1]=dying;
    auto address=copy();if(!m.write(obj,&address,8)){object_=0;return false;}return true;
}
bool MenuHook::restore(const Memory& m){
    if(!object_)return true;
    uint64_t seen=0;const bool read=m.read(object_,&seen,8);
    // Never restore through another owner's vtable, an already freed allocation, or a reconstructed object.
    bool ok=true;
#ifndef MUTANT_CUTGAME_RESTORE
    if(read&&seen==copy())ok=m.write(object_,&vtable_,8);
#endif
    if(ok)object_=0;
    return ok;
}
void MenuHook::died(const Memory& m){restore(m);object_=0;}
bool MenuHook::request(const Memory& m,uint64_t skip,uint64_t klass,bool allow,bool held,const std::function<void()>& vote,const std::function<bool()>& again){
#ifndef MUTANT_CUTGAME_REENTRANT
    if(busy_)return true;
#endif
    struct Busy{bool& b;Busy(bool& x):b(x){b=true;}~Busy(){b=false;}} guard(busy_);
    if(!valid(m))return false;
    uint64_t vt=0;uint8_t bits=0;if(!skip||!m.read(skip,&vt,8)||vt!=klass||!m.read(skip+0x20,&bits,1))return false;
#ifdef MUTANT_CUTGAME_ALLOWED
    allow=false;held=false;
#endif
    if(!(bits&2)||allow||held)return true;
    vote();
    // The vote that decides it: the request of this very press goes through, instead of the page closing under a skip asked from outside
    // (live: the mod's own opening of the page failed while it closed).
#ifndef MUTANT_CUTGAME_DECIDING
    if(again&&again())return true;
#endif
    // The request goes (bit 1), and the pause page with it (bit 0: what the game's own Continue clears): the vote is cast, the player
    // sees the scene go on instead of a page that does nothing.
    uint8_t cleared=uint8_t(bits&~3u);
#ifdef MUTANT_CUTGAME_CONTINUE
    cleared=uint8_t(bits&~2u);
#endif
#ifdef MUTANT_CUTGAME_BITS
    cleared=0;
#endif
#ifndef MUTANT_CUTGAME_REQUEST
    if(!m.write(skip+0x20,&cleared,1))return false;
#endif
    return true;
}
bool MenuHook::dispatch(const std::function<bool()>& filter,const std::function<void()>& original){
    bool ok=true;const bool nested=dispatching_;
    struct Leave{bool& b;bool nested;~Leave(){if(!nested)b=false;}} leave{dispatching_,nested};
    if(!nested){dispatching_=true;try{ok=filter();}catch(...){ok=false;}}
#ifndef MUTANT_CUTGAME_ORIGINAL
    original();
#endif
    return ok;
}
bool Trigger::ask(const Scene& s){
    if(!safe(s))return false;
    if(id_!=s.id||occurrence_!=s.occurrence){reset();id_=s.id;occurrence_=s.occurrence;}
    if(pending_)return true;
    if(attempts_>=2)return false;
    pending_=true;return true;
}
void Trigger::tick(const Scene& s,uint64_t now,const Ops& ops){
    constexpr unsigned limit=
#ifdef MUTANT_CUTGAME_TRIGGER_TRIES
        4;
#else
        2;
#endif
    if(!pending_)return;
#ifndef MUTANT_CUTGAME_TRIGGER_ID
    if(s.id!=id_||s.occurrence!=occurrence_){reset();return;}
#endif
#ifndef MUTANT_CUTGAME_TRIGGER_GATE
    if(!safe(s)){pending_=false;return;}
#endif
#ifndef MUTANT_CUTGAME_BUSY
    // The page is opening or closing (a vote just closed it): wait, uncounted, until it has been gone for a moment.
    if(s.paused){busyAt_=now;if(!queued_&&!waiting_)return;}
    else if(busyAt_&&!waiting_&&!queued_&&now<busyAt_+1500)return;
#endif
    if(queued_){if(now>=at_&&now-at_>=SkipAckMs){pending_=false;waiting_=false;queued_=false;}return;}
    if(waiting_&&now>=at_&&now-at_>=SkipAckMs){waiting_=false;if(attempts_>=limit){pending_=false;return;}}
    if(!waiting_){
        if(attempts_>=limit){pending_=false;return;}
        ++attempts_;at_=now;waiting_=true;
        // Even if the page is already present, dispatch on the next callback after validating it again.
        if(!s.pageReady&&(!ops.open||!ops.open())){waiting_=false;if(attempts_>=limit)pending_=false;}
        return;
    }
    if(s.pageReady){if(ops.skip&&ops.skip()){queued_=true;at_=now;}else{waiting_=false;if(attempts_>=limit)pending_=false;}}
}
namespace native {
std::string demoSkipWhy(const discovery::Sampler& s){
    // The demo page's skip function (demo object, fade mode): the same bytes in both builds, and the same body (it takes the
    // UI hub by its getter, sets the byte at +0x28, and hands the object to the hub's skip with an id from the player's data).
    static const mod::codepins::Pin head{"cutscene demo skip function",0x3112570,
        {0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x0f,0xb6,0xda,0x48,0x8b,0xf9}};
#ifndef MUTANT_CUTGAME_DEMO_UNCHECKED
    return mod::codepins::compare(s,head);
#else
    (void)s;return {};
#endif
}
std::string skipWhy(const discovery::Sampler& s){
    using mod::codepins::Pin;
    static const Pin head{"cutscene skip function",0x327b090,{0x48,0x83,0xec,0x28,0xe8,0x07,0x75,0xd9,0xff},
        {{"xbox",{0x48,0x83,0xec,0x28,0xe8,-1,-1,-1,-1,0x48,0x8b,0x88,0xb0,0x02,0x00,0x00,0x48,0x83,0xc4,0x28,0xe9,-1,-1,-1,-1}}}};
    if(auto why=mod::codepins::compare(s,head);!why.empty())return why;
#ifndef MUTANT_CUTGAME_SKIP_TARGETS
    if(mod::codepins::buildName(s)=="xbox"){
        // The build's own function holds the two calls inline: the UI hub getter, then the jump to the function that marks the skip object.
        if(auto why=mod::codepins::reaches(s,"cutscene skip: the hub getter call",HubSkipGetterCall,1,5,mod::game::UIHub::Getter);!why.empty())return why;
        // That function (no pinned-build place: the pinned build marks in the skip function itself) sets bit 2 of the object's byte +0x20.
        static const mod::codepins::OnlyPin mark{"cutscene skip: the marking function",mod::image::BuildOnly{"xbox",0x38363d0},{0x48,0x83,0xec,0x28,0x80,0x49,0x20,0x02,0xe8}};
        if(auto why=mod::codepins::compare(s,mark);!why.empty())return why;
        if(mod::codepins::reachedAddress(s,HubSkipJump,1,5)!=s.base.only(mark.at))return "cutscene skip: the jump (0x327b0a4) does not reach the marking function";
    }
#endif
    return {};
}
}
}
