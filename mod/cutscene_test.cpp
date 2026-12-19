#include "cutscene.h"
#include "image.h"
#include <cstdio>
#include <cstring>
#include <map>
#include "../common/test_support.h"
using namespace mod::cutscene;
struct Fake : testsup::Memory {
    const uint64_t base=0x140000000,gs=0x100000,menu=0x110000,pages=0x120000,layers=0x130000,page=0x140000,menuRes=0x150000;
    const uint64_t module=0x200000,movieRes=0x210000,queuedRes=0x220000,request=0x230000,queue=0x240000;
    const uint64_t seq=0x300000,child=0x310000,seqRes=0x320000,stream=0x330000,entry=0x340000,children=0x350000;
    const uint64_t event=0x400000,policy=0x410000,events=0x420000,u=0x500000,skip=0x510000,demo=0x520000;
    const uint64_t tags=0x600000,fn=0x610000,tag=0x620000,chars=0x700000;
    bool torn=false;
    mod::discovery::Sampler sampler;
    Fake():sampler([this](uint64_t a,void* o,size_t n){
        if(!read(a,o,n))return false;
        if(torn&&n==16)static_cast<uint8_t*>(o)[0]^=uint8_t(reads&1);
        return true;
    },base){}
    void q(uint64_t a,uint64_t v){put(a,v);}void d(uint64_t a,int32_t v){put(a,v);}void b(uint64_t a,uint8_t v){put(a,v);}
    void str(uint64_t owner,uint64_t off,const std::string& text,uint64_t at){q(owner+off,at);put(at-8,uint32_t(text.size()));for(size_t i=0;i<text.size();++i)b(at+i,uint8_t(text[i]));}
    void res(uint64_t p,bool movie){q(p,base+(movie?MovieResourceClass:SequenceResourceClass));zero(p+8,16);b(p+8,0xab);
        if(!movie)d(p+0x20,0x12345678);
        str(p,movie?0x50:0x100,movie?"movies/intro.bk2":"HandIn",chars+p);}
    void sequence(uint64_t p){q(p,base+SequenceClass);b(p+0x341,1);d(p+0x378,23);d(p+0x33c,900);d(p+0x3d8,2);b(p+0xa01,0);b(p+0xa02,0);
        q(p+0x450,0);q(p+0x58,stream);d(p+0x430,0);q(p+0x438,0);d(p+0x3a8,0);q(p+0x3b0,0);}
    void setup(){
        q(base+mod::game::DSGameState::Slot,gs);q(gs,base+mod::game::DSGameState::Vtable);q(gs+8,0);q(gs+16,0);
        q(base+mod::game::Menu::Slot,menu);q(menu,base+mod::ui::MenuVtable);q(menu+0xb0,pages);q(menu+0xb8,layers);d(menu+0x98,2);
        q(pages,base+mod::ui::PagesVtable);q(pages+8,menu);q(pages+0x10,page);q(layers,base+mod::ui::LayersVtable);d(layers+0x10,1);d(layers+0x20,0);
        q(page,base+PageClass);str(page,0x20,"DemoPauseMenuPage",chars+page);q(menu+0x20,menuRes);q(menuRes,base+mod::ui::ResourceVtable);
        zero(menuRes+mod::ui::PageTable,mod::ui::PageCount*8);q(menuRes+mod::ui::PageTable+16,page);
        q(base+mod::game::GameModule::Slot,module);q(module,base+mod::game::GameModule::Vtable);q(module+mod::game::GameModule::Movie,base+MovieClass);q(module+mod::game::GameModule::Movie+0x10,movieRes);
        res(movieRes,true);res(queuedRes,true);q(base+CurrentRequest,request);q(request+0x10,movieRes);q(base+QueuedRequest,queue);q(queue+0x10,queuedRes);d(base+MoviePause,3);
        q(base+Master,seq+0x20);sequence(seq);sequence(child);res(seqRes,false);q(stream,entry);q(stream+8,uint64_t(1)<<59);q(entry+0x20,seqRes);
        d(seq+0x430,1);q(seq+0x438,children);zero(children,24);q(children,child+0x20);q(child+0x450,seq+0x20);
        d(seq+0x3a8,1);q(seq+0x3b0,events);q(events,event);q(event,base+SkipEventClass);d(event+0x34,1);q(event+0x38,policy);q(event+0x40,seq);
        q(policy,base+SkipResourceClass);zero(policy+8,16);d(policy+0x20,10);d(policy+0x28,800);d(policy+0x30,2);
        b(policy+0x34,1);b(policy+0x35,0);b(policy+0x36,1);b(policy+0x3c,3);b(policy+0x3d,2);q(policy+0x40,0x76543210);
        q(base+mod::game::UIHub::Slot,u);q(u,base+mod::game::UIHub::Vtable);q(u+0x2b0,skip);q(u+0x298,demo);q(skip,base+SkipClass);b(skip+0x20,1);
        q(demo,base+DemoClass);b(demo+0x28,4);b(demo+0x29,0);b(base+Consumed,0);
        d(layers+0x64,1);q(layers+0x58,tags);zero(tags,32);d(tags,0x12345);q(tags+0x18,fn);q(fn,base+MovieFunctionClass);q(fn+0xc0,tag);
        q(tag,base+MovieTagClass);q(tag+0x100,movieRes);b(tag+0x108,1);
    }
};
int main(){
    Fake f;auto& s=f.sampler;
    auto missing=read(s);CHECK(!missing.ui.flagsKnown&&!missing.requested.known&&!missing.fast.bits&&!missing.master&&!missing.stopMovie);
    f.setup();const auto original=f.bytes;auto good=read(s);CHECK(f.bytes==original);
    {   // The Xbox app's build: the page slots start 16 bytes later (ui.h), so the same table read there is the same page.
        static const mod::image::Run whole[]={{0,0,0x10000000}};static const mod::image::Map xbox{"xbox","",whole,1};
        Fake x;x.setup();x.sampler.base=mod::ImageBase(x.base,&xbox);x.zero(x.menuRes+mod::ui::PageTable,(mod::ui::PageCount+2)*8);
        x.q(x.menuRes+mod::ui::XboxPageTable+16,x.page);CHECK(read(x.sampler).ui.pageId==2);}
    CHECK(good.ui.flagsKnown&&good.ui.menuKnown&&good.ui.phase==2&&good.ui.layerA==1&&good.ui.pageId==2&&good.ui.pageName=="DemoPauseMenuPage");
    CHECK(good.requested.known&&good.requested.uuid[0]==0xab&&good.current.known&&good.queued.address==f.queuedRes&&good.menuMovie.known);
    CHECK(!good.current.hash&&good.current.name=="movies/intro.bk2"&&good.moviePause==3&&good.stopMovie==1);
    CHECK(good.sequences.size()==2&&good.sequencesComplete&&good.eventsComplete&&good.tagsComplete);
    if(good.sequences.size()==2){auto& r=good.sequences[1];CHECK(r.parent==f.seq&&r.frame==23&&r.end==900&&r.playing==1&&r.pause==2);
        CHECK(r.resource.hash==0x12345678&&r.resource.name=="HandIn"&&r.resource.uuid[0]==0xab);}
    CHECK(good.fast.bits==1&&good.fast.demo==4&&good.fast.done==0&&good.fast.consumed==0);
    CHECK(good.policies.size()==1);if(!good.policies.empty()){auto& p=good.policies[0];CHECK(p.behavior==2&&p.stop==800&&p.autoFact==0x76543210&&p.confirmation==1&&p.loading==1&&p.context==2);}
    CHECK(describe(good).find("all-playing=unknown")!=std::string::npos&&describe(good).find("NotSkippable")!=std::string::npos);
    // Wrong classes at every typed boundary, not just the root.
    for(auto p:{f.module,f.module+mod::game::GameModule::Movie,f.movieRes,f.seq,f.child,f.seqRes,f.event,f.policy,f.u,f.skip,f.demo,f.fn,f.tag,f.layers,f.page,f.menuRes}){
        auto saved=f.bytes;f.q(p,0xdeadbeef);auto bad=read(s);
        if(p==f.module||p==f.module+mod::game::GameModule::Movie||p==f.movieRes)CHECK(!bad.requested.known);
        if(p==f.movieRes)CHECK(!bad.current.known&&!bad.menuMovie.known);
        if(p==f.seq)CHECK(bad.sequences.empty()&&!bad.sequencesComplete);
        if(p==f.child)CHECK(bad.sequences.size()==1&&!bad.sequencesComplete);
        if(p==f.seqRes)CHECK(!bad.sequences.front().resource.known);
        if(p==f.event)CHECK(bad.policies.empty());
        if(p==f.policy)CHECK(!bad.policies.front().resource.known&&!bad.policies.front().behavior);
        if(p==f.u||p==f.skip)CHECK(!bad.fast.bits);
        if(p==f.u||p==f.demo)CHECK(!bad.fast.demo);
        if(p==f.fn||p==f.tag||p==f.layers)CHECK(!bad.stopMovie);
        if(p==f.page)CHECK(bad.ui.pageId==-1&&bad.ui.pageName=="?");
        if(p==f.menuRes)CHECK(bad.ui.pageId==-1);
        f.bytes=std::move(saved);
    }
    // Deny pages along each chain; successful parts remain usable and failures never masquerade as zero.
    for(auto p:{f.movieRes+8,f.movieRes+0x50,f.chars+f.movieRes,f.seq+0x378,f.children,f.events,f.policy+0x30,f.skip+0x20,f.tags,f.tag+0x108}){
        f.denied.clear();f.deny(p,1);auto bad=read(s);
        if(p==f.movieRes+8)CHECK(!bad.current.known);
        if(p==f.movieRes+0x50||p==f.chars+f.movieRes)CHECK(bad.current.name=="unknown");
        if(p==f.seq+0x378)CHECK(!bad.sequences.front().frame);
        if(p==f.children)CHECK(!bad.sequencesComplete&&bad.sequences.size()==1);
        if(p==f.events)CHECK(!bad.eventsComplete&&bad.policies.empty());
        if(p==f.policy+0x30)CHECK(!bad.policies.front().behavior);
        if(p==f.skip+0x20)CHECK(!bad.fast.bits);
        if(p==f.tags||p==f.tag+0x108)CHECK(!bad.stopMovie);
    }f.denied.clear();
    f.str(f.movieRes,0x50,std::string(MaxName+1,'a'),f.chars+f.movieRes);CHECK(read(s).current.name=="unknown(long)");
    f.str(f.movieRes,0x50,std::string(MaxName,'a'),f.chars+f.movieRes);CHECK(read(s).current.name.size()==MaxName);
    f.str(f.movieRes,0x50,"bad\nname|\"",f.chars+f.movieRes);CHECK(read(s).current.name=="bad_name__");
    f.res(f.movieRes,true);f.torn=true;CHECK(!read(s).current.known);f.torn=false;
    f.q(f.stream+8,0);CHECK(!read(s).sequences.front().resource.known);f.q(f.stream+8,uint64_t(1)<<59);
    f.d(f.event+0x34,0);CHECK(read(s).policies.empty());f.d(f.event+0x34,1);
    f.q(f.event+0x40,f.child);CHECK(read(s).policies.empty()&&!read(s).eventsComplete);f.q(f.event+0x40,f.seq);
    f.b(f.seq+0x341,0);CHECK(read(s).sequences.size()==1&&read(s).sequences.front().address==f.child);f.b(f.seq+0x341,1);
    // Corrupt counts and cycles are bounded. One over the child cap is readable to distinguish the bound mutant.
    f.zero(f.children,(MaxChildren+1)*24);f.d(f.seq+0x430,MaxChildren+1);CHECK(!read(s).sequencesComplete);
    f.d(f.seq+0x430,-1);CHECK(!read(s).sequencesComplete);f.d(f.seq+0x430,1);f.q(f.children,f.child+0x20);
    f.d(f.child+0x430,1);f.q(f.child+0x438,f.children);CHECK(read(s).sequences.size()==2);f.d(f.child+0x430,0);
    f.d(f.seq+0x3a8,MaxEvents+2);CHECK(!read(s).eventsComplete);f.d(f.seq+0x3a8,1);
    f.d(f.layers+0x64,MaxTags+1);CHECK(!read(s).tagsComplete);f.d(f.layers+0x64,1);
    f.d(f.layers+0x10,mod::ui::MaxLayers+1);CHECK(!read(s).ui.menuKnown);f.d(f.layers+0x10,1);
    f.q(f.pages+8,f.menu+8);CHECK(!read(s).ui.menuKnown);f.q(f.pages+8,f.menu);
    f.d(f.seq+0x3a8,MaxPolicies+1);for(unsigned i=0;i<=MaxPolicies;++i)f.q(f.events+8*i,f.event);
    CHECK(read(s).policies.size()==MaxPolicies&&!read(s).eventsComplete);f.d(f.seq+0x3a8,1);
    // The zero master is conditional, not evidence that no other sequences are playing.
    f.q(f.base+Master,0);CHECK(read(s).sequences.empty()&&describe(read(s)).find("all-playing=unknown")!=std::string::npos);f.q(f.base+Master,f.seq+0x20);
    Watch w;auto before=f.reads;CHECK(w.sample(s,0,Callback::Frame).empty()&&f.reads==before);
    for(auto command:{"cutscene on 8-9\n","cutscene on 1-2","cutscene on 1-2\nextra","cutscene once\n","cutscene only 1-2\n"})CHECK(!w.command(command,"1-2"));
    CHECK(!w.command("cutscene on \n","")&&!w.enabled());
    CHECK(w.command("cutscene once 1-2\n","1-2"));CHECK(!w.sample(s,0,Callback::Tick).empty()&&!w.enabled());
    CHECK(w.command("cutscene once 1-2\n","1-2"));CHECK(w.sample(s,5000,Callback::Tick).find("max_any_gap_ms=0 max_gap_ms=0/0")!=std::string::npos);
    CHECK(w.command("cutscene on 1-2\n","1-2"));auto first=w.sample(s,0,Callback::Tick);CHECK(first.find("callback=tick")!=std::string::npos);
    CHECK(w.sample(s,100,Callback::Frame).empty()&&w.sample(s,1100,Callback::Tick).empty()); // no scene, no idle heartbeat
    f.q(f.gs+8,mod::ui::bit(6));auto scene=w.sample(s,1200,Callback::Frame);CHECK(!scene.empty());
    CHECK(w.sample(s,1300,Callback::Tick).empty());CHECK(w.sample(s,2199,Callback::Frame).empty());
    auto heart=w.sample(s,2200,Callback::Tick);
    CHECK(heart.find("callback=tick")!=std::string::npos&&heart.find("max_gap_ms=900/999")!=std::string::npos&&heart.find("max_any_gap_ms=899")!=std::string::npos);
    // Changes inside 100 ms coalesce; native request edges are still sampled on every callback.
    f.b(f.skip+0x20,3);CHECK(w.sample(s,2210,Callback::Frame).empty());
    CHECK(w.sample(s,2220,Callback::Tick).empty());f.b(f.skip+0x20,1);CHECK(w.sample(s,2230,Callback::Frame).empty());
    auto edge=w.sample(s,2300,Callback::Tick);CHECK(edge.find("edges=2")!=std::string::npos&&edge.find("last_set_to_clear_callbacks=2")!=std::string::npos);
    CHECK(w.sample(s,2400,Callback::Frame).empty());
    // A different state, then its restoration within the limit: only the final state is described.
    f.d(f.seq+0x378,24);CHECK(w.sample(s,2410,Callback::Tick).empty());f.d(f.seq+0x378,23);CHECK(w.sample(s,2500,Callback::Frame).empty());
    f.b(f.skip+0x20,3);CHECK(w.sample(s,2510,Callback::Frame).empty());f.deny(f.skip+0x20,1);CHECK(w.sample(s,2520,Callback::Tick).empty());
    f.denied.clear();f.b(f.skip+0x20,1);auto unknown=w.sample(s,2600,Callback::Frame);CHECK(unknown.find("last_set_to_clear_callbacks=2")!=std::string::npos); // did not invent a consumption
    CHECK(w.command("cutscene off 1-2\n","1-2")&&!w.enabled());before=f.reads;CHECK(w.sample(s,3000,Callback::Tick).empty()&&before==f.reads);
    // Requested state also causes a heartbeat before the flags latch.
    f.q(f.gs+8,0);f.q(f.gs+16,mod::ui::bit(49));CHECK(w.command("cutscene on 1-2\n","1-2"));CHECK(!w.sample(s,0,Callback::Frame).empty());CHECK(!w.sample(s,1000,Callback::Tick).empty());
    if(!failures)std::puts("cutscene guarded roots, decoding, command stamps, callback intervals and coalescing passed");
    return failures?1:0;
}
