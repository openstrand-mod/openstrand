#include "cutscene_game.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include "../common/test_support.h"
#include "fakexbox.h"
#include <memory>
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
void rooted(){
    // The root of the sequence behind the player's entity (cutstate.h) names a real-time scene the same on every game.
    std::array<uint8_t,16> a{},b{},zero{};a[0]=0x11;b[0]=0x22;
    auto rt=scene();
    Identify x,y;
    x.sample(rt);x.sample(scene(0));   // x has had a different history (a segment already counted)
    x.root(&a);y.root(&a);
    auto sx=x.sample(rt),sy=y.sample(rt);
    assert(sx.active&&sx.source==IdSource::SequenceUuid&&sx.id==sy.id&&!(sx.id&(1ull<<61)));   // not the fallback's domain
    assert(sx.id==sequenceId(a,Kind::Realtime)&&sequenceId(a,Kind::Realtime)!=sequenceId(a,Kind::Acting)&&sequenceId(a,Kind::Realtime)!=sequenceId(b,Kind::Realtime));
    assert(x.sample(rt).occurrence==sx.occurrence&&y.sample(rt).id==sy.id);
    // A zero root says nothing and the last one stays; the acting scene takes the same root with its own kind.
    x.root(&zero);assert(x.sample(rt).id==sx.id);
    auto ax=x.sample(scene(mod::ui::bit(20)));assert(ax.source==IdSource::SequenceUuid&&ax.kind==Kind::Acting&&ax.id==sequenceId(a,Kind::Acting));
    // Another root inside the scene is another occurrence.
    x.sample(rt);auto before=x.sample(rt);x.root(&b);auto after=x.sample(rt);assert(after.id==sequenceId(b,Kind::Realtime)&&after.occurrence!=before.occurrence);
    // The root goes with the scene: the next scene without one is the fallback again.
    x.sample(scene(0));auto next=x.sample(rt);assert(next.source==IdSource::StorySegment);
    // A movie keeps its movie resource whatever root is known.
    Identify m;m.root(&a);auto movie=scene(mod::ui::bit(18));movie.requested.known=true;movie.requested.uuid[0]=5;
    auto ms=m.sample(movie);assert(ms.source==IdSource::MovieUuid);
    // With the reader on, the first moments of a scene wait for the root (settle plus the wait), then the fallback counts.
    constexpr uint64_t S=Identify::SettleMs;Identify w{S};w.expectRoot(1500);
    assert(!w.sample(rt,1000).active);assert(!w.sample(rt,1000+S+1000).active);
    w.root(&a);auto got=w.sample(rt,1000+S+1100);assert(got.active&&got.source==IdSource::SequenceUuid&&got.id==sequenceId(a,Kind::Realtime));
    Identify late{S};late.expectRoot(1500);assert(!late.sample(rt,1000).active);assert(late.sample(rt,1000+S+1500).source==IdSource::StorySegment);
    // A scene that was announced by its root keeps it when the sequences around it change.
    Identify k;k.root(&a);auto first=k.sample(rt);Sequence seq;seq.playing=1;seq.resource.known=true;seq.resource.uuid[0]=9;auto seqd=rt;seqd.sequences={seq};
    auto same=k.sample(seqd);assert(same.id==first.id&&same.occurrence==first.occurrence);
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
    // Who is in which cutscene: a peer's entry in the cutscene puts him in the together view, first heard at his key; a left entry or a gone peer takes him out.
    GroupView w;mod::groupevents::Answer b;b.read=true;b.full=true;
    mod::groupevents::Event p2;p2.kind="cutscene";p2.party=2;p2.own=false;p2.key=777;p2.value=1;p2.data={1,1,1,0};
    auto p3=p2;p3.party=3;p3.key=777;auto p4=p2;p4.party=4;p4.key=999;
    b.events={p2,p3,p4};w.hear(b,1000);
    assert(w.together.size()==3&&w.together.sameCut(2,3,1000,GroupView::StaleMs)&&!w.together.sameCut(2,4,1000,GroupView::StaleMs));
    b.full=false;w.hear(b,9000);   // said again: still in, still first heard at 1000
    assert(w.together.size()==3&&w.together.sameCut(2,3,9000,GroupView::StaleMs));
    b.events[0].value=0;w.hear(b,9500);assert(w.together.size()==2);   // left
    b.full=true;b.events={p4};w.hear(b,10000);assert(w.together.size()==1);   // 3 is gone from the full read
    auto mine=p2;mine.own=true;mine.party=1;b.events={mine,p4};w.hear(b,10500);assert(w.together.size()==1);   // the own entry is not a peer
    // A peer who moves to another cutscene is first heard again at the new key.
    b.events[1].key=555;w.hear(b,12000);assert(w.together.size()==1);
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
void skipCall(){
    using mod::fakexbox::Image;
    const std::vector<int16_t> steam{0x48,0x83,0xec,0x28,0xe8,0x07,0x75,0xd9,0xff};
    const std::vector<int16_t> xbox{0x48,0x83,0xec,0x28,0xe8,0,0,0,0,0x48,0x8b,0x88,0xb0,0x02,0x00,0x00,0x48,0x83,0xc4,0x28,0xe9,0,0,0,0};
    const uint64_t mark=0x38363d0;
    auto build=[&](bool right,uint8_t bit,bool getterRight,const std::vector<int16_t>& body){
        auto img=std::make_unique<Image>(std::vector<mod::fakexbox::Site>{{0x327b090,0x3836b30,0x19}});
        img->bytes(0x3836b30,body);
        img->rip(0x327b094,1,5,getterRight?0x30125a0:0x3012450);
        const uint32_t rel=uint32_t(mark+(right?0:0x10)-0x3836b49);for(unsigned i=0;i<4;++i)img->mem[0x3836b45+i]=uint8_t(rel>>(8*i));
        img->bytes(mark,{0x48,0x83,0xec,0x28,0x80,0x49,0x20,bit,0xe8});
        return img;};
    // the build's own function: the getter call reaches the hub getter, the jump the marking function
    {auto img=build(true,2,true,xbox);assert(mod::cutscene::native::skipWhy(img->sampler).empty());}
    {auto img=build(false,2,true,xbox);assert(!mod::cutscene::native::skipWhy(img->sampler).empty());}   // the jump goes elsewhere
    {auto img=build(true,2,false,xbox);assert(!mod::cutscene::native::skipWhy(img->sampler).empty());}   // another getter (the fade object's, the same shape)
    {auto img=build(true,4,true,xbox);assert(!mod::cutscene::native::skipWhy(img->sampler).empty());}   // the function marks another bit
    {auto img=build(true,2,true,steam);assert(!mod::cutscene::native::skipWhy(img->sampler).empty());}    // the pinned build's bytes are not this build's
    {auto bad=xbox;bad[12]=0xb8;auto img=build(true,2,true,bad);assert(!mod::cutscene::native::skipWhy(img->sampler).empty());}   // another object offset
    // the pinned build: its own head, no map
    {std::map<uint64_t,uint8_t> mem;const uint64_t at=0x140000000+0x327b090;for(size_t i=0;i<steam.size();++i)mem[at+i]=uint8_t(steam[i]);
     mod::discovery::Sampler s([&](uint64_t a,void* o,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(o)[i]=it->second;}return true;},mod::image::Base(0x140000000,nullptr));
     assert(mod::cutscene::native::skipWhy(s).empty());mem[at+1]^=1;assert(!mod::cutscene::native::skipWhy(s).empty());}
}
void demoSkip(){
    using mod::fakexbox::Image;
    const std::vector<int16_t> head{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x0f,0xb6,0xda,0x48,0x8b,0xf9};
    auto build=[&](int16_t first){auto img=std::make_unique<Image>(std::vector<mod::fakexbox::Site>{{0x3112570,0x3693c20,0x20}});
        auto h=head;h[0]=first;img->bytes(0x3693c20,h);return img;};
    {auto img=build(0x48);assert(mod::cutscene::native::demoSkipWhy(img->sampler).empty());}   // the Xbox build holds the same function there
    {auto img=build(0x49);assert(!mod::cutscene::native::demoSkipWhy(img->sampler).empty());}
    {auto img=std::make_unique<Image>(std::vector<mod::fakexbox::Site>{{0x3112570,0x3693c20,0x20}});assert(!mod::cutscene::native::demoSkipWhy(img->sampler).empty());}
}
int main(){demoSkip();skipCall();identity();settle();rooted();group();hooks();trigger();std::cout<<"cutscene game adapter tests passed\n";}
