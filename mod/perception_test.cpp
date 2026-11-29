// perception.h without a game: the lab lines and their gate, the reads on a fake AI manager, the notice filter's
// decision (count, block1, swap), its install and the put-back that only touches what is still the mod's, the counting
// thunk and the vtable copy of the mute, the body's timed resource and its nodes' GameActorIDs. On Windows (WSL interop)
// also the real pieces: the mod's filter called as the game calls N+0x560, and both thunks executed.
#include "perception.h"
#include "perception_hooks.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif
namespace pc=mod::perception;
unsigned failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"perception oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
static bool has(const std::string& s,const std::string& part){return s.find(part)!=std::string::npos;}

// A sparse address space: mapped regions, reads and writes inside one region only.
struct Mem {
    std::map<uint64_t,std::vector<uint8_t>> r;uint64_t next=0x20000000;unsigned writes=0;
    uint64_t alloc(size_t n){const uint64_t a=next;r[a].assign(n,0);next+=((n+0xfff)&~uint64_t(0xfff))+0x1000;return a;}
    void map(uint64_t a,size_t n){r[a].assign(n,0);}
    std::vector<uint8_t>* at(uint64_t a,size_t n,uint64_t& off){
        auto it=r.upper_bound(a);if(it==r.begin())return nullptr;--it;if(a<it->first||a+n>it->first+it->second.size())return nullptr;off=a-it->first;return &it->second;}
    bool read(uint64_t a,void* o,size_t n){uint64_t off=0;auto* v=at(a,n,off);if(!v)return false;std::memcpy(o,v->data()+off,n);return true;}
    bool write(uint64_t a,const void* i,size_t n){uint64_t off=0;auto* v=at(a,n,off);if(!v)return false;std::memcpy(v->data()+off,i,n);++writes;return true;}
    template<class T> void put(uint64_t a,T v){CHECK(write(a,&v,sizeof v));}
    template<class T> T get(uint64_t a){T v{};read(a,&v,sizeof v);return v;}
    pc::Read reader(){return [this](uint64_t a,void* o,size_t n){return read(a,o,n);};}
    pc::Write writer(){return [this](uint64_t a,const void* i,size_t n){return write(a,i,n);};}
};
constexpr uint64_t Base=0x140000000;
// A fake world: the manager with AIs, the player manager, a porter and a body with their objects, stimuli.
struct World {
    Mem m;uint64_t mgr=0,pm=0,player=0,porter=0,body=0,porterObj=0,bodyObj=0;std::vector<uint64_t> ais,ns,ents;
    uint64_t stimPorter=0,stimBody=0,chan1=0,items=0;
    World(){
        m.map(Base+pc::AiManagerSlot,8);m.map(Base+pc::AiManagerGameSlot,8);m.map(Base+pc::PlayerManagerSlot,8);
        m.map(Base+pc::NoPercVtable-8,8*(pc::NoPercSlots+1));m.map(Base+pc::NoPercUpdate,16);
        mgr=m.alloc(0xcb000);m.put(Base+pc::AiManagerSlot,mgr);m.put(Base+pc::AiManagerGameSlot,mgr);
        porter=m.alloc(0x400);body=m.alloc(0x400);porterObj=m.alloc(0x100);bodyObj=m.alloc(0x100);
        m.put(porter+pc::EntityObject,porterObj);m.put(body+pc::EntityObject,bodyObj);
        place(porter,100,0,200);place(body,132,0,200);
        // player manager: list 0 holds the one Player; the manager's record 0 is his
        pm=m.alloc(0x100);m.put(Base+pc::PlayerManagerSlot,pm);player=m.alloc(0x200);m.put<uint32_t>(player+pc::PlayerIndex,0);m.put(player+pc::PlayerEntity,porter);
        const uint64_t l0=m.alloc(0x40);m.put<int32_t>(pm+pc::PmList0Count,1);m.put(pm+pc::PmList0Items,l0);m.put(l0,player);
        m.put(mgr+pc::MgrRecords+pc::RecPlayer,player);m.put(mgr+pc::MgrRecords+pc::RecObject,porterObj);
        // three AIs: a MULE 20 m off, a non-MULE 5 m off, a MULE 50 m off
        const double at[3]{120,105,150};const bool mule[3]{true,false,true};
        const uint64_t list=m.alloc(0x100);m.put<int32_t>(mgr+pc::MgrAiCount,3);m.put(mgr+pc::MgrAiItems,list);
        for(int i=0;i<3;++i){const uint64_t ai=m.alloc(0x6000),n=m.alloc(0x800),comp=m.alloc(0x100),e=m.alloc(0x400);
            m.put(list+8*i,ai);m.put(ai,Base+pc::AiVtable);m.put(ai+pc::AiContext,mgr+pc::MgrContext);m.put(ai+pc::AiNotice,n);m.put(n+pc::NAi,ai);
            m.put(n+pc::NFilter,mule[i]?Base+pc::MuleFilter:uint64_t(0));m.put(ai+pc::AiOwner,comp);m.put(comp+pc::ComponentAi,ai);m.put(comp+pc::ComponentOwner,e);
            place(e,at[i],0,200);ais.push_back(ai);ns.push_back(n);ents.push_back(e);}
        // the first MULE: its dependency set names the porter, one threat record his object, the player channel two entries
        const uint64_t ai=ais[0],n=ns[0];
        const uint64_t deps=m.alloc(0x100);m.put<int32_t>(ai+pc::AiDepsCount,2);m.put(ai+pc::AiDeps,deps);m.put(deps,porter);m.put(deps+8,ents[0]);
        const uint64_t rec=ai+pc::AiThreats+3*pc::ThreatStride;m.put(rec+pc::ThreatObject,porterObj);m.put<uint32_t>(rec+pc::ThreatState,2);
        m.put<int32_t>(ai+pc::AiThreatCount,1);m.put(ai+pc::AiThreatList,rec);
        stimPorter=m.alloc(0xd0);stimBody=m.alloc(0xd0);
        m.put(stimPorter+pc::StimSource,porterObj);m.put<uint32_t>(stimPorter+pc::StimId,0);place(stimPorter-pc::EntityPosition+pc::StimPosition,100,0,200);
        m.put(stimBody+pc::StimSource,bodyObj);m.put<uint32_t>(stimBody+pc::StimId,1);place(stimBody-pc::EntityPosition+pc::StimPosition,132,0,200);
        m.put(mgr+pc::MgrStimHead,stimBody);m.put(stimBody+pc::StimNext,stimPorter);
        chan1=m.alloc(0x40);items=m.alloc(4*pc::EntrySize);const uint64_t chans=m.alloc(0x40),chan2=m.alloc(0x40);
        m.put<int32_t>(n+pc::NChannelCount,2);m.put(n+pc::NChannels,chans);m.put(chans,chan2);m.put(chans+8,chan1);
        m.put<uint32_t>(chan2+pc::ChannelId,2);m.put<uint32_t>(chan1+pc::ChannelId,1);m.put<int32_t>(chan1+pc::ChannelCount,2);m.put(chan1+pc::ChannelItems,items);
        m.put(items,stimPorter);m.put<uint64_t>(items+8,0x1111);m.put(items+pc::EntrySize,stimBody);m.put<uint64_t>(items+pc::EntrySize+8,0x2222);
    }
    void place(uint64_t e,double x,double y,double z){const double v[3]{x,y,z};CHECK(m.write(e+pc::EntityPosition,v,24));}
    pc::World world(){pc::World w;w.base=Base;w.porter=porter;w.body=body;w.porterAt=pc::Vec3{100,0,200};return w;}
};

static void lines(){
    const std::string st="7-abc";
    CHECK(!pc::parse("perc mgr",st));CHECK(!pc::parse("perc mgr 7-abd",st));CHECK(!pc::parse("perc mgr 7-abc","")); CHECK(!pc::parse("percs mgr 7-abc",st));
    auto a=pc::parse("perc mgr 7-abc",st);CHECK(a&&a->verb==pc::Ask::Mgr);
    a=pc::parse("perc ais 7-abc",st);CHECK(a&&a->verb==pc::Ask::Ais&&a->n==24);
    a=pc::parse("perc ais 5 7-abc",st);CHECK(a&&a->n==5);CHECK(!pc::parse("perc ais 0 7-abc",st));CHECK(!pc::parse("perc ais 65 7-abc",st));
    a=pc::parse("perc ai 0x1f00 7-abc",st);CHECK(a&&a->verb==pc::Ask::Ai&&a->sel.kind==pc::Sel::Address&&a->sel.address==0x1f00);
    a=pc::parse("perc ai mule 2 7-abc",st);CHECK(a&&a->sel.kind==pc::Sel::Mule&&a->sel.index==2);
    a=pc::parse("perc ai group 4 1 7-abc",st);CHECK(a&&a->sel.kind==pc::Sel::Group&&a->sel.group==4&&a->sel.member==1&&pc::residentOnly(*a));
    a=pc::parse("perc ai last 0 7-abc",st);CHECK(a&&a->sel.kind==pc::Sel::Last&&pc::residentOnly(*a));
    CHECK(!pc::parse("perc ai 0x0 7-abc",st));CHECK(!pc::parse("perc ai group 0 1 7-abc",st));CHECK(!pc::parse("perc ai mule 1 2 7-abc",st));
    a=pc::parse("perc filter last 0 block1 7-abc",st);CHECK(a&&a->verb==pc::Ask::FilterOn&&a->mode==pc::Mode::Block1);
    a=pc::parse("perc filter mule 0 swap 1 7-abc",st);CHECK(a&&a->mode==pc::Mode::Swap&&a->id==1);
    CHECK(!pc::parse("perc filter last 0 noop 7-abc",st));CHECK(!pc::parse("perc filter last 0 swap 7-abc",st));
    a=pc::parse("perc filter off 7-abc",st);CHECK(a&&a->verb==pc::Ask::FilterOff);a=pc::parse("perc filter 7-abc",st);CHECK(a&&a->verb==pc::Ask::FilterStat);
    a=pc::parse("perc mute last 0 noop 7-abc",st);CHECK(a&&a->verb==pc::Ask::MuteOn&&a->mode==pc::Mode::Noop);CHECK(!pc::parse("perc mute last 0 block1 7-abc",st));
    a=pc::parse("perc stim 1 id 1 secs 40 7-abc",st);CHECK(a&&a->verb==pc::Ask::StimOn&&a->n==1&&a->id==1&&a->secs==40);
    CHECK(!pc::parse("perc stim 0 7-abc",st));CHECK(!pc::parse("perc stim 1 secs 301 7-abc",st));CHECK(!pc::parse("perc stim 1 id 7-abc",st));
    a=pc::parse("perc body 0 7-abc",st);CHECK(a&&a->verb==pc::Ask::Body&&pc::residentOnly(*a));
    a=pc::parse("perc stims 7-abc",st);CHECK(a&&!pc::residentOnly(*a));
    // the gate: a release build first, then the lab's files, then the game thread for writes
    a=pc::parse("perc mgr 7-abc",st);
    CHECK(pc::refusal({true,true,true},*a)=="a release build has no lab instruments");
    CHECK(!pc::refusal({false,false,true},*a).empty());CHECK(pc::refusal({true,false,false},*a).empty());
    a=pc::parse("perc filter last 0 count 7-abc",st);CHECK(pc::refusal({true,false,false},*a)=="not on the game thread");CHECK(pc::refusal({true,false,true},*a).empty());
}

static void reads(){
    World W;auto r=W.m.reader();const auto w=W.world();
    const auto mgr=pc::mgrJson(r,w);
    CHECK(has(mgr,"\"same\":true"));CHECK(has(mgr,"\"ai_ctx_equal\":3"));CHECK(has(mgr,"\"ai_ctx_read\":3"));CHECK(has(mgr,"\"records_follow_list0\":true"));
    CHECK(has(mgr,"\"first_ctx_plus70_is_record0\":true"));
    // a record that is not list 0's player breaks "follows"
    W.m.put(W.mgr+pc::MgrRecords+pc::RecordStride,W.player);CHECK(has(pc::mgrJson(r,w),"\"records_follow_list0\":false"));
    W.m.put<uint64_t>(W.mgr+pc::MgrRecords+pc::RecordStride,0);
    // one AI whose context is elsewhere
    W.m.put<uint64_t>(W.ais[2]+pc::AiContext,0x5550);CHECK(has(pc::mgrJson(r,w),"\"ai_ctx_equal\":2"));CHECK(has(pc::mgrJson(r,w),"\"0x5550\""));
    // the list, nearest first; `mule K` counts only the AIs with the MULE filter
    const auto list=pc::aiList(r,w);CHECK(list.size()==3&&list[0].ai==W.ais[1]&&list[1].ai==W.ais[0]&&list[2].ai==W.ais[2]);
    CHECK(list[1].entity==W.ents[0]&&list[1].distance>19.9&&list[1].distance<20.1);
    pc::Sel s;s.kind=pc::Sel::Mule;s.index=0;CHECK(pc::pick(list,s,Base)==W.ais[0]);s.index=1;CHECK(pc::pick(list,s,Base)==W.ais[2]);s.index=2;CHECK(pc::pick(list,s,Base)==0);
    s.kind=pc::Sel::Address;s.address=W.ais[1];CHECK(pc::pick(list,s,Base)==W.ais[1]);s.address=0x777000;CHECK(pc::pick(list,s,Base)==0);
    CHECK(has(pc::aisJson(r,w,2),"\"mules\":2"));
    // one AI: H2's set, the threat record, the player channel's two entries, the free slots
    const auto ai=pc::aiJson(r,w,W.ais[0]);
    CHECK(has(ai,"\"ctx_is_mgr\":true"));CHECK(has(ai,"\"porter\":0,\"body\":-1"));CHECK(has(ai,"\"slot\":3"));CHECK(has(ai,"\"mule_filter\":true"));
    CHECK(has(ai,"\"id\":1,\"count\":2"));CHECK(has(ai,"\"porter\":true,\"body\":false"));CHECK(has(ai,"\"id\":\"0x1\",\"porter\":false,\"body\":true"));
    CHECK(has(ai,"\"free\":[0,1,2,4"));
    const auto st=pc::stimsJson(r,w,8);CHECK(has(st,"\"count\":2,\"porter_nodes\":1,\"body_nodes\":1"));
}

static void filter(){
    World W;auto r=W.m.reader();auto wr=W.m.writer();pc::FilterSlot s;s.reset();
    // count: every call counted by kind; kind 1 reads the player channel
    s.mode=uint8_t(pc::Mode::Count);
    CHECK(pc::decide(s,2,0,W.ns[0],r,wr)==pc::Verdict::Original);CHECK(pc::decide(s,1,W.items,W.ns[0],r,wr)==pc::Verdict::Original);
    CHECK(s.calls[1]==1&&s.calls[2]==1&&s.chanFound==1&&s.countHist[1]==1&&s.maxCount==2&&s.lastIds[0]==0&&s.lastIds[1]==1);
    CHECK(pc::decide(s,1,W.items+8,W.ns[0],r,wr)==pc::Verdict::Original&&s.chanMissing==1);   // not the channel's items
    // block1: kind 1 rejected, every other kind goes on
    s.mode=uint8_t(pc::Mode::Block1);
    CHECK(pc::decide(s,1,W.items,W.ns[0],r,wr)==pc::Verdict::Reject);CHECK(pc::decide(s,3,0,W.ns[0],r,wr)==pc::Verdict::Original);CHECK(s.rejected==1);
    // swap 1: the body's entry (all 0x40 bytes) moves into [0]
    s.mode=uint8_t(pc::Mode::Swap);s.want=1;
    CHECK(pc::decide(s,1,W.items,W.ns[0],r,wr)==pc::Verdict::Original);
    CHECK(W.m.get<uint64_t>(W.items)==W.stimBody&&W.m.get<uint64_t>(W.items+8)==0x2222&&W.m.get<uint64_t>(W.items+pc::EntrySize)==W.stimPorter&&s.swapped==1);
    pc::decide(s,1,W.items,W.ns[0],r,wr);CHECK(s.swapped==1);   // already in [0]: nothing written
    s.want=9;pc::decide(s,1,W.items,W.ns[0],r,wr);CHECK(s.swapMissing==1);
    CHECK(has(pc::filterJson(std::array<pc::FilterSlot,pc::FilterSlots>{},Base),"\"slots\":[]"));
    // install and put back: only where N+0x560 is still ours
    pc::Filters f;const uint64_t ours=0x7ff00010;
    CHECK(pc::filterInstall(f,W.ais[0],pc::Mode::Count,1,ours,r,wr).empty());
    CHECK(W.m.get<uint64_t>(W.ns[0]+pc::NFilter)==ours&&f[0].original==Base+pc::MuleFilter&&f[0].live&&pc::filterFind(f,W.ns[0])==&f[0]);
    CHECK(pc::filterInstall(f,W.ais[0],pc::Mode::Block1,1,ours,r,wr).empty()&&f[0].mode==uint8_t(pc::Mode::Block1)&&f[0].original==Base+pc::MuleFilter);   // mode only
    CHECK(pc::filterInstall(f,W.ais[1],pc::Mode::Count,1,ours,r,wr).empty()&&f[1].original==0);
    W.m.put<uint64_t>(W.ns[1]+pc::NFilter,0x4242);   // the game set its own since
    unsigned skipped=0;CHECK(pc::filterRestore(f,ours,r,wr,&skipped)==1&&skipped==1);
    CHECK(W.m.get<uint64_t>(W.ns[0]+pc::NFilter)==Base+pc::MuleFilter&&W.m.get<uint64_t>(W.ns[1]+pc::NFilter)==0x4242&&!f[0].live&&!f[1].live);
    CHECK(pc::filterFind(f,W.ns[0])==&f[0]);   // a late caller still finds the original
    W.m.put<uint64_t>(W.ns[2]+pc::NAi,0x1);CHECK(!pc::filterInstall(f,W.ais[2],pc::Mode::Count,1,ours,r,wr).empty());   // N not this AI's
    CHECK(!pc::filterInstall(f,W.ais[0],pc::Mode::Noop,1,ours,r,wr).empty());
}

static void mute(){
    World W;auto r=W.m.reader();auto wr=W.m.writer();
    // the component, one pointer from the MULE's AI, naming its actor through +0x38 -> +0x58
    const uint64_t comp=W.m.alloc(0x80),holder=W.m.alloc(0x80),actor=W.m.alloc(0x100);
    W.m.put(comp,Base+pc::NoPercVtable);W.m.put(comp+pc::NoPercHolder,holder);W.m.put(holder+pc::NoPercActor,actor);W.m.put(W.ais[0]+0x3ae8,comp);
    for(unsigned i=0;i<=pc::NoPercSlots;++i)W.m.put<uint64_t>(Base+pc::NoPercVtable-8+8*i,0x1000+i);
    W.m.put<uint64_t>(Base+pc::NoPercVtable+8*pc::NoPercSlot,Base+pc::NoPercUpdate);
    CHECK(W.m.write(Base+pc::NoPercUpdate,pc::NoPercBytes.data(),pc::NoPercBytes.size()));
    CHECK(pc::findNoPerception(r,Base,W.ais[0],actor)==comp);CHECK(pc::findNoPerception(r,Base,W.ais[0],actor+8)==0);CHECK(pc::findNoPerception(r,Base,W.ais[1],0)==0);
    pc::Mutes m;auto alloc=[&](size_t n,bool){return reinterpret_cast<uint8_t*>(W.m.alloc(n));};
    // the thunk and the copy live in the fake space too: the test reads them back from there
    std::vector<std::vector<uint8_t>> keep;
    auto hostAlloc=[&](size_t n,bool){keep.emplace_back(n,0);const uint64_t a=uint64_t(keep.back().data());W.m.r[a]=std::vector<uint8_t>(n,0);return reinterpret_cast<uint8_t*>(a);};
    (void)alloc;
    // writes land in the fake space: copy them there before the install reads them back
    uint64_t found=0;
    const auto why=pc::muteInstall(m,Base,W.ais[0],actor,pc::Mode::Count,r,wr,[&](size_t n,bool x){uint8_t* p=hostAlloc(n,x);return p;},&found);
    CHECK(why.empty()&&found==comp&&m[0].live);
    // the install wrote the code and the copy through plain memory (memcpy): mirror them into the fake space
    W.m.r[uint64_t(m[0].code)].assign(m[0].code,m[0].code+pc::ThunkSize);W.m.r[uint64_t(m[0].copy)].assign(m[0].copy,m[0].copy+8*(pc::NoPercSlots+1));
    CHECK(W.m.get<uint64_t>(comp)==uint64_t(m[0].copy)+8);
    CHECK(W.m.get<uint64_t>(uint64_t(m[0].copy)+8+8*pc::NoPercSlot)==uint64_t(m[0].code));
    CHECK(W.m.get<uint64_t>(uint64_t(m[0].copy))==0x1000&&W.m.get<uint64_t>(uint64_t(m[0].copy)+8)==0x1001);
    CHECK(W.m.get<uint64_t>(uint64_t(m[0].code)+pc::ThunkTarget)==Base+pc::NoPercUpdate);
    CHECK(!pc::muteInstall(m,Base,W.ais[0],actor,pc::Mode::Noop,r,wr,hostAlloc).empty());   // already muted
    CHECK(has(pc::muteJson(m,r,Base),"\"copy_in_place\":true"));
    unsigned skipped=0;CHECK(pc::muteRestore(m,r,wr,&skipped)==1&&skipped==0&&W.m.get<uint64_t>(comp)==Base+pc::NoPercVtable&&!m[0].live);
    // a component the game gave another vtable since is left alone
    CHECK(pc::muteInstall(m,Base,W.ais[0],actor,pc::Mode::Noop,r,wr,hostAlloc).empty());
    W.m.put<uint64_t>(comp,Base+0x1234);CHECK(pc::muteRestore(m,r,wr,&skipped)==0&&skipped==1&&W.m.get<uint64_t>(comp)==Base+0x1234);
    W.m.put<uint64_t>(comp,Base+pc::NoPercVtable);W.m.put<uint8_t>(Base+pc::NoPercUpdate,0x90);
    CHECK(pc::muteInstall(m,Base,W.ais[0],actor,pc::Mode::Count,r,wr,hostAlloc)=="the update's first bytes differ");
    // the thunks' bytes: count jumps to the target through +24, noop returns; both count at +16
    const auto t=pc::thunk(pc::Mode::Count,0x1122334455667788ull);uint64_t tg=0;std::memcpy(&tg,t.data()+pc::ThunkTarget,8);
    CHECK(t[0]==0xf0&&t[1]==0x48&&t[2]==0xff&&t[3]==0x05&&t[4]==8&&t[8]==0xff&&t[9]==0x25&&t[10]==10&&tg==0x1122334455667788ull);
    const auto n=pc::thunk(pc::Mode::Noop,0);CHECK(n[8]==0xc3);
    auto v=pc::vtableCopy({{1,2,3,4,5,6,7,8,9}},77);CHECK(v[0]==1&&v[1+pc::NoPercSlot]==77&&v[1]==2&&v[8]==9);
}

static void stimulus(){
    World W;auto r=W.m.reader();auto wr=W.m.writer();
    std::array<uint8_t,pc::ResourceSize> res{};const uint64_t vt=Base+pc::VisualResourceVtable;std::memcpy(res.data(),&vt,8);const float forever=-1;std::memcpy(res.data()+pc::ResourceDuration,&forever,4);
    auto t=pc::timedResource(res,Base,1.5f);float d=0;CHECK(t);if(t)std::memcpy(&d,t->data()+pc::ResourceDuration,4);CHECK(d==1.5f);
    CHECK(!pc::timedResource(res,Base+8,1.5f));CHECK(!pc::timedResource(res,Base,0));
    // the body's nodes get GameActorID 5 (the upper bits kept); the porter's stays
    W.m.put<uint32_t>(W.stimBody+pc::StimId,0xa0000000u|7);unsigned written=0;
    CHECK(pc::markNodes(r,wr,Base,W.bodyObj,5,&written)==1&&written==1&&W.m.get<uint32_t>(W.stimBody+pc::StimId)==(0xa0000000u|5));
    CHECK(W.m.get<uint32_t>(W.stimPorter+pc::StimId)==0);
    CHECK(pc::markNodes(r,wr,Base,W.bodyObj,5,&written)==1&&written==0);
    // the porter's node gives its resource (+0x8); an object with no node gives 0
    W.m.put(W.stimBody+pc::StimResource,uint64_t(0x1111));W.m.put(W.stimPorter+pc::StimResource,uint64_t(0x2222));
    CHECK(pc::nodeResource(r,Base,W.porterObj)==0x2222);CHECK(pc::nodeResource(r,Base,W.bodyObj)==0x1111);CHECK(pc::nodeResource(r,Base,0x5)==0);
    pc::StimState s;s.on=true;s.made=3;CHECK(has(pc::stimJson(s),"\"made\":3"));
}

#ifdef _WIN32
// The game's call: `call r10` with cl = kind, rdx = the entry, r8 = N, r9 = context; al = keep it.
static unsigned originalCalls=0;
static bool original(uint8_t kind,uint64_t,uint64_t,uint64_t ctx){++originalCalls;return kind!=7&&ctx==0x99;}
static int target(int a){return a+1;}
static void windows(){
    std::string why;CHECK(mod::perception::hooks::available(why));
    namespace ph=mod::perception::hooks;
    // a fake N in real memory whose player channel is our items: the filter reads it with ReadProcessMemory
    std::vector<uint64_t> n(0x800/8,0),chans(4,0),chan(8,0),items(16,0),stim(0xd0/8,0);
    const uint64_t N=uint64_t(n.data());n[pc::NFilter/8]=uint64_t(&original);n[pc::NAi/8]=0x5000;
    n[pc::NChannelCount/8]=1;n[pc::NChannels/8]=uint64_t(chans.data());chans[0]=uint64_t(chan.data());chan[0]=1;chan[1]=1;chan[2]=uint64_t(items.data());
    items[0]=uint64_t(stim.data());
    using F=bool(*)(uint8_t,uint64_t,uint64_t,uint64_t);const F f=reinterpret_cast<F>(ph::filterFunction());
    CHECK(f(1,uint64_t(items.data()),N,0x99));   // no slot: accepted as by a null filter
    pc::Filters& fs=ph::filters();fs[0].reset();fs[0].ai=0x5000;fs[0].original=uint64_t(&original);fs[0].mode=uint8_t(pc::Mode::Block1);fs[0].n=N;fs[0].live=true;
    originalCalls=0;
    CHECK(!f(1,uint64_t(items.data()),N,0x99)&&originalCalls==0);   // kind 1 rejected before the original
    CHECK(f(2,0,N,0x99)&&originalCalls==1);CHECK(!f(7,0,N,0x99)&&originalCalls==2);   // the original's own answer
    CHECK(fs[0].calls[1]==1&&fs[0].calls[2]==1&&fs[0].rejected==1&&fs[0].chanFound==1);
    fs[0].n=0;fs[0].live=false;
    // both thunks executed: the counter moves, count reaches the target with its argument untouched, noop returns
    uint8_t* code=ph::allocate(2*pc::ThunkSize,true);CHECK(code!=nullptr);
    if(code){const auto c=pc::thunk(pc::Mode::Count,uint64_t(&target)),z=pc::thunk(pc::Mode::Noop,0);std::memcpy(code,c.data(),c.size());std::memcpy(code+pc::ThunkSize,z.data(),z.size());
        FlushInstructionCache(GetCurrentProcess(),code,2*pc::ThunkSize);
        using T=int(*)(int);CHECK(reinterpret_cast<T>(code)(41)==42&&reinterpret_cast<T>(code)(1)==2);
        uint64_t k=0;std::memcpy(&k,code+pc::ThunkCounter,8);CHECK(k==2);
        using V=void(*)();reinterpret_cast<V>(code+pc::ThunkSize)();std::memcpy(&k,code+pc::ThunkSize+pc::ThunkCounter,8);CHECK(k==1);}
}
#endif

int main(){
    lines();reads();filter();mute();stimulus();
#ifdef _WIN32
    windows();
#endif
    if(failures){std::fprintf(stderr,"perception test: %u failure(s)\n",failures);return 1;}
    std::printf("perception test: all checks passed\n");return 0;
}
