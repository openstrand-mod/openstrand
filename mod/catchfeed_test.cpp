// The catcher notify feed (catchfeed.h) over fake memory: the hashes, the ring (order, wrap, a full ring, producers on other
// threads), the record reader, the feed's rules for every edge and every way an edge can be missed or doubled, and the pins.
#include "catchfeed.h"
#include "xboxpins_test.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <thread>
#include "../common/test_support.h"
using namespace mod::catchfeed;
namespace {
Event ev(uint32_t id,uint32_t hash){Event e;e.id=id;e.hash=hash;return e;}
Rec rec(uint32_t id,bool active=true,uint8_t type=2){Rec r;r.id=id;r.type=type;r.active=active;return r;}
std::vector<Kind> kinds(const std::vector<Edge>& e){std::vector<Kind> k;for(auto& x:e)k.push_back(x.kind);return k;}
using K=std::vector<Kind>;
}
int main(){
    // ---- which hashes are edges
    CHECK(kindOf(SpawnHash)==Kind::Spawn&&kindOf(GoneHash)==Kind::Gone&&kindOf(DefeatHash)==Kind::Defeat&&kindOf(AnnihilateHash)==Kind::Annihilate);
    CHECK(SpawnHash==0x63DB9ED5&&GoneHash==0x2FC57393&&DefeatHash==0x4C8F5A9D&&AnnihilateHash==0x033DB880);
    CHECK(!kindOf(0x1fac9c2c)&&!kindOf(0x57ae6703)&&!kindOf(0x60abea4d)&&!kindOf(0));
    CHECK(std::string(name(Kind::Spawn))=="spawn"&&std::string(name(Kind::Gone))=="gone"&&std::string(name(Kind::Defeat))=="defeat"&&std::string(name(Kind::Annihilate))=="annihilate");

    // ---- the ring
    {
        Ring<4> r;Event e;CHECK(!r.pop(e));
        for(uint32_t i=1;i<=4;++i)CHECK(r.push(ev(i,i*10)));
        CHECK(!r.push(ev(5,50))&&r.lost()==1);                         // full: dropped and counted
        for(uint32_t i=1;i<=4;++i){CHECK(r.pop(e)&&e.id==i&&e.hash==i*10);}
        CHECK(!r.pop(e));
        for(uint32_t i=0;i<1000;++i){CHECK(r.push(ev(i,i)));CHECK(r.pop(e)&&e.id==i);}   // wraps a few hundred times
        CHECK(r.lost()==1);
        for(uint32_t i=0;i<3;++i)r.push(ev(i,0));
        CHECK(r.pop(e)&&e.id==0);CHECK(r.push(ev(9,0)));CHECK(r.pop(e)&&e.id==1&&r.pop(e)&&e.id==2&&r.pop(e)&&e.id==9&&!r.pop(e));   // FIFO across the wrap
    }
    {   // producers on other threads, one consumer: nothing doubled, everything either arrived or was counted lost
        Ring<64> r;std::atomic<bool> go{false},done{false};constexpr int P=4,N=2000;
        std::vector<std::thread> ts;
        for(int p=0;p<P;++p)ts.emplace_back([&,p]{while(!go)std::this_thread::yield();for(int i=0;i<N;++i)r.push(ev(uint32_t(p*N+i),0));});
        std::set<uint32_t> seen;size_t popped=0;bool dup=false;Event e;
        std::thread consumer([&]{for(;;){const bool last=done;if(r.pop(e)){dup|=!seen.insert(e.id).second;++popped;}else if(last)return;}});
        go=true;for(auto& t:ts)t.join();done=true;consumer.join();
        while(r.pop(e)){dup|=!seen.insert(e.id).second;++popped;}
        CHECK(!dup);CHECK(popped+r.lost()==size_t(P*N));CHECK(popped>0);
    }

    // ---- the records, read from fake memory
    {
        const uint64_t base=0x140000000,manager=0x200000,records=0x300000,territory=0x400000;
        std::map<uint64_t,std::vector<uint8_t>> mem;
        auto put=[&](uint64_t at,const void* p,size_t n){auto& v=mem[at];v.assign(static_cast<const uint8_t*>(p),static_cast<const uint8_t*>(p)+n);};
        mod::discovery::Sampler s([&](uint64_t at,void* out,size_t n){
            for(auto& kv:mem)if(at>=kv.first&&at+n<=kv.first+kv.second.size()){std::memcpy(out,kv.second.data()+(at-kv.first),n);return true;}
            return false;},base);
        auto ptr=[&](uint64_t at,uint64_t v){put(at,&v,8);};
        CHECK(!readRecords(s,base));                                   // no manager
        ptr(base+mod::game::DSCatcherManager::Slot,manager);
        std::vector<uint8_t> m(0x100,0);int32_t n=2;uint64_t rp=records;
        std::memcpy(&m[mod::game::DSCatcherManager::RecordCount],&n,4);std::memcpy(&m[mod::game::DSCatcherManager::Records],&rp,8);put(manager,m.data(),m.size());
        std::vector<uint8_t> rs(0x220,0);
        uint32_t id0=0x1234,id1=0x5678;
        std::memcpy(&rs[mod::game::CatcherRecord::Id],&id0,4);rs[mod::game::CatcherRecord::Type]=3;rs[mod::game::CatcherRecord::Ended]=0;
        std::memcpy(&rs[mod::game::CatcherRecord::Stride+mod::game::CatcherRecord::Id],&id1,4);rs[mod::game::CatcherRecord::Stride+mod::game::CatcherRecord::Type]=5;
        rs[mod::game::CatcherRecord::Stride+mod::game::CatcherRecord::Ended]=1;
        uint64_t t=territory;std::memcpy(&rs[mod::game::CatcherRecord::Territory],&t,8);
        put(records,rs.data(),rs.size());
        std::vector<uint8_t> loc(0x40,0);for(int i=0;i<16;++i)loc[mod::game::DSCatcherTerritoryLocator::UUID+i]=uint8_t(0xa0+i);put(territory,loc.data(),loc.size());
        const auto got=readRecords(s,base);
        CHECK(got&&got->size()==2);
        if(got&&got->size()==2){
            CHECK((*got)[0].id==id0&&(*got)[0].type==3&&(*got)[0].active&&(*got)[0].territory[0]==0xa0&&(*got)[0].territory[15]==0xaf);
            CHECK((*got)[1].id==id1&&(*got)[1].type==5&&!(*got)[1].active);   // an ended record is read but not running
        }
        n=65;std::memcpy(&m[mod::game::DSCatcherManager::RecordCount],&n,4);put(manager,m.data(),m.size());CHECK(!readRecords(s,base));   // a count the game never has
        n=0;std::memcpy(&m[mod::game::DSCatcherManager::RecordCount],&n,4);put(manager,m.data(),m.size());CHECK(readRecords(s,base)&&readRecords(s,base)->empty());
        const Rec p=parseRecord(rs.data());CHECK(p.id==id0&&p.type==3&&p.active);
    }

    // ---- the feed
    {   // a notify and its record: one Spawn, said once
        Feed f;std::vector<Rec> recs{rec(7)};
        f.step({ev(7,SpawnHash)},&recs,1000);
        auto e=f.take();CHECK(e.size()==1&&e[0].kind==Kind::Spawn&&e[0].source==Source::Notify&&e[0].id==7&&e[0].type==2&&!e[0].late&&e[0].atMs==1000);
        f.step({},&recs,1250);CHECK(f.take().empty()&&f.live()==1);
        f.step({ev(7,SpawnHash)},&recs,1500);CHECK(f.take().empty()&&f.counters().duplicates==1);   // the same spawn again
    }
    {   // the game ignores a notify for an id without a record: so does the feed
        Feed f;std::vector<Rec> none;
        f.step({ev(7,SpawnHash)},&none,0);CHECK(f.take().empty()&&f.tracking(7)&&f.live()==0);
        for(unsigned i=1;i<Feed::PendingPasses;++i)f.step({},&none,i*250);
        CHECK(!f.tracking(7)&&f.take().empty()&&f.counters().ignored==1&&f.counters().spawns==0);
    }
    {   // records unreadable: the notify is taken as it is, and a Defeat that came first is said after it
        Feed f;f.step({ev(7,SpawnHash),ev(7,DefeatHash)},nullptr,5);
        auto e=f.take();CHECK(kinds(e)==K({Kind::Spawn,Kind::Defeat}));
    }
    {   // spawn, defeat, annihilate, gone: every edge in order; the Gone says what marked the track
        Feed f;std::vector<Rec> recs{rec(7)};std::vector<Edge> got;f.listen([&](const Edge& e){got.push_back(e);});
        f.step({ev(7,SpawnHash)},&recs,0);f.step({ev(7,DefeatHash)},&recs,250);f.step({ev(7,AnnihilateHash)},&recs,500);f.step({ev(7,GoneHash)},&recs,750);
        auto e=f.take();CHECK(kinds(e)==K({Kind::Spawn,Kind::Defeat,Kind::Annihilate,Kind::Gone}));
        CHECK(kinds(got)==kinds(e));
        CHECK(e.size()==4&&e[3].defeated&&e[3].annihilated&&!e[1].annihilated&&e[2].defeated&&e[3].source==Source::Notify);
        CHECK(f.live()==0&&!f.tracking(7));
        f.step({},&recs,1000);CHECK(f.take().empty());                // the game's own cleanup has not ended the record yet: the same fight, not a new one
        std::vector<Rec> ended{rec(7,false)};f.step({},&ended,1250);CHECK(f.take().empty());
        f.step({},&recs,1500);{auto again=f.take();CHECK(again.size()==1&&again[0].kind==Kind::Spawn&&again[0].source==Source::Records);}   // its id used again: a new fight
    }
    {   // a Gone with no Defeat says neither
        Feed f;std::vector<Rec> recs{rec(7)};f.step({ev(7,SpawnHash)},&recs,0);f.step({ev(7,GoneHash)},&recs,1);
        auto e=f.take();CHECK(e.size()==2&&!e[1].defeated&&!e[1].annihilated);
    }
    {   // a record already running when the feed starts is a Spawn from the records, with its type and territory
        Feed f;Rec r=rec(9,true,4);r.territory[3]=0x77;std::vector<Rec> recs{r,rec(10,false)};
        f.step({},&recs,10);auto e=f.take();
        CHECK(e.size()==1&&e[0].kind==Kind::Spawn&&e[0].source==Source::Records&&e[0].id==9&&e[0].type==4&&e[0].territory[3]==0x77&&f.counters().recordSpawns==1);
    }
    {   // a record that ends without a notify: Gone from the records; a notify for it afterwards is the same end
        Feed f;std::vector<Rec> run{rec(9)},ended{rec(9,false)};
        f.step({ev(9,SpawnHash)},&run,0);f.take();
        f.step({},&ended,250);auto e=f.take();CHECK(e.size()==1&&e[0].kind==Kind::Gone&&e[0].source==Source::Records&&f.counters().recordGones==1);
        f.step({ev(9,GoneHash)},&ended,500);CHECK(f.take().empty()&&f.counters().duplicates==1&&f.counters().late==0);
        std::vector<Rec> gone;f.step({},&gone,750);CHECK(f.take().empty());   // the record left the list: nothing more
        run[0].id=9;f.step({ev(9,SpawnHash)},&run,1000);CHECK(kinds(f.take())==K({Kind::Spawn}));   // the id lives again
    }
    {   // an end for a catcher whose spawn was missed is a late edge
        Feed f;std::vector<Rec> none;
        f.step({ev(3,DefeatHash)},&none,0);f.step({ev(3,GoneHash)},&none,1);auto e=f.take();
        CHECK(e.size()==2&&e[0].kind==Kind::Defeat&&e[0].late&&e[0].defeated&&e[1].kind==Kind::Gone&&e[1].late&&f.counters().late==2);
        f.step({ev(3,GoneHash)},&none,2);CHECK(f.take().empty());      // a second Gone is the same end
    }
    {   // spawn and gone before the record was ever seen: nothing to tell; a mark made meanwhile is said when the record shows
        Feed f;std::vector<Rec> none,run{rec(5)};
        f.step({ev(5,SpawnHash),ev(5,GoneHash)},&none,0);CHECK(f.take().empty()&&!f.tracking(5)&&f.counters().ignored==1);
        f.step({ev(6,SpawnHash),ev(6,AnnihilateHash)},&none,1);CHECK(f.take().empty());
        std::vector<Rec> six{rec(6)};f.step({},&six,2);CHECK(kinds(f.take())==K({Kind::Spawn,Kind::Annihilate}));
    }
    {   // other hashes are counted, not edges
        Feed f;std::vector<Rec> none;f.step({ev(1,0x1fac9c2c),ev(1,0x60abea4d)},&none,0);
        CHECK(f.take().empty()&&f.counters().others==2&&f.counters().lastOther==0x60abea4d&&f.counters().notifies==2);
    }
    {   // the track table is bounded; a reset forgets everything
        Feed f;std::vector<Rec> recs;for(uint32_t i=0;i<Feed::MaxTracks+4;++i)recs.push_back(rec(100+i));
        f.step({},&recs,0);CHECK(f.take().size()==Feed::MaxTracks&&f.counters().overflow==4);
        f.reset();CHECK(f.live()==0&&f.take().empty());
    }
    {   // the pending tracks and the running ones do not mix: a live catcher is not dropped by the pending clock
        Feed f;std::vector<Rec> run{rec(1)};f.step({ev(1,SpawnHash)},&run,0);f.take();
        for(unsigned i=0;i<Feed::PendingPasses*2;++i)f.step({},&run,i);
        CHECK(f.live()==1&&f.take().empty());
    }

    // ---- the pins: the table reads as the pinned build over a fake image, and a changed byte is refused by name
    {
        const uint64_t base=0x140000000;std::map<uint64_t,uint8_t> patch;
        for(auto& p:pins())for(size_t i=0;i<p.bytes.size();++i)patch[p.rva+i]=p.bytes[i]<0?uint8_t(0x11):uint8_t(p.bytes[i]);
        const uint64_t size=0x2b00000;
        mod::discovery::Sampler s([&](uint64_t at,void* out,size_t n){
            if(at<base||at+n>base+size)return false;
            for(size_t i=0;i<n;++i){auto it=patch.find(at-base+i);static_cast<uint8_t*>(out)[i]=it==patch.end()?0:it->second;}return true;},base);
        s.sections={{base,size,true}};
        patch[NotifyRva+4]^=1;CHECK(verify(s).find("the catcher notify: catcher notify")==0);   // the entry differs
        patch[NotifyRva+4]^=1;patch[0x2a1c35c+2]^=1;CHECK(!verify(s).empty());   // the SPAWN hash differs
        patch[0x2a1c35c+2]^=1;CHECK(verify(s).empty());
        CHECK(pins().size()==6&&pins()[0].rva==NotifyRva&&pins()[0].bytes.size()>=Stolen);
        bool threw=false;try{mod::discovery::Sampler none([](uint64_t,void*,size_t){return false;},base);install(none);}catch(const std::exception&){threw=true;}
        CHECK(threw&&!installed());
        arm(true);CHECK(drain().empty()&&calls()==0&&lost()==0);arm(false);
    }

    // ---- OutcomeTracker: per-actor-id consumer state (21-bit mask, plain Gone stays Unknown, Annihilate wins, Spawn clears, expiry, reset)
    {
        OutcomeTracker tr;
        auto edge=[](Kind k,uint32_t id,uint64_t at,bool def=false,bool ann=false){
            Edge e;e.kind=k;e.id=id;e.atMs=at;e.defeated=def;e.annihilated=ann;return e;};
        CHECK(tr.outcome(0,100)==Outcome::Unknown&&tr.outcome(mod::game::GameActor::NoActor,100)==Outcome::Unknown);
        // Plain Gone (no Defeat/Annihilate) stays Unknown: preserves record/life fallbacks.
        tr.onEdge(edge(Kind::Spawn,0x200007,1000));
        tr.onEdge(edge(Kind::Gone,0x200007,2000));
        CHECK(tr.outcome(7,2500)==Outcome::Unknown&&tr.outcome(0x200007,2500)==Outcome::Unknown);
        // Defeat then Gone: matched by low 21-bit actor id, expires after GoneKeepMs.
        tr.onEdge(edge(Kind::Spawn,0x400012,3000));
        tr.onEdge(edge(Kind::Defeat,0x400012,4000,true,false));
        CHECK(tr.outcome(0x12,4100)==Outcome::Defeated&&tr.outcome(0x13,4100)==Outcome::Unknown);
        tr.onEdge(edge(Kind::Gone,0x400012,5000,true,false));
        CHECK(tr.outcome(0x12,5000+OutcomeTracker::GoneKeepMs-1)==Outcome::Defeated);
        CHECK(tr.outcome(0x12,5000+OutcomeTracker::GoneKeepMs)==Outcome::Unknown);
        // Respawn of a previously defeated id clears the old outcome.
        tr.onEdge(edge(Kind::Spawn,0x400012,6000));
        CHECK(tr.outcome(0x12,6001)==Outcome::Unknown);
        // Annihilate overrides Defeat, and a subsequent Defeat cannot overwrite Annihilated.
        tr.onEdge(edge(Kind::Defeat,0x22,7000,true,false));
        CHECK(tr.outcome(0x22,7001)==Outcome::Defeated);
        tr.onEdge(edge(Kind::Annihilate,0x22,7100,true,true));
        CHECK(tr.outcome(0x22,7101)==Outcome::Annihilated);
        tr.onEdge(edge(Kind::Defeat,0x22,7200,true,false));
        CHECK(tr.outcome(0x22,7201)==Outcome::Annihilated);
        // World reset forgets all outcomes.
        tr.reset();
        CHECK(tr.size()==0&&tr.outcome(0x22,7202)==Outcome::Unknown);
    }
    // ---- the Xbox build: the entry and the four hash compares hold its own bytes (the hash is in another register there) and refuse
    // the pinned ones; the 12 stolen bytes are whole instructions without a wildcard (no rip displacement among them)
    {
        const auto t=pins();
        CHECK(mod::xboxpins::withXbox(t)==5&&t[1].builds.empty());   // the record search is the same bytes in both builds
        const std::string why=mod::xboxpins::problems(t);
        if(!why.empty())std::fprintf(stderr,"%s\n",why.c_str());
        CHECK(why.empty());
        const auto& x=t[0].builds[0].bytes;
        CHECK(x.size()>=Stolen);
        bool plain=true;for(size_t i=0;i<Stolen&&i<x.size();++i)plain&=x[i]>=0;
        CHECK(plain);
        const std::vector<int16_t> head={0x40,0x55,0x57,0x41,0x56,0x41,0x57,0x48,0x8d,0x6c,0x24,0xc9};   // push rbp,rdi,r14,r15; lea rbp,[rsp-0x37]
        CHECK(std::vector<int16_t>(x.begin(),x.begin()+Stolen)==head);
    }
    if(failures)return 1;
    std::puts("catchfeed passed");return 0;
}
