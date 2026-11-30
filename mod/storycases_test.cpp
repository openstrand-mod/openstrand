// Story case planner oracles: local story scope, final hand-in, ownership, recovery and save-account journal.
#include "storycases.h"
#include <algorithm>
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
// One open case left of two.
static View lastView(){auto v=view(2);v.units[1].state=orders::Delivered;v.records.pop_back();return v;}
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
    CHECK(s.step(v,121001).make.empty());st=s.step(v,136001);CHECK(st.make.size()==1&&st.make[0].name==456&&st.make[0].tag.item==123&&st.make[0].tag.flags==1);
    v.sharing=false;CHECK(s.step(v,4000).make.size()==1);   // sharing off does not abandon a removed copy
    v.sharing=true;auto dropped=hold(0,0);dropped.stamp=2;dropped.place={44,55,66};hear(s,{dropped},5000);
    CHECK(s.step(v,6000).make.empty());dropped.stamp=3;hear(s,{dropped},14000);CHECK(s.step(v,19999).make.empty());
    st=s.step(v,20000);CHECK(st.make.size()==1&&st.make[0].position==Place({44,55,66}));
    // The second porter already carrying the same unit keeps it, even with another holder acknowledged.
    Share carrying;v=view();v.records[0]=record(0,cargo::OnPorter);hear(carrying,{hold(0)});st=carrying.step(v,2000);
    CHECK(st.remove.empty()&&says(st,"casehold",1)==1);CHECK(says(carrying.step(v,12000),"casehold",1)==1);
    v.records.erase(v.records.begin());st=carrying.step(v,13000);CHECK(says(st,"casehold",0)==0);CHECK(says(carrying.step(v,16000),"casehold",0)==1);
    // A lost local record is remade when no other holder exists; a put-down says the actual world place.
    Share own;v=view();v.records[0]=record(0,cargo::OnPorter);own.step(v,1000);v.records[0]=record(0);v.records[0].position={88,99,100};
    st=own.step(v,2000);CHECK(says(st,"casehold",0)==0);st=own.step(v,5000);CHECK(says(st,"casehold",0)==1&&st.say[0].place==std::vector<double>({88,99,100}));
    v.records.erase(v.records.begin());CHECK(own.step(v,6000).make.size()==1);
    // Gated/event looks observe local hand-ins but never plan game effects. Pending work survives the event.
    Share gated;v=view();hear(gated,{hold(0),handin(1)});for(int gate=0;gate<2;++gate){v.gated=!gate;v.event=gate;
        const auto before=gated.dump();st=gated.step(v,2000);CHECK(st.remove.empty()&&st.make.empty()&&st.deliver.empty()&&st.say.empty()&&gated.dump()==before);}
    v.gated=v.event=false;CHECK(gated.step(v,3000).deliver.size()==1);
    // Reordered pages never resurrect a released lease. A new server epoch expires the former server's holds.
    Share reorder;v=view();reorder.step(v,1000);hear(reorder,{dropped},2000);hear(reorder,{hold(0)},3000);
    CHECK(reorder.step(v,4000).remove.empty());
    Share restart;restart.step(v,1000);hear(restart,{hold(0)},2000);CHECK(!restart.step(v,3000).remove.empty());
    v.records.erase(v.records.begin());hear(restart,{},4000,"restarted-1");CHECK(restart.step(v,5000).make.size()==1);
    hear(restart,{hold(0)},6000);CHECK(restart.step(v,7000).make.size()==1);   // delayed former-epoch response
    // The legacy setting recreates the last open row beside this porter at either destination source.
    Share last;v=view(2);v.lastCase="always";last.step(v,1000);hear(last,{hold(0),handin(1)});last.step(v,2000);v.records.erase(v.records.begin());v.units[1].state=orders::Delivered;
    v.goals[M]=*v.porter;st=last.step(v,3000);CHECK(st.make.size()==1&&st.make[0].position==*v.porter);
    Share place;v=view(2);v.lastCase="always";place.step(v,1000);auto delivered=handin(1);delivered.place={1,2,3};hear(place,{hold(0),delivered});
    v.units[1].state=orders::Delivered;v.records.erase(v.records.begin());st=place.step(v,3000);CHECK(st.make.size()==1&&st.make[0].position==*v.porter);
}
static void journal(){
    Share legacy;CHECK(legacy.load("{\"format\":1,\"cases\":[]}"));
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
static void finalHandin(){
    for(bool gate:{false,true}){Share s;auto v=view();s.step(v,1000);v.gated=gate;v.event=!gate;
        v.orders[0].state=16;v.orders[0].result=orders::Completed;v.units[0].state=orders::Delivered;
        auto st=s.step(v,2000);CHECK(says(st,"unit",1)==1&&st.deliver.empty()&&st.make.empty()&&st.remove.empty());
        Share restarted;CHECK(restarted.load(s.dump()));restarted.reset();v.orders.clear();v.units.clear();v.records.clear();
        CHECK(says(restarted.step(v,12000),"unit",1)==1);
        auto ack=handin(0);hear(restarted,{ack},13000);CHECK(says(restarted.step(v,23000),"unit",1)==0);
    }
    Share load;auto v=view();load.step(v,1000);load.reset();v.units[0].state=orders::Delivered;
    CHECK(says(load.step(v,2000),"unit",1)==0);   // a save load is a baseline, never a hand-in
    Share restored;v=view();restored.step(v,1000);v.units[0].state=orders::Delivered;restored.step(v,2000);
    restored.reset();v.units[0].state=orders::NotDelivered;CHECK(says(restored.step(v,12000),"unit",1)==1);   // a genuine pending hand-in is retained until acknowledgement
    Share older;v=view();v.units[0].state=orders::Delivered;older.step(v,1000);
    v.units[0].state=orders::NotDelivered;v.units[1].state=orders::Delivered;CHECK(says(older.step(v,12000),"unit",1)==0);
    Share samePorter;v=view();samePorter.step(v,1000);v.loading=true;v.units[1].state=orders::Delivered;
    CHECK(says(samePorter.step(v,2000),"unit",1)==0);v.loading=false;CHECK(says(samePorter.step(v,3000),"unit",1)==0);
}
static void terminalAndCleanup(){
    Share s;auto v=view();v.records[0]=record(0,cargo::OnPorter);s.step(v,1000);v.records[0]=record(0);
    CHECK(says(s.step(v,2000),"casehold",0)==0);CHECK(says(s.step(v,4999),"casehold",0)==0);
    CHECK(says(s.step(v,5000),"casehold",0)==1);
    for(int storage=0;storage<4;++storage){Share t;v=view();v.records[0]=record(0,cargo::OnPorter);t.step(v,1000);v.records[0]=record(0);
        if(storage==0)v.units[0].state=orders::Delivered;
        if(storage==1)v.records[0].flags|=0x80;
        if(storage==2)v.records[0].position={0,0,0};
        if(storage==3)v.records[0].point=101;
        CHECK(says(t.step(v,2000),"casehold",0)==0);CHECK(says(t.step(v,6000),"casehold",0)==0);
    }
    Share made;v=view();made.step(v,1000);v.records.erase(v.records.begin());auto st=made.step(v,2000);
    Ops ops;ops.persist=[](const std::string&){return true;};ops.make=[](const orderload::Case&){return true;};CHECK(made.apply(st,ops));
    v.records.push_back(record(0));v.units[0].state=orders::Delivered;
    CHECK(made.step(v,3000).remove==std::vector<uint32_t>{1});CHECK(made.step(v,4000).remove==std::vector<uint32_t>{1});
    v.records.back().state=1|(cargo::OnPorter<<8);CHECK(made.step(v,5000).remove.empty());
    v.records.back()=record(0);v.records.back().flags|=0x80;CHECK(made.step(v,6000).remove.empty());
    v.records.back()=record(0);v.records.back().point=101;CHECK(made.step(v,7000).remove.empty());
    v.records.back()=record(0);v.records.back().position={0,0,0};CHECK(made.step(v,8000).remove.empty());
    Share restarted;CHECK(restarted.load(made.dump()));v.records.back()=record(0);v.orders[0].state=16;v.orders[0].result=orders::Completed;
    CHECK(restarted.step(v,9000).remove==std::vector<uint32_t>{1});v.event=true;CHECK(restarted.step(v,10000).remove.empty());
    Share natural;v=view();natural.step(v,1000);v.units[0].state=orders::Delivered;CHECK(natural.step(v,2000).remove.empty());
    for(int storage=0;storage<4;++storage){Share remote;v=view();hear(remote,{handin(0)});
        if(storage==0)v.records[0].point=101;
        if(storage==1)v.records[0].flags|=0x80;
        if(storage==2)v.records[0].position={0,0,0};
        if(storage==3){v.records[0].state=1|(cargo::OnPorter<<8);v.deliveredCargo="keep";}
        st=remote.step(v,2000);CHECK(st.deliver.size()==1&&st.remove.empty());
    }
}
static void lastFromBatch(){
    Share s;auto v=view(4);v.lastCase="always";s.step(v,1000);hear(s,{handin(0),handin(1),handin(2),hold(3)});v.records.clear();v.goals[M]=*v.porter;
    auto st=s.step(v,2000);CHECK(st.deliver.size()==3);CHECK(st.make.size()==1&&st.make[0].tag.unit==3&&st.make[0].position==*v.porter);
    Share joining;v=view(4);v.lastCase="always";v.records.clear();hear(joining,{handin(0),handin(1),handin(2),hold(3)});v.goals[M]=*v.porter;
    st=joining.step(v,2000);CHECK(st.deliver.size()==3&&st.make.size()==1&&st.make[0].tag.unit==3);
}
static void eventLogs(){
    Share s;auto v=view();s.step(v,1000);hear(s,{hold(0)});auto st=s.step(v,2000);
    CHECK(st.log==std::vector<std::string>{"STORYCASES unit 0 of order 10 held"});CHECK(s.step(v,3000).log.empty());
    auto e=hold(0,0);e.stamp=2;hear(s,{e},4000);st=s.step(v,4000);
    CHECK(st.log==std::vector<std::string>{"STORYCASES unit 0 of order 10 released"});
    std::vector<std::string> logs;Ops ops;ops.persist=[](const std::string&){return true;};ops.log=[&](const std::string& x){logs.push_back(x);};
    hear(s,{handin(1)},5000);st=s.step(v,5000);ops.deliver=[](const orders::Unit&){return false;};CHECK(s.apply(st,ops)&&logs.empty());
    ops.deliver=[&](const orders::Unit& u){v.units[u.unit].state=orders::Delivered;return true;};CHECK(s.apply(st,ops));CHECK(logs==std::vector<std::string>{"STORYCASES unit 1 of order 10 handed in by another player"});
    logs.clear();v.records.erase(v.records.begin());st=s.step(v,19000);ops.make=[](const orderload::Case&){return false;};CHECK(s.apply(st,ops)&&logs.empty());
    ops.make=[](const orderload::Case&){return true;};CHECK(s.apply(st,ops));CHECK(logs==std::vector<std::string>{"STORYCASES unit 0 of order 10 remade"});
}
static void lastHolder(){
    for(int recovery=0;recovery<5;++recovery){Share s;auto v=lastView();v.goals[M]=*v.porter;s.step(v,1000);hear(s,{hold(0)});
        auto st=s.step(v,2000);CHECK(st.remove==std::vector<uint32_t>{1});
        CHECK(std::count(st.log.begin(),st.log.end(),"waiting for another player to bring unit 0")==1);
        v.records.clear();CHECK(s.step(v,3000).make.empty());CHECK(s.step(v,4000).log.empty());
        auto renewed=hold(0);renewed.stamp=2;hear(s,{renewed},10000);CHECK(s.step(v,10000).make.empty());
        if(recovery==0){auto e=hold(0,0);e.stamp=3;hear(s,{e},11000);}
        if(recovery==1){auto e=handin(0);e.stamp=3;hear(s,{e},11000);}
        if(recovery==2)hear(s,{},11000,"restarted-1");
        if(recovery==3)v.sharing=false;
        if(recovery==4)CHECK(s.step(v,144999).make.empty());
        st=s.step(v,recovery==4?145000:recovery==0?26000:12000);CHECK(st.deliver.empty()&&st.make.size()==1&&st.make[0].position==*v.porter);
    }
    Share own;auto v=lastView();own.step(v,1000);hear(own,{hold(0)});v.records.clear();auto e=handin(0);e.own=true;hear(own,{e},2000);
    CHECK(own.step(v,3000).make.empty());   // our own acknowledgement cannot pretend another player delivered
    Share batch;v=view(3);batch.step(v,1000);hear(batch,{handin(0),handin(1),hold(2)});v.records.clear();
    auto st=batch.step(v,2000);CHECK(st.deliver.size()==2&&st.make.empty());
}
// An order of one case (order 2's, order 3's) is each game's own: no hold, no removal, no hand-in said or applied.
// Two games carry the case another player frees (a dropped duplicate): the first of them to claim it is the holder; no game makes one.
static void takeover(){
    Share s;auto v=view();s.step(v,1000);hear(s,{hold(0)});s.step(v,2000);v.records.erase(v.records.begin());
    auto e=hold(0,0);e.stamp=2;hear(s,{e},3000);CHECK(s.step(v,4000).make.empty());
    auto claim=hold(0);claim.stamp=3;hear(s,{claim},9000);CHECK(s.step(v,30000).make.empty());
    e.stamp=4;hear(s,{e},40000);CHECK(s.step(v,54999).make.empty());CHECK(s.step(v,55000).make.size()==1);   // a new release starts a new wait
}
// A carrier in a terminal or cutscene keeps renewing his holds; in a load he does not; nothing is renewed for a delivered unit.
static void gatedHolder(){
    for(int kind=0;kind<3;++kind){Share s;auto v=view();v.records[0]=record(0,cargo::OnPorter);s.step(v,1000);hear(s,{});
        v.gated=kind==0;v.event=kind==1;v.loading=kind==2;
        auto st=s.step(v,12000);CHECK(says(st,"casehold",1)==(kind<2));
        if(kind<2){CHECK(says(s.step(v,13000),"casehold",1)==0);CHECK(says(s.step(v,23000),"casehold",1)==1);
            CHECK(std::all_of(st.say.begin(),st.say.end(),[](const auto& e){return e.kind!="casehold"||e.serial>0;}));}}
    Share idle;auto v=view();idle.step(v,1000);v.gated=true;CHECK(says(idle.step(v,12000),"casehold",1)==0);
    Share done;v=view();v.records[0]=record(0,cargo::OnPorter);done.step(v,1000);v.units[0].state=orders::Delivered;v.gated=true;
    auto st=done.step(v,12000);CHECK(says(st,"casehold",1)==0);
}
static void singleCase(){
    Share s;auto v=view(1);v.records[0]=record(0,cargo::OnPorter);CHECK(s.step(v,1000).say.empty());
    v=view(1);hear(s,{hold(0)});auto st=s.step(v,2000);CHECK(st.remove.empty()&&st.make.empty()&&st.say.empty());
    hear(s,{handin(0)});st=s.step(v,3000);CHECK(st.deliver.empty()&&st.remove.empty()&&st.make.empty());
    v.units[0].state=orders::Delivered;st=s.step(v,4000);CHECK(st.say.empty());
}
static void deliveredCargo(){
    for(int mode=0;mode<7;++mode){Share s;auto v=view();v.records[0]=record(0,cargo::OnPorter);s.step(v,1000);auto e=handin(0);
        if(mode==1)v.deliveredCargo="keep";
        if(mode==2)v.gated=true;
        if(mode==3)v.event=true;
        if(mode==4){v=lastView();v.records[0]=record(0,cargo::OnPorter);}
        if(mode==5)e.own=true;
        if(mode==6){v.records[0].point=101;v.records[0].position={0,0,0};}   // the terminal's stored record of our own hand-in
        hear(s,{e});auto st=s.step(v,2000);CHECK((st.remove==std::vector<uint32_t>{1})==(mode==0));
        if(mode==2||mode==3){v.gated=v.event=false;CHECK(s.step(v,3000).remove==std::vector<uint32_t>{1});}
    }
    Share s;auto v=view();v.records[0]=record(0,cargo::OnPorter);s.step(v,1000);hear(s,{handin(0)});
    auto st=s.step(v,2000);s.delivered(M,0);v.units[0].state=orders::Delivered;
    CHECK(s.step(v,3000).remove==std::vector<uint32_t>{1});   // retry a deletion that did not remove the record
    unsigned removed=0;std::vector<std::string> info;Ops ops;ops.persist=[](const std::string&){return false;};
    ops.remove=[&](uint32_t n){CHECK(n==1);++removed;};ops.info=[&](const std::string& text){info.push_back(text);};
    CHECK(!s.apply(st,ops)&&removed==0&&info.empty());ops.persist=[](const std::string&){return true;};
    CHECK(s.apply(st,ops)&&removed==1);CHECK(s.apply(st,ops)&&removed==2);
    CHECK(info==std::vector<std::string>{"Case already delivered by your group"});
    v.sharing=false;CHECK(s.step(v,4000).remove.empty());
}
static void holdTransitions(){
    Share s;auto v=view();hear(s,{hold(0)});CHECK(s.step(v,1000).log.size()==1);
    auto e=hold(0);e.stamp=2;hear(s,{e},11000);CHECK(s.step(v,11000).log.empty());
    e.value=0;e.stamp=3;hear(s,{e},12000);CHECK(s.step(v,12000).log==std::vector<std::string>{"STORYCASES unit 0 of order 10 released"});
    e.stamp=4;hear(s,{e},22000);CHECK(s.step(v,22000).log.empty());
    e.value=1;e.stamp=5;hear(s,{e},23000);CHECK(s.step(v,23000).log.size()==1);
    CHECK(s.step(v,143000).log==std::vector<std::string>{"STORYCASES unit 0 of order 10 released"});CHECK(s.step(v,144000).log.empty());
}
static std::string policy(const std::string& cases="players",const std::string& last="players",const std::string& delivered="players",const std::string& take="players"){
    return "{\"format\":1,\"settings\":[{\"key\":\"story_take_cases\",\"value\":\""+take+"\"},{\"key\":\"story_cases\",\"value\":\""+cases+"\"},{\"key\":\"story_last_case\",\"value\":\""+last+"\"},{\"key\":\"story_delivered_cargo\",\"value\":\""+delivered+"\"}]}";
}
static void serverRules(){
    for(auto rule:{"players","keep","share"})for(auto own:{"keep","share"}){
        Policy p;p.read(policy("players","players","players",rule),1000);
        CHECK(p.settings(true,true,"delivered","remove",1000,own).takeCases==(std::string(rule)=="players"?own:rule));
        CHECK(p.settings(true,true,"delivered","remove",1001+PolicyAgeMs,own).takeCases==own);
        p.read("bad",2000);CHECK(p.settings(true,true,"delivered","remove",2000,own).takeCases==(std::string(rule)=="players"?own:rule));
        p.read(policy(),3000);CHECK(p.settings(true,true,"delivered","remove",3000,own).takeCases==own);
    }

    for(auto cases:{"players","off","on"})for(bool own:{false,true})for(bool orders:{false,true})
        for(auto last:{"players","delivered","always"})for(auto delivered:{"players","remove","keep"})
            for(auto ownLast:{"delivered","always"})for(auto ownCargo:{"remove","keep"}){
                Policy p;p.read(policy(cases,last,delivered),1000);auto s=p.settings(own,orders,ownLast,ownCargo,1000);
                CHECK(s.sharing==(orders&&(std::string(cases)=="players"?own:std::string(cases)=="on")));
                CHECK(s.needsOrders==(std::string(cases)=="on"&&!orders));
                CHECK(s.lastCase==(std::string(last)=="players"?ownLast:last));CHECK(s.deliveredCargo==(std::string(delivered)=="players"?ownCargo:delivered));
            }
    const std::vector<std::string> unreadable{"","{}","{\"format\":2,\"settings\":[]}",policy()+"bad",
        "{\"format\":1,\"settings\":[{\"key\":\"story_cases\",\"value\":\"on\"},{\"key\":\"story_cases\",\"value\":\"off\"}]}"};
    for(bool own:{false,true})for(bool orders:{false,true})for(auto ownLast:{"delivered","always"})for(auto ownCargo:{"remove","keep"}){
        // Readable but without a rule, or with a value this mod does not know: the player's own settings.
        for(auto body:{std::string("{\"format\":1,\"settings\":[]}"),policy("bad","bad","bad")}){
            Policy p;p.read(policy("on","always","keep"),1000);p.read(body,2000);
            auto s=p.settings(own,orders,ownLast,ownCargo,2000);CHECK(s.sharing==(own&&orders)&&!s.needsOrders&&s.lastCase==ownLast&&s.deliveredCargo==ownCargo);}
        // Unreadable: the last good answer stays until it is stale, then the own settings; before any good answer the own settings.
        for(auto& body:unreadable){
            Policy p;p.read(policy("on","always","keep"),1000);p.read(body,2000);
            auto s=p.settings(own,orders,ownLast,ownCargo,2000);CHECK(s.sharing==orders&&s.lastCase=="always"&&s.deliveredCargo=="keep");
            s=p.settings(own,orders,ownLast,ownCargo,1001+PolicyAgeMs);CHECK(s.sharing==(own&&orders)&&s.lastCase==ownLast&&s.deliveredCargo==ownCargo);
            Policy first;first.read(body,1000);s=first.settings(own,orders,ownLast,ownCargo,1000);CHECK(s.sharing==(own&&orders)&&s.lastCase==ownLast&&s.deliveredCargo==ownCargo);}
    }
    // A partially upgraded server can override one rule and leave the others to each player.
    {Policy p;p.read("{\"format\":1,\"settings\":[{\"key\":\"story_last_case\",\"value\":\"always\"}]}",1000);
     auto s=p.settings(true,true,"delivered","keep",1000);CHECK(s.sharing&&s.lastCase=="always"&&s.deliveredCargo=="keep");}
    Policy logged;logged.read(policy("on"),1000);
    CHECK(!logged.noticeOrders(logged.settings(false,true,"delivered","remove",1000)));
    CHECK(logged.noticeOrders(logged.settings(false,false,"delivered","remove",1000)));
    CHECK(!logged.noticeOrders(logged.settings(false,false,"delivered","remove",2000)));
    logged.read(policy("players"),3000);logged.read(policy("on"),4000);
    CHECK(!logged.noticeOrders(logged.settings(false,false,"delivered","remove",4000)));
    Policy p;CHECK(!p.settings(false,true,"delivered","remove",0).sharing);p.read(policy("on","always","keep"),1000);
    CHECK(p.settings(false,true,"delivered","remove",1000+PolicyAgeMs).sharing);
    for(auto t:{uint64_t(999),1001+PolicyAgeMs}){auto s=p.settings(false,true,"delivered","remove",t);CHECK(!s.sharing&&s.lastCase=="delivered"&&s.deliveredCargo=="remove");}
    // A host change is effective on the next read; stopping sharing restores the removed copy.
    Share share;auto v=view();v.sharing=false;share.step(v,1000);p.read(policy("on"),2000);
    v.sharing=p.settings(false,true,"delivered","remove",2000).sharing;hear(share,{hold(0)},2000);
    auto st=share.step(v,2000);CHECK(st.remove==std::vector<uint32_t>{1});v.records.erase(v.records.begin());
    p.read(policy("off"),3000);v.sharing=p.settings(true,true,"delivered","remove",3000).sharing;
    st=share.step(v,3000);CHECK(!v.sharing&&st.make.size()==1&&st.make[0].tag.unit==0&&st.deliver.empty());
    p.read(policy("players"),4000);CHECK(!p.settings(false,true,"delivered","remove",4000).sharing&&p.settings(true,true,"delivered","remove",4000).sharing);
}
static View takingView(){auto v=view();v.takeCases="share";v.orders[0].state=orders::Available;v.records.clear();return v;}
static void taking(){
    // A fresh take, one existing carried record, a newly appearing pair, and a remote fresh holder.
    for(unsigned mode=0;mode<13;++mode){Share s;auto v=takingView();
        if(mode==1)v.records={record(0,cargo::OnPorter)};
        if(mode==2)v.orders[0].state=orders::Progress;   // under way at load
        s.step(v,1000);v.orders[0].state=orders::Progress;s.step(v,2000);
        auto e=hold(0);if(mode==3)e.own=true;if(mode==4)e.age=120;if(mode==5)e.value=0;
        hear(s,{e},2100);v.records={record(0,cargo::OnPorter),record(1,cargo::OnPorter),record(2,cargo::OnPorter)};
        if(mode==6)v.units[1].state=v.units[2].state=orders::Delivered;
        if(mode==7)v.takeCases="keep";
        if(mode==8)v.sharing=false;
        if(mode==9)v.gated=true;
        if(mode==10)v.event=true;
        if(mode==11){v.loading=true;s.step(v,2200);v.loading=false;}
        auto st=s.step(v,mode==12?62001:3000);
        CHECK((st.remove==std::vector<uint32_t>{1})==(mode==0));
    }
    // Alone: no remote holder, no removal. Late records are still fresh within the 60 s window.
    Share lone;auto v=takingView();lone.step(v,1000);v.orders[0].state=orders::Progress;lone.step(v,2000);
    v.records={record(0,cargo::OnPorter)};CHECK(lone.step(v,3000).remove.empty());
    hear(lone,{hold(0)},4000);auto st=lone.step(v,4000);CHECK(st.remove==std::vector<uint32_t>{1});
    std::string saved;unsigned removes=0;std::vector<std::string> info;Ops ops;
    ops.persist=[&](const std::string& text){saved=text;return true;};
    ops.remove=[&](uint32_t){CHECK(!saved.empty());++removes;};ops.info=[&](const std::string& text){info.push_back(text);};
    CHECK(lone.apply(st,ops)&&lone.apply(st,ops)&&removes==2);
    CHECK(info==std::vector<std::string>{"Your group already carries 1 of these cases."});
    // A persisted removal comes back where its holder put it down, after the release wait, even after a reload; without a release at the
    // taker's place.
    Share restored;CHECK(restored.load(saved));restored.reset();hear(restored,{hold(0)},5000);
    v.records.clear();CHECK(restored.step(v,6000).make.empty());
    auto release=hold(0,0);release.stamp=2;release.place={888,999,777};hear(restored,{release},7000);
    CHECK(restored.step(v,21999).make.empty());st=restored.step(v,22000);
    CHECK(st.make.size()==1&&st.make[0].position==Place({888,999,777}));   // where the holder put it down, not where this porter took the order
    {Share here;auto w=takingView();here.step(w,1000);w.orders[0].state=orders::Progress;here.step(w,2000);w.records={record(0,cargo::OnPorter)};
     hear(here,{hold(0)},3000);CHECK(here.step(w,3000).remove==std::vector<uint32_t>{1});w.records.clear();CHECK(here.step(w,4000).make.empty());
     auto put=hold(0,0);put.stamp=2;put.place={11,22,33};hear(here,{put},5000);CHECK(here.step(w,6000).make.empty());
     auto back=here.step(w,20000);CHECK(back.make.size()==1&&back.make[0].position==Place({11,22,33}));}   // not at the taker's place
    // Recovered cases can be picked up without being removed again by the take window.
    lone.step(v,5000);v.records={record(0,cargo::OnPorter)};CHECK(lone.step(v,6000).remove.empty());
    Share failed;v=takingView();failed.step(v,1000);v.orders[0].state=orders::Progress;v.records={record(0,cargo::OnPorter)};
    hear(failed,{hold(0)},2000);st=failed.step(v,2000);ops.persist=[](const std::string&){return false;};
    const auto before=removes;CHECK(!failed.apply(st,ops)&&removes==before);
    Share batch;v=takingView();batch.step(v,1000);v.orders[0].state=orders::Progress;v.records={record(0,cargo::OnPorter)};
    hear(batch,{hold(0),handin(1),handin(2)},2000);st=batch.step(v,2000);CHECK(st.deliver.size()==2&&st.remove.empty());
    // Terminal/cutscene gates may surround the take itself: observe the edge now, remove only after it clears.
    for(bool event:{false,true}){Share gated;v=takingView();v.gated=!event;v.event=event;gated.step(v,1000);
        v.orders[0].state=orders::Progress;v.records={record(0,cargo::OnPorter)};hear(gated,{hold(0)},2000);
        CHECK(gated.step(v,2000).remove.empty());v.gated=v.event=false;CHECK(gated.step(v,3000).remove==std::vector<uint32_t>{1});}
    Share blind;v=takingView();v.recordsKnown=false;blind.step(v,1000);v.recordsKnown=true;v.orders[0].state=orders::Progress;
    v.records={record(0,cargo::OnPorter)};hear(blind,{hold(0)},2000);CHECK(blind.step(v,2000).remove.empty());
    Share reconnect;v=takingView();reconnect.step(v,1000);v.connected=false;v.orders[0].state=orders::Progress;reconnect.step(v,2000);
    v.connected=true;v.records={record(0,cargo::OnPorter)};hear(reconnect,{hold(0)},3000);CHECK(reconnect.step(v,3000).remove.empty());
    // Last open row: the game must retain its carried case, independent of the recovery setting.
    v.units[1].state=v.units[2].state=orders::Delivered;CHECK(failed.step(v,3000).remove.empty());
}
int main(){taking();serverRules();scopeAndUnits();holdsAndRecovery();journal();finalHandin();terminalAndCleanup();lastFromBatch();eventLogs();lastHolder();gatedHolder();singleCase();takeover();deliveredCargo();holdTransitions();if(failures)return 1;std::puts("storycases oracles passed");}
