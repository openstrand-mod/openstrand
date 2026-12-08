#include "cutscene_game.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include "../common/test_support.h"
using namespace mod::cutscene;
namespace {
struct Fake : testsup::Memory {
    bool refuse=false;unsigned writes=0;
    template<class T> T get(uint64_t a){T v{};assert(read(a,&v,sizeof v));return v;}
    mod::cutscene::Memory memory(){return {[this](uint64_t a,void* o,size_t n){return read(a,o,n);},
        [this](uint64_t a,const void* in,size_t n){if(refuse)return false;++writes;auto p=static_cast<const uint8_t*>(in);for(size_t i=0;i<n;++i)bytes[a+i]=p[i];return true;},
        [](uint64_t a,size_t){return a>=0x9000&&a<0xa000;}};}
    void table(uint64_t vt){put(vt-8,uint64_t(0x8888));for(unsigned i=0;i<MenuHook::Slots;++i)put(vt+i*8,uint64_t(0x9000+i));}
};
State scene(uint64_t flag=mod::ui::bit(6)){State s;s.ui.flagsKnown=true;s.ui.flags=flag;return s;}
Scene playable(){Scene s;s.id=7;s.occurrence=9;s.active=s.skippable=true;return s;}
void identity(){
    // ui.h's names table starts its second word at bit 31: PlayerDied=42, PlayerFainted=43.
    for(unsigned bit:{42u,43u,9u,14u,13u}){Identify personal;
        auto normal=scene();assert(personal.sample(normal).active);
        for(bool next:{false,true}){auto own=normal;if(next)own.ui.next=mod::ui::bit(bit);else own.ui.flags|=mod::ui::bit(bit);
            assert(!personal.sample(own).active);assert(personal.sample(normal).active);}
    }
    Identify a,b;auto rt=scene();auto x=a.sample(rt),y=b.sample(rt);
    assert(x.active&&x.source==IdSource::StorySegment&&x.id==y.id&&x.occurrence==y.occurrence);
    assert((x.id&(1ull<<61))!=0);assert(a.sample(rt).id==x.id&&a.sample(rt).occurrence==x.occurrence);
    auto movie=scene(mod::ui::bit(18));movie.requested.known=true;movie.requested.uuid[0]=5;
    auto m=a.sample(movie);assert(m.source==IdSource::MovieUuid&&!(m.id&(1ull<<61))&&m.id!=x.id);
    movie.requested.uuid[0]=6;auto next=a.sample(movie);assert(next.id!=m.id&&next.occurrence!=m.occurrence);
    assert(next.occurrence==a.sample(movie).occurrence);
    auto load=scene(mod::ui::bit(22));assert(!a.sample(load).active);auto reload=a.sample(movie);assert(reload.id==next.id&&reload.occurrence!=next.occurrence);
    auto r1=b.sample(rt);b.sample(load);auto r2=b.sample(rt);assert(r1.id!=r2.id&&r1.occurrence!=r2.occurrence);
    auto gameplay=scene(0);b.sample(gameplay);assert(b.sample(rt).id==x.id);
    Identify c,d;mod::orders::Order o;o.id=10;o.state=1;o.detail=0;c.orders({o});d.orders({o});
    o.state=4;c.orders({o});assert(c.sample(rt).id!=d.sample(rt).id);
    Identify e,f;auto standard=o;standard.detail=2;e.orders({standard});standard.state=5;e.orders({standard});assert(e.sample(rt).id==f.sample(rt).id);
    auto denied=rt;SkipPolicy p;p.behavior=2;denied.policies.push_back(p);assert(!a.sample(denied).skippable);
    assert(!a.sample(scene(mod::ui::bit(6)|mod::ui::bit(52))).skippable);
    auto choice=rt;choice.ui.menuKnown=true;choice.ui.page=1;choice.ui.pageId=6;assert(!a.sample(choice).skippable);
    Identify g;auto sg=g.sample(rt);Sequence seq;seq.playing=1;seq.resource.known=true;seq.resource.uuid[0]=2;rt.sequences={seq};
    auto sr=g.sample(rt);assert(sr.source==IdSource::StorySegment&&sr.id!=sg.id&&sr.occurrence!=sg.occurrence);
    auto acting=scene(mod::ui::bit(20));assert(g.sample(acting).kind==Kind::Acting);
    // The terminal's own screens carry the Cutscene bit (live, two games): no scene. The hand-in animation (no page) and the pause page are.
    for(int page:{0,1,3,7,8,10,13})  {auto menu=scene(mod::ui::bit(6)|mod::ui::bit(0));menu.ui.menuKnown=true;menu.ui.page=1;menu.ui.pageId=page;Identify h;assert(!h.sample(menu).active);}
    for(unsigned bit:{5u,11u}){Identify h;assert(!h.sample(scene(mod::ui::bit(6)|mod::ui::bit(0)|mod::ui::bit(bit))).active);}
    {Identify h;assert(h.sample(scene(mod::ui::bit(6)|mod::ui::bit(0))).active);}
    {Identify h;auto paused=scene(mod::ui::bit(6)|mod::ui::bit(0)|mod::ui::bit(28));paused.ui.menuKnown=true;paused.ui.page=1;paused.ui.pageId=2;assert(h.sample(paused).active);}
    {Identify h;auto unknown=scene(mod::ui::bit(6)|mod::ui::bit(0));unknown.ui.menuKnown=true;unknown.ui.page=0;assert(h.sample(unknown).active);}
    assert(!g.sample(scene(mod::ui::bit(18))).active); // unknown movie UUID never becomes a fallback movie
    movie.ui.menuKnown=true;movie.ui.page=1;movie.ui.pageId=5;movie.fast.bits=0;assert(!g.sample(movie).pageReady);
    movie.fast.bits=1;assert(g.sample(movie).pageReady);
    movie.fast.bits.reset();movie.ui.pageId=2;assert(g.sample(movie).pageReady);
}
void settle(){
    // Live (two games): after the load that follows a skipped scene, one game sampled a fallback state for one frame before
    // the movie and the other did not. Both must still give the realtime scene after the movie the same id.
    constexpr uint64_t S=Identify::SettleMs;
    auto rt=scene(),load=scene(mod::ui::bit(22)),movie=scene(mod::ui::bit(18));movie.requested.known=true;movie.requested.uuid[0]=9;
    Identify saw{S},missed{S};uint64_t t=1000;
    for(auto* g:{&saw,&missed}){auto first=g->sample(rt,t);assert(!first.active&&first.id==0);assert(!g->sample(rt,t+S-1).active);
        auto held=g->sample(rt,t+S);assert(held.active&&held.source==IdSource::StorySegment);}
    assert(saw.sample(rt,t+S).id==missed.sample(rt,t+S).id);
    t+=2000;for(auto* g:{&saw,&missed})assert(!g->sample(load,t).active);
    auto blip=saw.sample(rt,t+60);assert(!blip.active&&blip.id==0);   // the one frame: no scene yet
    t+=120;auto ma=saw.sample(movie,t),mb=missed.sample(movie,t);assert(ma.active&&mb.active&&ma.id==mb.id);   // a movie counts at once
    t+=3000;for(auto* g:{&saw,&missed})g->sample(rt,t);
    auto after=saw.sample(rt,t+S),other=missed.sample(rt,t+S);assert(after.active&&other.active&&after.id==other.id);
    // A one-sample change inside a held scene keeps that scene: same id and occurrence, still active.
    auto seqd=rt;Sequence seq;seq.playing=1;seq.resource.known=true;seq.resource.uuid[0]=3;seqd.sequences={seq};
    auto flick=saw.sample(seqd,t+S+50);assert(flick.active&&flick.id==after.id&&flick.occurrence==after.occurrence);
    auto back=saw.sample(rt,t+S+100);assert(back.active&&back.id==after.id&&back.occurrence==after.occurrence);
    // A change that holds becomes the next segment after SettleMs.
    saw.sample(seqd,t+S+200);auto next=saw.sample(seqd,t+2*S+200);assert(next.active&&next.id!=after.id&&next.occurrence==after.occurrence+1);
    // Without a settle time (the old behaviour) the blip takes a segment in one game only and the ids part.
    Identify c,d;c.sample(rt);d.sample(rt);c.sample(load);d.sample(load);c.sample(rt);c.sample(movie);d.sample(movie);
    assert(c.sample(rt).id!=d.sample(rt).id);
}
void group(){
    GroupView v;mod::groupevents::Answer a;a.read=true;a.full=true;
    mod::groupevents::Event me;me.kind="cutscene";me.party=1;me.own=true;me.data={1,68,1,0};
    auto peer=me;peer.party=2;peer.own=false;peer.data[1]=4;
    a.events={me,peer};v.hear(a);assert(v.host&&v.gone.empty());
    a.full=false;a.events={peer};v.hear(a);assert(v.host&&v.gone.empty());
    a.full=true;a.events={me};v.hear(a);assert(v.gone.count(2));
    a.full=false;a.events={peer};v.hear(a);assert(!v.gone.count(2));
    a.read=false;a.full=true;a.events.clear();v.hear(a);assert(v.host&&v.gone.empty());
}
void hooks(){
    Fake f;auto mem=f.memory();constexpr uint64_t vt=0x2000,obj=0x3000,other=0x4000,skip=0x5000,klass=0x6000;
    f.table(vt);f.put(obj,vt);f.put(other,vt);f.put(skip,klass);f.put(skip+0x20,uint8_t(0xb7));MenuHook h;
    auto install=[&](uint64_t p){return h.install(mem,p,vt,0x900e,0x9001,0xb000,0xb100);};
    assert(install(obj)&&h.valid(mem)&&f.get<uint64_t>(obj)==h.copy());
    assert(h.original(14)==0x900e&&h.original(1)==0x9001&&h.original(2)==0x9002);
    auto writes=f.writes;assert(install(obj)&&f.writes==writes);
    unsigned votes=0;assert(h.request(mem,skip,klass,false,false,[&]{++votes;}));
    assert(votes==1&&f.get<uint8_t>(skip+0x20)==0xb4); // the request and the pause page go, every unrelated bit stays
    f.put(skip+0x20,uint8_t(0xb7));assert(h.request(mem,skip,klass,true,false,[&]{++votes;}));assert(votes==1&&f.get<uint8_t>(skip+0x20)==0xb7);
    assert(h.request(mem,skip,klass,false,true,[&]{++votes;}));assert(votes==1&&f.get<uint8_t>(skip+0x20)==0xb7);
    unsigned reentered=0;assert(h.request(mem,skip,klass,false,false,[&]{++votes;f.put(skip+0x20,uint8_t(2));
        if(reentered++==0)assert(h.request(mem,skip,klass,false,false,[&]{++votes;}));}));assert(votes==2);
    assert(install(other)&&f.get<uint64_t>(obj)==vt&&h.valid(mem));
    h.died(mem);assert(!h.object()&&f.get<uint64_t>(other)==vt); // destructor restores before native frees
    assert(install(obj));f.put(obj,uint64_t(0x1234));assert(!h.valid(mem));assert(h.restore(mem)&&f.get<uint64_t>(obj)==0x1234);
    assert(!install(obj)); // mismatched vtable, no install
    f.put(obj,vt);f.put(vt+14*8,uint64_t(0x900d));assert(!install(obj));f.table(vt);
    f.refuse=true;assert(!install(obj));f.refuse=false;assert(install(obj));
    // The deciding vote: this press's request goes through untouched; any other is cleared with its page.
    f.put(skip+0x20,uint8_t(0xb7));{unsigned asked=0;assert(h.request(mem,skip,klass,false,false,[&]{++votes;},[&]{++asked;return true;}));assert(asked==1&&f.get<uint8_t>(skip+0x20)==0xb7);}
    f.put(skip+0x20,uint8_t(0xb7));assert(h.request(mem,skip,klass,false,false,[&]{++votes;},[]{return false;}));assert(f.get<uint8_t>(skip+0x20)==0xb4);
    f.put(skip,uint64_t(0));assert(!h.request(mem,skip,klass,false,false,[&]{++votes;}));
    assert(h.restore(mem)&&f.get<uint64_t>(obj)==vt); // exit, reload and each use this same operation
    unsigned filters=0,originals=0;
    assert(h.dispatch([&]{++filters;return true;},[&]{++originals;}));assert(filters==1&&originals==1);
    assert(!h.dispatch([&]{++filters;return false;},[&]{++originals;}));assert(filters==2&&originals==2);
    assert(!h.dispatch([]()->bool{throw 1;},[&]{++originals;}));assert(originals==3);
    assert(h.dispatch([&]{++filters;return h.dispatch([&]{++filters;return true;},[&]{++originals;});},[&]{++originals;}));
    assert(filters==3&&originals==5);
    assert(h.dispatch([&]{++filters;return true;},[&]{++originals;
        assert(h.dispatch([&]{++filters;return true;},[&]{++originals;}));}));assert(filters==4&&originals==7);
}
void trigger(){
    Trigger t;auto s=playable();unsigned opens=0,skips=0;
    Trigger::Ops ops{[&]{++opens;return true;},[&]{++skips;return true;}};
    assert(t.ask(s));t.tick(s,100,ops);assert(opens==1&&skips==0);
    t.tick(s,101,ops);assert(opens==1&&skips==0);s.pageReady=true;t.tick(s,102,ops);assert(skips==1);
    t.tick(s,103,ops);assert(skips==1);t.tick(s,4200,ops);assert(!t.pending());
    assert(t.ask(s));t.tick(s,4300,ops);t.tick(s,4301,ops);assert(skips==2);t.tick(s,8400,ops);assert(!t.ask(s));
    t.reset();s=playable();assert(t.ask(s));t.tick(s,1,ops);s.occurrence++;s.pageReady=true;t.tick(s,2,ops);assert(skips==2&&!t.pending());
    t.reset();s=playable();assert(t.ask(s));t.tick(s,1,ops);s.id++;s.pageReady=true;t.tick(s,2,ops);assert(skips==2&&!t.pending());
    for(unsigned bad=0;bad<4;++bad){t.reset();s=playable();assert(t.ask(s));t.tick(s,1,ops);s.pageReady=true;
        if(bad==0)s.loading=true;
        if(bad==1)s.choice=true;
        if(bad==2)s.skippable=false;
        if(bad==3)s.active=false;
        auto before=skips;t.tick(s,2,ops);assert(skips==before&&!t.pending());assert(!t.ask(s));}
    // The page is closing under a vote that was just cast (live): the mod's own opening waits, uncounted, until it has been gone a moment.
    t.reset();s=playable();opens=0;assert(t.ask(s));s.paused=true;for(unsigned i=0;i<20;++i)t.tick(s,1000+i*50,ops);assert(opens==0&&t.attempts()==0);
    s.paused=false;t.tick(s,2000,ops);assert(opens==0);t.tick(s,3400,ops);assert(opens==0);t.tick(s,3451,ops);assert(opens==1);   // last seen closing at 1950: gone for 1.5 s
    t.reset();s=playable();unsigned failed=0;Trigger::Ops noPage{[&]{++failed;return false;},[&]{assert(false);return false;}};
    assert(t.ask(s));for(unsigned i=0;i<8;++i)t.tick(s,i,noPage);assert(failed==2&&t.exhausted());
    t.reset();failed=0;assert(t.ask(s));for(unsigned i=0;i<5;++i)t.tick(s,i*SkipAckMs,ops);assert(t.exhausted());
}
}
int main(){identity();settle();group();hooks();trigger();std::cout<<"cutscene game adapter tests passed\n";}
