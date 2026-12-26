// Cargo loaded onto another player's vehicle (vehicleload.h), without a game: Desks with stand-in loads and carriers
// against the server's own Store (../world/handover.h). Which vehicle the giver stands next to (its outline, its
// height, the nearest); the owner's carrier (his kind, near, never a copy drawn for another player); the request's
// bytes; whole loads: loaded once and read back on the carrier; a carrier that refuses it (beside it, never counted
// loaded); no carrier found (beside it); a removal the game never does (nothing loaded); a make that makes nothing
// (left on the server, never said received); the owner's game started again; the giver gone (he keeps it); taken back;
// an offer that is not his or a server with cargo off (never taken). Every run ends with exactly one item.
#include "vehicleload.h"
#include "fakexbox.h"
#include "gamelayout.h"
#include "../world/handover.h"
#include "../core/core.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include "../common/test_support.h"
using namespace mod::vehicleload;
using mod::handover::Answer;using mod::handover::Reply;using mod::handover::Say;
constexpr uint32_t Resins=0x782598d,Metals=0x1111,Order=0x1234,Truck=0x4001;
static mod::cargo::Record record(uint32_t index,uint32_t hash,uint8_t where=mod::cargo::OnPorter,uint64_t mission=0){
    mod::cargo::Record r;r.index=index;r.hash=hash;r.state=uint32_t(where)<<8|mod::cargo::SharedKind;r.mission=mission;return r;}
struct Server {
    world::handover::Store store;uint64_t ms=1800000000000ull;unsigned ids=0;bool cargo=true;
    int64_t now() const {return int64_t(ms/1000);}
    Reply post(const world::handover::Who& who,const Say& s){
        auto a=store.say(who,json::parse(mod::handover::body(s)),now(),[&]{return "h"+std::to_string(++ids);});
        return mod::handover::reply(s,a.status,a.body.dump());}
    Answer read(const world::handover::Who& who){return mod::handover::parse(store.read(who,now(),cargo).dump());}
    std::string state(const std::string& id) const {auto* o=store.find(id);return o?world::handover::name(o->state):"";}
};
struct Game {
    std::string name;uint64_t relay;Desk desk;std::vector<mod::cargo::Record> records;std::array<double,3> at;uint32_t nextIndex=100;
    bool removes=true,makes=true,loads=true,online=true;std::optional<Own> vehicle;std::map<uint32_t,uint32_t> onto;
    std::vector<std::u16string> lines;std::vector<Act> acts;std::vector<Say> said;
    Game(std::string n,uint64_t r,std::array<double,3> a):name(n),relay(r),desk(r,n+"1"),at(a){}
    world::handover::Who who() const {world::handover::Who w;w.id="id-"+name;w.name=name;w.relay=relay;return w;}
    unsigned count(uint32_t hash) const {unsigned n=0;for(auto& r:records)n+=r.hash==hash;return n;}
    unsigned onPorter(uint32_t hash) const {unsigned n=0;for(auto& r:records)n+=r.hash==hash&&mod::cargo::location(r)==mod::cargo::OnPorter;return n;}
    unsigned loaded(uint32_t hash,uint32_t carrier) const {unsigned n=0;for(auto& r:records)if(r.hash==hash){auto f=onto.find(r.index);n+=f!=onto.end()&&f->second==carrier;}return n;}
    bool said_(const std::u16string& part) const {for(auto& l:lines)if(l.find(part)!=std::u16string::npos)return true;return false;}
    size_t actsOf(Act::Kind k) const {size_t n=0;for(auto& a:acts)n+=a.kind==k;return n;}
    size_t saidOf(mod::handover::Op op) const {size_t n=0;for(auto& s:said)n+=s.op==op;return n;}
    void handle(Server& s,Step st){
        for(auto& l:st.lines)lines.push_back(l);
        for(auto& a:st.act){acts.push_back(a);
            if(a.kind==Act::Remove&&removes){for(auto it=records.begin();it!=records.end();++it)if(it->index==a.index){records.erase(it);break;}}
            else if((a.kind==Act::Make&&makes)||a.kind==Act::Drop){auto r=record(nextIndex++,a.hash,mod::cargo::InWorld);r.position=a.at;records.push_back(r);}
            else if(a.kind==Act::Load&&loads&&vehicle&&a.carrier==vehicle->carrier&&a.slot==vehicle->slot)onto[a.index]=a.carrier;}
        for(auto& say:st.say){said.push_back(say);if(online)desk.answered(s.post(who(),say),s.ms);}
    }
    Step stepNow(Server& s){
        return desk.step(records,at,1,[this](Dest d,const std::array<double,3>& place)->std::optional<Own>{
                   if(!vehicle||d!=Dest::Vehicle||std::hypot(vehicle->at[0]-place[0],vehicle->at[1]-place[1])>OwnReachMetres)return std::nullopt;return vehicle;},
               [this](uint32_t index)->std::optional<uint32_t>{auto f=onto.find(index);if(f==onto.end())return std::nullopt;return f->second;},s.ms);}
    void pump(Server& s){if(!online)return;handle(s,stepNow(s));desk.read(s.read(who()),s.ms);handle(s,stepNow(s));}
    void press(Server& s,const std::vector<Target>& targets){
        handle(s,desk.press(mod::handover::choose(std::nullopt,records),aim(at,targets),at,1,s.ms));}
};
static void run(Server& s,std::vector<Game*> games,unsigned steps,uint64_t stepMs=250){for(unsigned i=0;i<steps;++i){s.ms+=stepMs;for(auto* g:games)g->pump(s);}}
static Target truckOf(const Game& owner,std::array<double,3> at,float yawRight=0){
    Target t;t.owner=owner.relay;t.kind=ds::Truck;t.at=at;t.name=owner.name;
    if(yawRight!=0){const float c=std::cos(yawRight),sn=std::sin(yawRight);t.rotation={c,-sn,0,sn,c,0,0,0,1};}
    return t;}
static void aiming(){
    Target truck;truck.owner=2;truck.kind=ds::Truck;truck.at={100,100,10};
    CHECK(gap({100,100,10},truck)==0&&gap({101,103,11},truck)==0);                   // on its bed
    CHECK(std::fabs(gap({102.6,100,10},truck)-1.0)<1e-9);                           // 1 m off its side
    CHECK(std::fabs(gap({100,104.8,10},truck)-1.0)<1e-9);                           // 1 m behind it
    CHECK(gap({100,100,14},truck)==std::numeric_limits<double>::infinity());       // under a bridge it crosses
    CHECK(aim({102.6,100,10},{truck})&&!aim({104,100,10},{truck})&&!aim({100,106,10},{truck}));
    // Turned a quarter: its length lies along x.
    Target turned=truck;turned.rotation={0,-1,0,1,0,0,0,0,1};
    CHECK(aim({104.5,100,10},{turned})&&!aim({100,103.5,10},{turned}));
    // The nearest of two; a cart and a bike are smaller; nobody's or kindless ones never.
    Target cart;cart.owner=3;cart.kind=CartKind;cart.at={103,100,10};
    auto n=aim({102.2,100,10},{truck,cart});CHECK(n&&n->owner==3);
    CHECK(!aim({101.5,100,10},{Target{}}));
    Target bike=truck;bike.kind=ds::Motorbike;CHECK(!aim({102.2,100,10},{bike})&&aim({101.5,100,10},{bike})&&aim({102.2,100,10},{truck}));
    CHECK(destFor(CartKind)==Dest::Cart&&destFor(ds::Truck)==Dest::Vehicle&&destFor(ds::Motorbike)==Dest::Vehicle);
    CHECK(destOf("cart")==Dest::Cart&&destOf("vehicle")==Dest::Vehicle&&!destOf("")&&!destOf("boat"));
    CHECK(std::string(destName(Dest::Cart))=="cart"&&what(ds::Truck)==u"truck"&&what(CartKind)==u"floating carrier");
}
static void carriers(){
    auto c=[](uint32_t id,uint32_t type,std::array<double,3> at,uint64_t entity=0,uint8_t slot=19,bool placed=true){Carrier x;x.id=id;x.type=type;x.at=at;x.entity=entity;x.slot=slot;x.placed=placed;return x;};
    std::vector<Carrier> all={c(1,TruckCarrier,{10,0,0}),c(2,BikeCarrier,{5,0,0}),c(3,CartCarrier,{2,0,0}),c(4,TruckCarrier,{1,0,0},77),c(5,TruckCarrier,{0.5,0,0},0,19,false),
                              c(6,TruckCarrier,{0.2,0,0},0,NoSlot),c(7,TruckCarrier,{30,0,0})};
    auto v=own(Dest::Vehicle,{0,0,0},all);CHECK(v&&v->id==4);                       // the nearest truck or bike, placed, with a slot
    v=own(Dest::Vehicle,{0,0,0},all,{},{77});CHECK(v&&v->id==2);                    // not the one drawn for another player
    v=own(Dest::Vehicle,{0,0,0},all,{4,2},{});CHECK(v&&v->id==1);
    v=own(Dest::Cart,{0,0,0},all);CHECK(v&&v->id==3);CHECK(!own(Dest::Cart,{0,0,0},all,{3}));
    CHECK(!own(Dest::Vehicle,{60,0,0},all));                                        // none within reach
    // The request: kind 1, no hash, the record's index, the carrier, the slot, identity, no repack.
    auto r=request(0x1a2,Truck,19);uint32_t u=0;float f[9]{};
    CHECK(r.size()==0x90&&r[0]==1&&r[0x10]==19&&r[0x80]==0);
    std::memcpy(&u,r.data()+4,4);CHECK(u==0xffffffffu);std::memcpy(&u,r.data()+8,4);CHECK(u==0x1a2);std::memcpy(&u,r.data()+0xc,4);CHECK(u==Truck);
    std::memcpy(f,r.data()+0x40,36);CHECK(f[0]==1&&f[4]==1&&f[8]==1&&f[1]==0);
    bool zero=true;for(size_t i=0x11;i<0x40;++i)zero=zero&&r[i]==0;CHECK(zero);
    CHECK(recordAddress(0x1000,2)==0x1000+0x20+2*0x240);
}
// The vehicle he rides (live 2026-11-22: the truck he sat in had no carrier `own` could place): its entity's carrier
// components name the carrier, matched with the manager's list; carriers and components read from fake memory.
static void rides(){
    const uint64_t base=0x100000,heap=0x9000000;std::vector<uint8_t> image(mod::game::DSBaggage2Manager::Slot+16),mem(0x480000);
    auto put=[&](uint64_t a,const void* v,size_t n){if(a>=heap)std::memcpy(&mem[a-heap],v,n);else std::memcpy(&image[a-base],v,n);};
    auto q=[&](uint64_t a,uint64_t v){put(a,&v,8);};auto d=[&](uint64_t a,uint32_t v){put(a,&v,4);};auto b=[&](uint64_t a,uint8_t v){put(a,&v,1);};
    mod::discovery::Sampler s{[&](uint64_t a,void* o,size_t n){
        if(a>=heap&&a+n<=heap+mem.size()){std::memcpy(o,&mem[a-heap],n);return true;}
        if(a>=base&&a+n<=base+image.size()){std::memcpy(o,&image[a-base],n);return true;}return false;},base};
    const uint64_t manager=heap+0x8000,list=heap+0x100,vehicle=heap+0x4000,components=heap+0x200;
    q(base+mod::game::DSBaggage2Manager::Slot,manager);d(manager+mod::game::DSBaggage2Manager::CarrierCount,3);q(manager+mod::game::DSBaggage2Manager::Carriers,list);
    // Three trucks' carriers, none placed (no entity link): 11 a parked truck, 12 the one he rides, 13 its twin whose
    // only slot is a passenger seat. Each with slot types at +0x18: a truck's bed is type 0 (Default), as read live.
    auto carrier=[&](int i,uint32_t id,std::vector<uint8_t> types){
        const uint64_t c=heap+0x1000+0x400*uint64_t(i),sl=c+0x100;q(list+8*uint64_t(i),c);d(c+CarrierType,TruckCarrier);d(c+CarrierId,id);
        d(c+CarrierSlotCount,uint32_t(types.size()));q(c+CarrierSlots,sl);
        for(size_t k=0;k<types.size();++k){q(sl+8*k,sl+0x80+0x20*k);b(sl+0x80+0x20*k+SlotType,types[k]);}
        return c;};
    carrier(0,11,{0,PassengerSeat});const uint64_t his=carrier(1,12,{0,PassengerSeat});const uint64_t seats=carrier(2,13,{PassengerSeat});
    // The vehicle: another component, then its carrier component (+0x50 his carrier).
    const uint64_t other=heap+0x3000,comp=heap+0x3100;q(other,base+0x1234);q(comp,base+mod::game::DSBaggage2CarrierComponent::Vtable);q(comp+mod::game::DSBaggage2CarrierComponent::Carrier,his);
    d(vehicle+mod::game::Entity::ComponentCount,2);q(vehicle+mod::game::Entity::Components,components);q(components,other);q(components+8,comp);
    auto all=readCarriers(s,base);CHECK(all.size()==3&&!all[0].placed&&all[1].slot==0&&all[2].slot==NoSlot);
    CHECK(!own(Dest::Vehicle,{0,0,0},all));                                         // what gn113 met: none placed
    auto rode=entityCarriers(s,vehicle);CHECK(rode.size()==1&&rode[0]==his);
    auto c=ridden(Dest::Vehicle,rode,all);CHECK(c&&c->id==12&&c->slot==0);          // his bed, not the parked one listed first
    CHECK(!ridden(Dest::Cart,rode,all));                                            // a floating carrier is not ridden
    CHECK(!ridden(Dest::Vehicle,{heap+0x7000},all));                                // a carrier the manager does not list
    CHECK(!ridden(Dest::Vehicle,{seats},all));                                      // seats only: nowhere for cargo
    CHECK(entityCarriers(s,0).empty()&&entityCarriers(s,heap+0x6000).empty());    // no vehicle, or one with no components
    // The porter's own back: his component's carrier, whose id is 0, and the slot of its kind 1.
    {const uint64_t porter=heap+0x20000,worn=heap+0x3200,mine=heap+0x5000,slots=mine+0x100;q(porter+mod::game::DSPlayerEntity::CarrierComponent,worn);q(worn,base+mod::game::DSBaggage2CarrierComponent::Vtable);q(worn+mod::game::DSBaggage2CarrierComponent::Carrier,mine);
     d(mine+CarrierId,0);d(mine+CarrierSlotCount,2);q(mine+CarrierSlots,slots);q(slots,slots+0x80);b(slots+0x80+SlotType,6);q(slots+8,slots+0xa0);b(slots+0xa0+SlotType,BackSlot);
     const auto on=back(s,porter);CHECK(on&&on->slot==slots+0xa0&&on->carrier==0&&!back(s,0)&&!back(s,vehicle));
     b(slots+0xa0+SlotType,7);CHECK(!back(s,porter));b(slots+0xa0+SlotType,BackSlot);q(worn,base+0x1234);CHECK(!back(s,porter));}
    CHECK(describe(all,rode).find("3 carriers listed (3 trucks")==0&&describe(all,{heap+0x7000}).find("(not listed)")!=std::string::npos);
}
struct Three { Server s;Game ann{"Ann",1,{10,20,30}},bob{"Bob",2,{14,20,30}},cee{"Cee",3,{12,22,30}};
    Three(){ann.records={record(1,Resins),record(2,Order,mod::cargo::OnPorter,77)};bob.vehicle=Own{{13,24,30},Truck,19};}
    std::vector<Game*> all(){return {&ann,&bob,&cee};}
    std::vector<Target> targets(){return {truckOf(bob,{13,24,30})};}
    bool one(){return ann.count(Resins)+bob.count(Resins)+cee.count(Resins)==1;} };
static void loaded(){
    Three t;
    t.ann.press(t.s,t.targets());CHECK(t.ann.desk.counts().offered==1&&t.ann.said_(u"You load your cargo onto Bob's truck"));
    run(t.s,t.all(),20);
    CHECK(t.ann.count(Resins)==0&&t.bob.count(Resins)==1&&t.bob.loaded(Resins,Truck)==1&&t.cee.count(Resins)==0&&t.one());
    CHECK(t.ann.desk.counts().handed==1&&t.bob.desk.counts().accepted==1&&t.bob.desk.counts().received==1&&t.bob.desk.counts().loaded==1&&t.bob.desk.counts().beside==0);
    CHECK(t.bob.actsOf(Act::Make)==1&&t.bob.actsOf(Act::Load)==1&&t.cee.acts.empty()&&t.cee.said.empty());
    // A truck's bed is slot type 0: loaded onto it like any other slot (live 2026-11-22: left beside it).
    Three z;z.bob.vehicle->slot=0;z.ann.press(z.s,z.targets());run(z.s,z.all(),20);
    CHECK(z.bob.loaded(Resins,Truck)==1&&z.bob.desk.counts().loaded==1&&z.bob.desk.counts().beside==0&&z.one());
    CHECK(t.bob.said_(u"Ann loads cargo onto your vehicle.")&&t.bob.said_(u"Ann's cargo is on your vehicle.")&&t.ann.said_(u"Your cargo went to Bob's truck."));
    // Made where Ann stood, beside the truck; the order's case stays: nothing more to load.
    for(auto& r:t.bob.records)CHECK(r.position==t.ann.at);
    t.ann.press(t.s,t.targets());CHECK(t.ann.said_(u"An order's cargo"));run(t.s,t.all(),8);
    CHECK(t.ann.onPorter(Order)==1&&t.bob.count(Order)==0&&!t.ann.desk.busy()&&!t.bob.desk.busy());
}
static void full(){
    // The game does not load it (a full truck): beside it, said so, never counted loaded; the case exists once.
    Three t;t.bob.loads=false;
    t.ann.press(t.s,t.targets());run(t.s,t.all(),40);
    CHECK(t.one()&&t.bob.count(Resins)==1&&t.bob.loaded(Resins,Truck)==0&&t.bob.desk.counts().loaded==0&&t.bob.desk.counts().beside==1);
    CHECK(t.bob.said_(u"Ann's cargo did not fit: it is beside your vehicle.")&&t.ann.desk.counts().handed==1);
    // No carrier of his found: accepted from where he is, made beside, no load asked.
    Three n;n.bob.vehicle.reset();
    n.ann.press(n.s,n.targets());run(n.s,n.all(),20);
    CHECK(n.one()&&n.bob.count(Resins)==1&&n.bob.actsOf(Act::Load)==0&&n.bob.desk.counts().beside==1&&n.bob.said_(u"Ann's cargo is beside your vehicle."));
}
static void broken(){
    // A removal the game never does: nothing released, nothing made, Ann keeps it.
    Three t;t.ann.removes=false;
    t.ann.press(t.s,t.targets());run(t.s,t.all(),40);
    CHECK(t.one()&&t.ann.onPorter(Resins)==1&&t.bob.count(Resins)==0&&t.ann.saidOf(mod::handover::Op::Released)==0&&t.ann.desk.counts().handed==0);
    // A make that makes nothing: never said received, left on the server for his next start.
    Three m;m.bob.makes=false;
    m.ann.press(m.s,m.targets());run(m.s,m.all(),60);
    CHECK(m.ann.count(Resins)==0&&m.bob.count(Resins)==0&&m.bob.saidOf(mod::handover::Op::Received)==0&&m.bob.desk.counts().received==0);
    const std::string id=m.s.store.find("h1")?"h1":"";CHECK(m.s.state(id)=="released");
    CHECK(m.bob.said_(u"it waits for you on the server"));
    // His game started again: it finds the load and makes it, once, onto the carrier said at the accept.
    m.bob.desk=Desk(2,"Bob2");m.bob.makes=true;run(m.s,m.all(),20);
    CHECK(m.bob.count(Resins)==1&&m.bob.loaded(Resins,Truck)==1&&m.s.state(id)=="done");
    run(m.s,m.all(),20);CHECK(m.bob.count(Resins)==1);
}
static void gone(){
    // Ann's game gone after the accept: void, she keeps it; Bob makes nothing.
    Three t;t.ann.press(t.s,t.targets());
    t.ann.online=false;run(t.s,{&t.bob,&t.cee},4);
    t.s.ms+=uint64_t(world::handover::AcceptedSeconds+1)*1000;run(t.s,{&t.bob,&t.cee},4);
    t.ann.online=true;run(t.s,t.all(),8);
    CHECK(t.one()&&t.ann.onPorter(Resins)==1&&t.bob.count(Resins)==0&&!t.bob.desk.busy());
    // Taken back before anyone took it (Bob's game not in play): kept.
    Three k;k.ann.press(k.s,k.targets());run(k.s,{&k.ann},2);k.ann.press(k.s,{});run(k.s,{&k.ann},4);
    CHECK(k.ann.desk.counts().kept==1&&k.ann.onPorter(Resins)==1&&k.ann.said_(u"You keep your cargo."));
    run(k.s,k.all(),8);CHECK(k.bob.count(Resins)==0&&k.one());
    // Nothing next to him: no load offered.
    Three f;f.ann.press(f.s,{truckOf(f.bob,{40,24,30})});CHECK(f.ann.desk.counts().offered==0&&f.ann.said.empty());
}
static void notHis(){
    // An offer named to Bob, read by Cee's game, or a load on a server with cargo off: never taken.
    Game cee("Cee",3,{12,22,30});Server s;
    mod::handover::Answer a;a.read=true;mod::handover::Entry e;e.id="h9";e.state="open";e.from="Ann";e.dest="vehicle";e.hash=Resins;e.to=2;e.at={10,20,30};e.area=1;a.forme.push_back(e);
    cee.desk.read(a,s.ms);cee.handle(s,cee.stepNow(s));CHECK(cee.said.empty());
    Game bob("Bob",2,{14,20,30});a.on=false;bob.desk.read(a,s.ms);bob.handle(s,bob.stepNow(s));CHECK(bob.said.empty());
    a.on=true;bob.desk.read(a,s.ms);auto st=bob.stepNow(s);CHECK(st.say.size()==1&&st.say[0].op==mod::handover::Op::Accept&&st.say[0].dest=="vehicle");
    // A hand-over (no dest) is not this Desk's.
    Game dee("Dee",4,{12,22,30});e.dest="";e.to=4;a.forme={e};dee.desk.read(a,s.ms);CHECK(dee.stepNow(s).say.empty());
}
// The Xbox app's build: the queue's append and fit test checked by that build's bytes at the map's places; the lock through
// the import slots (no enter thunk there), the pinned build through its two thunks.
void xbox(){
    mod::fakexbox::Image img;
    CHECK(!mod::codepins::check(img.sampler,mod::vehicleload::loadPins()).empty());
    img.put(mod::vehicleload::loadPins());
    CHECK(mod::codepins::check(img.sampler,mod::vehicleload::loadPins()).empty());
    const auto x=mod::vehicleload::lockCalls("xbox"),p=mod::vehicleload::lockCalls("");
    CHECK(!x.thunks&&x.enter==0x3b3a528&&x.leave==0x3b3a538);
    CHECK(p.thunks&&p.enter==0x1a03f20&&p.leave==0x1943a30&&mod::vehicleload::lockThunkPins()[0].rva==p.enter);
    // The thunks are absent there by design (the import slots are used): their rows are refused on the Xbox build, never matched.
    for(const auto& row:mod::vehicleload::lockThunkPins()){
        const std::string why=mod::codepins::compare(img.sampler,row);
        CHECK(why.find("absent in this game build")!=std::string::npos);}
    CHECK(mod::vehicleload::lockThunkPins().size()==2&&mod::vehicleload::lockThunkPins()[1].rva==p.leave);
}
int main(){
    aiming();carriers();rides();loaded();full();broken();gone();notHis();xbox();
    if(failures){std::fprintf(stderr,"%u vehicleload oracle failures\n",failures);return 1;}
    std::puts("vehicleload tests passed");return 0;
}
