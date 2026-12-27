#include "passenger.h"
#include "collide.h"
#include "fakexbox.h"
#include <array>
#include <map>
#include <memory>
#include "gamelayout.h"
#include <cstring>
#include <set>
#include <vector>
#include <cmath>
#include <cstdio>
#include "../common/test_support.h"
using namespace mod::passenger;
static Look near(bool key=false){Look l;l.permitted=true;l.partnerInTruck=true;l.truck=0x7000;l.distance=2;l.key=key;return l;}
int main(){
    // Getting on: only with the key, next to the partner's truck, permitted, mover free.
    { Rider r;CHECK(r.tick(near())==Do::Nothing);
      Look far=near(true);far.distance=Reach+0.5;CHECK(r.tick(far)==Do::Nothing);
      Look walking=near(true);walking.partnerInTruck=false;CHECK(r.tick(walking)==Do::Nothing);
      Look busy=near(true);busy.permitted=false;CHECK(r.tick(busy)==Do::Nothing);
      Look held=near(true);held.mover=Held;CHECK(r.tick(held)==Do::Nothing);
      CHECK(r.tick(near(true))==Do::GetOn&&r.riding()&&r.truck()==0x7000); }
    // Getting off: the key, the partner out, the truck replaced, not permitted; the game letting go ends it quietly.
    { auto on=[]{Rider r;r.tick(near(true));return r;};
      { Rider r=on();Look l=near();l.mover=Held;CHECK(r.tick(l)==Do::Nothing);CHECK(r.tick(near(true))==Do::GetOff&&!r.riding()); }
      { Rider r=on();Look l=near();l.partnerInTruck=false;CHECK(r.tick(l)==Do::GetOff&&r.why()=="the partner got out"); }
      { Rider r=on();Look l=near();l.truck=0x8000;CHECK(r.tick(l)==Do::GetOff); }
      { Rider r=on();Look l=near();l.saveOff=true;CHECK(r.tick(l)==Do::GetOff&&r.why()=="the game is saving"&&!r.riding()); }   // the save guard asks
      { Rider r;Look l=near(true);l.saveBusy=true;CHECK(r.tick(l)==Do::Nothing&&!r.riding());l.saveBusy=false;CHECK(r.tick(l)==Do::GetOn); }   // no boarding while a save is busy
      { Rider r=on();Look l=near();l.truck=0;l.partnerInTruck=false;CHECK(r.tick(l)==Do::GetOff); }
      { Rider r=on();Look l=near();l.permitted=false;CHECK(r.tick(l)==Do::GetOff); }
      { Rider r=on();Look l=near();l.distance=50;l.mover=Held;CHECK(r.tick(l)==Do::Nothing&&r.riding()); }   // far from where he got on: still riding
      { Rider r=on();Look l=near();CHECK(r.tick(l)==Do::Nothing&&r.tick(l)==Do::Nothing&&r.riding());      // still blending on: not over
        l.mover=Held;r.tick(l);l.mover=Free;CHECK(r.tick(l)==Do::Nothing&&r.riding());CHECK(r.tick(l)==Do::Nothing&&!r.riding()&&r.why()=="the game let go"); }
      { Rider r=on();r.forget();CHECK(!r.riding()&&r.tick(near())==Do::Nothing); } }
    // Kept out of the truck: inside, out through the nearest side by the margin; outside, on the roof or below: nothing.
    { Transform t;t.position={100,200,10};t.rotation={0,-1,0, 1,0,0, 0,0,1};   // right = -y, forward = +x
      CHECK(!pushOut(t,{100,203,10}));CHECK(!pushOut(t,{105,200,10}));CHECK(!pushOut(t,{100,200,14}));CHECK(!pushOut(t,{100,200,8}));
      auto a=pushOut(t,{100,198.8,10.5});                                 // 1.2 m to the right (-y), near the side
      CHECK(a&&std::fabs((*a)[1]-(200-1.65))<1e-9&&std::fabs((*a)[0]-100)<1e-9&&std::fabs((*a)[2]-10.5)<1e-9);
      auto b=pushOut(t,{103.5,200.2,10});                                 // near the front: out along forward
      CHECK(b&&std::fabs((*b)[0]-(100+3.95))<1e-9&&std::fabs((*b)[1]-200.2)<1e-9);
      auto c=pushOut(t,{96.5,200.5,10});CHECK(c&&std::fabs((*c)[0]-(100-3.95))<1e-9);
      auto d=pushOut(t,{100,201.2,10});CHECK(d&&std::fabs((*d)[1]-(200+1.65))<1e-9); }
    {   // seats and boxes by vehicle kind (core VehicleKind: 1 bike, 2 truck, 3 car)
      auto truck=seat(2),bike=seat(1);
      CHECK(truck&&std::string(truck->helper)=="HLP_Enemy"&&truck->forward==0);
      CHECK(bike&&bike->place&&bike->forward<-0.9f&&bike->right==0&&!truck->place);   // held at a place behind the driver
      {Transform v;v.position={10,20,30};v.rotation={0,1,0, -1,0,0, 0,0,1};   // facing -x
       auto p=seatPlace(v,*bike);CHECK(std::fabs(p.position[0]-(10-double(bike->forward)))<1e-6&&std::fabs(p.position[1]-20)<1e-6&&std::fabs(p.position[2]-(30+double(bike->up)))<1e-6&&p.rotation==v.rotation);}
      {   // more riders than one: each takes the first free place, the last when all are taken; nobody is refused
        Transform v;v.position={100,200,30};v.rotation={0,1,0,-1,0,0,0,0,1};   // right is +y, forward is -x
        const auto t=seats(2,true),b=seats(1,true);
        CHECK(t.size()==1+2*RoofRows&&t[0].up==CabSeat.up&&b.size()==2&&seats(CartKind,true).size()==1&&seats(3,true).empty()&&seats(2).size()==1&&seats(1).size()==1);
        if(t.size()==1+2*RoofRows&&b.size()==2){   // the rest reads every place
        CHECK(t[1].up==3.09f&&t[2].up==3.09f&&t[3].up==2.94f&&t[6].up==2.75f);   // the roof's own height at each row
        std::vector<std::array<double,3>> on;CHECK(freeSeat(v,t,on)==0);
        for(size_t i=0;i<t.size();++i){CHECK(freeSeat(v,t,on)==i);on.push_back(seatPlace(v,t[i]).position);on.back()[0]+=0.2;}
        CHECK(freeSeat(v,t,on)==t.size()-1);
        on.erase(on.begin());CHECK(freeSeat(v,t,on)==0);                       // the cab is free again
        // Two got on at the same moment: the higher number moves to the next free place, the lower one stays.
        const auto first=seatPlace(v,t[1]).position,cab=seatPlace(v,t[0]).position;
        CHECK(settle(v,t,1,4,{{1,cab},{3,first}})==size_t(2)&&!settle(v,t,1,3,{{1,cab},{4,first}})&&!settle(v,t,1,4,{{1,cab}})&&!settle(v,t,9,4,{{3,first}}));
        CHECK(settle(v,t,0,2,{{1,cab},{3,first}})==size_t(2));
        {std::vector<Other> full;for(const auto& s:t)full.push_back({1,seatPlace(v,s).position});CHECK(!settle(v,t,t.size()-1,9,full));}
        CHECK(freeSeat(v,b,{seatPlace(v,b[0]).position})==1&&freeSeat(v,b,{{100,200,30}})==0&&freeSeat(v,seats(2),{v.position})==0);
        CHECK(!standing(2,0)&&standing(2,1)&&standing(CartKind,0)&&!standing(1,1)&&!standing(1,0));
        }
      }
      CHECK(!seat(0)&&!seat(3)&&!box(0)&&!box(3));
      {auto cart=seat(CartKind);CHECK(cart&&cart->place&&cart->up>0.5f&&cart->forward==0&&cart->right==0&&!box(CartKind));}   // standing on another player's carrier
      CHECK(box(2)&&box(1)&&box(1)->halfRight<box(2)->halfRight&&box(1)->halfForward<box(2)->halfForward);
      Transform t;t.position={100,200,10};t.rotation={1,0,0, 0,1,0, 0,0,1};
      CHECK(pushOut(t,{100.2,200.5,10.2},*box(1)));CHECK(!pushOut(t,{100.6,200.5,10.2},*box(1)));CHECK(pushOut(t,{100.6,200.5,10.2},*box(2)));
    }
    {   // Group play, getting on from above or below the seat: held within SeatStep, moved first up to SeatClimb, else refused.
      CHECK(board(144.5,144.5,true)==Board::Hold&&board(145.9,144.5,true)==Board::Hold&&board(143.1,144.5,false)==Board::Hold);
      CHECK(board(154.0,144.5,true)==Board::MoveFirst);                 // live: 9.5 m up on a roof
      CHECK(board(157.5,144.5,true)==Board::MoveFirst&&board(134.5,144.5,true)==Board::MoveFirst);   // 13 m up, 10 m below
      CHECK(board(154.0,144.5,false)==Board::Refuse);                   // no teleport: refused, not held up there
      CHECK(board(144.5+SeatClimb+1,144.5,true)==Board::Refuse&&board(144.5-SeatClimb-1,144.5,true)==Board::Refuse);   // a bridge, a cliff
      CHECK(board(std::nan(""),144.5,true)==Board::Refuse); }
    {   // Where he is put: beside the vehicle, at its height plus the lift, on his side, upright.
      Transform v;v.position={100,200,143.65};v.rotation={0,-1,0, 1,0,0, 0,0,1};   // right = -y, forward = +x
      Transform up;up.position={100.3,199.5,157.0};up.rotation={0,-1,0, 1,0,0, 0,0,1};   // held 13 m up, on the right
      auto t=beside(v,CartKind,up);
      CHECK(std::fabs(t.position[2]-(143.65+SetDownLift))<1e-9);         // the vehicle's height, not his
      CHECK(std::fabs(t.position[0]-100)<1e-9&&std::fabs(t.position[1]-(200-1.5))<1e-9);
      Transform left=up;left.position[1]=201;CHECK(std::fabs(beside(v,CartKind,left).position[1]-(200+1.5))<1e-9);
      auto truck=beside(v,2,up);CHECK(std::fabs(truck.position[1]-(200-box(2)->halfRight-SetDownOut))<1e-9);   // out of the truck's box
      CHECK(!pushOut(v,truck.position,*box(2)));
      Transform tilted=v;tilted.rotation={0,-0.8f,0.6f, 1,0,0, 0,-0.6f,0.8f};   // rolled on a slope
      auto u=beside(tilted,2,std::nullopt);CHECK(u.rotation[2]==0&&u.rotation[5]==0&&u.rotation[8]==1&&std::fabs(u.position[2]-(143.65+SetDownLift))<1e-9);
      CHECK(std::fabs(u.position[1]-(200-box(2)->halfRight-SetDownOut))<1e-6);   // no porter read: the vehicle's right
      // Moved first onto a place seat: the seat's place, upright; a helper seat (the truck): beside it.
      auto s=boardPlace(v,CartKind,*seat(CartKind),up);CHECK(std::fabs(s.position[2]-(143.65+0.85))<1e-6&&std::fabs(s.position[0]-100)<1e-9&&s.rotation[8]==1);
      auto h=boardPlace(v,2,*seat(2),up);CHECK(std::fabs(h.position[2]-(143.65+SetDownLift))<1e-9&&std::fabs(h.position[1]-(200-2.5))<1e-9); }
    {   // Set down after the ride: from the vehicle now, else its last known place (gone with an event or the fleet).
      Ridden r;Transform v;v.position={10,20,30};v.rotation={1,0,0, 0,1,0, 0,0,1};
      Transform rider;rider.position={10,20,42};rider.rotation=v.rotation;
      CHECK(!r.setDown(std::nullopt,rider));                              // never seen: nothing
      r.see(v,2);
      auto gone=r.setDown(std::nullopt,rider);CHECK(gone&&std::fabs(gone->position[2]-(30+SetDownLift))<1e-9&&std::fabs(gone->position[0]-(10+box(2)->halfRight+SetDownOut))<1e-9);
      Transform moved=v;moved.position={50,60,35};
      auto now=r.setDown(moved,rider);CHECK(now&&std::fabs(now->position[1]-60)<1e-9&&std::fabs(now->position[2]-36)<1e-9);
      r.clear();CHECK(!r.setDown(std::nullopt,rider)); }
    {   // rider_pose: the truck's rider in the cab's other seat (a place, where the driver's game shows him), the others as before.
      auto cab=seat(2,true);CHECK(cab&&cab->place&&std::fabs(cab->right-0.43f)<1e-6f&&std::fabs(cab->forward-0.82f)<1e-6f&&std::fabs(cab->up-1.94f)<1e-6f);
      CHECK(!seat(2,false)->place&&seat(1,true)->place&&seat(1,true)->forward==seat(1,false)->forward&&!seat(3,true));
      // The game's riding controls: the truck 1 (doors), the bike 0, a floating carrier 10; nothing for the car.
      CHECK(pose(2)&&pose(2)->vehicleType==1.0f&&pose(1)&&pose(1)->vehicleType==0.0f&&pose(CartKind)&&pose(CartKind)->vehicleType==10.0f&&!pose(3)&&!pose(0));
      CHECK(control::IsVehicle==0x19&&control::VehicleType==0x1b&&control::VehicleSeat==0x1c&&control::RewindNoInter==0x44&&control::ForceUpperReset==0x7d); }
    {   // Kept at the seat's height: three held ticks off by more than SeatDrift put him back, at most once every 2 s, five times.
      Height h;
      CHECK(h.tick(false,160,144,0)==Height::Do::Nothing&&h.tick(false,160,144,50)==Height::Do::Nothing&&h.tick(false,160,144,100)==Height::Do::Nothing);   // not held yet (blending in)
      CHECK(h.tick(true,144.5,144,150)==Height::Do::Nothing);           // within the drift
      CHECK(h.tick(true,153.5,144,200)==Height::Do::Nothing&&h.tick(true,153.5,144,250)==Height::Do::Nothing);
      CHECK(h.tick(true,153.5,144,300)==Height::Do::Reseat&&h.reseats()==1);   // live: held 9.5 m above the seat
      CHECK(h.tick(true,153.5,144,350)==Height::Do::Nothing&&h.tick(true,153.5,144,400)==Height::Do::Nothing&&h.tick(true,153.5,144,450)==Height::Do::Nothing);   // within 2 s: not again
      CHECK(h.tick(true,140,144,2400)==Height::Do::Reseat&&h.reseats()==2);   // still off after the gap (below it now): at once
      CHECK(h.tick(true,144,144,2550)==Height::Do::Nothing&&h.tick(true,150,144,2600)==Height::Do::Nothing);   // back in place: counted again from one
      Height g;unsigned reseat=0,gaveUp=0;for(uint64_t t=0;t<60000;t+=50){auto d=g.tick(true,150,144,t);if(d==Height::Do::Reseat)++reseat;if(d==Height::Do::GiveUp)++gaveUp;}
      CHECK(reseat==MaxReseats&&gaveUp==1);                              // five times a ride, then said once and left
      g.reset();CHECK(g.reseats()==0); }
    {   // Set down with a ground check: his side, the other side, behind, in front; the placement found ground or not.
      Transform v;v.position={100,200,143.65};v.rotation={0,-1,0, 1,0,0, 0,0,1};   // right = -y, forward = +x
      Transform up;up.position={100.3,199.5,157.0};up.rotation=v.rotation;
      auto ps=setDownPlaces(v,2,up);CHECK(ps.size()==4);
      CHECK(std::fabs(ps[0].position[1]-(200-2.5))<1e-9&&std::fabs(ps[1].position[1]-(200+2.5))<1e-9&&std::fabs(ps[1].position[0]-100)<1e-9);
      CHECK(std::fabs(ps[2].position[0]-(100-4.8))<1e-9&&std::fabs(ps[3].position[0]-(100+4.8))<1e-9&&std::fabs(ps[2].position[1]-200)<1e-9);   // behind and in front on its middle line
      for(auto& t:ps){CHECK(std::fabs(t.position[2]-(143.65+SetDownLift))<1e-9&&!pushOut(v,t.position,*box(2)));}
      CHECK(landed(ps[0],143.6,143.65)&&landed(ps[0],142.0,143.65)&&landed(ps[0],145.4,143.65));   // the ground within reach
      {   // An edge underfoot: that place last, the others in their turn; nothing known about the ground: the order stays.
          const double ex=ps[0].position[0],ey=ps[0].position[1];
          auto ledge=[&](double x,double y,double)->std::optional<double>{return std::hypot(x-(ex+0.6),y-ey)<0.5?141.0:143.6;};
          auto f=firmFirst(ps,ledge);CHECK(f.size()==4&&f[3].position==ps[0].position&&f[0].position==ps[1].position&&f[1].position==ps[2].position);
          auto hole=[&](double x,double y,double)->std::optional<double>{if(std::hypot(x-(ex+0.6),y-ey)<0.5)return std::nullopt;return 143.6;};
          CHECK(firmFirst(ps,hole)[3].position==ps[0].position);
          auto slope=[&](double x,double,double)->std::optional<double>{return 143.6+(x-ex)*0.4;};CHECK(firmFirst(ps,slope)[0].position==ps[0].position);
          CHECK(firmFirst(ps,[](double,double,double)->std::optional<double>{return std::nullopt;})[0].position==ps[0].position&&firmFirst(ps,{})[0].position==ps[0].position); }
      CHECK(!landed(ps[0],143.65+SetDownLift,143.65));                    // left where asked: nothing hit
      CHECK(!landed(ps[0],130.0,143.65)&&!landed(ps[0],146.0,143.65)&&!landed(ps[0],std::nan(""),143.65));   // a ledge far below, a roof
      auto last=lastResort(v,2,up);CHECK(std::fabs(last.position[2]-143.70)<1e-9&&std::fabs(last.position[1]-(200-2.5))<1e-9);
      Ridden r;r.see(v,2);CHECK(r.kind()==2&&r.vehicle(std::nullopt)&&r.vehicle(std::nullopt)->position==v.position); }
    {   // Driving into a vehicle with no collision: pushed out across the ground by the smallest move, the margin added.
      Transform other;other.position={0,0,10};other.rotation={1,0,0, 0,1,0, 0,0,1};   // a truck facing +y
      Transform own=other;own.position={2.5,0,10};                        // a truck beside it, overlapping 0.5 m across
      auto m=separate(own,*box(2),other,*box(2));CHECK(m&&std::fabs((*m)[0]-(0.5+0.15))<1e-9&&std::fabs((*m)[1])<1e-9);
      own.position={-2.0,1,10};m=separate(own,*box(2),other,*box(2));CHECK(m&&std::fabs((*m)[0]+(1.0+0.15))<1e-9);   // from the left: out to the left
      own.position={0.3,7.0,10};m=separate(own,*box(2),other,*box(2));CHECK(m&&std::fabs((*m)[1]-(0.6+0.15))<1e-9&&std::fabs((*m)[0])<1e-9);   // nose to tail
      own.position={3.5,0,10};CHECK(!separate(own,*box(2),other,*box(2)));  // apart
      own.position={2.5,0,15};CHECK(!separate(own,*box(2),other,*box(2)));  // above it (a bridge)
      own.position={0.5,0,10};CHECK(!separate(own,*box(2),other,*box(2)));  // deep inside (2.5 m): not pushed (made on top of it)
      own.position={1.2,0,10};CHECK(separate(own,*box(2),other,*box(2)));   // 1.8 m: pushed
      // Turned 90 degrees (a bike across the truck's nose): the rotated box counts.
      Transform bike;bike.position={0,4.0,10};bike.rotation={0,1,0, -1,0,0, 0,0,1};
      m=separate(bike,*box(1),other,*box(2));CHECK(m&&(*m)[1]>0&&std::fabs((*m)[1]-(3.8+0.45-4.0+0.15))<1e-9);
      bike.position={0,4.4,10};CHECK(!separate(bike,*box(1),other,*box(2))); }
    {   // the follow state is read only from a live mover: a stale mover is never read behind its first word
      namespace g=mod::game;constexpr uint64_t B=0x140000000,Porter=0x2000,Mover=0x3000;
      std::vector<unsigned char> mem(0x5000);std::set<uint64_t> touched;
      auto put=[&](uint64_t at,uint64_t v){std::memcpy(mem.data()+at,&v,8);};
      auto sampler=[&]{return mod::discovery::Sampler([&](uint64_t a,void* out,size_t n){touched.insert(a);
          if(a<Porter||n>mem.size()||a>mem.size()-n)return false;
          std::memcpy(out,mem.data()+a,n);return true;},B);};
      put(Porter+g::Entity::Mover,Mover);put(Mover,B+g::DSPlayerMover::Vtable);mem[Mover+0x720]=5;
      { auto s=sampler();auto v=moverState(s,Porter);CHECK(v&&*v==5);CHECK(!moverState(s,0)); }
      { touched.clear();put(Mover,0x7ff600001234ull);auto s=sampler();CHECK(!moverState(s,Porter));CHECK(!touched.count(Mover+0x720)); }   // freed and reused: another word first
      { touched.clear();put(Mover,0);auto s=sampler();CHECK(!moverState(s,Porter));CHECK(!touched.count(Mover+0x720)); }
      { put(Mover,B+g::DSPlayerMover::Vtable);put(Porter+g::Entity::Mover,0xdead000000000000ull);touched.clear();auto s=sampler();CHECK(!moverState(s,Porter));CHECK(touched.size()==1); }   // not a user address: nothing behind it read
      { put(Porter+g::Entity::Mover,0x9000);touched.clear();auto s=sampler();CHECK(!moverState(s,Porter)&&!touched.count(0x9000+0x720)); } }   // unreadable
    {
      uint64_t current=20;
      unsigned disabled=0,enabled=0;
      CapsuleApi api;
      api.find=[&](uint64_t porter){return porter==10?current:uint64_t(0);};
      api.disable=[&](uint64_t component){CHECK(component==current);++disabled;};
      api.enable=[&](uint64_t component){CHECK(component==current);++enabled;};
      CapsuleHold held;
      CHECK(!held.acquire(11,api));
      CHECK(held.acquire(10,api)&&!held.acquire(10,api)&&disabled==1);
      CHECK(held.release(10,api)&&!held.release(10,api)&&enabled==1);
      CHECK(held.acquire(10,api));
      current=21;
      CHECK(!held.heldBy(10,api)&&!held.release(10,api)&&enabled==1);
      CHECK(held.acquire(10,api));
      CHECK(!held.release(11,api)&&enabled==1);
    }
    {   // the pack in a truck's cab: hidden with the game's own bits, kept hidden, and only the mod's bits given back
      CHECK(packHidden(::ds::Truck,true)&&!packHidden(::ds::Truck,false)&&!packHidden(::ds::Motorbike,true)&&!packHidden(CartKind,true));
      uint64_t current=20;uint8_t flags=0x44;bool readable=true;unsigned writes=0;
      PackApi api;
      api.find=[&](uint64_t porter){return porter==10?current:uint64_t(0);};
      api.flags=[&](uint64_t i)->std::optional<uint8_t>{CHECK(i==current);if(!readable)return std::nullopt;return flags;};
      api.set=[&](uint64_t i,uint8_t bits,bool on){CHECK(i==current&&!(bits&~3));++writes;flags=uint8_t(on?flags|bits:flags&~bits);};
      PackHold held;
      CHECK(!held.hold(10,PackApi{})&&!held.release(10,api)&&!held.hold(11,api)&&!writes);
      readable=false;CHECK(!held.hold(10,api)&&!held.release(10,api)&&!writes);readable=true;
      CHECK(held.hold(10,api)&&flags==0x47&&!held.hold(10,api)&&writes==1);
      flags=0x44;CHECK(!held.hold(10,api)&&flags==0x47&&writes==2);          // the game cleared them: set again
      CHECK(held.release(10,api)&&flags==0x44&&!held.release(10,api)&&writes==3);
      flags=0x45;CHECK(held.hold(10,api)&&flags==0x47&&held.release(10,api)&&flags==0x45);   // the game hid the pack itself: its bit stays
      flags=0x47;writes=0;CHECK(!held.hold(10,api)&&!held.release(10,api)&&flags==0x47&&!writes);
      flags=0x44;CHECK(held.hold(10,api));current=21;flags=0x47;writes=0;
      CHECK(!held.release(10,api)&&!writes&&flags==0x47);                     // another inventory (a load): not written
      flags=0x44;CHECK(held.hold(10,api));current=22;flags=0x44;CHECK(held.hold(10,api)&&held.release(10,api)&&flags==0x44);
    }
    {   // a seated rider's own states: held off every tick, the pose entered again when he walked, and only the mod's changes given back
      uint64_t current=20;std::array<uint32_t,8> w{};bool readable=true,walking=true;unsigned writes=0;
      auto is=[&](unsigned f){return (w[f>>5]>>(f&31)&1)!=0;};
      auto put=[&](unsigned f,bool on){if(on)w[f>>5]|=1u<<(f&31);else w[f>>5]&=~(1u<<(f&31));};
      StillApi api;
      api.find=[&](uint64_t porter){return porter==10?current:uint64_t(0);};
      api.flag=[&](uint64_t k,unsigned f)->std::optional<bool>{CHECK(k==current);if(!readable)return std::nullopt;return is(f);};
      api.set=[&](uint64_t k,unsigned f,bool on){CHECK(k==current&&(f==NoFall||f==NoRest||f==Walking));++writes;put(f,on);};
      api.walks=[&](uint64_t){return walking;};
      float legs=0.8f;
      api.legs=[&](uint64_t k)->std::optional<float>{CHECK(k==current);return legs;};
      api.setLegs=[&](uint64_t k,float v){CHECK(k==current);++writes;legs=v;};
      put(Walking,true);put(40,true);
      StillHold held;
      CHECK(!held.hold(10,StillApi{})&&!held.release(10,api)&&!held.hold(11,api)&&!writes);
      readable=false;CHECK(!held.hold(10,api)&&!held.release(10,api)&&!writes);readable=true;
      CHECK(held.hold(10,api)&&is(NoFall)&&is(NoRest)&&!is(Walking)&&is(40)&&legs==0&&writes==4&&!held.hold(10,api)&&writes==4);
      legs=0.8f;CHECK(!held.hold(10,api)&&legs==0);                          // another state set it again
      put(NoFall,false);CHECK(!held.hold(10,api)&&is(NoFall));                // another state's end cleared it
      put(Walking,true);CHECK(held.hold(10,api)&&!is(Walking));               // the walking state started again: the pose again
      CHECK(held.release(10,api)&&!is(NoFall)&&!is(NoRest)&&is(Walking)&&is(40)&&legs==0.8f&&!held.release(10,api));
      walking=false;CHECK(held.hold(10,api)&&held.release(10,api)&&!is(Walking)&&!is(NoFall));walking=true;   // another state runs: not left on
      put(NoFall,true);put(NoRest,true);put(Walking,false);legs=0;writes=0;    // the game set them itself: they stay
      CHECK(held.hold(10,api)&&!held.release(10,api)&&is(NoFall)&&is(NoRest)&&!is(Walking)&&legs==0&&!writes);
      put(NoFall,false);CHECK(held.hold(10,api));current=21;writes=0;
      CHECK(!held.release(10,api)&&!writes);                                  // another porter's component (a load): not written
    }
    {   // his player builds from the air: he is kept from sitting down, and only this hold's own change is given back
      uint64_t current=20;bool on=false,readable=true;unsigned writes=0;StillApi api;
      api.find=[&](uint64_t porter){return porter==10?current:uint64_t(0);};
      api.flag=[&](uint64_t k,unsigned f)->std::optional<bool>{CHECK(k==current&&f==NoRest);if(!readable)return std::nullopt;return on;};
      api.set=[&](uint64_t k,unsigned f,bool to){CHECK(k==current&&f==NoRest);++writes;on=to;};
      AwakeHold a;
      CHECK(!a.hold(10,StillApi{})&&!a.release(10,api)&&!a.hold(11,api)&&!writes);
      readable=false;CHECK(!a.hold(10,api)&&!writes);readable=true;
      CHECK(a.hold(10,api)&&on&&writes==1&&!a.hold(10,api)&&writes==1);
      on=false;CHECK(!a.hold(10,api)&&on&&writes==2);                         // the end of another state cleared it
      CHECK(a.release(10,api)&&!on&&!a.release(10,api)&&writes==3);
      on=true;CHECK(!a.hold(10,api)&&!a.release(10,api)&&on&&writes==3);       // the game's own: it stays
      on=false;CHECK(a.hold(10,api));current=21;on=true;writes=0;CHECK(!a.release(10,api)&&!writes&&on);
    }
    {   // the key while he rests: he gets up the game's own way first, then it counts
      std::optional<uint8_t> part;std::vector<int> asked;StillApi api;
      api.rests=[&](uint64_t){return part;};api.restTo=[&](uint64_t,uint8_t p){asked.push_back(p);return true;};
      Rise r;using Say=Rise::Say;
      CHECK(r.tick(true,10,api,0)&&!r.tick(false,10,api,0)&&r.say()==Say::Nothing&&asked.empty());   // on his feet: at once
      part=RestSits;CHECK(!r.tick(false,10,api,0)&&!r.rising()&&asked.empty());                      // no key: his rest is his own
      part=RestSleeps;CHECK(!r.tick(true,10,api,1000)&&r.say()==Say::Started&&r.rising()&&asked==std::vector<int>{RestSits});
      part=uint8_t(3);CHECK(!r.tick(false,10,api,1100)&&r.say()==Say::Nothing&&asked.size()==1);     // on the way: left alone
      part=RestSits;CHECK(!r.tick(true,10,api,1200)&&asked==(std::vector<int>{RestSits,RestStands}));
      part=RestStands;CHECK(!r.tick(false,10,api,5000)&&asked.size()==2);
      part.reset();CHECK(r.tick(false,10,api,5800)&&r.say()==Say::Up&&!r.rising()&&!r.tick(false,10,api,5900)&&r.say()==Say::Nothing);
      part=RestStands;CHECK(!r.tick(true,10,api,10000)&&!r.tick(false,10,api,10000+RiseMs-1)&&!r.tick(false,10,api,10000+RiseMs)&&r.say()==Say::GaveUp&&!r.rising());
      asked.clear();part=RestNods;CHECK(!r.tick(true,10,api,40000)&&r.say()==Say::Started&&asked==std::vector<int>{RestSits});   // asleep over his shoulders: the same way
      part.reset();CHECK(r.tick(false,10,api,41000)&&r.say()==Say::Up);part=RestStands;
      CHECK(!r.tick(true,10,api,50000)&&!r.tick(false,11,api,50001)&&!r.rising());                    // another porter (a load): dropped
      CHECK(r.tick(true,10,StillApi{},0));                                                           // not readable: as before
    }
    {   // other players' bodies: not solid while they are in a vehicle, and only what this switched is switched back
      std::map<uint64_t,bool> world{{1,true},{2,true},{3,false}};unsigned writes=0;bool readable=true;
      SolidApi api;
      api.solid=[&](uint64_t e)->std::optional<bool>{CHECK(world.count(e));if(!readable)return std::nullopt;return world[e];};
      api.set=[&](uint64_t e,bool on){++writes;world[e]=on;};
      RiderBodies r;
      CHECK(!r.tick({{1,true}},SolidApi{})&&r.off()==0);
      readable=false;CHECK(!r.tick({{1,true}},api)&&!writes);readable=true;
      CHECK(r.tick({{1,true},{2,false},{3,false},{0,true}},api)==1&&!world[1]&&world[2]&&!world[3]&&r.off()==1&&writes==1);
      CHECK(!r.tick({{1,true},{2,false},{3,false}},api)&&writes==1);
      world[1]=true;CHECK(r.tick({{1,true}},api)==1&&!world[1]);              // solid again (its model was made again): off again
      CHECK(r.tick({{1,false},{3,false}},api)==1&&world[1]&&!world[3]&&r.off()==0);
      CHECK(!r.tick({{3,true}},api)&&!r.tick({{3,false}},api)&&!world[3]);    // a character body was never solid
      CHECK(r.tick({{2,true}},api)==1&&!r.tick({},api)&&r.off()==0);          // gone: forgotten, never written again
      world={{1,true},{11,true},{12,false},{13,true},{2,true},{21,true}};     // the pieces worn on each body go with it
      std::map<uint64_t,std::vector<uint64_t>> worn{{1,{11,12,0}},{2,{21}}};
      api.pieces=[&](uint64_t e){return worn[e];};
      CHECK(r.tick({{1,true},{2,false}},api)==2&&!world[1]&&!world[11]&&!world[12]&&world[2]&&world[21]);
      worn[1].push_back(13);CHECK(r.tick({{1,true},{2,false}},api)==1&&!world[13]);   // put on during the ride
      CHECK(r.tick({{1,false},{2,false}},api)==3&&world[1]&&world[11]&&!world[12]&&world[13]&&r.off()==0);
    }
    {   // each part of the Xbox app's build is checked against its own pins, never another part's
        for(Part part:{Part::Pack,Part::Still,Part::Solid})CHECK(pins("xbox",part).front().rva==pins("",part).front().rva&&pins("xbox",part).size()==pins("",part).size());
    }
    {   // the Xbox app's build has its own places for them: the pinned layout is refused there, its own bytes pass, one other byte does not
        for(Part part:{Part::Pack,Part::Still}){
            auto img=std::make_unique<mod::fakexbox::Image>();img->put(pins("",part));
            CHECK(!mod::codepins::check(img->sampler,pins("xbox",part)).empty()&&!differs(img->sampler,"xbox",part).empty());
            auto own=std::make_unique<mod::fakexbox::Image>();CHECK(!xboxOnly(part).empty());
            for(const auto& p:xboxOnly(part))own->bytes(p.at.rva,p.bytes);
            CHECK(differs(own->sampler,"xbox",part).empty());
            for(const auto& p:xboxOnly(part)){own->mem[p.at.rva+p.bytes.size()-1]^=1;CHECK(!differs(own->sampler,"xbox",part).empty());own->bytes(p.at.rva,p.bytes);}
            auto steam=std::make_unique<mod::fakexbox::Image>();steam->put(pins("",part));
            CHECK(differs(steam->sampler,"",part)==mod::codepins::check(steam->sampler,pins("",part)));}
        for(Part part:{Part::Mover,Part::Setters,Part::Capsule,Part::Solid,Part::Along})CHECK(xboxOnly(part).empty());
    }
    {   // the Xbox app's build: its own tables pass on an image laid out so; the pinned tables do not, nor its tables on the pinned layout
        using mod::fakexbox::Image;
        for(Part part:{Part::Mover,Part::Setters,Part::Capsule,Part::Along}){
            auto img=std::make_unique<Image>();img->put(pins("xbox",part));
            if(part==Part::Capsule){img->ripAt(mod::collide::DisableInlineAt,9,1,5,mod::collide::AddRemoveWorld);
                img->ripAt(mod::collide::EnableInlineAt,0x1e,1,5,mod::collide::AddRemoveWorld);}
            const auto why=mod::codepins::check(img->sampler,pins("xbox",part));
            if(!why.empty())std::fprintf(stderr,"xbox passenger: %s\n",why.c_str());
            CHECK(why.empty());
            if(part!=Part::Setters&&part!=Part::Along){auto bad=std::make_unique<Image>();bad->put(pins("",part));CHECK(!mod::codepins::check(bad->sampler,pins("xbox",part)).empty());}
        }
        // taken along: one table for both builds, and one other byte in either setter is refused
        CHECK(pins("xbox",Part::Along).size()==2&&&pins("xbox",Part::Along)==&pins("",Part::Along));
        for(const auto& p:pins("",Part::Along)){auto bad=std::make_unique<Image>();bad->put(pins("",Part::Along));bad->mem[bad->build(p.rva)+3]^=1;CHECK(!mod::codepins::check(bad->sampler,pins("xbox",Part::Along)).empty());}
        // no Disable or Enable of its own, no mover-direct fixed hold or let go: their callers instead
        for(const auto& p:pins("xbox",Part::Capsule))CHECK(p.rva!=mod::collide::Disable&&p.rva!=mod::collide::Enable);
        for(const auto& p:pins("xbox",Part::Mover))CHECK(p.rva!=FixedHold&&p.rva!=LetGo);
        CHECK(pins("xbox",Part::Mover).size()==pins("",Part::Mover).size());
        // the pinned table names the four pins that build has no function for (no bytes there): the checker and the reader see the same
        size_t none=0;for(const auto part:{Part::Mover,Part::Setters,Part::Capsule})for(const auto& p:pins("",part))for(const auto& b:p.builds)none+=std::string(b.build)=="xbox"&&b.bytes.empty();
        CHECK(none==4);
    }
    if(failures){std::fprintf(stderr,"passenger oracle: %d failures\n",failures);return 1;}
    std::puts("passenger ok");return 0;
}
