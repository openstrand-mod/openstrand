// Game-free tests of the actor census (actorcensus.h) in fake memory laid out as build 13300582: the actor manager with units and
// actors (a bot, a cart, MULEs), the baggage manager's records, and the pinned code and classes.
#include "actorcensus.h"
#include "fakexbox.h"
#include <memory>
#include <cmath>
#include <cstring>
#include <iostream>
#include <map>
#include "../common/test_support.h"
using namespace mod::actorcensus;
namespace game=mod::game;
struct Fake : testsup::Memory {
    static constexpr uint64_t B=0x140000000,MGR=0x200000,UNITS=0x210000,UNIT=0x220000,ACTORS=0x230000,ACT=0x240000,BAG=0x300000,LI=0x2f0000,HOLD=0x2f8000,LOC=0x2e0000,NAMES=0x2d0000;
    mod::discovery::Sampler sampler(){mod::discovery::Sampler s([this](uint64_t a,void* p,size_t n){return read(a,p,n);},B);s.sections.push_back({B,0x8000000,true});return s;}
    void laySig(Group g){for(const auto& pin:pinTable(g))for(size_t i=0;i<pin.bytes.size();++i)put(B+pin.rva+i,uint8_t(pin.bytes[i]<0?0:pin.bytes[i]));}
    void lay(uint64_t vtRva,uint64_t getter,uint64_t rtti,const char* name,uint64_t nameAt){
        put(B+vtRva,B+getter);
        const uint8_t g[8]={0x48,0x8d,0x05,0,0,0,0,0xc3};for(int i=0;i<8;++i)put(B+getter+i,g[i]);
        put<int32_t>(B+getter+3,int32_t(int64_t(rtti)-int64_t(getter+7)));
        put(B+rtti+game::RTTI::TypeName,B+nameAt);zero(B+nameAt,0x40);for(size_t i=0;i<=std::strlen(name);++i)put(B+nameAt+i,uint8_t(name[i]));
    }
    unsigned units=0,actorsInUnit=0;
    Fake(){
        laySig(Group::Actors);laySig(Group::Cargo);
        lay(BotVtable,0x2b6abe0,0x4c1acc0,"DSDeliveryBotGameActor",NAMES);lay(CartVtable,0x264f320,0x4bab890,"DSCartGameActor",NAMES+0x40);
        zero(MGR,0x500);zero(UNITS,0x100);zero(UNIT,0x100);zero(ACTORS,0x200);zero(ACT,0x4000);zero(LOC,0x400);zero(BAG,0x100);
        put(B+game::GameActorManager::Slot,MGR);put(MGR+RegistryUnits,UNITS);put<int32_t>(MGR+RegistryUnitCount,0);
        put(B+game::DSBaggage2Manager::Slot,BAG);zero(BAG,uint64_t(0x20+0x240*BagMax));
    }
    // A unit with a vtable (RVA, 0: another class) holding the actors made by add().
    uint64_t unitAt(unsigned i){return UNIT+0x1000*i;}
    uint64_t addUnit(uint64_t vtRva){
        const unsigned i=units++;put(UNITS+8*i,unitAt(i));put<int32_t>(MGR+RegistryUnitCount,int32_t(units));
        put(unitAt(i),vtRva?B+vtRva:uint64_t(0));put<int32_t>(unitAt(i)+game::GameActorUnit::ActorCount,0);put(unitAt(i)+game::GameActorUnit::Actors,ACTORS+0x400*i);zero(ACTORS+0x400*i,0x400);
        return i;
    }
    // An actor of unit u: vtable RVA, id, state, locator guid (all 0: no locator), place, in use.
    uint64_t addActor(unsigned u,uint64_t vtRva,uint32_t id,int32_t state,uint8_t guidByte,double x,double y,double z,bool inUse=true){
        const uint64_t a=ACT+0x100*(nextActor++);zero(a,0x100);
        put(a,B+vtRva);put<uint32_t>(a+ActorId,id);put<int32_t>(a+ActorState,state);put<uint8_t>(a+ActorInUse,inUse?1:0);
        if(guidByte){const uint64_t l=LOC+0x20*(nextLoc++);zero(l,0x20);for(int i=0;i<16;++i)put<uint8_t>(l+LocatorGuid+i,uint8_t(guidByte+i));put(a+ActorLocator,l);}
        const double p[3]={x,y,z};for(int i=0;i<3;++i)put(a+ActorPlace+8*i,p[i]);
        const int32_t n=get<int32_t>(unitAt(u)+game::GameActorUnit::ActorCount);
        put(ACTORS+0x400*u+8*n,a);put<int32_t>(unitAt(u)+game::GameActorUnit::ActorCount,n+1);
        return a;
    }
    unsigned nextActor=0,nextLoc=0;
    // A cargo record: code, held by (0 ground, 1 a porter with slot), place, an order.
    void addCargo(unsigned idx,uint32_t code,int held,uint8_t slot,double x,double y,double z,bool order=false){
        const uint64_t r=BAG+0x20+0x240ull*idx,li=LI+0x80*idx,h=HOLD+0x10*idx;
        put<uint8_t>(r+game::DSBaggage2::Where,2);put<uint8_t>(r+game::DSBaggage2::CarrierType,uint8_t(held));put(r+game::DSBaggage2::Item,li);zero(li,0x80);put<uint32_t>(li+ListNameCode,code);
        zero(h,0x10);put<uint8_t>(h,uint8_t(held?1:0));put<uint8_t>(h+1,slot);put(r+game::DSBaggage2::CarrierSlot,held?h:uint64_t(0));
        const double p[3]={x,y,z};for(int i=0;i<3;++i)put(r+game::DSBaggage2::Position+8*i,p[i]);
        if(order)put<uint64_t>(r+game::DSBaggage2::Mission,0x1234);
    }
};
World world(){World w;w.lab=w.thread=w.settled=w.porterKnown=true;w.at[0]=0;w.at[1]=0;w.at[2]=0;return w;}
Command C(const std::string& l){auto c=parse(l);if(!c)throw std::runtime_error("did not parse: "+l);return *c;}
bool has(const std::vector<std::string>& v,const std::string& s){for(const auto& l:v)if(l.find(s)!=std::string::npos)return true;return false;}
size_t count(const std::vector<std::string>& v,const std::string& s){size_t n=0;for(const auto& l:v)if(l.find(s)!=std::string::npos)++n;return n;}
void rules(){
    REQUIRE(crc32Update(0,"123456789",9)==0xCBF43926u);                                            // zlib's check value
    REQUIRE(crc32Update(crc32Update(0,"1234",4),"56789",5)==0xCBF43926u);                          // chains
    REQUIRE(keysCrc({})==0&&keysCrc({"a"})==crc32Update(crc32Update(0,"a",1),"\0",1)&&keysCrc({"a","b"})!=keysCrc({"b","a"}));
    Item bot;bot.kind=Kind::Bot;bot.cls="DSDeliveryBotGameActor";bot.hasGuid=true;for(int i=0;i<16;++i)bot.guid[size_t(i)]=uint8_t(0xA0+i);bot.hasPos=true;bot.pos[0]=10.4;bot.pos[1]=-20.6;bot.pos[2]=3;
    REQUIRE(key(bot)=="g:A0A1A2A3A4A5A6A7A8A9AAABACADAEAF");
    bot.guid.fill(0);REQUIRE(key(bot)=="p:DSDeliveryBotGameActor@10,-21,3");                      // an all-zero GUID is none
    bot.hasGuid=false;bot.cls="A B@C=D";REQUIRE(key(bot)=="p:A_B_C_D@10,-21,3");bot.cls="";REQUIRE(key(bot)=="p:?@10,-21,3");
    bot.hasPos=false;REQUIRE(key(bot)=="p:?@?");bot.hasPos=true;bot.pos[0]=std::nan("");REQUIRE(key(bot)=="p:?@?");bot.pos[0]=1e8;REQUIRE(key(bot)=="p:?@?");
    Item cargo;cargo.kind=Kind::Cargo;cargo.code=77;cargo.hasPos=true;cargo.pos[0]=1.5;cargo.pos[1]=2.4;cargo.pos[2]=-0.6;
    REQUIRE(key(cargo)=="c:77@2,2,-1");cargo.held=true;cargo.holderSlot=5;REQUIRE(key(cargo)=="c:77:h5");        // held: the slot, not the place
    for(const auto& k:{key(cargo),key(bot)})REQUIRE(k.find(' ')==std::string::npos);
    // summaries
    std::vector<Item> v;for(int i=0;i<3;++i){Item b;b.kind=Kind::Bot;b.hasGuid=i<2;b.guid.fill(uint8_t(i+1));b.hasPos=i!=2;b.pos[0]=i;v.push_back(b);}
    v.push_back(cargo);Item g2=cargo;g2.held=false;v.push_back(g2);v.push_back(g2);
    auto s=summarize(v,Kind::Bot);REQUIRE(s.n==3&&s.withGuid==2&&s.noPos==1&&s.duplicates==0&&s.keys.size()==3&&std::is_sorted(s.keys.begin(),s.keys.end())&&s.crc==keysCrc(s.keys));
    s=summarize(v,Kind::Cargo);REQUIRE(s.n==3&&s.held==1&&s.duplicates==1&&s.noPos==0);
    REQUIRE(summarize(v,Kind::Cart).n==0&&summarize(v,Kind::Cart).crc==0);
    REQUIRE(summaryLine("t",summarize(v,Kind::Cargo)).find("kind=cargo n=3 guid=0 held=1 nopos=0 dup=1 crc=0x")==std::string("ACTORCENSUS summary tag=t ").size());
    // parse
    auto c=parse("actorcensus");REQUIRE(c&&c->kinds==AllKinds&&c->radius==0&&c->tag=="x"&&c->lines);
    c=parse("actorcensus kinds=5 radius=120.5 tag=a_b-1 nolines");REQUIRE(c&&c->kinds==5&&c->radius==120.5&&c->tag=="a_b-1"&&!c->lines);
    for(auto t:{"unitcensus","actorcensusx","actorcensus kinds=0","actorcensus kinds=16","actorcensus kinds=","actorcensus kinds=x","actorcensus kinds=1 kinds=2","actorcensus radius=-1",
                "actorcensus radius=nan","actorcensus radius=x","actorcensus radius=1e9","actorcensus tag=","actorcensus tag=a b","actorcensus tag=aaaaaaaaaaaaaaaaa","actorcensus tag=a/b","actorcensus x",
                "actorcensus nolines nolines","actorcensus kinds=1=2"})REQUIRE(!parse(t));
    World w=world();REQUIRE(refusal(w).empty());w.lab=false;REQUIRE(!refusal(w).empty());w=world();w.thread=false;REQUIRE(!refusal(w).empty());w=world();w.settled=false;REQUIRE(!refusal(w).empty());
}
void pinning(){
    for(Group g:{Group::Actors,Group::Cargo}){
        {Fake f;auto s=f.sampler();REQUIRE(pins(s,g).empty());}
        for(const auto& pin:pinTable(g)){size_t k=0;while(k<pin.bytes.size()&&pin.bytes[k]<0)++k;Fake f;f.put(f.B+pin.rva+k,uint8_t(pin.bytes[k]^0x55));auto s=f.sampler();REQUIRE(!pins(s,g).empty());}
        {Fake f;auto s=f.sampler();s.sections.clear();REQUIRE(!pins(s,g).empty());}
    }
    {Fake f;f.put<int32_t>(f.B+BaggageArrayCode+6+3,0x1234);auto s=f.sampler();REQUIRE(!pins(s,Group::Cargo).empty()&&pins(s,Group::Actors).empty());}                 // another manager global
    {Fake f;f.put(f.B+0x4c1acc0+game::RTTI::TypeName,f.B+Fake::NAMES+0x40);auto s=f.sampler();REQUIRE(pins(s,Group::Actors).empty());}                              // the bot's name is the cart's: the cart still passes
    {Fake f;f.put(f.B+BotVtable,uint64_t(0));f.put(f.B+CartVtable,uint64_t(0));auto s=f.sampler();REQUIRE(!pins(s,Group::Actors).empty());}                         // neither class
    {Fake f;auto s=f.sampler();auto c=read(s,AllKinds,world());(void)c;}
    {   // the Xbox build (a map named "xbox", here one-to-one): its own bytes pass, the pinned bytes where it names its own do not
        static const mod::image::Run whole[]={{0,0,0x8000000}};static const mod::image::Map xbox{"xbox","00",whole,1};
        auto lay=[](Fake& f,bool own){for(Group g:{Group::Actors,Group::Cargo})for(const auto& pin:pinTable(g)){
            const auto* b=&pin.bytes;if(own)for(const auto& o:pin.builds)if(std::string(o.build)=="xbox")b=&o.bytes;
            for(size_t i=0;i<b->size();++i)f.put(f.B+pin.rva+i,uint8_t((*b)[i]<0?0:(*b)[i]));}
            // the global's load (the first instruction of the baggage pin) reaches the manager's slot
            f.put<int32_t>(f.B+BaggageArrayCode+6+3,int32_t(int64_t(game::DSBaggage2Manager::Slot)-int64_t(BaggageArrayCode+6+7)));};
        auto xs=[](Fake& f){mod::discovery::Sampler s([&f](uint64_t a,void* p,size_t n){return f.read(a,p,n);},mod::image::Base(Fake::B,&xbox));
            s.sections.push_back({Fake::B,0x8000000,true});return s;};
        {Fake f;lay(f,true);auto s=xs(f);REQUIRE(pins(s,Group::Actors).empty()&&pins(s,Group::Cargo).empty());}
        {Fake f;lay(f,false);auto s=xs(f);REQUIRE(!pins(s,Group::Actors).empty()&&!pins(s,Group::Cargo).empty());}
        size_t named=0;for(Group g:{Group::Actors,Group::Cargo})for(const auto& pin:pinTable(g))named+=!pin.builds.empty();
        REQUIRE(named==6);
    }
}
void reading(){
    // a world: a bot with a locator, a cart without, two MULEs (one not in use), a gazer; an actor of an unknown class
    auto build=[](Fake& f,bool reverse){
        const unsigned u0=f.addUnit(BotVtable),u1=f.addUnit(0),u2=f.addUnit(game::DSMuleGameActorUnit::Vtable),u3=f.addUnit(game::DSGazerGameActorUnit::Vtable);
        if(!reverse){
            f.addActor(u0,BotVtable,11,2,0x10,100,200,5);f.addActor(u0,CartVtable,12,3,0,30,40,1);f.addActor(u1,0x3dd9338,13,0,0,0,0,0);
            f.addActor(u2,0x3db7078,14,1,0x50,400,500,9);f.addActor(u2,0x3db7078,15,1,0x60,410,500,9,false);f.addActor(u3,0x3da5000,16,1,0x70,-50,-60,2);
        }else{
            f.addActor(u3,0x3da5000,96,1,0x70,-50,-60,2);f.addActor(u2,0x3db7078,95,1,0x60,410,500,9,false);f.addActor(u2,0x3db7078,94,1,0x50,400,500,9);
            f.addActor(u1,0x3dd9338,93,0,0,0,0,0);f.addActor(u0,CartVtable,92,3,0,30,40,1);f.addActor(u0,BotVtable,91,2,0x10,100,200,5);
        }
    };
    Fake a;build(a,false);auto sa=a.sampler();World w=world();auto ca=read(sa,AllKinds,w);
    REQUIRE(ca.actorsRead&&ca.cargoRead&&ca.walked==6&&ca.items.size()==4);
    auto sum=[&](const Census& c,Kind k){return summarize(c.items,k);};
    REQUIRE(sum(ca,Kind::Bot).n==1&&sum(ca,Kind::Bot).withGuid==1&&sum(ca,Kind::Cart).n==1&&sum(ca,Kind::Cart).withGuid==0&&sum(ca,Kind::Enemy).n==2&&sum(ca,Kind::Enemy).withGuid==2);
    bool cart=false,bot=false;for(const auto& it:ca.items){if(it.kind==Kind::Cart){cart=true;REQUIRE(key(it)=="p:DSCartGameActor@30,40,1"&&it.id==12&&it.state==3&&it.cls=="DSCartGameActor");}
        if(it.kind==Kind::Bot){bot=true;REQUIRE(key(it)=="g:10"+std::string("1112131415161718191A1B1C1D1E1F")&&it.hasPos&&it.pos[0]==100&&std::fabs(it.dist-std::sqrt(100.0*100+200*200+25))<1e-6);}}
    REQUIRE(cart&&bot&&ca.noLocator>=1);
    // another world of the same level: ids and the order of the actors differ, the keys and CRCs do not
    Fake b;build(b,true);auto sb=b.sampler();auto cb=read(sb,AllKinds,w);REQUIRE(cb.items.size()==4);
    for(Kind k:{Kind::Bot,Kind::Cart,Kind::Enemy})REQUIRE(sum(ca,k).crc==sum(cb,k).crc&&sum(ca,k).keys==sum(cb,k).keys&&sum(ca,k).crc!=0);
    // the enemy classes by family
    {bool mule=false,gazer=false;for(const auto& it:ca.items)if(it.kind==Kind::Enemy){mule|=it.cls=="mule";gazer|=it.cls=="gazer";}REQUIRE(mule&&gazer);}
    // kinds filter
    {auto c=read(sa,kindBit(Kind::Bot),w);REQUIRE(c.items.size()==1&&c.items[0].kind==Kind::Bot&&!c.cargoRead);}
    {auto c=read(sa,kindBit(Kind::Cargo),w);REQUIRE(c.cargoRead&&!c.actorsRead&&c.items.empty()&&c.walked==0);}
    // no world position: no distances
    {World nw=world();nw.porterKnown=false;auto c=read(sa,kindBit(Kind::Bot),nw);REQUIRE(c.items.size()==1&&c.items[0].dist<0);}
    // a class that does not check out is left out, the other stays
    {Fake f;build(f,false);f.put(f.B+BotVtable,uint64_t(0));auto s=f.sampler();auto c=read(s,AllKinds,w);REQUIRE(sum(c,Kind::Bot).n==0&&sum(c,Kind::Cart).n==1);}
    // refused reads
    {Fake f;build(f,false);f.put(f.B+game::GameActorManager::Slot,uint64_t(0));auto s=f.sampler();auto c=read(s,AllKinds,w);REQUIRE(!c.actorsRead&&c.whyActors.find("no actor manager")!=std::string::npos);}
    {Fake f;build(f,false);f.put<int32_t>(Fake::MGR+RegistryUnitCount,100000);auto s=f.sampler();auto c=read(s,AllKinds,w);REQUIRE(!c.actorsRead&&c.whyActors.find("refused")!=std::string::npos);}
    {Fake f;build(f,false);f.put(f.B+pinTable(Group::Actors)[0].rva+3,uint8_t(0x11));auto s=f.sampler();auto c=read(s,AllKinds,w);REQUIRE(!c.actorsRead&&c.whyActors.find("off")!=std::string::npos&&c.cargoRead);}
    {Fake f;f.put(f.B+game::DSBaggage2Manager::Slot,uint64_t(0));auto s=f.sampler();auto c=read(s,AllKinds,w);REQUIRE(!c.cargoRead&&c.whyCargo.find("no baggage manager")!=std::string::npos);}
    // cargo: a piece on the ground, one held by slot 5, one with an order
    {Fake f;f.addCargo(0,1001,0,0,1,2,3);f.addCargo(7,1002,1,5,99,99,99);f.addCargo(8,1003,0,0,-4,5,6,true);auto s=f.sampler();auto c=read(s,kindBit(Kind::Cargo),w);
     REQUIRE(c.cargoRead&&c.items.size()==3&&c.inUse==3);
     REQUIRE(c.items[0].code==1001&&!c.items[0].held&&key(c.items[0])=="c:1001@1,2,3"&&c.items[0].index==0);
     REQUIRE(c.items[1].held&&c.items[1].holderSlot==5&&c.items[1].holderKind==1&&key(c.items[1])=="c:1002:h5"&&c.items[1].index==7);
     REQUIRE(c.items[2].order&&!c.items[0].order&&c.items[2].index==8);
     // a held piece's place is the holder's, so it is no part of the key: moving it changes nothing
     f.addCargo(7,1002,1,5,-1,-1,-1);auto c2=read(s,kindBit(Kind::Cargo),w);REQUIRE(summarize(c.items,Kind::Cargo).crc==summarize(c2.items,Kind::Cargo).crc);}
    {Fake f;f.addCargo(0,1001,0,0,1,2,3);f.put<uint8_t>(Fake::BAG+0x20+game::DSBaggage2::Where,0);auto s=f.sampler();auto c=read(s,kindBit(Kind::Cargo),w);REQUIRE(c.items.empty()&&c.inUse==0);}   // not in use
}
void texts(){
    Fake f;const unsigned u0=f.addUnit(BotVtable);f.addActor(u0,BotVtable,11,2,0x10,3,4,0);f.addActor(u0,BotVtable,12,2,0x20,300,400,0);f.addCargo(0,1001,0,0,6,8,0);f.addCargo(1,1002,1,3,0,0,0);
    auto s=f.sampler();const World w=world();const auto c=read(s,AllKinds,w);
    auto t=text(c,C("actorcensus tag=g1"));
    REQUIRE(count(t,"ACTORCENSUS item tag=g1 kind=bot n=000")==1&&count(t,"kind=bot n=001")==1&&count(t,"kind=cargo n=0000")==1&&count(t,"kind=cargo n=0001")==1);
    REQUIRE(has(t,"key=g:101112131415161718191A1B1C1D1E1F cls=DSDeliveryBotGameActor id=0xb state=2 at=3.00,4.00,0.00 d=5.0"));
    REQUIRE(has(t,"kind=cargo n=0000 key=c:1001@6,8,0 code=1001 idx=0 held=0 holder=0/0 at=6.00,8.00,0.00 d=10.0")&&has(t,"holder=1/3"));
    REQUIRE(has(t,"summary tag=g1 kind=bot n=2")&&has(t,"summary tag=g1 kind=cargo n=2 guid=0 held=1")&&has(t,"summary tag=g1 kind=cart n=0")&&has(t,"summary tag=g1 kind=enemy n=0"));
    REQUIRE(has(t,"done tag=g1 kinds=15 items=4 listed=4 walked=2 cargo_in_use=2")&&t.back().find("done")!=std::string::npos);
    t=text(c,C("actorcensus radius=50"));REQUIRE(count(t,"ACTORCENSUS item")==3&&count(t,"kind=bot")==2&&has(t,"summary tag=x kind=bot n=2")&&has(t,"listed=3"));                       // the radius limits lines, not summaries
    t=text(c,C("actorcensus nolines"));REQUIRE(count(t,"ACTORCENSUS item")==0&&has(t,"summary tag=x kind=bot n=2"));
    t=text(c,C("actorcensus kinds=1"));REQUIRE(count(t,"ACTORCENSUS summary")==1&&has(t,"kind=bot"));
    Census bad;bad.whyActors="off (x)";bad.whyCargo="no baggage manager";t=text(bad,C("actorcensus"));
    REQUIRE(has(t,"skipped tag=x kind=bot why=off (x)")&&has(t,"skipped tag=x kind=cargo why=no baggage manager")&&has(t,"skipped tag=x kind=enemy")&&count(t,"summary")==0);
    for(const auto& l:t)REQUIRE(l.rfind("ACTORCENSUS ",0)==0);
}
// The two class getters on the Xbox app's build (the same shape at the map's places, other displacements).
void xboxGetters(){
    namespace fx=mod::fakexbox;auto img=std::make_unique<fx::Image>();
    REQUIRE(getterPins().size()==2);
    for(const auto& p:getterPins()){img->bytes(img->build(p.rva),{0x48,0x8d,0x05,0x78,0x56,0x00,0x00,0xc3});REQUIRE(mod::codepins::differs(img->sampler,p).empty());
        img->mem[img->build(p.rva)+7]=0xcc;REQUIRE(!mod::codepins::differs(img->sampler,p).empty());}
}
int main(){
    try{xboxGetters();rules();pinning();reading();texts();}
    catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}
    std::cout<<"actorcensus tests passed\n";return failures?1:0;
}
