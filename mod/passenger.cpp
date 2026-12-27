#include "passenger.h"
#include "charbody.h"
#include "image.h"
#include "collide.h"
#include "gamelayout.h"
#include "codepins.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <vector>
namespace mod::passenger {
Do Rider::tick(const Look& l){
    if(!truck_){
#ifndef MUTANT_PASSENGER_FAR
        if(l.key&&l.permitted&&!l.saveBusy&&l.partnerInTruck&&l.truck&&l.distance<=Reach&&l.mover==Free){truck_=l.truck;heldSeen_=false;freeLooks_=0;return Do::GetOn;}
#else
        if(l.key&&l.permitted&&!l.saveBusy&&l.partnerInTruck&&l.truck){truck_=l.truck;heldSeen_=false;freeLooks_=0;return Do::GetOn;}
#endif
        return Do::Nothing;
    }
    auto off=[&](const char* why){why_=why;truck_=0;heldSeen_=false;return Do::GetOff;};
    if(l.key)return off("the passenger key");
#ifndef MUTANT_PASSENGER_SAVE_OFF
    if(l.saveOff)return off("the game is saving");
#endif
    if(!l.permitted)return off("not permitted here now (game event, link, on a vehicle)");
#ifndef MUTANT_PASSENGER_STAY
    if(!l.partnerInTruck)return off("the partner got out");
    if(l.truck!=truck_)return off("the truck went");
#endif
    // The game can end the hold by itself (a fall, a hit): once it was held, two free looks in a row mean it is over.
    if(l.mover==Held)heldSeen_=true;
    if(heldSeen_&&l.mover==Free){if(++freeLooks_>=2){truck_=0;heldSeen_=false;why_="the game let go";return Do::Nothing;}}
    else freeLooks_=0;
    return Do::Nothing;
}
std::optional<Seat> seat(uint8_t kind,bool seated){
#ifndef MUTANT_PASSENGER_CAB
    if(kind==ds::Truck&&seated)return CabSeat;
#else
    (void)seated;
#endif
    if(kind==ds::Truck)return Seat{"HLP_Enemy",0,0,0};
#ifndef MUTANT_PASSENGER_BIKE
    if(kind==ds::Motorbike)return Seat{"",0,float(-(BikeDriverBehind+BikeBehind)),0.1f,true};
#endif
#ifndef MUTANT_PASSENGER_CART
    if(kind==CartKind)return Seat{"",0,0,0.85f,true};
#endif
    return std::nullopt;
}
std::vector<Seat> seats(uint8_t kind,bool seated){
    std::vector<Seat> out;const auto first=seat(kind,seated);if(!first)return out;
    out.push_back(*first);
    if(!seated)return out;
#ifndef MUTANT_PASSENGER_ONE_PLACE
    if(kind==ds::Truck)for(unsigned row=0;row<RoofRows;++row)for(float side:{RoofSide,-RoofSide})
#ifndef MUTANT_PASSENGER_ROOF_FLAT
        out.push_back({"",side,RoofFirst-float(row)*RoofStep,RoofUp[row],true});
#else
        out.push_back({"",side,RoofFirst-float(row)*RoofStep,RoofUp[0],true});
#endif
    if(kind==ds::Motorbike){auto s=*first;s.forward-=BikeThirdBehind;out.push_back(s);}
#endif
    return out;
}
size_t freeSeat(const Transform& vehicle,const std::vector<Seat>& places,const std::vector<std::array<double,3>>& others){
    for(size_t i=0;i<places.size();++i){
        if(!places[i].place)return i;   // held on a helper: its place is the game's
        const auto at=seatPlace(vehicle,places[i]).position;bool taken=false;
#ifndef MUTANT_PASSENGER_SEAT_SHARED
        for(const auto& o:others)taken=taken||std::hypot(std::hypot(o[0]-at[0],o[1]-at[1]),o[2]-at[2])<SeatTaken;
#endif
        if(!taken)return i;
    }
    return places.empty()?0:places.size()-1;
}
std::optional<size_t> settle(const Transform& vehicle,const std::vector<Seat>& places,size_t place,uint64_t me,const std::vector<Other>& others){
    if(place>=places.size()||!places[place].place)return std::nullopt;
    const auto at=seatPlace(vehicle,places[place]).position;bool shared=false;std::vector<std::array<double,3>> all;
    for(const auto& o:others){all.push_back(o.at);
#ifndef MUTANT_PASSENGER_BOTH_MOVE
        if(o.player>me)continue;
#endif
        shared=shared||std::hypot(std::hypot(o.at[0]-at[0],o.at[1]-at[1]),o.at[2]-at[2])<SeatTaken;}
    if(!shared)return std::nullopt;
    const size_t next=freeSeat(vehicle,places,all);
    if(next==place)return std::nullopt;   // every place is taken
    return next;
}
bool standing(uint8_t kind,size_t place){
#ifndef MUTANT_PASSENGER_TOP_SITS
    return kind==CartKind||(kind==ds::Truck&&place>0);
#else
    (void)place;return kind==CartKind;
#endif
}
std::optional<Pose> pose(uint8_t kind){
#ifndef MUTANT_PASSENGER_POSE
    if(kind==ds::Truck)return Pose{1.0f};       // a truck with doors (0x2774483: vtable +0x120 true selects 1.0)
#else
    if(kind==ds::Truck)return Pose{0.0f};
#endif
    if(kind==ds::Motorbike)return Pose{0.0f};       // the motorbike (kind 3 in the game: the zero branch at 0x2774418)
    if(kind==CartKind)return Pose{10.0f};   // riding a floating carrier (0x2779931: the constant 10.0)
    return std::nullopt;
}
Height::Do Height::tick(bool held,double porter,double seatZ,uint64_t now){
    if(!held||!std::isfinite(porter)||!std::isfinite(seatZ)){over_=0;return Do::Nothing;}
#ifndef MUTANT_PASSENGER_DRIFT
    if(std::fabs(porter-seatZ)<=SeatDrift){over_=0;return Do::Nothing;}
#else
    if(porter-seatZ>=-SeatDrift){over_=0;return Do::Nothing;}   // the mutant: only a rider below the seat is put back
#endif
    if(++over_<DriftTicks||gaveUp_)return Do::Nothing;
    if(reseats_>=MaxReseats){gaveUp_=true;return Do::GiveUp;}
#ifndef MUTANT_PASSENGER_RESEAT_GAP
    if(last_&&now<last_+ReseatGapMs)return Do::Nothing;
#endif
    ++reseats_;last_=now?now:1;over_=0;return Do::Reseat;
}
Transform seatPlace(const Transform& v,const Seat& s){
    Transform t=v;
    for(int k=0;k<3;++k)t.position[size_t(k)]+=double(s.right)*v.rotation[size_t(k)]+double(s.forward)*v.rotation[size_t(3+k)]+double(s.up)*v.rotation[size_t(6+k)];
    return t;
}
std::optional<Box> box(uint8_t kind){
    if(kind==ds::Truck)return Box{};
    if(kind==ds::Motorbike)return Box{0.45,1.25,1.5,0.15};
    return std::nullopt;
}
std::optional<std::array<double,3>> pushOut(const Transform& t,const std::array<double,3>& p,const Box& b){
    double d[3]={p[0]-t.position[0],p[1]-t.position[1],p[2]-t.position[2]};
    auto along=[&](int row){return d[0]*t.rotation[size_t(3*row)]+d[1]*t.rotation[size_t(3*row+1)]+d[2]*t.rotation[size_t(3*row+2)];};
    double r=along(0),f=along(1),u=along(2);
#ifndef MUTANT_PASSENGER_TALL
    if(u<-0.5||u>b.height)return std::nullopt;                         // above the roof or below the ground: not inside
#endif
    if(std::fabs(r)>=b.halfRight||std::fabs(f)>=b.halfForward)return std::nullopt;
    // Out through the nearest side.
    double outR=b.halfRight-std::fabs(r),outF=b.halfForward-std::fabs(f);
    double moveR=0,moveF=0;
    if(outR<=outF)moveR=(r>=0?1:-1)*(outR+b.margin);else moveF=(f>=0?1:-1)*(outF+b.margin);
    std::array<double,3> out=p;
    for(int k=0;k<3;++k)out[size_t(k)]+=moveR*t.rotation[size_t(k)]+moveF*t.rotation[size_t(3+k)];
    return out;
}
Board board(double porter,double seat,bool canMove){
    const double gap=std::fabs(porter-seat);
    if(!std::isfinite(gap))return Board::Refuse;
#ifndef MUTANT_PASSENGER_HIGH
    if(gap<=SeatStep)return Board::Hold;
#else
    return Board::Hold;
#endif
#ifndef MUTANT_PASSENGER_CLIMB
    if(gap>SeatClimb)return Board::Refuse;
#endif
    return canMove?Board::MoveFirst:Board::Refuse;
}
namespace {
// Upright rows (right, forward, up) facing along `from`'s forward flattened; `fallback` when that is vertical.
std::array<float,9> upright(const std::array<float,9>& from,const std::array<float,9>& fallback){
    for(auto* r:{&from,&fallback}){
        double fx=(*r)[3],fy=(*r)[4],n=std::hypot(fx,fy);
        if(n>1e-3){fx/=n;fy/=n;return {float(fy),float(-fx),0, float(fx),float(fy),0, 0,0,1};}
    }
    return {1,0,0, 0,1,0, 0,0,1};
}
}
Transform beside(const Transform& v,uint8_t kind,const std::optional<Transform>& porter){
    // The vehicle's right axis across the ground, and the side the porter is on (its right when he is not read).
    double rx=v.rotation[0],ry=v.rotation[1],n=std::hypot(rx,ry);
    if(n<1e-3){rx=1;ry=0;}else{rx/=n;ry/=n;}
    double side=1;
    if(porter){const double along=(porter->position[0]-v.position[0])*rx+(porter->position[1]-v.position[1])*ry;if(along<0)side=-1;}
    const auto b=box(kind);const double out=(b?b->halfRight:0.5)+SetDownOut;
    Transform t;
    t.position={v.position[0]+side*rx*out,v.position[1]+side*ry*out,v.position[2]+SetDownLift};
#ifdef MUTANT_PASSENGER_DROP
    if(porter)t.position[2]=porter->position[2]+SetDownLift;   // the old set-down: at his own height
#endif
    t.rotation=upright(porter?porter->rotation:v.rotation,v.rotation);
    return t;
}
Transform boardPlace(const Transform& v,uint8_t kind,const Seat& s,const std::optional<Transform>& porter){
    if(!s.place)return beside(v,kind,porter);
    Transform t=seatPlace(v,s);t.rotation=upright(v.rotation,v.rotation);
    return t;
}
std::vector<Transform> setDownPlaces(const Transform& v,uint8_t kind,const std::optional<Transform>& porter){
    std::vector<Transform> out{beside(v,kind,porter)};
#ifndef MUTANT_PASSENGER_ONE_SIDE
    // The other side: the same place mirrored through the vehicle's middle, across the ground.
    Transform other=out[0];for(int k=0;k<2;++k)other.position[size_t(k)]=2*v.position[size_t(k)]-out[0].position[size_t(k)];
    out.push_back(other);
    // Behind and in front, out of the box along the vehicle's forward across the ground.
    double fx=v.rotation[3],fy=v.rotation[4],n=std::hypot(fx,fy);
    if(n>1e-3){fx/=n;fy/=n;const auto b=box(kind);const double reach=(b?b->halfForward:0.5)+SetDownOut;
        for(double sign:{-1.0,1.0}){Transform t=out[0];t.position[0]=v.position[0]+sign*fx*reach;t.position[1]=v.position[1]+sign*fy*reach;out.push_back(t);}}
#endif
    return out;
}
std::vector<Transform> firmFirst(std::vector<Transform> places,const std::function<std::optional<double>(double,double,double)>& groundAt){
    if(!groundAt)return places;
#ifndef MUTANT_PASSENGER_EDGE
    std::stable_partition(places.begin(),places.end(),[&](const Transform& t){
        const auto here=groundAt(t.position[0],t.position[1],t.position[2]);
        if(!here)return true;
        for(int k=0;k<8;++k){const double a=k*0.78539816339744831;
            const auto z=groundAt(t.position[0]+FootRadius*std::cos(a),t.position[1]+FootRadius*std::sin(a),t.position[2]);
            if(!z||std::fabs(*z-*here)>FootStep)return false;}
        return true;});
#endif
    return places;
}
bool landed(const Transform& asked,double read,double vehicleZ){
    if(!std::isfinite(read))return false;
#ifndef MUTANT_PASSENGER_LANDED
    if(std::fabs(read-asked.position[2])<=NoHit)return false;          // the placement hit nothing: left where asked
#endif
    return read>=vehicleZ-GroundBelow&&read<=vehicleZ+GroundAbove;
}
Transform lastResort(const Transform& v,uint8_t kind,const std::optional<Transform>& porter){
    Transform t=beside(v,kind,porter);t.position[2]=v.position[2]+0.05;return t;
}
std::optional<std::array<double,2>> separate(const Transform& a,const Box& ab,const Transform& b,const Box& bb){
    if(std::fabs(a.position[2]-b.position[2])>std::max(ab.height,bb.height))return std::nullopt;
    // Each box across the ground: its middle, its right and forward axes (flattened, normalised) and half sizes.
    struct Flat { double c[2],r[2],f[2],hr,hf; };
    auto flat=[](const Transform& t,const Box& x){Flat o{{t.position[0],t.position[1]},{t.rotation[0],t.rotation[1]},{t.rotation[3],t.rotation[4]},x.halfRight,x.halfForward};
        for(double* v:{o.r,o.f}){double n=std::hypot(v[0],v[1]);if(n<1e-6){v[0]=v==o.r?1:0;v[1]=v==o.r?0:1;}else{v[0]/=n;v[1]/=n;}}return o;};
    const Flat A=flat(a,ab),B=flat(b,bb);
    const double d[2]={A.c[0]-B.c[0],A.c[1]-B.c[1]};
    double best=1e18;std::array<double,2> axis{};
    for(const double* ax:{A.r,A.f,B.r,B.f}){
        auto reach=[&](const Flat& x){return x.hr*std::fabs(x.r[0]*ax[0]+x.r[1]*ax[1])+x.hf*std::fabs(x.f[0]*ax[0]+x.f[1]*ax[1]);};
        const double gap=d[0]*ax[0]+d[1]*ax[1],overlap=reach(A)+reach(B)-std::fabs(gap);
        if(overlap<=0)return std::nullopt;                              // a separating axis: apart
        if(overlap<best){best=overlap;const double sign=gap>=0?1:-1;axis={sign*ax[0],sign*ax[1]};}
    }
#ifndef MUTANT_PASSENGER_DEEP
    if(best>MaxPush)return std::nullopt;
#endif
    const double move=best+std::max(ab.margin,bb.margin);
#ifndef MUTANT_PASSENGER_INWARD
    return std::array<double,2>{axis[0]*move,axis[1]*move};
#else
    return std::array<double,2>{-axis[0]*move,-axis[1]*move};
#endif
}
std::optional<Transform> Ridden::setDown(const std::optional<Transform>& now,const std::optional<Transform>& porter) const {
    if(now)return beside(*now,kind_,porter);
#ifndef MUTANT_PASSENGER_FORGET
    if(at_)return beside(*at_,kind_,porter);
#endif
    return std::nullopt;
}
std::optional<uint8_t> moverState(const discovery::Sampler& s,uint64_t porter){
    uint64_t m=0,v=0;uint8_t st=0;
    if(!porter||!s.read(porter+game::Entity::Mover,&m,8)||!m||m>=0x0000800000000000ull||m%8)return std::nullopt;
#ifndef MUTANT_PASSENGER_MOVER_STALE
    if(!s.read(m,&v,8)||v!=s.base+game::DSPlayerMover::Vtable)return std::nullopt;
#else
    (void)v;
#endif
    if(!s.read(m+0x720,&st,1))return std::nullopt;
    return st;
}
bool packHidden(uint8_t kind,bool seated){
#ifndef MUTANT_PASSENGER_PACK_ANY_RIDE
    return seated&&kind==ds::Truck;
#else
    (void)kind;return seated;
#endif
}
bool PackHold::hold(uint64_t porter,const PackApi& api){
    if(!api.find||!api.flags||!api.set)return false;
    const auto inventory=api.find(porter);
    if(!inventory)return false;
    if(porter!=porter_||inventory!=inventory_)forget();
    const auto flags=api.flags(inventory);
    if(!flags)return false;
    const uint8_t missing=uint8_t((HidePack|HideSpareShoes)&~*flags);
    const bool first=!inventory_;
    porter_=porter;inventory_=inventory;
    if(!missing)return false;
#ifdef MUTANT_PASSENGER_PACK_ONCE
    if(!first)return false;
#endif
    bits_|=missing;api.set(inventory,missing,true);
    return first;
}
bool PackHold::release(uint64_t porter,const PackApi& api){
    const auto inventory=inventory_;
#ifndef MUTANT_PASSENGER_PACK_GAMES_BITS
    const uint8_t bits=bits_;
#else
    const uint8_t bits=inventory?HidePack|HideSpareShoes:0;
#endif
#ifndef MUTANT_PASSENGER_PACK_STALE
    const bool same=inventory&&porter==porter_&&api.find&&api.find(porter)==inventory;
#else
    const bool same=inventory!=0;
#endif
    forget();
    if(!same||!bits||!api.set)return false;
    api.set(inventory,bits,false);
    return true;
}
bool Rise::tick(bool key,uint64_t porter,const StillApi& api,uint64_t now){
    say_=Say::Nothing;
#ifdef MUTANT_PASSENGER_RISE_NEVER
    return key;
#endif
    if(!porter||!api.rests||!api.restTo||(porter_&&porter!=porter_)){forget();return key;}
    const auto part=api.rests(porter);
    if(!rising()){
        if(!key||!part)return key;
        porter_=porter;until_=now+RiseMs;say_=Say::Started;
    }
    if(!part){forget();say_=Say::Up;return true;}
#ifndef MUTANT_PASSENGER_RISE_FOREVER
    if(now>=until_){forget();say_=Say::GaveUp;return false;}
#endif
    if(*part==RestSits)api.restTo(porter,RestStands);
#ifndef MUTANT_PASSENGER_RISE_ASLEEP
    if(*part==RestSleeps)api.restTo(porter,RestSits);
#endif
#ifndef MUTANT_PASSENGER_RISE_NODS
    if(*part==RestNods)api.restTo(porter,RestSits);   // (live 2026-12-27: a job was picked, and he slept on)
#endif
#ifndef MUTANT_PASSENGER_RISE_AT_ONCE
    return false;
#else
    return key;
#endif
}
bool StillHold::hold(uint64_t porter,const StillApi& api){
    if(!api.find||!api.flag||!api.set||!api.legs||!api.setLegs)return false;
    const auto params=api.find(porter);
    if(!params)return false;
    if(porter!=porter_||params!=params_)forget();
    const auto fall=api.flag(params,NoFall),rest=api.flag(params,NoRest),walk=api.flag(params,Walking);const auto legs=api.legs(params);
    if(!fall||!rest||!walk||!legs)return false;
    const bool first=!params_;
    porter_=porter;params_=params;
    // Every tick: the end of another state clears the first two, and the walking state's start sets the third again.
#ifndef MUTANT_PASSENGER_STILL_FALLS
    if(!*fall){fall_=true;api.set(params,NoFall,true);}
#endif
#ifndef MUTANT_PASSENGER_STILL_RESTS
    if(!*rest){rest_=true;api.set(params,NoRest,true);}
#endif
#ifndef MUTANT_PASSENGER_STILL_WALKS
    if(*walk){walk_=true;api.set(params,Walking,false);}
#endif
#ifndef MUTANT_PASSENGER_STILL_LEGS
    if(*legs>0){legs_=*legs;api.setLegs(params,0);}   // a state that starts or ends may set it again
#endif
#ifdef MUTANT_PASSENGER_STILL_ONCE
    return first;
#else
    return first||*walk;
#endif
}
bool StillHold::release(uint64_t porter,const StillApi& api){
    const auto params=params_;
#ifndef MUTANT_PASSENGER_STILL_GAMES_FLAGS
    const bool fall=fall_,rest=rest_,walk=walk_;const float legs=legs_;
#else
    const bool fall=params!=0,rest=params!=0,walk=params!=0;const float legs=1;
#endif
#ifndef MUTANT_PASSENGER_STILL_STALE
    const bool same=params&&porter==porter_&&api.find&&api.find(porter)==params;
#else
    const bool same=params!=0;
#endif
    forget();
    if(!same||!api.set)return false;
#ifndef MUTANT_PASSENGER_STILL_LEGS_KEPT
    if(legs>0&&api.setLegs)api.setLegs(params,legs);
#endif
    if(fall)api.set(params,NoFall,false);
    if(rest)api.set(params,NoRest,false);
    // Only for the walking state, which clears it at its end: in any other it would be left on.
#ifndef MUTANT_PASSENGER_STILL_WALK_ALWAYS
    if(walk&&api.walks&&api.walks(porter))api.set(params,Walking,true);
#else
    if(walk)api.set(params,Walking,true);
#endif
    return fall||rest||walk||legs>0;
}
bool AwakeHold::hold(uint64_t porter,const StillApi& api){
    if(!api.find||!api.flag||!api.set)return false;
    const auto params=api.find(porter);
    if(!params)return false;
    if(porter!=porter_||params!=params_){porter_=porter;params_=params;rest_=false;}
    const auto rest=api.flag(params,NoRest);
    if(!rest||*rest)return false;
    const bool first=!rest_;rest_=true;api.set(params,NoRest,true);
    return first;
}
bool AwakeHold::release(uint64_t porter,const StillApi& api){
    const auto params=params_;const bool rest=rest_;
    porter_=params_=0;rest_=false;
#ifndef MUTANT_PASSENGER_AWAKE_STALE
    if(!params||!api.find||api.find(porter)!=params)return false;   // another porter's (a load): not written
#else
    (void)porter;
#endif
    if(!rest||!api.set)return false;
    api.set(params,NoRest,false);
    return true;
}
unsigned RiderBodies::tick(const std::vector<Body>& bodies,const SolidApi& api){
    if(!api.solid||!api.set)return 0;
    unsigned thrown=0;std::set<uint64_t> live;
    std::vector<Body> all;
    for(const auto& b:bodies){
        if(!b.entity)continue;
        all.push_back(b);
#ifndef MUTANT_PASSENGER_SOLID_PIECES
        if(api.pieces&&(b.inVehicle||!off_.empty()))for(auto e:api.pieces(b.entity))if(e)all.push_back({e,b.inVehicle});
#endif
    }
    for(const auto& b:all){
        live.insert(b.entity);
        const auto solid=api.solid(b.entity);
        if(!solid)continue;
        if(b.inVehicle){
#ifndef MUTANT_PASSENGER_SOLID_STAYS
            if(*solid){off_.insert(b.entity);api.set(b.entity,false);++thrown;}
#endif
            continue;}
#ifndef MUTANT_PASSENGER_SOLID_ANY_BODY
        if(!off_.erase(b.entity)||*solid)continue;
#else
        off_.erase(b.entity);if(*solid)continue;
#endif
#ifndef MUTANT_PASSENGER_SOLID_NEVER_BACK
        api.set(b.entity,true);++thrown;
#endif
    }
#ifndef MUTANT_PASSENGER_SOLID_STALE
    for(auto it=off_.begin();it!=off_.end();)if(live.count(*it))++it;else it=off_.erase(it);
#endif
    return thrown;
}
bool CapsuleHold::acquire(uint64_t porter, const CapsuleApi& api) {
    if (!porter || component_ || !api.find || !api.disable || !api.enable) return false;
    const auto component = api.find(porter);
    if (!component) return false;
    api.disable(component);
    porter_ = porter;
    component_ = component;
    return true;
}
bool CapsuleHold::heldBy(uint64_t porter, const CapsuleApi& api) const {
    if (!component_ || !porter || !api.find) return false;
#ifndef MUTANT_PASSENGER_CAPSULE_STALE
    return porter == porter_ && api.find(porter) == component_;
#else
    return true;
#endif
}
bool CapsuleHold::release(uint64_t porter, const CapsuleApi& api) {
    const auto component = component_;
    const bool owned = heldBy(porter, api);
    forget();
    if (owned && api.enable) api.enable(component);
    return owned;
}
namespace {
// The capsule lookup's last stop, for the bounded live diagnostic (passenger.h's capsuleFailure). Atomic because movePassenger
// and seatRider may reach it from different threads; the values are read only to print a snapshot.
std::atomic<int> capsuleStage{0};   // 0 not tried, 1 mover, 2 ref, 3 ref range, 4 capsule vtable, 5 owner, 6 physics, 7 slots, 8 ok
std::atomic<uint64_t> capsulePorter{0}, capsuleRef{0}, capsuleVt{0}, capsuleOwner{0}, capsulePhysics{0};
std::atomic<uint32_t> capsuleCurrent{0};
}
std::string capsuleFailure() {
    const int stage = capsuleStage.load();
    static const char* const names[] = {"not tried", "mover", "ref read", "ref range", "capsule vtable", "owner", "physics", "slot count", "ok"};
    std::ostringstream o;
    o << "stage " << stage << " (" << (stage >= 0 && stage <= 8 ? names[stage] : "?") << ") porter 0x" << std::hex
      << capsulePorter.load() << " ref 0x" << capsuleRef.load() << " capsule 0x"
      << (capsuleRef.load() > game::WeakPtrRTTITarget::Bias ? capsuleRef.load() - game::WeakPtrRTTITarget::Bias : 0) << " vtable 0x" << capsuleVt.load()
      << " owner 0x" << capsuleOwner.load() << " physics 0x" << capsulePhysics.load() << std::dec
      << " slots " << capsuleCurrent.load();
    return o.str();
}
namespace {
const codepins::Table& steamPins(Part part){
    static const codepins::Table mover={
        {"follow hold",FollowHold,{0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x20}},
        {"let go",LetGo,{0xc5,0xfa,0x11,0x89,0x30,0x07,0x00,0x00},
            {{"xbox",{}}}},
        {"name",NameMake,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9}},
        {"name release",NameFree,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x19}},
        {"slot",SlotAdd,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09}},
        {"fixed hold",FixedHold,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0xc4,0xc1,0x78,0x10,0x00},
            {{"xbox",{}}}}};
    static const codepins::Table setters={
        {"set bool",SetBool,{0x8b,0xc2,0x41,0xc0,0xe0,0x04,0x48,0x8d,0x14,0x40,0x0f,0xb6,0x84,0x91,0xc8,0x4d,0x00,0x00}},
        {"set float",SetFloat,{0x8b,0xc2,0x48,0x8d,0x14,0x40,0xc5,0xfa,0x10,0x84,0x91,0x0c,0x47,0x00,0x00}},
        {"pulse",Pulse,{0x8b,0xc2,0x48,0x8d,0x14,0x40,0x0f,0xb6,0x84,0x91,0xc8,0x4d,0x00,0x00,0x24,0xfb,0x0c,0x02}}};
    static const codepins::Table capsule={
        {"disable capsule",collide::Disable,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x83,0xc1,0x58,0xe8,0xee,0x2d,0xfd,0xff},
            {{"xbox",{}}}},
        {"enable capsule",collide::Enable,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x83,0xc1,0x58,0xe8,0x8a,0xcc,0xfd,0xff},
            {{"xbox",{}}}},
        {"place the seated porter",TeleportCall,{0x48,0x8b,0xc4,0x48,0x89,0x58,0x18,0x48,0x89,0x70,0x20,0x55,0x57,0x41,0x56,0x48,0x8d,0xa8}}};
    // movzx edx,[rsi+0x4c7c]; test dl,1; je: the pack's wish to be hidden. The Xbox app's build: xboxOnly.
    static const codepins::Table pack={
        {"pack flags",PackTest,{0x0f,0xb6,0x96,0x7c,0x4c,0x00,0x00,0xf6,0xc2,0x01,0x74,0x32},{{"xbox",{}}}}};
    // The states' flag test (mov rax,[rcx+50]; mov r8,[rax+428]; .. [r8+4*(i>>5)+5b0]), Is_BasicAction's own read, and the rest
    // state's question (mov edx,55; mov rcx,rbx). The Xbox app's build: xboxOnly.
    static const codepins::Table still={
        {"state flags",StillRead,{0x48,0x8b,0x41,0x50,0x4c,0x8b,0x80,0x28,0x04,0x00,0x00,0x4d,0x85,0xc0,0x75,0x03,0x32,0xc0,0xc3,0x8b,0xc2,0x8b,0xca,0x48,0xc1,0xe8,
            0x05,0x83,0xe1,0x1f,0x41,0x8b,0x84,0x80,0xb0,0x05,0x00,0x00,0x0f,0xa3,0xc8},{{"xbox",{}}}},
        {"walking flag",WalkingRead,{0x8b,0x98,0xb4,0x05,0x00,0x00,0x81,0xe3,0x00,0x04,0x00,0x00},{{"xbox",{}}}},
        {"rest flag",RestRead,{0xba,0x55,0x00,0x00,0x00,0x48,0x8b,0xcb,0xe8},{{"xbox",{}}}},
        // cmp byte [rbx+0x185],1; jne; mov word [rbx+0x10a],0x10; and mov word [rbx+0x10a],2
        {"rest stands up",RestStand,{0x80,0xbb,0x85,0x01,0x00,0x00,0x01,0x75,0x0b,0x66,0xc7,0x83,0x0a,0x01,0x00,0x00,0x10,0x00},{{"xbox",{}}}},
        {"rest wakes",RestWake,{0x66,0xc7,0x83,0x0a,0x01,0x00,0x00,0x02,0x00,0xe9},{{"xbox",{}}}},
        {"legs weight",LegsSet,{0xc5,0xf8,0x57,0xc0,0xc5,0xf8,0x2f,0xc2,0xc5,0xfa,0x11,0x89,0x04,0x72,0x00,0x00,0xc5,0xfa,0x11,0x91,0x0c,0x72,0x00,0x00,0xc5,0xfa,0x11,0x91,0x08,0x72,0x00,0x00,0x72,0x08,0xc5,0xfa,0x11,0x89,0x00,0x72,0x00,0x00,0xc3},{{"xbox",{}}}}};
    // Entity::SetCollisionEnabled, as charbody.cpp pins it.
    static const codepins::Table solid={
        {"set collision enabled",charbody::SetCollisionEnabled,{0x40,0x53,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x40,0x48,0x8b,0x81,0x88,0x00,0x00,0x00,
            0x48,0x8b,0xd9,0x48,0xc1,0xe8,0x0e,0x24,0x01,0x3a,0xc2,0x0f,0x84}}};
    // The game's setters of an entity's place and of a capsule's (bossapi.h, collide.h): the first with registers of its own on the Xbox app's build.
    static const codepins::Table along={
        {"the entity's place",AlongEntity,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x99,0x88,0x02,0x00,0x00},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x99,0x88,0x02,0x00,0x00}}}},
        {"the capsule's place",collide::SetTransform,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x60,0x48,0x8b,0xd9,0x48,0x8b,0xfa,0x48,0x8b,0x49,0x60,0x48,0x85,0xc9,0x74}}};
    return part==Part::Mover?mover:part==Part::Setters?setters:part==Part::Pack?pack:part==Part::Still?still:part==Part::Solid?solid:part==Part::Along?along:capsule;
}
const codepins::Table& xboxPins(Part part){
    static const codepins::Table mover={
        // the same arguments; registers saved by moves, so the blend is read at [rsp+0x58] (the same sixth argument)
        {"follow hold",FollowHold,{0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x20},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,
            0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41,0x56,0x48,0x83,0xec,0x20,0xc5,0xfa,0x10,0x44,0x24}}}},
        // mov rax,[rcx+8]; test; je; then the pinned build's let go on rax
        {"let go (the player's call, inlined)",LetGoVia,{0x48,0x8b,0x49,0x08,0x48,0x85,0xc9,0x0f,0x85,-1,-1,-1,-1,0xc3},{{"xbox",{0x48,0x8b,0x41,0x08,0x48,0x85,0xc0,0x74,
            0x17,0xc5,0xfa,0x11,0x88,0x30,0x07,0x00,0x00,0xc5,0xfa,0x11,0x88,0x3c,0x07,0x00,0x00,0xc6,0x80,0x20,0x07,0x00,0x00,0x03}}}},
        {"name",NameMake,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9}},
        {"name release",NameFree,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x19}},
        {"slot",SlotAdd,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09}},
        // mov rbx,[rcx+8]; mov edi,edx; test rbx; je; then the pinned build's fixed hold on rbx
        {"fixed hold (the player's call, inlined)",FixedHoldVia,{0x48,0x8b,0x49,0x08,0x48,0x85,0xc9,0x0f,0x85,-1,-1,-1,-1,0xc3},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x57,
            0x48,0x83,0xec,0x20,0x48,0x8b,0x59,0x08,0x8b,0xfa,0x48,0x85,0xdb,0x0f,0x84,-1,-1,-1,-1,0xc4,0xc1,0x78,0x10,0x00,0xc5,0xf8}}}}};
    // the same leaf functions, byte for byte
    static const codepins::Table& setters=steamPins(Part::Setters);
    // the capsule's inlined Disable and Enable with AddRemoveWorld (collide.h), and the place's own bytes
    static const codepins::Table capsule=[]{
        codepins::Table t;
        for(const auto& p:collide::pins("xbox"))
            if(p.rva==collide::AddRemoveWorld||p.rva==collide::DisableInlineAt||p.rva==collide::EnableInlineAt)t.push_back(p);
        t.push_back({"place the seated porter",TeleportCall,{0x48,0x8b,0xc4,0x48,0x89,0x58,0x18,0x48,0x89,0x70,0x20,0x55,0x57,0x41,0x56,0x48,0x8d,0xa8},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x55,0x57,0x41,0x56,0x48,0x8d,0x6c,0x24,0xb9}}}});
        return t;}();
#ifndef MUTANT_PASSENGER_XBOX_WRONG_TABLE
    return part==Part::Mover?mover:part==Part::Setters?setters:part==Part::Capsule?capsule:steamPins(part);
#else
    return part==Part::Mover?mover:part==Part::Setters?setters:part==Part::Pack?steamPins(part):capsule;
#endif
}
}
const codepins::Table& pins(const std::string& build,Part part){
#ifndef MUTANT_PASSENGER_XBOX_PINNED
    return build=="xbox"?xboxPins(part):steamPins(part);
#else
    (void)build;return steamPins(part);
#endif
}
const std::vector<codepins::OnlyPin>& xboxOnly(Part part){
    static const std::vector<codepins::OnlyPin> none;
    static const std::vector<codepins::OnlyPin> pack={
        {"pack flags",image::BuildOnly{"xbox",0x288c056},{0xf6,0x87,0x7c,0x4c,0x00,0x00,0x01,0x74,0x37}}};   // test byte [rdi+0x4c7c],1; je
    static const std::vector<codepins::OnlyPin> still={
        {"state flags",image::BuildOnly{"xbox",0x28cd910},{0x48,0x8b,0x41,0x50,0x4c,0x8b,0x80,0x28,0x04,0x00,0x00,0x4d,0x85,0xc0,0x75,0x03,0x32,0xc0,0xc3,0x8b,0xc2,0x8b,0xca,
            0x48,0xc1,0xe8,0x05,0x83,0xe1,0x1f,0x41,0x8b,0x84,0x80,0xb0,0x05,0x00,0x00,0x0f,0xa3,0xc8}},
        // the fall state's gate: test byte [rcx+0x5b4],4 (flag 34)
        {"fall flag",image::BuildOnly{"xbox",0x29245b9},{0xf6,0x81,0xb4,0x05,0x00,0x00,0x04,0x0f,0x85}},
        // mov ebx,[rax+0x5b4]; ..; and ebx,0x400 (flag 42)
        {"walking flag",image::BuildOnly{"xbox",0x28b109a},{0x8b,0x98,0xb4,0x05,0x00,0x00,0xc4,0xe3,0x71,0x21,0xfc,0x20,0xc5,0x40,0xc6,0xc7,0x55,0x81,0xe3,0x00,0x04,0x00,0x00}},
        // the rest state's question: test dword [rcx+0x5b8],0x200000 (flag 85)
        {"rest flag",image::BuildOnly{"xbox",0x29cc066},{0xf7,0x81,0xb8,0x05,0x00,0x00,0x00,0x00,0x20,0x00,0x75,0x34}},
        {"rest stands up",image::BuildOnly{"xbox",0x29d126a},{0x80,0xbf,0x85,0x01,0x00,0x00,0x01,0x75,0x0b,0x66,0xc7,0x87,0x0a,0x01,0x00,0x00,0x10,0x00}},
        {"rest wakes",image::BuildOnly{"xbox",0x29d18d9},{0x66,0xc7,0x87,0x0a,0x01,0x00,0x00,0x02,0x00,0xe9}},
        // the weight followed: [rbx+0x7204] against [rbx+0x7200], over [rbx+0x7208]
        {"legs weight",image::BuildOnly{"xbox",0x2823185},{0xc5,0xfa,0x10,0x8b,0x04,0x72,0x00,0x00,0xc5,0xfa,0x10,0x93,0x00,0x72,0x00,0x00,0xc5,0xf8,0x2e,0xca,0x7a,0x02,0x74,0x50,
            0xc5,0xfa,0x10,0x83,0x08,0x72,0x00,0x00}}};
    return part==Part::Pack?pack:part==Part::Still?still:none;
}
std::string differs(const discovery::Sampler& s,const std::string& build,Part part){
    const auto& own=xboxOnly(part);
    if(build!="xbox"||own.empty())return codepins::check(s,pins(build,part));
#ifndef MUTANT_PASSENGER_XBOX_UNCHECKED
    for(const auto& p:own)if(auto why=codepins::compare(s,p);!why.empty())return why;
#endif
    return {};
}
SolidApi nativeSolid(discovery::Sampler& s){
    SolidApi a;
#ifdef _WIN32
    const std::string build=codepins::buildName(s)=="xbox"?"xbox":"";
    mod::ImageBase base=s.base;
    if(codepins::check(s,pins(build,Part::Solid)).empty()){
        a.solid=[&s,base](uint64_t e)->std::optional<bool>{
            uint64_t vt=0,slot=0,flags=0;
            if(!e||!s.read(e,&vt,8)||!vt||!s.read(vt+charbody::SetCollisionSlot,&slot,8)||slot!=base+charbody::SetCollisionEnabled||!s.read(e+charbody::EntityFlags,&flags,8))return std::nullopt;
            return (flags&charbody::EntityCollisionFlag)!=0;};
        a.set=[base](uint64_t e,bool on){reinterpret_cast<void(*)(void*,bool)>(base+charbody::SetCollisionEnabled)(reinterpret_cast<void*>(e),on);};
    }
#else
    (void)s;
#endif
    return a;
}
Api nativeApi(discovery::Sampler& s){
#ifdef _WIN32
    const bool onXbox=codepins::buildName(s)=="xbox";
    const std::string build=onXbox?"xbox":"";
    if(!codepins::check(s,pins(build,Part::Mover)).empty())throw std::runtime_error("passenger functions differ");
    mod::ImageBase base=s.base;
    auto mover=[&s,base](uint64_t porter){uint64_t m=0,v=0;return porter&&s.read(porter+game::Entity::Mover,&m,8)&&m&&s.read(m,&v,8)&&v==base+game::DSPlayerMover::Vtable?m:uint64_t(0);};
    Api a;
    a.state=[&s](uint64_t porter){return moverState(s,porter).value_or(uint8_t(0));};
    a.attach=[&s,base,mover](uint64_t porter,uint64_t vehicle,const Seat& seat){
        uint64_t m=mover(porter),model=0;uint32_t joint=0;
        if(!m||!vehicle||!s.read(vehicle+game::Entity::Model,&model,8)||!model||!s.read(porter+0x934,&joint,4))return false;
        alignas(16) uint8_t name[32]{};alignas(16) uint64_t slot[4]{vehicle+game::WeakPtrRTTITarget::Bias,0,0,0};
        alignas(16) float local[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, seat.right,seat.forward,seat.up,1};
        reinterpret_cast<void(*)(void*,const char*)>(base+NameMake)(name,seat.helper);
        reinterpret_cast<void(*)(void*)>(base+SlotAdd)(slot);                  // the attach releases this slot itself
        reinterpret_cast<void(*)(uint64_t,uint32_t,void*,void*,float*,float)>(base+FollowHold)(m,joint,slot,name,local,0.25f);
        reinterpret_cast<void(*)(void*)>(base+NameFree)(name);
        return true;
    };
    // The game's own world transform: three doubles, then a 3x3 of floats (the entity pose's layout).
    struct World { double position[3];float rotation[9]; };
    a.hold=[base,mover,onXbox](uint64_t porter,const Transform& at){
        uint64_t m=mover(porter);if(!m)return false;
        alignas(16) World w{};for(int k=0;k<3;++k)w.position[k]=at.position[size_t(k)];for(int k=0;k<9;++k)w.rotation[k]=at.rotation[size_t(k)];
        alignas(16) float local[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
        using Hold=void(*)(uint64_t,uint32_t,const World*,const float*,float);
        if(!onXbox)reinterpret_cast<Hold>(base+FixedHold)(m,0xffffffffu,&w,local,0.25f);
        else{alignas(16) uint64_t holder[2]{0,m};reinterpret_cast<Hold>(base+FixedHoldVia)(reinterpret_cast<uint64_t>(holder),0xffffffffu,&w,local,0.25f);}
        return true;
    };
    a.move=[&s,mover](uint64_t porter,const Transform& at)->bool{
        uint64_t m=mover(porter);uint8_t state=0,fixed=0;
        if(!m||!s.read(m+0x720,&state,1)||!state||!s.read(m+0x7b8,&fixed,1)||!fixed)return false;   // only while the game holds him at a place
        World w{};for(int k=0;k<3;++k)w.position[k]=at.position[size_t(k)];for(int k=0;k<9;++k)w.rotation[k]=at.rotation[size_t(k)];
        std::memcpy(reinterpret_cast<void*>(m+0x7c0),w.position,sizeof(w.position));std::memcpy(reinterpret_cast<void*>(m+0x7d8),w.rotation,sizeof(w.rotation));
        return true;
    };
    a.release=[base,mover,onXbox](uint64_t porter){
        uint64_t m=mover(porter);if(!m)return;
        if(!onXbox){reinterpret_cast<void(*)(uint64_t,float)>(base+LetGo)(m,0.0f);return;}
        alignas(16) uint64_t holder[2]{0,m};reinterpret_cast<void(*)(uint64_t,float)>(base+LetGoVia)(reinterpret_cast<uint64_t>(holder),0.0f);};
    // The player-side setters (leaf functions on the porter entity's own records: bools at +0x4dc8, floats at +0x470c,
    // 12 bytes each; the player's flush hands changed ones to its animation network). Not offered when they differ.
    if(codepins::check(s,pins(build,Part::Setters)).empty()){
        a.seated=[base,mover](uint64_t porter,const std::optional<Pose>& p){
            if(!mover(porter))return false;   // the player's own entity (its mover is the player mover)
            auto setBool=reinterpret_cast<void(*)(uint64_t,uint32_t,bool)>(base+SetBool);
            auto setFloat=reinterpret_cast<void(*)(uint64_t,uint32_t,float)>(base+SetFloat);   // the value is the third argument: xmm2
            auto pulse=reinterpret_cast<void(*)(uint64_t,uint32_t)>(base+Pulse);
            if(!p){setBool(porter,control::IsVehicle,false);setBool(porter,control::TemporaryBool2,false);return true;}   // the riding state's cleanup (0x27e96fb)
            if(p->loaded){   // Pose: straight into the seat
                setBool(porter,control::TemporaryBool0,false);setBool(porter,control::TemporaryBool1,false);setBool(porter,control::TemporaryBool2,true);
                for(unsigned f=control::TemporaryFloat0;f<=control::TemporaryFloat8;++f)setFloat(porter,f,0);}
            // The mount's order (0x2772ee9..0x2772f05, 0x2774469..0x2774693): Is_Vehicle, the two pulses, the type,
            // the seat and the steering.
            setBool(porter,control::IsVehicle,true);pulse(porter,control::RewindNoInter);pulse(porter,control::ForceUpperReset);
            setFloat(porter,control::VehicleType,p->vehicleType);setFloat(porter,control::VehicleSeat,0);setFloat(porter,control::TurnHeading,0);
            return true;};
    }
    if(differs(s,build,Part::Pack).empty()){
        a.pack.find=[&s,base](uint64_t porter){
            uint64_t v=0,inv=0,owner=0;
            return porter&&s.read(porter,&v,8)&&v==base+game::DSPlayerEntity::Vtable&&s.read(porter+game::DSPlayerEntity::InventoryComponent,&inv,8)&&inv
                &&s.read(inv,&v,8)&&v==base+game::DSPlayerInventoryComponent::Vtable&&s.read(inv+game::EntityComponent::Owner,&owner,8)&&owner==porter?inv:uint64_t(0);};
        a.pack.flags=[&s](uint64_t inv)->std::optional<uint8_t>{uint8_t b=0;if(!s.read(inv+PackFlags,&b,1))return std::nullopt;return b;};
        a.pack.set=[](uint64_t inv,uint8_t bits,bool on){auto* b=reinterpret_cast<uint8_t*>(inv+PackFlags);
            if(on)__atomic_fetch_or(b,bits,__ATOMIC_RELAXED);else __atomic_fetch_and(b,uint8_t(~bits),__ATOMIC_RELAXED);};
    }
    a.solid=nativeSolid(s);
    if(differs(s,build,Part::Still).empty()){
        // The porter's controller, its player state and that one's parameter component (gamelayout.h).
        auto state=[&s,base](uint64_t porter)->uint64_t{
            uint64_t v=0,c=0,p=0,back=0;
            return porter&&s.read(porter,&v,8)&&v==base+game::DSPlayerEntity::Vtable&&s.read(porter+game::DSPlayerEntity::Controller,&c,8)&&c
                &&s.read(c,&v,8)&&v==base+game::DSPlayerController::Vtable&&s.read(c+game::DSPlayerController::State,&p,8)&&p
                &&s.read(p,&v,8)&&v==base+game::DSPlayerState::Vtable&&s.read(p+game::DSPlayerState::Owner,&back,8)&&back==porter?p:uint64_t(0);};
        a.still.find=[&s,base,state](uint64_t porter){
            const uint64_t p=state(porter);uint64_t k=0,v=0;
            return p&&s.read(p+game::DSPlayerState::Params,&k,8)&&k&&s.read(k,&v,8)&&v==base+game::DSPlayerParamComponent::Vtable?k:uint64_t(0);};
        a.still.flag=[&s](uint64_t k,unsigned i)->std::optional<bool>{uint32_t w=0;
            if(!s.read(k+StillFlags+4*(i>>5),&w,4))return std::nullopt;return (w>>(i&31)&1)!=0;};
        a.still.set=[](uint64_t k,unsigned i,bool on){auto* w=reinterpret_cast<uint32_t*>(k+StillFlags+4*(i>>5));const uint32_t b=1u<<(i&31);
            if(on)__atomic_fetch_or(w,b,__ATOMIC_RELAXED);else __atomic_fetch_and(w,~b,__ATOMIC_RELAXED);};
        a.still.walks=[&s,state](uint64_t porter){
            const uint64_t p=state(porter);uint64_t slot=0;uint8_t on=0;
            return p&&s.read(p+game::DSPlayerState::Slots+8*game::DSPlayerState::WalkingSlot,&slot,8)&&slot&&s.read(slot+game::DSPlayerState::SlotRunning,&on,1)&&(on&1);};
        a.still.legs=[&s](uint64_t k)->std::optional<float>{float w=0;if(!s.read(k+LegsWeight,&w,4)||!(w>=0&&w<=1))return std::nullopt;return w;};
        a.still.setLegs=[](uint64_t k,float w){   // what the setter writes for no time at all
            for(const auto& [at,v]:{std::pair{LegsWeight,w},{LegsTime,0.0f},{LegsLeft,0.0f},{LegsNow,w}})std::memcpy(reinterpret_cast<void*>(k+at),&v,4);};
        auto resting=[&s,state](uint64_t porter)->uint64_t{   // the rest state's slot while it runs
            const uint64_t p=state(porter);uint64_t slot=0,back=0;uint8_t on=0;
            return p&&s.read(p+game::DSPlayerState::Slots+8*game::DSPlayerState::RestSlot,&slot,8)&&slot&&s.read(slot+game::DSPlayerState::SlotOwner,&back,8)&&back==p
                &&s.read(slot+game::DSPlayerState::SlotRunning,&on,1)&&(on&1)?slot:uint64_t(0);};
        a.still.rests=[&s,resting](uint64_t porter)->std::optional<uint8_t>{
            const uint64_t slot=resting(porter);uint8_t part=0;
            if(!slot||!s.read(slot+game::DSPlayerState::RestPart,&part,1))return std::nullopt;return part;};
        a.still.restTo=[resting](uint64_t porter,uint8_t part){
            const uint64_t slot=resting(porter);if(!slot)return false;
            const uint16_t ask=part;std::memcpy(reinterpret_cast<void*>(slot+game::DSPlayerState::RestAsk),&ask,2);return true;};   // the next byte: not forced
    }
    constexpr uint64_t CapsuleRef=collide::SamCapsuleRef,CapsuleBias=collide::WeakBias,CapsuleVtable=collide::CapsuleVtable;
    constexpr uint64_t CapsuleMover=collide::CapMover,CapsuleSlots=collide::CapDisable;
    constexpr uint64_t Disable=collide::Disable,Enable=collide::Enable,Teleport=TeleportCall;
    if (codepins::check(s,pins(build,Part::Capsule)).empty()) {
        a.capsule.find=[&s,base,mover](uint64_t porter){
            uint64_t ref=0,vt=0,owner=0,physics=0;uint32_t slots=0;
            capsulePorter.store(porter);capsuleRef.store(0);capsuleVt.store(0);capsuleOwner.store(0);
            capsulePhysics.store(0);capsuleCurrent.store(0);
            if(!porter||!mover(porter)){capsuleStage.store(1);return uint64_t(0);}
            if(!s.readOnce(porter+CapsuleRef,&ref,8)){capsuleStage.store(2);return uint64_t(0);}
            capsuleRef.store(ref);
            if(ref<=CapsuleBias||ref>=0x0000800000000000ull){capsuleStage.store(3);return uint64_t(0);}
            const uint64_t capsule=ref-CapsuleBias;
            if(!s.readOnce(capsule,&vt,8)){capsuleStage.store(4);return uint64_t(0);}
            capsuleVt.store(vt);
            if(vt!=base+CapsuleVtable){capsuleStage.store(4);return uint64_t(0);}
            if(!s.readOnce(capsule+game::EntityComponent::Owner,&owner,8)){capsuleStage.store(5);return uint64_t(0);}
            capsuleOwner.store(owner);
            if(owner!=porter){capsuleStage.store(5);return uint64_t(0);}
            if(!s.readOnce(capsule+CapsuleMover,&physics,8)){capsuleStage.store(6);return uint64_t(0);}
            capsulePhysics.store(physics);
            if(!physics){capsuleStage.store(6);return uint64_t(0);}
            if(!s.readOnce(capsule+CapsuleSlots,&slots,4)){capsuleStage.store(7);return uint64_t(0);}
            capsuleCurrent.store(slots);
            if(slots>=64){capsuleStage.store(7);return uint64_t(0);}
            capsuleStage.store(8);
            return capsule;
        };
        if(onXbox){
            // inlined in the Xbox app's build: the same counter, owner flag and AddRemoveWorld (collide.h)
            const collide::Inline m=collide::gameInline(base);
            a.capsule.disable=[m](uint64_t c){collide::disableInline(c,m);};
            a.capsule.enable=[m](uint64_t c){collide::enableInline(c,m);};
        }else{
            a.capsule.disable=[base](uint64_t c){reinterpret_cast<void(*)(uint64_t)>(base+Disable)(c);};
            a.capsule.enable=[base](uint64_t c){reinterpret_cast<void(*)(uint64_t)>(base+Enable)(c);};
        }
        a.exactSeat=[base,mover](uint64_t porter,const Transform& at){
            if(!mover(porter))return false;
            alignas(16) World world{};
            std::copy(at.position.begin(),at.position.end(),world.position);
            std::copy(at.rotation.begin(),at.rotation.end(),world.rotation);
            reinterpret_cast<void(*)(uint64_t,const World*,bool,bool)>(base+Teleport)(porter,&world,false,false);
            return true;
        };
        // What the teleport's message does to the mover (0x3608c30) without its zeros: the speed it falls or rises with (+0x140) stays.
        if(codepins::check(s,pins(build,Part::Along)).empty())a.along=[&s,base,mover,find=a.capsule.find](uint64_t porter,const Transform& to){
            const uint64_t m=mover(porter),c=find(porter);double was[3]{},before[3]{},from[3]{};
            if(!m||!c||!s.readOnce(porter+game::Entity::Position,was,sizeof was)||!s.readOnce(porter+EntityBefore,before,sizeof before)||!s.readOnce(m+MoverFallFrom,from,sizeof from))return false;
            alignas(16) World w{};std::copy(to.position.begin(),to.position.end(),w.position);std::copy(to.rotation.begin(),to.rotation.end(),w.rotation);
            for(int k=0;k<3;++k){const double by=w.position[k]-was[k];before[k]+=by;from[k]+=by;}
            reinterpret_cast<void(*)(uint64_t,const World*)>(base+AlongEntity)(porter,&w);
            reinterpret_cast<void(*)(uint64_t,const World*)>(base+collide::SetTransform)(c,&w);
            std::memcpy(reinterpret_cast<void*>(porter+EntityBefore),before,sizeof before);std::memcpy(reinterpret_cast<void*>(m+MoverFallFrom),from,sizeof from);
            return true;
        };
    }
    return a;
#else
    (void)s;throw std::runtime_error("passenger needs the game");
#endif
}
}
