// Story case planner oracles: local story scope, final hand-in, ownership, recovery and save-account journal.
#include "storycases.h"
#include <cstdio>
using namespace mod;
using namespace mod::storycases;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"storycases oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
constexpr uint64_t M=10;
static cargo::Record record(uint8_t unit,uint8_t where=cargo::InWorld){
    cargo::Record r;r.mission=M;r.unit=unit;r.slot=orders::UnitSync::key(M,unit);r.index=unit+1;
    r.item=123;r.hash=456;r.type=orderload::TypeStory;r.flags=1u<<20;r.life[0]=90;r.life[1]=80;r.state=1|(uint32_t(where)<<8);r.position={100,200,300};return r;
}
static View view(unsigned count=3){View v;v.orders={{M,orders::Progress,2,0}};v.porter=Place{1,2,3};
    for(unsigned i=0;i<count;++i){orders::Unit u;u.mission=M;u.unit=uint8_t(i);u.state=orders::NotDelivered;v.units.push_back(u);v.records.push_back(record(uint8_t(i)));}return v;}
static groupevents::Event hold(uint8_t unit,int value=1){return {"casehold",int64_t(orders::UnitSync::key(M,unit)),value,world::storycases::party(M),{100,200,300},{123,456,1,1,90,80},0,"",1,false};}
static groupevents::Event handin(uint8_t unit){auto e=hold(unit);e.kind="unit";e.value=1;e.data={4294967295.0,91,82};return e;}
static void hear(Share& s,std::vector<groupevents::Event> events,uint64_t now=1000,const std::string& version="server-1"){
    groupevents::Answer a;a.read=true;a.version=version;a.events=std::move(events);s.hear(a,now);
}
static size_t says(const Step& s,const char* kind,int value){size_t n=0;for(auto& e:s.say)if(e.kind==kind&&e.value==value)++n;return n;}
static void scopeAndUnits(){
    Share s;auto v=view();s.step(v,1000);hear(s,{handin(0),handin(1),handin(2)});
    auto st=s.step(v,2000);CHECK(st.deliver.size()==2&&st.deliver[0].packed==0xffffffffu&&st.deliver[0].life[1]==82);
    CHECK(!st.log.empty());
    for(auto& u:st.deliver){s.delivered(u.mission,u.unit);v.units[u.unit].state=orders::Delivered;}
    CHECK(says(s.step(v,3000),"unit",1)==0);auto last=s.step(v,4000);CHECK(last.deliver.empty()&&last.log.empty());
    // Only a local transition is said, including its packed word and both condition values; never a lifecycle event.
    Share local;v=view();CHECK(local.step(v,1000).say.empty());v.units[0].state=orders::Delivered;v.units[0].packed=77;v.units[0].life[0]=10;v.units[0].life[1]=20;
    st=local.step(v,2000);CHECK(says(st,"unit",1)==1&&st.say[0].data==std::vector<double>({77,10,20}));
    CHECK(says(local.step(v,12000),"unit",1)==1);   // a lost POST is repaired
    Share late;CHECK(late.step(v,12000).say.empty());
    for(auto detail:{uint8_t(0),uint8_t(1)}){Share t;auto x=view();x.orders[0].detail=detail;hear(t,{handin(0)});CHECK(t.step(x,2000).deliver.size()==1);}
    for(auto state:{orders::Available,uint16_t(8),uint16_t(16)}){Share t;auto x=view();x.orders[0].state=state;hear(t,{handin(0),hold(1)});st=t.step(x,2000);CHECK(st.deliver.empty()&&st.remove.empty()&&st.make.empty()&&st.say.empty());}
    for(auto detail:{uint8_t(2),uint8_t(3)}){Share t;auto x=view();x.orders[0].detail=detail;hear(t,{handin(0),hold(1)});st=t.step(x,2000);CHECK(st.deliver.empty()&&st.remove.empty());}
    Share different;v=view();v.orders[0].id=11;hear(different,{handin(0),hold(1)});CHECK(different.step(v,2000).deliver.empty());
    // A failed row write is retried; an older save resets the local baseline, but still cannot lose its last row.
    Share retry;v=view();hear(retry,{handin(0)});CHECK(retry.step(v,2000).deliver.size()==1);CHECK(retry.step(v,3000).deliver.size()==1);
    retry.delivered(M,0);v.units[0].state=orders::Delivered;retry.step(v,4000);retry.reset();v.units[0].state=orders::NotDelivered;
    CHECK(retry.step(v,5000).deliver.size()==1);
    retry.delivered(M,0);v.units[0].state=orders::Delivered;retry.step(v,6000);v.units[0].state=orders::NotDelivered;
    CHECK(retry.step(v,7000).deliver.size()==1);   // even if a load reused the same porter entity
}
static void holdsAndRecovery(){
    Share s;auto v=view();s.step(v,1000);hear(s,{hold(0)});auto st=s.step(v,2000);CHECK(st.remove==std::vector<uint32_t>{1});
    v.records.erase(v.records.begin());CHECK(s.step(v,3000).make.empty());
    st=s.step(v,121001);CHECK(st.make.size()==1&&st.make[0].name==456&&st.make[0].tag.item==123&&st.make[0].tag.flags==1);
    v.sharing=false;CHECK(s.step(v,4000).make.size()==1);   // sharing off does not abandon a removed copy
    v.sharing=true;auto dropped=hold(0,0);dropped.stamp=2;dropped.place={44,55,66};hear(s,{dropped},5000);
    st=s.step(v,6000);CHECK(st.make.size()==1&&st.make[0].position==Place({44,55,66}));
    // The second porter already carrying the same unit keeps it, even with another holder acknowledged.
    Share carrying;v=view();v.records[0]=record(0,cargo::OnPorter);hear(carrying,{hold(0)});st=carrying.step(v,2000);
    CHECK(st.remove.empty()&&says(st,"casehold",1)==1);CHECK(says(carrying.step(v,12000),"casehold",1)==1);
    v.records.erase(v.records.begin());st=carrying.step(v,13000);CHECK(says(st,"casehold",0)==1);
    // A lost local record is remade when no other holder exists; a put-down says the actual world place.
    Share own;v=view();v.records[0]=record(0,cargo::OnPorter);own.step(v,1000);v.records[0]=record(0);v.records[0].position={88,99,100};
    st=own.step(v,2000);CHECK(says(st,"casehold",0)==1&&st.say[0].place==std::vector<double>({88,99,100}));
    v.records.erase(v.records.begin());CHECK(own.step(v,3000).make.size()==1);
    // Gated/event looks neither observe transitions nor plan effects. Pending work survives the event.
    Share gated;v=view();hear(gated,{hold(0),handin(1)});for(int gate=0;gate<2;++gate){v.gated=!gate;v.event=gate;
        const auto before=gated.dump();st=gated.step(v,2000);CHECK(st.remove.empty()&&st.make.empty()&&st.deliver.empty()&&st.say.empty()&&gated.dump()==before);}
    v.gated=v.event=false;CHECK(gated.step(v,3000).deliver.size()==1);
    // Reordered pages never resurrect a released lease. A new server epoch expires the former server's holds.
    Share reorder;v=view();reorder.step(v,1000);hear(reorder,{dropped},2000);hear(reorder,{hold(0)},3000);
    CHECK(reorder.step(v,4000).remove.empty());
    Share restart;restart.step(v,1000);hear(restart,{hold(0)},2000);CHECK(!restart.step(v,3000).remove.empty());
    v.records.erase(v.records.begin());hear(restart,{},4000,"restarted-1");CHECK(restart.step(v,5000).make.size()==1);
    hear(restart,{hold(0)},6000);CHECK(restart.step(v,7000).make.size()==1);   // delayed former-epoch response
    // Last open row is never hidden and is recreated beside this porter at either destination source.
    Share last;v=view(2);last.step(v,1000);hear(last,{hold(0),handin(1)});last.step(v,2000);v.records.erase(v.records.begin());v.units[1].state=orders::Delivered;
    v.goals[M]=*v.porter;st=last.step(v,3000);CHECK(st.make.size()==1&&st.make[0].position==*v.porter);
    Share place;v=view(2);place.step(v,1000);auto delivered=handin(1);delivered.place={1,2,3};hear(place,{hold(0),delivered});
    v.units[1].state=orders::Delivered;v.records.erase(v.records.begin());st=place.step(v,3000);CHECK(st.make.size()==1&&st.make[0].position==*v.porter);
}
static void journal(){
    Share s;auto v=view();s.step(v,1000);const auto saved=s.dump();Share next;CHECK(next.load(saved));v.records.clear();
    auto st=next.step(v,2000);CHECK(st.make.size()==3);CHECK(!next.load("{}")&&next.dump()==saved);CHECK(!next.load(saved+"bad")&&next.dump()==saved);
    // Persist completes before any destructive operation. Refused journal writes leave all copies available.
    v=view();hear(s,{hold(0)});st=s.step(v,2000);bool persisted=false;unsigned removed=0;
    Ops ops;ops.persist=[&](const std::string& text){persisted=true;CHECK(text==s.dump());return true;};
    ops.remove=[&](uint32_t n){CHECK(persisted&&n==1);++removed;};CHECK(s.apply(st,ops)&&removed==1);
    ops.persist=[](const std::string&){return false;};CHECK(!s.apply(st,ops)&&removed==1);
    // A given-up local story has no work and never emits a failure/start/success for somebody else's save.
    v.orders[0].state=8;st=s.step(v,3000);CHECK(st.deliver.empty()&&st.make.empty()&&st.remove.empty());
    for(auto& e:st.say)CHECK(e.kind!="order");
    v=view();v.records.clear();Share older;CHECK(older.load(s.dump()));CHECK(older.step(v,4000).make.size()==3);
    // Wire parsing and persisted tags use the same bounded payload. Old kinds and fields remain readable.
    const auto e=hold(0);auto a=groupevents::parse("{\"format\":1,\"version\":\"s-1\",\"events\":["+groupevents::body(e)+"]}");
    CHECK(a.read&&a.events.size()==1&&a.events[0].data.size()==6);
}
int main(){scopeAndUnits();holdsAndRecovery();journal();if(failures)return 1;std::puts("storycases oracles passed");}
