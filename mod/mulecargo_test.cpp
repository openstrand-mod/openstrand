// Read-only identity against fake memory, and detached/ambiguous drop association. No game client.
#include "mulecargo.h"
#include <cstdio>
#include <cstring>
using namespace mod::mulecargo;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"mulecargo oracle line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
int main(){
    CHECK(fixAction(false,true,true,77,0)==FixAction::Report);
    CHECK(fixAction(false,true,false,77,0)==FixAction::None);
    CHECK(fixAction(false,true,false,88,77)==FixAction::Replace);
    CHECK(fixAction(false,true,true,77,77)==FixAction::None);
    for(bool authority:{false,true})for(uint32_t fixed:{0u,77u}){
        CHECK(fixAction(true,true,authority,88,fixed)==FixAction::None);
        CHECK(fixAction(false,false,authority,88,fixed)==FixAction::None);}
    std::vector<uint8_t> bytes(0x2000);uint32_t name=0xabc,carrier=42;uint64_t obj=0x1800;   // the carrier component lives at 0x1800; its +0x38 is the carrier id
    std::memcpy(bytes.data()+0xc,&name,4);std::memcpy(bytes.data()+0xe58,&obj,8);std::memcpy(bytes.data()+0x800+0x38,&carrier,4);
    mod::discovery::Sampler s{[&](uint64_t a,void* p,size_t n){if(a<0x1000||a-0x1000+n>bytes.size())return false;std::memcpy(p,bytes.data()+a-0x1000,n);return true;},0};
    mod::enemies::Mule actor;actor.address=0x1000;actor.uuid[0]=0x12;actor.state=4;
    auto ms=read(s,{actor});CHECK(ms.size()==1&&ms[0].carrier==42&&ms[0].carrierPtr==0x1800&&ms[0].name==0xabc);
    // Live: +0xe58 can hold a pointer-like value; the MULE is still kept and its carried cargo matched by the name.
    {uint64_t big=0xe9d44de0;std::memcpy(bytes.data()+0xe58,&big,8);auto live=read(s,{actor});
     CHECK(live.size()==1&&live[0].carrier==0&&live[0].name==0xabc);
     mod::cargo::Record on;on.slot=9;on.type=4;on.state=2u<<8;on.carrier=8;on.carrierId=0x2049;on.originName=0xabc;std::vector<mod::cargo::Record> one{on};
     Tracker t;t.annotate(one,live,{});CHECK(one[0].mule==uuid(actor.uuid));
     one[0].originName=0xdef;one[0].mule.clear();Tracker u;u.annotate(one,live,{});CHECK(one[0].mule.empty());
     std::memcpy(bytes.data()+0xe58,&obj,8);}
    auto invalid=actor;invalid.address=0x5000;CHECK(read(s,{invalid}).empty());invalid=actor;invalid.uuid={};CHECK(read(s,{invalid}).empty());
    mod::cargo::Record back;back.slot=1;back.type=4;back.state=2u<<8;back.carrier=8;back.carrierId=42;
    mod::cargo::Record drop;drop.slot=2;drop.type=16;drop.state=1u<<8;drop.position={1,0,0};
    std::vector<mod::cargo::Record> rs{back,drop};Tracker t;auto authority=[](const auto&){return true;};t.annotate(rs,ms,authority);
    CHECK(rs[0].mule==uuid(actor.uuid)&&rs[1].mule==uuid(actor.uuid)&&rs[1].muleAuthority);
    rs[0].state=1u<<8;rs[0].carrier=0;rs[0].position={200,0,0};rs[0].mule.clear();
    t.annotate(rs,ms,[](const auto&){return false;});CHECK(rs[0].mule==uuid(actor.uuid)&&!rs[0].muleAuthority);
    // A record first seen after a drop is named by the unique saved origin name, never its hash or proximity.
    Tracker fresh;rs={back};rs[0].state=1u<<8;rs[0].carrier=0;rs[0].originName=name;fresh.annotate(rs,ms,authority);CHECK(rs[0].mule==uuid(actor.uuid));
    // Two downed MULEs near a new category 16 item are ambiguous. Unknown cargo remains per game.
    auto second=ms[0];second.actor.uuid[0]=0x34;second.carrier=43;second.name=0xdef;
    rs={drop};Tracker ambiguous;ambiguous.annotate(rs,{ms[0],second},authority);CHECK(rs[0].mule.empty());
    rs={drop};rs[0].position={20,0,0};Tracker far;far.annotate(rs,ms,authority);CHECK(rs[0].mule.empty());
    // The replacement: look up first, delete second, create third; a missing item, carrier or record deletes nothing.
    {std::vector<std::string> calls,logs;bool haveItem=true,haveCarrier=true,haveRecord=true;uint64_t handle=0x77;
     Native n;n.item=[&](uint32_t h){calls.push_back("item"+std::to_string(h));return haveItem?0x100ull:0ull;};
     n.carrier=[&](const Replacement&){calls.push_back("carrier");return haveCarrier?0x200ull:0ull;};
     n.record=[&](const Replacement&){calls.push_back("record");return haveRecord?0x300ull:0ull;};
     n.slotType=[&](uint64_t){return uint8_t(3);};
     n.erase=[&](uint64_t r){calls.push_back("erase"+std::to_string(r));};
     n.create=[&](uint64_t c,uint64_t i,uint8_t slot,bool f){calls.push_back("create"+std::to_string(c)+","+std::to_string(i)+","+std::to_string(slot)+","+std::to_string(f));return handle;};
     auto note=[&](const char* l){logs.push_back(l);};
     Replacement r;r.id="m"+std::string(32,'a')+".3";r.hash=77;r.oldHash=88;r.friendly=true;r.amount=5;
     auto has=[&](const std::string& what){for(auto& c:calls)if(c.rfind(what,0)==0)return true;return false;};
     haveItem=false;CHECK(!replace(r,n,note)&&!has("erase")&&!has("create"));
     haveItem=true;haveCarrier=false;calls.clear();CHECK(!replace(r,n,note)&&!has("erase")&&!has("create"));
     haveCarrier=true;haveRecord=false;calls.clear();CHECK(!replace(r,n,note)&&!has("erase")&&!has("create"));
     haveRecord=true;calls.clear();logs.clear();CHECK(replace(r,n,note));
     size_t e=0,c=0;for(size_t k=0;k<calls.size();++k){if(calls[k]=="erase768")e=k+1;if(calls[k]=="create512,256,3,1")c=k+1;}
     CHECK(e&&c&&e<c&&calls.back()=="create512,256,3,1");
     CHECK(logs.size()==1&&logs[0].find("MULECARGO fix replaced "+std::string(32,'a')+" round 3: item 88 -> 77 (handle 0x77)")==0);
     handle=0;calls.clear();logs.clear();CHECK(!replace(r,n,note)&&has("erase")&&logs.size()==1&&logs[0].find("queued no 77")!=std::string::npos);}
    // The ledger's amount follows the replacement: armed only by a created handle, written only to the validated record.
    {std::vector<std::string> calls,logs;Native n;n.item=[](uint32_t){return 0x100ull;};n.carrier=[](const Replacement&){return 0x200ull;};n.record=[](const Replacement&){return 0x300ull;};
     n.slotType=[](uint64_t){return uint8_t(3);};n.erase=[](uint64_t){};uint64_t handle=0x77;n.create=[&](uint64_t,uint64_t,uint8_t,bool){return handle;};
     std::vector<AmountWatch> watches;n.created=[&](const Replacement& r,uint64_t h){AmountWatch w;w.id=r.id;w.handle=h;w.hash=r.hash;w.carrier=r.carrier;w.amount=r.amount;watches.push_back(w);};
     auto note=[&](const char* l){logs.push_back(l);};
     Replacement r;r.id="m"+std::string(32,'a')+".3";r.hash=77;r.oldHash=88;r.carrier=0x2049;r.amount=125.5f;
     CHECK(replace(r,n,note)&&watches.size()==1&&watches[0].handle==0x77&&watches[0].hash==77&&watches[0].carrier==0x2049&&watches[0].amount==125.5f&&watches[0].type==4);
     handle=0;watches.clear();CHECK(!replace(r,n,note)&&watches.empty());   // nothing queued: nothing to follow
     handle=0x77;replace(r,n,note);
     // The fake manager: one record that appears a few ticks late.
     AmountSeen rec;rec.index=5;rec.handle=0x77;rec.hash=77;rec.carrier=0x2049;rec.type=4;rec.amount=1;
     bool present=false,refuse=false;unsigned writes=0;float last=0;
     AmountNative an;an.find=[&](uint64_t h)->std::optional<AmountSeen>{if(present&&h==rec.handle)return rec;return std::nullopt;};
     an.write=[&](const AmountSeen& s,float v,float* back){if(refuse)return false;++writes;last=v;rec.amount=v;*back=v;(void)s;return true;};
     logs.clear();amountTick(watches,an,note);CHECK(writes==0&&watches.size()==1&&logs.empty());   // not there yet: wait
     present=true;logs.clear();amountTick(watches,an,note);
     CHECK(writes==1&&last==125.5f&&rec.amount==125.5f&&watches.empty()&&logs.size()==1&&logs[0].find("MULECARGO fix amount set m"+std::string(32,'a')+".3: record 5 1 -> 125.5 (read back")==0);
     amountTick(watches,an,note);CHECK(writes==1);   // settled: nothing more is written
     // Equal amount: left alone, logged.
     rec.amount=125.5f;watches.clear();{AmountWatch w;w.id=r.id;w.handle=0x77;w.hash=77;w.carrier=0x2049;w.amount=125.5f;watches.push_back(w);}
     logs.clear();writes=0;amountTick(watches,an,note);CHECK(writes==0&&watches.empty()&&logs.size()==1&&logs[0].find("already holds")!=std::string::npos);
     // Unknown ledger amount (0, negative, NaN, huge): never written.
     for(float bad:{0.0f,-3.0f,__builtin_nanf(""),2e6f}){rec.amount=1;watches.clear();AmountWatch w;w.id=r.id;w.handle=0x77;w.hash=77;w.carrier=0x2049;w.amount=bad;watches.push_back(w);
         logs.clear();amountTick(watches,an,note);CHECK(writes==0&&watches.empty()&&logs.size()==1&&logs[0].find("no usable amount")!=std::string::npos);}
     // A record under the handle that is not the one created: wrong hash, category or carrier. Nothing is written.
     for(int what=0;what<3;++what){rec=AmountSeen{5,0x77,77,0x2049,4,1};if(what==0)rec.hash=78;if(what==1)rec.type=5;if(what==2)rec.carrier=0x204a;
         watches.clear();AmountWatch w;w.id=r.id;w.handle=0x77;w.hash=77;w.carrier=0x2049;w.amount=125.5f;watches.push_back(w);
         logs.clear();amountTick(watches,an,note);CHECK(writes==0&&watches.empty()&&logs.size()==1&&logs[0].find("is not the one created")!=std::string::npos&&rec.amount==1);}
     // A record with another handle is not it; the watch gives up after the bound and never writes.
     rec=AmountSeen{5,0x99,77,0x2049,4,1};watches.clear();{AmountWatch w;w.id=r.id;w.handle=0x77;w.hash=77;w.carrier=0x2049;w.amount=125.5f;watches.push_back(w);}
     logs.clear();unsigned ticks=0;while(!watches.empty()&&ticks<100){amountTick(watches,an,note);++ticks;}
     CHECK(ticks==AmountTicks&&writes==0&&logs.size()==1&&logs[0].find("after 8 ticks")!=std::string::npos);
     // A write the game side refuses is logged as not confirmed.
     rec=AmountSeen{5,0x77,77,0x2049,4,1};refuse=true;watches.clear();{AmountWatch w;w.id=r.id;w.handle=0x77;w.hash=77;w.carrier=0x2049;w.amount=125.5f;watches.push_back(w);}
     logs.clear();amountTick(watches,an,note);CHECK(watches.empty()&&logs.size()==1&&logs[0].find("not confirmed")!=std::string::npos);
     // A friendly roll is category 5.
     AmountWatch fw;fw.type=5;fw.handle=1;fw.hash=1;fw.carrier=1;fw.amount=2;AmountSeen fs{0,1,1,1,5,1};CHECK(amountStep(fw,&fs)==AmountStep::Write);fs.type=4;CHECK(amountStep(fw,&fs)==AmountStep::Mismatch);}
    // Live record 217: a case the MULE picked up has a foreign origin name; the carrier its slot leads to is the MULE's.
    {const uint64_t ptr=0x7ff6e81064800;auto a1=actor;a1.state=1;a1.position={50,0,0};
     Mule mA;mA.actor=a1;mA.carrierPtr=ptr;mA.name=0xabc;
     Mule mB=mA;mB.actor.uuid[0]=0x77;mB.actor.position={80,0,0};mB.carrierPtr=0x5550;mB.name=0x999;
     mod::cargo::Record g;g.slot=217;g.type=0;g.state=2u<<8;g.carrier=8;g.carrierId=0x204d;g.slotCarrier=ptr;g.originName=0x1234;g.position={0,0,0};
     std::vector<mod::cargo::Record> one{g};
     Tracker t;t.annotate(one,{mA,mB},{});CHECK(one[0].mule==uuid(mA.actor.uuid));
     one={g};one[0].slotCarrier=0x5550;Tracker u;u.annotate(one,{mA,mB},{});CHECK(one[0].mule==uuid(mB.actor.uuid));
     one={g};one[0].slotCarrier=0x6660;Tracker v;v.annotate(one,{mA,mB},{});CHECK(one[0].mule.empty());
     one={g};one[0].slotCarrier=0;Tracker w;w.annotate(one,{mA},{});CHECK(one[0].mule.empty());
     // No pointer match: the one standing MULE within 3 m is the carrier; two, or a downed one, are not.
     one={g};one[0].slotCarrier=0;one[0].position={51,0,0};Tracker x;x.annotate(one,{mA,mB},{});CHECK(one[0].mule==uuid(mA.actor.uuid));
     auto mC=mB;mC.actor.position={51.5,0,0};one={g};one[0].slotCarrier=0;one[0].position={51,0,0};Tracker y;y.annotate(one,{mA,mC},{});CHECK(one[0].mule.empty());
     auto down=mA;down.actor.state=4;one={g};one[0].slotCarrier=0;one[0].position={51,0,0};Tracker z;z.annotate(one,{down},{});CHECK(one[0].mule.empty());
     // A pointer that is some MULE's wins over the position of another.
     one={g};one[0].slotCarrier=0x5550;one[0].position={51,0,0};Tracker q;q.annotate(one,{mA,mB},{});CHECK(one[0].mule==uuid(mB.actor.uuid));}
    if(failures)return 1;
    std::puts("mulecargo tests passed");return 0;
}
