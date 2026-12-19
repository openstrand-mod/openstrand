#include "cutstate.h"
#include "codepins.h"
#include "gamelayout.h"
#include <algorithm>
#include <cstring>
#include <iomanip>
#include <sstream>
namespace mod::cutstate {
namespace {
template<class T> bool rd(const discovery::Sampler& s,uint64_t at,T& out){return at&&s.read(at,&out,sizeof out);}
bool pointerLike(uint64_t p){return p>=0x10000&&p<0x0000800000000000ull;}
// The target of a RIP-relative operand: the instruction at `at`, its displacement at +dispAt, its length len.
bool ripTarget(const discovery::Sampler& s,uint64_t at,unsigned dispAt,unsigned len,uint64_t& out){
    int32_t disp=0;if(!rd(s,at+dispAt,disp))return false;out=at+len+int64_t(disp);return true;
}
// The game's own search (0x22b2a60), by reads: lower bound of the type's key among the sorted i16 keys, a hit when
// (u16)(key found - key) <= range. The type's {key, range} is filled in at run time; 0xFFFF is "not yet", never searched.
uint64_t findComponent(const discovery::Sampler& s,uint64_t table,bool& ok){
    ok=false;uint16_t key=0xffff,range=0xffff;
    if(!rd(s,s.base+SequenceType,key)||!rd(s,s.base+SequenceType+2,range)||key==0xffff)return 0;
    int32_t n=0;uint64_t comps=0,keys=0;
    if(!rd(s,table+ComponentsList,comps)||!rd(s,table+ComponentsKeys,keys)||!rd(s,table+ComponentsCount,n))return 0;
    if(!pointerLike(comps)||!pointerLike(keys)||n<0||n>MaxComponents)return 0;
    ok=true;if(!n)return 0;
    int32_t lo=0,count=n;
    while(count>0){
        const int32_t half=count>>1;int16_t k=0;
        if(!rd(s,keys+2ull*uint32_t(lo+half),k)){ok=false;return 0;}
#ifndef MUTANT_CUTSTATE_SEARCH
        if(k<int16_t(key)){lo+=half+1;count-=half+1;}else count=half;
#else
        if(k<=int16_t(key)){lo+=half+1;count-=half+1;}else count=half;
#endif
    }
    if(lo>=n)return 0;
    uint16_t k=0;if(!rd(s,keys+2ull*uint32_t(lo),k)){ok=false;return 0;}
#ifndef MUTANT_CUTSTATE_RANGE
    if(uint16_t(k-key)>range)return 0;
#endif
    uint64_t comp=0;if(!rd(s,comps+8ull*uint32_t(lo),comp)){ok=false;return 0;}
    return pointerLike(comp)?comp:0;
}
}
// The pinned functions (bytes proven against the build, -1 a displacement), from the batch-1 static check of the partner's sites.
const codepins::Table& pins(){
    static const codepins::Table t={
        {"sequence bound test",0x238172a,{0x48,0x8d,0x8f,0x90,0x00,0x00,0x00,0x48,0x8d,0x15,-1,-1,-1,-1,0xe8,-1,-1,-1,-1,0x48,0x85,0xc0,0x75,-1,0x40,0x32,0xff,0xeb,-1,0x48,0x83,0x78}},
        // Xbox: the same lower-bound search (keys +0x18, count +0x10, components +0x8) in other registers.
        {"component lookup",0x22b2a60,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7c,0x24,0x18,0x48,0x8b,0x59,0x18,0x4c,0x8b,0xda},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x4c,0x8b,0x49,0x18,0x4c,0x8b,0xd9,0x4c,0x63,0x41,0x10,0x4b,0x8d,0x1c,0x41,0x4c,0x8b}}}},
        {"component lookup tail",0x22b2ad0,{0x41,0x0f,0xb7,0x00,0x66,0x41,0x2b,0x03,0x66,0x41,0x3b,0x43,0x02,0x77,-1,0x48,0x8b,0x47,0x08,0x4c,0x2b,0xc3,0x49,0xd1,0xf8,0x49,0x63,0xc8,0x48,0x8b,0x04,0xc8},
            {{"xbox",{0x41,0x0f,0xb7,0x01,0x66,0x2b,0x02,0x66,0x3b,0x42,0x02,0x77,-1,0x4d,0x2b,0x4b,0x18,0x49,0x8b,0x43,0x08,0x49,0xd1,0xf9,0x49,0x63,0xc9,0x48,0x8b,0x04,0xc8}}}},
        {"sequence frame getter",0x24d07d0,{0x48,0x8d,0x15,-1,-1,-1,-1,0xe8,-1,-1,-1,-1,0x48,0x85,0xc0,0x74,-1,0x48,0x8b,0x40,0x50,0x48,0x85,0xc0,0x74,-1,0x8b,0x80,0x78,0x03,0x00,0x00}},
        // Xbox: frame (+0x378) divided by the stop (+0x33c) straight from memory.
        {"sequence update frames",0x24aef74,{0x8b,0x87,0x78,0x03,0x00,0x00,0x8b,0x8f,0x3c,0x03,0x00,0x00},
            {{"xbox",{0x41,0x8b,0x85,0x78,0x03,0x00,0x00,0x99,0x41,0xf7,0xbd,0x3c,0x03,0x00,0x00}}}},
        // Xbox: the read made for a reference at +0x58 (the sequence's own): +0x58, its entry, flags bit 59, entry +0x20.
        {"streaming reference read",0x1dde990,{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x01,0x33,0xc9,0x89,0x4c,0x24,0x30,0x48,0x89,0x74,0x24,0x40,0x48,0x8b,0x38,0x48,0x85,0xff,0x74,-1},
            {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x41,0x58,0x48,0x8b,0x18,0x48,0x85,0xdb,0x74,-1,0x48,0x8b,0x40,0x08,0x48,0xc1,0xe8,0x34,0x84,0xc0,0x79,-1,0x48,0x8b}}}},
    };
    return t;
}
Kind kindOf(uint64_t gs){
    if(gs&GsMovie)return Kind::Movie;
    if(gs&GsInGame)return Kind::InGame;
#ifndef MUTANT_CUTSTATE_ROOM
    if((gs&GsCutscene)&&!((gs&GsPrivateRoom)&&(gs&GsStayRoom)))return Kind::Cutscene;
#else
    if(gs&GsCutscene)return Kind::Cutscene;
#endif
    return Kind::None;
}
const char* kindName(Kind k){
    switch(k){case Kind::Cutscene:return "cutscene";case Kind::InGame:return "in-game cutscene";case Kind::Movie:return "movie";default:return "none";}
}
std::string hex(const Guid& g){
    std::ostringstream o;o<<std::hex<<std::setfill('0');
    for(size_t i=0;i<g.size();++i)o<<std::setw(2)<<unsigned(g[i]);
    return o.str();
}
std::string verify(const discovery::Sampler& s){
    static codepins::Once once;
    if(auto why=once.verify(s,pins());!why.empty())return why;
    // IsBound's type operand is the type the lookup searches for, and its call is the lookup: the reader's addresses agree with the game's own use.
    uint64_t target=0;
    if(!ripTarget(s,s.base+IsBound+IsBoundTypeOperand,3,7,target)||target!=s.base+SequenceType)return "the sequence bound test does not use the sequence type";
    if(!ripTarget(s,s.base+IsBound+IsBoundCall,1,5,target)||target!=s.base+Lookup)return "the sequence bound test does not call the component lookup";
    return {};
}
Reading read(const discovery::Sampler& s,uint64_t entity){
    Reading r;namespace g=mod::game;
    uint64_t state=0;
    if(rd(s,s.base+g::DSGameState::Slot,state)&&pointerLike(state)){
        uint64_t vt=0,now=0,next=0;
        if(rd(s,state,vt)&&vt==s.base+g::DSGameState::Vtable&&rd(s,state+GsNow,now)&&rd(s,state+GsNext,next)){r.gsKnown=true;r.gs=now|next;r.kind=kindOf(r.gs);}
    }
    if(!pointerLike(entity)){r.why="no entity";return r;}
    bool ok=false;const uint64_t comp=findComponent(s,entity+Components,ok);
    if(!ok){r.why="components unreadable";return r;}
    r.lookedUp=true;
    uint64_t seq=0;
    if(!comp||!rd(s,comp+ComponentSequence,seq)||!pointerLike(seq)){r.why=comp?"no sequence":"no sequence component";return r;}
    r.bound=true;
    r.frameKnown=rd(s,seq+SeqFrame,r.frame)&&rd(s,seq+SeqStop,r.stop)&&rd(s,seq+SeqNext,r.next);
    // The root: the parent handle at +0x450 is the parent's +0x20 (a weak handle), so the parent object is the handle - 0x20.
    uint64_t root=seq;
    for(int i=0;i<MaxSteps;++i){
        uint64_t p=0;if(!rd(s,root+SeqParent,p)||!p)break;
        if(p<0x10000+WeakBias||!pointerLike(p)){r.why="parent unreadable";return r;}
        root=p-WeakBias;++r.steps;
    }
    r.root=root;r.rootFrameKnown=rd(s,root+SeqFrame,r.rootFrame);
    // The root's resource: the StreamingRef at +0x58 (a record whose +8 flags carry the loaded bit 59, and whose entry's +0x20 is the resource); its GUID at +8.
    uint64_t ref=0,entry=0,flags=0,resource=0;
    if(!rd(s,root+SeqResource,ref)||!pointerLike(ref)||!rd(s,ref,entry)||!rd(s,ref+RefFlags,flags)){r.why="resource unreadable";return r;}
#ifndef MUTANT_CUTSTATE_LOADED
    if(!((flags>>59)&1)){r.why="resource not loaded";return r;}
#endif
    if(!pointerLike(entry)||!rd(s,entry+EntryResource,resource)||!pointerLike(resource)){r.why="resource unreadable";return r;}
    Guid guid{};
    if(!s.read(resource+ResGuid,guid.data(),guid.size())){r.why="guid unreadable";return r;}
    r.rootLoaded=true;r.guid=guid;
    return r;
}
std::string describe(const Reading& r){
    std::ostringstream o;
    o<<"kind="<<kindName(r.kind);if(r.gsKnown)o<<" gs=0x"<<std::hex<<r.gs<<std::dec;else o<<" gs=?";
    if(!r.lookedUp)o<<" sequence=? ("<<r.why<<")";
    else if(!r.bound)o<<" sequence=none ("<<r.why<<")";
    else{
        o<<" sequence=bound steps="<<r.steps;
        if(r.frameKnown)o<<" frame="<<r.frame<<" stop="<<r.stop<<" next="<<r.next;
        if(r.rootFrameKnown)o<<" rootframe="<<r.rootFrame;
        if(r.rootLoaded)o<<(r.rootGuid()?" root=":" root=zero ")<<(r.rootGuid()?hex(r.guid):std::string());
        else o<<" root=? ("<<r.why<<")";
    }
    return o.str();
}
const Tracker::Out& Tracker::feed(const Reading& r,double now){
    Kind raw=r.kind;
    if(raw!=Kind::None){
        lastKind_=now;
        if(out_.kind==Kind::None){++out_.cutNo;out_.kindSince=now;out_.rootKnown=false;out_.rootSince=0;out_.root={};}
        else if(out_.kind!=raw)out_.kindSince=now;   // a movie into an in-game cutscene: a new segment of the same run
        out_.kind=raw;
    }
#ifndef MUTANT_CUTSTATE_DEBOUNCE
    else if(out_.kind!=Kind::None&&now-lastKind_>=FallMs){out_.kind=Kind::None;out_.rootKnown=false;out_.frameKnown=false;}
#else
    else if(out_.kind!=Kind::None){out_.kind=Kind::None;out_.rootKnown=false;out_.frameKnown=false;}
#endif
    if(out_.kind!=Kind::None){
        out_.frameKnown=r.frameKnown;if(r.frameKnown){out_.frame=r.frame;out_.stop=r.stop;out_.next=r.next;}
        // The last non-zero root stays; a zero root (a resource not loaded for a moment) never replaces it.
#ifndef MUTANT_CUTSTATE_ZERO
        if(r.rootLoaded&&r.rootGuid())
#else
        if(r.rootLoaded)
#endif
        {
            if(!out_.rootKnown||out_.root!=r.guid){out_.root=r.guid;out_.rootKnown=true;out_.rootSince=now;}
        }
    }
    return out_;
}
bool rootNews(const Tracker::Out& o,double& seenSince){
    if(o.kind==Kind::None||!o.rootKnown){seenSince=0;return false;}
#ifdef MUTANT_CUTSTATE_ROOT_NEWS
    return false;
#else
    if(o.rootSince==seenSince)return false;
    seenSince=o.rootSince;return true;
#endif
}
bool linked(const Guid& a,double aFirst,const Guid& b,double bFirst,double window){
    auto zero=[](const Guid& g){for(auto x:g)if(x)return false;return true;};
#ifndef MUTANT_CUTSTATE_ZEROLINK
    if(zero(a)||zero(b))return false;
#endif
    if(a!=b)return false;
    const double d=aFirst-bFirst;
#ifndef MUTANT_CUTSTATE_WINDOW
    return d<=window&&d>=-window;
#else
    return true;
#endif
}
void Together::say(const Member& m){
    if(m.party<=0||!m.key)return;
    auto& at=members_[m.party];
    // The same cutscene said again keeps its first time; another key is a new viewing.
#ifndef MUTANT_CUTSTATE_FIRST
    if(at.party==m.party&&at.key==m.key&&at.kind==m.kind){at.heardMs=m.heardMs;return;}
#endif
    at=m;
    if(members_.size()>64){   // a bound: the least recently heard goes
        auto oldest=members_.begin();for(auto it=members_.begin();it!=members_.end();++it)if(it->second.heardMs<oldest->second.heardMs)oldest=it;
        members_.erase(oldest);
    }
}
void Together::leave(int64_t party){members_.erase(party);}
std::vector<Together::Cut> Together::cuts(double now,double stale) const {
    std::map<uint64_t,std::vector<const Member*>> byKey;
    for(auto& [party,m]:members_){
#ifndef MUTANT_CUTSTATE_STALE
        if(now-m.heardMs>stale)continue;
#endif
        byKey[m.key].push_back(&m);
    }
    std::vector<Cut> out;
    for(auto& [key,list]:byKey){
        std::sort(list.begin(),list.end(),[](const Member* a,const Member* b){return a->firstMs<b->firstMs||(a->firstMs==b->firstMs&&a->party<b->party);});
        // A chain of links: the next member joins the cluster when first seen within the window of the last one (the same
        // cutscene played again later is another cluster).
        Cut* cur=nullptr;double last=0;
        for(auto* m:list){
#ifndef MUTANT_CUTSTATE_CHAIN
            const bool join=cur&&m->firstMs-last<=LinkWindowMs;
#else
            const bool join=cur!=nullptr;
#endif
            if(!join){out.push_back({});cur=&out.back();cur->key=key;cur->kind=m->kind;cur->firstMs=m->firstMs;}
            cur->parties.push_back(m->party);last=m->firstMs;
        }
    }
    std::sort(out.begin(),out.end(),[](const Cut& a,const Cut& b){return a.parties.size()>b.parties.size()||(a.parties.size()==b.parties.size()&&a.firstMs<b.firstMs);});
    return out;
}
const Together::Cut* Together::cutOf(const std::vector<Cut>& cuts,int64_t party) const {
    for(auto& c:cuts)if(std::find(c.parties.begin(),c.parties.end(),party)!=c.parties.end())return &c;
    return nullptr;
}
bool Together::sameCut(int64_t a,int64_t b,double now,double stale) const {
    auto all=cuts(now,stale);auto* x=cutOf(all,a);return x&&x==cutOf(all,b)&&a!=b;
}
}
