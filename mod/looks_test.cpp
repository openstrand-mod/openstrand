// Other players' looks (looks.h): the porter's outfit read from fake memory laid out like the game's, the wire event, the
// sender's hold, and the dressing of a body in a fake world (suit colour, exos variation with its settle and its retry, the
// colour set again after a variation change, silver and gold left alone, the head items).
#include "looks.h"
#include "gear.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include "../common/test_support.h"
using namespace mod::looks;
namespace {
constexpr uint64_t Image=0x140000000;
struct Mem : testsup::FlatMemory {
    uint64_t next=0x1000;
    Mem():FlatMemory(0x10000000,0x100000){}
    uint64_t alloc(size_t n){uint64_t a=base+next;next+=(n+15)&~size_t(15);return a;}
    mod::discovery::Sampler sampler{reader(),Image};
};
struct Porter {
    Mem m;uint64_t porter,inv,sc;
    Porter(uint8_t suit=9,uint8_t exos=31,uint8_t variant=0,uint8_t cap=24){
        porter=m.alloc(0x6000);inv=m.alloc(0x5000);sc=m.alloc(0xb0);
        m.put(porter,Image+PorterVtable);m.put(porter+PorterInventory,inv);m.put(porter+PorterStreaming,sc);m.put(porter+PorterExos,exos);
        m.put(inv,Image+InventoryVtable);m.put(inv+ComponentOwner,porter);m.put(sc,Image+StreamingVtable);m.put(sc+ComponentOwner,porter);
        m.put(sc+StreamingVariant,variant);
        const uint8_t b[6]={4,5,3,23,cap,suit};m.put_bytes(inv+InventoryOutfit,b,6);
    }
};
// A fake game: what was called on which body.
struct World {
    std::set<uint64_t> bodies;std::map<uint64_t,uint8_t> colour;std::map<uint64_t,uint8_t> exos;std::map<uint64_t,uint64_t> resource;
    unsigned colourCalls=0,adds=0,removes=0,refuseAdds=0,capCalls=0,glassesCalls=0;uint64_t nextResource=0x9000;
    std::map<uint64_t,uint8_t> caps;std::map<std::pair<uint64_t,unsigned>,std::pair<uint8_t,uint8_t>> glasses;
    Api api(){Api a;
        a.valid=[this](uint64_t b){return bodies.count(b)!=0;};
        a.colour=[this](uint64_t b,uint8_t c){++colourCalls;if(c>=SuitColours)return false;colour[b]=c;return true;};
        a.addExos=[this](uint64_t b,uint8_t i)->uint64_t{if(refuseAdds){--refuseAdds;return 0;}++adds;exos[b]=i;colour.erase(b);   // a variation rebuilds the materials
            return resource[b]=nextResource+=0x10;};
        a.removeExos=[this](uint64_t b,uint64_t r){if(resource[b]!=r)return false;++removes;exos.erase(b);resource[b]=0;colour.erase(b);return true;};
        a.cap=[this](uint64_t e,uint8_t c){++capCalls;caps[e]=c;return true;};
        a.glasses=[this](uint64_t e,unsigned s,uint8_t l,uint8_t f){++glassesCalls;glasses[{e,s}]={l,f};return true;};
        return a;}
};
// Runs the dress every StepMs for `ms` from `from`.
uint64_t run(Dress& d,World& w,Api& a,uint64_t body,const Looks& want,const Heads& heads0,uint64_t from,uint64_t ms,std::vector<std::string>* log=nullptr){
    uint64_t t=from;const std::function<Heads()> heads=[&]{return heads0;};
    for(;t<from+ms;t+=Dress::StepMs)d.step(body,want,heads,a,t,[&](const std::string& row){if(log)log->push_back(row);});
    (void)w;return t;
}
}
int main(){
    // ---- reading the porter ----
    {
        Porter p;auto l=read(p.m.sampler,p.porter);
        CHECK(l&&l->suit==9&&l->cap==24&&l->lens[0]==4&&l->lens[1]==5&&l->frame[0]==3&&l->frame[1]==23&&l->exos==31&&l->porterSuit);
        // Another suit (the starting suit): the exos index belongs to another list and is not sent.
        Porter other(9,31,2);auto o=read(other.m.sampler,other.porter);
        CHECK(o&&!o->porterSuit&&o->exos==None&&o->suit==9);
        // The game's "no variation" byte, and one past the list.
        Porter none(9,0xff);CHECK(read(none.m.sampler,none.porter)->exos==None);
        Porter past(9,ExosCount);CHECK(read(past.m.sampler,past.porter)->exos==None);
        // A colour past gold is nothing.
        Porter wild(200);CHECK(read(wild.m.sampler,wild.porter)->suit==None);
        // Components that are not the porter's own are refused.
        Porter a;a.m.put(a.inv+ComponentOwner,uint64_t(1));CHECK(!read(a.m.sampler,a.porter));
        Porter b;b.m.put(b.sc+ComponentOwner,uint64_t(1));CHECK(!read(b.m.sampler,b.porter));
        Porter c;c.m.put(c.inv,Image+0x1234);CHECK(!read(c.m.sampler,c.porter));
        Porter d;d.m.put(d.porter,Image+0x1234);CHECK(!read(d.m.sampler,d.porter));
        CHECK(!read(p.m.sampler,0));
    }
    // ---- the wire ----
    {
        Looks l;l.suit=16;l.cap=24;l.lens[0]=4;l.lens[1]=5;l.frame[0]=3;l.frame[1]=23;l.exos=43;l.porterSuit=true;
        auto e=encode(l);CHECK(e.type==WireType&&isLooks(e)&&(e.ref>>32)==1&&e.ref<(1ull<<53));
        auto back=decode(e);CHECK(back&&*back==l);
        // Every field matters (a swapped pair is a different look).
        Looks m=l;m.lens[0]=5;m.lens[1]=4;auto bm=decode(encode(m));CHECK(bm&&*bm==m&&*bm!=l);
        Looks n=l;n.frame[0]=23;n.frame[1]=3;auto bn=decode(encode(n));CHECK(bn&&*bn==n&&*bn!=l);
        // Not looks: a piece of gear (its ref stays below 2^32), another type.
        ds::CargoEvent piece;piece.type=WireType;piece.item=0x1234;piece.ref=5;CHECK(!isLooks(piece)&&!decode(piece));
        auto wrong=e;wrong.type=6;CHECK(!decode(wrong));
        auto high=e;high.ref|=1ull<<33;CHECK(!decode(high));
        // Malformed: a flag we do not know, a colour past gold, an index past the list.
        auto flag=e;flag.item|=0x80u<<24;CHECK(!decode(flag));
        // The skeleton type and the hood ride in the flags (charlooks.h): each round trips, values past their range are refused.
        for(uint8_t k=0;k<SkeletonTypes;++k)for(uint8_t t=0;t<HoodTypes;++t)for(bool up:{false,true}){
            Looks w=l;w.skeleton=k;w.hood=up;w.hoodType=t;auto bw=decode(encode(w));CHECK(bw&&*bw==w&&(k||up||t?*bw!=l:*bw==l));}
        {Looks w=l;w.skeleton=3;w.hood=true;w.hoodType=2;auto ew=encode(w);
         auto past=ew;past.item=(past.item&~(7u<<25))|(uint32_t(SkeletonTypes)<<25);CHECK(!decode(past));
         auto type=ew;type.item|=3u<<29;CHECK(!decode(type));}
        auto colour=e;colour.item=(colour.item&~0xffu)|17;CHECK(!decode(colour));
        auto index=e;index.item=(index.item&~0xff0000u)|uint32_t(ExosCount)<<16;CHECK(!decode(index));
        // None everywhere is a valid look (a porter with nothing to say).
        Looks blank;auto bb=decode(encode(blank));CHECK(bb&&*bb==blank);
        // The gear receiver ignores the marked event and keeps a set whole.
        mod::gear::WornReceiver rx;CHECK(!rx.feed(e));
        std::optional<mod::gear::WornSet> got;auto set=mod::gear::encode({{0x11,0},{0x22,1}},3);
        for(auto& ev:set)if(auto r=rx.feed(ev))got=r;
        CHECK(got&&got->size()==2);
    }
    // ---- the sender holds a change ----
    {
        Sender tx;Looks a;a.suit=3;Looks b=a;b.suit=4;
        CHECK(!tx.due(a,1000,false)&&!tx.due(a,1000+Sender::Stable-1,false));
        CHECK(tx.due(a,1000+Sender::Stable,false)&&tx.sent()&&*tx.sent()==a);
        CHECK(!tx.due(a,9000,false));                                  // nothing changed
        CHECK(tx.due(a,9000,true));                                    // a new connection sends it again
        // A flicker (the uniform menu's preview) is not sent; what holds is.
        CHECK(!tx.due(b,20000,false)&&!tx.due(a,20500,false)&&!tx.due(b,21000,false));
        CHECK(!tx.due(b,21000+Sender::Stable-1,false)&&tx.due(b,21000+Sender::Stable,false)&&*tx.sent()==b);
        CHECK(!tx.due(std::nullopt,40000,false));                      // an unreadable porter says nothing
        Sender fresh;CHECK(!fresh.due(std::nullopt,0,true));
    }
    // ---- dressing a body ----
    {
        World w;auto api=w.api();const uint64_t body=0x5000;w.bodies.insert(body);Heads none;
        Looks want;want.suit=9;want.porterSuit=true;
        Dress d;std::vector<std::string> log;
        run(d,w,api,body,want,none,0,2000,&log);
        CHECK(w.colour[body]==9&&w.colourCalls==1&&d.colour()==9);   // set once, not every step
        // Silver and gold: the colour variable is left alone (a call would be refused by the game's own limit).
        Looks silver=want;silver.suit=SuitSilver;uint64_t t=run(d,w,api,body,silver,none,2000,2000);
        CHECK(w.colour[body]==9&&w.colourCalls==1);
        Looks gold=want;gold.suit=SuitGold;t=run(d,w,api,body,gold,none,t,2000);CHECK(w.colourCalls==1);
        // The exos variation: the first one needs no wait; the colour is set again after it.
        Looks e=want;e.exos=31;t=run(d,w,api,body,e,none,t,2000);
        CHECK(w.exos[body]==31&&w.adds==1&&d.exos()==31&&w.colour[body]==9&&w.colourCalls==2);
        // A flicker to "none" shorter than the settle changes nothing.
        Looks off=e;off.exos=None;d.step(body,off,{},api,t,{});t+=Dress::StepMs;d.step(body,e,{},api,t,{});t+=Dress::StepMs;
        t=run(d,w,api,body,e,none,t,2000);CHECK(w.removes==0&&w.adds==1&&w.exos[body]==31);
        // A change holds SettleMs, then the old variation goes, the new one comes, the colour follows.
        Looks f=e;f.exos=14;t=run(d,w,api,body,f,none,t,Dress::SettleMs-Dress::StepMs);CHECK(w.removes==0&&w.exos[body]==31);
        t=run(d,w,api,body,f,none,t,3000);CHECK(w.removes==1&&w.adds==2&&w.exos[body]==14&&w.colour[body]==9&&w.colourCalls==3);
        // Another suit's list (the sender's flag): the index is not used and the variation goes.
        Looks other=f;other.porterSuit=false;t=run(d,w,api,body,other,none,t,3000);CHECK(w.exos.count(body)==0&&w.removes==2&&d.exos()==None);
        // A body this game cannot give the variation to: the colour goes on, the add is tried again later.
        World r;auto rapi=r.api();r.bodies.insert(body);r.refuseAdds=2;Dress g;
        run(g,r,rapi,body,e,none,0,1000);CHECK(r.colour[body]==9&&r.adds==0&&g.counters().refused>=1);
        run(g,r,rapi,body,e,none,1000,Dress::RetryMs*3);CHECK(r.adds==1&&r.exos[body]==31&&r.colour[body]==9);
        // A body that is not ours any more (the game replaced it): nothing is called.
        World s;auto sapi=s.api();Dress h;run(h,s,sapi,body,want,none,0,2000);CHECK(s.colourCalls==0);
        // A new body forgets what the old one wore: it is dressed again.
        World u;auto uapi=u.api();u.bodies={body,body+0x100};Dress k;run(k,u,uapi,body,e,none,10000,3000);CHECK(u.adds==1&&u.colourCalls==1);
        run(k,u,uapi,body+0x100,e,none,13000,3000);CHECK(u.adds==2&&u.colourCalls==2&&u.exos[body+0x100]==31&&u.colour[body+0x100]==9);
        // The body goes away between steps: no call after it.
        u.bodies.erase(body+0x100);unsigned calls=u.colourCalls;Looks z=e;z.suit=1;run(k,u,uapi,body+0x100,z,none,16000,2000);CHECK(u.colourCalls==calls);
    }
    // ---- the head items ----
    {
        World w;auto api=w.api();const uint64_t body=0x5000;w.bodies.insert(body);
        Looks want;want.suit=2;want.cap=24;want.lens[0]=4;want.frame[0]=3;want.lens[1]=4;want.frame[1]=23;
        Heads heads;heads.cap=0x6000;heads.glasses[0]=0x6100;heads.glasses[1]=0x6200;
        Dress d;uint64_t t=run(d,w,api,body,want,heads,0,3000);
        CHECK(w.caps[0x6000]==24&&w.capCalls==1&&w.glasses[{0x6100,0}]==std::make_pair(uint8_t(4),uint8_t(3))&&w.glasses[{0x6200,1}]==std::make_pair(uint8_t(4),uint8_t(23)));
        CHECK(w.glassesCalls==2);   // once each
        // A new copy of the cap (the gear was replaced): dressed again; a changed colour: again.
        heads.cap=0x6300;t=run(d,w,api,body,want,heads,t,1000);CHECK(w.caps[0x6300]==24&&w.capCalls==2);
        want.cap=3;t=run(d,w,api,body,want,heads,t,1000);CHECK(w.caps[0x6300]==3&&w.capCalls==3);
        // No copy found (or nothing known): nothing is called.
        World v;auto vapi=v.api();v.bodies.insert(body);Dress e;run(e,v,vapi,body,want,Heads{},0,2000);CHECK(v.capCalls==0&&v.glassesCalls==0);
        Looks unknown=want;unknown.cap=None;unknown.lens[0]=None;World x;auto xapi=x.api();x.bodies.insert(body);Dress y;run(y,x,xapi,body,unknown,heads,0,3000);
        CHECK(x.capCalls==0&&x.glassesCalls==1);
    }
    // ---- several bodies ----
    {
        World w;auto api=w.api();w.bodies={0x5000,0x5100};Dressers ds;std::vector<std::string> log;
        Looks a;a.suit=1;Looks b;b.suit=2;
        auto row=[&](uint64_t key,uint64_t body,std::optional<Looks> l){Dressers::Wearer x;x.key=key;x.body=body;x.looks=l;return x;};
        for(uint64_t t=0;t<2000;t+=Dress::StepMs)ds.tick({row(7,0x5000,a),row(8,0x5100,b),row(9,0x5200,a),row(10,0x5300,std::nullopt)},api,t,[&](const std::string& s){log.push_back(s);});
        CHECK(w.colour[0x5000]==1&&w.colour[0x5100]==2&&w.colour.size()==2);   // nobody else's colour on a body; nothing for a body that is not there or a player never heard
        CHECK(ds.size()==3&&ds.of(7)&&ds.of(8)&&!ds.of(10)&&!log.empty()&&log.front().rfind("LOOKS player ",0)==0);
        // A player who leaves is forgotten; when he comes back he is dressed again.
        ds.tick({row(8,0x5100,b)},api,3000,{});CHECK(ds.size()==1&&!ds.of(7));
        w.colour.clear();ds.tick({row(7,0x5000,a),row(8,0x5100,b)},api,4000,{});ds.tick({row(7,0x5000,a),row(8,0x5100,b)},api,4300,{});
        CHECK(w.colour[0x5000]==1);
    }
    // ---- finding the head items ----
    {
        Mem m;uint64_t body=m.alloc(0x200);
        auto comp=[&](uint32_t hash){uint64_t res=m.alloc(0x40),text=m.alloc(0x40),c=m.alloc(0x80);
            m.put(text-0xc,hash);m.put(res+0x20,text);m.put(c+0x30,res);return c;};
        auto child=[&](std::vector<uint32_t> hashes){uint64_t e=m.alloc(0x200),array=m.alloc(8*hashes.size()+8);
            m.put<uint32_t>(e+mod::gear::ComponentCount,uint32_t(hashes.size()));m.put(e+mod::gear::ComponentArray,array);
            for(size_t i=0;i<hashes.size();++i){m.put(array+8*i,comp(hashes[i]));}
            return e;};
        uint64_t pack=child({0x1111}),cap=child({0x2222,CapTag}),gA=child({GlassesTag[0]}),gB=child({GlassesTag[1]}),hat=child({0x3333});
        std::vector<uint64_t> kids={pack,cap,gA,hat,gB};
        m.put<uint64_t>(body+mod::gear::FirstChild,kids[0]);
        for(size_t i=0;i<kids.size();++i)m.put<uint64_t>(kids[i]+mod::gear::NextSibling,i+1<kids.size()?kids[i+1]:0);
        auto h=headsOf(m.sampler,body);CHECK(h.cap==cap&&h.glasses[0]==gA&&h.glasses[1]==gB);
        // A string whose hash the game has not cached yet (0xffffffff): the hash is worked out from the string, the game's own way
        // (CRC32C of the bytes, 31 bits). A reference CRC32C and the standard check value pin the function.
        {
            const uint8_t check[]={'1','2','3','4','5','6','7','8','9'};
            CHECK((crc32c(check,9,0xffffffffu)^0xffffffffu)==0xE3069283u);
            // The tags are the game's own hashes of the accessory component resource names (the entity resources say
            // cap00, cap01, cap02, glasses_a..d; the game's tag map 0x283EF40 knows all seven). These three are the
            // ones the colour handler 0x284CEB0 applies; a wrong constant would silently leave cap/glasses unset.
            const auto hashOf=[](const char* text){return crc32c(reinterpret_cast<const uint8_t*>(text),std::strlen(text),0)&0x7fffffffu;};
            CHECK(hashOf("cap00")==CapTag);
            CHECK(hashOf("glasses_a")==GlassesTag[0]);
            CHECK(hashOf("glasses_b")==GlassesTag[1]);
            CHECK(hashOf("cap01")==0x114950afu&&hashOf("cap02")==0x0219a35bu);   // the other head items the map knows
            CHECK(hashOf("glasses_c")==0x00a0a39bu&&hashOf("glasses_d")==0x546ac770u);
            std::string name="cap_01";uint32_t want=0;
            {uint32_t v=0;for(char ch:name){v^=uint8_t(ch);for(int k=0;k<8;++k)v=v&1?(v>>1)^0x82F63B78u:v>>1;}want=v&0x7fffffffu;}
            uint64_t res=m.alloc(0x40),text=m.alloc(0x40),c=m.alloc(0x80),array=m.alloc(16),e=m.alloc(0x200);
            m.put<uint32_t>(text-0xc,0xffffffffu);m.put<uint32_t>(text-8,uint32_t(name.size()));m.put_bytes(text,name.data(),name.size());
            m.put(res+0x20,text);m.put(c+0x30,res);m.put(array,c);m.put<uint32_t>(e+mod::gear::ComponentCount,1);m.put(e+mod::gear::ComponentArray,array);
            CHECK(nameHash(m.sampler,text)==want&&want!=0);
            m.put<uint64_t>(body+mod::gear::FirstChild,e);m.put<uint64_t>(e+mod::gear::NextSibling,0);
            Tags tags;tags.cap=want;CHECK(headsOf(m.sampler,body,tags).cap==e);
            m.put<uint32_t>(text-0xc,want);CHECK(nameHash(m.sampler,text)==want);   // cached: taken as it is
        }
        // A body with no children has no heads.
                m.put<uint64_t>(body+mod::gear::FirstChild,0);CHECK(!headsOf(m.sampler,body).cap);
    }
    if(failures)return 1;
    std::puts("looks tests passed");
    return 0;
}
