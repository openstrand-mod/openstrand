#include "cutscene.h"
#include <algorithm>
#include <cstring>
#include <iomanip>
#include <set>
#include <sstream>
namespace mod::cutscene {
namespace {
template<class T> std::optional<T> rd(const discovery::Sampler& s,uint64_t p,uint64_t off=0){
    T v{};if(!p||off>UINT64_MAX-p||!s.read(p+off,&v,sizeof v))return {};return v;
}
bool object(const discovery::Sampler& s,uint64_t p,uint64_t vt){
    auto v=rd<uint64_t>(s,p);
#ifdef MUTANT_CUTSCENE_CLASS
    return bool(v);
#else
    return v&&*v==s.base+vt;
#endif
}
uint64_t ptr(const discovery::Sampler& s,uint64_t p,uint64_t off=0){return rd<uint64_t>(s,p,off).value_or(0);}
// A global of the game: the image and a pinned-build RVA (image.h moves it to this build's place).
template<class T> std::optional<T> rd(const discovery::Sampler& s,const mod::ImageBase& image,uint64_t rva){return rd<T>(s,image+rva,0);}
uint64_t ptr(const discovery::Sampler& s,const mod::ImageBase& image,uint64_t rva){return rd<uint64_t>(s,image+rva,0).value_or(0);}
uint64_t handle(uint64_t h){
#ifdef MUTANT_CUTSCENE_HANDLE
    return h;
#else
    return h>=0x10020?h-0x20:0;
#endif
}
std::string name(const discovery::Sampler& s,uint64_t p,uint64_t off){
    auto a=ptr(s,p,off);if(a<0x10008)return "unknown";
    auto n=rd<uint32_t>(s,a-8);if(!n)return "unknown";
#ifndef MUTANT_CUTSCENE_NAME
    if(*n>MaxName)return "unknown(long)";
#endif
    // Even a broken length guard never allocates an attacker-controlled amount in a mutant.
    if(*n>MaxName+1)return "unknown(long)";
    std::string out(*n,'\0');if(*n&&!s.read(a,out.data(),out.size()))return "unknown";
    for(char& c:out)if(uint8_t(c)<0x21||uint8_t(c)>0x7e||c=='|'||c=='"')c='_';
    return out;
}
ui::State screen(const discovery::Sampler& s){
    // The UI reader's layout, with an additional MenuPage class check before decoding its String.
    ui::State r;auto state=ptr(s,s.base,game::DSGameState::Slot);
    if(object(s,state,game::DSGameState::Vtable)){
        auto now=rd<uint64_t>(s,state,ui::FlagsNow),next=rd<uint64_t>(s,state,ui::FlagsNext);
        if(now&&next){r.flagsKnown=true;r.flags=*now;r.next=*next;}
    }
    auto menu=ptr(s,s.base,game::Menu::Slot);if(!object(s,menu,ui::MenuVtable))return r;
    auto pages=ptr(s,menu,ui::MenuPages),layers=ptr(s,menu,ui::MenuLayers);
    if(!object(s,pages,ui::PagesVtable)||!object(s,layers,ui::LayersVtable))return r;
#ifndef MUTANT_CUTSCENE_OWNER
    if(ptr(s,pages,ui::Owner)!=menu)return r;
#endif
    auto page=rd<uint64_t>(s,pages,ui::PagesCurrent);auto phase=rd<uint32_t>(s,menu,ui::MenuPhase);
    auto a=rd<int32_t>(s,layers,ui::LayerCountA),b=rd<int32_t>(s,layers,ui::LayerCountB);
    if(!page||!phase||!a||!b||*a<0||*b<0)return r;
#ifndef MUTANT_CUTSCENE_BOUND
    if(*a>int32_t(ui::MaxLayers)||*b>int32_t(ui::MaxLayers))return r;
#endif
    r.menuKnown=true;r.menu=menu;r.pages=pages;r.layers=layers;r.page=*page;r.phase=*phase;r.layerA=*a;r.layerB=*b;
    if(!*page)return r;
    r.pageName="?";if(!object(s,*page,PageClass))return r;
    r.pageName=name(s,*page,ui::PageName);
    auto res=ptr(s,menu,ui::MenuResource);
    if(object(s,res,ui::ResourceVtable))if(auto slots=rd<std::array<uint64_t,ui::PageCount>>(s,res,ui::pageTable(s.base)))
        for(size_t i=0;i<slots->size();++i)if((*slots)[i]==*page){r.pageId=int(i);break;}
    return r;
}
Identity identity(const discovery::Sampler& s,uint64_t p,bool movie){
    Identity r;r.address=p;if(!object(s,p,movie?MovieResourceClass:SequenceResourceClass))return r;
    auto uuid=rd<std::array<uint8_t,16>>(s,p,8);if(!uuid)return r;r.uuid=*uuid;
    r.known=true;if(!movie)r.hash=rd<uint32_t>(s,p,0x20);
    r.name=name(s,p,movie?0x50:0x100);return r;
}
std::string hex(uint64_t v){std::ostringstream o;o<<std::hex<<v;return o.str();}
template<class T> std::string value(const std::optional<T>& v){return v?std::to_string(*v):"?";}
std::string id(const Identity& r){
    if(!r.address)return "?";
    if(!r.known)return "?@"+hex(r.address);
    std::ostringstream o;o<<std::hex<<std::setfill('0');for(auto b:r.uuid)o<<std::setw(2)<<unsigned(b);
    o<<"/hash="<<(r.hash?hex(*r.hash):"?")<<"/name=\""<<r.name<<'"';return o.str();
}
// Counted native arrays only, never an address-space scan. Copy before traversal; every target is class checked.
std::optional<std::vector<uint64_t>> list(const discovery::Sampler& s,uint64_t p,uint64_t count,uint64_t array,unsigned cap,unsigned stride){
    auto n=rd<int32_t>(s,p,count);auto a=rd<uint64_t>(s,p,array);if(!n||!a||*n<0)return {};
#ifndef MUTANT_CUTSCENE_BOUND
    if(unsigned(*n)>cap)return {};
#endif
    if(unsigned(*n)>cap+1)return {};
    std::vector<uint64_t> v(size_t(*n)*stride);
    if(!v.empty()&&(!*a||!s.read(*a,v.data(),v.size()*8)))return {};
    return v;
}
uint64_t resource(const discovery::Sampler& s,uint64_t seq){
    auto h=ptr(s,seq,0x58);auto flags=rd<uint64_t>(s,h,8);
    if(!flags)return 0;
#ifndef MUTANT_CUTSCENE_STREAM
    if(!(*flags&(uint64_t(1)<<59)))return 0;
#endif
    return ptr(s,ptr(s,h),0x20);
}
void sequences(const discovery::Sampler& s,State& out){
    out.master=rd<uint64_t>(s,s.base,Master);
    if(!out.master){out.sequencesComplete=false;return;}
    std::vector<uint64_t> todo;std::set<uint64_t> seen;unsigned examined=0;
    if(*out.master)todo.push_back(handle(*out.master));
    for(size_t i=0;i<todo.size();++i){
        auto p=todo[i];if(!seen.insert(p).second)continue;
        if(seen.size()>MaxSequences){out.sequencesComplete=false;break;}
        if(!object(s,p,SequenceClass)){out.sequencesComplete=false;continue;}
        Sequence r;r.address=p;r.parent=rd<uint64_t>(s,p,0x450);
        if(r.parent){*r.parent=handle(*r.parent);if(*r.parent)todo.push_back(*r.parent);}
        r.playing=rd<uint8_t>(s,p,0x341);r.frame=rd<int32_t>(s,p,0x378);r.end=rd<int32_t>(s,p,0x33c);
        r.pause=rd<int32_t>(s,p,0x3d8);r.a01=rd<uint8_t>(s,p,0xa01);r.a02=rd<uint8_t>(s,p,0xa02);
        r.resource=identity(s,resource(s,p),false);
        // Include an unreadable playing byte explicitly, rather than pretending the sequence stopped.
        if(!r.playing||*r.playing)out.sequences.push_back(r);
        auto children=list(s,p,0x430,0x438,MaxChildren,3);
        if(!children)out.sequencesComplete=false;
        else for(size_t c=0;c<children->size();c+=3)if((*children)[c]){
#ifndef MUTANT_CUTSCENE_CHILDREN
            todo.push_back(handle((*children)[c]));
#endif
        }
        auto events=list(s,p,0x3a8,0x3b0,MaxEvents,1);
        if(!events){out.eventsComplete=false;continue;}
        for(auto e:*events){
#ifndef MUTANT_CUTSCENE_BUDGET
            if(examined++>=MaxEvents||out.policies.size()>=MaxPolicies){out.eventsComplete=false;break;}
#else
            (void)examined;
#endif
            if(!object(s,e,SkipEventClass))continue;
            auto active=rd<int32_t>(s,e,0x34);if(!active){out.eventsComplete=false;continue;}
#ifndef MUTANT_CUTSCENE_ACTIVE
            if(*active!=1)continue;
#endif
            if(ptr(s,e,0x40)!=p){out.eventsComplete=false;continue;}
            SkipPolicy policy;policy.event=e;policy.sequence=p;auto res=ptr(s,e,0x38);policy.resource.address=res;
            if(object(s,res,SkipResourceClass)){
                auto uuid=rd<std::array<uint8_t,16>>(s,res,8);policy.resource.known=bool(uuid);if(uuid)policy.resource.uuid=*uuid;
                policy.behavior=rd<int32_t>(s,res,0x30);policy.start=rd<int32_t>(s,res,0x20);policy.stop=rd<int32_t>(s,res,0x28);
                policy.confirmation=rd<uint8_t>(s,res,0x34);policy.disabled=rd<uint8_t>(s,res,0x35);policy.loading=rd<uint8_t>(s,res,0x36);
                policy.fade=rd<uint8_t>(s,res,0x3c);policy.context=rd<uint8_t>(s,res,0x3d);policy.autoFact=rd<uint64_t>(s,res,0x40);
            }
            out.policies.push_back(policy);
        }
    }
}
void menuMovie(const discovery::Sampler& s,State& out){
    if(!out.ui.menuKnown){out.tagsComplete=false;return;}
    // Layer manager's resource UUID map, used by native 0x1b3fe20: 0x20-byte occupied buckets, tag at +0x18.
    auto n=rd<uint32_t>(s,out.ui.layers,0x64);auto a=rd<uint64_t>(s,out.ui.layers,0x58);
    if(!n||!a||*n>MaxTags){out.tagsComplete=false;return;}
    if(!*n)return;
    std::vector<uint64_t> buckets(size_t(*n)*4);
    if(!*a||!s.read(*a,buckets.data(),buckets.size()*8)){out.tagsComplete=false;return;}
    for(size_t i=0;i<buckets.size();i+=4){
        if(!uint32_t(buckets[i]))continue;
        auto fn=buckets[i+3];if(!object(s,fn,MovieFunctionClass))continue;
        auto tag=ptr(s,fn,0xc0);if(!object(s,tag,MovieTagClass))continue;
        out.stopMovie=rd<uint8_t>(s,tag,0x108);out.menuMovie=identity(s,ptr(s,tag,0x100),true);return;
    }
}
}
Fast readFast(const discovery::Sampler& s){
    Fast r;r.consumed=rd<uint8_t>(s,s.base,Consumed);auto u=ptr(s,s.base,game::UIHub::Slot);
    if(!object(s,u,game::UIHub::Vtable))return r;
    auto skip=ptr(s,u,0x2b0);if(object(s,skip,SkipClass)){r.skip=skip;r.bits=rd<uint8_t>(s,skip,0x20);}
    auto demo=ptr(s,u,0x298);if(object(s,demo,DemoClass)){r.demo=rd<uint8_t>(s,demo,0x28);r.done=rd<uint8_t>(s,demo,0x29);}
    return r;
}
State read(const discovery::Sampler& s){
    State r;r.ui=screen(s);r.fast=readFast(s);r.moviePause=rd<int32_t>(s,s.base,MoviePause);
    auto module=ptr(s,s.base,game::GameModule::Slot);
    if(object(s,module,game::GameModule::Vtable)&&module<=UINT64_MAX-game::GameModule::Movie&&object(s,module+game::GameModule::Movie,MovieClass))
        r.requested=identity(s,ptr(s,module+game::GameModule::Movie,0x10),true);
    // Native request records contain a lock, not a vtable. Only their documented resource pointer is followed;
    // its MovieResource vtable and UUID must validate, as for GameMovie and MovieTag.
    r.current=identity(s,ptr(s,ptr(s,s.base,CurrentRequest),0x10),true);
    r.queued=identity(s,ptr(s,ptr(s,s.base,QueuedRequest),0x10),true);
    sequences(s,r);menuMovie(s,r);return r;
}
std::string describe(const State& s){
    auto& u=s.ui;std::ostringstream o;
    o<<"now="<<(u.flagsKnown?hex(u.flags):"?")<<" asked="<<(u.flagsKnown?hex(u.next):"?")
     <<" flags="<<(u.flagsKnown?ui::flagNames(u.flags):"?")<<" next="<<(u.flagsKnown?ui::flagNames(u.next):"?")
     <<" page="<<(u.menuKnown?(u.page?std::to_string(u.pageId)+":"+u.pageName:"none"):"?")
     <<" phase="<<(u.menuKnown?std::to_string(u.phase):"?")<<" layers="<<(u.menuKnown?std::to_string(u.layerA)+"/"+std::to_string(u.layerB):"?")
     <<" movie{asked="<<id(s.requested)<<" current="<<id(s.current)<<" queued="<<id(s.queued)<<" menu="<<id(s.menuMovie)
     <<" pause="<<value(s.moviePause)<<" StopMovie="<<value(s.stopMovie)<<" tags="<<(s.tagsComplete?"read":"?")<<'}'
     <<" skip{bits="<<value(s.fast.bits)<<" demo="<<value(s.fast.demo)<<" done="<<value(s.fast.done)<<" byte7be630a="<<value(s.fast.consumed)<<'}'
     <<" roots{master_handle="<<(s.master?hex(*s.master):"?")<<" scope=conditional-master+parents+children all-playing=unknown reachable="<<(s.sequencesComplete?"read":"partial")
     <<" events="<<(s.eventsComplete?"read":"partial")<<'}';
    for(auto& r:s.sequences)o<<" seq{"<<hex(r.address)<<" res="<<id(r.resource)<<" parent="<<(r.parent?hex(*r.parent):"?")<<" playing="<<value(r.playing)
        <<" frame="<<value(r.frame)<<" end_candidate="<<value(r.end)<<" pause_cache="<<value(r.pause)<<" pause_flags="<<value(r.a01)<<'/'<<value(r.a02)<<'}';
    for(auto& p:s.policies)o<<" policy{"<<hex(p.event)<<" seq="<<hex(p.sequence)<<" res="<<id(p.resource)<<" behavior="<<value(p.behavior)
        <<"(0=end-sequence,1=end-event,2=NotSkippable) event_frames="<<value(p.start)<<'/'<<value(p.stop)
        <<" AutoSkipFact="<<(p.autoFact?hex(*p.autoFact):"?")<<" context="<<value(p.context)<<" confirm="<<value(p.confirmation)
        <<" disabled="<<value(p.disabled)<<" loading="<<value(p.loading)<<" fade="<<value(p.fade)<<'}';
    return o.str();
}
bool Watch::command(const std::string& text,const std::string& stamp){
#ifndef MUTANT_CUTSCENE_STAMP
    if(stamp.empty())return false;
#endif
    auto is=[&](const char* verb){
#ifdef MUTANT_CUTSCENE_STAMP
        auto prefix=std::string("cutscene ")+verb;return text.compare(0,prefix.size(),prefix)==0;
#else
        return text==std::string("cutscene ")+verb+" "+stamp+"\n";
#endif
    };
    if(is("off")){*this=Watch{};return true;}
    if(is("on")){*this=Watch{};on_=true;return true;}
    if(is("once")){if(!on_)*this=Watch{};once_=true;return true;}
    return false;
}
std::string Watch::sample(const discovery::Sampler& s,uint64_t now,Callback source){
#ifndef MUTANT_CUTSCENE_OFF
    if(!enabled())return {};
#endif
    auto i=source==Callback::Tick?0u:1u;++callbacks_;++counts_[i];
    if(lastAny_&&now>=*lastAny_)gap_=std::max(gap_,now-*lastAny_);
    lastAny_=now;
    if(last_[i]&&now>=*last_[i]){
#ifndef MUTANT_CUTSCENE_GAP
        gaps_[i]=std::max(gaps_[i],now-*last_[i]);
#endif
    }
    last_[i]=now;
    auto fast=readFast(s);
    // An unreadable or replaced skip object breaks the observation interval.
    if(!fast.bits||!previous_.bits||fast.skip!=previous_.skip)pending_=false;
    if(fast.bits){
        bool set=(*fast.bits&2)!=0,was=previous_.bits&&fast.skip==previous_.skip&&(*previous_.bits&2);
        if(set&&!was){rise_=callbacks_;pending_=true;++edge_;}
        if(!set&&was&&pending_){span_=callbacks_-rise_;pending_=false;++edge_;
#ifdef MUTANT_CUTSCENE_REQUEST
            span_=0;
#endif
        }
    }
    previous_=fast;
#ifndef MUTANT_CUTSCENE_RATE
    if(!once_&&looked_&&now>=lookedAt_&&now-lookedAt_<Every&&!(scene_&&logged_&&now>=loggedAt_&&now-loggedAt_>=Heartbeat))return {};
#endif
    looked_=true;lookedAt_=now;auto state=read(s);state.fast=fast;auto text=describe(state);
    text+=" request_observed{edges="+std::to_string(edge_)+" pending="+std::to_string(pending_)+" rise_callback="+std::to_string(rise_)+" last_set_to_clear_callbacks="+std::to_string(span_)+"}";
    scene_=state.ui.flagsKnown&&((state.ui.flags|state.ui.next)&SceneMask);
    bool heartbeat=scene_&&logged_&&now>=loggedAt_&&now-loggedAt_>=Heartbeat;
#ifdef MUTANT_CUTSCENE_HEARTBEAT
    heartbeat=false;
#endif
#ifndef MUTANT_CUTSCENE_COALESCE
    if(!once_&&text==text_&&!heartbeat)return {};
#endif
    text_=text;logged_=true;loggedAt_=now;once_=false;
    std::string line="CUTSCENE t_ms="+std::to_string(now)+" callback="+(i?"frame":"tick")+" callbacks="+std::to_string(counts_[0])+"/"+std::to_string(counts_[1])
        +" max_any_gap_ms="+std::to_string(gap_)+" max_gap_ms="+std::to_string(gaps_[0])+"/"+std::to_string(gaps_[1])+" "+text+"\n";
    gap_=0;gaps_={};counts_={};return line;
}
}
