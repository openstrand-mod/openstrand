// What other players hold in their hands (held.h): the item table and what a weapon path names, the helper that says
// which hand, the porter's hands read from fake memory laid out like the game's (the weapon children, their helpers and
// resource references), the wire event, the sender's hold, the props on bodies in a fake engine (made, hung on the right
// hand, replaced, removed, forgotten at a new world, timed out), and the teardown plan of a spawner.
#include "held.h"
#include "looks.h"
#include <cstdio>
#include <map>
#include <set>
#include "../common/test_support.h"
using namespace mod::held;
namespace {
constexpr uint64_t Image=0x140000000;
using mod::gear::Node;
struct Mem : testsup::FlatMemory {
    uint64_t next=0x1000;
    Mem():FlatMemory(0x10000000,0x100000){}
    uint64_t alloc(size_t n){uint64_t a=base+next;next+=(n+15)&~size_t(15);return a;}
    mod::discovery::Sampler sampler{reader(),Image};
    uint64_t entity(uint64_t vtable,bool visible){uint64_t e=alloc(0x100);put(e,Image+vtable);put<uint64_t>(e+mod::gear::Flags,visible?0x8032844453:0x8031850551);return e;}
    void helper(uint64_t e,const char* name){uint64_t m=alloc(0xc0),t=alloc(64);put(m,Image+mod::gear::HelperMoverVtable);
        put_bytes(t,name,std::strlen(name)+1);put(m+mod::gear::HelperName,t);put(e+mod::gear::Mover,m);}
    // The entity's resource reference: entity+0x58 -> handle {entry, flags} -> entry, whose String text is the path.
    void resource(uint64_t e,const char* path){uint64_t box=alloc(16),entry=alloc(0x30),text=alloc(128);
        put_bytes(text,path,std::strlen(path)+1);put(entry,text);put(box,entry);put<uint64_t>(box+8,0x8000000000000000ull);put(e+ResourceRef,box);}
    void children(uint64_t parent,const std::vector<uint64_t>& kids){
        put<uint64_t>(parent+mod::gear::FirstChild,kids.empty()?0:kids[0]);
        for(size_t i=0;i<kids.size();++i)put<uint64_t>(kids[i]+mod::gear::NextSibling,i+1<kids.size()?kids[i+1]:0);}
};
const std::string Rifle="ds/entities/weapons/assault_rifle",Grenade="ds/entities/weapons/grenade",Ladder="ds/entities/weapons/ladder";
Node weaponNode(uint64_t e,const char* helper,bool visible,int parent=-1,uint64_t vt=Image+mod::gear::WeaponVtable){
    Node n;n.entity=e;n.vtable=vt;n.parent=parent;n.helper=helper;n.flags=visible?mod::gear::FlagVisible:0;return n;}
// A fake game: what was made, hung, shown and removed.
struct World {
    struct E{uint64_t body=0;std::string helper;bool shown=true,removed=false,loaded=false;std::string key;};
    std::map<uint64_t,E> props;uint64_t next=0x7000;unsigned refuse=0,begins=0,removes=0,attachRefuse=0,failLoad=0,loadTicks=1;
    std::set<uint64_t> dead;std::map<uint64_t,unsigned> asked;std::vector<std::string> began;
    Api api(){Api a;
        a.begin=[this](const Prop& p,const mod::puppet::Transform&)->uint64_t{if(refuse){--refuse;return 0;}++begins;began.push_back(p.key);uint64_t t=next+=0x10;props[t].key=p.key;return t;};
        a.poll=[this](uint64_t t,uint64_t& e)->Poll{auto& p=props.at(t);if(failLoad){--failLoad;return Poll::Failed;}
            if(++asked[t]<loadTicks)return Poll::Loading;if(loadTicks==0)return Poll::Loading;p.loaded=true;e=t+0x8;return Poll::Ready;};
        a.attach=[this](uint64_t e,uint64_t body,const std::string& h){if(attachRefuse){--attachRefuse;return false;}auto& p=props.at(e-8);p.body=body;p.helper=h;return true;};
        a.visible=[this](uint64_t e,bool on){props.at(e-8).shown=on;};
        a.end=[this](uint64_t t,uint64_t){++removes;props.at(t).removed=true;};
        a.alive=[this](uint64_t e){return !dead.count(e);};
        return a;}
    unsigned live() const {unsigned n=0;for(auto& [t,p]:props)n+=!p.removed;return n;}
};
std::optional<mod::gear::Site> shownSite(uint64_t){return mod::gear::Site{true,{}};}
Held held(Item r=Item{},Item l=Item{}){return Held{r,l};}
const Item Asr=classify(Rifle),Grn=classify(Grenade),Lad=classify(Ladder);
}
int main(){
    // ---- the tables ----
    {
        size_t n=0;const Core* c=cores(n);
        CHECK(n>20&&n<Other);
        std::set<std::string> names;
        for(size_t i=0;i<n;++i){CHECK(names.insert(c[i].name).second);CHECK(c[i].prop<PropCount);if(c[i].prop>=0)CHECK(c[i].cls!=Class::Unknown);}
        std::set<std::string> keys;
        for(int i=0;i<PropCount;++i){
            const Prop& p=prop(i);CHECK(keys.insert(p.key).second);
            CHECK(std::string(p.path).rfind("ds/entities/cinematics/",0)==0);
            uint8_t g[16];CHECK(parseGuid(p.guid,g));
        }
        bool threw=false;try{prop(PropCount);}catch(const std::out_of_range&){threw=true;}CHECK(threw);
        // the eight weapons that have a prop of the same model: the player's weapon, not a class fallback
        CHECK(propFor(classify("ds/entities/weapons/assault_rifle"),false)==PropAssaultRifle);
        CHECK(propFor(classify("ds/entities/weapons/blood_grenade"),false)==PropBloodGrenade);
        CHECK(propFor(classify("ds/entities/weapons/electrical_grenade"),false)==PropElectricGrenade);
        CHECK(propFor(classify("ds/entities/weapons/grenade"),false)==PropGrenade);
        CHECK(propFor(classify("ds/entities/weapons/smoke_grenade"),false)==PropSmokeGrenade);
        CHECK(propFor(classify("ds/entities/weapons/multi_rod"),false)==PropMultiRod);
        CHECK(propFor(classify("ds/entities/weapons/hand_gun"),false)==PropHandgun);
        CHECK(propFor(classify("ds/entities/weapons/shot_gun"),false)==PropShotgun);
    }
    // ---- the GUID as the game holds it ----
    {
        uint8_t g[16]{};CHECK(parseGuid("d6215dea-4e9d-7e4c-8ef6-bd9f9751ab39",g));
        const uint8_t want[16]={0xea,0x5d,0x21,0xd6,0x9d,0x4e,0x4c,0x7e,0x8e,0xf6,0xbd,0x9f,0x97,0x51,0xab,0x39};
        CHECK(std::memcmp(g,want,16)==0);
        CHECK(!parseGuid("d6215dea4e9d-7e4c-8ef6-bd9f9751ab39",g)&&!parseGuid("d6215dea-4e9d-7e4c-8ef6-bd9f9751ab3",g)&&!parseGuid("g6215dea-4e9d-7e4c-8ef6-bd9f9751ab39",g)&&!parseGuid(nullptr,g));
    }
    // ---- what a path names ----
    {
        CHECK(classify(Rifle).code!=0&&classOf(classify(Rifle))==Class::LongGun);
        CHECK(classOf(classify("ds/entities/weapons/hand_gun"))==Class::Handgun&&classOf(classify("ds/entities/weapons/maser_gun"))==Class::Maser);
        CHECK(classOf(classify("ds/entities/weapons/grenader"))==Class::Launcher&&classOf(classify(Ladder))==Class::Tool);
        // the climbing anchor has a core for every level
        CHECK(classify("ds/entities/weapons/pile").code==classify("ds/entities/weapons/pile_lv2").code&&classify("ds/entities/weapons/pile").code!=0);
        // any other grenade: Other, with its class
        auto ex=classify("ds/entities/weapons/ex_grenade_x");CHECK(ex.code==Other&&classOf(ex)==Class::Grenade);
        // a projectile or a parameter set is no held item, even with "grenade" in its name
        CHECK(classify("ds/entities/weapons/projectile_grenade").code==0&&classify("ds/entities/weapons/grenade_parameter").code==0&&classify("ds/entities/weapons/weapon_config").code==0);
        CHECK(classify("ds/entities/cinematics/demo_grfl_main_def").code==0&&classify("").code==0&&classify("ds/entities/weapons/").code==0&&classify("ds/entities/weapons/Rifle!").code==0);
        CHECK(classify("ds/entities/weapons/unknown_thing").code==0);
        CHECK(describe(Asr)=="assault_rifle (long gun)"&&describe(Item{})=="-"&&describe(ex)=="other (grenade)");
        // the props: the player's own model first, then the class (a gun for a gun), nothing for a tool
        CHECK(propFor(Asr,false)==PropAssaultRifle&&propFor(Asr,true)==PropAssaultRifle);
        auto bola=classify("ds/entities/weapons/bola_gun");
        CHECK(propFor(bola,false)==PropNone&&propFor(bola,true)==PropAssaultRifle);
        CHECK(propFor(classify("ds/entities/weapons/maser_gun"),true)==PropHandgun&&propFor(classify("ds/entities/weapons/sticky_gun"),true)==PropHandgun);
        CHECK(propFor(classify("ds/entities/weapons/grenader"),true)==PropAssaultRifle&&propFor(ex,true)==PropGrenade&&propFor(ex,false)==PropNone);
        CHECK(propFor(Lad,true)==PropNone&&propFor(classify("ds/entities/weapons/builder"),true)==PropNone&&propFor(Item{},true)==PropNone);
    }
    // ---- which hand ----
    {
        CHECK(handOf("MTP_R_Hand_a")==Right&&handOf("MTP_R_Hand_b")==Right&&handOf("MTP_R_Hand_c")==Right);
        CHECK(handOf("MTP_L_Hand_a")==Left&&handOf("MTP_L_Hand_b")==Left&&handOf("MTP_L_Hand_c")==Left);
        CHECK(handOf("HLP_WeaponAsr2")==-1&&handOf("MTP_Spine_a")==-1&&handOf("MTP_R_Hand_d")==-1&&handOf("MTP_R_Hand_")==-1&&handOf("")==-1&&handOf("MTP_X_Hand_a")==-1);
        CHECK(std::string(handHelper(Right))=="MTP_R_Hand_a"&&std::string(handHelper(Left))=="MTP_L_Hand_a");
    }
    // ---- reading the hands from the porter's children ----
    {
        auto path=[](uint64_t e)->std::string{return e==1?Rifle:e==2?Grenade:e==3?Ladder:e==5?"ds/entities/weapons/hand_gun":"";};
        const std::vector<Node> both={weaponNode(1,"MTP_R_Hand_a",true),weaponNode(2,"MTP_L_Hand_a",true)};
        auto h=read(both,Image,path);CHECK(h[Right]==Asr&&h[Left]==Grn);
        // a hidden weapon, one on a hanger, one that is a child of another entity, and a plain entity are not held
        const std::vector<Node> none={weaponNode(1,"MTP_R_Hand_a",false),weaponNode(2,"HLP_WeaponAsr2",true),weaponNode(3,"MTP_L_Hand_a",true,0),weaponNode(5,"MTP_R_Hand_b",true,-1,Image+mod::gear::EntityVtable)};
        h=read(none,Image,path);CHECK(h[Right].code==0&&h[Left].code==0);
        // the first weapon found in a hand holds it
        const std::vector<Node> two={weaponNode(1,"MTP_R_Hand_a",true),weaponNode(5,"MTP_R_Hand_b",true)};
        h=read(two,Image,path);CHECK(h[Right]==Asr&&h[Left].code==0);
        // an item with no path, or no known one, is not sent
        const std::vector<Node> odd={weaponNode(9,"MTP_R_Hand_a",true)};h=read(odd,Image,path);CHECK(h[Right].code==0);
        CHECK(read({},Image,path)==Held{}&&read(both,Image,nullptr)==Held{});
        // a tool in the hand is sent (the receiver draws no prop for it)
        const std::vector<Node> tool={weaponNode(3,"MTP_R_Hand_a",true)};h=read(tool,Image,path);CHECK(h[Right]==Lad&&propFor(h[Right],true)==PropNone);
        auto rows=describeWeapons(both,Image,path);CHECK(rows.size()==2&&rows[0].find("hand right")!=std::string::npos&&rows[1].find("hand left")!=std::string::npos&&rows[0].find("assault_rifle")!=std::string::npos);
        CHECK(describeWeapons({},Image,path).size()==1);
    }
    // ---- reading the porter's memory ----
    {
        Mem m;
        uint64_t porter=m.entity(0x3d7d0d8,true);
        uint64_t cuff=m.entity(mod::gear::EntityVtable,true);m.helper(cuff,"HLP_Hcuf");
        uint64_t rifle=m.entity(mod::gear::WeaponVtable,true);m.helper(rifle,"MTP_R_Hand_a");m.resource(rifle,Rifle.c_str());
        uint64_t stowed=m.entity(mod::gear::WeaponVtable,false);m.helper(stowed,"HLP_WeaponAsr2");m.resource(stowed,Grenade.c_str());
        uint64_t nameless=m.entity(mod::gear::WeaponVtable,true);m.helper(nameless,"MTP_L_Hand_a");   // no resource reference
        m.children(porter,{cuff,rifle,stowed,nameless});
        auto w=weapons(m.sampler,porter);
        CHECK(w&&w->size()==3);
        auto path=[&](uint64_t e){return resourcePath(m.sampler,e);};
        CHECK(path(rifle)==Rifle&&path(stowed)==Grenade&&path(nameless).empty()&&path(cuff).empty());
        auto h=read(*w,Image,path);CHECK(h[Right]==Asr&&h[Left].code==0);
        CHECK(!weapons(m.sampler,0)&&!weapons(m.sampler,0x20));
        // a torn list (a sibling pointer into nowhere) is "unreadable", not "no weapons"
        m.put<uint64_t>(rifle+mod::gear::NextSibling,0x1234);CHECK(!weapons(m.sampler,porter));
        // a path that is not printable text is no path
        uint64_t bad=m.entity(mod::gear::WeaponVtable,true);m.resource(bad,"ds/entities/weapons/\x01x");CHECK(resourcePath(m.sampler,bad).empty());
        // unarmed: an empty list, not nothing
        Mem u;uint64_t up=u.entity(0x3d7d0d8,true);u.children(up,{u.entity(mod::gear::EntityVtable,true)});
        auto none=weapons(u.sampler,up);CHECK(none&&none->empty());
    }
    // ---- the wire ----
    {
        const Held a=held(Asr,Grn);
        auto e=encode(a);CHECK(e.type==WireType&&isHeld(e));
        auto back=decode(e);CHECK(back&&*back==a);
        auto ex=classify("ds/entities/weapons/ex_grenade_x");
        for(auto h:{held({},{}),held(Asr),held({},Lad),held(ex,Asr)}){auto d=decode(encode(h));CHECK(d&&*d==h);}
        // not a looks event, and a looks event is not a held one
        CHECK(!mod::looks::isLooks(e)&&!isHeld(mod::looks::encode(mod::looks::Looks{})));
        auto bad=e;bad.ref=1ull<<32;CHECK(!decode(bad));                                      // the looks mark
        bad=e;bad.ref|=1;CHECK(!decode(bad));                                                 // fields of a later version
        bad=e;bad.type=6;CHECK(!decode(bad));
        bad=e;bad.item=uint32_t(0x7f)|uint32_t(1)<<8;CHECK(!decode(bad));                    // a code past the table
        bad=e;bad.item=uint32_t(Asr.code)|uint32_t(Asr.cls+1)<<8;CHECK(!decode(bad));        // a class that is not the core's
        bad=e;bad.item=uint32_t(Other)|uint32_t(0)<<8;CHECK(!decode(bad));                   // Other with no class
        bad=e;bad.item=uint32_t(Other)|uint32_t(9)<<8;CHECK(!decode(bad));
        bad=e;bad.item=uint32_t(0)|uint32_t(2)<<8;CHECK(!decode(bad));                       // an empty hand with a class
        bad=e;bad.item=uint32_t(Asr.code)|uint32_t(Asr.cls)<<8|uint32_t(0xff)<<16;CHECK(!decode(bad));   // the left hand is checked too
    }
    // ---- the sender ----
    {
        Sender s;const Held a=held(Asr),b=held({},Grn);
        CHECK(!s.due(std::nullopt,0));
        CHECK(!s.due(a,0)&&!s.due(a,100));                                   // not before it has held
        CHECK(s.due(a,Sender::Stable)&&s.sent()&&*s.sent()==a);
        CHECK(!s.due(a,Sender::Stable+1000));                               // nothing new
    }
    {
        Sender s;const Held a=held(Asr),b=held({},Grn);
        s.due(a,0);CHECK(s.due(a,200));
        // a flicker (the hand is empty for a moment between two draws) is not sent
        CHECK(!s.due(held(),1000));CHECK(!s.due(a,1100));CHECK(!s.due(a,1300));
        // a change that holds is, but not within MinGap of the last send
        CHECK(!s.due(b,2000));CHECK(s.due(b,2000+Sender::Stable));
        Sender g;g.due(a,0);CHECK(g.due(a,200));
        g.due(b,210);CHECK(!g.due(b,210+Sender::Stable)==(210+Sender::Stable-200<Sender::MinGap));
        CHECK(g.due(b,200+Sender::MinGap+50));
        // resend: the same state goes out again
        CHECK(!g.due(b,5000)&&g.due(b,5001,true));
    }
    // ---- props on bodies ----
    {
        World w;auto api=w.api();std::vector<std::string> log;
        Hangers h(api,shownSite,true,[&](const std::string& r){log.push_back(r);});
        const uint64_t world=0x9000;
        std::vector<Wearer> ws={{7,0x100,held(Asr,Grn)}};
        h.tick(world,ws,1000);
        CHECK(w.begins==1&&h.props()==0);                                   // one prop is begun a tick: the right hand's
        h.tick(world,ws,1010);                                              // it is hung, and the left hand's begins
        CHECK(w.begins==2&&h.props()==1&&w.began[0]=="w_assault_rifle"&&w.began[1]=="w_grenade");
        {uint64_t r=h.entity(7,Right);CHECK(w.props.at(r-8).helper=="MTP_R_Hand_a"&&w.props.at(r-8).body==0x100);}
        h.tick(world,ws,1020);CHECK(h.props()==2);
        uint64_t left=0;for(auto& [t,p]:w.props)if(p.key=="w_grenade")left=t;
        CHECK(w.props.at(left).helper=="MTP_L_Hand_a"&&w.props.at(left).body==0x100);
        CHECK(h.have(7,Right)==PropAssaultRifle&&h.have(7,Left)==PropGrenade&&h.entity(7,Right)!=0);
        // steady: nothing more is made
        for(int i=0;i<5;++i)h.tick(world,ws,1100+i*10);
        CHECK(w.begins==2&&w.removes==0);
        // the player puts the grenade away and draws the handgun in the other hand's place: one removed, one made
        ws[0].held=held(Asr,classify("ds/entities/weapons/hand_gun"));
        h.tick(world,ws,1200);CHECK(w.removes==1&&w.props.at(left).removed);h.tick(world,ws,1210);CHECK(w.begins==3&&w.began[2]=="w_hand_gun"&&h.props()==2);
        // empty hands take everything off
        ws[0].held=held();h.tick(world,ws,1300);CHECK(h.props()==0&&w.live()==0);
        // a tool has no prop (and none is asked for); a bola gun gets its class's
        ws[0].held=held(Lad);const unsigned before=w.begins;h.tick(world,ws,1400);CHECK(w.begins==before&&h.props()==0);
        ws[0].held=held(classify("ds/entities/weapons/bola_gun"));h.tick(world,ws,1410);CHECK(w.begins==before+1&&w.began.back()=="w_assault_rifle");
        // nothing known about the player yet: nothing wanted
        ws[0].held=std::nullopt;h.tick(world,ws,1500);CHECK(h.props()==0);
        CHECK(!log.empty()&&log[0].find("HELD player 7 right: making w_assault_rifle")==0);
    }
    {   // two players, two different hands: never mixed
        World w;auto api=w.api();Hangers h(api,shownSite,true,nullptr);
        std::vector<Wearer> ws={{1,0x100,held(Asr)},{2,0x200,held({},Grn)}};
        for(int i=0;i<6;++i)h.tick(0x9000,ws,1000+i*10);
        CHECK(h.have(1,Right)==PropAssaultRifle&&h.have(1,Left)==PropNone&&h.have(2,Right)==PropNone&&h.have(2,Left)==PropGrenade);
        uint64_t a=h.entity(1,Right),b=h.entity(2,Left);CHECK(w.props.at(a-8).body==0x100&&w.props.at(b-8).body==0x200&&w.props.at(b-8).helper=="MTP_L_Hand_a");
        // a player who leaves loses his props, the other keeps his
        ws.erase(ws.begin());h.tick(0x9000,ws,2000);CHECK(w.props.at(a-8).removed&&!w.props.at(b-8).removed&&h.size()==1);
        // his body is replaced: the old props go, new ones come
        ws[0].body=0x300;h.tick(0x9000,ws,2100);CHECK(w.props.at(b-8).removed);h.tick(0x9000,ws,2200);CHECK(h.props()==1&&w.props.at(h.entity(2,Left)-8).body==0x300);
        // a new world: forgotten, never touched
        const unsigned removed=w.removes;h.tick(0x9999,ws,3000);CHECK(w.removes==removed&&h.props()==0);h.tick(0x9999,ws,3010);CHECK(h.props()==1);
        // the setting goes off: everything is removed
        const unsigned r2=w.removes;h.clear();CHECK(w.removes==r2+1&&h.props()==0);
    }
    {   // loading, timeouts, refusals and retries
        World w;w.loadTicks=3;auto api=w.api();Hangers h(api,shownSite,true,nullptr);
        std::vector<Wearer> ws={{1,0x100,held(Asr)}};
        h.tick(0x9000,ws,0);h.tick(0x9000,ws,100);CHECK(h.props()==0&&w.live()==1);h.tick(0x9000,ws,200);h.tick(0x9000,ws,300);CHECK(h.props()==1);
        // a load that never ends is given up after 15 s, and asked again 30 s later
        World t;t.loadTicks=0;auto tapi=t.api();Hangers th(tapi,shownSite,true,nullptr);
        th.tick(0x9000,ws,0);th.tick(0x9000,ws,Slot::LoadTimeoutMs-1);CHECK(t.removes==0);
        th.tick(0x9000,ws,Slot::LoadTimeoutMs);CHECK(t.removes==1&&th.counters().timeouts==1);
        th.tick(0x9000,ws,Slot::LoadTimeoutMs+Slot::RetryMs-1);CHECK(t.begins==1);
        th.tick(0x9000,ws,Slot::LoadTimeoutMs+Slot::RetryMs);CHECK(t.begins==2);
        // the game refuses a prop: nothing is leaked, and it is tried again later
        World r;r.refuse=1;auto rapi=r.api();Hangers rh(rapi,shownSite,true,nullptr);
        rh.tick(0x9000,ws,0);CHECK(r.begins==0&&rh.counters().failed==1);rh.tick(0x9000,ws,Slot::RetryMs-1);CHECK(r.begins==0);rh.tick(0x9000,ws,Slot::RetryMs);CHECK(r.begins==1);
        // a failed load, and a hand that will not take the prop: the spawner is let go
        World f;f.failLoad=1;auto fapi=f.api();Hangers fh(fapi,shownSite,true,nullptr);
        fh.tick(0x9000,ws,0);fh.tick(0x9000,ws,10);CHECK(f.removes==1&&fh.props()==0);
        World x;x.attachRefuse=1;auto xapi=x.api();Hangers xh(xapi,shownSite,true,nullptr);
        xh.tick(0x9000,ws,0);xh.tick(0x9000,ws,10);CHECK(x.removes==1&&xh.props()==0&&xh.counters().failed==1);
    }
    {   // a prop the game took away is dropped and made again; visibility follows the body; an unreadable place changes nothing
        World w;auto api=w.api();bool shown=true,readable=true;
        Hangers h(api,[&](uint64_t)->std::optional<mod::gear::Site>{if(!readable)return std::nullopt;return mod::gear::Site{shown,{}};},true,nullptr);
        std::vector<Wearer> ws={{1,0x100,held(Asr)}};
        h.tick(0x9000,ws,0);h.tick(0x9000,ws,10);CHECK(h.props()==1);
        const uint64_t e=h.entity(1,Right);
        shown=false;h.tick(0x9000,ws,20);CHECK(!w.props.at(e-8).shown);shown=true;h.tick(0x9000,ws,30);CHECK(w.props.at(e-8).shown);
        readable=false;shown=false;h.tick(0x9000,ws,40);CHECK(w.props.at(e-8).shown&&h.props()==1);readable=true;shown=true;
        w.dead.insert(e);h.tick(0x9000,ws,50);CHECK(h.props()==0&&h.counters().lost==1&&w.removes==1);
        h.tick(0x9000,ws,60);CHECK(w.begins==1);                              // not at once
        h.tick(0x9000,ws,2060);CHECK(w.begins==2);
        // without class props a bola gun gets nothing
        World n;auto napi=n.api();Hangers nh(napi,shownSite,false,nullptr);
        std::vector<Wearer> bs={{1,0x100,held(classify("ds/entities/weapons/bola_gun"))}};nh.tick(0x9000,bs,0);CHECK(n.begins==0);
    }
    // ---- what a spawner is undone with ----
    {
        bool rel=false;
        CHECK(teardownPlan(true,true,true,true,&rel)==Teardown::RemoveEntity&&rel);
        CHECK(teardownPlan(true,false,true,true,&rel)==Teardown::Nothing&&rel);            // already gone: only our reference goes
        CHECK(teardownPlan(true,true,true,false,&rel)==Teardown::Leak&&!rel);              // cannot remove: both stay
        CHECK(teardownPlan(false,false,true,true,&rel)==Teardown::RealizeAndRemove&&rel);  // loaded, never realized: as the game does
        CHECK(teardownPlan(false,false,true,false,&rel)==Teardown::Leak&&!rel);
        CHECK(teardownPlan(false,false,false,false,&rel)==Teardown::Cancel&&rel);          // still loading: cancelled, even with no world
        CHECK(teardownPlan(false,false,false,true,nullptr)==Teardown::Cancel);
    }
    {
        const std::string guid = "11223344-5566-7788-99aa-bbccddeeff00";
        const std::string line = "assetspawn ds/entities/fictional.core " + guid + " 3 4 5 S1";
        auto request = parseAssetCommand(line, "S1");
        REQUIRE(request);
        CHECK(request->path == "ds/entities/fictional" && request->guid == guid);
        CHECK(request->at.position[2] == 5 && request->at.rotation[8] == 1);
        CHECK(!parseAssetCommand(line, "S2"));
        CHECK(!parseAssetCommand(line + " extra", "S1"));
        CHECK(!parseAssetCommand("assetspawn ../outside " + guid + " 3 4 5 S1", "S1"));
        CHECK(!parseAssetCommand("assetspawn ds/entities/fictional " + guid + " 3 4 1e8 S1", "S1"));
        CHECK(!parseAssetCommand("assetspawn ds/entities/fictional 00000000-0000-0000-0000-000000000000 3 4 5 S1", "S1"));
        CHECK(parseAssetCommand("assetdrop S1", "S1")->drop);
        const uint64_t t = 100;
        Poll polled = Poll::Loading;
        int starts = 0;
        std::vector<uint64_t> ended;
        Api api;
        api.begin = [&](const Prop& res, const mod::puppet::Transform& at) {
            ++starts;
            CHECK(res.path == request->path && res.guid == guid && at.position[0] == 3);
            return uint64_t(11);
        };
        api.poll = [&](uint64_t token, uint64_t& entity) {
            CHECK(token == 11);
            if (polled == Poll::Ready) entity = 22;
            return polled;
        };
        api.alive = [](uint64_t e) { return e == 22; };
        api.end = [&](uint64_t token, uint64_t entity) { CHECK(token == 11); ended.push_back(entity); };
        AssetSpawn spawn(std::move(api));
        using Step = AssetSpawn::Step;
        CHECK(spawn.begin(*request, t) && !spawn.begin(*request, t) && starts == 1);
        CHECK(spawn.tick(t+1) == Step::Loading);
        polled = Poll::Ready;
        CHECK(spawn.tick(t+2) == Step::Realized && spawn.tick(t+3) == Step::Idle);
        spawn.drop();
        spawn.drop();
        CHECK(ended == std::vector<uint64_t>{22});
        polled = Poll::Loading;
        CHECK(spawn.begin(*request, t));
        CHECK(spawn.tick(t+AssetSpawn::TimeoutMs) == Step::TimedOut && !spawn.busy());
        CHECK(ended == (std::vector<uint64_t>{22,0}));
    }
    return failures?1:0;
}
