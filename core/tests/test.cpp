#include "../core.h"
#include "coopfuzz/net.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>
#include "../../common/test_support.h"
using namespace ds;
namespace {
Protection protection;
void patch(Bytes& b,size_t offset,uint64_t value,size_t n) { for(size_t i=0;i<n;++i) b[offset+i]=uint8_t(value>>(i*8)); uint32_t h=2166136261u; for(size_t i=0;i<b.size();++i) { h^=(i>=120&&i<124)?0:b[i]; h*=16777619u; } for(int i=0;i<4;++i) b[120+i]=uint8_t(h>>(8*i)); }
// The vehicle block in presence packets: round trip, reserved bytes, range and flag consistency, interpolation.
void vehicleTests(const Bytes& onFoot) {
    Packet q; auto parse=[&](const Bytes& wire){return decodeForTest(wire.data(),wire.size(),q,protection);};
    check_msg(parse(onFoot)==Error::None&&q.state.vehicle==0&&!(q.state.flags&Vehicle),"vehicle_on_foot");
    Packet p; p.kind=Kind::Presence; p.state.vehicle=Truck; p.state.flags=Vehicle; p.state.vehicleOffset={-19.99,0.5,3.21}; p.state.vehicleAngles={-3.14159,0.25,-1.5};
    auto b=encode(p);
    check_msg(parse(b)==Error::None&&q.state.vehicle==Truck&&(q.state.flags&Vehicle)&&std::abs(q.state.vehicleOffset[0]+19.99)<.006&&std::abs(q.state.vehicleOffset[2]-3.21)<.006,"vehicle_roundtrip");
    check_msg(std::abs(q.state.vehicleAngles[0]+3.14159)<.0002&&std::abs(q.state.vehicleAngles[1]-.25)<.0002&&std::abs(q.state.vehicleAngles[2]+1.5)<.0002,"vehicle_roundtrip");
    for(size_t at:{size_t(114),size_t(119)}) { auto bad=b; patch(bad,at,1,1); check_msg(parse(bad)==Error::Reserved,"reserved"); }
    { Packet pv=p; pv.state.vehicleVariant=5; pv.state.vehicleLook=0x0a47; auto vb=encode(pv);
      check_msg(parse(vb)==Error::None&&q.state.vehicleVariant==5&&q.state.vehicleLook==0x0a47,"vehicle_paint_roundtrip");
      auto bad=vb; patch(bad,97,64,1); check_msg(parse(bad)==Error::Range,"vehicle");                       // variant beyond 63
      bad=onFoot; patch(bad,112,7,2); check_msg(parse(bad)==Error::Range,"vehicle"); }                      // paint on foot
    { Packet st=p; st.state.steer=-37.25; auto sb=encode(st); check_msg(parse(sb)==Error::None&&std::abs(q.state.steer+37.25)<0.006,"vehicle_steer_roundtrip");
      auto bad=sb; patch(bad,110,uint64_t(uint16_t(int16_t(18001))),2); check_msg(parse(bad)==Error::Range,"vehicle");       // beyond 180 degrees
      bad=onFoot; patch(bad,110,100,2); check_msg(parse(bad)==Error::Range,"vehicle"); }                                       // steering on foot
    auto bad=b; patch(bad,96,4,1); check_msg(parse(bad)==Error::Range,"vehicle");                       // unknown kind
    bad=b; patch(bad,60,0,2); check_msg(parse(bad)==Error::Range,"vehicle");                            // riding without the flag
    bad=onFoot; patch(bad,60,Vehicle,2); check_msg(parse(bad)==Error::Range,"vehicle");                 // flag without a vehicle
    bad=b; patch(bad,98,uint64_t(uint16_t(int16_t(2001))),2); check_msg(parse(bad)==Error::Range,"vehicle");   // offset over 20 m
    bad=onFoot; patch(bad,100,50,2); check_msg(parse(bad)==Error::Range,"vehicle");                     // offset while on foot
    bad=b; patch(bad,106,uint64_t(uint16_t(int16_t(-32768))),2); check_msg(parse(bad)==Error::Range,"vehicle");  // angle beyond pi
    // Local values: unknown kinds and non-finite blocks drop to on foot; offsets clamp; the flag follows the kind.
    State s; s.vehicle=9; s.flags=Vehicle; s.vehicleOffset={1,2,3}; check_msg(sanitise(s)&&s.vehicle==0&&!(s.flags&Vehicle)&&s.vehicleOffset[0]==0,"vehicle_sanitise");
    // The down and caught flags travel; bits beyond the known flags are cut locally and refused from the wire.
    {State f; f.flags=0xffff; check_msg(sanitise(f)&&f.flags==(FlagMask&~Vehicle)&&(f.flags&Down)&&(f.flags&Caught),"flags_sanitise");
     auto fb=onFoot; patch(fb,60,uint64_t(Down|Caught|Call),2); check_msg(parse(fb)==Error::None&&(q.state.flags&Down)&&(q.state.flags&Caught)&&(q.state.flags&Call),"flags_roundtrip");
     patch(fb,60,uint64_t(Quiet),2); check_msg(parse(fb)==Error::None&&(q.state.flags&Quiet),"flags_roundtrip");
     patch(fb,60,uint64_t(FlagMask)+1,2); check_msg(parse(fb)==Error::Range,"flags_unknown_bit");}
    s=State{}; s.vehicle=Motorbike; s.vehicleOffset={100,0,std::nan("")}; check_msg(sanitise(s)&&s.vehicle==0&&!(s.flags&Vehicle),"vehicle_sanitise");
    s=State{}; s.vehicle=Motorbike; s.vehicleOffset={100,0,0}; s.vehicleAngles={7,0,0}; check_msg(sanitise(s)&&s.vehicle==Motorbike&&(s.flags&Vehicle)&&s.vehicleOffset[0]==VehicleOffsetMax&&std::abs(s.vehicleAngles[0]-(7-2*3.141592653589793))<1e-9,"vehicle_sanitise");
}
void parserTests() {
    Packet p, q; p.kind=Kind::Presence; p.state.position={-100000,100000,1.23}; p.state.velocity={-50,0,50}; p.state.yaw=-3.141592653589793; p.state.phase=1; p.state.action=31; p.state.flags=63;
    auto b=encode(p); auto parse=[&](const Bytes& wire){return decodeForTest(wire.data(),wire.size(),q,protection);};
    check_msg(parse(b)==Error::None&&q.state.position==p.state.position&&q.state.phase==1&&q.state.action==31,"roundtrip_boundaries");
    check_msg(b[0]=='D'&&b[1]=='S'&&b[2]=='P'&&b[3]=='1'&&b[8]==128,"little_endian_golden");
    for(size_t i=0;i<WireSize;++i) check_msg(decodeForTest(b.data(),i,q,protection)==Error::Length,"length");
    check_msg(decode(nullptr,WireSize,q)==Error::Length,"null_buffer");
    check_msg(decode(b.data(),129,q)==Error::Length,"oversized_length");
    auto bad=b; patch(bad,0,0,4); check_msg(parse(bad)==Error::Magic,"magic");
    bad=b; patch(bad,4,2,2); check_msg(parse(bad)==Error::Version,"version");
    bad=b; patch(bad,8,127,2); check_msg(parse(bad)==Error::Length,"length");
    bad=b; bad[80]^=4; check_msg(parse(bad)==Error::Checksum,"checksum");
    for(size_t at:{size_t(10),size_t(95),size_t(124)}) { bad=b; patch(bad,at,1,1); check_msg(parse(bad)==Error::Reserved,"reserved"); }
    for(int kind=1;kind<=8;++kind) { bad=b; patch(bad,6,kind,1); check_msg(parse(bad)==Error::None,"every_kind"); }
    for(int kind:{0,12,255}) { bad=b; patch(bad,6,kind,1); check_msg(parse(bad)==Error::Kind,"kind"); }
    bad=b; patch(bad,7,0,1); check_msg(parse(bad)==Error::Role,"role");
    for(size_t at:{size_t(12),size_t(16)}) { bad=b; patch(bad,at,0,4); check_msg(parse(bad)==Error::Build,"build"); }
    bad=b; patch(bad,32,0,8); check_msg(parse(bad)==Error::Nonce,"zero_session");
    bad=b; patch(bad,40,0,8); check_msg(parse(bad)==Error::Nonce,"zero_nonce");
    for(size_t at:{size_t(64)}) { bad=b; patch(bad,at,UINT64_MAX,8); check_msg(parse(bad)==Error::Time,"time"); }
    { Packet ping; ping.kind=Kind::Ping; auto pb=encode(ping); for(size_t at:{size_t(96),size_t(104),size_t(112)}) { bad=pb; patch(bad,at,UINT64_MAX,8); check_msg(parse(bad)==Error::Time,"time"); } }
    vehicleTests(b);
    for(size_t at:{size_t(72),size_t(76),size_t(80)}) { bad=b; patch(bad,at,10000001,4); check_msg(parse(bad)==Error::Range,"range"); }
    for(size_t at:{size_t(84),size_t(86),size_t(88)}) { bad=b; patch(bad,at,32767,2); check_msg(parse(bad)==Error::Range,"range"); }
    for(auto field:std::vector<std::pair<size_t,uint64_t>>{{90,32768},{60,16384},{62,32},{94,4}}) { bad=b; patch(bad,field.first,field.second,field.first==90||field.first==60?2:1); check_msg(parse(bad)==Error::Range,"range"); }
    State s; s.position={-1e20,1e20,0}; s.velocity={1e20,-1e20,1e20}; s.yaw=1000; s.phase=10; s.flags=65535; s.action=255;
    check_msg(sanitiseForTest(s,protection)&&s.position[0]==-100000&&s.position[1]==100000&&s.phase==1&&s.flags==(FlagMask&~Vehicle)&&s.action==31,"clamp");
    check_msg(std::sqrt(s.velocity[0]*s.velocity[0]+s.velocity[1]*s.velocity[1]+s.velocity[2]*s.velocity[2])<=100.00001,"clamp");
    s.phase=-1; sanitiseForTest(s,protection); check_msg(s.phase==0,"clamp");
    for(double value:{std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity(),-std::numeric_limits<double>::infinity()}) {
        for(int field=0;field<8;++field) { State x; if(field<3) x.position[field]=value; else if(field<6) x.velocity[field-3]=value; else if(field==6) x.yaw=value; else x.phase=value; check_msg(!sanitiseForTest(x,protection),"finite"); }
    }
    Packet nan; nan.state.yaw=std::nan(""); bool threw=false; try { encode(nan); } catch(const std::invalid_argument&) { threw=true; } check_msg(threw,"nonfinite_encoder");
}
void cargoTests() {
    // Wire: an event survives encode/decode with its item hash (t0), type (action), id (t1), ref (t2), position and yaw.
    Packet p; p.kind=Kind::Cargo; p.sequence=1; p.state.action=1; p.t0=0x0782598d; p.t1=77; p.t2=0x1234567; p.state.position={1694.7,135.7,1056.4}; p.state.yaw=1.5;
    auto b=encode(p); Packet q;
    check_msg(decode(b.data(),b.size(),q)==Error::None&&q.kind==Kind::Cargo&&q.sequence==1&&q.t0==0x0782598d&&q.t1==77&&q.state.action==1&&q.t2==0x1234567&&std::abs(q.state.position[0]-1694.7)<.01&&std::abs(q.state.yaw-1.5)<.001,"cargo_wire");
    p.kind=Kind::CargoAck; b=encode(p); check_msg(decode(b.data(),b.size(),q)==Error::None&&q.kind==Kind::CargoAck,"cargo_ack_wire");
}
void progressTests() {
    Packet hello;hello.role=Role::Client;hello.session=42;hello.nonce=200;hello.progress={2,11};
    for(auto kind:{Kind::Hello,Kind::Ack}) {
        auto p=hello;p.kind=kind;p.progressPolicy=ProgressPolicy::Refuse;
        auto wire=encode(p);Packet q;
        check_msg(decode(wire.data(),wire.size(),q)==Error::None&&q.progress.episode==2&&q.progress.id==11&&q.progressPolicy==ProgressPolicy::Refuse,"progress_roundtrip");
        patch(wire,104,2,1);check_msg(decodeForTest(wire.data(),wire.size(),q,protection)==Error::Range,"range");
        wire=encode(p);patch(wire,105,1,1);check_msg(decodeForTest(wire.data(),wire.size(),q,protection)==Error::Reserved,"reserved");
    }
    check_msg(compareProgress({2,11},{2,11})==ProgressStatus::Equal,"progress_equal");
    check_msg(compareProgress({2,UnknownProgress},{3,UnknownProgress})==ProgressStatus::Mismatch,"progress_partial_mismatch");
    check_msg(compareProgress({2,UnknownProgress},{2,11})==ProgressStatus::Unknown,"progress_partial_unknown");
    check_msg(compareProgress({},{2,11})==ProgressStatus::Unknown,"progress_unknown");
    check_msg(std::string(progressReason(ProgressStatus::Mismatch))=="mismatch"&&std::string(progressReason(ProgressStatus::Equal))=="equal"&&std::string(progressReason(ProgressStatus::Unknown))=="unknown","progress_reason");
}
// The frame sampler on a buffer of samples (what a receiver keeps): snapshot time = receive time, delay 120 ms.
void samplingTests() {
    auto at=[](uint32_t seq,uint64_t time,double x){ Snapshot s; s.sequence=seq; s.time=time; s.state.position[0]=x; return s; };
    auto view=[&](const std::deque<Snapshot>& b,uint64_t now){ return sampleForTest(b,now,120,150,protection); };
    check_msg(std::abs(view({at(1,100,0),at(2,200,1)},270).state.position[0]-.5)<.001,"sampling_interpolates");
    { Snapshot a=at(1,100,0),z=at(2,200,1); a.state.vehicle=Motorbike; a.state.flags=Vehicle; a.state.vehicleOffset={1,0,0}; a.state.vehicleAngles={3.0,0,.1};
      z.state.vehicle=Motorbike; z.state.flags=Vehicle; z.state.vehicleOffset={2,0,0}; z.state.vehicleAngles={-3.0,0,.3};
      auto r=view({a,z},270);
      check_msg(r.state.vehicle==Motorbike&&std::abs(r.state.vehicleOffset[0]-1.5)<.01&&std::abs(std::abs(r.state.vehicleAngles[0])-3.14159)<.01&&std::abs(r.state.vehicleAngles[2]-.2)<.001,"vehicleLerp");
      z.state.vehicle=Truck; r=view({a,z},270); check_msg(r.state.vehicle==Motorbike&&std::abs(r.state.vehicleOffset[0]-1)<.001,"vehicle_kind_change"); }
    // Ledge or fall: 2 m in one 100 ms interval holds the old height, then snaps at the new sample time.
    { auto z=at(2,200,1); z.state.position[1]=2.0; check_msg(view({at(1,100,0),z},270).state.position[1]==0,"floor"); check_msg(view({at(1,100,0),z},320).state.position[1]==2.0,"floor_boundary"); }
    // Lift or jump pad: 0.9 m in 100 ms (9 m/s vertical) also snaps.
    { auto z=at(2,200,1); z.state.position[1]=0.9; auto r=view({at(1,100,0),z},270); check_msg(r.state.position[1]==0&&r.snapped,"floor"); }
    // Slope: 0.25 m in 100 ms (2.5 m/s) blends; halfway through the interval the height is halfway and nothing snapped.
    { auto z=at(2,200,1); z.state.position[1]=0.25; auto r=view({at(1,100,0),z},270); check_msg(std::abs(r.state.position[1]-0.125)<0.01&&!r.snapped,"floor_slope"); }
    { auto a=at(1,100,0); a.state.velocity[0]=10; std::deque<Snapshot> one{a};
      check_msg(std::abs(view(one,1120).state.position[0]-1.5)<.001,"extrapolate"); check_msg(view(one,2000).state.position[0]==view(one,3000).state.position[0],"freeze"); check_msg(!view(one,2000).visible&&view(one,800).stale,"stale"); }
    // Public pure function: teleports are held then snapped, no blend or post-teleport extrapolation.
    std::deque<Snapshot> b{{State{},100,1},{State{},200,2}}; b[1].state.position[0]=1000; b[1].state.flags=Teleport; b[1].state.velocity[0]=50;
    check_msg(sample(b,270).state.position[0]==0&&sample(b,320).state.position[0]==1000&&sample(b,800).state.position[0]==1000,"teleport_sampling");
    b[1].state.flags=PrivateRoom; check_msg(!sample(b,300).visible,"private_room");
    check_msg(!sample({},10).visible,"empty_buffer");
}
// Random and structured-corrupt datagrams under ASan/UBSan: decode never reads out of bounds and leaves its output alone on error.
void fuzz() {
    unsigned accepted=0,refused=0;
    for(uint64_t seed=1;seed<=500;++seed) {
        coopfuzz::Rng rng(seed*991);
        for(int i=0;i<300;++i) { Bytes random; for(auto& x:random) x=uint8_t(rng.u32()); Packet p; decode(random.data(),rng.range(0,128),p);
            Packet good; good.kind=Kind(1+rng.range(0,7)); good.sequence=uint32_t(rng.u32()); good.state.position[0]=double(rng.range(0,2000))/10;
            auto structured=encode(good); Packet before=p; patch(structured,rng.range(0,119),rng.next(),1);
            Error e=decode(structured.data(),structured.size(),p); (e==Error::None?accepted:refused)++;
            if(e!=Error::None) check_msg(p.sequence==before.sequence&&p.t0==before.t0,"fuzz_output_kept_on_error"); }
    }
    std::printf("FUZZ seeds=1..500 structured datagrams=%u accepted=%u refused=%u\n",accepted+refused,accepted,refused);
    check_msg(refused>1000&&accepted>1000,"fuzz_reaches_both");
}
}
int main(int argc,char** argv) {
    auto start=std::chrono::steady_clock::now(); std::string mutant=argc>1?argv[1]:"";
#define MUTATE(name) if(mutant==#name) protection.name=false
    MUTATE(version); MUTATE(range); MUTATE(build); MUTATE(magic); MUTATE(checksum); MUTATE(reserved); MUTATE(time); MUTATE(floor); MUTATE(extrapolate); MUTATE(stale);
    MUTATE(length); MUTATE(kind); MUTATE(role); MUTATE(clamp); MUTATE(finite); MUTATE(vehicle); MUTATE(vehicleLerp);
#undef MUTATE
    parserTests(); cargoTests(); progressTests(); samplingTests(); if(mutant.empty()&&failures==0) fuzz();
    std::printf("%s failures=%d runtime=%.3fs\n",failures?"FAILED":"PASSED",failures,std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count());
    return failures?1:0;
}
