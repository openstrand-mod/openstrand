// The partner's gear (gear.h): the porter's child tree read from fake memory laid out like the live porter of
// 2026-11-08 (visible cuffs and backpack with pouches and a carried corpse; hidden armour; the Odradek), the plan of
// pieces worth copying, and the mirror that makes, attaches, shows/hides and removes the copies in a fake world.
#include "gear.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include "../common/test_support.h"
#ifdef _WIN32
#include <windows.h>
#endif
using namespace mod::gear;
namespace {
constexpr uint64_t Image=0x140000000,CargoVtable=0x3dd8cc8,OdradekVtable=0x3da2ee8,OtherMover=0x3deddd8;
struct Mem : testsup::FlatMemory {
    uint64_t next=0x1000;
    Mem():FlatMemory(0x10000000,0x100000){}
    uint64_t alloc(size_t n){uint64_t a=base+next;next+=(n+15)&~size_t(15);return a;}
    mod::discovery::Sampler sampler{reader(),Image};
    uint64_t entity(uint64_t vtable,bool visible){uint64_t e=alloc(0x100);put(e,Image+vtable);put<uint64_t>(e+Flags,visible?0x8032844453:0x8031850551);return e;}
    void helper(uint64_t e,uint64_t moverVtable,const char* name){uint64_t m=alloc(0xc0),t=alloc(64);put(m,Image+moverVtable);
        put_bytes(t,name,std::strlen(name)+1);put(m+HelperName,t);put(e+Mover,m);}
    void children(uint64_t parent,const std::vector<uint64_t>& kids){
        put<uint64_t>(parent+FirstChild,kids.empty()?0:kids[0]);
        for(size_t i=0;i<kids.size();++i)put<uint64_t>(kids[i]+NextSibling,i+1<kids.size()?kids[i+1]:0);}
};
struct Porter {
    Mem m;uint64_t porter,armour,armour2,cuff,backpack,pouch,corpse,item,odradek,odradekChild,bare,hiddenPack,hiddenPackChild;
    Porter(){
        porter=m.entity(0x3d7d0d8,true);
        armour=m.entity(EntityVtable,false);m.helper(armour,HelperMoverVtable,"HLP_Waist_l_armor");
        armour2=m.entity(EntityVtable,false);m.helper(armour2,HelperMoverVtable,"HLP_Waist_l_armor");
        cuff=m.entity(EntityVtable,true);m.helper(cuff,HelperMoverVtable,"HLP_Hcuf");
        backpack=m.entity(BackpackVtable,true);m.helper(backpack,BackpackMoverVtable,"HLP_Backpack");
        corpse=m.entity(CargoVtable,true);m.helper(corpse,OtherMover,"HLP_DeadBody_3rd");
        pouch=m.entity(EntityVtable,true);m.helper(pouch,HelperMoverVtable,"HLP_PodPouch_2nd");
        item=m.entity(EntityVtable,true);m.helper(item,HelperMoverVtable,"HLP_Item_c");
        bare=m.entity(EntityVtable,true);   // no mover: not copied
        odradek=m.entity(OdradekVtable,true);m.helper(odradek,HelperMoverVtable,"HLP_Odradek");
        odradekChild=m.entity(EntityVtable,true);m.helper(odradekChild,HelperMoverVtable,"HLP_Oderadek");
        hiddenPack=m.entity(EntityVtable,false);m.helper(hiddenPack,HelperMoverVtable,"HLP_Bbp");
        hiddenPackChild=m.entity(EntityVtable,true);m.helper(hiddenPackChild,HelperMoverVtable,"HLP_DogTag");
        m.children(porter,{armour,cuff,backpack,odradek,bare,hiddenPack,armour2});
        m.children(backpack,{corpse,pouch,item});m.children(odradek,{odradekChild});m.children(hiddenPack,{hiddenPackChild});
    }
};
// A fake engine: entities it made, their parents and helpers, visibility, removals.
struct World {
    struct E{uint64_t resource=0,parent=0;std::string helper;bool visible=true,removed=false;};
    std::map<uint64_t,E> made;uint64_t next=0x70000000;unsigned refuse=0,creates=0,removes=0,deadReads=0;std::set<uint64_t> sources,dead;std::vector<uint64_t> order;
    Api api(){Api a;
        a.resource=[this](uint64_t e){deadReads+=dead.count(e);return e^0x5000000000ULL;};   // the native getter faults on a freed entity
        a.sourceValid=[this](uint64_t e,uint64_t){return !dead.count(e);};
        a.create=[this](uint64_t r,const mod::puppet::Transform&){++creates;if(refuse){--refuse;return uint64_t(0);}uint64_t e=next+=0x400;made[e].resource=r;return e;};
        a.attach=[this](uint64_t e,uint64_t p,const std::string& h){made.at(e).parent=p;made.at(e).helper=h;};
        a.visible=[this](uint64_t e,bool on){made.at(e).visible=on;};
        a.remove=[this](uint64_t e){++removes;order.push_back(e);made.at(e).removed=true;};
        a.alive=[this](uint64_t e){auto it=made.find(e);return it!=made.end()&&!it->second.removed;};
        return a;}
    const E* byHelper(const std::string& h){for(auto& [k,v]:made)if(v.helper==h&&!v.removed)return &v;return nullptr;}
    uint64_t parentOf(const std::string& h,uint64_t parent=0){for(auto& [k,v]:made)if(v.helper==h&&!v.removed&&(!parent||v.parent==parent))return v.parent;return 0;}
    uint64_t idOf(const std::string& h){for(auto& [k,v]:made)if(v.helper==h&&!v.removed)return k;return 0;}
    unsigned live(){unsigned n=0;for(auto& [k,v]:made)n+=!v.removed;return n;}
};
struct BackpackWorld {
    Mem m;uint64_t porter=m.alloc(0x700),real=pack(porter),copy=pack(porter),other=m.alloc(0x100);
    std::map<uint32_t,uint64_t> names;std::set<uint64_t> live{copy};unsigned sets=0,adds=0,erases=0;
    std::vector<std::string> log;
    uint64_t pack(uint64_t parent){uint64_t e=m.alloc(0x5600);m.put(e,Image+BackpackVtable);m.put(e+ParentOffset,parent);
        for(auto off:BackpackChildren){uint64_t child=m.entity(EntityVtable,true);m.put(child+ParentOffset,e);m.put(e+off,child);}return e;}
    uint64_t get(uint64_t at){uint64_t v=0;CHECK(m.sampler.read(at,&v,8));return v;}
    BackpackWorld(){m.children(porter,{real});}
    BackpackApi api(){BackpackApi a;
        a.set=[this](uint64_t p,uint64_t e){CHECK(p==porter);++sets;m.put(p+PorterBackpack,e?e+0x20:0);};
        a.find=[this](uint32_t n)->std::optional<uint64_t>{auto it=names.find(n);return it==names.end()?0:it->second;};
        a.erase=[this](uint32_t n){++erases;names.erase(n);};
        a.add=[this](uint32_t n,uint64_t e){++adds;names.emplace(n,e);};   // native duplicate rule
        a.alive=[this](uint64_t e){return live.count(e)!=0;};return a;}
    BackpackRestore guard(bool checked=true){return BackpackRestore(m.sampler,api(),checked,[this](const std::string& row){log.push_back(row);});}
    void stolen(){m.children(porter,{copy,real});m.put(porter+PorterBackpack,copy+0x20);
        for(unsigned i=0;i<2;++i)names[BackpackNames[i]]=get(copy+BackpackChildren[i]);}
    void correct(){CHECK(get(porter+PorterBackpack)==real+0x20);
        for(unsigned i=0;i<2;++i)CHECK(names[BackpackNames[i]]==get(real+BackpackChildren[i]));}
};
std::vector<std::string> lines;
}
int main(){
    Porter p;
    auto nodes=snapshot(p.m.sampler,p.porter);
    // Snapshot: depth first, parents before children, helper names read, the porter itself excluded.
    CHECK(nodes.size()==12);
    CHECK(!nodes.empty()&&nodes[0].entity==p.armour&&nodes[0].helper=="HLP_Waist_l_armor"&&nodes[0].parent==-1);
    std::map<uint64_t,int> at;for(int i=0;i<int(nodes.size());++i)at[nodes[i].entity]=i;
    CHECK(at.count(p.pouch)&&nodes[at[p.pouch]].parent==at[p.backpack]&&at[p.backpack]<at[p.pouch]);
    CHECK(at.count(p.bare)&&nodes[at[p.bare]].helper.empty());
    // Cost: one copy per entity and per mover, one per helper name (not one read per field; live, ~1000 reads a
    // second with a full cargo stack). A reader that refuses anything over 8 bytes (each block's end on an unreadable
    // page) gets the same tree field by field.
    {
        auto before=p.m.sampler.reads;auto again=snapshot(p.m.sampler,p.porter);auto cost=p.m.sampler.reads-before;
        CHECK(again.size()==nodes.size()&&cost<=3*nodes.size()+1);
        Porter f;mod::discovery::Sampler narrow{[&f](uint64_t a,void* out,size_t n){if(n>8||a<f.m.base||a-f.m.base+n>f.m.bytes.size())return false;
            std::memcpy(out,f.m.bytes.data()+(a-f.m.base),n);return true;},Image};
        auto slow=snapshot(narrow,f.porter);CHECK(slow.size()==nodes.size());
        for(size_t i=0;i<slow.size()&&i<nodes.size();++i)CHECK(slow[i].vtable==nodes[i].vtable&&slow[i].flags==nodes[i].flags&&slow[i].parent==nodes[i].parent&&slow[i].moverVtable==nodes[i].moverVtable);
    }
    // Plan: visible cuffs, backpack, pouch and item; not the armour (hidden), the corpse (cargo), the Odradek and
    // its child, the bare entity, or the visible child of a hidden pouch.
    auto pieces=plan(nodes,Image);
    std::vector<std::string> helpers;for(auto& x:pieces)helpers.push_back(x.helper);
    CHECK((helpers==std::vector<std::string>{"HLP_Hcuf","HLP_Backpack"}));
    CHECK(pieces.size()==2&&pieces[0].parent==-1&&pieces[1].parent==-1&&pieces[0].source==p.cuff&&pieces[1].source==p.backpack);
    // The mirror still attaches an explicit nested piece to its parent's copy (used below).
    pieces.push_back({p.pouch,1,"HLP_PodPouch_2nd"});pieces.push_back({p.item,1,"HLP_Item_c"});
    // Bounds: a sibling cycle and a self-parented child end within the caps; an unterminated helper name is empty.
    {
        Porter c;c.m.put<uint64_t>(c.item+NextSibling,c.corpse);c.m.put<uint64_t>(c.pouch+FirstChild,c.pouch);
        auto n=snapshot(c.m.sampler,c.porter);CHECK(n.size()<=MaxNodes);
        Porter u;uint64_t mv=0;std::memcpy(&mv,u.m.bytes.data()+(u.cuff+Mover-u.m.base),8);uint64_t t=u.m.alloc(128);
        std::memset(u.m.bytes.data()+(t-u.m.base),'A',128);u.m.put(mv+HelperName,t);
        auto un=snapshot(u.m.sampler,u.porter);for(auto& x:un)if(x.entity==u.cuff)CHECK(x.helper.empty());
        CHECK(plan(un,Image).size()==1);
        CHECK(snapshot(u.m.sampler,0).empty());
    }
    // Mirror: two pieces per tick, children attached to the copy of their parent at the same helper.
    World w;Mirror mirror(w.api(),[](const std::string& s){lines.push_back(s);});
    mod::puppet::Transform t{};const uint64_t body=0x60000000,world=p.porter;auto get=[&]{return pieces;};
    const unsigned settle=Mirror::CheckEvery*(Mirror::StableChecks-1)+1;   // ticks until a new body's first plan
    auto ticks=[&](uint64_t b,uint64_t wd,unsigned n,bool shown){for(unsigned i=0;i<n;++i)mirror.tick(b,wd,get,t,shown);};
    ticks(body,world,settle+10,false);CHECK(w.creates==0);   // a hidden (parked) body: nothing read or made
    ticks(body,world,settle-1,true);CHECK(w.creates==0);     // not yet read StableChecks times
    ticks(body,world,1,true);CHECK(w.live()==2);
    ticks(body,world,1,true);CHECK(w.live()==4&&mirror.done());
    CHECK(w.parentOf("HLP_Hcuf")==body&&w.parentOf("HLP_Backpack")==body);
    CHECK(w.idOf("HLP_Backpack")&&w.parentOf("HLP_PodPouch_2nd")==w.idOf("HLP_Backpack"));
    CHECK(w.byHelper("HLP_Item_c")&&w.byHelper("HLP_Item_c")->resource==(p.item^0x5000000000ULL));
    for(auto& [k,v]:w.made)CHECK(v.visible);
    // Visibility follows the body; nothing is made twice.
    ticks(body,world,1,false);for(auto& [k,v]:w.made)CHECK(!v.visible);
    ticks(body,world,1,true);for(auto& [k,v]:w.made)CHECK(v.visible);
    ticks(body,world,Mirror::CheckEvery*(Mirror::StableChecks+2),true);
    CHECK(w.creates==4&&w.live()==4);
    // A new body in the same world: the old copies are removed, new ones made on the new body.
    const uint64_t body2=0x61000000;
    ticks(body2,world,settle+2,true);
    CHECK(w.removes==4&&w.live()==4&&w.parentOf("HLP_Hcuf")==body2);
    // A new world: the old copies belong to the old world and are never touched; the new body gets its own.
    unsigned removes=w.removes;const uint64_t world2=world+0x100000,body3=0x62000000;
    ticks(body3,world2,settle+2,true);
    CHECK(w.removes==removes&&w.parentOf("HLP_Hcuf",body3)==body3);
    CHECK(mirror.made()==4);
    // The body gone: the copies are removed.
    mirror.tick(0,world2,get,t,true);
    CHECK(w.removes==removes+4&&mirror.made()==0);
    // Refusals: the engine refuses three times, the mirror gives up (no endless retries); the parent refused means
    // its children are not made.
    {
        World r;r.refuse=10;Mirror m2(r.api(),[](const std::string& s){lines.push_back(s);});
        std::vector<Piece> flat;for(const char* h:{"HLP_Hcuf","HLP_Ammo","HLP_Boot","HLP_Head","HLP_Bbcord"})flat.push_back({p.cuff,-1,h});
        for(unsigned i=0;i<settle+10;++i)m2.tick(body,world,[&]{return flat;},t,true);
        CHECK(r.creates==3&&r.live()==0);
        World r2;Mirror m3(r2.api(),[](const std::string& s){lines.push_back(s);});
        std::vector<Piece> only={{p.backpack,-1,"HLP_Backpack"},{p.pouch,0,"HLP_PodPouch_2nd"}};
        r2.refuse=1;for(unsigned i=0;i<settle+4;++i)m3.tick(body,world,[&]{return only;},t,true);
        CHECK(r2.creates==1&&r2.live()==0);
    }
    // Stop removes the copies and keeps them away; start brings them back.
    {
        World s;Mirror m4(s.api(),[](const std::string& x){lines.push_back(x);});
        for(unsigned i=0;i<settle+3;++i)m4.tick(body,world,get,t,true);
        CHECK(s.live()==4);
        m4.stop();CHECK(s.live()==0);
        for(unsigned i=0;i<settle+3;++i)m4.tick(body,world,get,t,true);
        CHECK(s.live()==0);
        m4.start();for(unsigned i=0;i<settle+3;++i)m4.tick(body,world,get,t,true);
        CHECK(s.live()==4);
    }
    // Re-plan: the porter's gear read again every CheckEvery ticks; a different set seen StableChecks times in a row
    // replaces the copies; a one-check flicker, an empty set, or a change while the body is hidden does not.
    {
        World r;Mirror m5(r.api(),[](const std::string& x){lines.push_back(x);});
        std::vector<Piece> a={{p.cuff,-1,"HLP_Hcuf"},{p.backpack,-1,"HLP_Backpack"}},b=a,empty;b.push_back({p.armour,-1,"HLP_Boot"});
        std::vector<Piece>* now=&a;auto plan=[&]{return *now;};
        auto run=[&](unsigned ticks,bool shown=true){for(unsigned i=0;i<ticks;++i)m5.tick(body,world,plan,t,shown);};
        run(settle+1);CHECK(r.live()==2&&r.creates==2);
        now=&b;run(Mirror::CheckEvery*(Mirror::StableChecks-1));
        now=&a;run(Mirror::CheckEvery);                       // back before the third check: a flicker
        now=&b;run(Mirror::CheckEvery*(Mirror::StableChecks-1));
        CHECK(r.creates==2&&r.removes==0);
        now=&empty;run(Mirror::CheckEvery*(Mirror::StableChecks+2));
        CHECK(r.creates==2&&r.removes==0&&r.live()==2);
        now=&b;run(Mirror::CheckEvery*(Mirror::StableChecks+2),false);   // hidden: not read
        CHECK(r.creates==2&&r.removes==0);
        run(Mirror::CheckEvery*Mirror::StableChecks+2);
        CHECK(r.removes==0&&r.creates==3&&r.live()==3&&r.parentOf("HLP_Boot")==body);   // only the new piece is made
        run(Mirror::CheckEvery*(Mirror::StableChecks+2));
        CHECK(r.creates==3);                                  // stable again: nothing more
        // The same gear in another order, or handed out as other entities of the same resources: nothing is touched.
        std::vector<Piece> c={b[2],b[0],b[1]};now=&c;run(Mirror::CheckEvery*(Mirror::StableChecks+2));
        CHECK(r.creates==3&&r.removes==0&&r.live()==3);
        // This porter's own piece on a helper becomes another resource (the cuff at a terminal): the copy stays.
        std::vector<Piece> e=c;e[1].source=p.armour;now=&e;run(Mirror::CheckEvery*(Mirror::StableChecks+2));
        CHECK(r.creates==3&&r.removes==0&&r.live()==3);
        // One piece taken off: only its copy goes.
        std::vector<Piece> d={b[1],b[2]};now=&d;run(Mirror::CheckEvery*(Mirror::StableChecks+2));
        CHECK(r.creates==3&&r.removes==1&&r.live()==2&&!r.byHelper("HLP_Hcuf")&&r.byHelper("HLP_Boot"));
    }
    // The partner's own gear: identities (helper hash, ordinal among same-helper direct children), the plan from the
    // partner's set (pieces this porter hides are copied too; cargo and nested pieces never), and the wire.
    {
        auto w=worn(nodes,Image);
        CHECK((w==WornSet{{helperHash("HLP_Hcuf"),0},{helperHash("HLP_Backpack"),0}}));
        WornSet theirs{{helperHash("HLP_Backpack"),0},{helperHash("HLP_Waist_l_armor"),1},{helperHash("HLP_DeadBody_3rd"),0},{helperHash("HLP_PodPouch_2nd"),0}};
        auto pf=planFor(nodes,Image,theirs);
        CHECK(pf.size()==2&&pf[0].source==p.backpack&&pf[1].source==p.armour2&&pf[1].helper=="HLP_Waist_l_armor");
        CHECK(planFor(nodes,Image,{}).empty());
        // The pieces behind the identities, for the gear looks (gearlook.h): in the order of worn(), and found again by identity.
        auto sources=wornSources(nodes,Image);
        CHECK(sources.size()==w.size()&&sources.size()==2&&sources[1]==p.backpack&&sources[0]==sourceFor(nodes,Image,w[0])&&sourceFor(nodes,Image,w[1])==p.backpack);
        CHECK(sourceFor(nodes,Image,{helperHash("HLP_Waist_l_armor"),1})==p.armour2&&sourceFor(nodes,Image,{helperHash("HLP_Backpack"),3})==0&&sourceFor(nodes,Image,{helperHash("HLP_DeadBody_3rd"),0})==0&&sourceFor({},Image,w[0])==0);
        // Wire round trip, an empty set, and a broken run (another generation in the middle) dropped.
        WornReceiver rx;std::optional<WornSet> got;
        for(auto& e:encode(theirs,5)){CHECK(e.type==GearWireType);auto r=rx.feed(e);if(r)got=r;}
        CHECK(got&&*got==theirs);
        auto one=encode(theirs,6),two=encode(w,7);std::optional<WornSet> mixed;
        for(auto* e:{&one[0],&one[1],&two[1],&one[2],&one[3]})if(auto r=rx.feed(*e))mixed=r;
        CHECK(!mixed);
        got.reset();for(auto& e:encode({},8))if(auto r=rx.feed(e))got=r;CHECK(got&&got->empty());
        ds::CargoEvent junk;junk.type=GearWireType;junk.ref=1ull<<40;CHECK(!rx.feed(junk));
        junk.ref=uint64_t(MaxPieces+1)<<5;CHECK(!rx.feed(junk));
        // Sender: after Stable ms, once; again after a reconnect even when unchanged; a change after MinGap.
        WornSender tx;CHECK(tx.observe(w,true,1000).empty());CHECK(tx.observe(w,true,1000+WornSender::Stable).size()==2);
        CHECK(tx.observe(w,true,5000).empty());
        CHECK(tx.observe(w,false,6000).empty());CHECK(tx.observe(w,true,6100).size()==2);
        CHECK(tx.observe(theirs,true,7000).empty());CHECK(tx.observe(theirs,true,7000+WornSender::Stable).size()==4);
    }
    // The empty carrier a backpack copy gets: the game's slot lookup (2c52010, emulated) finds a slot for every type,
    // and no slot holds a stack or an item; the component search finds the carrier component among others.
    {
        auto c=std::make_unique<EmptyCarrier>();auto* base=reinterpret_cast<const unsigned char*>(c->address());
        auto lookup=[](const unsigned char* carrier,uint8_t type)->const unsigned char*{
            uint64_t array=0;int32_t count=0;std::memcpy(&array,carrier+0x18,8);std::memcpy(&count,carrier+0x10,4);
            for(int32_t i=0;i<count;++i){uint64_t slot=0;std::memcpy(&slot,reinterpret_cast<const void*>(array+8*uint64_t(i)),8);
                if(reinterpret_cast<const unsigned char*>(slot)[1]==type)return reinterpret_cast<const unsigned char*>(slot);}
            return nullptr;};
        for(unsigned t=0;t<CarrierSlotTypes;++t){auto* s=lookup(base,uint8_t(t));CHECK(s);
            if(s){int32_t items=0,stacks=0;std::memcpy(&items,s+4,4);std::memcpy(&stacks,s+0x18,4);CHECK(items==0&&stacks==0);}}
#ifdef _WIN32
        // The game enters the carrier's and each slot's critical section (2c5ce00): they must be usable.
        auto usable=[](unsigned char* at){auto* cs=reinterpret_cast<CRITICAL_SECTION*>(at);
            if(!TryEnterCriticalSection(cs))return false;
            LeaveCriticalSection(cs);return true;};
        CHECK(usable(c->carrier+CarrierLock));
        for(auto& s:c->slot)CHECK(usable(s+SlotLock));
#endif
        Mem m;uint64_t e=m.entity(BackpackVtable,true),arr=m.alloc(32),other=m.alloc(0x60),comp=m.alloc(0x60);
        m.put(other,Image+0x3cfb710);m.put(comp,Image+CarrierComponentVtable);m.put<uint32_t>(e+ComponentCount,2);m.put(e+ComponentArray,arr);
        m.put(arr,other);m.put(arr+8,comp);
        CHECK(carrierComponent(m.sampler,e)==comp);
        m.put<uint32_t>(e+ComponentCount,1);CHECK(carrierComponent(m.sampler,e)==0);
        m.put<uint32_t>(e+ComponentCount,100000);m.put<uint64_t>(arr+8,0);CHECK(carrierComponent(m.sampler,e)==0);
    }
    // Several bodies (Mirrors): the partner (key 0) and other players (their ids), one Api and one budget.
    {
        World w;std::map<uint64_t,Site> sites;lines.clear();
        Mirrors set(w.api(),[&](uint64_t b)->std::optional<Site>{auto it=sites.find(b);if(it==sites.end())return std::nullopt;return it->second;},
                    [&]{return snapshot(p.m.sampler,p.porter);},Image,[](const std::string& s){lines.push_back(s);});
        uint64_t world=p.porter;const uint64_t partner=0x60000000;
        auto body=[](uint64_t k){return 0x61000000+k*0x1000;};
        auto ofBody=[&](uint64_t b){unsigned n=0;for(auto& [k,v]:w.made)n+=!v.removed&&v.parent==b;return n;};
        const WornSet pack{{helperHash("HLP_Backpack"),0}},both{{helperHash("HLP_Hcuf"),0},{helperHash("HLP_Backpack"),0}},armour{{helperHash("HLP_Waist_l_armor"),1}};
        // The partner without a set (this porter's visible gear: cuff and backpack), six players with a set each, one
        // player (7) who has sent none, and one (8) whose body cannot be read.
        std::vector<Wearer> all;all.push_back({0,partner,std::nullopt,true});sites[partner]={true,{}};
        for(uint64_t k=1;k<=6;++k){all.push_back({k,body(k),k%2?pack:both,false});sites[body(k)]={true,{}};}
        all.push_back({7,body(7),std::nullopt,false});sites[body(7)]={true,{}};
        all.push_back({8,body(8),pack,false});
        auto at=[&](uint64_t key)->Wearer& {for(auto& x:all)if(x.key==key)return x;return all.front();};
        const unsigned settle=Mirror::CheckEvery*(Mirror::StableChecks-1)+1;unsigned worst=0;
        auto run=[&](unsigned n){for(unsigned i=0;i<n;++i){auto before=w.creates;set.tick(world,all);worst=std::max(worst,w.creates-before);}};
        run(settle);CHECK(w.creates==0);
        run(1);CHECK(w.creates==Mirrors::PerTick);           // nine bodies due in one tick: the budget of one
        run(40);
        CHECK(worst==Mirrors::PerTick);
        CHECK(w.live()==11&&set.made()==11&&set.made(0)==2&&set.made(1)==1&&set.made(2)==2&&set.made(6)==2);
        CHECK(ofBody(partner)==2);for(uint64_t k=1;k<=6;++k)CHECK(ofBody(body(k))==(k%2?1u:2u));   // each on its own body
        CHECK(set.copyAt(1,"HLP_Backpack")&&w.made.at(set.copyAt(1,"HLP_Backpack")).parent==body(1)&&!set.copyAt(1,"HLP_Hcuf"));
        CHECK(set.made(7)==0&&ofBody(body(7))==0);           // no set from that player: nothing, not this porter's gear
        CHECK(set.made(8)==0&&ofBody(body(8))==0);           // nothing is made at a place that cannot be read
        {bool named=false,plain=false;for(auto& l:lines){named|=l.rfind("GEAR player 1 plan:",0)==0;plain|=l.rfind("GEAR plan:",0)==0;}CHECK(named&&plain);}
        // The porter is read once per look of the partner's mirror, and once more per ReadEvery ticks for all others.
        {auto before=set.reads();run(200);CHECK(set.reads()-before<=2*(200/Mirror::CheckEvery)+2);CHECK(set.reads()>before);}
        CHECK(w.creates==11&&w.removes==0);
        // One body hidden: its copies and no others.
        sites[body(2)].shown=false;run(1);
        for(auto& [k,v]:w.made)CHECK(v.visible==(v.parent!=body(2)));
        sites[body(2)].shown=true;run(1);for(auto& [k,v]:w.made)CHECK(v.visible);
        // A body that cannot be read for a while keeps what it has; body 8 becomes readable and gets its backpack.
        sites.erase(body(3));sites[body(8)]={true,{}};run(settle+3);
        CHECK(set.made(3)==1&&w.removes==0&&set.made(8)==1&&ofBody(body(8))==1);
        sites[body(3)]={true,{}};
        // A set arrives from player 7: a piece this porter has but hides, copied from his second piece on that helper.
        at(7).worn=armour;run(Mirror::CheckEvery*(Mirror::StableChecks+1)+3);
        CHECK(set.made(7)==1&&set.copyAt(7,"HLP_Waist_l_armor")&&w.made.at(set.copyAt(7,"HLP_Waist_l_armor")).resource==(p.armour2^0x5000000000ULL));
        // Player 4 takes the cuff off: only that copy goes.
        at(4).worn=pack;run(Mirror::CheckEvery*(Mirror::StableChecks+1));
        CHECK(set.made(4)==1&&w.removes==1&&ofBody(body(4))==1&&set.copyAt(4,"HLP_Backpack"));
        // Player 2 leaves (no longer listed): its copies are removed and its mirror dropped; nobody else's is touched.
        auto size=set.size();all.erase(all.begin()+2);CHECK(all[2].key==3);run(1);
        CHECK(w.removes==3&&set.made(2)==0&&ofBody(body(2))==0&&set.size()==size-1&&set.made()==w.live()&&set.made(1)==1&&set.made(0)==2);
        // Player 1's body is gone while he is still near: the copies go; a new body gets new ones.
        at(1).body=0;run(1);CHECK(w.removes==4&&set.made(1)==0);
        at(1).body=body(11);sites[body(11)]={true,{}};run(settle+3);CHECK(set.made(1)==1&&ofBody(body(11))==1);
        // A new world: every copy is forgotten and none touched, also the copies of a player who left in that tick;
        // the new bodies get their own.
        auto removes=w.removes;auto live=w.live();world+=0x100000;
        for(auto& x:all){x.body+=0x1000000;sites[x.body]={true,{}};}
        all.pop_back();run(settle+30);
        CHECK(w.removes==removes&&set.made()==w.live()-live&&set.made(0)==2&&set.made(8)==0&&set.made(7)==1);
        // remove and clear: now.
        removes=w.removes;set.remove(7,world);CHECK(w.removes==removes+1&&set.made(7)==0&&set.keys().size()==set.size());
        CHECK(set.made(6)==2);set.remove(6,world+0x100000);CHECK(w.removes==removes+1&&set.made(6)==0);   // another world's: forgotten
        auto left=set.made();set.clear();CHECK(w.removes==removes+1+left&&set.size()==0&&set.made()==0);
    }
    // A weapon (lab, others_weapon): a set naming WeaponHash and an ordinal gets one of this porter's weapon entities
    // (DSWeaponEntity children, shown or not; the ordinal modulo how many), hung at the configured helper or where his
    // own hangs; nothing without a helper configured; a real porter's set never names one.
    {
        Porter a;uint64_t rifle=a.m.entity(WeaponVtable,false);a.m.helper(rifle,HelperMoverVtable,"HLP_WeaponBack");
        uint64_t pistol=a.m.entity(WeaponVtable,true);a.m.helper(pistol,HelperMoverVtable,"HLP_Holster_R");
        a.m.children(a.porter,{a.armour,a.cuff,a.backpack,a.odradek,a.bare,a.hiddenPack,a.armour2,rifle,pistol});
        auto n=snapshot(a.m.sampler,a.porter);
        CHECK(weapons(n,Image)==2&&weapons(nodes,Image)==0);
        CHECK(plan(n,Image)==plan(nodes,Image)&&worn(n,Image)==worn(nodes,Image));   // never this porter's own gear or set
        CHECK(WeaponHash==helperHash(WeaponTag));
        const WornSet armed{{helperHash("HLP_Backpack"),0},{WeaponHash,3}};
        CHECK(planFor(n,Image,armed).size()==1);                                     // off: the weapon is ignored
        auto hand=planFor(n,Image,armed,"HLP_R_Hand");
        CHECK(hand.size()==2&&hand[0].source==a.backpack&&hand[1].source==pistol&&hand[1].helper=="HLP_R_Hand"&&hand[1].parent==-1);
        auto holster=planFor(n,Image,{{WeaponHash,0}},WeaponHolster);
        CHECK(holster.size()==1&&holster[0].source==rifle&&holster[0].helper=="HLP_WeaponBack");
        CHECK(planFor(n,Image,{{WeaponHash,0},{WeaponHash,1}},"HLP_R_Hand").size()==1);   // one weapon a body
        CHECK(planFor(nodes,Image,armed,"HLP_R_Hand").size()==1);                    // an unarmed porter: the gear only
        WornReceiver rx;std::optional<WornSet> got;for(auto& e:encode(armed,9))if(auto r=rx.feed(e))got=r;
        CHECK(got&&*got==armed);
        // On a body (Mirrors): made after the backpack, at the hand; the player gone: both copies removed; a new world:
        // forgotten, never touched, and made again on the new body; the helper changed: only the weapon's copy replaced.
        World w;std::map<uint64_t,Site> sites;lines.clear();uint64_t world=a.porter;
        Mirrors set(w.api(),[&](uint64_t b)->std::optional<Site>{auto it=sites.find(b);if(it==sites.end())return std::nullopt;return it->second;},
                    [&]{return snapshot(a.m.sampler,a.porter);},Image,[](const std::string& x){lines.push_back(x);});
        set.weaponAt("HLP_R_Hand");
        const uint64_t body=0x63000000;sites[body]={true,{}};std::vector<Wearer> one{{5,body,armed,false}};
        const unsigned settle=Mirror::CheckEvery*(Mirror::StableChecks-1)+1;
        auto run=[&](unsigned k){for(unsigned i=0;i<k;++i)set.tick(world,one);};
        run(settle+3);
        CHECK(w.live()==2&&set.made(5)==2&&w.parentOf("HLP_R_Hand")==body&&w.byHelper("HLP_R_Hand")->resource==(pistol^0x5000000000ULL));
        set.weaponAt(WeaponHolster);run(Mirror::CheckEvery*(Mirror::StableChecks+2));
        CHECK(w.live()==2&&w.removes==1&&!w.byHelper("HLP_R_Hand")&&w.parentOf("HLP_Holster_R")==body&&w.byHelper("HLP_Backpack"));
        auto removes=w.removes;one.clear();run(1);
        CHECK(w.removes==removes+2&&w.live()==0&&set.size()==0);
        one={{5,body,armed,false}};run(settle+3);CHECK(w.live()==2);
        removes=w.removes;world+=0x100000;one[0].body=body+0x1000;sites[one[0].body]={true,{}};run(settle+3);
        CHECK(w.removes==removes&&set.made(5)==2&&w.parentOf("HLP_Holster_R",one[0].body)==one[0].body);
        // An unarmed porter: said once, the gear still made.
        Porter u;World wu;lines.clear();Mirrors bare(wu.api(),[&](uint64_t b)->std::optional<Site>{auto it=sites.find(b);if(it==sites.end())return std::nullopt;return it->second;},
                    [&]{return snapshot(u.m.sampler,u.porter);},Image,[](const std::string& x){lines.push_back(x);});
        bare.weaponAt("HLP_R_Hand");for(unsigned i=0;i<settle+40;++i)bare.tick(u.porter,{{5,body,armed,false}});
        unsigned said=0;for(auto& l:lines)said+=l.find("has none to copy")!=std::string::npos;
        CHECK(wu.live()==1&&said==1);
    }
    // The boots entity: found through the inventory (it has no helper mover), every link cross-checked. It is not gear:
    // the plan leaves it alone (a made body wears the boots' art parts itself, double.h nativeBoots).
    {
        struct Boots {
            Mem m;uint64_t porter,cuff,boots,inv,comp;
            Boots(){
                porter=m.entity(0x3d7d0d8,true);cuff=m.entity(EntityVtable,true);m.helper(cuff,HelperMoverVtable,"HLP_Hcuf");
                boots=m.entity(EntityVtable,true);m.put<uint64_t>(boots+ParentOffset,porter);   // no mover
                inv=m.alloc(0x5000);m.put(inv,Image+InventoryVtable);comp=m.alloc(0x100);m.put(comp,Image+BootsComponentVtable);m.put(comp+ComponentOwner,boots);
                m.put(inv+InventoryBoots,boots);m.put(inv+InventoryBootsComponent,comp);m.put(porter+PorterInventory,inv);
                m.children(porter,{cuff,boots});
            }
        };
        {Boots b;CHECK(bootsEntity(b.m.sampler,b.porter)==b.boots);
         auto nodes=snapshot(b.m.sampler,b.porter);CHECK(nodes.size()==2&&plan(nodes,Image).size()==1&&worn(nodes,Image).size()==1);}
        {Boots b;b.m.put<uint64_t>(b.boots+ParentOffset,b.cuff);CHECK(bootsEntity(b.m.sampler,b.porter)==0);}
        {Boots b;b.m.put<uint64_t>(b.comp+ComponentOwner,b.cuff);CHECK(bootsEntity(b.m.sampler,b.porter)==0);}
        {Boots b;b.m.put(b.comp,Image+0x1234);CHECK(bootsEntity(b.m.sampler,b.porter)==0);}
        {Boots b;b.m.put(b.boots,Image+BackpackVtable);CHECK(bootsEntity(b.m.sampler,b.porter)==0);}
        {Boots b;b.m.put(b.inv,Image+0x1234);CHECK(bootsEntity(b.m.sampler,b.porter)==0);}
        {Boots b;b.m.put<uint64_t>(b.porter+PorterInventory,0);CHECK(bootsEntity(b.m.sampler,b.porter)==0);}
    }
    // A source the game replaced since the plan was taken (the cuff in a terminal): never read through, its copy waits
    // for the next plan (kept copies stay, the new source is used), and nothing is made while the porter's gear is held.
    {
        World s;Mirror m(s.api(),[](const std::string& x){lines.push_back(x);});
        std::vector<Piece> now={{p.cuff,-1,"HLP_Hcuf"},{p.backpack,-1,"HLP_Backpack"},{p.item,-1,"HLP_Item_c"}};
        const uint64_t item2=p.item+0x10000;
        for(unsigned i=0;i<settle+1;++i)m.tick(body,world,[&]{return now;},t,true);
        CHECK(s.creates==2);
        s.dead.insert(p.item);
        m.tick(body,world,[&]{return now;},t,true);
        CHECK(s.deadReads==0&&s.creates==2&&s.live()==2);
        now[2].source=item2;
        for(unsigned i=0;i<Mirror::CheckEvery*(Mirror::StableChecks+2);++i)m.tick(body,world,[&]{return now;},t,true);
        CHECK(s.deadReads==0&&s.creates==3&&s.live()==3&&s.byHelper("HLP_Item_c")&&s.byHelper("HLP_Item_c")->resource==(item2^0x5000000000ULL));
        // Held: the copies that exist stay, nothing more is made or planned; released: the rest follows.
        World h;Mirror hm(h.api(),[](const std::string& x){lines.push_back(x);});unsigned reads=0;
        std::vector<Piece> four={{p.cuff,-1,"HLP_Hcuf"},{p.backpack,-1,"HLP_Backpack"},{p.item,-1,"HLP_Item_c"},{p.pouch,-1,"HLP_PodPouch_2nd"}};
        auto read=[&]{++reads;return four;};
        for(unsigned i=0;i<settle+1;++i)hm.tick(body,world,read,t,true);
        CHECK(h.creates==2);
        hm.hold(true);for(unsigned i=0;i<10;++i)hm.tick(body,world,read,t,true);
        CHECK(h.creates==2&&h.live()==2);
        hm.hold(false);hm.tick(body,world,read,t,true);CHECK(h.creates==4);
        // After no more than a terminal or the cargo menu one read is enough for a new body; a change of the gear afterwards still has to hold still.
        {World q;Mirror qm(q.api(),[](const std::string& x){lines.push_back(x);});qm.calm(true);reads=0;qm.tick(body,world,read,t,true);qm.tick(body,world,read,t,true);
         CHECK(reads==1&&q.creates>0);for(unsigned i=0;i<4;++i)qm.tick(body,world,read,t,true);CHECK(q.creates==4);
         four.pop_back();for(unsigned i=0;i<Mirror::CheckEvery+2;++i)qm.tick(body,world,read,t,true);CHECK(q.live()==4);
         for(unsigned i=0;i<Mirror::CheckEvery*Mirror::StableChecks;++i)qm.tick(body,world,read,t,true);CHECK(q.live()==3);
         World w;Mirror wm(w.api(),[](const std::string& x){lines.push_back(x);});wm.tick(body,world,read,t,true);wm.tick(body,world,read,t,true);CHECK(w.creates==0);}
        World g;Mirror gm(g.api(),[](const std::string& x){lines.push_back(x);});gm.hold(true);reads=0;
        for(unsigned i=0;i<settle+Mirror::CheckEvery;++i)gm.tick(body,world,read,t,true);
        CHECK(g.creates==0&&reads==0);
    }
    // Removal order: a parent's copy leaves after its children's.
    {
        World s;Mirror m(s.api(),[](const std::string& x){lines.push_back(x);});
        std::vector<Piece> tree={{p.backpack,-1,"HLP_Backpack"},{p.pouch,0,"HLP_PodPouch_2nd"},{p.item,0,"HLP_Item_c"}};
        for(unsigned i=0;i<settle+3;++i)m.tick(body,world,[&]{return tree;},t,true);
        CHECK(s.live()==3);uint64_t pack=s.idOf("HLP_Backpack");
        m.clear();CHECK(s.order.size()==3&&s.order.back()==pack);
    }
    // The check on a source in the game: a gear entity (plain, backpack, weapon) that is a child of this porter.
    {
        Porter u;for(uint64_t e:{u.cuff,u.backpack,u.corpse})u.m.put<uint64_t>(e+ParentOffset,u.porter);
        u.m.put<uint64_t>(u.pouch+ParentOffset,u.backpack);
        CHECK(sourceWorn(u.m.sampler,u.porter,u.cuff)&&sourceWorn(u.m.sampler,u.porter,u.backpack));
        CHECK(!sourceWorn(u.m.sampler,u.porter,u.pouch));        // another entity's child
        CHECK(!sourceWorn(u.m.sampler,u.porter,u.corpse));       // cargo is not gear
        CHECK(!sourceWorn(u.m.sampler,u.porter+0x40,u.cuff));    // another porter
        CHECK(!sourceWorn(u.m.sampler,u.porter,0)&&!sourceWorn(u.m.sampler,u.porter,0x1234)&&!sourceWorn(u.m.sampler,0,u.cuff));
    }
    // The initializer runs inside create, before attach: the copy can itself be the first child of the porter.
    // Detect only our copies, restore through the setter (reference is entity+20), and erase before registering a
    // replacement name because the game's register ignores duplicates. Both inventory names are independent.
    {
        BackpackWorld b;auto g=b.guard();g.tick(b.porter);CHECK(b.sets==0&&b.adds==0);
        b.stolen();g.created(b.copy);CHECK(g.owns(b.copy)&&!g.owns(b.real));b.correct();
        CHECK(b.sets==1&&b.adds==2&&b.erases==2&&b.log.size()==3);
        b.stolen();g.tick(b.porter);b.correct();CHECK(b.sets==2&&b.adds==4&&b.log.size()==3);
        // The game legitimately swapping to an unrelated reference or unrelated inventory children stays alone.
        b.m.put(b.porter+PorterBackpack,b.other+0x20);
        for(auto n:BackpackNames)b.names[n]=b.other;
        b.m.put(b.other+ParentOffset,b.porter);g.tick(b.porter);
        CHECK(b.get(b.porter+PorterBackpack)==b.other+0x20&&b.sets==2&&b.adds==4&&b.erases==4);
        // A null reference is repaired only after one of our copies has been removed, even with copies present.
        b.m.put<uint64_t>(b.porter+PorterBackpack,0);g.tick(b.porter);CHECK(b.sets==2);
        g.removed(b.copy);b.live.clear();
        for(unsigned i=0;i<5;++i)g.tick(b.porter);
        // Prepare-for-removal happens later than the removal request and deletes names by hash.
        b.names.clear();g.tick(b.porter);b.correct();CHECK(b.sets==3&&b.adds==6&&b.erases==4);
        for(unsigned i=0;i<BackpackRestore::RemovalTicks;++i)g.tick(b.porter);
        CHECK(!g.owns(b.copy));b.names.clear();b.m.put<uint64_t>(b.porter+PorterBackpack,0);
        auto reads=b.m.sampler.reads;g.tick(b.porter);
        CHECK(b.sets==3&&b.adds==6&&b.names.empty()&&b.m.sampler.reads==reads);   // outside the bounded window
    }
    {
        // Every tick while a copy exists, without an arbitrary active lifetime limit.
        BackpackWorld b;auto g=b.guard();g.tick(b.porter);b.stolen();g.created(b.copy);
        for(unsigned i=0;i<BackpackRestore::RemovalTicks+20;++i)g.tick(b.porter);
        b.stolen();g.tick(b.porter);b.correct();CHECK(b.sets==2);
        // One unreadable porter is no new world: the copy is still known afterwards.
        g.tick(0);CHECK(g.owns(b.copy));
        // An engine removal outside Mirror::clear is noticed too; its cleanup still gets a bounded window.
        b.live.clear();g.tick(b.porter);b.names.clear();b.m.put<uint64_t>(b.porter+PorterBackpack,0);g.tick(b.porter);b.correct();
        // A world change forgets every old identity and performs no repair using the old porter.
        b.m.put(b.porter+PorterBackpack,b.copy+0x20);b.names.clear();unsigned sets=b.sets,adds=b.adds;
        g.tick(b.other);CHECK(!g.owns(b.copy));g.tick(b.porter);CHECK(!g.owns(b.copy)&&b.sets==sets&&b.adds==adds);   // another porter: another world
    }
    {
        // Wearing none: the copy alone is a direct child, and a remembered real backpack on another parent is not worn.
        BackpackWorld b;auto g=b.guard();g.tick(b.porter);b.stolen();b.m.children(b.porter,{b.copy});g.created(b.copy);
        CHECK(b.sets==0&&b.adds==0&&b.log.empty());
        b.m.children(b.porter,{b.real,b.copy});b.m.put(b.real+ParentOffset,b.other);g.tick(b.porter);
        CHECK(b.sets==0&&b.adds==0);
        // A backpack-shaped entity of the wrong type is not the real backpack either.
        b.m.put(b.real+ParentOffset,b.porter);b.m.put(b.real,Image+EntityVtable);g.tick(b.porter);CHECK(b.sets==0&&b.adds==0);
    }
    {
        // Missing names are registered, but missing/stale children of the real backpack are never invented.
        BackpackWorld b;auto g=b.guard();g.tick(b.porter);g.created(b.copy);CHECK(b.adds==2&&b.sets==0&&b.erases==0);
        b.names.clear();b.m.put<uint64_t>(b.real+BackpackChildren[0],0);
        b.m.put(b.get(b.real+BackpackChildren[1])+ParentOffset,b.other);g.tick(b.porter);CHECK(b.adds==2&&b.names.empty());
        BackpackWorld c;auto a=c.api();a.find=[](uint32_t)->std::optional<uint64_t>{return std::nullopt;};
        BackpackRestore h(c.m.sampler,a,true,{});h.tick(c.porter);h.created(c.copy);CHECK(c.adds==0&&c.erases==0);
    }
    {
        // Pin every native call, including the lock-taking inventory getter and the register/remove implementations.
        std::map<uint64_t,std::vector<uint8_t>> code;
        mod::discovery::Sampler s{[&](uint64_t a,void* out,size_t n){auto it=code.find(a);
            if(it==code.end()||n!=it->second.size())return false;
            std::memcpy(out,it->second.data(),n);return true;},Image};
        auto bytes=[](const mod::codepins::Pin& c){std::vector<uint8_t> b;for(auto x:c.bytes)b.push_back(uint8_t(x));return b;};
        for(auto& c:backpackCalls()){code[Image+c.rva]=bytes(c);s.sections.push_back({Image+c.rva,c.bytes.size(),true});}
        CHECK(backpackCalls().size()==6&&backpackCalls()[BackpackFind].rva==0x23c5d80&&backpackCalls()[BackpackUnlink].rva==0x191c810);
        CHECK(backpackSignatures(s));
        for(auto& c:backpackCalls()){
            code[Image+c.rva][0]^=1;CHECK(!backpackSignatures(s));
            BackpackWorld b;auto g=b.guard(backpackSignatures(s));
            World w;auto a=w.api();auto get=a.resource;a.resource=[&](uint64_t e){return g.copyAllowed(e)?get(e):0;};
            b.m.put(b.other,Image+EntityVtable);
            Mirror mirror(a,[](const std::string&){});std::vector<Piece> plan={{b.real,-1,"HLP_Backpack"},{b.other,-1,"HLP_Hcuf"}};
            for(unsigned i=0;i<Mirror::CheckEvery*(Mirror::StableChecks+1);++i)mirror.tick(body,b.porter,[&]{return plan;},t,true);
            CHECK(w.creates==1&&w.byHelper("HLP_Hcuf")&&!w.byHelper("HLP_Backpack"));
            CHECK(!g.copyAllowed(b.real)&&!g.copyAllowed(b.real)&&b.log.size()==1);
            code[Image+c.rva]=bytes(c);
        }
        s.sections[0].executable=false;CHECK(!backpackSignatures(s));s.sections[0].executable=true;
        code.erase(code.begin());CHECK(!backpackSignatures(s));
    }
    {
        // porter+648 set as the game's setter does it: nothing when it already holds the link; else the old link undone
        // while the slot still holds it, the new value (backpack+20, 0 for none) stored, then linked.
        uint64_t slot=0x1000;std::vector<std::pair<char,uint64_t>> calls;
        auto unlink=[&](uint64_t* p){calls.push_back({'u',*p});};auto link=[&](uint64_t* p){calls.push_back({'l',*p});};
        setLink(&slot,0x5000,unlink,link);
        CHECK(slot==0x5020&&calls.size()==2&&calls[0]==std::make_pair('u',uint64_t(0x1000))&&calls[1]==std::make_pair('l',uint64_t(0x5020)));
        calls.clear();setLink(&slot,0x5000,unlink,link);CHECK(calls.empty()&&slot==0x5020);
        setLink(&slot,0,unlink,link);CHECK(slot==0&&calls.size()==2&&calls[0].second==0x5020&&calls[1].second==0);
    }
    {
        // "gear 9": the body's subtree as rows; the second piece on a helper (the baby after the pod) shows its offset from the first.
        Mem m;uint64_t body=m.entity(0x3d7d0d8,true);
        uint64_t pod=m.entity(EntityVtable,true),baby=m.entity(EntityVtable,true),tag=m.entity(EntityVtable,true);
        m.helper(pod,HelperMoverVtable,"HLP_Bbp");m.helper(baby,HelperMoverVtable,"HLP_Bbp");m.helper(tag,HelperMoverVtable,"HLP_DogTag");
        m.children(body,{pod,baby});m.children(pod,{tag});
        auto rows=describeBody(m.sampler,body,Image,[&](uint64_t e)->std::optional<std::array<double,3>>{
            if(e==pod)return std::array<double,3>{10,20,30};if(e==baby)return std::array<double,3>{10,20,31.5};return std::nullopt;});
        CHECK(rows.size()==3);
        CHECK(rows.size()==3&&rows[0].find("class Entity")!=std::string::npos&&rows[0].find("helper HLP_Bbp")!=std::string::npos&&rows[0].find("mover plain")!=std::string::npos&&rows[0].find("offset")==std::string::npos);
        CHECK(rows.size()==3&&rows[2].find("offset from the first on this helper 0.00,0.00,1.50")!=std::string::npos);
        CHECK(rows.size()==3&&rows[1].find("parent 0")!=std::string::npos&&rows[1].find(" at ")==std::string::npos);
        CHECK(describeBody(m.sampler,0,Image,nullptr).size()==1);
    }
    {
        // The baby hangs on the pod's helper by the customized mover (an offset in the helper's frame); the copy's plain mover is
        // given that offset from the porter's own two poses, in the pod's frame (the pod turned a quarter, so world and pod frame differ).
        Mem m;auto big=[&](uint64_t vt){uint64_t e=m.alloc(0x200);m.put(e,Image+vt);m.put<uint64_t>(e+Flags,0x8032844453);return e;};   // room for the pose
        uint64_t body=big(0x3d7d0d8);
        uint64_t pod=big(EntityVtable),baby=big(EntityVtable),pack=big(BackpackVtable);
        m.helper(pod,HelperMoverVtable,"HLP_Bbp");m.helper(baby,BackpackMoverVtable,"HLP_Bbp");m.helper(pack,BackpackMoverVtable,"HLP_Backpack");
        m.children(body,{pod,baby,pack});
        auto pose=[&](uint64_t e,std::array<double,3> p,std::array<float,9> r){m.put_bytes(e+EntityPosition,p.data(),24);m.put_bytes(e+EntityRotation,r.data(),36);};
        pose(pod,{10,20,30},{0,1,0, -1,0,0, 0,0,1});
        pose(baby,{10-0.15,20+0.10,30-0.05},{1,0,0, 0,1,0, 0,0,1});
        pose(pack,{10,20,31},{1,0,0, 0,1,0, 0,0,1});
        auto nodes=snapshot(m.sampler,body);
        CHECK(nodes.size()==3&&nodes[0].posed&&nodes[1].posed&&nodes[1].position[0]==10-0.15);
        auto pieces=plan(nodes,Image);
        CHECK(pieces.size()==3&&!pieces[0].local&&pieces[1].local&&!pieces[2].local);   // the pod and the backpack (no plain sibling) stay as they are
        auto closeTo=[](float a,float b){return std::fabs(a-b)<1e-5f;};
        if(pieces[1].local){
            auto& l=*pieces[1].local;
            CHECK(closeTo(l[12],0.10f)&&closeTo(l[13],0.15f)&&closeTo(l[14],-0.05f)&&closeTo(l[15],1.f));   // along the pod's right, forward, up
            CHECK(closeTo(l[0],0)&&closeTo(l[1],-1)&&closeTo(l[4],1)&&closeTo(l[5],0)&&closeTo(l[10],1)&&closeTo(l[3],0)&&closeTo(l[7],0)&&closeTo(l[11],0));   // the baby faces the world's way
        }
        if(pieces[1].local){   // what the game's setter is given: the translation negated (live: the copy sat at the mirrored place), the rotation as it is
            auto g=gameLocal(*pieces[1].local);auto& l=*pieces[1].local;
            CHECK(closeTo(g[12],-l[12])&&closeTo(g[13],-l[13])&&closeTo(g[14],-l[14])&&closeTo(g[15],1.f)&&closeTo(g[0],l[0])&&closeTo(g[1],l[1])&&closeTo(g[4],l[4])&&closeTo(g[10],l[10]));}
        if(pieces[1].local){   // a copy on another player's Sam: the game puts a plain mover's piece at local x the helper's world (rows),
            // so the offset given as it is puts the copy's baby where the porter's stands (the pod stands at its helper)
            auto l=samLocal(*pieces[1].local);const auto& pod=nodes[0];
            double at[3];for(unsigned j=0;j<3;++j){at[j]=pod.position[j];for(unsigned k=0;k<3;++k)at[j]+=double(l[12+k])*pod.rotation[3*k+j];}
            CHECK(std::fabs(at[0]-nodes[1].position[0])<1e-4&&std::fabs(at[1]-nodes[1].position[1])<1e-4&&std::fabs(at[2]-nodes[1].position[2])<1e-4);
            for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j){double r=0;for(unsigned k=0;k<3;++k)r+=double(l[4*i+k])*pod.rotation[3*k+j];CHECK(std::fabs(r-nodes[1].rotation[3*i+j])<1e-4);}
        }
        // A pose that is not read, a reference that is not a rotation, or a piece far from its helper: no offset.
        {auto a=nodes[0],b=nodes[1];b.posed=false;CHECK(!helperOffset(a,b));a=nodes[0];a.rotation={2,0,0, 0,2,0, 0,0,2};CHECK(!helperOffset(a,nodes[1]));
         b=nodes[1];b.position[2]+=5;CHECK(!helperOffset(nodes[0],b));}
        // The mirror gives the copy of the baby that offset right after attaching it, and follows it when it moves.
        World w;auto a=w.api();std::map<uint64_t,Mat44> given;unsigned calls=0;
        a.localMatrix=[&](uint64_t e,const Mat44& mat){CHECK(w.made.count(e)&&w.made.at(e).parent!=0);given[e]=mat;++calls;};
        Mirror mirror(a,[](const std::string&){});mod::puppet::Transform t;
        for(unsigned i=0;i<Mirror::CheckEvery*(Mirror::StableChecks+1)&&w.creates<3;++i)mirror.tick(body,0x77,[&]{return pieces;},t,true);
        CHECK(w.creates==3&&calls==1&&given.size()==1);   // at once, not at a later look
        bool placed=false;for(auto& [e,mat] : given)placed=closeTo(mat[12],0.10f)&&closeTo(mat[13],0.15f)&&closeTo(mat[14],-0.05f);
        CHECK(placed);
        auto moved=pieces;(*moved[1].local)[13]+=0.003f;
        for(unsigned i=0;i<Mirror::CheckEvery*2;++i)mirror.tick(body,0x77,[&]{return moved;},t,true);
        CHECK(calls==1);   // a move under 5 mm leaves it
        (*moved[1].local)[13]+=0.05f;
        for(unsigned i=0;i<Mirror::CheckEvery*2;++i)mirror.tick(body,0x77,[&]{return moved;},t,true);
        CHECK(calls==2);
        for(auto& [e,mat] : given)CHECK(closeTo(mat[13],0.15f+0.053f));
    }
    if(failures)return 1;
    std::puts("gear tests passed");
    return 0;
}
